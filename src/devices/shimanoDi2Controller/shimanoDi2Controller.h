#ifndef SHIMANODI2CONTROLLER_H
#define SHIMANODI2CONTROLLER_H

// Shimano Di2 (12-speed wireless RDs such as RD-R8150 / RD-R9250 / RD-R7150, and the
// 11-speed EW-WU111 wireless unit) as a virtual-shifting controller for QZ.
//
// The rider assigns the hood buttons to D-FLY channels in E-TUBE Project Cyclist.
// The derailleur then reports those channels on the D-FLY service (0x18EF) through
// one indicate characteristic (0x2AC2). No bonding or E-TUBE handshake is needed.
//
// Packet decoding lives in di2DflyParser.h.

#include <QObject>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergydescriptor.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtCore/qbytearray.h>

#include "devices/bluetoothdevice.h"
#include "di2DflyParser.h"

class shimanodi2controller : public bluetoothdevice {
    Q_OBJECT
  public:
    shimanodi2controller(bool swapChannels = false);
    bool connected() override;

    static bool isDi2(const QBluetoothDeviceInfo &device);

  private:
    QLowEnergyService *dflyService = nullptr;
    QLowEnergyCharacteristic dflyChar;

    bool swapChannels = false;
    Di2DflyParser parser;

    void channelPressed(int channel);

  signals:
    void disconnected();
    void debug(QString string);
    void plus();
    void minus();

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
    void disconnectBluetooth();

  private slots:
    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);
    void serviceScanDone(void);
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // SHIMANODI2CONTROLLER_H
