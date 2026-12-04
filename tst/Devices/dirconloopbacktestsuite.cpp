#include "dirconloopbacktestsuite.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QEventLoop>
#include <QSettings>
#include <QTcpServer>
#include <functional>

#include "Tools/testsettings.h"
#include "devices/dircon/dirconmanager.h"
#include "devices/dircon/dirconprocessor.h"
#include "devices/dircon/wahoodirconbike.h"
#include "devices/dircon/wahoodircontreadmill.h"
#include "devices/fakebike/fakebike.h"
#include "devices/faketreadmill/faketreadmill.h"
#include "qzsettings.h"
#include "virtualdevices/virtualtreadmill.h"

namespace {

bool waitForCondition(const std::function<bool()> &predicate, int timeoutMs) {
    const QDateTime endTime = QDateTime::currentDateTime().addMSecs(timeoutMs);
    while (QDateTime::currentDateTime() < endTime) {
        if (predicate()) {
            return true;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return predicate();
}

void configureDirconSettings(TestSettings &testSettings, int serverBasePort, int dirconId) {
    testSettings.qsettings.setValue(QZSettings::dircon_yes, true);
    testSettings.qsettings.setValue(QZSettings::dircon_server_base_port, serverBasePort);
    testSettings.qsettings.setValue(QZSettings::dircon_id, dirconId);
    testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    testSettings.qsettings.setValue(QZSettings::zwift_play_emulator, false);
    testSettings.qsettings.setValue(QZSettings::rouvy_compatibility, false);
    // Exercise the real subscription handshake instead of permissive unsolicited broadcasts.
    testSettings.qsettings.setValue(QZSettings::wahoo_rgt_dircon, true);
}

DirconDeviceInfo makeDirconDeviceInfo(const QString &name, quint16 port, bool isTreadmill) {
    DirconDeviceInfo deviceInfo;
    deviceInfo.name = name;
    deviceInfo.displayName = name + QStringLiteral(" (DirCon)");
    deviceInfo.address = QStringLiteral("127.0.0.1");
    deviceInfo.port = port;
    deviceInfo.isTreadmill = isTreadmill;
    return deviceInfo;
}

} // namespace

void DirconLoopbackTestSuite::test_fakebike_dircon_server_accepts_wahoodirconbike_client() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-loopback"));
    testSettings.activate();

    constexpr int kServerBasePort = 46000;
    configureDirconSettings(testSettings, kServerBasePort, 1);

    fakebike serverBike(true, true, true);
    DirconManager dirconServer(&serverBike, 4, 1.0);

    const DirconDeviceInfo deviceInfo = makeDirconDeviceInfo(QStringLiteral("Wahoo KICKR 0001"),
                                                             static_cast<quint16>(kServerBasePort), false);

    wahoodirconbike clientBike(deviceInfo, true, true, 4, 1.0);
    int readySignalCount = 0;
    QObject::connect(&clientBike, &bluetoothdevice::connectedAndDiscovered, &clientBike,
                     [&readySignalCount]() { ++readySignalCount; });

    const bool connected = waitForCondition([&clientBike]() { return clientBike.connected(); }, 5000);
    EXPECT_TRUE(connected) << "DirCon client failed to complete handshake against local fakebike DirCon server";
    EXPECT_EQ(readySignalCount, 1) << "DirCon bike must report readiness exactly once";
    EXPECT_EQ(clientBike.VirtualDevice(), nullptr)
        << "Virtual bike must remain disabled when the virtual-device setting is off";

    // Drive the fakebike with target power to force metric updates on the DirCon server side,
    // then verify the client receives non-zero telemetry through notifications.
    serverBike.changePower(180);

    const bool receivedTelemetry = waitForCondition(
        [&clientBike]() {
            return clientBike.wattsMetric().value() > 0 &&
                   clientBike.currentCadence().value() > 0 &&
                   clientBike.currentSpeed().value() > 0;
        },
        8000);
    EXPECT_TRUE(receivedTelemetry)
        << "DirCon client connected but did not receive expected bike telemetry (watt/cadence/speed)";

    testSettings.deactivate();
}

void DirconLoopbackTestSuite::test_faketreadmill_dircon_server_accepts_wahoodircontreadmill_client() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-loopback-treadmill"));
    testSettings.activate();

    constexpr int kServerBasePort = 46100;
    constexpr quint16 kTreadmillPortOffset = 3;
    configureDirconSettings(testSettings, kServerBasePort, 7);

    faketreadmill serverTreadmill(true, true, true);
    DirconManager dirconServer(&serverTreadmill, 4, 1.0);

    const DirconDeviceInfo deviceInfo =
        makeDirconDeviceInfo(QStringLiteral("Wahoo TREAD 0007"),
                             static_cast<quint16>(kServerBasePort + kTreadmillPortOffset), true);

    wahoodircontreadmill clientTreadmill(deviceInfo, true, true);

