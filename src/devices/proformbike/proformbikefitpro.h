// SPDX-License-Identifier: GPL-3.0-or-later
// BLE framing adapted from the ProForm/NordicTrack treadmill codec in QZ #5953.
#ifndef PROFORMBIKEFITPRO_H
#define PROFORMBIKEFITPRO_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "../proformtreadmill/fitproprotocol.h"

namespace ProformBikeFitPro {
using Bytes = std::vector<uint8_t>;
using Chunks = std::vector<Bytes>;

constexpr uint8_t bikeFamily = 0x07;
constexpr uint8_t readData = 0x02;
constexpr uint8_t success = 0x02;

inline uint8_t checksum(const Bytes &frame, std::size_t count) {
    uint8_t sum = 0;
    for (std::size_t i = 0; i < count; ++i)
        sum = static_cast<uint8_t>(sum + frame[i]);
    return sum;
}

inline bool validFrame(const Bytes &frame) {
    return frame.size() >= 4 && frame[1] == frame.size() &&
           frame.back() == checksum(frame, frame.size() - 1);
}

inline Chunks encode(uint8_t device, uint8_t opcode, const Bytes &content = {}) {
    if (content.size() > 247)
        return {};
    Bytes frame{device, static_cast<uint8_t>(content.size() + 4), opcode};
    frame.insert(frame.end(), content.begin(), content.end());
    frame.push_back(checksum(frame, frame.size()));

    Bytes payload{0x02, 0x04, 0x02, static_cast<uint8_t>(frame.size())};
    payload.insert(payload.end(), frame.begin(), frame.end());
    const std::size_t count = (payload.size() + 17) / 18;
    Chunks result{{0xfe, 0x02, static_cast<uint8_t>(payload.size()), static_cast<uint8_t>(count + 1)}};
    for (std::size_t i = 0, pos = 0; pos < payload.size(); ++i) {
        const std::size_t remaining = payload.size() - pos;
        const std::size_t size = std::min<std::size_t>(remaining, 18);
        Bytes chunk{static_cast<uint8_t>(remaining <= 18 ? 0xff : i), static_cast<uint8_t>(size)};
        chunk.insert(chunk.end(), payload.begin() + pos, payload.begin() + pos + size);
        chunk.resize(20, 0);
        result.push_back(chunk);
        pos += size;
    }
    return result;
}

class ReplyAssembler {
  public:
    void reset() {
        payload.clear();
        expectedSize = 0;
        remaining = 0;
        nextIndex = 0;
    }

    Bytes append(const Bytes &chunk) {
        if (chunk.size() < 2 || chunk.size() > 20) {
            reset();
            return {};
        }
        if (chunk[0] == 0xfe) {
            reset();
            if (chunk.size() >= 4 && chunk[1] == 2 && chunk[2] >= 8 &&
                chunk[3] == (chunk[2] + 17) / 18 + 1) {
                expectedSize = chunk[2];
                remaining = chunk[3] - 1;
            }
            return {};
        }
        if (remaining == 0)
            return {};

        const bool last = remaining == 1;
        const auto size = std::min<std::size_t>(18, expectedSize - payload.size());
        if (chunk[0] != (last ? 0xff : nextIndex) || chunk[1] != size || chunk.size() < size + 2) {
            reset();
            return {};
        }
        payload.insert(payload.end(), chunk.begin() + 2, chunk.begin() + 2 + size);
        --remaining;
        ++nextIndex;
        if (!last)
            return {};

        Bytes body;
        body.swap(payload);
        reset();
        if (body[0] != 0x01 || body[1] != 0x04 || body[2] != 0x02)
            return {};

        const std::size_t length = body[3];
        // The 225 CSX PFEX52915.0 sends a 74-byte envelope even for short replies.
        // Validate the inner frame separately and ignore only this known legacy padding.
        if (length < 4 || length > body.size() - 4 ||
            (length != body.size() - 4 && (body.size() != 74 || body[4] != bikeFamily)))
            return {};
        Bytes frame(body.begin() + 4, body.begin() + 4 + length);
        return validFrame(frame) ? frame : Bytes{};
    }

