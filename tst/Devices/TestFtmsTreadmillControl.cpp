#include <gtest/gtest.h>
#include <utility>
#include <memory>
#include <limits>

#include "Tools/testsettings.h"
#include "qzsettings.h"
#include "trainprogram.h"
#include <QTemporaryDir>
#include "characteristics/characteristicnotifier2acd.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "devices/elliptical.h"
#include "devices/ypootreadmill/ypoom5control.h"
#include "devices/treadmill.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "devices/horizontreadmill/physicalresumespeed.h"
#include "devices/kingsmithr2treadmill/kingsmithnativesteps.h"

namespace {
class ControlPointTestTreadmill : public treadmill {
  public:
    void changeSpeed(double value) override { receivedSpeed = value; }
    void changeInclination(double grade, double) override { receivedIncline = grade; }
    void start() override { ++startCalls; }
    void stop(bool pause) override { ++stopCalls; treadmill::stop(pause); }
    bool canStartStop() override { return permitsStartStop; }
    void queueStartForTest() { treadmill::start(); }
    int queuedStart() const { return requestStart; }
    int queuedStop() const { return requestStop; }
    int queuedPause() const { return requestPause; }
    void reportSpeed(double speed) { Speed = speed; }
    bool permitsStartStop = true;
    void reportIncline(double value) { Inclination = value; }
    void setStepCountForTest(double steps) { StepCount = steps; }
    void addStepsForTest(double steps) { StepCount += steps; }
    double receivedSpeed = -1;
    double receivedIncline = -100;
    unsigned startCalls = 0;
    unsigned stopCalls = 0;
};

class ControlPointTestElliptical : public elliptical {
  public:
    bool inclinationAvailableByHardware() override { return true; }
    void changeInclination(double grade, double) override { receivedIncline = grade; }
    double receivedIncline = -100;
};

class FtmsTreadmillControlTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FtmsTreadmillControl")};
    ControlPointTestTreadmill treadmill;
    CharacteristicWriteProcessor2AD9 processor{1, 0, &treadmill, nullptr};
    void SetUp() override { settings.activate(); }
};
} // namespace

// Replay the logged sequence: 2.5 km/h, QZ Pause, status 02 02,
// physical Start status 04, then fresh motor telemetry at 0.8 km/h.
TEST(HorizonPhysicalResume, RestoresSavedSpeedOnlyOnceAfterConfirmedMotion) {
    PhysicalResumeSpeed recovery;
    recovery.pauseRequested(2.5);
    EXPECT_EQ(recovery.motion(0.8, 1000, true, false), -1);
    recovery.statusPause();
    recovery.statusResume(10000);
    EXPECT_EQ(recovery.motion(0, 10001, true, false), -1);
    EXPECT_DOUBLE_EQ(recovery.motion(0.8, 10500, true, false), 2.5);
    EXPECT_EQ(recovery.motion(0.8, 11000, true, false), -1);
}

TEST(HorizonPhysicalResume, RequiresPauseConfirmationAndValidSavedSpeed) {
    PhysicalResumeSpeed recovery;
    recovery.pauseRequested(2.5);
    recovery.statusResume(100);
    EXPECT_EQ(recovery.motion(0.8, 200, true, false), -1);
    recovery.pauseRequested(0);
    recovery.statusPause();
    recovery.statusResume(100);
    EXPECT_EQ(recovery.motion(0.8, 200, true, false), -1);
    recovery.pauseRequested(std::numeric_limits<double>::quiet_NaN());
    EXPECT_FALSE(recovery.pending());
}

TEST(HorizonPhysicalResume, CancelNewTargetDisableControlOrTimeoutPreventsRestoration) {
    for (int reason = 0; reason < 4; ++reason) {
        PhysicalResumeSpeed recovery;
        recovery.pauseRequested(2.5);
        recovery.statusPause();
        recovery.statusResume(1000);
        if (reason == 0) recovery.cancel(); // stop/disconnect
        EXPECT_EQ(recovery.motion(0.8, reason == 3 ? 16001 : 1100, reason != 1, reason == 2), -1);
        EXPECT_FALSE(recovery.pending());
        EXPECT_EQ(recovery.motion(0.8, 1200, true, false), -1);
    }
}

class HorizonPhysicalResumeTestAccess {
public:
    static void name(horizontreadmill &d, const QString &name) {
        d.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("01:02:03:04:05:06")), name, 0);
    }
    static void speed(horizontreadmill &d, double v) { d.rawSpeed = v; }
    static bool pending(horizontreadmill &d) { return d.physicalResumeSpeed.pending(); }
    static void sentPause(horizontreadmill &d) { d.requestStop = d.requestPause = -1; }
    static void status(horizontreadmill &d, const char *packet) {
        d.processCharacteristic(QBluetoothUuid(quint16(0x2ADA)), QByteArray::fromHex(packet));
    }
    static double motion(horizontreadmill &d) {
        return d.physicalResumeSpeed.motion(0.8, d.startupClock.elapsed(), true, false);
    }
};

