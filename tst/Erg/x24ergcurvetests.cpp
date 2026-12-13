#include <gtest/gtest.h>
#include <limits>

#include "devices/nordictrackifitadbbike/x24ergcurve.h"

TEST(X24ErgCurve, SelectsMeasuredAndInterpolatedResistanceLevels) {
    EXPECT_EQ(x24ergcurve::closestResistance(70, 26), 1);
    EXPECT_EQ(x24ergcurve::closestResistance(70, 105), 12);
    EXPECT_EQ(x24ergcurve::closestResistance(75, 100), 11);
    EXPECT_EQ(x24ergcurve::closestResistance(80, 105), 11);
    EXPECT_EQ(x24ergcurve::closestResistance(80, 125), 12);
    EXPECT_EQ(x24ergcurve::closestResistance(90, 181), 13);
}

TEST(X24ErgCurve, UsesOnlyMeasuredLevelsAsEndpoints) {
    EXPECT_EQ(x24ergcurve::closestResistance(90, 20), 1);
    EXPECT_EQ(x24ergcurve::closestResistance(70, 125), 13);
    EXPECT_EQ(x24ergcurve::closestResistance(90, 240), 13);
}

TEST(X24ErgCurve, LeavesUnmeasuredCadencesToFeedback) {
    EXPECT_EQ(x24ergcurve::closestResistance(60, 105), 0);
    EXPECT_EQ(x24ergcurve::closestResistance(95, 125), 0);
    EXPECT_EQ(x24ergcurve::closestResistance(80, 0), 0);
    EXPECT_EQ(x24ergcurve::closestResistance(std::numeric_limits<double>::quiet_NaN(), 125), 0);
}

TEST(X24ErgCurve, Trial4SuppressesSmallErrorsAtHighResistance) {
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 125, 119, 11, 24, 5, 5), 11);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 125, 132, 13, 24, 5, 5), 13);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 125, 110, 11, 24, 5, 5), 12);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 125, 144, 13, 24, 5, 5), 12);
}

TEST(X24ErgCurve, Trial4UsesSingleStepsAndPreservesSafety) {
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 125, 40, 4, 24, 5, 5), 5);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 40, 125, 12, 24, 5, 5), 11);
    EXPECT_EQ(x24ergcurve::nextResistance(49, true, 125, 40, 4, 24, 5, 5), 4);
    EXPECT_EQ(x24ergcurve::nextResistance(49, true, 40, 125, 12, 24, 5, 5), 11);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 250, 150, 24, 24, 5, 5), 24);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 20, 40, 1, 24, 5, 5), 1);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 0, 100, 10, 24, 5, 5), 10);
    EXPECT_EQ(x24ergcurve::settlingMs, 5000);
}

TEST(X24ErgCurve, Trial4FallsBackOutsideCalibrationAndRespectsFilters) {
    EXPECT_EQ(x24ergcurve::nextResistance(69, true, 125, 119, 11, 24, 5, 5), 12);
    EXPECT_EQ(x24ergcurve::nextResistance(80, false, 125, 119, 11, 24, 5, 5), 12);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 200, 194, 14, 24, 5, 5), 15);
    EXPECT_EQ(x24ergcurve::nextResistance(80, true, 125, 110, 11, 24, 20, 5), 11);
}
