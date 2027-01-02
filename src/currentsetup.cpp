#include "currentsetup.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

QVariantList CurrentSetup::rows(const Snapshot &setup) {
    QVariantList list;

    if (setup.trainer) {
        QVariantMap map = linkRow("trainer", trainerIcon(setup.trainerType), trainerRole(setup.trainerType),
                                  setup.trainerName, setup.trainerLink, 0, "filter_device");
        map.insert(QStringLiteral("mark"), mark(setup.trainerName, setup.trainerAddress, setup));
        list << map;
    } else {
        const QString state =
            setup.search == BluetoothOff ? tr("Bluetooth is off")
            : setup.search == Searching  ? tr("Searching for the device...")
            // the words of the home page, there in two lines
            : setup.search == NoPermission
                ? QCoreApplication::translate("homeform", "Allow \"Nearby devices\"\nand restart QZ")
                      .replace(QLatin1Char('\n'), QLatin1Char(' '))
                : tr("Search stopped");
        list << row("trainer", "bluetooth_searching", tr("No trainer"), setup.trainerName, state,
                    setup.search == Searching ? "wait" : "bad", "filter_device");
    }

    list << previousRows(setup, true);

    const int beforeSensors = list.size();
    for (const Sensor &sensor : setup.sensors) {
        if (sensor.isTrainer)
            continue;
        QVariantMap map = sensorRow(sensor, setup);
        map.insert(QStringLiteral("mark"), mark(sensor.name, sensor.address, setup));
        list << map;
    }
    if (list.size() == beforeSensors)
        list << row("sensors", "favorite", tr("No sensors"), QString(), QString(), "wait", "");
    list << previousRows(setup, false);

    list << virtualRow(setup);
    if (setup.virtualKind != NoVirtual && setup.virtualKind != UnknownVirtual && !setup.virtualProtocol.isEmpty() &&
        !setup.virtualBluetoothOff && !setup.virtualStopped) {
        list << virtualHeartRow(setup.virtualHeart);
        if (setup.virtualGarmin != GarminOff)
            list << virtualGarminRow(setup.virtualGarmin);
    }

    const int beforeConnections = list.size();
    if (setup.dircon.used)
        list << serverRow("sensors", tr("Wahoo direct connect"), setup.dircon, "dircon_yes");
    if (setup.openBikeControl.used)
        list << serverRow("sports_esports", QStringLiteral("OpenBikeControl"), setup.openBikeControl,
                          "mywhoosh_link_enabled");
    if (setup.mqtt)
        list << linkRow("connections", "trending_up", QStringLiteral("MQTT"), setup.mqttHost,
                        setup.mqttConnected ? Connected : NotConnected, 0, "mqtt_host");
    if (setup.pelotonLogin >= 0)
        list << row("connections", "person", QStringLiteral("Peloton"), QString(),
                    setup.pelotonLogin ? tr("Signed in") : tr("Not signed in"), setup.pelotonLogin ? "ok" : "bad", "");
    if (list.size() == beforeConnections)
        list << row("connections", "sensors", tr("No connections"), QString(), QString(), "wait", "");

    return list;
}

QVariantList CurrentSetup::previousRows(const Snapshot &setup, bool trainers) {
    QVariantList list;
    for (const Device &device : setup.previousDevices) {
        if (device.isTrainer != trainers)
            continue;
        // it has its own row now, whatever it was used as before: a cadence sensor may be the trainer now. A sensor
        // chosen as the trainer has no row until it is found, see rows()
        bool shown = sameDevice(device.name, device.address, setup.trainerName, setup.trainerAddress);
        for (const Sensor &sensor : setup.sensors)
            shown = shown || (!sensor.isTrainer &&
                              sameDevice(device.name, device.address, sensor.name, sensor.address));
        if (shown)
            continue;

        QVariantMap map;
        if (trainers) {
            map = row("trainer", trainerIcon(device.trainerType), trainerRole(device.trainerType), device.name,
                      QString(), "", "");
        } else {
            Sensor sensor;
            sensor.kind = device.sensorKind;
            sensor.name = device.name;
            map = sensorRow(sensor, setup);
        }
        // the month as a word reads the same in every language, 5.10 does not
        const QString format =
            device.lastUsed.year() == setup.today.year()
                //: A date of this year, such as 3 December: the pattern of QLocale::toString() (d day, MMMM month as a word, M month as a number), in the order of the language
                ? tr("d MMMM")
                //: The same with the year
                : tr("d MMMM yyyy");
        const QString date = setup.locale.toString(device.lastUsed, format);
        //: %1: a date, such as 3 December
        map.insert(QStringLiteral("state"), tr("Last used: %1").arg(date));
        map.insert(QStringLiteral("level"), QStringLiteral("old"));
        map.insert(QStringLiteral("key"), QString());
        map.insert(QStringLiteral("id"), device.id());
        map.insert(QStringLiteral("mark"), mark(device.name, device.address, setup));
        list << map;
    }
    return list;
}

