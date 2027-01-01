#ifndef DIRCONMANAGER_H
#define DIRCONMANAGER_H

#include "devices/bluetoothdevice.h"
#include "characteristics/characteristicnotifier2a37.h"
#include "characteristics/characteristicnotifier2a53.h"
#include "characteristics/characteristicnotifier2a5b.h"
#include "characteristics/characteristicnotifier2a63.h"
#include "characteristics/characteristicnotifier2acc.h"
#include "characteristics/characteristicnotifier2acd.h"
#include "characteristics/characteristicnotifier2ad2.h"
#include "characteristics/characteristicnotifier2ad9.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "characteristics/characteristicwriteprocessore005.h"
#include "characteristics/characteristicwriteprocessor0003.h"
#include "devices/dircon/dirconpacket.h"
#include "devices/dircon/dirconprocessor.h"
#include <QObject>

#define DM_CHAR_NOTIF_OP(OP, P1, P2, P3)                                                                               \
    OP(2AD2, P1, P2, P3)                                                                                               \
    OP(2A63, P1, P2, P3)                                                                                               \
    OP(2A37, P1, P2, P3) OP(2A5B, P1, P2, P3) OP(2A53, P1, P2, P3) OP(2ACD, P1, P2, P3) OP(2ACC, P1, P2, P3)           \
        OP(2AD9, P1, P2, P3)                                                                                           \
    OP(0002, P1, P2, P3) OP(0004, P1, P2, P3)

#define DM_CHAR_NOTIF_DEFINE_OP(UUID, P1, P2, P3) CharacteristicNotifier##UUID *notif##UUID = 0;

class DirconManager : public QObject {
    Q_OBJECT
    QTimer bikeTimer;
    CharacteristicWriteProcessor2AD9 *writeP2AD9 = 0;
    CharacteristicWriteProcessor0003 *writeP0003 = 0;
    CharacteristicWriteProcessorE005 *writePE005 = 0;
    DM_CHAR_NOTIF_OP(DM_CHAR_NOTIF_DEFINE_OP, 0, 0, 0)
    QList<DirconProcessor *> processors;
    static QString getMacAddress();
    bluetoothdevice* bt = 0;

  public:
    // The serial-number of a service in mDNS, outside the Rouvy mode. Zwift tells the devices of the network apart only
    // by it, not by the name or the MAC address, so two QZ with the same one are one device for it. With dircon_id 0
    // (or a negative one) it is the index of the service (DM_MACHINE_*), the same in every QZ: a different value would
    // be a new device for the apps that know this QZ. The index is below 10, so the services of one QZ keep different
    // numbers
    static QString serialNumber(int dirconId, int machine);
    double currentGear();
    // The service apps use, for the Current setup page: the one with the most connections, without any the first,
    // which is the trainer (the heart rate one may listen while the port of the trainer is taken)
    const DirconProcessor *serviceInUse() const;
    explicit DirconManager(bluetoothdevice *t, int8_t bikeResistanceOffset = 4, double bikeResistanceGain = 1.0,
                           QObject *parent = nullptr);
  private slots:
    void bikeProvider();
  signals:
    void changeInclination(double grade, double percentage);
    void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    // the last app TCP connection to the DIRCON services closed
    void clientDisconnected();
};

#endif // DIRCOMMANAGER_H
