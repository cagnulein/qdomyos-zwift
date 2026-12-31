#include <gtest/gtest.h>

#include <QBluetoothUuid>
#include <QBluetoothAddress>
#include <QByteArray>
#include <QDateTime>
#include <QFile>
#include <vector>

#include "Tools/testsettings.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "qzsettings.h"

// Regression tests for the heart rate sources of horizontreadmill (FTMS treadmills, and many other devices that
// use this driver). The treadmill sends its heart rate in 0x2ACD, 0x2AD2 or 0x2ACE, and the RSC packets (0x2A53)
// that come in between have no heart rate. A packet without a heart rate must not replace a recent treadmill value
// with the external one (a watch, or 0 when there is no watch).
//
// The external sources are read in bluetoothdevice::update_hr_from_external(), through JNI (Wear OS, Garmin on
// Android) or HealthKit (Apple Watch, Garmin on iOS), which are not built on Linux. The test treadmill below stands
// in for them at that boundary and mirrors what each one does with Heart and with the HealthKit source tracking.
// ANT+ heart rate is read inside the packet branches under Q_OS_ANDROID only, so it is not covered here.

class HorizonTreadmillHeartRateTestAccess {
  public:
    static void feed(horizontreadmill &device, quint16 uuid, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid(uuid), packet);
    }
    // Moves the last treadmill heart rate back in time, instead of waiting for the 3 s window to expire.
    static void ageDeviceHeart(horizontreadmill &device, qint64 ms) { device.lastDeviceHeartMs -= ms; }
};

class Horizon74ControlTestAccess {
  public:
    static void setName(horizontreadmill &device, const QString &name) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:44:55:66")), name, 0);
    }
    static quint16 encodeSpeed(const horizontreadmill &device, double speedKmh) {
        return device.proprietarySpeedCommandValue(speedKmh);
    }
    static void finishStop(horizontreadmill &device) { device.requestStop = -1; }
    static bool stopped(const horizontreadmill &device) { return device.horizon74AutomaticStopped; }
    static bool inclinationReported(const horizontreadmill &device) { return device.horizon74InclinationReported; }
    static bool sendIncline(horizontreadmill &device, double target) { return device.shouldSendInclination(target); }
    static bool allowPreamble(const horizontreadmill &device) { return device.allowFtmsStartPreamble(); }
    static quint64 generation(const horizontreadmill &device) { return device.horizon74StopGeneration; }
    static bool continueWrite(const horizontreadmill &device, bool guarded, quint64 generation) {
        return device.continueFtmsWrite(guarded, generation);
    }
    static void syncStopped(horizontreadmill &device, bool stopped) { device.syncWorkoutStopState(stopped); }
    static void feed(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACD), packet);
    }
};

namespace {

enum class ExternalSource { WearOs, AppleWatch, Garmin };

class HeartRateTestTreadmill : public horizontreadmill {
  public:
    HeartRateTestTreadmill() : horizontreadmill(false, false) {}

    ExternalSource source = ExternalSource::WearOs;
    // What the external source reports now: on Android without a watch the Wear OS companion reports 0.
    int externalHeart = 0;
    unsigned externalReads = 0;
    unsigned externalKeeps = 0;
    unsigned watchWorkoutUpdates = 0;

    bool fromHealthKit() { return heartRateIsFromHealthKit(); }

