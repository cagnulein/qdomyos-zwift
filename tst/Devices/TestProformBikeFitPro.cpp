#include "devices/proformbike/proformbikefitpro.h"
#include <gtest/gtest.h>
#include "ProformBikeH25xReplay.h"
#include <sstream>
#include <string>

namespace {
using namespace ProformBikeFitPro;
using Result = ReadSession::Result;

Bytes hex(const char *text) {
    std::istringstream input(text);
    Bytes bytes;
    for (unsigned value; input >> std::hex >> value;)
        bytes.push_back(static_cast<uint8_t>(value));
    return bytes;
}

// Produce a valid reply with only the fields needed by the test. The customer
// capture's identifying discovery fields and the HCI log are kept out of the repo.
Bytes reply(uint8_t opcode, const Bytes &content = {}) {
    Bytes frame{bikeFamily, static_cast<uint8_t>(content.size() + 5), opcode, success};
    frame.insert(frame.end(), content.begin(), content.end());
    frame.push_back(checksum(frame, frame.size()));
    return frame;
}

Bytes deviceInfo(uint8_t equipment, const Bytes &capabilities) {
    Bytes info{equipment, 0, 0, 0, 0, 0, 0, 0, static_cast<uint8_t>(capabilities.size())};
    info.insert(info.end(), capabilities.begin(), capabilities.end());
    return reply(0x81, info);
}

void passDiscovery(ReadSession &session, const Bytes &info) {
    ASSERT_EQ(session.onReply(info), Result::Accepted);
    for (auto opcode : {0x80, 0x88, 0x82, 0x84})
        ASSERT_EQ(session.onReply(reply(opcode)), Result::Accepted);
}

// A moving read-only poll reply from PFEX52915.0, issue #6048.
const Bytes legacyTelemetry = hex("07 2f 02 02 d0 07 00 00 cc 00 00 00 45 00 46 00 00 01 05 50 01 00 "
                                  "00 02 50 01 e0 00 50 01 00 00 64 d0 3f 00 00 00 00 00 2c 01 00 00 b4 00 97");

TEST(ProformBikeFitPro, Pfex52915ReadOnlySessionMatchesCapturedPolls) {
    ReadSession session;
    EXPECT_EQ(session.request(), encode(2, 0x81));

    passDiscovery(session, deviceInfo(0x4a, hex("bc ff fd c3 fc ff ca 94 e7 07 f8")));
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, hex("00 09 00 10 00 c0 1c 4c 00 00 e0")));
    EXPECT_EQ(session.onReply(hex("07 1e 02 02 01 70 17 50 00 03 00 78 00 00 14 ba 30 2c 01 "
                                  "27 91 01 00 65 fa 02 00 b4 00 75")), Result::Accepted);
    EXPECT_EQ(session.maxResistance, 20u);
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, hex("00 09 3c 9e 71 00 00 40 40 00 80")));

    EXPECT_EQ(session.onReply(legacyTelemetry), Result::Metrics);
    EXPECT_EQ(session.telemetry.cadence, 69u);
    EXPECT_EQ(session.telemetry.watts, 0u);
    EXPECT_EQ(session.resistanceLevel(), 4u);
    EXPECT_DOUBLE_EQ(session.speedKph(), 22.4);

    EXPECT_EQ(session.request(), encode(bikeFamily, readData, hex("00 01 80")));
    EXPECT_EQ(session.onReply(legacyTelemetry), Result::Ignore);
    EXPECT_EQ(session.onReply(reply(readData, Bytes(14, 0))), Result::Accepted);
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, hex("00 09 3c 9e 71 00 00 40 40 00 80")));
}

TEST(ProformBikeFitPro, AcceptsPaddedBikeReplyAndRejectsBadChecksumOrMissingFragment) {
    const Chunks captured{
        hex("fe 02 4a 06 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00"),
        hex("00 12 01 04 02 2f 07 2f 02 02 d0 07 00 00 cc 00 00 00 45 00"),
        hex("01 12 46 00 00 01 05 50 01 00 00 02 50 01 e0 00 50 01 00 00"),
        hex("02 12 64 d0 3f 00 00 00 00 00 2c 01 00 00 b4 00 97 00 00 00"),
        hex("03 12 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00"),
        hex("ff 02 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00"),
    };
    ReplyAssembler assembler;
    for (std::size_t i = 0; i < captured.size() - 1; ++i)
        ASSERT_TRUE(assembler.append(captured[i]).empty());
    EXPECT_EQ(assembler.append(captured.back()), legacyTelemetry);

    auto corrupted = captured;
    corrupted[3][16] ^= 1;
    for (const auto &chunk : corrupted)
        EXPECT_TRUE(assembler.append(chunk).empty());

    assembler.append(captured.front());
    for (std::size_t i = 2; i < captured.size(); ++i)
        EXPECT_TRUE(assembler.append(captured[i]).empty());
}

