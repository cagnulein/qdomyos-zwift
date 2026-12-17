#include "TestTreadmillInclinationOverrides.h"

#include "qzsettings.h"
#include "pelotontreadmillintervals.h"
#include <QJsonDocument>

#include <QSettings>

void TreadmillInclinationOverrideTest::SetUp() {
    testSettings.qsettings.clear();
    testSettings.activate();
}

void TreadmillInclinationOverrideTest::TearDown() {
    testSettings.qsettings.clear();
    testSettings.deactivate();
}

TEST_F(TreadmillInclinationOverrideTest, LegacyMappingIsUnchangedWhenDeviceCommandEqualsRawRow) {
    QSettings settings;
    settings.setValue(QZSettings::treadmill_inclination_override_45, 6.5);
    settings.setValue(QZSettings::treadmill_inclination_override_50, 7.0);
    settings.setValue(QZSettings::treadmill_inclination_override_55, 7.5);
    // A serialized default must not activate mapped-state tracking merely because the key exists.
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_50, 5.0);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(5.0), 7.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(7.0), 5.0);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(4.5), 6.5);
}

TEST_F(TreadmillInclinationOverrideTest, LegacyBoundaryValuesRemainUnchanged) {
    QSettings settings;
    for (int row = 0; row <= 30; ++row) {
        const int index = row * 5;
        const QString suffix = index == 0 ? QStringLiteral("0")
                                          : (index == 5 ? QStringLiteral("05") : QString::number(index));
        settings.setValue(QStringLiteral("treadmill_inclination_override_") + suffix,
                          2.0 + (16.0 * row / 30.0));
    }

    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(1.0), 2.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(20.0), 18.0);
}

TEST_F(TreadmillInclinationOverrideTest, AlexandraThreePercentUsesLogicalValueOfPhysicalCommand) {
    QSettings settings;
    settings.setValue(QZSettings::treadmill_inclination_override_10, 1.67);
    settings.setValue(QZSettings::treadmill_inclination_override_15, 2.50);
    settings.setValue(QZSettings::treadmill_inclination_override_20, 3.33);
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_15, 2.0);
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_20, 2.0);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(0.0), 0.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(3.0), 2.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationLogicalForDeviceCommand(2.0), 3.33);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(1.0), 3.33);
    EXPECT_DOUBLE_EQ(treadmill.rawInclinationValue(), 1.0);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(1.0), 3.33);
    EXPECT_DOUBLE_EQ(treadmill.rawInclinationValue(), 1.0);
}

TEST_F(TreadmillInclinationOverrideTest, AlexandraEightPercentUsesLogicalValueOfPhysicalCommand) {
    QSettings settings;
    settings.setValue(QZSettings::treadmill_inclination_override_45, 7.50);
    settings.setValue(QZSettings::treadmill_inclination_override_50, 8.33);
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_45, 5.0);
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_50, 5.0);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(3.0), 3.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(8.0), 5.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationLogicalForDeviceCommand(5.0), 8.33);

    // P30 physical level 5 reports raw 3, so feedback can remain unchanged after the command.
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(3.0), 8.33);
    EXPECT_DOUBLE_EQ(treadmill.rawInclinationValue(), 3.0);
}

TEST_F(TreadmillInclinationOverrideTest, NonRowDeviceCommandUsesNearestSupportedRowWithoutInterpolation) {
    QSettings settings;
    settings.setValue(QZSettings::treadmill_inclination_override_20, 3.33);

    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationLogicalForDeviceCommand(2.2), 3.33);
}

TEST_F(TreadmillInclinationOverrideTest, UnchangedLossyFeedbackSettlesAfterBoundedSamples) {
    QSettings settings;
    settings.setValue(QZSettings::treadmill_inclination_override_10, 1.67);
    settings.setValue(QZSettings::treadmill_inclination_override_15, 2.50);
    settings.setValue(QZSettings::treadmill_inclination_override_20, 3.33);
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_15, 2.0);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(1.0), 1.67);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(3.0), 2.0);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(1.0), 3.33);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(1.0), 3.33);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(1.0), 3.33);
}

