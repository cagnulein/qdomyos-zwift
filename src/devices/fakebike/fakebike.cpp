#include "fakebike.h"
#include "homeform.h"
#include "virtualdevices/virtualbike.h"

#include <QBluetoothLocalDevice>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <math.h>
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#include <QLowEnergyConnectionParameters>
#endif
#include <chrono>

using namespace std::chrono_literals;

fakebike::fakebike(bool noWriteResistance, bool noHeartService, bool noVirtualDevice) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->noVirtualDevice = noVirtualDevice;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &fakebike::update);
    refresh->start(200ms);

    QTimer::singleShot(5000, this, []() {
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(
                QCoreApplication::translate("main", "Fake device (%1) is active. If this was unintentional, disable it in Settings.")
                    .arg(QCoreApplication::translate("main", "Bike")));
        }
    });
}

void fakebike::update() {
    QSettings settings;
    const bool virtualEchelonEnabled =
        settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    /*
    static int updcou = 0;
    updcou++;
    double w = 60.0;
    if (updcou > 20000 )
        updcou = 0;
    else if (updcou > 12000)
        w = 120;
    else if (updcou > 6000)
        w = 80;
    Speed = metric::calculateSpeedFromPower(w, Inclination.value(),
    Speed.value(),fabs(QDateTime::currentDateTime().msecsTo(Speed.lastChanged()) / 1000.0), speedLimit());
    */

    WorkoutReplay::Sample sample;
    const WorkoutReplay::State replay =
        replayWorkout(lastRefreshCharacteristicChanged.msecsTo(QDateTime::currentDateTime()), &sample);
    if (replay != WorkoutReplay::INACTIVE) {
        // the replayed workout drives the bike, the requests of the app on the virtual device do not
        if (replay == WorkoutReplay::RUNNING && !paused && sample.speed < 0)
            Speed = metric::calculateSpeedFromPower(
                m_watt.value(), 0, Speed.value(),
                fabs(QDateTime::currentDateTime().msecsTo(Speed.lastChanged()) / 1000.0), speedLimit());
        if (replay == WorkoutReplay::FINISHED_NOW && homeform::singleton())
            homeform::singleton()->replayFinished();
    } else if (paused && requestPower != -1) {
        // the rider stops pedalling while the workout is paused or stopped; on resume the requested
        // power drives the bike again. Without a request the values come from the sensors: kept
        m_watt = 0;
        Cadence = 0;
        Speed = 0;
    } else if (requestPower != -1) {
        // bepo70: don't know if this conversion is really needed, i would do it anyway.
        m_watt = (double)requestPower * (1.0 + (((double)rand() / RAND_MAX) * 0.4 - 0.2));
        if(requestPower)
            // drifts by up to 1.5 rpm per update instead of jumping
            Cadence = qBound(70.0, Cadence.value() + (static_cast<double>(rand()) / RAND_MAX) * 3 - 1.5, 95.0);
        else
            Cadence = 0;
        emit debug(QStringLiteral("writing power ") + QString::number(requestPower));
        //requestPower = -1;
        // bepo70: Disregard the current inclination for calculating speed. When the video
        //         has a high inclination you have to give many power to get the desired playback speed,
        //         if inclination is very low little more power gives a quite high speed jump.
        // Speed = metric::calculateSpeedFromPower(m_watt.value(), Inclination.value(),
        // Speed.value(),fabs(QDateTime::currentDateTime().msecsTo(Speed.lastChanged()) / 1000.0), speedLimit());
        Speed = metric::calculateSpeedFromPower(
            m_watt.value(), 0, Speed.value(), fabs(QDateTime::currentDateTime().msecsTo(Speed.lastChanged()) / 1000.0),
            speedLimit());
    }
    
    double weight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    if (watts())
        KCal +=
            ((metric::cyclingCaloriesPerMinute(((double)watts()), weight)) /
             (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                            QDateTime::currentDateTime()))));
    
    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    if (requestInclination != -100) {
        Inclination = requestInclination;
        emit debug(QStringLiteral("writing incline ") + QString::number(requestInclination));
        requestInclination = -100;
    }

    update_metrics(false, watts());

    Distance += ((Speed.value() / (double)3600.0) /
                 ((double)1000.0 / (double)(lastRefreshCharacteristicChanged.msecsTo(QDateTime::currentDateTime()))));
    lastRefreshCharacteristicChanged = QDateTime::currentDateTime();    

    // ******************************************* virtual bike init *************************************
    if (!firstStateChanged && !this->hasVirtualDevice() && !noVirtualDevice
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        && !h
#endif
#endif
    ) {
        bool virtual_device_enabled =
            settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        bool cadence =
            settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
        bool ios_peloton_workaround =
            settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
        if (ios_peloton_workaround && cadence) {
            qDebug() << "ios_peloton_workaround activated!";
            h = new lockscreen();
            h->virtualbike_ios();
        } else
#endif
#endif
            if (virtual_device_enabled) {
            createVirtualBike();
        }
    }
    if (!firstStateChanged)
        emit connectedAndDiscovered();
    firstStateChanged = 1;
    // ********************************************************************************************************

    if (!noVirtualDevice) {
        // the heart rate of a replayed workout is not overwritten by the one of a sensor
        const bool heartFromFile = WorkoutReplay::instance()->heartFromFile();
#ifdef Q_OS_ANDROID
        if (!heartFromFile && settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
            Heart = (uint8_t)KeepAwakeHelper::heart();
            debug("Current Heart: " + QString::number(Heart.value()));
        }
#endif
        if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
            update_hr_from_external(!heartFromFile);
        }
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        bool cadence =
            settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
        bool ios_peloton_workaround =
            settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
        if (ios_peloton_workaround && cadence && h && firstStateChanged) {
            h->virtualbike_setCadence(currentCrankRevolutions(), lastCrankEventTime());
            h->virtualbike_setHeartRate((uint8_t)metrics_override_heartrate());
        }
