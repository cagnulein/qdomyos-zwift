#include "treadmill.h"
#include <algorithm>
#include <cmath>
#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#endif
#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif
#include <QSettings>
#include <cmath>

static double gradeAdjustedCost(double gradePercent) {
    const double i = gradePercent / 100.0;
    return (155.4 * std::pow(i, 5)) - (30.4 * std::pow(i, 4)) - (43.3 * std::pow(i, 3)) +
           (46.3 * std::pow(i, 2)) + (19.5 * i) + 3.6;
}

static double gradeAdjustedEquivalentSpeed(double speedKmh, double gradePercent) {
    static const double flatCost = gradeAdjustedCost(0.0);
    const double slopeCost = gradeAdjustedCost(gradePercent);
    if (speedKmh <= 0.0 || slopeCost <= 0.0) {
        return 0.0;
    }
    return speedKmh * (slopeCost / flatCost);
}

treadmill::treadmill() {}

// The virtual FTMS interface advertises broad capabilities so training apps can
// request targets even when the attached treadmill's limits are unknown. The
// existing QZ speed/incline settings and the physical driver remain responsible
// for applying supported targets. Model-specific drivers can override these ranges.
bluetoothdevice::VirtualTreadmillControl treadmill::virtualTreadmillControl() const {
    VirtualTreadmillControl control;
    control.enabled = true;
    // 0–50.00 km/h, in 0.10 km/h increments (FTMS speed units: 0.01 km/h).
    control.speedRange = QByteArray::fromHex("000088130a00");
    // -50.0% to +50.0%, in 0.1% increments (FTMS incline units: 0.1%).
    control.inclineRange = QByteArray::fromHex("0cfef4010100");
    return control;
}

void treadmill::changeSpeed(double speed) {
    // Reset target watts only if called from external source
    if (!callingFromFollowPower) {
        targetWatts = -1;
        qDebug() << "External speed change - resetting power following mode";
    }

    QSettings settings;
    double treadmill_speed_max = settings.value(QZSettings::treadmill_speed_max, QZSettings::default_treadmill_speed_max).toDouble();
    double treadmill_speed_min = settings.value(QZSettings::treadmill_speed_min, QZSettings::default_treadmill_speed_min).toDouble();
    bool stryd_speed_instead_treadmill = settings.value(QZSettings::stryd_speed_instead_treadmill, QZSettings::default_stryd_speed_instead_treadmill).toBool();
    const bool closedLoopEnabled =
        settings.value(QZSettings::treadmill_runn_closed_loop, QZSettings::default_treadmill_runn_closed_loop).toBool() &&
        stryd_speed_instead_treadmill &&
        !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
             .toString().startsWith(QStringLiteral("Disabled")) &&
        !settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();

    m_lastRawSpeedRequested = speed;


    speed /= settings.value(QZSettings::speed_gain, QZSettings::default_speed_gain).toDouble();
    speed -= settings.value(QZSettings::speed_offset, QZSettings::default_speed_offset).toDouble();

    if(speed > treadmill_speed_max) {
        speed = treadmill_speed_max;
        qDebug() << "speed override due to treadmill_speed_max" << speed;
    }

    if(speed < treadmill_speed_min && speed > 0) {
        speed = treadmill_speed_min;
        qDebug() << "speed override due to treadmill_speed_min" << speed;
    }

    if(stryd_speed_instead_treadmill && !closedLoopEnabled && Speed.value() > 0) {
        double delta = (Speed.value() - rawSpeed.value());
        double correctionThreshold =
            settings.value(QZSettings::power_sensor_speed_correction_threshold,
                           QZSettings::default_power_sensor_speed_correction_threshold)
                .toDouble() /
            100.0;
        double maxAllowedDelta = speed * correctionThreshold;

        if (std::abs(delta) <= maxAllowedDelta) {
            qDebug() << "stryd_speed_instead_treadmill so override speed by " << delta;
            speed -= delta;
        } else {
            qDebug() << "Delta" << delta << "exceeds" << (correctionThreshold * 100.0) << "% threshold of"
                     << maxAllowedDelta << "- not applying correction";
        }
    }
    qDebug() << "changeSpeed" << speed << autoResistanceEnable << m_difficult << m_difficult_offset << m_lastRawSpeedRequested;
    RequestedSpeed = (speed * m_difficult) + m_difficult_offset;
    if (autoResistanceEnable)
        requestSpeed = (speed * m_difficult) + m_difficult_offset;
    if (closedLoopEnabled && autoResistanceEnable && requestSpeed >= 5.0 &&
        m_lastRawSpeedRequested >= 5.0) {
        m_runnController.start(RequestedSpeed.value(), requestSpeed, QDateTime::currentMSecsSinceEpoch());
        qDebug() << "Runn closed-loop: requested" << m_lastRawSpeedRequested
                 << "motor target" << m_runnController.target()
                 << "initial motor command" << requestSpeed;
    } else {
        m_runnController.reset();
    }
}
void treadmill::changeInclination(double grade, double inclination) {    
    QSettings settings;
    double treadmill_incline_min = settings.value(QZSettings::treadmill_incline_min, QZSettings::default_treadmill_incline_min).toDouble();
    double treadmill_incline_max = settings.value(QZSettings::treadmill_incline_max, QZSettings::default_treadmill_incline_max).toDouble();
    double step = settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline).toDouble();
    bool stryd_inclination_instead_treadmill = settings.value(QZSettings::stryd_inclination_instead_treadmill, QZSettings::default_stryd_inclination_instead_treadmill).toBool();

    if(grade < treadmill_incline_min) {
        grade = treadmill_incline_min;
        qDebug() << "grade override due to treadmill_incline_min" << grade;
    } else if(grade > treadmill_incline_max) {
        grade = treadmill_incline_max;
        qDebug() << "grade override due to treadmill_incline_max" << grade;
    }

    if(stryd_inclination_instead_treadmill) {
        double delta = (Inclination.value() - rawInclination.value());
        double maxAllowedDelta = grade * 0.20; // 20% of the inclination request

        if (std::abs(delta) <= maxAllowedDelta) {
            qDebug() << "stryd_inclination_instead_treadmill so override inclination by " << delta;
            grade -= delta;
        } else {
            qDebug() << "Delta" << delta << "exceeds 20% threshold of" << maxAllowedDelta << "- not applying correction";
        }
    }

    m_lastRawInclinationRequested = grade;
    Q_UNUSED(inclination);
    qDebug() << "changeInclination" << grade << autoResistanceEnable << m_inclination_difficult
             << m_inclination_difficult_offset;
    
    // Calculate the raw requested inclination
    double rawInclination = (grade * m_inclination_difficult) + m_inclination_difficult_offset;
    
    // Round to nearest step
    RequestedInclination = round(rawInclination / step) * step;
    
    if (autoResistanceEnable) {
        requestInclination = RequestedInclination.value();  // Use the rounded value here as well
    }
}
void treadmill::changeSpeedAndInclination(double speed, double inclination) {
    changeSpeed(speed);
    changeInclination(inclination, inclination);
}

bool treadmill::requestFtmsStop(bool pause) {
    if (!canStartStop() || !virtualTreadmillControl().enabled)
        return false;

    // Cancel a queued Start, and let a later Finish supersede a pending Pause.
    requestStart = -1;
    requestPause = -1;
    stop(pause);
    return true;
}

void treadmill::stop(bool pause) {
    m_runnController.reset();
    bluetoothdevice::stop(pause);
}

