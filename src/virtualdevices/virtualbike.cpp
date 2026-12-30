#include "virtualdevices/virtualbike.h"
#include "devices/bike.h"
#include "devices/echelonconnectsport/echelonconnectsport.h"
#include "devices/ftmsbike/ftmsbike.h"
#include <QThread>
#include <QDataStream>
#include <QtEndian>
#include <cstring>
#include <QMetaEnum>
#include <QSettings>
#include <QtMath>
#include <chrono>

#ifdef Q_OS_ANDROID
#include "androidactivityresultreceiver.h"
#include "keepawakehelper.h"
#include <QAndroidJniObject>
#include <QtAndroid>
#endif

using namespace std::chrono_literals;

// Elite steering GATT layout and handshake: see FortiusANT's public
// node/steering-service interoperability implementation (GPL-3.0).
namespace {
QBluetoothUuid steeringUuid(const QString &shortId) {
    return QBluetoothUuid(QStringLiteral("347b") + shortId + QStringLiteral("-7635-408b-8918-8ff3949ce592"));
}
QByteArray steeringFloat(float angle) {
    quint32 bits = 0;
    static_assert(sizeof(bits) == sizeof(angle), "Steering angle must be float32");
    std::memcpy(&bits, &angle, sizeof(bits));
    QByteArray result(4, 0);
    qToLittleEndian(bits, reinterpret_cast<uchar *>(result.data()));
    return result;
}
QByteArray steeringReply(const QByteArray &request) {
    if (request.size() >= 6 && request.startsWith(QByteArray::fromHex("0312"))) {
        const quint32 challenge = qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(request.constData() + 2));
        const unsigned int shift = challenge % 11u;
        const quint32 rotated = shift ? ((challenge << shift) | (challenge >> (32u - shift))) : challenge;
        const quint32 response = rotated ^ (challenge + quint32(0x16fa5717));
        QByteArray result = QByteArray::fromHex("031200000000");
        qToLittleEndian(response, reinterpret_cast<uchar *>(result.data() + 2));
        return result;
    }
    if (request.startsWith(QByteArray::fromHex("0313")))
        return QByteArray::fromHex("0313ff");
    return {};
}
}


