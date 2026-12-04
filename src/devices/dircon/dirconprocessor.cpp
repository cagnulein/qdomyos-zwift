#include "dirconprocessor.h"
#include "dirconpacket.h"
#include "homeform.h"
#include "qzsettings.h"
#include <QDateTime>
#include <QGuiApplication>
#include <QSettings>
#include <QHostInfo>
#include <QTimer>
#include <QCoreApplication>

int DirconProcessor::networkLostGeneration = 0;

namespace {
DirconBindWarnings bindWarnings;
bool bindWarningFlushScheduled = false;

void scheduleBindWarningFlush(int delay = 0) {
    auto *app = QCoreApplication::instance();
    if (!qobject_cast<QGuiApplication *>(app) || QCoreApplication::closingDown() ||
        bindWarningFlushScheduled)
        return;
    bindWarningFlushScheduled = true;
    QTimer::singleShot(delay, app, [] {
        bindWarningFlushScheduled = false;
        DirconProcessor::flushBindWarnings();
    });
}
}

void DirconProcessor::flushBindWarnings() {
    if (QCoreApplication::closingDown() || !bindWarnings.hasPending())
        return;
    auto *home = homeform::singleton();
    // main() explicitly flushes after constructing homeform, so no polling
    // or lost warnings when the UI has not yet been created.
    if (!home)
        return;
    const QString message = bindWarnings.takeNext(home->toastRequested().isEmpty());
    if (!message.isEmpty())
        home->setToastRequested(message);
    // Let QML consume the previous toast before submitting another.
    if (bindWarnings.hasPending())
        scheduleBindWarningFlush(100);
}

DirconProcessor::DirconProcessor(const QList<DirconProcessorService *> &my_services, const QString &serv_name,
                                 quint16 serv_port, const QString &serv_sn, const QString &my_mac, QObject *parent)
    : QObject(parent), services(my_services), mac(my_mac), serverPort(serv_port), serialN(serv_sn),
      serverName(serv_name) {
    qDebug() << "In the constructor of dircon processor for" << serverName;
    QSettings settings;
    rouvy_compatibility = settings.value(QZSettings::rouvy_compatibility, QZSettings::default_rouvy_compatibility).toBool();
    wahoo_rgt_dircon = settings.value(QZSettings::wahoo_rgt_dircon, QZSettings::default_wahoo_rgt_dircon).toBool();
    foreach (DirconProcessorService *my_service, my_services) { my_service->setParent(this); }
    handledNetworkLostGeneration = networkLostGeneration; // a loss before this processor isn't its
    if (QGuiApplication *guiApp = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(guiApp, &QGuiApplication::applicationStateChanged, this, &DirconProcessor::applicationStateChanged);
    }
}

DirconProcessor::~DirconProcessor() {
    // The three mDNS objects are all children of this processor, and QObject destroys
    // children in the order they were added - which initAdvertising() makes server,
    // hostname, provider. That is exactly backwards: ~ProviderPrivate() sends the goodbye
    // through `server->sendMessageToAll()`, so it reaches through a QObject that was freed
    // two destructors ago.
    //
    // It cost nothing for a long time because the ordinary quit path never gets there. The
    // provider only says goodbye once its name has been confirmed by a probe - a second or
    // two after the endpoint comes up - and on quit `aboutToQuit` fires sayGoodbye() first,
    // which sets saidGoodbye and makes the destructor's call return early. What is left is
    // every mid-session teardown: releaseShared(), which DirconManager::shared() calls when
    // a treadmill replaces a bike. That path crashed, and the goodbye it exists to send was
    // being written into freed memory rather than onto the wire.
    //
    // So take them down in dependency order instead of leaving it to child order.
    delete mdnsProvider;
    mdnsProvider = nullptr;
    delete mdnsHostname;
    mdnsHostname = nullptr;
    delete mdnsServer;
    mdnsServer = nullptr;
}

