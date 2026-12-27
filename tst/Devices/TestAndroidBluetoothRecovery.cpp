#include <gtest/gtest.h>
#include <memory>
#include "devices/androidbluetoothrecovery.h"
#include "devices/bike.h"
#include "devices/bluetooth.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "Tools/testsettings.h"
#include "templateinfosenderbuilder.h"
#include <QDir>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QEventLoop>
#include <QPointer>
#include "virtualdevices/virtualbike.h"

class VirtualBikeBleRecoveryTestAccess {
  public:
    static void schedule(virtualbike &endpoint) { endpoint.scheduleBleRecovery(); }
    static bool pending(const virtualbike &endpoint) { return endpoint.bleRecoveryPending; }
    static void seedCommands(virtualbike &endpoint) {
        endpoint.lastFTMSFrameReceived = 123;
        endpoint.lastDirconFTMSFrameReceived = 456;
    }
    static qint64 bleCommand(const virtualbike &endpoint) { return endpoint.lastFTMSFrameReceived; }
    static qint64 dirconCommand(const virtualbike &endpoint) { return endpoint.lastDirconFTMSFrameReceived; }
};

class TestBleEndpoint : public virtualbike {
  public:
    explicit TestBleEndpoint(bluetoothdevice *device) : virtualbike(device) {}
    int rebuilds = 0;
  private:
    void initializePeripheral() override { ++rebuilds; }
};

class VirtualBikeBleRecoveryTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("BleEndpointRecovery")};
    bike trainer;
    std::unique_ptr<TestBleEndpoint> endpoint;
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
        endpoint.reset(new TestBleEndpoint(&trainer));
        settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, true);
        settings.qsettings.setValue(QZSettings::bluetooth_relaxed, false);
    }
    static void drainRecovery() {
        QEventLoop loop;
        QTimer::singleShot(1200, &loop, &QEventLoop::quit);
        loop.exec();
    }
};

TEST_F(VirtualBikeBleRecoveryTest, CoalescesCallbacksAndResetsOnlyBleControl) {
    VirtualBikeBleRecoveryTestAccess::seedCommands(*endpoint);
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    EXPECT_EQ(endpoint->rebuilds, 0); // Never destroy a controller inside its callback.
    EXPECT_TRUE(VirtualBikeBleRecoveryTestAccess::pending(*endpoint));
    drainRecovery();
    EXPECT_EQ(endpoint->rebuilds, 1);
    EXPECT_FALSE(VirtualBikeBleRecoveryTestAccess::pending(*endpoint));
    EXPECT_EQ(VirtualBikeBleRecoveryTestAccess::bleCommand(*endpoint), 0);
    EXPECT_EQ(VirtualBikeBleRecoveryTestAccess::dirconCommand(*endpoint), 456);
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    drainRecovery();
    EXPECT_EQ(endpoint->rebuilds, 2);
}

TEST_F(VirtualBikeBleRecoveryTest, HonorsDisabledAndRelaxedSettingsAtExecution) {
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    drainRecovery();
    EXPECT_EQ(endpoint->rebuilds, 0);
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, true);
    settings.qsettings.setValue(QZSettings::bluetooth_relaxed, true);
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    drainRecovery();
    EXPECT_EQ(endpoint->rebuilds, 0);
    EXPECT_FALSE(VirtualBikeBleRecoveryTestAccess::pending(*endpoint));
}

TEST_F(VirtualBikeBleRecoveryTest, SuspendedTrainerCancelsPendingRecoveryAndClearsCommands) {
    VirtualBikeBleRecoveryTestAccess::seedCommands(*endpoint);
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    endpoint->rebindTrainer(nullptr);
    drainRecovery();
    EXPECT_EQ(endpoint->rebuilds, 0);
    EXPECT_FALSE(VirtualBikeBleRecoveryTestAccess::pending(*endpoint));
    EXPECT_EQ(VirtualBikeBleRecoveryTestAccess::bleCommand(*endpoint), 0);
    EXPECT_EQ(VirtualBikeBleRecoveryTestAccess::dirconCommand(*endpoint), 0);
    endpoint->rebindTrainer(&trainer);
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    drainRecovery();
    EXPECT_EQ(endpoint->rebuilds, 1);
}

TEST_F(VirtualBikeBleRecoveryTest, DestructionCancelsQueuedRecovery) {
    VirtualBikeBleRecoveryTestAccess::schedule(*endpoint);
    endpoint.reset();
    drainRecovery(); // Context-bound timer cannot touch the destroyed virtual device.
}

