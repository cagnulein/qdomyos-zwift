#include "devices/dircon/dirconmanager.h"
#include "devices/bike.h"
#include <QCoreApplication>
#include <QNetworkInterface>
#include <QPointer>
#include <QSettings>
#include <chrono>

// The one endpoint for the process. A QPointer so that teardown of the application
// object clears it instead of leaving a dangling pointer behind.
static QPointer<DirconManager> sharedDirconManager;

using namespace std::chrono_literals;

#define DM_MACHINE_TYPE_BIKE 1
#define DM_MACHINE_TYPE_TREADMILL 2

#define DM_SERV_OP(OP, P1, P2, P3, ZWIFT_ENABLED)                                                                     \
    OP(FITNESS_MACHINE_CYCLE, 0x1826, WAHOO_KICKR, P1, P2, P3)                                                         \
    OP(FITNESS_MACHINE_TREADMILL, 0x1826, WAHOO_TREADMILL, P1, P2, P3)                                                 \
    OP(CYCLING_POWER, 0x1818, WAHOO_KICKR, P1, P2, P3)                                                                 \
    OP(CYCLING_SPEED_AND_CADENCE, 0x1816, WAHOO_KICKR, P1, P2, P3)                                                     \
    OP(RUNNING_SPEED_AND_CADENCE, 0x1814, WAHOO_TREADMILL, P1, P2, P3)                                                 \
    OP(HEART_RATE, 0x180D, WAHOO_BLUEHR, P1, P2, P3)                                                                   \
    ZWIFT_ENABLED(OP, ZWIFT_PLAY_EMULATOR, ZWIFT_PLAY_ENUM_VALUE, WAHOO_KICKR, P1, P2, P3)

#define ZWIFT_ENABLED_OP(OP, DESC, UUID, MACHINE, P1, P2, P3) OP(DESC, UUID, MACHINE, P1, P2, P3)
#define ZWIFT_DISABLED_OP(OP, DESC, UUID, MACHINE, P1, P2, P3)

#define DM_MACHINE_OP(OP, P1, P2, P3)                                                                                  \
    OP(WAHOO_KICKR, "Wahoo KICKR $uuid_hex$", DM_MACHINE_TYPE_TREADMILL | DM_MACHINE_TYPE_BIKE, P1, P2, P3)            \
    OP(WAHOO_BLUEHR, "Wahoo HRM", DM_MACHINE_TYPE_BIKE | DM_MACHINE_TYPE_TREADMILL, P1, P2, P3)                        \
    OP(WAHOO_RPM_SPEED, "Wahoo SPEED $uuid_hex$", DM_MACHINE_TYPE_BIKE, P1, P2, P3)                                    \
    OP(WAHOO_TREADMILL, "Wahoo TREAD $uuid_hex$", DM_MACHINE_TYPE_TREADMILL, P1, P2, P3)

#define DM_MACHINE_OP_ROUVY(OP, P1, P2, P3)                                                                            \
    OP(WAHOO_KICKR, "ELITE AVANTI $uuid_hex$ W", DM_MACHINE_TYPE_TREADMILL | DM_MACHINE_TYPE_BIKE, P1, P2, P3)

#define DP_PROCESS_WRITE_0003() (zwift_play_emulator ? writeP0003 : 0)
#define DP_PROCESS_WRITE_2AD9() writeP2AD9
#define DP_PROCESS_WRITE_2AD9T() writeP2AD9
#define DP_PROCESS_WRITE_E005() writePE005
#define DP_PROCESS_WRITE_E005T() writePE005
#define DP_PROCESS_WRITE_2A55() 0
#define DP_PROCESS_WRITE_2A55T() 0
#define DP_PROCESS_WRITE_NULL() 0

#define DM_BT(A) QByteArrayLiteral(A)

