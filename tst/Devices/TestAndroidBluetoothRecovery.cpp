#include <gtest/gtest.h>
#include "devices/androidbluetoothrecovery.h"
#include "devices/bike.h"
#include "Tools/testsettings.h"

TEST(AndroidBluetoothRecovery, RecoversOnceAfterAdapterIsOn) {
    AndroidBluetoothRecovery recovery;
    EXPECT_FALSE(recovery.observe(12, 0)); // normal startup
    EXPECT_FALSE(recovery.observe(13, 1)); // turning off
    EXPECT_FALSE(recovery.observe(10, 1)); // off
    EXPECT_FALSE(recovery.observe(11, 1)); // turning on
    EXPECT_TRUE(recovery.observe(12, 1));
    EXPECT_FALSE(recovery.observe(12, 1));
    EXPECT_TRUE(recovery.observe(12, 2)); // broadcast caught an entire outage between polls
    EXPECT_FALSE(recovery.observe(12, 2));
}

TEST(AndroidBluetoothRecovery, DoesNotRecoverWhenInitiallyOff) {
    AndroidBluetoothRecovery recovery;
    EXPECT_FALSE(recovery.observe(10, 0));
    EXPECT_FALSE(recovery.observe(11, 0));
    EXPECT_FALSE(recovery.observe(12, 0));
}

namespace {
class RecoveryTestBike : public bike {
  public:
    void seedWorkout() {
        elapsed.setValue(100, false);
        moving.setValue(95, false);
        Distance.setValue(2.5, false);
        KCal.setValue(40, false);
        m_watt.setValue(180, false);
        m_watt.setValue(200, false);
        m_rawWatt.setValue(190, false);
        requestPower = 250;
        setAutoResistance(false);
        setPaused(true);
    }
    int pendingPower() const { return requestPower; }
    double recentPower() { return m_watt.average5s(); }
};
}

TEST(AndroidBluetoothRecovery, PreservesWorkoutButNotStaleReadingsOrCommands) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("AndroidBluetoothRecovery")};
    settings.activate();
    settings.qsettings.clear();
    RecoveryTestBike original;
    original.seedWorkout();
    auto restore = original.captureBluetoothWorkoutState();
    RecoveryTestBike replacement;
    restore(replacement);
    EXPECT_EQ(replacement.elapsedTime(), original.elapsedTime());
    EXPECT_EQ(replacement.movingTime(), original.movingTime());
    EXPECT_DOUBLE_EQ(replacement.currentDistance().value(), original.currentDistance().value());
    EXPECT_DOUBLE_EQ(replacement.calories().value(), original.calories().value());
    EXPECT_DOUBLE_EQ(replacement.wattsMetric().average(), original.wattsMetric().average());
    EXPECT_DOUBLE_EQ(replacement.wattsMetric().value(), 0);
    EXPECT_DOUBLE_EQ(replacement.recentPower(), 0);
    EXPECT_EQ(replacement.pendingPower(), -1);
    EXPECT_TRUE(replacement.isPaused());
    EXPECT_FALSE(replacement.autoResistance());
}
