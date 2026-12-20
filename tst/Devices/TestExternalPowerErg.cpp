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
