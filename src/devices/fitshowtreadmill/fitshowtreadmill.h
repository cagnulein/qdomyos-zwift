#ifndef FITSHOWTREADMILL_H
#define FITSHOWTREADMILL_H

#include <QBluetoothDeviceDiscoveryAgent>
#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qstring.h>

#ifndef Q_OS_ANDROID
#include <QtCore/qcoreapplication.h>
#else
#include <QtGui/qguiapplication.h>
#endif
#include <QtCore/qlist.h>
#include <QtCore/qmutex.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qtimer.h>

#include <QDateTime>
#include <QElapsedTimer>
#include <QPointer>
#include <QObject>

#include <cmath>

#include "fitshowadvertisement.h"
#include "fitshowcommandqueue.h"
#include "fitshowstartspeedgate.h"
#include "fitshowstopcommand.h"
#include "treadmill.h"
#include "virtualdevices/virtualtreadmill.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

#define FITSHOW_PKT_HEADER 2
#define FITSHOW_PKT_FOOTER 3

#define FITSHOW_SYS_CONTROL 83
#define FITSHOW_SYS_INFO 0x50
#define FITSHOW_SYS_DATA 0x52
#define FITSHOW_SYS_STATUS 81
#define FITSHOW_SYS_KEY 84
#define FITSHOW_CONTROL_TARGET_OR_RUN 2
#define FITSHOW_CONTROL_READY_OR_START 1
#define FITSHOW_CONTROL_USER 0
#define FITSHOW_DATE_NOT_SUPPORT ""
#define FITSHOW_TREADMILL_SPORT_ID 0
#define FITSHOW_INFO_MODEL 0
#define FITSHOW_INFO_DATE 1
#define FITSHOW_INFO_SPEED 2
#define FITSHOW_INFO_INCLINE 3
#define FITSHOW_INFO_TOTAL 4
#define FITSHOW_INFO_UNKNOWN 5
#define FITSHOW_SYS_MODE_NORMAL 0
#define FITSHOW_SYS_MODE_TIMER 1
#define FITSHOW_SYS_MODE_DISTANCE 2
#define FITSHOW_SYS_MODE_CALORIE 3
#define FITSHOW_SYS_MODE_STEPS 4
#define FITSHOW_SYS_MODE_PROGRAMS 5
#define FITSHOW_SYS_MODE_MATCH 6
#define FITSHOW_STATUS_NORMAL 0
#define FITSHOW_STATUS_END 1
#define FITSHOW_STATUS_START 2
#define FITSHOW_STATUS_RUNNING 3
#define FITSHOW_STATUS_STOP 4
#define FITSHOW_STATUS_ERROR 5
#define FITSHOW_STATUS_SAFETY 6
#define FITSHOW_STATUS_STUDY 7
#define FITSHOW_DATA_SPORT 0
#define FITSHOW_DATA_INFO 1
#define FITSHOW_DATA_SPEED 2
#define FITSHOW_DATA_INCLINE 3
#define FITSHOW_DATA_CACHECACHE 4

class fitshowtreadmill : public treadmill {
    Q_OBJECT
  public:
    static double distanceSpeed(double legacySpeed, double correctedSpeed, double gain, double offset) {
        return gain == 1.0 && offset == 0.0 ? legacySpeed : qMax(0.0, correctedSpeed);
    }
    fitshowtreadmill(uint32_t poolDeviceTime = 200, bool noConsole = false, bool noHeartService = false,
                     double forceInitSpeed = 0.0, double forceInitInclination = 0.0);
    virtual ~fitshowtreadmill();
    bool connected() override;
    void start() override;
    void stop(bool pause) override;
    void stopWhenIdle() override;
    void setPaused(bool paused) override;
    void setAutoResistance(bool value) override;
    void changeSpeed(double speed) override;
    bool autoPauseWhenSpeedIsZero() override;
    bool autoStartWhenSpeedIsGreaterThenZero() override;
    double minStepInclination() override;
    bool stageWorkoutStart(QObject *owner, double speed);
    bool releaseWorkoutStart(QObject *owner, double speed);
    bool workoutStartRecoveryAllowed();
    enum class WorkoutStartEnd { Superseded, SensorMoved, Expired, Released };
    void cancelWorkoutStart(WorkoutStartEnd reason = WorkoutStartEnd::Superseded);
    void invalidateWorkoutSession(QObject *owner);

