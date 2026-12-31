#include "cscbike.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualrower.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QGuiApplication>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <math.h>
#include <cmath>
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#include <QLowEnergyConnectionParameters>
#endif
#include <chrono>
#include "homeform.h"

using namespace std::chrono_literals;

cscbike::cscbike(bool noWriteResistance, bool noHeartService, bool noVirtualDevice, SensorMode sensorMode) {
    this->sensorMode = sensorMode;
    wheelClock.start();
    batteryToastClock.start();
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->noVirtualDevice = noVirtualDevice;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &cscbike::update);
    refresh->start(200ms);
}

double cscbike::speedFromWheelRevolutions(uint32_t previousRevolutions, uint32_t currentRevolutions,
                                            uint16_t previousEventTime, uint16_t currentEventTime,
                                            double circumferenceMillimetres) {
    const uint32_t revolutionDelta = currentRevolutions - previousRevolutions;
    const uint16_t eventTimeDelta = currentEventTime - previousEventTime;
    if (!eventTimeDelta || !std::isfinite(circumferenceMillimetres) || circumferenceMillimetres <= 0.0)
        return 0.0;
    return double(revolutionDelta) * circumferenceMillimetres * 3.6864 / eventTimeDelta;
}

double cscbike::speedSensorPowerFromSpeed(double speed) {
    // A flat-road estimate: the game's gradient must never feed back into wheel-derived watts.
    if (!std::isfinite(speed) || speed <= 0.0)
        return 0.0;
    const double power = metric::calculatePowerFromSpeed(speed, 0.0);
    return std::isfinite(power) ? qBound(0.0, power, 65535.0) : 0.0;
}

double cscbike::WheelSpeedTracker::speedAt(qint64 nowMs) const {
    return initialized && nowMs >= lastMotionMs && nowMs - lastMotionMs <= 3000 ? speed : 0.0;
}

double cscbike::WheelSpeedTracker::observe(uint32_t revs, uint16_t ticks, double circumference, qint64 nowMs) {
    if (!initialized || nowMs < lastSampleMs || nowMs - lastSampleMs >= 60000 ||
        nowMs - lastMotionMs >= 60000) {
        initialized = true;
        revolutions = revs;
        eventTime = ticks;
        lastMotionMs = lastSampleMs = nowMs;
        speed = 0;
        return 0;
    }
    lastSampleMs = nowMs;
    if (revs == revolutions && ticks == eventTime)
        return speedAt(nowMs);
    const double next = cscbike::speedFromWheelRevolutions(revolutions, revs, eventTime, ticks, circumference);
    const bool validMotion = revs != revolutions && ticks != eventTime && next > 0.0 && next <= 200.0;
    revolutions = revs;
    eventTime = ticks;
    // A counter reset or corrupt frame must not create an enormous power spike.
    speed = validMotion ? next : 0.0;
    if (validMotion)
        lastMotionMs = nowMs;
    return speedAt(nowMs);
}

bool cscbike::speedModeUsesExternalCadence() const {
    QSettings settings;
    const QString name = settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString();
    return !name.isEmpty() && !name.startsWith(QStringLiteral("Disabled")) &&
           !bluetoothDevice.name().startsWith(name);
}

void cscbike::enableManualResistancePowerAdjustment(resistance_t resistance) {
    if (!jorotoBike && !useCustomResistancePowerTable()) {
        return;
    }

    resistance_t clampedResistance =
        jorotoBike ? qBound<resistance_t>(1, resistance, 15) : clampedCustomResistance(resistance);
    manualResistanceTarget = clampedResistance;
    manualResistancePowerAdjustmentActive = true;
    Resistance = clampedResistance;
    emit resistanceRead(Resistance.value());

    if (!manualResistancePowerAdjustmentToastShown && homeform::singleton()) {
        homeform::singleton()->setToastRequested(
            jorotoBike
                ? QObject::tr(
                      "Manual resistance power adjustment enabled: power now scales with the Resistance tile value.")
                : QObject::tr(
                      "Custom CSC power table enabled: power now follows the configured resistance/watt points."));
        manualResistancePowerAdjustmentToastShown = true;
    }
}

