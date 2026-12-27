#include "deviceregistry.h"

#include "devices/dyacomodels.h"
#include "devices/fitshowrower/fitshowrower.h"
#include "devices/m3ibike/m3ibike.h"
#include "devices/sportsplusbike/sportsplusbike.h"
#include "devices/stagesbike/stagesbike.h"
#include "devices/trxappgateusbtreadmill/trxappgateusbtreadmill.h"
#include "devices/yesoulbike/yesoulbike.h"
#include "qzsettings.h"

#include <QRegularExpression>
#include <QStringList>

// RUN 7 and RUN 71 are observed BLE names. Preserve the existing two-digit
// model matching and accept the exact single-digit RUN 7, with an optional space.
bool DeviceRegistry::isKettlerRunBleName(const QString &advertisedName) {
    QString name = advertisedName;
    if ((name.size() == 5 || name.size() == 6) && name.at(3) == QLatin1Char(' '))
        name.remove(3, 1);
    return name.compare(QStringLiteral("RUN7"), Qt::CaseInsensitive) == 0 ||
           (name.size() == 5 && name.startsWith(QStringLiteral("RUN"), Qt::CaseInsensitive) && name.at(3).isDigit() &&
            name.at(4).isDigit());
}

bool DeviceRegistry::toorxBike(const QSettings &settings, bool toorx_ftms) {
    return (settings.value(QZSettings::toorx_bike, QZSettings::default_toorx_bike).toBool() ||
            settings.value(QZSettings::jll_IC400_bike, QZSettings::default_jll_IC400_bike).toBool() ||
            settings.value(QZSettings::fytter_ri08_bike, QZSettings::default_fytter_ri08_bike).toBool() ||
            settings.value(QZSettings::asviva_bike, QZSettings::default_asviva_bike).toBool() ||
            settings.value(QZSettings::enerfit_SPX_9500, QZSettings::default_enerfit_SPX_9500).toBool() ||
            settings.value(QZSettings::toorx_srx_3500, QZSettings::default_toorx_srx_3500).toBool() ||
            settings.value(QZSettings::hop_sport_hs_090h_bike, QZSettings::default_hop_sport_hs_090h_bike).toBool() ||
            settings.value(QZSettings::toorx_bike_srx_500, QZSettings::default_toorx_bike_srx_500).toBool() ||
            settings.value(QZSettings::hertz_xr_770, QZSettings::default_hertz_xr_770).toBool() ||
            settings.value(QZSettings::taurua_ic90, QZSettings::default_taurua_ic90).toBool()) &&
           !toorx_ftms;
}

