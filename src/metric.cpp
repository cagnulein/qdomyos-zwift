#include "metric.h"
#include "qdebugfixup.h"
#include "qzsettings.h"
#include <QSettings>
#include <cmath>

#ifdef TEST
static uint32_t random_value_uint32 = 0;
static uint8_t random_value_uint8 = 0;
#endif

metric::metric() {}

double metric::cyclingCaloriesPerMinute(double watts, double weightKg) {
    QSettings settings;
    return cyclingCaloriesPerMinute(watts, weightKg, settings.value(QZSettings::bike_calories_model, QZSettings::default_bike_calories_model).toBool());
}

double metric::cyclingCaloriesPerMinute(double watts, double weightKg, bool useModel) {
    if (!useModel)
        return ((0.048 * watts + 1.19) * weightKg * 3.5) / 200.0;
    if (!std::isfinite(watts) || !std::isfinite(weightKg) || watts <= 0.0 || weightKg <= 0.0)
        return 0.0;
    // ACSM leg cycling: VO2 = 10.8 W/kg + 7 ml/kg/min; approximately 5 kcal/L O2.
    // Gross calories; active-only handling remains in bluetoothdevice::calories().
    return (10.8 * watts + 7.0 * weightKg) / 200.0;
}

void metric::setType(_metric_type t, BLUETOOTH_TYPE bt) {
    m_type = t;
    m_bluetooth_type = bt;
}

double metric::capWatt(double value, double maxWatt) {
    return maxWatt > 0.0 ? qMin(value, maxWatt) : value;
}

// watt and speed gain and offset, watt cap: read on every value, so a changed setting applies at once
double metric::applySettings(double v, bool applyGainAndOffset) {
    QSettings settings;
    // these special cases are also in the valueRaw
    if (applyGainAndOffset) {
        if (m_type == METRIC_WATT) {
            if (v > 0) {
                double maxGain = (m_bluetooth_type == ROWING) ? 5.00 : 2.00;
                if (settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble() <= maxGain) {
                    if (settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble() != 1.0) {
                        qDebug() << QStringLiteral("watt value was ") << v
                                 << QStringLiteral("but it will be transformed to")
                                 << v * settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
                    }
                    v *= settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
                }
                if (settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble() != 0.0) {
                    qDebug()
                        << QStringLiteral("watt value was ") << v << QStringLiteral("but it will be transformed to")
                        << v + settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();
                    v += settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();
                }
            }
        } else if (m_type == METRIC_SPEED) {
            if (v > 0) {
                v *= settings.value(QZSettings::speed_gain, QZSettings::default_speed_gain).toDouble();
                v += settings.value(QZSettings::speed_offset, QZSettings::default_speed_offset).toDouble();
            }
        }
    }

    if (m_type == METRIC_WATT) {
        const double maxWatt = settings.value(QZSettings::watt_max, QZSettings::default_watt_max).toDouble();
        const double cappedWatt = capWatt(v, maxWatt);
        if (cappedWatt != v) {
            qDebug() << QStringLiteral("watt value was ") << v
                     << QStringLiteral("but it will be capped to") << cappedWatt;
            v = cappedWatt;
        }
    }
    return v;
}

void metric::setValue(double v, bool applyGainAndOffset, bool includeZeroInStats) {
    // a zero says nothing: a console, or a packet without this field, may send it before the real total
    if (m_firstTotal == 0 && v > 0 && std::isfinite(v)) {
        firstTotal(v);
    }
    checkDrop(v);
    if (v > 0 && std::isfinite(v)) {
        if (v < m_lastTotal / 2) {
            m_restartedFrom = m_lastTotal;
        } else if (v >= m_restartedFrom && m_lastTotal < m_restartedFrom / 2) {
            m_restartedFrom = 0; // back at once: it was a single wrong packet
        }
        m_lastTotal = v;
    }
    store(v, applyGainAndOffset, includeZeroInStats);
}

// A total about the size of the counter of the interrupted workout, or above it, was kept by the console: count from
// it. A much smaller one has started again from zero, all of it belongs to the continued workout. Half: some drivers
// add to the total between the packets, so their counter may be ahead of the console
void metric::firstTotal(double v) {
    m_firstTotal = v;
    m_beforeFirstTotal = m_value;
    if (m_awaitsTotal && v >= m_interruptedCounter / 2) {
        // what QZ has added by itself since Start stays
        m_offset += v - m_value;
        m_lapOffset += v - m_value;
    }
    m_awaitsTotal = false;
    m_droppedFrom = 0; // a drop before it was from a total of the time before Continue
}

