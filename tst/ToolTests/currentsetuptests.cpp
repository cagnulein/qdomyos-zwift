#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include <QFile>
#include <QLocale>
#include <QTemporaryDir>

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
        QString name = row.value(QStringLiteral("name")).toString();
        if (!row.value(QStringLiteral("mark")).toString().isEmpty())
            name += QStringLiteral(" + ") + row.value(QStringLiteral("mark")).toString();
        const QStringList parts{row.value(QStringLiteral("role")).toString(), name,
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

// The devices QZ was connected to before, in grey under the ones in use

namespace {

CurrentSetup::Device device(int kind, const char *name, const char *address, const QDate &lastUsed) {
    CurrentSetup::Device d;
    d.sensorKind = CurrentSetup::SensorKind(kind);
    d.name = QString::fromLatin1(name);
    d.address = QString::fromLatin1(address);
    d.lastUsed = lastUsed;
    return d;
}

CurrentSetup::Device trainerDevice(BLUETOOTH_TYPE type, const char *name, const char *address, const QDate &lastUsed) {
    CurrentSetup::Device d = device(0, name, address, lastUsed);
    d.isTrainer = true;
    d.trainerType = type;
    return d;
}

std::vector<std::string> names(const QList<CurrentSetup::Device> &devices) {
    std::vector<std::string> list;
    for (const CurrentSetup::Device &d : devices)
        list.push_back(d.name.toUtf8().constData());
    return list;
}

const QDate today(2026, 12, 26);
const QDate before(2026, 12, 3);

} // namespace

TEST(CurrentSetupTests, PreviousDevices) {
    Snapshot setup;
    setup.today = today;
    trainer(setup, TREADMILL, "RUN-1", CurrentSetup::Connected);
    setup.sensors << sensor(CurrentSetup::HeartRate, "HRM-1", CurrentSetup::Connected);
    setup.previousDevices << trainerDevice(TREADMILL, "RUN-1", "A", today) << trainerDevice(BIKE, "BIKE-1", "B", before)
                          << device(CurrentSetup::HeartRate, "HRM-1", "C", today)
                          << device(CurrentSetup::HeartRate, "HRM-2", "D", QDate(2025, 11, 12))
                          << device(CurrentSetup::Power, "POW-1", "E", before)
                          // the same devices as something else before: in use now, so not in grey
                          << device(CurrentSetup::Power, "HRM-1", "C", before)
                          << device(CurrentSetup::Cadence, "RUN-1", "A", before)
                          << trainerDevice(BIKE, "HRM-1", "C", before);

    const std::vector<std::string> trainers{"Treadmill | RUN-1 | Connected | ok | filter_device",
                                            "Bike | BIKE-1 | Last used: 3 December | old | "};
    EXPECT_EQ(trainers, rowsOf(setup, "trainer"));
    // the year only when it is not this one
    const std::vector<std::string> sensors{"Heart Rate | HRM-1 | Connected | ok | heart_rate_belt_name",
                                           "Heart Rate | HRM-2 | Last used: 12 November 2025 | old | ",
                                           "Power | POW-1 | Last used: 3 December | old | "};
    EXPECT_EQ(sensors, rowsOf(setup, "sensors"));

    // nothing in use, and one of them chosen but not found: it has its own row
    setup.trainer = false;
    setup.trainerName.clear();
    setup.sensors.clear();
    setup.previousDevices = setup.previousDevices.mid(0, 5);
    setup.sensors << chosen(CurrentSetup::HeartRate, "HRM-2");
    EXPECT_EQ(3u, rowsOf(setup, "trainer").size());
    const std::vector<std::string> waiting{"Heart Rate | HRM-2 | Waiting for the trainer | wait | heart_rate_belt_name",
                                           "Heart Rate | HRM-1 | Last used: 26 December | old | ",
                                           "Power | POW-1 | Last used: 3 December | old | "};
    EXPECT_EQ(waiting, rowsOf(setup, "sensors"));

    // a sensor chosen as the trainer has no row until it is found: it stays in grey
    setup.sensors.clear();
    setup.sensors << chosen(CurrentSetup::Power, "POW-1");
    setup.sensors.last().isTrainer = true;
    EXPECT_EQ("Power | POW-1 | Last used: 3 December | old | ", rowsOf(setup, "sensors").back());

    setup.sensors.clear();
    EXPECT_EQ("No sensors |  |  | wait | ", rowsOf(setup, "sensors").front());
    EXPECT_EQ(4u, rowsOf(setup, "sensors").size());

    // the month in the language of the texts, not of the system
    setup.locale = QLocale(QStringLiteral("ru"));
    EXPECT_EQ("Power | POW-1 | Last used: 3 \xd0\xb4\xd0\xb5\xd0\xba\xd0\xb0\xd0\xb1\xd1\x80\xd1\x8f | old | ",
              rowsOf(setup, "sensors").back());
}

TEST(CurrentSetupTests, AddDevice) {
    QList<CurrentSetup::Device> devices;
    EXPECT_TRUE(CurrentSetup::addDevice(devices, trainerDevice(BIKE, "BIKE-1", "4C:00:12:01", before)));
    EXPECT_TRUE(CurrentSetup::addDevice(devices, device(CurrentSetup::HeartRate, "HRM-1", "B", before)));
    EXPECT_FALSE(CurrentSetup::addDevice(devices, device(CurrentSetup::HeartRate, "HRM-1", "B", before)));
    EXPECT_EQ((std::vector<std::string>{"HRM-1", "BIKE-1"}), names(devices));

    // again on another day: first, once
    EXPECT_TRUE(CurrentSetup::addDevice(devices, trainerDevice(BIKE, "BIKE-1", "4C:00:12:01", today)));
    EXPECT_EQ((std::vector<std::string>{"BIKE-1", "HRM-1"}), names(devices));
    EXPECT_EQ(today, devices.first().lastUsed);

    // another name of the same address, then the same name with an address that changes
    EXPECT_TRUE(CurrentSetup::addDevice(devices, trainerDevice(BIKE, "BIKE-1 new", "4C:00:12:01", today)));
    EXPECT_TRUE(CurrentSetup::addDevice(devices, trainerDevice(BIKE, "BIKE-1 new", "5C:00:12:09", today)));
    EXPECT_EQ((std::vector<std::string>{"BIKE-1 new", "HRM-1"}), names(devices));

    // no address: only the name tells
    EXPECT_TRUE(CurrentSetup::addDevice(devices, device(CurrentSetup::Cadence, "CAD-1", "", today)));
    EXPECT_TRUE(CurrentSetup::addDevice(devices, device(CurrentSetup::Cadence, "CAD-2", "", today)));
    EXPECT_EQ(4, devices.size());
}

// The machine the settings pages open for: the one in use, else the last one
TEST(CurrentSetupTests, LastMachine) {
    QTemporaryDir dir;
    // the folder of the app is not there yet at the first start
    const QString file = dir.filePath("app/last-machine.txt");
    const QDate today(2026, 12, 30);
    const QList<CurrentSetup::Device> previous{device(CurrentSetup::HeartRate, "HRM", "H", today),
                                               trainerDevice(ROWING, "ROW-1", "A", today),
                                               trainerDevice(BIKE, "BIKE-1", "B", today)};
    LastMachine last(file);
    // nothing written yet, the first start after an update: the first trainer of the list, not the sensor
    EXPECT_EQ(QStringLiteral("rower"), last.kind(UNKNOWN, previous));
    EXPECT_EQ(QString(), last.kind(UNKNOWN, previous.mid(0, 1)));
    EXPECT_EQ(QString(), last.kind(UNKNOWN, {}));
    // in use
    EXPECT_EQ(QStringLiteral("bike"), last.kind(BIKE, previous));
    EXPECT_EQ(QStringLiteral("treadmill"), last.kind(TREADMILL, {}));
    EXPECT_EQ(QStringLiteral("elliptical"), last.kind(ELLIPTICAL, {}));
    // no settings of their own: everything is shown, not the settings of the machine before
    EXPECT_EQ(QString(), last.kind(STAIRCLIMBER, previous));
    EXPECT_EQ(QString(), last.kind(JUMPROPE, previous));

    // written: the one used last, not the first of the list; the same after a restart
    last.use(TREADMILL, CurrentSetup::Connected);
    EXPECT_EQ(QStringLiteral("treadmill"), last.kind(UNKNOWN, previous));
    EXPECT_EQ(QStringLiteral("treadmill"), LastMachine(file).kind(UNKNOWN, previous));
}

// Bike, treadmill and the same bike again on one day: each of them is the last one after it was used
TEST(CurrentSetupTests, LastMachineOfADay) {
    QTemporaryDir dir;
    const QString file = dir.filePath("last-machine.txt");
    LastMachine last(file);
    const auto afterRestart = [&]() { return LastMachine(file).kind(UNKNOWN, {}); };

    last.use(BIKE, CurrentSetup::Connected);
    EXPECT_EQ(QStringLiteral("bike"), afterRestart());
    // every second: written once
    EXPECT_TRUE(QFile::remove(file));
    last.use(BIKE, CurrentSetup::Connected);
    EXPECT_FALSE(QFile::exists(file));

    last.use(TREADMILL, CurrentSetup::Connected);
    EXPECT_EQ(QStringLiteral("treadmill"), afterRestart());
    last.use(BIKE, CurrentSetup::Connected);
    EXPECT_EQ(QStringLiteral("bike"), afterRestart());

    // found but not connected, lost, the fake device, or none at all: the bike stays the last one
    last.use(TREADMILL, CurrentSetup::NotConnected);
    last.use(TREADMILL, CurrentSetup::Simulated);
    last.use(UNKNOWN, CurrentSetup::Connected);
    EXPECT_EQ(QStringLiteral("bike"), last.kind(UNKNOWN, {}));
    EXPECT_EQ(QStringLiteral("bike"), afterRestart());

    // a driver that does not tell its connection (USB, ANT+, native iOS)
    last.use(ROWING, CurrentSetup::Unknown);
    EXPECT_EQ(QStringLiteral("rower"), afterRestart());

    // a jump rope was the last one: everything is shown, neither the rower before it nor the bike of the list
    last.use(JUMPROPE, CurrentSetup::Connected);
    EXPECT_EQ(QString(), last.kind(UNKNOWN, {trainerDevice(BIKE, "BIKE-1", "B", QDate(2026, 12, 30))}));
    EXPECT_EQ(QString(), afterRestart());
}

// "same name", with the addresses of one: does the other one get its own row
TEST(CurrentSetupTests, DevicesOfOneName) {
    struct Pair {
        const char *what;
        const char *first;
        const char *second;
        int rows;
    };
    const std::vector<Pair> pairs{
        {"two belts", "C0:FF:EE:00:12:01", "C0:FF:EE:00:12:02", 2},
        {"two addresses of a maker", "00:11:22:00:12:01", "C0:11:22:00:12:02", 2},
        {"two devices on iOS", "{00000000-0000-0000-0000-c0ffee001201}", "{40000000-0000-0000-0000-c0ffee001202}", 2},
        {"an address that changes", "4A:00:12:01", "7F:00:12:02", 1},
        {"one of them changes", "C0:FF:EE:00:12:01", "7f:00:12:02", 2},
        {"no address", "C0:FF:EE:00:12:01", "", 1},
        {"the same address", "C0:FF:EE:00:12:01", "C0:FF:EE:00:12:01", 1}};
    for (const Pair &pair : pairs) {
        SCOPED_TRACE(pair.what);
        QList<CurrentSetup::Device> devices;
        CurrentSetup::addDevice(devices, device(CurrentSetup::HeartRate, "HRM", pair.first, before));
        CurrentSetup::addDevice(devices, device(CurrentSetup::HeartRate, "HRM", pair.second, today));
        EXPECT_EQ(pair.rows, devices.size());
    }

    // one that changes its address takes its own old row, not the ones of the others
    QList<CurrentSetup::Device> devices;
    for (const char *address : {"C0:FF:EE:00:12:01", "C0:11:22:00:12:02", "4A:00:12:03", "7F:00:12:04"})
        CurrentSetup::addDevice(devices, device(CurrentSetup::HeartRate, "HRM", address, today));
    ASSERT_EQ(3, devices.size());
    EXPECT_EQ(QStringLiteral("7F:00:12:04"), devices.first().address);

    // both in grey, with the end of the address; one of another name has none
    Snapshot setup;
    setup.today = today;
    setup.previousDevices << device(CurrentSetup::HeartRate, "HRM", "C0:FF:EE:00:12:0a", today)
                          << device(CurrentSetup::HeartRate, "HRM", "{00000000-0000-0000-0000-c0ffee001b02}", before)
                          << device(CurrentSetup::HeartRate, "HRM-2", "C0:FF:EE:00:12:03", before);
    const std::vector<std::string> grey{"No sensors |  |  | wait | ",
                                        "Heart Rate | HRM + 12:0A | Last used: 26 December | old | ",
                                        "Heart Rate | HRM + 1B02 | Last used: 3 December | old | ",
                                        "Heart Rate | HRM-2 | Last used: 3 December | old | "};
    EXPECT_EQ(grey, rowsOf(setup, "sensors"));

    // one of them connected: the other one stays in grey
    setup.sensors << sensor(CurrentSetup::HeartRate, "HRM", CurrentSetup::Connected);
    setup.sensors.last().address = QStringLiteral("C0:FF:EE:00:12:0a");
    const std::vector<std::string> one{"Heart Rate | HRM + 12:0A | Connected | ok | heart_rate_belt_name",
                                       "Heart Rate | HRM + 1B02 | Last used: 3 December | old | ",
                                       "Heart Rate | HRM-2 | Last used: 3 December | old | "};
    EXPECT_EQ(one, rowsOf(setup, "sensors"));

    // chosen by the name and not found: QZ takes any of them
    setup.sensors.clear();
    setup.sensors << chosen(CurrentSetup::HeartRate, "HRM");
    EXPECT_EQ(2u, rowsOf(setup, "sensors").size());

    // a second one found, not written yet: both have the end of the address
    setup.previousDevices.removeAt(1);
    setup.sensors.clear();
    setup.sensors << sensor(CurrentSetup::HeartRate, "HRM", CurrentSetup::Connected);
    setup.sensors.last().address = QStringLiteral("C0:FF:EE:00:12:0a");
    setup.sensors << sensor(CurrentSetup::HeartRate, "HRM", CurrentSetup::NotConnected);
    setup.sensors.last().address = QStringLiteral("C0:FF:EE:00:12:0c");
    const std::vector<std::string> both{"Heart Rate | HRM + 12:0A | Connected | ok | heart_rate_belt_name",
                                        "Heart Rate | HRM + 12:0C | Not connected | bad | heart_rate_belt_name",
                                        "Heart Rate | HRM-2 | Last used: 3 December | old | "};
    EXPECT_EQ(both, rowsOf(setup, "sensors"));

    // two trainers
    trainer(setup, TREADMILL, "RUN-1", CurrentSetup::Connected);
    setup.trainerAddress = QStringLiteral("C0:FF:EE:00:12:04");
    setup.previousDevices = {trainerDevice(TREADMILL, "RUN-1", "C0:FF:EE:00:12:04", today),
                             trainerDevice(TREADMILL, "RUN-1", "C0:FF:EE:00:12:05", before)};
    const std::vector<std::string> trainers{"Treadmill | RUN-1 + 12:04 | Connected | ok | filter_device",
                                            "Treadmill | RUN-1 + 12:05 | Last used: 3 December | old | "};
    EXPECT_EQ(trainers, rowsOf(setup, "trainer"));
}

TEST(CurrentSetupTests, SavedDevices) {
    QList<CurrentSetup::Device> devices;
    devices << trainerDevice(STAIRCLIMBER, "Step, \"1\"", "A", today)
            << device(CurrentSetup::EliteSquare, "Square; =1", "", before);
    devices[1].name += QChar(0x416); // not Latin
    const QList<CurrentSetup::Device> read = CurrentSetup::devicesFromJson(CurrentSetup::devicesToJson(devices));
    ASSERT_EQ(2, read.size());
    for (int i = 0; i < 2; i++) {
        SCOPED_TRACE(i);
        EXPECT_EQ(devices[i].id(), read[i].id());
        EXPECT_EQ(devices[i].trainerType, read[i].trainerType);
        EXPECT_EQ(devices[i].lastUsed, read[i].lastUsed);
    }

    // the default, a broken value, a kind of a newer version, no name, no date
    for (const char *value : {"", "[", "{}", "[1]", "[{\"sensor\":999,\"name\":\"X\",\"lastUsed\":\"2026-12-03\"}]",
                              "[{\"trainer\":2,\"name\":\"\",\"lastUsed\":\"2026-12-03\"}]",
                              "[{\"trainer\":2,\"name\":\"X\"}]", "[{\"name\":\"X\",\"lastUsed\":\"2026-12-03\"}]"})
        EXPECT_TRUE(CurrentSetup::devicesFromJson(QByteArray(value)).isEmpty()) << value;
}
