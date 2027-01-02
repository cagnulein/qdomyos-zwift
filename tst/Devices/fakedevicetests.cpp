#include "gtest/gtest.h"

#include <QCoreApplication>

#include "Tools/testsettings.h"
#include "bluetooth.h"
#include "currentsetup.h"
#include "devices/dircon/dircondiscovery.h"
#include "discoveryoptions.h"
#include "qzsettings.h"

// Only one fake device runs, however many are on in the settings: the first of bike, elliptical, rower, treadmill.
// The settings page greys out the others on the strength of it.
class FakeDeviceTests : public testing::Test {
  protected:
    TestSettings testSettings{"Roberto Viola", "QDomyos-Zwift Testing"};
    const QStringList fakes = {QZSettings::applewatch_fakedevice, QZSettings::fakedevice_elliptical,
                               QZSettings::fakedevice_rower, QZSettings::fakedevice_treadmill};

    void SetUp() override {
        testSettings.qsettings.clear();
        testSettings.activate();
        // no virtual devices: no Bluetooth adapter in the tests, and nothing outside this computer
        testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        testSettings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
        testSettings.qsettings.setValue(QZSettings::dircon_yes, false);
    }

    void TearDown() override { testSettings.qsettings.clear(); }

    // The class names of the devices made with the fake devices of the mask on, joined by commas
    std::string made(int mask) {
        for (int i = 0; i < fakes.size(); ++i)
            testSettings.qsettings.setValue(fakes.at(i), (mask & (1 << i)) != 0);

        discoveryoptions options;
        options.startDiscovery = false;
        options.logs = false;
        bluetooth bt(options);

        QStringList names;
        QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                         [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
        // devices found before the window is ready are only collected on a desktop: the next one goes
        // through the whole list in one call
        for (int i = 1; i <= 6; ++i) {
            bt.homeformLoaded = i > 4;
            bt.deviceDiscovered(
                QBluetoothDeviceInfo(QBluetoothAddress(quint64(i)), QStringLiteral("QZ nearby %1").arg(i), 0));
        }
        // the end of the scan
        bt.deviceDiscovered(QBluetoothDeviceInfo());

        bt.restart();
        return std::string(names.join(',').toUtf8().constData());
    }
};

TEST_F(FakeDeviceTests, OnlyTheFirstOneOnIsMade) {
    const std::string classes[] = {"fakebike", "fakeelliptical", "fakerower", "faketreadmill"};
    for (int mask = 1; mask < 16; ++mask) {
        int first = 0;
        while (!(mask & (1 << first)))
            ++first;
        EXPECT_EQ(classes[first], made(mask)) << "fake devices on, as bits: " << mask;
    }
}

TEST_F(FakeDeviceTests, NoneOnNoneMade) {
    EXPECT_EQ("", made(0));
}

// On a desktop a device found while the main page is loading is only collected, and on Windows Qt reports a device
// as found only once in a search
TEST_F(FakeDeviceTests, ADeviceFoundBeforeTheMainPageIsReadyIsNotLost) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);

    QStringList names;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                     [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
    bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("QZ nearby"), 0));
    EXPECT_TRUE(names.isEmpty()) << "made before the main page is ready";

    bt.onHomeformReady();
    QCoreApplication::processEvents();
    bt.restart();
    EXPECT_EQ("fakebike", std::string(names.join(',').toUtf8().constData()));
}

// A sensor on in the settings that is not nearby holds the fitness machine only until the search is over (on Windows;
// on the other platforms finished() does the same)
TEST_F(FakeDeviceTests, ADeviceFoundIsConnectedWhenASensorDoesNotShowUp) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.homeformLoaded = true;

    QStringList names;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                     [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
    bt.stopWaitingForAccessories(); // nothing found yet
    bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("QZ nearby"), 0));
    EXPECT_TRUE(names.isEmpty()) << "made while the sensor is still searched for";

    bt.stopWaitingForAccessories();
    EXPECT_EQ("fakebike", std::string(names.join(',').toUtf8().constData()));
    bt.restart();
}