static bool startsWithAny(const QString &name, const QStringList &prefixes) {
    for (const QString &prefix : prefixes) {
        if (name.startsWith(prefix, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

// The dash after the model is part of the prefix: Merach-MR636D- is another model.
bool DeviceRegistry::isMerachFitShowBike(const QString &advertisedName) {
    static const QStringList prefixes = {
        QStringLiteral("Merach MR-667-"), QStringLiteral("Merach-MR636-"), QStringLiteral("Merach-Swan-"),
        QStringLiteral("MR-S30.1-"),      QStringLiteral("MR-S30.2-"),     QStringLiteral("MR-S700.1-"),
        QStringLiteral("Nilox-XB1-"),     QStringLiteral("JY-XS30-")};
    return startsWithAny(advertisedName, prefixes);
}

bool DeviceRegistry::isMerachFitShowRower(const QString &advertisedName) {
    static const QStringList prefixes = {QStringLiteral("Merach-Q1-"), QStringLiteral("MR-R280-"),
                                         QStringLiteral("MR-R60N.1-"), QStringLiteral("MR-RS3.2-"),
                                         QStringLiteral("MR-RS3N.1-"), QStringLiteral("Nilox-XR1-"),
                                         QStringLiteral("JY-XR5-")};
    return startsWithAny(advertisedName, prefixes);
}

bool DeviceRegistry::isMerachFitShowTreadmill(const QString &advertisedName) {
    static const QStringList prefixes = {QStringLiteral("MR-T12.2-"),  QStringLiteral("MR-T12.3-"),
                                         QStringLiteral("Merach-X1-"), QStringLiteral("Nilox-XN1-"),
                                         QStringLiteral("Nilox-XN2-"), QStringLiteral("Nilox-XN3-"),
                                         QStringLiteral("JY-XT5-"),    QStringLiteral("JY-XT55-")};
    return startsWithAny(advertisedName, prefixes);
}

static QString advertisedName(const QBluetoothDeviceInfo &device) {
#ifdef Q_OS_ANDROID
    // as in bluetooth::deviceDiscovered(): yesoul bikes on Android 13 advertise no name, only their manufacturer data
    if (device.name().isEmpty()) {
        for (quint16 id : device.manufacturerIds()) {
            if (id == yesoulbike::manufacturerDataId &&
                device.manufacturerData(id).startsWith(
                    QByteArray((const char *)yesoulbike::manufacturerData, yesoulbike::manufacturerDataSize)))
                return QString(yesoulbike::bluetoothName);
        }
    }
#endif
    return device.name();
}

DeviceRegistry::Context::Context(const QBluetoothDeviceInfo &device)
    : info(device), name(advertisedName(device)), upperName(name.toUpper()) {
    // Settings, read as bluetooth::deviceDiscovered() reads them.
    ftmsAccessoryName =
        settings.value(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name).toString();
    toorx_ftms = settings.value(QZSettings::toorx_ftms, QZSettings::default_toorx_ftms).toBool();
    toorx_ftms_treadmill =
        settings.value(QZSettings::toorx_ftms_treadmill, QZSettings::default_toorx_ftms_treadmill).toBool();
    flow_fitness_runner_dtm2000i =
        settings.value(QZSettings::flow_fitness_runner_dtm2000i, QZSettings::default_flow_fitness_runner_dtm2000i)
            .toBool();
    toorx_bike = toorxBike(settings, toorx_ftms);
    snode_bike = settings.value(QZSettings::snode_bike, QZSettings::default_snode_bike).toBool();
    fitplus_bike = settings.value(QZSettings::fitplus_bike, QZSettings::default_fitplus_bike).toBool() ||
                   settings.value(QZSettings::virtufit_etappe, QZSettings::default_virtufit_etappe).toBool();
    fitshow_rower = settings.value(QZSettings::fitshow_rower, QZSettings::default_fitshow_rower).toBool();
    bh_spada_2 = settings.value(QZSettings::bh_spada_2, QZSettings::default_bh_spada_2).toBool();
    csc_as_bike =
        settings.value(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike).toBool();
    csc_as_treadmill =
        settings.value(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill)
            .toBool();
    power_as_bike = settings.value(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike).toBool();
    power_as_treadmill =
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();
    cscName = settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString();
    speedSensorName =
        settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    speed_sensor_as_bike =
        settings.value(QZSettings::speed_sensor_as_bike, QZSettings::default_speed_sensor_as_bike).toBool() &&
        !speedSensorName.isEmpty() && !speedSensorName.startsWith(QStringLiteral("Disabled"));
    hammerRacerS = settings.value(QZSettings::hammer_racer_s, QZSettings::default_hammer_racer_s).toBool();
    flywheel_life_fitness_ic8 =
        settings.value(QZSettings::flywheel_life_fitness_ic8, QZSettings::default_flywheel_life_fitness_ic8).toBool();
    life_fitness_ic5 = settings.value(QZSettings::life_fitness_ic5, QZSettings::default_life_fitness_ic5).toBool();
    technogym_bike = settings.value(QZSettings::technogym_bike, QZSettings::default_technogym_bike).toBool();
    powerSensorName = settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString();
    pafers_treadmill = settings.value(QZSettings::pafers_treadmill, QZSettings::default_pafers_treadmill).toBool();
    pafers_rower = settings.value(QZSettings::pafers_rower, QZSettings::default_pafers_rower).toBool();
    pafers_treadmill_bh_iboxster_plus =
        settings
            .value(QZSettings::pafers_treadmill_bh_iboxster_plus, QZSettings::default_pafers_treadmill_bh_iboxster_plus)
            .toBool();
    gem_module_inclination =
        settings.value(QZSettings::gem_module_inclination, QZSettings::default_gem_module_inclination).toBool();
    iconcept_elliptical =
        settings.value(QZSettings::iconcept_elliptical, QZSettings::default_iconcept_elliptical).toBool();
    horizon_treadmill_force_ftms =
        settings.value(QZSettings::horizon_treadmill_force_ftms, QZSettings::default_horizon_treadmill_force_ftms)
            .toBool();
    sole_inclination =
        settings.value(QZSettings::sole_treadmill_inclination, QZSettings::default_sole_treadmill_inclination).toBool();
    ftms_rower = settings.value(QZSettings::ftms_rower, QZSettings::default_ftms_rower).toString();
    ftms_bike = settings.value(QZSettings::ftms_bike, QZSettings::default_ftms_bike).toString();
    ftms_treadmill = settings.value(QZSettings::ftms_treadmill, QZSettings::default_ftms_treadmill).toString();
    ftms_elliptical = settings.value(QZSettings::ftms_elliptical, QZSettings::default_ftms_elliptical).toString();
    saris_trainer = settings.value(QZSettings::saris_trainer, QZSettings::default_saris_trainer).toBool();
    iconsole_elliptical =
        settings.value(QZSettings::iconsole_elliptical, QZSettings::default_iconsole_elliptical).toBool();
    iconsole_rower = settings.value(QZSettings::iconsole_rower, QZSettings::default_iconsole_rower).toBool();
    trx_route_key = settings.value(QZSettings::trx_route_key, QZSettings::default_trx_route_key).toBool();
    technogym_myrun_treadmill_experimental =
        settings
            .value(QZSettings::technogym_myrun_treadmill_experimental,
                   QZSettings::default_technogym_myrun_treadmill_experimental)
            .toBool();

    // Flags the chain derives from the name, computed as in its loop.
    isNumericRacerS = name.length() == 12 && upperName.endsWith(QStringLiteral(" RACER S"));
    for (int i = 0; isNumericRacerS && i < 4; ++i) {
        if (!name.at(i).isDigit())
            isNumericRacerS = false;
    }
    isConfiguredFtmsRowerDevice =
        !ftms_rower.contains(QZSettings::default_ftms_rower) && !name.compare(ftms_rower, Qt::CaseInsensitive);
    isIonFitnessBike = QRegularExpression(QStringLiteral("^FI\\d+\\s+ION$"), QRegularExpression::CaseInsensitiveOption)
                           .match(name)
                           .hasMatch();
    isRI009R = upperName.contains(QStringLiteral("RI009R"));
    isTrxAppGateUsbBikeTC =
        !(name.compare(QStringLiteral("TC174"), Qt::CaseInsensitive) == 0 &&
          settings.value(QZSettings::dkn_h2o_ar_tc174, QZSettings::default_dkn_h2o_ar_tc174).toBool()) &&
        upperName.startsWith(QStringLiteral("TC")) && name.length() == 5;
    for (int idx = 2; isTrxAppGateUsbBikeTC && idx < name.length(); ++idx) {
        if (!name.at(idx).isDigit())
            isTrxAppGateUsbBikeTC = false;
    }
    isDrumFit = upperName.endsWith(QStringLiteral("DRUMFIT"));
    if (isDrumFit) {
        const int drumFitPrefixLength = name.length() - QStringLiteral("DRUMFIT").length();
        isDrumFit = drumFitPrefixLength > 0;
        for (int idx = 0; isDrumFit && idx < drumFitPrefixLength; ++idx) {
            if (!name.at(idx).isDigit())
                isDrumFit = false;
        }
    }
}

bool DeviceRegistry::Context::hasService(const QBluetoothUuid &service) const {
    return info.serviceUuids().contains(service);
}

const DeviceRegistry::Entry *DeviceRegistry::match(const QBluetoothDeviceInfo &device) {
    const Context context(device);
    for (const Entry &entry : entries()) {
        if (entry.matches(context))
            return entry.id.isEmpty() ? nullptr : &entry;
    }
    return nullptr;
}

const std::vector<DeviceRegistry::Entry> &DeviceRegistry::entries() {
    // One entry for each branch of the device chain in bluetooth::deviceDiscovered(), in its order; a driver the
    // chain reaches from two branches has two entries.
    static const std::vector<Entry> registry = {
        // Explicit speed-as-bike selection bypasses automatic detection, even for non-matching devices.
        {QStringLiteral("cscbike"), BIKE, [](const Context &c) {
             return c.speed_sensor_as_bike && c.info.name().startsWith(c.speedSensorName);
         }},
        {QString(), UNKNOWN, [](const Context &c) {
             return c.speed_sensor_as_bike;
         }},
        {QStringLiteral("trxappgateusbrower"), ROWING, [](const Context &c) {
             return c.name.compare(QStringLiteral("TC174"), Qt::CaseInsensitive) == 0 &&
                    c.settings.value(QZSettings::dkn_h2o_ar_tc174, QZSettings::default_dkn_h2o_ar_tc174).toBool() &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike) &&
                    c.ftms_rower.contains(QZSettings::default_ftms_rower) &&
                    !c.hasService(QBluetoothUuid((quint16)0x1826));
         }},
        {QStringLiteral("m3ibike"), BIKE, [](const Context &c) {
             return c.name.startsWith(QStringLiteral("M3")) && m3ibike::isCorrectUnit(c.info);
         }},
        // another M3 unit: the chain stops here and connects nothing
        {QString(), UNKNOWN, [](const Context &c) {
             return c.name.startsWith(QStringLiteral("M3"));
         }},
        {QStringLiteral("cscbike"), BIKE, [](const Context &c) {
             return ((c.csc_as_bike && c.name.startsWith(c.cscName)) ||
                     c.upperName.startsWith(QStringLiteral("JOROTO-BK-")) ||
                     (c.upperName.startsWith(QStringLiteral("BGYM")) && c.name.length() == 8));
         }},
        {QStringLiteral("stagesbike"), BIKE, [](const Context &c) {
             return c.power_as_bike && c.name.startsWith(c.powerSensorName);
         }},
        {QStringLiteral("strydrunpowersensor"), TREADMILL, [](const Context &c) {
             return (((c.power_as_treadmill && c.name.startsWith(c.powerSensorName))) ||
                     ((c.csc_as_treadmill && c.name.startsWith(c.cscName))) ||
                     (c.upperName.startsWith(QStringLiteral("TREADMILL")) &&
                      (c.hasService(QBluetoothUuid((quint16)0x1814)))) ||
                     (c.upperName.startsWith(QStringLiteral("S10")) && c.hasService(QBluetoothUuid((quint16)0x1814))) ||
                     (c.upperName.startsWith(QStringLiteral("NOHRD SPRINTBOK"))) ||
                     c.upperName.startsWith(QStringLiteral("ZWIFT RUNPOD")));
         }},
        {QStringLiteral("domyosrower"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("DOMYOS-ROW")) ||
                     c.upperName.startsWith(QStringLiteral("DOMYOS-WR"))) &&
                    !c.name.startsWith(QStringLiteral("DomyosBridge")) &&
                    c.ftms_rower.contains(QZSettings::default_ftms_rower);
         }},
        {QStringLiteral("domyosbike"), BIKE, [](const Context &c) {
             return ((c.name.startsWith(QStringLiteral("Domyos-Bike"), Qt::CaseInsensitive) ||
                      c.name.startsWith(QStringLiteral("Domyos-EB"), Qt::CaseInsensitive)) &&
                     (!c.hasService(QBluetoothUuid((quint16)0x1826)) ||
                      c.settings.value(QZSettings::domyosbike_notfmts, QZSettings::default_domyosbike_notfmts)
                          .toBool())) &&
                    !c.name.startsWith(QStringLiteral("DomyosBridge")) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("trxappgateusbrower"), ROWING, [](const Context &c) {
             return (((c.upperName.startsWith(QStringLiteral("MRK-R11S-")) ||
                       c.upperName.startsWith(QStringLiteral("I-CONSOLE+"))) &&
                      c.iconsole_rower)) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("trxappgateusbelliptical"), ELLIPTICAL, [](const Context &c) {
             return ((c.upperName.startsWith(QStringLiteral("FAL-SPORTS")) && !c.toorx_bike) ||
                     ((c.upperName.startsWith(QStringLiteral("I-CONSOLE+")) ||
                       c.upperName.startsWith(QStringLiteral("ICONSOLE+")) ||
                       c.upperName.startsWith(QStringLiteral("TOORX"))) &&
                      c.iconsole_elliptical)) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike) &&
                    c.ftms_elliptical.contains(QZSettings::default_ftms_elliptical);
         }},
        {QStringLiteral("domyoselliptical"), ELLIPTICAL, [](const Context &c) {
             return c.name.startsWith(QStringLiteral("Domyos-EL"), Qt::CaseInsensitive) &&
                    !c.settings.value(QZSettings::domyos_elliptical_fmts, QZSettings::default_domyos_elliptical_fmts)
                        .toBool() &&
                    !c.name.startsWith(QStringLiteral("DomyosBridge"));
         }},
        {QStringLiteral("ypooelliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("YPOO-U3-")) ||
                     c.upperName.startsWith(QStringLiteral("SCH_590E")) ||
                     c.name.compare(QStringLiteral("SCH_490"), Qt::CaseInsensitive) == 0 ||
                     c.name.compare(QStringLiteral("SCH_490U"), Qt::CaseInsensitive) == 0 ||
                     c.name.compare(QStringLiteral("QMSE"), Qt::CaseInsensitive) == 0 ||
                     c.upperName.startsWith(QStringLiteral("SCH411/510E")) ||
                     (c.upperName.startsWith(QStringLiteral("KETTLER ")) &&
                      !c.upperName.startsWith(QStringLiteral("KETTLER TREADMILL"))) ||
                     c.upperName.startsWith(QStringLiteral("MRK-E")) ||
                     c.upperName.startsWith(QStringLiteral("FEIER-EM-")) ||
                     c.upperName.startsWith(QStringLiteral("YOSUDA-EM")) ||
                     c.upperName.startsWith(QStringLiteral("NICEDAY-EM")) ||
                     c.upperName.startsWith(QStringLiteral("UPGO-EM")) ||
                     c.upperName.startsWith(QStringLiteral("YSD-EM")) ||
                     c.upperName.startsWith(QStringLiteral("ND-EM")) ||
                     c.upperName.startsWith(QStringLiteral("FED_EM")) ||
                     c.upperName.startsWith(QStringLiteral("FED-TYJ-EV")) ||
                     c.upperName.startsWith(QStringLiteral("MX-AS ")) ||
                     (c.name.startsWith(QStringLiteral("Domyos-EL"), Qt::CaseInsensitive) &&
                      c.settings.value(QZSettings::domyos_elliptical_fmts, QZSettings::default_domyos_elliptical_fmts)
                          .toBool()) ||
                     (c.upperName.startsWith("SF-") && c.name.midRef(3).toInt() > 0) ||
                     c.upperName.startsWith(QStringLiteral("MYELLIPTICAL ")) ||
                     c.upperName.startsWith(QStringLiteral("CARDIOPOWER EEGO")) ||
                     (c.upperName.startsWith(QStringLiteral("TRUE ELLIPTICAL ")) &&
                      c.name.length() > QStringLiteral("TRUE ELLIPTICAL ").length() &&
                      QRegularExpression(QStringLiteral("TRUE ELLIPTICAL \\d{3,}$")).match(c.upperName).hasMatch()) ||
                     c.upperName.startsWith(QStringLiteral("JFEPANDES7.1 ")) ||
                     (c.upperName.startsWith(QStringLiteral("E35")) && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith(QStringLiteral("E25")) && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     isDyacoModelName(c.name, dyacoFtmsEllipticals()) ||
                     (c.name.startsWith(QStringLiteral("FS-")) && !c.fitshow_rower &&
                      (c.iconsole_elliptical ||
                       c.settings.value(QZSettings::gymstick_gx6_0_elliptical, QZSettings::default_gymstick_gx6_0_elliptical)
                           .toBool())) ||
                     !c.name.compare(c.ftms_elliptical, Qt::CaseInsensitive)) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("nautiluselliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("NAUTILUS E")) ||
                     c.upperName.startsWith(QStringLiteral("NAUTILUS M")) ||
                     c.upperName.startsWith(QStringLiteral("NAUTILUS 616")));
         }},
        {QStringLiteral("nautilusbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("NAUTILUS B")));
         }},
        {QStringLiteral("proformelliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("I_FS")));
         }},
        {QStringLiteral("nordictrackelliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("I_EL")));
         }},
        {QStringLiteral("proformellipticaltrainer"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("I_VE")));
         }},
        {QStringLiteral("proformrower"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("I_RW")));
         }},
        {QStringLiteral("bhfitnesselliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("B01_"))) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("soleelliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("XE88")) || c.upperName.startsWith(QStringLiteral("E95S")) ||
                     (c.upperName.startsWith(QStringLiteral("E25")) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith(QStringLiteral("E35")) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     c.upperName.startsWith(QStringLiteral("E55")) || c.upperName.startsWith(QStringLiteral("E95")) ||
                     c.upperName.startsWith(QStringLiteral("E98")) || c.upperName.startsWith(QStringLiteral("XG400")) ||
                     c.upperName.startsWith(QStringLiteral("E98S")) ||
                     (QStringList({QStringLiteral("FE500NEW"), QStringLiteral("FE600"), QStringLiteral("FE666"),
                                   QStringLiteral("FE668"), QStringLiteral("XE395"),
                                   QStringLiteral("XE895 ELLIPTICAL TRAINER"), QStringLiteral("JB950"),
                                   QStringLiteral("FS5.3E"), QStringLiteral("FS5.8E")})
                          .contains(c.name, Qt::CaseInsensitive) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826)))) &&
                    c.ftms_elliptical.contains(QZSettings::default_ftms_elliptical);
         }},
        {QStringLiteral("domyostreadmill"), TREADMILL, [](const Context &c) {
             return c.name.startsWith(QStringLiteral("Domyos")) && !c.name.startsWith(QStringLiteral("DomyosBr")) &&
                    !c.upperName.startsWith(QStringLiteral("DOMYOS-BIKE-")) &&
                    !c.upperName.startsWith(QStringLiteral("DOMYOS-EB")) &&
                    !c.upperName.startsWith(QStringLiteral("DOMYOS-WR")) &&
                    !c.upperName.startsWith(QStringLiteral("DOMYOS-BIKING-")) &&
                    c.name.compare(c.ftms_treadmill, Qt::CaseInsensitive) &&
                    (!c.hasService(QBluetoothUuid((quint16)0x1826)) ||
                     c.settings.value(QZSettings::domyostreadmill_notfmts, QZSettings::default_domyostreadmill_notfmts)
                         .toBool());
         }},
        {QStringLiteral("kingsmithr2treadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("KS-ST-K12PRO")) ||
                     c.upperName.startsWith(QStringLiteral("KS-R1AC")) ||
                     c.upperName.startsWith(QStringLiteral("KS-HC-R1AA")) ||
                     c.upperName.startsWith(QStringLiteral("KS-HC-R1AC")) ||
                     c.upperName.startsWith(QStringLiteral("KS-X21")) ||
                     c.upperName.startsWith(QStringLiteral("KS-HDSC-X21C")) ||
                     c.upperName.startsWith(QStringLiteral("KS-HDSY-X21C")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NACH-X21C")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NGCH-X21C")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NACH-MXG")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NGCH-G1C")));
         }},
        {QStringLiteral("kingsmithr1protreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("R1 PRO")) ||
                     c.upperName.startsWith(QStringLiteral("KINGSMITH")) ||
                     (c.upperName.startsWith(QStringLiteral("DYNAMAX")) &&
                      c.ftms_treadmill.contains(QZSettings::default_ftms_treadmill) &&
                      c.name.compare(c.ftms_bike, Qt::CaseInsensitive)) ||
                     c.upperName.startsWith(QStringLiteral("WALKINGPAD")) ||
                     c.upperName.startsWith(QStringLiteral("KS-ST-A1P")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SC-BLR2C")) ||
                     !c.upperName.compare(QStringLiteral("RE")) || c.upperName.startsWith(QStringLiteral("KS-H")) ||
                     c.upperName.startsWith(QStringLiteral("KS-F0")) ||
                     c.upperName.startsWith(QStringLiteral("KS-BLC")) ||
                     c.upperName.startsWith(QStringLiteral("KS-F1")) ||
                     c.upperName.startsWith(QStringLiteral("KS-RS")) ||
                     c.upperName.startsWith(QStringLiteral("KS-R1S")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SC-R1SA")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SC-R1SC")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SC-BR2G")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SCST-BR1A")) ||
                     c.upperName.startsWith(QStringLiteral("KS-B12P")) ||
                     c.upperName.startsWith(QStringLiteral("KS-STMK-BK12PF")) ||
                     c.upperName.startsWith(QStringLiteral("KS-STMK-BKPF")) ||
                     c.upperName.startsWith(QStringLiteral("KS-BDC2")) ||
                     c.upperName.startsWith(QStringLiteral("KS-ZY-K15P")) ||
                     !c.upperName.compare(QStringLiteral("KS-S1")) ||
                     c.upperName.startsWith(QStringLiteral("KS-BLR"))) &&
                    !(c.upperName.startsWith(QStringLiteral("KS-HD-Z1D"))) &&
                    !(c.upperName.startsWith(QStringLiteral("KS-HD-")) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826))) &&
                    !c.upperName.startsWith(QStringLiteral("KS-HT-")) &&
                    !c.upperName.startsWith(QStringLiteral("KS-H1")) &&
                    c.name.compare(c.ftms_treadmill, Qt::CaseInsensitive);
         }},
        {QStringLiteral("shuaa5treadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("ZW-"))) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("truetreadmill"), TREADMILL, [](const Context &c) {
             return ((c.upperName.startsWith(QStringLiteral("TRUE")) &&
                      !(c.upperName.startsWith(QStringLiteral("TRUE TREADMILL ")) &&
                        c.name.length() > QStringLiteral("TRUE TREADMILL ").length() &&
                        QRegularExpression(QStringLiteral("TRUE TREADMILL \\d{3,}$")).match(c.upperName).hasMatch()) &&
                      !(c.upperName.startsWith(QStringLiteral("TRUE ELLIPTICAL ")) &&
                        c.name.length() > QStringLiteral("TRUE ELLIPTICAL ").length() &&
                        QRegularExpression(QStringLiteral("TRUE ELLIPTICAL \\d{3,}$")).match(c.upperName).hasMatch()) &&
                      !(c.upperName.startsWith(QStringLiteral("TRUE 1000")))) ||
                     c.upperName.startsWith(QStringLiteral("ASSAULT TREADMILL ")) ||
                     (c.upperName.startsWith(QStringLiteral("WDWAY")) && c.name.length() == 8) ||
                     (c.upperName.startsWith(QStringLiteral("TREADMILL")) &&
                      !(c.flow_fitness_runner_dtm2000i && trxappgateusbtreadmill::isFlowFitnessDeviceName(c.name)) &&
                      !c.gem_module_inclination && !c.hasService(QBluetoothUuid((quint16)0x1814)) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826)))) &&
                    c.ftms_treadmill.contains(QZSettings::default_ftms_treadmill);
         }},
        {QStringLiteral("solef80treadmill"), TREADMILL, [](const Context &c) {
             return ((c.upperName.startsWith(QStringLiteral("F80")) && c.sole_inclination) ||
                     (c.upperName.startsWith(QStringLiteral("F89")) && c.sole_inclination) ||
                     c.upperName.startsWith(QStringLiteral("F65")) ||
                     (c.upperName.startsWith(QStringLiteral("TT8")) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     c.upperName.startsWith(QStringLiteral("F63")) ||
                     (c.upperName.startsWith(QStringLiteral("ST90")) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     c.upperName.startsWith(QStringLiteral("TRX7.5")) ||
                     (c.upperName.startsWith(QStringLiteral("S77")) && c.sole_inclination) ||
                     (c.upperName.startsWith(QStringLiteral("F85")) && c.sole_inclination) ||
                     (QStringList({QStringLiteral("SPIRIT BT"), QStringLiteral("XTERRA BT"), QStringLiteral("SOLE BT"),
                                   QStringLiteral("FUEL BT"), QStringLiteral("TR3.0"), QStringLiteral("TR6.45"),
                                   QStringLiteral("TR6.65"), QStringLiteral("CT900"), QStringLiteral("F950L-PRO"),
                                   QStringLiteral("FT500"), QStringLiteral("FT520"), QStringLiteral("T3")})
                          .contains(c.name, Qt::CaseInsensitive) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826)))) &&
                    c.ftms_treadmill.contains(QZSettings::default_ftms_treadmill);
         }},
        {QStringLiteral("speraxtreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("SPERAX_RM01")) ||
                     c.upperName.startsWith(QStringLiteral("SPERAX_RM-02")));
         }},
        {QStringLiteral("lifefitnesstreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("LF")) && (c.name.length() == 18 || c.name.length() == 15));
         }},
        {QStringLiteral("wahookickruntreadmill"), TREADMILL, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("KICKR RUN"));
         }},
        {QStringLiteral("ypootreadmill"), TREADMILL, [](const Context &c) {
             return (c.name.startsWith(QStringLiteral("YPTM-U"), Qt::CaseInsensitive) ||
                     c.name.startsWith(QStringLiteral("YP-M1552-"), Qt::CaseInsensitive));
         }},
        {QStringLiteral("kettlerrun7treadmill"), TREADMILL, [](const Context &c) {
             return isKettlerRunBleName(c.name);
         }},
        {QStringLiteral("horizontreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("HORIZON")) ||
                     c.upperName.startsWith(QStringLiteral("YPTM-")) ||
                     c.upperName.startsWith(QStringLiteral("HZ_T101-")) ||
                     c.upperName.startsWith(QStringLiteral("HZ_7.0AT-")) ||
                     c.upperName.startsWith(QStringLiteral("AFG SPORT")) ||
                     c.upperName.startsWith(QStringLiteral("WLT2541")) ||
                     (c.upperName.startsWith(QStringLiteral("TREADMILL")) &&
                      (c.gem_module_inclination || c.hasService(QBluetoothUuid((quint16)0x1826)))) ||
                     c.upperName.startsWith(QStringLiteral("T318_")) ||
                     (c.upperName.startsWith(QStringLiteral("DK")) && c.name.length() >= 11 && !c.toorx_bike) ||
                     c.upperName.startsWith(QStringLiteral("T218_")) ||
                     c.upperName.startsWith(QStringLiteral("TRX3500")) ||
                     c.upperName.startsWith(QStringLiteral("JFTMPARAGON")) ||
                     c.upperName.startsWith(QStringLiteral("PARAGON X")) ||
                     c.upperName.startsWith(QStringLiteral("MX-TM ")) ||
                     c.upperName.startsWith(QStringLiteral("JFTM")) ||
                     c.upperName.startsWith(QStringLiteral("CT800")) ||
                     c.upperName.startsWith(QStringLiteral("TRX4500")) ||
                     c.upperName.startsWith(QStringLiteral("MATRIXTF50")) ||
                     c.upperName.startsWith(QStringLiteral("T01_")) ||
                     c.upperName.startsWith(QStringLiteral("YOSUDA-TM")) ||
                     c.upperName.startsWith(QStringLiteral("FEIER-TM")) ||
                     c.upperName.startsWith(QStringLiteral("YSD-TM")) ||
                     c.upperName.startsWith(QStringLiteral("ND-TM")) ||
                     c.upperName.startsWith(QStringLiteral("FED_TM")) ||
                     c.upperName.startsWith(QStringLiteral("FED_TREADMILL")) ||
                     (c.name.startsWith(QStringLiteral("SW")) && c.name.length() == 14 && !c.name.contains('(') &&
                      !c.name.contains(')') && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith(QStringLiteral("TF-")) && c.horizon_treadmill_force_ftms) ||
                     ((c.upperName.startsWith(QStringLiteral("TOORX")) ||
                       (c.upperName.startsWith(QStringLiteral("I-CONSOLE+")))) &&
                      !c.toorx_ftms && c.toorx_ftms_treadmill) ||
                     !c.name.compare(c.ftms_treadmill, Qt::CaseInsensitive) ||
                     (c.upperName.startsWith(QStringLiteral("DOMYOS-TC")) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826)) &&
                      !c.settings.value(QZSettings::domyostreadmill_notfmts, QZSettings::default_domyostreadmill_notfmts)
                          .toBool()) ||
                     c.upperName.startsWith(QStringLiteral("XT685")) ||
                     c.upperName.startsWith(QStringLiteral("XT285")) ||
                     c.upperName.startsWith(QStringLiteral("FITNESS")) ||
                     c.name.compare(QStringLiteral("FIT3000"), Qt::CaseInsensitive) == 0 ||
                     c.name.compare(QStringLiteral("Tread-SE"), Qt::CaseInsensitive) == 0 ||
                     c.upperName.startsWith(QStringLiteral("WELLFIT TM")) ||
                     c.upperName.startsWith(QStringLiteral("XTERRA TR")) ||
                     c.upperName.startsWith(QStringLiteral("T118_")) ||
                     c.upperName.startsWith(QStringLiteral("TM4500")) ||
                     c.upperName.startsWith(QStringLiteral("TM6500")) ||
                     c.upperName.startsWith(QStringLiteral("TM55-")) ||
                     c.upperName.startsWith(QStringLiteral("RUNN ")) ||
                     c.upperName.startsWith(QStringLiteral("YS_T")) ||
                     c.upperName.startsWith(QStringLiteral("YS_W2")) ||
                     c.upperName.startsWith(QStringLiteral("YS_KT30")) ||
                     c.upperName.startsWith(QStringLiteral("YS_SW10")) ||
                     c.upperName.startsWith(QStringLiteral("OF_SNIPE_")) ||
                     c.upperName.startsWith(QStringLiteral("SPERAX_F1")) ||
                     c.upperName.startsWith(QStringLiteral("YPOO-MINI PRO-")) ||
                     c.upperName == QStringLiteral("R-Q004") || c.upperName.startsWith(QStringLiteral("BFX_T")) ||
                     (c.upperName.startsWith("3G PRO ")) || (c.upperName.startsWith("3G ELITE ")) ||
                     c.upperName.startsWith(QStringLiteral("TF04-S001-")) ||
                     (c.upperName.startsWith(QStringLiteral("TRUE TREADMILL ")) &&
                      c.name.length() > QStringLiteral("TRUE TREADMILL ").length() &&
                      QRegularExpression(QStringLiteral("TRUE TREADMILL \\d{3,}$")).match(c.upperName).hasMatch()) ||
                     (c.upperName.startsWith(QStringLiteral("FIT-")) &&
                      !c.upperName.startsWith(QStringLiteral("FIT-BK-")) &&
                      !c.upperName.startsWith(QStringLiteral("FIT-RW-"))) ||
                     c.upperName.startsWith(QStringLiteral("FIT-TM-")) ||
                     c.upperName.startsWith(QStringLiteral("LJJ-")) ||
                     c.upperName.startsWith(QStringLiteral("WLT-EP-")) ||
                     c.upperName.startsWith(QStringLiteral("TRUE 1000")) || (c.upperName.startsWith("SCHWINN 810")) ||
                     (c.upperName.startsWith("URTM")) || (c.upperName.startsWith("SYWP")) ||
                     (c.upperName.startsWith("SCHWINN 510T")) || (c.upperName.startsWith("MRK-T")) ||
                     (c.upperName.startsWith("SF-T")) || c.upperName.startsWith(QStringLiteral("KS-MC")) ||
                     c.upperName.startsWith(QStringLiteral("FOCUS M3")) ||
                     c.upperName.startsWith(QStringLiteral("ANPIUS-")) ||
                     c.upperName.startsWith(QStringLiteral("SWALK LITE-")) ||
                     c.upperName.startsWith(QStringLiteral("SPERAX_RM-01")) ||
                     (c.upperName.startsWith(QStringLiteral("TP1")) && c.name.length() == 3) ||
                     (c.upperName.startsWith(QStringLiteral("KS-HD-Z1D"))) ||
                     (c.upperName.startsWith(QStringLiteral("KS-AP-"))) ||
                     (c.upperName.startsWith(QStringLiteral("KS-NG-"))) ||
                     (c.upperName.startsWith(QStringLiteral("KS-ESP-"))) ||
                     (c.upperName.startsWith(QStringLiteral("KS-HD-")) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     c.upperName.startsWith(QStringLiteral("KS-NACH-X18F3")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NACH-X55")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NACH-ELPO")) ||
                     c.upperName.startsWith(QStringLiteral("KS-NA-G2")) ||
                     c.upperName.startsWith(QStringLiteral("KS-EW-MX16")) ||
                     c.upperName.startsWith(QStringLiteral("KS-EW-Z1")) ||
                     c.upperName.startsWith(QStringLiteral("KS-EW-ZC3")) ||
                     c.upperName.startsWith(QStringLiteral("KS-EW-ZF3")) ||
                     c.upperName.startsWith(QStringLiteral("KS-MD-Z1H")) ||
                     c.upperName.startsWith(QStringLiteral("KS-MD-BX26K")) ||
                     c.upperName.startsWith(QStringLiteral("KS-MD-BX26W")) ||
                     c.upperName.startsWith(QStringLiteral("KS-DJ-ERS51RU")) ||
                     c.upperName.startsWith(QStringLiteral("KS-DR-CLS460")) ||
                     c.upperName.startsWith(QStringLiteral("KS-MST-X4")) ||
                     c.upperName.startsWith(QStringLiteral("KS-K20S")) ||
                     c.upperName.startsWith(QStringLiteral("KS-PB001")) ||
                     c.upperName.startsWith(QStringLiteral("KS-K50S")) ||
                     c.upperName.startsWith(QStringLiteral("KS-RT-C2")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SD-H1BF")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SD-H1MXBF")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SD-M1FUD")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SD-M2FUD")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SK-ZWORK")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SO-G15")) ||
                     c.upperName.startsWith(QStringLiteral("KS-SO-Z1")) ||
                     c.upperName.startsWith(QStringLiteral("KS-TM-BSS")) ||
                     c.upperName.startsWith(QStringLiteral("KS-TM-H1")) ||
                     c.upperName.startsWith(QStringLiteral("KS-TM-MT1")) ||
                     c.upperName.startsWith(QStringLiteral("KS-TM-W1")) ||
                     (c.upperName.startsWith(QStringLiteral("NOBLEPRO CONNECT")) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith(QStringLiteral("TT8")) && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith(QStringLiteral("ST90")) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith(QStringLiteral("XT485")) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     c.upperName.startsWith(QStringLiteral("SWALK-")) ||
                     c.upperName.startsWith(QStringLiteral("SWALK PLUS-")) ||
                     c.upperName.startsWith(QStringLiteral("SWALK LITE PLUS-")) ||
                     c.upperName.startsWith(QStringLiteral("SWALK FOLD-")) ||
                     c.upperName.startsWith(QStringLiteral("SPAD500-")) ||
                     c.upperName.startsWith(QStringLiteral("SPAD1000-")) ||
                     c.upperName.startsWith(QStringLiteral("SPRORUN-")) ||
                     c.upperName.startsWith(QStringLiteral("STREAD FOLD PRO-")) ||
                     c.upperName.startsWith(QStringLiteral("WALKMATE-")) ||
                     c.upperName.startsWith(QStringLiteral("WOODPAD-")) ||
                     c.upperName.startsWith(QStringLiteral("F10-")) ||
                     c.upperName.startsWith(QStringLiteral("F31S-")) ||
                     c.upperName.startsWith(QStringLiteral("F37S-")) ||
                     c.upperName.startsWith(QStringLiteral("MOBVOI TM")) ||
                     c.upperName.startsWith(QStringLiteral("MOBVOI WMTP")) ||
                     c.upperName.startsWith(QStringLiteral("TM4800-")) ||
                     c.upperName.startsWith(QStringLiteral("TM55-")) ||
                     c.upperName.startsWith(QStringLiteral("LB600")) ||
                     c.upperName.startsWith(QStringLiteral("TUNTURI T60-")) ||
                     c.upperName.startsWith(QStringLiteral("TUNTURI T90-")) ||
                     c.upperName.startsWith(QStringLiteral("KETTLER TREADMILL")) ||
                     c.upperName.startsWith(QStringLiteral("ASSAULTRUNNER")) ||
                     c.upperName.startsWith(QStringLiteral("CITYSPORTS-LINKER")) ||
                     c.upperName.startsWith(QStringLiteral("BGYM-")) ||
                     (c.upperName.startsWith(QStringLiteral("TP1")) && c.name.length() == 3) ||
                     (c.upperName.startsWith(QStringLiteral("CTM")) && c.name.length() >= 15 &&
                      c.ftms_bike.contains(QZSettings::default_ftms_bike)) ||
                     (c.upperName.startsWith(QStringLiteral("F85")) && !c.sole_inclination) ||
                     (c.upperName.startsWith(QStringLiteral("S77")) && !c.sole_inclination) ||
                     (c.upperName.startsWith(QStringLiteral("F89")) && !c.sole_inclination) ||
                     (c.upperName.startsWith(QStringLiteral("F80")) && !c.sole_inclination) ||
                     isDyacoModelName(c.name, dyacoFtmsTreadmills()) ||
                     (c.upperName.startsWith(QStringLiteral("ANPLUS-"))) ||
                     (c.upperName.startsWith(QStringLiteral("RUN BT-"))) ||
                     (c.upperName.startsWith(QStringLiteral("X-T"))) ||
                     (c.upperName.startsWith(QStringLiteral("ToputureTP6"))) ||
                     (c.upperName.startsWith(QStringLiteral("TC-"))) ||
                     c.upperName.startsWith(QStringLiteral("TM XP_")) ||
                     c.upperName.startsWith(QStringLiteral("THERUN T15")) ||
                     c.upperName.startsWith(QStringLiteral("BODYCRAFT_")) ||
                     (c.upperName.startsWith(QStringLiteral("WT")) && c.name.length() == 5 &&
                      c.name.midRef(2).toInt() > 0)) &&
                    !c.upperName.startsWith(QStringLiteral("MRK-T12-")) &&
                    !c.upperName.startsWith(QStringLiteral("KS-HT-"));
         }},