void treadmill::updateRunnClosedLoop() {
    if (!m_runnController.active()) return;
    QSettings settings;
    const bool configured =
        settings.value(QZSettings::treadmill_runn_closed_loop, QZSettings::default_treadmill_runn_closed_loop).toBool() &&
        settings.value(QZSettings::stryd_speed_instead_treadmill, QZSettings::default_stryd_speed_instead_treadmill).toBool() &&
        !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
             .toString().startsWith(QStringLiteral("Disabled")) &&
        !settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();
    if (!configured || paused || !autoResistanceEnable || requestStop != -1 || requestPause != -1) {
        qDebug() << "Runn closed-loop: cancelled by settings, pause, stop, or manual control mode";
        m_runnController.reset();
        return;
    }
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    const std::int64_t age = now - rawSpeed.lastChanged().toMSecsSinceEpoch();
    // Only devices updating rawSpeed through parseSpeed() expose independent
    // machine feedback. Without that, never issue a blind motor correction.
    if (age < 0 || age > 3000) return;

    const std::int64_t lastRunn = Speed.lastChanged().toMSecsSinceEpoch();
    if (lastRunn > 0 && lastRunn <= now && now - lastRunn <= 2500)
        m_runnController.sample(Speed.valueRaw(), lastRunn);

    // Existing speed requests always have priority over feedback correction.
    if (requestSpeed != -1) return;
    const double threshold =
        settings.value(QZSettings::power_sensor_speed_correction_threshold,
                       QZSettings::default_power_sensor_speed_correction_threshold).toDouble() / 100.0;
    const double minSpeed =
        std::max(0.0, settings.value(QZSettings::treadmill_speed_min, QZSettings::default_treadmill_speed_min).toDouble());
    const double maxSpeed =
        settings.value(QZSettings::treadmill_speed_max, QZSettings::default_treadmill_speed_max).toDouble();
    const bool machineRunning = rawSpeed.value() >= 0.5;
    const auto decision = m_runnController.update(now, machineRunning, rawSpeed.value(), age,
                                                   minSpeed, maxSpeed, threshold);
    if (decision.cancelled) {
        qDebug() << "Runn closed-loop: cancelled" << decision.reason;
    } else if (decision.changed) {
        requestSpeed = decision.command;
        qDebug() << "Runn closed-loop: target" << m_runnController.target()
                 << "Runn filtered" << decision.filtered << "machine" << rawSpeed.value()
                 << "motor command" << requestSpeed;
    }
}

void treadmill::onTrainingProgramTransition() {
    targetWatts = -1;
    m_followPowerLastSpeedWhenTargetSet = -1;
    m_followPowerSuppressedUntil = QDateTime::currentDateTime().addMSecs(5000);
    qDebug() << "Training program transition detected - temporarily suspending power-follow speed adjustments";
}
metric treadmill::currentInclination() { return Inclination; }
bool treadmill::connected() { return false; }
BLUETOOTH_TYPE treadmill::deviceType() { return TREADMILL; }

double treadmill::minStepInclination() { return 0.5; }
double treadmill::minStepSpeed() { return 0.5; }

void treadmill::update_metrics(bool watt_calc, const double watts, const bool from_accessory) {

    QDateTime current = QDateTime::currentDateTime();
    double deltaTime = (((double)_lastTimeUpdate.msecsTo(current)) / ((double)1000.0));
    QSettings settings;
    bool power_as_treadmill =
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();

    simulateInclinationWithSpeed();
    if(!from_accessory)
        followPowerBySpeed();
    if (!from_accessory)
        updateRunnClosedLoop();

    if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                .toString()
                .startsWith(QStringLiteral("Disabled")) == false &&
        !power_as_treadmill)
        watt_calc = false;

    if (!_firstUpdate && !paused) {
        const bool clockRunning =
            currentSpeed().value() > 0.0 || settings.value(QZSettings::continuous_moving, true).toBool();
        if (clockRunning) {
            elapsed += deltaTime;
        }
        accumulateCalories(deltaTime, clockRunning);
        if (currentSpeed().value() > 0.0) {

            moving += deltaTime;
            if (watt_calc) {
                m_watt = watts;
            }
            m_jouls += (m_watt.value() * deltaTime);
            // from the calories shown, so it agrees with them
            WeightLoss = metric::calculateWeightLoss(m_calories.shown(KCal.value()));
            WattKg = m_watt.value() / settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();

            if (Cadence.value() > 0 && instantaneousStrideLengthCMAvailableFromDevice == false) {
                InstantaneousStrideLengthCM = ((Speed.value() / 60.0) * 100000) / Cadence.value();
            }
        } else if (m_watt.value() > 0) {
            m_watt = 0;
            WattKg = 0;
        }
    } else if (paused && settings.value(QZSettings::instant_power_on_pause, QZSettings::default_instant_power_on_pause)
                             .toBool()) {
        if (watt_calc) {
            m_watt = watts;
        }
        WattKg = m_watt.value() / settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    } else if (m_watt.value() > 0) {
        m_watt = 0;
        WattKg = 0;
    }

    METS = calculateMETS();
    if (currentInclination().value() > 0)
        elevationAcc += (currentSpeed().value() / 3600.0) * 1000.0 * (currentInclination().value() / 100.0) * deltaTime;
    else if (currentInclination().value() < 0)
        negativeElevationAcc += (currentSpeed().value() / 3600.0) * 1000.0 * fabs(currentInclination().value() / 100.0) * deltaTime;

    _lastTimeUpdate = current;
    _firstUpdate = false;

    // Update iOS Live Activity with throttling
    update_ios_live_activity();
}

uint16_t treadmill::wattsCalc(double weight, double speed, double inclination) {
    uint16_t watts = 0;
    if (speed > 0) {
        // calc Watts ref. https://alancouzens.com/blog/Run_Power.html
        double pace = 60 / speed;
        double VO2R = 210.0 / pace;
        double VO2A = (VO2R * weight) / 1000.0;
        double hwatts = 75 * VO2A;
        double vwatts = ((9.8 * weight) * (inclination / 100.0));
        watts = hwatts + vwatts;
    }
    return watts;
}

// Treadmill energy model.
//
// Walking: "Minimum Mechanics" equation, Ludlow & Weyand, J Appl Physiol 123:1288 (2017), in the
// form printed in Weyand et al., J Appl Physiol 131:1272 (2021) Table 1 (V'O2 in mL O2/kg/min,
// s in m/s, g in % grade, no load, treadmill terrain factor 1.0):
//   g >= 0: 3.05 + 0.32 g + 3.28 + (1 + 0.19 g) 2.66 s^2
//   g <  0: 3.05 + 0.73 (3.28 + 2.66 s^2)
// In the 2021 field study it predicted measured walking energy within +4% (ACSM +13%,
// Pandolf +17%, Looney +20%). 3.05 is the resting rate of the study subjects; here the
// person's own resting rate (Mifflin-St Jeor, the formula QZ already uses for active
// calories) replaces it, as Ludlow & Weyand 2016 did with population resting rates.
// Fitted on 0.4-1.6 m/s; faster walking up to the gait switch is an extrapolation.
//
// Running: ACSM net running cost, 0.2 S + 0.9 S G (S m/min, G fractional grade, downhill
// treated as level as in ACSM), plus the same resting rate.
//
// Gait switch: walk-run transition at Froude number v^2/(g L) = 0.5 (Kram et al., J Exp Biol
// 200:821, 1997) with leg length L = 0.5 x height. For a 1.72 m adult that gives 2.05 m/s,
// matching the 2.06 m/s preferred transition speed measured by Hreljac (MSSE 25:1158, 1993).
//
// Oxygen to energy: 20.1 J per mL O2 (Weyand 2021; measured field RER 0.83 gave 20.2).
double treadmill::walkRunTransitionKmh(double heightCm) { return TreadmillCalories::walkRunTransitionKmh(heightCm); }

double treadmill::kcalPerMinute(double speedKmh, double inclinePct, double weightKg, double heightCm,
                                double restingKcalPerDay, bool *running) {
    return TreadmillCalories::kcalPerMinute(speedKmh, inclinePct, weightKg, heightCm, restingKcalPerDay, running);
}

bool treadmill::caloriesModelEnabled() {
    // a console that reports its own calories keeps them; with a power measurement (an external
    // power sensor, or a Stryd used as the treadmill) the measured watts already reflect the
    // effort, so the power-based value stays (as in #4734)
    if (caloriesFromConsole || externalPowerMeasured())
        return false;
    QSettings settings;
    return settings.value(QZSettings::treadmill_calories_model, QZSettings::default_treadmill_calories_model)
        .toBool();
}

