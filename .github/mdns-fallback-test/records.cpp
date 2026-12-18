// Exercise the real provider/hostname record generation under a controlled
// interface model. No hooks or replacements are shipped in QZ.
#include <QCoreApplication>
#include <QNetworkInterface>
#include <QHostAddress>
#include <QDebug>
#include <QList>
#include <QUdpSocket>
#include <qmdnsengine/abstractserver.h>
#include <qmdnsengine/dns.h>
#include <qmdnsengine/message.h>
#include <qmdnsengine/hostname.h>
#include <qmdnsengine/query.h>
#include <qmdnsengine/record.h>
#include "hostname_p.h"
#include "provider_p.h"
#include "localipaddress.h"

using namespace QMdnsEngine;
static QByteArray mode;
static const QHostAddress wifi("192.0.2.1"), wifiPeer("192.0.2.2");
static const QHostAddress wired("198.51.100.1"), wiredPeer("198.51.100.2");

extern "C" QList<QNetworkInterface> __real__ZN17QNetworkInterface13allInterfacesEv();
extern "C" QList<QNetworkInterface> __wrap__ZN17QNetworkInterface13allInterfacesEv() {
    const auto real = __real__ZN17QNetworkInterface13allInterfacesEv();
    QList<QNetworkInterface> result;
    // Explicit deterministic cell/ethernet-first order for overlapping subnets.
    for (const auto &name : {QStringLiteral("qzcell0"), QStringLiteral("qzwifi0")}) {
        for (const auto &iface : real) {
            if (iface.name() != name) continue;
            if (name == "qzwifi0" && (mode == "ethernet-only" || mode == "hidden")) continue;
            if (name == "qzcell0" && mode != "ethernet-only" && mode != "overlap") continue;
            result.append(iface);
        }
    }
    return result;
}
extern "C" QNetworkInterface::InterfaceType __wrap__ZNK17QNetworkInterface4typeEv(const QNetworkInterface *iface) {
    return iface->name() == "qzwifi0" ? QNetworkInterface::Wifi : QNetworkInterface::Ethernet;
}
QList<QHostAddress> localipaddress::wifiIPv4() {
    if (mode == "java-empty" || mode == "ethernet-only") return {};
    if (mode == "java-ambiguous") return {wifi, QHostAddress("192.0.2.99")};
    return {wifi};
}
// The candidate's actual native route-selection function is compiled from its
// pinned source separately. Only its JNI address enumeration is stubbed here.

class CaptureServer : public AbstractServer {
public:
    QList<Message> sent;
    void sendMessage(const Message &message) override { sent.append(message); }
    void sendMessageToAll(const Message &message) override { sent.append(message); }
    void query(const QByteArray &name, quint16 type, const QHostAddress &from) {
        sent.clear();
        Message message;
        message.setAddress(from);
        message.setPort(5353);
        Query question;
        question.setType(type);
        question.setName(name);
        message.addQuery(question);
        emit messageReceived(message);
    }
};

static bool checkRecords(const char *label, const QList<Message> &messages,
                         const QByteArray &hostname, const QHostAddress &expected,
                         bool service) {
    int addresses = 0;
    bool ok = true, ptr = false, srv = false, txt = false;
    for (const auto &message : messages) {
        // Check the actual encoded DNS response, not the in-memory address alone.
        QByteArray packet;
        toPacket(message, packet);
        Message decoded;
        if (!fromPacket(packet, decoded)) { ok = false; continue; }
        for (const auto &record : decoded.records()) {
            if (record.type() == A && record.name() == hostname) {
                ++addresses;
                qInfo() << label << "A" << record.address().toString();
                if (record.address() != expected) ok = false;
            }
            if (record.type() == PTR && record.target() == "QZ._qzws._tcp.local.") ptr = true;
            if (record.type() == SRV && record.target() == hostname && record.port() == 45595) srv = true;
            if (record.type() == TXT && record.attributes().value("path") == "/") txt = true;
        }
    }
    ok = ok && addresses > 0 && (!service || (ptr && srv && txt));
    qInfo().noquote() << label << (ok ? "PASS" : "FAIL") << "expected" << expected.toString()
                      << "count" << addresses;
    return ok;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    mode = argv[1];
    CaptureServer server;
    const auto interfaces = QNetworkInterface::allInterfaces();
    if (interfaces.size() != (mode == "overlap" ? 2 : mode == "hidden" ? 0 : 1)) {
        qCritical() << "INFRASTRUCTURE: unexpected Qt fixture interfaces";
        return 2;
    }
    const QHostAddress expected = mode == "ethernet-only" ? wired : wifi;
    const QHostAddress peer = mode == "ethernet-only" ? wiredPeer : wifiPeer;
    Hostname hostname(&server, "qz-test", HostnameAddressFamily::IPv4Only);
    auto *h = hostname.findChild<HostnamePrivate *>();
    if (!h) return 2;
    h->registrationTimer.stop();
    h->hostnameRegistered = true;
    const QByteArray host = hostname.hostname();

    ProviderPrivate provider(nullptr, &server, &hostname);
    provider.confirmed = true;
    provider.ptrProposed.setName("_qzws._tcp.local.");
    provider.ptrProposed.setTarget("QZ._qzws._tcp.local.");
    provider.srvProposed.setName("QZ._qzws._tcp.local.");
    provider.srvProposed.setTarget(host);
    provider.srvProposed.setPort(45595);
    provider.txtProposed.setName("QZ._qzws._tcp.local.");
    provider.txtProposed.addAttribute("path", "/");

    server.sent.clear();
    provider.publish();
    bool ok = checkRecords("announce", server.sent, host, expected, true);
    server.query("_qzws._tcp.local.", PTR, peer);
    ok = checkRecords("browse", server.sent, host, expected, true) && ok;
    server.query(host, A, peer);
    ok = checkRecords("host-query", server.sent, host, expected, false) && ok;
    provider.sayGoodbye();
    return ok ? 0 : 1;
}
