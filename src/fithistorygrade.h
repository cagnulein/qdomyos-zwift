#ifndef FITHISTORYGRADE_H
#define FITHISTORYGRADE_H

#include <cmath>
#include <deque>
#include <limits>

// History-only grade estimate. Distance and altitude are metres, grade is percent.
// A 20 m rolling window (10 m minimum) reduces FIT altitude quantization noise; no interpolation across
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
            while (samples.size() > 1 && distance - samples[1].distance >= 20.0)
                samples.pop_front();
            const double delta = distance - samples.front().distance;
            samples.push_back({distance, altitude});
            if (delta >= 10.0) {
                // Least-squares slope of the whole distance window rather than its
                // two endpoints: quantized altitude steps otherwise create a sawtooth
                // even at a constant treadmill incline. Use local coordinates for stability.
                double sx = 0, sy = 0, sxx = 0, sxy = 0;
                for (const Sample &sample : samples) {
                    const double x = sample.distance - samples.front().distance;
                    const double y = sample.altitude - samples.front().altitude;
                    sx += x;
                    sy += y;
                    sxx += x * x;
                    sxy += x * y;
                }
                const double n = static_cast<double>(samples.size());
                const double denominator = n * sxx - sx * sx;
                if (denominator > 0)
                    estimated = 100.0 * (n * sxy - sx * sy) / denominator;
            }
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
