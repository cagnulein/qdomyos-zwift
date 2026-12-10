#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "characteristics/characteristicnotifier0002.h"
#include "characteristics/characteristicnotifier0004.h"
#include "characteristics/characteristicwriteprocessor0003.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "characteristics/characteristicwriteprocessore005.h"
#include "devices/bike.h"
#include "devices/echelonconnectsport/echelonconnectsport.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "virtualdevices/virtualbike.h"

// Issue 5316: on a bike that opts in (FitPlus with the Virtufit Etappe layout), the app's resistance is kept
// but not applied while the T.Power(W) tile re-sends its target, and "Return to app" restores it at once.
// FTMS over BLE and over DIRCON both reach the bike through CharacteristicWriteProcessor2AD9::writeProcess();
// the iOS BLE bridge goes through virtualbike::applyIosAppCommands().

namespace {
class ReleaseTestBike : public bike {
  public:
    bool targetPowerReleaseSupported() override { return supported; }
    resistance_t resistanceFromPowerRequest(uint16_t power) override { return power / 10; }
    resistance_t rawResistance() const { return lastRawRequestedResistanceValue; }
    int pendingPower() const { return requestPower; }
    resistance_t pendingResistance() const { return requestResistance; }
    bool supported = true;
};

class NativeErgTestBike : public ftmsbike {
  public:
    NativeErgTestBike() : ftmsbike(false, false, 0, 1) { ergModeSupported = true; }
    int pendingPower() const { return requestPower; }
};

const char *kGrade5 = "110000f4012833";  // simulation parameters, grade 5.00 %
const char *kGrade10 = "110000e8032833"; // grade 10.00 %
const char *kLevel5 = "0432";            // target resistance level 5.0
const char *kPower200 = "05c800";
const char *kPower150 = "059600";

class TargetPowerReleaseTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("TargetPowerRelease")};
    ReleaseTestBike device;
    CharacteristicWriteProcessor2AD9 processor{1, 0, &device, nullptr};
    QByteArray lastReply;

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
    }

    void write(const char *hex) {
        lastReply.clear();
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex(hex), lastReply), CP_OK);
    }

    // T.Power(W) "+": homeform::Plus() sets zwift_erg and the target, homeform::update() starts the loop
    void tilePlus(int32_t power) {
        settings.qsettings.setValue(QZSettings::zwift_erg, true);
        device.changePower(power);
        device.setTargetPowerOverrideActive(true);
    }

    bool ergMode() { return settings.qsettings.value(QZSettings::zwift_erg, false).toBool(); }

    // what the same command does with no override, on a fresh bike
    // (writeProcess() sets zwift_erg in the shared settings: kept as it was, so it doesn't hide the checks around)
    resistance_t referenceResistance(const char *hex) {
        const QVariant ergBefore = settings.qsettings.value(QZSettings::zwift_erg);
        ReleaseTestBike reference;
        CharacteristicWriteProcessor2AD9 referenceProcessor(1, 0, &reference, nullptr);
        QByteArray reply;
        referenceProcessor.writeProcess(0x2AD9, QByteArray::fromHex(hex), reply);
        if (ergBefore.isValid()) {
            settings.qsettings.setValue(QZSettings::zwift_erg, ergBefore);
        } else {
            settings.qsettings.remove(QZSettings::zwift_erg);
        }
        return reference.rawResistance();
    }

    // The iOS bridge passes the latest load frame, or an empty frame on a tick with no new command.
    void iosTick(const char *latestHex, qint64 lastFrame, qint64 now) {
        virtualbike::applyIosAppCommands(&processor, &device, QByteArray::fromHex(latestHex), lastFrame, now);
    }
};
} // namespace

TEST_F(TargetPowerReleaseTest, FtmsGradeAndResistanceReplaceOnlyAppErg) {
    for (const char *op : {kGrade5, kLevel5}) {
        SCOPED_TRACE(op);
        write(kPower200);
        processor.changePower(200); // The periodic resend keeps the app as the owner.
        write(op);
        EXPECT_FALSE(ergMode());
        EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);
        EXPECT_EQ(device.pendingPower(), -1);
        EXPECT_EQ(device.pendingResistance(), referenceResistance(op));

        write(kPower200);
        device.changePower(200); // Preset, local workout or MQTT with the exact same watts.
        processor.changePower(200);
        write(op);
        EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
        EXPECT_EQ(device.pendingPower(), 200);
    }
}

