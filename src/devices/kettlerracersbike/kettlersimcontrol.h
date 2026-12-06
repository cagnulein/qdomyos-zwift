#ifndef KETTLERSIMCONTROL_H
#define KETTLERSIMCONTROL_H

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kettler {
inline double simSpeedFromCadence(double cadenceRpm, int64_t sampleAgeMs)
{
    constexpr int64_t cadenceTimeoutMs = 4000;
    if (!std::isfinite(cadenceRpm) || cadenceRpm <= 0.0 || sampleAgeMs < 0 || sampleAgeMs >= cadenceTimeoutMs) {
        return 0.0;
    }
    // Keep the console's wheel speed out of the load calculation. 90 rpm represents 27 km/h.
    return cadenceRpm * 0.3;
}

inline int limitSimPowerIncrease(int targetWatts, int previousWatts, int64_t elapsedMs)
{
    constexpr int initialPowerLimitWatts = 25;
    constexpr int powerIncreaseWattsPerSecond = 25;
    constexpr int64_t minimumIncreaseIntervalMs = 500;
    constexpr int64_t maximumIncreaseIntervalMs = 1000;

    if (previousWatts < 0) {
        return std::min(targetWatts, initialPowerLimitWatts);
    }
    if (targetWatts <= previousWatts) {
        return targetWatts;
    }
    if (elapsedMs < minimumIncreaseIntervalMs) {
        return previousWatts;
    }
    const int increase = static_cast<int>(std::min(elapsedMs, maximumIncreaseIntervalMs) *
                                          powerIncreaseWattsPerSecond / 1000);
    return std::min(targetWatts, previousWatts + increase);
}
}

#endif
