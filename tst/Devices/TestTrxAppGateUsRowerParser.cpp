#include <gtest/gtest.h>
#include <QByteArray>
#include <limits>
#include <QStringList>
#include "devices/deviceregistry.h"
#include "qzsettings.h"

#include "devices/trxappgateusbrower/trxappgateusbrower.h"

TEST(DknTc174RegistryTest, MirrorsOptInAndExplicitFtmsGuards) {
    struct RestoreSettings {
        QSettings settings;
        QStringList keys{QZSettings::dkn_h2o_ar_tc174, QZSettings::ftms_bike, QZSettings::ftms_rower};
        QVariantList values;
        QList<bool> present;
        RestoreSettings() {
            for (const auto &key : keys) {
                present.append(settings.contains(key));
                values.append(settings.value(key));
            }
        }
        ~RestoreSettings() {
            for (int i = 0; i < keys.size(); ++i) {
                if (present[i])
                    settings.setValue(keys[i], values[i]);
                else
                    settings.remove(keys[i]);
            }
        }
    } saved;
    saved.settings.setValue(QZSettings::ftms_bike, QZSettings::default_ftms_bike);
    saved.settings.setValue(QZSettings::ftms_rower, QZSettings::default_ftms_rower);
    QBluetoothDeviceInfo info(QBluetoothUuid(QStringLiteral("00000000-0000-0000-0000-000000000001")),
                              QStringLiteral("TC174"), 0);
    const auto &entries = DeviceRegistry::entries();
    const DeviceRegistry::Entry *dkn = nullptr;
    for (const auto &entry : entries) {
        if (entry.id == QStringLiteral("trxappgateusbrower")) {
            dkn = &entry;
            break;
        }
    }
    ASSERT_NE(nullptr, dkn);
    saved.settings.setValue(QZSettings::dkn_h2o_ar_tc174, false);
    EXPECT_FALSE(dkn->matches(DeviceRegistry::Context(info)));
    EXPECT_TRUE(DeviceRegistry::Context(info).isTrxAppGateUsbBikeTC);
    saved.settings.setValue(QZSettings::dkn_h2o_ar_tc174, true);
    EXPECT_TRUE(dkn->matches(DeviceRegistry::Context(info)));
    EXPECT_FALSE(DeviceRegistry::Context(info).isTrxAppGateUsbBikeTC);
    saved.settings.setValue(QZSettings::ftms_bike, QStringLiteral("TC174"));
    EXPECT_FALSE(dkn->matches(DeviceRegistry::Context(info)));
    saved.settings.setValue(QZSettings::ftms_bike, QZSettings::default_ftms_bike);
    saved.settings.setValue(QZSettings::ftms_rower, QStringLiteral("TC174"));
    EXPECT_FALSE(dkn->matches(DeviceRegistry::Context(info)));
    saved.settings.setValue(QZSettings::ftms_rower, QZSettings::default_ftms_rower);
    info.setServiceUuids({QBluetoothUuid(quint16(0x1826))});
    EXPECT_FALSE(dkn->matches(DeviceRegistry::Context(info)));
}


