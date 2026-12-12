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
