#ifndef ROLLERREVOLUTIONCOUNTER_H
#define ROLLERREVOLUTIONCOUNTER_H

#include <cstdint>

// Independent of the athlete's cadence. CSC event times wrap at 16 bits;
// crank counters are 16-bit and wheel counters 32-bit.
class RollerRevolutionCounter {
public:
    bool hasBaseline() const { return baseline; }
    bool isWheel() const { return wheelSource; }
    uint64_t revolutions() const { return sessionRevolutions; }
    double rpm() const { return rollerRpm; }

    void resetSession() { sessionRevolutions = 0; }
    void reconnect() {
        baseline = false;
        rollerRpm = 0.0;
    }

    bool expire(int64_t nowMs) {
        if (baseline && rollerRpm != 0.0 && nowMs - lastEventMs > 2000) {
            rollerRpm = 0.0;
            return true;
        }
        return false;
    }

    void update(uint32_t count, uint16_t eventTime, bool wheel, int64_t nowMs, bool active) {
        if (!baseline || wheelSource != wheel) {
            baseline = true;
            wheelSource = wheel;
            lastCount = count;
            lastEventTime = eventTime;
            lastEventMs = nowMs;
            rollerRpm = 0.0;
            return;
        }

        const uint32_t delta = wheel ? uint32_t(count - lastCount) : uint16_t(count - lastCount);
        if (!delta) {
            expire(nowMs);
            return;
        }

        const uint16_t ticks = uint16_t(eventTime - lastEventTime);
        const double seconds = (nowMs - lastEventMs) / 1000.0;
        // Allow a generous 3000 RPM plus two seconds of packet jitter.
        // Reject implausible counter resets rather than adding thousands of turns.
        const bool plausible = seconds >= 0.0 && delta <= (seconds + 2.0) * 50.0;
        if (plausible && active)
            sessionRevolutions += delta;

        // After a long idle period the 16-bit event clock may have wrapped
        // more than once. Keep the hardware count but wait for a fresh interval.
        const double candidate = ticks ? delta * 60.0 * 1024.0 / ticks : 0.0;
        rollerRpm = plausible && seconds < 60.0 && candidate <= 3000.0 ? candidate : 0.0;
        lastCount = count;
        lastEventTime = eventTime;
        lastEventMs = nowMs;
    }

private:
    bool baseline = false;
    bool wheelSource = false;
    uint32_t lastCount = 0;
    uint16_t lastEventTime = 0;
    int64_t lastEventMs = 0;
    uint64_t sessionRevolutions = 0;
    double rollerRpm = 0.0;
};

#endif
