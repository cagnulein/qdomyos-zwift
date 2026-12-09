#include "eliterealaxiomusb.h"
#include "virtualdevices/virtualbike.h"
#include <QAndroidJniEnvironment>
#include <QDebug>
#include <QSettings>
#include <QtAndroid>
#include <QtEndian>

namespace {
constexpr int pollIntervalMs = 50;
constexpr int retryIntervalMs = 2000;
constexpr int telemetryTimeoutMs = 2000;
constexpr int levelIntervalMs = 1000;

QByteArray readSerial(const QAndroidJniObject &usb) {
    const auto result = usb.callObjectMethod("read", "()[B");
    if (!result.isValid())
        return {};

    QAndroidJniEnvironment jni;
    auto bytes = result.object<jbyteArray>();
    QByteArray data(jni->GetArrayLength(bytes), '\0');
    jni->GetByteArrayRegion(bytes, 0, data.size(), reinterpret_cast<jbyte *>(data.data()));
    return data;
}
}

eliterealaxiomusb::eliterealaxiomusb(bool noWriteResistance, bool noHeartService)
    : usb("org/cagnulen/qdomyoszwift/RealAxiomUsb", "(Landroid/content/Context;)V",
          QtAndroid::androidContext().object()),
      noWriteResistance(noWriteResistance), noHeartService(noHeartService) {
    Speed.setType(metric::METRIC_SPEED);
    m_watt.setType(metric::METRIC_WATT, deviceType());
    clock.start();
    connect(&refresh, &QTimer::timeout, this, &eliterealaxiomusb::update);
    refresh.start(pollIntervalMs);
}

eliterealaxiomusb::~eliterealaxiomusb() {
    if (verified && !noWriteResistance)
        sendLevel(RealAxiomProtocol::minimumLevel);
    resetPort();
}

bool eliterealaxiomusb::send(const QByteArray &data) {
    QAndroidJniEnvironment jni;
    auto bytes = jni->NewByteArray(data.size());
    jni->SetByteArrayRegion(bytes, 0, data.size(), reinterpret_cast<const jbyte *>(data.constData()));
    const bool success = usb.callMethod<jboolean>("write", "([B)Z", bytes);
    jni->DeleteLocalRef(bytes);
    return success;
}

bool eliterealaxiomusb::sendLevel(int level) {
    const auto command = RealAxiomProtocol::levelCommand(level);
    return send(QByteArray(command.data(), command.size()));
}

void eliterealaxiomusb::resetPort() {
    if (portOpen)
        usb.callMethod<void>("close", "()V");
    portOpen = identified = verified = false;
    receiveBuffer.clear();
    nextOpen = clock.elapsed() + retryIntervalMs;
    lastTelemetry = lastLevelWrite = 0;
    crankFraction = 0;
    requestResistance = -1;
    Speed = 0;
    Cadence = 0;
    Resistance = RealAxiomProtocol::minimumLevel;
}

void eliterealaxiomusb::processFrames(const QByteArray &data) {
    receiveBuffer += data;
    while (!receiveBuffer.isEmpty()) {
        const int start = receiveBuffer.indexOf(char(0xf0));
        if (start < 0) {
            receiveBuffer.clear();
            return;
        }
        receiveBuffer.remove(0, start);
        if (receiveBuffer.size() < RealAxiomProtocol::frameSize)
            return;
        if (receiveBuffer.at(9) != char(0xf7)) {
            receiveBuffer.remove(0, 1);
            continue;
        }
        const QByteArray frame = receiveBuffer.left(RealAxiomProtocol::frameSize);
        receiveBuffer.remove(0, RealAxiomProtocol::frameSize);
        if (frame == QByteArray::fromHex("f008550000f7000000f7") ||
            frame == QByteArray::fromHex("f003005b2a00000000f7")) {
            identified = true;
        } else if (identified && frame.at(1) == char(0x01)) {
            const qint64 now = clock.elapsed();
            const qint64 delta = now - lastTelemetry;
            const auto speedPeriod = qFromBigEndian<quint16>(frame.constData() + 3);
            const auto cadencePeriod = qFromBigEndian<quint16>(frame.constData() + 5);
            Speed = RealAxiomProtocol::speedKph(speedPeriod);
            Cadence = RealAxiomProtocol::cadenceRpm(cadencePeriod);
            if (lastTelemetry && delta < telemetryTimeoutMs) {
                Distance += Speed.value() * delta / 3600000.0;
                crankFraction += Cadence.value() * delta / 60000.0;
                if (crankFraction >= 1.0) {
                    const auto revolutions = static_cast<unsigned>(crankFraction);
                    CrankRevs += revolutions;
                    LastCrankEventTime = static_cast<quint16>(now * 1024 / 1000);
                    crankFraction -= revolutions;
                }
            }
            lastTelemetry = now;
            if (!verified) {
                verified = true;
                Resistance = RealAxiomProtocol::minimumLevel;
                QSettings settings;
                if (!hasVirtualDevice() &&
                    settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled)
                        .toBool()) {
                    auto *virtualBike = new virtualbike(this, true, noHeartService);
                    setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
                }
                qDebug() << "Elite RealAxiom USB identified";
                emit connectedAndDiscovered();
            }
        }
    }
}

void eliterealaxiomusb::update() {
    const qint64 now = clock.elapsed();
    if (!portOpen) {
        if (now < nextOpen || !usb.isValid())
            return;
        if (!usb.callMethod<jboolean>("open", "()Z")) {
            nextOpen = now + retryIntervalMs;
            return;
        }
        portOpen = true;
        probeStarted = now;
        for (const char *query : {"f008280000f7", "f003000000f7", "f009000000f7"}) {
            if (!send(QByteArray::fromHex(query))) {
                resetPort();
                return;
            }
        }
    }

    processFrames(readSerial(usb));
    if (now - (verified ? lastTelemetry : probeStarted) >= telemetryTimeoutMs) {
        resetPort();
        return;
    }
    if (!verified)
        return;

    if (!noWriteResistance && (requestResistance != -1 || now - lastLevelWrite >= levelIntervalMs)) {
        const int level = requestResistance == -1
                              ? qRound(Resistance.value())
                              : qBound(RealAxiomProtocol::minimumLevel, static_cast<int>(requestResistance),
                                       RealAxiomProtocol::maximumTestedLevel);
        if (!sendLevel(level)) {
            resetPort();
            return;
        }
        if (level != Resistance.value()) {
            Resistance = level;
            emit resistanceRead(level);
        }
        lastLevelWrite = now;
    }
    requestResistance = -1;
    if (requestStart != -1) {
        requestStart = -1;
        emit bikeStarted();
    }
    requestStop = -1;

    update_hr_from_external();
    update_metrics(false, watts());
}
