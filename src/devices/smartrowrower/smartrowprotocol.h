#ifndef SMARTROWPROTOCOL_H
#define SMARTROWPROTOCOL_H

#include <QByteArray>
#include <QTime>
#include <cstdlib>

namespace SmartRowProtocol {
inline bool isRecord(char type) {
    switch (type) {
    case 'a': case 'b': case 'c': case 'd': case 'e': case 'f':
    case 'x': case 'y': case 'z':
        return true;
    default:
        return false;
    }
}

inline bool checksumOk(const QByteArray &raw) {
    if (raw.size() != 17)
        return false;
    int sum = 0;
    for (int i = 0; i < 14; ++i)
        sum += static_cast<unsigned char>(raw.at(i));
    bool ok = false;
    const int expected = raw.mid(14, 2).toInt(&ok, 16);
    return ok && expected == (sum & 0xff);
}

// V3.10 evidence is not a guarantee about older pulley checksums.
inline bool accepts(const QByteArray &raw, bool v3) {
    return raw.size() == 17 &&
           (!v3 || !isRecord(raw.at(0)) || checksumOk(raw));
}

inline QByteArray decode(const QByteArray &raw, bool v3) {
    if (!v3 || raw.size() != 17 || !isRecord(raw.at(0)))
        return raw;
    QByteArray decoded = raw;
    for (int i = 1; i <= 5; ++i)
        decoded[i] = static_cast<char>((static_cast<unsigned char>(raw.at(i)) & 0x0f) | 0x30);
    return decoded;
}

inline QTime elapsed(const QByteArray &packet, bool v3) {
    if (packet.size() != 17)
        return QTime();
    if (!v3)
        return QTime(atoi(packet.mid(6, 2).constData()), atoi(packet.mid(8, 2).constData()),
                     atoi(packet.mid(10, 2).constData()));
    bool minutesOk = false, secondsOk = false;
    const int minutes = packet.mid(6, 3).toInt(&minutesOk);
    const int seconds = packet.mid(9, 2).toInt(&secondsOk);
    if (!minutesOk || !secondsOk || minutes < 0 || seconds < 0 || seconds >= 60)
        return QTime();
    return QTime(0, 0).addSecs(minutes * 60 + seconds);
}

// The pulley repeats stale c/d/e frames after f announces stop.
// Only a subsequent running f record or a new connection clears the latch.
class StopState {
public:
    void reset() { stopped = false; }
    void observe(const QByteArray &packet, bool v3) {
        if (v3 && packet.size() == 17 && packet.at(0) == 'f')
            stopped = packet.at(11) == '!';
    }
    bool suppressesMetrics() const { return stopped; }
private:
    bool stopped = false;
};
}
#endif
