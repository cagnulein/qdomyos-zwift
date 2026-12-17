#include "cscelliptical.h"
#include "qzsettings.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualtreadmill.h"

#include <QSettings>
#include <QtEndian>

namespace {
constexpr qint64 cadenceTimeoutMs = 3000;
constexpr qint64 powerTimeoutMs = 3000;
quint16 read16(const QByteArray &packet, int offset) {
    return qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(packet.constData() + offset));
}
}

cscelliptical::cscelliptical(bool noHeartService) : noHeartService(noHeartService) {
    clock.start();
    connect(&refresh, &QTimer::timeout, this, &cscelliptical::update);
    refresh.start(200);
}

bool cscelliptical::connected() {
    return ready && m_control && m_control->state() == QLowEnergyController::DiscoveredState;
}

uint16_t cscelliptical::watts() {
    return static_cast<uint16_t>(qMax(0.0, m_watt.value()));
}

void cscelliptical::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    if (m_control)
        return;
    bluetoothDevice = device;
    m_control = QLowEnergyController::createCentral(device, this);
    connect(m_control, &QLowEnergyController::connected, this, [this]() { m_control->discoverServices(); });
    connect(m_control, &QLowEnergyController::discoveryFinished, this, &cscelliptical::discoverMeasurements);
    connect(m_control, &QLowEnergyController::stateChanged, this, [this](QLowEnergyController::ControllerState state) {
        if (state == QLowEnergyController::UnconnectedState) {
            ready = false;
            for (auto *service : services) {
                service->disconnect(this);
                service->deleteLater();
            }
            services.clear();
            resetMeasurements();
            connectBackLater();
        }
    });
    m_control->connectToDevice();
}

void cscelliptical::discoverMeasurements() {
    // No proprietary Kettler service and no control point writes.
    const auto available = m_control->services();
    for (quint16 serviceId : {quint16(0x1816), quint16(0x1818)}) {
        const QBluetoothUuid uuid(serviceId);
        if (!available.contains(uuid))
            continue;
        auto *service = m_control->createServiceObject(uuid, this);
        if (!service)
            continue;
        services.append(service);
        const QBluetoothUuid measurement(quint16(serviceId == 0x1816 ? 0x2A5B : 0x2A63));
        connect(service, &QLowEnergyService::stateChanged, this, [this, service, measurement](QLowEnergyService::ServiceState state) {
            if (state == QLowEnergyService::ServiceDiscovered)
                subscribe(service, measurement);
        });
        if (service->state() == QLowEnergyService::ServiceDiscovered)
            subscribe(service, measurement);
        else
            service->discoverDetails();
    }
}

void cscelliptical::subscribe(QLowEnergyService *service, const QBluetoothUuid &measurement) {
    const auto characteristic = service->characteristic(measurement);
    if (!characteristic.isValid() || !(characteristic.properties() & QLowEnergyCharacteristic::Notify)) {
        emit debug(QStringLiteral("Missing measurement notification: ") + measurement.toString());
        return;
    }
    const auto cccd = characteristic.descriptor(QBluetoothUuid(quint16(0x2902)));
    if (!cccd.isValid())
        return;

    connect(service, &QLowEnergyService::characteristicChanged, this,
            [this, measurement](const QLowEnergyCharacteristic &c, const QByteArray &packet) {
        if (c.uuid() == measurement)
            processCharacteristic(measurement, packet, clock.elapsed());
    });
    connect(service, &QLowEnergyService::descriptorWritten, this,
            [this, cccd](const QLowEnergyDescriptor &descriptor, const QByteArray &value) {
        if (descriptor != cccd || value != QByteArray::fromHex("0100") || ready)
            return;
        ready = true;
        lastUpdate = clock.elapsed();
        QSettings settings;
        if (!hasVirtualDevice() &&
            settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool()) {
            if (settings.value(QZSettings::virtual_device_force_bike, QZSettings::default_virtual_device_force_bike).toBool())
                setVirtualDevice(new virtualbike(this, true, noHeartService), VIRTUAL_DEVICE_MODE::ALTERNATIVE);
            else
                setVirtualDevice(new virtualtreadmill(this, noHeartService), VIRTUAL_DEVICE_MODE::PRIMARY);
        }
        emit connectedAndDiscovered();
    });
    emit debug(QStringLiteral("Subscribing to ") + measurement.toString());
    service->writeDescriptor(cccd, QByteArray::fromHex("0100"));
}

