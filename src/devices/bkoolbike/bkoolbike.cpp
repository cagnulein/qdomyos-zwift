#include "bkoolbike.h"
#include "bkoolcadenceparser.h"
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

#include <chrono>

using namespace std::chrono_literals;

namespace {
bool hasExternalCadenceSensor(const QSettings &settings) {
    return !settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                .toString()
                .startsWith(QStringLiteral("Disabled"));
}
} // namespace

bkoolbike::bkoolbike(bool noWriteResistance, bool noHeartService) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &bkoolbike::update);
    refresh->start(200ms);

    writeTimeoutTimer = new QTimer(this);
    writeTimeoutTimer->setSingleShot(true);
    connect(writeTimeoutTimer, &QTimer::timeout, this, &bkoolbike::completeCurrentWrite);
}

bool bkoolbike::customServiceReady() const {
    return m_control && m_control->state() == QLowEnergyController::DiscoveredState &&
           gattCustomService && gattCustomService->state() == QLowEnergyService::ServiceDiscovered &&
           gattWriteCharCustomId.isValid();
}

void bkoolbike::clearServices() {
    initRequest = false;
    initDone = false;
    writeTimeoutTimer->stop();
    writeQueue.clear();
    writeInProgress = false;
    currentWriteWaitingForResponse = false;
    gattCustomService.clear();
    gattPowerService = nullptr;
    gattWriteCharCustomId = QLowEnergyCharacteristic();
    gattWriteCharControlPointId = QLowEnergyCharacteristic();

    // Do not retain service objects from a previous BLE connection.
    const auto oldServices = gattCommunicationChannelService;
    gattCommunicationChannelService.clear();
    for (QLowEnergyService *service : oldServices) {
        disconnect(service, nullptr, this, nullptr);
        service->deleteLater();
    }
}

void bkoolbike::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                    bool wait_for_response) {
    if (!customServiceReady()) {
        qDebug() << QStringLiteral("BKOOL: custom service not ready");
        return;
    }

    WriteRequest request;
    request.data = QByteArray(reinterpret_cast<const char *>(data), data_len);
    request.info = info;
    request.disableLog = disable_log;
    request.waitForResponse = wait_for_response;
    writeQueue.enqueue(request);
    processWriteQueue();
}

void bkoolbike::processWriteQueue() {
    if (writeInProgress || writeQueue.isEmpty()) {
        return;
    }
    if (!customServiceReady()) {
        writeQueue.clear();
        return;
    }

    const WriteRequest request = writeQueue.dequeue();
    writeInProgress = true;
    currentWriteWaitingForResponse = request.waitForResponse;
    // Keep the original response/timeout pacing, without a nested event loop.
    writeTimeoutTimer->start(300);
    if (gattWriteCharCustomId.properties() & QLowEnergyCharacteristic::WriteNoResponse) {
        gattCustomService->writeCharacteristic(gattWriteCharCustomId, request.data,
                                               QLowEnergyService::WriteWithoutResponse);
    } else {
        gattCustomService->writeCharacteristic(gattWriteCharCustomId, request.data);
    }

    if (!request.disableLog) {
        emit debug(QStringLiteral(" >> ") + request.data.toHex(' ') + QStringLiteral(" // ") + request.info);
    }
}

void bkoolbike::completeCurrentWrite() {
    if (!writeInProgress) {
        return;
    }
    writeTimeoutTimer->stop();
    writeInProgress = false;
    currentWriteWaitingForResponse = false;
    // Dispatch the next packet after the current BLE callback has returned.
    QTimer::singleShot(0, this, &bkoolbike::processWriteQueue);
}

void bkoolbike::changePower(int32_t power) {
    RequestedPower = power;

    if (power < 0) {
        power = 0;
    }

    forcePower(power);
}

void bkoolbike::forcePower(int32_t power) {
    // FE-C "Set Target Power" command (page 0x31)
    // Power is sent in 1/4 watt units (0.25W resolution)
    // Bytes: [0x31][0x25][0xFF][0xFF][0xFF][0xFF][power_low][power_high]

    QSettings settings;
    const double watt_gain = settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
    const double watt_offset = settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();
    const double adjusted_power = (power / watt_gain) - watt_offset;
    const uint16_t power_quarter_watts = (uint16_t)(adjusted_power * 4);

    uint8_t power_cmd[] = {0x31, 0x25, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00};
    power_cmd[6] = (uint8_t)(power_quarter_watts & 0xFF);        // Low byte
    power_cmd[7] = (uint8_t)((power_quarter_watts >> 8) & 0xFF); // High byte

    writeCharacteristic(power_cmd, sizeof(power_cmd),
                       QStringLiteral("forcePower ") + QString::number(adjusted_power) + QStringLiteral("W"),
                       false, false);
}