// A fake device does not need the search: it is made as soon as the main page is ready, with nothing found nearby
TEST_F(FakeDeviceTests, IsMadeWithoutWaitingForTheSearch) {
    const std::string classes[] = {"fakebike", "fakeelliptical", "fakerower", "faketreadmill"};
    for (int i = 0; i < fakes.size(); ++i) {
        for (int j = 0; j < fakes.size(); ++j)
            testSettings.qsettings.setValue(fakes.at(j), i == j);

        discoveryoptions options;
        options.startDiscovery = false;
        options.logs = false;
        bluetooth bt(options);

        QStringList names;
        QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                         [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
        bt.onHomeformReady();
        QCoreApplication::processEvents();
        EXPECT_EQ(classes[i], std::string(names.join(',').toUtf8().constData()));

        // what the search finds afterwards, and its end, make no second device
        bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("Domyos nearby"), 0));
        bt.deviceDiscovered(QBluetoothDeviceInfo());
        EXPECT_EQ(classes[i], std::string(names.join(',').toUtf8().constData()));
        bt.restart();
    }
}

TEST_F(FakeDeviceTests, NothingIsMadeAtStartWithoutAFakeDevice) {
    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.onHomeformReady();
    QCoreApplication::processEvents();
    EXPECT_EQ(nullptr, bt.device());
}

// With a sensor on in the settings the fake device still waits for it, but not longer than the search
TEST_F(FakeDeviceTests, WaitsForASensorUntilTheEndOfTheSearch) {
    testSettings.qsettings.setValue(QZSettings::fakedevice_rower, true);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.onHomeformReady();
    QCoreApplication::processEvents();
    EXPECT_EQ(nullptr, bt.device()) << "made while the sensor is still searched for";

    ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
    ASSERT_NE(nullptr, bt.device()) << "not made at the end of the search";
    EXPECT_STREQ("fakerower", bt.device()->metaObject()->className());
    bt.restart();
}

// The treadmill nearby comes after the empty device of the start in the list: it is not connected too
TEST_F(FakeDeviceTests, AMachineNearbyIsNotConnectedNextToIt) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);

    QStringList names;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                     [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
    bt.onHomeformReady();
    QCoreApplication::processEvents();
    bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("Domyos nearby"), 0));
    EXPECT_TRUE(names.isEmpty()) << "made while the sensor is still searched for";

    ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
    EXPECT_EQ("fakebike", std::string(names.join(',').toUtf8().constData()));
    bt.restart();
}

// A DirCon machine chosen in the settings goes before the fake device, whenever it shows up during the search: neither the
// start nor a Bluetooth device nearby makes the fake one
TEST_F(FakeDeviceTests, AChosenDirconMachineGoesFirst) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);
    DirconDeviceInfo kickr;
    kickr.name = QStringLiteral("KICKR 0001");
    kickr.displayName = QStringLiteral("KICKR 0001 (DirCon)");
    kickr.address = QStringLiteral("127.0.0.1");
    kickr.port = 1;

    for (bool beforeTheMainPage : {true, false}) {
        discoveryoptions options;
        options.deviceName = kickr.displayName;
        options.startDiscovery = false;
        options.logs = false;
        bluetooth bt(options);
        DirconDiscovery *dircon = bt.findChild<DirconDiscovery *>();
        ASSERT_NE(nullptr, dircon);

        QStringList names;
        QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                         [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
        if (beforeTheMainPage)
            dircon->addDevice(kickr);
        bt.onHomeformReady();
        QCoreApplication::processEvents();
        if (!beforeTheMainPage) {
            EXPECT_TRUE(names.isEmpty()) << "made at the start";
            bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("QZ nearby"), 0));
            EXPECT_TRUE(names.isEmpty()) << "made with a Bluetooth device nearby";
            dircon->addDevice(kickr);
        }
        EXPECT_EQ("wahoodirconbike", std::string(names.join(',').toUtf8().constData())) << beforeTheMainPage;

        // discoveryTimeout comes with the DirCon machine connected too: no fake device and no machine by IP address
        testSettings.qsettings.setValue(QZSettings::tdf_10_ip, QStringLiteral("192.0.2.1"));
        testSettings.qsettings.setValue(QZSettings::nordictrack_ifit_adb_remote, false);
        ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
        EXPECT_EQ("wahoodirconbike", std::string(names.join(',').toUtf8().constData())) << "a second machine";
        testSettings.qsettings.remove(QZSettings::tdf_10_ip);
        bt.restart();
    }
}

