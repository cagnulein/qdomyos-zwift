#include "src/devices/schwinn170bike/schwinn170protocol.h"
#include <cassert>
#include <cmath>

using namespace Schwinn170Protocol;

static void near(double actual, double expected) {
    assert(std::fabs(actual - expected) < 0.00001);
}

int main() {
    // Real #1957 capture, Jan 5 2024: the console reported approximately 70 rpm.
    const uint8_t workoutA[] = {0x11,0x20,0x00,0x00,0xf3,0x0e,0x00,0xc0,0xaa,0x6a,0x26,0x97,0x20,0x00,0x00,0x00,0x04};
    const uint8_t workoutB[] = {0x11,0x20,0x00,0x20,0xf3,0x0e,0x00,0x80,0xa4,0x6b,0x95,0x25,0x21,0x00,0x00,0x00,0x04};
    Workout a, b;
    assert(decodeWorkout(workoutA, sizeof(workoutA), a));
    assert(decodeWorkout(workoutB, sizeof(workoutB), b));
    assert(a.level == 4 && b.level == 4);
    assert(b.cranks256 - a.cranks256 == 32);
    CadenceTracker tracker;
    double rpm = 0;
    uint16_t revolutions = 0;
    assert(!tracker.update(a, rpm, revolutions));
    assert(tracker.update(b, rpm, revolutions));
    near(rpm, 7680.0 / 250.0); // 0x6ba4 - 0x6aaa = 250 ticks.
    assert(revolutions == 0);
    assert(!tracker.update(b, rpm, revolutions)); // duplicate
    assert(!decodeWorkout(workoutA, sizeof(workoutA)-1, a));
    uint8_t unrelated[17] = {};
    assert(!decodeWorkout(unrelated, sizeof(unrelated), a));

    // Real clock rollover from the same capture (0xffd9 -> 0x003d).
    const uint8_t rollA[] = {0x11,0x20,0x00,0x00,0x1d,0x0f,0x00,0x00,0xd9,0xff,0x8a,0xa6,0x97,0x00,0x00,0x00,0x04};
    const uint8_t rollB[] = {0x11,0x20,0x00,0x20,0x1d,0x0f,0x00,0x00,0x3d,0x00,0x20,0xfb,0x97,0x00,0x00,0x00,0x04};
    assert(decodeWorkout(rollA, sizeof(rollA), a));
    assert(decodeWorkout(rollB, sizeof(rollB), b));
    tracker.reset();
    assert(!tracker.update(a, rpm, revolutions));
    assert(tracker.update(b, rpm, revolutions));
    near(rpm, 76.8);

    // Synthetic crank counter rollover, dropped packet, bad delta, and restart.
    a.cranks256 = 0xffffe0;
    a.clock = 100;
    b.cranks256 = 0;
    b.clock = 200;
    tracker.reset();
    assert(!tracker.update(a, rpm, revolutions));
    assert(tracker.update(b, rpm, revolutions));
    near(rpm, 76.8);
    assert(revolutions == 1);
    b.cranks256 = 64;
    b.clock = 400;
    assert(tracker.update(b, rpm, revolutions));
    near(rpm, 76.8);
    b.cranks256 = 50000;
    ++b.clock;
    assert(!tracker.update(b, rpm, revolutions));
    tracker.reset();
    assert(!tracker.update(b, rpm, revolutions));
    b.cranks256 += 32;
    b.clock += 100;
    assert(tracker.update(b, rpm, revolutions));
    near(rpm, 76.8);
    b.cranks256 += 32;
    b.clock += 3000;
    assert(!tracker.update(b, rpm, revolutions));

    // Independent Schwinn tester packets published by louiskl (Upcycle).
    // Build 9 level 11, and Build 7 level 4, respectively:
    // https://github.com/louiskl/upcycle-source/blob/7bde8ba19e168ef1280deb07f9e19f82e4009065/PitPatBridgeTests/BetaDriverTests.swift
    // https://github.com/louiskl/upcycle-source/blob/03f17bfbc3a77158acb81c0a48343c97f2c4444c/PitPatBridgeTests/BetaDriverTests.swift
    const uint8_t testerA[] = {0x11,0x20,0x00,0x20,0x8a,0x01,0x00,0xa0,0x54,0x76,0xb0,0x3e,0x81,0x05,0x00,0x00,0x0b};
    const uint8_t testerB[] = {0x11,0x20,0x00,0x40,0x8a,0x01,0x00,0x78,0xbf,0x76,0xc8,0xb4,0x81,0x05,0x00,0x00,0x0b};
    const uint8_t testerC[] = {0x11,0x20,0x00,0x40,0x2d,0x00,0x00,0x2b,0xc0,0xc3,0x0a,0x64,0x73,0x00,0x00,0x00,0x04};
    assert(decodeWorkout(testerA, sizeof(testerA), a));
    assert(decodeWorkout(testerB, sizeof(testerB), b));
    assert(a.level == 11 && b.level == 11);
    assert(b.cranks256 - a.cranks256 == 32);
    assert(static_cast<uint16_t>(b.clock - a.clock) == 107);
    tracker.reset();
    assert(!tracker.update(a, rpm, revolutions));
    assert(tracker.update(b, rpm, revolutions));
    near(rpm, 7680.0 / 107.0);
    uint8_t wrongLevel[20] = {};
    wrongLevel[18] = 12; // synthetic reproduction of the invalid-marker level report
    uint8_t rejectedLevel = 11;
    assert(!decodeFallbackLevel(wrongLevel, sizeof(wrongLevel), rejectedLevel));
    assert(rejectedLevel == 11);
    assert(decodeWorkout(testerC, sizeof(testerC), a));
    assert(a.level == 4 && a.cranks256 == 0x2d40 && a.clock == 0xc3c0);
    tracker.reset();
    assert(!tracker.update(a, rpm, revolutions));

    // Real motion and level packets from #1957 and #3220.
    uint8_t motionA[] = {0x6c,0xf0,0x61,0xba,0x03,0x60,0x53,0x0a,0x3d,0x00,0x00,0x3e,0x03,0x00};
    const uint8_t motionB[] = {0x89,0x64,0x61,0xc9,0x00,0x60,0x21,0x01,0x3d,0x00,0x00,0x3e,0x00,0x00};
    Motion motion;
    assert(decodeMotion(motionA, sizeof(motionA), motion));
    near(motion.speedKph, 9.54 * 1.609344);
    near(motion.watts, 26.43);
    assert(decodeMotion(motionB, sizeof(motionB), motion));
    near(motion.speedKph, 2.01 * 1.609344);
    near(motion.watts, 2.89);
    motionA[2] = 0x60;
    assert(!decodeMotion(motionA, sizeof(motionA), motion));
    motionA[2] = 0x61;
    motionA[5] = 0x61;
    assert(!decodeMotion(motionA, sizeof(motionA), motion));
    assert(!decodeMotion(motionB, sizeof(motionB)-1, motion));

    // Repeated nonzero motion notifications during a console pause must not
    // revive stale speed/watts or add distance. Synthetic host timing uses
    // the same gating and integration helpers as the production driver.
    assert(decodeMotion(motionB, sizeof(motionB), motion));
    assert(!workoutActive(-1));
    assert(workoutActive(0) && workoutActive(2499));
    assert(!workoutActive(2500) && !workoutActive(3000));
    double distance = 0;
    double beforePause = 0;
    bool previousActive = false;
    for (int64_t now = 0; now <= 6500; now += 100) {
        const int64_t age = now < 6000 ? now : now - 6000;
        const bool active = workoutActive(age);
        const Motion effective = effectiveMotion(motion, active);
        const int64_t elapsed = motionIntegrationMs(active, previousActive ? 100 : 0);
        distance += effective.speedKph * elapsed / 3600000.0;
        if (now == 2400)
            beforePause = distance;
        if (now >= 2500 && now < 6000) {
            near(effective.speedKph, 0);
            near(effective.watts, 0);
            near(distance, beforePause);
            assert(elapsed == 0);
        }
        if (now == 6000) {
            near(effective.speedKph, motion.speedKph);
            near(effective.watts, motion.watts);
            near(distance, beforePause); // no integration across the pause
            assert(elapsed == 0);
        }
        previousActive = active;
    }
    assert(distance > beforePause);
    assert(motionIntegrationMs(true, 2501) == 0);
    assert(motionIntegrationMs(true, -10) == 0);
    assert(motionIntegrationMs(false, 100) == 0);

    uint8_t hr[] = {0x6c,0x20,0x02,0x97,0x00,0x1f,0x28,0x01,0x19,0x00,0x39,0x01,0x3c,0x0e,0x00,0x5a,0x00,0x5c,0x04,0x5f};
    uint8_t level = 0;
    assert(decodeFallbackLevel(hr, sizeof(hr), level) && level == 4);
    hr[15] = 0;
    assert(!decodeFallbackLevel(hr, sizeof(hr), level));
    hr[15] = 0x5a;
    hr[18] = 26;
    assert(!decodeFallbackLevel(hr, sizeof(hr), level));
    assert(!validLevel(0) && validLevel(1) && validLevel(25) && !validLevel(26));
}