void bkoolbike::forceInclination(double inclination) {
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

    const auto virtualBike = VirtualBike();
    Resistance = displayedResistance(Resistance.value(), lastLocalResistanceCommand,
                                     !autoResistance() || (virtualBike && virtualBike->ftmsDeviceConnected()));

    QByteArray inc = BkoolCadence::gradeCommand(inclination, bkool_smart_pro_2);
    writeCharacteristic(reinterpret_cast<uint8_t *>(inc.data()), inc.size(), QStringLiteral("changeInclination"), false, false);
}

void bkoolbike::update() {
    if (!m_control) return;
    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        emit disconnected();
        return;
    }

    if (initRequest && customServiceReady()) {
        initRequest = false;
        initDone = true;
        QSettings settings;
        bool tacx_neo2_peloton =
            settings.value(QZSettings::tacx_neo2_peloton, QZSettings::default_tacx_neo2_peloton).toBool();
        if (tacx_neo2_peloton)
            requestInclination = 0;

        if (bkool_smart_pro_2) {
            uint8_t reset[] = {0x30, 0x25, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00};
            writeCharacteristic(reset, sizeof(reset), QStringLiteral("Smart Pro 2 reset"), false, false);
            const double weight = settings.value(QZSettings::weight, QZSettings::default_weight).toDouble();
            const double bikeWeight = settings.value(QZSettings::bike_weight, QZSettings::default_bike_weight).toDouble();
            QByteArray config = BkoolCadence::smartPro2UserConfiguration(weight, bikeWeight > 0 ? bikeWeight : 7.5);
            writeCharacteristic(reinterpret_cast<uint8_t *>(config.data()), config.size(), QStringLiteral("Smart Pro 2 user configuration"), false, false);
            uint8_t wind[] = {0x32, 0x25, 0xff, 0xff, 0xff, 0x29, 0x7f, 0x64};
            writeCharacteristic(wind, sizeof(wind), QStringLiteral("Smart Pro 2 wind"), false, false);
            QByteArray grade = BkoolCadence::gradeCommand(0.0, true);
            writeCharacteristic(reinterpret_cast<uint8_t *>(grade.data()), grade.size(), QStringLiteral("Smart Pro 2 neutral grade"), false, false);
        } else {
        uint8_t init1[] = {0x30, 0x25, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
        uint8_t init2[] = {0x32, 0x25, 0xff, 0xff, 0xff, 0x1e, 0x7f, 0x00};
        uint8_t init3[] = {0x33, 0x25, 0xff, 0xff, 0xff, 0x20, 0x4e, 0x00};
        writeCharacteristic(init1, sizeof(init1), QStringLiteral("init1"), false, false);
        writeCharacteristic(init2, sizeof(init2), QStringLiteral("init2"), false, false);
        writeCharacteristic(init3, sizeof(init3), QStringLiteral("init3"), false, false);

        if (bkool_fitness_bike) {
            // BKOOLFITNESSBIKE specific init packets
            uint8_t init4[] = {0x37, 0x4c, 0x1d, 0xff, 0x80, 0x0c, 0x46, 0x21};
            uint8_t init5[] = {0x37, 0xc8, 0x19, 0xff, 0xe0, 0x0a, 0x46, 0x21};
            uint8_t init6[] = {0x37, 0xc8, 0x19, 0xff, 0xe0, 0x0a, 0x46, 0x21};
            uint8_t init7[] = {0x32, 0x25, 0xff, 0xff, 0xff, 0x25, 0x7f, 0x00};
            writeCharacteristic(init4, sizeof(init4), QStringLiteral("init4"), false, true);
            writeCharacteristic(init5, sizeof(init5), QStringLiteral("init5"), false, true);
            writeCharacteristic(init6, sizeof(init6), QStringLiteral("init6"), false, true);
            writeCharacteristic(init7, sizeof(init7), QStringLiteral("init7"), false, false);
        } else {
            // BKOOLSMARTPRO init packets
            uint8_t init4[] = {0x37, 0x4c, 0x1d, 0xff, 0x80, 0x0c, 0x46, 0x21};
            uint8_t init5[] = {0x37, 0xee, 0x16, 0xff, 0x80, 0x0c, 0x46, 0x21};
            writeCharacteristic(init4, sizeof(init4), QStringLiteral("init4"), false, true);
            writeCharacteristic(init5, sizeof(init5), QStringLiteral("init5"), false, true);
        }

        } // legacy initialization
    } else if (bluetoothDevice.isValid() && customServiceReady() && initDone) {
        update_metrics(false, watts());
        if (writeInProgress || !writeQueue.isEmpty())
            return;

        // updating the treadmill console every second
        if (sec1Update++ == (500 / refresh->interval())) {
            sec1Update = 0;
            // updateDisplay(elapsed);
        }

        // Send poll command for BKOOLFITNESSBIKE
        /*
        if (bkool_fitness_bike) {
            uint8_t poll[] = {0x37, 0xc8, 0x19, 0xff, 0xe0, 0x0a, 0x46, 0x21};
            writeCharacteristic(poll, sizeof(poll), QStringLiteral("poll"), false, false);
        }*/

        auto virtualBike = this->VirtualBike();
        const bool externalFtmsConnected = virtualBike && virtualBike->ftmsDeviceConnected();
        if (externalFtmsConnected || requestPower > 0) {
            // Do not restore an obsolete local resistance after external/ERG control.
            lastLocalResistanceCommand = -1;
        }

        if (requestResistance != -1) {
            // When standalone, telemetry is an estimate and cannot tell whether
            // the last locally requested resistance has already been written.
            if (!externalFtmsConnected || requestResistance != currentResistance().value() ||
                lastGearValue != gears()) {
                emit debug(QStringLiteral("writing resistance ") + QString::number(requestResistance));
                if (!externalFtmsConnected && (requestPower == 0 || requestPower == -1)) {
                    // bike::changeResistance already applies difficulty and gears
                    // to requestResistance. Display the original QZ tile value to
                    // avoid accumulating the gear modifier on every +/- press.
                    lastLocalResistanceCommand = lastRawRequestedResistanceValue;
                    requestInclination = requestResistance / 10.0;
                }
                // forceResistance(requestResistance);;
            }
            requestResistance = -1;
        }

        if (lastGearValue != gears() && requestInclination == -100) {
            // If the user only changes gears before ever touching inclination/resistance,
            // we still need a baseline command; otherwise no packet is sent at all.
            requestInclination =
                (lastRawRequestedInclinationValue != -100) ? lastRawRequestedInclinationValue : 0.0;
        }

        if (requestInclination != -100) {
            emit debug(QStringLiteral("writing inclination ") + QString::number(requestInclination));
            forceInclination(requestInclination + gearsModifier()); // since this bike doesn't have the concept of resistance,
                                                            // i'm using the gears in the inclination
            requestInclination = -100;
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

void bkoolbike::powerPacketReceived(const QByteArray &b) {
    Q_UNUSED(b)
    /*
    if(gattPowerService)
        writeCharacteristic((uint8_t*)b.constData(), b.length(), "powerPacketReceived bridge", false, false);
    else
        qDebug() << "no power service found" << b;
        */
}

void bkoolbike::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void bkoolbike::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (writeInProgress && currentWriteWaitingForResponse && sender() == gattCustomService.data()) {
        completeCurrentWrite();
    }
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

    if (characteristic.uuid() == QBluetoothUuid((quint16)0x2A5B)) {
        lastPacket = newValue;

        // Only parse and update cadence from internal CSC if no external cadence sensor configured
        if (!hasExternalCadenceSensor(settings)) {
            uint8_t index = 1;

            if (newValue.at(0) == 0x02 && newValue.length() < 4) {
                emit debug(QStringLiteral("Crank revolution data present with wrong bytes ") +
                           QString::number(newValue.length()));
                return;
            } else if (newValue.at(0) == 0x01 && newValue.length() < 6) {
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

            int16_t deltaT = LastCrankEventTimeRead - oldLastCrankEventTime;
            if (deltaT < 0) {
                deltaT = LastCrankEventTimeRead + 65535 - oldLastCrankEventTime;
            }

            if (CrankRevsRead != oldCrankRevs && deltaT) {
                double cadence = (((double)CrankRevsRead - (double)oldCrankRevs) / (double)deltaT) * 1024.0 * 60.0;
                if (cadence >= 0 && cadence < 255) {
                    Cadence = cadence;
                }
                lastGoodCadence = now;
            } else if (lastGoodCadence.msecsTo(now) > 2000) {
                Cadence = 0;
            }

            oldLastCrankEventTime = LastCrankEventTimeRead;
            oldCrankRevs = CrankRevsRead;
        }

        Speed = Cadence.value() *
                settings.value(QZSettings::cadence_sensor_speed_ratio, QZSettings::default_cadence_sensor_speed_ratio)
                    .toDouble();

        Distance += ((Speed.value() / 3600000.0) *
                     ((double)lastRefreshCharacteristicChanged.msecsTo(now)));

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
        const auto virtualBike = VirtualBike();
        Resistance = displayedResistance(Resistance.value(), lastLocalResistanceCommand,
                                         !autoResistance() || (virtualBike && virtualBike->ftmsDeviceConnected()));
        emit resistanceRead(Resistance.value());

        if (watts())
            KCal +=
                ((((0.048 * ((double)watts()) + 1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                  // kg * 3.5) / 200 ) / 60
        lastRefreshCharacteristicChanged = now;

        emit debug(QStringLiteral("Current CrankRevsRead: ") + QString::number(CrankRevsRead));
        emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime));
        emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));
        emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));
    } else if (characteristic.uuid() == QBluetoothUuid(QStringLiteral("f03ee006-4910-473c-be46-960948c2f59c"))) {
        const double customCadence = BkoolCadence::parseModelCustomCadence(newValue, bkool_prefer_custom_cadence, bkool_smart_pro_2);
        if (!hasExternalCadenceSensor(settings)) {
            if (customCadence >= 0.0) {
                Cadence = customCadence;
                lastGoodCadence = now;
                emit debug(QStringLiteral("Bkool Custom Cadence: ") + QString::number(Cadence.value()));
            } else {
                emit debug(QStringLiteral("Bkool Custom Cadence rejected: ") + newValue.toHex(' '));
            }
        }
    } else if (characteristic.uuid() == QBluetoothUuid::HeartRateMeasurement) {
        if (newValue.length() > 1) {
            Heart = newValue[1];
        }

        emit debug(QStringLiteral("Current heart: ") + QString::number(Heart.value()));
    } else if (characteristic.uuid() == QBluetoothUuid::CyclingPowerMeasurement) {
        // Flags and instantaneous power require at least four bytes.
        if (newValue.size() < 4) {
            emit debug(QStringLiteral("Bkool Cycling Power packet too short: ") + newValue.toHex(' '));
            return;
        }
        uint16_t flags = (((uint16_t)((uint8_t)newValue.at(1)) << 8) | (uint16_t)((uint8_t)newValue.at(0)));
        const bool cadence_present = (flags & 0x30u) != 0u;
        int index = 4;

        if (newValue.length() > 3) {
            m_watt = (((uint16_t)((uint8_t)newValue.at(3)) << 8) | (uint16_t)((uint8_t)newValue.at(2)));
        }

        lastPowerSample = now;
        emit powerChanged(m_watt.value());
        emit debug(QStringLiteral("Current watt: ") + QString::number(m_watt.value()));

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

        if (cadence_present) {
            const BkoolCadence::PowerSample sample =
                BkoolCadence::parsePowerSample(newValue, flags, index, bkool_prefer_custom_cadence,
                                               !bkool_fitness_bike);
            // Retain the existing revolution/timestamp publication for virtual
            // CSC/DirCon clients, even when the advertised crank data is empty.
            if (sample.hasPublicationCounter) {
                CrankRevs = sample.publicationCounter.revolutions;
                LastCrankEventTime = sample.publicationCounter.eventTime;
            }

            if (!hasExternalCadenceSensor(settings)) {
                if (sample.emptyCrankFields) {
                    emit debug(QStringLiteral("Bkool Cycling Power crank fields are empty, waiting for custom cadence"));
                }
                if (sample.hasCadenceCounter) {
                    // The first cumulative reading is a baseline, not a
                    // revolution since the bike was connected. Wheel and crank
                    // counters also need independent baselines on source switches.
                    if (powerCadenceBaselineValid &&
                        powerCadencePrevious.isWheel == sample.cadenceCounter.isWheel) {
                        const double cadence = BkoolCadence::cadenceFromCounters(
                            powerCadencePrevious, sample.cadenceCounter,
                            bkool_prefer_custom_cadence ? BkoolCadence::kMaxCadenceRpm : 0.0);
                        if (cadence > 0.0) {
                            Cadence = cadence;
                            lastGoodCadence = now;
                        }
                    }
                    powerCadencePrevious = sample.cadenceCounter;
                    powerCadenceBaselineValid = true;
                }
                // Smart Pro notifications can be more than 2 seconds apart.
                // Keep the existing Smart Bike v1 timeout; allow jitter on Smart Pro.
                const int cadenceTimeoutMs = bkool_prefer_custom_cadence && !bkool_fitness_bike ? 3000 : 2000;
                if (lastGoodCadence.msecsTo(now) > cadenceTimeoutMs) {
                    Cadence = 0;
                }
            }

            emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));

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
                         ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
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
            const auto virtualBike = VirtualBike();
            Resistance = displayedResistance(Resistance.value(), lastLocalResistanceCommand,
                                             !autoResistance() || (virtualBike && virtualBike->ftmsDeviceConnected()));
            emit resistanceRead(Resistance.value());
            qDebug() << QStringLiteral("Current Resistance Calculated: ") + QString::number(Resistance.value());

            if (watts())
                KCal +=
                    ((((0.048 * ((double)watts()) + 1.19) *
                       settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                      200.0) /
                     (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                    now)))); //(( (0.048* Output in watts +1.19) * body weight
                                                                      // in kg * 3.5) / 200 ) / 60
            lastRefreshCharacteristicChanged = now;
            emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));
        }
    }

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        Heart = (uint8_t)KeepAwakeHelper::heart();
        debug("Current Heart: " + QString::number(Heart.value()));
    }