TEST_F(TargetPowerReleaseTest, NativeFtmsReleasesBeforeForwardingAndWithoutForcedResistance) {
    NativeErgTestBike native;
    CharacteristicWriteProcessor2AD9 ftms(1, 0, &native, nullptr);
    settings.qsettings.setValue(QZSettings::virtualbike_forceresistance, false);
    int modesForwarded = 0;
    QObject::connect(&ftms, &CharacteristicWriteProcessor2AD9::ftmsCharacteristicChanged,
                     &native, [&](const QLowEnergyCharacteristic &, const QByteArray &frame) {
                         if (frame.at(0) == FTMS_SET_TARGET_POWER)
                             return;
                         ++modesForwarded;
                         EXPECT_EQ(native.pendingPower(), -1);
                         EXPECT_DOUBLE_EQ(native.lastRequestedPower().value(), 0);
                     });
    for (const char *op : {kGrade5, kLevel5, "033200"}) {
        SCOPED_TRACE(op);
        ASSERT_EQ(ftms.writeProcess(0x2AD9, QByteArray::fromHex(kPower200), lastReply), CP_OK);
        ASSERT_EQ(native.pendingPower(), 200);
        ASSERT_EQ(ftms.writeProcess(0x2AD9, QByteArray::fromHex(op), lastReply), CP_OK);
    }
    EXPECT_EQ(modesForwarded, 3);
}

TEST_F(TargetPowerReleaseTest, SessionCommandsKeepAppErgUntilTheNextLoadCommand) {
    write(kPower200);
    write("07");
    write("0801");
    write("00");
    EXPECT_TRUE(ergMode());
    EXPECT_EQ(device.pendingPower(), 200);
    write(kGrade5);
    EXPECT_EQ(device.pendingPower(), -1);
}

TEST_F(TargetPowerReleaseTest, ShortModeFramesKeepErgAndStatsResetDropsQueuedAppPower) {
    write(kPower200);
    for (const char *op : {"11", "04", "0300", "0500"}) {
        SCOPED_TRACE(op);
        EXPECT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex(op), lastReply), CP_INVALID);
        EXPECT_TRUE(ergMode());
        EXPECT_EQ(device.pendingPower(), 200);
    }
    device.clearStats(); // QZ Start resets activity stats.
    EXPECT_EQ(device.pendingPower(), -1);
    write(kGrade5);
    EXPECT_EQ(device.pendingResistance(), referenceResistance(kGrade5));
}

TEST_F(TargetPowerReleaseTest, AppModeChangeWithAutoResistanceOffDoesNotQueueLoad) {
    settings.qsettings.setValue(QZSettings::virtualbike_forceresistance, false);
    write(kPower200);
    device.setAutoResistance(false);
    write(kGrade5);
    EXPECT_EQ(device.pendingPower(), -1);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);
    EXPECT_EQ(device.pendingResistance(), -1);
}

TEST_F(TargetPowerReleaseTest, AppGradeIsKeptButNotAppliedWhileTileOverrides) {
    write(kGrade5);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));

    tilePlus(250);
    EXPECT_EQ(device.rawResistance(), 25);

    write(kGrade10);
    EXPECT_EQ(device.rawResistance(), 25);
    EXPECT_EQ(lastReply, QByteArray::fromHex("801101")); // the app still gets its success reply
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 250);
}

TEST_F(TargetPowerReleaseTest, ReturnToAppRestoresLatestGradeAtOnce) {
    write(kGrade5);
    tilePlus(250);
    write(kGrade5);
    write(kGrade10);

    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_FALSE(ergMode()); // bikeProvider() stops re-sending the tile's target
    EXPECT_FALSE(device.targetPowerReleaseAvailable());
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));

    // the next grade applies again
    write(kGrade5);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
}

TEST_F(TargetPowerReleaseTest, ReturnToAppRestoresResistanceLevel) {
    tilePlus(250);
    write(kLevel5);
    EXPECT_EQ(device.rawResistance(), 25);

    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), 5);
}

TEST_F(TargetPowerReleaseTest, AppErgTargetStillApplies) {
    tilePlus(250);
    write(kPower200);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    EXPECT_EQ(device.rawResistance(), 20);
    EXPECT_TRUE(ergMode());

    device.setTargetPower(200, bike::PowerSource::Resend); // The T.Power tile repeats the active target.
    write(kGrade5);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);
    EXPECT_EQ(device.pendingPower(), -1);
}

