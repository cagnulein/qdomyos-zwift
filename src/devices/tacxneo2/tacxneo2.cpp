#include "tacxneo2.h"
#include "virtualdevices/virtualbike.h"
#include <QBluetoothLocalDevice>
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
#include "homeform.h"

#include <chrono>

using namespace std::chrono_literals;

tacxneo2::tacxneo2(bool noWriteResistance, bool noHeartService) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &tacxneo2::update);
    refresh->start(200ms);
}

void tacxneo2::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                   bool wait_for_response) {
    
    if(!gattCustomService) {
        qDebug() << "gattCustomService is null!";
        QSettings settings;
        settings.setValue(QZSettings::ftms_bike, bluetoothDevice.name());
        qDebug() << "forcing FTMS bike since it has FTMS";
        if(homeform::singleton())
            homeform::singleton()->setToastRequested(QObject::tr("FTMS bike found, restart the app to apply the change!"));
        return;
    }
    
    QEventLoop loop;
    QTimer timeout;
    if (wait_for_response) {
        connect(gattCustomService, &QLowEnergyService::characteristicChanged, &loop, &QEventLoop::quit);
        timeout.singleShot(300ms, &loop, &QEventLoop::quit);
    } else {
        connect(gattCustomService, &QLowEnergyService::characteristicWritten, &loop, &QEventLoop::quit);
        timeout.singleShot(300ms, &loop, &QEventLoop::quit);
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    gattCustomService->writeCharacteristic(gattWriteCharCustomId, *writeBuffer);

    if (!disable_log) {
        emit debug(QStringLiteral(" >> ") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + info);
    }

    loop.exec();
}

int32_t tacxneo2::calibratedErgTrainerPower(int32_t target, double wattGain, double wattOffset,
                                                  double bikePowerOffset, bool thinkX,
                                                  bool externalPowerSensor, double trainerWatts,
                                                  double externalWatts) {
    // The Tacx protocol encodes the target in unsigned quarter-watts.
    // Keep the original gain/offset conversion for all devices on this driver.
    if (target <= 0)
        return 0;

    const double validGain = (wattGain > 0.0 && wattGain <= 2.0) ? wattGain : 1.0;
    const double calibrated = ((target - wattOffset) / validGain) + bikePowerOffset;
    int32_t trainerTarget = qRound(qBound(0.0, calibrated, 16383.0));

    // ThinkRider's proprietary Tacx-style protocol can report its own power separately
    // from an external power meter. Match their 5-second averages to maintain a stable
    // correction when the requested power is resent. Never change native Tacx bikes.
    if (thinkX && externalPowerSensor) {
        trainerTarget = qBound(0, bike::powerTargetWithExternalSensorDelta(
            trainerTarget, trainerWatts, externalWatts, 30.0), 16383);
    }
    return trainerTarget;
}

void tacxneo2::changePower(int32_t power) {
    // Keep the QZ tile on the original target, not the physical trainer correction.
    RequestedPower = power;

    QSettings settings;
    const double wattGain =
        settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
    const double wattOffset =
        settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();
    const double bikePowerOffset =
        settings.value(QZSettings::bike_power_offset, QZSettings::default_bike_power_offset).toDouble();
    const bool externalPowerSensor =
        !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
             .toString().startsWith(QStringLiteral("Disabled"));

    // m_rawWatt: trainer only; m_watt: QZ-selected sensor (Assioma, etc.).
    // Missing or invalid readings do not enable correction.
    const int32_t trainerPower = calibratedErgTrainerPower(
        power, wattGain, wattOffset, bikePowerOffset, THINK_X, externalPowerSensor,
        m_rawWatt.average5s(), m_watt.average5s());
    if (trainerPower != power) {
        emit debug(QStringLiteral("ERG target calibrated: ") + QString::number(power) +
                   QStringLiteral(" W -> ") + QString::number(trainerPower) + QStringLiteral(" W"));
    }

    uint8_t p[] = {0xa4, 0x09, 0x4e, 0x05, 0x31, 0xff, 0xff, 0xff, 0xff, 0xff, 0x14, 0x02, 0x00};
    p[10] = (uint8_t)((trainerPower * 4) & 0xFF);
    p[11] = (uint8_t)((trainerPower * 4) >> 8);
    for (uint8_t i = 0; i < sizeof(p) - 1; i++) {
        p[12] ^= p[i]; // the last byte is a sort of a checksum
    }

    writeCharacteristic(p, sizeof(p), QStringLiteral("changePower"), false, false);
    lastCommandErgMode = trainerPower > 0;
}

void tacxneo2::forceInclination(double inclination) {
    // TODO: inclination for bikes need to be managed on virtual bike interface
    // Inclination = inclination;

    // this bike doesn't provide resistance, so i will put at the same value of the inclination #659
    QSettings settings;
    bool tacx_neo2_peloton =
        settings.value(QZSettings::tacx_neo2_peloton, QZSettings::default_tacx_neo2_peloton).toBool();
    if (tacx_neo2_peloton)
        Resistance = inclination * 10;
    else
        Resistance = inclination;

    inclination += 200;
    inclination = inclination * 100;
    uint8_t inc[] = {0xa4, 0x09, 0x4e, 0x05, 0x33, 0xff, 0xff, 0xff, 0xff, 0xd3, 0x4f, 0xff, 0x00};
    inc[9] = (uint8_t)(((uint16_t)inclination) & 0xFF);
    inc[10] = (uint8_t)(((uint16_t)inclination) >> 8);
    for (uint8_t i = 1; i < sizeof(inc) - 1; i++) {
        inc[12] += inc[i]; // the last byte is a sort of a checksum
    }
    inc[12]++;

    writeCharacteristic(inc, sizeof(inc), QStringLiteral("changeInclination"), false, false);
    lastCommandErgMode = false;
}

// The reason of this function is: "The only weird part is that when the offset in QZ is below 0 my Tacx Neo 2T thinks I am going down hill. And it keeps the flywheel motor moving."
double tacxneo2::gearsFlywheelCheck(double inclination, double gears) {
    QSettings settings;
    bool tacxneo2_disable_negative_inclination = settings.value(QZSettings::tacxneo2_disable_negative_inclination, QZSettings::default_tacxneo2_disable_negative_inclination).toBool();
    if(tacxneo2_disable_negative_inclination && inclination >= 0 && inclination + gears < 0) {
        qDebug() << "inclination + gears are below 0, flatting to 0" << inclination << gears;
        return 0;
    }
    return inclination + gears;
}

void tacxneo2::update() {
    if(!m_control)
        return;

    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        emit disconnected();
        return;
    }

    if (initRequest) {
        initRequest = false;
        QSettings settings;
        bool tacx_neo2_peloton =
            settings.value(QZSettings::tacx_neo2_peloton, QZSettings::default_tacx_neo2_peloton).toBool();
        if (tacx_neo2_peloton)
            requestInclination = 0;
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

        auto virtualBike = this->VirtualBike();

        if (requestResistance != -1) {
            if (requestResistance != currentResistance().value() || lastGearValue != gears()) {
                emit debug(QStringLiteral("writing resistance ") + QString::number(requestResistance));
                if (((virtualBike && !virtualBike->ftmsDeviceConnected()) || !virtualBike) &&
                    (requestPower == 0 || requestPower == -1)) {
                    requestInclination = requestResistance / 10.0;
                }
                // forceResistance(requestResistance);;
            }            
            requestResistance = -1;
        }
        if (requestInclination != -100) {
            emit debug(QStringLiteral("writing inclination ") + QString::number(requestInclination));
            forceInclination(gearsFlywheelCheck(requestInclination, gearsModifier())); // since this bike doesn't have the concept of resistance,
                                                            // i'm using the gears in the inclination
            requestInclination = -100;            
        } else if (lastGearValue >= 0 && lastGearValue != gears() &&
                   requestPower <= 0 && !lastCommandErgMode) {
            // Reapply the last grade on a gear change, even without an FTMS client.
            // Until a grade is received, use flat ground as the base inclination.
            const double grade = lastRawRequestedInclinationValue == -100 ? 0.0 : lastRawRequestedInclinationValue;
            emit debug(QStringLiteral("reapplying inclination after gear change ") + QString::number(grade));
            forceInclination(gearsFlywheelCheck(grade, gearsModifier()));
        }

        lastGearValue = gears();

        if (requestPower != -1) {
            changePower(requestPower);
            requestPower = -1;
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

void tacxneo2::powerPacketReceived(const QByteArray &b) {
    Q_UNUSED(b)
    /*
    if(gattPowerService)
        writeCharacteristic((uint8_t*)b.constData(), b.length(), "powerPacketReceived bridge", false, false);
    else
        qDebug() << "no power service found" << b;
        */
}

void tacxneo2::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void tacxneo2::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    QDateTime now = QDateTime::currentDateTime();
    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    Q_UNUSED(characteristic);
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    bool tacx_neo2_peloton =
        settings.value(QZSettings::tacx_neo2_peloton, QZSettings::default_tacx_neo2_peloton).toBool();

    qDebug() << QStringLiteral(" << char ") << characteristic.uuid();
    emit debug(QStringLiteral(" << ") + newValue.toHex(' '));
    uint8_t heart = 0;
    bool disable_hr_frommachinery =
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool();
    // FTMS has priority while it is delivering valid cadence; CSC is the fallback.
    // Do not use a function-static flag: it persists across trainers and reconnects.
    const bool externalCadenceDisabled =
        settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
            .toString().startsWith(QStringLiteral("Disabled"));
    const bool ftmsCadenceFresh = lastValidFtmsCadence.isValid() &&
                                   lastValidFtmsCadence.msecsTo(now) <= 2000;

    if (characteristic.uuid() == QBluetoothUuid((quint16)0x2A5B)) {
        lastPacket = newValue;

        if (newValue.isEmpty()) {
            emit debug(QStringLiteral("Empty CSC notification"));
            return;
        }
        uint8_t index = 1;

        if (newValue.at(0) == 0x02 && newValue.length() < 5) {
            emit debug(QStringLiteral("Crank revolution data present with wrong bytes ") +
                       QString::number(newValue.length()));
            return;
        } else if (newValue.at(0) == 0x03 && newValue.length() < 11) {
            emit debug(QStringLiteral("Wheel/crank CSC notification is truncated: ") +
                       QString::number(newValue.length()));
            return;
        } else if (newValue.at(0) == 0x01 && newValue.length() < 7) {
            emit debug(QStringLiteral("Wheel revolution data present with wrong bytes ") +
                       QString::number(newValue.length()));
            return;
        } else if (newValue.at(0) == 0x00) {
            emit debug(QStringLiteral("Cadence sensor notification without datas ") +
                       QString::number(newValue.length()));
            return;
        }

        if (newValue.at(0) == 0x02) {
            CrankRevsRead =
                (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
        } else if (newValue.at(0) == 0x03) {
            index += 6;
            CrankRevsRead =
                (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
        } else {
            return;
            // CrankRevsRead = (((uint32_t)((uint8_t)newValue.at(index + 3)) << 24) |
            // ((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) | ((uint32_t)((uint8_t)newValue.at(index + 1)) << 8)
            // | (uint32_t)((uint8_t)newValue.at(index)));
        }
        if (newValue.at(0) == 0x01) {
            index += 4;
        } else {
            index += 2;
        }
        uint16_t LastCrankEventTimeRead =
            (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));

        if (!cscBaselineReceived) {
            oldCscLastCrankEventTime = LastCrankEventTimeRead;
            oldCscCrankRevs = CrankRevsRead;
            cscBaselineReceived = true;
            lastRefreshCharacteristicChanged2A5B = now;
            return;
        }

        // Update CSC counters even if FTMS or an external sensor currently wins.
        // Keep them distinct from the Cycling Power revolution counters.
        const uint16_t deltaT = static_cast<uint16_t>(LastCrankEventTimeRead - oldCscLastCrankEventTime);
        const uint16_t crankDelta = static_cast<uint16_t>(CrankRevsRead - oldCscCrankRevs);
        oldCscLastCrankEventTime = LastCrankEventTimeRead;
        oldCscCrankRevs = CrankRevsRead;
        if (!externalCadenceDisabled || ftmsCadenceFresh) {
            lastRefreshCharacteristicChanged2A5B = now;
            return;
        }

        // Tacx Neo flywheel spins up when freewheeling in a low virtual gear (Issue #2157)
        if(m_watt.value() == 0) {
            Cadence = 0;
        } else if (crankDelta > 0 && deltaT > 0) {
            if (crankDelta <= 32) {
                const double cadence = (crankDelta / double(deltaT)) * 1024.0 * 60.0;
                if (cadence > 0 && cadence < 255) {
                    Cadence = cadence;
                    lastNativeCadence = cadence;
                    lastValidNativeCadence = now;
                    lastGoodCscCadence = now;
                }
            } else {
                qDebug() << "Invalid crank data detected (CSC): crankDelta =" << crankDelta << "deltaT =" << deltaT;
            }
        } else if (lastGoodCscCadence.msecsTo(now) > 2000) {
            Cadence = (lastValidNativeCadence.isValid() &&
                       lastValidNativeCadence.msecsTo(now) <= 2000)
                          ? lastNativeCadence : 0;
        }

        Speed = Cadence.value() *
                settings.value(QZSettings::cadence_sensor_speed_ratio, QZSettings::default_cadence_sensor_speed_ratio)
                    .toDouble();

        Distance += ((Speed.value() / 3600000.0) *
                     ((double)lastRefreshCharacteristicChanged2A5B.msecsTo(now)));

        // Resistance = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
        // (uint16_t)((uint8_t)newValue.at(index)))); debug("Current Resistance: " +
        // QString::number(Resistance.value()));

        if (tacx_neo2_peloton) {
            m_pelotonResistance = bikeResistanceToPeloton(Resistance.value());
        } else {
            double ac = 0.01243107769;
            double bc = 1.145964912;
            double cc = -23.50977444;

            double ar = 0.1469553975;
            double br = -5.841344538;
            double cr = 97.62165482;

            m_pelotonResistance =
                (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                           (cr - (m_watt.value() * 132.0 /
                                                  (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
                   br) /
                  (2.0 * ar)) *
                 settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
                settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();
            Resistance = m_pelotonResistance;
        }
        emit resistanceRead(Resistance.value());

        if (watts())
            KCal +=
                ((((0.048 * ((double)watts()) + 1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged2A5B.msecsTo(
                                now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                  // kg * 3.5) / 200 ) / 60
        lastRefreshCharacteristicChanged2A5B = now;

        emit debug(QStringLiteral("Current CrankRevsRead: ") + QString::number(CrankRevsRead));
        emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTimeRead));
        emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));
        emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));
    } else if (characteristic.uuid() == QBluetoothUuid::CharacteristicType::HeartRateMeasurement) {
        if (newValue.length() > 1 && !disable_hr_frommachinery) {
            Heart = newValue[1];
            heart = Heart.value();
        }

        emit debug(QStringLiteral("Current heart: ") + QString::number(Heart.value()));
    } else if (characteristic.uuid() == QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement) {
        if (newValue.size() < 4) {
            emit debug(QStringLiteral("Truncated Cycling Power notification: ") +
                       QString::number(newValue.size()));
            return;
        }
        uint16_t flags = (((uint16_t)((uint8_t)newValue.at(1)) << 8) | (uint16_t)((uint8_t)newValue.at(0)));
        bool cadence_present = false;
        bool wheel_revs = false;
        bool crank_rev_present = false;
        uint16_t time_division = 1024;
        uint8_t index = 4;
        if (THINK_X) {
            // Power Balance, Torque, Wheel (6 bytes), and Crank (4 bytes).
            const int expectedLength = 4 + ((flags & 0x01) ? 1 : 0) +
                                       ((flags & 0x04) ? 2 : 0) +
                                       ((flags & 0x10) ? 6 : 0) +
                                       ((flags & 0x20) ? 4 : 0);
            if (newValue.size() < expectedLength) {
                emit debug(QStringLiteral("Truncated ThinkRider Cycling Power notification: ") +
                           QString::number(newValue.size()));
                return;
            }
        }

        if (newValue.length() > 3) {
            double tacx_watt = (((uint16_t)((uint8_t)newValue.at(3)) << 8) | (uint16_t)((uint8_t)newValue.at(2)));
            m_rawWatt = tacx_watt;  // Always update rawWatt from TACX bike data
            if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                m_watt = tacx_watt;  // Only update watt if no external power sensor
                emit powerChanged(m_watt.value());
            }
            emit debug(QStringLiteral("Current watt: ") + QString::number(m_watt.value()));
        }

        if(THINK_X) {

            if ((flags & 0x1) == 0x01) // Pedal Power Balance Present
            {
                index += 1;
            }
            if ((flags & 0x2) == 0x02) // Pedal Power Balance Reference
            {
            }
            if ((flags & 0x4) == 0x04) // Accumulated Torque Present
            {
                index += 2;
            }
            if ((flags & 0x8) == 0x08) // Accumulated Torque Source
            {
            }

            if ((flags & 0x10) == 0x10) // Wheel Revolution Data Present
            {
                cadence_present = true;
                wheel_revs = true;
            }

            if ((flags & 0x20) == 0x20) // Crank Revolution Data Present
            {
                cadence_present = true;
                crank_rev_present = true;
            }

            if (cadence_present) {
                if (wheel_revs && !crank_rev_present) {
                    time_division = 2048;
                    CrankRevs =
                        (((uint32_t)((uint8_t)newValue.at(index + 3)) << 24) |
                         ((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                         ((uint32_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint32_t)((uint8_t)newValue.at(index)));
                    index += 4;

                    LastCrankEventTime =
                        (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));

                    index += 2; // wheel event time

                } else if (wheel_revs && crank_rev_present) {
                    index += 4; // wheel revs
                    index += 2; // wheel event time
                }

                if (crank_rev_present) {
                    CrankRevs =
                        (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
                    index += 2;

                    LastCrankEventTime =
                        (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
                    index += 2;
                }

                // 16-bit event time wraps naturally. A signed int16_t overflows
                // at rollover and can discard otherwise valid cadence events.
                const uint16_t deltaT = static_cast<uint16_t>(LastCrankEventTime - oldLastCrankEventTime);

                if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                        .toString()
                        .startsWith(QStringLiteral("Disabled"))) {
                    // Cycling Power uses 16-bit crank revolutions or 32-bit
                    // wheel revolutions. Keep their rollover arithmetic separate.
                    const uint32_t currentRevs = static_cast<uint32_t>(CrankRevs);
                    const uint32_t crankDelta = crank_rev_present
                        ? static_cast<uint16_t>(currentRevs - oldCrankRevs)
                        : static_cast<uint32_t>(currentRevs - oldCrankRevs);
                    if (crankDelta > 0 && deltaT > 0) {
                        if (crankDelta <= 32) {
                            double cadence = (crankDelta / double(deltaT)) * time_division * 60;
                            if (!crank_rev_present)
                                cadence /= 2; // Existing ThinkRider wheel-derived cadence approximation.
                            if (cadence > 0 && cadence < 255) {
                                lastNativeCadence = cadence;
                                lastValidNativeCadence = now;
                                if (!ftmsCadenceFresh)
                                    Cadence = cadence;
                                lastGoodCadence = now;
                            }
                        } else {
                            qDebug() << "Invalid crank data detected: crankDelta =" << crankDelta
                                     << "deltaT =" << deltaT;
                        }
                    } else if (lastGoodCadence.msecsTo(now) > 2000 && !ftmsCadenceFresh) {
                        Cadence = (lastValidNativeCadence.isValid() &&
                                   lastValidNativeCadence.msecsTo(now) <= 2000)
                                      ? lastNativeCadence : 0;
                    }
                }

                qDebug() << QStringLiteral("Current Cadence: ") << Cadence.value() << CrankRevs << oldCrankRevs << deltaT
                         << time_division << LastCrankEventTime << oldLastCrankEventTime;

                oldLastCrankEventTime = LastCrankEventTime;
                oldCrankRevs = CrankRevs;

                if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                    Speed = Cadence.value() * settings
                                                  .value(QZSettings::cadence_sensor_speed_ratio,
                                                         QZSettings::default_cadence_sensor_speed_ratio)
                                                  .toDouble();
                } else {
                    Speed = metric::calculateSpeedFromPower(
                        watts(), Inclination.value(), Speed.value(),
                        fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
                }
                emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));

                Distance += ((Speed.value() / 3600000.0) *
                             ((double)lastRefreshCharacteristicChangedPower.msecsTo(now)));
                emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

                // if we change this, also change the wattsFromResistance function. We can create a standard function in
                // order to have all the costants in one place (I WANT MORE TIME!!!)
                double ac = 0.01243107769;
                double bc = 1.145964912;
                double cc = -23.50977444;

                double ar = 0.1469553975;
                double br = -5.841344538;
                double cr = 97.62165482;

                double res =
                    (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                               (cr - (m_watt.value() * 132.0 /
                                                      (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
                       br) /
                      (2.0 * ar)) *
                     settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
                    settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();

                if (isnan(res)) {
                    if (Cadence.value() > 0) {
                        // let's keep the last good value
                    } else {
                        m_pelotonResistance = 0;
                    }
                } else {
                    m_pelotonResistance = res;
                }

                qDebug() << QStringLiteral("Current Peloton Resistance: ") + QString::number(m_pelotonResistance.value());

                if (settings.value(QZSettings::schwinn_bike_resistance, QZSettings::default_schwinn_bike_resistance)
                        .toBool())
                    Resistance = pelotonToBikeResistance(m_pelotonResistance.value());
                else
                    Resistance = m_pelotonResistance;
                emit resistanceRead(Resistance.value());
                qDebug() << QStringLiteral("Current Resistance Calculated: ") + QString::number(Resistance.value());

                if (watts())
                    KCal +=
                        ((((0.048 * ((double)watts()) + 1.19) *
                           settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                          200.0) /
                         (60000.0 / ((double)lastRefreshCharacteristicChangedPower.msecsTo(
                                        now)))); //(( (0.048* Output in watts +1.19) * body weight
                                                                          // in kg * 3.5) / 200 ) / 60
                emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

                lastRefreshCharacteristicChangedPower = now;
            }
        }
    } else if (characteristic.uuid() == QBluetoothUuid((quint16)0x2AD2)) {

        union flags {
            struct {
                uint16_t moreData : 1;
                uint16_t avgSpeed : 1;
                uint16_t instantCadence : 1;
                uint16_t avgCadence : 1;
                uint16_t totDistance : 1;
                uint16_t resistanceLvl : 1;
                uint16_t instantPower : 1;
                uint16_t avgPower : 1;
                uint16_t expEnergy : 1;
                uint16_t heartRate : 1;
                uint16_t metabolic : 1;
                uint16_t elapsedTime : 1;
                uint16_t remainingTime : 1;
                uint16_t spare : 3;
            };

            uint16_t word_flags;
        };

        if (newValue.size() < 2) {
            emit debug(QStringLiteral("Truncated FTMS Indoor Bike notification: ") +
                       QString::number(newValue.size()));
            return;
        }
        flags Flags;
        int index = 0;
        Flags.word_flags = (static_cast<uint16_t>(static_cast<uint8_t>(newValue.at(1))) << 8) |
                           static_cast<uint8_t>(newValue.at(0));
        index += 2;

        // Validate all optional fields before accessing QByteArray::at(). Invalid
        // notifications must not reach Qt assertions (seen in issue #5531).
        const int expectedLength = 2 + (!Flags.moreData ? 2 : 0) + (Flags.avgSpeed ? 2 : 0) +
                                   (Flags.instantCadence ? 2 : 0) + (Flags.avgCadence ? 2 : 0) +
                                   (Flags.totDistance ? 3 : 0) + (Flags.resistanceLvl ? 2 : 0) +
                                   (Flags.instantPower ? 2 : 0) + (Flags.avgPower ? 2 : 0) +
                                   (Flags.expEnergy ? 5 : 0) + (Flags.heartRate ? 1 : 0);
        if (newValue.size() < expectedLength) {
            emit debug(QStringLiteral("Truncated FTMS Indoor Bike notification: ") +
                       QString::number(newValue.size()) + QStringLiteral(" expected ") +
                       QString::number(expectedLength));
            return;
        }

        if (!Flags.moreData) {
            if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                Speed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                  (uint16_t)((uint8_t)newValue.at(index)))) /
                        100.0;
            } else {
                Speed = metric::calculateSpeedFromPower(
                    watts(), Inclination.value(), Speed.value(),
                    fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
            }
            index += 2;
            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        }

        if (Flags.avgSpeed) {
            double avgSpeed;
            avgSpeed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index)))) /
                       100.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Speed: ") + QString::number(avgSpeed));
        }

        if (Flags.instantCadence) {
            if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                const double ftmsCadence =
                    ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                              (uint16_t)((uint8_t)newValue.at(index)))) / 2.0;
                if (ftmsCadence > 0 && ftmsCadence < 255) {
                    Cadence = ftmsCadence;
                    lastValidFtmsCadence = now;
                } else if (!ftmsCadenceFresh) {
                    // Keep the most recent Cycling Power / CSC fallback when FTMS
                    // returns zero, rather than alternating between zero and RPM.
                    Cadence = (lastValidNativeCadence.isValid() &&
                               lastValidNativeCadence.msecsTo(now) <= 2000)
                                  ? lastNativeCadence : 0;
                }
            }
            index += 2;
            emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));
        }

        if (Flags.avgCadence) {
            double avgCadence;
            avgCadence = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index)))) /
                         2.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Cadence: ") + QString::number(avgCadence));
        }

        if (Flags.totDistance) {

            /*
             * the distance sent from the most trainers is a total distance, so it's useless for QZ
             *
            Distance = ((double)((((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                                  (uint32_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint32_t)((uint8_t)newValue.at(index)))) /
                       1000.0;*/
            index += 3;
        }

        Distance += ((Speed.value() / 3600000.0) *
                     ((double)lastRefreshCharacteristicChanged2AD2.msecsTo(now)));

        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

        if (Flags.resistanceLvl) {
            Resistance = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
            emit resistanceRead(Resistance.value());
            index += 2;
            emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
            resistance_received = true;
        }
        double ac = 0.01243107769;
        double bc = 1.145964912;
        double cc = -23.50977444;

        double ar = 0.1469553975;
        double br = -5.841344538;
        double cr = 97.62165482;

        if (Cadence.value() && m_watt.value()) {
            m_pelotonResistance =
                (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                           (cr - (m_watt.value() * 132.0 /
                                                  (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
                   br) /
                  (2.0 * ar)) *
                 settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
                settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();
            if (!resistance_received) {
                Resistance = m_pelotonResistance;
                emit resistanceRead(Resistance.value());
                emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
            }
        }


        if (Flags.instantPower) {
            // power table from an user
            double tacx_watt = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
            m_rawWatt = tacx_watt;  // Always update rawWatt from TACX bike data
            if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                           .toString()
                           .startsWith(QStringLiteral("Disabled"))) {
                m_watt = tacx_watt;  // Only update watt if no external power sensor
            }
            index += 2;
            emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
        }

        if (Flags.avgPower && newValue.length() > index + 1) {
            double avgPower;
            avgPower = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;
            emit debug(QStringLiteral("Current Average Watt: ") + QString::number(avgPower));
        }

        if (Flags.expEnergy && newValue.length() > index + 1) {
            KCal = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                             (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;

                   // energy per hour
            index += 2;

                   // energy per minute
            index += 1;
        } else {
            if (watts())
                KCal += ((((0.048 * ((double)watts()) + 1.19) *
                           settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                          200.0) /
                         (60000.0 /
                          ((double)lastRefreshCharacteristicChanged2AD2.msecsTo(
                              now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                       // kg * 3.5) / 200 ) / 60
        }

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = (uint8_t)KeepAwakeHelper::heart();
        else
#endif
        {
            if (Flags.heartRate && !disable_hr_frommachinery && newValue.length() > index) {
                Heart = ((double)(((uint8_t)newValue.at(index))));
                // index += 1; // NOTE: clang-analyzer-deadcode.DeadStores
                emit debug(QStringLiteral("Current Heart: ") + QString::number(Heart.value()));
            } else {
                Flags.heartRate = false;
            }
            heart = Flags.heartRate;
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

        lastRefreshCharacteristicChanged2AD2 = now;
    }

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        Heart = (uint8_t)KeepAwakeHelper::heart();
        debug("Current Heart: " + QString::number(Heart.value()));
    }
#endif
    if (heartRateBeltName.startsWith(QStringLiteral("Disabled")) && (heart == 0 || disable_hr_frommachinery)) {
        update_hr_from_external();
    }


    if (characteristic.uuid() != QBluetoothUuid((quint16)0xFFF4) && characteristic.uuid() != QBluetoothUuid(QStringLiteral("6e40fec2-b5a3-f393-e0a9-e50e24dcca9e")) && 
        THINK_X == false) { // THINK_X sends the crank revs in the power characteristic
        if (Cadence.value() > 0) {
            CrankRevs++;
            LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
        }
    }

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    if (ios_peloton_workaround && cadence && h && firstStateChanged) {
        h->virtualbike_setCadence(currentCrankRevolutions(), lastCrankEventTime());
        h->virtualbike_setHeartRate((uint8_t)currentHeart().value());
    }
#endif
#endif

    emit debug(QStringLiteral("Current CrankRevs: ") + QString::number(CrankRevs));
    emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime));

    if (m_control->error() != QLowEnergyController::NoError)
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
}

void tacxneo2::stateChanged(QLowEnergyService::ServiceState state) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        qDebug() << QStringLiteral("stateChanged") << s->serviceUuid() << s->state();
        if (s->state() != QLowEnergyService::RemoteServiceDiscovered && s->state() != QLowEnergyService::InvalidService) {
            qDebug() << QStringLiteral("not all services discovered");
            return;
        }
    }

    qDebug() << QStringLiteral("all services discovered!");

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (s->state() == QLowEnergyService::RemoteServiceDiscovered) {
            // establish hook into notifications
            connect(s, &QLowEnergyService::characteristicChanged, this, &tacxneo2::characteristicChanged);
            connect(s, &QLowEnergyService::characteristicWritten, this, &tacxneo2::characteristicWritten);
            connect(s, &QLowEnergyService::characteristicRead, this, &tacxneo2::characteristicRead);
            connect(s, SIGNAL(error(QLowEnergyService::ServiceError)), this,
                    SLOT(errorService(QLowEnergyService::ServiceError)));
            connect(s, &QLowEnergyService::descriptorWritten, this, &tacxneo2::descriptorWritten);
            connect(s, &QLowEnergyService::descriptorRead, this, &tacxneo2::descriptorRead);

            qDebug() << s->serviceUuid() << QStringLiteral("connected!");

            if(s->serviceUuid() == QBluetoothUuid(QStringLiteral("fe03a000-17d0-470a-8798-4ad3e1c1f35b")) || 
                s->serviceUuid() == QBluetoothUuid(QStringLiteral("fe031000-17d0-470a-8798-4ad3e1c1f35b"))) {
                qDebug() << "skipping service" << s->serviceUuid();
                continue;
            }

            auto characteristics = s->characteristics();
            for (const QLowEnergyCharacteristic &c : characteristics) {
                qDebug() << QStringLiteral("char uuid") << c.uuid();
                auto descriptors = c.descriptors();
                for (const QLowEnergyDescriptor &d : descriptors) {
                    qDebug() << QStringLiteral("descriptor uuid") << d.uuid();
                }

                if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify) {
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration), descriptor);
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration).uuid()
                                 
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("notification subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Indicate) ==
                           QLowEnergyCharacteristic::Indicate) {
                    QByteArray descriptor;
                    descriptor.append((char)0x02);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration), descriptor);
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration).uuid()
                                 
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("indication subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Read) == QLowEnergyCharacteristic::Read) {
                    // s->readCharacteristic(c);
                    // qDebug() << s->serviceUuid() << c.uuid() << "reading!";
                }

                if (c.properties() & QLowEnergyCharacteristic::Write &&
                    c.uuid() == QBluetoothUuid::CharacteristicType::CyclingPowerControlPoint) {
                    qDebug() << QStringLiteral("CyclingPowerControlPoint found");
                    gattWriteCharControlPointId = c;
                    gattPowerService = s;
                } else if (c.properties() & QLowEnergyCharacteristic::Write &&
                           c.uuid() == QBluetoothUuid(QStringLiteral("6e40fec3-b5a3-f393-e0a9-e50e24dcca9e"))) {
                    qDebug() << QStringLiteral("CustomChar found");
                    gattWriteCharCustomId = c;
                    gattCustomService = s;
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
            emit debug(QStringLiteral("creating virtual bike interface..."));
            auto virtualBike = new virtualbike(this, noWriteResistance, noHeartService, 4, 1);
            connect(virtualBike, &virtualbike::changeInclination, this, &tacxneo2::changeInclination);
            // connect(virtualBike, &virtualbike::powerPacketReceived, this, &tacxneo2::powerPacketReceived);
            // connect(virtualBike, &virtualbike::debug, this, &tacxneo2::debug);
            this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
        }
    }
    firstStateChanged = 1;
    // ********************************************************************************************************
}

