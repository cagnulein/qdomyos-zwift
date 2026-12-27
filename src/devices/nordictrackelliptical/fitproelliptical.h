// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FITPROELLIPTICAL_H
#define FITPROELLIPTICAL_H

#include "../proformtreadmill/fitproprotocol.h"
#include <algorithm>

namespace FitProElliptical {
using namespace FitProProtocol;
constexpr uint8_t family = 0x06;

inline unsigned fieldWidth(unsigned field) {
    switch (field) {
    case 9: case 12: case 36: case 42: case 96: case 100: return 1;
    case 2: case 3: case 5: case 15: case 16: case 30: case 31: case 34: case 35:
    case 43: case 46: case 54: case 71: return 2;
    case 4: case 10: case 11: case 20: case 21: case 69: case 70: case 103: return 4;
    default: return 0;
    }
}
inline bool supportsField(const Bytes &info, unsigned field) {
    return successfulReply(info, 0x81, 14, family) &&
           info.size() == 14u + info[12] && field / 8 < info[12] &&
           (info[13 + field / 8] & (1u << (field % 8)));
}
inline FieldIds supportedFields(const Bytes &info, FieldIds fields) {
    fields.erase(std::remove_if(fields.begin(), fields.end(),
        [&info](unsigned id) { return !supportsField(info, id); }), fields.end());
    return fields;
}
inline Bytes readArguments(const FieldIds &fields) {
    if (fields.empty() || !std::is_sorted(fields.begin(), fields.end()) || fields.back() > 115)
        return {};
    Bytes result(3 + fields.back() / 8, 0);
    result[1] = static_cast<uint8_t>(result.size() - 2);
    for (unsigned field : fields) {
        if (!fieldWidth(field)) return {};
        result[2 + field / 8] |= static_cast<uint8_t>(1u << (field % 8));
    }
    return result;
}
inline bool decode(const Bytes &frame, const FieldIds &fields, Fields &values) {
    values.clear();
    if (!successfulReply(frame, 2, 5, family) || fields.empty()) return false;
    Fields decoded;
    std::size_t offset = 4;
    for (unsigned field : fields) {
        unsigned size = fieldWidth(field);
        if (!size || offset + size > frame.size() - 1 || decoded.count(field)) return false;
        uint32_t value = 0;
        for (unsigned i = 0; i < size; ++i) value |= uint32_t(frame[offset++]) << (8 * i);
        decoded[field] = value;
    }
    if (offset != frame.size() - 1) return false;
    values.swap(decoded);
    return true;
}
inline unsigned levelFromRaw(unsigned raw, unsigned maximum) {
    if (!maximum || maximum > 100 || raw > 10000) return 0;
    // The console reports zero before its first manual adjustment. It shows
    // level 1 in that state; higher measured values are percentages of max.
    return std::max(1u, std::min(maximum, (raw * maximum + 5000) / 10000));
}
inline Bytes resistanceArguments(unsigned level, unsigned maximum) {
    if (maximum != 22 || level < 1 || level > maximum) return {};
    // Candidate encoding from the existing SE7i/S700 resistance commands.
    // Alfredo's manual readback confirms 454 units per level (3/6/9).
    const unsigned raw = level * (10000 / maximum) - 1;
    return {1, 4, static_cast<uint8_t>(raw), static_cast<uint8_t>(raw >> 8), 0};
}
inline bool controlFingerprint(const Bytes &info, const Bytes &version, unsigned maximum) {
    // Limit unverified motor settings to the captured HIIT console; other
    // elliptical variants can still use the generic read-only path.
    return maximum == 22 &&
        info == Bytes{0x06,0x1d,0x81,0x02,0x54,0x01,0x03,0x00,0x00,0x00,0x00,0x00,
                      0x0f,0xbc,0xff,0xfd,0xc3,0xfc,0xff,0xca,0x94,0xe7,0x07,0xf8,0xc0,0xd7,0x18,0x18,0x8e} &&
        version == Bytes{0x06,0x1c,0x84,0x02,0x54,0x26,0x00,0x30,0x2e,0x31,0x2e,0x30,
                         0x36,0x31,0x32,0x32,0x30,0x31,0x37,0x2e,0x30,0x39,0x30,0x38,0x01,0x2a,0x03,0x9f};
}

class Session {
  public:
    enum class Step { Device, Features, Commands, System, Version, Limits, Poll, Unlock, Write, Readback, Failed };
    enum class Result { Ignore, Accepted, Metrics, ControlRejected, ControlConfirmed, Failed };

    Step step() const { return next; }
    bool ready() const { return haveMetrics; }
    bool canControl() const { return haveMetrics && controlCandidate && !controlBlocked; }
    unsigned maxResistance() const { return maximum; }
    unsigned resistance() const { return levelFromRaw(value(2), maximum); }
    double speedKph() const { return value(16) / 100.0; }
    unsigned cadence() const { return value(5); }
    unsigned watts() const { return value(3); }
    unsigned rawResistance() const { return value(2); }

