#include "bluetooth.h"
#include "deviceregistry.h"
#include "devices/dyacomodels.h"
#include "homeform.h"
#include <QOperatingSystemVersion>
#include "mywhooshlink.h"
#include <QBluetoothLocalDevice>
#include <QRegularExpression>
#include <QDateTime>
#include <QFile>
#include <memory>
#include <QMetaEnum>
#include <QPointer>

#include <QtXml>
#ifdef Q_OS_ANDROID
#include "androidactivityresultreceiver.h"
#include "keepawakehelper.h"
#include <QAndroidJniObject>
#endif

static void updateDiscoveredDevice(QList<QBluetoothDeviceInfo> &devices, const QBluetoothDeviceInfo &device) {
    QMutableListIterator<QBluetoothDeviceInfo> i(devices);
    while (i.hasNext()) {
        const QBluetoothDeviceInfo existing = i.next();
        if (SAME_BLUETOOTH_DEVICE(existing, device)) {
            if (!device.name().isEmpty() || existing.name().isEmpty()) {
                i.setValue(device);
            } else {
                QBluetoothDeviceInfo updated = existing;
                updated.setCached(device.isCached());
                updated.setRssi(device.rssi());
                updated.setCoreConfigurations(device.coreConfigurations());
                updated.setDeviceUuid(device.deviceUuid());
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                updated.setServiceUuids(device.serviceUuids());
#else
                updated.setServiceUuids(device.serviceUuids().toVector());
#endif
                const QHash<quint16, QByteArray> manufacturerData = device.manufacturerData();
                for (auto it = manufacturerData.cbegin(); it != manufacturerData.cend(); ++it) {
                    updated.setManufacturerData(it.key(), it.value());
                }
                i.setValue(updated);
            }
            return;
        }
    }

    devices.append(device);
}

bluetooth::bluetooth(const discoveryoptions &options)
    : bluetooth(options.logs, options.deviceName, options.noWriteResistance, options.noHeartService,
                options.pollDeviceTime, options.noConsole, options.testResistance, options.bikeResistanceOffset,
                options.bikeResistanceGain, options.startDiscovery) {}

bluetooth::bluetooth(bool logs, const QString &deviceName, bool noWriteResistance, bool noHeartService,
                     uint32_t pollDeviceTime, bool noConsole, bool testResistance, int8_t bikeResistanceOffset,
                     double bikeResistanceGain, bool startDiscovery) {
    QSettings settings;
    bool gymMode = settings.value(QZSettings::gym_mode, QZSettings::default_gym_mode).toBool();
    filterDevice = deviceName;
    this->testResistance = testResistance;
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->pollDeviceTime = pollDeviceTime;
    this->noConsole = noConsole;
    this->logs = logs;
    this->bikeResistanceGain = bikeResistanceGain;
    this->bikeResistanceOffset = bikeResistanceOffset;

    this->useDiscovery = startDiscovery;

    // one timer, so a search started from the home page does not leave a second chain of automatic ones
    rescanTimer.setSingleShot(true);
    connect(&rescanTimer, &QTimer::timeout, this, [this]() {
        nextRescanMs = 0;
        if (!device() && (!discoveryAgent || !discoveryAgent->isActive())) {
            debug(QStringLiteral("BTLE scanning again, no device found yet"));
            this->startDiscovery();
        }
    });
    connect(&heartRateSensorScanTimer, &QTimer::timeout, this, &bluetooth::heartRateSensorScan);

    QString nordictrack_2950_ip =
        settings.value(QZSettings::nordictrack_2950_ip, QZSettings::default_nordictrack_2950_ip).toString();
    QString tdf_10_ip_ctor = settings.value(QZSettings::tdf_10_ip, QZSettings::default_tdf_10_ip).toString();
    QString proform_elliptical_ip_ctor =
        settings.value(QZSettings::proform_elliptical_ip, QZSettings::default_proform_elliptical_ip).toString();
    QString proform_rower_ip_ctor =
        settings.value(QZSettings::proform_rower_ip, QZSettings::default_proform_rower_ip).toString();
    bool waterrower_usb_ctor =
        settings.value(QZSettings::waterrower_usb, QZSettings::default_waterrower_usb).toBool();
    bool fake_bike =
        settings.value(QZSettings::applewatch_fakedevice, QZSettings::default_applewatch_fakedevice).toBool();
    bool fake_treadmill =
    settings.value(QZSettings::fakedevice_treadmill, QZSettings::default_fakedevice_treadmill).toBool();
    bool fakedevice_elliptical_ctor =
        settings.value(QZSettings::fakedevice_elliptical, QZSettings::default_fakedevice_elliptical).toBool();
    bool fakedevice_rower_ctor =
        settings.value(QZSettings::fakedevice_rower, QZSettings::default_fakedevice_rower).toBool();
    bool antbike_ctor = settings.value(QZSettings::antbike, QZSettings::default_antbike).toBool();
    bool android_antbike_ctor =
        settings.value(QZSettings::android_antbike, QZSettings::default_android_antbike).toBool();
    // The 15s discovery watchdog below exists solely to unstick fake/virtual devices
    // (Fake Treadmill/Bike/etc, IP-based trainers) on platforms where the discovery
    // agent's finished() signal never fires (e.g. Waydroid containers without a
    // functional Bluetooth radio). If none of those virtual devices are configured,
    // there is nothing relying on the watchdog, so we leave real discovery alone and
    // let it take as long as it genuinely needs instead of forcing it to end early.
    bool reliesOnFakeOrVirtualDevice = fake_bike || fake_treadmill || fakedevice_elliptical_ctor ||
                                        fakedevice_rower_ctor || !nordictrack_2950_ip.isEmpty() ||
                                        !tdf_10_ip_ctor.isEmpty() || !proform_elliptical_ip_ctor.isEmpty() ||
                                        !proform_rower_ip_ctor.isEmpty() || antbike_ctor || android_antbike_ctor ||
                                        waterrower_usb_ctor;

    if (!gymMode && settings.value(QZSettings::peloton_bike_ocr, QZSettings::default_peloton_bike_ocr).toBool() &&
        !pelotonBike) {
        pelotonBike = new pelotonbike(noWriteResistance, noHeartService);
        emit deviceConnected(QBluetoothDeviceInfo());
        connect(pelotonBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
        connect(pelotonBike, &pelotonbike::debug, this, &bluetooth::debug);
        if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
            emit searchingStop();
        }
        // this signal is not associated to anything in this moment, since the homeform is not loaded yet
        this->signalBluetoothDeviceConnected(pelotonBike);
    }/* else if (fake_bike) {
        fakeBike = new fakebike(noWriteResistance, noHeartService, false);
        emit deviceConnected(QBluetoothDeviceInfo());
        connect(fakeBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
        connect(fakeBike, &fakebike::debug, this, &bluetooth::debug);
        if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
            emit searchingStop();
        }
        // this signal is not associated to anything in this moment, since the homeform is not loaded yet
        this->signalBluetoothDeviceConnected(fakeBike);
        return;
    } else if (fake_treadmill) {
        fakeTreadmill = new faketreadmill(noWriteResistance, noHeartService, false);
        emit deviceConnected(QBluetoothDeviceInfo());
        connect(fakeTreadmill, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
        connect(fakeTreadmill, &faketreadmill::debug, this, &bluetooth::debug);
        if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
            emit searchingStop();
        }
        // this signal is not associated to anything in this moment, since the homeform is not loaded yet
        this->signalBluetoothDeviceConnected(fakeBike);
        return;
    }*/

#ifdef TEST
    schwinnIC4Bike = (schwinnic4bike *)new bike();
    // this signal is not associated to anything in this moment, since the homeform is not loaded yet
    this->signalBluetoothDeviceConnected(schwinnIC4Bike);
    connectedAndDiscovered();
    return;
#endif

    // Discover network equipment independently of BLE, including systems without an adapter.
    dirconDiscovery = new DirconDiscovery(this);
    connect(dirconDiscovery, &DirconDiscovery::deviceDiscovered, this, &bluetooth::deviceFound);
    connect(dirconDiscovery, &DirconDiscovery::deviceDiscovered, this, &bluetooth::onDirconDeviceDiscovered);

    if (!startDiscovery) {
        this->discoveryAgent = nullptr;
        return;
    }

    dirconDiscovery->startDiscovery();

    // Safety net: on some platforms (e.g. Android containers/emulators without a functional
    // Bluetooth adapter, such as Waydroid) the discovery agent's finished()/timeout signal never
    // fires even though a discoveryAgent object was created, leaving fake devices (Fake
    // Treadmill/Bike/etc) stuck forever waiting for a scan that will never complete. finished()
    // guards against being invoked twice, so this is a no-op once the real signal has fired.
    // Only armed when a fake/virtual device is actually configured: real hardware users have
    // nothing depending on this fallback, so we don't risk cutting a genuine (if slow) scan short.
    // It is also how long a fake device waits for the DirCon machine chosen in the settings (finished() does not make
    // it before that), with or without an adapter.
    if (reliesOnFakeOrVirtualDevice) {
        connect(&discoveryTimeout, &QTimer::timeout, this, &bluetooth::finished);
        discoveryTimeout.setSingleShot(true);
        discoveryTimeout.start(15000);
    }

#if !defined(WIN32) && !defined(Q_OS_IOS)
    if (virtualdevice::noBluetoothAdapter()) {
        noPermissionAtStart = virtualdevice::bluetoothPermissionDenied();
        debug(noPermissionAtStart
                  ? QStringLiteral("no Bluetooth: the Nearby devices permission is denied")
                  : QStringLiteral("no bluetooth dongle found!"));
        // Fake and network devices come up in finished(), and without an adapter no scan ever calls it:
        // on Android emulators and Waydroid without Bluetooth the fake device never appeared.
        // No Bluetooth accessory can be found either, so finished() does not wait for one.
        // Queued, as for the scan error below: finished() must run once the app has connected to our signals
        if (reliesOnFakeOrVirtualDevice) {
            forceHeartBeltOffForTimeout = true;
            QMetaObject::invokeMethod(this, &bluetooth::finished, Qt::QueuedConnection);
        }
    } else

#endif
    {
        // Create a discovery agent and connect to its signals
        discoveryAgent = new QBluetoothDeviceDiscoveryAgent(this);
        connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, &bluetooth::deviceDiscovered);

#if (QT_VERSION >= QT_VERSION_CHECK(5, 12, 0))
        connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceUpdated, this, &bluetooth::deviceUpdated);

#endif
        connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::canceled, this, &bluetooth::canceled);
#ifndef Q_OS_WIN
        connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished, this, &bluetooth::finished);
#else
        // finished() would start the search again and again
        connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished, this,
                &bluetooth::stopWaitingForAccessories);
#endif
#ifdef Q_OS_ANDROID
        // With Bluetooth off the scan fails at once and finished() never comes, so the rescan loop
        // in finished() never started: the equipment was not found until the user tapped the
        // Bluetooth icon or restarted the app. Treat this failure as an empty scan.
        // Android only: on iOS every new scan may show the system "Turn On Bluetooth" alert again.
#if (QT_VERSION >= QT_VERSION_CHECK(6, 2, 0))
        connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this,
#else
        connect(discoveryAgent, QOverload<QBluetoothDeviceDiscoveryAgent::Error>::of(&QBluetoothDeviceDiscoveryAgent::error), this,
#endif
                [this](QBluetoothDeviceDiscoveryAgent::Error error) {
                    debug(QStringLiteral("BTLE scanning error ") + QString::number(error) + QStringLiteral(" ") +
                          discoveryAgent->errorString());
                    if (error == QBluetoothDeviceDiscoveryAgent::PoweredOffError) {
                        // Qt drops this start before it reaches Android: it is not one of the 5 per 30 s,
                        // or searchNow() would postpone the scan when Bluetooth is switched on
                        if (!scanStartsMs.isEmpty())
                            scanStartsMs.removeLast();
                        if (!bluetoothOffPoll.isActive())
                            bluetoothOffPoll.start();
                        finished();
                    }
                },
                // start() reports the error from inside itself, the first time in this constructor:
                // finished() must run once the app has connected to our signals
                Qt::QueuedConnection);
        // ...and scan as soon as Bluetooth is switched on, rather than at the next rescan (up to 60 s later)
        auto bluetoothSwitchedOn = [this]() {
            bluetoothOffPoll.stop();
            if (device() || !discoveryAgent || discoveryAgent->isActive())
                return;
            debug(QStringLiteral("BTLE scanning, Bluetooth switched on"));
            searchNow();
        };
        QBluetoothLocalDevice *localDevice = new QBluetoothLocalDevice(this);
        connect(localDevice, &QBluetoothLocalDevice::hostModeStateChanged, this,
                [bluetoothSwitchedOn](QBluetoothLocalDevice::HostMode mode) {
                    if (mode != QBluetoothLocalDevice::HostPoweredOff)
                        bluetoothSwitchedOn();
                });
        // Qt 5 learns about Bluetooth only from the scan mode broadcast, and switching Bluetooth on
        // from the quick settings may never send one: then the equipment was found only at the next
        // rescan. So the adapter is also asked directly, by the same check that start() makes.
        bluetoothOffPoll.setInterval(2000);
        connect(&bluetoothOffPoll, &QTimer::timeout, this, [this, bluetoothSwitchedOn]() {
            if (device()) {
                bluetoothOffPoll.stop();
                return;
            }
            QAndroidJniObject adapter = QAndroidJniObject::callStaticObjectMethod(
                "android/bluetooth/BluetoothAdapter", "getDefaultAdapter", "()Landroid/bluetooth/BluetoothAdapter;");
            if (adapter.isValid() && adapter.callMethod<jint>("getState") == 12) // BluetoothAdapter.STATE_ON
                bluetoothSwitchedOn();
        });
#endif
        // Start a discovery
#ifndef Q_OS_WIN
        discoveryAgent->setLowEnergyDiscoveryTimeout(10000);
#endif
        this->startDiscovery();
    }
}

bluetooth::~bluetooth() {

    /*if(device())
    {
        device()->disconnectBluetooth();
    }*/
}

void bluetooth::signalBluetoothDeviceConnected(bluetoothdevice *b) { emit this->bluetoothDeviceConnected(b); }

void bluetooth::onHomeformReady() {
    homeformLoaded = true;
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    // On a desktop the devices found before this were only collected (deviceDiscovered()). On Windows Qt reports
    // a device as found only once and the search is not started again when it ends, so they are gone through now:
    // one call goes through the whole list
    if (!devices.isEmpty()) {
        QTimer::singleShot(0, this, [this]() {
            if (!device() && !devices.isEmpty()) {
                const QBluetoothDeviceInfo found = devices.constLast(); // a copy: the call changes the list
                deviceDiscovered(found);
            }
        });
    }
#endif
#ifndef Q_OS_IOS
    if (useDiscovery && !gymModeEnabled() &&
        !QSettings().value(QZSettings::volava_usb_serialport,
                           QZSettings::default_volava_usb_serialport).toString().trimmed().isEmpty()) {
        // Also runs when the constructor found no Bluetooth adapter.
        QTimer::singleShot(0, this, &bluetooth::startDiscovery);
    }
#endif
#ifdef Q_OS_ANDROID
    // Only the bonded Coach S fast path needs this: it can complete inside
    // bluetooth's constructor, before homeform connects to deviceConnected.
    // Normal discovery retains its original startup path.
    if (coachSDirectPendingHomeform) {
        coachSDirectPendingHomeform = false;
        QTimer::singleShot(0, this, &bluetooth::startDiscovery);
    }
#endif
    QTimer::singleShot(0, this, &bluetooth::makeFakeDeviceAtStart);
    // the DirCon machine chosen in the settings was found while the main page was loading
    QTimer::singleShot(0, this, [this]() {
        if (!device() && dirconDiscovery && !dirconDiscovery->findDeviceByName(filterDevice).displayName.isEmpty())
            onDirconDeviceDiscovered(filterDevice);
    });
}

bool bluetooth::fakeDeviceOn() const {
    QSettings settings;
    return settings.value(QZSettings::applewatch_fakedevice, QZSettings::default_applewatch_fakedevice).toBool() ||
           settings.value(QZSettings::fakedevice_elliptical, QZSettings::default_fakedevice_elliptical).toBool() ||
           settings.value(QZSettings::fakedevice_rower, QZSettings::default_fakedevice_rower).toBool() ||
           settings.value(QZSettings::fakedevice_treadmill, QZSettings::default_fakedevice_treadmill).toBool();
}

bool bluetooth::fakeDeviceWaitsForDircon() const {
    return !discoveryFinishedHandled && filterDevice.contains(QStringLiteral("(DirCon)"));
}

void bluetooth::makeFakeDeviceAtStart() {
    // the DirCon machine chosen in the settings comes first: finished() makes the fake device if it does not show up
    if (device() || !fakeDeviceOn() || fakeDeviceWaitsForDircon())
        return;

    // The usual chain: with a sensor or controller on in the settings and not found yet it makes nothing, and
    // the fake device comes with a later device found or at the end of the search, as before
    searchBesideDevice = true;
    deviceDiscovered(QBluetoothDeviceInfo());
    searchBesideDevice =
        fakeBike || fakeElliptical || fakeRower || fakeTreadmill || wahooDirconBike || wahooDirconTreadmill;
    // the network search has nothing to look for any more: it could connect a second machine
    if (searchBesideDevice && dirconDiscovery)
        dirconDiscovery->stopDiscovery();
}

bool bluetooth::connectMoxyOrCoreSensor(const QBluetoothDeviceInfo &b) {
    if (b.name().toUpper().startsWith(QStringLiteral("MOXY6")) && !moxy5Sensor) {
        // *** SPECIAL DEVICE ****
        moxy5Sensor = new moxy5sensor();
        connect(moxy5Sensor, &moxy5sensor::debug, this, &bluetooth::debug);
        moxy5Sensor->deviceDiscovered(b);
        return true;
    }
    if (b.name().toUpper().startsWith(QStringLiteral("CORE ")) && !coreSensor) {
        // *** SPECIAL DEVICE ****
        coreSensor = new coresensor();
        connect(coreSensor, &coresensor::debug, this, &bluetooth::debug);
        coreSensor->deviceDiscovered(b);
        connect(coreSensor, &coresensor::coreBodyTemperatureChanged, this->device(), &bluetoothdevice::coreBodyTemperature);
        connect(coreSensor, &coresensor::skinTemperatureChanged, this->device(), &bluetoothdevice::skinTemperature);
        connect(coreSensor, &coresensor::heatStrainIndexChanged, this->device(), &bluetoothdevice::heatStrainIndex);
        connect(coreSensor, &coresensor::isCelsiusChanged, this->device(), &bluetoothdevice::coreTemperatureCelsius);
        return true;
    }
    return false;
}

void bluetooth::stopWaitingForAccessories() {
    if (device())
        return;
    // the DirCon machine chosen in the settings, if it was waiting for them
    if (homeformLoaded && !onlyDiscover && !gymModeEnabled() && tryConnectSelectedDirconDevice())
        return;
    if (devices.isEmpty())
        return;
    debug(QStringLiteral("BTLE search over, not waiting for sensors and controllers any more"));
    forceHeartBeltOffForTimeout = true;
    // one call goes through the whole list
    const QBluetoothDeviceInfo found = devices.constLast(); // a copy: the call changes the list
    deviceDiscovered(found);
}

void bluetooth::finished() {
    // discoveryTimeout may end up here in the middle of a scan
    bool deviceListScanEnded = false;
    if (!discoveryAgent || !discoveryAgent->isActive()) {
        deviceListScanEnded = deviceListScan;
        deviceListScan = false;
    }
    // the search of an opened list with a device connected only fills the list: the fake device below
    // would take the devices it found through the connection chain
    const bool onlyFillTheList = deviceListScanEnded && device();
#ifndef Q_OS_IOS
    if (volavaUsbBike) {
        // USB may already be streaming when the optional accessory scan ends.
        if (!onlyFillTheList && volavaUsbBike->connected())
            connectedAndDiscovered();
        return;
    }
#endif
    // DIRCON can be discovered before or after the BLE scan completes.
    if (!device() && tryConnectSelectedDirconDevice())
        return;

    // The fake device waits for the DirCon machine chosen in the settings until discoveryTimeout, not only until the end
    // of the Bluetooth search: with Bluetooth off, or without an adapter, that comes at once
    if (!device() && fakeDeviceOn() && fakeDeviceWaitsForDircon() && discoveryTimeout.isActive())
        return;

    if (discoveryFinishedHandled) {
        // The bookkeeping below runs once, but scanning has to go on until the equipment shows up:
        // otherwise discovery stopped for good about 20 s after launch, and equipment that was
        // rebooting or still held by the previous app session was never found again.
        // The pause grows from 3 s to 60 s and scanning gives up after 10 minutes (the device list
        // refresh and the Bluetooth icon on the home page start it again), so an app left open
        // without equipment does not scan for hours.
        // With Bluetooth off a rescan only fails again: bluetoothOffPoll starts the search once it
        // is on, and the 10 minutes are counted from then
        if (bluetoothOffPoll.isActive()) {
            nextRescanMs = 0;
            return;
        }
        if (!device()) {
            // from the second search on: it doesn't wait for the accessories before it connects a machine
            if (!gymModeEnabled() && !ftmsMachineChosen()) {
                const QStringList ftmsAddresses = ftmsAdvertisers();
                if (!ftmsAddresses.isEmpty()) // for the log: "Found new device" has the first one of each list
                    debug(QStringLiteral("FTMS advertised by ") + ftmsAddresses.join(QStringLiteral(", ")));
                // not filterDevice: the wizard may have saved another one since the start
                const QString name = unknownFtmsMachine(
                    devices, QSettings().value(QZSettings::filter_device, QZSettings::default_filter_device).toString(),
                    ftmsAddresses, strongestRssi);
                if (!name.isEmpty())
                    emit unknownFtmsMachineFound(name);
            }
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (!rescanStartedMs)
                rescanStartedMs = now;
            // the Gym mode window is open: the user waits there for the trainer, the search goes on
            // with pauses of at most 10 s (the window restarted it every 10 s on its own before)
            if (!gymModeWindowOpen && now - rescanStartedMs > 10 * 60 * 1000) {
                debug(QStringLiteral("BTLE scanning stopped, no device found in 10 minutes"));
                nextRescanMs = 0;
                rescanStopped = true;
                return;
            }
            const int delayMs = qMin(3000 << qMin(rescanCount, 5), gymModeWindowOpen ? 10000 : 60000);
            rescanCount++;
            nextRescanMs = now + delayMs;
            rescanTimer.start(delayMs);
        }
        return;
    }
    discoveryFinishedHandled = true;
    discoveryTimeout.stop();

    debug(QStringLiteral("BTLE scanning finished"));

    QSettings settings;
    bool antbike =
        settings.value(QZSettings::antbike, QZSettings::default_antbike).toBool();
    bool android_antbike =
        settings.value(QZSettings::android_antbike, QZSettings::default_android_antbike).toBool();
    QString nordictrack_2950_ip =
        settings.value(QZSettings::nordictrack_2950_ip, QZSettings::default_nordictrack_2950_ip).toString();
    QString tdf_10_ip = settings.value(QZSettings::tdf_10_ip, QZSettings::default_tdf_10_ip).toString();
    QString proform_elliptical_ip = settings.value(QZSettings::proform_elliptical_ip, QZSettings::default_proform_elliptical_ip).toString();
    QString proform_rower_ip = settings.value(QZSettings::proform_rower_ip, QZSettings::default_proform_rower_ip).toString();
    bool fake_bike =
        settings.value(QZSettings::applewatch_fakedevice, QZSettings::default_applewatch_fakedevice).toBool();
    bool fakedevice_elliptical =
        settings.value(QZSettings::fakedevice_elliptical, QZSettings::default_fakedevice_elliptical).toBool();
    bool fakedevice_rower = settings.value(QZSettings::fakedevice_rower, QZSettings::default_fakedevice_rower).toBool();
    bool fakedevice_treadmill =
        settings.value(QZSettings::fakedevice_treadmill, QZSettings::default_fakedevice_treadmill).toBool();
    bool waterrower_usb = settings.value(QZSettings::waterrower_usb, QZSettings::default_waterrower_usb).toBool();
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    QString ftmsAccessoryName =
        settings.value(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name).toString();
    bool csc_as_bike =
        settings.value(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike).toBool();
    bool csc_as_treadmill =
        settings.value(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill)
            .toBool();
    const QString speedSensorName =
        settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    const bool speed_sensor_as_bike =
        settings.value(QZSettings::speed_sensor_as_bike, QZSettings::default_speed_sensor_as_bike).toBool() &&
        !speedSensorName.isEmpty() && !speedSensorName.startsWith(QStringLiteral("Disabled"));
    bool power_as_bike =
        settings.value(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike).toBool();
    bool power_as_treadmill =
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();
    QString cscName =
        settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString();
    QString powerSensorName =
        settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString();
    QString eliteRizerName =
        settings.value(QZSettings::elite_rizer_name, QZSettings::default_elite_rizer_name).toString();
    QString eliteSterzoSmartName =
        settings.value(QZSettings::elite_sterzo_smart_name, QZSettings::default_elite_sterzo_smart_name).toString();
    bool cscFound = speed_sensor_as_bike ? (cscName.isEmpty() || cscName.startsWith(QStringLiteral("Disabled")) || cscName == speedSensorName)
                                       : (cscName.startsWith(QStringLiteral("Disabled")) && !csc_as_bike && !csc_as_treadmill);
    const bool speedSensorFound = !speed_sensor_as_bike || speedSensorAvaiable();
    bool powerSensorFound =
        powerSensorName.startsWith(QStringLiteral("Disabled")) && !power_as_bike && !power_as_treadmill;
    bool eliteRizerFound = eliteRizerName.startsWith(QStringLiteral("Disabled"));
    bool eliteSterzoSmartFound = eliteSterzoSmartName.startsWith(QStringLiteral("Disabled"));
    bool heartRateBeltFound = heartRateBeltName.startsWith(QStringLiteral("Disabled"));
    bool ftmsAccessoryFound = ftmsAccessoryName.startsWith(QStringLiteral("Disabled"));
    bool ss2k_peloton = settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool();

    if (ss2k_peloton)
        ftmsAccessoryFound = true;

    // since i can have multiple fanfit i can't wait more because i don't have the full list of the fanfit
    // devices connected to QZ. edit: let's wait at the last one item
    bool fitmetriaFanfitFound =
        !settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable).toBool();

    bool zwiftDeviceFound =
        !settings.value(QZSettings::zwift_click, QZSettings::default_zwift_click).toBool() && !settings.value(QZSettings::zwift_play, QZSettings::default_zwift_play).toBool();

    bool sramDeviceFound = !settings.value(QZSettings::sram_axs_controller, QZSettings::default_sram_axs_controller).toBool();
    bool shimanoDi2DeviceFound = !settings.value(QZSettings::shimano_di2_controller, QZSettings::default_shimano_di2_controller).toBool();

    bool cycplusBC2DeviceFound =
        !settings.value(QZSettings::cycplus_bc2_controller, QZSettings::default_cycplus_bc2_controller).toBool();

    bool thinkriderDeviceFound = !settings.value(QZSettings::thinkrider_controller, QZSettings::default_thinkrider_controller).toBool();

    // before the fake and network devices below: they are tried once, and would wait for the sensor again
    if (!device() &&
        ((!heartRateBeltFound && !heartRateBeltAvaiable()) || (!ftmsAccessoryFound && !ftmsAccessoryAvaiable()) ||
        (!cscFound && !cscSensorAvaiable()) || !speedSensorFound || (!powerSensorFound && !powerSensorAvaiable()) ||
        (!eliteRizerFound && !eliteRizerAvaiable()) || (!eliteSterzoSmartFound && !eliteSterzoSmartAvaiable()) ||
        (!fitmetriaFanfitFound && !fitmetriaFanfitAvaiable()) ||
        (!zwiftDeviceFound && !zwiftDeviceAvaiable()) ||
        (!sramDeviceFound && !sramDeviceAvaiable()) ||
        (!shimanoDi2DeviceFound && !shimanoDi2DeviceAvaiable()) ||
        (!cycplusBC2DeviceFound && !cycplusBC2DeviceAvaiable()) ||
        (!thinkriderDeviceFound && !thinkriderDeviceAvaiable()))) {

        // force heartRateBelt off
        forceHeartBeltOffForTimeout = true;
    }

    // wifi devices on windows
    if (!onlyFillTheList && (!nordictrack_2950_ip.isEmpty() || !tdf_10_ip.isEmpty() || fake_bike || fakedevice_elliptical || fakedevice_rower || fakedevice_treadmill || !proform_elliptical_ip.isEmpty() || !proform_rower_ip.isEmpty() || antbike || android_antbike || waterrower_usb)) {
        // faking a bluetooth device for non-BLE devices
        qDebug() << "faking a bluetooth device for non-BLE device";
        deviceDiscovered(QBluetoothDeviceInfo());
    }

    if (device()) {
        qDebug() << QStringLiteral("bluetooth::finished but discoveryAgent is not active");
        return;
    }

    const QString manualDevice =
        settings.value(QZSettings::filter_device, QZSettings::default_filter_device).toString();
    if (!onlyDiscover && !gymModeEnabled() &&
        manualDevice.compare(QZSettings::default_filter_device, Qt::CaseInsensitive) != 0) {
        emit manualDeviceNotFound(manualDevice);
    }

    this->startDiscovery();
}

bool bluetooth::isSearching() const { return discoveryAgent && discoveryAgent->isActive(); }

// Drops the scan starts that have left the window the Android limit counts
void bluetooth::pruneScanStarts(qint64 now) {
    while (!scanStartsMs.isEmpty() && now - scanStartsMs.first() > scanStartWindowMs)
        scanStartsMs.removeFirst();
}

int bluetooth::searchNow() {
    if (!useDiscovery || !discoveryAgent || device())
        return 0;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    rescanCount = 0;
    rescanStartedMs = now;
    rescanStopped = false;
    if (discoveryAgent->isActive())
        return 0;

    pruneScanStarts(now);
    // Android 7.0 and later ignore the 6th scan start in 30 s. 4 leaves room for an automatic search.
    // Instead of a search that would find nothing, the next one is due when a start leaves the 30 s window.
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion::AndroidNougat && scanStartsMs.size() >= 4) {
        const qint64 waitMs = scanStartWindowMs - (now - scanStartsMs.at(scanStartsMs.size() - 4)) + 500;
        nextRescanMs = now + waitMs;
        rescanTimer.start(int(waitMs));
        debug(QStringLiteral("BTLE scanning on request postponed by the Android limit"));
        return int((waitMs + 999) / 1000);
    }

    rescanTimer.stop();
    nextRescanMs = 0;
    debug(QStringLiteral("BTLE scanning on request"));
    startDiscovery();
    return 0;
}

void bluetooth::searchForDeviceList() {
    if (!useDiscovery || !discoveryAgent)
        return;
    if (discoveryAgent->isActive()) {
        // connecting the machine during this Bluetooth search stopped the network one, and the list needs it
        if (searchBesideDevice && dirconDiscovery)
            dirconDiscovery->startDiscovery();
        return;
    }

    if (!device()) {
        searchNow();
        return;
    }

    // Android 7.0 and later ignore the 6th scan start in 30 s, and the list already shows the last search.
    // 4 leaves room for an automatic search (a trainer lost meanwhile), as in searchNow()
    pruneScanStarts(QDateTime::currentMSecsSinceEpoch());
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion::AndroidNougat && scanStartsMs.size() >= 4) {
        debug(QStringLiteral("BTLE scanning for the device list skipped by the Android limit"));
        return;
    }

    debug(QStringLiteral("BTLE scanning for the device list"));
    deviceListScan = true;
    startDiscovery();
}

BLUETOOTH_TYPE bluetooth::recognizedMachine(const QString &name) const {
    for (const QBluetoothDeviceInfo &b : devices) {
        if (b.name() == name) {
            const DeviceRegistry::Entry *entry = DeviceRegistry::match(b);
            return entry ? entry->type : UNKNOWN;
        }
    }
    return UNKNOWN;
}

#ifdef Q_OS_ANDROID
bool bluetooth::tryConnectBondedCoachS() {
    if (coachSDirectAttempted || onlyDiscover || gymModeEnabled() ||
        !useDiscovery || device()) {
        return false;
    }

    QSettings settings;
    if (!settings.value(QZSettings::bh_spada_2, QZSettings::default_bh_spada_2).toBool())
        return false;

    const QString selectedName = filterDevice.trimmed();
    const bool coachSSelected =
        selectedName.compare(QStringLiteral("COACH S"), Qt::CaseInsensitive) == 0 ||
        selectedName.startsWith(QStringLiteral("COACH S "), Qt::CaseInsensitive);
    if (!coachSSelected) return false;

    // Connect only to the exact saved, explicitly selected Coach S. Never
    // use this optimisation for another device or an arbitrary cached MAC.
    const QString savedName = settings.value(
        QZSettings::bluetooth_lastdevice_name,
        QZSettings::default_bluetooth_lastdevice_name).toString();
    if (savedName.compare(selectedName, Qt::CaseInsensitive) != 0)
        return false;

    const QBluetoothAddress address(settings.value(
        QZSettings::bluetooth_lastdevice_address,
        QZSettings::default_bluetooth_lastdevice_address).toString());
    if (address.isNull()) return false;

    const QBluetoothLocalDevice localDevice;
    if (localDevice.pairingStatus(address) == QBluetoothLocalDevice::Unpaired) {
        debug(QStringLiteral("Coach S saved address is not bonded; using discovery"));
        return false;
    }

    if (!homeformLoaded) {
        // The direct SPP connection can succeed before the QML/UI connects
        // to deviceConnected(). Defer this *Coach S-specific* operation
        // instead of changing the scan lifecycle of all other devices.
        coachSDirectPendingHomeform = true;
        debug(QStringLiteral("Coach S bonded direct SPP deferred until UI ready"));
        return true;
    }

    coachSDirectAttempted = true;
    coachSDirectInProgress = true;
    const QBluetoothDeviceInfo info(address, savedName, 0);
    debug(QStringLiteral("Coach S bonded direct SPP attempt (no device scan): ") +
          address.toString());
    kettlerCoachRower = new kettlercoachrower(noWriteResistance, noHeartService);
    emit deviceConnected(info);
    connect(kettlerCoachRower, &bluetoothdevice::connectedAndDiscovered,
            this, &bluetooth::connectedAndDiscovered);
    connect(kettlerCoachRower, &kettlercoachrower::debug, this, &bluetooth::debug);
    connect(kettlerCoachRower, &kettlercoachrower::disconnected,
            this, &bluetooth::restart, Qt::QueuedConnection);
    this->stopDiscovery();
    const QPointer<kettlercoachrower> trackedRower(kettlerCoachRower);
    kettlerCoachRower->connectToBondedDevice(info);
    this->signalBluetoothDeviceConnected(kettlerCoachRower);

    // SDP/Android socket operations can hang without reporting an error.
    // An uncompleted handshake/telemetry must fall back to normal discovery.
    QTimer::singleShot(15000, this, [this, trackedRower]() {
        if (coachSDirectInProgress && trackedRower &&
            trackedRower == kettlerCoachRower) {
            debug(QStringLiteral("Coach S direct connection timed out; falling back to discovery"));
            coachSDirectInProgress = false;
            restart();
        }
    });
    return true;
}
#endif

