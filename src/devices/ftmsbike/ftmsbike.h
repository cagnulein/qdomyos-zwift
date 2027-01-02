#ifndef FTMSBIKE_H
#define FTMSBIKE_H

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
#include <QtCore/qqueue.h>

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
#include <QObject>
#include <QString>

#include "wheelcircumference.h"
#include "devices/bike.h"
#include "inclinationresistancetable.h"
#include "toputurefitshow.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

enum FtmsControlPointCommand {
    FTMS_REQUEST_CONTROL = 0x00,
    FTMS_RESET,
    FTMS_SET_TARGET_SPEED,
    FTMS_SET_TARGET_INCLINATION,
    FTMS_SET_TARGET_RESISTANCE_LEVEL,
    FTMS_SET_TARGET_POWER,
    FTMS_SET_TARGET_HEARTRATE,
    FTMS_START_RESUME,
    FTMS_STOP_PAUSE,
    FTMS_SET_TARGETED_EXP_ENERGY,
  FTMS_SET_TARGETED_STEPS,
    FTMS_SET_TARGETED_STRIDES,
    FTMS_SET_TARGETED_DISTANCE,
    FTMS_SET_TARGETED_TIME,
    FTMS_SET_TARGETED_TIME_TWO_HR_ZONES,
    FTMS_SET_TARGETED_TIME_THREE_HR_ZONES,
    FTMS_SET_TARGETED_TIME_FIVE_HR_ZONES,
    FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS,
    FTMS_SET_WHEEL_CIRCUMFERENCE,
    FTMS_SPIN_DOWN_CONTROL,
    FTMS_SET_TARGETED_CADENCE,
    FTMS_RESPONSE_CODE = 0x80
};

enum FtmsResultCode {
    FTMS_SUCCESS = 0x01,
    FTMS_NOT_SUPPORTED,
    FTMS_INVALID_PARAMETER,
    FTMS_OPERATION_FAILED,
    FTMS_CONTROL_NOT_PERMITTED
};

