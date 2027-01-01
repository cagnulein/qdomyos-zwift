#include "TestFtmsBikeParser.h"

#include "devices/ftmsbike/ftmsbike.h"
#include "devices/ftmsbike/toputurefitshow.h"
#include "devices/daumbike/daumbike.h"
#include "Tools/testsettings.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "characteristics/characteristicwriteprocessor0003.h"
#include "characteristics/characteristicnotifier0002.h"
#include "characteristics/characteristicnotifier0004.h"
#include "virtualdevices/virtualbike.h"
#include <QBluetoothAddress>
#include <QMetaObject>
#include <QtEndian>

TEST(FtmsBikeParserTest, DecodesFsIb50Resistance) {
    resistance_t resistance = -1;
    const QByteArray packet = QByteArray::fromHex("02 42 02 47 07 1e 34 00 00 00 00 00 00 00 00");

    ASSERT_TRUE(ftmsbike::parseFsIb50Resistance(packet, &resistance));
    EXPECT_EQ(30, resistance);
}

TEST(FtmsBikeParserTest, DecodesMinimumAndMaximumObservedLevels) {
    resistance_t resistance = -1;

    EXPECT_TRUE(ftmsbike::parseFsIb50Resistance(
        QByteArray::fromHex("02 42 02 d6 07 01 36 00 00 00 00 00 00 00 00"), &resistance));
    EXPECT_EQ(1, resistance);

    EXPECT_TRUE(ftmsbike::parseFsIb50Resistance(
        QByteArray::fromHex("02 42 02 41 08 20 3b 00 00 00 00 00 00 00 00"), &resistance));
    EXPECT_EQ(32, resistance);
}

TEST(FtmsBikeParserTest, RejectsNonFsIb50Packets) {
    resistance_t resistance = -1;

    EXPECT_FALSE(ftmsbike::parseFsIb50Resistance(
        QByteArray::fromHex("02 42 02 47 07 1e 34 00 00 00 00 00 00 00"), &resistance));
    EXPECT_FALSE(ftmsbike::parseFsIb50Resistance(
        QByteArray::fromHex("02 44 05 41 03 00 00 00 00 00 00 00 00 00 00"), &resistance));
    EXPECT_FALSE(ftmsbike::parseFsIb50Resistance(
        QByteArray::fromHex("02 42 02 47 07 21 34 00 00 00 00 00 00 00 00"), &resistance));
    EXPECT_FALSE(ftmsbike::parseFsIb50Resistance(
        QByteArray::fromHex("02 42 02 47 07 1e 34 00 00 00 00 00 00 00 00"), nullptr));
}

TEST(FtmsBikeParserTest, IgnoresResistanceChangesDuringInclinationHysteresis) {
    resistance_t delta = 0;

    EXPECT_FALSE(ftmsbike::fsIb50ResistanceGearDelta(14, 24, 1999, -1, &delta));
    EXPECT_EQ(0, delta);
}

TEST(FtmsBikeParserTest, ConvertsResistanceChangesOutsideInclinationHysteresisToGearDelta) {
    resistance_t delta = 0;

    EXPECT_TRUE(ftmsbike::fsIb50ResistanceGearDelta(14, 24, 2000, -1, &delta));
    EXPECT_EQ(10, delta);
    EXPECT_TRUE(ftmsbike::fsIb50ResistanceGearDelta(24, 14, -1, -1, &delta));
    EXPECT_EQ(-10, delta);
}

TEST(FtmsBikeParserTest, DoesNotCreateGearDeltaFromAnUninitializedOrUnchangedBaseline) {
    resistance_t delta = 0;

    EXPECT_FALSE(ftmsbike::fsIb50ResistanceGearDelta(-1, 14, -1, -1, &delta));
    EXPECT_FALSE(ftmsbike::fsIb50ResistanceGearDelta(14, 14, -1, -1, &delta));
    EXPECT_FALSE(ftmsbike::fsIb50ResistanceGearDelta(14, 24, 2000, -1, nullptr));
}

TEST(FtmsBikeParserTest, IgnoresResistanceChangesWhileInclinationMetricIsActive) {
    resistance_t delta = 0;

    EXPECT_FALSE(ftmsbike::fsIb50ResistanceGearDelta(1, 3, 3553, 500, &delta));
    EXPECT_EQ(0, delta);
}

TEST(FtmsBikeParserTest, AppliesGearGainToFsIb50PhysicalGearDelta) {
    EXPECT_DOUBLE_EQ(0.05, ftmsbike::applyFsIb50GearGain(1, 0.05));
    EXPECT_DOUBLE_EQ(-0.2, ftmsbike::applyFsIb50GearGain(-4, 0.05));
}

TEST(FtmsBikeParserTest, KeepsFullFsIb50GearDeltaWithDefaultGain) {
    EXPECT_DOUBLE_EQ(5.0, ftmsbike::applyFsIb50GearGain(5, 1.0));
}


TEST(FtmsBikeParserTest, PhysicalResistanceGearDetectionIsExplicitlyOptedInAndModelGated) {
    EXPECT_TRUE(ftmsbike::physicalResistanceGearsEnabled(QStringLiteral("H9110 BI9200"), true));
    EXPECT_TRUE(ftmsbike::physicalResistanceGearsEnabled(QStringLiteral("h9110 bi9200"), true));
    EXPECT_FALSE(ftmsbike::physicalResistanceGearsEnabled(QStringLiteral("H9110 BI9200"), false));
    for (const QString &name : {QStringLiteral("H9110 OSAKA"), QStringLiteral("H9110 BI9200 OTHER"),
                                QStringLiteral("Wahoo KICKR"), QStringLiteral("FS-IB50")}) {
        EXPECT_FALSE(ftmsbike::physicalResistanceGearsEnabled(name, true));
    }
}

TEST(FtmsBikeParserTest, DomyosPhysicalKnobRequiresOptInAndAdvertisedFamily) {
    EXPECT_TRUE(ftmsbike::domyosPhysicalResistanceGearsEnabled(QStringLiteral("Domyos-Bike-0055"), true));
    EXPECT_TRUE(ftmsbike::domyosPhysicalResistanceGearsEnabled(QStringLiteral("DOMYOS-BIKE-1234"), true));
    EXPECT_FALSE(ftmsbike::domyosPhysicalResistanceGearsEnabled(QStringLiteral("Domyos-Bike-0055"), false));
    for (const QString &name : {QStringLiteral("Domyos-Bike-"), QStringLiteral("Domyos-Run-0055"),
                               QStringLiteral("D500V2"), QStringLiteral("H9110 BI9200")})
        EXPECT_FALSE(ftmsbike::domyosPhysicalResistanceGearsEnabled(name, true));
    // The BI9200-only three-byte write gate must remain separate.
    EXPECT_FALSE(ftmsbike::physicalResistanceGearsEnabled(QStringLiteral("Domyos-Bike-0055"), true));
}

TEST(FtmsBikeParserTest, DomyosLocalMinusIsAbsoluteEvenWithAnActiveAppBase) {
    // Nov 30 log: native 8, previous app base 5, tile requests 7. The old
    // relative controller added +2 to 8, sending 10 instead of 7.
    EXPECT_EQ(7, ftmsbike::domyosResistanceIntentTarget(8, 5, 7, false));
    EXPECT_EQ(9, ftmsbike::domyosResistanceIntentTarget(10, 5, 9, false));
    EXPECT_EQ(11, ftmsbike::domyosResistanceIntentTarget(12, 5, 11, false));
    EXPECT_EQ(7, ftmsbike::domyosResistanceIntentTarget(7, 5, 5, true));
    EXPECT_EQ(8, ftmsbike::domyosResistanceIntentTarget(7, 5, 6, true));
    EXPECT_EQ(4, ftmsbike::domyosResistanceIntentTarget(1, -1, 4, true));
    EXPECT_EQ(4, ftmsbike::domyosResistanceIntentTarget(4, 4, 4, true));
    EXPECT_EQ(1, ftmsbike::domyosResistanceIntentTarget(8, 5, 0, false));
    EXPECT_EQ(32, ftmsbike::domyosResistanceIntentTarget(8, 5, 40, false));
    EXPECT_EQ(6, ftmsbike::domyosResistanceIntentTarget(8, 5, 6, false)); // ERG
}

TEST(FtmsBikeParserTest, DomyosFractionalAndNegativeDisplayGearsMapToNativeSteps) {
    EXPECT_EQ(1, ftmsbike::domyosNativeGearSteps(-1.0, -0.75, 0.25));
    EXPECT_EQ(-1, ftmsbike::domyosNativeGearSteps(0, -0.25, 0.25));
    EXPECT_EQ(3, ftmsbike::domyosNativeGearSteps(-0.5, 0.25, 0.25));
    EXPECT_EQ(-2, ftmsbike::domyosNativeGearSteps(12, 10, 1));
    EXPECT_EQ(1, ftmsbike::domyosNativeGearSteps(0, 1, 0));
}

TEST(FtmsBikeParserTest, DomyosRejectedTargetRetryDoesNotOverwriteNewerIntent) {
    EXPECT_TRUE(ftmsbike::shouldRetryDomyosTarget(3, 2, -1, false, false));
    EXPECT_FALSE(ftmsbike::shouldRetryDomyosTarget(3, 3, -1, false, false));
    EXPECT_FALSE(ftmsbike::shouldRetryDomyosTarget(3, 2, 4, false, false));
    EXPECT_FALSE(ftmsbike::shouldRetryDomyosTarget(3, 2, -1, true, false));
    EXPECT_FALSE(ftmsbike::shouldRetryDomyosTarget(3, 2, -1, false, true));
    EXPECT_FALSE(ftmsbike::shouldRetryDomyosTarget(-1, 2, -1, false, false));
    EXPECT_FALSE(ftmsbike::shouldRetryDomyosTarget(33, 2, -1, false, false));
}

TEST(FtmsBikeParserTest, DomyosKnobRecordedIndoorBikeResistanceSequence) {
    const ftmsbike::PhysicalResistanceGearLimits limits{1, 32, 5, 3000};
    // Distinct native levels from 0x2AD2 in issue #6039, including a fast 4->6 turn.
    const int levels[] = {1, 2, 3, 4, 3, 2, 1, 2, 3, 4, 6, 5, 4, 3, 2, 1};
    resistance_t delta = 0;
    EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(-1, levels[0], -1, limits, &delta));
    int total = 0;
    for (unsigned i = 1; i < sizeof(levels) / sizeof(levels[0]); ++i) {
        ASSERT_TRUE(ftmsbike::physicalResistanceGearDelta(levels[i-1], levels[i], -1, limits, &delta));
        EXPECT_EQ(levels[i] - levels[i-1], delta);
        total += delta;
        EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(levels[i], levels[i], -1, limits, &delta));
    }
    EXPECT_EQ(0, total);
    EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(1, 2, 1500, limits, &delta));
    EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(1, 0, -1, limits, &delta));
}

