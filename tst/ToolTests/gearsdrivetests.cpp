#include <gtest/gtest.h>

#include <QSettings>

#include "Tools/testsettings.h"
#include "characteristics/characteristicnotifier0002.h"
#include "characteristics/characteristicnotifier0004.h"
#include "characteristics/characteristicwriteprocessor0003.h"
#include "devices/fakebike/fakebike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/renphobike/renphobike.h"
#include "devices/trixterxdreambike/trixterxdreambike.h"
#include "devices/wahookickrsnapbike/wahookickrsnapbike.h"
#include "homeform.h"
#include "virtualdevices/virtualbike.h"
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

// Hardware states of the bikes below, there is no trainer in the tests
class GearsTileTestAccess {
  public:
    static void setSnap(wahookickrsnapbike &bike) { bike.KICKR_SNAP = true; }
    static void setToputure(ftmsbike &bike) { bike.toputureFitShowMode = true; }
    static QByteArray slopeFrame(ftmsbike &bike, const QByteArray &frame) {
        bike.lastGearValue = bike.gears();
        return bike.simulationFrameWithGears(frame);
    }
    // The commands the KICKR gets for a grade, kept in the queue as if a write were running
    static QList<QByteArray> gradeCommands(wahookickrsnapbike &bike, double grade) {
        bike.isWriting = true;
        bike.writeQueue.clear();
        bike.lastGrade = 999;
        bike.inclinationChanged(grade, grade);
        return takeCommands(bike);
    }
    static QList<QByteArray> initCommands(wahookickrsnapbike &bike) {
        bike.isWriting = true;
        bike.writeQueue.clear();
        bike.initRequest = true;
        bike.update();
        return takeCommands(bike);
    }
    // The gears Zwift sends to the virtual bike
    static CharacteristicWriteProcessor0003 *attachZwift(wahookickrsnapbike &device) {
        auto *v = new virtualbike(&device, false, false, 0, 1.0, false, nullptr);
        v->notif0002 = new CharacteristicNotifier0002(&device, v);
        v->notif0004 = new CharacteristicNotifier0004(&device, v);
        v->writeP0003 = new CharacteristicWriteProcessor0003(1.0, 0, &device, v->notif0002, v->notif0004, v);
        device.setVirtualDevice(v, bluetoothdevice::VIRTUAL_DEVICE_MODE::PRIMARY);
        return v->writeP0003;
    }
    static QByteArray wheelCommand(wahookickrsnapbike &bike, double gear) {
        return bike.setWheelCircumference(wheelCircumference::gearsToWheelDiameter(gear));
    }
    static QByteArray gradeCommand(wahookickrsnapbike &bike, double grade) { return bike.setSimGrade(grade); }

  private:
    static QList<QByteArray> takeCommands(wahookickrsnapbike &bike) {
        QList<QByteArray> commands;
        while (!bike.writeQueue.isEmpty())
            commands.append(bike.writeQueue.dequeue().data);
        return commands;
    }
};

namespace {
class ZwiftPlayBike : public ftmsbike {
  public:
    explicit ZwiftPlayBike(bool service) : ftmsbike(false, false, 0, 1.0), service(service) {}

  private:
    bool zwiftPlayServiceAvailable() const override { return service; }
    const bool service;
};

// What homeform::updateGearsValue() shows for a bike: it calls updateGearsTile() with the tile and the device
class GearsTileTest : public GearsDriveTest {
  protected:
    DataObject tile{QString(), QString(), QStringLiteral("0"), true, QStringLiteral("gears"), 48, 16};

    static void set(const QString &key, const QVariant &value) {
        QSettings settings;
        settings.setValue(key, value);
    }
    void show(bike &device) { homeform::updateGearsTile(&tile, &device); }
    void expectTeeth(bike &device, int ring, int cog) {
        show(device);
        EXPECT_EQ(QStringLiteral("%1/%2").arg(ring).arg(cog), tile.secondLine());
        EXPECT_EQ(ring, tile.drive().value(QStringLiteral("ring")).toInt());
        EXPECT_EQ(cog, tile.drive().value(QStringLiteral("cog")).toInt());
    }
    void expectOnlyTheNumber(bike &device, const char *number) {
        show(device);
        EXPECT_EQ(QString::fromLatin1(number), tile.value());
        EXPECT_EQ(QString(), tile.secondLine());
        EXPECT_TRUE(tile.drive().isEmpty());
    }
};
} // namespace

