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

TEST(X24ErgCurve, KeepsComparableAdjacentLevelsFromOscillating) {
    const x24ergcurve::ResistanceStep stepUp{13, 14, 118, 70};
    EXPECT_EQ(x24ergcurve::nextResistance(70, true, 125, 132, 14, 24, 5, 5, stepUp), 14);
    EXPECT_EQ(x24ergcurve::nextResistance(71, true, 125, 133, 14, 24, 5, 5, stepUp), 14);

    const x24ergcurve::ResistanceStep stepDown{14, 13, 132, 70};
    EXPECT_EQ(x24ergcurve::nextResistance(70, true, 125, 118, 13, 24, 5, 5, stepDown), 13);
}

TEST(X24ErgCurve, CorrectsWhenHoldingWouldBeLessAccurate) {
    const x24ergcurve::ResistanceStep stepUp{13, 14, 118, 70};
    EXPECT_EQ(x24ergcurve::nextResistance(70, true, 125, 134, 14, 24, 5, 5, stepUp), 13);
    EXPECT_EQ(x24ergcurve::nextResistance(73, true, 125, 132, 14, 24, 5, 5, stepUp), 13);
    EXPECT_EQ(x24ergcurve::nextResistance(70, false, 125, 132, 14, 24, 5, 5, stepUp), 13);
    EXPECT_EQ(x24ergcurve::nextResistance(70, true, 125, 118, 14, 24, 5, 5, stepUp), 15);
    EXPECT_EQ(x24ergcurve::nextResistance(70, true, 125, 132, 14, 24, 5, 5), 13);

    const x24ergcurve::ResistanceStep closeStep{13, 14, 122, 70};
    EXPECT_EQ(x24ergcurve::nextResistance(70, true, 125, 132, 14, 24, 5, 5, closeStep), 13);
}


TEST(X24ErgCurve, Trial6ApproachesLargeTargetChangesUsingCalibratedCurve) {
    // Philippe: 40 -> 125 W at 71 rpm, starting at resistance 4.
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 4, 24, 5), 9);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 9, 24, 10), 13);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 12, 24, 13), 13);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 40, 13, 24, 12), 8);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 40, 8, 24, 7), 6);
}

TEST(X24ErgCurve, Trial6PreservesFeedbackDirectionCalibrationAndLimits) {
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 4, 24, 4), 4);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 4, 24, 3), 3);
    EXPECT_EQ(x24ergcurve::transitionResistance(69, true, 125, 4, 24, 5), 5);
    EXPECT_EQ(x24ergcurve::transitionResistance(91, true, 125, 4, 24, 5), 5);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, false, 125, 4, 24, 5), 5);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 4, 7, 5), 7);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 40, 14, 24, 13), 13);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 125, 13, 24, 14), 14);
    EXPECT_EQ(x24ergcurve::transitionResistance(71, true, 0, 4, 24, 5), 5);
}


TEST(ErgInclineLeveling, MissingOrStaleSamplesDoNotConfirmInitialZero) {
    using namespace erginclinelevel;
    Entry entry;
    entry.begin(100);
    const double unknown = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(entry.tick(unknown, 200), Action::Hold);
    EXPECT_FALSE(entry.calibratedLevel(unknown));
    EXPECT_EQ(entry.tick(unknown, 100 + timeoutMs), Action::CancelAndFallback);
    EXPECT_FALSE(entry.calibratedLevel(0));
    EXPECT_EQ(entry.tick(0, 100 + timeoutMs + 1), Action::Proceed);
}

TEST(ErgInclineLeveling, AlreadyLevelDoesNotDispatch) {
    using namespace erginclinelevel;
    Entry entry;
    entry.begin(100);
    EXPECT_EQ(entry.tick(0, 110), Action::Proceed);
    EXPECT_TRUE(entry.calibratedLevel(0));
    EXPECT_FALSE(entry.calibratedLevel(std::numeric_limits<double>::quiet_NaN()));
}

TEST(ErgInclineLeveling, AbsoluteRequestOnceThenWaitForConfirmedLevelAndSettling) {
    using namespace erginclinelevel;
    Entry entry;
    entry.begin(100);
    EXPECT_EQ(entry.tick(1, 200), Action::RequestZero);
    EXPECT_EQ(entry.tick(1, 300), Action::Hold);
    EXPECT_EQ(entry.tick(std::numeric_limits<double>::quiet_NaN(), 400), Action::Hold);
    EXPECT_EQ(entry.tick(0, 500), Action::Hold);
    EXPECT_FALSE(entry.calibratedLevel(0));
    EXPECT_EQ(entry.tick(0, 500 + x24ergcurve::settlingMs - 1), Action::Hold);
    EXPECT_EQ(entry.tick(0, 500 + x24ergcurve::settlingMs), Action::Proceed);
    EXPECT_TRUE(entry.calibratedLevel(0));
    EXPECT_EQ(entry.tick(0, 7000), Action::Proceed);
    EXPECT_EQ(entry.tick(1, 8000), Action::CancelAndFallback);
    EXPECT_FALSE(entry.calibratedLevel(0));
}

TEST(ErgInclineLeveling, NegativeInclineAlsoRequestsZeroAndTimeoutDoesNotRetry) {
    using namespace erginclinelevel;
    Entry entry;
    entry.begin(100);
    EXPECT_EQ(entry.tick(-2, 200), Action::RequestZero);
    EXPECT_EQ(entry.tick(-2, 1000), Action::Hold);
    EXPECT_EQ(entry.tick(-2, 100 + timeoutMs), Action::CancelAndFallback);
    EXPECT_FALSE(entry.ownsIncline());
    EXPECT_FALSE(entry.calibratedLevel(0));
    EXPECT_EQ(entry.tick(0, 100 + timeoutMs + 1), Action::Proceed);
}

TEST(ErgInclineLeveling, ManualOverridePauseStopOrErgExitCancelsPendingEntry) {
    using namespace erginclinelevel;
    Entry entry;
    entry.begin(10);
    EXPECT_EQ(entry.tick(1, 11), Action::RequestZero);
    entry.cancel();
    EXPECT_FALSE(entry.ownsIncline());
    EXPECT_EQ(entry.tick(0, 12), Action::Proceed);
    EXPECT_FALSE(entry.calibratedLevel(0));
    entry.reset();
    EXPECT_EQ(entry.tick(1, 20), Action::Proceed);
    EXPECT_FALSE(entry.ownsIncline());
    entry.begin(30); // next genuine ERG entry
    EXPECT_EQ(entry.tick(1, 31), Action::RequestZero);
}

TEST(ErgInclineLeveling, LostReadbackDuringSettlingCannotUnlockCalibration) {
    using namespace erginclinelevel;
    Entry entry;
    entry.begin(0);
    EXPECT_EQ(entry.tick(1, 1), Action::RequestZero);
    EXPECT_EQ(entry.tick(0, 2), Action::Hold);
    const double unknown = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(entry.tick(unknown, x24ergcurve::settlingMs + 2), Action::Hold);
    EXPECT_FALSE(entry.calibratedLevel(unknown));
    EXPECT_EQ(entry.tick(unknown, timeoutMs), Action::CancelAndFallback);
    EXPECT_FALSE(entry.calibratedLevel(0));
}