TEST(HorizonPhysicalResume, DriverScopesRecoveryToFsTreadmillsAndRealPause) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("PhysicalResume")};
    settings.activate();
    for (const QString &name : {QStringLiteral("FS-E16457"), QStringLiteral("FS-OTHER"),
                                QStringLiteral("fs-1234"), QStringLiteral("TM11GY"), QStringLiteral("FSOTHER")}) {
        horizontreadmill d(false, false);
        HorizonPhysicalResumeTestAccess::name(d, name);
        HorizonPhysicalResumeTestAccess::speed(d, 2.5);
        d.stop(true);
        const bool isFs = name.startsWith(QStringLiteral("FS-"), Qt::CaseInsensitive);
        EXPECT_EQ(HorizonPhysicalResumeTestAccess::pending(d), isFs);
        HorizonPhysicalResumeTestAccess::sentPause(d);
        HorizonPhysicalResumeTestAccess::status(d, "0202");
        HorizonPhysicalResumeTestAccess::status(d, "04");
        EXPECT_DOUBLE_EQ(HorizonPhysicalResumeTestAccess::motion(d),
                         isFs ? 2.5 : -1);
    }
}

TEST(HorizonPhysicalResume, DriverStopAndLocalStartCancelRecovery) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("PhysicalResumeCancel")};
    settings.activate();
    for (int reason = 0; reason < 3; ++reason) {
        horizontreadmill d(false, false);
        HorizonPhysicalResumeTestAccess::name(d, QStringLiteral("FS-E16457"));
        HorizonPhysicalResumeTestAccess::speed(d, 2.5);
        d.stop(true);
        HorizonPhysicalResumeTestAccess::sentPause(d);
        if (reason == 0) d.stop(false);
        if (reason == 1) HorizonPhysicalResumeTestAccess::status(d, "0201");
        if (reason == 2) d.start();
        EXPECT_FALSE(HorizonPhysicalResumeTestAccess::pending(d));
    }
}

TEST_F(FtmsTreadmillControlTest, DecodesSpeedTargetsAcrossHighBitByteBoundaries) {
    struct Example {
        const char *packet;
        double speed;
    };
    for (const auto &example : {Example{"027800", 1.2}, Example{"028200", 1.3}, Example{"02c800", 2.0},
                                Example{"020401", 2.6}, Example{"025807", 18.8}}) {
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex(example.packet), reply), CP_OK);
        EXPECT_DOUBLE_EQ(treadmill.receivedSpeed, example.speed) << example.packet;
    }
}

TEST_F(FtmsTreadmillControlTest, DecodesSignedInclineAndHighBitPositiveTargets) {
    struct Example {
        const char *packet;
        double incline;
    };
    for (const auto &example : {Example{"03c4ff", -6}, Example{"03f6ff", -1}, Example{"030000", 0},
                                Example{"038200", 13}, Example{"039600", 15}}) {
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex(example.packet), reply), CP_OK);
        EXPECT_DOUBLE_EQ(treadmill.receivedIncline, example.incline) << example.packet;
    }
}

TEST_F(FtmsTreadmillControlTest, SharedProcessorPreservesStartForwardingAndQueuesStopOnce) {
    QList<QByteArray> forwarded;
    QObject::connect(&processor, &CharacteristicWriteProcessor2AD9::ftmsCharacteristicChanged,
                     [&forwarded](const QLowEnergyCharacteristic &, const QByteArray &data) {
                         forwarded.append(data);
                     });
    for (const char *packet : {"00", "07", "0801"}) {
        const QByteArray data = QByteArray::fromHex(packet);
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, data, reply), CP_OK);
        ASSERT_FALSE(forwarded.isEmpty());
        EXPECT_EQ(forwarded.last(), data);
        EXPECT_EQ(reply, QByteArray::fromHex("80") + data.left(1) + QByteArray::fromHex("01"));
    }
    EXPECT_EQ(forwarded.size(), 3);
    EXPECT_EQ(treadmill.startCalls, 0u);
    EXPECT_EQ(treadmill.stopCalls, 1u);
    EXPECT_EQ(treadmill.queuedStop(), 1);
    EXPECT_EQ(treadmill.queuedPause(), -1);
}

