#ifndef QZCLOCK_H
#define QZCLOCK_H

#include <QDateTime>
#include <QElapsedTimer>
#include <atomic>

// The time the drivers count with. In the application it is always the real one: only the tests call simulate(), to
// play a recorded workout with its own intervals without waiting for them
class QZClock {
  public:
    static QDateTime currentDateTime() {
        const qint64 ms = simulatedMs();
        return ms < 0 ? QDateTime::currentDateTime() : QDateTime::fromMSecsSinceEpoch(ms);
    }
    static QDateTime currentDateTimeUtc() {
        const qint64 ms = simulatedMs();
        return ms < 0 ? QDateTime::currentDateTimeUtc() : QDateTime::fromMSecsSinceEpoch(ms, Qt::UTC);
    }
    static qint64 currentMSecsSinceEpoch() {
        const qint64 ms = simulatedMs();
        return ms < 0 ? QDateTime::currentMSecsSinceEpoch() : ms;
    }

    // For the tests: the time stands still at these milliseconds since the epoch, until the next call
    static void simulate(qint64 msecsSinceEpoch) { value() = msecsSinceEpoch; }
    static void useRealTime() { value() = -1; }
    // -1: the real time
    static qint64 simulatedMs() { return value().load(std::memory_order_relaxed); }

  private:
    static std::atomic<qint64> &value() {
        static std::atomic<qint64> ms{-1};
        return ms;
    }
};

// QElapsedTimer (a clock that never goes back), or the simulated time when there is one
class QZElapsedTimer {
  public:
    void start() {
        m_timer.start();
        m_simulatedStart = QZClock::simulatedMs();
    }
    qint64 elapsed() const {
        return m_simulatedStart < 0 ? m_timer.elapsed() : QZClock::simulatedMs() - m_simulatedStart;
    }

  private:
    QElapsedTimer m_timer;
    qint64 m_simulatedStart = -1;
};

#endif // QZCLOCK_H