TEST(FtmsBikeParserTest, PhysicalResistanceGearDeltaCoversRecordedNormalShifts) {
    const ftmsbike::PhysicalResistanceGearLimits limits{1, 32, 5, 3000};
    // Full BI9200 QZ-only recorded sequence 1->6->1.
    const int levels[] = {1, 2, 3, 4, 5, 6, 5, 4, 3, 2, 1};
    resistance_t delta = 99;
    for (int i = 1; i < 11; ++i) {
        ASSERT_TRUE(ftmsbike::physicalResistanceGearDelta(
            levels[i - 1], levels[i], -1, limits, &delta));
        EXPECT_EQ(i <= 5 ? 1 : -1, delta);
    }
}

TEST(FtmsBikeParserTest, PhysicalResistanceGearDeltaCoversRecordedFastShifts) {
    const ftmsbike::PhysicalResistanceGearLimits limits{1, 32, 5, 3000};
    // FTMS 0x2ACE from the BI9200 build 1684 log on 2026-11-17.
    const int transitions[][3] = {{23, 25, 2}, {32, 27, -5}, {26, 24, -2},
                                  {24, 21, -3}, {20, 18, -2}, {18, 16, -2}};
    resistance_t delta = 99;
    for (const auto &transition : transitions) {
        ASSERT_TRUE(ftmsbike::physicalResistanceGearDelta(
            transition[0], transition[1], -1, limits, &delta));
        EXPECT_EQ(transition[2], delta);
    }
}

TEST(FtmsBikeParserTest, PhysicalResistanceGearDeltaRejectsUnreliableChanges) {
    const ftmsbike::PhysicalResistanceGearLimits limits{1, 32, 5, 3000};
    resistance_t delta = 99;
    const auto expectIgnored = [&delta, &limits](resistance_t before, resistance_t after, qint64 since) {
        EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(before, after, since, limits, &delta));
        EXPECT_EQ(0, delta);
    };
    expectIgnored(-1, 1, -1);
    expectIgnored(0, 1, -1);
    expectIgnored(1, 1, -1);
    expectIgnored(1, 7, -1); // Greater than the allowlisted device's maximum 5-step jump.
    expectIgnored(27, 20, -1);
    expectIgnored(31, 33, -1);
    expectIgnored(32, 33, -1);
    expectIgnored(2, 3, 0);
    expectIgnored(2, 3, 2999);
    expectIgnored(23, 25, 100);
    expectIgnored(32, 27, 2999);
    EXPECT_TRUE(ftmsbike::physicalResistanceGearDelta(32, 27, 3000, limits, &delta));
    EXPECT_EQ(-5, delta);
    EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(2, 3, -1, limits, nullptr));
}

TEST(FtmsBikeParserTest, PhysicalResistanceGearDeltaHasReusablePerModelLimits) {
    const ftmsbike::PhysicalResistanceGearLimits futureProfile{1, 40, 2, 1500};
    resistance_t delta = 99;
    EXPECT_TRUE(ftmsbike::physicalResistanceGearDelta(32, 34, -1, futureProfile, &delta));
    EXPECT_EQ(2, delta);
    EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(32, 35, -1, futureProfile, &delta));
    EXPECT_EQ(0, delta);
    EXPECT_TRUE(ftmsbike::physicalResistanceGearDelta(32, 34, 1500, futureProfile, &delta));
    EXPECT_EQ(2, delta);
    EXPECT_FALSE(ftmsbike::physicalResistanceGearDelta(32, 34, 1499, futureProfile, &delta));
}

TEST(FtmsBikeParserTest, PhysicalResistanceGearReplayIsUnchangedWhenFeatureDisabled) {
    EXPECT_TRUE(ftmsbike::shouldReplayPhysicalGearChange(false, false));
    EXPECT_TRUE(ftmsbike::shouldReplayPhysicalGearChange(false, true));
    EXPECT_TRUE(ftmsbike::shouldReplayPhysicalGearChange(true, false));
    // Prevent the regression in 1683: native shift must not trigger a second FTMS write.
    EXPECT_FALSE(ftmsbike::shouldReplayPhysicalGearChange(true, true));
}

TEST(FtmsBikeParserTest, PhysicalResistanceTargetPacketUsesNativeFtmsTenths) {
    EXPECT_EQ(QByteArray::fromHex("040a00"),
              ftmsbike::ftmsResistanceTargetPacket(1, 1, 32));
    EXPECT_EQ(QByteArray::fromHex("043c00"),
              ftmsbike::ftmsResistanceTargetPacket(6, 1, 32));
    EXPECT_EQ(QByteArray::fromHex("046e00"),
              ftmsbike::ftmsResistanceTargetPacket(11, 1, 32));
    EXPECT_EQ(QByteArray::fromHex("044001"),
              ftmsbike::ftmsResistanceTargetPacket(32, 1, 32));
    EXPECT_EQ(QByteArray::fromHex("044001"),
              ftmsbike::ftmsResistanceTargetPacket(55, 1, 32));
    EXPECT_TRUE(ftmsbike::ftmsResistanceTargetPacket(8, 20, 1).isEmpty());
}

TEST(FtmsBikeParserTest, DyacoResistancePacketsSendTenthsAsOneByteThenTwo) {
    const QList<QByteArray> level1 = {QByteArray::fromHex("040a"), QByteArray::fromHex("040a00")};
    const QList<QByteArray> level25 = {QByteArray::fromHex("04fa"), QByteArray::fromHex("04fa00")};
    // above 25 the one-byte form is capped instead of wrapping around
    const QList<QByteArray> level26 = {QByteArray::fromHex("04ff"), QByteArray::fromHex("040401")};
    const QList<QByteArray> level40 = {QByteArray::fromHex("04ff"), QByteArray::fromHex("049001")};
    EXPECT_EQ(level1, ftmsbike::dyacoResistancePackets(1));
    EXPECT_EQ(level25, ftmsbike::dyacoResistancePackets(25));
    EXPECT_EQ(level26, ftmsbike::dyacoResistancePackets(26));
    EXPECT_EQ(level40, ftmsbike::dyacoResistancePackets(40));
}

TEST(FtmsBikeParserTest, PhysicalResistanceCommandEchoTracksTargetInsteadOfBlockingAllShifts) {
    // While a 1 -> 6 FTMS command is being applied, intermediate values
    // must not become spurious virtual gears.
    EXPECT_TRUE(ftmsbike::isExpectedResistanceCommandEcho(3, 1, 6, 300, 3000));
    EXPECT_TRUE(ftmsbike::isExpectedResistanceCommandEcho(6, 1, 6, 600, 3000));
    EXPECT_FALSE(ftmsbike::isExpectedResistanceCommandEcho(7, 1, 6, 600, 3000));
    EXPECT_FALSE(ftmsbike::isExpectedResistanceCommandEcho(5, 1, 6, 3000, 3000));
    EXPECT_TRUE(ftmsbike::isExpectedResistanceCommandEcho(7, 10, 6, 600, 3000));
    EXPECT_FALSE(ftmsbike::isExpectedResistanceCommandEcho(11, 10, 6, 600, 3000));
    EXPECT_FALSE(ftmsbike::isExpectedResistanceCommandEcho(11, 10, -1, 600, 3000));
    // A 6 -> 7 hardware press while command 6 -> 6 is pending is NOT an echo.
    EXPECT_FALSE(ftmsbike::isExpectedResistanceCommandEcho(7, 6, 6, 200, 3000));
}

TEST(FtmsBikeParserTest, PhysicalResistanceTargetAvoidsZwiftEchoLoop) {
    EXPECT_TRUE(ftmsbike::shouldWriteResistanceTarget(6, 5, 5));
    // Zwift repeats the same grade every second.
    EXPECT_FALSE(ftmsbike::shouldWriteResistanceTarget(6, 6, 5));
    // Hardware physical shift already reached the requested target.
    EXPECT_FALSE(ftmsbike::shouldWriteResistanceTarget(7, 6, 7));
    EXPECT_TRUE(ftmsbike::shouldWriteResistanceTarget(8, 7, 7));
}

TEST(FtmsBikeParserTest, PhysicalResistanceTargetDoesNotApplyModifierTwice) {
    // Before this fix, bike::changeResistance() produced 6 but update()
    // added gearsModifier()*5 again, yielding 11 on the BI9200.
    EXPECT_EQ(6, ftmsbike::effectiveRequestedResistance(6, 5, true));
    // With the feature disabled, preserve existing FTMS behavior.
    EXPECT_EQ(11, ftmsbike::effectiveRequestedResistance(6, 5, false));
    // Legacy QZ virtual-gear-only request remains unchanged.
    EXPECT_EQ(9, ftmsbike::effectiveRequestedResistance(-1, 10, false));
}

TEST(FtmsBikeParserTest, PhysicalResistanceCommandHistorySuppressesDelayedEchoes) {
    // Real BI9200 build 1707, Nov 25 11:43:13-18: older FTMS responses
    // arrived after newer targets and created false +5/-2 virtual shifts.
    using Command = ftmsbike::PhysicalResistanceCommand;
    QList<Command> history;
    const qint64 start = 1795603393002LL;
    history.append(Command{15, 16, start});
    history.append(Command{15, 21, start + 2000});
    // Even if the latest command targeted 19, the 20 reported by the bike
    // can be a delayed echo of the earlier 15->21 write.
    history.append(Command{20, 19, start + 3000});
    EXPECT_TRUE(ftmsbike::matchesRecentResistanceCommand(20, history, start + 3500, 4000));
    EXPECT_TRUE(ftmsbike::matchesRecentResistanceCommand(18, history, start + 3500, 4000));
    history.append(Command{18, 24, start + 4000});
    EXPECT_TRUE(ftmsbike::matchesRecentResistanceCommand(23, history, start + 4600, 4000));
    EXPECT_TRUE(ftmsbike::matchesRecentResistanceCommand(21, history, start + 4700, 4000));
    // An event outside all commanded trajectories is a possible handlebar shift.
    EXPECT_FALSE(ftmsbike::matchesRecentResistanceCommand(27, history, start + 4700, 4000));
    // Old responses must eventually expire, allowing physical changes again.
    EXPECT_FALSE(ftmsbike::matchesRecentResistanceCommand(20, history, start + 9000, 4000));
}

TEST(FtmsBikeParserTest, PhysicalResistanceCommandHistoryDoesNotHideStableHandlebarPresses) {
    using Command = ftmsbike::PhysicalResistanceCommand;
    const QList<Command> history{Command{6, 6, 1000}};
    EXPECT_TRUE(ftmsbike::matchesRecentResistanceCommand(6, history, 1600, 4000));
    EXPECT_FALSE(ftmsbike::matchesRecentResistanceCommand(7, history, 1600, 4000));
    EXPECT_FALSE(ftmsbike::matchesRecentResistanceCommand(5, history, 1600, 4000));
    // A native 6->7 step still passes the existing pure gear classifier.
    const ftmsbike::PhysicalResistanceGearLimits limits{1, 32, 5, 3000};
    resistance_t delta = 0;
    EXPECT_TRUE(ftmsbike::physicalResistanceGearDelta(6, 7, -1, limits, &delta));
    EXPECT_EQ(1, delta);
}

