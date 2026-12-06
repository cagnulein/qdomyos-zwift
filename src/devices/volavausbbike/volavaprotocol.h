#pragma once
#include <QByteArray>
#include <QList>
#include <QtGlobal>

namespace VolavaUSB {
struct Packet {
    int counter = 0;
    int revolutions = 0;
    int adc = 0;
    int cadence = 0;
};

inline bool decode(const QByteArray &frame, Packet &packet) {
    if (frame.size() != 13)
        return false;
    int checksum = 0;
    for (int i = 0; i < frame.size(); ++i) {
        if (frame.at(i) < '0' || frame.at(i) > '9')
            return false;
        if (i < 11)
            checksum += frame.at(i);
    }
    if (checksum % 100 != frame.mid(11, 2).toInt())
        return false;
    packet.counter = frame.left(1).toInt();
    packet.revolutions = frame.mid(1, 3).toInt();
    packet.adc = frame.mid(4, 4).toInt();
    packet.cadence = frame.mid(8, 3).toInt();
    return true;
}

class Parser {
public:
    QList<Packet> feed(const QByteArray &chunk) {
        QList<Packet> result;
        for (char c : chunk) {
            if (c == '$') {
                Packet p;
                if (decode(buffer, p))
                    result.append(p);
                buffer.clear();
            } else if (c >= '0' && c <= '9') {
                buffer.append(c);
                if (buffer.size() > 13)
                    buffer.remove(0, buffer.size() - 13);
            } else {
                buffer.clear();
            }
        }
        return result;
    }
private:
    QByteArray buffer;
};

class ResistanceFilter {
public:
    int add(int adc) {
        samples.append(adc);
        sum += adc;
        if (samples.size() > 8)
            sum -= samples.takeFirst();
        const double mean = double(sum) / samples.size();
        // Updated live measurements: min resistance 1820-1920, max 563-580.
        return qBound(0, qRound((1820.0 - mean) * 100.0 / (1820.0 - 580.0)), 100);
    }
    void reset() { samples.clear(); sum = 0; }
private:
    QList<int> samples;
    int sum = 0;
};
}
