#ifndef BIKE_H
#define BIKE_H

#include "devices/bluetoothdevice.h"
#include "qzclock.h"
#include "virtualdevices/virtualbike.h"
#include <QObject>
#include <QElapsedTimer>

class bike : public bluetoothdevice {

    Q_OBJECT

  public:
    bike();
    static double powerZoneValueToFtpPercentage(double zoneValue);
    static int powerZoneValueToWatts(double zoneValue, double ftp);
    // Shared ERG adjustment. FTMS uses the requested power as the reference (legacy behavior);
    // trainers with a separate watt meter can use their measured power as the reference.
    static int32_t powerTargetWithExternalSensorDelta(int32_t target, double referencePower,
                                                       double externalPower, double maxDifference);
    static bool targetPowerOverridesExternalApp(qint64 lastAppFrame, qint64 now, bool appErgMode,
                                                bool autoResistance);
    static bool targetZoneTileHoldsTarget(bool overridePower, bool bikeHasOwnErg, bool appActive);
    static bool trainingProgramRuns(bool programStarted, bool programHasRows);
    static int targetZoneStartPower(bool tileHoldsTarget, bool programRuns, bool programRowHasPower,
                                    bool appSendsPower, double lastRequestedPower, double ridden5s, double ftp);
    static double targetZoneTileValue(double watts, double ftp);
    static int targetZoneStepWatts(int base, double ftp, int direction);

    virtualbike *VirtualBike();

    metric lastRequestedResistance();
    metric lastRequestedPelotonResistance();
    metric lastRequestedCadence();
    metric lastRequestedPower();
    metric currentResistance() override;
    uint8_t fanSpeed() override;
    double currentCrankRevolutions() override;
    uint16_t lastCrankEventTime() override;
    bool connected() override;
    double defaultMaxGears() { return 9999.0; }
    // Whether the gears are the ratios of wheelCircumference::GearTable right now, with the present settings and
    // connection. Most bikes add the gear to the resistance, the inclination or the power instead: the teeth of the
    // table mean nothing there, and the Gears tile shows the number only
    virtual bool usesGearTable() const { return false; }
    virtual double maxGears();
    virtual double minGears();
    virtual uint16_t watts();
    virtual resistance_t pelotonToBikeResistance(int pelotonResistance);
    virtual resistance_t resistanceFromPowerRequest(uint16_t power);
    virtual uint16_t powerFromResistanceRequest(resistance_t requestResistance);
    virtual bool ergManagedBySS2K() { return false; }
    BLUETOOTH_TYPE deviceType() override;
    metric pelotonResistance();
    void clearStats() override;
    void setLap() override;
    void setPaused(bool p) override;
    int metricValueForSetting(const QString &setting) override;
    uint8_t metrics_override_heartrate() override;
    void setGears(double d);
    // Current gear index/state. Use gearsModifier() when applying gears to resistance, inclination, slope, or power.
    double gears();
    double gearsModifier();
    double gearsModifier(double gear);
    double lastRequestedInclination() const { return lastRawRequestedInclinationValue; }
    // Virtual-shifting bikes add the gear modifier to resistance/power. A
    // device with a physical gearbox can opt out of that software offset.
    virtual bool applyGearModifier() const { return true; }
    virtual bool replayResistanceOnGearChange() const { return true; }
    double gearsZwiftRatio();
    void setSpeedLimit(double speed) { m_speedLimit = speed; }
    double speedLimit() { return m_speedLimit; }
    virtual bool ifitCompatible() {return false;}

    /**
     * @brief currentSteeringAngle Gets a metric object to get or set the current steering angle
     * for the Elite Sterzo or emulating device. Expected range -45 to +45 degrees.
     * @return A metric object.
     */
    metric currentSteeringAngle() {
        if (!m_dashboardSteeringLeft && !m_dashboardSteeringRight)
            return m_steeringAngle;
        metric angle = m_steeringAngle;
        angle.setValue(30.0 * (int(m_dashboardSteeringRight) - int(m_dashboardSteeringLeft)), false);
        return angle;
    }
    void setDashboardSteering(bool left, bool right) {
        m_dashboardSteeringLeft = left;
        m_dashboardSteeringRight = right;
        if (auto *virtualDevice = VirtualBike())
            virtualDevice->publishSteeringAngle();
    }
    virtual bool inclinationAvailableByHardware();
    virtual bool inclinationAvailableBySoftware();
    bool ergModeSupportedAvailableByHardware() { return ergModeSupported; }
    virtual bool ergModeSupportedAvailableBySoftware() { return ergModeSupported; }

