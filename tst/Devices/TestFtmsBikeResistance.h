#pragma once

#include <gtest/gtest.h>
#include <QString>

#include "devices/ftmsbike/ftmsbike.h"

TEST(FtmsBikeResistanceTest, NormalizesOnlyExactZBike20Name) {
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 50), 0);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 60), 1);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 70), 2);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 100), 5);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 110), 6);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 120), 7);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 200), 15);
}

TEST(FtmsBikeResistanceTest, RoundsAndClampsZBike20Resistance) {
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 98), 5);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 99), 5);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 101), 5);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 102), 5);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 0), 0);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0"), 999), 15);
}

TEST(FtmsBikeResistanceTest, KeepsRawResistanceForOtherFtmsDeviceNames) {
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("ZBike2.0 Pro"), 100), 100);
    EXPECT_EQ(ftmsbike::normalizedResistanceForDevice(QStringLiteral("Other FTMS Bike"), 100), 100);
}

TEST(FtmsBikeResistanceTest, ConvertsDisplayedZBike20ResistanceBackToRawOnlyWhenNeeded) {
    EXPECT_EQ(ftmsbike::rawResistanceForDevice(QStringLiteral("ZBike2.0"), 0), 50);
    EXPECT_EQ(ftmsbike::rawResistanceForDevice(QStringLiteral("ZBike2.0"), 5), 100);
    EXPECT_EQ(ftmsbike::rawResistanceForDevice(QStringLiteral("ZBike2.0"), 15), 200);
    EXPECT_EQ(ftmsbike::rawResistanceForDevice(QStringLiteral("ZBike2.0"), -1), -1);
    EXPECT_EQ(ftmsbike::rawResistanceForDevice(QStringLiteral("ZBike2.0 Pro"), 5), 5);
}

// Synthetic target-power boundaries; the simulation packets below are from
// a separate Bodytone FTMS capture (Nov 25), not the SMB1 customer's raw logs.
TEST(FtmsBikeResistanceTest, Smb1NeverForwardsNativeErgTarget) {
    using Route = ftmsbike::Smb1Routing;
    for (const char *hex : {"054600", "055000", "05ff00", "050001", "052c01", "05"}) {
        const auto packet = QByteArray::fromHex(hex);
        EXPECT_EQ(ftmsbike::smb1Routing(true, true, packet), Route::DropNativePower);
        EXPECT_EQ(ftmsbike::smb1Routing(false, true, packet), Route::Default);
        EXPECT_EQ(ftmsbike::smb1Routing(true, false, packet), Route::Default);
    }
}

TEST(FtmsBikeResistanceTest, Smb1SimulationResumesAfterErg) {
    using Route = ftmsbike::Smb1Routing;
    EXPECT_EQ(ftmsbike::smb1Routing(true, true, QByteArray::fromHex("052c01")), Route::DropNativePower);
    for (const char *hex : {"11000000002833", "1100003a002833", "110000feff2833"}) {
        const auto packet = QByteArray::fromHex(hex);
        EXPECT_EQ(ftmsbike::smb1Routing(true, true, packet), Route::ResumeSimulation);
        EXPECT_EQ(ftmsbike::smb1Routing(false, true, packet), Route::Default);
        EXPECT_EQ(ftmsbike::smb1Routing(true, false, packet), Route::Default);
    }
    EXPECT_EQ(ftmsbike::smb1Routing(true, true, QByteArray::fromHex("11")), Route::Default);
    EXPECT_EQ(ftmsbike::smb1Routing(true, true, QByteArray::fromHex("07")), Route::Default);
    EXPECT_EQ(ftmsbike::smb1Routing(true, true, QByteArray()), Route::Default);
}
