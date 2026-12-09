#ifndef REALAXIOMPROTOCOL_H
#define REALAXIOMPROTOCOL_H

#include <array>
#include <cstdint>

namespace RealAxiomProtocol {
constexpr int frameSize = 10;
constexpr int minimumLevel = 1;
constexpr int maximumTestedLevel = 5;

inline double speedKph(uint16_t period) {
    // Scale derived by matching the USB period to the My E-Training display.
    return period == 0 || period == 0xffff ? 0.0 : 17150.0 / period;
}

inline double cadenceRpm(uint16_t period) {
    return period == 0 || period == 0xffff ? 0.0 : 60000.0 / period;
}

inline std::array<char, 6> levelCommand(int level) {
    if (level < minimumLevel)
        level = minimumLevel;
    if (level > maximumTestedLevel)
        level = maximumTestedLevel;

    return {char(0xf0), char(0x01), char((level - 1) * 0x11), 0, 0, char(0xf7)};
}
}

#endif
