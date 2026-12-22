#include <gtest/gtest.h>

#include "homeform.h"

TEST(ChartTileTest, OnlyAChartTileHasAMetric) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("chart_1"), 48, 16);
    int notifications = 0;
    QObject::connect(&tile, &DataObject::chartChanged, [&] { ++notifications; });
    EXPECT_TRUE(tile.property("chartMetric").toString().isEmpty());

    tile.setChart(QStringLiteral("watt"), true, 10);
    EXPECT_EQ(QStringLiteral("watt"), tile.property("chartMetric").toString());
    EXPECT_TRUE(tile.property("chartFull").toBool());
    EXPECT_EQ(10, tile.property("chartMinutes").toInt());
    EXPECT_EQ(1, notifications);

    // every update of the tiles sets it again
    tile.setChart(QStringLiteral("watt"), true, 10);
    EXPECT_EQ(1, notifications);
    tile.setChart(QStringLiteral("watt"), true, 5);
    EXPECT_EQ(2, notifications);
}

TEST(ChartTileTest, ShowsTheTileOfItsMetric) {
    DataObject heart(QStringLiteral("Heart (bpm)"), QStringLiteral("icons/icons/heart_red.png"), QStringLiteral("142"),
                     false, QStringLiteral("heart"), 48, 16, QStringLiteral("yellow"), QStringLiteral("AVG: 130"));
    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("chart_2"), 48, 16);
    tile.mirror(&heart);
    EXPECT_EQ(QStringLiteral("Heart (bpm)"), tile.name());
    EXPECT_EQ(QStringLiteral("icons/icons/heart_red.png"), tile.icon());
    EXPECT_EQ(QStringLiteral("142"), tile.value());
    EXPECT_EQ(QStringLiteral("AVG: 130"), tile.secondLine());
    EXPECT_EQ(QStringLiteral("yellow"), tile.valueFontColor());
    // still its own tile for the order and the switch of the home page
    EXPECT_EQ(QStringLiteral("chart_2"), tile.identificator());
}

TEST(ChartTileTest, NoRequestedInclineIsNotATargetOfZero) {
    EXPECT_EQ(-100, homeform::recordedTargetIncline(QStringLiteral("N/A")));
    EXPECT_EQ(0, homeform::recordedTargetIncline(QStringLiteral("0.0")));
    EXPECT_EQ(-2.5, homeform::recordedTargetIncline(QStringLiteral("-2.5")));
}

TEST(ChartTileTest, ZonesStartAtTheirLowerLimit) {
    const QVariantList zones = homeform::chartZones(
        {100, 150}, {QStringLiteral("white"), QStringLiteral("limegreen"), QStringLiteral("gold")});
    ASSERT_EQ(3, zones.size());
    EXPECT_EQ(0, zones.at(0).toMap().value(QStringLiteral("from")).toDouble());
    EXPECT_EQ(QStringLiteral("white"), zones.at(0).toMap().value(QStringLiteral("color")).toString());
    EXPECT_EQ(100, zones.at(1).toMap().value(QStringLiteral("from")).toDouble());
    EXPECT_EQ(QStringLiteral("limegreen"), zones.at(1).toMap().value(QStringLiteral("color")).toString());
    EXPECT_EQ(150, zones.at(2).toMap().value(QStringLiteral("from")).toDouble());
    EXPECT_EQ(QStringLiteral("gold"), zones.at(2).toMap().value(QStringLiteral("color")).toString());
}
