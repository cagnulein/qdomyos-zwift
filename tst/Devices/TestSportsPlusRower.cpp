#include "devices/sportsplusrower/sportsplusrower.h"
#include "devices/sportsplusbike/sportsplusbike.h"
#include "devices/bluetooth.h"
#include "devices/deviceregistry.h"
#include "Tools/testsettings.h"
#include "qzsettings.h"

#include <gtest/gtest.h>

namespace {
class SportsPlusCardiofitRower : public testing::Test {
protected:
    TestSettings settings{QStringLiteral("Roberto Viola"), QStringLiteral("QDomyos-Zwift Cardiofit tests")};
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
    }
    void TearDown() override { settings.deactivate(); }
};
bool receivePacket(sportsplusrower &device, const char *packet) {
    return QMetaObject::invokeMethod(&device, "characteristicChanged", Qt::DirectConnection,
                                     Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()),
                                     Q_ARG(QByteArray, QByteArray::fromHex(packet)));
}
} // namespace

TEST_F(SportsPlusCardiofitRower, RecordsRowingMetricsFromConsoleFrames) {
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

TEST_F(SportsPlusCardiofitRower, HandlesConsoleAndWorkoutResets) {
    sportsplusrower device(false, false, true);
    ASSERT_TRUE(receivePacket(device, "202000190009000200000064"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 0.0);
    EXPECT_DOUBLE_EQ(device.odometer(), 0.0);

    ASSERT_TRUE(receivePacket(device, "202000000000000000000040"));
    ASSERT_TRUE(receivePacket(device, "202000020001000000000043"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 2.0);
    EXPECT_NEAR(device.odometer(), 0.01, 1e-9);

    device.clearStats();
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 0.0);
    EXPECT_NEAR(device.odometer(), 0.0, 1e-9);
    ASSERT_TRUE(receivePacket(device, "202000030001000000000044"));
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 1.0);
    EXPECT_DOUBLE_EQ(device.odometer(), 0.0);
}

TEST_F(SportsPlusCardiofitRower, IgnoresMalformedAndLegacyFrames) {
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

TEST_F(SportsPlusCardiofitRower, RoutingKeepsCardiofitBikeAndCareDefaults) {
    struct Scenario {
        const char *name;
        bool enabled;
        bool rower;
    };
    const Scenario scenarios[] = {
        {"Cardiofit", false, false},
        {"cArDiOfIt", true, true},
        {"CardiofitBike", true, false},
        {"CARE113770737", true, false},
        {"CARE10692135", false, true},
        {"CARE10692135", true, true},
        {"VMAX", true, true},
    };
    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    for (const Scenario &scenario : scenarios) {
        SCOPED_TRACE(scenario.name);
        settings.qsettings.setValue(QZSettings::sportplus_sp_mr_009_ie, scenario.enabled);
        QBluetoothDeviceInfo info(QBluetoothUuid(QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002")),
                                  QString::fromLatin1(scenario.name), 0);
        const auto *entry = DeviceRegistry::match(info);
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(entry->type, scenario.rower ? ROWING : BIKE);
        EXPECT_EQ(entry->id, scenario.rower ? QStringLiteral("sportsplusrower") : QStringLiteral("sportsplusbike"));

        bluetooth manager(options);
        manager.homeformLoaded = true;
        manager.deviceDiscovered(info);
        ASSERT_NE(manager.device(), nullptr);
        EXPECT_EQ(dynamic_cast<sportsplusrower *>(manager.device()) != nullptr, scenario.rower);
        EXPECT_EQ(dynamic_cast<sportsplusbike *>(manager.device()) != nullptr, !scenario.rower);
        manager.restart();
    }
}
