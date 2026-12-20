#pragma once

#include <QByteArray>
#include <QSettings>
#include "qzsettings.h"
#include <gtest/gtest.h>

#include "devices/lifefitnesstreadmill/lifefitnesstreadmill.h"
#include "devices/deviceregistry.h"
#include <QBluetoothAddress>

TEST(LifeFitness95TFtmsParserTest, ParsesTheSanitizedTelemetryFixture) {
    const auto data = lifefitnesstreadmill::parseFtmsTreadmillData(
        QByteArray::fromHex("9e045c03e2022a00001e00ff7f0900ff7f0300ffffff1600"));

    ASSERT_TRUE(data.valid);
    ASSERT_TRUE(data.hasSpeed);
    EXPECT_DOUBLE_EQ(data.speedKmh, 8.6);
    ASSERT_TRUE(data.hasAverageSpeed);
    EXPECT_DOUBLE_EQ(data.averageSpeedKmh, 7.38);
    ASSERT_TRUE(data.hasDistance);
    EXPECT_DOUBLE_EQ(data.distanceMeters, 42.0);
    ASSERT_TRUE(data.hasInclination);
    EXPECT_DOUBLE_EQ(data.inclinationPercent, 3.0);
    ASSERT_TRUE(data.hasEnergy);
    EXPECT_DOUBLE_EQ(data.totalEnergyKcal, 3.0);
    ASSERT_TRUE(data.hasElapsedTime);
    EXPECT_EQ(data.elapsedSeconds, 22);
}

TEST(LifeFitness95TFtmsParserTest, RejectsAChoppedMeasurement) {
    const auto data = lifefitnesstreadmill::parseFtmsTreadmillData(QByteArray::fromHex("9e045c03"));

    EXPECT_FALSE(data.valid);
}

TEST(LifeFitness95TFtmsParserTest, DoesNotExposeFtmsSentinels) {
    const auto data = lifefitnesstreadmill::parseFtmsTreadmillData(
        QByteArray::fromHex("88000000ff7fff7fffffffffff"));

    ASSERT_TRUE(data.valid);
    EXPECT_FALSE(data.hasInclination);
    EXPECT_FALSE(data.hasEnergy);
}

TEST(LifeFitness95TGuestLoginTest, UsesTheStaticGuestProfile) {
    const auto profile = lifefitnesstreadmill::guestLoginProfile();

    EXPECT_EQ(profile.firstName, QByteArrayLiteral("QZ"));
    EXPECT_EQ(profile.lastName, QByteArrayLiteral("Guest"));
    EXPECT_EQ(profile.age, QByteArray::fromHex("23"));
    EXPECT_EQ(profile.gender, QByteArray::fromHex("00"));
    EXPECT_EQ(profile.language, QByteArrayLiteral("en"));
    EXPECT_EQ(profile.hmac.size(), 32);
    EXPECT_EQ(profile.hmac.left(31), QByteArray(31, '0'));
    EXPECT_EQ(profile.hmac.right(1), QByteArrayLiteral("1"));
    EXPECT_EQ(profile.weight, QByteArray::fromHex("c832"));
    EXPECT_EQ(profile.height, QByteArray::fromHex("a406"));
}

TEST(LifeFitness95TGuestLoginTest, OmitsAccountOnlyFields) {
    const auto profile = lifefitnesstreadmill::guestLoginProfile();

    EXPECT_TRUE(profile.email.isEmpty());
    EXPECT_FALSE(profile.writeEmail);
    EXPECT_FALSE(profile.writeMetricUnitsCharacteristic);
}


#include "devices/lifefitnessbike/lifefitnessbike.h"

