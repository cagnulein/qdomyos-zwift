#include <gtest/gtest.h>

#include <limits>

#include "trainprogram.h"
#include "Tools/testsettings.h"

// Effective heart-rate target: step, runtime state of the workout and settings (PR 5119 review).

namespace {
const double kZoneLimits[4] = {70.0, 80.0, 90.0, 100.0};
const double kMaxHeartRate = 190.0;
const double kRecoveryZoneLimit = 60.0; // trainprogram_pid_hr_recovery_zone_limit default

heartRateTargetInput freeRide(const QString &zone, int min = 0, int max = 0) {
    heartRateTargetInput in;
    in.settingsZone = zone;
    in.settingsMin = min;
    in.settingsMax = max;
    return in;
}

heartRateTargetInput workoutStep(int stepZone, int stepMin = -1, int stepMax = -1) {
    heartRateTargetInput in;
    in.programActive = true;
    in.stepZone = stepZone;
    in.stepMin = stepMin;
    in.stepMax = stepMax;
    return in;
}

trainrow zoneRow(int zone) {
    trainrow row;
    row.duration = QTime(0, 1, 0);
    row.zoneHR = zone;
    return row;
}

trainrow rangeRow(int min, int max) {
    trainrow row;
    row.duration = QTime(0, 1, 0);
    row.HRmin = min;
    row.HRmax = max;
    return row;
}

trainrow rampSegment(int zone, int elapsedSeconds) {
    trainrow row = zoneRow(zone);
    row.duration = QTime(0, 0, 1);
    row.rampDuration = QTime(0, 0, 30);
    row.rampElapsed = QTime(0, 0, 0).addSecs(elapsedSeconds);
    return row;
}
} // namespace

// 1. Existing settings without the new tile keep their meaning.
TEST(HeartRateTarget, FreeRideZoneSettingIsZoneTarget) {
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(freeRide(QStringLiteral("3"), 120, 140));
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 3);
    EXPECT_FALSE(t.fromTrainProgram);
}

TEST(HeartRateTarget, FreeRideDisabledZoneWithMinMaxIsBpmTarget) {
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(freeRide(QStringLiteral("Disabled"), 120, 140));
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 120);
    EXPECT_EQ(t.max, 140);
}

TEST(HeartRateTarget, FreeRideWithoutHrSettingsHasNoTarget) {
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(freeRide(QStringLiteral("Disabled"))).kind, heartRateTarget::None);
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(freeRide(QStringLiteral("Disabled"), 120, 0)).kind,
              heartRateTarget::None);
}

// 2. Zone and BPM targets: the step's own target wins over the settings.
TEST(HeartRateTarget, StepZoneWinsOverSettingsRange) {
    heartRateTargetInput in = workoutStep(4);
    in.settingsZone = QStringLiteral("Disabled");
    in.settingsMin = 120;
    in.settingsMax = 140;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 4);
    EXPECT_TRUE(t.fromTrainProgram);
}

TEST(HeartRateTarget, StepRangeWinsOverSettingsZone) {
    heartRateTargetInput in = workoutStep(-1, 130, 145);
    in.settingsZone = QStringLiteral("2");
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 130);
    EXPECT_EQ(t.max, 145);
    EXPECT_TRUE(t.fromTrainProgram);
}

TEST(HeartRateTarget, StepZoneWinsOverStepRange) {
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(workoutStep(2, 130, 145));
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 2);
}

TEST(HeartRateTarget, StepZoneZeroTurnsHrControlOffForTheStep) {
    heartRateTargetInput in = workoutStep(0);
    in.settingsZone = QStringLiteral("3");
    in.settingsMin = 120;
    in.settingsMax = 140;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Off);
    EXPECT_TRUE(t.fromTrainProgram);
}

// 3. Switching tiles and turning HR control off: the last manual change wins.
TEST(HeartRateTarget, StepOverrideWinsOverStepTarget) {
    heartRateTargetInput in = workoutStep(3);
    in.hasStepOverride = true;
    in.stepOverride.kind = heartRateTarget::Range;
    in.stepOverride.min = 141;
    in.stepOverride.max = 161;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 141);
    EXPECT_EQ(t.max, 161);
    EXPECT_TRUE(t.fromTrainProgram);
}

TEST(HeartRateTarget, StepOverrideOffTurnsOnlyThisStepOff) {
    heartRateTargetInput in = workoutStep(1);
    in.hasStepOverride = true;
    in.stepOverride.kind = heartRateTarget::Off;
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::Off);

    in.hasStepOverride = false; // the next logical step has no override
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::Zone);
}