TEST_F(GearsTileTest, WahooShowsTheTeethOfTheWheelDiameterMode) {
    wahookickrsnapbike kickr(false, false, 0, 1.0);
    kickr.setGears(6);
    expectTeeth(kickr, 38, 21);
    EXPECT_EQ(QStringLiteral("6"), tile.value());
    // the gain does not change what the table means
    set(QZSettings::gears_gain, 0.5);
    expectTeeth(kickr, 38, 21);
}

TEST_F(GearsTileTest, WahooWithoutTheWheelDiameterShowsTheNumber) {
    wahookickrsnapbike kickr(false, false, 0, 1.0);
    kickr.setGears(6);
    expectTeeth(kickr, 38, 21);
    // the setting of a running bike changes: the teeth leave the tile
    set(QZSettings::wahoo_without_wheel_diameter, true);
    expectOnlyTheNumber(kickr, "6");
}

TEST_F(GearsTileTest, KickrSnapAddsTheGearToTheGrade) {
    wahookickrsnapbike snap(false, false, 0, 1.0);
    GearsTileTestAccess::setSnap(snap);
    snap.setGears(6);
    expectOnlyTheNumber(snap, "6");
    // half a percent for a gear
    EXPECT_EQ(QList<QByteArray>{GearsTileTestAccess::gradeCommand(snap, 5)},
              GearsTileTestAccess::gradeCommands(snap, 2));
}

TEST_F(GearsTileTest, FtmsShowsTheTeethOnlyWithTheRatioCommand) {
    ZwiftPlayBike withService(true), withoutService(false);
    withService.setGears(6);
    withoutService.setGears(6);
    expectOnlyTheNumber(withService, "6");
    expectOnlyTheNumber(withoutService, "6");

    set(QZSettings::gears_zwift_ratio, true);
    expectTeeth(withService, 38, 21);
    expectOnlyTheNumber(withoutService, "6");

    // this transport sends no gear command
    GearsTileTestAccess::setToputure(withService);
    expectOnlyTheNumber(withService, "6");
}

TEST_F(GearsTileTest, OffsetBikesShowTheNumber) {
    renphobike renpho(false, false);
    renpho.setGears(6);
    expectOnlyTheNumber(renpho, "6");
    set(QZSettings::gears_zwift_ratio, true);
    expectOnlyTheNumber(renpho, "6");
    set(QZSettings::gears_zwift_ratio, false);
    set(QZSettings::gears_gain, 0.5);
    expectOnlyTheNumber(renpho, "6");
    // without a limit of the gears a gain other than 1 shows a decimal, as before
    set(QZSettings::gears_max, 9999);
    expectOnlyTheNumber(renpho, "6.0");

    fakebike fake(false, false, false);
    fake.setGears(6);
    expectOnlyTheNumber(fake, "6");
}

TEST_F(GearsTileTest, TrixterUsesTheTableUnlessTheZwiftRatiosReplaceIt) {
    trixterxdreambike trixter(false, false, true);
    trixter.setGears(6);
    expectTeeth(trixter, 38, 21);
    set(QZSettings::gears_zwift_ratio, true);
    expectOnlyTheNumber(trixter, "6");
    set(QZSettings::gears_zwift_ratio, false);
    // the speed still comes from gear 6 of the table
    set(QZSettings::gears_offset, 2);
    expectOnlyTheNumber(trixter, "8");
}

