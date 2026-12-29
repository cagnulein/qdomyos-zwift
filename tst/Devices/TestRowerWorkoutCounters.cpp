#include <cmath>
#include <gtest/gtest.h>
#include "devices/ftmsrower/ftmsrower.h"
#include "virtualdevices/virtualrower.h"
#include "Tools/testsettings.h"
#include "qzsettings.h"

namespace {
class ReplayRower : public ftmsrower {
public:
    ReplayRower() : ftmsrower(true, true) {}
    using ftmsrower::correctedInstantPace;
    void concept2Stroke(const QByteArray &packet) {
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060036-43e5-11e4-916c-0800200c9a66")), packet);
    }
    void concept2Idle() {
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060031-43e5-11e4-916c-0800200c9a66")), QByteArray(10, '\0'));
    }
    void ftmsStroke(uint16_t count) { updatePM5StrokeCount(count, PM5StrokeSource::Ftms); }
    void advanceDistance(double km) { Distance += km; }
    void setHardwareDistance(double km) { Distance = km; }
};
uint32_t decodeDistance(const QByteArray &field) {
    return static_cast<uint8_t>(field.at(0)) |
           (static_cast<uint32_t>(static_cast<uint8_t>(field.at(1))) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(field.at(2))) << 16);
}
}

TEST(RowerWorkoutCounters, ReplaysIssue5933AcrossTwoClasses) {
    ReplayRower device;
    virtualrower::FtmsDistance distance;
    // CE060036 notifications from the attached #5933 log, 23 Nov 2026.
    device.concept2Stroke(QByteArray::fromHex("7d b3 02 48 00 24 02 b4 02 00 00 00 46 16 00")); // 20:00:06, 692
    device.concept2Stroke(QByteArray::fromHex("8c b4 02 49 00 26 02 b5 02 00 00 00 47 16 00")); // 20:00:08, 693
    EXPECT_DOUBLE_EQ(693, device.currentStrokesCount().value());
    device.advanceDistance(5.62404); // 20:00:09
    const auto previous = decodeDistance(distance.field(device));
    EXPECT_EQ(5624u, previous);

    device.clearStats(); // start of next QZ workout
    EXPECT_DOUBLE_EQ(0, device.currentStrokesCount().value());
    EXPECT_DOUBLE_EQ(0, device.odometer());
    EXPECT_EQ(previous, decodeDistance(distance.field(device)));

    device.concept2Stroke(QByteArray::fromHex("5a b7 02 17 00 7b 01 b6 02 00 00 00 30 16 00")); // 20:02:01, 694
    EXPECT_DOUBLE_EQ(1, device.currentStrokesCount().value());
    device.advanceDistance(0.00500791); // 20:02:01
    EXPECT_EQ(5629u, decodeDistance(distance.field(device)));

    const auto packet = QByteArray::fromHex("5c be 02 22 00 9f 01 bb 02 00 00 00 39 16 00"); // 20:02:18, 699
    device.concept2Stroke(packet);
    device.concept2Stroke(packet); // duplicate notification
    EXPECT_DOUBLE_EQ(6, device.currentStrokesCount().value());
    device.concept2Stroke(QByteArray::fromHex("50 2d 03 3e 00 00 02 23 03 00 00 00 2a 2a 00")); // 20:07:02, 803
    EXPECT_DOUBLE_EQ(110, device.currentStrokesCount().value());
    device.advanceDistance(0.900035 - 0.00500791);
    EXPECT_NEAR(0.900035, device.odometer(), 1e-8);
    EXPECT_EQ(6524u, decodeDistance(distance.field(device)));
}

TEST(RowerWorkoutCounters, HandlesHardwareResetAndFullDistanceField) {
    ReplayRower device;
    virtualrower::FtmsDistance distance;
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 64 00"));
    device.clearStats();
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 00 00"));
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 01 00"));
    EXPECT_DOUBLE_EQ(1, device.currentStrokesCount().value());
    device.advanceDistance(70.001);
    EXPECT_EQ(70001u, decodeDistance(distance.field(device)));
}

