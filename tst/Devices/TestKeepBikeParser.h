#pragma once

#include <gtest/gtest.h>
#include <QByteArray>
#include <QString>

#include <cstdint>
#include <string>

#include "devices/keepbike/keepbike.h"

namespace {

uint32_t frameSession(const KeepBikeProtocol::Bytes &frame) {
    return static_cast<uint32_t>(frame[12]) |
           (static_cast<uint32_t>(frame[13]) << 8) |
           (static_cast<uint32_t>(frame[14]) << 16) |
           (static_cast<uint32_t>(frame[15]) << 24);
}

void expectBytesHex(const KeepBikeProtocol::Bytes &actual, const char *expectedHex) {
    EXPECT_EQ(KeepBikeProtocol::toHex(actual), std::string(expectedHex));
}

// 收到的通知帧使用 ef23321655 报文头，与发送帧的 3216ef2355 不同。
KeepBikeProtocol::Bytes makeIncomingFrame(const KeepBikeProtocol::Bytes &payload) {
    KeepBikeProtocol::Bytes body = KeepBikeProtocol::fromHex("ef2332165545d89065000000");
    body.insert(body.end(), payload.begin(), payload.end());
    KeepBikeProtocol::Bytes frame;
    frame.push_back(0xa5);
    frame.push_back(0xa5);
    frame.push_back(0xa0);
    frame.push_back(0x00);
    frame.push_back(static_cast<uint8_t>(body.size() & 0xff));
    frame.push_back(static_cast<uint8_t>((body.size() >> 8) & 0xff));
    frame.insert(frame.end(), body.begin(), body.end());
    const uint16_t crc = KeepBikeProtocol::crc16(frame);
    frame.push_back(static_cast<uint8_t>(crc & 0xff));
    frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xff));
    return frame;
}

QByteArray notificationFrame(const char *payloadHex) {
    const KeepBikeProtocol::Bytes frame = makeIncomingFrame(KeepBikeProtocol::fromHex(payloadHex));
    return QByteArray(reinterpret_cast<const char *>(frame.data()), static_cast<int>(frame.size()));
}

} // namespace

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

