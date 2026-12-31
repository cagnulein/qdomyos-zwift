#include <gtest/gtest.h>

#include <QBluetoothUuid>
#include <QByteArray>
#include <string>

#include "Tools/testsettings.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "devices/proformtreadmill/proformtreadmill.h"
#include "devices/ypootreadmill/ypootreadmill.h"
#include "qzsettings.h"
#include "trainprogram.h"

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
    // Commercial and Ultra LE share the 02 2F legacy telemetry format. The
    // Commercial LE carries a distance-like value, not power, in bytes 14-15.
    static void feedLeTelemetry(proformtreadmill &device, bool commercial, uint16_t speedHundredths,
                                uint16_t inclineHundredths, uint16_t counter) {
        device.initDone = true;
        device.nordictrack_treadmill_commercial_le = commercial;
        device.nordictrack_treadmill_ultra_le = !commercial;
        QByteArray packet = QByteArray::fromHex("00120104022f0000000000000000000000000000");
        auto putLe16 = [&packet](int index, uint16_t value) {
            packet[index] = static_cast<char>(value & 0xff);
            packet[index + 1] = static_cast<char>(value >> 8);
        };
        putLe16(10, speedHundredths);
        putLe16(12, inclineHundredths);
        putLe16(14, counter);
        device.lastRefreshCharacteristicChanged = QDateTime::currentDateTime().addMSecs(-1000);
        device.characteristicChanged(QLowEnergyCharacteristic(), packet);
    }
    enum class LegacySpeedProfile { CommercialLe, X7i, S25i, Freemotion, DefaultLegacy, T65s };
    static void selectSpeedProfile(proformtreadmill &device, LegacySpeedProfile profile) {
        device.nordictrack_treadmill_commercial_le = profile == LegacySpeedProfile::CommercialLe;
        device.nordictrack_incline_trainer_x7i_ntl15010_0 = profile == LegacySpeedProfile::X7i;
        device.norditrack_s25i_treadmill = profile == LegacySpeedProfile::S25i;
        device.freemotion_t10_9b_hci = profile == LegacySpeedProfile::Freemotion;
        device.nordictrack_t65s_treadmill = profile == LegacySpeedProfile::T65s;
    }
    static QByteArray speedPacket(const proformtreadmill &device, double speed) {
        const auto packet = device.speedCommand(speed);
        return QByteArray(reinterpret_cast<const char *>(packet.data()), packet.size());
    }
    static QByteArray pendingSpeedPacket(const proformtreadmill &device) {
        return speedPacket(device, device.requestSpeed);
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

class ProformLeTelemetryTest : public TreadmillCadenceTest<Proform> {};
class ProformLegacySpeedCommandTest : public TreadmillCadenceTest<Proform> {};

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

TEST_F(ProformLeTelemetryTest, CommercialLeContinuesUpdatingAboveDistanceThreshold) {
    // Sanitized #6312 sequence: the cumulative field crosses the 3000 guard,
    // then an actual speed change must still be reflected in telemetry.
    proformtreadmill device(false, false);
    Access::feedLeTelemetry(device, true, 1500, 100, 2998);
    ASSERT_DOUBLE_EQ(device.currentSpeed().value(), 15.0);
    ASSERT_DOUBLE_EQ(device.currentInclination().value(), 1.0);
    const double beforeThreshold = device.currentDistance().value();

    Access::feedLeTelemetry(device, true, 1500, 100, 3003);
    EXPECT_GT(device.currentDistance().value(), beforeThreshold);
    const double afterThreshold = device.currentDistance().value();

    Access::feedLeTelemetry(device, true, 1000, 200, 3008);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 10.0);
    EXPECT_DOUBLE_EQ(device.currentInclination().value(), 2.0);
    EXPECT_GT(device.currentDistance().value(), afterThreshold);
}

