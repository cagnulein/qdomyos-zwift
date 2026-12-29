#include <gtest/gtest.h>

#include <QVariant>

#include "androidstatusbar.h"

// "As on the phone" on Windows: the answer for the AppsUseLightTheme value of the registry, which QSettings
// gives as an int.

TEST(WindowsAppMode, LightModeIsNotDark) {
    EXPECT_FALSE(AndroidStatusBar::darkFromAppsUseLightTheme(QVariant(1)));
}

TEST(WindowsAppMode, DarkModeIsDark) {
    EXPECT_TRUE(AndroidStatusBar::darkFromAppsUseLightTheme(QVariant(0)));
}

TEST(WindowsAppMode, NoValueKeepsTheAppDark) {
    EXPECT_TRUE(AndroidStatusBar::darkFromAppsUseLightTheme(QVariant()));
}