virtualbike::virtualbike(bluetoothdevice *t, bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset,
                         double bikeResistanceGain, bool forceClassicMode, DirconManager *existingDirconManager) {
    Bike = t;
    this->forceClassicMode = forceClassicMode;

    this->noHeartService = noHeartService;
    this->bikeResistanceGain = bikeResistanceGain;
    this->bikeResistanceOffset = bikeResistanceOffset;

    QSettings settings;
    bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool bike_wheel_revs = settings.value(QZSettings::bike_wheel_revs, QZSettings::default_bike_wheel_revs).toBool();
    bool power = settings.value(QZSettings::bike_power_sensor, QZSettings::default_bike_power_sensor).toBool();
    bool battery = settings.value(QZSettings::battery_service, QZSettings::default_battery_service).toBool();
    bool service_changed = settings.value(QZSettings::service_changed, QZSettings::default_service_changed).toBool();
    bool heart_only =
        settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
    bool echelon = isEchelonVirtualEnabled();
    const bool useRealEchelonName = echelon && dynamic_cast<echelonconnectsport *>(Bike) &&
                                    !Bike->bluetoothDevice.name().isEmpty();
    const QString echelonAdvertisingName =
        useRealEchelonName ? Bike->bluetoothDevice.name() : QStringLiteral("ECHEX-5s-113399");
    bool ifit = settings.value(QZSettings::virtual_device_ifit, QZSettings::default_virtual_device_ifit).toBool();
    bool garmin_bluetooth_compatibility = settings.value(QZSettings::garmin_bluetooth_compatibility, QZSettings::default_garmin_bluetooth_compatibility).toBool();
    bool virtual_device_tacx = settings.value(QZSettings::virtual_device_tacx, QZSettings::default_virtual_device_tacx).toBool();

    if(virtual_device_tacx)
        power = true;

    bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();
    bool watt_bike_emulator = settings.value(QZSettings::watt_bike_emulator, QZSettings::default_watt_bike_emulator).toBool();
    steeringEnabled = Bike->deviceType() == BIKE && !heart_only && !echelon && !ifit &&
                      !virtual_device_tacx && !garmin_bluetooth_compatibility &&
                      settings.value(QZSettings::tile_steering_buttons_enabled, QZSettings::default_tile_steering_buttons_enabled).toBool();


    if (existingDirconManager) {
        attachDirconManager(existingDirconManager);
    } else if (settings.value(QZSettings::dircon_yes, QZSettings::default_dircon_yes).toBool()) {
        // Borrowed, not owned: the endpoint has process lifetime so that a client
        // holding a cached discovery record always finds someone listening.
        attachDirconManager(DirconManager::shared(Bike, bikeResistanceOffset, bikeResistanceGain));
    }
    if (!settings.value(QZSettings::virtual_device_bluetooth, QZSettings::default_virtual_device_bluetooth).toBool() ||
        noBluetoothAdapter())
        return;
    notif2AD2 = new CharacteristicNotifier2AD2(Bike, this);
    notif2AD9 = new CharacteristicNotifier2AD9(Bike, this);
    notif2A63 = new CharacteristicNotifier2A63(Bike, this);
    notif2A37 = new CharacteristicNotifier2A37(Bike, this);
    notif2A5B = new CharacteristicNotifier2A5B(Bike, this);
    notif0002 = new CharacteristicNotifier0002(Bike, this);
    notif0004 = new CharacteristicNotifier0004(Bike, this);
    writeP2AD9 = new CharacteristicWriteProcessor2AD9(bikeResistanceGain, bikeResistanceOffset, Bike, notif2AD9, this);
    writeP0003 = new CharacteristicWriteProcessor0003(bikeResistanceGain, bikeResistanceOffset, Bike, notif0002, notif0004, this);
    connect(writeP2AD9, SIGNAL(changeInclination(double, double)), this, SIGNAL(changeInclination(double, double)));
    Q_UNUSED(noWriteResistance)

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    if ((ios_peloton_workaround && !cadence && !echelon && !ifit && !heart_only && !virtual_device_tacx) || garmin_bluetooth_compatibility || virtual_device_tacx) {

        qDebug() << "ios_zwift_workaround activated!";
        h = new lockscreen();
        h->virtualbike_zwift_ios(
                                 settings.value(QZSettings::bike_heartrate_service, QZSettings::default_bike_heartrate_service).toBool(), garmin_bluetooth_compatibility, zwift_play_emulator, watt_bike_emulator, virtual_device_tacx, steeringEnabled);
        // the same order and names as in virtualbike_zwift.swift
        m_protocol = garmin_bluetooth_compatibility ? QStringLiteral("Cycling Power")
                     : virtual_device_tacx          ? QStringLiteral("Tacx")
                                                    : QStringLiteral("FTMS");
        m_advertisedName = virtual_device_tacx && !garmin_bluetooth_compatibility ? QStringLiteral("Tacx Neo 17867")
                                                                                 : QStringLiteral("QZ");
        m_heartRoute.inData = m_heartRoute.service = !garmin_bluetooth_compatibility;
        m_heartRoute.advertised =
            !virtual_device_tacx &&
            !settings.value(QZSettings::bike_heartrate_service, QZSettings::default_bike_heartrate_service).toBool();
        if (garmin_bluetooth_compatibility)
            m_garminUse = CurrentSetup::GarminPowerMeter;
    } else

#endif
#endif
    {
        //! [Advertising Data]
        advertisingData.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
        advertisingData.setIncludePowerLevel(true);

        if(virtual_device_tacx) {
          advertisingData.setLocalName(QStringLiteral("QZ SMART TRAINER"));
        } else if (!echelon && !ifit) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        advertisingData.setLocalName(QStringLiteral("QZPI"));
#else            
        advertisingData.setLocalName(QStringLiteral("QZ"));
#endif
        } else if (ifit) {
            advertisingData.setLocalName(QStringLiteral("I_EB"));
        } else {
            advertisingData.setLocalName(echelonAdvertisingName);
        }
        QList<QBluetoothUuid> services;

        if (!echelon && !ifit) {
            if (!heart_only) {
                if (virtual_device_tacx) {
                    services << (QBluetoothUuid::ServiceClassUuid::CyclingPower);
                    services << (QBluetoothUuid::ServiceClassUuid::CyclingSpeedAndCadence);
                    services << ((QBluetoothUuid::ServiceClassUuid)0x1826);
                    services << (QBluetoothUuid(QStringLiteral("6e40fec1-b5a3-f393-e0a9-e50e24dcca9e")));

                    serviceDataFIT.setType(QLowEnergyServiceData::ServiceTypePrimary);

                    QLowEnergyCharacteristicData charDataFIT;
                    charDataFIT.setUuid(
                        (QBluetoothUuid::CharacteristicType)0x2ACC); // FitnessMachineFeatureCharacteristicUuid
                    QByteArray valueFIT;
                    valueFIT.append((char)0x83); // average speed, cadence and resistance level supported
                    valueFIT.append((char)0x14); // heart rate and elapsed time
                    valueFIT.append((char)0x00);
                    valueFIT.append((char)0x00);
                    valueFIT.append((char)0x0C); // resistance and power target supported
                    valueFIT.append((char)0xE0); // indoor simulation, wheel and spin down supported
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
                    charDataFIT3.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate |
                                               QLowEnergyCharacteristic::Notify);
                    QByteArray descriptor9;
                    descriptor9.append((char)0x03);
                    descriptor9.append((char)0x00);
                    const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                  descriptor9);
                    charDataFIT3.addDescriptor(cpClientConfig);

                    QLowEnergyCharacteristicData charDataFIT4;
                    charDataFIT4.setUuid((QBluetoothUuid::CharacteristicType)0x2AD2); // indoor bike
                    charDataFIT4.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                 descriptor);
                    charDataFIT4.addDescriptor(clientConfig4);

                    QLowEnergyCharacteristicData charDataFIT5;
                    charDataFIT5.setUuid((QBluetoothUuid::CharacteristicType)0x2ADA); // Fitness Machine status
                    charDataFIT5.setProperties(QLowEnergyCharacteristic::Notify);
                    QByteArray descriptor5;
                    descriptor5.append((char)0x01);
                    descriptor5.append((char)0x00);
                    const QLowEnergyDescriptorData clientConfig5(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                 descriptor5);
                    charDataFIT5.addDescriptor(clientConfig5);

                    QLowEnergyCharacteristicData charDataFIT6;
                    charDataFIT6.setUuid((QBluetoothUuid::CharacteristicType)0x2AD3);
                    charDataFIT6.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray valueFIT6;
                    valueFIT6.append((char)0x00);
                    valueFIT6.append((char)0x01);
                    charDataFIT6.setValue(valueFIT6);

                    serviceDataFIT.setUuid((QBluetoothUuid::ServiceClassUuid)0x1826); // FitnessMachineServiceUuid
                    serviceDataFIT.addCharacteristic(charDataFIT);
                    serviceDataFIT.addCharacteristic(charDataFIT2);
                    serviceDataFIT.addCharacteristic(charDataFIT3);
                    serviceDataFIT.addCharacteristic(charDataFIT4);
                    serviceDataFIT.addCharacteristic(charDataFIT5);
                    serviceDataFIT.addCharacteristic(charDataFIT6);

                    QLowEnergyCharacteristicData charData;
                    charData.setUuid(QBluetoothUuid::CharacteristicType::CyclingPowerFeature);
                    charData.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray value;
                    value.append((char)0x08); // crank supported
                    value.append((char)0x00);
                    value.append((char)0x00);
                    value.append((char)0x00);
                    charData.setValue(value);

                    QLowEnergyCharacteristicData charData2;
                    charData2.setUuid(QBluetoothUuid::CharacteristicType::SensorLocation);
                    charData2.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray valueLocation;
                    valueLocation.append((char)13); // rear hub
                    charData2.setValue(valueLocation);

                    QLowEnergyCharacteristicData charData3;
                    charData3.setUuid(QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement);
                    charData3.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                    charData3.addDescriptor(clientConfig4);

                    serviceData.setType(QLowEnergyServiceData::ServiceTypePrimary);
                    serviceData.setUuid(QBluetoothUuid::ServiceClassUuid::CyclingPower);
                    serviceData.addCharacteristic(charData);
                    serviceData.addCharacteristic(charData3);
                    serviceData.addCharacteristic(charData2);

                    QLowEnergyCharacteristicData charDataCSC;
                    charDataCSC.setUuid(QBluetoothUuid::CharacteristicType::CSCFeature);
                    charDataCSC.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray valueCSC;
                    valueCSC.append((char)0x03); // crank and wheel supported
                    valueCSC.append((char)0x00);
                    charDataCSC.setValue(valueCSC);

                    QLowEnergyCharacteristicData charDataCSC2;
                    charDataCSC2.setUuid(QBluetoothUuid::CharacteristicType::SensorLocation);
                    charDataCSC2.setProperties(QLowEnergyCharacteristic::Read);
                    charDataCSC2.setValue(valueLocation);

                    QLowEnergyCharacteristicData charDataCSC3;
                    charDataCSC3.setUuid(QBluetoothUuid::CharacteristicType::CSCMeasurement);
                    charDataCSC3.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Notify);
                    charDataCSC3.addDescriptor(clientConfig4);

                    serviceDataCSC.setType(QLowEnergyServiceData::ServiceTypePrimary);
                    serviceDataCSC.setUuid(QBluetoothUuid::ServiceClassUuid::CyclingSpeedAndCadence);
                    serviceDataCSC.addCharacteristic(charDataCSC);
                    serviceDataCSC.addCharacteristic(charDataCSC3);
                    serviceDataCSC.addCharacteristic(charDataCSC2);

                    QLowEnergyCharacteristicData tacxReadChar;
                    tacxReadChar.setUuid(QBluetoothUuid(QStringLiteral("6e40fec2-b5a3-f393-e0a9-e50e24dcca9e")));
                    tacxReadChar.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                    tacxReadChar.addDescriptor(clientConfig4);

                    QLowEnergyCharacteristicData tacxWriteChar;
                    tacxWriteChar.setUuid(QBluetoothUuid(QStringLiteral("6e40fec3-b5a3-f393-e0a9-e50e24dcca9e")));
                    tacxWriteChar.setProperties(QLowEnergyCharacteristic::Write |
                                                QLowEnergyCharacteristic::WriteNoResponse);

                    serviceDataTacxCustom.setType(QLowEnergyServiceData::ServiceTypePrimary);
                    serviceDataTacxCustom.setUuid(QBluetoothUuid(QStringLiteral("6e40fec1-b5a3-f393-e0a9-e50e24dcca9e")));
                    serviceDataTacxCustom.addCharacteristic(tacxReadChar);
                    serviceDataTacxCustom.addCharacteristic(tacxWriteChar);
                } else if (!cadence && !power) {
                    services << ((QBluetoothUuid::ServiceClassUuid)0x1826);
                } // FitnessMachineServiceUuid
                else if (power) {
                    services << (QBluetoothUuid::ServiceClassUuid::CyclingPower);

                    if(virtual_device_tacx) {
                        services << (QBluetoothUuid::ServiceClassUuid::CyclingSpeedAndCadence);
                        services << (QBluetoothUuid(QStringLiteral("6e40fec1-b5a3-f393-e0a9-e50e24dcca9e")));
                    }
                } else {
                    services << (QBluetoothUuid::ServiceClassUuid::CyclingSpeedAndCadence);
                }
            }
            if (!this->noHeartService || heart_only) {
                services << QBluetoothUuid::HeartRate;
            }
        } else if (ifit) {
            services << (QBluetoothUuid(QStringLiteral("00001533-1412-efde-1523-785feabcd123")));

            this->noHeartService = true;
            if (!this->noHeartService) {
                services << QBluetoothUuid::HeartRate;
            }
        } else {
            services << (QBluetoothUuid(QStringLiteral("0bf669f0-45f2-11e7-9598-0800200c9a66")));

            if (!this->noHeartService) {
                services << QBluetoothUuid::HeartRate;
            }
        }

        advertisingData.setServices(services);
        if (steeringEnabled) {
            // Keep the existing trainer advertisement intact. Put the 128-bit
            // steering service in the scan response to stay within the BLE payload limit.
            steeringScanResponse.setServices({steeringUuid(QStringLiteral("0001"))});
            steeringScanResponse.setLocalName(advertisingData.localName());
            serviceDataSteering.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataSteering.setUuid(steeringUuid(QStringLiteral("0001")));
            auto addSteeringChar = [this](const QString &id, QLowEnergyCharacteristic::PropertyTypes properties,
                                          const QByteArray &value) {
                QLowEnergyCharacteristicData characteristic;
                characteristic.setUuid(steeringUuid(id));
                characteristic.setProperties(properties);
                characteristic.setValue(value);
                if (properties.testFlag(QLowEnergyCharacteristic::Notify) || properties.testFlag(QLowEnergyCharacteristic::Indicate))
                    characteristic.addDescriptor(QLowEnergyDescriptorData(QBluetoothUuid::ClientCharacteristicConfiguration, QByteArray(2, 0)));
                serviceDataSteering.addCharacteristic(characteristic);
            };
            addSteeringChar(QStringLiteral("0012"), QLowEnergyCharacteristic::Write, QByteArray(2, 0));
            addSteeringChar(QStringLiteral("0013"), QLowEnergyCharacteristic::Read, QByteArray(1, char(0xff)));
            addSteeringChar(QStringLiteral("0014"), QLowEnergyCharacteristic::Notify, QByteArray(1, 0));
            addSteeringChar(QStringLiteral("0019"), QLowEnergyCharacteristic::Read, QByteArray(1, char(0xff)));
            addSteeringChar(QStringLiteral("0030"), QLowEnergyCharacteristic::Notify, steeringFloat(0));
            addSteeringChar(QStringLiteral("0031"), QLowEnergyCharacteristic::Write, QByteArray(1, 0));
            addSteeringChar(QStringLiteral("0032"), QLowEnergyCharacteristic::Indicate, QByteArray(1, 0));
        }

        //! [Advertising Data]

        if(virtual_device_tacx) {
            // Add Device Information Service
            QLowEnergyCharacteristicData manufacturerNameChar;
            manufacturerNameChar.setUuid(QBluetoothUuid::CharacteristicType::ManufacturerNameString);
            manufacturerNameChar.setProperties(QLowEnergyCharacteristic::Read);
            manufacturerNameChar.setValue(QByteArray("QZ"));
        
            QLowEnergyCharacteristicData modelNumberChar;
            modelNumberChar.setUuid(QBluetoothUuid::CharacteristicType::ModelNumberString);
            modelNumberChar.setProperties(QLowEnergyCharacteristic::Read);
            modelNumberChar.setValue(QByteArray("Smart Trainer"));
        
            QLowEnergyCharacteristicData serialNumberChar;
            serialNumberChar.setUuid(QBluetoothUuid::CharacteristicType::SerialNumberString);
            serialNumberChar.setProperties(QLowEnergyCharacteristic::Read);
            serialNumberChar.setValue(QByteArray("QZ-0001"));
        
            QLowEnergyCharacteristicData hardwareRevChar;
            hardwareRevChar.setUuid(QBluetoothUuid::CharacteristicType::HardwareRevisionString);
            hardwareRevChar.setProperties(QLowEnergyCharacteristic::Read);
            hardwareRevChar.setValue(QByteArray("1"));
        
            QLowEnergyCharacteristicData firmwareRevChar;
            firmwareRevChar.setUuid(QBluetoothUuid::CharacteristicType::FirmwareRevisionString);
            firmwareRevChar.setProperties(QLowEnergyCharacteristic::Read);
            firmwareRevChar.setValue(QByteArray("5.0.0"));
        
            // Create Device Information Service        
            serviceDataDIS.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataDIS.setUuid(QBluetoothUuid::DeviceInformation);
            serviceDataDIS.addCharacteristic(manufacturerNameChar);
            serviceDataDIS.addCharacteristic(modelNumberChar);
            serviceDataDIS.addCharacteristic(serialNumberChar);
            serviceDataDIS.addCharacteristic(hardwareRevChar);
            serviceDataDIS.addCharacteristic(firmwareRevChar);
        }
      
        if (!echelon && !ifit) {
            if (!heart_only) {
                if (virtual_device_tacx) {
                    // Tacx mode exposes FTMS plus Tacx-specific power/CSC/custom services.
                } else if (!cadence && !power) {

                    serviceDataFIT.setType(QLowEnergyServiceData::ServiceTypePrimary);
                    QLowEnergyCharacteristicData charDataFIT;
                    charDataFIT.setUuid(
                        (QBluetoothUuid::CharacteristicType)0x2ACC); // FitnessMachineFeatureCharacteristicUuid
                    QByteArray valueFIT;
                    valueFIT.append((char)0x83); // average speed, cadence and resistance level supported
                    valueFIT.append((char)0x14); // heart rate and elapsed time
                    valueFIT.append((char)0x00);
                    valueFIT.append((char)0x00);
                    valueFIT.append((char)0x0C); // resistance and power target supported
                    valueFIT.append((char)0xE0); // indoor simulation, wheel and spin down supported
                    valueFIT.append((char)0x00);
                    valueFIT.append((char)0x00);
                    charDataFIT.setValue(valueFIT);
                    charDataFIT.setProperties(QLowEnergyCharacteristic::Read);

                    QLowEnergyCharacteristicData charDataFIT2;
                    charDataFIT2.setUuid(
                        (QBluetoothUuid::
                             CharacteristicType)0x2AD6); // supported_resistance_level_rangeCharacteristicUuid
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
                    charDataFIT3.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate |
                                               QLowEnergyCharacteristic::Notify);
                    QByteArray descriptor9;
                    descriptor9.append((char)0x03);
                    descriptor9.append((char)0x00);
                    const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                  descriptor9);
                    charDataFIT3.addDescriptor(cpClientConfig);

                    QLowEnergyCharacteristicData charDataFIT4;
                    charDataFIT4.setUuid((QBluetoothUuid::CharacteristicType)0x2AD2); // indoor bike
                    charDataFIT4.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                 descriptor);
                    charDataFIT4.addDescriptor(clientConfig4);

                    QLowEnergyCharacteristicData charDataFIT5;
                    charDataFIT5.setUuid((QBluetoothUuid::CharacteristicType)0x2ADA); // Fitness Machine status
                    charDataFIT5.setProperties(QLowEnergyCharacteristic::Notify);
                    QByteArray descriptor5;
                    descriptor5.append((char)0x01);
                    descriptor5.append((char)0x00);
                    const QLowEnergyDescriptorData clientConfig5(QBluetoothUuid::ClientCharacteristicConfiguration,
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
                    const QLowEnergyDescriptorData clientConfig6(QBluetoothUuid::ClientCharacteristicConfiguration,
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

                    if(zwift_play_emulator) {
                        QLowEnergyCharacteristicData charData;
                        charData.setUuid(QBluetoothUuid(QStringLiteral("00000003-19ca-4651-86e5-fa29dcdd09d1")));
                        charData.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);

                        QLowEnergyCharacteristicData charData2;
                        charData2.setUuid(QBluetoothUuid(QStringLiteral("00000002-19ca-4651-86e5-fa29dcdd09d1")));
                        charData2.setProperties(QLowEnergyCharacteristic::Notify);
                        const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::ClientCharacteristicConfiguration, descriptor);
                        charData2.addDescriptor(clientConfig2);

                        QLowEnergyCharacteristicData charData3;
                        charData3.setUuid(QBluetoothUuid(QStringLiteral("00000004-19ca-4651-86e5-fa29dcdd09d1")));
                        charData3.setProperties(QLowEnergyCharacteristic::Indicate);
                        QByteArray descriptorIndicate;
                        descriptorIndicate.append((char)0x02);
                        descriptorIndicate.append((char)0x00);
                        const QLowEnergyDescriptorData clientConfig3(QBluetoothUuid::ClientCharacteristicConfiguration, descriptorIndicate);
                        charData3.addDescriptor(clientConfig3);

                        serviceDataZwiftPlayBike.setType(QLowEnergyServiceData::ServiceTypePrimary);
                        serviceDataZwiftPlayBike.setUuid(QBluetoothUuid(QStringLiteral("00000001-19ca-4651-86e5-fa29dcdd09d1")));
                        serviceDataZwiftPlayBike.addCharacteristic(charData);
                        serviceDataZwiftPlayBike.addCharacteristic(charData2);
                        serviceDataZwiftPlayBike.addCharacteristic(charData3);
                    } else if(watt_bike_emulator) {
                        QLowEnergyCharacteristicData charData;
                        charData.setUuid(QBluetoothUuid(QStringLiteral("b4cc1225-bc02-4cae-adb9-1217ad2860d1")));
                        charData.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);

                        QLowEnergyCharacteristicData charData2;
                        charData2.setUuid(QBluetoothUuid(QStringLiteral("b4cc1224-bc02-4cae-adb9-1217ad2860d1")));
                        charData2.setProperties(QLowEnergyCharacteristic::Notify);
                        const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::ClientCharacteristicConfiguration, descriptor);

                        charData2.addDescriptor(clientConfig2);

                        serviceDataWattAtomBike.setType(QLowEnergyServiceData::ServiceTypePrimary);
                        serviceDataWattAtomBike.setUuid(QBluetoothUuid(QStringLiteral("b4cc1223-bc02-4cae-adb9-1217ad2860d1")));
                        serviceDataWattAtomBike.addCharacteristic(charData);
                        serviceDataWattAtomBike.addCharacteristic(charData2);                                           
                    }
                } else if (power) {

                    QLowEnergyCharacteristicData charData;
                    charData.setUuid(QBluetoothUuid::CharacteristicType::CyclingPowerFeature);
                    charData.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray value;
                    // crank supported; for a Garmin watch also wheel, which CharacteristicNotifier2A63 always sends
                    value.append((char)(garminPowerMeter() ? 0x0C : 0x08));
                    value.append((char)0x00);
                    value.append((char)0x00);
                    value.append((char)0x00);
                    charData.setValue(value);

                    QLowEnergyCharacteristicData charData2;
                    charData2.setUuid(QBluetoothUuid::CharacteristicType::SensorLocation);
                    charData2.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray valueLocaltion;
                    valueLocaltion.append((char)13); // rear hub
                    charData2.setValue(valueLocaltion);
                    /*const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                        QByteArray(2, 0));
            charData2.addDescriptor(clientConfig2);*/

                    QLowEnergyCharacteristicData charData3;
                    charData3.setUuid(QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement);
                    charData3.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                 descriptor);
                    charData3.addDescriptor(clientConfig4);

                    serviceData.setType(QLowEnergyServiceData::ServiceTypePrimary);
                    serviceData.setUuid(QBluetoothUuid::ServiceClassUuid::CyclingPower);
                    serviceData.addCharacteristic(charData);
                    serviceData.addCharacteristic(charData3);
                    serviceData.addCharacteristic(charData2);
                } else {

                    QLowEnergyCharacteristicData charData;
                    charData.setUuid(QBluetoothUuid::CharacteristicType::CSCFeature);
                    charData.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray value;
                    if (!bike_wheel_revs) {
                        value.append((char)0x02); // crank supported
                    } else {
                        value.append((char)0x03); // crank and wheel supported
                    }
                    value.append((char)0x00);
                    charData.setValue(value);

                    QLowEnergyCharacteristicData charData2;
                    charData2.setUuid(QBluetoothUuid::CharacteristicType::SensorLocation);
                    charData2.setProperties(QLowEnergyCharacteristic::Read);
                    QByteArray valueLocaltion;
                    valueLocaltion.append((char)13); // rear hub
                    charData2.setValue(valueLocaltion);
                    /*const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                        QByteArray(2, 0));
            charData2.addDescriptor(clientConfig2);*/

                    QLowEnergyCharacteristicData charData3;
                    charData3.setUuid(QBluetoothUuid::CharacteristicType::CSCMeasurement);
                    charData3.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Notify);
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                 descriptor);
                    charData3.addDescriptor(clientConfig4);

                    QLowEnergyCharacteristicData charData4;
                    charData4.setUuid(QBluetoothUuid::CharacteristicType::SCControlPoint);
                    charData4.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
                    const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                                  QByteArray(2, 0));
                    charData4.addDescriptor(cpClientConfig);

                    serviceData.setType(QLowEnergyServiceData::ServiceTypePrimary);
                    serviceData.setUuid(QBluetoothUuid::ServiceClassUuid::CyclingSpeedAndCadence);
                    serviceData.addCharacteristic(charData);
                    serviceData.addCharacteristic(charData3);
                    serviceData.addCharacteristic(charData2);
                    serviceData.addCharacteristic(charData4);
                }
            }
        } else if (ifit) {
            QLowEnergyCharacteristicData charData;
            charData.setUuid(QBluetoothUuid(QStringLiteral("00001534-1412-efde-1523-785feabcd123")));
            charData.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);

            QLowEnergyCharacteristicData charData2;
            charData2.setUuid(QBluetoothUuid(QStringLiteral("00001535-1412-efde-1523-785feabcd123")));
            charData2.setProperties(QLowEnergyCharacteristic::Notify);
            QByteArray descriptor;
            descriptor.append((char)0x01);
            descriptor.append((char)0x00);
            const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::ClientCharacteristicConfiguration, descriptor);

            charData2.addDescriptor(clientConfig2);

            serviceData.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceData.setUuid(QBluetoothUuid(QStringLiteral("00001533-1412-efde-1523-785feabcd123")));
            serviceData.addCharacteristic(charData);
            serviceData.addCharacteristic(charData2);
        } else {

            serviceEchelon.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceEchelon.setUuid((QBluetoothUuid(QStringLiteral("0bf669f0-45f2-11e7-9598-0800200c9a66"))));

            QLowEnergyCharacteristicData charData;
            charData.setUuid(QBluetoothUuid(QStringLiteral("0bf669f2-45f2-11e7-9598-0800200c9a66")));
            charData.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse);

            QLowEnergyCharacteristicData charData2;
            charData2.setUuid(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
            charData2.setProperties(QLowEnergyCharacteristic::Notify);
            QByteArray descriptor;
            descriptor.append((char)0x01);
            descriptor.append((char)0x00);
            const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::ClientCharacteristicConfiguration, descriptor);

            charData2.addDescriptor(clientConfig2);

            QLowEnergyCharacteristicData charData3;
            charData3.setUuid(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
            charData3.setProperties(QLowEnergyCharacteristic::Notify);
            QByteArray descriptor3;
            descriptor3.append((char)0x01);
            descriptor3.append((char)0x00);
            const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                         descriptor3);
            charData3.addDescriptor(clientConfig4);

            serviceData.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceData.setUuid(QBluetoothUuid(QStringLiteral("0bf669f1-45f2-11e7-9598-0800200c9a66")));
            serviceData.addCharacteristic(charData);
            serviceData.addCharacteristic(charData3);
            serviceData.addCharacteristic(charData2);
        }

        if (battery) {

            QLowEnergyCharacteristicData charDataBattery;
            charDataBattery.setUuid(QBluetoothUuid::BatteryLevel);
            charDataBattery.setValue(QByteArray(2, 0));
            charDataBattery.setProperties(QLowEnergyCharacteristic::Notify);
            const QLowEnergyDescriptorData clientConfigBattery(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                               QByteArray(2, 0));
            charDataBattery.addDescriptor(clientConfigBattery);

            serviceDataBattery.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataBattery.setUuid(QBluetoothUuid::BatteryService);
            serviceDataBattery.addCharacteristic(charDataBattery);
        }

        if (!this->noHeartService || heart_only) {

            QLowEnergyCharacteristicData charDataHR;
            charDataHR.setUuid(QBluetoothUuid::HeartRateMeasurement);
            charDataHR.setValue(QByteArray(2, 0));
            charDataHR.setProperties(QLowEnergyCharacteristic::Notify);
            const QLowEnergyDescriptorData clientConfigHR(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                          QByteArray(2, 0));
            charDataHR.addDescriptor(clientConfigHR);

            serviceDataHR.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataHR.setUuid(QBluetoothUuid::HeartRate);
            serviceDataHR.addCharacteristic(charDataHR);
        }

        if (service_changed) {

            QLowEnergyCharacteristicData charData;
            charData.setUuid(QBluetoothUuid::CharacteristicType::ServiceChanged);
            charData.setProperties(QLowEnergyCharacteristic::Indicate);
            const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::ClientCharacteristicConfiguration,
                                                          QByteArray(2, 0));
            charData.addDescriptor(cpClientConfig);

            serviceDataChanged.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataChanged.setUuid(QBluetoothUuid::ServiceClassUuid::GenericAttribute);
            serviceDataChanged.addCharacteristic(charData);
        }

        if (ifit)
            m_protocol = QStringLiteral("iFit");
        else if (echelon)
            m_protocol = QStringLiteral("Echelon");
        else if (heart_only)
            m_protocol = QStringLiteral("Heart Rate");
        else if (virtual_device_tacx)
            m_protocol = QStringLiteral("Tacx");
        else if (power)
            m_protocol = QStringLiteral("Cycling Power");
        else if (cadence)
            m_protocol = QStringLiteral("Speed and Cadence");
        else
            m_protocol = QStringLiteral("FTMS");
        m_advertisedName = nameOnAir(advertisingData.localName());
        // the Tacx and FTMS modes send CharacteristicNotifier2AD2, Echelon has the heart rate in echelonWriteStatus()
        m_heartRoute.inData = !ifit && (echelon || (!heart_only && (virtual_device_tacx || (!power && !cadence)) &&
                                                    ftmsDataSent(Bike->deviceType())));
        m_heartRoute.service = !this->noHeartService || heart_only;