QString DirconProcessor::convertUUIDFromUINT16ToString (quint16 uuid) {
    if(uuid == ZWIFT_PLAY_CHAR1_ENUM_VALUE)
        return ZWIFT_PLAY_CHAR1_UUID_STRING;
    if(uuid == ZWIFT_PLAY_CHAR2_ENUM_VALUE)
        return ZWIFT_PLAY_CHAR2_UUID_STRING;
    if(uuid == ZWIFT_PLAY_CHAR3_ENUM_VALUE)
        return ZWIFT_PLAY_CHAR3_UUID_STRING;
    return "";
}

bool DirconProcessor::initServer() {
    qDebug() << "Initializing dircon tcp server for" << serverName;
    if (!server) {
        server = new QTcpServer(this);
        connect(server, SIGNAL(newConnection()), this, SLOT(tcpNewConnection()));
        qDebug() << "Dircon TCP Server built" << serverName;
    }
    if (!server->isListening()) {
        qDebug() << "Dircon TCP Server trying to listen" << serverPort;
        // Listen only on IPv4 for Apple TV/Windows compatibility (like Elite Avanti) when Rouvy compatibility is enabled
        return server->listen(rouvy_compatibility ? QHostAddress::AnyIPv4 : QHostAddress::Any, serverPort);
    } else
        return true;
}

void DirconProcessor::initAdvertising() {
    /*    if (!zeroConf) {
            qDebug() << "Dircon Adv init for" << service->uuid;
            zeroConf = new QZeroConf(this);
            zeroConf->addServiceTxtRecord(
                "ble-service-uuids",
                QString(QStringLiteral(DP_BASE_UUID))
                    .replace("u", QString(QStringLiteral("%1")).arg(service->uuid, 4, 16, QLatin1Char('0'))));
            zeroConf->addServiceTxtRecord("mac-address", mac);
            zeroConf->addServiceTxtRecord("serial-number", service->serialN);
            zeroConf->startServicePublish(service->serverName.toUtf8().constData(), "_wahoo-fitness-tnp._tcp", "local",
                                          service->serverPort);
            connect(zeroConf, SIGNAL(servicePublished()), this, SLOT(advOK()));
            connect(zeroConf, SIGNAL(error(QZeroConf::error_t)), this, SLOT(advError(QZeroConf::error_t)));
        }*/
    if (!mdnsServer) {
        qDebug() << "Dircon Adv init for" << serverName;
        mdnsServer = new QMdnsEngine::Server(this);
        // MyWhoosh keys its pending-service map on the instance name with spaces
        // hyphenated - WahooProgram.ServiceFound() does serviceName.Replace(" ", "-")
        // + ".local." - then looks that key up with the SRV target hostname and drops
        // the device silently when it misses. The old trailing "H" and the unhyphenated
        // spaces both broke that match, so MyWhoosh never resolved us and never opened
        // TCP to 36866. Hostname appends ".local." itself, and Rouvy ignores the target.
        // IPv4Only because initServer() binds AnyIPv4: publishing an AAAA would
        // advertise a link-local address nothing is listening on, and a client
        // that picks it stalls in SYN_SENT rather than falling back.
        mdnsHostname = new QMdnsEngine::Hostname(mdnsServer, serverName.toUtf8().replace(' ', '-'),
                                                 QMdnsEngine::HostnameAddressFamily::IPv4Only, this);
        mdnsProvider = new QMdnsEngine::Provider(mdnsServer, mdnsHostname, this);
        QMdnsEngine::Service mdnsService;
        // Both spellings encode to the same bytes - writeName() chops the trailing
        // dot - so the Rouvy branch never changed what went out on the wire. What it
        // did do was leave the record names unable to match any query, which is why
        // Rouvy could only find QZ if it was already running when QZ announced.
        mdnsService.setType("_wahoo-fitness-tnp._tcp.local.");
        mdnsService.setName(serverName.toUtf8());
        mdnsService.addAttribute(QByteArrayLiteral("mac-address"), mac.toUtf8());
        mdnsService.addAttribute(QByteArrayLiteral("serial-number"), serialN.toUtf8());
        QString ble_uuids;
        if (rouvy_compatibility) {
            QStringList uuid_list;
            foreach (DirconProcessorService *service, services) {
                // Filter: only advertise 0x1826 for KICKR (skip 0x1818, 0x1816)
                if(service->uuid == 0x1818 || service->uuid == 0x1816) {
                    continue;
                }

                if(service->uuid == ZWIFT_PLAY_ENUM_VALUE) {
                    uuid_list.append(ZWIFT_PLAY_UUID_STRING);
                } else {
                    // Use short format with 0x prefix (Apple TV/Windows compatibility)
                    uuid_list.append(QString(QStringLiteral("0x%1"))
                        .arg(service->uuid, 4, 16, QLatin1Char('0')));
                }
            }
            ble_uuids = uuid_list.join(",");
        } else {
            int i = 0;
            foreach (DirconProcessorService *service, services) {
                if(service->uuid == ZWIFT_PLAY_ENUM_VALUE) {
                    ble_uuids += ZWIFT_PLAY_UUID_STRING +
                        ((i++ < services.size() - 1) ? QStringLiteral(",") : QStringLiteral(""));
                } else {
                    ble_uuids += QString(QStringLiteral(DP_BASE_UUID))
                        .replace("u", QString(QStringLiteral("%1")).arg(service->uuid, 4, 16, QLatin1Char('0'))) +
                    ((i++ < services.size() - 1) ? QStringLiteral(",") : QStringLiteral(""));
                }
            }
        }
        mdnsService.addAttribute(QByteArrayLiteral("ble-service-uuids"), ble_uuids.toUtf8());
        mdnsService.setPort(serverPort);
        mdnsProvider->update(mdnsService);
        qDebug() << "Dircon Adv init for" << serverName << " end";
    }
}

