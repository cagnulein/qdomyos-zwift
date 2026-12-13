#ifndef COROSPOD2PROTOCOL_H
#define COROSPOD2PROTOCOL_H

#include <array>
#include <cstddef>
#include <cstdint>

// Experimental COROS POD 2 wire protocol, issue #6270.
// Keep transport and metric policy in strydrunpowersensor; this class is pure C++
// so that packet decoding and the command sequence can be tested without BLE.
class CorosPod2Protocol {
public:
    struct Command {
        std::array<uint8_t, 19> bytes{};
        std::size_t length = 0;
    };

    static uint8_t checksum(const uint8_t *data, std::size_t size) {
        uint8_t sum = 0;
        for (std::size_t i = 2; i < size; ++i)
            sum = static_cast<uint8_t>(sum + data[i]);
        return sum;
    }

    bool decodeCadence(const uint8_t *data, std::size_t size, double &cadence) {
        if (!data || size != 20 || data[0] != 0xda || data[1] != checksum(data, size))
            return false;
        const unsigned raw = unsigned(data[7]) | (unsigned(data[8]) << 8);
        if (raw > 255u * 16u)
            return false;
        cadence = raw / 16.0;
        // The watch sends approximately byte 6 * 2.56 back in B2.
        // This is a protocol feedback hypothesis, NOT a calibrated speed metric.
        feedback = cadence > 0 ? (unsigned(data[6]) * 256u / 100u) : 0;
        return true;
    }

    void clearFeedback() { feedback = 0; }
    void reset() { *this = CorosPod2Protocol(); }

    Command nextCommand() {
        Command command;
        if (stage == 0) {
            // Bootstrap from the working script publicly posted in #6270.
            // The meaning of the handshake fields is not yet known.
            command.bytes = {{0xb3, 0x00, 0x3d, 0xfa, 0x59, 0x18, 0x00, 0x00,
                              0x7d, 0xf7, 0x4c, 0x6e, 0x50, 0xff, 0xde, 0x3e, 0xba, 0x1e, 0x08}};
            command.length = 19;
            ++stage;
        } else {
            // The captured watch sends ten pre-init frames, then starts the
            // session and sends a periodic mode-2 command with feedback.
            const uint8_t mode = stage <= 10 ? 4 : (stage == 11 ? 0 : 2);
            const unsigned value = mode == 2 ? feedback : 0;
            command.bytes = {{0xb2, 0x00, 0xae, 0x44, 0xaf, mode,
                              uint8_t(value), uint8_t(value >> 8), 0, 0,
                              sequence++, uint8_t(stage == 11 ? 1 : 0)}};
            command.length = 12;
            if (stage <= 11)
                ++stage;
        }
        command.bytes[1] = checksum(command.bytes.data(), command.length);
        return command;
    }

private:
    unsigned stage = 0;
    uint8_t sequence = 0xc1;
    unsigned feedback = 0;
};

#endif // COROSPOD2PROTOCOL_H
