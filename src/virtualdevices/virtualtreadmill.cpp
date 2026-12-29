#include <QCoreApplication>
#include "virtualdevices/virtualtreadmill.h"
#include "devices/echelonstride/echelonstride.h"
#include <QThread>
#include <QSettings>
#include <QtMath>
#include <chrono>

#ifdef Q_OS_ANDROID
#include "androidactivityresultreceiver.h"
#include "keepawakehelper.h"
#include <QJniObject>
#endif

using namespace std::chrono_literals;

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

void virtualtreadmill::clearControlPointWrites() {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    if (h && forwardControlPointWrites)
        h->virtualtreadmill_clearControlPointWrites();
#endif
#endif
}

virtualtreadmill::virtualtreadmill(bluetoothdevice *t, bool noHeartService) {
    QSettings settings;
    treadMill = t;
    const auto control = t->virtualTreadmillControl();
    forwardControlPointWrites = control.enabled;

    int bikeResistanceOffset =
        settings.value(QZSettings::bike_resistance_offset, QZSettings::default_bike_resistance_offset).toInt();
    double bikeResistanceGain =
        settings.value(QZSettings::bike_resistance_gain_f, QZSettings::default_bike_resistance_gain_f).toDouble();
    bool bike_cadence_sensor = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool echelon = settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
    const QString echelonAdvertisingName =
        !t->bluetoothDevice.name().isEmpty() ? t->bluetoothDevice.name() : QStringLiteral("STRIDE40SPT-000269");
    this->noHeartService = noHeartService;
    if (settings.value(QZSettings::dircon_yes, QZSettings::default_dircon_yes).toBool()) {
        dirconManager = new DirconManager(t, bikeResistanceOffset, bikeResistanceGain, this);
        connect(dirconManager, SIGNAL(changeInclination(double, double)), this,
                SIGNAL(changeInclination(double, double)));
        connect(dirconManager, SIGNAL(changeInclination(double, double)), this,
                SLOT(dirconChangedInclination(double, double)));
        connect(dirconManager, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
                SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));
    }
    if (!settings.value(QZSettings::virtual_device_bluetooth, QZSettings::default_virtual_device_bluetooth).toBool() ||
        noBluetoothAdapter())
        return;
    notif2AD9 = new CharacteristicNotifier2AD9(t, this);
    notif2AD2 = new CharacteristicNotifier2AD2(t, this);
    notif2ACD = new CharacteristicNotifier2ACD(t, this);
    notif2A53 = new CharacteristicNotifier2A53(t, this, garminFootPod());
    notif2A37 = new CharacteristicNotifier2A37(t, this);
    writeP2AD9 = new CharacteristicWriteProcessor2AD9(bikeResistanceGain, bikeResistanceOffset, t, notif2AD9, this);
    connect(writeP2AD9, SIGNAL(changeInclination(double, double)), this, SIGNAL(changeInclination(double, double)));
    connect(writeP2AD9, SIGNAL(slopeChanged()), this, SLOT(slopeChanged()));
    connect(writeP2AD9, SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)), this,
            SIGNAL(ftmsCharacteristicChanged(QLowEnergyCharacteristic, QByteArray)));

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    bool garmin_bluetooth_compatibility = settings.value(QZSettings::garmin_bluetooth_compatibility, QZSettings::default_garmin_bluetooth_compatibility).toBool();
    if (ios_peloton_workaround) {
        qDebug() << "ios_zwift_workaround activated!";
        h = new lockscreen();
        // Use the existing "Heart Rate service outside FTMS" switch on the
        // native Swift treadmill, just as on the Qt BLE and virtual-bike paths.
        // Default noHeartService=false keeps the standalone HR service.
        h->virtualtreadmill_zwift_ios(garmin_bluetooth_compatibility, bike_cadence_sensor, noHeartService);
        if (forwardControlPointWrites)
            h->virtualtreadmill_enableControlPointForwarding(control.speedRange, control.inclineRange);
        m_protocol = garmin_bluetooth_compatibility ? QStringLiteral("Speed and Cadence") : QStringLiteral("FTMS");
        m_advertisedName = QStringLiteral("QZ");
        m_appConnectionKnown = false;
        m_heartRoute.inData = !garmin_bluetooth_compatibility;
        m_heartRoute.service = !garmin_bluetooth_compatibility && !noHeartService;
        if (garmin_bluetooth_compatibility)
            m_garminUse = CurrentSetup::GarminFootPod;
    } else
