#include "gtest/gtest.h"

#include "Tools/testsettings.h"
#include "qzsettings.h"
#include "virtualdevices/virtualrower.h"

// The virtual rower is a PM5 to a scan only while it sends the rowing data: with Virtual Heart Only on,
// the saved PM5 setting must change nothing, and must still be there when Heart Only is turned off.
class VirtualRowerAdvertisingTests : public testing::Test {
  protected:
    TestSettings testSettings{"Roberto Viola", "QDomyos-Zwift Testing"};
    const QBluetoothUuid pm5{QStringLiteral("ce060000-43e5-11e4-916c-0800200c9a66")};
    const QBluetoothUuid ftms{quint16(0x1826)};
    const QBluetoothUuid heart{QBluetoothUuid::ServiceClassUuid::HeartRate};

    void SetUp() override {
        testSettings.qsettings.clear();
        testSettings.activate();
    }

    void TearDown() override { testSettings.qsettings.clear(); }

    void set(bool pm5Setting, bool heartOnly) {
        testSettings.qsettings.setValue(QZSettings::virtual_device_rower_pm5, pm5Setting);
        testSettings.qsettings.setValue(QZSettings::virtual_device_onlyheart, heartOnly);
    }

    // As the constructor calls it, with the heart service on and no Echelon
    static QLowEnergyAdvertisingData advertised(bool heartOnly) {
        return virtualrower::advertisement(virtualrower::pm5ModeInUse(), heartOnly, false, true, QString());
    }

    // The constructor and reconnect() both start this one on Android
    static std::string androidMethod() {
        return virtualrower::androidAdvertisingMethod(virtualrower::pm5ModeInUse());
    }
};

TEST_F(VirtualRowerAdvertisingTests, Pm5) {
    set(true, false);
    const QLowEnergyAdvertisingData data = advertised(false);
    EXPECT_EQ(QStringLiteral("PM5 430000000"), data.localName());
    EXPECT_TRUE(data.services().contains(pm5));
    EXPECT_FALSE(data.services().contains(ftms));
    EXPECT_EQ("startAdvertisingRowerPM5", androidMethod());
}

TEST_F(VirtualRowerAdvertisingTests, Ftms) {
    set(false, false);
    const QLowEnergyAdvertisingData data = advertised(false);
    EXPECT_EQ(QStringLiteral("PM5"), data.localName());
    EXPECT_TRUE(data.services().contains(ftms));
    EXPECT_FALSE(data.services().contains(pm5));
    EXPECT_EQ("startAdvertisingRower", androidMethod());
}

TEST_F(VirtualRowerAdvertisingTests, HeartOnlyIgnoresPm5) {
    set(false, true);
    const QLowEnergyAdvertisingData without = advertised(true);
    const std::string methodWithout = androidMethod();

    set(true, true);
    const QLowEnergyAdvertisingData with = advertised(true);
    EXPECT_FALSE(virtualrower::pm5ModeInUse());
    EXPECT_EQ(without.localName(), with.localName());
    EXPECT_TRUE(without.services() == with.services());
    EXPECT_EQ(methodWithout, androidMethod());

    EXPECT_EQ(QStringLiteral("PM5"), with.localName());
    EXPECT_TRUE(with.services().contains(heart));
    EXPECT_FALSE(with.services().contains(pm5));
    EXPECT_FALSE(with.services().contains(ftms));
    EXPECT_EQ("startAdvertisingRower", androidMethod());
}

TEST_F(VirtualRowerAdvertisingTests, HeartOnlyKeepsTheSavedPm5) {
    set(true, true);
    EXPECT_FALSE(virtualrower::pm5ModeInUse());
    EXPECT_TRUE(testSettings.qsettings.value(QZSettings::virtual_device_rower_pm5).toBool());

    testSettings.qsettings.setValue(QZSettings::virtual_device_onlyheart, false);
    EXPECT_TRUE(virtualrower::pm5ModeInUse());
    EXPECT_EQ(QStringLiteral("PM5 430000000"), advertised(false).localName());
}

TEST_F(VirtualRowerAdvertisingTests, EchelonNameWins) {
    set(true, false);
    const QLowEnergyAdvertisingData data =
        virtualrower::advertisement(virtualrower::pm5ModeInUse(), false, true, true, QStringLiteral("ROW-S-1"));
    EXPECT_EQ(QStringLiteral("ROW-S-1"), data.localName());
    EXPECT_FALSE(data.services().contains(pm5));
    EXPECT_FALSE(data.services().contains(ftms));
}