// The DirCon machine chosen in the settings and what the Bluetooth search finds next to it. There is no search in the tests, and
// without one a DirCon machine is connected as soon as it is announced. So it is not announced here: it is in the list only,
// as it is for deviceDiscovered() in the middle of a search
class ChosenDirconTests : public FakeDeviceTests {
  protected:
    const QString kickr = QStringLiteral("KICKR 0001 (DirCon)");
    const QString belt = QStringLiteral("HRM 0001");

    discoveryoptions chosen() const {
        discoveryoptions options;
        options.deviceName = kickr;
        options.startDiscovery = false;
        options.logs = false;
        return options;
    }

    void showUp(bluetooth &bt) {
        DirconDiscovery *dircon = bt.findChild<DirconDiscovery *>();
        ASSERT_NE(nullptr, dircon);
        QObject::disconnect(dircon, &DirconDiscovery::deviceDiscovered, &bt, nullptr);
        announce(bt);
    }

    void announce(bluetooth &bt) {
        DirconDiscovery *dircon = bt.findChild<DirconDiscovery *>();
        ASSERT_NE(nullptr, dircon);
        DirconDeviceInfo info;
        info.name = QStringLiteral("KICKR 0001");
        info.displayName = kickr;
        info.address = QStringLiteral("127.0.0.1");
        info.port = 1;
        dircon->addDevice(info);
    }

    void found(bluetooth &bt, const QString &name) {
        bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(qHash(name)) + 1), name, 0));
        QCoreApplication::processEvents();
    }

    std::string connected(bluetooth &bt) {
        return bt.device() ? bt.device()->metaObject()->className() : "";
    }

    // The machine is ready: the accessories found so far are connected
    void ready(bluetooth &bt) {
        ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "connectedAndDiscovered", Qt::DirectConnection));
    }

    QList<CurrentSetup::SensorKind> kinds(bluetooth &bt) {
        QList<CurrentSetup::SensorKind> list;
        for (const auto &accessory : bt.accessories())
            list << accessory.first;
        return list;
    }

    void end(bluetooth &bt) {
        bt.restart();
        // restart() keeps some of the controllers
        for (const auto &accessory : bt.accessories())
            delete accessory.second;
    }
};