TEST(AndroidBluetoothRecovery, RecoversOnceAfterAdapterIsOn) {
    AndroidBluetoothRecovery recovery;
    EXPECT_FALSE(recovery.observe(12, 0)); // normal startup
    EXPECT_FALSE(recovery.observe(13, 1)); // turning off
    EXPECT_FALSE(recovery.observe(10, 1)); // off
    EXPECT_FALSE(recovery.observe(11, 1)); // turning on
    EXPECT_TRUE(recovery.observe(12, 1));
    EXPECT_FALSE(recovery.observe(12, 1));
    EXPECT_TRUE(recovery.observe(12, 2)); // broadcast caught an entire outage between polls
    EXPECT_FALSE(recovery.observe(12, 2));
}

TEST(AndroidBluetoothRecovery, DoesNotRecoverWhenInitiallyOff) {
    AndroidBluetoothRecovery recovery;
    EXPECT_FALSE(recovery.observe(10, 0));
    EXPECT_FALSE(recovery.observe(11, 0));
    EXPECT_FALSE(recovery.observe(12, 0));
}

namespace {
class RecoveryTestBike : public bike {
  public:
    void seedWorkout() {
        elapsed.setValue(100, false);
        moving.setValue(95, false);
        Distance.setValue(2.5, false);
        KCal.setValue(40, false);
        m_watt.setValue(180, false);
        m_watt.setValue(200, false);
        m_rawWatt.setValue(190, false);
        requestPower = 250;
        setAutoResistance(false);
        setPaused(true);
    }
    int pendingPower() const { return requestPower; }
    double recentPower() { return m_watt.average5s(); }
};
}

TEST(AndroidBluetoothRecovery, PreservesWorkoutButNotStaleReadingsOrCommands) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("AndroidBluetoothRecovery")};
    settings.activate();
    settings.qsettings.clear();
    RecoveryTestBike original;
    original.seedWorkout();
    auto restore = original.captureBluetoothWorkoutState();
    RecoveryTestBike replacement;
    restore(replacement);
    EXPECT_EQ(replacement.elapsedTime(), original.elapsedTime());
    EXPECT_EQ(replacement.movingTime(), original.movingTime());
    EXPECT_DOUBLE_EQ(replacement.currentDistance().value(), original.currentDistance().value());
    EXPECT_DOUBLE_EQ(replacement.calories().value(), original.calories().value());
    EXPECT_DOUBLE_EQ(replacement.wattsMetric().average(), original.wattsMetric().average());
    EXPECT_DOUBLE_EQ(replacement.wattsMetric().value(), 0);
    EXPECT_DOUBLE_EQ(replacement.recentPower(), 0);
    EXPECT_EQ(replacement.pendingPower(), -1);
    EXPECT_TRUE(replacement.isPaused());
    EXPECT_FALSE(replacement.autoResistance());
}

TEST(AndroidBluetoothRecovery, RestartsTemplateWebserverOnSamePort) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("RecoveryTemplateWebserver")};
    settings.activate();
    settings.qsettings.clear();

    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(QDir(directory.path()).mkdir(QStringLiteral("chartjs")));
    const QString id = QStringLiteral("recovery_test");
    const QString key = QStringLiteral("template_") + id + QStringLiteral("_" TEMPLATE_PRIVATE_WEBSERVER_ID "_");
    settings.qsettings.setValue(key + QStringLiteral("type"), TEMPLATE_TYPE_WEBSERVER);
    settings.qsettings.setValue(key + QStringLiteral("enabled"), true);
    settings.qsettings.setValue(key + QStringLiteral("port"), 0);
    settings.qsettings.sync();

    QObject owner;
    auto *builder = TemplateInfoSenderBuilder::getInstance(id, {directory.path()}, &owner);
    auto *sender = builder->findChild<TemplateInfoSender *>();
    if (!sender)
        GTEST_SKIP() << "Qt HTTP server module is unavailable in this build";

    ASSERT_TRUE(sender->isRunning());
    const quint16 port = QSettings().value(key + QStringLiteral("port")).toUInt();
    ASSERT_NE(port, 0);
    auto reachable = [port]() {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, port);
        return socket.waitForConnected(1000);
    };
    ASSERT_TRUE(reachable());

    builder->start(nullptr);
    EXPECT_TRUE(sender->isRunning());
    EXPECT_EQ(QSettings().value(key + QStringLiteral("port")).toUInt(), port);

    // Mirror homeform's disconnect/connect callbacks, twice, without BLE hardware.
    for (int i = 0; i < 2; ++i) {
        builder->stop();
        ASSERT_FALSE(sender->isRunning());
        builder->start(nullptr);
        ASSERT_TRUE(sender->isRunning());
        EXPECT_EQ(QSettings().value(key + QStringLiteral("port")).toUInt(), port);
        EXPECT_TRUE(reachable());
    }
    builder->stop();
}