class ftmsbike : public bike {
    Q_OBJECT
  public:
    ftmsbike(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset, double bikeResistanceGain);
    ~ftmsbike();
    static bool parseFsIb50Resistance(const QByteArray &packet, resistance_t *resistance);
    // CYCPLUS T2/R200 vendor notification, signed 16-bit gear at offsets 54-55.
    static bool parseCycplusNativeGear(const QByteArray &packet, qint16 *gear);
    static bool fsIb50ResistanceGearDelta(resistance_t previousResistance, resistance_t currentResistance,
                                           qint64 msecsSinceInclinationCommand,
                                           qint64 msecsSinceInclinationMetricChange, resistance_t *delta);
    static double applyFsIb50GearGain(resistance_t gearDelta, double gearsGain);
    // Reusable classifier; currently enabled only for the H9110 BI9200.
    struct PhysicalResistanceGearLimits {
        resistance_t minimumLevel;
        resistance_t maximumLevel;
        resistance_t maximumStep;
        qint64 controlEchoGuardMs;
    };
    static bool physicalResistanceGearsEnabled(const QString &deviceName, bool optionEnabled);
    static bool domyosPhysicalResistanceGearsEnabled(const QString &deviceName, bool optionEnabled);
    static resistance_t domyosResistanceIntentTarget(resistance_t desired, resistance_t previousAppBase,
                                                      resistance_t requested, bool fromApp);
    static int domyosNativeGearSteps(double previousGear, double newGear, double gain);
    static bool shouldRetryDomyosTarget(resistance_t rejectedTarget, resistance_t nativeLevel,
                                       resistance_t pendingRequest, bool gearChanged, bool relativeControl);
    static bool physicalResistanceGearDelta(resistance_t previousResistance, resistance_t currentResistance,
                                            qint64 millisecondsSinceControlCommand,
                                            const PhysicalResistanceGearLimits &limits, resistance_t *delta);
    static bool shouldReplayPhysicalGearChange(bool featureEnabled, bool physicalShiftPending);
    static bool shouldUseRelativeResistanceControl(bool featureEnabled, bool resistanceLevelMode,
                                                    bool autoResistanceEnabled, bool zwiftFtmsConnected,
                                                    int requestPower);
    // Generic command history: an FTMS resistance notification may be a delayed
    // response to ANY recent target, not just the most recent one.
    struct PhysicalResistanceCommand {
        resistance_t fromLevel;
        resistance_t targetLevel;
        qint64 sentAtMs;
    };
    static bool matchesRecentResistanceCommand(resistance_t nativeLevel,
                                                const QList<PhysicalResistanceCommand> &commands,
                                                qint64 nowMs, qint64 guardMs);
    static bool isPhysicalResistanceCommandSettling(qint64 elapsedSinceWriteMs,
                                                     qint64 settlingWindowMs);
    static resistance_t relativeResistanceTarget(resistance_t desiredLevel, resistance_t oldGradeBase,
                                                  resistance_t newGradeBase);
    static resistance_t reanchorResistanceTarget(resistance_t observedLevel, resistance_t previousDesired,
                                                 resistance_t lastCommandedLevel);
    static resistance_t limitedResistanceTarget(resistance_t anchorLevel, resistance_t desiredLevel,
                                                 resistance_t maxStep);
    static bool isExpectedResistanceCommandEcho(resistance_t nativeLevel, resistance_t levelBeforeCommand,
                                               resistance_t targetLevel, qint64 millisecondsSinceCommand,
                                               qint64 echoGuardMs);
    static bool shouldWriteResistanceTarget(resistance_t targetLevel, resistance_t previousTargetLevel,
                                           resistance_t nativeLevel);
    static QByteArray ftmsResistanceTargetPacket(resistance_t targetLevel, resistance_t minimumLevel,
                                                 resistance_t maximumLevel);
    /** @brief Target resistance as the vendor app writes it: level x 10 as one byte (capped at 255), then as two. */
    static QList<QByteArray> dyacoResistancePackets(resistance_t requestResistance);
    static resistance_t effectiveRequestedResistance(resistance_t request, resistance_t additionalGearResistance,
                                                     bool alreadyIncludesGear);
    bool connected() override;

    resistance_t pelotonToBikeResistance(int pelotonResistance) override;
    resistance_t maxResistance() override { return max_resistance; }
    // Known by the name of the model (deviceDiscovered), and only when the bike reports its level: without it the level is
    // an estimate from the power. The limit of DRUMFIT is not the one of the bike, the scale of the SUITO is not known
    resistance_t resistanceLimit() override {
        return native_resistance_received && max_resistance != 100 && !DRUMFIT &&
                       !bluetoothDevice.name().startsWith(QLatin1String("SUITO"), Qt::CaseInsensitive)
                   ? max_resistance
                   : 0;
    }
    resistance_t resistanceFromPowerRequest(uint16_t power) override;
    void changePower(int32_t power) override;
    void stop(bool pause) override;
    void changeResistance(resistance_t resistance) override;
    void changeResistanceFromApp(resistance_t resistance) override;
    bool applyGearModifier() const override;
    bool cadenceDrivenSlope() const override {
        return m_localSlopePower && bluetoothDevice.name().compare(QStringLiteral("KETTLER BIKE"), Qt::CaseInsensitive) == 0;
    }
    bool slopeGearsScalePower() const override;
    bool replayResistanceOnGearChange() const override;
    void changeInclination(double grade, double percentage) override;
    void forgetAppCommand() override;
    static bool usesSlopePowerForDevice(const QString &deviceName);
    static bool usesToputureFitShowForDevice(const QString &deviceName, bool optionEnabled);
    double maxGears() override;
    double minGears() override;
    bool usesGearTable() const override;
    void enableManualResistancePowerAdjustment(resistance_t resistance);
    static resistance_t normalizedResistanceForDevice(const QString &deviceName, double rawResistance);
    static resistance_t rawResistanceForDevice(const QString &deviceName, resistance_t displayedResistance);
    static bool isMerachS29C(const QString &deviceName);
    static bool uses16BitResistanceForDevice(const QString &deviceName);
    static bool isMatchingFtmsControlResponse(const QBluetoothUuid &characteristicUuid,
                                              const QByteArray &response, uint8_t requestedOpcode);

