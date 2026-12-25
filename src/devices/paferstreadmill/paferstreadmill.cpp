#include "paferstreadmill.h"
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif
#include "virtualdevices/virtualtreadmill.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <chrono>

using namespace std::chrono_literals;

#ifdef Q_OS_IOS
extern quint8 QZ_EnableDiscoveryCharsAndDescripttors;
#endif

paferstreadmill::paferstreadmill(uint32_t pollDeviceTime, bool noConsole, bool noHeartService, double forceInitSpeed,
                                 double forceInitInclination) {

#ifdef Q_OS_IOS
    QZ_EnableDiscoveryCharsAndDescripttors = true;
#endif

    QSettings settings;
    bhZx20DualKit = settings.value(QZSettings::pafers_treadmill_bh_zx20_dualkit,
                                  QZSettings::default_pafers_treadmill_bh_zx20_dualkit).toBool();

    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    this->noConsole = noConsole;
    this->noHeartService = noHeartService;

    if (forceInitSpeed > 0)
        lastSpeed = forceInitSpeed;

    if (forceInitInclination > 0)
        lastInclination = forceInitInclination;

    refresh = new QTimer(this);
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &paferstreadmill::update);
    refresh->start(500ms);
}

void paferstreadmill::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                          bool wait_for_response) {
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

    if (wait_for_response) {
        connect(this, &paferstreadmill::packetReceived, &loop, &QEventLoop::quit);
    } else {
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, &loop, &QEventLoop::quit);
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer);

    if (!disable_log) {
        emit debug(QStringLiteral(" >> ") + writeBuffer->toHex(' ') +
                   QStringLiteral(" // ") + info);
    }

    // packets sent from the characChanged event, i don't want to block everything
    if (wait_for_response) {
        timeout.start(400ms);
        loop.exec();

        if (timeout.isActive() == false)
            emit debug(QStringLiteral(" exit for timeout"));
    }
}

void paferstreadmill::updateDisplay(uint16_t elapsed) {
    Q_UNUSED(elapsed);
    uint8_t noOpData[] = {0x55, 0x0d, 0x0a, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

    writeCharacteristic(noOpData, sizeof(noOpData), QStringLiteral("noOp"));
}

void paferstreadmill::forceIncline(double requestIncline) {
    uint8_t incline[] = {0x55, 0x11, 0x01, 0x06};
    incline[3] = (uint8_t)requestIncline;
    writeCharacteristic(incline, sizeof(incline), QStringLiteral("forceIncline ") + QString::number(requestIncline));
}

double paferstreadmill::minStepInclination() { return 1.0; }
double paferstreadmill::minStepSpeed() { return 1.0; }

void paferstreadmill::forceSpeed(double requestSpeed) {
    uint8_t speed[] = {0x55, 0x0f, 0x02, 0x08, 0x00};
    speed[3] = (uint8_t)requestSpeed;
    writeCharacteristic(speed, sizeof(speed), QStringLiteral("forceSpeed ") + QString::number(requestSpeed));
}

void paferstreadmill::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0)
        percentage = 0;
    changeInclination(grade, percentage);
}

bool paferstreadmill::zx20TelemetryFresh() const {
    if (firstCharacteristicChanged)
        return false;
    const qint64 age = lastTimeCharacteristicChanged.msecsTo(QDateTime::currentDateTime());
    return age >= 0 && age <= 3000;
}

void paferstreadmill::armZx20ManualStart() {
    if (bhZx20DualKit && initDone && zx20TelemetryFresh() && Speed.value() == 0.0 &&
        m_control->state() == QLowEnergyController::DiscoveredState)
        zx20ManualStartArmed = true;
}

