#ifndef TRXAPPGATEUSBROWER_H
#define TRXAPPGATEUSBROWER_H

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

#include "devices/rower.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualrower.h"
#include "virtualdevices/virtualtreadmill.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

// Experimental DKN handshake, based on the short TC174 identity from the
// DKN log and the FINNLO capture in #5976. No rowing metrics are decoded yet.
class DknTc174Protocol {
public:
    enum class Command { None, IdentityAck, Initialize, Start };

    static bool matches(const QString &name, bool enabled) {
        return enabled && name.compare(QStringLiteral("TC174"), Qt::CaseInsensitive) == 0;
    }

    static bool validFrame(const QByteArray &frame) {
        const auto size = frame.size();
        if (size < 5 || size > 255 || quint8(frame.at(0)) != 0x5b ||
            quint8(frame.at(2)) != size || quint8(frame.at(size - 1)) != 0x5d)
            return false;
        quint8 checksum = 0;
        for (int i = 1; i < size - 2; ++i)
            checksum = quint8(checksum + quint8(frame.at(i)));
        return checksum == quint8(frame.at(size - 2));
    }

    static QByteArray encode(Command command) {
        switch (command) {
        case Command::IdentityAck: return QByteArray::fromHex("5bc10631f85d");
        case Command::Initialize: return QByteArray::fromHex("5b820631b95d");
        case Command::Start: return QByteArray::fromHex("5b830630b95d");
        case Command::None: return {};
        }
        return {};
    }

    void reset() { state = State::WaitingIdentity; due = 0; retries = 0; }
    bool streaming() const { return state == State::Streaming; }

    Command receive(const QByteArray &frame, qint64 now) {
        if (!validFrame(frame))
            return Command::None;
        if (frame == QByteArray::fromHex("5b81077401fd5d")) {
            if (state == State::WaitingIdentity) {
                state = State::InitDelay;
                due = now + 200;
                retries = 0;
            }
            return Command::IdentityAck;
        }
        if (frame == QByteArray::fromHex("5bc20631f95d") && state == State::AwaitInitAck) {
            state = State::StartDelay;
            due = now + 900;
            retries = 0;
        } else if (frame == QByteArray::fromHex("5bc30631fa5d") && state == State::AwaitStartAck) {
            state = State::Streaming;
        }
        return Command::None;
    }

    Command tick(qint64 now) {
        if (now < due)
            return Command::None;
        if (state == State::InitDelay || state == State::AwaitInitAck) {
            if (retries >= 3) { reset(); return Command::None; }
            state = State::AwaitInitAck;
            ++retries;
            due = now + 3000;
            return Command::Initialize;
        }
        if (state == State::StartDelay || state == State::AwaitStartAck) {
            if (retries >= 3) { reset(); return Command::None; }
            state = State::AwaitStartAck;
            ++retries;
            due = now + 3000;
            return Command::Start;
        }
        return Command::None;
    }

private:
    enum class State { WaitingIdentity, InitDelay, AwaitInitAck, StartDelay, AwaitStartAck, Streaming };
    State state = State::WaitingIdentity;
    qint64 due = 0;
    unsigned retries = 0;
};

class trxappgateusbrower : public rower {
    Q_OBJECT
  public:
    trxappgateusbrower(bool noWriteResistance = false, bool noHeartService = false, int8_t bikeResistanceOffset = 4,
                   double bikeResistanceGain = 1.0, bool dknTc174 = false);
    bool connected() override;
    resistance_t maxResistance() override;

    struct IConsoleRowerMetrics {
        bool valid = false;
        int elapsed = 0;
        int strokes = 0;
        int cadence = 0;
        int distanceMeters = 0;
        int calories = 0;
        int heart = 0;
        int watts = 0;
        int resistance = 0;
        int paceSeconds = 0;
        double speed = 0;
    };
    static IConsoleRowerMetrics iConsoleRowerMetricsFromPacket(const QByteArray &packet);

  private:
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    uint16_t watts() override;
    void forceResistance(resistance_t requestResistance);
    void btinit();
    double GetSpeedFromPacket(const QByteArray &packet);
    double GetCadenceFromPacket(const QByteArray &packet);
    double GetWattFromPacket(const QByteArray &packet);

    QTimer *refresh;

    QLowEnergyService* gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotify1Characteristic;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    const uint8_t max_resistance = 72; // 24;
    const uint8_t default_resistance = 6;

    const bool dknTc174;
    DknTc174Protocol dknProtocol;
    QElapsedTimer dknClock;
    void sendDknCommand(DknTc174Protocol::Command command);

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;
    bool mearch_novarow_r50 = false;

    uint8_t counterPoll = 0;
    bool searchStopped = false;


#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  Q_SIGNALS:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
    void searchingStop();

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
    void changeInclinationRequested(double grade, double percentage);
    // void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
};

#endif // TRXAPPGATEUSBROWER_H