    const bool connected = waitForCondition([&clientTreadmill]() { return clientTreadmill.connected(); }, 5000);
    EXPECT_TRUE(connected) << "DirCon treadmill client failed to complete handshake against local fake treadmill";
    EXPECT_EQ(clientTreadmill.VirtualDevice(), nullptr)
        << "Virtual treadmill must remain disabled when the virtual-device setting is off";

    serverTreadmill.changeSpeed(8.5);
    serverTreadmill.changeInclination(4.0, 4.0);

    const bool receivedTelemetry = waitForCondition(
        [&clientTreadmill]() {
            return clientTreadmill.currentSpeed().value() > 0.0 &&
                   clientTreadmill.currentInclination().value() > 0.0;
        },
        8000);
    EXPECT_TRUE(receivedTelemetry)
        << "DirCon treadmill client connected but did not receive expected speed/inclination telemetry";

    testSettings.deactivate();
}

void DirconLoopbackTestSuite::test_wahoodircontreadmill_creates_virtual_treadmill_when_enabled() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-virtual-treadmill"));
    testSettings.activate();

    constexpr int kServerBasePort = 46300;
    constexpr quint16 kTreadmillPortOffset = 3;
    configureDirconSettings(testSettings, kServerBasePort, 17);

    faketreadmill serverTreadmill(true, true, true);
    DirconManager dirconServer(&serverTreadmill, 4, 1.0);

    // Emulate phone settings without a BLE adapter or a second DirCon server:
    // construct and register the virtual device, but don't start BLE advertising.
    testSettings.qsettings.setValue(QZSettings::dircon_yes, false);
    testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, true);
    testSettings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    testSettings.qsettings.setValue(QZSettings::virtual_device_force_bike, false);

    const DirconDeviceInfo deviceInfo =
        makeDirconDeviceInfo(QStringLiteral("Wahoo TREAD 0017"),
                             static_cast<quint16>(kServerBasePort + kTreadmillPortOffset), true);
    wahoodircontreadmill clientTreadmill(deviceInfo, true, true);

    EXPECT_TRUE(waitForCondition([&clientTreadmill]() { return clientTreadmill.connected(); }, 5000))
        << "DirCon treadmill client failed to initialize";
    auto *virtualTreadmill = qobject_cast<virtualtreadmill *>(clientTreadmill.VirtualDevice());
    EXPECT_NE(virtualTreadmill, nullptr)
        << "The DirCon client should register QZ's FTMS virtual treadmill once its handshake completes";

    serverTreadmill.changeSpeed(7.0);
    EXPECT_TRUE(waitForCondition([&clientTreadmill]() { return clientTreadmill.currentSpeed().value() > 0; }, 8000))
        << "The DirCon client must continue receiving telemetry with the virtual treadmill enabled";
    EXPECT_EQ(clientTreadmill.VirtualDevice(), virtualTreadmill)
        << "Repeated telemetry must not replace the already-created virtual treadmill";

    testSettings.deactivate();
}

void DirconLoopbackTestSuite::test_wahoodirconbike_creates_virtual_bike_when_enabled() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-virtual-bike"));
    testSettings.activate();

    constexpr int kServerBasePort = 46400;
    configureDirconSettings(testSettings, kServerBasePort, 19);

    fakebike serverBike(true, true, true);
    DirconManager dirconServer(&serverBike, 4, 1.0);

    // Exercise the FTMS virtual-bike bridge without BLE advertising or a second DirCon listener.
    testSettings.qsettings.setValue(QZSettings::dircon_yes, false);
    testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, true);
    testSettings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);

    const DirconDeviceInfo deviceInfo =
        makeDirconDeviceInfo(QStringLiteral("Wahoo KICKR 0019"), static_cast<quint16>(kServerBasePort), false);
    wahoodirconbike clientBike(deviceInfo, true, true, 4, 1.0);

    int readySignalCount = 0;
    QObject::connect(&clientBike, &bluetoothdevice::connectedAndDiscovered, &clientBike,
                     [&readySignalCount]() { ++readySignalCount; });

    EXPECT_TRUE(waitForCondition([&clientBike]() { return clientBike.connected(); }, 5000))
        << "DirCon bike client failed to initialize";
    auto *virtualBike = qobject_cast<virtualbike *>(clientBike.VirtualDevice());
    EXPECT_NE(virtualBike, nullptr) << "DirCon bike must expose an FTMS virtual bike when enabled";
    EXPECT_EQ(readySignalCount, 1) << "DirCon bike must report readiness exactly once";

    serverBike.changePower(170);
    EXPECT_TRUE(waitForCondition([&clientBike]() { return clientBike.wattsMetric().value() > 0; }, 8000))
        << "DirCon bike must keep receiving telemetry with its virtual bike enabled";
    EXPECT_EQ(clientBike.VirtualDevice(), virtualBike)
        << "Repeated bike telemetry must not replace the virtual bike";

    testSettings.deactivate();
}

