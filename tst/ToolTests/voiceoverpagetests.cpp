#include <gtest/gtest.h>

#include "homeform.h"

// "Page k of N" that VoiceOver says after a three-finger scroll on iOS (ios_app_delegate.mm, qzPageStatus):
// first/last - the least and greatest content position, view - the size of the view, now - the position.

static QPair<int, int> page(qreal first, qreal last, qreal view, qreal now) {
    return homeform::voiceOverPage(first, last, view, now);
}

TEST(VoiceOverPage, EmptyViewHasNoPage) {
    EXPECT_EQ(qMakePair(0, 0), page(0, 1000, 0, 0));
    EXPECT_EQ(qMakePair(0, 0), page(0, 1000, -1, 0));
}

TEST(VoiceOverPage, ContentThatFitsIsOnePage) {
    EXPECT_EQ(qMakePair(1, 1), page(0, 0, 800, 0));
    // content shorter than the view: the greatest position is below the least one
    EXPECT_EQ(qMakePair(1, 1), page(0, -300, 800, 0));
    // less than 1 px past the view is no page of its own, as the scroll does not turn for it
    EXPECT_EQ(qMakePair(1, 1), page(0, 0.5, 800, 0.5));
}

TEST(VoiceOverPage, WholePages) {
    EXPECT_EQ(qMakePair(1, 2), page(0, 800, 800, 0));
    EXPECT_EQ(qMakePair(2, 2), page(0, 800, 800, 800));
    EXPECT_EQ(qMakePair(1, 3), page(0, 1600, 800, 0));
    EXPECT_EQ(qMakePair(2, 3), page(0, 1600, 800, 800));
    EXPECT_EQ(qMakePair(3, 3), page(0, 1600, 800, 1600));
}

TEST(VoiceOverPage, ShortLastPageCountsAndEndIsLastPage) {
    EXPECT_EQ(qMakePair(1, 3), page(0, 1000, 800, 0));
    EXPECT_EQ(qMakePair(2, 3), page(0, 1000, 800, 800));
    EXPECT_EQ(qMakePair(3, 3), page(0, 1000, 800, 1000));
    // within 1 px of the end is the end
    EXPECT_EQ(qMakePair(3, 3), page(0, 1000, 800, 999.5));
    // past a whole number of pages by less than 1 px: no extra page
    EXPECT_EQ(qMakePair(3, 3), page(0, 1600.5, 800, 1600.5));
    EXPECT_EQ(qMakePair(4, 4), page(0, 1601, 800, 1601));
}

TEST(VoiceOverPage, PositionBetweenPagesRoundsToNearest) {
    EXPECT_EQ(qMakePair(1, 4), page(0, 2000, 800, 399));
    EXPECT_EQ(qMakePair(2, 4), page(0, 2000, 800, 400));
    // a middle page is never reported as the last one before the end
    EXPECT_EQ(qMakePair(3, 4), page(0, 2000, 800, 1990));
}

TEST(VoiceOverPage, OriginAndOverscroll) {
    // a header margin makes the least position negative
    EXPECT_EQ(qMakePair(1, 2), page(-100, 700, 800, -100));
    EXPECT_EQ(qMakePair(2, 2), page(-100, 700, 800, 700));
    // pulled past the start
    EXPECT_EQ(qMakePair(1, 3), page(0, 1600, 800, -50));
}
