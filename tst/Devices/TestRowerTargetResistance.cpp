#include <gtest/gtest.h>
#include <QTemporaryDir>
#include <QSettings>

#include "devices/rower.h"
#include "TestProformRowerParser.h"

class RowerTargetResistanceTestDevice : public rower {
  public:
    void setReportedResistance(resistance_t resistance) { Resistance = resistance; }
};

TEST(RowerTargetResistanceRegressionTest, JorotoTelemetryChangesDoNotReplaceRawResistanceBase) {
    RowerTargetResistanceTestDevice device;
    device.setAutoResistance(false);

    // Reproduce the JOROTO MR40 support case: the rower reports resistance 1,
    // then flips to 2 while Target Resistance is increasing the difficulty gain.
    device.setDifficult(1.0);
    device.setReportedResistance(1);
    device.changeResistance(device.currentResistance().value());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 1.0);

    device.setReportedResistance(2);
    device.setDifficult(2.0);
    device.changeResistance(device.currentResistance().value());

    // Keep raw resistance 1 as the base: 1 * 2.0 == 2. The old behavior
    // replaced the base with telemetry 2 and jumped to 2 * 2.0 == 4.
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 2.0);

    device.setDifficult(3.0);
    device.changeResistance(device.currentResistance().value());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 3.0);
}

TEST(RowerTargetResistanceRegressionTest, ExplicitResistanceRequestStillReplacesRawBase) {
    RowerTargetResistanceTestDevice device;
    device.setAutoResistance(false);

    device.setDifficult(2.0);
    device.setReportedResistance(1);
    device.changeResistance(1);
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 2.0);

    // With unchanged difficulty this is a real new raw request, not a Target
    // Resistance multiplier reapplication.
    device.changeResistance(3);
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 6.0);

    device.setReportedResistance(1);
    device.setDifficult(3.0);
    device.changeResistance(device.currentResistance().value());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 9.0);
}

#include "virtualdevices/virtualrowerftms.h"

TEST(VirtualRowerFTMSResistanceTest, EncodesResistanceBetweenPowerAndEnergyWithinDefaultMtu) {
    const QByteArray legacy = QByteArray::fromHex("2c0328c8007011019600dc004b004b004b8c00");
    const QByteArray frame = virtualrowerftms::withResistanceTelemetry(legacy, 12, true);
    EXPECT_EQ(frame, QByteArray::fromHex("ac0328c8007011019600dc000c004b004b004b8c"));
    ASSERT_EQ(frame.size(), 20);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(0)), 0xac);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(1)), 0x03);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(7)), 0x01); // 24-bit distance, not truncated to 16 bits
    EXPECT_EQ(static_cast<uint8_t>(frame.at(10)), 220); // instantaneous power
    EXPECT_EQ(static_cast<uint8_t>(frame.at(12)), 12);  // resistance level, SINT16 resolution 1
    EXPECT_EQ(static_cast<uint8_t>(frame.at(13)), 0);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(14)), 75);  // energy follows resistance
    EXPECT_EQ(static_cast<uint8_t>(frame.at(19)), 140); // heart rate is the final byte
}

TEST(VirtualRowerFTMSResistanceTest, AcceptsUint8AndExtendedSint16Tenths) {
    int level = 0;
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("0478"), 24, &level));
    EXPECT_EQ(level, 12);
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("047800"), 24, &level));
    EXPECT_EQ(level, 12);
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("04f000"), 24, &level));
    EXPECT_EQ(level, 24);
    EXPECT_EQ(virtualrowerftms::targetResistanceChangedStatus(12), QByteArray::fromHex("077800"));
}

TEST(VirtualRowerFTMSResistanceTest, RejectsMalformedOutOfRangeAndFractionalLevels) {
    int level = 0;
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("04"), 24, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("04780000"), 24, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("04fa00"), 24, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("040500"), 24, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("047b00"), 24, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("04f000"), 15, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("05f000"), 24, &level));
}

