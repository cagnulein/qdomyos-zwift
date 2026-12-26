#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "currentsetup.h"

// The "Current setup" page: what it shows for a state of QZ. A row is written "role | name | state | level | key".

namespace {

using Snapshot = CurrentSetup::Snapshot;

CurrentSetup::Sensor sensor(CurrentSetup::SensorKind kind, const char *name, CurrentSetup::Link link,
                            int lastValue = 0, bool isTrainer = false) {
    CurrentSetup::Sensor s;
    s.kind = kind;
    s.name = QString::fromLatin1(name);
    s.link = link;
    s.lastValue = lastValue;
    s.isTrainer = isTrainer;
    return s;
}

// chosen in the settings, not found
CurrentSetup::Sensor chosen(CurrentSetup::SensorKind kind, const char *name) {
    CurrentSetup::Sensor s = sensor(kind, name, CurrentSetup::NotConnected);
    s.found = false;
    return s;
}

CurrentSetup::Server server(const char *name, bool listening, int clients) {
    CurrentSetup::Server s;
    s.used = true;
    s.name = QString::fromLatin1(name);
    s.listening = listening;
    s.clients = clients;
    return s;
}

void trainer(Snapshot &setup, BLUETOOTH_TYPE type, const char *name, CurrentSetup::Link link) {
    setup.trainer = true;
    setup.trainerType = type;
    setup.trainerName = QString::fromLatin1(name);
    setup.trainerLink = link;
}

void virtualDevice(Snapshot &setup, CurrentSetup::VirtualKind kind, const char *protocol, const char *name,
                   CurrentSetup::Link link) {
    trainer(setup, BIKE, "BIKE-1", CurrentSetup::Connected);
    setup.virtualKind = kind;
    setup.virtualProtocol = QString::fromLatin1(protocol);
    setup.virtualName = QString::fromLatin1(name);
    setup.virtualLink = link;
}

struct Case {
    const char *what;
    void (*prepare)(Snapshot &setup);
    const char *section;
    std::vector<std::string> rows;
};

std::vector<std::string> rowsOf(const Snapshot &setup, const char *section) {
    std::vector<std::string> list;
    const QVariantList rows = CurrentSetup::rows(setup);
    for (const QVariant &variant : rows) {
        const QVariantMap row = variant.toMap();
        if (row.value(QStringLiteral("section")).toString() != QLatin1String(section))
            continue;
        const QStringList parts{row.value(QStringLiteral("role")).toString(), row.value(QStringLiteral("name")).toString(),
                                row.value(QStringLiteral("state")).toString(),
                                row.value(QStringLiteral("level")).toString(), row.value(QStringLiteral("key")).toString()};
        list.push_back(parts.join(QStringLiteral(" | ")).toUtf8().constData());
    }
    return list;
}

const std::vector<Case> cases{
    // the trainer
    {"no trainer, searching", [](Snapshot &s) { s.search = CurrentSetup::Searching; }, "trainer",
     {"No trainer |  | Searching for the device... | wait | filter_device"}},
    {"no trainer, searching for the one picked in gym mode",
     [](Snapshot &s) {
         s.search = CurrentSetup::Searching;
         s.trainerName = QStringLiteral("GYM-7");
     },
     "trainer", {"No trainer | GYM-7 | Searching for the device... | wait | filter_device"}},
    {"no trainer, the search gave up", [](Snapshot &s) { s.search = CurrentSetup::SearchStopped; }, "trainer",
     {"No trainer |  | Search stopped | bad | filter_device"}},
    {"Bluetooth off", [](Snapshot &s) { s.search = CurrentSetup::BluetoothOff; }, "trainer",
     {"No trainer |  | Bluetooth is off | bad | filter_device"}},
    {"Nearby devices denied", [](Snapshot &s) { s.search = CurrentSetup::NoPermission; }, "trainer",
     {"No trainer |  | Allow \"Nearby devices\" and restart QZ | bad | filter_device"}},
    {"connected", [](Snapshot &s) { trainer(s, BIKE, "BIKE-1", CurrentSetup::Connected); }, "trainer",
     {"Bike | BIKE-1 | Connected | ok | filter_device"}},
    {"connection lost: the object stays", [](Snapshot &s) { trainer(s, TREADMILL, "RUN-1", CurrentSetup::NotConnected); },
     "trainer", {"Treadmill | RUN-1 | Not connected | bad | filter_device"}},
    {"fake", [](Snapshot &s) { trainer(s, ROWING, "", CurrentSetup::Simulated); }, "trainer",
     {"Rower |  | Simulated | wait | filter_device"}},
    {"connected() always true (USB, ANT+)", [](Snapshot &s) { trainer(s, ELLIPTICAL, "", CurrentSetup::Unknown); },
     "trainer", {"Elliptical |  | Connection unknown | unknown | filter_device"}},
    {"no known type", [](Snapshot &s) { trainer(s, UNKNOWN, "X", CurrentSetup::Connected); }, "trainer",
     {"Trainer | X | Connected | ok | filter_device"}},

    // the sensors
    {"none", [](Snapshot &) {}, "sensors", {"No sensors |  |  | wait | "}},
    {"connected, and found but not connected, without a trainer",
     [](Snapshot &s) {
         s.sensors << sensor(CurrentSetup::HeartRate, "HRM-1", CurrentSetup::Connected)
                   << sensor(CurrentSetup::Cadence, "CAD-1", CurrentSetup::NotConnected);
     },
     "sensors",
     {"Heart Rate | HRM-1 | Connected | ok | heart_rate_belt_name",
      "Cadence | CAD-1 | Not connected | bad | cadence_sensor_name"}},
    {"chosen, no trainer yet", [](Snapshot &s) { s.sensors << chosen(CurrentSetup::Power, "PWR-1"); }, "sensors",
     {"Power | PWR-1 | Waiting for the trainer | wait | power_sensor_name"}},
    {"chosen, the trainer is not connected",
     [](Snapshot &s) {
         trainer(s, BIKE, "BIKE-1", CurrentSetup::NotConnected);
         s.sensors << chosen(CurrentSetup::HeartRate, "HRM-1") << chosen(CurrentSetup::EliteSterzo, "STERZO");
     },
     "sensors",
     {"Heart Rate | HRM-1 | Waiting for the trainer | wait | heart_rate_belt_name",
      "Elite Sterzo Smart | STERZO | Waiting for the trainer | wait | elite_sterzo_smart_name"}},
    {"chosen, the trainer is connected",
     [](Snapshot &s) {
         trainer(s, BIKE, "BIKE-1", CurrentSetup::Connected);
         s.sensors << chosen(CurrentSetup::HeartRate, "HRM-1");
     },
     "sensors", {"Heart Rate | HRM-1 | Not connected | bad | heart_rate_belt_name"}},
    {"chosen, the state of the trainer is unknown",
     [](Snapshot &s) {
         trainer(s, BIKE, "", CurrentSetup::Unknown);
         s.sensors << chosen(CurrentSetup::HeartRate, "HRM-1");
     },
     "sensors", {"Heart Rate | HRM-1 | Not connected | bad | heart_rate_belt_name"}},
    {"chosen, but never connected to this machine",
     [](Snapshot &s) {
         trainer(s, ELLIPTICAL, "ELL-1", CurrentSetup::NotConnected);
         s.sensors << chosen(CurrentSetup::Power, "PWR-1") << chosen(CurrentSetup::EliteSterzo, "STERZO")
                   << chosen(CurrentSetup::Cadence, "CAD-1");
     },
     "sensors",
     {"Power | PWR-1 | Not connected | bad | power_sensor_name",
      "Elite Sterzo Smart | STERZO | Not connected | bad | elite_sterzo_smart_name",
      "Cadence | CAD-1 | Waiting for the trainer | wait | cadence_sensor_name"}},
    {"a sensor used as the trainer is not shown twice",
     [](Snapshot &s) {
         trainer(s, BIKE, "PWR-1", CurrentSetup::Connected);
         s.sensors << sensor(CurrentSetup::Power, "PWR-1", CurrentSetup::NotConnected, 0, true);
     },
     "sensors", {"No sensors |  |  | wait | "}},
    {"heart rate without a connection state",
     [](Snapshot &s) {
         s.sensors << sensor(CurrentSetup::AntHeart, "", CurrentSetup::Unknown)
                   << sensor(CurrentSetup::GarminHeart, "", CurrentSetup::Unknown, 132)
                   << sensor(CurrentSetup::WearHeart, "", CurrentSetup::Unknown, 90)
                   << sensor(CurrentSetup::AppleWatchHeart, "", CurrentSetup::Unknown, 91);
     },
     "sensors",
     {"Heart Rate | ANT+ | Connection unknown | unknown | ant_heart",
      "Heart Rate | Garmin | Connection unknown, last value 132 | unknown | garmin_companion",
      "Heart Rate | Wear OS | Connection unknown, last value 90 | unknown | wear_hr_auto_sleep",
      "Heart Rate | Apple Watch | Connection unknown, last value 91 | unknown | heart_rate_belt_name"}},
    {"no setting to open for a sensor found by its name",
     [](Snapshot &s) { s.sensors << sensor(CurrentSetup::Core, "CORE 1", CurrentSetup::Connected); }, "sensors",
     {"CORE | CORE 1 | Connected | ok | "}},

    // the virtual device
    {"no trainer yet", [](Snapshot &) {}, "virtual",
     {"Virtual device |  | It starts when a trainer is connected | wait | virtual_device_enabled"}},
    {"no trainer yet, turned off", [](Snapshot &s) { s.virtualEnabled = false; }, "virtual",
     {"Virtual device |  | Not running | wait | virtual_device_enabled"}},
    {"the trainer is lost", [](Snapshot &s) { trainer(s, BIKE, "BIKE-1", CurrentSetup::NotConnected); }, "virtual",
     {"Virtual device |  | It starts when a trainer is connected | wait | virtual_device_enabled"}},
    {"a trainer without one", [](Snapshot &s) { trainer(s, BIKE, "BIKE-1", CurrentSetup::Connected); }, "virtual",
     {"Virtual device |  | Not running | wait | virtual_device_enabled"}},
    {"bike, no app",
     [](Snapshot &s) { virtualDevice(s, CurrentSetup::VirtualBike, "FTMS", "QZ", CurrentSetup::NotConnected); }, "virtual",
     {"Bike (FTMS) | QZ | No app connected over Bluetooth | wait | virtual_device_enabled",
      "Heart Rate |  | Not sent | wait | bike_heartrate_service"}},
    {"treadmill, an app",
     [](Snapshot &s) {
         virtualDevice(s, CurrentSetup::VirtualTreadmill, "FTMS", "DomyosBridge", CurrentSetup::Connected);
     },
     "virtual",
     {"Treadmill (FTMS) | DomyosBridge | App connected over Bluetooth | ok | virtual_device_enabled",
      "Heart Rate |  | Not sent | wait | bike_heartrate_service"}},
    {"rower, native iOS code",
     [](Snapshot &s) { virtualDevice(s, CurrentSetup::VirtualRower, "PM5", "PM5 430000000", CurrentSetup::Unknown); },
     "virtual",
     {"Rower (PM5) | PM5 430000000 | Connection unknown | unknown | virtual_device_enabled",
      "Heart Rate |  | Not sent | wait | bike_heartrate_service"}},
    {"the Bluetooth of the phone is off, whatever was known about an app",
     [](Snapshot &s) {
         virtualDevice(s, CurrentSetup::VirtualTreadmill, "FTMS", "PHONE", CurrentSetup::Connected);
         s.virtualHeart.inData = true;
         s.virtualGarmin = CurrentSetup::GarminFootPod;
         s.virtualBluetoothOff = true;
         s.virtualStopped = true;
     },
     "virtual", {"Treadmill (FTMS) | PHONE | Bluetooth is off | bad | virtual_device_enabled"}},
    {"its Bluetooth services are not open",
     [](Snapshot &s) {
         virtualDevice(s, CurrentSetup::VirtualTreadmill, "FTMS", "PHONE", CurrentSetup::NotConnected);
         s.virtualStopped = true;
     },
     "virtual", {"Treadmill (FTMS) | PHONE | Not running | bad | virtual_device_enabled"}},
    {"its Bluetooth was not used: the phone does not matter",
     [](Snapshot &s) {
         virtualDevice(s, CurrentSetup::VirtualBike, "", "", CurrentSetup::NotConnected);
         s.dircon = server("Wahoo KICKR 0000", true, 0);
         s.virtualBluetoothOff = true;
         s.virtualStopped = true;
     },
     "virtual", {"Bike |  | Only over Wi-Fi | wait | virtual_device_enabled"}},
    {"native iOS virtual bike without an object",
     [](Snapshot &s) { virtualDevice(s, CurrentSetup::UnknownVirtual, "", "", CurrentSetup::NotConnected); }, "virtual",
     {"Virtual device |  | Connection unknown | unknown | virtual_device_enabled"}},
    {"its Bluetooth off, Wi-Fi on",
     [](Snapshot &s) {
         virtualDevice(s, CurrentSetup::VirtualBike, "", "", CurrentSetup::NotConnected);
         s.dircon = server("Wahoo KICKR 0000", true, 0);
     },
     "virtual", {"Bike |  | Only over Wi-Fi | wait | virtual_device_enabled"}},
    {"its Bluetooth and Wi-Fi off",
     [](Snapshot &s) { virtualDevice(s, CurrentSetup::VirtualBike, "", "", CurrentSetup::NotConnected); }, "virtual",
     {"Bike |  | Not running | wait | virtual_device_enabled"}},

    // the connections
    {"none", [](Snapshot &) {}, "connections", {"No connections |  |  | wait | "}},
    {"DirCon could not open its port", [](Snapshot &s) { s.dircon = server("", false, 0); }, "connections",
     {"Wahoo direct connect |  | Not running | bad | dircon_yes"}},
    {"DirCon, no app", [](Snapshot &s) { s.dircon = server("Wahoo KICKR 0000", true, 0); }, "connections",
     {"Wahoo direct connect | Wahoo KICKR 0000 | No app connected | wait | dircon_yes"}},
    {"DirCon, one connection", [](Snapshot &s) { s.dircon = server("Wahoo KICKR 0000", true, 1); }, "connections",
     {"Wahoo direct connect | Wahoo KICKR 0000 | App connected | ok | dircon_yes"}},
    {"DirCon, two connections", [](Snapshot &s) { s.dircon = server("Wahoo KICKR 0000", true, 2); }, "connections",
     {"Wahoo direct connect | Wahoo KICKR 0000 | App connections: 2 | ok | dircon_yes"}},
    {"OpenBikeControl", [](Snapshot &s) { s.openBikeControl = server("", true, 1); }, "connections",
     {"OpenBikeControl |  | App connected | ok | mywhoosh_link_enabled"}},
    {"MQTT connected, Peloton signed in",
     [](Snapshot &s) {
         s.mqtt = true;
         s.mqttHost = QStringLiteral("broker");
         s.mqttConnected = true;
         s.pelotonLogin = 1;
     },
     "connections", {"MQTT | broker | Connected | ok | mqtt_host", "Peloton |  | Signed in | ok | "}},
    {"MQTT not connected, Peloton refused",
     [](Snapshot &s) {
         s.mqtt = true;
         s.mqttHost = QStringLiteral("broker");
         s.pelotonLogin = 0;
     },
     "connections", {"MQTT | broker | Not connected | bad | mqtt_host", "Peloton |  | Not signed in | bad | "}},
};

// "role | icon | key" of the first row of a section
std::string look(const Snapshot &setup, const char *section) {
    const QVariantList rows = CurrentSetup::rows(setup);
    for (const QVariant &variant : rows) {
        const QVariantMap row = variant.toMap();
        if (row.value(QStringLiteral("section")).toString() != QLatin1String(section))
            continue;
        const QStringList parts{row.value(QStringLiteral("role")).toString(), row.value(QStringLiteral("icon")).toString(),
                                row.value(QStringLiteral("key")).toString()};
        return parts.join(QStringLiteral(" | ")).toUtf8().constData();
    }
    return std::string();
}

} // namespace

