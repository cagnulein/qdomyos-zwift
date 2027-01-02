#include <gtest/gtest.h>
#include <QSettings>
#include "qzsettings.h"
#include "devices/ftmsrower/ftmsrower.h"
#include "virtualdevices/virtualrower.h"

namespace {
class ReplayRower : public ftmsrower {
public:
    using ftmsrower::acceptsDiscoveryService;
    ReplayRower() : ftmsrower(true, true) {}
    void concept2Stroke(const QByteArray &packet) {
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060036-43e5-11e4-916c-0800200c9a66")), packet);
    }
    void concept2Idle() {
        parseConcept2Data(QBluetoothUuid(QStringLiteral("ce060031-43e5-11e4-916c-0800200c9a66")), QByteArray(10, '\0'));
    }
    void ftmsStroke(uint16_t count) { updatePM5StrokeCount(count, PM5StrokeSource::Ftms); }
    void advanceDistance(double km) { Distance += km; }
    void speedSample(double kmh, const QDateTime &now) {
        Speed = kmh;
        updateCalibratedDistance(now);
    }
    void setHardwareDistance(double km) { Distance = km; }
};
uint32_t decodeDistance(const QByteArray &field) {
    return static_cast<uint8_t>(field.at(0)) |
           (static_cast<uint32_t>(static_cast<uint8_t>(field.at(1))) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(field.at(2))) << 16);
}
}

TEST(RowerWorkoutCounters, ReplaysFtmsOnlyDescriptorConfirmations) {
    // Sanitized capture in confirmation order. Handle 52 is the
    // rower data CCCD. Failed writes never call descriptorWritten.
    struct Event { const char *service; int handle; bool success; };
    const Event events[] = {
        {"00001801-0000-1000-8000-00805f9b34fb", 7, true},
        {"00001816-0000-1000-8000-00805f9b34fb", 62, false},
        {"00001816-0000-1000-8000-00805f9b34fb", 67, false},
        {"00001818-0000-1000-8000-00805f9b34fb", 71, true},
        {"00001818-0000-1000-8000-00805f9b34fb", 78, true},
        {"00001826-0000-1000-8000-00805f9b34fb", 49, true},
        {"00001826-0000-1000-8000-00805f9b34fb", 52, true},
        {"00001826-0000-1000-8000-00805f9b34fb", 55, true},
        {"00001826-0000-1000-8000-00805f9b34fb", 58, true},
        {"0000fff0-0000-1000-8000-00805f9b34fb", 13, true},
        {"f000ffc0-0451-4000-b000-000000000000", 36, true},
        {"f000ffc0-0451-4000-b000-000000000000", 40, true},
    };
    ReplayRower device;
    auto replay = [&](const QString &name, int expectedWrites, int expectedPending) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QUuid(), name, 0);
        int writes = 0, pending = 0;
        bool rowData = false;
        for (const auto &event : events) {
            if (!device.acceptsDiscoveryService(QBluetoothUuid(QString::fromLatin1(event.service))))
                continue;
            ++writes;
            if (!event.success)
                ++pending;
            if (event.handle == 52 && event.success)
                rowData = true;
        }
        EXPECT_TRUE(rowData);
        EXPECT_EQ(expectedWrites, writes);
        EXPECT_EQ(expectedPending, pending);
    };
    replay(QStringLiteral("XCX-000055"), 4, 0);
    replay(QStringLiteral("xcx-123"), 4, 0);
    replay(QStringLiteral("XCX"), 12, 2);
    replay(QStringLiteral("OTHER-XCX-"), 12, 2);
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

namespace {
class CalibratedRowerDistanceTest : public testing::Test {
protected:
    QSettings settings;
    QVariant oldEnabled, oldGain, oldOffset;
    void SetUp() override {
        oldEnabled = settings.value(QZSettings::ftms_rower_calibrated_distance);
        oldGain = settings.value(QZSettings::speed_gain);
        oldOffset = settings.value(QZSettings::speed_offset);
        settings.setValue(QZSettings::ftms_rower_calibrated_distance, true);
        settings.setValue(QZSettings::speed_gain, 1.5);
        settings.setValue(QZSettings::speed_offset, 1.0);
    }
    void restore(const QString &key, const QVariant &old) {
        if (old.isValid()) settings.setValue(key, old);
        else settings.remove(key);
    }
    void TearDown() override {
        restore(QZSettings::ftms_rower_calibrated_distance, oldEnabled);
        restore(QZSettings::speed_gain, oldGain);
        restore(QZSettings::speed_offset, oldOffset);
    }
};
}

TEST_F(CalibratedRowerDistanceTest, IntegratesCalibratedSpeedOnce) {
    ReplayRower rower;
    const auto t = QDateTime::fromMSecsSinceEpoch(100000);
    rower.speedSample(10, t); // 16 km/h after gain and offset
    EXPECT_DOUBLE_EQ(0, rower.odometer());
    rower.speedSample(10, t.addMSecs(1000));
    rower.speedSample(10, t.addMSecs(1000)); // duplicate timestamp
    EXPECT_NEAR(16.0 / 3600.0, rower.odometer(), 1e-9);
    rower.speedSample(0, t.addMSecs(2000));
    rower.speedSample(0, t.addMSecs(3000));
    EXPECT_NEAR(32.0 / 3600.0, rower.odometer(), 1e-9);
}

TEST_F(CalibratedRowerDistanceTest, SkipsPauseResetAndLongGaps) {
    ReplayRower rower;
    const auto t = QDateTime::fromMSecsSinceEpoch(100000);
    rower.speedSample(10, t);
    rower.speedSample(10, t.addMSecs(10000));
    EXPECT_DOUBLE_EQ(0, rower.odometer());
    rower.setPaused(true);
    rower.speedSample(10, t.addMSecs(11000));
    rower.setPaused(false);
    rower.speedSample(10, t.addMSecs(12000));
    EXPECT_DOUBLE_EQ(0, rower.odometer());
    rower.speedSample(10, t.addMSecs(13000));
    EXPECT_NEAR(16.0 / 3600.0, rower.odometer(), 1e-9);
    rower.clearStats();
    rower.speedSample(10, t.addMSecs(14000));
    EXPECT_DOUBLE_EQ(0, rower.odometer());
}

TEST_F(CalibratedRowerDistanceTest, DisabledLeavesExistingDistanceUntouched) {
    settings.remove(QZSettings::ftms_rower_calibrated_distance);
    ReplayRower rower;
    EXPECT_FALSE(rower.usesCalibratedDistance());
    rower.setHardwareDistance(0.790);
    const auto t = QDateTime::fromMSecsSinceEpoch(100000);
    rower.speedSample(10, t);
    rower.speedSample(10, t.addMSecs(1000));
    EXPECT_DOUBLE_EQ(0.790, rower.odometer());
}