QString CurrentSetup::Device::id() const {
    return (isTrainer ? QStringLiteral("trainer") : QString::number(sensorKind)) + QLatin1Char(' ') + address +
           QLatin1Char(' ') + name;
}

bool CurrentSetup::Device::isSame(const Device &other) const {
    if (isTrainer != other.isTrainer || (!isTrainer && sensorKind != other.sensorKind))
        return false;
    return sameDevice(name, address, other.name, other.address);
}

// Two belts or watches of one model may have the same name: then the address tells them apart. But a device may also
// come with a new address each time, and must not get a new row for it: such an address starts with the bits 01
// (0x40 to 0x7F). An address of a maker may start so too: two of those with one name stay one row. The UUID that Apple
// platforms give does not show this: there such a device gets a new row
bool CurrentSetup::sameDevice(const QString &name, const QString &address, const QString &otherName,
                              const QString &otherAddress) {
    const auto mayChange = [](const QString &text) {
        bool ok = false; // false for a UUID, "{…"
        const int first = text.left(2).toInt(&ok, 16);
        return ok && first >> 6 == 1;
    };
    if (!address.isEmpty() && address == otherAddress)
        return true;
    return name == otherName &&
           (address.isEmpty() || otherAddress.isEmpty() || (mayChange(address) && mayChange(otherAddress)));
}

// "HRM · 12:02" next to "HRM · A7:F0". A UUID, "{…-c0ffee001202}", gives its last 4 digits
QString CurrentSetup::mark(const QString &name, const QString &address, const Snapshot &setup) {
    const auto isAnother = [&](const QString &otherName, const QString &otherAddress) {
        return otherName == name && !sameDevice(name, address, otherName, otherAddress);
    };
    bool found = isAnother(setup.trainerName, setup.trainerAddress);
    for (const Sensor &sensor : setup.sensors)
        found = found || isAnother(sensor.name, sensor.address);
    for (const Device &device : setup.previousDevices)
        found = found || isAnother(device.name, device.address);
    if (!found)
        return QString();
    const bool uuid = address.startsWith(QLatin1Char('{'));
    return QString(address).remove(QLatin1Char('}')).right(uuid ? 4 : 5).toUpper();
}

bool CurrentSetup::addDevice(QList<Device> &devices, const Device &device) {
    if (!devices.isEmpty() && devices.first().id() == device.id() &&
        devices.first().trainerType == device.trainerType && devices.first().lastUsed == device.lastUsed)
        return false;
    for (int i = devices.size() - 1; i >= 0; i--) {
        if (devices.at(i).isSame(device))
            devices.removeAt(i);
    }
    devices.prepend(device);
    return true;
}

static QString machineKind(BLUETOOTH_TYPE type) {
    switch (type) {
    case BIKE:
        return QStringLiteral("bike");
    case TREADMILL:
        return QStringLiteral("treadmill");
    case ROWING:
        return QStringLiteral("rower");
    case ELLIPTICAL:
        return QStringLiteral("elliptical");
    default:
        return QString();
    }
}

// A jump rope or a stair climber was the last one: the settings are shown for all the machines
static const char otherMachine[] = "other";

LastMachine::LastMachine(const QString &fileName) : m_fileName(fileName) {
    QFile file(fileName);
    if (file.open(QIODevice::ReadOnly))
        m_last = QString::fromLatin1(file.readAll()).trimmed();
}

void LastMachine::use(BLUETOOTH_TYPE type, CurrentSetup::Link link) {
    // Unknown: a driver that does not tell its connection
    if (type == UNKNOWN || (link != CurrentSetup::Connected && link != CurrentSetup::Unknown))
        return;
    const QString kind = machineKind(type).isEmpty() ? QString::fromLatin1(otherMachine) : machineKind(type);
    if (kind == m_last)
        return;
    m_last = kind;
    QDir().mkpath(QFileInfo(m_fileName).path());
    QSaveFile file(m_fileName);
    if (!file.open(QIODevice::WriteOnly) || file.write(kind.toLatin1()) < 0 || !file.commit())
        qDebug() << "last machine not saved" << m_fileName << file.errorString();
}