// Exercise the real FTMS callback: after recovery QZ constructs a new trainer, and
// connectedAndDiscovered must fire again so its external power sensor is reattached.
class FtmsBikeRecoveryTestAccess {
  public:
    static void descriptorWritten(ftmsbike &trainer) {
        trainer.descriptorWritten(QLowEnergyDescriptor(), QByteArray::fromHex("0100"));
    }
};

TEST(AndroidBluetoothRecovery, FtmsBikeAnnouncesEachRecreatedInstanceOnce) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FtmsBikeRecovery")};
    settings.activate();
    settings.qsettings.clear();
    int announcements = 0;
    {
        ftmsbike original(false, false, 0, 1.0);
        QObject::connect(&original, &bluetoothdevice::connectedAndDiscovered,
                         [&announcements]() { ++announcements; });
        FtmsBikeRecoveryTestAccess::descriptorWritten(original);
        FtmsBikeRecoveryTestAccess::descriptorWritten(original);
        EXPECT_EQ(announcements, 1);
    }
    {
        ftmsbike replacement(false, false, 0, 1.0);
        QObject::connect(&replacement, &bluetoothdevice::connectedAndDiscovered,
                         [&announcements]() { ++announcements; });
        FtmsBikeRecoveryTestAccess::descriptorWritten(replacement);
        FtmsBikeRecoveryTestAccess::descriptorWritten(replacement);
        EXPECT_EQ(announcements, 2);
    }
}

class BluetoothPowerRecoveryTestAccess {
  public:
    static void preserve(bluetooth &manager, bluetoothdevice *trainer) { manager.preserveVirtualEndpoint(trainer); }
    static void restore(bluetooth &manager, bluetoothdevice *trainer) { manager.restoreVirtualEndpoint(trainer); }
    static void start(bluetooth &manager, const QBluetoothDeviceInfo &trainer) {
        manager.startPowerSensorRecovery(trainer);
    }
    static void retry(bluetooth &manager) { manager.retryPowerSensorRecovery(); }
    static bool active(const bluetooth &manager) { return manager.powerRecoveryTimer.isActive(); }
    static void expire(bluetooth &manager) { manager.powerRecoveryDeadlineMs = 0; }
    static void attachTrainer(bluetooth &manager, const QBluetoothDeviceInfo &trainer) {
        manager.ftmsBike = new ftmsbike(false, false, 0, 1.0);
        manager.ftmsBike->bluetoothDevice = trainer;
    }
    static void cleanup(bluetooth &manager) {
        manager.stopPowerSensorRecovery();
        delete manager.powerSensor;
        manager.powerSensor = nullptr;
        delete manager.ftmsBike;
        manager.ftmsBike = nullptr;
    }
    static bool hasPowerSensor(const bluetooth &manager) { return manager.powerSensor != nullptr; }
};

class PowerSensorRecoveryTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("PowerSensorRecovery")};
    std::unique_ptr<bluetooth> manager;
    static QBluetoothDeviceInfo makeDevice(QString address, const QString &name) {
        QBluetoothDeviceInfo info(QBluetoothAddress(address), name, 0);
        // Apple identifies devices by UUID rather than Bluetooth address.
        info.setDeviceUuid(QBluetoothUuid(QStringLiteral("00000000-0000-0000-0000-") + address.remove(QLatin1Char(':'))));
        return info;
    }
    const QBluetoothDeviceInfo trainer = makeDevice(QStringLiteral("11:22:33:44:55:66"),
                                                     QStringLiteral("Recovery trainer"));
    const QBluetoothDeviceInfo left = makeDevice(QStringLiteral("11:22:33:44:55:67"),
                                                  QStringLiteral("AssiomaPRO17155L"));
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::power_sensor_name, left.name());
        manager.reset(new bluetooth(false, QString(), false, false, 200, false, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        BluetoothPowerRecoveryTestAccess::attachTrainer(*manager, trainer);
    }
    void TearDown() override { BluetoothPowerRecoveryTestAccess::cleanup(*manager); }
};

TEST_F(PowerSensorRecoveryTest, LateLeftAdvertisementAttachesWithoutRebuildingTrainer) {
    auto *original = manager->device();
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    manager->deviceDiscovered(makeDevice(QStringLiteral("11:22:33:44:55:68"),
                                          QStringLiteral("AssiomaPRO17156R")));
    EXPECT_TRUE(BluetoothPowerRecoveryTestAccess::active(*manager));
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::hasPowerSensor(*manager));
    manager->deviceDiscovered(left);
    EXPECT_TRUE(BluetoothPowerRecoveryTestAccess::hasPowerSensor(*manager));
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
    EXPECT_EQ(manager->device(), original);
}

