#ifndef X24ERGCURVE_H
#define X24ERGCURVE_H

#include <algorithm>
#include <cmath>
#include <limits>

namespace x24ergcurve {

// NordicTrack X24 Gen 7 (EBNT02425), native iFIT workout at 0% incline.
// Rows are resistance 1, 3, 5, 7, 9, 11, 13; columns are 70, 80, 90 rpm.
constexpr int measuredWatts[][3] = {
    {26, 32, 39},
    {30, 37, 46},
    {35, 43, 53},
    {48, 60, 75},
    {63, 80, 99},
    {88, 111, 135},
    {116, 147, 181},
};

inline int closestResistance(double cadence, int watts) {
    if (!std::isfinite(cadence) || cadence < 70 || cadence > 90 || watts <= 0) {
        return 0;
    }

    const int column = cadence < 80 ? 0 : 1;
    const double fraction = (cadence - (70 + 10 * column)) / 10.0;
    int closest = 1;
    double smallestDifference = std::numeric_limits<double>::max();
    double previousEstimate = 0;

    for (int row = 0; row < 7; ++row) {
        const double estimate = measuredWatts[row][column] +
            fraction * (measuredWatts[row][column + 1] - measuredWatts[row][column]);
        const int resistance = 1 + row * 2;
        if (row > 0) {
            const double difference = std::abs((previousEstimate + estimate) / 2.0 - watts);
            if (difference < smallestDifference) {
                smallestDifference = difference;
                closest = resistance - 1;
            }
        }
        const double difference = std::abs(estimate - watts);
        if (difference < smallestDifference) {
            smallestDifference = difference;
            closest = resistance;
        }
        previousEstimate = estimate;
    }
    return closest;
}

// Match the five-second feedback average after a resistance change.
constexpr int settlingMs = 5000;

inline double estimatedWatts(double cadence, int resistance) {
    if (!std::isfinite(cadence) || cadence < 70 || cadence > 90 ||
        resistance < 1 || resistance > 13) {
        return 0;
    }
    const int column = cadence < 80 ? 0 : 1;
    const double fraction = (cadence - (70 + 10 * column)) / 10.0;
    const int row = (resistance - 1) / 2;
    const double lower = measuredWatts[row][column] +
        fraction * (measuredWatts[row][column + 1] - measuredWatts[row][column]);
    if (resistance % 2 != 0) {
        return lower;
    }
    const double upper = measuredWatts[row + 1][column] +
        fraction * (measuredWatts[row + 1][column + 1] - measuredWatts[row + 1][column]);
    return (lower + upper) / 2.0;
}

struct ResistanceStep {
    int from;
    int to;
    int watts;
    double cadence;
};

inline int nextResistance(double cadence, bool levelIncline, int target, int measured,
                          int current, int limit, double increaseDeadband, double decreaseDeadband,
                          const ResistanceStep &lastStep = {}) {
    if (!std::isfinite(cadence) || cadence < 30 || target <= 0 ||
        measured <= 0 || current < 1 || limit < 1) {
        return current;
    }
    const int direction = target > measured ? 1 : target < measured ? -1 : 0;
    if (direction == 0 || (direction > 0 && (cadence < 50 || current >= limit)) ||
        (direction < 0 && current <= 1)) {
        return current;
    }
    const int next = current + direction;
    double deadband = direction > 0 ? increaseDeadband : decreaseDeadband;
    if (levelIncline) {
        const double currentEstimate = estimatedWatts(cadence, current);
        const double nextEstimate = estimatedWatts(cadence, next);
        if (currentEstimate > 0 && nextEstimate > 0) {
            // Suppress hunting between discrete levels near the target, but
            // never widen the configured deadband by more than this small tolerance.
            const double halfStep = std::abs(nextEstimate - currentEstimate) / 2.0;
            deadband = std::max(deadband, std::min(8.0, halfStep + 1.0));
        }

        // Use the previous measured level when the two steps straddle the target
        // at similar cadence, including levels outside the preset curve.
        if (lastStep.from == next && lastStep.to == current &&
            std::abs(cadence - lastStep.cadence) <= 2.0 &&
            (direction > 0 ? lastStep.watts > target : lastStep.watts < target)) {
            const double previousError = std::abs(lastStep.watts - target);
            deadband = std::max(deadband, std::min(8.0, previousError + 2.0));
        }
    }
    return std::abs(target - measured) > deadband ? next : current;
}

// On a genuine target transition, use the calibrated feed-forward estimate
// to approach the new load in bounded steps. Fine feedback still decides
// direction and whether a correction is necessary.
constexpr int maxTransitionStep = 5;

inline int transitionResistance(double cadence, bool levelIncline, int target,
                                int current, int limit, int fineNext) {
    if (!levelIncline || current < 1 || current > 13 ||
        current > limit || std::abs(fineNext - current) != 1) {
        return fineNext;
    }
    const int predicted = closestResistance(cadence, target);
    if (predicted <= 0) {
        return fineNext;
    }
    const int destination = std::min(predicted, limit);
    const int delta = destination - current;
    // Do not contradict the measured feedback or extrapolate the curve.
    if (std::abs(delta) <= 1 || (delta > 0) != (fineNext > current)) {
        return fineNext;
    }
    return current + std::max(-maxTransitionStep, std::min(maxTransitionStep, delta));
}

} // namespace x24ergcurve

#endif // X24ERGCURVE_H
