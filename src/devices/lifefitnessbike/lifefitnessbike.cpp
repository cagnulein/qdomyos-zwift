#include "lifefitnessbike.h"
#include "devices/lifefitnesstreadmill/lifefitnesstreadmill.h"
#include "qzsettings.h"
#include <QSettings>
#include <QDebug>
#include <QtEndian>
#include <cmath>
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif

namespace {
QBluetoothUuid shortUuid(quint16 uuid) { return QBluetoothUuid(uuid); }
const QBluetoothUuid loginService(QStringLiteral("fb694b90-f49e-4597-8306-171bba78f846"));
const QBluetoothUuid profileService(QStringLiteral("fb694b91-f49e-4597-8306-171bba78f846"));
const QBluetoothUuid commandId(QStringLiteral("5da558dc-9cb2-11e5-8994-feff819cdc9f"));
const QBluetoothUuid stateId(QStringLiteral("5da551de-9cb2-11e5-8994-feff819cdc9f"));
const QBluetoothUuid summaryId(QStringLiteral("5da569e2-9cb2-11e5-8994-feff819cdc9f"));
const QBluetoothUuid tokenId(QStringLiteral("5da54cf2-9cb2-11e5-8994-feff819cdc9f"));
}

lifefitnessbike::lifefitnessbike(bool noHeartService) : noHeartService(noHeartService) {
    autoResistanceEnable = false;
    operationTimer.setSingleShot(true);
    connect(&operationTimer, &QTimer::timeout, this, &lifefitnessbike::operationTimedOut);
    reconnectTimer.setSingleShot(true);
    connect(&reconnectTimer, &QTimer::timeout, this, [this] {
        if (!m_control || m_control->state() != QLowEnergyController::UnconnectedState) return;
        if (!loginAttempts.canStart()) loginAttempts.reset();
        m_control->connectToDevice();
    });
    connect(&refresh, &QTimer::timeout, this, &lifefitnessbike::update);
    refresh.start(200);
}

bool lifefitnessbike::matchesDeviceName(const QString &name, bool enabled) {
    return enabled && name.startsWith(QStringLiteral("LF"), Qt::CaseInsensitive) &&
           (name.size() == 15 || name.size() == 18);
}

QList<QPair<QBluetoothUuid, QByteArray>> lifefitnessbike::guestProfileWrites() {
    // Reuse the synthetic guest profile validated by the SE3 treadmill login.
    const auto p = lifefitnesstreadmill::guestLoginProfile();
    return {{shortUuid(0x2a8a), p.firstName}, {shortUuid(0x2a90), p.lastName},
            {shortUuid(0x2a80), p.age}, {shortUuid(0x2a8c), p.gender},
            {shortUuid(0x2aa2), p.language}, {tokenId, p.hmac},
            {shortUuid(0x2a98), p.weight}, {shortUuid(0x2a8e), p.height}};
}