TEST(HeartRateTarget, OverrideKeepsStepLimitsOnlyForAStepTarget) {
    heartRateTargetInput in = workoutStep(-1);
    in.settingsZone = QStringLiteral("2");
    in.hasStepOverride = true;
    in.stepOverride.kind = heartRateTarget::Zone;
    in.stepOverride.zone = 3;
    heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_TRUE(t.manual);
    EXPECT_FALSE(t.fromTrainProgram); // the step has no HR target: its limits did not apply before either

    in.stepZone = 2;
    t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_TRUE(t.manual);
    EXPECT_TRUE(t.fromTrainProgram);
}

TEST(HeartRateTarget, ZoneTileStepsTheZoneAndTurnsOffBelowZoneOne) {
    heartRateTarget current;
    current.kind = heartRateTarget::Zone;
    current.zone = 2;
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, true, -1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Zone);
    EXPECT_EQ(next.zone, 1);

    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(next, true, -1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Off);
    EXPECT_FALSE(trainprogram::adjustedHeartRateTarget(next, true, -1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));

    const heartRateTarget back = trainprogram::resumedHeartRateTarget(next);
    EXPECT_EQ(back.kind, heartRateTarget::Zone);
    EXPECT_EQ(back.zone, 1);

    current.zone = 5;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, true, 1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.zone, 5);
}

TEST(HeartRateTarget, ZoneTileOnBpmTargetUsesTheZoneOfItsMiddle) {
    heartRateTarget current;
    current.kind = heartRateTarget::Range;
    current.min = 140;
    current.max = 160; // middle 150: zone 2
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, true, 1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Zone);
    EXPECT_EQ(next.zone, 3);

    current.min = 100;
    current.max = 120; // zone 1: "-" turns off, "+" brings the same BPM range back
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, true, -1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Off);
    const heartRateTarget back = trainprogram::resumedHeartRateTarget(next);
    EXPECT_EQ(back.kind, heartRateTarget::Range);
    EXPECT_EQ(back.min, 100);
    EXPECT_EQ(back.max, 120);
}

TEST(HeartRateTarget, TargetTileShiftsTheRangeInBpm) {
    heartRateTarget current;
    current.kind = heartRateTarget::Zone;
    current.zone = 3; // 152-170
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, 1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Range);
    EXPECT_EQ(next.min, 153);
    EXPECT_EQ(next.max, 171);
    EXPECT_EQ(next.zone, 0);

    current.kind = heartRateTarget::Range;
    current.min = 1;
    current.max = 2;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, -1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.min, 1);
    EXPECT_EQ(next.max, 1);
}