#endif
#endif
    {
        //! [Advertising Data]
        advertisingData.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
        advertisingData.setIncludePowerLevel(true);
        if (echelon) {
            advertisingData.setLocalName(echelonAdvertisingName);
        } else {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
            advertisingData.setLocalName(QStringLiteral("KICKR RUN"));
#else            
            advertisingData.setLocalName(QStringLiteral("DomyosBridge"));
#endif
        }
        QList<QBluetoothUuid> services;

        // Add Wahoo Run Service UUID
        /*QBluetoothUuid wahooRunServiceUuid(QString("A026EE0E-0A7D-4AB3-97FA-F1500F9FEB8B"));
        services << wahooRunServiceUuid;*/

        if (ftmsServiceEnable()) {
            services << ((QBluetoothUuid::ServiceClassUuid)0x1826); // FitnessMachineServiceUuid
        }

        if (RSCEnable()) {
            services << (QBluetoothUuid::ServiceClassUuid::RunningSpeedAndCadence);
        }

        if (!echelon && noHeartService == false) {
            services << QBluetoothUuid::ServiceClassUuid::HeartRate;
        }

        if (echelon) {
            services << QBluetoothUuid(QStringLiteral("0bf669f0-45f2-11e7-9598-0800200c9a66"));
        }

        /*services << ((QBluetoothUuid::ServiceClassUuid)0xFF00);
        services << QBluetoothUuid::ServiceClassUuid::DeviceInformation;*/

        advertisingData.setServices(services);
        //! [Advertising Data]

        // Add Device Information Service. When emulating an Echelon treadmill we report Echelon-branded
        // values (and a Model Number) so the GATT layout matches the real Stride.
        QLowEnergyCharacteristicData manufacturerNameChar;
        manufacturerNameChar.setUuid(QBluetoothUuid::CharacteristicType::ManufacturerNameString);
        manufacturerNameChar.setProperties(QLowEnergyCharacteristic::Read);
        manufacturerNameChar.setValue(echelon ? QByteArray("Echelon") : QByteArray("Wahoo Fitness"));

        QLowEnergyCharacteristicData firmwareRevChar;
        firmwareRevChar.setUuid(QBluetoothUuid::CharacteristicType::FirmwareRevisionString);
        firmwareRevChar.setProperties(QLowEnergyCharacteristic::Read);
        firmwareRevChar.setValue(echelon ? QByteArray("1.0.0") : QByteArray("1.0.11"));

        QLowEnergyCharacteristicData hardwareRevChar;
        hardwareRevChar.setUuid(QBluetoothUuid::CharacteristicType::HardwareRevisionString);
        hardwareRevChar.setProperties(QLowEnergyCharacteristic::Read);
        hardwareRevChar.setValue(echelon ? QByteArray("1.0") : QByteArray("1"));

        QLowEnergyCharacteristicData modelNumberChar;
        modelNumberChar.setUuid(QBluetoothUuid::CharacteristicType::ModelNumberString);
        modelNumberChar.setProperties(QLowEnergyCharacteristic::Read);
        modelNumberChar.setValue(echelonAdvertisingName.toUtf8());

        // Create Device Information Service
        serviceDataDIS.setType(QLowEnergyServiceData::ServiceTypePrimary);
        serviceDataDIS.setUuid(QBluetoothUuid::ServiceClassUuid::DeviceInformation);
        serviceDataDIS.addCharacteristic(manufacturerNameChar);
        if (echelon) {
            serviceDataDIS.addCharacteristic(modelNumberChar);
        }
        serviceDataDIS.addCharacteristic(firmwareRevChar);
        serviceDataDIS.addCharacteristic(hardwareRevChar);

        // Create Wahoo Run Service        
        serviceDataWahoo.setType(QLowEnergyServiceData::ServiceTypePrimary);
        serviceDataWahoo.setUuid(QBluetoothUuid(QString("A026EE0E-0A7D-4AB3-97FA-F1500F9FEB8B")));

        // Add Wahoo Run Notify Characteristic
        QLowEnergyCharacteristicData wahooNotifyChar;
        wahooNotifyChar.setUuid(QBluetoothUuid(QString("A026E03D-0A7D-4AB3-97FA-F1500F9FEB8B")));
        wahooNotifyChar.setProperties(QLowEnergyCharacteristic::Read |
                                    QLowEnergyCharacteristic::WriteNoResponse |
                                    QLowEnergyCharacteristic::Notify);
        const QLowEnergyDescriptorData wahooNotifyConfig(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                        QByteArray(2, 0));
        wahooNotifyChar.addDescriptor(wahooNotifyConfig);

        // Add Wahoo Run Write Characteristic
        QLowEnergyCharacteristicData wahooWriteChar;
        wahooWriteChar.setUuid(QBluetoothUuid(QString("A026E03E-0A7D-4AB3-97FA-F1500F9FEB8B")));
        wahooWriteChar.setProperties(QLowEnergyCharacteristic::WriteNoResponse |
                                   QLowEnergyCharacteristic::Indicate);
        const QLowEnergyDescriptorData wahooWriteConfig(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                       QByteArray(2, 0));
        wahooWriteChar.addDescriptor(wahooWriteConfig);

        serviceDataWahoo.addCharacteristic(wahooNotifyChar);
        serviceDataWahoo.addCharacteristic(wahooWriteChar);

        if (echelon) {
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

            // The real Echelon Stride runs on a Nordic chip and also exposes the Nordic Secure DFU service
            // (0xFE59). We replicate it for GATT parity only; QZ does not implement firmware flashing, so it
            // intentionally has no handler. The Device Information service (0x180A) is already provided above.
            QLowEnergyCharacteristicData dfuButtonless;
            dfuButtonless.setUuid(QBluetoothUuid(QStringLiteral("8ec90003-f315-4f60-9fb8-838830daea50")));
            dfuButtonless.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
            dfuButtonless.addDescriptor(QLowEnergyDescriptorData(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                                 QByteArray::fromHex("0000")));

            serviceDataEchelonDFU.setType(QLowEnergyServiceData::ServiceTypePrimary);
            serviceDataEchelonDFU.setUuid(QBluetoothUuid(QStringLiteral("0000fe59-0000-1000-8000-00805f9b34fb")));
            serviceDataEchelonDFU.addCharacteristic(dfuButtonless);
        }

        //! [Service Data]
        if (ftmsServiceEnable()) {
            QLowEnergyCharacteristicData charData;
            charData.setUuid((QBluetoothUuid::CharacteristicType)0x2ACC);  // FitnessMachineFeatureCharacteristicUuid
            QByteArray value;
            value.append(0x08);
            value.append((char)0x14);  // heart rate and elapsed time
            value.append((char)0x00);
            value.append((char)0x00);
            value.append((char)0x00);
            value.append((char)0x00);
            value.append((char)0x00);
            value.append((char)0x00);
            if (forwardControlPointWrites) {
                value = QByteArray::fromHex("0d14000003000000");
                if (bike_cadence_sensor)
                    value[0] = 0x0c;
            }
            charData.setValue(value);
            charData.setProperties(QLowEnergyCharacteristic::Read);

            /*    const QLowEnergyDescriptorData clientConfig(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                               QByteArray(2, 0));
           charData.addDescriptor(clientConfig);*/

               QLowEnergyCharacteristicData charData2;
               if (ftmsTreadmillEnable()) {
                   charData2.setUuid((QBluetoothUuid::CharacteristicType)0x2ACD); // TreadmillDataCharacteristicUuid
                   charData2.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
                   QByteArray descriptor;
                   descriptor.append((char)0x01);
                   descriptor.append((char)0x00);
                   const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                                descriptor);
                   charData2.addDescriptor(clientConfig2);
               }

               QLowEnergyCharacteristicData charData3;
               charData3.setUuid((QBluetoothUuid::CharacteristicType)0x2AD9); // Fitness Machine Control Point
               charData3.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
               const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                             QByteArray(2, 0));
               charData3.addDescriptor(cpClientConfig);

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

               // indoor bike in order to exploit a zwift bug that allows treadmill to get the incline values
               QLowEnergyCharacteristicData charDataFIT7;
               charDataFIT7.setUuid((QBluetoothUuid::CharacteristicType)0x2AD2); // indoor bike
               charDataFIT7.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
               QByteArray descriptor7;
               descriptor7.append((char)0x01);
               descriptor7.append((char)0x00);
               const QLowEnergyDescriptorData clientConfig7(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                            descriptor7);
               charDataFIT7.addDescriptor(clientConfig7);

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

               serviceDataFTMS.setType(QLowEnergyServiceData::ServiceTypePrimary);
               serviceDataFTMS.setUuid((QBluetoothUuid::ServiceClassUuid)0x1826); // FitnessMachineServiceUuid
               serviceDataFTMS.addCharacteristic(charData);
               if (ftmsTreadmillEnable())
                   serviceDataFTMS.addCharacteristic(charData2);
               serviceDataFTMS.addCharacteristic(charData3);
               serviceDataFTMS.addCharacteristic(charDataFIT5);
               serviceDataFTMS.addCharacteristic(charDataFIT6);
               serviceDataFTMS.addCharacteristic(charDataFIT7);
               serviceDataFTMS.addCharacteristic(charDataFIT2);
               if (forwardControlPointWrites) {
                   QLowEnergyCharacteristicData speedRange;
                   speedRange.setUuid(QBluetoothUuid((quint16)0x2AD4));
                   speedRange.setProperties(QLowEnergyCharacteristic::Read);
                   speedRange.setValue(control.speedRange);
                   serviceDataFTMS.addCharacteristic(speedRange);
                   QLowEnergyCharacteristicData inclineRange;
                   inclineRange.setUuid(QBluetoothUuid((quint16)0x2AD5));
                   inclineRange.setProperties(QLowEnergyCharacteristic::Read);
                   inclineRange.setValue(control.inclineRange);
                   serviceDataFTMS.addCharacteristic(inclineRange);
               }
           }

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        qDebug() << "Raspberry workaround for sending metrics to the peloton app";
        QLowEnergyCharacteristicData charDataFIT;
        charDataFIT.setUuid((QBluetoothUuid::CharacteristicType)0x2A00); 
        QByteArray valueFIT;
        valueFIT.append((char)'K'); // average speed, cadence and resistance level supported
        valueFIT.append((char)'I'); // heart rate and elapsed time
        valueFIT.append((char)'C');
        valueFIT.append((char)'K');
        valueFIT.append((char)'R'); // resistance and power target supported
        valueFIT.append((char)' '); // indoor simulation, wheel and spin down supported
        valueFIT.append((char)'R');
        valueFIT.append((char)'U');
        valueFIT.append((char)'N');
        valueFIT.append((char)0x00);
        charDataFIT.setValue(valueFIT);
        charDataFIT.setProperties(QLowEnergyCharacteristic::Read);

        QLowEnergyCharacteristicData charDataFIT2;
        charDataFIT2.setUuid((QBluetoothUuid::CharacteristicType)0x2A01);
        QByteArray valueFIT2;
        valueFIT2.append((char)0x00);
        charDataFIT2.setValue(valueFIT2);
        charDataFIT2.setProperties(QLowEnergyCharacteristic::Read);

        genericAccessServerData.setUuid((QBluetoothUuid::ServiceClassUuid)0x1800);
        genericAccessServerData.addCharacteristic(charDataFIT);
        genericAccessServerData.addCharacteristic(charDataFIT2);

        QLowEnergyCharacteristicData charDataFIT3;
        charDataFIT3.setUuid((QBluetoothUuid::CharacteristicType)0x2A05);
        charDataFIT3.setProperties(QLowEnergyCharacteristic::Indicate);
        QByteArray descriptor33;
        descriptor33.append((char)0x02);
        descriptor33.append((char)0x00);
        const QLowEnergyDescriptorData clientConfig43(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                        descriptor33);
        charDataFIT3.addDescriptor(clientConfig43);

        genericAttributeServiceData.setUuid((QBluetoothUuid::ServiceClassUuid)0x1801);
        genericAttributeServiceData.addCharacteristic(charDataFIT3);