QString LastMachine::kind(BLUETOOTH_TYPE inUse, const QList<CurrentSetup::Device> &previous) const {
    if (inUse != UNKNOWN)
        return machineKind(inUse);
    if (!m_last.isEmpty())
        return m_last == QLatin1String(otherMachine) ? QString() : m_last;
    for (const CurrentSetup::Device &device : previous) {
        if (device.isTrainer)
            return machineKind(device.trainerType);
    }
    return QString();
}

QByteArray CurrentSetup::devicesToJson(const QList<Device> &devices) {
    QJsonArray array;
    for (const Device &device : devices) {
        QJsonObject object;
        if (device.isTrainer)
            object.insert(QStringLiteral("trainer"), int(device.trainerType));
        else
            object.insert(QStringLiteral("sensor"), int(device.sensorKind));
        object.insert(QStringLiteral("name"), device.name);
        object.insert(QStringLiteral("address"), device.address);
        object.insert(QStringLiteral("lastUsed"), device.lastUsed.toString(Qt::ISODate));
        array.append(object);
    }
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}

QList<CurrentSetup::Device> CurrentSetup::devicesFromJson(const QByteArray &json) {
    QList<Device> devices;
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &item : array) {
        const QJsonObject object = item.toObject();
        Device device;
        device.isTrainer = object.contains(QStringLiteral("trainer"));
        const int kind = object.value(device.isTrainer ? QStringLiteral("trainer") : QStringLiteral("sensor")).toInt(-1);
        device.name = object.value(QStringLiteral("name")).toString();
        device.address = object.value(QStringLiteral("address")).toString();
        device.lastUsed = QDate::fromString(object.value(QStringLiteral("lastUsed")).toString(), Qt::ISODate);
        // a kind this version does not know: saved by a newer one
        if (kind < 0 || kind > (device.isTrainer ? int(STAIRCLIMBER) : int(EliteSquare)) || device.name.isEmpty() ||
            !device.lastUsed.isValid())
            continue;
        if (device.isTrainer)
            device.trainerType = BLUETOOTH_TYPE(kind);
        else
            device.sensorKind = SensorKind(kind);
        devices.append(device);
    }
    return devices;
}

CurrentSetup::Link CurrentSetup::appLink(const QStringList &then, const QStringList &now,
                                         const QStringList &ownLinks) {
    int before = 0;
    int left = 0;
    for (const QString &address : then) {
        if (ownLinks.contains(address))
            continue;
        before++;
        if (now.contains(address))
            left++;
    }
    if (then.isEmpty() || (before && !left))
        return NotConnected;
    // some of them gone: maybe the app, maybe a watch that another app is connected to
    return before && left == before ? Connected : Unknown;
}

QString CurrentSetup::trainerRole(BLUETOOTH_TYPE type) {
    switch (type) {
    case BIKE:
        return tr("Bike");
    case TREADMILL:
        return tr("Treadmill");
    case ELLIPTICAL:
        return tr("Elliptical");
    case ROWING:
        return tr("Rower");
    case STAIRCLIMBER:
        return tr("Stair Climber");
    case JUMPROPE:
        return tr("Jump Rope");
    default:
        return tr("Trainer");
    }
}

const char *CurrentSetup::trainerIcon(BLUETOOTH_TYPE type) {
    switch (type) {
    case TREADMILL:
        return "directions_run";
    case ROWING:
        return "rowing";
    case ELLIPTICAL:
        return "nordic_walking";
    case STAIRCLIMBER:
        return "directions_walk";
    case JUMPROPE:
        return "fitness_center";
    default:
        return "pedal_bike";
    }
}

QVariantMap CurrentSetup::row(const char *section, const char *icon, const QString &role, const QString &name,
                              const QString &state, const char *level, const char *key) {
    QVariantMap map;
    map.insert(QStringLiteral("section"), QString::fromLatin1(section));
    map.insert(QStringLiteral("icon"), QString::fromLatin1(icon));
    map.insert(QStringLiteral("role"), role);
    map.insert(QStringLiteral("name"), name);
    map.insert(QStringLiteral("state"), state);
    map.insert(QStringLiteral("level"), QString::fromLatin1(level));
    map.insert(QStringLiteral("key"), QString::fromLatin1(key));
    return map;
}

