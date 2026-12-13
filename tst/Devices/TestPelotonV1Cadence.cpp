#include <gtest/gtest.h>
#include <QEventLoop>
#include <QTimer>
#include <QtEndian>

#include "Tools/testsettings.h"
#include "characteristics/characteristicnotifier2a63.h"
#include "devices/pelotonbike/pelotonbike.h"

namespace {
// Simulate the output of the Java sensor backend on desktop, without changing
// pelotonbike::update(), its real timer, bike's getters or the BLE notifier.
class ReplayPelotonBike : public pelotonbike {
  public:
    ReplayPelotonBike() : pelotonbike(true, true) {}
    void sensorSample(double rpm) {
        Cadence = rpm;
        m_watt = rpm > 0 ? 42 : 0;
        Resistance = 25;
        Speed = rpm > 0 ? 15 : 0;
    }
};

uint16_t field(const QByteArray &packet, int offset) {
    return qFromLittleEndian<uint16_t>(reinterpret_cast<const uchar *>(packet.constData() + offset));
}

class PelotonV1CadenceTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("PelotonV1Cadence")};
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        // Exercise the real notifier directly, without opening a BLE peripheral
        // or a Direct Connect server on the runner.
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::garmin_bluetooth_compatibility, true);
        settings.qsettings.setValue(QZSettings::bike_power_sensor, true);
    }
};
}

TEST_F(PelotonV1CadenceTest, ReplayRecordedCadenceThroughDriverAndPowerMeasurement) {
    // Anonymized RPM sequence from the December 13 console log, including stops.
    // The test injects one sample per tick; it does not reconstruct JNI timing.
    const int rpmSamples[] = {
        8, 5, 14, 14, 14, 0, 29, 64, 76, 75, 78, 80, 81, 80, 80, 80, 81,
        80, 80, 80, 80, 79, 62, 17, 17, 7, 12, 41, 58, 64, 63, 63, 62, 63,
        62, 63, 62, 63, 63, 64, 65, 65, 64, 48, 17, 18, 18, 18, 18, 0, 0, 0,
        18, 82, 103, 116, 119, 119, 118, 117, 117, 115, 118, 116, 118, 117,
        114, 109, 91, 81, 44, 30, 13, 13, 13, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    ReplayPelotonBike device;
    device.setPaused(false);
    CharacteristicNotifier2A63 notifier(&device);
    for (int rpm : rpmSamples) {
        SCOPED_TRACE(rpm);
        const auto oldRevs = device.currentCrankRevolutions();
        const auto oldTime = device.lastCrankEventTime();
        device.sensorSample(rpm);
        ASSERT_TRUE(QMetaObject::invokeMethod(&device, "update", Qt::DirectConnection));
        EXPECT_DOUBLE_EQ(rpm, device.currentCadence().value());
        const auto revs = device.currentCrankRevolutions();
        const auto time = device.lastCrankEventTime();
        if (rpm > 0) {
            EXPECT_GT(revs, oldRevs);
            EXPECT_NE(time, oldTime);
            const uint16_t deltaTime = static_cast<uint16_t>(time - oldTime);
            ASSERT_NE(0u, deltaTime);
            EXPECT_NEAR(rpm, 60.0 * 1024.0 * (revs - oldRevs) / deltaTime, 0.3);
        } else {
            EXPECT_EQ(oldRevs, revs);
            EXPECT_EQ(oldTime, time);
        }
        QByteArray packet;
        notifier.notify(packet);
        ASSERT_EQ(14, packet.size());
        EXPECT_EQ(0x0030u, field(packet, 0));
        EXPECT_EQ(static_cast<uint16_t>(device.wattsMetricforUI()), field(packet, 2));
        EXPECT_EQ(static_cast<uint16_t>(revs), field(packet, 10));
        EXPECT_EQ(time, field(packet, 12));
    }
}

TEST_F(PelotonV1CadenceTest, RealQtTimerUpdatesCounters) {
    ReplayPelotonBike device;
    device.setPaused(false);
    device.sensorSample(80);
    QEventLoop loop;
    QTimer::singleShot(1000, &loop, &QEventLoop::quit);
    loop.exec();
    EXPECT_GT(device.currentCrankRevolutions(), 0);
    CharacteristicNotifier2A63 notifier(&device);
    QByteArray packet;
    notifier.notify(packet);
    ASSERT_EQ(14, packet.size());
    EXPECT_GT(field(packet, 10), 0u);
    EXPECT_EQ(device.lastCrankEventTime(), field(packet, 12));
}
