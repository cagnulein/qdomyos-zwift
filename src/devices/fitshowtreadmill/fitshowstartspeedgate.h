#ifndef FITSHOW_START_SPEED_GATE_H
#define FITSHOW_START_SPEED_GATE_H

#include <cmath>

// FitShow may acknowledge a target-speed command during its start countdown
// without actually applying it. Retain the latest queued workout target until
// the treadmill's status packet confirms RUNNING.
class FitShowStartSpeedGate {
public:
    void startSent() { m_waitingForRunning = true; }
    void runningConfirmed() { m_waitingForRunning = false; }
    void cancel() { m_waitingForRunning = false; }

    bool waitingForRunning() const { return m_waitingForRunning; }

    // The FitShow target command includes both speed and incline. Neither may
    // be sent before the start request is dispatched and RUNNING is confirmed.
    bool canSendTarget(bool startRequested, bool stopRequested) const {
        return !m_waitingForRunning && !startRequested && !stopRequested;
    }

private:
    bool m_waitingForRunning = false;
};

// The last moving speed must survive STOP telemetry while a QZ pause is active.
class FitShowPauseSpeed {
public:
    void pause(double speed) { m_speed = std::isfinite(speed) && speed > 0.0 ? speed : -1.0; m_stopped = false; }
    void clear() { m_speed = -1.0; m_stopped = false; }
    void stopped() { if (m_speed > 0.0) m_stopped = true; }
    double takeAfterPhysicalResume() { return m_stopped ? take() : -1.0; }
    double take() {
        const double speed = m_speed;
        clear();
        return speed;
    }
private:
    double m_speed = -1.0;
    bool m_stopped = false;
};

#endif // FITSHOW_START_SPEED_GATE_H