lifefitnessbike::IndoorBikeData lifefitnessbike::parseIndoorBikeData(const QByteArray &packet) {
    IndoorBikeData d;
    if (packet.size() < 2) return d;
    int pos = 2;
    auto flags = qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(packet.constData()));
    // SE3HD hardware sends instantaneous cadence with bit 2 cleared.
    // Repair only the two observed layouts: 26 bytes without HR, 27 with HR.
    // Standards-compliant frames with these flags are two bytes shorter.
    if ((flags == 0x09fa && packet.size() == 26) ||
        (flags == 0x0bfa && packet.size() == 27))
        flags |= 0x0004;
    auto read = [&](int n, quint32 &value) {
        if (pos + n > packet.size()) return false;
        value = 0;
        for (int i = 0; i < n; ++i)
            value |= quint32(quint8(packet.at(pos++))) << (8 * i);
        return true;
    };
    quint32 v = 0;
    if (!(flags & 1)) {
        if (!read(2, v)) return {};
        if (v != 0xffff) { d.hasSpeed = true; d.speed = v / 100.0; }
    }
    if ((flags & 2) && !read(2, v)) return {};
    if (flags & 4) {
        if (!read(2, v)) return {};
        if (v != 0xffff) { d.hasCadence = true; d.cadence = v / 2.0; }
    }
    if ((flags & 8) && !read(2, v)) return {};
    if (flags & 16) {
        if (!read(3, v)) return {};
        if (v != 0xffffff) { d.hasDistance = true; d.distanceKm = v / 1000.0; }
    }
    if (flags & 32) {
        if (!read(2, v)) return {};
        if (v != 0x7fff) { d.hasResistance = true; d.resistance = qint16(v) / 10.0; }
    }
    if (flags & 64) {
        if (!read(2, v)) return {};
        if (v != 0x7fff) { d.hasPower = true; d.power = qint16(v); }
    }
    if ((flags & 128) && !read(2, v)) return {};
    if (flags & 256) {
        if (!read(2, v)) return {};
        if (v != 0xffff) { d.hasEnergy = true; d.energy = int(v); }
        if (!read(3, v)) return {};
    }
    if (flags & 512) {
        if (!read(1, v)) return {};
        if (v != 0xff) { d.hasHeart = true; d.heart = int(v); }
    }
    if ((flags & 1024) && !read(1, v)) return {};
    if ((flags & 2048) && !read(2, v)) return {};
    if ((flags & 4096) && !read(2, v)) return {};
    d.valid = true;
    return d;
}

void lifefitnessbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    bluetoothDevice = device;
    m_control = QLowEnergyController::createCentral(device, this);
    connect(m_control, &QLowEnergyController::connected, this, [this] {
        reconnectTimer.stop();
        m_control->discoverServices();
    });
    connect(m_control, &QLowEnergyController::discoveryFinished, this, &lifefitnessbike::discover);
    connect(m_control, &QLowEnergyController::stateChanged, this, [this](QLowEnergyController::ControllerState state) {
        qDebug() << "Life Fitness bike: controller state" << state << "login attempt" << loginAttempts.count;
        if (state == QLowEnergyController::UnconnectedState) {
            const int delay = loginAttempts.reconnectDelayMs();
            qWarning() << "Life Fitness bike: link disconnected, phase" << int(phase)
                       << "reconnect in ms" << delay;
            clearServices();
            reconnectTimer.start(delay);
        }
    });
    m_control->connectToDevice();
}

void lifefitnessbike::clearServices() {
    operationTimer.stop();
    phase = Phase::Idle;
    exchange.begin(QByteArray());
    subscriptions.clear();
    writes.clear();
    for (auto *service : services) {
        service->disconnect(this);
        service->deleteLater();
    }
    services.clear();
    ftms = login = profile = nullptr;
    lastData.invalidate();
    lastSpeedSample.invalidate();
    if (bikeHeartActive && Heart.updateSequence() == bikeHeartSequence)
        Heart = 0;
    bikeHeartActive = false;
    lastDeviceHeartRateMs = 0;
    reportedDistance = reportedEnergy = false;
    crankFraction = 0;
    Speed = 0; Cadence = 0; m_watt = 0;
}

