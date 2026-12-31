#include <gtest/gtest.h>

#include "windowonscreen.h"

// The place of the main window of a PC, saved at the last exit, on the screen there is now (main.cpp).

static const QRect fullHd(0, 0, 1920, 1040); // with a taskbar of 40 at the bottom
static const int title = 31;

TEST(WindowOnScreen, AWindowThatFitsStaysWhereItWas) {
    const QRect window(408, 331, 984, 600);
    EXPECT_EQ(windowOnScreen(window, title, fullHd), window);
    // the left half of the screen, and a window that touches the right bottom corner
    const QRect half(0, 31, 960, 1009), corner(1120, 540, 800, 500);
    EXPECT_EQ(windowOnScreen(half, title, fullHd), half);
    EXPECT_EQ(windowOnScreen(corner, title, fullHd), corner);
}

TEST(WindowOnScreen, AWindowOfAScreenThatIsGoneMovesToThisOne) {
    EXPECT_EQ(windowOnScreen(QRect(-1500, 200, 900, 700), title, fullHd), QRect(0, 200, 900, 700));
    EXPECT_EQ(windowOnScreen(QRect(2500, 1500, 900, 700), title, fullHd), QRect(1020, 340, 900, 700));
}

TEST(WindowOnScreen, AScreenLeftOfAndAboveTheMainOne) {
    const QRect left(-1920, -200, 1920, 1080);
    const QRect window(-1500, 0, 900, 700);
    EXPECT_EQ(windowOnScreen(window, title, left), window);
    EXPECT_EQ(windowOnScreen(QRect(-300, -300, 900, 700), title, left), QRect(-900, -169, 900, 700));
}

TEST(WindowOnScreen, TheTitleBarIsOnTheScreen) {
    EXPECT_EQ(windowOnScreen(QRect(200, -10, 900, 700), title, fullHd), QRect(200, 31, 900, 700));
    // a taskbar at the top
    EXPECT_EQ(windowOnScreen(QRect(200, 0, 900, 700), title, QRect(0, 40, 1920, 1040)), QRect(200, 71, 900, 700));
}

TEST(WindowOnScreen, AWindowBiggerThanTheScreenIsMadeSmaller) {
    EXPECT_EQ(windowOnScreen(QRect(100, 100, 3800, 2000), title, fullHd), QRect(0, 31, 1920, 1009));
}

TEST(WindowOnScreen, ATinyWindowIsMadeUsable) {
    EXPECT_EQ(windowOnScreen(QRect(200, 200, 10, 5), title, fullHd), QRect(200, 200, 320, 240));
    // but not bigger than the screen
    EXPECT_EQ(windowOnScreen(QRect(0, 0, 10, 5), 0, QRect(0, 0, 240, 200)), QRect(0, 0, 240, 200));
}
