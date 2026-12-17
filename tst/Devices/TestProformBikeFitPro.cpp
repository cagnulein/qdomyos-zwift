#include "devices/proformbike/proformbikefitpro.h"
#include <gtest/gtest.h>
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
} // namespace
