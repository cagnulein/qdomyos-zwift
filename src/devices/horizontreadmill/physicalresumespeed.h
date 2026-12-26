#pragma once

#include <cmath>
#include <cstdint>

// For FS- treadmills: QZ pauses the belt; the console's physical Start may resume
// it at its minimum speed. Only restore after an acknowledged pause, a Start
// status and new positive belt telemetry. Values are motor speeds in km/h.
class PhysicalResumeSpeed {
public:
    void pauseRequested(double motorSpeed) {
        cancel();
        if (std::isfinite(motorSpeed) && motorSpeed > 0.0 && motorSpeed <= 22.0) {
            saved = motorSpeed;
            state = AwaitPause;
        }
    }
    void statusPause() { if (state == AwaitPause) state = Paused; }
    void statusResume(int64_t now) {
        if (state == Paused) { state = AwaitMotion; started = now; }
    }
    double motion(double motorSpeed, int64_t now, bool canControl, bool otherRequest) {
        if (state != AwaitMotion) return -1;
        if (!canControl || otherRequest || now < started || now - started > 15000) { cancel(); return -1; }
        if (!std::isfinite(motorSpeed) || motorSpeed <= 0.0) return -1;
        const double result = saved;
        cancel();
        return result;
    }
    void cancel() { state = Idle; saved = -1; started = -1; }
    bool pending() const { return state != Idle; }
    bool awaitingMotion() const { return state == AwaitMotion; }
private:
    enum State { Idle, AwaitPause, Paused, AwaitMotion } state = Idle;
    double saved = -1;
    int64_t started = -1;
};