TEST(ProformBikeFitPro, StandardBikesKeepTheirNativeSpeedScale) {
    ReadSession session;
    passDiscovery(session, deviceInfo(0x53, hex("bc ff fd c3 fc ff ca 94 e7 07 f8 c0 d7 18 18")));
    EXPECT_EQ(session.request(),
              encode(bikeFamily, readData, hex("00 0f 00 10 00 c0 1c 4c 00 00 e0 00 00 00 10 00 08")));
    EXPECT_EQ(session.onReply(hex("07 20 02 02 02 70 17 64 00 03 00 58 02 01 14 ba 30 b4 00 "
                                  "ba 75 01 00 19 45 00 00 58 02 00 00 10")), Result::Accepted);
    EXPECT_EQ(session.request(),
              encode(bikeFamily, readData, hex("00 0d 3c 96 31 00 00 40 40 00 80 00 00 00 85")));
    EXPECT_EQ(session.onReply(hex("07 2d 02 02 f4 01 30 00 5c 01 00 00 2c 00 64 00 00 00 00 02 62 00 "
                                  "ac 05 62 00 00 00 bf f1 0d 00 b4 00 36 00 58 02 00 00 24 00 00 00 e6")),
              Result::Metrics);
    EXPECT_EQ(session.telemetry.cadence, 44u);
    EXPECT_EQ(session.telemetry.watts, 48u);
    EXPECT_EQ(session.resistanceLevel(), 1u);
    EXPECT_DOUBLE_EQ(session.speedKph(), 14.52);
}

TEST(ProformBikeFitPro, RefusesNonBikeFamiliesAndMissingCadenceCapability) {
    ReadSession session;
    auto foreign = deviceInfo(0x4a, hex("bc ff fd c3 fc ff ca 94 e7 07 f8"));
    foreign[0] = 4;
    foreign.back() = checksum(foreign, foreign.size() - 1);
    EXPECT_EQ(session.onReply(foreign), Result::Unsupported);
    EXPECT_EQ(session.onReply(deviceInfo(0x4a, hex("9c ff fd c3 fc ff ca 94 e7 07 f8"))), Result::Unsupported);
    EXPECT_EQ(session.request(), encode(2, 0x81));
}

// #6642: real replies from the H25X, with only unused BLE padding removed.
// Discovery is synthetic because the customer log starts after connection.
void controlDiscovery(ReadSession &session, unsigned version = 207) {
    ASSERT_EQ(session.onReply(deviceInfo(0x53, hex("bc ff fd c3 fc ff ca 94 e7 07 f8 c0 d7 18 18"))), Result::Accepted);
    ASSERT_EQ(session.onReply(reply(0x80)), Result::Accepted);
    ASSERT_EQ(session.onReply(reply(0x88)), Result::Accepted);
    ASSERT_EQ(session.onReply(reply(0x82, hex("00 00 00 01 00 00 00 02 00 00 00"))), Result::Accepted);
    ASSERT_EQ(session.onReply(reply(0x84, {0x53, static_cast<uint8_t>(version), 0})), Result::Accepted);
    ASSERT_EQ(session.onReply(hex("07 20 02 02 02 70 17 64 00 03 00 58 02 01 14 ba 30 b4 00 "
                                  "ba 75 01 00 19 45 00 00 58 02 00 00 10")), Result::Accepted);
}