#endif
    if (heartRateBeltName.startsWith(QStringLiteral("Disabled")) && Heart.value() == 0) {
        update_hr_from_external();
    }

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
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

void bkoolbike::stateChanged(QLowEnergyService::ServiceState state) {
    if (!m_control || m_control->state() != QLowEnergyController::DiscoveredState) return;
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        qDebug() << QStringLiteral("stateChanged") << s->serviceUuid() << s->state();
        if (s->state() != QLowEnergyService::ServiceDiscovered && s->state() != QLowEnergyService::InvalidService) {
            qDebug() << QStringLiteral("not all services discovered");
            return;
        }
    }

    qDebug() << QStringLiteral("all services discovered!");

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (s->state() == QLowEnergyService::ServiceDiscovered) {
            // establish hook into notifications
            connect(s, &QLowEnergyService::characteristicChanged, this, &bkoolbike::characteristicChanged);
            connect(s, &QLowEnergyService::characteristicWritten, this, &bkoolbike::characteristicWritten);
            connect(s, &QLowEnergyService::characteristicRead, this, &bkoolbike::characteristicRead);
            connect(s, SIGNAL(error(QLowEnergyService::ServiceError)), this,
                    SLOT(errorService(QLowEnergyService::ServiceError)));
            connect(s, &QLowEnergyService::descriptorWritten, this, &bkoolbike::descriptorWritten);
            connect(s, &QLowEnergyService::descriptorRead, this, &bkoolbike::descriptorRead);

            qDebug() << s->serviceUuid() << QStringLiteral("connected!");

            auto characteristics = s->characteristics();
            for (const QLowEnergyCharacteristic &c : characteristics) {
                qDebug() << QStringLiteral("char uuid") << c.uuid() << QStringLiteral("handle") << c.handle()
                         << QStringLiteral("properties") << c.properties();
                auto descriptors = c.descriptors();
                for (const QLowEnergyDescriptor &d : descriptors) {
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

                if (c.properties() & QLowEnergyCharacteristic::Write &&
                    c.uuid() == QBluetoothUuid::CyclingPowerControlPoint) {
                    qDebug() << QStringLiteral("CyclingPowerControlPoint found");
                    gattWriteCharControlPointId = c;
                    gattPowerService = s;
                } else if (/*c.properties() & QLowEnergyCharacteristic::Write &&*/
                           c.uuid() == QBluetoothUuid(QStringLiteral("f03ee002-4910-473c-be46-960948c2f59c"))) {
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
            connect(virtualBike, &virtualbike::changeInclination, this, &bkoolbike::changeInclination);
            // connect(virtualBike, &virtualbike::powerPacketReceived, this, &bkoolbike::powerPacketReceived);
            // connect(virtualBike, &virtualbike::debug, this, &bkoolbike::debug);
            this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
        }
    }
    firstStateChanged = 1;
    // ********************************************************************************************************
}

void bkoolbike::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));

    if (!initDone) {
        initRequest = true;
    }
    emit connectedAndDiscovered();
}

