#include "gtest/gtest.h"

#include <QCoreApplication>

#include "Tools/testsettings.h"
#include "bluetooth.h"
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

// The Qt6 Windows deadline is independent from the virtual/DirCon watchdog.
TEST_F(FakeDeviceTests, WindowsDeadlineAllowsLateAdvertisementWithMissingAccessory) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));
    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.homeformLoaded = true;
    bt.windowsAccessoryWaitExpired(); // no advertisements yet
    EXPECT_EQ(nullptr, bt.device());
    bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("QZ nearby"), 0));
    ASSERT_NE(nullptr, bt.device());
    auto *chosen = bt.device();
    bt.windowsAccessoryWaitExpired();
    EXPECT_EQ(chosen, bt.device());
    bt.restart();
}

TEST_F(FakeDeviceTests, WindowsAccessoryDeadlineDoesNotPreemptSelectedDircon) {
    testSettings.qsettings.setValue(QZSettings::applewatch_fakedevice, true);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));
    discoveryoptions options;
    options.deviceName = QStringLiteral("KICKR 0001 (DirCon)");
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.homeformLoaded = true;
    bt.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("QZ nearby"), 0));
    bt.windowsAccessoryWaitExpired();
    EXPECT_EQ(nullptr, bt.device());
    bt.virtualDiscoveryWaitExpired();
    ASSERT_NE(nullptr, bt.device());
    EXPECT_STREQ("fakebike", bt.device()->metaObject()->className());
    bt.restart();
}

TEST_F(FakeDeviceTests, WatchdogReleasesMissingAccessoryWithoutBleAdvertisements) {
    testSettings.qsettings.setValue(QZSettings::fakedevice_rower, true);
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("HRM not nearby"));
    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.homeformLoaded = true;
    bt.virtualDiscoveryWaitExpired();
    ASSERT_NE(nullptr, bt.device());
    EXPECT_STREQ("fakerower", bt.device()->metaObject()->className());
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
