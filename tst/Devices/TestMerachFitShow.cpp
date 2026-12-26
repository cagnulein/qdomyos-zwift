#include <gtest/gtest.h>

#include <QBluetoothDeviceInfo>
#include <QBluetoothUuid>
#include <QByteArray>
#include <QLowEnergyCharacteristic>

#include "Tools/testsettings.h"
#include "devices/deviceregistry.h"
#include "devices/fitplusbike/fitplusbike.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "qzsettings.h"

// Merach, Nilox and JY machines that the MERACH phone app controls over the FitShow service. The names come from the
// app; no log from one of these machines is available, so the values in the frame below are made up.

class MerachFitShowTestAccess {
  public:
    static void feed(fitplusbike &device, const char *frame) {
        device.characteristicChanged(QLowEnergyCharacteristic(), QByteArray::fromHex(frame));
    }
    static bool usesMerachControl(const fitshowtreadmill &device) { return device.merach_t12_connected; }
    // the commands queued on connecting to a machine without the unlock characteristic, without their length bytes
    static QString onConnecting(fitshowtreadmill &device) {
        device.btinit(false);
        return takeQueue(device);
    }
    static QString onStart(fitshowtreadmill &device) {
        const uint8_t ready[] = {0x53, 0x01};
        device.scheduleStart(ready, sizeof(ready));
        return takeQueue(device);
    }

  private:
    static QString takeQueue(fitshowtreadmill &device) {
        QStringList commands;
        while (!device.bufferWrite.isEmpty()) {
            commands += QString::fromLatin1(device.bufferWrite.mid(1, device.bufferWrite.at(0)).toHex());
            device.removeFromBuffer();
        }
        return commands.join(' ');
    }
};

namespace {

QString driverFor(const QString &name) {
    const auto *entry = DeviceRegistry::match(QBluetoothDeviceInfo(QBluetoothUuid(), name, 0));
    return entry ? entry->id : QString();
}

class MerachFitShowTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MerachFitShow")};

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }
};

} // namespace

TEST_F(MerachFitShowTest, OtherMerachModelsKeepTheirDriver) {
    const struct {
        const char *name;
        const char *driver;
    } cases[] = {{"MRK-S02-0B8D", "fitplusbike"},    {"MRK-R28-6B51", "fitplusrower"},
                 {"MRK-T12-1562", "fitshowtreadmill"}, {"MRK-T25-EF79", "horizontreadmill"},
                 {"MRK-E33M-0001", "ypooelliptical"}, {"Merach-MR667-0001", "ftmsbike"},
                 {"MERACH-667-0001", "ftmsbike"},
                 // models that the app controls over another protocol, or whose protocol is unknown
                 {"Merach-MR636D-0001", ""},          {"MR-S700.2-0001", ""},
                 // a FitShow elliptical: ypooelliptical does not read its frames
                 {"MR-E27M.1-0001", ""}};
    for (const auto &c : cases)
        EXPECT_STREQ(qPrintable(driverFor(QString::fromLatin1(c.name))), c.driver) << c.name;
}

TEST_F(MerachFitShowTest, ManualChoiceWinsOverTheName) {
    const struct {
        QString key;
        const char *driver;
    } choices[] = {{QZSettings::ftms_bike, "ftmsbike"},
                   {QZSettings::ftms_rower, "ftmsrower"},
                   {QZSettings::ftms_treadmill, "horizontreadmill"},
                   {QZSettings::ftms_elliptical, "ypooelliptical"}};
    for (const char *name : {"MR-S30.1-0001", "MR-R280-0001", "MR-T12.2-0001"}) {
        const QString deviceName = QString::fromLatin1(name);
        for (const auto &choice : choices) {
            settings.qsettings.clear();
            settings.qsettings.setValue(choice.key, deviceName);
            settings.qsettings.sync();
            EXPECT_STREQ(qPrintable(driverFor(deviceName)), choice.driver) << name << " " << qPrintable(choice.key);
        }
    }
}

TEST_F(MerachFitShowTest, BikeReadsTheMerachFrame) {
    fitplusbike device(false, false, 4, 1.0);
    device.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("MR-S30.1-0001"), 0));
    // resistance 7, cadence 80, power 123.0 W
    MerachFitShowTestAccess::feed(device, "02 42 02 0000 07 50 00 00 ce04 00 00 00 03");
    EXPECT_DOUBLE_EQ(device.currentResistance().value(), 7);
    EXPECT_DOUBLE_EQ(device.currentCadence().value(), 80);
    EXPECT_DOUBLE_EQ(device.wattsMetric().value(), 123);
}

TEST_F(MerachFitShowTest, TreadmillsStartOnlyOnRequest) {
    for (const char *name : {"MR-T12.2-0001", "MR-T12.3-0001", "Merach-X1-0001", "Nilox-XN1-0001", "Nilox-XN2-0001",
                             "Nilox-XN3-0001", "JY-XT5-0001", "JY-XT55-0001"}) {
        fitshowtreadmill device(200, false, false);
        device.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothUuid(), QString::fromLatin1(name), 0));
        EXPECT_TRUE(MerachFitShowTestAccess::usesMerachControl(device)) << name;
        EXPECT_STREQ(qPrintable(MerachFitShowTestAccess::onConnecting(device)), "5000 5003") << name;
        EXPECT_STREQ(qPrintable(MerachFitShowTestAccess::onStart(device)), "5309 5301 5309") << name;
    }
}

TEST_F(MerachFitShowTest, OtherTreadmillsStartAsBefore) {
    // the T12 Pro still needs the unlock characteristic
    fitshowtreadmill t12(200, false, false);
    t12.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("MRK-T12-1562"), 0));
    EXPECT_TRUE(MerachFitShowTestAccess::usesMerachControl(t12));
    EXPECT_STREQ(qPrintable(MerachFitShowTestAccess::onConnecting(t12)), "");
    EXPECT_STREQ(qPrintable(MerachFitShowTestAccess::onStart(t12)), "5301");

    fitshowtreadmill other(200, false, false);
    other.deviceDiscovered(QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("KXD-0001"), 0));
    EXPECT_FALSE(MerachFitShowTestAccess::usesMerachControl(other));
    EXPECT_STREQ(qPrintable(MerachFitShowTestAccess::onStart(other)), "5301");
}
