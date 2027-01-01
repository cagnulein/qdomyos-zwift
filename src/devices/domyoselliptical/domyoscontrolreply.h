#ifndef DOMYOSCONTROLREPLY_H
#define DOMYOSCONTROLREPLY_H

#include <cmath>
#include <cstdint>

namespace DomyosControl {
inline int directLevel(double requested) {
    return requested >= 15 ? 15 : requested > 1 ? static_cast<int>(std::round(requested)) : 1;
}

inline bool allowPeriodicWrite(bool busy, bool empty) {
    return !busy && empty;
}

// Only the final fragment of a motor command expects a protocol reply.
// A transport write callback or an unsolicited F0 BC status is not that reply.
struct Reply {
    uint8_t opcode;
    uint8_t target;

    Reply(uint8_t opcode = 0, uint8_t target = 0) : opcode(opcode), target(target) {}

    bool matches(const char *data, int size) const {
        if (!opcode)
            return size != 20; // original init/display and legacy notification policy
        const auto *bytes = reinterpret_cast<const uint8_t *>(data);
        if (size != (opcode == 0xf3 ? 4 : 23) || bytes[0] != 0xf0 || bytes[1] != opcode ||
            bytes[opcode == 0xf3 ? 2 : 10] != target)
            return false;
        uint8_t checksum = 0;
        for (int i = 0; i < size - 1; ++i)
            checksum += bytes[i];
        return bytes[size - 1] == checksum;
    }
};
} // namespace DomyosControl
#endif
