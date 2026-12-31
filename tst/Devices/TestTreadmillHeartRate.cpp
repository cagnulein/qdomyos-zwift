#include <gtest/gtest.h>

#include <QBluetoothUuid>
#include <QByteArray>
#include <memory>
#include <string>
#include <vector>

#include "Tools/testsettings.h"
#include "devices/cycleopsphantombike/cycleopsphantombike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/lifefitnesstreadmill/lifefitnesstreadmill.h"
#include "devices/shuaa5treadmill/shuaa5treadmill.h"
#include "devices/solef80treadmill/solef80treadmill.h"
#include "devices/tacxneo2/tacxneo2.h"
#include "devices/technogymmyruntreadmill/technogymmyruntreadmill.h"
#include "devices/ypooelliptical/ypooelliptical.h"
#include "qzsettings.h"

// Regression tests for the heart rate sources of treadmills, bikes and ellipticals that send their heart rate only
// in some packets and set it through bluetoothdevice::updateHeartFromDeviceOrExternal(). A packet without a heart
// rate must not replace a recent device value with the external one (a watch, or 0 when there is no watch).
// "Treadmill" in the names below stands for any of these devices.
//
// The external sources are read in bluetoothdevice::update_hr_from_external(), through JNI (Wear OS, Garmin on
// Android) or HealthKit (Apple Watch, Garmin on iOS), which are not built on Linux. The test treadmill below stands
// in for them at that boundary and mirrors what each one does with Heart and with the HealthKit source tracking,
// as in TestHorizonTreadmillHeartRate.cpp. ANT+ heart rate is read inside the packet branches under Q_OS_ANDROID
// only, so it is not covered here.

class TreadmillHeartRateTestAccess {
  public:
    template <class Device> static void feed(Device &device, const QBluetoothUuid &uuid, const QByteArray &packet) {
        device.processCharacteristic(uuid, packet);
    }
    static QList<QBluetoothUuid> soleServices(const QList<QBluetoothUuid> &services, bool windows, bool inclination) {
        return solef80treadmill::servicesToDiscover(services, windows, inclination);
    }
    static bool soleMotionAllowed(bool guarded, bool initialized, bool telemetryValid, qint64 ageMs) {
        return solef80treadmill::windowsSoleMotionAllowed(guarded, initialized, telemetryValid, ageMs);
    }
    static bool soleTelemetryFrame(const QBluetoothUuid &uuid, const QByteArray &packet) {
        return solef80treadmill::windowsSoleTelemetryFrame(uuid, packet);
    }
#ifdef Q_OS_WIN
    static void enableSoleWindowsGuard(solef80treadmill &device) {
        device.windowsSoleDiagnostics = true;
        device.initDone = true;
        device.windowsSoleTelemetryAge.invalidate();
    }
    static bool soleMotionAllowed(const solef80treadmill &device) {
        return device.windowsSoleMotionAllowed();
    }
    static void queueSoleRequests(solef80treadmill &device) {
        device.requestSpeed = 4;
        device.requestInclination = 2;
        device.requestStop = 1;
    }
    static bool soleMotionRequestsDiscarded(const solef80treadmill &device) {
        return device.requestSpeed == -1 && device.requestInclination == -100 &&
               device.requestSpeedState == solef80treadmill::IDLE &&
               device.requestInclinationState == solef80treadmill::IDLE;
    }
    static bool soleStopPreserved(const solef80treadmill &device) {
        return device.requestStop == 1;
    }
#endif
    // As when the device name matches the FTMS elliptical setting: 0x2ACE packets are parsed one by one.
    static void selectFtmsElliptical(ypooelliptical &device) { device.FTMS = true; }
};

