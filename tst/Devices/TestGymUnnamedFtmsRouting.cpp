#include <gtest/gtest.h>
#include "bluetooth.h"
#include "discoveryoptions.h"
#include "qzsettings.h"
#include "devices/gymmodeunnamedftms.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include <QSettings>
#include <QCoreApplication>
#include <cstdlib>

// Intercept the driver's deviceDiscovered call to prevent BLE. The manager's discovery and factory,
// driver construction and the directly invoked packet handlers are production code.
class GymUnnamedFtmsIntegrationAccess {
public:
    static void intercept(bluetooth &bt) {
        bt.gymUnnamedConnect = [](bluetoothdevice *, const QBluetoothDeviceInfo &) {};
    }
    static QString selectedAddress(const bluetooth &bt) { return bt.gymModeSessionDeviceAddress; }
    static bool isSynthetic(const bluetooth &bt) { return bt.gymModeUnnamedFtms; }
    static bool treadmillFtms(horizontreadmill *d) { return d->explicitFtms; }
    static bool treadmillService(horizontreadmill *d, quint16 uuid) {
        return d->acceptsService(QBluetoothUuid(uuid));
    }
    static void treadmillPacket(horizontreadmill *d, const QByteArray &v) {
        d->processCharacteristic(QBluetoothUuid(quint16(0x2acd)), v);
    }
};

static QBluetoothDeviceInfo gymDevice(quint64 address, const QString &name, bool ftms = false) {
    QBluetoothDeviceInfo d(QBluetoothAddress(address), name, 0);
    if (ftms) d.setServiceUuids(QVector<QBluetoothUuid>{QBluetoothUuid(quint16(0x1826))});
    return d;
}

class GymUnnamedFtmsRouting : public testing::Test {
protected:
    QString previousOrg;
    QString previousApp;
    void SetUp() override {
        previousOrg = QCoreApplication::organizationName();
        previousApp = QCoreApplication::applicationName();
        QCoreApplication::setOrganizationName(QStringLiteral("QZ gym FTMS tests"));
        QCoreApplication::setApplicationName(QStringLiteral("Routing"));
        QSettings s; s.clear();
        s.setValue(QZSettings::gym_mode, true);
        s.setValue(QZSettings::virtual_device_enabled, false);
        s.setValue(QZSettings::dircon_yes, false);
    }
    void TearDown() override {
        QSettings().clear();
        QCoreApplication::setOrganizationName(previousOrg);
        QCoreApplication::setApplicationName(previousApp);
    }
    void select(bluetooth &bt, const QString &type) {
        bt.devices.append(gymDevice(0x112233445566, "", true));
        bt.selectGymModeDevice(QStringLiteral("Unnamed FTMS %1 [11:22:33:44:55:66]").arg(type));
    }
};

#if GTEST_HAS_DEATH_TEST
TEST_F(GymUnnamedFtmsRouting, IntentionalSelectionsNeverExitWhenNoReconnectionIsEnabled) {
    for (const bool noReconnect : {false, true}) {
        for (const bool synthetic : {false, true}) {
            EXPECT_EXIT({
                QSettings().setValue(QZSettings::bluetooth_no_reconnection, noReconnect);
                discoveryoptions options; options.startDiscovery = false;
                bluetooth bt(options);
                const QString choice = synthetic
                    ? QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]")
                    : QStringLiteral("Ordinary Trainer");
                if (synthetic)
                    bt.devices.append(gymDevice(0x112233445566, "", true));
                const bool accepted = bt.selectGymModeDevice(choice);
                const bool unchanged = QSettings().value(QZSettings::bluetooth_no_reconnection).toBool() == noReconnect;
                std::_Exit(accepted && unchanged && bt.gymModeDevice() == choice ? 42 : 41);
            }, ::testing::ExitedWithCode(42), "") << "noReconnect=" << noReconnect << " synthetic=" << synthetic;
        }
    }
}

TEST_F(GymUnnamedFtmsRouting, NormalRestartStillObeysNoReconnectionPolicy) {
    for (const bool noReconnect : {false, true}) {
        EXPECT_EXIT({
            QSettings().setValue(QZSettings::bluetooth_no_reconnection, noReconnect);
            discoveryoptions options; options.startDiscovery = false;
            bluetooth bt(options);
            bt.restart();
            std::_Exit(42);
        }, ::testing::ExitedWithCode(noReconnect ? EXIT_SUCCESS : 42), "") << "noReconnect=" << noReconnect;
    }
}