  private:
    Bytes payload;
    std::size_t expectedSize = 0;
    unsigned remaining = 0;
    unsigned nextIndex = 0;
};

inline bool supportsField(const Bytes &bitmap, unsigned field) {
    return field / 8 < bitmap.size() && (bitmap[field / 8] & (1u << (field % 8)));
}

inline bool readCapabilities(const Bytes &frame, Bytes &bitmap) {
    if (!validFrame(frame) || frame.size() < 15 || frame[0] != bikeFamily || frame[2] != 0x81 ||
        frame[3] != success || frame[12] != frame.size() - 14)
        return false;
    bitmap.assign(frame.begin() + 13, frame.end() - 1);
    return supportsField(bitmap, 5) && supportsField(bitmap, 16);
}

// FitPro V1 field widths, cross-checked against the bike captures and the
// V1DataField definitions in QZ's FitPro USB-HID work (#4712).
inline unsigned fieldSize(uint8_t field) {
    switch (field) {
    case 9: case 12: case 36: case 42: case 96: case 98: case 100: case 115: case 116: return 1;
    case 2: case 3: case 5: case 15: case 16: case 30: case 31: case 34: case 35: case 43:
    case 46: case 54: case 71: return 2;
    case 4: case 10: case 11: case 20: case 21: case 22: case 69: case 70: case 103: return 4;
    case 7: return 14;
    default: return 0;
    }
}

inline Bytes readFields(const Bytes &fields) {
    if (fields.empty())
        return {};
    Bytes arguments(3 + fields.back() / 8, 0);
    arguments[1] = static_cast<uint8_t>(arguments.size() - 2);
    for (auto field : fields) {
        if (field > fields.back() || !fieldSize(field))
            return {};
        arguments[2 + field / 8] |= static_cast<uint8_t>(1u << (field % 8));
    }
    return arguments;
}

struct Telemetry {
    unsigned cadence = 0;
    unsigned watts = 0;
    unsigned resistance = 0;
    unsigned speed = 0;
    unsigned maxResistance = 0;
};

inline bool decodeFields(const Bytes &frame, const Bytes &fields, Telemetry &telemetry) {
    if (!validFrame(frame) || frame.size() < 5 || frame[0] != bikeFamily ||
        frame[2] != readData || frame[3] != success || fields.empty())
        return false;

    Telemetry decoded;
    std::size_t offset = 4;
    for (auto field : fields) {
        const auto size = fieldSize(field);
        if (!size || offset + size >= frame.size())
            return false;
        const auto value = static_cast<unsigned>(frame[offset]);
        const auto little16 = size == 2 ? value | (static_cast<unsigned>(frame[offset + 1]) << 8) : value;
        switch (field) {
        case 2: decoded.resistance = little16; break;
        case 3: decoded.watts = little16; break;
        case 5: decoded.cadence = little16; break;
        case 16: decoded.speed = little16; break;
        case 42: decoded.maxResistance = value; break;
        }
        offset += size;
    }
    if (offset != frame.size() - 1)
        return false;
    telemetry = decoded;
    return true;
}

class ReadSession {
  public:
    enum class Result { Ignore, Accepted, Metrics, Unsupported, ControlRejected };

    Chunks request() const {
        switch (step) {
        case Step::DeviceInfo: return encode(2, 0x81);
        case Step::SupportedDevices: return encode(bikeFamily, 0x80);
        case Step::SupportedCommands: return encode(bikeFamily, 0x88);
        case Step::SystemInfo: return encode(2, 0x82, {0, 0});
        case Step::VersionInfo: return encode(2, 0x84, {0, 0});
        case Step::Unlock: return encode(bikeFamily, 0x90, unlock);
        case Step::Resistance: {
            const unsigned raw = requestedLevel * (10000 / maxResistance) - 1;
            return encode(bikeFamily, readData, {1, 4, static_cast<uint8_t>(raw), static_cast<uint8_t>(raw >> 8), 0});
        }
        case Step::Limits: return encode(bikeFamily, readData, readFields(limitsFields));
        case Step::Telemetry: return encode(bikeFamily, readData, readFields(telemetryFields));
        case Step::Keys: return encode(bikeFamily, readData, readFields({7}));
        }
        return {};
    }

    Result onReply(const Bytes &frame) {
        if (!validFrame(frame) || frame.size() < 5 || frame[2] != opcode())
            return Result::Ignore;
        if (frame[0] != bikeFamily)
            return Result::Unsupported;
        if (step == Step::Unlock || step == Step::Resistance) {
            // Unlock acknowledgements can include one extra byte (H25X #6642:
            // 07 06 90 02 08 a7). Accept only the observed successful variant.
            // Resistance shares the telemetry opcode and must remain payload-free.
            const bool extendedUnlock = step == Step::Unlock && frame.size() == 6 &&
                                        frame[3] == success && frame[4] == 0x08;
            if (frame.size() != 5 && !extendedUnlock)
                return Result::Ignore;
            const bool accepted = frame[3] == success;
            controlEnabled = accepted;
            step = Step::Telemetry;
            return accepted ? Result::Accepted : Result::ControlRejected;
        }
        if (frame[3] != success)
            return Result::Unsupported;

        switch (step) {
        case Step::DeviceInfo: {
            Bytes capabilities;
            if (!readCapabilities(frame, capabilities))
                return Result::Unsupported;
            deviceInfo = frame;
            configure(frame[4], capabilities);
            step = Step::SupportedDevices;
            break;
        }
        case Step::SupportedDevices: step = Step::SupportedCommands; break;
        case Step::SupportedCommands: step = Step::SystemInfo; break;
        case Step::SystemInfo:
            systemInfo = frame;
            step = Step::VersionInfo;
            break;
        case Step::VersionInfo:
            // Older consoles do not acknowledge 0x90. Keep those and incomplete
            // discovery responses read-only until hardware control is validated.
            if (frame.size() > 7 && (unsigned(frame[5]) | (unsigned(frame[6]) << 8)) > 75)
                unlock = FitProProtocol::computeUnlock(deviceInfo, systemInfo, frame, bikeFamily);
            step = limitsFields.empty() ? Step::Telemetry : Step::Limits;
            break;
        case Step::Limits: {
            Telemetry limits;
            if (!decodeFields(frame, limitsFields, limits))
                return Result::Ignore;
            maxResistance = limits.maxResistance;
            step = hasResistance && maxResistance && !unlock.empty() ? Step::Unlock : Step::Telemetry;
            break;
        }
        case Step::Telemetry:
            if (!decodeFields(frame, telemetryFields, telemetry))
                return Result::Ignore;
            step = pollKeys ? Step::Keys : Step::Telemetry;
            return Result::Metrics;
        case Step::Unlock: case Step::Resistance: return Result::Ignore;
        case Step::Keys: {
            Telemetry unused;
            if (!decodeFields(frame, {7}, unused))
                return Result::Ignore;
            step = Step::Telemetry;
            break;
        }
        }
        return Result::Accepted;
    }