// Actual BLE notifications from the Odin R700 / i-Console+0132 support log,
// October 25, 2026. Only packet bytes are included; no user/device identifiers.
TEST(TrxAppGateUsbRowerParserTest, DecodesCapturedOdinR700Session) {
    struct Sample {
        const char *hex;
        int elapsed, strokes, cadence, distanceMeters, watts, paceSeconds, calories;
        double speed;
    };
    const Sample samples[] = {
        // Initial idle frame.
        {"f0b201e70101010101010101010101010101010102029e", 0, 0, 0, 0, 0, 0, 0, 0},
        // The machine reports distance and a cached pace before reporting cadence.
        {"f0b201e70101010101010102010101010101042d0202ce", 0, 0, 0, 1, 0, 224, 0, 0},
        {"f0b201e7010b0106011a011201020101014f071302023e", 10, 5, 25, 17, 78, 378, 1, 1800.0 / 378},
        {"f0b201e7011f010f011b012b010301010152083c0202a3", 30, 14, 26, 42, 81, 479, 2, 1800.0 / 479},
        // Highest recorded power: 111 W, not the ~700 W from the old parser.
        {"f0b201e7020c01130124013801040101020d0627020251", 71, 18, 35, 55, 111, 338, 3, 1800.0 / 338},
        // Paused, then still paused 25 seconds later.
        {"f0b201e70124010f0101012e01040101010101010202ff", 35, 14, 0, 45, 0, 0, 3, 0},
        {"f0b201e70201010f0101012e01040101010101010202dd", 60, 14, 0, 45, 0, 0, 3, 0},
        // Above the first two-digit distance field: 250 m.
        {"f0b201e7061a013c01180335010e01010147052f0202c9", 325, 59, 23, 250, 70, 286, 13, 1800.0 / 286},
        {"f0b201e70626013c01010335010e010101010101020246", 337, 59, 0, 250, 0, 0, 13, 0},
    };

    for (const auto &sample : samples) {
        SCOPED_TRACE(sample.hex);
        const auto metrics = trxappgateusbrower::iConsoleRowerMetricsFromPacket(QByteArray::fromHex(sample.hex));
        ASSERT_TRUE(metrics.valid);
        EXPECT_EQ(metrics.elapsed, sample.elapsed);
        EXPECT_EQ(metrics.strokes, sample.strokes);
        EXPECT_EQ(metrics.cadence, sample.cadence);
        EXPECT_EQ(metrics.distanceMeters, sample.distanceMeters);
        EXPECT_EQ(metrics.watts, sample.watts);
        EXPECT_EQ(metrics.paceSeconds, sample.paceSeconds);
        EXPECT_EQ(metrics.calories, sample.calories);
        EXPECT_EQ(metrics.heart, 0);
        EXPECT_EQ(metrics.resistance, 1);
        EXPECT_NEAR(metrics.speed, sample.speed, 0.000001);
    }
}

TEST(TrxAppGateUsbRowerParserTest, RejectsNonTelemetryAndShortPackets) {
    EXPECT_FALSE(trxappgateusbrower::iConsoleRowerMetricsFromPacket(
        QByteArray::fromHex("f0b701e70493")).valid);
    EXPECT_FALSE(trxappgateusbrower::iConsoleRowerMetricsFromPacket(
        QByteArray::fromHex("f0b201e7010101010101010101010101010101010202")).valid);
    EXPECT_FALSE(trxappgateusbrower::iConsoleRowerMetricsFromPacket(
        QByteArray::fromHex("f0b201e80101010101010101010101010101010102029e")).valid);
}

// The seven-byte identity was captured from the DKN H2O AR; it is not the
// twelve-byte FINNLO identity. The subsequent commands use the captured DKN sequence.
TEST(DknTc174ProtocolTest, RequiresOptInAndExactName) {
    EXPECT_FALSE(DknTc174Protocol::matches(QStringLiteral("TC174"), false));
    EXPECT_TRUE(DknTc174Protocol::matches(QStringLiteral("TC174"), true));
    EXPECT_TRUE(DknTc174Protocol::matches(QStringLiteral("tc174"), true));
    EXPECT_FALSE(DknTc174Protocol::matches(QStringLiteral("TC175"), true));
    EXPECT_FALSE(DknTc174Protocol::matches(QStringLiteral("TC1740"), true));
    EXPECT_FALSE(DknTc174Protocol::matches(QStringLiteral("I-CONSOLE+"), true));
}

TEST(DknTc174ProtocolTest, CapturedHandshakeAndStreaming) {
    using Cmd = DknTc174Protocol::Command;
    DknTc174Protocol p;
    const auto id = QByteArray::fromHex("5b81077401fd5d");
    const auto c2 = QByteArray::fromHex("5bc20631f95d");
    const auto telemetry = QByteArray::fromHex("5b830d0000000000000000905d");
    EXPECT_EQ(Cmd::None, p.receive(telemetry, 0));
    EXPECT_FALSE(p.streaming());
    EXPECT_EQ(Cmd::IdentityAck, p.receive(id, 0));
    EXPECT_EQ(QByteArray::fromHex("5bc10631f85d"), p.encode(Cmd::IdentityAck));
    EXPECT_EQ(Cmd::IdentityAck, p.receive(id, 100));
    EXPECT_EQ(Cmd::None, p.tick(899));
    EXPECT_EQ(Cmd::Initialize, p.tick(900));
    EXPECT_EQ(QByteArray::fromHex("5b820630b85d"), p.encode(Cmd::Initialize));
    EXPECT_EQ(Cmd::None, p.receive(c2, 1170));
    EXPECT_FALSE(p.streaming());
    EXPECT_EQ(Cmd::None, p.receive(telemetry, 1250));
    EXPECT_TRUE(p.streaming());
    EXPECT_EQ(Cmd::None, p.tick(10000));
    p.reset();
    EXPECT_FALSE(p.streaming());
    EXPECT_EQ(Cmd::None, p.tick(20000));
}

