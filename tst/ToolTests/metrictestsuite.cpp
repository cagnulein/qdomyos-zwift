#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QSettings>
#include <QThread>
#include <cmath>

#include "metric.h"
#include "qzsettings.h"
#include "devices/cscbike/cscbike.h"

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

TEST(CscBikeWheelSpeedTest, ConvertsWheelRevolutionsToKilometresPerHour) {
    EXPECT_NEAR(cscbike::speedFromWheelRevolutions(100, 101, 1000, 2024, 2070.0), 7.452, 0.000001);
}

TEST(CscBikeWheelSpeedTest, HandlesWheelAndEventTimeCounterWraparound) {
    const double wrapped = cscbike::speedFromWheelRevolutions(0xffffffffu, 1u, 65530u, 10u, 2070.0);
    const double nonWrapped = cscbike::speedFromWheelRevolutions(0u, 2u, 0u, 16u, 2070.0);

    EXPECT_DOUBLE_EQ(wrapped, nonWrapped);
}

TEST(CscBikeWheelSpeedTest, ZeroEventTimeOrCircumferenceProducesZeroSpeed) {
    EXPECT_DOUBLE_EQ(cscbike::speedFromWheelRevolutions(10, 11, 100, 100, 2070.0), 0.0);
    EXPECT_DOUBLE_EQ(cscbike::speedFromWheelRevolutions(10, 11, 100, 200, 0.0), 0.0);
}

