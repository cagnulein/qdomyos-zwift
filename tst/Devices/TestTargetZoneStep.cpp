#include <gtest/gtest.h>

#include <QString>

#include "devices/bike.h"

// T.Zone +/- steps 0.1 of the zone the tile shows. The tile shows the zone with one decimal (homeform::update(),
// requestedZone), and 1% of FTP is about 0.02 of Z1 and 0.05-0.07 of Z2-Z5, so with a 1% step the shown zone
// often did not move on a press.

namespace {
const double kFtp = 200;

// the text the tile shows for a target, without the "Z"
QString shown(int watts, double ftp = kFtp) {
    return QString::number(bike::targetZoneTileValue(watts, ftp), 'f', 1);
}
} // namespace

TEST(TargetZoneStep, TileScaleMatchesTheZoneStarts) {
    // homeform::update(): zone N starts at 0, 56, 76, 91, 106, 121, 151% of FTP, 151% and above is a flat Z7
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(0, kFtp), 1.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(112, kFtp), 2.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(152, kFtp), 3.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(182, kFtp), 4.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(212, kFtp), 5.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(242, kFtp), 6.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(302, kFtp), 7.0);
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(400, kFtp), 7.0);
    // inside a zone: Z2 runs over 20% of FTP, 60% is 0.2 into it
    EXPECT_DOUBLE_EQ(bike::targetZoneTileValue(120, kFtp), 2.2);
}

TEST(TargetZoneStep, PlusInZ1MovesTheShownZone) {
    // 15 November ride: 29 W ridden showed Z1.3, and 1% of FTP (2 W) left it there for 5-6 presses
    EXPECT_EQ(shown(29), "1.3");
    EXPECT_EQ(bike::targetZoneStepWatts(29, kFtp, 1), 45);
    EXPECT_EQ(shown(45), "1.4");
    EXPECT_EQ(bike::targetZoneStepWatts(45, kFtp, 1), 56);
    EXPECT_EQ(shown(56), "1.5");
}

TEST(TargetZoneStep, StepFollowsTheZoneWidth) {
    // Z2 is 20% of FTP wide: 0.1 is 4 W at FTP 200
    EXPECT_EQ(bike::targetZoneStepWatts(120, kFtp, 1), 124);
    EXPECT_EQ(bike::targetZoneStepWatts(124, kFtp, -1), 120);
    // Z4 is 15% wide: 3 W
    EXPECT_EQ(bike::targetZoneStepWatts(190, kFtp, 1), 194);
    // Z6 is 30% wide: 6 W
    EXPECT_EQ(bike::targetZoneStepWatts(260, kFtp, 1), 266);
}

TEST(TargetZoneStep, Z7IsFlat) {
    // from 151% the tile shows Z7.0 whatever the power: a press is 1% of FTP both ways, as before
    EXPECT_EQ(bike::targetZoneStepWatts(320, kFtp, 1), 322);
    EXPECT_EQ(bike::targetZoneStepWatts(320, kFtp, -1), 318);
    // "-" from a sprint does not drop to Z6.9 at once
    EXPECT_EQ(bike::targetZoneStepWatts(400, kFtp, -1), 398);
    // 302 W is 151%: the next "-" leaves the flat part
    EXPECT_EQ(bike::targetZoneStepWatts(302, kFtp, -1), 300);
    // 150% already shows Z7.0 (6.97 rounded): up is 1% of FTP, down is the grid, Z6.9
    EXPECT_EQ(shown(300), "7.0");
    EXPECT_EQ(bike::targetZoneStepWatts(300, kFtp, 1), 302);
    EXPECT_EQ(bike::targetZoneStepWatts(300, kFtp, -1), 296);
    EXPECT_EQ(shown(296), "6.9");
}

TEST(TargetZoneStep, MinusStopsAt1W) {
    // as T.Power(W): the tile loop needs a target above 0
    EXPECT_EQ(bike::targetZoneStepWatts(45, kFtp, -1), 34);
    EXPECT_EQ(bike::targetZoneStepWatts(5, kFtp, -1), 1);
    // homeform::Minus() returns when the target does not change
    EXPECT_EQ(bike::targetZoneStepWatts(1, kFtp, -1), 1);
}

TEST(TargetZoneStep, SmallFtpStillMovesTheTarget) {
    // FTP 20: 0.1 of Z2 is 0.4 W, rounding would land on the same watts
    EXPECT_EQ(bike::targetZoneStepWatts(12, 20, 1), 13);
    EXPECT_EQ(bike::targetZoneStepWatts(12, 20, -1), 11);
}

TEST(TargetZoneStep, EveryPressUpMovesTheShownZoneBy01) {
    int watts = 40;
    while (shown(watts) != "7.0") {
        const double before = shown(watts).toDouble();
        const int next = bike::targetZoneStepWatts(watts, kFtp, 1);
        ASSERT_GT(next, watts);
        EXPECT_EQ(shown(next), QString::number(before + 0.1, 'f', 1)) << "from " << watts << " W";
        watts = next;
    }
}

TEST(TargetZoneStep, EveryPressDownMovesTheShownZoneBy01) {
    // from the top of the grid: 150% of FTP shows Z7.0, below it every zone value has its own watts
    int watts = 300;
    while (shown(watts) != "1.0") {
        const double before = shown(watts).toDouble();
        const int next = bike::targetZoneStepWatts(watts, kFtp, -1);
        ASSERT_LT(next, watts);
        EXPECT_EQ(shown(next), QString::number(before - 0.1, 'f', 1)) << "from " << watts << " W";
        watts = next;
    }
}
