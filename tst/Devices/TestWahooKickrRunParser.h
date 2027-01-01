#pragma once

#include <QByteArray>
#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/wahookickruntreadmill/wahookickruntreadmill.h"

TEST(WahooKickrRunFtmsRegressionTest, ParsesActualInclinationFromStephanLoggedTreadmillData) {
    const auto onePercent = wahookickruntreadmill::parseFtmsTreadmillData(
        QByteArray::fromHex("0c002c018d00000a00ff7f"));
    const auto twoPercent = wahookickruntreadmill::parseFtmsTreadmillData(
        QByteArray::fromHex("0c002c018f00001400ff7f"));

    ASSERT_TRUE(onePercent.hasInclination);
    EXPECT_NEAR(onePercent.inclination, 1.0, 0.001);
    ASSERT_TRUE(twoPercent.hasInclination);
    EXPECT_NEAR(twoPercent.inclination, 2.0, 0.001);
}

TEST(WahooKickrRunFtmsRegressionTest, HandlesTreadmillDataWithoutAnInclinationField) {
    const auto data = wahookickruntreadmill::parseFtmsTreadmillData(
        QByteArray::fromHex("00002c01"));

    EXPECT_FALSE(data.hasInclination);
}

TEST(WahooKickrRunFtmsRegressionTest, EncodesSignedInclinationWithinKickrRunRange) {
    EXPECT_EQ(wahookickruntreadmill::encodeFtmsInclination(-3.0), QByteArray::fromHex("03e2ff"));
    EXPECT_EQ(wahookickruntreadmill::encodeFtmsInclination(-2.0), QByteArray::fromHex("03ecff"));
    EXPECT_EQ(wahookickruntreadmill::encodeFtmsInclination(15.0), QByteArray::fromHex("039600"));
}

class WahooKickrRunPendingSpeed : public wahookickruntreadmill {
  public:
    WahooKickrRunPendingSpeed() : wahookickruntreadmill(true, true) {}
    double pendingSpeed() const { return requestSpeed; }
};

class WahooKickrRunPendingSpeedTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("WahooKickrRun")};
    WahooKickrRunPendingSpeed device;

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
    }
};

TEST_F(WahooKickrRunPendingSpeedTest, IgnoresAppSpeedWhilePendingWithAutoResistanceOff) {
    device.setAutoResistance(true);
    device.changeSpeed(8.5);
    ASSERT_NEAR(device.pendingSpeed(), 8.5, 0.001);

    device.setAutoResistance(false);
    device.changeSpeed(12.0);
    EXPECT_NEAR(device.pendingSpeed(), 8.5, 0.001);
}