  protected:
    // Mirrors bluetoothdevice::update_hr_from_external() for each platform source.
    void update_hr_from_external(bool updateHeart) override {
        if (!updateHeart)
            ++externalKeeps;
        switch (source) {
        case ExternalSource::Garmin:
            if (!updateHeart)
                return;
            ++externalReads;
            Heart = externalHeart;
            heartRateFromHealthKit = false;
            break;
        case ExternalSource::AppleWatch:
            // Calories, distance, speed... are sent to the watch on every call.
            ++watchWorkoutUpdates;
            if (updateHeart) {
                ++externalReads;
                Heart = externalHeart;
                heartRateFromHealthKit = externalHeart > 0;
                healthKitHeartUpdateSequence = Heart.updateSequence();
            }
            break;
        case ExternalSource::WearOs:
            if (updateHeart) {
                ++externalReads;
                Heart = externalHeart;
                heartRateFromHealthKit = false;
            }
            break;
        }
    }
};

constexpr quint16 TreadmillData = 0x2ACD;
constexpr quint16 CrossTrainerData = 0x2ACE;
constexpr quint16 RowerData = 0x2AD2;
constexpr quint16 RscMeasurement = 0x2A53;

// FTMS data with only the heart rate field ("more data" set: no instantaneous speed).
QByteArray heartPacket(quint16 uuid, uint8_t bpm) {
    switch (uuid) {
    case TreadmillData:
        return QByteArray::fromHex("0101") + QByteArray(1, char(bpm)); // heart rate: bit 8
    case RowerData:
        return QByteArray::fromHex("0102") + QByteArray(1, char(bpm)); // heart rate: bit 9
    case CrossTrainerData:
        return QByteArray::fromHex("010800") + QByteArray(1, char(bpm)); // heart rate: bit 11
    }
    return QByteArray();
}

// FTMS data without the heart rate field.
QByteArray noHeartPacket(quint16 uuid) {
    return uuid == CrossTrainerData ? QByteArray::fromHex("010000") : QByteArray::fromHex("0100");
}

// RSC: flags, speed 0, cadence 80, no heart rate.
QByteArray rscPacket() { return QByteArray::fromHex("00000050"); }

class HorizonTreadmillHeartRateTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("HorizonTreadmillHeartRate")};
    HeartRateTestTreadmill device;

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }

    void feed(quint16 uuid, const QByteArray &packet) { HorizonTreadmillHeartRateTestAccess::feed(device, uuid, packet); }
    void expire() { HorizonTreadmillHeartRateTestAccess::ageDeviceHeart(device, 3001); }
    double heart() { return device.currentHeart().value(); }
    void selectBelt(const QString &name) { settings.qsettings.setValue(QZSettings::heart_rate_belt_name, name); }

    // Replay the unmodified packets in recorded order. The oracle is the metrics
    // logged by QZ for those packets, not a second implementation of the parser.
    // Time-dependent totals are deliberately not asserted (this driver still
    // uses QDateTime); Kettler's console distance is independent of elapsed time.
    void replayTreadmillData(const QString &name, int expectedRows, bool directDistance) {
        settings.qsettings.setValue(QZSettings::treadmill_direct_distance, directDistance);
        settings.qsettings.setValue(QZSettings::treadmill_direct_distance_increment, false);
        settings.qsettings.setValue(QZSettings::horizon_treadmill_suspend_stats_pause, false);
        settings.qsettings.setValue(QZSettings::miles_unit, false);
        device.setPaused(false);

        QFile file(QStringLiteral(":/log-replay/") + name);
        ASSERT_TRUE(file.open(QIODevice::ReadOnly)) << qPrintable(name);
        ASSERT_EQ(file.readLine().trimmed(), QByteArray("ms,characteristic,packet,speed,inclination,distance"));
        int rows = 0;
        qint64 previousMs = -1;
        while (!file.atEnd()) {
            const QList<QByteArray> fields = file.readLine().trimmed().split(',');
            ASSERT_EQ(fields.size(), 6);
            bool timeOk = false;
            const qint64 ms = fields.at(0).toLongLong(&timeOk);
            ASSERT_TRUE(timeOk);
            ASSERT_GE(ms, previousMs);
            previousMs = ms;
            SCOPED_TRACE(::testing::Message() << qPrintable(name) << " row " << rows + 1 << " ms " << ms);
            ASSERT_EQ(fields.at(1), QByteArray("2acd"));
            const QByteArray packet = QByteArray::fromHex(fields.at(2));
            ASSERT_GE(packet.size(), 2);
            ASSERT_EQ(packet.toHex(), fields.at(2));
            feed(TreadmillData, packet);
            bool speedOk = false;
            const double expectedSpeed = fields.at(3).toDouble(&speedOk);
            ASSERT_TRUE(speedOk);
            EXPECT_NEAR(device.currentSpeed().value(), expectedSpeed, 0.0001);
            if (!fields.at(4).isEmpty()) {
                bool ok = false;
                const double expected = fields.at(4).toDouble(&ok);
                ASSERT_TRUE(ok);
                EXPECT_NEAR(device.currentInclination().value(), expected, 0.0001);
            }
            if (!fields.at(5).isEmpty()) {
                bool ok = false;
                const double expected = fields.at(5).toDouble(&ok);
                ASSERT_TRUE(ok);
                EXPECT_NEAR(device.odometer(), expected, 0.0001);
            }

            // Synthetic fault injection between successive genuine notifications:
            // dropping all bytes or all but the first must leave telemetry intact.
            const double speed = device.currentSpeed().value();
            const double incline = device.currentInclination().value();
            const double distance = device.odometer();
            for (const QByteArray &truncated : {QByteArray(), packet.left(1)}) {
                feed(TreadmillData, truncated);
                EXPECT_DOUBLE_EQ(device.currentSpeed().value(), speed);
                EXPECT_DOUBLE_EQ(device.currentInclination().value(), incline);
                EXPECT_DOUBLE_EQ(device.odometer(), distance);
            }
            ++rows;
        }
        EXPECT_EQ(rows, expectedRows);
    }
};