TEST_F(FtmsTreadmillControlTest, PauseThenFinishCancelsPendingStartAtRestAndWhileMoving) {
    for (double speed : {1.0, 0.0}) {
        treadmill.reportSpeed(speed);
        treadmill.queueStartForTest();
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0802"), reply), CP_OK);
        EXPECT_EQ(reply, QByteArray::fromHex("800801"));
        EXPECT_EQ(treadmill.queuedStart(), -1);
        EXPECT_EQ(treadmill.queuedStop(), 1);
        EXPECT_EQ(treadmill.queuedPause(), 1);
        reply.clear();
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
        EXPECT_EQ(reply, QByteArray::fromHex("800801"));
        EXPECT_EQ(treadmill.queuedStop(), 1);
        EXPECT_EQ(treadmill.queuedPause(), -1);
    }
    EXPECT_EQ(treadmill.stopCalls, 4u);
    EXPECT_EQ(treadmill.startCalls, 0u);
}

TEST_F(FtmsTreadmillControlTest, RejectsMalformedStopAndUnsupportedControl) {
    unsigned forwarded = 0;
    QObject::connect(&processor, &CharacteristicWriteProcessor2AD9::ftmsCharacteristicChanged,
                     [&forwarded](const QLowEnergyCharacteristic &, const QByteArray &) { ++forwarded; });
    treadmill.queueStartForTest();
    for (const char *packet : {"08", "0800", "0803", "080100"}) {
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex(packet), reply), CP_OK);
        EXPECT_EQ(reply, QByteArray::fromHex("800803"));
        EXPECT_EQ(treadmill.queuedStop(), -1);
        EXPECT_EQ(treadmill.queuedStart(), 1);
    }
    treadmill.permitsStartStop = false;
    QByteArray reply;
    ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
    EXPECT_EQ(reply, QByteArray::fromHex("800802"));
    EXPECT_EQ(treadmill.stopCalls, 0u);
    EXPECT_EQ(forwarded, 0u);
}

TEST_F(FtmsTreadmillControlTest, DuplicateFinishLeavesSingleStopPending) {
    for (int i = 0; i < 2; ++i) {
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
        EXPECT_EQ(reply, QByteArray::fromHex("800801"));
        EXPECT_EQ(treadmill.queuedStop(), 1);
        EXPECT_EQ(treadmill.queuedPause(), -1);
        EXPECT_EQ(treadmill.queuedStart(), -1);
    }
}

TEST_F(FtmsTreadmillControlTest, SharedDecoderPreservesEllipticalInclineRouting) {
    ControlPointTestElliptical elliptical;
    CharacteristicWriteProcessor2AD9 ellipticalProcessor(1, 0, &elliptical, nullptr);
    for (const auto &example : {std::pair<const char *, double>{"030a00", 1},
                                {"038200", 13}, {"03c4ff", -6}}) {
        QByteArray reply;
        ASSERT_EQ(ellipticalProcessor.writeProcess(0x2AD9, QByteArray::fromHex(example.first), reply), CP_OK);
        EXPECT_DOUBLE_EQ(elliptical.receivedIncline, example.second);
    }
}

TEST_F(FtmsTreadmillControlTest, PreservesDeclineInVirtualTreadmillTelemetry) {
    settings.qsettings.setValue(QZSettings::bike_cadence_sensor, false);
    settings.qsettings.setValue(QZSettings::real_inclination_to_virtual_treamill_bridge, false);
    CharacteristicNotifier2ACD notifier(&treadmill);
    for (double incline : {-6.0, -1.0, 0.0, 1.0, 15.0}) {
        treadmill.reportIncline(incline);
        QByteArray packet;
        ASSERT_EQ(notifier.notify(packet), CN_OK);
        double reportedSpeed = 0;
        double reportedIncline = 0;
        ASSERT_TRUE(YpooM5Control::readTelemetry(reinterpret_cast<const uint8_t *>(packet.constData()),
                                                packet.size(), reportedSpeed, reportedIncline));
        EXPECT_DOUBLE_EQ(reportedIncline, incline);
    }
}

TEST_F(FtmsTreadmillControlTest, NewWorkoutStartsStepCountAtZero) {
    treadmill.setStepCountForTest(120.0);
    EXPECT_DOUBLE_EQ(treadmill.currentStepCount().value(), 120.0);

    // A new workout should start at zero even when the device stays connected.
    treadmill.clearStats();
    EXPECT_DOUBLE_EQ(treadmill.currentStepCount().value(), 0.0);

    // Cadence-based steps must continue accumulating from the new session offset.
    treadmill.addStepsForTest(15.0);
    EXPECT_DOUBLE_EQ(treadmill.currentStepCount().value(), 15.0);

    treadmill.clearStats();
    EXPECT_DOUBLE_EQ(treadmill.currentStepCount().value(), 0.0);
    treadmill.addStepsForTest(8.0);
    EXPECT_DOUBLE_EQ(treadmill.currentStepCount().value(), 8.0);
}