void tacxneo2::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));

    initRequest = true;
    emit connectedAndDiscovered();
}

void tacxneo2::descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorRead ") << descriptor.name() << descriptor.uuid() << newValue.toHex(' ');
}

void tacxneo2::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void tacxneo2::characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicRead ") << characteristic.uuid() << newValue.toHex(' ');
}

void tacxneo2::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

#ifdef Q_OS_ANDROID
    QLowEnergyConnectionParameters c;
    c.setIntervalRange(24, 40);
    c.setLatency(0);
    c.setSupervisionTimeout(420);
    m_control->requestConnectionUpdate(c);
#endif

    auto services = m_control->services();
    for (const QBluetoothUuid &s : services) {
        gattCommunicationChannelService.append(m_control->createServiceObject(s));
        connect(gattCommunicationChannelService.constLast(), &QLowEnergyService::stateChanged, this,
                &tacxneo2::stateChanged);
        gattCommunicationChannelService.constLast()->discoverDetails();
    }
}

void tacxneo2::errorService(QLowEnergyService::ServiceError err) {
    const QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    const char *key = metaEnum.valueToKey(err);
    const QString errorName = key ? QString::fromLatin1(key)
                                  : QStringLiteral("UnknownError(%1)").arg(static_cast<int>(err));
    emit debug(QStringLiteral("tacxneo2::errorService") + errorName +
               (m_control ? m_control->errorString() : QString()));
}