#endif              

           if (RSCEnable()) {
               QLowEnergyCharacteristicData charData;
               charData.setUuid(QBluetoothUuid::CharacteristicType::RSCFeature);
               charData.setProperties(QLowEnergyCharacteristic::Read);
               QByteArray value;
               // Total Distance Measurement Supported, plus Walking or Running Status for a Garmin foot pod
               value.append((char)(garminFootPod() ? 0x06 : 0x02));
               value.append((char)0x00);
               charData.setValue(value);

               QLowEnergyCharacteristicData charData2;
               charData2.setUuid(QBluetoothUuid::CharacteristicType::SensorLocation);
               charData2.setProperties(QLowEnergyCharacteristic::Read);
               QByteArray valueLocaltion;
               valueLocaltion.append((char)1); // Top of shoe
               charData2.setValue(valueLocaltion);
               /*const QLowEnergyDescriptorData clientConfig2(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                           QByteArray(2, 0));
               charData2.addDescriptor(clientConfig2);*/

               QLowEnergyCharacteristicData charData3;
               charData3.setUuid(QBluetoothUuid::CharacteristicType::RSCMeasurement);
               charData3.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Notify);
               charData3.setValue(valueLocaltion);
               QByteArray descriptor;
               descriptor.append((char)0x01);
               descriptor.append((char)0x00);
               const QLowEnergyDescriptorData clientConfig4(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration, descriptor);
               charData3.addDescriptor(clientConfig4);

               QLowEnergyCharacteristicData charData4;
               charData4.setUuid(QBluetoothUuid::CharacteristicType::SCControlPoint);
               charData4.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
               const QLowEnergyDescriptorData cpClientConfig(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                             QByteArray(2, 0));
               charData4.addDescriptor(cpClientConfig);

               serviceDataRSC.setType(QLowEnergyServiceData::ServiceTypePrimary);
               serviceDataRSC.setUuid(QBluetoothUuid::ServiceClassUuid::RunningSpeedAndCadence);
               serviceDataRSC.addCharacteristic(charData);
               serviceDataRSC.addCharacteristic(charData3);
               serviceDataRSC.addCharacteristic(charData2);
               serviceDataRSC.addCharacteristic(charData4);
           }
           //! [Service Data]

           if (noHeartService == false) {
               QLowEnergyCharacteristicData charDataHR;
               charDataHR.setUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement);
               charDataHR.setValue(QByteArray(2, 0));
               charDataHR.setProperties(QLowEnergyCharacteristic::Notify);
                const QLowEnergyDescriptorData clientConfigHR(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration,
                                                              QByteArray(2, 0));
                charDataHR.addDescriptor(clientConfigHR);

                serviceDataHR.setType(QLowEnergyServiceData::ServiceTypePrimary);
                serviceDataHR.setUuid(QBluetoothUuid::ServiceClassUuid::HeartRate);
                serviceDataHR.addCharacteristic(charDataHR);
            }

        m_protocol = echelon       ? QStringLiteral("Echelon")
                     : RSCEnable() ? QStringLiteral("Speed and Cadence")
                                   : QStringLiteral("FTMS");
        m_advertisedName = echelon ? echelonAdvertisingName : nameOnAir(advertisingData.localName());
        // Echelon has the heart rate in echelonWriteStatus(), and treadmillProvider() then leaves the service silent
        m_heartRoute.inData = echelon || (ftmsServiceEnable() && ftmsDataSent(t->deviceType()));
        m_heartRoute.service = !echelon && !noHeartService;