void cscbike::onManualResistanceAdjusted(resistance_t resistance) {
    enableManualResistancePowerAdjustment(resistance);
}

uint16_t cscbike::manualResistanceAdjustedWatts() {
    if (currentCadence().value() == 0) {
        return 0;
    }

    const double cadenceOnlyWatts = currentCadence().value() * 1.2;
    return qRound(cadenceOnlyWatts * manualResistancePowerMultiplier());
}

uint16_t cscbike::customResistanceAdjustedWatts(double cadence, resistance_t manualResistanceTarget) {
    if (cadence == 0) {
        return 0;
    }

    QSettings settings;
    const double resistanceLevel1 =
        settings.value(QZSettings::cscbike_custom_resistance_level_1,
                       QZSettings::default_cscbike_custom_resistance_level_1)
            .toDouble();
    const double watt1 =
        settings.value(QZSettings::cscbike_custom_watt_1, QZSettings::default_cscbike_custom_watt_1).toDouble();
    const double resistanceLevel2 =
        settings.value(QZSettings::cscbike_custom_resistance_level_2,
                       QZSettings::default_cscbike_custom_resistance_level_2)
            .toDouble();
    const double watt2 =
        settings.value(QZSettings::cscbike_custom_watt_2, QZSettings::default_cscbike_custom_watt_2).toDouble();
    const double resistance = clampedCustomResistance(manualResistanceTarget);

    if (resistanceLevel1 == resistanceLevel2) {
        return qMax(0, qRound((watt1 + watt2) / 2.0));
    }

    const double slope = (watt2 - watt1) / (resistanceLevel2 - resistanceLevel1);
    const double tableWatts = watt1 + ((resistance - resistanceLevel1) * slope);
    const double cadenceAdjustedWatts = tableWatts * cadence / 80.0;
    return qMax(0, qRound(cadenceAdjustedWatts));
}

resistance_t cscbike::customResistanceMax() {
    QSettings settings;
    const double resistanceLevel1 =
        settings.value(QZSettings::cscbike_custom_resistance_level_1,
                       QZSettings::default_cscbike_custom_resistance_level_1)
            .toDouble();
    const double resistanceLevel2 =
        settings.value(QZSettings::cscbike_custom_resistance_level_2,
                       QZSettings::default_cscbike_custom_resistance_level_2)
            .toDouble();
    return clampedCustomResistance(qRound(qMax(resistanceLevel1, resistanceLevel2)));
}

double cscbike::manualResistancePowerMultiplier() {
    const double normalizedResistance = (qBound(1, static_cast<int>(manualResistanceTarget), 15) - 1) / 14.0;
    return 1.0 + (normalizedResistance * normalizedResistance * 2.0);
}

bool cscbike::useCustomResistancePowerTable() {
    QSettings settings;
    return settings
        .value(QZSettings::cscbike_custom_resistance_power_table,
               QZSettings::default_cscbike_custom_resistance_power_table)
        .toBool();
}

resistance_t cscbike::clampedCustomResistance(resistance_t resistance) {
    QSettings settings;
    int resistanceMin =
        qRound(settings.value(QZSettings::zwift_erg_resistance_down,
                              QZSettings::default_zwift_erg_resistance_down)
                   .toDouble());
    int resistanceMax =
        qRound(settings.value(QZSettings::zwift_erg_resistance_up,
                              QZSettings::default_zwift_erg_resistance_up)
                   .toDouble());

    if (resistanceMin > resistanceMax) {
        qSwap(resistanceMin, resistanceMax);
    }

    return qBound(static_cast<resistance_t>(resistanceMin), resistance, static_cast<resistance_t>(resistanceMax));
}
/*
void cscbike::writeCharacteristic(uint8_t* data, uint8_t data_len, QString info, bool disable_log, bool
wait_for_response)
{
    QEventLoop loop;
    QTimer timeout;
    if(wait_for_response)
    {
        connect(gattCommunicationChannelService, SIGNAL(characteristicChanged(QLowEnergyCharacteristic,QByteArray)),
                &loop, SLOT(quit()));
        timeout.singleShot(300, &loop, SLOT(quit()));
    }
    else
    {
        connect(gattCommunicationChannelService, SIGNAL(characteristicWritten(QLowEnergyCharacteristic,QByteArray)),
                &loop, SLOT(quit()));
        timeout.singleShot(300, &loop, SLOT(quit()));
    }

    gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, QByteArray((const char*)data,
data_len));

    if(!disable_log)
        debug(" >> " + QByteArray((const char*)data, data_len).toHex(' ') + " // " + info);

    loop.exec();
}*/

