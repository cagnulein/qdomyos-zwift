#ifndef SOLEF80_H
#define SOLEF80_H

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

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class solef80treadmill : public treadmill {
    Q_OBJECT
  public:
    solef80treadmill(bool noWriteResistance, bool noHeartService);
    bool connected() override;
    void forceSpeed(double requestSpeed);
    void forceIncline(double requestIncline);
    double minStepInclination() override;

  private:
    // The heart rate regression tests feed notifications by UUID: a QLowEnergyCharacteristic with a UUID cannot
    // be created without a controller.
    friend class TreadmillHeartRateTestAccess;
    // In Windows experimental mode, do not let an unrelated service block the Sole control service.
    // Preserve the existing discovery path if the expected service is absent.
    static QList<QBluetoothUuid> servicesToDiscover(const QList<QBluetoothUuid> &services, bool windows,
                                                    bool inclination) {
        const QBluetoothUuid soleService(QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455"));
        if (windows && inclination && services.contains(soleService))
            return {soleService};
        return services;
    }

    // The policy is platform-independent for regression testing; only Windows activates it.
    static bool windowsSoleTelemetryFrame(const QBluetoothUuid &uuid, const QByteArray &packet) {
        return uuid == QBluetoothUuid(QStringLiteral("49535343-1e4d-4bd9-ba61-23c647249616")) &&
               packet.size() == 18;
    }
    static bool windowsSoleMotionAllowed(bool guarded, bool initialized, bool telemetryValid, qint64 ageMs) {
        // Polling can wait twice for two seconds. Allow that normal latency, but never use stale feedback.
        return !guarded || (initialized && telemetryValid && ageMs >= 0 && ageMs <= 8000);
    }
#ifdef Q_OS_WIN
    bool windowsSoleDiagnostics = false;
    QElapsedTimer windowsSoleTelemetryAge;
    bool windowsSoleMotionAllowed() const {
        return windowsSoleMotionAllowed(windowsSoleDiagnostics, initDone, windowsSoleTelemetryAge.isValid(),
                                        windowsSoleTelemetryAge.isValid() ? windowsSoleTelemetryAge.elapsed() : -1);
    }
    void discardWindowsSoleMotionRequests();
#endif

    void processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &newValue);

    void writeCharacteristic(uint8_t *data, uint8_t data_len, QString info, bool disable_log = false,
                             bool wait_for_response = false);
    void waitForAPacket();
    void startDiscover();
    void btinit();

    QTimer *refresh;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyCharacteristic gattWriteCharControlPointId;
    QLowEnergyService *gattFTMSService = nullptr;
    QLowEnergyCharacteristic gattWriteCharCustomService;
    QLowEnergyService *gattCustomService = nullptr;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    double lastSpeed = 0.0;
    double lastInclination = 0;

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;

    enum _REQUEST_STATE { IDLE = 0, UP = 1, DOWN = 2 };
    _REQUEST_STATE requestSpeedState = IDLE;
    _REQUEST_STATE requestInclinationState = IDLE;

    typedef enum TYPE {
        F80 = 0,
        F63 = 1,
        TRX7_5 = 2,
    } TYPE;
    volatile TYPE treadmill_type = F80;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);
    void packetReceived();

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

    void changeInclinationRequested(double grade, double percentage);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // SOLEF80_H
