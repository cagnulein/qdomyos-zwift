#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Keep Bike 协议核心：不依赖 Qt/蓝牙，便于对初始化序列、session 计数和解析做单元测试。
class KeepBikeProtocol {
  public:
    enum class Mode { Legacy, C1Mini };
    using Bytes = std::vector<uint8_t>;

    struct InitFrame {
        Bytes payload;
        const char *info;
    };

    struct BuiltInitFrame {
        Bytes frame;
        Bytes payload;
        std::string info;
        bool last = false;
        bool valid = false;
        uint64_t generation = 0;
    };

    static constexpr int legacyMaxResistance = 36;
    static constexpr int c1MiniMaxResistance = 18;

    static int maxResistance(Mode mode) {
        return mode == Mode::C1Mini ? c1MiniMaxResistance : legacyMaxResistance;
    }

    static int clampResistance(Mode mode, int value) {
        if (value <= 0) {
            return 1;
        }
        const int maxValue = maxResistance(mode);
        return value > maxValue ? maxValue : value;
    }

    static Bytes fromHex(const std::string &hex) {
        Bytes result;
        result.reserve(hex.size() / 2);
        int high = -1;
        for (const char ch : hex) {
            int value;
            if (ch >= '0' && ch <= '9') {
                value = ch - '0';
            } else if (ch >= 'a' && ch <= 'f') {
                value = ch - 'a' + 10;
            } else if (ch >= 'A' && ch <= 'F') {
                value = ch - 'A' + 10;
            } else {
                continue;
            }
            if (high < 0) {
                high = value;
            } else {
                result.push_back(static_cast<uint8_t>((high << 4) | value));
                high = -1;
            }
        }
        return result;
    }

    static std::string toHex(const Bytes &bytes) {
        static const char digits[] = "0123456789abcdef";
        std::string result;
        result.reserve(bytes.size() * 2);
        for (const uint8_t byte : bytes) {
            result.push_back(digits[(byte >> 4) & 0x0f]);
            result.push_back(digits[byte & 0x0f]);
        }
        return result;
    }

    static bool startsWith(const Bytes &bytes, const Bytes &prefix) {
        return bytes.size() >= prefix.size() &&
               std::equal(prefix.begin(), prefix.end(), bytes.begin());
    }

    static uint16_t crc16(const Bytes &bytes) {
        uint16_t crc = 0;
        for (const uint8_t rawByte : bytes) {
            crc ^= static_cast<uint16_t>(rawByte) << 8;
            for (int bit = 0; bit < 8; ++bit) {
                crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                     : static_cast<uint16_t>(crc << 1);
            }
        }
        return crc;
    }

    static bool isFrame(const Bytes &packet) {
        if (packet.size() < 8 || packet[0] != 0xa5 || packet[1] != 0xa5) {
            return false;
        }
        const uint16_t bodyLength = static_cast<uint16_t>(packet[4]) |
                                    (static_cast<uint16_t>(packet[5]) << 8);
        if (packet.size() != static_cast<size_t>(bodyLength) + 8) {
            return false;
        }
        const size_t crcOffset = packet.size() - 2;
        const uint16_t expectedCrc = static_cast<uint16_t>(packet[crcOffset]) |
                                     (static_cast<uint16_t>(packet[crcOffset + 1]) << 8);
        const Bytes withoutCrc(packet.begin(), packet.begin() + static_cast<std::ptrdiff_t>(crcOffset));
        return crc16(withoutCrc) == expectedCrc;
    }

    static uint8_t messageType(Mode mode, const Bytes &payload) {
        if (mode == Mode::Legacy) {
            // master 只把 106/4 的 02 信封当作命令帧，其余一律是普通查询帧。
            const Bytes commandPrefix = fromHex("02b53130362f34");
            return startsWith(payload, commandPrefix) ? 0x03 : 0x01;
        }

        if (payload.empty()) {
            return 0x01;
        }
        switch (payload[0]) {
        case 0x02:
            return 0x03;
        case 0x03:
            return 0x04;
        default:
            return 0x01;
        }
    }

    static void appendVarint(Bytes &bytes, uint32_t value) {
        do {
            uint8_t byte = static_cast<uint8_t>(value & 0x7f);
            value >>= 7;
            if (value != 0) {
                byte |= 0x80;
            }
            bytes.push_back(byte);
        } while (value != 0);
    }

