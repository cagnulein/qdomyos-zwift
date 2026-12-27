#include <gtest/gtest.h>
#include "devices/ftmsrower/ftmsrower.h"
#include "virtualdevices/virtualrower.h"

namespace {
class ReplayRower : public ftmsrower {
public:
    ReplayRower() : ftmsrower(true, true) {}
    void concept2Stroke(const QByteArray &packet) {
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060036-43e5-11e4-916c-0800200c9a66")), packet);
    }
    void concept2Idle() {
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060031-43e5-11e4-916c-0800200c9a66")), QByteArray(10, '\0'));
    }
    void ftmsStroke(uint16_t count) { updatePM5StrokeCount(count, PM5StrokeSource::Ftms); }
    void advanceDistance(double km) { Distance += km; }
    void setHardwareDistance(double km) { Distance = km; }
    void strokeLengthSample(double count, double km, bool countPresent = true,
                            bool active = true, bool nativeDriveLength = false) {
        StrokesCount = count;
        Distance = km;
        updateStrokeLengthEstimate(countPresent, active, nativeDriveLength);
    }
    void concept2DriveLength(uint8_t cm) {
        QByteArray packet(7, '\0');
        packet[6] = static_cast<char>(cm);
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060035-43e5-11e4-916c-0800200c9a66")), packet);
    }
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

TEST(FtmsStrokeLength, EstimatesDistancePerStrokeFromCounterDeltas) {
    ReplayRower device;
    device.strokeLengthSample(10, 0.027);
    EXPECT_DOUBLE_EQ(0, device.currentStrokesLength().value());
    device.strokeLengthSample(14, 0.037);
    EXPECT_NEAR(2.5, device.currentStrokesLength().value(), 1e-9);
    EXPECT_NEAR(2.5, device.currentStrokesLength().average(), 1e-9);

    device.strokeLengthSample(14, 0.037); // duplicate
    device.strokeLengthSample(15, 0.041);
    EXPECT_NEAR(4.0, device.currentStrokesLength().value(), 1e-9);
    EXPECT_NEAR(3.25, device.currentStrokesLength().average(), 1e-9);
    EXPECT_NEAR(4.0, device.currentStrokesLength().max(), 1e-9);
}

TEST(FtmsStrokeLength, HandlesSplitNotificationsWithoutCountingDuplicates) {
    ReplayRower device;
    device.strokeLengthSample(0, 0.025, false); // distance-only before first count
    device.strokeLengthSample(10, 0.025);
    device.strokeLengthSample(11, 0.025); // count first
    EXPECT_DOUBLE_EQ(0, device.currentStrokesLength().value());
    device.strokeLengthSample(11, 0.028, false);
    EXPECT_NEAR(3.0, device.currentStrokesLength().value(), 1e-9);
    device.strokeLengthSample(11, 0.031, false); // distance first
    device.strokeLengthSample(12, 0.031);
    EXPECT_NEAR(3.0, device.currentStrokesLength().value(), 1e-9);
}

TEST(FtmsStrokeLength, RebaselinesOnCounterAndDistanceResets) {
    FtmsStrokeLengthEstimator estimator;
    estimator.observe(true, 100, 1.0, true);
    EXPECT_NEAR(3.0, estimator.observe(true, 101, 1.003, true).metres, 1e-9);
    EXPECT_DOUBLE_EQ(0, estimator.observe(true, 0, 1.004, true).metres);
    EXPECT_NEAR(2.0, estimator.observe(true, 1, 1.006, true).metres, 1e-9);
    EXPECT_DOUBLE_EQ(0, estimator.observe(true, 2, 0.0, true).metres);
    EXPECT_NEAR(4.0, estimator.observe(true, 3, 0.004, true).metres, 1e-9);
}

TEST(FtmsStrokeLength, ExcludesIdlePauseAndNewWorkout) {
    ReplayRower device;
    device.strokeLengthSample(1, 0.003);
    device.strokeLengthSample(2, 0.006);
    device.strokeLengthSample(2, 0.006, true, false);
    EXPECT_DOUBLE_EQ(0, device.currentStrokesLength().value());
    device.setPaused(true);
    device.strokeLengthSample(20, 0.060);
    device.setPaused(false);
    device.strokeLengthSample(21, 0.063);
    EXPECT_DOUBLE_EQ(0, device.currentStrokesLength().value());
    device.strokeLengthSample(22, 0.065);
    EXPECT_NEAR(2.0, device.currentStrokesLength().value(), 1e-9);
    device.clearStats();
    EXPECT_DOUBLE_EQ(0, device.currentStrokesLength().value());
    EXPECT_DOUBLE_EQ(0, device.currentStrokesLength().average());
}

TEST(FtmsStrokeLength, RejectsInvalidAndZeroDeltaSamples) {
    FtmsStrokeLengthEstimator estimator;
    EXPECT_DOUBLE_EQ(0, estimator.observe(true, 0, 0.0, true).metres);
    EXPECT_FALSE(estimator.observe(true, 0, 0.0, true).updated);
    EXPECT_DOUBLE_EQ(0, estimator.observe(true, 1, std::nan(""), true).metres);
    EXPECT_DOUBLE_EQ(0, estimator.observe(true, 2, 0.006, true).metres);
    EXPECT_NEAR(3.0, estimator.observe(true, 3, 0.009, true).metres, 1e-9);
    estimator.reset(); // reconnect / stale telemetry
    EXPECT_DOUBLE_EQ(0, estimator.observe(true, 50, 0.20, true).metres);
}

TEST(FtmsStrokeLength, PreservesConcept2PhysicalDriveLength) {
    ReplayRower device;
    device.concept2DriveLength(120);
    EXPECT_NEAR(1.2, device.currentStrokesLength().value(), 1e-9);
    device.strokeLengthSample(10, 0.024, true, true, true);
    device.strokeLengthSample(11, 0.030, true, true, true);
    EXPECT_NEAR(1.2, device.currentStrokesLength().value(), 1e-9);
    EXPECT_NEAR(1.2, device.currentStrokesLength().average(), 1e-9);
}