// The console of a continued workout starts its total again from zero, usually at Start: go on from there. Or it was a
// single wrong packet, and the next total is back where it was: count on from the old one, as if it had not come
void metric::checkDrop(double v) {
    if (m_droppedFrom > 0 && v > 0 && std::isfinite(v)) {
        if (v >= m_droppedFrom) {
            m_offset = m_counterBeforeDrop;
            m_resumed = m_valueBeforeDrop;
            m_lapOffset = m_counterBeforeDrop - m_lapBeforeDrop;
            m_droppedFrom = 0;
        } else if (m_totalAfterDrop > 0 && v > m_totalAfterDrop) {
            m_droppedFrom = 0; // it counts up from there: it has really started again
        } else {
            m_totalAfterDrop = v;
        }
    }
    // Half: a total that only wavers around the offset has not started again
    if (m_interrupted > 0 && m_offset > 0 && v < m_offset / 2) {
        // a second drop before Start, where holdResumed() has moved the offset: the first one is still undecided
        if (m_droppedFrom == 0) {
            m_droppedFrom = m_lastTotal;
            m_totalAfterDrop = v;
            m_counterBeforeDrop = m_value;
            m_valueBeforeDrop = m_value - m_offset + m_resumed;
            m_lapBeforeDrop = m_value - m_lapOffset;
        }
        m_resumed += m_value - m_offset;
        m_lapOffset -= m_value;
        m_offset = 0;
    }
}

void metric::store(double v, bool applyGainAndOffset, bool includeZeroInStats) {
    // QSettings only for the types that read it: setValue runs for every value of every metric
    if (m_type == METRIC_WATT || m_type == METRIC_SPEED)
        v = applySettings(v, applyGainAndOffset);

    // UTC: no local-time conversion on every value; callers only use differences (msecsTo/secsTo) and epoch
    QDateTime now = QDateTime::currentDateTimeUtc();
    // std::isfinite, not v != INFINITY: NaN != NaN, so v != INFINITY lets a NaN (sqrt of a negative, 0/0) through
    if (v != m_value && std::isfinite(v)) {
        m_valueChanged = now;
        // after a NaN the difference would be NaN too
        if (m_last5.count() > 1 && std::isfinite(m_value)) {
            double diff = v - m_value;
            double diffFromLastValue = qAbs(now.msecsTo(m_lastChanged));
            if (diffFromLastValue > 0)
                m_rateAtSec = diff * (1000.0 / diffFromLastValue);
            else
                m_rateAtSec = 0;
        }
    }

    // it has to be here, even if the value is the same, due to https://github.com/cagnulein/qdomyos-zwift/issues/1325
    m_lastChanged = now;
    ++m_updateSequence;

    m_value = v;

    if (paused) {
        return;
    }

    // a non-finite value is shown, but kept out of the statistics: one NaN would stay in the sum of the average
    if ((value() != 0 || includeZeroInStats) && std::isfinite(value())) {
        m_countValue++;
        m_lapCountValue++;
        m_totValue += value();
        m_lapTotValue += value();
        m_last3.append(value());
        m_last5.append(value());
        m_last20.append(value());

        if (m_last3.count() > 3)
            m_last3.removeAt(0);

        if (m_last5.count() > 5)
            m_last5.removeAt(0);

        if (m_last20.count() > 20)
            m_last20.removeAt(0);

        if (value() < m_min) {
            m_min = value();
        }

        if (value() < m_lapMin) {
            m_lapMin = value();
        }

        if (value() > m_max) {
            m_max = value();
        }

        if (value() > m_lapMax) {
            m_lapMax = value();
        }
    }
}

void metric::clear(bool accumulator) {
    if (accumulator) {
        m_offset = m_value;
    }
    m_leftOut = 0;
    m_resumed = 0;
    m_interrupted = 0;
    m_awaitsTotal = false;
    m_restartedFrom = 0;
    m_droppedFrom = 0;
    m_max = 0;
    m_totValue = 0;
    m_countValue = 0;
    m_min = 999999999;
    m_last3.clear();
    m_last5.clear();
    m_last20.clear();
    clearLap(accumulator);
#ifdef TEST
    random_value_uint8 = 0;
    random_value_uint32 = 0;
#endif
}

void metric::resetInstantaneousForRecovery() {
    m_value = m_offset;
    m_last3.clear();
    m_last5.clear();
    m_last20.clear();
    m_rateAtSec = 0;
    m_lastChanged = QDateTime::currentDateTimeUtc();
    m_valueChanged = m_lastChanged;
}

