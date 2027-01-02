#ifndef PROFORMTREADMILL_H
#define PROFORMTREADMILL_H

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
#include <QObject>
#include <QString>

#include "treadmill.h"
#include "fitproprotocol.h"
#include <QElapsedTimer>
#include <array>

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class proformtreadmill : public treadmill {
    Q_OBJECT
  public:
    proformtreadmill(bool noWriteResistance, bool noHeartService);
    bool connected() override;
    double minStepSpeed() override { return 0.1; }
    bool isGenericMode() const { return genericMode; }
    // The 105 CST has a manually adjusted deck; this is user-entered, not telemetry.
    bool hasManualInclination() const { return proform_treadmill_105_cst && !genericMode; }
    bool setManual105CstInclination(double value) {
        if (!hasManualInclination())
            return false;
        Inclination = qBound(0.0, value, 15.0);
        return true;
    }

  private:
    double GetDistanceFromPacket(QByteArray packet);
    QTime GetElapsedFromPacket(QByteArray packet);
    void btinit();
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    void sendPoll();
    void forceIncline(double incline);
    void forceSpeed(double speed);
    std::array<uint8_t, 20> speedCommand(double speed) const;

    enum class GenericStep { None, DeviceInfo, SupportedDevices, SupportedCommands,
        SystemInfo, VersionInfo, Limits, RequiredLimits, SerialNumber, Poll, Unlock, ArmStart, ArmLockout,
        ToIdle, Start, Change, Stop, Pause, Release };
    bool genericMode=false, genericFailed=false, genericReady=false, genericArmed=false;
    bool genericOwned=false, genericStartPending=false, genericStopping=false, genericArmPartial=false;
    bool genericPausing=false, genericAwaitRunning=false;
    bool genericReducedTelemetry=false, genericReducedPulse=false, genericReducedControl=false;
    bool genericAwaitChange=false, genericLegacyArm=false;
    double genericTargetSpeed=0;
    FitProProtocol::Fields genericExpectedSetpoints;
    int genericWorkoutMode=0;
    double genericMinSpeed=0, genericMaxSpeed=0, genericMinGrade=0, genericMaxGrade=0, genericActualSpeed=0;
    GenericStep genericPending=GenericStep::None, genericNext=GenericStep::None;
    FitProProtocol::Bytes genericDeviceInfo, genericSystemInfo, genericVersionInfo, genericUnlock, genericReply;
    FitProProtocol::Chunks genericWrites;
    FitProProtocol::ReplyAssembler genericAssembler;
    std::size_t genericWriteIndex=0;
    uint8_t genericExpectedOpcode=0;
    QElapsedTimer genericDeadline, genericMotionDeadline;
    void genericReset();
    void genericFail(const QString &reason);
    void genericUpdate();
    void genericSend(GenericStep step, uint8_t device, uint8_t opcode, const FitProProtocol::Bytes &content = {});
    void genericSendNextChunk();
    void genericWritten(const QByteArray &value);
    void genericNotification(const QByteArray &value);
    void genericHandleReply(GenericStep step, const FitProProtocol::Bytes &frame);
    void genericClearRequests();
    void genericWriteFields(GenericStep step, const FitProProtocol::Fields &fields);
    bool genericSpeedAllowed(double speed) const;
    bool genericGradeAllowed(double grade) const;
    void genericStartBelt();
    FitProProtocol::FieldIds genericPollFields() const;
    bool genericRetryWithoutPulse(GenericStep step);
    bool genericControlIdle() const;
    friend class TreadmillCadenceTestAccess;

    QTimer *refresh;
    uint8_t counterPoll = 0;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotify1Characteristic;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    bool initialStateReported = false;
    bool tseries8WorkoutStarted = false;
    uint16_t m_watts = 0;

    bool initDone = false;
    bool initRequest = false;
    double maxSpeed = 22;
    double cachedSpeedRequest = -1;

    bool noWriteResistance = false;
    bool noHeartService = false;

    bool nordictrack10 = false;
    bool nordictrackt70 = false;
    bool nordictrack_t65s_treadmill = false;
    bool nordictrack_treadmill_ultra_le = false;
    bool nordictrack_treadmill_commercial_le = false;
    bool proform_treadmill_carbon_tls = false;
    bool nordictrack_s30_treadmill = false;
    bool proform_treadmill_1800i = false;
    bool proform_treadmill_se = false;
    bool proform_treadmill_8_0 = false;
    bool proform_treadmill_9_0 = false;
    bool proform_cadence_lt = false;
    bool norditrack_s25i_treadmill = false;
    bool norditrack_s25_treadmill = false;
    bool nordictrack_t65s_83_treadmill = false;
    bool nordictrack_incline_trainer_x7i = false;
    bool nordictrack_incline_trainer_x7i_ntl15010_0 = false;
    bool nordictrack_incline_trainer_x7i_netl18716_0 = false;
    bool proform_treadmill_z1300i = false;
    bool proform_pro_1000_treadmill = false;
    bool nordictrack_s20_treadmill = false;
    bool nordictrack_s20i_treadmill = false;
    bool proform_treadmill_l6_0s = false;
    bool proform_8_5_treadmill = false;
    bool proform_2000_treadmill = false;
    bool proform_treadmill_sport_8_5 = false;
    bool proform_treadmill_505_cst = false;
    bool proform_treadmill_705_cst = false;
    bool proform_carbon_tl = false;
    bool proform_proshox2 = false;
    bool proform_595i_proshox2 = false;
    bool proform_treadmill_8_7 = false;
    bool proform_treadmill_705_cst_V78_239 = false;
    bool nordictrack_treadmill_exp_5i = false;
    bool proform_carbon_tl_PFTL59720 = false;
    bool freemotion_t10_9b_hci = false;
    bool proform_treadmill_sport_70 = false;
    bool proform_treadmill_575i = false;
    bool proform_treadmill_sport_55 = false;
    bool proform_treadmill_sport_6_0 = false;
    bool proform_performance_300i = false;
    bool proform_performance_400i = false;
    bool proform_treadmill_c700 = false;
    bool proform_treadmill_c960i = false;
    bool nordictrack_tseries5_treadmill = false;
    bool nordictrack_tseries8_treadmill = false;
    bool proform_carbon_tl_PFTL59722c = false;
    bool proform_treadmill_1500_pro = false;
    bool proform_505_cst_80_44 = false;
    bool proform_trainer_8_0 = false;
    bool proform_trainer_8_0_pftl59721_int_0 = false;
    bool proform_trainer_8_0_pftl59721_0 = false;
    bool proform_treadmill_705_cst_V80_44 = false;
    bool nordictrack_t65s_treadmill_81_miles = false;
    bool nordictrack_elite_800 = false;
    bool proform_treadmill_995i = false;
    bool nordictrack_series_7 = false;
    bool proform_treadmill_sport_3_0 = false;
    bool proform_carbon_tlx_treadmill = false;
    bool proform_carbon_tlx_v84_314_treadmill = false;
    bool proform_carbon_tl_PFTL59723_6 = false;
    bool proform_treadmill_cst_505_pftl59420_0 = false;
    bool proform_treadmill_cst_505_pftl59420_2026 = false;
    bool proform_treadmill_105_cst = false;
    bool proform_treadmill_305_cst = false;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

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

#endif // PROFORMTREADMILL_H
