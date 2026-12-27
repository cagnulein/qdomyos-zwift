#ifndef VIRTUALBIKE_H
#define VIRTUALBIKE_H

#include <QObject>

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
#include <QtCore/qloggingcategory.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qtimer.h>
#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif
#include "devices/dircon/dirconmanager.h"
#include "virtualdevices/virtualdevice.h"

class bike;

class virtualbike : public virtualdevice {

    Q_OBJECT
  public:
    virtualbike(bluetoothdevice *t, bool noWriteResistance = false, bool noHeartService = false,
                int8_t bikeResistanceOffset = 4, double bikeResistanceGain = 1.0,
                bool forceClassicMode = false, DirconManager *existingDirconManager = nullptr);
    ~virtualbike() override;
    bool connected() override;
    const DirconManager *dircon() const override { return dirconManager; }
#ifdef Q_OS_IOS
    bool appConnected() override { return h ? iosAppConnected : connected(); }
#endif
    void relayEchelonPacket(const QBluetoothUuid &sourceUuid, const QByteArray &value);
    DirconManager *detachDirconManager();
    void rebindTrainer(bluetoothdevice *trainer);
    bool ftmsDeviceConnected() { return lastFTMSFrameReceived != 0 || lastDirconFTMSFrameReceived != 0; }
    qint64 whenLastFTMSFrameReceived() {
        if (lastFTMSFrameReceived != 0)
            return lastFTMSFrameReceived;
        else
            return lastDirconFTMSFrameReceived;
    }
    double currentGear();
    void publishSteeringAngle();

    // FTMS BLE, DIRCON and the iOS bridge: in ERG with no app frame for 2 s the bike's last target is re-sent
    static bool resendLastTargetPower(qint64 lastFrame, qint64 now, bool ergMode);

    // Used by bikeProvider() on bikes that support the T.Power release (issue 5316). latestFrame is the app's latest
    // control point command since the previous tick (empty if none), from Swift's getLatestFTMSMessage(): it goes
    // through writeProcess() once, as on FTMS BLE and DIRCON, instead of re-sending Swift's cached grade or power
    // every tick by zwift_erg, which the T.Power +/- also sets (re-sending the app's power reset the tile's target
    // to 0), and a cached value can never be replayed over a newer command of another kind.
    static void applyIosAppCommands(CharacteristicWriteProcessor2AD9 *writeP, bike *device,
                                    const QByteArray &latestFrame, qint64 lastFrame, qint64 now);

