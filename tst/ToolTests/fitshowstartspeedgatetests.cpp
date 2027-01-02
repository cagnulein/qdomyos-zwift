#include <gtest/gtest.h>
#include "characteristics/characteristicnotifier2acd.h"
#include "characteristics/characteristicnotifier2a53.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "qzsettings.h"

#include "devices/fitshowtreadmill/fitshowstartspeedgate.h"
#include "devices/fitshowtreadmill/fitshowstopcommand.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "Tools/testsettings.h"
#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>

TEST(FitShowDistance, PreservesLegacySpeedAtDefaultCalibration) {
    EXPECT_DOUBLE_EQ(10.0, fitshowtreadmill::distanceSpeed(10.0, 6.44, 1.0, 0.0));
}

TEST(FitShowDistance, UsesCorrectedSpeedWithGainOrOffset) {
    EXPECT_DOUBLE_EQ(6.44, fitshowtreadmill::distanceSpeed(10.0, 6.44, 0.61, 0.34));
    EXPECT_DOUBLE_EQ(8.0, fitshowtreadmill::distanceSpeed(10.0, 8.0, 0.8, 0.0));
    EXPECT_DOUBLE_EQ(9.0, fitshowtreadmill::distanceSpeed(10.0, 9.0, 1.0, -1.0));
    EXPECT_DOUBLE_EQ(0.0, fitshowtreadmill::distanceSpeed(0.0, -1.0, 1.0, -1.0));
}

// The FitShow firmware may ACK speed commands while in its start countdown,
// without applying those commands to the motor. Keep the queued workout target
// until the physical machine reports RUNNING.
TEST(FitShowStartSpeedGate, InitialWorkoutSpeedWaitsForPhysicalRunning) {
    FitShowStartSpeedGate gate;

    // Speed may arrive before the driver's update() processes requestStart.
    EXPECT_FALSE(gate.canSendTarget(true, false));
    gate.startSent();
    EXPECT_TRUE(gate.waitingForRunning());
    EXPECT_FALSE(gate.canSendTarget(false, false)); // START countdown

    gate.runningConfirmed();
    EXPECT_FALSE(gate.waitingForRunning());
    EXPECT_TRUE(gate.canSendTarget(false, false));
}

TEST(FitShowStartSpeedGate, InclinationIsHeldAlongsideSpeed) {
    FitShowStartSpeedGate gate;
    gate.startSent();

    // Both fields share the FITSHOW_CONTROL_TARGET_OR_RUN packet.
    EXPECT_FALSE(gate.canSendTarget(false, false));
    gate.runningConfirmed();
    EXPECT_TRUE(gate.canSendTarget(false, false));
}

TEST(FitShowStartSpeedGate, StopRequestPreventsMotorCommand) {
    FitShowStartSpeedGate gate;
    EXPECT_FALSE(gate.canSendTarget(false, true));
    gate.startSent();
    EXPECT_FALSE(gate.canSendTarget(false, true));
    gate.cancel();
    EXPECT_FALSE(gate.canSendTarget(false, true));
}

TEST(FitShowStartSpeedGate, CancelledStartupDoesNotRetainGate) {
    FitShowStartSpeedGate gate;
    gate.startSent();
    gate.cancel();
    EXPECT_FALSE(gate.waitingForRunning());
    EXPECT_TRUE(gate.canSendTarget(false, false));
}

TEST(FitShowStartSpeedGate, RestartRequiresNewRunningStatus) {
    FitShowStartSpeedGate gate;
    gate.startSent();
    gate.runningConfirmed();
    EXPECT_TRUE(gate.canSendTarget(false, false));

    gate.startSent();
    EXPECT_FALSE(gate.canSendTarget(false, false));
    gate.runningConfirmed();
    EXPECT_TRUE(gate.canSendTarget(false, false));
}

