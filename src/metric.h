#ifndef METRIC_H
#define METRIC_H

#include "bluetoothdevicetype.h"
#include "qdebugfixup.h"
#include "sessionline.h"
#include <QDateTime>
#include <math.h>

class metric {

  public:
    typedef enum _metric_type {

        METRIC_OTHER = 0,
        METRIC_WATT = 1,
        METRIC_SPEED = 2,
        METRIC_ELAPSED = 3,
    } _metric_type;

    metric();
    void setType(_metric_type t, BLUETOOTH_TYPE bt = UNKNOWN);
    void setValue(double value, bool applyGainAndOffset = true, bool includeZeroInStats = false);
    static double capWatt(double value, double maxWatt);
    double value();
    double valueRaw();
    QDateTime lastChanged() { return m_lastChanged; }
    quint64 updateSequence() const { return m_updateSequence; }
    QDateTime valueChanged() { return m_valueChanged; }
    double average();
    double average5s();
    double average5sHarmonic();
    double average3sHarmonic();
    double average20s();

    // rate of the current metric in a second, useful to know how many Kcal i will burn in a
    // minute if i keep the current pace
    double rate1s() { return m_rateAtSec; }

    double min();
    double max();
    // value() without the interrupted workout this one continues (resume())
    double valueWithoutResumed();
    double lapValue();
    double lapAverage();
    double lapMin();
    double lapMax();
    void clearLap(bool accumulator);
    void clear(bool accumulator);
    void operator=(double);
    void operator+=(double);
    void setPaused(bool p);
    void setLap(bool accumulator);

    // What a workout has put in the metric so far, to continue it after a restart of QZ (WorkoutSnapshot)
    struct State {
        double value = 0;
        double total = 0;
        double count = 0;
        double min = 999999999;
        double max = 0;
        double lapValue = 0;
        double lapTotal = 0;
        double lapCount = 0;
        double lapMin = 999999999;
        double lapMax = 0;
    };
    enum ResumeKind {
        RESUME_COUNTER, // a total that may come from the console: goes on from the counter as it is now
        RESUME_SUM,     // a total only QZ adds to
        RESUME_AVERAGE, // a momentary value: only its average, minimum and maximum
    };
    State state() const;
    // Adds an interrupted workout to the one under way. baseline: the raw value (counter()) at the start of the
    // one under way, for RESUME_COUNTER
    void resume(const State &s, ResumeKind kind, double baseline);
    // Until the continued workout is started: whatever the console counts meanwhile stays out of it
    void holdResumed(const State &s, ResumeKind kind);
    // Before clear() for the next workout of the same run: takes the interrupted one out, also where that
    // clear() keeps the total. A counter is as the driver set it again
    void dropResumed();
    // For a total calculated anew from others (calories from the heart rate): the part of the interrupted workout
    void setInterrupted(double v) { m_interrupted = v; }
    double interrupted() const { return m_interrupted; }
    // The value as the driver set it, for a driver that compares its own counter with it
    double counter() const { return m_value; }

    static double calculateMaxSpeedFromPower(double power, double inclination);
    static double calculatePowerFromSpeed(double speed, double inclination);
    static double calculateSpeedFromPower(double power, double inclination, double speed, double deltaTimeSeconds,
                                          double speedLimit);
    static double calculateWeightLoss(double kcal);
    static double calculateVO2Max(QList<SessionLine> *session);
    static double calculateKCalfromHR(double HR_AVG, double elapsed);
    static double cyclingCaloriesPerMinute(double watts, double weightKg);
    static double cyclingCaloriesPerMinute(double watts, double weightKg, bool useModel);
    static double calculateBMR();
    static double calculateActiveKCal(double totalKCal, double elapsed);

    static double powerPeak(QList<SessionLine> *session, int seconds);
    
  private:
    double m_value = 0;
    double m_totValue = 0;
    double m_countValue = 0;
    double m_min = 999999999;
    double m_max = 0;
    double m_offset = 0;
    // The total of the interrupted workout this one continues. m_resumed is what value() adds for it: the same,
    // plus what a console had counted before it started again from zero; 0 for RESUME_SUM, already in m_value
    double m_interrupted = 0;
    double m_resumed = 0;
    QList<double> m_last3;
    QList<double> m_last5;
    QList<double> m_last20;

    double m_lapOffset = 0;
    double m_lapTotValue = 0;
    double m_lapCountValue = 0;
    double m_lapMin = 999999999;
    double m_lapMax = 0;

    QDateTime m_lastChanged = QDateTime::currentDateTimeUtc();
    quint64 m_updateSequence = 0;
    QDateTime m_valueChanged = QDateTime::currentDateTimeUtc();
    double m_rateAtSec = 0;

    _metric_type m_type = METRIC_OTHER;
    BLUETOOTH_TYPE m_bluetooth_type = UNKNOWN;

    bool paused = false;

    double applySettings(double v, bool applyGainAndOffset);
};

#endif // METRIC_H
