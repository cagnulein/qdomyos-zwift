#ifndef TRAINPROGRAM_H
#define TRAINPROGRAM_H
#include "bluetooth.h"
#include <QGeoCoordinate>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QTime>
#include <QTimer>

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

#include "zwift-api/PlayerStateWrapper.h"
#include "zwift-api/zwift_client_auth.h"

#ifdef Q_CC_MSVC
#include "zwift-api/zwift_messages.pb.h"
#endif

enum class treadmill_pid_hr_mode : int8_t {
    Default = -1,
    Speed = 0,
    Inclination = 1
};

class trainrow {
  public:
    QTime duration = QTime(0, 0, 0, 0);
    QDateTime started = QDateTime();
    QDateTime ended = QDateTime();
    double distance = -1;
    double speed = -1;
    double lower_speed = -1;   // used for peloton
    double average_speed = -1; // used for peloton
    double upper_speed = -1;   // used for peloton
    double fanspeed = -1;
    double inclination = -200;
    double lower_inclination = -200;   // used for peloton
    double average_inclination = -200; // used for peloton
    double upper_inclination = -200;   // used for peloton
    resistance_t resistance = -1;
    resistance_t lower_resistance = -1;
    resistance_t average_resistance = -1; // used for peloton
    resistance_t upper_resistance = -1;
    int8_t requested_peloton_resistance = -1;
    int8_t lower_requested_peloton_resistance = -1;
    int8_t average_requested_peloton_resistance = -1; // used for peloton
    int8_t upper_requested_peloton_resistance = -1;
    int8_t pace_intensity = -1; // used for peloton
    int16_t cadence = -1;
    int16_t lower_cadence = -1;
    int16_t average_cadence = -1; // used for peloton
    int16_t upper_cadence = -1;
    bool forcespeed = false;
    int8_t loopTimeHR = 10;
    int8_t zoneHR = -1;
    int16_t HRmin = -1;
    int16_t HRmax = -1;
    treadmill_pid_hr_mode pidHrMode = treadmill_pid_hr_mode::Default;
    int16_t HRabove = -1;
    int16_t HRbelow = -1;
    double maxSpeed = -1;
    double minSpeed = -1;
    double maxInclination = -1;
    int8_t maxResistance = -1;
    int32_t power = -1;
    bool rampIsFtpFraction = false;
    double rampPowerFromOriginal = -1.0;
    double rampPowerToOriginal = -1.0;
    int32_t mets = -1;
    bool waitForLap = false;
    QTime rampDuration = QTime(0, 0, 0, 0); // QZ split the ramp in 1 second segments. This field will tell you how long
                                            // is the ramp from this very moment
    QTime rampElapsed = QTime(0, 0, 0, 0);
    QTime gpxElapsed = QTime(0, 0, 0, 0);
    double latitude = NAN;
    double longitude = NAN;
    double altitude = NAN;
    double azimuth = NAN;

    // Text events with time offsets
    struct TextEvent {
        uint32_t timeoffset = 0;  // Time offset in seconds from the start of this row
        QString message;
    };
    QList<TextEvent> textEvents;

    QString toString() const;
};

// Heart-rate target used by the PID HR loop and shown by the PID HR and Target HR tiles.
struct heartRateTarget {
    enum Kind { None, Off, Zone, Range };
    Kind kind = None;
    int zone = 0;
    int min = 0;
    int max = 0;
    // The target belongs to the current step: its looptimehr and speed/resistance limits apply.
    bool fromTrainProgram = false;
    // Set with + or - on the HR tiles for the current step of a workout.
    bool manual = false;
};

struct heartRateTargetInput {
    bool programActive = false; // a started, non-empty program that matches the device
    int stepZone = -1;          // zonehr of the current step, -1 if not set
    int stepMin = -1;           // hrmin of the current step
    int stepMax = -1;           // hrmax of the current step
    int inheritedZone = -1;     // zonehr of the last earlier step that set one, -1 if none
    bool programHasHeartRateTargets = false; // some row sets zonehr or hrmin/hrmax (not a GPX route or Peloton class)
    bool hasStepOverride = false;
    heartRateTarget stepOverride; // manual change from the tiles for the current logical step
    QString settingsZone = QStringLiteral("Disabled");
    int settingsMin = 0;
    int settingsMax = 0;
    int settingsRange = 0;      // Target HR range (BPM): > 0 puts the lower bound that far below settingsMax
    bool settingsOff = false;   // HR control turned off below zone 1 in a free ride
};