TEST_F(TargetPowerReleaseTest, ErgFrameReplacesStoredGrade) {
    write(kGrade5);
    write(kPower150);
    tilePlus(300);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 300);

    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 150);
    EXPECT_EQ(device.rawResistance(), 15);
    EXPECT_TRUE(ergMode());
}

TEST_F(TargetPowerReleaseTest, TileTargetResentByBikeProviderIsNotAnAppCommand) {
    write(kGrade5);
    tilePlus(250);
    processor.changePower(250); // bikeProvider(): no app frame for 2 s in ERG

    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_FALSE(ergMode());
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
}

TEST_F(TargetPowerReleaseTest, QzResistanceStillApplies) {
    // a QZ training program and the Resistance tile call changeResistance() directly
    write(kGrade5);
    tilePlus(250);
    device.changeResistance(7);
    EXPECT_EQ(device.rawResistance(), 7);
}

TEST_F(TargetPowerReleaseTest, BikeWithoutOptInBehavesAsBefore) {
    device.supported = false;
    tilePlus(250);
    write(kGrade5);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
    EXPECT_FALSE(device.targetPowerReleaseAvailable());
}

TEST_F(TargetPowerReleaseTest, ButtonNeedsOverrideAppCommandAndAutoResistance) {
    tilePlus(250);
    EXPECT_FALSE(device.targetPowerReleaseAvailable()); // no app command to give back

    write(kGrade5);
    EXPECT_TRUE(device.targetPowerReleaseAvailable());

    device.setAutoResistance(false);
    EXPECT_FALSE(device.targetPowerReleaseAvailable());
    device.setAutoResistance(true);

    device.setTargetPowerOverrideActive(false); // Start, Pause, Stop
    EXPECT_FALSE(device.targetPowerReleaseAvailable());
}

TEST_F(TargetPowerReleaseTest, AutoResistanceOffRecordsAppResistanceAsBefore) {
    // changeResistance() then only records the request (Target Resistance tile), the bike isn't driven
    device.setAutoResistance(false);
    tilePlus(250);
    write(kGrade5);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
}

TEST_F(TargetPowerReleaseTest, StopEndsOverrideWithoutRestoring) {
    write(kGrade5);
    tilePlus(250);
    write(kGrade10);

    device.setTargetPowerOverrideActive(false);
    EXPECT_EQ(device.rawResistance(), 25); // the load stays until the app's next command

    write(kGrade10);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));
}

TEST_F(TargetPowerReleaseTest, ReleaseWithoutAppCommandChangesNothing) {
    tilePlus(250);
    EXPECT_FALSE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), 25);
}

TEST_F(TargetPowerReleaseTest, WahooGradeAndErgOverDircon) {
    CharacteristicWriteProcessorE005 wahoo(1, 0, &device);
    QByteArray reply;
    // setSimMode first: the grade uses its rolling and wind resistance
    const QByteArray simMode = QByteArray::fromHex("43000028003300");
    // setSimGrade 5 %: ((0.05 + 1) / 2) * 65535 = 0x8667
    const QByteArray grade5 = QByteArray::fromHex("466786");
    ASSERT_EQ(wahoo.writeProcess(0xE005, simMode, reply), CP_OK);

    ReleaseTestBike reference;
    CharacteristicWriteProcessorE005 referenceWahoo(1, 0, &reference);
    referenceWahoo.writeProcess(0xE005, simMode, reply);
    referenceWahoo.writeProcess(0xE005, grade5, reply);

    tilePlus(250);
    ASSERT_EQ(wahoo.writeProcess(0xE005, grade5, reply), CP_OK);
    EXPECT_EQ(device.rawResistance(), 25);
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), reference.rawResistance());

    tilePlus(250);
    ASSERT_EQ(wahoo.writeProcess(0xE005, QByteArray::fromHex("42c800"), reply), CP_OK); // setErgMode 200 W
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    tilePlus(300);
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    ASSERT_EQ(wahoo.writeProcess(0xE005, grade5, reply), CP_OK);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);
    EXPECT_EQ(device.pendingPower(), -1);
}

