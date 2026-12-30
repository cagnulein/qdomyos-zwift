#include <gtest/gtest.h>

#include "devices/stagesbike/stagesbike.h"
#include "qzsettings.h"
#include <QSettings>
#include <vector>

// MYX bike sensor "BKSNSR<serial>": a Cycling Power Measurement with every byte XOR 0xAA.
// The same name check is used by bluetooth::deviceDiscovered() and DeviceRegistry.

TEST(MyxBikeSensor, RecognizesOnlyTheBksnsrPrefix) {
    EXPECT_TRUE(stagesbike::isMyxSensorName(QStringLiteral("BKSNSR0062706")));
    EXPECT_TRUE(stagesbike::isMyxSensorName(QStringLiteral("bksnsr0062706")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QStringLiteral("BKSNS")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QStringLiteral("STAGES BIKE")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QString()));
}

namespace {
class ReplaySettingsGuard {
  public:
    ReplaySettingsGuard() {
        saveAndSet(QZSettings::cadence_sensor_name, QStringLiteral("Disabled"));
        saveAndSet(QZSettings::watt_gain, 1.0);
        saveAndSet(QZSettings::watt_offset, 0.0);
        saveAndSet(QZSettings::watt_max, 2000.0);
    }
    ~ReplaySettingsGuard() {
        for (const auto &entry : entries) {
            if (entry.existed)
                settings.setValue(entry.key, entry.previous);
            else
                settings.remove(entry.key);
        }
    }
  private:
    struct Entry { QString key; bool existed; QVariant previous; };
    void saveAndSet(const QString &key, const QVariant &value) {
        entries.push_back({key, settings.contains(key), settings.value(key)});
        settings.setValue(key, value);
    }
    QSettings settings;
    std::vector<Entry> entries;
};
}

// Exercise the same processing method used by the BLE callback, without requiring BLE hardware.
class MyxBikeSensorReplayAccess {
  public:
    static void setName(stagesbike &bike, const QString &name) {
        bike.myxSensor = stagesbike::isMyxSensorName(name);
    }
    static void receive(stagesbike &bike, const QBluetoothUuid &uuid, const QByteArray &packet) {
        bike.processCharacteristic(uuid, packet);
    }
};

TEST(MyxBikeSensor, ReplayRealMeasurementsThroughStagesBike) {
    ReplaySettingsGuard settingsGuard;
    stagesbike bike(true, true, true);
    MyxBikeSensorReplayAccess::setName(bike, QStringLiteral("BKSNSR0062706"));
    std::vector<uint16_t> power;
    QObject::connect(&bike, &bluetoothdevice::powerChanged, &bike,
                     [&power](uint16_t watts) { power.push_back(watts); });

    // Raw BODi MYX II sensor notifications, with reported values, from:
    // https://github.com/bnevets27/MYX-Power-Cadence-Bridge/issues/2
    // Values here are sensor readings, not an independent calibration reference.
    const QBluetoothUuid measurement(QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement);
    MyxBikeSensorReplayAccess::receive(bike, measurement, QByteArray::fromHex("8aa2fdaabeaa15cbf5ac"));
    ASSERT_EQ(power.size(), 1u);
    EXPECT_EQ(power.back(), 87);
    MyxBikeSensorReplayAccess::receive(bike, measurement, QByteArray::fromHex("8aa2f4aabfaa15cf17ac"));
    ASSERT_EQ(power.size(), 2u);
    EXPECT_EQ(power.back(), 94);
    EXPECT_NEAR(bike.currentCadence().value(), 60.0, 0.01);
    MyxBikeSensorReplayAccess::receive(bike, measurement, QByteArray::fromHex("8aa2f9aabcaa04c3baad"));
    ASSERT_EQ(power.size(), 3u);
    EXPECT_EQ(power.back(), 83);
    EXPECT_NEAR(bike.currentCadence().value(), 60.0 * 1024.0 / 1007.0, 0.01);
}

TEST(MyxBikeSensor, StandardCyclingPowerDeviceIsNotUnmasked) {
    ReplaySettingsGuard settingsGuard;
    stagesbike bike(true, true, true);
    MyxBikeSensorReplayAccess::setName(bike, QStringLiteral("STAGES BIKE"));
    std::vector<uint16_t> power;
    QObject::connect(&bike, &bluetoothdevice::powerChanged, &bike,
                     [&power](uint16_t watts) { power.push_back(watts); });

    // Unmasked cycling power notifications: 100 W, then 200 W at 60 rpm.
    const QBluetoothUuid measurement(QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement);
    MyxBikeSensorReplayAccess::receive(bike, measurement, QByteArray::fromHex("2000640001000004"));
    MyxBikeSensorReplayAccess::receive(bike, measurement, QByteArray::fromHex("2000c80002000008"));
    ASSERT_EQ(power.size(), 2u);
    EXPECT_EQ(power[0], 100);
    EXPECT_EQ(power[1], 200);
    EXPECT_NEAR(bike.currentCadence().value(), 60.0, 0.01);
}
