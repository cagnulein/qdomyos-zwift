#ifndef CHARACTERISTICWRITEPROCESSOR_H
#define CHARACTERISTICWRITEPROCESSOR_H

#include "devices/bluetoothdevice.h"
#include <QObject>
#include <QSettings>
#include <QtMath>

#define CP_INVALID -1
#define CP_OK 0

class CharacteristicWriteProcessor : public QObject {
    Q_OBJECT
  public:
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    bluetoothdevice *Bike = nullptr;

    explicit CharacteristicWriteProcessor(double bikeResistanceGain, int8_t bikeResistanceOffset,
                                          bluetoothdevice *bike, QObject *parent = nullptr);
    virtual int writeProcess(quint16 uuid, const QByteArray &data, QByteArray &out) = 0;
    void changePower(uint16_t power, bool fromApp = false);
    void changePowerFromApp(uint16_t power) { changePower(power, true); }
    virtual void changeSlope(int16_t iresistance, uint8_t crr, uint8_t cw);
  signals:
    void changeInclination(double grade, double percentage);
    void slopeChanged();
};

#endif // CHARACTERISTICWRITEPROCESSOR_H
