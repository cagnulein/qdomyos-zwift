#include <gtest/gtest.h>

#include <QByteArray>
#include <QHostAddress>

#include "devices/bkoolbike/bkoolcadenceparser.h"

using namespace BkoolCadence;

TEST(BkoolCadence, CombinedWheelAndEmptyCrankDoesNotCreateStartupSpike) {
    // Real Smart Bike v1 trace (Nov 18, 2026): previously interpreted as
    // 525.128 rpm because wheel revolutions were divided by a nonzero timer.
    const QByteArray first = QByteArray::fromHex("3000100023000000fe1f00000000");
    const QByteArray second = QByteArray::fromHex("3000100025000000fe2f00000000");
    const PowerSample a = parsePowerSample(first, 0x30, 4, true);
    const PowerSample b = parsePowerSample(second, 0x30, 4, true);
    ASSERT_TRUE(a.hasPublicationCounter);
    ASSERT_TRUE(a.emptyCrankFields);
    EXPECT_FALSE(a.hasCadenceCounter);
    EXPECT_EQ(a.publicationCounter.revolutions, 35u);
    EXPECT_EQ(a.publicationCounter.eventTime, 0x1ffe);
    EXPECT_TRUE(b.emptyCrankFields);
    EXPECT_FALSE(b.hasCadenceCounter);
    EXPECT_EQ(b.publicationCounter.revolutions, 37u);
}

TEST(BkoolCadence, CrankFieldsOffsetAfterWheelIsCorrect) {
    // Both flags with real crank counts: use the bytes after the 6-byte
    // wheel block, not the wheel timestamp at offset 8.
    const PowerSample a =
        parsePowerSample(QByteArray::fromHex("3000100023000000fe1f64000010"), 0x30, 4, true);
    const PowerSample b =
        parsePowerSample(QByteArray::fromHex("3000100025000000fe2f65000014"), 0x30, 4, true);
    ASSERT_TRUE(a.hasCadenceCounter);
    ASSERT_TRUE(b.hasCadenceCounter);
    EXPECT_FALSE(a.cadenceCounter.isWheel);
    EXPECT_EQ(a.cadenceCounter.revolutions, 100u);
    EXPECT_EQ(a.cadenceCounter.eventTime, 0x1000);
    EXPECT_DOUBLE_EQ(cadenceFromCounters(a.cadenceCounter, b.cadenceCounter), 60.0);
}

TEST(BkoolCadence, WheelOnlyFallbackAndRolloverRemainSupported) {
    const PowerSample a =
        parsePowerSample(QByteArray::fromHex("1000100023000000fe1f"), 0x10, 4, true);
    const PowerSample b =
        parsePowerSample(QByteArray::fromHex("1000100025000000fe2f"), 0x10, 4, true);
    ASSERT_TRUE(a.hasCadenceCounter);
    ASSERT_TRUE(b.hasCadenceCounter);
    EXPECT_TRUE(a.cadenceCounter.isWheel);
    EXPECT_DOUBLE_EQ(cadenceFromCounters(a.cadenceCounter, b.cadenceCounter), 60.0);

    Counter before;
    before.revolutions = 99;
    before.eventTime = 65500;
    Counter after;
    after.revolutions = 100;
    after.eventTime = 988; // 16-bit timestamp wrapped: delta is 1024
    EXPECT_DOUBLE_EQ(cadenceFromCounters(before, after), 60.0);
    after.isWheel = true;
    EXPECT_LT(cadenceFromCounters(before, after), 0.0);
}

TEST(BkoolCadence, RejectsMissingOrShortFieldsWithoutOutOfBoundsReads) {
    EXPECT_FALSE(parsePowerSample(QByteArray::fromHex("3000100023000000fe1f"), 0x30, 4, true)
                     .hasCadenceCounter);
    EXPECT_FALSE(parsePowerSample(QByteArray::fromHex("2000100064"), 0x20, 4, true)
                     .hasPublicationCounter);
    EXPECT_FALSE(parsePowerSample(QByteArray(), 0x30, 4, true).hasCadenceCounter);
}

TEST(BkoolCadence, RejectsImplausibleProprietarySpikeWithoutChangingScale) {
    EXPECT_NEAR(parseCustomCadence(QByteArray::fromHex("0400390b10"), true),
                2873.0 / 36.0, 0.0001);
    // Real incoming packet: 0x1d70 / 36 = 209.33 rpm, implausible in this ride.
    EXPECT_LT(parseCustomCadence(QByteArray::fromHex("0400701d13"), true), 0.0);
    EXPECT_DOUBLE_EQ(parseCustomCadence(QByteArray::fromHex("0400000013"), true), 0.0);
    EXPECT_LT(parseCustomCadence(QByteArray::fromHex("04000000"), true), 0.0);
}

TEST(BkoolCadence, NonFitnessBikeRetainsLegacyWheelAndCustomCadenceBehavior) {
    const QByteArray combined =
        QByteArray::fromHex("3000100023000000fe1f00000000");
    const PowerSample legacy = parsePowerSample(combined, 0x30, 4, false);
    ASSERT_TRUE(legacy.hasCadenceCounter);
    EXPECT_TRUE(legacy.cadenceCounter.isWheel);
    EXPECT_EQ(legacy.cadenceCounter.revolutions, 35u);
    EXPECT_FALSE(legacy.emptyCrankFields);

    // Other devices retain their legacy acceptance; do not silently change their
    // existing 255rpm upper bound while fixing Smart Bike v1 and Smart Pro.
    EXPECT_NEAR(parseCustomCadence(QByteArray::fromHex("0400701d13"), false),
                0x1d70 / 36.0, 0.0001);
}