void cscbike::publishBatteryToast() {
    auto *form = homeform::singleton();
    if (!form || QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;
    const int battery = batteryToastPolicy.take(batteryToastClock.elapsed(), true);
    if (battery >= 0)
        form->setToastRequested(QObject::tr("%1 Battery Level %2 %").arg(bluetoothDevice.name(), QString::number(battery)));
}

void cscbike::update() {
    publishBatteryToast();
    if (!m_control)
        return;
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    if (!noVirtualDevice) {
#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
            Heart = (uint8_t)KeepAwakeHelper::heart();
            debug("Current Heart: " + QString::number(Heart.value()));
        }
#endif
        if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
            update_hr_from_external();
        }
    }

    bool rogue_echo_bike = settings.value(QZSettings::rogue_echo_bike, QZSettings::default_rogue_echo_bike).toBool();
    
    if (isSpeedSensorBike()) {
        // Also expire speed/power when the peripheral stops notifying altogether.
        Speed = wheelSpeed.speedAt(wheelClock.elapsed());
        if (!speedModeUsesExternalCadence() && lastGoodCadence.msecsTo(QDateTime::currentDateTime()) > 3000)
            Cadence = 0;
        m_watt = speedSensorPowerFromSpeed(Speed.value());
    } else if (manualResistancePowerAdjustmentActive && jorotoBike) {
        m_watt = manualResistanceAdjustedWatts();
    } else if (manualResistancePowerAdjustmentActive && useCustomResistancePowerTable()) {
        m_watt = customResistanceAdjustedWatts(currentCadence().value(), manualResistanceTarget);
    } else if (rogue_echo_bike) {
        double rpm = currentCadence().value();
        m_watt = 0.000602337 * pow(rpm, 3.11762) + 32.6404;
    } else {
        // When cadence is zero, watts should be zero regardless of HR
        if (currentCadence().value() == 0) {
            m_watt = 0;
        } else {
            m_watt = wattFromHR(false);
        }
    }
    emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));

    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        emit disconnected();
        return;
    }

    if (initRequest) {
        initRequest = false;
    } else if (bluetoothDevice.isValid() &&
               m_control->state() == QLowEnergyController::DiscoveredState //&&
                                                                           // gattCommunicationChannelService &&
                                                                           // gattWriteCharacteristic.isValid() &&
                                                                           // gattNotify1Characteristic.isValid() &&
               /*initDone*/) {
        // Accessory CSC sensors must not update the main workout. Primary CSC bikes,
        // including JOROTO-BK-* and BGYM*, must do so even if the user hasn't
        // enabled "Cadence Sensor as a Bike". The constructor already identifies
        // this role via noVirtualDevice (true only for accessory instances).
        update_metrics(false, watts(), noVirtualDevice);

        if(lastGoodCadence.secsTo(QDateTime::currentDateTime()) > 5 && !charNotified) {
            readMethod = true;
            qDebug() << "no cadence for 5 secs, switching to reading method";
        }

        if(readMethod && cadenceService) {
            cadenceService->readCharacteristic(cadenceChar);
        }

        // updating the treadmill console every second
        if (sec1Update++ == (500 / refresh->interval())) {
            sec1Update = 0;
            // updateDisplay(elapsed);
        }

        if (requestResistance != -1) {
            if (requestResistance > 15) {
                requestResistance = 15;
            } else if (requestResistance == 0) {
                requestResistance = 1;
            }

            if (requestResistance != currentResistance().value()) {
                emit debug(QStringLiteral("writing resistance ") + QString::number(requestResistance));
                // forceResistance(requestResistance);
            }
            requestResistance = -1;
        }
        if (requestStart != -1) {
            emit debug(QStringLiteral("starting..."));

            // btinit();

            requestStart = -1;
            emit bikeStarted();
        }
        if (requestStop != -1) {
            emit debug(QStringLiteral("stopping..."));
            // writeCharacteristic(initDataF0C800B8, sizeof(initDataF0C800B8), "stop tape");
            requestStop = -1;
        }
    }
}