namespace {

enum class ExternalSource { WearOs, AppleWatch, Garmin };

// The device built with its constructor arguments: (noWriteResistance, noHeartService), and for the FTMS bike also
// no resistance offset and a resistance gain of 1.
template <class Device> class ConstructedDevice : public Device {
  public:
    ConstructedDevice() : Device(false, false) {}
};
template <> class ConstructedDevice<ftmsbike> : public ftmsbike {
  public:
    ConstructedDevice() : ftmsbike(false, false, 0, 1.0) {}
};

template <class Device> class HeartRateTestTreadmill : public ConstructedDevice<Device> {
  public:
    ExternalSource source = ExternalSource::WearOs;
    // What the external source reports now: on Android without a watch the Wear OS companion reports 0.
    int externalHeart = 0;
    unsigned externalReads = 0;
    unsigned externalKeeps = 0;
    unsigned watchWorkoutUpdates = 0;

    bool fromHealthKit() { return this->heartRateIsFromHealthKit(); }
    // Moves the last treadmill heart rate back in time, instead of waiting for the 3 s window to expire.
    void ageDeviceHeart(qint64 ms) { this->lastDeviceHeartRateMs -= ms; }
    void ageUnusedDeviceHeart(qint64 ms) { this->lastUnusedDeviceHeartMs -= ms; }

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
            this->Heart = externalHeart;
            this->heartRateFromHealthKit = false;
            break;
        case ExternalSource::AppleWatch:
            // Calories, distance, speed... are sent to the watch on every call.
            ++watchWorkoutUpdates;
            if (updateHeart) {
                ++externalReads;
                this->Heart = externalHeart;
                this->heartRateFromHealthKit = externalHeart > 0;
                this->healthKitHeartUpdateSequence = this->Heart.updateSequence();
            }
            break;
        case ExternalSource::WearOs:
            if (updateHeart) {
                ++externalReads;
                this->Heart = externalHeart;
                this->heartRateFromHealthKit = false;
            }
            break;
        }
    }
};

struct Packet {
    QBluetoothUuid uuid;
    QByteArray value;
};

// A notification that carries the treadmill heart rate.
struct HeartChannel {
    const char *name;
    Packet (*packet)(uint8_t bpm);
    // The same notification without the heart rate field; nullptr when the packet always has it.
    Packet (*withoutHeartField)();
};

const QBluetoothUuid TreadmillData((quint16)0x2ACD);
const QBluetoothUuid CrossTrainerData((quint16)0x2ACE);

// FTMS Treadmill Data with only the heart rate field ("more data" set: no instantaneous speed); heart rate: bit 8.
Packet treadmillDataHeart(uint8_t bpm) { return {TreadmillData, QByteArray::fromHex("0101") + QByteArray(1, char(bpm))}; }
Packet treadmillDataNoHeart() { return {TreadmillData, QByteArray::fromHex("0100")}; }

// FTMS Cross Trainer Data with only the heart rate field; heart rate: bit 11.
Packet crossTrainerDataHeart(uint8_t bpm) {
    return {CrossTrainerData, QByteArray::fromHex("010800") + QByteArray(1, char(bpm))};
}
Packet crossTrainerDataNoHeart() { return {CrossTrainerData, QByteArray::fromHex("010000")}; }

// Sole: the 18-byte packet of the custom service, heart rate in byte 9 (speed 0, inclination 0).
Packet soleCustomHeart(uint8_t bpm) {
    QByteArray value(18, char(0));
    value[9] = char(bpm);
    return {QBluetoothUuid(QStringLiteral("49535343-1e4d-4bd9-ba61-23c647249616")), value};
}

// One type per treadmill: its heart rate channels and a packet without heart rate that it receives between them.
struct LifeFitness {
    using Device = lifefitnesstreadmill;
    static const char *name() { return "LifeFitness"; }
    static std::vector<HeartChannel> channels() {
        return {{"TreadmillData2ACD", treadmillDataHeart, treadmillDataNoHeart},
                {"CrossTrainerData2ACE", crossTrainerDataHeart, crossTrainerDataNoHeart}};
    }
    // The 40-byte Life Fitness packet (speed and inclination, no heart rate).
    static Packet noHeart() {
        return {QBluetoothUuid(QStringLiteral("4a8ff3f1-c933-11e3-9c1a-0800200c9a66")), QByteArray(40, char(0))};
    }
};

struct TechnogymMyRun {
    using Device = technogymmyruntreadmill;
    static const char *name() { return "TechnogymMyRun"; }
    static std::vector<HeartChannel> channels() {
        return {{"TreadmillData2ACD", treadmillDataHeart, treadmillDataNoHeart}};
    }
    // RSC: flags, speed 0, cadence 80, no heart rate.
    static Packet noHeart() { return {QBluetoothUuid((quint16)0x2A53), QByteArray::fromHex("00000050")}; }
};

