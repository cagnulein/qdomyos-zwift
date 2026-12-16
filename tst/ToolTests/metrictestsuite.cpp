#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QSettings>
#include <QThread>
#include <cmath>

#include "metric.h"
#include "qzsettings.h"

class MetricMaxWattTest : public testing::Test {
protected:
    void SetUp() override {
        originalOrganization = QCoreApplication::organizationName();
        originalApplication = QCoreApplication::applicationName();
        QCoreApplication::setOrganizationName(QStringLiteral("QDomyosZwiftMetricTests"));
        QCoreApplication::setApplicationName(QStringLiteral("MaxWatt"));

        QSettings settings;
        settings.clear();
        settings.sync();
    }

    void TearDown() override {
        QSettings settings;
        settings.clear();
        settings.sync();
        QCoreApplication::setOrganizationName(originalOrganization);
        QCoreApplication::setApplicationName(originalApplication);
    }

    QString originalOrganization;
    QString originalApplication;
};

TEST_F(MetricMaxWattTest, DefaultMaxWattCapsOutput) {
    metric watts;
    watts.setType(metric::METRIC_WATT, BIKE);

    watts.setValue(10000.0);

    EXPECT_DOUBLE_EQ(watts.value(), QZSettings::default_watt_max);
}

TEST_F(MetricMaxWattTest, ConfiguredMaxWattIsAppliedAfterGainAndOffset) {
    QSettings settings;
    settings.setValue(QZSettings::watt_gain, 2.0);
    settings.setValue(QZSettings::watt_offset, 100.0);
    settings.setValue(QZSettings::watt_max, 900.0);

    metric watts;
    watts.setType(metric::METRIC_WATT, BIKE);
    watts.setValue(500.0);

    EXPECT_DOUBLE_EQ(watts.value(), 900.0);
}

TEST_F(MetricMaxWattTest, ZeroMaxWattDisablesCap) {
    QSettings settings;
    settings.setValue(QZSettings::watt_max, 0.0);

    metric watts;
    watts.setType(metric::METRIC_WATT, BIKE);
    watts.setValue(20000.0);

    EXPECT_DOUBLE_EQ(watts.value(), 20000.0);
}

TEST(MetricMaxWattHelperTest, NonPositiveMaxWattLeavesValueUnchanged) {
    EXPECT_DOUBLE_EQ(metric::capWatt(2000.0, 0.0), 2000.0);
    EXPECT_DOUBLE_EQ(metric::capWatt(2000.0, -1.0), 2000.0);
}

TEST(MetricUpdateSequenceTest, CountsRepeatedHeartRateWrites) {
    metric heart;
    EXPECT_EQ(heart.updateSequence(), 0u);

    heart = 103.0;
    const quint64 healthKitWrite = heart.updateSequence();
    EXPECT_EQ(healthKitWrite, 1u);

    // A device reporting the same BPM must still count as a new source write.
    heart = 103.0;
    EXPECT_EQ(heart.updateSequence(), healthKitWrite + 1);
}

TEST(MetricNonFiniteTest, NanIsShownButKeptOutOfStats) {
    metric resistance;
    resistance.setValue(10.0);
    resistance.setValue(std::nan(""));
    EXPECT_TRUE(std::isnan(resistance.value()));
    resistance.setValue(20.0);

    EXPECT_DOUBLE_EQ(resistance.value(), 20.0);
    EXPECT_DOUBLE_EQ(resistance.average(), 15.0);
    EXPECT_DOUBLE_EQ(resistance.lapAverage(), 15.0);
    EXPECT_DOUBLE_EQ(resistance.min(), 10.0);
    EXPECT_DOUBLE_EQ(resistance.max(), 20.0);
}

TEST(MetricNonFiniteTest, RateAfterNanStaysFinite) {
    metric distance;
    distance.setValue(10.0);
    distance.setValue(20.0);
    distance.setValue(std::nan(""));
    // a real time step, otherwise the rate is 0 whatever the difference is
    QThread::msleep(5);
    distance.setValue(30.0);

    EXPECT_TRUE(std::isfinite(distance.rate1s()));
}

