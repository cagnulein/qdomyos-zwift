#include "bluetoothdevicetestsuite.h"
#include "discoveryoptions.h"
#include "bluetooth.h"
#include "bluetoothsignalreceiver.h"
#include "deviceregistry.h"
#include "devicetestdataindex.h"
#include "qzsettings.h"

const QString testUUID = QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002");
QBluetoothUuid uuid{testUUID};

void BluetoothDeviceTestSuite::applyCiSafeRuntimeSettings() {
    this->testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    this->testSettings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    this->testSettings.qsettings.setValue(QZSettings::dircon_yes, false);
}

void BluetoothDeviceTestSuite::tryDetectDevice(bluetooth &bt,
                                                  const QBluetoothDeviceInfo &deviceInfo) const {
    try {
        // It is possible to use an EXPECT_NO_THROW here, but this
        // way is easier to place a breakpoint on the call to bt.deviceDiscovered.
        bt.homeformLoaded = true;
        bt.deviceDiscovered(deviceInfo);
    } catch (...) {
        FAIL() << "Failed to perform device detection.";
    }
}

std::string BluetoothDeviceTestSuite::getTypeName(bluetoothdevice *b) const {
    if(!b) return "nullptr";
    QString name = typeid(*b).name();

    int length = name.length();
    int sum = 0, i=0;
    while(i<length && name[i].isDigit() && sum!=length-i) {
        sum = sum * 10 + name[i].toLatin1()-(char)'0';
        i++;
    }

    if(sum==length-i)
        return name.right(length-i).toStdString();

    return name.toStdString();
}


std::string BluetoothDeviceTestSuite::formatString(std::string format, bluetoothdevice *b) const {

    QString qs = QString(format.c_str());
    QString typeName = this->getTypeName(b).c_str();
    return qs.replace("{typeName}", typeName).toStdString();
}

void BluetoothDeviceTestSuite::testDeviceDetection(const BluetoothDeviceTestData * testData, bluetooth &bt,
                                                      const QBluetoothDeviceInfo &deviceInfo,
                                                  bool expectMatch,
                                                  bool restart,
                                                  const QString& failMessage) const {
    this->testDeviceDetection(testData, bt, deviceInfo, expectMatch, restart, failMessage.toStdString());
}



void BluetoothDeviceTestSuite::testDeviceDetection(const BluetoothDeviceTestData * testData, bluetooth &bt,
                                                  const QBluetoothDeviceInfo &deviceInfo,
                                                  bool expectMatch,
                                                  bool restart,
                                                  const std::string& failMessage) const {

    BluetoothSignalReceiver signalReceiver(bt);

    this->tryDetectDevice(bt, deviceInfo);

    bluetoothdevice * device = bt.device();

    if(expectMatch) {
        std::string formattedFailMessage = this->formatString(failMessage, device);
        EXPECT_TRUE(testData->IsExpectedDevice(device)) << formattedFailMessage;

        EXPECT_EQ(device, signalReceiver.get_device()) << "Connection signal not received";
    } else {
        EXPECT_FALSE(testData->IsExpectedDevice(device)) << this->formatString(failMessage, device);
    }

    if(restart) {
        bt.restart();
        EXPECT_EQ(nullptr, signalReceiver.get_device()) << "Disconnection signal not received";
    }
}

void BluetoothDeviceTestSuite::SetUp() {
    auto testParam = this->GetParam();

    this->testParam = DeviceTestDataIndex::GetTestData(testParam);

    if(!this->testParam)
        GTEST_FAIL() << "Failed to get test data for: " << testParam.toStdString();

    QString skipMessage = nullptr;

    qDebug() << "Got test data";

    if(!this->testParam->IsEnabled())
    {
        QString reason = this->testParam->DisabledReason();
        skipMessage = QString("Device %1 is disabled for testing.").arg(testParam);

        if(reason!=nullptr && reason!="")
            skipMessage = QString("%1 Reason: %2").arg(skipMessage).arg(reason);
    }
    else if(this->testParam->IsSkipped())
    {
        QString reason = this->testParam->SkippedReason();
        skipMessage = QString("Device %1 is skipped for testing.").arg(testParam);

        if(reason!=nullptr && reason!="")
            skipMessage = QString("%1 Reason: %2").arg(skipMessage).arg(reason);
    }

    if(skipMessage!=nullptr)
        GTEST_SKIP() << skipMessage.toStdString();

    qDebug() << "Not disabled or skipped";

    this->testParam->InitializeDevice();

    qDebug() << "Test Data Device Initialization complete";

    this->defaultDiscoveryOptions = discoveryoptions{};
    this->defaultDiscoveryOptions.startDiscovery = false;
    this->defaultDiscoveryOptions.logs = false;

    this->names = this->testParam->NamePatternGroup()->DeviceNames();

    qDebug() << "Got device names";

    EXPECT_GT(this->names.size(), 0) << "No bluetooth names configured for test";

    this->testSettings.activate();
    this->applyCiSafeRuntimeSettings();
    qDebug() << "Test settings activated";
}