// Zone 1 turned into a BPM range by the Target HR tile starts at the recovery limit, not at 1 BPM (PR 6169 review).
TEST(HeartRateTarget, TargetTileOnZoneOneStartsAtTheRecoveryLimit) {
    const double maxHeartRate = 188.0; // zone 1: 1-131, recovery 60%: 113
    heartRateTarget current;
    current.kind = heartRateTarget::Zone;
    current.zone = 1;
    heartRateTarget next;
    ASSERT_TRUE(
        trainprogram::adjustedHeartRateTarget(current, false, 1, maxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Range);
    EXPECT_EQ(next.zone, 0);
    EXPECT_EQ(next.min, 114);
    EXPECT_EQ(next.max, 132);

    ASSERT_TRUE(
        trainprogram::adjustedHeartRateTarget(current, false, -1, maxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Range);
    EXPECT_EQ(next.min, 112);
    EXPECT_EQ(next.max, 130);

    // Once a BPM range, the next presses only shift it.
    ASSERT_TRUE(
        trainprogram::adjustedHeartRateTarget(next, false, 1, maxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.min, 113);
    EXPECT_EQ(next.max, 131);

    // Other zones do not use the recovery limit.
    current.zone = 2; // 132-149
    ASSERT_TRUE(
        trainprogram::adjustedHeartRateTarget(current, false, 1, maxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.min, 133);
    EXPECT_EQ(next.max, 150);
}

TEST(HeartRateTarget, TargetTileOnZoneOneWithCustomLimitsKeepsAValidRange) {
    const double maxHeartRate = 188.0;
    heartRateTarget zone1;
    zone1.kind = heartRateTarget::Zone;
    zone1.zone = 1;
    heartRateTarget next;
    const auto plus = [&](double recovery, const double zoneLimits[4]) {
        next = heartRateTarget();
        return trainprogram::adjustedHeartRateTarget(zone1, false, 1, maxHeartRate, zoneLimits, recovery, next);
    };

    ASSERT_TRUE(plus(50.0, kZoneLimits)); // 94
    EXPECT_EQ(next.min, 95);
    EXPECT_EQ(next.max, 132);

    // At or above the top of zone 1: capped 1% below it, as the PID loop does (69% = 130).
    ASSERT_TRUE(plus(70.0, kZoneLimits));
    EXPECT_EQ(next.min, 131);
    EXPECT_EQ(next.max, 132);
    ASSERT_TRUE(plus(95.0, kZoneLimits));
    EXPECT_EQ(next.min, 131);
    EXPECT_EQ(next.max, 132);
    EXPECT_LE(next.min, next.max);

    // Zero, negative or not a number: zone 1 from 1 BPM, as before.
    for (double recovery : {0.0, -10.0, std::numeric_limits<double>::quiet_NaN()}) {
        ASSERT_TRUE(plus(recovery, kZoneLimits));
        EXPECT_EQ(next.min, 2);
        EXPECT_EQ(next.max, 132);
    }

    // A custom zone 1 limit: the recovery limit follows it.
    const double lowZone1[4] = {65.0, 80.0, 90.0, 100.0}; // zone 1: 1-121
    ASSERT_TRUE(plus(60.0, lowZone1));
    EXPECT_EQ(next.min, 114);
    EXPECT_EQ(next.max, 122);
    ASSERT_TRUE(plus(64.5, lowZone1)); // capped at 64%: 120
    EXPECT_EQ(next.min, 121);
    EXPECT_EQ(next.max, 122);

    // A zone 1 limit of 1% or less leaves nothing to cap to: zone 1 stays as it is.
    const double tinyZone1[4] = {1.0, 80.0, 90.0, 100.0};
    ASSERT_TRUE(plus(60.0, tinyZone1));
    EXPECT_LE(next.min, next.max);
    EXPECT_EQ(next.min, 2);
}

// The zone-only path ignores the recovery limit: the PID HR Zone tile (zoneTile = true) does not depend on the
// Target HR tile, so this is also the path when Target HR is disabled.
TEST(HeartRateTarget, ZoneOnlyPathIgnoresTheRecoveryLimit) {
    const double maxHeartRate = 188.0;
    heartRateTarget zone1;
    zone1.kind = heartRateTarget::Zone;
    zone1.zone = 1;
    for (double recovery : {0.0, kRecoveryZoneLimit, 69.0}) {
        heartRateTarget next;
        ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(zone1, true, 1, maxHeartRate, kZoneLimits, recovery, next));
        EXPECT_EQ(next.kind, heartRateTarget::Zone);
        EXPECT_EQ(next.zone, 2);
        EXPECT_EQ(next.min, 0);
        EXPECT_EQ(next.max, 0);
        ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(zone1, true, -1, maxHeartRate, kZoneLimits, recovery, next));
        EXPECT_EQ(next.kind, heartRateTarget::Off);
        EXPECT_EQ(trainprogram::resumedHeartRateTarget(next).zone, 1);
    }

    // Zone 1 as a zone: same target and the same range shown in zone mode.
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(freeRide(QStringLiteral("1"), 120, 140));
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 1);
    int min = 0;
    int max = 0;
    ASSERT_TRUE(trainprogram::heartRateZoneRange(1, maxHeartRate, kZoneLimits, min, max));
    EXPECT_EQ(min, 1);
    EXPECT_EQ(max, 131);
    EXPECT_EQ(trainprogram::heartRateZoneForBpm(100, maxHeartRate, kZoneLimits), 1);
    EXPECT_EQ(trainprogram::heartRateZoneForBpm(131, maxHeartRate, kZoneLimits), 1);
    EXPECT_EQ(trainprogram::heartRateZoneForBpm(132, maxHeartRate, kZoneLimits), 2);
}

// Target HR range (BPM) setting: the Target HR tile puts the lower bound that far below the target (PR 6169 review,
// issue 5115). Zones at HR max 190: 1 = 1-132 (recovery 60%: 114), 2 = 133-151, 3 = 152-170.
TEST(HeartRateTarget, TargetHrRangeSetsTheLowerBoundBelowTheTarget) {
    const int width = 5;
    heartRateTarget current;
    current.kind = heartRateTarget::Range;
    current.min = 123;
    current.max = 128;
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.kind, heartRateTarget::Range);
    EXPECT_EQ(next.min, 124);
    EXPECT_EQ(next.max, 129);
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.min, 122);
    EXPECT_EQ(next.max, 127);

    // A wider BPM range (set in the settings or in a workout row) is narrowed on the first press.
    current.min = 100;
    current.max = 140;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.min, 136);
    EXPECT_EQ(next.max, 141);

    // From a zone: the top of the zone is the target.
    current = heartRateTarget();
    current.kind = heartRateTarget::Zone;
    current.zone = 3;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.kind, heartRateTarget::Range);
    EXPECT_EQ(next.zone, 0);
    EXPECT_EQ(next.min, 166);
    EXPECT_EQ(next.max, 171);
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.min, 164);
    EXPECT_EQ(next.max, 169);
}

