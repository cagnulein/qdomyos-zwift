#include <gtest/gtest.h>
#include <utility>

#include "Tools/testsettings.h"
#include "qzsettings.h"
#include "characteristics/characteristicnotifier2acd.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "devices/elliptical.h"
#include "devices/ypootreadmill/ypoom5control.h"
#include "devices/treadmill.h"
#include "trainprogram.h"
#include "devices/horizontreadmill/horizontreadmill.h"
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
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }
};
} // namespace

TEST_F(FtmsTreadmillControlTest, ZwiftInclineCannotRestartPausedOrStoppedTreadmill) {
    treadmill.reportSpeed(12);
    EXPECT_TRUE(trainprogram::shouldSendZwiftInclination(&treadmill));
    treadmill.reportSpeed(0);
    EXPECT_FALSE(trainprogram::shouldSendZwiftInclination(&treadmill)); // Pause UI has not updated yet.
    treadmill.setPaused(true);
    EXPECT_FALSE(trainprogram::shouldSendZwiftInclination(&treadmill));
    treadmill.reportSpeed(12); // Stale telemetry must not override explicit pause.
    EXPECT_FALSE(trainprogram::shouldSendZwiftInclination(&treadmill));
    treadmill.setPaused(false);
    EXPECT_TRUE(trainprogram::shouldSendZwiftInclination(&treadmill));
    ControlPointTestElliptical elliptical;
    elliptical.setPaused(true);
    EXPECT_TRUE(trainprogram::shouldSendZwiftInclination(&elliptical));
    EXPECT_FALSE(trainprogram::shouldSendZwiftInclination(nullptr));
}

TEST_F(FtmsTreadmillControlTest, PauseDiscardsQueuedInclineButPreservesNewManualRequest) {
    ::treadmill device;
    device.setAutoResistance(true);
    settings.qsettings.setValue(QZSettings::treadmill_incline_min, 0.0);
    settings.qsettings.setValue(QZSettings::treadmill_incline_max, 15.0);
    settings.qsettings.setValue(QZSettings::treadmill_step_incline, 0.5);
    settings.qsettings.setValue(QZSettings::stryd_inclination_instead_treadmill, false);
    device.changeInclination(13.5, 13.5);
    ASSERT_DOUBLE_EQ(device.requestedInclination(), 13.5);
    device.setPaused(true);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), -100);
    device.changeInclination(2.0, 2.0);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 2.0);
    device.setPaused(false);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 2.0);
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
    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, true);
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
    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, true);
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
    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, true);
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
    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, true);
    for (int i = 0; i < 2; ++i) {
        QByteArray reply;
        ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
        EXPECT_EQ(reply, QByteArray::fromHex("800801"));
        EXPECT_EQ(treadmill.queuedStop(), 1);
        EXPECT_EQ(treadmill.queuedPause(), -1);
        EXPECT_EQ(treadmill.queuedStart(), -1);
    }
}

TEST_F(FtmsTreadmillControlTest, ExternalFinishIsOptInAndPauseRemainsIndependent) {
    unsigned forwarded = 0;
    QObject::connect(&processor, &CharacteristicWriteProcessor2AD9::ftmsCharacteristicChanged,
                     [&forwarded](const QLowEnergyCharacteristic &, const QByteArray &) { ++forwarded; });
    EXPECT_FALSE(QZSettings::default_trainprogram_stop_at_end);
    treadmill.reportSpeed(3.0);
    treadmill.queueStartForTest();
    QByteArray reply;
    ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
    EXPECT_EQ(reply, QByteArray::fromHex("800801"));
    EXPECT_EQ(treadmill.queuedStart(), 1);
    EXPECT_EQ(treadmill.queuedStop(), -1);
    EXPECT_EQ(treadmill.queuedPause(), -1);
    EXPECT_EQ(treadmill.stopCalls, 0u);
    EXPECT_EQ(forwarded, 0u);

    // Explicitly disabled behaves the same; invalid Stop is still rejected.
    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, false);
    reply.clear();
    ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
    EXPECT_EQ(reply, QByteArray::fromHex("800801"));
    EXPECT_EQ(treadmill.stopCalls, 0u);
    reply.clear();
    ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0800"), reply), CP_OK);
    EXPECT_EQ(reply, QByteArray::fromHex("800803"));
    EXPECT_EQ(forwarded, 0u);

    // Pause remains available independently of workout-end Stop.
    reply.clear();
    ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0802"), reply), CP_OK);
    EXPECT_EQ(reply, QByteArray::fromHex("800801"));
    EXPECT_EQ(treadmill.queuedPause(), 1);
    EXPECT_EQ(treadmill.stopCalls, 1u);
    EXPECT_EQ(forwarded, 1u);

    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, true);
    reply.clear();
    ASSERT_EQ(processor.writeProcess(0x2AD9, QByteArray::fromHex("0801"), reply), CP_OK);
    EXPECT_EQ(reply, QByteArray::fromHex("800801"));
    EXPECT_EQ(treadmill.queuedPause(), -1);
    EXPECT_EQ(treadmill.stopCalls, 2u);
    EXPECT_EQ(forwarded, 2u);
}

