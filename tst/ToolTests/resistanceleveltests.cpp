#include <gtest/gtest.h>

#include <QSettings>

#include "Tools/testsettings.h"
#include "devices/domyosbike/domyosbike.h"
#include "devices/echelonconnectsport/echelonconnectsport.h"
#include "devices/echelonrower/echelonrower.h"
#include "devices/fakebike/fakebike.h"
#include "devices/fitplusbike/fitplusbike.h"
#include "devices/fitplusrower/fitplusrower.h"
#include "devices/fitshowrower/fitshowrower.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/kettlerc12bike/kettlerc12bike.h"
#include "devices/renphobike/renphobike.h"
#include "homeform.h"

// The drawing of the Resistance tile: only with a limit that the driver knows
class ResistanceLevelTest : public ::testing::Test {
  protected:
    TestSettings testSettings{QStringLiteral("QZTests"), QStringLiteral("ResistanceLevel")};
    void SetUp() override {
        testSettings.activate();
        testSettings.qsettings.clear();
    }
    void TearDown() override { testSettings.qsettings.clear(); }
};

// What the machines below report, there is none in the tests
template <class Driver> class Reporting : public Driver {
  public:
    using Driver::Driver;
    using Driver::Resistance;
};
class ResistanceTileTestAccess {
  public:
    static void setModel(ftmsbike &bike, int limit, bool reports) {
        bike.max_resistance = limit;
        bike.native_resistance_received = reports;
    }
};

static int number(bluetoothdevice &device, const char *key, bool asked = false) {
    return homeform::resistanceLevel(&device, asked).value(QString::fromLatin1(key), -1).toInt();
}

TEST_F(ResistanceLevelTest, NoDrawingWhenNobodyKnowsTheLimit) {
    fakebike bike(false, false, false);
    EXPECT_EQ(100, bike.maxResistance());
    EXPECT_EQ(0, bike.resistanceLimit());
    EXPECT_TRUE(homeform::resistanceLevel(&bike, false).isEmpty());
    // its limit is in watts
    kettlerc12bike kettler(false, false, false, 4, 1.0);
    EXPECT_EQ(250, kettler.maxResistance());
    EXPECT_TRUE(homeform::resistanceLevel(&kettler, false).isEmpty());
    fitshowrower rower(false, false);
    EXPECT_TRUE(homeform::resistanceLevel(&rower, false).isEmpty());
}

TEST_F(ResistanceLevelTest, TheLevelsOfTheMachine) {
    Reporting<echelonconnectsport> echelon(false, false, 4, 1.0);
    echelon.Resistance = 11.6;
    EXPECT_EQ(32, number(echelon, "limit"));
    EXPECT_EQ(12, number(echelon, "now"));
    domyosbike domyos;
    EXPECT_EQ(15, number(domyos, "limit"));
}

TEST_F(ResistanceLevelTest, AnFtmsBikeOfAKnownModelThatReportsItsLevel) {
    ftmsbike bike(false, false, 4, 1.0);
    EXPECT_EQ(0, bike.resistanceLimit());
    // the level would be an estimate from the power
    ResistanceTileTestAccess::setModel(bike, 24, false);
    EXPECT_EQ(0, bike.resistanceLimit());
    ResistanceTileTestAccess::setModel(bike, 24, true);
    EXPECT_EQ(24, bike.resistanceLimit());
    // the model is not known
    ResistanceTileTestAccess::setModel(bike, 100, true);
    EXPECT_EQ(0, bike.resistanceLimit());
}

TEST_F(ResistanceLevelTest, RenphoWithTheDoubleResistanceGoesOverItsLimit) {
    renphobike bike(false, false);
    EXPECT_EQ(80, bike.resistanceLimit());
    QSettings settings;
    settings.setValue(QZSettings::renpho_bike_double_resistance, true);
    EXPECT_EQ(0, bike.resistanceLimit());
}

TEST_F(ResistanceLevelTest, NoDrawingOverTheLimit) {
    Reporting<echelonconnectsport> bike(false, false, 4, 1.0);
    bike.Resistance = 32;
    EXPECT_EQ(32, number(bike, "now"));
    bike.Resistance = 33;
    EXPECT_TRUE(homeform::resistanceLevel(&bike, false).isEmpty());
    // it does not come back with the next level: the buttons would move each time
    bike.Resistance = 31;
    EXPECT_TRUE(homeform::resistanceLevel(&bike, false).isEmpty());
}

TEST_F(ResistanceLevelTest, TheTargetOfTheWorkout) {
    Reporting<echelonconnectsport> bike(false, false, 4, 1.0);
    bike.Resistance = 12;
    EXPECT_EQ(-1, number(bike, "target", true));
    bike.changeResistance(19);
    EXPECT_EQ(19, number(bike, "target", true));
    // the + button or the app: no workout asks for it
    EXPECT_EQ(-1, number(bike, "target", false));
    bike.Resistance = 19;
    EXPECT_EQ(-1, number(bike, "target", true));
    // not a level of this bike
    bike.changeResistance(40);
    EXPECT_EQ(-1, number(bike, "target", true));
}

TEST_F(ResistanceLevelTest, TheTargetIsForTheRiderWithAutoResistanceOffToo) {
    Reporting<echelonrower> rower(false, false, 4, 1.0);
    rower.setAutoResistance(false);
    rower.Resistance = 10;
    rower.changeResistance(14);
    EXPECT_EQ(32, number(rower, "limit", true));
    EXPECT_EQ(14, number(rower, "target", true));
}

TEST_F(ResistanceLevelTest, ALimitThatIsOnlyADefaultIsNotShown) {
    fitplusrower rower(false, false, 4, 1.0);
    EXPECT_EQ(24, rower.maxResistance());
    EXPECT_EQ(0, rower.resistanceLimit());
    fitplusbike bike(false, false, 4, 1.0);
    EXPECT_EQ(24, bike.maxResistance());
    EXPECT_EQ(0, bike.resistanceLimit());
}

TEST(ResistanceTileTest, AnythingButTheArcAndTheBarIsTheSteps) {
    EXPECT_EQ(QStringLiteral("arc"), homeform::resistanceDrawing(QStringLiteral(" Arc ")));
    EXPECT_EQ(QStringLiteral("bar"), homeform::resistanceDrawing(QStringLiteral("bar")));
    for (const char *setting : {"steps", "", "cassette"})
        EXPECT_EQ(QStringLiteral("steps"), homeform::resistanceDrawing(QString::fromLatin1(setting))) << setting;
}

TEST(ResistanceTileTest, TheTileTellsOnlyOfAChange) {
    DataObject tile(QString(), QString(), QStringLiteral("0"), true, QStringLiteral("resistance"), 48, 16);
    int changes = 0;
    QObject::connect(&tile, &DataObject::levelChanged, [&] { ++changes; });
    const QVariantMap level{{QStringLiteral("now"), 12}, {QStringLiteral("limit"), 32}};
    // every second the tile is updated again
    tile.setLevel(level);
    tile.setLevel(level);
    EXPECT_EQ(1, changes);
    // another machine, its limit is not known: the drawing goes
    tile.setLevel(QVariantMap());
    EXPECT_EQ(2, changes);
    EXPECT_TRUE(tile.property("level").toMap().isEmpty());
}
