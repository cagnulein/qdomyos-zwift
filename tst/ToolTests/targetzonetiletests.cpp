#include <gtest/gtest.h>

#include "homeform.h"
#include "peloton.h"

TEST(TargetZoneTile, WritableStateNotifiesOnlyOnChanges) {
    DataObject tile(QString(), QString(), QStringLiteral("Z2"), true,
                    QStringLiteral("target_zone"), 48, 16);
    int notifications = 0;
    QObject::connect(&tile, &DataObject::writableChanged,
                     [&](bool) { ++notifications; });

    // Bike target zones remain adjustable.
    EXPECT_TRUE(tile.property("writable").toBool());
    tile.setWritable(true);
    EXPECT_EQ(0, notifications);

    // The rowing effort tile hides the +/- controls in both QML layouts.
    tile.setWritable(false);
    EXPECT_FALSE(tile.property("writable").toBool());
    EXPECT_EQ(1, notifications);
    tile.setWritable(false);
    EXPECT_EQ(1, notifications);

    // Switching back to a bike restores the controls.
    tile.setWritable(true);
    EXPECT_TRUE(tile.property("writable").toBool());
    EXPECT_EQ(2, notifications);
}

TEST(TargetZoneTile, RemovesStaleWattRangeWithoutChangingEffortColor) {
    DataObject tile(QString(), QString(), QStringLiteral("Easy"), false,
                    QStringLiteral("target_zone"), 48, 16);
    tile.setSecondLine(QStringLiteral("0-77W 0%"));
    tile.setValueFontColor(QStringLiteral("limegreen"));

    tile.setSecondLine(QString());

    EXPECT_TRUE(tile.secondLine().isEmpty());
    EXPECT_EQ(QStringLiteral("Easy"), tile.value());
    EXPECT_EQ(QStringLiteral("limegreen"), tile.valueFontColor());
}


TEST(PelotonRowingPaceLevel, StepsWithinSupportedRange) {
    EXPECT_EQ(1, peloton::rowingLevelStep(1, -1));
    EXPECT_EQ(10, peloton::rowingLevelStep(10, 1));
    EXPECT_EQ(5, peloton::rowingLevelStep(6, -1));
    EXPECT_EQ(6, peloton::rowingLevelStep(5, 1));
    EXPECT_EQ(1, peloton::rowingLevelStep(-7, 0));
    EXPECT_EQ(10, peloton::rowingLevelStep(42, 0));
}

TEST(PelotonRowingPaceLevel, ChangesRangeWithoutLosingCueOrTiming) {
    trainrow row;
    row.duration = QTime(0, 3, 0);
    row.pace_intensity = 3;
    row.peloton_rower_intensity = 3;
    row.peloton_rower_difficulty = 0;
    row.cadence = 25;
    peloton::applyRowingPace(row, 12.0, 14.0);
    EXPECT_DOUBLE_EQ(12.0, row.lower_speed);
    EXPECT_DOUBLE_EQ(14.0, row.upper_speed);
    EXPECT_DOUBLE_EQ(13.0, row.speed);
    peloton::applyRowingPace(row, 11.0, 13.0);
    EXPECT_DOUBLE_EQ(12.0, row.speed);
    EXPECT_EQ(3, row.pace_intensity);
    EXPECT_EQ(QTime(0, 3, 0), row.duration);
    EXPECT_EQ(25, row.cadence);
    row.peloton_rower_difficulty = -1;
    peloton::applyRowingPace(row, 11.0, 13.0);
    EXPECT_DOUBLE_EQ(11.0, row.speed);
    row.peloton_rower_difficulty = 1;
    peloton::applyRowingPace(row, 11.0, 13.0);
    EXPECT_DOUBLE_EQ(13.0, row.speed);
}

TEST(PelotonRowingPaceLevel, TileRoutesSeparateAdjustments) {
    DataObject tile(QString(), QString(), QStringLiteral("6"), true,
                    QStringLiteral("rower_pace_level"), 48, 16);
    EXPECT_TRUE(tile.property("writable").toBool());
    EXPECT_EQ(QStringLiteral("rower_pace_level_plus"), tile.plusName());
    EXPECT_EQ(QStringLiteral("rower_pace_level_minus"), tile.minusName());
}
