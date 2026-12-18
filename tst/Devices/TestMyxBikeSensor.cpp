#include <gtest/gtest.h>

#include <QByteArray>

#include "devices/stagesbike/stagesbike.h"

// MYX bike sensor "BKSNSR<serial>": a Cycling Power Measurement with every byte XOR 0xAA.
// Synthetic frames (no capture from a real sensor): the layout is the one the open-source MYX bridge reads -
// power in bytes 2-3, crank revolutions 4-5, crank event time 6-7 (1/1024 s), energy 8-9.

static QByteArray mask(const QByteArray &plain) {
    QByteArray masked = plain;
    for (int i = 0; i < masked.length(); i++)
        masked[i] = (char)(((uint8_t)masked.at(i)) ^ 0xAA);
    return masked;
}

static uint16_t u16(const QByteArray &data, int index) {
    return (uint8_t)data.at(index) | ((uint8_t)data.at(index + 1) << 8);
}

TEST(MyxBikeSensor, DecodesCyclingPowerMeasurement) {
    // flags 0x0820, 150 W, 16 crank revolutions, last crank event 0x0400, energy 5 kJ
    const QByteArray masked = QByteArray::fromHex("8aa23caabaaaaaaeafaa");
    EXPECT_EQ(masked, mask(QByteArray::fromHex("20089600100000040500")));

    const QByteArray decoded = stagesbike::decodeMyxPacket(masked);
    EXPECT_EQ(decoded, QByteArray::fromHex("20089600100000040500"));
    EXPECT_EQ(u16(decoded, 0), 0x0820);
    EXPECT_EQ(u16(decoded, 2), 150);
    EXPECT_EQ(u16(decoded, 4), 16);
    EXPECT_EQ(u16(decoded, 6), 0x0400);
    EXPECT_EQ(u16(decoded, 8), 5);
}

TEST(MyxBikeSensor, SetsFlagsOfTheFixedLayout) {
    // whatever flags the sensor sends, the parser must read crank data from bytes 4-7, as the bridge does
    for (const char *flags : {"0000", "2100", "1000", "ffff"}) {
        const QByteArray plain = QByteArray::fromHex(QByteArray(flags) + "c800210080080600");
        const QByteArray decoded = stagesbike::decodeMyxPacket(mask(plain));
        ASSERT_EQ(decoded.length(), plain.length()) << flags;
        EXPECT_EQ(u16(decoded, 0), 0x0820) << flags;
        EXPECT_EQ(decoded.mid(2), plain.mid(2)) << flags;
        EXPECT_EQ(u16(decoded, 2), 200) << flags;
        EXPECT_EQ(u16(decoded, 4), 33) << flags;
        EXPECT_EQ(u16(decoded, 6), 0x0880) << flags;
    }
}

TEST(MyxBikeSensor, NegativePowerBecomesZero) {
    // -2 W at rest (sensor zero offset): the parser reads power unsigned, so it would show 65534 W
    const QByteArray decoded = stagesbike::decodeMyxPacket(mask(QByteArray::fromHex("2008feff100000040500")));
    EXPECT_EQ(u16(decoded, 2), 0);
    EXPECT_EQ(u16(decoded, 4), 16);
    // the largest positive reading stays as it is
    EXPECT_EQ(u16(stagesbike::decodeMyxPacket(mask(QByteArray::fromHex("2008ff7f100000040500"))), 2), 0x7fff);
}

TEST(MyxBikeSensor, ShortPacketIsOnlyUnmasked) {
    const QByteArray plain = QByteArray::fromHex("0000960010000004");
    EXPECT_EQ(stagesbike::decodeMyxPacket(mask(plain)), plain);
    EXPECT_TRUE(stagesbike::decodeMyxPacket(QByteArray()).isEmpty());
}

TEST(MyxBikeSensor, RecognizesOnlyTheBksnsrPrefix) {
    EXPECT_TRUE(stagesbike::isMyxSensorName(QStringLiteral("BKSNSR0062706")));
    EXPECT_TRUE(stagesbike::isMyxSensorName(QStringLiteral("bksnsr0062706")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QStringLiteral("BKSNS")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QStringLiteral("STAGES BIKE")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QString()));
}