TEST(BkoolCadence, SmartProFamilyUsesCorrectedCadencePolicy) {
    EXPECT_TRUE(prefersCustomCadence(QStringLiteral("BKOOLSMARTPRO")));
    EXPECT_TRUE(prefersCustomCadence(QStringLiteral("BkoolSmartPro2")));
    EXPECT_TRUE(prefersCustomCadence(QStringLiteral("BkoolSmartPro3")));
    EXPECT_TRUE(prefersCustomCadence(QStringLiteral("BKOOLFITNESSBIKE")));
    EXPECT_FALSE(prefersCustomCadence(QStringLiteral("OTHERBIKE")));
    EXPECT_LT(parseCustomCadence(QByteArray::fromHex("0400701d13"),
                                  prefersCustomCadence(QStringLiteral("BkoolSmartPro2"))), 0.0);
}

TEST(BkoolCadence, SmartPro3RealWheelSequenceDoesNotOverrideCustomCadence) {
    // Physical BkoolSmartPro3 (Zycle ZPro), QZ debug trace 2026-08-31:
    // received 0x2A63 and f03ee006, lines 1556/1574, 4820/4832,
    // 4871/4884, 7386/7398 and 7428/7445. No virtual-bike packets.
    const bool corrected = prefersCustomCadence(QStringLiteral("BkoolSmartPro3"));
    ASSERT_TRUE(corrected);
    struct Sample {
        const char *power;
        quint32 wheel;
        quint16 eventTime;
        const char *custom;
        double expectedCadence;
    };
    const Sample samples[] = {
        {"3000050006000000001000000000", 6u, 0x1000, "05004d0200", 589.0 / 36.0},
        {"3000230061030000fef700000000", 865u, 0xf7fe, "2300411233", 4673.0 / 36.0},
        {"300023009d030000fe0700000000", 925u, 0x07fe, "2300411234", 4673.0 / 36.0},
        {"30000800fc0b0000f87700000000", 3068u, 0x77f8, "0800c30200", 707.0 / 36.0},
        {"3000000000000000f87f00000000", 0u, 0x7ff8, "0000000000", 0.0},
    };
    for (const Sample &input : samples) {
        const PowerSample power = parsePowerSample(QByteArray::fromHex(input.power), 0x30, 4,
                                                   corrected, true);
        ASSERT_TRUE(power.hasPublicationCounter);
        EXPECT_TRUE(power.publicationCounter.isWheel);
        EXPECT_EQ(power.publicationCounter.revolutions, input.wheel);
        EXPECT_EQ(power.publicationCounter.eventTime, input.eventTime);
        EXPECT_TRUE(power.emptyCrankFields);
        EXPECT_FALSE(power.hasCadenceCounter);
        EXPECT_DOUBLE_EQ(parseCustomCadence(QByteArray::fromHex(input.custom), corrected),
                         input.expectedCadence);
    }
}

TEST(BkoolCadence, SmartProPreservesWheelPublicationWithValidCrankData) {
    // Synthetic packet for a Smart Pro firmware that supplies real crank data.
    const PowerSample sample =
        parsePowerSample(QByteArray::fromHex("3000100023000000fe1f64000010"),
                         0x30, 4, true, true);
    ASSERT_TRUE(sample.hasPublicationCounter);
    ASSERT_TRUE(sample.hasCadenceCounter);
    EXPECT_TRUE(sample.publicationCounter.isWheel);
    EXPECT_EQ(sample.publicationCounter.revolutions, 35u);
    EXPECT_FALSE(sample.cadenceCounter.isWheel);
    EXPECT_EQ(sample.cadenceCounter.revolutions, 100u);
}

TEST(BkoolCadence, CounterResetMustNotProduceUnsignedSpike) {
    // Physical SmartPro3 trace (2026-08-31, lines 7386/7428), used
    // with legacy wheel parsing to test the generic reset guard.
    const PowerSample before = parsePowerSample(
        QByteArray::fromHex("30000800fc0b0000f87700000000"), 0x30, 4, false);
    const PowerSample after = parsePowerSample(
        QByteArray::fromHex("3000000000000000f87f00000000"), 0x30, 4, false);
    ASSERT_TRUE(before.hasCadenceCounter);
    ASSERT_TRUE(after.hasCadenceCounter);
    EXPECT_EQ(before.cadenceCounter.revolutions, 3068u);
    EXPECT_EQ(after.cadenceCounter.revolutions, 0u);
    EXPECT_LT(cadenceFromCounters(before.cadenceCounter, after.cadenceCounter, 0.0), 0.0);
}

TEST(BkoolCadence, RevolutionAndTimestampRolloverRemainSupported) {
    // Synthetic wrap cases: forward by two revolutions across the boundary.
    Counter before;
    before.isWheel = true;
    before.revolutions = 0xfffffffeu;
    before.eventTime = 0xff00u;
    Counter after;
    after.isWheel = true;
    after.revolutions = 0;
    after.eventTime = 0x0700u;
    EXPECT_DOUBLE_EQ(cadenceFromCounters(before, after), 120.0);
    before.isWheel = false;
    after.isWheel = false;
    before.revolutions = 0xffffu;
    after.revolutions = 1u;
    EXPECT_DOUBLE_EQ(cadenceFromCounters(before, after), 60.0);
    before.revolutions = 3068u;
    after.revolutions = 0u;
    EXPECT_LT(cadenceFromCounters(before, after, 0.0), 0.0);
}