QVariantMap CurrentSetup::linkRow(const char *section, const char *icon, const QString &role, const QString &name,
                                  Link link, int lastValue, const char *key) {
    switch (link) {
    case Connected:
        return row(section, icon, role, name, tr("Connected"), "ok", key);
    case NotConnected:
        return row(section, icon, role, name, tr("Not connected"), "bad", key);
    case Simulated:
        return row(section, icon, role, name, tr("Simulated"), "wait", key);
    case Unknown:
        break;
    }
    return row(section, icon, role, name,
               lastValue > 0 ? tr("Connection unknown, last value %1").arg(lastValue) : tr("Connection unknown"),
               "unknown", key);
}

QVariantMap CurrentSetup::sensorRow(const Sensor &sensor, const Snapshot &setup) {
    const char *icon = "sensors";
    const char *key = "";
    QString role;
    QString name = sensor.name;

    switch (sensor.kind) {
    case HeartRate:
        icon = "favorite";
        role = tr("Heart Rate");
        key = "heart_rate_belt_name";
        break;
    case AntHeart:
        icon = "favorite";
        role = tr("Heart Rate");
        name = QStringLiteral("ANT+");
        key = "ant_heart";
        break;
    case GarminHeart:
        icon = "watch";
        role = tr("Heart Rate");
        name = QStringLiteral("Garmin");
        key = "garmin_companion";
        break;
    case WearHeart:
        icon = "watch";
        role = tr("Heart Rate");
        name = QStringLiteral("Wear OS");
        key = "wear_hr_auto_sleep";
        break;
    case AppleWatchHeart:
        icon = "watch";
        role = tr("Heart Rate");
        name = QStringLiteral("Apple Watch");
        key = "heart_rate_belt_name";
        break;
    case Cadence:
        icon = "restart_alt";
        role = tr("Cadence");
        key = "cadence_sensor_name";
        break;
    case Power:
        icon = "show_chart";
        role = tr("Power");
        key = "power_sensor_name";
        break;
    case Fan:
        role = tr("Fan");
        key = "fitmetria_fanfit_enable";
        break;
    case SmartSpin2k:
        icon = "tune";
        role = QStringLiteral("SmartSpin2k");
        key = "ftms_accessory_name";
        break;
    case EliteRizer:
        icon = "landscape";
        role = QStringLiteral("Elite Rizer");
        key = "elite_rizer_name";
        break;
    case EliteSterzo:
        icon = "tune";
        role = QStringLiteral("Elite Sterzo Smart");
        key = "elite_sterzo_smart_name";
        break;
    case Core:
        role = QStringLiteral("CORE");
        break;
    case Moxy:
        role = QStringLiteral("Moxy");
        break;
    case ZwiftClick:
        icon = "sports_esports";
        role = QStringLiteral("Zwift Click / Play");
        key = "zwift_click";
        break;
    case ZwiftPlay:
        icon = "sports_esports";
        role = QStringLiteral("Zwift Click / Play");
        key = "zwift_play";
        break;
    case SramAxs:
        icon = "sports_esports";
        role = QStringLiteral("SRAM AXS");
        break;
    case ShimanoDi2:
        icon = "sports_esports";
        role = QStringLiteral("Shimano Di2");
        key = "shimano_di2_controller";
        break;
    case CycplusBc2:
        icon = "sports_esports";
        role = QStringLiteral("CYCPLUS BC2");
        key = "cycplus_bc2_controller";
        break;
    case Thinkrider:
        icon = "sports_esports";
        role = QStringLiteral("Thinkrider");
        key = "thinkrider_controller";
        break;
    case EliteSquare:
        icon = "sports_esports";
        role = QStringLiteral("Elite Square");
        key = "zwift_play";
        break;
    }

    // QZ connects the chosen sensors after the trainer, but bluetooth.cpp has no power sensor for the machines
    // other than bikes and treadmills, and Sterzo is for bikes only
    const bool neverConnects =
        setup.trainer &&
        ((sensor.kind == Power && setup.trainerType != BIKE && setup.trainerType != TREADMILL) ||
         (sensor.kind == EliteSterzo && setup.trainerType != BIKE));
    if (!sensor.found && !neverConnects && (!setup.trainer || setup.trainerLink == NotConnected))
        return row("sensors", icon, role, name, tr("Waiting for the trainer"), "wait", key);
    return linkRow("sensors", icon, role, name, sensor.link, sensor.lastValue, key);
}

