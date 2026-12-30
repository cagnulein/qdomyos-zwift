#include <gtest/gtest.h>
#include "trainprogramlapboundary.h"

TEST(TrainProgramLapBoundaryTest, WarmupMicroStepsAndFirstInterval) {
    // The reported progressive warm-up is represented by intermediate ramp rows.
    // The last ZWO micro-step has remaining time, but the next interval starts a new segment.
    EXPECT_FALSE(shouldEmitTrainProgramAutoLap(true, 1625, false));
    EXPECT_FALSE(shouldEmitTrainProgramAutoLap(true, 5, false));
    EXPECT_TRUE(shouldEmitTrainProgramAutoLap(true, 1, true));
    // Subsequent uphill, jog, uphill, walk phases retain their existing laps.
    for (int repeat = 0; repeat < 8; ++repeat) {
        for (int phase = 0; phase < 4; ++phase)
            EXPECT_TRUE(shouldEmitTrainProgramAutoLap(true, 0, true));
    }
}

TEST(TrainProgramLapBoundaryTest, ConsecutiveRampsAndLegacyFinalRows) {
    EXPECT_FALSE(shouldEmitTrainProgramAutoLap(true, 3, false));
    EXPECT_TRUE(shouldEmitTrainProgramAutoLap(true, 3, true));
    EXPECT_FALSE(shouldEmitTrainProgramAutoLap(true, 2, false));
    EXPECT_TRUE(shouldEmitTrainProgramAutoLap(true, 0, false));
    EXPECT_TRUE(shouldEmitTrainProgramAutoLap(true, 0, true));
    EXPECT_FALSE(shouldEmitTrainProgramAutoLap(true, 3, false)); // last row, unchanged
    EXPECT_FALSE(shouldEmitTrainProgramAutoLap(true, -1, true));
}

TEST(TrainProgramLapBoundaryTest, DisabledSettingNeverEmitsLap) {
    for (int remaining : {0, 1, 10}) {
        EXPECT_FALSE(shouldEmitTrainProgramAutoLap(false, remaining, false));
        EXPECT_FALSE(shouldEmitTrainProgramAutoLap(false, remaining, true));
    }
}