TEST(LifeFitnessSE3HDBikeTest, SelectionIsExplicitAndPreservesLegacyDefault) {
    EXPECT_FALSE(lifefitnessbike::matchesDeviceName(QStringLiteral("LF0123456789ABCDEF"), false));
    EXPECT_TRUE(lifefitnessbike::matchesDeviceName(QStringLiteral("LF0123456789ABCDEF"), true));
    EXPECT_TRUE(lifefitnessbike::matchesDeviceName(QStringLiteral("lf0123456789ABC"), true));
    EXPECT_FALSE(lifefitnessbike::matchesDeviceName(QStringLiteral("LF123"), true));
    EXPECT_FALSE(lifefitnessbike::matchesDeviceName(QStringLiteral("BIKE0123456789ABCD"), true));
}

TEST(LifeFitnessSE3HDBikeTest, RepeatedDiscoveryCannotCreateSecondLifeFitnessDriver) {
    using Action = lifefitnessbike::DiscoveryAction;
    const auto name = QStringLiteral("LF0123456789ABCDEF");
    EXPECT_EQ(lifefitnessbike::discoveryAction(name, false, false, false), Action::NoMatch);
    EXPECT_EQ(lifefitnessbike::discoveryAction(name, true, false, false), Action::CreateBike);
    EXPECT_EQ(lifefitnessbike::discoveryAction(name, true, true, false), Action::KeepCurrent);
    EXPECT_EQ(lifefitnessbike::discoveryAction(name, false, true, false), Action::KeepCurrent);
    EXPECT_EQ(lifefitnessbike::discoveryAction(name, true, false, true), Action::KeepCurrent);
    EXPECT_EQ(lifefitnessbike::discoveryAction(QStringLiteral("OTHERBIKE"), true, true, false), Action::NoMatch);
}

TEST(LifeFitnessSE3HDBikeTest, LoginRequiresAcknowledgementAndExpectedNotificationInEitherOrder) {
    lifefitnessbike::LoginExchange exchange;
    exchange.begin(QByteArray::fromHex("07"));
    exchange.observe(QByteArray::fromHex("0401"));
    exchange.acknowledge();
    EXPECT_FALSE(exchange.complete());
    exchange.observe(QByteArray::fromHex("07"));
    EXPECT_TRUE(exchange.complete());
    exchange.begin(QByteArray::fromHex("0401"));
    exchange.observe(QByteArray::fromHex("0400"));
    EXPECT_FALSE(exchange.complete());
    exchange.observe(QByteArray::fromHex("0401"));
    EXPECT_FALSE(exchange.complete());
    exchange.acknowledge();
    EXPECT_TRUE(exchange.complete());
}

TEST(LifeFitnessSE3HDBikeTest, MissingStartNotificationCanBeRecoveredByRead) {
    lifefitnessbike::LoginExchange exchange;
    exchange.begin(QByteArray::fromHex("07"));
    EXPECT_FALSE(exchange.beginRecoveryRead(true)); // never read while the write is pending
    exchange.acknowledge();
    EXPECT_FALSE(exchange.beginRecoveryRead(false)); // notify-only characteristic
    ASSERT_TRUE(exchange.beginRecoveryRead(true));
    EXPECT_FALSE(exchange.complete());
    exchange.finishRecoveryRead(QByteArray::fromHex("07"));
    EXPECT_TRUE(exchange.complete());
    EXPECT_FALSE(exchange.beginRecoveryRead(true));
}

TEST(LifeFitnessSE3HDBikeTest, RecoveryReadSerializesLateNotificationAndRejectsWrongState) {
    lifefitnessbike::LoginExchange exchange;
    exchange.begin(QByteArray::fromHex("07"));
    exchange.acknowledge();
    ASSERT_TRUE(exchange.beginRecoveryRead(true));
    exchange.observe(QByteArray::fromHex("07"));
    EXPECT_FALSE(exchange.complete()); // do not write profile while the read is pending
    exchange.finishRecoveryRead(QByteArray::fromHex("07"));
    EXPECT_TRUE(exchange.complete());
    exchange.begin(QByteArray::fromHex("07"));
    exchange.acknowledge();
    ASSERT_TRUE(exchange.beginRecoveryRead(true));
    exchange.finishRecoveryRead(QByteArray::fromHex("0401"));
    EXPECT_FALSE(exchange.complete());
    EXPECT_FALSE(exchange.beginRecoveryRead(true));
}

