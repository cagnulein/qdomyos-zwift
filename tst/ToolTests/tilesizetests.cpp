#include <gtest/gtest.h>

#include "homeform.h"

static QSizeF cells(const char *sizes, const char *name) {
    return homeform::tileCells(QString::fromLatin1(sizes), QString::fromLatin1(name));
}

static QString sizesWith(const char *sizes, const char *name, const QSizeF &cells) {
    return homeform::tileSizesWith(QString::fromLatin1(sizes), QString::fromLatin1(name), cells);
}

TEST(TileSizeTest, ATileTakesOneCellUntilItIsSet) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("watt"), 48, 16);
    int notifications = 0;
    QObject::connect(&tile, &DataObject::cellsChanged, [&] { ++notifications; });
    EXPECT_EQ(1, tile.property("cellColumns").toInt());
    EXPECT_EQ(1, tile.property("cellRows").toInt());

    tile.setCells(QSize(2, 1));
    EXPECT_EQ(2, tile.property("cellColumns").toInt());
    EXPECT_EQ(1, tile.property("cellRows").toInt());
    EXPECT_EQ(1, notifications);

    // every update of the tiles sets it again
    tile.setCells(QSize(2, 1));
    EXPECT_EQ(1, notifications);
}

TEST(TileSizeTest, ReadsTheSizeOfATile) {
    const char *sizes = "watt:2x1,heart:2x2,cadence:1x2";
    EXPECT_EQ(QSize(2, 1), cells(sizes, "watt"));
    EXPECT_EQ(QSize(2, 2), cells(sizes, "heart"));
    EXPECT_EQ(QSize(1, 2), cells(sizes, "cadence"));
    // not a part of another name
    EXPECT_EQ(QSize(1, 1), cells("watt_kg:2x2", "watt"));
    EXPECT_EQ(QSize(1, 1), cells("watt:2x2", "watt_kg"));
    EXPECT_EQ(QSize(1, 1), cells(sizes, "speed"));
    EXPECT_EQ(QSize(1, 1), cells("", "watt"));
}

TEST(TileSizeTest, ATileMayTakeHalfARow) {
    EXPECT_EQ(QSizeF(1, 0.5), cells("watt:1x0.5,heart:2x2", "watt"));
    EXPECT_EQ(QSizeF(2, 2), cells("watt:1x0.5,heart:2x2", "heart"));
    EXPECT_EQ(QSizeF(1, 0.5), cells(" watt : 1 X 0.5 ", "watt"));
    // there is one such size only
    for (const char *sizes : {"watt:2x0.5", "watt:0.5x1", "watt:0.5x0.5", "watt:1x0.4", "watt:1x1.5", "watt:1x.5",
                              "watt:1x0,5", "watt:1x-0.5", "watt:1x0"})
        EXPECT_EQ(QSizeF(1, 1), cells(sizes, "watt")) << sizes;

    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("watt"), 48, 16);
    tile.setCells(QSizeF(1, 0.5));
    EXPECT_EQ(1, tile.property("cellColumns").toInt());
    EXPECT_EQ(0.5, tile.property("cellRows").toDouble());
}

TEST(TileSizeTest, SpacesAndCapitalsDoNotMatter) {
    EXPECT_EQ(QSize(2, 1), cells(" watt : 2 x 1 , heart:2x2 ", "watt"));
    EXPECT_EQ(QSize(2, 2), cells(" watt : 2 x 1 , heart:2x2 ", "heart"));
    EXPECT_EQ(QSize(2, 1), cells("Watt:2X1", "watt"));
}

TEST(TileSizeTest, WhatIsNotASizeIsOneCell) {
    for (const char *sizes : {"watt", "watt:", "watt:x", "watt:2", "watt:2x", "watt:x2", "watt:2x2x2", "watt:2:2",
                              "watt:3x1", "watt:1x3", "watt:0x2", "watt:-1x2", "watt:axb", "watt:2.0x1",
                              "watt:99999999999x1", ":2x2", ",", ",,", ":", "x", "2x2"})
        EXPECT_EQ(QSize(1, 1), cells(sizes, "watt")) << sizes;
    // a tile without a name of its own
    EXPECT_EQ(QSize(1, 1), cells(":2x2", ""));
    // the others are read all the same
    EXPECT_EQ(QSize(2, 2), cells(",,watt:3x1,:,heart:2x2,", "heart"));
}

TEST(TileSizeTest, TheFirstGoodSizeOfATileCounts) {
    EXPECT_EQ(QSize(2, 1), cells("watt:2x1,watt:2x2", "watt"));
    EXPECT_EQ(QSize(2, 2), cells("watt:3x1,watt:2x2", "watt"));
}