void paferstreadmill::update() {
    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        if (bhZx20DualKit) {
            if (requestSpeed != -1 || requestInclination != -100)
                emit zx20ControlWarning(tr("ZX20: target was not applied because the treadmill disconnected."));
            requestStart = requestStop = requestPause = -1;
            requestSpeed = -1;
            requestInclination = -100;
            zx20ManualStartArmed = zx20Polling = false;
            zx20StartPhase = 0;
            firstCharacteristicChanged = true;
        }
        emit disconnected();
        return;
    }

    // Targets issued during discovery or reinitialization must never survive
    // into the next connection and move the belt unexpectedly.
    if (bhZx20DualKit && (!initDone || m_control->state() != QLowEnergyController::DiscoveredState) &&
        (requestSpeed != -1 || requestInclination != -100)) {
        requestSpeed = -1;
        requestInclination = -100;
        emit zx20ControlWarning(tr("ZX20: target was not applied because the treadmill is not ready."));
    }

    qDebug() << m_control->state() << bluetoothDevice.isValid() << gattCommunicationChannelService
             << gattWriteCharacteristic.isValid() << initDone << requestSpeed << requestInclination;

    if (initRequest) {
        initRequest = false;
        btinit((lastSpeed > 0 ? true : false));
    } else if (bluetoothDevice.isValid() && m_control->state() == QLowEnergyController::DiscoveredState &&
               gattCommunicationChannelService && gattWriteCharacteristic.isValid() && initDone) {
        QSettings settings;
        // ******************************************* virtual treadmill init *************************************
        if (!firstInit && !this->hasVirtualDevice()) {
            bool virtual_device_enabled =
                settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
            if (virtual_device_enabled) {
                emit debug(QStringLiteral("creating virtual treadmill interface..."));
                auto virtualTreadMill = new virtualtreadmill(this, noHeartService);
                connect(virtualTreadMill, &virtualtreadmill::debug, this, &paferstreadmill::debug);
                connect(virtualTreadMill, &virtualtreadmill::changeInclination, this,
                        &paferstreadmill::changeInclinationRequested);
                this->setVirtualDevice(virtualTreadMill, VIRTUAL_DEVICE_MODE::PRIMARY);
                firstInit = 1;
            }
        }
        // ********************************************************************************************************

        update_metrics(true, watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()));

        if (bhZx20DualKit) {
            // A requestStart can originate from workout autostart or other
            // internal paths. Only the explicit home button arms this profile.
            if (requestStop != -1 || requestPause != -1) {
                zx20StartPhase = 0;
                zx20ManualStartArmed = false;
                zx20Polling = false;
                requestStart = -1;
                if (requestStop != -1) {
                    uint8_t stop[] = {0x55, 0x0a, 0x01, 0x02};
                    writeCharacteristic(stop, sizeof(stop), QStringLiteral("ZX20 stop"));
                }
                requestStop = requestPause = -1;
            } else if (requestStart != -1) {
                requestStart = -1;
                if (zx20ManualStartArmed && zx20StartPhase == 0) {
                    zx20StartPhase = 1;
                    zx20Polling = false;
                }
                zx20ManualStartArmed = false;
            } else if (zx20StartPhase != 0 && (!zx20TelemetryFresh() || Speed.value() != 0.0)) {
                // Never start after telemetry stops or the belt starts moving.
                zx20StartPhase = 0;
            } else if (zx20StartPhase != 0) {
                // One write per update, so Stop/disconnect can cancel between
                // steps. Values are from the observed FitConsole start trace.
                uint8_t begin[] = {0x55, 0x29, 0x04, 0x00, 0x00, 0x00, 0x00};
                uint8_t stop[] = {0x55, 0x0a, 0x01, 0x02};
                uint8_t setup[] = {0x55, 0x01, 0x06, 0x20, 0x00, 0xb0, 0x00, 0xb0, 0x00};
                uint8_t mode[] = {0x55, 0x15, 0x01, 0x00};
                uint8_t speed[] = {0x55, 0x0f, 0x02, 0x01, 0x00};
                uint8_t incline[] = {0x55, 0x11, 0x01, 0x00};
                uint8_t control[] = {0x55, 0x08, 0x01, 0x01};
                uint8_t start[] = {0x55, 0x0a, 0x01, 0x01};
                switch (zx20StartPhase++) {
                case 1: writeCharacteristic(begin, sizeof(begin), "ZX20 begin"); break;
                case 2: writeCharacteristic(stop, sizeof(stop), "ZX20 prepare stop"); break;
                case 3: writeCharacteristic(setup, sizeof(setup), "ZX20 setup"); break;
                case 4: writeCharacteristic(mode, sizeof(mode), "ZX20 mode"); break;
                case 5: writeCharacteristic(speed, sizeof(speed), "ZX20 initial speed"); break;
                case 6: writeCharacteristic(incline, sizeof(incline), "ZX20 initial incline"); break;
                case 7: writeCharacteristic(control, sizeof(control), "ZX20 control mode"); break;
                case 8:
                    writeCharacteristic(start, sizeof(start), "ZX20 start");
                    zx20StartPhase = 0;
                    zx20Polling = true;
                    sec1Update = 0;
                    break;
                }
            } else if (zx20Polling && zx20TelemetryFresh() && Speed.value() > 0.0) {
                // Experimental legacy PAFERS encodings, sent independently.
                // Their effect on ZX20 hardware is not yet verified.
                if (sec1Update >= 2) {
                    updateDisplay(elapsed.value());
                    sec1Update = 0;
                } else if (requestSpeed != -1) {
                    const double target = requestSpeed;
                    requestSpeed = -1;
                    if (target >= 1 && target <= 22 && target == static_cast<int>(target) &&
                        target != Speed.value())
                        forceSpeed(target);
                    else if (target != Speed.value()) {
                        emit debug(QStringLiteral("ZX20 rejected speed target ") + QString::number(target));
                        emit zx20ControlWarning(tr("ZX20: speed %1 km/h is not supported. Use whole numbers from 1 to 22.").arg(target));
                    }
                    ++sec1Update;
                } else if (requestInclination != -100) {
                    const double target = requestInclination;
                    requestInclination = -100;
                    if (target >= 0 && target <= 15 && target == static_cast<int>(target) &&
                        target != Inclination.value())
                        forceIncline(target);
                    else if (target != Inclination.value()) {
                        emit debug(QStringLiteral("ZX20 rejected incline target ") + QString::number(target));
                        emit zx20ControlWarning(tr("ZX20: incline %1 is not supported. Use whole numbers from 0 to 15.").arg(target));
                    }
                    ++sec1Update;
                } else if (++sec1Update >= 2) {
                    updateDisplay(elapsed.value());
                    sec1Update = 0;
                }
            } else if (zx20Polling && ++sec1Update >= 2) {
                // Continue polling while waiting for movement or telemetry.
                updateDisplay(elapsed.value());
                sec1Update = 0;
            }
            if (!zx20Polling || !zx20TelemetryFresh() || Speed.value() <= 0.0) {
                if (requestSpeed != -1 || requestInclination != -100)
                    emit zx20ControlWarning(tr("ZX20: target was not applied because the treadmill is not ready. Check the connection and restart the interval manually."));
                requestSpeed = -1;
                requestInclination = -100;
            }
            return;
        }

        if (requestSpeed != -1) {
            if (requestSpeed != currentSpeed().value() && requestSpeed >= 0 && requestSpeed <= 22) {
                emit debug(QStringLiteral("writing speed ") + QString::number(requestSpeed));
                forceSpeed(requestSpeed);
                QThread::msleep(400);
                forceIncline(Inclination.value());
            }
            requestSpeed = -1;
        } else if (requestInclination != -100) {
            if (requestInclination < 0)
                requestInclination = 0;
            if (requestInclination != currentInclination().value() && requestInclination >= 0 &&
                requestInclination <= 15) {
                emit debug(QStringLiteral("writing incline ") + QString::number(requestInclination));
                forceSpeed(Speed.value());
                QThread::msleep(400);
                forceIncline(requestInclination);
            }
            requestInclination = -100;
        } else if (requestStart != -1) {
            emit debug(QStringLiteral("starting..."));
            lastStart = QDateTime::currentMSecsSinceEpoch();
            uint8_t start[] = {0x55, 0x0a, 0x01, 0x01};
            writeCharacteristic(start, sizeof(start), "start", false, true);
            if (lastSpeed == 0.0) {
                lastSpeed = 0.5;
            }
            requestStart = -1;
            emit tapeStarted();
        } else if (requestStop != -1) {
            emit debug(QStringLiteral("stopping..."));
            uint8_t stop[] = {0x55, 0x0a, 0x01, 0x02};
            writeCharacteristic(stop, sizeof(stop), "stop", false, true);
            // writeCharacteristic(initDataF0C800B8, sizeof(initDataF0C800B8), "stop tape", false, true);
            requestStop = -1;
            lastStop = QDateTime::currentMSecsSinceEpoch();
        } else if (sec1Update++ >= (400 / refresh->interval())) {
            updateDisplay(elapsed.value());
            sec1Update = 0;
        }
    }
}

