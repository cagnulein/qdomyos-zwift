#include <QCoreApplication>
#include "virtualdevices/virtualrower.h"
#include "virtualdevices/virtualrowercadence.h"
#include "devices/echelonrower/echelonrower.h"
#include "qsettings.h"
#include "qzsettings.h"
#include "rower.h"
#include "ftmsbike/ftmsbike.h"

#include <QDataStream>
#include <QMetaEnum>
#include <QSettings>
#include <QtMath>
#include <chrono>
#include <QThread>

namespace {
QByteArray echelonPacket(std::initializer_list<uint8_t> bytes) {
    QByteArray value;
    uint8_t checksum = 0;

    for (uint8_t byte : bytes) {
        value.append(static_cast<char>(byte));
        checksum = static_cast<uint8_t>(checksum + byte);
    }

    value.append(static_cast<char>(checksum));
    return value;
}
}

// PM5 Concept2 BLE UUIDs
// Base UUID: CE06XXXX-43E5-11E4-916C-0800200C9A66

// Discovery Service (CE060000) - used for device discovery
static const QBluetoothUuid PM5_DISCOVERY_SERVICE_UUID(QStringLiteral("CE060000-43E5-11E4-916C-0800200C9A66"));

// Device Information Service (CE060010)
static const QBluetoothUuid PM5_DEVICE_INFO_SERVICE_UUID(QStringLiteral("CE060010-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_MODEL_UUID(QStringLiteral("CE060011-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_SERIAL_UUID(QStringLiteral("CE060012-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_HARDWARE_REV_UUID(QStringLiteral("CE060013-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_FIRMWARE_REV_UUID(QStringLiteral("CE060014-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_MANUFACTURER_UUID(QStringLiteral("CE060015-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_ERG_MACHINE_TYPE_UUID(QStringLiteral("CE060016-43E5-11E4-916C-0800200C9A66"));

// Control Service (CE060020)
static const QBluetoothUuid PM5_CONTROL_SERVICE_UUID(QStringLiteral("CE060020-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_CONTROL_RECEIVE_UUID(QStringLiteral("CE060021-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_CONTROL_TRANSMIT_UUID(QStringLiteral("CE060022-43E5-11E4-916C-0800200C9A66"));

// Rowing Service (CE060030)
static const QBluetoothUuid PM5_ROWING_SERVICE_UUID(QStringLiteral("CE060030-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_GENERAL_STATUS_UUID(QStringLiteral("CE060031-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_ADDITIONAL_STATUS_UUID(QStringLiteral("CE060032-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_ADDITIONAL_STATUS2_UUID(QStringLiteral("CE060033-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_SAMPLE_RATE_UUID(QStringLiteral("CE060034-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_STROKE_DATA_UUID(QStringLiteral("CE060035-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_ADDITIONAL_STROKE_DATA_UUID(QStringLiteral("CE060036-43E5-11E4-916C-0800200C9A66"));
static const QBluetoothUuid PM5_MULTIPLEXED_INFO_UUID(QStringLiteral("CE060080-43E5-11E4-916C-0800200C9A66"));

// PM5 Workout states
enum PM5WorkoutState {
    PM5_WORKOUT_WAITING = 0,
    PM5_WORKOUT_WORKING = 1,
    PM5_WORKOUT_RESTING = 2,
    PM5_WORKOUT_FINISHED = 10
};

// PM5 Rowing states
enum PM5RowingState {
    PM5_ROWING_INACTIVE = 0,
    PM5_ROWING_ACTIVE = 1
};

// PM5 Stroke states
enum PM5StrokeState {
    PM5_STROKE_WAITING = 0,
    PM5_STROKE_DRIVE = 1,
    PM5_STROKE_DWELL = 2,
    PM5_STROKE_RECOVERY = 3
};

// PM5 Erg machine types
enum PM5ErgMachineType {
    PM5_ERG_ROWER = 0,
    PM5_ERG_SKIERG = 1,
    PM5_ERG_BIKEERG = 2
};

#ifdef Q_OS_ANDROID
#include "androidactivityresultreceiver.h"
#include "keepawakehelper.h"
#include <QJniObject>
#endif

using namespace std::chrono_literals;

bool virtualrower::pm5ModeInUse() {
    QSettings settings;
    return settings.value(QZSettings::virtual_device_rower_pm5, QZSettings::default_virtual_device_rower_pm5).toBool() &&
           !settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
}

QLowEnergyAdvertisingData virtualrower::advertisement(bool pm5Mode, bool heartOnly, bool echelon, bool heartService,
                                                      const QString &echelonName) {
    QLowEnergyAdvertisingData data;
    data.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
    data.setIncludePowerLevel(true);

    if (echelon) {
        data.setLocalName(echelonName);
    } else if (pm5Mode) {
        // PM5 device name format: "PM5 XXXXXX" where XXXXXX is serial number
        data.setLocalName(QStringLiteral("PM5 430000000"));
        qDebug() << "Advertising as PM5 Concept2 rower";
    } else {
        data.setLocalName(QStringLiteral("PM5"));
    }

    QList<QBluetoothUuid> services;

    if (!heartOnly && !echelon) {
        if (pm5Mode) {
            // PM5 uses Concept2 proprietary services
            // Only advertise the discovery service UUID (128-bit UUIDs are large)
            // The other services will be discovered after connection
            services << PM5_DISCOVERY_SERVICE_UUID;
        } else {
            services << ((QBluetoothUuid::ServiceClassUuid)0x1826);
        }
    }

    if (echelon) {
        services << QBluetoothUuid(QStringLiteral("0bf669f0-45f2-11e7-9598-0800200c9a66"));
    }

    if (heartService || heartOnly) {
        services << QBluetoothUuid::ServiceClassUuid::HeartRate;
    }

    if (!pm5Mode && !echelon) {
        services << ((QBluetoothUuid::ServiceClassUuid)0xFF00);
    }

    data.setServices(services);
    return data;
}

const char *virtualrower::androidAdvertisingMethod(bool pm5Mode) {
    return pm5Mode ? "startAdvertisingRowerPM5" : "startAdvertisingRower";
}

virtualrower::virtualrower(bluetoothdevice *t, bool noWriteResistance, bool noHeartService) {
    Rower = t;

    this->noHeartService = noHeartService;

    // the virtual rower is Bluetooth only: without an adapter there is nothing to start
    if (noBluetoothAdapter())
        return;

    QSettings settings;
    bool heart_only =
        settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
    bool echelon = settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
    const QString echelonAdvertisingName =
        !t->bluetoothDevice.name().isEmpty() ? t->bluetoothDevice.name() : QStringLiteral("ROW-S-015244");

    // Check if PM5 mode is enabled
    pm5Mode = pm5ModeInUse();
    virtualRowerCadenceGain =
        settings.value(QZSettings::virtual_device_rower_cadence_gain,
                       QZSettings::default_virtual_device_rower_cadence_gain)
            .toDouble();
    virtualRowerCadenceOffset =
        settings.value(QZSettings::virtual_device_rower_cadence_offset,
                       QZSettings::default_virtual_device_rower_cadence_offset)
            .toDouble();
    qDebug() << "virtualrower PM5 mode:" << pm5Mode << "cadence gain:" << virtualRowerCadenceGain
             << "cadence offset:" << virtualRowerCadenceOffset;

    Q_UNUSED(noWriteResistance)
    if (settings.value(QZSettings::garmin_bluetooth_compatibility, QZSettings::default_garmin_bluetooth_compatibility).toBool())
        m_garminUse = CurrentSetup::GarminNotUsed;

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    if (ios_peloton_workaround && !heart_only) {

        qDebug() << "ios_zwift_workaround activated!";
        h = new lockscreen();
        if (pm5Mode) {
            h->virtualrower_ios_pm5(true);
            qDebug() << "iOS PM5 mode enabled";
        } else {
            h->virtualrower_ios();
        }
        m_protocol = pm5Mode ? QStringLiteral("PM5") : QStringLiteral("FTMS");
        m_advertisedName = pm5Mode ? QStringLiteral("PM5 430000000") : QStringLiteral("QZ");
        m_appConnectionKnown = false;
        m_heartRoute.inData = true;
        m_heartRoute.service = !pm5Mode; // virtualrower.swift adds it for PM5 too, but never notifies it
    } else

#endif
#endif
    {
        //! [Advertising Data]
        advertisingData = advertisement(pm5Mode, heart_only, echelon, !this->noHeartService, echelonAdvertisingName);
        //! [Advertising Data]

        if (!heart_only && !echelon) {
            if (pm5Mode) {
                // Setup PM5 Concept2 rowing service
                setupPM5Services();
            } else {
                // Setup FTMS service (original code)
                serviceDataFIT.setType(QLowEnergyServiceData::ServiceTypePrimary);
                QLowEnergyCharacteristicData charDataFIT;
                charDataFIT.setUuid((QBluetoothUuid::CharacteristicType)0x2ACC); // FitnessMachineFeatureCharacteristicUuid
                QByteArray valueFIT;

                valueFIT.append((char)0x83);
                valueFIT.append((char)0x14);
                valueFIT.append((char)0x00);
                valueFIT.append((char)0x00);
                valueFIT.append((char)0x0C);
                valueFIT.append((char)0xe0);
                valueFIT.append((char)0x00);
                valueFIT.append((char)0x00);
                charDataFIT.setValue(valueFIT);
                charDataFIT.setProperties(QLowEnergyCharacteristic::Read);

                QLowEnergyCharacteristicData charDataFIT2;
                charDataFIT2.setUuid(
                    (QBluetoothUuid::CharacteristicType)0x2AD6); // supported_resistance_level_rangeCharacteristicUuid
                charDataFIT2.setProperties(QLowEnergyCharacteristic::Read);
                QByteArray valueFIT2;
                valueFIT2.append((char)0x0A); // min resistance value
                valueFIT2.append((char)0x00); // min resistance value
                valueFIT2.append((char)0x96); // max resistance value
                valueFIT2.append((char)0x00); // max resistance value
                valueFIT2.append((char)0x0A); // step resistance
                valueFIT2.append((char)0x00); // step resistance
                charDataFIT2.setValue(valueFIT2);

                QLowEnergyCharacteristicData charDataFIT3;
                charDataFIT3.setUuid((QBluetoothUuid::CharacteristicType)0x2AD9); // Fitness Machine Control Point
                charDataFIT3.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
                const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                              QByteArray(2, 0));
                charDataFIT3.addDescriptor(cpClientConfig);

                QLowEnergyCharacteristicData charDataFIT4;
                charDataFIT4.setUuid((QBluetoothUuid::CharacteristicType)0x2AD1); // rower
                charDataFIT4.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                QByteArray descriptor;
                descriptor.append((char)0x01);
                descriptor.append((char)0x00);
                const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptor);
                charDataFIT4.addDescriptor(clientConfig4);

                QLowEnergyCharacteristicData charDataFIT5;
                charDataFIT5.setUuid((QBluetoothUuid::CharacteristicType)0x2ADA); // Fitness Machine status
                charDataFIT5.setProperties(QLowEnergyCharacteristic::Notify);
                QByteArray descriptor5;
                descriptor5.append((char)0x01);
                descriptor5.append((char)0x00);
                const QLowEnergyDescriptorData clientConfig5(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                             descriptor5);
                charDataFIT5.addDescriptor(clientConfig5);

                QLowEnergyCharacteristicData charDataFIT6;
                charDataFIT6.setUuid((QBluetoothUuid::CharacteristicType)0x2AD3);
                charDataFIT6.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                QByteArray valueFIT6;
                valueFIT6.append((char)0x00);
                valueFIT6.append((char)0x01);
                charDataFIT6.setValue(valueFIT6);
                QByteArray descriptor6;
                descriptor6.append((char)0x01);
                descriptor6.append((char)0x00);
                const QLowEnergyDescriptorData clientConfig6(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                             descriptor6);
                charDataFIT6.addDescriptor(clientConfig6);
                charDataFIT6.setProperties(QLowEnergyCharacteristic::Read);

                serviceDataFIT.setUuid((QBluetoothUuid::ServiceClassUuid)0x1826); // FitnessMachineServiceUuid
                serviceDataFIT.addCharacteristic(charDataFIT);
                serviceDataFIT.addCharacteristic(charDataFIT2);
                serviceDataFIT.addCharacteristic(charDataFIT3);
                serviceDataFIT.addCharacteristic(charDataFIT4);
                serviceDataFIT.addCharacteristic(charDataFIT5);
                serviceDataFIT.addCharacteristic(charDataFIT6);
            }
        }

        if (!this->noHeartService || heart_only) {

            QLowEnergyCharacteristicData charDataHR;
            charDataHR.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement));
            charDataHR.setValue(QByteArray(2, 0));
            charDataHR.setProperties(QLowEnergyCharacteristic::Notify);
            const QLowEnergyDescriptorData clientConfigHR(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                          QByteArray(2, 0));
            charDataHR.addDescriptor(clientConfigHR);

            serviceDataHR.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataHR.setUuid(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HeartRate));
            serviceDataHR.addCharacteristic(charDataHR);
        }

        if (echelon) {
            serviceDataEchelonDiscovery.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataEchelonDiscovery.setUuid(QBluetoothUuid(QStringLiteral("0bf669f0-45f2-11e7-9598-0800200c9a66")));

            serviceDataEchelon.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataEchelon.setUuid(QBluetoothUuid(QStringLiteral("0bf669f1-45f2-11e7-9598-0800200c9a66")));

            QLowEnergyCharacteristicData echelonWrite;
            echelonWrite.setUuid(QBluetoothUuid(QStringLiteral("0bf669f2-45f2-11e7-9598-0800200c9a66")));
            echelonWrite.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);

            QLowEnergyCharacteristicData echelonNotify1;
            echelonNotify1.setUuid(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
            echelonNotify1.setProperties(QLowEnergyCharacteristic::Notify);
            echelonNotify1.addDescriptor(QLowEnergyDescriptorData(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                                  QByteArray::fromHex("0100")));

            QLowEnergyCharacteristicData echelonNotify2;
            echelonNotify2.setUuid(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
            echelonNotify2.setProperties(QLowEnergyCharacteristic::Notify);
            echelonNotify2.addDescriptor(QLowEnergyDescriptorData(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                                  QByteArray::fromHex("0100")));

            serviceDataEchelon.addCharacteristic(echelonWrite);
            serviceDataEchelon.addCharacteristic(echelonNotify1);
            serviceDataEchelon.addCharacteristic(echelonNotify2);

            // The real Echelon rower also exposes a Device Information service and the Nordic Secure DFU
            // service (it runs on a Nordic chip). They are never read during the unlock handshake in the
            // snoop, but we replicate them so the Echelon app sees an identical GATT layout.
            QLowEnergyCharacteristicData disManufacturer;
            disManufacturer.setUuid(QBluetoothUuid::CharacteristicType::ManufacturerNameString);
            disManufacturer.setProperties(QLowEnergyCharacteristic::Read);
            disManufacturer.setValue(QByteArray("Echelon"));

            QLowEnergyCharacteristicData disModel;
            disModel.setUuid(QBluetoothUuid::CharacteristicType::ModelNumberString);
            disModel.setProperties(QLowEnergyCharacteristic::Read);
            disModel.setValue(echelonAdvertisingName.toUtf8());

            QLowEnergyCharacteristicData disHardware;
            disHardware.setUuid(QBluetoothUuid::CharacteristicType::HardwareRevisionString);
            disHardware.setProperties(QLowEnergyCharacteristic::Read);
            disHardware.setValue(QByteArray("1.0"));

            QLowEnergyCharacteristicData disFirmware;
            disFirmware.setUuid(QBluetoothUuid::CharacteristicType::FirmwareRevisionString);
            disFirmware.setProperties(QLowEnergyCharacteristic::Read);
            disFirmware.setValue(QByteArray("1.0.0"));

            serviceDataEchelonDIS.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataEchelonDIS.setUuid(QBluetoothUuid::ServiceClassUuid::DeviceInformation);
            serviceDataEchelonDIS.addCharacteristic(disManufacturer);
            serviceDataEchelonDIS.addCharacteristic(disModel);
            serviceDataEchelonDIS.addCharacteristic(disHardware);
            serviceDataEchelonDIS.addCharacteristic(disFirmware);

            // Nordic Secure DFU service (0xFE59) with the buttonless DFU characteristic. We only expose it
            // for parity; QZ does not implement firmware flashing, so it intentionally has no handler.
            QLowEnergyCharacteristicData dfuButtonless;
            dfuButtonless.setUuid(QBluetoothUuid(QStringLiteral("8ec90003-f315-4f60-9fb8-838830daea50")));
            dfuButtonless.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
            dfuButtonless.addDescriptor(QLowEnergyDescriptorData(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                                 QByteArray::fromHex("0000")));

            serviceDataEchelonDFU.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataEchelonDFU.setUuid(QBluetoothUuid(QStringLiteral("0000fe59-0000-1000-8000-00805f9b34fb")));
            serviceDataEchelonDFU.addCharacteristic(dfuButtonless);
        }

        m_protocol = echelon      ? QStringLiteral("Echelon")
                     : pm5Mode    ? QStringLiteral("PM5")
                     : heart_only ? QStringLiteral("Heart Rate")
                                  : QStringLiteral("FTMS");
        m_advertisedName = echelon ? echelonAdvertisingName : nameOnAir(advertisingData.localName());
        m_heartRoute.inData = !heart_only && !echelon;
        m_heartRoute.service = !this->noHeartService || heart_only;
#ifdef Q_OS_ANDROID
        m_heartRoute.advertised = false; // BleAdvertiser.java leaves it out
#endif

        //! [Start Advertising]
        leController = QLowEnergyController::createPeripheral();
        Q_ASSERT(leController);

        if (pm5Mode && !echelon) {
            // Add PM5 services in correct order
            // GAP service first (standard BLE requirement)
            servicePM5GAP = leController->addService(serviceDataPM5GAP);
            QThread::msleep(100);
            // Device Information service
            servicePM5DeviceInfo = leController->addService(serviceDataPM5DeviceInfo);
            QThread::msleep(100);
            // Control service (for CSAFE commands)
            servicePM5Control = leController->addService(serviceDataPM5Control);
            QThread::msleep(100);
            // Rowing service (main data service)
            servicePM5Rowing = leController->addService(serviceDataPM5Rowing);
            QThread::msleep(100);

            qDebug() << "PM5 services added: GAP, DeviceInfo, Control, Rowing";
        } else if (!echelon) {
            serviceFIT = leController->addService(serviceDataFIT);
            QThread::msleep(100); // give time to Android to add the service async.ly
        }

        if (echelon) {
            serviceEchelonDiscovery = leController->addService(serviceDataEchelonDiscovery);
            QThread::msleep(100);
            serviceEchelon = leController->addService(serviceDataEchelon);
            QThread::msleep(100);
            serviceEchelonDIS = leController->addService(serviceDataEchelonDIS);
            QThread::msleep(100);
            serviceEchelonDFU = leController->addService(serviceDataEchelonDFU);
        }
        if (!this->noHeartService || heart_only) {
            serviceHR = leController->addService(serviceDataHR);
        }
        followApps({serviceFIT, servicePM5Control, servicePM5Rowing, serviceEchelon, serviceEchelonDFU, serviceHR});

        if (!pm5Mode && !echelon && serviceFIT) {
            QObject::connect(serviceFIT, &QLowEnergyService::characteristicChanged, this,
                             &virtualrower::characteristicChanged);
        }
        if (serviceEchelon) {
            QObject::connect(serviceEchelon, &QLowEnergyService::characteristicChanged, this,
                             &virtualrower::characteristicChanged);
        }

        bool bluetooth_relaxed =
            settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();
        QLowEnergyAdvertisingParameters pars = QLowEnergyAdvertisingParameters();
        if (!bluetooth_relaxed) {
            pars.setInterval(100, 100);
        }

#ifdef Q_OS_ANDROID
        if (echelon) {
            QJniObject::callStaticMethod<void>(
                "org/cagnulen/qdomyoszwift/BleAdvertiser", "startAdvertisingEchelon",
                "(Landroid/content/Context;Ljava/lang/String;)V", QNativeInterface::QAndroidApplication::context().object(),
                QJniObject::fromString(echelonAdvertisingName).object<jstring>());
        } else {
            QJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                      androidAdvertisingMethod(pm5Mode), "(Landroid/content/Context;)V",
                                                      QNativeInterface::QAndroidApplication::context().object());
        }
#else
        leController->startAdvertising(pars, advertisingData, advertisingData);
#endif

        //! [Start Advertising]
    }

    //! [Provide Heartbeat]
    QObject::connect(&rowerTimer, &QTimer::timeout, this, &virtualrower::rowerProvider);
    if (settings.value(QZSettings::race_mode, QZSettings::default_race_mode).toBool())
        rowerTimer.start(100ms);
    else
        rowerTimer.start(1s);

    //! [Provide Heartbeat]
    QObject::connect(leController, &QLowEnergyController::connected, this, [this]() {
        ftmsDistance = FtmsDistance{};
        ftmsStrokeCount = FtmsStrokeCount{};
    });
    QObject::connect(leController, &QLowEnergyController::disconnected, this, &virtualrower::reconnect);
    QObject::connect(
        leController,
        &QLowEnergyController::errorOccurred, this,
        &virtualrower::error);
}

// The next virtual device starts its own advertising and server: the ones of this device must not stay on air
virtualrower::~virtualrower() {
    rowerTimer.stop();

    if (leController) {
#ifdef Q_OS_ANDROID
        QJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser", "stopAdvertising",
                                                  "(Landroid/content/Context;)V",
                                                  QNativeInterface::QAndroidApplication::context().object());
#endif
        leController->disconnect(this);
        leController->stopAdvertising();
        leController->disconnectFromDevice();
        delete leController;
        leController = nullptr;
    }
}

void virtualrower::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    QByteArray reply;
    QSettings settings;
    if (characteristic.uuid().toUInt16() == 0x2AD9 && !newValue.isEmpty() &&
        newValue.at(0) == FTMS_SET_TARGET_POWER) {
        settings.setValue(QZSettings::zwift_erg, true);
    } else if (characteristic.uuid().toUInt16() == 0x2AD9 && !newValue.isEmpty() &&
               (newValue.at(0) == FTMS_SET_TARGET_INCLINATION ||
                newValue.at(0) == FTMS_SET_TARGET_RESISTANCE_LEVEL ||
                newValue.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS)) {
        settings.setValue(QZSettings::zwift_erg, false);
    }
    bool erg_mode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();
    qDebug() << QStringLiteral("characteristicChanged ") + QString::number(characteristic.uuid().toUInt16()) +
                    QStringLiteral(" ") + newValue.toHex(' ');

    lastFTMSFrameReceived = QDateTime::currentMSecsSinceEpoch();

    switch (characteristic.uuid().toUInt16()) {

    case 0x2AD9: // Fitness Machine Control Point

        if ((char)newValue.at(0) == FTMS_SET_TARGET_RESISTANCE_LEVEL) {

            // Set Target Resistance
            resistance_t uresistance = newValue.at(1);
            uresistance = uresistance / 10;
            /*
            if (force_resistance && !erg_mode) {
                rower->changeResistance(uresistance);
            }*/
            qDebug() << QStringLiteral("new requested resistance ") + QString::number(uresistance);
            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((quint8)FTMS_SET_TARGET_RESISTANCE_LEVEL);
            reply.append((quint8)FTMS_SUCCESS);
        } else if ((char)newValue.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) // simulation parameter

        {
            qDebug() << QStringLiteral("indoor rower simulation parameters");
            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((quint8)FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS);
            reply.append((quint8)FTMS_SUCCESS);

            int16_t iresistance = (((uint8_t)newValue.at(3)) + (newValue.at(4) << 8));
            //slopeChanged(iresistance);
        } else if ((char)newValue.at(0) == FTMS_SET_TARGET_POWER) // erg mode

        {
            qDebug() << QStringLiteral("erg mode");
            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((quint8)FTMS_SET_TARGET_POWER);
            reply.append((quint8)FTMS_SUCCESS);

            uint16_t power = (((uint8_t)newValue.at(1)) + (newValue.at(2) << 8));
            //powerChanged(power);
        } else if ((char)newValue.at(0) == FTMS_START_RESUME) {
            qDebug() << QStringLiteral("start simulation!");

            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((quint8)FTMS_START_RESUME);
            reply.append((quint8)FTMS_SUCCESS);
        } else if ((char)newValue.at(0) == FTMS_REQUEST_CONTROL) {
            qDebug() << QStringLiteral("control requested");

            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((char)FTMS_REQUEST_CONTROL);
            reply.append((quint8)FTMS_SUCCESS);
        } else {
            qDebug() << QStringLiteral("not supported");

            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((quint8)newValue.at(0));
            reply.append((quint8)FTMS_NOT_SUPPORTED);
        }

        QLowEnergyCharacteristic characteristic =
            serviceFIT->characteristic((QBluetoothUuid::CharacteristicType)0x2AD9);
        Q_ASSERT(characteristic.isValid());
        if (leController->state() != QLowEnergyController::ConnectedState) {
            qDebug() << QStringLiteral("virtual rower not connected");

            return;
        }
        writeCharacteristic(serviceFIT, characteristic, reply);
        break;
    }

    if (characteristic.uuid() == QBluetoothUuid(QStringLiteral("0bf669f2-45f2-11e7-9598-0800200c9a66")) &&
        serviceEchelon && newValue.length() > 3 && leController->state() == QLowEnergyController::ConnectedState) {
        // When QZ is backed by a real Echelon rower, forward the app payload to the rower and let the
        // rower's own notifications be mirrored back to the client (firmware unlock passthrough).
        if (auto *realEchelon = dynamic_cast<echelonrower *>(Rower); realEchelon && realEchelon->connected()) {
            realEchelon->proxyVirtualRowerCommand(newValue);
            return;
        }

        // Otherwise (fake rower / no real Echelon hardware) answer the handshake synthetically, exactly
        // like the real Echelon rower does in the HCI snoop traces.
        QLowEnergyCharacteristic notify1 =
            serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
        QLowEnergyCharacteristic notify2 =
            serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));

        if (notify1.isValid()) {
            const uint8_t command = static_cast<uint8_t>(newValue.at(1));
            if (command == 0xA4) {
                // The Echelon app opens the handshake with A4 (f0 a4 00 94), like the treadmill/bike.
                writeCharacteristic(serviceEchelon, notify1, QByteArray::fromHex("f0a4010095"));
            } else if (command == 0xA5) {
                writeCharacteristic(serviceEchelon, notify1, QByteArray::fromHex("f0a5010ea4"));
            } else if (command == 0xA1) {
                // Echelon rower model/info reply (from snoop)
                writeCharacteristic(serviceEchelon, notify1, QByteArray::fromHex("f0a106101e0050060520"));
                echelonInitDone = true;
            } else if (command == 0xA3) {
                writeCharacteristic(serviceEchelon, notify1, QByteArray::fromHex("f0a3022001b6"));
            } else if (command == 0xB0 && static_cast<uint8_t>(newValue.at(3)) == 0x00) {
                if (auto *rowerDevice = qobject_cast<rower *>(Rower)) {
                    rowerDevice->stop(false);
                }
                writeCharacteristic(serviceEchelon, notify2, QByteArray::fromHex("f0d00100c1"));
            } else if (command == 0xB0 && notify2.isValid()) {
                if (auto *rowerDevice = qobject_cast<rower *>(Rower)) {
                    rowerDevice->start();
                }
                writeCharacteristic(serviceEchelon, notify2, QByteArray::fromHex("f0d00101c2"));
            } else if (command == 0xA0) {
                // keep-alive echo
                writeCharacteristic(serviceEchelon, notify1, newValue);
            }
        }
    }
}

void virtualrower::relayEchelonPacket(const QBluetoothUuid &sourceUuid, const QByteArray &value) {
    if (!serviceEchelon || !leController || leController->state() != QLowEnergyController::ConnectedState) {
        return;
    }

    QLowEnergyCharacteristic targetCharacteristic;
    if (sourceUuid == QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66"))) {
        targetCharacteristic =
            serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
    } else if (sourceUuid == QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66"))) {
        targetCharacteristic =
            serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    } else {
        return;
    }

    if (!targetCharacteristic.isValid()) {
        qDebug() << QStringLiteral("virtual echelon rower target characteristic is invalid");
        return;
    }

    writeCharacteristic(serviceEchelon, targetCharacteristic, value);
}

void virtualrower::echelonWriteStatus() {
    if (!serviceEchelon) {
        return;
    }

    QLowEnergyCharacteristic characteristic =
        serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    if (!characteristic.isValid()) {
        return;
    }

    const QTime elapsed = Rower->elapsedTime();
    const uint16_t elapsedSeconds =
        static_cast<uint16_t>((elapsed.hour() * 3600) + (elapsed.minute() * 60) + elapsed.second());

    const uint8_t cadence = static_cast<uint8_t>(qRound(Rower->currentCadence().value())); // strokes per minute
    const uint32_t strokeCount = static_cast<uint32_t>(qRound(static_cast<rower *>(Rower)->currentStrokesCount().value()));
    const uint32_t distanceMeters = static_cast<uint32_t>(qRound(Rower->odometer() * 1000.0));

    // The parser reconstructs the speed as (60 / pace) * 30, so encode pace = 1800 / speed[km/h]
    const double speed = Rower->currentSpeed().value();
    uint16_t pace = 0;
    if (speed > 0.0) {
        pace = static_cast<uint16_t>(qBound(1.0, qRound(1800.0 / speed) * 1.0, 65535.0));
    }

    writeCharacteristic(serviceEchelon, characteristic,
                        echelonPacket({
                            0xf0,
                            0xd1,
                            0x11,
                            static_cast<uint8_t>(elapsedSeconds >> 8),
                            static_cast<uint8_t>(elapsedSeconds),
                            0x00,
                            0x00,
                            0x00,
                            0x00,
                            static_cast<uint8_t>(strokeCount),
                            0x00,
                            cadence,
                            0x00,
                            static_cast<uint8_t>(pace >> 8),
                            static_cast<uint8_t>(pace),
                            static_cast<uint8_t>(distanceMeters >> 16),
                            static_cast<uint8_t>(distanceMeters >> 8),
                            static_cast<uint8_t>(distanceMeters),
                            0x00,
                            0x00,
                        }));
}

void virtualrower::echelonWriteResistance() {
    if (!serviceEchelon) {
        return;
    }

    const int resistance = qRound(Rower->currentResistance().value());
    if (echelonLastResistance == resistance) {
        return;
    }

    QLowEnergyCharacteristic characteristic =
        serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    if (!characteristic.isValid()) {
        return;
    }

    writeCharacteristic(serviceEchelon, characteristic,
                        echelonPacket({0xf0, 0xd2, 0x01, static_cast<uint8_t>(qBound(0, resistance, 255))}));
    echelonLastResistance = resistance;
}

void virtualrower::writeCharacteristic(QLowEnergyService *service, const QLowEnergyCharacteristic &characteristic,
                                       const QByteArray &value) {
    try {
        qDebug() << QStringLiteral("virtualrower::writeCharacteristic ") + service->serviceName() +
                        QStringLiteral(" ") + characteristic.name() + QStringLiteral(" ") + value.toHex(' ');
        service->writeCharacteristic(characteristic, value); // Potentially causes notification.
    } catch (...) {
        qDebug() << QStringLiteral("virtual rower error!");
    }
}

void virtualrower::reconnect() {

    QSettings settings;
    bool bluetooth_relaxed =
        settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();

    if (bluetooth_relaxed) {
        return;
    }

    bool heart_only =
        settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();

    qDebug() << QStringLiteral("virtualrower::reconnect") << "pm5Mode:" << pm5Mode;
    leController->disconnectFromDevice();
    if (waitForClose(leController, [this]() { reconnect(); }))
        return;

    const bool echelon =
        settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();

    if (pm5Mode && !echelon) {
        // Add PM5 services in correct order
        servicePM5GAP = leController->addService(serviceDataPM5GAP);
        QThread::msleep(100);
        servicePM5DeviceInfo = leController->addService(serviceDataPM5DeviceInfo);
        QThread::msleep(100);
        servicePM5Control = leController->addService(serviceDataPM5Control);
        QThread::msleep(100);
        servicePM5Rowing = leController->addService(serviceDataPM5Rowing);
        QThread::msleep(100);
    } else if (!echelon) {
        serviceFIT = leController->addService(serviceDataFIT);
        // the commands of an app come to the new service only
        if (serviceFIT)
            QObject::connect(serviceFIT, &QLowEnergyService::characteristicChanged, this,
                             &virtualrower::characteristicChanged);
        QThread::msleep(100); // give time to Android to add the service async.ly
    }
    if (echelon && !serviceDataEchelon.characteristics().isEmpty()) {
        serviceEchelonDiscovery = leController->addService(serviceDataEchelonDiscovery);
        QThread::msleep(100);
        serviceEchelon = leController->addService(serviceDataEchelon);
        if (serviceEchelon) {
            QObject::connect(serviceEchelon, &QLowEnergyService::characteristicChanged, this,
                             &virtualrower::characteristicChanged);
        }
        QThread::msleep(100);
        if (!serviceDataEchelonDIS.characteristics().isEmpty()) {
            serviceEchelonDIS = leController->addService(serviceDataEchelonDIS);
            QThread::msleep(100);
        }
        if (!serviceDataEchelonDFU.characteristics().isEmpty()) {
            serviceEchelonDFU = leController->addService(serviceDataEchelonDFU);
            QThread::msleep(100);
        }
    }

    if (!this->noHeartService || heart_only)
        serviceHR = leController->addService(serviceDataHR);
    followApps({serviceFIT, servicePM5Control, servicePM5Rowing, serviceEchelon, serviceEchelonDFU, serviceHR});

    QLowEnergyAdvertisingParameters pars;
    pars.setInterval(100, 100);
#ifdef Q_OS_ANDROID
    if (echelon) {
        const QString echelonAdvertisingName =
            !Rower->bluetoothDevice.name().isEmpty() ? Rower->bluetoothDevice.name() : QStringLiteral("ROW-S-015244");
        QJniObject::callStaticMethod<void>(
            "org/cagnulen/qdomyoszwift/BleAdvertiser", "startAdvertisingEchelon",
            "(Landroid/content/Context;Ljava/lang/String;)V", QNativeInterface::QAndroidApplication::context().object(),
            QJniObject::fromString(echelonAdvertisingName).object<jstring>());
    } else {
        QJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  androidAdvertisingMethod(pm5Mode), "(Landroid/content/Context;)V",
                                                  QNativeInterface::QAndroidApplication::context().object());
    }
#else
    leController->startAdvertising(pars, advertisingData, advertisingData);
#endif

}

QByteArray virtualrower::FtmsDistance::field(bluetoothdevice &device) {
    const double rawKm = qMax(0.0, device.odometerFromStartup());
    if (!initialized) {
        // Preserve the workout distance when a client first connects.
        totalKm = qMax(0.0, device.odometer());
        initialized = true;
    } else {
        // A reset of the hardware counter starts a new baseline without subtracting distance.
        totalKm += qMax(0.0, rawKm - lastRawKm);
    }
    lastRawKm = rawKm;
    const uint32_t distance = static_cast<uint32_t>(totalKm * 1000.0);
    QByteArray field;
    field.append(static_cast<char>(distance & 0xFF));
    field.append(static_cast<char>((distance >> 8) & 0xFF));
    field.append(static_cast<char>((distance >> 16) & 0xFF));
    return field;
}

QByteArray virtualrower::FtmsStrokeCount::field(metric strokes, uint32_t fallback) {
    const double raw = qMax(0.0, strokes.valueRaw());
    uint32_t count = fallback;
    if (initialized || raw > 0.0) {
        if (!initialized) {
            // Match the current workout count when the FTMS client connects.
            total = qMax(0.0, strokes.value());
            initialized = true;
        } else {
            // A local workout reset changes the offset, not the raw counter.
            // A hardware counter reset must not subtract already sent strokes.
            total += qMax(0.0, raw - lastRaw);
        }
        lastRaw = raw;
        count = static_cast<uint32_t>(total);
    }

    QByteArray field;
    field.append(static_cast<char>(count & 0xFF));
    field.append(static_cast<char>((count >> 8) & 0xFF));
    return field;
}

void virtualrower::rowerProvider() {

    QSettings settings;
    bool heart_only =
        settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
    const bool echelon =
        settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();

    double normalizeWattage = Rower->wattsMetricforUI();
    if (normalizeWattage < 0)
        normalizeWattage = 0;

    uint16_t normalizeSpeed = (uint16_t)qRound(Rower->currentSpeed().value() * 100);
    const double virtualCadence =
        virtualrowercadence::transform(Rower->currentCadence().value(), virtualRowerCadenceGain, virtualRowerCadenceOffset);
    const uint16_t virtualFtmsStrokeRate =
        static_cast<uint16_t>(qBound(0.0, virtualCadence, 127.5) * 2.0);
    // FTMS encodes stroke rate in 0.5 SPM units; PM5/iOS PM5 uses whole SPM.
    const uint16_t virtualPm5StrokeRate = static_cast<uint16_t>(qBound(0.0, virtualCadence, 255.0));
    const uint16_t virtualOutputCadence = pm5Mode ? virtualPm5StrokeRate : virtualFtmsStrokeRate;

    // Get stroke count based on device type
    metric strokes;
    uint32_t strokeCount = 0;
    if (Rower->deviceType() == ROWING) {
        strokes = static_cast<rower *>(Rower)->currentStrokesCount();
        strokeCount = strokes.value();
    }
    // If the device doesn't expose stroke count, estimate from cadence × elapsed time.
    // MyWhoosh drives avatar arm animation from an incrementing stroke count, not stroke rate,
    // so a perpetual zero keeps the avatar frozen even when stroke rate is non-zero.
    if (strokeCount == 0 && virtualCadence > 0) {
        double totalSeconds = Rower->movingTime().hour() * 3600.0 +
                              Rower->movingTime().minute() * 60.0 +
                              Rower->movingTime().second();
        strokeCount = (uint32_t)(virtualCadence * totalSeconds / 60.0);
    }

    // Get pace based on device type
    uint16_t paceSecs = 0;
    if (Rower->deviceType() == ROWING) {
        paceSecs = QTime(0, 0, 0).secsTo(((rower *)Rower)->currentPace());
    } else {
        // For bikes, pace = odometer / moving_time in seconds
        if (Rower->movingTime().hour() > 0 || Rower->movingTime().minute() > 0 || Rower->movingTime().second() > 0) {
            double totalSecs = Rower->movingTime().hour() * 3600 + Rower->movingTime().minute() * 60 + Rower->movingTime().second();
            if (totalSecs > 0)
                paceSecs = (uint16_t)(Rower->odometer() * 1000.0 / totalSecs);
        }
    }

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    if (h) {
        // really connected to a device
        if (h->virtualrower_updateFTMS(
                normalizeSpeed, (char)Rower->currentResistance().value(), virtualOutputCadence,
                (uint16_t)normalizeWattage, Rower->currentCrankRevolutions(), Rower->lastCrankEventTime(),
                strokeCount, Rower->odometer() * 1000, Rower->calories().value(),
                paceSecs, static_cast<uint8_t>(Rower->deviceType()))) {
            h->virtualrower_setHeartRate(Rower->currentHeart().value());

            uint8_t ftms_message[255];
            int ret = h->virtualrower_getLastFTMSMessage(ftms_message);
            if (ret > 0) {
                lastFTMSFrameReceived = QDateTime::currentMSecsSinceEpoch();
                qDebug() << "FTMS rcv << " << QByteArray::fromRawData((char *)ftms_message, ret).toHex(' ');
                emit ftmsCharacteristicChanged(QLowEnergyCharacteristic(),
                                               QByteArray::fromRawData((char *)ftms_message, ret));
            }
            qDebug() << "last FTMS rcv" << lastFTMSFrameReceived;
            if (lastFTMSFrameReceived > 0 && QDateTime::currentMSecsSinceEpoch() < (lastFTMSFrameReceived + 30000)) { /*
                 if (!erg_mode)
                     writeP2AD9->changeSlope(h->virtualbike_getCurrentSlope(), 0, 0);
                 else {
                     qDebug() << "ios workaround power changed request" << h->virtualbike_getPowerRequested();
                     writeP2AD9->changePower(h->virtualbike_getPowerRequested());
                 }*/
            }
        }
        return;
    }
#endif
#endif

    if (leController->state() != QLowEnergyController::ConnectedState) {
        qDebug() << QStringLiteral("virtual rower not connected");

        return;
    } else {
        bool bluetooth_relaxed =
            settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();
        bool bluetooth_30m_hangs =
            settings.value(QZSettings::bluetooth_30m_hangs, QZSettings::default_bluetooth_30m_hangs).toBool();
        if (bluetooth_relaxed) {

            leController->stopAdvertising();
        }

        if (lastFTMSFrameReceived > 0 && QDateTime::currentMSecsSinceEpoch() > (lastFTMSFrameReceived + 5000) &&
            bluetooth_30m_hangs) {
            lastFTMSFrameReceived = 0;
            qDebug() << QStringLiteral("virtual rower timeout, reconnecting...");

            reconnect();
            return;
        }

        qDebug() << QStringLiteral("virtual rower connected");
    }

    QByteArray value;

    if (!heart_only && !echelon) {
        if (pm5Mode) {
            // PM5 Concept2 protocol
            if (!servicePM5Rowing) {
                qDebug() << QStringLiteral("servicePM5Rowing not available");
                return;
            }

            // Send General Status (CE060031)
            QByteArray generalStatus = buildPM5GeneralStatus();
            QLowEnergyCharacteristic charGeneralStatus = servicePM5Rowing->characteristic(PM5_GENERAL_STATUS_UUID);
            if (charGeneralStatus.isValid()) {
                writeCharacteristic(servicePM5Rowing, charGeneralStatus, generalStatus);
                qDebug() << "PM5 General Status:" << generalStatus.toHex(' ');
            }

            // Send Additional Status (CE060032)
            QByteArray additionalStatus = buildPM5AdditionalStatus();
            QLowEnergyCharacteristic charAdditionalStatus = servicePM5Rowing->characteristic(PM5_ADDITIONAL_STATUS_UUID);
            if (charAdditionalStatus.isValid()) {
                writeCharacteristic(servicePM5Rowing, charAdditionalStatus, additionalStatus);
                qDebug() << "PM5 Additional Status:" << additionalStatus.toHex(' ');
            }

            // Send Additional Status 2 (CE060033)
            QByteArray additionalStatus2 = buildPM5AdditionalStatus2();
            QLowEnergyCharacteristic charAdditionalStatus2 = servicePM5Rowing->characteristic(PM5_ADDITIONAL_STATUS2_UUID);
            if (charAdditionalStatus2.isValid()) {
                writeCharacteristic(servicePM5Rowing, charAdditionalStatus2, additionalStatus2);
                qDebug() << "PM5 Additional Status 2:" << additionalStatus2.toHex(' ');
            }

            // Send Stroke Data (CE060035)
            QByteArray strokeData = buildPM5StrokeData();
            QLowEnergyCharacteristic charStrokeData = servicePM5Rowing->characteristic(PM5_STROKE_DATA_UUID);
            if (charStrokeData.isValid()) {
                writeCharacteristic(servicePM5Rowing, charStrokeData, strokeData);
                qDebug() << "PM5 Stroke Data:" << strokeData.toHex(' ');
            }

            // Send Additional Stroke Data (CE060036)
            QByteArray additionalStrokeData = buildPM5AdditionalStrokeData();
            QLowEnergyCharacteristic charAdditionalStrokeData = servicePM5Rowing->characteristic(PM5_ADDITIONAL_STROKE_DATA_UUID);
            if (charAdditionalStrokeData.isValid()) {
                writeCharacteristic(servicePM5Rowing, charAdditionalStrokeData, additionalStrokeData);
                qDebug() << "PM5 Additional Stroke Data:" << additionalStrokeData.toHex(' ');
            }

            // Send Multiplexed Info (CE060080) - some clients only subscribe to this
            QLowEnergyCharacteristic charMultiplexed = servicePM5Rowing->characteristic(PM5_MULTIPLEXED_INFO_UUID);
            if (charMultiplexed.isValid()) {
                // Send General Status via multiplexed (0x31 prefix)
                QByteArray muxGeneralStatus;
                muxGeneralStatus.append((char)0x31);
                muxGeneralStatus.append(generalStatus);
                writeCharacteristic(servicePM5Rowing, charMultiplexed, muxGeneralStatus);

                // Send Additional Status via multiplexed (0x32 prefix)
                QByteArray muxAdditionalStatus;
                muxAdditionalStatus.append((char)0x32);
                muxAdditionalStatus.append(additionalStatus);
                writeCharacteristic(servicePM5Rowing, charMultiplexed, muxAdditionalStatus);

                // Send Additional Status 2 via multiplexed (0x33 prefix)
                QByteArray muxAdditionalStatus2;
                muxAdditionalStatus2.append((char)0x33);
                muxAdditionalStatus2.append(additionalStatus2);
                writeCharacteristic(servicePM5Rowing, charMultiplexed, muxAdditionalStatus2);

                // Send Stroke Data via multiplexed (0x35 prefix)
                QByteArray muxStrokeData;
                muxStrokeData.append((char)0x35);
                muxStrokeData.append(strokeData);
                writeCharacteristic(servicePM5Rowing, charMultiplexed, muxStrokeData);

                // Send Additional Stroke Data via multiplexed (0x36 prefix)
                QByteArray muxAdditionalStrokeData;
                muxAdditionalStrokeData.append((char)0x36);
                muxAdditionalStrokeData.append(additionalStrokeData);
                writeCharacteristic(servicePM5Rowing, charMultiplexed, muxAdditionalStrokeData);

                qDebug() << "PM5 Multiplexed data sent";
            }
        } else {
            // FTMS protocol (original code)
            value.append((char)0x2C);
            value.append((char)0x03);

            value.append((char)(virtualFtmsStrokeRate & 0xFF)); // Stroke Rate

            value.append(ftmsStrokeCount.field(strokes, strokeCount));

            value.append(ftmsDistance.field(*Rower));

            value.append((char)((uint16_t)(paceSecs & 0xFF)));      // pace
            value.append((char)(((uint16_t)(paceSecs >> 8) & 0xFF))); // pace

            value.append((char)(((uint16_t)Rower->wattsMetricforUI()) & 0xFF));      // watts
            value.append((char)(((uint16_t)Rower->wattsMetricforUI()) >> 8) & 0xFF); // watts

            value.append((char)((uint16_t)(Rower->calories().value()) & 0xFF));        // calories
            value.append((char)(((uint16_t)(Rower->calories().value()) >> 8) & 0xFF)); // calories
            value.append((char)((uint16_t)(Rower->calories().value()) & 0xFF));        // calories
            value.append((char)(((uint16_t)(Rower->calories().value()) >> 8) & 0xFF)); // calories
            value.append((char)((uint16_t)(Rower->calories().value()) & 0xFF));        // calories

            value.append(char(Rower->currentHeart().value())); // Actual value.
            value.append((char)0);                             // Bkool FTMS protocol HRM offset 1280 fix

            if (!serviceFIT) {
                qDebug() << QStringLiteral("serviceFIT not available");

                return;
            }

            QLowEnergyCharacteristic characteristic =
                serviceFIT->characteristic((QBluetoothUuid::CharacteristicType)0x2AD1);
            if (!characteristic.isValid()) {
                qDebug() << QStringLiteral("virtual rower characteristic not valid!");

                return;
            }
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual rower not connected");

                return;
            }
            writeCharacteristic(serviceFIT, characteristic, value);
        }
    }

    if (echelon && echelonInitDone && serviceEchelon) {
        echelonWriteResistance();
        echelonWriteStatus();
    }
    // characteristic
    //        = service->characteristic((QBluetoothUuid::CharacteristicType)0x2AD9); // Fitness Machine Control Point
    // Q_ASSERT(characteristic.isValid());
    // service->readCharacteristic(characteristic);

    if (!this->noHeartService || heart_only) {
        if (!serviceHR) {
            qDebug() << QStringLiteral("serviceHR not available");

            return;
        }

        QByteArray valueHR;
        valueHR.append(char(0));                                   // Flags that specify the format of the value.
        valueHR.append(char(Rower->metrics_override_heartrate())); // Actual value.
        QLowEnergyCharacteristic characteristicHR = serviceHR->characteristic(
            QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement));

        Q_ASSERT(characteristicHR.isValid());
        if (leController->state() != QLowEnergyController::ConnectedState) {
            qDebug() << QStringLiteral("virtual rower not connected");

            return;
        }
        writeCharacteristic(serviceHR, characteristicHR, valueHR);
    }
}

bool virtualrower::connected() {
    if (!leController) {

        return false;
    }
    return leController->state() == QLowEnergyController::ConnectedState;
}

void virtualrower::error(QLowEnergyController::Error newError) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    qDebug() << QStringLiteral("virtualrower::controller:ERROR ") +
                    QString::fromLocal8Bit(metaEnum.valueToKey(newError));

    if (newError != QLowEnergyController::RemoteHostClosedError) {
        reconnect();
    }
}

void virtualrower::setupPM5Services() {
    qDebug() << "Setting up PM5 Concept2 services";

    // ========================================
    // Generic Access Service (0x1800) - Standard BLE GAP
    // ========================================
    serviceDataPM5GAP.setType(QLowEnergyServiceData::ServiceTypePrimary);
    serviceDataPM5GAP.setUuid(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::GenericAccess));

    // Device Name (0x2A00)
    QLowEnergyCharacteristicData charDeviceName;
    charDeviceName.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::DeviceName));
    charDeviceName.setProperties(QLowEnergyCharacteristic::Read);
    charDeviceName.setValue(QByteArray("PM5 430000000"));

    // Appearance (0x2A01) - Generic value
    QLowEnergyCharacteristicData charAppearance;
    charAppearance.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::Appearance));
    charAppearance.setProperties(QLowEnergyCharacteristic::Read);
    QByteArray appearanceValue;
    appearanceValue.append((char)0x00);
    appearanceValue.append((char)0x00);
    charAppearance.setValue(appearanceValue);

    // Peripheral Preferred Connection Parameters (0x2A04)
    QLowEnergyCharacteristicData charConnParams;
    charConnParams.setUuid(
        QBluetoothUuid(QBluetoothUuid::CharacteristicType::PeripheralPreferredConnectionParameters));
    charConnParams.setProperties(QLowEnergyCharacteristic::Read);
    QByteArray connParamsValue;
    connParamsValue.append((char)0x18); // Min interval (24 * 1.25ms = 30ms)
    connParamsValue.append((char)0x00);
    connParamsValue.append((char)0x18); // Max interval
    connParamsValue.append((char)0x00);
    connParamsValue.append((char)0x00); // Slave latency
    connParamsValue.append((char)0x00);
    connParamsValue.append((char)0xE8); // Supervision timeout (1000 * 10ms = 10s)
    connParamsValue.append((char)0x03);
    charConnParams.setValue(connParamsValue);

    serviceDataPM5GAP.addCharacteristic(charDeviceName);
    serviceDataPM5GAP.addCharacteristic(charAppearance);
    serviceDataPM5GAP.addCharacteristic(charConnParams);

    // ========================================
    // PM5 Device Information Service (CE060010)
    // ========================================
    serviceDataPM5DeviceInfo.setType(QLowEnergyServiceData::ServiceTypePrimary);
    serviceDataPM5DeviceInfo.setUuid(PM5_DEVICE_INFO_SERVICE_UUID);

    // Model (CE060011) - "PM5" padded to 16 bytes
    QLowEnergyCharacteristicData charModel;
    charModel.setUuid(PM5_MODEL_UUID);
    charModel.setProperties(QLowEnergyCharacteristic::Read);
    QByteArray modelValue = QByteArray("PM5").leftJustified(16, '\0');
    charModel.setValue(modelValue);

    // Serial Number (CE060012)
    QLowEnergyCharacteristicData charSerial;
    charSerial.setUuid(PM5_SERIAL_UUID);
    charSerial.setProperties(QLowEnergyCharacteristic::Read);
    charSerial.setValue(QByteArray("430000000"));

    // Hardware Revision (CE060013)
    QLowEnergyCharacteristicData charHwRev;
    charHwRev.setUuid(PM5_HARDWARE_REV_UUID);
    charHwRev.setProperties(QLowEnergyCharacteristic::Read);
    charHwRev.setValue(QByteArray("000"));

    // Firmware Revision (CE060014)
    QLowEnergyCharacteristicData charFwRev;
    charFwRev.setUuid(PM5_FIRMWARE_REV_UUID);
    charFwRev.setProperties(QLowEnergyCharacteristic::Read);
    QByteArray fwRevValue = QByteArray("211").leftJustified(20, '\0');
    charFwRev.setValue(fwRevValue);

    // Manufacturer (CE060015)
    QLowEnergyCharacteristicData charManufacturer;
    charManufacturer.setUuid(PM5_MANUFACTURER_UUID);
    charManufacturer.setProperties(QLowEnergyCharacteristic::Read);
    QByteArray manufacturerValue = QByteArray("Concept2").leftJustified(16, '\0');
    charManufacturer.setValue(manufacturerValue);

    // Erg Machine Type (CE060016) - 0 = Rower
    QLowEnergyCharacteristicData charErgType;
    charErgType.setUuid(PM5_ERG_MACHINE_TYPE_UUID);
    charErgType.setProperties(QLowEnergyCharacteristic::Read);
    QByteArray ergTypeValue;
    ergTypeValue.append((char)PM5_ERG_ROWER);
    charErgType.setValue(ergTypeValue);

    serviceDataPM5DeviceInfo.addCharacteristic(charModel);
    serviceDataPM5DeviceInfo.addCharacteristic(charSerial);
    serviceDataPM5DeviceInfo.addCharacteristic(charHwRev);
    serviceDataPM5DeviceInfo.addCharacteristic(charFwRev);
    serviceDataPM5DeviceInfo.addCharacteristic(charManufacturer);
    serviceDataPM5DeviceInfo.addCharacteristic(charErgType);

    // ========================================
    // PM5 Control Service (CE060020)
    // ========================================
    serviceDataPM5Control.setType(QLowEnergyServiceData::ServiceTypePrimary);
    serviceDataPM5Control.setUuid(PM5_CONTROL_SERVICE_UUID);

    // Control Receive (CE060021) - for receiving commands (CSAFE)
    QLowEnergyCharacteristicData charControlReceive;
    charControlReceive.setUuid(PM5_CONTROL_RECEIVE_UUID);
    charControlReceive.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);
    charControlReceive.setValue(QByteArray(1, 0));

    // Control Transmit (CE060022) - for transmitting responses
    QLowEnergyCharacteristicData charControlTransmit;
    charControlTransmit.setUuid(PM5_CONTROL_TRANSMIT_UUID);
    charControlTransmit.setProperties(QLowEnergyCharacteristic::Indicate);
    QByteArray descriptorCT;
    descriptorCT.append((char)0x02); // Indications enabled
    descriptorCT.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigCT(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorCT);
    charControlTransmit.addDescriptor(clientConfigCT);
    charControlTransmit.setValue(QByteArray(1, 0));

    serviceDataPM5Control.addCharacteristic(charControlReceive);
    serviceDataPM5Control.addCharacteristic(charControlTransmit);

    // ========================================
    // PM5 Rowing Service (CE060030)
    // ========================================
    serviceDataPM5Rowing.setType(QLowEnergyServiceData::ServiceTypePrimary);
    serviceDataPM5Rowing.setUuid(PM5_ROWING_SERVICE_UUID);

    // General Status Characteristic (CE060031) - 19 bytes
    QLowEnergyCharacteristicData charGeneralStatus;
    charGeneralStatus.setUuid(PM5_GENERAL_STATUS_UUID);
    charGeneralStatus.setProperties(QLowEnergyCharacteristic::Notify);
    QByteArray descriptorGS;
    descriptorGS.append((char)0x01);
    descriptorGS.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigGS(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorGS);
    charGeneralStatus.addDescriptor(clientConfigGS);
    charGeneralStatus.setValue(QByteArray(19, 0));

    // Additional Status Characteristic (CE060032) - 19 bytes
    QLowEnergyCharacteristicData charAdditionalStatus;
    charAdditionalStatus.setUuid(PM5_ADDITIONAL_STATUS_UUID);
    charAdditionalStatus.setProperties(QLowEnergyCharacteristic::Notify);
    QByteArray descriptorAS;
    descriptorAS.append((char)0x01);
    descriptorAS.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigAS(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorAS);
    charAdditionalStatus.addDescriptor(clientConfigAS);
    charAdditionalStatus.setValue(QByteArray(19, 0));

    // Additional Status 2 Characteristic (CE060033) - 20 bytes
    QLowEnergyCharacteristicData charAdditionalStatus2;
    charAdditionalStatus2.setUuid(PM5_ADDITIONAL_STATUS2_UUID);
    charAdditionalStatus2.setProperties(QLowEnergyCharacteristic::Notify);
    QByteArray descriptorAS2;
    descriptorAS2.append((char)0x01);
    descriptorAS2.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigAS2(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorAS2);
    charAdditionalStatus2.addDescriptor(clientConfigAS2);
    charAdditionalStatus2.setValue(QByteArray(20, 0));

    // Sample Rate Characteristic (CE060034) - Read/Write
    QLowEnergyCharacteristicData charSampleRate;
    charSampleRate.setUuid(PM5_SAMPLE_RATE_UUID);
    charSampleRate.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Write);
    QByteArray sampleRateValue;
    sampleRateValue.append((char)0x01); // Default sample rate
    charSampleRate.setValue(sampleRateValue);

    // Stroke Data Characteristic (CE060035) - Notify
    QLowEnergyCharacteristicData charStrokeData;
    charStrokeData.setUuid(PM5_STROKE_DATA_UUID);
    charStrokeData.setProperties(QLowEnergyCharacteristic::Notify);
    QByteArray descriptorSD;
    descriptorSD.append((char)0x01);
    descriptorSD.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigSD(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorSD);
    charStrokeData.addDescriptor(clientConfigSD);
    charStrokeData.setValue(QByteArray(20, 0));

    // Additional Stroke Data Characteristic (CE060036) - Notify
    QLowEnergyCharacteristicData charAdditionalStrokeData;
    charAdditionalStrokeData.setUuid(PM5_ADDITIONAL_STROKE_DATA_UUID);
    charAdditionalStrokeData.setProperties(QLowEnergyCharacteristic::Notify);
    QByteArray descriptorASD;
    descriptorASD.append((char)0x01);
    descriptorASD.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigASD(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorASD);
    charAdditionalStrokeData.addDescriptor(clientConfigASD);
    charAdditionalStrokeData.setValue(QByteArray(20, 0));

    // Multiplexed Info Characteristic (CE060080) - Notify
    QLowEnergyCharacteristicData charMultiplexedInfo;
    charMultiplexedInfo.setUuid(PM5_MULTIPLEXED_INFO_UUID);
    charMultiplexedInfo.setProperties(QLowEnergyCharacteristic::Notify);
    QByteArray descriptorMI;
    descriptorMI.append((char)0x01);
    descriptorMI.append((char)0x00);
    const QLowEnergyDescriptorData clientConfigMI(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptorMI);
    charMultiplexedInfo.addDescriptor(clientConfigMI);
    charMultiplexedInfo.setValue(QByteArray(20, 0));

    // Add characteristics to rowing service
    serviceDataPM5Rowing.addCharacteristic(charGeneralStatus);
    serviceDataPM5Rowing.addCharacteristic(charAdditionalStatus);
    serviceDataPM5Rowing.addCharacteristic(charAdditionalStatus2);
    serviceDataPM5Rowing.addCharacteristic(charSampleRate);
    serviceDataPM5Rowing.addCharacteristic(charStrokeData);
    serviceDataPM5Rowing.addCharacteristic(charAdditionalStrokeData);
    serviceDataPM5Rowing.addCharacteristic(charMultiplexedInfo);

    qDebug() << "PM5 services setup complete";
}

