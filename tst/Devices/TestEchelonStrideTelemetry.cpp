#include <gtest/gtest.h>
#include "devices/echelonstride/echelonstridetelemetry.h"
#include <QByteArray>

namespace {
bool decode(const char *hex, double &speed) {
    const auto packet = QByteArray::fromHex(hex);
    return echelonstridetelemetry::decodeStride40SportSpeed(
        reinterpret_cast<const std::uint8_t *>(packet.constData()),
        static_cast<std::size_t>(packet.size()), speed);
}
}

TEST(EchelonStride40SportTelemetry, RecordedSpeedChangesAndStop) {
    double speed = 0;
    ASSERT_TRUE(decode("f0d30201f4ba", speed));
    EXPECT_DOUBLE_EQ(0.5, speed);
    EXPECT_FALSE(decode("f0d109000000000000000000ca", speed));
    EXPECT_DOUBLE_EQ(0.5, speed);
    ASSERT_TRUE(decode("f0d302057842", speed));
    EXPECT_DOUBLE_EQ(1.4, speed);
    EXPECT_FALSE(decode("f0d10900d400000000000500a3", speed));
    EXPECT_DOUBLE_EQ(1.4, speed);
    ASSERT_TRUE(decode("f0d30209c492", speed));
    EXPECT_DOUBLE_EQ(2.5, speed);
    ASSERT_TRUE(decode("f0d3020000c5", speed));
    EXPECT_DOUBLE_EQ(0.0, speed);
    EXPECT_FALSE(decode("f0d109000000000000000000ca", speed));
    EXPECT_DOUBLE_EQ(0.0, speed);
}

TEST(EchelonStride40SportTelemetry, DoesNotUseLegacyD1SpeedField) {
    double speed = 1.4;
    EXPECT_FALSE(decode("f0d1090000000000640000002e", speed));
    EXPECT_DOUBLE_EQ(1.4, speed);
}

TEST(EchelonStride40SportTelemetry, RejectsInvalidD3WithoutChangingSpeed) {
    double speed = 1.4;
    for (const char *hex : {"", "f0d3", "f0d3020578", "f0d302057843", "f0d303057843", "f1d302057843"}) {
        EXPECT_FALSE(decode(hex, speed)) << hex;
        EXPECT_DOUBLE_EQ(1.4, speed);
    }
}
