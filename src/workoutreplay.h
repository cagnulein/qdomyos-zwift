#ifndef WORKOUTREPLAY_H
#define WORKOUTREPLAY_H

// Replay of a recorded FIT workout through the fake bike or rower: an app on the virtual device (Zwift, EXR)
// gets its power, cadence, heart rate and speed second by second

#include <QPair>
#include <QString>
#include <QVector>

class WorkoutReplay {
  public:
    // KIND_NONE - no fake device is running
    enum Kind { KIND_NONE = -1, KIND_BIKE = 0, KIND_ROWER = 1 };
    enum LoadResult { LOADED, UNREADABLE, WRONG_KIND };

    // one second of the file; -1 - the field is not in the file
    struct Sample {
        double watt = -1;
        double cadence = -1;
        double heart = -1;
        double speed = -1; // km/h
        // the pulse of the file stops being shown (pause, a record without it, end, stop): the device sets
        // it to zero once, after that the sensors give it
        bool clearHeart = false;
    };

    // FINISHED_NOW - once, at the end of the file; STOPPED_NOW - once, after stop() of a running replay.
    // In both the device sets its values to zero
    enum State { INACTIVE, RUNNING, FINISHED_NOW, STOPPED_NOW };

    static WorkoutReplay *instance();

    // Reads the file; on success the replay is armed and runs whenever the workout is not paused.
    // expected - the kind of the fake device: a file of another kind is refused before anything changes,
    // so a running replay goes on. fileKind - the kind of the file, set for LOADED and WRONG_KIND
    LoadResult load(const QString &filePath, Kind expected, Kind *fileKind);
    bool active() const { return m_active; }
    // the file drives the device now: the sensors do not overwrite its power and cadence
    bool running() const { return m_running; }
    // the pulse of the file is on the screen now: sensors do not overwrite it. Stays until the device has
    // taken the end of the replay, so a belt value written in between is not zeroed by it
    bool heartFromFile() const { return m_heartShown; }
    // replay time and length, seconds
    int durationSec() const;
    int positionSec() const { return int(m_posMs / 1000); }
    QString summary() const { return m_summary; }

    // Advances the replay by elapsedMs (not while paused) and gives the values for the current second
    State next(qint64 elapsedMs, bool paused, Sample *out);

    // Stop of the workout: the replay ends
    void stop();
    // seconds of a file went into the current QZ workout: its own FIT is not uploaded
    bool usedInSession() const { return m_usedInSession; }
    void newSession() { m_usedInSession = false; }

    // pure helpers
    static double rowerSpeedFromWatt(double watt);  // km/h, Concept2: P = 2.80 * v^3
    static double rowerWattFromSpeed(double speed); // speed in km/h
    // seconds of the replay for each record. pauses - [stop, start) timestamps of the timer of the file:
    // a gap inside a pause shrinks to 1 s, a gap longer than a minute without timer events too
    static QVector<double> timeline(const QVector<qint64> &timestamps,
                                    const QVector<QPair<qint64, qint64>> &pauses);

    // A rest of a rowing file without a stop of the timer: the distance does not grow for 5 s or more of
    // the replay, while the watch keeps writing the same power and stroke rate. Those records get zero power,
    // stroke rate and speed (the pulse stays); a stroke rate above 1.5 x the median of the 30 s before the
    // rest in the first 10 s after it becomes that median. time - replay seconds of each record (timeline()),
    // distances - metres, -1 where the record has none. Returns the records made a rest
    static int markRowingRests(QVector<Sample> &samples, const QVector<double> &time,
                               const QVector<double> &distances);

  private:
    WorkoutReplay() = default;
    void endHeart(Sample *out) {
        out->clearHeart = m_heartShown;
        m_heartShown = false;
    }
    QVector<Sample> m_samples;
    QVector<double> m_time;
    qint64 m_posMs = 0;
    int m_cursor = 0;
    bool m_active = false;
    bool m_stopPending = false;
    bool m_running = false;
    bool m_heartShown = false;
    bool m_usedInSession = false;
    QString m_summary;
};

#endif // WORKOUTREPLAY_H