TEST(VirtualRowerFTMSResistanceTest, SupportsIndependentRowerRanges) {
    EXPECT_EQ(virtualrowerftms::supportedResistanceRange(1, 15, 1), QByteArray::fromHex("0a0096000a00"));
    EXPECT_EQ(virtualrowerftms::supportedResistanceRange(1, 24, 1), QByteArray::fromHex("0a00f0000a00"));
    EXPECT_EQ(virtualrowerftms::supportedResistanceRange(1, 32, 1), QByteArray::fromHex("0a0040010a00"));
    EXPECT_EQ(virtualrowerftms::supportedResistanceRange(1, 25, 1), QByteArray::fromHex("0a00fa000a00"));

    int level = 0;
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("044001"), 1, 32, 1, &level));
    EXPECT_EQ(level, 32);
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("044001"), 1, 24, 1, &level));
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("04f000"), 1, 24, 1, &level));
    EXPECT_EQ(level, 24);
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("049600"), 1, 15, 1, &level));
    EXPECT_EQ(level, 15);
}

TEST(VirtualRowerFTMSResistanceTest, EnforcesDeviceSpecificMinimumAndStep) {
    int level = 0;
    EXPECT_TRUE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("041e00"), 1, 15, 2, &level));
    EXPECT_EQ(level, 3);
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("041400"), 1, 15, 2, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("040a00"), 2, 15, 1, &level));
    EXPECT_FALSE(virtualrowerftms::decodeTargetResistance(QByteArray::fromHex("041400"), 2, 15, 0, &level));
}

TEST(VirtualRowerFTMSResistanceTest, OmitsResistanceFieldForRowerWithoutTelemetry) {
    // Master now preserves the full 24-bit distance even without resistance.
    const QByteArray legacy = QByteArray::fromHex("2c0328c8007011019600dc004b004b004b8c00");
    const QByteArray frame = virtualrowerftms::withResistanceTelemetry(legacy, 0, false);
    EXPECT_EQ(frame, legacy);
    ASSERT_EQ(frame.size(), 19);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(0)), 0x2c);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(1)), 0x03);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(7)), 1); // preserve master's 24-bit distance
    EXPECT_EQ(static_cast<uint8_t>(frame.at(12)), 75); // energy immediately follows power
    EXPECT_EQ(static_cast<uint8_t>(frame.at(17)), 140);
    EXPECT_EQ(static_cast<uint8_t>(frame.at(18)), 0); // preserve Bkool HRM offset byte
}

TEST(VirtualRowerFTMSResistanceTest, UnknownRowerDoesNotClaimControlOrTelemetry) {
    RowerTargetResistanceTestDevice unknownRower;
    const auto caps = unknownRower.ftmsResistanceCapabilities();
    EXPECT_FALSE(caps.canControl);
    EXPECT_FALSE(caps.hasTelemetry);
    EXPECT_EQ(caps.minLevel, 1);
    EXPECT_EQ(caps.maxLevel, 15);
    EXPECT_EQ(caps.stepLevel, 1);
}

namespace {
class ControllableFtmsRower : public RowerTargetResistanceTestDevice {
public:
    FtmsRowerResistanceCapabilities capabilities{true, true, 1, 24, 1};
    FtmsRowerResistanceCapabilities ftmsResistanceCapabilities() const override { return capabilities; }
    resistance_t pendingResistance() const { return requestResistance; }
};
}

TEST(VirtualRowerFTMSResistanceTest, FeatureBitsReflectOnlyResistanceCapabilities) {
    EXPECT_EQ(virtualrowerftms::machineFeatures(true, true), QByteArray::fromHex("831400000ce00000"));
    EXPECT_EQ(virtualrowerftms::machineFeatures(true, false), QByteArray::fromHex("8314000008e00000"));
    EXPECT_EQ(virtualrowerftms::machineFeatures(false, false), QByteArray::fromHex("0314000008e00000"));
    EXPECT_EQ(virtualrowerftms::machineFeatures(false, true), QByteArray::fromHex("031400000ce00000"));
}

TEST(VirtualRowerFTMSResistanceTest, LegacyPacketsRemainByteForByteUnchanged) {
    for (const QByteArray &legacy : {QByteArray::fromHex("2c030000000000000000000000000000000000"),
                                     QByteArray::fromHex("2c0328c800ffffff9600dc004b004b004b8c00")}) {
        ASSERT_EQ(legacy.size(), 19);
        EXPECT_EQ(virtualrowerftms::withResistanceTelemetry(legacy, 24, false), legacy);
    }
    const QByteArray malformed = QByteArray::fromHex("2c03");
    EXPECT_EQ(virtualrowerftms::withResistanceTelemetry(malformed, 12, true), malformed);
}