#ifndef Q_OS_IOS
        {QStringLiteral("technogymmyruntreadmillrfcomm"), TREADMILL, [](const Context &c) {
             return ((c.upperName.startsWith(QStringLiteral("MYRUN ")) ||
                      c.upperName.startsWith(QStringLiteral("MERACH-U3")))) &&
                    c.technogym_myrun_treadmill_experimental;
         }},
#endif
        {QStringLiteral("technogymmyruntreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("MYRUN ")) ||
                     c.upperName.startsWith(QStringLiteral("MERACH-U3")));
         }},
        {QStringLiteral("tacxneo2"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith("TACX ") || c.upperName == QStringLiteral("NEO 2T") ||
                     c.upperName.startsWith(QStringLiteral("THINK X")) ||
                     c.upperName.startsWith(QStringLiteral("THINK-")) ||
                     c.upperName.startsWith(QStringLiteral("THINK_")) ||
                     c.upperName.startsWith(QStringLiteral("53997-")) ||
                     c.upperName.startsWith(QStringLiteral("NOZA-ONE ")) || (c.upperName.startsWith("VANRYSEL-HT")) ||
                     c.info.address() == QBluetoothAddress("C1:14:D9:9C:FB:01") ||
                     (c.upperName.startsWith("TACX SMART BIKE"))) &&
                    !c.upperName.startsWith("TACX SATORI") && c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("xcxbike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("XCX-"));
         }},
        {QStringLiteral("cycleopsphantombike"), BIKE, [](const Context &c) {
             return ((c.upperName.startsWith("INDOORCYCLE")) ||
                     ((c.upperName.startsWith("MAGNUS ")) && !c.hasService(QBluetoothUuid((quint16)0x1826))));
         }},
        {QStringLiteral("npecablebike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral(">CABLE")) ||
                     (c.upperName.startsWith(QStringLiteral("MD")) && c.name.length() == 7) ||
                     (c.upperName.startsWith(QStringLiteral("BIKE")) &&
                      (c.flywheel_life_fitness_ic8 || c.life_fitness_ic5) == false && !c.technogym_bike &&
                      c.name.length() == 6));
         }},
        {QStringLiteral("kettlerracersbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("RACER S")) || c.upperName == QStringLiteral("RACERS")) &&
                    c.hasService(QBluetoothUuid(QStringLiteral("638af000-7bde-3e25-ffc5-9de9b2a0197a")));
         }},
        {QStringLiteral("ftmsbike"), BIKE, [](const Context &c) {
             return ((c.name.startsWith("FS-") && c.hammerRacerS && !c.fitshow_rower) ||
                     c.upperName.startsWith("HS-5000L") ||
                     (c.upperName.startsWith(QStringLiteral("ICONSOLE+")) && c.toorx_ftms) ||
                     (c.upperName.startsWith("DI") && c.name.length() == 2) || (c.upperName.startsWith("AS6-")) ||
                     (c.upperName.startsWith("DHZ-")) || (c.upperName.startsWith("MKSM")) ||
                     (c.upperName.startsWith("YS_C1_")) || (c.upperName.startsWith("YS_G1_")) ||
                     (c.upperName.startsWith("YS_M1P_")) || (c.upperName.startsWith("YS_G1MPLUS")) ||
                     (c.upperName.startsWith("YS_G1MMAX")) || (c.upperName.startsWith("YS_A")) ||
                     (c.upperName.startsWith("YS_C1EV_")) || (c.upperName.startsWith("YS_C1MPLUS")) ||
                     (c.upperName.startsWith("YS_J1")) || (c.upperName.startsWith("YS_M2")) ||
                     (c.upperName.startsWith("YS_S3")) || (c.upperName.startsWith("YS_V5_")) ||
                     (c.upperName.startsWith("JAS_A3")) || (c.upperName.startsWith("DS25-")) ||
                     (c.upperName.startsWith("3G CARDIO ")) || (c.upperName.startsWith("ZWIFT HUB")) ||
                     ((c.upperName.startsWith("MAGNUS ")) && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith("HAMMER ") && !c.power_as_bike && !c.saris_trainer) ||
                     (c.upperName.startsWith("FLXCY-")) || (c.upperName.startsWith("QB-WC01")) ||
                     (c.upperName.startsWith("XBR55")) || (c.upperName.startsWith("ECHO_BIKE_")) ||
                     (c.upperName.startsWith("EW-JS-")) || (c.upperName.startsWith("DT-") && c.name.length() >= 14) ||
                     (c.upperName.startsWith("YSV") && c.name.length() == 9) ||
                     (c.upperName.startsWith("URSB") && c.name.length() == 7) ||
                     (c.upperName.startsWith("DBF") && c.name.length() == 6) ||
                     (c.upperName.startsWith("KSU") && c.name.length() == 7) ||
                     (c.upperName.startsWith(c.ftmsAccessoryName.toUpper()) &&
                      c.settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool()) ||
                     (c.upperName.startsWith("MERACH-MR667-")) || (c.upperName.startsWith("DS60-")) ||
                     (c.upperName.startsWith("BIKE-")) || (c.upperName.startsWith("M9-")) ||
                     (c.upperName.startsWith("SPAX-BK-")) || (c.upperName.startsWith("YSV1")) ||
                     (c.upperName.startsWith("VOLT") && c.name.length() == 4) || (c.upperName.startsWith("VICTORY")) ||
                     (c.upperName.startsWith("CECOTEC")) || c.isDrumFit || (c.upperName.startsWith("WATTBIKE")) ||
                     (c.upperName.startsWith("ZYCLEZBIKE")) || (c.upperName.startsWith("ZBIKE2.0")) ||
                     (c.upperName.startsWith("WAVEFIT-")) || (c.upperName.startsWith("KETTLERBLE")) ||
                     (c.upperName.startsWith("JAS_C3")) || (c.upperName.startsWith("SCH_190U")) ||
                     (c.upperName.startsWith("SCH_290R")) || (c.upperName.startsWith("RAVE WHITE")) ||
                     (c.upperName.startsWith("DOMYOS-BIKING-")) ||
                     ((c.name.startsWith(QStringLiteral("Domyos-Bike"), Qt::CaseInsensitive) ||
                       c.name.startsWith(QStringLiteral("Domyos-EB"), Qt::CaseInsensitive)) &&
                      c.hasService(QBluetoothUuid((quint16)0x1826)) &&
                      !c.settings.value(QZSettings::domyosbike_notfmts, QZSettings::default_domyosbike_notfmts)
                          .toBool()) ||
                     (c.upperName.startsWith("F") && c.upperName.endsWith("ARROW")) || c.isIonFitnessBike ||
                     (c.upperName.startsWith("ICSE") && c.name.length() == 4) ||
                     (c.upperName.startsWith("TUO") && c.name.length() == 3) ||
                     (c.upperName.startsWith("FLX") && c.name.length() == 10) ||
                     (c.upperName.startsWith("CSRB") && c.name.length() == 11) || (c.upperName.startsWith("DU30-")) ||
                     (c.upperName.startsWith("BIKZU_")) || (c.upperName.startsWith("WLT8828")) ||
                     (c.upperName.startsWith("HARISON-X15")) || (c.upperName.startsWith("FEIVON V2")) ||
                     (c.upperName.startsWith("FELVON V2")) || (c.upperName.startsWith("JUSTO")) ||
                     (c.upperName.startsWith("MYCYCLE ")) || (c.upperName.startsWith("T2 ")) ||
                     (c.name.compare(QStringLiteral("S18"), Qt::CaseInsensitive) == 0) ||
                     (c.upperName.startsWith("RC-MAX-")) || (c.upperName.startsWith("YOSUDA-BK")) ||
                     (c.upperName.startsWith("YOSUDA-MBK")) || (c.upperName.startsWith("YOSUDA-XBK")) ||
                     (c.upperName.startsWith("FEIER-BK")) || (c.upperName.startsWith("FED-FLC")) ||
                     (c.upperName.startsWith("FED_BK")) || (c.upperName.startsWith("ND-BK")) ||
                     (c.upperName.startsWith("TPS-SPBIKE-2.0")) || (c.upperName.startsWith("NEO BIKE SMART")) ||
                     (c.upperName.startsWith("ZDRIVE")) || (c.upperName.startsWith("TUNTURI E60-")) ||
                     (c.upperName.startsWith("TUNTURI F40-")) || (c.upperName.startsWith("JFBK5.0")) ||
                     (c.upperName.startsWith("NEO 3M ")) || (c.upperName.startsWith("JFBK7.0")) ||
                     (c.upperName.startsWith("SPEED RACE S")) || c.isNumericRacerS ||
                     (c.upperName.startsWith("SPEEDRACEX")) || (c.upperName.startsWith("POOBOO")) ||
                     (c.upperName.startsWith("HAOBOO-")) || (c.upperName.startsWith("POOBO-")) ||
                     (c.upperName.startsWith("BOOPOO-DA")) || (c.upperName.startsWith("PB-D518")) ||
                     (c.upperName.startsWith("PB-D525-")) || (c.upperName.startsWith("PB-D576-")) ||
                     (c.upperName.startsWith("PB-D618")) || (c.upperName.startsWith("PB-S319-")) ||
                     (c.upperName.startsWith("PB-S320-")) || (c.upperName.startsWith("PB-S329")) ||
                     (c.upperName.startsWith("PB-W215-")) || (c.upperName.startsWith("PB-W216-")) ||
                     (c.upperName.startsWith("PB-W217")) || (c.upperName.startsWith("PB-W21502-")) ||
                     (c.upperName.startsWith("PB-W226-")) || (c.upperName.startsWith("PB-W239-")) ||
                     (c.upperName.startsWith("PB-W806-")) || (c.upperName.startsWith("PB-W875-")) ||
                     (c.upperName.startsWith("ZYCLE ZPRO")) || (c.upperName.startsWith("SM720I")) ||
                     (c.upperName.startsWith("H9115 LYON")) || (c.upperName.startsWith("AVANTI")) ||
                     (c.upperName.startsWith("T300P_")) || (c.upperName.startsWith("T200_")) ||
                     (c.upperName.startsWith("BZ9110 ")) || (c.upperName.startsWith("CFC") && c.name.length() == 14) ||
                     (c.upperName.startsWith("TITAN 7000")) || (c.upperName.startsWith("LYDSTO")) ||
                     (c.upperName.startsWith("CYCLO_")) || (c.upperName.startsWith("SL010-")) ||
                     (c.upperName.startsWith("EXPERT-SX9")) || (c.upperName.startsWith("MRK-S26S-")) ||
                     (c.upperName.startsWith("MRK-S26C-")) || (c.upperName.startsWith("MRK-S28-")) ||
                     (c.upperName.startsWith("MRK-S38-")) || (c.upperName.startsWith("ROBX")) ||
                     (c.upperName.startsWith("ORLAUF_ARES")) || (c.upperName.startsWith("SPEEDMAGPRO")) ||
                     (c.upperName.startsWith("SMARTBIKE-")) || (c.upperName.startsWith("TX-500MB IRON")) ||
                     (c.upperName.startsWith("D500V2")) || (c.upperName.startsWith("FBIKE-HEAVY-PRO")) ||
                     (c.upperName.startsWith("NEO BIKE PLUS ")) ||
                     (c.upperName.startsWith(QStringLiteral("PM5")) && !c.upperName.endsWith(QStringLiteral("SKI")) &&
                      !c.upperName.endsWith(QStringLiteral("ROW"))) ||
                     (c.upperName.startsWith("L-") && c.name.length() == 11) ||
                     (c.upperName.startsWith("DMASUN-") && c.upperName.endsWith("-BIKE")) ||
                     (c.upperName.startsWith(QStringLiteral("JOROTO-JH30PRO"))) ||
                     (c.upperName.startsWith(QStringLiteral("FIT-BK-"))) || (c.upperName.startsWith("VFSPINBIKE")) ||
                     (c.upperName.startsWith("RIVO COG")) || (c.upperName.startsWith("RAVE")) ||
                     (c.upperName.startsWith("TOPUTURE-")) || (c.upperName.startsWith("TOPUTURE TEB")) ||
                     (c.upperName.startsWith("TOPUTURE TBE")) || (c.upperName.startsWith("BESP-")) ||
                     (c.upperName.startsWith("GLT") && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith("SPORT01-") && c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.upperName.startsWith("DFIT-L-B-")) || (c.upperName.startsWith("GB3.0-")) ||
                     (c.upperName.startsWith(QStringLiteral("ZV-")) && c.name.length() == 9) ||
                     (c.upperName.startsWith("FS-YK-") && !c.fitshow_rower) || (c.upperName.startsWith("T600E_")) ||
                     (c.upperName.startsWith("SPEEDBIKE S2")) || (c.upperName.startsWith("B56-")) ||
                     (c.upperName.startsWith("KS-WT-BW1PI")) || (c.upperName.startsWith("KS-WT-BW1PW")) ||
                     (c.upperName.startsWith("KS-MD-BDC002")) || (c.upperName.startsWith("KS-MD-B08SW")) ||
                     (c.upperName.startsWith("KS-MD-B08SK")) || (c.upperName.startsWith("KS-MST-AI TECH")) ||
                     (c.upperName.startsWith("KS-TM-MRB1")) ||
                     ((c.upperName.startsWith(QStringLiteral("HT")) && (c.name.length() == 10) &&
                       !c.ftms_bike.contains(QZSettings::default_ftms_bike))) ||
                     (c.upperName.startsWith("ZUMO")) || (c.upperName.startsWith("XS08-")) ||
                     (c.upperName.startsWith("B94")) || (c.upperName.startsWith("STAGES BIKE")) ||
                     isDyacoModelName(c.name, dyacoFtmsBikes()) ||
                     (c.upperName.startsWith("NERO")) || (c.upperName.startsWith("SUITO")) ||
                     (c.upperName.startsWith("D2RIDE")) || (c.upperName.startsWith("DIRETO X")) ||
                     (c.upperName.startsWith("MERACH-667-")) || (c.upperName.startsWith("USDC-D700-")) ||
                     (c.upperName.startsWith(QStringLiteral("TF04-S201-"))) ||
                     (c.upperName.startsWith("VIFHTR2.1") && !c.toorx_bike) || (c.upperName.startsWith("RCR-")) ||
                     (c.upperName.startsWith(QStringLiteral("S-30"))) ||
                     !c.name.compare(c.ftms_bike, Qt::CaseInsensitive) || (c.upperName.startsWith("SMB1")) ||
                     (c.upperName.startsWith("AB300S-")) || (c.upperName.startsWith("AB350S-")) ||
                     (c.upperName.startsWith("AB400S-")) || (c.upperName.startsWith("AB500SMS-")) ||
                     !c.name.compare(QStringLiteral("AB500SMS"), Qt::CaseInsensitive) ||
                     (c.upperName.startsWith("UBIKE FTMS")) || (c.upperName.startsWith("INRIDE")) ||
                     (c.upperName.startsWith("INCONDI")) || (c.upperName.startsWith("YPBM") && c.name.length() == 10) ||
                     (QRegularExpression(QStringLiteral("^XQ\\d{10}$"), QRegularExpression::CaseInsensitiveOption)
                          .match(c.name)
                          .hasMatch() &&
                      !c.upperName.startsWith(QStringLiteral("XQ01")))) &&
                    !QRegularExpression(QStringLiteral("^ADIDAS\\d{4,}$"), QRegularExpression::CaseInsensitiveOption)
                        .match(c.name)
                        .hasMatch() &&
                    c.ftms_rower.contains(QZSettings::default_ftms_rower);
         }},
        {QStringLiteral("wahookickrsnapbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith("KICKR SNAP") || c.upperName.startsWith("KICKR BIKE") ||
                     c.upperName.startsWith("KICKR ROLLR") || c.upperName.startsWith("KICKR CORE") ||
                     (c.upperName.startsWith("KICKR MOVE ")) || (c.upperName.startsWith("HOI FRAME ")) ||
                     (c.upperName.startsWith("HAMMER ") && c.saris_trainer) || (c.upperName.startsWith("WAHOO KICKR")));
         }},
        {QStringLiteral("technogymbike"), BIKE, [](const Context &c) {
             return ((c.upperName.startsWith("BIKE ") && (c.flywheel_life_fitness_ic8 || c.life_fitness_ic5) == false &&
                      c.technogym_bike && c.name.midRef(5).toInt() > 0) ||
                     c.upperName.startsWith("MYCYCLING"));
         }},
        {QStringLiteral("horizongr7bike"), BIKE, [](const Context &c) {
             return ((c.upperName.startsWith("JFIC")));
         }},
        {QStringLiteral("kineticinroadbike"), BIKE, [](const Context &c) {
             return ((c.upperName.startsWith("SMART CONTROL")));
         }},
        {QStringLiteral("kettlerc12bike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("ERGO C12")) ||
                     c.upperName.startsWith(QStringLiteral("KETTLER C12")));
         }},