void DirconLoopbackTestSuite::test_two_fakebike_dircon_servers_accept_two_wahoodirconbike_clients() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-two-instances"));
    testSettings.activate();

    constexpr int kFirstServerBasePort = 46200;
    constexpr int kSecondServerBasePort = 46210;

    configureDirconSettings(testSettings, kFirstServerBasePort, 11);
    fakebike firstServerBike(true, true, true);
    DirconManager firstDirconServer(&firstServerBike, 4, 1.0);

    configureDirconSettings(testSettings, kSecondServerBasePort, 12);
    fakebike secondServerBike(true, true, true);
    DirconManager secondDirconServer(&secondServerBike, 4, 1.0);

    const DirconDeviceInfo firstDeviceInfo =
        makeDirconDeviceInfo(QStringLiteral("Wahoo KICKR 0011"), static_cast<quint16>(kFirstServerBasePort), false);
    const DirconDeviceInfo secondDeviceInfo =
        makeDirconDeviceInfo(QStringLiteral("Wahoo KICKR 0012"), static_cast<quint16>(kSecondServerBasePort), false);

    wahoodirconbike firstClient(firstDeviceInfo, true, true, 4, 1.0);
    wahoodirconbike secondClient(secondDeviceInfo, true, true, 4, 1.0);

    EXPECT_TRUE(waitForCondition([&firstClient]() { return firstClient.connected(); }, 5000))
        << "First DirCon bike client failed to connect";
    EXPECT_TRUE(waitForCondition([&secondClient]() { return secondClient.connected(); }, 5000))
        << "Second DirCon bike client failed to connect";

    firstServerBike.changePower(170);
    secondServerBike.changePower(220);

    EXPECT_TRUE(waitForCondition([&firstClient]() { return firstClient.wattsMetric().value() > 0; }, 8000))
        << "First DirCon bike client did not receive telemetry";
    EXPECT_TRUE(waitForCondition([&secondClient]() { return secondClient.wattsMetric().value() > 0; }, 8000))
        << "Second DirCon bike client did not receive telemetry";

    testSettings.deactivate();
}

void DirconLoopbackTestSuite::test_dircon_bind_failure_diagnostics_and_recovery() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-bind-failure"));
    testSettings.activate();
    testSettings.qsettings.setValue(QZSettings::rouvy_compatibility, true);

    QTcpServer occupied;
    ASSERT_TRUE(occupied.listen(QHostAddress::AnyIPv4, 0));
    const quint16 port = occupied.serverPort();

    DirconProcessor processor({}, QStringLiteral("Wahoo KICKR test"), port, QStringLiteral("test"),
                              QStringLiteral("00:11:22:33:44:55"));
    int failures = 0;
    QObject::connect(&processor, &DirconProcessor::bindFailed, &processor,
                     [&](quint16 failedPort, QAbstractSocket::SocketError error, const QString &reason) {
                         ++failures;
                         EXPECT_EQ(failedPort, port);
                         EXPECT_EQ(error, QAbstractSocket::AddressInUseError);
                         EXPECT_FALSE(reason.isEmpty());
                     });

    EXPECT_FALSE(processor.init());
    EXPECT_EQ(failures, 1);
    EXPECT_FALSE(processor.init());
    EXPECT_EQ(failures, 2);
    EXPECT_TRUE(occupied.isListening());

    occupied.close();
    EXPECT_TRUE(processor.init()) << "DirCon must bind normally after the competing server releases its port";
    EXPECT_EQ(failures, 2);
    testSettings.deactivate();
}

TEST(DirconBindWarningsTest, DefersUntilUiReadyAndDeduplicatesPerFailureEpisode) {
    DirconBindWarnings warnings;
    warnings.failed(36866, QStringLiteral("port 36866 busy"));
    warnings.failed(36866, QStringLiteral("duplicate"));
    EXPECT_TRUE(warnings.hasPending());
    EXPECT_TRUE(warnings.takeNext(false).isEmpty());
    EXPECT_TRUE(warnings.hasPending());
    EXPECT_EQ(warnings.takeNext(true), QStringLiteral("port 36866 busy"));
    warnings.failed(36866, QStringLiteral("duplicate"));
    EXPECT_FALSE(warnings.hasPending());

    warnings.recovered(36866);
    warnings.failed(36866, QStringLiteral("new failure"));
    EXPECT_EQ(warnings.takeNext(true), QStringLiteral("new failure"));
    EXPECT_FALSE(warnings.hasPending());
}

TEST(DirconBindWarningsTest, RecoveryCancelsPendingAndPortsRemainIndependent) {
    DirconBindWarnings warnings;
    warnings.failed(36866, QStringLiteral("recovered"));
    warnings.failed(36869, QStringLiteral("still busy"));
    warnings.recovered(36866);
    EXPECT_TRUE(warnings.takeNext(false).isEmpty());
    EXPECT_EQ(warnings.takeNext(true), QStringLiteral("still busy"));
    EXPECT_FALSE(warnings.hasPending());
    EXPECT_TRUE(warnings.takeNext(true).isEmpty());
}
