#pragma once

#include <gtest/gtest.h>
#include <QByteArray>

#include "devices/ultrasportbike/ultrasportbike.h"

// Frames captured from the Fitness Data app (btsnoop in issue 690, Ultrasport F-Bike 400B).
// Bytes 5-6 are the console speed in 0.1 km/h.

TEST(UltrasportBikeParserTest, DecodesSpeedInKilometersPerHour) {
    const QByteArray packet = QByteArray::fromHex("fc ac 03 00 0c 01 30 00 04 00 00 0f 00 00 00 11 10 ec");

    EXPECT_DOUBLE_EQ(ultrasportbike::GetSpeedFromPacket(packet), 30.4);
    EXPECT_DOUBLE_EQ(ultrasportbike::GetWattFromPacket(packet), 304.0);
}

TEST(UltrasportBikeParserTest, DecodesLowByteAbove127AsUnsigned) {
    const QByteArray packet = QByteArray::fromHex("fc ac 03 00 19 00 83 00 0d 00 00 2c 00 00 00 11 95 ec");

    EXPECT_DOUBLE_EQ(ultrasportbike::GetSpeedFromPacket(packet), 13.1);
    EXPECT_DOUBLE_EQ(ultrasportbike::GetWattFromPacket(packet), 131.0);
}

TEST(UltrasportBikeParserTest, DecodesStoppedBike) {
    const QByteArray packet = QByteArray::fromHex("fc ac 03 00 1d 00 00 00 0d 00 00 2c 00 00 00 00 05 ec");

    EXPECT_DOUBLE_EQ(ultrasportbike::GetSpeedFromPacket(packet), 0.0);
    EXPECT_DOUBLE_EQ(ultrasportbike::GetWattFromPacket(packet), 0.0);
}

TEST(UltrasportBikeParserTest, RejectsShortPackets) {
    const QByteArray packet = QByteArray::fromHex("fc ac 03 00 19 00");

    EXPECT_DOUBLE_EQ(ultrasportbike::GetSpeedFromPacket(packet), 0.0);
    EXPECT_DOUBLE_EQ(ultrasportbike::GetWattFromPacket(packet), 0.0);
}
