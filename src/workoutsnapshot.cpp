#include "workoutsnapshot.h"
#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QSaveFile>

namespace {
const quint32 SNAPSHOT_MAGIC = 0x515a5753; // "QZWS"
// Raise it when a field is added: a file of another version is not read
const quint32 SNAPSHOT_VERSION = 2;

QDataStream &operator<<(QDataStream &out, const metric::State &s) {
    return out << s.value << s.total << s.count << s.min << s.max << s.lapValue << s.lapTotal << s.lapCount
               << s.lapMin << s.lapMax << s.counter;
}

QDataStream &operator>>(QDataStream &in, metric::State &s) {
    return in >> s.value >> s.total >> s.count >> s.min >> s.max >> s.lapValue >> s.lapTotal >> s.lapCount >>
           s.lapMin >> s.lapMax >> s.counter;
}

void writeLine(QDataStream &out, const SessionLine &l) {
    out << l.speed << qint8(l.inclination) << l.distance << quint16(l.watt) << qint16(l.resistance)
        << qint8(l.peloton_resistance) << quint8(l.heart) << l.pace << quint8(l.cadence) << l.time << l.calories
        << l.elevationGain << l.negativeElevationGain << quint32(l.elapsedTime) << l.lapTrigger
        << quint32(l.totalStrokes) << l.avgStrokesRate << l.maxStrokesRate << l.avgStrokesLength << l.coordinate
        << l.instantaneousStrideLengthCM << l.groundContactMS << l.verticalOscillationMM << l.target_cadence
        << l.target_watt << l.target_resistance << l.target_inclination << l.target_speed << l.stepCount
        << l.coreTemp << l.bodyTemp << l.heatStrainIndex << l.hrv << l.rrIntervals
        << l.afterInterruption;
}

void readLine(QDataStream &in, SessionLine &l) {
    qint8 inclination, pelotonResistance;
    quint16 watt;
    qint16 resistance;
    quint8 heart, cadence;
    quint32 elapsed, strokes;
    in >> l.speed >> inclination >> l.distance >> watt >> resistance >> pelotonResistance >> heart >> l.pace >>
        cadence >> l.time >> l.calories >> l.elevationGain >> l.negativeElevationGain >> elapsed >> l.lapTrigger >>
        strokes >> l.avgStrokesRate >> l.maxStrokesRate >> l.avgStrokesLength >> l.coordinate >>
        l.instantaneousStrideLengthCM >> l.groundContactMS >> l.verticalOscillationMM >> l.target_cadence >>
        l.target_watt >> l.target_resistance >> l.target_inclination >> l.target_speed >> l.stepCount >>
        l.coreTemp >> l.bodyTemp >> l.heatStrainIndex >> l.hrv >> l.rrIntervals >>
        l.afterInterruption;
    l.inclination = inclination;
    l.peloton_resistance = pelotonResistance;
    l.watt = watt;
    l.resistance = resistance;
    l.heart = heart;
    l.cadence = cadence;
    l.elapsedTime = elapsed;
    l.totalStrokes = strokes;
}
} // namespace

bool WorkoutSnapshot::save(const QString &filename) const {
    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly)) {
        qDebug() << "workout snapshot: cannot write" << filename << file.errorString();
        return false;
    }
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_12);
    out << SNAPSHOT_MAGIC << SNAPSHOT_VERSION << savedAt << qint32(deviceType) << deviceName << processFlag << sport
        << activityName << instructorName << workoutName << pelotonRideId << pelotonUrl;
    out << quint32(metrics.size());
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it) {
        out << it.key() << it.value();
    }
    out << quint32(session.size());
    for (const SessionLine &line : session) {
        writeLine(out, line);
    }
    if (out.status() != QDataStream::Ok || !file.commit()) {
        qDebug() << "workout snapshot: not written" << filename << file.errorString();
        return false;
    }
    return true;
}

bool WorkoutSnapshot::load(const QString &filename) {
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_12);
    quint32 magic = 0, version = 0;
    in >> magic >> version;
    if (magic != SNAPSHOT_MAGIC || version != SNAPSHOT_VERSION) {
        qDebug() << "workout snapshot: unknown format" << filename << magic << version;
        return false;
    }
    WorkoutSnapshot s;
    qint32 type = 0;
    in >> s.savedAt >> type >> s.deviceName >> s.processFlag >> s.sport >> s.activityName >> s.instructorName >>
        s.workoutName >> s.pelotonRideId >> s.pelotonUrl;
    s.deviceType = static_cast<BLUETOOTH_TYPE>(type);
    quint32 count = 0;
    in >> count;
    // the status ends the loops in a file that is cut short, whatever number stands there
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; i++) {
        QString name;
        metric::State state;
        in >> name >> state;
        s.metrics.insert(name, state);
    }
    count = 0;
    in >> count;
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; i++) {
        SessionLine line;
        readLine(in, line);
        s.session.append(line);
    }
    if (in.status() != QDataStream::Ok || !s.savedAt.isValid() || s.session.isEmpty()) {
        qDebug() << "workout snapshot: damaged" << filename;
        return false;
    }
    *this = s;
    return true;
}

QMap<QString, metric::State> WorkoutSnapshot::metricsFor(const QString &equipmentName) const {
    QMap<QString, metric::State> r = metrics;
    if (!deviceName.isEmpty() && equipmentName != deviceName) {
        for (metric::State &state : r) {
            state.counter = 0;
        }
    }
    return r;
}

WorkoutSnapshot WorkoutSnapshot::takeInterrupted(const QString &current, const QString &unfinished,
                                                 const std::function<bool(const WorkoutSnapshot &)> &toHistory) {
    WorkoutSnapshot earlier, last;
    const bool hasEarlier = earlier.load(unfinished);
    if (!last.load(current)) {
        QFile::remove(current);
        if (!hasEarlier) {
            QFile::remove(unfinished);
        }
        return earlier;
    }
    if (!hasEarlier || last.continues(earlier) || toHistory(earlier)) {
        QFile::remove(unfinished);
    }
    if (QFile::rename(current, unfinished)) {
        return last;
    }
    qDebug() << "workout snapshot: cannot rename" << current;
    return QFile::exists(unfinished) ? earlier : WorkoutSnapshot();
}

int WorkoutSnapshot::secondsWithData(const QList<SessionLine> &session) {
    int seconds = 0;
    for (const SessionLine &line : session) {
        if (hasData(line)) {
            seconds++;
        }
    }
    return seconds;
}
