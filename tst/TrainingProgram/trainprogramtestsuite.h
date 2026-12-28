#ifndef TRAINPROGRAMTESTSUITE_H
#define TRAINPROGRAMTESTSUITE_H

#include "gtest/gtest.h"

class TrainProgramTestSuite : public testing::Test {
public:
    void test_lapButtonBarrierBlocksSkippedZeroDurationRow();
    void test_lapButtonBarrierFindsRowBeforeWorkoutEnd();
    void test_lapButtonBarrierIgnoresRowsOutsideCandidateRange();
    void test_heartRateThresholdBarrierBlocksSkippedZeroDurationRow();
    void test_gpxInclinationFilterIsDisabledAtZero();
    void test_gpxInclinationFilterSuppressesSmallChanges();
    void test_gpxInclinationFilterAllowsThresholdChanges();
    void test_pidHrModeRoundTripsKnownValues();
    void test_pidHrModeWorkoutOverrideTakesPrecedence();
    void test_pidHrModeAndMaxInclinationRoundTripThroughXml();
    void test_ziproShredHighInclineXmlValuesArePreserved();
    void test_seekWithinTimeOnlyWorkout();
    void test_seekRejectsBlockingAndDistanceRows();
    void test_liveSeekRequiresSupportedRunningTargetWorkout();

    void test_MapStartIsKnownBeforeTheEquipmentMoves();
    void test_MapStartGivesWayToTheTrainingProgram();
    void test_MapStartOfTheNextRouteReplacesTheOldPosition();
    void test_WorkoutWithoutCoordinatesHasNoMapStart();
};

TEST_F(TrainProgramTestSuite, LapButtonBarrierBlocksSkippedZeroDurationRow) {
    this->test_lapButtonBarrierBlocksSkippedZeroDurationRow();
}

TEST_F(TrainProgramTestSuite, LapButtonBarrierFindsRowBeforeWorkoutEnd) {
    this->test_lapButtonBarrierFindsRowBeforeWorkoutEnd();
}

TEST_F(TrainProgramTestSuite, LapButtonBarrierIgnoresRowsOutsideCandidateRange) {
    this->test_lapButtonBarrierIgnoresRowsOutsideCandidateRange();
}

TEST_F(TrainProgramTestSuite, HeartRateThresholdBarrierBlocksSkippedZeroDurationRow) {
    this->test_heartRateThresholdBarrierBlocksSkippedZeroDurationRow();
}

TEST_F(TrainProgramTestSuite, GpxInclinationFilterIsDisabledAtZero) {
    this->test_gpxInclinationFilterIsDisabledAtZero();
}

TEST_F(TrainProgramTestSuite, GpxInclinationFilterSuppressesSmallChanges) {
    this->test_gpxInclinationFilterSuppressesSmallChanges();
}

TEST_F(TrainProgramTestSuite, GpxInclinationFilterAllowsThresholdChanges) {
    this->test_gpxInclinationFilterAllowsThresholdChanges();
}

TEST_F(TrainProgramTestSuite, PidHrModeRoundTripsKnownValues) {
    this->test_pidHrModeRoundTripsKnownValues();
}

TEST_F(TrainProgramTestSuite, PidHrModeWorkoutOverrideTakesPrecedence) {
    this->test_pidHrModeWorkoutOverrideTakesPrecedence();
}

TEST_F(TrainProgramTestSuite, PidHrModeAndMaxInclinationRoundTripThroughXml) {
    this->test_pidHrModeAndMaxInclinationRoundTripThroughXml();
}

TEST_F(TrainProgramTestSuite, ZiproShredHighInclineXmlValuesArePreserved) {
    this->test_ziproShredHighInclineXmlValuesArePreserved();
}

TEST_F(TrainProgramTestSuite, SeekWithinTimeOnlyWorkout) {
    this->test_seekWithinTimeOnlyWorkout();
}

TEST_F(TrainProgramTestSuite, SeekRejectsBlockingAndDistanceRows) {
    this->test_seekRejectsBlockingAndDistanceRows();
}

TEST_F(TrainProgramTestSuite, LiveSeekRequiresSupportedRunningTargetWorkout) {
    this->test_liveSeekRequiresSupportedRunningTargetWorkout();
}

TEST_F(TrainProgramTestSuite, MapStartIsKnownBeforeTheEquipmentMoves) {
    this->test_MapStartIsKnownBeforeTheEquipmentMoves();
}

TEST_F(TrainProgramTestSuite, MapStartGivesWayToTheTrainingProgram) {
    this->test_MapStartGivesWayToTheTrainingProgram();
}

TEST_F(TrainProgramTestSuite, MapStartOfTheNextRouteReplacesTheOldPosition) {
    this->test_MapStartOfTheNextRouteReplacesTheOldPosition();
}

TEST_F(TrainProgramTestSuite, WorkoutWithoutCoordinatesHasNoMapStart) {
    this->test_WorkoutWithoutCoordinatesHasNoMapStart();
}

#endif // TRAINPROGRAMTESTSUITE_H
