#include <gtest/gtest.h>

#include "devices/eslinkertreadmill/eslinkertreadmill.h"

// Frames from the Apple PacketLogger captures of the Gymax app attached to issue 2628
// (EsangLinker, notify fff1 / write fff2).

TEST(EslinkerHandshakeTest, HandshakeReplyEndsWithXor) {
    struct Vector {
        quint8 random;
        const char *reply;
    };
    const Vector vectors[] = {
        {0xcd, "a90801cd6d"}, {0x9b, "a908019b3b"}, {0x62, "a9080162c2"}, {0x57, "a9080157f7"}, {0x1d, "a908011dbd"},
        {0x9c, "a908019c3c"}, {0x97, "a908019737"}, {0x3e, "a908013e9e"}, {0xe8, "a90801e848"},
    };

    for (const auto &vector : vectors) {
        EXPECT_EQ(eslinkertreadmill::handshakeReply(vector.random), QByteArray::fromHex(vector.reply))
            << vector.reply;
    }
}

TEST(EslinkerHandshakeTest, PairReplyMatchesTheApp) {
    // nextInt and nextInt2 are the app's random values, recovered from its reply
    struct Vector {
        const char *request;
        int nextInt;
        int nextInt2;
        const char *reply;
    };
    const Vector vectors[] = {
        {"a90804f93d553602", 13, 10, "a908040d0a178237"}, // seed 0x36, case 0
        {"a90804d5ffd62a73", 12, 11, "a908040c0b178431"}, // seed 0x2a, case 0
        {"a908041ffebe619b", 2, 4, "a9080402040806ad"},   // seed 0x61, case 1
        {"a90804b042f84ae5", 11, 11, "a90804160b0b79ca"}, // seed 0x4a, case 2
        {"a90804dc21fd5cf9", 14, 1, "a908040f0e010eab"},  // seed 0x5c, case 2
        {"a90804d17faf50f4", 3, 13, "a9080410030d279c"},  // seed 0x50, case 2
        {"a9080424bc70e0ad", 2, 1, "a9080403020102a7"},   // seed 0xe0, case 2
        {"a90804e06b75e7bc", 2, 8, "a908041002080ab5"},   // seed 0xe7, case 3
        {"a90804e159c922f6", 11, 3, "a908040e210b0382"},  // seed 0x22, case 4
        {"a9080401be17a7aa", 13, 13, "a90804a91a0d0d16"}, // seed 0xa7, case 5
        {"a908049635197d62", 6, 6, "a90804240c06068d"},   // seed 0x7d, case 5
    };

    for (const auto &vector : vectors) {
        EXPECT_EQ(eslinkertreadmill::pairReply(QByteArray::fromHex(vector.request), vector.nextInt, vector.nextInt2),
                  QByteArray::fromHex(vector.reply))
            << vector.request;
    }
}

TEST(EslinkerHandshakeTest, PairReplySeedIsTheByteBeforeTheChecksum) {
    // Same random values, only byte 3 differs: the reply must not change.
    const QByteArray first = eslinkertreadmill::pairReply(QByteArray::fromHex("a90804f93d553602"), 13, 10);
    const QByteArray second = eslinkertreadmill::pairReply(QByteArray::fromHex("a90804003d553602"), 13, 10);
    EXPECT_EQ(first, second);
}

// From a QZ log in issue 2628 (Oct 4, 2024): the pairing request came glued to the first data frame. QZ had sent
// this reply 0.1 s earlier and the data followed, so the treadmill accepted it: the seed is byte 6 of the request.
TEST(EslinkerHandshakeTest, PairReplyIgnoresAGluedDataFrame) {
    const QByteArray request = QByteArray::fromHex("a908048d1257bbd6a9020d000000000000000000");
    ASSERT_EQ(request.length(), 20);
    EXPECT_EQ(eslinkertreadmill::pairReply(request, 12, 6), QByteArray::fromHex("a908040c064812f5"));
}

TEST(EslinkerHandshakeTest, PairReplyRejectsShortFrames) {
    EXPECT_TRUE(eslinkertreadmill::pairReply(QByteArray::fromHex("a90804"), 1, 1).isEmpty());
    EXPECT_TRUE(eslinkertreadmill::pairReply(QByteArray::fromHex("a9080401"), 1, 1).isEmpty());
    EXPECT_TRUE(eslinkertreadmill::pairReply(QByteArray::fromHex("a90804f93d5536"), 1, 1).isEmpty());
}
