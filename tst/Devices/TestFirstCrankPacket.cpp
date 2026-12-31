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

    struct Frame {
        const char *packet;
        double cadence;
    };
    // the frames of a log one after the other
    template <class Device, size_t N> void play(Device &device, const Frame (&frames)[N]) {
        for (const Frame &frame : frames)
            expect(device, frame.packet, frame.cadence, frame.packet);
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

// The ride of the same log, up to the first stop: the frames where the turns change, with the cadence of the log.
// Only the first one is different now (it was 726). The bike itself sends the 53 turns of the second frame
TEST_F(FirstCrankPacketTest, NpeCableRide) {
    npecablebike device(false, false);
    const Frame frames[] = {
        {"029c008d33", 0}, {"02d100af69", 234.978}, {"02d3001972", 57.0474}, {"02d400bb75", 66.0645},
        {"02d5004279", 68.0399}, {"02d6008b7c", 73.0559}, {"02d700a87f", 77.0891}, {"02d9004c85", 85.097},
        {"02da00e787", 92.1139}, {"02dc00e78c", 96.0}, {"02dd006d8f", 95.1084}, {"02df006d94", 96.0},
        {"02e000e696", 97.0616}, {"02e200ca9b", 98.147}, {"02e400caa0", 96.0}, {"02e50050a3", 95.1084},
        {"02e70050a8", 96.0}, {"02e800d0aa", 96.0}, {"02ea00d0af", 96.0}, {"02ec00d0b4", 96.0}, {"02ed0050b7", 96.0},
        {"02ef0050bc", 96.0}, {"02f000d0be", 96.0}, {"02f200d0c3", 96.0}, {"02f400d0c8", 96.0},
        {"02f50049cb", 97.0616}, {"02f7003bd0", 97.0616}, {"02f9002dd5", 97.0616}, {"02fa00a6d7", 97.0616},
        {"02fc0098dc", 97.0616}, {"02fd0011df", 97.0616}, {"02ff00f5e3", 98.147}, {"020101d9e8", 98.147},
        {"0202014beb", 98.147}, {"0204012ff0", 98.147}, {"02060113f5", 98.147}, {"02070185f7", 98.147},
        {"02090177fc", 97.0616}, {"020a01fdfe", 95.1084}, {"020b015e02", 71.0289}, {"020c01f207", 43.0252}};
    play(device, frames);
}

// #4014, a THINK X: the frames where the turns change, with the cadence QZ wrote in the log
TEST_F(FirstCrankPacketTest, ThinkXRide) {
    ftmsbike device(false, false, 4, 1.0);
    const Frame ride[] = {
        {"340031009c23660000001e3d2100979a", 0}, {"34004100b124690000007e452200d09e", 56.8363},
        {"34003c00f0256c000000d24d230013a3", 56.3153}, {"34003d00eb2771000000a95b240047a7", 57.1004},
        {"34004000332974000000e463250077ab", 57.3134}, {"340040001f2a7600000059692600aeaf", 56.9416},
        {"34003d005d2b7900000088712700d1b3", 58.017}, {"34003900952c7c000000b7792800f2b7", 58.1268},
        {"34003300b42d7f000000fa81290017bc", 57.9076}, {"34003700662e8100000082872a0052c0", 56.7313},
        {"34003a008e2f84000000ce8f2b0091c4", 56.5225}, {"34003d0060308600000053952c00cec8", 56.6267},
        {"34004a00c83189000000759d2d0000cd", 57.2067}, {"34003e001d338c00000091a52e0028d1", 57.7444},
        {"34003d0055348f000000adad2f0050d5", 57.7444}, {"34004a0034359100000008b3300073d9", 58.017},
        {"3400400093369400000013bb310090dd", 58.3476}, {"34003a00c8379700000024c33200b1e1", 58.1268},
        {"34003c0003399a00000042cb3300c9e5", 58.626}, {"34003d00cc399c000000acd03400e5e9", 58.403},
        {"340040000a3b9f000000cad835000bee", 57.8531}, {"34003c003f3ca2000000e8e0360033f2", 57.7444}};
    play(device, ride);
    // In the log the cadence is already 0 here, from the power meter of the rider: the test waits for the stop instead
    FirstCrankPacketTestAccess::silence(device, 3);
    expect(device, ride[21].packet, 0, "standing");
    // the trainer starts its counters again from 0: no cadence from this packet, and the ride goes on
    const Frame again[] = {
        {"34000000213da700000042ef00000000", 0}, {"34005700823fb4000000201a0100fd04", 48.1128},
        {"340050005441b70000001e230200a809", 51.4142}, {"34004b006a42b9000000ec280300240e", 53.5192},
        {"34003400cc43bc000000983104008712", 54.7106}, {"34000c007544be0000008f370500e616", 54.9062},
        {"340003008544c1000000f4400600831b", 52.0237}, {"340029001346c60000006a5007001720", 52.4232},
        {"34002d00a846c80000009e560800ad24", 52.3339}, {"34003b005d47ca000000b45c09003d29", 52.6027}};
    play(device, again);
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
