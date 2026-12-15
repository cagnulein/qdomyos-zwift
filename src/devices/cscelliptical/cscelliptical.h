#ifndef CSCELLIPTICAL_H
#define CSCELLIPTICAL_H

#include "devices/elliptical.h"
#include <QElapsedTimer>
#include <QTimer>
#include <QList>
#include <QtBluetooth/QLowEnergyController>
#include <QtBluetooth/QLowEnergyService>

// Read-only elliptical exposing standard Cycling Speed and Cadence and Cycling Power services.
class cscelliptical : public elliptical {
    Q_OBJECT
  public:
    explicit cscelliptical(bool noHeartService = false);
    bool connected() override;
    uint16_t watts() override;
    bool inclinationAvailableByHardware() override { return false; }
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  signals:
    void debug(QString message);

  private:
    friend class CscEllipticalTestAccess;
    void discoverMeasurements();
    void subscribe(QLowEnergyService *service, const QBluetoothUuid &measurement);
    void processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &packet, qint64 now);
    void expireMeasurements(qint64 now);
    void resetMeasurements();
    void update();

    QList<QLowEnergyService *> services;
    QTimer refresh;
    QElapsedTimer clock;
    bool noHeartService;
    bool ready = false;
    bool crankBaseline = false;
    quint16 previousCrankRevs = 0;
    quint16 previousCrankTime = 0;
    qint64 lastCrankMotion = -1;
    qint64 lastPower = -1;
    qint64 lastUpdate = -1;
};

#endif