bool DirconProcessor::init() {
    qDebug() << "Dircon Processor init for" << serverName;
    const bool rv = initServer();
    qDebug() << "Dircon TCP Server RV" << rv;
    if (rv) {
        bindWarnings.recovered(serverPort);
        initAdvertising();
    } else {
        const auto socketError = server->serverError();
        const QString reason = server->errorString();
        qWarning().noquote() << "DirCon TCP bind failed for" << serverName << "port" << serverPort
                             << "socket error" << static_cast<int>(socketError) << "reason:" << reason
                             << "IPv4 only:" << rouvy_compatibility;
        emit bindFailed(serverPort, socketError, reason);
        bindWarnings.failed(serverPort,
            socketError == QAbstractSocket::AddressInUseError
                ? QObject::tr("DirCon port %1 is already in use. Check Fake Device settings or other apps, then restart QZ.").arg(serverPort)
                : QObject::tr("DirCon could not start on port %1. Check the QZ Debug Log for details.").arg(serverPort));
        scheduleBindWarningFlush();
    }
    return rv;
}

void DirconProcessor::tcpNewConnection() {
    QTcpSocket *socket = server->nextPendingConnection();
    qDebug() << "New connection from" << socket->peerAddress().toString() << ":" << socket->peerPort()
             << " uuid = " << serverName;
    connect(socket, SIGNAL(disconnected()), this, SLOT(tcpDisconnected()));
    connect(socket, SIGNAL(readyRead()), this, SLOT(tcpDataAvailable()));
    DirconProcessorClient *client = new DirconProcessorClient(socket);
    clientsMap.insert(socket, client);

    // No unsolicited 0x2AD2 here. The Apple TV/Windows compatibility frame is still sent -
    // see the DPKT_MSGID_ENABLE_CHARACTERISTIC_NOTIFICATIONS branch in processPacket() -
    // but only once a client has actually subscribed to Indoor Bike Data. A frame pushed
    // at connect time, before the client has even discovered the characteristic, made
    // MyWhoosh disable 0x2AD2 outright and fall back to CSC with no power source, even
    // when the payload was truthful. Observed 2026-08-25 against MyWhoosh on Windows 11.
}