  signals:
    void workoutStartEnded(QObject *owner, fitshowtreadmill::WorkoutStartEnd reason);

  protected:
    virtual bool transportConnected() const;
    virtual bool transportReady() const;
    virtual void writeCharacteristic(const uint8_t *data, uint8_t data_len, const QString &info = QString());

  private:
    friend class FitShowTreadmillFeedbackTest;
    friend class ConnectionLostTestAccess;
    bool checkIncomingPacket(const uint8_t *data, uint8_t data_len) const;
    double forceSpeedOrIncline(double requestSpeed, double requestIncline, bool sendOnce = false, bool workoutTarget = false);
    void cancelPendingStartTarget(const QString &reason);
    void cancelPendingPause(const QString &reason);
    bool supportsFsPauseV11() const;
    bool useFsResumeV11() const;
    void queueStartCommand(bool resumeV11);
    void startTape();
    void expireFsResumeStart(qint64 now);
    void cancelQueuedMotion();
    void discardQueuedFsControl(uint8_t command);
    void queueStopOrPause(bool pauseRequested);
    void clearFsResume();
    void expireFsPause(qint64 now);
    bool prepareFsResume();
    void btinit(bool startTape);
    void noteQueuedWrite(const uint8_t *payload, size_t len);
    bool writePayload(const uint8_t *data, uint8_t data_len, const QString &info = QString());
    void scheduleWrite(const uint8_t *data, uint8_t data_len, const QString &info = QString());
    void startDiscover();
    void sendSportData();
    void askFitshowBikeQuestion(const QString &reason);
    void askFitshowRowerQuestion();
    QBluetoothUuid serviceId;
    bool noHeartService = false;
    bool anyrun = false;
    bool truetimer = false;
    uint32_t pollDeviceTime = 200;
    bool searchStopped = false;
    uint8_t firstInit = 0;
    QByteArray lastPacket;
    // Time (ms) of the last non-zero cadence from the RSC characteristic. It arrives in its own packet, so the cadence
    // estimated from speed in the FitShow packet must not overwrite it while it is recent.
    qint64 lastRscCadenceMs = 0;
    QDateTime lastTimeCharacteristicChanged;
    bool firstCharacteristicChanged = true;
    int MAX_INCLINE = 30;
    int COUNTDOWN_VALUE = 0;
    int MAX_SPEED = 300;
    int MIN_INCLINE = 0;
    bool inclineRangeKnown = false;
    bool inclineIgnored = false; // the last one was outside the range: the real inclination is not known
    int MIN_SPEED = 0;
    int UNIT = -100;
    int SPORT_ID;
    int USER_ID;
    bool IS_PAUSE = false;
    bool pauseFallbackAllowed = false;
    bool IS_HRC = false;
    QString DEVICE_ID_NAME;
    int TOTAL = 0;
    QDate FACTORY_DATE;
    bool IS_STATUS_STUDY = false;
    bool IS_STATUS_ERRO = false;
    bool IS_STATUS_SAFETY = false;
    bool IS_RUNNING = false;
    QPointer<QObject> m_workoutStartOwner;
    QPointer<QObject> m_workoutStartObserver;
    QPointer<QObject> m_startupSessionOwner;
    QMetaObject::Connection m_startupOwnerDestroyed;
    quint64 m_startupSessionGeneration = 0;
    bool m_startupSessionPending = false;
    void clearStartupSession(bool cancelControls);
    bool startupSessionInvalid() const;
    double m_workoutStartSpeed = -1;
    qint64 m_workoutStartAt = -1;
    qint64 m_workoutArmedAt = -1;
    qint64 m_workoutMotionAt = -1;
    int m_workoutCountdown = 0;
    int m_workoutBootstrapSpeed = -1;
    int m_workoutPreviousSpeed = -1;
    FitShowStartSpeedGate m_startSpeedGate;
    // Only restore after pause confirmation, a resume status and fresh belt motion.
    class PhysicalResumeSpeed {
    public:
        void pauseRequested(double motorSpeed) {
            cancel();
            if (std::isfinite(motorSpeed) && motorSpeed > 0.0 && motorSpeed <= 22.0) {
                saved = motorSpeed;
                state = AwaitPause;
            }
        }
        void statusPause() { if (state == AwaitPause) state = Paused; }
        void statusResume(qint64 now) {
            if (state == Paused) { state = AwaitMotion; started = now; }
        }
        double motion(double motorSpeed, qint64 now, bool canControl, bool otherRequest) {
            if (state != AwaitMotion) return -1;
            if (!canControl || otherRequest || now < started || now - started > 15000) { cancel(); return -1; }
            if (!std::isfinite(motorSpeed) || motorSpeed <= 0.0) return -1;
            const double result = saved;
            cancel();
            return result;
        }
        void cancel() { state = Idle; saved = -1; started = -1; }
        bool pending() const { return state != Idle; }
        bool awaitingMotion() const { return state == AwaitMotion; }
    private:
        enum State { Idle, AwaitPause, Paused, AwaitMotion } state = Idle;
        double saved = -1;
        qint64 started = -1;
    };
    PhysicalResumeSpeed m_fsResume;
    QZElapsedTimer m_fsResumeClock;
    qint64 m_fsPauseAt = -1;
    bool m_fsSawStopping = false;
    bool m_fsHadPause = false;
    bool m_fsAppResume = false;
    bool m_fsAwaitingResumeStart = false;
    bool m_fsResumeStartObserved = false;
    qint64 m_fsResumeStartAt = -1;
    qint64 m_fsV11EndResumeAt = -1;
    qint64 m_fsRestoreSpeedAt = -1;
    double m_fsRestoreSpeed = -1;
    int ERRNO = -1;
    int SYS_CONTROL_CMD = 0;
    int CURRENT_STATUS = 0;
    int INDOORRUN_MODE = 0;
    int INDOORRUN_CALORIE_DATA = 0;
    int INDOORRUN_TIME_DATA = 0;
    int INDOORRUN_PARAM_NUM = 0;
    int INDOORRUN_DISTANCE_DATA = 0;
    int RUN_WAY = 0;
    FitShowCommandQueue m_writeQueue;
    double m_workoutQueuedInclination = -100;
    double m_startupCommandedSpeed = -1;
    bool m_startupTargetAcknowledged = false;
    double m_startupPreviousMotorSpeed = -1;
    qint64 m_startupCommandedAt = -1;
    int m_startupStableSamples = 0;
    qint64 m_startupTelemetryAt = -1;
    quint64 m_physicalStatusSequence = 0;
    qint64 m_lastPhysicalTelemetryAt = -1;

    QTimer *refresh;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyService *gattCommunicationRSCService = nullptr;
    QLowEnergyService *gattFTMSProbeService = nullptr;
    bool fitshowBikeQuestionAsked = false;
    bool fitshowRowerQuestionAsked = false;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotifyCharacteristic;

    QDateTime lastChangedStepCount = QZClock::currentDateTime();

    bool initDone = false;
    bool initRequest = false;

    double minStepInclinationValue = 1.0;
    bool noblepro_connected = false;
    bool fs_connected = false;
    bool tunturi_t80_connected = false;
    bool merach_t12_connected = false;
    QLowEnergyService *gattMerachUnlockService = nullptr;
    QLowEnergyCharacteristic gattMerachUnlockCharacteristic;

    metric rawInclination;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif
  Q_SIGNALS:
    void disconnected();
    void debug(QString string);
    void speedChanged(double speed);
    void packetReceived();

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
    void searchingStop();

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);

    void changeInclinationRequested(double grade, double percentage);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // FITSHOWTREADMILL_H