void BluetoothDeviceTestSuite::test_deviceDetection(const bool validNames, const bool enablingConfigs) {
    auto testData = this->testParam;

    bluetooth bt(this->defaultDiscoveryOptions);

    auto names = validNames ? testData->NamePatternGroup()->DeviceNames() : testData->NamePatternGroup()->InvalidDeviceNames();

    for(QString deviceName : names)
    {
        QBluetoothDeviceInfo btdi(uuid, deviceName,0);
        DeviceDiscoveryInfo info(btdi);

        auto configurations = testData->ApplyConfigurations(info, enablingConfigs);

        for(size_t i=0; i<configurations.size(); i++){

            DeviceDiscoveryInfo discoveryInfo = configurations[i];
            this->testSettings.loadFrom(discoveryInfo);
            this->applyCiSafeRuntimeSettings();

            QString failMessage = nullptr;

            if(enablingConfigs && validNames)
                failMessage = QString("Failed to detect device for %1 using valid name: \"%2\" and enabling configuration: %3, got a {typeName} instead")
                                      .arg(testData->Name()).arg(deviceName).arg(i);
            else
                failMessage = QString("Created device for %1 using %2valid name: \"%3\" and %4abling configuration: %5, got a {typeName} instead of nullptr")
                                  .arg(testData->Name()).arg(validNames ? "":"in").arg(deviceName).arg(enablingConfigs ? "en":"dis").arg(i);

            this->testDeviceDetection(testData, bt, *discoveryInfo.DeviceInfo(), enablingConfigs && validNames, true, failMessage);

        }
    }
}

std::vector<DeviceDiscoveryInfo> BluetoothDeviceTestSuite::getConfigurations(const BluetoothDeviceTestData *testData, const QString& deviceName, bool enabled) const {
    QBluetoothDeviceInfo btdi(uuid, deviceName,0);
    DeviceDiscoveryInfo info(btdi);
    auto result = testData->ApplyConfigurations(info, enabled);

    if(enabled && result.empty()) {
        result.push_back(DeviceDiscoveryInfo(info));
    }

    return result;
}

bool BluetoothDeviceTestSuite::chainWaitsForAccessory(const QString &deviceName) const {
    const QSettings &settings = this->testSettings.qsettings;
    auto waitsFor = [&](const QString &nameKey, const QString &defaultName, bool usedAsMachine) {
        const QString name = settings.value(nameKey, defaultName).toString();
        return !usedAsMachine && !name.startsWith(QStringLiteral("Disabled")) && name != deviceName;
    };
    auto enabled = [&](const QString &key, bool defaultValue) { return settings.value(key, defaultValue).toBool(); };

    const bool cscAsMachine =
        enabled(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike) ||
        enabled(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill);
    const bool powerAsMachine =
        enabled(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike) ||
        enabled(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill);

    return waitsFor(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name, false) ||
           waitsFor(QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name,
                    enabled(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton)) ||
           waitsFor(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name, cscAsMachine) ||
           waitsFor(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name, powerAsMachine) ||
           waitsFor(QZSettings::elite_rizer_name, QZSettings::default_elite_rizer_name, false) ||
           waitsFor(QZSettings::elite_sterzo_smart_name, QZSettings::default_elite_sterzo_smart_name, false) ||
           enabled(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable) ||
           enabled(QZSettings::zwift_click, QZSettings::default_zwift_click) ||
           enabled(QZSettings::zwift_play, QZSettings::default_zwift_play) ||
           enabled(QZSettings::sram_axs_controller, QZSettings::default_sram_axs_controller) ||
           enabled(QZSettings::shimano_di2_controller, QZSettings::default_shimano_di2_controller) ||
           enabled(QZSettings::cycplus_bc2_controller, QZSettings::default_cycplus_bc2_controller) ||
           enabled(QZSettings::thinkrider_controller, QZSettings::default_thinkrider_controller);
}

