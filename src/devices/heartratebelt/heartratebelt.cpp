#include "heartratebelt.h"
#include "homeform.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QEventLoop>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>

heartratebelt::heartratebelt() {
    // Initialize the update timer to run every second
    updateTimer = new QTimer(this);
    updateTimer->setInterval(1000);  // 1 second
    connect(updateTimer, &QTimer::timeout, this, &heartratebelt::update);
    updateTimer->start();
    reconnectTimer = new QTimer(this);
    reconnectTimer->setSingleShot(true);
    connect(reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!disconnectingForGood && m_control &&
            m_control->state() == QLowEnergyController::UnconnectedState) {
            qDebug() << QStringLiteral("HR GATT reconnect");
            m_control->connectToDevice();
        }
    });
}

heartratebelt::~heartratebelt() {
    disconnectingForGood = true;
    reconnectTimer->stop();
    updateTimer->stop();
    if (m_control)
        QObject::disconnect(m_control, nullptr, this, nullptr);
    resetGattConnection();
}

void heartratebelt::scheduleReconnect() {
    if (!disconnectingForGood && m_control &&
        m_control->state() == QLowEnergyController::UnconnectedState &&
        !reconnectTimer->isActive())
        reconnectTimer->start(1000);
}

void heartratebelt::resetGattConnection() {
    QLowEnergyService *oldHeart = gattCommunicationChannelService;
    QLowEnergyService *oldBattery = gattBatteryService;
    if (oldHeart || oldBattery)
        qDebug() << QStringLiteral("HR GATT reset") << oldHeart << oldBattery;
    gattCommunicationChannelService = nullptr;
    gattBatteryService = nullptr;
    gattNotifyCharacteristic = QLowEnergyCharacteristic();
    heartServiceConfigured = false;
    batteryServiceConfigured = false;
    for (QLowEnergyService *service : {oldHeart, oldBattery}) {
        if (service) {
            QObject::disconnect(service, nullptr, this, nullptr);
            service->deleteLater();
        }
    }
}

bool heartratebelt::isCurrentService(QObject *service) const {
    return !disconnectingForGood && m_control &&
           m_control->state() == QLowEnergyController::DiscoveredState &&
           service && (service == gattCommunicationChannelService || service == gattBatteryService);
}

void heartratebelt::update() {
    // Cached iOS devices must not stay in ConnectingState indefinitely either.
    if (!disconnectingForGood && m_control &&
        m_control->state() == QLowEnergyController::ConnectingState &&
        !connectingTime.isNull() &&
        connectingTime.msecsTo(QDateTime::currentDateTime()) > CONNECTION_TIMEOUT) {
        emit debug(QStringLiteral("Connection timeout in ConnectingState - disconnecting and retrying..."));
        connectingTime = QDateTime();
        disconnectBluetooth();
        // The controller's UnconnectedState handler owns retry scheduling.
        scheduleReconnect();
    }

    // A watch that stops broadcasting keeps the link up, and a lost link sends nothing more: either way the
    // last heart rate would stay in the tile, the workout and Zwift. Send 0 once instead, as with no sensor
    if (!heartRateSilent && lastHeartRateTime.isValid() &&
        lastHeartRateTime.msecsTo(QDateTime::currentDateTime()) > NO_HEART_RATE_TIMEOUT) {
        heartRateSilent = true;
        Heart = 0;
        emit debug(QStringLiteral("no heart rate for %1 s, heart rate set to 0").arg(NO_HEART_RATE_TIMEOUT / 1000));
        emit heartRate(0);
        if (homeform::singleton())
            homeform::singleton()->setToastRequested(
                QObject::tr("%1 (HR sensor): no heart rate. Make sure it is broadcasting heart rate.")
                    .arg(bluetoothDevice.name()));
    }
}

void heartratebelt::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void heartratebelt::disconnectBluetooth() {
    qDebug() << QStringLiteral("heartratebelt::disconnect") << m_control;

    if (m_control) {
        m_control->disconnectFromDevice();
    }
}

void heartratebelt::disconnectForGood() {
    disconnectingForGood = true;
    reconnectTimer->stop();
    updateTimer->stop();
    resetGattConnection();
    disconnectBluetooth();
}