#ifdef Q_OS_ANDROID
        // these modes are advertised by BleAdvertiser.java, without the heart rate service
        m_heartRoute.advertised = !virtual_device_tacx && !echelon && !garminPowerMeter();
#endif
        if (garmin_bluetooth_compatibility) {
            m_garminUse = garminPowerMeter() ? CurrentSetup::GarminPowerMeter : CurrentSetup::GarminNotUsed;
#ifdef Q_OS_ANDROID
            if (Bike->deviceType() == BIKE && !power && !echelon && !ifit && !heart_only)
                m_garminUse = CurrentSetup::GarminNeedsPowerSensor;
#endif
        }
#ifdef Q_OS_ANDROID
        // BleAdvertiser.java renames the phone for Echelon
        if (echelon && !virtual_device_tacx)
            m_advertisedName = echelonAdvertisingName;
#endif

        initializePeripheral();
    }

    //! [Provide Heartbeat]
    QObject::connect(&bikeTimer, &QTimer::timeout, this, &virtualbike::bikeProvider);
    if (virtual_device_tacx)
        bikeTimer.start(250ms);
    else if (settings.value(QZSettings::race_mode, QZSettings::default_race_mode).toBool() || zwift_play_emulator)
        bikeTimer.start(50ms);
    else
        bikeTimer.start(1s);

    //! [Provide Heartbeat]

}

// Build the same GATT layout and callbacks on startup and after a BLE disconnect.
void virtualbike::initializePeripheral() {
    QSettings settings;
    const bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool power = settings.value(QZSettings::bike_power_sensor, QZSettings::default_bike_power_sensor).toBool();
    const bool battery = settings.value(QZSettings::battery_service, QZSettings::default_battery_service).toBool();
    const bool service_changed = settings.value(QZSettings::service_changed, QZSettings::default_service_changed).toBool();
    const bool heart_only = settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
    const bool echelon = isEchelonVirtualEnabled();
    const bool ifit = settings.value(QZSettings::virtual_device_ifit, QZSettings::default_virtual_device_ifit).toBool();
    const bool virtual_device_tacx = settings.value(QZSettings::virtual_device_tacx, QZSettings::default_virtual_device_tacx).toBool();
    if (virtual_device_tacx)
        power = true;
    const bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();
    const bool watt_bike_emulator = settings.value(QZSettings::watt_bike_emulator, QZSettings::default_watt_bike_emulator).toBool();
    const QString echelonAdvertisingName = echelon && dynamic_cast<echelonconnectsport *>(Bike) &&
            !Bike->bluetoothDevice.name().isEmpty() ? Bike->bluetoothDevice.name() : QStringLiteral("ECHEX-5s-113399");
    leController = QLowEnergyController::createPeripheral();
#ifdef Q_OS_ANDROID
    const jlong adapterStatus = QAndroidJniObject::callStaticMethod<jlong>(
        "org/cagnulen/qdomyoszwift/CustomQtActivity", "bluetoothRecoveryStatus", "()J");
    if (adapterStatus >= 0)
        peripheralAdapterGeneration = quint32(quint64(adapterStatus) >> 32);
#endif
    Q_ASSERT(leController);
    QObject::connect(leController, &QLowEnergyController::disconnected, this, &virtualbike::reconnect);
    QObject::connect(leController, &QLowEnergyController::disconnected, this, &virtualbike::appClientDisconnected);
    QObject::connect(
        leController,
        static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error), this,
        &virtualbike::error);

    if (steeringEnabled)
        addSteeringService();
    if (service_changed)
        serviceChanged = leController->addService(serviceDataChanged);

    if (!echelon && !ifit) {
        if (!heart_only) {
            if (virtual_device_tacx) {
                serviceFIT = leController->addService(serviceDataFIT);
                QThread::msleep(100); // give time to Android to add the service async.ly
                service = leController->addService(serviceData);
                QThread::msleep(100); // give time to Android to add the service async.ly
                serviceCSC = leController->addService(serviceDataCSC);
                QThread::msleep(100); // give time to Android to add the service async.ly
                serviceTacxCustom = leController->addService(serviceDataTacxCustom);
            } else if (!cadence && !power) {

                serviceFIT = leController->addService(serviceDataFIT);

                if(zwift_play_emulator) {
                    QThread::msleep(100); // give time to Android to add the service async.ly
                    serviceZwiftPlayBike = leController->addService(serviceDataZwiftPlayBike);
                } else if(watt_bike_emulator) {
                    QThread::msleep(100); // give time to Android to add the service async.ly
                    serviceWattAtomBike = leController->addService(serviceDataWattAtomBike);
                }
            } else {
                service = leController->addService(serviceData);
            }
        }
    } else if (ifit) {
        service = leController->addService(serviceData);
    } else {

        service = leController->addService(serviceEchelon);
        QThread::msleep(100); // give time to Android to add the service async.ly
        service = leController->addService(serviceData);
    }
    QThread::msleep(100); // give time to Android to add the service async.ly

    if(virtual_device_tacx) {
      serviceDIS = leController->addService(serviceDataDIS);
      QThread::msleep(100); // give time to Android to add the service async.ly
    }

    if (battery) {
        serviceBattery = leController->addService(serviceDataBattery);
    }

    if (!this->noHeartService || heart_only) {
        serviceHR = leController->addService(serviceDataHR);
    }

    followApps({serviceFIT, service, serviceCSC, serviceTacxCustom, serviceWattAtomBike,
                serviceZwiftPlayBike, serviceBattery, serviceHR, serviceSteering});

    if (!echelon && !ifit) {
        if (!heart_only) {
            if (virtual_device_tacx) {
                QObject::connect(serviceFIT, &QLowEnergyService::characteristicChanged, this,
                                 &virtualbike::characteristicChanged);
                QObject::connect(serviceTacxCustom, &QLowEnergyService::characteristicChanged, this,
                                 &virtualbike::characteristicChanged);
            } else if (!cadence && !power) {
                QObject::connect(serviceFIT, &QLowEnergyService::characteristicChanged, this,
                                 &virtualbike::characteristicChanged);
                QObject::connect(serviceWattAtomBike, &QLowEnergyService::characteristicChanged, this,
                                 &virtualbike::characteristicChanged);
                QObject::connect(serviceZwiftPlayBike, &QLowEnergyService::characteristicChanged, this,
                                 &virtualbike::characteristicChanged);
            } else {
                QObject::connect(service, &QLowEnergyService::characteristicChanged, this,
                                 &virtualbike::characteristicChanged);
            }
        }
    } else if (ifit) {
        QObject::connect(service, &QLowEnergyService::characteristicChanged, this,
                         &virtualbike::characteristicChanged);
    } else {
        QObject::connect(service, &QLowEnergyService::characteristicChanged, this,
                         &virtualbike::characteristicChanged);
    }

    bool bluetooth_relaxed =
        settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();
    QLowEnergyAdvertisingParameters pars = QLowEnergyAdvertisingParameters();
    if (!bluetooth_relaxed) {
        pars.setInterval(100, 100);
    }

#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser", "stopAdvertising",
                                              "(Landroid/content/Context;)V",
                                              QtAndroid::androidContext().object());
    if (virtual_device_tacx) {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  "startAdvertisingTacxNeo2T",
                                                  "(Landroid/content/Context;)V",
                                                  QtAndroid::androidContext().object());
    } else if (echelon) {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  "startAdvertisingEchelon",
                                                  "(Landroid/content/Context;Ljava/lang/String;)V",
                                                  QtAndroid::androidContext().object(),
                                                  QAndroidJniObject::fromString(echelonAdvertisingName).object<jstring>());
    } else if (garminPowerMeter()) {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  "startAdvertisingCyclingPower",
                                                  "(Landroid/content/Context;)V",
                                                  QtAndroid::androidContext().object());
    } else if (!bluetooth_relaxed) {
        startAndroidAdvertising();
    } else {
        leController->startAdvertising(pars, advertisingData, steeringEnabled ? steeringScanResponse : advertisingData);
    }
#else
    leController->startAdvertising(pars, advertisingData, steeringEnabled ? steeringScanResponse : advertisingData);
#endif


}

