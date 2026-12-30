#ifndef WORKOUTSNAPSHOT_H
#define WORKOUTSNAPSHOT_H

#include "bluetoothdevicetype.h"
#include "metric.h"
#include "sessionline.h"
#include "trainprogram.h"
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <functional>

// Only the extra Strava title is captured; existing Peloton title/description behavior is untouched.
// A stopped session and a saved FIT each have their own identity, so neither uses a later loaded program.
struct StravaProgramTitle {
    QString title;
    QDateTime sessionStart;
    QString fitPath;

    static StravaProgramTitle stopped(const QString &name, const QDateTime &start) {
        StravaProgramTitle result;
        result.title = name.trimmed();
        result.sessionStart = start;
        return result;
    }
    QString forSession(const QDateTime &start) const {
        return start.isValid() && sessionStart == start ? title : QString();
    }
    static StravaProgramTitle saved(const QString &name, const QString &path, bool peloton) {
        StravaProgramTitle result;
        if (!peloton) result.title = name.trimmed();
        result.fitPath = path;
        return result;
    }
    QString forUpload(const QString &path, bool enabled) const {
        return enabled && !path.isEmpty() && fitPath == path ? title : QString();
    }
    static QString format(const QString &base, const QString &title, const QString &suffix) {
        return base + (title.isEmpty() ? QString() : QStringLiteral(" - ") + title) + suffix;
    }
};

// A workout as it is under way: the lines recorded so far, the totals and averages of the equipment, and the training
// program with the place in it. The program itself is kept, not its file: a file, if any, has neither the place nor the
// changes made during the workout, and saveXML() does not write all the targets.
// homeform writes it every minute, so a workout cut off by a crash, or by Android closing QZ, can be continued
// at the next start. The FIT backup can't do that: reading a FIT file back loses laps, targets, inclination...
class WorkoutSnapshot {
  public:
    QDateTime savedAt;
    BLUETOOTH_TYPE deviceType = UNKNOWN;
    QString deviceName;
    // the arguments of qfit::save()
    quint32 processFlag = 0;
    quint8 sport = 0;
    QString activityName;   // stravaPelotonActivityName
    QString instructorName; // stravaPelotonInstructorName
    QString workoutName;    // stravaWorkoutName
    QString pelotonRideId;
    QString pelotonUrl;
    QMap<QString, metric::State> metrics;
    QList<SessionLine> session;
    trainprogram::State program; // empty when there was none
    QString routeFile;           // the GPX file of the program, for the route on the map
    QString stravaProgramTitle;  // independent of program rows (e.g. after Stop or completion)

    bool isEmpty() const { return session.isEmpty(); }

    // The file is replaced only once the new one is written whole
    bool save(const QString &filename) const;
    // false, and a snapshot left as it was, when the file is missing, cut short or of another version
    bool load(const QString &filename);

    // This one goes on from the other: a continued workout begins with the lines of the interrupted one
    bool continues(const WorkoutSnapshot &earlier) const {
        return !isEmpty() && !earlier.isEmpty() && session.constFirst().time == earlier.session.constFirst().time;
    }

    // metrics to continue with on this equipment: the counters of another console say nothing about its own.
    // Equipment without a Bluetooth name (USB, Wi-Fi) is taken for the same one
    QMap<QString, metric::State> metricsFor(const QString &equipmentName) const;

    // At the start of QZ: the workout to ask about, empty if there is none. It is left in the file unfinished.
    // current: the workout under way when QZ was closed. unfinished: the one the user was last asked about. Both
    // are there when that question got no answer and another workout was cut off: the earlier one goes to
    // toHistory. Or when QZ was closed between writing the continued workout and removing the interrupted one:
    // the same workout twice, the earlier file only goes
    static WorkoutSnapshot takeInterrupted(const QString &current, const QString &unfinished,
                                           const std::function<bool(const WorkoutSnapshot &)> &toHistory);

    // The equipment was moving, or the user was: QZ records a line per second from the connection on
    static bool hasData(const SessionLine &line) { return line.speed > 0 || line.watt > 0 || line.cadence > 0; }
    static int secondsWithData(const QList<SessionLine> &session);
};

Q_DECLARE_METATYPE(WorkoutSnapshot)

#endif // WORKOUTSNAPSHOT_H