// Called from update_metrics() while the session is not paused: the total grows with the update
// loop, however often the calories are read.
void treadmill::accumulateCalories(double deltaTime, bool clockRunning) {
    QSettings settings;
    TreadmillCalories::Tick t;
    t.dtSec = deltaTime;
    t.clockRunning = clockRunning;
    t.useModel = caloriesModelEnabled();
    t.legacyKcal = KCal.value();
    if (t.useModel) {
        t.speedKmh = currentSpeed().value();
        t.inclinePct = currentInclination().value();
        t.weightKg = settings.value(QZSettings::weight, QZSettings::default_weight).toDouble();
        t.heightCm = settings.value(QZSettings::height, QZSettings::default_height).toDouble();
        t.restingKcalPerDay = metric::calculateBMR();
    }
    const double add = m_calories.tick(t);
    modelKCal += add;
    if (t.useModel)
        qDebug() << QStringLiteral("treadmill calories model:") << "speed" << t.speedKmh << "incline"
                 << t.inclinePct << (m_calories.lastRunning() ? "run" : "walk") << "kcal/min"
                 << m_calories.lastKcalPerMinute() << "dt" << deltaTime << "clock" << clockRunning << "total"
                 << modelKCal.value();
}

metric treadmill::calories() {
    // the power-based value, exactly as before, until the model has been used in this session
    if (!m_calories.modelUsed())
        return bluetoothdevice::calories();
    QSettings settings;
    if (settings.value(QZSettings::calories_from_hr, QZSettings::default_calories_from_hr).toBool() &&
        Heart.value() > 0)
        return bluetoothdevice::calories();
    if (settings.value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool()) {
        setActiveCalories(modelKCal);
        return activeKCal;
    }
    return modelKCal;
}

metric treadmill::totalCalories() {
    if (!m_calories.modelUsed())
        return bluetoothdevice::totalCalories();
    QSettings settings;
    if (settings.value(QZSettings::calories_from_hr, QZSettings::default_calories_from_hr).toBool() &&
        Heart.value() > 0)
        return bluetoothdevice::totalCalories();
    return modelKCal;
}

uint16_t treadmill::watts(double weight) {
    if(!powerReceivedFromPowerSensor) {
        uint16_t watts = wattsCalc(weight, currentSpeed().value(), currentInclination().value());
        m_watt.setValue(watts);
    }
    return m_watt.value();
}

QMap<QString, bluetoothdevice::WorkoutMetric> treadmill::workoutMetrics() {
    QMap<QString, WorkoutMetric> r = bluetoothdevice::workoutMetrics();
    r.insert(QStringLiteral("modelkcal"), {&modelKCal, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("rawspeed"), {&rawSpeed, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("rawinclination"), {&rawInclination, metric::RESUME_AVERAGE});
    return r;
}

QMap<QString, metric::State> treadmill::workoutState() {
    QMap<QString, metric::State> r = bluetoothdevice::workoutState();
    // only says that the calories shown are those of the energy model
    if (m_calories.modelUsed())
        r.insert(QStringLiteral("caloriesmodel"), metric::State());
    return r;
}

void treadmill::workoutResumed(const QMap<QString, metric::State> &state) {
    m_calories.resume(state.contains(QStringLiteral("caloriesmodel")), KCal.value(), modelKCal.value());
}

void treadmill::clearStats() {

    moving.clear(true);
    elapsed.clear(true);
    Speed.clear(false);
    rawSpeed.clear(false);
    rawInclination.clear(false);
    KCal.clear(true);
    modelKCal.clear(true);
    m_calories.reset(KCal.value());
    Distance.clear(true);
    Distance1s.clear(true);
    // Keep the raw accumulated steps but start the next QZ session from zero.
    StepCount.clear(true);
    Heart.clear(false);
    m_jouls.clear(true);
    elevationAcc = 0;
    negativeElevationAcc = 0;
    m_watt.clear(false);
    WeightLoss.clear(false);
    WattKg.clear(false);
    Cadence.clear(false);

    Inclination.clear(false);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].clear(false);
        hrZonesSeconds[i].setValue(0);
    }    
}

void treadmill::setPaused(bool p) {

    if (p) m_runnController.reset();
    paused = p;
    moving.setPaused(p);
    elapsed.setPaused(p);
    Speed.setPaused(p);
    rawSpeed.setPaused(p);
    rawInclination.setPaused(p);
    KCal.setPaused(p);
    modelKCal.setPaused(p);
    Distance.setPaused(p);
    Distance1s.setPaused(p);
    Heart.setPaused(p);
    m_jouls.setPaused(p);
    m_watt.setPaused(p);
    Inclination.setPaused(p);
    WeightLoss.setPaused(p);
    WattKg.setPaused(p);
    Cadence.setPaused(p);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setPaused(p);
    }    
}

void treadmill::setLap() {

    moving.setLap(true);
    elapsed.setLap(true);
    Speed.setLap(false);
    rawSpeed.setLap(false);
    rawInclination.setLap(false);
    KCal.setLap(true);
    modelKCal.setLap(true);
    Distance.setLap(true);
    Distance1s.setLap(true);
    Heart.setLap(false);
    m_jouls.setLap(true);
    m_watt.setLap(false);
    WeightLoss.setLap(false);
    WattKg.setLap(false);
    Cadence.setLap(false);

    Inclination.setLap(false);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setLap(false);
    }
}

void treadmill::setLastSpeed(double speed) { lastSpeed = speed; }

void treadmill::setLastInclination(double inclination) { lastInclination = inclination; }

bool treadmill::autoPauseWhenSpeedIsZero() { return false; }
bool treadmill::autoStartWhenSpeedIsGreaterThenZero() { return false; }

double treadmill::requestedSpeed() { return requestSpeed; }
double treadmill::requestedInclination() { return requestInclination; }
double treadmill::currentTargetSpeed() { return targetSpeed; }

void treadmill::cadenceSensor(uint8_t cadence) {
    if (Cadence.value() > 0 || cadence > 0) {
        evaluateStepCount();
    }
    lastCadenceSensorMs = QDateTime::currentMSecsSinceEpoch();
    Cadence.setValue(cadence);
}
void treadmill::powerSensor(uint16_t power) {
    double vwatts = 0;
    if(power > 0) {
        powerReceivedFromPowerSensor = true;
        qDebug() << "powerReceivedFromPowerSensor" << powerReceivedFromPowerSensor << power;
        QSettings settings;
        if(currentInclination().value() != 0 && settings.value(QZSettings::stryd_add_inclination_gain, QZSettings::default_stryd_add_inclination_gain).toBool()) {
            double coeff_a = settings.value(QZSettings::power_sensor_speed_inclination_coeff_a, QZSettings::default_power_sensor_speed_inclination_coeff_a).toDouble();
            double coeff_b = settings.value(QZSettings::power_sensor_speed_inclination_coeff_b, QZSettings::default_power_sensor_speed_inclination_coeff_b).toDouble();

            if(coeff_a != 0.0 || coeff_b != 0.0) {
                // Use custom formula: vwatts = (A + B * speed) * inclination
                double speed = currentSpeed().value(); // km/h
                vwatts = (coeff_a + coeff_b * speed) * currentInclination().value();
                qDebug() << QStringLiteral("Using custom speed/inclination formula: (") << coeff_a << QStringLiteral(" + ") << coeff_b << QStringLiteral(" × ") << speed << QStringLiteral(" km/h) × ") << currentInclination().value() << QStringLiteral("% = ") << vwatts << QStringLiteral(" W");
            } else {
                // Use default formula
                double w = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
                // calc Watts ref. https://alancouzens.com/blog/Run_Power.html
                vwatts = ((9.8 * w) * (currentInclination().value() / 100.0));
                qDebug() << QStringLiteral("Using default formula, overriding power read from the sensor of ") << power << QStringLiteral(" with ") << vwatts << QStringLiteral(" W for the treadmill inclination");
            }
        }
    }
    m_watt.setValue(power + vwatts, false);
}

