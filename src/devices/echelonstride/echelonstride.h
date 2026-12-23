#ifndef ECHELONSTRIDE_H
#define ECHELONSTRIDE_H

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

#include "devices/echelonconnectsport/echelonunlock.h"
#include "treadmill.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class echelonstride : public treadmill {
    Q_OBJECT
  public:
    echelonstride(uint32_t poolDeviceTime = 200, bool noConsole = false, bool noHeartService = false,
                  double forceInitSpeed = 0.0, double forceInitInclination = 0.0);
    bool connected() override;
    static bool usesStride4Protocol(const QString &name);
    static bool decodeSpeedReport(const QString &name, const QByteArray &packet, double &speed);
    double minStepInclination() override;
    void proxyVirtualTreadmillCommand(const QByteArray &value);

    bool autoPauseWhenSpeedIsZero() override;
    bool autoStartWhenSpeedIsGreaterThenZero() override;
    bool canHandleSpeedChange() override { return false; }
    bool canHandleInclineChange() override { return false; }    

  private:
    double GetSpeedFromPacket(QByteArray packet);
    double GetInclinationFromPacket(QByteArray packet);
    double GetKcalFromPacket(QByteArray packet);
    double GetDistanceFromPacket(QByteArray packet);
    void forceSpeed(double requestSpeed);
    void forceIncline(double requestIncline);
    void updateDisplay(uint16_t elapsed);
    void btinit();
    void sendPoll();
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    bool noConsole = false;
    bool noHeartService = false;
    uint32_t pollDeviceTime = 200;
    uint8_t sec1Update = 0;
    uint8_t firstInit = 0;
    uint8_t counterPoll = 1;
    QByteArray lastPacket;
    QDateTime lastTimeCharacteristicChanged;
    bool firstCharacteristicChanged = true;

    QTimer *refresh;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotify1Characteristic;
    QLowEnergyCharacteristic gattNotify2Characteristic;

    bool initDone = false;
    bool initRequest = false;

    QTimer *directUnlockActivationTimer = nullptr;
    QTimer *directUnlockFallbackTimer = nullptr;
    QByteArray directUnlockChallenge;
    uint8_t directUnlockAuth = 0;
    bool directUnlockAttempted = false;
    bool directUnlockInProgress = false;
    bool directUnlockActivationSent = false;
    bool directUnlockSucceeded = false;

    bool stride4 = false;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);
    void speedChanged(double speed);
    void packetReceived();

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);
    void changeInclinationRequested(double grade, double percentage);
    void handleDirectUnlockChallenge(const QByteArray &newValue);
    void sendDirectUnlockActivation();
    void directUnlockFailed(const QString &reason);
    bool directUnlockTelemetryFrame(const QByteArray &newValue) const;
    bool virtualEchelonSessionActive();
    void resetDirectUnlockState();

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // ECHELONSTRIDE_H