TEST(FitShowStartSpeedGate, OrdinaryRunningSpeedChangesAreUnchanged) {
    FitShowStartSpeedGate gate;
    // Existing users controlling an already running treadmill are unaffected.
    EXPECT_TRUE(gate.canSendTarget(false, false));
}

TEST(FitShowStopCommand, ExplicitStopAlwaysUsesPhysicalStop) {
    EXPECT_EQ(0x03, fitshowStopCommand(false, false));
    EXPECT_EQ(0x03, fitshowStopCommand(false, true));
}

TEST(FitShowStopCommand, OrdinaryPauseAndMerachPauseAreUnchanged) {
    EXPECT_EQ(0x06, fitshowStopCommand(true, false));
    EXPECT_EQ(0x0a, fitshowStopCommand(true, true));
}

// The Pause fallback to Stop is covered by FitShowCommandQueue tests.

TEST(FitShowStopCommand, StopAfterPauseDoesNotReusePauseCommand) {
    EXPECT_EQ(0x06, fitshowStopCommand(true, false));
    EXPECT_EQ(0x03, fitshowStopCommand(false, false));
}

class FitShowTreadmillFeedbackTest : public ::testing::Test {
protected:
    TestSettings testSettings{QStringLiteral("qz-fitshow-feedback-test"), QStringLiteral("qz-fitshow-feedback-test")};
    void SetUp() override { testSettings.qsettings.clear(); testSettings.activate(); }
    void TearDown() override { testSettings.qsettings.clear(); testSettings.deactivate(); }
    class TestTreadmill : public fitshowtreadmill {
    public:
        void makeController() {
            const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")),
                                            QStringLiteral("FS-TEST"), 0);
            bluetoothDevice = info;
            m_control = QLowEnergyController::createCentral(info, this);
        }
        void finishStop() { requestStop = -1; requestPause = -1; }
        void allowControl() { setAutoResistance(true); }
        double pendingSpeed() const { return requestSpeed; }
        void clearSpeed() { requestSpeed = -1; }
        void setControllerTarget(double speed) { requestSpeed = speed; }
    };

    void feedStatus(TestTreadmill &treadmill, quint8 status, quint8 speed, quint8 incline = 0) {
        QByteArray payload = QByteArray::fromHex("5103140005000000000000000000");
        payload[1] = static_cast<char>(status);
        payload[2] = static_cast<char>(speed);
        payload[3] = static_cast<char>(incline);
        quint8 checksum = 0;
        for (char byte : payload)
            checksum ^= static_cast<quint8>(byte);
        QByteArray frame(1, char(2));
        frame += payload;
        frame += char(checksum);
        frame += char(3);
        treadmill.characteristicChanged(QLowEnergyCharacteristic(), frame);
    }
    void feedPacket(TestTreadmill &treadmill, const QByteArray &frame) {
        treadmill.characteristicChanged(QLowEnergyCharacteristic(), frame);
    }
    void clearQueue(TestTreadmill &treadmill) { treadmill.m_writeQueue.clear(); }
    bool infoQueued(const TestTreadmill &treadmill, const char *info) {
        for (size_t i = 0; i < treadmill.m_writeQueue.size(); ++i)
            if (treadmill.m_writeQueue.infoAt(i) == info)
                return true;
        return false;
    }
    void queueStop(TestTreadmill &treadmill, bool pause) { treadmill.queueStopOrPause(pause); }
    void queueResumeFromStatus(TestTreadmill &treadmill) { treadmill.startTape(); }
    bool waitingForRunning(const TestTreadmill &treadmill) { return treadmill.m_startSpeedGate.waitingForRunning(); }
    void expireResume(TestTreadmill &treadmill) {
        treadmill.expireFsResumeStart(treadmill.m_fsResumeStartAt + 15001);
    }
    bool supportsV11(const TestTreadmill &treadmill) { return treadmill.supportsFsPauseV11(); }
    bool pauseQueued(const TestTreadmill &treadmill) { return infoQueued(treadmill, "pause tape"); }
    bool resumeQueued(const TestTreadmill &treadmill) { return infoQueued(treadmill, "resume tape"); }
    void queueOther(TestTreadmill &treadmill) {
        const uint8_t other[] = {FITSHOW_SYS_DATA, FITSHOW_DATA_SPORT};
        treadmill.scheduleWrite(other, sizeof(other), QStringLiteral("other"));
    }
    void setDeviceName(TestTreadmill &treadmill, const QString &name) {
        treadmill.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), name, 0);
    }
    void feedRunning(TestTreadmill &treadmill, quint8 incline) {
        feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20, incline);
    }
    void activateFs(TestTreadmill &treadmill) { treadmill.fs_connected = true; treadmill.MIN_SPEED = 8; }
    void configureFs(TestTreadmill &treadmill) {
        treadmill.makeController();
        treadmill.allowControl();
        activateFs(treadmill);
        feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20);
    }
    void pauseAndStop(TestTreadmill &treadmill) {
        treadmill.stop(true);
        treadmill.finishStop();
        feedStatus(treadmill, FITSHOW_STATUS_STOP, 18);
        feedStatus(treadmill, FITSHOW_STATUS_NORMAL, 0);
    }
    void prepareAppResume(TestTreadmill &treadmill) { treadmill.prepareFsResume(); }
    void pauseV11(TestTreadmill &treadmill) {
        feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
        treadmill.stop(true);
        treadmill.finishStop();
        feedStatus(treadmill, FITSHOW_STATUS_STOP, 18, 2);
        feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
        clearQueue(treadmill);
    }
    void expireEndTransition(TestTreadmill &treadmill) {
        treadmill.m_fsV11EndResumeAt = treadmill.m_fsResumeClock.elapsed() - 15001;
    }
    void expirePause(TestTreadmill &treadmill) { treadmill.expireFsPause(treadmill.m_fsPauseAt + 900001); }
    void disconnectDriver(TestTreadmill &treadmill) {
        treadmill.controllerStateChanged(QLowEnergyController::UnconnectedState);
    }
    void makeStartExpired(TestTreadmill &treadmill) {
        treadmill.m_fsResume.statusResume(treadmill.m_fsResumeClock.elapsed() - 16000);
    }
    void queueSpeedWithFeedbackIncline(TestTreadmill &treadmill, double speed) {
        treadmill.forceSpeedOrIncline(speed, treadmill.rawInclination.value());
    }
    // every queued command as its length and its payload
    QByteArray queued(const TestTreadmill &treadmill) {
        QByteArray all;
        for (size_t i = 0; i < treadmill.m_writeQueue.size(); ++i) {
            const std::vector<uint8_t> &payload = treadmill.m_writeQueue.payloadAt(i);
            all.append(char(payload.size()));
            all.append(reinterpret_cast<const char *>(payload.data()), int(payload.size()));
        }
        return all;
    }
    int inclineSent(TestTreadmill &treadmill, double incline) {
        clearQueue(treadmill);
        treadmill.forceSpeedOrIncline(1.0, incline);
        const QByteArray command = queued(treadmill);
        return command.size() == 5 ? int8_t(command.at(4)) : -100;
    }
    bool inclineIgnored(const TestTreadmill &treadmill) { return treadmill.inclineIgnored; }
    void setNoblePro(TestTreadmill &treadmill) { treadmill.noblepro_connected = true; }
};