void BluetoothDeviceTestSuite::test_registryMatchesDetection(const bool validNames, const bool enablingConfigs) {
    // Chosen in the settings (fake, serial/USB, Wi-Fi/IP, ANT+, iFit ADB), not by a Bluetooth advertisement
    static const QStringList settingsChosenDrivers = {
        QStringLiteral("fakebike"), QStringLiteral("fakeelliptical"), QStringLiteral("fakerower"),
        QStringLiteral("faketreadmill"), QStringLiteral("proformwifibike"), QStringLiteral("proformtelnetbike"),
        QStringLiteral("proformwifitreadmill"), QStringLiteral("computrainerbike"), QStringLiteral("volavausbbike"),
        QStringLiteral("kettlerusbbike"), QStringLiteral("daumbike"), QStringLiteral("freebeatbike"),
        QStringLiteral("csaferower"), QStringLiteral("waterrowerusb"), QStringLiteral("csafeelliptical"),
        QStringLiteral("antbike"), QStringLiteral("android_antbike"), QStringLiteral("trixterxdreambike"),
        QStringLiteral("nordictrackifitadbtreadmill"), QStringLiteral("nordictrackifitadbbike"),
        QStringLiteral("nordictrackifitadbelliptical"), QStringLiteral("nordictrackifitadbrower")};

    auto testData = this->testParam;

    bluetooth bt(this->defaultDiscoveryOptions);

    auto names = validNames ? testData->NamePatternGroup()->DeviceNames() : testData->NamePatternGroup()->InvalidDeviceNames();

    for(QString deviceName : names)
    {
        auto configurations = this->getConfigurations(testData, deviceName, enablingConfigs);

        for(size_t i=0; i<configurations.size(); i++){

            DeviceDiscoveryInfo discoveryInfo = configurations[i];
            this->testSettings.loadFrom(discoveryInfo);
            this->applyCiSafeRuntimeSettings();

            const QBluetoothDeviceInfo deviceInfo = *discoveryInfo.DeviceInfo();
            const DeviceRegistry::Entry *entry = DeviceRegistry::match(deviceInfo);

            this->tryDetectDevice(bt, deviceInfo);
            bluetoothdevice *device = bt.device();
            const std::string detected = this->getTypeName(device);

            const bool skip = settingsChosenDrivers.contains(QString::fromStdString(detected)) ||
                              (!device && this->chainWaitsForAccessory(deviceName));

            if(!skip) {
                const std::string expected = entry ? entry->id.toStdString() : "nullptr";
                const QString where = QString("%1 using %2valid name: \"%3\" and %4abling configuration: %5")
                                          .arg(testData->Name()).arg(validNames ? "" : "in").arg(deviceName)
                                          .arg(enablingConfigs ? "en" : "dis").arg(i);

                bool known = !device;
                for(const DeviceRegistry::Entry &e : DeviceRegistry::entries())
                    known = known || e.id.toStdString() == detected;

                if(!known)
                    ADD_FAILURE() << "DeviceRegistry has no entry for " << detected << " (" << where.toStdString()
                                  << "): add one in src/devices/deviceregistry.cpp at the same place in the order as "
                                     "its branch in bluetooth::deviceDiscovered(), see AGENTS.md";
                else
                    EXPECT_EQ(expected, detected)
                        << "DeviceRegistry::match() and bluetooth::deviceDiscovered() disagree for " << where.toStdString()
                        << ": keep the entries in src/devices/deviceregistry.cpp in step with the chain";

                if(device && entry && expected == detected)
                    EXPECT_EQ(entry->type, device->deviceType()) << "Wrong device type in the DeviceRegistry entry for " << detected;
            }

            bt.restart();
        }
    }
}

void BluetoothDeviceTestSuite::test_deviceDetection_validNames_enabled() {
    this->test_deviceDetection(true, true);
}