// Rafael's case: a 5 BPM range, then the PID HR Zone tile, then the Target HR tile again keeps the 5 BPM width.
TEST(HeartRateTarget, TargetHrRangeIsKeptAfterSwitchingZonesAndBack) {
    const int width = 5;
    heartRateTarget target;
    target.kind = heartRateTarget::Range;
    target.min = 123;
    target.max = 128; // zone 1 by its middle

    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(target, true, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, target, width));
    EXPECT_EQ(target.kind, heartRateTarget::Zone);
    EXPECT_EQ(target.zone, 2);
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(target, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, target, width));
    EXPECT_EQ(target.kind, heartRateTarget::Range);
    EXPECT_EQ(target.min, 147);
    EXPECT_EQ(target.max, 152);

    // Back down a zone (middle 149: zone 2 -> zone 1) and to BPM again: zone 1 as well.
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(target, true, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, target, width));
    EXPECT_EQ(target.kind, heartRateTarget::Zone);
    EXPECT_EQ(target.zone, 1);
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(target, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.min, 128); // the width replaces the recovery limit (114)
    EXPECT_EQ(next.max, 133);
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(target, false, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.min, 126);
    EXPECT_EQ(next.max, 131);

    // Down to Off and back: the zone tile and Off/resume do not use the width.
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(target, true, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, width));
    EXPECT_EQ(next.kind, heartRateTarget::Off);
    EXPECT_FALSE(trainprogram::adjustedHeartRateTarget(next, false, 1, kMaxHeartRate, kZoneLimits,
                                                       kRecoveryZoneLimit, next, width));
    const heartRateTarget back = trainprogram::resumedHeartRateTarget(next);
    EXPECT_EQ(back.kind, heartRateTarget::Zone);
    EXPECT_EQ(back.zone, 1);
}

// 0 (the default) and invalid negative widths keep the previous ranges on every path.
TEST(HeartRateTarget, TargetHrRangeZeroKeepsThePreviousRanges) {
    heartRateTarget zone1;
    zone1.kind = heartRateTarget::Zone;
    zone1.zone = 1;
    heartRateTarget zone3 = zone1;
    zone3.zone = 3;
    heartRateTarget range;
    range.kind = heartRateTarget::Range;
    range.min = 123;
    range.max = 128;

    for (const heartRateTarget &current : {zone1, zone3, range}) {
        for (bool zoneTile : {false, true}) {
            for (int delta : {-1, 1}) {
                heartRateTarget before;
                ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, zoneTile, delta, kMaxHeartRate,
                                                                  kZoneLimits, kRecoveryZoneLimit, before));
                for (int width : {0, -5}) {
                    heartRateTarget after;
                    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, zoneTile, delta, kMaxHeartRate,
                                                                      kZoneLimits, kRecoveryZoneLimit, after, width));
                    EXPECT_EQ(after.kind, before.kind);
                    EXPECT_EQ(after.zone, before.zone);
                    EXPECT_EQ(after.min, before.min);
                    EXPECT_EQ(after.max, before.max);
                }
            }
        }
    }

    // Zone 1 still starts at the recovery limit with 0.
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(zone1, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, 0));
    EXPECT_EQ(next.min, 115);
    EXPECT_EQ(next.max, 133);
}