TEST(FtmsBikeParserTest, PhysicalResistanceSettlingGuardsMotorOvershoot) {
    // Build 1707: a native 4->6 reply after a command 4->5 was not within
    // the nominal trajectory, but was still a motor response at 1.5 s.
    EXPECT_TRUE(ftmsbike::isPhysicalResistanceCommandSettling(1500, 2000));
    EXPECT_TRUE(ftmsbike::isPhysicalResistanceCommandSettling(1999, 2000));
    EXPECT_FALSE(ftmsbike::isPhysicalResistanceCommandSettling(2000, 2000));
    EXPECT_FALSE(ftmsbike::isPhysicalResistanceCommandSettling(-1, 2000));
    // No write recently: native +/- shifts remain available.
    EXPECT_FALSE(ftmsbike::isPhysicalResistanceCommandSettling(5000, 2000));
}

TEST(FtmsBikeParserTest, RelativeResistanceControlCannotAffectOptOutOrOtherFtmsModes) {
    // featureEnabled is true only after exact BLE-name AND gears_from_bike checks.
    EXPECT_TRUE(ftmsbike::shouldUseRelativeResistanceControl(true, true, true, true, -1));
    EXPECT_FALSE(ftmsbike::shouldUseRelativeResistanceControl(false, true, true, true, -1));
    EXPECT_FALSE(ftmsbike::shouldUseRelativeResistanceControl(true, false, true, true, -1));
    EXPECT_FALSE(ftmsbike::shouldUseRelativeResistanceControl(true, true, false, true, -1));
    EXPECT_FALSE(ftmsbike::shouldUseRelativeResistanceControl(true, true, true, false, -1));
    EXPECT_FALSE(ftmsbike::shouldUseRelativeResistanceControl(true, true, true, true, 150));
}

TEST(FtmsBikeParserTest, PhysicalResistanceGradeChangesAreRelativeToManualPosition) {
    // Alejandro's 2% -> 5% example: start at resistance 1, not absolute 24.
    const resistance_t grade2Base = 2;
    const resistance_t grade5Base = 5;
    const resistance_t relative = ftmsbike::relativeResistanceTarget(1, grade2Base, grade5Base);
    EXPECT_EQ(4, relative);
    EXPECT_EQ(4, ftmsbike::relativeResistanceTarget(relative, grade5Base, grade5Base));
    // The rider shifts up twice while Zwift's grade is fixed.
    const resistance_t shifted = relative + 2;
    EXPECT_EQ(7, ftmsbike::relativeResistanceTarget(shifted, 5, 6));
    EXPECT_EQ(1, ftmsbike::relativeResistanceTarget(1, 6, 0));
    EXPECT_EQ(32, ftmsbike::relativeResistanceTarget(31, 1, 20));
}

TEST(FtmsBikeParserTest, PhysicalResistanceShiftReanchorsToNativeWithoutReplayingIt) {
    // A target of 5 may settle at native 6; the next real 6->7 shift must
    // remain level 7, not be overwritten with desired=6.
    EXPECT_EQ(7, ftmsbike::reanchorResistanceTarget(7, 5, 5));
    // Keep the remaining 12-level gradient ramp while accepting a native shift.
    EXPECT_EQ(26, ftmsbike::reanchorResistanceTarget(14, 24, 12));
    EXPECT_EQ(14, ftmsbike::reanchorResistanceTarget(14, -1, -1));
    EXPECT_EQ(32, ftmsbike::reanchorResistanceTarget(32, 31, 11));
}

TEST(FtmsBikeParserTest, PhysicalResistanceGradientRampIsBoundedInBothDirections) {
    EXPECT_EQ(3, ftmsbike::limitedResistanceTarget(1, 24, 2));
    EXPECT_EQ(5, ftmsbike::limitedResistanceTarget(3, 24, 2));
    EXPECT_EQ(22, ftmsbike::limitedResistanceTarget(24, 1, 2));
    EXPECT_EQ(11, ftmsbike::limitedResistanceTarget(10, 11, 2));
    EXPECT_EQ(10, ftmsbike::limitedResistanceTarget(10, 10, 2));
    EXPECT_EQ(10, ftmsbike::limitedResistanceTarget(10, 32, 0));
}

TEST(DaumBikeControlTest, AllowsZeroPowerFallbackWithConnectedVirtualFtmsBike) {
    EXPECT_TRUE(daumbike::shouldWriteResistanceToDaum(true, true, 0));
}

TEST(DaumBikeControlTest, KeepsOrdinaryPendingResistanceBlockedWithConnectedVirtualFtmsBike) {
    EXPECT_FALSE(daumbike::shouldWriteResistanceToDaum(true, true, -1));
}

TEST(DaumBikeControlTest, AllowsDaumResistanceWithoutVirtualFtmsOwnership) {
    EXPECT_TRUE(daumbike::shouldWriteResistanceToDaum(false, false, -1));
    EXPECT_TRUE(daumbike::shouldWriteResistanceToDaum(true, false, -1));
}


TEST(FtmsBikeParserTest, DecodesCycplusR200NativeGearFromRecordedNotification) {
    // R200 31260, CYCPLUS BC2 23402, 2026-11-14 10:40:18 (62 bytes).
    const QByteArray packet = QByteArray::fromHex(
        "fe ef ff ee 20 36 43 59 43 50 4c 55 53 20 42 43 32 20 32 33 34 30 32 00 "
        "be 01 01 09 00 00 43 59 43 50 4c 55 53 20 42 43 32 20 32 33 34 30 32 "
        "00 be 01 01 09 00 00 f2 ff 07 04 00 4e 0c 3c");

    qint16 gear = 0;
    ASSERT_EQ(62, packet.size());
    ASSERT_TRUE(ftmsbike::parseCycplusNativeGear(packet, &gear));
    EXPECT_EQ(-14, gear);
}

TEST(FtmsBikeParserTest, DecodesCycplusR200NativeGearAndReset) {
    QByteArray packet(62, '\0');
    qint16 gear = 42;

    packet[54] = static_cast<char>(0xe7);
    packet[55] = static_cast<char>(0xff);
    ASSERT_TRUE(ftmsbike::parseCycplusNativeGear(packet, &gear));
    EXPECT_EQ(-25, gear);

    packet[54] = 0;
    packet[55] = 0;
    ASSERT_TRUE(ftmsbike::parseCycplusNativeGear(packet, &gear));
    EXPECT_EQ(0, gear);

    packet[54] = 1;
    ASSERT_TRUE(ftmsbike::parseCycplusNativeGear(packet, &gear));
    EXPECT_EQ(1, gear);
}

TEST(FtmsBikeParserTest, RejectsMalformedCycplusGearPackets) {
    qint16 gear = 42;
    EXPECT_FALSE(ftmsbike::parseCycplusNativeGear(QByteArray(61, '\0'), &gear));
    EXPECT_FALSE(ftmsbike::parseCycplusNativeGear(QByteArray(63, '\0'), &gear));
    EXPECT_FALSE(ftmsbike::parseCycplusNativeGear(QByteArray(62, '\0'), nullptr));
    EXPECT_EQ(42, gear);
}

namespace {
class BodytoneSlopeTestBike : public ftmsbike {
  public:
    BodytoneSlopeTestBike() : ftmsbike(false, false, 4, 1.0) {}
    void identify(const QString &name) {
        bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("C4:33:36:33:50:3F")), name, 0);
        Speed = 20.0;
        Cadence = 75.0;
    }
    bool receive(const QByteArray &packet) {
        return QMetaObject::invokeMethod(this, "ftmsCharacteristicChanged", Qt::DirectConnection,
                                        Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()),
                                        Q_ARG(QByteArray, packet));
    }
    bool slopeActive() const { return m_slopeControlEnabled; }
    int pendingPower() const { return requestPower; }
    void refreshSlope() { updateSlopeTargetPower(true); }
    void speedForTest(double speed) { Speed = speed; }
};

class BodytoneSlopePowerTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("BodytoneSlopePower")};
    BodytoneSlopeTestBike device;
    CharacteristicWriteProcessor2AD9 processor{1.0, 4, &device, nullptr};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::weight, 75.0);
        settings.qsettings.setValue(QZSettings::bike_weight, 10.0);
        settings.qsettings.setValue(QZSettings::rolling_resistance, 0.004);
        settings.qsettings.setValue(QZSettings::min_inclination, -20.0);
        settings.qsettings.setValue(QZSettings::zwift_inclination_gain, 1.0);
        settings.qsettings.setValue(QZSettings::zwift_inclination_offset, 0.0);
        settings.qsettings.setValue(QZSettings::bike_power_offset, 0);
        settings.qsettings.setValue(QZSettings::gears_offset, 0.0);
        device.identify(QStringLiteral("AB500SMS-0018"));
        device.setAutoResistance(true);
        QObject::connect(&processor, &CharacteristicWriteProcessor2AD9::ftmsCharacteristicChanged,
                         &device, [this](const QLowEnergyCharacteristic &, const QByteArray &packet) {
                             EXPECT_TRUE(device.receive(packet));
                         });
        QObject::connect(&processor, &CharacteristicWriteProcessor2AD9::changeInclination,
                         &device, &ftmsbike::changeInclination);
    }

    void write(const char *hex, const char *response = "801101") {
        QByteArray reply;
        ASSERT_EQ(CP_OK, processor.writeProcess(0x2AD9, QByteArray::fromHex(hex), reply));
        EXPECT_EQ(QByteArray::fromHex(response), reply);
    }
};
}

TEST_F(BodytoneSlopePowerTest, UsesSharedPhysicsForRecordedAscentAndDescent) {
    // MyWhoosh/QZ trace: +0.98%, +11.48%, back to +0.98%, then -2.01%.
    write("11000062003533");
    ASSERT_TRUE(device.slopeActive());
    const int low = device.pendingPower();
    ASSERT_GT(low, 0);
    write("1100007c043533");
    const int high = device.pendingPower();
    EXPECT_GT(high, low);
    write("11000062003533");
    EXPECT_EQ(low, device.pendingPower());
    write("11000037ff3533");
    EXPECT_LT(device.pendingPower(), low);
    EXPECT_GE(device.pendingPower(), 0);
    EXPECT_FALSE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
}

TEST_F(BodytoneSlopePowerTest, RefreshesWhenSpeedChangesWithoutAnotherGradeFrame) {
    write("110000f4012833");
    const int initial = device.pendingPower();
    device.speedForTest(25.0);
    device.refreshSlope();
    EXPECT_GT(device.pendingPower(), initial);
}

TEST_F(BodytoneSlopePowerTest, GearsAdjustTargetAtConstantGradeAndSpeedForBothBikes) {
    for (const QString &name : {QStringLiteral("AB500SMS-0018"), QStringLiteral("KETTLER BIKE")}) {
        SCOPED_TRACE(name.toStdString());
        device.identify(name);
        device.setGears(0);
        write("110000f4012833");
        device.refreshSlope();
        const int neutral = device.pendingPower();
        ASSERT_GT(neutral, 0);
        device.setGears(-1);
        device.refreshSlope();
        const int lower = device.pendingPower();
        device.setGears(1);
        device.refreshSlope();
        const int higher = device.pendingPower();
        EXPECT_LT(lower, neutral);
        EXPECT_GT(higher, neutral);
        EXPECT_NEAR(neutral - lower, higher - neutral, 1);
    }
}

