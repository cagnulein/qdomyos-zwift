#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/cycleopsphantombike/cycleopsphantombike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/npecablebike/npecablebike.h"
#include "devices/wahookickrsnapbike/wahookickrsnapbike.h"

// A trainer counts the turns of the crank from the moment it is switched on. The first packet after the connection has
// all of them, and nobody is pedalling yet

class FirstCrankPacketTestAccess {
  public:
    static void receive(wahookickrsnapbike &device, const char *hex) {
        device.handleCharacteristicValueChanged(QBluetoothUuid(QBluetoothUuid::CyclingPowerMeasurement),
                                                QByteArray::fromHex(hex));
    }
    static void receive(cycleopsphantombike &device, const char *hex) {
        device.processCharacteristic(QBluetoothUuid(QBluetoothUuid::CyclingPowerMeasurement), QByteArray::fromHex(hex));
    }
    static void receive(ftmsbike &device, const char *hex) {
        device.THINK_X = true;
        device.processCharacteristic(QBluetoothUuid(QBluetoothUuid::CyclingPowerMeasurement), QByteArray::fromHex(hex));
    }
    static void receive(npecablebike &device, const char *hex) {
        device.processCharacteristic(QBluetoothUuid(quint16(0x2A5B)), QByteArray::fromHex(hex));
    }
    template <class Device> static void silence(Device &device, int seconds) {
        device.lastRevsChanged = device.lastRevsChanged.addSecs(-seconds);
        device.lastGoodCadence = device.lastGoodCadence.addSecs(-seconds);
    }
    static void receiveCsc(cycleopsphantombike &device, const char *hex) {
        device.processCharacteristic(QBluetoothUuid(quint16(0x2A5B)), QByteArray::fromHex(hex));
    }
    template <class Device> static double distance(Device &device) { return device.Distance.value(); }
};

namespace {
class FirstCrankPacketTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FirstCrankPacket")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::speed_power_based, false);
        settings.qsettings.setValue(QZSettings::cadence_sensor_speed_ratio, 0.33);
    }
    void TearDown() override { settings.deactivate(); }

    template <class Device> void expect(Device &device, const char *packet, double cadence, const char *what) {
        FirstCrankPacketTestAccess::receive(device, packet);
        EXPECT_NEAR(device.currentCadence().value(), cadence, 0.001) << what;
        EXPECT_NEAR(device.currentSpeed().value(), cadence * 0.33, 0.001) << what;
    }

    // the turns of the first packet, then the same steps for all the drivers
    template <class Device> void ride(Device &device, const char *(&packets)[7]) {
        expect(device, packets[0], 0, "first packet");
        expect(device, packets[0], 0, "the same again");
        EXPECT_DOUBLE_EQ(FirstCrankPacketTestAccess::distance(device), 0);
        expect(device, packets[1], 60, "a turn in 1024 ticks");
        expect(device, packets[2], 1.5, "a turn after a stand of 40 seconds");
        expect(device, packets[3], 60, "a turn in 1024 ticks");
        FirstCrankPacketTestAccess::silence(device, 70);
        expect(device, packets[3], 0, "a stand of 70 seconds, the packets go on");
        expect(device, packets[4], 0, "the first turn after it: only 6 seconds more in the packet");
        expect(device, packets[5], 60, "and counts on");
        FirstCrankPacketTestAccess::silence(device, 70);
        expect(device, packets[6], 0, "no packets for 70 seconds, 100 turns: only 6 seconds more in the packet");
    }
};
} // namespace

// #4717: the first packet is the one of the log, QZ had 138409 rpm, 45675 km/h and 89 km. The others count on from it
TEST_F(FirstCrankPacketTest, WahooKickr) {
    wahookickrsnapbike device(false, false, 4, 1.0);
    const char *packets[] = {"34000000bcc2875d0000cd14d41ccc0c", "34000000bcc2875d0000cd14d51ccc10",
                             "34000000bcc2875d0000cd14d61cccb0", "34000000bcc2875d0000cd14d71cccb4",
                             "34000000bcc2875d0000cd14d81ccccc", "34000000bcc2875d0000cd14d91cccd0",
                             "34000000bcc2875d0000cd143d1dcce8"};
    ride(device, packets);
}