TEST(KeepBikeNewProtocolRegressionTest, BuildsLegacyResistanceWritePayload) {
    // 默认模式必须保持 master 原版 106/7 载荷与档位 × 1000 编码。
    EXPECT_EQ(keepbike::buildNewProtocolResistancePayload(4),
              QByteArray::fromHex("01b53130362f37ff20a01f"));
    EXPECT_EQ(keepbike::buildNewProtocolResistancePayload(12),
              QByteArray::fromHex("01b53130362f37ff20e05d"));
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

TEST(KeepBikeNewProtocolRegressionTest, LegacyResistanceWriteFrameUsesMasterQueryType) {
    const QByteArray frame = keepbike::buildNewProtocolFrame(
        0x36a0, 0x04d7f9c2, keepbike::buildNewProtocolResistancePayload(4));

    EXPECT_TRUE(keepbike::isNewProtocolFrame(frame));
    EXPECT_TRUE(frame.startsWith(QByteArray::fromHex("a5a5a03617003216ef235501c2f9d7040000")));
    EXPECT_TRUE(frame.contains(QByteArray::fromHex("01b53130362f37ff20a01f")));
}

TEST(KeepBikeNewProtocolRegressionTest, BuildsC1MiniResistanceWritePayload) {
    EXPECT_EQ(keepbike::buildNewProtocolC1MiniResistancePayload(4),
              QByteArray::fromHex("02b53130362f36ff0804"));
    EXPECT_EQ(keepbike::buildNewProtocolC1MiniResistancePayload(12),
              QByteArray::fromHex("02b53130362f36ff080c"));

    const QByteArray frame = keepbike::buildNewProtocolFrame(
        0x36a0, 0x04d7f9c2, keepbike::buildNewProtocolC1MiniResistancePayload(4), true);
    EXPECT_TRUE(keepbike::isNewProtocolFrame(frame));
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
    EXPECT_EQ(keepbike::newProtocolSessionValue(
                  keepbike::buildNewProtocolC1MiniResistancePayload(4), 24, counter),
              0x078ba016u);
}

TEST(KeepBikeNewProtocolRegressionTest, LegacyInitializationSequenceMatchesMaster) {
    const char *expectedPayloads[] = {
        "01b3312f31ff6134633664323438353566623930376300",
        "046100553130362f33ff0a18353966393532633231636633643130393064366138376333121066643265353031653665356464363230",
        "046100553130362f36",
        "046100553130362f34",
    };

    ASSERT_EQ(KeepBikeProtocol::initFrames(KeepBikeProtocol::Mode::Legacy).size(), 4u);
    KeepBikeProtocol::Session session(KeepBikeProtocol::Mode::Legacy);
    const uint32_t fixedSession = 0x04c4c2u;
    session.startInitialization(fixedSession);
    EXPECT_TRUE(session.initInProgress());
    EXPECT_FALSE(session.allowsOperationalCommands());

    for (size_t i = 0; i < 4; ++i) {
        const KeepBikeProtocol::BuiltInitFrame frame = session.nextInitFrame();
        ASSERT_TRUE(frame.valid);
        expectBytesHex(frame.payload, expectedPayloads[i]);
        EXPECT_TRUE(KeepBikeProtocol::isFrame(frame.frame));
        EXPECT_EQ(frameSession(frame.frame), fixedSession);
        EXPECT_EQ(frame.last, i == 3);
        session.completeInitFrame();
    }

    EXPECT_TRUE(session.initialized());
    EXPECT_TRUE(session.allowsOperationalCommands());
    EXPECT_EQ(session.sequence(), static_cast<uint16_t>(0x00a0 + 4 * 0x0100));

    const KeepBikeProtocol::Bytes poll =
        session.buildOperationalFrame(KeepBikeProtocol::fromHex("01b53130362f37"));
    ASSERT_TRUE(KeepBikeProtocol::isFrame(poll));
    EXPECT_EQ(frameSession(poll), fixedSession);
}

TEST(KeepBikeNewProtocolRegressionTest, C1MiniInitializationSequenceUsesGenericizedCaptureShape) {
    const char *expectedPayloads[] = {
        "01b3312f31ff3031323334353637383961626364656600",
        "01b3302f33",
        "046100553130362f36",
        "02b53130362f33ff0a183131313131313131313131313131313131313131313131311210323232323232323232323232323232321d0000784220d09fb0d806",
        "01b63130362f3133",
        "02b63130362f3231ff0a0431323030",
        "02b63130362f3231ff0a0433363030",
        "046100553130362f34",
        "046100553130362f34",
        "046100553130362f36",
        "01b53130362f34",
        "046100553130362f33ff0a18313131313131313131313131313131313131313131313131121032323232323232323232323232323232",
        "01b53130362f31",
        "01b53130362f31",
        "01b53130362f34",
        "01b63130362f3132",
        "03b53130362f38ff0802",
        "02b53130362f34ff0802",
        "01b63130362f3132",
        "01b53130362f38ff0802",
        "01b53130362f38ff08021801",
        "03b53130362f38ff0802",
        "01b63130362f3132",
        "01b53130362f37",
    };
    const uint32_t expectedSessions[] = {
        0x00008816u, 0x000b8916u, 0x00658a16u, 0x077a8b16u, 0x077b8c16u, 0x077c8d16u,
        0x077d8e16u, 0x00658f16u, 0x00659016u, 0x00659116u, 0x077e9216u, 0x00659316u,
        0x077f9416u, 0x07809516u, 0x07819616u, 0x07829716u, 0x07839816u, 0x07849916u,
        0x07859a16u, 0x07869b16u, 0x07879c16u, 0x07889d16u, 0x07899e16u, 0x078a9f16u,
    };

    ASSERT_EQ(KeepBikeProtocol::initFrames(KeepBikeProtocol::Mode::C1Mini).size(), 24u);
    KeepBikeProtocol::Session session(KeepBikeProtocol::Mode::C1Mini);
    session.startInitialization(0);

    for (size_t i = 0; i < 24; ++i) {
        ASSERT_TRUE(session.hasInitFrame()) << "frame " << i;
        const KeepBikeProtocol::BuiltInitFrame frame = session.nextInitFrame();
        ASSERT_TRUE(frame.valid) << "frame " << i;
        expectBytesHex(frame.payload, expectedPayloads[i]);
        EXPECT_TRUE(KeepBikeProtocol::isFrame(frame.frame)) << "frame " << i;
        EXPECT_EQ(frameSession(frame.frame), expectedSessions[i]) << "frame " << i;
        EXPECT_EQ(frame.last, i == 23) << "frame " << i;
        EXPECT_FALSE(session.allowsOperationalCommands()) << "frame " << i;

        session.completeInitFrame();
        if (i < 23) {
            EXPECT_TRUE(session.initInProgress()) << "frame " << i;
        } else {
            EXPECT_TRUE(session.initialized());
            EXPECT_TRUE(session.allowsOperationalCommands());
        }
    }

    EXPECT_EQ(session.sequence(), static_cast<uint16_t>(0x00a0 + 24 * 0x0100));
    EXPECT_EQ(session.frameIndex(), 24);
    EXPECT_EQ(session.sessionCounter(), 0x078b);
}

TEST(KeepBikeNewProtocolRegressionTest, OperationalCommandsBlockedUntilInitializationCompletes) {
    using Mode = KeepBikeProtocol::Mode;
    const KeepBikeProtocol::Bytes poll = KeepBikeProtocol::fromHex("01b53130362f37");
    const KeepBikeProtocol::Bytes resistance =
        KeepBikeProtocol::fromHex("02b53130362f36ff0804");

    KeepBikeProtocol::Session session(Mode::C1Mini);
    session.startInitialization(0);
    EXPECT_TRUE(session.buildOperationalFrame(poll).empty());
    EXPECT_TRUE(session.buildOperationalFrame(resistance).empty());

    for (int i = 0; i < 23; ++i) {
        ASSERT_TRUE(session.hasInitFrame());
        ASSERT_TRUE(session.nextInitFrame().valid);
        session.completeInitFrame();
        EXPECT_FALSE(session.allowsOperationalCommands());
        EXPECT_TRUE(session.buildOperationalFrame(poll).empty());
        EXPECT_TRUE(session.buildOperationalFrame(resistance).empty());
    }

    const KeepBikeProtocol::BuiltInitFrame last = session.nextInitFrame();
    ASSERT_TRUE(last.valid);
    EXPECT_TRUE(last.last);
    EXPECT_FALSE(session.allowsOperationalCommands());
    EXPECT_TRUE(session.buildOperationalFrame(resistance).empty());
    // 最后一帧写完前不能继续取下一帧，也不能发送任何普通命令。
    EXPECT_FALSE(session.nextInitFrame().valid);

    session.completeInitFrame();
    EXPECT_TRUE(session.allowsOperationalCommands());
    EXPECT_FALSE(session.buildOperationalFrame(poll).empty());
    EXPECT_FALSE(session.buildOperationalFrame(resistance).empty());
}

TEST(KeepBikeNewProtocolRegressionTest, C1MiniSessionRolloverAndResetOnReconnect) {
    using Mode = KeepBikeProtocol::Mode;
    const KeepBikeProtocol::Bytes resistancePayload =
        KeepBikeProtocol::fromHex("02b53130362f36ff0804");

    quint16 counter = 0xffff;
    EXPECT_EQ(KeepBikeProtocol::sessionValue(resistancePayload, 0, counter), 0xffff8816u);
    EXPECT_EQ(counter, 0x0000);
    EXPECT_EQ(KeepBikeProtocol::sessionValue(resistancePayload, 1, counter), 0x00008916u);
    EXPECT_EQ(counter, 0x0001);

    KeepBikeProtocol::Session session(Mode::C1Mini);
    session.startInitialization(0);
    KeepBikeProtocol::BuiltInitFrame first = session.nextInitFrame();
    ASSERT_TRUE(first.valid);
    session.completeInitFrame();

    // 重连时重新开始初始化，计数器和序列必须完全复位。
    session.startInitialization(0);
    EXPECT_FALSE(session.initialized());
    EXPECT_EQ(session.frameIndex(), 0);
    EXPECT_EQ(session.sessionCounter(), 0x077a);
    EXPECT_EQ(session.sequence(), 0x00a0);
    first = session.nextInitFrame();
    ASSERT_TRUE(first.valid);
    EXPECT_EQ(frameSession(first.frame), 0x00008816u);
}

TEST(KeepBikeNewProtocolRegressionTest, StaleInitializationCallbacksCannotAdvanceReconnectedSession) {
    using Mode = KeepBikeProtocol::Mode;
    KeepBikeProtocol::Session session(Mode::C1Mini);

    const uint64_t oldGeneration = session.startInitialization(0);
    const KeepBikeProtocol::BuiltInitFrame oldFrame = session.nextInitFrame(oldGeneration);
    ASSERT_TRUE(oldFrame.valid);
    EXPECT_EQ(oldFrame.generation, oldGeneration);

    // 重连重新开始初始化后，旧连接已排队的回调不能消费或完成新连接的帧。
    const uint64_t currentGeneration = session.startInitialization(0);
    EXPECT_NE(oldGeneration, currentGeneration);
    EXPECT_FALSE(session.isCurrentGeneration(oldGeneration));
    EXPECT_TRUE(session.isCurrentGeneration(currentGeneration));
    EXPECT_TRUE(session.hasInitFrame());
    EXPECT_FALSE(session.nextInitFrame(oldGeneration).valid);
    EXPECT_TRUE(session.hasInitFrame());
    EXPECT_FALSE(session.completeInitFrame(oldGeneration));
    EXPECT_TRUE(session.initInProgress());
    EXPECT_FALSE(session.allowsOperationalCommands());

    const KeepBikeProtocol::BuiltInitFrame restarted = session.nextInitFrame(currentGeneration);
    ASSERT_TRUE(restarted.valid);
    EXPECT_EQ(restarted.generation, currentGeneration);
    EXPECT_EQ(frameSession(restarted.frame), 0x00008816u);
    EXPECT_FALSE(session.completeInitFrame(oldGeneration));
    EXPECT_TRUE(session.initInProgress());
    EXPECT_FALSE(session.hasInitFrame());
    EXPECT_FALSE(session.allowsOperationalCommands());
    EXPECT_TRUE(session.completeInitFrame(currentGeneration));
    EXPECT_EQ(session.initStep(), 1);

    // 断线复位同样使当前 token 失效，重连后仍要重新走完整的初始化门禁。
    session.reset();
    EXPECT_FALSE(session.isCurrentGeneration(currentGeneration));
    EXPECT_FALSE(session.allowsOperationalCommands());
    EXPECT_TRUE(session.buildOperationalFrame(KeepBikeProtocol::fromHex("01b53130362f37")).empty());
}

TEST(KeepBikeNewProtocolRegressionTest, ResistanceLimitsFollowMode) {
    EXPECT_EQ(KeepBikeProtocol::maxResistance(KeepBikeProtocol::Mode::Legacy), 36);
    EXPECT_EQ(KeepBikeProtocol::maxResistance(KeepBikeProtocol::Mode::C1Mini), 18);
    EXPECT_EQ(KeepBikeProtocol::clampResistance(KeepBikeProtocol::Mode::Legacy, 0), 1);
    EXPECT_EQ(KeepBikeProtocol::clampResistance(KeepBikeProtocol::Mode::Legacy, 40), 36);
    EXPECT_EQ(KeepBikeProtocol::clampResistance(KeepBikeProtocol::Mode::C1Mini, 0), 1);
    EXPECT_EQ(KeepBikeProtocol::clampResistance(KeepBikeProtocol::Mode::C1Mini, 40), 18);
}

TEST(KeepBikeNewProtocolRegressionTest, MessageTypeRulesDifferByMode) {
    using Mode = KeepBikeProtocol::Mode;
    const KeepBikeProtocol::Bytes status34 = KeepBikeProtocol::fromHex("02b53130362f34ff0802");
    const KeepBikeProtocol::Bytes command36 = KeepBikeProtocol::fromHex("02b53130362f36ff0804");
    const KeepBikeProtocol::Bytes config38 = KeepBikeProtocol::fromHex("03b53130362f38ff0802");

    EXPECT_EQ(KeepBikeProtocol::messageType(Mode::Legacy, status34), 0x03);
    EXPECT_EQ(KeepBikeProtocol::messageType(Mode::Legacy, command36), 0x01);
    EXPECT_EQ(KeepBikeProtocol::messageType(Mode::C1Mini, command36), 0x03);
    EXPECT_EQ(KeepBikeProtocol::messageType(Mode::C1Mini, config38), 0x04);
}

TEST(KeepBikeNewProtocolRegressionTest, BothModesParseMetricsAndResistanceNotifications) {
    const QByteArray metricsPacket = QByteArray::fromHex(
        "a5a5a01c2600ef2332165545c2debc04000001b53130362f37ff08e1abf6d006101118032801303a381740033ae1");
    EXPECT_TRUE(keepbike::parseNewProtocolMetricsFrame(metricsPacket).valid);

    const QByteArray legacyResistancePacket = QByteArray::fromHex(
        "a5a5a0441600ef2332165545d8906500000004b53130362f34ff0801e6be");
    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(legacyResistancePacket, false), 1);
    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(legacyResistancePacket, true), 1);

    const QByteArray c1Resistance36Frame = notificationFrame("04b53130362f36ff0807");
    ASSERT_TRUE(keepbike::isNewProtocolFrame(c1Resistance36Frame));
    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(c1Resistance36Frame, true), 7);
    EXPECT_EQ(keepbike::parseNewProtocolResistanceFrame(c1Resistance36Frame, false), -1);
}

