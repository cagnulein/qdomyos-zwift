#include "gtest/gtest.h"

#include <QCoreApplication>

#include "Tools/testsettings.h"
#include "bluetooth.h"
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
        // no virtual devices: no Bluetooth adapter and no network in the tests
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