// The zone tile ignores the width: zone changes, Off below zone 1, zone limits.
TEST(HeartRateTarget, TargetHrRangeDoesNotChangeTheZoneTile) {
    heartRateTarget zone2;
    zone2.kind = heartRateTarget::Zone;
    zone2.zone = 2;
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(zone2, true, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, 5));
    EXPECT_EQ(next.kind, heartRateTarget::Zone);
    EXPECT_EQ(next.zone, 3);
    EXPECT_EQ(next.min, 0);
    EXPECT_EQ(next.max, 0);
    int min = 0;
    int max = 0;
    ASSERT_TRUE(trainprogram::heartRateZoneRange(3, kMaxHeartRate, kZoneLimits, min, max));
    EXPECT_EQ(min, 152);
    EXPECT_EQ(max, 170);
}

// The lower bound stays a valid BPM: at least 1 and never above the target.
TEST(HeartRateTarget, TargetHrRangeClampsTheLowerBound) {
    heartRateTarget current;
    current.kind = heartRateTarget::Range;
    current.min = 2;
    current.max = 3;
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, 5));
    EXPECT_EQ(next.min, 1);
    EXPECT_EQ(next.max, 2);

    current.min = 1;
    current.max = 1;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, -1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, 5));
    EXPECT_EQ(next.min, 1);
    EXPECT_EQ(next.max, 1);

    current.min = 5;
    current.max = 10;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, 100));
    EXPECT_EQ(next.min, 1);
    EXPECT_EQ(next.max, 11);
    EXPECT_LE(next.min, next.max);
}

// PID HR speed step (km/h) setting of the treadmill PID HR loop: finite, from 0.1 to 1 km/h; else 0.2.
TEST(HeartRateTarget, PidHrSpeedStepUsesValidSettingOrTheDefault) {
    EXPECT_DOUBLE_EQ(trainprogram::pidHrSpeedStep(0.2), 0.2);
    EXPECT_DOUBLE_EQ(trainprogram::pidHrSpeedStep(0.3), 0.3);
    EXPECT_DOUBLE_EQ(trainprogram::pidHrSpeedStep(0.1), 0.1);
    EXPECT_DOUBLE_EQ(trainprogram::pidHrSpeedStep(1.0), 1.0);
    for (double invalid : {0.0, 0.05, -0.3, 1.01, 5.0, std::numeric_limits<double>::quiet_NaN(),
                           std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
        EXPECT_DOUBLE_EQ(trainprogram::pidHrSpeedStep(invalid), 0.2) << invalid;
    }
}

TEST(HeartRateTarget, WithoutTargetOnlyPlusOnTheZoneTileStartsOne) {
    const heartRateTarget none;
    heartRateTarget next;
    EXPECT_FALSE(trainprogram::adjustedHeartRateTarget(none, false, 1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_FALSE(trainprogram::adjustedHeartRateTarget(none, true, -1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(none, true, 1, kMaxHeartRate, kZoneLimits, kRecoveryZoneLimit, next));
    EXPECT_EQ(next.kind, heartRateTarget::Zone);
    EXPECT_EQ(next.zone, 1);
    EXPECT_EQ(trainprogram::resumedHeartRateTarget(heartRateTarget()).zone, 1);
}

TEST(HeartRateTarget, FreeRideOffWinsOverZoneAndRangeSettings) {
    heartRateTargetInput in = freeRide(QStringLiteral("2"), 120, 140);
    in.settingsOff = true;
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::Off);

    in.settingsOff = false; // "+" or a change on the settings page restores the saved target
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 2);
}

TEST(HeartRateTarget, FreeRideOffDoesNotTurnOffAStepWithItsOwnTarget) {
    heartRateTargetInput in = workoutStep(3);
    in.settingsOff = true;
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::Zone);
}

// 4. Mixed steps and steps without an HR target.
TEST(HeartRateTarget, StepWithoutTargetInheritsEarlierZone) {
    heartRateTargetInput in = workoutStep(-1);
    in.inheritedZone = 3;
    in.settingsZone = QStringLiteral("1");
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 3);
    EXPECT_FALSE(t.fromTrainProgram);
}

TEST(HeartRateTarget, InheritedZoneZeroKeepsGlobalMinMax) {
    heartRateTargetInput in = workoutStep(-1);
    in.inheritedZone = 0;
    in.settingsZone = QStringLiteral("2");
    in.settingsMin = 120;
    in.settingsMax = 140;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 120);
    EXPECT_EQ(t.max, 140);

    in.settingsMin = 0; // no global min/max: HR control stays off
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::None);
}

TEST(HeartRateTarget, StepWithoutTargetBeforeAnyZoneUsesSettings) {
    heartRateTargetInput in = workoutStep(-1);
    in.settingsZone = QStringLiteral("2");
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 2);
    EXPECT_FALSE(t.fromTrainProgram);
}

