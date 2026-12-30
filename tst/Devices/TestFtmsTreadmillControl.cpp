#include <gtest/gtest.h>
#include <utility>
#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>
#include "qzclock.h"

#include "Tools/testsettings.h"
#include "characteristics/characteristicnotifier2acd.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "devices/elliptical.h"
#include "devices/ypootreadmill/ypoom5control.h"
#include "devices/treadmill.h"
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
    void SetUp() override { settings.activate(); }
};
} // namespace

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


// Replay the driver's real FTMS notification path. The send seam records the logical target at the same
// boundary used by forceIncline immediately before writing its model-specific control-point packet.
class AcknowledgedInclinationTestAccess {
  public:
    static void select(horizontreadmill &device, const QString &name) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), name, 0);
        device.kettler_treadmill = device.usesAcknowledgedInclinationFallback();
    }
    static void sent(horizontreadmill &device, double rawTarget) { device.trackInclinationTarget(rawTarget); }
    static bool differs(horizontreadmill &device, double rawTarget) { return device.inclinationTargetDiffers(rawTarget); }
    static void feed(horizontreadmill &device, quint16 uuid, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid(uuid), packet);
    }
    static double measured(horizontreadmill &device) { return device.rawInclination.value(); }
    static double queuedSpeed(horizontreadmill &device) { return device.requestSpeed; }
    static double followedWatts(horizontreadmill &device) { return device.targetWatts; }
    static void reportExternal(horizontreadmill &device, double measured) { device.Inclination = measured; }
    static void disconnect(horizontreadmill &device) {
        device.controllerStateChanged(QLowEnergyController::UnconnectedState);
    }
};

namespace {
class AcknowledgedInclinationTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("AcknowledgedInclination")};
    horizontreadmill device{false, false};
    qint64 now = 100000;

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        QZClock::simulate(now);
        AcknowledgedInclinationTestAccess::select(device, QStringLiteral("kettler treadmill"));
    }
    void TearDown() override { QZClock::useRealTime(); }
    void advance(qint64 ms) { QZClock::simulate(now += ms); }
    void target(double value) { AcknowledgedInclinationTestAccess::sent(device, value); }
    void reply(const char *hex, quint16 uuid = 0x2AD9) {
        AcknowledgedInclinationTestAccess::feed(device, uuid, QByteArray::fromHex(hex));
    }
    void telemetry(qint16 rawTenths = 0) {
        // Captured 17-byte 2ACD: flags 0x018C, 1 km/h, distance, inclination, ramp and other fields.
        QByteArray packet = QByteArray::fromHex("8c01640064000000000000640000000000");
        packet[7] = static_cast<char>(rawTenths & 0xFF);
        packet[8] = static_cast<char>((static_cast<quint16>(rawTenths) >> 8) & 0xFF);
        AcknowledgedInclinationTestAccess::feed(device, 0x2ACD, packet);
    }
    double shown() {
        double estimate = 0;
        return device.estimatedInclinationForDisplay(estimate) ? estimate : device.currentInclination().value();
    }
    bool hasEstimate() {
        double estimate = 0;
        return device.estimatedInclinationForDisplay(estimate);
    }
    double measured() { return AcknowledgedInclinationTestAccess::measured(device); }
    double actual() { return device.currentInclination().value(); }
};
} // namespace