TEST_F(ChosenDirconTests, IsConnectedBeforeTheEndOfTheSearch) {
    bluetooth bt(chosen());
    bt.onHomeformReady();
    QCoreApplication::processEvents();
    found(bt, QStringLiteral("QZ nearby"));
    EXPECT_EQ("", connected(bt)) << "it is not on the network yet";
    showUp(bt);
    QStringList names;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                     [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
    found(bt, QStringLiteral("QZ nearby 2"));
    EXPECT_EQ("wahoodirconbike", connected(bt)) << "it waits for the end of the search";
    // the search goes on, and ends: no second machine
    found(bt, QStringLiteral("Domyos nearby"));
    ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
    EXPECT_EQ("wahoodirconbike", std::string(names.join(',').toUtf8().constData()));
    bt.restart();
}

TEST_F(ChosenDirconTests, FoundWhileTheMainPageIsLoading) {
    for (bool somethingNearby : {false, true}) {
        bluetooth bt(chosen());
        showUp(bt);
        if (somethingNearby)
            found(bt, QStringLiteral("QZ nearby"));
        EXPECT_EQ("", connected(bt)) << "before the main page is ready";
        bt.onHomeformReady();
        QCoreApplication::processEvents();
        EXPECT_EQ("wahoodirconbike", connected(bt)) << somethingNearby;
        bt.restart();
    }
}

// The accessories are connected with the machine, from the devices found so far
TEST_F(ChosenDirconTests, WaitsForASensorOnInTheSettings) {
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    showUp(bt);
    found(bt, QStringLiteral("QZ nearby"));
    EXPECT_EQ("", connected(bt)) << "the belt would be lost";
    found(bt, belt);
    EXPECT_EQ("wahoodirconbike", connected(bt));
    bt.restart();
}

// The first search gave the belt up, and the machine was not there either: the next one may find both
TEST_F(ChosenDirconTests, WaitsForTheSensorInALaterSearchToo) {
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
    showUp(bt);
    found(bt, QStringLiteral("QZ nearby"));
    EXPECT_EQ("", connected(bt)) << "the belt would be lost";
    found(bt, belt);
    EXPECT_EQ("wahoodirconbike", connected(bt));
    bt.restart();
}

TEST_F(ChosenDirconTests, IsConnectedWithoutTheSensorAtTheEndOfTheSearch) {
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
    for (bool windows : {false, true}) {
        bluetooth bt(chosen());
        bt.homeformLoaded = true;
        showUp(bt);
        found(bt, QStringLiteral("QZ nearby"));
        EXPECT_EQ("", connected(bt)) << windows;
        if (windows)
            bt.stopWaitingForAccessories();
        else
            ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
        EXPECT_EQ("wahoodirconbike", connected(bt)) << windows;
        bt.restart();
    }
}

// One fan found, or two Zwift controllers, does not mean that there are no more of them
TEST_F(ChosenDirconTests, WaitsForTheWholeSearchWithTheFansOrTheZwiftControllersOn) {
    for (const QString &key : {QZSettings::fitmetria_fanfit_enable, QZSettings::zwift_click, QZSettings::zwift_play}) {
        testSettings.qsettings.setValue(key, true);
        bluetooth bt(chosen());
        bt.homeformLoaded = true;
        showUp(bt);
        found(bt, QStringLiteral("HEADWIND 0001"));
        found(bt, QStringLiteral("Zwift Click"));
        found(bt, QStringLiteral("Zwift Play"));
        found(bt, QStringLiteral("QZ nearby"));
        EXPECT_EQ("", connected(bt)) << "the next one would be lost: " << key.toUtf8().constData();
        ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
        EXPECT_EQ("wahoodirconbike", connected(bt)) << key.toUtf8().constData();
        bt.restart();
        testSettings.qsettings.remove(key);
    }
}

// Nothing nearby at all: without this it was never connected on Windows
TEST_F(ChosenDirconTests, IsConnectedAtTheEndOfAnEmptySearch) {
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    showUp(bt);
    bt.stopWaitingForAccessories();
    EXPECT_EQ("wahoodirconbike", connected(bt));
    bt.restart();
}

TEST_F(ChosenDirconTests, DoesNotTakeTheTurnOfTheMachinePickedInGymMode) {
    testSettings.qsettings.setValue(QZSettings::gym_mode, true);
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    bt.selectGymModeDevice(QStringLiteral("Another bike"));
    showUp(bt);
    found(bt, QStringLiteral("QZ nearby"));
    EXPECT_EQ("", connected(bt));
    bt.stopWaitingForAccessories();
    EXPECT_EQ("", connected(bt)) << "the end of the search on Windows";
    bt.restart();
}

// Each sensor and controller the search waits for: the machine waits for it, is connected as soon as it is found, and the
// accessory is connected next to the machine
TEST_F(ChosenDirconTests, EachAccessoryHoldsTheMachineAndIsConnectedWithIt) {
    struct Accessory {
        QString key;
        QVariant value;
        QString name;
        CurrentSetup::SensorKind kind;
    };
    const QList<Accessory> all = {
        {QZSettings::heart_rate_belt_name, belt, belt, CurrentSetup::HeartRate},
        {QZSettings::ftms_accessory_name, "SmartSpin2k", "SmartSpin2k", CurrentSetup::SmartSpin2k},
        {QZSettings::cadence_sensor_name, "CADENCE 0001", "CADENCE 0001", CurrentSetup::Cadence},
        {QZSettings::power_sensor_name, "POWER 0001", "POWER 0001", CurrentSetup::Power},
        {QZSettings::elite_rizer_name, "RIZER 0001", "RIZER 0001", CurrentSetup::EliteRizer},
        {QZSettings::elite_sterzo_smart_name, "STERZO 0001", "STERZO 0001", CurrentSetup::EliteSterzo},
        {QZSettings::sram_axs_controller, true, "SRAM 0001", CurrentSetup::SramAxs},
        {QZSettings::shimano_di2_controller, true, "RDR8150 0001", CurrentSetup::ShimanoDi2},
        {QZSettings::cycplus_bc2_controller, true, "BC2 0001", CurrentSetup::CycplusBc2},
        {QZSettings::thinkrider_controller, true, "THINK VS 0001", CurrentSetup::Thinkrider},
    };
    for (const Accessory &accessory : all) {
        SCOPED_TRACE(accessory.key.toUtf8().constData());
        testSettings.qsettings.setValue(accessory.key, accessory.value);
        bluetooth bt(chosen());
        bt.homeformLoaded = true;
        showUp(bt);
        found(bt, QStringLiteral("QZ nearby"));
        EXPECT_EQ("", connected(bt)) << "the accessory would be lost";
        found(bt, accessory.name);
        EXPECT_EQ("wahoodirconbike", connected(bt)) << "it waits for the end of the search";
        ready(bt);
        EXPECT_EQ(QList<CurrentSetup::SensorKind>{accessory.kind}, kinds(bt));
        end(bt);
        testSettings.qsettings.remove(accessory.key);
    }
}

TEST_F(ChosenDirconTests, WaitsForTheLastOfTwoSensors) {
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
    testSettings.qsettings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("CADENCE 0001"));
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    showUp(bt);
    found(bt, QStringLiteral("CADENCE 0001"));
    EXPECT_EQ("", connected(bt)) << "the belt would be lost";
    found(bt, belt);
    EXPECT_EQ("wahoodirconbike", connected(bt));
    ready(bt);
    EXPECT_EQ((QList<CurrentSetup::SensorKind>{CurrentSetup::HeartRate, CurrentSetup::Cadence}), kinds(bt));
    end(bt);
}