// The Trinfit T15 Pro of #4808: "02 50 03 28 fb 02 82 03" is 40 % to -5 %. With the minimum read as 251 every
// command was -5
TEST_F(FitShowTreadmillFeedbackTest, DeclineOfTheConsoleIsTheMinimum) {
    TestTreadmill treadmill;
    treadmill.makeController();
    feedPacket(treadmill, QByteArray::fromHex("02500328fb028203"));
    EXPECT_EQ(3, inclineSent(treadmill, 3));
    EXPECT_EQ(0, inclineSent(treadmill, 0));
    EXPECT_EQ(-4, inclineSent(treadmill, -4));
    EXPECT_EQ(-5, inclineSent(treadmill, -10));
    EXPECT_EQ(40, inclineSent(treadmill, 50));
}

TEST_F(FitShowTreadmillFeedbackTest, ConsoleWithoutDeclineStopsAtZero) {
    TestTreadmill treadmill;
    treadmill.makeController();
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    EXPECT_EQ(3, inclineSent(treadmill, 3));
    EXPECT_EQ(0, inclineSent(treadmill, -4));
    EXPECT_EQ(15, inclineSent(treadmill, 20));
}

TEST_F(FitShowTreadmillFeedbackTest, InclineOutsideTheRangeOfTheConsoleIsIgnored) {
    TestTreadmill treadmill;
    treadmill.makeController();
    feedPacket(treadmill, QByteArray::fromHex("02500328fb028203"));
    feedRunning(treadmill, 82);
    EXPECT_DOUBLE_EQ(0.0, treadmill.currentInclination().value());
    EXPECT_TRUE(inclineIgnored(treadmill));
    // a speed command repeats the inclination: with 82 it would ask for the maximum, 40 %
    clearQueue(treadmill);
    queueSpeedWithFeedbackIncline(treadmill, 1.5);
    ASSERT_EQ(5, queued(treadmill).size());
    EXPECT_EQ(0, int8_t(queued(treadmill).at(4)));
    feedRunning(treadmill, 0xfb);
    EXPECT_DOUBLE_EQ(-5.0, treadmill.currentInclination().value());
    EXPECT_FALSE(inclineIgnored(treadmill));
    feedRunning(treadmill, 82);
    EXPECT_DOUBLE_EQ(-5.0, treadmill.currentInclination().value());
    feedRunning(treadmill, 40);
    EXPECT_DOUBLE_EQ(40.0, treadmill.currentInclination().value());
}

