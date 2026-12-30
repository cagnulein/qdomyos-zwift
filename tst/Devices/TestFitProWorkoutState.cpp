#include <gtest/gtest.h>
#include <limits>

#include "devices/nordictrackifitadbtreadmill/fitproworkoutstate.h"

namespace {

using InitialState = FitProInitialWorkoutState;

TEST(FitProWorkoutStateTest, InitialStoppedStateIsHandledOnlyForFirstSample) {
    EXPECT_EQ(fitproInitialWorkoutState(0, 1), InitialState::Stopped);
    EXPECT_EQ(fitproInitialWorkoutState(0, 5), InitialState::Stopped);
    EXPECT_EQ(fitproInitialWorkoutState(1, 1), InitialState::None);
}

TEST(FitProWorkoutStateTest, InitialPausedStateIsPreserved) {
    EXPECT_EQ(fitproInitialWorkoutState(0, 4), InitialState::Paused);
    EXPECT_EQ(fitproInitialWorkoutState(3, 4), InitialState::None);
}

TEST(FitProWorkoutStateTest, InitialRunningStateDoesNotBecomeAStop) {
    EXPECT_EQ(fitproInitialWorkoutState(0, 3), InitialState::None);
}

TEST(FitProWorkoutStateTest, AverageSpeedWeightsEachIntervalByItsDuration) {
    // Nine minutes at 8 km/h, one minute at 12 km/h: 1.4 km in ten minutes.
    // Speed is assigned only on the two changes; an arithmetic mean would be 10 km/h.
    const double distance = 8.0 * 540.0 / 3600.0 + 12.0 * 60.0 / 3600.0;
    const double average = workoutAverageSpeedFromTotals(distance, 600.0);
    EXPECT_NEAR(8.4, average, 1e-9);
    EXPECT_EQ(429, workoutAveragePaceSeconds(average, false)); // 7:09/km
    EXPECT_EQ(690, workoutAveragePaceSeconds(average, true));  // 11:30/mi
    EXPECT_NEAR(5.2195164, average * 0.621371, 1e-9); // mph
}

TEST(FitProWorkoutStateTest, AverageSpeedIncludesConstantSpeedWithoutRepeatedSamples) {
    EXPECT_DOUBLE_EQ(10.0, workoutAverageSpeedFromTotals(2.5, 900.0));
    EXPECT_EQ(360, workoutAveragePaceSeconds(10.0, false));
}

TEST(FitProWorkoutStateTest, WorkoutTimerExcludesPauseAndResetClearsAverage) {
    double total = 1.0, excluded = 0.0, elapsed = 300.0;
    EXPECT_DOUBLE_EQ(12.0, workoutAverageSpeedFromTotals(total, elapsed, excluded));
    // The belt reports a positive speed beyond Pause, then zero. The exported
    // total still follows the existing driver; only the displayed average excludes it.
    for (double increment : {0.005, 0.002, 0.0}) {
        total += increment;
        excluded += workoutDistanceExcludedDuringPause(increment, true);
        EXPECT_NEAR(12.0, workoutAverageSpeedFromTotals(total, elapsed, excluded), 1e-9);
        EXPECT_EQ(300, workoutAveragePaceSeconds(workoutAverageSpeedFromTotals(total, elapsed, excluded), false));
    }
    EXPECT_NEAR(1.007, total, 1e-9);
    // On resume only the new moving distance is included and the timer advances.
    const double resumedDistance = 0.75;
    total += resumedDistance;
    excluded += workoutDistanceExcludedDuringPause(resumedDistance, false);
    elapsed += 300.0;
    EXPECT_NEAR(10.5, workoutAverageSpeedFromTotals(total, elapsed, excluded), 1e-9);
    EXPECT_DOUBLE_EQ(0.0, workoutAverageSpeedFromTotals(0.0, 0.0));
    EXPECT_EQ(0, workoutAveragePaceSeconds(0.0, false));
}

TEST(FitProWorkoutStateTest, InvalidOrUnrepresentableTotalsDoNotGeneratePace) {
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto inf = std::numeric_limits<double>::infinity();
    EXPECT_DOUBLE_EQ(0.0, workoutAverageSpeedFromTotals(nan, 10.0));
    EXPECT_DOUBLE_EQ(0.0, workoutAverageSpeedFromTotals(1.0, inf));
    EXPECT_DOUBLE_EQ(0.0, workoutAverageSpeedFromTotals(1.0, 0.0));
    EXPECT_DOUBLE_EQ(0.0, workoutAverageSpeedFromTotals(-1.0, 10.0));
    EXPECT_EQ(0, workoutAveragePaceSeconds(0.01, false));
    EXPECT_EQ(0, workoutAveragePaceSeconds(nan, true));
}

}  // namespace