TEST(VirtualRowerFTMSResistanceTest, SignedResistancePreservesAllOtherFields) {
    const QByteArray legacy = QByteArray::fromHex("2c0328c8007011019600dc004b004b004b8c00");
    EXPECT_EQ(virtualrowerftms::withResistanceTelemetry(legacy, -2, true),
              QByteArray::fromHex("ac0328c8007011019600dc00feff4b004b004b8c"));
}

TEST(VirtualRowerFTMSResistanceTest, AcceptedCommandQueuesRealRowerRequestAndDisablesErg) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QSettings settings(dir.filePath("ftms.ini"), QSettings::IniFormat);
    settings.setValue(QZSettings::zwift_erg, true);
    ControllableFtmsRower device;
    device.setAutoResistance(true);
    device.setDifficult(1.0);
    int emitted = 0;
    QObject::connect(&device, &rower::resistanceChanged, &device, [&](resistance_t) { ++emitted; });
    const auto request = virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex("047800"), settings);
    EXPECT_TRUE(request.accepted());
    EXPECT_EQ(request.response(), QByteArray::fromHex("800401"));
    EXPECT_EQ(request.level, 12);
    EXPECT_DOUBLE_EQ(device.pendingResistance(), 12);
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 12);
    EXPECT_EQ(emitted, 1);
    EXPECT_FALSE(settings.value(QZSettings::zwift_erg).toBool());
}

TEST(VirtualRowerFTMSResistanceTest, NoWriteAndManualModeRejectWithoutStateChanges) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QSettings settings(dir.filePath("ftms.ini"), QSettings::IniFormat);
    settings.setValue(QZSettings::zwift_erg, true);
    ControllableFtmsRower device;
    device.setAutoResistance(true);
    int emitted = 0;
    QObject::connect(&device, &rower::resistanceChanged, &device, [&](resistance_t) { ++emitted; });
    const auto cmd = QByteArray::fromHex("047800");
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&device, false, cmd, settings).response(), QByteArray::fromHex("800405"));
    device.setAutoResistance(false);
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&device, true, cmd, settings).response(), QByteArray::fromHex("800405"));
    EXPECT_EQ(emitted, 0);
    EXPECT_DOUBLE_EQ(device.pendingResistance(), -1);
    EXPECT_TRUE(settings.value(QZSettings::zwift_erg).toBool());
}

TEST(VirtualRowerFTMSResistanceTest, UnsupportedAndMalformedCommandsDoNotChangeErgOrQueue) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QSettings settings(dir.filePath("ftms.ini"), QSettings::IniFormat);
    settings.setValue(QZSettings::zwift_erg, true);
    RowerTargetResistanceTestDevice unknown;
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&unknown, true, QByteArray::fromHex("047800"), settings).response(),
              QByteArray::fromHex("800402"));
    ControllableFtmsRower device;
    device.setAutoResistance(true);
    device.capabilities.canControl = false;
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex("047800"), settings).response(),
              QByteArray::fromHex("800402"));
    device.capabilities.canControl = true;
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex("04"), settings).response(),
              QByteArray::fromHex("800403"));
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex("04fa00"), settings).response(),
              QByteArray::fromHex("800403"));
    EXPECT_DOUBLE_EQ(device.pendingResistance(), -1);
    EXPECT_TRUE(settings.value(QZSettings::zwift_erg).toBool());
}

TEST(VirtualRowerFTMSResistanceTest, ExplicitTargetsUseExistingDifficultyAndGearsWithoutOverflow) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QSettings settings(dir.filePath("ftms.ini"), QSettings::IniFormat);
    ControllableFtmsRower device;
    device.setAutoResistance(true);
    device.setGears(1);
    device.setDifficult(1.0);
    device.changeResistance(3);
    device.setReportedResistance(5);
    device.setDifficult(2.0);
    // Raw 5 equals hardware telemetry, but this is an explicit FTMS request,
    // not the old local difficulty reapplication heuristic.
    const auto request = virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex("043200"), settings);
    EXPECT_TRUE(request.accepted());
    EXPECT_DOUBLE_EQ(device.pendingResistance(), 11);
    settings.setValue(QZSettings::zwift_erg, true);
    // Raw 24 is valid, but 24 * 2 + 1 exceeds the device's declared range.
    EXPECT_EQ(virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex("04f000"), settings).response(),
              QByteArray::fromHex("800403"));
    EXPECT_DOUBLE_EQ(device.pendingResistance(), 11);
    EXPECT_TRUE(settings.value(QZSettings::zwift_erg).toBool());
}

