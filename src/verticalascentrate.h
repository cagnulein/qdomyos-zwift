#ifndef VERTICALASCENTRATE_H
#define VERTICALASCENTRATE_H

#include <cmath>
#include <limits>

// Instantaneous Vertical Ascent in meters/hour. Speed is km/h, grade is percent.
inline double instantaneousVam(double speedKmh, double gradePercent, bool paused) {
    if (paused || !std::isfinite(speedKmh) || !std::isfinite(gradePercent) ||
        speedKmh <= 0 || gradePercent <= 0)
        return 0.0;
    return speedKmh * gradePercent * 10.0;
}

// Session average includes all moving time (flat/downhill too), but not pauses.
inline double averageVam(double positiveAscentMeters, double movingSeconds) {
    if (!std::isfinite(positiveAscentMeters) || !std::isfinite(movingSeconds) ||
        positiveAscentMeters <= 0 || movingSeconds <= 0)
        return 0.0;
    return positiveAscentMeters * 3600.0 / movingSeconds;
}

// Estimated remaining seconds at the current VAM. -1 denotes no reliable estimate.
// Round up so an unfinished interval never shows zero time left.
inline int elevationEtaSeconds(double targetMeters, double progressMeters, double vamMetersPerHour) {
    if (!std::isfinite(targetMeters) || !std::isfinite(progressMeters) ||
        !std::isfinite(vamMetersPerHour) || targetMeters <= 0 || progressMeters < 0 ||
        vamMetersPerHour <= 0)
        return -1;
    if (progressMeters >= targetMeters)
        return 0;
    const double seconds = std::ceil((targetMeters - progressMeters) / vamMetersPerHour * 3600.0);
    if (!std::isfinite(seconds) || seconds > std::numeric_limits<int>::max())
        return -1;
    return seconds < 1 ? 1 : static_cast<int>(seconds);
}

#endif // VERTICALASCENTRATE_H
