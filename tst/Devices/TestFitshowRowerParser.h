#pragma once

#include "devices/fitshowrower/fitshowrower.h"
#include <gtest/gtest.h>

TEST(FitshowRowerParser, ParsesCapabilities) {
  const auto packet =
      fitshowrower::parsePacket(QByteArray::fromHex("024102000001004203"));
  ASSERT_TRUE(packet.valid);
  EXPECT_EQ(packet.maxResistance, 0);
  EXPECT_EQ(packet.maxIncline, 0);
}

TEST(FitshowRowerParser, ParsesIdleAndRunningMetrics) {
  const auto idle =
      fitshowrower::parsePacket(QByteArray::fromHex("0242004203"));
  ASSERT_TRUE(idle.valid);
  EXPECT_EQ(idle.status, 0);
  EXPECT_EQ(idle.cadence, 0);
  EXPECT_DOUBLE_EQ(idle.power, 0);

  const auto first = fitshowrower::parsePacket(
      QByteArray::fromHex("0242026100000d00006e0000004203"));
  ASSERT_TRUE(first.valid);
  EXPECT_EQ(first.cadence, 13);
  EXPECT_DOUBLE_EQ(first.power, 11.0);
  EXPECT_DOUBLE_EQ(11.0, fitshowrower::nativePower(QStringLiteral("FS-442900"), first));

  const auto second = fitshowrower::parsePacket(
      QByteArray::fromHex("024202ca00001b0000fa0000006b03"));
  ASSERT_TRUE(second.valid);
  EXPECT_EQ(second.cadence, 27);
  EXPECT_DOUBLE_EQ(second.power, 25.0);
  EXPECT_DOUBLE_EQ(25.0, fitshowrower::nativePower(QStringLiteral("FS-442900"), second));
}

TEST(FitshowRowerParser, ParsesCumulativeMetricsAndDistanceScaling) {
  const auto first = fitshowrower::parsePacket(
      QByteArray::fromHex("02430124000f8000000800e103"));
  ASSERT_TRUE(first.valid);
  EXPECT_EQ(first.elapsedSeconds, 36);
  EXPECT_EQ(first.distanceMeters, 150);
  EXPECT_DOUBLE_EQ(first.calories, 0);
  EXPECT_EQ(first.strokeCount, 8);

  const auto second = fitshowrower::parsePacket(
      QByteArray::fromHex("0243012e00118000000900f403"));
  ASSERT_TRUE(second.valid);
  EXPECT_EQ(second.elapsedSeconds, 46);
  EXPECT_EQ(second.distanceMeters, 170);
  EXPECT_EQ(second.strokeCount, 9);
}

TEST(FitshowRowerParser, RejectsBadChecksumAndTruncatedFrames) {
  EXPECT_FALSE(fitshowrower::parsePacket(
                   QByteArray::fromHex("0242026100000d00006e0000004303"))
                   .valid);
  EXPECT_FALSE(
      fitshowrower::parsePacket(QByteArray::fromHex("02420261")).valid);
}

TEST(FitshowRowerDetection, ClaimsFitshowNamesWhenSelected) {
  EXPECT_TRUE(
      fitshowrower::isFitshowRowerDeviceName(QStringLiteral("FS-442900")));
  EXPECT_TRUE(
      fitshowrower::isFitshowRowerDeviceName(QStringLiteral("fs-123456")));
  EXPECT_FALSE(
      fitshowrower::isFitshowRowerDeviceName(QStringLiteral("MRK-123456")));
}

TEST(FitshowRowerDistance, HoldsSpeedBetweenCoarseUpdatesAndExpires) {
    fitshowrower::DistanceTracker tracker;
    EXPECT_EQ(tracker.update(0, 0, true), 0u);
    EXPECT_EQ(tracker.update(10, 5000, true), 10u);
    EXPECT_DOUBLE_EQ(tracker.speed(5000), 7.2);
    EXPECT_EQ(tracker.update(10, 6000, true), 0u);
    EXPECT_DOUBLE_EQ(tracker.speed(6000), 7.2);
    EXPECT_EQ(tracker.update(20, 10000, true), 10u);
    EXPECT_DOUBLE_EQ(tracker.speed(10000), 7.2);
    EXPECT_DOUBLE_EQ(tracker.speed(20001), 0.0);
}

TEST(FitshowRowerDistance, ConsecutiveSessionsPauseResetAndReconnect) {
    fitshowrower::DistanceTracker tracker;
    EXPECT_EQ(tracker.update(0, 0, true), 0u);
    EXPECT_EQ(tracker.update(500, 300000, true), 500u);
    tracker.resetSpeed(); // Stop
    EXPECT_EQ(tracker.update(520, 310000, false), 0u);
    tracker.resetSpeed(); // Start, QZ separately resets the metric offset
    EXPECT_EQ(tracker.update(820, 500000, true), 300u);
    tracker.resetSpeed(); // Pause
    EXPECT_EQ(tracker.update(840, 510000, false), 0u);
    tracker.resetSpeed(); // Resume
    EXPECT_EQ(tracker.update(850, 515000, true), 10u);
    EXPECT_EQ(tracker.update(0, 520000, true), 0u);
    EXPECT_EQ(tracker.update(10, 525000, true), 10u);
    tracker.reconnect();
    EXPECT_EQ(tracker.update(500, 530000, true), 0u);
    EXPECT_EQ(tracker.update(510, 535000, true), 10u);
}