void virtualbike::scheduleBleRecovery() {
    if (trainerSuspended)
        return;
    if (bleRecoveryPending)
        return;
    bleRecoveryPending = true;
    const auto generation = ++bleRecoveryGeneration;
    // Never rebuild a controller from inside one of its own callbacks.
    QTimer::singleShot(1000, this, [this, generation]() {
        if (generation != bleRecoveryGeneration || trainerSuspended)
            return;
        bleRecoveryPending = false;
        QSettings settings;
        if (!settings.value(QZSettings::virtual_device_bluetooth, QZSettings::default_virtual_device_bluetooth).toBool() ||
            settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool())
            return;
        if (connected())
            return; // A client recovered before the deferred rebuild.
#ifdef Q_OS_ANDROID
        const jlong packed = QAndroidJniObject::callStaticMethod<jlong>(
            "org/cagnulen/qdomyoszwift/CustomQtActivity", "bluetoothRecoveryStatus", "()J");
        // Adapter outages belong to the trainer recovery path. Never let a queued
        // disconnect callback replace its preserved peripheral, even if ON was
        // observed here before bluetooth's polling timer has run.
        if (packed >= 0 && quint32(quint64(packed) >> 32) != peripheralAdapterGeneration)
            return;
        if (packed < 0 || int(quint32(packed)) != 12) {
            scheduleBleRecovery();
            return;
        }
#endif
        qDebug() << "virtualbike: rebuilding BLE peripheral after disconnect";
#ifdef Q_OS_ANDROID
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser", "stopAdvertising",
                                                "(Landroid/content/Context;)V",
                                                QtAndroid::androidContext().object());
#endif
        if (leController) {
            leController->disconnect(this);
            leController->stopAdvertising();
            leController->disconnectFromDevice();
            delete leController;
            leController = nullptr;
        }
        serviceHR = serviceBattery = serviceFIT = service = serviceChanged = serviceCSC = nullptr;
        serviceTacxCustom = serviceWattAtomBike = serviceZwiftPlayBike = serviceDIS = serviceSteering = nullptr;
        // A new connection must take control again; never replay a previous client's command.
        lastFTMSFrameReceived = 0;
        initializePeripheral();
    });
}

void virtualbike::rebindTrainer(bluetoothdevice *trainer) {
    // Neither suspension nor rebinding changes the peripheral/controller/services.
    ++bleRecoveryGeneration;
    bleRecoveryPending = false;
    if (Bike)
        disconnect(this, nullptr, Bike, nullptr);
    Bike = trainer;
    trainerSuspended = !trainer;
    lastFTMSFrameReceived = lastDirconFTMSFrameReceived = 0;
    iFit_LastFrameReceived.clear();
    if (writeP2AD9) writeP2AD9->setDevice(trainer);
    if (writeP0003) writeP0003->setDevice(trainer);
    CharacteristicNotifier *notifiers[] = {notif2AD2, notif2AD9, notif2A63, notif2A37, notif2A5B, notif0002, notif0004};
    for (auto *notifier : notifiers) {
        if (notifier) notifier->setDevice(trainer);
    }
    if (dirconManager) dirconManager->setDevice(trainer);
    if (!trainer) {
        bikeTimer.stop();
        return;
    }
    if (auto *ftms = dynamic_cast<ftmsbike *>(trainer)) {
        connect(this, &virtualbike::changeInclination, ftms, &ftmsbike::changeInclination);
        connect(this, &virtualbike::ftmsCharacteristicChanged, ftms, &ftmsbike::ftmsCharacteristicChanged);
    } else {
        connect(this, &virtualbike::changeInclination, trainer, &bluetoothdevice::inclinationChanged);
    }
    if (bikeTimer.interval() > 0)
        bikeTimer.start();
}

virtualbike::~virtualbike() {
    bikeTimer.stop();

    // The manager outlives this virtual device. If nothing detached it, there is no
    // successor taking over, and our device is on its way out too - ~bluetoothdevice()
    // deletes its virtual device - so drop the binding before it dangles. A bridge
    // switch calls detachDirconManager() first, so dirconManager is already null here
    // and the incoming virtual device keeps the endpoint bound. The device check
    // guards the case where a successor has already rebound it to something else.
    if (dirconManager && dirconManager->device() == Bike) {
        qDebug() << "virtualbike: releasing the shared Dircon device binding";
        dirconManager->setDevice(nullptr);
    }
    dirconManager = nullptr;

#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser", "stopAdvertising",
                                              "(Landroid/content/Context;)V",
                                              QtAndroid::androidContext().object());
#endif

    if (leController) {
        leController->disconnect(this);
        leController->stopAdvertising();
        leController->disconnectFromDevice();
        delete leController;
        leController = nullptr;
    }
}

void virtualbike::attachDirconManager(DirconManager *manager) {
    if (!manager) {
        return;
    }

    dirconManager = manager;
    // Deliberately not re-parented. The manager is owned by the application object;
    // adopting it here would put it back under bluetoothdevice::setVirtualDevice(),
    // which deletes the outgoing virtual device and would take the listener and the
    // mDNS advertisement down with it on the next bridge switch.
    connect(dirconManager, SIGNAL(changeInclination(double, double)), this,
            SIGNAL(changeInclination(double, double)));
    connect(dirconManager, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
            SLOT(dirconFtmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));
    connect(dirconManager, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
            SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));
    connect(dirconManager, &DirconManager::clientDisconnected, this, &virtualbike::dirconClientDisconnected);
}

DirconManager *virtualbike::detachDirconManager() {
    if (!dirconManager) {
        return nullptr;
    }

    disconnect(dirconManager, nullptr, this, nullptr);
    // No re-parenting to undo - see attachDirconManager(). Handing the pointer back
    // is what stops ~virtualbike() from releasing the device binding out from under
    // the virtual device that is about to take over.
    auto preservedDirconManager = dirconManager;
    dirconManager = nullptr;
    return preservedDirconManager;
}

bool virtualbike::isEchelonVirtualEnabled() const {
    QSettings settings;
    return !forceClassicMode &&
           settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
}

// zwift play emulator protobuf

// Decode a protobuf varint starting from startIndex
// Returns the decoded value and number of bytes read
virtualbike::VarintResult virtualbike::decodeVarint(const QByteArray& bytes, int startIndex) {
   qint64 result = 0;
   int shift = 0;
   int bytesRead = 0;
   
   for (int i = startIndex; i < bytes.size(); i++) {
       quint8 byte = static_cast<quint8>(bytes.at(i));
       result |= static_cast<qint64>(byte & 0x7F) << shift;
       bytesRead++;
       
       // If the most significant bit is 0, we're done
       if ((byte & 0x80) == 0) {
           break;
       }
       shift += 7;
   }
   
   return {result, bytesRead};
}


quint8 virtualbike::tacxAntChecksum(const QByteArray &payload) {
    quint8 checksum = 0;
    for (char byte : payload) {
        checksum ^= static_cast<quint8>(byte);
    }
    return checksum;
}

QByteArray virtualbike::buildTacxAntResponse(quint8 page) const {
    QByteArray response;
    response.reserve(13);
    response.append(char(0xA4));
    response.append(char(0x09));
    response.append(char(0x4E));
    response.append(char(0x05));
    response.append(char(page));

    switch (page) {
    case 0x50: // Manufacturer information
        response.append(char(0xFF));
        response.append(char(0xFF));
        response.append(char(0x01));
        response.append(char(0x59));
        response.append(char(0x00));
        response.append(char(0x3B));
        response.append(char(0x0B));
        break;
    case 0x51: // Product information
        response.append(char(0xFF));
        response.append(char(0x02));
        response.append(char(0x07));
        response.append(char(0x95));
        response.append(char(0xC7));
        response.append(char(0x0D));
        response.append(char(0x00));
        break;
    case 0x36: // FE-C capabilities
        response.append(char(0xFF));
        response.append(char(0xFF));
        response.append(char(0xFF));
        response.append(char(0xFF));
        response.append(char(0xC8));
        response.append(char(0x00));
        response.append(char(0x07));
        break;
    case 0xFA:
    case 0xFB:
        // Tacx app polls these vendor-specific pages during startup; a stable stub is enough to progress.
        response.append(char(0x00));
        response.append(char(0x00));
        response.append(char(0x64));
        response.append(char(0x00));
        response.append(char(0x00));
        response.append(char(page));
        response.append(char(0x00));
        break;
    case 0xFC:
        response.append(char(0x00));
        response.append(char(0x00));
        response.append(char(0x00));
        response.append(char(0x00));
        response.append(char((tacxLastProprietaryInclineRaw >> 8) & 0xFF));
        response.append(char(tacxLastProprietaryInclineRaw & 0xFF));
        response.append(char(0x00));
        break;
    default:
        return QByteArray();
    }

    response.append(char(tacxAntChecksum(response)));
    return response;
}

QByteArray virtualbike::buildTacxAntBroadcast(quint8 page) {
    QByteArray response;
    response.reserve(13);
    response.append(char(0xA4));
    response.append(char(0x09));
    response.append(char(0x4E));
    response.append(char(0x05));
    response.append(char(page));

    const quint16 currentPower = qBound<quint16>(0, qRound(Bike->wattsMetricforUI()), 0x0FFF);
    const quint8 currentCadence = qBound<quint8>(0, qRound(Bike->currentCadence().value()), 0xFF);
    const quint8 currentHeartRate = qBound<quint8>(0, qRound(Bike->currentHeart().value()), 0xFF);
    const quint16 currentSpeed =
        qBound<quint16>(0, qRound((Bike->currentSpeed().value() / 3.6) * 1000.0), 0xFFFF);

    switch (page) {
    case 0x10: {
        const quint8 elapsedTime = qBound<quint8>(0, int(Bike->elapsedTime().msecsSinceStartOfDay() / 250), 0xFF);
        const quint8 distanceTravelled = qBound<quint8>(0, qRound(Bike->odometer() * 1000.0) % 256, 0xFF);
        response.append(char(elapsedTime));
        response.append(char(distanceTravelled));
        response.append(char(currentSpeed & 0xFF));
        response.append(char((currentSpeed >> 8) & 0xFF));
        response.append(char(currentHeartRate));
        response.append(char(0x19)); // basic FE capabilities
        response.append(char(0x30)); // "in use" state
        break;
    }
    case 0x19: {
        ++tacxUpdateEventCount;
        tacxAccumulatedPower += currentPower;
        response.append(char(tacxUpdateEventCount));
        response.append(char(currentCadence));
        response.append(char(tacxAccumulatedPower & 0xFF));
        response.append(char((tacxAccumulatedPower >> 8) & 0xFF));
        response.append(char(currentPower & 0xFF));
        response.append(char((currentPower >> 8) & 0x0F));
        response.append(char(0x00));
        break;
    }
    case 0x47: {
        quint8 mode = 0x33;
        quint8 state = 0x2C;
        if (Bike->currentInclination().value() > 0.0) {
            state = 0x2E;
        }
        response.append(char(mode));
        response.append(char(state));
        response.append(char(0x00));
        response.append(char(0xFF));
        response.append(char(0x20));
        response.append(char(0x4E));
        response.append(char(state == 0x2E ? 0x53 : 0x50));
        break;
    }
    default:
        return QByteArray();
    }

    response.append(char(tacxAntChecksum(response)));
    return response;
}

void virtualbike::broadcastTacxCustomData() {
    if (!serviceTacxCustom || !leController || leController->state() != QLowEnergyController::ConnectedState) {
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - tacxLastBroadcastMs < 250) {
        return;
    }
    tacxLastBroadcastMs = now;

    QByteArray response;
    if (tacxBroadcastPageToggle == 0) {
        response = buildTacxAntBroadcast(0x10);
    } else if (tacxBroadcastPageToggle == 1) {
        response = buildTacxAntBroadcast(0x19);
    } else {
        response = buildTacxAntBroadcast(0x47);
    }
    tacxBroadcastPageToggle = (tacxBroadcastPageToggle + 1) % 3;

    if (!response.isEmpty()) {
        writeTacxCustomNotification(response);
    }
}

void virtualbike::writeTacxCustomNotification(const QByteArray &value) {
    if (!serviceTacxCustom || leController->state() != QLowEnergyController::ConnectedState) {
        qDebug() << "tacx custom notification skipped" << value.toHex(' ');
        return;
    }

    QLowEnergyCharacteristic characteristic =
        serviceTacxCustom->characteristic(QBluetoothUuid(QStringLiteral("6e40fec2-b5a3-f393-e0a9-e50e24dcca9e")));
    if (!characteristic.isValid()) {
        qDebug() << "tacx custom read characteristic not available";
        return;
    }

    writeCharacteristic(serviceTacxCustom, characteristic, value);
}

void virtualbike::handleTacxCustomWrite(const QByteArray &newValue) {
    if (newValue.size() < 13 || static_cast<quint8>(newValue.at(0)) != 0xA4) {
        qDebug() << "Unhandled Tacx custom write" << newValue.toHex(' ');
        return;
    }

    const quint8 messageId = static_cast<quint8>(newValue.at(2));
    const quint8 page = static_cast<quint8>(newValue.at(4));

    if (messageId == 0x4F && page == 0x46) {
        const quint8 requestedPage = static_cast<quint8>(newValue.at(10));
        QByteArray response = buildTacxAntResponse(requestedPage);
        qDebug() << "Tacx request page" << Qt::hex << requestedPage << "->" << response.toHex(' ');
        if (!response.isEmpty()) {
            writeTacxCustomNotification(response);
        }
        return;
    }

    if (messageId == 0x4F && page == 0x33) {
        const quint16 rawIncline = static_cast<quint8>(newValue.at(9)) |
                                   (static_cast<quint16>(static_cast<quint8>(newValue.at(10))) << 8);
        const double requestIncline = (static_cast<int>(rawIncline) - 20000) / 100.0;
        qDebug() << "Tacx track resistance incline request" << requestIncline << newValue.toHex(' ');
        emit changeInclination(requestIncline, requestIncline);
        return;
    }

    if (messageId == 0x4F && page == 0x32) {
        qDebug() << "Tacx track resistance config command" << newValue.toHex(' ');
        return;
    }

    if (messageId == 0x4F && page == 0x37) {
        qDebug() << "Tacx track resistance mode command" << newValue.toHex(' ');
        return;
    }

    if (messageId == 0x4F && page == 0xFC) {
        const qint16 rawIncline =
            (static_cast<qint16>(static_cast<quint8>(newValue.at(9))) << 8) |
            static_cast<quint8>(newValue.at(10));
        tacxLastProprietaryInclineRaw = static_cast<quint16>(rawIncline);
        const double requestIncline = rawIncline / 100.0;
        qDebug() << "Tacx proprietary incline request" << requestIncline << newValue.toHex(' ');
        const QByteArray response = buildTacxAntResponse(0xFC);
        if (!response.isEmpty()) {
            qDebug() << "Tacx proprietary incline response" << response.toHex(' ');
            writeTacxCustomNotification(response);
        }
        emit changeInclination(requestIncline, requestIncline);
        return;
    }

    qDebug() << "Unhandled Tacx ANT custom opcode" << Qt::hex << messageId << page << newValue.toHex(' ');
}