void treadmill::speedSensor(double speed) {
    Speed.setValue(speed);
    qDebug() << "Current speed: " << speed;
}

void treadmill::inclinationSensor(double grade, double inclination) {
    Inclination.setValue(inclination);
    qDebug() << "Current Inclination: " << inclination;
}

void treadmill::instantaneousStrideLengthSensor(double length) { InstantaneousStrideLengthCM.setValue(length); }
void treadmill::groundContactSensor(double groundContact) { GroundContactMS.setValue(groundContact); }
void treadmill::verticalOscillationSensor(double verticalOscillation) {
    VerticalOscillationMM.setValue(verticalOscillation);
}

double treadmill::treadmillInclinationDeviceCommand(double rawIndex) {
    QSettings settings;
    const int index = rawIndex * 10;
    switch (index) {
    case 0:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_0,
                              QZSettings::default_treadmill_inclination_override_device_command_0).toDouble();
    case 5:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_05,
                              QZSettings::default_treadmill_inclination_override_device_command_05).toDouble();
    case 10:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_10,
                              QZSettings::default_treadmill_inclination_override_device_command_10).toDouble();
    case 15:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_15,
                              QZSettings::default_treadmill_inclination_override_device_command_15).toDouble();
    case 20:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_20,
                              QZSettings::default_treadmill_inclination_override_device_command_20).toDouble();
    case 25:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_25,
                              QZSettings::default_treadmill_inclination_override_device_command_25).toDouble();
    case 30:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_30,
                              QZSettings::default_treadmill_inclination_override_device_command_30).toDouble();
    case 35:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_35,
                              QZSettings::default_treadmill_inclination_override_device_command_35).toDouble();
    case 40:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_40,
                              QZSettings::default_treadmill_inclination_override_device_command_40).toDouble();
    case 45:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_45,
                              QZSettings::default_treadmill_inclination_override_device_command_45).toDouble();
    case 50:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_50,
                              QZSettings::default_treadmill_inclination_override_device_command_50).toDouble();
    case 55:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_55,
                              QZSettings::default_treadmill_inclination_override_device_command_55).toDouble();
    case 60:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_60,
                              QZSettings::default_treadmill_inclination_override_device_command_60).toDouble();
    case 65:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_65,
                              QZSettings::default_treadmill_inclination_override_device_command_65).toDouble();
    case 70:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_70,
                              QZSettings::default_treadmill_inclination_override_device_command_70).toDouble();
    case 75:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_75,
                              QZSettings::default_treadmill_inclination_override_device_command_75).toDouble();
    case 80:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_80,
                              QZSettings::default_treadmill_inclination_override_device_command_80).toDouble();
    case 85:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_85,
                              QZSettings::default_treadmill_inclination_override_device_command_85).toDouble();
    case 90:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_90,
                              QZSettings::default_treadmill_inclination_override_device_command_90).toDouble();
    case 95:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_95,
                              QZSettings::default_treadmill_inclination_override_device_command_95).toDouble();
    case 100:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_100,
                              QZSettings::default_treadmill_inclination_override_device_command_100).toDouble();
    case 105:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_105,
                              QZSettings::default_treadmill_inclination_override_device_command_105).toDouble();
    case 110:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_110,
                              QZSettings::default_treadmill_inclination_override_device_command_110).toDouble();
    case 115:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_115,
                              QZSettings::default_treadmill_inclination_override_device_command_115).toDouble();
    case 120:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_120,
                              QZSettings::default_treadmill_inclination_override_device_command_120).toDouble();
    case 125:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_125,
                              QZSettings::default_treadmill_inclination_override_device_command_125).toDouble();
    case 130:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_130,
                              QZSettings::default_treadmill_inclination_override_device_command_130).toDouble();
    case 135:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_135,
                              QZSettings::default_treadmill_inclination_override_device_command_135).toDouble();
    case 140:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_140,
                              QZSettings::default_treadmill_inclination_override_device_command_140).toDouble();
    case 145:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_145,
                              QZSettings::default_treadmill_inclination_override_device_command_145).toDouble();
    case 150:
        return settings.value(QZSettings::treadmill_inclination_override_device_command_150,
                              QZSettings::default_treadmill_inclination_override_device_command_150).toDouble();
    default:
        return rawIndex;
    }
}

double treadmill::treadmillInclinationLogicalForDeviceCommand(double deviceCommand) {
    // Device Commands on an existing 0.5 row have an exact physical/logical association.
    // For commands outside that grid, use the nearest bounded row rather than interpolating
    // a logical inclination that the configured table does not define.
    const double closestRawRow = qBound(0.0, qRound(deviceCommand * 2.0) / 2.0, 15.0);
    return treadmillInclinationOverride(closestRawRow);
}

double treadmill::treadmillInclinationOverrideReverseMapped(double Inclination, double maxInclination) {
    if (maxInclination != 15.0) {
        m_mappedInclinationValid = false;
        return treadmillInclinationOverrideReverse(Inclination, maxInclination);
    }
    QSettings settings;
    const auto deviceCommandCustomized = [&settings](double rawIndex) {
        const int index = qRound(rawIndex * 10.0);
        const QString suffix = index == 0 ? QStringLiteral("0")
                                          : (index == 5 ? QStringLiteral("05") : QString::number(index));
        const QString key = QStringLiteral("treadmill_inclination_override_device_command_") + suffix;
        return settings.contains(key) &&
               !qFuzzyCompare(settings.value(key, rawIndex).toDouble() + 1.0, rawIndex + 1.0);
    };
    const auto rememberMappedCommand = [this, &deviceCommandCustomized](double rawIndex) {
        if (!deviceCommandCustomized(rawIndex)) {
            m_mappedInclinationValid = false;
            return;
        }

        const double deviceCommand = treadmillInclinationDeviceCommand(rawIndex);
        m_mappedInclinationValid = true;
        m_mappedInclinationAwaitingFeedback = true;
        m_mappedInclinationDeviceCommand = deviceCommand;
        m_mappedInclinationLogicalValue = treadmillInclinationLogicalForDeviceCommand(deviceCommand);
        m_mappedInclinationRawBeforeCommand = rawInclination.value();
        m_mappedInclinationFeedback = m_mappedInclinationRawBeforeCommand;
        m_mappedInclinationUnchangedSamples = 0;
    };

    for (int i = 0; i <= 15 * 2; i++) {
        const double rawIndex = ((double)i) / 2.0;
        const double nextRawIndex = ((double)(i + 1)) / 2.0;
        if (treadmillInclinationOverride(rawIndex) <= Inclination &&
            treadmillInclinationOverride(nextRawIndex) > Inclination) {
            qDebug() << QStringLiteral("treadmillInclinationOverrideReverse")
                     << treadmillInclinationOverride(rawIndex)
                     << treadmillInclinationOverride(nextRawIndex) << Inclination << i;
            rememberMappedCommand(rawIndex);
            return treadmillInclinationDeviceCommand(rawIndex);
        }
    }

    // Negative inclinations are outside the table and retain their actual value.
    if (Inclination < 0) {
        m_mappedInclinationValid = false;
        return Inclination;
    }
    if (Inclination < treadmillInclinationOverride(0)) {
        if (deviceCommandCustomized(0)) {
            rememberMappedCommand(0);
            return treadmillInclinationDeviceCommand(0);
        }
        m_mappedInclinationValid = false;
        return treadmillInclinationOverride(0);
    }
    if (deviceCommandCustomized(15)) {
        rememberMappedCommand(15);
        return treadmillInclinationDeviceCommand(15);
    }
    m_mappedInclinationValid = false;
    return treadmillInclinationOverride(15);
}

