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
