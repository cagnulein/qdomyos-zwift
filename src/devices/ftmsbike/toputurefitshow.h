#ifndef TOPUTUREFITSHOW_H
#define TOPUTUREFITSHOW_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

// Toputure TEB5/TBE5 FitShow FFF0 protocol. Captured with Kinomap, Dec 2026.
// Keep the encoder and transport scheduling independent of the Qt BLE objects.
namespace ToputureFitShow {
struct Frame {
    std::array<uint8_t, 7> bytes{};
    std::size_t size = 0;
};

inline int clampLevel(int level) { return std::max(1, std::min(32, level)); }

inline Frame resistanceCommand(int level, uint8_t inclination = 0) {
    Frame result;
    const auto r = static_cast<uint8_t>(clampLevel(level));
    result.bytes = {{0x02, 0x44, 0x05, r, inclination,
                     static_cast<uint8_t>(0x44 ^ 0x05 ^ r ^ inclination), 0x03}};
    result.size = 7;
    return result;
}

inline Frame pollCommand(bool status) {
    Frame result;
    if (status) {
        result.bytes = {{0x02, 0x42, 0x42, 0x03, 0, 0, 0}};
        result.size = 4;
    } else {
        result.bytes = {{0x02, 0x43, 0x01, 0x42, 0x03, 0, 0}};
        result.size = 5;
    }
    return result;
}

inline bool validFrame(const uint8_t *data, std::size_t size) {
    if (!data || size < 4 || data[0] != 0x02 || data[size - 1] != 0x03)
        return false;
    uint8_t checksum = 0;
    for (std::size_t i = 1; i < size - 2; ++i)
        checksum ^= data[i];
    return checksum == data[size - 2];
}

struct Status {
    uint16_t speedHundredths = 0;
    uint8_t resistance = 0;
    uint8_t cadence = 0;
    uint16_t powerTenths = 0;
};

inline uint16_t le16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

inline bool parseStatus(const uint8_t *data, std::size_t size, Status &status) {
    if (size != 15 || !validFrame(data, size) ||
        data[1] != 0x42 || data[2] != 0x02 || data[5] < 1 || data[5] > 32)
        return false;
    status.speedHundredths = le16(data + 3);
    status.resistance = data[5];
    status.cadence = data[6];
    status.powerTenths = le16(data + 9);
    return true;
}

inline bool isResistanceAck(const uint8_t *data, std::size_t size) {
    return size == 5 && validFrame(data, size) && data[1] == 0x44 && data[2] == 0x05;
}

// One in-flight motor command. ACK alone is not evidence that the physical
// level changed: require both ACK and matching status. Polling remains active
// during the wait. No blind retries; a different user/app target can recover.
class Control {
public:
    bool fresh(int64_t now) const { return lastStatus >= 0 && now - lastStatus <= 2500; }
    int observedLevel() const { return observed; }
    int failedLevel() const { return failed; }
    int inFlightLevel() const { return inFlight; }

    void reset() { *this = Control{}; }
    void cancel() {
        pending = 0;
        inFlight = 0;
        acknowledged = false;
        failed = 0;
    }
    void observe(int level, int64_t now) {
        if (level < 1 || level > 32)
            return;
        observed = level;
        lastStatus = now;
        if (failed == level)
            failed = 0;
        completeIfConfirmed();
    }
    void ack() {
        if (inFlight) {
            acknowledged = true;
            completeIfConfirmed();
        }
    }
    bool request(int level, int64_t now) {
        if (!fresh(now))
            return false;
        level = clampLevel(level);
        if (failed && failed != level)
            failed = 0;
        pending = level;
        return true;
    }

    Frame tick(int64_t now, bool automatic) {
        if (!automatic)
            cancel();
        if (!fresh(now)) {
            pending = 0;
            inFlight = 0;
            acknowledged = false;
        }
        if (inFlight && now - sentAt >= 2000) {
            failed = inFlight;
            inFlight = 0;
            acknowledged = false;
        }
        if (now < nextWrite)
            return {};
        nextWrite = now + 250;
        if (automatic && fresh(now) && !inFlight && pending) {
            const int target = pending;
            pending = 0;
            if (target != observed && target != failed) {
                inFlight = target;
                sentAt = now;
                acknowledged = false;
                return resistanceCommand(target);
            }
        }
        const auto result = pollCommand(nextStatus);
        nextStatus = !nextStatus;
        return result;
    }

private:
    void completeIfConfirmed() {
        if (inFlight && acknowledged && observed == inFlight) {
            inFlight = 0;
            acknowledged = false;
        }
    }
    int observed = 0;
    int pending = 0;
    int inFlight = 0;
    int failed = 0;
    int64_t lastStatus = -1;
    int64_t sentAt = 0;
    int64_t nextWrite = 0;
    bool acknowledged = false;
    bool nextStatus = true;
};
} // namespace ToputureFitShow

#endif // TOPUTUREFITSHOW_H
