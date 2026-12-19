#include <gtest/gtest.h>

#include "devices/stagesbike/stagesbike.h"

// MYX bike sensor "BKSNSR<serial>": a Cycling Power Measurement with every byte XOR 0xAA.
// The same name check is used by bluetooth::deviceDiscovered() and DeviceRegistry.

TEST(MyxBikeSensor, RecognizesOnlyTheBksnsrPrefix) {
    EXPECT_TRUE(stagesbike::isMyxSensorName(QStringLiteral("BKSNSR0062706")));
    EXPECT_TRUE(stagesbike::isMyxSensorName(QStringLiteral("bksnsr0062706")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QStringLiteral("BKSNS")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QStringLiteral("STAGES BIKE")));
    EXPECT_FALSE(stagesbike::isMyxSensorName(QString()));
}