double treadmill::treadmillInclinationOverrideForRawFeedback(double rawInclinationValue) {
    rawInclination = rawInclinationValue;
    const double legacyLogicalValue = treadmillInclinationOverride(rawInclinationValue);
    if (!m_mappedInclinationValid)
        return legacyLogicalValue;

    if (m_mappedInclinationAwaitingFeedback) {
        const bool unchanged = qFuzzyCompare(rawInclinationValue + 1.0,
                                             m_mappedInclinationRawBeforeCommand + 1.0);
        m_mappedInclinationFeedback = rawInclinationValue;
        if (unchanged) {
            // Lossy feedback may not change even though the physical command did. Two unchanged
            // samples provide a bounded settling period without blocking metric updates.
            if (++m_mappedInclinationUnchangedSamples >= 2)
                m_mappedInclinationAwaitingFeedback = false;
        } else {
            // The first changed sample after a command is the best raw signature available for
            // that commanded state; raw feedback cannot identify the physical level precisely.
            m_mappedInclinationAwaitingFeedback = false;
        }
        return m_mappedInclinationLogicalValue;
    }

    if (qFuzzyCompare(rawInclinationValue + 1.0, m_mappedInclinationFeedback + 1.0))
        return m_mappedInclinationLogicalValue;

    m_mappedInclinationValid = false;
    return legacyLogicalValue;
}

double treadmill::treadmillInclinationOverrideReverse(double Inclination, double maxInclination) {
    for (int i = 0; i <= maxInclination * 2; i++) {
        if (treadmillInclinationOverride(((double)(i)) / 2.0) <= Inclination &&
            treadmillInclinationOverride(((double)(i + 1)) / 2.0) > Inclination) {
            qDebug() << QStringLiteral("treadmillInclinationOverrideReverse")
                     << treadmillInclinationOverride(((double)(i)) / 2.0)
                     << treadmillInclinationOverride(((double)(i + 1)) / 2.0) << Inclination << i;
            return ((double)i) / 2.0;
        }
    }

    // if the inclination is negative, since the table consider only positive values, I return the actual value
    if(Inclination < 0)
        return Inclination;
    else if (Inclination < treadmillInclinationOverride(0))
        return treadmillInclinationOverride(0);
    else
        return treadmillInclinationOverride(maxInclination);
}

bool treadmill::areInclinationSettingsDefault() {
    QSettings settings;
    
    // Check gain and offset settings first
    if (settings.value(QZSettings::treadmill_inclination_ovveride_gain).toDouble() !=
        QZSettings::default_treadmill_inclination_ovveride_gain) {
        return false;
    }
    
    if (settings.value(QZSettings::treadmill_inclination_ovveride_offset).toDouble() !=
        QZSettings::default_treadmill_inclination_ovveride_offset) {
        return false;
    }
    
    // Array of settings to check - pairs of setting key and its default value
    const struct {
        QString setting;
        double defaultValue;
    } checkPairs[] = {
        {QZSettings::treadmill_inclination_override_0, QZSettings::default_treadmill_inclination_override_0},
        {QZSettings::treadmill_inclination_override_05, QZSettings::default_treadmill_inclination_override_05},
        {QZSettings::treadmill_inclination_override_10, QZSettings::default_treadmill_inclination_override_10},
        {QZSettings::treadmill_inclination_override_15, QZSettings::default_treadmill_inclination_override_15},
        {QZSettings::treadmill_inclination_override_20, QZSettings::default_treadmill_inclination_override_20},
        {QZSettings::treadmill_inclination_override_25, QZSettings::default_treadmill_inclination_override_25},
        {QZSettings::treadmill_inclination_override_30, QZSettings::default_treadmill_inclination_override_30},
        {QZSettings::treadmill_inclination_override_35, QZSettings::default_treadmill_inclination_override_35},
        {QZSettings::treadmill_inclination_override_40, QZSettings::default_treadmill_inclination_override_40},
        {QZSettings::treadmill_inclination_override_45, QZSettings::default_treadmill_inclination_override_45},
        {QZSettings::treadmill_inclination_override_50, QZSettings::default_treadmill_inclination_override_50},
        {QZSettings::treadmill_inclination_override_55, QZSettings::default_treadmill_inclination_override_55},
        {QZSettings::treadmill_inclination_override_60, QZSettings::default_treadmill_inclination_override_60},
        {QZSettings::treadmill_inclination_override_65, QZSettings::default_treadmill_inclination_override_65},
        {QZSettings::treadmill_inclination_override_70, QZSettings::default_treadmill_inclination_override_70},
        {QZSettings::treadmill_inclination_override_75, QZSettings::default_treadmill_inclination_override_75},
        {QZSettings::treadmill_inclination_override_80, QZSettings::default_treadmill_inclination_override_80},
        {QZSettings::treadmill_inclination_override_85, QZSettings::default_treadmill_inclination_override_85},
        {QZSettings::treadmill_inclination_override_90, QZSettings::default_treadmill_inclination_override_90},
        {QZSettings::treadmill_inclination_override_95, QZSettings::default_treadmill_inclination_override_95},
        {QZSettings::treadmill_inclination_override_100, QZSettings::default_treadmill_inclination_override_100},
        {QZSettings::treadmill_inclination_override_105, QZSettings::default_treadmill_inclination_override_105},
        {QZSettings::treadmill_inclination_override_110, QZSettings::default_treadmill_inclination_override_110},
        {QZSettings::treadmill_inclination_override_115, QZSettings::default_treadmill_inclination_override_115},
        {QZSettings::treadmill_inclination_override_120, QZSettings::default_treadmill_inclination_override_120},
        {QZSettings::treadmill_inclination_override_125, QZSettings::default_treadmill_inclination_override_125},
        {QZSettings::treadmill_inclination_override_130, QZSettings::default_treadmill_inclination_override_130},
        {QZSettings::treadmill_inclination_override_135, QZSettings::default_treadmill_inclination_override_135},
        {QZSettings::treadmill_inclination_override_140, QZSettings::default_treadmill_inclination_override_140},
        {QZSettings::treadmill_inclination_override_145, QZSettings::default_treadmill_inclination_override_145},
        {QZSettings::treadmill_inclination_override_150, QZSettings::default_treadmill_inclination_override_150},
        {QZSettings::treadmill_inclination_override_device_command_0, QZSettings::default_treadmill_inclination_override_device_command_0},
        {QZSettings::treadmill_inclination_override_device_command_05, QZSettings::default_treadmill_inclination_override_device_command_05},
        {QZSettings::treadmill_inclination_override_device_command_10, QZSettings::default_treadmill_inclination_override_device_command_10},
        {QZSettings::treadmill_inclination_override_device_command_15, QZSettings::default_treadmill_inclination_override_device_command_15},
        {QZSettings::treadmill_inclination_override_device_command_20, QZSettings::default_treadmill_inclination_override_device_command_20},
        {QZSettings::treadmill_inclination_override_device_command_25, QZSettings::default_treadmill_inclination_override_device_command_25},
        {QZSettings::treadmill_inclination_override_device_command_30, QZSettings::default_treadmill_inclination_override_device_command_30},
        {QZSettings::treadmill_inclination_override_device_command_35, QZSettings::default_treadmill_inclination_override_device_command_35},
        {QZSettings::treadmill_inclination_override_device_command_40, QZSettings::default_treadmill_inclination_override_device_command_40},
        {QZSettings::treadmill_inclination_override_device_command_45, QZSettings::default_treadmill_inclination_override_device_command_45},
        {QZSettings::treadmill_inclination_override_device_command_50, QZSettings::default_treadmill_inclination_override_device_command_50},
        {QZSettings::treadmill_inclination_override_device_command_55, QZSettings::default_treadmill_inclination_override_device_command_55},
        {QZSettings::treadmill_inclination_override_device_command_60, QZSettings::default_treadmill_inclination_override_device_command_60},
        {QZSettings::treadmill_inclination_override_device_command_65, QZSettings::default_treadmill_inclination_override_device_command_65},
        {QZSettings::treadmill_inclination_override_device_command_70, QZSettings::default_treadmill_inclination_override_device_command_70},
        {QZSettings::treadmill_inclination_override_device_command_75, QZSettings::default_treadmill_inclination_override_device_command_75},
        {QZSettings::treadmill_inclination_override_device_command_80, QZSettings::default_treadmill_inclination_override_device_command_80},
        {QZSettings::treadmill_inclination_override_device_command_85, QZSettings::default_treadmill_inclination_override_device_command_85},
        {QZSettings::treadmill_inclination_override_device_command_90, QZSettings::default_treadmill_inclination_override_device_command_90},
        {QZSettings::treadmill_inclination_override_device_command_95, QZSettings::default_treadmill_inclination_override_device_command_95},
        {QZSettings::treadmill_inclination_override_device_command_100, QZSettings::default_treadmill_inclination_override_device_command_100},
        {QZSettings::treadmill_inclination_override_device_command_105, QZSettings::default_treadmill_inclination_override_device_command_105},
        {QZSettings::treadmill_inclination_override_device_command_110, QZSettings::default_treadmill_inclination_override_device_command_110},
        {QZSettings::treadmill_inclination_override_device_command_115, QZSettings::default_treadmill_inclination_override_device_command_115},
        {QZSettings::treadmill_inclination_override_device_command_120, QZSettings::default_treadmill_inclination_override_device_command_120},
        {QZSettings::treadmill_inclination_override_device_command_125, QZSettings::default_treadmill_inclination_override_device_command_125},
        {QZSettings::treadmill_inclination_override_device_command_130, QZSettings::default_treadmill_inclination_override_device_command_130},
        {QZSettings::treadmill_inclination_override_device_command_135, QZSettings::default_treadmill_inclination_override_device_command_135},
        {QZSettings::treadmill_inclination_override_device_command_140, QZSettings::default_treadmill_inclination_override_device_command_140},
        {QZSettings::treadmill_inclination_override_device_command_145, QZSettings::default_treadmill_inclination_override_device_command_145},
        {QZSettings::treadmill_inclination_override_device_command_150, QZSettings::default_treadmill_inclination_override_device_command_150}
    };
    
    // Check each setting against its default value
    for (const auto& pair : checkPairs) {
        if (settings.value(pair.setting).toDouble() != pair.defaultValue) {
            return false;
        }
    }
    
    // If we got here, all settings match their defaults
    return true;
}