TEST(LifeFitnessSE3HDBikeTest, StartIdleStateArmsOneGracePeriodOnlyAfterAck) {
    lifefitnessbike::LoginExchange exchange;
    exchange.begin(QByteArray::fromHex("07"));
    exchange.observe(QByteArray::fromHex("0400"));
    EXPECT_FALSE(exchange.armEarlyRecovery());
    exchange.acknowledge();
    EXPECT_TRUE(exchange.armEarlyRecovery());
    EXPECT_FALSE(exchange.armEarlyRecovery());
    EXPECT_FALSE(exchange.complete());
    exchange.observe(QByteArray::fromHex("07"));
    EXPECT_TRUE(exchange.complete());
    exchange.begin(QByteArray::fromHex("0401"));
    exchange.acknowledge();
    exchange.observe(QByteArray::fromHex("0400"));
    EXPECT_FALSE(exchange.armEarlyRecovery());
    exchange.observe(QByteArray::fromHex("0401"));
    EXPECT_TRUE(exchange.complete());
}

TEST(LifeFitnessSE3HDBikeTest, StartIdleDoesNotInterruptReadOrCompletedExchange) {
    lifefitnessbike::LoginExchange exchange;
    exchange.begin(QByteArray::fromHex("07"));
    exchange.acknowledge();
    ASSERT_TRUE(exchange.beginRecoveryRead(true));
    exchange.observe(QByteArray::fromHex("0400"));
    EXPECT_FALSE(exchange.armEarlyRecovery());
    exchange.finishRecoveryRead(QByteArray::fromHex("07"));
    EXPECT_TRUE(exchange.complete());
    EXPECT_FALSE(exchange.armEarlyRecovery());
    exchange.begin(QByteArray::fromHex("07"));
    exchange.observe(QByteArray::fromHex("07"));
    exchange.observe(QByteArray::fromHex("0400"));
    exchange.acknowledge();
    EXPECT_TRUE(exchange.complete());
    EXPECT_FALSE(exchange.armEarlyRecovery());
}

TEST(LifeFitnessSE3HDBikeTest, LoginAttemptsAreBoundedAndResetAfterSuccess) {
    lifefitnessbike::LoginAttempts attempts;
    EXPECT_EQ(attempts.startDelayMs(), 500);
    EXPECT_TRUE(attempts.begin());
    EXPECT_EQ(attempts.startDelayMs(), 1500);
    EXPECT_EQ(attempts.reconnectDelayMs(), 1000);
    EXPECT_TRUE(attempts.begin());
    EXPECT_EQ(attempts.startDelayMs(), 3000);
    EXPECT_TRUE(attempts.begin());
    EXPECT_EQ(attempts.reconnectDelayMs(), 10000);
    EXPECT_FALSE(attempts.canStart());
    EXPECT_FALSE(attempts.begin());
    EXPECT_EQ(attempts.count, 3);
    attempts.reset();
    EXPECT_EQ(attempts.startDelayMs(), 500);
    EXPECT_EQ(attempts.reconnectDelayMs(), 1000);
    EXPECT_TRUE(attempts.begin());
    EXPECT_EQ(attempts.count, 1);
}

TEST(LifeFitnessSE3HDBikeTest, GuestUsesSameProfileAndOmitsAccountFields) {
    const auto writes = lifefitnessbike::guestProfileWrites();
    ASSERT_EQ(writes.size(), 8);
    EXPECT_EQ(writes.at(0).first, QBluetoothUuid(quint16(0x2a8a)));
    EXPECT_EQ(writes.at(0).second, QByteArray("QZ"));
    EXPECT_EQ(writes.at(1).second, QByteArray("Guest"));
    EXPECT_EQ(writes.at(5).second, lifefitnesstreadmill::guestLoginProfile().hmac);
    EXPECT_EQ(writes.at(6).second, QByteArray::fromHex("c832"));
    EXPECT_EQ(writes.at(7).second, QByteArray::fromHex("a406"));
    for (const auto &field : writes)
        EXPECT_NE(field.first, QBluetoothUuid(quint16(0x2a87)));
}

