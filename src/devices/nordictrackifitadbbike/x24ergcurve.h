#ifndef X24ERGCURVE_H
#define X24ERGCURVE_H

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

} // namespace x24ergcurve

#endif // X24ERGCURVE_H