class CscBikeSpeedPowerTest : public testing::Test {
protected:
    void SetUp() override {
        originalOrganization = QCoreApplication::organizationName();
        originalApplication = QCoreApplication::applicationName();
        QCoreApplication::setOrganizationName(QStringLiteral("QDomyosZwiftMetricTests"));
        QCoreApplication::setApplicationName(QStringLiteral("CscBikeSpeedPower"));

        QSettings settings;
        settings.clear();
        settings.setValue(QZSettings::weight, 75.0);
        settings.setValue(QZSettings::bike_weight, 10.0);
        settings.setValue(QZSettings::rolling_resistance, 0.005);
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

TEST_F(CscBikeSpeedPowerTest, EstimatedPowerIsZeroWhenStoppedAndIncreasesWithSpeed) {
    const double stoppedPower = metric::calculatePowerFromSpeed(0.0, 0.0);
    const double tenKphPower = metric::calculatePowerFromSpeed(10.0, 0.0);
    const double twentyKphPower = metric::calculatePowerFromSpeed(20.0, 0.0);

    EXPECT_DOUBLE_EQ(stoppedPower, 0.0);
    EXPECT_GT(tenKphPower, stoppedPower);
    EXPECT_GT(twentyKphPower, tenKphPower);
}

TEST_F(CscBikeSpeedPowerTest, SpeedSensorPowerIgnoresReceivedInclination) {
    const double speed = 30.0;
    const double flatRoadPower = cscbike::speedSensorPowerFromSpeed(speed);

    EXPECT_DOUBLE_EQ(flatRoadPower, metric::calculatePowerFromSpeed(speed, 0.0));
    EXPECT_NE(metric::calculatePowerFromSpeed(speed, 10.0), flatRoadPower);
}

TEST(CscBikeWheelSpeedTest, DuplicateSamplesHoldSpeedUntilMotionExpires) {
    cscbike::WheelSpeedTracker tracker;
    EXPECT_DOUBLE_EQ(tracker.observe(100, 1000, 2070.0, 0), 0.0);
    EXPECT_NEAR(tracker.observe(101, 2024, 2070.0, 1000), 7.452, 0.000001);
    EXPECT_NEAR(tracker.observe(101, 2024, 2070.0, 1500), 7.452, 0.000001);
    EXPECT_DOUBLE_EQ(tracker.speedAt(4001), 0.0);
    EXPECT_DOUBLE_EQ(tracker.observe(101, 2024, 2070.0, 5000), 0.0);
}

TEST(CscBikeWheelSpeedTest, CounterResetCannotGeneratePowerSpike) {
    cscbike::WheelSpeedTracker tracker;
    tracker.observe(10000, 1000, 2070.0, 0);
    EXPECT_DOUBLE_EQ(tracker.observe(1, 2000, 2070.0, 1000), 0.0);
    EXPECT_NEAR(tracker.observe(2, 3024, 2070.0, 2000), 7.452, 0.000001);
}

TEST(CscBikeWheelSpeedTest, ReconnectAndLongIdleReestablishBaseline) {
    cscbike::WheelSpeedTracker tracker;
    tracker.observe(100, 1000, 2070.0, 0);
    tracker.observe(101, 2024, 2070.0, 1000);
    EXPECT_DOUBLE_EQ(tracker.observe(102, 3000, 2070.0, 62000), 0.0);
    tracker = cscbike::WheelSpeedTracker{};
    EXPECT_DOUBLE_EQ(tracker.observe(500, 3000, 2070.0, 63000), 0.0);
}


 // Packet replays through the same parser as the real BLE notification callback.
 // Synthetic specification-based packets, not captured hardware traces, unless the test names its log.
class CscBikeReplayTest : public CscBikeSpeedPowerTest {
protected:
    void SetUp() override {
        CscBikeSpeedPowerTest::SetUp();
        QSettings settings;
        settings.setValue(QZSettings::speed_power_based, false);
        settings.setValue(QZSettings::cadence_sensor_speed_ratio, 0.3);
        settings.setValue(QZSettings::cadence_gain, 1.0);
        settings.setValue(QZSettings::cadence_offset, 0.0);
        settings.setValue(QZSettings::speed_gain, 1.0);
        settings.setValue(QZSettings::speed_offset, 0.0);
        settings.setValue(QZSettings::gear_circumference, 2070.0);
        settings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("Disabled"));
        settings.sync();
    }

    static void feed(cscbike &sensor, quint16 uuid, const char *hex) {
        sensor.processMeasurement(QBluetoothUuid(uuid), QByteArray::fromHex(hex));
    }

    static void expireCadence(cscbike &sensor) {
        sensor.lastGoodCadence = QDateTime::currentDateTime().addMSecs(-3000);
    }

    static void silence(cscbike &sensor, int seconds) {
        sensor.lastRevsChanged = sensor.lastRevsChanged.addSecs(-seconds);
        expireCadence(sensor);
    }

    static uint16_t power(cscbike &sensor) { return sensor.watts(); }
};

TEST_F(CscBikeReplayTest, LegacyCrankOnlyAndCadenceAccessoryKeepSameCadenceAndSpeed) {
    for (const auto mode : {cscbike::SensorMode::DefaultBike, cscbike::SensorMode::CadenceAccessory}) {
        cscbike sensor(true, true, true, mode);
        feed(sensor, 0x2a5b, "0200000000");
        feed(sensor, 0x2a5b, "0201000004"); // one crank revolution, 1024 ticks
        EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
        EXPECT_NEAR(sensor.currentSpeed().value(), 18.0, 0.001);
        feed(sensor, 0x2a5b, "0201000004"); // duplicate
        EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
        expireCadence(sensor);
        feed(sensor, 0x2a5b, "0201000004");
        EXPECT_DOUBLE_EQ(sensor.currentCadence().value(), 0.0);
        EXPECT_DOUBLE_EQ(sensor.currentSpeed().value(), 0.0);
        EXPECT_EQ(power(sensor), 0);
    }
}

TEST_F(CscBikeReplayTest, LegacyComboWithEmptyCrankRetainsWheelFallback) {
    cscbike sensor(true, true, true);
    feed(sensor, 0x2a5b, "0300000000000000000000");
    feed(sensor, 0x2a5b, "0301000000000200000000"); // one wheel revolution, 512 ticks
    EXPECT_NEAR(sensor.currentCadence().value(), 120.0, 0.001);
    EXPECT_NEAR(sensor.currentSpeed().value(), 36.0, 0.001);
    feed(sensor, 0x2a5b, "0302"); // truncated packet must not modify metrics
    EXPECT_NEAR(sensor.currentCadence().value(), 120.0, 0.001);
}

TEST_F(CscBikeReplayTest, LegacyWheelOnlyRetainsCadenceFallback) {
    cscbike sensor(true, true, true);
    feed(sensor, 0x2a5b, "01000000000000");
    feed(sensor, 0x2a5b, "01010000000004");
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
    EXPECT_NEAR(sensor.currentSpeed().value(), 18.0, 0.001);
}

// #4693: the wheel stands, the sensor has counted 183 turns before. The first packets of the log
TEST_F(CscBikeReplayTest, WheelOnlyFirstPacketIsNotAMovement) {
    cscbike sensor(true, true, true);
    for (int i = 0; i < 3; i++) {
        feed(sensor, 0x2a5b, "01b7000000f2ce");
        EXPECT_DOUBLE_EQ(sensor.currentCadence().value(), 0.0);
        EXPECT_DOUBLE_EQ(sensor.currentSpeed().value(), 0.0);
    }
    feed(sensor, 0x2a5b, "01b8000000f2d2"); // one more turn, 1024 ticks
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
}

// After a stand of 70 seconds, or 70 seconds without packets, the time of the sensor has only 6 seconds more
TEST_F(CscBikeReplayTest, WheelOnlyStartsAgainAfterAMinute) {
    cscbike sensor(true, true, true);
    feed(sensor, 0x2a5b, "01000000000000");
    feed(sensor, 0x2a5b, "01010000000004");
    silence(sensor, 70); // the wheel stands, the sensor sends the same packet
    feed(sensor, 0x2a5b, "01010000000004");
    EXPECT_DOUBLE_EQ(sensor.currentCadence().value(), 0.0);
    feed(sensor, 0x2a5b, "0102000000001c"); // only 6 seconds more in the packet
    EXPECT_DOUBLE_EQ(sensor.currentCadence().value(), 0.0);
    feed(sensor, 0x2a5b, "01030000000020");
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
    silence(sensor, 70); // no packets
    feed(sensor, 0x2a5b, "01760000000038");
    EXPECT_DOUBLE_EQ(sensor.currentCadence().value(), 0.0);
    feed(sensor, 0x2a5b, "0177000000003c");
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
    silence(sensor, 10); // a short one: 10 turns in 10 seconds
    feed(sensor, 0x2a5b, "01810000000064");
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
}

// The turns of the wheel are a 32 bit counter: 70000, then 70001
TEST_F(CscBikeReplayTest, WheelOnlyCountsAbove65535) {
    cscbike sensor(true, true, true);
    feed(sensor, 0x2a5b, "01701101000000");
    feed(sensor, 0x2a5b, "01711101000004");
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
    feed(sensor, 0x2a5b, "01010000000008"); // the sensor starts from 0 again
    EXPECT_GE(sensor.currentCadence().value(), 0.0);
    feed(sensor, 0x2a5b, "0102000000000c");
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
}

TEST_F(CscBikeReplayTest, CyclingPowerCrankCadenceAndTimestampWrapRemainSupported) {
    cscbike sensor(true, true, true, cscbike::SensorMode::CadenceAccessory);
    feed(sensor, 0x2a63, "200000000000fcff");
    feed(sensor, 0x2a63, "200000000100fc03"); // timestamp wraps, delta 1024
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
    EXPECT_NEAR(sensor.currentSpeed().value(), 18.0, 0.001);
    feed(sensor, 0x2a63, "2000"); // truncated Cycling Power
    EXPECT_NEAR(sensor.currentCadence().value(), 60.0, 0.001);
}

TEST_F(CscBikeReplayTest, SpeedOnlyModeHasWheelSpeedAndPowerWithoutCadence) {
    cscbike sensor(true, true, true, cscbike::SensorMode::SpeedSensorBike);
    feed(sensor, 0x2a5b, "01000000000000");
    feed(sensor, 0x2a5b, "01010000000004");
    EXPECT_NEAR(sensor.currentSpeed().value(), 7.452, 0.001);
    EXPECT_DOUBLE_EQ(sensor.currentCadence().value(), 0.0);
    EXPECT_GT(power(sensor), 0);
}

TEST_F(CscBikeReplayTest, SeparateCadenceIsNotOverwrittenByWheelOrComboPackets) {
    QSettings settings;
    settings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("Separate cadence"));
    cscbike sensor(true, true, true, cscbike::SensorMode::SpeedSensorBike);
    sensor.cadenceSensor(90);
    feed(sensor, 0x2a5b, "01000000000000");
    feed(sensor, 0x2a5b, "01010000000004");
    EXPECT_NEAR(sensor.currentCadence().value(), 90.0, 0.001);
    feed(sensor, 0x2a5b, "0302000000000801000004");
    EXPECT_NEAR(sensor.currentCadence().value(), 90.0, 0.001);
    EXPECT_NEAR(sensor.currentSpeed().value(), 7.452, 0.001);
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