TEST_F(BodytoneSlopePowerTest, GearScalesFinalPowerRatherThanChangingGrade) {
    for (const QString &name : {QStringLiteral("AB500SMS-0018"), QStringLiteral("KETTLER BIKE")}) {
        SCOPED_TRACE(name.toStdString());
        device.identify(name);
        double ratios[2] = {};
        int i = 0;
        for (const char *grade : {"11000064002833", "110000f4012833"}) {
            device.setGears(0);
            write(grade);
            device.refreshSlope();
            const int neutral = device.pendingPower();
            ASSERT_GT(neutral, 0);
            device.setGears(-1);
            device.refreshSlope();
            ratios[i++] = double(device.pendingPower()) / neutral;
        }
        EXPECT_NEAR(ratios[0], ratios[1], 0.02);
    }
}

TEST_F(BodytoneSlopePowerTest, RichmondReplayUsesRecordedSpeedsAndBoundedGearMultiplier) {
    device.identify(QStringLiteral("KETTLER BIKE"));
    device.setGears(0);
    write("11000064002833"); // 1% grade; fixed replay, not a closed-loop simulation
    for (double speed : {6.8, 7.7, 12.3, 18.7, 25.6, 32.4, 37.5, 38.2}) {
        SCOPED_TRACE(speed);
        device.speedForTest(speed);
        device.setGears(0);
        device.refreshSlope();
        const int neutral = device.pendingPower();
        device.setGears(-1);
        device.refreshSlope();
        EXPECT_NEAR(device.pendingPower(), neutral * 0.98, 1);
        device.setGears(2);
        device.refreshSlope();
        EXPECT_NEAR(device.pendingPower(), neutral * 1.04, 1);
    }
    device.setGears(-100);
    device.refreshSlope();
    EXPECT_EQ(device.pendingPower(), 0);
}

TEST_F(BodytoneSlopePowerTest, NativeErgReplacesSimAndCanReturnToSim) {
    write("110000f4012833");
    ASSERT_TRUE(device.slopeActive());
    write("056400", "800501"); // native 100 W target
    EXPECT_FALSE(device.slopeActive());
    EXPECT_EQ(100, device.pendingPower());
    EXPECT_TRUE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
    write("11000062003533");
    EXPECT_TRUE(device.slopeActive());
    EXPECT_FALSE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
}

TEST_F(BodytoneSlopePowerTest, KeepsSimPowerWhenItMatchesThePreviousErgTarget) {
    const char *grade = "110000f4012833";
    write(grade);
    const int simPower = device.pendingPower();
    ASSERT_GT(simPower, 0);

    QByteArray ergFrame = QByteArray::fromHex("050000");
    ergFrame[1] = static_cast<char>(simPower & 0xff);
    ergFrame[2] = static_cast<char>((simPower >> 8) & 0xff);
    write(ergFrame.toHex().constData(), "800501");
    ASSERT_FALSE(device.slopeActive());
    ASSERT_EQ(device.pendingPower(), simPower);

    write(grade);
    EXPECT_TRUE(device.slopeActive());
    EXPECT_FALSE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
    EXPECT_EQ(device.pendingPower(), simPower);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), simPower);
}

TEST_F(BodytoneSlopePowerTest, StopOrResetDiscardsPendingSimTarget) {
    write("110000f4012833");
    ASSERT_TRUE(device.slopeActive());
    ASSERT_TRUE(device.receive(QByteArray::fromHex("0801")));
    EXPECT_FALSE(device.slopeActive());
    EXPECT_EQ(-1, device.pendingPower());
    write("11000062003533");
    ASSERT_TRUE(device.receive(QByteArray::fromHex("01")));
    EXPECT_FALSE(device.slopeActive());
    EXPECT_EQ(-1, device.pendingPower());
}

TEST_F(BodytoneSlopePowerTest, AutoResistanceOffDoesNotActivateSim) {
    device.setAutoResistance(false);
    write("110000f4012833");
    EXPECT_FALSE(device.slopeActive());
    EXPECT_EQ(-1, device.pendingPower());
}

TEST_F(BodytoneSlopePowerTest, OtherFtmsBikesNeverActivateSimToErg) {
    device.identify(QStringLiteral("SUITO"));
    write("110000f4012833");
    EXPECT_FALSE(device.slopeActive());
    EXPECT_EQ(-1, device.pendingPower());
}

TEST_F(BodytoneSlopePowerTest, MalformedSimDoesNotActivateModel) {
    ASSERT_TRUE(device.receive(QByteArray::fromHex("110000")));
    EXPECT_FALSE(device.slopeActive());
    EXPECT_EQ(-1, device.pendingPower());
}

TEST(BodytoneSlopePowerModelTest, OnlyMatchesActive500ModelNames) {
    EXPECT_TRUE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("AB500SMS-0018")));
    EXPECT_TRUE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("ab500sms-1234")));
    EXPECT_TRUE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("AB500SMS")));
    EXPECT_FALSE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("AB500SMS2-0018")));
    EXPECT_FALSE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("Bodytone XS08")));
    EXPECT_FALSE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("MX-RB 123")));
    EXPECT_FALSE(ftmsbike::usesSlopePowerForDevice(QStringLiteral("SUITO")));
}


// Replay the decoded control-plane events, not complete logs or device IDs.
// The production routing decision and frame transformation are shared with
// update()/ftmsCharacteristicChanged(); Bluetooth hardware is not required.
class FtmsBikeSimulationReplayTestAccess {
  public:
    static bool fresh(quint64 seq, quint64 baseline, qint64 ms) {
        return bike::freshSlopeCadence(seq, baseline, ms);
    }
    static void kettlerLinkState(ftmsbike &bike, QLowEnergyController::ControllerState state) {
        bike.controllerStateChanged(state);
    }
    static int limited(int target, int previous, qint64 ms) {
        return bike::limitSlopeRise(target, previous, ms);
    }
    static void initDone(ftmsbike &bike) {
        bike.initDone = true;
        bike.initRequest = false;
    }
    static void prepareKettlerHandoff(ftmsbike &bike, int resistance) {
        bike.initDone = true;
        bike.initRequest = false;
        bike.powerForced = true;
        bike.resistance_lvl_mode = false;
        bike.Resistance = resistance;
        bike.requestPower = 5;
        bike.requestInclination = -2.0;
        bike.lastRawRequestedInclinationValue = -2.0;
    }
    static QByteArray acceptedSimulation(ftmsbike &bike, const QByteArray &frame) {
        return bike.simulationFrameWithGears(frame);
    }
    static QByteArray pendingReplay(ftmsbike &bike, bool connected = true, bool allowed = true,
                                    bool nativeGears = false) {
        return bike.pendingSimulationGearReplay(connected, allowed, nativeGears);
    }
    static void processedGear(ftmsbike &bike) { bike.lastGearValue = bike.gears(); }
    static bool standaloneInclination(ftmsbike &bike, bool connected, bool bodytone,
                                      bool allowed, double &grade, bool &newRequest) {
        const auto action = bike.standaloneInclinationForUpdate(connected, bodytone, allowed, grade);
        newRequest = action == ftmsbike::StandaloneInclinationAction::NewRequest;
        return action != ftmsbike::StandaloneInclinationAction::None;
    }
    static void consumeStandaloneRequest(ftmsbike &bike) { bike.requestInclination = -100; }
    static void receiveControl(ftmsbike &bike, const QByteArray &command) {
        bike.ftmsCharacteristicChanged(QLowEnergyCharacteristic(), command);
    }
    static void setNativeGearObserved(ftmsbike &bike, bool observed) {
        bike.R200_nativeGearObserved = observed;
    }
    static void configureTransport(ftmsbike &bike, const QString &name, bool enabled) {
        bike.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), name, 0);
        bike.TOPUTURE_TEB5 = ftmsbike::usesToputureFitShowForDevice(name, true);
        bike.toputureFitShowMode = ftmsbike::usesToputureFitShowForDevice(name, enabled);
        bike.toputureFitShowSubscribed = bike.toputureFitShowMode;
        bike.toputureFitShowClock.start();
    }
    static void notify(ftmsbike &bike, quint16 uuid, const char *hex, bool vendor = false) {
        bike.handleNotification(QBluetoothUuid(uuid), QByteArray::fromHex(hex), vendor);
    }
    static int vendorLevel(ftmsbike &bike) { return bike.toputureFitShowControl.observedLevel(); }
    static int power(ftmsbike &bike) { return int(bike.m_watt.value()); }
    static void useVendorControl(ftmsbike &bike, bool enabled) { bike.toputureFitShowMode = enabled; }
    static void setFsIb50(ftmsbike &bike, bool enabled) { bike.FS_IB50 = enabled; }

    static void tick(ftmsbike &bike) { bike.update(); }
    static void stopTimer(ftmsbike &bike) { bike.refresh->stop(); }
    static virtualbike *attachVirtualBike(ftmsbike &bike, bool dircon) {
        auto *manager = dircon ? new DirconManager(&bike, 0, 1.0) : nullptr;
        auto *v = new virtualbike(&bike, false, false, 0, 1.0, false, manager);
        // No physical BLE adapter: instantiate only the same app-side processors
        // normally constructed before advertising.
        v->notif2AD9 = new CharacteristicNotifier2AD9(&bike, v);
        v->notif0002 = new CharacteristicNotifier0002(&bike, v);
        v->notif0004 = new CharacteristicNotifier0004(&bike, v);
        v->writeP2AD9 = new CharacteristicWriteProcessor2AD9(1.0, 0, &bike, v->notif2AD9, v);
        v->writeP0003 = new CharacteristicWriteProcessor0003(1.0, 0, &bike, v->notif0002, v->notif0004, v);
        QObject::connect(v->writeP2AD9, &CharacteristicWriteProcessor2AD9::changeInclination,
                         v, &virtualbike::changeInclination);
        QObject::connect(v, &virtualbike::ftmsCharacteristicChanged, &bike, &ftmsbike::ftmsCharacteristicChanged);
        QObject::connect(v, &virtualbike::changeInclination, &bike, &ftmsbike::changeInclination);
        bike.setVirtualDevice(v, bluetoothdevice::VIRTUAL_DEVICE_MODE::PRIMARY);
        return v;
    }
    static int receiveBleLoad(virtualbike &v, const QByteArray &protobuf, const QByteArray &expectedRaw) {
        const QByteArray raw = v.decodeBleZwiftLoad(protobuf);
        EXPECT_EQ(expectedRaw, raw);
        if (raw.isEmpty())
            return -1;
        QByteArray reply;
        // Exact FTMS callback shared by the BLE 2AD9 and 0003 handlers.
        return v.receiveBleFtmsFrame(QLowEnergyCharacteristic(), raw, reply, true);
    }
    static void receiveBleGear(virtualbike &v, const QByteArray &protobuf) {
        // The BLE handler dispatches the same ratio bytes after its 4-byte prefix.
        v.writeP0003->handleZwiftGear(protobuf.mid(4));
    }
    static int receiveDircon(virtualbike &v, const QByteArray &protobuf) {
        // Use the live manager's processor and signal hookups, not a mock of the
        // virtual-bike connection flag. Only the socket read is substituted.
        auto *p = v.dirconManager->findChild<CharacteristicWriteProcessor0003 *>();
        if (!p)
            return -1;
        QByteArray reply;
        return p->writeProcess(0x0003, protobuf, reply);
    }
    static void receiveIos(virtualbike &v, const QByteArray &raw, qint16 slope, bool &erg) {
        // The Swift bridge already performs the protobuf conversion; reproduce
        // the actual borrowed-buffer callback and slope/power state from it.
        v.receiveIosFtmsFrame(raw, erg);
        if (!erg)
            v.writeP2AD9->changeSlope(slope, 0, 0);
        else
            v.writeP2AD9->changePower(static_cast<quint8>(raw.at(1)) |
                                      (static_cast<quint8>(raw.at(2)) << 8));
    }
    static void disconnectBleOrIos(virtualbike &v) { v.appClientDisconnected(); }
    static void disconnectDircon(virtualbike &v) { v.dirconManager->clientDisconnected(); }
};