class HorizonTreadmillHeartRateCharacteristicTest : public HorizonTreadmillHeartRateTest,
                                                    public ::testing::WithParamInterface<quint16> {};

} // namespace

TEST_F(HorizonTreadmillHeartRateTest, HorizonProprietarySpeedUsesConfiguredUnits) {
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    QByteArray packet(71, char(0));
    packet[0] = char(0x55);
    packet[5] = char(0x12);
    packet[6] = char(61);
    // Recorded 7.4AT payload: 5000 and 10000 in the 0x12 speed field.
    packet[61] = char(0x88);
    packet[62] = char(0x13);
    settings.qsettings.setValue(QZSettings::sole_treadmill_miles, false);
    feed(0xFFF4, packet);
    EXPECT_NEAR(device.currentSpeed().value(), 5.0, 0.0001);
    packet[61] = char(0x10);
    packet[62] = char(0x27);
    feed(0xFFF4, packet);
    EXPECT_NEAR(device.currentSpeed().value(), 10.0, 0.0001);
    settings.qsettings.setValue(QZSettings::sole_treadmill_miles, true);
    feed(0xFFF4, packet);
    EXPECT_NEAR(device.currentSpeed().value(), 16.0934, 0.0001);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.8AT 1234"));
    settings.qsettings.setValue(QZSettings::sole_treadmill_miles, false);
    feed(0xFFF4, packet);
    EXPECT_NEAR(device.currentSpeed().value(), 16.0934, 0.0001);
}

TEST_F(HorizonTreadmillHeartRateTest, HorizonProprietaryMetricSpeedRequestsUseConsoleUnits) {
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, false);
    settings.qsettings.setValue(QZSettings::sole_treadmill_miles, false);
    // Five real requests from Roger's 1843 log. Before the fix they were encoded as 22, 16, 12, 9 and 6.
    for (bool displayMiles : {false, true}) {
        settings.qsettings.setValue(QZSettings::miles_unit, displayMiles);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 3.5), 35);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 2.5), 25);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 2.0), 20);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 1.5), 15);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 1.0), 10);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 0.0), 0);
    }
}