// This sensor is a bike itself: it is in the same check, and is not connected as a second machine
TEST_F(ChosenDirconTests, WaitsForTheSpeedSensorUsedAsABike) {
    testSettings.qsettings.setValue(QZSettings::speed_sensor_name, QStringLiteral("SPEED 0001"));
    testSettings.qsettings.setValue(QZSettings::speed_sensor_as_bike, true);
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    int machines = 0;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt, [&machines]() { ++machines; });
    showUp(bt);
    found(bt, QStringLiteral("QZ nearby"));
    EXPECT_EQ("", connected(bt)) << "it does not wait for the sensor";
    found(bt, QStringLiteral("SPEED 0001"));
    EXPECT_EQ("wahoodirconbike", connected(bt)) << "it waits for the end of the search";
    ready(bt);
    found(bt, QStringLiteral("SPEED 0001"));
    EXPECT_EQ("wahoodirconbike", connected(bt));
    EXPECT_EQ(1, machines);
    end(bt);
}

// These two have no setting, so nothing waits for them: the search that goes on finds them
TEST_F(ChosenDirconTests, MoxyAndCoreAreConnectedAfterTheMachine) {
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    showUp(bt);
    found(bt, QStringLiteral("QZ nearby"));
    EXPECT_EQ("wahoodirconbike", connected(bt));
    found(bt, QStringLiteral("MOXY6 0001"));
    found(bt, QStringLiteral("CORE 0001"));
    EXPECT_EQ((QList<CurrentSetup::SensorKind>{CurrentSetup::Core, CurrentSetup::Moxy}), kinds(bt));
    end(bt);
}

// After a restart the search starts from the beginning: the machine waits for the sensor again, and is connected once
TEST_F(ChosenDirconTests, IsConnectedAgainAfterARestart) {
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
    bluetooth bt(chosen());
    bt.homeformLoaded = true;
    int machines = 0;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt, [&machines]() { ++machines; });
    for (int round = 1; round <= 2; ++round) {
        showUp(bt);
        found(bt, QStringLiteral("QZ nearby"));
        EXPECT_EQ("", connected(bt)) << round;
        found(bt, belt);
        EXPECT_EQ("wahoodirconbike", connected(bt)) << round;
        EXPECT_EQ(round, machines);
        bt.restart();
        EXPECT_EQ("", connected(bt)) << round;
    }
}