// The rows under the virtual device: how the heart rate leaves QZ, and the Garmin sensor
TEST(CurrentSetupTests, VirtualDeviceDetails) {
    struct HeartCase {
        bool inData, service, advertised;
        const char *state;
    };
    const std::vector<HeartCase> hearts{
        {true, true, true, "Sent in the trainer data and as a separate service"},
        {true, true, false, "Sent in the trainer data, the separate service is not advertised"},
        {true, false, true, "Sent only in the trainer data"},
        {false, true, true, "Sent only as a separate service"},
        {false, true, false, "Sent only as a separate service, which is not advertised"},
        {false, false, true, "Not sent"},
    };
    for (const HeartCase &c : hearts) {
        SCOPED_TRACE(c.state);
        Snapshot setup;
        virtualDevice(setup, CurrentSetup::VirtualBike, "FTMS", "QZ", CurrentSetup::NotConnected);
        setup.virtualHeart.inData = c.inData;
        setup.virtualHeart.service = c.service;
        setup.virtualHeart.advertised = c.advertised;
        const std::vector<std::string> rows = rowsOf(setup, "virtual");
        ASSERT_EQ(2u, rows.size()); // no Garmin row while its setting is off
        EXPECT_EQ("Heart Rate |  | " + std::string(c.state) + " | wait | bike_heartrate_service", rows[1]);
    }

    const std::vector<std::pair<CurrentSetup::Garmin, std::string>> garmins{
        {CurrentSetup::GarminFootPod, "The watch can use QZ as a foot pod | wait | garmin_bluetooth_compatibility"},
        {CurrentSetup::GarminPowerMeter, "The watch can use QZ as a power meter | wait | garmin_bluetooth_compatibility"},
        {CurrentSetup::GarminNeedsPowerSensor,
         "The watch cannot use it: turn on Bike Power Sensor | bad | bike_power_sensor"},
        {CurrentSetup::GarminNotUsed, "Not used by this virtual device | bad | garmin_bluetooth_compatibility"},
    };
    for (const auto &garmin : garmins) {
        SCOPED_TRACE(garmin.second);
        Snapshot setup;
        virtualDevice(setup, CurrentSetup::VirtualBike, "FTMS", "QZ", CurrentSetup::NotConnected);
        setup.virtualGarmin = garmin.first;
        const std::vector<std::string> rows = rowsOf(setup, "virtual");
        ASSERT_EQ(3u, rows.size());
        EXPECT_EQ("Garmin Bluetooth Sensor |  | " + garmin.second, rows[2]);
    }
}