TEST(RowerWorkoutCounters, CountsConcept2StrokesBeforeRowStateAndIgnoresSecondSource) {
    ReplayRower device;
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 64 00"));
    device.clearStats();
    device.concept2Idle();
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 65 00"));
    device.ftmsStroke(101);
    EXPECT_DOUBLE_EQ(1, device.currentStrokesCount().value());
}

TEST(RowerWorkoutCounters, NormalizesFtmsWhenItIsTheFirstPm5StrokeSource) {
    ReplayRower device;
    device.ftmsStroke(100);
    device.clearStats();
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 66 00"));
    device.ftmsStroke(101);
    EXPECT_DOUBLE_EQ(1, device.currentStrokesCount().value());
}

TEST(RowerWorkoutCounters, KeepsVirtualDistanceAcrossHardwareResetAndRebasesOnConnect) {
    ReplayRower device;
    virtualrower::FtmsDistance distance;
    device.setHardwareDistance(5.625);
    EXPECT_EQ(5625u, decodeDistance(distance.field(device)));
    device.clearStats();
    EXPECT_EQ(5625u, decodeDistance(distance.field(device)));
    device.setHardwareDistance(0);
    EXPECT_EQ(5625u, decodeDistance(distance.field(device)));
    device.setHardwareDistance(0.125);
    EXPECT_EQ(5750u, decodeDistance(distance.field(device)));

    device.clearStats();
    distance = virtualrower::FtmsDistance{};
    EXPECT_EQ(0u, decodeDistance(distance.field(device)));
    device.setHardwareDistance(0.375);
    EXPECT_EQ(250u, decodeDistance(distance.field(device)));
}


// Issue #5933, 25 Nov: virtual FTMS frames at 07:04:57 and 07:04:58
// carried 518 then 0 strokes, while distance stayed at 4196 metres.
TEST(RowerWorkoutCounters, KeepsVirtualStrokesAcrossConsecutivePelotonClasses) {
    ReplayRower device;
    virtualrower::FtmsStrokeCount strokes;
    virtualrower::FtmsDistance distance;
    const auto readStrokes = [&]() {
        return strokes.field(device.currentStrokesCount(), 0);
    };

    // Recorded CE060036 frame at 06:41:22, physical counter 518.
    device.concept2Stroke(QByteArray::fromHex("08 08 02 2c 00 c3 01 06 02 00 00 00 ee 14 00"));
    device.advanceDistance(4.19601);
    EXPECT_EQ(QByteArray::fromHex("06 02"), readStrokes());
    EXPECT_EQ(QByteArray::fromHex("64 10 00"), distance.field(device));

    device.clearStats();
    EXPECT_DOUBLE_EQ(0, device.currentStrokesCount().value());
    EXPECT_DOUBLE_EQ(0, device.odometer());
    EXPECT_EQ(QByteArray::fromHex("06 02"), readStrokes());
    EXPECT_EQ(QByteArray::fromHex("64 10 00"), distance.field(device));

    // Recorded CE060036 frame at 07:05:04, physical counter 520.
    device.concept2Stroke(QByteArray::fromHex("2b 0c 02 28 00 b7 01 08 02 00 00 00 c8 14 00"));
    EXPECT_DOUBLE_EQ(2, device.currentStrokesCount().value());
    EXPECT_EQ(QByteArray::fromHex("08 02"), readStrokes());

    // Hardware resets are independent of QZ workout resets.
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 00 00"));
    EXPECT_EQ(QByteArray::fromHex("08 02"), readStrokes());
    device.concept2Stroke(QByteArray::fromHex("00 00 00 00 00 00 00 01 00"));
    EXPECT_EQ(QByteArray::fromHex("09 02"), readStrokes());

    // New FTMS connection starts from the current workout count.
    strokes = virtualrower::FtmsStrokeCount{};
    EXPECT_EQ(QByteArray::fromHex("03 00"), readStrokes());
}