QByteArray virtualrower::buildPM5GeneralStatus() {
    // PM5 General Status - 19 bytes
    // Bytes 0-2: Elapsed Time (UInt24LE, 0.01 sec)
    // Bytes 3-5: Distance (UInt24LE, 0.1 m)
    // Byte 6: Workout Type (0 = Just Row Free)
    // Byte 7: Interval Type (0 = None)
    // Byte 8: Workout State (1 = Working)
    // Byte 9: Rowing State (1 = Active)
    // Byte 10: Stroke State (1 = Driving, 3 = Recovery)
    // Bytes 11-13: Total Work Distance (UInt24LE, 1 m)
    // Bytes 14-16: Workout Duration (target distance in m or time in 0.01s)
    // Byte 17: Workout Duration Type (0 = time, 128 = distance)
    // Byte 18: Drag Factor

    QByteArray value(19, 0);

    // Calculate elapsed time in centiseconds (0.01 sec units)
    uint32_t elapsedCentiseconds = (uint32_t)(
        (Rower->movingTime().hour() * 3600 +
         Rower->movingTime().minute() * 60 +
         Rower->movingTime().second()) * 100 +
        Rower->movingTime().msec() / 10);

    // Elapsed time (24-bit LE)
    value[0] = (char)(elapsedCentiseconds & 0xFF);
    value[1] = (char)((elapsedCentiseconds >> 8) & 0xFF);
    value[2] = (char)((elapsedCentiseconds >> 16) & 0xFF);

    // Distance in 0.1m units (24-bit LE)
    uint32_t distanceDecimeters = (uint32_t)(Rower->odometer() * 10000.0); // odometer is in km, convert to 0.1m
    value[3] = (char)(distanceDecimeters & 0xFF);
    value[4] = (char)((distanceDecimeters >> 8) & 0xFF);
    value[5] = (char)((distanceDecimeters >> 16) & 0xFF);

    // Workout Type - 0 = Just Row Free
    value[6] = 0x00;

    // Interval Type - 0 = None
    value[7] = 0x00;

    // Workout State - 1 = Working (if moving), 0 = Waiting (if not)
    value[8] = (Rower->currentSpeed().value() > 0 || Rower->wattsMetricforUI() > 0) ? PM5_WORKOUT_WORKING : PM5_WORKOUT_WAITING;

    // Rowing State - 1 = Active (if rowing), 0 = Inactive
    value[9] = (Rower->currentSpeed().value() > 0 || Rower->wattsMetricforUI() > 0) ? PM5_ROWING_ACTIVE : PM5_ROWING_INACTIVE;

    // Stroke State - Alternate between drive and recovery based on stroke
    static uint8_t strokeState = PM5_STROKE_DRIVE;
    if (Rower->currentSpeed().value() > 0) {
        strokeState = (strokeState == PM5_STROKE_DRIVE) ? PM5_STROKE_RECOVERY : PM5_STROKE_DRIVE;
    } else {
        strokeState = PM5_STROKE_WAITING;
    }
    value[10] = strokeState;

    // Total Work Distance in meters (24-bit LE)
    uint32_t totalDistanceMeters = (uint32_t)(Rower->odometer() * 1000.0); // odometer in km -> m
    value[11] = (char)(totalDistanceMeters & 0xFF);
    value[12] = (char)((totalDistanceMeters >> 8) & 0xFF);
    value[13] = (char)((totalDistanceMeters >> 16) & 0xFF);

    // Workout Duration (target) - set to 0 for free row
    value[14] = 0x00;
    value[15] = 0x00;
    value[16] = 0x00;

    // Workout Duration Type - 0 = time based
    value[17] = 0x00;

    // Drag Factor (typical range 90-130 for rowers)
    value[18] = 110;

    return value;
}