// Android: T is the trainer, which QZ connected to, A and B are apps, W is a watch of another app
TEST(CurrentSetupTests, AndroidAppLink) {
    const QString T = QStringLiteral("T"), A = QStringLiteral("A"), B = QStringLiteral("B"), W = QStringLiteral("W");
    struct AppCase {
        const char *what;
        QStringList then;
        QStringList now;
        CurrentSetup::Link link;
    };
    const std::vector<AppCase> appCases{
        {"nobody subscribed", {}, {T, W}, CurrentSetup::NotConnected},
        {"an app", {T, A}, {T, A}, CurrentSetup::Connected},
        {"an app, the trainer is lost, a watch came", {T, A}, {A, W}, CurrentSetup::Connected},
        {"the app left", {T, A}, {T}, CurrentSetup::NotConnected},
        {"the app left, a watch came", {T, A}, {T, W}, CurrentSetup::NotConnected},
        {"an app next to a watch", {W, A}, {W, A}, CurrentSetup::Connected},
        {"one of them left: which one?", {W, A}, {W}, CurrentSetup::Unknown},
        {"two apps, both left", {T, A, B}, {T}, CurrentSetup::NotConnected},
        {"the phone did not list the client", {T}, {T}, CurrentSetup::Unknown},
    };
    for (const AppCase &c : appCases) {
        SCOPED_TRACE(c.what);
        EXPECT_EQ(c.link, CurrentSetup::appLink(c.then, c.now, {T}));
    }
}