TEST(LifeFitnessSE3HDBikeTest, ParsesIndoorBikeDataWithOptionalFields) {
    // Synthetic 2AD2 fixture: 30 km/h, 90 rpm, 1234 m, resistance 5,
    // power 200 W, energy 50 kcal, HR 150 bpm.
    const auto d = lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex("7403b80bb400d204003200c800320000000096"));
    ASSERT_TRUE(d.valid);
    EXPECT_TRUE(d.hasSpeed); EXPECT_DOUBLE_EQ(d.speed, 30);
    EXPECT_TRUE(d.hasCadence); EXPECT_DOUBLE_EQ(d.cadence, 90);
    EXPECT_TRUE(d.hasDistance); EXPECT_DOUBLE_EQ(d.distanceKm, 1.234);
    EXPECT_TRUE(d.hasResistance); EXPECT_DOUBLE_EQ(d.resistance, 5);
    EXPECT_TRUE(d.hasPower); EXPECT_EQ(d.power, 200);
    EXPECT_TRUE(d.hasEnergy); EXPECT_EQ(d.energy, 50);
    EXPECT_TRUE(d.hasHeart); EXPECT_EQ(d.heart, 150);
}

TEST(LifeFitnessSE3HDBikeTest, SplitFramesAndSentinels) {
    auto d = lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex("4100c800"));
    ASSERT_TRUE(d.valid); EXPECT_FALSE(d.hasSpeed); EXPECT_TRUE(d.hasPower); EXPECT_EQ(d.power, 200);
    d = lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex("4400ffffffffff7f"));
    ASSERT_TRUE(d.valid); EXPECT_FALSE(d.hasSpeed); EXPECT_FALSE(d.hasCadence); EXPECT_FALSE(d.hasPower);
}

TEST(LifeFitnessSE3HDBikeTest, RejectsTruncatedOptionalFields) {
    EXPECT_FALSE(lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex("7403b80bb400")).valid);
    EXPECT_FALSE(lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex("0000")).valid);
    EXPECT_FALSE(lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex("01")).valid);
}

TEST(LifeFitnessSE3HDBikeTest, ParsesCapturedSE3HDFramesWithMissingCadenceFlag) {
    // Sanitized 2AD2 notifications from a real SE3HD, QZ build 1772.
    struct Sample {
        const char *hex;
        double speed, cadence, distanceKm;
        int power, energy;
    };
    const Sample samples[] = {
        {"fa094a0656067c007b0023000001002a002b000100ffffff0a00", 16.10, 62, 0.035, 42, 1},
        {"fa090000fa0500006e006e0000010000002a000200ffffff1c00", 0, 0, 0.110, 0, 2},
        {"fa0900055d0544005f006e0000010019001c000200ffffff1f00", 12.80, 34, 0.110, 25, 2},
    };
    for (const auto &sample : samples) {
        SCOPED_TRACE(sample.hex);
        const auto d = lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex(sample.hex));
        ASSERT_TRUE(d.valid);
        ASSERT_TRUE(d.hasSpeed); EXPECT_DOUBLE_EQ(d.speed, sample.speed);
        ASSERT_TRUE(d.hasCadence); EXPECT_DOUBLE_EQ(d.cadence, sample.cadence);
        ASSERT_TRUE(d.hasDistance); EXPECT_DOUBLE_EQ(d.distanceKm, sample.distanceKm);
        ASSERT_TRUE(d.hasPower); EXPECT_EQ(d.power, sample.power);
        ASSERT_TRUE(d.hasResistance); EXPECT_DOUBLE_EQ(d.resistance, 0.1);
        ASSERT_TRUE(d.hasEnergy); EXPECT_EQ(d.energy, sample.energy);
        EXPECT_FALSE(d.hasHeart);
    }
}