TEST(HeartRateTarget, InheritedZoneComesFromTheLastEarlierZoneStep) {
    const QList<trainrow> rows = {zoneRow(3), trainrow(), rangeRow(120, 140), trainrow(), zoneRow(0), trainrow(),
                                  zoneRow(4)};
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(rows, 0), -1);
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(rows, 1), 3);
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(rows, 3), 3); // hrmin/hrmax do not change the inherited zone
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(rows, 5), 0);
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(rows, 6), 0); // a later step is not inherited
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(rows, 100), 4);
}

// 5. Pause, Stop -> Start and an empty program: no running program means the settings.
TEST(HeartRateTarget, InactiveProgramIgnoresStepAndOverride) {
    heartRateTargetInput in = workoutStep(5, 150, 160);
    in.inheritedZone = 4;
    in.hasStepOverride = true;
    in.stepOverride.kind = heartRateTarget::Off;
    in.programActive = false;
    in.settingsZone = QStringLiteral("2");
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 2);
    EXPECT_FALSE(t.fromTrainProgram);
}

TEST(HeartRateTarget, StepOverrideNeedsARunningProgramAndRestartDropsIt) {
    // Own empty settings: the trainprogram constructor reads them (zwift_username).
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("HeartRateTarget")};
    settings.activate();
    settings.qsettings.clear();

    heartRateTarget off;
    off.kind = heartRateTarget::Off;
    heartRateTarget read;

    trainprogram empty(QList<trainrow>(), nullptr);
    empty.restart();
    EXPECT_FALSE(empty.heartRateProgramActive());
    EXPECT_FALSE(empty.setHeartRateOverride(off));

    trainprogram program({zoneRow(3), trainrow()}, nullptr);
    EXPECT_FALSE(program.setHeartRateOverride(off)); // not started
    program.restart();
    ASSERT_TRUE(program.heartRateProgramActive());
    ASSERT_TRUE(program.setHeartRateOverride(off));
    ASSERT_TRUE(program.heartRateOverride(read));
    EXPECT_EQ(read.kind, heartRateTarget::Off);
    EXPECT_EQ(program.currentRow().zoneHR, 3); // the parsed step is not changed

    program.restart(); // Stop -> Start
    EXPECT_FALSE(program.heartRateOverride(read));
}

// A manual change is kept for the step only in a workout with HR targets, on its steps without a target too; a GPX
// route or a Peloton class (one row per point, no HR targets) uses the settings, so the change lasts the whole ride.
TEST(HeartRateTarget, ManualChangeIsPerStepOnlyInAWorkoutWithHrTargets) {
    trainrow warmUp;
    warmUp.duration = QTime(0, 5, 0);
    trainrow point;
    point.duration = QTime(0, 0, 1);
    EXPECT_TRUE(trainprogram::hasHeartRateTargets({warmUp, zoneRow(3)}));
    EXPECT_TRUE(trainprogram::hasHeartRateTargets({warmUp, zoneRow(0)}));
    EXPECT_TRUE(trainprogram::hasHeartRateTargets({warmUp, rangeRow(130, 150)}));
    EXPECT_FALSE(trainprogram::hasHeartRateTargets({warmUp, rangeRow(130, 0)}));
    EXPECT_FALSE(trainprogram::hasHeartRateTargets({point, point, point}));
    EXPECT_FALSE(trainprogram::hasHeartRateTargets(QList<trainrow>()));

    EXPECT_FALSE(trainprogram::heartRateTargetFromProgram(freeRide(QStringLiteral("3"))));

    heartRateTargetInput route = workoutStep(-1); // GPX route: no zonehr, hrmin, hrmax in any row
    route.settingsZone = QStringLiteral("3");
    EXPECT_FALSE(trainprogram::heartRateTargetFromProgram(route));
    route.settingsOff = true;
    EXPECT_FALSE(trainprogram::heartRateTargetFromProgram(route));

    heartRateTargetInput warmUpStep = workoutStep(-1); // a step without a target before the zone steps
    warmUpStep.programHasHeartRateTargets = true;
    EXPECT_TRUE(trainprogram::heartRateTargetFromProgram(warmUpStep));

    heartRateTargetInput stopped = workoutStep(2);
    stopped.programHasHeartRateTargets = true;
    stopped.programActive = false;
    EXPECT_FALSE(trainprogram::heartRateTargetFromProgram(stopped));
}