QByteArray virtualrower::buildPM5AdditionalStatus() {
    // PM5 Additional Status - 19 bytes
    // Bytes 0-2: Elapsed Time (UInt24LE, 0.01 sec)
    // Bytes 3-4: Speed (UInt16LE, 0.001 m/sec)
    // Byte 5: Stroke Rate (strokes/min)
    // Byte 6: Heart Rate (bpm)
    // Bytes 7-8: Current Pace (UInt16LE, 0.01 sec/500m)
    // Bytes 9-10: Average Pace (UInt16LE, 0.01 sec/500m)
    // Bytes 11-12: Rest Distance
    // Bytes 13-15: Rest Time (UInt24LE, 0.01 sec)
    // Bytes 16-17: Average Power (watts)
    // Byte 18: Erg Machine Type (0 = Rower)

    QByteArray value(19, 0);

    // Calculate elapsed time in centiseconds
    uint32_t elapsedCentiseconds = (uint32_t)(
        (Rower->movingTime().hour() * 3600 +
         Rower->movingTime().minute() * 60 +
         Rower->movingTime().second()) * 100 +
        Rower->movingTime().msec() / 10);

    // Elapsed time (24-bit LE)
    value[0] = (char)(elapsedCentiseconds & 0xFF);
    value[1] = (char)((elapsedCentiseconds >> 8) & 0xFF);
    value[2] = (char)((elapsedCentiseconds >> 16) & 0xFF);

    // Speed in 0.001 m/s units (16-bit LE)
    // currentSpeed is in km/h, convert to m/s * 1000
    uint16_t speedMillimetersPerSec = (uint16_t)(Rower->currentSpeed().value() * 1000.0 / 3.6);
    value[3] = (char)(speedMillimetersPerSec & 0xFF);
    value[4] = (char)((speedMillimetersPerSec >> 8) & 0xFF);

    // Stroke Rate (strokes per minute), transformed only for the virtual output.
    value[5] = (uint8_t)qBound(0.0,
                               virtualrowercadence::transform(Rower->currentCadence().value(), virtualRowerCadenceGain,
                                                              virtualRowerCadenceOffset),
                               255.0);

    // Heart Rate
    value[6] = (uint8_t)Rower->currentHeart().value();

    // Current Pace in 0.01 sec/500m units (16-bit LE)
    uint16_t paceCentiseconds = 0;
    if (Rower->deviceType() == ROWING) {
        QTime pace = ((rower *)Rower)->currentPace();
        paceCentiseconds = (uint16_t)((pace.minute() * 60 + pace.second()) * 100 + pace.msec() / 10);
    } else if (Rower->currentSpeed().value() > 0) {
        // Calculate pace from speed: pace (s/500m) = 500 / speed (m/s)
        double speedMs = Rower->currentSpeed().value() / 3.6;
        if (speedMs > 0) {
            paceCentiseconds = (uint16_t)(500.0 / speedMs * 100.0);
        }
    }
    value[7] = (char)(paceCentiseconds & 0xFF);
    value[8] = (char)((paceCentiseconds >> 8) & 0xFF);

    // Average Pace (same as current for now)
    value[9] = value[7];
    value[10] = value[8];

    // Rest Distance - 0
    value[11] = 0x00;
    value[12] = 0x00;

    // Rest Time - 0
    value[13] = 0x00;
    value[14] = 0x00;
    value[15] = 0x00;

    // Average Power (16-bit LE)
    uint16_t avgPower = (uint16_t)Rower->wattsMetricforUI();
    value[16] = (char)(avgPower & 0xFF);
    value[17] = (char)((avgPower >> 8) & 0xFF);

    // Erg Machine Type - 0 = Rower
    value[18] = PM5_ERG_ROWER;

    return value;
}