void cscbike::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void cscbike::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    processMeasurement(characteristic.uuid(), newValue);
}

void cscbike::processMeasurement(const QBluetoothUuid &uuid, const QByteArray &newValue) {
    QDateTime now = QDateTime::currentDateTime();
    qDebug() << "characteristicChanged << " << uuid << newValue.toHex(' ') << newValue.length();
    QSettings settings;
    // QString heartRateBeltName = //unused QString
    // settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    uint16_t _LastCrankEventTime = 0;
    double _CrankRevs = 0;
    uint16_t _LastWheelEventTime = 0;
    uint32_t _WheelRevs = 0;

    charNotified = true;

    if (uuid == QBluetoothUuid((quint16)0x2A19)) {
        const int battery = newValue.isEmpty() ? -1 : static_cast<quint8>(newValue.at(0));
        if (batteryToastPolicy.observe(battery)) {
            qDebug() << QStringLiteral("battery: ") << battery;
            publishBatteryToast();
        }
        return;
    }

    bool cyclingPowerMeasurement = uuid == QBluetoothUuid::CyclingPowerMeasurement;
    if (uuid != QBluetoothUuid((quint16)0x2A5B) && !cyclingPowerMeasurement) {
        return;
    }

    lastPacket = newValue;

    bool CrankPresent = false;
    bool WheelPresent = false;
    if (cyclingPowerMeasurement) {
        if (newValue.length() < 4) {
            return;
        }

        uint16_t flags = (((uint16_t)((uint8_t)newValue.at(1)) << 8) | (uint16_t)((uint8_t)newValue.at(0)));
        CrankPresent = (flags & 0x20) == 0x20;
        if (!CrankPresent) {
            return;
        }

        uint8_t index = 4;
        if ((flags & 0x01) == 0x01) {
            index += 1; // pedal power balance
        }
        if ((flags & 0x04) == 0x04) {
            index += 2; // accumulated torque
        }
        if ((flags & 0x10) == 0x10) {
            index += 6; // wheel revolutions and wheel event time
        }
        if (newValue.length() < index + 4) {
            return;
        }

        _CrankRevs = (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
        _LastCrankEventTime =
            (((uint16_t)((uint8_t)newValue.at(index + 3)) << 8) | (uint16_t)((uint8_t)newValue.at(index + 2)));
    } else {
        if (newValue.isEmpty())
            return;
        CrankPresent = (newValue.at(0) & 0x02) == 0x02;
        WheelPresent = (newValue.at(0) & 0x01) == 0x01;
        if (newValue.size() < 1 + (WheelPresent ? 6 : 0) + (CrankPresent ? 4 : 0))
            return;
    }
    qDebug() << QStringLiteral("CrankPresent: ") << CrankPresent;
    qDebug() << QStringLiteral("WheelPresent: ") << WheelPresent;

    uint8_t index = 1;

    if (WheelPresent) {
        _WheelRevs =
            (((uint32_t)((uint8_t)newValue.at(index + 3)) << 24) | ((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
             ((uint32_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint32_t)((uint8_t)newValue.at(index)));
        emit debug(QStringLiteral("Current Wheel Revs: ") + QString::number(_WheelRevs));
        index += 4;

        _LastWheelEventTime =
            (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
        emit debug(QStringLiteral("Current Wheel Event Time: ") + QString::number(_LastWheelEventTime));
        index += 2;
    }
    if (CrankPresent && !cyclingPowerMeasurement) {
        _CrankRevs = (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
        emit debug(QStringLiteral("Current Crank Revs: ") + QString::number(_CrankRevs));
        index += 2;
        _LastCrankEventTime =
            (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
        emit debug(QStringLiteral("Current Crank Event Time: ") + QString::number(_LastCrankEventTime));
    }
    if (cyclingPowerMeasurement) {
        emit debug(QStringLiteral("Current Crank Revs: ") + QString::number(_CrankRevs));
        emit debug(QStringLiteral("Current Crank Event Time: ") + QString::number(_LastCrankEventTime));
    }

    if (isSpeedSensorBike()) {
        // Only CSC (1/1024 s) supplies wheel speed here; Cycling Power uses
        // a different wheel timestamp scale and must not corrupt this baseline.
        if (WheelPresent) {
            const double circumference =
                settings.value(QZSettings::gear_circumference, QZSettings::default_gear_circumference).toDouble();
            Speed = wheelSpeed.observe(_WheelRevs, _LastWheelEventTime, circumference, wheelClock.elapsed());
        } else {
            Speed = wheelSpeed.speedAt(wheelClock.elapsed());
        }
        m_watt = speedSensorPowerFromSpeed(Speed.value());

        // A separate cadence accessory writes Cadence through bike::cadenceSensor.
        // Never overwrite that value with the wheel sensor's missing crank data.
        if (!speedModeUsesExternalCadence() && CrankPresent && !cyclingPowerMeasurement) {
            const uint16_t revs = static_cast<uint16_t>(_CrankRevs);
            const uint16_t deltaRevs = revs - oldCrankRevs;
            const uint16_t deltaTime = _LastCrankEventTime - oldLastCrankEventTime;
            if (speedModeCrankInitialized && deltaRevs && deltaTime) {
                const double rpm = double(deltaRevs) * 1024.0 * 60.0 / deltaTime;
                if (rpm < 256.0) {
                    Cadence = rpm;
                    lastGoodCadence = now;
                }
            }
            speedModeCrankInitialized = true;
            oldCrankRevs = revs;
            oldLastCrankEventTime = _LastCrankEventTime;
            emit cadenceChanged(Cadence.value());
        }
    } else {
        // CSC Combo Sensor Fallback Logic
        //
        // Some combo sensors (e.g., Giant Combo) advertise both speed and cadence capabilities
        // by setting CrankPresent=true in the CSC flags byte, but only transmit valid wheel data
        // while sending crank data as zeros. This happens when:
        // 1. The sensor supports dual mode (speed+cadence) but only speed sensor is mounted
        // 2. The cadence sensor is not activated/calibrated
        // 3. Firmware always sets CrankPresent flag regardless of actual crank sensor status
        //
        // In these cases, we use wheel revolutions as a fallback to calculate cadence.
        // This works when the wheel circumference is set to a small value (e.g., 20cm for
        // indoor trainers), which effectively converts wheel RPM to a cadence-like metric.
        //
        // Note: When using wheel revs as cadence, the calculated RPM can exceed 256 (the
        // typical limit for real crank cadence). For example, with 20cm wheel circumference
        // at 12.5 km/h, wheel RPM ≈ 1000. The validation logic below accounts for this.
        if ((!CrankPresent || _CrankRevs == 0) && WheelPresent) {
            CrankRevs = _WheelRevs;
            LastCrankEventTime = _LastWheelEventTime;
        } else {
            CrankRevs = _CrankRevs;
            LastCrankEventTime = _LastCrankEventTime;
        }

        int32_t deltaT = LastCrankEventTime - oldLastCrankEventTime;
        if (deltaT < 0) {
            deltaT = LastCrankEventTime + 65536 - oldLastCrankEventTime;
        }

        // The first packet has the turns counted before: only a start to count from. The same for the first turn after a
        // minute, because the time of the sensor starts again every 64 seconds
        const bool revsKnown = lastRevsChanged.isValid() && lastRevsChanged.msecsTo(now) < 60000;
        if (!lastRevsChanged.isValid() || CrankRevs != oldCrankRevs)
            lastRevsChanged = now;
        if (revsKnown && CrankRevs != oldCrankRevs && deltaT) {
            double cadence = ((CrankRevs - oldCrankRevs) / deltaT) * 1024 * 60;

            // Cadence Validation Logic
            //
            // Normal cadence validation applies a 256 RPM limit for real crank sensors (no human
            // can pedal faster than 256 RPM). However, when using wheel revs as fallback
            // (_CrankRevs == 0), we bypass this limit because:
            // - Wheel RPM with small circumferences (e.g., 20cm) can legitimately exceed 256
            // - Example: 12.5 km/h with 20cm circumference = ~1042 wheel RPM
            // - This high RPM represents wheel rotation rate, not actual pedaling cadence
            //
            // The condition breakdown:
            // Part 1: (cadence >= 0 && (cadence < 256 || _CrankRevs == 0) && CrankPresent)
            //         - For real crank data: applies 256 RPM limit
            //         - For wheel fallback: no limit when _CrankRevs == 0
            // Part 2: (cadence >= 0 && !CrankPresent && WheelPresent)
            //         - Pure speed sensors with no crank capability
            //         - The count can go back: the sensor starts from 0 again, or the wheel turns backwards
            if ((cadence >= 0 && (cadence < 256 || _CrankRevs == 0) && CrankPresent) ||
                (cadence >= 0 && !CrankPresent && WheelPresent))
                Cadence = cadence;
            lastGoodCadence = now;
        } else if (lastGoodCadence.msecsTo(now) > 2000) {
            Cadence = 0;
        }
        emit cadenceChanged(Cadence.value());
        emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));

        oldLastCrankEventTime = LastCrankEventTime;
        oldCrankRevs = CrankRevs;

        if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
            Speed = Cadence.value() *
                    settings.value(QZSettings::cadence_sensor_speed_ratio, QZSettings::default_cadence_sensor_speed_ratio)
                        .toDouble();
        } else {
            Speed = metric::calculateSpeedFromPower(
                watts(), Inclination.value(), Speed.value(),
                fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
        }
    }
    emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));

    const qint64 packetIntervalMs = lastRefreshCharacteristicChanged.msecsTo(now);
    // Do not integrate a long disconnected/idle period into the new session.
    const qint64 distanceIntervalMs = isSpeedSensorBike() ? qBound<qint64>(0, packetIntervalMs, 3000)
                                                        : packetIntervalMs;
    Distance += Speed.value() / 3600000.0 * double(distanceIntervalMs);
    emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

    double ac = 0.01243107769;
    double bc = 1.145964912;
    double cc = -23.50977444;

    double ar = 0.1469553975;
    double br = -5.841344538;
    double cr = 97.62165482;

    if (Cadence.value() > 0) {
        m_pelotonResistance =
            (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                       (cr - (m_watt.value() * 132.0 /
                                              (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
               br) /
              (2.0 * ar)) *
             settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
            settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();
        if (manualResistancePowerAdjustmentActive) {
            Resistance = manualResistanceTarget;
        } else {
            Resistance = m_pelotonResistance;
        }
    } else {
        m_pelotonResistance = 0;
        Resistance = manualResistancePowerAdjustmentActive ? manualResistanceTarget : 0;
    }
    emit resistanceRead(Resistance.value());

    if (watts())
        KCal +=
            ((metric::cyclingCaloriesPerMinute(((double)watts()), settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) /
             (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                            now))));
    emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    lastRefreshCharacteristicChanged = now;

    if (!noVirtualDevice) {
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

    emit debug(QStringLiteral("Current CrankRevs: ") + QString::number(CrankRevs));
    emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime));

    if (m_control && m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }
}

void cscbike::stateChanged(QLowEnergyService::ServiceState state) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    QBluetoothUuid CyclingSpeedAndCadence(QBluetoothUuid::CyclingSpeedAndCadence);
    QBluetoothUuid CyclingPower(QBluetoothUuid::CyclingPower);
    QBluetoothUuid Battery(QBluetoothUuid::BatteryService);
    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        qDebug() << QStringLiteral("stateChanged") << s->serviceUuid() << s->state();
#ifdef Q_OS_WINDOWS
        qDebug() << "windows workaround, check only cycling sensor services"
                 << (s->serviceUuid() == CyclingSpeedAndCadence || s->serviceUuid() == CyclingPower);
        if (s->serviceUuid() == CyclingSpeedAndCadence || s->serviceUuid() == CyclingPower)
#endif
        {
            if (s->state() != QLowEnergyService::ServiceDiscovered && s->state() != QLowEnergyService::InvalidService) {
                qDebug() << QStringLiteral("not all services discovered");
                return;
            }
        }
    }

    qDebug() << QStringLiteral("all services discovered!");

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (s->state() == QLowEnergyService::ServiceDiscovered) {

            if (s->serviceUuid() == CyclingSpeedAndCadence || s->serviceUuid() == CyclingPower) {
                qDebug() << "Cycling cadence service found" << s->serviceUuid();
                cadenceService = s;
            }

            if (s->serviceUuid() != CyclingSpeedAndCadence && s->serviceUuid() != CyclingPower &&
                s->serviceUuid() != Battery) {
                //  No data from sensors and avatar won’t move in Zwift (even when data showed on first try) (Issue
                //  #2178)
                qDebug() << "avoid unwaned service";
                continue;
            }

            // establish hook into notifications
            connect(s, &QLowEnergyService::characteristicChanged, this, &cscbike::characteristicChanged);
            connect(s, &QLowEnergyService::characteristicWritten, this, &cscbike::characteristicWritten);
            connect(s, &QLowEnergyService::characteristicRead, this, &cscbike::characteristicRead);
            connect(
                s, static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &cscbike::errorService);
            connect(s, &QLowEnergyService::descriptorWritten, this, &cscbike::descriptorWritten);
            connect(s, &QLowEnergyService::descriptorRead, this, &cscbike::descriptorRead);

            qDebug() << s->serviceUuid() << QStringLiteral("connected!");

            auto characteristics_list = s->characteristics();
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                if (c.uuid() == QBluetoothUuid((quint16)0x2A5B) ||
                    c.uuid() == QBluetoothUuid::CyclingPowerMeasurement) {
                    qDebug() << "Cycling cadence characteristic found" << c.uuid();
                    cadenceChar = c;
                }
                qDebug() << QStringLiteral("char uuid") << c.uuid() << QStringLiteral("handle") << c.handle() << QStringLiteral("properties") << c.properties();
                auto descriptors_list = c.descriptors();
                for (const QLowEnergyDescriptor &d : qAsConst(descriptors_list)) {
                    qDebug() << QStringLiteral("descriptor uuid") << d.uuid() << QStringLiteral("handle") << d.handle();
                }

                if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify) {
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("notification subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Indicate) ==
                           QLowEnergyCharacteristic::Indicate) {
                    QByteArray descriptor;
                    descriptor.append((char)0x02);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("indication subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Read) == QLowEnergyCharacteristic::Read) {
                    // s->readCharacteristic(c);
                    // qDebug() << s->serviceUuid() << c.uuid() << "reading!";
                }
            }
        }
    }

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
        if (ios_peloton_workaround && cadence) {
            qDebug() << "ios_peloton_workaround activated!";
            h = new lockscreen();
            h->virtualbike_ios();
        } else
#endif
#endif
            if (virtual_device_enabled) {
            if (virtual_device_rower) {
                emit debug(QStringLiteral("creating virtual rower interface..."));
                auto virtualRower = new virtualrower(this, noWriteResistance, noHeartService);
                this->setVirtualDevice(virtualRower, VIRTUAL_DEVICE_MODE::ALTERNATIVE);
            } else {
                emit debug(QStringLiteral("creating virtual bike interface..."));
                auto virtualBike = new virtualbike(this, noWriteResistance, noHeartService);
                connect(virtualBike, &virtualbike::changeInclination, this, &cscbike::changeInclination);
                // connect(virtualBike,&virtualbike::debug ,this,&cscbike::debug);
                this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
            }
        }
    }
    firstStateChanged = 1;
    // ********************************************************************************************************
}