TEST_F(HorizonTreadmillHeartRateTest, HorizonProprietaryMilesSpeedRequestsPreserveLegacyEncoding) {
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    settings.qsettings.setValue(QZSettings::sole_treadmill_miles, true);
    for (bool displayMiles : {false, true}) {
        settings.qsettings.setValue(QZSettings::miles_unit, displayMiles);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 3.5), 22);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 2.5), 16);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 10.0), 62);
    }
    settings.qsettings.remove(QZSettings::sole_treadmill_miles);
    EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 3.5), 22);
    settings.qsettings.setValue(QZSettings::sole_treadmill_miles, false);
    for (const QString &name : {QStringLiteral("HORIZON 7.8AT 1234"), QStringLiteral("HORIZON 7.4ATX 1AB4"),
                                QStringLiteral("HORIZON 7.0AT 1234")}) {
        Horizon74ControlTestAccess::setName(device, name);
        EXPECT_EQ(Horizon74ControlTestAccess::encodeSpeed(device, 3.5), 22);
    }
}

TEST_F(HorizonTreadmillHeartRateTest, HorizonFtmsSpeedReadingIgnoresProprietaryUnits) {
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    for (bool protocolMiles : {false, true}) {
        settings.qsettings.setValue(QZSettings::sole_treadmill_miles, protocolMiles);
        feed(TreadmillData, QByteArray::fromHex("00005e01")); // 350 hundredths of km/h
        EXPECT_NEAR(device.currentSpeed().value(), 3.5, 0.0001);
    }
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74StopSuppressesAutomaticTargetsButAllowsManualTargets) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 3);
    device.stop(false);
    EXPECT_TRUE(Horizon74ControlTestAccess::stopped(device));
    EXPECT_FALSE(Horizon74ControlTestAccess::allowPreamble(device));
    EXPECT_DOUBLE_EQ(device.requestedInclination(), -100);
    device.changeInclinationAutomatic(4, 4);
    device.changeSpeedAutomatic(8);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), -100);
    EXPECT_DOUBLE_EQ(device.requestedSpeed(), -1);
    device.changeInclination(2, 2);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 2);
    device.changeInclinationAutomatic(5, 5);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 2);
    Horizon74ControlTestAccess::finishStop(device);
    device.start();
    EXPECT_TRUE(Horizon74ControlTestAccess::allowPreamble(device));
    device.changeInclinationAutomatic(1, 1);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 1);
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74PauseAndOtherModelsKeepAutomaticControl) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    device.stop(true);
    EXPECT_FALSE(Horizon74ControlTestAccess::stopped(device));
    device.changeInclinationAutomatic(2, 2);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 2);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.8AT 1234"));
    device.stop(false);
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 3);
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74ProprietaryModeKeepsExistingStopBehavior) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, false);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    device.stop(false);
    EXPECT_FALSE(Horizon74ControlTestAccess::stopped(device));
    EXPECT_TRUE(Horizon74ControlTestAccess::allowPreamble(device));
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 3);
}

TEST_F(HorizonTreadmillHeartRateTest, SimilarHorizonNameDoesNotEnableTheWorkaround) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4ATX 1AB4"));
    device.stop(false);
    EXPECT_FALSE(Horizon74ControlTestAccess::stopped(device));
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 3);
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74StartDoesNotDiscardPendingStop) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    device.stop(false);
    device.start();
    EXPECT_TRUE(Horizon74ControlTestAccess::stopped(device));
    EXPECT_FALSE(Horizon74ControlTestAccess::allowPreamble(device));
    device.changeInclinationAutomatic(4, 4);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), -100);
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74StopCancelsAnInFlightPreambleEvenAfterResume) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    const quint64 beforeStop = Horizon74ControlTestAccess::generation(device);
    EXPECT_TRUE(Horizon74ControlTestAccess::continueWrite(device, true, beforeStop));
    device.stop(false);
    EXPECT_FALSE(Horizon74ControlTestAccess::continueWrite(device, true, beforeStop));
    EXPECT_TRUE(Horizon74ControlTestAccess::continueWrite(device, false, beforeStop));
    Horizon74ControlTestAccess::finishStop(device);
    device.start();
    EXPECT_FALSE(Horizon74ControlTestAccess::continueWrite(device, true, beforeStop));
    EXPECT_TRUE(Horizon74ControlTestAccess::continueWrite(device, true, Horizon74ControlTestAccess::generation(device)));
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74RecreatedAfterStopKeepsAutomaticTargetsSuspended) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    Horizon74ControlTestAccess::syncStopped(device, true);
    EXPECT_TRUE(Horizon74ControlTestAccess::stopped(device));
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), -100);
    device.start();
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 3);
}

