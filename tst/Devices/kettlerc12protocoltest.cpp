// Standalone protocol regression test, including byte sequences captured from
// Kinomap controlling an ERGO C12. Run from the repository root with:
// g++ -std=c++11 -Wall -Wextra -Werror tst/Devices/kettlerc12protocoltest.cpp -o /tmp/kettlerc12protocoltest && /tmp/kettlerc12protocoltest

#include "../../src/devices/kettlerc12bike/kettlerc12protocol.h"

#include <cassert>
#include <cstdint>

static void check(int watts, uint8_t low, uint8_t high) {
    const auto value = KettlerC12Protocol::encodeTargetPower(watts);
    assert(value.size() == 2);
    assert(value[0] == low);
    assert(value[1] == high);
}

int main() {
    using KettlerC12Protocol::matchesDeviceName;
    assert(matchesDeviceName("C12"));
    assert(matchesDeviceName("c12"));
    assert(matchesDeviceName("ERGO C12"));
    assert(matchesDeviceName("Ergo C12 1234"));
    assert(matchesDeviceName("kettler c12"));
    assert(matchesDeviceName("KETTLER C12 1234"));
    assert(!matchesDeviceName("C123"));
    assert(!matchesDeviceName("C12 sensor"));
    assert(!matchesDeviceName("RACER S"));
    assert(!matchesDeviceName("TOUR 600"));
    assert(!matchesDeviceName(""));

    // Ray's log: native resistance 1 and speed 9.9 km/h (63 00).
    // Only the single-byte native level is valid resistance telemetry.
    uint8_t level = 0;
    const uint8_t resistance[] = {0x01};
    const uint8_t idle[] = {0x00};
    const uint8_t speed[] = {0x63, 0x00};
    const uint8_t invalidLevel[] = {0x63};
    assert(KettlerC12Protocol::decodeNativeResistance(resistance, 1, level) && level == 1);
    assert(!KettlerC12Protocol::decodeNativeResistance(speed, 2, level) && level == 1);
    assert(!KettlerC12Protocol::decodeNativeResistance(invalidLevel, 1, level) && level == 1);
    assert(!KettlerC12Protocol::decodeNativeResistance(nullptr, 1, level));
    assert(KettlerC12Protocol::decodeNativeResistance(idle, 1, level) && level == 0);
    KettlerC12Protocol::TelemetrySource telemetry;
    assert(telemetry.useStandardPower());
    telemetry.observeNativePower();
    assert(!telemetry.useStandardPower());
    telemetry.reset();
    assert(telemetry.useStandardPower());

    assert(KettlerC12Protocol::targetPowerHandle == 0x0042);
    check(25, 0x19, 0x00);
    check(50, 0x32, 0x00);
    check(100, 0x64, 0x00);
    check(105, 0x69, 0x00);
    check(250, 0xfa, 0x00);
    check(300, 0x2c, 0x01);
    check(600, 0xf4, 0x01); // clamp at 500 W
    check(0, 0x00, 0x00);
    check(-1, 0x00, 0x00);

    // A pending command or Stop must always win over connection priming.
    using KettlerC12Protocol::shouldPrimeTarget;
    assert(KettlerC12Protocol::initialTargetPowerWatts == 25);
    assert(shouldPrimeTarget(true, false, -1, -1, -1, -1));
    assert(!shouldPrimeTarget(false, false, -1, -1, -1, -1));
    assert(!shouldPrimeTarget(true, true, -1, -1, -1, -1));
    assert(!shouldPrimeTarget(true, false, 47, -1, -1, -1));
    assert(!shouldPrimeTarget(true, false, 0, -1, -1, -1));
    assert(!shouldPrimeTarget(true, false, -1, 1, -1, -1));
    assert(!shouldPrimeTarget(true, false, -1, -1, 1, -1));
    assert(!shouldPrimeTarget(true, false, -1, -1, -1, 1));

    // Challenge is interpreted as a big-endian integer; the C12 table
    // maps every 16-bit index to one 16-byte response.
    const uint8_t capturedChallenge[] = {0x3e, 0x7c};
    const uint8_t differentChallenge[] = {0x3e, 0x7d};
    const uint8_t reversedChallenge[] = {0x7c, 0x3e};
    const uint8_t lowestChallenge[] = {0x00, 0x00};
    const uint8_t highestChallenge[] = {0xff, 0xff};
    const uint8_t shortestChallenge[] = {0x7c};
    const uint8_t tooLongChallenge[] = {0x00, 0x3e, 0x7c};
    uint16_t index = 0;

    assert(KettlerC12Protocol::challengeIndex(capturedChallenge, 2, index) && index == 0x3e7c);
    assert(KettlerC12Protocol::challengeIndex(reversedChallenge, 2, index) && index == 0x7c3e);
    assert(KettlerC12Protocol::challengeIndex(lowestChallenge, 2, index) && index == 0);
    assert(KettlerC12Protocol::challengeIndex(highestChallenge, 2, index) && index == 0xffff);
    assert(KettlerC12Protocol::challengeIndex(differentChallenge, 2, index) && index == 0x3e7d);
    assert(!KettlerC12Protocol::challengeIndex(shortestChallenge, 1, index));
    assert(!KettlerC12Protocol::challengeIndex(tooLongChallenge, 3, index));
    assert(!KettlerC12Protocol::challengeIndex(capturedChallenge, 0, index));
    assert(!KettlerC12Protocol::challengeIndex(capturedChallenge, 5, index));
    assert(!KettlerC12Protocol::challengeIndex(nullptr, 2, index));

    std::array<uint8_t, 16> handshake{};
    const char correctRow[] = "3E7C:4E0E079DE0E7BA9474AAAB503C5F4CC3";
    assert(KettlerC12Protocol::parseSecurityRow(correctRow, sizeof(correctRow) - 1,
                                                 0x3e7c, handshake));
    assert(handshake[0] == 0x4e && handshake[1] == 0x0e);
    assert(handshake[14] == 0x4c && handshake[15] == 0xc3);

    const char crlfRow[] = "3e7c:4e0e079de0e7ba9474aaab503c5f4cc3\r";
    assert(KettlerC12Protocol::parseSecurityRow(crlfRow, sizeof(crlfRow) - 1, 0x3e7c, handshake));
    assert(!KettlerC12Protocol::parseSecurityRow(correctRow, sizeof(correctRow) - 1,
                                                  0x3e7d, handshake));
    assert(!KettlerC12Protocol::parseSecurityRow("3E7C:DEADBEEF", 13, 0x3e7c, handshake));
    const char invalidHex[] = "3E7C:4E0E079DE0E7BA9474AAAB503C5F4CCZ";
    assert(!KettlerC12Protocol::parseSecurityRow(invalidHex, sizeof(invalidHex) - 1,
                                                  0x3e7c, handshake));

    // Fixed-response replay must never be used in place of table lookup.
    assert(handshake[0] == 0x4e && handshake[15] == 0xc3);

    assert(KettlerC12Protocol::encodeResistanceLevel(-1) == 1);
    assert(KettlerC12Protocol::encodeResistanceLevel(1) == 1);
    assert(KettlerC12Protocol::encodeResistanceLevel(11) == 11);
    assert(KettlerC12Protocol::encodeResistanceLevel(20) == 20);
    assert(KettlerC12Protocol::encodeResistanceLevel(90) == 20);
}

