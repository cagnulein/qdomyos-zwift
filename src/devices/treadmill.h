#ifndef TREADMILL_H
#define TREADMILL_H
#include "devices/bluetoothdevice.h"
#include "treadmillcalories.h"
#include <QDateTime>
#include <QObject>
#include "treadmillErgTable.h"
#include "runnclosedloopcontroller.h"

class treadmill : public bluetoothdevice {
    Q_OBJECT

  public:
    treadmill();
    void update_metrics(bool watt_calc, const double watts, const bool from_accessory = false);
    metric lastRequestedSpeed() { return RequestedSpeed; }
    QTime lastRequestedPace();
    metric lastRequestedInclination() { return RequestedInclination; }
    bool connected() override;
    metric currentInclination() override;
    virtual double requestedSpeed();
    virtual double currentTargetSpeed();
    virtual double requestedInclination();
    metric lastRequestedPower();
    virtual double minStepInclination();
    virtual double minStepSpeed();
    VirtualTreadmillControl virtualTreadmillControl() const override;
    virtual bool canStartStop() { return true; }
    // Queue an external Stop/Pause through the driver's normal stop path.
    bool requestFtmsStop(bool pause);
    // Called when the UI ignores Stop because recording is already stopped or idle.
    virtual void stopWhenIdle() {}
    metric currentStrideLength() { return InstantaneousStrideLengthCM; }
    metric currentGroundContact() { return GroundContactMS; }
    metric currentVerticalOscillation() { return VerticalOscillationMM; }
    metric currentStepCount() { return StepCount; }
    virtual uint16_t watts(double weight);
    static uint16_t wattsCalc(double weight, double speed, double inclination);

    // Energy model for walking and running on a treadmill (see treadmill.cpp for sources).
    // Returns kcal/min including resting metabolism; speed km/h, incline %, weight kg,
    // height cm, restingKcalPerDay from Mifflin-St Jeor. *running tells which gait was used.
    static double kcalPerMinute(double speedKmh, double inclinePct, double weightKg, double heightCm,
                                double restingKcalPerDay, bool *running = nullptr);
    // Speed (km/h) where people switch from walking to running, from leg length (height).
    static double walkRunTransitionKmh(double heightCm);
    metric calories() override;
    metric totalCalories() override;
    BLUETOOTH_TYPE deviceType() override;
    void clearStats() override;
    QMap<QString, metric::State> workoutState() override;
    void setLap() override;
    void setPaused(bool p) override;
    double lastRawSpeedRequested() {
        return (m_lastRawSpeedRequested != -1 ? m_lastRawSpeedRequested : currentSpeed().value());
    }
    double lastRawInclinationRequested() {
        return (m_lastRawInclinationRequested != -100 ? m_lastRawInclinationRequested : currentInclination().value());
    }
    virtual void setLastSpeed(double speed);
    virtual void setLastInclination(double inclination);
    virtual bool autoPauseWhenSpeedIsZero();
    virtual bool autoStartWhenSpeedIsGreaterThenZero();
    static double treadmillInclinationOverride(double Inclination);
    static double treadmillInclinationOverrideReverse(double Inclination, double maxInclination = 15.0);
    bool cadenceFromAppleWatch();
    double calculateCadenceFromSpeed(double speed);
    static double stepCountIncrement(double speed, double cadence, qint64 elapsedMs, double stepGain,
                                     bool cadenceAlreadyInStepsPerMinute = false);
    virtual bool canHandleSpeedChange() { return true; }
    virtual bool canHandleInclineChange() { return true; }
    double runningStressScore();
    QTime speedToPace(double Speed);
    double gradeAdjustedSpeed(double speed, double inclination);

  public slots:
    virtual void changeSpeed(double speed);
    void changeInclination(double grade, double percentage) override;
    virtual void changeSpeedAutomatic(double speed) { changeSpeed(speed); }
    virtual void changeInclinationAutomatic(double grade, double percentage) { changeInclination(grade, percentage); }
    virtual void changeSpeedAndInclinationAutomatic(double speed, double inclination) {
        changeSpeedAndInclination(speed, inclination);
    }
    void changePower(int32_t power) override;
    virtual void changeSpeedAndInclination(double speed, double inclination);
    void onTrainingProgramTransition();
    void stop(bool pause) override;
    void cadenceSensor(uint8_t cadence) override;
    void powerSensor(uint16_t power) override;
    void speedSensor(double speed) override;
    void inclinationSensor(double grade, double inclination) override;
    void instantaneousStrideLengthSensor(double length) override;
    void groundContactSensor(double groundContact) override;
    void verticalOscillationSensor(double verticalOscillation) override;

  public:
    // Whether the watts are measured rather than estimated: an external power sensor, or the
    // device itself (strydrunpowersensor). The calorie model then leaves the power-based value
    virtual bool externalPowerMeasured() { return powerReceivedFromPowerSensor; }

  protected:
    QMap<QString, WorkoutMetric> workoutMetrics() override;
    void workoutResumed(const QMap<QString, metric::State> &state) override;

    // Set by a driver when the console reports the calories: the energy model then leaves them
    // as they are
    bool caloriesFromConsole = false;

  private:
    bool caloriesModelEnabled();
    void accumulateCalories(double deltaTime, bool clockRunning);
    TreadmillCalories m_calories;
    metric modelKCal;

  signals:
    void tapeStarted();
    void buttonHWStart();   // Physical start button pressed on hardware
    void buttonHWPause();   // Physical pause button pressed on hardware
    void buttonHWStop();    // Physical stop button pressed on hardware

  protected:
    volatile double requestSpeed = -1;
    double targetSpeed = -1;
    double requestInclination = -100;
    double lastSpeed = 0.0;
    double lastInclination = 0;
    metric rawSpeed;
    metric rawInclination;
    metric RequestedSpeed;
    metric RequestedInclination;
    metric InstantaneousStrideLengthCM;
    metric GroundContactMS;
    metric VerticalOscillationMM;    
    // Drivers using delayed sensor feedback can opt out of the legacy one-shot correction.
    // Shared closed-loop policy. Only activates when true independent machine
    // telemetry is available via parseSpeed() and Runn is selected.
    TreadmillRunnClosedLoopController m_runnController;
    void updateRunnClosedLoop();
    double m_lastRawSpeedRequested = -1;
    double m_lastRawInclinationRequested = -100;
    bool instantaneousStrideLengthCMAvailableFromDevice = false;
    // Time (ms) of the last cadence from an external sensor (cadenceSensor()), 0 included: while the sensor
    // sends, the cadence estimated from speed must not overwrite it; once it goes silent the estimate comes back.
    qint64 lastCadenceSensorMs = 0;
    treadmillErgTable _ergTable;
    
    // Power following logic
    bool callingFromFollowPower = false;  // Flag to track if change comes from followPowerBySpeed
    double targetWatts = -1;              // Target watts to maintain during power following
    double m_followPowerLastInclination = 0;
    // the last power of the sensor was used up by the inclination added to it
    bool m_sensorPowerLostOnDecline = false;
    double m_followPowerLastSpeedWhenTargetSet = -1;
    QDateTime m_followPowerSuppressedUntil;

    void parseSpeed(double speed);
    void parseInclination(double speed);
    void parseCadence(double cadence);
    bool areInclinationSettingsDefault();
    void evaluateStepCount(bool cadenceAlreadyInStepsPerMinute = false);

  private:
    bool simulateInclinationWithSpeed();
    bool followPowerBySpeed();
};

#endif // TREADMILL_H