struct SoleF80 {
    using Device = solef80treadmill;
    static const char *name() { return "SoleF80"; }
    static std::vector<HeartChannel> channels() {
        return {{"TreadmillData2ACD", treadmillDataHeart, treadmillDataNoHeart},
                {"Custom18Bytes", soleCustomHeart, nullptr}};
    }
    // A shorter packet of the custom service (a command response), no heart rate.
    static Packet noHeart() {
        return {QBluetoothUuid(QStringLiteral("49535343-1e4d-4bd9-ba61-23c647249616")),
                QByteArray::fromHex("5b0400094f4b5d")};
    }
};

struct ShuaA5 {
    using Device = shuaa5treadmill;
    static const char *name() { return "ShuaA5"; }
    static std::vector<HeartChannel> channels() {
        return {{"TreadmillData2ACD", treadmillDataHeart, treadmillDataNoHeart}};
    }
    // FTMS Fitness Machine Status (started by the user), no heart rate.
    static Packet noHeart() { return {QBluetoothUuid((quint16)0x2ADA), QByteArray::fromHex("04")}; }
};

const QBluetoothUuid IndoorBikeData((quint16)0x2AD2);

// FTMS Indoor Bike Data with only the heart rate field ("more data" set: no instantaneous speed); heart rate: bit 9.
Packet indoorBikeDataHeart(uint8_t bpm) { return {IndoorBikeData, QByteArray::fromHex("0102") + QByteArray(1, char(bpm))}; }
Packet indoorBikeDataNoHeart() { return {IndoorBikeData, QByteArray::fromHex("0100")}; }

// Heart Rate Measurement of the heart rate service of the trainer (8-bit value). 140 is above 127: a signed char
// read of the value would make it negative.
Packet heartRateMeasurement(uint8_t bpm) {
    return {QBluetoothUuid(QBluetoothUuid::HeartRateMeasurement), QByteArray(1, char(0)) + QByteArray(1, char(bpm))};
}

// Cycling Power Measurement: flags 0, power 100 W, no heart rate.
Packet cyclingPower() {
    return {QBluetoothUuid(QBluetoothUuid::CyclingPowerMeasurement), QByteArray::fromHex("00006400")};
}

struct CycleOpsPhantom {
    using Device = cycleopsphantombike;
    static const char *name() { return "CycleOpsPhantom"; }
    static std::vector<HeartChannel> channels() {
        return {{"IndoorBikeData2AD2", indoorBikeDataHeart, indoorBikeDataNoHeart},
                {"HeartRateMeasurement2A37", heartRateMeasurement, nullptr}};
    }
    static Packet noHeart() { return cyclingPower(); }
};

struct TacxNeo2 {
    using Device = tacxneo2;
    static const char *name() { return "TacxNeo2"; }
    static std::vector<HeartChannel> channels() {
        return {{"IndoorBikeData2AD2", indoorBikeDataHeart, indoorBikeDataNoHeart},
                {"HeartRateMeasurement2A37", heartRateMeasurement, nullptr}};
    }
    static Packet noHeart() { return cyclingPower(); }
};

// The generic FTMS bike: the heart rate comes only in the FTMS packets, and a trainer that splits Indoor Bike Data
// with "more data" sends packets without it in between. 0x2A63 is not used here: it is ignored after the first 0x2AD2
// packet.
struct FtmsBike {
    using Device = ftmsbike;
    static const char *name() { return "FtmsBike"; }
    static std::vector<HeartChannel> channels() {
        return {{"IndoorBikeData2AD2", indoorBikeDataHeart, indoorBikeDataNoHeart},
                {"CrossTrainerData2ACE", crossTrainerDataHeart, crossTrainerDataNoHeart}};
    }
    static Packet noHeart() { return indoorBikeDataNoHeart(); }
};

// FTMS Cross Trainer Data (3 flag bytes) with instantaneous speed 0, power 100 W and the heart rate (bit 11). The
// Ypoo parser needs two bytes after the speed, or it drops the packet as malformed.
Packet ypooCrossTrainerHeart(uint8_t bpm) {
    return {CrossTrainerData, QByteArray::fromHex("00090000006400") + QByteArray(1, char(bpm))};
}
Packet ypooCrossTrainerNoHeart() { return {CrossTrainerData, QByteArray::fromHex("00010000006400")}; }