void DirconProcessor::tcpDisconnected() {
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    DirconProcessorClient *client = clientsMap.value(socket);
    const qint64 sinceData =
        client && client->lastDataMs ? QDateTime::currentMSecsSinceEpoch() - client->lastDataMs : -1;
    // Who closed it and how: RemoteHostClosedError is the app (Zwift) hanging up, a network error or unsent
    // bytes piling up point at Wi-Fi; the app state tells whether QZ was in the background at the time
    qDebug() << "Disconnection from" << socket->peerAddress().toString() << ":" << socket->peerPort()
             << " uuid = " << serverName << "error" << socket->error() << socket->errorString() << "unsent bytes"
             << socket->bytesToWrite() << "ms since last data" << sinceData << "app state"
             << QGuiApplication::applicationState();
    // NetworkError ("Software caused connection abort") is the phone dropping the socket, not the
    // client hanging up: Android does it to an app in the background without a foreground service
    if (socket->error() == QAbstractSocket::NetworkError) {
        if (QGuiApplication::applicationState() == Qt::ApplicationActive) {
            restartServer();
        } else {
            networkLostGeneration++;
            if (homeform::singleton()) {
                homeform::singleton()->backgroundNetworkLost();
            }
        }
    }
    clientsMap.remove(socket);
    socket->deleteLater();
    emit clientDisconnected();
}

void DirconProcessor::applicationStateChanged(Qt::ApplicationState state) {
    if (state != Qt::ApplicationActive || handledNetworkLostGeneration == networkLostGeneration) {
        return;
    }
    handledNetworkLostGeneration = networkLostGeneration;
    restartAttempts = 0;
    // give Android a moment to give the network back before binding again
    QTimer::singleShot(1000, this, &DirconProcessor::restartServer);
}

void DirconProcessor::restartServer() {
    qDebug() << "Dircon restarting server and mDNS for" << serverName << "attempt" << restartAttempts + 1;
    if (server) {
        server->close();
    }
    // same dependency order as the destructor: the provider says goodbye through the server
    delete mdnsProvider;
    mdnsProvider = nullptr;
    delete mdnsHostname;
    mdnsHostname = nullptr;
    delete mdnsServer;
    mdnsServer = nullptr;
    if (init()) {
        restartAttempts = 0;
    } else if (++restartAttempts < 5) {
        // the network may not be back yet: without a retry nothing would bring the server up again,
        // no client can reach it to fail once more
        QTimer::singleShot(2000, this, &DirconProcessor::restartServer);
    } else {
        qDebug() << "Dircon restart gave up for" << serverName;
        restartAttempts = 0;
    }
}