double metric::valueRaw() {
    double v = m_value;
    if (m_type != METRIC_WATT && m_type != METRIC_SPEED)
        return v;
    QSettings settings;

    if (m_type == METRIC_WATT) {
        if (v > 0) {
            double maxGain = (m_bluetooth_type == ROWING) ? 5.00 : 2.00;
            if (settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble() <= maxGain) {
                v /= settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
            }
            if (settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble() != 0.0) {
                v -= settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();
            }
        }
    } else if (m_type == METRIC_SPEED) {
        if (v > 0) {
            v /= settings.value(QZSettings::speed_gain, QZSettings::default_speed_gain).toDouble();
            v -= settings.value(QZSettings::speed_offset, QZSettings::default_speed_offset).toDouble();
        }
    }
    return v;
}

double metric::value() {
#ifdef TEST
    if (m_type != METRIC_ELAPSED) {
        return (double)(rand() % 256);
    } else {
        return (double)(random_value_uint32++);
    }

#endif
    return m_value - m_offset + m_resumed;
}

double metric::valueWithoutResumed() {
    // not below zero: calories calculated anew from the average heart rate may go down a little
    return m_interrupted > 0 ? qMax(0.0, value() - m_interrupted) : value();
}

double metric::lapValue() { return m_value - m_lapOffset; }

double metric::average() {
    if (m_countValue == 0) {
        return 0;
    } else {
        return (m_totValue / m_countValue);
    }
}

double metric::lapAverage() {
    if (m_lapCountValue == 0) {
        return 0;
    } else {
        return (m_lapTotValue / m_lapCountValue);
    }
}

double metric::average5s() {
    if (m_last5.count() == 0)
        return 0;
    else {
        double sum = 0;
        uint8_t c = 0;
        QMutableListIterator<double> i(m_last5);
        while (i.hasNext()) {
            double b = i.next();
            sum += b;
            c++;
        }

        if (c > 0)
            return (sum / c);
        else
            return 0;
    }
}

double metric::average5sHarmonic() {
    // If current value is 0, return 0 immediately (user stopped pedaling)
    if (m_value == 0.0)
        return 0.0;

    if (m_last5.count() == 0)
        return 0;
    else {
        double reciprocalSum = 0;
        uint8_t c = 0;
        QMutableListIterator<double> i(m_last5);
        while (i.hasNext()) {
            double b = i.next();
            // If any value in buffer is 0, return 0 immediately
            if (b == 0.0)
                return 0.0;
            reciprocalSum += (1.0 / b);
            c++;
        }

        if (c > 0)
            return (c / reciprocalSum);  // Harmonic mean: n / (1/x1 + 1/x2 + ... + 1/xn)
        else
            return 0;
    }
}

double metric::average3sHarmonic() {
    // If current value is 0, return 0 immediately (user stopped pedaling)
    if (m_value == 0.0)
        return 0.0;

    if (m_last3.count() == 0)
        return 0;
    else {
        double reciprocalSum = 0;
        uint8_t c = 0;
        QMutableListIterator<double> i(m_last3);
        while (i.hasNext()) {
            double b = i.next();
            // If any value in buffer is 0, return 0 immediately
            if (b == 0.0)
                return 0.0;
            reciprocalSum += (1.0 / b);
            c++;
        }

        if (c > 0)
            return (c / reciprocalSum);  // Harmonic mean: n / (1/x1 + 1/x2 + ... + 1/xn)
        else
            return 0;
    }
}

double metric::average20s() {
    if (m_last20.count() == 0)
        return 0;
    else {
        double sum = 0;
        uint8_t c = 0;
        QMutableListIterator<double> i(m_last20);
        while (i.hasNext()) {
            double b = i.next();
            sum += b;
            c++;
        }

        if (c > 0)
            return (sum / c);
        else
            return 0;
    }
}


void metric::operator=(double v) { setValue(v); }

void metric::operator+=(double v) {
    if (m_held || m_afterHold) {
        m_afterHold = false;
        v = 0;
    }
    store(m_value + v, true, false);
}

void metric::addMeasured(double v) {
    m_afterHold = false;
    store(m_value + v, true, false);
}

void metric::hold(bool on) {
    if (m_held && !on)
        m_afterHold = true;
    m_held = on;
}

double metric::min() { return m_min; }

double metric::max() { return m_max; }

