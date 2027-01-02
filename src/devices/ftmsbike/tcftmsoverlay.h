#ifndef TCFTMSOVERLAY_H
#define TCFTMSOVERLAY_H

#include <cmath>

// An FTMS indication identifies the opcode but not the level. Retain the
// dispatched target, never the latest request. A timed-out response must
// be drained (or the connection reset) before another 04 can be attributed.
class TcResistanceAck {
  public:
    bool sent(int level) {
        if (waiting() || blocked())
            return false;
        active = level;
        return true;
    }
    void timeout() { active = -1; draining = true; confirmed = false; }
    bool waiting() const { return active >= 0; }
    bool blocked() const { return draining; }
    bool canLearn() const { return confirmed && !waiting() && !draining; }
    int finish(bool success) {
        const int level = active;
        active = -1;
        draining = false;
        confirmed = success && level >= 1;
        return confirmed ? level : -1;
    }

  private:
    int active = -1;
    bool draining = false;
    bool confirmed = false;
};

// Model-specific power sanity checks for TC-prefix FTMS bikes. Generic FTMS
// parsing, BLE connection, and Control Point writes remain in ftmsbike.
class TcFtmsOverlay {
  public:
    bool acceptPower(double power, double cadence, int resistance, double targetPower) {
        // A single high sample is not a sprint. Require sustained evidence
        // and reject the repeated huge spikes observed at low ERG targets.
        const bool farAboveTarget = targetPower > 0 && power >= targetPower * 2.5 &&
                                    power - targetPower >= 100.0;
        const bool jump = lastPositivePower > 0 && power >= lastPositivePower * 2.5 &&
                          power - lastPositivePower >= 100.0 && cadence <= lastPositiveCadence + 12.0 &&
                          (resistance <= lastPositiveResistance + 2 || farAboveTarget);
        if (!std::isfinite(power) || power < 0 || power > 2500 ||
            (power > 1000 && (cadence < 100 || farAboveTarget))) {
            count = 0;
            return false;
        }
        if (jump || (power > 1000 && lastPositivePower < 800)) {
            if (farAboveTarget || cadence <= 0) {
                count = 0;
                return false;
            }
            if (!count || std::abs(power - candidate) > candidate * 0.1 ||
                std::abs(cadence - candidateCadence) > 5 || resistance != candidateLevel) {
                candidate = power;
                candidateCadence = cadence;
                candidateLevel = resistance;
                count = 0;
            }
            if (++count < 3)
                return false;
        }
        count = 0;

        // Keep the positive baseline across a genuine pause (0 W) so the first
        // corrupt reading after resuming does not establish a new baseline.
        if (power > 0) {
            lastPositivePower = power;
            lastPositiveCadence = cadence;
            lastPositiveResistance = resistance;
        }
        return true;
    }

  private:
    double candidate = 0;
    double candidateCadence = 0;
    int candidateLevel = -1;
    int count = 0;
    double lastPositivePower = 0;
    double lastPositiveCadence = 0;
    int lastPositiveResistance = -1;
};

#endif // TCFTMSOVERLAY_H
