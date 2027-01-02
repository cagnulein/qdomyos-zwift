#include "devices/ftmsrower/ftmsrower.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualtreadmill.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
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

using namespace std::chrono_literals;

ftmsrower::ftmsrower(bool noWriteResistance, bool noHeartService) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &ftmsrower::update);
    refresh->start(200ms);
}

void ftmsrower::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                    bool wait_for_response) {
    if (!gattFTMSService || !gattWriteCharControlPointId.isValid()) {
        qDebug() << QStringLiteral("gattWriteCharControlPointId or gattFTMSService not valid!!");
        return;
    }

    QEventLoop loop;
    QTimer timeout;
    if (wait_for_response) {
        connect(gattFTMSService, &QLowEnergyService::characteristicChanged, &loop, &QEventLoop::quit);
        timeout.singleShot(300ms, &loop, &QEventLoop::quit);
    } else {
        connect(gattFTMSService, &QLowEnergyService::characteristicWritten, &loop, &QEventLoop::quit);
        timeout.singleShot(300ms, &loop, &QEventLoop::quit);
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    gattFTMSService->writeCharacteristic(gattWriteCharControlPointId, *writeBuffer);

    if (!disable_log) {
        emit debug(QStringLiteral(" >> ") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + info);
    }

    loop.exec();
}

void ftmsrower::clearStats() {
    rower::clearStats();
    lastPowerDerivedDistance = QDateTime();
    resetCalibratedDistanceClock();
    if (PM5 || pm5StrokeSource != PM5StrokeSource::None)
        StrokesCount.clear(true);
}

bool ftmsrower::usesCalibratedDistance() const {
    // The PM5 can also use its non-FTMS fallback; leave that path unchanged.
    QSettings settings;
    return !PM5 && settings.value(QZSettings::ftms_rower_calibrated_distance,
                                 QZSettings::default_ftms_rower_calibrated_distance).toBool();
}

void ftmsrower::resetCalibratedDistanceClock() {
    calibratedDistanceTimestamp = QDateTime();
    calibratedDistancePreviousSpeed = 0.0;
}

void ftmsrower::setPaused(bool p) {
    if (p != isPaused())
        resetCalibratedDistanceClock();
    rower::setPaused(p);
}

void ftmsrower::updateCalibratedDistance(const QDateTime &now) {
    if (!usesCalibratedDistance() || isPaused()) {
        resetCalibratedDistanceClock();
        return;
    }
    const double speed = Speed.value(); // metric already applies gain and offset
    const qint64 elapsedMs = calibratedDistanceTimestamp.isValid()
                                ? calibratedDistanceTimestamp.msecsTo(now) : 0;
    // Integrate the previous sample over its observed interval, not over disconnects.
    if (elapsedMs > 0 && elapsedMs <= 3000 && calibratedDistancePreviousSpeed > 0.0)
        Distance += calibratedDistancePreviousSpeed * elapsedMs / 3600000.0;
    calibratedDistanceTimestamp = now;
    calibratedDistancePreviousSpeed = std::isfinite(speed) && speed > 0.0 ? speed : 0.0;
}

void ftmsrower::updatePM5StrokeCount(uint16_t raw, PM5StrokeSource source) {
    // Both services can report the same strokes. Keep the first source that sends a count.
    if (pm5StrokeSource != PM5StrokeSource::None && pm5StrokeSource != source)
        return;

    const uint32_t delta = raw < pm5LastRawStrokeCount ? raw : raw - pm5LastRawStrokeCount;
    pm5LastRawStrokeCount = raw;
    pm5StrokeSource = source;
    StrokesCount.setConsoleCounter(raw);
    // Stroke count and RowState arrive in separate notifications.
    if (delta > 0) {
        // set as a whole, not +=: the first one is a total of the console (metric::firstTotal())
        StrokesCount = StrokesCount.counter() + delta;
        lastStroke = QDateTime::currentDateTime();
    }
}

void ftmsrower::forceResistance(resistance_t requestResistance) {

    uint8_t write[] = {FTMS_SET_TARGET_RESISTANCE_LEVEL, 0x00};
    write[1] = ((uint8_t)(requestResistance * 10));
    writeCharacteristic(write, sizeof(write), QStringLiteral("forceResistance ") + QString::number(requestResistance));
    if(NORDLYS)
        Resistance = requestResistance; // Nordlys does not report back the resistance so we set it here
}

void ftmsrower::update() {
    if (m_control->state() == QLowEnergyController::UnconnectedState) {

        emit disconnected();
        return;
    }

    if (initRequest) {
        if(I_ROWER || SF_RW || ROWER || MRK_R06 || ICONSOLE_PLUS) {
            uint8_t write[] = {FTMS_REQUEST_CONTROL};
            writeCharacteristic(write, sizeof(write), "start", false, true);

            uint8_t write1[] = {FTMS_START_RESUME};
            writeCharacteristic(write1, sizeof(write1), "start simulation", false, true);
        } else {
            uint8_t write[] = {FTMS_START_RESUME};
            writeCharacteristic(write, sizeof(write), "start simulation", false, true);
        }

        initRequest = false;
    } else if (bluetoothDevice.isValid() &&

               m_control->state() == QLowEnergyController::DiscoveredState //&&
                                                                           // gattCommunicationChannelService &&
                                                                           // gattWriteCharacteristic.isValid() &&
                                                                           // gattNotify1Characteristic.isValid() &&
               /*initDone*/) {

        update_metrics(false, watts());

        // updating the treadmill console every second
        if (sec1Update++ == (500 / refresh->interval())) {

            sec1Update = 0;
            // updateDisplay(elapsed);
        }

        if (requestResistance != -1) {
            const bool mrkR26 = bluetoothDevice.name().trimmed().toUpper().startsWith(QStringLiteral("MRK-R26-"));
            if (mrkR26) {
                requestResistance = qBound<resistance_t>(1, requestResistance, 18);
            } else {
                if (requestResistance > 100) {
                    requestResistance = 100;
                } // TODO, use the bluetooth value
                else if (requestResistance == 0) {
                    requestResistance = 1;
                }
            }

            if (requestResistance != currentResistance().value()) {
                if (mrkR26) {
                    Resistance = requestResistance;
                    emit resistanceRead(Resistance.value());
                    emit debug(QStringLiteral("MRK-R26 manual resistance set to ") + QString::number(Resistance.value()));
                } else {
                    emit debug(QStringLiteral("writing resistance ") + QString::number(requestResistance));

                    forceResistance(requestResistance);
                }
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

void ftmsrower::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void ftmsrower::parseConcept2Data(const QBluetoothUuid &uuid, const QByteArray &newValue) {
    QDateTime now = QDateTime::currentDateTime();
    QSettings settings;
    
    QString charUuid = uuid.toString();
    
    if (charUuid == QStringLiteral("{ce060031-43e5-11e4-916c-0800200c9a66}")) {
        // Parse characteristic CE060031 - Based on go-row implementation
        if (newValue.length() >= 10) {
            // Extract RowState from byte 9 - this indicates if user is actively rowing
            pm5RowState = (uint8_t)newValue.at(9);
            pm5RowStateReceived = true; // Mark that we've received RowState at least once

            emit debug(QStringLiteral("PM5 CE060031 RAW: ") + newValue.toHex(' ') +
                      QStringLiteral(" RowState: ") + QString::number(pm5RowState));
        }
    }
    else if (charUuid == QStringLiteral("{ce060032-43e5-11e4-916c-0800200c9a66}")) {
        // Parse characteristic CE060032 - Based on go-row implementation
        if (newValue.length() >= 7) {
            // Extract cadence (SPM) from byte 5
            uint8_t spm = (uint8_t)newValue.at(5);
            if (spm > 0) {
                // Only check RowState if we've received it at least once
                if (!pm5RowStateReceived || pm5RowState != 0) {
                    Cadence = spm;
                    lastStroke = now;
                }
            }
            // Zero cadence if RowState indicates not rowing (and we've received RowState)
            if (pm5RowStateReceived && pm5RowState == 0) {
                Cadence = 0;
            }

            // Extract speed from bytes 3-4 (little endian) in 0.001m/s
            uint16_t speedRaw = ((uint8_t)newValue.at(4) << 8) | (uint8_t)newValue.at(3);
            if (speedRaw > 0) {
                // Only check RowState if we've received it at least once
                if (!pm5RowStateReceived || pm5RowState != 0) {
                    Speed = (speedRaw * 0.001) * 3.6; // Convert m/s to km/h
                }
            }
            // Zero speed if RowState indicates not rowing (and we've received RowState)
            if (pm5RowStateReceived && pm5RowState == 0) {
                Speed = 0;
            }

            emit debug(QStringLiteral("PM5 CE060032 RAW: ") + newValue.toHex(' ') +
                      QStringLiteral(" Cadence: ") + QString::number(Cadence.value()) +
                      QStringLiteral(" Speed: ") + QString::number(Speed.value()) +
                      QStringLiteral(" RowState: ") + QString::number(pm5RowState));
        }
    }
    else if (charUuid == QStringLiteral("{ce060033-43e5-11e4-916c-0800200c9a66}")) {
        // Parse characteristic CE060033 - Additional data
        if (newValue.length() >= 20) {
            emit debug(QStringLiteral("PM5 CE060033 RAW: ") + newValue.toHex(' '));
        }
    }
    else if (charUuid == QStringLiteral("{ce060036-43e5-11e4-916c-0800200c9a66}")) {
        // Parse characteristic CE060036 - Power and stroke count (based on go-row implementation)
        if (newValue.length() >= 9) {
            const uint16_t strokeCount = (static_cast<uint8_t>(newValue.at(8)) << 8) |
                                         static_cast<uint8_t>(newValue.at(7));
            updatePM5StrokeCount(strokeCount, PM5StrokeSource::Concept2);

            // Extract power from bytes 3-4 (little endian)
            uint16_t power = ((uint8_t)newValue.at(4) << 8) | (uint8_t)newValue.at(3);
            if (power > 0) {
                // Only check RowState if we've received it at least once
                if (!pm5RowStateReceived || pm5RowState != 0) {
                    m_watt = power;
                }
            }
            // Zero power if RowState indicates not rowing (and we've received RowState)
            if (pm5RowStateReceived && pm5RowState == 0) {
                m_watt = 0;
            }

            emit debug(QStringLiteral("PM5 CE060036 RAW: ") + newValue.toHex(' ') +
                      QStringLiteral(" Power: ") + QString::number(m_watt.value()) +
                      QStringLiteral(" Stroke Count: ") + QString::number(StrokesCount.value()) +
                      QStringLiteral(" RowState: ") + QString::number(pm5RowState));
        }
    }
    else if (charUuid == QStringLiteral("{ce060035-43e5-11e4-916c-0800200c9a66}")) {
        // Parse characteristic CE060035 - Stroke data including drive length (stroke length)
        if (newValue.length() >= 7) {
            // Extract drive length (stroke length) from byte 6 - 0.01 meters LSB, max 2.55m
            uint8_t driveLengthRaw = (uint8_t)newValue.at(6);
            if (driveLengthRaw > 0) {
                // Convert from 0.01m units to meters
                double strokeLengthMeters = driveLengthRaw * 0.01;
                StrokesLength = strokeLengthMeters;
            }
            
            emit debug(QStringLiteral("PM5 CE060035 RAW: ") + newValue.toHex(' ') +
                      QStringLiteral(" Stroke Length: ") + QString::number(StrokesLength.value()) +
                      QStringLiteral("m RowState: ") + QString::number(pm5RowState));
        }
    }
    
    // Update calories based on power if available
    if (m_watt.value() > 0) {
        KCal += ((((0.048 * ((double)m_watt.value()) + 1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(now))));
    }
    
    // Update crank revolutions for virtual device compatibility
    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }
    
    lastRefreshCharacteristicChanged = now;

    // Apply RowState logic after all characteristics processing (fallback safety check)
    // Only apply if we've received RowState at least once to avoid zeroing values at startup
    if (PM5 && pm5RowStateReceived && pm5RowState == 0) {
        m_watt = 0;
        Cadence = 0;
        Speed = 0;
    }
    
    // Update metrics for virtual device
    update_metrics(false, m_watt.value());
    
    emit debug(QStringLiteral("PM5 Metrics - Cadence: ") + QString::number(Cadence.value()) +
              QStringLiteral(" Speed: ") + QString::number(Speed.value()) +
              QStringLiteral(" Power: ") + QString::number(m_watt.value()) +
              QStringLiteral(" Distance: ") + QString::number(Distance.value()) +
              QStringLiteral(" Calories: ") + QString::number(KCal.value()) +
              QStringLiteral(" RowState: ") + QString::number(pm5RowState));
}

double ftmsrower::correctedInstantPace(const QString &deviceName, double pace) {
    // MRK-CRYDN reports instantaneous pace at half the time per 500 m.
    // Its average pace and distance are already in the expected units.
    if (pace > 0 && pace < 65535 &&
        deviceName.trimmed().startsWith(QStringLiteral("MRK-CRYDN-"), Qt::CaseInsensitive))
        return pace * 2.0;
    return pace;
}

void ftmsrower::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    QDateTime now = QDateTime::currentDateTime();

    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    Q_UNUSED(characteristic);
    qDebug() << QStringLiteral(" << ") << characteristic.uuid() << " " << newValue.toHex(' ');

    // Handle Concept2 PM5 characteristics as fallback when FTMS is not available
    if (PM5 && (characteristic.uuid() == QBluetoothUuid(QStringLiteral("ce060031-43e5-11e4-916c-0800200c9a66")) ||
                characteristic.uuid() == QBluetoothUuid(QStringLiteral("ce060032-43e5-11e4-916c-0800200c9a66")) ||
                characteristic.uuid() == QBluetoothUuid(QStringLiteral("ce060033-43e5-11e4-916c-0800200c9a66")) ||
                characteristic.uuid() == QBluetoothUuid(QStringLiteral("ce060035-43e5-11e4-916c-0800200c9a66")) ||
                characteristic.uuid() == QBluetoothUuid(QStringLiteral("ce060036-43e5-11e4-916c-0800200c9a66")))) {
        
        parseConcept2Data(characteristic.uuid(), newValue);
        return;
    }

    if (characteristic.uuid() != QBluetoothUuid((quint16)0x2AD1)) {
        return;
    }

    parseFtmsData(newValue, now);
}

void ftmsrower::parseFtmsData(const QByteArray &newValue, const QDateTime &now) {
    QSettings settings;
    const bool disable_hr_frommachinery =
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool();
    const QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    if(PM5 && pm5RowStateReceived && pm5RowState == 0) {
        // If using PM5 and RowState indicates not rowing, ignore data to avoid bogus values
        qDebug() << "PM5 RowState indicates not rowing, ignoring FTMS data.";
        Cadence = 0;
        m_watt = 0;
        Speed = 0;
        lastRefreshCharacteristicChanged = now;
        return;
    }

    lastPacket = newValue;

    // Existing FTMS/PM5 behavior is unchanged unless one of the options is enabled.
    const bool heartRatePowerEnabled = !PM5 &&
        settings.value(QZSettings::rower_power_from_hr, QZSettings::default_rower_power_from_hr).toBool();
    const bool calculateSpeedFromPower = !PM5 &&
        settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool();
    const bool useExternalPower = (heartRatePowerEnabled || calculateSpeedFromPower) &&
        !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
            .toString().startsWith(QStringLiteral("Disabled"));
    const bool estimatePowerFromHeartRate = heartRatePowerEnabled && !useExternalPower;
    if (newValue.size() < 2)
        return;

    union flags {
        struct {

            uint16_t moreData : 1;
            uint16_t avgStroke : 1;
            uint16_t totDistance : 1;
            uint16_t instantPace : 1;
            uint16_t avgPace : 1;
            uint16_t instantPower : 1;
            uint16_t avgPower : 1;
            uint16_t resistanceLvl : 1;
            uint16_t expEnergy : 1;
            uint16_t heartRate : 1;
            uint16_t metabolic : 1;
            uint16_t elapsedTime : 1;
            uint16_t remainingTime : 1;
            uint16_t spare : 3;
        };

        uint16_t word_flags;
    };

    flags Flags;
    int index = 0;
    double cadence_divider = 2.0;
    if (WHIPR || KINGSMITH)
        cadence_divider = 1.0;
    Flags.word_flags = (newValue.at(1) << 8) | newValue.at(0);
    index += 2;

    if (!Flags.moreData) {

        if (lastStroke.secsTo(now) > 3) {
            qDebug() << "Resetting cadence!";
            Cadence = 0;
            if (!useExternalPower)
                m_watt = 0;
            Speed = 0;
        } else {
            Cadence = ((uint8_t)newValue.at(index)) / cadence_divider;
        }
        emit debug(QStringLiteral("Current Stroke Rate: ") + QString::number(Cadence.value()));

        const uint16_t strokeCount = (static_cast<uint8_t>(newValue.at(index + 2)) << 8) |
                                     static_cast<uint8_t>(newValue.at(index + 1));
        if (PM5) {
            updatePM5StrokeCount(strokeCount, PM5StrokeSource::Ftms);
        } else {
            StrokesCount = strokeCount;
            if (lastStrokesCount != StrokesCount.value()) {
                lastStroke = now;
            }
            lastStrokesCount = StrokesCount.value();
        }

        index += 3;

        /*
         * the concept 2 sends the pace in 2 frames, so this condition will create a bogus speed
        if (!Flags.instantPace) {
            // eredited by echelon rower, probably we need to change this
            Speed = (0.37497622 * ((double)Cadence.value())) / 2.0;
            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        }*/
        emit debug(QStringLiteral("Strokes Count: ") + QString::number(StrokesCount.value()));
    }

    if ((heartRatePowerEnabled || calculateSpeedFromPower) && Flags.moreData &&
        lastStroke.msecsTo(now) > 3000) {
        Cadence = 0;
    }
    if (Flags.avgStroke) {

        double avgStroke;
        avgStroke = ((double)(uint16_t)((uint8_t)newValue.at(index))) / cadence_divider;
        index += 1;
        emit debug(QStringLiteral("Current Average Stroke: ") + QString::number(avgStroke));
    }

    const bool calibratedDistance = usesCalibratedDistance();
    if (!calculateSpeedFromPower || calibratedDistance)
        lastPowerDerivedDistance = QDateTime();
    if (Flags.totDistance) {
        const quint32 reportedDistance = quint8(newValue[index]) | (quint32(quint8(newValue[index + 1])) << 8) |
                                         (quint32(quint8(newValue[index + 2])) << 16);
        if (calibratedDistance || calculateSpeedFromPower) {
            // Consume the field without overwriting the integrated odometer.
        } else if (ICONSOLE_PLUS || FITSHOW || MRK_R11S) {
            // For ICONSOLE+/FITSHOW/MRK_R11S, always calculate distance from speed instead of using characteristic data
            Distance += ((Speed.value() / 3600000.0) *
                         ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
        } else {
            // For other devices, use the distance from characteristic data
            Distance = reportedDistance / 1000.0;
        }
        index += 3;
    } else if (!calibratedDistance && !calculateSpeedFromPower) {
        Distance += ((Speed.value() / 3600000.0) *
                     ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
    }

    if (!calibratedDistance) {
        resetCalibratedDistanceClock();
    }
    if (!calibratedDistance && !calculateSpeedFromPower)
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

    double instantPace = 0;
    const bool mrkR26 = bluetoothDevice.name().trimmed().toUpper().startsWith(QStringLiteral("MRK-R26-"));
    const bool yesoulR1Plus = bluetoothDevice.name().trimmed().startsWith(QStringLiteral("YS_R1PLUS"), Qt::CaseInsensitive);

    if (!estimatePowerFromHeartRate && !useExternalPower && mrkR26 && !Flags.moreData) {
        const int manualResistance = qBound(1, qRound(Resistance.value()), 18);
        const double resistanceMultiplier = 1.0 + (0.05 * (manualResistance - 9));
        const double baseWatt = qMax(0.0, (9.0 * Cadence.value()) - 85.0);
        m_watt = qMax(0, qRound(baseWatt * resistanceMultiplier));
        emit debug(QStringLiteral("MRK-R26 estimated power: spm=") + QString::number(Cadence.value()) +
                   QStringLiteral(" resistance=") + QString::number(manualResistance) +
                   QStringLiteral(" multiplier=") + QString::number(resistanceMultiplier) +
                   QStringLiteral(" watt=") + QString::number(m_watt.value()));
    }
    
    if (Flags.instantPace) {
        instantPace =
            ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index))));
        index += 2;
        emit debug(QStringLiteral("Current Pace: ") + QString::number(instantPace));
        const double rawPace = instantPace;
        instantPace = correctedInstantPace(bluetoothDevice.name(), rawPace);
        if (instantPace != rawPace)
            qDebug() << "MRK-CRYDN corrected instantaneous pace:" << instantPace;

        // Native pace is still parsed for devices that derive their watts from it.
        if (!calculateSpeedFromPower) {
            // Always handle invalid pace values to prevent division by zero
            if(rawPace == 0 || rawPace == 65535) {
                // Yesoul R1 Plus reports zero pace with real power in the same packet.
                // Defer the speed update until instantaneous power has been parsed below.
                if (!yesoulR1Plus || !Flags.instantPower)
                    Speed = 0;
            } else {
                if((DFIT_L_R && Cadence.value() > 0) || !DFIT_L_R)
                    Speed = (60.0 / instantPace) * 30.0; // translating pace (min/500m) to km/h in order to match the pace function in the rower.cpp
            }

            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        }
    }

    if (Flags.avgPace) {

        double avgPace;
        avgPace =
            ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index))));
        index += 2;
        emit debug(QStringLiteral("Current Average Pace: ") + QString::number(avgPace));
    }

    if (Flags.instantPower) {
        double watt =
            ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index))));
        index += 2;
        if (!estimatePowerFromHeartRate && !useExternalPower && !mrkR26) {
            if (WDK_PACE_POWER && instantPace > 0 && instantPace != 65535 && Cadence.value() > 0) {
                m_watt = rower::calculateWattsFromPace(instantPace);
            } else if (calculateSpeedFromPower && watt >= 32768.0) {
                // Check the signed native FTMS power before metric calibration/capping.
                m_watt = 0;
            } else if (!filterWattNull || watt != 0) {
                if((DFIT_L_R && Cadence.value() > 0) || !DFIT_L_R)
                    m_watt = watt;
            }
        }
    } else if(!estimatePowerFromHeartRate && !useExternalPower && !mrkR26 && !PM5 && Flags.instantPace) {
        qDebug() << "rower doesn't send wattage, let's calculate it...";
        if(instantPace > 0 && instantPace != 65535) {
            double estimatedWatt = rower::calculateWattsFromPace(instantPace);
            m_watt = qMax(0, qRound(estimatedWatt));
        } else
            m_watt = 0;
    }

    // Keep native pace when valid; otherwise estimate a virtual Concept2-equivalent
    // speed from the real instantaneous power on this model only. The companion
    // stroke/energy packet must not overwrite the estimated speed.
    if (!calculateSpeedFromPower && !estimatePowerFromHeartRate && yesoulR1Plus && Flags.instantPace && Flags.instantPower &&
        (instantPace == 0 || instantPace == 65535)) {
        const double power = m_watt.value();
        Speed = (Cadence.value() > 0 && power > 0 && power < 32768.0)
                    ? 3.6 * std::cbrt(power / 2.8)
                    : 0.0;
        emit debug(QStringLiteral("Yesoul R1 Plus estimated speed: ") + QString::number(Speed.value()));
    }

    if (!estimatePowerFromHeartRate)
        emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));

    if (Flags.avgPower) {

        double avgPower;
        avgPower =
            ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index))));
        index += 2;
        emit debug(QStringLiteral("Current Average Watt: ") + QString::number(avgPower));
    }

    if (Flags.resistanceLvl) {
        const double reportedResistance =
            ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index))));
        index += 2;
        if (!mrkR26) {
            Resistance = reportedResistance;
            emit resistanceRead(Resistance.value());
        }
        emit debug(QStringLiteral("Current Resistance: ") + QString::number(mrkR26 ? Resistance.value() : reportedResistance));
    }

    const bool ignoreBuiltinKCal =
        settings.value(QZSettings::kcal_ignore_builtin, QZSettings::default_kcal_ignore_builtin).toBool();

    bool useCalculatedKCal = true;

    if (Flags.expEnergy && index + 1 < newValue.length()) {
        const double builtinKCal =
            ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index))));
        index += 2;

        // energy per hour
        index += 2;

        // energy per minute
        index += 1;

        if (!ignoreBuiltinKCal) {
            KCal = FITSHOW ? (builtinKCal / 10.0) : builtinKCal;
            useCalculatedKCal = false;
        }
    }

    const auto updateCalories = [&]() {
        const qint64 elapsedMs = lastRefreshCharacteristicChanged.msecsTo(now);
        if (useCalculatedKCal && watts() &&
            (!(heartRatePowerEnabled || calculateSpeedFromPower) || (elapsedMs > 0 && elapsedMs <= 3000)))
            KCal +=
                ((((0.048 * ((double)watts()) + 1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                  // kg * 3.5) / 200 ) / 60

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));
    };
    if (!estimatePowerFromHeartRate)
        updateCalories();

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        Heart = (uint8_t)KeepAwakeHelper::heart();
    else
#endif
    {
        if (Flags.heartRate && !disable_hr_frommachinery) {
            if (index < newValue.length()) {
                Heart = ((double)(((uint8_t)newValue.at(index))));
                // index += 1; //NOTE: clang-analyzer-deadcode.DeadStores
                emit debug(QStringLiteral("Current Heart: ") + QString::number(Heart.value()));
            } else
                emit debug(QStringLiteral("Error on parsing heart"));
        } else if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
           update_hr_from_external();
        }
    }

    if (estimatePowerFromHeartRate) {
        // When pace depends on power, use stroke activity as the motion gate to avoid a circular dependency.
        const double motionSpeed = (calculateSpeedFromPower || yesoulR1Plus) ? (Cadence.value() > 0 ? 1.0 : 0.0) : Speed.value();
        m_watt = rower::calculateWattsFromHeartRate(
            Heart.value(), Cadence.value(), motionSpeed,
            settings.value(QZSettings::power_hr_hr1, QZSettings::default_power_hr_hr1).toDouble(),
            settings.value(QZSettings::power_hr_pwr1, QZSettings::default_power_hr_pwr1).toDouble(),
            settings.value(QZSettings::power_hr_hr2, QZSettings::default_power_hr_hr2).toDouble(),
            settings.value(QZSettings::power_hr_pwr2, QZSettings::default_power_hr_pwr2).toDouble());
        emit debug(QStringLiteral("Current Watt from HR: ") + QString::number(m_watt.value()));
        if (!calculateSpeedFromPower && yesoulR1Plus && Flags.instantPace &&
            (instantPace == 0 || instantPace == 65535))
            Speed = rower::calculateSpeedFromPower(watts());
        updateCalories();
    }

    if (calculateSpeedFromPower) {
        // FTMS power is signed; an invalid/negative raw value must not become
        // a huge derived speed through the existing unsigned watts() API.
        const double power = watts();
        Speed = power < 32768.0 ? rower::calculateSpeedFromPower(power) : 0.0;
        if (!calibratedDistance) {
            const qint64 elapsedMs = lastPowerDerivedDistance.isValid() ? lastPowerDerivedDistance.msecsTo(now) : 0;
            // Restart the integration after a workout reset, reconnect, or settings change.
            // Skip long notification gaps and backward clock changes.
            if (elapsedMs > 0 && elapsedMs <= 3000)
                Distance += Speed.value() * static_cast<double>(elapsedMs) / 3600000.0;
            lastPowerDerivedDistance = now;
            emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        }
        emit debug(QStringLiteral("Current Speed from power: ") + QString::number(Speed.value()));
    }

    if (calibratedDistance) {
        updateCalibratedDistance(now);
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
    }

    if (Flags.metabolic) {

        // todo
    }

    if (Flags.elapsedTime) {

        // todo
    }

    if (Flags.remainingTime) {

        // todo
    }

    if (Cadence.value() > 0) {

        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    lastRefreshCharacteristicChanged = now;

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    if (ios_peloton_workaround && cadence && h && firstStateChanged) {

        h->virtualbike_setCadence(currentCrankRevolutions(), lastCrankEventTime());
        h->virtualbike_setHeartRate((uint8_t)metrics_override_heartrate());
    }
#endif
#endif

    emit debug(QStringLiteral("Current CrankRevs: ") + QString::number(CrankRevs));
    emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime));

    if (m_control && m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }
}