void paferstreadmill::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void paferstreadmill::characteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                            const QByteArray &newValue) {
    if (bhZx20DualKit) {
        if (sender() != gattCommunicationChannelService) {
            emit debug(QStringLiteral("ZX20 notification ignored: stale service"));
            return;
        }
        if (!characteristic.isValid() || characteristic.uuid() != gattNotify1Characteristic.uuid()) {
            emit debug(QStringLiteral("ZX20 notification ignored: unexpected characteristic ") +
                       characteristic.uuid().toString());
            return;
        }
    }
    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    Q_UNUSED(characteristic);
    QByteArray value = newValue;

    emit debug(QStringLiteral(" << ") + QString::number(value.length()) + QStringLiteral(" ") + value.toHex(' '));

    emit packetReceived();

    if (newValue.length() == 4 && value.at(0) == 0x55 && value.at(1) == 0x09 && value.at(2) == 0x01 &&
        value.at(3) == 0x01) {
        qDebug() << "Paferstreadmill: pressing start button";
        emit tapeStarted();
        if (!bhZx20DualKit)
            requestStart = 1;
        return;
    } else if (newValue.length() == 4 && value.at(0) == 0x55 && value.at(1) == 0x09 && value.at(2) == 0x01 &&
        value.at(3) == 0x00) {
        qDebug() << "Paferstreadmill: pressing stop button";
        if (!bhZx20DualKit)
            requestStop = 1;
        return;
    }

    if ((newValue.length() != 13))
        return;

    // Capability replies can also be 13 bytes (for example 55 b6 0a).
    // Only the captured 55 1d telemetry layout contains speed/inclination.
    if (bhZx20DualKit && (uint8_t(value.at(0)) != 0x55 || uint8_t(value.at(1)) != 0x1d ||
                         uint8_t(value.at(2)) != 0x0a))
        return;

    double speed = GetSpeedFromPacket(value);
    double incline = GetInclinationFromPacket(value);

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        Heart = (uint8_t)KeepAwakeHelper::heart();
    else
#endif
    {
        if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
            update_hr_from_external();
        }
    }

    cadenceFromAppleWatch();

    emit debug(QStringLiteral("Current speed: ") + QString::number(speed));
    emit debug(QStringLiteral("Current incline: ") + QString::number(incline));

    if (Speed.value() != speed) {
        emit speedChanged(speed);
    }
    Speed = speed;
    if (Inclination.value() != incline) {
        emit inclinationChanged(0.0, incline);
    }
    Inclination = incline;

    if (speed > 0) {
        lastSpeed = speed;
        lastInclination = incline;
    }

    // this treadmill has a bug that always send 1km/h even if the tape is stopped
    if (speed > 1.0) {
        lastStart = 0;
    } else {
        lastStop = 0;
    }

    if (!firstCharacteristicChanged) {
        if (watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()))
            KCal +=
                ((((0.048 * ((double)watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) +
                    1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastTimeCharacteristicChanged.msecsTo(
                                QDateTime::currentDateTime())))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                  // kg * 3.5) / 200 ) / 60

        Distance += ((Speed.value() / 3600.0) /
                     (1000.0 / (lastTimeCharacteristicChanged.msecsTo(QDateTime::currentDateTime()))));
    }

    emit debug(QStringLiteral("Current Distance Calculated: ") + QString::number(Distance.value()));
    emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

    if (m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }

    lastTimeCharacteristicChanged = QDateTime::currentDateTime();
    firstCharacteristicChanged = false;
}