#ifdef Q_OS_ANDROID
        m_heartRoute.advertised = false; // BleAdvertiser.java leaves it out
#endif
        if (settings.value(QZSettings::garmin_bluetooth_compatibility, QZSettings::default_garmin_bluetooth_compatibility).toBool())
            m_garminUse = garminFootPod() ? CurrentSetup::GarminFootPod : CurrentSetup::GarminNotUsed;

        //! [Start Advertising]
        leController = QLowEnergyController::createPeripheral();
        Q_ASSERT(leController);

        if (ftmsServiceEnable())
            serviceFTMS = leController->addService(serviceDataFTMS);
        QThread::msleep(100);
        
        if (RSCEnable())
            serviceRSC = leController->addService(serviceDataRSC);
        QThread::msleep(100);
        
#if defined(Q_OS_MACOS)
        // CoreBluetooth reserves Device Information (180A); adding it prevents
        // the M5 virtual peripheral from starting advertising on macOS.
        if (!forwardControlPointWrites)
#endif
            serviceDIS = leController->addService(serviceDataDIS);
        QThread::msleep(100);
        
        if (!echelon) {
            serviceWahoo = leController->addService(serviceDataWahoo);
        }

        if (echelon) {
            serviceEchelon = leController->addService(serviceDataEchelon);
            QThread::msleep(100);
            serviceEchelonDFU = leController->addService(serviceDataEchelonDFU);
        }
        QThread::msleep(100);

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        genericAccessServer = leController->addService(genericAccessServerData);
        genericAttributeService = leController->addService(genericAttributeServiceData);
#endif          
        
        if (noHeartService == false) {
            serviceHR = leController->addService(serviceDataHR);
        }
        followApps({serviceFTMS, serviceRSC, serviceWahoo, serviceEchelon, serviceEchelonDFU, serviceHR});

        if (serviceFTMS)
            QObject::connect(serviceFTMS, &QLowEnergyService::characteristicChanged, this,
                             &virtualtreadmill::characteristicChanged);

        if (serviceWahoo)
            QObject::connect(serviceWahoo, &QLowEnergyService::characteristicChanged, this,
                             &virtualtreadmill::wahooCharacteristicChanged);

        if (serviceEchelon) {
            QObject::connect(serviceEchelon, &QLowEnergyService::characteristicChanged, this,
                             &virtualtreadmill::characteristicChanged);
        }

        bool bluetooth_relaxed =
            settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();
        QLowEnergyAdvertisingParameters pars = QLowEnergyAdvertisingParameters();
        if (!bluetooth_relaxed) {
#if !defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
            pars.setInterval(100, 100);
#endif            
        }  

#ifdef Q_OS_ANDROID
        QJniObject context = QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", "getContext", "()Landroid/content/Context;");
        if (echelon) {
            QJniObject::callStaticMethod<void>(
                "org/cagnulen/qdomyoszwift/BleAdvertiser", "startAdvertisingEchelon",
                "(Landroid/content/Context;Ljava/lang/String;)V", context.object(),
                QJniObject::fromString(echelonAdvertisingName).object<jstring>());
        } else {
            QJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                     garminFootPod() ? "startAdvertisingFootPod"
                                                                     : "startAdvertisingTreadmill",
                                                     "(Landroid/content/Context;)V",
                                                     context.object());
        }

#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        pars.setInterval(30, 50);
        leController->startAdvertising(pars, advertisingData);
#else
        leController->startAdvertising(pars, advertisingData, advertisingData);
#endif
        //! [Start Advertising]

        QObject::connect(leController, &QLowEnergyController::disconnected, this, &virtualtreadmill::reconnect);
    }

    QObject::connect(&treadmillTimer, &QTimer::timeout, this, &virtualtreadmill::treadmillProvider);
    if (settings.value(QZSettings::race_mode, QZSettings::default_race_mode).toBool())
        treadmillTimer.start(100ms);
    else
        treadmillTimer.start(1s);
}

