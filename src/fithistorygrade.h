#ifndef FITHISTORYGRADE_H
#define FITHISTORYGRADE_H

#include <cmath>
#include <deque>
#include <limits>

// History-only grade estimate. Distance and altitude are metres, grade is percent.
// A distance window reduces FIT altitude quantization noise; no interpolation across
// missing records or a reset of the distance counter.
class FitHistoryGrade {
public:
    double add(double distance, double altitude, double explicitGrade = missing()) {
        double estimated = missing();
        if (!std::isfinite(distance) || !std::isfinite(altitude)) {
            samples.clear();
        } else if (samples.empty() || distance < samples.back().distance) {
            samples.clear();
            samples.push_back({distance, altitude});
        } else if (distance > samples.back().distance) {
            while (samples.size() > 1 && distance - samples[1].distance >= 10.0)
                samples.pop_front();
            const double delta = distance - samples.front().distance;
            if (delta >= 10.0)
                estimated = 100.0 * (altitude - samples.front().altitude) / delta;
            samples.push_back({distance, altitude});
        }
        // An explicitly recorded grade is valid even while stopped.
        return std::isfinite(explicitGrade) ? explicitGrade : estimated;
    }

    static double missing() { return std::numeric_limits<double>::quiet_NaN(); }

private:
    struct Sample { double distance, altitude; };
    std::deque<Sample> samples;
};

#endif
