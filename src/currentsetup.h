#ifndef CURRENTSETUP_H
#define CURRENTSETUP_H

#include "bluetoothdevicetype.h"
#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QVariantList>

// The "Current setup" page: what QZ uses now. homeform reads the live objects into a Snapshot (plain values),
// rows() decides what the page shows for it.
class CurrentSetup {
    Q_DECLARE_TR_FUNCTIONS(CurrentSetup)

  public:
    // Unknown: the source gives no connection state, so the page says neither connected nor not connected
    enum Link { Connected, NotConnected, Unknown, Simulated };
    enum Search { Searching, SearchStopped, BluetoothOff, NoPermission };
    // The numbers are saved, see Device: a new one goes to the end, and devicesFromJson() checks against the last one
    enum SensorKind {
        HeartRate,
        Cadence,
        Power,
        SmartSpin2k,
        EliteRizer,
        EliteSterzo,
        Fan,
        Core,
        Moxy,
        ZwiftClick,
        ZwiftPlay,
        AntHeart,
        GarminHeart,
        WearHeart,
        AppleWatchHeart,
        SramAxs,
        ShimanoDi2,
        CycplusBc2,
        Thinkrider,
        EliteSquare
    };
    enum VirtualKind { NoVirtual, VirtualBike, VirtualTreadmill, VirtualRower, UnknownVirtual };
    // What garmin_bluetooth_compatibility gives with this virtual device
    enum Garmin { GarminOff, GarminFootPod, GarminPowerMeter, GarminNeedsPowerSensor, GarminNotUsed };

    // How an app gets the heart rate from the virtual device over Bluetooth
    struct HeartRoute {
        bool inData = false;    // next to the speed and the power, as FTMS does
        bool service = false;   // the standard heart rate service
        bool advertised = true; // false: the service is there, but a search for heart rate sensors does not find QZ
    };

    // Android names neither the client that subscribed nor the one that left, so the Bluetooth LE links of the phone
    // are compared: then, when a client last subscribed (empty: never), and now. ownLinks: made by QZ
    static Link appLink(const QStringList &then, const QStringList &now, const QStringList &ownLinks);

    struct Sensor {
        SensorKind kind = HeartRate;
        QString name;
        Link link = NotConnected;
        int lastValue = 0;      // of a source without a connection state, 0: none
        bool isTrainer = false; // used as the trainer: shown there only
        bool found = true;      // false: only chosen in the settings
        QString address;        // bluetooth::deviceAddress(), empty when it is not found
    };

    // A server on the local network that apps connect to
    struct Server {
        bool used = false;
        QString name;
        bool listening = false;
        int clients = 0;
    };

    // A device QZ was connected to before, see homeform::saveConnectedDevices()
    struct Device {
        bool isTrainer = false;
        BLUETOOTH_TYPE trainerType = UNKNOWN;
        SensorKind sensorKind = HeartRate;
        QString name;
        QString address; // bluetooth::deviceAddress()
        QDate lastUsed;

        QString id() const;
        bool isSame(const Device &other) const; // the same use too
    };
    // Puts the device first in the list, once. False: the list already had exactly this
    static bool addDevice(QList<Device> &devices, const Device &device);
    static QByteArray devicesToJson(const QList<Device> &devices);
    static QList<Device> devicesFromJson(const QByteArray &json);

    struct Snapshot {
        bool trainer = false;
        BLUETOOTH_TYPE trainerType = UNKNOWN;
        QString trainerName; // without a trainer: the one QZ looks for (gym mode), if any
        QString trainerAddress;
        Link trainerLink = NotConnected;
        Search search = SearchStopped; // without a trainer

        QList<Sensor> sensors;

        VirtualKind virtualKind = NoVirtual;
        bool virtualEnabled = true; // without one: it will start with the trainer
        QString virtualProtocol; // empty: its Bluetooth is not running
        QString virtualName;
        Link virtualLink = NotConnected; // of an app over Bluetooth
        bool virtualBluetoothOff = false;
        bool virtualStopped = false; // its Bluetooth services are not open, although it was started
        HeartRoute virtualHeart;
        Garmin virtualGarmin = GarminOff;

        Server dircon;
        Server openBikeControl;
        bool mqtt = false;
        QString mqttHost;
        bool mqttConnected = false;
        int pelotonLogin = -1; // homeform::pelotonLogin(): -1 no answer yet, 0 failed, 1 signed in

        QList<Device> previousDevices; // the ones in use too: rows() leaves them out
        QDate today;
        QLocale locale = QLocale::c(); // of the texts: for the dates
    };

    // {section: trainer|sensors|virtual|connections, icon, role, name, mark: the end of the address when another device
    // has the same name, or empty, state, level: ok|bad|unknown|wait|old,
    // key: of the setting a tap opens, or empty, id: of a previous device (level old), to remove it}
    static QVariantList rows(const Snapshot &setup);

  private:
    static bool sameDevice(const QString &name, const QString &address, const QString &otherName,
                           const QString &otherAddress);
    static QString mark(const QString &name, const QString &address, const Snapshot &setup);
    static QString trainerRole(BLUETOOTH_TYPE type);
    static const char *trainerIcon(BLUETOOTH_TYPE type);
    static QVariantList previousRows(const Snapshot &setup, bool trainers);
    static QVariantMap row(const char *section, const char *icon, const QString &role, const QString &name,
                           const QString &state, const char *level, const char *key);
    static QVariantMap linkRow(const char *section, const char *icon, const QString &role, const QString &name,
                               Link link, int lastValue, const char *key);
    static QVariantMap sensorRow(const Sensor &sensor, const Snapshot &setup);
    static QVariantMap virtualRow(const Snapshot &setup);
    static QVariantMap virtualHeartRow(const HeartRoute &heart);
    static QVariantMap virtualGarminRow(Garmin garmin);
    static QVariantMap serverRow(const char *icon, const QString &role, const Server &server, const char *key);
};

// The kind of the trainer QZ used last, for the settings pages by kind of machine (MachineFilter.qml): "bike",
// "treadmill", "rower" or "elliptical". It has a file of its own: the list of previous devices is not in the order of use
// within a day, and has no trainers without a Bluetooth name (USB, ANT+, some of the native iOS ones)
class LastMachine {
  public:
    explicit LastMachine(const QString &fileName);
    // Every second, the trainer QZ has now: written when it is another kind and it is connected, not only found
    void use(BLUETOOTH_TYPE type, CurrentSetup::Link link);
    // Of the trainer in use, without one (UNKNOWN) of the last one. Nothing written yet: the first trainer of the list.
    // Empty: none yet, or a kind without settings of its own
    QString kind(BLUETOOTH_TYPE inUse, const QList<CurrentSetup::Device> &previous) const;

  private:
    QString m_fileName;
    QString m_last;
};

#endif // CURRENTSETUP_H