TEST(MetricNonFiniteTest, InfinitiesAreKeptOutOfStats) {
    metric speed;
    speed.setValue(5.0, false);
    speed.setValue(INFINITY, false);
    speed.setValue(-INFINITY, false);
    speed.setValue(7.0, false);

    EXPECT_DOUBLE_EQ(speed.average(), 6.0);
    EXPECT_DOUBLE_EQ(speed.min(), 5.0);
    EXPECT_DOUBLE_EQ(speed.max(), 7.0);
}

class MetricPowerSpeedTest : public MetricMaxWattTest {
protected:
    void SetUp() override {
        MetricMaxWattTest::SetUp();
        QSettings settings;
        settings.setValue(QZSettings::weight, 75.0);
        settings.setValue(QZSettings::bike_weight, 10.0);
        settings.setValue(QZSettings::rolling_resistance, 0.005);
        settings.setValue(QZSettings::speed_gain, 1.0);
        settings.setValue(QZSettings::speed_offset, 0.0);
    }
};

TEST_F(MetricPowerSpeedTest, CoastDecelerationUsesForceNotPower) {
    const double v = 30.0 / 3.6;
    const double force = 85.0 * 9.8 * 0.005 + 0.22691607640851885 * v * v;
    const double expected = (v - force / 85.0 * 0.1) * 3.6;
    EXPECT_NEAR(metric::calculateSpeedFromPower(0, 0, 30, 0.1, 0), expected, 1e-6);
}

TEST_F(MetricPowerSpeedTest, StartsFromRestWithFiniteEnergy) {
    QSettings settings;
    settings.setValue(QZSettings::rolling_resistance, 0.0);
    const double expected = std::sqrt(2.0 * 0.95 * 250.0 * 0.1 / 85.0) * 3.6;
    EXPECT_NEAR(metric::calculateSpeedFromPower(250, 0, 0, 0.1, 0), expected, 1e-6);
    EXPECT_DOUBLE_EQ(metric::calculateSpeedFromPower(0, 0, 0, 1, 0), 0.0);
}

TEST_F(MetricPowerSpeedTest, CoastIsMonotonicAndDoesNotGoNegative) {
    double speed = 30.0;
    for (int i = 0; i < 300; ++i) {
        const double next = metric::calculateSpeedFromPower(0, 0, speed, 1, 0);
        ASSERT_TRUE(std::isfinite(next));
        EXPECT_GE(next, 0.0);
        EXPECT_LE(next, speed + 1e-9);
        speed = next;
    }
    EXPECT_DOUBLE_EQ(speed, 0.0);
}

TEST_F(MetricPowerSpeedTest, EquilibriumAndDownhill) {
    const double equilibriumPower = metric::calculatePowerFromSpeed(30, 0);
    EXPECT_NEAR(metric::calculateSpeedFromPower(equilibriumPower, 0, 30, 5, 0), 30.0, 1e-8);
    EXPECT_GT(metric::calculateSpeedFromPower(0, -5, 0, 1, 0), 0.0);
    EXPECT_DOUBLE_EQ(metric::calculateSpeedFromPower(0, 5, 0, 1, 0), 0.0);
}

TEST_F(MetricPowerSpeedTest, ConsistentAcrossUpdateIntervals) {
    double speed = 30.0;
    for (int i = 0; i < 80; ++i)
        speed = metric::calculateSpeedFromPower(0, 0, speed, 0.1, 0);
    EXPECT_NEAR(metric::calculateSpeedFromPower(0, 0, 30, 8, 0), speed, 1e-8);
    EXPECT_GT(speed, 15.0);
}

TEST_F(MetricPowerSpeedTest, PreservesLimitsAndCalibration) {
    EXPECT_NEAR(metric::calculateSpeedFromPower(1000, 0, 19, 5, 20), 20.0, 1e-8);
    QSettings settings;
    settings.setValue(QZSettings::speed_gain, 2.0);
    settings.setValue(QZSettings::speed_offset, 3.0);
    EXPECT_NEAR(metric::calculateSpeedFromPower(0, 0, 63, 0, 0), 30.0, 1e-8);
}