void cscelliptical::processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &packet, qint64 now) {
    if (uuid == QBluetoothUuid(quint16(0x2A63))) {
        if (packet.size() < 4)
            return;
        // Cycling Power Measurement: mandatory signed instantaneous power at offset 2.
        m_watt = qMax(0, int(qint16(read16(packet, 2))));
        lastPower = now;
        emit powerChanged(watts());
        emit debug(QStringLiteral("Current Watt: ") + QString::number(watts()));
        return;
    }
    if (uuid != QBluetoothUuid(quint16(0x2A5B)) || packet.isEmpty())
        return;

    const quint8 flags = quint8(packet.at(0));
    // Optional wheel data comes before crank data. Do not equate flywheel RPM with stride cadence.
    const int offset = 1 + ((flags & 0x01) ? 6 : 0);
    if (!(flags & 0x02) || packet.size() < offset + 4)
        return;

    const quint16 revs = read16(packet, offset);
    const quint16 eventTime = read16(packet, offset + 2);
    if (crankBaseline) {
        const quint16 deltaRevs = quint16(revs - previousCrankRevs);
        const quint16 deltaTime = quint16(eventTime - previousCrankTime);
        if (deltaRevs && deltaTime) {
            const double rpm = 60.0 * 1024.0 * deltaRevs / deltaTime;
            if (rpm <= 255.0) {
                Cadence = rpm;
                lastCrankMotion = now;
                CrankRevs += deltaRevs;
                LastCrankEventTime = eventTime;
                emit cadenceChanged(static_cast<uint8_t>(rpm));
                emit debug(QStringLiteral("Current Cadence: ") + QString::number(rpm));
            }
        }
    }
    previousCrankRevs = revs;
    previousCrankTime = eventTime;
    crankBaseline = true;
}

void cscelliptical::expireMeasurements(qint64 now) {
    if (lastCrankMotion >= 0 && now - lastCrankMotion >= cadenceTimeoutMs) {
        Cadence = 0;
        lastCrankMotion = -1;
        emit cadenceChanged(0);
    }
    if (lastPower >= 0 && now - lastPower >= powerTimeoutMs) {
        m_watt = 0;
        lastPower = -1;
        emit powerChanged(0);
    }
}

void cscelliptical::resetMeasurements() {
    crankBaseline = false;
    lastCrankMotion = lastPower = lastUpdate = -1;
    Cadence = 0;
    m_watt = 0;
    Speed = 0;
}

void cscelliptical::update() {
    if (!connected())
        return;

    const qint64 now = clock.elapsed();
    expireMeasurements(now);
    QSettings settings;
    // The flywheel circumference is unknown; use the existing cadence-speed ratio, or estimate from power.
    Speed = Cadence.value() > 0
        ? Cadence.value() * settings.value(QZSettings::cadence_sensor_speed_ratio, QZSettings::default_cadence_sensor_speed_ratio).toDouble()
        : speedFromWatts();
    if (lastUpdate >= 0 && !paused)
        Distance += Speed.value() * qMin(qint64(1000), now - lastUpdate) / 3600000.0;
    lastUpdate = now;
    update_metrics(false, watts());
    emit speedChanged(Speed.value());

    // Consume UI/virtual-device requests locally, but never send commands to the elliptical.
    requestResistance = -1;
    requestInclination = -100;
    requestPower = -1;
    requestSpeed = -1;
    if (requestStart != -1) {
        requestStart = -1;
        emit bikeStarted();
    }
    requestStop = -1;
}