TEST(DknTc174ProtocolTest, DecodesCapturedTelemetryAndIdle) {
    auto m = DknTc174Protocol::decode(QByteArray::fromHex("5b830d15021d00520000445a5d"));
    ASSERT_TRUE(m.valid);
    EXPECT_EQ(141, m.paceSeconds);
    EXPECT_EQ(29, m.cadence);
    EXPECT_EQ(82, m.distanceMeters);
    EXPECT_EQ(68, m.heart);
    EXPECT_NEAR(1800.0 / 141, m.speed, 0.001);
    m = DknTc174Protocol::decode(QByteArray::fromHex("5b830d2e0117002b010000025d"));
    ASSERT_TRUE(m.valid);
    EXPECT_EQ(299, m.distanceMeters);
    EXPECT_EQ(106, m.paceSeconds);
    m = DknTc174Protocol::decode(QByteArray::fromHex("5b830d00000000df020000715d"));
    ASSERT_TRUE(m.valid);
    EXPECT_EQ(735, m.distanceMeters);
    EXPECT_EQ(0, m.cadence);
    EXPECT_EQ(0, m.speed);
    EXPECT_EQ(0, m.heart);
    EXPECT_FALSE(DknTc174Protocol::decode(QByteArray::fromHex("5bc20631f95d")).valid);
    EXPECT_FALSE(DknTc174Protocol::decode(QByteArray::fromHex("5b830d15021d00520000445b5d")).valid);
    EXPECT_FALSE(DknTc174Protocol::decode(QByteArray::fromHex("5b830d15021d00520000445a")).valid);
}

TEST(DknTc174ProtocolTest, RejectsInvalidAndFinnloIdentityAndBoundsRetries) {
    using Cmd = DknTc174Protocol::Command;
    DknTc174Protocol p;
    EXPECT_EQ(Cmd::None, p.receive(QByteArray::fromHex("5b81077401fd"), 0));
    EXPECT_EQ(Cmd::None, p.receive(QByteArray::fromHex("bb81077401fd5d"), 0));
    EXPECT_EQ(Cmd::None, p.receive(QByteArray::fromHex("5b81077401fc5d"), 0));
    EXPECT_EQ(Cmd::None, p.receive(QByteArray::fromHex("5b810c74011490010128d05d"), 0));
    EXPECT_EQ(Cmd::None, p.tick(100));
    EXPECT_EQ(Cmd::IdentityAck, p.receive(QByteArray::fromHex("5b81077401fd5d"), 100));
    EXPECT_EQ(Cmd::Initialize, p.tick(1000));
    EXPECT_EQ(Cmd::Initialize, p.tick(4000));
    EXPECT_EQ(Cmd::Initialize, p.tick(7000));
    EXPECT_EQ(Cmd::None, p.tick(10000));
    EXPECT_EQ(Cmd::None, p.tick(20000));
    EXPECT_FALSE(p.streaming());
}

