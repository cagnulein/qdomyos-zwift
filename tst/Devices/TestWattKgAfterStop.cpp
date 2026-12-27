#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/bike.h"
#include "devices/elliptical.h"
#include "devices/treadmill.h"
#include "qzsettings.h"

// The power may already be 0 when update_metrics() runs after a stop: watts() of the treadmill and the elliptical
// stores it, and a console may send speed 0 and power 0 in one packet. Watt/Kg has to go to 0 all the same.

namespace {
constexpr double WEIGHT = 75.0;

class WattKgTreadmill : public treadmill {
  public:
    void tick(double speed) {
        Speed = speed;
        update_metrics(true, watts(WEIGHT));
    }
};

class WattKgElliptical : public elliptical {
  public:
    void tick(double speed) {
        Speed = speed;
        update_metrics(true, watts());
    }
};

// speed and power come in the packets of the console
class WattKgBike : public bike {
  public:
    void tick(double speed, double power) {
        Speed = speed;
        m_watt = power;
        update_metrics(false, power);
    }
};

class WattKgAfterStopTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("WattKgAfterStop")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::weight, WEIGHT);
    }

    // The average and the maximum are of the time in motion: the stop does not change them
    template <class Device> void expectOnlyTheValueCleared(Device &device, double average, double max) {
        EXPECT_DOUBLE_EQ(device.wattKg().value(), 0);
        EXPECT_DOUBLE_EQ(device.wattKg().average(), average);
        EXPECT_DOUBLE_EQ(device.wattKg().max(), max);
    }
};
} // namespace

TEST_F(WattKgAfterStopTest, TreadmillStops) {
    WattKgTreadmill device;
    device.tick(10); // the first update only starts the clock
    device.tick(10);
    device.tick(8);
    const double average = device.wattKg().average();
    const double max = device.wattKg().max();
    ASSERT_GT(device.wattKg().value(), 0);

    device.tick(0);
    expectOnlyTheValueCleared(device, average, max);

    device.tick(10);
    EXPECT_DOUBLE_EQ(device.wattKg().value(), max);
}

TEST_F(WattKgAfterStopTest, TreadmillPausedWithTheBeltStopped) {
    WattKgTreadmill device;
    device.tick(10);
    device.tick(10);
    const double average = device.wattKg().average();
    const double max = device.wattKg().max();
    ASSERT_GT(device.wattKg().value(), 0);

    device.setPaused(true);
    device.tick(0);
    expectOnlyTheValueCleared(device, average, max);
}

TEST_F(WattKgAfterStopTest, TreadmillPausedWithInstantPowerKeepsTheValue) {
    settings.qsettings.setValue(QZSettings::instant_power_on_pause, true);
    WattKgTreadmill device;
    device.tick(10);
    device.tick(10);
    const double moving = device.wattKg().value();
    ASSERT_GT(moving, 0);

    device.setPaused(true);
    device.tick(10);
    EXPECT_DOUBLE_EQ(device.wattKg().value(), moving);
}

TEST_F(WattKgAfterStopTest, EllipticalStops) {
    WattKgElliptical device;
    device.tick(10);
    device.tick(10);
    const double average = device.wattKg().average();
    const double max = device.wattKg().max();
    ASSERT_GT(device.wattKg().value(), 0);

    device.tick(0);
    expectOnlyTheValueCleared(device, average, max);
}

TEST_F(WattKgAfterStopTest, EllipticalPausedWhileStopped) {
    WattKgElliptical device;
    device.tick(10);
    device.tick(10);
    const double average = device.wattKg().average();
    const double max = device.wattKg().max();
    ASSERT_GT(device.wattKg().value(), 0);

    device.setPaused(true);
    device.tick(0);
    expectOnlyTheValueCleared(device, average, max);
}

TEST_F(WattKgAfterStopTest, BikeSendsSpeedAndPowerZeroTogether) {
    WattKgBike device;
    device.tick(30, 150);
    device.tick(30, 150);
    ASSERT_DOUBLE_EQ(device.wattKg().value(), 2);

    device.tick(0, 0);
    expectOnlyTheValueCleared(device, 2, 2);
}

TEST_F(WattKgAfterStopTest, BikePausedWithPowerZero) {
    WattKgBike device;
    device.tick(30, 150);
    device.tick(30, 150);
    ASSERT_DOUBLE_EQ(device.wattKg().value(), 2);

    device.setPaused(true);
    device.tick(0, 0);
    expectOnlyTheValueCleared(device, 2, 2);
}