#endif
#endif
    }

    if (Heart.value()) {
        static double lastKcal = 0;
        if (KCal.value() < 0) // if the user pressed stop, the KCAL resets the accumulator
            lastKcal = abs(KCal.value());
        KCal = metric::calculateKCalfromHR(Heart.average(), elapsed.valueWithoutResumed()) + lastKcal;
    }

    if (requestResistance != -1 && requestResistance != currentResistance().value()) {
        Resistance = requestResistance;
        m_pelotonResistance = requestResistance;
    }

    maybePromptForClassicBridge(virtualEchelonEnabled);
}

void fakebike::ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    QByteArray b = newValue;
    qDebug() << "routing FTMS packet to the bike from virtualbike" << characteristic.uuid() << newValue.toHex(' ');
}

void fakebike::createVirtualBike(bool forceClassicMode, DirconManager *existingDirconManager) {
    emit debug(QStringLiteral("creating virtual bike interface..."));
    // The advertising on Android has one callback for all: the old bike stops it, so it goes before the new one starts
    this->setVirtualDevice(nullptr, VIRTUAL_DEVICE_MODE::NONE);
    auto virtualBike = new virtualbike(this, noWriteResistance, noHeartService, 4, 1.0, forceClassicMode,
                                       existingDirconManager);
    connect(virtualBike, &virtualbike::changeInclination, this, &fakebike::changeInclinationRequested);
    connect(virtualBike, &virtualbike::ftmsCharacteristicChanged, this, &fakebike::ftmsCharacteristicChanged);
    this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
}

void fakebike::switchToClassicVirtualBikeBridge() {
    if (classicVirtualBridgeActive) {
        return;
    }

    classicVirtualBridgeActive = true;
    if (homeform::singleton()) {
        homeform::singleton()->setEchelonBridgeSwitchPromptRequested(false);
        homeform::singleton()->setToastRequested(QObject::tr("Switching to classic Bluetooth bridge"));
    }

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    QSettings settings;
    const bool cadence =
        settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    const bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    if (ios_peloton_workaround && cadence) {
        this->setVirtualDevice(nullptr, VIRTUAL_DEVICE_MODE::NONE);
        if (!h) {
            qDebug() << "ios_peloton_workaround activated!";
            h = new lockscreen();
        }
        h->virtualbike_ios();
        return;
    }
#endif
#endif

    DirconManager *existingDirconManager = nullptr;
    if (auto *virtualBike = dynamic_cast<virtualbike *>(VirtualBike())) {
        existingDirconManager = virtualBike->detachDirconManager();
    }

    createVirtualBike(true, existingDirconManager);
}

void fakebike::maybePromptForClassicBridge(bool virtualEchelonEnabled) {
    if (!virtualEchelonEnabled || classicVirtualBridgeActive || classicBridgePromptShown || Cadence.value() <= 0 ||
        !homeform::singleton()) {
        return;
    }

    classicBridgePromptShown = true;
    homeform::singleton()->setEchelonBridgeSwitchPromptRequested(true);
}

void fakebike::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0)
        percentage = 0;
    changeInclination(grade, percentage);
}

uint16_t fakebike::wattsFromResistance(double resistance) {
    return _ergTable.estimateWattage(Cadence.value(), resistance);
}

resistance_t fakebike::resistanceFromPowerRequest(uint16_t power) {
    return _ergTable.resistanceFromPowerRequest(power, Cadence.value(), maxResistance());
}


uint16_t fakebike::watts() { return m_watt.value(); }
bool fakebike::connected() { return true; }

double fakebike::maxGears() {
    return 24;
}

double fakebike::minGears() {
    return 1;
}
