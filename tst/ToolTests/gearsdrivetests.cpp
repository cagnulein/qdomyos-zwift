#include <gtest/gtest.h>

#include <QSettings>

#include "Tools/testsettings.h"
#include "homeform.h"
#include "wheelcircumference.h"

// The drawing of the Gears tile: only gears with teeth have one
class GearsDriveTest : public ::testing::Test {
  protected:
    TestSettings testSettings{QStringLiteral("QZTests"), QStringLiteral("GearsDrive")};
    void SetUp() override {
        testSettings.activate();
        testSettings.qsettings.clear();
    }
    void TearDown() override { testSettings.qsettings.clear(); }
    static void setTable(const char *table) {
        QSettings settings;
        settings.setValue(QStringLiteral("gear_configuration"), QString::fromLatin1(table));
    }
    static int number(int gear, const char *key) {
        return wheelCircumference::gearsDrive(gear).value(QString::fromLatin1(key)).toInt();
    }
    static QString list(int gear, const char *key) {
        QStringList teeth;
        for (const QVariant &entry : wheelCircumference::gearsDrive(gear).value(QString::fromLatin1(key)).toList())
            teeth.append(entry.toString());
        return teeth.join(QLatin1Char(','));
    }
};

TEST_F(GearsDriveTest, TheDefaultTable) {
    EXPECT_EQ(38, number(6, "ring"));
    EXPECT_EQ(21, number(6, "cog"));
    EXPECT_EQ(12, number(6, "count"));
    EXPECT_EQ(QStringLiteral("38"), list(6, "rings"));
    EXPECT_EQ(QStringLiteral("44,38,32,28,24,21,19,17,15,13,11,10"), list(6, "cogs"));
    // the same teeth as the text of the tile
    EXPECT_EQ(QStringLiteral("38/21"), wheelCircumference::gearsInfo(6));
}

TEST_F(GearsDriveTest, TwoChainringsWithTheSameCogs) {
    setTable("1|30|24|true\n2|30|17|true\n3|43|24|true\n4|43|17|true\n5|43|10|true");
    EXPECT_EQ(QStringLiteral("30,43"), list(3, "rings"));
    EXPECT_EQ(QStringLiteral("24,17,10"), list(3, "cogs"));
    EXPECT_EQ(43, number(3, "ring"));
    EXPECT_EQ(24, number(3, "cog"));
    EXPECT_EQ(5, number(3, "count"));
}

TEST_F(GearsDriveTest, AGearOutOfTheTableKeepsTheTable) {
    // the bike starts at 0, and it can shift past the last gear: the tile must not change its layout
    for (int gear : {-1, 0, 13, 24}) {
        const QVariantMap drive = wheelCircumference::gearsDrive(gear);
        EXPECT_FALSE(drive.contains(QStringLiteral("ring"))) << gear;
        EXPECT_FALSE(drive.contains(QStringLiteral("cog"))) << gear;
        EXPECT_EQ(QStringLiteral("38"), list(gear, "rings")) << gear;
        EXPECT_EQ(12, number(gear, "count")) << gear;
    }
    // a gear that is off
    setTable("1|38|44|true\n2|38|38|false\n3|38|32|true");
    EXPECT_FALSE(wheelCircumference::gearsDrive(2).contains(QStringLiteral("ring")));
    EXPECT_EQ(QStringLiteral("44,32"), list(3, "cogs"));
}

TEST_F(GearsDriveTest, NoDrawingWhenTheNumbersAreNotTeeth) {
    // Reality Bender: the first gear alone could be teeth, the table cannot
    setTable("1|75|100|true\n2|87|100|true\n24|549|100|true");
    EXPECT_TRUE(wheelCircumference::gearsDrive(1).isEmpty());
    setTable("1|40|20|true\n2|300|50|true");
    EXPECT_TRUE(wheelCircumference::gearsDrive(1).isEmpty());
    setTable("1|40|0|true");
    EXPECT_TRUE(wheelCircumference::gearsDrive(1).isEmpty());
    setTable("not a table");
    EXPECT_TRUE(wheelCircumference::gearsDrive(1).isEmpty());
}

TEST_F(GearsDriveTest, NoDrawingWithTheRouvyGearing) {
    QSettings settings;
    settings.setValue(QZSettings::rouvy_compatibility, true);
    const QString ratio = wheelCircumference::gearsInfo(5);
    ASSERT_FALSE(ratio.contains(QLatin1Char('/')));
    // at no gear, also out of its table: the layout does not change there either
    for (int gear : {0, 5, 25})
        EXPECT_TRUE(wheelCircumference::gearsDrive(gear).isEmpty()) << gear;
}

TEST(GearsDrawingTest, AnythingButTheChainIsTheCassette) {
    EXPECT_EQ(QStringLiteral("chain"), homeform::gearsDrawing(QStringLiteral("chain")));
    EXPECT_EQ(QStringLiteral("chain"), homeform::gearsDrawing(QStringLiteral(" Chain ")));
    for (const char *setting : {"cassette", "", "tomorrow"})
        EXPECT_EQ(QStringLiteral("cassette"), homeform::gearsDrawing(QString::fromLatin1(setting))) << setting;
}

TEST(GearsDrawingTest, TheTileTellsOnlyOfAChange) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), true, QStringLiteral("gears"), 48, 16);
    int drives = 0, drawings = 0;
    QObject::connect(&tile, &DataObject::driveChanged, [&] { ++drives; });
    QObject::connect(&tile, &DataObject::drawingChanged, [&] { ++drawings; });
    EXPECT_TRUE(tile.property("drive").toMap().isEmpty());

    // every second the tile is updated again
    const QVariantMap drive{{QStringLiteral("ring"), 43}, {QStringLiteral("cogs"), QVariantList{24, 17}}};
    tile.setDrive(drive);
    tile.setDrive(drive);
    EXPECT_EQ(1, drives);
    EXPECT_EQ(43, tile.property("drive").toMap().value(QStringLiteral("ring")).toInt());
    tile.setDrive(QVariantMap());
    EXPECT_EQ(2, drives);

    tile.setDrawing(QStringLiteral("chain"));
    tile.setDrawing(QStringLiteral("chain"));
    EXPECT_EQ(1, drawings);
    EXPECT_EQ(QStringLiteral("chain"), tile.property("drawing").toString());
}
