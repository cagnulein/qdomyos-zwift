#pragma once

#include <gtest/gtest.h>
#include <QByteArray>

#include "devices/bowflext216treadmill/bowflext216treadmill.h"

// Notifications of the a46a4a80 characteristic from the BOWFLEX T128 debug logs in issue 3421
TEST(BowflexT216TreadmillParserTest, DecodesT128Inclination) {
    const QByteArray max = QByteArray::fromHex("a9 01 5a b1 5c 00 62 0f 61 43 00 5e b4 00 5f 00 60 00 00 65");
    const QByteArray mid = QByteArray::fromHex("85 01 5a 00 5c 00 62 07 61 3d 00 5e 78 00 5f 00 60 00 00 65");

    EXPECT_EQ(bowflext216treadmill::inclinationFromT128T6Packet(max, 0.0), 15.0);
    EXPECT_EQ(bowflext216treadmill::inclinationFromT128T6Packet(mid, 0.0), 7.0);
}

// Two notifications of one record from the BOWFLEX T6 debug logs in issue 1064:
// only the second one carries the incline tag.
TEST(BowflexT216TreadmillParserTest, DecodesT6InclinationAndKeepsItWithoutTheTag) {
    const QByteArray first = QByteArray::fromHex("7f 34 00 c9 00 1f 28 01 19 01 7c 02 3c 06 00 3d 00 00 3e 00");
    const QByteArray second = QByteArray::fromHex("7f 00 5a 00 5c 00 62 01 61 30 00 5e 2c 01 5f 00 60 00 00 65");

    EXPECT_EQ(bowflext216treadmill::inclinationFromT128T6Packet(second, 0.0), 1.0);
    EXPECT_EQ(bowflext216treadmill::inclinationFromT128T6Packet(first, 4.0), 4.0);
}

// The T128 packet above with a negative incline (the app reads the value as a signed byte)
TEST(BowflexT216TreadmillParserTest, DecodesNegativeInclinationAsSignedByte) {
    const QByteArray packet = QByteArray::fromHex("85 01 5a 00 5c 00 62 fe 61 3d 00 5e 78 00 5f 00 60 00 00 65");

    EXPECT_EQ(bowflext216treadmill::inclinationFromT128T6Packet(packet, 0.0), -2.0);
}

TEST(BowflexT216TreadmillParserTest, KeepsInclinationOnShortPackets) {
    const QByteArray packet = QByteArray::fromHex("85 01 5a 00 5c 00 62");

    EXPECT_EQ(bowflext216treadmill::inclinationFromT128T6Packet(packet, 3.0), 3.0);
}