TEST(ProformBikeFitPro, H25XSecurityBlockReplayAndManualResistance) {
    const Chunks blocked{hex("fe 02 09 02"), hex("ff 09 01 04 02 05 07 05 02 08 16")};
    const Chunks manual{hex("fe 02 31 04"),
        hex("00 12 01 04 02 2d 07 2d 02 02 e8 03 42 00 76 00 00 00 3b 00"),
        hex("01 12 46 00 00 00 00 0a 00 00 6f 07 14 01 00 00 4c 79 03 00"),
        hex("ff 0d 2c 01 00 00 b4 00 00 00 00 00 00 00 9a")};
    // The four writes in the log got this identical reply. Replay each as
    // an independent in-flight write, not four retries after a rejection.
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        ReadSession session;
        controlDiscovery(session);
        EXPECT_FALSE(session.queueResistance(2));
        EXPECT_EQ(session.request().front()[2], 44u); // 4-byte prefix + 40-byte unlock frame
        ASSERT_EQ(session.onReply(reply(0x90)), Result::Accepted);
        EXPECT_TRUE(session.canControlResistance());
        EXPECT_TRUE(session.queueResistance(2));
        EXPECT_EQ(session.request(), encode(bikeFamily, readData, {1, 4, 0xe7, 3, 0}));
        ReplyAssembler assembler;
        ASSERT_TRUE(assembler.append(blocked.front()).empty());
        EXPECT_EQ(session.onReply(assembler.append(blocked.back())), Result::ControlRejected);
        EXPECT_FALSE(session.canControlResistance());
        EXPECT_FALSE(session.queueResistance(3));
        Bytes frame;
        for (const auto &chunk : manual)
            frame = assembler.append(chunk);
        ASSERT_EQ(session.onReply(frame), Result::Metrics);
        EXPECT_EQ(session.resistanceLevel(), 2u);
        EXPECT_EQ(session.telemetry.cadence, 59u);
        EXPECT_DOUBLE_EQ(session.speedKph(), 19.03);
    }
}

TEST(ProformBikeFitPro, UnlockRejectedAndOldFirmwareRemainReadOnly) {
    ReadSession session;
    controlDiscovery(session);
    auto rejection = reply(0x90);
    rejection[3] = 4;
    rejection.back() = checksum(rejection, rejection.size() - 1);
    EXPECT_EQ(session.onReply(rejection), Result::ControlRejected);
    EXPECT_FALSE(session.queueResistance(2));

    ReadSession old;
    controlDiscovery(old, 75);
    EXPECT_FALSE(old.canControlResistance());
    EXPECT_FALSE(old.queueResistance(2));
    EXPECT_EQ(old.request(), encode(bikeFamily, readData, hex("00 0d 3c 96 31 00 00 40 40 00 80 00 00 00 85")));
}

TEST(ProformBikeFitPro, ValidUnlockAllowsBoundedWritesWithoutChangingReadback) {
    ReadSession session;
    controlDiscovery(session);
    ASSERT_EQ(session.onReply(reply(0x90)), Result::Accepted);
    EXPECT_FALSE(session.queueResistance(0));
    EXPECT_FALSE(session.queueResistance(21));
    ASSERT_TRUE(session.queueResistance(20));
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, {1, 4, 0x0f, 0x27, 0}));
    // Successful acknowledgement does not change the reported resistance.
    EXPECT_EQ(session.onReply(reply(readData)), Result::Accepted);
    EXPECT_EQ(session.resistanceLevel(), 1u);
    session = {};
    EXPECT_FALSE(session.canControlResistance());
}


// Exercise the real BLE fragment assembler, then the production session.
Bytes capturedReply(const char *packets) {
    ReplyAssembler assembler;
    std::istringstream input(packets);
    Bytes answer;
    for (std::string chunk; std::getline(input, chunk, '|');) {
        const auto frame = assembler.append(hex(chunk.c_str()));
        if (!frame.empty())
            answer = frame;
    }
    return answer;
}

void h25xCapturedDiscovery(ReadSession &session) {
    for (unsigned i = 0; i < 6; ++i)
        ASSERT_EQ(session.onReply(capturedReply(H25xReplay::genericStartup[i])), Result::Accepted);
    ASSERT_EQ(session.maxResistance, 20u);
    EXPECT_FALSE(session.canControlResistance());
    EXPECT_EQ(session.request().front()[2], 44u);
}

