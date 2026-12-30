#include <gtest/gtest.h>

#include "devices/bike.h"

// Issue 5316: the T.Power(W) tile keeps re-sending its target every second while an app
// (Zwift over FTMS BLE or DIRCON) is driving the same bike in slope mode. QZ keeps that
// override, but warns the rider once.

TEST(TargetPowerOverride, WarnsWhenAppDrivesSlope) {
    const qint64 now = 100000;
    EXPECT_TRUE(bike::targetPowerOverridesExternalApp(now - 500, now, false, true));
    EXPECT_TRUE(bike::targetPowerOverridesExternalApp(now - 2000, now, false, true));
}

TEST(TargetPowerOverride, SilentWhenAppSendsItsOwnTargetPower) {
    const qint64 now = 100000;
    EXPECT_FALSE(bike::targetPowerOverridesExternalApp(now - 500, now, true, true));
}

TEST(TargetPowerOverride, SilentWithoutApp) {
    const qint64 now = 100000;
    EXPECT_FALSE(bike::targetPowerOverridesExternalApp(0, now, false, true));
    EXPECT_FALSE(bike::targetPowerOverridesExternalApp(now - 2001, now, false, true));
}

TEST(TargetPowerOverride, SilentWithAutoResistanceOff) {
    // changePower() and the app's slope are both ignored, so nothing overrides anything
    const qint64 now = 100000;
    EXPECT_FALSE(bike::targetPowerOverridesExternalApp(now - 500, now, false, false));
}

// ThinkRider captures, Dec 29 and 30: sparse ERG -> SIM frames. The source
// is known from the application's gear packet even when the last load is old.
TEST(ExternalGearSource, CapturedErgToSimGapsDoNotJogPower) {
    const qint64 base = 100000;
    // Dec 30: ERG target 97 W; six gear events after the two-second cutoff.
    const qint64 secondRide[] = {2415, 2717, 3119, 3521, 3822, 4225};
    for (qint64 gap : secondRide) {
        EXPECT_FALSE(bike::shouldTranslateGearToPower(true, base, base + gap, true, 97));
        EXPECT_TRUE(bike::shouldTranslateGearToPower(false, base, base + gap, true, 97));
    }
    // Dec 29: last ERG target 167 W, gap 5230 ms; first four shifts were
    // within 2 s, nine subsequent shifts were rejected. Test the boundary.
    EXPECT_FALSE(bike::shouldTranslateGearToPower(true, base, base + 1310, true, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(true, base, base + 2116, true, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(true, base, base + 4882, true, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(true, base, base + 5230, true, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(true, 0, base, true, 167));
}

TEST(ExternalGearSource, LocalStandaloneErgAndRecentExternalLoadUnchanged) {
    const qint64 now = 100000;
    EXPECT_TRUE(bike::shouldTranslateGearToPower(false, 0, now, true, 167));
    EXPECT_TRUE(bike::shouldTranslateGearToPower(false, now - 2001, now, true, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(false, now - 2000, now, true, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(false, 0, now, false, 167));
    EXPECT_FALSE(bike::shouldTranslateGearToPower(false, 0, now, true, 0));
}