#define DM_CHAR_OP(OP, P1, P2, P3, ZWIFT_ENABLED)                                                                     \
    /* 0x5483 adds bit 14, power measurement. 0x2AD2 always carried power (flags bit 6); \
       clients that trust this field - MyWhoosh does, Rouvy does not - saw 0 W. */       \
    OP(FITNESS_MACHINE_CYCLE, 0x2ACC, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x83\x54\x00\x00\x0C\xE0\x00\x00"),             \
       DP_PROCESS_WRITE_NULL, P1, P2, P3)                                                                              \
    OP(FITNESS_MACHINE_CYCLE, 0x2AD6, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x0A\x00\x96\x00\x0A\x00"),                     \
       DP_PROCESS_WRITE_NULL, P1, P2, P3)                                                                              \
    OP(FITNESS_MACHINE_CYCLE, 0x2AD9, DPKT_CHAR_PROP_FLAG_WRITE | DPKT_CHAR_PROP_FLAG_INDICATE, DM_BT("\x00"), DP_PROCESS_WRITE_2AD9, P1, P2, P3)     \
    OP(FITNESS_MACHINE_CYCLE, 0xE005, DPKT_CHAR_PROP_FLAG_WRITE, DM_BT("\x00"), DP_PROCESS_WRITE_E005, P1, P2, P3)     \
    OP(FITNESS_MACHINE_CYCLE, 0x2AD2, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2, P3)    \
    OP(FITNESS_MACHINE_CYCLE, 0x2AD3, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x00\x01"), DP_PROCESS_WRITE_NULL, P1, P2, P3)  \
    OP(FITNESS_MACHINE_TREADMILL, 0x2ACC, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x08\x14\x00\x00\x00\x00\x00\x00"),         \
       DP_PROCESS_WRITE_NULL, P1, P2, P3)                                                                              \
    OP(FITNESS_MACHINE_TREADMILL, 0x2AD6, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x0A\x00\x96\x00\x0A\x00"),                 \
       DP_PROCESS_WRITE_NULL, P1, P2, P3)                                                                              \
    OP(FITNESS_MACHINE_TREADMILL, 0x2AD9, DPKT_CHAR_PROP_FLAG_WRITE | DPKT_CHAR_PROP_FLAG_INDICATE, DM_BT("\x00"), DP_PROCESS_WRITE_2AD9T, P1, P2,    \
       P3)                                                                                                             \
    OP(FITNESS_MACHINE_TREADMILL, 0x2ACD, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2,    \
       P3)                                                                                                             \
    OP(FITNESS_MACHINE_TREADMILL, 0x2ADA, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2,    \
       P3)                                                                                                             \
    OP(FITNESS_MACHINE_TREADMILL, 0x2AD3, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x00\x01"), DP_PROCESS_WRITE_NULL, P1, P2,  \
       P3)                                                                                                             \
    OP(FITNESS_MACHINE_TREADMILL, 0x2AD2, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2,    \
       P3)                                                                                                             \
    OP(CYCLING_POWER, 0x2A65, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x08\x00\x00\x00"), DP_PROCESS_WRITE_NULL, P1, P2, P3)  \
    OP(CYCLING_POWER, 0x2A5D, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x0d"), DP_PROCESS_WRITE_NULL, P1, P2, P3)              \
    OP(CYCLING_POWER, 0x2A63, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2, P3)            \
    OP(CYCLING_SPEED_AND_CADENCE, 0x2A5C, DPKT_CHAR_PROP_FLAG_READ,                                                    \
       (bike_wheel_revs ? DM_BT("\x03\x00") : DM_BT("\x02\x00")), DP_PROCESS_WRITE_NULL, P1, P2, P3)                   \
    OP(CYCLING_SPEED_AND_CADENCE, 0x2A5D, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x0d"), DP_PROCESS_WRITE_NULL, P1, P2, P3)  \
    OP(CYCLING_SPEED_AND_CADENCE, 0x2A5B, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2,    \
       P3)                                                                                                             \
    OP(CYCLING_SPEED_AND_CADENCE, 0x2A55, DPKT_CHAR_PROP_FLAG_WRITE, DM_BT("\x00"), DP_PROCESS_WRITE_2A55, P1, P2, P3) \
    OP(RUNNING_SPEED_AND_CADENCE, 0x2A54, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x02\x00"), DP_PROCESS_WRITE_NULL, P1, P2,  \
       P3)                                                                                                             \
    OP(RUNNING_SPEED_AND_CADENCE, 0x2A5D, DPKT_CHAR_PROP_FLAG_READ, DM_BT("\x01"), DP_PROCESS_WRITE_NULL, P1, P2, P3)  \
    OP(RUNNING_SPEED_AND_CADENCE, 0x2A55, DPKT_CHAR_PROP_FLAG_WRITE, DM_BT("\x00"), DP_PROCESS_WRITE_2A55T, P1, P2,    \
       P3)                                                                                                             \
    OP(RUNNING_SPEED_AND_CADENCE, 0x2A53, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2,    \
       P3)                                                                                                             \
    OP(HEART_RATE, 0x2A37, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2, P3)               \
    ZWIFT_ENABLED(OP, ZWIFT_PLAY_EMULATOR, 0x0003, DPKT_CHAR_PROP_FLAG_WRITE, DM_BT("\x00"), DP_PROCESS_WRITE_0003, P1, P2, P3) \
    ZWIFT_ENABLED(OP, ZWIFT_PLAY_EMULATOR, 0x0002, DPKT_CHAR_PROP_FLAG_NOTIFY, DM_BT("\x00"), DP_PROCESS_WRITE_NULL, P1, P2, P3) \
    ZWIFT_ENABLED(OP, ZWIFT_PLAY_EMULATOR, 0x0004, DPKT_CHAR_PROP_FLAG_INDICATE, DM_BT("\x02\x00"), DP_PROCESS_WRITE_NULL, P1, P2, P3)