// QZ was closed during a workout and it is continued: Start comes before the first packet of the PM5
TEST(RowerWorkoutCounters, ContinuedWorkoutTellsAKeptStrokeCountFromAResetOne) {
    ReplayRower interrupted;
    interrupted.ftmsStroke(500);
    const auto state = interrupted.workoutState();

    ReplayRower kept;
    kept.resumeWorkout(state, kept.workoutCounters());
    kept.holdResumedWorkout(state);
    kept.ftmsStroke(510);
    EXPECT_DOUBLE_EQ(500, kept.currentStrokesCount().value());
    kept.ftmsStroke(512);
    EXPECT_DOUBLE_EQ(502, kept.currentStrokesCount().value());

    ReplayRower reset;
    reset.resumeWorkout(state, reset.workoutCounters());
    reset.holdResumedWorkout(state);
    reset.ftmsStroke(1);
    EXPECT_DOUBLE_EQ(501, reset.currentStrokesCount().value());
    reset.ftmsStroke(3);
    EXPECT_DOUBLE_EQ(503, reset.currentStrokesCount().value());

    // a zero before the count it kept
    ReplayRower zeroFirst;
    zeroFirst.resumeWorkout(state, zeroFirst.workoutCounters());
    zeroFirst.holdResumedWorkout(state);
    zeroFirst.ftmsStroke(0);
    zeroFirst.ftmsStroke(510);
    EXPECT_DOUBLE_EQ(500, zeroFirst.currentStrokesCount().value());

    // Two pieces before the interruption: the PM5 counted 100 in the second one, QZ 400 in both
    ReplayRower pieces;
    pieces.ftmsStroke(300);
    pieces.ftmsStroke(0);
    pieces.ftmsStroke(100);
    const auto stateOfPieces = pieces.workoutState();
    ReplayRower secondPiece;
    secondPiece.resumeWorkout(stateOfPieces, secondPiece.workoutCounters());
    secondPiece.holdResumedWorkout(stateOfPieces);
    secondPiece.ftmsStroke(105);
    EXPECT_DOUBLE_EQ(400, secondPiece.currentStrokesCount().value());
    secondPiece.ftmsStroke(107);
    EXPECT_DOUBLE_EQ(402, secondPiece.currentStrokesCount().value());
}

TEST(RowerWorkoutCounters, RetainsEstimatedStrokesWithoutHardwareCounter) {
    virtualrower::FtmsStrokeCount strokes;
    metric unavailable;
    EXPECT_EQ(QByteArray::fromHex("00 00"), strokes.field(unavailable, 0));
    EXPECT_EQ(QByteArray::fromHex("0c 00"), strokes.field(unavailable, 12));
}

TEST(RowerWorkoutCounters, KeepsVirtualStrokeCountWhenRawHardwareCounterResets) {
    virtualrower::FtmsStrokeCount strokes;
    metric hardware;
    hardware = 518;
    EXPECT_EQ(QByteArray::fromHex("06 02"), strokes.field(hardware, 0));
    hardware = 0;
    EXPECT_EQ(QByteArray::fromHex("06 02"), strokes.field(hardware, 0));
    hardware = 1;
    EXPECT_EQ(QByteArray::fromHex("07 02"), strokes.field(hardware, 0));
}


TEST(RowerHeartRatePower, InterpolatesCalibrationAndHandlesReversedPoints) {
    EXPECT_EQ(110u, rower::calculateWattsFromHeartRate(109, 24, 10, 109, 110, 155, 230));
    EXPECT_EQ(230u, rower::calculateWattsFromHeartRate(155, 24, 10, 109, 110, 155, 230));
    EXPECT_EQ(170u, rower::calculateWattsFromHeartRate(132, 24, 10, 109, 110, 155, 230));
    EXPECT_EQ(170u, rower::calculateWattsFromHeartRate(132, 24, 10, 155, 230, 109, 110));
}