// Without a DirCon machine chosen nothing changes: the Bluetooth machine waits for its sensor as before, and a DirCon
// machine on the network is not connected, neither instead of it nor next to it
TEST_F(ChosenDirconTests, ABluetoothMachineIsConnectedAsBefore) {
    const QList<QPair<QString, std::string>> machines = {{QStringLiteral("Domyos-TC-0001"), "domyostreadmill"},
                                                         {QStringLiteral("PM5 0001 SKI"), "concept2skierg"}};
    for (const auto &machine : machines) {
        for (bool picked : {false, true}) {
            for (bool sensor : {false, true}) {
                SCOPED_TRACE(machine.second + (picked ? ", picked" : "") + (sensor ? ", sensor" : ""));
                if (sensor)
                    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);
                discoveryoptions options = chosen();
                options.deviceName = picked ? machine.first : QString();
                bluetooth bt(options);
                bt.homeformLoaded = true;
                QStringList names;
                QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt, [&names](bluetoothdevice *b) {
                    names << QString::fromLatin1(b->metaObject()->className());
                });
                announce(bt);
                found(bt, QStringLiteral("QZ nearby"));
                EXPECT_EQ("", connected(bt));
                found(bt, machine.first);
                if (sensor) {
                    EXPECT_EQ("", connected(bt)) << "the belt would be lost";
                    found(bt, belt);
                    found(bt, QStringLiteral("QZ nearby 2"));
                }
                EXPECT_EQ(machine.second, connected(bt));
                announce(bt);
                ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
                EXPECT_EQ(machine.second, std::string(names.join(',').toUtf8().constData())) << "a second machine";
                end(bt);
                testSettings.qsettings.remove(QZSettings::heart_rate_belt_name);
            }
        }
    }
}

TEST_F(FakeDeviceTests, IsMadeWhenTheChosenDirconMachineDoesNotShowUp) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);

    discoveryoptions options;
    options.deviceName = QStringLiteral("KICKR 0001 (DirCon)");
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.onHomeformReady();
    QCoreApplication::processEvents();
    EXPECT_EQ(nullptr, bt.device()) << "made while the DirCon machine is still searched for";

    ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
    ASSERT_NE(nullptr, bt.device()) << "not made at the end of the search";
    EXPECT_STREQ("fakebike", bt.device()->metaObject()->className());

    // too late: it is not connected next to the fake one
    QStringList names;
    QObject::connect(&bt, &bluetooth::bluetoothDeviceConnected, &bt,
                     [&names](bluetoothdevice *b) { names << QString::fromLatin1(b->metaObject()->className()); });
    DirconDiscovery *dircon = bt.findChild<DirconDiscovery *>();
    ASSERT_NE(nullptr, dircon);
    DirconDeviceInfo kickr;
    kickr.name = QStringLiteral("KICKR 0001");
    kickr.displayName = options.deviceName;
    kickr.address = QStringLiteral("127.0.0.1");
    kickr.port = 1;
    dircon->addDevice(kickr);
    EXPECT_EQ("", std::string(names.join(',').toUtf8().constData())) << "a second machine";
    EXPECT_FALSE(dircon->findDeviceByName(kickr.displayName).displayName.isEmpty()) << "it is not in the device list";
    bt.restart();
}

// The machines that are not Bluetooth ones are tried once, at the end of the first search: a sensor that is not nearby must
// not make them wait for another one
TEST_F(FakeDeviceTests, AMachineByIpIsMadeAtTheEndOfTheSearchWithoutASensor) {
    testSettings.qsettings.setValue(QZSettings::tdf_10_ip, QStringLiteral("192.0.2.1"));
    testSettings.qsettings.setValue(QZSettings::nordictrack_ifit_adb_remote, false);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.onHomeformReady();
    QCoreApplication::processEvents();
    bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("QZ nearby"), 0));
    EXPECT_EQ(nullptr, bt.device()) << "made while the sensor is still searched for";

    // the end of the first search, once
    ASSERT_TRUE(QMetaObject::invokeMethod(&bt, "finished", Qt::DirectConnection));
    ASSERT_NE(nullptr, bt.device()) << "waits for another search";
    EXPECT_STREQ("nordictrackifitadbbike", bt.device()->metaObject()->className());
    bt.restart();
}