TEST_F(AcknowledgedInclinationTest, CapturedZeroFeedbackKeepsOnlyAcknowledgedLogicalTarget) {
    EXPECT_DOUBLE_EQ(device.minStepInclination(), 1);
    telemetry();
    EXPECT_DOUBLE_EQ(shown(), 0);
    // Existing Kettler table encodes logical 1% as 03 14 00. An ACK is not measurement of 2%.
    target(1);
    telemetry();
    EXPECT_DOUBLE_EQ(shown(), 0);
    reply("800202"); // speed unsupported, not an inclination response
    EXPECT_DOUBLE_EQ(shown(), 0);
    advance(198);
    reply("800301");
    EXPECT_DOUBLE_EQ(shown(), 1);
    // Simulate subsequent single-step +/- requests instead of repeatedly selecting 1% from a zero tile.
    for (double requested : {2.0, 3.0, 2.0, 1.0, 0.0}) {
        for (int i = 0; i < 16; ++i) {
            advance(1000);
            telemetry();
            EXPECT_DOUBLE_EQ(measured(), 0);
        }
        target(requested);
        advance(198);
        reply("800301");
        telemetry();
        EXPECT_DOUBLE_EQ(shown(), requested);
        EXPECT_DOUBLE_EQ(device.manualInclinationBaseline(), requested);
        EXPECT_DOUBLE_EQ(measured(), 0);
        EXPECT_DOUBLE_EQ(actual(), 0);
        EXPECT_DOUBLE_EQ(device.currentInclination().max(), 0);
    }
}

TEST_F(AcknowledgedInclinationTest, WrongMalformedRejectedAndUnsolicitedResponsesDoNotAdvanceEstimate) {
    telemetry();
    reply("800301"); // no target pending
    EXPECT_DOUBLE_EQ(shown(), 0);
    target(1);
    reply("800301", 0x2ADA);
    reply("8003");
    reply("80030100");
    reply("800001"); // request-control response
    reply("800201");
    EXPECT_DOUBLE_EQ(shown(), 0);
    reply("800304"); // rejected
    EXPECT_DOUBLE_EQ(shown(), 0);
    target(2);
    reply("800301");
    EXPECT_DOUBLE_EQ(shown(), 2);
    target(3);
    reply("800302");
    telemetry();
    EXPECT_DOUBLE_EQ(shown(), 2);
}

TEST_F(AcknowledgedInclinationTest, LateResponseOrOverlappingTargetsCannotBeAttributedToNewTarget) {
    telemetry();
    target(1);
    reply("800301");
    EXPECT_DOUBLE_EQ(shown(), 1);
    target(2);
    advance(1001);
    telemetry(); // expiration clears the now-uncertain estimate
    EXPECT_DOUBLE_EQ(shown(), 0);
    target(3);
    reply("800301"); // could belong to the timed-out request
    EXPECT_DOUBLE_EQ(shown(), 0);
    AcknowledgedInclinationTestAccess::disconnect(device);
    target(1);
    target(2); // opcode-only response cannot distinguish overlapping requests
    reply("800301");
    EXPECT_DOUBLE_EQ(shown(), 0);
    AcknowledgedInclinationTestAccess::disconnect(device);
    target(2);
    reply("800301");
    EXPECT_DOUBLE_EQ(shown(), 2);
    AcknowledgedInclinationTestAccess::disconnect(device);
    EXPECT_DOUBLE_EQ(shown(), 0);
}

TEST_F(AcknowledgedInclinationTest, GenuineNonzeroThenZeroTelemetryWinsForRemainderOfConnection) {
    telemetry();
    target(1);
    reply("800301");
    telemetry(15);
    EXPECT_DOUBLE_EQ(shown(), 1.5);
    EXPECT_DOUBLE_EQ(measured(), 1.5);
    telemetry(0); // genuine level grade must not resurrect stale target
    EXPECT_DOUBLE_EQ(shown(), 0);
    target(2);
    reply("800301");
    telemetry(0);
    EXPECT_DOUBLE_EQ(shown(), 0);
}

TEST_F(AcknowledgedInclinationTest, NonMatchingPrefixKeepsNormalFtmsTelemetry) {
    for (const QString &name : {QStringLiteral("HORIZON TREADMILL"), QStringLiteral("Other KETTLER TREADMILL"),
                                QStringLiteral("KETTLER BIKE")}) {
        AcknowledgedInclinationTestAccess::select(device, name);
        telemetry();
        target(3);
        reply("800301");
        EXPECT_DOUBLE_EQ(shown(), 0);
        telemetry(25);
        EXPECT_DOUBLE_EQ(shown(), 2.5);
        telemetry();
        EXPECT_DOUBLE_EQ(shown(), 0);
    }
}

