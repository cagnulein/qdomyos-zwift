#include <gtest/gtest.h>
#include "devices/distancespeedestimator.h"

static void rowAtTenMetreSteps(DistanceSpeedEstimator &speed, int end = 15000) {
    for (int t = 0; t <= end; t += 500)
        speed.update(t, (t / 3000) * 10, t / 2500, true);
}

TEST(DistanceSpeedEstimatorTest, QuantizedDistanceIsSmoothedOverFifteenSeconds) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    EXPECT_DOUBLE_EQ(12, speed.current(15000));
    EXPECT_DOUBLE_EQ(150, 1800.0 / speed.current(15000)); // seconds per 500 m
}
TEST(DistanceSpeedEstimatorTest, StartupDoesNotTurnOneDistanceStepIntoASpike) {
    DistanceSpeedEstimator speed;
    EXPECT_EQ(0, speed.update(0, 0, 0, true));
    EXPECT_EQ(0, speed.update(1, 10, 1, true));
    EXPECT_EQ(0, speed.update(500, 10, 1, true));
}
TEST(DistanceSpeedEstimatorTest, PacketSilenceStopsSpeedWithoutAnotherNotification) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    EXPECT_EQ(0, speed.current(20000));
    EXPECT_EQ(0, speed.update(20500, 100, 10, true));
}
TEST(DistanceSpeedEstimatorTest, RepeatedPacketsWithoutNewStrokesStopSpeed) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    for (int t = 15500; t <= 21000; t += 500)
        speed.update(t, 50, 6, true);
    EXPECT_EQ(0, speed.current(21000));
}
TEST(DistanceSpeedEstimatorTest, DistanceMustKeepAdvancingEvenIfStrokeCountChanges) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    for (int t = 15500; t <= 23000; t += 500)
        speed.update(t, 50, t / 2500, true);
    EXPECT_EQ(0, speed.current(23000));
}
TEST(DistanceSpeedEstimatorTest, ZeroCadenceAndExplicitResetDiscardTheWindow) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    EXPECT_EQ(0, speed.update(15500, 50, 6, false));
    EXPECT_EQ(0, speed.update(16000, 60, 7, true));
    speed.reset();
    EXPECT_EQ(0, speed.current(16500));
}
TEST(DistanceSpeedEstimatorTest, CounterResetsAndTimeRewindsCannotGenerateSpeed) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    EXPECT_EQ(0, speed.update(15500, 0, 0, true));
    EXPECT_EQ(0, speed.update(0, 0, 0, true));
}
TEST(DistanceSpeedEstimatorTest, CounterJumpIsDiscarded) {
    DistanceSpeedEstimator speed;
    rowAtTenMetreSteps(speed);
    EXPECT_EQ(0, speed.update(15500, 10000, 7, true));
    EXPECT_EQ(0, speed.update(16000, 10010, 8, true));
}

#include "../Devices/ftmsrowerframes.h"
#include <string>
TEST(DistanceSpeedEstimatorTest, RecordedTenMetreCountersDoNotUseTheBrokenPace) {
    DistanceSpeedEstimator speed;
    double movingSpeed = 0;
    for (int i = 0; i < 212; ++i) {
        const std::string hex(recordedRowerFrames[i].hex);
        const auto byte = [&](int pos) { return std::stoul(hex.substr(2 * pos, 2), nullptr, 16); };
        const auto distance = byte(5) | (byte(6) << 8) | (byte(7) << 16);
        const auto strokes = byte(3) | (byte(4) << 8);
        const double value = speed.update(recordedRowerFrames[i].ms, distance, strokes, byte(2) > 0);
        if (i == 184)
            movingSpeed = value;
        EXPECT_GE(value, 0);
        EXPECT_LT(value, 20);
    }
    EXPECT_GT(movingSpeed, 10);
    EXPECT_LT(movingSpeed, 16);
    EXPECT_EQ(0, speed.current(recordedRowerFrames[211].ms));
}