// The tests below call the slot of the 200 ms timer by hand: no event loop runs, so the timer does not
static void tick(bluetoothdevice &device) {
    ASSERT_TRUE(QMetaObject::invokeMethod(&device, "update", Qt::DirectConnection));
}

TEST_F(FakeDeviceTests, RowerRowsAtAUsualStrokeRate) {
    fakerower device(true, true, true);
    device.changePower(100);
    tick(device);
    double previous = device.currentCadence().value();
    for (int i = 0; i < 1000; ++i) {
        tick(device);
        const double cadence = device.currentCadence().value();
        ASSERT_GE(cadence, 20);
        ASSERT_LE(cadence, 28);
        ASSERT_LE(qAbs(cadence - previous), 0.5 + 1e-9);
        previous = cadence;
    }
}

TEST_F(FakeDeviceTests, RowerSpeedFollowsTheConcept2Formula) {
    fakerower device(true, true, true);
    device.changePower(100);
    tick(device);
    // 2:31.8 per 500 m
    EXPECT_NEAR(device.currentSpeed().value(), 11.856, 0.001);
    EXPECT_NEAR(rower::calculateWattsFromPace(500.0 / (device.currentSpeed().value() / 3.6)), 100, 0.01);

    for (int watts : {0, -5}) {
        device.changePower(watts);
        tick(device);
        EXPECT_EQ(device.currentCadence().value(), 0) << watts;
        EXPECT_EQ(device.currentSpeed().value(), 0) << watts;
    }
}

TEST_F(FakeDeviceTests, BikeCadenceDoesNotJump) {
    fakebike device(true, true, true);
    device.changePower(100);
    tick(device);
    double previous = device.currentCadence().value();
    for (int i = 0; i < 1000; ++i) {
        tick(device);
        const double cadence = device.currentCadence().value();
        ASSERT_GE(cadence, 70);
        ASSERT_LE(cadence, 95);
        ASSERT_LE(qAbs(cadence - previous), 1.5 + 1e-9);
        previous = cadence;
    }
    device.changePower(0);
    tick(device);
    EXPECT_EQ(device.currentCadence().value(), 0);
}

// A cadence sensor that has been silent for a minute
class SilentSensorTreadmill : public faketreadmill {
  public:
    using faketreadmill::faketreadmill;
    void silence() { lastCadenceSensorMs -= 60000; }
};

TEST_F(FakeDeviceTests, TreadmillCountsStepsOnlyOnAMovingBelt) {
    SilentSensorTreadmill device(true, true, true);
    for (int i = 0; i < 10; ++i)
        tick(device);
    EXPECT_EQ(device.currentStepCount().value(), 0) << "the belt stands still";

    device.changeSpeed(5);
    for (int i = 0; i < 10; ++i)
        tick(device);
    EXPECT_EQ(device.currentSpeed().value(), 5);
    EXPECT_EQ(device.currentStepCount().value(), 5);

    // the sensor counts the steps itself, by the time between its values; its 0 is a runner on the side rails
    for (int cadence : {80, 0}) {
        device.cadenceSensor(cadence);
        const double steps = device.currentStepCount().value();
        for (int i = 0; i < 10; ++i)
            tick(device);
        EXPECT_EQ(device.currentStepCount().value(), steps) << cadence;
        // without the sensor the steps go on, and its next value does not count the same time again
        device.silence();
        for (int i = 0; i < 10; ++i)
            tick(device);
        EXPECT_EQ(device.currentCadence().value(), 0) << cadence << ", silent";
        EXPECT_NEAR(device.currentStepCount().value(), steps + 5, 1e-6) << cadence << ", silent";
        device.cadenceSensor(80);
        EXPECT_NEAR(device.currentStepCount().value(), steps + 5, 1e-6) << cadence << ", back";
    }
}