TEST(FitshowRowerPower, KeepsNativePowerExceptKnownUnreliableModel) {
    fitshowrower::Packet packet;
    packet.status = 0x02;
    packet.cadence = 21;
    packet.power = 19;
    EXPECT_DOUBLE_EQ(fitshowrower::nativePower(QStringLiteral("FS-4B6400"), packet), 0);
    EXPECT_DOUBLE_EQ(fitshowrower::nativePower(QStringLiteral("fs-4b6400"), packet), 0);
    packet.power = 125;
    EXPECT_DOUBLE_EQ(fitshowrower::nativePower(QStringLiteral("FS-442900"), packet), 125);
    packet.status = 0;
    EXPECT_DOUBLE_EQ(fitshowrower::nativePower(QStringLiteral("FS-442900"), packet), 0);
}

TEST(FitshowRowerStrokeTracker, CounterOnlyCadenceExpiresAndResumes) {
    fitshowrower::StrokeTracker tracker;
    EXPECT_EQ(tracker.update(0, 0, true), 0u);
    EXPECT_EQ(tracker.update(1, 20000, true), 1u);
    EXPECT_TRUE(tracker.active(20000));
    EXPECT_DOUBLE_EQ(tracker.cadence(20000), 0);
    EXPECT_EQ(tracker.update(1, 21000, true), 0u);
    EXPECT_EQ(tracker.update(2, 23000, true), 1u);
    EXPECT_DOUBLE_EQ(tracker.cadence(23000), 20);
    EXPECT_DOUBLE_EQ(tracker.cadence(30000), 20);
    EXPECT_FALSE(tracker.active(31001));
    EXPECT_DOUBLE_EQ(tracker.cadence(31001), 0);
    EXPECT_EQ(tracker.update(3, 40000, true), 1u);
    EXPECT_DOUBLE_EQ(tracker.cadence(40000), 0);
    EXPECT_EQ(tracker.update(4, 43000, true), 1u);
    EXPECT_DOUBLE_EQ(tracker.cadence(43000), 20);
}

TEST(FitshowRowerStrokeTracker, WorkoutPauseCounterResetAndReconnect) {
    fitshowrower::StrokeTracker tracker;
    EXPECT_EQ(tracker.update(22, 1000, true), 0u);
    EXPECT_EQ(tracker.update(23, 4000, true), 1u);
    tracker.resetRate(); // clearStats preserves the hardware baseline
    EXPECT_EQ(tracker.update(23, 5000, true), 0u);
    EXPECT_EQ(tracker.update(24, 7000, true), 1u);
    EXPECT_EQ(tracker.update(26, 9000, false), 0u);
    EXPECT_FALSE(tracker.active(9000));
    EXPECT_EQ(tracker.update(27, 12000, true), 1u);
    EXPECT_EQ(tracker.update(0, 13000, true), 0u);
    EXPECT_EQ(tracker.update(1, 16000, true), 1u);
    tracker.reconnect();
    EXPECT_EQ(tracker.update(100, 20000, true), 0u);
    EXPECT_EQ(tracker.update(101, 23000, true), 1u);
}

TEST(FitshowRowerParser, ReplaysConsoleResetBeforeFirstStroke) {
    // FS-4B6400: stale total on connect, reset, then the first strokes.
    fitshowrower::StrokeTracker strokes;
    fitshowrower::DistanceTracker distance;
    int total = 0;
    int meters = 0;
    const struct { qint64 ms; const char *hex; int count; } frames[] = {
        {0, "024301f10011805e0147003a03", 0},
        {2589, "0243010100008000000000c303", 0},
        {3639, "0243010200008000000000c003", 0},
        {4510, "0243010300008000000100c003", 1},
        {7511, "024301060000800a000200cc03", 2},
    };
    for (const auto &frame : frames) {
        const auto packet = fitshowrower::parsePacket(QByteArray::fromHex(frame.hex));
        ASSERT_TRUE(packet.valid);
        total += strokes.update(packet.strokeCount, frame.ms, true);
        meters += distance.update(packet.distanceMeters, frame.ms, true);
        EXPECT_EQ(frame.count, total);
        EXPECT_EQ(0, meters);
    }
    EXPECT_NEAR(20.0, strokes.cadence(7511), 0.01);
    const auto sample = fitshowrower::parsePacket(QByteArray::fromHex("0242029d0000150000be0000007603"));
    ASSERT_TRUE(sample.valid);
    EXPECT_EQ(21, sample.cadence);
    EXPECT_DOUBLE_EQ(19, sample.power);
    EXPECT_DOUBLE_EQ(0, fitshowrower::nativePower(QStringLiteral("FS-4B6400"), sample));
}