TEST_F(AcknowledgedInclinationTest, CalibrationIsAppliedOnceAndExternalInclineHasPriority) {
    AcknowledgedInclinationTestAccess::select(device, QStringLiteral("KETTLER TREADMILL 600"));
    settings.qsettings.setValue(QZSettings::treadmill_inclination_ovveride_gain, 2.0);
    telemetry();
    target(1);
    reply("800301");
    telemetry();
    EXPECT_DOUBLE_EQ(shown(), 2);
    EXPECT_DOUBLE_EQ(device.manualInclinationBaseline(), 2);
    EXPECT_DOUBLE_EQ(measured(), 0);
    EXPECT_DOUBLE_EQ(actual(), 0);
    EXPECT_FALSE(AcknowledgedInclinationTestAccess::differs(device, 1));
    EXPECT_TRUE(AcknowledgedInclinationTestAccess::differs(device, 2));
    settings.qsettings.setValue(QZSettings::stryd_inclination_instead_treadmill, true);
    AcknowledgedInclinationTestAccess::reportExternal(device, 4);
    target(2);
    reply("800301");
    telemetry();
    EXPECT_DOUBLE_EQ(shown(), 4);
    EXPECT_DOUBLE_EQ(actual(), 4);
    EXPECT_DOUBLE_EQ(device.manualInclinationBaseline(), 4);
    EXPECT_FALSE(hasEstimate());
    EXPECT_DOUBLE_EQ(measured(), 0);
}

TEST_F(AcknowledgedInclinationTest, PresentationAndManualBaselineDoNotChangeMeasuredWorkoutOrPowerFollowing) {
    settings.qsettings.setValue(QZSettings::treadmill_follow_wattage, true);
    settings.qsettings.setValue(QZSettings::treadmill_calories_model, true);
    settings.qsettings.setValue(QZSettings::treadmill_simulate_inclination_with_speed, false);
    device.setPaused(false);
    telemetry();
    const double weight = 75.0;
    const auto flatWatts = device.watts(weight);
    ASSERT_GT(flatWatts, 0);
    const double flatGap = device.gradeAdjustedSpeed(device.currentSpeed().value(), actual());
    device.update_metrics(true, flatWatts);
    advance(1000);
    device.update_metrics(true, flatWatts);
    ASSERT_EQ(AcknowledgedInclinationTestAccess::queuedSpeed(device), -1);
    const double before = device.totalCalories().value();
    ASSERT_GT(before, 0);
    target(3);
    advance(198);
    reply("800301");
    telemetry();
    ASSERT_TRUE(hasEstimate());
    EXPECT_DOUBLE_EQ(shown(), 3);
    EXPECT_DOUBLE_EQ(device.manualInclinationBaseline(), 3);
    EXPECT_DOUBLE_EQ(actual(), 0);
    EXPECT_DOUBLE_EQ(measured(), 0);
    EXPECT_DOUBLE_EQ(device.currentInclination().average(), 0);
    EXPECT_DOUBLE_EQ(device.currentInclination().max(), 0);
    EXPECT_EQ(device.watts(weight), flatWatts);
    EXPECT_DOUBLE_EQ(device.gradeAdjustedSpeed(device.currentSpeed().value(), actual()), flatGap);
    EXPECT_DOUBLE_EQ(device.elevationGain().value(), 0);
    // The real power-follow path runs in update_metrics. An estimate must not queue a compensating speed change.
    advance(1000);
    device.update_metrics(true, flatWatts);
    EXPECT_DOUBLE_EQ(AcknowledgedInclinationTestAccess::queuedSpeed(device), -1);
    EXPECT_DOUBLE_EQ(AcknowledgedInclinationTestAccess::followedWatts(device), -1);
    EXPECT_DOUBLE_EQ(device.elevationGain().value(), 0);
    EXPECT_DOUBLE_EQ(device.currentInclination().value(), 0);
    // The initial one-second flat-model calorie increment is unchanged, scaled by elapsed time.
    EXPECT_NEAR(device.totalCalories().value() - before, before * 1.198, 1e-5);
}
