#include <gtest/gtest.h>

#include <QSettings>

#include "Tools/testsettings.h"
#include "homeform.h"
#include "qzsettings.h"
#include "sessionline.h"

TEST(ChartTileTest, ATileHasNoChartUntilItIsSet) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("watt"), 48, 16);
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
    tile.setChart(QString(), false, 10);
    EXPECT_TRUE(tile.property("chartMetric").toString().isEmpty());
    EXPECT_EQ(2, notifications);
}

TEST(ChartTileTest, AveragesKeepTheSecondLine) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("heart"), 48, 16);
    EXPECT_TRUE(tile.averages().isEmpty());

    tile.setAverages(QStringLiteral("148"), QStringLiteral("212"));
    EXPECT_EQ(QStringLiteral("AVG: 148 MAX: 212"), tile.secondLine());
    tile.setAverages(QStringLiteral("142"), QStringLiteral("171"), QStringLiteral("Z3.4"));
    EXPECT_EQ(QStringLiteral("Z3.4 AVG: 142 MAX: 171"), tile.secondLine());
    const QVariantMap averages = tile.property("averages").toMap();
    EXPECT_EQ(QStringLiteral("AVG"), averages.value(QStringLiteral("averageLabel")).toString());
    EXPECT_EQ(QStringLiteral("142"), averages.value(QStringLiteral("average")).toString());
    EXPECT_EQ(QStringLiteral("MAX"), averages.value(QStringLiteral("maximumLabel")).toString());
    EXPECT_EQ(QStringLiteral("171"), averages.value(QStringLiteral("maximum")).toString());
    EXPECT_EQ(QStringLiteral("Z3.4"), averages.value(QStringLiteral("zone")).toString());

    // another text in the line: the chart must not keep the old numbers
    tile.setSecondLine(QString());
    EXPECT_TRUE(tile.averages().isEmpty());
}

TEST(ChartTileTest, ReadsTheStyleOfATile) {
    const QString charts = QStringLiteral("watt:full,heart:curve,speed:something");
    EXPECT_EQ(QStringLiteral("full"), homeform::tileChartStyle(charts, QStringLiteral("watt")));
    EXPECT_EQ(QStringLiteral("curve"), homeform::tileChartStyle(charts, QStringLiteral("heart")));
    EXPECT_EQ(QStringLiteral("off"), homeform::tileChartStyle(charts, QStringLiteral("cadence")));
    EXPECT_EQ(QStringLiteral("off"), homeform::tileChartStyle(charts, QStringLiteral("speed")));
    EXPECT_EQ(QStringLiteral("off"), homeform::tileChartStyle(QString(), QStringLiteral("watt")));
    // not a part of another name
    EXPECT_EQ(QStringLiteral("off"),
              homeform::tileChartStyle(QStringLiteral("peloton_resistance:full"), QStringLiteral("resistance")));
}

TEST(ChartTileTest, ChangesTheStyleOfOneTile) {
    QString charts = homeform::tileChartsWith(QString(), QStringLiteral("watt"), QStringLiteral("full"));
    EXPECT_EQ(QStringLiteral("watt:full"), charts);
    charts = homeform::tileChartsWith(charts, QStringLiteral("heart"), QStringLiteral("curve"));
    EXPECT_EQ(QStringLiteral("watt:full,heart:curve"), charts);
    charts = homeform::tileChartsWith(charts, QStringLiteral("watt"), QStringLiteral("curve"));
    EXPECT_EQ(QStringLiteral("heart:curve,watt:curve"), charts);
    charts = homeform::tileChartsWith(charts, QStringLiteral("heart"), QStringLiteral("off"));
    EXPECT_EQ(QStringLiteral("watt:curve"), charts);
    // the last one off: the setting is as if it was never set
    EXPECT_EQ(QString(), homeform::tileChartsWith(charts, QStringLiteral("watt"), QStringLiteral("off")));
}

TEST(ChartTileTest, StoresTheStyleOfOneTileAndTheMinutesOfAll) {
    TestSettings testSettings(QStringLiteral("QZTests"), QStringLiteral("ChartTile"));
    testSettings.activate();
    testSettings.qsettings.clear();

    homeform::storeTileChart(QStringLiteral("watt"), QStringLiteral("full"), 10);
    QSettings settings;
    EXPECT_EQ(QStringLiteral("watt:full"), settings.value(QZSettings::tile_charts).toString());
    EXPECT_EQ(10, settings.value(QZSettings::tile_chart_minutes).toInt());

    homeform::storeTileChart(QStringLiteral("heart"), QStringLiteral("curve"), 20);
    EXPECT_EQ(QStringLiteral("watt:full,heart:curve"), settings.value(QZSettings::tile_charts).toString());
    EXPECT_EQ(20, settings.value(QZSettings::tile_chart_minutes).toInt());

    homeform::storeTileChart(QStringLiteral("watt"), QStringLiteral("off"), 20);
    EXPECT_EQ(QStringLiteral("heart:curve"), settings.value(QZSettings::tile_charts).toString());

    testSettings.qsettings.clear();
}

TEST(ChartTileTest, EveryTileHasARecordedMetricToDraw) {
    EXPECT_EQ(QStringLiteral("speed"), homeform::tileChartHistory(QStringLiteral("pace")));
    EXPECT_EQ(QStringLiteral("watt"), homeform::tileChartHistory(QStringLiteral("watt_kg")));
    EXPECT_EQ(QStringLiteral("watt"), homeform::tileChartHistory(QStringLiteral("mets")));
    EXPECT_EQ(QStringLiteral("heart"), homeform::tileChartHistory(QStringLiteral("heart")));

    SessionLine line;
    line.speed = 12;
    line.watt = 210;
    const QList<SessionLine> session{line};
    for (const char *tile : {"pace", "watt_kg", "mets"})
        EXPECT_EQ(1, SessionLine::history(session, homeform::tileChartHistory(QLatin1String(tile)), 60, false).size())
            << tile;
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