TEST_F(HorizonTreadmillHeartRateTest, RecreatedOtherModelIsNotSuspendedByHorizonWorkaround) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.8AT 1234"));
    Horizon74ControlTestAccess::syncStopped(device, true);
    EXPECT_FALSE(Horizon74ControlTestAccess::stopped(device));
    device.changeInclinationAutomatic(3, 3);
    EXPECT_DOUBLE_EQ(device.requestedInclination(), 3);
}

TEST_F(HorizonTreadmillHeartRateTest, Horizon74DetectsWhenFtmsInclinationIsAbsent) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_force_ftms, true);
    Horizon74ControlTestAccess::setName(device, QStringLiteral("HORIZON 7.4AT 1AB4"));
    Horizon74ControlTestAccess::feed(device, QByteArray::fromHex("840500000000000000000000000000"));
    EXPECT_FALSE(Horizon74ControlTestAccess::inclinationReported(device));
    EXPECT_TRUE(Horizon74ControlTestAccess::sendIncline(device, 0));
    Horizon74ControlTestAccess::feed(device, QByteArray::fromHex("080000000000"));
    EXPECT_TRUE(Horizon74ControlTestAccess::inclinationReported(device));
    EXPECT_FALSE(Horizon74ControlTestAccess::sendIncline(device, 0));
    EXPECT_TRUE(Horizon74ControlTestAccess::sendIncline(device, 0.5));
    Horizon74ControlTestAccess::feed(device, QByteArray::fromHex("840500000000000000000000000000"));
    EXPECT_FALSE(Horizon74ControlTestAccess::inclinationReported(device));
    EXPECT_TRUE(Horizon74ControlTestAccess::sendIncline(device, 0));
}

// --- Treadmill heart rate in each FTMS characteristic ---

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, TreadmillHeartRateIsShown) {
    feed(GetParam(), heartPacket(GetParam(), 140));
    EXPECT_DOUBLE_EQ(heart(), 140);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, RscPacketDoesNotReplaceTreadmillHeartRateWithMissingWatch) {
    device.externalHeart = 0; // Android without a Wear OS watch
    feed(GetParam(), heartPacket(GetParam(), 140));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 140);
    EXPECT_EQ(device.externalReads, 0u);
    // The external source is still called, only told to keep the heart rate (on iOS it sends the workout values).
    EXPECT_EQ(device.externalKeeps, 1u);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, TreadmillHeartRateIsKeptUntilTheWindowEnds) {
    device.externalHeart = 110;
    feed(GetParam(), heartPacket(GetParam(), 140));
    HorizonTreadmillHeartRateTestAccess::ageDeviceHeart(device, 2900);
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 140);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, ExternalSourceIsUsedAfterTheWindowExpires) {
    device.externalHeart = 110;
    feed(GetParam(), heartPacket(GetParam(), 140));
    expire();
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 110);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, ExplicitZeroKeepsTheRecentValueThenFallsBack) {
    device.externalHeart = 110;
    feed(GetParam(), heartPacket(GetParam(), 140));
    feed(GetParam(), heartPacket(GetParam(), 0));
    EXPECT_DOUBLE_EQ(heart(), 140);
    expire();
    feed(GetParam(), heartPacket(GetParam(), 0));
    EXPECT_DOUBLE_EQ(heart(), 110);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, MissingFieldKeepsTheRecentValueThenFallsBack) {
    device.externalHeart = 110;
    feed(GetParam(), heartPacket(GetParam(), 140));
    feed(GetParam(), noHeartPacket(GetParam()));
    EXPECT_DOUBLE_EQ(heart(), 140);
    expire();
    feed(GetParam(), noHeartPacket(GetParam()));
    EXPECT_DOUBLE_EQ(heart(), 110);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, IgnoreBuiltInHeartRateUsesTheExternalSource) {
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    device.externalHeart = 110;
    feed(GetParam(), heartPacket(GetParam(), 140));
    EXPECT_DOUBLE_EQ(heart(), 110);
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 110);
}

