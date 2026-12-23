#ifndef PELOTONCLASSICQTMETRICS_H
#define PELOTONCLASSICQTMETRICS_H
#include "pelotonclassicmetrics.h"
#include "metric.h"

// The Android consumer and Qt regression tests share the same assignment boundary.
// A held sample contributes elapsed time, never another statistical observation.
inline bool consumePelotonClassicSnapshot(PelotonClassicMetrics &state, const double *sample,
                                         int64_t now, double weight, metric &power,
                                         metric &cadence, metric &resistance, metric &speed) {
    const bool useSensor = sample || state.active();
    const bool wasActive = state.active();
    double adjusted[6];
    if (state.isNew(sample)) {
        power = sample[0]; cadence = sample[1]; resistance = sample[2];
        speed = sample[3] * 1.609344;
    }
    if (sample) {
        std::copy(sample, sample + 6, adjusted);
        adjusted[0] = power.value();
        adjusted[3] = speed.value() / 1.609344;
        sample = adjusted;
    }
    state.caloriesPerMinute = [weight](double watts) { return metric::cyclingCaloriesPerMinute(watts, weight); };
    state.update(sample, now);
    if (wasActive && !state.active()) {
        power = 0; cadence = 0; resistance = 0; speed = 0;
    }
    return useSensor;
}
#endif