void tacxneo2::error(QLowEnergyController::Error err) {
    const QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    const char *key = metaEnum.valueToKey(err);
    const QString errorName = key ? QString::fromLatin1(key)
                                  : QStringLiteral("UnknownError(%1)").arg(static_cast<int>(err));
    emit debug(QStringLiteral("tacxneo2::error") + errorName +
               (m_control ? m_control->errorString() : QString()));
}

void tacxneo2::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        bluetoothDevice = device;
        if(device.name().toUpper().startsWith(QStringLiteral("THINK X")) || device.name().toUpper().startsWith(QStringLiteral("THINK-"))) {
            THINK_X = true;
            qDebug() << "THINK X workaround enabled!";
        }

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &tacxneo2::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &tacxneo2::serviceScanDone);
        connect(m_control, SIGNAL(error(QLowEnergyController::Error)), this, SLOT(error(QLowEnergyController::Error)));
        connect(m_control, &QLowEnergyController::stateChanged, this, &tacxneo2::controllerStateChanged);

        connect(m_control,
                &QLowEnergyController::errorOccurred,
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

bool tacxneo2::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

uint16_t tacxneo2::watts() {
    if (currentCadence().value() == 0) {
        return 0;
    }

    return m_watt.value();
}

void tacxneo2::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");
        initDone = false;
        connectBackLater();
    }
}