QByteArray virtualrower::buildPM5AdditionalStatus2() {
    // PM5 Additional Status 2 - 20 bytes
    // Bytes 0-2: Elapsed Time (UInt24LE, 0.01 sec)
    // Byte 3: Interval Count
    // Bytes 4-5: Average Power (watts)
    // Bytes 6-7: Total Calories (kCal)
    // Bytes 8-9: Split Average Pace (0.01 sec/500m)
    // Bytes 10-11: Split Average Power (watts)
    // Bytes 12-13: Split Average Calories (kCal/hour)
    // Bytes 14-16: Last Split Time (UInt24LE, 0.01 sec)
    // Bytes 17-19: Last Split Distance (UInt24LE, meters)

    QByteArray value(20, 0);

    // Calculate elapsed time in centiseconds
    uint32_t elapsedCentiseconds = (uint32_t)(
        (Rower->movingTime().hour() * 3600 +
         Rower->movingTime().minute() * 60 +
         Rower->movingTime().second()) * 100 +
        Rower->movingTime().msec() / 10);

    // Elapsed time (24-bit LE)
    value[0] = (char)(elapsedCentiseconds & 0xFF);
    value[1] = (char)((elapsedCentiseconds >> 8) & 0xFF);
    value[2] = (char)((elapsedCentiseconds >> 16) & 0xFF);

    // Interval Count
    value[3] = 0x01;

    // Average Power (16-bit LE)
    uint16_t avgPower = (uint16_t)Rower->wattsMetricforUI();
    value[4] = (char)(avgPower & 0xFF);
    value[5] = (char)((avgPower >> 8) & 0xFF);

    // Total Calories (16-bit LE)
    uint16_t calories = (uint16_t)Rower->calories().value();
    value[6] = (char)(calories & 0xFF);
    value[7] = (char)((calories >> 8) & 0xFF);

    // Split Average Pace (16-bit LE) - same as current pace
    uint16_t paceCentiseconds = 0;
    if (Rower->deviceType() == ROWING) {
        QTime pace = ((rower *)Rower)->currentPace();
        paceCentiseconds = (uint16_t)((pace.minute() * 60 + pace.second()) * 100 + pace.msec() / 10);
    } else if (Rower->currentSpeed().value() > 0) {
        double speedMs = Rower->currentSpeed().value() / 3.6;
        if (speedMs > 0) {
            paceCentiseconds = (uint16_t)(500.0 / speedMs * 100.0);
        }
    }
    value[8] = (char)(paceCentiseconds & 0xFF);
    value[9] = (char)((paceCentiseconds >> 8) & 0xFF);

    // Split Average Power (16-bit LE)
    value[10] = value[4];
    value[11] = value[5];

    // Split Average Calories (kCal/hour) (16-bit LE)
    uint16_t calPerHour = 0;
    double totalSeconds = Rower->movingTime().hour() * 3600 + Rower->movingTime().minute() * 60 + Rower->movingTime().second();
    if (totalSeconds > 0) {
        calPerHour = (uint16_t)(calories * 3600.0 / totalSeconds);
    }
    value[12] = (char)(calPerHour & 0xFF);
    value[13] = (char)((calPerHour >> 8) & 0xFF);

    // Last Split Time - 0 (no splits)
    value[14] = 0x00;
    value[15] = 0x00;
    value[16] = 0x00;

    // Last Split Distance - 0 (no splits)
    value[17] = 0x00;
    value[18] = 0x00;
    value[19] = 0x00;

    return value;
}