void ftmsrower::stateChanged(QLowEnergyService::ServiceState state) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        qDebug() << QStringLiteral("stateChanged") << s->serviceUuid() << s->state();
        if (s->state() != QLowEnergyService::ServiceDiscovered && s->state() != QLowEnergyService::InvalidService) {
            qDebug() << QStringLiteral("not all services discovered");

            return;
        }
    }

    notificationSubscribed = 0;
    qDebug() << QStringLiteral("all services discovered!");

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (s->state() == QLowEnergyService::ServiceDiscovered) {

            // establish hook into notifications
            connect(s, &QLowEnergyService::characteristicChanged, this, &ftmsrower::characteristicChanged);
            connect(s, &QLowEnergyService::characteristicWritten, this, &ftmsrower::characteristicWritten);
            connect(s, &QLowEnergyService::characteristicRead, this, &ftmsrower::characteristicRead);
            connect(
                s, static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &ftmsrower::errorService);
            connect(s, &QLowEnergyService::descriptorWritten, this, &ftmsrower::descriptorWritten);
            connect(s, &QLowEnergyService::descriptorRead, this, &ftmsrower::descriptorRead);

            if (I_ROWER || SF_RW || ROWER || MRK_R06 || DOMYOS || TC_ROWER) {
                QBluetoothUuid ftmsService((quint16)0x1826);
                if (s->serviceUuid() != ftmsService) {
                    qDebug() << QStringLiteral("I-ROWER/SF-RW/ROWER/MRK-R06/DOMYOS/TC rowers want to be subscribed only to FTMS service in order to send metrics")
                             << s->serviceUuid();
                    continue;
                }
            }

            qDebug() << s->serviceUuid() << QStringLiteral("connected!");

            auto characteristics_list = s->characteristics();
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                qDebug() << "char uuid" << c.uuid() << QStringLiteral("handle") << c.handle();
                auto descriptors_list = c.descriptors();
                for (const QLowEnergyDescriptor &d : qAsConst(descriptors_list)) {
                    qDebug() << QStringLiteral("descriptor uuid") << d.uuid() << QStringLiteral("handle") << d.handle();
                }

                if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify) {

                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        notificationSubscribed++;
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
                        notificationSubscribed++;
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

                QBluetoothUuid _gattWriteCharControlPointId((quint16)0x2AD9);
                if (c.properties() & QLowEnergyCharacteristic::Write && c.uuid() == _gattWriteCharControlPointId) {
                    qDebug() << QStringLiteral("FTMS service and Control Point found");

                    gattWriteCharControlPointId = c;
                    gattFTMSService = s;
                }
            }
        }
    }

    // ******************************************* virtual bike init *************************************
    if (!firstStateChanged && !this->hasVirtualDevice()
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
        bool virtual_device_force_treadmill =
            settings.value(QZSettings::virtual_device_force_treadmill, QZSettings::default_virtual_device_force_treadmill).toBool();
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
        {
            if (virtual_device_enabled) {
                if (virtual_device_force_treadmill) {
                    emit debug(QStringLiteral("creating virtual treadmill interface..."));

                    auto virtualTreadmill = new virtualtreadmill(this, noHeartService);
                    connect(virtualTreadmill, &virtualtreadmill::debug, this, &ftmsrower::debug);
                    this->setVirtualDevice(virtualTreadmill, VIRTUAL_DEVICE_MODE::PRIMARY);
                } else if (!virtual_device_rower) {
                    emit debug(QStringLiteral("creating virtual bike interface..."));

                    auto virtualBike = new virtualbike(this, noWriteResistance, noHeartService);
                    // connect(virtualBike,&virtualbike::debug ,this,&ftmsrower::debug);
                    this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
                } else {
                    qDebug() << QStringLiteral("creating virtual rower interface...");
                    auto virtualRower = new virtualrower(this, noWriteResistance, noHeartService);
                    // connect(virtualRower,&virtualrower::debug ,this,&echelonrower::debug);
                    this->setVirtualDevice(virtualRower, VIRTUAL_DEVICE_MODE::PRIMARY);
                }
            }
        }
        firstStateChanged = 1;
        // ********************************************************************************************************
    }
}

