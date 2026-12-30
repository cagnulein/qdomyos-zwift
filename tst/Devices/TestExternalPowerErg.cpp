#include <gtest/gtest.h>
#include <QThread>
#include "Tools/testsettings.h"

#include "devices/bike.h"
#include "devices/tacxneo2/tacxneo2.h"

// Preserve the existing FTMS delta semantics: only small errors are corrected.
TEST(ExternalPowerErg, FtmsLegacyCorrectionWithinFilter) {
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 150, 141, 10), 159);
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 150, 140, 10), 150);
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 150, 135, 10), 150);
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 150, 155, 10), 145);
}

TEST(ExternalPowerErg, NoCorrectionForStoppedOrInvalidSensor) {
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(0, 150, 135, 30), 0);
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 0, 135, 30), 150);
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 150, 0, 30), 150);
    EXPECT_EQ(bike::powerTargetWithExternalSensorDelta(150, 150, 135, 0), 150);
}

TEST(ExternalPowerErg, ThinkXMatchesAssiomaAt150W) {
    // ThinkRider reports 150 W, Assioma reports 135 W: request 165 W from the trainer.
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, true, true, 150, 135), 165);
    // When it then reports 165 W and the pedals report 150 W, maintain the same command.
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, true, true, 165, 150), 165);
}

TEST(ExternalPowerErg, OtherTacxAndMissingPowerSensorAreUnchanged) {
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, false, true, 150, 135), 150);
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, true, false, 150, 135), 150);
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, true, true, 150, 0), 150);
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, true, true, 0, 135), 150);
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 0, true, true, 190, 135), 150);
}

TEST(ExternalPowerErg, CalibrationAppliedOnceAndReleaseIsAlwaysZero) {
    // The existing Tacx gain/offset and bike offset are applied exactly once.
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 2, 10, 5, true, false, 150, 135), 75);
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(150, 1, 0, 10, true, true, 150, 135), 175);
    EXPECT_EQ(tacxneo2::calibratedErgTrainerPower(0, 1, 0, 10, true, true, 150, 135), 0);
}


namespace {
class NativeErgTestBike : public bike {
  public:
    NativeErgTestBike() { ergModeSupported = true; }
    void samplePower(double raw, double external) {
        m_rawWatt.setValue(raw, false);
        m_watt.setValue(external, false);
    }
    int trainerTarget() const { return requestPower; }
};
}

TEST(ExternalPowerErg, BiasCompensationIsOptInAndCanBeDisabledAgain) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("ExternalPowerErgOptIn")};
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("External meter"));
    settings.qsettings.setValue(QZSettings::zwift_erg_filter, 10.0);
    settings.qsettings.setValue(QZSettings::zwift_erg_filter_down, 10.0);
    settings.qsettings.setValue(QZSettings::bike_power_offset, 0);
    NativeErgTestBike device;
    device.samplePower(200, 220);
    EXPECT_FALSE(QZSettings::default_external_erg_bias_compensation);
    device.changePower(200);
    EXPECT_EQ(device.trainerTarget(), 200); // legacy: error exceeds the filter

    settings.qsettings.setValue(QZSettings::external_erg_bias_compensation, true);
    device.changePower(200);
    EXPECT_EQ(device.trainerTarget(), 200); // settling
    QThread::msleep(3100);
    device.changePower(200);
    EXPECT_EQ(device.trainerTarget(), 190); // bias compensation clamps at -10 W

    settings.qsettings.setValue(QZSettings::external_erg_bias_compensation, false);
    device.changePower(200);
    EXPECT_EQ(device.trainerTarget(), 200); // legacy restored immediately
}

// Anonymized successive Cycling Power and FTMS speed samples from the
// ThinkRider log (Dec 30, 06:44:27-29). Both streams describe one ride.
TEST(TacxDistanceIntegration, CapturedOverlappingSpeedNotifications) {
    const struct { qint64 ms; double speed; int source; } frames[] = {
        {0, 25.7133, 0}, {3, 25.7131, 1}, {250, 25.6872, 0}, {253, 25.6870, 1},
        {627, 25.6484, 0}, {631, 25.6482, 1}, {750, 25.6444, 0}, {754, 25.6443, 1},
        {1000, 25.6025, 0}, {1248, 25.5608, 1}, {1313, 25.5521, 0}, {1317, 25.5518, 1},
        {1500, 25.5270, 0}, {1624, 25.5100, 1}, {1750, 25.5071, 0}, {2002, 25.5012, 1},
        {2008, 25.5011, 0}, {2014, 25.5010, 1}, {2250, 25.4956, 0}, {2374, 25.4928, 1}
    };
    qint64 sharedClock = -1;
    qint64 oldClocks[] = {-1, -1};
    double actual = 0, legacy = 0;
    for (const auto &frame : frames) {
        actual += tacxneo2::distanceIncrement(frame.speed, frame.ms, sharedClock);
        legacy += tacxneo2::distanceIncrement(frame.speed, frame.ms, oldClocks[frame.source]);
    }
    EXPECT_NEAR(actual, 0.016863233444444445, 1e-10);
    EXPECT_NEAR(legacy, 0.03282195966666667, 1e-10);
    EXPECT_GT(legacy, actual * 1.9);
}

TEST(TacxDistanceIntegration, SingleSourceAndDuplicateTimestamp) {
    qint64 last = -1;
    EXPECT_DOUBLE_EQ(0, tacxneo2::distanceIncrement(36, 0, last));
    EXPECT_DOUBLE_EQ(0.01, tacxneo2::distanceIncrement(36, 1000, last));
    EXPECT_DOUBLE_EQ(0, tacxneo2::distanceIncrement(36, 1000, last));
    EXPECT_DOUBLE_EQ(0.01, tacxneo2::distanceIncrement(36, 2000, last));
    EXPECT_DOUBLE_EQ(0, tacxneo2::distanceIncrement(36, 1999, last));
    EXPECT_DOUBLE_EQ(0.01, tacxneo2::distanceIncrement(36, 3000, last));
}

TEST(TacxDistanceIntegration, InvalidSpeedAndReconnectDoNotCountGap) {
    qint64 last = -1;
    EXPECT_DOUBLE_EQ(0, tacxneo2::distanceIncrement(36, 0, last));
    EXPECT_DOUBLE_EQ(0.01, tacxneo2::distanceIncrement(36, 1000, last));
    EXPECT_DOUBLE_EQ(0, tacxneo2::distanceIncrement(0, 2000, last));
    EXPECT_DOUBLE_EQ(0.01, tacxneo2::distanceIncrement(36, 3000, last));
    last = -1; // reset on clearStats() or controller disconnect.
    EXPECT_DOUBLE_EQ(0, tacxneo2::distanceIncrement(36, 100000, last));
    EXPECT_DOUBLE_EQ(0.01, tacxneo2::distanceIncrement(36, 101000, last));
}
