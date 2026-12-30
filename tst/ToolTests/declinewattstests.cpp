#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/elliptical.h"
#include "devices/treadmill.h"

// Slow on a decline the estimated power is negative. Stored as unsigned it was more than 65000 W, and QZ also uses it
// to choose the speed of the belt
namespace {
class DeclineTreadmill : public treadmill {
  public:
    void set(double speed, double inclination) {
        Speed = speed;
        Inclination = inclination;
    }
    void ask(double speed, double inclination) {
        requestSpeed = speed;
        requestInclination = inclination;
    }
    double speedAsked() const { return requestSpeed; }
};

class DeclineElliptical : public elliptical {
  public:
    void set(double speed, double inclination) {
        Speed = speed;
        Inclination = inclination;
    }
};

class DeclineWattsTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("DeclineWatts")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
    }
    void TearDown() override {
        settings.qsettings.clear();
        settings.deactivate();
    }
};
} // namespace

TEST_F(DeclineWattsTest, SlowOnADeclineIsZero) {
    EXPECT_EQ(0, treadmill::wattsCalc(75, 1, -5));
    EXPECT_EQ(0, treadmill::wattsCalc(75, 1, -3));
    EXPECT_EQ(0, treadmill::wattsCalc(75, 5, -15));
}

TEST_F(DeclineWattsTest, PositivePowerIsTheSameAsBefore) {
    EXPECT_EQ(12, treadmill::wattsCalc(75, 1, -1));
    EXPECT_EQ(19, treadmill::wattsCalc(75, 1, 0));
    EXPECT_EQ(622, treadmill::wattsCalc(75, 1, 82));
    EXPECT_EQ(160, treadmill::wattsCalc(75, 10, -5));
}

TEST_F(DeclineWattsTest, TreadmillShowsZero) {
    DeclineTreadmill device;
    device.set(1, -5);
    EXPECT_EQ(0, device.watts(75));
    EXPECT_DOUBLE_EQ(0.0, device.wattsMetric().value());
}

TEST_F(DeclineWattsTest, EllipticalShowsZero) {
    DeclineElliptical device;
    device.set(1, -5);
    EXPECT_EQ(0, device.watts());
}

TEST_F(DeclineWattsTest, PowerSensorWithInclinationIsNotNegative) {
    settings.qsettings.setValue(QZSettings::stryd_add_inclination_gain, true);
    DeclineTreadmill device;
    device.set(1, -5);
    device.powerSensor(10);
    EXPECT_DOUBLE_EQ(0.0, device.wattsMetric().value());
    device.powerSensor(200);
    EXPECT_DOUBLE_EQ(163.25, device.wattsMetric().value());
}

// "Simulate inclination with speed": the speed asked is multiplied by the power on the slope over the power on the flat
TEST_F(DeclineWattsTest, SimulatedInclinationIsNotSlowerThanHalfOfTheSpeed) {
    settings.qsettings.setValue(QZSettings::treadmill_simulate_inclination_with_speed, true);
    DeclineTreadmill device;
    // no power, almost no power and 47 % of the flat
    for (double inclination : {-15.0, -13.0, -7.0}) {
        device.ask(5, inclination);
        device.update_metrics(false, 0);
        EXPECT_DOUBLE_EQ(2.5, device.speedAsked()) << inclination;
    }

    // only the inclination changes: from the last speed asked, not from the reduced one
    device.changeSpeed(5);
    for (double inclination : {-13.0, -15.0}) {
        device.ask(-1, inclination);
        device.update_metrics(false, 0);
        EXPECT_DOUBLE_EQ(2.5, device.speedAsked()) << inclination;
    }
    device.ask(-1, 0);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(5.0, device.speedAsked());

    // no speed was asked yet
    DeclineTreadmill idle;
    idle.ask(-1, -15);
    idle.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(-1.0, idle.speedAsked());

    // the belt can still be stopped
    device.ask(0, -5);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(0.0, device.speedAsked());
}

TEST_F(DeclineWattsTest, SimulatedInclinationWithPowerIsTheSameAsBefore) {
    settings.qsettings.setValue(QZSettings::treadmill_simulate_inclination_with_speed, true);
    DeclineTreadmill device;
    device.ask(10, -5);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(160 * 10.0 / 196, device.speedAsked());
    // 62 % of the flat, still over the half
    device.ask(5, -5);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(61 * 5.0 / 98, device.speedAsked());
    device.changeSpeed(10);
    device.ask(-1, 5);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(233 * 10.0 / 196, device.speedAsked());
}

// "Follow wattage": the target is the power before the inclination changed
TEST_F(DeclineWattsTest, FollowedPowerNeedsAPower) {
    settings.qsettings.setValue(QZSettings::treadmill_follow_wattage, true);
    DeclineTreadmill device;
    device.set(3, -10);
    device.watts(75);
    device.update_metrics(false, 0);
    device.ask(-1, -100);
    device.set(3, 0);
    device.watts(75);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(-1.0, device.speedAsked());
}

TEST_F(DeclineWattsTest, FollowedPowerIsKeptOnTheSlope) {
    settings.qsettings.setValue(QZSettings::treadmill_follow_wattage, true);
    DeclineTreadmill uphill;
    uphill.set(3, 2);
    uphill.watts(75);
    uphill.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(2.3, uphill.speedAsked());

    // at 3 km/h there is no power on this decline, the belt has to go faster
    DeclineTreadmill downhill;
    downhill.set(3, -10);
    downhill.watts(75);
    downhill.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(6.7, downhill.speedAsked());
}

TEST_F(DeclineWattsTest, FollowedPowerWithAPowerSensor) {
    settings.qsettings.setValue(QZSettings::treadmill_follow_wattage, true);
    settings.qsettings.setValue(QZSettings::stryd_add_inclination_gain, true);
    DeclineTreadmill device;
    device.set(3, 0);
    device.powerSensor(60);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(-1.0, device.speedAsked());

    // the decline takes more than the 60 W of the sensor
    device.set(3, -10);
    device.powerSensor(60);
    device.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(6.7, device.speedAsked());

    // a 0 of the sensor is no data
    DeclineTreadmill stopped;
    stopped.set(3, 0);
    stopped.powerSensor(60);
    stopped.update_metrics(false, 0);
    stopped.set(3, -10);
    stopped.powerSensor(0);
    stopped.update_metrics(false, 0);
    EXPECT_DOUBLE_EQ(-1.0, stopped.speedAsked());
}