void heartratebelt::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (!isCurrentService(sender()) || !characteristic.isValid())
        return;
    const auto uuid = characteristic.uuid();
    if (uuid != QBluetoothUuid(QBluetoothUuid::HeartRateMeasurement) &&
        uuid != QBluetoothUuid((quint16)0x2A19))
        return;
    emit packetReceived();

    emit debug(QStringLiteral(" << ") + newValue.toHex(' '));

    // Handle Battery Service
    if (characteristic.uuid() == QBluetoothUuid((quint16)0x2A19)) {
        if(newValue.length() > 0) {
            uint8_t battery = (uint8_t)newValue.at(0);
            if(battery != battery_level) {
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("%1 Battery Level %2 %").arg(bluetoothDevice.name(), QString::number(battery)));
            }
            battery_level = battery;
            qDebug() << QStringLiteral("battery: ") << battery;
        }
        return;
    }

    // Handle Heart Rate Measurement according to Bluetooth Heart Rate Profile
    if (newValue.length() > 1) {
        uint8_t flags = (uint8_t)newValue[0];
        int index = 1;

        // Bit 0: Heart Rate Value Format
        // 0 = UINT8, 1 = UINT16
        bool hrFormat16bit = (flags & 0x01) != 0;

        if (hrFormat16bit && newValue.length() < 3)
            return;
        if (hrFormat16bit) {
            // 16-bit heart rate value
            Heart = (uint16_t)(((uint8_t)newValue[2] << 8) | (uint8_t)newValue[1]);
            index = 3;
        } else {
            // 8-bit heart rate value
            Heart = (uint8_t)newValue[1];
            index = 2;
        }
        // 0 is what some chest straps send without skin contact: not a heart rate
        if (Heart.value() > 0) {
            lastHeartRateTime = QDateTime::currentDateTime();
            if (heartRateSilent) {
                heartRateSilent = false;
                emit debug(QStringLiteral("heart rate is back"));
                if (homeform::singleton())
                    homeform::singleton()->setToastRequested(
                        QObject::tr("%1 (HR sensor) connected!").arg(bluetoothDevice.name()));
            }
        }
        emit heartRate((uint8_t)Heart.value());

        // Bit 3: Energy Expended Status
        // If set, 2 bytes of Energy Expended follow the HR value
        bool energyExpendedPresent = (flags & 0x08) != 0;
        if (energyExpendedPresent) {
            index += 2; // Skip 2 bytes of energy expended
        }

        // Bit 4: RR-Interval
        // If set, one or more RR-Interval values are present (2 bytes each)
        // RR-Interval is in units of 1/1024 seconds
        bool rrIntervalPresent = (flags & 0x10) != 0;
        if (rrIntervalPresent) {
            while (index + 1 < newValue.length()) {
                uint16_t rrRaw = (uint16_t)(((uint8_t)newValue[index + 1] << 8) | (uint8_t)newValue[index]);
                // Convert from 1/1024 seconds to milliseconds
                double rrMs = (rrRaw / 1024.0) * 1000.0;
                emit debug(QStringLiteral("RR-Interval: ") + QString::number(rrMs, 'f', 1) + QStringLiteral(" ms"));
                emit rrIntervalReceived(rrMs);
                index += 2;
            }
        }
    }

    emit debug(QStringLiteral("Current heart: ") + QString::number(Heart.value()));
}

void heartratebelt::stateChanged(QLowEnergyService::ServiceState state) {
    auto *service = qobject_cast<QLowEnergyService *>(sender());
    if (!isCurrentService(service))
        return;
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    if (state == QLowEnergyService::ServiceDiscovered) {
        // Check if this is the Battery Service
        if (service == gattBatteryService) {
            if (batteryServiceConfigured)
                return;
            batteryServiceConfigured = true;
            // Handle Battery Service
            auto characteristics_list = gattBatteryService->characteristics();
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                emit debug(QStringLiteral("battery characteristic ") + c.uuid().toString());
            }

            connect(gattBatteryService, &QLowEnergyService::characteristicChanged, this,
                    &heartratebelt::characteristicChanged, Qt::UniqueConnection);
            connect(gattBatteryService,
                    static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                    this, &heartratebelt::errorService, Qt::UniqueConnection);

            // Enable notifications for battery level
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify) {
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    const auto ccc = c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration);
                    if (ccc.isValid())
                        gattBatteryService->writeDescriptor(ccc, descriptor);
                }
            }
            return;
        }

        // Only configure the current heart-rate service once.
        if (service != gattCommunicationChannelService || heartServiceConfigured)
            return;
        auto characteristics_list = gattCommunicationChannelService->characteristics();
        for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
            emit debug(QStringLiteral("characteristic ") + c.uuid().toString());
        }

        gattNotifyCharacteristic =
            gattCommunicationChannelService->characteristic(QBluetoothUuid(QBluetoothUuid::HeartRateMeasurement));
        if(!gattNotifyCharacteristic.isValid()) {
            qDebug() << "gattNotifyCharacteristic not valid for HR";
            return;
        }

        const auto ccc = gattNotifyCharacteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration);
        if (!ccc.isValid()) {
            qWarning() << QStringLiteral("HR GATT notification descriptor invalid");
            return;
        }
        heartServiceConfigured = true;
        // establish hook into notifications
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, this,
                &heartratebelt::characteristicChanged, Qt::UniqueConnection);
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, this,
                &heartratebelt::characteristicWritten, Qt::UniqueConnection);
        connect(gattCommunicationChannelService,
                static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &heartratebelt::errorService, Qt::UniqueConnection);
        connect(gattCommunicationChannelService, &QLowEnergyService::descriptorWritten, this,
                &heartratebelt::descriptorWritten, Qt::UniqueConnection);

        QByteArray descriptor;
        descriptor.append((char)0x01);
        descriptor.append((char)0x00);
        gattCommunicationChannelService->writeDescriptor(ccc, descriptor);
    }
}

