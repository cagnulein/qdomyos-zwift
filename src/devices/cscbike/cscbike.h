#ifndef CSCBIKE_H
#define CSCBIKE_H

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
#include "devices/strydrunpowersensor/strydbatterytoastpolicy.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class cscbike : public bike {
    Q_OBJECT
  public:
    enum class SensorMode { DefaultBike, SpeedSensorBike, CadenceAccessory };
    cscbike(bool noWriteResistance, bool noHeartService, bool noVirtualDevice,
            SensorMode sensorMode = SensorMode::DefaultBike);
    bool isSpeedSensorBike() const { return sensorMode == SensorMode::SpeedSensorBike; }
    static double speedFromWheelRevolutions(uint32_t previousRevolutions, uint32_t currentRevolutions,
                                            uint16_t previousEventTime, uint16_t currentEventTime,
                                            double circumferenceMillimetres);
    static double speedSensorPowerFromSpeed(double speed);
    // Keep repeated measurements until the last actual wheel event becomes stale.
    struct WheelSpeedTracker {
        bool initialized = false;
        uint32_t revolutions = 0;
        uint16_t eventTime = 0;
        qint64 lastMotionMs = 0;
        qint64 lastSampleMs = 0;
        double speed = 0;
        double observe(uint32_t revs, uint16_t ticks, double circumference, qint64 nowMs);
        double speedAt(qint64 nowMs) const;
    };
    bool connected() override;
    bool isJorotoBike() const { return jorotoBike; }
    void enableManualResistancePowerAdjustment(resistance_t resistance);
    static uint16_t customResistanceAdjustedWatts(double cadence, resistance_t resistance);
    static resistance_t customResistanceMax();
    static bool useCustomResistancePowerTable();
    static resistance_t clampedCustomResistance(resistance_t resistance);

  private:
    friend class CscBikeReplayTest;
    void processMeasurement(const QBluetoothUuid &uuid, const QByteArray &newValue);
    //    void writeCharacteristic(uint8_t *data, uint8_t data_len, QString info, bool disable_log = false, //Unused
    //                             bool wait_for_response = false);
    void startDiscover();
    uint16_t watts() override;

    QTimer *refresh;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyService* cadenceService = nullptr;
    QLowEnergyCharacteristic cadenceChar;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QDateTime lastGoodCadence = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    bool charNotified = false;

    StrydBatteryToastPolicy batteryToastPolicy;
    QElapsedTimer batteryToastClock;
    void publishBatteryToast();

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;
    bool noVirtualDevice = false;
    SensorMode sensorMode = SensorMode::DefaultBike;
    WheelSpeedTracker wheelSpeed;
    QElapsedTimer wheelClock;
    bool speedModeCrankInitialized = false;
    bool speedModeUsesExternalCadence() const;
    bool jorotoBike = false;
    bool manualResistancePowerAdjustmentActive = false;
    bool manualResistancePowerAdjustmentToastShown = false;
    resistance_t manualResistanceTarget = 1;

    bool readMethod = false;

    uint16_t oldLastCrankEventTime = 0;
    // 32 bits: a sensor without the crank counts the turns of the wheel here
    uint32_t oldCrankRevs = 0;
    QDateTime lastRevsChanged;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

    uint16_t manualResistanceAdjustedWatts();
    double manualResistancePowerMultiplier();

  signals:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
    void onManualResistanceAdjusted(resistance_t resistance);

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
};

#endif // CSCBIKE_H