namespace {
class SimulationReplayTestBike : public ftmsbike {
  public:
    SimulationReplayTestBike() : ftmsbike(false, false, 0, 1.0) {}
    QList<QByteArray> writes;
    bool hardwareReady = false;
    QLowEnergyController::ControllerState trainerControllerState() const override {
        return QLowEnergyController::DiscoveredState;
    }
    bool trainerControlPointAvailable() const override { return hardwareReady; }
    bool transportBusy = false;
    bool slopePowerTransportReady() const override { return hardwareReady && !transportBusy; }
    bool writeCharacteristic(uint8_t *data, uint8_t size, const QString &, bool, bool) override {
        writes.append(QByteArray(reinterpret_cast<const char *>(data), size));
        return true;
    }
    double pendingInclination() const { return requestInclination; }
    int pendingPower() const { return requestPower; }
    resistance_t pendingResistance() const { return requestResistance; }
};

class FtmsSimulationGearReplayTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FtmsSimulationGearReplay")};
    SimulationReplayTestBike device;
    using Access = FtmsBikeSimulationReplayTestAccess;

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        Access::stopTimer(device);
        settings.qsettings.setValue(QZSettings::gears_zwift_ratio, false);
        settings.qsettings.setValue(QZSettings::gears_custom_table_enabled, false);
        settings.qsettings.setValue(QZSettings::gears_offset, 0.0);
        settings.qsettings.setValue(QZSettings::gears_gain, 1.0);
        settings.qsettings.setValue(QZSettings::zwift_inclination_gain, 1.0);
        settings.qsettings.setValue(QZSettings::zwift_inclination_offset, 0.0);
        settings.qsettings.setValue(QZSettings::min_inclination, -999.0);
        settings.qsettings.setValue(QZSettings::zwift_erg, false);
        device.setAutoResistance(true);
        device.setGears(0);
        Access::processedGear(device);
    }

    void TearDown() override { QZClock::useRealTime(); }

    void setupLocalKettler() {
        Access::configureTransport(device, QStringLiteral("KETTLER BIKE"), false);
        Access::initDone(device);
        device.hardwareReady = true;
        settings.qsettings.setValue(QZSettings::weight, 80.0);
        settings.qsettings.setValue(QZSettings::bike_weight, 8.0);
        settings.qsettings.setValue(QZSettings::rolling_resistance, 0.005);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
        QZClock::simulate(1700000000000);
    }

    void advanceLocalTime(int ms) { QZClock::simulate(QZClock::simulatedMs() + ms); }

    void kettlerSample(int speedHundredths, int halfRpm, int watts = 25) {
        QByteArray data;
        auto append = [&data](quint16 value) {
            char bytes[2];
            qToLittleEndian(value, bytes);
            data.append(bytes, sizeof(bytes));
        };
        append(halfRpm >= 0 ? 0x0044 : 0x0040); // FTMS Indoor Bike Data flags
        append(speedHundredths);
        if (halfRpm >= 0)
            append(halfRpm);
        append(watts);
        Access::notify(device, 0x2ad2, data.toHex().constData());
    }

    int localPowerTick() {
        Access::tick(device);
        if (device.writes.isEmpty())
            return int(device.lastRequestedPower().value());
        EXPECT_EQ(1, device.writes.size());
        const QByteArray frame = device.writes.takeFirst();
        device.writes.clear();
        EXPECT_EQ(3, frame.size());
        if (frame.size() != 3)
            return -1;
        EXPECT_EQ(0x05, quint8(frame.at(0)));
        return qFromLittleEndian<qint16>(frame.constData() + 1);
    }

    int settleLocalGrade(double grade, int speedHundredths, int halfRpm) {
        device.changeInclination(grade, grade); // same slot used by trainprogram::changeInclination
        int power = 0;
        for (int i = 0; i < 35; ++i) {
            advanceLocalTime(1000);
            kettlerSample(speedHundredths, halfRpm);
            power = localPowerTick();
        }
        return power;
    }

    virtualbike *setupTransport(bool dircon = false, bool ratio = false) {
        settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::dircon_server_base_port, 46200);
        settings.qsettings.setValue(QZSettings::zwift_play_emulator, true);
        settings.qsettings.setValue(QZSettings::rouvy_compatibility, false);
        settings.qsettings.setValue(QZSettings::virtualbike_forceresistance, false);
        settings.qsettings.setValue(QZSettings::gears_zwift_ratio, ratio);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
        settings.qsettings.setValue(QZSettings::watt_gain, 1.0);
        settings.qsettings.setValue(QZSettings::watt_offset, 0.0);
        settings.qsettings.setValue(QZSettings::bike_power_offset, 0.0);
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")),
                                                    QStringLiteral("SUITO"), 0);
        device.hardwareReady = true;
        device.setGears(ratio ? 8 : 0);
        Access::processedGear(device); // initial connection baseline, not a replay tick
        auto *v = Access::attachVirtualBike(device, dircon);
        EXPECT_FALSE(v->ftmsDeviceConnected());
        return v;
    }

    void expectWrite(const char *hex) {
        ASSERT_EQ(1, device.writes.size());
        EXPECT_EQ(QByteArray::fromHex(hex), device.writes.constFirst());
        device.writes.clear();
    }
    void tickExpect(const char *hex) {
        Access::tick(device);
        expectWrite(hex);
        Access::tick(device);
        EXPECT_TRUE(device.writes.isEmpty()) << "An unchanged gear must not replay";
    }

    QByteArray accept(const char *hex, double grade) {
        QByteArray result = Access::acceptedSimulation(device, QByteArray::fromHex(hex));
        // CharacteristicWriteProcessor::changeSlope() emits this after routing
        // the original FTMS frame. The standalone request remains pending.
        device.changeInclination(grade, grade);
        return result;
    }

    QByteArray shift(double gear, const char *rawHex) {
        device.setGears(gear);
        const QByteArray replay = Access::pendingReplay(device);
        EXPECT_EQ(QByteArray::fromHex(rawHex), replay);
        if (replay.isEmpty())
            return {};
        const QByteArray result = Access::acceptedSimulation(device, replay);
        Access::processedGear(device);
        EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
        return result;
    }

    void control(const char *hex) {
        Access::receiveControl(device, QByteArray::fromHex(hex));
    }
};
}

// Box Hill 14:42:02: the old path used the reported brake value as
// resistance and sent 11 00 00 e2 04 28 19. A single minus then sent two grades.
TEST_F(FtmsSimulationGearReplayTest, KettlerAutoOffStartsFlatThenSendsOneRelativeStep) {
    device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")),
                                                 QStringLiteral("KETTLER BIKE"), 0);
    device.hardwareReady = true;
    Access::prepareKettlerHandoff(device, 121);
    device.setAutoResistance(false);
    tickExpect("11000000002819");
    EXPECT_EQ(-1, device.pendingPower());
    EXPECT_EQ(-100, device.pendingInclination());
    device.changeInclination(-4.0, -4.0);
    device.setGears(-1);
    tickExpect("110000ceff2819");
    device.setGears(0);
    tickExpect("11000000002819");
    device.setAutoResistance(true);
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
}

TEST_F(FtmsSimulationGearReplayTest, KettlerLocalGpxSettlesOnFlatClimbsAndDescents) {
    setupLocalKettler();
    EXPECT_EQ(100, settleLocalGrade(0.0, 640, 160));
    EXPECT_EQ(146, settleLocalGrade(5.0, 3600, 160));
    EXPECT_EQ(146, settleLocalGrade(5.0, 640, 160));
    EXPECT_DOUBLE_EQ(6.4, device.currentSpeed().value());
    EXPECT_EQ(157, settleLocalGrade(10.0, 640, 160));
    EXPECT_EQ(93, settleLocalGrade(5.0, 640, 90));

    device.setGears(-5);
    EXPECT_EQ(116, settleLocalGrade(5.0, 640, 160));
    EXPECT_EQ(41, settleLocalGrade(-8.0, 640, 160));
    device.setGears(0);
    EXPECT_EQ(46, settleLocalGrade(-8.0, 640, 160));
    device.setGears(5);
    EXPECT_EQ(53, settleLocalGrade(-8.0, 640, 160));
    EXPECT_EQ(126, settleLocalGrade(0.0, 640, 160));
    EXPECT_EQ(187, settleLocalGrade(5.0, 640, 160));
}

TEST_F(FtmsSimulationGearReplayTest, KettlerLocalGpxUsesIndexedGearNeutralAndKeepsExplicitErg) {
    setupLocalKettler();
    settings.qsettings.setValue(QZSettings::gears_zwift_ratio, true);
    device.setGears(12);
    EXPECT_EQ(100, settleLocalGrade(0.0, 640, 160));
    device.setGears(17);
    EXPECT_EQ(126, settleLocalGrade(0.0, 640, 160));

    device.changePower(165);
    Access::tick(device);
    expectWrite("05a500");
    advanceLocalTime(1000);
    kettlerSample(640, 160);
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
}

TEST_F(FtmsSimulationGearReplayTest, KettlerLocalGpxLimitsRiseAndReleasesWithoutCadence) {
    setupLocalKettler();
    settings.qsettings.setValue(QZSettings::bike_power_offset, 10);
    device.changeInclination(-8.0, -8.0);
    device.changeInclination(5.0, 5.0); // last grade wins before the tick
    EXPECT_TRUE(device.writes.isEmpty());
    EXPECT_EQ(0, localPowerTick());
    EXPECT_EQ(0, device.lastRequestedPower().value());

    kettlerSample(640, 160);
    EXPECT_EQ(25, localPowerTick());
    advanceLocalTime(1000);
    kettlerSample(3600, 160); // same RPM is a fresh sample
    EXPECT_EQ(35, localPowerTick());
    advanceLocalTime(1999);
    EXPECT_EQ(45, localPowerTick()); // elapsed budget is capped at one second
    advanceLocalTime(1);
    kettlerSample(3600, -1); // telemetry without cadence cannot renew its age
    Access::tick(device);
    expectWrite("050000");
    kettlerSample(640, 160);
    EXPECT_EQ(25, localPowerTick());
    kettlerSample(640, 0);
    Access::tick(device);
    expectWrite("050000");

    EXPECT_FALSE(Access::fresh(11, 10, -1));
    EXPECT_EQ(83, Access::limited(365, 83, 99));
    EXPECT_EQ(88, Access::limited(365, 83, 500));
}

