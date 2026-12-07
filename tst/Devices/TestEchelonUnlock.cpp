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