TEST(ProformBikeFitPro, H25xCapturedExtendedUnlockAndExactPoll) {
    ReadSession session;
    h25xCapturedDiscovery(session);
    const auto accepted = capturedReply(H25xReplay::genericStartup[6]);
    ASSERT_EQ(accepted, hex("07 06 90 02 08 a7"));
    auto corrupt = accepted;
    corrupt.back() ^= 1;
    EXPECT_EQ(session.onReply(corrupt), Result::Ignore);
    EXPECT_EQ(session.onReply(reply(0x90, {0x09})), Result::Ignore);
    EXPECT_FALSE(session.canControlResistance());
    ASSERT_EQ(session.onReply(accepted), Result::Accepted);
    EXPECT_TRUE(session.canControlResistance());
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, hex("00 0d 3c 96 31 00 00 40 40 00 80 00 00 00 85")));
    // Start polling with captured telemetry from the legacy profile. The generic
    // startup capture stops just after unlock; the combined sequence is offline.
    const auto telemetry = capturedReply(H25xReplay::legacy1500[1]);
    ASSERT_EQ(session.onReply(telemetry), Result::Metrics);
    EXPECT_EQ(session.resistanceLevel(), 6u);
    ASSERT_TRUE(session.queueResistance(4));
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, {1, 4, 0xcf, 0x07, 0}));
    // A six-byte status reply must never be treated as a resistance ACK.
    EXPECT_EQ(session.onReply(reply(readData, {0x08})), Result::Ignore);
    EXPECT_EQ(session.onReply(telemetry), Result::Ignore);
    EXPECT_TRUE(session.canControlResistance());
    EXPECT_EQ(session.onReply(reply(readData)), Result::Accepted);
    EXPECT_EQ(session.resistanceLevel(), 6u);
}

template <std::size_t N>
void replayH25xLegacy(const char *const (&packets)[N], unsigned expectedSamples,
                      unsigned expectedBlocked, unsigned minLevel, unsigned maxLevel) {
    ReadSession session;
    h25xCapturedDiscovery(session);
    // Previous log starts after connection; use its own rejection if present,
    // otherwise the new legacy capture's observed rejection.
    const auto rejected = capturedReply(H25xReplay::legacy1500[0]);
    ASSERT_EQ(rejected, hex("07 05 90 04 a0"));
    ASSERT_EQ(session.onReply(rejected), Result::ControlRejected);
    unsigned samples = 0, blocked = 0, minimum = 100, maximum = 0;
    for (auto packet : packets) {
        auto frame = capturedReply(packet);
        ASSERT_FALSE(frame.empty());
        if (frame[2] == 0x90) {
            EXPECT_EQ(frame, rejected);
            continue;
        }
        if (frame.size() == 5) {
            EXPECT_EQ(frame, hex("07 05 02 08 16"));
            ++blocked;
            EXPECT_FALSE(session.queueResistance(2));
            continue;
        }
        ASSERT_EQ(session.onReply(frame), Result::Metrics);
        ++samples;
        minimum = std::min(minimum, session.resistanceLevel());
        maximum = std::max(maximum, session.resistanceLevel());
        EXPECT_FALSE(session.canControlResistance());
    }
    EXPECT_EQ(samples, expectedSamples);
    EXPECT_EQ(blocked, expectedBlocked);
    EXPECT_EQ(minimum, minLevel);
    EXPECT_EQ(maximum, maxLevel);
}

TEST(ProformBikeFitPro, H25xNewAndPreviousLegacyCapturedPolls) {
    replayH25xLegacy(H25xReplay::legacy1500, 40, 5, 3, 6);
    replayH25xLegacy(H25xReplay::legacy1000, 1458, 4, 1, 10);
}

TEST(ProformBikeFitPro, OtherEquipment50BitmapKeepsExistingPoll) {
    ReadSession session;
    const auto caps = hex("bc ff fd c3 fc ff ca 94 e7 07 f8 c0 d7 18 18");
    passDiscovery(session, deviceInfo(0x50, caps));
    // The configuration remains read-only in this synthetic old-firmware case.
    auto limits = hex("07 1f 02 02 03 70 17 50 00 03 00 78 00 00 14 ba 30 2c 01 a8 fd 06 00 33 47 01 00 b4 00 00 84");
    ASSERT_EQ(session.onReply(limits), Result::Accepted);
    EXPECT_FALSE(session.canControlResistance());
    EXPECT_EQ(session.request(), encode(bikeFamily, readData, hex("00 0d 3c 9e 31 00 00 40 40 00 80 00 00 00 85")));
}

} // namespace