    static bool readVarint(const Bytes &bytes, size_t &offset, uint32_t &value) {
        value = 0;
        int shift = 0;
        while (offset < bytes.size() && shift <= 28) {
            const uint8_t byte = bytes[offset++];
            value |= static_cast<uint32_t>(byte & 0x7f) << shift;
            if ((byte & 0x80) == 0) {
                return true;
            }
            shift += 7;
        }
        return false;
    }

    static Bytes buildFrame(Mode mode, uint16_t sequence, uint32_t session, const Bytes &payload) {
        Bytes body = fromHex("3216ef2355");
        body.push_back(messageType(mode, payload));
        body.push_back(static_cast<uint8_t>(session & 0xff));
        body.push_back(static_cast<uint8_t>((session >> 8) & 0xff));
        body.push_back(static_cast<uint8_t>((session >> 16) & 0xff));
        body.push_back(static_cast<uint8_t>((session >> 24) & 0xff));
        body.push_back(0x00);
        body.push_back(0x00);
        body.insert(body.end(), payload.begin(), payload.end());

        Bytes frame;
        frame.push_back(0xa5);
        frame.push_back(0xa5);
        frame.push_back(static_cast<uint8_t>(sequence & 0xff));
        frame.push_back(static_cast<uint8_t>((sequence >> 8) & 0xff));
        frame.push_back(static_cast<uint8_t>(body.size() & 0xff));
        frame.push_back(static_cast<uint8_t>((body.size() >> 8) & 0xff));
        frame.insert(frame.end(), body.begin(), body.end());
        const uint16_t crc = crc16(frame);
        frame.push_back(static_cast<uint8_t>(crc & 0xff));
        frame.push_back(static_cast<uint8_t>((crc >> 8) & 0xff));
        return frame;
    }

    static Bytes buildResistancePayload(Mode mode, int resistance) {
        if (mode == Mode::Legacy) {
            // master 原版载荷：106/7 + field 0x20 + 档位 × 1000。
            Bytes payload = fromHex("01b53130362f37ff");
            appendVarint(payload, 0x20);
            appendVarint(payload, static_cast<uint32_t>(resistance * 1000));
            return payload;
        }
        // C1 Mini 官方 App 载荷：106/6 + field 0x08 + 原始档位。
        Bytes payload = fromHex("02b53130362f36ff");
        appendVarint(payload, 0x08);
        appendVarint(payload, static_cast<uint32_t>(resistance));
        return payload;
    }

    // C1 Mini 的 session 低 16 位计数规则，来自官方 App 的 HCI 捕获。
    static uint32_t sessionValue(const Bytes &payload, uint16_t frameIndex, uint16_t &sessionCounter) {
        uint16_t sessionLow;
        if (startsWith(payload, fromHex("04610055"))) {
            sessionLow = 0x0065;
        } else if (payload.size() > 1 && payload[0] == 0x01 && payload[1] == 0xb3) {
            sessionLow = (frameIndex == 0) ? 0x0000 : 0x000b;
        } else {
            sessionLow = sessionCounter++;
        }
        return (static_cast<uint32_t>(sessionLow) << 16) |
               (static_cast<uint32_t>((0x88 + frameIndex) & 0xff) << 8) | 0x16u;
    }