double metric::lapMin() { return m_lapMin; }

double metric::lapMax() { return m_lapMax; }

void metric::setPaused(bool p) { paused = p; }

void metric::clearLap(bool accumulator) {
    if (accumulator) {
        m_lapOffset = m_value;
        m_lapBeforeDrop = 0; // a lap taken before the next total shows what the drop was
    }
    m_lapMax = 0;
    m_lapTotValue = 0;
    m_lapCountValue = 0;
    m_lapMin = 999999999;
}

void metric::setLap(bool accumulator) { clearLap(accumulator); }

metric::State metric::state() const {
    State s;
    s.value = m_value - m_offset + m_resumed;
    s.total = m_totValue;
    s.count = m_countValue;
    s.min = m_min;
    s.max = m_max;
    s.lapValue = m_value - m_lapOffset;
    s.lapTotal = m_lapTotValue;
    s.lapCount = m_lapCountValue;
    s.lapMin = m_lapMin;
    s.lapMax = m_lapMax;
    s.counter = m_awaitsTotal ? m_interruptedCounter : (m_consoleCounter >= 0 ? m_consoleCounter : m_value);
    return s;
}

void metric::resume(const State &s, ResumeKind kind, double baseline) {
    if (kind == RESUME_COUNTER) {
        const double kept = m_firstTotal - m_beforeFirstTotal;
        if (m_restartedFrom > 0) {
            // the console has started again from zero: a baseline from before that is of no use
            if (baseline >= m_restartedFrom / 2) {
                baseline = 0;
            }
        } else if (m_value == 0 || m_value < baseline / 2) {
            // no total yet, or only a zero since (the driver may have added to it): the next one decides
            baseline = 0;
            m_firstTotal = 0;
        } else if (m_firstTotal > 0 && m_firstTotal >= s.counter / 2 && baseline <= m_beforeFirstTotal &&
                   m_value >= baseline + kept) {
            // the first total of the console came after the start of the workout under way, and was not its own
            baseline += kept;
        }
        m_awaitsTotal = m_firstTotal == 0;
        m_droppedFrom = 0;
        m_interruptedCounter = s.counter;
        m_offset = baseline;
        m_interrupted = s.value;
        m_resumed = s.value;
        m_lapOffset = baseline - s.lapValue;
    } else if (kind == RESUME_SUM) {
        m_value += s.value;
        m_interrupted = s.value;
        m_lapOffset += s.value - s.lapValue;
    }
    m_totValue += s.total;
    m_countValue += s.count;
    m_min = qMin(m_min, s.min);
    m_max = qMax(m_max, s.max);
    m_lapTotValue += s.lapTotal;
    m_lapCountValue += s.lapCount;
    m_lapMin = qMin(m_lapMin, s.lapMin);
    m_lapMax = qMax(m_lapMax, s.lapMax);
}

void metric::holdResumed(const State &s, ResumeKind kind) {
    if (kind == RESUME_AVERAGE) {
        return;
    }
    if (kind == RESUME_COUNTER) {
        m_offset = m_value;
        m_resumed = s.value;
        // the console may be back at its old total after Start
        m_valueBeforeDrop = s.value;
        m_lapBeforeDrop = s.lapValue;
    } else {
        m_value = s.value;
    }
    m_lapOffset = m_value - s.lapValue;
}

void metric::dropResumed() {
    if (m_resumed == 0) {
        m_value -= m_interrupted; // RESUME_SUM
    }
    m_offset = 0;
    m_lapOffset = 0;
    clear(false);
}

double metric::calculateMaxSpeedFromPower(double power, double inclination) {
    QSettings settings;
    double rolling_resistance =
        settings.value(QZSettings::rolling_resistance, QZSettings::default_rolling_resistance).toFloat();
    double twt = 9.8 * (settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() +
                        settings.value(QZSettings::bike_weight, QZSettings::default_bike_weight).toFloat());
    double aero = 0.22691607640851885;
    double hw = 0; // wind speed
    double tr = twt * ((inclination / 100.0) + rolling_resistance);
    double tran = 0.95;
    double p = power;
    double vel = 20;        // Initial guess
    const uint8_t MAX = 10; // maximum iterations
    double TOL = 0.05;      // tolerance
    for (int i = 1; i < MAX; i++) {
        double tv = vel + hw;
        double aeroEff = (tv > 0.0) ? aero : -aero;           // wind in face, must reverse effect
        double f = vel * (aeroEff * tv * tv + tr) - tran * p; // the function
        double fp = aeroEff * (3.0 * vel + hw) * tv + tr;     // the derivative
        double vNew = vel - f / fp;
        if (qAbs(vNew - vel) < TOL) {
            if (vNew < 0)
                return 0;
            else if (vNew > 19) // 19 m/s == 70 km/h
                return 70;
            return vNew * 3.6;
        } // success
        vel = vNew;
    }
    return 0.0; // failed to converge
}