TEST_F(GymUnnamedFtmsRouting, RestartAfterIntentionalSelectionStillObeysPolicy) {
    for (const bool noReconnect : {false, true}) {
        EXPECT_EXIT({
            QSettings().setValue(QZSettings::bluetooth_no_reconnection, noReconnect);
            discoveryoptions options; options.startDiscovery = false;
            bluetooth bt(options);
            bt.devices.append(gymDevice(0x112233445566, "", true));
            if (!bt.selectGymModeDevice(QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]")))
                std::_Exit(41);
            bt.restart();
            std::_Exit(42);
        }, ::testing::ExitedWithCode(noReconnect ? EXIT_SUCCESS : 42), "") << "noReconnect=" << noReconnect;
    }
}
#endif

TEST_F(GymUnnamedFtmsRouting, NamedBetweenRenderAndClickUsesVerifiedAddress) {
    QSettings settings;
    settings.setValue(QZSettings::bluetooth_lastdevice_name, "Previous");
    settings.setValue(QZSettings::bluetooth_lastdevice_address, "11:11:11:11:11:11");
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options); bt.homeformLoaded = true;
    GymUnnamedFtmsIntegrationAccess::intercept(bt);
    bt.devices.append(gymDevice(0x112233445566, "Appeared name", true));
    EXPECT_TRUE(bt.selectGymModeDevice(QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]")));
    EXPECT_EQ(QStringLiteral("11:22:33:44:55:66"), GymUnnamedFtmsIntegrationAccess::selectedAddress(bt));
    bt.deviceDiscovered(gymDevice(0x112233445566, "Appeared name", true));
    EXPECT_NE(nullptr, qobject_cast<horizontreadmill *>(bt.device()));
    EXPECT_EQ(QStringLiteral("Previous"), settings.value(QZSettings::bluetooth_lastdevice_name).toString());
    EXPECT_EQ(QStringLiteral("11:11:11:11:11:11"), settings.value(QZSettings::bluetooth_lastdevice_address).toString());
    bt.restart();
}

TEST_F(GymUnnamedFtmsRouting, NamesBeginningWithPrefixStayOrdinary) {
    for (const QString &name : {QStringLiteral("Unnamed FTMS Express"),
                                QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]")}) {
        discoveryoptions options; options.startDiscovery = false;
        bluetooth bt(options);
        bt.devices.append(gymDevice(0x112233445566, name, true));
        bt.selectGymModeDevice(name);
        EXPECT_FALSE(GymUnnamedFtmsIntegrationAccess::isSynthetic(bt));
        EXPECT_EQ(name, bt.gymModeDevice());
    }
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options);
    EXPECT_TRUE(bt.selectGymModeDevice(QStringLiteral("Unnamed FTMS Express [11:22:33:44:55:66]")));
    EXPECT_FALSE(GymUnnamedFtmsIntegrationAccess::isSynthetic(bt));
    EXPECT_EQ(QStringLiteral("Unnamed FTMS Express"), bt.gymModeDevice());
}

TEST_F(GymUnnamedFtmsRouting, IndistinguishableNamedAndSyntheticRowsFailClosed) {
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options); bt.homeformLoaded = true;
    GymUnnamedFtmsIntegrationAccess::intercept(bt);
    const QString label = QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]");
    bt.devices.append(gymDevice(0x112233445566, "", true));
    bt.devices.append(gymDevice(0x112233445577, label, true));
    EXPECT_FALSE(bt.selectGymModeDevice(label));
    EXPECT_TRUE(bt.gymModeDevice().isEmpty());
    bt.deviceDiscovered(gymDevice(0x112233445566, "", true));
    EXPECT_EQ(nullptr, bt.device());
}

TEST_F(GymUnnamedFtmsRouting, NamedDeviceWithoutFtmsIsRejectedWithoutPersistentChanges) {
    QSettings s;
    s.setValue(QZSettings::bluetooth_lastdevice_name, "Previous");
    s.setValue(QZSettings::bluetooth_lastdevice_address, "11:11:11:11:11:11");
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options); bt.homeformLoaded = true;
    GymUnnamedFtmsIntegrationAccess::intercept(bt);
    bt.devices.append(gymDevice(0x112233445566, "Appeared name", false));
    EXPECT_FALSE(bt.selectGymModeDevice(QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]")));
    EXPECT_TRUE(GymUnnamedFtmsIntegrationAccess::selectedAddress(bt).isEmpty());
    EXPECT_TRUE(bt.gymModeDevice().isEmpty());
    EXPECT_EQ(QStringLiteral("Previous"), s.value(QZSettings::bluetooth_lastdevice_name).toString());
    EXPECT_EQ(QStringLiteral("11:11:11:11:11:11"), s.value(QZSettings::bluetooth_lastdevice_address).toString());
    bt.deviceDiscovered(gymDevice(0x112233445566, "Appeared name", true));
    EXPECT_EQ(nullptr, bt.device());
}

TEST_F(GymUnnamedFtmsRouting, TreadmillSessionDoesNotPersistLastDevice) {
    QSettings s;
    s.setValue(QZSettings::bluetooth_lastdevice_name, "Previous");
    s.setValue(QZSettings::bluetooth_lastdevice_address, "11:11:11:11:11:11");
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options); bt.homeformLoaded = true;
    GymUnnamedFtmsIntegrationAccess::intercept(bt);
    bt.devices.append(gymDevice(0x112233445566, "", true));
    bt.selectGymModeDevice(QStringLiteral("Unnamed FTMS Treadmill [11:22:33:44:55:66]"));
    bt.deviceDiscovered(gymDevice(0x112233445566, "", true));
    ASSERT_NE(nullptr, bt.device());
    EXPECT_EQ(QStringLiteral("Previous"), s.value(QZSettings::bluetooth_lastdevice_name).toString());
    EXPECT_EQ(QStringLiteral("11:11:11:11:11:11"), s.value(QZSettings::bluetooth_lastdevice_address).toString());
    bt.restart();
}

