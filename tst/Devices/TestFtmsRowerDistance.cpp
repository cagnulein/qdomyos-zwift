#include <gtest/gtest.h>
#include <QBluetoothAddress>
#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/deviceregistry.h"
#include "devices/ftmsrower/ftmsrower.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "qzsettings.h"
#include "ftmsrowerframes.h"

TEST(FtmsRowerDistanceTest, CapabilityIsGenericButPreservesKnownFamilies) {
    EXPECT_TRUE(ftmsrower::usesDistanceForSpeed(QStringLiteral("FIT-3844")));
    EXPECT_TRUE(ftmsrower::usesDistanceForSpeed(QStringLiteral("fit-D5B2")));
    for (const QString &name : {QStringLiteral("FIT-BK-100"), QStringLiteral("FIT-TM-100"),
          QStringLiteral("FIT-RW-5500"), QStringLiteral("PM5ROW"), QStringLiteral("CR 001"),
          QStringLiteral("WHIPR"), QStringLiteral("FS-1234")})
        EXPECT_FALSE(ftmsrower::usesDistanceForSpeed(name));
}


TEST(FtmsRowerDistanceTest, DiscoveryHarnessTracksRowerSelectionAndDefault) {
    TestSettings settings("QZ Tests", "FTMS Rower discovery harness");
    settings.activate();
    settings.qsettings.clear();
    DeviceDiscoveryInfo enabled(true);
    EXPECT_EQ(QZSettings::default_ftms_rower, enabled.Value(QZSettings::ftms_rower).toString());
    enabled.setValue(QZSettings::ftms_rower, QStringLiteral("FIT-D5B2"));
    enabled.setValues(settings.qsettings);
    EXPECT_EQ(QStringLiteral("FIT-D5B2"), settings.qsettings.value(QZSettings::ftms_rower).toString());
    DeviceDiscoveryInfo disabled(true);
    disabled.setValues(settings.qsettings);
    EXPECT_EQ(QZSettings::default_ftms_rower, settings.qsettings.value(QZSettings::ftms_rower).toString());
}

TEST(FtmsRowerDistanceTest, SelectedRowerWinsInRegistryWithoutAffectingOtherFitDevices) {
    TestSettings settings("QZ Tests", "FTMS Rower routing");
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::ftms_rower, "FIT-3844");
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    // Even legacy global flags must not reclassify unrelated equipment.
    settings.qsettings.setValue(QZSettings::fit_prefix_rower, true);
    for (const auto &entry : {qMakePair(QString("FIT-3844"), QString("ftmsrower")),
          qMakePair(QString("FIT-1596"), QString("horizontreadmill")),
          qMakePair(QString("FIT-BK-100"), QString("ftmsbike")),
          qMakePair(QString("FIT-TM-100"), QString("horizontreadmill")),
          qMakePair(QString("FIT-RW-5500"), QString("ftmsrower"))}) {
        // The pre-existing bike predicate requires FTMS Rower to be Disabled.
        // Keep that default-bike case separate from explicit rower selection below.
        const QString selectedRower = entry.first == QStringLiteral("FIT-BK-100")
            ? QZSettings::default_ftms_rower : QStringLiteral("FIT-3844");
        settings.qsettings.setValue(QZSettings::ftms_rower, selectedRower);
        SCOPED_TRACE((entry.first + QStringLiteral(" / ftms_rower=") + selectedRower).toStdString());
        const QBluetoothDeviceInfo info(QBluetoothAddress("00:11:22:33:44:55"), entry.first, 0);
        const auto *match = DeviceRegistry::match(info);
        ASSERT_NE(nullptr, match);
        EXPECT_EQ(entry.second, match->id);

        discoveryoptions options;
        options.startDiscovery = false;
        options.logs = false;
        bluetooth factory(options);
        factory.homeformLoaded = true;
        factory.deviceDiscovered(info);
        ASSERT_NE(nullptr, factory.device());
        EXPECT_EQ(entry.second, QString::fromLatin1(factory.device()->metaObject()->className()));
        factory.restart();
    }
}

TEST(FtmsRowerDistanceTest, ExplicitRowerSelectionPreservesExistingBikeSuppression) {
    TestSettings settings("QZ Tests", "FTMS Rower explicit selection");
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::ftms_rower, QStringLiteral("FIT-3844"));
    settings.qsettings.setValue(QZSettings::fit_prefix_rower, true);
    const QBluetoothDeviceInfo info(QBluetoothAddress("00:11:22:33:44:55"), QStringLiteral("FIT-BK-100"), 0);
    SCOPED_TRACE("FIT-BK-100 / ftms_rower=FIT-3844");
    // This guard predates the FIT- rower fix: an explicit rower selection disables auto bikes.
    EXPECT_EQ(nullptr, DeviceRegistry::match(info));
}