void BluetoothDeviceTestSuite::test_deviceDetection_validNames_disabled() {
    this->test_deviceDetection(true, false);
}

void BluetoothDeviceTestSuite::test_deviceDetection_invalidNames_enabled()
{
    this->test_deviceDetection(false, true);
}

void BluetoothDeviceTestSuite::test_deviceDetection_exclusions() {
    auto testData = this->testParam;

    auto exclusionNames = testData->Exclusions();

    if(exclusionNames.size()==0)
        GTEST_SKIP() << "No exclusions defined for this device: " << testData->Name().toStdString();

    bluetooth bt(this->defaultDiscoveryOptions);

    // Test that it doesn't detect this device if its higher priority "namesakes" are already detected.
    for(QString deviceName : this->names)
    {
        // Prefer exclusions that actually collide with the specific bluetooth name being tested.
        std::vector<const BluetoothDeviceTestData*> exclusions;
        std::unordered_set<int> exclusionTypeIds;

        for(auto exclusionName : exclusionNames)
        {
            auto candidate = DeviceTestDataIndex::GetTestData(exclusionName);
            auto typeId = candidate->ExpectedDeviceType();

            if(exclusionTypeIds.count(typeId))
                continue;

            const BluetoothDeviceTestData *selected = candidate;
            for(auto alternativeName : exclusionNames)
            {
                auto alternative = DeviceTestDataIndex::GetTestData(alternativeName);
                if(alternative->ExpectedDeviceType() != typeId)
                    continue;

                if(alternative->NamePatternGroup()->DeviceNames().contains(deviceName)) {
                    selected = alternative;
                    break;
                }
            }

            exclusions.push_back(selected);
            exclusionTypeIds.insert(typeId);
        }

        for(auto exclusion : exclusions) {
            // Get the enabling configurations
            auto enablingConfigurations = this->getConfigurations(testData, deviceName, true);

            for(size_t i=0; i<enablingConfigurations.size(); i++) {
                DeviceDiscoveryInfo enablingDiscoveryInfo = enablingConfigurations[i];

                // get an enabling configuration for the exclusion
                DeviceDiscoveryInfo exclusionDiscoveryInfo(true);

                QString exclusionDeviceName = exclusion->NamePatternGroup()->DeviceNames()[0];

                auto configurationsEnablingTheExclusion = this->getConfigurations(exclusion, exclusionDeviceName, true);

                if(configurationsEnablingTheExclusion.size()>0) {
                    // get a configuration that should enable the detection of the excluding device
                    exclusionDiscoveryInfo = configurationsEnablingTheExclusion[0];
                }
                else
                    GTEST_FAIL() << "There are no enabling configurations for exclusion device \"" << exclusion->Name().toStdString() << "\" using BT name \"" << exclusionDeviceName.toStdString() << "\"";

                this->testSettings.loadFrom(exclusionDiscoveryInfo);
                this->applyCiSafeRuntimeSettings();

                QString failMessage = QString("Failed to create exclusion device: %1, got a {typeName} instead")
                                          .arg(exclusion->Name());
                // try to create the excluding device
                this->testDeviceDetection(exclusion, bt, *exclusionDiscoveryInfo.DeviceInfo(), true, false, failMessage);

                // now configure to have the bluetooth object try, but fail to detect the target device
                this->testSettings.loadFrom(enablingDiscoveryInfo);
                this->applyCiSafeRuntimeSettings();

                failMessage = QString("Detected the %1 from %2 with valid config %3 in spite of exclusion by %4")
                                  .arg(testData->Name()).arg(deviceName).arg(i).arg(exclusion->Name());
                this->testDeviceDetection(testData, bt, *enablingDiscoveryInfo.DeviceInfo(), false, true, failMessage);
            }
        }
    }
}


// Merach T12 uses FitShow even if a FitPlus bike was discovered first.
// This is intentional priority, not an exclusion as for other device families.
class MerachT12PriorityTestSuite : public BluetoothDeviceTestSuite {};

