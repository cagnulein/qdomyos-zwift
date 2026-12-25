#include "currentsetup.h"
#include <QCoreApplication>

QVariantList CurrentSetup::rows(const Snapshot &setup) {
    QVariantList list;

    if (setup.trainer) {
        const char *icon = setup.trainerType == TREADMILL      ? "directions_run"
                           : setup.trainerType == ROWING       ? "rowing"
                           : setup.trainerType == ELLIPTICAL   ? "nordic_walking"
                           : setup.trainerType == STAIRCLIMBER ? "directions_walk"
                           : setup.trainerType == JUMPROPE     ? "fitness_center"
                                                               : "pedal_bike";
        list << linkRow("trainer", icon, trainerRole(setup.trainerType), setup.trainerName, setup.trainerLink, 0,
                        "filter_device");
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

    const int beforeSensors = list.size();
    for (const Sensor &sensor : setup.sensors) {
        if (!sensor.isTrainer)
            list << sensorRow(sensor, setup);
    }
    if (list.size() == beforeSensors)
        list << row("sensors", "favorite", tr("No sensors"), QString(), QString(), "wait", "");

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
