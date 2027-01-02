
#include "rower.h"
#include "qdebugfixup.h"
#include <QSettings>
#include <cmath>

rower::rower() {}

void rower::changeSpeed(double speed) {
    qDebug() << "changeSpeed" << speed;
    RequestedSpeed = speed;
    if (autoResistanceEnable)
        requestSpeed = speed;
}
void rower::changeResistance(resistance_t resistance) {
    // Target Resistance changes the difficulty multiplier and then feeds the current
    // hardware resistance back into this method. If telemetry changes at the same
    // time, keep the previous raw request as the stable base instead of multiplying
    // the new telemetry value by the new difficulty.
    if (lastRawRequestedResistanceValue != -1 &&
        lastRawRequestedResistanceDifficult != m_difficult &&
        resistance == currentResistance().value()) {
        resistance = lastRawRequestedResistanceValue;
    }

    lastRawRequestedResistanceValue = resistance;
    lastRawRequestedResistanceDifficult = m_difficult;
    if (autoResistanceEnable) {
        requestResistance = (resistance * m_difficult) + gears();;
        emit resistanceChanged(requestResistance);
    }
    RequestedResistance = (resistance * m_difficult) + gears();;
}

double rower::gears() { return m_gears; }
void rower::setGears(double gears) {
    QSettings settings;
    qDebug() << "setGears" << gears;
    m_gears = gears;
    if (settings.value(QZSettings::gears_restore_value, QZSettings::default_gears_restore_value).toBool())
        settings.setValue(QZSettings::gears_current_value, m_gears);
    if (lastRawRequestedResistanceValue != -1) {
        changeResistance(lastRawRequestedResistanceValue);
    }
}

void rower::changeRequestedPelotonResistance(int8_t resistance) { RequestedPelotonResistance = resistance; }
void rower::changeCadence(int16_t cadence) { RequestedCadence = cadence; }
void rower::changePower(int32_t power) {
    RequestedPower = power;
    qDebug() << "rower::changePower" << power;
}
double rower::currentCrankRevolutions() { return CrankRevs; }
uint16_t rower::lastCrankEventTime() { return LastCrankEventTime; }
metric rower::lastRequestedResistance() { return RequestedResistance; }
metric rower::lastRequestedPelotonResistance() { return RequestedPelotonResistance; }
metric rower::lastRequestedCadence() { return RequestedCadence; }
metric rower::lastRequestedPower() { return RequestedPower; }
metric rower::currentResistance() { return Resistance; }
metric rower::currentStrokesCount() { return StrokesCount; }

void rower::holdCounters(bool on) {
    bluetoothdevice::holdCounters(on);
    StrokesCount.hold(on && !liveCadence());
}

metric rower::currentStrokesLength() { return StrokesLength; }
uint8_t rower::fanSpeed() { return FanSpeed; }
bool rower::connected() { return false; }
uint16_t rower::watts() { return 0; }
metric rower::pelotonResistance() { return m_pelotonResistance; }
resistance_t rower::pelotonToBikeResistance(int pelotonResistance) { return pelotonResistance; }
resistance_t rower::resistanceFromPowerRequest(uint16_t power) { return power / 10; } // in order to have something
// a replayed workout is not overwritten by the sensors
void rower::cadenceSensor(uint8_t cadence) {
    if (!WorkoutReplay::instance()->running())
        Cadence.setValue(cadence);
}
void rower::powerSensor(uint16_t power) {
    if (!WorkoutReplay::instance()->running())
        m_watt.setValue(power, false);
}
double rower::requestedSpeed() { return requestSpeed; }

uint16_t rower::calculateWattsFromHeartRate(double heartRate, double cadence, double speed,
                                          double hr1, double watts1, double hr2, double watts2) {
    if (!std::isfinite(heartRate) || !std::isfinite(cadence) || !std::isfinite(speed) ||
        !std::isfinite(hr1) || !std::isfinite(hr2) || !std::isfinite(watts1) || !std::isfinite(watts2) ||
        heartRate <= 0 || cadence <= 0 || speed <= 0 || hr1 <= 0 || hr2 <= 0 ||
        hr1 == hr2 || watts1 < 0 || watts2 < 0) {
        return 0;
    }
    const double estimate = watts1 + (heartRate - hr1) * (watts2 - watts1) / (hr2 - hr1);
    if (!std::isfinite(estimate))
        return 0;
    return static_cast<uint16_t>(qRound(qBound(0.0, estimate, 2000.0)));
}

double rower::calculateSpeedFromPower(double watts) {
    if (!std::isfinite(watts) || watts <= 0)
        return 0.0;
    // Concept2: watts = 2.8 * (meters/second)^3; convert m/s to km/h.
    return 3.6 * std::cbrt(watts / 2.8);
}

double rower::calculateWattsFromPace(double paceSeconds) {
    // Concept2 Rowing Power Formula: Watts = 2.8 / (pace_in_seconds / 500)^3
    // Which simplifies to: Watts = 2.8 * (500 / pace_in_seconds)^3
    if (paceSeconds <= 0)
        return 0;

    double velocity = 500.0 / paceSeconds;  // meters per second for 500m split
    return 2.8 * velocity * velocity * velocity;
}

BLUETOOTH_TYPE rower::deviceType() { return ROWING; }

