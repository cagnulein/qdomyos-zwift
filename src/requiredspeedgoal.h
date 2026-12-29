#pragma once
#include <algorithm>
#include <cmath>

namespace requiredspeedgoal {
constexpr double milesPerKm = 0.621371;
inline bool validGoal(double averageKmh, int minutes) {
    return std::isfinite(averageKmh) && averageKmh > 0.0 && averageKmh <= 1000.0 &&
           minutes >= 1 && minutes <= 1439; // QTime elapsed cannot represent a full day
}
enum class State { Running, TimeUp, Invalid };
struct Result { State state; double kmh; };
inline Result calculate(double averageKmh, int minutes, double elapsedSeconds, double distanceKm) {
    if (!validGoal(averageKmh, minutes) || !std::isfinite(elapsedSeconds) || elapsedSeconds < 0 ||
        !std::isfinite(distanceKm) || distanceKm < 0)
        return {State::Invalid, 0.0};
    const double remaining = minutes * 60.0 - elapsedSeconds;
    if (remaining <= 0.0)
        return {State::TimeUp, 0.0};
    return {State::Running, std::max(0.0, averageKmh * minutes / 60.0 - distanceKm) * 3600.0 / remaining};
}
inline double displaySpeed(double kmh, bool miles) { return miles ? kmh * milesPerKm : kmh; }
}