TEST(CurrentSetupTests, SensorKinds) {
    const std::vector<std::pair<CurrentSetup::SensorKind, std::string>> kinds{
        {CurrentSetup::HeartRate, "Heart Rate | favorite | heart_rate_belt_name"},
        {CurrentSetup::Cadence, "Cadence | restart_alt | cadence_sensor_name"},
        {CurrentSetup::Power, "Power | show_chart | power_sensor_name"},
        {CurrentSetup::SmartSpin2k, "SmartSpin2k | tune | ftms_accessory_name"},
        {CurrentSetup::EliteRizer, "Elite Rizer | landscape | elite_rizer_name"},
        {CurrentSetup::EliteSterzo, "Elite Sterzo Smart | tune | elite_sterzo_smart_name"},
        {CurrentSetup::Fan, "Fan | sensors | fitmetria_fanfit_enable"},
        {CurrentSetup::Core, "CORE | sensors | "},
        {CurrentSetup::Moxy, "Moxy | sensors | "},
        {CurrentSetup::ZwiftClick, "Zwift Click / Play | sports_esports | zwift_click"},
        {CurrentSetup::ZwiftPlay, "Zwift Click / Play | sports_esports | zwift_play"},
        {CurrentSetup::AntHeart, "Heart Rate | favorite | ant_heart"},
        {CurrentSetup::GarminHeart, "Heart Rate | watch | garmin_companion"},
        {CurrentSetup::WearHeart, "Heart Rate | watch | wear_hr_auto_sleep"},
        {CurrentSetup::AppleWatchHeart, "Heart Rate | watch | heart_rate_belt_name"},
        {CurrentSetup::SramAxs, "SRAM AXS | sports_esports | "},
        {CurrentSetup::ShimanoDi2, "Shimano Di2 | sports_esports | shimano_di2_controller"},
        {CurrentSetup::CycplusBc2, "CYCPLUS BC2 | sports_esports | cycplus_bc2_controller"},
        {CurrentSetup::Thinkrider, "Thinkrider | sports_esports | thinkrider_controller"},
        {CurrentSetup::EliteSquare, "Elite Square | sports_esports | zwift_play"},
    };
    for (const auto &kind : kinds) {
        Snapshot setup;
        setup.sensors << sensor(kind.first, "X", CurrentSetup::Connected);
        EXPECT_EQ(kind.second, look(setup, "sensors"));
    }
}