TEST_F(TargetPowerReleaseTest, ZwiftHubGradeAndErg) {
    CharacteristicNotifier0002 notifier0002(&device);
    CharacteristicNotifier0004 notifier0004(&device);
    CharacteristicWriteProcessor0003 hub(1, 0, &device, &notifier0002, &notifier0004);
    QByteArray reply;
    // slope change: field 0x22, length 3, inner 0x10, zigzag varint of 500 (5.00 %) = 1000 = e8 07
    const QByteArray grade5 = QByteArray::fromHex("04220310e807");
    // power request: 0x18, varint 200 = c8 01
    const QByteArray power200 = QByteArray::fromHex("0418c801");

    ReleaseTestBike reference;
    CharacteristicNotifier0002 referenceNotifier0002(&reference);
    CharacteristicNotifier0004 referenceNotifier0004(&reference);
    CharacteristicWriteProcessor0003 referenceHub(1, 0, &reference, &referenceNotifier0002, &referenceNotifier0004);
    referenceHub.writeProcess(0x0003, grade5, reply);
    ASSERT_GT(reference.rawResistance(), 0);

    tilePlus(250);
    ASSERT_EQ(hub.writeProcess(0x0003, grade5, reply), CP_OK);
    EXPECT_EQ(device.rawResistance(), 25);
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), reference.rawResistance());

    tilePlus(250);
    ASSERT_EQ(hub.writeProcess(0x0003, power200, reply), CP_OK);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    tilePlus(300);
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    ASSERT_EQ(hub.writeProcess(0x0003, grade5, reply), CP_OK);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);
    EXPECT_EQ(device.pendingPower(), -1);
}

TEST_F(TargetPowerReleaseTest, IosBridgeKeepsTileTargetLikeAndroid) {
    const qint64 now = 100000;
    iosTick(kGrade5, now, now);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));

    // "+" sets zwift_erg; the old bridge then re-sent the app's power (0 here) and the loop stopped
    tilePlus(250);
    iosTick("", now, now + 1000);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 250);
    EXPECT_EQ(device.rawResistance(), 25);

    // no app frame for 2 s: the bike's own target is re-sent, as on FTMS BLE and DIRCON
    iosTick("", now, now + 3000);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 250);
}

TEST_F(TargetPowerReleaseTest, IosBridgeKeepsAppGradeAndReturnRestoresIt) {
    const qint64 now = 100000;
    iosTick(kGrade5, now, now);
    tilePlus(250);

    iosTick(kGrade10, now + 1000, now + 1000);
    EXPECT_EQ(device.rawResistance(), 25);
    EXPECT_FALSE(ergMode());

    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));

    // the bridge doesn't re-send the same grade every tick
    device.changeResistance(3);
    iosTick("", now + 1000, now + 2000);
    EXPECT_EQ(device.rawResistance(), 3);
}

TEST_F(TargetPowerReleaseTest, IosBridgeAppliesErgOnceLikeAndroid) {
    const qint64 now = 100000;
    iosTick(kPower200, now, now);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);

    tilePlus(250);
    iosTick("", now, now + 1000);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 250);

    iosTick(kPower150, now + 2000, now + 2000);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 150);
}

TEST_F(TargetPowerReleaseTest, IosBridgeAppliesLatestGrade) {
    const qint64 now = 100000;
    // Swift kept the earlier "request control" frame; the grade written after it is the latest one
    iosTick(kGrade5, now, now);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
}

TEST_F(TargetPowerReleaseTest, EchelonRouvyFlatGradeReleasesAppErg) {
    echelonconnectsport echelon(false, false, 0, 1);
    CharacteristicNotifier0002 notifier0002(&echelon);
    CharacteristicNotifier0004 notifier0004(&echelon);
    CharacteristicWriteProcessor0003 hub(1, 0, &echelon, &notifier0002, &notifier0004);
    const QByteArray power = QByteArray::fromHex("041864");
    const QByteArray flat = QByteArray::fromHex("04220a0800100018fb1e209003");

    ASSERT_EQ(hub.writeProcess(0x0003, power, lastReply), CP_OK);
    ASSERT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 100);
    ASSERT_TRUE(ergMode());
    ASSERT_EQ(hub.writeProcess(0x0003, flat, lastReply), CP_OK);
    EXPECT_FALSE(ergMode());
    EXPECT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 0);

    ASSERT_EQ(hub.writeProcess(0x0003, power, lastReply), CP_OK);
    EXPECT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 100);
    echelon.forgetAppCommand();
    ASSERT_EQ(hub.writeProcess(0x0003, flat, lastReply), CP_OK);
    EXPECT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 0);
}

