#include "workoutsnapshot.h"
#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QSaveFile>

namespace {
const quint32 SNAPSHOT_MAGIC = 0x515a5753; // "QZWS"
// Raise it when a field is added
const quint32 SNAPSHOT_VERSION = 3;
// The oldest one that is read: a workout cut off by the update of QZ itself can be continued too.
// 3 added the training program
const quint32 SNAPSHOT_OLDEST_VERSION = 2;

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

void writeRows(QDataStream &out, const QList<trainrow> &rows) {
    out << quint32(rows.size());
    for (const trainrow &r : rows) {
        out << r.duration << r.started << r.ended << r.distance << r.speed << r.lower_speed << r.average_speed
            << r.upper_speed << r.fanspeed << r.inclination << r.lower_inclination << r.average_inclination
            << r.upper_inclination << r.resistance << r.lower_resistance << r.average_resistance
            << r.upper_resistance << r.requested_peloton_resistance << r.lower_requested_peloton_resistance
            << r.average_requested_peloton_resistance << r.upper_requested_peloton_resistance << r.pace_intensity
            << r.peloton_rower_intensity << r.peloton_rower_difficulty << r.cadence << r.lower_cadence
            << r.average_cadence << r.upper_cadence << r.forcespeed << r.loopTimeHR
            << r.zoneHR << r.HRmin << r.HRmax << qint8(r.pidHrMode) << r.HRabove << r.HRbelow << r.maxSpeed
            << r.minSpeed << r.maxInclination << r.maxResistance << r.power << r.rampIsFtpFraction
            << r.rampPowerFromOriginal << r.rampPowerToOriginal << r.mets << r.waitForLap << r.rampDuration
            << r.rampElapsed << r.gpxElapsed << r.latitude << r.longitude << r.altitude << r.azimuth;
        out << quint32(r.textEvents.size());
        for (const trainrow::TextEvent &event : r.textEvents) {
            out << event.timeoffset << event.message;
        }
    }
}

void readRows(QDataStream &in, QList<trainrow> &rows) {
    quint32 count = 0;
    in >> count;
    for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; i++) {
        trainrow r;
        qint8 pidHrMode = 0;
        in >> r.duration >> r.started >> r.ended >> r.distance >> r.speed >> r.lower_speed >> r.average_speed >>
            r.upper_speed >> r.fanspeed >> r.inclination >> r.lower_inclination >> r.average_inclination >>
            r.upper_inclination >> r.resistance >> r.lower_resistance >> r.average_resistance >>
            r.upper_resistance >> r.requested_peloton_resistance >> r.lower_requested_peloton_resistance >>
            r.average_requested_peloton_resistance >> r.upper_requested_peloton_resistance >> r.pace_intensity >>
            r.peloton_rower_intensity >> r.peloton_rower_difficulty >> r.cadence >> r.lower_cadence >>
            r.average_cadence >> r.upper_cadence >> r.forcespeed >> r.loopTimeHR >>
            r.zoneHR >> r.HRmin >> r.HRmax >> pidHrMode >> r.HRabove >> r.HRbelow >> r.maxSpeed >> r.minSpeed >>
            r.maxInclination >> r.maxResistance >> r.power >> r.rampIsFtpFraction >> r.rampPowerFromOriginal >>
            r.rampPowerToOriginal >> r.mets >> r.waitForLap >> r.rampDuration >> r.rampElapsed >> r.gpxElapsed >>
            r.latitude >> r.longitude >> r.altitude >> r.azimuth;
        r.pidHrMode = static_cast<treadmill_pid_hr_mode>(pidHrMode);
        quint32 events = 0;
        in >> events;
        for (quint32 e = 0; e < events && in.status() == QDataStream::Ok; e++) {
            trainrow::TextEvent event;
            in >> event.timeoffset >> event.message;
            r.textEvents.append(event);
        }
        rows.append(r);
    }
}

// Compressed: a GPX route is thousands of rows of mostly the same values, and the file is written every minute
QByteArray packProgram(const WorkoutSnapshot &s) {
    if (s.program.isEmpty()) {
        return QByteArray();
    }
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_5_12);
    const trainprogram::State &p = s.program;
    writeRows(out, p.rows);
    writeRows(out, p.loadedRows);
    out << qint32(p.loadedDeviceType) << p.isFitWorkout << p.description << p.tags << p.ticks << p.offset
        << p.currentStep << p.currentStepDistance << p.stepElapsed << p.powerOffset << p.resistanceOffset
        << p.shownTextEvents << s.routeFile << p.title << s.activityNameFromJsonProgram;
    return qCompress(bytes, 1);
}

void unpackProgram(const QByteArray &packed, WorkoutSnapshot &s) {
    if (packed.isEmpty()) {
        return;
    }
    QDataStream in(qUncompress(packed));
    in.setVersion(QDataStream::Qt_5_12);
    trainprogram::State p;
    qint32 type = 0;
    QString routeFile;
    readRows(in, p.rows);
    readRows(in, p.loadedRows);
    in >> type >> p.isFitWorkout >> p.description >> p.tags >> p.ticks >> p.offset >> p.currentStep >>
        p.currentStepDistance >> p.stepElapsed >> p.powerOffset >> p.resistanceOffset >>
        p.shownTextEvents >> routeFile;
    if (in.status() == QDataStream::Ok && !in.atEnd())
        in >> p.title;
    if (in.status() == QDataStream::Ok && !in.atEnd())
        in >> s.activityNameFromJsonProgram;
    p.loadedDeviceType = static_cast<BLUETOOTH_TYPE>(type);
    if (in.status() != QDataStream::Ok || p.currentStep >= p.rows.size()) {
        qDebug() << "workout snapshot: the training program is damaged, the workout goes on without it";
        return;
    }
    s.program = p;
    s.routeFile = routeFile;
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
    out << packProgram(*this);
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
    if (magic != SNAPSHOT_MAGIC || version < SNAPSHOT_OLDEST_VERSION || version > SNAPSHOT_VERSION) {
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
    if (version >= 3) {
        QByteArray packed;
        in >> packed;
        unpackProgram(packed, s);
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