double treadmill::treadmillInclinationOverride(double Inclination) {
    QSettings settings;

    double treadmill_inclination_ovveride_gain = settings
                                                     .value(QZSettings::treadmill_inclination_ovveride_gain,
                                                            QZSettings::default_treadmill_inclination_ovveride_gain)
                                                     .toDouble();
    double treadmill_inclination_ovveride_offset = settings
                                                       .value(QZSettings::treadmill_inclination_ovveride_offset,
                                                              QZSettings::default_treadmill_inclination_ovveride_offset)
                                                       .toDouble();

    Inclination = Inclination * treadmill_inclination_ovveride_gain;
    Inclination = Inclination + treadmill_inclination_ovveride_offset;

    int inc = Inclination * 10;
    qDebug() << "treadmillInclinationOverride" << Inclination << inc;
    switch (inc) {
    case 0:
        return settings
            .value(QZSettings::treadmill_inclination_override_0, QZSettings::default_treadmill_inclination_override_0)
            .toDouble();
    case 5:
        return settings
            .value(QZSettings::treadmill_inclination_override_05, QZSettings::default_treadmill_inclination_override_05)
            .toDouble();
    case 10:
        return settings
            .value(QZSettings::treadmill_inclination_override_10, QZSettings::default_treadmill_inclination_override_10)
            .toDouble();
    case 15:
        return settings
            .value(QZSettings::treadmill_inclination_override_15, QZSettings::default_treadmill_inclination_override_15)
            .toDouble();
    case 20:
        return settings
            .value(QZSettings::treadmill_inclination_override_20, QZSettings::default_treadmill_inclination_override_20)
            .toDouble();
    case 25:
        return settings
            .value(QZSettings::treadmill_inclination_override_25, QZSettings::default_treadmill_inclination_override_25)
            .toDouble();
    case 30:
        return settings
            .value(QZSettings::treadmill_inclination_override_30, QZSettings::default_treadmill_inclination_override_30)
            .toDouble();
    case 35:
        return settings
            .value(QZSettings::treadmill_inclination_override_35, QZSettings::default_treadmill_inclination_override_35)
            .toDouble();
    case 40:
        return settings
            .value(QZSettings::treadmill_inclination_override_40, QZSettings::default_treadmill_inclination_override_40)
            .toDouble();
    case 45:
        return settings
            .value(QZSettings::treadmill_inclination_override_45, QZSettings::default_treadmill_inclination_override_45)
            .toDouble();
    case 50:
        return settings
            .value(QZSettings::treadmill_inclination_override_50, QZSettings::default_treadmill_inclination_override_50)
            .toDouble();
    case 55:
        return settings
            .value(QZSettings::treadmill_inclination_override_55, QZSettings::default_treadmill_inclination_override_55)
            .toDouble();
    case 60:
        return settings
            .value(QZSettings::treadmill_inclination_override_60, QZSettings::default_treadmill_inclination_override_60)
            .toDouble();
    case 65:
        return settings
            .value(QZSettings::treadmill_inclination_override_65, QZSettings::default_treadmill_inclination_override_65)
            .toDouble();
    case 70:
        return settings
            .value(QZSettings::treadmill_inclination_override_70, QZSettings::default_treadmill_inclination_override_70)
            .toDouble();
    case 75:
        return settings
            .value(QZSettings::treadmill_inclination_override_75, QZSettings::default_treadmill_inclination_override_75)
            .toDouble();
    case 80:
        return settings
            .value(QZSettings::treadmill_inclination_override_80, QZSettings::default_treadmill_inclination_override_80)
            .toDouble();
    case 85:
        return settings
            .value(QZSettings::treadmill_inclination_override_85, QZSettings::default_treadmill_inclination_override_85)
            .toDouble();
    case 90:
        return settings
            .value(QZSettings::treadmill_inclination_override_90, QZSettings::default_treadmill_inclination_override_90)
            .toDouble();
    case 95:
        return settings
            .value(QZSettings::treadmill_inclination_override_95, QZSettings::default_treadmill_inclination_override_95)
            .toDouble();
    case 100:
        return settings
            .value(QZSettings::treadmill_inclination_override_100,
                   QZSettings::default_treadmill_inclination_override_100)
            .toDouble();
    case 105:
        return settings
            .value(QZSettings::treadmill_inclination_override_105,
                   QZSettings::default_treadmill_inclination_override_105)
            .toDouble();
    case 110:
        return settings
            .value(QZSettings::treadmill_inclination_override_110,
                   QZSettings::default_treadmill_inclination_override_110)
            .toDouble();
    case 115:
        return settings
            .value(QZSettings::treadmill_inclination_override_115,
                   QZSettings::default_treadmill_inclination_override_115)
            .toDouble();
    case 120:
        return settings
            .value(QZSettings::treadmill_inclination_override_120,
                   QZSettings::default_treadmill_inclination_override_120)
            .toDouble();
    case 125:
        return settings
            .value(QZSettings::treadmill_inclination_override_125,
                   QZSettings::default_treadmill_inclination_override_125)
            .toDouble();
    case 130:
        return settings
            .value(QZSettings::treadmill_inclination_override_130,
                   QZSettings::default_treadmill_inclination_override_130)
            .toDouble();
    case 135:
        return settings
            .value(QZSettings::treadmill_inclination_override_135,
                   QZSettings::default_treadmill_inclination_override_135)
            .toDouble();
    case 140:
        return settings
            .value(QZSettings::treadmill_inclination_override_140,
                   QZSettings::default_treadmill_inclination_override_140)
            .toDouble();
    case 145:
        return settings
            .value(QZSettings::treadmill_inclination_override_145,
                   QZSettings::default_treadmill_inclination_override_145)
            .toDouble();
    case 150:
        return settings
            .value(QZSettings::treadmill_inclination_override_150,
                   QZSettings::default_treadmill_inclination_override_150)
            .toDouble();
    }
    return Inclination;
}