TEST_F(FitShowTreadmillFeedbackTest, InclineIsNotCheckedWithoutTheRangeOfTheConsole) {
    TestTreadmill treadmill;
    treadmill.makeController();
    feedRunning(treadmill, 0xfd);
    EXPECT_DOUBLE_EQ(-3.0, treadmill.currentInclination().value());
    feedRunning(treadmill, 35);
    EXPECT_DOUBLE_EQ(35.0, treadmill.currentInclination().value());
}

// The NoblePro sends the incline in halves: 26 is 13 %, inside its 20 %
TEST_F(FitShowTreadmillFeedbackTest, HalvesOfTheNobleProAreInsideTheRange) {
    TestTreadmill treadmill;
    treadmill.makeController();
    setNoblePro(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250031400024503"));
    feedRunning(treadmill, 26);
    EXPECT_DOUBLE_EQ(13.0, treadmill.currentInclination().value());
}

TEST_F(FitShowTreadmillFeedbackTest, SpeedCommandKeepsActualIncline) {
    TestTreadmill treadmill;
    treadmill.makeController();
    feedRunning(treadmill, 2);
    queueSpeedWithFeedbackIncline(treadmill, 2.5);
    const QByteArray command = queued(treadmill);
    ASSERT_EQ(5, command.size());
    EXPECT_EQ(0x53, quint8(command.at(1)));
    EXPECT_EQ(0x02, quint8(command.at(2)));
    EXPECT_EQ(25, quint8(command.at(3)));
    EXPECT_EQ(2, quint8(command.at(4)));
}

TEST_F(FitShowTreadmillFeedbackTest, InclineFeedbackCanReturnToZero) {
    TestTreadmill treadmill;
    treadmill.makeController();
    feedRunning(treadmill, 2);
    feedRunning(treadmill, 0);
    queueSpeedWithFeedbackIncline(treadmill, 2.0);
    const QByteArray command = queued(treadmill);
    ASSERT_EQ(5, command.size());
    EXPECT_EQ(0, quint8(command.at(4)));
}


TEST_F(FitShowTreadmillFeedbackTest, PhysicalResumeRestoresOnceAfterStopAndStart) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, StopWithMovingBeltIsNotEnoughToRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    treadmill.stop(true);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 18);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, AppResumeRestoresAfterRunning) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    prepareAppResume(treadmill);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, NoStartStatusMeansNoPhysicalRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, TimedOutStartCannotRestoreLater) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    makeStartExpired(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, AbandonedPauseCannotRestoreLater) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    expirePause(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, ExplicitSpeedOrStopCancelsSavedSpeed) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    treadmill.changeSpeed(3.0);
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());

    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20);
    pauseAndStop(treadmill);
    treadmill.stop(false);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, NonFsDriverDoesNotRestoreThisWay) {
    TestTreadmill treadmill;
    treadmill.makeController();
    treadmill.allowControl();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20);
    pauseAndStop(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, PhysicalSpeedChangeIsNotOverridden) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 15);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, OldRunningPacketsAfterPauseDoNotEraseSnapshot) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    treadmill.stop(true);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20);
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 18);
    feedStatus(treadmill, FITSHOW_STATUS_NORMAL, 0);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, DisconnectCancelsSavedSpeed) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    disconnectDriver(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, MissingInitialSpeedDoesNotRestore) {
    TestTreadmill treadmill;
    treadmill.makeController();
    treadmill.allowControl();
    activateFs(treadmill);
    pauseAndStop(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, DisabledControlDoesNotRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    treadmill.setAutoResistance(false);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST(FitShowStopCommand, FsPauseV11DoesNotChangeOtherCommands) {
    EXPECT_EQ(0x0a, fitshowStopCommand(true, false, true));
    EXPECT_EQ(0x03, fitshowStopCommand(false, false, true));
    EXPECT_EQ(0x06, fitshowStopCommand(true, false, false));
    EXPECT_EQ(0x0a, fitshowStopCommand(true, true, false));
}

TEST_F(FitShowTreadmillFeedbackTest, AdvertisedFsPauseUsesV11AndTrueResumeUses09) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    // Exact INFO_INCLINE response from the device: configuration bit 1 is set.
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    EXPECT_TRUE(supportsV11(treadmill));
    clearQueue(treadmill);
    queueStop(treadmill, true);
    EXPECT_EQ(QByteArray::fromHex("02530a"), queued(treadmill));
    // The device acknowledges the v1.1 Pause command.
    feedPacket(treadmill, QByteArray::fromHex("02530a5903"));
    EXPECT_FALSE(pauseQueued(treadmill));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    EXPECT_EQ(QByteArray::fromHex("025309"), queued(treadmill));
}

TEST_F(FitShowTreadmillFeedbackTest, PausedStatusAlsoConfirmsUnacknowledgedPause) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    clearQueue(treadmill);
    queueStop(treadmill, true);
    EXPECT_TRUE(pauseQueued(treadmill));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    EXPECT_FALSE(pauseQueued(treadmill));
}