TEST(KingsmithNativeStepsTest, UsesRealCounterDeltaRatherThanLifetimeTotal) {
    KingsmithNativeSteps tracker;
    EXPECT_DOUBLE_EQ(tracker.update(1965, 1000, true, true).delta, 0);
    const auto sample = tracker.update(1968, 3000, true, true);
    EXPECT_DOUBLE_EQ(sample.delta, 3);
    EXPECT_DOUBLE_EQ(sample.cadence, 90);
    EXPECT_DOUBLE_EQ(tracker.update(1968, 5000, true, true).delta, 0);
    EXPECT_DOUBLE_EQ(tracker.update(1970, 7000, true, true).delta, 2);
}

TEST(KingsmithNativeStepsTest, HandlesResetPauseAndNewSessionWithoutDoubleCounting) {
    KingsmithNativeSteps tracker;
    tracker.update(2300, 1000, true, true);
    EXPECT_DOUBLE_EQ(tracker.update(2304, 3000, true, true).delta, 4);
    EXPECT_DOUBLE_EQ(tracker.update(0, 5000, true, false).delta, 0);
    EXPECT_DOUBLE_EQ(tracker.update(3, 7000, true, true).delta, 3);
    EXPECT_DOUBLE_EQ(tracker.update(5, 9000, false, true).delta, 0);
    EXPECT_DOUBLE_EQ(tracker.update(7, 11000, true, true).delta, 0);
    EXPECT_DOUBLE_EQ(tracker.update(9, 13000, true, true).delta, 2);
    tracker.reset();
    EXPECT_DOUBLE_EQ(tracker.update(1000, 15000, true, true).delta, 0);
    EXPECT_DOUBLE_EQ(tracker.update(1004, 17000, true, true).delta, 4);
}

TEST(KingsmithNativeStepsTest, IgnoresInvalidCountersAndCadenceSpikes) {
    KingsmithNativeSteps tracker;
    tracker.update(100, 1000, true, true);
    EXPECT_DOUBLE_EQ(tracker.update(-1, 2000, true, true).delta, 0);
    EXPECT_DOUBLE_EQ(tracker.update(103.5, 2000, true, true).delta, 0);
    const auto valid = tracker.update(104, 3000, true, true);
    EXPECT_DOUBLE_EQ(valid.delta, 4);
    EXPECT_DOUBLE_EQ(valid.cadence, 120);
    EXPECT_DOUBLE_EQ(tracker.update(108, 3000, true, true).cadence, 0);
    EXPECT_DOUBLE_EQ(tracker.update(120, 4000, true, true).cadence, 0);
    EXPECT_DOUBLE_EQ(tracker.update(121, 5000, true, false).cadence, 0);
}

// Exercise the actual guard shared by physical speed and incline commands.
class DomyosTcFtmsControlTestAccess {
  public:
    static void select(horizontreadmill &device, bool domyosTc) { device.domyos_tc_treadmill = domyosTc; }
    static void requested(horizontreadmill &device) { device.domyos_tc_ftms_control_requested = true; }
    static bool needsPreamble(horizontreadmill &device) { return device.domyosTcNeedsFtmsPreamble(); }
    static void report(horizontreadmill &device, double machine, double displayed) {
        device.rawSpeed = machine;
        device.Speed = displayed;
    }
    static void disconnect(horizontreadmill &device) {
        device.controllerStateChanged(QLowEnergyController::UnconnectedState);
    }
};

TEST(DomyosTcFtmsControl, FirstTargetAndReconnectRequirePreambleEvenWhenMoving) {
    horizontreadmill device(false, false);
    DomyosTcFtmsControlTestAccess::select(device, true);
    DomyosTcFtmsControlTestAccess::report(device, 8, 8);
    EXPECT_TRUE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
    DomyosTcFtmsControlTestAccess::requested(device);
    EXPECT_FALSE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
    DomyosTcFtmsControlTestAccess::disconnect(device);
    EXPECT_TRUE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
    DomyosTcFtmsControlTestAccess::requested(device);
    EXPECT_FALSE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
}

TEST(DomyosTcFtmsControl, UsesPhysicalSpeedNotExternalSensorSpeed) {
    horizontreadmill device(false, false);
    DomyosTcFtmsControlTestAccess::select(device, true);
    DomyosTcFtmsControlTestAccess::requested(device);
    DomyosTcFtmsControlTestAccess::report(device, 0, 8);
    EXPECT_TRUE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
    DomyosTcFtmsControlTestAccess::report(device, 8, 0);
    EXPECT_FALSE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
}

TEST(DomyosTcFtmsControl, OtherModelsKeepLegacyPreambleDecision) {
    horizontreadmill device(false, false);
    DomyosTcFtmsControlTestAccess::select(device, false);
    DomyosTcFtmsControlTestAccess::requested(device);
    for (double machine : {0.0, 8.0}) {
        DomyosTcFtmsControlTestAccess::report(device, machine, machine);
        EXPECT_TRUE(DomyosTcFtmsControlTestAccess::needsPreamble(device));
    }
}