  private:
    friend class VirtualBikeBleRecoveryTestAccess;
    bool bleRecoveryPending = false;
    quint64 bleRecoveryGeneration = 0;
    bool trainerSuspended = false;
    quint32 peripheralAdapterGeneration = 0;
    void scheduleBleRecovery();
    // Virtual so host tests can exercise scheduling without a Bluetooth adapter.
    virtual void initializePeripheral();
    friend class FtmsBikeSimulationReplayTestAccess;
    // Keep platform transport bookkeeping at the same boundary as the received control frame.
    int receiveBleFtmsFrame(const QLowEnergyCharacteristic &characteristic, const QByteArray &frame,
                            QByteArray &reply, bool forward);
    QByteArray decodeBleZwiftLoad(const QByteArray &receivedData);
    void receiveIosFtmsFrame(const QByteArray &frame, bool &ergMode);
    void dirconClientDisconnected();
    QLowEnergyController *leController = nullptr;
    QLowEnergyService *serviceHR = nullptr;
    QLowEnergyService *serviceBattery = nullptr;
    QLowEnergyService *serviceFIT = nullptr;
    QLowEnergyService *service = nullptr;
    QLowEnergyService *serviceChanged = nullptr;
    QLowEnergyService *serviceCSC = nullptr;
    QLowEnergyService *serviceTacxCustom = nullptr;
    QLowEnergyService *serviceWattAtomBike = nullptr;
    QLowEnergyService *serviceZwiftPlayBike = nullptr;
    bool steeringEnabled = false;
    QLowEnergyService *serviceSteering = nullptr;
    QLowEnergyServiceData serviceDataSteering;
    QLowEnergyAdvertisingData steeringScanResponse;
    void addSteeringService();
    QLowEnergyAdvertisingData advertisingData;
    QLowEnergyServiceData serviceDataHR;
    QLowEnergyServiceData serviceDataBattery;
    QLowEnergyServiceData serviceDataFIT;
    QLowEnergyServiceData serviceData;
    QLowEnergyServiceData serviceDataChanged;
    QLowEnergyServiceData serviceDataCSC;
    QLowEnergyServiceData serviceDataTacxCustom;
    QLowEnergyServiceData serviceEchelon;
    QLowEnergyServiceData serviceDataWattAtomBike;
    QLowEnergyServiceData serviceDataZwiftPlayBike;
    QLowEnergyService *serviceDIS = nullptr;
    QLowEnergyServiceData serviceDataDIS;
    QTimer bikeTimer;
    bluetoothdevice *Bike;
    CharacteristicWriteProcessor2AD9 *writeP2AD9 = 0;
    CharacteristicWriteProcessor0003 *writeP0003 = 0;
    CharacteristicNotifier2AD2 *notif2AD2 = 0;
    CharacteristicNotifier2AD9 *notif2AD9 = 0;
    CharacteristicNotifier2A63 *notif2A63 = 0;
    CharacteristicNotifier2A37 *notif2A37 = 0;
    CharacteristicNotifier2A5B *notif2A5B = 0;
    CharacteristicNotifier0002 *notif0002 = 0;
    CharacteristicNotifier0004 *notif0004 = 0;

    qint64 lastFTMSFrameReceived = 0;
    qint64 lastDirconFTMSFrameReceived = 0;

    bool noHeartService = false;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    DirconManager *dirconManager = 0;
    int iFit_pelotonToBikeResistance(int pelotonResistance);
    int iFit_resistanceToIfit(int ifitResistance);
    qint64 iFit_timer = 0;
    qint64 iFit_TSLastFrame = 0;
    QByteArray iFit_LastFrameReceived;
    resistance_t iFit_LastResistanceRequested = 0;
    bool iFit_Stop = false;

    bool echelonInitDone = false;
    bool forceClassicMode = false;
    void echelonWriteResistance();
    void echelonWriteStatus();
    bool isEchelonVirtualEnabled() const;
    bool garminPowerMeter() const;
#ifdef Q_OS_ANDROID
    void startAndroidAdvertising();
#endif
    void attachDirconManager(DirconManager *manager);

    void writeCharacteristic(QLowEnergyService *service, const QLowEnergyCharacteristic &characteristic,
                             const QByteArray &value);
    void writeTacxCustomNotification(const QByteArray &value);
    void broadcastTacxCustomData();
    void handleTacxCustomWrite(const QByteArray &newValue);
    QByteArray buildTacxAntResponse(quint8 page) const;
    QByteArray buildTacxAntBroadcast(quint8 page);
    static quint8 tacxAntChecksum(const QByteArray &payload);
    quint8 tacxBroadcastPageToggle = 0;
    quint8 tacxUpdateEventCount = 0;
    quint16 tacxAccumulatedPower = 0;
    qint64 tacxLastBroadcastMs = 0;
    quint16 tacxLastProprietaryInclineRaw = 0;
    
#ifdef Q_OS_IOS
    lockscreen *h = 0;
    bool iosAppConnected = false;
#endif
    
    // Struct to hold varint decoding result
    struct VarintResult {
       qint64 value;
       int bytesRead;
    };
    VarintResult decodeVarint(const QByteArray& bytes, int startIndex);
    
  signals:
    void changeInclination(double grade, double percentage);

    void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);

  private slots:
    void dirconFtmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void bikeProvider();
    void reconnect();
    void appClientDisconnected();
    void error(QLowEnergyController::Error newError);
};

#endif // VIRTUALBIKE_H