TEST(DknTc174StrokeTotalsTest, IntegratesVariableRateAndFractionalStrokes) {
    DknTc174StrokeTotals totals;
    totals.update(0, 30, 100); // Existing console distance is not part of this workout.
    for (int i = 1; i <= 10; ++i)
        totals.update(i * 200, 30, 100 + i);
    EXPECT_EQ(1, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
    totals.update(3000, 60, 115); // Previous rate applies to the elapsed interval.
    EXPECT_EQ(1, totals.count());
    totals.update(4000, 60, 120);
    EXPECT_EQ(2, totals.count());
    EXPECT_NEAR(8, totals.averageMetres(), 1e-9); // 20 m / 2.5 strokes.
}

TEST(DknTc174StrokeTotalsTest, IdleAndZeroCountNeverProduceInvalidLength) {
    DknTc174StrokeTotals totals;
    totals.update(0, 0, 0);
    totals.update(1000, 0, 0);
    EXPECT_EQ(0, totals.count());
    EXPECT_EQ(0, totals.averageMetres());
    totals.update(2000, 30, 0);
    totals.update(3000, 0, 5);
    EXPECT_EQ(0, totals.count()); // Half a stroke stays internal.
    EXPECT_EQ(0, totals.averageMetres());
    totals.update(4000, 0, 5);
    totals.update(5000, 30, 5);
    totals.update(6000, 0, 10);
    EXPECT_EQ(1, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}

TEST(DknTc174StrokeTotalsTest, GapsAndReconnectPreserveTotalsWithoutCountingMissingTime) {
    DknTc174StrokeTotals totals;
    totals.update(0, 60, 0);
    totals.update(1000, 60, 10);
    totals.update(10000, 60, 100);
    EXPECT_EQ(1, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
    totals.update(11000, 60, 110);
    totals.interrupt(); // Disconnect; monotonic DKN clock restarts on reconnect.
    totals.update(0, 60, 200);
    totals.update(1000, 60, 210);
    EXPECT_EQ(3, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}

TEST(DknTc174StrokeTotalsTest, PauseResumeExcludesConsoleDistanceAndElapsedTime) {
    DknTc174StrokeTotals totals;
    totals.update(0, 60, 0);
    totals.update(1000, 60, 10);
    totals.interrupt(); // Same hook used on both pause and resume.
    totals.update(50000, 60, 500);
    totals.update(51000, 60, 510);
    EXPECT_EQ(2, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}

TEST(DknTc174StrokeTotalsTest, DuplicateAndReversedTimestampsDoNotReplaceBaseline) {
    DknTc174StrokeTotals totals;
    totals.update(1000, 60, 10);
    totals.update(1000, 120, 999);
    totals.update(500, 120, 999);
    totals.update(2000, 60, 20);
    EXPECT_EQ(1, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}

TEST(DknTc174StrokeTotalsTest, CounterResetRebaselinesWithoutNegativeDistance) {
    DknTc174StrokeTotals totals;
    totals.update(0, 60, 100);
    totals.update(1000, 60, 110);
    totals.update(2000, 60, 0);
    totals.update(3000, 60, 10);
    EXPECT_EQ(2, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}

TEST(DknTc174StrokeTotalsTest, ResetStartsNewWorkoutWithoutLeakingFractions) {
    DknTc174StrokeTotals totals;
    totals.update(0, 30, 0);
    totals.update(1000, 30, 5);
    totals.reset();
    EXPECT_EQ(0, totals.count());
    EXPECT_EQ(0, totals.averageMetres());
    totals.update(2000, 30, 5);
    totals.update(3000, 30, 10);
    EXPECT_EQ(0, totals.count());
    EXPECT_EQ(0, totals.averageMetres());
}

TEST(DknTc174StrokeTotalsTest, RejectsInvalidCadenceAndDistance) {
    DknTc174StrokeTotals totals;
    totals.update(0, 60, 0);
    totals.update(1000, std::numeric_limits<double>::quiet_NaN(), 10);
    totals.update(2000, 60, 20);
    totals.update(3000, -1, 30);
    totals.update(4000, 60, -1);
    totals.update(5000, std::numeric_limits<double>::infinity(), 50);
    totals.update(6000, 60, 60);
    totals.update(7000, 60, 70);
    EXPECT_EQ(1, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}

TEST(DknTc174StrokeTotalsTest, UsesTwoSecondFreshnessBoundary) {
    DknTc174StrokeTotals totals;
    totals.update(0, 60, 0);
    totals.update(2000, 60, 20);
    totals.update(4001, 60, 50);
    EXPECT_EQ(2, totals.count());
    EXPECT_NEAR(10, totals.averageMetres(), 1e-9);
}