TEST(LifeFitnessSE3HDBikeTest, StandardCadenceFlagLayoutsRemainUnchanged) {
    // Same fields with the correct cadence flag set.
    const auto flagged = lifefitnessbike::parseIndoorBikeData(
        QByteArray::fromHex("fe094a0656067c007b0023000001002a002b000100ffffff0a00"));
    ASSERT_TRUE(flagged.valid);
    ASSERT_TRUE(flagged.hasCadence); EXPECT_DOUBLE_EQ(flagged.cadence, 62);
    ASSERT_TRUE(flagged.hasDistance); EXPECT_DOUBLE_EQ(flagged.distanceKm, 0.035);
    ASSERT_TRUE(flagged.hasPower); EXPECT_EQ(flagged.power, 42);

    // Standard 0x09FA without instantaneous cadence: exactly 24 bytes.
    const auto standard = QByteArray::fromHex("fa094a0656067b0023000001002a002b000100ffffff0a00");
    ASSERT_EQ(standard.size(), 24);
    const auto d = lifefitnessbike::parseIndoorBikeData(standard);
    ASSERT_TRUE(d.valid);
    EXPECT_FALSE(d.hasCadence);
    ASSERT_TRUE(d.hasDistance); EXPECT_DOUBLE_EQ(d.distanceKm, 0.035);
    ASSERT_TRUE(d.hasPower); EXPECT_EQ(d.power, 42);
    ASSERT_TRUE(d.hasEnergy); EXPECT_EQ(d.energy, 1);
    EXPECT_FALSE(lifefitnessbike::parseIndoorBikeData(standard.chopped(1)).valid);
}

TEST(LifeFitnessSE3HDBikeTest, CapturedSE3HDHeartRateTransitions) {
    // Sanitized consecutive boundary samples from QZ build 1796:
    // no HR -> grip HR -> no HR. The console omits the cadence flag in both layouts.
    struct Sample {
        const char *hex;
        double speed, cadence, distanceKm;
        int power, energy, heart;
    };
    const Sample samples[] = {
        {"fa09ca087b077c0079007500000a005c003f000200ffffff1800", 22.50, 62, 0.117, 92, 2, -1},
        {"fa0bac0888077c0079007b00000a00590040000200ffffff521900", 22.20, 62, 0.123, 89, 2, 82},
        {"fa0bb608e30782007b00bf00000a005a0047000400ffffff532400", 22.30, 65, 0.191, 90, 4, 83},
        {"fa09ac08e8077e007b00c500000a00590048000400ffffff2500", 22.20, 63, 0.197, 89, 4, -1},
    };
    for (const auto &sample : samples) {
        SCOPED_TRACE(sample.hex);
        const auto d = lifefitnessbike::parseIndoorBikeData(QByteArray::fromHex(sample.hex));
        ASSERT_TRUE(d.valid);
        ASSERT_TRUE(d.hasSpeed); EXPECT_DOUBLE_EQ(d.speed, sample.speed);
        ASSERT_TRUE(d.hasCadence); EXPECT_DOUBLE_EQ(d.cadence, sample.cadence);
        ASSERT_TRUE(d.hasDistance); EXPECT_DOUBLE_EQ(d.distanceKm, sample.distanceKm);
        ASSERT_TRUE(d.hasResistance); EXPECT_DOUBLE_EQ(d.resistance, 1.0);
        ASSERT_TRUE(d.hasPower); EXPECT_EQ(d.power, sample.power);
        ASSERT_TRUE(d.hasEnergy); EXPECT_EQ(d.energy, sample.energy);
        EXPECT_EQ(d.hasHeart, sample.heart >= 0);
        if (sample.heart >= 0)
            EXPECT_EQ(d.heart, sample.heart);
    }
}