#include "devices/ftmsrower/ftmsrower.h"

TEST(VirtualRowerFTMSResistanceTest, OnlyVerifiedProform750rAcceptsRecordedTargets) {
    TestSettings ts(QStringLiteral("QZ ProForm Rower Tests"), QStringLiteral("750R virtual FTMS"));
    ts.activate();
    ts.qsettings.clear();
    const QBluetoothDeviceInfo info(QBluetoothUuid(QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002")),
                                    QStringLiteral("I_RW"), 0);
    proformrower device(false, true);
    device.bluetoothDevice = info;
    device.setAutoResistance(true);
    device.setDifficult(1.0);
    const auto request = [&](const char *hex) {
        return virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex(hex), ts.qsettings);
    };
    EXPECT_FALSE(device.ftmsResistanceCapabilities().hasTelemetry);
    EXPECT_FALSE(request("044600").accepted());
    ts.qsettings.setValue(QZSettings::proform_rower_750r, true);
    ts.qsettings.sync();
    EXPECT_TRUE(device.ftmsResistanceCapabilities().hasTelemetry);
    EXPECT_EQ(device.ftmsResistanceCapabilities().maxLevel, 24);
    EXPECT_TRUE(request("0446").accepted());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 7);
    EXPECT_TRUE(request("048c").accepted());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 14);
    EXPECT_EQ(virtualrowerftms::targetResistanceChangedStatus(14), QByteArray::fromHex("078c00"));
    EXPECT_TRUE(request("044600").accepted());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 7);
    EXPECT_TRUE(request("048c00").accepted());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 14);
    EXPECT_FALSE(request("04fa00").accepted());
    proformrower readOnly(true, true);
    readOnly.bluetoothDevice = info;
    EXPECT_FALSE(readOnly.ftmsResistanceCapabilities().canControl);
    device.bluetoothDevice = QBluetoothDeviceInfo();
    EXPECT_FALSE(request("044600").accepted());
    device.bluetoothDevice = info;
    ts.qsettings.setValue(QZSettings::proform_rower_sport_rl, true);
    ts.qsettings.sync();
    EXPECT_FALSE(request("044600").accepted());
    EXPECT_DOUBLE_EQ(device.lastRequestedResistance().value(), 14);
    ts.qsettings.setValue(QZSettings::proform_rower_sport_rl, false);
    ts.qsettings.setValue(QZSettings::proform_rower_sport_rl_pfrw48120, true);
    ts.qsettings.sync();
    proformrower sport(true, true);
    sport.bluetoothDevice = info;
    EXPECT_FALSE(sport.ftmsResistanceCapabilities().hasTelemetry);
    ts.deactivate();
}

TEST(VirtualRowerFTMSResistanceTest, GenericFtmsRowerRemainsReadOnly) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QSettings settings(dir.filePath("ftms.ini"), QSettings::IniFormat);
    settings.setValue(QZSettings::zwift_erg, true);
    ftmsrower device(false, true);
    device.setAutoResistance(true);
    int emitted = 0;
    QObject::connect(&device, &rower::resistanceChanged, &device, [&](resistance_t) { ++emitted; });
    EXPECT_FALSE(device.ftmsResistanceCapabilities().hasTelemetry);
    EXPECT_FALSE(device.ftmsResistanceCapabilities().canControl);
    for (const char *hex : {"0446", "048c", "044600", "048c00"}) {
        const auto request = virtualrowerftms::applyTargetResistance(&device, true, QByteArray::fromHex(hex), settings);
        EXPECT_EQ(request.response(), QByteArray::fromHex("800402"));
    }
    EXPECT_EQ(emitted, 0);
    EXPECT_TRUE(settings.value(QZSettings::zwift_erg).toBool());
}