TEST_F(TreadmillInclinationOverrideTest, ManualRawChangeAfterSettlingRestoresLegacyMapping) {
    QSettings settings;
    settings.setValue(QZSettings::treadmill_inclination_override_40, 6.67);
    settings.setValue(QZSettings::treadmill_inclination_override_45, 7.50);
    settings.setValue(QZSettings::treadmill_inclination_override_50, 8.33);
    settings.setValue(QZSettings::treadmill_inclination_override_device_command_45, 5.0);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(3.0), 3.0);
    EXPECT_DOUBLE_EQ(treadmill.treadmillInclinationOverrideReverseMapped(8.0), 5.0);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(3.0), 8.33);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(3.0), 8.33);
    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(3.0), 8.33);

    EXPECT_DOUBLE_EQ(treadmill.feedRawInclination(4.0), 6.67);
    EXPECT_DOUBLE_EQ(treadmill.rawInclinationValue(), 4.0);
}


TEST(PelotonTreadmillIntervalsTest, FreestyleAndRealFloorFromSims60) {
    const auto segments = QJsonDocument::fromJson(R"json([
        {"metrics_type":"running","start_time_offset":1200,"length":600,
         "subsegments_v2":[
           {"display_name":"Freestyle Pace","offset":1260,"length":159,"movements":[{"slug":"run"}]},
           {"display_name":"Freestyle Pace","offset":1620,"length":180,"movements":[{"slug":"run"}]}]},
        {"metrics_type":"floor","start_time_offset":1800,"length":600},
        {"metrics_type":"running","start_time_offset":2400,"length":690,
         "subsegments_v2":[
           {"display_name":"Freestyle Pace","offset":2636,"length":236,"movements":[{"slug":"run"}]}]}
    ])json").array();

    const auto first = PelotonTreadmillIntervals::splitFloor(1322, 1480, segments, 60);
    ASSERT_EQ(first.size(), 1);
    EXPECT_TRUE(first[0].freestyle);
    EXPECT_EQ(first[0].seconds, 159);

    const auto mixed = PelotonTreadmillIntervals::splitFloor(1683, 2460, segments, 60);
    ASSERT_EQ(mixed.size(), 2);
    EXPECT_TRUE(mixed[0].freestyle);
    EXPECT_EQ(mixed[0].seconds, 177);
    EXPECT_FALSE(mixed[1].freestyle);
    EXPECT_EQ(mixed[1].seconds, 601);

    const auto third = PelotonTreadmillIntervals::splitFloor(2696, 2931, segments, 60);
    ASSERT_EQ(third.size(), 1);
    EXPECT_TRUE(third[0].freestyle);
    EXPECT_EQ(third[0].seconds, 236);

    const auto floor = PelotonTreadmillIntervals::splitFloor(675, 1270, segments, 60);
    ASSERT_EQ(floor.size(), 1);
    EXPECT_FALSE(floor[0].freestyle);
    EXPECT_EQ(floor[0].seconds, 596);
}

TEST(PelotonTreadmillIntervalsTest, LegacyFloorAndUncertainAlignmentAreUnchanged) {
    const auto empty = PelotonTreadmillIntervals::splitFloor(60, 89, {}, 60);
    ASSERT_EQ(empty.size(), 1);
    EXPECT_FALSE(empty[0].freestyle);
    EXPECT_EQ(empty[0].seconds, 30);
    EXPECT_TRUE(PelotonTreadmillIntervals::splitFloor(90, 60, {}, 60).isEmpty());

    const auto segments = QJsonDocument::fromJson(R"json([
        {"metrics_type":"running","start_time_offset":0,"length":60,
         "subsegments_v2":[{"display_name":"Freestyle Pace","offset":0,"length":60,"movements":[{"slug":"run"}]}]}
    ])json").array();
    const auto manual = PelotonTreadmillIntervals::splitFloor(0, 59, segments, 0);
    ASSERT_EQ(manual.size(), 1);
    EXPECT_TRUE(manual[0].freestyle);
    EXPECT_EQ(manual[0].seconds, 60);
    const auto unknown = PelotonTreadmillIntervals::splitFloor(30, 59, segments, 30);
    ASSERT_EQ(unknown.size(), 1);
    EXPECT_FALSE(unknown[0].freestyle);
}