TEST_F(FitShowTreadmillFeedbackTest, StopSupersedesQueuedV11Pause) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    clearQueue(treadmill);
    queueStop(treadmill, true);
    queueStop(treadmill, false);
    EXPECT_EQ(QByteArray::fromHex("025303"), queued(treadmill));
}

TEST_F(FitShowTreadmillFeedbackTest, FsWithoutCapabilityKeepsLegacyPauseAndStart) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    // Same response, but with pause support bit cleared.
    feedPacket(treadmill, QByteArray::fromHex("0250030f00005c03"));
    EXPECT_FALSE(supportsV11(treadmill));
    clearQueue(treadmill);
    queueStop(treadmill, true);
    EXPECT_EQ(QByteArray::fromHex("025306"), queued(treadmill));
    clearQueue(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_NORMAL, 0);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    EXPECT_TRUE(queued(treadmill).startsWith(QByteArray::fromHex("0a53010000000000000000")));
}

TEST_F(FitShowTreadmillFeedbackTest, NonFsCapabilityDoesNotChangePauseProtocol) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    setDeviceName(treadmill, QStringLiteral("TR510-T"));
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    EXPECT_FALSE(supportsV11(treadmill));
    clearQueue(treadmill);
    queueStop(treadmill, true);
    EXPECT_EQ(QByteArray::fromHex("025306"), queued(treadmill));
}