// The next virtual device starts its own advertising and server: the ones of this device must not stay on air
virtualtreadmill::~virtualtreadmill() {
    treadmillTimer.stop();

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

void virtualtreadmill::characteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                                const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicChanged ") + QString::number(characteristic.uuid().toUInt16()) +
                    QStringLiteral(" ") << newValue.toHex(' ');
    QByteArray reply;

    switch (characteristic.uuid().toUInt16()) {
    case 0x2AD9: // Fitness Machine Control Point
        if (writeP2AD9->writeProcess(0x2AD9, newValue, reply) == CP_OK) {

            QLowEnergyCharacteristic characteristic =
                serviceFTMS->characteristic((QBluetoothUuid::CharacteristicType)0x2AD9);
            Q_ASSERT(characteristic.isValid());
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual treadmill not connected");
    
                return;
            }
            try {
                qDebug() << QStringLiteral("virtualtreadmill::writeCharacteristic ") + serviceFTMS->serviceName() +
                                QStringLiteral(" ") + characteristic.name() + QStringLiteral(" ") + reply.toHex(' ');
                serviceFTMS->writeCharacteristic(characteristic, reply); // Potentially causes notification.
            } catch (...) {
                qDebug() << QStringLiteral("virtual treadmill error!");
            }
        }
        break;
    }

    if (characteristic.uuid() == QBluetoothUuid(QStringLiteral("0bf669f2-45f2-11e7-9598-0800200c9a66")) &&
        serviceEchelon && newValue.length() > 3) {
        // When QZ is backed by a real Echelon treadmill, forward the app payload to the treadmill and let
        // the treadmill's own notifications be mirrored back to the client (firmware unlock passthrough).
        if (auto *realEchelon = dynamic_cast<echelonstride *>(treadMill); realEchelon && realEchelon->connected()) {
            realEchelon->proxyVirtualTreadmillCommand(newValue);
            return;
        }

        // Otherwise (fake treadmill / no real Echelon hardware) answer the handshake synthetically, exactly
        // like the real Echelon Stride does in the HCI snoop traces.
        QLowEnergyCharacteristic notify1 =
            serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f3-45f2-11e7-9598-0800200c9a66")));
        QLowEnergyCharacteristic notify2 =
            serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));

        if (notify1.isValid() && leController->state() == QLowEnergyController::ConnectedState) {
            const uint8_t command = static_cast<uint8_t>(newValue.at(1));
            if (command == 0xA1) {
                writeEchelonCharacteristic(notify1, QByteArray::fromHex("f0a1072064009606ff01b8"));
                echelonWriteStatus();
                echelonInitDone = true;
            } else if (command == 0xA3) {
                writeEchelonCharacteristic(notify1, QByteArray::fromHex("f0a3070c00271001f400d2"));
            } else if (command == 0xA4) {
                writeEchelonCharacteristic(notify1, QByteArray::fromHex("f0a4010095"));
            } else if (command == 0xA5) {
                writeEchelonCharacteristic(notify1, QByteArray::fromHex("f0a5010ea4"));
            } else if (command == 0xB0 && static_cast<uint8_t>(newValue.at(3)) == 0x00) {
                if (auto *treadmillDevice = qobject_cast<treadmill *>(treadMill)) {
                    treadmillDevice->stop(false);
                }
                writeEchelonCharacteristic(notify2, QByteArray::fromHex("f0d00100c1"));
                echelonWriteRunningState();
            } else if (command == 0xB0 && notify2.isValid()) {
                if (auto *treadmillDevice = qobject_cast<treadmill *>(treadMill)) {
                    treadmillDevice->start();
                }
                writeEchelonCharacteristic(notify2, QByteArray::fromHex("f0d00100c1"));
                writeEchelonCharacteristic(notify2, QByteArray::fromHex("f0d00111d2"));
                echelonWriteRunningState();
            } else if (command == 0xA0) {
                // keep-alive echo
                writeEchelonCharacteristic(notify1, newValue);
            } else if (command == 0xD3 && newValue.length() >= 6) {
                // The Echelon app drives the Stride speed: f0 d3 02 <speed_hi> <speed_lo> (mm/s, /1000 = km/h).
                if (auto *treadmillDevice = qobject_cast<treadmill *>(treadMill)) {
                    const uint16_t rawSpeed =
                        (static_cast<uint8_t>(newValue.at(3)) << 8) | static_cast<uint8_t>(newValue.at(4));
                    treadmillDevice->changeSpeed(static_cast<double>(rawSpeed) / 1000.0);
                }
            } else if (command == 0xD2 && newValue.length() >= 5) {
                // The Echelon app drives the Stride inclination: f0 d2 01 <inclination>.
                if (auto *treadmillDevice = qobject_cast<treadmill *>(treadMill)) {
                    const double inclination = static_cast<uint8_t>(newValue.at(3));
                    treadmillDevice->changeInclination(inclination, inclination);
                }
            }
        }
    }
}

void virtualtreadmill::relayEchelonPacket(const QBluetoothUuid &sourceUuid, const QByteArray &value) {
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
        qDebug() << QStringLiteral("virtual echelon treadmill target characteristic is invalid");
        return;
    }

    writeEchelonCharacteristic(targetCharacteristic, value);
}

bool virtualtreadmill::isEchelonVirtualEnabled() const {
    QSettings settings;
    return settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
}

void virtualtreadmill::writeEchelonCharacteristic(const QLowEnergyCharacteristic &characteristic,
                                                  const QByteArray &value) {
    if (!serviceEchelon || !characteristic.isValid() || !leController ||
        leController->state() != QLowEnergyController::ConnectedState) {
        return;
    }

    try {
        serviceEchelon->writeCharacteristic(characteristic, value);
    } catch (...) {
        qDebug() << QStringLiteral("virtualtreadmill echelon error!");
    }
}

void virtualtreadmill::echelonWriteStatus() {
    if (!serviceEchelon) {
        return;
    }

    QLowEnergyCharacteristic characteristic =
        serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    if (!characteristic.isValid()) {
        return;
    }

    const QTime elapsed = treadMill->elapsedTime();
    const uint16_t elapsedSeconds = static_cast<uint16_t>(
        (elapsed.hour() * 3600) + (elapsed.minute() * 60) + elapsed.second());
    const uint32_t distanceMeters = qRound(static_cast<treadmill *>(treadMill)->odometerFromStartup() * 1000.0);
    const uint16_t calories = static_cast<uint16_t>(static_cast<treadmill *>(treadMill)->calories().value());
    const uint8_t heartRate = static_cast<uint8_t>(static_cast<treadmill *>(treadMill)->currentHeart().value());

    writeEchelonCharacteristic(characteristic, echelonPacket({
                                                   0xf0,
                                                   0xd1,
                                                   0x09,
                                                   static_cast<uint8_t>(elapsedSeconds >> 8),
                                                   static_cast<uint8_t>(elapsedSeconds),
                                                   static_cast<uint8_t>(distanceMeters >> 24),
                                                   static_cast<uint8_t>(distanceMeters >> 16),
                                                   static_cast<uint8_t>(distanceMeters >> 8),
                                                   static_cast<uint8_t>(distanceMeters),
                                                   static_cast<uint8_t>(calories >> 8),
                                                   static_cast<uint8_t>(calories),
                                                   heartRate,
                                               }));
}

void virtualtreadmill::echelonWriteSpeed() {
    if (!serviceEchelon) {
        return;
    }

    // Stream the speed on every tick (the real Stride streams d3 continuously); the app needs it to show
    // the current speed, not only on change.
    const qint32 speedValue = qRound(static_cast<treadmill *>(treadMill)->currentSpeed().value() * 1000.0);

    QLowEnergyCharacteristic characteristic =
        serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    if (!characteristic.isValid()) {
        return;
    }

    writeEchelonCharacteristic(characteristic, echelonPacket({
                                                   0xf0,
                                                   0xd3,
                                                   0x02,
                                                   static_cast<uint8_t>((speedValue >> 8) & 0xff),
                                                   static_cast<uint8_t>(speedValue & 0xff),
                                               }));
    echelonLastSpeed = speedValue;
}