void cscbike::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + QStringLiteral(" ") + newValue.toHex(' '));

    initRequest = true;
    emit connectedAndDiscovered();
}

void cscbike::descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorRead ") << descriptor.name() << descriptor.uuid() << newValue.toHex(' ');
}

void cscbike::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void cscbike::characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicRead ") << characteristic.uuid() << newValue.toHex(' ');

    characteristicChanged(characteristic, newValue);
}

void cscbike::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

#ifdef Q_OS_ANDROID
    QLowEnergyConnectionParameters c;
    c.setIntervalRange(24, 40);
    c.setLatency(0);
    c.setSupervisionTimeout(420);
    m_control->requestConnectionUpdate(c);
#endif
    auto services_list = m_control->services();
    for (const QBluetoothUuid &s : qAsConst(services_list)) {
#ifdef Q_OS_WINDOWS
        QBluetoothUuid CyclingSpeedAndCadence(QBluetoothUuid::CyclingSpeedAndCadence);
        QBluetoothUuid CyclingPower(QBluetoothUuid::CyclingPower);
        qDebug() << "windows workaround, check only cycling sensor services" << s << CyclingSpeedAndCadence
                 << CyclingPower << (s == CyclingSpeedAndCadence || s == CyclingPower);
        if (s == CyclingSpeedAndCadence || s == CyclingPower)
#endif
        {
            gattCommunicationChannelService.append(m_control->createServiceObject(s));
            connect(gattCommunicationChannelService.constLast(), &QLowEnergyService::stateChanged, this,
                    &cscbike::stateChanged);
            gattCommunicationChannelService.constLast()->discoverDetails();
        }
    }
}

