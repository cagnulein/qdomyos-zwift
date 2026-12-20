#include <gtest/gtest.h>
#include <limits>
#include "Tools/testsettings.h"
#include "devices/nordictrackifitadbelliptical/nordictrackifitadbelliptical.h"

class NordictrackGrpcEllipticalTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("GrpcElliptical")};
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::nordictrack_ifit_adb_remote, false);
        settings.qsettings.setValue(QZSettings::speed_power_based, false);
        settings.qsettings.setValue(QZSettings::heart_rate_belt_name, "Disabled");
        settings.qsettings.setValue(QZSettings::heart_ignore_builtin, false);
        settings.qsettings.setValue(QZSettings::ant_heart, false);
    }
    void TearDown() override { settings.qsettings.clear(); }
    void sample(nordictrackifitadbelliptical &device, double speed, double incline, double watts,
                double cadence, double resistance, double hr) {
        device.applyGrpcMetrics(speed, incline, watts, cadence, resistance, hr);
    }
};

TEST_F(NordictrackGrpcEllipticalTest, MapsMetricsIncludingNegativeInclineAndStoppedZeros) {
    nordictrackifitadbelliptical device(false, false, 0, 1);
    sample(device, 8.5, -2, 180, 65, 12, 125);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 8.5);
    EXPECT_DOUBLE_EQ(device.currentInclination().value(), -2);
    EXPECT_DOUBLE_EQ(device.wattsMetric().value(), 180);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 65);
    EXPECT_DOUBLE_EQ(device.currentResistance().value(), 12);
    EXPECT_DOUBLE_EQ(device.currentHeart().value(), 125);
    sample(device, 0, 0, 0, 0, 0, 0);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 0);
    EXPECT_DOUBLE_EQ(device.wattsMetric().value(), 0);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 0);
    EXPECT_DOUBLE_EQ(device.currentResistance().value(), 0);
}

TEST_F(NordictrackGrpcEllipticalTest, RejectsInvalidTelemetryWithoutDestroyingLastValidReading) {
    nordictrackifitadbelliptical device(false, false, 0, 1);
    sample(device, 8, 3, 150, 60, 10, 120);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    sample(device, -1, nan, -1, nan, std::numeric_limits<double>::infinity(), nan);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 8);
    EXPECT_DOUBLE_EQ(device.currentInclination().value(), 3);
    EXPECT_DOUBLE_EQ(device.wattsMetric().value(), 150);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 60);
    EXPECT_DOUBLE_EQ(device.currentResistance().value(), 10);
    EXPECT_DOUBLE_EQ(device.currentHeart().value(), 120);
}

TEST_F(NordictrackGrpcEllipticalTest, RespectsHeartIgnoreAndExternalBeltSettings) {
    nordictrackifitadbelliptical device(false, false, 0, 1);
    sample(device, 0, 0, 0, 0, 0, 120);
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    sample(device, 0, 0, 0, 0, 0, 150);
    EXPECT_DOUBLE_EQ(device.currentHeart().value(), 120);
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, false);
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, "External belt");
    sample(device, 0, 0, 0, 0, 0, 160);
    EXPECT_DOUBLE_EQ(device.currentHeart().value(), 120);
}

TEST_F(NordictrackGrpcEllipticalTest, PowerBasedSpeedDoesNotUseConsoleSpeed) {
    nordictrackifitadbelliptical device(false, false, 0, 1);
    settings.qsettings.setValue(QZSettings::speed_power_based, true);
    sample(device, 999, 0, 0, 0, 0, 0);
    EXPECT_LT(device.currentSpeed().value(), 999);
}