TEST(HeartRateTarget, EmptyProgramHasNothingToInherit) {
    EXPECT_EQ(trainprogram::inheritedHeartRateZone(QList<trainrow>(), 0), -1);
    EXPECT_EQ(trainprogram::logicalStepOf(QList<trainrow>(), 0), 0);
}

// 6. Ramps: the segments of a ramp are one logical step.
TEST(HeartRateTarget, RampSegmentsShareOneLogicalStep) {
    const QList<trainrow> rows = {zoneRow(2), rampSegment(3, 0), rampSegment(3, 1), rampSegment(3, 2), zoneRow(4)};
    EXPECT_EQ(trainprogram::logicalStepOf(rows, 0), 1);
    EXPECT_EQ(trainprogram::logicalStepOf(rows, 1), 2);
    EXPECT_EQ(trainprogram::logicalStepOf(rows, 2), 2);
    EXPECT_EQ(trainprogram::logicalStepOf(rows, 3), 2);
    EXPECT_EQ(trainprogram::logicalStepOf(rows, 4), 3);
}

TEST(HeartRateTarget, ManualChangeLastsTheWholeRamp) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("HeartRateTarget")};
    settings.activate();
    settings.qsettings.clear();

    // The lap button moves from row to row without a device; the ramp is three segments of one step.
    QList<trainrow> rows = {rampSegment(3, 0), rampSegment(3, 1), rampSegment(3, 2), zoneRow(4)};
    for (trainrow &row : rows)
        row.waitForLap = true;
    trainprogram program(rows, nullptr);
    program.restart();

    heartRateTarget zone2;
    zone2.kind = heartRateTarget::Zone;
    zone2.zone = 2;
    heartRateTarget read;
    ASSERT_TRUE(program.setHeartRateOverride(zone2));

    for (int segment = 1; segment <= 2; segment++) {
        ASSERT_TRUE(program.advanceLapButtonStep());
        ASSERT_EQ(program.currentRowIndex(), segment);
        ASSERT_TRUE(program.heartRateOverride(read));
        EXPECT_EQ(read.zone, 2);
    }

    ASSERT_TRUE(program.advanceLapButtonStep()); // the next step
    ASSERT_EQ(program.currentRowIndex(), 3);
    EXPECT_FALSE(program.heartRateOverride(read));
}

// 7. Zone limits are only read: ranges follow the zone settings and do not overlap.
TEST(HeartRateTarget, ZoneRangesFollowZoneLimits) {
    int min = 0;
    int max = 0;
    ASSERT_TRUE(trainprogram::heartRateZoneRange(1, kMaxHeartRate, kZoneLimits, min, max));
    EXPECT_EQ(min, 1);
    EXPECT_EQ(max, 132);
    ASSERT_TRUE(trainprogram::heartRateZoneRange(3, kMaxHeartRate, kZoneLimits, min, max));
    EXPECT_EQ(min, 152);
    EXPECT_EQ(max, 170);
    ASSERT_TRUE(trainprogram::heartRateZoneRange(5, kMaxHeartRate, kZoneLimits, min, max));
    EXPECT_EQ(min, 190);
    EXPECT_EQ(max, 190);
    EXPECT_FALSE(trainprogram::heartRateZoneRange(0, kMaxHeartRate, kZoneLimits, min, max));
    EXPECT_FALSE(trainprogram::heartRateZoneRange(6, kMaxHeartRate, kZoneLimits, min, max));

    int previousMax = 0;
    for (int zone = 1; zone <= 5; zone++) {
        ASSERT_TRUE(trainprogram::heartRateZoneRange(zone, kMaxHeartRate, kZoneLimits, min, max));
        if (zone > 1)
            EXPECT_EQ(min, previousMax + 1);
        EXPECT_EQ(trainprogram::heartRateZoneForBpm(min, kMaxHeartRate, kZoneLimits), zone);
        EXPECT_EQ(trainprogram::heartRateZoneForBpm(max, kMaxHeartRate, kZoneLimits), zone);
        previousMax = max;
    }
}

TEST(HeartRateTarget, ZoneForBpmUsesCustomLimits) {
    const double limits[4] = {60.0, 70.0, 80.0, 90.0};
    EXPECT_EQ(trainprogram::heartRateZoneForBpm(100, 200.0, limits), 1);
    EXPECT_EQ(trainprogram::heartRateZoneForBpm(130, 200.0, limits), 2);
    EXPECT_EQ(trainprogram::heartRateZoneForBpm(185, 200.0, limits), 5);
}