void ftmsrower::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));

    if (notificationSubscribed)
        notificationSubscribed--;

    qDebug() << "notificationSubscribed=" << notificationSubscribed;

    if (!notificationSubscribed) {
        initRequest = true;
        emit connectedAndDiscovered();
    }
}

void ftmsrower::descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorRead ") << descriptor.name() << descriptor.uuid() << newValue.toHex(' ');
}
void ftmsrower::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {

    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void ftmsrower::characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicRead ") << characteristic.uuid() << newValue.toHex(' ');
}

void ftmsrower::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

#ifdef Q_OS_ANDROID
    QLowEnergyConnectionParameters c;
    c.setIntervalRange(24, 40);
    c.setLatency(0);
    c.setSupervisionTimeout(420);
    m_control->requestConnectionUpdate(c);
#endif

    auto services_list = m_control->services();
    bool hasFTMSService = false;
    bool hasConcept2Services = false;
    
    // Check if FTMS service (0x1826) is available
    QBluetoothUuid ftmsService((quint16)0x1826);
    for (const QBluetoothUuid &s : qAsConst(services_list)) {
        if (s == ftmsService) {
            hasFTMSService = true;
            break;
        }
    }
    
    // If no FTMS service, check for Concept2 PM5 services
    if (!hasFTMSService && PM5) {
        QBluetoothUuid concept2InfoService(QStringLiteral("ce060010-43e5-11e4-916c-0800200c9a66"));
        QBluetoothUuid concept2ControlService(QStringLiteral("ce060020-43e5-11e4-916c-0800200c9a66"));
        QBluetoothUuid concept2RowingService(QStringLiteral("ce060030-43e5-11e4-916c-0800200c9a66"));

        for (const QBluetoothUuid &s : qAsConst(services_list)) {
            if (s == concept2InfoService || s == concept2ControlService || s == concept2RowingService) {
                hasConcept2Services = true;
                break;
            }
        }

        if (hasConcept2Services) {
            emit debug(QStringLiteral("PM5 without FTMS service detected, using Concept2 protocol"));
        }
    }

    for (const QBluetoothUuid &s : qAsConst(services_list)) {
        // For DOMYOS and TC rowers, discover only FTMS service (0x1826)
        if (DOMYOS || TC_ROWER) {
            QBluetoothUuid ftmsService((quint16)0x1826);
            if (s != ftmsService) {
                continue;
            }
        }

        gattCommunicationChannelService.append(m_control->createServiceObject(s));
        connect(gattCommunicationChannelService.constLast(), &QLowEnergyService::stateChanged, this,
                &ftmsrower::stateChanged);
        gattCommunicationChannelService.constLast()->discoverDetails();
    }
}

