#include <gtest/gtest.h>

#include "devices/strydrunpowersensor/strydbatterytoastpolicy.h"

TEST(StrydBatteryToast, FirstReadingIncludingZeroIsImmediate) {
    StrydBatteryToastPolicy policy;
    EXPECT_EQ(-1, policy.take(0, true));
    ASSERT_TRUE(policy.observe(0));
    EXPECT_EQ(0, policy.take(0, true));
    EXPECT_EQ(-1, policy.take(1, true));
}

TEST(StrydBatteryToast, RealWorldOscillationNeverQueuesMoreToasts) {
    StrydBatteryToastPolicy policy;
    ASSERT_TRUE(policy.observe(83));
    EXPECT_EQ(83, policy.take(0, true));
    for (int i = 0; i < 1000; ++i) {
        ASSERT_TRUE(policy.observe(81 + i % 3));
        EXPECT_EQ(81 + i % 3, policy.latest());
        EXPECT_EQ(-1, policy.take(i * 1000, true));
    }
}

TEST(StrydBatteryToast, SignificantChangeWaitsForIntervalAndUsesLatest) {
    StrydBatteryToastPolicy policy;
    ASSERT_TRUE(policy.observe(83));
    EXPECT_EQ(83, policy.take(0, true));
    ASSERT_TRUE(policy.observe(78));
    EXPECT_EQ(-1, policy.take(30000, true));
    ASSERT_TRUE(policy.observe(79));
    EXPECT_EQ(-1, policy.take(StrydBatteryToastPolicy::intervalMs - 1, true));
    EXPECT_EQ(79, policy.take(StrydBatteryToastPolicy::intervalMs, true));
    EXPECT_EQ(-1, policy.take(StrydBatteryToastPolicy::intervalMs + 1, true));
}

TEST(StrydBatteryToast, LowBatteryCrossingBypassesIntervalButNotOscillation) {
    StrydBatteryToastPolicy policy;
    ASSERT_TRUE(policy.observe(11));
    EXPECT_EQ(11, policy.take(0, true));
    ASSERT_TRUE(policy.observe(9));
    EXPECT_EQ(9, policy.take(1000, true));
    ASSERT_TRUE(policy.observe(10));
    EXPECT_EQ(-1, policy.take(2000, true));
    ASSERT_TRUE(policy.observe(9));
    EXPECT_EQ(-1, policy.take(3000, true));
    ASSERT_TRUE(policy.observe(13));
    EXPECT_EQ(13, policy.take(301000, true));
    ASSERT_TRUE(policy.observe(9));
    EXPECT_EQ(9, policy.take(302000, true));
}

TEST(StrydBatteryToast, BackgroundBurstCollapsesToOneLatestToast) {
    StrydBatteryToastPolicy policy;
    for (int i = 0; i < 1000; ++i) {
        ASSERT_TRUE(policy.observe(81 + i % 3));
        EXPECT_EQ(-1, policy.take(i * 1000, false));
    }
    EXPECT_EQ(81, policy.take(1000000, true));
    EXPECT_EQ(-1, policy.take(1000001, true));
}

TEST(StrydBatteryToast, BackgroundAfterFirstToastDoesNotReplayHistory) {
    StrydBatteryToastPolicy policy;
    ASSERT_TRUE(policy.observe(83));
    EXPECT_EQ(83, policy.take(0, true));
    ASSERT_TRUE(policy.observe(70));
    EXPECT_EQ(-1, policy.take(400000, false));
    ASSERT_TRUE(policy.observe(78));
    EXPECT_EQ(-1, policy.take(401000, false));
    EXPECT_EQ(78, policy.take(402000, true));
    EXPECT_EQ(-1, policy.take(402001, true));
}

TEST(StrydBatteryToast, InvalidReadingsDoNotReplaceTelemetryOrToast) {
    StrydBatteryToastPolicy policy;
    EXPECT_FALSE(policy.observe(-1)); // empty BLE packet
    EXPECT_FALSE(policy.observe(101));
    EXPECT_FALSE(policy.observe(255));
    EXPECT_EQ(-1, policy.take(0, true));
    ASSERT_TRUE(policy.observe(80));
    EXPECT_FALSE(policy.observe(255));
    EXPECT_EQ(80, policy.latest());
    EXPECT_EQ(80, policy.take(0, true));
}

TEST(StrydBatteryToast, ReconnectKeepsCooldownAndDropsStaleReading) {
    StrydBatteryToastPolicy policy;
    ASSERT_TRUE(policy.observe(83));
    EXPECT_EQ(83, policy.take(0, true));
    ASSERT_TRUE(policy.observe(78));
    policy.invalidateLatest();
    EXPECT_EQ(-1, policy.take(400000, true));
    ASSERT_TRUE(policy.observe(82));
    EXPECT_EQ(-1, policy.take(401000, true));
    ASSERT_TRUE(policy.observe(78));
    EXPECT_EQ(78, policy.take(402000, true));
}

TEST(StrydBatteryToast, IndependentSensorInstancesDoNotShareState) {
    StrydBatteryToastPolicy first, second;
    ASSERT_TRUE(first.observe(83));
    ASSERT_TRUE(second.observe(83));
    EXPECT_EQ(83, first.take(0, true));
    EXPECT_EQ(83, second.take(0, true));
}