TEST_F(FirstCrankPacketTest, CycleOpsPhantom) {
    cycleopsphantombike device(false, false);
    const char *packets[] = {"20000000d41ccc0c", "20000000d51ccc10", "20000000d61cccb0",
                             "20000000d71cccb4", "20000000d81ccccc", "20000000d91cccd0", "200000003d1dcce8"};
    ride(device, packets);
}

// ftmsbike takes the cadence of the THINK X from the power packet
TEST_F(FirstCrankPacketTest, ThinkX) {
    ftmsbike device(false, false, 4, 1.0);
    const char *packets[] = {"20000000d41ccc0c", "20000000d51ccc10", "20000000d61cccb0",
                             "20000000d71cccb4", "20000000d81ccccc", "20000000d91cccd0", "200000003d1dcce8"};
    ride(device, packets);
}

// #5867, an ICG IC6: the first packet is the one of the log, QZ had 726 rpm and 240 km/h. The others count on
TEST_F(FirstCrankPacketTest, NpeCable) {
    npecablebike device(false, false);
    const char *packets[] = {"029c008d33", "029d008d37", "029e008dd7", "029f008ddb",
                             "02a0008df3", "02a1008df7", "0205018d0f"};
    ride(device, packets);
}

// A sensor of the wheel for the cadence: 32 bits
TEST_F(FirstCrankPacketTest, NpeCableOnlyTheWheel) {
    npecablebike device(false, false);
    expect(device, "01701101000004", 0, "70000 turns: the first packet");
    expect(device, "01711101000008", 60, "a turn in 1024 ticks");
}

// The other packet of the crank (2A5B), used only with a power above 0
TEST_F(FirstCrankPacketTest, CycleOpsPhantomCadencePacket) {
    cycleopsphantombike device(false, false);
    auto expectCsc = [&](const char *packet, double cadence) {
        FirstCrankPacketTestAccess::receiveCsc(device, packet);
        EXPECT_NEAR(device.currentCadence().value(), cadence, 0.001) << packet;
    };
    FirstCrankPacketTestAccess::receive(device, "00006400"); // 100 W
    expectCsc("020a008813", 0);                              // 10 turns at 5000 ticks
    expectCsc("020b008817", 60);                             // 1024 ticks later
    expectCsc("020c0088b7", 1.5);                            // a stand of 40 seconds
    FirstCrankPacketTestAccess::silence(device, 70);
    expectCsc("020c0088b7", 0);
    expectCsc("020d0088cf", 0); // a stand of 70 seconds: only 6 seconds more in the packet
    expectCsc("020e0088d3", 60);
}

// A trainer without the crank: the turns of the wheel, 32 bits and 2048 ticks in a second
TEST_F(FirstCrankPacketTest, OnlyTheWheel) {
    wahookickrsnapbike kickr(false, false, 4, 1.0);
    cycleopsphantombike cycleops(false, false);
    const char *packets[] = {"10000000711101000008", "10000000721101000010", "10000000731101000028"};
    const double cadence[] = {0, 30, 0}; // half of the turns of the wheel
    for (int i = 0; i < 3; i++) {
        if (i == 2) { // a stand of 35 seconds, the time starts again every 32: only 3 seconds more in the packet
            FirstCrankPacketTestAccess::silence(kickr, 35);
            FirstCrankPacketTestAccess::silence(cycleops, 35);
            expect(kickr, packets[1], 0, "standing");
            expect(cycleops, packets[1], 0, "standing");
        }
        expect(kickr, packets[i], cadence[i], packets[i]);
        expect(cycleops, packets[i], cadence[i], packets[i]);
    }
}

// Every 65536 ticks the time in the packet starts again
TEST_F(FirstCrankPacketTest, TheTimeStartsAgain) {
    wahookickrsnapbike device(false, false, 4, 1.0);
    expect(device, "20000000010000fe", 0, "first packet");
    expect(device, "2000000002000002", 60, "1024 ticks later");
}