void virtualtreadmill::echelonWriteInclination() {
    if (!serviceEchelon) {
        return;
    }

    // Stream the inclination on every tick so the app always shows the current value.
    const int inclinationValue = qRound(static_cast<treadmill *>(treadMill)->currentInclination().value());

    QLowEnergyCharacteristic characteristic =
        serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    if (!characteristic.isValid()) {
        return;
    }

    writeEchelonCharacteristic(characteristic, echelonPacket({
                                                   0xf0,
                                                   0xd2,
                                                   0x01,
                                                   static_cast<uint8_t>(qBound(0, inclinationValue, 255)),
                                               }));
    echelonLastInclination = inclinationValue;
}

void virtualtreadmill::echelonWriteRunningState() {
    if (!serviceEchelon) {
        return;
    }

    const bool running = static_cast<treadmill *>(treadMill)->currentSpeed().value() > 0.0;
    if (echelonLastRunning == running) {
        return;
    }

    QLowEnergyCharacteristic characteristic =
        serviceEchelon->characteristic(QBluetoothUuid(QStringLiteral("0bf669f4-45f2-11e7-9598-0800200c9a66")));
    if (!characteristic.isValid()) {
        return;
    }

    writeEchelonCharacteristic(characteristic, echelonPacket({
                                                   0xf0,
                                                   0xd5,
                                                   0x01,
                                                   static_cast<uint8_t>(running ? 0x02 : 0x01),
                                               }));
    echelonLastRunning = running;
}

void virtualtreadmill::slopeChanged() {
    lastSlopeChanged = QDateTime::currentSecsSinceEpoch();
    
    if (treadMill && treadMill->autoResistance())
        m_autoInclinationEnabled = true;
    else
        m_autoInclinationEnabled = false;

}

void virtualtreadmill::wahooCharacteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                                const QByteArray &newValue) {
    qDebug() << "Wahoo characteristic changed: " << characteristic.uuid().toString()
             << " value: " << newValue.toHex(' ');
    
    // Handle Wahoo characteristic changes here
    if (characteristic.uuid() == QBluetoothUuid(QString("A026E03D-0A7D-4AB3-97FA-F1500F9FEB8B"))) {
        // Handle notify characteristic
    } else if (characteristic.uuid() == QBluetoothUuid(QString("A026E03E-0A7D-4AB3-97FA-F1500F9FEB8B"))) {
        if(newValue.length() >= 3) {
              if(newValue.at(0) == 0x11) {
                  int16_t slope = (((uint8_t)newValue.at(1)) + (newValue.at(2) << 8));
                  writeP2AD9->changeSlope(slope, 0, 0);
              }
          }
    }
}

void virtualtreadmill::reconnect() {
    QSettings settings;
    bool bluetooth_relaxed =
        settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();

    if (bluetooth_relaxed) {
        return;
    }

#if defined(Q_OS_MACOS)
    if (forwardControlPointWrites) {
        // Qt's CoreBluetooth backend retains local services and handles when a
        // central unsubscribes. Re-adding them breaks subsequent notifications.
        leController->startAdvertising(QLowEnergyAdvertisingParameters(), advertisingData, advertisingData);
        return;
    }
#endif

    qDebug() << "virtualtreadmill reconnect " << treadMill->connected();
    
    if (ftmsServiceEnable()) {
        serviceFTMS = leController->addService(serviceDataFTMS);
        // the commands of an app come to the new service only
        if (serviceFTMS)
            QObject::connect(serviceFTMS, &QLowEnergyService::characteristicChanged, this,
                             &virtualtreadmill::characteristicChanged);
    }
    QThread::msleep(100);
    
    if (RSCEnable())
        serviceRSC = leController->addService(serviceDataRSC);
    QThread::msleep(100);
    
    serviceDIS = leController->addService(serviceDataDIS);
    QThread::msleep(100);
    
    const bool echelon =
        settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
    if (!echelon) {
        serviceWahoo = leController->addService(serviceDataWahoo);
        if (serviceWahoo)
            QObject::connect(serviceWahoo, &QLowEnergyService::characteristicChanged, this,
                             &virtualtreadmill::wahooCharacteristicChanged);
        QThread::msleep(100);
    }

    if (!serviceDataEchelon.characteristics().isEmpty()) {
        serviceEchelon = leController->addService(serviceDataEchelon);
        if (serviceEchelon) {
            QObject::connect(serviceEchelon, &QLowEnergyService::characteristicChanged, this,
                             &virtualtreadmill::characteristicChanged);
        }
        QThread::msleep(100);
        if (!serviceDataEchelonDFU.characteristics().isEmpty()) {
            serviceEchelonDFU = leController->addService(serviceDataEchelonDFU);
            QThread::msleep(100);
        }
    }

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    genericAccessServer = leController->addService(genericAccessServerData);
    genericAttributeService = leController->addService(genericAttributeServiceData);
#endif      
    
    if (noHeartService == false) {
        serviceHR = leController->addService(serviceDataHR);
    }
    followApps({serviceFTMS, serviceRSC, serviceWahoo, serviceEchelon, serviceEchelonDFU, serviceHR});

    QLowEnergyAdvertisingParameters pars;
    pars.setInterval(100, 100);

    if (serviceFTMS || serviceRSC || serviceWahoo || serviceEchelon) {
#ifdef Q_OS_ANDROID
        QJniObject context = QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", "getContext", "()Landroid/content/Context;");
        if (echelon) {
            const QString echelonAdvertisingName =
                !treadMill->bluetoothDevice.name().isEmpty() ? treadMill->bluetoothDevice.name()
                                                             : QStringLiteral("STRIDE40SPT-000269");
            QJniObject::callStaticMethod<void>(
                "org/cagnulen/qdomyoszwift/BleAdvertiser", "startAdvertisingEchelon",
                "(Landroid/content/Context;Ljava/lang/String;)V", context.object(),
                QJniObject::fromString(echelonAdvertisingName).object<jstring>());
        } else {
            QJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/BleAdvertiser",
                                                     garminFootPod() ? "startAdvertisingFootPod"
                                                                     : "startAdvertisingTreadmill",
                                                     "(Landroid/content/Context;)V",
                                                     context.object());
        }
#else
        leController->startAdvertising(pars, advertisingData, advertisingData);
#endif
    }
}