// Exercise the driver's production state transitions with an injected clock.
class HorizonCountdownTestAccess {
  public:
    static void begin(horizontreadmill &d, qint64 now, int seconds = 3) { d.beginTm11gyStart(now, seconds); }
    static void status(horizontreadmill &d, qint64 now, const char *packet = "04") {
        d.processTm11gyStatus(QByteArray::fromHex(packet), now);
    }
    static bool failed(horizontreadmill &d) { return d.tm11gyStartupFailed; }
    static void attach(bluetooth &b, horizontreadmill *d) { b.horizonTreadmill = d; d->refresh->stop(); }
    static void localXml(trainprogram &p, bool local = true) { p.localXmlProgram = local; p.timer.stop(); }
    static bool isLocalXml(trainprogram &p) { return p.localXmlProgram; }
    static int ticks(trainprogram &p) { return p.ticks; }
    static bool compensated(trainprogram &p) { return p.treadmillStartCountdownCompensationApplied; }
    static void tick(trainprogram &p) {
        p.lastSchedulerCall = QDateTime::currentDateTime().addSecs(-1);
        p.currentTimerJitter = 0;
        p.scheduler();
    }
    static void prepare(horizontreadmill &d, qint64 now, int seconds, bool ftms = true) {
        d.prepareStartupSpeed(now, seconds, ftms);
    }
    static void started(horizontreadmill &d, qint64 now, int seconds) {
        d.requestStart = -1;
        d.requestStop = d.requestPause = -1;
        d.armStartupSpeed(now, seconds);
    }
    static void target(horizontreadmill &d, double speed) { d.requestSpeed = speed; }
    static double pending(const horizontreadmill &d) { return d.startupSpeed; }
    static void name(horizontreadmill &d, const QString &name) {
        d.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("01:02:03:04:05:06")), name, 0);
    }
    static void disconnect(horizontreadmill &d) {
        d.controllerStateChanged(QLowEnergyController::UnconnectedState);
    }
    static void physicalStop(horizontreadmill &d) {
        d.processCharacteristic(QBluetoothUuid(quint16(0x2ADA)), QByteArray::fromHex("0201"));
    }
    static uint8_t pause(const QString &name) { return horizontreadmill::ftmsStopParameter(name, true); }
    static bool preamble(horizontreadmill &d) { return d.domyosTcNeedsFtmsPreamble(); }
    static void fs(horizontreadmill &d, qint64 started, double target, double speed) {
        d.FS_TREADMILL = true;
        d.m_fsStartupRetryWindowStarted = started;
        d.m_fsStartupTargetSpeed = target;
        d.Speed = speed;
    }
    static void feedback(horizontreadmill &d, double speed) { d.Speed = speed; }
    static void updateFs(horizontreadmill &d, qint64 now) { d.updateFsStartupSpeed(now); }
};

class HorizonCountdown : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("HorizonCountdown")};
    void SetUp() override { settings.activate(); settings.qsettings.clear(); }
    void start(horizontreadmill &d, qint64 now, double target) {
        HorizonCountdownTestAccess::started(d, now, 0);
        d.start();
        HorizonCountdownTestAccess::target(d, target);
        HorizonCountdownTestAccess::prepare(d, now, 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
        HorizonCountdownTestAccess::started(d, now, 3);
    }
};

TEST_F(HorizonCountdown, ZeroAndCustomProtocolPreserveImmediateTarget) {
    for (bool ftms : {false, true}) {
        horizontreadmill d(false, false);
        d.start();
        HorizonCountdownTestAccess::target(d, 4.1);
        HorizonCountdownTestAccess::prepare(d, 1000, 0, ftms);
        EXPECT_NEAR(d.requestedSpeed(), 4.1, 0.001);
    }
    horizontreadmill custom(false, false);
    custom.start();
    HorizonCountdownTestAccess::target(custom, 4.1);
    HorizonCountdownTestAccess::prepare(custom, 1000, 3, false);
    EXPECT_NEAR(custom.requestedSpeed(), 4.1, 0.001);
}

TEST_F(HorizonCountdown, FirstStartAndResumeWaitThreeSecondsAndUseLatestTarget) {
    horizontreadmill d(false, false);
    for (qint64 now : {1000, 10000}) {
        start(d, now, 4.1);
        HorizonCountdownTestAccess::prepare(d, now + 2999, 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
        HorizonCountdownTestAccess::target(d, 2.0);
        HorizonCountdownTestAccess::prepare(d, now + 3000, 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), 2.0);
        HorizonCountdownTestAccess::target(d, -1);
        HorizonCountdownTestAccess::prepare(d, now + 4000, 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1); // No blind retry without reaching target.
        d.stop(true);
        HorizonCountdownTestAccess::started(d, now + 5000, 3);
        // Simulate the stop command having been consumed by the device update.
        HorizonCountdownTestAccess::prepare(d, now + 6000, 3);
    }
}

