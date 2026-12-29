#ifndef FTMSROWER_H
#define FTMSROWER_H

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
#include "devices/distancespeedestimator.h"
#include <QElapsedTimer>
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualrower.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class ftmsrower : public rower {
    Q_OBJECT
  public:
    ftmsrower(bool noWriteResistance, bool noHeartService);
    bool connected() override;
    // BLE and regression tests share this notification entry point. nowMs is monotonic.
    void processRowerData(const QByteArray &data, qint64 nowMs);
    static bool usesDistanceForSpeed(const QString &name) {
        return name.startsWith(QStringLiteral("FIT-"), Qt::CaseInsensitive) &&
               !name.startsWith(QStringLiteral("FIT-BK-"), Qt::CaseInsensitive) &&
               !name.startsWith(QStringLiteral("FIT-TM-"), Qt::CaseInsensitive) &&
               !name.startsWith(QStringLiteral("FIT-RW-"), Qt::CaseInsensitive);
    }

    void clearStats() override;

  protected:
    void parseConcept2Data(const QBluetoothUuid &uuid, const QByteArray &newValue);
    enum class PM5StrokeSource { None, Concept2, Ftms };
    void updatePM5StrokeCount(uint16_t raw, PM5StrokeSource source);

  private:
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    uint16_t watts() override;
    void forceResistance(resistance_t requestResistance);

    bool speedFromDistance = false;
    DistanceSpeedEstimator distanceSpeed;
    QElapsedTimer notificationClock;
    QTimer *refresh;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyCharacteristic gattWriteCharControlPointId;
    QLowEnergyService *gattFTMSService = nullptr;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    volatile int notificationSubscribed = 0;

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;

    bool filterWattNull = false;
    bool WHIPR = false;
    bool KINGSMITH = false;
    bool PM5 = false;
    bool NORDLYS = false;
    bool ICONSOLE_PLUS = false;
    bool FITSHOW = false;
    bool DOMYOS = false;
    bool TC_ROWER = false;
    bool WDK_PACE_POWER = false;

    bool WATER_ROWER = false;
    bool DFIT_L_R = false;
    bool I_ROWER = false;
    bool SF_RW = false;
    bool ROWER = false;
    bool MRK_R06 = false;
    bool MRK_R11S = false;
    QDateTime lastStroke = QDateTime::currentDateTime();
    double lastStrokesCount = 0;
    
    // PM5 specific variables
    uint16_t pm5LastRawStrokeCount = 0;
    PM5StrokeSource pm5StrokeSource = PM5StrokeSource::None;
    uint8_t pm5RowState = 0;
    bool pm5RowStateReceived = false;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  Q_SIGNALS:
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
};

#endif // FTMSROWER_H