TEST(RowerHeartRatePower, MissingHeartRateOrMotionProducesZero) {
    EXPECT_EQ(0u, rower::calculateWattsFromHeartRate(0, 24, 10, 109, 110, 155, 230));
    EXPECT_EQ(0u, rower::calculateWattsFromHeartRate(132, 0, 10, 109, 110, 155, 230));
    EXPECT_EQ(0u, rower::calculateWattsFromHeartRate(132, 24, 0, 109, 110, 155, 230));
}

TEST(RowerHeartRatePower, RejectsInvalidCalibrationAndClampsExtrapolation) {
    EXPECT_EQ(0u, rower::calculateWattsFromHeartRate(132, 24, 10, 109, 110, 109, 230));
    EXPECT_EQ(0u, rower::calculateWattsFromHeartRate(132, 24, 10, 109, -110, 155, 230));
    EXPECT_EQ(0u, rower::calculateWattsFromHeartRate(40, 24, 10, 109, 110, 155, 230));
    EXPECT_EQ(2000u, rower::calculateWattsFromHeartRate(200, 24, 10, 109, 110, 110, 230));
}

TEST(RowerInstantPace, CorrectsMerachCrydnReportedHalfPace) {
    // Recorded MRK-CRYDN-33A8 FTMS packet at 22:11:24, 27 Nov.
    const double pace = ReplayRower::correctedInstantPace(QStringLiteral("MRK-CRYDN-33A8"), 85);
    EXPECT_DOUBLE_EQ(170.0, pace);
    EXPECT_NEAR(10.588235, 1800.0 / pace, 0.000001);
    EXPECT_DOUBLE_EQ(180.0, ReplayRower::correctedInstantPace(QStringLiteral("mrk-crydn-test"), 90));
}

TEST(RowerInstantPace, PreservesOtherModelsAndInvalidSentinels) {
    EXPECT_DOUBLE_EQ(85.0, ReplayRower::correctedInstantPace(QStringLiteral("MRK-R26-33A8"), 85));
    EXPECT_DOUBLE_EQ(85.0, ReplayRower::correctedInstantPace(QStringLiteral("PM5 12345"), 85));
    EXPECT_DOUBLE_EQ(85.0, ReplayRower::correctedInstantPace(QStringLiteral("OTHER"), 85));
    EXPECT_DOUBLE_EQ(0.0, ReplayRower::correctedInstantPace(QStringLiteral("MRK-CRYDN-33A8"), 0));
    EXPECT_DOUBLE_EQ(65535.0, ReplayRower::correctedInstantPace(QStringLiteral("MRK-CRYDN-33A8"), 65535));
}

TEST(RowerPowerToSpeed, InvertsConcept2PaceAndRespondsToPower) {
    EXPECT_NEAR(15.0, rower::calculateSpeedFromPower(rower::calculateWattsFromPace(120.0)), 1e-9);
    EXPECT_NEAR(3.6 * std::cbrt(139.0 / 2.8), rower::calculateSpeedFromPower(139), 1e-9);
    EXPECT_GT(rower::calculateSpeedFromPower(196), rower::calculateSpeedFromPower(139));
    EXPECT_DOUBLE_EQ(0.0, rower::calculateSpeedFromPower(0));
    EXPECT_DOUBLE_EQ(0.0, rower::calculateSpeedFromPower(-1));
}


