#include "devices/sportsplusrower/sportsplusrower.h"

#include <gtest/gtest.h>

namespace {
bool receivePacket(sportsplusrower &device, const char *packet) {
    return QMetaObject::invokeMethod(&device, "characteristicChanged", Qt::DirectConnection,
                                     Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()),
                                     Q_ARG(QByteArray, QByteArray::fromHex(packet)));
}
} // namespace

TEST(SportsPlusCardiofitRower, RecordsRowingMetricsFromConsoleFrames) {
    sportsplusrower device(false, false, true);
    EXPECT_EQ(device.deviceType(), ROWING);

    ASSERT_TRUE(receivePacket(device, "202000000000000000000040"));
    ASSERT_TRUE(receivePacket(device, "202000190009000200000064"));
    ASSERT_TRUE(receivePacket(device, "202000190009000200000064"));
    ASSERT_TRUE(receivePacket(device, "20300034000800020000008e"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 19.0);
    EXPECT_NEAR(device.odometer(), 0.09, 1e-9);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 34.0);
    EXPECT_GT(device.currentSpeed().value(), 0);

    ASSERT_TRUE(receivePacket(device, "20300000000900020000005b"));
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 0.0);
    EXPECT_DOUBLE_EQ(device.currentSpeed().value(), 0.0);
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 19.0);
}

TEST(SportsPlusCardiofitRower, HandlesConsoleAndWorkoutResets) {
    sportsplusrower device(false, false, true);
    ASSERT_TRUE(receivePacket(device, "202000190009000200000064"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 0.0);
    EXPECT_DOUBLE_EQ(device.odometer(), 0.0);

    ASSERT_TRUE(receivePacket(device, "202000000000000000000040"));
    ASSERT_TRUE(receivePacket(device, "202000020001000000000043"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 2.0);
    EXPECT_NEAR(device.odometer(), 0.01, 1e-9);

    device.clearStats();
    ASSERT_TRUE(receivePacket(device, "202000030001000000000044"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 1.0);
    EXPECT_DOUBLE_EQ(device.odometer(), 0.0);
}

TEST(SportsPlusCardiofitRower, IgnoresMalformedAndLegacyFrames) {
    sportsplusrower device(false, false, true);
    ASSERT_TRUE(receivePacket(device, "202000000000000000000040"));
    ASSERT_TRUE(receivePacket(device, "202000190009000200000063")); // Bad checksum.
    ASSERT_TRUE(receivePacket(device, "2020001a0009000200000065")); // Bad BCD.
    ASSERT_TRUE(receivePacket(device, "202000190009"));
    ASSERT_TRUE(receivePacket(device, "201000340000000000000064")); // CARE cadence.
    ASSERT_TRUE(receivePacket(device, "2030003a0008000200000094")); // Bad BCD cadence.
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 0.0);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 0.0);
    EXPECT_DOUBLE_EQ(device.odometer(), 0.0);
}