#define ZWIFT_CHAR_ENABLED_OP(OP, DESC, UUID, TYPE, READV, WRITEP, P1, P2, P3) \
    OP(DESC, UUID, TYPE, READV, WRITEP, P1, P2, P3)

#define ZWIFT_CHAR_DISABLED_OP(OP, DESC, UUID, TYPE, READV, WRITEP, P1, P2, P3)

#define DM_MACHINE_ENUM_OP(DESC, NAME, TYPE, P1, P2, P3) DM_MACHINE_##DESC,

enum { DM_MACHINE_OP(DM_MACHINE_ENUM_OP, 0, 0, 0) };

#define DM_SERV_ENUMU_OP(DESC, UUID, MACHINE, P1, P2, P3) DM_SERV_U_##DESC = UUID,

enum {
    DM_SERV_OP(DM_SERV_ENUMU_OP, 0, 0, 0, ZWIFT_ENABLED_OP)
};

#define DM_SERV_ENUMM_OP(DESC, UUID, MACHINE, P1, P2, P3) DM_SERV_M_##DESC = DM_MACHINE_##MACHINE,

enum {
    DM_SERV_OP(DM_SERV_ENUMM_OP, 0, 0, 0, ZWIFT_ENABLED_OP)
};

#define DM_SERV_ENUMI_OP(DESC, UUID, MACHINE, P1, P2, P3) DM_SERV_I_##DESC,

enum {
    DM_SERV_OP(DM_SERV_ENUMI_OP, 0, 0, 0, ZWIFT_ENABLED_OP)
    DM_SERV_I_NUM
};