TEST(FtmsRowerDistanceTest, FactorySelectionAndRecordedNotificationsUpdateTheDisplayedSpeed) {
    TestSettings settings("QZ Tests", "FTMS Rower distance replay");
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::ftms_rower, "FIT-3844");
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth factory(options);
    factory.homeformLoaded = true;
    factory.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress("00:11:22:33:44:55"), "FIT-3844", 0));
    auto *device = dynamic_cast<ftmsrower *>(factory.device());
    ASSERT_NE(nullptr, device);
    for (int i = 0; i <= 184; ++i)
        device->processRowerData(QByteArray::fromHex(recordedRowerFrames[i].hex), recordedRowerFrames[i].ms);
    // Last window is around 13 km/h, instead of the raw pace's 1.65 km/h.
    EXPECT_GT(device->currentSpeed().value(), 10.0);
    EXPECT_LT(device->currentSpeed().value(), 16.0);
    EXPECT_NEAR(1800.0 / device->currentSpeed().value(),
                QTime(0, 0).secsTo(device->currentPace()), 1.0);
    const double before = device->currentSpeed().value();
    device->processRowerData(QByteArray::fromHex("2c0b"), 92000); // truncated: no partial update
    EXPECT_DOUBLE_EQ(before, device->currentSpeed().value());
    for (int i = 185; i < 212; ++i)
        device->processRowerData(QByteArray::fromHex(recordedRowerFrames[i].hex), recordedRowerFrames[i].ms);
    EXPECT_EQ(0, device->currentSpeed().value()); // repeated packets after the last stroke
    device->processRowerData(QByteArray::fromHex("00002c1c00"), 105500); // no distance: never fall back to bad pace
    EXPECT_EQ(0, device->currentSpeed().value());
    device->clearStats();
    device->processRowerData(QByteArray::fromHex(recordedRowerFrames[211].hex), 106000);
    EXPECT_EQ(0, device->currentSpeed().value());
    factory.restart();
}

TEST(FtmsRowerDistanceTest, OtherRowersKeepTheirInstantaneousPace) {
    TestSettings settings("QZ Tests", "FTMS Rower original pace");
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    ftmsrower device(false, false);
    device.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothAddress("00:11:22:33:44:55"), "CR 001", 0));
    device.processRowerData(QByteArray::fromHex("2c0b2c1c0004010042047a001200a3020b006000"), 0);
    EXPECT_NEAR(1800.0 / 1090, device.currentSpeed().value(), 0.001);
}

class FtmsRowerRoutingTestAccess {
  public:
    static void feed(horizontreadmill &device) {
        device.processCharacteristic(QBluetoothUuid(quint16(0x2AD1)),
            QByteArray::fromHex("2c0b2c1c0004010042047a001200a3020b006000"));
    }
};

TEST(FtmsRowerDistanceTest, RowerNotificationSelectsOnlyItsDeviceAndRespectsManualSelection) {
    TestSettings settings("QZ Tests", "FIT rower detection scope");
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    horizontreadmill device(false, false);
    device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress("00:11:22:33:44:55"), "FIT-D5B2", 0);
    settings.qsettings.setValue(QZSettings::ftms_rower, "OTHER ROWER");
    FtmsRowerRoutingTestAccess::feed(device);
    EXPECT_EQ(QString("OTHER ROWER"), settings.qsettings.value(QZSettings::ftms_rower).toString());
    settings.qsettings.setValue(QZSettings::ftms_rower, QZSettings::default_ftms_rower);
    // A manual No from the earlier APK remains a No.
    settings.qsettings.setValue(QZSettings::fit_prefix_rower_detection_done, true);
    settings.qsettings.setValue(QZSettings::fit_prefix_rower, false);
    FtmsRowerRoutingTestAccess::feed(device);
    EXPECT_EQ(QZSettings::default_ftms_rower, settings.qsettings.value(QZSettings::ftms_rower).toString());
    // Its old global Yes migrates only after this device reports actual Rower Data.
    settings.qsettings.setValue(QZSettings::fit_prefix_rower, true);
    FtmsRowerRoutingTestAccess::feed(device);
    EXPECT_EQ(QString("FIT-D5B2"), settings.qsettings.value(QZSettings::ftms_rower).toString());
    const auto *other = DeviceRegistry::match(QBluetoothDeviceInfo(QBluetoothAddress("00:11:22:33:44:66"), "FIT-1596", 0));
    ASSERT_NE(nullptr, other);
    EXPECT_EQ(QString("horizontreadmill"), other->id);
}