    uint8_t opcode() const {
        switch (next) {
        case Step::Device: return 0x81;
        case Step::Features: return 0x80;
        case Step::Commands: return 0x88;
        case Step::System: return 0x82;
        case Step::Version: return 0x84;
        case Step::Unlock: return 0x90;
        default: return 2;
        }
    }
    Chunks request() const {
        switch (next) {
        case Step::Device: return encode(command(2, 0x81));
        case Step::Features: return encode(command(family, 0x80));
        case Step::Commands: return encode(command(family, 0x88));
        case Step::System: return encode(command(2, 0x82, {0,0}));
        case Step::Version: return encode(command(2, 0x84, {0,0}));
        case Step::Limits: return encode(command(family, 2, readArguments(limits)));
        case Step::Poll: case Step::Readback: return encode(command(family, 2, readArguments(telemetry)));
        case Step::Unlock: return encode(command(family, 0x90, unlock));
        case Step::Write: return encode(command(family, 2, resistanceArguments(target, maximum)));
        default: return {};
        }
    }

    bool requestLevel(unsigned level) {
        if (next != Step::Poll || !canControl() || cadence() == 0 || !resistance() ||
            level < 1 || level > maximum || level == resistance()) return false;
        target = level;
        next = unlocked ? Step::Write : Step::Unlock;
        return true;
    }

    bool controlStep() const { return next == Step::Unlock || next == Step::Write; }
    void cancelControl() {
        target = 0;
        if (controlStep() || next == Step::Readback) next = Step::Poll;
    }
    Result transportFailure() {
        // The write may have reached the console. Never retry a movement
        // change or fall back to a legacy profile. Require a new connection.
        controlBlocked = true;
        haveMetrics = false;
        next = Step::Failed;
        return Result::Failed;
    }

    Result onReply(const Bytes &frame) {
        if (next == Step::Failed || !validFrame(frame) || frame.size() < 5 ||
            frame[0] != family || frame[2] != opcode()) return Result::Ignore;
        if (frame[3] != 2) {
            if (next == Step::Unlock || next == Step::Write) return rejectControl();
            return transportFailure();
        }
        Fields values;
        switch (next) {
        case Step::Device:
            if (frame.size() < 14 || frame.size() != 14u + frame[12]) return transportFailure();
            info = frame;
            limits = supportedFields(info, {12,30,31,34,35,36,42,43,46,69,70,71,100});
            telemetry = supportedFields(info, {2,3,4,5,9,10,11,12,15,16,20,21,46,54,71,96,103});
            for (unsigned id : {2u,3u,5u,16u,42u})
                if (!supportsField(info,id)) return transportFailure();
            next = Step::Features;
            break;
        case Step::Features:
            next = Step::Commands;
            break;
        case Step::Commands:
            // The leading capability byte is not a reliable command count on the captured firmware.
            if (frame.size() < 6) return transportFailure();
            hasUnlock = std::find(frame.begin()+5, frame.end()-1, 0x90) != frame.end()-1;
            next = Step::System;
            break;
        case Step::System:
            system = frame;
            next = Step::Version;
            break;
        case Step::Version:
            version = frame;
            unlock = computeUnlock(info, system, version, family);
            next = Step::Limits;
            break;
        case Step::Limits:
            if (!decode(frame, limits, values) || !values.count(42)) return transportFailure();
            maximum = values.at(42);
            if (!maximum || maximum > 100) return transportFailure();
            controlCandidate = hasUnlock && !unlock.empty() && controlFingerprint(info, version, maximum);
            next = Step::Poll;
            break;
        case Step::Poll: case Step::Readback:
            // A stale 5-byte write ACK must not be interpreted as telemetry.
            if (!decode(frame, telemetry, values)) return Result::Ignore;
            if (values.at(2) > 10000 || values.at(3) == 0xffff ||
                values.at(5) == 0xffff || values.at(16) == 0xffff) return Result::Ignore;
            metrics.swap(values);
            haveMetrics = true;
            if (next == Step::Readback) {
                if (resistance() == target) {
                    target = 0;
                    next = Step::Poll;
                    return Result::ControlConfirmed;
                }
                if (++readbackPolls >= 3) return rejectControl();
            }
            return Result::Metrics;
        case Step::Unlock:
            if (frame.size() != 5) return rejectControl();
            unlocked = true;
            next = Step::Write;
            break;
        case Step::Write:
            if (frame.size() != 5) return Result::Ignore;
            readbackPolls = 0;
            next = Step::Readback;
            break;
        default: return Result::Ignore;
        }
        return Result::Accepted;
    }

  private:
    Result rejectControl() {
        controlBlocked = true;
        unlocked = false;
        target = 0;
        next = Step::Poll;
        return Result::ControlRejected;
    }
    unsigned value(unsigned id) const {
        auto it = metrics.find(id);
        return it == metrics.end() ? 0 : it->second;
    }
    Step next = Step::Device;
    Bytes info, system, version, unlock;
    FieldIds limits, telemetry;
    Fields metrics;
    bool haveMetrics = false, hasUnlock = false, controlCandidate = false;
    bool controlBlocked = false, unlocked = false;
    unsigned maximum = 0, target = 0, readbackPolls = 0;
};
} // namespace FitProElliptical
#endif