void bluetooth::startDiscovery() {
    if (!this->useDiscovery)
        return;

#ifndef Q_OS_IOS
    const QString volavaPort = QSettings().value(QZSettings::volava_usb_serialport,
                                                QZSettings::default_volava_usb_serialport).toString().trimmed();
    if (!volavaPort.isEmpty() && !onlyDiscover && !gymModeEnabled() && !device()) {
        // Do not wait for a BLE advertisement, scan completion or even a Bluetooth adapter.
        // homeform must have connected its signals before we announce the bike.
        if (!homeformLoaded)
            return;
        stopDiscovery();
        debug(QStringLiteral("Volava USB: starting configured serial driver independently of BLE: ") + volavaPort);
        const QBluetoothDeviceInfo serialDevice;
        volavaUsbBike = new volavausbbike(volavaPort, noHeartService, bikeResistanceOffset, bikeResistanceGain);
        connect(volavaUsbBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
        connect(volavaUsbBike, &volavausbbike::debug, this, &bluetooth::debug);
        emit deviceConnected(serialDevice);
        volavaUsbBike->deviceDiscovered(serialDevice);
        emit searchingStop();
        signalBluetoothDeviceConnected(volavaUsbBike);
    }
    // With USB active, keep BLE discovery available for accessories, not another trainer.
    if (!volavaUsbBike)
#endif
    if (dirconDiscovery)
        dirconDiscovery->startDiscovery();

    // An unavailable Bluetooth adapter must not prevent network discovery.
    if (!this->discoveryAgent)
        return;

#ifdef Q_OS_ANDROID
    // A paired Coach S responds to an RFCOMM connection even when it is
    // not discoverable and the console is still in manual/ready mode.
    // On failure restart() performs the normal scan, with this fast path
    // suppressed until a successful connection.
    if (tryConnectBondedCoachS())
        return;
#endif

    // Android 7.0 and later ignore the scan starts after the 5th one in 30 s: searchNow() checks this list.
    // A start while scanning does nothing, so it is not counted.
    if (discoveryAgent && !discoveryAgent->isActive()) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        pruneScanStarts(now);
        scanStartsMs.append(now);
#ifdef Q_OS_WIN
        // a sensor switched on since the last search may be found in this one
        forceHeartBeltOffForTimeout = false;
#endif
    }

#ifndef Q_OS_IOS
    QSettings settings;
    bool technogym_myrun_treadmill_experimental = settings
                                                      .value(QZSettings::technogym_myrun_treadmill_experimental,
                                                             QZSettings::default_technogym_myrun_treadmill_experimental)
                                                      .toBool();
    bool trx_route_key = settings.value(QZSettings::trx_route_key, QZSettings::default_trx_route_key).toBool();
    bool bh_spada_2 = settings.value(QZSettings::bh_spada_2, QZSettings::default_bh_spada_2).toBool();
    bool iconcept_elliptical =
        settings.value(QZSettings::iconcept_elliptical, QZSettings::default_iconcept_elliptical).toBool();

    if (!trx_route_key && !bh_spada_2 && !technogym_myrun_treadmill_experimental && !iconcept_elliptical) {
#endif
        discoveryAgent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
#ifndef Q_OS_IOS
    } else {
        discoveryAgent->start(QBluetoothDeviceDiscoveryAgent::ClassicMethod |
                              QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    }
#endif
}

void bluetooth::stopDiscovery() {
    if (dirconDiscovery)
        dirconDiscovery->stopDiscovery();
    if (this->discoveryAgent)
        this->discoveryAgent->stop();
    else
        qDebug() << "bluetooth::stopDiscovery() called when discoveryAgent is not defined. ";
}

void bluetooth::endDiscovery() {
    rescanTimer.stop();
    discoveryTimeout.stop();
    bluetoothOffPoll.stop();
    heartRateSensorScanTimer.stop();
    sensorSearchWaiting = false;
    // disconnected too, not only stopped: a device found just before is still on its way as a queued event
    stopHeartRateBeltDiscovery();
    if (dirconDiscovery)
        dirconDiscovery->disconnect(this);
    if (discoveryAgent)
        discoveryAgent->disconnect(this);
    stopDiscovery();
}

void bluetooth::canceled() {
    debug(QStringLiteral("BTLE scanning stops"));
    deviceListScan = false;

    emit searchingStop();
}

void bluetooth::debug(const QString &text) {
    if (logs) {

        qDebug() << text;
    }
}

bool bluetooth::tryConnectSelectedDirconDevice() {
    if (!dirconDiscovery || filterDevice.isEmpty() || !filterDevice.contains(QStringLiteral("(DirCon)"))) {
        return false;
    }

    const DirconDeviceInfo deviceInfo = dirconDiscovery->findDeviceByName(filterDevice);
    if (deviceInfo.displayName.isEmpty()) {
        qDebug() << "bluetooth::tryConnectSelectedDirconDevice() DirCon device not found:" << filterDevice;
        return false;
    }

    connectDirconDevice(deviceInfo);
    return true;
}

void bluetooth::connectDirconDevice(const DirconDeviceInfo &deviceInfo) {
    qDebug() << "bluetooth::connectDirconDevice() Found DirCon device:"
             << "name:" << deviceInfo.name
             << "address:" << deviceInfo.address
             << "port:" << deviceInfo.port
             << "isTreadmill:" << deviceInfo.isTreadmill;

    if (!searchBesideDevice)
        this->stopDiscovery();
    if (dirconDiscovery) {
        dirconDiscovery->stopDiscovery();
    }

    if (deviceInfo.isTreadmill) {
        if (wahooDirconTreadmill) {
            return;
        }
        wahooDirconTreadmill = new wahoodircontreadmill(deviceInfo, noWriteResistance, noHeartService);
        emit deviceConnected(QBluetoothDeviceInfo());
        connect(wahooDirconTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                &bluetooth::connectedAndDiscovered);
        connect(wahooDirconTreadmill, &wahoodircontreadmill::debug, this, &bluetooth::debug);
        if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
            emit searchingStop();
        }
        this->signalBluetoothDeviceConnected(wahooDirconTreadmill);
        qDebug() << "bluetooth::connectDirconDevice() WahooDirconTreadmill created and connected";
        return;
    }

    if (wahooDirconBike) {
        return;
    }
    wahooDirconBike =
        new wahoodirconbike(deviceInfo, noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
    emit deviceConnected(QBluetoothDeviceInfo());
    connect(wahooDirconBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
    connect(wahooDirconBike, &wahoodirconbike::debug, this, &bluetooth::debug);
    if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
        emit searchingStop();
    }
    this->signalBluetoothDeviceConnected(wahooDirconBike);
    qDebug() << "bluetooth::connectDirconDevice() WahooDirconBike created and connected";
}

void bluetooth::onDirconDeviceDiscovered(const QString &displayName) {
    // a machine is connected already: the network search only fills the device list
    if (device())
        return;
    if (filterDevice.compare(displayName, Qt::CaseInsensitive) != 0)
        return;
    if (!discoveryAgent || !discoveryAgent->isActive())
        tryConnectSelectedDirconDevice();
    else if (homeformLoaded)
        deviceDiscovered(QBluetoothDeviceInfo()); // it knows whether an accessory is still searched for
}

bool bluetooth::gymModeEnabled() const {
    QSettings settings;
    return settings.value(QZSettings::gym_mode, QZSettings::default_gym_mode).toBool();
}

bool bluetooth::cscSensorAvaiable() {

    QSettings settings;
    bool csc_as_bike =
        settings.value(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike).toBool();
    bool csc_as_treadmill =
        settings.value(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill)
            .toBool();
    const QString speedSensorName =
        settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    const bool speed_sensor_as_bike =
        settings.value(QZSettings::speed_sensor_as_bike, QZSettings::default_speed_sensor_as_bike).toBool() &&
        !speedSensorName.isEmpty() && !speedSensorName.startsWith(QStringLiteral("Disabled"));
    QString cscName =
        settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString();

    if ((csc_as_bike || csc_as_treadmill) && !speed_sensor_as_bike) {
        return false;
    }

    for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
        if (!cscName.compare(b.name())) {

            return true;
        }
    }
    return false;
}

bool bluetooth::speedSensorAvaiable() {
    QSettings settings;
    const QString name = settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    if (name.isEmpty() || name.startsWith(QStringLiteral("Disabled")))
        return false;
    for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
        if (b.name().startsWith(name))
            return true;
    }
    return false;
}

bool bluetooth::ftmsAccessoryAvaiable() {

    QSettings settings;
    QString ftmsAccessoryName =
        settings.value(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name).toString();
    bool ss2k_peloton = settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool();
    if (ss2k_peloton)
        return false;

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (!ftmsAccessoryName.compare(b.name())) {

            return true;
        }
    }
    return false;
}

bool bluetooth::fitmetriaFanfitAvaiable() {

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (!b.name().compare("FITFAN-", Qt::CaseInsensitive)) {
            return true;
        } else if (b.name().toUpper().startsWith("HEADWIND ")) {
            return true;
        }
    }
    return false;
}

bool bluetooth::zwiftDeviceAvaiable() {

    uint8_t count = 0;
    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (b.name().toUpper().startsWith("ZWIFT ")) {
            count++;
            if(count >= 2)
                return true;
        }
    }
    return false;
}

bool bluetooth::sramDeviceAvaiable() {

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (b.name().toUpper().startsWith("SRAM ")) {
           return true;
        }
    }
    return false;
}

bool bluetooth::shimanoDi2DeviceAvaiable() {

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (shimanodi2controller::isDi2(b)) {
           return true;
        }
    }
    return false;
}

bool bluetooth::thinkriderDeviceAvaiable() {

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (b.name().toUpper().startsWith("THINK VS") || b.name().toUpper().startsWith("THINKRIDER")) {
           return true;
        }
    }
    return false;
}

bool bluetooth::cycplusBC2DeviceAvaiable() {

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (b.name().toUpper().contains("BC2") ||
            deviceHasService(b, QBluetoothUuid(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")))) {
           return true;
        }
    }
    return false;
}


bool bluetooth::powerSensorAvaiable() {

    QSettings settings;
    bool power_as_bike =
        settings.value(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike).toBool();
    bool power_as_treadmill =
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();
    QString powerSensorName =
        settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString();

    if (power_as_bike || power_as_treadmill) {
        return false;
    }

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (!powerSensorName.compare(b.name())) {

            return true;
        }
    }
    return false;
}

bool bluetooth::eliteRizerAvaiable() {

    QSettings settings;
    QString eliteRizerName =
        settings.value(QZSettings::elite_rizer_name, QZSettings::default_elite_rizer_name).toString();

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (!eliteRizerName.compare(b.name())) {

            return true;
        }
    }
    return false;
}

bool bluetooth::eliteSterzoSmartAvaiable() {

    QSettings settings;
    QString eliteSterzoSmartName =
        settings.value(QZSettings::elite_sterzo_smart_name, QZSettings::default_elite_sterzo_smart_name).toString();

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (!eliteSterzoSmartName.compare(b.name())) {

            return true;
        }
    }
    return false;
}

bool bluetooth::heartRateBeltAvaiable() {

    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    Q_FOREACH (QBluetoothDeviceInfo b, devices) {
        if (!heartRateBeltName.compare(b.name())) {

            return true;
        }
    }
    return false;
}

void bluetooth::setLastBluetoothDevice(const QBluetoothDeviceInfo &b) {
    QSettings settings;
    settings.setValue(QZSettings::bluetooth_lastdevice_name, b.name());
#ifndef Q_OS_IOS
    settings.setValue(QZSettings::bluetooth_lastdevice_address, b.address().toString());
#else
    settings.setValue(QZSettings::bluetooth_lastdevice_address, b.deviceUuid().toString());
#endif
}

// this doesn't work on Windows. So be careful!
bool bluetooth::deviceHasService(const QBluetoothDeviceInfo &device, QBluetoothUuid service) {
    foreach(QBluetoothUuid s, device.serviceUuids()) {
        if(s == service) {
            return true;
        }
    }
    return false;
}

QString bluetooth::deviceAddress(const QBluetoothDeviceInfo &b) {
    return b.address().isNull() ? b.deviceUuid().toString() : b.address().toString();
}

bool bluetooth::advertisesFitnessMachine(const QList<QBluetoothUuid> &services) {
    // not Running Speed and Cadence: a heart rate strap that also measures running pace may advertise it
    const QList<QBluetoothUuid> machineServices = {
        QBluetoothUuid(quint16(0x1826)), // Fitness Machine (FTMS)
        QBluetoothUuid(QBluetoothUuid::CyclingPower),
        QBluetoothUuid(QBluetoothUuid::CyclingSpeedAndCadence),
        QBluetoothUuid(QStringLiteral("CE060000-43E5-11E4-916C-0800200C9A66")), // Concept2 PM5
        QBluetoothUuid(QStringLiteral("0bf669f0-45f2-11e7-9598-0800200c9a66")), // Echelon
    };
    for (const QBluetoothUuid &s : services) {
        if (machineServices.contains(s))
            return true;
    }
    return false;
}

bool bluetooth::advertisesFtms(const QBluetoothDeviceInfo &device, const QStringList &ftmsAddresses) {
    return device.serviceUuids().contains(QBluetoothUuid(quint16(0x1826))) ||
           ftmsAddresses.contains(device.address().toString(), Qt::CaseInsensitive);
}

QStringList bluetooth::ftmsAdvertisers() {
#ifdef Q_OS_ANDROID
    const QString addresses =
        QAndroidJniObject::callStaticObjectMethod("org/qtproject/qt5/android/bluetooth/QtBluetoothLE",
                                                  "fitnessMachineAddresses", "()Ljava/lang/String;")
            .toString();
    return addresses.isEmpty() ? QStringList() : addresses.split(QLatin1Char(','));
#else
    return QStringList();
#endif
}

bool bluetooth::ftmsMachineChosen() {
    QSettings settings;
    return !settings.value(QZSettings::ftms_bike, QZSettings::default_ftms_bike).toString()
                .contains(QZSettings::default_ftms_bike) ||
           !settings.value(QZSettings::ftms_treadmill, QZSettings::default_ftms_treadmill).toString()
                .contains(QZSettings::default_ftms_treadmill) ||
           !settings.value(QZSettings::ftms_rower, QZSettings::default_ftms_rower).toString()
                .contains(QZSettings::default_ftms_rower) ||
           !settings.value(QZSettings::ftms_elliptical, QZSettings::default_ftms_elliptical).toString()
                .contains(QZSettings::default_ftms_elliptical);
}

bool bluetooth::ftmsMachineChosen(const QString &name) {
    if (name.isEmpty())
        return false;
    QSettings settings;
    const QStringList chosen = {
        settings.value(QZSettings::ftms_bike, QZSettings::default_ftms_bike).toString(),
        settings.value(QZSettings::ftms_treadmill, QZSettings::default_ftms_treadmill).toString(),
        settings.value(QZSettings::ftms_rower, QZSettings::default_ftms_rower).toString(),
        settings.value(QZSettings::ftms_elliptical, QZSettings::default_ftms_elliptical).toString(),
    };
    return chosen.contains(name, Qt::CaseInsensitive);
}

void bluetooth::keepStrongestRssi(QHash<QString, qint16> &strongestRssi, const QBluetoothDeviceInfo &device) {
    const qint16 rssi = device.rssi();
    // not measured: 0 in Qt, 127 from the system
    if (rssi >= 0)
        return;
    const QString address = deviceAddress(device);
    if (rssi > strongestRssi.value(address, -128))
        strongestRssi.insert(address, rssi);
}

QString bluetooth::unknownFtmsMachine(const QList<QBluetoothDeviceInfo> &found, const QString &manualDevice,
                                      const QStringList &ftmsAddresses, const QHash<QString, qint16> &strongestRssi) {
    const bool anyDevice = manualDevice.isEmpty() || manualDevice.startsWith(QStringLiteral("Disabled"));
    // the names of QZ's own virtual devices that advertise FTMS (virtualbike.cpp, virtualtreadmill.cpp). On Android
    // the virtual device has the name of the phone, and can't be told from a machine
    const QStringList virtualDevices = {QStringLiteral("QZ"), QStringLiteral("QZPI"),
                                        QStringLiteral("QZ SMART TRAINER"), QStringLiteral("DomyosBridge")};
    // a resistance motor for a bike, not a machine: its name by default, and the one chosen in the settings
    const QStringList accessories = {
        QStringLiteral("SmartSpin2k"),
        QSettings().value(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name).toString()};
    QString name;
    qint16 strongest = 0;
    for (const QBluetoothDeviceInfo &b : found) {
        const qint16 rssi = strongestRssi.value(deviceAddress(b), b.rssi());
        // weaker ones are someone else's machine; one not measured at all (0, 127) may not be near, as the devices
        // Linux only remembers
        if (b.name().trimmed().isEmpty() || !advertisesFtms(b, ftmsAddresses) || rssi < unknownFtmsMinRssi ||
            rssi >= 0 || virtualDevices.contains(b.name(), Qt::CaseInsensitive) ||
            accessories.contains(b.name(), Qt::CaseInsensitive) ||
            (!anyDevice && b.name().compare(manualDevice, Qt::CaseInsensitive)) || DeviceRegistry::match(b))
            continue;
        if (name.isEmpty() || rssi > strongest) {
            name = b.name();
            strongest = rssi;
        }
    }
    return name;
}

// Optimizing this very long function takes clang minutes on one core: in the ThinLTO link on Android, in the compiler
// on iOS. It runs only while searching for devices, so it is not optimized.
#if defined(__clang__)
__attribute__((optnone))
#endif
void bluetooth::deviceDiscovered(const QBluetoothDeviceInfo &device) {

    QSettings settings;

    // Keep the normal BLE accessory scan active when the fitness machine uses DIRCON.
    if (filterDevice.contains(QStringLiteral("(DirCon)"), Qt::CaseInsensitive))
        qDebug() << "bluetooth::deviceDiscovered() scanning BLE accessories for" << filterDevice;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    QString ftmsAccessoryName =
        settings.value(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name).toString();
    bool heartRateBeltFound = heartRateBeltName.startsWith(QStringLiteral("Disabled"));
    bool ftmsAccessoryFound = ftmsAccessoryName.startsWith(QStringLiteral("Disabled"));
    bool sramDeviceFound = !settings.value(QZSettings::sram_axs_controller, QZSettings::default_sram_axs_controller).toBool();
    bool shimanoDi2DeviceFound = !settings.value(QZSettings::shimano_di2_controller, QZSettings::default_shimano_di2_controller).toBool();
    bool zwiftDeviceFound =
        !settings.value(QZSettings::zwift_click, QZSettings::default_zwift_click).toBool() && !settings.value(QZSettings::zwift_play, QZSettings::default_zwift_play).toBool();
    bool cycplusBC2DeviceFound =
        !settings.value(QZSettings::cycplus_bc2_controller, QZSettings::default_cycplus_bc2_controller).toBool();
    bool thinkriderDeviceFound = !settings.value(QZSettings::thinkrider_controller, QZSettings::default_thinkrider_controller).toBool();
    bool fitmetriaFanfitFound =
        !settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable).toBool();
    bool toorx_ftms = settings.value(QZSettings::toorx_ftms, QZSettings::default_toorx_ftms).toBool();
    bool toorx_ftms_treadmill =
        settings.value(QZSettings::toorx_ftms_treadmill, QZSettings::default_toorx_ftms_treadmill).toBool();
    bool flow_fitness_runner_dtm2000i =
        settings.value(QZSettings::flow_fitness_runner_dtm2000i, QZSettings::default_flow_fitness_runner_dtm2000i).toBool();
    bool toorx_bike = DeviceRegistry::toorxBike(settings, toorx_ftms);
    bool snode_bike = settings.value(QZSettings::snode_bike, QZSettings::default_snode_bike).toBool();
    bool fitplus_bike = settings.value(QZSettings::fitplus_bike, QZSettings::default_fitplus_bike).toBool() ||
                        settings.value(QZSettings::virtufit_etappe, QZSettings::default_virtufit_etappe).toBool();
    bool fitshow_rower = settings.value(QZSettings::fitshow_rower, QZSettings::default_fitshow_rower).toBool();
    bool bh_spada_2 = settings.value(QZSettings::bh_spada_2, QZSettings::default_bh_spada_2).toBool();
    bool csc_as_bike =
        settings.value(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike).toBool();
    bool csc_as_treadmill =
        settings.value(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill)
            .toBool();
    const QString speedSensorName =
        settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    const bool speed_sensor_as_bike =
        settings.value(QZSettings::speed_sensor_as_bike, QZSettings::default_speed_sensor_as_bike).toBool() &&
        !speedSensorName.isEmpty() && !speedSensorName.startsWith(QStringLiteral("Disabled"));
    bool power_as_bike =
        settings.value(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike).toBool();
    bool power_as_treadmill =
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();
    QString cscName =
        settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString();
    bool cscFound = speed_sensor_as_bike ? (cscName.isEmpty() || cscName.startsWith(QStringLiteral("Disabled")) || cscName == speedSensorName)
                                       : (cscName.startsWith(QStringLiteral("Disabled")) || csc_as_bike || csc_as_treadmill);
    bool hammerRacerS = settings.value(QZSettings::hammer_racer_s, QZSettings::default_hammer_racer_s).toBool();
    bool flywheel_life_fitness_ic8 =
        settings.value(QZSettings::flywheel_life_fitness_ic8, QZSettings::default_flywheel_life_fitness_ic8).toBool();
    bool life_fitness_ic5 =
        settings.value(QZSettings::life_fitness_ic5, QZSettings::default_life_fitness_ic5).toBool();
    bool technogym_bike =
        settings.value(QZSettings::technogym_bike, QZSettings::default_technogym_bike).toBool();
    QString powerSensorName =
        settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString();
    QString eliteRizerName =
        settings.value(QZSettings::elite_rizer_name, QZSettings::default_elite_rizer_name).toString();
    QString eliteSterzoSmartName =
        settings.value(QZSettings::elite_sterzo_smart_name, QZSettings::default_elite_sterzo_smart_name).toString();
    bool powerSensorFound =
        powerSensorName.startsWith(QStringLiteral("Disabled")) || power_as_bike || power_as_treadmill;
    bool eliteRizerFound = eliteRizerName.startsWith(QStringLiteral("Disabled"));
    bool eliteSterzoSmartFound = eliteSterzoSmartName.startsWith(QStringLiteral("Disabled"));
    bool fake_bike =
        settings.value(QZSettings::applewatch_fakedevice, QZSettings::default_applewatch_fakedevice).toBool();
    bool fakedevice_elliptical =
        settings.value(QZSettings::fakedevice_elliptical, QZSettings::default_fakedevice_elliptical).toBool();
    bool fakedevice_rower = settings.value(QZSettings::fakedevice_rower, QZSettings::default_fakedevice_rower).toBool();
    bool fakedevice_treadmill =
        settings.value(QZSettings::fakedevice_treadmill, QZSettings::default_fakedevice_treadmill).toBool();
    bool pafers_treadmill = settings.value(QZSettings::pafers_treadmill, QZSettings::default_pafers_treadmill).toBool();
    bool pafers_rower = settings.value(QZSettings::pafers_rower, QZSettings::default_pafers_rower).toBool();
    QString proformtdf4ip = settings.value(QZSettings::proformtdf4ip, QZSettings::default_proformtdf4ip).toString();
    QString proformtdf1ip = settings.value(QZSettings::proformtdf1ip, QZSettings::default_proformtdf1ip).toString();
    QString proformtreadmillip =
        settings.value(QZSettings::proformtreadmillip, QZSettings::default_proformtreadmillip).toString();
    bool antbike_setting =
        settings.value(QZSettings::antbike, QZSettings::default_antbike).toBool();
    bool android_antbike_setting =
        settings.value(QZSettings::android_antbike, QZSettings::default_android_antbike).toBool();        
    QString nordictrack_2950_ip =
        settings.value(QZSettings::nordictrack_2950_ip, QZSettings::default_nordictrack_2950_ip).toString();
    QString tdf_10_ip = settings.value(QZSettings::tdf_10_ip, QZSettings::default_tdf_10_ip).toString();
    QString proform_elliptical_ip = settings.value(QZSettings::proform_elliptical_ip, QZSettings::default_proform_elliptical_ip).toString();
    QString proform_rower_ip = settings.value(QZSettings::proform_rower_ip, QZSettings::default_proform_rower_ip).toString();
    QString computrainerSerialPort =
        settings.value(QZSettings::computrainer_serialport, QZSettings::default_computrainer_serialport).toString();
    QString volavaUsbSerialPort =
        settings.value(QZSettings::volava_usb_serialport, QZSettings::default_volava_usb_serialport).toString();
    QString kettlerUsbSerialPort =
        settings.value(QZSettings::kettler_usb_serialport, QZSettings::default_kettler_usb_serialport).toString();
    QString daumSerialPort =
        settings.value(QZSettings::daum_serialport, QZSettings::default_daum_serialport).toString();
    QString freebeatSerialPort =
        settings.value(QZSettings::freebeat_serialport, QZSettings::default_freebeat_serialport).toString();
    QString csaferowerSerialPort = settings.value(QZSettings::csafe_rower, QZSettings::default_csafe_rower).toString();
    bool waterrowerUSBEnabled = settings.value(QZSettings::waterrower_usb, QZSettings::default_waterrower_usb).toBool();
    QString csafeellipticalSerialPort =
        settings.value(QZSettings::csafe_elliptical_port, QZSettings::default_csafe_elliptical_port).toString();
    bool manufacturerDeviceFound = false;
    bool ss2k_peloton = settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool();
    bool pafers_treadmill_bh_iboxster_plus =
        settings
            .value(QZSettings::pafers_treadmill_bh_iboxster_plus, QZSettings::default_pafers_treadmill_bh_iboxster_plus)
            .toBool();
    bool gem_module_inclination =
        settings.value(QZSettings::gem_module_inclination, QZSettings::default_gem_module_inclination).toBool();
    bool iconcept_elliptical =
        settings.value(QZSettings::iconcept_elliptical, QZSettings::default_iconcept_elliptical).toBool();
    bool horizon_treadmill_force_ftms =
        settings.value(QZSettings::horizon_treadmill_force_ftms, QZSettings::default_horizon_treadmill_force_ftms)
            .toBool();
    bool sole_inclination =
        settings.value(QZSettings::sole_treadmill_inclination, QZSettings::default_sole_treadmill_inclination).toBool();
    QString ftms_rower = settings.value(QZSettings::ftms_rower, QZSettings::default_ftms_rower).toString();
    QString ftms_bike = settings.value(QZSettings::ftms_bike, QZSettings::default_ftms_bike).toString();
    QString ftms_treadmill = settings.value(QZSettings::ftms_treadmill, QZSettings::default_ftms_treadmill).toString();
    QString ftms_elliptical = settings.value(QZSettings::ftms_elliptical, QZSettings::default_ftms_elliptical).toString();
    bool saris_trainer = settings.value(QZSettings::saris_trainer, QZSettings::default_saris_trainer).toBool();
    bool iconsole_elliptical = settings.value(QZSettings::iconsole_elliptical, QZSettings::default_iconsole_elliptical).toBool();
    bool iconsole_rower = settings.value(QZSettings::iconsole_rower, QZSettings::default_iconsole_rower).toBool();
    bool trx_route_key = settings.value(QZSettings::trx_route_key, QZSettings::default_trx_route_key).toBool();
#ifndef Q_OS_IOS
    bool trixter_xdream_bike = settings.value(QZSettings::trixter_xdream_bike_enabled, QZSettings::default_trixter_xdream_bike_enabled).toBool();
#endif

    if (!heartRateBeltFound) {

        heartRateBeltFound = heartRateBeltAvaiable();
    }
    if (!fitmetriaFanfitFound) {

        fitmetriaFanfitFound = fitmetriaFanfitAvaiable();
    }
    if (!zwiftDeviceFound) {

        zwiftDeviceFound = zwiftDeviceAvaiable();
    }
    if(!sramDeviceFound) {

        sramDeviceFound = sramDeviceAvaiable();
    }
    if(!shimanoDi2DeviceFound) {

        shimanoDi2DeviceFound = shimanoDi2DeviceAvaiable();
    }
    if(!cycplusBC2DeviceFound) {

        cycplusBC2DeviceFound = cycplusBC2DeviceAvaiable();
    }
    if(!thinkriderDeviceFound) {

        thinkriderDeviceFound = thinkriderDeviceAvaiable();
    }
    if (!ftmsAccessoryFound) {

        ftmsAccessoryFound = ftmsAccessoryAvaiable();
    }
    if (ss2k_peloton) {
        ftmsAccessoryFound = true;
    }
    if (!cscFound) {

        cscFound = cscSensorAvaiable();
    }
    if (!powerSensorFound) {

        powerSensorFound = powerSensorAvaiable();
    }
    if (!eliteRizerFound) {

        eliteRizerFound = eliteRizerAvaiable();
    }
    if (!eliteSterzoSmartFound) {

        eliteSterzoSmartFound = eliteSterzoSmartAvaiable();
    }


#ifndef Q_OS_IOS
    if(!volavaUsbBike && trixter_xdream_bike && !this->trixterXDreambike &&
            (this->trixterXDreambike = trixterxdreambike::tryCreate(noWriteResistance, noHeartService, false))) {
        emit deviceConnected(this->trixterXDreambike->bluetoothDevice);
        connect(this->trixterXDreambike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
        if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
            emit searchingStop();
        }
        this->signalBluetoothDeviceConnected(this->trixterXDreambike);
        return;
    }
#endif