double treadmill::stepCountIncrement(double speed, double cadence, qint64 elapsedMs, double stepGain,
                                     bool cadenceAlreadyInStepsPerMinute) {
    double effectiveCadence = cadence;
    if (!cadenceAlreadyInStepsPerMinute && cadence > 0 &&
        ((speed > 6.0 && cadence < 120) || (speed > 0 && speed <= 6.0 && cadence < 60))) {
        effectiveCadence *= 2;
    }
    return elapsedMs * (effectiveCadence / 60000.0) * stepGain;
}

void treadmill::evaluateStepCount(bool cadenceAlreadyInStepsPerMinute) {
    QSettings settings;
    const double stepGain = settings.value(QZSettings::step_gain, QZSettings::default_step_gain).toDouble();
    StepCount += stepCountIncrement(Speed.value(), Cadence.value(),
                                   Cadence.lastChanged().msecsTo(QDateTime::currentDateTime()),
                                   stepGain, cadenceAlreadyInStepsPerMinute);
}

bool treadmill::cadenceFromAppleWatch() {
    QSettings settings;
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    lockscreen h;
    if (settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool()) {
        long garminCadence = h.getFootCad();
        qDebug() << QStringLiteral("Current Garmin Cadence: ") << QString::number(garminCadence);
        // Ignore transient Garmin cadence spikes while the treadmill is not moving yet.
        if (garminCadence > 0 && Speed.value() > 0.0) {
            evaluateStepCount();
            Cadence = garminCadence;
            return true;
        }
        return false;
    } else if (h.appleWatchAppInstalled() && 
                settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                   .toString()
                   .startsWith(QStringLiteral("Disabled"))) {
        long appleWatchCadence = h.stepCadence();
        qDebug() << QStringLiteral("Current Cadence: ") << QString::number(appleWatchCadence);
        // Slow-jogging mode: derive Speed from Apple Watch cadence when running on Fake
        // Treadmill. Gated on both toggles so this only runs in the explicit Fake Treadmill
        // use case and does not affect normal treadmill users by default.
        const bool appleWatchTreadmillSpeed =
            settings.value(QZSettings::applewatch_as_treadmill_speed,
                           QZSettings::default_applewatch_as_treadmill_speed).toBool() &&
            settings.value(QZSettings::fakedevice_treadmill,
                           QZSettings::default_fakedevice_treadmill).toBool();
        if (appleWatchCadence > 0) {
            evaluateStepCount();
            const double cadence_gain =
                settings.value(QZSettings::cadence_gain,
                               QZSettings::default_cadence_gain).toDouble();
            const double cadence_offset =
                settings.value(QZSettings::cadence_offset,
                               QZSettings::default_cadence_offset).toDouble();
            Cadence = (appleWatchCadence * cadence_gain) + cadence_offset;
            if (appleWatchTreadmillSpeed) {
                const double ratio =
                    settings.value(QZSettings::cadence_sensor_speed_ratio,
                                   QZSettings::default_cadence_sensor_speed_ratio).toDouble();
                Speed = appleWatchCadence * (ratio > 0.0 ? ratio : 0.0);
            }
            return true;
        }
        if (appleWatchCadence == 0 && appleWatchTreadmillSpeed) {
            // Cadence reported as exactly zero (user stopped); zero Speed too so the virtual
            // treadmill broadcast doesn't ghost the previous value. Negative values are
            // treated as "no fresh sample" and leave Speed unchanged.
            Speed = 0;
        }
        return false;
    }
#endif
#endif

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool()) {
        jint garminCadence =
            QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/Garmin", "getFootCad", "()I");
        qDebug() << QStringLiteral("Current Garmin Cadence: ") << QString::number(garminCadence);
        // Ignore transient Garmin cadence spikes while the treadmill is not moving yet.
        if (garminCadence > 0 && Speed.value() > 0.0) {
            evaluateStepCount();
            Cadence = garminCadence;
            return true;
        }
        return false;
    }
#endif    

    return false;
}

double treadmill::calculateCadenceFromSpeed(double speed) {
    QSettings settings;

    // Return 0 if speed is too low (walking or stopped)
    if (speed < 0.1) {
        return 0.0;
    }

    // Get user height in meters
    double heightCm = settings.value(QZSettings::height, QZSettings::default_height).toDouble();
    double heightM = heightCm / 100.0;

    // Get user gender
    QString gender = settings.value(QZSettings::sex, QZSettings::default_sex).toString();

    // Calculate stride length from height based on gender
    // Male: height × 0.415, Female: height × 0.413
    double strideLengthM;
    if (gender.compare(QStringLiteral("Male"), Qt::CaseInsensitive) == 0) {
        strideLengthM = heightM * 0.415;
    } else {
        strideLengthM = heightM * 0.413;
    }

    // If stride length is available from external sensor, use that instead
    if (instantaneousStrideLengthCMAvailableFromDevice && InstantaneousStrideLengthCM.value() > 0) {
        strideLengthM = InstantaneousStrideLengthCM.value() / 100.0;
    }

    // Calculate cadence: SPM = (speed_m/s / stride_length_m) × 60
    // speed is in km/h, convert to m/s
    double speedMs = speed * 1000.0 / 3600.0;  // km/h to m/s
    double calculatedCadence = (speedMs / strideLengthM) * 60.0;
    const double cadence_gain =
        settings.value(QZSettings::cadence_gain, QZSettings::default_cadence_gain).toDouble();
    const double cadence_offset =
        settings.value(QZSettings::cadence_offset,
                       QZSettings::default_cadence_offset).toDouble();
    calculatedCadence = (calculatedCadence * cadence_gain) + cadence_offset;

    qDebug() << "Calculated Cadence from Speed:" << calculatedCadence
             << "SPM (speed:" << speed << "km/h, stride:" << (strideLengthM * 100) << "cm)";

    return calculatedCadence;
}

bool treadmill::simulateInclinationWithSpeed() {
    QSettings settings;
    bool treadmill_simulate_inclination_with_speed =
        settings
            .value(QZSettings::treadmill_simulate_inclination_with_speed,
                   QZSettings::default_treadmill_simulate_inclination_with_speed)
            .toBool();
    double w = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    if (treadmill_simulate_inclination_with_speed) {
        if (requestInclination != -100) {
            qDebug() << QStringLiteral("treadmill_simulate_inclination_with_speed enabled!") << requestInclination
                     << requestSpeed << m_lastRawSpeedRequested;
            if (requestSpeed != -1) {
                requestSpeed =
                    wattsCalc(w, requestSpeed, requestInclination) * requestSpeed / wattsCalc(w, requestSpeed, 0);
            } else if (m_lastRawSpeedRequested != -1) {
                requestSpeed = wattsCalc(w, m_lastRawSpeedRequested, requestInclination) * m_lastRawSpeedRequested /
                               wattsCalc(w, m_lastRawSpeedRequested, 0);
            }
        }
        requestInclination = -100;
        return true;
    }
    return false;
}

