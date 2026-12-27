#ifndef VIRTUALDEVICE_H
#define VIRTUALDEVICE_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

#include "currentsetup.h"

class DirconManager;
class QLowEnergyController;
class QLowEnergyService;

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

    // What this device became when it was created, for the Current setup page: the settings it was created from
    // may have changed since. The protocol is empty while its Bluetooth is not running
    QString protocol() const { return m_protocol; }
    QString advertisedName() const { return m_advertisedName; }
    CurrentSetup::HeartRoute heartRoute() const { return m_heartRoute; }
    CurrentSetup::Garmin garminUse() const { return m_garminUse; }
    // False when only the native iOS code knows whether an app is connected
    bool appConnectionKnown() const { return m_appConnectionKnown; }
    // An app connected over Bluetooth. Not for Android, see appLinks()
    virtual bool appConnected() { return connected(); }
    // The Wi-Fi side (Wahoo direct connect), nullptr when it is off
    virtual const DirconManager *dircon() const { return nullptr; }
#ifdef Q_OS_ANDROID
    // The Bluetooth LE links of the phone when an app last subscribed: connected() says there only that the GATT
    // server was opened (qt-patches/android/5.15.0/0002)
    QStringList appLinks() const { return m_appLinks; }
    static QStringList linkedDevices();
    static bool bluetoothOff();
#endif

protected:
    // Android advertises the Bluetooth name of the phone, whatever name is asked for
    static QString nameOnAir(const QString &name);
    // Call it with the services just added (nullptr: not used), for appLinks()
    void followApps(const QList<QLowEnergyService *> &services);
    // Android: Qt learns that the GATT server is closed after disconnectFromDevice() has returned, without
    // disconnected(), and refuses new services until then. True: not yet, next is called once it knows
    bool waitForClose(QLowEnergyController *controller, const std::function<void()> &next);
    // CharacteristicNotifier2AD2 and 2ACD send nothing for the other machines
    static bool ftmsDataSent(BLUETOOTH_TYPE type) { return type != STAIRCLIMBER && type != JUMPROPE; }
    QString m_protocol;
    QString m_advertisedName;
    CurrentSetup::HeartRoute m_heartRoute;
    CurrentSetup::Garmin m_garminUse = CurrentSetup::GarminOff;
    bool m_appConnectionKnown = true;

private:
#ifdef Q_OS_ANDROID
    QStringList m_appLinks;
    bool m_waitsForClose = false;
#endif

signals:

};

#endif // VIRTUALDEVICE_H
