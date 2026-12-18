#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "qzsettings.h"

// Matrix CTM... consoles (bikes and treadmills share them) connect as an FTMS treadmill. A bike's FTMS service has
// only Indoor Bike Data (2AD2): QZ then offers to open FTMS Bike, and with the console's name there it connects
// as an FTMS bike.

namespace {

const QString matrixBike = QStringLiteral("CTM550P2309K91878");

QList<QBluetoothUuid> characteristics(const QList<quint16> &uuids) {
    QList<QBluetoothUuid> list;
    for (quint16 uuid : uuids)
        list.append(QBluetoothUuid(uuid));
    return list;
}

bluetoothdevice *routeWithFtmsBike(TestSettings &testSettings, bluetooth &bluetoothDevice, const QString &ftmsBike,
                                   const QString &name) {
    testSettings.qsettings.setValue(QZSettings::ftms_bike, ftmsBike);
    QBluetoothDeviceInfo deviceInfo(QBluetoothUuid(QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002")), name, 0);
    bluetoothDevice.homeformLoaded = true;
    bluetoothDevice.deviceDiscovered(deviceInfo);
    return bluetoothDevice.device();
}

} // namespace

TEST(FtmsBikeDataHint, OnlyIndoorBikeData) {
    const QString none = QZSettings::default_ftms_treadmill;
    // the FTMS characteristics of the Matrix bike in the logs of issue 3837, in their order: no Control Point
    EXPECT_TRUE(horizontreadmill::sendsOnlyBikeData(
        characteristics({0x2acc, 0x2ad2, 0x2ada, 0x2ad4, 0x2ad5, 0x2ad6, 0x2ad3}), matrixBike, none));
    // with a Control Point
    EXPECT_TRUE(horizontreadmill::sendsOnlyBikeData(characteristics({0x2acc, 0x2ad2, 0x2ad9}), matrixBike, none));
    // a treadmill
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(characteristics({0x2acc, 0x2acd, 0x2ad9}), matrixBike, none));
    // a treadmill that sends bike data as well
    EXPECT_FALSE(
        horizontreadmill::sendsOnlyBikeData(characteristics({0x2acd, 0x2ad2, 0x2ad9}), matrixBike, none));
    // an elliptical
    EXPECT_FALSE(
        horizontreadmill::sendsOnlyBikeData(characteristics({0x2ace, 0x2ad2, 0x2ad9}), matrixBike, none));
    // no data characteristic at all
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(characteristics({0x2acc, 0x2ad9}), matrixBike, none));
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(QList<QBluetoothUuid>(), matrixBike, none));
}

TEST(FtmsBikeDataHint, OnlyTheNamesFtmsBikeMoves) {
    const QList<QBluetoothUuid> bike = characteristics({0x2acc, 0x2ad2, 0x2ada});
    const QString none = QZSettings::default_ftms_treadmill;
    EXPECT_TRUE(horizontreadmill::sendsOnlyBikeData(bike, matrixBike.toLower(), none));
    // another name of this driver stays here whatever FTMS Bike says (FtmsBikeConnectsTheMatrixBike)
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(bike, QStringLiteral("ND-TM1234"), none));
    // bluetooth.cpp takes CTM names from 15 characters
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(bike, QStringLiteral("CTM55012345678"), none));
    EXPECT_TRUE(horizontreadmill::sendsOnlyBikeData(bike, QStringLiteral("CTM550123456789"), none));
}

TEST(FtmsBikeDataHint, NotWhenPickedInFtmsTreadmill) {
    const QList<QBluetoothUuid> bike = characteristics({0x2ad2, 0x2ad9});
    // ellipticals with only 2AD2 are connected through FTMS Treadmill on purpose
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(bike, matrixBike, matrixBike));
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(bike, matrixBike, matrixBike.toLower()));
    EXPECT_TRUE(horizontreadmill::sendsOnlyBikeData(bike, matrixBike, QStringLiteral("CTM550P2309K91876")));
    // no name, nothing to show in the bar
    EXPECT_FALSE(horizontreadmill::sendsOnlyBikeData(bike, QString(), QZSettings::default_ftms_treadmill));
}

TEST(FtmsBikeDataHint, FtmsBikeConnectsTheMatrixBike) {
    TestSettings testSettings(QStringLiteral("Roberto Viola"), QStringLiteral("QDomyos-Zwift FTMS Bike Data Hint"));
    testSettings.activate();
    testSettings.qsettings.clear();
    testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    testSettings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    testSettings.qsettings.setValue(QZSettings::dircon_yes, false);

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    {
        // FTMS Bike not set: a treadmill, as before
        bluetooth bluetoothDevice(options);
        bluetoothdevice *device =
            routeWithFtmsBike(testSettings, bluetoothDevice, QZSettings::default_ftms_bike, matrixBike);
        ASSERT_NE(device, nullptr);
        EXPECT_NE(dynamic_cast<horizontreadmill *>(device), nullptr);
        EXPECT_EQ(dynamic_cast<ftmsbike *>(device), nullptr);
        bluetoothDevice.restart();
    }
    {
        // the console's name in FTMS Bike, what the button of the bar opens: an FTMS bike
        bluetooth bluetoothDevice(options);
        bluetoothdevice *device = routeWithFtmsBike(testSettings, bluetoothDevice, matrixBike, matrixBike);
        ASSERT_NE(device, nullptr);
        EXPECT_NE(dynamic_cast<ftmsbike *>(device), nullptr);
        EXPECT_EQ(dynamic_cast<horizontreadmill *>(device), nullptr);
        bluetoothDevice.restart();
    }
    {
        // another name of this driver: FTMS Bike doesn't move it, so the bar is not shown for it
        const QString other = QStringLiteral("ND-TM1234");
        bluetooth bluetoothDevice(options);
        bluetoothdevice *device = routeWithFtmsBike(testSettings, bluetoothDevice, other, other);
        ASSERT_NE(device, nullptr);
        EXPECT_NE(dynamic_cast<horizontreadmill *>(device), nullptr);
        bluetoothDevice.restart();
    }

    testSettings.deactivate();
}