bool treadmill::followPowerBySpeed() {
    QSettings settings;
    bool r = false;
    bool treadmill_follow_wattage =
        settings
            .value(QZSettings::treadmill_follow_wattage,
                   QZSettings::default_treadmill_follow_wattage)
            .toBool();
    double w = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    if (treadmill_follow_wattage) {
        if (m_followPowerSuppressedUntil.isValid() && QDateTime::currentDateTime() < m_followPowerSuppressedUntil) {
            m_followPowerLastInclination = currentInclination().value();
            return false;
        }


        // Check if speed was changed externally (from treadmill)
        if (targetWatts != -1 && m_followPowerLastSpeedWhenTargetSet != -1 &&
            fabs(currentSpeed().value() - m_followPowerLastSpeedWhenTargetSet) > 0.5) {
            qDebug() << "External speed change detected - resetting power following mode"
                     << "current:" << currentSpeed().value() << "expected:" << m_followPowerLastSpeedWhenTargetSet;
            targetWatts = -1;
            m_followPowerLastSpeedWhenTargetSet = -1;
        }

        if (currentInclination().value() != m_followPowerLastInclination && wattsMetric().value() != 0) {

            // If not following power mode, calculate new target from current values
            if (targetWatts == -1) {
                targetWatts = wattsCalc(w, currentSpeed().value(), m_followPowerLastInclination);
                m_followPowerLastSpeedWhenTargetSet = currentSpeed().value();
                qDebug() << "Starting power following mode with target watts:" << targetWatts
                         << "speed:" << m_followPowerLastSpeedWhenTargetSet;
            }

            // Find speed to maintain targetWatts with current inclination
            double newspeed = 0;
            double bestSpeed = 0.1;
            double bestDifference = fabs(wattsCalc(w, bestSpeed, currentInclination().value()) - targetWatts);

            for (int speed = 1; speed <= 300; speed++) {
                double s = ((double)speed) / 10.0;
                double thisDifference = fabs(wattsCalc(w, s, currentInclination().value()) - targetWatts);
                if (thisDifference < bestDifference) {
                    bestDifference = thisDifference;
                    bestSpeed = s;
                }
            }

            newspeed = bestSpeed;
            m_followPowerLastSpeedWhenTargetSet = newspeed; // Update tracked speed after change
            qDebug() << "Following power: changing speed to" << newspeed << "to maintain" << targetWatts << "watts (inclination changed" << currentInclination().value() << m_followPowerLastInclination << ")";

            callingFromFollowPower = true;  // Set flag before calling
            changeSpeedAndInclination(newspeed, currentInclination().value());
            callingFromFollowPower = false; // Reset flag after calling

            r = true;
        }
    }

    m_followPowerLastInclination = currentInclination().value();

    return r;
}


QTime treadmill::lastRequestedPace() {
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    if (miles) {
        unit_conversion = 0.621371;
    }
    if (lastRequestedSpeed().value() == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = lastRequestedSpeed().value() * unit_conversion;
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

void treadmill::parseInclination(double inclination) {
    QSettings settings;
    bool stryd_inclination_instead_treadmill = settings.value(QZSettings::stryd_inclination_instead_treadmill, QZSettings::default_stryd_inclination_instead_treadmill).toBool();
    if(!stryd_inclination_instead_treadmill) {
        // Support case 2026-10-01, Domyos Run500:
        // 0% is a valid inclination and must contribute to the average while moving.
        Inclination.setValue(inclination, true,
                             inclination == 0.0 && currentSpeed().value() > 0.0);
    } else {
        qDebug() << "Inclination from the treadmill is discarded since we are using the one from the power sensor " << inclination;
    }
    rawInclination = inclination;
}

void treadmill::parseInclinationOverride(double rawInclinationValue) {
    QSettings settings;
    const bool stryd_inclination_instead_treadmill =
        settings.value(QZSettings::stryd_inclination_instead_treadmill,
                       QZSettings::default_stryd_inclination_instead_treadmill).toBool();
    const double logicalInclination = treadmillInclinationOverrideForRawFeedback(rawInclinationValue);
    if (!stryd_inclination_instead_treadmill) {
        Inclination = logicalInclination;
    } else {
        qDebug() << "Inclination from the treadmill is discarded since we are using the one from the power sensor "
                 << logicalInclination;
    }
}

void treadmill::parseSpeed(double speed) {
    QSettings settings;
    bool stryd_speed_instead_treadmill = settings.value(QZSettings::stryd_speed_instead_treadmill, QZSettings::default_stryd_speed_instead_treadmill).toBool();
    if(!stryd_speed_instead_treadmill) {
        Speed = speed;
    } else {
        qDebug() << "speed from the treadmill is discarded since we are using the one from the power sensor " << speed;
    }
    rawSpeed = speed;
}

void treadmill::parseCadence(double cadence) {
    QSettings settings;
    bool power_sensor_cadence_instead_treadmill = settings.value(QZSettings::power_sensor_cadence_instead_treadmill, QZSettings::default_power_sensor_cadence_instead_treadmill).toBool();
    if(!power_sensor_cadence_instead_treadmill) {
        Cadence = cadence;
    } else {
        qDebug() << "cadence from the treadmill is discarded since we are using the one from the power sensor " << cadence;
    }
}

/*
 * Running Stress Score
 */
double treadmill::runningStressScore() {
    QSettings settings;
    double sec = this->elapsed.value();
    double NP = this->m_watt.average();
    double CP = settings.value(QZSettings::ftp_run, QZSettings::default_ftp_run).toDouble();
    double part1 = ((((sec) * NP * (NP / CP)) / (CP * 3600) * 100) * 0.6139);
    double part2 = ((((sec) * NP * (NP / CP)) / (CP * 3600) * 100));
    return (part1 + part2) / 2;
}

void treadmill::changePower(int32_t power) {

    RequestedPower = power; // in order to paint in any case the request power on the charts

    if (!autoResistanceEnable) {
        qDebug() << QStringLiteral("changePower ignored because auto resistance is disabled");
        return;
    }

    requestPower = power; // used by some bikes that have ERG mode builtin
    QSettings settings;
    /*
    double erg_filter_upper =
        settings.value(QZSettings::zwift_erg_filter, QZSettings::default_zwift_erg_filter).toDouble();
    double erg_filter_lower =
        settings.value(QZSettings::zwift_erg_filter_down, QZSettings::default_zwift_erg_filter_down).toDouble();
    double deltaDown = wattsMetric().value() - ((double)power);
    double deltaUp = ((double)power) - wattsMetric().value();
    qDebug() << QStringLiteral("filter  ") + QString::number(deltaUp) + " " + QString::number(deltaDown) + " " +
                    QString::number(erg_filter_upper) + " " + QString::number(erg_filter_lower);
    if (!ergModeSupported && force_resistance &&
        (deltaUp > erg_filter_upper || deltaDown > erg_filter_lower)) {
        resistance_t r = (resistance_t)resistanceFromPowerRequest(power);
        changeResistance(r); // resistance start from 1
    }*/

    QString data = settings.value(QZSettings::treadmillDataPoints, QZSettings::default_treadmillDataPoints).toString();
    bool ergTable = data.length() && settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                                             .toString()
                                             .startsWith(QStringLiteral("Disabled")) == false;

    double weightKg = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    double lowSpeed = 0.0; // minimum possible speed
    double highSpeed = 30.0; // some maximum speed that is reasonably not exceeded
    const double tolerance = 3; // acceptable error in watts to stop the search
    const int maxIterations = 300; // maximum number of iterations to prevent infinite loops
    int i = 0;

    for (i = 1; i < maxIterations; i++) {
        double midSpeed = ((double)i / 10.0);
        double calculatedWatts;
        if(ergTable) {
            calculatedWatts = _ergTable.estimateWattage(midSpeed, currentInclination().value());
        } else {
            calculatedWatts = wattsCalc(weightKg, midSpeed, currentInclination().value());
        }

        if (std::abs(calculatedWatts - power) <= tolerance) {
            changeSpeed(midSpeed);
            return;
        }
    }

    if(ergTable && i == maxIterations) {
        lowSpeed = 0.0; // minimum possible speed
        highSpeed = 30.0; // some maximum speed that is reasonably not exceeded
        for (i = 0; i < maxIterations; i++) {
            double midSpeed = (lowSpeed + highSpeed) / 2;
            double calculatedWatts = wattsCalc(weightKg, midSpeed, currentInclination().value());

            if (std::abs(calculatedWatts - power) <= tolerance) {
                changeSpeed(midSpeed);
                return;
            }

            if (calculatedWatts < power) {
                lowSpeed = midSpeed;
            } else {
                highSpeed = midSpeed;
            }
        }
    }

    changeSpeed((lowSpeed + highSpeed) / 2); // Return the best estimate
}

metric treadmill::lastRequestedPower() { return RequestedPower; }

QTime treadmill::speedToPace(double Speed) {
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    if (miles) {
        unit_conversion = 0.621371;
    }
    if (Speed == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed * unit_conversion;
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

double treadmill::gradeAdjustedSpeed(double speed, double inclination) {
    return gradeAdjustedEquivalentSpeed(speed, inclination);
}
