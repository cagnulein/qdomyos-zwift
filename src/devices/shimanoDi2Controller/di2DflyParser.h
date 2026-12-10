#ifndef DI2DFLYPARSER_H
#define DI2DFLYPARSER_H

// Qt-free decoder for the Shimano Di2 D-FLY channel characteristic (0x2AC2), so it can be unit tested.
//
// Packet: [counter][ch1][ch2][ch3][ch4]
//   high nibble 0xF      -> channel idle / not pressed
//   bit 0x10             -> short press
//   bit 0x20             -> long press
//   bit 0x40             -> quick follow-up press (counts as one press)
//   none of the above    -> released
// The low nibble changes with every event, so any change of value is a new event.
// After a long press the Di2 keeps sending short-press codes until the button is released;
// those are not new presses.

#include <cstddef>
#include <cstdint>
#include <vector>

class Di2DflyParser {
  public:
    static const int CHANNELS = 4;
    static const uint8_t FIRST_REPORT = 0x20; // counter of the first report after connecting
    static const uint8_t IDLE = 0xF0;

    void reset() {
        initialised = false;
        for (int i = 0; i < CHANNELS; i++) {
            lastValue[i] = IDLE;
            holding[i] = false;
        }
    }

    // Returns the 0-based channels that were pressed by this packet.
    std::vector<int> process(const uint8_t *data, size_t len) {
        std::vector<int> pressed;
        if (len < 2)
            return pressed;

        const uint8_t counter = data[0];
        const int count = (int)(len - 1) < CHANNELS ? (int)(len - 1) : CHANNELS;

        if (!initialised) {
            initialised = true;
            if (counter != FIRST_REPORT) {
                // Not the first report of this link: it only tells us where the channels are.
                for (int i = 0; i < count; i++)
                    lastValue[i] = data[i + 1];
                return pressed;
            }
            // The first report of a link already carries a press: compare against idle.
        }

        for (int i = 0; i < count; i++) {
            const uint8_t v = data[i + 1];
            if (v == lastValue[i])
                continue;
            lastValue[i] = v;

            if ((v >> 4) == (IDLE >> 4)) {
                holding[i] = false;
            } else if (v & 0x10) {
                if (!holding[i])
                    pressed.push_back(i);
            } else if (v & 0x20) {
                holding[i] = true;
                pressed.push_back(i);
            } else if (v & 0x40) {
                pressed.push_back(i);
            } else {
                holding[i] = false;
            }
        }
        return pressed;
    }

  private:
    bool initialised = false;
    uint8_t lastValue[CHANNELS] = {IDLE, IDLE, IDLE, IDLE};
    bool holding[CHANNELS] = {false, false, false, false};
};

#endif // DI2DFLYPARSER_H
