#ifndef DOMYOSELLIPTICAL_H
#define DOMYOSELLIPTICAL_H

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
#include <QtCore/qqueue.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qtimer.h>

#include <QDateTime>
#include <QObject>
#include <QString>

#include "devices/elliptical.h"
#include "domyoscontrolreply.h"

class domyoselliptical : public elliptical {
    Q_OBJECT
  public:
    domyoselliptical(bool noWriteResistance = false, bool noHeartService = false, bool testResistance = false,
                     int8_t bikeResistanceOffset = 4, double bikeResistanceGain = 1.0);
    ~domyoselliptical();
    bool connected() override;
    bool inclinationAvailableByHardware() override;

    double minStepInclination() override { return directLevels ? 1.0 : elliptical::minStepInclination(); }

  private:
    bool directLevels = false;
    DomyosControl::Reply pendingReply;
    struct WriteRequest {
        QByteArray data;
        QString info;
        bool disable_log;
        bool wait_for_response;
        DomyosControl::Reply reply;
    };

    double GetSpeedFromPacket(const QByteArray &packet);
    double GetInclinationFromPacket(QByteArray packet);
    double GetKcalFromPacket(const QByteArray &packet);
    double GetDistanceFromPacket(const QByteArray &packet);
    void forceResistance(resistance_t requestResistance);
    void forceInclination(int8_t requestInclination);
    void updateDisplay(uint16_t elapsed);
    void btinit_changyow(bool startTape);
    void btinit_telink(bool startTape);
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false, DomyosControl::Reply reply = {});
    void processWriteQueue();
    void startDiscover();
    uint16_t watts();

    QTimer *refresh;
    uint8_t firstVirtual = 0;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotifyCharacteristic;

    bool initDone = false;
    bool initRequest = false;
    bool noWriteResistance = false;
    bool noHeartService = false;
    bool testResistance = false;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    bool searchStopped = false;
    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QQueue<WriteRequest> writeQueue;
    bool isWriting = false;
    bool currentWriteWaitingForResponse = false;
    uint8_t initTimeouts = 0;
    QTimer *writeTimeoutTimer = nullptr;

    enum _BIKE_TYPE {
        CHANG_YOW,
        TELINK,
    };
    _BIKE_TYPE bike_type = CHANG_YOW;

  Q_SIGNALS:
    void disconnected();
    void debug(QString string);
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

#endif // DOMYOSELLIPTICAL_H