struct YpooElliptical {
    using Device = ypooelliptical;
    static const char *name() { return "YpooElliptical"; }
    static std::vector<HeartChannel> channels() {
        return {{"CrossTrainerData2ACE", ypooCrossTrainerHeart, ypooCrossTrainerNoHeart},
                {"IndoorBikeData2AD2", indoorBikeDataHeart, indoorBikeDataNoHeart}};
    }
    static Packet noHeart() { return ypooCrossTrainerNoHeart(); }
};

// Device setup before the first packet; only the Ypoo elliptical needs one.
template <class Device> void prepareDevice(Device &) {}
void prepareDevice(ypooelliptical &device) { TreadmillHeartRateTestAccess::selectFtmsElliptical(device); }

template <class Traits> class TreadmillHeartRateTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("TreadmillHeartRate")};
    // A new treadmill for each channel: a recent value from another channel must not hide a broken one.
    std::unique_ptr<HeartRateTestTreadmill<typename Traits::Device>> device{
        new HeartRateTestTreadmill<typename Traits::Device>()};
    void fresh() {
        device.reset(new HeartRateTestTreadmill<typename Traits::Device>());
        prepareDevice(static_cast<typename Traits::Device &>(*device));
    }

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        prepareDevice(static_cast<typename Traits::Device &>(*device));
    }

    void feed(const Packet &packet) { TreadmillHeartRateTestAccess::feed(*device, packet.uuid, packet.value); }
    void feedNoHeart() { feed(Traits::noHeart()); }
    void feedHeart(uint8_t bpm) { feed(Traits::channels().front().packet(bpm)); }
    void expire() { device->ageDeviceHeart(3001); }
    double heart() { return device->currentHeart().value(); }
    void selectBelt(const QString &name) { settings.qsettings.setValue(QZSettings::heart_rate_belt_name, name); }
};

class TreadmillNames {
  public:
    template <class Traits> static std::string GetName(int) { return Traits::name(); }
};

using Treadmills = ::testing::Types<LifeFitness, TechnogymMyRun, SoleF80, ShuaA5, CycleOpsPhantom, TacxNeo2,
                                    YpooElliptical, FtmsBike>;
TYPED_TEST_SUITE(TreadmillHeartRateTest, Treadmills, TreadmillNames);

using YpooHeartRateTest = TreadmillHeartRateTest<YpooElliptical>;

} // namespace

// --- Ypoo elliptical: 0xFF is "heart rate not available" in both FTMS packets ---

TEST_F(YpooHeartRateTest, UnavailableHeartRateKeepsTheRecentValueThenFallsBack) {
    for (const HeartChannel &channel : YpooElliptical::channels()) {
        fresh();
        device->externalHeart = 110;
        feed(channel.packet(140));
        feed(channel.packet(0xFF));
        EXPECT_DOUBLE_EQ(heart(), 140) << channel.name;
        expire();
        feed(channel.packet(0xFF));
        EXPECT_DOUBLE_EQ(heart(), 110) << channel.name;
    }
}

// --- Treadmill heart rate in each channel that carries it ---

