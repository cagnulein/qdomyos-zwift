#include <QFile>
#include <QSettings>
#include "qzsettings.h"
#include <gtest/gtest.h>
#include "devices/trxappgateusbbike/trxappgateusbbike.h"

namespace {
const QByteArray sample = QByteArray::fromHex("f0b200c800050214003b003b000200000000fd");
}

TEST(TrxAppGateUsBikeParserTest, CompleteCompactFrame) {
    QByteArray buffer, packet;
    bool compact = false;
    ASSERT_TRUE(trxappgateusbbike::assembleIConsolePacket(buffer, sample, packet, compact));
    EXPECT_TRUE(compact);
    EXPECT_EQ(packet, sample);
    EXPECT_TRUE(buffer.isEmpty());
}

TEST(TrxAppGateUsBikeParserTest, EveryTwoFragmentSplit) {
    ASSERT_EQ(sample.size(), 19);
    for (int split = 1; split < 19; ++split) {
        QByteArray buffer, packet;
        bool compact = false;
        EXPECT_FALSE(trxappgateusbbike::assembleIConsolePacket(buffer, sample.left(split), packet, compact)) << split;
        EXPECT_TRUE(trxappgateusbbike::assembleIConsolePacket(buffer, sample.mid(split), packet, compact)) << split;
        EXPECT_TRUE(compact) << split;
        EXPECT_EQ(packet, sample) << split;
        EXPECT_TRUE(buffer.isEmpty());
    }
}

TEST(TrxAppGateUsBikeParserTest, ByteByByteFragments) {
    QByteArray buffer, packet;
    bool compact = false;
    for (int i = 0; i < 19; ++i) {
        EXPECT_EQ(trxappgateusbbike::assembleIConsolePacket(buffer, sample.mid(i, 1), packet, compact), i == 18) << i;
    }
    EXPECT_TRUE(compact);
    EXPECT_EQ(packet, sample);
}

TEST(TrxAppGateUsBikeParserTest, InvalidChecksumDoesNotPoisonNextFrame) {
    QByteArray buffer, packet, bad = sample;
    bool compact = false;
    bad[18] = char(0);
    EXPECT_FALSE(trxappgateusbbike::assembleIConsolePacket(buffer, bad, packet, compact));
    EXPECT_FALSE(compact);
    EXPECT_TRUE(buffer.isEmpty());
    EXPECT_TRUE(trxappgateusbbike::assembleIConsolePacket(buffer, sample, packet, compact));
    EXPECT_TRUE(compact);
}

TEST(TrxAppGateUsBikeParserTest, Legacy21ByteFramePassesThroughUnchanged) {
    QByteArray buffer, packet;
    bool compact = false;
    QByteArray legacy(21, char(1));
    legacy[0] = char(0xf0);
    legacy[1] = char(0xb2);
    EXPECT_FALSE(trxappgateusbbike::assembleIConsolePacket(buffer, sample.left(7), packet, compact));
    EXPECT_TRUE(trxappgateusbbike::assembleIConsolePacket(buffer, legacy, packet, compact));
    EXPECT_FALSE(compact);
    EXPECT_EQ(packet, legacy);
    EXPECT_TRUE(buffer.isEmpty());
}

TEST(TrxAppGateUsBikeParserTest, NewHeaderResynchronizesAfterLostFragment) {
    QByteArray buffer, packet;
    bool compact = false;
    EXPECT_FALSE(trxappgateusbbike::assembleIConsolePacket(buffer, sample.left(8), packet, compact));
    EXPECT_TRUE(trxappgateusbbike::assembleIConsolePacket(buffer, sample, packet, compact));
    EXPECT_TRUE(compact);
    EXPECT_EQ(packet, sample);
}

// Exercise the same entry point as the BLE callback with capture-relative time.
// The fixtures contain notification payloads only, without names or timestamps.
// Legacy HR is blanked (01 01) and the checksum recomputed.
class TrxBikeReplay : public ::testing::Test {
    QSettings settings;
    QMap<QString, QVariant> previous;

    void set(const QString &key, const QVariant &value) {
        previous.insert(key, settings.value(key));
        settings.setValue(key, value);
    }

  protected:
    void SetUp() override {
        set(QZSettings::speed_power_based, false);
        set(QZSettings::kcal_ignore_builtin, false);
        set(QZSettings::cadence_gain, 1.0);
        set(QZSettings::cadence_offset, 0.0);
        set(QZSettings::power_sensor_name, QStringLiteral("Disabled"));
        set(QZSettings::cadence_sensor_name, QStringLiteral("Disabled"));
        set(QZSettings::heart_rate_belt_name, QStringLiteral("Replay"));
#ifdef Q_OS_ANDROID
        set(QZSettings::ant_heart, false);
#endif
    }

    void TearDown() override {
        for (auto it = previous.cbegin(); it != previous.cend(); ++it) {
            if (it.value().isValid())
                settings.setValue(it.key(), it.value());
            else
                settings.remove(it.key());
        }
    }