class trainprogram : public QObject {
    Q_OBJECT

  public:
    trainprogram(const QList<trainrow> &, bluetooth *b, QString *description = nullptr, QString *tags = nullptr,
                 bool videoAvailable = false);
    void save(const QString &filename);
    static trainprogram *load(const QString &filename, bluetooth *b, QString Extension);
    static QList<trainrow> loadXML(const QString &filename, BLUETOOTH_TYPE device_type);
    static bool saveXML(const QString &filename, const QList<trainrow> &rows, BLUETOOTH_TYPE device_type = UNKNOWN);
    static bool hasTargetPower(const QString &filename);
    static QString deviceTypeToXmlKey(BLUETOOTH_TYPE type);
    static BLUETOOTH_TYPE deviceTypeFromXmlKey(const QString &key);
    static BLUETOOTH_TYPE xmlDeviceType(const QString &filename, BLUETOOTH_TYPE fallback = UNKNOWN);
    QTime totalElapsedTime();
    int currentRowElapsedSeconds() const;
    QTime currentRowElapsedTime();
    QTime currentRowRemainingTime();
    QTime remainingTime();
    double currentTargetMets();
    QTime duration();
    double totalDistance();
    trainrow currentRow();
    trainrow getRowFromCurrent(uint32_t offset);
    void increaseElapsedTime(int32_t i);
    void decreaseElapsedTime(int32_t i);
    void goToPreviousRow();
    void applyCurrentStepSettings();
    int currentRowIndex() const { return currentStep; }
    int currentLogicalStep() const;
    int totalLogicalSteps() const;
    int32_t offsetElapsedTime() { return offset; }
    void clearRows();
    double avgSpeedFromGpxStep(int gpxStep, int seconds);
    double TimeRateFromGPX(double gpxsecs, double videosecs, double currentspeed, int recordingFactor);
    int TotalGPXSecs();
    double weightedInclination(int step);
    double medianInclination(int step);
    bool adjustPowerOffsetForTrainingProgram(int32_t delta);
    int32_t powerOffsetForTrainingProgram() const { return trainingProgramPowerOffset; }
    bool adjustResistanceOffsetForTrainingProgram(int32_t delta);
    int32_t resistanceOffsetForTrainingProgram() const { return trainingProgramResistanceOffset; }
    static heartRateTarget resolveHeartRateTarget(const heartRateTargetInput &in);
    static bool heartRateTargetFromProgram(const heartRateTargetInput &in);
    static bool hasHeartRateTargets(const QList<trainrow> &rows);
    bool hasHeartRateTargets() const;
    static bool heartRateZoneRange(int zone, double maxHeartRate, const double zoneLimits[4], int &min, int &max);
    static int heartRateZoneForBpm(int bpm, double maxHeartRate, const double zoneLimits[4]);
    static bool adjustedHeartRateTarget(const heartRateTarget &current, bool zoneTile, int delta, double maxHeartRate,
                                        const double zoneLimits[4], double recoveryZoneLimit,
                                        heartRateTarget &adjusted, int rangeWidth = 0);
    static double pidHrSpeedStep(double stored);
    static heartRateTarget resumedHeartRateTarget(const heartRateTarget &off);
    static int inheritedHeartRateZone(const QList<trainrow> &rows, int currentStep);
    static int logicalStepOf(const QList<trainrow> &rows, int step);
    bool heartRateProgramActive() const;
    int inheritedHeartRateZone() const;
    bool heartRateOverride(heartRateTarget &target);
    bool setHeartRateOverride(const heartRateTarget &target);
    bool advanceLapButtonStep();
    static int firstBlockingLapButtonRow(const QList<trainrow> &rows, int currentStep, int candidateStep);
    static int firstBlockingTransitionRow(const QList<trainrow> &rows, int currentStep, int candidateStep);
    static bool shouldSendGpxInclination(double lastSentInclination, double nextInclination, double filter);
    static bool isBlockingTransitionRow(const trainrow &row);
    static QString pidHrModeToString(treadmill_pid_hr_mode mode);
    static treadmill_pid_hr_mode pidHrModeFromString(const QString &value);
    static treadmill_pid_hr_mode effectivePidHrMode(const trainrow &row, treadmill_pid_hr_mode globalMode);
    bool powerzoneWorkout() {
        foreach(trainrow r, rows) {
            if(r.power != -1) return true;
        }
        return false;
    }
    bool chartTargetWorkout() {
        foreach(trainrow r, rows) {
            if(r.power != -1 || r.zoneHR != -1 || r.HRmin != -1 || r.HRmax != -1 ||
               r.HRabove != -1 || r.HRbelow != -1) return true;
        }
        return false;
    }
    bool speedInclinationTargetWorkout() {
        foreach(trainrow r, rows) {
            if(r.speed != -1 || r.inclination != -200) return true;
        }
        return false;
    }