void bkoolbike::descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorRead ") << descriptor.name() << descriptor.uuid() << newValue.toHex(' ');
}

void bkoolbike::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (writeInProgress && !currentWriteWaitingForResponse && sender() == gattCustomService.data() &&
        characteristic == gattWriteCharCustomId) {
        completeCurrentWrite();
    }
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void bkoolbike::characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicRead ") << characteristic.uuid() << newValue.toHex(' ');
}

void bkoolbike::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

#ifdef Q_OS_ANDROID
    QLowEnergyConnectionParameters c;
    c.setIntervalRange(24, 40);
    c.setLatency(0);
    c.setSupervisionTimeout(420);
    m_control->requestConnectionUpdate(c);
#endif

    clearServices();
    const auto services = m_control->services();
    for (const QBluetoothUuid &s : services) {
        auto *service = m_control->createServiceObject(s, this);
        if (!service) {
            continue;
        }
        gattCommunicationChannelService.append(service);
        connect(service, &QLowEnergyService::stateChanged, this, &bkoolbike::stateChanged);
    }
    for (QLowEnergyService *service : qAsConst(gattCommunicationChannelService)) {
        service->discoverDetails();
    }
}

void bkoolbike::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("bkoolbike::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void bkoolbike::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("bkoolbike::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void bkoolbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        bluetoothDevice = device;

        // Keep the model-specific initialization independent of cadence policy.
        bkool_fitness_bike = device.name().startsWith(QStringLiteral("BKOOLFITNESSBIKE"), Qt::CaseInsensitive);
        bkool_prefer_custom_cadence = BkoolCadence::prefersCustomCadence(device.name());
        bkool_smart_pro_2 = BkoolCadence::isSmartPro2(device.name());
        if (bkool_fitness_bike) {
            emit debug(QStringLiteral("BKOOLFITNESSBIKE model detected"));
        }

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &bkoolbike::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &bkoolbike::serviceScanDone);
        connect(m_control, SIGNAL(error(QLowEnergyController::Error)), this, SLOT(error(QLowEnergyController::Error)));
        connect(m_control, &QLowEnergyController::stateChanged, this, &bkoolbike::controllerStateChanged);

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

bool bkoolbike::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

uint16_t bkoolbike::watts() {
    // A valid Smart Pro 2 power reading is independent of cadence.
    // Avoid publishing stale power when notifications stop.
    if (bkool_smart_pro_2 && (!lastPowerSample.isValid() ||
        lastPowerSample.msecsTo(QDateTime::currentDateTime()) > 5000))
        return 0;
    return BkoolCadence::reportedPower(static_cast<quint16>(m_watt.value()), currentCadence().value(), bkool_smart_pro_2);
}

void bkoolbike::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        powerCadenceBaselineValid = false;
        lastPowerSample = QDateTime();
        clearServices();
        qDebug() << QStringLiteral("trying to connect back again...");
        initDone = false;
        connectBackLater();
    }
}

resistance_t bkoolbike::pelotonToBikeResistance(int pelotonResistance) {
    for (resistance_t i = 0; i < max_resistance; i++) {
        if (bikeResistanceToPeloton(i) <= pelotonResistance && bikeResistanceToPeloton(i + 1) >= pelotonResistance) {
            return i;
        }
    }
    if (pelotonResistance < bikeResistanceToPeloton(1))
        return 0;
    else
        return max_resistance;
}

double bkoolbike::bikeResistanceToPeloton(double resistance) {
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