void heartratebelt::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    if (!isCurrentService(sender()))
        return;
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));
}

void heartratebelt::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (!isCurrentService(sender()))
        return;
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void heartratebelt::serviceScanDone(void) {
    if (disconnectingForGood || !m_control || sender() != m_control ||
        m_control->state() != QLowEnergyController::DiscoveredState ||
        gattCommunicationChannelService || gattBatteryService)
        return;
    emit debug(QStringLiteral("serviceScanDone"));

    auto services_list = m_control->services();
    for (const QBluetoothUuid &s : qAsConst(services_list)) {
        qDebug() << QStringLiteral("heartRateBelt services ") << s.toString();
        if (s == QBluetoothUuid::HeartRate) {
            QBluetoothUuid _gattCommunicationChannelServiceId(QBluetoothUuid::HeartRate);
            gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId, this);
            if (!gattCommunicationChannelService) {
                qWarning() << QStringLiteral("HR GATT service creation failed");
                continue;
            }
            connect(gattCommunicationChannelService, &QLowEnergyService::stateChanged, this,
                    &heartratebelt::stateChanged, Qt::UniqueConnection);
            gattCommunicationChannelService->discoverDetails();
        }
        else if (s == QBluetoothUuid::BatteryService) {
            QBluetoothUuid _gattBatteryServiceId(QBluetoothUuid::BatteryService);
            gattBatteryService = m_control->createServiceObject(_gattBatteryServiceId, this);
            if (!gattBatteryService) {
                qWarning() << QStringLiteral("HR GATT service creation failed");
                continue;
            }
            connect(gattBatteryService, &QLowEnergyService::stateChanged, this,
                    &heartratebelt::stateChanged, Qt::UniqueConnection);
            gattBatteryService->discoverDetails();
        }
    }
}

void heartratebelt::errorService(QLowEnergyService::ServiceError err) {
    if (!isCurrentService(sender()))
        return;
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("heartratebelt::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void heartratebelt::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("heartratebelt::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void heartratebelt::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    if (disconnectingForGood || m_control)
        return;
    QSettings settings;
    
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');

    // No "connected!" here: nothing is connected yet. bluetooth::connectHeartRateBelt() says it on the first
    // heart rate

    // if(device.name().startsWith(heartRateBeltName))
    {
        bluetoothDevice = device;
        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &heartratebelt::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &heartratebelt::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &heartratebelt::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &heartratebelt::controllerStateChanged);

        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, [this](QLowEnergyController::Error error) {
                    Q_UNUSED(error);
                    Q_UNUSED(this);
                    emit debug(QStringLiteral("Cannot connect to remote device."));
                    emit disconnected();
                });
        connect(m_control, &QLowEnergyController::connected, this, [this]() {
            if (disconnectingForGood || !m_control)
                return;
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

bool heartratebelt::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

void heartratebelt::controllerStateChanged(QLowEnergyController::ControllerState state) {
    if (sender() != m_control)
        return;
    if (state == QLowEnergyController::ClosingState || state == QLowEnergyController::UnconnectedState)
        resetGattConnection();
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    
    if (state == QLowEnergyController::ConnectingState) {
        reconnectTimer->stop();
        connectingTime = QDateTime::currentDateTime();
    } else {
        connectingTime = QDateTime();  // Reset timestamp for other states
    }
    
    if (state == QLowEnergyController::UnconnectedState && m_control && !disconnectingForGood) {
        qDebug() << QStringLiteral("trying to connect back again...");
        scheduleReconnect();
    }
}
