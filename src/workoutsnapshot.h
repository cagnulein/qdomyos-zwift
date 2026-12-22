#ifndef WORKOUTSNAPSHOT_H
#define WORKOUTSNAPSHOT_H

#include "bluetoothdevicetype.h"
#include "metric.h"
#include "sessionline.h"
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QString>

// A workout as it is under way: the lines recorded so far and the totals and averages of the equipment.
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

    bool isEmpty() const { return session.isEmpty(); }

    // The file is replaced only once the new one is written whole
    bool save(const QString &filename) const;
    // false, and a snapshot left as it was, when the file is missing, cut short or of another version
    bool load(const QString &filename);

    // The equipment was moving, or the user was: QZ records a line per second from the connection on
    static bool hasData(const SessionLine &line) { return line.speed > 0 || line.watt > 0 || line.cadence > 0; }
    static int secondsWithData(const QList<SessionLine> &session);
};

Q_DECLARE_METATYPE(WorkoutSnapshot)

#endif // WORKOUTSNAPSHOT_H
