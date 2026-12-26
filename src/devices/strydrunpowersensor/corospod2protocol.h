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
        if (state == State::Running && feedback != 0)
            lastRunningFeedback = feedback;
        return true;
    }

    void clearFeedback() { feedback = 0; }
    void reset() { *this = CorosPod2Protocol(); }

    // The watch remains in mode 4 until an activity starts. Preserve the
    // previously validated minimum of ten pre-init frames even on a quick start.
    // The transport supplies the actual treadmill motion state.
    Command nextCommand(bool running) {
        Command command;
        if (state == State::Bootstrap) {
            // Keep the previously hardware-validated public bootstrap. The
            // watch's B3 payload differs and its fields remain unverified.
            command.bytes = {{0xb3, 0x00, 0x3d, 0xfa, 0x59, 0x18, 0x00, 0x00,
                              0x7d, 0xf7, 0x4c, 0x6e, 0x50, 0xff, 0xde, 0x3e, 0xba, 0x1e, 0x08}};
            command.length = 19;
            state = State::Idle;
        } else {
            uint8_t mode = 4;
            unsigned value = 506; // constant feedback observed in watch idle frames
            uint8_t marker = 0;
            switch (state) {
            case State::Idle:
                if (running && idleFrames >= 10) {
                    mode = 0;
                    value = 0;
                    marker = 1;
                    feedback = 0;
                    lastRunningFeedback = 0;
                    stoppedSamples = 0;
                    state = State::Running;
                } else if (idleFrames < 10) {
                    ++idleFrames;
                }
                break;
            case State::Running:
                // Ignore isolated zero-speed samples from the treadmill.
                stoppedSamples = running ? 0 : stoppedSamples + 1;
                if (stoppedSamples >= 3) {
                    mode = 1;
                    value = lastRunningFeedback;
                    finishFrames = 0;
                    state = State::Finishing;
                } else {
                    mode = 2;
                    value = feedback;
                }
                break;
            case State::Finishing:
                value = lastRunningFeedback;
                if (finishFrames < 5) {
                    mode = 5;
                    ++finishFrames;
                } else {
                    mode = 3;
                    marker = 1;
                    // The watch disconnects after mode 3. Returning to idle
                    // on the existing connection is experimental.
                    state = State::Idle;
                    idleFrames = 0;
                    feedback = 0;
                }
                break;
            case State::Bootstrap:
                break;
            }
            command.bytes = {{0xb2, 0x00, 0xae, 0x44, 0xaf, mode,
                              uint8_t(value), uint8_t(value >> 8), 1, 0,
                              sequence++, marker}};
            command.length = 12;
        }
        command.bytes[1] = checksum(command.bytes.data(), command.length);
        return command;
    }

private:
    enum class State { Bootstrap, Idle, Running, Finishing };
    State state = State::Bootstrap;
    unsigned idleFrames = 0;
    unsigned stoppedSamples = 0;
    unsigned finishFrames = 0;
    uint8_t sequence = 0xc1;
    unsigned feedback = 0;
    unsigned lastRunningFeedback = 0;
};

#endif // COROSPOD2PROTOCOL_H
