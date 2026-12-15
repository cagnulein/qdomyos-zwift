#ifndef KETTLERC12BIKE_H
#define KETTLERC12BIKE_H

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
#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include "devices/bike.h"
#include "kettlerc12protocol.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class kettlerc12bike : public bike {
    Q_OBJECT
  public:
    kettlerc12bike(bool noWriteResistance, bool noHeartService, bool testResistance,
                   int8_t bikeResistanceOffset, double bikeResistanceGain);
    ~kettlerc12bike() override;
    resistance_t pelotonToBikeResistance(int pelotonResistance) override;
    resistance_t maxResistance() override { return max_resistance; }
    bool connected() override;

  private:
    bool setNativeResistanceLevel(int level);
    QByteArray lookupHandshakeResponse(const QByteArray &challenge);
    void btinit();
    void forceResistance(resistance_t requestResistance);
    bool setTargetPower(uint16_t watts);
    void sendPoll();
    void startDiscover();
    uint16_t watts() override;

    const resistance_t max_resistance = 250; // Max 250 watts for ergometer
    QTimer *refresh;

    // BLE Services and Characteristics
    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QList<QLowEnergyService *> gattMetricServices;

    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattChallengeCharacteristic;
    QLowEnergyCharacteristic gattHandshakeCharacteristic;
    QLowEnergyCharacteristic gattResistanceCharacteristic;
    QLowEnergyCharacteristic gattTargetPowerCharacteristic; // ATT 0x0042 in Tom's Kinomap capture
    QLowEnergyCharacteristic gattNotify0x0034;
    QLowEnergyCharacteristic gattNotify0x003e;            // Power notifications
    QLowEnergyCharacteristic gattNotify0x0048;            // Speed notifications

    bool initDone = false;
    bool initRequest = false;
    bool challengeReadPending = false;
    bool handshakeWritePending = false;
    QByteArray pendingHandshakeResponse;
    bool controlReady = false;
    bool initialResistanceSent = false;
    bool automaticPrimeAllowed = true;
    int pendingNativeResistance = -1;
    bool connectedAndDiscoveredEmitted = false;
    bool noWriteResistance = false;
    bool noHeartService = false;
    bool testResistance = false;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;

    uint8_t sec1Update = 0;
    bool targetPowerActive = false;
    uint16_t targetPowerWatts = 0;
    QElapsedTimer lastTargetPowerWrite;
    uint8_t counterPoll = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QDateTime lastGoodCadence = QDateTime::currentDateTime();
    KettlerC12Protocol::TelemetrySource telemetry;
    uint8_t firstStateChanged = 0;
    uint16_t oldLastCrankEventTime = 0;
    double oldCrankRevs = 0;

    // UUIDs seen on Kettler C12 variants/firmware revisions.
    const QBluetoothUuid KETTLER_SERVICE_UUID = QBluetoothUuid(QStringLiteral("8ce5cc01-0a4d-11e9-ab14-d663bd873d93"));
    const QBluetoothUuid KETTLER_ALT_SERVICE_UUID = QBluetoothUuid(QStringLiteral("638af000-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_CONTROL_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a100e-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_CHALLENGE_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1104-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_HANDSHAKE_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1105-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_CADENCE_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1002-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_POWER_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1003-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_SPEED_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1004-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_RESISTANCE_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1001-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid KETTLER_DISTANCE_CHAR_UUID =
        QBluetoothUuid(QStringLiteral("638a1008-7bde-3e25-ffc5-9de9b2a0197a"));
    const QBluetoothUuid CYCLING_SPEED_CADENCE_SERVICE_UUID = QBluetoothUuid((quint16)0x1816);
    const QBluetoothUuid CYCLING_POWER_SERVICE_UUID = QBluetoothUuid((quint16)0x1818);
    const QBluetoothUuid CSC_MEASUREMENT_CHAR_UUID = QBluetoothUuid((quint16)0x2A5B);
    const QBluetoothUuid CYCLING_POWER_MEASUREMENT_CHAR_UUID = QBluetoothUuid((quint16)0x2A63);
    QBluetoothUuid activeServiceUuid;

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
    void characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // KETTLERC12BIKE_H

