#include "devices/soleelliptical/soleprofile.h"
#include <gtest/gtest.h>
#include <array>
#include <limits>

TEST(SoleProfile, E95CustomerProfile) {
    const std::array<uint8_t, 9> expected{{0x5b, 0x06, 0x07, 0x01, 0x42, 0x00, 0xcd, 0x4b, 0x5d}};
    EXPECT_EQ(SoleProfile::makePacket(true, false, 66, 92.98654643430615, 190.5), expected);
}

TEST(SoleProfile, FemaleAndWeightAbove255Pounds) {
    const std::array<uint8_t, 9> expected{{0x5b, 0x06, 0x07, 0x02, 0x28, 0x01, 0x2c, 0x43, 0x5d}};
    EXPECT_EQ(SoleProfile::makePacket(true, true, 40, 300.0 / 2.20462, 170.18), expected);
}

TEST(SoleProfile, LegacyModeRetainsFixedFieldsAndUsesBothWeightBytes) {
    const std::array<uint8_t, 9> expected{{0x5b, 0x06, 0x07, 0x01, 0x28, 0x01, 0x2c, 0xaa, 0x5d}};
    EXPECT_EQ(SoleProfile::makePacket(false, true, 40, 300.0 / 2.20462, 170.18), expected);
}

TEST(SoleProfile, BoundsInvalidInputs) {
    const auto packet = SoleProfile::makePacket(true, false, 300, -1, std::numeric_limits<double>::quiet_NaN());
    EXPECT_EQ(packet[4], 255);
    EXPECT_EQ(packet[5], 0);
    EXPECT_EQ(packet[6], 0);
    EXPECT_EQ(packet[7], 0);
}