    // Most FTMS bikes can use QZ's software ERG emulation, but FS-YK devices
    // should stay on direct resistance control because it doesn't send the current resistance value and it conflicts
    // with the PID HR method
    bool ergModeSupportedAvailableBySoftware() override { return !FS_YK; }
    bool inclinationAvailableBySoftware() override { return !resistance_lvl_mode; }

  private:
    // The heart rate regression tests feed notifications by UUID: a QLowEnergyCharacteristic with a UUID cannot
    // be created without a controller.
    friend class TreadmillHeartRateTestAccess;
    friend class FtmsBikeSimulationReplayTestAccess;
    friend class FirstCrankPacketTestAccess;
    friend class GearsTileTestAccess;
    friend class ResistanceTileTestAccess;
    enum class StandaloneInclinationAction { None, NewRequest, GearChange };
    StandaloneInclinationAction standaloneInclinationForUpdate(bool ftmsConnected, bool slopePowerActive,
                                                               bool replayAllowed, double &grade);
    QByteArray pendingSimulationGearReplay(bool ftmsConnected, bool replayAllowed, bool nativeGears);
    QByteArray simulationFrameWithGears(const QByteArray &frame);
    friend class FtmsBikeLogReplayAccess;
    void handleNotification(const QBluetoothUuid &uuid, const QByteArray &newValue, bool fromVendorService);
    void processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &newValue);

    struct WriteRequest {
        QByteArray data;
        QString info;
        bool disable_log = false;
        bool wait_for_response = false;
        QLowEnergyService *service = nullptr;
        QLowEnergyCharacteristic characteristic;
        bool write_without_response = false;
    };

    // Hardware boundary: tests exercise update and control routing with no radio.
    virtual QLowEnergyController::ControllerState trainerControllerState() const;
    virtual bool trainerControlPointAvailable() const;
    virtual bool slopePowerTransportReady() const;
    virtual bool zwiftPlayServiceAvailable() const { return zwiftPlayService != nullptr; }
    virtual bool writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void writeCharacteristicZwiftPlay(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    bool enqueueWrite(QLowEnergyService *service, const QLowEnergyCharacteristic &characteristic, uint8_t *data,
                      uint8_t data_len, const QString &info, bool disable_log, bool wait_for_response,
                      bool write_without_response);
    void processWriteQueue();
    void completeCurrentWrite();
    void zwiftPlayInit();
    void startDiscover();
    void setWheelDiameter(double diameter);
    uint16_t watts() override;
    void init();
    void forceResistance(resistance_t requestResistance);
    void observeDomyosPhysicalResistance(resistance_t nativeLevel, const QDateTime &now, bool enabled);
    void forcePower(int16_t requestPower);
    void forceInclination(double requestInclination);
    void stopSlopePower();
    bool m_localSlopePower = false;
    void sendZwiftPlayInclination(double inclination);
    uint16_t wattsFromResistance(double resistance);
    bool isManualResistanceBike() const;

    QTimer *refresh;
    
    // Gear modification constants
    static constexpr int GEARS_SLOPE_MULTIPLIER = 50;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyCharacteristic gattWriteCharControlPointId;
    QLowEnergyService *gattFTMSService = nullptr;

    QLowEnergyCharacteristic zwiftPlayWriteChar;
    QLowEnergyService *zwiftPlayService = nullptr;
    bool zwiftPlayInitQueued = false;

    // MOK Fitness bikes don't use the FTMS control point (0x2AD9) to change resistance,
    // they need a raw command written to a proprietary characteristic (0xFFF2) instead.
    QLowEnergyCharacteristic gattWriteCharMokFitnessId;
    QLowEnergyService *gattMokFitnessService = nullptr;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QByteArray lastPacketFromFTMS;
    QDateTime lastRefreshCharacteristicChangedPower = QDateTime::currentDateTime();
    QDateTime lastRefreshCharacteristicChanged2AD2 = QDateTime::currentDateTime();
    QDateTime lastRefreshCharacteristicChanged2ACE = QDateTime::currentDateTime();
    QDateTime lastDomyosResistanceCommand = QDateTime::currentDateTime().addSecs(-60);
    QDateTime domyosResistanceRetryAfter = QDateTime::currentDateTime().addSecs(-60);
    bool domyosRecoveringControl = false;
    QDateTime domyosRecoveryRequestAt;
    resistance_t domyosRejectedTarget = -1;
    bool domyosReceivingAppResistance = false;
    bool domyosAppSessionConnected = false;
    bool domyosGearBaselineValid = false;
    bool domyosKnobEnabled() const;
    bool ftmsFrameReceived = false;
    uint8_t firstStateChanged = 0;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    double lastGearValue = -1;
    int max_resistance = 100;

    bool initDone = false;
    bool initRequest = false;

    // Matrix R30 XR (MX-RB prefix): do not send target resistance until 2AD9 indications
    // are enabled and Request Control has been acknowledged by the bike.
    bool matrixControlPointIndicationsReady = false;
    bool matrixControlGranted = false;
    bool matrixControlRequestPending = false;
    QDateTime matrixNextControlAttempt;
    resistance_t matrixLastResistanceCommand = -1;

    bool noWriteResistance = false;
    bool noHeartService = false;

    bool powerForced = false;
    bool kettlerManualGradeActive = false;
    double kettlerManualGrade = 0.0;
    void updateKettlerManualGrade();
    resistance_t m_lastErgResistance = 0;
    resistance_t m_pendingErgResistance = -1;
    QDateTime m_pendingErgResistanceTime;
    bool manualResistancePowerAdjustmentActive = false;
    bool manualResistancePowerAdjustmentToastShown = false;
    resistance_t manualResistanceTarget = 1;

    bool resistance_lvl_mode = false;
    bool resistance_received = false;
    bool native_resistance_received = false;
    QDateTime calculatedResistanceFallbackSince;
    resistance_t lastFsIb50Resistance = -1;
    QDateTime lastFsIb50InclinationCommand;
    bool fsIb50PhysicalGearChangePending = false;

    // BI9200 FTMS resistance notifications can represent physical handlebar shifts.
    resistance_t lastPhysicalGearResistance = -1;
    QDateTime lastPhysicalGearControlCommand;
    // Last desired native level prevents repeated 0x04 writes on every Zwift slope update.
    resistance_t lastPhysicalGearTarget = -1;
    // Last Zwift grade-derived level without gear offset, for local UI shifts.
    resistance_t lastPhysicalGearAutomaticBase = -1;
    // BI9200-only state. Stored command trajectories prevent delayed responses
    // to older targets from being misclassified as handlebar presses.
    QList<PhysicalResistanceCommand> recentPhysicalResistanceCommands;
    QDateTime lastPhysicalResistanceWrite;
    QDateTime lastPhysicalGearOtherControlCommand;
    resistance_t desiredPhysicalResistance = -1;
    bool lastPhysicalGearAutomaticBaseValid = false;
    bool physicalGearChangePending = false;

    inclinationResistanceTable _inclinationResistanceTable;

    // D500V2 workaround: track if we're awaiting start simulation command after request control
    bool awaiting_start_simulation_after_request_control = false;
    resistance_t lastDomyosRequestedResistance = -1;

    bool DU30_bike = false;
    bool ICSE = false;
    bool DOMYOS = false;
    bool D500V2 = false;
    bool _3G_Cardio_RB = false;
    bool SCH_190U = false;
    bool SCH_290R = false;
    bool D2RIDE = false;
    bool WATTBIKE = false;
    bool VFSPINBIKE = false;
    bool SS2K = false;
    bool DIRETO_XR = false;
    bool INCONDI_S150I = false;
    bool JFBK5_0 = false;
    bool BIKE_ = false;
    bool SMB1 = false;
    bool LYDSTO = false;
    bool DMASUN = false;
    bool SL010 = false;
    bool REEBOK = false;
    bool TITAN_7000 = false;
    bool T2 = false;
    bool CYCPLUS_R200 = false;
    bool R200_nativeGearObserved = false;
    bool FIT_BK = false;
    bool YS_G1MPLUS = false;
    bool EXPERT_SX9 = false;
    bool PM5 = false;
    bool THINK_X = false;
    bool WLT8828 = false;
    bool VANRYSEL_HT = false;
    bool MAGNUS = false;
    bool MRK_S26C = false;
    bool MRK_S28 = false;
    bool MRK_S36C = false;
    bool HAMMER = false;
    bool HS_5000L = false;
    bool H9115 = false;
    bool DRUMFIT = false;
    bool YPBM = false;
    bool SPORT01 = false;
    bool FS_YK = false;
    bool FS_IB50 = false;
    bool FS_SB_RCR = false;
    bool S18 = false;
    bool ZIPRO_RAVE = false;
    bool SPEEDRACEX = false;
    bool USDC_D700 = false;
    bool WLT_BK = false;
    bool TOPUTURE_TEB5 = false;
    bool toputureFitShowMode = false;
    bool toputureFitShowSubscribed = false;
    QLowEnergyService *toputureFitShowService = nullptr;
    QLowEnergyCharacteristic toputureFitShowWrite;
    QLowEnergyCharacteristic toputureFitShowNotify;
    QElapsedTimer toputureFitShowClock;
    ToputureFitShow::Control toputureFitShowControl;
    bool toputureFitShowStatusSeen = false;
    bool toputureFitShowBaseValid = false;
    bool toputureFitShowAppConnected = false;
    resistance_t toputureFitShowBase = 0;
    void cancelToputureFitShowRequests();
    void resetToputureFitShow();
    void updateToputureFitShow();
    void processToputureFitShow(const QByteArray &frame);
    bool SMARTBIKE_3DIGIT = false;
    bool TX_500MB_IRON = false;
    bool MOK_FITNESS = false;
    bool TUNTURI_E50_168 = false;
    bool JOROTO_JH30PRO = false;
    bool SOLE_B94 = false;
    bool DYACO_BIKE = false; // other Sole/Spirit/Xterra FTMS bikes: target resistance level in 0.1 units
    bool VIFHTR = false;

    uint8_t secondsToResetTimer = 5;

    int16_t T2_lastGear = 0;

    uint8_t battery_level = 0;

    bool wattReceived = false;
    bool gearInclinationSent = false;

    QQueue<WriteRequest> writeQueue;
    bool isWriting = false;
    bool currentWriteWaitingForResponse = false;
    QLowEnergyService *currentWriteService = nullptr;
    QTimer *writeTimeoutTimer = nullptr;

    uint16_t oldLastCrankEventTime = 0;
    // 32 bits: a trainer without the crank counts the turns of the wheel here
    uint32_t oldCrankRevs = 0;
    QDateTime lastRevsChanged;
    QDateTime lastGoodCadence = QDateTime::currentDateTime();

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  Q_SIGNALS:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    bool shouldUseCalculatedResistanceFallback(const QDateTime &now);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
    void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
};

#endif // FTMSBIKE_H
