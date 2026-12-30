#ifndef FITPROWORKOUTSTATE_H
#define FITPROWORKOUTSTATE_H

#include <cmath>

enum class FitProInitialWorkoutState {
    None,
    Paused,
    Stopped,
};

inline FitProInitialWorkoutState fitproInitialWorkoutState(int previousState, int currentState) {
    if (previousState != 0) return FitProInitialWorkoutState::None;
    if (currentState == 4) return FitProInitialWorkoutState::Paused;
    if (currentState == 1 || currentState == 5) return FitProInitialWorkoutState::Stopped;
    return FitProInitialWorkoutState::None;
}

// Use the already calibrated workout distance and active workout timer. No
// sampling-frequency bias, new setting or additional distance accumulation.
inline double workoutDistanceExcludedDuringPause(double incrementKm, bool paused) {
    return paused && std::isfinite(incrementKm) && incrementKm > 0.0 ? incrementKm : 0.0;
}

inline double workoutAverageSpeedFromTotals(double distanceKm, double elapsedSeconds, double excludedDistanceKm = 0.0) {
    if (!std::isfinite(distanceKm) || !std::isfinite(elapsedSeconds) || !std::isfinite(excludedDistanceKm) ||
        excludedDistanceKm < 0.0 || distanceKm <= excludedDistanceKm || elapsedSeconds <= 0.0)
        return 0.0;
    const double average = (distanceKm - excludedDistanceKm) / elapsedSeconds * 3600.0;
    return std::isfinite(average) ? average : 0.0;
}

inline int workoutAveragePaceSeconds(double averageKmh, bool miles) {
    if (!std::isfinite(averageKmh) || averageKmh <= 0.0)
        return 0;
    const double speed = averageKmh * (miles ? 0.621371 : 1.0);
    const double seconds = 3600.0 / speed;
    // Match the tile's existing m:ss range; unrepresentable paces are shown as a dash.
    if (!std::isfinite(seconds) || seconds < 1.0 || seconds >= 3599.5)
        return 0;
    return static_cast<int>(std::lround(seconds));
}

#endif  // FITPROWORKOUTSTATE_H