TEST_P(HorizonTreadmillHeartRateCharacteristicTest, SelectedBeltIsNotOverwrittenByTheTreadmill) {
    selectBelt(QStringLiteral("Polar H10 12345678"));
    device.externalHeart = 110;
    device.heartRate(130);
    feed(GetParam(), heartPacket(GetParam(), 140));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 130);
    EXPECT_EQ(device.externalReads + device.externalKeeps, 0u);
}

INSTANTIATE_TEST_SUITE_P(FtmsCharacteristics, HorizonTreadmillHeartRateCharacteristicTest,
                         ::testing::Values(TreadmillData, RowerData, CrossTrainerData),
                         [](const ::testing::TestParamInfo<quint16> &info) {
                             switch (info.param) {
                             case TreadmillData:
                                 return std::string("TreadmillData2ACD");
                             case RowerData:
                                 return std::string("RowerData2AD2");
                             default:
                                 return std::string("CrossTrainerData2ACE");
                             }
                         });

// --- Treadmill without heart rate: the external source keeps working as before ---

TEST_F(HorizonTreadmillHeartRateTest, WearOsHeartRateIsUsedWhenTheTreadmillSendsNone) {
    device.externalHeart = 120;
    feed(TreadmillData, noHeartPacket(TreadmillData));
    EXPECT_DOUBLE_EQ(heart(), 120);
    device.externalHeart = 121;
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 121);
}

TEST_F(HorizonTreadmillHeartRateTest, ExplicitZeroWithoutARecentValueUsesTheExternalSource) {
    device.externalHeart = 120;
    feed(TreadmillData, heartPacket(TreadmillData, 0));
    EXPECT_DOUBLE_EQ(heart(), 120);
}

// --- Treadmill HR PID: the heart rate it reads must not drop to 0 between treadmill packets ---

TEST_F(HorizonTreadmillHeartRateTest, HeartRateNeverDropsToZeroBetweenTreadmillPackets) {
    device.externalHeart = 0;
    std::vector<double> seen;
    for (int i = 0; i < 20; ++i) {
        feed(TreadmillData, heartPacket(TreadmillData, uint8_t(130 + i)));
        seen.push_back(heart());
        feed(RscMeasurement, rscPacket());
        seen.push_back(heart());
    }
    for (std::size_t i = 0; i < seen.size(); ++i)
        EXPECT_GE(seen[i], 130) << "sample " << i;
    EXPECT_DOUBLE_EQ(heart(), 149);
}

// --- External BLE heart rate belt: disconnection and reconnection ---

TEST_F(HorizonTreadmillHeartRateTest, BeltDisconnectionAndReconnection) {
    selectBelt(QStringLiteral("Polar H10 12345678"));
    device.heartRate(130);
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    EXPECT_DOUBLE_EQ(heart(), 130);
    // heartratebelt reports 0 once nothing is received for NO_HEART_RATE_TIMEOUT (a lost connection too); with a belt
    // selected the treadmill value is not used, as before.
    device.heartRate(0);
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 0);
    device.heartRate(125);
    feed(TreadmillData, heartPacket(TreadmillData, 141));
    EXPECT_DOUBLE_EQ(heart(), 125);
}

// --- Switching heart rate settings during a workout ---

TEST_F(HorizonTreadmillHeartRateTest, SwitchingFromBeltToTreadmillDuringAWorkout) {
    selectBelt(QStringLiteral("Polar H10 12345678"));
    device.heartRate(130);
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    EXPECT_DOUBLE_EQ(heart(), 130);
    selectBelt(QStringLiteral("Disabled"));
    feed(TreadmillData, heartPacket(TreadmillData, 141));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 141);
}

