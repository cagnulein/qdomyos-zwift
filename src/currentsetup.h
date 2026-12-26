#ifndef CURRENTSETUP_H
#define CURRENTSETUP_H

#include "bluetoothdevicetype.h"
#include <QCoreApplication>
#include <QList>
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
    };

    // A server on the local network that apps connect to
    struct Server {
        bool used = false;
        QString name;
        bool listening = false;
        int clients = 0;
    };

    struct Snapshot {
        bool trainer = false;
        BLUETOOTH_TYPE trainerType = UNKNOWN;
        QString trainerName; // without a trainer: the one QZ looks for (gym mode), if any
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
    };

    // {section: trainer|sensors|virtual|connections, icon, role, name, state, level: ok|bad|unknown|wait,
    // key: of the setting a tap opens, or empty}
    static QVariantList rows(const Snapshot &setup);

  private:
    static QString trainerRole(BLUETOOTH_TYPE type);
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

#endif // CURRENTSETUP_H
