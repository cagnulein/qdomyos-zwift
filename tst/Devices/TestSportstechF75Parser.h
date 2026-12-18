#pragma once

#include <gtest/gtest.h>
#include <QByteArray>

#include "devices/sportstechf75treadmill/sportstechf75treadmill.h"

TEST(SportstechF75ParserTest, BuildsCommandFrames) {
    EXPECT_EQ(sportstechf75treadmill::commandFrame(0x00, 0, 0), QByteArray::fromHex("fb 00 00 00 00 fc"));
    EXPECT_EQ(sportstechf75treadmill::commandFrame(0xA2, 0, 3), QByteArray::fromHex("fb a2 00 03 a5 fc"));
}

TEST(SportstechF75ParserTest, BuildsRunningFrameFromTheTesterLog) {
    // 1.0 km/h, incline 0, as written by QZ in the tester's startup log.
    EXPECT_EQ(sportstechf75treadmill::runningProtocolFrame(10, 0),
              QByteArray::fromHex("fb a0 00 00 00 00 00 00 0a 00 aa fc"));
}

TEST(SportstechF75ParserTest, KeepsZeroSpeedForTheStopPathOnly) {
    EXPECT_EQ(sportstechf75treadmill::runningProtocolFrame(0, 0),
              QByteArray::fromHex("fb a0 00 00 00 00 00 00 0a 00 aa fc"));
    EXPECT_EQ(sportstechf75treadmill::runningProtocolFrame(0, 0xFF, true),
              QByteArray::fromHex("fb a0 00 00 00 00 00 00 00 ff 9f fc"));
}

TEST(SportstechF75ParserTest, BuildsStartupFrame) {
    EXPECT_EQ(sportstechf75treadmill::startupFrame(),
              QByteArray::fromHex("fb 5a 20 00 00 00 00 00 00 00 00 00 00 00 00 7a fc"));
}

// Frames from the tester's startup log and the captures quoted in the driver comments.
TEST(SportstechF75ParserTest, DecodesObservedKeyFrames) {
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 67 68 fe")), 0x67); // Start
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 68 69 fe")), 0x68); // Stop
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 0a 2e fe")), 0x0A); // Incline+
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 2f 70 fe")), 0x2F); // Speed 4
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 0f 30 fe")), 0x0F); // Speed+
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 0c 2d fe")), 0x0C); // Home
}

TEST(SportstechF75ParserTest, RejectsInvalidKeyFrames) {
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 0f 31 fe")), -1); // checksum
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 02 0f 31 fe")), -1); // payload
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 60 00 0a 6a fe")), -1); // telemetry
    EXPECT_EQ(sportstechf75treadmill::keyFromFrame(QByteArray::fromHex("fd 20 01 0f 30")), -1);    // short
}

TEST(SportstechF75ParserTest, IntegratesDistanceFromSpeed) {
    EXPECT_DOUBLE_EQ(sportstechf75treadmill::distanceIncrement(6.0, 600000), 1.0);
    EXPECT_DOUBLE_EQ(sportstechf75treadmill::distanceIncrement(10.0, 100), 10.0 / 36000.0);
    EXPECT_EQ(sportstechf75treadmill::distanceIncrement(0.0, 1000), 0.0);
    EXPECT_EQ(sportstechf75treadmill::distanceIncrement(10.0, -5), 0.0);
}
