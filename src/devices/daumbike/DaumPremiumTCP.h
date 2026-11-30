// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef DAUMPREMIUMTCP_H
#define DAUMPREMIUMTCP_H

#include <QDebug>
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QTcpSocket>
#include <QThread>
#include <QUrl>
#include <cmath>
#include <cstdint>

// Daum Premium/Medical ASCII protocol (SP-KOMM-PM1).
// Unlike Classic, the TCP transport uses SOH/ETB and decimal checksums.
// The socket belongs exclusively to this worker thread.
class DaumPremiumTCP : public QThread {
public:
    explicit DaumPremiumTCP(QObject *parent, const QString &endpoint)
        : QThread(parent), url(endpoint) {}
    ~DaumPremiumTCP() override { stop(); }

    void stop() { requestInterruption(); wait(); }

    static QByteArray checksum(const QByteArray &body) {
        unsigned sum = 0;
        for (char c : body) sum += static_cast<unsigned char>(c);
        return QByteArray::number(sum % 100).rightJustified(2, '0');
    }
    static QByteArray frame(const QByteArray &body) {
        return QByteArray(1, char(1)) + body + checksum(body) + char(0x17);
    }

    bool connected() {
        QMutexLocker lock(&mutex);
        return valid;
    }
    void setPower(double watts) {
        if (!std::isfinite(watts)) return;
        QMutexLocker lock(&mutex);
        if (!valid) return;
        const int requested = qBound(25, qRound(watts), 600);
        if (requested != target) {
            target = requested;
            pending = true;
        }
    }
    void getTelemetry(double &power, double &heartRate, double &cadence, double &speed,
                      double &distance, uint8_t &gear, int &status) {
        QMutexLocker lock(&mutex);
        power = data.power; heartRate = data.hr; cadence = data.rpm;
        speed = data.speed; distance = data.distance;
        gear = data.gear; status = valid ? 1 : 0;
    }

private:
    struct Telemetry {
        double power = 0, hr = 0, rpm = 0, speed = 0, distance = 0;
        uint8_t gear = 0;
    };
    QUrl url;
    QMutex mutex;
    Telemetry data;
    bool valid = false, pending = false;
    int target = -1;
    QByteArray buffer;

