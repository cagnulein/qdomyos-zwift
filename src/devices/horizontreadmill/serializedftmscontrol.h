#ifndef SERIALIZEDFTMSCONTROL_H
#define SERIALIZEDFTMSCONTROL_H

#include <cmath>
#include <cstdint>

// One FTMS procedure at a time. A successful GATT write is not a Control Point
// indication. Never resume the belt as a side effect of a target adjustment.
class SerializedFtmsControl {
  public:
    struct Frame {
        uint8_t bytes[3];
        int size;
    };
    void reset() { *this = SerializedFtmsControl(); }
    void clearTargets() { speed = incline = -1; }

    void telemetry(double kmh, int64_t now) {
        if (kmh <= 0 && moving)
            stopped();
        moving = kmh > 0;
        sampleAt = now;
        if (!moving)
            stopping = false;
    }

    void stopped() {
        speed = incline = -1;
        start = controlled = moving = false;
        sampleAt = -1;
        stopping = true;
    }

    // Reject unsupported targets rather than silently increasing them. Speed
    // uses 0.01 km/h on the wire, inclination uses 0.1 percentage points.
    static int encode(double value, int scale, int minimum, int maximum) {
        const double raw = value * scale;
        if (!std::isfinite(raw) || raw < minimum - 0.001 || raw > maximum + 0.001)
            return -1;
        const int units = int(std::round(raw / 10.0)) * 10;
        return std::abs(raw - units) <= 0.001 ? units : -1;
    }

    Frame poll(int64_t now, double kmh, double grade, bool explicitStart, bool stop, bool pause) {
        // Stop is never held behind a missing indication. Discard all movement
        // and require fresh stopped telemetry before accepting another start.
        if (stop) {
            stopped();
            return send(0x08, pause ? 2 : 1, 2, now);
        }
        if (expired(now) || fault)
            return {};
        if (stopping || sampleAt < 0 || now - sampleAt > 2500 || now < sampleAt) {
            speed = incline = -1;
            start = false;
            return {};
        }
        if (explicitStart && !moving && pending != 0x07)
            start = true;
        if (moving) {
            start = false;
            if (kmh != -1)
                speed = encode(kmh, 100, 50, 2000);
            if (grade != -100)
                incline = encode(grade, 10, 0, 120);
        }
        if (pending >= 0 || (!start && speed < 0 && incline < 0))
            return {};
        if (!controlled)
            return send(0x00, 0, 1, now);
        if (start) {
            start = false;
            return send(0x07, 0, 1, now);
        }
        if (speed >= 0) {
            const int target = speed;
            speed = -1;
            return send(0x02, target, 3, now);
        }
        const int target = incline;
        incline = -1;
        return send(0x03, target, 3, now);
    }

    bool response(const uint8_t *data, int size, int64_t now) {
        if (expired(now) || pending < 0 || size != 3 || data[0] != 0x80 || data[1] != pending)
            return false;
        pending = -1;
        if (data[2] != 1) {
            controlled = start = false;
            speed = incline = -1;
        } else if (data[1] == 0 && !stopping) {
            controlled = true;
        }
        return true;
    }

    bool failed() const { return fault; }

  private:
    int pending = -1, speed = -1, incline = -1;
    int64_t sentAt = 0, sampleAt = -1;
    bool controlled = false, moving = false, stopping = false, start = false, fault = false;

    bool expired(int64_t now) {
        if (pending < 0 || (now >= sentAt && now - sentAt < 2000))
            return false;
        // A late reply cannot be distinguished from a new reply with the
        // same opcode. Do not retry or release stale targets on this link.
        pending = -1;
        stopped();
        fault = true;
        return true;
    }

    Frame send(uint8_t op, int value, int length, int64_t now) {
        pending = op;
        sentAt = now;
        return {{op, uint8_t(value), uint8_t(value >> 8)}, length};
    }
};
#endif