TEST_F(GearsTileTest, TheTeethAreOfTheGearOfTheBikeNotOfZwift) {
    set(QZSettings::virtual_device_bluetooth, false);
    set(QZSettings::dircon_yes, false);
    set(QZSettings::zwift_gear_ui_aligned, true);
    wahookickrsnapbike kickr(false, false, 0, 1.0);
    kickr.setGears(3);
    auto *zwift = GearsTileTestAccess::attachZwift(kickr);
    // Zwift counts from 8: its gear 10 is two shifts up for the bike
    zwift->handleZwiftGear(QByteArray::fromHex("b09f01"));
    ASSERT_EQ(5, kickr.gears());
    expectTeeth(kickr, 38, 24);
    EXPECT_EQ(QStringLiteral("10"), tile.value());
    EXPECT_FALSE(tile.drive().contains(QStringLiteral("count")));

    // the number of the bike again: "of 12" is back
    set(QZSettings::zwift_gear_ui_aligned, false);
    expectTeeth(kickr, 38, 24);
    EXPECT_EQ(QStringLiteral("5"), tile.value());
    EXPECT_EQ(12, tile.drive().value(QStringLiteral("count")).toInt());

    // with the Zwift ratio the bike follows the number of Zwift up to the end of its table
    set(QZSettings::zwift_gear_ui_aligned, true);
    set(QZSettings::gears_zwift_ratio, true);
    zwift->handleZwiftGear(QByteArray::fromHex("98a402"));
    ASSERT_EQ(12, kickr.gears());
    expectTeeth(kickr, 38, 10);
    EXPECT_EQ(QStringLiteral("18"), tile.value());
    EXPECT_FALSE(tile.drive().contains(QStringLiteral("count")));
}

TEST_F(GearsTileTest, TheCustomTableShowsItsOffset) {
    set(QZSettings::gears_custom_table_enabled, true);
    set(QZSettings::gears_custom_table, QStringLiteral("5|1.5\n6|2.5"));
    wahookickrsnapbike kickr(false, false, 0, 1.0);
    renphobike renpho(false, false);
    for (bike *device : {static_cast<bike *>(&kickr), static_cast<bike *>(&renpho)}) {
        device->setGears(6);
        show(*device);
        EXPECT_EQ(QStringLiteral("6"), tile.value());
        EXPECT_EQ(homeform::tr("offset ") + QStringLiteral("2.5"), tile.secondLine());
        EXPECT_TRUE(tile.drive().isEmpty());
    }
}

TEST_F(GearsTileTest, TheRouvyGearingShowsItsRatio) {
    set(QZSettings::rouvy_compatibility, true);
    wahookickrsnapbike kickr(false, false, 0, 1.0);
    renphobike renpho(false, false);
    for (bike *device : {static_cast<bike *>(&kickr), static_cast<bike *>(&renpho)}) {
        device->setGears(6);
        show(*device);
        EXPECT_EQ(wheelCircumference::gearsInfo(6), tile.secondLine());
        EXPECT_FALSE(tile.secondLine().contains(QLatin1Char('/')));
        EXPECT_TRUE(tile.drive().isEmpty());
    }
    // before the first shift there is no ratio, and no 0/0 of a table the bike does not use
    renphobike still(false, false);
    expectOnlyTheNumber(still, "0");
}

// The tile only reads the bike: the commands of a shift are the same before and after it
TEST_F(GearsTileTest, TheKickrCommandsStayTheSame) {
    wahookickrsnapbike kickr(false, false, 0, 1.0);
    using Access = GearsTileTestAccess;
    kickr.setGears(3);
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(QList<QByteArray>{Access::gradeCommand(kickr, 2)}, Access::gradeCommands(kickr, 2));
        show(kickr);
    }
    EXPECT_TRUE(Access::initCommands(kickr).contains(Access::wheelCommand(kickr, 3)));

    set(QZSettings::wahoo_without_wheel_diameter, true);
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(QList<QByteArray>{Access::gradeCommand(kickr, 5)}, Access::gradeCommands(kickr, 2));
        show(kickr);
    }
    EXPECT_FALSE(Access::initCommands(kickr).contains(Access::wheelCommand(kickr, 3)));
    EXPECT_EQ(3, kickr.gears());
}

TEST_F(GearsTileTest, TheFtmsSlopeStaysTheSame) {
    ZwiftPlayBike bike(false);
    bike.setGears(2);
    // 0 % and two gears of 0.5 %
    const QByteArray flat = QByteArray::fromHex("11000000002122");
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(QByteArray::fromHex("11000064002122"), GearsTileTestAccess::slopeFrame(bike, flat));
        show(bike);
    }
    EXPECT_EQ(2, bike.gears());
}