    QList<trainrow> rows;
    QList<trainrow> loadedRows; // rows as loaded
    BLUETOOTH_TYPE loadedDeviceType = UNKNOWN;
    bool isFitWorkout = false;
    bool fitWorkoutMatchesDevice() const;
    QString description = "";
    QString tags = "";
    bool enabled = true;
    bool videoAvailable = false;
    void setVideoAvailable(bool v) {videoAvailable = v;}

    void restart();
    bool isStarted() { return started; }
    void scheduler(int tick);

    void applySpeedFilter();

  public slots:
    void onTapeStarted();
    void scheduler();

private slots:
    void pelotonOCRprocessPendingDatagrams();

  signals:
    void start();
    void stop(bool paused);
    void lap();
    void changeSpeed(double speed);
    bool changeFanSpeed(uint8_t speed);
    void changeInclination(double grade, double inclination);
    void changeNextInclination300Meters(QList<MetersByInclination>);
    void changeResistance(resistance_t resistance);
    void changeRequestedPelotonResistance(int8_t resistance);
    void changeCadence(int16_t cadence);
    void changePower(int32_t power);
    void changeSpeedAndInclination(double speed, double inclination);
    void changeGeoPosition(QGeoCoordinate p, double azimuth, double avgAzimuthNext300Meters);
    void changeTimestamp(QTime source, QTime actual);
    void toastRequest(QString message);
    void zwiftLoginState(bool ok);
    void intervalTransitionApplied();

  private:
    void end();
    bool advanceBlockingStep(const QString &toastMessage);
    bool currentHeartRateEndConditionSatisfied() const;
    QString currentHeartRateEndConditionMessage() const;
    mutable QRecursiveMutex schedulerMutex;
    double avgAzimuthNext300Meters();
    QList<MetersByInclination> inclinationNext300Meters();
    QList<MetersByInclination> avgInclinationNext300Meters();
    double avgInclinationNext100Meters(int step);
    uint32_t calculateTimeForRow(int32_t row);
    uint32_t calculateTimeForRowMergingRamps(int32_t row);
    double calculateDistanceForRow(int32_t row);
    bluetooth *bluetoothManager;
    bool started = false;
    int32_t ticks = 0;
    uint16_t currentStep = 0;
    int32_t offset = 0;
    double lastOdometer = 0;
    double currentStepDistance = 0;
    QTimer timer;
    double lastGpxRateSetAt = 0.0;
    double lastGpxRateSet = 0.0;
    double lastGpxSpeedSet = 0.0;
    int lastStepTimestampChanged = 0;
    double lastCurrentStepDistance = 0.0;
    QTime lastCurrentStepTime = QTime(0, 0, 0);
    int32_t trainingProgramPowerOffset = 0;
    int32_t trainingProgramResistanceOffset = 0;
    int lastLapButtonToastStep = -1;
    int lastLapButtonToastTick = -30;
    int heartRateOverrideStep = -1; // logical step the manual HR change belongs to
    heartRateTarget heartRateOverrideTarget;
    
    int64_t currentTimerJitter = 0;
    QDateTime lastSchedulerCall = QDateTime::currentDateTime();

    QUdpSocket* pelotonOCRsocket = nullptr;
    void pelotonOCRcomputeTime(QString t);
    
    AuthToken* zwift_auth_token = nullptr;
    World* zwift_world = nullptr;
    int zwift_player_id = -1;

    // Track which text events have been shown for each row
    QSet<QString> shownTextEvents;  // Format: "row_index:timeoffset"

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

};

#endif // TRAINPROGRAM_H