QByteArray virtualrower::buildPM5StrokeData() {
    // PM5 Stroke Data - 20 bytes
    // Bytes 0-2: Elapsed Time (UInt24LE, 0.01 sec)
    // Bytes 3-5: Distance (UInt24LE, 0.1 m)
    // Byte 6: Drive Length (0.01 m)
    // Byte 7: Drive Time (0.01 sec)
    // Bytes 8-9: Stroke Recovery Time (UInt16LE, 0.01 sec)
    // Bytes 10-11: Stroke Distance (UInt16LE, 0.01 m)
    // Bytes 12-13: Peak Drive Force (UInt16LE, 0.1 lbs)
    // Bytes 14-15: Average Drive Force (UInt16LE, 0.1 lbs)
    // Bytes 16-17: Work Per Stroke (UInt16LE, Joules)
    // Bytes 18-19: Stroke Count (UInt16LE)

    QByteArray value(20, 0);

    // Calculate elapsed time in centiseconds (0.01 sec units)
    uint32_t elapsedCentiseconds = (uint32_t)(
        (Rower->movingTime().hour() * 3600 +
         Rower->movingTime().minute() * 60 +
         Rower->movingTime().second()) * 100 +
        Rower->movingTime().msec() / 10);

    // Elapsed time (24-bit LE)
    value[0] = (char)(elapsedCentiseconds & 0xFF);
    value[1] = (char)((elapsedCentiseconds >> 8) & 0xFF);
    value[2] = (char)((elapsedCentiseconds >> 16) & 0xFF);

    // Distance in 0.1m units (24-bit LE)
    uint32_t distanceDecimeters = (uint32_t)(Rower->odometer() * 10000.0); // odometer is in km, convert to 0.1m
    value[3] = (char)(distanceDecimeters & 0xFF);
    value[4] = (char)((distanceDecimeters >> 8) & 0xFF);
    value[5] = (char)((distanceDecimeters >> 16) & 0xFF);

    // Drive Length - typical 1.4m = 140 * 0.01m
    value[6] = 140;

    // Drive Time - typical 0.8 sec = 80 * 0.01s
    value[7] = 80;

    // Stroke Recovery Time in 0.01 sec units (16-bit LE)
    // Calculate from stroke rate: if 24 SPM, stroke time = 2.5s, recovery = 2.5 - 0.8 = 1.7s
    double strokeRate =
        virtualrowercadence::transform(Rower->currentCadence().value(), virtualRowerCadenceGain, virtualRowerCadenceOffset);
    uint16_t recoveryTime = 170; // Default 1.7 seconds
    if (strokeRate > 0) {
        double strokeTime = 60.0 / strokeRate; // seconds per stroke
        double driveTime = 0.8; // typical drive time
        recoveryTime = (uint16_t)((strokeTime - driveTime) * 100.0);
        if (recoveryTime < 50) recoveryTime = 50; // min 0.5s
    }
    value[8] = (char)(recoveryTime & 0xFF);
    value[9] = (char)((recoveryTime >> 8) & 0xFF);

    // Stroke Distance in 0.01m units (16-bit LE)
    // Typical stroke distance 8-12m, let's calculate from speed
    uint16_t strokeDistance = 1000; // Default 10m
    if (strokeRate > 0 && Rower->currentSpeed().value() > 0) {
        double speedMs = Rower->currentSpeed().value() / 3.6; // m/s
        double strokeTime = 60.0 / strokeRate;
        strokeDistance = (uint16_t)(speedMs * strokeTime * 100.0);
    }
    value[10] = (char)(strokeDistance & 0xFF);
    value[11] = (char)((strokeDistance >> 8) & 0xFF);

    // Peak Drive Force in 0.1 lbs - estimate from power
    // Approximate: Force = Power / velocity, convert to lbs
    uint16_t peakForce = 0;
    double power = Rower->wattsMetricforUI();
    if (power > 0 && Rower->currentSpeed().value() > 0) {
        double speedMs = Rower->currentSpeed().value() / 3.6;
        double forceN = power / speedMs;
        peakForce = (uint16_t)(forceN * 0.2248 * 10.0 * 1.5); // N to lbs, *10 for 0.1 lbs, *1.5 for peak
    }
    value[12] = (char)(peakForce & 0xFF);
    value[13] = (char)((peakForce >> 8) & 0xFF);

    // Average Drive Force in 0.1 lbs
    uint16_t avgForce = (uint16_t)(peakForce / 1.5);
    value[14] = (char)(avgForce & 0xFF);
    value[15] = (char)((avgForce >> 8) & 0xFF);

    // Work Per Stroke in Joules (16-bit LE)
    // Work = Power * time_per_stroke
    uint16_t workPerStroke = 0;
    if (strokeRate > 0 && power > 0) {
        double strokeTime = 60.0 / strokeRate;
        workPerStroke = (uint16_t)(power * strokeTime);
    }
    value[16] = (char)(workPerStroke & 0xFF);
    value[17] = (char)((workPerStroke >> 8) & 0xFF);

    // Stroke Count (16-bit LE)
    // Use the strokeCount variable or calculate from cadence and time
    static uint16_t pm5StrokeCount = 0;
    if (strokeRate > 0) {
        double totalSeconds = Rower->movingTime().hour() * 3600 +
                              Rower->movingTime().minute() * 60 +
                              Rower->movingTime().second() +
                              Rower->movingTime().msec() / 1000.0;
        pm5StrokeCount = (uint16_t)(strokeRate * totalSeconds / 60.0);
    }
    value[18] = (char)(pm5StrokeCount & 0xFF);
    value[19] = (char)((pm5StrokeCount >> 8) & 0xFF);

    return value;
}