void virtualbike::addSteeringService() {
    serviceSteering = leController->addService(serviceDataSteering);
    if (!serviceSteering)
        return;
    QObject::connect(serviceSteering, &QLowEnergyService::characteristicChanged, this,
                     [this](const QLowEnergyCharacteristic &characteristic, const QByteArray &value) {
        if (characteristic.uuid() != steeringUuid(QStringLiteral("0031")))
            return;
        const QByteArray reply = steeringReply(value);
        if (!reply.isEmpty()) {
            const auto tx = serviceSteering->characteristic(steeringUuid(QStringLiteral("0032")));
            if (tx.isValid())
                writeCharacteristic(serviceSteering, tx, reply);
        }
    });
    QThread::msleep(100); // allow asynchronous service registration on Android
}

void virtualbike::publishSteeringAngle() {
    if (!steeringEnabled || Bike->deviceType() != BIKE)
        return;
    const float angle = float(static_cast<bike *>(Bike)->currentSteeringAngle().value());
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    if (h) {
        h->virtualbike_setSteeringAngle(angle);
        return;
    }
#endif
    if (!serviceSteering || !leController || leController->state() != QLowEnergyController::ConnectedState)
        return;
    const auto characteristic = serviceSteering->characteristic(steeringUuid(QStringLiteral("0030")));
    if (characteristic.isValid())
        writeCharacteristic(serviceSteering, characteristic, steeringFloat(angle));
}

int virtualbike::receiveBleFtmsFrame(const QLowEnergyCharacteristic &characteristic, const QByteArray &frame,
                                    QByteArray &reply, bool forward) {
    if (forward) {
        lastFTMSFrameReceived = QDateTime::currentMSecsSinceEpoch();
        emit ftmsCharacteristicChanged(characteristic, frame);
    }
    return writeP2AD9->writeProcess(0x2AD9, frame, reply);
}

QByteArray virtualbike::decodeBleZwiftLoad(const QByteArray &receivedData) {
    if (receivedData.startsWith(QByteArray::fromHex("0422"))) {
        qint32 slopeValue = 0;
        if (!CharacteristicWriteProcessor0003::decodeSInt(receivedData.mid(1), slopeValue))
            return {};
        QByteArray slope(2, 0);
        slope[0] = quint8(qint16(slopeValue) & 0xFF);
        slope[1] = quint8((qint16(slopeValue) >> 8) & 0xFF);
        return QByteArray::fromHex("116901") + slope + QByteArray::fromHex("3228");
    }
    if (receivedData.startsWith(QByteArray::fromHex("0418"))) {
        const auto powerValue = decodeVarint(receivedData, 2).value;
        QByteArray power(2, 0);
        power[0] = quint8(qint16(powerValue) & 0xFF);
        power[1] = quint8((qint16(powerValue) >> 8) & 0xFF);
        return QByteArray::fromHex("05") + power;
    }
    return {};
}