TEST_F(TargetPowerReleaseTest, EchelonKeepsLocalPowerWhenAConnectedAppSendsGrade) {
    echelonconnectsport echelon(false, false, 0, 1);
    CharacteristicWriteProcessor2AD9 ftms(1, 0, &echelon, nullptr);
    const QByteArray grade = QByteArray::fromHex(kGrade5);
    const QByteArray power = QByteArray::fromHex(kPower200);

    echelon.changePower(150);
    ASSERT_EQ(ftms.writeProcess(0x2AD9, grade, lastReply), CP_OK);
    EXPECT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 150);

    ASSERT_EQ(ftms.writeProcess(0x2AD9, power, lastReply), CP_OK);
    echelon.changePower(175);
    ASSERT_EQ(ftms.writeProcess(0x2AD9, grade, lastReply), CP_OK);
    EXPECT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 175);

    ASSERT_EQ(ftms.writeProcess(0x2AD9, power, lastReply), CP_OK);
    echelon.changePower(200);
    ASSERT_EQ(ftms.writeProcess(0x2AD9, grade, lastReply), CP_OK);
    EXPECT_DOUBLE_EQ(echelon.lastRequestedPower().value(), 200);
}

TEST_F(TargetPowerReleaseTest, IosBridgeResistanceLevel) {
    const qint64 now = 100000;
    tilePlus(250);
    iosTick(kLevel5, now, now);
    EXPECT_EQ(device.rawResistance(), 25);
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), 5);
}

// Review of PR 5648: several commands of different kinds within one tick must never end with an older one applied
// over the latest, neither in that tick nor in the following ones.
TEST_F(TargetPowerReleaseTest, IosBridgeKeepsLatestGradeOnIdleTicks) {
    const qint64 now = 100000;
    iosTick(kGrade10, now, now);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));
    EXPECT_FALSE(ergMode());

    // the following ticks don't bring ERG 200 back, nor does the 2 s re-send
    iosTick("", now, now + 1000);
    iosTick("", now, now + 3000);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);

    // and Return to app restores that grade, not the ERG target
    tilePlus(250);
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));
}

TEST_F(TargetPowerReleaseTest, IosBridgeReleasesAppPowerAfterIdleResend) {
    const qint64 now = 100000;
    iosTick(kPower200, now, now);
    iosTick("", now, now + 2500);
    ASSERT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    iosTick(kGrade5, now + 3000, now + 3000);
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 0);
    EXPECT_FALSE(ergMode());
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));

    // no app frame for 2 s: nothing is re-sent over the app's grade
    iosTick("", now + 3000, now + 6000);
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade5));
}

TEST_F(TargetPowerReleaseTest, IosBridgeSameErgTargetAfterGradeIsApplied) {
    const qint64 now = 100000;
    iosTick(kPower200, now, now);
    iosTick(kGrade5, now + 1000, now + 1000);
    EXPECT_FALSE(ergMode());

    iosTick(kPower200, now + 2000, now + 2000);
    EXPECT_TRUE(ergMode());
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 200);
    EXPECT_EQ(device.rawResistance(), 20);
}

// Review of PR 5648: the stored app command doesn't survive the app's disconnection, so another app connecting
// next can't restore it; the app that comes back sends its own again.
TEST_F(TargetPowerReleaseTest, AppDisconnectionDropsStoredCommand) {
    write(kGrade5);
    tilePlus(250);
    EXPECT_TRUE(device.targetPowerReleaseAvailable());

    device.forgetAppCommand(); // virtualbike::appClientDisconnected(): BLE, DIRCON or the iOS bridge
    EXPECT_FALSE(device.targetPowerReleaseAvailable());
    EXPECT_FALSE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), 25);

    // the app that connects next is followed as soon as it sends a command
    tilePlus(250);
    write(kGrade10);
    EXPECT_EQ(device.rawResistance(), 25);
    EXPECT_TRUE(device.targetPowerReleaseAvailable());
    EXPECT_TRUE(device.releaseTargetPowerToApp());
    EXPECT_EQ(device.rawResistance(), referenceResistance(kGrade10));
}

TEST_F(TargetPowerReleaseTest, AppDisconnectionDropsStoredErgTarget) {
    write(kPower150);
    tilePlus(300);
    device.forgetAppCommand();
    EXPECT_FALSE(device.releaseTargetPowerToApp());
    EXPECT_DOUBLE_EQ(device.lastRequestedPower().value(), 300);
}