void virtualtreadmill::treadmillProvider() {
    const uint64_t slopeTimeoutSecs = 30;
    QSettings settings;
    bool bike_cadence_sensor = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    const bool echelon = isEchelonVirtualEnabled();

    if ((uint64_t)QDateTime::currentSecsSinceEpoch() > lastSlopeChanged + slopeTimeoutSecs)
        m_autoInclinationEnabled = false;

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool double_cadence = settings
                              .value(QZSettings::powr_sensor_running_cadence_double,
                                     QZSettings::default_powr_sensor_running_cadence_double)
                              .toBool();
    double cadence_multiplier = 2.0;
    if (double_cadence)
        cadence_multiplier = 1.0;

    if (h) {
        bool real_inclination_to_virtual_treamill_bridge = settings.value(QZSettings::real_inclination_to_virtual_treamill_bridge, QZSettings::default_real_inclination_to_virtual_treamill_bridge).toBool();
        double inclination = treadMill->currentInclination().value();
        if(real_inclination_to_virtual_treamill_bridge) {
              double offset = settings.value(QZSettings::zwift_inclination_offset,
                                             QZSettings::default_zwift_inclination_offset).toDouble();
              double gain = settings.value(QZSettings::zwift_inclination_gain,
                                           QZSettings::default_zwift_inclination_gain).toDouble();
              inclination -= offset;
              inclination /= gain;
        }
    uint16_t normalizeSpeed = (uint16_t)qRound(treadMill->currentSpeed().value() * 100);

    // really connected to a device
    //if (h->virtualtreadmill_updateFTMS(
    //        normalizeSpeed, 0, (uint16_t)((treadmill *)treadMill)->currentCadence().value() * cadence_multiplier,
    //        (uint16_t)((treadmill *)treadMill)->wattsMetric().value(),
    //        inclination * 10, (uint64_t)(((treadmill *)treadMill)->odometer() * 1000.0))) {
    //    h->virtualtreadmill_setHeartRate(((treadmill *)treadMill)->currentHeart().value());

    uint16_t swiftSpeed = normalizeSpeed;
    uint16_t swiftCadence = (uint16_t)(((treadmill *)treadMill)->currentCadence().value() * cadence_multiplier);
    uint8_t swiftResistance = 0;
    uint16_t swiftWatt = (uint16_t)((treadmill *)treadMill)->wattsMetricforUI();
    uint16_t swiftInclination = forwardControlPointWrites
        ? static_cast<uint16_t>(static_cast<int16_t>(qRound(inclination * 10.0)))
        : (uint16_t)(inclination * 10.0);
    uint64_t swiftDistance = bike_cadence_sensor ?
        (uint64_t)(((treadmill *)treadMill)->odometer() * 1000.0) :  // old behavior
        (uint64_t)(((treadmill *)treadMill)->odometerFromStartup() * 1000.0);  // new behavior
    uint16_t swiftCalories = ((treadmill *)treadMill)->calories().value();
    qint32 swiftSteps = ((treadmill *)treadMill)->currentStepCount().value();

    // Calculate Elapsed Time to pass
    QTime swift_elapsed = treadMill->elapsedTime();
    double swift_elapsed_seconds_double = (double)swift_elapsed.hour() * 3600.0 +
                                          (double)swift_elapsed.minute() * 60.0 +
                                          (double)swift_elapsed.second() +
                                          (double)swift_elapsed.msec() / 1000.0;
    uint16_t swiftElapsedTimeSeconds = (uint16_t)qRound(swift_elapsed_seconds_double);

    const bool nativeClientConnected = h->virtualtreadmill_updateFTMS(
        swiftSpeed, swiftResistance, swiftCadence, swiftWatt, swiftInclination, swiftDistance,
        ((treadmill *)treadMill)->elevationGain().value(), swiftCalories, swiftSteps,
        swiftElapsedTimeSeconds, static_cast<uint8_t>(treadMill->deviceType()));

    if (forwardControlPointWrites) {
        h->virtualtreadmill_setHeartRate(((treadmill *)treadMill)->currentHeart().value());
        if (!treadMill->connected()) {
            clearControlPointWrites();
            return;
        }
        for (QByteArray command = h->virtualtreadmill_takeControlPointWrite(); !command.isEmpty();
             command = h->virtualtreadmill_takeControlPointWrite()) {
            QByteArray reply;
            writeP2AD9->writeProcess(0x2AD9, command, reply);
        }
        return;
    }

    if (nativeClientConnected) {
        h->virtualtreadmill_setHeartRate(((treadmill *)treadMill)->currentHeart().value());

        lastSlopeChanged = h->virtualtreadmill_lastChangeCurrentSlope();

        if ((uint64_t)QDateTime::currentSecsSinceEpoch() < lastSlopeChanged + slopeTimeoutSecs)
            writeP2AD9->changeSlope(h->virtualtreadmill_getCurrentSlope(), 0, 0);
        
        // Treat FTMS speed requests as edge-triggered events. A repeated value sent later
        // must still be honored, but the same request must not be re-applied on every tick.
        uint64_t speedChanged = h->virtualtreadmill_lastChangeRequestedSpeed();
        double requestedSpeed = h->virtualtreadmill_getRequestedSpeed();
        if (speedChanged != 0 && speedChanged != lastSpeedChanged &&
            requestedSpeed > 0 && requestedSpeed != treadMill->currentSpeed().value()) {
            lastSpeedChanged = speedChanged;
            if (treadMill->deviceType() == TREADMILL) {
                ((treadmill *)treadMill)->changeSpeed(requestedSpeed);
                qDebug() << "virtualtreadmill: Applied requested speed from FTMS:" << requestedSpeed;
            }
        } else if (speedChanged != 0 && speedChanged != lastSpeedChanged) {
            lastSpeedChanged = speedChanged;
        }
        }
        return;
    }
#endif
#endif

    if (leController->state() != QLowEnergyController::ConnectedState) {
        qDebug() << QStringLiteral("virtualtreadmill connection error");
        return;
    } else {
        QSettings settings;
        bool bluetooth_relaxed =
            settings.value(QZSettings::bluetooth_relaxed, QZSettings::default_bluetooth_relaxed).toBool();
        if (bluetooth_relaxed) {
            leController->stopAdvertising();
        }
    }

    // In Echelon emulation mode we own the telemetry entirely (status/speed/inclination/running state) and
    // must stream it on every tick. The FTMS/RSC/HR machinery below is for the non-Echelon virtual treadmill
    // and contains early returns that would otherwise short-circuit the Echelon notifications, so handle it
    // here and return.
    if (echelon) {
        if (echelonInitDone && serviceEchelon) {
            echelonWriteStatus();
            echelonWriteRunningState();
            echelonWriteInclination();
            echelonWriteSpeed();
        }
        return;
    }

    QByteArray value;

    if (ftmsServiceEnable()) {
        if (ftmsTreadmillEnable()) {
            value.clear();
            if (notif2ACD->notify(value) == CN_OK) {
                if (!serviceFTMS) {
                    qDebug() << QStringLiteral("service not available");

                    return;
                }

                QLowEnergyCharacteristic characteristic =
                    serviceFTMS->characteristic((QBluetoothUuid::CharacteristicType)0x2ACD);
                Q_ASSERT(characteristic.isValid());
                if (leController->state() != QLowEnergyController::ConnectedState) {
                    qDebug() << QStringLiteral("virtual treadmill not connected");

                    return;
                }
                try {
                    serviceFTMS->writeCharacteristic(characteristic, value); // Potentially causes notification.
                } catch (...) {
                    qDebug() << QStringLiteral("virtualtreadmill error!");
                }
            }
        }
        value.clear();
        if (notif2AD2->notify(value) == CN_OK) {
            if (!serviceFTMS) {
                qDebug() << QStringLiteral("serviceFIT not available");

                return;
            }

            QLowEnergyCharacteristic characteristic =
                serviceFTMS->characteristic((QBluetoothUuid::CharacteristicType)0x2AD2);
            Q_ASSERT(characteristic.isValid());
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual treadmill not connected");

                return;
            }
            try {
                serviceFTMS->writeCharacteristic(characteristic, value); // Potentially causes notification.
            } catch (...) {
                qDebug() << QStringLiteral("virtualtreadmill error!");
            }
        }
    }
    if (RSCEnable()) {
        value.clear();
        if (notif2A53->notify(value) == CN_OK) {
            if (!serviceRSC) {
                qDebug() << QStringLiteral("serviceFIT not available");

                return;
            }

            QLowEnergyCharacteristic characteristic =
                serviceRSC->characteristic(QBluetoothUuid::CharacteristicType::RSCMeasurement);
            Q_ASSERT(characteristic.isValid());
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual treadmill not connected");

                return;
            }
            try {
                serviceRSC->writeCharacteristic(characteristic, value); // Potentially causes notification.
            } catch (...) {
                qDebug() << QStringLiteral("virtualtreadmill error!");
            }
        }
    }

    // characteristic
    //        = service->characteristic((QBluetoothUuid::CharacteristicType)0x2AD9); // Fitness Machine Control Point
    // Q_ASSERT(characteristic.isValid());
    // service->readCharacteristic(characteristic);

    if (noHeartService == false) {
        value.clear();
        if (notif2A37->notify(value) == CN_OK) {
            if (!serviceHR) {
                qDebug() << QStringLiteral("serviceFIT not available");

                return;
            }

            QLowEnergyCharacteristic characteristic =
                serviceHR->characteristic(QBluetoothUuid::CharacteristicType::HeartRateMeasurement);
            Q_ASSERT(characteristic.isValid());
            if (leController->state() != QLowEnergyController::ConnectedState) {
                qDebug() << QStringLiteral("virtual treadmill not connected");

                return;
            }
            try {
                serviceHR->writeCharacteristic(characteristic, value); // Potentially causes notification.
            } catch (...) {
                qDebug() << QStringLiteral("virtualtreadmill error!");
            }
        }
    }
}

