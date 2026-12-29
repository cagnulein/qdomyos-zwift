#pragma once

#include <gtest/gtest.h>
#include <QByteArray>

#include "devices/chronobike/chronobike.h"

// Frames from the debug log in issue 408 (CHRONO console, ~21 km/h, 69-91 W).

TEST(ChronoBikeParserTest, DecodesCadenceBeforeTheLowByteWraps) {
    // bytes 8-9 = f8 02 -> 760 -> 76.0 rpm (byte 8 / 2 gave 124)
    const QByteArray packet = QByteArray::fromHex("53 59 16 13 00 00 4c 08 f8 02 6a 00 00 01 00 01 00 4c 00");

    EXPECT_DOUBLE_EQ(chronobike::cadenceFromPacket(packet), 76.0);
}

TEST(ChronoBikeParserTest, DecodesCadenceAfterTheLowByteWraps) {
    // bytes 8-9 = 02 03 -> 770 -> 77.0 rpm (byte 8 / 2 gave 1)
    const QByteArray packet = QByteArray::fromHex("53 59 16 14 00 00 ae 08 02 03 71 00 00 01 00 01 00 57 00");

    EXPECT_DOUBLE_EQ(chronobike::cadenceFromPacket(packet), 77.0);
}

TEST(ChronoBikeParserTest, DecodesCadenceAt80Rpm) {
    // bytes 8-9 = 20 03 -> 800 -> 80.0 rpm (byte 8 / 2 gave 16)
    const QByteArray packet = QByteArray::fromHex("53 59 16 18 00 00 82 08 20 03 89 00 00 01 00 01 00 52 00");

    EXPECT_DOUBLE_EQ(chronobike::cadenceFromPacket(packet), 80.0);
}

TEST(ChronoBikeParserTest, RejectsShortPackets) {
    const QByteArray packet = QByteArray::fromHex("53 59 16 13 00 00 4c 08 f8");

    EXPECT_EQ(chronobike::cadenceFromPacket(packet), 0.0);
}
