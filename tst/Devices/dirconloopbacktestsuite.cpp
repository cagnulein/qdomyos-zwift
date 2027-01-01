#include "dirconloopbacktestsuite.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QEventLoop>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <thread>

#include "Tools/testsettings.h"
#include "bluetooth.h"
#include "devices/dircon/dircondiscovery.h"
#include "devices/dircon/dirconmanager.h"
#include "devices/dircon/wahoodirconbike.h"
#include "devices/dircon/wahoodircontreadmill.h"
#include "devices/fakebike/fakebike.h"
#include "devices/faketreadmill/faketreadmill.h"
#include "discoveryoptions.h"
#include "qmdnsengine/dns.h"
#include "qmdnsengine/message.h"
#include "qmdnsengine/record.h"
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

void DirconLoopbackTestSuite::test_clients_skip_a_packet_they_do_not_accept() {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-skip-packet"));
    testSettings.activate();
    configureDirconSettings(testSettings, 46900, 29);

    // A client that parses the same packet forever never returns to this test: end the whole run instead of hanging
    std::promise<void> finished;
    std::thread watchdog([done = finished.get_future()]() {
        if (done.wait_for(std::chrono::seconds(30)) == std::future_status::timeout) {
            std::cerr << "A DirCon client hangs on a packet it does not accept" << std::endl;
            std::_Exit(EXIT_FAILURE);
        }
    });

    // The reply of a KICKR to a write of the control point: only the UUID, without data
    DirconPacket reply;
    reply.Identifier = DPKT_MSGID_WRITE_CHARACTERISTIC;
    reply.uuid = 0x2AD9;
    const QByteArray writeReply = reply.encode(1);
    EXPECT_EQ(writeReply.size(), DPKT_MESSAGE_HEADER_LENGTH + 16);

    const auto check = [&writeReply](QTcpServer &server, bluetoothdevice &client, quint16 dataUuid) {
        EXPECT_TRUE(waitForCondition([&server]() { return server.hasPendingConnections(); }, 3000));
        QTcpSocket *socket = server.nextPendingConnection();
        if (!socket) {
            return;
        }
        // Indoor Bike Data and Treadmill Data both start with the flags and the speed
        const auto speedFrame = [dataUuid](const char *data) {
            DirconPacket packet;
            packet.Identifier = DPKT_MSGID_UNSOLICITED_CHARACTERISTIC_NOTIFICATION;
            packet.uuid = dataUuid;
            packet.additional_data = QByteArray::fromHex(data);
            return packet.encode(0);
        };

        socket->write(writeReply + speedFrame("0000e803"));
        EXPECT_TRUE(waitForCondition([&client]() { return client.currentSpeed().value() == 10.0; }, 3000))
            << "The packet after the skipped one, in the same read, must be parsed";

        socket->write(writeReply);
        waitForCondition([]() { return false; }, 300);
        socket->write(speedFrame("0000b004"));
        EXPECT_TRUE(waitForCondition([&client]() { return client.currentSpeed().value() == 12.0; }, 3000))
            << "The packet after the skipped one, in the next read, must be parsed";
    };

    {
        QTcpServer server;
        EXPECT_TRUE(server.listen(QHostAddress::LocalHost));
        wahoodirconbike client(makeDirconDeviceInfo(QStringLiteral("Wahoo KICKR 0029"), server.serverPort(), false),
                               true, true, 4, 1.0);
        check(server, client, 0x2AD2);
    }
    {
        QTcpServer server;
        EXPECT_TRUE(server.listen(QHostAddress::LocalHost));
        wahoodircontreadmill client(
            makeDirconDeviceInfo(QStringLiteral("Wahoo TREAD 0029"), server.serverPort(), true), true, true);
        check(server, client, 0x2ACD);
    }

    finished.set_value();
    watchdog.join();
    testSettings.deactivate();
}

