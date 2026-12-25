#ifndef FTMSSTROKELENGTH_H
#define FTMSSTROKELENGTH_H

#include <cmath>

// FTMS Rower Data does not contain physical drive length. Estimate virtual
// metres travelled per stroke from matching distance and stroke-count deltas.
class FtmsStrokeLengthEstimator {
public:
    struct Sample {
        bool updated = false;
        double metres = 0.0;
    };

    void reset() { initialized = false; }

    Sample observe(bool countPresent, double count, double distanceKm, bool active) {
        if (!std::isfinite(count) || count < 0 ||
            !std::isfinite(distanceKm) || distanceKm < 0) {
            reset();
            return {true, 0.0};
        }

        // A distance-only continuation must never establish a count baseline.
        if (!initialized) {
            if (countPresent)
                rebase(count, distanceKm);
            return {true, 0.0};
        }

        if (!active || count < previousCount || distanceKm < previousDistanceKm) {
            // Console reset, wrap, or idle: never divide across the boundary.
            rebase(count, distanceKm);
            return {true, 0.0};
        }

        // FTMS can split stroke count and total distance across notifications.
        // Wait until both advance before publishing; duplicates must not add
        // samples to the tile's average/max statistics.
        if (count <= previousCount || distanceKm <= previousDistanceKm)
            return {};

        const double metres = (distanceKm - previousDistanceKm) * 1000.0 /
                              (count - previousCount);
        rebase(count, distanceKm);
        return {true, std::isfinite(metres) && metres > 0 ? metres : 0.0};
    }

private:
    void rebase(double count, double distanceKm) {
        previousCount = count;
        previousDistanceKm = distanceKm;
        initialized = true;
    }

    bool initialized = false;
    double previousCount = 0.0;
    double previousDistanceKm = 0.0;
};

#endif // FTMSSTROKELENGTH_H
