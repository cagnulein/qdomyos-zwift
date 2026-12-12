#pragma once

#include <QByteArray>
#include <QtGlobal>
#include <cstdint>
#include <QSettings>
#include "devices/rower.h"

// FTMS Rower Data (0x2AD1) and resistance control (0x2AD9).
namespace virtualrowerftms {

inline void appendLittleEndian16(QByteArray &data, uint16_t value) {
    data.append(static_cast<char>(value & 0xff));
    data.append(static_cast<char>((value >> 8) & 0xff));
}

// Extend the actual legacy packet in place, keeping all other fields (including
// the master's cumulative stroke/distance encoders and truncation rules).
inline QByteArray withResistanceTelemetry(QByteArray data, int resistanceLevel, bool hasTelemetry) {
    if (!hasTelemetry || data.size() != 19 || static_cast<uint8_t>(data.at(0)) != 0x2c ||
        static_cast<uint8_t>(data.at(1)) != 0x03)
        return data;
    data[0] = static_cast<char>(0xac);
    QByteArray field;
    appendLittleEndian16(field, static_cast<uint16_t>(static_cast<int16_t>(qBound(-32768, resistanceLevel, 32767))));
    data.insert(12, field); // resistance follows instantaneous power
    data.chop(1); // remove only the legacy compatibility padding; keep the ATT payload at 20 bytes
    return data;
}

// Preserve every unrelated bit from the existing FTMS Feature characteristic.
inline QByteArray machineFeatures(bool hasTelemetry, bool canControl) {
    QByteArray features = QByteArray::fromHex("831400000ce00000");
    if (!hasTelemetry)
        features[0] = static_cast<char>(static_cast<uint8_t>(features.at(0)) & ~0x80);
    if (!canControl)
        features[4] = static_cast<char>(static_cast<uint8_t>(features.at(4)) & ~0x04);
    return features;
}

// Advertised 0x2AD6 values use 0.1 resistance-level units.
inline QByteArray supportedResistanceRange(int minLevel, int maxLevel, int stepLevel) {
    QByteArray data;
    data.reserve(6);
    appendLittleEndian16(data, static_cast<uint16_t>(minLevel * 10));
    appendLittleEndian16(data, static_cast<uint16_t>(maxLevel * 10));
    appendLittleEndian16(data, static_cast<uint16_t>(stepLevel * 10));
    return data;
}

// The FTMS 0x04 command uses tenths of a level. Older clients send one
// UINT8 byte; current FTMS revisions use a little-endian SINT16 parameter.
// Validation uses the individual rower's supported discrete level range.
inline bool decodeTargetResistance(const QByteArray &command, int minLevel, int maxLevel,
                                   int stepLevel, int *level) {
    if (!level || stepLevel <= 0 || minLevel > maxLevel ||
        (command.size() != 2 && command.size() != 3) ||
        static_cast<uint8_t>(command.at(0)) != 0x04)
        return false;

    int raw = static_cast<uint8_t>(command.at(1));
    if (command.size() == 3) {
        raw |= static_cast<uint8_t>(command.at(2)) << 8;
        raw = static_cast<int16_t>(raw);
    }

    // Hardware levels are discrete integers; never silently round a request.
    if (raw % 10 != 0 || raw < minLevel * 10 || raw > maxLevel * 10)
        return false;
    const int candidate = raw / 10;
    if ((candidate - minLevel) % stepLevel != 0)
        return false;
    *level = candidate;
    return true;
}

// Keep the prior helper signature available for existing callers and tests.
inline bool decodeTargetResistance(const QByteArray &command, int maxLevel, int *level) {
    return decodeTargetResistance(command, 1, maxLevel, 1, level);
}

enum class ResistanceResult : uint8_t {
    Success = 0x01, NotSupported = 0x02, InvalidParameter = 0x03, ControlNotPermitted = 0x05
};

struct ResistanceRequest {
    ResistanceResult result;
    int level;
    bool accepted() const { return result == ResistanceResult::Success; }
    QByteArray response() const {
        QByteArray data = QByteArray::fromHex("8004");
        data.append(static_cast<char>(result));
        return data;
    }
};

// This is the production control-point dispatch used by virtualrower, not
// a second implementation for tests. A successful response means queued,
// not confirmed by the physical machine.
inline ResistanceRequest applyTargetResistance(rower *device, bool writesAllowed,
                                                const QByteArray &command, QSettings &settings) {
    if (!device)
        return {ResistanceResult::NotSupported, 0};
    const auto caps = device->ftmsResistanceCapabilities();
    if (!caps.canControl)
        return {ResistanceResult::NotSupported, 0};
    if (!writesAllowed || !device->autoResistance())
        return {ResistanceResult::ControlNotPermitted, 0};
    int level = 0;
    if (!decodeTargetResistance(command, caps.minLevel, caps.maxLevel, caps.stepLevel, &level) ||
        !device->changeFtmsResistance(level))
        return {ResistanceResult::InvalidParameter, 0};
    settings.setValue(QZSettings::zwift_erg, false);
    return {ResistanceResult::Success, level};
}

inline QByteArray targetResistanceChangedStatus(int level) {
    QByteArray status;
    status.append(static_cast<char>(0x07)); // Fitness Machine Status: target resistance changed
    appendLittleEndian16(status, static_cast<uint16_t>(level * 10));
    return status;
}
} // namespace virtualrowerftms