TEST(TileSizeTest, ChangesTheSizeOfOneTile) {
    EXPECT_EQ(QStringLiteral("watt:2x1"), sizesWith("", "watt", QSize(2, 1)));
    EXPECT_EQ(QStringLiteral("watt:2x1,heart:2x2"), sizesWith("watt:2x1", "heart", QSize(2, 2)));
    EXPECT_EQ(QStringLiteral("heart:2x2,watt:1x2"), sizesWith("watt:2x1,heart:2x2", "watt", QSize(1, 2)));
    EXPECT_EQ(QStringLiteral("heart:2x2"), sizesWith("watt:2x1,heart:2x2", "watt", QSize(1, 1)));
    // the last one back to one cell: the setting is as if it was never set
    EXPECT_EQ(QString(), sizesWith("watt:2x1", "watt", QSize(1, 1)));
    EXPECT_EQ(QStringLiteral("watt_kg:2x2,watt:2x1"), sizesWith("watt_kg:2x2", "watt", QSize(2, 1)));
    // what is written is read back
    EXPECT_EQ(QStringLiteral("heart:2x2,watt:1x0.5"), sizesWith("watt:2x1,heart:2x2", "watt", QSizeF(1, 0.5)));
    EXPECT_EQ(QStringLiteral("watt:1x0.5,heart:2x1"), sizesWith("watt:1x0.5", "heart", QSize(2, 1)));
    EXPECT_EQ(QString(), sizesWith("watt:1x0.5", "watt", QSize(1, 1)));
}

TEST(TileSizeTest, AChangeKeepsTheOtherTilesAndDropsTheRest) {
    // a tile this version does not know and a size it does not know: they may be of a newer one
    EXPECT_EQ(QStringLiteral("tomorrow:2x2,heart:3x1,watt:2x1"),
              sizesWith("tomorrow:2x2,heart:3x1", "watt", QSize(2, 1)));
    // all the entries of the tile, the empty ones
    EXPECT_EQ(QStringLiteral("heart:2x2,watt:2x1"), sizesWith(",watt:1x2, heart:2x2 ,Watt:2x2,:2x2,,", "watt", QSize(2, 1)));
}

TEST(TileAveragesTest, AreShownUntilTheyAreHidden) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), false, QStringLiteral("watt"), 48, 16);
    int notifications = 0;
    QObject::connect(&tile, &DataObject::averagesShownChanged, [&] { ++notifications; });
    EXPECT_TRUE(tile.property("averagesShown").toBool());

    tile.setAveragesShown(false);
    EXPECT_FALSE(tile.property("averagesShown").toBool());
    EXPECT_EQ(1, notifications);

    // every update of the tiles sets it again
    tile.setAveragesShown(false);
    EXPECT_EQ(1, notifications);

    // the numbers stay there for the classic look
    tile.setAverages(QStringLiteral("180"), QStringLiteral("320"));
    EXPECT_FALSE(tile.property("averagesShown").toBool());
    EXPECT_EQ(QStringLiteral("320"), tile.averages().value(QStringLiteral("maximum")).toString());
    EXPECT_FALSE(tile.secondLine().isEmpty());
}

static bool averagesHidden(const char *hidden, const char *name) {
    return homeform::tileAveragesHidden(QString::fromLatin1(hidden), QString::fromLatin1(name));
}

TEST(TileAveragesTest, ReadsTheHiddenOnes) {
    EXPECT_TRUE(averagesHidden("watt,heart", "watt"));
    EXPECT_TRUE(averagesHidden("watt,heart", "heart"));
    EXPECT_FALSE(averagesHidden("watt,heart", "speed"));
    EXPECT_FALSE(averagesHidden("", "watt"));
    // not a part of another name
    EXPECT_FALSE(averagesHidden("watt_kg", "watt"));
    EXPECT_FALSE(averagesHidden("watt", "watt_kg"));
    // spaces and capitals of a file edited by hand
    EXPECT_TRUE(averagesHidden(" Watt , heart", "watt"));
    // a tile without a name of its own
    EXPECT_FALSE(averagesHidden(",,", ""));
}

static QString hiddenWith(const char *hidden, const char *name, bool shown) {
    return homeform::tileAveragesHiddenWith(QString::fromLatin1(hidden), QString::fromLatin1(name), shown);
}

TEST(TileAveragesTest, ChangesOneTile) {
    EXPECT_EQ(QStringLiteral("watt"), hiddenWith("", "watt", false));
    EXPECT_EQ(QStringLiteral("watt,heart"), hiddenWith("watt", "heart", false));
    EXPECT_EQ(QStringLiteral("watt"), hiddenWith("watt", "watt", false));
    EXPECT_EQ(QStringLiteral("heart"), hiddenWith("watt,heart", "watt", true));
    // the last one shown again: the setting is as if it was never set
    EXPECT_EQ(QString(), hiddenWith("watt", "watt", true));
    EXPECT_EQ(QString(), hiddenWith("", "watt", true));
    // a tile this version does not know stays, the empty and the double entries go
    EXPECT_EQ(QStringLiteral("tomorrow,heart"), hiddenWith("tomorrow,,Watt, heart,watt", "watt", true));
}