// The actual FTMS notification callback delegates to parseFtmsData. Replay its
// byte stream without a Bluetooth controller, at deterministic timestamps.
class RowerFtmsPowerReplay : public ftmsrower {
public:
    explicit RowerFtmsPowerReplay(const QString &name = QStringLiteral("GENERIC"), bool pm5 = false)
        : ftmsrower(true, true) {
        bluetoothDevice = QBluetoothDeviceInfo(QBluetoothUuid(QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002")), name, 0);
        PM5 = pm5;
        lastStroke = base;
        lastRefreshCharacteristicChanged = base;
    }

    void frame(int t, int stroke, int spm, int meters, int pace, int power, int hr,
               bool nativePower = true) {
        QByteArray packet;
        const uint16_t flags = 0x020c | (nativePower ? 0x0020 : 0);
        packet.append(char(flags));
        packet.append(char(flags >> 8));
        packet.append(char(spm * 2));
        append16(packet, stroke);
        append16(packet, meters);
        packet.append(char(meters >> 16));
        append16(packet, pace);
        if (nativePower)
            append16(packet, power);
        packet.append(char(hr));
        parseFtmsData(packet, base.addMSecs(t));
    }

    void partial(int t, int power, int hr) {
        QByteArray packet = QByteArray::fromHex("2102");
        append16(packet, power);
        packet.append(char(hr));
        parseFtmsData(packet, base.addMSecs(t));
    }

    void idlePm5() { pm5RowStateReceived = true; pm5RowState = 0; }
    double measuredPower() { return m_watt.value(); }
private:
    static void append16(QByteArray &packet, int value) {
        packet.append(char(value));
        packet.append(char(value >> 8));
    }
    const QDateTime base = QDateTime::currentDateTime();
};

class RowerFtmsPowerOptions : public ::testing::Test {
protected:
    TestSettings settings{QStringLiteral("Roberto Viola"), QStringLiteral("QDomyos-Zwift FTMS rower power tests")};
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::power_hr_hr1, 100);
        settings.qsettings.setValue(QZSettings::power_hr_pwr1, 100);
        settings.qsettings.setValue(QZSettings::power_hr_hr2, 150);
        settings.qsettings.setValue(QZSettings::power_hr_pwr2, 200);
        settings.qsettings.setValue(QZSettings::heart_ignore_builtin, false);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
    }
    void TearDown() override { settings.deactivate(); }
    void options(bool hr, bool speed) {
        settings.qsettings.setValue(QZSettings::rower_power_from_hr, hr);
        settings.qsettings.setValue(QZSettings::speed_power_based, speed);
    }
};

TEST_F(RowerFtmsPowerOptions, FourOptionCombinationsPreservePowerAndDistanceSources) {
    for (bool hr : {false, true}) {
        for (bool speed : {false, true}) {
            options(hr, speed);
            RowerFtmsPowerReplay r;
            r.frame(1000, 1, 24, 100, 180, 90, 125);
            r.frame(2000, 2, 24, 200, 180, 90, 125);
            const double watts = hr ? 150.0 : 90.0;
            const double kmh = speed ? rower::calculateSpeedFromPower(watts) : 10.0;
            EXPECT_DOUBLE_EQ(watts, r.measuredPower());
            EXPECT_NEAR(kmh, r.currentSpeed().value(), 1e-8);
            EXPECT_NEAR(speed ? kmh / 3600.0 : .2, r.odometer(), 1e-8);
        }
    }
}

TEST_F(RowerFtmsPowerOptions, CorrectsMerachPaceAndFallbackWithoutChangingOtherModels) {
    options(false, false);
    RowerFtmsPowerReplay mrk(QStringLiteral("MRK-CRYDN-33A8")), other;
    mrk.frame(1000, 1, 24, 120, 85, 0, 125, false);
    other.frame(1000, 1, 24, 120, 85, 0, 125, false);
    EXPECT_NEAR(1800.0 / 170.0, mrk.currentSpeed().value(), 1e-8);
    EXPECT_NEAR(1800.0 / 85.0, other.currentSpeed().value(), 1e-8);
    EXPECT_DOUBLE_EQ(qRound(rower::calculateWattsFromPace(170)), mrk.measuredPower());
    EXPECT_DOUBLE_EQ(qRound(rower::calculateWattsFromPace(85)), other.measuredPower());
    EXPECT_NEAR(.12, mrk.odometer(), 1e-8);
    options(false, true);
    RowerFtmsPowerReplay fallback(QStringLiteral("MRK-CRYDN-33A8"));
    fallback.frame(1000, 1, 24, 120, 85, 0, 125, false);
    EXPECT_NEAR(rower::calculateSpeedFromPower(qRound(rower::calculateWattsFromPace(170))), fallback.currentSpeed().value(), 1e-8);
}

