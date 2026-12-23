#ifndef VIRTUALDEVICE_H
#define VIRTUALDEVICE_H

#include <QObject>

class virtualdevice : public QObject
{
    Q_OBJECT
public:
    explicit virtualdevice(QObject *parent = nullptr);
    ~virtualdevice() override;
    virtual bool connected()=0;

    // Android 12 and newer: the user denied "Nearby devices" (BLUETOOTH_CONNECT)
    static bool bluetoothPermissionDenied();
    static bool noBluetoothAdapter();

signals:

};

#endif // VIRTUALDEVICE_H
