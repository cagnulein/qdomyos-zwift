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

    // Legacy devices may report 200+ rpm; do not silently change their
    // existing 255rpm upper bound while fixing the BKOOLFITNESSBIKE.
    EXPECT_NEAR(parseCustomCadence(QByteArray::fromHex("0400701d13"), false),
                0x1d70 / 36.0, 0.0001);
}


TEST(BkoolCadence, SmartPro3RealWheelSequencePreservesLegacyPublication) {
    // Received 0x2A63 frames from a Zycle ZPro advertising BkoolSmartPro3
    // (2026-08-31 QZ debug trace, lines 1556, 1606, 1648, 4820, 4871).
    // These are wheel-derived values, NOT measured pedal cadence.
    const PowerSample a = parsePowerSample(
        QByteArray::fromHex("3000050006000000001000000000"), 0x30, 4, false);
    const PowerSample b = parsePowerSample(
        QByteArray::fromHex("300005000e000000002000000000"), 0x30, 4, false);
    const PowerSample c = parsePowerSample(
        QByteArray::fromHex("3000030012000000003000000000"), 0x30, 4, false);
    ASSERT_TRUE(a.hasCadenceCounter);
    ASSERT_TRUE(b.hasCadenceCounter);
    ASSERT_TRUE(c.hasCadenceCounter);
    EXPECT_TRUE(b.cadenceCounter.isWheel);
    EXPECT_TRUE(b.hasPublicationCounter);
    EXPECT_EQ(b.publicationCounter.revolutions, 14u);
    EXPECT_EQ(b.publicationCounter.eventTime, 0x2000);
    EXPECT_DOUBLE_EQ(cadenceFromCounters(a.cadenceCounter, b.cadenceCounter, 0.0), 240.0);
    EXPECT_DOUBLE_EQ(cadenceFromCounters(b.cadenceCounter, c.cadenceCounter, 0.0), 120.0);

    const PowerSample before = parsePowerSample(
        QByteArray::fromHex("3000230061030000fef700000000"), 0x30, 4, false);
    const PowerSample after = parsePowerSample(
        QByteArray::fromHex("300023009d030000fe0700000000"), 0x30, 4, false);
    ASSERT_TRUE(before.hasCadenceCounter);
    ASSERT_TRUE(after.hasCadenceCounter);
    // Timer wraps while the wheel count advances normally.
    EXPECT_DOUBLE_EQ(cadenceFromCounters(before.cadenceCounter, after.cadenceCounter, 0.0), 1800.0);
    EXPECT_NEAR(parseCustomCadence(QByteArray::fromHex("05004d0200"), false),
                589.0 / 36.0, 0.0001);
    EXPECT_DOUBLE_EQ(parseCustomCadence(QByteArray::fromHex("0000000000"), false), 0.0);
}

TEST(BkoolCadence, SmartPro3RealWheelResetMustNotProduceUnsignedSpike) {
    // Same physical trace, lines 7386 and 7428: wheel count resets from
    // 3068 to zero while event time advances by 2048 ticks and power stops.
    // Legacy signed/double subtraction rejected a negative cadence.
    const PowerSample before = parsePowerSample(
        QByteArray::fromHex("30000800fc0b0000f87700000000"), 0x30, 4, false);
    const PowerSample after = parsePowerSample(
        QByteArray::fromHex("3000000000000000f87f00000000"), 0x30, 4, false);
    ASSERT_TRUE(before.hasCadenceCounter);
    ASSERT_TRUE(after.hasCadenceCounter);
    EXPECT_EQ(before.cadenceCounter.revolutions, 3068u);
    EXPECT_EQ(after.cadenceCounter.revolutions, 0u);
    // Do not turn a device counter reset into a 32-bit forward wrap.
    EXPECT_LT(cadenceFromCounters(before.cadenceCounter, after.cadenceCounter, 0.0), 0.0);
}