double paferstreadmill::GetSpeedFromPacket(const QByteArray &packet) {
    uint8_t convertedData = (uint8_t)packet.at(9);
    uint8_t convertedDataDecimal = (uint8_t)packet.at(10);
    double dataDecimal = ((double)convertedDataDecimal) / 100.0;
    double data = (double)convertedData + dataDecimal;

    // this treadmill always sends speed 1 even if the tape is stopped
    if (!bhZx20DualKit && data == 1)
        data = 0;

    return data;
}

double paferstreadmill::GetInclinationFromPacket(const QByteArray &packet) {
    uint16_t convertedData = packet.at(11);
    double data = convertedData;

    return data;
}

void paferstreadmill::btinit(bool startTape) {
    Q_UNUSED(startTape)
    QSettings settings;
    bool pafers_treadmill_bh_iboxster_plus =
        settings
            .value(QZSettings::pafers_treadmill_bh_iboxster_plus, QZSettings::default_pafers_treadmill_bh_iboxster_plus)
            .toBool();
    if (bhZx20DualKit) {
        const quint64 generation = zx20Generation;
        QLowEnergyService *const service = gattCommunicationChannelService;
        const auto sessionValid = [this, generation, service]() {
            return generation == zx20Generation && service == gattCommunicationChannelService &&
                   m_control && m_control->state() == QLowEnergyController::DiscoveredState;
        };
        // FitConsole connection capture on BH ZX20 Dual / DualKit Smart:
        // Reproduce the observed bytes only; the capture does not establish
        // command success or the meaning of the C0 response status bytes.
        uint8_t queries[] = {0xbb, 0x0c, 0x25, 0x1f, 0xb5, 0xb6, 0xb7, 0xb8, 0x28, 0x0b};
        for (uint8_t command : queries) {
            if (!sessionValid()) return;
            uint8_t query[] = {0x55, command, 0x01, 0xff};
            writeCharacteristic(query, sizeof(query), QStringLiteral("init query"), false, true);
        }
        if (!sessionValid()) return;
        uint8_t consoleMode[] = {0x55, 0x08, 0x01, 0x00};
        uint8_t stop[] = {0x55, 0x0a, 0x01, 0x02};
        writeCharacteristic(consoleMode, sizeof(consoleMode), QStringLiteral("init console mode"), false, true);
        if (!sessionValid()) return;
        writeCharacteristic(stop, sizeof(stop), QStringLiteral("init stop"), false, true);
        if (!sessionValid()) return;
        initDone = true;
        return;
    }

    uint8_t initData1[] = {0x55, 0xbb, 0x01, 0xff};
    uint8_t initData2[] = {0x55, 0x0c, 0x01, 0xff};
    uint8_t initData3[] = {0x55, 0x1f, 0x01, 0xff};
    uint8_t initData3b[] = {0x55, 0x0d, 0x0a, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    uint8_t initData4[] = {0x55, 0x0a, 0x01, 0x02};
    uint8_t initData5[] = {0x55, 0x01, 0x06, 0x39, 0x01, 0x32, 0x19, 0xa5, 0x32};
    uint8_t initData6[] = {0x55, 0x15, 0x01, 0x00};
    uint8_t initData7[] = {0x55, 0x0f, 0x02, 0x01, 0x00};
    uint8_t initData7b[] = {0x55, 0x0f, 0x02, 0x00, 0x0a};
    uint8_t initData8[] = {0x55, 0x11, 0x01, 0x00};
    uint8_t initData9[] = {0x55, 0x08, 0x01, 0x01};
    writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, true);
    writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, true);
    writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, true);
    if (pafers_treadmill_bh_iboxster_plus)
        writeCharacteristic(initData3b, sizeof(initData3b), QStringLiteral("init"), false, true);
    writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, true);
    writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, true);
    writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, true);
    if (pafers_treadmill_bh_iboxster_plus)
        writeCharacteristic(initData7b, sizeof(initData7b), QStringLiteral("init"), false, true);
    else
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, true);
    writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, true);
    writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, true);

    initDone = true;
}

