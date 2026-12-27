#include <gtest/gtest.h>

#include "homeform.h"

static QSize cells(const char *sizes, const char *name) {
    return homeform::tileCells(QString::fromLatin1(sizes), QString::fromLatin1(name));
}

static QString sizesWith(const char *sizes, const char *name, const QSize &cells) {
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
}

TEST(TileSizeTest, AChangeKeepsTheOtherTilesAndDropsTheRest) {
    // a tile this version does not know and a size it does not know: they may be of a newer one
    EXPECT_EQ(QStringLiteral("tomorrow:2x2,heart:3x1,watt:2x1"),
              sizesWith("tomorrow:2x2,heart:3x1", "watt", QSize(2, 1)));
    // all the entries of the tile, the empty ones
    EXPECT_EQ(QStringLiteral("heart:2x2,watt:2x1"), sizesWith(",watt:1x2, heart:2x2 ,Watt:2x2,:2x2,,", "watt", QSize(2, 1)));
}
