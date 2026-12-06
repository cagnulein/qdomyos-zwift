// SPDX-License-Identifier: GPL-3.0-or-later
// iFIT virtual bike protocol improvements contributed by T.J. Chapman (Ridelink).
// C++ port of the supplied IFITProtocol.swift and QZVirtualBikeResponder.swift;
// framing and field widths based on QZ and ianchi/ifit (MIT).
#ifndef IFITVIRTUALBIKEPROTOCOL_H
#define IFITVIRTUALBIKEPROTOCOL_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace ifitbike {
using Bytes = std::vector<uint8_t>;
using Fields = std::map<int, Bytes>;

inline uint8_t checksum(const Bytes &bytes, size_t first, size_t last) {
    unsigned sum = 0;
    for (size_t i = first; i < last; ++i) sum += bytes[i];
    return static_cast<uint8_t>(sum);
}

inline uint32_t littleEndian(const Bytes &bytes) {
    uint32_t value = 0;
    for (size_t i = 0; i < bytes.size() && i < 4; ++i)
        value |= uint32_t(bytes[i]) << (8 * i);
    return value;
}

inline Bytes encode(double value, size_t size) {
    const double limit = size >= 4 ? 4294967295.0 : double((uint32_t(1) << (8 * size)) - 1);
    const uint32_t integer = std::isfinite(value) && value > 0
        ? static_cast<uint32_t>(std::min(value, limit)) : 0;
    Bytes result;
    for (size_t i = 0; i < size; ++i)
        result.push_back(i < 4 ? uint8_t(integer >> (8 * i)) : 0);
    return result;
}

inline std::vector<Bytes> chunks(const Bytes &message) {
    if (message.empty() || message.size() > 255) return {};
    const size_t count = (message.size() + 17) / 18;
    Bytes header(20, 0);
    header[0] = 0xfe; header[1] = 2;
    header[2] = uint8_t(message.size()); header[3] = uint8_t(count + 1);
    std::vector<Bytes> result{header};
    for (size_t i = 0; i < count; ++i) {
        const size_t length = std::min<size_t>(18, message.size() - i * 18);
        Bytes chunk(20, 0);
        chunk[0] = i + 1 == count ? 0xff : uint8_t(i);
        chunk[1] = uint8_t(length);
        std::copy_n(message.begin() + i * 18, length, chunk.begin() + 2);
        result.push_back(chunk);
    }
    return result;
}

class Assembler {
    Bytes buffer;
    size_t expected = 0, next = 0;
public:
    enum Status { Incomplete, Complete, Invalid };
    size_t chunkCount = 0;
    void reset() { buffer.clear(); expected = next = chunkCount = 0; }
    Status feed(const Bytes &chunk, Bytes &message) {
        message.clear();
        if (chunk.empty() || chunk.size() > 20) { reset(); return Invalid; }
        if (chunk[0] == 0xfe) {
            reset();
            if (chunk.size() < 4 || chunk[1] != 2 || chunk[2] < 8 ||
                chunk[3] != (unsigned(chunk[2]) + 17) / 18 + 1) return Invalid;
            expected = chunk[2]; chunkCount = chunk[3];
            return Incomplete;
        }
        if (!expected || chunk.size() < 2) { reset(); return Invalid; }
        const size_t remaining = expected - buffer.size();
        const size_t length = std::min<size_t>(18, remaining);
        const bool last = remaining <= 18;
        if (chunk[0] != (last ? 0xff : next) || chunk[1] != length || chunk.size() < length + 2) {
            reset(); return Invalid;
        }
        buffer.insert(buffer.end(), chunk.begin() + 2, chunk.begin() + 2 + length);
        ++next;
        if (!last) return Incomplete;
        message.swap(buffer);
        expected = next = 0;
        return Complete;
    }
};

inline bool validRequest(const Bytes &m) {
    return m.size() >= 8 && m[0] == 2 && m[1] == 4 && m[2] == 2 &&
           size_t(m[3]) + 4 == m.size() && m[5] == m[3] &&
           checksum(m, 4, m.size() - 1) == m.back();
}

inline const std::map<int, size_t> &knownSizes() {
    static const std::map<int, size_t> sizes = {
        {0,2},{1,2},{2,2},{3,2},{4,4},{5,2},{6,4},{7,14},{8,1},{9,1},{10,4},
        {11,4},{12,1},{13,4},{15,2},{16,2},{17,2},{19,4},{20,4},{21,4},{22,4},
        {23,4},{24,1},{25,2},{27,2},{28,2},{30,2},{31,2},{34,2},{35,2},{36,1},
        {37,1},{41,2},{42,1},{43,2},{44,4},{45,2},{46,2},{47,4},{48,4},{49,1},
        {51,2},{52,2},{53,2},{54,2},{55,2},{58,2},{59,2},{64,4},{65,1},{66,4},
        {69,4},{70,4},{71,2},{72,2},{73,4},{74,4},{95,1},{96,1},{100,1},{103,4},
        {108,1},{115,1},{116,1}
    };
    return sizes;
}

inline bool bitmap(const Bytes &m, size_t &pos, size_t end, std::vector<int> &ids) {
    if (pos >= end) return false;
    const size_t count = m[pos++];
    if (count > end - pos) return false;
    for (size_t i = 0; i < count; ++i)
        for (int bit = 0; bit < 8; ++bit)
            if (m[pos + i] & (1 << bit)) ids.push_back(int(i * 8 + bit));
    pos += count;
    return true;
}

struct Request {
    Fields writes;
    std::vector<int> reads;
};