TEST(CurrentSetupTests, TrainerTypes) {
    const std::vector<std::pair<BLUETOOTH_TYPE, std::string>> types{
        {BIKE, "Bike | pedal_bike | filter_device"},
        {TREADMILL, "Treadmill | directions_run | filter_device"},
        {ELLIPTICAL, "Elliptical | nordic_walking | filter_device"},
        {ROWING, "Rower | rowing | filter_device"},
        {STAIRCLIMBER, "Stair Climber | directions_walk | filter_device"},
        {JUMPROPE, "Jump Rope | fitness_center | filter_device"},
        {UNKNOWN, "Trainer | pedal_bike | filter_device"},
    };
    for (const auto &type : types) {
        Snapshot setup;
        trainer(setup, type.first, "X", CurrentSetup::Connected);
        EXPECT_EQ(type.second, look(setup, "trainer"));
    }
}

TEST(CurrentSetupTests, Rows) {
    for (const Case &c : cases) {
        SCOPED_TRACE(std::string(c.section) + ": " + c.what);
        Snapshot setup;
        c.prepare(setup);
        EXPECT_EQ(c.rows, rowsOf(setup, c.section));
    }
}

TEST(CurrentSetupTests, EverySectionHasARow) {
    for (const Case &c : cases) {
        SCOPED_TRACE(c.what);
        Snapshot setup;
        c.prepare(setup);
        for (const char *section : {"trainer", "sensors", "virtual", "connections"})
            EXPECT_FALSE(rowsOf(setup, section).empty()) << section;
    }
}
