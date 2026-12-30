#include <gtest/gtest.h>

#include <QSettings>

#include "devices/bluetooth.h"
#include "qzsettings.h"

// The search for the chosen cadence and power sensors (a footpod too) after the fitness machine is connected: which
// sensor is searched for, and which device found is it.

namespace {
const QString footpod = QStringLiteral("RUNNING SENSOR V11");

class ChosenSensorSearch : public testing::Test {
  protected:
    const QStringList keys = {QZSettings::cadence_sensor_name,   QZSettings::cadence_sensor_as_bike,
                              QZSettings::cadence_sensor_as_treadmill, QZSettings::power_sensor_name,
                              QZSettings::power_sensor_as_bike,  QZSettings::power_sensor_as_treadmill,
                              QZSettings::speed_sensor_name,     QZSettings::speed_sensor_as_bike};
    QHash<QString, QVariant> saved;
    QSettings settings;

    void SetUp() override {
        for (const QString &key : keys) {
            if (settings.contains(key))
                saved.insert(key, settings.value(key));
            settings.remove(key);
        }
    }
    void TearDown() override {
        for (const QString &key : keys) {
            if (saved.contains(key))
                settings.setValue(key, saved.value(key));
            else
                settings.remove(key);
        }
    }
};
} // namespace

TEST_F(ChosenSensorSearch, NoneChosenByDefault) {
    EXPECT_TRUE(bluetooth::chosenCadenceSensor().isEmpty());
    EXPECT_TRUE(bluetooth::chosenPowerSensor().isEmpty());
}

TEST_F(ChosenSensorSearch, FootpodChosenAsPowerSensor) {
    settings.setValue(QZSettings::power_sensor_name, footpod);
    EXPECT_EQ(bluetooth::chosenPowerSensor(), footpod);
    EXPECT_TRUE(bluetooth::chosenCadenceSensor().isEmpty());
}

// used as the bike or the treadmill it is the machine itself, found by the search for the machine
TEST_F(ChosenSensorSearch, SensorUsedAsTheMachineIsNotSearchedFor) {
    settings.setValue(QZSettings::power_sensor_name, footpod);
    settings.setValue(QZSettings::power_sensor_as_treadmill, true);
    EXPECT_TRUE(bluetooth::chosenPowerSensor().isEmpty());
    settings.setValue(QZSettings::power_sensor_as_treadmill, false);
    settings.setValue(QZSettings::power_sensor_as_bike, true);
    EXPECT_TRUE(bluetooth::chosenPowerSensor().isEmpty());

    settings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("Wahoo CADENCE"));
    EXPECT_FALSE(bluetooth::chosenCadenceSensor().isEmpty());
    settings.setValue(QZSettings::cadence_sensor_as_bike, true);
    EXPECT_TRUE(bluetooth::chosenCadenceSensor().isEmpty());
    // a speed sensor is the bike: the cadence sensor stays beside it, as before
    settings.setValue(QZSettings::speed_sensor_name, QStringLiteral("Wahoo SPEED"));
    settings.setValue(QZSettings::speed_sensor_as_bike, true);
    EXPECT_FALSE(bluetooth::chosenCadenceSensor().isEmpty());
}

TEST_F(ChosenSensorSearch, OnlyTheChosenDeviceIsTheSensor) {
    EXPECT_TRUE(bluetooth::isChosenSensor(footpod, footpod));
    EXPECT_TRUE(bluetooth::isChosenSensor(QStringLiteral("Stryd"), QStringLiteral("Stryd5")));
    EXPECT_FALSE(bluetooth::isChosenSensor(footpod, QStringLiteral("Focus Fitness Jet 8")));
    EXPECT_FALSE(bluetooth::isChosenSensor(footpod, QString()));
    // nothing chosen: no device is the sensor, one named Disabled neither
    EXPECT_FALSE(bluetooth::isChosenSensor(QString(), footpod));
    EXPECT_FALSE(bluetooth::isChosenSensor(QStringLiteral("Disabled"), QStringLiteral("Disabled")));
}

TEST_F(ChosenSensorSearch, SpeedSensorUsedAsTheBikeIsNotTheCadenceSensorToo) {
    const QString cadence = QStringLiteral("XOSS");
    EXPECT_FALSE(bluetooth::isChosenSensor(cadence, QStringLiteral("XOSS_VOR_S1"), QStringLiteral("XOSS_VOR_S1")));
    EXPECT_TRUE(bluetooth::isChosenSensor(cadence, QStringLiteral("XOSS_VOR_C2"), QStringLiteral("XOSS_VOR_S1")));
}

// QZ makes no power sensor beside the other machines: the tiles are not buttons for it there
TEST_F(ChosenSensorSearch, PowerSensorOnlyBesideABikeOrATreadmill) {
    EXPECT_TRUE(bluetooth::usesPowerSensor(BIKE));
    EXPECT_TRUE(bluetooth::usesPowerSensor(TREADMILL));
    EXPECT_FALSE(bluetooth::usesPowerSensor(ROWING));
    EXPECT_FALSE(bluetooth::usesPowerSensor(ELLIPTICAL));
}
