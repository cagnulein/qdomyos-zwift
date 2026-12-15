#pragma once

#include <QAndroidJniObject>
#include <QtAndroid>
#include <QEventLoop>
#include <QSettings>
#include <QMap>
#include <QVariant>
#include <QTimer>
#include <QtEndian>
#include <cmath>
#include "devices/pelotonbike/pelotonbike.h"
#include "characteristics/characteristicnotifier2a63.h"

namespace PelotonCadenceCi {
static const char *javaClass = "org/cagnulen/qdomyoszwift/PelotonCadenceCi";

inline void report(const QString &message) {
    const auto text = QAndroidJniObject::fromString(message);
    QAndroidJniObject::callStaticMethod<void>(javaClass, "report",
        "(Ljava/lang/String;)V", text.object<jstring>());
}

inline bool requested() {
    const auto activity = QtAndroid::androidActivity();
    return QAndroidJniObject::callStaticMethod<jboolean>(javaClass, "requested",
        "(Landroid/app/Activity;)Z", activity.object<jobject>());
}

inline int fail(const QString &reason) {
    report(QStringLiteral("FAIL ") + reason);
    return 1;
}

inline bool sample(int rpm) {
    return QAndroidJniObject::callStaticMethod<jboolean>(javaClass, "sample", "(F)Z",
        static_cast<jfloat>(rpm));
}

inline uint16_t field(const QByteArray &packet, int offset) {
    return qFromLittleEndian<uint16_t>(reinterpret_cast<const uchar *>(packet.constData() + offset));
}

inline bool packetMatches(pelotonbike &device, CharacteristicNotifier2A63 &notifier) {
    QByteArray packet;
    notifier.notify(packet);
    return packet.size() == 14 && field(packet, 0) == 0x0030
        && field(packet, 2) == static_cast<uint16_t>(device.wattsMetricforUI())
        && field(packet, 10) == static_cast<uint16_t>(device.currentCrankRevolutions())
        && field(packet, 12) == device.lastCrankEventTime();
}

inline int run() {
    report(QStringLiteral("START sha=" QZ_PELOTON_REPLAY_SHA));
    QSettings settings;
    struct RestoreSettings {
        QSettings &settings;
        QMap<QString, QVariant> previous;
        ~RestoreSettings() {
            for (auto it = previous.cbegin(); it != previous.cend(); ++it) {
                if (it.value().isValid())
                    settings.setValue(it.key(), it.value());
                else
                    settings.remove(it.key());
            }
            settings.sync();
        }
    } restore{settings, {}};
    for (const QString &key : {QString(QZSettings::virtual_device_enabled),
                               QString(QZSettings::dircon_yes),
                               QString(QZSettings::garmin_bluetooth_compatibility),
                               QString(QZSettings::bike_power_sensor)})
        restore.previous.insert(key, settings.value(key));
    settings.setValue(QZSettings::virtual_device_enabled, false);
    settings.setValue(QZSettings::dircon_yes, false);
    settings.setValue(QZSettings::garmin_bluetooth_compatibility, true);
    settings.setValue(QZSettings::bike_power_sensor, true);
    report(QStringLiteral("DRIVER_CONSTRUCT_BEGIN"));
    pelotonbike device(true, true);
    report(QStringLiteral("DRIVER_CONSTRUCT_END"));
    device.setPaused(false);
    const auto activity = QtAndroid::androidActivity();
    if (!QAndroidJniObject::callStaticMethod<jboolean>(javaClass, "install",
            "(Landroid/app/Activity;)Z", activity.object<jobject>()) || !device.connected())
        return fail(QStringLiteral("Java stub/JNI connection"));
    report(QStringLiteral("JNI_READY"));
    CharacteristicNotifier2A63 notifier(&device);

    // Same anonymized RPM sequence as the desktop integration test.
    const int rpmSamples[] = {
        8, 5, 14, 14, 14, 0, 29, 64, 76, 75, 78, 80, 81, 80, 80, 80, 81,
        80, 80, 80, 80, 79, 62, 17, 17, 7, 12, 41, 58, 64, 63, 63, 62, 63,
        62, 63, 62, 63, 63, 64, 65, 65, 64, 48, 17, 18, 18, 18, 18, 0, 0, 0,
        18, 82, 103, 116, 119, 119, 118, 117, 117, 115, 118, 116, 118, 117,
        114, 109, 91, 81, 44, 30, 13, 13, 13, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    int index = 0;
    for (int rpm : rpmSamples) {
        const auto oldRevs = device.currentCrankRevolutions();
        const auto oldTime = device.lastCrankEventTime();
        if (!sample(rpm) || !QMetaObject::invokeMethod(&device, "update", Qt::DirectConnection))
            return fail(QStringLiteral("sample/slot index=%1").arg(index));
        const auto revs = device.currentCrankRevolutions();
        const auto event = device.lastCrankEventTime();
        const auto delta = static_cast<uint16_t>(event - oldTime);
        report(QStringLiteral("sample=%1 rpm=%2 actual=%3 revs=%4 event=%5")
            .arg(index).arg(rpm).arg(device.currentCadence().value()).arg(revs).arg(event));
        if (device.currentCadence().value() != rpm)
            return fail(QStringLiteral("JNI cadence index=%1").arg(index));
        if (rpm > 0) {
            if (revs <= oldRevs || delta == 0 ||
                std::abs(60.0 * 1024.0 * (revs - oldRevs) / delta - rpm) > 0.3)
                return fail(QStringLiteral("crank counters index=%1").arg(index));
        } else if (revs != oldRevs || event != oldTime) {
            return fail(QStringLiteral("idle counters index=%1").arg(index));
        }
        if (!packetMatches(device, notifier))
            return fail(QStringLiteral("0x2A63 index=%1").arg(index));
        ++index;
    }
    report(QStringLiteral("REPLAY_OK samples=%1").arg(index));

    const auto before = device.currentCrankRevolutions();
    if (!sample(80))
        return fail(QStringLiteral("timer sample"));
    QEventLoop loop;
    QTimer::singleShot(1000, &loop, &QEventLoop::quit);
    loop.exec();
    const auto timerRevs = device.currentCrankRevolutions() - before;
    report(QStringLiteral("TIMER_RESULT rpm=80 elapsed_ms=1000 rev_delta=%1").arg(timerRevs));
    if (device.currentCadence().value() != 80 || timerRevs < 1 || timerRevs > 2 ||
        !packetMatches(device, notifier))
        return fail(QStringLiteral("real Qt timer / crank revolutions must track elapsed time"));
    report(QStringLiteral("TIMER_OK"));
    report(QStringLiteral("PASS sha=" QZ_PELOTON_REPLAY_SHA));
    return 0;
}
}