TYPED_TEST(TreadmillHeartRateTest, TreadmillHeartRateIsShown) {
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->feed(channel.packet(140));
        EXPECT_DOUBLE_EQ(this->heart(), 140) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, PacketWithoutHeartRateDoesNotReplaceItWithMissingWatch) {
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->device->externalHeart = 0; // Android without a Wear OS watch
        this->feed(channel.packet(140));
        this->feedNoHeart();
        EXPECT_DOUBLE_EQ(this->heart(), 140) << channel.name;
        EXPECT_EQ(this->device->externalReads, 0u) << channel.name;
        // The external source is still called, only told to keep the heart rate (on iOS it sends the workout values).
        EXPECT_EQ(this->device->externalKeeps, 1u) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, TreadmillHeartRateIsKeptUntilTheWindowEnds) {
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->device->externalHeart = 110;
        this->feed(channel.packet(140));
        this->device->ageDeviceHeart(2900);
        this->feedNoHeart();
        EXPECT_DOUBLE_EQ(this->heart(), 140) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, ExternalSourceIsUsedAfterTheWindowExpires) {
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->device->externalHeart = 110;
        this->feed(channel.packet(140));
        this->expire();
        this->feedNoHeart();
        EXPECT_DOUBLE_EQ(this->heart(), 110) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, ExplicitZeroKeepsTheRecentValueThenFallsBack) {
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->device->externalHeart = 110;
        this->feed(channel.packet(140));
        this->feed(channel.packet(0));
        EXPECT_DOUBLE_EQ(this->heart(), 140) << channel.name;
        this->expire();
        this->feed(channel.packet(0));
        EXPECT_DOUBLE_EQ(this->heart(), 110) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, MissingFieldKeepsTheRecentValueThenFallsBack) {
    for (const HeartChannel &channel : TypeParam::channels()) {
        if (!channel.withoutHeartField)
            continue;
        this->fresh();
        this->device->externalHeart = 110;
        this->feed(channel.packet(140));
        this->feed(channel.withoutHeartField());
        EXPECT_DOUBLE_EQ(this->heart(), 140) << channel.name;
        this->expire();
        this->feed(channel.withoutHeartField());
        EXPECT_DOUBLE_EQ(this->heart(), 110) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, IgnoreBuiltInHeartRateUsesTheExternalSource) {
    this->settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->device->externalHeart = 110;
        this->feed(channel.packet(140));
        EXPECT_DOUBLE_EQ(this->heart(), 110) << channel.name;
        this->feedNoHeart();
        EXPECT_DOUBLE_EQ(this->heart(), 110) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, SelectedBeltIsNotOverwrittenByTheTreadmill) {
    this->selectBelt(QStringLiteral("Polar H10 12345678"));
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        this->device->externalHeart = 110;
        this->device->heartRate(130);
        this->feed(channel.packet(140));
        this->feedNoHeart();
        EXPECT_DOUBLE_EQ(this->heart(), 130) << channel.name;
        EXPECT_EQ(this->device->externalReads + this->device->externalKeeps, 0u) << channel.name;
    }
}

// --- A belt is selected: the treadmill value is only remembered, to be offered when the belt is not found ---

TYPED_TEST(TreadmillHeartRateTest, UnusedTreadmillHeartRateIsRemembered) {
    this->selectBelt(QStringLiteral("Polar H10 12345678"));
    for (const HeartChannel &channel : TypeParam::channels()) {
        this->fresh();
        EXPECT_EQ(this->device->unusedDeviceHeart(), 0) << channel.name;
        this->feed(channel.packet(140));
        this->feedNoHeart(); // a packet without a heart rate doesn't forget it
        this->feed(channel.packet(255)); // neither does 0xFF, "no heart rate"
        EXPECT_EQ(this->device->unusedDeviceHeart(), 140) << channel.name;
        EXPECT_DOUBLE_EQ(this->heart(), 0) << channel.name;
        EXPECT_EQ(this->device->currentHeart().updateSequence(), 0u) << channel.name;
        this->device->ageUnusedDeviceHeart(3001);
        EXPECT_EQ(this->device->unusedDeviceHeart(), 0) << channel.name;
        EXPECT_EQ(this->device->unusedDeviceHeart(10000), 140) << channel.name;
    }
}

TYPED_TEST(TreadmillHeartRateTest, UsedOrIgnoredTreadmillHeartRateIsNotOffered) {
    this->feedHeart(140);
    EXPECT_EQ(this->device->unusedDeviceHeart(), 0); // no belt: it is the heart rate shown
    this->selectBelt(QStringLiteral("Polar H10 12345678"));
    this->settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    this->feedHeart(141);
    EXPECT_EQ(this->device->unusedDeviceHeart(), 0);
}

// --- Treadmill without heart rate: the external source keeps working as before ---

TYPED_TEST(TreadmillHeartRateTest, WearOsHeartRateIsUsedWhenTheTreadmillSendsNone) {
    this->device->externalHeart = 120;
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 120);
    this->device->externalHeart = 121;
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 121);
}

TYPED_TEST(TreadmillHeartRateTest, ExplicitZeroWithoutARecentValueUsesTheExternalSource) {
    this->device->externalHeart = 120;
    this->feedHeart(0);
    EXPECT_DOUBLE_EQ(this->heart(), 120);
}

// --- Treadmill HR PID: the heart rate it reads must not drop to 0 between treadmill packets ---