bool virtualtreadmill::connected() {
    if (!leController) {
        return false;
    }
    return leController->state() == QLowEnergyController::ConnectedState;
}

// Setup           |  FTMS Service | FTMS Treadmill Data | FTMS Bike | RSC | Heart
// -------------------------------------------------------------------------------
// iOS FTMS        |      X        |          X          |     X     |     |   X
// iOS RSC         |      X        |                     |     X     |  X  |   X
// Android<10 FTMS |      X        |          X          |     X     |     |   X
// Android<10 RSC  |      X        |                     |     X     |  X  |   X
// Android>9 FTMS  |      X        |          X          |     X     |     |
// Android>9 RSC   |               |                     |           |  X  |

bool virtualtreadmill::ftmsServiceEnable() {
    QSettings settings;
    if (settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool()) {
        return false;
    }
    bool cadence = settings.value(QZSettings::run_cadence_sensor, QZSettings::default_run_cadence_sensor).toBool() || garminFootPod();
    if (!cadence)
        return true;
    if (noHeartService == false)
        return true;
    return false;
}

bool virtualtreadmill::ftmsTreadmillEnable() {
    QSettings settings;
    if (settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool()) {
        return false;
    }
    bool cadence = settings.value(QZSettings::run_cadence_sensor, QZSettings::default_run_cadence_sensor).toBool() || garminFootPod();
    if (!cadence)
        return true;
    return false;
}

bool virtualtreadmill::RSCEnable() {
    QSettings settings;
    bool cadence = settings.value(QZSettings::run_cadence_sensor, QZSettings::default_run_cadence_sensor).toBool() || garminFootPod();
    if (cadence)
        return true;
    return false;
}

// A Garmin watch does not accept FTMS as a sensor, but it pairs with RSC as a foot pod.
// Treadmills only: rowers, ellipticals and the other machines that also use the virtual treadmill keep FTMS.
bool virtualtreadmill::garminFootPod() const {
#ifdef Q_OS_ANDROID
    QSettings settings;
    return treadMill->deviceType() == TREADMILL &&
           settings.value(QZSettings::garmin_bluetooth_compatibility, QZSettings::default_garmin_bluetooth_compatibility).toBool() &&
           !settings.value(QZSettings::virtual_device_echelon, QZSettings::default_virtual_device_echelon).toBool();
#else
    return false;
#endif
}

void virtualtreadmill::dirconChangedInclination(double grade, double percentage) {
    Q_UNUSED(grade);
    Q_UNUSED(percentage);
    slopeChanged();
}
