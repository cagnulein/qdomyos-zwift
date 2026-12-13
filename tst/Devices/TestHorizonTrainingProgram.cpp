#include <gtest/gtest.h>

#include <QBluetoothAddress>
#include <QBluetoothUuid>
#include <QByteArray>
#include <QDateTime>

#include "Tools/testsettings.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "trainprogram.h"

class HorizonTrainingProgramTestAccess {
  public:
    static void queueMovement(horizontreadmill &device) {
        device.requestSpeed = 8.0;
        device.requestInclination = 4.0;
        device.targetWatts = 180.0;
    }

    static void waitForSpeed(horizontreadmill &device) {
        device.fit3000ExpectedSpeed = 6.0;
        device.fit3000Deadline = QDateTime::currentMSecsSinceEpoch() + 60000;
    }

    static double pendingSpeed(const horizontreadmill &device) { return device.requestSpeed; }
    static double pendingIncline(const horizontreadmill &device) { return device.requestInclination; }
    static double expectedSpeed(const horizontreadmill &device) { return device.fit3000ExpectedSpeed; }
    static qint64 deadline(const horizontreadmill &device) { return device.fit3000Deadline; }
    static bool hasNewRow(const horizontreadmill &device) { return device.fit3000NewProgramRowPending; }
    static double targetWatts(const horizontreadmill &device) { return device.targetWatts; }
    static bool hasPendingStop(const horizontreadmill &device) { return device.requestStop != -1; }
    static bool hasPendingPause(const horizontreadmill &device) { return device.requestPause != -1; }

    static void setStartAge(horizontreadmill &device, qint64 milliseconds) {
        device.requestStart = -1;
        device.lastStart = QDateTime::currentMSecsSinceEpoch() - milliseconds;
    }

    static void feed(horizontreadmill &device, quint16 uuid, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid(uuid), packet);
    }

    static void awaitResumeStart(horizontreadmill &device) { device.fit3000ResumeStart.emplace(); }
    static bool awaitingResumeStart(const horizontreadmill &device) { return device.fit3000ResumeStart.has_value(); }
    static bool resumeStartAcknowledged(const horizontreadmill &device) {
        return device.fit3000ResumeStart && device.fit3000ResumeStart->acknowledged;
    }
    static bool shouldSequenceFtmsTargets(horizontreadmill &device) { return device.shouldSequenceFtmsTargets(); }
};

namespace {
using Access = HorizonTrainingProgramTestAccess;

class HorizonTrainingProgramTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("HorizonTrainingProgram")};
    horizontreadmill device{false, false};

    void SetUp() override { settings.activate(); }

    void selectModel(const QString &name) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), name, 0);
    }

    void feedResumeSpeedGlitch() {
        // FTMS Treadmill Data captured on Resume: 1 km/h, then 0 km/h.
        Access::feed(device, 0x2ACD, QByteArray::fromHex("8c0564000401000000ff7f1600ffffff005001"));
        ASSERT_DOUBLE_EQ(device.currentSpeed().value(), 1.0);
        Access::feed(device, 0x2ACD, QByteArray::fromHex("8c0500000401000000ff7f1600ffffff005001"));
        ASSERT_DOUBLE_EQ(device.currentSpeed().value(), 0.0);
    }
};
} // namespace

TEST_F(HorizonTrainingProgramTest, TransitionReplacesQueuedTargetsAndPreservesInFlightCommand) {
    selectModel(QStringLiteral("fit3000"));
    Access::queueMovement(device);
    Access::waitForSpeed(device);
    const auto deadline = Access::deadline(device);

    trainprogram program({}, nullptr);
    QObject::connect(&program, &trainprogram::intervalTransitionApplied, &device,
                     &treadmill::onTrainingProgramTransition);
    emit program.intervalTransitionApplied();

    EXPECT_DOUBLE_EQ(Access::pendingSpeed(device), -1.0);
    EXPECT_DOUBLE_EQ(Access::pendingIncline(device), -100.0);
    EXPECT_DOUBLE_EQ(Access::expectedSpeed(device), 6.0);
    EXPECT_EQ(Access::deadline(device), deadline);
    EXPECT_TRUE(Access::hasNewRow(device));
    EXPECT_DOUBLE_EQ(Access::targetWatts(device), -1.0);
}

TEST_F(HorizonTrainingProgramTest, OtherHorizonModelRetainsItsTargetsAndRunsTheBaseTransition) {
    selectModel(QStringLiteral("FIT3000-OTHER"));
    Access::queueMovement(device);
    Access::waitForSpeed(device);
    treadmill &driver = device;
    driver.onTrainingProgramTransition();

    EXPECT_DOUBLE_EQ(Access::pendingSpeed(device), 8.0);
    EXPECT_DOUBLE_EQ(Access::pendingIncline(device), 4.0);
    EXPECT_FALSE(Access::hasNewRow(device));
    EXPECT_DOUBLE_EQ(Access::targetWatts(device), -1.0);
    EXPECT_FALSE(driver.reapplyTrainingProgramStepOnResume());
    EXPECT_FALSE(driver.showSummaryOnTrainingProgramStop());
}