    double speedKph() const {
        return telemetry.speed == 0xffff ? 0.0 : telemetry.speed / (legacy225 ? 10.0 : 100.0);
    }

    unsigned resistanceLevel() const {
        if (!maxResistance || !hasResistance || telemetry.resistance > 10000)
            return 0;
        const auto level = (telemetry.resistance * maxResistance + 5000) / 10000;
        return std::min(std::max(level, 1u), maxResistance);
    }

    bool queueResistance(unsigned level) {
        if (!controlEnabled || step != Step::Telemetry || !maxResistance ||
            !level || level > maxResistance || level == resistanceLevel())
            return false;
        requestedLevel = level;
        step = Step::Resistance;
        return true;
    }

    bool canControlResistance() const { return controlEnabled; }
    bool readyForResistance() const { return step == Step::Telemetry; }

    Telemetry telemetry;
    unsigned maxResistance = 0;

  private:
    enum class Step { DeviceInfo, SupportedDevices, SupportedCommands, SystemInfo, VersionInfo, Limits, Unlock, Resistance, Telemetry, Keys };

    uint8_t opcode() const {
        switch (step) {
        case Step::DeviceInfo: return 0x81;
        case Step::SupportedDevices: return 0x80;
        case Step::SupportedCommands: return 0x88;
        case Step::SystemInfo: return 0x82;
        case Step::VersionInfo: return 0x84;
        case Step::Unlock: return 0x90;
        default: return readData;
        }
    }

    void configure(uint8_t equipment, const Bytes &capabilities) {
        // This equipment ID reports speed in tenths of a km/h.
        legacy225 = equipment == 0x4a && capabilities.size() == 11;
        hasResistance = supportsField(capabilities, 2);
        pollKeys = legacy225 && supportsField(capabilities, 7);
        limitsFields = {12, 30, 31, 34, 35, 36, 42, 43, 46, 69, 70, 71, 100, 115};
        telemetryFields = {2, 3, 4, 5, 9, 10, 11, 12, 15, 16, 20, 21, 22, 46, 54, 71, 96, 98, 103};
        // Legacy iFIT pairs the primary poll with a separate key poll. The
        // later 225 family omits running/goal time from the primary poll.
        if (legacy225) {
            telemetryFields = {2, 3, 4, 5, 9, 10, 11, 12, 15, 16, 20, 21, 22, 46, 54, 71};
        } else if (equipment == 0x50) {
            telemetryFields = {2, 3, 4, 5, 9, 10, 11, 12, 15, 16, 20, 21, 46, 54, 71, 96, 98, 103};
            limitsFields.pop_back();
            // The H25X capture (#6642) uses the 0x50 equipment ID but its
            // working primary poll omits field 11. Match its exact bitmap;
            // other 0x50 profiles retain their previous poll layout.
            if (capabilities == Bytes{0xbc, 0xff, 0xfd, 0xc3, 0xfc, 0xff, 0xca,
                                      0x94, 0xe7, 0x07, 0xf8, 0xc0, 0xd7, 0x18})
                telemetryFields.erase(std::remove(telemetryFields.begin(), telemetryFields.end(), 11),
                                      telemetryFields.end());
        } else {
            telemetryFields = {2, 3, 4, 5, 9, 10, 12, 15, 16, 20, 21, 46, 54, 71, 96, 98, 103};
        }
        const auto unsupported = [&capabilities](uint8_t field) { return !supportsField(capabilities, field); };
        limitsFields.erase(std::remove_if(limitsFields.begin(), limitsFields.end(), unsupported), limitsFields.end());
        telemetryFields.erase(std::remove_if(telemetryFields.begin(), telemetryFields.end(), unsupported),
                              telemetryFields.end());
    }

    Step step = Step::DeviceInfo;
    Bytes deviceInfo, systemInfo, unlock;
    bool controlEnabled = false;
    unsigned requestedLevel = 0;
    Bytes limitsFields;
    Bytes telemetryFields;
    bool legacy225 = false;
    bool hasResistance = false;
    bool pollKeys = false;
};
} // namespace ProformBikeFitPro

#endif