DirconPacket DirconProcessor::processPacket(DirconProcessorClient *client, const DirconPacket &pkt) {
    DirconPacket out;
    if (pkt.isRequest) {
        bool cfound = false;
        DirconProcessorCharacteristic *cc;
        DirconProcessorService *service;
        out.isRequest = false;
        out.Identifier = pkt.Identifier;
        if (pkt.Identifier == DPKT_MSGID_DISCOVER_SERVICES) {
            out.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
            foreach (service, services)
                out.uuids.append(service->uuid);
        } else if (pkt.Identifier == DPKT_MSGID_DISCOVER_CHARACTERISTICS) {
            foreach (service, services)
                if (service->uuid == pkt.uuid) {
                    cfound = true;
                    out.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
                    out.uuid = pkt.uuid;
                    foreach (cc, service->chars) {
                        out.uuids.append(cc->uuid);
                        out.additional_data.append(cc->type);
                    }
                    break;
                }
            if (!cfound)
                out.ResponseCode = DPKT_RESPCODE_SERVICE_NOT_FOUND;
        } else if (pkt.Identifier == DPKT_MSGID_READ_CHARACTERISTIC) {
            foreach (service, services) {
                foreach (cc, service->chars) {
                    if (cc->uuid == pkt.uuid) {
                        cfound = true;
                        if (cc->type & DPKT_CHAR_PROP_FLAG_READ) {
                            out.uuid = pkt.uuid;
                            out.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
                            out.additional_data.append(cc->read_values);
                            emit onCharacteristicRead(cc->uuid);
                        } else
                            out.ResponseCode = DPKT_RESPCODE_CHARACTERISTIC_OPERATION_NOT_SUPPORTED;
                        break;
                    }
                }
                if (cfound)
                    break;
            }
            if (!cfound)
                out.ResponseCode = DPKT_RESPCODE_CHARACTERISTIC_NOT_FOUND;
        } else if (pkt.Identifier == DPKT_MSGID_WRITE_CHARACTERISTIC) {
            foreach (service, services) {
                foreach (cc, service->chars) {
                    if (cc->uuid == pkt.uuid) {
                        cfound = true;
                        if (cc->type & DPKT_CHAR_PROP_FLAG_WRITE) {
                            int res;
                            if (cc->writeP &&
                                (res = cc->writeP->writeProcess(cc->uuid, pkt.additional_data, out.additional_data)) !=
                                    CP_INVALID) {
                                out.uuid = pkt.uuid;
                                out.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
                            } else
                                out.Identifier = DPKT_MSGID_ERROR;
                            emit onCharacteristicWrite(cc->uuid, pkt.additional_data);
                        } else
                            out.ResponseCode = DPKT_RESPCODE_CHARACTERISTIC_OPERATION_NOT_SUPPORTED;
                        break;
                    }
                }
                if (cfound)
                    break;
            }
            if (!cfound)
                out.ResponseCode = DPKT_RESPCODE_CHARACTERISTIC_NOT_FOUND;
        } else if (pkt.Identifier == DPKT_MSGID_ENABLE_CHARACTERISTIC_NOTIFICATIONS) {
            foreach (service, services) {
                foreach (cc, service->chars) {
                    if (cc->uuid == pkt.uuid) {
                        cfound = true;
                        if (cc->type & (DPKT_CHAR_PROP_FLAG_NOTIFY | DPKT_CHAR_PROP_FLAG_INDICATE)) {
                            int idx;
                            char notif = pkt.additional_data.at(0);
                            out.uuid = pkt.uuid;

                            if ((idx = client->char_notify.indexOf(pkt.uuid)) >= 0 && !notif)
                                client->char_notify.removeAt(idx);
                            else if (idx < 0 && notif) {
                                client->char_notify.append(pkt.uuid);
                                // The Elite Avanti sends an Indoor Bike Data frame as soon as
                                // a client is listening, and Apple TV/Windows clients expect
                                // one. Give them the last frame CharacteristicNotifier2AD2
                                // produced rather than a hand-built payload, so the greeting
                                // and the stream that follows describe the same machine. When
                                // the notifier has not run yet there is no device attached and
                                // nothing truthful to say, so nothing is sent.
                                if (pkt.uuid == 0x2AD2 && !last2AD2Notification.isEmpty())
                                    pending2AD2Greeting = true;
                            }
                            out.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
                            emit onCharacteristicNotificationSwitch(cc->uuid, notif);
                        } else
                            out.ResponseCode = DPKT_RESPCODE_CHARACTERISTIC_OPERATION_NOT_SUPPORTED;
                        break;
                    }
                }
                if (cfound)
                    break;
            }
            if (!cfound)
                out.ResponseCode = DPKT_RESPCODE_CHARACTERISTIC_NOT_FOUND;
        } else if (pkt.Identifier == DPKT_MSGID_UNKNOWN_0x07) {
            // Unknown message 0x07 - respond with success
            out.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
        }
    }
    return out;
}