TEST_F(FitShowTreadmillFeedbackTest, ExplicitStopAndIdleStartRemainLegacyOnV11Device) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    clearQueue(treadmill);
    queueStop(treadmill, false);
    EXPECT_EQ(QByteArray::fromHex("025303"), queued(treadmill));
    clearQueue(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_NORMAL, 0);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    EXPECT_TRUE(queued(treadmill).startsWith(QByteArray::fromHex("0a53010000000000000000")));
}

TEST_F(FitShowTreadmillFeedbackTest, PauseCapabilityIsClearedWhenConfigurationChanges) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    EXPECT_TRUE(supportsV11(treadmill));
    feedPacket(treadmill, QByteArray::fromHex("0250030f00005c03"));
    EXPECT_FALSE(supportsV11(treadmill));
}

TEST_F(FitShowTreadmillFeedbackTest, StartSupersedesQueuedV11Pause) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    clearQueue(treadmill);
    queueStop(treadmill, true);
    EXPECT_TRUE(pauseQueued(treadmill));
    queueResumeFromStatus(treadmill);
    EXPECT_FALSE(pauseQueued(treadmill));
    EXPECT_TRUE(queued(treadmill).startsWith(QByteArray::fromHex("0a53010000000000000000")));
}

TEST_F(FitShowTreadmillFeedbackTest, OldPausedStatusDoesNotReleaseV11StartGate) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    ASSERT_TRUE(waitingForRunning(treadmill));
    treadmill.changeSpeed(3.0);
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    EXPECT_TRUE(waitingForRunning(treadmill));
    EXPECT_DOUBLE_EQ(3.0, treadmill.pendingSpeed());
    // An old RUNNING frame cannot prove the new Resume was dispatched.
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_TRUE(waitingForRunning(treadmill));
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_FALSE(waitingForRunning(treadmill));
    EXPECT_DOUBLE_EQ(3.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, MissingResumeStatusExpiresWithoutDelayedTarget) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    treadmill.changeSpeed(3.0);
    ASSERT_TRUE(resumeQueued(treadmill));
    expireResume(treadmill);
    EXPECT_FALSE(resumeQueued(treadmill));
    EXPECT_FALSE(waitingForRunning(treadmill));
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, SupersededPauseIsRemovedBehindOtherQueuedMessages) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    clearQueue(treadmill);
    queueOther(treadmill);
    queueStop(treadmill, true);
    ASSERT_TRUE(pauseQueued(treadmill));
    queueResumeFromStatus(treadmill);
    EXPECT_FALSE(pauseQueued(treadmill));
    EXPECT_TRUE(queued(treadmill).startsWith(QByteArray::fromHex("025200")));
}

TEST_F(FitShowTreadmillFeedbackTest, StartStatusStopsResumeRetriesButKeepsGateUntilRunning) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    ASSERT_TRUE(resumeQueued(treadmill));
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    EXPECT_FALSE(resumeQueued(treadmill));
    EXPECT_TRUE(waitingForRunning(treadmill));
    treadmill.changeSpeed(3.0);
    expireResume(treadmill);
    EXPECT_FALSE(waitingForRunning(treadmill));
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, PauseAfterStartCancelsDeferredTarget) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_START, 3);
    treadmill.changeSpeed(3.0);
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    EXPECT_FALSE(waitingForRunning(treadmill));
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, ResumeAcknowledgementAndRunningReleaseGate) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 2);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    // 53 09 acknowledgement; not sufficient alone without RUNNING.
    feedPacket(treadmill, QByteArray::fromHex("0253095a03"));
    EXPECT_TRUE(waitingForRunning(treadmill));
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_FALSE(waitingForRunning(treadmill));
}