TEST_F(ProformLeTelemetryTest, UltraLeRetainsExistingOutOfRangePowerFilter) {
    proformtreadmill device(false, false);
    Access::feedLeTelemetry(device, false, 1500, 100, 2998);
    ASSERT_DOUBLE_EQ(device.currentSpeed().value(), 15.0);
    ASSERT_DOUBLE_EQ(device.currentInclination().value(), 1.0);
    const double beforeThreshold = device.currentDistance().value();

    Access::feedLeTelemetry(device, false, 1000, 200, 3003);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 15.0);
    EXPECT_DOUBLE_EQ(device.currentInclination().value(), 1.0);
    EXPECT_DOUBLE_EQ(device.currentDistance().value(), beforeThreshold);
}

TEST_F(ProformLegacySpeedCommandTest, ManualSpeedStepRoundsToNearestHundredth) {
    proformtreadmill device(false, false);
    Access::selectSpeedProfile(device, Access::LegacySpeedProfile::CommercialLe);
    // The Speed tile sends a decimal km/h value through treadmill::changeSpeed.
    device.changeSpeed(10.1 + device.minStepSpeed());
    EXPECT_EQ(Access::pendingSpeedPacket(device),
              QByteArray::fromHex("ff0d020402090409020101fc0300100000000000"));
}

TEST_F(ProformLegacySpeedCommandTest, TrainingProgramSpeedSignalUsesTheSameRoundedPacket) {
    proformtreadmill device(false, false);
    Access::selectSpeedProfile(device, Access::LegacySpeedProfile::CommercialLe);
    // The workout scheduler emits changeSpeed(double), connected to the same
    // treadmill entry point as the manual tile.
    trainprogram program(QList<trainrow>{}, nullptr);
    QObject::connect(&program, &trainprogram::changeSpeed, &device, &treadmill::changeSpeed);
    program.changeSpeed(10.2);
    EXPECT_EQ(Access::pendingSpeedPacket(device),
              QByteArray::fromHex("ff0d020402090409020101fc0300100000000000"));
}

TEST_F(ProformLegacySpeedCommandTest, AllLegacyChecksumBranchesUseRoundedBytes) {
    proformtreadmill device(false, false);
    using Profile = Access::LegacySpeedProfile;
    const struct { Profile profile; const char *packet; } cases[] = {
        {Profile::CommercialLe, "ff0d020402090409020101fc0300100000000000"},
        {Profile::X7i,          "ff0d020402090509020101fc0300110000000000"},
        {Profile::S25i,         "ff0d020402090409020101fc0300100000000000"},
        {Profile::Freemotion,   "ff0d020402090409020101fc0300100000000000"},
        {Profile::DefaultLegacy,"ff0d020402090409020101fc0300100000000000"},
        {Profile::T65s,         "ff0d020402090409020101fc03000e0000000000"},
    };
    for (const auto &test : cases) {
        SCOPED_TRACE(static_cast<int>(test.profile));
        Access::selectSpeedProfile(device, test.profile);
        EXPECT_EQ(Access::speedPacket(device, 10.2), QByteArray::fromHex(test.packet));
    }
}

TEST_F(ProformLegacySpeedCommandTest, ExactHundredthsAndFractionalRequests) {
    proformtreadmill device(false, false);
    Access::selectSpeedProfile(device, Access::LegacySpeedProfile::CommercialLe);
    const struct { double speed; uint16_t hundredths; } cases[] = {
        {0.0, 0}, {0.1, 10}, {3.5, 350}, {10.20, 1020}, {10.234, 1023},
        {10.236, 1024}, {10.25, 1025}, {22.0, 2200},
    };
    for (const auto &test : cases) {
        SCOPED_TRACE(test.speed);
        const QByteArray packet = Access::speedPacket(device, test.speed);
        const uint8_t lo = static_cast<uint8_t>(packet.at(11));
        const uint8_t hi = static_cast<uint8_t>(packet.at(12));
        EXPECT_EQ(static_cast<uint16_t>(lo | (uint16_t(hi) << 8)), test.hundredths);
        EXPECT_EQ(static_cast<uint8_t>(packet.at(14)), static_cast<uint8_t>(lo + hi + 0x11));
    }
}
