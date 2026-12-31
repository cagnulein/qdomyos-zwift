#ifndef ECHELONSTRIDETELEMETRY_H
#define ECHELONSTRIDETELEMETRY_H

#include <cstddef>
#include <cstdint>

namespace echelonstridetelemetry {

// Stride 40 Sport reports speed in D3 (thousandths of a device speed unit).
// Its D1 status frame does not contain speed at the legacy Stride 4 offset.
// Leave the previous speed untouched unless a valid D3 frame arrives,
// including a genuine D3 zero when the treadmill stops.
inline bool decodeStride40SportSpeed(const std::uint8_t *packet, std::size_t size, double &speed) {
    if (size != 6 || packet[0] != 0xf0 || packet[1] != 0xd3 || packet[2] != 0x02)
        return false;

    std::uint8_t checksum = 0;
    for (std::size_t i = 0; i < size - 1; ++i)
        checksum = static_cast<std::uint8_t>(checksum + packet[i]);
    if (checksum != packet[5])
        return false;

    const auto raw = (static_cast<std::uint16_t>(packet[3]) << 8) | packet[4];
    speed = raw / 1000.0;
    return true;
}

} // namespace echelonstridetelemetry

#endif // ECHELONSTRIDETELEMETRY_H