TEST_F(HorizonTreadmillHeartRateTest, SwitchingFromTreadmillToBeltDuringAWorkout) {
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    selectBelt(QStringLiteral("Polar H10 12345678"));
    device.heartRate(130);
    feed(TreadmillData, heartPacket(TreadmillData, 141));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 130);
}

TEST_F(HorizonTreadmillHeartRateTest, EnablingIgnoreBuiltInInvalidatesTheRecentTreadmillValue) {
    device.externalHeart = 110;
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 110);
}

TEST_F(HorizonTreadmillHeartRateTest, DisablingIgnoreBuiltInUsesTheTreadmillAgain) {
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    device.externalHeart = 110;
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    EXPECT_DOUBLE_EQ(heart(), 110);
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, false);
    feed(TreadmillData, heartPacket(TreadmillData, 141));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 141);
}

// --- Garmin Companion ---

TEST_F(HorizonTreadmillHeartRateTest, GarminIsUsedOnlyWithoutARecentTreadmillValue) {
    device.source = ExternalSource::Garmin;
    device.externalHeart = 100;
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 100);
    EXPECT_EQ(device.externalReads, 1u);
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 140);
    EXPECT_EQ(device.externalReads, 1u); // Garmin is not read while the treadmill value is recent
    expire();
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 100);
    EXPECT_EQ(device.externalReads, 2u);
}

// --- Apple Watch / HealthKit ---

TEST_F(HorizonTreadmillHeartRateTest, AppleWatchStillReceivesWorkoutDataWhileTheTreadmillValueIsKept) {
    device.source = ExternalSource::AppleWatch;
    device.externalHeart = 120;
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    const unsigned before = device.watchWorkoutUpdates;
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 140);
    EXPECT_EQ(device.watchWorkoutUpdates, before + 1);
    EXPECT_FALSE(device.fromHealthKit());
}

TEST_F(HorizonTreadmillHeartRateTest, HealthKitSourceTrackingWithTheSameBpm) {
    device.source = ExternalSource::AppleWatch;
    device.externalHeart = 120;
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 120);
    EXPECT_TRUE(device.fromHealthKit());
    // The treadmill reports the same BPM: the source still changes to the device.
    feed(TreadmillData, heartPacket(TreadmillData, 120));
    EXPECT_DOUBLE_EQ(heart(), 120);
    EXPECT_FALSE(device.fromHealthKit());
    // A packet without heart rate within the window keeps the device as the source.
    feed(RscMeasurement, rscPacket());
    EXPECT_FALSE(device.fromHealthKit());
    // After the window the watch is the source again, with the same BPM.
    expire();
    feed(RscMeasurement, rscPacket());
    EXPECT_DOUBLE_EQ(heart(), 120);
    EXPECT_TRUE(device.fromHealthKit());
}

// --- A belt is selected: the treadmill value is only remembered, to be offered when the belt is not found ---

TEST_F(HorizonTreadmillHeartRateTest, UnusedTreadmillHeartRateIsRemembered) {
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("Polar H10 12345678"));
    EXPECT_EQ(device.unusedDeviceHeart(), 0);
    int bpm = 140;
    for (quint16 uuid : {TreadmillData, RowerData, CrossTrainerData}) {
        feed(uuid, heartPacket(uuid, uint8_t(++bpm)));
        feed(RscMeasurement, rscPacket()); // no heart rate in it: the last one stays
        feed(uuid, heartPacket(uuid, 255)); // 0xFF, "no heart rate": the last one stays
        EXPECT_EQ(device.unusedDeviceHeart(), bpm) << uuid;
        EXPECT_DOUBLE_EQ(heart(), 0) << uuid;
    }
}

TEST_F(HorizonTreadmillHeartRateTest, UsedOrIgnoredTreadmillHeartRateIsNotOffered) {
    feed(TreadmillData, heartPacket(TreadmillData, 140));
    EXPECT_EQ(device.unusedDeviceHeart(), 0); // no belt: it is the heart rate shown
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("Polar H10 12345678"));
    settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    feed(TreadmillData, heartPacket(TreadmillData, 141));
    EXPECT_EQ(device.unusedDeviceHeart(), 0);
}