void paferstreadmill::stateChanged(QLowEnergyService::ServiceState state) {
    if (bhZx20DualKit && sender() != gattCommunicationChannelService)
        return;
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));
    if (state == QLowEnergyService::ServiceDiscovered) {
        QBluetoothUuid _gattWriteCharacteristicId(QStringLiteral("72d70002-501f-46f7-95f9-23846ee1aba3"));
        QBluetoothUuid _gattNotify1CharacteristicId(QStringLiteral("72d70003-501f-46f7-95f9-23846ee1aba3"));

        // qDebug() << gattCommunicationChannelService->characteristics();

        gattWriteCharacteristic = gattCommunicationChannelService->characteristic(_gattWriteCharacteristicId);
        gattNotify1Characteristic = gattCommunicationChannelService->characteristic(_gattNotify1CharacteristicId);
        Q_ASSERT(gattWriteCharacteristic.isValid());
        Q_ASSERT(gattNotify1Characteristic.isValid());

        // establish hook into notifications
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, this,
                &paferstreadmill::characteristicChanged);
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, this,
                &paferstreadmill::characteristicWritten);
        connect(gattCommunicationChannelService,
                static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &paferstreadmill::errorService);
        connect(gattCommunicationChannelService, &QLowEnergyService::descriptorWritten, this,
                &paferstreadmill::descriptorWritten);

        subscribeToNotifications();
    }
}