TEST_F(FtmsSimulationGearReplayTest, KettlerLocalGpxPausesReconnectsAndStopsThroughUpdate) {
    setupLocalKettler();
    EXPECT_EQ(146, settleLocalGrade(5.0, 640, 160));

    device.stop(true);
    device.setPaused(true);
    device.transportBusy = true;
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
    device.transportBusy = false;
    Access::tick(device);
    expectWrite("050000");
    device.setPaused(false);
    kettlerSample(640, 160);
    EXPECT_EQ(25, localPowerTick());
    EXPECT_EQ(146, settleLocalGrade(5.0, 640, 160));

    Access::kettlerLinkState(device, QLowEnergyController::UnconnectedState);
    Access::kettlerLinkState(device, QLowEnergyController::ConnectedState);
    Access::tick(device);
    expectWrite("050000"); // pre-reconnect cadence cannot restore load
    kettlerSample(640, 160);
    EXPECT_EQ(25, localPowerTick());
    advanceLocalTime(1000);
    kettlerSample(640, 160);
    EXPECT_EQ(35, localPowerTick()); // the retained grade needs no new GPX callback

    device.stop(false);
    Access::tick(device);
    expectWrite("050000");
    kettlerSample(640, 160);
    advanceLocalTime(1000);
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
}

TEST_F(FtmsSimulationGearReplayTest, KettlerReconnectDoesNotReplayOldGradeOnTopOfGear) {
    Access::configureTransport(device, QStringLiteral("KETTLER BIKE"), false);
    device.changeInclination(0.69481, 0.69481);
    Access::consumeStandaloneRequest(device);
    device.setGears(-1);
    double grade = 0;
    bool fresh = false;
    EXPECT_FALSE(Access::standaloneInclination(device, false, false, true, grade, fresh));
    device.changeInclination(2.0, 2.0);
    EXPECT_TRUE(Access::standaloneInclination(device, false, false, true, grade, fresh));
    EXPECT_TRUE(fresh);
}

TEST_F(FtmsSimulationGearReplayTest, KettlerHighAutoGearDoesNotBecomeManualSlope) {
    device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")),
                                                 QStringLiteral("KETTLER BIKE"), 0);
    device.hardwareReady = true;
    device.setGears(10);
    Access::prepareKettlerHandoff(device, 140);
    device.setAutoResistance(false);
    tickExpect("11000000002819");
    device.setGears(9);
    tickExpect("110000ceff2819");
}

TEST_F(FtmsSimulationGearReplayTest, KinomapSuitoChangesGearsBetweenSparseGradeFrames) {
    // Dec 18 SUITO + Kinomap trace: 0% at 14:49:11, gear 1/2/3 at
    // +6.7/+16.5/+32.4s; no further SIM packet for ~77s.
    // The test does not sleep: each call represents a subsequent update tick.
    settings.qsettings.setValue(QZSettings::zwift_inclination_gain, 0.3);
    const char *flat = "11000000002122";
    EXPECT_EQ(QByteArray::fromHex(flat), accept(flat, 0));
    EXPECT_DOUBLE_EQ(0, device.pendingInclination()); // not the -100 sentinel
    EXPECT_EQ(QByteArray::fromHex("1100000f002122"), shift(1, flat));
    EXPECT_EQ(QByteArray::fromHex("1100001e002122"), shift(2, flat));
    EXPECT_EQ(QByteArray::fromHex("1100002d002122"), shift(3, flat));
    EXPECT_EQ(QByteArray::fromHex(flat), shift(0, flat));

    // Recorded -1.57% incoming grade, with gear 0 then -2:
    // the recorded trainer writes were -0.47% and -0.77% only on new grades.
    const char *downhill = "11000063ff2122";
    EXPECT_EQ(QByteArray::fromHex("110000d1ff2122"), accept(downhill, -0.471));
    EXPECT_EQ(QByteArray::fromHex("110000b3ff2122"), shift(-2, downhill));
    EXPECT_EQ(QByteArray::fromHex("110000e2ff2122"), accept(flat, 0));
    EXPECT_EQ(QByteArray::fromHex(flat), shift(0, flat));
}

TEST_F(FtmsSimulationGearReplayTest, HistoricalSuitoFramesKeepTheSameOutputAtEachGear) {
    // Public issue #4343, Feb 20 (build 1120). The grade -0.03% arrived
    // at 18:00:26 in gear 1, then gear 2 at 18:00:29. The very same
    // grade was received again at 18:00:37. Replay must match that output.
    device.setGears(1);
    Access::processedGear(device);
    const char *downhill = "110000fdff2820";
    EXPECT_EQ(QByteArray::fromHex("1100002f002820"), accept(downhill, -0.03));
    EXPECT_EQ(QByteArray::fromHex("11000061002820"), shift(2, downhill));
    EXPECT_EQ(QByteArray::fromHex("11000061002820"), accept(downhill, -0.03));

    // Second session from #4343: fractional gear 0.2 with frequent
    // grade changes must preserve the recorded bytes and not compound gain.
    settings.qsettings.setValue(QZSettings::gears_gain, 0.2);
    device.setGears(0.2);
    Access::processedGear(device);
    EXPECT_EQ(QByteArray::fromHex("11000084002821"), accept("1100007a002821", 1.22));
    EXPECT_EQ(QByteArray::fromHex("1100007e002821"), accept("11000074002821", 1.16));
    EXPECT_EQ(QByteArray::fromHex("11000076002821"), accept("1100006c002821", 1.08));
}

TEST_F(FtmsSimulationGearReplayTest, HistoricalZwiftBodytoneFramesAndErgTransition) {
    // Public issue #4779, Jul 3: Zwift on generic FTMS Bodytone SMB1 V3.
    // The initial flat SIM was followed by a zero-watt target (0x05).
    const char *flat = "11000000002833";
    EXPECT_EQ(QByteArray::fromHex(flat), accept(flat, 0));
    control("050000");
    device.setGears(1);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    Access::processedGear(device);
    device.setGears(0);
    Access::processedGear(device);

    // These are actual subsequent grade packets from the same trace.
    EXPECT_EQ(QByteArray::fromHex("11000053002833"), accept("11000053002833", 0.83));
    EXPECT_EQ(QByteArray::fromHex("11000068002833"), accept("11000068002833", 1.04));
    EXPECT_EQ(QByteArray::fromHex("110000ffff2833"), accept("110000ffff2833", -0.01));
    EXPECT_EQ(QByteArray::fromHex("11000031002833"), shift(1, "110000ffff2833"));

    // Synthetic nonzero target and new SIM exercise a complete mode transition.
    // A cached grade must not replace an ERG target even if the write is filtered.
    control("05c800");
    device.setGears(2);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    Access::processedGear(device);
    EXPECT_EQ(QByteArray::fromHex("11000064002833"), accept(flat, 0));
    EXPECT_EQ(QByteArray::fromHex("11000096002833"), shift(3, flat));
}

TEST_F(FtmsSimulationGearReplayTest, OtherModeCommandsAndDisconnectDiscardCachedSimulation) {
    const char *flat = "11000000002833";
    const char *commands[] = {"00", "01", "020000", "030000", "0432", "050000", "0801", "1301", "1100"};
    for (const char *command : commands) {
        device.setGears(0);
        Access::processedGear(device);
        accept(flat, 0);
        control(command);
        device.setGears(1);
        EXPECT_TRUE(Access::pendingReplay(device).isEmpty()) << command;
    }

    Access::processedGear(device);
    accept(flat, 0);
    static_cast<bike *>(&device)->forgetAppCommand();
    device.setGears(2);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
}

TEST_F(FtmsSimulationGearReplayTest, ExistingNativePhysicalAndErgGuardsArePreserved) {
    const char *flat = "11000000002833";
    accept(flat, 0);
    device.setGears(1);
    EXPECT_TRUE(Access::pendingReplay(device, false).isEmpty());
    EXPECT_TRUE(Access::pendingReplay(device, true, false).isEmpty());
    EXPECT_TRUE(Access::pendingReplay(device, true, true, true).isEmpty()); // native Zwift Hub gear mode
    device.setAutoResistance(false);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    device.setAutoResistance(true);
    settings.qsettings.setValue(QZSettings::zwift_erg, true);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    settings.qsettings.setValue(QZSettings::zwift_erg, false);
    Access::setFsIb50(device, true);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    Access::setFsIb50(device, false);
    Access::setNativeGearObserved(device, true);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    Access::setNativeGearObserved(device, false);
    EXPECT_EQ(QByteArray::fromHex(flat), Access::pendingReplay(device));
}

TEST_F(FtmsSimulationGearReplayTest, CachedFrameOwnsBytesFromIosRawData) {
    // iOS passes fromRawData() backed by a temporary receive buffer.
    QByteArray bytes = QByteArray::fromHex("11000000002833");
    QByteArray borrowed = QByteArray::fromRawData(bytes.constData(), bytes.size());
    Access::acceptedSimulation(device, borrowed);
    bytes[3] = static_cast<char>(0x7f);
    device.setGears(1);
    EXPECT_EQ(QByteArray::fromHex("11000000002833"), Access::pendingReplay(device));
}


TEST_F(FtmsSimulationGearReplayTest, NativeZwiftProtobufRatioChangesReplayConvertedSimulation) {
    auto *v = setupTransport(false, true);
    // Public issue #3674, Sep 7, 15:33:22: captured 0003 with extra fields,
    // +0.07% (the log also records its exact converted 0x11).
    ASSERT_EQ(CP_OK, Access::receiveBleLoad(*v, QByteArray::fromHex("042208100e18ec27209003"),
                                            QByteArray::fromHex("11690107003228")));
    ASSERT_TRUE(v->ftmsDeviceConnected());
    const qint64 loadTimestamp = v->whenLastFTMSFrameReceived();
    EXPECT_DOUBLE_EQ(0.07, device.pendingInclination());
    expectWrite("11690197013228"); // 7 + 8*50
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());

    // Ratios 9 and 10 also occur in the public Tacx Flux S trace (#4884).
    // This particular sequence (including a downshift) combines the captured frames.
    Access::receiveBleGear(*v, QByteArray::fromHex("042a0410a89101"));
    ASSERT_DOUBLE_EQ(9, device.gears());
    tickExpect("116901c9013228");
    Access::receiveBleGear(*v, QByteArray::fromHex("042a0410b09f01"));
    ASSERT_DOUBLE_EQ(10, device.gears());
    tickExpect("116901fb013228");
    Access::receiveBleGear(*v, QByteArray::fromHex("042a0410a89101"));
    tickExpect("116901c9013228");
    EXPECT_EQ(loadTimestamp, v->whenLastFTMSFrameReceived());

    // ERG -> SIM: a gear change in ERG must not resurrect the previous SIM.
    ASSERT_EQ(CP_OK, Access::receiveBleLoad(*v, QByteArray::fromHex("0418c801"), QByteArray::fromHex("05c800")));
    expectWrite("05c800");
    ASSERT_TRUE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
    device.gearUp();
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
    ASSERT_EQ(CP_OK, Access::receiveBleLoad(*v, QByteArray::fromHex("0422021000"),
                                            QByteArray::fromHex("11690100003228")));
    ASSERT_FALSE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
    expectWrite("116901f4013228"); // 0 + 10*50
    device.gearDown();
    tickExpect("116901c2013228");

    Access::disconnectBleOrIos(*v);
    EXPECT_FALSE(v->ftmsDeviceConnected());
    EXPECT_EQ(0, v->whenLastFTMSFrameReceived());
    EXPECT_TRUE(Access::pendingReplay(device, true).isEmpty());
    EXPECT_DOUBLE_EQ(-100, device.pendingInclination());
}