    void replay(const QString &file, int type, int expected, bool compact, bool ignore = false) {
        settings.setValue(QZSettings::kcal_ignore_builtin, ignore);
        trxappgateusbbike bike(true, true, 0, 1.0);
        bike.refresh->stop();
        bike.bike_type = static_cast<trxappgateusbbike::TYPE>(type);
        QFile input(QStringLiteral(":/trx/") + file);
        ASSERT_TRUE(input.open(QIODevice::ReadOnly));
        QByteArray frame;
        int count = 0, last = 0, previousPower = 0;
        double distance = 0, calories = 0;
        while (!input.atEnd()) {
            const auto row = input.readLine().trimmed().split(',');
            ASSERT_EQ(row.size(), 2);
            const int ms = row[0].toInt();
            const auto part = QByteArray::fromHex(row[1]);
            bike.processNotification(part, QTime(0, 0).addMSecs(ms));
            frame += part;
            if (frame.size() < (compact ? 19 : 21))
                continue;
            ASSERT_EQ(frame.size(), compact ? 19 : 21);
            ASSERT_EQ(bike.lastPacket, frame);
            const auto pair = [&](int i) {
                return 100 * quint8(frame.at(i)) + quint8(frame.at(i + 1)) - (compact ? 0 : 101);
            };
            const double speed = pair(6) / 10.0;
            const int rpm = pair(8);
            const int power = int(rpm * 1.2);
            if (compact)
                distance = pair(12) / 100.0;
            else if (count)
                distance += speed * (ms - last) / 3600000.0;
            if (!ignore)
                calories = pair(compact ? 14 : 12);
            else if (count && (compact ? power > 0 : pair(16) > 0)) {
                // Legacy iConsole integrates the preceding sample before updating watts.
                const float weight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
                calories += metric::cyclingCaloriesPerMinute(compact ? power : previousPower, weight) *
                            (ms - last) / 60000.0;
            }
            previousPower = rpm ? pair(16) / 10 : 0;
            ASSERT_NEAR(bike.Speed.value(), speed, 1e-5);
            ASSERT_EQ(bike.Cadence.value(), rpm);
            ASSERT_NEAR(bike.Distance.value(), distance, 1e-5);
            ASSERT_NEAR(bike.KCal.value(), calories, 1e-5);
            ASSERT_NEAR(bike.m_watt.value(), compact ? power : pair(16) / 10.0, 1e-5);
            ASSERT_EQ(bike.Resistance.value(), compact ? 0 : quint8(frame.at(18)) - 1);
            ASSERT_EQ(bike.Heart.value(), 0);
            last = ms;
            ++count;
            frame.clear();
        }
        EXPECT_TRUE(frame.isEmpty());
        EXPECT_EQ(count, expected);
    }

    void reconnect() {
        trxappgateusbbike bike(true, true, 0, 1.0);
        bike.refresh->stop();
        bike.bike_type = trxappgateusbbike::ICONSOLE;
        bike.processNotification(sample, QTime(0, 0));
        bike.processNotification(sample.left(8), QTime(0, 0, 1));
        bike.resetCompactStream();
        bike.processNotification(sample.mid(8), QTime(0, 0, 2));
        EXPECT_TRUE(bike.compactIConsoleBuffer.isEmpty());
        bike.processNotification(sample, QTime(0, 0, 3));
        EXPECT_DOUBLE_EQ(bike.Distance.value(), 0.02);
        bike.processNotification(QByteArray::fromHex("f0b200c800000000000000000000000000006a"), QTime(0, 0, 4));
        EXPECT_DOUBLE_EQ(bike.Distance.value(), 0.02);
        bike.processNotification(sample, QTime(0, 0, 5));
        EXPECT_DOUBLE_EQ(bike.Distance.value(), 0.04);
    }
};

TEST_F(TrxBikeReplay, GetFitIncludingFragments) {
    replay(QStringLiteral("getfit0.csv"), 4, 1369, true);
    replay(QStringLiteral("getfit1.csv"), 4, 211, true);
}

TEST_F(TrxBikeReplay, IgnoreConsoleCalories) {
    replay(QStringLiteral("getfit0.csv"), 4, 1369, true, true);
}

TEST_F(TrxBikeReplay, ReconnectAndConsoleReset) { reconnect(); }

TEST_F(TrxBikeReplay, SenzS5000Issue4253) {
    replay(QStringLiteral("4253.csv"), 4, 4235, false);
    replay(QStringLiteral("4253.csv"), 4, 4235, false, true);
}

TEST_F(TrxBikeReplay, ReebokFR30Issue4410) {
    replay(QStringLiteral("4410.csv"), 22, 3034, false);
    replay(QStringLiteral("4410.csv"), 22, 3034, false, true);
}

TEST_F(TrxBikeReplay, EnerfitSPX9500Issue4119) {
    replay(QStringLiteral("4119.csv"), 19, 422, false);
    replay(QStringLiteral("4119.csv"), 19, 422, false, true);
}