TEST_F(RowerFtmsPowerOptions, SelectedExternalPowerIsNotOverwrittenByOptIn) {
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("External meter"));
    for (bool hr : {false, true}) {
        for (bool speed : {false, true}) {
            if (!hr && !speed)
                continue; // legacy behavior intentionally unchanged
            options(hr, speed);
            RowerFtmsPowerReplay r;
            r.powerSensor(210);
            r.frame(1000, 1, 24, 100, 180, 90, 125);
            EXPECT_DOUBLE_EQ(210, r.measuredPower());
            EXPECT_NEAR(speed ? rower::calculateSpeedFromPower(210) : 10.0, r.currentSpeed().value(), 1e-8);
        }
    }
}

TEST_F(RowerFtmsPowerOptions, Pm5RetainsNativeDataAndIdleGate) {
    options(true, true);
    RowerFtmsPowerReplay pm5(QStringLiteral("PM5 12345"), true);
    pm5.frame(1000, 1, 24, 100, 180, 90, 125);
    EXPECT_DOUBLE_EQ(90, pm5.measuredPower());
    EXPECT_DOUBLE_EQ(10, pm5.currentSpeed().value());
    EXPECT_NEAR(.1, pm5.odometer(), 1e-8);
    pm5.idlePm5();
    pm5.frame(2000, 2, 24, 200, 180, 90, 125);
    EXPECT_DOUBLE_EQ(0, pm5.measuredPower());
    EXPECT_DOUBLE_EQ(0, pm5.currentSpeed().value());
    EXPECT_NEAR(.1, pm5.odometer(), 1e-8);
}

TEST_F(RowerFtmsPowerOptions, DerivedDistanceIgnoresGapsResetStopAndBackwardClock) {
    options(true, true);
    RowerFtmsPowerReplay r;
    r.frame(1000, 1, 24, 100, 180, 90, 125);
    EXPECT_DOUBLE_EQ(0, r.odometer()); // first packet is baseline
    r.frame(2000, 2, 24, 200, 180, 90, 125);
    const double step = rower::calculateSpeedFromPower(150) / 3600.0;
    EXPECT_NEAR(step, r.odometer(), 1e-8);
    r.partial(10000, 90, 125); // stale cadence is not active rowing
    EXPECT_DOUBLE_EQ(0, r.currentSpeed().value());
    EXPECT_NEAR(step, r.odometer(), 1e-8);
    r.frame(11000, 3, 24, 400, 180, 90, 125);
    r.frame(12000, 4, 24, 500, 180, 90, 125);
    EXPECT_GT(r.odometer(), step);
    r.clearStats();
    r.frame(13000, 5, 24, 600, 180, 90, 125);
    EXPECT_DOUBLE_EQ(0, r.odometer());
    r.frame(14000, 6, 24, 700, 180, 90, 125);
    EXPECT_NEAR(step, r.odometer(), 1e-8);
    r.frame(13500, 7, 24, 800, 180, 90, 125);
    EXPECT_NEAR(step, r.odometer(), 1e-8);
    r.frame(15000, 7, 0, 800, 0, 0, 125);
    EXPECT_DOUBLE_EQ(0, r.currentSpeed().value());
    EXPECT_NEAR(step, r.odometer(), 1e-8);
    r.frame(16000, 8, 24, 900, 180, 90, 0);
    EXPECT_DOUBLE_EQ(0, r.measuredPower());
    EXPECT_NEAR(step, r.odometer(), 1e-8);
}

TEST_F(RowerFtmsPowerOptions, InvalidNativePowerDoesNotGenerateDerivedSpeed) {
    options(false, true);
    RowerFtmsPowerReplay r;
    r.frame(1000, 1, 24, 100, 180, 90, 125);
    r.frame(2000, 2, 24, 200, 180, 0xffff, 125);
    EXPECT_DOUBLE_EQ(0, r.currentSpeed().value());
    EXPECT_DOUBLE_EQ(0, r.odometer());
}
