// SPDX-License-Identifier: GPL-3.0-or-later
#include "gtest/gtest.h"
#include "devices/nordictrackelliptical/fitproelliptical.h"
#include <string>

namespace {
using namespace FitProElliptical;
Bytes hex(const std::string &text) {
    Bytes bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 2)
        bytes.push_back(static_cast<uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
    return bytes;
}
// Customer capture, 2026-12-27. No address, serial request or user data.
const auto device = hex("061d810254010300000000000fbcfffdc3fcffca94e707f8c0d718188e");
const auto features = hex("061280020c4c4745434d4e544a40464f4110");
const auto commands = hex("060d880209829083718984954e");
const auto system = hex("06218202640001631d0000bdd1060022002ae8030024f400f4010000010200006b");
const auto version = hex("061c8402542600302e312e30363132323031372e30393038012a039f");
const auto limits = hex("061f0202027017a00003007800001628352c017a5500001a290000b4000033");
const auto baseline = hex("06300202000019000f00000020004600000000250000000225008f0225000000902e04002c011700b400000500000089");
const auto level3 = hex("063002025205280023000000230046000000002e000000022e00cb022e0000009a5b05002c011800b400000500000096");
const auto level6 = hex("06300202a40a3b00330000002600460000000036000000023600100336000000b49606002c011b00b4000005000000ca");
const auto level9 = hex("06300202f60f570041000000280046000000003c000000023c0028033c000000bba107002c011e00b40000050000008d");
const auto down6 = hex("06300202a40a3600580000002400460000000048000000024800d60248000000e6fa09002c012500b400000500000086");
const auto down3 = hex("063002025205300062000000270046000000004d000000024d001d034d0000008cd90a002c012700b400000500000015");

void discover(Session &s, const Bytes &info = device, const Bytes &ver = version) {
    ASSERT_EQ(encode(command(2, 0x81)), s.request());
    ASSERT_EQ(Session::Result::Accepted, s.onReply(info));
    ASSERT_EQ(encode(command(6, 0x80)), s.request());
    ASSERT_EQ(Session::Result::Accepted, s.onReply(features));
    ASSERT_EQ(Session::Result::Accepted, s.onReply(commands));
    ASSERT_EQ(Session::Result::Accepted, s.onReply(system));
    ASSERT_EQ(Session::Result::Accepted, s.onReply(ver));
    ASSERT_EQ(encode(hex("061302000d001000c01c4c0000e00000001050")), s.request());
    ASSERT_EQ(Session::Result::Accepted, s.onReply(limits));
    ASSERT_EQ(22u, s.maxResistance());
    ASSERT_EQ(encode(hex("061302000d3c9e3100004040008000000081b4")), s.request());
}

TEST(FitProEllipticalTest, CapturedManualLevelsAndNativeMetrics) {
    Session s;
    EXPECT_FALSE(s.requestLevel(3));
    discover(s);
    const Bytes frames[] = {baseline, level3, level6, level9, down6, down3};
    const unsigned levels[] = {1,3,6,9,6,3};
    const unsigned raw[] = {0,1362,2724,4086,2724,1362};
    const unsigned cadence[] = {32,35,38,40,36,39};
    const unsigned watts[] = {25,40,59,87,54,48};
    const double speed[] = {6.55,7.15,7.84,8.08,7.26,7.97};
    for (unsigned i=0; i<6; ++i) {
        ASSERT_EQ(Session::Result::Metrics, s.onReply(frames[i]));
        EXPECT_EQ(levels[i], s.resistance());
        EXPECT_EQ(raw[i], s.rawResistance());
        EXPECT_EQ(cadence[i], s.cadence());
        EXPECT_EQ(watts[i], s.watts());
        EXPECT_DOUBLE_EQ(speed[i], s.speedKph());
    }
}

TEST(FitProEllipticalTest, CapturedRejectionsKeepTelemetryAndBlockWrites) {
    Session s;
    discover(s);
    ASSERT_EQ(Session::Result::Metrics, s.onReply(baseline));
    ASSERT_TRUE(s.requestLevel(3));
    ASSERT_EQ(Session::Step::Unlock, s.step());
    // Existing legacy hardcoded unlock was explicitly rejected.
    EXPECT_EQ(Session::Result::ControlRejected, s.onReply(hex("060590049f")));
    EXPECT_FALSE(s.canControl());
    EXPECT_FALSE(s.requestLevel(3));
    EXPECT_EQ(Session::Result::Metrics, s.onReply(level3));
    EXPECT_EQ(3u, s.resistance());
}

TEST(FitProEllipticalTest, DynamicUnlockCandidateAndReadbackGating) {
    Session s;
    discover(s);
    ASSERT_EQ(Session::Result::Metrics, s.onReply(baseline));
    EXPECT_FALSE(s.requestLevel(0));
    EXPECT_FALSE(s.requestLevel(23));
    EXPECT_FALSE(s.requestLevel(1));
    ASSERT_TRUE(s.requestLevel(3));
    const auto candidate = computeUnlock(device, system, version, 6);
    ASSERT_EQ(36u, candidate.size());
    EXPECT_EQ(0x7c, command(6,0x90,candidate).back());
    EXPECT_NE(encode(hex("06289004002e44506a82a8b4d6f62c48629ad0fc0e5e94a0fa327884c6067cb8f22aa080020000da")), s.request());
    EXPECT_EQ(encode(command(6,0x90,candidate)), s.request());
    // Hypothetical successful replies, NOT a hardware-verified unlock/write.
    EXPECT_EQ(Session::Result::Accepted, s.onReply(command(6,0x90,{2})));
    ASSERT_EQ(Session::Step::Write, s.step());
    EXPECT_EQ(encode(command(6,2,{1,4,0x51,0x05,0})), s.request());
    EXPECT_EQ(Session::Result::Ignore, s.onReply(level3)); // delayed poll, not write ACK
    EXPECT_EQ(Session::Result::Accepted, s.onReply(command(6,2,{2})));
    EXPECT_FALSE(s.requestLevel(6));
    EXPECT_EQ(Session::Result::Ignore, s.onReply(command(6,2,{2}))); // stale ACK
    EXPECT_EQ(Session::Result::Metrics, s.onReply(baseline)); // not yet applied
    EXPECT_EQ(Session::Result::ControlConfirmed, s.onReply(level3));
    EXPECT_EQ(3u, s.resistance());
    ASSERT_TRUE(s.requestLevel(6));
    EXPECT_EQ(Session::Step::Write, s.step()); // already unlocked
    EXPECT_EQ(Session::Result::ControlRejected, s.onReply(hex("0605020815")));
    EXPECT_FALSE(s.canControl());
    EXPECT_EQ(Session::Result::Metrics, s.onReply(level3));
}

TEST(FitProEllipticalTest, NoAutomaticRetryOnMismatchOrTimeoutAndReconnect) {
    Session s;
    discover(s);
    ASSERT_EQ(Session::Result::Metrics, s.onReply(baseline));
    ASSERT_TRUE(s.requestLevel(3));
    ASSERT_EQ(Session::Result::Accepted, s.onReply(command(6,0x90,{2})));
    ASSERT_EQ(Session::Result::Accepted, s.onReply(command(6,2,{2})));
    EXPECT_EQ(Session::Result::Metrics, s.onReply(baseline));
    EXPECT_EQ(Session::Result::Metrics, s.onReply(baseline));
    EXPECT_EQ(Session::Result::ControlRejected, s.onReply(baseline));
    EXPECT_FALSE(s.requestLevel(3));
    s = Session();
    EXPECT_FALSE(s.ready());
    EXPECT_FALSE(s.requestLevel(3));
    discover(s);
    ASSERT_EQ(Session::Result::Metrics, s.onReply(baseline));
    ASSERT_TRUE(s.requestLevel(3));
    EXPECT_EQ(Session::Result::Failed, s.transportFailure());
    EXPECT_TRUE(s.request().empty());
    EXPECT_FALSE(s.requestLevel(3));
}

TEST(FitProEllipticalTest, WrongFamilyUnknownFirmwareAndCorruptedFrames) {
    Session s;
    auto wrong = device;
    wrong[0] = 7; wrong.back() = checksum(wrong, wrong.size()-1);
    EXPECT_EQ(Session::Result::Ignore, s.onReply(wrong));
    auto otherVersion = version;
    otherVersion[5] ^= 1; otherVersion.back() = checksum(otherVersion, otherVersion.size()-1);
    discover(s, device, otherVersion);
    auto bad = baseline;
    bad.back() ^= 1;
    EXPECT_EQ(Session::Result::Ignore, s.onReply(bad));
    EXPECT_FALSE(s.ready());
    EXPECT_EQ(Session::Result::Metrics, s.onReply(baseline));
    EXPECT_FALSE(s.canControl());
    EXPECT_FALSE(s.requestLevel(3));
}

TEST(FitProEllipticalTest, ReassemblesActualDiscoveryWithStalePadding) {
    ReplyAssembler assembler;
    EXPECT_TRUE(assembler.append(hex("fe0221030000000000001900ffffffffffffffff")).empty());
    EXPECT_TRUE(assembler.append(hex("00120104021d061d810254010300000000000fbc")).empty());
    EXPECT_EQ(device, assembler.append(hex("ff0ffffdc3fcffca94e707f8c0d718188e000fbc")));
    EXPECT_TRUE(assembler.append(hex("ff0ffffdc3fcffca94e707f8c0d718188e000fbc")).empty());
}

TEST(FitProEllipticalTest, ExistingEllipticalResistanceCommandsRemainCompatible) {
    // Read scaling agrees with the C7.5 readback table, and the command
    // uses the same family, field 2 and framing as SE7i/S700.
    EXPECT_EQ(3u, levelFromRaw(0x0552,22));
    EXPECT_EQ(6u, levelFromRaw(0x0aa4,22));
    EXPECT_EQ(9u, levelFromRaw(0x0ff6,22));
    EXPECT_EQ((Bytes{1,4,0x8b,3,0}), resistanceArguments(2,22));
    EXPECT_TRUE(resistanceArguments(3,16).empty()); // Hybrid XT is not the HIIT fingerprint.
    EXPECT_EQ(0u, levelFromRaw(0xffff,22));
}
} // namespace