TEST_F(HorizonCountdown, PauseStopDisconnectAndPhysicalStopCancelTargets) {
    for (int action : {0, 1, 2, 3}) {
        horizontreadmill d(false, false);
        start(d, 1000, 4.1);
        if (action < 2) d.stop(action == 0);
        else if (action == 2) HorizonCountdownTestAccess::disconnect(d);
        else HorizonCountdownTestAccess::physicalStop(d);
        HorizonCountdownTestAccess::prepare(d, 4000, 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
        EXPECT_DOUBLE_EQ(HorizonCountdownTestAccess::pending(d), -1);
    }
}

TEST_F(HorizonCountdown, ExpiredOrDisabledCountdownDoesNotReleaseTarget) {
    for (bool disabled : {false, true}) {
        horizontreadmill d(false, false);
        start(d, 1000, 4.1);
        HorizonCountdownTestAccess::prepare(d, 9001, disabled ? 0 : 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
        EXPECT_DOUBLE_EQ(HorizonCountdownTestAccess::pending(d), -1);
    }
}

TEST_F(HorizonCountdown, ExactTm11gyPauseAndOptInResumeKeepOtherModelsUnchanged) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    for (const QString &name : {QStringLiteral("TM11GY"), QStringLiteral("tm11gy"),
                               QStringLiteral("TM11GY-other"), QStringLiteral("FS-xxxx"),
                               QStringLiteral("HORIZON")}) {
        horizontreadmill d(false, false);
        HorizonCountdownTestAccess::name(d, name);
        const bool tm = name.compare(QStringLiteral("TM11GY"), Qt::CaseInsensitive) == 0;
        EXPECT_EQ(HorizonCountdownTestAccess::pause(name), tm ? 0x01 : 0x02);
        d.queueProgramSpeedAfterStart(4.1);
        if (tm) {
            EXPECT_NEAR(d.requestedSpeed(), 4.1, 0.001);
            EXPECT_FALSE(HorizonCountdownTestAccess::preamble(d));
        } else EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    }
}

TEST_F(HorizonCountdown, FsP30KeepsOneShotFallbackOnlyAfterReachingTarget) {
    horizontreadmill d(false, false);
    HorizonCountdownTestAccess::fs(d, 1000, 4.1, 1.0);
    HorizonCountdownTestAccess::updateFs(d, 2000);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    HorizonCountdownTestAccess::feedback(d, 4.1);
    HorizonCountdownTestAccess::updateFs(d, 3000);
    HorizonCountdownTestAccess::feedback(d, 1.0);
    HorizonCountdownTestAccess::updateFs(d, 4000);
    EXPECT_NEAR(d.requestedSpeed(), 4.1, 0.001);
    HorizonCountdownTestAccess::target(d, -1);
    HorizonCountdownTestAccess::updateFs(d, 5000);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    d.stop(true);
    HorizonCountdownTestAccess::updateFs(d, 6000);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
}


TEST_F(HorizonCountdown, TargetArrivingAfterStartStillWaitsAndInclineCannotRestartCountdown) {
    horizontreadmill d(false, false);
    d.start();
    HorizonCountdownTestAccess::prepare(d, 1000, 3);
    HorizonCountdownTestAccess::started(d, 1000, 3);
    EXPECT_FALSE(HorizonCountdownTestAccess::preamble(d));
    HorizonCountdownTestAccess::target(d, 2.0);
    HorizonCountdownTestAccess::prepare(d, 3999, 3);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    HorizonCountdownTestAccess::prepare(d, 4000, 3);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), 2.0);
}

TEST_F(HorizonCountdown, ZeroSettingDoesNotQueueTm11gyResume) {
    horizontreadmill d(false, false);
    HorizonCountdownTestAccess::name(d, QStringLiteral("TM11GY"));
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 0);
    d.queueProgramSpeedAfterStart(4.1);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    EXPECT_TRUE(HorizonCountdownTestAccess::preamble(d));
}

TEST_F(HorizonCountdown, FsP30NeverReachedTargetExpiresWithoutRetry) {
    horizontreadmill d(false, false);
    HorizonCountdownTestAccess::fs(d, 1000, 4.1, 1.0);
    HorizonCountdownTestAccess::updateFs(d, 16001);
    HorizonCountdownTestAccess::feedback(d, 4.1);
    HorizonCountdownTestAccess::updateFs(d, 17000);
    HorizonCountdownTestAccess::feedback(d, 1.0);
    HorizonCountdownTestAccess::updateFs(d, 18000);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
}


