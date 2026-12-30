#include "devices/bluetoothdevice.h"

#include <QFile>
#include <QSettings>
#include <QTime>
#include <cmath>
#include <vector>

#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#endif
#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

bluetoothdevice::bluetoothdevice() {}

virtualdevice *bluetoothdevice::takeVirtualDevice() {
    auto *endpoint = virtualDevice;
    virtualDevice = nullptr;
    virtualDeviceMode = NONE;
    return endpoint;
}

void bluetoothdevice::adoptVirtualDevice(virtualdevice *endpoint) {
    setVirtualDevice(endpoint, PRIMARY);
}

bluetoothdevice::~bluetoothdevice() {
    if(this->virtualDevice) {
        delete this->virtualDevice;
        this->virtualDevice = nullptr;
    }
}

BLUETOOTH_TYPE bluetoothdevice::deviceType() { return UNKNOWN; }
void bluetoothdevice::start() { requestStart = 1; lastStart = QDateTime::currentMSecsSinceEpoch(); }
void bluetoothdevice::stop(bool pause) {
    requestStop = 1;
    if (pause)
        requestPause = 1;
}
metric bluetoothdevice::currentHeart() { return Heart; }
metric bluetoothdevice::currentSpeed() { return Speed; }
metric bluetoothdevice::currentInclination() { return Inclination; }
QTime bluetoothdevice::movingTime() {
    int hours = (int)(moving.value() / 3600.0);
    return QTime(hours, (int)(moving.value() - ((double)hours * 3600.0)) / 60.0, ((uint32_t)moving.value()) % 60, 0);
}
QTime bluetoothdevice::elapsedTime() {
    int hours = (int)(elapsed.value() / 3600.0);
    return QTime(hours, (int)(elapsed.value() - ((double)hours * 3600.0)) / 60.0, ((uint32_t)elapsed.value()) % 60, 0);
}
QTime bluetoothdevice::lapElapsedTime() {
    int hours = (int)(elapsed.lapValue() / 3600.0);
    return QTime(hours, (int)(elapsed.lapValue() - ((double)hours * 3600.0)) / 60.0,
                 ((uint32_t)elapsed.lapValue()) % 60, 0);
}

metric bluetoothdevice::currentResistance() { return Resistance; }
metric bluetoothdevice::currentCadence() { return Cadence; }
double bluetoothdevice::currentCrankRevolutions() { return 0; }
uint16_t bluetoothdevice::lastCrankEventTime() { return 0; }

virtualdevice *bluetoothdevice::VirtualDevice() { return this->virtualDevice; }
void bluetoothdevice::changeResistance(resistance_t resistance) {}
void bluetoothdevice::changePower(int32_t power) {}
void bluetoothdevice::changeInclination(double grade, double percentage) {}

void bluetoothdevice::offsetElapsedTime(int offset) { elapsed += offset; }