QVariantMap CurrentSetup::virtualRow(const Snapshot &setup) {
    const char *key = "virtual_device_enabled";
    QString role = tr("Virtual device");
    if (setup.virtualKind == VirtualBike)
        role = tr("Bike");
    else if (setup.virtualKind == VirtualTreadmill)
        role = tr("Treadmill");
    else if (setup.virtualKind == VirtualRower)
        role = tr("Rower");

    if (setup.virtualKind == NoVirtual)
        // the driver creates it after the first connection with the trainer
        return row("virtual", "live_tv", role, QString(),
                   setup.virtualEnabled && (!setup.trainer || setup.trainerLink == NotConnected)
                       ? tr("It starts when a trainer is connected")
                       : tr("Not running"),
                   "wait", key);
    if (setup.virtualKind == UnknownVirtual)
        return row("virtual", "live_tv", role, QString(), tr("Connection unknown"), "unknown", key);
    if (setup.virtualProtocol.isEmpty())
        return row("virtual", "live_tv", role, QString(),
                   setup.dircon.used ? tr("Only over Wi-Fi") : tr("Not running"), "wait", key);

    role += QStringLiteral(" (") + setup.virtualProtocol + QStringLiteral(")");
    if (setup.virtualBluetoothOff)
        return row("virtual", "live_tv", role, setup.virtualName, tr("Bluetooth is off"), "bad", key);
    if (setup.virtualStopped)
        return row("virtual", "live_tv", role, setup.virtualName, tr("Not running"), "bad", key);
    if (setup.virtualLink == Unknown)
        return row("virtual", "live_tv", role, setup.virtualName, tr("Connection unknown"), "unknown", key);
    if (setup.virtualLink == Connected)
        return row("virtual", "live_tv", role, setup.virtualName, tr("App connected over Bluetooth"), "ok", key);
    return row("virtual", "live_tv", role, setup.virtualName, tr("No app connected over Bluetooth"), "wait", key);
}

QVariantMap CurrentSetup::virtualHeartRow(const HeartRoute &heart) {
    const QString state = heart.inData && heart.service
                              ? heart.advertised ? tr("Sent in the trainer data and as a separate service")
                                                 : tr("Sent in the trainer data, the separate service is not advertised")
                          : heart.inData ? tr("Sent only in the trainer data")
                          : heart.service
                              ? heart.advertised ? tr("Sent only as a separate service")
                                                 : tr("Sent only as a separate service, which is not advertised")
                              : tr("Not sent");
    return row("virtual", "favorite", tr("Heart Rate"), QString(), state, "wait", "bike_heartrate_service");
}

QVariantMap CurrentSetup::virtualGarminRow(Garmin garmin) {
    // the settings by the names they have on the settings page
    const QString role = QCoreApplication::translate("settings", "Garmin Bluetooth Sensor");
    const char *key = "garmin_bluetooth_compatibility";
    if (garmin == GarminFootPod)
        return row("virtual", "watch", role, QString(), tr("The watch can use QZ as a foot pod"), "wait", key);
    if (garmin == GarminPowerMeter)
        return row("virtual", "watch", role, QString(), tr("The watch can use QZ as a power meter"), "wait", key);
    if (garmin == GarminNeedsPowerSensor)
        return row("virtual", "watch", role, QString(),
                   tr("The watch cannot use it: turn on %1")
                       .arg(QCoreApplication::translate("settings", "Bike Power Sensor")),
                   "bad", "bike_power_sensor");
    return row("virtual", "watch", role, QString(), tr("Not used by this virtual device"), "bad", key);
}

QVariantMap CurrentSetup::serverRow(const char *icon, const QString &role, const Server &server, const char *key) {
    // one app may open several connections: with more than one, their number is all that is known
    if (server.clients > 1)
        return row("connections", icon, role, server.name, tr("App connections: %1").arg(server.clients), "ok", key);
    if (server.clients == 1)
        return row("connections", icon, role, server.name, tr("App connected"), "ok", key);
    if (server.listening)
        return row("connections", icon, role, server.name, tr("No app connected"), "wait", key);
    return row("connections", icon, role, QString(), tr("Not running"), "bad", key);
}