TEST_F(FitShowTreadmillFeedbackTest, V11AppResumeEndThenRunningRestoresOnce) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    queueResumeFromStatus(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0253095a03"));
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    EXPECT_TRUE(waitingForRunning(treadmill));
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11PhysicalResumeEndThenRunningRestoresOnce) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

// Halil's log contains an app resume first, followed by another pause and a
// physical resume. The paused console reports incline 0, then END reports 2.
TEST_F(FitShowTreadmillFeedbackTest, V11AppResumeFollowedByPhysicalResumeRestoresBoth) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    treadmill.stop(true);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 18, 2);
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 0);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0253095a03"));
    for (int i = 0; i < 8; ++i) feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    ASSERT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20, 2);
    treadmill.stop(true);
    // Real log: RUNNING 2 km/h arrives between the second Pause tap and
    // transmission of the pause command. It must not discard the snapshot.
    feedPacket(treadmill, QByteArray::fromHex("02510314021b0000000000000000005f03"));
    treadmill.finishStop();
    feedPacket(treadmill, QByteArray::fromHex("02530a5903"));
    for (quint8 speed : {19, 14, 11, 7, 3})
        feedStatus(treadmill, FITSHOW_STATUS_STOP, speed, 1);
    for (int i = 0; i < 8; ++i) feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 0);
    clearQueue(treadmill);
    for (int i = 0; i < 8; ++i) feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11ActualEndAtZeroDoesNotRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 0, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11EndTransitionTimesOutAndCannotRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    expireEndTransition(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11StopAndNewTargetWinDuringEndTransition) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    queueResumeFromStatus(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0253095a03"));
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    treadmill.changeSpeed(3.0);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    EXPECT_TRUE(waitingForRunning(treadmill));
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(3.0, treadmill.pendingSpeed());
    treadmill.clearSpeed();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20, 2);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    treadmill.stop(false);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, LegacyEndWithPositiveSpeedDoesNotRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseAndStop(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11PhysicalStopAfterEndTransitionCancelsRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 0, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11ZeroSpeedEndDuringTransitionCancelsRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_END, 0, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11StopBeforeSpeedWriteCancelsRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    ASSERT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 0, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11HigherConsoleSpeedBeforeWriteCancelsRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    ASSERT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 15, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11RunningAtZeroBeforeWriteCancelsRestore) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    ASSERT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 0, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11CancellingRestorePreservesNewControllerTarget) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    pauseV11(treadmill);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    ASSERT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
    treadmill.setControllerTarget(3.0);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 15, 2);
    EXPECT_DOUBLE_EQ(3.0, treadmill.pendingSpeed());
}


TEST_F(FitShowTreadmillFeedbackTest, V11AppResumeSurvivesRunningFeedbackDuringPauseDispatch) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    treadmill.stop(true);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20, 2);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 18, 2);
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 0);
    clearQueue(treadmill);
    queueResumeFromStatus(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0253095a03"));
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(2.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11ExplicitStopDuringPauseDispatchCancelsSavedSpeed) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    treadmill.stop(true);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20, 2);
    treadmill.stop(false);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 0, 0);
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 0);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(-1.0, treadmill.pendingSpeed());
}

TEST_F(FitShowTreadmillFeedbackTest, V11NewManualSpeedAfterPauseDispatchWins) {
    TestTreadmill treadmill;
    configureFs(treadmill);
    feedPacket(treadmill, QByteArray::fromHex("0250030f00025e03"));
    treadmill.stop(true);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 20, 2);
    treadmill.finishStop();
    feedStatus(treadmill, FITSHOW_STATUS_STOP, 18, 2);
    feedStatus(treadmill, FITSHOW_STATUS_PAUSED, 0, 0);
    feedStatus(treadmill, FITSHOW_STATUS_END, 8, 2);
    treadmill.changeSpeed(3.0);
    feedStatus(treadmill, FITSHOW_STATUS_RUNNING, 8, 2);
    EXPECT_DOUBLE_EQ(3.0, treadmill.pendingSpeed());
}