inline bool decode(const Bytes &m, Request &out) {
    out = Request();
    if (!validRequest(m) || m[4] != 7 || m[6] != 2) return false;
    size_t pos = 7, end = m.size() - 1;
    std::vector<int> ids;
    Request parsed;
    if (!bitmap(m, pos, end, ids)) return false;
    for (int id : ids) {
        auto size = knownSizes().find(id);
        if (size == knownSizes().end() || size->second > end - pos) return false;
        parsed.writes[id] = Bytes(m.begin() + pos, m.begin() + pos + size->second);
        pos += size->second;
    }
    if (!bitmap(m, pos, end, parsed.reads) || pos != end) return false;
    out = parsed;
    return true;
}

// The original QZ mappings use these 16 legacy resistance codes, not a percent.
// Decode the complete little-endian field, then map to the nearest 6.25% step.
inline int legacyResistance(uint32_t hundredths) {
    static const int codes[] = {2,4,7,9,11,14,16,19,21,24,26,29,31,33,36,38};
    if (hundredths > 10000) return -1;
    const unsigned level = std::max(1u, std::min(16u, (hundredths + 312u) / 625u));
    return codes[level - 1];
}

struct Telemetry {
    double watts = 0, cadence = 0, speed = 0, distanceKm = 0, kcal = 0;
};

inline const Fields &defaults() {
    static const Fields values = {
        {7,{0,0,255,255,255,255,255,255,255,255,0,0,0,0}}, {22,{0x30,0x2a,0,0}},
        {116,{0}}, {12,{2}}, {30,{0x70,0x17}}, {31,{0x50,0}}, {34,{0x1e,0}},
        {35,{0x78,0}}, {36,{0}}, {42,{0x10}}, {43,{0x4c,0x2c}}, {46,{0x2c,1}},
        {69,{0,0,0,0}}, {70,{0,0,0,0}}, {71,{0xb4,0}}, {100,{0}}, {115,{0}},
        {25,{0,0}}, {95,{0}}, {108,{0}}
    };
    return values;
}

inline Bytes reply(const Bytes &values) {
    if (values.size() > 246) return {};
    const uint8_t len = uint8_t(values.size() + 5);
    Bytes m{1,4,2,len,7,len,2,2};
    m.insert(m.end(), values.begin(), values.end());
    m.push_back(checksum(m, 4, m.size()));
    return m;
}

class Session {
    Fields store;
    uint8_t modeValue = 2;
    uint32_t resistanceValue = 0;
    int64_t lastMs = -1, elapsedMs = 0;
    bool running() const { return modeValue == 2 || modeValue == 13; }
    void advance(int64_t now) {
        if (lastMs >= 0 && now < lastMs) return;
        if (lastMs >= 0 && running()) elapsedMs += now - lastMs;
        lastMs = now;
    }
    Bytes storedOrZero(int id, size_t size) const {
        auto it = store.find(id);
        return it != store.end() && it->second.size() == size ? it->second : Bytes(size, 0);
    }
public:
    Assembler assembler;
    bool enableArmed = false;
    void reset() { *this = Session(); }
    uint8_t mode() const { return modeValue; }
    int64_t elapsedSeconds(int64_t now) { advance(now); return elapsedMs / 1000; }
    void apply(const Request &request, int64_t now) {
        advance(now);
        for (const auto &field : request.writes) {
            if (field.first == 2) {
                const uint32_t raw = littleEndian(field.second);
                if (field.second.size() != 2 || raw > 10000) continue;
                resistanceValue = raw;
            }
            if (field.first == 12 && field.second.size() == 1) {
                modeValue = field.second[0];
                if (modeValue == 1 || modeValue == 4) elapsedMs = 0;
            }
            store[field.first] = field.second;
        }
    }
    Bytes compose(const std::vector<int> &ids, const Telemetry &t, int64_t now) {
        advance(now);
        Bytes values;
        const std::vector<int> telemetryIds{2,3,4,5,10,12,15,16,20,21,36,46,54,71,96,103};
        const bool telemetryOnly = std::all_of(ids.begin(), ids.end(), [&](int id) {
            return std::binary_search(telemetryIds.begin(), telemetryIds.end(), id);
        });
        for (int id : ids) {
            Bytes field;
            // Legacy setup reads use the original canned defaults, while the verified
            // telemetry sets use the field layout captured by T.J. (zero if unwritten).
            const auto fallback = defaults().find(id);
            if (!telemetryOnly && (id == 46 || id == 71) && store.find(id) == store.end() && fallback != defaults().end()) {
                field = fallback->second;
            } else switch (id) {
            case 2: field = encode(resistanceValue,2); break;
            case 3: field = encode(t.watts,2); break;
            case 4: field = encode(t.distanceKm * 1000,4); break;
            case 5: field = encode(t.cadence,2); break;
            case 10: field = storedOrZero(id,4); break;
            case 12: field = Bytes{modeValue}; break;
            case 15: field = encode(elapsedMs / 1000,2); break;
            case 16: field = encode(t.speed * 100,2); break;
            case 20: field = encode(elapsedMs / 1000,4); break;
            case 21: field = encode(t.kcal * 100000000.0 / 1024,4); break;
            case 36: case 96: field = storedOrZero(id,1); break;
            case 46: case 54: case 71: field = storedOrZero(id,2); break;
            case 103: field = storedOrZero(id,4); break;
            default: {
                auto it = store.find(id);
                if (it != store.end()) field = it->second;
                else {
                    auto fallback = defaults().find(id);
                    if (fallback == defaults().end()) return {};
                    field = fallback->second;
                }
                break;
            }
            }
            if (values.size() + field.size() > 246) return {};
            values.insert(values.end(), field.begin(), field.end());
        }
        return reply(values);
    }
};
} // namespace ifitbike
#endif