void virtualbike::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (!Bike)
        return;
    QByteArray reply;
    QSettings settings;
    bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();
    bool echelon = isEchelonVirtualEnabled();
    bool ifit = settings.value(QZSettings::virtual_device_ifit, QZSettings::default_virtual_device_ifit).toBool();

    double normalizeWattage = Bike->wattsMetricforUI();
    if (normalizeWattage < 0)
        normalizeWattage = 0;

    qDebug() << QStringLiteral("characteristicChanged ") + QString::number(characteristic.uuid().toUInt16()) +
                    QStringLiteral(" ") + newValue.toHex(' ');

    if (characteristic.uuid() == QBluetoothUuid(QStringLiteral("6e40fec3-b5a3-f393-e0a9-e50e24dcca9e"))) {
        handleTacxCustomWrite(newValue);
        return;
    }

    switch (characteristic.uuid().toUInt16()) {

    case 0x2AD9: // Fitness Machine Control Point
        if (receiveBleFtmsFrame(characteristic, newValue, reply, !echelon && !ifit) == CP_OK) {

            QLowEnergyCharacteristic characteristic =
                serviceFIT->characteristic((QBluetoothUuid::CharacteristicType)0x2AD9);
            Q_ASSERT(characteristic.isValid());
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual bike not connected");

                return;
            }
            writeCharacteristic(serviceFIT, characteristic, reply);
        }
        break;
    }

    //******************** IFIT ******************
    if (characteristic.uuid().toString().contains(QStringLiteral("00001534-1412-efde-1523-785feabcd123"))) {
        QLowEnergyCharacteristic characteristic =
            service->characteristic(QBluetoothUuid(QStringLiteral("00001535-1412-efde-1523-785feabcd123")));

        Q_ASSERT(characteristic.isValid());
        if (leController->state() != QLowEnergyController::ConnectedState) {
            qDebug() << QStringLiteral("virtual bike not connected");

            return;
        }

        QByteArray reply1;
        QByteArray reply2;
        QByteArray reply3;
        QByteArray reply4;

        static bool answer_13 = false;

        iFit_TSLastFrame = QDateTime::currentMSecsSinceEpoch();

        iFit_LastFrameReceived.clear();
        foreach (uint8_t a, newValue)
            iFit_LastFrameReceived.append(a);

        if (answer_13) {
            answer_13 = false;

            qDebug() << "ifit ans 13";
            reply1 = QByteArray::fromHex("fe020a02000000000000001bffffffffffffffff");
            reply2 = QByteArray::fromHex("ff0a010402060706900208a7ffffffffffffffff");

            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x81) {
            // equipment information
            qDebug() << "ifit ans 1";
            reply1 = QByteArray::fromHex("fe02210340ff7b81600080dfbf1404fffb4808b7");
            reply2 = QByteArray::fromHex("00120104021d071d810253010300000000000fbc");
            reply3 = QByteArray::fromHex("ff0fbcfdc3fcffca94e707c0c0d118180d000fbc");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x80) {
            qDebug() << "ifit ans 2";
            reply1 = QByteArray::fromHex("fe021303c3fcffca94e707c0c0d118180d000fbc");
            reply2 = QByteArray::fromHex("00120104020f070f8002094c4745434d4e464f41");
            reply3 = QByteArray::fromHex("ff012d04020f070f8002094c4745434d4e464f41");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x88) {
            qDebug() << "ifit ans 3";
            reply1 = QByteArray::fromHex("fe021102020f070f8002094c4745434d4e464f41");
            reply2 = QByteArray::fromHex("ff110104020d070d880209829083718984954f41");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x82) {
            qDebug() << "ifit ans 4";
            reply1 = QByteArray::fromHex("fe022504020d070d880209829083718984954f41");
            reply2 = QByteArray::fromHex("00120104022107218202640001aff900002b5706");
            reply3 = QByteArray::fromHex("01120056002ae8030024f400f401000001020000");
            reply4 = QByteArray::fromHex("ff01bc56002ae8030024f400f401000001020000");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
            writeCharacteristic(service, characteristic, reply4);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x84) {
            qDebug() << "ifit ans 5";
            reply1 = QByteArray::fromHex("fe022003002ae8030024f400f401000001020000");
            reply2 = QByteArray::fromHex("00120104021c071c8402539600302e312e303631");
            reply3 = QByteArray::fromHex("ff0e32323031372e30393038012a030f2e303631");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x95) {
            qDebug() << "ifit ans 6";
            reply1 = QByteArray::fromHex("fe021c033031372e30393038012a030f2e303631");
            reply2 = QByteArray::fromHex("00120104021807189502123431373131302d4e4e");
            reply3 = QByteArray::fromHex("ff0a32335a313130313737af31373131302d4e4e");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x5d) {
            qDebug() << "ifit ans 7";
            reply1 = QByteArray::fromHex("fe02240302060706900208a731373131302d4e4e");
            reply2 = QByteArray::fromHex("0012010402200720020202701750001e00780000");
            reply3 = QByteArray::fromHex("ff12104c2c2c010000000000000000b400000003");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
        } else if (newValue.length() > 9 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x00 &&
                   ((uint8_t)newValue.at(9)) == 0xd1) {
            qDebug() << "ifit ans 8";
            reply1 = QByteArray::fromHex("fe020a025a313130313737af31373131302d4e4e");
            reply2 = QByteArray::fromHex("ff0a010402060706900208a731373131302d4e4e");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
        } else if (newValue.length() > 9 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x00 &&
                   ((uint8_t)newValue.at(3)) == 0x80) {
            qDebug() << "ifit ans 9";
            reply1 = QByteArray::fromHex("fe0209020205070502021000000000b400000003");
            reply2 = QByteArray::fromHex("ff0901040205070502021000000000b400000003");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x3d) {
            qDebug() << "ifit ans 10";
            reply1 = QByteArray::fromHex("fe0209020205070502021000000000b400000003");
            reply2 = QByteArray::fromHex("ff0901040205070502021000000000b400000003");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(8)) == 0x00) {
            qDebug() << "ifit ans 11";
            if (iFit_timer == 0)
                iFit_timer = QDateTime::currentSecsSinceEpoch();
            reply1 = QByteArray::fromHex("fe0233040000302a00000075ffffffffffffffff");
            reply2 = QByteArray::fromHex("00120104022f072f020232021f00530000002100");
            reply3 = QByteArray::fromHex("01120000000017000000021700a4031700000069");
            reply4 = QByteArray::fromHex("ff0f9c0200b4002a00580000000000002e000069");

            // with mod bytes
            /*
             if(counter == 0) {
                 reply1 = QByteArray::fromHex("fe0233040000302a00000075ffffffffffffffff");
                 reply2 = QByteArray::fromHex("00120104022f072f020232021f00530000002100");
                 reply3 = QByteArray::fromHex("01120000000017000000021700a4031700000069");
                 reply4 = QByteArray::fromHex("ff0f9c0200b4002a00580200000000002e000069");
             } else if(counter == 1) {
                 reply1 = QByteArray::fromHex("fe0233040000302a00000075ffffffffffffffff");
                 reply2 = QByteArray::fromHex("00120104022f072f020232021f00530000002100");
                 reply3 = QByteArray::fromHex("01120000000018000000021800a4031800000066");
                 reply4 = QByteArray::fromHex("ff0f9c0200b4002a00580200000000002e000066");
             }

             */
            // original
            /*
             fe0233040000302a00000075ffffffffffffffff
             00120104022f072f020232021f00530000002100
             01120000000017000000021700a4031700000069
             ff0f9c0200b4002a00580200000000002e000069

             fe0233040000302a00000075ffffffffffffffff
             00120104022f072f020232021f00530000002100
             01120000000018000000021800a403180000007d
             ff0fb50200b4002a00580200000000005e00007d
             */

            int resistance = (iFit_LastResistanceRequested == 0
                                  ? iFit_pelotonToBikeResistance((uint8_t)((bike *)Bike)->pelotonResistance().value())
                                  : iFit_LastResistanceRequested);

            qDebug() << QStringLiteral("current resistance converted from the bike")
                     << iFit_pelotonToBikeResistance((uint8_t)((bike *)Bike)->pelotonResistance().value())
                     << QStringLiteral("last requested resistance") << iFit_LastResistanceRequested
                     << QStringLiteral("resistance sent to ifit") << resistance;

            double odometer = Bike->odometer() * 1000;
            // ifit applies a constant multiplier to the kcal sent from bluetooth
            double calories = Bike->calories().value() * 1.488;
            if (resistance > 0x26)
                resistance = 0x26;
            qint64 t = (QDateTime::currentSecsSinceEpoch() - iFit_timer);
            reply2[11] = resistance;                                       // resistance (limit to 0x26)
            reply2[12] = ((uint16_t)normalizeWattage) & 0xff;              // watt (l)
            reply2[13] = ((uint16_t)normalizeWattage) >> 8;                // watt (h)
            reply2[14] = ((uint32_t)odometer) & 0xFF;                      // distance (l)
            reply2[15] = ((uint32_t)odometer) >> 8;                        // distance (ll)
            reply2[16] = ((uint32_t)odometer) >> 16;                       // distance (h)
            reply2[18] = ((uint8_t)Bike->currentCadence().value()) & 0xff; // cadence
            reply3[6] = t & 0xff;
            reply3[7] = t >> 8;
            reply3[11] = t & 0xff;
            reply3[12] = t >> 8;
            double speed = Bike->currentSpeed().value();
            reply3[13] = ((uint16_t)(speed * 100.0)) & 0xff; // speed (l)
            reply3[14] = ((uint16_t)(speed * 100.0)) >> 8;   // speed (h)
            reply3[15] = t & 0xff;
            reply3[16] = t >> 8;
            reply4[3] = ((uint16_t)calories);         // KCal
            reply4[4] = (((uint16_t)calories) >> 8);  // KCal
            reply4[10] = ((uint16_t)calories);        // KCal estimated
            reply4[11] = (((uint16_t)calories) >> 8); // KCal
            reply3[19] = 0xEE - (reply3[15] * 3) - (reply4[10] * 2) - (reply4[4] * 2) - (reply2[18]) - (reply2[11]) -
                         (reply2[12]) - (reply2[13]) - (reply3[13]) - (reply3[14]) - (reply2[14]) - (reply3[7]) -
                         (reply3[12]) - (reply3[16]) - (reply2[15]) - (reply2[16]);
            reply4[19] = reply3[19];

            /*static uint64_t time = 0;
            if(time == 0) time = QDateTime::currentMSecsSinceEpoch();

            reply3[13] = ((QDateTime::currentMSecsSinceEpoch() - time) / 10) & 0xff;
            reply3[14] = ((QDateTime::currentMSecsSinceEpoch() - time) / 10) >> 8;*/

            /*
            reply1 = QByteArray::fromHex("fe02330400caaf020000000000330000df130013");
            reply2 = QByteArray::fromHex("00120104022f072f020200003d00650000003700");
            reply3 = QByteArray::fromHex("01120000000114000000021400f5061400000067");
            reply4 = QByteArray::fromHex("ff0fd702002c013300b4000000000000a1000067");

            reply2[11] = Bike->currentResistance().value();
            reply2[12] = ((uint16_t)normalizeWattage) & 0xFF;
            reply2[13] = (((uint16_t)normalizeWattage) >> 8) & 0xFF;
            reply2[18] = Bike->currentCadence().value();*/

            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
            writeCharacteristic(service, characteristic, reply4);
        } else if (newValue.length() > 8 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(1)) == 0x07 &&
                   ((uint8_t)newValue.at(7)) == 0x10) {
            qDebug() << "ifit ans 12";
            if(iFit_Stop == false) {
                reply1 = QByteArray::fromHex("fe021c0300b4002200580200000000007e0000b4");
            } else {
                qDebug() << "ifit ans 12 - with stop request";
                reply1 = QByteArray::fromHex("fe021c0302050705020210000000000036000000");
                iFit_Stop = false;
            }
            reply2 = QByteArray::fromHex("001201040218071802020000ffffffffffffffff");
            reply3 = QByteArray::fromHex("ff0a00000000302a00000075ffffffffffffffff");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);

            /*
            reply1 = QByteArray::fromHex("fe023304002c012700b400000000000005000085");
            reply2 = QByteArray::fromHex("00120104022f072f020200003900450000003500");
            reply3 = QByteArray::fromHex("01120000ffffffffffffffff00000000020d000d");
            reply4 = QByteArray::fromHex("ff0f000000bac00100000000002e0000aa0d000d");

            reply2[11] = Bike->currentResistance().value();
            reply2[12] = ((uint16_t)normalizeWattage) & 0xFF;
            reply2[13] = (((uint16_t)normalizeWattage) >> 8) & 0xFF;
            reply2[18] = Bike->currentCadence().value();

            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
            writeCharacteristic(service, characteristic, reply3);
            writeCharacteristic(service, characteristic, reply4);*/
        } else if (newValue.length() > 8 &&
                   !newValue.compare(QByteArray::fromHex("0112b472461cf0be92403ceacea488764a2804e2"))) {
            answer_13 = true;
        } else if (newValue.length() > 12 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(1)) == 0x0D &&
                   ((uint8_t)newValue.at(2)) == 0x02) {
            qDebug() << "ifit ans 14";
            // force resistance
            reply1 = QByteArray::fromHex("fe0209020205070502021075ffffffffffffffff");
            reply2 = QByteArray::fromHex("ff0901040205070502021075ffffffffffffffff");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);

            QSettings settings;
            bool force_resistance =
                settings.value(QZSettings::virtualbike_forceresistance, QZSettings::default_virtualbike_forceresistance)
                    .toBool();

            iFit_LastResistanceRequested = newValue.at(12);
            qDebug() << QStringLiteral("requested iFit resistance ") + QString::number(iFit_LastResistanceRequested);

            if(((bike*)Bike)->ifitCompatible()) {
                if (force_resistance)
                    Bike->changeResistance(iFit_resistanceToIfit(iFit_LastResistanceRequested));
            } else if(((bike*)Bike)->inclinationAvailableByHardware()) {
                Bike->changeInclination((iFit_LastResistanceRequested * bikeResistanceGain) + bikeResistanceOffset, (iFit_LastResistanceRequested * bikeResistanceGain) + bikeResistanceOffset);
            } else {
                for (int i = 0; i < 100; i++) {
                    if (iFit_pelotonToBikeResistance(i) == iFit_LastResistanceRequested) {
                        if (force_resistance) {                        
                            // same on the training program
                            Bike->changeResistance(
                                (resistance_t)(round((((bike *)Bike)->pelotonToBikeResistance(i)) * bikeResistanceGain)) +
                                bikeResistanceOffset); // resistance start from 1
                        }
                        break;
                    }

                }
            }
        } else if (newValue.length() > 12 && ((uint8_t)newValue.at(0)) == 0xFF && ((uint8_t)newValue.at(1)) == 0x0F &&
                   ((uint8_t)newValue.at(2)) == 0x02 && ((uint8_t)newValue.at(3)) == 0x04 &&
                   ((uint8_t)newValue.at(4)) == 0x02 && ((uint8_t)newValue.at(5)) == 0x0b &&
                   ((uint8_t)newValue.at(6)) == 0x07 && ((uint8_t)newValue.at(7)) == 0x0b &&
                   ((uint8_t)newValue.at(8)) == 0x02) { // ff0f0204020b070b0202041032020a0068000000
            qDebug() << "ifit ans 15 stop request";
            iFit_timer = 0;
            iFit_Stop = true;
            reply1 = QByteArray::fromHex("fe02090200b40000005802000000000038000000");
            reply2 = QByteArray::fromHex("ff09010402050705020210000000000038000000");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);
        } else if (newValue.length() > 12 && ((uint8_t)newValue.at(0)) == 0xFF &&
                   ((uint8_t)newValue.at(1)) == 0x10) { // Value: ff100204020c040c02020004b600000400d20000
            qDebug() << "ifit ans 16";
            reply1 = QByteArray::fromHex("fe0209025802341c0500341c050000a56700b400");
            reply2 = QByteArray::fromHex("ff0901040205040502020d1c050000a56700b400");
            writeCharacteristic(service, characteristic, reply1);
            writeCharacteristic(service, characteristic, reply2);

        } else if (newValue.length() > 8 && (uint8_t)newValue.at(0) == 0xFF) {
            qDebug() << "ifit not managed";
        }
    }

    //********************ZWIFT PLAY**************

    if(characteristic.uuid().toString().contains(QStringLiteral("00000003-19ca-4651-86e5-fa29dcdd09d1")) && zwift_play_emulator) {
        static const QByteArray expectedHexArray = QByteArray::fromHex("52696465 4F6E02");
        static const QByteArray expectedHexArray2 = QByteArray::fromHex("410805");
        static const QByteArray expectedHexArray3 = QByteArray::fromHex("00088804");
        static const QByteArray expectedHexArray4 = QByteArray::fromHex("042A0A10 C0BB0120");
        static const QByteArray expectedHexArray5 = QByteArray::fromHex("0422");
        static const QByteArray expectedHexArray6 = QByteArray::fromHex("042A0410");
        static const QByteArray expectedHexArray7 = QByteArray::fromHex("042A0310");
        static const QByteArray expectedHexArray8 = QByteArray::fromHex("0418");

        QByteArray receivedData = newValue;

        QLowEnergyCharacteristic zwiftPlayRead =
            serviceZwiftPlayBike->characteristic(QBluetoothUuid(QStringLiteral("00000002-19ca-4651-86e5-fa29dcdd09d1")));

        QLowEnergyCharacteristic zwiftPlayIndicate =
            serviceZwiftPlayBike->characteristic(QBluetoothUuid(QStringLiteral("00000004-19ca-4651-86e5-fa29dcdd09d1")));

        if (receivedData.startsWith(expectedHexArray)) {
            qDebug() << "Zwift Play Ask 1";

            QByteArray response = QByteArray::fromHex("2a08031211220f4154582030342c2053545820303400");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayRead, response);

            response = QByteArray::fromHex("2a0803120d220b524944455f4f4e28322900");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayRead, response);

            response = QByteArray::fromHex("526964654f6e0200");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);
        }
        else if (receivedData.startsWith(expectedHexArray2)) {
            qDebug() << "Zwift Play Ask 2";

            QByteArray response = QByteArray::fromHex("3c080012320a3008800412040500050"
                                                      "11a0b4b49434b5220434f524500320f"
                                                      "3430323431383030393834000000003a01314204080110140");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);
        }
        else if (receivedData.startsWith(expectedHexArray3)) {
            qDebug() << "Zwift Play Ask 3";

            QByteArray response = writeP0003->gearStatusResponse();
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);
        }
        else if (receivedData.startsWith(expectedHexArray4)) {
            qDebug() << "Zwift Play Ask 4";

            QByteArray response = QByteArray::fromHex("0308001000185920002800309bed01");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayRead, response);

            response = QByteArray::fromHex("2a08031227222567"
                                           "61705f706172616d735f6368616e6765"
                                           "2832293a2037322c2037322c20302c20"
                                           "36303000");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayRead, response);
        }
        else if (receivedData.startsWith(expectedHexArray5)) {
            qDebug() << "Zwift Play Ask 5";

            const QByteArray frame = decodeBleZwiftLoad(receivedData);
            if (frame.isEmpty())
                return;

            QBluetoothUuid targetUuid = QBluetoothUuid(quint16(0x2ad9));
            QLowEnergyCharacteristic targetCharacteristic;

            for (const QLowEnergyCharacteristic &characteristic : serviceFIT->characteristics()) {
                if (characteristic.uuid() == targetUuid) {
                    targetCharacteristic = characteristic;
                    break; 
                }
            }

            if (targetCharacteristic.isValid()) {
                characteristicChanged(targetCharacteristic, frame);

                QByteArray response = CharacteristicWriteProcessor0003::encodeHubRidingData(Bike->wattsMetricforUI(), Bike->currentCadence().value(), 0,
                                                                      Bike->wattsMetricforUI(),
                                                                      CharacteristicWriteProcessor0003::calculateUnknown1(Bike->wattsMetricforUI()),
                                                                      0);
                writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);
            } else {
                qDebug() << "ERROR! Zwift Play Ask 5 without answer!";
            }
        }
        else if (receivedData.startsWith(expectedHexArray6)) {
            qDebug() << "Zwift Play Ask 6";

            if (receivedData.size() < 7) return;
            QByteArray response = QByteArray::fromHex("3c0888041206 0a0440c0bb01");
            response[9] = receivedData[4];
            response[10] = receivedData[5];
            response[11] = receivedData[6];
            writeP0003->handleZwiftGear(receivedData.mid(4));
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);

            response = QByteArray::fromHex("03080010001827e7 20002896143093ed01");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayRead, response);
        }
        else if (receivedData.startsWith(expectedHexArray7)) {
            qDebug() << "Zwift Play Ask 7";

            QByteArray response = QByteArray::fromHex("03080010001827e7 2000 28 00 3093ed01");
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayRead, response);

            if (receivedData.size() < 6) return;
            response = writeP0003->gearAckResponse(receivedData.mid(4, 2));
            writeP0003->handleZwiftGear(receivedData.mid(4));
            writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);
        }
        else if (receivedData.startsWith(expectedHexArray8)) {
            qDebug() << "Zwift Play Ask 8";

            const QByteArray frame = decodeBleZwiftLoad(receivedData);
            if (frame.isEmpty())
                return;

            QBluetoothUuid targetUuid = QBluetoothUuid(quint16(0x2ad9));
            QLowEnergyCharacteristic targetCharacteristic;

            for (const QLowEnergyCharacteristic &characteristic : serviceFIT->characteristics()) {
                if (characteristic.uuid() == targetUuid) {
                    targetCharacteristic = characteristic;
                    break; 
                }
            }

            if (targetCharacteristic.isValid()) {
                characteristicChanged(targetCharacteristic, frame);

                QByteArray response = CharacteristicWriteProcessor0003::encodeHubRidingData(Bike->wattsMetricforUI(), Bike->currentCadence().value(), 0,
                                                                      Bike->wattsMetricforUI(),
                                                                      CharacteristicWriteProcessor0003::calculateUnknown1(Bike->wattsMetricforUI()),
                                                                      0);
                writeCharacteristic(serviceZwiftPlayBike, zwiftPlayIndicate, response);
            } else {
                qDebug() << "ERROR! Zwift Play Ask 8 without answer!";
            }
        }
    }

    //******************** ECHELON ***************
    if (characteristic.uuid().toString().contains(QStringLiteral("0bf669f2-45f2-11e7-9598-0800200c9a66"))) {
        if (auto *realEchelon = dynamic_cast<echelonconnectsport *>(Bike); realEchelon && realEchelon->connected()) {
            // When QZ is backed by a real Echelon Connect Sport, the virtual bike must not synthesize
            // any handshake reply. We forward the exact app payload to the bike and let the bike's own
            // notifications be mirrored back to the client.
            realEchelon->proxyVirtualBikeCommand(newValue);
            return;
        }

        QLowEnergyCharacteristic characteristic =
            service->characteristic(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
        QLowEnergyCharacteristic characteristic2 =
            service->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));

        Q_ASSERT(characteristic.isValid());
        if (leController->state() != QLowEnergyController::ConnectedState) {
            qDebug() << QStringLiteral("virtual bike not connected");

            return;
        }

        QByteArray reply;
        if (((uint8_t)newValue.at(1)) == 0xA1) {

            // Observed in the Echelon app handshake for Connect Sport.
            reply.append(0xf0);
            reply.append(0xa1);
            reply.append(0x06);
            reply.append((char)0x00);
            reply.append(0x07);
            reply.append((char)0x01);
            reply.append(0x29);
            reply.append(0x07);
            reply.append(0x04);
            reply.append(0xd3);
            writeCharacteristic(service, characteristic, reply);
            echelonWriteStatus();
            echelonInitDone = true;
        } else if (((uint8_t)newValue.at(1)) == 0xA3) {

            // f0 a3 02 20 01 b6
            reply.append(0xf0);
            reply.append(0xa3);
            reply.append(0x02);
            reply.append(0x20);
            reply.append(0x01);
            reply.append(0xb6);
            writeCharacteristic(service, characteristic, reply);
        } else if (((uint8_t)newValue.at(1)) == 0xA4) {

            // f0 a4 .. .. ..
            reply.append(0xf0);
            reply.append(0xa4);
            reply.append(0x01);
            reply.append((char)0x00);
            reply.append(0x95);

            writeCharacteristic(service, characteristic, reply);
        } else if (((uint8_t)newValue.at(1)) == 0xA5) {

            // f0 a5 01 0e a4
            reply.append(0xf0);
            reply.append(0xa5);
            reply.append(0x01);
            reply.append(0x0e);
            reply.append(0xa4);
            writeCharacteristic(service, characteristic, reply);
        }
        // f0 b0 01 00 a1
        else if (((uint8_t)newValue.at(1)) == 0xB0 && ((uint8_t)newValue.at(3)) == 0x00) {

            // f0 d0 01 00 c1
            reply.append(0xf0);
            reply.append(0xd0);
            reply.append(0x01);
            reply.append((char)0x00);
            reply.append(0xc1);
            writeCharacteristic(service, characteristic, reply);
        }
        // f0 b0 01 01 a2
        else if (((uint8_t)newValue.at(1)) == 0xB0) {

            // f0 d0 01 01 c2
            reply.append(0xf0);
            reply.append(0xd0);
            reply.append(0x01);
            reply.append(0x01);
            reply.append(0xc2);
            writeCharacteristic(service, characteristic2, reply);
            echelonWriteResistance();
        } else if (((uint8_t)newValue.at(1)) == 0xA0) {

            reply = newValue;
            writeCharacteristic(service, characteristic, reply);
        }
    }
}

