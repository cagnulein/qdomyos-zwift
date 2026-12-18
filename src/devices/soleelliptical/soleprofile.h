#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace SoleProfile {

// The profile encodes weight as a 16-bit big-endian value in pounds.
// E55-style consoles use height in inches; retain the legacy height byte
// for the other Sole elliptical initialization sequence.
inline std::array<uint8_t, 9> makePacket(bool e55, bool female, double age,
                                         double weightKg, double heightCm) {
    auto bounded = [](double value, double maximum) -> unsigned {
        if (!std::isfinite(value))
            return 0;
        return static_cast<unsigned>(std::lround(std::max(0.0, std::min(value, maximum))));
    };
    const unsigned weight = bounded(weightKg * 2.20462, 65535);
    const unsigned height = bounded(heightCm / 2.54, 255);
    return {{0x5b, 0x06, 0x07, static_cast<uint8_t>(e55 && female ? 0x02 : 0x01),
             static_cast<uint8_t>(bounded(age, 255)), static_cast<uint8_t>(weight >> 8),
             static_cast<uint8_t>(weight & 0xff), static_cast<uint8_t>(e55 ? height : 0xaa), 0x5d}};
}
}