TEST_P(MerachT12PriorityTestSuite, FitShowTakesPriorityOverFitPlus) {
#ifdef Q_OS_WIN
    GTEST_SKIP() << "On Windows bluetooth::deviceDiscovered() makes no second device next to a connected one";
#endif
    const auto *fitPlusData = DeviceTestDataIndex::GetTestData(DeviceIndex::FitPlusVirtufitEtappeX100);
    ASSERT_NE(nullptr, fitPlusData);

    auto fitPlusConfigs = this->getConfigurations(fitPlusData, QStringLiteral("X100-"), true);
    auto merachConfigs = this->getConfigurations(this->testParam, QStringLiteral("mrk-t12-1562"), true);
    ASSERT_FALSE(fitPlusConfigs.empty());
    ASSERT_FALSE(merachConfigs.empty());

    bluetooth bt(this->defaultDiscoveryOptions);

    this->testSettings.loadFrom(fitPlusConfigs[0]);
    this->applyCiSafeRuntimeSettings();
    this->testDeviceDetection(fitPlusData, bt, *fitPlusConfigs[0].DeviceInfo(), true, false,
                              QStringLiteral("FitPlus bike should be detected first"));

    this->testSettings.loadFrom(merachConfigs[0]);
    this->applyCiSafeRuntimeSettings();
    this->testDeviceDetection(this->testParam, bt, *merachConfigs[0].DeviceInfo(), true, true,
                              QStringLiteral("Merach T12 should use FitShow even when FitPlus was detected first"));
}

INSTANTIATE_TEST_SUITE_P(MerachT12Priority, MerachT12PriorityTestSuite,
                         testing::Values(DeviceIndex::FitShowMerachT12));

// Every "YPTM-U" name uses the YPOO driver, whatever follows the U. The YPOO treadmill has no enabling
// configuration, so the valid-name test above never tries its names: check the rule here.
class YpooTreadmillNameTestSuite : public BluetoothDeviceTestSuite {};

TEST_P(YpooTreadmillNameTestSuite, YptmUNameUsesTheYpooDriver) {
    const auto *horizonData = DeviceTestDataIndex::GetTestData(DeviceIndex::HorizonTreadmill);
    ASSERT_NE(nullptr, horizonData);

    bluetooth bt(this->defaultDiscoveryOptions);

    for (const QString &name : {QStringLiteral("YPTM-UA1B2C3"), QStringLiteral("yptm-ua1b2c3"),
                                QStringLiteral("YPTM-U0A1B2C"), QStringLiteral("YPTM-U1")}) {
        auto configs = this->getConfigurations(this->testParam, name, true);
        ASSERT_FALSE(configs.empty());
        this->testSettings.loadFrom(configs[0]);
        this->applyCiSafeRuntimeSettings();
        this->testDeviceDetection(this->testParam, bt, *configs[0].DeviceInfo(), true, true,
                                  QStringLiteral("A YPTM-U name should use the YPOO driver, got a {typeName}"));
    }

    // A YPTM- name without the U keeps the Horizon driver's YPTM- match.
    for (const QString &name : {QStringLiteral("YPTM-A1B2C3"), QStringLiteral("yptm-a1b2c3")}) {
        auto configs = this->getConfigurations(horizonData, name, true);
        ASSERT_FALSE(configs.empty());
        this->testSettings.loadFrom(configs[0]);
        this->applyCiSafeRuntimeSettings();
        this->testDeviceDetection(horizonData, bt, *configs[0].DeviceInfo(), true, true,
                                  QStringLiteral("Other YPTM- names should stay with Horizon, got a {typeName}"));
    }
}

INSTANTIATE_TEST_SUITE_P(YpooTreadmillName, YpooTreadmillNameTestSuite,
                         testing::Values(DeviceIndex::YpooTreadmill));

// The RENPHO Smart Treadmill advertises exactly "R-Q004" and uses the Horizon driver; the longer R-Q names of the
// RENPHO bike stay with renphobike. The Horizon treadmill has no enabling configuration, so check the names here.
class RenphoTreadmillNameTestSuite : public BluetoothDeviceTestSuite {};