TEST_F(FtmsTreadmillControlTest, ManualStopDoesNotDependOnWorkoutEndSetting) {
    settings.qsettings.setValue(QZSettings::trainprogram_stop_at_end, false);
    treadmill.stop(false);
    EXPECT_EQ(treadmill.queuedStop(), 1);
    EXPECT_EQ(treadmill.stopCalls, 1u);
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
    static void status(horizontreadmill &device, const char *packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ADA), QByteArray::fromHex(packet));
    }
    static void speed(horizontreadmill &device, const char *packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACD), QByteArray::fromHex(packet));
    }
    static void expire(horizontreadmill &device) { device.ftmsConsoleResumeDeadline = 1; }
    static int queuedStart(horizontreadmill &device) { return device.requestStart; }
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

TEST(DomyosTcFtmsControl, ConsoleResumeWaitsForFreshSpeedAndDoesNotStartMotor) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FtmsConsoleResume")};
    settings.activate();
    horizontreadmill device(false, false);
    DomyosTcFtmsControlTestAccess::select(device, true);
    unsigned resumes = 0;
    QObject::connect(&device, &treadmill::buttonHWStart, [&] {
        ++resumes;
        device.setPaused(false); // Simulate HomeForm's recording-only StartFromDevice.
    });
    device.setPaused(true);
    DomyosTcFtmsControlTestAccess::report(device, 0, 0);
    DomyosTcFtmsControlTestAccess::status(device, "0202");
    DomyosTcFtmsControlTestAccess::status(device, "04");
    EXPECT_EQ(resumes, 0u);
    EXPECT_FALSE(trainprogram::shouldSendZwiftInclination(&device));
    DomyosTcFtmsControlTestAccess::speed(device, "00000000");
    EXPECT_EQ(resumes, 0u);
    DomyosTcFtmsControlTestAccess::speed(device, "00002a03"); // 8.10 km/h, after 04
    EXPECT_EQ(resumes, 1u);
    EXPECT_EQ(DomyosTcFtmsControlTestAccess::queuedStart(device), -1);
    EXPECT_TRUE(trainprogram::shouldSendZwiftInclination(&device));
    DomyosTcFtmsControlTestAccess::status(device, "04");
    DomyosTcFtmsControlTestAccess::speed(device, "00002a03");
    EXPECT_EQ(resumes, 1u);
}

TEST(DomyosTcFtmsControl, ResumeRequiresPauseAndCancelsOnStopDisconnectOrTimeout) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FtmsConsoleResumeCancel")};
    settings.activate();
    horizontreadmill device(false, false);
    DomyosTcFtmsControlTestAccess::select(device, true);
    unsigned resumes = 0;
    QObject::connect(&device, &treadmill::buttonHWStart, [&] { ++resumes; });
    device.setPaused(true);
    DomyosTcFtmsControlTestAccess::report(device, 0, 8.1);
    DomyosTcFtmsControlTestAccess::status(device, "04");
    DomyosTcFtmsControlTestAccess::speed(device, "00002a03");
    EXPECT_EQ(resumes, 0u);
    for (int reason = 0; reason < 4; ++reason) {
        DomyosTcFtmsControlTestAccess::report(device, 0, 0);
        DomyosTcFtmsControlTestAccess::status(device, "0202");
        DomyosTcFtmsControlTestAccess::status(device, "04");
        if (reason == 0) DomyosTcFtmsControlTestAccess::status(device, "0201");
        if (reason == 1) DomyosTcFtmsControlTestAccess::disconnect(device);
        if (reason == 2) DomyosTcFtmsControlTestAccess::expire(device);
        if (reason == 3) device.stop(true);
        DomyosTcFtmsControlTestAccess::speed(device, "00002a03");
        EXPECT_EQ(resumes, 0u);
    }
    DomyosTcFtmsControlTestAccess::report(device, 0, 0);
    DomyosTcFtmsControlTestAccess::status(device, "0202");
    DomyosTcFtmsControlTestAccess::status(device, "04");
    DomyosTcFtmsControlTestAccess::speed(device, "00002a03");
    EXPECT_EQ(resumes, 0u);
}

TEST(DomyosTcFtmsControl, OtherProfilesDoNotSyncOnThesePackets) {
    horizontreadmill device(false, false);
    DomyosTcFtmsControlTestAccess::select(device, false);
    unsigned resumes = 0;
    QObject::connect(&device, &treadmill::buttonHWStart, [&] { ++resumes; });
    device.setPaused(true);
    DomyosTcFtmsControlTestAccess::report(device, 0, 0);
    DomyosTcFtmsControlTestAccess::status(device, "0202");
    DomyosTcFtmsControlTestAccess::status(device, "04");
    DomyosTcFtmsControlTestAccess::speed(device, "00002a03");
    EXPECT_EQ(resumes, 0u);
}
