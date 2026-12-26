#include <gtest/gtest.h>
#include <limits>

#include "devices/fitshowtreadmill/fitshowstartspeedgate.h"
#include "devices/fitshowtreadmill/fitshowstopcommand.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>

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

TEST(FitShowStopCommand, TimedOutStandardPauseFallsBackToPhysicalStop) {
    EXPECT_TRUE(fitshowShouldFallbackToStop(FITSHOW_CONTROL_PAUSE, true));
    EXPECT_EQ(0x50, 0x53 ^ FITSHOW_CONTROL_STOP); // 02 53 03 50 03
}

TEST(FitShowStopCommand, SupersededPauseDoesNotFallBack) {
    EXPECT_FALSE(fitshowShouldFallbackToStop(FITSHOW_CONTROL_PAUSE, false));
}

TEST(FitShowStopCommand, MerachAndStopDoNotFallBack) {
    EXPECT_FALSE(fitshowShouldFallbackToStop(FITSHOW_STATUS_PAUSED, true));
    EXPECT_FALSE(fitshowShouldFallbackToStop(FITSHOW_CONTROL_STOP, true));
}

TEST(FitShowStopCommand, StopAfterPauseDoesNotReusePauseCommand) {
    EXPECT_EQ(0x06, fitshowStopCommand(true, false));
    EXPECT_EQ(0x03, fitshowStopCommand(false, false));
}

TEST(FitShowPauseSpeed, RemembersSpeedAtPauseDespiteLaterDeceleration) {
    FitShowPauseSpeed speed;
    speed.pause(2.0);
    EXPECT_DOUBLE_EQ(2.0, speed.take());
    EXPECT_DOUBLE_EQ(-1.0, speed.take());
}

TEST(FitShowPauseSpeed, StopAndDisconnectCancelTheSavedSpeed) {
    FitShowPauseSpeed speed;
    speed.pause(2.5);
    speed.clear();
    EXPECT_DOUBLE_EQ(-1.0, speed.take());
}

TEST(FitShowPauseSpeed, DoesNotRestoreWhenAlreadyStopped) {
    FitShowPauseSpeed speed;
    speed.pause(0.0);
    EXPECT_DOUBLE_EQ(-1.0, speed.take());
}

TEST(FitShowPauseSpeed, InvalidTelemetryIsNotSaved) {
    FitShowPauseSpeed speed;
    speed.pause(std::numeric_limits<double>::quiet_NaN());
    EXPECT_DOUBLE_EQ(-1.0, speed.take());
}

class FitShowTreadmillFeedbackTest : public ::testing::Test {
protected:
    class TestTreadmill : public fitshowtreadmill {
    public:
        void makeController() {
            const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")),
                                            QStringLiteral("FS-TEST"), 0);
            m_control = QLowEnergyController::createCentral(info, this);
        }
    };

    void feedRunning(TestTreadmill &treadmill, quint8 incline) {
        QByteArray payload = QByteArray::fromHex("5103140005000000000000000000");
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
    void queueSpeedWithFeedbackIncline(TestTreadmill &treadmill, double speed) {
        treadmill.forceSpeedOrIncline(speed, treadmill.rawInclination.value());
    }
    QByteArray queued(const TestTreadmill &treadmill) { return treadmill.bufferWrite; }
};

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

TEST(FitShowPauseSpeed, PhysicalResumeRequiresStopBeforeRunning) {
    FitShowPauseSpeed speed;
    speed.pause(2.5);
    EXPECT_DOUBLE_EQ(-1.0, speed.takeAfterPhysicalResume());
    speed.stopped();
    EXPECT_DOUBLE_EQ(2.5, speed.takeAfterPhysicalResume());
    EXPECT_DOUBLE_EQ(-1.0, speed.takeAfterPhysicalResume());
}

TEST(FitShowPauseSpeed, ExplicitStopCancelsPhysicalResume) {
    FitShowPauseSpeed speed;
    speed.pause(2.0);
    speed.stopped();
    speed.clear();
    EXPECT_DOUBLE_EQ(-1.0, speed.takeAfterPhysicalResume());
}
