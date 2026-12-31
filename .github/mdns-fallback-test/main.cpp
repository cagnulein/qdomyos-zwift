// Linux fault-injection harness for the actual qmdnsengine ServerPrivate.
#include <QCoreApplication>
#include <QNetworkInterface>
#include <QHostAddress>
#include <QTimer>
#include <QDebug>
#include <QVariant>
#include <netinet/in.h>
#include <sys/socket.h>
#include <cerrno>
#include <cstring>
#include "server_p.h"
#include <qmdnsengine/server.h>
#include <qmdnsengine/message.h>
#include "localipaddress.h"

static QByteArray mode;
static bool selectedWifi = false, injected = false;
static int nativeWifiSelections = 0;
static const QHostAddress wifi("192.0.2.1");
static const QHostAddress peer("192.0.2.2");

QList<QHostAddress> localipaddress::wifiIPv4() {
    if (mode == "ethernet-only" || mode == "java-empty") return {};
    if (mode == "java-ambiguous") return {wifi, QHostAddress("192.0.2.99")};
    return {wifi};
}

// GNU ld --wrap: replace only calls from the compiled application objects.
// Qt itself and the kernel retain their real interface and socket behavior.
extern "C" QList<QNetworkInterface> __real__ZN17QNetworkInterface13allInterfacesEv();
extern "C" QList<QNetworkInterface> __wrap__ZN17QNetworkInterface13allInterfacesEv() {
    auto interfaces = __real__ZN17QNetworkInterface13allInterfacesEv();
    if (mode == "normal" || mode == "java-empty" || mode == "java-ambiguous") return interfaces;
    for (int i = interfaces.size() - 1; i >= 0; --i)
        if (interfaces.at(i).name() == "qzwifi0") interfaces.removeAt(i);
    return interfaces;
}
extern "C" int __real_setsockopt(int, int, int, const void *, socklen_t);
extern "C" int __wrap_setsockopt(int fd, int level, int option, const void *value, socklen_t size) {
    if (level == IPPROTO_IP && option == IP_MULTICAST_IF && size == sizeof(in_addr)) {
        in_addr address{};
        std::memcpy(&address, value, sizeof(address));
        if (ntohl(address.s_addr) == wifi.toIPv4Address()) {
            ++nativeWifiSelections;
            if (mode == "set-fail" && !injected) {
                injected = true;
                qInfo() << "QZ_INJECT_SET_FAIL";
                errno = EIO;
                return -1;
            }
            int rc = __real_setsockopt(fd, level, option, value, size);
            selectedWifi = rc == 0;
            return rc;
        }
        if (selectedWifi) {
            selectedWifi = false;
            if (mode == "restore-fail" && !injected) {
                injected = true;
                qInfo() << "QZ_INJECT_RESTORE_FAIL";
                errno = EIO;
                return -1;
            }
        }
    }
    return __real_setsockopt(fd, level, option, value, size);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    mode = argv[1];
    QMdnsEngine::Server server;
    auto *d = server.findChild<QMdnsEngine::ServerPrivate *>();
    if (!d || d->ipv4Socket.state() != QAbstractSocket::BoundState) return 3;
    bool gotRx = false;
    bool gotCellRx = false;
    QObject::connect(&server, &QMdnsEngine::Server::messageReceived, &app,
        [&](const QMdnsEngine::Message &message) {
            if (message.address() == peer && !gotRx) {
                gotRx = true;
                qInfo() << "QZ_WIFI_RX";
            }
            if (message.address() == QHostAddress("198.51.100.2") && !gotCellRx) {
                gotCellRx = true;
                qInfo() << "QZ_CELL_RX";
            }
        });
    const auto send = [&](const QByteArray &marker) {
        d->writeToAllInterfaces(d->ipv4Socket, marker, QHostAddress("224.0.0.251"), 15353);
    };
    QTimer::singleShot(500, &app, [&] {
        send("qz-first");
        qInfo() << "QZ_BLOCKED_AFTER_FIRST" << d->ipv4Socket.property("androidMdnsMulticastBlocked").toBool();
    });
    QTimer::singleShot(2800, &app, [&] {
        qInfo() << "QZ_MAINTENANCE_INTERVAL" << d->timer.interval();
        qInfo() << "QZ_BLOCKED_BEFORE_SECOND" << d->ipv4Socket.property("androidMdnsMulticastBlocked").toBool();
        send("qz-second");
    });
    QTimer::singleShot(4500, &app, [&] {
        qInfo() << "QZ_NATIVE_WIFI_SELECTIONS" << nativeWifiSelections;
        qInfo() << "QZ_INJECTED" << injected;
        app.quit();
    });
    return app.exec();
}