// 8. Target HR range > 0 replaces PID on HR min: the lower bound is that far below PID on HR max (5115 review).
TEST(HeartRateTarget, SettingsRangeReplacesHrMin) {
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 100, 140);
    in.settingsRange = 5;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 135);
    EXPECT_EQ(t.max, 140);
    EXPECT_FALSE(t.fromTrainProgram);
}

TEST(HeartRateTarget, SettingsRangeZeroKeepsHrMin) {
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 100, 140);
    in.settingsRange = 0;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 100);
    EXPECT_EQ(t.max, 140);
}

TEST(HeartRateTarget, SettingsRangeWithoutHrMinStartsControl) {
    // PID on HR min 0 turned control off; with a positive range it is not read, so HR max alone is enough.
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 0, 140);
    in.settingsRange = 10;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 130);
    EXPECT_EQ(t.max, 140);
}

TEST(HeartRateTarget, SettingsRangeLowerBoundIsAtLeastOne) {
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 0, 20);
    in.settingsRange = 50;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 1);
    EXPECT_EQ(t.max, 20);
}

TEST(HeartRateTarget, SettingsRangeWithoutHrMaxHasNoTarget) {
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 100, 0);
    in.settingsRange = 5;
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::None);
}

TEST(HeartRateTarget, SettingsRangeDoesNotChangeZoneSetting) {
    heartRateTargetInput in = freeRide(QStringLiteral("3"), 100, 140);
    in.settingsRange = 5;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Zone);
    EXPECT_EQ(t.zone, 3);
}

TEST(HeartRateTarget, SettingsRangeDoesNotChangeStepRange) {
    heartRateTargetInput in = workoutStep(-1, 120, 150);
    in.settingsZone = QStringLiteral("Disabled");
    in.settingsMax = 140;
    in.settingsRange = 5;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 120);
    EXPECT_EQ(t.max, 150);
    EXPECT_TRUE(t.fromTrainProgram);
}

TEST(HeartRateTarget, SettingsRangeAppliesWhenInheritedZoneIsOff) {
    // An inherited zonehr="0" skips only the zone setting: the global range still applies, with its width.
    heartRateTargetInput in = workoutStep(-1);
    in.inheritedZone = 0;
    in.settingsZone = QStringLiteral("3");
    in.settingsMin = 100;
    in.settingsMax = 140;
    in.settingsRange = 5;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 135);
    EXPECT_EQ(t.max, 140);
}

TEST(HeartRateTarget, SettingsOffWinsOverSettingsRange) {
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 0, 140);
    in.settingsRange = 10;
    in.settingsOff = true;
    EXPECT_EQ(trainprogram::resolveHeartRateTarget(in).kind, heartRateTarget::Off);
}

TEST(HeartRateTarget, StepOverrideIgnoresSettingsRange) {
    heartRateTargetInput in = workoutStep(-1);
    in.hasStepOverride = true;
    in.stepOverride.kind = heartRateTarget::Range;
    in.stepOverride.min = 120;
    in.stepOverride.max = 150;
    in.settingsMax = 140;
    in.settingsRange = 5;
    const heartRateTarget t = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(t.kind, heartRateTarget::Range);
    EXPECT_EQ(t.min, 120);
    EXPECT_EQ(t.max, 150);
}

TEST(HeartRateTarget, TargetTileKeepsSettingsRangeWidth) {
    // Free ride: "+" on Target HR saves min/max (homeform::setHeartRateTarget); resolving them again keeps the width.
    heartRateTargetInput in = freeRide(QStringLiteral("Disabled"), 0, 140);
    in.settingsRange = 5;
    const heartRateTarget current = trainprogram::resolveHeartRateTarget(in);
    ASSERT_EQ(current.min, 135);
    heartRateTarget next;
    ASSERT_TRUE(trainprogram::adjustedHeartRateTarget(current, false, 1, kMaxHeartRate, kZoneLimits,
                                                      kRecoveryZoneLimit, next, in.settingsRange));
    EXPECT_EQ(next.min, 136);
    EXPECT_EQ(next.max, 141);
    in.settingsMin = next.min;
    in.settingsMax = next.max;
    const heartRateTarget saved = trainprogram::resolveHeartRateTarget(in);
    EXPECT_EQ(saved.min, 136);
    EXPECT_EQ(saved.max, 141);
}
