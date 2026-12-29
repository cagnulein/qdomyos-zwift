#ifndef WORKOUTPREVIEWDURATION_H
#define WORKOUTPREVIEWDURATION_H

#include <algorithm>
#include <cmath>

namespace workoutpreview {

// Display-only estimate. Distance is in km and target speed is in km/h.
// Do not alter the actual duration of a distance- or event-controlled step.
inline int rowSeconds(int explicitSeconds, double distanceKm, double speedKmh, bool blocking) {
    if (explicitSeconds > 0)
        return explicitSeconds;
    if (blocking || !std::isfinite(distanceKm) || !std::isfinite(speedKmh) ||
        distanceKm <= 0.0 || speedKmh <= 0.0)
        return 0;

    const double seconds = distanceKm / speedKmh * 3600.0;
    // Keep an invalid or extremely slow target from allocating unbounded
    // per-second chart data. QTime-based timed rows are also under 24 hours.
    if (!std::isfinite(seconds) || seconds >= 86400.0)
        return 0;
    return std::max(1, static_cast<int>(std::round(seconds)));
}

} // namespace workoutpreview

#endif // WORKOUTPREVIEWDURATION_H