TEST(LifeFitnessSE3HDBikeTest, StandardHeartRateLayoutsRemainUnchanged) {
    // Correct cadence flag, same payload as the captured HR frame.
    const auto flagged = lifefitnessbike::parseIndoorBikeData(
        QByteArray::fromHex("fe0bac0888077c0079007b00000a00590040000200ffffff521900"));
    ASSERT_TRUE(flagged.valid);
    ASSERT_TRUE(flagged.hasCadence); EXPECT_DOUBLE_EQ(flagged.cadence, 62);
    ASSERT_TRUE(flagged.hasDistance); EXPECT_DOUBLE_EQ(flagged.distanceKm, 0.123);
    ASSERT_TRUE(flagged.hasPower); EXPECT_EQ(flagged.power, 89);
    ASSERT_TRUE(flagged.hasEnergy); EXPECT_EQ(flagged.energy, 2);
    ASSERT_TRUE(flagged.hasHeart); EXPECT_EQ(flagged.heart, 82);

    // Standard 0x0BFA without instantaneous cadence: exactly 25 bytes.
    const auto standard = QByteArray::fromHex("fa0bac08880779007b00000a00590040000200ffffff521900");
    ASSERT_EQ(standard.size(), 25);
    const auto d = lifefitnessbike::parseIndoorBikeData(standard);
    ASSERT_TRUE(d.valid);
    EXPECT_FALSE(d.hasCadence);
    ASSERT_TRUE(d.hasDistance); EXPECT_DOUBLE_EQ(d.distanceKm, 0.123);
    ASSERT_TRUE(d.hasPower); EXPECT_EQ(d.power, 89);
    ASSERT_TRUE(d.hasEnergy); EXPECT_EQ(d.energy, 2);
    ASSERT_TRUE(d.hasHeart); EXPECT_EQ(d.heart, 82);
    EXPECT_FALSE(lifefitnessbike::parseIndoorBikeData(standard.chopped(1)).valid);
}

class LifeFitnessSE3HDHeartTest : public ::testing::Test {
protected:
    class Bike : public lifefitnessbike {
    public:
        Bike() : lifefitnessbike(false) {}
        int externalCalls = 0;
        bool lastUpdateHeart = false;
        int externalHeart = 0;
        void update_hr_from_external(bool updateHeart = true) override {
            ++externalCalls;
            lastUpdateHeart = updateHeart;
            if (updateHeart) heartRate(externalHeart);
        }
    };
    void SetUp() override {
        QSettings settings;
        hadIgnore = settings.contains(QZSettings::heart_ignore_builtin);
        oldIgnore = settings.value(QZSettings::heart_ignore_builtin);
        settings.setValue(QZSettings::heart_ignore_builtin, false);
        hadBelt = settings.contains(QZSettings::heart_rate_belt_name);
        oldBelt = settings.value(QZSettings::heart_rate_belt_name);
        settings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("Disabled"));
    }
    void TearDown() override {
        QSettings settings;
        if (hadIgnore) settings.setValue(QZSettings::heart_ignore_builtin, oldIgnore);
        else settings.remove(QZSettings::heart_ignore_builtin);
        if (hadBelt) settings.setValue(QZSettings::heart_rate_belt_name, oldBelt);
        else settings.remove(QZSettings::heart_rate_belt_name);
    }
    void receive(Bike &bike, const char *hex) { bike.receiveData(QByteArray::fromHex(hex)); }
    void tick(Bike &bike) { bike.phase = lifefitnessbike::Phase::Ready; bike.update(); }
    void disconnect(Bike &bike) { bike.clearServices(); }
    bool hadBelt = false, hadIgnore = false;
    QVariant oldBelt, oldIgnore;
};

TEST_F(LifeFitnessSE3HDHeartTest, ReleasesBikeHeartOnlyForCompleteNoHeartFrame) {
    Bike bike;
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    EXPECT_EQ(bike.currentHeart().value(), 93);
    // Split and truncated notifications are not proof that the grips were released.
    receive(bike, "41008a00");
    receive(bike, "fa090005");
    EXPECT_EQ(bike.currentHeart().value(), 93);
    receive(bike, "fa090005a70b3c009a00ee020011001900c7001300ffffff5b00");
    EXPECT_EQ(bike.currentHeart().value(), 0);
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    EXPECT_EQ(bike.currentHeart().value(), 93);
}

