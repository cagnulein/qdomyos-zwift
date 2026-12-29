#include "shimanoDi2Controller.h"
#include <QMetaEnum>

static const QBluetoothUuid DFLY_SERVICE_UUID(QStringLiteral("000018ef-5348-494d-414e-4f5f424c4500"));
static const QBluetoothUuid DFLY_CHANNEL_UUID(QStringLiteral("00002ac2-5348-494d-414e-4f5f424c4500"));

shimanodi2controller::shimanodi2controller(bool swapChannels) : swapChannels(swapChannels) {}

bool shimanodi2controller::isDi2(const QBluetoothDeviceInfo &device) {
    const QString name = device.name().toUpper();
    // RD-R8150 advertises as "RDR8150 …", RD-R9250 as "RDR9250 …", the 11-speed unit as "EWWU111".
    if (name.startsWith(QStringLiteral("RDR")) || name.startsWith(QStringLiteral("EWWU")))
        return true;
    return device.serviceUuids().contains(DFLY_SERVICE_UUID);
}

void shimanodi2controller::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("shimanodi2controller found: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');

    bluetoothDevice = device;
    m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
    connect(m_control, &QLowEnergyController::discoveryFinished, this, &shimanodi2controller::serviceScanDone);
#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
    connect(m_control, &QLowEnergyController::errorOccurred, this, &shimanodi2controller::error);
#else
    connect(m_control,
            static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
            this, &shimanodi2controller::error);
#endif
    connect(m_control, &QLowEnergyController::stateChanged, this, &shimanodi2controller::controllerStateChanged);
    connect(m_control, &QLowEnergyController::connected, this, [this]() {
        emit debug(QStringLiteral("shimanodi2controller connected, discovering services..."));
        m_control->discoverServices();
    });
    connect(m_control, &QLowEnergyController::disconnected, this, [this]() {
        emit debug(QStringLiteral("shimanodi2controller disconnected"));
        emit disconnected();
    });

    m_control->connectToDevice();
}

void shimanodi2controller::serviceScanDone(void) {
    emit debug(QStringLiteral("shimanodi2controller::serviceScanDone"));

    // Only the D-FLY service: the E-TUBE config service (0x18FF) needs authentication
    // and touching it could put the derailleur into configuration mode.
    if (!m_control->services().contains(DFLY_SERVICE_UUID)) {
        emit debug(QStringLiteral("shimanodi2controller: D-FLY service 0x18EF not found. Is this a Di2 wireless "
                                  "derailleur / EW-WU111, and is E-TUBE closed?"));
        return;
    }

    if (dflyService) {
        dflyService->deleteLater();
        dflyService = nullptr;
    }
    dflyService = m_control->createServiceObject(DFLY_SERVICE_UUID, this);
    connect(dflyService, &QLowEnergyService::stateChanged, this, &shimanodi2controller::stateChanged);
    connect(dflyService, &QLowEnergyService::characteristicChanged, this, &shimanodi2controller::characteristicChanged);
    connect(dflyService, &QLowEnergyService::descriptorWritten, this, &shimanodi2controller::descriptorWritten);
#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
    connect(dflyService, &QLowEnergyService::errorOccurred, this, &shimanodi2controller::errorService);
#else
    connect(dflyService,
            static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error), this,
            &shimanodi2controller::errorService);
#endif
    dflyService->discoverDetails();
}

void shimanodi2controller::stateChanged(QLowEnergyService::ServiceState state) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("shimanodi2controller service state ") +
               QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    if (state != QLowEnergyService::ServiceDiscovered || !dflyService)
        return;

    dflyChar = dflyService->characteristic(DFLY_CHANNEL_UUID);
    if (!dflyChar.isValid()) {
        emit debug(QStringLiteral("shimanodi2controller: D-FLY channel characteristic 0x2AC2 not found"));
        return;
    }

    // A fresh link reports its channels from scratch.
    parser.reset();

#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
    QLowEnergyDescriptor cccd = dflyChar.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
#else
    QLowEnergyDescriptor cccd = dflyChar.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
#endif
    if (!cccd.isValid()) {
        emit debug(QStringLiteral("shimanodi2controller: no CCCD on 0x2AC2"));
        return;
    }

    QByteArray enable;
    if (dflyChar.properties() & QLowEnergyCharacteristic::Indicate) {
        enable = QByteArray::fromHex("0200");
    } else {
        enable = QByteArray::fromHex("0100");
    }
    dflyService->writeDescriptor(cccd, enable);
}

void shimanodi2controller::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    Q_UNUSED(descriptor);
    emit debug(QStringLiteral("shimanodi2controller subscribed to D-FLY channels ") + newValue.toHex(' '));
}

void shimanodi2controller::characteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                                 const QByteArray &newValue) {
    qDebug() << QStringLiteral("shimanodi2controller << ") << characteristic.uuid() << newValue.toHex(' ');
    if (characteristic.uuid() != DFLY_CHANNEL_UUID)
        return;
    const auto pressed = parser.process(reinterpret_cast<const uint8_t *>(newValue.constData()), newValue.size());
    for (int channel : pressed)
        channelPressed(channel);
}

void shimanodi2controller::channelPressed(int channel) {
    emit debug(QStringLiteral("shimanodi2controller D-FLY Ch") + QString::number(channel + 1) +
               QStringLiteral(" pressed"));

    bool up;
    if (channel == 0)
        up = true;
    else if (channel == 1)
        up = false;
    else
        return; // Ch3 / Ch4 not mapped (yet)

    if (swapChannels)
        up = !up;

    if (up)
        emit plus();
    else
        emit minus();
}

void shimanodi2controller::disconnectBluetooth() {
    if (m_control)
        m_control->disconnectFromDevice();
}

bool shimanodi2controller::connected() {
    if (!m_control)
        return false;
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

void shimanodi2controller::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("shimanodi2controller controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        parser.reset();
        connectBackLater();
    }
}

void shimanodi2controller::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("shimanodi2controller::errorService ") +
               QString::fromLocal8Bit(metaEnum.valueToKey(err)));
}

void shimanodi2controller::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("shimanodi2controller::error ") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               (m_control ? m_control->errorString() : QString()));
}
