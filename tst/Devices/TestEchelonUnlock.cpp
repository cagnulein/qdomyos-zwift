#include "TestEchelonUnlock.h"

#include "devices/echelonstride/echelonstride.h"

TEST(EchelonStrideProtocolTest, RecognizesStride4AdvertisingNames) {
    EXPECT_TRUE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE4")));
    EXPECT_TRUE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE4S")));
    EXPECT_TRUE(echelonstride::usesStride4Protocol(QStringLiteral("stride4s-123456")));
    EXPECT_TRUE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE-4s10-000504")));
    EXPECT_TRUE(echelonstride::usesStride4Protocol(QStringLiteral("stride-4S-123456")));
}

TEST(EchelonStrideProtocolTest, PreservesOtherDeviceProtocols) {
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE-123456")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE-2s")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("STRIDE5")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("EX-4S")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("ROW-S")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QStringLiteral("OTHER-STRIDE-4S")));
    EXPECT_FALSE(echelonstride::usesStride4Protocol(QString()));
}

TEST(EchelonStrideProtocolTest, HyphenatedStride4KeepsD3SpeedAcrossPeriodicD1) {
    const QString name = QStringLiteral("STRIDE-4s10");
    ASSERT_TRUE(echelonstride::usesStride4Protocol(name));
    double speed = 0.0;
    ASSERT_TRUE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d3020bb888"), speed));
    EXPECT_DOUBLE_EQ(speed, 3.0);
    EXPECT_FALSE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d109000700000000000000d1"), speed));
    EXPECT_DOUBLE_EQ(speed, 3.0);
    ASSERT_TRUE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d3020fa074"), speed));
    EXPECT_DOUBLE_EQ(speed, 4.0);
    EXPECT_FALSE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d109003f000000000005000e"), speed));
    EXPECT_DOUBLE_EQ(speed, 4.0);
    ASSERT_TRUE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d3020000c5"), speed));
    EXPECT_DOUBLE_EQ(speed, 0.0);
}

TEST(EchelonStrideProtocolTest, LegacyStride4StillReadsD1SpeedIncludingZero) {
    const QString name = QStringLiteral("stride4s");
    double speed = 0.0;
    ASSERT_TRUE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d10900070000012c000000fe"), speed));
    EXPECT_DOUBLE_EQ(speed, 3.0);
    ASSERT_TRUE(echelonstride::decodeSpeedReport(name, QByteArray::fromHex("f0d109000700000000000000d1"), speed));
    EXPECT_DOUBLE_EQ(speed, 0.0);
}

TEST(EchelonStrideProtocolTest, ShortAndOtherDeviceD1DoNotOverwriteSpeed) {
    double speed = 3.0;
    EXPECT_FALSE(echelonstride::decodeSpeedReport(QStringLiteral("STRIDE4"), QByteArray::fromHex("f0d10900"), speed));
    EXPECT_FALSE(echelonstride::decodeSpeedReport(QStringLiteral("STRIDE-4s10"), QByteArray::fromHex("f0d3020b"), speed));
    EXPECT_FALSE(echelonstride::decodeSpeedReport(QStringLiteral("STRIDE-2s"), QByteArray::fromHex("f0d10900070000012c000000fe"), speed));
    EXPECT_DOUBLE_EQ(speed, 3.0);
}
