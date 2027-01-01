#ifndef STRYDBATTERYTOASTPOLICY_H
#define STRYDBATTERYTOASTPOLICY_H

#include <cstdint>

// Battery telemetry and UI notification policy are intentionally independent.
// The caller supplies monotonic milliseconds and only consumes a toast when
// the application is active and the UI is ready to accept it.
class StrydBatteryToastPolicy {
  public:
    static constexpr std::int64_t intervalMs = 5 * 60 * 1000;
    static constexpr int minimumChange = 3;
    static constexpr int lowBattery = 10;

    bool observe(int level) {
        if (level < 0 || level > 100)
            return false;
        latest_ = level;
        return true;
    }

    int latest() const { return latest_; }

    // Reconnects must wait for fresh telemetry, but keep the notification
    // history so a transient BLE disconnect cannot cause another toast burst.
    void invalidateLatest() { latest_ = -1; }

    int take(std::int64_t nowMs, bool uiReady) {
        if (!uiReady || latest_ < 0 || latest_ == shown_)
            return -1;

        const bool first = shown_ < 0;
        // A low battery warning bypasses the normal interval, but oscillation
        // around 10% cannot re-trigger it until a recovery has been displayed.
        const bool newlyLow = latest_ < lowBattery && shown_ >= lowBattery;
        const int change = latest_ > shown_ ? latest_ - shown_ : shown_ - latest_;
        if (!first && !newlyLow &&
            (change < minimumChange || nowMs - shownAtMs_ < intervalMs))
            return -1;

        shown_ = latest_;
        shownAtMs_ = nowMs;
        return shown_;
    }

  private:
    int latest_ = -1;
    int shown_ = -1;
    std::int64_t shownAtMs_ = 0;
};

#endif // STRYDBATTERYTOASTPOLICY_H