void lifefitnessbike::discover() {
    clearServices();
    phase = Phase::Discovering;
    ftms = m_control->createServiceObject(shortUuid(0x1826), this);
    login = m_control->createServiceObject(loginService, this);
    profile = m_control->createServiceObject(profileService, this);
    for (auto *service : {ftms, login, profile})
        if (service) services.append(service);
    if (!ftms || !login || !profile) { fail("required services not found"); return; }

    for (auto *service : services) {
        connect(service, &QLowEnergyService::stateChanged, this, [this](QLowEnergyService::ServiceState) { checkServices(); });
        connect(service, &QLowEnergyService::characteristicChanged, this, &lifefitnessbike::onNotification);
        connect(service, &QLowEnergyService::characteristicRead, this,
                [this](const QLowEnergyCharacteristic &characteristic, const QByteArray &value) {
            if (sender() != login || phase != Phase::Start || characteristic.uuid() != stateId ||
                !exchange.readPending) return;
            qDebug() << "Life Fitness bike: recovery Current State read" << value.toHex(' ');
            exchange.finishRecoveryRead(value);
            if (exchange.complete())
                advanceExchange();
            else
                fail("login state read did not return 07");
        });
        connect(service, static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, [this, service](QLowEnergyService::ServiceError error) {
            qWarning() << "Life Fitness bike: service error" << service->serviceUuid() << error;
        });
        connect(service, &QLowEnergyService::descriptorWritten, this,
                [this](const QLowEnergyDescriptor &descriptor, const QByteArray &value) {
            if ((phase != Phase::StateSubscription && phase != Phase::DataSubscription) ||
                subscriptions.isEmpty() || sender() != subscriptions.head().service ||
                descriptor != subscriptions.head().descriptor || value != QByteArray::fromHex("0100")) return;
            qDebug() << "Life Fitness bike: subscription acknowledged" << subscriptions.head().service->serviceUuid();
            subscriptions.dequeue();
            subscribeNext();
        });
        connect(service, &QLowEnergyService::characteristicWritten, this,
                [this](const QLowEnergyCharacteristic &characteristic, const QByteArray &value) {
            if (writes.isEmpty() || sender() != writes.head().service ||
                characteristic != writes.head().characteristic || value != writes.head().value) return;
            writes.dequeue();
            if (phase == Phase::Profile) {
                // Match the existing treadmill guest protocol pacing without
                // blocking the Qt event loop or queuing parallel ATT writes.
                phase = Phase::ProfileDelay;
                operationTimer.start(120);
            } else if (phase == Phase::Start || phase == Phase::Finish) {
                exchange.acknowledge();
                qDebug() << "Life Fitness bike: login command acknowledged" << value.toHex(' ');
                advanceExchange();
                maybeArmEarlyRecovery();
            }
        });
    }
    // CoreBluetooth serializes ATT requests. Discover one service at a time
    // and give each its own deadline instead of sharing a single 10 s budget.
    checkServices();
}

void lifefitnessbike::checkServices() {
    if (phase != Phase::Discovering) return;
    for (auto *service : services) {
        if (service->state() == QLowEnergyService::InvalidService) { fail("invalid service"); return; }
        if (service->state() == QLowEnergyService::DiscoveryRequired) {
            qDebug() << "Life Fitness bike: discovering service" << service->serviceUuid();
            operationTimer.start(15000);
            service->discoverDetails();
            return;
        }
        if (service->state() != QLowEnergyService::ServiceDiscovered) return;
    }
    // Never use the guest protocol on a treadmill selected by mistake.
    if (!ftms->characteristic(shortUuid(0x2ad2)).isValid() ||
        ftms->characteristic(shortUuid(0x2acd)).isValid()) { fail("not an Indoor Bike Data device"); return; }

    const auto command = login->characteristic(commandId);
    if (!command.isValid() || !(command.properties() & QLowEnergyCharacteristic::Write)) {
        fail("login command missing"); return;
    }
    phase = Phase::StateSubscription;
    if (!queueSubscription(login, stateId, true)) { fail("login state CCCD missing"); return; }
    queueSubscription(login, QBluetoothUuid(QStringLiteral("5da552a6-9cb2-11e5-8994-feff819cdc9f")), false);
    queueSubscription(login, QBluetoothUuid(QStringLiteral("5da55aa8-9cb2-11e5-8994-feff819cdc9f")), false);
    queueSubscription(ftms, shortUuid(0x2ada), false);
    subscribeNext();
}

