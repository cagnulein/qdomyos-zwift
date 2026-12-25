#ifndef PELOTONCLASSICMETRICS_H
#define PELOTONCLASSICMETRICS_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

// Android Classic only. Internal hold never changes the original public sample timestamp.
// Time arguments use Android elapsedRealtime, including the timestamp from the JNI snapshot.
class PelotonClassicMetrics {
  public:
    double watts = 0, cadence = 0, resistance = 0, speedKmh = 0;
    double distanceKm = 0, calories = 0;
    std::function<double(double)> caloriesPerMinute;
    unsigned crankDelta = 0;
    uint16_t crankEventTime = 0;
    bool isNew(const double *sample) const {
        return sample && (sample[4] != received || sample[5] != sequence);
    }
    bool active() const { return valid; }

    void update(const double *sample, int64_t now) {
        distanceKm = calories = 0;
        crankDelta = 0;
        int64_t start = lastTick < 0 ? now : lastTick;
        bool incoming = sample && sample[4] >= 0 && sample[4] <= now && sample[4] >= received;
        int64_t boundary = incoming ? std::max(start, static_cast<int64_t>(sample[4])) : now;
        integrate(start, std::min(now, boundary));
        if (incoming) {
            watts = sample[0]; cadence = sample[1]; resistance = sample[2]; speedKmh = sample[3] * 1.609344;
            received = static_cast<int64_t>(sample[4]);
            sequence = sample[5];
            valid = true;
            integrate(boundary, now);
        }
        if (received < 0 || now - received > 3000) {
            watts = cadence = resistance = speedKmh = 0;
            valid = false;
            fractionalCranks = 0;
        }
        if (cadence == 0) fractionalCranks = 0;
        lastTick = now;
    }

  private:
    int64_t lastTick = -1, received = -1;
    double sequence = -1;
    bool valid = false;
    double fractionalCranks = 0;

    void integrate(int64_t start, int64_t end) {
        if (!valid) return;
        end = std::min(end, received + 3000);
        if (end <= start) return;
        double seconds = (end - start) / 1000.0;
        distanceKm += speedKmh * seconds / 3600.0;
        if (watts > 0 && caloriesPerMinute) calories += caloriesPerMinute(watts) * seconds / 60.0;
        if (cadence > 0) {
            fractionalCranks += cadence * seconds / 60.0;
            unsigned turns = static_cast<unsigned>(std::floor(fractionalCranks + 1e-9));
            fractionalCranks = std::max(0.0, fractionalCranks - turns);
            crankDelta += turns;
            if (turns) {
                double lastTurnMs = end - fractionalCranks * 60000.0 / cadence;
                crankEventTime = static_cast<uint16_t>(static_cast<uint64_t>(lastTurnMs * 1.024));
            }
        }
    }
};
#endif