TEST_F(HorizonCountdown, ManualControlCancelsAndResumePreservesNewerRequest) {
    horizontreadmill d(false, false);
    start(d, 1000, 4.1);
    d.setAutoResistance(false);
    HorizonCountdownTestAccess::prepare(d, 4000, 3);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    EXPECT_DOUBLE_EQ(HorizonCountdownTestAccess::pending(d), -1);
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    d.setAutoResistance(true);
    HorizonCountdownTestAccess::name(d, QStringLiteral("TM11GY"));
    HorizonCountdownTestAccess::target(d, 2.0);
    d.queueProgramSpeedAfterStart(4.1);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), 2.0);
}


TEST_F(HorizonCountdown, Tm11gyWaitsForSecondSpacedStatusNotTimerOrFalseSpeed) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    horizontreadmill d(false, false);
    HorizonCountdownTestAccess::name(d, QStringLiteral("TM11GY"));
    start(d, 1000, 4.1);
    HorizonCountdownTestAccess::begin(d, 1000);
    // Captured older log: first 04 at +940 ms, false 4.02 km/h during countdown,
    // second 04 at +3953 ms, with no speed command at that second notification.
    HorizonCountdownTestAccess::status(d, 1940);
    HorizonCountdownTestAccess::feedback(d, 4.02);
    HorizonCountdownTestAccess::status(d, 2040); // duplicate, not readiness
    HorizonCountdownTestAccess::prepare(d, 4000, 3);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
    EXPECT_FALSE(d.tm11gyStartupTargetReleased());
    HorizonCountdownTestAccess::status(d, 4953);
    HorizonCountdownTestAccess::prepare(d, 5000, 3);
    EXPECT_NEAR(d.requestedSpeed(), 4.1, 0.001);
    EXPECT_TRUE(d.tm11gyStartupTargetReleased());
    HorizonCountdownTestAccess::target(d, -1);
    HorizonCountdownTestAccess::status(d, 6000);
    HorizonCountdownTestAccess::prepare(d, 6100, 3);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1); // Exactly one release.
}

TEST_F(HorizonCountdown, Tm11gyMissingOrLateSecondStatusExpiresWithoutSpeedOrStartRetry) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    horizontreadmill d(false, false);
    HorizonCountdownTestAccess::name(d, QStringLiteral("TM11GY"));
    start(d, 1000, 1.0);
    HorizonCountdownTestAccess::begin(d, 1000);
    HorizonCountdownTestAccess::status(d, 1500);
    HorizonCountdownTestAccess::prepare(d, 9001, 3);
    EXPECT_TRUE(HorizonCountdownTestAccess::failed(d));
    EXPECT_FALSE(d.tm11gyStartupTargetReleased());
    HorizonCountdownTestAccess::status(d, 10000);
    HorizonCountdownTestAccess::prepare(d, 10001, 3);
    EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
}

TEST_F(HorizonCountdown, Tm11gyStatusCannotReviveCancelledStartup) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    for (int action : {0, 1, 2, 3}) {
        horizontreadmill d(false, false);
        HorizonCountdownTestAccess::name(d, QStringLiteral("TM11GY"));
        start(d, 1000, 1.0);
        HorizonCountdownTestAccess::begin(d, 1000);
        HorizonCountdownTestAccess::status(d, 1500);
        if (action < 2) d.stop(action == 0);
        else if (action == 2) HorizonCountdownTestAccess::disconnect(d);
        else HorizonCountdownTestAccess::physicalStop(d);
        HorizonCountdownTestAccess::status(d, 4600);
        HorizonCountdownTestAccess::prepare(d, 4700, 3);
        EXPECT_DOUBLE_EQ(d.requestedSpeed(), -1);
        EXPECT_FALSE(d.tm11gyStartupTargetReleased());
    }
}