void virtualbike::relayEchelonPacket(const QBluetoothUuid &sourceUuid, const QByteArray &value) {
    if (!service || !leController || leController->state() != QLowEnergyController::ConnectedState) {
        return;
    }

    QLowEnergyCharacteristic targetCharacteristic;
    if (sourceUuid == QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66"))) {
        targetCharacteristic =
            service->characteristic(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
    } else if (sourceUuid == QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66"))) {
        targetCharacteristic =
            service->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    } else {
        return;
    }

    if (!targetCharacteristic.isValid()) {
        qDebug() << QStringLiteral("virtual echelon target characteristic is invalid");
        return;
    }

    writeCharacteristic(service, targetCharacteristic, value);
}

int virtualbike::iFit_pelotonToBikeResistance(int pelotonResistance) {
    if (pelotonResistance <= 10) {
        return 2;
    }
    if (pelotonResistance <= 20) {
        return 4;
    }
    if (pelotonResistance <= 25) {
        return 7;
    }
    if (pelotonResistance <= 30) {
        return 9;
    }
    if (pelotonResistance <= 35) {
        return 0xb;
    }
    if (pelotonResistance <= 40) {
        return 0xe;
    }
    if (pelotonResistance <= 45) {
        return 0x10;
    }
    if (pelotonResistance <= 50) {
        return 0x13;
    }
    if (pelotonResistance <= 55) {
        return 0x15;
    }
    if (pelotonResistance <= 60) {
        return 0x18;
    }
    if (pelotonResistance <= 65) {
        return 0x1a;
    }
    if (pelotonResistance <= 70) {
        return 0x1d;
    }
    if (pelotonResistance <= 75) {
        return 0x1f;
    }
    if (pelotonResistance <= 80) {
        return 0x21;
    }
    if (pelotonResistance <= 85) {
        return 0x24;
    }
    if (pelotonResistance <= 100) {
        return 0x26;
    }
    return 0x02;
}

int virtualbike::iFit_resistanceToIfit(int ifitResistance) {
    switch(ifitResistance) {
    case 38:
        return 15;
    case 36:
        return 14;
    case 33:
        return 13;
    case 31:
        return 12;
    case 29:
        return 11;
    case 26:
        return 10;
    case 24:
        return 9;
    case 21:
        return 8;
    case 19:
        return 7;
    case 16:
        return 6;
    case 14:
        return 5;
    case 11:
        return 4;
    case 9:
        return 3;
    case 7:
        return 2;
    case 4:
        return 1;
    default:
    case 2:
        return 0;

    }
}

void virtualbike::writeCharacteristic(QLowEnergyService *service, const QLowEnergyCharacteristic &characteristic,
                                      const QByteArray &value) {
    try {
        qDebug() << QStringLiteral("virtualbike::writeCharacteristic ") + service->serviceName() + QStringLiteral(" ") +
                        characteristic.name() + QStringLiteral(" ") + value.toHex(' ');
        service->writeCharacteristic(characteristic, value); // Potentially causes notification.
    } catch (...) {
        qDebug() << QStringLiteral("virtual bike error!");
    }
}

void virtualbike::appClientDisconnected() {
    if (Bike && !lastDirconFTMSFrameReceived && Bike->deviceType() == BIKE)
        ((bike *)Bike)->forgetAppCommand();
    lastFTMSFrameReceived = 0;
}

void virtualbike::dirconClientDisconnected() {
    if (Bike && !lastFTMSFrameReceived && Bike->deviceType() == BIKE)
        ((bike *)Bike)->forgetAppCommand();
    lastDirconFTMSFrameReceived = 0;
}

void virtualbike::reconnect() {
    if (trainerSuspended)
        return;
#ifdef Q_OS_ANDROID
    appClientDisconnected();
    scheduleBleRecovery();
    return;
#endif

    QSettings settings;
    bool bluetooth_relaxed =
        settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();

    if (bluetooth_relaxed) {
        return;
    }

    bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();
    bool watt_bike_emulator = settings.value(QZSettings::watt_bike_emulator, QZSettings::default_watt_bike_emulator).toBool();
    bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool battery = settings.value(QZSettings::battery_service, QZSettings::default_battery_service).toBool();
    bool power = settings.value(QZSettings::bike_power_sensor, QZSettings::default_bike_power_sensor).toBool();
    bool service_changed = settings.value(QZSettings::service_changed, QZSettings::default_service_changed).toBool();
    bool heart_only =
        settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
    bool echelon = isEchelonVirtualEnabled();
    const bool useRealEchelonName = echelon && dynamic_cast<echelonconnectsport *>(Bike) &&
                                    !Bike->bluetoothDevice.name().isEmpty();
    const QString echelonAdvertisingName =
        useRealEchelonName ? Bike->bluetoothDevice.name() : QStringLiteral("ECHEX-5s-113399");
    bool ifit = settings.value(QZSettings::virtual_device_ifit, QZSettings::default_virtual_device_ifit).toBool();
    bool virtual_device_tacx = settings.value(QZSettings::virtual_device_tacx, QZSettings::default_virtual_device_tacx).toBool();

    if (virtual_device_tacx)
        power = true;

    qDebug() << QStringLiteral("virtualbike::reconnect");
    leController->disconnectFromDevice();
    if (waitForClose(leController, [this]() { reconnect(); }))
        return;

#ifndef Q_OS_IOS
    // the commands of an app come to the new services only
    const auto listen = [this](QLowEnergyService *added) {
        if (added)
            connect(added, &QLowEnergyService::characteristicChanged, this, &virtualbike::characteristicChanged);
    };
    if (steeringEnabled)
        addSteeringService();
    if (service_changed) {
        serviceChanged = leController->addService(serviceDataChanged);
    }

    if (!echelon && !ifit) {
        if (!heart_only) {
            if (virtual_device_tacx) {
                serviceFIT = leController->addService(serviceDataFIT);
                QThread::msleep(100); // give time to Android to add the service async.ly
                service = leController->addService(serviceData);
                QThread::msleep(100); // give time to Android to add the service async.ly
                serviceCSC = leController->addService(serviceDataCSC);
                QThread::msleep(100); // give time to Android to add the service async.ly
                serviceTacxCustom = leController->addService(serviceDataTacxCustom);
                listen(serviceFIT);
                listen(serviceTacxCustom);
            } else if (!cadence && !power) {
                serviceFIT = leController->addService(serviceDataFIT);
                listen(serviceFIT);

                if(zwift_play_emulator) {
                    QThread::msleep(100); // give time to Android to add the service async.ly
                    serviceZwiftPlayBike = leController->addService(serviceDataZwiftPlayBike);
                    listen(serviceZwiftPlayBike);
                } else if(watt_bike_emulator) {
                    QThread::msleep(100); // give time to Android to add the service async.ly
                    serviceWattAtomBike = leController->addService(serviceDataWattAtomBike);
                    listen(serviceWattAtomBike);
                }
            } else {
                service = leController->addService(serviceData);
                listen(service);
            }
        }
    } else if (ifit) {
        service = leController->addService(serviceData);
        listen(service);
    } else {

        service = leController->addService(serviceEchelon);
        QThread::msleep(100); // give time to Android to add the service async.ly
        service = leController->addService(serviceData);
        listen(service);
    }
    QThread::msleep(100); // give time to Android to add the service async.ly

    if(virtual_device_tacx) {
      serviceDIS = leController->addService(serviceDataDIS);
      QThread::msleep(100); // give time to Android to add the service async.ly
    }
  
    if (battery)
        serviceBattery = leController->addService(serviceDataBattery);

    if (!this->noHeartService || heart_only)
        serviceHR = leController->addService(serviceDataHR);
    followApps({serviceFIT, service, serviceCSC, serviceTacxCustom, serviceWattAtomBike,
                serviceZwiftPlayBike, serviceBattery, serviceHR, serviceSteering});
#endif

    QLowEnergyAdvertisingParameters pars;
    pars.setInterval(100, 100);
#ifdef Q_OS_ANDROID
    if (virtual_device_tacx) {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  "startAdvertisingTacxNeo2T",
                                                  "(Landroid/content/Context;)V",
                                                  QtAndroid::androidContext().object());
    } else if (echelon) {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  "startAdvertisingEchelon",
                                                  "(Landroid/content/Context;Ljava/lang/String;)V",
                                                  QtAndroid::androidContext().object(),
                                                  QAndroidJniObject::fromString(echelonAdvertisingName).object<jstring>());
    } else if (garminPowerMeter()) {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                  "startAdvertisingCyclingPower",
                                                  "(Landroid/content/Context;)V",
                                                  QtAndroid::androidContext().object());
    } else {
        startAndroidAdvertising();
    }
#else
    leController->startAdvertising(pars, advertisingData, steeringEnabled ? steeringScanResponse : advertisingData);
#endif
}

bool virtualbike::resendLastTargetPower(qint64 lastFrame, qint64 now, bool ergMode) {
    return lastFrame > 0 && now > lastFrame + 2000 && ergMode;
}

void virtualbike::applyIosAppCommands(CharacteristicWriteProcessor2AD9 *writeP, bike *device,
                                      const QByteArray &latestFrame, qint64 lastFrame, qint64 now) {
    if (!latestFrame.isEmpty()) {
        // the same path as FTMS over BLE on Android and over DIRCON, zwift_erg included
        QByteArray reply;
        writeP->writeProcess(0x2AD9, latestFrame, reply);
    }
    QSettings settings;
    const bool ergMode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();
    if (resendLastTargetPower(lastFrame, now, ergMode)) {
        qDebug() << QStringLiteral("zwift is not sending the power anymore, let's continue with the last value");
        writeP->changePower(device->lastRequestedPower().value());
    }
}

#ifdef Q_OS_ANDROID
// Qt 5.15 ignores the interval of QLowEnergyAdvertisingParameters on Android and advertises once a second
// (QTBUG-144275, fixed in Qt 6.12), so a short scan often misses the bike. The packets have the same fields as from
// Qt. The destructor stops this advertising.
void virtualbike::startAndroidAdvertising() {
    const auto serviceUuids = [](const QLowEnergyAdvertisingData &data) {
        QStringList uuids;
        for (const QBluetoothUuid &uuid : data.services())
            uuids << uuid.toString(QUuid::WithoutBraces);
        return QAndroidJniObject::fromString(uuids.join(QLatin1Char(' ')));
    };
    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/BleAdvertiser", "startAdvertisingServices",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V", QtAndroid::androidContext().object(),
        serviceUuids(advertisingData).object<jstring>(), serviceUuids(steeringScanResponse).object<jstring>());
}
#endif

// A Garmin watch takes a power meter, not FTMS; on Android it needs an advertising of its own.
// Bikes only: CharacteristicNotifier2A63 sends no power for ellipticals and rowers, so they keep the ordinary one.
bool virtualbike::garminPowerMeter() const {
#ifdef Q_OS_ANDROID
    QSettings settings;
    return Bike->deviceType() == BIKE &&
           settings.value(QZSettings::garmin_bluetooth_compatibility, QZSettings::default_garmin_bluetooth_compatibility).toBool() &&
           settings.value(QZSettings::bike_power_sensor, QZSettings::default_bike_power_sensor).toBool() &&
           !settings.value(QZSettings::virtual_device_tacx, QZSettings::default_virtual_device_tacx).toBool() &&
           !settings.value(QZSettings::virtual_device_ifit, QZSettings::default_virtual_device_ifit).toBool() &&
           !settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool() &&
           !isEchelonVirtualEnabled();
#else
    return false;
#endif
}

void virtualbike::receiveIosFtmsFrame(const QByteArray &frame, bool &ergMode) {
    if (frame.isEmpty())
        return;
    QSettings settings;
    const auto opcode = static_cast<quint8>(frame.at(0));
    if (opcode == FTMS_SET_TARGET_POWER) {
        ergMode = true;
        settings.setValue(QZSettings::zwift_erg, true);
    } else if (opcode == FTMS_SET_TARGET_INCLINATION || opcode == FTMS_SET_TARGET_RESISTANCE_LEVEL ||
               opcode == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) {
        ergMode = false;
        settings.setValue(QZSettings::zwift_erg, false);
    }
    lastFTMSFrameReceived = QDateTime::currentMSecsSinceEpoch();
    qDebug() << "FTMS rcv << " << frame.toHex(' ');
    emit ftmsCharacteristicChanged(QLowEnergyCharacteristic(), frame);
}

