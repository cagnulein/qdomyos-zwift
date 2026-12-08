#pragma once

#include <cstdlib>
#include <map>

namespace FitProErgControl {
// Zwift can interleave SIM frames with its periodic target-power writes. A finite
// lease based only on real app targets lets normal SIM resume when those stop.
// Never renew this lease from QZ's own target-power retransmissions.
inline bool protectFromSimulation(bool s22iSoftwareErg, bool autoResistance, long long appPowerAgeMs) {
    constexpr long long leaseMs = 10000;
    return s22iSoftwareErg && autoResistance && appPowerAgeMs >= 0 && appPowerAgeMs < leaseMs;
}

// Use only actual observed resistance levels near the requested cadence. Never let an
// unlearned level inherit a different level's watts or let zero-resistance startup data
// influence ERG. Return -1 when there is no meaningful local coverage.
template <typename Points>
int learnedResistance(const Points &points, int cadence, int watts, int maxResistance) {
    if (cadence <= 0 || watts <= 0 || maxResistance <= 0)
        return -1;
    struct Sample { int cadenceDistance; int watts; };
    std::map<int, Sample> byResistance;
    for (const auto &point : points) {
        const int r = point.resistance;
        const int distance = std::abs(static_cast<int>(point.cadence) - cadence);
        if (r <= 0 || r > maxResistance || point.wattage == 0 || distance > 5)
            continue;
        auto it = byResistance.find(r);
        if (it == byResistance.end() || distance < it->second.cadenceDistance)
            byResistance[r] = {distance, static_cast<int>(point.wattage)};
    }
    int best = -1, bestError = 65536;
    bool below = false, above = false;
    for (const auto &entry : byResistance) {
        const int measured = entry.second.watts;
        below = below || measured <= watts;
        above = above || measured >= watts;
        const int error = std::abs(measured - watts);
        if (error < bestError) {
            bestError = error;
            best = entry.first;
        }
    }
    // A close observed point is usable on its own. Otherwise require bracketing
    // observations to avoid blindly choosing an edge of a partially learned table.
    return (bestError <= 10 || (below && above)) ? best : -1;
}
}
