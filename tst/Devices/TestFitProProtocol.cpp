// SPDX-License-Identifier: GPL-3.0-or-later
#include "gtest/gtest.h"
#include "devices/proformtreadmill/fitproprotocol.h"
#include <string>

namespace {
using namespace FitProProtocol;
Bytes hex(const std::string &s) {
    Bytes result;
    for (std::size_t i = 0; i + 1 < s.size(); i += 2)
        result.push_back(static_cast<uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
    return result;
}

TEST(FitProProtocolTest, OpenFitT65MatchesQzLegacyUnlock) {
    const Bytes d = hex("041d810251010300000000000fdbfefbdbfcfbfb0ce71f38c0d31818b6");
    const Bytes s = hex("04218202640001edae0a00d6350600770033e8030024f400f40100000102000069");
    const Bytes v = hex("041c840251d200302e312e30363132323031372e30393038012a0346");
    const Bytes expected = hex("0701cec4b0aaa2a8949696aca8a2bad0dccefe14003a52786486a6fc18324aa088020000");
    EXPECT_EQ(expected, computeUnlock(d, s, v));
    // Compare all BLE writes against the existing T6.5S 81 miles profile.
    EXPECT_EQ((Chunks{hex("fe022c04"),
                      hex("0012020402280428900701cec4b0aaa2a8949696"),
                      hex("0112aca8a2bad0dccefe14003a52786486a6fc18"),
                      hex("ff08324aa0880200004400000000000000000000")}),
              encode(command(0x04, 0x90, expected)));
}

TEST(FitProProtocolTest, CapturedTSeries8MatchesQzAndAcceptedReply) {
    // QZ capture 2026-11-12. Notification padding is deliberately nonzero.
    const Bytes d = decodeReply({hex("fe02210302ffff10800100ffdf08006fdf8a007f"),
                                hex("00120104021d041d810254010100000000000fd3"),
                                hex("ff0ffffbdbfcfb3b0ce71f00c0d71818bc000fd3")});
    const Bytes s = decodeReply({hex("fe022504"),
                                hex("00120104022104218202640001b928000056ef06"),
                                hex("01120042002be8030024f400f401000001020000"),
                                hex("ff01a242002be8030024f400f401000001020000")});
    const Bytes v = decodeReply({hex("fe022003"),
                                hex("00120104021c041c840254f900302e312e303631"),
                                hex("ff0e32323031372e30393038012a03702e303631")});
    ASSERT_FALSE(d.empty());
    ASSERT_FALSE(s.empty());
    ASSERT_FALSE(v.empty());
    const Bytes expected = hex("077632f4b4723e08c09e6a3c0cdaa690482602e4c4a28e98704e5a2c3c0a1620a0020000");
    EXPECT_EQ(expected, computeUnlock(d, s, v));
    EXPECT_EQ((Chunks{hex("fe022c04"),
                      hex("001202040228042890077632f4b4723e08c09e6a"),
                      hex("01123c0cdaa690482602e4c4a28e98704e5a2c3c"),
                      hex("ff080a1620a00200002d00000000000000000000")}),
              encode(command(0x04, 0x90, expected)));
    const Bytes ack = decodeReply({hex("fe020a02"), hex("ff0a010402060406900208a4")});
    EXPECT_TRUE(successfulReply(ack, 0x90, 6));
}

TEST(FitProProtocolTest, OtherCapturedConsolesDoNotMatchLegacySelection) {
    // QZ captures 2026-10-30 and 2026-10-08 sent the same device-07
    // hardcoded payload, but neither capture establishes successful unlock.
    const Bytes legacy = hex("070110cc7a3ef4b8663af8b472461cf0be92403ceacea488764a2804e2f6cce098020000");
    const Bytes a = computeUnlock(hex("041981024c010300000000000bdbfffbdbfcfbfb0ce71f38e7"),
                                  hex("04218202640001b75b010026ad0500890029e8030024f400f401010001020000a7"),
                                  hex("041c84024c5c00302e312e31323133323031352e32313535012a03c3"));
    const Bytes b = computeUnlock(hex("041d810254010100000000000fdbfffbdbfcfbfb0ce71f00c0d51358bd"),
                                  hex("042182026400026fca0a00d5dc05009d00527d00006cdc02640001010102000027"),
                                  hex("041c840254d700302e312e30313036323032312e31313335012a0340"));
    EXPECT_EQ(hex("040028eca26e2cf8be8a4014eab684702602f8dcb29e7c482e3a10e4fac6d4e060020000"), a);
    EXPECT_EQ(hex("04e250cc3abe34b826ba38b432c65cf07e12803caa4ee48836ca6804a2760ce0a0020000"), b);
    EXPECT_NE(legacy, a);
    EXPECT_NE(legacy, b);
}

TEST(FitProProtocolTest, RejectsCorruptOrUnsuccessfulDiscovery) {
    Bytes d = command(0x04, 0x81, {2, 81, 1, 3, 0, 0, 0});
    const Bytes s = command(0x04, 0x82, {2, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0});
    const Bytes v = command(0x04, 0x84, {2, 81});
    ASSERT_EQ(36u, computeUnlock(d, s, v).size());
    EXPECT_TRUE(computeUnlock({}, s, v).empty());
    d.back() ^= 1;
    EXPECT_TRUE(computeUnlock(d, s, v).empty());
    EXPECT_TRUE(computeUnlock(command(0x04, 0x81, {4, 81, 1, 3, 0, 0, 0}), s, v).empty());
    EXPECT_TRUE(computeUnlock(command(0x04, 0x82, {2, 81, 1, 3, 0, 0, 0}), s, v).empty());
    EXPECT_TRUE(computeUnlock(command(0x04, 0x81, {2, 81}), s, v).empty());
}

TEST(FitProProtocolTest, RejectsMalformedNotificationGroups) {
    const Chunks good{hex("fe020a02"), hex("ff0a010402060406900208a4")};
    ASSERT_FALSE(decodeReply(good).empty());
    EXPECT_TRUE(decodeReply({good.front()}).empty());
    for (const auto &bad : {hex("000a010402060406900208a4"),
                            hex("ff0b010402060406900208a4"),
                            hex("ff0a010402060406900208a5"),
                            hex("ff0a020402060406900208a4"),
                            hex("ff0a010402070406900208a4")})
        EXPECT_TRUE(decodeReply({good.front(), bad}).empty());
    EXPECT_TRUE(decodeReply({hex("fe020a03"), good.back()}).empty());
    EXPECT_TRUE(decodeReply({hex("fe020b02"), good.back()}).empty());
}

TEST(FitProProtocolTest, FramingAndChecksumForStandardSpeedCommand) {
    const Bytes frame = command(4, 2, hex("0101bc0200"));
    EXPECT_EQ(hex("0409020101bc0200cf"), frame);
    // 7.00 km/h, two chunks. Compare the additive checksum used by
    // most QZ profiles; legacy profiles with exceptions remain untouched.
    EXPECT_EQ((Chunks{hex("fe020d02"), hex("ff0d020402090409020101bc0200cf0000000000")}), encode(frame));
    EXPECT_TRUE(encode({4, 4, 2, 0}).empty());
    EXPECT_TRUE(command(4, 2, Bytes(252, 0)).empty());
    EXPECT_TRUE(encode(command(4, 2, Bytes(248, 0))).empty());
}
TEST(FitProProtocolTest, CapturedTelemetryAndArmingFields) {
    ReplyAssembler assembler;
    EXPECT_TRUE(assembler.append(hex("fe0235040000005802000000000000000000c12c")).empty());
    EXPECT_TRUE(assembler.append(hex("0012010402310431020200000000000000000000")).empty());
    EXPECT_TRUE(assembler.append(hex("011200000000010000000000000000000000002c")).empty());
    const Bytes frame = assembler.append(hex("ff1101000000005802000000000000000000c12c"));
    Fields values;
    ASSERT_TRUE(decodeFields(frame, telemetryFields(), values));
    EXPECT_EQ(0u, values.at(0));
    EXPECT_EQ(0u, values.at(16));
    EXPECT_EQ(1u, values.at(12));
    EXPECT_FALSE(decodeFields(command(4, 2, {2, 0, 0}), telemetryFields(), values));
    EXPECT_TRUE(values.empty());
    EXPECT_EQ(hex("0415020e000000000000000000000000001001003a"), command(4, 2, writeFields({{108, 1}})));
    EXPECT_EQ(hex("0413020c0000000000000000000000800000a5"), command(4, 2, writeFields({{95, 0}})));
    EXPECT_EQ(hex("020310a000ceff0200"), writeFields({{12, 2}, {1, wireHundredths(-0.5)}, {0, 160}}));
    EXPECT_DOUBLE_EQ(-0.5, signedHundredths(wireHundredths(-0.5)));
    EXPECT_FALSE(within(22.1, 0.5, 22.0));
    EXPECT_FALSE(within(0.1, 0.5, 22.0));
    EXPECT_TRUE(within(1.0, 0.5, 22.0));
}

TEST(FitProProtocolTest, RunningCaptureAndSignedIncline) {
    const Bytes running = hex("04310202a00096007f000700000000000000021100000011000000106101002c014f007400b400580200005802000000e3");
    Fields fields;
    ASSERT_TRUE(decodeFields(running, telemetryFields(), fields));
    EXPECT_EQ(160u, fields.at(0));
    EXPECT_EQ(150u, fields.at(1));
    EXPECT_EQ(2u, fields.at(12));
    EXPECT_EQ(0u, fields.at(16)); // actual speed can be zero despite target
    EXPECT_EQ(hex("040902020010040025"), command(4, 2, writeFields({{12, 4}})));
}
TEST(FitProProtocolTest, Sport50ConsoleSetpointNotActualBeltSpeed) {
    // PETL59716.0, issue #6104, verified telemetry frames from 2026-12-05.
    struct Sample { const char *frame; unsigned target; unsigned actual; };
    const Sample samples[] = {
        {"043102029001000000001000000000000000021b0094011b0000004acf01002c0100000000b400000000000000000000a2", 400, 404},
        {"0431020258020000000030000000000000000231006502310000001d5c04002c0100000000b400000000000000000000ec", 600, 613},
        {"043102022003320032006000000000000000024a0038034a000000553d09002c0100000000b400320000003200000000d1", 800, 824},
        {"043102028b03c800c800a400000000000000026800a30368000000d7a412002c0132003200b400182e0000182e000000d1", 907, 931},
        {"043102022c01c800c800c500000000000000027600a403760000009d6c17002c0143004300b400e0470000e04700000025", 300, 932}
    };
    for (const auto &sample : samples) {
        Fields fields;
        ASSERT_TRUE(decodeFields(hex(sample.frame), telemetryFields(), fields));
        ASSERT_EQ(2u, fields.at(12));
        ASSERT_EQ(sample.target, fields.at(0));
        ASSERT_EQ(sample.actual, fields.at(16));
        const double target=fields.at(0)/100.0;
        const double actual=fields.at(16)/100.0;
        const double display=dashboardSpeed(fields.at(12),target,actual);
        EXPECT_DOUBLE_EQ(target,display);
        // A 0.2 km/h relative decrement must not become an increase.
        EXPECT_LT(wireHundredths(display-0.2),sample.target);
        EXPECT_GT(wireHundredths(display+0.2),sample.target);
    }
    EXPECT_DOUBLE_EQ(1.0,dashboardSpeed(2,1.0,0.0));
    EXPECT_DOUBLE_EQ(0.0,dashboardSpeed(2,0.0,0.5));
    for (int mode : {10,11,13})
        EXPECT_DOUBLE_EQ(4.0,dashboardSpeed(mode,4.0,4.3));
    EXPECT_DOUBLE_EQ(0.0,dashboardSpeed(1,4.0,0.0));
    EXPECT_DOUBLE_EQ(0.0,dashboardSpeed(3,4.0,0.0));
    EXPECT_DOUBLE_EQ(0.5,dashboardSpeed(3,4.0,0.5));
    EXPECT_DOUBLE_EQ(0.0,dashboardSpeed(4,4.0,0.0));
}
TEST(FitProProtocolTest, Power545iExtendedLimitsRequireStrictReducedQuery) {
    // PETL79817.0, two captures from 2026-12-17. Both are valid
    // success frames, but contain an extra byte versus the extended layout.
    const Bytes first = decodeReply({hex("fe022504"),
        hex("0012010402210421020201e80300000807640078"),
        hex("0112007800012c0157030000b4020000b400b400"),
        hex("ff011e")});
    const Bytes second = decodeReply({hex("fe022504"),
        hex("001201040221042102020ae80300000807640078"),
        hex("0112007800012c0157030000b4020000b400b400"),
        hex("ff0127")});
    Fields fields;
    for (const auto &frame : {first, second}) {
        ASSERT_EQ(33u, frame.size());
        ASSERT_TRUE(successfulReply(frame, 2, 5));
        EXPECT_FALSE(decodeFields(frame, limitFields(), fields));
        EXPECT_TRUE(fields.empty());
        EXPECT_FALSE(decodeFields(frame, requiredLimitFields(), fields));
        EXPECT_TRUE(fields.empty());
    }
    EXPECT_EQ(hex("0004000000d8"), readFields(requiredLimitFields()));
    // Hardware-confirmed reduced reply from the 2026-12-18 capture.
    const Bytes reduced = decodeReply({hex("fe021102"),
        hex("ff110104020d040d0202e8030000080764007300")});
    ASSERT_EQ(command(4, 2, hex("02e803000008076400")), reduced);
    ASSERT_TRUE(decodeFields(reduced, requiredLimitFields(), fields));
    EXPECT_EQ(1000u, fields.at(27));
    EXPECT_EQ(0u, fields.at(28));
    EXPECT_EQ(1800u, fields.at(30));
    EXPECT_EQ(100u, fields.at(31));
    EXPECT_FALSE(decodeFields(command(4, 2, hex("02e80300000807")), requiredLimitFields(), fields));
    EXPECT_TRUE(fields.empty());
    EXPECT_FALSE(decodeFields(command(4, 2, hex("02e80300000807640000")), requiredLimitFields(), fields));
    EXPECT_TRUE(fields.empty());
    Bytes corrupt = reduced;
    corrupt.back() ^= 1;
    EXPECT_FALSE(decodeFields(corrupt, requiredLimitFields(), fields));
    EXPECT_TRUE(fields.empty());
    EXPECT_FALSE(decodeFields(command(4, 2, hex("03e803000008076400")), requiredLimitFields(), fields));
    EXPECT_TRUE(fields.empty());
    // Existing extended layout remains accepted by the original decoder.
    Bytes legacy = first;
    legacy.erase(legacy.end()-2);
    legacy[1] = static_cast<uint8_t>(legacy.size());
    legacy.back() = checksum(legacy, legacy.size()-1);
    ASSERT_TRUE(decodeFields(legacy, limitFields(), fields));
    EXPECT_EQ(1000u, fields.at(27));
    EXPECT_EQ(1800u, fields.at(30));
}
TEST(FitProProtocolTest, Power545iExtendedTelemetryRequiresStrictReducedQuery) {
    // PETL79817.0, capture 2026-12-18: 52-byte valid reply to the
    // 17-field query, while the standard decoder expects 49 bytes.
    const Bytes captured = decodeReply({hex("fe023805"),
        hex("0012010402340434020200000000000000000000"),
        hex("011200000101010000000000000000000000002c"),
        hex("02120100000000b4000000000000000000000000"),
        hex("ff020020")});
    ASSERT_EQ(52u, captured.size());
    ASSERT_TRUE(successfulReply(captured, 2, 5));
    Fields fields;
    EXPECT_FALSE(decodeFields(captured, telemetryFields(), fields));
    EXPECT_TRUE(fields.empty());
    EXPECT_FALSE(decodeFields(captured, requiredTelemetryFields(), fields));
    EXPECT_TRUE(fields.empty());
    EXPECT_EQ(hex("0003031001"), readFields(requiredTelemetryFields()));

    // Synthetic responses to the reduced query; their layout and reported
    // values must still be confirmed on the physical Power 545i.
    const Bytes stopped = command(4, 2, hex("0200000000010000"));
    ASSERT_TRUE(decodeFields(stopped, requiredTelemetryFields(), fields));
    EXPECT_EQ(0u, fields.at(0));
    EXPECT_EQ(0u, fields.at(1));
    EXPECT_EQ(1u, fields.at(12));
    EXPECT_EQ(0u, fields.at(16));
    EXPECT_EQ(0u, fields.count(10));

    const Bytes running = command(4, 2, hex("02c800640002c900"));
    ASSERT_TRUE(decodeFields(running, requiredTelemetryFields(), fields));
    EXPECT_EQ(200u, fields.at(0));
    EXPECT_EQ(100u, fields.at(1));
    EXPECT_EQ(2u, fields.at(12));
    EXPECT_EQ(201u, fields.at(16));
    EXPECT_DOUBLE_EQ(2.0, dashboardSpeed(fields.at(12), fields.at(0)/100.0, fields.at(16)/100.0));
    EXPECT_FALSE(decodeFields(running, telemetryFields(), fields));
    EXPECT_TRUE(fields.empty());

    const Bytes legacy = hex("04310202a00096007f000700000000000000021100000011000000106101002c014f007400b400580200005802000000e3");
    ASSERT_TRUE(decodeFields(legacy, telemetryFields(), fields));
    EXPECT_FALSE(decodeFields(legacy, requiredTelemetryFields(), fields));
    EXPECT_TRUE(fields.empty());

    Bytes corrupt = running;
    corrupt.back() ^= 1;
    for (const auto &invalid : {corrupt, command(4, 2, hex("02c800640002c9")),
                                command(4, 2, hex("02c800640002c90000")),
                                command(4, 2, hex("03c800640002c900")),
                                command(4, 2, hex("02"))}) {
        EXPECT_FALSE(decodeFields(invalid, requiredTelemetryFields(), fields));
        EXPECT_TRUE(fields.empty());
    }
}
TEST(FitProProtocolTest, Power545iRealReducedTelemetryAndSetpointControl) {
    // All values below are actual 2026-12-18 reduced responses. The
    // console reports running mode 10 and actual speed zero throughout.
    struct Sample { const char *frame; unsigned speed, grade, mode; };
    const Sample samples[]={
        {"040c02020000000001000015",0,0,1},
        {"040c0202c80000000a0000e6",200,0,10},
        {"040c02022c0100000a00004b",300,0,10},
        {"040c02022c01c8000a000013",300,200,10},
        {"040c02029001c8000a000077",400,200,10},
        {"040c0202900190010a000040",400,400,10},
        {"040c020200009001030000a8",0,400,3},
        {"040c02020000000003000017",0,0,3}
    };
    Fields fields;
    for (const auto &sample : samples) {
        ASSERT_TRUE(decodeFields(hex(sample.frame),requiredTelemetryFields(),fields));
        EXPECT_EQ(sample.speed,fields.at(0));
        EXPECT_EQ(sample.grade,fields.at(1));
        EXPECT_EQ(sample.mode,fields.at(12));
        EXPECT_EQ(0u,fields.at(16));
        EXPECT_DOUBLE_EQ(sample.speed/100.0,dashboardSpeed(sample.mode,fields.at(0)/100.0,0.0));
        EXPECT_EQ(sample.speed>0,reducedControlRunning(sample.mode,fields.at(0)/100.0));
        EXPECT_EQ(sample.mode==1,reducedControlIdle(sample.mode,fields.at(0)/100.0,0.0));
        const Fields expected{{0,sample.speed},{1,sample.grade}};
        EXPECT_TRUE(setpointsMatch(expected,fields));
        EXPECT_FALSE(setpointsMatch(Fields{{0,sample.speed+1}},fields));
    }
    EXPECT_FALSE(reducedControlIdle(1,2.0,0.0)); // zero actual speed is insufficient
    EXPECT_FALSE(reducedControlIdle(1,0.0,0.5));
    EXPECT_FALSE(reducedControlIdle(3,0.0,0.0)); // no remote resume
    EXPECT_FALSE(reducedControlRunning(10,0));
    EXPECT_FALSE(reducedControlRunning(3,2));
    EXPECT_TRUE(reducedControlRunning(2,2));
    EXPECT_FALSE(setpointsMatch(Fields{{0,200},{1,0}},Fields{{0,200}}));
    EXPECT_FALSE(setpointsMatch(Fields{},fields));
    EXPECT_EQ(hex("040b0201032c01c800000a"),command(4,2,writeFields({{0,300},{1,200}})));
    EXPECT_EQ(hex("040902020010040025"),command(4,2,writeFields({{12,4}})));

    // The two captured discovery exchanges match, not arbitrary firmware.
    const Bytes device=hex("041b81024e010300000000000ddbfefbdbfcfbfb0ce71f38c002ae");
    const Bytes version=hex("041c84024ecf00302e312e30383137323031362e30373039012a0345");
    ASSERT_TRUE(power545iControlCandidate(device,version,1,18,0,10));
    EXPECT_FALSE(power545iControlCandidate(device,version,1,20,0,10));
    Bytes other=version; other[4]^=1; other.back()=checksum(other,other.size()-1);
    EXPECT_FALSE(power545iControlCandidate(device,other,1,18,0,10));
    EXPECT_FALSE(power545iControlCandidate({},version,1,18,0,10));
}
TEST(FitProProtocolTest, ReducedTelemetryOptionalPulseStrictLayout) {
    EXPECT_EQ(hex("0003031401"),readFields(reducedPulseTelemetryFields()));
    Fields fields;
    const Bytes frame=command(4,2,hex("02c8006400780000000ac900"));
    ASSERT_TRUE(decodeFields(frame,reducedPulseTelemetryFields(),fields));
    EXPECT_EQ(120u,fields.at(10)&255u);
    EXPECT_EQ(200u,fields.at(0));
    EXPECT_EQ(100u,fields.at(1));
    EXPECT_EQ(10u,fields.at(12));
    EXPECT_EQ(201u,fields.at(16));
    EXPECT_FALSE(decodeFields(frame,requiredTelemetryFields(),fields));
    EXPECT_TRUE(fields.empty());
    const Bytes core=hex("040c0202c80000000a0000e6");
    EXPECT_FALSE(decodeFields(core,reducedPulseTelemetryFields(),fields));
    EXPECT_TRUE(fields.empty());
    EXPECT_TRUE(decodeFields(core,requiredTelemetryFields(),fields));
    EXPECT_EQ(0u,fields.count(10));
    Bytes invalid=frame; invalid.back()^=1;
    EXPECT_FALSE(decodeFields(invalid,reducedPulseTelemetryFields(),fields));
    EXPECT_TRUE(fields.empty());
}
TEST(FitProProtocolTest, Power545iDiscoveryAndRejectedArmingReplay) {
    // Two actual identical 0x81 discovery replies from the 2026-12-18
    // test, including the 13-byte characteristic bitmap.
    const Bytes power=decodeReply({hex("fe021f03"),
        hex("00120104021b041b81024e010300000000000ddb"),
        hex("ff0dfefbdbfcfbfb0ce71f38c002ae")});
    ASSERT_EQ(27u,power.size());
    for (unsigned id : {0u,1u,10u,12u,16u,27u,28u,30u,31u,95u})
        EXPECT_TRUE(advertisedField(power,id));
    EXPECT_FALSE(advertisedField(power,96));
    EXPECT_FALSE(advertisedField(power,108));
    EXPECT_FALSE(advertisedField(power,255));
    EXPECT_EQ(ArmingSequence::LockoutOnly,advertisedArmingSequence(power));
    const Bytes t65=hex("041d810251010300000000000fdbfefbdbfcfbfb0ce71f38c0d31818b6");
    EXPECT_EQ(ArmingSequence::StartThenLockout,advertisedArmingSequence(t65));
    // Reject malformed bitmap lengths even with a valid frame checksum.
    Bytes bad=power; bad[12]=14; bad.back()=checksum(bad,bad.size()-1);
    EXPECT_EQ(ArmingSequence::Unsupported,advertisedArmingSequence(bad));
    bad=power; bad[24]&=0x7f; bad.back()=checksum(bad,bad.size()-1);
    EXPECT_EQ(ArmingSequence::Unsupported,advertisedArmingSequence(bad));
    bad=power; bad.back()^=1;
    EXPECT_EQ(ArmingSequence::Unsupported,advertisedArmingSequence(bad));
    EXPECT_EQ(ArmingSequence::Unsupported,advertisedArmingSequence({}));
    // Hardware accepted the unlock but rejected write 108, before Start.
    const Bytes unlock=decodeReply({hex("fe020a02"),hex("ff0a010402060406900208a4")});
    EXPECT_TRUE(successfulReply(unlock,0x90,6));
    const Bytes rejected=decodeReply({hex("fe020902"),hex("ff0901040205040502040f")});
    EXPECT_TRUE(explicitFieldWriteRejected(rejected));
    EXPECT_FALSE(explicitFieldWriteRejected(command(4,2,{2})));
    EXPECT_FALSE(explicitFieldWriteRejected(command(4,2,{3})));
    EXPECT_FALSE(explicitFieldWriteRejected(command(4,2,{4,0})));
    EXPECT_FALSE(explicitFieldWriteRejected({}));
    // The alternate preparation is byte-identical to legacy Z1300i/L6.0S
    // init noOpData4/5/6. Acceptance on Power 545i is not yet established.
    EXPECT_EQ((Chunks{hex("fe021703"),
        hex("0012020402130413020c00000000000000000000"),
        hex("ff0500800000a500000000000000000000000000")}),
        encode(command(4,2,writeFields({{95,0}}))));
    // Actual reduced pulse poll from both sessions: idle, zero setpoint.
    const Bytes idle=decodeReply({hex("fe021403"),
        hex("0012010402100410020200000000000001010100"),
        hex("ff02001b")});
    Fields values;
    ASSERT_TRUE(decodeFields(idle,reducedPulseTelemetryFields(),values));
    EXPECT_EQ(1u,values.at(12));
    EXPECT_EQ(0u,values.at(0));
    EXPECT_EQ(0u,values.at(16));
    EXPECT_FALSE(explicitFieldWriteRejected(idle));
}
} // namespace
