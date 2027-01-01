#ifndef TRAINPROGRAM_H
#define TRAINPROGRAM_H
#include "bluetooth.h"
#include "workoutpreviewduration.h"
#include <QGeoCoordinate>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QTime>
#include <QTimer>
#include <cmath>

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
    int8_t peloton_rower_intensity = -1; // source intensity for recalculating the pace range
    int8_t peloton_rower_difficulty = 0; // -1 lower, 0 average, 1 upper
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
    // The value at the end of a ramp that starts from speed, inclination, resistance or cadence. Only in a row that is
    // not split: loadXML() splits it with expandRamp(), compactRamps() puts it together again
    double rampSpeedTo = -1;
    double rampInclinationTo = -200;
    resistance_t rampResistanceTo = -1;
    int16_t rampCadenceTo = -1;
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

class trainprogram : public QObject {
    Q_OBJECT

  public:
    trainprogram(const QList<trainrow> &, bluetooth *b, QString *description = nullptr, QString *tags = nullptr,
                 bool videoAvailable = false);
    void save(const QString &filename);
    static trainprogram *load(const QString &filename, bluetooth *b, QString Extension);
    static QList<trainrow> loadXML(const QString &filename, BLUETOOTH_TYPE device_type);
    static bool saveXML(const QString &filename, const QList<trainrow> &rows, BLUETOOTH_TYPE device_type = UNKNOWN);
    // The rows a ramp is run with, a new one whenever a target changes; a row without a ramp comes back as it is
    static QList<trainrow> expandRamp(const trainrow &row, double ftp);
    // The reverse, for the Workout Editor. A power ramp of a ZWO or ERG file stays split
    static QList<trainrow> compactRamps(const QList<trainrow> &rows);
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
    // rampRow: the row before the current one in the same ramp. The speed, the incline and the resistance that are the
    // same in both are not sent again, so a change the user made to them during the ramp stays, as it does in a plain
    // interval. The speed with zoneHR 0 is sent again with every step of the incline
    void applyCurrentStepSettings(const trainrow *rampRow = nullptr);
    // Gives the device the position of the current row for the map, while the program has not sent one of its own yet:
    // the scheduler sends the first one only when the equipment moves, unless continuous_moving is on.
    void sendMapStart(bluetoothdevice *device);
    int currentRowIndex() const { return currentStep; }
    int currentLogicalStep() const;
    int totalLogicalSteps() const;
    // The steps among the first count rows: a ramp is one step, whatever number of rows it is split in
    static int logicalSteps(const QList<trainrow> &rows, int count);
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
    bool overrideZoneHRForCurrentRow(uint8_t zone);
    bool advanceLapButtonStep();
    static int firstBlockingLapButtonRow(const QList<trainrow> &rows, int currentStep, int candidateStep);
    static int firstBlockingTransitionRow(const QList<trainrow> &rows, int currentStep, int candidateStep);
    static bool shouldSendGpxInclination(double lastSentInclination, double nextInclination, double filter);
    static bool isBlockingTransitionRow(const trainrow &row);
    static int previewRowDurationSeconds(const trainrow &row) {
        return workoutpreview::rowSeconds(QTime(0, 0, 0).secsTo(row.duration), row.distance,
                                          row.speed, isBlockingTransitionRow(row));
    }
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

    // The program under way and the place in it, to go on after a restart of QZ (WorkoutSnapshot)
    struct State {
        QList<trainrow> rows; // with the changes the user made during the workout
        QList<trainrow> loadedRows;
        BLUETOOTH_TYPE loadedDeviceType = UNKNOWN;
        bool isFitWorkout = false;
        QString description;
        QString tags;
        qint32 ticks = 0;
        qint32 offset = 0;
        quint16 currentStep = 0;
        double currentStepDistance = 0;
        qint32 stepElapsed = 0; // seconds since the current step started
        qint32 powerOffset = 0;
        qint32 resistanceOffset = 0;
        QSet<QString> shownTextEvents; // the texts of the steps the user has seen already

        bool isEmpty() const { return rows.isEmpty(); }
        const trainrow &currentRow() const { return rows.at(currentStep); }
        // a route from a GPX file, not a list of steps
        bool isRoute() const { return !isEmpty() && !std::isnan(currentRow().latitude); }
    };
    // Empty when no program is running
    State state();
    // Goes on from there: the equipment gets the targets of the step as soon as the program runs: not paused, and
    // moving or with continuous_moving on
    void resume(const State &state);
    // resumed, and the equipment has not got the targets of the step yet
    bool isHeld() const { return heldSince.isValid(); }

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
    // as intervalTransitionApplied, without the steps inside a ramp
    void intervalStarted();
    // the program reached its end (not a circuit restart), whether or not "Stop at the end" stops the workout
    void programFinished();

  public:
    // The odometer of the equipment jumped without a metre covered (homeform::resumeUnfinishedWorkout())
    void odometerJumped(double km) { lastOdometer += km; }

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
    QDateTime heldSince; // see isHeld()
    // the end of the time that counts for the current step: it stands while the program is held
    QDateTime stepClock() const { return heldSince.isValid() ? heldSince : QDateTime::currentDateTime(); }
    
    int64_t currentTimerJitter = 0;
    QDateTime lastSchedulerCall = QDateTime::currentDateTime();

    QUdpSocket* pelotonOCRsocket = nullptr;
    void pelotonOCRcomputeTime(QString t);
    
    AuthToken* zwift_auth_token = nullptr;
    World* zwift_world = nullptr;
    int zwift_player_id = -1;

    // Track which text events have been shown for each row
    QSet<QString> shownTextEvents;  // Format: "row_index:event_index"

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

};

#endif // TRAINPROGRAM_H
