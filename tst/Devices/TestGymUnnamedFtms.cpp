#include "../../src/devices/gymmodeunnamedftms.h"
#include <gtest/gtest.h>

TEST(GymUnnamedFtms, ChoicesRequireGymModeAddressAndFtms) {
    const QString address = QStringLiteral("11:22:33:44:55:66");
    EXPECT_EQ(gymUnnamedFtmsOptions(true, "", address, true).size(), 1);
    EXPECT_TRUE(gymUnnamedFtmsOptions(false, "", address, true).isEmpty());
    EXPECT_TRUE(gymUnnamedFtmsOptions(true, "", address, false).isEmpty());
    EXPECT_TRUE(gymUnnamedFtmsOptions(true, "Named", address, true).isEmpty());
    EXPECT_TRUE(gymUnnamedFtmsOptions(true, "", "", true).isEmpty());
    EXPECT_TRUE(gymUnnamedFtmsOptions(true, "", "00:00:00:00:00:00", true).isEmpty());
}

TEST(GymUnnamedFtms, ChoiceMatchesOnlySelectedAddressEvenIfNameChanges) {
    const QString address = QStringLiteral("11:22:33:44:55:66");
    const auto choices = gymUnnamedFtmsOptions(true, "", address, true);
    ASSERT_EQ(choices.size(), 1);
    const QStringList types = {"Treadmill"};
    for (int i = 0; i < choices.size(); ++i) {
        const auto choice = parseGymUnnamedFtms(choices.at(i));
        ASSERT_TRUE(choice.valid());
        EXPECT_EQ(choice.type, types.at(i));
        EXPECT_TRUE(choice.matches("", address.toLower()));
        EXPECT_TRUE(choice.matches("Updated name", address));
        EXPECT_FALSE(choice.matches("", "11:22:33:44:55:77"));
        EXPECT_FALSE(choice.matches("", ""));
    }
}

TEST(GymUnnamedFtms, InvalidOrNormalNamesAreNotSpecialChoices) {
    EXPECT_FALSE(parseGymUnnamedFtms("FTMS Bike [11:22:33:44:55:66]").valid());
    EXPECT_FALSE(parseGymUnnamedFtms("Unnamed FTMS Bike []").valid());
    EXPECT_FALSE(parseGymUnnamedFtms("Unnamed FTMS Unknown [11:22:33:44:55:66]").valid());
    EXPECT_FALSE(parseGymUnnamedFtms("Unnamed FTMS Bike [00:00:00:00:00:00]").valid());
    EXPECT_FALSE(parseGymUnnamedFtms("Unnamed FTMS Bike [11:22:33:44:55:66]").valid());
    EXPECT_FALSE(parseGymUnnamedFtms("Unnamed FTMS Rower [11:22:33:44:55:66]").valid());
    EXPECT_FALSE(parseGymUnnamedFtms("Unnamed FTMS Elliptical [11:22:33:44:55:66]").valid());
}
