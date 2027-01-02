#pragma once
#include <QtGlobal>
#ifndef Q_OS_IOS
#include "devices/bike.h"
#include "volavaprotocol.h"
#include <QBluetoothDeviceInfo>
#include <QElapsedTimer>
#include <QThread>
#include <QTimer>

class volavausbbike : public bike {
    Q_OBJECT
public:
    volavausbbike(const QString &port, bool noHeartService, int8_t bikeResistanceOffset, double bikeResistanceGain);
    ~volavausbbike() override;
    bool connected() override;
    uint16_t watts() override;
    resistance_t maxResistance() override { return 100; }
    resistance_t resistanceLimit() override { return maxResistance(); }
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
signals:
    void debug(QString message);
private:
    void readSerial();
    void receive(const QByteArray &data);
    void update();
    QString port;
    QThread *reader = nullptr;
    QTimer refresh;
    QElapsedTimer lastPacket;
    VolavaUSB::Parser parser;
    VolavaUSB::ResistanceFilter filter;
    VolavaUSB::SampleFilter cadenceFilter;
    double crankFraction = 0;
    bool online = false;
};
#endif
