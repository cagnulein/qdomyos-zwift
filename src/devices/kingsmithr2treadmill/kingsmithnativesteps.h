#ifndef KINGSMITHNATIVESTEPS_H
#define KINGSMITHNATIVESTEPS_H

#include <cmath>
#include <cstdint>

// RunningSteps is an absolute console counter, not a workout total.
// Keep the counter baseline separate from QZ's session-offset metric.
class KingsmithNativeSteps {
  public:
    struct Sample {
        double delta = 0;
        double cadence = 0;
    };

    Sample update(double counter, std::int64_t nowMs, bool recording, bool moving) {
        Sample result;
        if (!std::isfinite(counter) || counter < 0 || std::floor(counter) != counter)
            return result;

        if (m_previous >= 0 && counter >= m_previous) {
            const double delta = counter - m_previous;
            const auto elapsedMs = nowMs - m_previousMs;
            if (recording && m_wasRecording)
                result.delta = delta;
            if (moving && elapsedMs > 0) {
                const double cadence = delta * 60000.0 / elapsedMs;
                if (cadence <= 255)
                    result.cadence = cadence;
            }
        }

        // A lower counter is a new baseline (console reset), not a negative delta.
        m_previous = counter;
        m_previousMs = nowMs;
        m_wasRecording = recording;
        return result;
    }

    void reset() {
        m_previous = -1;
        m_previousMs = 0;
        m_wasRecording = false;
    }

  private:
    double m_previous = -1;
    std::int64_t m_previousMs = 0;
    bool m_wasRecording = false;
};

#endif // KINGSMITHNATIVESTEPS_H
