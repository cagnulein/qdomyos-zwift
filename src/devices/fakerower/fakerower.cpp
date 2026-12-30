#include "fakerower.h"
#include "virtualdevices/virtualbike.h"
#include "homeform.h"
#include "virtualdevices/virtualrower.h"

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

fakerower::fakerower(bool noWriteResistance, bool noHeartService, bool noVirtualDevice) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->noVirtualDevice = noVirtualDevice;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &fakerower::update);
    refresh->start(200ms);

    QTimer::singleShot(5000, this, []() {
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(
                QCoreApplication::translate("main", "Fake device (%1) is active. If this was unintentional, disable it in Settings.")
                    .arg(QCoreApplication::translate("main", "Rower")));
        }
    });
}

void fakerower::update() {
    QSettings settings;
    QDateTime now = QDateTime::currentDateTime();
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    update_metrics(false, watts());

    const qint64 sinceLastUpdate = lastRefreshCharacteristicChanged.msecsTo(now);
    WorkoutReplay::Sample sample;
    const WorkoutReplay::State replay = replayWorkout(sinceLastUpdate, &sample);
    if (replay != WorkoutReplay::INACTIVE) {
        // the replayed workout drives the rower, the requests of the app on the virtual device do not
        if (sample.speed < 0)
            Speed = 0;
        StrokesCount += Cadence.value() * (double)sinceLastUpdate / 60000;
        if (replay == WorkoutReplay::FINISHED_NOW && homeform::singleton())
            homeform::singleton()->replayFinished();
    } else if (paused && RequestedPower.value() != -1) {
        // the rower stops rowing while the workout is paused or stopped; on resume the requested
        // power drives the rower again. Without a request the values come from the sensors: kept
        m_watt = 0;
        Cadence = 0;
        Speed = 0;
    } else if (RequestedPower.value() != -1) {
        m_watt = (double)RequestedPower.value() * (1.0 + (((double)rand() / RAND_MAX) * 0.4 - 0.2));
        if (RequestedPower.value() > 0) {
            // strokes per minute: drifts by up to 0.5 per update inside the usual range of indoor rowing
            Cadence = qBound(20.0, Cadence.value() + static_cast<double>(rand()) / RAND_MAX - 0.5, 28.0);
            // the inverse of calculateWattsFromPace(): watts = 2.8 * (m/s)^3
            Speed = cbrt(RequestedPower.value() / 2.8) * 3.6;
        } else {
            Cadence = 0;
            Speed = 0;
        }
        StrokesCount += (Cadence.value()) *
                        ((double)lastRefreshCharacteristicChanged.msecsTo(now)) / 60000;

        emit debug(QStringLiteral("writing power ") + QString::number(RequestedPower.value()));
        //requestPower = -1;
    }


    Distance += ((Speed.value() / (double)3600.0) /
                 ((double)1000.0 / (double)(lastRefreshCharacteristicChanged.msecsTo(QDateTime::currentDateTime()))));
    lastRefreshCharacteristicChanged = now;

    // ******************************************* virtual bike init *************************************
    if (!firstStateChanged && !this->hasVirtualDevice() && !noVirtualDevice
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        && !h
#endif
#endif
    ) {
        QSettings settings;
        bool virtual_device_enabled =
            settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
        bool virtual_device_rower =
            settings.value(QZSettings::virtual_device_rower, QZSettings::default_virtual_device_rower).toBool();
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        bool cadence =
            settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
        bool ios_peloton_workaround =
            settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
        bool virtual_device_echelon =
            settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
        if (ios_peloton_workaround && cadence && !virtual_device_rower && !virtual_device_echelon) {
            qDebug() << "ios_peloton_workaround activated!";
            h = new lockscreen();
            h->virtualbike_ios();
        } else
#endif
#endif
            if (virtual_device_enabled) {
            if (!virtual_device_rower) {
                qDebug() << QStringLiteral("creating virtual bike interface...");
                auto virtualBike = new virtualbike(this, noWriteResistance, noHeartService, 0, 1);
                // connect(virtualBike,&virtualbike::debug ,this,&echelonrower::debug);
                this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
            } else {
                qDebug() << QStringLiteral("creating virtual rower interface...");
                auto virtualRower = new virtualrower(this, noWriteResistance, noHeartService);
                // connect(virtualRower,&virtualrower::debug ,this,&echelonrower::debug);
                this->setVirtualDevice(virtualRower, VIRTUAL_DEVICE_MODE::PRIMARY);
            }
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
        bool virtual_device_echelon =
            settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
        if (ios_peloton_workaround && cadence && h && firstStateChanged && !virtual_device_echelon) {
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
}

void fakerower::ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    QByteArray b = newValue;
    qDebug() << "routing FTMS packet to the bike from virtualbike" << characteristic.uuid() << newValue.toHex(' ');
}

void fakerower::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0)
        percentage = 0;
    changeInclination(grade, percentage);
}

bool fakerower::connected() { return true; }