void virtualbike::bikeProvider() {
    if (!Bike)
        return;
    publishSteeringAngle();

    QSettings settings;
    bool zwift_play_emulator = settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool();
    bool watt_bike_emulator = settings.value(QZSettings::watt_bike_emulator, QZSettings::default_watt_bike_emulator).toBool();
    bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool battery = settings.value(QZSettings::battery_service, QZSettings::default_battery_service).toBool();
    bool power = settings.value(QZSettings::bike_power_sensor, QZSettings::default_bike_power_sensor).toBool();
    bool heart_only =
        settings.value(QZSettings::virtual_device_onlyheart, QZSettings::default_virtual_device_onlyheart).toBool();
    bool echelon = isEchelonVirtualEnabled();
    bool ifit = settings.value(QZSettings::virtual_device_ifit, QZSettings::default_virtual_device_ifit).toBool();
    bool virtual_device_tacx = settings.value(QZSettings::virtual_device_tacx, QZSettings::default_virtual_device_tacx).toBool();
    bool erg_mode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();

    double normalizeWattage = Bike->wattsMetricforUI();
    if (normalizeWattage < 0)
        normalizeWattage = 0;

    uint16_t normalizeSpeed = (uint16_t)qRound(Bike->currentSpeed().value() * 100);

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    if (h) {
        // really connected to a device
        const bool iosConnected = h->virtualbike_updateFTMS(normalizeSpeed, (char)Bike->currentResistance().value(),
                                      (uint16_t)Bike->currentCadence().value() * 2, (uint16_t)normalizeWattage,
                                      Bike->currentCrankRevolutions(), Bike->lastCrankEventTime(), ((bike*)Bike)->gears(), Bike->calories().value(), Bike->odometer() * 1000.0, static_cast<uint8_t>(Bike->deviceType()));
        if (iosAppConnected && !iosConnected) {
            appClientDisconnected();
            if (Bike->deviceType() == BIKE && ((bike *)Bike)->targetPowerReleaseSupported()) {
                // a command the leaving app wrote before this tick must not reach the next app
                uint8_t stale[255];
                h->virtualbike_getLastFTMSMessage(stale);
                h->virtualbike_getLatestFTMSMessage(stale);
            }
        }
        iosAppConnected = iosConnected;
        if (iosConnected) {
            h->virtualbike_setHeartRate(Bike->currentHeart().value());

            uint8_t ftms_message[255];
            int ret = h->virtualbike_getLastFTMSMessage(ftms_message);
            if (ret > 0)
                receiveIosFtmsFrame(QByteArray::fromRawData(reinterpret_cast<const char *>(ftms_message), ret), erg_mode);
            qDebug() << "last FTMS rcv" << lastFTMSFrameReceived;
            if (lastFTMSFrameReceived > 0 && Bike->deviceType() == BIKE &&
                ((bike *)Bike)->targetPowerReleaseSupported()) {
                uint8_t latest_message[255];
                int latest = h->virtualbike_getLatestFTMSMessage(latest_message);
                applyIosAppCommands(writeP2AD9, (bike *)Bike,
                                    latest > 0 ? QByteArray((const char *)latest_message, latest) : QByteArray(),
                                    lastFTMSFrameReceived, QDateTime::currentMSecsSinceEpoch());
            } else if (lastFTMSFrameReceived > 0) {
                if (!erg_mode)
                    writeP2AD9->changeSlope(h->virtualbike_getCurrentSlope(), h->virtualbike_getCurrentCRR(),
                                            h->virtualbike_getCurrentCW());
                else {
                    qDebug() << "ios workaround power changed request" << h->virtualbike_getPowerRequested();
                    writeP2AD9->changePower(h->virtualbike_getPowerRequested());
                }
            }
        }
        return;
    }
#endif
#else
    Q_UNUSED(erg_mode);
#endif

    qDebug() << QStringLiteral("bikeProvider") << whenLastFTMSFrameReceived()
             << (qint64)(whenLastFTMSFrameReceived() + ((qint64)2000)) << erg_mode;
    // zwift with the last update, seems to sending power request only when it actually wants to change it
    // so i need to keep this on to the bike
    if (resendLastTargetPower(whenLastFTMSFrameReceived(), QDateTime::currentMSecsSinceEpoch(), erg_mode)) {
        qDebug() << QStringLiteral("zwift is not sending the power anymore, let's continue with the last value");
        writeP2AD9->changePower(((bike *)Bike)->lastRequestedPower().value());
    }

    if (leController->state() != QLowEnergyController::ConnectedState) {
        qDebug() << QStringLiteral("virtual bike bluetooth not connected");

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
            qDebug() << QStringLiteral("virtual bike timeout, reconnecting...");

            reconnect();
            return;
        }

        qDebug() << QStringLiteral("virtual bike connected");
    }

    QByteArray value;

    if (!echelon && !ifit) {
        if (!heart_only) {
            if (virtual_device_tacx) {
                value.clear();
                if (notif2AD2->notify(value) == CN_OK) {
                    if (!serviceFIT) {
                        qDebug() << QStringLiteral("serviceFIT not available");
                        return;
                    }

                    QLowEnergyCharacteristic characteristic =
                        serviceFIT->characteristic((QBluetoothUuid::CharacteristicType)0x2AD2);
                    Q_ASSERT(characteristic.isValid());
                    writeCharacteristic(serviceFIT, characteristic, value);
                }

                value.clear();
                if (notif2A63->notify(value) == CN_OK) {
                    if (!service) {
                        qDebug() << QStringLiteral("tacx power service not available");
                        return;
                    }

                    QLowEnergyCharacteristic characteristic =
                        service->characteristic(QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement);
                    Q_ASSERT(characteristic.isValid());
                    writeCharacteristic(service, characteristic, value);
                }

                value.clear();
                if (notif2A5B->notify(value) == CN_OK) {
                    if (!serviceCSC) {
                        qDebug() << QStringLiteral("tacx csc service not available");
                        return;
                    }

                    QLowEnergyCharacteristic characteristic =
                        serviceCSC->characteristic(QBluetoothUuid::CharacteristicType::CSCMeasurement);
                    Q_ASSERT(characteristic.isValid());
                    writeCharacteristic(serviceCSC, characteristic, value);
                }

                broadcastTacxCustomData();
            } else if (!cadence && !power) {
                value.clear();
                if (notif2AD2->notify(value) == CN_OK) {
                    if (!serviceFIT) {
                        qDebug() << QStringLiteral("serviceFIT not available");

                        return;
                    }

                    QLowEnergyCharacteristic characteristic =
                        serviceFIT->characteristic((QBluetoothUuid::CharacteristicType)0x2AD2);
                    Q_ASSERT(characteristic.isValid());
                    if (leController->state() != QLowEnergyController::ConnectedState) {
                        qDebug() << QStringLiteral("virtual bike not connected");

                        return;
                    }
                    writeCharacteristic(serviceFIT, characteristic, value);

                    if(zwift_play_emulator) {
                        QLowEnergyCharacteristic characteristic1 =
                            serviceZwiftPlayBike->characteristic(QBluetoothUuid(QStringLiteral("00000002-19ca-4651-86e5-fa29dcdd09d1")));
                        QByteArray response = CharacteristicWriteProcessor0003::encodeHubRidingData(Bike->wattsMetricforUI(), Bike->currentCadence().value(), 0,
                                                                              Bike->wattsMetricforUI(),
                                                                              CharacteristicWriteProcessor0003::calculateUnknown1(Bike->wattsMetricforUI()),
                                                                              0);
                        writeCharacteristic(serviceZwiftPlayBike, characteristic1, response);
                    } else if (watt_bike_emulator) {
                        QLowEnergyCharacteristic characteristic1 =
                            serviceWattAtomBike->characteristic(QBluetoothUuid(QStringLiteral("b4cc1224-bc02-4cae-adb9-1217ad2860d1")));
                        value.clear();
                        static uint8_t seq = 0;
                        ++seq;
                        value.append(seq);
                        value.append(0x03);
                        value.append(0xB6);
                        int8_t g = ((bike*)Bike)->gears();
                        if(g < 1)
                            g = 1;
                        value.append(g);
                        writeCharacteristic(serviceWattAtomBike, characteristic1, value);
                    }
                }
            } else if (power) {
                value.clear();
                if (notif2A63->notify(value) == CN_OK) {

                    if (!service) {
                        qDebug() << QStringLiteral("service not available");

                        return;
                    }

                    QLowEnergyCharacteristic characteristic =
                        service->characteristic(QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement);
                    Q_ASSERT(characteristic.isValid());
                    if (leController->state() != QLowEnergyController::ConnectedState) {
                        qDebug() << QStringLiteral("virtual bike not connected");

                        return;
                    }
                    writeCharacteristic(service, characteristic, value);
                }
            } else {
                value.clear();
                if (notif2A5B->notify(value) == CN_OK) {

                    if (!service) {
                        qDebug() << QStringLiteral("service not available");

                        return;
                    }

                    QLowEnergyCharacteristic characteristic =
                        service->characteristic(QBluetoothUuid::CharacteristicType::CSCMeasurement);
                    Q_ASSERT(characteristic.isValid());
                    if (leController->state() != QLowEnergyController::ConnectedState) {
                        qDebug() << QStringLiteral("virtual bike not connected");

                        return;
                    }
                    writeCharacteristic(service, characteristic, value);
                }
            }
        }
    } else if (ifit) {
        // timeout di 500 ms
        qDebug() << QStringLiteral("iFit Last Frame") << iFit_TSLastFrame;
        if (iFit_TSLastFrame != 0 && iFit_TSLastFrame + 500 < QDateTime::currentMSecsSinceEpoch()) {
            qDebug() << QStringLiteral("iFit timeout!");
            /*
            QLowEnergyCharacteristic characteristic =
                service->characteristic(QBluetoothUuid(QStringLiteral("00001534-1412-efde-1523-785feabcd123")));
            QByteArray copy;
            foreach(uint8_t a, iFit_LastFrameReceived)
                copy.append(a);
            characteristicChanged(characteristic, copy);
*/
        }
    } else {

        if (echelonInitDone) {
            echelonWriteStatus();
            echelonWriteResistance();
        }
    }
    // characteristic
    //        = service->characteristic((QBluetoothUuid::CharacteristicType)0x2AD9); // Fitness Machine Control Point
    // Q_ASSERT(characteristic.isValid());
    // service->readCharacteristic(characteristic);

    if (battery) {
        if (!serviceBattery) {
            qDebug() << QStringLiteral("serviceBattery not available");

            return;
        }

        QByteArray valueBattery;
        valueBattery.append(100); // Actual value.
        QLowEnergyCharacteristic characteristicBattery = serviceBattery->characteristic(QBluetoothUuid::BatteryLevel);

        Q_ASSERT(characteristicBattery.isValid());
        if (leController->state() != QLowEnergyController::ConnectedState) {
            qDebug() << QStringLiteral("virtual bike not connected");

            return;
        }
        writeCharacteristic(serviceBattery, characteristicBattery, valueBattery);
    }

    if (!this->noHeartService || heart_only) {
        if (!serviceHR) {
            qDebug() << QStringLiteral("serviceHR not available");

            return;
        }

        QByteArray valueHR;
        if (notif2A37->notify(valueHR) == CN_OK) {
            QLowEnergyCharacteristic characteristicHR = serviceHR->characteristic(QBluetoothUuid::HeartRateMeasurement);

            Q_ASSERT(characteristicHR.isValid());
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual bike not connected");

                return;
            }
            writeCharacteristic(serviceHR, characteristicHR, valueHR);
        }
    }
}

void virtualbike::echelonWriteStatus() {
    QByteArray value;

    // f0 d1 09 00 00 00 00 00 01 00 5f 00 2a
    value.append(0xf0);
    value.append(0xd1);
    value.append(0x09);
    value.append((char)0x00);                                                      // elapsed
    value.append((char)0x00);                                                      // elapsed
    value.append((uint8_t)(((uint32_t)(Bike->odometer() * 1.60934 * 100)) >> 24)); // distance
    value.append((uint8_t)(((uint32_t)(Bike->odometer() * 1.60934 * 100)) >> 16)); // distance
    value.append((uint8_t)(((uint32_t)(Bike->odometer() * 1.60934 * 100)) >> 8));  // distance
    value.append((uint8_t)(Bike->odometer() * 1.60934 * 100));                     // distance
    value.append((char)0x00);
    value.append(Bike->currentCadence().value());
    value.append((uint8_t)Bike->currentHeart().value());

    uint8_t sum = 0;
    for (uint8_t i = 0; i < value.length(); i++) {

        sum += value[i]; // the last byte is a sort of a checksum
    }
    value.append(sum);

    if (!service) {
        qDebug() << QStringLiteral("service not available");

        return;
    }

    QLowEnergyCharacteristic characteristic =
        service->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    Q_ASSERT(characteristic.isValid());
    if (leController->state() != QLowEnergyController::ConnectedState) {
        qDebug() << QStringLiteral("virtual bike not connected");

        return;
    }
    writeCharacteristic(service, characteristic, value);
}

void virtualbike::echelonWriteResistance() {

    QSettings settings;
    double bikeResistanceOffset =
        settings.value(QZSettings::echelon_resistance_offset, QZSettings::default_echelon_resistance_offset).toInt();
    double bikeResistanceGain =
        settings.value(QZSettings::echelon_resistance_gain, QZSettings::default_echelon_resistance_gain).toDouble();
    double CurrentResistance = (Bike->currentResistance().value() * bikeResistanceGain) + bikeResistanceOffset;

    // resistance change notification
    // f0 d2 01 0b ce
    QByteArray resistance;
    static resistance_t oldresistance = 255;
    resistance.append(0xf0);
    resistance.append(0xd2);
    resistance.append(0x01);
    resistance.append(CurrentResistance);

    uint8_t sum = 0;
    for (uint8_t i = 0; i < resistance.length(); i++) {

        sum += resistance[i]; // the last byte is a sort of a checksum
    }
    resistance.append(sum);
    if (oldresistance != ((resistance_t)Bike->currentResistance().value())) {
        QLowEnergyCharacteristic characteristic =
            service->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
        Q_ASSERT(characteristic.isValid());
        if (leController->state() != QLowEnergyController::ConnectedState) {
            qDebug() << QStringLiteral("virtual bike not connected");

            return;
        }

        writeCharacteristic(service, characteristic, resistance);
    }
    oldresistance = ((resistance_t)CurrentResistance);
}

bool virtualbike::connected() {
    if (!leController) {

        return false;
    }
    return leController->state() == QLowEnergyController::ConnectedState;
}

double virtualbike::currentGear() {
    if (dirconManager) {
        return dirconManager->currentGear();
    }
    // no Bluetooth part (Virtual Device Bluetooth off, no adapter): no writeP0003, so the bike's own gear,
    // as writeP0003 gives it before Zwift sends one
    if (!writeP0003) {
        return (Bike && Bike->deviceType() == BIKE) ? ((bike *)Bike)->gears() : 0;
    }
    return writeP0003->currentGear();
}

void virtualbike::error(QLowEnergyController::Error newError) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    qDebug() << QStringLiteral("virtualbike::controller:ERROR ") +
                    QString::fromLocal8Bit(metaEnum.valueToKey(newError));

    if (newError != QLowEnergyController::RemoteHostClosedError) {
        reconnect();
    }
}

void virtualbike::dirconFtmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                                  const QByteArray &newValue) {
    if (!Bike)
        return;
    lastDirconFTMSFrameReceived = QDateTime::currentMSecsSinceEpoch();
    // Dircon is now the active transport for this ride: invalidate the BLE latch so the
    // iOS lockscreen bridge in bikeProvider() stops re-pushing its stale cached power/slope
    // request (e.g. from a single early BLE handshake byte) on top of the correct Dircon value.
    lastFTMSFrameReceived = 0;
    qDebug() << QStringLiteral("lastDirconFTMSFrameReceived") << lastDirconFTMSFrameReceived;
}