double metric::calculatePowerFromSpeed(double speed, double inclination) {
    QSettings settings;
    double rolling_resistance =
        settings.value(QZSettings::rolling_resistance, QZSettings::default_rolling_resistance).toFloat();
    double v = speed / 3.6; // converted to m/s;
    double tv = v + 0;
    double tran = 0.95;
    const double aero = 0.22691607640851885;
    double A2Eff = (tv > 0.0) ? aero : -aero; // wind in face, must reverse effect
    double twt = 9.8 * (settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() +
                        settings.value(QZSettings::bike_weight, QZSettings::default_bike_weight).toFloat());
    double tr = twt * ((inclination / 100.0) + rolling_resistance);
    return (v * tr + v * tv * tv * A2Eff) / tran;
}

double metric::calculateSpeedFromPower(double power, double inclination, double speed, double deltaTimeSeconds,
                                       double speedLimit) {
    QSettings settings;
    double speed_gain = settings.value(QZSettings::speed_gain, QZSettings::default_speed_gain).toDouble();
    double speed_offset = settings.value(QZSettings::speed_offset, QZSettings::default_speed_offset).toDouble();
    if (inclination < -5)
        inclination = -5;
    if (speed_offset != QZSettings::default_speed_offset)
        speed -= speed_offset;
    if (speed_gain != QZSettings::default_speed_gain)
        speed /= speed_gain;

    // Work in SI units. Power is force times velocity, not force.
    // Use the same road-load model and drivetrain efficiency as calculatePowerFromSpeed().
    const double fullWeight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() +
                              settings.value(QZSettings::bike_weight, QZSettings::default_bike_weight).toFloat();
    const double rollingResistance =
        settings.value(QZSettings::rolling_resistance, QZSettings::default_rolling_resistance).toFloat();
    const double aero = 0.22691607640851885;
    const double roadForce = 9.8 * fullWeight * (inclination / 100.0 + rollingResistance);
    const double wheelPower = 0.95 * qMax(0.0, power);
    const double limit = speedLimit > 0 ? qMin(70.0, speedLimit) : 70.0;
    double v = std::isfinite(speed) ? qMax(0.0, speed / 3.6) : 0.0;

    if (!std::isfinite(fullWeight) || fullWeight <= 0.0 ||
        !std::isfinite(power) || !std::isfinite(roadForce) ||
        !std::isfinite(deltaTimeSeconds) || deltaTimeSeconds <= 0.0)
        return qMin(v * 3.6, limit);

    // Limit a stale telemetry gap to one minute and integrate in short steps.
    // Over each step, hold road load constant and use the mean velocity in
    // the work-energy balance:
    // m * (vNext^2 - v^2) / 2 = P * dt - F * dt * (v + vNext) / 2.
    // Solving for vNext avoids dividing by zero when starting from rest.
    const double elapsed = qMin(deltaTimeSeconds, 60.0);
    const int steps = static_cast<int>(std::ceil(elapsed / 0.1));
    const double dt = elapsed / steps;
    for (int i = 0; i < steps; ++i) {
        const double resistForce = roadForce + aero * v * v;
        const double b = resistForce * dt / (2.0 * fullWeight);
        const double vNext = std::hypot(v - b, std::sqrt(2.0 * wheelPower * dt / fullWeight)) - b;
        v = qBound(0.0, vNext, limit / 3.6);
    }
    return v * 3.6;
}

double metric::calculateWeightLoss(double kcal) {
    return kcal / 7716.1854; // comes from 1 lbs = 3500 kcal. Converted to kg
}

struct IntervalBest {
    double avg = 0;
    int64_t start = 0;
    int64_t stop = 0;
};

struct CompareBests {
    // Sort by decreasing power and increasing start time.
    bool operator()(const IntervalBest &a, const IntervalBest &b) const {
        if (a.avg > b.avg)
            return true;
        if (b.avg > a.avg)
            return false;
        return a.start < b.start;
    }
};