void DirconLoopbackTestSuite::test_stopped_discovery_ignores_a_late_service() {
    const QByteArray type = QByteArrayLiteral("_wahoo-fitness-tnp._tcp.local.");
    const QByteArray name = QByteArrayLiteral("Late KICKR.") + type;

    QMdnsEngine::Record ptr;
    ptr.setName(type);
    ptr.setType(QMdnsEngine::PTR);
    ptr.setTtl(120);
    ptr.setTarget(name);
    QMdnsEngine::Record srv;
    srv.setName(name);
    srv.setType(QMdnsEngine::SRV);
    srv.setTtl(120);
    srv.setTarget(QByteArrayLiteral("late-kickr.local."));
    srv.setPort(36866);
    QMdnsEngine::Message message;
    message.setResponse(true);
    message.addRecord(ptr);
    message.addRecord(srv);

    // The same message makes a resolver while the discovery runs, so it does announce a service
    DirconDiscovery running;
    running.startDiscovery();
    QMdnsEngine::Server *runningServer = running.findChild<QMdnsEngine::Server *>();
    ASSERT_NE(runningServer, nullptr);
    emit runningServer->messageReceived(message);
    EXPECT_EQ(running.findChildren<QMdnsEngine::Resolver *>().size(), 1);

    // After the stop the server and the browser live until the event loop gets to deleteLater()
    DirconDiscovery stopped;
    stopped.startDiscovery();
    QMdnsEngine::Server *stoppedServer = stopped.findChild<QMdnsEngine::Server *>();
    ASSERT_NE(stoppedServer, nullptr);
    stopped.stopDiscovery();
    emit stoppedServer->messageReceived(message);
    EXPECT_EQ(stopped.findChildren<QMdnsEngine::Resolver *>().size(), 0);

    // Now, while their server and cache are there: the browsers have no parent and would outlive them
    running.stopDiscovery();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// From the announcement on the network to the data of the machine: the chosen machine waits for the heart rate sensor, is
// connected in the middle of the Bluetooth search, and the sensor is connected once the real handshake is over
void DirconLoopbackTestSuite::test_chosen_machine_is_connected_during_the_bluetooth_search(bool treadmill) {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-chosen"));
    testSettings.qsettings.clear();
    testSettings.activate();

    const int serverBasePort = treadmill ? 46700 : 46600;
    configureDirconSettings(testSettings, serverBasePort, 31);
    const QString belt = QStringLiteral("HRM 0001");
    testSettings.qsettings.setValue(QZSettings::heart_rate_belt_name, belt);

    fakebike serverBike(true, true, true);
    faketreadmill serverTreadmill(true, true, true);
    DirconManager dirconServer(treadmill ? static_cast<bluetoothdevice *>(&serverTreadmill) : &serverBike, 4, 1.0);

    // not the name the server itself announces: only the message below is meant here
    const QByteArray name = treadmill ? QByteArrayLiteral("Loopback TREAD") : QByteArrayLiteral("Loopback KICKR");
    discoveryoptions options;
    options.deviceName = QString::fromLatin1(name) + QStringLiteral(" (DirCon)");
    options.startDiscovery = false;
    options.logs = false;
    {
        bluetooth client(options);
        client.homeformLoaded = true;
        int machines = 0;
        QObject::connect(&client, &bluetooth::bluetoothDeviceConnected, &client, [&machines]() { ++machines; });
        const auto found = [&client](const QString &deviceName) {
            client.deviceDiscovered(
                QBluetoothDeviceInfo(QBluetoothAddress(quint64(qHash(deviceName)) + 1), deviceName, 0));
        };

        // There is no Bluetooth search in the tests, and without one the machine is connected as soon as it is announced:
        // the announcement only puts it in the list here, as in the middle of a search
        DirconDiscovery *discovery = client.findChild<DirconDiscovery *>();
        ASSERT_NE(discovery, nullptr);
        QObject::disconnect(discovery, &DirconDiscovery::deviceDiscovered, &client, nullptr);
        discovery->startDiscovery();
        QMdnsEngine::Server *mdns = discovery->findChild<QMdnsEngine::Server *>();
        ASSERT_NE(mdns, nullptr);

        const QByteArray type = QByteArrayLiteral("_wahoo-fitness-tnp._tcp.local.");
        const QByteArray host = QByteArrayLiteral("qz-loopback.local.");
        QMdnsEngine::Record ptr;
        ptr.setName(type);
        ptr.setType(QMdnsEngine::PTR);
        ptr.setTtl(120);
        ptr.setTarget(name + '.' + type);
        QMdnsEngine::Record srv;
        srv.setName(name + '.' + type);
        srv.setType(QMdnsEngine::SRV);
        srv.setTtl(120);
        srv.setTarget(host);
        srv.setPort(quint16(serverBasePort + (treadmill ? 3 : 0)));
        QMdnsEngine::Record address;
        address.setName(host);
        address.setType(QMdnsEngine::A);
        address.setTtl(120);
        address.setAddress(QHostAddress(QHostAddress::LocalHost));
        QMdnsEngine::Message message;
        message.setResponse(true);
        message.addRecord(ptr);
        message.addRecord(srv);
        message.addRecord(address);
        emit mdns->messageReceived(message);
        EXPECT_TRUE(waitForCondition(
            [discovery, &options]() { return !discovery->findDeviceByName(options.deviceName).displayName.isEmpty(); },
            3000))
            << "The announced machine is not in the list";

        found(QStringLiteral("QZ nearby"));
        waitForCondition([]() { return false; }, 300);
        EXPECT_EQ(client.device(), nullptr) << "The heart rate sensor would be lost";

        found(belt);
        EXPECT_TRUE(waitForCondition([&client]() { return client.device() && client.device()->connected(); }, 5000))
            << "The machine waits for the end of the Bluetooth search";
        EXPECT_TRUE(waitForCondition([&client]() { return client.heartRateDevice() != nullptr; }, 3000))
            << "The heart rate sensor is not connected with the machine";

        serverBike.changePower(180);
        serverTreadmill.changeSpeed(8.5);
        EXPECT_TRUE(waitForCondition(
            [&client]() { return client.device() && client.device()->currentSpeed().value() > 0; }, 8000))
            << "No data from the machine";

        // the search goes on and ends
        found(QStringLiteral("Domyos nearby"));
        ASSERT_TRUE(QMetaObject::invokeMethod(&client, "finished", Qt::DirectConnection));
        EXPECT_EQ(machines, 1);
        EXPECT_TRUE(client.device() && client.device()->connected()) << "The end of the search broke the connection";

        client.restart();
        // the mDNS browser has no parent and would outlive its server and cache
        discovery->stopDiscovery();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    testSettings.qsettings.clear();
    testSettings.deactivate();
}

// A machine just switched on may be announced before it accepts connections
void DirconLoopbackTestSuite::test_client_waits_for_a_machine_that_is_still_starting(bool treadmill) {
    TestSettings testSettings(QStringLiteral("qz-test-org"), QStringLiteral("qz-test-dircon-starting"));
    testSettings.qsettings.clear();
    testSettings.activate();

    const int serverBasePort = treadmill ? 46720 : 46620;
    configureDirconSettings(testSettings, serverBasePort, 37);
    const DirconDeviceInfo info =
        makeDirconDeviceInfo(QStringLiteral("Starting"), quint16(serverBasePort + (treadmill ? 3 : 0)), treadmill);
    {
        fakebike serverBike(true, true, true);
        faketreadmill serverTreadmill(true, true, true);
        int refused = 0; // before the client, which disconnects when it is deleted
        std::unique_ptr<bluetoothdevice> client;
        const auto count = [&refused]() { ++refused; };
        if (treadmill) {
            auto *machine = new wahoodircontreadmill(info, true, true);
            QObject::connect(machine, &wahoodircontreadmill::disconnected, machine, count);
            client.reset(machine);
        } else {
            auto *machine = new wahoodirconbike(info, true, true, 4, 1.0);
            QObject::connect(machine, &wahoodirconbike::disconnected, machine, count);
            client.reset(machine);
        }
        EXPECT_TRUE(waitForCondition([&refused]() { return refused > 0; }, 5000)) << "The port is not closed";
        EXPECT_FALSE(client->connected());

        {
            // the port is open, but the machine closes the connection without an answer
            QTcpServer notReady;
            int closed = 0;
            QObject::connect(&notReady, &QTcpServer::newConnection, &notReady, [&notReady, &closed]() {
                while (QTcpSocket *socket = notReady.nextPendingConnection()) {
                    socket->disconnectFromHost();
                    ++closed;
                }
            });
            const int before = refused;
            ASSERT_TRUE(notReady.listen(QHostAddress::Any, info.port)) << "The port is taken";
            EXPECT_TRUE(waitForCondition([&closed]() { return closed > 0; }, 10000))
                << "The connection is not tried again after a refusal";
            EXPECT_TRUE(waitForCondition([&refused, before]() { return refused > before; }, 3000));
        }
        EXPECT_FALSE(client->connected());

        std::unique_ptr<DirconManager> dirconServer(new DirconManager(
            treadmill ? static_cast<bluetoothdevice *>(&serverTreadmill) : &serverBike, 4, 1.0));
        EXPECT_TRUE(waitForCondition([&client]() { return client->connected(); }, 10000))
            << "The connection is not tried again after the machine closed it";
        serverBike.changePower(180);
        serverTreadmill.changeSpeed(8.5);
        EXPECT_TRUE(waitForCondition([&client]() { return client->currentSpeed().value() > 0; }, 8000))
            << "No data from the machine";

        // as before: a connection lost later is not tried again
        dirconServer.reset();
        EXPECT_TRUE(waitForCondition([&client]() { return !client->connected(); }, 5000));
        QTcpServer again;
        ASSERT_TRUE(again.listen(QHostAddress::Any, info.port)) << "The port is taken";
        EXPECT_FALSE(waitForCondition([&again]() { return again.hasPendingConnections(); }, 3500))
            << "A lost connection is tried again";
    }
    testSettings.qsettings.clear();
    testSettings.deactivate();
}