TYPED_TEST(TreadmillHeartRateTest, HeartRateNeverDropsToZeroBetweenTreadmillPackets) {
    this->device->externalHeart = 0;
    std::vector<double> seen;
    for (int i = 0; i < 20; ++i) {
        this->feedHeart(uint8_t(130 + i));
        seen.push_back(this->heart());
        this->feedNoHeart();
        seen.push_back(this->heart());
    }
    for (std::size_t i = 0; i < seen.size(); ++i)
        EXPECT_GE(seen[i], 130) << "sample " << i;
    EXPECT_DOUBLE_EQ(this->heart(), 149);
}

// --- External BLE heart rate belt: disconnection and reconnection ---

TYPED_TEST(TreadmillHeartRateTest, BeltDisconnectionAndReconnection) {
    this->selectBelt(QStringLiteral("Polar H10 12345678"));
    this->device->heartRate(130);
    this->feedHeart(140);
    EXPECT_DOUBLE_EQ(this->heart(), 130);
    // heartratebelt reports 0 once nothing is received for NO_HEART_RATE_TIMEOUT (a lost connection too); with a belt
    // selected the treadmill value is not used, as before.
    this->device->heartRate(0);
    this->feedHeart(140);
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 0);
    this->device->heartRate(125);
    this->feedHeart(141);
    EXPECT_DOUBLE_EQ(this->heart(), 125);
}

// --- Switching heart rate settings during a workout ---

TYPED_TEST(TreadmillHeartRateTest, SwitchingFromBeltToTreadmillDuringAWorkout) {
    this->selectBelt(QStringLiteral("Polar H10 12345678"));
    this->device->heartRate(130);
    this->feedHeart(140);
    EXPECT_DOUBLE_EQ(this->heart(), 130);
    this->selectBelt(QStringLiteral("Disabled"));
    this->feedHeart(141);
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 141);
}

TYPED_TEST(TreadmillHeartRateTest, SwitchingFromTreadmillToBeltDuringAWorkout) {
    this->feedHeart(140);
    this->selectBelt(QStringLiteral("Polar H10 12345678"));
    this->device->heartRate(130);
    this->feedHeart(141);
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 130);
}

TYPED_TEST(TreadmillHeartRateTest, EnablingIgnoreBuiltInInvalidatesTheRecentTreadmillValue) {
    this->device->externalHeart = 110;
    this->feedHeart(140);
    this->settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 110);
}

TYPED_TEST(TreadmillHeartRateTest, DisablingIgnoreBuiltInUsesTheTreadmillAgain) {
    this->settings.qsettings.setValue(QZSettings::heart_ignore_builtin, true);
    this->device->externalHeart = 110;
    this->feedHeart(140);
    EXPECT_DOUBLE_EQ(this->heart(), 110);
    this->settings.qsettings.setValue(QZSettings::heart_ignore_builtin, false);
    this->feedHeart(141);
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 141);
}

// --- Garmin Companion ---

TYPED_TEST(TreadmillHeartRateTest, GarminIsUsedOnlyWithoutARecentTreadmillValue) {
    this->device->source = ExternalSource::Garmin;
    this->device->externalHeart = 100;
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 100);
    EXPECT_EQ(this->device->externalReads, 1u);
    this->feedHeart(140);
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 140);
    EXPECT_EQ(this->device->externalReads, 1u); // Garmin is not read while the treadmill value is recent
    this->expire();
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 100);
    EXPECT_EQ(this->device->externalReads, 2u);
}

// --- Apple Watch / HealthKit ---

TYPED_TEST(TreadmillHeartRateTest, AppleWatchStillReceivesWorkoutDataWhileTheTreadmillValueIsKept) {
    this->device->source = ExternalSource::AppleWatch;
    this->device->externalHeart = 120;
    this->feedHeart(140);
    const unsigned before = this->device->watchWorkoutUpdates;
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 140);
    EXPECT_EQ(this->device->watchWorkoutUpdates, before + 1);
    EXPECT_FALSE(this->device->fromHealthKit());
}