TEST_F(HorizonTreadmillHeartRateTest, FtmsPhysicalStopIsOptInAndPauseNeverFinishes) {
    int stops = 0;
    QObject::connect(&device, &treadmill::buttonHWStop, [&stops]() { ++stops; });
    const auto packet = [](const char *hex) { return QByteArray::fromHex(hex); };
    feed(0x2ADA, packet("0201"));
    EXPECT_EQ(stops, 0);
    settings.qsettings.setValue(QZSettings::treadmill_ftms_stop_saves_workout, true);
    feed(0x2ADA, packet("0202")); // pause
    feed(0x2ADA, packet("04"));   // start/resume
    feed(0x2ADA, packet("02"));   // incomplete
    feed(0x2ADA, packet("020100")); // malformed
    feed(0x2AD9, packet("0201")); // wrong characteristic
    EXPECT_EQ(stops, 0);
    feed(0x2ADA, packet("0201"));
    EXPECT_EQ(stops, 1);
    settings.qsettings.setValue(QZSettings::treadmill_ftms_stop_saves_workout, false);
    feed(0x2ADA, packet("0201"));
    EXPECT_EQ(stops, 1);
}

TEST_F(HorizonTreadmillHeartRateTest, TruncatedTreadmillDataNeverChangesMetricsAndNextPacketRecovers) {
    device.setPaused(false);
    settings.qsettings.setValue(QZSettings::treadmill_direct_distance, true);
    // Instant speed, average speed, direct distance, inclination and ramp angle.
    const QByteArray valid = QByteArray::fromHex("0e0064006400e8030014000000");
    feed(TreadmillData, valid);
    const double speed = device.currentSpeed().value();
    const double distance = device.odometer();
    const double incline = device.currentInclination().value();
    EXPECT_DOUBLE_EQ(speed, 1.0);
    EXPECT_DOUBLE_EQ(incline, 2.0);
    const QByteArray different = QByteArray::fromHex("0e00c800c800d0070028000000");
    // All prefixes that truncate a field the driver actually reads.
    for (int length = 0; length < 11; ++length) {
        feed(TreadmillData, different.left(length));
        EXPECT_DOUBLE_EQ(device.currentSpeed().value(), speed) << length;
        EXPECT_DOUBLE_EQ(device.odometer(), distance) << length;
        EXPECT_DOUBLE_EQ(device.currentInclination().value(), incline) << length;
    }
    feed(TreadmillData, different);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 2.0);
    EXPECT_DOUBLE_EQ(device.currentInclination().value(), 4.0);
}

TEST_F(HorizonTreadmillHeartRateTest, TwoByteMoreDataFrameStillAcceptedAfterShortPacket) {
    feed(TreadmillData, QByteArray());
    feed(TreadmillData, QByteArray::fromHex("01"));
    feed(TreadmillData, noHeartPacket(TreadmillData));
    feed(TreadmillData, heartPacket(TreadmillData, 141));
    EXPECT_DOUBLE_EQ(heart(), 141);
}

// Real FTMS notifications from three independent support captures (Dec 26, 28, 30).
// The 7.4AT log suspended metrics during pause; replay only notifications with
// a logged speed so that every row actually reaches the 0x2ACD parser.
TEST_F(HorizonTreadmillHeartRateTest, ReplayHorizon74ATFtmsCapture) {
    replayTreadmillData(QStringLiteral("horizon-74at-ftms.csv"), 50, false);
}

TEST_F(HorizonTreadmillHeartRateTest, ReplayKettlerAlphaRun600FtmsCapture) {
    replayTreadmillData(QStringLiteral("kettler-alpha-run-600-ftms.csv"), 82, true);
}

TEST_F(HorizonTreadmillHeartRateTest, ReplayBhIBoxsterPlusFtmsCapture) {
    replayTreadmillData(QStringLiteral("bh-iboxster-plus-ftms.csv"), 76, false);
}