double metric::powerPeak(QList<SessionLine> *session, int seconds) {
    QList<IntervalBest> bests;
    QList<IntervalBest> _results;

    uint windowSize = seconds;
    double total = 0.0;
    QList<const SessionLine *> window;

    if (session->count() == 0)
        return -1;

           // ride is shorter than the window size!
    if (windowSize > session->last().elapsedTime)
        return -1;

    int i = 0;
    // We're looking for intervals with durations in [windowSizeSecs, windowSizeSecs + secsDelta).
    foreach (SessionLine point, *session) {

        total += point.watt;
        window.append(&session->at(i));
        double duration = window.last()->elapsedTime - window.first()->elapsedTime;

        if (duration >= windowSize) {
            double start = window.first()->elapsedTime;
            double stop = window.last()->elapsedTime;
            double avg = total / duration;
            IntervalBest b;
            b.start = start;
            b.stop = stop;
            b.avg = avg;
            bests.append(b);

            total -= window.first()->watt;
            window.removeFirst();
        }
        i++;
    }

    std::sort(bests.begin(), bests.end(), CompareBests());

    if(bests.length() > 0)
        return bests.first().avg;
    else
        return 0;
}

// VO2 (L/min) = 0.0108 x power (W) + 0.007 x body mass (kg)
// power = 5 min peak power for a specific ride
double metric::calculateVO2Max(QList<SessionLine> *session) {       
    double peak = powerPeak(session, 5*60);
    // -1: shorter than 5 min; 0: no power data or no full window. The formula would still give about 7
    if (peak <= 0)
        return 0;
    QSettings settings;
    return ((0.0108 * peak + 0.007 * settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()) /
            settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()) *
           1000.0;
}

double metric::calculateKCalfromHR(double HR_AVG, double elapsed) {
    /*
         * If VO2 max is unknown, the following formulas would apply:

Women:

    CB = T * (0.4472*H - 0.1263*W + 0.074*A - 20.4022) / 4.184

         Men:

        CB = T * (0.6309*H + 0.1988*W + 0.2017*A - 55.0969) / 4.184

             Where:

        CB is the number of calories burned;
    T is the duration of exercise in minutes;
    H is your average heart rate in beats per minute;
    W is your weight in kilograms; and
        A is your age in years.
            */

    QSettings settings;
    QString sex = settings.value(QZSettings::sex, QZSettings::default_sex).toString();
    double weight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    double age = settings.value(QZSettings::age, QZSettings::default_age).toDouble();
    double T = elapsed / 60;
    double H = HR_AVG;
    double W = weight;
    double A = age;
    if (sex.toLower().contains("female")) {
        return (T * ((0.4472 * H) - (0.1263 * W) + (0.074 * A) - 20.4022) / 4.184);
    } else {
        return (T * ((0.6309 * H) + (0.1988 * W) + (0.2017 * A) - 55.0969) / 4.184);
    }
}

double metric::calculateBMR() {
    // Calculate Basal Metabolic Rate using Mifflin-St Jeor equation
    // BMR (kcal/day) for males: 10 * weight(kg) + 6.25 * height(cm) - 5 * age + 5
    // BMR (kcal/day) for females: 10 * weight(kg) + 6.25 * height(cm) - 5 * age - 161
    
    QSettings settings;
    QString sex = settings.value(QZSettings::sex, QZSettings::default_sex).toString();
    double weight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    double age = settings.value(QZSettings::age, QZSettings::default_age).toDouble();
    double height = settings.value(QZSettings::height, QZSettings::default_height).toDouble();
    
    // Full Mifflin-St Jeor equation with height
    if (sex.toLower().contains("female")) {
        return (10 * weight) + (6.25 * height) - (5 * age) - 161;
    } else {
        return (10 * weight) + (6.25 * height) - (5 * age) + 5;
    }
}

double metric::calculateActiveKCal(double totalKCal, double elapsed) {
    QSettings settings;
    bool activeOnly = settings.value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool();
    
    if (!activeOnly) {
        return totalKCal; // Return total calories if active-only mode is disabled
    }
    
    // Calculate BMR in calories per second
    double bmrPerDay = calculateBMR();
    double bmrPerSecond = bmrPerDay / (24.0 * 60.0 * 60.0); // Convert from calories/day to calories/second
    
    // Calculate BMR calories for the elapsed time
    double bmrForElapsed = bmrPerSecond * elapsed;
    
    // Active calories = Total calories - BMR calories for the elapsed time
    double activeKCal = totalKCal - bmrForElapsed;
    
    // Ensure we don't return negative calories
    return activeKCal > 0 ? activeKCal : 0;
}
