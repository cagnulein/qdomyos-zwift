#ifndef ECHELONROWER_H
#define ECHELONROWER_H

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

#include "rower.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class echelonrower : public rower {
    Q_OBJECT
  public:

    FtmsRowerResistanceCapabilities ftmsResistanceCapabilities() const override { return {true, true, 1, static_cast<int>(max_resistance), 1}; }
    echelonrower(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset, double bikeResistanceGain);
    resistance_t pelotonToBikeResistance(int pelotonResistance) override;
    resistance_t resistanceFromPowerRequest(uint16_t power) override;
    resistance_t maxResistance()  override{ return max_resistance; }
    bool connected() override;
    void proxyVirtualRowerCommand(const QByteArray &value);

  private:
    const resistance_t max_resistance = 32;
    double bikeResistanceToPeloton(double resistance);
    double GetDistanceFromPacket(const QByteArray &packet);
    uint16_t wattsFromResistance(double resistance);
    QTime GetElapsedFromPacket(const QByteArray &packet);
    void btinit();
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    void forceResistance(resistance_t requestResistance);
    void sendPoll();
    uint16_t watts() override;

    QTimer *refresh;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotify1Characteristic;
    QLowEnergyCharacteristic gattNotify2Characteristic;

    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    uint8_t counterPoll = 1;
    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    int8_t lastResistanceBeforeDisconnection = -1;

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

    bool noWriteResistance = false;
    bool noHeartService = false;
    metric speedRaw;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  Q_SIGNALS:
    void disconnected();

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);
    void handleDirectUnlockChallenge(const QByteArray &challenge);
    void confirmDirectUnlock();
    void sendDirectUnlockActivation();
    void directUnlockFailed(const QString &reason);
    bool directUnlockTelemetryFrame(const QByteArray &frame) const;
    bool virtualEchelonSessionActive();
    void resetDirectUnlockState();

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // ECHELONROWER_H
