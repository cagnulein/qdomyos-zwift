#include <gtest/gtest.h>

#include <QMetaObject>

#include "Tools/testsettings.h"
#include "devices/octaneelliptical/octaneelliptical.h"

// The packets of an Octane Q37xi, from the logs of the issue #1876

namespace {
int cadence(const char *hex) {
    return octaneelliptical::fieldFromPacket(QByteArray::fromHex(hex), octaneelliptical::CADENCE);
}
int level(const char *hex) {
    return octaneelliptical::fieldFromPacket(QByteArray::fromHex(hex), octaneelliptical::LEVEL);
}

class Q37xi : public octaneelliptical {
  public:
    // with a controller that is never connected
    Q37xi() : octaneelliptical(200, true, true) {
        m_control = QLowEnergyController::createCentral(
            QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), QStringLiteral("Q37xi_0"), 0), this);
    }
    void receive(const char *hex) {
        ASSERT_TRUE(QMetaObject::invokeMethod(this, "characteristicChanged", Qt::DirectConnection,
                                              Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()),
                                              Q_ARG(QByteArray, QByteArray::fromHex(hex))));
    }
    double steps() { return Cadence.value(); }
    double kmh() { return Speed.value(); }
};
} // namespace

TEST(OctaneEllipticalCadence, AfterTheOtherFields) {
    // 2024: only the state before it
    EXPECT_EQ(cadence("a5060301074501af000000000000000000000000"), 0x45);
    // 2023: the state and the level, also with the workout time (a longer frame, the rest is in the next packets)
    EXPECT_EQ(cadence("a5080301090c073701a800000000000000000000"), 0x37);
    EXPECT_EQ(cadence("a52a0301090c0685003c000000580207390d1400"), 0x39);
    // the cool-down: state 3, no level
    EXPECT_EQ(cadence("a51c0303068903000073005802073b0e8f02c502"), 0x3b);
    // the machine stands
    EXPECT_EQ(cadence("a5060300070001f5000000000000000000000000"), 0);
}

TEST(OctaneEllipticalCadence, A07ThatIsNotTheField) {
    // the checksum is 07
    EXPECT_EQ(cadence("a50703010ee40201070000000000000000000000"), -1);
    EXPECT_EQ(cadence("a50d030106ee0000000000000001070000000000"), -1);
    // the end of a longer frame
    EXPECT_EQ(cadence("0010580001070000000000000000000000000000"), -1);
    // the level is 7
    EXPECT_EQ(cadence("a5060301090701eb000000000000000000000000"), -1);
}

TEST(OctaneEllipticalCadence, DamagedPackets) {
    // a byte is missing
    EXPECT_EQ(cadence("a50603010701b8a5000000000000000000000000"), -1);
    EXPECT_EQ(cadence("a50601074301b1a5000000000000000000000000"), -1);
    EXPECT_EQ(cadence("a507"), -1);
    EXPECT_EQ(cadence(""), -1);
}

TEST(OctaneEllipticalLevel, OnlyFromItsField) {
    EXPECT_EQ(level("a5060301090601ec000000000000000000000000"), 6);
    EXPECT_EQ(level("a5080301090c073701a800000000000000000000"), 12);
    // sent all the time, in the state 0 its checksum is 09
    EXPECT_EQ(level("a50903000594500a000109000000000000000000"), -1);
    EXPECT_EQ(level("a5060301074501af000000000000000000000000"), -1);
}

// Three packets in a row of a workout: the one in the middle has the checksum 07, the speed must not go to 0
TEST(OctaneElliptical, TheSpeedStaysAfterAChecksum07) {
    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("OctaneElliptical"));
    settings.activate();
    settings.qsettings.clear();
    Q37xi elliptical;
    elliptical.receive("a5060301074501af000000000000000000000000");
    const double kmh = elliptical.kmh();
    EXPECT_GT(kmh, 5);
    elliptical.receive("a50703010ee40201070000000000000000000000");
    EXPECT_EQ(elliptical.steps(), 0x45);
    EXPECT_EQ(elliptical.kmh(), kmh);
    elliptical.receive("a5060301074501af000000000000000000000000");
    EXPECT_EQ(elliptical.kmh(), kmh);
    // the cool-down
    elliptical.receive("a51c0303068903000073005802073b0e8f02c502");
    EXPECT_EQ(elliptical.steps(), 0x3b);
}