TEST_F(FtmsSimulationGearReplayTest, CapturedTacxFluxSConsecutiveZwiftRatiosWithoutGrade) {
    auto *v = setupTransport(false, true);
    // #4884, Aug 3, 2026: 23:44:18 gear 3, 23:44:19 grade +1.98%;
    // 10 shifts (4 to 13) through 23:44:23 with NO new 0003 grade.
    device.setGears(3);
    Access::processedGear(device);
    ASSERT_EQ(CP_OK, Access::receiveBleLoad(*v, QByteArray::fromHex("042203108c03"),
                                            QByteArray::fromHex("116901c6003228")));
    ASSERT_TRUE(v->ftmsDeviceConnected());
    expectWrite("1169015c013228");
    const qint64 loadTimestamp = v->whenLastFTMSFrameReceived();
    const struct { const char *packet; const char *expected; int gear; } shifts[] = {
        {"042a0310dc56", "1169018e013228", 4},
        {"042a03108c60", "116901c0013228", 5},
        {"042a0310e86b", "116901f2013228", 6},
        {"042a0310c477", "11690124023228", 7},
        {"042a0410a08301", "11690156023228", 8},
        {"042a0410a89101", "11690188023228", 9},
        {"042a0410b09f01", "116901ba023228", 10},
        {"042a0410b8ad01", "116901ec023228", 11},
        {"042a0410c0bb01", "1169011e033228", 12},
        {"042a0410f3cb01", "11690150033228", 13}
    };
    for (const auto &shift : shifts) {
        SCOPED_TRACE(shift.gear);
        Access::receiveBleGear(*v, QByteArray::fromHex(shift.packet));
        ASSERT_DOUBLE_EQ(shift.gear, device.gears());
        tickExpect(shift.expected);
    }
    EXPECT_EQ(loadTimestamp, v->whenLastFTMSFrameReceived());
}

TEST_F(FtmsSimulationGearReplayTest, DirconProtobufLocalAndRemoteGearsUseConnectedUpdate) {
    auto *v = setupTransport(true);
    settings.qsettings.setValue(QZSettings::zwift_inclination_gain, 0.5);
    settings.qsettings.setValue(QZSettings::zwift_inclination_offset, 0.25);
    // Public #3674, 15:35:13: -0.49% and exact raw FTMS frame cf ff.
    ASSERT_EQ(CP_OK, Access::receiveDircon(*v, QByteArray::fromHex("0422021061")));
    ASSERT_TRUE(v->ftmsDeviceConnected());
    expectWrite("11690101003228"); // trunc(-49*.5)+25
    device.gearDown();
    tickExpect("116901e8ff3228");
    device.gearDown();
    tickExpect("116901cfff3228");
    device.gearUp();
    tickExpect("116901e8ff3228");
    device.gearUp();
    tickExpect("11690101003228");

    // Real +0.57% frame (#3674, 15:34:08); relative Zwift ratio 8 -> 9 -> 10
    // with QZ's local gear setting (not native trainer gears).
    ASSERT_EQ(CP_OK, Access::receiveDircon(*v, QByteArray::fromHex("0422021072")));
    expectWrite("11690135003228");
    ASSERT_EQ(CP_OK, Access::receiveDircon(*v, QByteArray::fromHex("042a0410a89101")));
    ASSERT_DOUBLE_EQ(1, device.gears());
    tickExpect("1169014e003228");
    ASSERT_EQ(CP_OK, Access::receiveDircon(*v, QByteArray::fromHex("042a0410b09f01")));
    ASSERT_DOUBLE_EQ(2, device.gears());
    tickExpect("11690167003228");
    device.gearDown();
    tickExpect("1169014e003228");

    // #5142, Sep 23 19:55:15: real DIRCON 0003 target of 100 W.
    ASSERT_EQ(CP_OK, Access::receiveDircon(*v, QByteArray::fromHex("041864")));
    expectWrite("056400");
    ASSERT_TRUE(settings.qsettings.value(QZSettings::zwift_erg).toBool());
    device.gearUp();
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
    ASSERT_EQ(CP_OK, Access::receiveDircon(*v, QByteArray::fromHex("0422021000")));
    expectWrite("1169014b003228");
    device.gearDown();
    tickExpect("11690132003228");
    Access::disconnectDircon(*v);
    EXPECT_FALSE(v->ftmsDeviceConnected());
    EXPECT_DOUBLE_EQ(-100, device.pendingInclination());
    EXPECT_TRUE(Access::pendingReplay(device, true).isEmpty());
}

TEST_F(FtmsSimulationGearReplayTest, IosBridgeCapturedSimulationAndGearCallbacks) {
    auto *v = setupTransport();
    settings.qsettings.setValue(QZSettings::zwift_inclination_gain, 0.5);
    settings.qsettings.setValue(QZSettings::zwift_inclination_offset, 0.25);
    bool erg = false;
    // Exactly the converted bytes logged by bikeProvider() in #3674 for
    // the native protobuf 0422021061. App-side Swift itself requires iOS.
    char storage[] = {char(0x11), char(0x69), char(0x01), char(0xcf), char(0xff), char(0x32), char(0x28)};
    Access::receiveIos(*v, QByteArray::fromRawData(storage, sizeof(storage)), -49, erg);
    ASSERT_TRUE(v->ftmsDeviceConnected());
    expectWrite("11690101003228");
    storage[3] = 0; // the bridge buffer no longer belongs to the cached frame
    // These are also the callbacks invoked by SwiftDebug.gearUp/gearDown
    // on receipt of a native Zwift ratio. No new bridge frame arrives.
    device.gearDown();
    tickExpect("116901e8ff3228");
    device.gearDown();
    tickExpect("116901cfff3228");
    device.gearUp();
    tickExpect("116901e8ff3228");
    device.gearUp();
    tickExpect("11690101003228");

    Access::receiveIos(*v, QByteArray::fromHex("05c800"), 0, erg);
    ASSERT_TRUE(erg);
    expectWrite("05c800");
    device.gearUp();
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
    Access::receiveIos(*v, QByteArray::fromHex("11690100003228"), 0, erg);
    ASSERT_FALSE(erg);
    expectWrite("11690132003228");
    device.gearDown();
    tickExpect("11690119003228");

    Access::disconnectBleOrIos(*v);
    EXPECT_FALSE(v->ftmsDeviceConnected());
    EXPECT_TRUE(Access::pendingReplay(device, true).isEmpty());
    EXPECT_DOUBLE_EQ(-100, device.pendingInclination());
}

TEST_F(FtmsSimulationGearReplayTest, NativePhysicalGearTrainerDoesNotReplayProtobufSimulation) {
    auto *v = setupTransport();
    Access::setNativeGearObserved(device, true);
    ASSERT_EQ(CP_OK, Access::receiveBleLoad(*v, QByteArray::fromHex("0422021072"),
                                            QByteArray::fromHex("11690139003228")));
    ASSERT_TRUE(v->ftmsDeviceConnected());
    expectWrite("11690139003228");
    device.gearUp();
    Access::tick(device);
    EXPECT_TRUE(device.writes.isEmpty());
    // Subsequent app grades are forwarded without software gear correction.
    ASSERT_EQ(CP_OK, Access::receiveBleLoad(*v, QByteArray::fromHex("0422021061"),
                                            QByteArray::fromHex("116901cfff3228")));
    expectWrite("116901cfff3228");
}

TEST_F(FtmsSimulationGearReplayTest, StandaloneGpxUsesNewAndLastRawInclinationWithoutExternalReplay) {
    // GPX supplies grade directly via trainprogram::changeInclination.
    double grade = 0.0;
    bool newRequest = false;
    device.changeInclination(4.0, 4.0);
    ASSERT_TRUE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    EXPECT_TRUE(newRequest);
    EXPECT_DOUBLE_EQ(4.0, grade);
    Access::consumeStandaloneRequest(device); // update() consumes the pending request after writing.

    device.setGears(1);
    ASSERT_TRUE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    EXPECT_FALSE(newRequest);
    // Standalone uses grade + gears (legacy), not the external FTMS 50-step formula.
    EXPECT_DOUBLE_EQ(5.0, grade);
    EXPECT_TRUE(Access::pendingReplay(device, false).isEmpty());
    Access::processedGear(device);
    EXPECT_FALSE(Access::standaloneInclination(device, false, false, true, grade, newRequest));

    // The next GPX slope supersedes the last raw grade.
    device.changeInclination(-2.0, -2.0);
    ASSERT_TRUE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    EXPECT_TRUE(newRequest);
    EXPECT_DOUBLE_EQ(-1.0, grade);
    EXPECT_FALSE(Access::standaloneInclination(device, true, false, true, grade, newRequest));
    EXPECT_FALSE(Access::standaloneInclination(device, false, true, true, grade, newRequest));
    Access::consumeStandaloneRequest(device);
    device.setGears(2);
    EXPECT_FALSE(Access::standaloneInclination(device, false, false, false, grade, newRequest));
    Access::setFsIb50(device, true);
    EXPECT_FALSE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
}

TEST_F(FtmsSimulationGearReplayTest, TrainingProgramPowerResistanceAndInclinationStayOnTheirLocalPaths) {
    // Training XML/ZWO uses the same direct device callbacks as homeform's
    // trainprogram connections, not an incoming 2AD9 SIM command.
    settings.qsettings.setValue(QZSettings::bike_power_offset, 0);
    settings.qsettings.setValue(QZSettings::zwift_erg, true);
    device.changePower(200);
    EXPECT_EQ(200, device.pendingPower());
    EXPECT_TRUE(Access::pendingReplay(device, false).isEmpty());

    settings.qsettings.setValue(QZSettings::zwift_erg, false);
    device.changeResistance(12);
    EXPECT_EQ(12, device.pendingResistance());
    EXPECT_TRUE(Access::pendingReplay(device, false).isEmpty());

    device.changeInclination(3.0, 3.0);
    double grade = 0.0;
    bool newRequest = false;
    ASSERT_TRUE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    EXPECT_TRUE(newRequest);
    EXPECT_DOUBLE_EQ(3.0, grade);
    Access::consumeStandaloneRequest(device);
    device.setGears(1);
    ASSERT_TRUE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    EXPECT_FALSE(newRequest);
    EXPECT_DOUBLE_EQ(4.0, grade);
    EXPECT_TRUE(Access::pendingReplay(device, false).isEmpty());
}

TEST(FtmsBikeParserTest, MerachS29CPrefixIsScopedAndCaseInsensitive) {
    EXPECT_TRUE(ftmsbike::isMerachS29C(QStringLiteral("MRK-S29C-7332")));
    EXPECT_TRUE(ftmsbike::isMerachS29C(QStringLiteral("mrk-s29c-1234")));
    EXPECT_FALSE(ftmsbike::isMerachS29C(QStringLiteral("MRK-S29A-7332")));
    EXPECT_FALSE(ftmsbike::isMerachS29C(QStringLiteral("MRK-S28-7332")));
    EXPECT_FALSE(ftmsbike::isMerachS29C(QStringLiteral("MRK-S29C")));
    EXPECT_EQ(QByteArray::fromHex("04 1e 00"), ftmsbike::ftmsResistanceTargetPacket(3, 1, 32));
    EXPECT_EQ(QByteArray::fromHex("04 32 00"), ftmsbike::ftmsResistanceTargetPacket(5, 1, 32));
}