bool lifefitnessbike::queueSubscription(QLowEnergyService *service, const QBluetoothUuid &uuid, bool required) {
    const auto c = service->characteristic(uuid);
    const auto descriptor = c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration);
    if (!c.isValid() || !(c.properties() & QLowEnergyCharacteristic::Notify) || !descriptor.isValid())
        return !required;
    qDebug() << "Life Fitness bike: queued subscription" << service->serviceUuid() << uuid;
    subscriptions.enqueue({service, descriptor});
    return true;
}

void lifefitnessbike::subscribeNext() {
    if (!subscriptions.isEmpty()) {
        operationTimer.start(10000);
        const auto s = subscriptions.head();
        qDebug() << "Life Fitness bike: subscribing" << s.service->serviceUuid()
                 << "remaining" << subscriptions.size();
        s.service->writeDescriptor(s.descriptor, QByteArray::fromHex("0100"));
    } else if (phase == Phase::StateSubscription) {
        // A CCCD acknowledgement does not guarantee that the console's login
        // state machine is ready. Allow it to settle without blocking the event loop.
        phase = Phase::StartDelay;
        const int delay = loginAttempts.startDelayMs();
        qDebug() << "Life Fitness bike: login settle delay ms" << delay;
        operationTimer.start(delay);
    } else if (phase == Phase::DataSubscription) {
        ready();
    }
}

void lifefitnessbike::operationTimedOut() {
    if (phase == Phase::ProfileDelay) {
        phase = Phase::Profile;
        writeNext();
        return;
    }
    if (phase == Phase::StartDelay) {
        if (!loginAttempts.begin()) { fail("login retry budget exhausted"); return; }
        qDebug() << "Life Fitness bike: starting login attempt" << loginAttempts.count << "of 3";
        sendCommand(char(1), QByteArray::fromHex("07"), Phase::Start);
        return;
    }
    if (phase == Phase::Start && login && writes.isEmpty()) {
        const auto currentState = login->characteristic(stateId);
        if (exchange.beginRecoveryRead(currentState.isValid() &&
                                      (currentState.properties() & QLowEnergyCharacteristic::Read))) {
            qDebug() << "Life Fitness bike: command acknowledged, reading Current State after missing 07";
            operationTimer.start(3000);
            login->readCharacteristic(currentState);
            return;
        }
    }
    fail(phase == Phase::Start && exchange.earlyRecoveryArmed && !exchange.readPending
             ? "start login: 04 00 without subsequent 07"
             : "BLE operation timed out");
}

void lifefitnessbike::maybeArmEarlyRecovery() {
    if (phase == Phase::Start && exchange.armEarlyRecovery()) {
        qDebug() << "Life Fitness bike: 04 00 after start; waiting briefly for 07";
        // 04 00 also occurs during profile writes on real SE3HD hardware.
        // Only shorten the Start deadline, after the 01 ACK and before 07.
        operationTimer.start(750);
    }
}

void lifefitnessbike::sendCommand(char command, const QByteArray &expected, Phase nextPhase) {
    phase = nextPhase;
    exchange.begin(expected);
    writes.enqueue({login, login->characteristic(commandId), QByteArray(1, command)});
    writeNext();
}

void lifefitnessbike::writeNext() {
    if (writes.isEmpty()) {
        if (phase == Phase::Profile) sendCommand(char(2), QByteArray::fromHex("0401"), Phase::Finish);
        return;
    }
    const auto w = writes.head();
    if (!w.characteristic.isValid() || !(w.characteristic.properties() & QLowEnergyCharacteristic::Write)) {
        fail("required guest profile write unavailable"); return;
    }
    operationTimer.start(10000);
    qDebug() << "Life Fitness bike: writing characteristic" << w.service->serviceUuid()
             << w.characteristic.uuid();
    w.service->writeCharacteristic(w.characteristic, w.value, QLowEnergyService::WriteWithResponse);
}

