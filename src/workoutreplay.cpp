#include "workoutreplay.h"

#include <QDebug>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>

#include "fit_decode.hpp"
#include "fit_mesg_broadcaster.hpp"

namespace {

class ReplayListener : public fit::RecordMesgListener,
                       public fit::SessionMesgListener,
                       public fit::SportMesgListener,
                       public fit::EventMesgListener {
  public:
    QVector<WorkoutReplay::Sample> samples;
    QVector<qint64> timestamps;
    QVector<double> distances; // metres, -1 - not in the record
    QVector<QPair<qint64, qint64>> pauses;
    qint64 pauseStart = -1;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    FIT_SUB_SPORT subSport = FIT_SUB_SPORT_INVALID;

    void OnMesg(fit::RecordMesg &record) override {
        if (!record.IsTimestampValid())
            return;
        WorkoutReplay::Sample s;
        if (record.IsPowerValid())
            s.watt = record.GetPower();
        if (record.IsCadenceValid())
            s.cadence = record.GetCadence();
        if (record.IsHeartRateValid() && record.GetHeartRate() > 0)
            s.heart = record.GetHeartRate();
        // Garmin watches write the enhanced field only
        if (record.IsEnhancedSpeedValid())
            s.speed = record.GetEnhancedSpeed() * 3.6;
        else if (record.IsSpeedValid())
            s.speed = record.GetSpeed() * 3.6;
        const qint64 ts = record.GetTimestamp();
        const double distance = record.IsDistanceValid() ? record.GetDistance() : -1;
        // two records of the same second (a lap boundary): the later one adds its fields, a field it does
        // not have stays from the first one - otherwise a pulse hole would appear out of nothing
        if (!timestamps.isEmpty() && timestamps.last() == ts) {
            WorkoutReplay::Sample &last = samples.last();
            if (distance >= 0)
                distances.last() = distance;
            if (s.watt >= 0)
                last.watt = s.watt;
            if (s.cadence >= 0)
                last.cadence = s.cadence;
            if (s.heart >= 0)
                last.heart = s.heart;
            if (s.speed >= 0)
                last.speed = s.speed;
            return;
        }
        samples.append(s);
        timestamps.append(ts);
        distances.append(distance);
    }
    void OnMesg(fit::SessionMesg &mesg) override {
        if (mesg.IsSportValid() && sport == FIT_SPORT_INVALID)
            sport = mesg.GetSport();
        if (mesg.IsSubSportValid() && subSport == FIT_SUB_SPORT_INVALID)
            subSport = mesg.GetSubSport();
    }
    void OnMesg(fit::SportMesg &mesg) override {
        if (mesg.IsSportValid() && sport == FIT_SPORT_INVALID)
            sport = mesg.GetSport();
        if (mesg.IsSubSportValid() && subSport == FIT_SUB_SPORT_INVALID)
            subSport = mesg.GetSubSport();
    }
    // the timer of the watch: stop ... start is a pause of the recording
    void OnMesg(fit::EventMesg &mesg) override {
        if (!mesg.IsTimestampValid() || !mesg.IsEventTypeValid() || mesg.GetEvent() != FIT_EVENT_TIMER)
            return;
        const FIT_EVENT_TYPE type = mesg.GetEventType();
        const qint64 ts = mesg.GetTimestamp();
        if (type == FIT_EVENT_TYPE_STOP || type == FIT_EVENT_TYPE_STOP_ALL || type == FIT_EVENT_TYPE_STOP_DISABLE ||
            type == FIT_EVENT_TYPE_STOP_DISABLE_ALL) {
            if (pauseStart < 0)
                pauseStart = ts;
        } else if (type == FIT_EVENT_TYPE_START) {
            if (pauseStart >= 0)
                pauses.append(qMakePair(pauseStart, ts));
            pauseStart = -1;
        }
    }
};

QString mmss(int sec) {
    return QStringLiteral("%1:%2").arg(sec / 60).arg(sec % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

WorkoutReplay *WorkoutReplay::instance() {
    static WorkoutReplay r;
    return &r;
}

double WorkoutReplay::rowerSpeedFromWatt(double watt) {
    if (watt <= 0)
        return 0;
    return std::cbrt(watt / 2.80) * 3.6;
}

double WorkoutReplay::rowerWattFromSpeed(double speed) {
    if (speed <= 0)
        return 0;
    const double v = speed / 3.6;
    return 2.80 * v * v * v;
}

QVector<double> WorkoutReplay::timeline(const QVector<qint64> &timestamps,
                                        const QVector<QPair<qint64, qint64>> &pauses) {
    QVector<double> t;
    t.reserve(timestamps.size());
    for (int i = 0; i < timestamps.size(); i++) {
        if (i == 0) {
            t.append(0);
            continue;
        }
        const qint64 prev = timestamps.at(i - 1);
        const qint64 cur = timestamps.at(i);
        qint64 gap = cur - prev;
        if (gap < 0)
            gap = 0;
        // only the part of the gap inside a timer pause of the file goes; the active part stays
        qint64 overlap = 0;
        for (const auto &p : pauses) {
            const qint64 from = qMax(prev, p.first);
            const qint64 to = qMin(cur, p.second);
            if (to > from)
                overlap += to - from;
        }
        if (overlap > 0)
            gap = qMax<qint64>(1, gap - overlap);
        else if (gap > 60)
            // no timer event, but too long for the smart recording of a watch, which writes a point every few
            // seconds: a pause too
            gap = 1;
        t.append(t.last() + gap);
    }
    return t;
}

int WorkoutReplay::markRowingRests(QVector<Sample> &samples, const QVector<double> &time,
                                   const QVector<double> &distances) {
    const int n = samples.size();
    if (time.size() != n || distances.size() != n)
        return 0;
    int rested = 0;
    int i = 0;
    while (i < n) {
        if (distances.at(i) < 0) {
            i++;
            continue;
        }
        // the run of records with the same distance: the boat stands. A record without the distance does
        // not break it; the run ends on the last record that has the distance
        int j = i;
        for (int k = i + 1; k < n; k++) {
            if (distances.at(k) < 0)
                continue;
            if (distances.at(k) != distances.at(i))
                break;
            j = k;
        }
        // the watch holds the values of the last stroke through the rest; a slow technique drill changes
        // them every stroke and is not a rest
        bool frozen = true;
        for (int k = i + 1; k <= j && frozen; k++) {
            const Sample &s = samples.at(k);
            if ((s.watt >= 0 && s.watt != samples.at(i).watt) || (s.cadence >= 0 && s.cadence != samples.at(i).cadence))
                frozen = false;
        }
        // replay seconds: a stop of the timer of the watch inside the run is 1 s, not its real length
        if (!frozen || time.at(j) - time.at(i) < 5) {
            i = j + 1;
            continue;
        }
        // the watch keeps the last power, stroke rate and speed while the rower rests: the first record
        // of the run is the last stroke, the rest is the rest
        for (int k = i + 1; k <= j; k++) {
            samples[k].watt = 0;
            samples[k].cadence = 0;
            samples[k].speed = 0;
            rested++;
        }
        // the first strokes after the rest: the watch writes a stroke rate far above the usual one
        // (55 instead of 20 at 19 W). Above 1.5 x the median of the 30 s before the rest it is the usual
        // stroke rate
        QVector<double> before;
        for (int k = i; k >= 0 && time.at(i) - time.at(k) <= 30; k--)
            if (samples.at(k).cadence > 0)
                before.append(samples.at(k).cadence);
        if (!before.isEmpty()) {
            std::sort(before.begin(), before.end());
            const double median = before.at(before.size() / 2);
            for (int k = j + 1; k < n && time.at(k) - time.at(j) <= 10; k++)
                if (samples.at(k).cadence > median * 1.5)
                    samples[k].cadence = median;
        }
        i = j + 1;
    }
    return rested;
}

int WorkoutReplay::durationSec() const { return m_time.isEmpty() ? 0 : int(m_time.last()) + 1; }

WorkoutReplay::LoadResult WorkoutReplay::load(const QString &filePath, Kind expected, Kind *fileKind) {
    std::fstream file;
#ifdef _WIN32
    file.open(QString(filePath).toLocal8Bit().constData(), std::ios::in | std::ios::binary);
#else
    file.open(filePath.toUtf8().constData(), std::ios::in | std::ios::binary);
#endif
    if (!file.is_open())
        return UNREADABLE;

    ReplayListener listener;
    try {
        fit::Decode decode;
        fit::MesgBroadcaster broadcaster;
        broadcaster.AddListener((fit::RecordMesgListener &)listener);
        broadcaster.AddListener((fit::SessionMesgListener &)listener);
        broadcaster.AddListener((fit::SportMesgListener &)listener);
        broadcaster.AddListener((fit::EventMesgListener &)listener);
        decode.Read(file, broadcaster);
    } catch (const std::exception &e) {
        // a cut file: what was read before the damage is still replayed
        qDebug() << "WorkoutReplay: FIT read stopped" << e.what() << "records" << listener.samples.size();
    }
    file.close();
    // a stop of the timer without a start after it: a pause up to the end of the file
    if (listener.pauseStart >= 0)
        listener.pauses.append(qMakePair(listener.pauseStart, std::numeric_limits<qint64>::max()));

    if (listener.samples.size() < 2)
        return UNREADABLE;

    const Kind kind = (listener.sport == FIT_SPORT_ROWING || listener.subSport == FIT_SUB_SPORT_INDOOR_ROWING)
                          ? KIND_ROWER
                          : KIND_BIKE;
    *fileKind = kind;
    // checked before anything changes: a running replay goes on
    if (kind != expected)
        return WRONG_KIND;

    // a short dropout of the pulse sensor in the recording (up to 5 s) keeps the last pulse of the file:
    // otherwise the pulse would flash to zero on the screen and in the app for every dropout
    {
        double lastHeart = -1;
        qint64 lastHeartTs = 0;
        for (int i = 0; i < listener.samples.size(); i++) {
            WorkoutReplay::Sample &s = listener.samples[i];
            const qint64 ts = listener.timestamps.at(i);
            if (s.heart > 0) {
                lastHeart = s.heart;
                lastHeartTs = ts;
            } else if (lastHeart > 0 && ts - lastHeartTs <= 5) {
                s.heart = lastHeart;
            }
        }
    }

    // a rest without a stop of the timer: the distance stands, the watch keeps the last stroke
    const QVector<double> replayTime = timeline(listener.timestamps, listener.pauses);
    const int restRecords =
        kind == KIND_ROWER ? markRowingRests(listener.samples, replayTime, listener.distances) : 0;

    if (kind == KIND_ROWER) {
        for (auto &s : listener.samples) {
            // a field written as zero is no data for the other one either
            if (s.watt <= 0 && s.speed > 0)
                s.watt = rowerWattFromSpeed(s.speed);
            else if (s.speed <= 0 && s.watt > 0)
                s.speed = rowerSpeedFromWatt(s.watt);
        }
    }

    m_samples = listener.samples;
    m_time = replayTime;
    m_posMs = 0;
    m_cursor = 0;
    m_active = true;
    m_stopPending = false;

    m_summary = QFileInfo(filePath).completeBaseName() + QStringLiteral(", ") + mmss(durationSec());
    qDebug() << "WorkoutReplay: loaded" << filePath << "sport" << listener.sport << "sub sport" << listener.subSport
             << "records" << m_samples.size() << "timer pauses" << listener.pauses.size() << "rest records"
             << restRecords << "duration" << durationSec();
    return LOADED;
}

WorkoutReplay::State WorkoutReplay::next(qint64 elapsedMs, bool paused, Sample *out) {
    *out = Sample();
    m_running = false;
    if (!m_active) {
        if (m_stopPending) {
            m_stopPending = false;
            endHeart(out);
            return STOPPED_NOW;
        }
        return INACTIVE;
    }
    if (!paused && elapsedMs > 0 && elapsedMs < 10000)
        m_posMs += elapsedMs;
    const double pos = m_posMs / 1000.0;
    if (pos > m_time.last() + 1) {
        qDebug() << "WorkoutReplay: finished at" << pos;
        m_active = false;
        endHeart(out);
        return FINISHED_NOW;
    }
    while (m_cursor + 1 < m_time.size() && m_time.at(m_cursor + 1) <= pos)
        m_cursor++;
    *out = m_samples.at(m_cursor);
    if (!paused)
        m_running = m_usedInSession = true;
    // zero once when the pulse of the file goes off the screen, not on every tick: a belt writing
    // meanwhile would flicker with zero
    const bool fileHeart = !paused && out->heart > 0;
    out->clearHeart = m_heartShown && !fileHeart;
    m_heartShown = fileHeart;
    return RUNNING;
}

void WorkoutReplay::stop() {
    if (m_active) {
        qDebug() << "WorkoutReplay: stopped at" << positionSec();
        m_stopPending = true;
    }
    m_active = m_running = false;
}