namespace {
QByteArray topFitBytes(const ToputureFitShow::Frame &frame) {
    return QByteArray(reinterpret_cast<const char *>(frame.bytes.data()), int(frame.size));
}
}

TEST(ToputureFitShow, CapturedResistanceCommandsAndEveryLevel) {
    EXPECT_EQ(QByteArray::fromHex("02440506004703"), topFitBytes(ToputureFitShow::resistanceCommand(6)));
    EXPECT_EQ(QByteArray::fromHex("02440507014703"), topFitBytes(ToputureFitShow::resistanceCommand(7, 1)));
    for (int level = 1; level <= 32; ++level) {
        const auto frame = ToputureFitShow::resistanceCommand(level);
        ASSERT_EQ(7u, frame.size);
        EXPECT_EQ(level, frame.bytes[3]);
        EXPECT_EQ(0, frame.bytes[4]);
        EXPECT_TRUE(ToputureFitShow::validFrame(frame.bytes.data(), frame.size));
    }
    EXPECT_EQ(1, ToputureFitShow::resistanceCommand(-5).bytes[3]);
    EXPECT_EQ(32, ToputureFitShow::resistanceCommand(99).bytes[3]);
}

TEST(ToputureFitShow, ValidatesRealStatusAndAck) {
    const auto statusBytes = QByteArray::fromHex("024202a807064c0000cc0900006003");
    ToputureFitShow::Status status;
    ASSERT_TRUE(ToputureFitShow::parseStatus(reinterpret_cast<const uint8_t *>(statusBytes.constData()),
                                           std::size_t(statusBytes.size()), status));
    EXPECT_EQ(1960, status.speedHundredths);
    EXPECT_EQ(6, status.resistance);
    EXPECT_EQ(76, status.cadence);
    EXPECT_EQ(2508, status.powerTenths);
    QByteArray corrupt = statusBytes;
    corrupt[5] = char(7);
    EXPECT_FALSE(ToputureFitShow::parseStatus(reinterpret_cast<const uint8_t *>(corrupt.constData()),
                                            std::size_t(corrupt.size()), status));
    EXPECT_FALSE(ToputureFitShow::parseStatus(reinterpret_cast<const uint8_t *>(statusBytes.constData()), 14, status));
    const auto ack = QByteArray::fromHex("0244054103");
    EXPECT_TRUE(ToputureFitShow::isResistanceAck(reinterpret_cast<const uint8_t *>(ack.constData()), std::size_t(ack.size())));
    EXPECT_FALSE(ToputureFitShow::isResistanceAck(reinterpret_cast<const uint8_t *>(statusBytes.constData()), std::size_t(statusBytes.size())));
}

TEST(ToputureFitShow, RequiresLiveStatusAndAckPlusObservedLevel) {
    ToputureFitShow::Control control;
    EXPECT_FALSE(control.request(6, 0));
    EXPECT_EQ(QByteArray::fromHex("02424203"), topFitBytes(control.tick(0, true)));
    control.observe(1, 200);
    ASSERT_TRUE(control.request(6, 200));
    EXPECT_EQ(QByteArray::fromHex("02440506004703"), topFitBytes(control.tick(250, true)));
    control.ack();
    EXPECT_EQ(6, control.inFlightLevel());
    control.observe(6, 500);
    EXPECT_EQ(0, control.inFlightLevel());
    control.request(6, 500);
    EXPECT_NE(7u, control.tick(500, true).size);
}

TEST(ToputureFitShow, CoalescesTargetsAndCancelsWhenAutomaticOff) {
    ToputureFitShow::Control control;
    control.observe(4, 0);
    control.request(6, 0);
    control.request(7, 0);
    EXPECT_EQ(7, control.tick(0, true).bytes[3]);
    control.request(5, 100);
    control.request(3, 150);
    EXPECT_NE(7u, control.tick(250, true).size);
    control.observe(7, 350);
    control.ack();
    EXPECT_EQ(3, control.tick(500, true).bytes[3]);
    control.request(9, 600);
    EXPECT_NE(7u, control.tick(750, false).size);
    EXPECT_NE(7u, control.tick(1000, true).size);
    EXPECT_EQ(0, control.inFlightLevel());
    control.reset();
    EXPECT_FALSE(control.request(8, 0));
}

TEST(ToputureFitShow, DoesNotBlindlyRetryUnconfirmedTarget) {
    ToputureFitShow::Control control;
    control.observe(4, 0);
    control.request(6, 0);
    ASSERT_EQ(7u, control.tick(0, true).size);
    control.observe(4, 1500);
    control.request(6, 1750);
    EXPECT_NE(7u, control.tick(2000, true).size);
    EXPECT_EQ(6, control.failedLevel());
    control.request(6, 2100);
    EXPECT_NE(7u, control.tick(2250, true).size);
    control.request(7, 2300);
    EXPECT_EQ(7, control.tick(2500, true).bytes[3]);
    EXPECT_FALSE(control.request(8, 5000));
    EXPECT_NE(7u, control.tick(5000, true).size);
}

TEST(ToputureFitShow, OptInAndExactModelIsolation) {
    EXPECT_TRUE(ftmsbike::usesToputureFitShowForDevice("Toputure TEB5", true));
    EXPECT_TRUE(ftmsbike::usesToputureFitShowForDevice("Toputure TBE5-1234", true));
    EXPECT_FALSE(ftmsbike::usesToputureFitShowForDevice("Toputure TEB5", false));
    EXPECT_FALSE(ftmsbike::usesToputureFitShowForDevice("Toputure TEB50", true));
    EXPECT_FALSE(ftmsbike::usesToputureFitShowForDevice("Toputure TEB1", true));
    EXPECT_FALSE(ftmsbike::usesToputureFitShowForDevice("Sport01", true));
    EXPECT_FALSE(ftmsbike::usesToputureFitShowForDevice("FS-IB50", true));
    EXPECT_FALSE(ftmsbike::usesToputureFitShowForDevice("BI9200", true));
}

TEST_F(FtmsSimulationGearReplayTest, VendorControlIsolatesStandaloneAndCachedSimulation) {
    double grade = 0;
    bool newRequest = false;
    device.changeInclination(4.0, 4.0);
    Access::useVendorControl(device, true);
    EXPECT_FALSE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    Access::useVendorControl(device, false);
    EXPECT_TRUE(Access::standaloneInclination(device, false, false, true, grade, newRequest));
    Access::consumeStandaloneRequest(device);
    Access::acceptedSimulation(device, QByteArray::fromHex("11000090010000"));
    device.setGears(1);
    ASSERT_FALSE(Access::pendingReplay(device).isEmpty());
    Access::useVendorControl(device, true);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
    control("01");
    Access::useVendorControl(device, false);
    EXPECT_TRUE(Access::pendingReplay(device).isEmpty());
}

TEST(ToputureFitShow, ObservedLevelWithoutAckDoesNotRetryAndNextTargetWorks) {
    // TEB5 ride: 5 -> 7 was reported twice without a 44 05 ACK.
    // The following level 8 had both the ACK and the matching status.
    ToputureFitShow::Control control;
    control.observe(5, 0);
    ASSERT_TRUE(control.request(7, 0));
    EXPECT_EQ(7, control.tick(0, true).bytes[3]);
    control.observe(7, 500);
    control.observe(7, 1500);
    EXPECT_NE(7u, control.tick(2000, true).size);
    EXPECT_EQ(7, control.failedLevel());
    ASSERT_TRUE(control.request(8, 2250));
    EXPECT_EQ(8, control.tick(2250, true).bytes[3]);
    control.ack();
    control.observe(8, 2750);
    EXPECT_EQ(0, control.inFlightLevel());
    EXPECT_EQ(0, control.failedLevel());
}

TEST_F(FtmsSimulationGearReplayTest, RecordedMixedNotificationsChooseExactlyOneTransport) {
    // Real TEB5 notifications: native 2AD2 (Dec 9), FFF1 (Dec 14).
    // Both arrive on some consoles. A dropped packet must not add another crank.
    const char *native = "540bbe057200000000cf000000ffffff000100";
    const char *status = "024202080708460000e5080000ec03";
    settings.qsettings.setValue(QZSettings::speed_power_based, false);
    settings.qsettings.setValue(QZSettings::toputure_teb1, false);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
    settings.qsettings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("Disabled"));
    settings.qsettings.setValue(QZSettings::watt_gain, 1.0);
    settings.qsettings.setValue(QZSettings::watt_offset, 0.0);
    for (bool enabled : {false, true}) {
        SimulationReplayTestBike bike;
        Access::stopTimer(bike);
        Access::configureTransport(bike, QStringLiteral("Toputure TEB5"), enabled);
        const auto initial = bike.currentCrankRevolutions();
        Access::notify(bike, 0x2ad2, native);
        EXPECT_EQ(initial + (enabled ? 0 : 1), bike.currentCrankRevolutions());
        Access::notify(bike, 0xfff1, status, true);
        EXPECT_EQ(initial + 1, bike.currentCrankRevolutions());
        EXPECT_NEAR(enabled ? 18.0 : 14.7, bike.currentSpeed().value(), 0.01);
        EXPECT_EQ(enabled ? 70 : 57, bike.currentCadence().value());
        EXPECT_EQ(enabled ? 228 : 207, Access::power(bike));
        EXPECT_EQ(enabled ? 8 : 0, Access::vendorLevel(bike));
        if (enabled) {
            EXPECT_EQ(8, bike.currentResistance().value());
            Access::notify(bike, 0x2ad2, "21001400");
            Access::notify(bike, 0x2ace, "00000000");
            Access::notify(bike, 0x2ad2, native);
            Access::notify(bike, 0xfff1, "024202b8061643000059070000f503", false);
            EXPECT_EQ(initial + 1, bike.currentCrankRevolutions());
            EXPECT_EQ(8, bike.currentResistance().value());
            EXPECT_EQ(228, Access::power(bike));
        }
        EXPECT_TRUE(bike.writes.isEmpty());
    }
}

TEST_F(FtmsSimulationGearReplayTest, VendorOptionDoesNotRedirectOtherFtmsBikes) {
    // Captured KICKR frame from replay-ftms-bike-kickr.csv.
    settings.qsettings.setValue(QZSettings::speed_power_based, false);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
    settings.qsettings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("Disabled"));
    settings.qsettings.setValue(QZSettings::watt_gain, 1.0);
    settings.qsettings.setValue(QZSettings::watt_offset, 0.0);
    for (bool enabled : {false, true}) {
        SimulationReplayTestBike bike;
        Access::stopTimer(bike);
        Access::configureTransport(bike, QStringLiteral("KICKR CORE"), enabled);
        Access::notify(bike, 0x2ad2, "4400d80274004300");
        Access::notify(bike, 0xfff1, "024202080708460000e5080000ec03", true);
        EXPECT_EQ(0, Access::vendorLevel(bike));
        EXPECT_NEAR(7.28, bike.currentSpeed().value(), 0.01);
        EXPECT_EQ(58, bike.currentCadence().value());
        EXPECT_EQ(67, Access::power(bike));
        EXPECT_TRUE(bike.writes.isEmpty());
    }
}
