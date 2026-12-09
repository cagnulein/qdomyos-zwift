#include "devices/eliterealaxiomusb/realaxiomprotocol.h"
#include <gtest/gtest.h>

TEST(EliteRealAxiomProtocol, DecodesPeriodsAtKnownPedalingSpeed) {
    EXPECT_NEAR(RealAxiomProtocol::speedKph(746), 23.0, 0.1);
    EXPECT_NEAR(RealAxiomProtocol::cadenceRpm(1017), 59.0, 0.1);
    EXPECT_EQ(RealAxiomProtocol::speedKph(0xffff), 0);
    EXPECT_EQ(RealAxiomProtocol::cadenceRpm(0xffff), 0);
    EXPECT_EQ(RealAxiomProtocol::speedKph(0), 0);
    EXPECT_EQ(RealAxiomProtocol::cadenceRpm(0), 0);
}

TEST(EliteRealAxiomProtocol, EncodesAndBoundsObservedResistanceLevels) {
    const std::array<char, 6> levelOne{char(0xf0), 1, 0x00, 0, 0, char(0xf7)};
    const std::array<char, 6> levelTwo{char(0xf0), 1, 0x11, 0, 0, char(0xf7)};
    const std::array<char, 6> levelThree{char(0xf0), 1, 0x22, 0, 0, char(0xf7)};
    const std::array<char, 6> levelFive{char(0xf0), 1, 0x44, 0, 0, char(0xf7)};
    EXPECT_EQ(RealAxiomProtocol::levelCommand(0), levelOne);
    EXPECT_EQ(RealAxiomProtocol::levelCommand(1), levelOne);
    EXPECT_EQ(RealAxiomProtocol::levelCommand(2), levelTwo);
    EXPECT_EQ(RealAxiomProtocol::levelCommand(3), levelThree);
    EXPECT_EQ(RealAxiomProtocol::levelCommand(5), levelFive);
    EXPECT_EQ(RealAxiomProtocol::levelCommand(16), levelFive);
}
