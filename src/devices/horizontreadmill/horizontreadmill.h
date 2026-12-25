#ifndef HORIZONTREADMILL_H
#define HORIZONTREADMILL_H

#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtBluetooth/qlowenergyservicedata.h>
//#include <QtBluetooth/private/qlowenergycontrollerbase_p.h>
//#include <QtBluetooth/private/qlowenergyserviceprivate_p.h>
#include <QBluetoothDeviceDiscoveryAgent>
#include <QtCore/qbytearray.h>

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

#include "treadmill.h"
#include "paragonxtelemetry.h"
#include "physicalresumespeed.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class horizontreadmill : public treadmill {
    Q_OBJECT
  public:
    horizontreadmill(bool noWriteResistance, bool noHeartService);
    bool connected() override;
    void forceSpeed(double requestSpeed);
    void start() override;
    void stop(bool pause) override;
    void queueProgramSpeedAfterStart(double speed);
    bool tm11gyCountdownEnabled() const;
    bool tm11gyStartupTargetReleased() const { return tm11gyTargetReleased; }
    void forceIncline(double requestIncline);
    double minStepInclination() override;
    double minStepSpeed() override;

    bool autoPauseWhenSpeedIsZero() override;
    bool autoStartWhenSpeedIsGreaterThenZero() override;

    // homeform's console type hint for a device that sends only bike data (ConsoleTypeHint.qml); 1 and 2 are
    // trxappgateusbtreadmill::ConsoleTypeHint
    enum { BikeDataConsoleTypeHint = 3 };
    // A Matrix CTM... console connected as a treadmill whose FTMS service has Indoor Bike Data (2AD2) but neither
    // Treadmill Data (2ACD) nor Cross Trainer Data (2ACE): the console of a bike (the treadmills share the name).
    // Only the CTM names: bluetooth.cpp sends them to this driver only while no device is set in FTMS Bike, any other
    // name stays here whatever FTMS Bike says. Not when the user picked the device in FTMS Treadmill
    static bool sendsOnlyBikeData(const QList<QBluetoothUuid> &ftmsCharacteristics, const QString &deviceName,
                                  const QString &ftmsTreadmill);

  private:
    friend class HorizonPhysicalResumeTestAccess;
    PhysicalResumeSpeed physicalResumeSpeed;
    bool physicalResumeEnabled() const;
    friend class HorizonCountdownTestAccess;
    static uint8_t ftmsStopParameter(const QString &name, bool pause);
    void cancelStartupSpeed();
    void updateFsStartupSpeed(qint64 nowMs);
    void prepareStartupSpeed(qint64 now, int seconds, bool ftms);
    void armStartupSpeed(qint64 now, int seconds);
    void beginTm11gyStart(qint64 now, int seconds);
    void processTm11gyStatus(const QByteArray &data, qint64 now);
    bool tm11gyTracking = false;
    bool tm11gyReady = false;
    bool tm11gyTargetReleased = false;
    bool tm11gyStartupFailed = false;
    qint64 tm11gyStartAt = -1;
    qint64 tm11gyFirstStatusAt = -1;
    int tm11gyCountdownMs = 0;
    QElapsedTimer startupClock;
    qint64 startupDue = -1;
    double startupSpeed = -1;
    bool startupWaiting = false;
    bool startupSpeedWrite = false;
    unsigned startupGeneration = 0;
    void writeCharacteristic(QLowEnergyService *service, QLowEnergyCharacteristic characteristic, uint8_t *data,
                             uint8_t data_len, QString info, bool disable_log = false, bool wait_for_response = false);
    void waitForAPacket();
    void startDiscover();
    void btinit();
    void setDirectDistance(double treadmillDistance, bool increment);
    // Shared production path exercised by the Bluetooth replay integration tests.
    friend class ParagonXNotificationTestAccess;
    // The heart rate regression tests feed FTMS/RSC notifications by UUID: a QLowEnergyCharacteristic with a UUID
    // cannot be created without a controller.
    friend class HorizonTreadmillHeartRateTestAccess;
    friend class HorizonT20204TestAccess;
    friend class TreadmillCadenceTestAccess;
    void processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &newValue);

    bool HORIZON_T202_04 = false;
    QList<uint16_t> horizonT20204PendingAcks; // (type << 8) | cmd
    int8_t horizonT20204Metric = -1;          // console units: -1 unknown, 0 mph, 1 km/h
    QList<uint16_t> horizonT20204ImperialSpeeds;
    QList<QByteArray> horizonT20204SentFrames; // last frames sent, for the tests
    void horizonT20204SendFrame(uint8_t type, uint8_t cmd, const uint8_t *payload, uint8_t len, const QString &info);
    void horizonT20204SendPendingAcks();
    void horizonT20204LearnUnits(uint16_t rawSpeed);
    void horizonT20204ForceSpeed(double requestSpeed);
    void horizonT20204ForceIncline(double requestIncline);
    void horizonT20204Start();
    void horizonT20204Stop(bool pause);
    ParagonXTelemetry::NotificationResult processParagonNotification(const QByteArray &newValue);
    void applyParagonTelemetry(const ParagonXTelemetry::Metrics &metrics);

    QTimer *refresh;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyCharacteristic gattWriteCharControlPointId;
    QLowEnergyCharacteristic gattWriteCharControlPointIdYpooMiniPro;
    QLowEnergyService *gattFTMSService = nullptr;
    QLowEnergyCharacteristic gattWriteCharCustomService;
    QLowEnergyService *gattCustomService = nullptr;
    QLowEnergyCharacteristic gattWriteCharMerachUnlock;
    QLowEnergyService *gattMerachUnlockService = nullptr;
    volatile int notificationSubscribed = 0;

    static inline const QBluetoothUuid DomyosServiceId{QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455")};

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QByteArray lastPacketComplete;
    ParagonXTelemetry::NotificationAssembler paragonPacketAssembler;
    ParagonXTelemetry::SessionState paragonSessionState;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    bool firstDistanceCalculated = false;
    double lastDirectDistance = -1;
    // Time (ms) of the last non-zero cadence from the treadmill (FTMS or RSC). RSC and FTMS arrive in separate packets,
    // so the cadence estimated from speed must not overwrite it while it is recent.
    qint64 lastDeviceCadenceMs = 0;
    // Time (ms) of the last non-zero heart rate from the treadmill. Packets without it (RSC) must not replace it with
    // the external heart rate (watch, or 0 when there is none) while it is recent.
    qint64 lastDeviceHeartMs = 0;
    QDateTime lastDirectDistanceChanged;
    uint8_t firstStateChanged = 0;
    double lastSpeed = 0.0;
    double lastInclination = 0;
    qint64 lastNonZeroSpeedTimestamp = 0;

    // FS/P30 startup quirk. This belongs to the concrete Horizon/FTMS driver, not
    // to the generic treadmill base class. It is transient state for one real start.
    qint64 m_fsStartupRetryWindowStarted = 0;
    double m_fsStartupTargetSpeed = -1.0;
    double m_fsPendingStartSpeed = -1.0;
    bool m_fsStartupTargetReached = false;
    bool m_fsStartupRetryDone = false;

    bool horizonPaused = false;
    double lastHorizonForceSpeed = 0;
    double minInclination = 0.0;
    double maxInclination = 15.0;
    bool zipro_shred_treadmill = false;

    bool initDone = false;
    bool initRequest = false;
    bool initPacketRecv = false;

    bool noWriteResistance = false;
    bool noHeartService = false;

    int32_t customRecv = 0;
    int32_t messageID = 0;

    bool mobvoi_treadmill = false;
    bool mobvoi_tmp_treadmill = false;
    bool kettler_treadmill = false;
    bool wellfit_treadmill = false;
    bool ks_esp_treadmill = false;
    bool sole_tt8_treadmill = false;
    bool sole_s77_treadmill = false;
    bool anplus_treadmill = false;
    bool run_bt_treadmill = false;
    // RUN BT- does not report the very first console Start via FTMS 0x2ADA.
    // Permit exactly one speed-based recording start, after seeing the belt at rest.
    bool runBtInitialStartPending = true;
    bool runBtSeenZeroSpeed = false;
    bool vision_treadmill = false;
    bool tunturi_t60_treadmill = false;
    bool trx3500_treadmill = false;
    bool sole_f85_treadmill = false;
    bool sole_f89_treadmill = false;
    bool adidas_treadmill = false;
    bool schwinn_810_treadmill = false;
    bool yesoul_treadmill = false;
    bool technogymrun = false;
    bool disableAutoPause = false;
    bool HORIZON_78AT_treadmill = false;
    bool ICONCEPT_FTMS_treadmill = false;
    bool iconcept_ftms_treadmill_inclination_table = false;
    bool DOMYOS = false;
    bool domyos_tc_treadmill = false;
    bool consoleTypeHintSent = false;
    // Tracks the attempted FTMS control/start preamble, not an acknowledged grant.
    bool domyos_tc_ftms_control_requested = false;
    bool domyosTcNeedsFtmsPreamble();
    friend class DomyosTcFtmsControlTestAccess;
    bool domyos_treadmill_ts100 = false;
    bool SW_TREADMILL = false;
    bool SW3925EAI_TREADMILL = false;
    bool BOWFLEX_T9 = false;
    bool YPOO_MINI_PRO = false;
    bool RENPHO_RQ004 = false;
    bool MX_TM = false;
    bool FIT = false;
    bool FIT_TM = false;
    bool T3G_PRO = false;
    bool T3G_ELITE = false;
    bool JFTM_T202 = false;
    bool TP1 = false;
    bool T01 = false;
    bool TM4800 = false;
    bool TM4500 = false;
    bool TM6500 = false;
    bool TM55_TREADMILL = false;
    bool FS_TREADMILL = false;
    bool SF_TREADMILL = false;
    bool WT_TREADMILL = false;
    bool THERUN_T15 = false;
    bool MERACH_TREADMILL = false;

    void testProfileCRC();
    void updateProfileCRC();
    int GenerateCRC_CCITT(uint8_t *PUPtr8, int PU16_Count, int crcStart = 65535);
    bool checkIfForceSpeedNeeding(double requestSpeed);
    float float_one_point_round(float value);

    // profiles
    uint8_t initData7[20] = {0x55, 0xaa, 0x02, 0x00, 0x01, 0x16, 0xdb, 0x02, 0xed, 0xc2,
                             0x00, 0x47, 0x75, 0x65, 0x73, 0x74, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData8[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                             0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData9[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                             0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xdc, 0x05, 0xc2, 0x07};
    uint8_t initData10[20] = {0x01, 0x01, 0x00, 0xd3, 0x8a, 0x0c, 0x00, 0x01, 0x01, 0x02,
                              0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};
    uint8_t initData11[20] = {0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30,
                              0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};
    uint8_t initData12[20] = {0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30,
                              0x30, 0x30, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData13[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30,
                              0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};
    uint8_t initData14[1] = {0x30};

    uint8_t initData7_1[20] = {0x55, 0xaa, 0x03, 0x00, 0x01, 0x16, 0xdb, 0x02, 0xae, 0x2a,
                               0x01, 0x41, 0x69, 0x61, 0x6e, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData9_1[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa4, 0x06, 0xc4, 0x07};
    uint8_t initData10_1[20] = {0x09, 0x1c, 0x00, 0x9f, 0xef, 0x0c, 0x00, 0x01, 0x01, 0x02,
                                0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};

    uint8_t initData7_2[20] = {0x55, 0xaa, 0x04, 0x00, 0x01, 0x16, 0xdb, 0x02, 0xae, 0x2a,
                               0x01, 0x41, 0x69, 0x61, 0x6e, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData9_2[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa4, 0x06, 0xc4, 0x07};
    uint8_t initData10_2[20] = {0x09, 0x1c, 0x00, 0x9f, 0xef, 0x0c, 0x00, 0x01, 0x01, 0x02,
                                0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};

    uint8_t initData7_3[20] = {0x55, 0xaa, 0x05, 0x00, 0x01, 0x16, 0xdb, 0x02, 0xa9, 0xe7,
                               0x02, 0x4d, 0x65, 0x67, 0x68, 0x61, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData9_3[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa4, 0x06, 0xc5, 0x07};
    uint8_t initData10_3[20] = {0x0b, 0x0f, 0x00, 0x4b, 0x40, 0x0c, 0x00, 0x01, 0x01, 0x02,
                                0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};

    uint8_t initData7_4[20] = {0x55, 0xaa, 0x06, 0x00, 0x01, 0x16, 0xdb, 0x02, 0xbc, 0x76,
                               0x03, 0x44, 0x61, 0x72, 0x70, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData9_4[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x07, 0xca, 0x07};
    uint8_t initData10_4[20] = {0x05, 0x1c, 0x00, 0x07, 0x25, 0x0c, 0x00, 0x01, 0x01, 0x02,
                                0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};

    uint8_t initData7_5[20] = {0x55, 0xaa, 0x07, 0x00, 0x01, 0x16, 0xdb, 0x02, 0x7d, 0xeb,
                               0x04, 0x41, 0x68, 0x6f, 0x6e, 0x61, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData9_5[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb0, 0x04, 0xcc, 0x07};
    uint8_t initData10_5[20] = {0x01, 0x08, 0x00, 0xc2, 0x0f, 0x0c, 0x00, 0x01, 0x01, 0x02,
                                0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};

    uint8_t initData7_6[20] = {0x55, 0xaa, 0x08, 0x00, 0x01, 0x16, 0xdb, 0x02, 0x03, 0x0d,
                               0x05, 0x55, 0x73, 0x65, 0x72, 0x20, 0x35, 0x00, 0x00, 0x00};
    uint8_t initData9_6[20] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xdc, 0x05, 0xc2, 0x07};
    uint8_t initData10_6[20] = {0x01, 0x01, 0x00, 0x8e, 0x6a, 0x0c, 0x00, 0x01, 0x01, 0x02,
                                0x23, 0x00, 0x00, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30};
    // profiles end

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);
    void packetReceived();
    // once per driver object, when the device sends only bike data (sendsOnlyBikeData)
    void consoleTypeHintFound(int hint, const QString &deviceName);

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
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);

    void changeInclinationRequested(double grade, double percentage);
    void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
};

#endif // HORIZONTREADMILL_H
