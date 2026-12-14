#ifndef KETTLERC12PROTOCOL_H
#define KETTLERC12PROTOCOL_H

#include <array>
#include <cstdint>
#include <cstddef>
#include <string>

namespace KettlerC12Protocol {

// Some consoles advertise just C12. Keep that alias exact, and preserve
// the existing prefixed names, case-insensitively, in both discovery paths.
inline bool matchesDeviceName(std::string name) {
    for (char &ch : name) {
        if (ch >= 'a' && ch <= 'z')
            ch = static_cast<char>(ch - 'a' + 'A');
    }
    return name == "C12" || name.compare(0, 8, "ERGO C12") == 0 ||
           name.compare(0, 11, "KETTLER C12") == 0;
}

// ATT handle observed on the ERGO C12 in the Kinomap HCI capture.
// This is a firmware-specific fallback, not a portable characteristic UUID.
constexpr uint16_t targetPowerHandle = 0x0042;
constexpr int maxTargetPowerWatts = 500;
constexpr int minResistanceLevel = 1;
constexpr int maxResistanceLevel = 20;
constexpr int initialTargetPowerWatts = 25;

// The native power characteristic notifies on changes; do not time out
// a stable value in favor of periodic standard Cycling Power packets.
class TelemetrySource {
    bool nativePowerSeen = false;
public:
    bool useStandardPower() const { return !nativePowerSeen; }
    void observeNativePower() { nativePowerSeen = true; }
    void reset() { nativePowerSeen = false; }
};

// Zero is reported when the console is idle; active levels are 1..20.
inline bool decodeNativeResistance(const uint8_t *bytes, std::size_t length, uint8_t &level) {
    if (!bytes || length != 1 || bytes[0] > maxResistanceLevel)
        return false;
    level = bytes[0];
    return true;
}

// Do not replace a user or controller request (including Stop) with the
// automatic initial target while the asynchronous handshake is completing.
inline bool shouldPrimeTarget(bool allowed, bool activeTarget, int pendingPower,
                              int pendingResistance, int queuedNativeResistance, int pendingStop) {
    return allowed && !activeTarget && pendingPower < 0 && pendingResistance < 0 &&
           queuedNativeResistance < 0 && pendingStop < 0;
}

// The C12 SecureData.txt asset is a sequential index-to-16-byte-response table:
// "0000:<32 hex digits>" through "FFFF:<32 hex digits>".
// The ERGO C12 characteristic 638a1104 returns precisely two bytes.
// Require that observed width instead of truncating/accepting other formats.
inline bool challengeIndex(const uint8_t *bytes, std::size_t length, uint16_t &index) {
    if (!bytes || length != 2)
        return false;
    index = static_cast<uint16_t>((static_cast<uint16_t>(bytes[0]) << 8) | bytes[1]);
    return true;
}

inline int securityHexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

// Decode only the row for the requested challenge; fail closed if the row is
// missing, malformed, or associated with the wrong index. CRLF is supported.
inline bool parseSecurityRow(const char *row, std::size_t length, uint16_t expectedIndex,
                             std::array<uint8_t, 16> &response) {
    if (!row) return false;
    if (length == 38 && row[37] == '\r') --length;
    if (length != 37 || row[4] != ':') return false;

    uint16_t rowIndex = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const int digit = securityHexDigit(row[i]);
        if (digit < 0) return false;
        rowIndex = static_cast<uint16_t>((rowIndex << 4) | digit);
    }
    if (rowIndex != expectedIndex) return false;

    for (unsigned i = 0; i < 16; ++i) {
        const int high = securityHexDigit(row[5 + i * 2]);
        const int low = securityHexDigit(row[6 + i * 2]);
        if (high < 0 || low < 0) return false;
        response[i] = static_cast<uint8_t>((high << 4) | low);
    }
    return true;
}

inline uint8_t encodeResistanceLevel(int level) {
    return static_cast<uint8_t>(level < minResistanceLevel ? minResistanceLevel :
                                level > maxResistanceLevel ? maxResistanceLevel : level);
}

inline std::array<uint8_t, 2> encodeTargetPower(int watts) {
    if (watts < 0)
        watts = 0;
    else if (watts > maxTargetPowerWatts)
        watts = maxTargetPowerWatts;

    return {{static_cast<uint8_t>(watts & 0xff),
             static_cast<uint8_t>((watts >> 8) & 0xff)}};
}

} // namespace KettlerC12Protocol

#endif // KETTLERC12PROTOCOL_H