resistance_t tacxneo2::pelotonToBikeResistance(int pelotonResistance) {
    for (resistance_t i = 0; i < max_resistance; i++) {
        if (bikeResistanceToPeloton(i) <= pelotonResistance && bikeResistanceToPeloton(i + 1) > pelotonResistance) {
            return i;
        }
    }
    if (pelotonResistance < bikeResistanceToPeloton(1))
        return 0;
    else
        return max_resistance;
}

double tacxneo2::bikeResistanceToPeloton(double resistance) {
    QSettings settings;
    bool tacx_neo2_peloton =
        settings.value(QZSettings::tacx_neo2_peloton, QZSettings::default_tacx_neo2_peloton).toBool();

    if (tacx_neo2_peloton) {
        return (resistance * settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
               settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();
    } else {
        return resistance;
    }
}

// reference https://github.com/zacharyedwardbull/pycycling/blob/3e3ce2df386139a0c9ec9b8fc88c9546593bc66d/pycycling/tacx_trainer_control.py#L270
void tacxneo2::setUserConfiguration(double wheelDiameter, double gearRatio) {
    QSettings settings;
    float userWeight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();

    // Prepare the command bytes according to FE-C protocol
    uint8_t config[] = {0xA4, 0x09, 0x4E, 0x05, 0x37, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};

    // Convert user weight to protocol format (2 bytes, weight/0.01)
    uint16_t weightValue = static_cast<uint16_t>(userWeight / 0.01);
    config[5] = weightValue & 0xFF;
    config[6] = (weightValue >> 8) & 0xFF;

    // Calculate wheel diameter components
    uint8_t wheelDiameterMain = static_cast<uint8_t>(wheelDiameter / 0.01);
    uint8_t wheelDiameterOffset = static_cast<uint8_t>((wheelDiameter - static_cast<double>(static_cast<int>(wheelDiameter * 100) / 100.0)) / 0.001);

    // Set wheel diameter offset in bits 0-3, bicycle weight (0 for now) in bits 4-7
    config[8] = wheelDiameterOffset;

    // Set bicycle weight upper bits (0 for now)
    config[9] = 0;

    // Set main wheel diameter value
    config[10] = wheelDiameterMain;

    // Set gear ratio (value/0.03)
    config[11] = static_cast<uint8_t>(gearRatio / 0.03);

    // Calculate checksum (XOR of all bytes after the first)
    uint8_t checksum = 0;
    for (uint8_t i = 1; i < sizeof(config) - 1; i++) {
        checksum ^= config[i];
    }
    config[12] = checksum;

    // Write the configuration to the device
    writeCharacteristic(config, sizeof(config), QStringLiteral("setUserConfiguration"), false, false);
}