QTime bluetoothdevice::currentPace() {
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    if (miles) {
        unit_conversion = 0.621371;
    }
    if (Speed.value() == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed.value() * unit_conversion;
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

QTime bluetoothdevice::averagePace() {

    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    if (miles) {
        unit_conversion = 0.621371;
    }
    if (Speed.average() == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed.average() * unit_conversion;
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

QTime bluetoothdevice::maxPace() {

    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double unit_conversion = 1.0;
    if (miles) {
        unit_conversion = 0.621371;
    }
    if (Speed.max() == 0) {
        return QTime(0, 0, 0, 0);
    } else {
        double speed = Speed.max() * unit_conversion;
        return QTime(0, (int)(1.0 / (speed / 60.0)),
                     (((double)(1.0 / (speed / 60.0)) - ((double)((int)(1.0 / (speed / 60.0))))) * 60.0), 0);
    }
}

double bluetoothdevice::odometerFromStartup() { return Distance.valueRaw(); }
double bluetoothdevice::odometer() { return Distance.value(); }
double bluetoothdevice::lapOdometer() { return Distance.lapValue(); }
metric bluetoothdevice::calories() { 
    QSettings settings;
    bool activeOnly = settings.value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool();
    bool fromHR = settings.value(QZSettings::calories_from_hr, QZSettings::default_calories_from_hr).toBool();
    
    if (fromHR && Heart.value() > 0) {
        // Calculate calories based on heart rate
        double totalHRKCal = metric::calculateKCalfromHR(Heart.average(), elapsed.value());
        hrKCal.setValue(totalHRKCal);
        hrKCal.setInterrupted(metric::calculateKCalfromHR(
            interruptedHeartRate > 0 ? interruptedHeartRate : Heart.average(), elapsed.interrupted()));
        
        if (activeOnly) {
            setActiveCalories(hrKCal, elapsed.value());
            return activeKCal;
        } else {
            return hrKCal;
        }
    } else {
        // Power-based calculation (current behavior)
        if (activeOnly) {
            setActiveCalories(KCal, countedSeconds());
            return activeKCal;
        } else {
            return KCal; 
        }
    }
}

void bluetoothdevice::setActiveCalories(metric &total, double seconds) {
    activeKCal.setValue(metric::calculateActiveKCal(total.value(), seconds));
    activeKCal.setInterrupted(metric::calculateActiveKCal(total.interrupted(), elapsed.interrupted()));
}

metric bluetoothdevice::totalCalories() { 
    QSettings settings;
    bool fromHR = settings.value(QZSettings::calories_from_hr, QZSettings::default_calories_from_hr).toBool();
    
    if (fromHR && Heart.value() > 0) {
        return hrKCal; // Return HR-based total calories
    } else {
        return KCal;   // Return power-based total calories
    }
}

metric bluetoothdevice::activeCalories() {
    return activeKCal;
}

metric bluetoothdevice::hrCalories() {
    return hrKCal;
}

metric bluetoothdevice::jouls() { return m_jouls; }
uint8_t bluetoothdevice::fanSpeed() { return FanSpeed; };
bool bluetoothdevice::changeFanSpeed(uint8_t speed) {
    // managing underflow
    if (speed > 230 && FanSpeed < 20) {
        speed = 0;
    } else if (speed < 20 && FanSpeed > 230) {
        // managing overflow
        speed = 100;
    }
    if (speed > 100)
        speed = 100;
    // this is useful when there is a fitmetria fanfit in order to set the current
    // value to the last requested
    FanSpeed = speed;

    requestFanSpeed = speed;
    emit fanSpeedChanged(speed);
    return false;
}
bool bluetoothdevice::connected() { return false; }

bluetoothdevice::ConnectionChange bluetoothdevice::trackConnection(bool connected, bool workoutRunning, qint64 nowMs) {
    const bool justPaused = m_workoutRan && !workoutRunning;
    m_workoutRan = workoutRunning;
    if (connected) {
        // missing in a pause or after Stop, too short before it for a ConnectionLost: the first packet covers it too
        const bool missingWhileIdle = m_wasConnected && m_idleWhileLost && !m_connectionLost;
        if (missingWhileIdle)
            holdCounters(true);
        m_wasConnected = true;
        m_notConnectedSince = -1;
        m_idleWhileLost = false;
        if (missingWhileIdle)
            holdCounters(false);
        if (!m_connectionLost)
            return ConnectionUnchanged;
        m_connectionLost = false;
        m_connectionBack = true;
        holdCounters(false);
        return ConnectionBack;
    }

    // many drivers don't call update_metrics() without a connection: count the time up to Pause or Stop now, the time
    // from there to Resume or Start is not a part of what follows. A console that counts the time brings its own
    if (!workoutRunning) {
        const QDateTime now = QDateTime::currentDateTime();
        if (justPaused && !_firstUpdate && !elapsed.isConsoleTotal() &&
            (currentSpeed().value() > 0.0 || QSettings().value(QZSettings::continuous_moving, true).toBool()))
            addElapsed(_lastTimeUpdate.msecsTo(now) / 1000.0, !m_connectionLost);
        _lastTimeUpdate = now;
    }
    // the same for the distance and the steps of a live sensor: held until the workout goes on
    if (!workoutRunning && !m_idleWhileLost) {
        m_idleWhileLost = true;
        if (m_connectionLost)
            holdCounters(true);
    } else if (workoutRunning && m_idleWhileLost && m_connectionLost) {
        m_idleWhileLost = false;
        holdCounters(true);
    }

    if (!m_wasConnected || m_connectionLost)
        return ConnectionUnchanged;
    if (m_notConnectedSince < 0)
        m_notConnectedSince = nowMs;
    // a machine at rest has nothing to count: no message when it is switched off
    const bool moving = Speed.value() > 0 || Cadence.value() > 0 || m_watt.value() > 0;
    if (!workoutRunning || !moving || nowMs - m_notConnectedSince < CONNECTION_LOST_MS)
        return ConnectionUnchanged;
    m_connectionLost = true;
    holdCounters(true);
    return ConnectionLost;
}

void bluetoothdevice::setLiveSensors(bool speed, bool cadence, bool power) {
    const bool changed = speed != m_liveSpeed || cadence != m_liveCadence || power != m_livePower;
    m_liveSpeed = speed;
    m_liveCadence = cadence;
    m_livePower = power;
    // a sensor connected or lost during the interruption: its counters start or stop now
    if (changed && m_connectionLost)
        holdCounters(true);
}

// The drivers add to these by themselves, many of them for the whole interruption with the first packet after it
void bluetoothdevice::holdCounters(bool on) {
    KCal.hold(on);
    Distance.hold(on && !liveSpeed());
    StepCount.hold(on && !liveCadence());
}

void bluetoothdevice::addElapsed(double seconds, bool motion) {
    elapsed += seconds;
    if (!motion)
        elapsed.leaveOut(seconds);
}

bool bluetoothdevice::motionCounts() {
    const bool counts = !m_connectionLost && !m_connectionBack;
    if (!m_connectionLost)
        m_connectionBack = false;
    return counts;
}
metric bluetoothdevice::elevationGain() { return elevationAcc; }
metric bluetoothdevice::negativeElevationGain() { return negativeElevationAcc; }

WorkoutReplay::State bluetoothdevice::replayWorkout(qint64 elapsedMs, WorkoutReplay::Sample *sample) {
    const WorkoutReplay::State state = WorkoutReplay::instance()->next(elapsedMs, paused, sample);
    // the heart rate of the file went off the screen: zero once, then the sensors give it
    if (sample->clearHeart)
        Heart = 0;
    if (state == WorkoutReplay::INACTIVE)
        return state;
    if (state != WorkoutReplay::RUNNING || paused) {
        // the values of the file do not stay into the pause or the next workout
        m_watt = 0;
        Cadence = 0;
        Speed = 0;
        return state;
    }
    // the gain and the offset of the settings are in the file already
    m_watt.setValue(qMax(0.0, sample->watt), false);
    Cadence = qMax(0.0, sample->cadence);
    if (sample->speed >= 0)
        Speed.setValue(sample->speed, false);
    if (sample->heart > 0)
        Heart = sample->heart;
    return state;
}

void bluetoothdevice::heartRate(uint8_t heart) {
    // the heart rate of a replayed workout is not overwritten by the one of a sensor
    if (WorkoutReplay::instance()->heartFromFile())
        return;
    Heart.setValue(heart);
    heartRateFromHealthKit = false;
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    // Write heart rate from Bluetooth to Apple Health during workout
    lockscreen h;
    if(heart > 0)
        h.setHeartRate(heart);
#endif
#endif
}
void bluetoothdevice::coreBodyTemperature(double coreBodyTemperature) { CoreBodyTemperature.setValue(coreBodyTemperature); }
void bluetoothdevice::skinTemperature(double skinTemperature) { SkinTemperature.setValue(skinTemperature); }
void bluetoothdevice::heatStrainIndex(double heatStrainIndex) { HeatStrainIndex.setValue(heatStrainIndex); }
void bluetoothdevice::coreTemperatureCelsius(bool celsius) { CoreTemperatureCelsius = celsius; }
void bluetoothdevice::rrIntervalReceived(double rrInterval) {
    // RR-interval is in milliseconds
    // Add to buffer for RMSSD calculation (keep max 30 samples for real-time HRV display)
    // Using 30 samples (~20-30 seconds of data) gives more responsive and accurate HRV
    // than using longer windows which can include heart rate transitions
    rrIntervals.append(rrInterval);
    while (rrIntervals.size() > 30) {
        rrIntervals.removeFirst();
    }

    // Also add to FIT file buffer (will be cleared when SessionLine is created)
    rrIntervalsForFit.append(rrInterval);

    // Calculate RMSSD when we have at least 5 RR-intervals
    if (rrIntervals.size() >= 5) {
        double sumSquaredDiff = 0.0;
        int count = 0;
        for (int i = 1; i < rrIntervals.size(); i++) {
            double diff = rrIntervals.at(i) - rrIntervals.at(i - 1);
            sumSquaredDiff += diff * diff;
            count++;
        }
        if (count > 0) {
            double rmssd = sqrt(sumSquaredDiff / count);
            HRV.setValue(rmssd);
            qDebug() << "HRV (RMSSD):" << rmssd << "ms from" << rrIntervals.size() << "RR-intervals";
        }
    }
}
void bluetoothdevice::disconnectBluetooth() {
    if (m_control) {
        m_control->disconnectFromDevice();
    }
}
std::function<void(bluetoothdevice &)> bluetoothdevice::captureBluetoothWorkoutState() const {
    using Member = metric bluetoothdevice::*;
    std::vector<std::pair<Member, metric>> saved;
    // Keep totals and lap statistics. Do not copy pending commands or live BLE handles.
    for (Member member : {&bluetoothdevice::elapsed, &bluetoothdevice::moving,
                         &bluetoothdevice::KCal, &bluetoothdevice::activeKCal, &bluetoothdevice::hrKCal,
                         &bluetoothdevice::Distance, &bluetoothdevice::Distance1s, &bluetoothdevice::m_jouls,
                         &bluetoothdevice::elevationAcc, &bluetoothdevice::negativeElevationAcc,
                         &bluetoothdevice::StepCount}) {
        saved.emplace_back(member, this->*member);
    }
    for (Member member : {&bluetoothdevice::Speed, &bluetoothdevice::Heart, &bluetoothdevice::m_watt,
                         &bluetoothdevice::m_rawWatt, &bluetoothdevice::WeightLoss, &bluetoothdevice::WattKg,
                         &bluetoothdevice::Cadence, &bluetoothdevice::Resistance, &bluetoothdevice::Inclination}) {
        metric sample = this->*member;
        sample.resetInstantaneousForRecovery();
        saved.emplace_back(member, sample);
    }
    const auto hrZones = std::vector<metric>(hrZonesSeconds, hrZonesSeconds + maxhrzone);
    const auto heatZones = std::vector<metric>(heatZonesSeconds, heatZonesSeconds + maxheatzone);
    const bool wasPaused = paused;
    const bool wasAutoResistance = autoResistanceEnable;
    return [saved, hrZones, heatZones, wasPaused, wasAutoResistance](bluetoothdevice &target) {
        for (const auto &entry : saved)
            target.*(entry.first) = entry.second;
        for (size_t i = 0; i < hrZones.size(); ++i)
            target.hrZonesSeconds[i] = hrZones[i];
        for (size_t i = 0; i < heatZones.size(); ++i)
            target.heatZonesSeconds[i] = heatZones[i];
        target.setPaused(wasPaused);
        target.setAutoResistance(wasAutoResistance);
        // Do not integrate the time spent without telemetry.
        target._firstUpdate = true;
        target._lastTimeUpdate = QDateTime::currentDateTime();
    };
}

metric bluetoothdevice::wattsMetric() { return m_watt; }
void bluetoothdevice::setDifficult(double d) { m_difficult = d; }
double bluetoothdevice::difficult() { return m_difficult; }
void bluetoothdevice::setInclinationDifficult(double d) { m_inclination_difficult = d; }
double bluetoothdevice::inclinationDifficult() { return m_inclination_difficult; }
void bluetoothdevice::setDifficultOffset(double d) { m_difficult_offset = d; }
double bluetoothdevice::difficultOffset() { return m_difficult_offset; }
void bluetoothdevice::setInclinationDifficultOffset(double d) { m_inclination_difficult_offset = d; }
double bluetoothdevice::inclinationDifficultOffset() { return m_inclination_difficult_offset; }
void bluetoothdevice::cadenceSensor(uint8_t cadence) { Q_UNUSED(cadence) }
void bluetoothdevice::powerSensor(uint16_t power) { Q_UNUSED(power) }
void bluetoothdevice::speedSensor(double speed) { Q_UNUSED(speed) }
void bluetoothdevice::inclinationSensor(double grade, double inclination) { Q_UNUSED(grade); Q_UNUSED(inclination) }
void bluetoothdevice::instantaneousStrideLengthSensor(double length) { Q_UNUSED(length); }
void bluetoothdevice::groundContactSensor(double groundContact) { Q_UNUSED(groundContact); }
void bluetoothdevice::verticalOscillationSensor(double verticalOscillation) { Q_UNUSED(verticalOscillation); }

bool bluetoothdevice::hasVirtualDevice() { return this->virtualDevice!=nullptr; }

void bluetoothdevice::connectBackLater() {
    if (connectBackPending)
        return;
    connectBackPending = true;
    QTimer::singleShot(1000, this, [this]() {
        connectBackPending = false;
        if (m_control && m_control->state() == QLowEnergyController::UnconnectedState)
            m_control->connectToDevice();
    });
}

double bluetoothdevice::calculateMETS() { return ((0.048 * m_watt.value()) + 1.19); }

void bluetoothdevice::setVirtualDevice(virtualdevice *virtualDevice, VIRTUAL_DEVICE_MODE mode) {

    if(mode!=VIRTUAL_DEVICE_MODE::NONE && !virtualDevice)
        throw "Virtual device mode should be NONE when no virtual device is specified.";

    if(this->virtualDevice)
        delete this->virtualDevice;
    this->virtualDevice = virtualDevice;
    this->virtualDeviceMode=mode;
}

// keiser m3i has a separate management of this, so please check it
void bluetoothdevice::update_metrics(bool watt_calc, const double watts, const bool from_accessory) {

    QDateTime current = QDateTime::currentDateTime();
    double deltaTime = (((double)_lastTimeUpdate.msecsTo(current)) / ((double)1000.0));
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    bool power_as_bike =
        settings.value(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike).toBool();
    bool power_as_treadmill =
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();

    if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                .toString()
                .startsWith(QStringLiteral("Disabled")) == false &&
        !power_as_bike && !power_as_treadmill)
        watt_calc = false;

    if(deviceType() == BIKE && !from_accessory)  // append only if it's coming from the bike, not from the power sensor
        _ergTable.collectData(Cadence.value(), m_watt.value(), Resistance.value());

    const bool motion = motionCounts();
    if (!_firstUpdate && !paused) {
        if (currentSpeed().value() > 0.0 || settings.value(QZSettings::continuous_moving, true).toBool()) {

            addElapsed(deltaTime, motion);
        }
        if (currentSpeed().value() > 0.0) {

            if (motion) {
                moving += deltaTime;
                m_jouls += (m_watt.value() * deltaTime);
            }
            WeightLoss = metric::calculateWeightLoss(KCal.value());
            if (watt_calc) {
                m_watt = watts;
            }
            WattKg = m_watt.value() / settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
        } else if (m_watt.value() > 0 || WattKg.value() != 0) {

            if (watt_calc) {
                m_watt = 0;
            }
            WattKg = 0;
        }
    } else if (paused && settings.value(QZSettings::instant_power_on_pause, QZSettings::default_instant_power_on_pause)
                             .toBool()) {
        // useful for FTP test
        if (watt_calc) {
            m_watt = watts;
        }
        WattKg = m_watt.value() / settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    } else if (m_watt.value() > 0 || WattKg.value() != 0) {

        m_watt = 0;
        WattKg = 0;
    }
    METS = calculateMETS();
    if (motion && currentInclination().value() > 0)
        elevationAcc += (currentSpeed().value() / 3600.0) * 1000.0 * (currentInclination().value() / 100.0) * deltaTime;
    else if (motion && currentInclination().value() < 0)
        negativeElevationAcc += (currentSpeed().value() / 3600.0) * 1000.0 * fabs(currentInclination().value() / 100.0) * deltaTime;

    _lastTimeUpdate = current;
    _firstUpdate = false;

    // Update iOS Live Activity with throttling only for the primary device.
    if (!from_accessory)
        update_ios_live_activity();
}

void bluetoothdevice::update_hr_from_external(bool updateHeart) {
    QSettings settings;
    if(settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool()) {
        if (!updateHeart) {
            return;
        }
#ifdef Q_OS_ANDROID
        Heart = QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/Garmin", "getHR", "()I");
        heartRateFromHealthKit = false;
#endif
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        lockscreen h;
        Heart = h.getHR();
        heartRateFromHealthKit = false;
#endif
#endif
        qDebug() << "Garmin Companion Heart:" << Heart.value();
    } else {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
            lockscreen h;
            long appleWatchHeartRate = h.heartRate();
            QSettings settings;
            bool activeOnly = settings.value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool();
            
            // Without the interrupted workout a continued one goes on from: Apple Health and the watch app record
            // a workout of their own, from this run of QZ on
            if (activeOnly) {
                // When active calories setting is enabled, send both total and active calories
                h.setKcal(calories().valueWithoutResumed()); // This will be active calories
                h.setTotalKcal(totalCalories().valueWithoutResumed()); // This will be total calories
            } else {
                // When disabled, send total calories as before
                h.setKcal(calories().valueWithoutResumed()); // This will be total calories
            }
            h.setDistance(Distance.valueWithoutResumed());
            h.setSpeed(Speed.value());
            h.setPower(m_watt.value());
            h.setCadence(Cadence.value());
            h.setSteps(StepCount.valueWithoutResumed());
            h.setElevationGain(elevationGain().valueWithoutResumed());
            if (updateHeart) {
                Heart = appleWatchHeartRate;
                heartRateFromHealthKit = appleWatchHeartRate > 0;
                healthKitHeartUpdateSequence = Heart.updateSequence();
                qDebug() << "Current Heart from Apple Watch: " << QString::number(appleWatchHeartRate);
            }
#endif
#endif
#ifdef Q_OS_ANDROID
    if (updateHeart && !settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        Heart = QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/WearableController", "getHeart", "()I");
        heartRateFromHealthKit = false;
        qDebug() << "WearOS Companion Heart:" << Heart.value();
    }
#endif
    }
    // Note: workoutTrackingUpdate is now called from update_ios_live_activity() with throttling
}

void bluetoothdevice::updateHeartFromDeviceOrExternal(double deviceHeart) {
    QSettings settings;
    if (!settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
             .toString()
             .startsWith(QStringLiteral("Disabled"))) {
        rememberUnusedDeviceHeart(deviceHeart);
        return;
    }
    bool ignoreBuiltin =
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool();
    qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (deviceHeart > 0 && !ignoreBuiltin) {
        Heart = deviceHeart;
        lastDeviceHeartRateMs = nowMs;
    } else {
        bool deviceHeartRecent = !ignoreBuiltin && lastDeviceHeartRateMs > 0 && nowMs - lastDeviceHeartRateMs < 3000;
        update_hr_from_external(!deviceHeartRecent);
    }
}

void bluetoothdevice::rememberUnusedDeviceHeart(double deviceHeart) {
    // 0xFF: some consoles send it for "no heart rate"
    if (deviceHeart <= 0 || deviceHeart >= 255)
        return;
    lastUnusedDeviceHeart = deviceHeart;
    lastUnusedDeviceHeartMs = QDateTime::currentMSecsSinceEpoch();
}

int bluetoothdevice::unusedDeviceHeart(qint64 withinMs) const {
    QSettings settings;
    if (lastUnusedDeviceHeartMs == 0 || QDateTime::currentMSecsSinceEpoch() - lastUnusedDeviceHeartMs >= withinMs ||
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool())
        return 0;
    return qRound(lastUnusedDeviceHeart);
}

bool bluetoothdevice::heartRateIsFromHealthKit() {
    // Detect HR supplied directly by a device driver, even if its BPM value is unchanged.
    if (heartRateFromHealthKit && Heart.updateSequence() != healthKitHeartUpdateSequence) {
        qDebug() << "Heart rate source changed from HealthKit to device";
        heartRateFromHealthKit = false;
    }
    return heartRateFromHealthKit;
}

void bluetoothdevice::update_ios_live_activity() {
    #ifdef Q_OS_IOS
    #ifndef IO_UNDER_QT
    static QDateTime lastUpdate;
    QDateTime current = QDateTime::currentDateTime();

    // Throttle updates: only update if at least 1 second has passed since last update
    if (!lastUpdate.isValid() || lastUpdate.msecsTo(current) >= 1000) {
        QSettings settings;
        lockscreen h;
        double kcal = calories().valueWithoutResumed();
        if(kcal < 0)
            kcal = 0;
        bool useMiles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
        QString compactLeadingMetric =
            settings.value(QZSettings::ios_live_activity_compact_leading_metric,
                           QZSettings::default_ios_live_activity_compact_leading_metric)
                .toString();
        QString compactTrailingMetric =
            settings.value(QZSettings::ios_live_activity_compact_trailing_metric,
                           QZSettings::default_ios_live_activity_compact_trailing_metric)
                .toString();
        QByteArray compactLeadingMetricUtf8 = compactLeadingMetric.toUtf8();
        QByteArray compactTrailingMetricUtf8 = compactTrailingMetric.toUtf8();
        const uint8_t liveActivityHeartRate = (uint8_t)Heart.value();
        const uint8_t workoutHeartRate = heartRateIsFromHealthKit() ? 0 : liveActivityHeartRate;
        const double currentElevationGain = elevationGain().valueWithoutResumed();
        qDebug() << "Apple Health workout elevation gain:" << currentElevationGain;
        h.workoutTrackingUpdate(Speed.value(), Cadence.value(), (uint16_t)m_watt.value(), kcal,
                                StepCount.valueWithoutResumed(), deviceType(), Distance.valueWithoutResumed() * 1000.0,
                                totalCalories().valueWithoutResumed(), currentElevationGain, useMiles,
                                workoutHeartRate, liveActivityHeartRate, compactLeadingMetricUtf8.constData(),
                                metricValueForSetting(compactLeadingMetric), compactTrailingMetricUtf8.constData(),
                                metricValueForSetting(compactTrailingMetric),
                                Distance.interrupted() * 1000.0,
                                calories().interrupted());
        lastUpdate = current;
    }
    #endif
    #endif
}

void bluetoothdevice::clearStats() {

    elapsed.clear(true);
    moving.clear(true);
    Speed.clear(false);
    KCal.clear(true);
    hrKCal.clear(true);
    activeKCal.clear(true);
    Distance.clear(true);
    Distance1s.clear(true);
    // StepCount, like Distance, is a workout total and must start at zero for a new session.
    StepCount.clear(true);
    Heart.clear(false);
    m_jouls.clear(true);
    elevationAcc = 0;
    negativeElevationAcc = 0;
    m_watt.clear(false);
    m_rawWatt.clear(false);
    WeightLoss.clear(false);
    WattKg.clear(false);
    Cadence.clear(false);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].clear(false);
        hrZonesSeconds[i].setValue(0);
    }
    for(int i=0; i<maxHeatZone(); i++) {
        heatZonesSeconds[i].clear(false);
    }    
}

QMap<QString, bluetoothdevice::WorkoutMetric> bluetoothdevice::workoutMetrics() {
    QMap<QString, WorkoutMetric> r;
    r.insert(QStringLiteral("elapsed"), {&elapsed, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("moving"), {&moving, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("kcal"), {&KCal, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("distance"), {&Distance, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("distance1s"), {&Distance1s, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("steps"), {&StepCount, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("jouls"), {&m_jouls, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("ascent"), {&elevationAcc, metric::RESUME_COUNTER});
    r.insert(QStringLiteral("descent"), {&negativeElevationAcc, metric::RESUME_COUNTER});
    for (int i = 0; i < maxHeartZone(); i++) {
        r.insert(QStringLiteral("heartzone%1").arg(i), {&hrZonesSeconds[i], metric::RESUME_SUM});
    }
    for (int i = 0; i < maxHeatZone(); i++) {
        r.insert(QStringLiteral("heatzone%1").arg(i), {&heatZonesSeconds[i], metric::RESUME_SUM});
    }
    r.insert(QStringLiteral("speed"), {&Speed, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("heart"), {&Heart, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("watt"), {&m_watt, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("rawwatt"), {&m_rawWatt, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("wattkg"), {&WattKg, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("cadence"), {&Cadence, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("resistance"), {&Resistance, metric::RESUME_AVERAGE});
    r.insert(QStringLiteral("inclination"), {&Inclination, metric::RESUME_AVERAGE});
    return r;
}

QMap<QString, metric::State> bluetoothdevice::workoutState() {
    QMap<QString, metric::State> r;
    const QMap<QString, WorkoutMetric> metrics = workoutMetrics();
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it) {
        r.insert(it.key(), it.value().m->state());
    }
    return r;
}

QMap<QString, double> bluetoothdevice::workoutCounters() {
    QMap<QString, double> r;
    const QMap<QString, WorkoutMetric> metrics = workoutMetrics();
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it) {
        r.insert(it.key(), it.value().m->counter());
    }
    return r;
}

void bluetoothdevice::resumeWorkout(const QMap<QString, metric::State> &state, const QMap<QString, double> &baseline) {
    continuesWorkout = true;
    const double odometerBefore = odometer();
    const QMap<QString, WorkoutMetric> metrics = workoutMetrics();
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it) {
        if (state.contains(it.key())) {
            it.value().m->resume(state.value(it.key()), it.value().kind,
                                 baseline.value(it.key(), it.value().m->counter()));
        }
    }
    workoutResumed(state);
    // the position on the map is the distance since the last point of the route
    coordinateOdometer += odometer() - odometerBefore;
    const metric::State heart = state.value(QStringLiteral("heart"));
    interruptedHeartRate = heart.count > 0 ? heart.total / heart.count : 0;
}

void bluetoothdevice::dropResumedWorkout() {
    if (!continuesWorkout) {
        return;
    }
    continuesWorkout = false;
    const QMap<QString, WorkoutMetric> metrics = workoutMetrics();
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it) {
        it.value().m->dropResumed();
    }
    interruptedHeartRate = 0;
}

void bluetoothdevice::holdResumedWorkout(const QMap<QString, metric::State> &state) {
    const QMap<QString, WorkoutMetric> metrics = workoutMetrics();
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it) {
        if (state.contains(it.key())) {
            it.value().m->holdResumed(state.value(it.key()), it.value().kind);
        }
    }
}

void bluetoothdevice::setPaused(bool p) {

    paused = p;
    moving.setPaused(p);
    elapsed.setPaused(p);
    Speed.setPaused(p);
    KCal.setPaused(p);
    hrKCal.setPaused(p);
    activeKCal.setPaused(p);
    Distance.setPaused(p);
    Distance1s.setPaused(p);
    Heart.setPaused(p);
    m_jouls.setPaused(p);
    m_watt.setPaused(p);
    m_rawWatt.setPaused(p);
    WeightLoss.setPaused(p);
    WattKg.setPaused(p);
    Cadence.setPaused(p);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setPaused(p);
    }
    for(int i=0; i<maxHeatZone(); i++) {
        heatZonesSeconds[i].setPaused(p);
    }    
}

void bluetoothdevice::setLap() {

    moving.setLap(true);
    elapsed.setLap(true);
    Speed.setLap(false);
    KCal.setLap(true);
    hrKCal.setLap(true);
    activeKCal.setLap(true);
    Distance.setLap(true);
    Distance1s.setLap(true);
    Heart.setLap(false);
    m_jouls.setLap(true);
    m_watt.setLap(false);
    m_rawWatt.setLap(false);
    WeightLoss.setLap(false);
    WattKg.setLap(false);
    Cadence.setLap(false);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setLap(false);
    }
    for(int i=0; i<maxHeatZone(); i++) {
        heatZonesSeconds[i].setLap(false);
    }    
}

QStringList bluetoothdevice::metrics() {

    QStringList r;
    r.append(QStringLiteral("Speed"));
    r.append(QStringLiteral("Inclination"));
    r.append(QStringLiteral("Cadence"));
    r.append(QStringLiteral("Elevation"));
    r.append(QStringLiteral("Calories"));
    r.append(QStringLiteral("Odometer"));
    r.append(QStringLiteral("Pace"));
    r.append(QStringLiteral("Resistance"));
    r.append(QStringLiteral("Watt"));
    r.append(QStringLiteral("Weight Loss"));
    r.append(QStringLiteral("AVG Watt"));
    r.append(QStringLiteral("FTP"));
    r.append(QStringLiteral("Heart Rate"));
    r.append(QStringLiteral("Fan"));
    r.append(QStringLiteral("Jouls"));
    r.append(QStringLiteral("Lap Elapsed"));
    r.append(QStringLiteral("Elapsed"));
    r.append(QStringLiteral("Moving Time"));
    r.append(QStringLiteral("Peloton Offset"));
    r.append(QStringLiteral("Peloton Resistance"));
    r.append(QStringLiteral("Date Time"));
    r.append(QStringLiteral("Target Resistance"));
    r.append(QStringLiteral("Target Peloton Resistance"));
    r.append(QStringLiteral("Target Cadence"));
    r.append(QStringLiteral("Target Power"));
    r.append(QStringLiteral("Gear"));
    r.append(QStringLiteral("Watt/Kg"));
    return r;
}

resistance_t bluetoothdevice::maxResistance() { return 100; }

uint8_t bluetoothdevice::metrics_override_heartrate() {

    QSettings settings;
    QString setting =
        settings.value(QZSettings::peloton_heartrate_metric, QZSettings::default_peloton_heartrate_metric).toString();
    return static_cast<uint8_t>(qBound(0, metricValueForSetting(setting), 255));
}

int bluetoothdevice::metricValueForSetting(const QString &setting) {
    if (!setting.compare(QStringLiteral("Heart Rate"))) {
        return qRound(currentHeart().value());
    } else if (!setting.compare(QStringLiteral("Speed"))) {
        return qRound(currentSpeed().value());
    } else if (!setting.compare(QStringLiteral("Inclination"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Cadence"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Elevation"))) {
        return qRound(elevationGain().value());
    } else if (!setting.compare(QStringLiteral("Calories"))) {
        return qRound(calories().value());
    } else if (!setting.compare(QStringLiteral("Odometer"))) {
        return qRound(odometer());
    } else if (!setting.compare(QStringLiteral("Pace"))) {
        return currentPace().second();
    } else if (!setting.compare(QStringLiteral("Resistance"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Watt"))) {
        return qRound(wattsMetric().value());
    } else if (!setting.compare(QStringLiteral("Weight Loss"))) {
        return qRound(weightLoss());
    } else if (!setting.compare(QLatin1String("Watt/Kg"))) {
        return qRound(wattKg().value());
    } else if (!setting.compare(QStringLiteral("AVG Watt"))) {
        return qRound(wattsMetric().average());
    } else if (!setting.compare(QStringLiteral("FTP"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Fan"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Jouls"))) {
        return qRound(jouls().value());
    } else if (!setting.compare(QStringLiteral("Lap Elapsed"))) {
        return lapElapsedTime().second();
    } else if (!setting.compare(QStringLiteral("Elapsed"))) {
        return qRound(elapsed.value());
    } else if (!setting.compare(QStringLiteral("Moving Time"))) {
        return movingTime().second();
    } else if (!setting.compare(QStringLiteral("Peloton Offset"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Peloton Resistance"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Date Time"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Target Resistance"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Target Peloton Resistance"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Target Power"))) {
        return 0;
    } else if (!setting.compare(QStringLiteral("Target Cadence"))) {
        return 0;
    }
    return qRound(currentHeart().value());
}

void bluetoothdevice::changeGeoPosition(QGeoCoordinate p, double azimuth, double avgAzimuthNext300Meters) {
    coordinateTS = QDateTime::currentMSecsSinceEpoch();
    coordinateOdometer = odometer();
    coordinate = p;
    mapStart = QGeoCoordinate();
    this->setAverageAzimuthNext300m(avgAzimuthNext300Meters);
    this->azimuth = azimuth;
}

void bluetoothdevice::setMapStart(QGeoCoordinate p, double azimuth, double avgAzimuthNext300Meters) {
    mapStart = p;
    mapStartAzimuth = azimuth;
    mapStartAzimuthAvgNext300m = avgAzimuthNext300Meters;
}

QGeoCoordinate bluetoothdevice::mapCoordinate() { return mapStart.isValid() ? mapStart : currentCordinate(); }
double bluetoothdevice::mapAzimuth() { return mapStart.isValid() ? mapStartAzimuth : currentAzimuth(); }
double bluetoothdevice::mapAverageAzimuthNext300m() {
    return mapStart.isValid() ? mapStartAzimuthAvgNext300m : averageAzimuthNext300m();
}

QGeoCoordinate bluetoothdevice::currentCordinate() {
    if (coordinateTS) {
        double distance = odometer() - coordinateOdometer;
        QGeoCoordinate c = coordinate.atDistanceAndAzimuth(distance * 1000.0, this->azimuth);
        c.setAltitude(coordinate.altitude());
        // qDebug() << "currentCordinate" << c << distance << currentSpeed().value();
        return c;
    }
    return coordinate;
}

void bluetoothdevice::workoutEventStateChanged(bluetoothdevice::WORKOUT_EVENT_STATE state) { lastState = state; }
void bluetoothdevice::setInclination(double inclination) { Inclination = inclination; }
void bluetoothdevice::setGPXFile(QString filename) {
    gpxFileName = filename;
    QFile input(filename);
    if (input.open(QIODevice::ReadOnly)) {
        QByteArray asSaved = input.readAll();
        gpxBase64 = "data:@file/xml;base64," + asSaved.toBase64();
        input.close();
    }
}

void bluetoothdevice::setHeartZone(double hz) {
    HeartZone = hz;
    if(isPaused() == false && currentHeart().value() > 0) {
        hz = hz - 1;
        if(hz >= maxHeartZone() ) {
            hrZonesSeconds[maxHeartZone() - 1].setValue(hrZonesSeconds[maxHeartZone() - 1].value() + 1);
        } else if(hz <= 0) {
            hrZonesSeconds[0].setValue(hrZonesSeconds[0].value() + 1);
        } else {
            hrZonesSeconds[(int)hz].setValue(hrZonesSeconds[(int)hz].value() + 1);
        }
    }
}

void bluetoothdevice::setHeatZone(double heatStrainIndex) {
    // Determine heat zone based on Heat Strain Index values
    uint8_t zone;
    if (heatStrainIndex >= 0 && heatStrainIndex <= 1.99) {
        zone = 1;
    } else if (heatStrainIndex < 3.0) {
        zone = 2;
    } else if (heatStrainIndex < 7.0) {
        zone = 3;
    } else {
        zone = 4;
    }
    
    HeatZone = zone;
    if(isPaused() == false && heatStrainIndex > 0) {
        // Convert to 0-based index for array access
        uint8_t zoneIndex = zone - 1;
        if(zoneIndex < maxHeatZone()) {
            heatZonesSeconds[zoneIndex].setValue(heatZonesSeconds[zoneIndex].value() + 1);
        }
    }
}

uint32_t bluetoothdevice::secondsForHeartZone(uint8_t zone) {
    if(zone < maxHeartZone()) {
       return hrZonesSeconds[zone].value();
    }
    return 0;
}

uint32_t bluetoothdevice::secondsForHeatZone(uint8_t zone) {
    if(zone < maxHeatZone()) {
       return heatZonesSeconds[zone].value();
    }
    return 0;
}
