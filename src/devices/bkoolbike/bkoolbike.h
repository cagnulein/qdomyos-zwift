#ifndef BKOOLBIKE_H
#define BKOOLBIKE_H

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
#include <QPointer>
#include <QQueue>
#include <QObject>
#include <QString>

#include "devices/bike.h"
#include "bkoolcadenceparser.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class bkoolbike : public bike {
    Q_OBJECT
  public:
    bkoolbike(bool noWriteResistance, bool noHeartService);
    void changePower(int32_t power) override;
    bool connected() override;
    resistance_t pelotonToBikeResistance(int pelotonResistance);
    // Keep the last explicit QZ resistance for standalone use: BKOOL reports
    // an estimated resistance based on power/cadence, not the commanded value.
    static resistance_t displayedResistance(resistance_t measured, resistance_t lastLocalCommand,
                                            bool externalControlActive) {
        return !externalControlActive && lastLocalCommand >= 0 ? lastLocalCommand : measured;
    }

  private:
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    void forceInclination(double inclination);
    void forcePower(int32_t power);
    uint16_t watts() override;
    double bikeResistanceToPeloton(double resistance);

    QTimer *refresh;

    const int max_resistance = 100;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyCharacteristic gattWriteCharControlPointId;
    QLowEnergyCharacteristic gattWriteCharCustomId;
    QLowEnergyService *gattPowerService = nullptr;
    QPointer<QLowEnergyService> gattCustomService;
    struct WriteRequest {
        QByteArray data;
        QString info;
        bool disableLog = false;
        bool waitForResponse = false;
    };
    QQueue<WriteRequest> writeQueue;
    QTimer *writeTimeoutTimer = nullptr;
    bool writeInProgress = false;
    bool currentWriteWaitingForResponse = false;
    bool customServiceReady() const;
    void clearServices();
    void processWriteQueue();
    void completeCurrentWrite();
    // QLowEnergyCharacteristic gattNotify1Characteristic;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QDateTime lastGoodCadence = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;
    bool bkool_fitness_bike = false;
    bool bkool_prefer_custom_cadence = false;
    bool bkool_smart_pro_2 = false;
    QDateTime lastPowerSample;
    uint16_t pollCounter = 0;

    uint16_t oldLastCrankEventTime = 0;
    uint16_t oldCrankRevs = 0;
    uint16_t CrankRevsRead = 0;

    // Separate from CSC (0x2A5B), which has its own counter state.
    BkoolCadence::Counter powerCadencePrevious;
    bool powerCadenceBaselineValid = false;

    double lastGearValue = -1;
    resistance_t lastLocalResistanceCommand = -1;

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
    void characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);

    void powerPacketReceived(const QByteArray &b);
};

#endif // BKOOLBIKE_H
