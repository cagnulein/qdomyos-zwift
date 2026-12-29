#ifndef FITSHOWADVERTISEMENT_H
#define FITSHOWADVERTISEMENT_H

#include <QByteArray>
#include <cstdint>

// FitShow BLE modules (FS- names on treadmills, bikes and rowers alike) put the machine type in their
// advertisement, in the manufacturer data; the FitShow app reads it to tell them apart. The company id is the
// module maker's factory code, followed by 10 bytes: the high nibble of byte 1 is the type, byte 9 is the XOR of
// both company id bytes and bytes 0..7. Company id 0x90CB uses another layout and is not read here.
constexpr int FITSHOW_TYPE_UNKNOWN = -1;
constexpr int FITSHOW_TYPE_TREADMILL = 0;
constexpr int FITSHOW_TYPE_INDOOR_BIKE = 2;
constexpr int FITSHOW_TYPE_ROWER = 3;
constexpr int FITSHOW_TYPE_BIKE = 4;

// The type from one manufacturer data entry, FITSHOW_TYPE_UNKNOWN if it is not a FitShow module entry.
inline int fitshowAdvertisedType(uint16_t companyId, const QByteArray &data) {
    if (data.size() != 10 || companyId == 0x90CB)
        return FITSHOW_TYPE_UNKNOWN;
    uint8_t checksum = uint8_t(companyId >> 8) ^ uint8_t(companyId & 0xFF);
    for (int i = 0; i < 8; i++)
        checksum ^= uint8_t(data.at(i));
    if (checksum != uint8_t(data.at(9)))
        return FITSHOW_TYPE_UNKNOWN;
    return uint8_t(data.at(1)) >> 4;
}

inline bool fitshowAdvertisedTypeIsBike(int type) {
    return type == FITSHOW_TYPE_INDOOR_BIKE || type == FITSHOW_TYPE_BIKE;
}

inline bool fitshowAdvertisedTypeIsRower(int type) { return type == FITSHOW_TYPE_ROWER; }

#endif // FITSHOWADVERTISEMENT_H