    // Issue 5316: while the T.Power(W) tile re-sends its target (homeform::update()), a bike that opts in
    // doesn't apply the app's resistance but keeps the app's last command, so "Return to app" can restore it.
    virtual bool targetPowerReleaseSupported() { return false; }
    void setTargetPowerOverrideActive(bool active) { m_targetPowerOverrideActive = active; }
    bool targetPowerReleaseAvailable();
    // resistance from the app's grade or resistance level (FTMS, Wahoo, Zwift Hub, iOS bridge)
    virtual void changeResistanceFromApp(resistance_t resistance);
    // target power sent by the app (ERG); the tile's own target doesn't come through here
    void rememberAppPower(int32_t power);
    // stops the override and re-applies the app's last command; false if the app sent none
    bool releaseTargetPowerToApp();
    // the app's client disconnected (BLE, DIRCON, iOS bridge): drops the stored command, so another app that
    // connects next can't get it back with Return to app; the app that comes back is followed from its next command
    virtual void forgetAppCommand();

  public Q_SLOTS:
    void changeResistance(resistance_t res) override;
    virtual void changeCadence(int16_t cad);
    void changePower(int32_t power) override;
    virtual void changeRequestedPelotonResistance(int8_t resistance);
    void cadenceSensor(uint8_t cadence) override;
    void powerSensor(uint16_t power) override;
    void changeInclination(double grade, double percentage) override;
    virtual void changeSteeringAngle(double angle) { m_steeringAngle = angle; }
    virtual void resistanceFromFTMSAccessory(resistance_t res) { Q_UNUSED(res); }
    void gearUp() {
        QSettings settings;
        bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
        bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
        setGears((gears_custom_table_enabled ? m_gears : gears()) + ((gears_zwift_ratio || gears_custom_table_enabled) ? 1 :
                 settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble()));
    }
    void gearDown() {
        QSettings settings;
        bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
        bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
        setGears((gears_custom_table_enabled ? m_gears : gears()) - ((gears_zwift_ratio || gears_custom_table_enabled) ? 1 :
                 settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble()));
    }

  Q_SIGNALS:
    void bikeStarted();
    void resistanceChanged(resistance_t resistance);
    void resistanceRead(resistance_t resistance);
    void steeringAngleChanged(double angle);
    void gearOkUp(); // Signal when gear up succeeds
    void gearOkDown(); // Signal when gear down succeeds
    void gearFailedUp();   // Signal when gear up hits max
    void gearFailedDown(); // Signal when gear down hits min

  protected:
    QMap<QString, WorkoutMetric> workoutMetrics() override;
    metric RequestedResistance;
    metric RequestedPelotonResistance;
    metric RequestedCadence;

    resistance_t requestResistance = -1;
    double requestInclination = -100;

    bool ergModeSupported = false; // if a bike has this mode supported, when from the virtual bike there is a power
                                   // request there is no need to translate in resistance levels

    double m_gears = 0;
    resistance_t lastRawRequestedResistanceValue = -1;
    double lastRawRequestedInclinationValue = -100;
    uint16_t LastCrankEventTime = 0;
    double CrankRevs = 0;

    metric m_pelotonResistance;

    metric m_steeringAngle;
    bool m_dashboardSteeringLeft = false;
    bool m_dashboardSteeringRight = false;

    double m_speedLimit = 0;

    // Sim mode support: convert inclination to power for devices without native inclination
    bool m_slopeControlEnabled = false;
    double m_currentSlopePercent = 0.0;
    int m_lastSlopeTargetPower = -1;
    bool m_slopePowerChangeInProgress = false;
    QElapsedTimer m_slopePowerTimer;

    // Physics-based power calculation from slope
    virtual double computeSlopeTargetPower(double gradePercent, double speedKmh);

    // Some FTMS bikes adjust the final power rather than the simulated grade.
    virtual bool cadenceDrivenSlope() const { return false; }
    QZElapsedTimer slopeRiseClock;
    quint64 slopeCadenceBaseline = 0;
    static constexpr int kettlerMinimumPower = 25;
    double kettlerLocalSlopeTarget(double gradePercent, double rpm, double gearModifier);
    static bool freshSlopeCadence(quint64 sequence, quint64 baseline, qint64 ageMs);
    static int limitSlopeRise(int watts, int previous, qint64 elapsedMs);
    virtual bool slopeGearsScalePower() const { return false; }

    // Update power based on current slope and speed (called periodically)
    virtual void updateSlopeTargetPower(bool force = false);

    // Check if device supports native inclination control
    virtual bool supportsNativeInclination() const { return true; }

    // Helper: get current speed for slope calculations
    double getCurrentSpeedForSlope();

    uint16_t wattFromHR(bool useSpeedAndCadence);

  private:
    enum class AppCommand { None, Resistance, Power };
    AppCommand m_lastAppCommand = AppCommand::None;
    resistance_t m_lastAppResistance = 0;
    int32_t m_lastAppPower = 0;
    bool m_targetPowerOverrideActive = false;
};

#endif // BIKE_H
