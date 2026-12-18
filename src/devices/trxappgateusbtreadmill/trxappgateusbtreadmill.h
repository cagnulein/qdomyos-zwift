#ifndef TRXAPPGATEUSBTREADMILL_H
#define TRXAPPGATEUSBTREADMILL_H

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

#include <QObject>
#include <QTime>

#include "treadmill.h"

class trxappgateusbtreadmill : public treadmill {
    Q_OBJECT
  public:
    struct FlowFitnessMetrics {
        bool valid = false;
        double speed = 0.0;
        double inclination = 0.0;
        double kcal = 0.0;
        double distance = 0.0;
        uint16_t heart = 0;
        uint16_t elapsed = 0;
    };

    trxappgateusbtreadmill();
    bool connected() override;

    double minStepInclination() override;
    bool canHandleSpeedChange() override { return false; }

    static QByteArray flowFitnessStartPacket();
    static QByteArray flowFitnessStopPacket();
    static FlowFitnessMetrics flowFitnessMetricsFromPacket(const QByteArray &packet);
    static bool isFlowFitnessDeviceName(const QString &deviceName);

    // What an iConsole console (TOORX, I-CONSOLE+, ICONSOLE+) says it is in its answer F0 B0 <client> <meter> <sum>
    // to the first F0 A0. The iConsole+ app picks the type only from this meter ID and can't tell a bike from an
    // elliptical either. Only the answers seen in the logs of the issues give a hint: 01 (bikes and ellipticals)
    // and C8 (bikes); D3 is a treadmill, anything else is left alone
    enum ConsoleTypeHint { NoConsoleTypeHint = 0, BikeOrEllipticalConsole = 1, BikeConsole = 2 };
    static ConsoleTypeHint consoleTypeHint(const QByteArray &frame, const QString &deviceName);
    // Toorx FTMS Bike takes only TOORX and ICONSOLE+ names: an I-CONSOLE+ console doesn't connect with it
    static bool consoleTypeHintOffersFtms(const QString &deviceName);

  private:
    static double GetSpeedFromPacket(const QByteArray &packet);
    static double GetInclinationFromPacket(const QByteArray &packet);
    static double GetKcalFromPacket(const QByteArray &packet);
    static double GetDistanceFromPacket(const QByteArray &packet);
    static uint16_t GetHeartFromPacket(const QByteArray &packet);
    static uint16_t GetElapsedFromPacket(const QByteArray &packet);
    void forceSpeed(double requestSpeed);
    void forceIncline(double requestIncline);
    void updateDisplay(uint16_t elapsed);
    void btinit(bool startTape);
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                             bool wait_for_response);
    void waitForAPacket();
    void startDiscover();
    QTimer *refresh;

    uint8_t firstVirtualTreadmill = 0;
    bool firstCharChanged = true;
    QTime lastTimeCharChanged;
    uint8_t sec1update = 0;
    QByteArray lastPacket;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotifyCharacteristic;
    QLowEnergyCharacteristic gattNotify2Characteristic;

    bool initDone = false;
    bool initRequest = false;
    bool readyToStart = false;
    bool consoleTypeHintSent = false;

    typedef enum TYPE { TRXAPPGATE = 0, IRUNNING = 1, REEBOK = 2, DKN = 3, DKN_2 = 4, IRUNNING_2 = 5, ADIDAS = 6, REEBOK_2 = 7, DKN_3 = 8, FLOW_FITNESS = 9 } TYPE;
    TYPE treadmill_type = TRXAPPGATE;

  signals:
    void disconnected();
    void debug(QString string);
    void packetReceived();
    // once, for a hint that QZ connected a bike or an elliptical as a treadmill
    void consoleTypeHintFound(int hint, const QString &deviceName);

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

#endif // TRXAPPGATEUSBTREADMILL_H
