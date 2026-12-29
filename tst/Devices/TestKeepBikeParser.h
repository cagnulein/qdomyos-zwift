#pragma once

#include <gtest/gtest.h>
#include <QByteArray>
#include <QString>

#include "devices/keepbike/keepbike.h"

TEST(KeepBikeNewProtocolRegressionTest, LoggedMetricsFrameHasValidEnvelopeAndCrc) {
    const QByteArray packet = QByteArray::fromHex(
        "a5a5a01c2600ef2332165545c2debc04000001b53130362f37ff08e1abf6d006101118032801303a381740033ae1");

    EXPECT_TRUE(keepbike::isNewProtocolFrame(packet));
    EXPECT_EQ(keepbike::newProtocolCrc(packet.left(packet.length() - 2)), 0xe13a);
}

TEST(KeepBikeNewProtocolRegressionTest, MetricsComeFromLoggedProtobufPayload) {
    const QByteArray packet = QByteArray::fromHex(
        "a5a5a01c2600ef2332165545c2debc04000001b53130362f37ff08e1abf6d006101118032801303a381740033ae1");

    const keepbike::NewProtocolMetrics metrics = keepbike::parseNewProtocolMetricsFrame(packet);

    EXPECT_TRUE(metrics.valid);
    EXPECT_EQ(metrics.timestamp, 1780323809u);
    EXPECT_EQ(metrics.elapsed, 17);
    EXPECT_EQ(metrics.resistance, 1);
    EXPECT_EQ(metrics.cadence, 58);
    EXPECT_EQ(metrics.watt, 23);
    EXPECT_EQ(metrics.status, 3);
}

TEST(KeepBikeNewProtocolRegressionTest, ResistanceComesFromLoggedStatusFrame) {
    const QByteArray resistanceFourPacket = QByteArray::fromHex(
        "a5a5a0421600ef2332165545d88f6500000004b53130362f34ff08048272");
    const QByteArray resistanceOnePacket = QByteArray::fromHex(
        "a5a5a0441600ef2332165545d8906500000004b53130362f34ff0801e6be");
    const QByteArray commandStatusPacket = QByteArray::fromHex(
        "a5a5a02e2100ef2332165583fd43b48d000002b53130362f34ff080212094e4f20535441545553767f");

    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(resistanceFourPacket), 4);
    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(resistanceOnePacket), 1);
    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(commandStatusPacket), 2);
}

TEST(KeepBikeNewProtocolRegressionTest, BuildsResistanceWritePayload) {
    // 106/6 with protobuf field 1: the exact frame the official app sends to set a level.
    EXPECT_EQ(keepbike::buildNewProtocolResistancePayload(4),
              QByteArray::fromHex("02b53130362f36ff0804"));
    EXPECT_EQ(keepbike::buildNewProtocolResistancePayload(12),
              QByteArray::fromHex("02b53130362f36ff080c"));
}

TEST(KeepBikeNewProtocolRegressionTest, RejectsCorruptMetricsFrame) {
    QByteArray packet = QByteArray::fromHex(
        "a5a5a01c2600ef2332165545c2debc04000001b53130362f37ff08e1abf6d006101118032801303a381740033ae1");
    packet[packet.length() - 1] = static_cast<char>(0x00);

    EXPECT_FALSE(keepbike::isNewProtocolFrame(packet));
    EXPECT_FALSE(keepbike::parseNewProtocolMetricsFrame(packet).valid);
}

TEST(KeepBikeNewProtocolRegressionTest, BuildsFramesWithValidNewProtocolCrc) {
    const QByteArray frame =
        keepbike::buildNewProtocolFrame(0x00a0, 0x04c4c2, QByteArray::fromHex("01b53130362f37"));

    EXPECT_TRUE(keepbike::isNewProtocolFrame(frame));
    EXPECT_TRUE(frame.startsWith(QByteArray::fromHex("a5a5a00013003216ef235501c2c4040000")));
}

TEST(KeepBikeNewProtocolRegressionTest, ResistanceWriteFrameUsesCommandType) {
    const QByteArray frame = keepbike::buildNewProtocolFrame(
        0x36a0, 0x04d7f9c2, keepbike::buildNewProtocolResistancePayload(4));

    EXPECT_TRUE(keepbike::isNewProtocolFrame(frame));
    // Type 0x03 = command the bike has to execute and ack, not 0x01 = plain query.
    EXPECT_TRUE(frame.startsWith(QByteArray::fromHex("a5a5a03616003216ef235503c2f9d7040000")));
    EXPECT_TRUE(frame.contains(QByteArray::fromHex("02b53130362f36ff0804")));
}

TEST(KeepBikeNewProtocolRegressionTest, SessionCountersReproduceOfficialCapture) {
    // Values taken from the HCI capture of the official app's start-up on a Keep C1 Mini.
    // 0x0d is 0x88 + frame index, 0x0e/0x0f is 0x077a + n and only grows on b5/b6 frames.
    quint16 counter = 0x077a;

    EXPECT_EQ(keepbike::newProtocolSessionValue(
                  QByteArray::fromHex("01b3312f31ff6134633664323438353562663930376300"), 0, counter),
              0x00008816u);
    EXPECT_EQ(counter, 0x077a);

    EXPECT_EQ(keepbike::newProtocolSessionValue(QByteArray::fromHex("01b3302f33"), 1, counter),
              0x000b8916u);
    EXPECT_EQ(counter, 0x077a);

    // Legacy "04 61 00 55" envelope keeps 0x0065 and does not advance the counter.
    EXPECT_EQ(keepbike::newProtocolSessionValue(QByteArray::fromHex("046100553130362f36"), 2, counter),
              0x00658a16u);
    EXPECT_EQ(counter, 0x077a);

    EXPECT_EQ(keepbike::newProtocolSessionValue(QByteArray::fromHex("02b53130362f33ff"), 3, counter),
              0x077a8b16u);
    EXPECT_EQ(counter, 0x077b);

    // First resistance write after the 24 start-up frames, as captured.
    counter = 0x078b;
    EXPECT_EQ(keepbike::newProtocolSessionValue(keepbike::buildNewProtocolResistancePayload(4), 24, counter),
              0x078ba016u);
}