TEST(CyclingCaloriesTest, AcsmWorkTermDoesNotScaleWithWeight) {
    EXPECT_NEAR(metric::cyclingCaloriesPerMinute(150, 93, true) * 60, 681.3, 1e-9);
    EXPECT_NEAR(metric::cyclingCaloriesPerMinute(150, 50, true) * 60, 591.0, 1e-9);
    EXPECT_NEAR(metric::cyclingCaloriesPerMinute(200, 93, true) - metric::cyclingCaloriesPerMinute(150, 93, true),
                metric::cyclingCaloriesPerMinute(200, 50, true) - metric::cyclingCaloriesPerMinute(150, 50, true), 1e-9);
}

TEST(CyclingCaloriesTest, LegacyAndStoppedBehavior) {
    EXPECT_DOUBLE_EQ(metric::cyclingCaloriesPerMinute(150, 93, false), ((0.048 * 150 + 1.19) * 93 * 3.5) / 200.0);
    EXPECT_DOUBLE_EQ(metric::cyclingCaloriesPerMinute(0, 93, true), 0.0);
    EXPECT_DOUBLE_EQ(metric::cyclingCaloriesPerMinute(150, 0, true), 0.0);
}

TEST_F(MetricMaxWattTest, CyclingCaloriesOptIn) {
    QSettings settings;
    EXPECT_DOUBLE_EQ(metric::cyclingCaloriesPerMinute(150, 93), metric::cyclingCaloriesPerMinute(150, 93, false));
    settings.setValue(QZSettings::bike_calories_model, true);
    EXPECT_DOUBLE_EQ(metric::cyclingCaloriesPerMinute(150, 93), metric::cyclingCaloriesPerMinute(150, 93, true));
}

TEST_F(MetricMaxWattTest, CyclingCaloriesLegacyMatchesOriginalAcrossWeightsAndPowers) {
    QSettings settings;
    settings.setValue(QZSettings::bike_calories_model, false);
    for (double weight : {50.0, 70.0, 93.0, 120.0}) {
        for (double power : {0.0, 50.0, 150.0, 400.0}) {
            EXPECT_DOUBLE_EQ(metric::cyclingCaloriesPerMinute(power, weight),
                             ((0.048 * power + 1.19) * weight * 3.5) / 200.0);
        }
    }
}

TEST_F(MetricMaxWattTest, CyclingCaloriesComposeWithExistingActiveOnlyCalculation) {
    QSettings settings;
    settings.setValue(QZSettings::weight, 93.0);
    settings.setValue(QZSettings::height, 180.0);
    settings.setValue(QZSettings::age, 40);
    settings.setValue(QZSettings::sex, QStringLiteral("male"));
    settings.setValue(QZSettings::bike_calories_model, true);
    const double gross = metric::cyclingCaloriesPerMinute(150, 93) * 60.0;
    EXPECT_NEAR(gross, 681.3, 1e-9);
    settings.setValue(QZSettings::calories_active_only, false);
    EXPECT_DOUBLE_EQ(metric::calculateActiveKCal(gross, 3600), gross);
    settings.setValue(QZSettings::calories_active_only, true);
    EXPECT_NEAR(metric::calculateActiveKCal(gross, 3600), gross - 77.5, 1e-9);
    EXPECT_DOUBLE_EQ(metric::calculateActiveKCal(0.0, 3600), 0.0);
}

TEST_F(MetricPowerSpeedTest, StaleTelemetryGapIsBounded) {
    EXPECT_DOUBLE_EQ(metric::calculateSpeedFromPower(200, 0, 25, 600, 0),
                     metric::calculateSpeedFromPower(200, 0, 25, 60, 0));
}

TEST_F(MetricPowerSpeedTest, DownhillGradeAndAbsoluteSpeedLimitsArePreserved) {
    EXPECT_DOUBLE_EQ(metric::calculateSpeedFromPower(0, -20, 30, 2, 0),
                     metric::calculateSpeedFromPower(0, -5, 30, 2, 0));
    EXPECT_DOUBLE_EQ(metric::calculateSpeedFromPower(10000, -5, 65, 60, 0), 70.0);
    EXPECT_DOUBLE_EQ(metric::calculateSpeedFromPower(10000, -5, 65, 60, 80), 70.0);
}