TEST(KeepBikeNewProtocolRegressionTest, RejectsMalformedResistanceResponses) {
    using Mode = KeepBikeProtocol::Mode;
    const Mode modes[] = {Mode::Legacy, Mode::C1Mini};
    for (const Mode mode : modes) {
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, {}), -1);
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, KeepBikeProtocol::fromHex("a5a5")), -1);

        const KeepBikeProtocol::Bytes validPayload = KeepBikeProtocol::fromHex(
            mode == Mode::Legacy ? "04b53130362f34ff0804" : "04b53130362f36ff0804");
        const KeepBikeProtocol::Bytes valid = makeIncomingFrame(validPayload);
        ASSERT_TRUE(KeepBikeProtocol::isFrame(valid));
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, valid), 4);

        KeepBikeProtocol::Bytes badCrc = valid;
        badCrc.back() ^= 0xff;
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, badCrc), -1);

        const KeepBikeProtocol::Bytes badPrefix =
            makeIncomingFrame(KeepBikeProtocol::fromHex("04b53130362f35ff0804"));
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, badPrefix), -1);

        const KeepBikeProtocol::Bytes noValue = makeIncomingFrame(KeepBikeProtocol::fromHex(
            mode == Mode::Legacy ? "04b53130362f34ff08" : "04b53130362f36ff08"));
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, noValue), -1);

        const KeepBikeProtocol::Bytes wrongWireType = makeIncomingFrame(KeepBikeProtocol::fromHex(
            mode == Mode::Legacy ? "04b53130362f34ff09" : "04b53130362f36ff09"));
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, wrongWireType), -1);

        const KeepBikeProtocol::Bytes emptyProtobuf = makeIncomingFrame(KeepBikeProtocol::fromHex(
            mode == Mode::Legacy ? "04b53130362f34ff" : "04b53130362f36ff"));
        EXPECT_EQ(KeepBikeProtocol::parseResistance(mode, emptyProtobuf), -1);
    }
}