void ftmsrower::errorService(QLowEnergyService::ServiceError err) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("ftmsrower::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void ftmsrower::error(QLowEnergyController::Error err) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("ftmsrower::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void ftmsrower::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        bluetoothDevice = device;
        const QString deviceName = device.name().trimmed().toUpper();

        if (device.name().trimmed().toUpper().startsWith("WHIPR")) {
            filterWattNull = true;
            WHIPR = true;
            qDebug() << "WHIPR found! filtering null wattage";
        } else if (device.name().toUpper().startsWith(QStringLiteral("KS-WLT"))) { // KS-WLT-W1
            KINGSMITH = true;
            qDebug() << "KINGSMITH found! cadence multiplier 1x";
        } else if (device.name().toUpper().startsWith(QStringLiteral("S4 COMMS"))) {
            WATER_ROWER = true;
            qDebug() << "WATER_ROWER found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("DFIT-L-R"))) {
            DFIT_L_R = true;
            qDebug() << "DFIT_L_R found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("I-ROWER"))) {
            I_ROWER = true;
            qDebug() << "I_ROWER found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("SF-RW"))) {
            SF_RW = true;
            qDebug() << "SF_RW found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("IROWER "))) {
            ROWER = true;
            qDebug() << "ROWER found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("MRK-R06-"))) {
            MRK_R06 = true;
            qDebug() << "MRK_R06 found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("MRK-R11S-"))) {
            MRK_R11S = true;
            qDebug() << "MRK_R11S found!";
        } else if (deviceName.startsWith(QStringLiteral("MRK-R26-"))) {
            Resistance = 9;
            emit resistanceRead(Resistance.value());
            qDebug() << "MRK-R26 found! using SPM-based power with manual resistance 1-18, default 9";
        } else if (device.name().toUpper().startsWith(QStringLiteral("PM5"))) {
            PM5 = true;
            qDebug() << "PM5 found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("NORDLYS"))) {
            NORDLYS = true;
            qDebug() << "NORDLYS found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("ICONSOLE+"))) {
            ICONSOLE_PLUS = true;
            qDebug() << "ICONSOLE+ found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("FS-"))) {
            FITSHOW = true;
            qDebug() << "FITSHOW found!";
        } else if (device.name().toUpper().startsWith(QStringLiteral("DOMYOS-ROW-"))) {
            DOMYOS = true;
            qDebug() << "DOMYOS found!";
        } else if (deviceName.size() > 2 && deviceName.startsWith(QStringLiteral("TC"))) {
            TC_ROWER = true;
            for (int i = 2; i < deviceName.size(); ++i) {
                if (!deviceName.at(i).isDigit()) {
                    TC_ROWER = false;
                    break;
                }
            }
            if (TC_ROWER)
                qDebug() << "TC rower found! discovering only FTMS service";
        } else if (deviceName.size() >= 7 && deviceName.startsWith(QStringLiteral("WDK")) &&
                   deviceName.at(3).isDigit() && deviceName.at(4).isDigit() &&
                   deviceName.at(5).isDigit() && deviceName.at(6).isDigit()) {
            WDK_PACE_POWER = true;
            qDebug() << "WDK rower found! estimating wattage from pace";
        }

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &ftmsrower::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &ftmsrower::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &ftmsrower::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &ftmsrower::controllerStateChanged);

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
            resetCalibratedDistanceClock();
            emit debug(QStringLiteral("LowEnergy controller disconnected"));
            emit disconnected();
        });

        // Connect
        m_control->connectToDevice();
        return;
    }
}

bool ftmsrower::connected() {
    if (!m_control) {

        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

uint16_t ftmsrower::watts() {
    if (currentCadence().value() == 0) {
        return 0;
    }

    return m_watt.value();
}

void ftmsrower::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");

        lastPowerDerivedDistance = QDateTime();
        initDone = false;
        connectBackLater();
    }
}