    void clearSession() {
        QMutexLocker lock(&mutex);
        valid = false; pending = false; target = -1;
        data.power = data.hr = data.rpm = data.speed = 0;
        data.gear = 0;
    }
    bool send(QTcpSocket &socket, const QByteArray &bytes) {
        if (socket.write(bytes) != bytes.size()) return false;
        while (socket.bytesToWrite() && !isInterruptionRequested())
            if (!socket.waitForBytesWritten(250)) return false;
        return !isInterruptionRequested();
    }
    // A reply may be split across TCP segments or coalesced with ACK.
    bool exchange(QTcpSocket &socket, const QByteArray &body, QByteArray &reply) {
        const QByteArray header = body.left(3);
        qDebug() << "Daum Premium TX" << body;
        if (!send(socket, frame(body))) return false;
        QElapsedTimer timer;
        timer.start();
        bool acknowledged = false;
        int retries = 0;
        while (!isInterruptionRequested() && timer.elapsed() < 11000 &&
               socket.state() == QAbstractSocket::ConnectedState) {
            buffer += socket.readAll();
            if (buffer.size() > 4096) { buffer.clear(); return false; }
            while (!buffer.isEmpty()) {
                const char first = buffer.at(0);
                if (first == char(6)) { acknowledged = true; buffer.remove(0, 1); continue; }
                if (first == char(0x15)) {
                    buffer.remove(0, 1);
                    acknowledged = false;
                    if (++retries > 2 || !send(socket, frame(body))) return false;
                    continue;
                }
                if (first != char(1)) { buffer.remove(0, 1); continue; }
                const int end = buffer.indexOf(char(0x17), 1);
                if (end < 0) break;
                const QByteArray packet = buffer.mid(1, end - 1);
                buffer.remove(0, end + 1);
                const QByteArray payload = packet.left(packet.size() - 2);
                if (packet.size() < 5 || checksum(payload) != packet.right(2)) {
                    if (!send(socket, QByteArray(1, char(0x15)))) return false;
                    continue;
                }
                if (!send(socket, QByteArray(1, char(6)))) return false;
                if (!acknowledged || payload.left(3) != header) continue;
                reply = payload.mid(3);
                qDebug() << "Daum Premium RX" << header << reply;
                return true;
            }
            socket.waitForReadyRead(200);
        }
        qDebug() << "Daum Premium timeout" << header << "ack" << acknowledged;
        return false;
    }
    static bool number(const QByteArray &value, double &out) {
        bool ok = false;
        out = value.trimmed().toDouble(&ok);
        return ok && std::isfinite(out);
    }
    bool poll(QTcpSocket &socket, bool &extended, Telemetry &t) {
        QByteArray reply;
        if (extended) {
            if (exchange(socket, "X70", reply)) {
                const auto f = reply.split(char(0x1d));
                if (f.size() >= 7 && number(f[1], t.hr) && number(f[2], t.speed) &&
                    number(f[4], t.distance) && number(f[5], t.rpm) && number(f[6], t.power)) {
                    if (f.size() >= 11) {
                        bool ok = false;
                        const int gear = f[10].toInt(&ok) - 1;
                        if (ok && gear >= 1 && gear <= 28) t.gear = static_cast<uint8_t>(gear);
                    }
                    t.speed *= 3.6;
                    return true;
                }
            }
            extended = false;
            qDebug() << "Daum Premium falling back to basic telemetry";
        }
        if (!exchange(socket, "X00", reply)) return false;
        const auto f = reply.split(char(0x1d));
        if (f.size() < 5 || !number(f[1], t.hr) || !number(f[2], t.speed) ||
            !number(f[4], t.distance)) return false;
        t.speed *= 3.6;
        return exchange(socket, "S21", reply) && number(reply, t.rpm) &&
               exchange(socket, "S23", reply) && number(reply, t.power);
    }
    void pauseWorker(int ms) {
        for (int i = 0; i < ms && !isInterruptionRequested(); i += 100) msleep(100);
    }
    void run() override {
        if (!url.isValid() || url.host().isEmpty() || url.port(51955) < 1 ||
            url.port(51955) > 65535) {
            qWarning() << "Invalid Daum Premium TCP endpoint" << url;
            return;
        }
        while (!isInterruptionRequested()) {
            clearSession();
            buffer.clear();
            QTcpSocket socket;
            socket.connectToHost(url.host(), static_cast<quint16>(url.port(51955)));
            QElapsedTimer connectTimer;
            connectTimer.start();
            while (!isInterruptionRequested() && connectTimer.elapsed() < 3000 &&
                   socket.state() != QAbstractSocket::ConnectedState &&
                   socket.state() != QAbstractSocket::UnconnectedState)
                socket.waitForConnected(200);
            QByteArray reply;
            bool extended = true, loadEnabled = false;
            if (socket.state() == QAbstractSocket::ConnectedState &&
                exchange(socket, "Y00", reply) && reply.trimmed() == "2" &&
                exchange(socket, "V00", reply)) {
                while (!isInterruptionRequested()) {
                    Telemetry t;
                    if (!poll(socket, extended, t)) break;
                    if (t.rpm <= 0) t.power = t.speed = 0;
                    int writeTarget = -1;
                    {
                        QMutexLocker lock(&mutex);
                        data = t;
                        valid = true;
                        if (pending) { writeTarget = target; pending = false; }
                    }
                    if (writeTarget >= 0) {
                        if (!loadEnabled) {
                            if (!exchange(socket, "S201", reply) || reply.trimmed() != "1") break;
                            loadEnabled = true;
                        }
                        if (!exchange(socket, "S23" + QByteArray::number(static_cast<double>(writeTarget), 'f', 2), reply)) break;
                    }
                    pauseWorker(1000);
                }
            }
            clearSession();
            socket.abort();
            pauseWorker(2000);
        }
        clearSession();
    }
};
#endif