#define DM_CHAR_INIT_OP(SDESC, UUID, TYPE, READV, WRITEP, P1, P2, P3)                                                  \
    if (P1.size() <= DM_SERV_I_##SDESC) {                                                                              \
        P2 = new DirconProcessorService(QStringLiteral(#SDESC), DM_SERV_U_##SDESC, DM_SERV_M_##SDESC, this);           \
        P1.append(P2);                                                                                                 \
    } else                                                                                                             \
        P2 = P1.at(DM_SERV_I_##SDESC);                                                                                 \
    P2->chars.append(new DirconProcessorCharacteristic(UUID, TYPE, READV, WRITEP(), P2));

#define DM_MACHINE_INIT_OP(DESC, NAME, TYPE, P1, P2, P3)                                                               \
    if (P3 & (TYPE)) {                                                                                                 \
        P2.clear();                                                                                                    \
        foreach (DirconProcessorService *s, P1) {                                                                      \
            if (s->machine_id == DM_MACHINE_##DESC) {                                                                  \
                P2.append(s);                                                                                          \
            }                                                                                                          \
        }                                                                                                              \
        if (P2.size()) {                                                                                               \
            int dircon_id_int = settings.value(QZSettings::dircon_id,                                                  \
            QZSettings::default_dircon_id).toInt();                                                                    \
            if (rouvy_compatibility && dircon_id_int == 0) {                                                           \
                dircon_id_int = 1234;                                                                                  \
            }                                                                                                          \
            QString dircon_id = QString("%1").arg(dircon_id_int, rouvy_compatibility ? 5 : 4, 10, QChar('0'));         \
            DirconProcessor *processor = new DirconProcessor(                                                          \
                P2,                                                                                                    \
                QString(QStringLiteral(NAME))                                                                          \
                    .replace(QStringLiteral("$uuid_hex$"), dircon_id),                                                 \
                server_base_port + DM_MACHINE_##DESC, rouvy_compatibility ? dircon_id : serialNumber(dircon_id_int, DM_MACHINE_##DESC), mac,       \
                this);                                                                                                 \
            QString servdesc;                                                                                          \
            foreach (DirconProcessorService *s, P2) { servdesc += *s + QStringLiteral(","); }                          \
            qDebug() << "Initializing dircon for" << QString(QStringLiteral(NAME)) << "with serv" << servdesc;         \
            processors.append(processor);                                                                              \
            if (!processor->init()) {                                                                                  \
                qDebug() << "Error initializing" << QString(QStringLiteral(NAME));                                     \
            }                                                                                                          \
        }                                                                                                              \
    }

QString DirconManager::serialNumber(int dirconId, int machine) {
    if (dirconId <= 0)
        return QString::number(machine);
    return QString::number(qint64(dirconId) * 10 + machine);
}

QString DirconManager::getMacAddress() {
    QSettings settings;
    bool rouvy_compatibility = settings.value(QZSettings::rouvy_compatibility, QZSettings::default_rouvy_compatibility).toBool();
    int dircon_id = settings.value(QZSettings::dircon_id, QZSettings::default_dircon_id).toInt();

    // When Rouvy compatibility is enabled and dircon_id is 0, use 1234 instead
    if (rouvy_compatibility && dircon_id == 0) {
        dircon_id = 1234;
    }

    // When Rouvy compatibility is enabled, use a specific MAC address with the last byte set to dircon_id
    if (rouvy_compatibility) {
        // Use base MAC address "24:DC:C3:E3:B5:XX" where XX is the dircon_id
        // Ensure dircon_id is in the valid range 0-255
        int last_byte = dircon_id & 0xFF;
        return QString("24:DC:C3:E3:B5:%1").arg(last_byte, 2, 16, QChar('0')).toUpper();
    }

    // Default behavior: get MAC address from network interfaces
    QString addr;
    foreach (QNetworkInterface netInterface, QNetworkInterface::allInterfaces()) {
        // Return only the first non-loopback MAC Address
        addr = netInterface.hardwareAddress();
        if (!(netInterface.flags() & QNetworkInterface::IsLoopBack) && !addr.isEmpty()) {
            const auto entries = netInterface.addressEntries();
            for (const QNetworkAddressEntry &newEntry : entries) {
                QHostAddress address = newEntry.ip();
                if ((address.protocol() == QAbstractSocket::IPv4Protocol)) {
                    return addr;
                }
            }
        }
    }
    return QString(QStringLiteral("00:11:22:33:44"));
}

#define DM_CHAR_NOTIF_BUILD_OP(UUID, P1, P2, P3) notif##UUID = new CharacteristicNotifier##UUID(P1, this);

DirconManager::DirconManager(bluetoothdevice *Bike, int8_t bikeResistanceOffset, double bikeResistanceGain,
                             QObject *parent)
    : QObject(parent) {
    QSettings settings;
    DirconProcessorService *service;
    QList<DirconProcessorService *> services, proc_services;
    bt = Bike;
    // Bike may be null: the endpoint is built at launch, before anything is connected,
    // so that a client which caches discovery results always finds a live port.
    uint8_t type = machineTypeFor(Bike);
    machineType = type;
    qDebug() << "Building Dircom Manager";
    uint16_t server_base_port =
        settings.value(QZSettings::dircon_server_base_port, QZSettings::default_dircon_server_base_port).toUInt();
    bool bike_wheel_revs = settings.value(QZSettings::bike_wheel_revs, QZSettings::default_bike_wheel_revs).toBool();
    bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();
    bool rouvy_compatibility = settings.value(QZSettings::rouvy_compatibility, QZSettings::default_rouvy_compatibility).toBool();
    
    DM_CHAR_NOTIF_OP(DM_CHAR_NOTIF_BUILD_OP, Bike, 0, 0)
    
    writeP2AD9 = new CharacteristicWriteProcessor2AD9(bikeResistanceGain, bikeResistanceOffset, Bike, notif2AD9, this);
    writePE005 = new CharacteristicWriteProcessorE005(bikeResistanceGain, bikeResistanceOffset, Bike, this);
    
    writeP0003 = new CharacteristicWriteProcessor0003(bikeResistanceGain, bikeResistanceOffset, Bike, notif0002, notif0004, this);
    
    if (zwift_play_emulator) {
        DM_CHAR_OP(DM_CHAR_INIT_OP, services, service, 0, ZWIFT_CHAR_ENABLED_OP);
    } else {
        DM_CHAR_OP(DM_CHAR_INIT_OP, services, service, 0, ZWIFT_CHAR_DISABLED_OP);
    }
    
    connect(writeP2AD9, SIGNAL(changeInclination(double, double)), this, SIGNAL(changeInclination(double, double)));
    connect(writeP2AD9, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
            SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));
    connect(writePE005, SIGNAL(changeInclination(double, double)), this, SIGNAL(changeInclination(double, double)));
    connect(writePE005, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
            SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));
    
    if (zwift_play_emulator && writeP0003) {
        connect(writeP0003, SIGNAL(changeInclination(double, double)), this, SIGNAL(changeInclination(double, double)));
        connect(writeP0003, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
                SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));
    }
    
    QObject::connect(&bikeTimer, &QTimer::timeout, this, &DirconManager::bikeProvider);
    QString mac = getMacAddress();
    if (rouvy_compatibility) {
        DM_MACHINE_OP_ROUVY(DM_MACHINE_INIT_OP, services, proc_services, type)
    } else {
        DM_MACHINE_OP(DM_MACHINE_INIT_OP, services, proc_services, type)
    }
    foreach (DirconProcessor *processor, processors) {
        connect(processor, &DirconProcessor::clientDisconnected, this, [this]() {
            // an app may keep more than one service open (the trainer and the HRM): only the last one closing counts
            foreach (DirconProcessor *p, processors) {
                if (p->hasClients()) {
                    return;
                }
            }
            emit clientDisconnected();
        });
    }
    
    bikeTimerInterval = (zwift_play_emulator || settings.value(QZSettings::race_mode, QZSettings::default_race_mode).toBool())
                            ? 50
                            : 1000;

    // Only tick while something is attached. Built at launch there is no device yet,
    // and a 50ms timer whose handler returns immediately is pure waste.
    if (bt) {
        bikeTimer.start(bikeTimerInterval);
    }
}