#ifdef Q_OS_IOS
    // Schwinn bikes on iOS allows to be connected to several instances, so in this way
    // QZ will remember the address and will try to connect to it
    QString b =
        settings.value(QZSettings::bluetooth_lastdevice_name, QZSettings::default_bluetooth_lastdevice_name).toString();
    qDebug() << "last device name (IC BIKE workaround)" << b;
    if ((!gymModeEnabled() || !gymModeSessionDevice.isEmpty()) && !schwinnIC4Bike &&
        !b.compare(settings.value(QZSettings::filter_device, QZSettings::default_filter_device).toString()) &&
        (b.toUpper().startsWith("IC BIKE") || b.toUpper().startsWith("C7-"))) {

        // Don't stop discovery here to allow time for accessories (heart rate, power, cadence sensors) to be found
        // Discovery will stop naturally after 10 seconds or when all configured accessories are discovered
        schwinnIC4Bike = new schwinnic4bike(noWriteResistance, noHeartService);
        // stateFileRead();
        QBluetoothDeviceInfo bt;
        bt.setDeviceUuid(QBluetoothUuid(
            settings.value(QZSettings::bluetooth_lastdevice_address, QZSettings::default_bluetooth_lastdevice_address)
                .toString()));
        // set name method doesn't exist
        emit(deviceConnected(bt));
        connect(schwinnIC4Bike, SIGNAL(connectedAndDiscovered()), this, SLOT(connectedAndDiscovered()));
        // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
        connect(schwinnIC4Bike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
        // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
        // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
        qDebug() << "UUID" << bt.deviceUuid();
        schwinnIC4Bike->deviceDiscovered(bt);
        this->signalBluetoothDeviceConnected(schwinnIC4Bike);
        qDebug() << "connecting directly";
    }
#endif

    QVector<quint16> ids = device.manufacturerIds();
    qDebug() << "manufacturerData" << ids;
    foreach (quint16 id, ids) {
        qDebug() << id << device.manufacturerData(id).toHex(' ');

#ifdef Q_OS_ANDROID
        // yesoul bike on android 13 doesn't send anymore the name
        if (device.name().count() == 0 && id == yesoulbike::manufacturerDataId &&
            device.manufacturerData(id).startsWith(
                QByteArray((const char *)yesoulbike::manufacturerData, yesoulbike::manufacturerDataSize))) {
            qDebug() << "yesoulBikeFromManufacturerData forcing!";
            QBluetoothDeviceInfo manufacturerDevice(device.address(), yesoulbike::bluetoothName,
                                                    device.majorDeviceClass());

            updateDiscoveredDevice(devices, manufacturerDevice);
            manufacturerDeviceFound = true;
        }
#endif
    }

    if (manufacturerDeviceFound == false) {
        updateDiscoveredDevice(devices, device);
        keepStrongestRssi(strongestRssi, device);
    }

    emit deviceFound(device.name());
    qDebug() << QStringLiteral("Found new device: ") << device.name() << QStringLiteral(" (") << device.address().toString() <<
          ')' << " " << device.majorDeviceClass() << QStringLiteral(":") << device.minorDeviceClass() << device.serviceUuids()
#if defined(Q_OS_DARWIN) || defined(Q_OS_IOS)
            << device.deviceUuid();
#endif
    ;

    // not required for mobile I guess
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    if(!homeformLoaded) {
        qDebug() << "homeform not yet loaded";
        return;
    }
#endif    

    if (onlyDiscover)
        return;
#ifndef Q_OS_IOS
    // The advertisements have been collected above for accessory discovery.
    // Never instantiate a second primary machine over the configured USB bike.
    if (volavaUsbBike)
        return;
#endif

    // Below a device found is connected, and the chain checks only its own type: with no device
    // filter a second trainer nearby would be connected in the middle of a workout
    if (deviceListScan && this->device())
        return;

    if (gymModeEnabled() && gymModeSessionDevice.isEmpty())
        return;

    // Any device found makes the fake one below, and that would stop the search for the DirCon machine chosen in the
    // settings
    if (fakeDeviceWaitsForDircon()) {
        fake_bike = false;
        fakedevice_elliptical = false;
        fakedevice_rower = false;
        fakedevice_treadmill = false;
    }

#ifdef Q_OS_WIN
    if (this->device() && !searchBesideDevice) {
        qDebug() << QStringLiteral("bluetooth::finished but discoveryAgent is not active");
        return;
    }
#endif

    // Re-evaluate after adding the current advertisement, so discovery order is irrelevant.
    if (speed_sensor_as_bike && !cscFound)
        cscFound = cscSensorAvaiable();
    const bool speedSensorFound = !speed_sensor_as_bike || speedSensorAvaiable();
    const bool accessoriesFound = heartRateBeltFound && ftmsAccessoryFound && cscFound && speedSensorFound && powerSensorFound &&
                                  eliteRizerFound && eliteSterzoSmartFound && fitmetriaFanfitFound && zwiftDeviceFound &&
                                  sramDeviceFound && shimanoDi2DeviceFound && cycplusBC2DeviceFound && thinkriderDeviceFound;
    const bool searchDevices = accessoriesFound || forceHeartBeltOffForTimeout;

    // The DirCon machine chosen in the settings does not need the rest of the search. The accessories are connected with the
    // machine, from the list of the devices found so far. So while one of them is missing the machine waits for finished(),
    // also when an earlier search gave the accessory up (forceHeartBeltOffForTimeout): it may be found in this one.
    // It also waits with the fans or the Zwift controllers on, there may be more of them than the search waits for, and
    // when a machine was picked in the gym mode window
    const bool severalAccessories =
        settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable).toBool() ||
        settings.value(QZSettings::zwift_click, QZSettings::default_zwift_click).toBool() ||
        settings.value(QZSettings::zwift_play, QZSettings::default_zwift_play).toBool();
    if (!this->device() && homeformLoaded && !severalAccessories && gymModeSessionDevice.isEmpty() && dirconDiscovery &&
        !dirconDiscovery->findDeviceByName(filterDevice).displayName.isEmpty()) {
        if (accessoriesFound) {
            searchBesideDevice = true; // for the MOXY6 and CORE sensors
            tryConnectSelectedDirconDevice();
        } else if (device.isValid()) {
            // the accessories were looked for before this device got into the list: once more, it may be the last one
            QTimer::singleShot(0, this, [this]() {
                if (!this->device())
                    deviceDiscovered(QBluetoothDeviceInfo());
            });
        }
    }

    if (searchDevices) {
        const QString effectiveFilterDevice =
            !gymModeSessionDevice.isEmpty() ? gymModeSessionDevice : filterDevice;
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {

            bool filter = true;
            if (!effectiveFilterDevice.isEmpty() && !effectiveFilterDevice.startsWith(QStringLiteral("Disabled"))) {

                filter = (b.name().compare(effectiveFilterDevice, Qt::CaseInsensitive) == 0);
            }
            // only until it is connected: the search goes on afterwards for the accessories
            if (!gymModeSessionDevice.isEmpty() && filter && !this->device())
                debug(QStringLiteral("gym mode: \"%1\" matches the selected device").arg(b.name()));
            const QString deviceName = b.name();
            const QString upperDeviceName = deviceName.toUpper();

            // Explicit speed-as-bike selection takes priority over automatic name matching.
            // Do not accidentally create a second primary machine while discovering accessories.
            if (speed_sensor_as_bike) {
                if (!this->device() && filter && deviceName.startsWith(speedSensorName)) {
                    this->setLastBluetoothDevice(b);
                    cscBike = new cscbike(noWriteResistance, noHeartService, false,
                                          cscbike::SensorMode::SpeedSensorBike);
                    emit deviceConnected(b);
                    connect(cscBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                    connect(cscBike, &cscbike::debug, this, &bluetooth::debug);
                    this->stopDiscovery();
                    cscBike->deviceDiscovered(b);
                    this->signalBluetoothDeviceConnected(cscBike);
                    return;
                }
                continue;
            }
            const bool cardiofitRower = DeviceRegistry::isCardiofitRower(deviceName, settings);
            // Some Hammer Speed Race S bikes advertise a four-digit prefix, e.g. "4864 RACER S".
            // Keep plain "RACER S" on the existing Kettler/Stages paths.
            bool isNumericRacerS = deviceName.length() == 12 && upperDeviceName.endsWith(QStringLiteral(" RACER S"));
            if (isNumericRacerS) {
                for (int i = 0; i < 4; ++i) {
                    if (!deviceName.at(i).isDigit()) {
                        isNumericRacerS = false;
                        break;
                    }
                }
            }
            const bool isConfiguredFtmsRowerDevice =
                !ftms_rower.contains(QZSettings::default_ftms_rower) &&
                !deviceName.compare(ftms_rower, Qt::CaseInsensitive);
            const bool isIonFitnessBike =
                QRegularExpression(QStringLiteral("^FI\\d+\\s+ION$"), QRegularExpression::CaseInsensitiveOption)
                    .match(deviceName)
                    .hasMatch();
            bool isRI009R = upperDeviceName.contains(QStringLiteral("RI009R"));
            const bool dknTc174Selected = DknTc174Protocol::matches(
                deviceName, settings.value(QZSettings::dkn_h2o_ar_tc174, QZSettings::default_dkn_h2o_ar_tc174).toBool());
            const bool dknTc174Rower = dknTc174Selected &&
                ftms_bike.contains(QZSettings::default_ftms_bike) &&
                ftms_rower.contains(QZSettings::default_ftms_rower) &&
                !deviceHasService(b, QBluetoothUuid((quint16)0x1826));

            // TC174 is also used by legacy bikes. Only an explicit DKN selection
            // may intercept it, and an existing device must never be replaced.
            if (dknTc174Rower) {
                if (!filter || trxappgateusbRower || this->device())
                    continue;
                this->setLastBluetoothDevice(b);
                trxappgateusbRower = new trxappgateusbrower(true, noHeartService,
                    bikeResistanceOffset, bikeResistanceGain, true);
                connect(trxappgateusbRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(trxappgateusbRower, &trxappgateusbrower::debug, this, &bluetooth::debug);
                connect(this, &bluetooth::searchingStop, trxappgateusbRower, &trxappgateusbrower::searchingStop);
                // Assign the driver before stopping discovery: iOS can deliver queued callbacks.
                this->stopDiscovery();
                emit deviceConnected(b);
                trxappgateusbRower->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(trxappgateusbRower);
                continue;
            }

            bool isTrxAppGateUsbBikeTC = false;
            if (!dknTc174Selected && upperDeviceName.startsWith(QStringLiteral("TC")) && deviceName.length() == 5) {
                isTrxAppGateUsbBikeTC = true;
                for (int idx = 2; idx < deviceName.length(); ++idx) {
                    if (!deviceName.at(idx).isDigit()) {
                        isTrxAppGateUsbBikeTC = false;
                        break;
                    }
                }
            }
            // The device chain below is split in two: MSVC 2019 fails with C1061 (blocks nested too deeply)
            // on a single else-if chain this long. A match in the first part skips the second part, as before.
            bool firstChainMatched = true;
            // This chain runs for every device in the list, and again as the scan goes on and ends: with two
            // fake devices on, the next run made the second one, and both were advertised to the other apps. A
            // fitness machine nearby must not be connected next to the fake device either, nor any of them next to a
            // DirCon one
            if (fakeBike || fakeElliptical || fakeRower || fakeTreadmill || wahooDirconBike || wahooDirconTreadmill) {
                connectMoxyOrCoreSensor(b);
                continue;
            }
            bool isDrumFit = upperDeviceName.endsWith(QStringLiteral("DRUMFIT"));
            if (isDrumFit) {
                const int drumFitPrefixLength = deviceName.length() - QStringLiteral("DRUMFIT").length();
                isDrumFit = drumFitPrefixLength > 0;
                for (int idx = 0; isDrumFit && idx < drumFitPrefixLength; ++idx) {
                    if (!deviceName.at(idx).isDigit()) {
                        isDrumFit = false;
                    }
                }
            }
            if (deviceName.startsWith(QStringLiteral("M3")) && !m3iBike && filter) {

                if (m3ibike::isCorrectUnit(b)) {
                    this->setLastBluetoothDevice(b);
                    this->stopDiscovery();
                    m3iBike = new m3ibike(noWriteResistance, noHeartService);
                    emit deviceConnected(b);
                    connect(m3iBike, &bluetoothdevice::connectedAndDiscovered, this,
                            &bluetooth::connectedAndDiscovered);
                    // connect(domyosBike, SIGNAL(disconnected()), this, SLOT(restart()));
                    connect(m3iBike, &m3ibike::debug, this, &bluetooth::debug);
                    m3iBike->deviceDiscovered(b);
                    connect(this, &bluetooth::searchingStop, m3iBike, &m3ibike::searchingStop);
                    if (this->discoveryAgent && !this->discoveryAgent->isActive())
                        emit searchingStop();
                    this->signalBluetoothDeviceConnected(m3iBike);
                }
            } else if (fake_bike) {
                if (!searchBesideDevice)
                    this->stopDiscovery();
                fakeBike = new fakebike(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(fakeBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(fakeBike, &fakebike::inclinationChanged, this, &bluetooth::inclinationChanged);
                connect(fakeBike, &fakebike::debug, this, &bluetooth::debug);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(this, SIGNAL(searchingStop()), fakeBike, SLOT(searchingStop())); //NOTE: Commented due to
                // #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(fakeBike);
            } else if (fakedevice_elliptical) {
                if (!searchBesideDevice)
                    this->stopDiscovery();
                fakeElliptical = new fakeelliptical(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(fakeElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(fakeElliptical, &fakeelliptical::inclinationChanged, this, &bluetooth::inclinationChanged);
                connect(fakeElliptical, &fakeelliptical::debug, this, &bluetooth::debug);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(this, SIGNAL(searchingStop()), fakeBike, SLOT(searchingStop())); //NOTE: Commented due to
                // #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(fakeElliptical);
            } else if (fakedevice_rower) {
                if (!searchBesideDevice)
                    this->stopDiscovery();
                fakeRower = new fakerower(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(fakeRower, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(fakeRower, &fakerower::inclinationChanged, this, &bluetooth::inclinationChanged);
                connect(fakeRower, &fakerower::debug, this, &bluetooth::debug);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(this, SIGNAL(searchingStop()), fakeBike, SLOT(searchingStop())); //NOTE: Commented due to
                // #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(fakeRower);
            } else if (fakedevice_treadmill) {
                if (!searchBesideDevice)
                    this->stopDiscovery();
                fakeTreadmill = new faketreadmill(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(fakeTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(fakeTreadmill, &faketreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                connect(fakeTreadmill, &faketreadmill::debug, this, &bluetooth::debug);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(this, SIGNAL(searchingStop()), fakeBike, SLOT(searchingStop())); //NOTE: Commented due to
                // #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(fakeTreadmill);

            } else if (!proformtdf4ip.isEmpty() && !proformWifiBike) {
                this->stopDiscovery();
                proformWifiBike =
                    new proformwifibike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(proformWifiBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformWifiBike, &proformwifibike::debug, this, &bluetooth::debug);
                proformWifiBike->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(proformWifiBike);
            } else if (!proformtdf1ip.isEmpty() && !proformTelnetBike) {
                this->stopDiscovery();
                proformTelnetBike =
                    new proformtelnetbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(proformTelnetBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformTelnetBike, &proformtelnetbike::debug, this, &bluetooth::debug);
                proformTelnetBike->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(proformTelnetBike);                
#ifndef Q_OS_IOS
            } else if (!computrainerSerialPort.isEmpty() && !computrainerBike) {
                this->stopDiscovery();
                computrainerBike =
                    new computrainerbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(computrainerBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(computrainerBike, &computrainerbike::debug, this, &bluetooth::debug);
                computrainerBike->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(computrainerBike);
            } else if (!volavaUsbSerialPort.isEmpty() && !this->device() && gymModeEnabled()) {
                this->stopDiscovery();
                volavaUsbBike = new volavausbbike(volavaUsbSerialPort, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(volavaUsbBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(volavaUsbBike, &volavausbbike::debug, this, &bluetooth::debug);
                volavaUsbBike->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(volavaUsbBike);
            } else if (!kettlerUsbSerialPort.isEmpty() && !kettlerUsbBike) {
                this->stopDiscovery();
                kettlerUsbBike =
                    new kettlerusbbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(kettlerUsbBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(kettlerUsbBike, &kettlerusbbike::debug, this, &bluetooth::debug);
                kettlerUsbBike->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(kettlerUsbBike);
            } else if (!daumSerialPort.isEmpty() && !daumBike) {
                this->stopDiscovery();
                daumBike = new daumbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(daumBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(daumBike, &daumbike::debug, this, &bluetooth::debug);
                daumBike->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(daumBike);
            } else if (!freebeatSerialPort.isEmpty() && !freebeatBike) {
                this->stopDiscovery();
                freebeatBike =
                    new freebeatbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(freebeatBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(freebeatBike, &freebeatbike::debug, this, &bluetooth::debug);
                freebeatBike->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(freebeatBike);
            } else if (!csaferowerSerialPort.isEmpty() && !csafeRower) {
                this->stopDiscovery();
                csafeRower = new csaferower(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(csafeRower, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(csafeRower, &csaferower::debug, this, &bluetooth::debug);
                csafeRower->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(csafeRower);

            } else if (waterrowerUSBEnabled && !waterRowerUSB) {
                qDebug() << QStringLiteral("WaterRower USB enabled, creating USB rower device");
                this->stopDiscovery();
                waterRowerUSB = new waterrowerusb(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(waterRowerUSB, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(waterRowerUSB, &waterrowerusb::debug, this, &bluetooth::debug);
                waterRowerUSB->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(waterRowerUSB);
            } else if (!csafeellipticalSerialPort.isEmpty() && !csafeElliptical) {
                this->stopDiscovery();
                // csafeElliptical = new csafeelliptical(noWriteResistance, noHeartService, false);
                csafeElliptical = new csafeelliptical(noWriteResistance, noHeartService, false,
                                                                    bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(csafeElliptical, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(csafeElliptical, &csafeelliptical::debug, this, &bluetooth::debug);
                csafeElliptical->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(csafeElliptical);

#endif
            } else if (antbike_setting && !antBike) {
                this->stopDiscovery();
                antBike = new antbike(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(antBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(antBike, &antbike::debug, this, &bluetooth::debug);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(antBike);
            } else if (android_antbike_setting && !android_antBike) {
                this->stopDiscovery();
                android_antBike = new android_antbike(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(android_antBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(android_antBike, &android_antbike::debug, this, &bluetooth::debug);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(android_antBike);
            } else if (!proformtreadmillip.isEmpty() && !proformWifiTreadmill) {
                this->stopDiscovery();
                proformWifiTreadmill = new proformwifitreadmill(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                                bikeResistanceGain);
                emit deviceConnected(b);
                connect(proformWifiTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformWifiTreadmill, &proformwifitreadmill::debug, this, &bluetooth::debug);
                proformWifiTreadmill->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(proformWifiTreadmill);
            } else if (!nordictrack_2950_ip.isEmpty() && !nordictrackifitadbTreadmill) {
                this->stopDiscovery();
                nordictrackifitadbTreadmill = new nordictrackifitadbtreadmill(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(nordictrackifitadbTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(nordictrackifitadbTreadmill, &nordictrackifitadbtreadmill::debug, this, &bluetooth::debug);
                // nordictrackifitadbTreadmill->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(nordictrackifitadbTreadmill);
            } else if (!tdf_10_ip.isEmpty() && !nordictrackifitadbBike) {
                this->stopDiscovery();
                nordictrackifitadbBike = new nordictrackifitadbbike(noWriteResistance, noHeartService,
                                                                    bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(nordictrackifitadbBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(nordictrackifitadbBike, &nordictrackifitadbbike::debug, this, &bluetooth::debug);
                // nordictrackifitadbTreadmill->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(nordictrackifitadbBike);
            } else if (!proform_elliptical_ip.isEmpty() && !nordictrackifitadbElliptical) {
                this->stopDiscovery();
                nordictrackifitadbElliptical = new nordictrackifitadbelliptical(noWriteResistance, noHeartService,
                                                                    bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(nordictrackifitadbElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(nordictrackifitadbElliptical, &nordictrackifitadbelliptical::debug, this, &bluetooth::debug);
                // nordictrackifitadbTreadmill->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(nordictrackifitadbElliptical);
            } else if (!proform_rower_ip.isEmpty() && !nordictrackifitadbRower) {
                this->stopDiscovery();
                nordictrackifitadbRower = new nordictrackifitadbrower(noWriteResistance, noHeartService,
                                                                    bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(nordictrackifitadbRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(nordictrackifitadbRower, &nordictrackifitadbrower::debug, this, &bluetooth::debug);
                // nordictrackifitadbRower->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), nordictrackifitadbRower, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(nordictrackifitadbRower);
            } else if (((csc_as_bike && b.name().startsWith(cscName)) ||
                        b.name().toUpper().startsWith(QStringLiteral("JOROTO-BK-")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("BGYM")) && b.name().length() == 8)) &&
                       !cscBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                cscBike = new cscbike(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(cscBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(cscBike, &cscbike::debug, this, &bluetooth::debug);
                cscBike->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(cscBike);
            } else if (power_as_bike && b.name().startsWith(powerSensorName) && !powerBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                powerBike = new stagesbike(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(powerBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(powerBike, &stagesbike::debug, this, &bluetooth::debug);
                powerBike->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(powerBike);
            } else if ((((power_as_treadmill && b.name().startsWith(powerSensorName))) ||
                        ((csc_as_treadmill && b.name().startsWith(cscName))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TREADMILL")) && (deviceHasService(b, QBluetoothUuid((quint16)0x1814)))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("S10")) && deviceHasService(b, QBluetoothUuid((quint16)0x1814))) ||
						(b.name().toUpper().startsWith(QStringLiteral("NOHRD SPRINTBOK"))) ||
                        b.name().toUpper().startsWith(QStringLiteral("ZWIFT RUNPOD"))) &&
                       !powerTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                powerTreadmill = new strydrunpowersensor(noWriteResistance, noHeartService, false);
                emit deviceConnected(b);
                connect(powerTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(cscBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(powerTreadmill, &strydrunpowersensor::debug, this, &bluetooth::debug);
                powerTreadmill->deviceDiscovered(b);
                // connect(this, SIGNAL(searchingStop()), cscBike, SLOT(searchingStop())); //NOTE: Commented due to #358
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(powerTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("DOMYOS-ROW")) ||
                        b.name().toUpper().startsWith(QStringLiteral("DOMYOS-WR"))) &&
                       !b.name().startsWith(QStringLiteral("DomyosBridge")) && !domyosRower && ftms_rower.contains(QZSettings::default_ftms_rower) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                domyosRower = new domyosrower(noWriteResistance, noHeartService, testResistance, bikeResistanceOffset,
                                              bikeResistanceGain);
                emit deviceConnected(b);
                connect(domyosRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(domyosBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(domyosRower, &domyosrower::debug, this, &bluetooth::debug);
                domyosRower->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, domyosRower, &domyosrower::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(domyosRower);
            } else if (((b.name().startsWith(QStringLiteral("Domyos-Bike"), Qt::CaseInsensitive) ||
                         b.name().startsWith(QStringLiteral("Domyos-EB"), Qt::CaseInsensitive)) && (!deviceHasService(b, QBluetoothUuid((quint16)0x1826)) || settings.value(QZSettings::domyosbike_notfmts, QZSettings::default_domyosbike_notfmts).toBool())) &&
                       !b.name().startsWith(QStringLiteral("DomyosBridge")) && !domyosBike && ftms_bike.contains(QZSettings::default_ftms_bike) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                domyosBike = new domyosbike(noWriteResistance, noHeartService, testResistance, bikeResistanceOffset,
                                            bikeResistanceGain);
                emit deviceConnected(b);
                connect(domyosBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(domyosBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(domyosBike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));//NOTE: Commented due to #358
                domyosBike->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, domyosBike, &domyosbike::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(domyosBike);
            } else if ((((b.name().toUpper().startsWith(QStringLiteral("MRK-R11S-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("I-CONSOLE+"))) && iconsole_rower)) &&
                       !trxappgateusbRower && ftms_bike.contains(QZSettings::default_ftms_bike) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                trxappgateusbRower = new trxappgateusbrower(noWriteResistance, noHeartService,
                                                                      bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(trxappgateusbRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(domyosElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(trxappgateusbRower, &trxappgateusbrower::debug, this, &bluetooth::debug);
                trxappgateusbRower->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, trxappgateusbRower, &trxappgateusbrower::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(trxappgateusbRower);
            } else if (((b.name().toUpper().startsWith(QStringLiteral("FAL-SPORTS")) && !toorx_bike) ||
                       ((b.name().toUpper().startsWith(QStringLiteral("I-CONSOLE+")) ||
                         b.name().toUpper().startsWith(QStringLiteral("ICONSOLE+")) ||
                         b.name().toUpper().startsWith(QStringLiteral("TOORX"))) && iconsole_elliptical)) &&
                       !trxappgateusbElliptical && ftms_bike.contains(QZSettings::default_ftms_bike) && ftms_elliptical.contains(QZSettings::default_ftms_elliptical) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                trxappgateusbElliptical = new trxappgateusbelliptical(noWriteResistance, noHeartService,
                                                        bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(trxappgateusbElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(domyosElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(trxappgateusbElliptical, &trxappgateusbelliptical::debug, this, &bluetooth::debug);
                trxappgateusbElliptical->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, trxappgateusbElliptical, &trxappgateusbelliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(trxappgateusbElliptical);
            } else if (b.name().startsWith(QStringLiteral("Domyos-EL"), Qt::CaseInsensitive) && !settings.value(QZSettings::domyos_elliptical_fmts, QZSettings::default_domyos_elliptical_fmts).toBool() &&
                       !b.name().startsWith(QStringLiteral("DomyosBridge")) && !domyosElliptical && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                domyosElliptical = new domyoselliptical(noWriteResistance, noHeartService, testResistance,
                                                        bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(domyosElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(domyosElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(domyosElliptical, &domyoselliptical::debug, this, &bluetooth::debug);
                domyosElliptical->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, domyosElliptical, &domyoselliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(domyosElliptical);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("YPOO-U3-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SCH_590E")) ||
                        // Schwinn 490 and Bowflex Max Trainer SE (FTMS cross trainer); exact names,
                        // the same names ending in G are the console in firmware recovery mode
                        b.name().compare(QStringLiteral("SCH_490"), Qt::CaseInsensitive) == 0 ||
                        b.name().compare(QStringLiteral("SCH_490U"), Qt::CaseInsensitive) == 0 ||
                        b.name().compare(QStringLiteral("QMSE"), Qt::CaseInsensitive) == 0 ||
                        b.name().toUpper().startsWith(QStringLiteral("SCH411/510E")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("KETTLER ")) &&
                         !b.name().toUpper().startsWith(QStringLiteral("KETTLER TREADMILL"))) ||
                        b.name().toUpper().startsWith(QStringLiteral("MRK-E")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FEIER-EM-")) ||
                        // FED Fitness app (Feier / YOSUDA) FTMS ellipticals, names from its elliptical name list;
                        // ypooelliptical treats them like FEIER-EM- (FTMS control point)
                        b.name().toUpper().startsWith(QStringLiteral("YOSUDA-EM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("NICEDAY-EM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("UPGO-EM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YSD-EM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ND-EM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FED_EM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FED-TYJ-EV")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MX-AS ")) ||
                        (b.name().startsWith(QStringLiteral("Domyos-EL"), Qt::CaseInsensitive) && settings.value(QZSettings::domyos_elliptical_fmts, QZSettings::default_domyos_elliptical_fmts).toBool()) ||
                        (b.name().toUpper().startsWith("SF-") && b.name().midRef(3).toInt() > 0) ||
                        b.name().toUpper().startsWith(QStringLiteral("MYELLIPTICAL ")) ||
                        b.name().toUpper().startsWith(QStringLiteral("CARDIOPOWER EEGO")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TRUE ELLIPTICAL ")) &&
                         b.name().length() > QStringLiteral("TRUE ELLIPTICAL ").length() &&
                         QRegularExpression(QStringLiteral("TRUE ELLIPTICAL \\d{3,}$")).match(b.name().toUpper()).hasMatch()) ||  // TRUE ELLIPTICAL followed by digits
                        b.name().startsWith(QStringLiteral("JFEPANDES7.1 "), Qt::CaseInsensitive) || // Horizon Andes 7.1
                        (b.name().toUpper().startsWith(QStringLiteral("E35")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("E25")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        isDyacoModelName(b.name(), dyacoFtmsEllipticals()) || // Dyaco (Sole/Spirit/Xterra) FTMS ellipticals
                        (b.name().startsWith(QStringLiteral("FS-")) && !fitshow_rower &&
                         (iconsole_elliptical || settings.value(QZSettings::gymstick_gx6_0_elliptical,
                                                               QZSettings::default_gymstick_gx6_0_elliptical).toBool())) ||
                        !b.name().compare(ftms_elliptical, Qt::CaseInsensitive)) && !ypooElliptical && !horizonTreadmill && ftms_bike.contains(QZSettings::default_ftms_bike) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                ypooElliptical =
                    new ypooelliptical(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(ypooElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(domyosElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(ypooElliptical, &ypooelliptical::debug, this, &bluetooth::debug);
                ypooElliptical->deviceDiscovered(b);
                // connect(this, &bluetooth::searchingStop, ypooElliptical, &ypooelliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(ypooElliptical);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("NAUTILUS E")) || 
                        b.name().toUpper().startsWith(QStringLiteral("NAUTILUS M")) ||
                        b.name().toUpper().startsWith(QStringLiteral("NAUTILUS 616"))) && // actually this is a bike that uses the same Bluetooth characteristics of the elliptical 
                       !nautilusElliptical && // NAUTILUS E616
                       filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                nautilusElliptical = new nautiluselliptical(noWriteResistance, noHeartService, testResistance,
                                                            bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(nautilusElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(nautilusElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(nautilusElliptical, &nautiluselliptical::debug, this, &bluetooth::debug);
                nautilusElliptical->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, nautilusElliptical, &nautiluselliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(nautilusElliptical);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("NAUTILUS B"))) && !nautilusBike &&
                       filter) { // NAUTILUS B628
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                nautilusBike = new nautilusbike(noWriteResistance, noHeartService, testResistance, bikeResistanceOffset,
                                                bikeResistanceGain);
                emit deviceConnected(b);
                connect(nautilusBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(nautilusBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(nautilusBike, &nautilusbike::debug, this, &bluetooth::debug);
                nautilusBike->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, nautilusBike, &nautilusbike::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(nautilusBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("I_FS"))) && !proformElliptical && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                proformElliptical = new proformelliptical(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(proformElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformElliptical, &proformelliptical::debug, this, &bluetooth::debug);
                proformElliptical->deviceDiscovered(b);
                // connect(this, &bluetooth::searchingStop, proformElliptical, &proformelliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(proformElliptical);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("I_EL"))) && !nordictrackElliptical && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                nordictrackElliptical = new nordictrackelliptical(noWriteResistance, noHeartService,
                                                                  bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(nordictrackElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(nordictrackElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(nordictrackElliptical, &nordictrackelliptical::debug, this, &bluetooth::debug);
                nordictrackElliptical->deviceDiscovered(b);
                // connect(this, &bluetooth::searchingStop, proformElliptical, &proformelliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(nordictrackElliptical);

            } else if ((b.name().toUpper().startsWith(QStringLiteral("I_VE"))) && !proformEllipticalTrainer && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                proformEllipticalTrainer = new proformellipticaltrainer(noWriteResistance, noHeartService,
                                                                        bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(proformEllipticalTrainer, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformEllipticalTrainer, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformEllipticalTrainer, &proformellipticaltrainer::debug, this, &bluetooth::debug);
                proformEllipticalTrainer->deviceDiscovered(b);
                // connect(this, &bluetooth::searchingStop, proformEllipticalTrainer,
                // &proformellipticaltrainer::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(proformEllipticalTrainer);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("I_RW"))) && !proformRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                proformRower = new proformrower(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(proformRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformRower, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformRower, &proformrower::debug, this, &bluetooth::debug);
                proformRower->deviceDiscovered(b);
                // connect(this, &bluetooth::searchingStop, proformElliptical, &proformelliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(proformRower);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("B01_"))) && ftms_bike.contains(QZSettings::default_ftms_bike) && !bhFitnessElliptical && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                bhFitnessElliptical = new bhfitnesselliptical(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                              bikeResistanceGain);
                emit deviceConnected(b);
                connect(bhFitnessElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(bhFitnessElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(bhFitnessElliptical, &bhfitnesselliptical::debug, this, &bluetooth::debug);
                bhFitnessElliptical->deviceDiscovered(b);
                // connect(this, &bluetooth::searchingStop, bhFitnessElliptical, &bhfitnesselliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(bhFitnessElliptical);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("XE88")) ||
                        b.name().toUpper().startsWith(QStringLiteral("E95S")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("E25")) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("E35")) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        b.name().toUpper().startsWith(QStringLiteral("E55")) ||
                        b.name().toUpper().startsWith(QStringLiteral("E95")) ||
                        b.name().toUpper().startsWith(QStringLiteral("E98")) ||
                        b.name().toUpper().startsWith(QStringLiteral("XG400")) ||
                        b.name().toUpper().startsWith(QStringLiteral("E98S")) ||
                        // Dyaco (Sole/Spirit/Xterra) ellipticals on the same 5B ... 5D protocol, exact names
                        (QStringList({QStringLiteral("FE500NEW"), QStringLiteral("FE600"), QStringLiteral("FE666"),
                                      QStringLiteral("FE668"), QStringLiteral("XE395"),
                                      QStringLiteral("XE895 ELLIPTICAL TRAINER"), QStringLiteral("JB950"),
                                      QStringLiteral("FS5.3E"), QStringLiteral("FS5.8E")})
                             .contains(b.name(), Qt::CaseInsensitive) &&
                         !deviceHasService(b, QBluetoothUuid((quint16)0x1826)))) &&
                       !soleElliptical && ftms_elliptical.contains(QZSettings::default_ftms_elliptical) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                soleElliptical = new soleelliptical(noWriteResistance, noHeartService, testResistance,
                                                    bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(soleElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(soleElliptical, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(soleElliptical, &soleelliptical::debug, this, &bluetooth::debug);
                soleElliptical->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, soleElliptical, &soleelliptical::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(soleElliptical);
            } else if (b.name().startsWith(QStringLiteral("Domyos")) &&
                       !b.name().startsWith(QStringLiteral("DomyosBr")) &&
					    !b.name().toUpper().startsWith(QStringLiteral("DOMYOS-BIKE-")) &&
                       !b.name().toUpper().startsWith(QStringLiteral("DOMYOS-EB")) &&
                       !b.name().toUpper().startsWith(QStringLiteral("DOMYOS-WR")) &&
                       !b.name().toUpper().startsWith(QStringLiteral("DOMYOS-BIKING-")) && !domyos && !domyosElliptical && b.name().compare(ftms_treadmill, Qt::CaseInsensitive) &&
                       !domyosBike && !domyosRower && !ftmsBike && !horizonTreadmill &&
                       (!deviceHasService(b, QBluetoothUuid((quint16)0x1826)) || settings.value(QZSettings::domyostreadmill_notfmts, QZSettings::default_domyostreadmill_notfmts).toBool()) &&
                       filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                domyos = new domyostreadmill(this->pollDeviceTime, noConsole, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(domyos, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(domyos, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(domyos, &domyostreadmill::debug, this, &bluetooth::debug);
                connect(domyos, &domyostreadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(domyos, &domyostreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                domyos->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, domyos, &domyostreadmill::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(domyos);
            } else if ((
                           // Xiaomi k12 pro treadmill KS-ST-K12PRO
                           b.name().toUpper().startsWith(QStringLiteral("KS-ST-K12PRO")) ||
                           // KingSmith Walking Pad R2
                           b.name().toUpper().startsWith(QStringLiteral("KS-R1AC")) ||
                           b.name().toUpper().startsWith(QStringLiteral("KS-HC-R1AA")) ||
                           b.name().toUpper().startsWith(QStringLiteral("KS-HC-R1AC")) ||
                           // KingSmith Walking Pad X21
                           b.name().toUpper().startsWith(QStringLiteral("KS-X21")) ||
                           b.name().toUpper().startsWith(QStringLiteral("KS-HDSC-X21C")) ||
                           b.name().toUpper().startsWith(QStringLiteral("KS-HDSY-X21C")) ||
                           b.name().toUpper().startsWith(QStringLiteral("KS-NACH-X21C")) ||
                           b.name().toUpper().startsWith(QStringLiteral("KS-NGCH-X21C")) ||

                           // X23 King Smith
                           b.name().toUpper().startsWith(QStringLiteral("KS-NACH-MXG")) ||

                           // KingSmith Walking Pad G1
                           b.name().toUpper().startsWith(QStringLiteral("KS-NGCH-G1C"))) &&
                       !kingsmithR2Treadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kingsmithR2Treadmill = new kingsmithr2treadmill(this->pollDeviceTime, noConsole, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(kingsmithR2Treadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(kingsmithR2Treadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(kingsmithR2Treadmill, &kingsmithr2treadmill::debug, this, &bluetooth::debug);
                connect(kingsmithR2Treadmill, &kingsmithr2treadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(kingsmithR2Treadmill, &kingsmithr2treadmill::inclinationChanged, this,
                        &bluetooth::inclinationChanged);
                kingsmithR2Treadmill->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, kingsmithR2Treadmill, &kingsmithr2treadmill::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(kingsmithR2Treadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("R1 PRO")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KINGSMITH")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("DYNAMAX")) && ftms_treadmill.contains(QZSettings::default_ftms_treadmill) && b.name().compare(ftms_bike, Qt::CaseInsensitive)) ||
                        b.name().toUpper().startsWith(QStringLiteral("WALKINGPAD")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-ST-A1P")) ||  // KingSmith Walkingpad A1 Pro #2041
                        // Poland-distributed WalkingPad R2 TRR2FB
                        b.name().toUpper().startsWith(QStringLiteral("KS-SC-BLR2C")) ||
                        !b.name().toUpper().compare(QStringLiteral("RE")) || // just "RE"
                        b.name().toUpper().startsWith(QStringLiteral("KS-H")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-F0")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-BLC")) || // Walkingpad C2 #1672
                        // KingSmith models on the same FE00 protocol, names from the KS Fit app model list
                        b.name().toUpper().startsWith(QStringLiteral("KS-F1")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-RS")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-R1S")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-SC-R1SA")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-SC-R1SC")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-SC-BR2G")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-SCST-BR1A")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-B12P")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-STMK-BK12PF")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-STMK-BKPF")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-BDC2")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-ZY-K15P")) ||
                        !b.name().toUpper().compare(QStringLiteral("KS-S1")) || // kingsmithr1protreadmill RE version
                        b.name().toUpper().startsWith(
                            QStringLiteral("KS-BLR"))) && // Treadmill KingSmith WalkingPad R2 Pro KS-HCR1AA
                       !(b.name().toUpper().startsWith(QStringLiteral("KS-HD-Z1D"))) && // it's an FTMS one
                       // FTMS KS-HD- treadmills go to horizontreadmill below
                       !(b.name().toUpper().startsWith(QStringLiteral("KS-HD-")) &&
                         deviceHasService(b, QBluetoothUuid((quint16)0x1826))) &&
                       !b.name().toUpper().startsWith(QStringLiteral("KS-HT-")) && // FTMS rowers, see ftmsrower below
                       !b.name().toUpper().startsWith(QStringLiteral("KS-H1")) && // KingSmith bike, no driver in QZ
                       // set by kingsmithr1protreadmill when the device has FTMS but not the KingSmith service
                       b.name().compare(ftms_treadmill, Qt::CaseInsensitive) &&
                       !kingsmithR1ProTreadmill &&
                       !kingsmithR2Treadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kingsmithR1ProTreadmill = new kingsmithr1protreadmill(this->pollDeviceTime, noConsole, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(kingsmithR1ProTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(kingsmithR1ProTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(kingsmithR1ProTreadmill, &kingsmithr1protreadmill::debug, this, &bluetooth::debug);
                connect(kingsmithR1ProTreadmill, &kingsmithr1protreadmill::speedChanged, this,
                        &bluetooth::speedChanged);
                connect(kingsmithR1ProTreadmill, &kingsmithr1protreadmill::inclinationChanged, this,
                        &bluetooth::inclinationChanged);
                kingsmithR1ProTreadmill->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, kingsmithR1ProTreadmill,
                        &kingsmithr1protreadmill::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(kingsmithR1ProTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("ZW-"))) && !shuaA5Treadmill && ftms_bike.contains(QZSettings::default_ftms_bike) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                shuaA5Treadmill = new shuaa5treadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(shuaA5Treadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(shuaA5Treadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(shuaA5Treadmill, &shuaa5treadmill::debug, this, &bluetooth::debug);
                connect(shuaA5Treadmill, &shuaa5treadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(shuaA5Treadmill, &shuaa5treadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                shuaA5Treadmill->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(shuaA5Treadmill);
            } else if (((b.name().toUpper().startsWith(QStringLiteral("TRUE")) &&
                        !(b.name().toUpper().startsWith(QStringLiteral("TRUE TREADMILL ")) &&
                          b.name().length() > QStringLiteral("TRUE TREADMILL ").length() &&
                          QRegularExpression(QStringLiteral("TRUE TREADMILL \\d{3,}$")).match(b.name().toUpper()).hasMatch()) &&
                        !(b.name().toUpper().startsWith(QStringLiteral("TRUE ELLIPTICAL ")) &&
                          b.name().length() > QStringLiteral("TRUE ELLIPTICAL ").length() &&
                          QRegularExpression(QStringLiteral("TRUE ELLIPTICAL \\d{3,}$")).match(b.name().toUpper()).hasMatch()) &&
                        !(b.name().toUpper().startsWith(QStringLiteral("TRUE 1000")))) ||
                        b.name().toUpper().startsWith(QStringLiteral("ASSAULT TREADMILL ")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("WDWAY")) && b.name().length() == 8) || // WdWay179
                        (b.name().toUpper().startsWith(QStringLiteral("TREADMILL")) &&
                         !(flow_fitness_runner_dtm2000i &&
                         trxappgateusbtreadmill::isFlowFitnessDeviceName(b.name())) &&
                         !gem_module_inclination && !deviceHasService(b, QBluetoothUuid((quint16)0x1814)) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826)))) &&
                       !trueTreadmill && ftms_treadmill.contains(QZSettings::default_ftms_treadmill) && !horizonTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                trueTreadmill = new truetreadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(trueTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(shuaA5Treadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(trueTreadmill, &truetreadmill::debug, this, &bluetooth::debug);
                connect(trueTreadmill, &truetreadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(trueTreadmill, &truetreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                trueTreadmill->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(trueTreadmill);
            } else if (((b.name().toUpper().startsWith(QStringLiteral("F80")) && sole_inclination) ||
                        (b.name().toUpper().startsWith(QStringLiteral("F89")) && sole_inclination) ||
                        b.name().toUpper().startsWith(QStringLiteral("F65")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TT8")) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        b.name().toUpper().startsWith(QStringLiteral("F63")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("ST90")) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        b.name().toUpper().startsWith(QStringLiteral("TRX7.5")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("S77")) && sole_inclination) ||
                        (b.name().toUpper().startsWith(QStringLiteral("F85")) && sole_inclination) ||
                        // Dyaco (Sole/Spirit/Xterra) treadmills on the same 5B ... 5D protocol, exact names
                        (QStringList({QStringLiteral("SPIRIT BT"), QStringLiteral("XTERRA BT"), QStringLiteral("SOLE BT"),
                                      QStringLiteral("FUEL BT"), QStringLiteral("TR3.0"), QStringLiteral("TR6.45"),
                                      QStringLiteral("TR6.65"), QStringLiteral("CT900"), QStringLiteral("F950L-PRO"),
                                      QStringLiteral("FT500"), QStringLiteral("FT520"), QStringLiteral("T3")})
                             .contains(b.name(), Qt::CaseInsensitive) &&
                         !deviceHasService(b, QBluetoothUuid((quint16)0x1826)))) &&
                       ftms_treadmill.contains(QZSettings::default_ftms_treadmill) &&
                       !soleF80 && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                soleF80 = new solef80treadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(soleF80, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(soleF80, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(soleF80, &solef80treadmill::debug, this, &bluetooth::debug);
                // NOTE: Commented due to #358
                // connect(soleF80, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // NOTE: Commented due to #358
                // connect(soleF80, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                soleF80->deviceDiscovered(b);
                // NOTE: Commented due to #358
                // connect(this, SIGNAL(searchingStop()), horizonTreadmill, SLOT(searchingStop()));
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(soleF80);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("SPERAX_RM01")) || b.name().toUpper().startsWith(QStringLiteral("SPERAX_RM-02"))) && !speraXTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                speraXTreadmill = new speraxtreadmill(this->pollDeviceTime, noConsole, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(speraXTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(speraXTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(speraXTreadmill, &speraxtreadmill::debug, this, &bluetooth::debug);
                connect(speraXTreadmill, &speraxtreadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(speraXTreadmill, &speraxtreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                speraXTreadmill->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, speraXTreadmill, &speraxtreadmill::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(speraXTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("LF")) && (b.name().length() == 18 || b.name().length() == 15)) &&
                       !lifefitnessTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                lifefitnessTreadmill = new lifefitnesstreadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(lifefitnessTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(lifefitnessTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(lifefitnessTreadmill, &lifefitnesstreadmill::debug, this, &bluetooth::debug);
                // NOTE: Commented due to #358
                // connect(lifefitnessTreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // NOTE: Commented due to #358
                // connect(lifefitnessTreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                lifefitnessTreadmill->deviceDiscovered(b);
                // NOTE: Commented due to #358
                // connect(this, SIGNAL(searchingStop()), lifefitnessTreadmill, SLOT(searchingStop()));
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(lifefitnessTreadmill);
            } else if (b.name().toUpper().startsWith(QStringLiteral("KICKR RUN")) &&
                       !wahooKickRunTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                wahooKickRunTreadmill = new wahookickruntreadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(wahooKickRunTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(wahooKickRunTreadmill, &wahookickruntreadmill::debug, this, &bluetooth::debug);
                wahooKickRunTreadmill->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(wahooKickRunTreadmill);
            } else if ((b.name().startsWith(QStringLiteral("YPTM-U"), Qt::CaseInsensitive) ||
                        b.name().startsWith(QStringLiteral("YP-M1552-"), Qt::CaseInsensitive)) &&
                       !ypooTreadmill && !horizonTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                ypooTreadmill = new ypootreadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(ypooTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(ypooTreadmill, &ypootreadmill::debug, this, &bluetooth::debug);
                ypooTreadmill->deviceDiscovered(b);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(ypooTreadmill);
            }
            // Check before generic FTMS/Horizon routing: a customer may have
            // previously selected RUN 71 in the FTMS Treadmill setting.
            else if (DeviceRegistry::isKettlerRunBleName(b.name()) &&
                     !kettlerRun7Treadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kettlerRun7Treadmill = new kettlerrun7treadmill(noHeartService);
                emit deviceConnected(b);
                connect(kettlerRun7Treadmill, &bluetoothdevice::connectedAndDiscovered,
                        this, &bluetooth::connectedAndDiscovered);
                connect(kettlerRun7Treadmill, &kettlerrun7treadmill::debug, this, &bluetooth::debug);
                connect(kettlerRun7Treadmill, &kettlerrun7treadmill::disconnected,
                        this, &bluetooth::restart, Qt::QueuedConnection);
                kettlerRun7Treadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(kettlerRun7Treadmill);
            }
            else if ((b.name().toUpper().startsWith(QStringLiteral("HORIZON")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YPTM-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("HZ_T101-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("HZ_7.0AT-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("AFG SPORT")) ||
                        b.name().toUpper().startsWith(QStringLiteral("WLT2541")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TREADMILL")) && (gem_module_inclination || deviceHasService(b, QBluetoothUuid((quint16)0x1826)))) ||
                        b.name().toUpper().startsWith(QStringLiteral("T318_")) || // FTMS
                        (b.name().toUpper().startsWith(QStringLiteral("DK")) && b.name().length() >= 11 &&
                         !toorx_bike) ||                                            // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("T218_")) ||   // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TRX3500")) || // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("JFTMPARAGON")) ||
                        b.name().toUpper().startsWith(QStringLiteral("PARAGON X")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MX-TM ")) ||     // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("JFTM")) ||       // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("CT800")) ||      // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TRX4500")) ||    // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("MATRIXTF50")) || // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("T01_")) ||       // FTMS
                        // FED Fitness app (Feier / YOSUDA) FTMS treadmills, names from its treadmill name list
                        b.name().toUpper().startsWith(QStringLiteral("YOSUDA-TM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FEIER-TM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YSD-TM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ND-TM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FED_TM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FED_TREADMILL")) ||
                        (b.name().startsWith(QStringLiteral("SW")) && b.name().length() == 14 &&
                         !b.name().contains('(') && !b.name().contains(')') && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TF-")) &&
                         horizon_treadmill_force_ftms) || // FTMS, TF-769DF2
                        ((b.name().toUpper().startsWith(QStringLiteral("TOORX")) ||
                          (b.name().toUpper().startsWith(QStringLiteral("I-CONSOLE+")))) &&
                         !toorx_ftms && toorx_ftms_treadmill) ||
                        !b.name().compare(ftms_treadmill, Qt::CaseInsensitive) ||
                        (b.name().toUpper().startsWith(QStringLiteral("DOMYOS-TC")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826)) && !settings.value(QZSettings::domyostreadmill_notfmts, QZSettings::default_domyostreadmill_notfmts).toBool()) ||
                        b.name().toUpper().startsWith(QStringLiteral("XT685")) ||
                        b.name().toUpper().startsWith(QStringLiteral("XT285")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FITNESS")) ||
                        b.name().compare(QStringLiteral("FIT3000"), Qt::CaseInsensitive) == 0 || // Go4Fit FIT3000 FTMS
                        b.name().compare(QStringLiteral("Tread-SE"), Qt::CaseInsensitive) == 0 || // Bowflex BYOD treadmill, FTMS (exact name, Tread-SEG is recovery mode)
                        b.name().toUpper().startsWith(QStringLiteral("WELLFIT TM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("XTERRA TR")) ||
                        b.name().toUpper().startsWith(QStringLiteral("T118_")) ||
                        b.name().toUpper().startsWith(QStringLiteral("TM4500")) ||
                        b.name().toUpper().startsWith(QStringLiteral("TM6500")) ||
                        b.name().toUpper().startsWith(QStringLiteral("TM55-")) || // LifeSmart TM55
                        b.name().toUpper().startsWith(QStringLiteral("RUNN ")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YS_T")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YS_W2")) ||     // Yesoul W2, W2 Pro, W2 Lite, W2T walking pads
                        b.name().toUpper().startsWith(QStringLiteral("YS_KT30")) ||   // Yesoul KT30
                        b.name().toUpper().startsWith(QStringLiteral("YS_SW10")) ||   // Yesoul SW10 walking pad
                        b.name().toUpper().startsWith(QStringLiteral("OF_SNIPE_")) || // Snipe walking pad (Yesoul W2T series)
                        b.name().toUpper().startsWith(QStringLiteral("SPERAX_F1")) || // Sperax F1 walking pad (FTMS in the Yesoul app)
                        b.name().toUpper().startsWith(QStringLiteral("YPOO-MINI PRO-")) ||
                        b.name().toUpper() == QStringLiteral("R-Q004") ||                                   // RENPHO Smart Treadmill (FTMS + unlock)
                        b.name().toUpper().startsWith(QStringLiteral("BFX_T")) ||
                        (b.name().toUpper().startsWith("3G PRO ")) ||
                        (b.name().toUpper().startsWith("3G ELITE ")) ||
                        b.name().toUpper().startsWith(QStringLiteral("TF04-S001-")) ||                           // Sport Synology Z5 Treadmill #2415
                        (b.name().toUpper().startsWith(QStringLiteral("TRUE TREADMILL ")) &&
                         b.name().length() > QStringLiteral("TRUE TREADMILL ").length() &&
                         QRegularExpression(QStringLiteral("TRUE TREADMILL \\d{3,}$")).match(b.name().toUpper()).hasMatch()) ||  // TRUE TREADMILL followed by digits
                        (b.name().toUpper().startsWith(QStringLiteral("FIT-")) &&
                          !b.name().toUpper().startsWith(QStringLiteral("FIT-BK-")) &&
                          !b.name().toUpper().startsWith(QStringLiteral("FIT-RW-"))) ||                            // FIT-1596 and sports tech f37s treadmill #2412
                        b.name().toUpper().startsWith(QStringLiteral("FIT-TM-")) ||                             // FIT-TM- treadmill with real inclination
                        b.name().toUpper().startsWith(QStringLiteral("LJJ-")) ||                            // LJJ-02351A
                        b.name().toUpper().startsWith(QStringLiteral("WLT-EP-")) ||                             // Flow elliptical
                        b.name().toUpper().startsWith(QStringLiteral("TRUE 1000")) ||
                        (b.name().toUpper().startsWith("SCHWINN 810")) ||
                        (b.name().toUpper().startsWith("URTM")) ||  // Urevo Spacewalk 3S Model URTM024
                        (b.name().toUpper().startsWith("SYWP")) ||  // Urevo SpaceWalk S2 walking pad Model SYWP006
                        (b.name().toUpper().startsWith("SCHWINN 510T")) ||
                        (b.name().toUpper().startsWith("MRK-T")) || // MERACH W50 TREADMILL
                        (b.name().toUpper().startsWith("SF-T")) || // Sunny Fitness Treadmill
                        b.name().toUpper().startsWith(QStringLiteral("KS-MC")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FOCUS M3")) ||
                         b.name().toUpper().startsWith(QStringLiteral("ANPIUS-")) ||
                         b.name().toUpper().startsWith(QStringLiteral("SWALK LITE-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SPERAX_RM-01")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TP1")) && b.name().length() == 3) ||
                        (b.name().toUpper().startsWith(QStringLiteral("KS-HD-Z1D"))) ||                     // Kingsmith WalkingPad Z1
                        (b.name().toUpper().startsWith(QStringLiteral("KS-AP-"))) ||                        // Kingsmith WalkingPad R3 Hybrid+
                        (b.name().toUpper().startsWith(QStringLiteral("KS-NG-"))) ||                        // Kingsmith X218 / Walking Pad
                        (b.name().toUpper().startsWith(QStringLiteral("KS-ESP-"))) ||                       // KingSmith treadmill
                        (b.name().toUpper().startsWith(QStringLiteral("KS-HD-")) &&
                         deviceHasService(b, QBluetoothUuid((quint16)0x1826))) || // KingSmith FTMS, else kingsmithr1protreadmill
                        // KingSmith FTMS treadmills and walking pads, names from the KS Fit app model list
                        DeviceRegistry::isKingsmithFtmsTreadmill(b.name()) ||
                        (b.name().toUpper().startsWith(QStringLiteral("NOBLEPRO CONNECT")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) || // FTMS
                        (b.name().toUpper().startsWith(QStringLiteral("TT8")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("ST90")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith(QStringLiteral("XT485"))  && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        // Sportstech walking pads and treadmills (names from the Sportstech Live app), by name like FIT- above;
                        // FTMS seen on sPad1000 (advertises 0x1826) and sWalk-845 (advertises only 0xFFF0, FTMS after connecting)
                        b.name().toUpper().startsWith(QStringLiteral("SWALK-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SWALK PLUS-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SWALK LITE PLUS-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SWALK FOLD-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SPAD500-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SPAD1000-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SPRORUN-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("STREAD FOLD PRO-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("WALKMATE-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("WOODPAD-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("F10-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("F31S-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("F37S-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MOBVOI TM")) ||                        // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("MOBVOI WMTP")) ||                        // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TM4800-")) ||                        // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TM55-")) ||                           // lifesmart tm55
                            b.name().toUpper().startsWith(QStringLiteral("LB600")) ||                        // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TUNTURI T60-")) ||                     // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TUNTURI T90-")) ||                     // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("KETTLER TREADMILL")) ||                // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("ASSAULTRUNNER")) ||                    // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("CITYSPORTS-LINKER")) ||
						b.name().toUpper().startsWith(QStringLiteral("BGYM-")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TP1")) && b.name().length() == 3) ||  // FTMS
                        (b.name().toUpper().startsWith(QStringLiteral("CTM")) && b.name().length() >= 15 && ftms_bike.contains(QZSettings::default_ftms_bike)) || // FTMS
                        (b.name().toUpper().startsWith(QStringLiteral("F85")) && !sole_inclination) ||       // FMTS
                        (b.name().toUpper().startsWith(QStringLiteral("S77")) && !sole_inclination) ||       // FMTS
                        (b.name().toUpper().startsWith(QStringLiteral("F89")) && !sole_inclination) ||       // FMTS
                        (b.name().toUpper().startsWith(QStringLiteral("F80")) && !sole_inclination) ||       // FMTS
                        isDyacoModelName(b.name(), dyacoFtmsTreadmills()) || // Dyaco (Sole/Spirit/Xterra) FTMS treadmills
                        (b.name().toUpper().startsWith(QStringLiteral("ANPLUS-"))) ||                        // FTMS
						(b.name().toUpper().startsWith(QStringLiteral("RUN BT-"))) ||                        // FTMS
                        (b.name().toUpper().startsWith(QStringLiteral("X-T"))) ||                            // FTMS (X-T421)
						(b.name().toUpper().startsWith(QStringLiteral("ToputureTP6"))) ||                    // FTMS (ToputureTP6)
                        (b.name().toUpper().startsWith(QStringLiteral("TC-"))) ||                            // FTMS (Focus Fitness Jet 7 iPlus)
                        b.name().toUpper().startsWith(QStringLiteral("TM XP_")) ||                           // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("THERUN  T15")) ||                      // FTMS
                        b.name().toUpper().startsWith(QStringLiteral("BODYCRAFT_")) ||                         // Bodycraft T850 Treadmill
                        (b.name().toUpper().startsWith(QStringLiteral("WT")) && b.name().length() == 5 && b.name().midRef(2).toInt() > 0) // WT treadmill (e.g. WT703)
                        ) &&
                       !horizonTreadmill && !b.name().toUpper().startsWith(QStringLiteral("MRK-T12-")) &&
                       // KingSmith rowers: kingsmithr1protreadmill used to save them as ftms_treadmill
                       !b.name().toUpper().startsWith(QStringLiteral("KS-HT-")) && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                horizonTreadmill = new horizontreadmill(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(horizonTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(horizonTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(horizonTreadmill, &horizontreadmill::debug, this, &bluetooth::debug);
                // NOTE: Commented due to #358
                // connect(horizonTreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // NOTE: Commented due to #358
                // connect(horizonTreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                horizonTreadmill->deviceDiscovered(b);
                // NOTE: Commented due to #358
                // connect(this, SIGNAL(searchingStop()), horizonTreadmill, SLOT(searchingStop()));
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(horizonTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("MYRUN ")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MERACH-U3")) // FTMS
                        ) &&
                       !technogymmyrunTreadmill 
#ifndef Q_OS_IOS                
                        && !technogymmyrunrfcommTreadmill 
#endif                
                        && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                bool technogym_myrun_treadmill_experimental =
                    settings
                        .value(QZSettings::technogym_myrun_treadmill_experimental,
                               QZSettings::default_technogym_myrun_treadmill_experimental)
                        .toBool();
#ifndef Q_OS_IOS
                if (!technogym_myrun_treadmill_experimental)
#endif
                {
                    technogymmyrunTreadmill = new technogymmyruntreadmill(noWriteResistance, noHeartService);
                    this->setLastBluetoothDevice(b);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                    stateFileRead();
#endif
                    emit deviceConnected(b);
                    connect(technogymmyrunTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                            &bluetooth::connectedAndDiscovered);
                    // connect(technogymmyrunTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                    connect(technogymmyrunTreadmill, &technogymmyruntreadmill::debug, this, &bluetooth::debug);
                    // NOTE: Commented due to #358
                    // connect(horizonTreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                    // NOTE: Commented due to #358
                    // connect(horizonTreadmill, SIGNAL(inclinationChanged(double)), this,
                    // SLOT(inclinationChanged(double)));
                    technogymmyrunTreadmill->deviceDiscovered(b);
                    // NOTE: Commented due to #358
                    // connect(this, SIGNAL(searchingStop()), horizonTreadmill, SLOT(searchingStop()));
                    if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                        emit searchingStop();
                    }
                    this->signalBluetoothDeviceConnected(technogymmyrunTreadmill);
                }
#ifndef Q_OS_IOS
                else {
                    technogymmyrunrfcommTreadmill = new technogymmyruntreadmillrfcomm();
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                    stateFileRead();
#endif
                    emit deviceConnected(b);
                    connect(technogymmyrunrfcommTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                            &bluetooth::connectedAndDiscovered);
                    // connect(technogymmyrunrfcommTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                    connect(technogymmyrunrfcommTreadmill, &technogymmyruntreadmillrfcomm::debug, this,
                            &bluetooth::debug);
                    // NOTE: Commented due to #358
                    // connect(technogymmyrunrfcommTreadmill, SIGNAL(speedChanged(double)), this,
                    // SLOT(speedChanged(double))); NOTE: Commented due to #358 connect(technogymmyrunrfcommTreadmill,
                    // SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                    technogymmyrunrfcommTreadmill->deviceDiscovered(b);
                    // NOTE: Commented due to #358
                    // connect(this, SIGNAL(searchingStop()), horizonTreadmill, SLOT(searchingStop()));
                    if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                        emit searchingStop();
                    }
                    this->signalBluetoothDeviceConnected(technogymmyrunrfcommTreadmill);
                }
#endif
            } else if ((b.name().toUpper().startsWith("TACX ") ||
                        b.name().compare(QStringLiteral("NEO 2T"), Qt::CaseInsensitive) == 0 ||                        
                        b.name().toUpper().startsWith(QStringLiteral("THINK X")) ||
                        b.name().toUpper().startsWith(QStringLiteral("THINK-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("THINK_")) ||
                        b.name().toUpper().startsWith(QStringLiteral("53997-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("NOZA-ONE ")) || // Xplova Noza One trainer
                        (b.name().toUpper().startsWith("VANRYSEL-HT")) ||
                        b.address() == QBluetoothAddress("C1:14:D9:9C:FB:01") || // specific TACX NEO 2 #1707
                        (b.name().toUpper().startsWith("TACX SMART BIKE"))) &&
                        !b.name().toUpper().startsWith("TACX SATORI") &&
                        ftms_bike.contains(QZSettings::default_ftms_bike) &&
                       !tacxneo2Bike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                tacxneo2Bike = new tacxneo2(noWriteResistance, noHeartService);
                // stateFileRead();
                emit(deviceConnected(b));
                connect(tacxneo2Bike, SIGNAL(connectedAndDiscovered()), this, SLOT(connectedAndDiscovered()));
                // connect(tacxneo2Bike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(tacxneo2Bike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(tacxneo2Bike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(tacxneo2Bike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                tacxneo2Bike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(tacxneo2Bike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("XCX-")) && !xcxBike && filter) {
                // XCX exposes FTMS, CSC and Cycling Power services, but its working telemetry is
                // proprietary FFF6. This name-specific branch must remain before generic FTMS.
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                xcxBike = new xcxbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(xcxBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                xcxBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(xcxBike);
            } else if (((b.name().toUpper().startsWith("INDOORCYCLE")) ||
                        ((b.name().toUpper().startsWith("MAGNUS ")) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826)))) &&
                       !cycleopsphantomBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                cycleopsphantomBike = new cycleopsphantombike(noWriteResistance, noHeartService);
                // stateFileRead();
                emit(deviceConnected(b));
                connect(cycleopsphantomBike, SIGNAL(connectedAndDiscovered()), this, SLOT(connectedAndDiscovered()));
                // connect(cycleopsphantomBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(cycleopsphantomBike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(cycleopsphantomBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(cycleopsphantomBike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                cycleopsphantomBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(cycleopsphantomBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral(">CABLE")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("MD")) && b.name().length() == 7) ||
                        // BIKE 1, BIKE 2, BIKE 3...
                        (b.name().toUpper().startsWith(QStringLiteral("BIKE")) && (flywheel_life_fitness_ic8 || life_fitness_ic5) == false && !technogym_bike &&
                         b.name().length() == 6)) &&
                       !npeCableBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                npeCableBike = new npecablebike(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(npeCableBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(npeCableBike, &npecablebike::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                npeCableBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(npeCableBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("RACER S")) ||
                         b.name().compare(QStringLiteral("RacerS"), Qt::CaseInsensitive) == 0) &&
                        deviceHasService(b, QBluetoothUuid(QStringLiteral("638af000-7bde-3e25-ffc5-9de9b2a0197a"))) &&
                        !kettlerRacerSBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kettlerRacerSBike = new kettlerracersbike(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(kettlerRacerSBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(kettlerRacerSBike, &kettlerracersbike::debug, this, &bluetooth::debug);
                kettlerRacerSBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(kettlerRacerSBike);
            } else if (((b.name().startsWith("FS-") && hammerRacerS && !fitshow_rower) ||
                        DeviceRegistry::requiresRestrictedFtmsBikeStartup(b.name()) ||
                        b.name().compare(QStringLiteral("NOHRD"), Qt::CaseInsensitive) == 0 ||
                        b.name().toUpper().startsWith("HS-5000L") ||
                        (b.name().toUpper().startsWith(QStringLiteral("ICONSOLE+")) && toorx_ftms ) ||
                        (b.name().toUpper().startsWith("DI") && b.name().length() == 2) || // Elite smart trainer #1682
                        (b.name().toUpper().startsWith("AS6-")) ||                         // ART.IS Cross AS6 (ChangYow SM5081E BLE)
                        (b.name().toUpper().startsWith("DHZ-")) ||                         // JK fitness 577
                        (b.name().toUpper().startsWith("MKSM")) ||                         // MKSM3600036
                        (b.name().toUpper().startsWith("YS_C1_")) ||                       // Yesoul C1H
                        (b.name().toUpper().startsWith("YS_G1_")) ||                       // Yesoul S3
						(b.name().toUpper().startsWith("YS_M1P_")) ||                      // Yesoul M1
                        (b.name().toUpper().startsWith("YS_G1MPLUS")) ||                   // Yesoul G1M Plus
                        (b.name().toUpper().startsWith("YS_G1MMAX")) ||                    // Yesoul G1M Max
                        (b.name().toUpper().startsWith("YS_A")) ||                         // Yesoul A6 and A1
                        (b.name().toUpper().startsWith("YS_C1EV_")) ||                     // Yesoul C1EV
                        (b.name().toUpper().startsWith("YS_C1MPLUS")) ||                   // Yesoul C1M Plus
                        (b.name().toUpper().startsWith("YS_J1")) ||                        // Yesoul J1 Plus
                        (b.name().toUpper().startsWith("YS_M2")) ||                        // Yesoul M2
                        (b.name().toUpper().startsWith("YS_S3")) ||                        // Yesoul S3
                        (b.name().toUpper().startsWith("YS_V5_")) ||                       // Yesoul V5
                        (b.name().toUpper().startsWith("JAS_A3")) ||                       // JAS A3 (Yesoul app)
                        (b.name().toUpper().startsWith("DS25-")) ||                        // Bodytone DS25
                        (b.name().toUpper().startsWith("3G CARDIO ")) ||
                        (b.name().toUpper().startsWith("ZWIFT HUB")) || 
                        ((b.name().toUpper().startsWith("MAGNUS ")) && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith("HAMMER ") && !power_as_bike && !saris_trainer) ||      // HAMMER 64123
                        (b.name().toUpper().startsWith("FLXCY-")) ||                         // Pro FlexBike
                        (b.name().toUpper().startsWith("QB-WC01")) ||                        // Nexgim QB-C01 smart bike
                        (b.name().toUpper().startsWith("XBR55")) ||                          // Sprint XBR555
                        (b.name().toUpper().startsWith("ECHO_BIKE_")) ||                     // Rogue echo bike V3.0
                        (b.name().toUpper().startsWith("EW-JS-")) ||                         // EW-JS-4990
                        (b.name().toUpper().startsWith("DT-") && b.name().length() >= 14) || // SOLE SB700
                        (b.name().toUpper().startsWith("YSV") && b.name().length() == 9) ||  // YSV100783
                        (b.name().toUpper().startsWith("URSB") && b.name().length() == 7) || // URSB005
                        (b.name().toUpper().startsWith("DBF") && b.name().length() == 6) ||  // DBF135
                        (b.name().toUpper().startsWith("KSU") && b.name().length() == 7) ||  // KSU1102
                        (b.name().toUpper().startsWith(ftmsAccessoryName.toUpper()) &&
                         settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton)
                             .toBool()) || // ss2k on a peloton bike
                        (b.name().toUpper().startsWith("MERACH-MR667-")) ||
                        (b.name().toUpper().startsWith("DS60-")) ||
                        (b.name().toUpper().startsWith("BIKE-")) ||
                        (b.name().toUpper().startsWith("M9-")) ||
                        (b.name().toUpper().startsWith("SPAX-BK-")) ||
                        (b.name().toUpper().startsWith("YSV1")) ||
                        (b.name().toUpper().startsWith("VOLT") && b.name().length() == 4) ||
                        (b.name().toUpper().startsWith("VICTORY")) ||
                        (b.name().toUpper().startsWith("CECOTEC")) ||       // Cecotec DrumFit Indoor 10000 MagnoMotor Connected #2420
                        isDrumFit ||                                         // Cecotec DrumFit names have a numeric prefix
                        (b.name().toUpper().startsWith("WATTBIKE")) ||
                        (b.name().toUpper().startsWith("ZYCLEZBIKE")) ||
						(b.name().toUpper().startsWith("ZBIKE2.0")) ||
                        (b.name().toUpper().startsWith("WAVEFIT-")) ||
                        (b.name().toUpper().startsWith("KETTLERBLE")) ||
                        (b.name().toUpper().startsWith("JAS_C3")) ||
                        (b.name().toUpper().startsWith("SCH_190U")) ||
                        (b.name().toUpper().startsWith("SCH_290R")) ||
                        (b.name().toUpper().startsWith("RAVE WHITE")) ||
                        (b.name().toUpper().startsWith("DOMYOS-BIKING-")) ||
                        ((b.name().startsWith(QStringLiteral("Domyos-Bike"), Qt::CaseInsensitive) ||
                          b.name().startsWith(QStringLiteral("Domyos-EB"), Qt::CaseInsensitive)) && deviceHasService(b, QBluetoothUuid((quint16)0x1826)) && !settings.value(QZSettings::domyosbike_notfmts, QZSettings::default_domyosbike_notfmts).toBool()) ||
                        (b.name().toUpper().startsWith("F") && b.name().toUpper().endsWith("ARROW")) || // FI9110 Arrow, https://www.fitnessdigital.it/bicicletta-smart-bike-ion-fitness-arrow-connect/p/10022863/ IO Fitness Arrow
                        isIonFitnessBike || // ION Fitness bikes (e.g. FI9117 ion), ignoring the model identifier
                        (b.name().toUpper().startsWith("ICSE") && b.name().length() == 4) ||
                        (b.name().toUpper().startsWith("TUO") && b.name().length() == 3) ||
                        (b.name().toUpper().startsWith("FLX") && b.name().length() == 10) ||
                        (b.name().toUpper().startsWith("CSRB") && b.name().length() == 11) ||
                        (b.name().toUpper().startsWith("DU30-")) ||                          // BodyTone du30
                        (b.name().toUpper().startsWith("BIKZU_")) ||
                        (b.name().toUpper().startsWith("WLT8828")) ||                        
                        (b.name().toUpper().startsWith("HARISON-X15")) ||
                        (b.name().toUpper().startsWith("FEIVON V2")) ||
                        (b.name().toUpper().startsWith("FELVON V2")) ||
                        (b.name().toUpper().startsWith("JUSTO")) ||
                        (b.name().toUpper().startsWith("MYCYCLE ")) ||
                        (b.name().toUpper().startsWith("T2 ")) ||                        
                        (b.name().compare(QStringLiteral("S18"), Qt::CaseInsensitive) == 0) ||
                        (b.name().toUpper().startsWith("RC-MAX-")) ||
                        // FED Fitness app (Feier / YOSUDA) FTMS bikes, names from its bike name list
                        (b.name().toUpper().startsWith("YOSUDA-BK")) ||
                        (b.name().toUpper().startsWith("YOSUDA-MBK")) ||
                        (b.name().toUpper().startsWith("YOSUDA-XBK")) ||
                        (b.name().toUpper().startsWith("FEIER-BK")) ||
                        (b.name().toUpper().startsWith("FED-FLC")) ||
                        (b.name().toUpper().startsWith("FED_BK")) ||
                        (b.name().toUpper().startsWith("ND-BK")) ||
                        (b.name().toUpper().startsWith("TPS-SPBIKE-2.0")) ||
                        (b.name().toUpper().startsWith("NEO BIKE SMART")) ||
                        (b.name().toUpper().startsWith("ZDRIVE")) ||
                        (b.name().toUpper().startsWith("TUNTURI E60-")) ||
                        (b.name().toUpper().startsWith("TUNTURI F40-")) ||
                        (b.name().toUpper().startsWith("JFBK5.0")) ||
                        (b.name().toUpper().startsWith("NEO 3M ")) ||
                        (b.name().toUpper().startsWith("JFBK7.0")) ||
                        (b.name().toUpper().startsWith("SPEED RACE S")) ||
                        isNumericRacerS ||
                        (b.name().toUpper().startsWith("SPEEDRACEX")) ||
                        (b.name().toUpper().startsWith("POOBOO")) ||
                        // Pooboo bikes, names from the ThinkFIT app device list (HAOBOO- is the Pooboo D262)
                        (b.name().toUpper().startsWith("HAOBOO-")) ||
                        (b.name().toUpper().startsWith("POOBO-")) ||
                        (b.name().toUpper().startsWith("BOOPOO-DA")) ||
                        (b.name().toUpper().startsWith("PB-D518")) ||
                        (b.name().toUpper().startsWith("PB-D525-")) ||
                        (b.name().toUpper().startsWith("PB-D576-")) ||
                        (b.name().toUpper().startsWith("PB-D618")) ||
                        (b.name().toUpper().startsWith("PB-S319-")) ||
                        (b.name().toUpper().startsWith("PB-S320-")) ||
                        (b.name().toUpper().startsWith("PB-S329")) ||
                        (b.name().toUpper().startsWith("PB-W215-")) ||
                        (b.name().toUpper().startsWith("PB-W216-")) ||
                        (b.name().toUpper().startsWith("PB-W217")) ||
                        (b.name().toUpper().startsWith("PB-W21502-")) ||
                        (b.name().toUpper().startsWith("PB-W226-")) ||
                        (b.name().toUpper().startsWith("PB-W239-")) ||
                        (b.name().toUpper().startsWith("PB-W806-")) ||
                        (b.name().toUpper().startsWith("PB-W875-")) ||
                        (b.name().toUpper().startsWith("ZYCLE ZPRO")) ||
                        (b.name().toUpper().startsWith("SM720I")) ||
                        (b.name().toUpper().startsWith("H9115 LYON")) ||
                        (b.name().toUpper().startsWith("AVANTI")) ||
                        (b.name().toUpper().startsWith("T300P_")) ||
                        (b.name().toUpper().startsWith("T200_")) ||
                        (b.name().toUpper().startsWith("BZ9110 ")) ||
                        (b.name().toUpper().startsWith("CFC") && b.name().length() == 14) || // CFC31231004349
                        (b.name().toUpper().startsWith("TITAN 7000")) ||
                        (b.name().toUpper().startsWith("LYDSTO")) ||
                        (b.name().toUpper().startsWith("CYCLO_")) ||
                        (b.name().toUpper().startsWith("SL010-")) ||
                        (b.name().toUpper().startsWith("EXPERT-SX9")) ||                                                 
                        (b.name().toUpper().startsWith("MRK-S26S-")) ||
                        (b.name().toUpper().startsWith("MRK-S26C-")) ||
                        (b.name().toUpper().startsWith("MRK-S28-")) ||
                        (b.name().toUpper().startsWith("MRK-S38-")) ||
                        (b.name().toUpper().startsWith("ROBX")) ||
                        (b.name().toUpper().startsWith("ORLAUF_ARES")) ||
                        (b.name().toUpper().startsWith("SPEEDMAGPRO")) ||                        
                        (b.name().toUpper().startsWith("SMARTBIKE-")) ||
                        (b.name().toUpper().startsWith("TX-500MB IRON")) ||
                        (b.name().toUpper().startsWith("D500V2")) ||
                        (b.name().toUpper().startsWith("FBIKE-HEAVY-PRO")) ||
                        (b.name().toUpper().startsWith("NEO BIKE PLUS ")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("PM5")) && !b.name().toUpper().endsWith(QStringLiteral("SKI")) && !b.name().toUpper().endsWith(QStringLiteral("ROW"))) || 
                        (b.name().toUpper().startsWith("L-") && b.name().length() == 11) ||
                        (b.name().toUpper().startsWith("DMASUN-") && b.name().toUpper().endsWith("-BIKE")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("JOROTO-JH30PRO"))) || // Joroto JH30 PRO FTMS, with optional serial suffix
                        (b.name().toUpper().startsWith(QStringLiteral("FIT-BK-"))) ||
                        (b.name().toUpper().startsWith("VFSPINBIKE")) ||
                        (b.name().toUpper().startsWith("RIVO COG")) ||
                        (b.name().toUpper().startsWith("RAVE")) ||
                        (b.name().toUpper().startsWith("TOPUTURE-")) ||
						(b.name().toUpper().startsWith("TOPUTURE TEB")) ||
                        (b.name().toUpper().startsWith("TOPUTURE TBE")) ||
                        (b.name().toUpper().startsWith("BESP-")) ||  // FITFIU BESP 250 indoor bike
                        (b.name().toUpper().startsWith("GLT") && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().toUpper().startsWith("SPORT01-") && deviceHasService(b, QBluetoothUuid((quint16)0x1826))) || // Labgrey Magnetic Exercise Bike https://www.amazon.co.uk/dp/B0CXMF1NPY?_encoding=UTF8&psc=1&ref=cm_sw_r_cp_ud_dp_PE420HA7RD7WJBZPN075&ref_=cm_sw_r_cp_ud_dp_PE420HA7RD7WJBZPN075&social_share=cm_sw_r_cp_ud_dp_PE420HA7RD7WJBZPN075&skipTwisterOG=1
                        (b.name().toUpper().startsWith("DFIT-L-B-")) || // DFIT FTMS bike (e.g. DFIT-L-B-02066)
                        (b.name().toUpper().startsWith("GB3.0-")) || // Gymstick GB3.0 FTMS bike
                        (b.name().toUpper().startsWith(QStringLiteral("ZV-")) && b.name().length() == 9) || // Sportstech SX600 FTMS (e.g. ZV-C47306)
                        (b.name().toUpper().startsWith("FS-YK-") && !fitshow_rower) ||
						(b.name().toUpper().startsWith("T600E_")) ||
                        (b.name().toUpper().startsWith("SPEEDBIKE S2")) || // Maxxus Speedbike S2
						(b.name().toUpper().startsWith("B56-")) || // Titan Life B56 bike
                        // KingSmith FTMS bikes, names from the KS Fit app model list
                        (b.name().toUpper().startsWith("KS-WT-BW1PI")) ||
                        (b.name().toUpper().startsWith("KS-WT-BW1PW")) ||
                        (b.name().toUpper().startsWith("KS-MD-BDC002")) ||
                        (b.name().toUpper().startsWith("KS-MD-B08SW")) ||
                        (b.name().toUpper().startsWith("KS-MD-B08SK")) ||
                        (b.name().toUpper().startsWith("KS-MST-AI TECH")) ||
                        (b.name().toUpper().startsWith("KS-TM-MRB1")) ||
                        ((b.name().toUpper().startsWith(QStringLiteral("HT")) && (b.name().length() == 10) &&
                          !ftms_bike.contains(QZSettings::default_ftms_bike))) ||
                        (b.name().toUpper().startsWith("ZUMO")) || (b.name().toUpper().startsWith("XS08-")) ||
                        (b.name().toUpper().startsWith("B94")) || (b.name().toUpper().startsWith("STAGES BIKE")) ||
                        isDyacoModelName(b.name(), dyacoFtmsBikes()) || // Dyaco (Sole/Spirit/Xterra) FTMS bikes
                        (b.name().toUpper().startsWith("NERO")) || (b.name().toUpper().startsWith("SUITO")) || (b.name().toUpper().startsWith("D2RIDE")) ||
                        (b.name().toUpper().startsWith("DIRETO X")) || (b.name().toUpper().startsWith("MERACH-667-")) ||
                        (b.name().toUpper().startsWith("USDC-D700-")) ||
						(b.name().toUpper().startsWith(QStringLiteral("TF04-S201-"))) ||                           // Salter S30
                        (b.name().toUpper().startsWith("VIFHTR2.1") && !toorx_bike) ||
						(b.name().toUpper().startsWith("RCR-")) || // Van Rysel RCR (Decathlon)
						(b.name().toUpper().startsWith(QStringLiteral("S-30"))) || // Salter S-30
						!b.name().compare(ftms_bike, Qt::CaseInsensitive) || (b.name().toUpper().startsWith("SMB1")) ||
                        (b.name().toUpper().startsWith("AB300S-")) || (b.name().toUpper().startsWith("AB350S-")) || (b.name().toUpper().startsWith("AB400S-")) || // Bodytone Active Bike 300/350/400
                        (b.name().toUpper().startsWith("AB500SMS-")) || !b.name().compare(QStringLiteral("AB500SMS"), Qt::CaseInsensitive) || // Bodytone Active Bike 500, as in ftmsbike.cpp
                        (b.name().toUpper().startsWith("UBIKE FTMS")) || (b.name().toUpper().startsWith("INRIDE")) ||
                        (b.name().toUpper().startsWith("INCONDI")) || // inCondi S150i
                        (b.name().toUpper().startsWith("YPBM") && b.name().length() == 10) ||
                        (QRegularExpression(QStringLiteral("^XQ\\d{10}$"), QRegularExpression::CaseInsensitiveOption)
                             .match(b.name())
                             .hasMatch() &&
                         !b.name().toUpper().startsWith(QStringLiteral("XQ01")))) && // XQ01: Volava treadmill, not a bike
                        !QRegularExpression(QStringLiteral("^ADIDAS\\d{4,}$"), QRegularExpression::CaseInsensitiveOption)
                            .match(b.name())
                            .hasMatch() &&
                        ftms_rower.contains(QZSettings::default_ftms_rower) &&
                       !ftmsBike && !ftmsRower && !snodeBike && !fitPlusBike && !stagesBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                ftmsBike = new ftmsbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(ftmsBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(ftmsBike, &ftmsbike::debug, this, &bluetooth::debug);
                ftmsBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(ftmsBike);
            } else if ((b.name().toUpper().startsWith("KICKR SNAP") || b.name().toUpper().startsWith("KICKR BIKE") ||
                        b.name().toUpper().startsWith("KICKR ROLLR") ||
                        b.name().toUpper().startsWith("KICKR CORE") ||
                        (b.name().toUpper().startsWith("KICKR MOVE ")) ||
                        (b.name().toUpper().startsWith("HOI FRAME ")) ||
                        (b.name().toUpper().startsWith("HAMMER ") && saris_trainer) ||
                        (b.name().toUpper().startsWith("WAHOO KICKR"))) &&
                       !wahooKickrSnapBike && !ftmsBike && filter) {
                // the wheel circumference question (homeform::wahooWheelQuestionPending) is only for the first
                // connection. The key is written here, at the first discovery of a Wahoo trainer, before the last
                // device is: if this trainer already was the last device, the user connected it before the
                // question existed and is not asked; otherwise QZ asks, also after a connection that failed
                if (!settings.contains(QZSettings::wahoo_wheel_question_answered)) {
                    settings.setValue(QZSettings::wahoo_wheel_question_answered,
                                      settings.value(QZSettings::bluetooth_lastdevice_name,
                                                     QZSettings::default_bluetooth_lastdevice_name)
                                              .toString() == b.name());
                }
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                wahooKickrSnapBike =
                    new wahookickrsnapbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(wahooKickrSnapBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(wahooKickrSnapBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(wahooKickrSnapBike, &wahookickrsnapbike::debug, this, &bluetooth::debug);
                wahooKickrSnapBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(wahooKickrSnapBike);
            } else if (((b.name().toUpper().startsWith("BIKE ") && (flywheel_life_fitness_ic8 || life_fitness_ic5) == false && technogym_bike && b.name().midRef(5).toInt() > 0) ||
                        b.name().toUpper().startsWith("MYCYCLING")) &&
                       !technogymBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                technogymBike =
                    new technogymbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(technogymBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(wahooKickrSnapBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(technogymBike, &technogymbike::debug, this, &bluetooth::debug);
                technogymBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(technogymBike);
            } else if (((b.name().toUpper().startsWith("JFIC")) // HORIZON GR7
                        ) &&
                       !horizonGr7Bike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                horizonGr7Bike =
                    new horizongr7bike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(horizonGr7Bike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(horizonGr7Bike, &horizongr7bike::debug, this, &bluetooth::debug);
                horizonGr7Bike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(horizonGr7Bike);
            } else if (((b.name().toUpper().startsWith("SMART CONTROL"))
                        ) &&
                       !kineticInroadBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kineticInroadBike =
                    new kineticinroadbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(kineticInroadBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                //connect(kineticInroadBike, &kineticinroadbike::debug, this, &bluetooth::debug);
                kineticInroadBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(kineticInroadBike);
            }
            else if ((b.name().toUpper().startsWith(QStringLiteral("ERGO C12")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KETTLER C12"))) &&
                       !kettlerC12Bike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kettlerC12Bike = new kettlerc12bike(noWriteResistance, noHeartService, testResistance,
                                                     bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(kettlerC12Bike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(kettlerC12Bike, &kettlerc12bike::debug, this, &bluetooth::debug);
                kettlerC12Bike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(kettlerC12Bike);
            }
#ifndef Q_OS_IOS
            else if (bh_spada_2 &&
                     (upperDeviceName == QStringLiteral("COACH S") ||
                      upperDeviceName.startsWith(QStringLiteral("COACH S "))) &&
                     !kettlerCoachRower && filter) {
                // Coach S uses Classic SPP but its rowing command set differs
                // from the Kettler Classic bike. Do not route it as a bike.
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kettlerCoachRower = new kettlercoachrower(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(kettlerCoachRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(kettlerCoachRower, &kettlercoachrower::debug, this, &bluetooth::debug);
                connect(kettlerCoachRower, &kettlercoachrower::disconnected, this, &bluetooth::restart,
                        Qt::QueuedConnection);
                kettlerCoachRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(kettlerCoachRower);
            } else if (bh_spada_2 &&
                       upperDeviceName.startsWith(QStringLiteral("RACER S")) &&
                       !kettlerClassicBike && filter) {
                // Preserve the unchanged Classic bike route for Racer S.
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                kettlerClassicBike = new kettlerclassicbike(noWriteResistance, noHeartService, testResistance,
                                                            bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(kettlerClassicBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(kettlerClassicBike, &kettlerclassicbike::debug, this, &bluetooth::debug);
                connect(kettlerClassicBike, &kettlerclassicbike::disconnected, this, &bluetooth::restart,
                        Qt::QueuedConnection);
                kettlerClassicBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(kettlerClassicBike);
            }
#endif
            else if ((b.name().toUpper().startsWith(QStringLiteral("STAGES ")) ||
                        (b.name().toUpper().startsWith("TACX SATORI")) ||
                        (b.name().toUpper().startsWith("RACER S") && !bh_spada_2) ||
                        ((b.name().toUpper().startsWith("KU")) && b.name().length() == 2) ||
                        (b.name().toUpper().startsWith("ELITETRAINER")) ||
                        (b.name().toUpper().startsWith("MISURO B+")) ||
                        (b.name().toUpper().startsWith("TOUR 600")) ||
                        (b.name().toUpper().startsWith("SMART+ #")) ||
                        (b.name().toUpper().startsWith("PHANTOM+ #")) || // BODY BIKE Phantom+, same module as SMART+
                        stagesbike::isMyxSensorName(b.name()) ||          // MYX bike sensor "BKSNSR<serial>", XOR-masked
                        (b.name().toUpper().startsWith(QStringLiteral("QD")) && b.name().length() == 2) ||
                        (b.name().toUpper().startsWith(QStringLiteral("RM")) && b.name().length() == 2) ||
                        (b.name().toUpper().startsWith(QStringLiteral("DR")) && b.name().length() == 2) ||
                        (b.name().toUpper().startsWith(QStringLiteral("DFC")) && b.name().length() == 3) ||
                        (b.name().toUpper().startsWith(QStringLiteral("THINK A")) && b.name().length() == 18) ||
                        (b.name().toUpper().startsWith(QStringLiteral("ASSIOMA")) &&
                         powerSensorName.startsWith(QStringLiteral("Disabled")))) &&
                       !stagesBike && !ftmsBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                stagesBike = new stagesbike(noWriteResistance, noHeartService, false);
                // stateFileRead();
                emit deviceConnected(b);
                connect(stagesBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(stagesBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(stagesBike, &stagesbike::debug, this, &bluetooth::debug);
                // connect(stagesBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(stagesBike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                stagesBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(stagesBike);
            } else {
                firstChainMatched = false;
            }
            if (firstChainMatched) {
                continue;
            }
            // second part of the device chain
            if (b.name().toUpper().startsWith(QStringLiteral("SMARTROW")) && !b.name().toUpper().startsWith(QStringLiteral("SMARTROWER")) && ftms_rower.contains(QZSettings::default_ftms_rower) && !smartrowRower && filter) { // Issue #4033
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                smartrowRower =
                    new smartrowrower(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(smartrowRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(smartrowRower, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(smartrowRower, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(v, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(smartrowRower, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                smartrowRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(smartrowRower);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("PM5")) &&
                        b.name().toUpper().endsWith(QStringLiteral("SKI"))) &&
                       !concept2Skierg && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                concept2Skierg = new concept2skierg(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(concept2Skierg, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(concept2Skierg, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(concept2Skierg, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(v, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(concept2Skierg, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                concept2Skierg->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(concept2Skierg);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("MRK-R28-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MRK-R02-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("XWROW-"))) && // FitPlus rower protocol (02 44 ... 03)
                       !isConfiguredFtmsRowerDevice && !fitPlusRower && filter) {
                // Support case: matthieu.f.graveleau@gmail.com, debug-Wed_Sep_9_22_16_00_2026.log.txt.
                // The R28 advertises FTMS, but QZ 2.20.29 successfully used the proprietary FFF0 Merach protocol.
                // The R02 also responds to the same proprietary polling commands.
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                fitPlusRower = new fitplusrower(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                bikeResistanceGain);
                emit deviceConnected(b);
                connect(fitPlusRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                fitPlusRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(fitPlusRower);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("CR 00")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KAYAKPRO")) ||
                        b.name().toUpper().startsWith(QStringLiteral("WHIPR")) ||
                        b.name().toUpper().startsWith(QStringLiteral("H-181-")) ||
                        // FED Fitness app (Feier / YOSUDA) FTMS rowers, names from its rower name list
                        b.name().toUpper().startsWith(QStringLiteral("YOSUDA-RM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FEIER-RM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("NICEDAY-RM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YSD-RM")) ||
                        b.name().toUpper().startsWith(QStringLiteral("S4 COMMS")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-WLT")) || // KS-WLT-W1
                        // KingSmith FTMS rowers, names from the KS Fit app model list
                        b.name().toUpper().startsWith(QStringLiteral("KS-HT-")) || // KS-HT-WMX-Ultra, -RS4, -WR3L, -Y3P
                        b.name().toUpper().startsWith(QStringLiteral("KS-WM10")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-ZJ-WM10PRO")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-MK-WM10PRO")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-JD-BRW01")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-JD-KRW01")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KS-MST-RW01")) ||
                        b.name().toUpper().startsWith(QStringLiteral("I-ROWER")) ||
                        b.name().toUpper().startsWith(QStringLiteral("FIT-RW-")) || // Sportstech PROwer (e.g. FIT-RW-5500)
                        b.name().toUpper().startsWith(QStringLiteral("YS_R1PLUS")) || // Yesoul R1 Plus
                        b.name().toUpper().startsWith(QStringLiteral("YS_R1_")) ||    // Yesoul R1
                        b.name().toUpper().startsWith(QStringLiteral("MRK-CRYDN-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MRK-R06-")) ||
						b.name().toUpper().startsWith(QStringLiteral("MRK-R15-")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("MRK-R11S-")) && !iconsole_rower) ||
                        b.name().toUpper().startsWith(QStringLiteral("YOROTO-RW-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SF-RW")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SMARTROWER")) || // Chaoke 107a magnetic rowing machine (Discussion #4029)
                        b.name().toUpper().startsWith(QStringLiteral("NORDLYS")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ROWER ")) ||
                        b.name().toUpper().startsWith(QStringLiteral("COACH 2")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ROGUE CONSOLE ")) ||
                        b.name().toUpper().startsWith(QStringLiteral("DFIT-L-R")) ||
                        b.name().toUpper().startsWith(QStringLiteral("AIRBORNE-")) || // Oxygen Fitness Airborne FTMS rower
                        isDyacoModelName(b.name(), dyacoFtmsRowers()) || // Dyaco (Sole/Spirit/Xterra) FTMS rowers
                        !b.name().compare(ftms_rower, Qt::CaseInsensitive) ||
                        (b.name().toUpper().startsWith(QStringLiteral("PM5")) &&
                         b.name().toUpper().endsWith(QStringLiteral("ROW")))) &&
                       !ftmsRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                ftmsRower = new ftmsrower(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(ftmsRower, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(ftmsRower, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(ftmsRower, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(v, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(ftmsRower, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                ftmsRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(ftmsRower);
            } else if ((b.name().toUpper().startsWith(QLatin1String("ECH-EC-SPT"))) &&
                       !echelonStairclimber && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                echelonStairclimber = new echelonstairclimber(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(echelonStairclimber, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonRower, SIGNAL(disconnected()), this, SLOT(restart())); connect(echelonStride,
                connect(echelonStairclimber, &echelonstairclimber::debug, this, &bluetooth::debug);
                connect(echelonStairclimber, &echelonstairclimber::speedChanged, this, &bluetooth::speedChanged);
                connect(echelonStairclimber, &echelonstairclimber::inclinationChanged, this, &bluetooth::inclinationChanged);
                echelonStairclimber->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(echelonStairclimber);
            } else if (b.name().toUpper().startsWith(QLatin1String("SF-S")) &&
                       !sunnyfitStepper && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                sunnyfitStepper = new sunnyfitstepper(this->pollDeviceTime, noConsole, noHeartService);
                emit deviceConnected(b);
                connect(sunnyfitStepper, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(sunnyfitStepper, &sunnyfitstepper::debug, this, &bluetooth::debug);
                connect(sunnyfitStepper, &sunnyfitstepper::speedChanged, this, &bluetooth::speedChanged);
                connect(sunnyfitStepper, &sunnyfitstepper::inclinationChanged, this, &bluetooth::inclinationChanged);
                sunnyfitStepper->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(sunnyfitStepper);
            } else if ((b.name().toUpper().startsWith(QLatin1String("ECH-STRIDE")) ||
                        b.name().toUpper().startsWith(QLatin1String("ECH-UK-")) ||
                        b.name().toUpper().startsWith(QLatin1String("ECH-FR-")) ||
                        b.name().toUpper().startsWith(QLatin1String("STRIDE")) ||
                        b.name().toUpper().startsWith(QLatin1String("STRIDE6S-")) ||
                        b.name().toUpper().startsWith(QLatin1String("ECH-SD-SPT"))) &&
                       !echelonStride && !echelonStairclimber && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                echelonStride = new echelonstride(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(echelonStride, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonRower, SIGNAL(disconnected()), this, SLOT(restart())); connect(echelonStride,
                connect(echelonStride, &echelonstride::debug, this, &bluetooth::debug);
                connect(echelonStride, &echelonstride::speedChanged, this, &bluetooth::speedChanged);
                connect(echelonStride, &echelonstride::inclinationChanged, this, &bluetooth::inclinationChanged);
                echelonStride->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(echelonStride);
            } else if ((b.name().toUpper().startsWith(QLatin1String("Q37"))) && !octaneElliptical && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                octaneElliptical = new octaneelliptical(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(octaneElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(octaneElliptical, SIGNAL(disconnected()), this, SLOT(restart())); connect(echelonStride,
                connect(octaneElliptical, &octaneelliptical::debug, this, &bluetooth::debug);
                connect(octaneElliptical, &octaneelliptical::speedChanged, this, &bluetooth::speedChanged);
                connect(octaneElliptical, &octaneelliptical::inclinationChanged, this, &bluetooth::inclinationChanged);
                octaneElliptical->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(octaneElliptical);
            } else if ((b.name().toUpper().startsWith(QLatin1String("ZR7")) ||
                        b.name().toUpper().startsWith(QLatin1String("ZR8"))) &&
                       !octaneTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                octaneTreadmill = new octanetreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(octaneTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(octaneTreadmill, SIGNAL(disconnected()), this, SLOT(restart())); connect(echelonStride,
                connect(octaneTreadmill, &octanetreadmill::debug, this, &bluetooth::debug);
                connect(octaneTreadmill, &octanetreadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(octaneTreadmill, &octanetreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                octaneTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(octaneTreadmill);
            } else if ((b.name().toUpper().startsWith(QLatin1String("RZ_TREADMIL"))) && !ziproTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                ziproTreadmill = new ziprotreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(ziproTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(ziproTreadmill, SIGNAL(disconnected()), this, SLOT(restart())); connect(echelonStride,
                connect(ziproTreadmill, &ziprotreadmill::debug, this, &bluetooth::debug);
                connect(ziproTreadmill, &ziprotreadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(ziproTreadmill, &ziprotreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                ziproTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(ziproTreadmill);
            } else if ((b.name().toUpper().startsWith(QLatin1String("LIFESPAN"))) &&
                       settings.value(QZSettings::lifespan_bike, QZSettings::default_lifespan_bike).toBool() &&
                       !lifespanBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                lifespanBike = new lifespanbike(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                bikeResistanceGain);
                emit deviceConnected(b);
                connect(lifespanBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(lifespanBike, &lifespanbike::debug, this, &bluetooth::debug);
                lifespanBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(lifespanBike);
            } else if ((b.name().toUpper().startsWith(QLatin1String("LIFESPAN"))) &&
                       !settings.value(QZSettings::lifespan_bike, QZSettings::default_lifespan_bike).toBool() &&
                       !lifespanTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                lifespanTreadmill = new lifespantreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(lifespanTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(ziproTreadmill, SIGNAL(disconnected()), this, SLOT(restart())); connect(echelonStride,
                connect(lifespanTreadmill, &lifespantreadmill::debug, this, &bluetooth::debug);
                connect(lifespanTreadmill, &lifespantreadmill::speedChanged, this, &bluetooth::speedChanged);
                connect(lifespanTreadmill, &lifespantreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                lifespanTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(lifespanTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("ECH-ROW")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ROWSPORT")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ROW-7S-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ROW-S"))) &&
                       !echelonRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                echelonRower =
                    new echelonrower(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(echelonRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonRower, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(echelonRower, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(echelonRower, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonRower, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                echelonRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(echelonRower);
            } else if (b.name().startsWith(QStringLiteral("ECH")) && !echelonRower && !echelonStride && !echelonStairclimber && !ftmsBike &&
                       !echelonConnectSport && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                echelonConnectSport = new echelonconnectsport(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                              bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(echelonConnectSport, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(echelonConnectSport, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                echelonConnectSport->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(echelonConnectSport);
            } else if (b.name().toUpper().startsWith(QStringLiteral("WLT8266BM")) && !apexBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                apexBike = new apexbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(apexBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                apexBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(apexBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("XQ")) && b.name().length() == 12 &&
                       !b.name().toUpper().startsWith(QStringLiteral("XQ01")) && // XQ01: Volava treadmill, not a bike
                       !volavaBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                volavaBike = new volavabike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(volavaBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                volavaBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(volavaBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("BKOOLSMARTPRO")) ||
                        b.name().toUpper().startsWith(QStringLiteral("BKOOLFBIKE")) ||            
                        b.name().toUpper().startsWith(QStringLiteral("BKOOLFITNESSBIKE"))) && !bkoolBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                bkoolBike = new bkoolbike(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(bkoolBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(bkoolBike, &bkoolbike::debug, this, &bluetooth::debug);
                bkoolBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(bkoolBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("FEAQ51A_")) && !freebeatBoomBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                freebeatBoomBike =
                    new freebeatboombike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(freebeatBoomBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(freebeatBoomBike, &freebeatboombike::debug, this, &bluetooth::debug);
                freebeatBoomBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(freebeatBoomBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("MEPANEL")) && !mepanelBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                mepanelBike =
                    new mepanelbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(mepanelBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                mepanelBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(mepanelBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("SCHWINN 170/270"))) && !schwinn170Bike &&
                       filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                schwinn170Bike =
                    new schwinn170bike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(schwinn170Bike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(schwinn170Bike, &schwinn170bike::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                schwinn170Bike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(schwinn170Bike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("IC BIKE")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("C7-")) && b.name().length() != 17) ||
                        b.name().toUpper().startsWith(QStringLiteral("C9/C10"))) &&
                       !schwinnIC4Bike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                schwinnIC4Bike = new schwinnic4bike(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(schwinnIC4Bike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(schwinnIC4Bike, &schwinnic4bike::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                schwinnIC4Bike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(schwinnIC4Bike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("EW-BK")) || 
                        (b.name().toUpper().startsWith(QStringLiteral("AF")) && b.name().length() == 7)) // AF7019E
                         && !sportsTechBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                sportsTechBike = new sportstechbike(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                    bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(sportsTechBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(sportsTechBike, &sportstechbike::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                sportsTechBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(sportsTechBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("EW-EP-")) && !sportsTechElliptical && !horizonTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                sportsTechElliptical = new sportstechelliptical(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                    bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(sportsTechElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(echelonConnectSport, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(sportsTechElliptical, &sportstechelliptical::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                sportsTechElliptical->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(sportsTechElliptical);
            } else if (fitshow_rower && fitshowrower::isFitshowRowerDeviceName(b.name()) && !fitShowRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                fitShowRower = new fitshowrower(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(fitShowRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(fitShowRower, &fitshowrower::debug, this, &bluetooth::debug);
                fitShowRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(fitShowRower);
            } else if (b.name().toUpper().startsWith(QStringLiteral("EW-ST-")) && !sportsTechRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                sportsTechRower = new sportstechrower(noWriteResistance, noHeartService, bikeResistanceOffset,
                                                      bikeResistanceGain);
                emit deviceConnected(b);
                connect(sportsTechRower, &bluetoothdevice::connectedAndDiscovered, this,
                       &bluetooth::connectedAndDiscovered);
                connect(sportsTechRower, &sportstechrower::debug, this, &bluetooth::debug);
                sportsTechRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(sportsTechRower);
            } else if (((upperDeviceName.startsWith(QStringLiteral("CARDIOFIT")) && !cardiofitRower) ||
                        ((b.name().toUpper().startsWith(QStringLiteral("HT")) && b.name().length() == 10) &&
                         ftms_bike.contains(QZSettings::default_ftms_bike)) ||
                        (b.name().toUpper().contains(QStringLiteral("CARE")) &&
                         b.name().length() == 11 &&
                         !b.name().toUpper().startsWith(QStringLiteral("CARE11216+"))) ||
                        sportsplusbike::isCareSportsPlusBike13Name(b.name())) // CARE9040177, CARE113770737
                       && !sportsPlusBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                sportsPlusBike = new sportsplusbike(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(sportsPlusBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(sportsPlusBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(sportsPlusBike, &sportsplusbike::debug, this, &bluetooth::debug);
                // connect(sportsPlusBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(sportsPlusBike, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                sportsPlusBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(sportsPlusBike);
            } else if ((cardiofitRower ||
                        (b.name().toUpper().contains(QStringLiteral("CARE")) && b.name().length() >= 12 &&
                         !sportsplusbike::isCareSportsPlusBike13Name(b.name()) &&
                         !b.name().toUpper().startsWith(QStringLiteral("CARE11216+"))) ||  // CARE968300122, CARE10692135
                       (b.name().toUpper().startsWith(QStringLiteral("VMAX"))))
                       && !sportsPlusRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                sportsPlusRower = new sportsplusrower(noWriteResistance, noHeartService, cardiofitRower);
                // stateFileRead();
                emit deviceConnected(b);
                connect(sportsPlusRower, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(sportsPlusBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(sportsPlusRower, &sportsplusrower::debug, this, &bluetooth::debug);
                // connect(sportsPlusBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(sportsPlusBike, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                sportsPlusRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(sportsPlusRower);
            } else if ((b.name().startsWith(yesoulbike::bluetoothName) || 
                        b.name().toUpper().startsWith("YS_G1M_") ||
                        b.name().toUpper().startsWith("X_EAGLE_")) && !yesoulBike && filter && // X_EAGLE_: XPLoRER S3, no FTMS
                       b.name().compare(ftms_treadmill, Qt::CaseInsensitive) && b.name().compare(ftms_bike, Qt::CaseInsensitive)) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                yesoulBike =
                    new yesoulbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(yesoulBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(yesoulBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(yesoulBike, &yesoulbike::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                yesoulBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(yesoulBike);
            } else if ((b.name().startsWith(QStringLiteral("I_EB")) || b.name().startsWith(QStringLiteral("I_SB")) ||
                        b.name().toUpper().contains(QStringLiteral("_IFIT_BIKE"))) &&
                       !proformBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                proformBike =
                    new proformbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(proformBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformBike, &proformbike::debug, this, &bluetooth::debug);
                // connect(proformBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(proformBike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                proformBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(proformBike);
            } else if ((b.name().startsWith(QStringLiteral("I_TL")) || b.name().startsWith(QStringLiteral("I_IT")) ||
                        b.name().toUpper().contains(QStringLiteral("_IFIT TREADMILL"))) &&
                       !proformTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                proformTreadmill = new proformtreadmill(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(proformTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformtreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(proformTreadmill, &proformtreadmill::debug, this, &bluetooth::debug);
                // connect(proformtreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(proformtreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                proformTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(proformTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("ESANGLINKER")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ESLINKER"))) && !eslinkerTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                eslinkerTreadmill = new eslinkertreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(eslinkerTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformtreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(eslinkerTreadmill, &eslinkertreadmill::debug, this, &bluetooth::debug);
                // connect(proformtreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(proformtreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                eslinkerTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(eslinkerTreadmill);
            } else if (b.name().toUpper().startsWith(QStringLiteral("PITPAT-T")) && !deerrunTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                deerrunTreadmill = new deerruntreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(deerrunTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(proformtreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(deerrunTreadmill, &deerruntreadmill::debug, this, &bluetooth::debug);
                // connect(proformtreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(proformtreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                deerrunTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(deerrunTreadmill);
            } else if (b.name().toUpper().startsWith(QStringLiteral("PAFERS_")) && !pafersTreadmill &&
                       (pafers_treadmill || pafers_treadmill_bh_iboxster_plus) && !pafers_rower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                pafersTreadmill = new paferstreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(pafersTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(pafersTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(pafersTreadmill, &paferstreadmill::debug, this, &bluetooth::debug);
                // connect(pafersTreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(pafersTreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                pafersTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(pafersTreadmill);


            } else if (connectMoxyOrCoreSensor(b)) {
                // connected in the condition
            } else if (b.name().toUpper().startsWith(QStringLiteral("BOWFLEX T")) && !bowflexT216Treadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                bowflexT216Treadmill = new bowflext216treadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(bowflexT216Treadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(bowflexTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(bowflexT216Treadmill, &bowflext216treadmill::debug, this, &bluetooth::debug);
                // connect(bowflexTreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(bowflexTreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                bowflexT216Treadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(bowflexT216Treadmill);
            } else if (b.name().toUpper().startsWith(QStringLiteral("CROSSROPE")) && !crossRope && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                crossRope = new crossrope(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(crossRope, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(crossRope, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(crossRope, &crossrope::debug, this, &bluetooth::debug);
                // connect(crossRope, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(crossRope, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                crossRope->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(crossRope);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("NAUTILUS T")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SCHWINN T")) ||
                        b.name().toUpper().startsWith(QStringLiteral("SCHWINN 570T"))) &&
                       !nautilusTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                nautilusTreadmill = new nautilustreadmill(this->pollDeviceTime, noConsole, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(nautilusTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(nautilusTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(nautilusTreadmill, &nautilustreadmill::debug, this, &bluetooth::debug);
                // connect(nautilusTreadmill, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(nautilusTreadmill, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                nautilusTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(nautilusTreadmill);
            } else if ((b.name().startsWith(QStringLiteral("Flywheel")) ||
                        // Tomahawk IC7: IC7-BIKE-1... advertises only the ICG (Nordic UART) service
                        b.name().toUpper().startsWith(QStringLiteral("IC7-BIKE-")) ||
                        // BIKE 1, BIKE 2, BIKE 3...
                        (b.name().toUpper().startsWith(QStringLiteral("BIKE")) && (flywheel_life_fitness_ic8 || life_fitness_ic5) == true &&
                         b.name().length() == 6)) &&
                       !flywheelBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                flywheelBike = new flywheelbike(noWriteResistance, noHeartService);
                // stateFileRead();
                emit deviceConnected(b);
                connect(flywheelBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(flywheelBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(flywheelBike, &flywheelbike::debug, this, &bluetooth::debug);
                // connect(echelonConnectSport, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(echelonConnectSport, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                flywheelBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(flywheelBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("MCF-"))) && !mcfBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                mcfBike = new mcfbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // stateFileRead();
                emit deviceConnected(b);
                connect(mcfBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(mcfBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(mcfBike, &mcfbike::debug, this, &bluetooth::debug);
                // connect(mcfBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // connect(mcfBike, SIGNAL(inclinationChanged(double)), this,
                // SLOT(inclinationChanged(double)));
                mcfBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(mcfBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("ICONSOLE+")) && !iconsole && trx_route_key) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                iconsole = new iconsolebike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(iconsole, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(iconsole, &iconsolebike::debug, this, &bluetooth::debug);
                iconsole->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(iconsole);
            } else if ((b.name().startsWith(QStringLiteral("TRX ROUTE KEY")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MASTERT40-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("BH DUALKIT TREAD")) ||
                        b.name().toUpper().startsWith(QStringLiteral("TF-T")) ||
                        b.name().toUpper().startsWith(QStringLiteral("BH-TR-"))) && !toorx && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                toorx = new toorxtreadmill();
                emit deviceConnected(b);
                connect(toorx, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(toorx, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(toorx, &toorxtreadmill::debug, this, &bluetooth::debug);
                toorx->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(toorx);
            } else if (((b.name().toUpper().startsWith(QStringLiteral("BH DUALKIT")) && !b.name().toUpper().startsWith(QStringLiteral("BH DUALKIT TREAD"))) ||
                        b.name().toUpper().startsWith(QStringLiteral("BH-"))) && !iConceptBike && !toorx &&
                       !iconcept_elliptical && !iconsole && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                iConceptBike = new iconceptbike();
                emit deviceConnected(b);
                connect(iConceptBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(toorx, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(iConceptBike, &iconceptbike::debug, this, &bluetooth::debug);
                iConceptBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(iConceptBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("BH DUALKIT"))) && !iConceptElliptical &&
                       iconcept_elliptical && !iconsole && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                iConceptElliptical =
                    new iconceptelliptical(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(iConceptElliptical, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(toorx, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(iConceptElliptical, &iconceptelliptical::debug, this, &bluetooth::debug);
                iConceptElliptical->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(iConceptElliptical);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("XT385")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("XT485"))  && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        b.name().toUpper().startsWith(QStringLiteral("XT800")) ||
                        b.name().toUpper().startsWith(QStringLiteral("XT900"))) &&
                       !spiritTreadmill && !horizonTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                spiritTreadmill = new spirittreadmill();
                emit deviceConnected(b);
                connect(spiritTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(spiritTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(spiritTreadmill, &spirittreadmill::debug, this, &bluetooth::debug);
                connect(spiritTreadmill, &spirittreadmill::inclinationChanged, this, &bluetooth::inclinationChanged);
                spiritTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(spiritTreadmill);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("RUNNERT")) ||
                        deviceHasService(b, QBluetoothUuid(QStringLiteral("e54eaa50-371b-476c-99a3-74d267e3edae")))) && // Activio service, any name
                       !activioTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                activioTreadmill = new activiotreadmill();
                emit deviceConnected(b);
                connect(activioTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(activioTreadmill, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(activioTreadmill, &activiotreadmill::debug, this, &bluetooth::debug);
                activioTreadmill->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(activioTreadmill);
            } else if (((deviceName.startsWith(QStringLiteral("TOORX"))) ||
                        (deviceName.startsWith(QStringLiteral("V-RUN"))) ||
                        (upperDeviceName.startsWith(QStringLiteral("K80_"))) ||
                        (upperDeviceName.startsWith(QStringLiteral("I-CONSOLE+"))) ||
                        (upperDeviceName.startsWith(QStringLiteral("ICONSOLE+"))) ||
                        (upperDeviceName.startsWith(QStringLiteral("I-RUNNING"))) ||
                        (upperDeviceName.startsWith(QStringLiteral("DKN RUN"))) ||
                        (upperDeviceName.startsWith(QStringLiteral("ADIDAS "))) ||
                        (upperDeviceName.startsWith(QStringLiteral("REEBOK"))) ||
                        (flow_fitness_runner_dtm2000i &&
                         trxappgateusbtreadmill::isFlowFitnessDeviceName(deviceName))) &&
                       deviceName.compare(ftms_treadmill, Qt::CaseInsensitive) &&
                       !horizonTreadmill &&
                       !trxappgateusb && !trxappgateusbBike && !toorx_bike && !toorx_ftms && !toorx_ftms_treadmill && !iconsole_elliptical && !iconsole_rower && ftms_elliptical.contains(QZSettings::default_ftms_elliptical) &&
                           ftms_bike.contains(QZSettings::default_ftms_bike) &&
                       filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                trxappgateusb = new trxappgateusbtreadmill();
                emit deviceConnected(b);
                connect(trxappgateusb, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(trxappgateusb, &trxappgateusbtreadmill::debug, this, &bluetooth::debug);
                trxappgateusb->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(trxappgateusb);
            } else if (isTrxAppGateUsbBikeTC ||
                        (upperDeviceName.startsWith(QStringLiteral("TUN ")) ||
                        upperDeviceName.startsWith(QStringLiteral("FITHIWAY")) ||
                        upperDeviceName.startsWith(QStringLiteral("FIT HI WAY")) ||
                        upperDeviceName.startsWith(QStringLiteral("BODYSCULPTURE")) ||
                        upperDeviceName.startsWith(QStringLiteral("CARE11216+")) ||
                        upperDeviceName.startsWith(QStringLiteral("BIKZU_")) ||
                        upperDeviceName.startsWith(QStringLiteral("PASYOU-")) ||
                        upperDeviceName.startsWith(QStringLiteral("VIRTUFIT")) ||
                        upperDeviceName.startsWith(QStringLiteral("IBIKING+")) ||
                        isRI009R ||
                        (QRegularExpression(QStringLiteral("^ADIDAS\\d{4,}$"), QRegularExpression::CaseInsensitiveOption)
                             .match(deviceName)
                             .hasMatch()) ||
                        ((deviceName.startsWith(QStringLiteral("TOORX")) ||
                          upperDeviceName.startsWith(QStringLiteral("I-CONSOIE+")) ||
                          upperDeviceName.startsWith(QStringLiteral("I-CONSOLE+")) ||
                          upperDeviceName.startsWith(QStringLiteral("ICONSOLE+")) ||
                          upperDeviceName.startsWith(QStringLiteral("VIFHTR2.1")) ||
                          (upperDeviceName.startsWith(QStringLiteral("REEBOK"))) ||
                          upperDeviceName.contains(QStringLiteral("CR011R")) ||
                          (upperDeviceName.startsWith(QStringLiteral("FAL-SPORTS")) && toorx_bike) ||
                          upperDeviceName.startsWith(QStringLiteral("DKN MOTION"))) &&
                         (toorx_bike))) &&
                       !trxappgateusb && !toorx_ftms && !toorx_ftms_treadmill && !trxappgateusbBike && !isConfiguredFtmsRowerDevice && (filter || isRI009R) && !iconsole_elliptical && !iconsole_rower && ftms_elliptical.contains(QZSettings::default_ftms_elliptical) && !csc_as_bike) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                trxappgateusbBike =
                    new trxappgateusbbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(trxappgateusbBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(trxappgateusbBike, &trxappgateusbbike::debug, this, &bluetooth::debug);
                trxappgateusbBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(trxappgateusbBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("X-BIKE"))) && !ultraSportBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                ultraSportBike =
                    new ultrasportbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(ultraSportBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(ultraSportBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(ultraSportBike, &solebike::debug, this, &bluetooth::debug);
                ultraSportBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(ultraSportBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("KEEP_BIKE_")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KEEP_CC_"))) && !keepBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                keepBike = new keepbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(keepBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(keepBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(keepBike, &solebike::debug, this, &bluetooth::debug);
                keepBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(keepBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("LCB")) ||
                        b.name().toUpper().startsWith("LCR") ||
                        b.name().toUpper().startsWith(QStringLiteral("R92")) ||
                        // Spirit XBU55 upright bike on the same 5B ... 5D protocol
                        (b.name().compare(QStringLiteral("XBU55"), Qt::CaseInsensitive) == 0 &&
                         !deviceHasService(b, QBluetoothUuid((quint16)0x1826)))) &&
                       ftms_bike.contains(QZSettings::default_ftms_bike) && !soleBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                soleBike = new solebike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(soleBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(soleBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // connect(soleBike, &solebike::debug, this, &bluetooth::debug);
                soleBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(soleBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("BFCP")) ||
                        (b.name().toUpper().startsWith(QStringLiteral("HT")) && (b.name().length() == 11 || b.name().length() == 12))) &&
                       !skandikaWiriBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                skandikaWiriBike =
                    new skandikawiribike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(skandikaWiriBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(skandikaWiriBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(skandikaWiriBike, &skandikawiribike::debug, this, &bluetooth::debug);
                skandikaWiriBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(skandikaWiriBike);
            } else if (((b.name().toUpper().startsWith("RQ") && b.name().length() == 5) ||
                        (b.name().toUpper().startsWith("R-Q") && b.name().length() > 6 && !power_as_bike) ||
                        (b.name().toUpper().startsWith("SCH130")) || // not a renpho bike an FTMS one
                        ((b.name().startsWith(QStringLiteral("TOORX"))) && toorx_ftms && !toorx_ftms_treadmill)) &&
                       !renphoBike && !snodeBike && !fitPlusBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                renphoBike = new renphobike(noWriteResistance, noHeartService);
                emit(deviceConnected(b));
                connect(renphoBike, SIGNAL(connectedAndDiscovered()), this, SLOT(connectedAndDiscovered()));
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(renphoBike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                renphoBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(renphoBike);
            } else if ((b.name().toUpper().startsWith("PAFERS_")) && !pafersRower && pafers_rower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                pafersRower =
                    new pafersrower(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit(deviceConnected(b));
                connect(pafersRower, SIGNAL(connectedAndDiscovered()), this, SLOT(connectedAndDiscovered()));
                pafersRower->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(pafersRower);
            } else if ((b.name().toUpper().startsWith("PAFERS_")) && !pafersBike && !pafers_treadmill &&
                       !pafers_rower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                pafersBike =
                    new pafersbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit(deviceConnected(b));
                connect(pafersBike, SIGNAL(connectedAndDiscovered()), this, SLOT(connectedAndDiscovered()));
                // connect(pafersBike, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(pafersBike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                pafersBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(pafersBike);
            } else if (((b.name().startsWith(QStringLiteral("FS-")) && snode_bike && !fitshow_rower) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TF-")) && !b.name().toUpper().startsWith(QStringLiteral("TF-T")) &&
                         !horizon_treadmill_force_ftms)) && // TF-769DF2
                       !snodeBike &&
                       !ftmsBike && !fitPlusBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                snodeBike = new snodebike(noWriteResistance, noHeartService);
                emit deviceConnected(b);
                connect(snodeBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                // connect(trxappgateusb, SIGNAL(disconnected()), this, SLOT(restart()));
                connect(snodeBike, &snodebike::debug, this, &bluetooth::debug);
                snodeBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(snodeBike);
            } else if (((b.name().startsWith(QStringLiteral("FS-")) && fitplus_bike && !fitshow_rower) ||
                        b.name().startsWith(QStringLiteral("X100-")) ||
                        (b.name().toUpper().startsWith("H9110 OSAKA")) ||
                        b.name().toUpper().startsWith(QStringLiteral("YPOO-D3")) ||
                        (b.name().startsWith(QStringLiteral("MRK-")) &&
                         !b.name().toUpper().startsWith(QStringLiteral("MRK-T12-")))) &&
                       !fitPlusBike && !fitPlusRower && !ftmsBike && !ftmsRower && !snodeBike && !horizonTreadmill && !trxappgateusbRower && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                fitPlusBike =
                    new fitplusbike(noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                emit deviceConnected(b);
                connect(fitPlusBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                // connect(fitPlusBike, SIGNAL(disconnected()), this, SLOT(restart()));
                // NOTE: Commented due to #358
                // connect(fitPlusBike, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                fitPlusBike->deviceDiscovered(b);
                this->signalBluetoothDeviceConnected(fitPlusBike);
            } else if ((b.name().toUpper().startsWith(QStringLiteral("EW-TM-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("E450"))) &&
                       !focusTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                focusTreadmill = new focustreadmill(this->pollDeviceTime, noConsole, noHeartService);
                emit deviceConnected(b);
                connect(focusTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(focusTreadmill, &focustreadmill::debug, this, &bluetooth::debug);
                focusTreadmill->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, focusTreadmill, &focustreadmill::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(focusTreadmill);
            } else if (((b.name().startsWith(QStringLiteral("FS-")) && !fitshow_rower && !horizonTreadmill && !snode_bike && !fitplus_bike && !ftmsBike && !iconsole_elliptical) ||
                        (b.name().toUpper().startsWith(QStringLiteral("TR510-T"))) ||
                        b.name().toUpper().startsWith(QStringLiteral("ZY-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("ZYBLE-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("KXD-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("WT08-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("WT08C-")) ||
                        b.name().toUpper().startsWith(QStringLiteral("MRK-T12-")) || // Merach T12 Pro uses FitShow control
                        (b.name().toUpper().startsWith(QStringLiteral("NOBLEPRO CONNECT")) && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) || // FTMS
                        (b.name().startsWith(QStringLiteral("SW")) && b.name().length() == 14 &&
                         !b.name().contains('(') && !b.name().contains(')') && !deviceHasService(b, QBluetoothUuid((quint16)0x1826))) ||
                        (b.name().startsWith(QStringLiteral("SW")) && b.name().length() == 15 &&
                         b.name().indexOf('-') == 10) || // FitShow SW fingerprint: SW5731CAXI-0061
                        (b.name().toUpper().startsWith(QStringLiteral("WINFITA"))) || //  also FTMS
                        b.name().toUpper().startsWith(QStringLiteral("TUNTURI T80-")) ||   // FTMS
                        (b.name().toUpper().startsWith(QStringLiteral("SW-BLE"))) ||       // FTMS
                        (b.name().startsWith(QStringLiteral("BF70")))) &&
                       !fitshowTreadmill && !ftmsRower && !isConfiguredFtmsRowerDevice &&
                       !iconsole_elliptical && !horizonTreadmill && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                fitshowTreadmill = new fitshowtreadmill(this->pollDeviceTime, noConsole, noHeartService);
                emit deviceConnected(b);
                connect(fitshowTreadmill, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(fitshowTreadmill, &fitshowtreadmill::debug, this, &bluetooth::debug);
                fitshowTreadmill->deviceDiscovered(b);
                connect(this, &bluetooth::searchingStop, fitshowTreadmill, &fitshowtreadmill::searchingStop);
                if (this->discoveryAgent && !this->discoveryAgent->isActive())
                    emit searchingStop();
                this->signalBluetoothDeviceConnected(fitshowTreadmill);
            } else if (b.name().toUpper().startsWith(QStringLiteral("IC")) && b.name().length() == 8 && !inspireBike &&
                       filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                inspireBike = new inspirebike(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(inspireBike, &bluetoothdevice::connectedAndDiscovered, this,
                        &bluetooth::connectedAndDiscovered);
                connect(inspireBike, &inspirebike::debug, this, &bluetooth::debug);
                // NOTE: Commented due to #358
                // connect(inspireBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // NOTE: Commented due to #358
                // connect(inspireBike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                inspireBike->deviceDiscovered(b);
                // NOTE: Commented due to #358
                // connect(this, SIGNAL(searchingStop()), inspireBike, SLOT(searchingStop()));
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(inspireBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("CHRONO ")) && !chronoBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                chronoBike = new chronobike(noWriteResistance, noHeartService);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(chronoBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                connect(chronoBike, &chronobike::debug, this, &bluetooth::debug);
                // NOTE: Commented due to #358
                // connect(chronoBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // NOTE: Commented due to #358
                // connect(chronoBike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                chronoBike->deviceDiscovered(b);
                // NOTE: Commented due to #358
                // connect(this, SIGNAL(searchingStop()), chronoBike, SLOT(searchingStop()));
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(chronoBike);
            } else if (b.name().toUpper().startsWith(QStringLiteral("PITPAT-S")) && !pitpatBike && filter) {
                this->setLastBluetoothDevice(b);
                this->stopDiscovery();
                pitpatBike = new pitpatbike(noWriteResistance, noHeartService, bikeResistanceOffset,
                                            bikeResistanceGain);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
                stateFileRead();
#endif
                emit deviceConnected(b);
                connect(pitpatBike, &bluetoothdevice::connectedAndDiscovered, this, &bluetooth::connectedAndDiscovered);
                //connect(pitpatBike, &pitpatbike::debug, this, &bluetooth::debug);
                // NOTE: Commented due to #358
                // connect(chronoBike, SIGNAL(speedChanged(double)), this, SLOT(speedChanged(double)));
                // NOTE: Commented due to #358
                // connect(chronoBike, SIGNAL(inclinationChanged(double)), this, SLOT(inclinationChanged(double)));
                pitpatBike->deviceDiscovered(b);
                // NOTE: Commented due to #358
                // connect(this, SIGNAL(searchingStop()), chronoBike, SLOT(searchingStop()));
                if (this->discoveryAgent && !this->discoveryAgent->isActive()) {
                    emit searchingStop();
                }
                this->signalBluetoothDeviceConnected(pitpatBike);
            }
        }
    }
}

void bluetooth::connectedAndDiscovered() {
    // "Restart the bike!" and the like of a try before this one
    if (homeform::singleton())
        homeform::singleton()->clearToasts(QStringLiteral("connection"));
#ifdef Q_OS_ANDROID
    if (coachSDirectInProgress && kettlerCoachRower &&
        kettlerCoachRower->connected()) {
        // This slot is shared by every primary/auxiliary device. Do not
        // declare the Coach S connection successful due to some other
        // device's connectedAndDiscovered() signal.
        coachSDirectInProgress = false;
        // A later disconnect after a successful direct connection should
        // be allowed to try the bonded SPP path again.
        coachSDirectAttempted = false;
        debug(QStringLiteral("Coach S bonded direct SPP connection confirmed by telemetry"));
        // Unlike deviceConnected(), this fires only after the SPP connection,
        // handshake, and first valid E0 telemetry have succeeded. Keep the
        // existing early tile creation behavior shared with other devices.
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Coach S connected!"));
        }

        // Direct bonded SPP intentionally bypasses the normal device scan.
        // That scan also discovers the user's *explicitly selected* BLE heart
        // rate belt; restore only this missing accessory discovery. The usual
        // discovery / fake devices / other equipment are not affected.
        const QString selectedHeartRateBelt =
            QSettings().value(QZSettings::heart_rate_belt_name,
                              QZSettings::default_heart_rate_belt_name).toString();
        if (!selectedHeartRateBelt.isEmpty() &&
            !selectedHeartRateBelt.startsWith(QStringLiteral("Disabled"))) {
            QTimer::singleShot(1500, this, [this, selectedHeartRateBelt]() {
                if (!kettlerCoachRower || !kettlerCoachRower->connected() ||
                    heartRateBelt || hrmDiscoveryAgent)
                    return;
                // The user may have changed the selection during startup.
                const QString currentlySelected =
                    QSettings().value(QZSettings::heart_rate_belt_name,
                                      QZSettings::default_heart_rate_belt_name).toString();
                if (currentlySelected != selectedHeartRateBelt) return;
                debug(QStringLiteral("Coach S direct SPP: finding selected HR belt ") +
                      selectedHeartRateBelt);
                // Use the existing selected-sensor path (including its
                // Android scan throttling), matching by BLE name instead
                // of relying on a potentially rotating cached MAC.
                reconnectHeartRateBelt(selectedHeartRateBelt, QString());
            });
        }
    }
#endif

    qDebug() << "bluetooth::connectedAndDiscovered()";

    static bool firstConnected = true;
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    QString ftmsAccessoryName =
        settings.value(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name).toString();
    QString eliteRizerName =
        settings.value(QZSettings::elite_rizer_name, QZSettings::default_elite_rizer_name).toString();
    QString eliteSterzoSmartName =
        settings.value(QZSettings::elite_sterzo_smart_name, QZSettings::default_elite_sterzo_smart_name).toString();
    bool fitmetriaFanfitEnabled =
        settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable).toBool();

    // only at the first very connection, setting the user default resistance
    if (device() && firstConnected && device()->deviceType() == BIKE &&
        settings.value(QZSettings::bike_resistance_start, QZSettings::default_bike_resistance_start).toUInt() != 1) {
        qobject_cast<bike *>(device())->changeResistance(
            settings.value(QZSettings::bike_resistance_start, QZSettings::default_bike_resistance_start).toUInt());
    } else if (device() && firstConnected && device()->deviceType() == ELLIPTICAL &&
               settings.value(QZSettings::bike_resistance_start, QZSettings::default_bike_resistance_start).toUInt() !=
                   1) {
        qobject_cast<elliptical *>(device())->changeResistance(
            settings.value(QZSettings::bike_resistance_start, QZSettings::default_bike_resistance_start).toUInt());
    }

    if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
        if (!settings.value(QZSettings::hrm_lastdevice_name, QZSettings::default_hrm_lastdevice_name)
                 .toString()
                 .isEmpty()) {
            settings.setValue(QZSettings::hrm_lastdevice_name, "");
        }
        if (!settings.value(QZSettings::hrm_lastdevice_address, QZSettings::default_hrm_lastdevice_address)
                 .toString()
                 .isEmpty()) {
            settings.setValue(QZSettings::hrm_lastdevice_address, "");
        }
    }

    if (this->device() != nullptr) {

#ifdef Q_OS_IOS
        if (settings.value(QZSettings::ios_cache_heart_device, QZSettings::default_ios_cache_heart_device).toBool()) {
            QString heartRateBeltName =
                settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
            QString b =
                settings.value(QZSettings::hrm_lastdevice_name, QZSettings::default_hrm_lastdevice_name).toString();
            qDebug() << "last hrm name" << b;
            if (!b.compare(heartRateBeltName) && b.length()) {

                heartRateBelt = new heartratebelt();
                // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

                connect(heartRateBelt, SIGNAL(debug(QString)), this, SLOT(debug(QString)));
                connect(heartRateBelt, SIGNAL(heartRate(uint8_t)), this->device(), SLOT(heartRate(uint8_t)));
                connect(heartRateBelt, SIGNAL(rrIntervalReceived(double)), this->device(), SLOT(rrIntervalReceived(double)));
                // with the name too: reconnectHeartRateBelt() tells the chosen sensor by bluetoothDevice.name()
                QBluetoothDeviceInfo bt(
                    QBluetoothUuid(
                        settings.value(QZSettings::hrm_lastdevice_address, QZSettings::default_hrm_lastdevice_address)
                            .toString()),
                    b, 0);
                qDebug() << "UUID" << bt.deviceUuid();
                heartRateBelt->deviceDiscovered(bt);
            }
        }
#endif
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (((b.name().startsWith(heartRateBeltName))) && !heartRateBelt &&
                !heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
                connectHeartRateBelt(b);
                break;
            }
        }

        // the first scan after 15 s: the heart rate of the machine, a watch app or the sensor just connected has
        // come by then
        if (!heartRateSensorScanStartedMs) {
            heartRateSensorScanStartedMs = QDateTime::currentMSecsSinceEpoch();
            heartRateSensorScanTimer.start(15000);
        }

        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (((b.name().startsWith(ftmsAccessoryName))) && !ftmsAccessory &&
                !ftmsAccessoryName.startsWith(QStringLiteral("Disabled")) &&
                !settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool()) {
                settings.setValue(QZSettings::ftms_accessory_lastdevice_name, b.name());

#ifndef Q_OS_IOS
                settings.setValue(QZSettings::ftms_accessory_address, b.address().toString());
#else
                settings.setValue(QZSettings::ftms_accessory_address, b.deviceUuid().toString());
#endif
                ftmsAccessory = new smartspin2k(false, false, this->device()->maxResistance(), (bike *)this->device());
                // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

                connect(ftmsAccessory, &smartspin2k::debug, this, &bluetooth::debug);

                connect(this->device(), SIGNAL(resistanceChanged(resistance_t)), ftmsAccessory,
                        SLOT(changeResistance(resistance_t)));
                connect(this->device(), SIGNAL(resistanceRead(resistance_t)), ftmsAccessory,
                        SLOT(resistanceReadFromTheBike(resistance_t)));
                connect(ftmsAccessory, SIGNAL(resistanceRead(resistance_t)), this->device(),
                        SLOT(resistanceFromFTMSAccessory(resistance_t)));
                emit ftmsAccessoryConnected(ftmsAccessory);
                ftmsAccessory->deviceDiscovered(b);
                break;
            }
        }

        if (fitmetriaFanfitEnabled) {
            for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
                if (((b.name().startsWith("FITFAN-"))) && !fitmetria_fanfit_isconnected(b)) {
                    fitmetria_fanfit *f = new fitmetria_fanfit(this->device());

                    connect(f, &fitmetria_fanfit::debug, this, &bluetooth::debug);

                    connect(this->device(), SIGNAL(fanSpeedChanged(uint8_t)), f, SLOT(fanSpeedRequest(uint8_t)));

                    f->deviceDiscovered(b);
                    fitmetriaFanfit.append(f);
                    break;
                } else if (((b.name().toUpper().startsWith("HEADWIND "))) && !fitmetria_fanfit_isconnected(b)) {
                    wahookickrheadwind *f = new wahookickrheadwind(this->device());

                    connect(f, &wahookickrheadwind::debug, this, &bluetooth::debug);

                    connect(this->device(), SIGNAL(fanSpeedChanged(uint8_t)), f, SLOT(fanSpeedRequest(uint8_t)));

                    f->deviceDiscovered(b);
                    wahookickrHeadWind.append(f);
                    continue;
                } else if (((b.name().toUpper().startsWith("ARIA")) && b.name().length() == 4) && !fitmetria_fanfit_isconnected(b)) {
                    eliteariafan *f = new eliteariafan(this->device());

                    connect(f, &eliteariafan::debug, this, &bluetooth::debug);

                    connect(this->device(), SIGNAL(fanSpeedChanged(uint8_t)), f, SLOT(fanSpeedRequest(uint8_t)));

                    f->deviceDiscovered(b);
                    eliteAriaFan.append(f);
                    break;
                }
            }
        }

        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (cadenceSensorMissing() && isChosenCadenceSensor(b)) {
                connectCadenceSensor(b);
                break;
            }
        }
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (powerSensorMissing() && isChosenPowerSensor(b)) {
                connectPowerSensor(b);
                break;
            }
        }
    }

    for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
        if (((b.name().startsWith(eliteRizerName))) && !eliteRizer &&
            !eliteRizerName.startsWith(QStringLiteral("Disabled"))) {
            settings.setValue(QZSettings::elite_rizer_lastdevice_name, b.name());

#ifndef Q_OS_IOS
            settings.setValue(QZSettings::elite_rizer_address, b.address().toString());
#else
            settings.setValue(QZSettings::elite_rizer_address, b.deviceUuid().toString());
#endif
            eliteRizer = new eliterizer(false, false);
            // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

            connect(eliteRizer, &eliterizer::debug, this, &bluetooth::debug);
            connect(eliteRizer, &eliterizer::steeringAngleChanged, (bike *)this->device(), &bike::changeSteeringAngle);
            connect(this->device(), &bluetoothdevice::inclinationChanged, eliteRizer,
                    &eliterizer::changeInclinationRequested);
            eliteRizer->deviceDiscovered(b);
            break;
        }
    }

    for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
        if (((b.name().startsWith(eliteSterzoSmartName))) && !eliteSterzoSmart &&
            !eliteSterzoSmartName.startsWith(QStringLiteral("Disabled")) && this->device() &&
            this->device()->deviceType() == BIKE) {
            settings.setValue(QZSettings::elite_sterzo_smart_lastdevice_name, b.name());

#ifndef Q_OS_IOS
            settings.setValue(QZSettings::elite_sterzo_smart_address, b.address().toString());
#else
            settings.setValue(QZSettings::elite_sterzo_smart_address, b.deviceUuid().toString());
#endif
            eliteSterzoSmart = new elitesterzosmart(false, false);
            // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

            connect(eliteSterzoSmart, &elitesterzosmart::debug, this, &bluetooth::debug);
            connect(eliteSterzoSmart, &eliterizer::steeringAngleChanged, (bike *)this->device(),
                    &bike::changeSteeringAngle);
            eliteSterzoSmart->deviceDiscovered(b);
            break;
        }
    }

    if(settings.value(QZSettings::sram_axs_controller, QZSettings::default_sram_axs_controller).toBool()) {
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (((b.name().toUpper().startsWith("SRAM "))) && !sramAXSController && this->device() &&
                    this->device()->deviceType() == BIKE) {

                sramAXSController = new sramaxscontroller();
                // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

                connect(sramAXSController, &sramaxscontroller::debug, this, &bluetooth::debug);
                connect(sramAXSController, &sramaxscontroller::plus, this, &bluetooth::controllerGearUp);
                connect(sramAXSController, &sramaxscontroller::minus, this, &bluetooth::controllerGearDown);
                sramAXSController->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("SRAM Connected!"));
                break;
            }
        }
    }

    if(settings.value(QZSettings::shimano_di2_controller, QZSettings::default_shimano_di2_controller).toBool()) {
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (shimanodi2controller::isDi2(b) && !shimanoDi2Controller && this->device() &&
                    this->device()->deviceType() == BIKE) {

                shimanoDi2Controller = new shimanodi2controller(
                    settings.value(QZSettings::shimano_di2_swap, QZSettings::default_shimano_di2_swap).toBool());

                connect(shimanoDi2Controller, &shimanodi2controller::debug, this, &bluetooth::debug);
                connect(shimanoDi2Controller, &shimanodi2controller::plus, this, &bluetooth::controllerGearUp);
                connect(shimanoDi2Controller, &shimanodi2controller::minus, this, &bluetooth::controllerGearDown);
                shimanoDi2Controller->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("Shimano Di2 Connected!"));
                break;
            }
        }
    }

    if(settings.value(QZSettings::zwift_click, QZSettings::default_zwift_click).toBool() &&
            this->device() && this->device()->deviceType() == BIKE) {
        bool zwiftplay_swap = settings.value(QZSettings::zwiftplay_swap, QZSettings::default_zwiftplay_swap).toBool();
        const bool zwiftRightOnly = settings.value(QZSettings::zwift_right_controller_only, QZSettings::default_zwift_right_controller_only).toBool();

        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (!b.name().toUpper().startsWith("ZWIFT CLICK"))
                continue;

            int mfgByte = -1;
            if (b.manufacturerData(2378).size() > 0) {
                mfgByte = int(b.manufacturerData(2378).at(0));
                qDebug() << "Zwift Click manufacturer type" << mfgByte;
            } else {
                qDebug() << "manufacturer not found for ZWIFT CLICK";
            }

            // Explicit right-only opt-in: never pair the left Click V2, Click V1 or unknown devices.
            if (zwiftRightOnly && mfgByte != 10)
                continue;

            // byte 11 = v1; -1 (no mfg data) treated as v1 only for the first device found
            if ((mfgByte == 11) || (mfgByte == -1 && !zwiftClickRemote)) {
                // v1: single device, type NONE
                if (!zwiftClickRemote) {
                    zwiftClickRemote = new zwiftclickremote(this->device(), AbstractZapDevice::ZWIFT_PLAY_TYPE::NONE);
                    connect(zwiftClickRemote, &zwiftclickremote::debug, this, &bluetooth::debug);
                    connect(zwiftClickRemote->playDevice, &ZwiftPlayDevice::plus, this,
                            &bluetooth::controllerGearUpWithMyWhoosh);
                    connect(zwiftClickRemote->playDevice, &ZwiftPlayDevice::minus, this,
                            &bluetooth::controllerGearDownWithMyWhoosh);
                    zwiftClickRemote->deviceDiscovered(b);
                    if(homeform::singleton())
                        homeform::singleton()->setToastRequested(QObject::tr("Zwift Click Connected!"));
                }
            } else if (zwiftPlayDevice.size() < 2) {
                // v2: two devices with LEFT/RIGHT designation
                // known bytes: 3/7 = LEFT, others = RIGHT; unknown (-1) uses ordinal
                AbstractZapDevice::ZWIFT_PLAY_TYPE type;
                if (mfgByte == 3 || mfgByte == 7)
                    type = AbstractZapDevice::ZWIFT_PLAY_TYPE::LEFT;
                else if (AbstractZapDevice::useSingleRightClickV2(zwiftRightOnly, mfgByte))
                    type = AbstractZapDevice::ZWIFT_PLAY_TYPE::RIGHT;
                else
                    type = zwiftPlayDevice.isEmpty() ? AbstractZapDevice::ZWIFT_PLAY_TYPE::LEFT : AbstractZapDevice::ZWIFT_PLAY_TYPE::RIGHT;
                zwiftPlayDevice.append(new zwiftclickremote(this->device(), type));
                connect(zwiftPlayDevice.last(), &zwiftclickremote::debug, this, &bluetooth::debug);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftUp, this, &bluetooth::zwiftPlayLeftUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftDown, this, &bluetooth::zwiftPlayLeftDown);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftLeft, this, &bluetooth::zwiftPlayLeftLeft);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftRight, this, &bluetooth::zwiftPlayLeftRight);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftShoulder, this, &bluetooth::zwiftPlayLeftShoulder);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPower, this, &bluetooth::zwiftPlayLeftPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPaddle, this, &bluetooth::zwiftPlayLeftPaddle);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftShiftUp, this, &bluetooth::zwiftRideLeftShiftUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftShiftDown, this, &bluetooth::zwiftRideLeftShiftDown);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftPower, this, &bluetooth::zwiftRideLeftPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftPowerUp, this, &bluetooth::zwiftRideLeftPowerUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftOnOff, this, &bluetooth::zwiftRideLeftOnOff);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightY, this, &bluetooth::zwiftPlayRightY);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightZ, this, &bluetooth::zwiftPlayRightZ);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightA, this, &bluetooth::zwiftPlayRightA);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightB, this, &bluetooth::zwiftPlayRightB);
                zwiftPlayDevice.last()->playDevice->singleRightClickV2 = AbstractZapDevice::useSingleRightClickV2(zwiftRightOnly, mfgByte);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightShoulder, this, &bluetooth::zwiftPlayRightShoulder);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPower, this, &bluetooth::zwiftPlayRightPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPaddle, this, &bluetooth::zwiftPlayRightPaddle);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightZAlt, this, &bluetooth::zwiftRideRightZAlt);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightShiftUp, this, &bluetooth::zwiftRideRightShiftUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightShiftDown, this, &bluetooth::zwiftRideRightShiftDown);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightPower, this, &bluetooth::zwiftRideRightPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightPowerUp, this, &bluetooth::zwiftRideRightPowerUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightOnOff, this, &bluetooth::zwiftRideRightOnOff);
                connect(zwiftPlayDevice.last()->playDevice, &ZwiftPlayDevice::plus, this,
                        &bluetooth::controllerGearUpWithMyWhoosh);
                connect(zwiftPlayDevice.last()->playDevice, &ZwiftPlayDevice::minus, this,
                        &bluetooth::controllerGearDownWithMyWhoosh);
                if (MyWhooshLink::instance() && MyWhooshLink::instance()->isEnabled()) {
                    auto *myWhoosh = MyWhooshLink::instance();
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftUp, myWhoosh, &MyWhooshLink::handleLeftUp);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftDown, myWhoosh, &MyWhooshLink::handleLeftDown);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftLeft, myWhoosh, &MyWhooshLink::handleLeftLeft);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftRight, myWhoosh, &MyWhooshLink::handleLeftRight);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftShoulder, myWhoosh, &MyWhooshLink::handleLeftShoulder);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPower, myWhoosh, &MyWhooshLink::handleLeftPower);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPaddle, myWhoosh, &MyWhooshLink::handleLeftPaddle);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftPower, myWhoosh, &MyWhooshLink::handleLeftPower);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightY, myWhoosh, &MyWhooshLink::handleRightY);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightZ, myWhoosh, &MyWhooshLink::handleRightZ);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightZAlt, myWhoosh, &MyWhooshLink::handleRightZ);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightA, myWhoosh, &MyWhooshLink::handleRightA);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightB, myWhoosh, &MyWhooshLink::handleRightB);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightShoulder, myWhoosh, &MyWhooshLink::handleRightShoulder);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPower, myWhoosh, &MyWhooshLink::handleRightPower);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPaddle, myWhoosh, &MyWhooshLink::handleRightPaddle);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightPower, myWhoosh, &MyWhooshLink::handleRightPower);
                }
                if((zwiftPlayDevice.last()->typeZap == AbstractZapDevice::LEFT && !zwiftplay_swap) ||
                   (zwiftPlayDevice.last()->typeZap == AbstractZapDevice::RIGHT && zwiftplay_swap)) {
                    connect((bike*)this->device(), &bike::gearOkUp, this, &bluetooth::gearUp);
                    connect((bike*)this->device(), &bike::gearFailedUp, this, &bluetooth::gearFailedUp);
                } else {
                    connect((bike*)this->device(), &bike::gearOkDown, this, &bluetooth::gearDown);
                    connect((bike*)this->device(), &bike::gearFailedDown, this, &bluetooth::gearFailedDown);
                }
                zwiftPlayDevice.last()->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("Zwift Click v2 Connected!"));
            }
        }
    }

    if(settings.value(QZSettings::thinkrider_controller, QZSettings::default_thinkrider_controller).toBool()) {
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (((b.name().toUpper().startsWith("THINK VS")) || (b.name().toUpper().startsWith("THINKRIDER"))) && !thinkriderController && this->device() &&
                    this->device()->deviceType() == BIKE) {

                thinkriderController = new thinkridercontroller(this->device());

                connect(thinkriderController, &thinkridercontroller::debug, this, &bluetooth::debug);
                connect(thinkriderController, &thinkridercontroller::plus, this, &bluetooth::controllerGearUp);
                connect(thinkriderController, &thinkridercontroller::minus, this, &bluetooth::controllerGearDown);
                thinkriderController->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("Thinkrider Controller Connected!"));
                break;
            }
        }
    }

    if(settings.value(QZSettings::cycplus_bc2_controller, QZSettings::default_cycplus_bc2_controller).toBool()) {
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if ((b.name().toUpper().contains("BC2") ||
                    deviceHasService(b, QBluetoothUuid(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")))) &&
                    !cycplusBC2Controller && this->device() &&
                    this->device()->deviceType() == BIKE) {

                cycplusBC2Controller = new cycplusbc2controller(this->device());

                connect(cycplusBC2Controller, &cycplusbc2controller::debug, this, &bluetooth::debug);
                connect(cycplusBC2Controller, &cycplusbc2controller::plus, this, &bluetooth::controllerGearUp);
                connect(cycplusBC2Controller, &cycplusbc2controller::minus, this, &bluetooth::controllerGearDown);
                cycplusBC2Controller->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("CYCPLUS BC2 Connected!"));
                break;
            }
        }
    }

    if(settings.value(QZSettings::zwift_play, QZSettings::default_zwift_play).toBool()) {
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if (((b.name().toUpper().startsWith("SQUARE"))) && !eliteSquareController && this->device() &&
                this->device()->deviceType() == BIKE) {

                eliteSquareController = new elitesquarecontroller(this->device());
                // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

                connect(eliteSquareController, &elitesquarecontroller::debug, this, &bluetooth::debug);
                connect(eliteSquareController, &elitesquarecontroller::plus, this, &bluetooth::controllerGearUp);
                connect(eliteSquareController, &elitesquarecontroller::minus, this, &bluetooth::controllerGearDown);
                eliteSquareController->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("Elite Square Connected!"));
                break;
            }
        }
    }

    if(settings.value(QZSettings::zwift_play, QZSettings::default_zwift_play).toBool()) {
        bool zwiftplay_swap = settings.value(QZSettings::zwiftplay_swap, QZSettings::default_zwiftplay_swap).toBool();
        for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
            if ((((b.name().toUpper().startsWith("ZWIFT PLAY"))) || b.name().toUpper().startsWith("ZWIFT RIDE") || b.name().toUpper().startsWith("ZWIFT SF2")) && zwiftPlayDevice.size() < 2 && this->device() &&
                    this->device()->deviceType() == BIKE) {

                if(b.manufacturerData(2378).size() > 0) {
                    qDebug() << "this should be 3 or 2. is it? " << int(b.manufacturerData(2378).at(0));
                    zwiftPlayDevice.append(new zwiftclickremote(this->device(),
                                     int(b.manufacturerData(2378).at(0)) == 3 || int(b.manufacturerData(2378).at(0)) == 7 ? AbstractZapDevice::ZWIFT_PLAY_TYPE::LEFT : AbstractZapDevice::ZWIFT_PLAY_TYPE::RIGHT));
                } else {
                    qDebug() << "manufacturer not found for ZWIFT CLICK";
                    zwiftPlayDevice.append(new zwiftclickremote(this->device(),
                                     zwiftPlayDevice.length() == 0 ? AbstractZapDevice::ZWIFT_PLAY_TYPE::LEFT : AbstractZapDevice::ZWIFT_PLAY_TYPE::RIGHT));

                }
                // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

                connect(zwiftPlayDevice.last(), &zwiftclickremote::debug, this, &bluetooth::debug);
                connect(zwiftPlayDevice.last()->playDevice, &ZwiftPlayDevice::plus, this, &bluetooth::zwiftPlayPlus);
                connect(zwiftPlayDevice.last()->playDevice, &ZwiftPlayDevice::minus, this, &bluetooth::zwiftPlayMinus);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftUp, this, &bluetooth::zwiftPlayLeftUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftDown, this, &bluetooth::zwiftPlayLeftDown);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftLeft, this, &bluetooth::zwiftPlayLeftLeft);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftRight, this, &bluetooth::zwiftPlayLeftRight);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftShoulder, this, &bluetooth::zwiftPlayLeftShoulder);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPower, this, &bluetooth::zwiftPlayLeftPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPaddle, this, &bluetooth::zwiftPlayLeftPaddle);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftShiftUp, this, &bluetooth::zwiftRideLeftShiftUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftShiftDown, this, &bluetooth::zwiftRideLeftShiftDown);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftPower, this, &bluetooth::zwiftRideLeftPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftPowerUp, this, &bluetooth::zwiftRideLeftPowerUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftOnOff, this, &bluetooth::zwiftRideLeftOnOff);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightY, this, &bluetooth::zwiftPlayRightY);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightZ, this, &bluetooth::zwiftPlayRightZ);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightA, this, &bluetooth::zwiftPlayRightA);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightB, this, &bluetooth::zwiftPlayRightB);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightShoulder, this, &bluetooth::zwiftPlayRightShoulder);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPower, this, &bluetooth::zwiftPlayRightPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPaddle, this, &bluetooth::zwiftPlayRightPaddle);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightZAlt, this, &bluetooth::zwiftRideRightZAlt);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightShiftUp, this, &bluetooth::zwiftRideRightShiftUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightShiftDown, this, &bluetooth::zwiftRideRightShiftDown);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightPower, this, &bluetooth::zwiftRideRightPower);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightPowerUp, this, &bluetooth::zwiftRideRightPowerUp);
                connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightOnOff, this, &bluetooth::zwiftRideRightOnOff);
                connect(zwiftPlayDevice.last()->playDevice, &ZwiftPlayDevice::plus, this, [this]() {
                    auto *myWhoosh = MyWhooshLink::instance();
                    if (myWhoosh && myWhoosh->isEnabled() && myWhoosh->overrideLocalGears()) {
                        myWhoosh->handleGearUp(true);
                    } else if (this->device() && this->device()->deviceType() == BIKE) {
                        static_cast<bike *>(this->device())->gearUp();
                    }
                });
                connect(zwiftPlayDevice.last()->playDevice, &ZwiftPlayDevice::minus, this, [this]() {
                    auto *myWhoosh = MyWhooshLink::instance();
                    if (myWhoosh && myWhoosh->isEnabled() && myWhoosh->overrideLocalGears()) {
                        myWhoosh->handleGearDown(true);
                    } else if (this->device() && this->device()->deviceType() == BIKE) {
                        static_cast<bike *>(this->device())->gearDown();
                    }
                });
                if (MyWhooshLink::instance() && MyWhooshLink::instance()->isEnabled()) {
                    auto *myWhoosh = MyWhooshLink::instance();
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftUp, myWhoosh, &MyWhooshLink::handleLeftUp);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftDown, myWhoosh, &MyWhooshLink::handleLeftDown);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftLeft, myWhoosh, &MyWhooshLink::handleLeftLeft);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftRight, myWhoosh, &MyWhooshLink::handleLeftRight);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftShoulder, myWhoosh, &MyWhooshLink::handleLeftShoulder);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPower, myWhoosh, &MyWhooshLink::handleLeftPower);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::leftPaddle, myWhoosh, &MyWhooshLink::handleLeftPaddle);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideLeftPower, myWhoosh, &MyWhooshLink::handleLeftPower);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightY, myWhoosh, &MyWhooshLink::handleRightY);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightZ, myWhoosh, &MyWhooshLink::handleRightZ);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightZAlt, myWhoosh, &MyWhooshLink::handleRightZ);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightA, myWhoosh, &MyWhooshLink::handleRightA);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightB, myWhoosh, &MyWhooshLink::handleRightB);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightShoulder, myWhoosh, &MyWhooshLink::handleRightShoulder);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPower, myWhoosh, &MyWhooshLink::handleRightPower);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rightPaddle, myWhoosh, &MyWhooshLink::handleRightPaddle);
                    connect(zwiftPlayDevice.last()->playDevice, &AbstractZapDevice::rideRightPower, myWhoosh, &MyWhooshLink::handleRightPower);
                }
                if((zwiftPlayDevice.last()->typeZap == AbstractZapDevice::LEFT && !zwiftplay_swap) ||
                   (zwiftPlayDevice.last()->typeZap == AbstractZapDevice::RIGHT && zwiftplay_swap)) {
                    connect((bike*)this->device(), &bike::gearOkUp, this, &bluetooth::gearUp);
                    connect((bike*)this->device(), &bike::gearFailedUp, this, &bluetooth::gearFailedUp);
                } else {
                    connect((bike*)this->device(), &bike::gearOkDown, this, &bluetooth::gearDown);
                    connect((bike*)this->device(), &bike::gearFailedDown, this, &bluetooth::gearFailedDown);
                }
                zwiftPlayDevice.last()->deviceDiscovered(b);
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("Zwift Play/Ride Connected!"));
            }
        }
    }
#ifdef Q_OS_ANDROID
    bool android_antbike =
        settings.value(QZSettings::android_antbike, QZSettings::default_android_antbike).toBool();
    if (settings.value(QZSettings::ant_cadence, QZSettings::default_ant_cadence).toBool() || android_antbike ||
        settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        QAndroidJniObject activity = QAndroidJniObject::callStaticObjectMethod("org/qtproject/qt5/android/QtNative",
                                                                               "activity", "()Landroid/app/Activity;");
        KeepAwakeHelper::antObject(true)->callMethod<void>(
            "antStart", "(Landroid/app/Activity;ZZZZZZII)V", activity.object<jobject>(),
            settings.value(QZSettings::ant_cadence, QZSettings::default_ant_cadence).toBool(),
            settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool(),
            settings.value(QZSettings::ant_garmin, QZSettings::default_ant_garmin).toBool(),
            device()->deviceType() == TREADMILL ||
            device()->deviceType() == ELLIPTICAL,
            settings.value(QZSettings::android_antbike, QZSettings::default_android_antbike).toBool(),
            settings.value(QZSettings::technogym_group_cycle, QZSettings::default_technogym_group_cycle).toBool(),
            settings.value(QZSettings::ant_bike_device_number, QZSettings::default_ant_bike_device_number).toInt(),
            settings.value(QZSettings::ant_heart_device_number, QZSettings::default_ant_heart_device_number).toInt());
    }

    if (settings.value(QZSettings::android_notification_v2, QZSettings::default_android_notification_v2).toBool()) {
        // the context of homeform: the same text as android_notification_apply, translated once
        //: Android notification: title shown while QZ works in the background.
        QAndroidJniObject javaNotification =
            QAndroidJniObject::fromString(QCoreApplication::translate("homeform", "QZ is running"));
        QAndroidJniObject::callStaticMethod<void>(
            "org/cagnulen/qdomyoszwift/NotificationClient", "notify", "(Landroid/content/Context;Ljava/lang/String;)V",
            QtAndroid::androidContext().object(), javaNotification.object<jstring>());
    }
#endif

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::peloton_workout_ocr, QZSettings::default_peloton_workout_ocr).toBool() ||
        settings.value(QZSettings::peloton_bike_ocr, QZSettings::default_peloton_bike_ocr).toBool() ||
        settings.value(QZSettings::zwift_ocr, QZSettings::default_zwift_ocr).toBool()) {
        AndroidActivityResultReceiver *a = new AndroidActivityResultReceiver();
        QAndroidJniObject MediaProjectionManager = QtAndroid::androidActivity().callObjectMethod(
            "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
            QAndroidJniObject::fromString("media_projection").object<jstring>());
        QAndroidJniObject intent =
            MediaProjectionManager.callObjectMethod("createScreenCaptureIntent", "()Landroid/content/Intent;");
        QtAndroid::startActivity(intent, 100, a);
    }
#endif

#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    if (settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool()) {
#ifdef Q_OS_ANDROID
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Garmin", "init",
                                                  "(Landroid/content/Context;)V", QtAndroid::androidContext().object());
#else
#ifndef IO_UNDER_QT
        if (!h) {
            h = new lockscreen();
            h->garminconnect_init();
        }
#endif
#endif
    }
#endif

#ifdef Q_OS_IOS
    // in order to allow to populate the tiles with the IC BIKE auto connect feature
    if (firstConnected) {
        QBluetoothDeviceInfo bt;
        QString b = settings.value(QZSettings::bluetooth_lastdevice_name, QZSettings::default_bluetooth_lastdevice_name)
                        .toString();
        bt.setDeviceUuid(QBluetoothUuid(
            settings.value(QZSettings::bluetooth_lastdevice_address, QZSettings::default_bluetooth_lastdevice_address)
                .toString()));
        // set name method doesn't exist
        emit(deviceConnected(bt));
    }
#endif

    firstConnected = false;
}

void bluetooth::handleControllerGearChange(bool increase, bool allowMyWhooshOverride) {
    auto *bikeDevice = dynamic_cast<bike *>(this->device());
    if (!bikeDevice) {
        return;
    }

    if (dynamic_cast<cscbike *>(bikeDevice) && cscbike::useCustomResistancePowerTable()) {
        if (auto *form = homeform::singleton()) {
            if (increase) {
                form->Plus(QStringLiteral("resistance"));
            } else {
                form->Minus(QStringLiteral("resistance"));
            }
        }
        return;
    }

    if (allowMyWhooshOverride) {
        auto *myWhoosh = MyWhooshLink::instance();
        if (myWhoosh && myWhoosh->isEnabled() && myWhoosh->overrideLocalGears()) {
            if (increase) {
                myWhoosh->handleGearUp(true);
            } else {
                myWhoosh->handleGearDown(true);
            }
            return;
        }
    }

    if (increase) {
        bikeDevice->gearUp();
    } else {
        bikeDevice->gearDown();
    }
}

void bluetooth::controllerGearUp() {
    handleControllerGearChange(true, false);
}

void bluetooth::controllerGearDown() {
    handleControllerGearChange(false, false);
}

void bluetooth::controllerGearUpWithMyWhoosh() {
    handleControllerGearChange(true, true);
}

void bluetooth::controllerGearDownWithMyWhoosh() {
    handleControllerGearChange(false, true);
}

void bluetooth::gearUp() {
    QSettings settings;
    bool zwiftplay_swap = settings.value(QZSettings::zwiftplay_swap, QZSettings::default_zwiftplay_swap).toBool();
    foreach(zwiftclickremote* p, zwiftPlayDevice) {
        if((p->typeZap == AbstractZapDevice::LEFT && !zwiftplay_swap) || (p->typeZap == AbstractZapDevice::RIGHT && zwiftplay_swap)) {
            p->vibrate(0x20);
            return;
        }
    }
}

void bluetooth::gearDown() {
    QSettings settings;
    bool zwiftplay_swap = settings.value(QZSettings::zwiftplay_swap, QZSettings::default_zwiftplay_swap).toBool();
    foreach(zwiftclickremote* p, zwiftPlayDevice) {
        if((p->typeZap == AbstractZapDevice::RIGHT && !zwiftplay_swap) || (p->typeZap == AbstractZapDevice::LEFT && zwiftplay_swap)) {
            p->vibrate(0x20);
            return;
        }
    }
}

void bluetooth::gearFailedUp() {
    QSettings settings;
    bool zwiftplay_swap = settings.value(QZSettings::zwiftplay_swap, QZSettings::default_zwiftplay_swap).toBool();
    foreach(zwiftclickremote* p, zwiftPlayDevice) {
        if((p->typeZap == AbstractZapDevice::LEFT && !zwiftplay_swap) || (p->typeZap == AbstractZapDevice::RIGHT && zwiftplay_swap)) {
            p->vibrate(0x60);
            return;
        }
    }
}

void bluetooth::gearFailedDown() {
    QSettings settings;
    bool zwiftplay_swap = settings.value(QZSettings::zwiftplay_swap, QZSettings::default_zwiftplay_swap).toBool();
    foreach(zwiftclickremote* p, zwiftPlayDevice) {
        if((p->typeZap == AbstractZapDevice::RIGHT && !zwiftplay_swap) || (p->typeZap == AbstractZapDevice::LEFT && zwiftplay_swap)) {
            p->vibrate(0x60);
            return;
        }
    }
}

void bluetooth::heartRate(uint8_t heart) { Q_UNUSED(heart) }

void bluetooth::selectGymModeDevice(const QString &deviceName) {
    QString normalizedDeviceName = deviceName.trimmed();
    normalizedDeviceName.remove(QRegularExpression(QStringLiteral(" \\(\\d+%\\)$")));
    debug(QStringLiteral("gym mode: device selected \"%1\", searching %2").arg(normalizedDeviceName).arg(isSearching()));

    if (normalizedDeviceName.isEmpty() ||
        !normalizedDeviceName.compare(QStringLiteral("Disabled"), Qt::CaseInsensitive) ||
        !normalizedDeviceName.compare(QStringLiteral("Wifi"), Qt::CaseInsensitive)) {
        return;
    }

    gymModeSessionDevice = normalizedDeviceName;
    onlyDiscover = false;
    forceHeartBeltOffForTimeout = false;
    discoveryFinishedHandled = false;
    restart();
}

void bluetooth::connectHeartRateBelt(const QBluetoothDeviceInfo &b) {
    QSettings settings;
    settings.setValue(QZSettings::hrm_lastdevice_name, b.name());

#ifndef Q_OS_IOS
    settings.setValue(QZSettings::hrm_lastdevice_address, b.address().toString());
#else
    settings.setValue(QZSettings::hrm_lastdevice_address, b.deviceUuid().toString());
#endif
    heartRateBelt = new heartratebelt();
    // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

    connect(heartRateBelt, &heartratebelt::debug, this, &bluetooth::debug);
    connect(heartRateBelt, &heartratebelt::heartRate, this->device(), &bluetoothdevice::heartRate);
    connect(heartRateBelt, &heartratebelt::rrIntervalReceived, this->device(), &bluetoothdevice::rrIntervalReceived);
    heartRateBelt->deviceDiscovered(b);

    // "connected!" waits for the first heart rate: a watch accepts the connection even when it does not
    // broadcast. No heart rate in 15 s – say so instead
    heartratebelt *belt = heartRateBelt;
    const QString name = b.name();
    auto firstHeartRate = std::make_shared<QMetaObject::Connection>();
    *firstHeartRate = connect(belt, &heartratebelt::heartRate, this, [firstHeartRate, name]() {
        QObject::disconnect(*firstHeartRate);
        if (homeform::singleton())
            homeform::singleton()->setToastRequested(QObject::tr("%1 (HR sensor) connected!").arg(name));
    });
    // precise: a coarse timer may end before the 15 s reconnectHeartRateBelt() counts for "still connecting", and a
    // tap in between would get no answer
    QTimer::singleShot(15000, Qt::PreciseTimer, belt, [belt, name]() {
        if (belt->lastHeartRateTime.isValid() || !homeform::singleton())
            return;
        // a sensor seen before the machine took its only connection ends here, not in "not found". With the bar
        // already open ("not found", then the scan of the timer found it) its text is replaced, no toast over it
        const bool offer =
            belt->requestedByUser || !homeform::singleton()->machineHeartRateOffer().isEmpty();
        if (!offer || !homeform::singleton()->offerMachineHeartRate(name, true))
            homeform::singleton()->setToastRequested(
                QObject::tr("%1 (HR sensor): no heart rate. Make sure it is broadcasting heart rate.").arg(name));
    });
}

// Applies a heart rate sensor chosen while QZ is running, so no restart is needed:
// drops the old sensor and connects the new one, scanning for it if it was not seen yet.
// name: the sensor just chosen in the settings page. Its QML Settings object writes the value to QSettings
// a moment later, so reading it here would still give the old one; empty (a tap on the heart rate tile or the
// Bluetooth icon) means take the saved value, and with Disabled saved, search for a sensor to offer
// (heartRateSensorSearch()).
// address: the one sensor meant (deviceAddress()), as the heart rate sensor bar shows it: of two sensors with the
// same name the other one is not connected; empty means any sensor whose name starts with the name.
void bluetooth::reconnectHeartRateBelt(const QString &name, const QString &address) {
    QSettings settings;
    QString heartRateBeltName =
        name.isEmpty()
            ? settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString()
            : name;
    qDebug() << "bluetooth::reconnectHeartRateBelt()" << heartRateBeltName << address;

    auto isChosen = [heartRateBeltName, address](const QBluetoothDeviceInfo &b) {
        return b.name().startsWith(heartRateBeltName) && (address.isEmpty() || deviceAddress(b) == address);
    };

    // Another tap while the search for a sensor to offer a tap started runs: that search goes on
    if (name.isEmpty() && hrmDiscoveryAgent && hrmDiscoveryOnTap &&
        heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
        qDebug() << "heart rate sensor search already running";
        if (homeform::singleton())
            homeform::singleton()->setToastRequested(QObject::tr("Searching for heart rate sensors..."));
        return;
    }

    // Already searching for this sensor (or waiting for the Android limit): another tap keeps that scan, also a tap
    // without an address (the heart rate tile or the Bluetooth icon) during the search for the one sensor of that name
    if (hrmDiscoveryAgent && hrmDiscoveryName == heartRateBeltName &&
        (address.isEmpty() || hrmDiscoveryAddress == address)) {
        qDebug() << "heart rate sensor search already running";
        if (homeform::singleton())
            homeform::singleton()->setToastRequested(
                QObject::tr("Searching for %1 (HR sensor)...").arg(heartRateBeltName));
        return;
    }

    // Already connected only while the heart rate still comes: a watch that stopped broadcasting keeps the
    // link up, so a silent sensor is dropped and searched for again below
    if (heartRateBelt && heartRateBelt->connected() && !heartRateBeltName.startsWith(QStringLiteral("Disabled")) &&
        isChosen(heartRateBelt->bluetoothDevice) && heartRateBelt->lastHeartRateTime.isValid() &&
        heartRateBelt->lastHeartRateTime.msecsTo(QDateTime::currentDateTime()) < 5000) {
        qDebug() << "heart rate sensor already connected";
        if (homeform::singleton())
            homeform::singleton()->setToastRequested(
                QObject::tr("%1 (HR sensor) connected!").arg(heartRateBelt->bluetoothDevice.name()));
        return;
    }

    // The same sensor created less than 15 s ago and no heart rate yet: still connecting, a second tap must not
    // start it over (connectHeartRateBelt() says "connected!" or "no heart rate" by itself)
    if (heartRateBelt && !heartRateBeltName.startsWith(QStringLiteral("Disabled")) &&
        isChosen(heartRateBelt->bluetoothDevice) && !heartRateBelt->lastHeartRateTime.isValid() &&
        heartRateBelt->createdTime.msecsTo(QDateTime::currentDateTime()) < 15000) {
        qDebug() << "heart rate sensor still connecting";
        heartRateBelt->requestedByUser = true;
        return;
    }

    // The same sensor gone silent: the list of seen devices still has it, so connect only after a fresh scan
    // finds it advertising again
    const bool silentSameSensor =
        heartRateBelt && !heartRateBeltName.startsWith(QStringLiteral("Disabled")) &&
        isChosen(heartRateBelt->bluetoothDevice);

    // this search replaces the one of a tap on the cadence or step count tile: that one goes on after it
    if (sensorSearchOnTap)
        sensorSearchWaiting = true;
    stopHeartRateBeltDiscovery();
    if (heartRateBelt) {
        heartRateBelt->disconnect();
        heartRateBelt->disconnectForGood();
        heartRateBelt->deleteLater();
        heartRateBelt = nullptr;
        // its last heart rate would stay with nothing left to reset it (the dropped sensor no longer sends 0
        // when it goes silent)
        if (this->device())
            this->device()->heartRate(0);
    }

    if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
        settings.setValue(QZSettings::hrm_lastdevice_name, "");
        settings.setValue(QZSettings::hrm_lastdevice_address, "");
        // a tap on the heart rate tile or the Bluetooth icon (no name given), not Disabled chosen in Heart Rate Options
        if (name.isEmpty())
            heartRateSensorSearch();
        return;
    }

    // without a fitness machine the usual path in connectedAndDiscovered() will connect it
    if (!this->device())
        return;

    for (const QBluetoothDeviceInfo &b : qAsConst(devices)) {
        if (!silentSameSensor && isChosen(b)) {
            connectHeartRateBelt(b);
            heartRateBelt->requestedByUser = true;
            return;
        }
    }

    hrmDiscoveryAgent = new QBluetoothDeviceDiscoveryAgent(this);
    hrmDiscoveryName = heartRateBeltName;
    hrmDiscoveryAddress = address;
    connect(hrmDiscoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this,
            [this, isChosen](const QBluetoothDeviceInfo &b) {
                if (heartRateBelt || !this->device() || !isChosen(b))
                    return;
                stopHeartRateBeltDiscovery();
                connectHeartRateBelt(b);
                heartRateBelt->requestedByUser = true;
            });
    auto notFound = [this, heartRateBeltName]() {
        stopHeartRateBeltDiscovery();
        // the machine sends a heart rate (it may hold the only connection of the sensor): a bar offers it instead
        if (!heartRateBelt && homeform::singleton() &&
            !homeform::singleton()->offerMachineHeartRate(heartRateBeltName))
            homeform::singleton()->setToastRequested(
                QObject::tr("%1 (HR sensor) not found. Make sure it is on and broadcasting heart rate.")
                    .arg(heartRateBeltName));
    };
    connect(hrmDiscoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished, this, notFound);
    connect(hrmDiscoveryAgent,
            QOverload<QBluetoothDeviceDiscoveryAgent::Error>::of(&QBluetoothDeviceDiscoveryAgent::error), this,
            notFound);
    hrmDiscoveryAgent->setLowEnergyDiscoveryTimeout(30000);
    startHeartRateBeltScan(hrmDiscoveryAgent);
    if (homeform::singleton())
        homeform::singleton()->setToastRequested(QObject::tr("Searching for %1 (HR sensor)...").arg(heartRateBeltName));
}

// This scan counts in the Android limit too (5 starts in 30 s): like searchNow() it leaves room for an
// automatic search (a trainer lost meanwhile), so with 4 starts in the window it waits for one to leave it
// instead of a start that would be ignored and end in "not found". The wait is checked again when it ends:
// other scans may have started meanwhile.
// agent: the scan to start; a stopped or replaced one (not hrmDiscoveryAgent any more) is left alone
void bluetooth::startHeartRateBeltScan(QBluetoothDeviceDiscoveryAgent *agent) {
    if (agent != hrmDiscoveryAgent || agent->isActive())
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    pruneScanStarts(now);
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion::AndroidNougat && scanStartsMs.size() >= 4) {
        const qint64 waitMs = scanStartWindowMs - (now - scanStartsMs.at(scanStartsMs.size() - 4)) + 500;
        debug(QStringLiteral("HR sensor scan postponed by the Android limit"));
        QTimer::singleShot(int(waitMs), agent, [this, agent]() { startHeartRateBeltScan(agent); });
        return;
    }
    scanStartsMs.append(now);
    agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
}

void bluetooth::stopHeartRateBeltDiscovery() {
    if (!hrmDiscoveryAgent)
        return;
    hrmDiscoveryAgent->disconnect(this);
    hrmDiscoveryAgent->stop();
    hrmDiscoveryAgent->deleteLater();
    hrmDiscoveryAgent = nullptr;
    hrmDiscoveryOnTap = false;
    sensorSearchOnTap = false;
    // a tap on the cadence or step count tile during that scan: its search now, unless another one takes the turn
    if (sensorSearchWaiting)
        QTimer::singleShot(0, this, [this]() {
            if (sensorSearchWaiting && !hrmDiscoveryAgent)
                startSensorSearchOnTap();
        });
}

bool bluetooth::isChosenSensor(const QString &chosen, const QString &found, const QString &usedAsMachine) {
    if (chosen.isEmpty() || chosen.startsWith(QStringLiteral("Disabled")) || !found.startsWith(chosen))
        return false;
    return usedAsMachine.isEmpty() || !found.startsWith(usedAsMachine);
}

// The speed sensor used as the bike, or an empty string
static QString speedSensorUsedAsBike() {
    QSettings settings;
    const QString name =
        settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    if (name.isEmpty() || name.startsWith(QStringLiteral("Disabled")) ||
        !settings.value(QZSettings::speed_sensor_as_bike, QZSettings::default_speed_sensor_as_bike).toBool())
        return QString();
    return name;
}

QString bluetooth::chosenCadenceSensor() {
    QSettings settings;
    const QString name =
        settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name).toString();
    const bool asMachine =
        settings.value(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike).toBool() ||
        settings.value(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill)
            .toBool();
    if (name.startsWith(QStringLiteral("Disabled")) || (asMachine && speedSensorUsedAsBike().isEmpty()))
        return QString();
    return name;
}

QString bluetooth::chosenPowerSensor() {
    QSettings settings;
    const QString name =
        settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString();
    if (name.startsWith(QStringLiteral("Disabled")) ||
        settings.value(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike).toBool() ||
        settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool())
        return QString();
    return name;
}

bool bluetooth::cadenceSensorMissing() {
    return this->device() && !cadenceSensor && !chosenCadenceSensor().isEmpty();
}

// QZ reads a power sensor beside a bike or a treadmill only
bool bluetooth::powerSensorMissing() {
    return this->device() && !powerSensor && !powerSensorRun && !chosenPowerSensor().isEmpty() &&
           usesPowerSensor(this->device()->deviceType());
}

bool bluetooth::usesPowerSensor(BLUETOOTH_TYPE machine) { return machine == BIKE || machine == TREADMILL; }

bool bluetooth::searchesChosenSensors() {
    return !chosenCadenceSensor().isEmpty() ||
           (!chosenPowerSensor().isEmpty() && (!this->device() || usesPowerSensor(this->device()->deviceType())));
}

bool bluetooth::isChosenCadenceSensor(const QBluetoothDeviceInfo &b) {
    return isChosenSensor(chosenCadenceSensor(), b.name(), speedSensorUsedAsBike());
}

bool bluetooth::isChosenPowerSensor(const QBluetoothDeviceInfo &b) {
    return isChosenSensor(chosenPowerSensor(), b.name());
}

void bluetooth::connectCadenceSensor(const QBluetoothDeviceInfo &b) {
    QSettings settings;
    settings.setValue(QZSettings::csc_sensor_lastdevice_name, b.name());

#ifndef Q_OS_IOS
    settings.setValue(QZSettings::csc_sensor_address, b.address().toString());
#else
    settings.setValue(QZSettings::csc_sensor_address, b.deviceUuid().toString());
#endif
    cadenceSensor = new cscbike(false, false, true, cscbike::SensorMode::CadenceAccessory);
    // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

    connect(cadenceSensor, &cscbike::debug, this, &bluetooth::debug);
    connect(cadenceSensor, &bluetoothdevice::cadenceChanged, this->device(), &bluetoothdevice::cadenceSensor);
    announceFirstData(cadenceSensor, QObject::tr("%1 (cadence sensor) connected!").arg(b.name()));
    cadenceSensor->deviceDiscovered(b);
}

void bluetooth::connectPowerSensor(const QBluetoothDeviceInfo &b) {
    QSettings settings;
    settings.setValue(QZSettings::power_sensor_lastdevice_name, b.name());

#ifndef Q_OS_IOS
    settings.setValue(QZSettings::power_sensor_address, b.address().toString());
#else
    settings.setValue(QZSettings::power_sensor_address, b.deviceUuid().toString());
#endif
    const QString connectedText = QObject::tr("%1 (power sensor) connected!").arg(b.name());
    if (this->device()->deviceType() == BIKE) {
        powerSensor = new stagesbike(false, false, true);
        // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

        connect(powerSensor, &stagesbike::debug, this, &bluetooth::debug);
        connect(powerSensor, &bluetoothdevice::powerChanged, this->device(), &bluetoothdevice::powerSensor);
        connect(powerSensor, &bluetoothdevice::cadenceChanged, this->device(), &bluetoothdevice::cadenceSensor);
        announceFirstData(powerSensor, connectedText);
        powerSensor->deviceDiscovered(b);
    } else {
        powerSensorRun = new strydrunpowersensor(false, false, true);
        // connect(heartRateBelt, SIGNAL(disconnected()), this, SLOT(restart()));

        connect(powerSensorRun, &strydrunpowersensor::onHeartRate, this->device(), &bluetoothdevice::heartRate);
        connect(powerSensorRun, &strydrunpowersensor::debug, this, &bluetooth::debug);
        connect(powerSensorRun, &bluetoothdevice::powerChanged, this->device(), &bluetoothdevice::powerSensor);
        connect(powerSensorRun, &bluetoothdevice::cadenceChanged, this->device(), &bluetoothdevice::cadenceSensor);
        connect(powerSensorRun, &bluetoothdevice::speedChanged, this->device(), &bluetoothdevice::speedSensor);
        connect(powerSensorRun, &bluetoothdevice::inclinationChanged, this->device(),
                &bluetoothdevice::inclinationSensor);
        connect(powerSensorRun, &bluetoothdevice::instantaneousStrideLengthChanged, this->device(),
                &bluetoothdevice::instantaneousStrideLengthSensor);
        connect(powerSensorRun, &bluetoothdevice::groundContactChanged, this->device(),
                &bluetoothdevice::groundContactSensor);
        connect(powerSensorRun, &bluetoothdevice::verticalOscillationChanged, this->device(),
                &bluetoothdevice::verticalOscillationSensor);
        announceFirstData(powerSensorRun, connectedText);
        powerSensorRun->deviceDiscovered(b);
    }
}

// "connected!" with the first cadence, power or inclination (0 too: a footpod on a standing foot), not when QZ starts
// connecting: that may take a minute, or never end when the sensor went to sleep
void bluetooth::announceFirstData(bluetoothdevice *sensor, const QString &text) {
    auto announced = std::make_shared<bool>(false);
    auto announce = [this, announced, text]() {
        if (*announced)
            return;
        *announced = true;
        debug(QStringLiteral("first data of the sensor: ") + text);
        if (homeform::singleton())
            homeform::singleton()->sensorConnected(text);
    };
    connect(sensor, &bluetoothdevice::cadenceChanged, this, announce);
    connect(sensor, &bluetoothdevice::powerChanged, this, announce);
    // a sensor that gives only the inclination of a treadmill
    connect(sensor, &bluetoothdevice::inclinationChanged, this, announce);
}

// A tap on the cadence or step count tile: looks at once for the chosen cadence and power sensors (a footpod too) not
// found yet, also with heart_rate_belt_suggest off and at any time. One already found reconnects by itself.
void bluetooth::searchChosenSensors() {
    // no machine yet: the same tap searches for it (homeform::bluetoothSearchNow())
    if (!this->device())
        return;
    if (!cadenceSensorMissing() && !powerSensorMissing()) {
        // of two sensors the one still connecting
        bluetoothdevice *sensor = nullptr;
        for (bluetoothdevice *s : QList<bluetoothdevice *>{powerSensorRun, powerSensor, cadenceSensor}) {
            if (s && (!sensor || !s->connected()))
                sensor = s;
        }
        if (sensor && homeform::singleton())
            homeform::singleton()->setToastRequested(
                (sensor->connected() ? QObject::tr("%1 connected!") : QObject::tr("Connecting to %1..."))
                    .arg(sensor->bluetoothDevice.name()));
        return;
    }
    if (homeform::singleton())
        homeform::singleton()->setToastRequested(QObject::tr("Searching for %1...").arg(missingSensorNames()));
    if (sensorSearchOnTap)
        return;
    // another scan runs or waits for the Android limit: after it (stopHeartRateBeltDiscovery())
    if (hrmDiscoveryAgent) {
        sensorSearchWaiting = true;
        return;
    }
    startSensorSearchOnTap();
}

void bluetooth::startSensorSearchOnTap() {
    sensorSearchWaiting = false;
    // found meanwhile by the scan it waited for
    if (!cadenceSensorMissing() && !powerSensorMissing())
        return;
    debug(QStringLiteral("sensor search on a tap: ") + missingSensorNames());
    startSensorScan(QString(), false, true);
}

QString bluetooth::missingSensorNames() {
    QStringList names;
    if (powerSensorMissing())
        names.append(chosenPowerSensor());
    if (cadenceSensorMissing() && !names.contains(chosenCadenceSensor()))
        names.append(chosenCadenceSensor());
    return names.join(QStringLiteral(", "));
}

// The search for the fitness machine stops as soon as the machine is found, so a sensor switched on later (or a
// moment after the machine), as a footpod that wakes up with the first steps, was never seen. With
// heart_rate_belt_suggest on (off by default: Bluetooth scans in the background misbehave on some phones) this scans
// for 10 s once a minute during the first 5 minutes after the machine connected, while something is missing:
// - a chosen cadence or power sensor not found yet: it connects as soon as it is found;
// - the heart rate, from any source: the chosen sensor connects as soon as it is found; with none chosen, a sensor
//   broadcasting heart rate nearby is offered in a bar (heartRateSensorFound).
// Off, a tap searches: on the heart rate tile or the Bluetooth icon (reconnectHeartRateBelt()), on the cadence or step
// count tile (searchChosenSensors()).
void bluetooth::heartRateSensorScan() {
    heartRateSensorScanTimer.setInterval(60000);

    QSettings settings;
    const QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    if (QDateTime::currentMSecsSinceEpoch() - heartRateSensorScanStartedMs > 5 * 60 * 1000) {
        qDebug() << "heart rate sensor scan: 5 minutes over";
        heartRateSensorScanTimer.stop();
        return;
    }

    // off: no scan, but the next minute, not the end of the scans: turned on in Heart Rate Options within the
    // 5 minutes, it starts without a restart
    if (!settings.value(QZSettings::heart_rate_belt_suggest, QZSettings::default_heart_rate_belt_suggest).toBool()) {
        qDebug() << "heart rate sensor scan: turned off";
        return;
    }

    // the machine object is being recreated (restart()), or a search of reconnectHeartRateBelt() is still running
    // or waiting for the Android limit: the next minute, not the end of the scans
    if (!this->device() || hrmDiscoveryAgent)
        return;

    // a sensor already created reconnects by itself. Once the heart rate came, it is not searched for any more
    if (heartRateBelt || this->device()->currentHeart().value() > 0)
        heartRateSensorScanDone = true;
    if (heartRateSensorScanDone && !cadenceSensorMissing() && !powerSensorMissing()) {
        qDebug() << "heart rate sensor scan: done";
        heartRateSensorScanTimer.stop();
        return;
    }

    if (!heartRateSensorScanDone)
        qDebug() << "heart rate sensor scan: no heart rate, looking for" << heartRateBeltName;
    if (cadenceSensorMissing() || powerSensorMissing())
        qDebug() << "sensor scan: looking for" << missingSensorNames();
    startSensorScan(heartRateSensorScanDone ? QString() : heartRateBeltName, false, false);
}

// A tap on the heart rate tile or the Bluetooth icon with no sensor chosen: one scan like those above, at any time
// and with heart_rate_belt_suggest off too (the user asks for it), also offering again the sensors hidden with Not now
// (homeform::reconnectHeartRateBelt()). A toast says it searches and, when it offers none and no bar is shown, that
// none was found. With a heart rate coming there is nothing to offer, and no scan.
void bluetooth::heartRateSensorSearch() {
    // no machine yet: the same tap searches for it (homeform::bluetoothSearchNow())
    if (!this->device())
        return;
    if (this->device()->currentHeart().value() > 0) {
        qDebug() << "heart rate sensor search: the heart rate comes";
        return;
    }
    qDebug() << "heart rate sensor search: on a tap";
    // before the scan: a start that fails at once (Bluetooth off, no permission) ends it within start(), and its
    // "none found" toast must not be replaced by this one
    if (homeform::singleton())
        homeform::singleton()->setToastRequested(QObject::tr("Searching for heart rate sensors..."));
    startSensorScan(QStringLiteral("Disabled"), true, false);
}

// One 10 s scan for all that is missing: the chosen cadence and power sensors and, unless heartRateBeltName is empty,
// the chosen heart rate sensor or, with Disabled, one to offer.
// onTap: started by a tap on the heart rate tile or the Bluetooth icon (heartRateSensorSearch()), sensorsOnTap: by one
// on the cadence or step count tile (searchChosenSensors()); neither: by the timer
void bluetooth::startSensorScan(const QString &heartRateBeltName, bool onTap, bool sensorsOnTap) {
    const bool noSensorChosen = heartRateBeltName.startsWith(QStringLiteral("Disabled"));
    const QString machineAddress = deviceAddress(this->device()->bluetoothDevice);
    hrmDiscoveryAgent = new QBluetoothDeviceDiscoveryAgent(this);
    // empty: a search of reconnectHeartRateBelt() replaces this one instead of waiting for it
    hrmDiscoveryName.clear();
    hrmDiscoveryAddress.clear();
    hrmDiscoveryOnTap = onTap;
    hrmDiscoveryOffered = 0;
    sensorSearchOnTap = sensorsOnTap;
    connect(hrmDiscoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this,
            [this, heartRateBeltName, noSensorChosen, machineAddress, onTap,
             sensorsOnTap](const QBluetoothDeviceInfo &b) {
                if (!this->device() || b.name().isEmpty())
                    return;
                const bool lookForHeartRate = !heartRateBeltName.isEmpty() && !heartRateBelt;
                const bool cadenceFound = cadenceSensorMissing() && isChosenCadenceSensor(b);
                const bool powerFound = powerSensorMissing() && isChosenPowerSensor(b);
                const bool beltFound = lookForHeartRate && !noSensorChosen && b.name().startsWith(heartRateBeltName);
                if (cadenceFound || powerFound || beltFound) {
                    debug(QStringLiteral("sensor scan: a chosen sensor found, connecting ") + b.name());
                    stopHeartRateBeltDiscovery();
                    if (cadenceFound)
                        connectCadenceSensor(b);
                    if (powerFound)
                        connectPowerSensor(b);
                    if (beltFound)
                        connectHeartRateBelt(b);
                    // a new scan for what is still missing. Not without end: each sensor is found once
                    if (cadenceSensorMissing() || powerSensorMissing() || (lookForHeartRate && !beltFound))
                        startSensorScan(beltFound ? QString() : heartRateBeltName, onTap, sensorsOnTap);
                    return;
                }
                if (!lookForHeartRate || !noSensorChosen)
                    return;
                if (!deviceHasService(b, QBluetoothUuid(QBluetoothUuid::HeartRate)))
                    return;
                const QString address = deviceAddress(b);
                // fitness machines may have a heart rate service too
                if (address == machineAddress)
                    return;
                qDebug() << "heart rate sensor scan: found" << b.name() << address << "rssi" << b.rssi();
                if (advertisesFitnessMachine(b.serviceUuids())) {
                    qDebug() << "heart rate sensor scan: not offered, a fitness machine service too" << b.name();
                    return;
                }
                if (b.rssi() < heartRateSensorSuggestMinRssi)
                    return;
                hrmDiscoveryOffered++;
                emit heartRateSensorFound(b.name(), address, b.rssi(), onTap);
            });
    auto finished = [this]() {
        // a bar still showing a sensor found before: not "none found" next to it
        const bool noneOffered = hrmDiscoveryOnTap && !hrmDiscoveryOffered && homeform::singleton() &&
                                 homeform::singleton()->heartRateSensorSuggestions().isEmpty();
        const QString notFound = sensorSearchOnTap ? missingSensorNames() : QString();
        stopHeartRateBeltDiscovery();
        if (!notFound.isEmpty()) {
            debug(QStringLiteral("sensor search on a tap: not found ") + notFound);
            if (homeform::singleton())
                homeform::singleton()->setToastRequested(
                    QObject::tr("%1 not found. Make sure it is on and awake.").arg(notFound));
        }
        if (noneOffered) {
            qDebug() << "heart rate sensor search: none found";
            if (homeform::singleton())
                homeform::singleton()->setToastRequested(
                    QObject::tr("No heart rate sensor found nearby. Make sure it is on and broadcasting heart rate."));
        }
    };
    connect(hrmDiscoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished, this, finished);
    connect(hrmDiscoveryAgent,
            QOverload<QBluetoothDeviceDiscoveryAgent::Error>::of(&QBluetoothDeviceDiscoveryAgent::error), this,
            finished);
    hrmDiscoveryAgent->setLowEnergyDiscoveryTimeout(10000);
    startHeartRateBeltScan(hrmDiscoveryAgent);
}

void bluetooth::restart() {
#ifdef Q_OS_ANDROID
    coachSDirectInProgress = false;
#endif

    QSettings settings;

    rescanCount = 0;
    rescanStartedMs = 0;
    rescanTimer.stop();
    nextRescanMs = 0;
    rescanStopped = false;

    if (onlyDiscover) {

        onlyDiscover = false;
        // Refresh during the search of an open list: its devices go on as on master (a MOXY6 or CORE
        // sensor switched on after the equipment is connected only this way)
        deviceListScan = false;
        this->startDiscovery();
        return;
    }

    // the trainer is gone: the search still running may connect the next one
    deviceListScan = false;
    searchBesideDevice = false;

    if (settings.value(QZSettings::bluetooth_no_reconnection, QZSettings::default_bluetooth_no_reconnection).toBool()) {
        exit(EXIT_SUCCESS);
    }

    sensorSearchWaiting = false;
    // the sensors go with the machine: the 5 minutes of heartRateSensorScan() start again when it is back
    heartRateSensorScanTimer.stop();
    heartRateSensorScanStartedMs = 0;
    heartRateSensorScanDone = false;
    stopHeartRateBeltDiscovery();
    devices.clear();
    strongestRssi.clear();

    emit this->bluetoothDeviceDisconnected();

    if (domyos) {

        delete domyos;
        domyos = nullptr;
    }
    if (m3iBike) {

        delete m3iBike;
        m3iBike = nullptr;
    }
    if (fitshowTreadmill) {

        delete fitshowTreadmill;
        fitshowTreadmill = nullptr;
    }
    if (focusTreadmill) {

        delete focusTreadmill;
        focusTreadmill = nullptr;
    }
    if (ypooTreadmill) {
        delete ypooTreadmill;
        ypooTreadmill = nullptr;
    }
    if (horizonTreadmill) {

        delete horizonTreadmill;
        horizonTreadmill = nullptr;
    }
    if (wahooKickRunTreadmill) {

        delete wahooKickRunTreadmill;
        wahooKickRunTreadmill = nullptr;
    }
    if (speraXTreadmill) {

        delete speraXTreadmill;
        speraXTreadmill = nullptr;
    }
    if (lifefitnessTreadmill) {

        delete lifefitnessTreadmill;
        lifefitnessTreadmill = nullptr;
    }
    if (technogymmyrunTreadmill) {

        delete technogymmyrunTreadmill;
        technogymmyrunTreadmill = nullptr;
    }
#ifndef Q_OS_IOS
    if (technogymmyrunrfcommTreadmill) {

        delete technogymmyrunrfcommTreadmill;
        technogymmyrunrfcommTreadmill = nullptr;
    }
#endif
    if (soleF80) {

        delete soleF80;
        soleF80 = nullptr;
    }
    if (kingsmithR2Treadmill) {

        delete kingsmithR2Treadmill;
        kingsmithR2Treadmill = nullptr;
    }
    if (kingsmithR1ProTreadmill) {

        delete kingsmithR1ProTreadmill;
        kingsmithR1ProTreadmill = nullptr;
    }
    if (shuaA5Treadmill) {

        delete shuaA5Treadmill;
        shuaA5Treadmill = nullptr;
    }
    if (trueTreadmill) {

        delete trueTreadmill;
        trueTreadmill = nullptr;
    }
    if (domyosBike) {

        delete domyosBike;
        domyosBike = nullptr;
    }
    if (domyosRower) {

        delete domyosRower;
        domyosRower = nullptr;
    }
    if (apexBike) {
        delete apexBike;
        apexBike = nullptr;
    }
    if (volavaBike) {
        delete volavaBike;
        volavaBike = nullptr;
    }
    if (bkoolBike) {
        delete bkoolBike;
        bkoolBike = nullptr;
    }
    if (domyosElliptical) {

        delete domyosElliptical;
        domyosElliptical = nullptr;
    }
    if (ypooElliptical) {

        delete ypooElliptical;
        ypooElliptical = nullptr;
    }
    if (soleElliptical) {

        delete soleElliptical;
        soleElliptical = nullptr;
    }
    if (nautilusElliptical) {

        delete nautilusElliptical;
        nautilusElliptical = nullptr;
    }
    if (nautilusBike) {

        delete nautilusBike;
        nautilusBike = nullptr;
    }
    if (bhFitnessElliptical) {

        delete bhFitnessElliptical;
        bhFitnessElliptical = nullptr;
    }
    if (cscBike) {

        delete cscBike;
        cscBike = nullptr;
    }
    if (proformWifiBike) {

        delete proformWifiBike;
        proformWifiBike = nullptr;
    }
    if (antBike) {

        delete antBike;
        antBike = nullptr;
    }
    if (android_antBike) {

        delete android_antBike;
        android_antBike = nullptr;
    }
    if (proformTelnetBike) {

        delete proformTelnetBike;
        proformTelnetBike = nullptr;
    }    
    if (proformWifiTreadmill) {

        delete proformWifiTreadmill;
        proformWifiTreadmill = nullptr;
    }
    if (nordictrackifitadbTreadmill) {

        delete nordictrackifitadbTreadmill;
        nordictrackifitadbTreadmill = nullptr;
    }
    if (nordictrackifitadbBike) {

        delete nordictrackifitadbBike;
        nordictrackifitadbBike = nullptr;
    }
    if (nordictrackifitadbElliptical) {

        delete nordictrackifitadbElliptical;
        nordictrackifitadbElliptical = nullptr;
    }
    if (nordictrackifitadbRower) {

        delete nordictrackifitadbRower;
        nordictrackifitadbRower = nullptr;
    }
    if (waterRowerUSB) {

        delete waterRowerUSB;
        waterRowerUSB = nullptr;
    }
    if (powerBike) {

        delete powerBike;
        powerBike = nullptr;
    }
    if (powerTreadmill) {

        delete powerTreadmill;
        powerTreadmill = nullptr;
    }
    if (fakeBike) {

        delete fakeBike;
        fakeBike = nullptr;
    }
    if (fakeElliptical) {

        delete fakeElliptical;
        fakeElliptical = nullptr;
    }
    if (fakeRower) {

        delete fakeRower;
        fakeRower = nullptr;
    }
    if (fakeTreadmill) {

        delete fakeTreadmill;
        fakeTreadmill = nullptr;
    }
    if (npeCableBike) {

        delete npeCableBike;
        npeCableBike = nullptr;
    }
    if (tacxneo2Bike) {

        delete tacxneo2Bike;
        tacxneo2Bike = nullptr;
    }
    if (cycleopsphantomBike) {

        delete cycleopsphantomBike;
        cycleopsphantomBike = nullptr;
    }
    if (stagesBike) {

        delete stagesBike;

        stagesBike = nullptr;
    }
    if (kettlerClassicBike) {
        delete kettlerClassicBike;
        kettlerClassicBike = nullptr;
    }
    if (kettlerRun7Treadmill) {
        delete kettlerRun7Treadmill;
        kettlerRun7Treadmill = nullptr;
    }
    if (kettlerCoachRower) {
        delete kettlerCoachRower;
        kettlerCoachRower = nullptr;
    }
    if (toorx) {

        delete toorx;
        toorx = nullptr;
    }
    if (iconsole) {

        delete iconsole;
        iconsole = nullptr;
    }
    if (iConceptBike) {

        delete iConceptBike;
        iConceptBike = nullptr;
    }
    if (iConceptElliptical) {

        delete iConceptElliptical;
        iConceptElliptical = nullptr;
    }
    if (trxappgateusb) {

        delete trxappgateusb;
        trxappgateusb = nullptr;
    }
    if (spiritTreadmill) {

        delete spiritTreadmill;
        spiritTreadmill = nullptr;
    }
    if (activioTreadmill) {

        delete activioTreadmill;
        activioTreadmill = nullptr;
    }
    if (trxappgateusbBike) {

        delete trxappgateusbBike;
        trxappgateusbBike = nullptr;
    }
    if (trxappgateusbElliptical) {

        delete trxappgateusbElliptical;
        trxappgateusbElliptical = nullptr;
    }
    if (trxappgateusbRower) {

        delete trxappgateusbRower;
        trxappgateusbRower = nullptr;
    }
    if (soleBike) {

        delete soleBike;
        soleBike = nullptr;
    }
    if (keepBike) {

        delete keepBike;
        keepBike = nullptr;
    }
    if (ultraSportBike) {

        delete ultraSportBike;
        ultraSportBike = nullptr;
    }
    if (xcxBike) {

        delete xcxBike;
        xcxBike = nullptr;
    }
    if (mepanelBike) {

        delete mepanelBike;
        mepanelBike = nullptr;
    }
    if (echelonConnectSport) {

        delete echelonConnectSport;
        echelonConnectSport = nullptr;
    }
    if (echelonRower) {

        delete echelonRower;
        echelonRower = nullptr;
    }
    if (echelonStride) {

        delete echelonStride;
        echelonStride = nullptr;
    }
    if (echelonStairclimber) {

        delete echelonStairclimber;
        echelonStairclimber = nullptr;
    }
    if (sunnyfitStepper) {

        delete sunnyfitStepper;
        sunnyfitStepper = nullptr;
    }
    if (octaneTreadmill) {

        delete octaneTreadmill;
        octaneTreadmill = nullptr;
    }
    if (ziproTreadmill) {

        delete ziproTreadmill;
        ziproTreadmill = nullptr;
    }
    if (lifespanTreadmill) {
        delete lifespanTreadmill;
        lifespanTreadmill = nullptr;
    }
    if (lifespanBike) {
        delete lifespanBike;
        lifespanBike = nullptr;
    }
    if (octaneElliptical) {

        delete octaneElliptical;
        octaneElliptical = nullptr;
    }
    if (ftmsRower) {

        delete ftmsRower;
        ftmsRower = nullptr;
    }
    if (concept2Skierg) {

        delete concept2Skierg;
        concept2Skierg = nullptr;
    }
    if (smartrowRower) {

        delete smartrowRower;
        smartrowRower = nullptr;
    }
    if (yesoulBike) {

        delete yesoulBike;
        yesoulBike = nullptr;
    }
    if (proformBike) {

        delete proformBike;
        proformBike = nullptr;
    }
    if (proformTreadmill) {

        delete proformTreadmill;
        proformTreadmill = nullptr;
    }
    if (proformElliptical) {

        delete proformElliptical;
        proformElliptical = nullptr;
    }
    if (nordictrackElliptical) {

        delete nordictrackElliptical;
        nordictrackElliptical = nullptr;
    }
    if (proformEllipticalTrainer) {

        delete proformEllipticalTrainer;
        proformEllipticalTrainer = nullptr;
    }
    if (proformRower) {

        delete proformRower;
        proformRower = nullptr;
    }
    if (eslinkerTreadmill) {

        delete eslinkerTreadmill;
        eslinkerTreadmill = nullptr;
    }
    if (deerrunTreadmill) {

        delete deerrunTreadmill;
        deerrunTreadmill = nullptr;
    }
    if (crossRope) {

        delete crossRope;
        crossRope = nullptr;
    }
    if (bowflexTreadmill) {

        delete bowflexTreadmill;
        bowflexTreadmill = nullptr;
    }
    if (bowflexT216Treadmill) {

        delete bowflexT216Treadmill;
        bowflexT216Treadmill = nullptr;
    }
    if (pafersTreadmill) {

        delete pafersTreadmill;
        pafersTreadmill = nullptr;
    }
    if (nautilusTreadmill) {

        delete nautilusTreadmill;
        nautilusTreadmill = nullptr;
    }
    if (flywheelBike) {

        delete flywheelBike;
        flywheelBike = nullptr;
    }
    if (mcfBike) {

        delete mcfBike;
        mcfBike = nullptr;
    }
    if (schwinnIC4Bike) {

        delete schwinnIC4Bike;
        schwinnIC4Bike = nullptr;
    }
    if (schwinn170Bike) {

        delete schwinn170Bike;
        schwinn170Bike = nullptr;
    }
    if (sportsTechBike) {

        delete sportsTechBike;
        sportsTechBike = nullptr;
    }
    if (sportsTechElliptical) {

        delete sportsTechElliptical;
        sportsTechElliptical = nullptr;
    }
    if (sportsTechRower) {

        delete sportsTechRower;
        sportsTechRower = nullptr;
    }
    if (fitShowRower) {
        delete fitShowRower;
        fitShowRower = nullptr;
    }
    if (sportsPlusBike) {

        delete sportsPlusBike;
        sportsPlusBike = nullptr;
    }
    if (sportsPlusRower) {

        delete sportsPlusRower;
        sportsPlusRower = nullptr;
    }
    if (pelotonBike) {

        delete pelotonBike;
        pelotonBike = nullptr;
    }
    if (inspireBike) {

        delete inspireBike;
        inspireBike = nullptr;
    }
#ifndef Q_OS_IOS
    if (computrainerBike) {

        delete computrainerBike;
        computrainerBike = nullptr;
    }
    if (kettlerC12Bike) {

        delete kettlerC12Bike;
        kettlerC12Bike = nullptr;
    }	
    if (volavaUsbBike) {
        delete volavaUsbBike;
        volavaUsbBike = nullptr;
    }
    if (kettlerUsbBike) {

        delete kettlerUsbBike;
        kettlerUsbBike = nullptr;
    }
    if (daumBike) {
        delete daumBike;
        daumBike = nullptr;
    }
    if (freebeatBike) {

        delete freebeatBike;
        freebeatBike = nullptr;
    }
    if (csafeRower) {

        delete csafeRower;
        csafeRower = nullptr;
    }
        if (csafeElliptical) {

        delete csafeElliptical;
        csafeElliptical= nullptr;
    }
#endif
    if (freebeatBoomBike) {
        delete freebeatBoomBike;
        freebeatBoomBike = nullptr;
    }
    if (chronoBike) {

        delete chronoBike;
        chronoBike = nullptr;
    }
    if (pitpatBike) {

        delete pitpatBike;
        pitpatBike = nullptr;
    }
    if (snodeBike) {

        delete snodeBike;
        snodeBike = nullptr;
    }
    if (ftmsBike) {

        delete ftmsBike;
        ftmsBike = nullptr;
    }
    if (wahooKickrSnapBike) {

        delete wahooKickrSnapBike;
        wahooKickrSnapBike = nullptr;
    }
    if (technogymBike) {

        delete technogymBike;
        technogymBike = nullptr;
    }
    if (horizonGr7Bike) {

        delete horizonGr7Bike;
        horizonGr7Bike = nullptr;
    }
    if (kineticInroadBike) {

        delete kineticInroadBike;
        kineticInroadBike = nullptr;
    }
    if (renphoBike) {

        delete renphoBike;
        renphoBike = nullptr;
    }
    if (pafersBike) {

        delete pafersBike;
        pafersBike = nullptr;
    }
    if (pafersRower) {

        delete pafersRower;
        pafersRower = nullptr;
    }
    if (fitPlusBike) {

        delete fitPlusBike;
        fitPlusBike = nullptr;
    }
    if (fitPlusRower) {

        delete fitPlusRower;
        fitPlusRower = nullptr;
    }
    if (skandikaWiriBike) {

        delete skandikaWiriBike;
        skandikaWiriBike = nullptr;
    }
    if (heartRateBelt) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete heartRateBelt;
        heartRateBelt = nullptr;
    }
    if (ftmsAccessory) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete ftmsAccessory;
        ftmsAccessory = nullptr;
    }
    if (fitmetriaFanfit.length()) {

        foreach (fitmetria_fanfit *f, fitmetriaFanfit) {
            delete f;
            f = nullptr;
        }
        fitmetriaFanfit.clear();
    }
    if (wahookickrHeadWind.length()) {

        foreach (wahookickrheadwind *f, wahookickrHeadWind) {
            delete f;
            f = nullptr;
        }
        wahookickrHeadWind.clear();
    }
    if (eliteAriaFan.length()) {

        foreach (eliteariafan *f, eliteAriaFan) {
            delete f;
            f = nullptr;
        }
        eliteAriaFan.clear();
    }
    if (cadenceSensor) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete cadenceSensor;
        cadenceSensor = nullptr;
    }
    if (powerSensor) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete powerSensor;
        powerSensor = nullptr;
    }
    if (powerSensorRun) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete powerSensorRun;
        powerSensorRun = nullptr;
    }
    if (eliteRizer) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete eliteRizer;
        eliteRizer = nullptr;
    }
    if (eliteSterzoSmart) {

        // heartRateBelt->disconnectBluetooth(); // to test
        delete eliteSterzoSmart;
        eliteSterzoSmart = nullptr;
    }
#ifndef Q_OS_IOS
    if (trixterXDreambike) {
        delete trixterXDreambike;
        trixterXDreambike = nullptr;
    }
#endif
    if (wahooDirconBike) {
        delete wahooDirconBike;
        wahooDirconBike = nullptr;
    }
    if (wahooDirconTreadmill) {
        delete wahooDirconTreadmill;
        wahooDirconTreadmill = nullptr;
    }
    this->startDiscovery();
}

QList<DirconDeviceInfo> bluetooth::dirconDevices() const {
    if (dirconDiscovery) {
        return dirconDiscovery->discoveredDevices();
    }
    return QList<DirconDeviceInfo>();
}

QList<QPair<CurrentSetup::SensorKind, bluetoothdevice *>> bluetooth::accessories() const {
    QList<QPair<CurrentSetup::SensorKind, bluetoothdevice *>> list;
    const auto add = [&list](CurrentSetup::SensorKind kind, bluetoothdevice *device) {
        if (device)
            list.append(qMakePair(kind, device));
    };

    add(CurrentSetup::HeartRate, heartRateBelt);
    add(CurrentSetup::Cadence, cadenceSensor);
    add(CurrentSetup::Power, powerSensor);
    add(CurrentSetup::Power, powerSensorRun);
    add(CurrentSetup::Core, coreSensor);
    add(CurrentSetup::Moxy, moxy5Sensor);
    add(CurrentSetup::SmartSpin2k, ftmsAccessory);
    add(CurrentSetup::EliteRizer, eliteRizer);
    add(CurrentSetup::EliteSterzo, eliteSterzoSmart);
    for (fitmetria_fanfit *fan : fitmetriaFanfit)
        add(CurrentSetup::Fan, fan);
    for (wahookickrheadwind *fan : wahookickrHeadWind)
        add(CurrentSetup::Fan, fan);
    for (eliteariafan *fan : eliteAriaFan)
        add(CurrentSetup::Fan, fan);
    add(CurrentSetup::ZwiftClick, zwiftClickRemote);
    // the second generation of Zwift Click is in this list too
    for (zwiftclickremote *remote : zwiftPlayDevice)
        add(remote->bluetoothDevice.name().toUpper().startsWith(QStringLiteral("ZWIFT CLICK"))
                ? CurrentSetup::ZwiftClick
                : CurrentSetup::ZwiftPlay,
            remote);
    add(CurrentSetup::SramAxs, sramAXSController);
    add(CurrentSetup::ShimanoDi2, shimanoDi2Controller);
    add(CurrentSetup::CycplusBc2, cycplusBC2Controller);
    add(CurrentSetup::Thinkrider, thinkriderController);
    add(CurrentSetup::EliteSquare, eliteSquareController);
    return list;
}

bluetoothdevice *bluetooth::device() {
    if (domyos) {

        return domyos;
    } else if (domyosBike) {
        return domyosBike;
    } else if (domyosRower) {
        return domyosRower;
    } else if (fitshowTreadmill) {
        return fitshowTreadmill;
    } else if (focusTreadmill) {
        return focusTreadmill;
    } else if (domyosElliptical) {
        return domyosElliptical;
    } else if (ypooElliptical) {
        return ypooElliptical;
    } else if (soleElliptical) {
        return soleElliptical;
    } else if (nautilusElliptical) {
        return nautilusElliptical;
    } else if (nautilusBike) {
        return nautilusBike;
    } else if (bhFitnessElliptical) {
        return bhFitnessElliptical;
    } else if (cscBike) {
        return cscBike;
    } else if (proformWifiBike) {
        return proformWifiBike;
    } else if (proformTelnetBike) {
        return proformTelnetBike;        
    } else if (proformWifiTreadmill) {
        return proformWifiTreadmill;
    } else if (antBike) {
        return antBike;
    } else if (android_antBike) {
        return android_antBike;        
    } else if (nordictrackifitadbTreadmill) {
        return nordictrackifitadbTreadmill;
    } else if (nordictrackifitadbRower) {
        return nordictrackifitadbRower;
    } else if (nordictrackifitadbBike) {
        return nordictrackifitadbBike;
    } else if (nordictrackifitadbElliptical) {
        return nordictrackifitadbElliptical;
    } else if (powerBike) {
        return powerBike;
    } else if (powerTreadmill) {
        return powerTreadmill;
    } else if (fakeBike) {
        return fakeBike;
    } else if (fakeElliptical) {
        return fakeElliptical;
    } else if (fakeRower) {
        return fakeRower;
    } else if (fakeTreadmill) {
        return fakeTreadmill;
    } else if (npeCableBike) {
        return npeCableBike;
    } else if (tacxneo2Bike) {
        return tacxneo2Bike;
    } else if (cycleopsphantomBike) {
        return cycleopsphantomBike;
    } else if (stagesBike) {
        return stagesBike;
    } else if (kettlerClassicBike) {
        return kettlerClassicBike;
    } else if (kettlerRun7Treadmill) {
        return kettlerRun7Treadmill;
    } else if (kettlerCoachRower) {
        return kettlerCoachRower;
    } else if (toorx) {
        return toorx;
    } else if (iconsole) {
        return iconsole;
    } else if (iConceptBike) {
        return iConceptBike;
    } else if (iConceptElliptical) {
        return iConceptElliptical;
    } else if (spiritTreadmill) {
        return spiritTreadmill;
    } else if (activioTreadmill) {
        return activioTreadmill;
    } else if (trxappgateusb) {
        return trxappgateusb;
    } else if (trxappgateusbBike) {
        return trxappgateusbBike;
    } else if (trxappgateusbElliptical) {
        return trxappgateusbElliptical;
    } else if (trxappgateusbRower) {
        return trxappgateusbRower;
    } else if (soleBike) {
        return soleBike;
    } else if (keepBike) {
        return keepBike;
    } else if (apexBike) {
        return apexBike;
    } else if (volavaBike) {
        return volavaBike;
    } else if (bkoolBike) {
        return bkoolBike;
    } else if (ultraSportBike) {
        return ultraSportBike;
    } else if (xcxBike) {
        return xcxBike;
    }
    // Earlier matches return; split the lookup chain to avoid MSVC 2019's nesting limit.
    if (ypooTreadmill) {
        return ypooTreadmill;
    } else if (horizonTreadmill) {
        return horizonTreadmill;
    } else if (wahooKickRunTreadmill) {
        return wahooKickRunTreadmill;
    } else if (lifefitnessTreadmill) {
        return lifefitnessTreadmill;
    } else if (speraXTreadmill) {
        return speraXTreadmill;
    } else if (technogymmyrunTreadmill) {
        return technogymmyrunTreadmill;
#ifndef Q_OS_IOS
    } else if (technogymmyrunrfcommTreadmill) {
        return technogymmyrunrfcommTreadmill;
#endif
    } else if (soleF80) {
        return soleF80;
    } else if (kingsmithR2Treadmill) {
        return kingsmithR2Treadmill;
    } else if (kingsmithR1ProTreadmill) {
        return kingsmithR1ProTreadmill;
    } else if (shuaA5Treadmill) {
        return shuaA5Treadmill;
    } else if (trueTreadmill) {
        return trueTreadmill;
    } else if (mepanelBike) {
        return mepanelBike;
    } else if (echelonConnectSport) {
        return echelonConnectSport;
    } else if (echelonRower) {
        return echelonRower;
    } else if (echelonStride) {
        return echelonStride;
    } else if (echelonStairclimber) {
        return echelonStairclimber;
    } else if (sunnyfitStepper) {
        return sunnyfitStepper;
    } else if (octaneTreadmill) {
        return octaneTreadmill;
    } else if (ziproTreadmill) {
        return ziproTreadmill;
    } else if (lifespanBike) {
        return lifespanBike;
    } else if (lifespanTreadmill) {
        return lifespanTreadmill;
    } else if (octaneElliptical) {
        return octaneElliptical;
    } else if (ftmsRower) {
        return ftmsRower;
    } else if (concept2Skierg) {
        return concept2Skierg;
    } else if (smartrowRower) {
        return smartrowRower;
    } else if (waterRowerUSB) {
        return waterRowerUSB;
    } else if (yesoulBike) {
        return yesoulBike;
    } else if (proformBike) {
        return proformBike;
    } else if (proformTreadmill) {
        return proformTreadmill;
    } else if (proformElliptical) {
        return proformElliptical;
    } else if (nordictrackElliptical) {
        return nordictrackElliptical;
    } else if (proformEllipticalTrainer) {
        return proformEllipticalTrainer;
    } else if (proformRower) {
        return proformRower;
    } else if (eslinkerTreadmill) {
        return eslinkerTreadmill;
    } else if (deerrunTreadmill) {
        return deerrunTreadmill;
    } else if (crossRope) {
        return crossRope;
    } else if (bowflexTreadmill) {
        return bowflexTreadmill;
    } else if (bowflexT216Treadmill) {
        return bowflexT216Treadmill;
    } else if (pafersTreadmill) {
        return pafersTreadmill;
    } else if (nautilusTreadmill) {
        return nautilusTreadmill;
    } else if (flywheelBike) {
        return flywheelBike;
    } else if (mcfBike) {
        return mcfBike;
    } else if (schwinnIC4Bike) {
        return schwinnIC4Bike;
    } else if (schwinn170Bike) {
        return schwinn170Bike;
    } else if (sportsTechBike) {
        return sportsTechBike;
    } else if (sportsTechElliptical) {
        return sportsTechElliptical;
    } else if (sportsTechRower) {
        return sportsTechRower;
    } else if (fitShowRower) {
        return fitShowRower;
    } else if (sportsPlusBike) {
        return sportsPlusBike;
    } else if (sportsPlusRower) {
        return sportsPlusRower;
    } else if (inspireBike) {
        return inspireBike;
    } else if (chronoBike) {
        return chronoBike;
    } else if (pitpatBike) {
        return pitpatBike;
    } else if (m3iBike) {
        return m3iBike;
    } else if (snodeBike) {
        return snodeBike;
    } else if (ftmsBike) {
        return ftmsBike;
    } else if (wahooKickrSnapBike) {
        return wahooKickrSnapBike;
    } else if (wahooDirconBike) {
        return wahooDirconBike;
    } else if (wahooDirconTreadmill) {
        return wahooDirconTreadmill;
    } else if (technogymBike) {
        return technogymBike;
    } else if (horizonGr7Bike) {
        return horizonGr7Bike;
    } else if (kineticInroadBike) {
        return kineticInroadBike;
    } else if (kettlerRacerSBike) {
        return kettlerRacerSBike;
    } else if (renphoBike) {
        return renphoBike;
    } else if (pafersBike) {
        return pafersBike;
    } else if (pafersRower) {
        return pafersRower;
    } else if (fitPlusBike) {
        return fitPlusBike;
    } else if (fitPlusRower) {
        return fitPlusRower;
    } else if (pelotonBike) {
        return pelotonBike;
    } else if (skandikaWiriBike) {
        return skandikaWiriBike;
#ifndef Q_OS_IOS
    } else if (computrainerBike) {
        return computrainerBike;
    } else if (kettlerC12Bike) {
        return kettlerC12Bike;		
    } else if (volavaUsbBike) {
        return volavaUsbBike;
    } else if (kettlerUsbBike) {
        return kettlerUsbBike;
    } else if (daumBike) {
        return daumBike;
    } else if (freebeatBike) {
        return freebeatBike;
    } else if (csafeRower) {
        return csafeRower;
    } else if (csafeElliptical) {
        return csafeElliptical;
#endif
    } else if (freebeatBoomBike) {
        return freebeatBoomBike;
#ifndef Q_OS_IOS
    } else if (trixterXDreambike){
        return trixterXDreambike;
#endif
    }
    return nullptr;
}

bool bluetooth::handleSignal(int signal) {
    if (signal == SIGNALS::SIG_INT) {
        qDebug() << QStringLiteral("SIGINT");
        QFile::remove(QStringLiteral("status.xml"));
        exit(EXIT_SUCCESS);
    }
    // Let the signal propagate as though we had not been there
    return false;
}

void bluetooth::stateFileRead() {
    if (!device()) {
        return;
    }

    QFile *log;
    QDomDocument xmlBOM;
    log = new QFile(QStringLiteral("status.xml"));
    if (!log->open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug() << QStringLiteral("Open status.xml for writing failed");

        return;
    }
    xmlBOM.setContent(log);
    QDomElement root = xmlBOM.documentElement();

    // Get root names and attributes
    // QString Type = root.tagName(); //unused
    // QString lastUpdated = root.attribute(QStringLiteral("Updated"), QDateTime::currentDateTime().toString());

    QDomElement machine = root.firstChild().toElement();
    // Loop while there is a child
    while (!machine.isNull()) {

        // Check if the child tag name is COMPONENT
        if (machine.tagName() == QStringLiteral("Treadmill")) {

            // Read and display the component ID
            double speed = machine.attribute(QStringLiteral("Speed"), QStringLiteral("0.0")).toDouble();
            double inclination = machine.attribute(QStringLiteral("Incline"), QStringLiteral("0.0")).toDouble();

            qobject_cast<treadmill *>(device())->setLastSpeed(speed);
            qobject_cast<treadmill *>(device())->setLastInclination(inclination);
        }

        // Next component
        machine = machine.nextSibling().toElement();
    }

    log->close();
}

void bluetooth::stateFileUpdate() {
    if (!device()) {
        return;
    }
    if (device()->deviceType() != TREADMILL) {
        return;
    }

    QFile *log;
    QDomDocument docStatus;
    QDomElement docRoot;
    QDomElement docTreadmill;
    QDomElement docHeart;
    log = new QFile(QStringLiteral("status.xml"));
    if (!log->open(QIODevice::WriteOnly | QIODevice::Text)) {
        qDebug() << QStringLiteral("Open status.xml for writing failed");

        return;
    }
    docRoot = docStatus.createElement(QStringLiteral("Gym"));
    docStatus.appendChild(docRoot);
    docTreadmill = docStatus.createElement(QStringLiteral("Treadmill"));
    docTreadmill.setAttribute(QStringLiteral("Speed"), QString::number(device()->currentSpeed().value(), 'f', 1));
    docTreadmill.setAttribute(
        QStringLiteral("Incline"),
        QString::number(qobject_cast<treadmill *>(device())->currentInclination().value(), 'f', 1));
    docRoot.appendChild(docTreadmill);
    // docHeart = docStatus.createElement("Heart");
    // docHeart.setAttribute("Rate", QString::number(currentHeart));
    // docRoot.appendChild(docHeart);
    docRoot.setAttribute(QStringLiteral("Updated"), QDateTime::currentDateTime().toString());
    QTextStream stream(log);
    stream << docStatus.toString();
    log->flush();
    log->close();
}

void bluetooth::speedChanged(double speed) {

    Q_UNUSED(speed);
    stateFileUpdate();
}

void bluetooth::inclinationChanged(double grade, double inclination) {

    Q_UNUSED(grade);
    Q_UNUSED(inclination);
    stateFileUpdate();
}

bool bluetooth::fitmetria_fanfit_isconnected(const QBluetoothDeviceInfo &device) {
    foreach (fitmetria_fanfit *f, fitmetriaFanfit) {
        if (SAME_BLUETOOTH_DEVICE(device, f->bluetoothDevice))
            return true;
    }
    foreach (wahookickrheadwind *f, wahookickrHeadWind) {
        if (SAME_BLUETOOTH_DEVICE(device, f->bluetoothDevice))
            return true;
    }
    foreach (eliteariafan *f, eliteAriaFan) {
        if (SAME_BLUETOOTH_DEVICE(device, f->bluetoothDevice))
            return true;
    }
    return false;
}

#if (QT_VERSION >= QT_VERSION_CHECK(5, 12, 0))
void bluetooth::deviceUpdated(const QBluetoothDeviceInfo &device, QBluetoothDeviceInfo::Fields updateFields) {

    debug("deviceUpdated " + device.name() + " " + updateFields);
    // on Android most of the measurements come here: deviceDiscovered() has the first one of a search and those with
    // another field changed
    keepStrongestRssi(strongestRssi, device);
}
#endif