    static int parseResistance(Mode mode, const Bytes &packet) {
        if (!isFrame(packet)) {
            return -1;
        }
        const uint16_t bodyLength = static_cast<uint16_t>(packet[4]) |
                                    (static_cast<uint16_t>(packet[5]) << 8);
        if (packet.size() < static_cast<size_t>(6 + bodyLength + 2)) {
            return -1;
        }
        const Bytes body(packet.begin() + 6,
                         packet.begin() + 6 + static_cast<std::ptrdiff_t>(bodyLength));
        if (body.size() < 19 || !startsWith(body, fromHex("ef23321655"))) {
            return -1;
        }

        const Bytes payload(body.begin() + 12, body.end());
        Bytes protobuf;
        if (mode == Mode::Legacy) {
            const Bytes readPrefix = fromHex("01b53130362f34ff");
            const Bytes notifyPrefix = fromHex("04b53130362f34ff");
            const Bytes writePrefix = fromHex("02b53130362f34ff");
            if (startsWith(payload, readPrefix)) {
                protobuf.assign(payload.begin() + 8, payload.end());
            } else if (startsWith(payload, notifyPrefix)) {
                protobuf.assign(payload.begin() + 8, payload.end());
            } else if (startsWith(payload, writePrefix)) {
                protobuf.assign(payload.begin() + 8, payload.end());
            } else {
                return -1;
            }
        } else {
            if (payload.size() <= 8) {
                return -1;
            }
            const Bytes res34 = fromHex("b53130362f34ff");
            const Bytes res36 = fromHex("b53130362f36ff");
            const Bytes afterEnvelope(payload.begin() + 1, payload.end());
            if (startsWith(afterEnvelope, res34)) {
                protobuf.assign(payload.begin() + 1 + 7, payload.end());
            } else if (startsWith(afterEnvelope, res36)) {
                protobuf.assign(payload.begin() + 1 + 7, payload.end());
            } else {
                return -1;
            }
        }

        size_t offset = 0;
        while (offset < protobuf.size()) {
            uint32_t key = 0;
            if (!readVarint(protobuf, offset, key)) {
                return -1;
            }
            const uint32_t field = key >> 3;
            const uint32_t wireType = key & 0x07;
            if (wireType != 0) {
                return -1;
            }
            uint32_t value = 0;
            if (!readVarint(protobuf, offset, value)) {
                return -1;
            }
            if (field == 1) {
                return static_cast<int>(value);
            }
        }
        return -1;
    }

    static const std::vector<InitFrame> &initFrames(Mode mode) {
        static const std::vector<InitFrame> legacyFrames = {
            {fromHex("01b3312f31ff6134633664323438353566623930376300"), "new protocol device id"},
            {fromHex("046100553130362f33ff0a1835396639353263323163663364313039306436613837633312106664326535"
                     "3031653665356464363230"),
             "new protocol auth"},
            {fromHex("046100553130362f36"), "new protocol mode"},
            {fromHex("046100553130362f34"), "new protocol status"},
        };

        static const std::vector<InitFrame> c1MiniFrames = {
            // device id 使用任意合法 16 位十六进制 ASCII 值，不能用 NUL 字节代替。
            {fromHex("01b3312f31ff3031323334353637383961626364656600"), "new protocol device id"},
            {fromHex("01b3302f33"), "new protocol 0/3"},
            {fromHex("046100553130362f36"), "new protocol 106/6 query"},
            // 106/3 的两个字符串换成等长通用值 24 个 1、16 个 2；未验证的 fixed32 与 field4 尾部原样保留。
            {fromHex("02b53130362f33ff0a18313131313131313131313131313131313131313131313131"
                     "1210323232323232323232323232323232321d0000784220d09fb0d806"),
             "new protocol 106/3 auth"},
            {fromHex("01b63130362f3133"), "new protocol 106/13"},
            {fromHex("02b63130362f3231ff0a0431323030"), "new protocol 106/21 1200"},
            {fromHex("02b63130362f3231ff0a0433363030"), "new protocol 106/21 3600"},
            {fromHex("046100553130362f34"), "new protocol 106/4"},
            {fromHex("046100553130362f34"), "new protocol 106/4"},
            {fromHex("046100553130362f36"), "new protocol 106/6"},
            {fromHex("01b53130362f34"), "new protocol 106/4"},
            {fromHex("046100553130362f33ff0a18313131313131313131313131313131313131313131313131"
                     "121032323232323232323232323232323232"),
             "new protocol 106/3 auth short"},
            {fromHex("01b53130362f31"), "new protocol 106/1"},
            {fromHex("01b53130362f31"), "new protocol 106/1"},
            {fromHex("01b53130362f34"), "new protocol 106/4"},
            {fromHex("01b63130362f3132"), "new protocol 106/12"},
            {fromHex("03b53130362f38ff0802"), "new protocol 106/8"},
            {fromHex("02b53130362f34ff0802"), "new protocol 106/4 range"},
            {fromHex("01b63130362f3132"), "new protocol 106/12"},
            {fromHex("01b53130362f38ff0802"), "new protocol 106/8"},
            {fromHex("01b53130362f38ff08021801"), "new protocol 106/8 gain"},
            {fromHex("03b53130362f38ff0802"), "new protocol 106/8"},
            {fromHex("01b63130362f3132"), "new protocol 106/12"},
            {fromHex("01b53130362f37"), "new protocol 106/7"},
        };

        return mode == Mode::C1Mini ? c1MiniFrames : legacyFrames;
    }