TEST(VirtualUphillSpeed, PreservesFlatEffortAndNeverAccelerates) {
    EXPECT_DOUBLE_EQ(0, treadmill::uphillSpeedAtEqualPower(0, 5));
    EXPECT_DOUBLE_EQ(10, treadmill::uphillSpeedAtEqualPower(10, -3.01));
    EXPECT_DOUBLE_EQ(10, treadmill::uphillSpeedAtEqualPower(10, 0));
    EXPECT_DOUBLE_EQ(0, treadmill::uphillSpeedAtEqualPower(1, 15));
    // Raw 12 km/h with 0.61 gain and +0.34 offset. Replay three Wahoo Run grades.
    for (double grade : {3.90, 5.29, 2.12}) {
        const double speed = treadmill::uphillSpeedAtEqualPower(7.66, grade);
        EXPECT_LT(speed, 7.66);
        EXPECT_NEAR(treadmill::wattsCalc(75, 7.66, 0), treadmill::wattsCalc(75, speed, grade), 1);
    }
}

TEST_F(FitShowTreadmillFeedbackTest, RouteOnlyChangesVirtualPacketsWhenEnabled) {
    TestTreadmill belt;
    belt.makeController();
    feedStatus(belt, FITSHOW_STATUS_RUNNING, 120);
    const double measured = belt.currentSpeed().value();
    ASSERT_GT(measured, 5);
    const double beforeSpeed = belt.pendingSpeed();
    const double beforeIncline = belt.requestedInclination();
    EXPECT_FALSE(belt.consumeVirtualGrade(5));
    EXPECT_DOUBLE_EQ(measured, belt.virtualSpeedKmh());
    testSettings.qsettings.setValue(QZSettings::virtual_treadmill_uphill_speed, true);
    CharacteristicWriteProcessor2AD9 writer(1, 0, &belt, nullptr);
    bool forwarded = false;
    QObject::connect(&writer, &CharacteristicWriteProcessor::changeInclination,
                     [&forwarded](double, double) { forwarded = true; });
    writer.changeSlope(390, 0, 0);
    EXPECT_FALSE(forwarded);
    const double expected = treadmill::uphillSpeedAtEqualPower(measured, 3.9);
    EXPECT_LT(expected, measured);
    QByteArray ftms, rsc;
    CharacteristicNotifier2ACD(&belt).notify(ftms);
    CharacteristicNotifier2A53(&belt).notify(rsc);
    ASSERT_GE(ftms.size(), 4);
    ASSERT_GE(rsc.size(), 3);
    EXPECT_EQ(qRound(expected * 100), quint8(ftms[2]) + 256 * quint8(ftms[3]));
    EXPECT_EQ(int(expected / 3.6 * 256), quint8(rsc[1]) + 256 * quint8(rsc[2]));
    EXPECT_DOUBLE_EQ(measured, belt.currentSpeed().value());
    EXPECT_DOUBLE_EQ(beforeSpeed, belt.pendingSpeed());
    EXPECT_DOUBLE_EQ(beforeIncline, belt.requestedInclination());
    writer.changeSlope(-301, 0, 0);
    EXPECT_DOUBLE_EQ(measured, belt.virtualSpeedKmh());
    writer.changeSlope(529, 0, 0);
    belt.clearVirtualGrade();
    EXPECT_DOUBLE_EQ(measured, belt.virtualSpeedKmh());
    testSettings.qsettings.setValue(QZSettings::virtual_treadmill_uphill_speed, false);
    writer.changeSlope(390, 0, 0);
    EXPECT_TRUE(forwarded);
}