QByteArray virtualrower::buildPM5AdditionalStrokeData() {
    // PM5 Additional Stroke Data - 17 bytes
    // Bytes 0-2: Elapsed Time (UInt24LE, 0.01 sec)
    // Bytes 3-4: Stroke Power (UInt16LE, watts)
    // Bytes 5-6: Stroke Calories (UInt16LE, calories)
    // Bytes 7-8: Stroke Count (UInt16LE)
    // Bytes 9-11: Projected Work Time (UInt24LE, 0.01 sec)
    // Bytes 12-14: Projected Work Distance (UInt24LE, meters)
    // Bytes 15-16: Work Per Stroke (UInt16LE, Joules)

    QByteArray value(17, 0);

    // Calculate elapsed time in centiseconds (0.01 sec units)
    uint32_t elapsedCentiseconds = (uint32_t)(
        (Rower->movingTime().hour() * 3600 +
         Rower->movingTime().minute() * 60 +
         Rower->movingTime().second()) * 100 +
        Rower->movingTime().msec() / 10);

    // Elapsed time (24-bit LE)
    value[0] = (char)(elapsedCentiseconds & 0xFF);
    value[1] = (char)((elapsedCentiseconds >> 8) & 0xFF);
    value[2] = (char)((elapsedCentiseconds >> 16) & 0xFF);

    // Stroke Power in watts (16-bit LE)
    uint16_t strokePower = (uint16_t)Rower->wattsMetricforUI();
    value[3] = (char)(strokePower & 0xFF);
    value[4] = (char)((strokePower >> 8) & 0xFF);

    // Stroke Calories (16-bit LE) - calories per stroke
    double strokeRate =
        virtualrowercadence::transform(Rower->currentCadence().value(), virtualRowerCadenceGain, virtualRowerCadenceOffset);
    uint16_t strokeCalories = 0;
    if (strokeRate > 0) {
        double totalCalories = Rower->calories().value();
        double totalSeconds = Rower->movingTime().hour() * 3600 +
                              Rower->movingTime().minute() * 60 +
                              Rower->movingTime().second();
        if (totalSeconds > 0) {
            double totalStrokes = strokeRate * totalSeconds / 60.0;
            if (totalStrokes > 0) {
                strokeCalories = (uint16_t)(totalCalories * 1000.0 / totalStrokes); // in 0.001 kCal
            }
        }
    }
    value[5] = (char)(strokeCalories & 0xFF);
    value[6] = (char)((strokeCalories >> 8) & 0xFF);

    // Stroke Count (16-bit LE)
    uint16_t pm5StrokeCount = 0;
    if (strokeRate > 0) {
        double totalSeconds = Rower->movingTime().hour() * 3600 +
                              Rower->movingTime().minute() * 60 +
                              Rower->movingTime().second() +
                              Rower->movingTime().msec() / 1000.0;
        pm5StrokeCount = (uint16_t)(strokeRate * totalSeconds / 60.0);
    }
    value[7] = (char)(pm5StrokeCount & 0xFF);
    value[8] = (char)((pm5StrokeCount >> 8) & 0xFF);

    // Projected Work Time - 0 (no target)
    value[9] = 0x00;
    value[10] = 0x00;
    value[11] = 0x00;

    // Projected Work Distance - 0 (no target)
    value[12] = 0x00;
    value[13] = 0x00;
    value[14] = 0x00;

    // Work Per Stroke in Joules (16-bit LE)
    uint16_t workPerStroke = 0;
    if (strokeRate > 0 && strokePower > 0) {
        double strokeTime = 60.0 / strokeRate;
        workPerStroke = (uint16_t)(strokePower * strokeTime);
    }
    value[15] = (char)(workPerStroke & 0xFF);
    value[16] = (char)((workPerStroke >> 8) & 0xFF);

    return value;
}