TYPED_TEST(TreadmillHeartRateTest, HealthKitSourceTrackingWithTheSameBpm) {
    this->device->source = ExternalSource::AppleWatch;
    this->device->externalHeart = 120;
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 120);
    EXPECT_TRUE(this->device->fromHealthKit());
    // The treadmill reports the same BPM: the source still changes to the device.
    this->feedHeart(120);
    EXPECT_DOUBLE_EQ(this->heart(), 120);
    EXPECT_FALSE(this->device->fromHealthKit());
    // A packet without heart rate within the window keeps the device as the source.
    this->feedNoHeart();
    EXPECT_FALSE(this->device->fromHealthKit());
    // After the window the watch is the source again, with the same BPM.
    this->expire();
    this->feedNoHeart();
    EXPECT_DOUBLE_EQ(this->heart(), 120);
    EXPECT_TRUE(this->device->fromHealthKit());
}


TEST(SoleServiceDiscovery, WindowsExperimentalSkipsUnrelatedServices) {
    const QBluetoothUuid stuck(QStringLiteral("49535343-5d82-6099-9348-7aac4d5fbc51"));
    const QBluetoothUuid sole(QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455"));
    const QList<QBluetoothUuid> services{QBluetoothUuid(quint16(0x1826)), stuck, sole};
    const auto selected = TreadmillHeartRateTestAccess::soleServices(services, true, true);
    ASSERT_EQ(selected.size(), 1);
    EXPECT_EQ(selected.first(), sole);
}

TEST(SoleServiceDiscovery, OtherModesAndMissingServiceKeepExistingDiscovery) {
    const QBluetoothUuid stuck(QStringLiteral("49535343-5d82-6099-9348-7aac4d5fbc51"));
    const QBluetoothUuid sole(QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455"));
    const QList<QBluetoothUuid> services{stuck, sole};
    EXPECT_EQ(TreadmillHeartRateTestAccess::soleServices(services, false, true), services);
    EXPECT_EQ(TreadmillHeartRateTestAccess::soleServices(services, true, false), services);
    const QList<QBluetoothUuid> withoutSole{stuck};
    EXPECT_EQ(TreadmillHeartRateTestAccess::soleServices(withoutSole, true, true), withoutSole);
}

TEST(SoleWindowsDiagnostics, MotionRequiresInitializedFreshTelemetryOnlyInGuardedMode) {
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleMotionAllowed(false, false, false, -1));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, false, true, 0));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, true, false, -1));
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, true, true, 0));
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, true, true, 8000));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, true, true, 8001));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, true, true, -1));
    // Reconnect / invalid service invalidates the age even if initialization was previously completed.
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(true, true, false, 0));
}

TEST(SoleWindowsDiagnostics, OnlyRecognizedSoleTelemetryCanEnableMotion) {
    const QBluetoothUuid notify(QStringLiteral("49535343-1e4d-4bd9-ba61-23c647249616"));
    const QBluetoothUuid other(QStringLiteral("49535343-4c8a-39b3-2f49-511cff073b7e"));
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleTelemetryFrame(notify, QByteArray(18, '\0')));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleTelemetryFrame(notify, QByteArray(5, '\0')));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleTelemetryFrame(notify, QByteArray(17, '\0')));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleTelemetryFrame(other, QByteArray(18, '\0')));
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleTelemetryFrame(QBluetoothUuid(quint16(0x2ACD)), QByteArray(18, '\0')));
}

#ifdef Q_OS_WIN
using SoleWindowsDiagnosticsTest = TreadmillHeartRateTest<SoleF80>;

TEST_F(SoleWindowsDiagnosticsTest, MissingFeedbackClearsMotionButNotStopAndTelemetryRestoresControl) {
    auto &sole = *device;
    TreadmillHeartRateTestAccess::enableSoleWindowsGuard(sole);
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(sole));

    TreadmillHeartRateTestAccess::queueSoleRequests(sole);
    sole.forceSpeed(4);
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleMotionRequestsDiscarded(sole));
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleStopPreserved(sole));

    TreadmillHeartRateTestAccess::queueSoleRequests(sole);
    sole.forceIncline(2);
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleMotionRequestsDiscarded(sole));
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleStopPreserved(sole));

    feed(soleCustomHeart(100));
    EXPECT_TRUE(TreadmillHeartRateTestAccess::soleMotionAllowed(sole));
    TreadmillHeartRateTestAccess::enableSoleWindowsGuard(sole); // reset connection feedback
    EXPECT_FALSE(TreadmillHeartRateTestAccess::soleMotionAllowed(sole));
}
#endif