bool DirconProcessor::sendCharacteristicNotification(quint16 uuid, const QByteArray &data) {
    DirconPacket pkt;
    QTcpSocket *socket;
    DirconProcessorClient *client;
    bool rv = true, rvs;
    pkt.additional_data = data;
    // Remember the real Indoor Bike Data frame so a client connecting later is greeted
    // with the machine as it actually is - see tcpNewConnection().
    if (uuid == 0x2AD2 && !data.isEmpty())
        last2AD2Notification = data;
    pkt.Identifier = DPKT_MSGID_UNSOLICITED_CHARACTERISTIC_NOTIFICATION;
    pkt.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
    pkt.uuid = uuid;
    for (QHash<QTcpSocket *, DirconProcessorClient *>::iterator i = clientsMap.begin(); i != clientsMap.end(); ++i) {
        client = i.value();
        if (!wahoo_rgt_dircon || client->char_notify.indexOf(uuid) >= 0) {
            socket = i.key();
            rvs = socket->write(pkt.encode(0)) < 0;
            if (rvs)
                rv = false;
            qDebug() << serverName << "sending to" << socket->peerAddress().toString() << ":" << socket->peerPort()
                     << " notification for uuid = " << QString(QStringLiteral("%1")).arg(uuid, 4, 16, QLatin1Char('0'))
                     << "rv=" << (!rvs) << data.toHex(' ');
        }
    }
    return rv;
}

void DirconProcessor::tcpDataAvailable() {
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    DirconProcessorClient *client = clientsMap.value(socket);
    QByteArray data = socket->readAll();
    qDebug() << "Data available for uuid " << serverName << ":" << data.toHex();
    if (client) {
        client->lastDataMs = QDateTime::currentMSecsSinceEpoch();
        int buflimit, rembuf;
        client->buffer.append(data);
        while (1) {
            DirconPacket pkt;
            buflimit = pkt.parse(client->buffer, client->seq);
            qDebug() << "Pkt for uuid" << serverName << "parsed rv=" << buflimit << " ->" << pkt;
            if (buflimit > 0) {
                rembuf = buflimit;
                if (pkt.isRequest)
                    client->seq = pkt.SequenceNumber;
                else if (pkt.Identifier != DPKT_MSGID_UNSOLICITED_CHARACTERISTIC_NOTIFICATION)
                    client->seq += 1;
            } else if (buflimit < DPKT_PARSE_ERROR) {
                rembuf = -buflimit - DPKT_PARSE_ERROR;
                qDebug() << "Unexpected packet" << client->buffer.mid(0, rembuf).toHex();
            } else
                rembuf = -1;
            if (rembuf >= 0)
                client->buffer = client->buffer.mid(rembuf);
            if (buflimit > 0) {
                DirconPacket resp = processPacket(client, pkt);
                qDebug() << "Sending resp for uuid" << serverName << ":" << resp;
                if (resp.Identifier != DPKT_MSGID_ERROR) {
                    QByteArray byteout = resp.encode(pkt.SequenceNumber);
                    if (byteout.size() && client && client->sock)
                        client->sock->write(byteout);
                }
                if (pending2AD2Greeting) {
                    pending2AD2Greeting = false;
                    if (client && client->sock) {
                        DirconPacket initPkt;
                        initPkt.isRequest = false;
                        initPkt.Identifier = DPKT_MSGID_UNSOLICITED_CHARACTERISTIC_NOTIFICATION;
                        initPkt.ResponseCode = DPKT_RESPCODE_SUCCESS_REQUEST;
                        initPkt.uuid = 0x2AD2;
                        initPkt.additional_data = last2AD2Notification;
                        client->sock->write(initPkt.encode(0));
                        client->sock->flush();
                        qDebug() << "Sent initial notification for 0x2AD2 to"
                                 << client->sock->peerAddress().toString()
                                 << last2AD2Notification.toHex(' ');
                    }
                }
            } else if (rembuf >= 0) {
                DirconPacket resp;
                resp.isRequest = false;
                resp.ResponseCode = DPKT_RESPCODE_UNEXPECTED_ERROR;
                resp.Identifier = pkt.Identifier;
                QByteArray byteout = resp.encode(pkt.SequenceNumber);
                if (byteout.size() && client && client->sock)
                    client->sock->write(byteout);
            } else
                break;
        }
    }
}