TEST_F(LifeFitnessSE3HDHeartTest, DoesNotClearOrOverrideExternalHeart) {
    Bike bike;
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    QSettings().setValue(QZSettings::heart_rate_belt_name, QStringLiteral("External sensor"));
    bike.heartRate(145); // The selected belt supplied a newer measurement.
    receive(bike, "fa090005a70b3c009a00ee020011001900c7001300ffffff5b00");
    EXPECT_EQ(bike.currentHeart().value(), 145);
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    receive(bike, "fa090005a70b3c009a00ee020011001900c7001300ffffff5b00");
    EXPECT_EQ(bike.currentHeart().value(), 145);
}

TEST_F(LifeFitnessSE3HDHeartTest, UpdatesIosMetricsWhileKeepingBikeHeart) {
    Bike bike;
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    tick(bike);
    EXPECT_GE(bike.externalCalls, 1);
    EXPECT_FALSE(bike.lastUpdateHeart);
    EXPECT_EQ(bike.currentHeart().value(), 93);
    receive(bike, "fa090005a70b3c009a00ee020011001900c7001300ffffff5b00");
    tick(bike);
    EXPECT_GE(bike.externalCalls, 2);
    EXPECT_TRUE(bike.lastUpdateHeart);
}

TEST_F(LifeFitnessSE3HDHeartTest, DisconnectClearsOnlyBikeOwnedHeart) {
    Bike bike;
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    disconnect(bike);
    EXPECT_EQ(bike.currentHeart().value(), 0);
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    bike.heartRate(145);
    disconnect(bike);
    EXPECT_EQ(bike.currentHeart().value(), 145);
}

TEST_F(LifeFitnessSE3HDHeartTest, IgnoreBuiltinUsesExternalAndRestoresDeviceWhenDisabled) {
    Bike bike;
    bike.externalHeart = 145;
    QSettings().setValue(QZSettings::heart_ignore_builtin, true);
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    EXPECT_EQ(bike.currentHeart().value(), 145);
    QSettings().setValue(QZSettings::heart_ignore_builtin, false);
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    EXPECT_EQ(bike.currentHeart().value(), 93);
}

TEST_F(LifeFitnessSE3HDHeartTest, ReleaseFallsBackToExternalWatch) {
    Bike bike;
    bike.externalHeart = 146;
    receive(bike, "fa0b640a7f098c008700bc00000d008a0072000400ffffff5d1d00");
    EXPECT_EQ(bike.currentHeart().value(), 93);
    receive(bike, "fa090005a70b3c009a00ee020011001900c7001300ffffff5b00");
    EXPECT_EQ(bike.currentHeart().value(), 146);
}

TEST_F(LifeFitnessSE3HDHeartTest, RegistryRespectsBikeOptInAndLegacyTreadmill) {
    QSettings settings;
    const bool had = settings.contains(QZSettings::life_fitness_se3hd_bike);
    const QVariant previous = settings.value(QZSettings::life_fitness_se3hd_bike);
    QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("11:22:33:44:55:66")),
                              QStringLiteral("LF1234567890123"), 0);
    settings.setValue(QZSettings::life_fitness_se3hd_bike, false);
    const auto *treadmill = DeviceRegistry::match(info);
    EXPECT_NE(treadmill, nullptr);
    if (treadmill) EXPECT_EQ(treadmill->id, QStringLiteral("lifefitnesstreadmill"));
    settings.setValue(QZSettings::life_fitness_se3hd_bike, true);
    const auto *bike = DeviceRegistry::match(info);
    EXPECT_NE(bike, nullptr);
    if (bike) EXPECT_EQ(bike->id, QStringLiteral("lifefitnessbike"));
    if (had) settings.setValue(QZSettings::life_fitness_se3hd_bike, previous);
    else settings.remove(QZSettings::life_fitness_se3hd_bike);
}
