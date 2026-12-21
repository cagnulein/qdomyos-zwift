#ifndef SCHWINN170PROTOCOL_H
#define SCHWINN170PROTOCOL_H

#include <cstddef>
#include <cstdint>

namespace Schwinn170Protocol {
constexpr int workoutTimeoutMs = 2500;

inline uint16_t le16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

inline bool validLevel(uint8_t level) { return level >= 1 && level <= 25; }

struct Workout {
    uint32_t cranks256 = 0;
    uint16_t clock = 0;
    uint8_t level = 0;
};

inline bool decodeWorkout(const uint8_t *p, std::size_t n, Workout &out) {
    if (n != 17 || p[0] != 0x11 || p[1] != 0x20 || p[2] != 0)
        return false;
    out.cranks256 = (static_cast<uint32_t>(le16(p + 4)) << 8) | p[3];
    out.clock = le16(p + 8);
    out.level = p[16];
    return true;
}

inline bool decodeFallbackLevel(const uint8_t *p, std::size_t n, uint8_t &level) {
    if (n != 20 || p[15] != 0x5a || !validLevel(p[18]))
        return false;
    level = p[18];
    return true;
}

struct Motion {
    double speedKph = 0;
    double watts = 0;
};

inline bool decodeMotion(const uint8_t *p, std::size_t n, Motion &out) {
    if (n != 14 || p[2] != 0x61 || p[5] != 0x60)
        return false;
    out.speedKph = le16(p + 3) * (1.609344 / 100.0);
    out.watts = le16(p + 6) / 100.0;
    return true;
}

// A negative age means no workout notification since start/reset. The console
// can keep transmitting the last nonzero motion sample while paused.
inline bool workoutActive(int64_t workoutAgeMs) {
    return workoutAgeMs >= 0 && workoutAgeMs < workoutTimeoutMs;
}

inline Motion effectiveMotion(const Motion &raw, bool active) {
    return active ? raw : Motion{};
}

// Never integrate across a pause, or across a long gap in motion packets.
inline int64_t motionIntegrationMs(bool active, int64_t elapsedMs) {
    return active && elapsedMs > 0 && elapsedMs <= workoutTimeoutMs ? elapsedMs : 0;
}

// The crank count is 16.8 fixed point; the bike's clock wraps every 64 s.
// Reject duplicates, resets and implausible deltas; the caller resets after
// a host-side notification gap so a long pause cannot alias the 16-bit clock.
class CadenceTracker {
public:
    void reset() { initialized = false; }
    bool update(const Workout &current, double &rpm, uint16_t &wholeRevolutions) {
        wholeRevolutions = 0;
        if (!initialized) {
            previous = current;
            initialized = true;
            return false;
        }
        const uint32_t delta = (current.cranks256 - previous.cranks256) & 0x00ffffffu;
        const uint16_t ticks = static_cast<uint16_t>(current.clock - previous.clock);
        const uint16_t whole = static_cast<uint16_t>((current.cranks256 >> 8) - (previous.cranks256 >> 8));
        if (delta == 0 && ticks == 0)
            return false; // identical notification
        previous = current;
        if (!ticks || ticks > (workoutTimeoutMs * 1024 / 1000) || !delta)
            return false;
        const double candidate = (delta / 256.0) * 60.0 * 1024.0 / ticks;
        if (candidate >= 255.0)
            return false;
        rpm = candidate;
        wholeRevolutions = whole;
        return true;
    }
private:
    Workout previous;
    bool initialized = false;
};
} // namespace Schwinn170Protocol

#endif