TEST_P(RenphoTreadmillNameTestSuite, RQ004UsesTheHorizonDriver) {
    const auto *renphoBikeData = DeviceTestDataIndex::GetTestData(DeviceIndex::RenphoBike2);
    ASSERT_NE(nullptr, renphoBikeData);

    bluetooth bt(this->defaultDiscoveryOptions);

    for (const QString &name : {QStringLiteral("R-Q004"), QStringLiteral("r-q004")}) {
        auto configs = this->getConfigurations(this->testParam, name, true);
        ASSERT_FALSE(configs.empty());
        this->testSettings.loadFrom(configs[0]);
        this->applyCiSafeRuntimeSettings();
        this->testDeviceDetection(this->testParam, bt, *configs[0].DeviceInfo(), true, true,
                                  QStringLiteral("R-Q004 should use the Horizon driver, got a {typeName}"));
    }

    for (const QString &name : {QStringLiteral("R-Q0045"), QStringLiteral("R-Q002 N"), QStringLiteral("R-Q002 E")}) {
        auto configs = this->getConfigurations(renphoBikeData, name, true);
        ASSERT_FALSE(configs.empty());
        this->testSettings.loadFrom(configs[0]);
        this->applyCiSafeRuntimeSettings();
        this->testDeviceDetection(renphoBikeData, bt, *configs[0].DeviceInfo(), true, true,
                                  QStringLiteral("Longer R-Q names should stay with renphobike, got a {typeName}"));
    }
}

INSTANTIATE_TEST_SUITE_P(RenphoTreadmillName, RenphoTreadmillNameTestSuite,
                         testing::Values(DeviceIndex::HorizonTreadmill));

TEST(RacerSRegistryTest, PrefersRacerSBleWhenServiceIsAdvertised) {
    const QBluetoothUuid service(QStringLiteral("638af000-7bde-3e25-ffc5-9de9b2a0197a"));
    for (const QString &name : {QStringLiteral("RACER S"), QStringLiteral("RacerS")}) {
        QBluetoothDeviceInfo info(QBluetoothUuid(), name, 0);
        const auto *withoutService = DeviceRegistry::match(info);
        ASSERT_TRUE(withoutService == nullptr || withoutService->id != QStringLiteral("kettlerracersbike"));

        info.setServiceUuids({service});
        const auto *entry = DeviceRegistry::match(info);
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(entry->id, QStringLiteral("kettlerracersbike"));
    }
}

class XcxRoutingTestSuite : public BluetoothDeviceTestSuite {};

TEST_P(XcxRoutingTestSuite, OnlyExplicitRowerSelectionOverridesBike) {
    const auto *rower = DeviceTestDataIndex::GetTestData(DeviceIndex::FTMSRower);
    ASSERT_NE(nullptr, rower);
    // Kingston capture: only FFF0 advertised despite FTMS being available after connection.
    struct Case { const char *name; const char *selected; bool rowing; };
    const Case cases[] = {
        {"XCX-000055", "XCX-000055", true},
        {"XCX-000055", "xcx-000055", true},
        {"XCX-000055", nullptr, false},
        {"XCX-001048", nullptr, false},
        {"XCX-001048", "XCX-000055", false},
    };
    for (const auto &sample : cases) {
        const QString name = QString::fromLatin1(sample.name);
        SCOPED_TRACE(name.toStdString());
        auto configs = this->getConfigurations(this->testParam, name, true);
        ASSERT_FALSE(configs.empty());
        this->testSettings.loadFrom(configs[0]);
        this->applyCiSafeRuntimeSettings();
        if (sample.selected)
            this->testSettings.qsettings.setValue(QZSettings::ftms_rower, QString::fromLatin1(sample.selected));
        else
            this->testSettings.qsettings.remove(QZSettings::ftms_rower);
        QBluetoothDeviceInfo info = *configs[0].DeviceInfo();
        info.setServiceUuids({QBluetoothUuid(quint16(0xfff0))});
        const auto *entry = DeviceRegistry::match(info);
        ASSERT_NE(nullptr, entry);
        EXPECT_EQ(entry->id, sample.rowing ? QStringLiteral("ftmsrower") : QStringLiteral("xcxbike"));
        bluetooth bt(this->defaultDiscoveryOptions);
        this->testDeviceDetection(sample.rowing ? rower : this->testParam, bt, info, true, true,
                                  QStringLiteral("Unexpected XCX driver: {typeName}"));
    }
}

INSTANTIATE_TEST_SUITE_P(XcxRouting, XcxRoutingTestSuite, testing::Values(DeviceIndex::XcxBike));