TEST_F(GymUnnamedFtmsRouting, FactoriesAreExclusiveAfterGymSettingChanges) {
    for (const QString &type : {QStringLiteral("Treadmill")}) {
        discoveryoptions options; options.startDiscovery = false;
        bluetooth bt(options); bt.homeformLoaded = true;
        GymUnnamedFtmsIntegrationAccess::intercept(bt);
        select(bt, type);
        QSettings().setValue(QZSettings::gym_mode, false);
        bt.deviceDiscovered(gymDevice(0, "RI009R"));
        EXPECT_EQ(nullptr, bt.device()) << type.toStdString();
        bt.deviceDiscovered(gymDevice(0x112233445566, "Updated name", true));
        ASSERT_NE(nullptr, bt.device()) << type.toStdString();
        const QString expected = QStringLiteral("horizontreadmill");
        EXPECT_EQ(expected, QString::fromLatin1(bt.device()->metaObject()->className()));
        bt.restart();
        QSettings().setValue(QZSettings::gym_mode, true);
    }
}

TEST_F(GymUnnamedFtmsRouting, InvalidAndStaleSyntheticChoicesNeverFallThrough) {
    for (const QString &selection : {QStringLiteral("Unnamed FTMS Bike []"),
                                     QStringLiteral("Unnamed FTMS Rower [11:22:33:44:55:66]"),
                                     QStringLiteral("Unnamed FTMS Bike [11:22:33:44:55:66]")}) {
        discoveryoptions options; options.startDiscovery = false;
        bluetooth bt(options); bt.homeformLoaded = true;
        GymUnnamedFtmsIntegrationAccess::intercept(bt);
        bt.selectGymModeDevice(selection); // no matching scanned FTMS device
        QSettings().setValue(QZSettings::gym_mode, false);
        bt.deviceDiscovered(gymDevice(0, "RI009R"));
        EXPECT_EQ(nullptr, bt.device()) << selection.toStdString();
        bt.deviceDiscovered(gymDevice(0x112233445566, "", true));
        EXPECT_EQ(nullptr, bt.device()) << "a stale selection must not become valid later";
        QSettings().setValue(QZSettings::gym_mode, true);
    }
}

TEST_F(GymUnnamedFtmsRouting, NormalNamedSelectionStillUsesExistingSessionName) {
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options);
    bt.selectGymModeDevice(QStringLiteral("Ordinary Trainer [11:22:33:44:55:66]"));
    EXPECT_EQ(QStringLiteral("Ordinary Trainer"), bt.gymModeDevice());
}

TEST_F(GymUnnamedFtmsRouting, ExplicitTreadmillIgnoresStaleProfilesAndCustomServices) {
    QSettings s;
    s.setValue(QZSettings::horizon_paragon_x, true);
    s.setValue(QZSettings::horizon_treadmill_omega_z, true);
    s.setValue(QZSettings::horizon_treadmill_7_8, true);
    s.setValue(QZSettings::horizon_treadmill_7_0_at_24, true);
    s.setValue(QZSettings::moovio_lynx_konect_2_0, true);
    discoveryoptions options; options.startDiscovery = false;
    bluetooth bt(options); bt.homeformLoaded = true;
    GymUnnamedFtmsIntegrationAccess::intercept(bt);
    select(bt, QStringLiteral("Treadmill"));
    bt.deviceDiscovered(gymDevice(0x112233445566, "", true));
    auto *d = qobject_cast<horizontreadmill *>(bt.device());
    ASSERT_NE(nullptr, d);
    EXPECT_TRUE(GymUnnamedFtmsIntegrationAccess::treadmillFtms(d));
    EXPECT_TRUE(GymUnnamedFtmsIntegrationAccess::treadmillService(d, 0x1826));
    EXPECT_TRUE(GymUnnamedFtmsIntegrationAccess::treadmillService(d, 0x1814));
    EXPECT_FALSE(GymUnnamedFtmsIntegrationAccess::treadmillService(d, 0xfff0));
    EXPECT_FALSE(d->autoStartWhenSpeedIsGreaterThenZero());
    GymUnnamedFtmsIntegrationAccess::treadmillPacket(d, QByteArray::fromHex("0000e803"));
    EXPECT_DOUBLE_EQ(10.0, d->currentSpeed().value());
    bt.restart();
}

TEST_F(GymUnnamedFtmsRouting, RegularDriversKeepTheirExistingProfiles) {
    QSettings().setValue(QZSettings::horizon_paragon_x, true);
    horizontreadmill treadmill(false, false);
    EXPECT_FALSE(GymUnnamedFtmsIntegrationAccess::treadmillFtms(&treadmill));
    EXPECT_TRUE(GymUnnamedFtmsIntegrationAccess::treadmillService(&treadmill, 0xfff0));
    EXPECT_TRUE(treadmill.autoStartWhenSpeedIsGreaterThenZero());
}
