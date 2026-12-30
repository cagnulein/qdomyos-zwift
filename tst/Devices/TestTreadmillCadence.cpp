#include <gtest/gtest.h>

#include <QBluetoothUuid>
#include <QByteArray>
#include <string>

#include "Tools/testsettings.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "devices/nordictrackifitadbtreadmill/nordictrackifitadbtreadmill.h"
#include "devices/proformtreadmill/proformtreadmill.h"
#include "devices/ypootreadmill/ypootreadmill.h"
#include "qzsettings.h"

// Regression tests for the cadence sources of the treadmill drivers that estimate the cadence from speed. An external
// cadence sensor calls treadmill::cadenceSensor() between the packets of the treadmill: the estimate (and, in
// horizontreadmill, the RSC cadence) must not replace its value while the sensor sends, and must come back when the
// sensor goes silent. A treadmill without an external sensor keeps getting the estimate on every packet.
//
// The watch cadence is read in treadmill::cadenceFromAppleWatch() under Q_OS_IOS / Q_OS_ANDROID only, so it is not
// covered here.

class TreadmillCadenceTestAccess {
  public:
    // A treadmill data packet at 6 km/h without cadence, as each driver gets it.
    static void feedSpeed(horizontreadmill &device) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACD), QByteArray::fromHex("00005802"));
    }
    static void feedSpeed(ypootreadmill &device) {
        // Instantaneous speed, inclination and ramp angle.
        device.processTelemetry(QByteArray::fromHex("0800580200000000"), 0);
    }
    static void feedSpeed(proformtreadmill &device) {
        if (device.genericMode) {
            // Verified telemetry frame of PETL59716.0 (issue 6104): target 6.00, actual 6.13 km/h, running.
            const std::string frame =
                "0431020258020000000030000000000000000231006502310000001d5c04002c0100000000b400000000000000000000ec";
            FitProProtocol::Bytes bytes;
            for (std::size_t i = 0; i + 1 < frame.size(); i += 2)
                bytes.push_back(static_cast<uint8_t>(std::stoul(frame.substr(i, 2), nullptr, 16)));
            device.genericExpectedOpcode = 2;
            device.genericMaxSpeed = 20;
            device.genericMinGrade = -3;
            device.genericMaxGrade = 15;
            device.genericHandleReply(proformtreadmill::GenericStep::Poll, bytes);
            return;
        }
        device.initDone = true;
        // Speed in bytes 10-11, inclination 0, watts 0.
        device.characteristicChanged(QLowEnergyCharacteristic(),
                                     QByteArray::fromHex("0012010402310000000058020000000000000000"));
    }
    static void feedRsc(horizontreadmill &device, uint8_t cadence) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2A53),
                                     QByteArray::fromHex("00aa01") + QByteArray(1, char(cadence)));
    }
    // Moves the last value of the external sensor back in time, instead of waiting for the 3 s window to expire.
    template <class Device> static void ageSensor(Device &device, qint64 ms) { device.lastCadenceSensorMs -= ms; }
};

namespace {
using Access = TreadmillCadenceTestAccess;

struct Horizon {
    using Device = horizontreadmill;
    static constexpr bool generic = false;
};
struct Ypoo {
    using Device = ypootreadmill;
    static constexpr bool generic = false;
};
struct Proform {
    using Device = proformtreadmill;
    static constexpr bool generic = false;
};
struct ProformGeneric {
    using Device = proformtreadmill;
    static constexpr bool generic = true;
};

template <class Driver> class TreadmillCadenceTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("TreadmillCadence")};
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        // read in the constructor of proformtreadmill
        settings.qsettings.setValue(QZSettings::proform_treadmill_generic, Driver::generic);
    }
};
using Drivers = ::testing::Types<Horizon, Ypoo, Proform, ProformGeneric>;
TYPED_TEST_SUITE(TreadmillCadenceTest, Drivers);

class HorizonRscCadenceTest : public TreadmillCadenceTest<Horizon> {
  protected:
    void selectSensor() { settings.qsettings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("CADENCE 1")); }
};
} // namespace

TYPED_TEST(TreadmillCadenceTest, WithoutASensorTheCadenceIsEstimatedFromSpeed) {
    typename TypeParam::Device device(false, false);
    Access::feedSpeed(device);
    const double estimate = device.calculateCadenceFromSpeed(6.0);
    ASSERT_GT(estimate, 100);
    // the generic ProForm frame has 6.13 km/h
    EXPECT_NEAR(device.currentCadence().value(), estimate, estimate * 0.03);
}

TYPED_TEST(TreadmillCadenceTest, SensorCadenceIsNotReplacedByTheEstimate) {
    typename TypeParam::Device device(false, false);
    Access::feedSpeed(device);
    for (uint8_t cadence : {84, 85, 86}) {
        device.cadenceSensor(cadence);
        Access::feedSpeed(device);
        Access::feedSpeed(device);
        EXPECT_DOUBLE_EQ(device.currentCadence().value(), cadence);
    }
}