#define DM_CHAR_NOTIF_SETDEVICE_OP(UUID, P1, P2, P3)                                                                   \
    if (notif##UUID)                                                                                                   \
        notif##UUID->setDevice(P1);

void DirconManager::setDevice(bluetoothdevice *t) {
    if (bt == t)
        return;

    qDebug() << "DirconManager::setDevice rebinding from" << (void *)bt << "to" << (void *)t;

    bt = t;

    // Every notifier built by DM_CHAR_NOTIF_BUILD_OP holds its own copy of the
    // pointer; the macro list is the same one used to build them, so this cannot
    // drift out of sync with the constructor.
    DM_CHAR_NOTIF_OP(DM_CHAR_NOTIF_SETDEVICE_OP, t, 0, 0)

    // The write processors are the control path. A stale pointer here turns a
    // client's power or resistance write into a use-after-free, not a stale
    // reading, so they are rebound in the same pass.
    if (writeP2AD9)
        writeP2AD9->setDevice(t);
    if (writePE005)
        writePE005->setDevice(t);
    if (writeP0003)
        writeP0003->setDevice(t);

    // The listener and the advertisement are untouched either way - only the data
    // production follows the device.
    if (!t) {
        bikeTimer.stop();
    } else if (!bikeTimer.isActive()) {
        bikeTimer.start(bikeTimerInterval);
    }
}

void DirconManager::setResistanceParameters(int8_t bikeResistanceOffset, double bikeResistanceGain) {
    if (writeP2AD9) {
        writeP2AD9->bikeResistanceOffset = bikeResistanceOffset;
        writeP2AD9->bikeResistanceGain = bikeResistanceGain;
    }
    if (writePE005) {
        writePE005->bikeResistanceOffset = bikeResistanceOffset;
        writePE005->bikeResistanceGain = bikeResistanceGain;
    }
    if (writeP0003) {
        writeP0003->bikeResistanceOffset = bikeResistanceOffset;
        writeP0003->bikeResistanceGain = bikeResistanceGain;
    }
}

uint8_t DirconManager::machineTypeFor(bluetoothdevice *t) {
    // With nothing attached the profile has to be decided up front, and the endpoint
    // exists for bikes. A treadmill or elliptical that turns up later cannot be served
    // by rebinding: the listening port is derived from the machine type
    // (server_base_port + DM_MACHINE_##DESC), so it needs its own endpoint.
    if (!t) {
        return DM_MACHINE_TYPE_BIKE;
    }
    const BLUETOOTH_TYPE dt = t->deviceType();
    return dt == TREADMILL || dt == ELLIPTICAL ? DM_MACHINE_TYPE_TREADMILL : DM_MACHINE_TYPE_BIKE;
}

DirconManager *DirconManager::shared(bluetoothdevice *t, int8_t bikeResistanceOffset, double bikeResistanceGain) {
    if (sharedDirconManager && sharedDirconManager->machineType != machineTypeFor(t)) {
        // The advertised service set and the listening port both follow the machine
        // type, so a device of the other kind cannot reuse this endpoint. Withdraw it
        // properly - the destructor sends the mDNS goodbye - and build the right one.
        qDebug() << "Shared Dircon endpoint was built for machine type" << sharedDirconManager->machineType
                 << "but the new device needs" << machineTypeFor(t) << "- rebuilding";
        releaseShared();
    }

    if (sharedDirconManager) {
        qDebug() << "Reusing the shared Dircon manager for a new virtual device";
        sharedDirconManager->setResistanceParameters(bikeResistanceOffset, bikeResistanceGain);
        sharedDirconManager->setDevice(t);
        return sharedDirconManager;
    }

    // Parented to the application object rather than to the virtual device that
    // happened to ask for it first: setVirtualDevice() deletes the outgoing virtual
    // device outright, and taking the listener and the advertisement down with it is
    // exactly the failure this refactor removes.
    sharedDirconManager = new DirconManager(t, bikeResistanceOffset, bikeResistanceGain, QCoreApplication::instance());
    return sharedDirconManager;
}

DirconManager *DirconManager::sharedIfAny() { return sharedDirconManager; }

void DirconManager::startIdleEndpoint() {
    QSettings settings;
    if (!settings.value(QZSettings::dircon_yes, QZSettings::default_dircon_yes).toBool()) {
        return;
    }

    if (sharedDirconManager) {
        return;
    }

    const int bikeResistanceOffset =
        settings.value(QZSettings::bike_resistance_offset, QZSettings::default_bike_resistance_offset).toInt();
    const double bikeResistanceGain =
        settings.value(QZSettings::bike_resistance_gain_f, QZSettings::default_bike_resistance_gain_f).toDouble();

    qDebug() << "Starting the Dircon endpoint at launch, with no device attached yet";
    shared(nullptr, bikeResistanceOffset, bikeResistanceGain);
}

void DirconManager::releaseShared() {
    if (!sharedDirconManager) {
        return;
    }

    qDebug() << "Releasing the shared Dircon endpoint";
    delete sharedDirconManager.data();
    sharedDirconManager = nullptr;
}

#define DM_CHAR_NOTIF_NOTIF1_OP(UUID, P1, P2, P3)                                                                      \
    QByteArray all##UUID;                                                                                              \
    int rv##UUID = notif##UUID ? notif##UUID->notify(all##UUID) : 0;

#define DM_CHAR_NOTIF_NOTIF2_OP(UUID, P1, P2, P3)                                                                      \
    if (rv##UUID == CN_OK)                                                                                             \
        P1->sendCharacteristicNotification(0x##UUID, all##UUID);

void DirconManager::bikeProvider() {
    // The manager now outlives the bike, so it can tick with nothing attached. Every
    // CharacteristicNotifier dereferences its device, so there is nothing to send
    // until one is bound. The listener and the advertisement stay up regardless -
    // that is the point.
    if (!bt) {
        return;
    }

    QSettings settings;
    bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();

    // If no hub riding frame has been produced for >=1s, force one on the Zwift Play channel.
    if (writeP0003 && notif0004 && writeP0003->hubRidingDataIdleMs() >= 100 && zwift_play_emulator) {
        const QByteArray hubData = writeP0003->buildCurrentHubRidingData();
        notif0004->addAnswer(hubData);
        qDebug() << "Dircon 0003 forced push after idle (0004 notify):" << hubData.toHex(' ');
    }

    DM_CHAR_NOTIF_OP(DM_CHAR_NOTIF_NOTIF1_OP, 0, 0, 0)
    foreach (DirconProcessor *processor, processors) {
        DM_CHAR_NOTIF_OP(DM_CHAR_NOTIF_NOTIF2_OP, processor, 0, 0)
    }
}

const DirconProcessor *DirconManager::serviceInUse() const {
    const DirconProcessor *inUse = processors.value(0);
    for (const DirconProcessor *processor : processors) {
        if (processor->clientsCount() > inUse->clientsCount())
            inUse = processor;
    }
    return inUse;
}

double DirconManager::currentGear() {
    QSettings settings;
    if(settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool() && writeP0003)
        return writeP0003->currentGear();
    else if(bt && bt->deviceType() == BIKE)
        return ((bike*)bt)->gears();
    return 0;
}