void lifefitnessbike::advanceExchange() {
    if (!exchange.complete()) return;
    if (phase == Phase::Start) {
        phase = Phase::Profile;
        for (const auto &field : guestProfileWrites())
            writes.enqueue({profile, profile->characteristic(field.first), field.second});
        // Same nine-byte default summary as the validated guest login.
        writes.enqueue({login, login->characteristic(summaryId),
                        QByteArray::fromHex(QZSettings::default_life_fitness_preset_summary.toLatin1())});
        writeNext();
    } else if (phase == Phase::Finish) {
        qDebug() << "Life Fitness bike guest login accepted (04 01)";
        phase = Phase::DataSubscription;
        if (!queueSubscription(ftms, shortUuid(0x2ad2), true)) { fail("Indoor Bike Data CCCD missing"); return; }
        queueSubscription(ftms, shortUuid(0x2ad3), false);
        subscribeNext();
    }
}

void lifefitnessbike::onNotification(const QLowEnergyCharacteristic &c, const QByteArray &value) {
    if (c.uuid() == stateId) {
        qDebug() << "Life Fitness bike: Current State notification" << value.toHex(' ');
        if (phase != Phase::Start && phase != Phase::Finish) return;
        exchange.observe(value);
        advanceExchange();
        maybeArmEarlyRecovery();
    } else if (c.uuid() == shortUuid(0x2ad2) && phase == Phase::Ready) {
        receiveData(value);
    }
}

void lifefitnessbike::ready() {
    operationTimer.stop();
    phase = Phase::Ready;
    loginAttempts.reset();
    QSettings settings;
    if (!hasVirtualDevice() &&
        settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool())
        setVirtualDevice(new virtualbike(this, true, noHeartService, 0, 1.0), VIRTUAL_DEVICE_MODE::PRIMARY);
    emit connectedAndDiscovered();
}

void lifefitnessbike::fail(const char *reason) {
    operationTimer.stop();
    const char *phaseName = "unknown";
    switch (phase) {
    case Phase::Idle: phaseName = "idle"; break;
    case Phase::Discovering: phaseName = "discovering"; break;
    case Phase::StateSubscription: phaseName = "state subscription"; break;
    case Phase::StartDelay: phaseName = "start delay"; break;
    case Phase::Start: phaseName = "start login"; break;
    case Phase::Profile: phaseName = "guest profile"; break;
    case Phase::ProfileDelay: phaseName = "guest profile pacing"; break;
    case Phase::Finish: phaseName = "finish login"; break;
    case Phase::DataSubscription: phaseName = "data subscription"; break;
    case Phase::Ready: phaseName = "ready"; break;
    case Phase::Failed: phaseName = "failed"; break;
    }
    qWarning() << "Life Fitness bike:" << reason << "phase:" << phaseName;
    if (phase == Phase::Discovering) {
        for (auto *service : services)
            qWarning() << "Life Fitness bike: service state" << service->serviceUuid() << service->state();
    }
    if (!subscriptions.isEmpty())
        qWarning() << "Life Fitness bike: pending subscription service" << subscriptions.head().service->serviceUuid();
    if (!writes.isEmpty())
        qWarning() << "Life Fitness bike: pending write" << writes.head().characteristic.uuid();
    if (phase == Phase::Start || phase == Phase::Finish)
        qWarning() << "Life Fitness bike: login exchange ack" << exchange.acknowledged
                   << "expected state seen" << exchange.notified << "read attempted" << exchange.readAttempted;
    const bool loginFailed = phase == Phase::Start || phase == Phase::StartDelay ||
                             phase == Phase::Profile || phase == Phase::ProfileDelay ||
                             phase == Phase::Finish || phase == Phase::DataSubscription;
    subscriptions.clear();
    writes.clear();
    phase = Phase::Failed;
    if (loginFailed && m_control) {
        // Never send a second 01 on an ambiguous or still pending ATT exchange.
        // UnconnectedState schedules a fresh link, with a cooldown after three attempts.
        qWarning() << "Life Fitness bike: closing link after failed login attempt" << loginAttempts.count
                   << "reconnect delay ms" << loginAttempts.reconnectDelayMs();
        if (m_control->state() != QLowEnergyController::UnconnectedState)
            m_control->disconnectFromDevice();
    }
}