QMap<QString, bluetoothdevice::WorkoutMetric> rower::workoutMetrics() {
    QMap<QString, WorkoutMetric> r = bluetoothdevice::workoutMetrics();
    // its own Resistance, which hides the one of bluetoothdevice
    r.insert(QStringLiteral("resistance"), {&Resistance, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("pelotonresistance"), {&m_pelotonResistance, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("strokes"), {&StrokesCount, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("strokeslength"), {&StrokesLength, metric::RESUME_AVERAGE});
    return r;
}

void rower::workoutResumed(const QMap<QString, metric::State> &state) {
    Q_UNUSED(state);
    // the pace of the last 500 m goes by the odometer, which has just jumped
    qDeleteAll(speedLast500mValues);
    speedLast500mValues.clear();
}

void rower::clearStats() {

    moving.clear(true);
    elapsed.clear(true);
    Speed.clear(false);
    KCal.clear(true);
    Distance.clear(true);
    Distance1s.clear(true);
    Heart.clear(false);
    m_jouls.clear(true);
    elevationAcc = 0;
    m_watt.clear(false);
    WeightLoss.clear(false);
    StrokesCount.clear(false);
    StrokesLength.clear(false);

    RequestedPelotonResistance.clear(false);
    RequestedResistance.clear(false);
    RequestedCadence.clear(false);
    RequestedPower.clear(false);
    m_pelotonResistance.clear(false);
    Cadence.clear(false);
    Resistance.clear(false);
    WattKg.clear(false);

    speedLast500mValues.clear();

    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].clear(false);
        hrZonesSeconds[i].setValue(0);
    }    
}

void rower::setPaused(bool p) {

    paused = p;
    moving.setPaused(p);
    elapsed.setPaused(p);
    Speed.setPaused(p);
    KCal.setPaused(p);
    Distance.setPaused(p);
    Distance1s.setPaused(p);
    Heart.setPaused(p);
    m_jouls.setPaused(p);
    m_watt.setPaused(p);
    WeightLoss.setPaused(p);
    m_pelotonResistance.setPaused(p);
    Cadence.setPaused(p);
    Resistance.setPaused(p);
    RequestedPelotonResistance.setPaused(p);
    RequestedResistance.setPaused(p);
    RequestedCadence.setPaused(p);
    RequestedPower.setPaused(p);
    StrokesCount.setPaused(p);
    StrokesLength.setPaused(p);
    WattKg.setPaused(p);

    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setPaused(p);
    }    
}

void rower::setLap() {

    moving.setLap(true);
    elapsed.setLap(true);
    Speed.setLap(false);
    KCal.setLap(true);
    Distance.setLap(true);
    Distance1s.setLap(true);
    Heart.setLap(false);
    m_jouls.setLap(true);
    m_watt.setLap(false);
    WeightLoss.setLap(false);
    StrokesCount.setLap(false);
    StrokesLength.setLap(false);

    RequestedPelotonResistance.setLap(false);
    RequestedResistance.setLap(false);
    RequestedCadence.setLap(false);
    RequestedPower.setLap(false);
    m_pelotonResistance.setLap(false);
    Cadence.setLap(false);
    Resistance.setLap(false);
    WattKg.setLap(false);

    speedLast500mValues.clear();
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setLap(false);
    }    
}

// min/500m
QTime rower::averagePace() {

    QSettings settings;
    // bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    /*if (miles) {
        unit_conversion = 0.621371;
    }*/
    if (Speed.average() == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed.average() * unit_conversion * 2.0; //*2 in order to change from min/km to min/500m
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

// min/500m
QTime rower::maxPace() {

    QSettings settings;
    // bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    /*if (miles) {
        unit_conversion = 0.621371;
    }*/
    if (Speed.max() == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed.max() * unit_conversion * 2.0; //*2 in order to change from min/km to min/500m
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

// min/500m
QTime rower::currentPace() { return speedToPace(Speed.value()); }

// min/500m
QTime rower::lastPace500m() {

    QSettings settings;
    // bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const double unit_conversion = 1.0;
    // rowers are always in meters!
    /*if (miles) {
        unit_conversion = 0.621371;
    }*/

    // last 500m speed calculation
    if (!paused && Speed.value() > 0) {
        double o = odometer();
        speedLast500mValues.append(new rowerSpeedDistance(o, Speed.value()));
        while (o > speedLast500mValues.first()->distance + 0.5) {
            delete speedLast500mValues.first();
            speedLast500mValues.removeFirst();
        }
    }

    if (speedLast500mValues.count() == 0)
        return QTime(0, 0, 0, 0);

    double avg = 0;
    for (int i = 0; i < speedLast500mValues.count(); i++)
        avg += speedLast500mValues.at(i)->speed;
    avg = avg / (double)speedLast500mValues.count();

    double speed = avg * unit_conversion * 2.0; //*2 in order to change from min/km to min/500m
    return QTime(0, (int)(1.0 / (speed / 60.0)),
                 (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
}

// min/500m
QTime rower::lastRequestedPace() { return speedToPace(lastRequestedSpeed().value()); }

// min/500m
QTime rower::speedToPace(double Speed) {
    QSettings settings;
    // bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const double unit_conversion = 1.0;
    // rowers are always in meters!
    /*if (miles) {
        unit_conversion = 0.621371;
    }*/
    if (Speed == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed * unit_conversion * 2.0; //*2 in order to change from min/km to min/500m
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}
