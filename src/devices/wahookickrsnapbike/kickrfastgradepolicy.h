#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>

// Scheduling only; the driver still owns the BLE write-completion gate.
// Wahoo grade replies echo the encoded grade, not a unique sequence number.
class KickrFastGradePolicy {
public:
    using Time = std::int64_t;
    enum Action { Skip, Wait, Send };
    struct Decision {
        Action action;
        Time delayMs;
        double grade;
        bool pulse;
    };

    static bool enabledFor(bool enabled, bool kickr, bool kickrBike, bool kickrSnap, bool withoutWheelDiameter) {
        return enabled && kickr && !kickrBike && !kickrSnap && withoutWheelDiameter;
    }

    void configureShiftFeedback(int intensityHundredths, int durationCentiseconds) {
        pulseIntensity = std::max(10, std::min(intensityHundredths, 100)) / 100.0;
        pulseHoldMs = 10 * std::max(10, std::min(durationCentiseconds, 200));
    }

    Decision decide(Time now, double terrain, double gear, bool feedback) {
        expireReplies(now);
        const bool shift = targetValid && gear != lastGear;
        const bool restoring = pulsePending && !shift;
        if (!shift && !restoring && targetValid &&
            std::abs(terrain - lastTerrain) < 0.05 - 1e-9)
            return {Skip, 0, 0.0, false};

        Time wait = sentBefore ? std::max<Time>(0, lastSend + 250 - now) : 0;
        if (restoring)
            wait = std::max(wait, pulseEnd - now);
        // A delayed device reply is a hint that another terrain update could
        // backlog the trainer. Shifts bypass this wait, and pulse restoration
        // has its own deadline based on the pulse's reply.
        if (!shift && !restoring && !pending.empty())
            wait = std::max(wait, lastSend + 1000 - now);
        if (wait > 0)
            return {Wait, wait, 0.0, false};

        const double delta = shift ? gear - lastGear : 0.0;
        const double pulse = feedback && shift
                                 ? std::copysign(std::min(pulseIntensity, std::abs(delta) * pulseIntensity), delta)
                                 : 0.0;
        return {Send, 0, terrain + gear + pulse, pulse != 0.0};
    }

    void sent(Time now, double terrain, double gear, bool pulse, std::uint16_t encodedGrade) {
        targetValid = true;
        lastTerrain = terrain;
        lastGear = gear;
        sentBefore = true;
        lastSend = now;
        pulsePending = pulse;
        pulseEnd = pulse ? now + pulseTimeoutMs : 0;
        expireReplies(now);
        // At most eight observations even if a trainer stops returning ACKs.
        if (pending.size() >= 8)
            pending.pop_front();
        pending.push_back({encodedGrade, now});
    }

    bool acknowledged(Time now, std::uint16_t encodedGrade) {
        expireReplies(now);
        for (auto it = pending.begin(); it != pending.end(); ++it) {
            if (it->grade == encodedGrade) {
                if (pulsePending && it->sentAt == lastSend && now < pulseEnd) {
                    // A timely reply starts the configured hold. Keep the existing
                    // 650 ms allowance for reply latency, including at the default duration.
                    const Time hardDeadline = lastSend + std::max<Time>(Time(pulseTimeoutMs), pulseHoldMs + 650);
                    pulseEnd = std::min(hardDeadline, now + pulseHoldMs);
                }
                pending.erase(it);
                return true;
            }
        }
        return false;
    }

    bool hasTarget() const { return targetValid; }
    bool hasPulse() const { return pulsePending; }

    void cancelTarget() {
        targetValid = false;
        pulsePending = false;
        pulseEnd = 0;
        pending.clear();
    }

    void reset() {
        cancelTarget();
        sentBefore = false;
        lastSend = 0;
    }

private:
    static constexpr Time pulseTimeoutMs = 1000;

    struct PendingReply {
        std::uint16_t grade;
        Time sentAt;
    };

    void expireReplies(Time now) {
        while (!pending.empty() && now - pending.front().sentAt >= 3000)
            pending.pop_front();
    }

    bool targetValid = false;
    bool sentBefore = false;
    bool pulsePending = false;
    double lastTerrain = 0.0;
    double lastGear = 0.0;
    Time lastSend = 0;
    Time pulseEnd = 0;
    double pulseIntensity = 0.35;
    Time pulseHoldMs = 350;
    std::deque<PendingReply> pending;
};