TYPED_TEST(TreadmillCadenceTest, SensorZeroIsNotReplacedByTheEstimate) {
    typename TypeParam::Device device(false, false);
    device.cadenceSensor(0);
    Access::feedSpeed(device);
    ASSERT_GT(device.currentSpeed().value(), 0);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 0);
}

TYPED_TEST(TreadmillCadenceTest, EstimateComesBackWhenTheSensorGoesSilent) {
    typename TypeParam::Device device(false, false);
    device.cadenceSensor(85);
    Access::ageSensor(device, 2000);
    Access::feedSpeed(device);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 85);
    Access::ageSensor(device, 1500);
    Access::feedSpeed(device);
    EXPECT_GT(device.currentCadence().value(), 100);
}

TEST_F(HorizonRscCadenceTest, SelectedSensorThatSendsWinsOverRsc) {
    selectSensor();
    horizontreadmill device(false, false);
    device.cadenceSensor(85);
    Access::feedRsc(device, 70);
    Access::feedSpeed(device);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 85);
}

TEST_F(HorizonRscCadenceTest, RscIsUsedWhenTheSelectedSensorIsSilentOrNotThere) {
    selectSensor();
    horizontreadmill device(false, false);
    Access::feedRsc(device, 70);
    Access::feedSpeed(device);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 70);

    device.cadenceSensor(85);
    Access::ageSensor(device, 3500);
    Access::feedRsc(device, 71);
    Access::feedSpeed(device);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 71);
}

TEST_F(HorizonRscCadenceTest, EstimateDoesNotGetInBetweenTheSensorAndTheNextRsc) {
    selectSensor();
    horizontreadmill device(false, false);
    device.cadenceSensor(85);
    Access::feedRsc(device, 70);
    Access::ageSensor(device, 3500);
    Access::feedSpeed(device);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 85);
    Access::feedRsc(device, 70);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 70);
}

// The running power sensor (Stryd) calls cadenceSensor() too. Its cadence replaces the one of the treadmill only with
// "power_sensor_cadence_instead_treadmill", which parseCadence() checks.
TEST_F(HorizonRscCadenceTest, WithoutASelectedSensorRscIsUsedAsBefore) {
    horizontreadmill device(false, false);
    device.cadenceSensor(85);
    Access::feedRsc(device, 70);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 70);
}

#ifndef Q_OS_ANDROID
// Exercise the exact FitPro distance update with a synthetic console sample,
// including a brief positive belt speed report after Pause. No hardware commands.
class FitProWorkoutAverageTestAccess {
  public:
    static void enableLocalReader(nordictrackifitadbtreadmill &device) { device.grpcInitialized = true; }
    static void addSample(nordictrackifitadbtreadmill &device, double km, double seconds) {
        if (!device.isPaused())
            device.elapsed += seconds;
        device.recordWorkoutDistanceIncrement(km);
    }
};

TEST(FitProWorkoutAverageTest, PauseDoesNotChangeDisplayAveragesOrExportedDistancePolicy) {
    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("FitProWorkoutAverage"));
    settings.qsettings.clear();
    settings.activate();
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::nordictrack_ifit_adb_remote, false);
    settings.qsettings.setValue(QZSettings::miles_unit, false);
    nordictrackifitadbtreadmill device(true, true);
    FitProWorkoutAverageTestAccess::enableLocalReader(device);
    device.clearStats();
    device.setPaused(false);
    FitProWorkoutAverageTestAccess::addSample(device, 1.0, 300.0);
    EXPECT_NEAR(12.0, device.displayAverageSpeedKmh(), 1e-9);
    EXPECT_EQ(QTime(0, 5), device.displayAveragePace());
    device.setPaused(true);
    FitProWorkoutAverageTestAccess::addSample(device, 0.007, 2.0);
    FitProWorkoutAverageTestAccess::addSample(device, 0.0, 10.0);
    EXPECT_NEAR(1.007, device.odometer(), 1e-9);
    EXPECT_NEAR(12.0, device.displayAverageSpeedKmh(), 1e-9);
    EXPECT_EQ(QTime(0, 5), device.displayAveragePace());
    device.setPaused(false);
    FitProWorkoutAverageTestAccess::addSample(device, 0.75, 300.0);
    EXPECT_NEAR(1.757, device.odometer(), 1e-9);
    EXPECT_NEAR(10.5, device.displayAverageSpeedKmh(), 1e-9);
    EXPECT_EQ(QTime(0, 5, 43), device.displayAveragePace());
    device.clearStats();
    EXPECT_DOUBLE_EQ(0.0, device.displayAverageSpeedKmh());
    EXPECT_EQ(QTime(0, 0), device.displayAveragePace());
}
#endif