TEST_F(HorizonTrainingProgramTest, Fit3000RequestsResumeAndSummaryAndKeepsStopWhenFtmsIsUnavailable) {
    selectModel(QStringLiteral("FIT3000"));
    bluetoothdevice &driver = device;
    EXPECT_TRUE(driver.reapplyTrainingProgramStepOnResume());
    EXPECT_TRUE(driver.showSummaryOnTrainingProgramStop());

    driver.stop(false);
    driver.dispatchPendingWorkoutStop();

    EXPECT_TRUE(Access::hasPendingStop(device));
    EXPECT_FALSE(Access::hasPendingPause(device));
}

TEST_F(HorizonTrainingProgramTest, Fit3000IgnoresTransientZeroDuringStartupGrace) {
    selectModel(QStringLiteral("FIT3000"));
    Access::setStartAge(device, 4000);
    ASSERT_NO_FATAL_FAILURE(feedResumeSpeedGlitch());
    EXPECT_FALSE(device.autoPauseWhenSpeedIsZero());

    Access::setStartAge(device, 11000);
    EXPECT_TRUE(device.autoPauseWhenSpeedIsZero());
}

TEST_F(HorizonTrainingProgramTest, Fit3000ConsoleStopEndsStartupGraceAndClearsMovement) {
    selectModel(QStringLiteral("FIT3000"));
    Access::setStartAge(device, 4000);
    Access::queueMovement(device);
    Access::feed(device, 0x2ADA, QByteArray::fromHex("0201"));

    EXPECT_TRUE(device.autoPauseWhenSpeedIsZero());
    EXPECT_DOUBLE_EQ(Access::pendingSpeed(device), -1.0);
    EXPECT_DOUBLE_EQ(Access::pendingIncline(device), -100.0);
}

TEST_F(HorizonTrainingProgramTest, OtherHorizonModelStillEndsStartupGraceOnFirstMovement) {
    selectModel(QStringLiteral("FIT3000-OTHER"));
    Access::setStartAge(device, 4000);
    ASSERT_NO_FATAL_FAILURE(feedResumeSpeedGlitch());
    EXPECT_TRUE(device.autoPauseWhenSpeedIsZero());
}

TEST_F(HorizonTrainingProgramTest, Fit3000ResumeGateAcceptsOnlyTheStartResponse) {
    selectModel(QStringLiteral("FIT3000"));
    Access::awaitResumeStart(device);
    Access::feed(device, 0x2ADA, QByteArray::fromHex("04"));
    Access::feed(device, 0x2AD9, QByteArray::fromHex("800001"));
    EXPECT_FALSE(Access::resumeStartAcknowledged(device));

    Access::feed(device, 0x2AD9, QByteArray::fromHex("800701"));
    EXPECT_TRUE(Access::resumeStartAcknowledged(device));
}

TEST_F(HorizonTrainingProgramTest, Fit3000RejectedStartDropsQueuedTargets) {
    selectModel(QStringLiteral("FIT3000"));
    Access::awaitResumeStart(device);
    Access::queueMovement(device);
    Access::feed(device, 0x2AD9, QByteArray::fromHex("800705"));
    EXPECT_FALSE(Access::awaitingResumeStart(device));
    EXPECT_DOUBLE_EQ(Access::pendingSpeed(device), -1.0);
    EXPECT_DOUBLE_EQ(Access::pendingIncline(device), -100.0);
}

TEST_F(HorizonTrainingProgramTest, Dd05SequencesCombinedProgramRowsOnly) {
    selectModel(QStringLiteral("BGYM-DD05"));
    Access::queueMovement(device);
    EXPECT_FALSE(Access::shouldSequenceFtmsTargets(device));

    treadmill &driver = device;
    driver.onTrainingProgramTransition();
    Access::queueMovement(device);
    EXPECT_TRUE(Access::shouldSequenceFtmsTargets(device));

    Access::feed(device, 0x2ADA, QByteArray::fromHex("0201"));
    EXPECT_FALSE(Access::shouldSequenceFtmsTargets(device));
    EXPECT_DOUBLE_EQ(Access::pendingSpeed(device), -1.0);
    EXPECT_DOUBLE_EQ(Access::pendingIncline(device), -100.0);
}

TEST_F(HorizonTrainingProgramTest, SimilarBluetoothNameDoesNotUseDd05Sequence) {
    selectModel(QStringLiteral("BGYM-DD05-OTHER"));
    treadmill &driver = device;
    driver.onTrainingProgramTransition();
    Access::queueMovement(device);
    EXPECT_FALSE(Access::shouldSequenceFtmsTargets(device));
    EXPECT_DOUBLE_EQ(Access::pendingSpeed(device), 8.0);
    EXPECT_DOUBLE_EQ(Access::pendingIncline(device), 4.0);
}