bool lifefitnessbike::connected() { return phase == Phase::Ready; }
uint16_t lifefitnessbike::watts() { return quint16(qBound(0.0, m_watt.value(), 65535.0)); }

void lifefitnessbike::receiveData(const QByteArray &value) {
    qDebug() << "Life Fitness 2AD2 <<" << value.toHex(' ');
    const auto d = parseIndoorBikeData(value);
    if (!d.valid) { qDebug() << "Life Fitness bike: truncated Indoor Bike Data"; return; }
    lastData.start();
    QSettings settings;
    if (d.hasSpeed) {
        const double seconds = lastSpeedSample.isValid() ? qMin(5.0, lastSpeedSample.elapsed() / 1000.0) : 0.0;
        lastSpeedSample.start();
        if (!reportedDistance && !d.hasDistance) Distance += d.speed * seconds / 3600.0;
        Speed = d.speed;
    }
    if (d.hasDistance) { reportedDistance = true; Distance = d.distanceKm; }
    if (d.hasCadence &&
        settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString().startsWith(QStringLiteral("Disabled")))
        Cadence = d.cadence;
    if (d.hasPower &&
        settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString().startsWith(QStringLiteral("Disabled")))
        m_watt = qMax(0, d.power);
    if (d.hasResistance) { Resistance = d.resistance; emit resistanceRead(Resistance.value()); }
    if (d.hasEnergy) { reportedEnergy = true; KCal = d.energy; }
    const bool beltSelected = !settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
                                   .toString().startsWith(QStringLiteral("Disabled"));
    const bool ignoreBuiltin = settings.value(QZSettings::heart_ignore_builtin,
                                              QZSettings::default_heart_ignore_builtin).toBool();
#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        Heart = (uint8_t)KeepAwakeHelper::heart();
        bikeHeartActive = false;
        lastDeviceHeartRateMs = 0;
        return;
    }
#endif
    const bool released = !d.hasHeart && value.size() == 26 &&
                          quint8(value.at(0)) == 0xfa && quint8(value.at(1)) == 0x09;
    if (bikeHeartActive && (beltSelected || ignoreBuiltin || released)) {
        if (Heart.updateSequence() == bikeHeartSequence)
            Heart = 0;
        bikeHeartActive = false;
        lastDeviceHeartRateMs = 0;
    }
    updateHeartFromDeviceOrExternal(d.hasHeart ? d.heart : 0);
    if (!beltSelected && !ignoreBuiltin && d.hasHeart && d.heart > 0) {
        bikeHeartActive = true;
        bikeHeartSequence = Heart.updateSequence();
    }

}

void lifefitnessbike::update() {
    if (!connected()) return;
    if (lastData.isValid() && lastData.elapsed() > 5000) {
        Speed = 0;
        QSettings settings;
        if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString().startsWith(QStringLiteral("Disabled")))
            Cadence = 0;
        if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString().startsWith(QStringLiteral("Disabled")))
            m_watt = 0;
        lastSpeedSample.invalidate();
    }
    // Generate crank events from cadence for the virtual bike.
    if (Cadence.value() > 0) {
        crankFraction += Cadence.value() / 60.0 * 0.2;
        while (crankFraction >= 1.0) {
            ++CrankRevs;
            LastCrankEventTime += quint16(1024.0 * 60.0 / Cadence.value());
            crankFraction -= 1.0;
        }
    } else crankFraction = 0;
    if (!reportedEnergy && watts() > 0)
        KCal += (watts() * 0.2) / 4184.0 / 0.24;
#ifdef Q_OS_ANDROID
    if (QSettings().value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        Heart = (uint8_t)KeepAwakeHelper::heart();
    else
#endif
        updateHeartFromDeviceOrExternal(0);
    update_metrics(false, watts());
}