void paferstreadmill::subscribeToNotifications() {
    // FitConsole resets the CCCD before enabling notifications on DualKit.
    QByteArray value;
    value.append(char(bhZx20DualKit ? 0x00 : 0x01));
    value.append(char(0x00));
    gattCommunicationChannelService->writeDescriptor(
        gattNotify1Characteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), value);
}

void paferstreadmill::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));

    if (bhZx20DualKit) {
        if (sender() != gattCommunicationChannelService ||
            descriptor != gattNotify1Characteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration) ||
            initRequest || initDone)
            return;
        if (newValue == QByteArray::fromHex("0000")) {
            gattCommunicationChannelService->writeDescriptor(descriptor, QByteArray::fromHex("0100"));
            return;
        }
        if (newValue != QByteArray::fromHex("0100"))
            return;
    }
    initRequest = true;
    emit connectedAndDiscovered();
}

void paferstreadmill::characteristicWritten(const QLowEnergyCharacteristic &characteristic,
                                            const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void paferstreadmill::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

    QBluetoothUuid _gattCommunicationChannelServiceId(QStringLiteral("72d70001-501f-46f7-95f9-23846ee1aba3"));
    if (bhZx20DualKit) {
        ++zx20Generation;
        initRequest = initDone = false;
        firstCharacteristicChanged = true;
    }
    gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId);
    if (!gattCommunicationChannelService) {
        emit debug(QStringLiteral("PAFERS communication service unavailable"));
        return;
    }
    connect(gattCommunicationChannelService, &QLowEnergyService::stateChanged, this, &paferstreadmill::stateChanged);
    gattCommunicationChannelService->discoverDetails();
}

void paferstreadmill::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("paferstreadmill::errorService ") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void paferstreadmill::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("paferstreadmill::error ") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void paferstreadmill::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        bluetoothDevice = device;
        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &paferstreadmill::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &paferstreadmill::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &paferstreadmill::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &paferstreadmill::controllerStateChanged);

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

void paferstreadmill::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");
        if (bhZx20DualKit) {
            ++zx20Generation;
            initRequest = false;
            if (requestSpeed != -1 || requestInclination != -100)
                emit zx20ControlWarning(tr("ZX20: target was not applied because the treadmill disconnected."));
            requestSpeed = -1;
            requestInclination = -100;
            requestStart = requestStop = requestPause = -1;
            zx20ManualStartArmed = zx20Polling = false;
            zx20StartPhase = 0;
            firstCharacteristicChanged = true;
        }
        initDone = false;
        connectBackLater();
    }
}

bool paferstreadmill::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

bool paferstreadmill::autoPauseWhenSpeedIsZero() {
    if (lastStart == 0 || QDateTime::currentMSecsSinceEpoch() > (lastStart + 10000))
        return true;
    else
        return false;
}

bool paferstreadmill::autoStartWhenSpeedIsGreaterThenZero() {
    if ((lastStop == 0 || QDateTime::currentMSecsSinceEpoch() > (lastStop + 25000)) && requestStop == -1)
        return true;
    else
        return false;
}