    class Session {
      public:
        explicit Session(Mode mode = Mode::Legacy) : mode_(mode) {}

        Mode mode() const { return mode_; }

        void setMode(Mode mode) {
            mode_ = mode;
            reset();
        }

        void reset() {
            ++generation_;
            sequence_ = 0x00a0;
            legacySession_ = 0;
            sessionCounter_ = 0x077a;
            frameIndex_ = 0;
            initStep_ = 0;
            pendingInitFrame_ = false;
            initInProgress_ = false;
            initialized_ = false;
        }

        uint64_t startInitialization(uint32_t legacySession = 0) {
            reset();
            legacySession_ = legacySession;
            initInProgress_ = true;
            return generation_;
        }

        // 每次 reset/start 都会递增 generation；旧连接排队的回调不能推进新会话。
        uint64_t generation() const { return generation_; }
        bool isCurrentGeneration(uint64_t generation) const { return generation == generation_; }

        bool initInProgress() const { return initInProgress_; }
        bool initialized() const { return initialized_; }
        bool allowsOperationalCommands() const { return initialized_ && !initInProgress_; }
        int initStep() const { return initStep_; }
        int initFrameCount() const { return static_cast<int>(initFrames(mode_).size()); }

        bool hasInitFrame() const {
            return initInProgress_ && !pendingInitFrame_ &&
                   initStep_ < static_cast<int>(initFrames(mode_).size());
        }

        BuiltInitFrame nextInitFrame() { return nextInitFrame(generation_); }

        BuiltInitFrame nextInitFrame(uint64_t generation) {
            BuiltInitFrame result;
            if (generation != generation_ || !hasInitFrame()) {
                return result;
            }
            const InitFrame &spec = initFrames(mode_)[static_cast<size_t>(initStep_)];
            result.payload = spec.payload;
            result.info = spec.info ? spec.info : "";
            result.frame = buildFrameForPayload(spec.payload);
            ++initStep_;
            pendingInitFrame_ = true;
            result.valid = true;
            result.generation = generation_;
            result.last = initStep_ >= static_cast<int>(initFrames(mode_).size());
            return result;
        }

        bool completeInitFrame() { return completeInitFrame(generation_); }

        bool completeInitFrame(uint64_t generation) {
            if (generation != generation_ || !initInProgress_ || !pendingInitFrame_) {
                return false;
            }
            pendingInitFrame_ = false;
            if (initStep_ >= static_cast<int>(initFrames(mode_).size())) {
                initInProgress_ = false;
                initialized_ = true;
            }
            return true;
        }

        Bytes buildOperationalFrame(const Bytes &payload) {
            if (!allowsOperationalCommands()) {
                return Bytes();
            }
            return buildFrameForPayload(payload);
        }

        uint16_t sequence() const { return sequence_; }
        uint16_t sessionCounter() const { return sessionCounter_; }
        uint16_t frameIndex() const { return frameIndex_; }

      private:
        Bytes buildFrameForPayload(const Bytes &payload) {
            const uint16_t sequence = sequence_;
            sequence_ = static_cast<uint16_t>(sequence_ + 0x0100);
            uint32_t session;
            if (mode_ == Mode::Legacy) {
                // master 的 session 在一次初始化内固定不变。
                session = legacySession_;
            } else {
                session = sessionValue(payload, frameIndex_, sessionCounter_);
            }
            ++frameIndex_;
            return buildFrame(mode_, sequence, session, payload);
        }

        Mode mode_;
        uint16_t sequence_ = 0x00a0;
        uint32_t legacySession_ = 0;
        uint16_t sessionCounter_ = 0x077a;
        uint16_t frameIndex_ = 0;
        int initStep_ = 0;
        bool pendingInitFrame_ = false;
        bool initInProgress_ = false;
        bool initialized_ = false;
        uint64_t generation_ = 0;
    };
};
