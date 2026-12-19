#include <gtest/gtest.h>
#include <QFile>
#include <QDir>
#include "devices/smartrowrower/smartrowprotocol.h"

using namespace SmartRowProtocol;

namespace {
// Synthetic records: explicit test data, not presented as captured BLE traffic.
QByteArray record(char type, const QByteArray &body, bool v3 = true) {
    QByteArray raw(1, type);
    raw += "00123";
    raw += body;
    if (raw.size() != 14)
        return {};
    if (v3)
        for (int i = 1; i <= 5; ++i)
            raw[i] = static_cast<char>(0x40 | (raw.at(i) & 0x0f));
    int sum = 0;
    for (char c : raw)
        sum += static_cast<unsigned char>(c);
    raw += QByteArray::number(sum & 0xff, 16).rightJustified(2, '0').toUpper();
    raw += '\r';
    return raw;
}
}

TEST(SmartRowProtocol, LegacyPreservesOriginalPacketAndTime) {
    QByteArray raw = record('a', "010203  ", false);
    ASSERT_EQ(raw.size(), 17);
    raw[14] = 'Z'; // a previously accepted legacy frame must stay accepted
    EXPECT_TRUE(accepts(raw, false));
    EXPECT_EQ(decode(raw, false), raw);
    EXPECT_EQ(elapsed(raw, false), QTime(1, 2, 3));
    StopState state;
    state.observe(record('f', "00---!--", false), false);
    EXPECT_FALSE(state.suppressesMetrics());
}

TEST(SmartRowProtocol, V310ChecksumAndDistanceDecode) {
    const auto raw = record('c', "181  358");
    ASSERT_EQ(raw.size(), 17);
    ASSERT_TRUE(accepts(raw, true));
    const auto packet = decode(raw, true);
    EXPECT_EQ(packet.mid(1, 5), QByteArray("00123"));
    EXPECT_EQ(packet.mid(6, 3), QByteArray("181"));
    EXPECT_EQ(packet.mid(6), raw.mid(6));
    auto damaged = raw;
    damaged[7] = '9';
    EXPECT_FALSE(accepts(damaged, true));
    EXPECT_FALSE(accepts(raw.left(16), true));
    EXPECT_TRUE(accepts(damaged, false));
}

TEST(SmartRowProtocol, V310MinuteBoundaries) {
    EXPECT_EQ(elapsed(decode(record('a', "00058   "), true), true), QTime(0, 0, 58));
    EXPECT_EQ(elapsed(decode(record('a', "00100   "), true), true), QTime(0, 1, 0));
    EXPECT_EQ(elapsed(decode(record('a', "00159,  "), true), true), QTime(0, 1, 59));
    EXPECT_EQ(elapsed(decode(record('a', "00200   "), true), true), QTime(0, 2, 0));
    EXPECT_FALSE(elapsed(decode(record('a', "00160   "), true), true).isValid());
}

TEST(SmartRowProtocol, V310StopSurvivesStaleMetricsUntilRunning) {
    StopState state;
    state.observe(record('f', "00---!--"), true);
    ASSERT_TRUE(state.suppressesMetrics());
    for (const auto &raw : {record('c', "181  358"), record('d', "200001  "), record('e', "318335  ")}) {
        ASSERT_TRUE(accepts(raw, true));
        state.observe(decode(raw, true), true);
        EXPECT_TRUE(state.suppressesMetrics());
    }
    state.observe(record('f', "00--- --"), true);
    EXPECT_FALSE(state.suppressesMetrics());
    state.observe(record('f', "00---!--"), true);
    state.reset();
    EXPECT_FALSE(state.suppressesMetrics());
}

TEST(SmartRowProtocol, HistoricalReplay) {
    const QString dir = qEnvironmentVariable("QZ_SMARTROW_REPLAY_DIR");
    if (dir.isEmpty())
        GTEST_SKIP() << "Historical attachments are fetched by the separate replay CI step";
    for (const char *name : {"340-legacy.hex", "1485-legacy.hex", "4742-v310.hex"}) {
        SCOPED_TRACE(name);
        QFile file(QDir(dir).filePath(QString::fromLatin1(name)));
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        const bool v3 = QByteArray(name).contains("v310");
        int seen = 0, accepted = 0, validMetrics = 0;
        StopState state;
        while (!file.atEnd()) {
            const QByteArray line = file.readLine().trimmed();
            if (line.isEmpty())
                continue;
            const auto raw = QByteArray::fromHex(line);
            ASSERT_EQ(raw.size(), 17);
            ASSERT_TRUE(isRecord(raw.at(0)));
            ++seen;
            if (!accepts(raw, v3)) {
                ASSERT_TRUE(v3);
                ASSERT_FALSE(checksumOk(raw));
                continue;
            }
            ++accepted;
            const auto packet = decode(raw, v3);
            if (!v3) {
                EXPECT_EQ(packet, raw);
            } else {
                EXPECT_EQ(packet.mid(6), raw.mid(6));
                for (int i = 1; i <= 5; ++i)
                    EXPECT_EQ(packet.at(i), char((static_cast<unsigned char>(raw.at(i)) & 15) | 0x30));
            }
            state.observe(packet, v3);
            if (packet.at(0) == 'c' || packet.at(0) == 'd' || packet.at(0) == 'e')
                ++validMetrics;
        }
        EXPECT_GT(seen, 0);
        EXPECT_GT(accepted, 0);
        EXPECT_GT(validMetrics, 0);
        if (!v3)
            EXPECT_EQ(accepted, seen);
    }
}
