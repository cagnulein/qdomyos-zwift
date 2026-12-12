#include <gtest/gtest.h>
#include "requiredspeedgoal.h"
using namespace requiredspeedgoal;

TEST(RequiredSpeedGoal, RecomputesAfterMidRunGoalChanges) {
    EXPECT_DOUBLE_EQ(calculate(18, 60, 1800, 8).kmh, 20);
    EXPECT_DOUBLE_EQ(calculate(19, 60, 1800, 8).kmh, 22);
    EXPECT_DOUBLE_EQ(calculate(17, 60, 1800, 8).kmh, 18);
    EXPECT_DOUBLE_EQ(calculate(18, 40, 1800, 8).kmh, 24);
}
TEST(RequiredSpeedGoal, InitiallyEqualsAverageAndHandlesReset) {
    EXPECT_DOUBLE_EQ(calculate(10, 60, 0, 0).kmh, 10);
    EXPECT_DOUBLE_EQ(calculate(10, 60, 1800, 4).kmh, 12);
    EXPECT_DOUBLE_EQ(calculate(10, 60, 0, 0).kmh, 10);
}
TEST(RequiredSpeedGoal, NoRemainingDistanceOrExpiredTime) {
    EXPECT_DOUBLE_EQ(calculate(10, 60, 1800, 11).kmh, 0);
    EXPECT_EQ(calculate(10, 60, 3600, 9).state, State::TimeUp);
    EXPECT_EQ(calculate(10, 60, 3601, 9).state, State::TimeUp);
}
TEST(RequiredSpeedGoal, MilesConversionAndUnattainableSpeed) {
    EXPECT_NEAR(displaySpeed(calculate(18, 60, 1800, 8).kmh, true), 12.42742, 1e-6);
    EXPECT_DOUBLE_EQ(displaySpeed(20, false), 20);
    EXPECT_GT(calculate(10, 60, 3599, 0).kmh, 1000);
}
TEST(RequiredSpeedGoal, InvalidInputsAreRejected) {
    EXPECT_EQ(calculate(0, 60, 0, 0).state, State::Invalid);
    EXPECT_EQ(calculate(10, 1440, 0, 0).state, State::Invalid);
    EXPECT_EQ(calculate(10, 60, -1, 0).state, State::Invalid);
    EXPECT_EQ(calculate(10, 60, 0, -1).state, State::Invalid);
    EXPECT_FALSE(validGoal(NAN, 60));
}
TEST(RequiredSpeedGoal, PausedSessionInputsProduceSameAdvisoryValue) {
    const auto before = calculate(18, 60, 1800, 8);
    const auto after = calculate(18, 60, 1800, 8);
    EXPECT_EQ(before.state, after.state);
    EXPECT_DOUBLE_EQ(before.kmh, after.kmh);
}