TEST_F(HorizonCountdown, LocalXmlFirstFiveSecondRowSurvivesCountdownAndResume) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    settings.qsettings.setValue(QZSettings::continuous_moving, true);
    bluetooth manager(false, QString(), false, false, 200, true, false, 4, 1.0, false);
    auto *d = new horizontreadmill(false, false);
    HorizonCountdownTestAccess::attach(manager, d);
    HorizonCountdownTestAccess::name(*d, QStringLiteral("TM11GY"));
    trainrow first; first.duration = QTime(0, 0, 5); first.speed = 1.0; first.forcespeed = true;
    trainrow second = first; second.speed = 1.2;
    trainprogram p({first, second}, &manager);
    HorizonCountdownTestAccess::localXml(p);
    QObject::connect(&p, &trainprogram::changeSpeed, d, &horizontreadmill::changeSpeed);
    p.restart(); d->setPaused(false);
    d->start();
    HorizonCountdownTestAccess::tick(p); // Prime first target before the driver handles Start.
    EXPECT_DOUBLE_EQ(d->requestedSpeed(), 1.0);
    HorizonCountdownTestAccess::prepare(*d, 1000, 3);
    HorizonCountdownTestAccess::begin(*d, 1000);
    HorizonCountdownTestAccess::started(*d, 1000, 3);
    HorizonCountdownTestAccess::status(*d, 1500);
    for (int i = 0; i < 6; ++i) HorizonCountdownTestAccess::tick(p);
    EXPECT_EQ(HorizonCountdownTestAccess::ticks(p), 0);
    EXPECT_EQ(p.currentRowIndex(), 0);
    HorizonCountdownTestAccess::status(*d, 4600);
    HorizonCountdownTestAccess::prepare(*d, 4700, 3);
    EXPECT_DOUBLE_EQ(d->requestedSpeed(), 1.0);
    HorizonCountdownTestAccess::feedback(*d, 1.0);
    for (int i = 0; i < 3; ++i) HorizonCountdownTestAccess::tick(p);
    EXPECT_EQ(HorizonCountdownTestAccess::ticks(p), 3);
    EXPECT_FALSE(HorizonCountdownTestAccess::compensated(p));
    d->stop(true);
    for (int i = 0; i < 3; ++i) HorizonCountdownTestAccess::tick(p);
    EXPECT_EQ(HorizonCountdownTestAccess::ticks(p), 3);
    HorizonCountdownTestAccess::started(*d, 8000, 0); // stop consumed
    d->start();
    HorizonCountdownTestAccess::target(*d, 1.0);
    HorizonCountdownTestAccess::prepare(*d, 8000, 3);
    HorizonCountdownTestAccess::begin(*d, 8000);
    HorizonCountdownTestAccess::started(*d, 8000, 3);
    HorizonCountdownTestAccess::status(*d, 8500);
    HorizonCountdownTestAccess::tick(p);
    EXPECT_EQ(HorizonCountdownTestAccess::ticks(p), 3);
    HorizonCountdownTestAccess::status(*d, 11600);
    HorizonCountdownTestAccess::prepare(*d, 11700, 3);
    for (int i = 0; i < 2; ++i) HorizonCountdownTestAccess::tick(p);
    EXPECT_EQ(HorizonCountdownTestAccess::ticks(p), 5);
    EXPECT_EQ(p.currentRowIndex(), 0);
    HorizonCountdownTestAccess::tick(p);
    EXPECT_EQ(p.currentRowIndex(), 1);
}

TEST_F(HorizonCountdown, P30AndExternallyClockedProgramsKeepInitialCompensation) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 3);
    settings.qsettings.setValue(QZSettings::continuous_moving, true);
    for (bool localXml : {false, true}) {
        bluetooth manager(false, QString(), false, false, 200, true, false, 4, 1.0, false);
        auto *d = new horizontreadmill(false, false);
        HorizonCountdownTestAccess::attach(manager, d);
        HorizonCountdownTestAccess::name(*d, localXml ? QStringLiteral("FS-P30") : QStringLiteral("TM11GY"));
        HorizonCountdownTestAccess::feedback(*d, 1.0);
        d->setPaused(false);
        trainrow row; row.duration = QTime(0, 1, 0); row.speed = 2.0; row.forcespeed = true;
        trainprogram p({row}, &manager);
        HorizonCountdownTestAccess::localXml(p, localXml);
        p.restart();
        HorizonCountdownTestAccess::tick(p);
        EXPECT_EQ(HorizonCountdownTestAccess::ticks(p), 4);
        EXPECT_TRUE(HorizonCountdownTestAccess::compensated(p));
    }
}


TEST_F(HorizonCountdown, XmlLoaderMarksOriginAndZeroCountdownKeepsLegacyClock) {
    settings.qsettings.setValue(QZSettings::treadmill_start_countdown, 0);
    settings.qsettings.setValue(QZSettings::continuous_moving, true);
    bluetooth manager(false, QString(), false, false, 200, true, false, 4, 1.0, false);
    auto *d = new horizontreadmill(false, false);
    HorizonCountdownTestAccess::attach(manager, d);
    HorizonCountdownTestAccess::name(*d, QStringLiteral("TM11GY"));
    HorizonCountdownTestAccess::feedback(*d, 1.0);
    d->setPaused(false);
    trainrow row; row.duration = QTime(0, 0, 5); row.speed = 1.0; row.forcespeed = true;
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString filename = directory.filePath(QStringLiteral("first-step.xml"));
    ASSERT_TRUE(trainprogram::saveXML(filename, {row}, TREADMILL));
    std::unique_ptr<trainprogram> p(trainprogram::load(filename, &manager, QStringLiteral("XML")));
    ASSERT_TRUE(p);
    EXPECT_TRUE(HorizonCountdownTestAccess::isLocalXml(*p));
    p->restart();
    HorizonCountdownTestAccess::tick(*p);
    EXPECT_EQ(HorizonCountdownTestAccess::ticks(*p), 1);
    EXPECT_FALSE(HorizonCountdownTestAccess::compensated(*p));
    EXPECT_FALSE(d->tm11gyCountdownEnabled());
}
