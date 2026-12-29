#include <gtest/gtest.h>

#include <QMap>
#include <QSet>

#include "Tools/testsettings.h"
#include "devices/dircon/dirconmanager.h"
#include "devices/fakebike/fakebike.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "devices/fakerower/fakerower.h"
#include "devices/faketreadmill/faketreadmill.h"
#include "qzsettings.h"

// Zwift tells the DIRCON devices of the network apart by the serial-number of their mDNS record: two QZ with the same
// one are the same device for it.

namespace {
using Serials = QMap<QString, QString>; // name of the service -> its serial-number

class DirconSerialNumberTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("DirconSerialNumber")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_server_base_port, 46500);
        settings.qsettings.sync();
    }

    void TearDown() override {
        settings.qsettings.clear();
        settings.qsettings.sync();
    }

    void save(const QString &key, const QVariant &value) {
        settings.qsettings.setValue(key, value);
        settings.qsettings.sync();
    }

    // What a QZ started with the saved settings gives to the mDNS record of each service. Every call is a new start
    template <class Device> Serials start() {
        Device device(true, true, true);
        DirconManager manager(&device);
        Serials serials;
        for (const DirconProcessor *processor : manager.findChildren<DirconProcessor *>())
            serials.insert(processor->name(), processor->serialNumber());
        return serials;
    }
};
} // namespace

TEST_F(DirconSerialNumberTest, WithoutASavedIdNothingChanges) {
    const Serials bike{{"Wahoo KICKR 0000", "0"}, {"Wahoo HRM", "1"}};
    EXPECT_EQ(start<fakebike>(), bike);
}

TEST_F(DirconSerialNumberTest, IdZeroKeepsTheSerialNumbersOfEveryDeviceType) {
    save(QZSettings::dircon_id, 0);
    const Serials bike{{"Wahoo KICKR 0000", "0"}, {"Wahoo HRM", "1"}};
    const Serials treadmill{{"Wahoo KICKR 0000", "0"}, {"Wahoo HRM", "1"}, {"Wahoo TREAD 0000", "3"}};
    EXPECT_EQ(start<fakebike>(), bike);
    EXPECT_EQ(start<fakerower>(), bike);
    EXPECT_EQ(start<faketreadmill>(), treadmill);
    EXPECT_EQ(start<fakeelliptical>(), treadmill);
}

TEST_F(DirconSerialNumberTest, TheSerialNumberHasTheIdAndTheDeviceType) {
    save(QZSettings::dircon_id, 12);
    const Serials bike{{"Wahoo KICKR 0012", "120"}, {"Wahoo HRM", "121"}};
    const Serials treadmill{{"Wahoo KICKR 0012", "120"}, {"Wahoo HRM", "121"}, {"Wahoo TREAD 0012", "123"}};
    EXPECT_EQ(start<fakebike>(), bike);
    EXPECT_EQ(start<fakerower>(), bike);
    EXPECT_EQ(start<faketreadmill>(), treadmill);
    EXPECT_EQ(start<fakeelliptical>(), treadmill);
}

TEST_F(DirconSerialNumberTest, TwoQzWithDifferentIdsShareNoSerialNumber) {
    QSet<QString> seen;
    int count = 0;
    for (int id : {0, 1, 2, 12, 9999}) {
        save(QZSettings::dircon_id, id);
        const QList<QString> serials = start<faketreadmill>().values();
        EXPECT_EQ(serials.size(), 3) << "id " << id;
        for (const QString &serial : serials) {
            seen.insert(serial);
            count++;
        }
    }
    EXPECT_EQ(seen.size(), count);
}

TEST_F(DirconSerialNumberTest, ARestartKeepsTheSerialNumbers) {
    save(QZSettings::dircon_id, 4821);
    const Serials first = start<faketreadmill>();
    EXPECT_EQ(first.value("Wahoo TREAD 4821"), QStringLiteral("48213"));
    EXPECT_EQ(start<faketreadmill>(), first);
    EXPECT_EQ(start<faketreadmill>(), first);
}

TEST_F(DirconSerialNumberTest, RouvyKeepsItsOwnSerialNumbers) {
    save(QZSettings::rouvy_compatibility, true);
    const Serials idZero{{"ELITE AVANTI 01234 W", "01234"}};
    EXPECT_EQ(start<fakebike>(), idZero);
    EXPECT_EQ(start<faketreadmill>(), idZero);

    save(QZSettings::dircon_id, 12);
    const Serials idTwelve{{"ELITE AVANTI 00012 W", "00012"}};
    EXPECT_EQ(start<fakebike>(), idTwelve);
    EXPECT_EQ(start<faketreadmill>(), idTwelve);
}

TEST_F(DirconSerialNumberTest, NoTwoIdsGiveTheSameSerialNumber) {
    QSet<QString> serials;
    int count = 0;
    for (int id = 0; id < 10000; id++) {
        for (int machine = 0; machine < 4; machine++) {
            serials.insert(DirconManager::serialNumber(id, machine));
            count++;
        }
    }
    EXPECT_EQ(serials.size(), count);
}

TEST_F(DirconSerialNumberTest, ALargeIdDoesNotOverflow) {
    EXPECT_EQ(DirconManager::serialNumber(2147483647, 1), QStringLiteral("21474836471"));
}
