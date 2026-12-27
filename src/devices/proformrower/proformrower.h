#ifndef PROFORMROWER_H
#define PROFORMROWER_H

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

struct ProformRowerTelemetry {
    bool hasCadence = false;
    bool hasStrokeCount = false;
    bool hasDistance = false;
    bool hasSpeed = false;
    uint8_t cadence = 0;
    uint16_t strokeCount = 0;
    uint16_t distanceRaw = 0;
    double speedKmh = 0;
};

// Preserve a device counter across a confirmed reset; one low packet is not enough.
class ProformRowerCounter {
  public:
    uint32_t observe(uint16_t raw, bool count) {
        if (!initialized) {
            initialized = true;
            last = raw;
            total = raw;
            return total;
        }
        if (raw >= last) {
            if (count)
                total += raw - last;
            last = raw;
            pending = false;
        } else if (pending && raw > candidate && 2u * raw < last) {
            if (count) {
                // The 16-bit counter may wrap rather than reset.
                total += (last > 65000 && raw < 512) ? 65536u - last + raw : raw;
            }
            last = raw;
            pending = false;
        } else if (2u * raw < last) {
            if (!pending || raw < candidate)
                candidate = raw;
            pending = true;
        }
        return total;
    }
    uint16_t lastAccepted() const { return last; }
    bool hasValue() const { return initialized; }

  private:
    bool initialized = false;
    bool pending = false;
    uint16_t last = 0;
    uint16_t candidate = 0;
    uint32_t total = 0;
};

class ProformRowerTelemetryParser {
  public:
    bool consumeFragment(const QByteArray &fragment, ProformRowerTelemetry &telemetry);
    void reset();

  private:
    QByteArray body;
    int expectedLength = 0;
    int expectedPackets = 0;
    int receivedPackets = 0;
};

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class proformrower : public rower {
    Q_OBJECT
  public:
    proformrower(bool noWriteResistance, bool noHeartService);
    bool connected() override;
    void clearStats() override;
    void setLap() override;

  private:
    const resistance_t max_resistance = 24;
    double GetDistanceFromPacket(QByteArray packet);
    QTime GetElapsedFromPacket(QByteArray packet);
    double GetResistanceFromPacket(QByteArray packet);
    void btinit();
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    void sendPoll();
    void forceResistance(resistance_t requestResistance);

    QTimer *refresh;
    uint8_t counterPoll = 0;
    uint16_t watts() override;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotify1Characteristic;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    ProformRowerTelemetryParser telemetry750rParser;
    ProformRowerCounter distance750rCounter;
    ProformRowerCounter strokes750rCounter;
    bool baselineOnFirst750rFrame = false;
    double distance750rScale = 0.001;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    uint16_t m_watts = 0;

    bool initDone = false;
    bool initRequest = false;
    bool sportRlPfrw48120 = false;
    bool sportRlSecurityAccepted = false;

    bool noWriteResistance = false;
    bool noHeartService = false;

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
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);
    void changeInclinationRequested(double grade, double percentage);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // PROFORMROWER_H