TEST_F(PowerSensorRecoveryTest, AttachesAlreadyDiscoveredSelectedSensorOnRetry) {
    manager->devices.append(left);
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    BluetoothPowerRecoveryTestAccess::retry(*manager);
    EXPECT_TRUE(BluetoothPowerRecoveryTestAccess::hasPowerSensor(*manager));
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
}

TEST_F(PowerSensorRecoveryTest, StopsWhenSelectionChangesOrDeadlineExpires) {
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Different sensor"));
    BluetoothPowerRecoveryTestAccess::retry(*manager);
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
    settings.qsettings.setValue(QZSettings::power_sensor_name, left.name());
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    BluetoothPowerRecoveryTestAccess::expire(*manager);
    BluetoothPowerRecoveryTestAccess::retry(*manager);
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::hasPowerSensor(*manager));
}

TEST_F(PowerSensorRecoveryTest, HonorsNoReconnectionAndDifferentTrainer) {
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    settings.qsettings.setValue(QZSettings::bluetooth_no_reconnection, true);
    BluetoothPowerRecoveryTestAccess::retry(*manager);
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
    settings.qsettings.setValue(QZSettings::bluetooth_no_reconnection, false);
    BluetoothPowerRecoveryTestAccess::start(*manager, left); // Saved trainer address no longer matches.
    BluetoothPowerRecoveryTestAccess::retry(*manager);
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::hasPowerSensor(*manager));
}

TEST_F(PowerSensorRecoveryTest, IgnoresDisabledAndPrimaryPowerSensorModes) {
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
    settings.qsettings.setValue(QZSettings::power_sensor_name, left.name());
    settings.qsettings.setValue(QZSettings::power_sensor_as_bike, true);
    BluetoothPowerRecoveryTestAccess::start(*manager, trainer);
    EXPECT_FALSE(BluetoothPowerRecoveryTestAccess::active(*manager));
}

TEST_F(PowerSensorRecoveryTest, KeepsOriginalVirtualEndpointAcrossTrainerDestruction) {
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    auto *original = new TestBleEndpoint(manager->device());
    manager->device()->adoptVirtualDevice(original);
    QPointer<virtualdevice> alive(original);
    VirtualBikeBleRecoveryTestAccess::schedule(*original);
    BluetoothPowerRecoveryTestAccess::preserve(*manager, manager->device());
    EXPECT_EQ(manager->device()->VirtualDevice(), nullptr);
    BluetoothPowerRecoveryTestAccess::cleanup(*manager); // Deletes the physical trainer.
    ASSERT_FALSE(alive.isNull());
    BluetoothPowerRecoveryTestAccess::attachTrainer(*manager, trainer);
    BluetoothPowerRecoveryTestAccess::restore(*manager, manager->device());
    ASSERT_EQ(manager->device()->VirtualDevice(), original);
    EXPECT_FALSE(VirtualBikeBleRecoveryTestAccess::pending(*original));
    EXPECT_EQ(original->rebuilds, 0);
    BluetoothPowerRecoveryTestAccess::preserve(*manager, manager->device());
    BluetoothPowerRecoveryTestAccess::cleanup(*manager);
    ASSERT_FALSE(alive.isNull());
    BluetoothPowerRecoveryTestAccess::attachTrainer(*manager, trainer);
    BluetoothPowerRecoveryTestAccess::restore(*manager, manager->device());
    EXPECT_EQ(manager->device()->VirtualDevice(), original);
    EXPECT_EQ(original->rebuilds, 0);
}

TEST_F(PowerSensorRecoveryTest, DifferentTrainerCannotAdoptPreservedEndpoint) {
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    auto *original = new TestBleEndpoint(manager->device());
    manager->device()->adoptVirtualDevice(original);
    QPointer<virtualdevice> alive(original);
    BluetoothPowerRecoveryTestAccess::preserve(*manager, manager->device());
    BluetoothPowerRecoveryTestAccess::cleanup(*manager);
    BluetoothPowerRecoveryTestAccess::attachTrainer(*manager, left);
    BluetoothPowerRecoveryTestAccess::restore(*manager, manager->device());
    ASSERT_FALSE(alive.isNull());
    EXPECT_NE(manager->device()->VirtualDevice(), original);
    EXPECT_EQ(original->rebuilds, 0);
}