void cscbike::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("cscbike::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void cscbike::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("cscbike::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void cscbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        bluetoothDevice = device;
        jorotoBike = bluetoothDevice.name().toUpper().startsWith(QStringLiteral("JOROTO-BK-"));

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &cscbike::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &cscbike::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &cscbike::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &cscbike::controllerStateChanged);

        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, [this](QLowEnergyController::Error error) {
                    Q_UNUSED(error);
                    Q_UNUSED(this);
                    emit debug(QStringLiteral("Cannot connect to remote device."));
                    emit disconnected();
                });
        connect(m_control, &QLowEnergyController::connected, this, [this]() {
            Q_UNUSED(this);
            emit debug(QStringLiteral("Controller connected. Search services..."));
            m_control->discoverServices();
        });
        connect(m_control, &QLowEnergyController::disconnected, this, [this]() {
            Q_UNUSED(this);
            emit debug(QStringLiteral("LowEnergy controller disconnected"));
            emit disconnected();
        });

        // Connect
        m_control->connectToDevice();
        return;
    }
}

bool cscbike::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

uint16_t cscbike::watts() {
    if (!isSpeedSensorBike() && currentCadence().value() == 0) {
        return 0;
    }

    return m_watt.value();
}

void cscbike::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << "controllerStateChanged" << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        batteryToastPolicy.invalidateLatest();
        qDebug() << "trying to connect back again...";
        initDone = false;
        if (isSpeedSensorBike()) {
            wheelSpeed = WheelSpeedTracker{};
            speedModeCrankInitialized = false;
            Speed = 0;
            m_watt = 0;
            lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
        }
        connectBackLater();
    }
}