#ifndef Q_OS_IOS
        {QStringLiteral("kettlercoachrower"), ROWING, [](const Context &c) {
             return c.bh_spada_2 &&
                    (c.upperName == QStringLiteral("COACH S") || c.upperName.startsWith(QStringLiteral("COACH S ")));
         }},
        {QStringLiteral("kettlerclassicbike"), BIKE, [](const Context &c) {
             return c.bh_spada_2 && c.upperName.startsWith(QStringLiteral("RACER S"));
         }},
#endif
        {QStringLiteral("stagesbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("STAGES ")) || (c.upperName.startsWith("TACX SATORI")) ||
                     (c.upperName.startsWith("RACER S") && !c.bh_spada_2) ||
                     ((c.upperName.startsWith("KU")) && c.name.length() == 2) ||
                     (c.upperName.startsWith("ELITETRAINER")) || (c.upperName.startsWith("MISURO B+")) ||
                     (c.upperName.startsWith("TOUR 600")) || (c.upperName.startsWith("SMART+ #")) ||
                     (c.upperName.startsWith("PHANTOM+ #")) || stagesbike::isMyxSensorName(c.name) ||
                     (c.upperName.startsWith(QStringLiteral("QD")) && c.name.length() == 2) ||
                     (c.upperName.startsWith(QStringLiteral("RM")) && c.name.length() == 2) ||
                     (c.upperName.startsWith(QStringLiteral("DR")) && c.name.length() == 2) ||
                     (c.upperName.startsWith(QStringLiteral("DFC")) && c.name.length() == 3) ||
                     (c.upperName.startsWith(QStringLiteral("THINK A")) && c.name.length() == 18) ||
                     (c.upperName.startsWith(QStringLiteral("ASSIOMA")) &&
                      c.powerSensorName.startsWith(QStringLiteral("Disabled"))));
         }},
        {QStringLiteral("smartrowrower"), ROWING, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("SMARTROW")) &&
                    !c.upperName.startsWith(QStringLiteral("SMARTROWER")) &&
                    c.ftms_rower.contains(QZSettings::default_ftms_rower);
         }},
        {QStringLiteral("concept2skierg"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("PM5")) && c.upperName.endsWith(QStringLiteral("SKI")));
         }},
        {QStringLiteral("fitplusrower"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("MRK-R28-")) ||
                     c.upperName.startsWith(QStringLiteral("MRK-R02-")) ||
                     isMerachFitShowRower(c.name) ||
                     c.upperName.startsWith(QStringLiteral("XWROW-"))) &&
                    !c.isConfiguredFtmsRowerDevice;
         }},
        {QStringLiteral("ftmsrower"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("CR 00")) ||
                     c.upperName.startsWith(QStringLiteral("KAYAKPRO")) ||
                     c.upperName.startsWith(QStringLiteral("WHIPR")) ||
                     c.upperName.startsWith(QStringLiteral("H-181-")) ||
                     c.upperName.startsWith(QStringLiteral("YOSUDA-RM")) ||
                     c.upperName.startsWith(QStringLiteral("FEIER-RM")) ||
                     c.upperName.startsWith(QStringLiteral("NICEDAY-RM")) ||
                     c.upperName.startsWith(QStringLiteral("YSD-RM")) ||
                     c.upperName.startsWith(QStringLiteral("S4 COMMS")) ||
                     c.upperName.startsWith(QStringLiteral("KS-WLT")) ||
                     c.upperName.startsWith(QStringLiteral("KS-HT-")) ||
                     c.upperName.startsWith(QStringLiteral("KS-WM10")) ||
                     c.upperName.startsWith(QStringLiteral("KS-ZJ-WM10PRO")) ||
                     c.upperName.startsWith(QStringLiteral("KS-MK-WM10PRO")) ||
                     c.upperName.startsWith(QStringLiteral("KS-JD-BRW01")) ||
                     c.upperName.startsWith(QStringLiteral("KS-JD-KRW01")) ||
                     c.upperName.startsWith(QStringLiteral("KS-MST-RW01")) ||
                     c.upperName.startsWith(QStringLiteral("I-ROWER")) ||
                     c.upperName.startsWith(QStringLiteral("FIT-RW-")) ||
                     c.upperName.startsWith(QStringLiteral("YS_R1PLUS")) ||
                     c.upperName.startsWith(QStringLiteral("YS_R1_")) ||
                     c.upperName.startsWith(QStringLiteral("MRK-CRYDN-")) ||
                     c.upperName.startsWith(QStringLiteral("MRK-R06-")) ||
                     c.upperName.startsWith(QStringLiteral("MRK-R15-")) ||
                     (c.upperName.startsWith(QStringLiteral("MRK-R11S-")) && !c.iconsole_rower) ||
                     c.upperName.startsWith(QStringLiteral("YOROTO-RW-")) ||
                     c.upperName.startsWith(QStringLiteral("SF-RW")) ||
                     c.upperName.startsWith(QStringLiteral("SMARTROWER")) ||
                     c.upperName.startsWith(QStringLiteral("NORDLYS")) ||
                     c.upperName.startsWith(QStringLiteral("ROWER ")) ||
                     c.upperName.startsWith(QStringLiteral("COACH 2")) ||
                     c.upperName.startsWith(QStringLiteral("ROGUE CONSOLE ")) ||
                     c.upperName.startsWith(QStringLiteral("DFIT-L-R")) ||
                     c.upperName.startsWith(QStringLiteral("AIRBORNE-")) ||
                     isDyacoModelName(c.name, dyacoFtmsRowers()) ||
                     !c.name.compare(c.ftms_rower, Qt::CaseInsensitive) ||
                     (c.upperName.startsWith(QStringLiteral("PM5")) && c.upperName.endsWith(QStringLiteral("ROW"))));
         }},
        {QStringLiteral("echelonstairclimber"), STAIRCLIMBER, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("ECH-EC-SPT")));
         }},
        {QStringLiteral("sunnyfitstepper"), STAIRCLIMBER, [](const Context &c) {
             return c.upperName.startsWith(QLatin1String("SF-S"));
         }},
        {QStringLiteral("echelonstride"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("ECH-STRIDE")) ||
                     c.upperName.startsWith(QLatin1String("ECH-UK-")) ||
                     c.upperName.startsWith(QLatin1String("ECH-FR-")) ||
                     c.upperName.startsWith(QLatin1String("STRIDE")) ||
                     c.upperName.startsWith(QLatin1String("STRIDE6S-")) ||
                     c.upperName.startsWith(QLatin1String("ECH-SD-SPT")));
         }},
        {QStringLiteral("octaneelliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("Q37")));
         }},
        {QStringLiteral("octanetreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("ZR7")) || c.upperName.startsWith(QLatin1String("ZR8")));
         }},
        {QStringLiteral("ziprotreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("RZ_TREADMIL")));
         }},
        {QStringLiteral("lifespanbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("LIFESPAN"))) &&
                    c.settings.value(QZSettings::lifespan_bike, QZSettings::default_lifespan_bike).toBool();
         }},
        {QStringLiteral("lifespantreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QLatin1String("LIFESPAN"))) &&
                    !c.settings.value(QZSettings::lifespan_bike, QZSettings::default_lifespan_bike).toBool();
         }},
        {QStringLiteral("echelonrower"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("ECH-ROW")) ||
                     c.upperName.startsWith(QStringLiteral("ROWSPORT")) ||
                     c.upperName.startsWith(QStringLiteral("ROW-7S-")) ||
                     c.upperName.startsWith(QStringLiteral("ROW-S")));
         }},
        {QStringLiteral("echelonconnectsport"), BIKE, [](const Context &c) {
             return c.name.startsWith(QStringLiteral("ECH"));
         }},
        {QStringLiteral("apexbike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("WLT8266BM"));
         }},
        {QStringLiteral("volavabike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("XQ")) && c.name.length() == 12 &&
                    !c.upperName.startsWith(QStringLiteral("XQ01"));
         }},
        {QStringLiteral("bkoolbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("BKOOLSMARTPRO")) ||
                     c.upperName.startsWith(QStringLiteral("BKOOLFBIKE")) ||
                     c.upperName.startsWith(QStringLiteral("BKOOLFITNESSBIKE")));
         }},
        {QStringLiteral("freebeatboombike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("FEAQ51A_"));
         }},
        {QStringLiteral("mepanelbike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("MEPANEL"));
         }},
        {QStringLiteral("schwinn170bike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("SCHWINN 170/270")));
         }},
        {QStringLiteral("schwinnic4bike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("IC BIKE")) ||
                     (c.upperName.startsWith(QStringLiteral("C7-")) && c.name.length() != 17) ||
                     c.upperName.startsWith(QStringLiteral("C9/C10")));
         }},
        {QStringLiteral("sportstechbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("EW-BK")) ||
                     (c.upperName.startsWith(QStringLiteral("AF")) && c.name.length() == 7));
         }},
        {QStringLiteral("sportstechelliptical"), ELLIPTICAL, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("EW-EP-"));
         }},
        {QStringLiteral("fitshowrower"), ROWING, [](const Context &c) {
             return c.fitshow_rower && fitshowrower::isFitshowRowerDeviceName(c.name);
         }},
        {QStringLiteral("sportstechrower"), ROWING, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("EW-ST-"));
         }},
        {QStringLiteral("sportsplusbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("CARDIOFIT")) ||
                     ((c.upperName.startsWith(QStringLiteral("HT")) && c.name.length() == 10) &&
                      c.ftms_bike.contains(QZSettings::default_ftms_bike)) ||
                     (c.upperName.contains(QStringLiteral("CARE")) && c.name.length() == 11 &&
                      !c.upperName.startsWith(QStringLiteral("CARE11216+"))) ||
                     sportsplusbike::isCareSportsPlusBike13Name(c.name));
         }},
        {QStringLiteral("sportsplusrower"), ROWING, [](const Context &c) {
             return ((c.upperName.contains(QStringLiteral("CARE")) && c.name.length() >= 12 &&
                      !sportsplusbike::isCareSportsPlusBike13Name(c.name) &&
                      !c.upperName.startsWith(QStringLiteral("CARE11216+"))) ||
                     (c.upperName.startsWith(QStringLiteral("VMAX"))));
         }},
        {QStringLiteral("yesoulbike"), BIKE, [](const Context &c) {
             return (c.name.startsWith(yesoulbike::bluetoothName) || c.upperName.startsWith("YS_G1M_") ||
                     c.upperName.startsWith("X_EAGLE_")) &&
                    c.name.compare(c.ftms_treadmill, Qt::CaseInsensitive) &&
                    c.name.compare(c.ftms_bike, Qt::CaseInsensitive);
         }},
        {QStringLiteral("proformbike"), BIKE, [](const Context &c) {
             return (c.name.startsWith(QStringLiteral("I_EB")) || c.name.startsWith(QStringLiteral("I_SB")) ||
                     c.upperName.contains(QStringLiteral("_IFIT_BIKE")));
         }},
        {QStringLiteral("proformtreadmill"), TREADMILL, [](const Context &c) {
             return (c.name.startsWith(QStringLiteral("I_TL")) || c.name.startsWith(QStringLiteral("I_IT")) ||
                     c.upperName.contains(QStringLiteral("_IFIT TREADMILL")));
         }},
        {QStringLiteral("eslinkertreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("ESANGLINKER")) ||
                     c.upperName.startsWith(QStringLiteral("ESLINKER")));
         }},
        {QStringLiteral("deerruntreadmill"), TREADMILL, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("PITPAT-T"));
         }},
        {QStringLiteral("paferstreadmill"), TREADMILL, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("PAFERS_")) &&
                    (c.pafers_treadmill || c.pafers_treadmill_bh_iboxster_plus) && !c.pafers_rower;
         }},
        {QStringLiteral("moxy5sensor"), TREADMILL, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("MOXY6"));
         }},
        {QStringLiteral("coresensor"), UNKNOWN, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("CORE "));
         }},
        {QStringLiteral("bowflext216treadmill"), TREADMILL, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("BOWFLEX T"));
         }},
        {QStringLiteral("crossrope"), JUMPROPE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("CROSSROPE"));
         }},
        {QStringLiteral("nautilustreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("NAUTILUS T")) ||
                     c.upperName.startsWith(QStringLiteral("SCHWINN T")) ||
                     c.upperName.startsWith(QStringLiteral("SCHWINN 570T")));
         }},
        {QStringLiteral("flywheelbike"), BIKE, [](const Context &c) {
             return (c.name.startsWith(QStringLiteral("Flywheel")) ||
                     c.upperName.startsWith(QStringLiteral("IC7-BIKE-")) ||
                     (c.upperName.startsWith(QStringLiteral("BIKE")) &&
                      (c.flywheel_life_fitness_ic8 || c.life_fitness_ic5) == true && c.name.length() == 6));
         }},
        {QStringLiteral("mcfbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("MCF-")));
         }},
        {QStringLiteral("iconsolebike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("ICONSOLE+")) && c.trx_route_key;
         }},
        {QStringLiteral("toorxtreadmill"), TREADMILL, [](const Context &c) {
             return (c.name.startsWith(QStringLiteral("TRX ROUTE KEY")) ||
                     c.upperName.startsWith(QStringLiteral("MASTERT40-")) ||
                     c.upperName.startsWith(QStringLiteral("BH DUALKIT TREAD")) ||
                     c.upperName.startsWith(QStringLiteral("TF-T")) ||
                     c.upperName.startsWith(QStringLiteral("BH-TR-")));
         }},
        {QStringLiteral("iconceptbike"), BIKE, [](const Context &c) {
             return ((c.upperName.startsWith(QStringLiteral("BH DUALKIT")) &&
                      !c.upperName.startsWith(QStringLiteral("BH DUALKIT TREAD"))) ||
                     c.upperName.startsWith(QStringLiteral("BH-"))) &&
                    !c.iconcept_elliptical;
         }},
        {QStringLiteral("iconceptelliptical"), ELLIPTICAL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("BH DUALKIT"))) && c.iconcept_elliptical;
         }},
        {QStringLiteral("spirittreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("XT385")) ||
                     (c.upperName.startsWith(QStringLiteral("XT485")) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     c.upperName.startsWith(QStringLiteral("XT800")) ||
                     c.upperName.startsWith(QStringLiteral("XT900")));
         }},
        {QStringLiteral("activiotreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("RUNNERT")) ||
                     c.hasService(QBluetoothUuid(QStringLiteral("e54eaa50-371b-476c-99a3-74d267e3edae"))));
         }},
        {QStringLiteral("trxappgateusbtreadmill"), TREADMILL, [](const Context &c) {
             return ((c.name.startsWith(QStringLiteral("TOORX"))) || (c.name.startsWith(QStringLiteral("V-RUN"))) ||
                     (c.upperName.startsWith(QStringLiteral("K80_"))) ||
                     (c.upperName.startsWith(QStringLiteral("I-CONSOLE+"))) ||
                     (c.upperName.startsWith(QStringLiteral("ICONSOLE+"))) ||
                     (c.upperName.startsWith(QStringLiteral("I-RUNNING"))) ||
                     (c.upperName.startsWith(QStringLiteral("DKN RUN"))) ||
                     (c.upperName.startsWith(QStringLiteral("ADIDAS "))) ||
                     (c.upperName.startsWith(QStringLiteral("REEBOK"))) ||
                     (c.flow_fitness_runner_dtm2000i && trxappgateusbtreadmill::isFlowFitnessDeviceName(c.name))) &&
                    c.name.compare(c.ftms_treadmill, Qt::CaseInsensitive) && !c.toorx_bike && !c.toorx_ftms &&
                    !c.toorx_ftms_treadmill && !c.iconsole_elliptical && !c.iconsole_rower &&
                    c.ftms_elliptical.contains(QZSettings::default_ftms_elliptical) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        // as in the chain, && binds tighter than ||: a TCnnn name matches whatever the settings
        {QStringLiteral("trxappgateusbbike"), BIKE, [](const Context &c) {
             return c.isTrxAppGateUsbBikeTC ||
                    ((c.upperName.startsWith(QStringLiteral("TUN ")) ||
                      c.upperName.startsWith(QStringLiteral("FITHIWAY")) ||
                      c.upperName.startsWith(QStringLiteral("FIT HI WAY")) ||
                      c.upperName.startsWith(QStringLiteral("BODYSCULPTURE")) ||
                      c.upperName.startsWith(QStringLiteral("CARE11216+")) ||
                      c.upperName.startsWith(QStringLiteral("BIKZU_")) ||
                      c.upperName.startsWith(QStringLiteral("PASYOU-")) ||
                      c.upperName.startsWith(QStringLiteral("VIRTUFIT")) ||
                      c.upperName.startsWith(QStringLiteral("IBIKING+")) || c.isRI009R ||
                      (QRegularExpression(QStringLiteral("^ADIDAS\\d{4,}$"), QRegularExpression::CaseInsensitiveOption)
                           .match(c.name)
                           .hasMatch()) ||
                      ((c.name.startsWith(QStringLiteral("TOORX")) ||
                        c.upperName.startsWith(QStringLiteral("I-CONSOIE+")) ||
                        c.upperName.startsWith(QStringLiteral("I-CONSOLE+")) ||
                        c.upperName.startsWith(QStringLiteral("ICONSOLE+")) ||
                        c.upperName.startsWith(QStringLiteral("VIFHTR2.1")) ||
                        (c.upperName.startsWith(QStringLiteral("REEBOK"))) ||
                        c.upperName.contains(QStringLiteral("CR011R")) ||
                        (c.upperName.startsWith(QStringLiteral("FAL-SPORTS")) && c.toorx_bike) ||
                        c.upperName.startsWith(QStringLiteral("DKN MOTION"))) &&
                       (c.toorx_bike))) &&
                     !c.toorx_ftms && !c.toorx_ftms_treadmill && !c.isConfiguredFtmsRowerDevice &&
                     !c.iconsole_elliptical && !c.iconsole_rower &&
                     c.ftms_elliptical.contains(QZSettings::default_ftms_elliptical) && !c.csc_as_bike);
         }},
        {QStringLiteral("ultrasportbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("X-BIKE")));
         }},
        {QStringLiteral("keepbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("KEEP_BIKE_")) ||
                     c.upperName.startsWith(QStringLiteral("KEEP_CC_")));
         }},
        {QStringLiteral("solebike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("LCB")) || c.upperName.startsWith("LCR") ||
                     c.upperName.startsWith(QStringLiteral("R92")) ||
                     (c.name.compare(QStringLiteral("XBU55"), Qt::CaseInsensitive) == 0 &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826)))) &&
                    c.ftms_bike.contains(QZSettings::default_ftms_bike);
         }},
        {QStringLiteral("skandikawiribike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("BFCP")) ||
                     (c.upperName.startsWith(QStringLiteral("HT")) &&
                      (c.name.length() == 11 || c.name.length() == 12)));
         }},
        {QStringLiteral("renphobike"), BIKE, [](const Context &c) {
             return ((c.upperName.startsWith("RQ") && c.name.length() == 5) ||
                     (c.upperName.startsWith("R-Q") && c.name.length() > 6 && !c.power_as_bike) ||
                     (c.upperName.startsWith("SCH130")) ||
                     ((c.name.startsWith(QStringLiteral("TOORX"))) && c.toorx_ftms && !c.toorx_ftms_treadmill));
         }},
        {QStringLiteral("pafersrower"), ROWING, [](const Context &c) {
             return (c.upperName.startsWith("PAFERS_")) && c.pafers_rower;
         }},
        {QStringLiteral("pafersbike"), BIKE, [](const Context &c) {
             return (c.upperName.startsWith("PAFERS_")) && !c.pafers_treadmill && !c.pafers_rower;
         }},
        {QStringLiteral("snodebike"), BIKE, [](const Context &c) {
             return ((c.name.startsWith(QStringLiteral("FS-")) && c.snode_bike && !c.fitshow_rower) ||
                     (c.upperName.startsWith(QStringLiteral("TF-")) &&
                      !c.upperName.startsWith(QStringLiteral("TF-T")) && !c.horizon_treadmill_force_ftms));
         }},
        {QStringLiteral("fitplusbike"), BIKE, [](const Context &c) {
             return ((c.name.startsWith(QStringLiteral("FS-")) && c.fitplus_bike && !c.fitshow_rower) ||
                     c.name.startsWith(QStringLiteral("X100-")) || (c.upperName.startsWith("H9110 OSAKA")) ||
                     c.upperName.startsWith(QStringLiteral("YPOO-D3")) ||
                     isMerachFitShowBike(c.name) ||
                     (c.name.startsWith(QStringLiteral("MRK-")) &&
                      !c.upperName.startsWith(QStringLiteral("MRK-T12-"))));
         }},
        {QStringLiteral("focustreadmill"), TREADMILL, [](const Context &c) {
             return (c.upperName.startsWith(QStringLiteral("EW-TM-")) ||
                     c.upperName.startsWith(QStringLiteral("E450")));
         }},
        {QStringLiteral("fitshowtreadmill"), TREADMILL, [](const Context &c) {
             return ((c.name.startsWith(QStringLiteral("FS-")) && !c.fitshow_rower && !c.snode_bike &&
                      !c.fitplus_bike && !c.iconsole_elliptical) ||
                     (c.upperName.startsWith(QStringLiteral("TR510-T"))) ||
                     c.upperName.startsWith(QStringLiteral("ZY-")) ||
                     c.upperName.startsWith(QStringLiteral("ZYBLE-")) ||
                     c.upperName.startsWith(QStringLiteral("KXD-")) ||
                     c.upperName.startsWith(QStringLiteral("WT08-")) ||
                     c.upperName.startsWith(QStringLiteral("WT08C-")) ||
                     c.upperName.startsWith(QStringLiteral("MRK-T12-")) ||
                     isMerachFitShowTreadmill(c.name) ||
                     (c.upperName.startsWith(QStringLiteral("NOBLEPRO CONNECT")) &&
                      !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.name.startsWith(QStringLiteral("SW")) && c.name.length() == 14 && !c.name.contains('(') &&
                      !c.name.contains(')') && !c.hasService(QBluetoothUuid((quint16)0x1826))) ||
                     (c.name.startsWith(QStringLiteral("SW")) && c.name.length() == 15 && c.name.indexOf('-') == 10) ||
                     (c.upperName.startsWith(QStringLiteral("WINFITA"))) ||
                     c.upperName.startsWith(QStringLiteral("TUNTURI T80-")) ||
                     (c.upperName.startsWith(QStringLiteral("SW-BLE"))) ||
                     (c.name.startsWith(QStringLiteral("BF70")))) &&
                    !c.isConfiguredFtmsRowerDevice && !c.iconsole_elliptical;
         }},
        {QStringLiteral("inspirebike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("IC")) && c.name.length() == 8;
         }},
        {QStringLiteral("chronobike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("CHRONO "));
         }},
        {QStringLiteral("pitpatbike"), BIKE, [](const Context &c) {
             return c.upperName.startsWith(QStringLiteral("PITPAT-S"));
         }},
    };
    return registry;
}

