#include <gtest/gtest.h>

#include "solef80treadmill/solef80treadmill.h"

TEST(SoleInitRetryStateTest, OnlyStartsAfterTheCurrentF63NotifyCccdIsEnabled) {
    SoleInitRetryState state;

    EXPECT_FALSE(state.beginAfterNotifyCccdWrite(false, true, true));
    EXPECT_FALSE(state.shouldRetry());
    EXPECT_FALSE(state.beginAfterNotifyCccdWrite(true, false, true));
    EXPECT_FALSE(state.shouldRetry());
    EXPECT_FALSE(state.beginAfterNotifyCccdWrite(true, true, false));
    EXPECT_FALSE(state.shouldRetry());

    EXPECT_TRUE(state.beginAfterNotifyCccdWrite(true, true, true));
    EXPECT_TRUE(state.shouldRetry());
    EXPECT_EQ(state.attemptCount(), 0);
}

TEST(SoleInitRetryStateTest, IdentityProbeIsBoundedToThreeAttempts) {
    SoleInitRetryState state;
    ASSERT_TRUE(state.beginAfterNotifyCccdWrite(true, true, true));

    for (int attempt = 0; attempt < 3; ++attempt) {
        ASSERT_TRUE(state.shouldRetry());
        state.recordAttempt();
    }

    EXPECT_EQ(state.attemptCount(), 3);
    EXPECT_FALSE(state.shouldRetry());
    state.recordAttempt();
    EXPECT_EQ(state.attemptCount(), 3);
    EXPECT_FALSE(state.receiveNotification(QByteArray::fromHex("5b0210005d")));
    EXPECT_TRUE(state.receiveNotification(QByteArray::fromHex("5b08f0900000b40a0f125d")));
    EXPECT_FALSE(state.shouldRetry());
    EXPECT_TRUE(state.takeResponse());
    EXPECT_FALSE(state.takeResponse());
}

TEST(SoleInitRetryStateTest, IgnoresNotificationsBeforeAnyInitWrite) {
    SoleInitRetryState state;
    ASSERT_TRUE(state.beginAfterNotifyCccdWrite(true, true, true));

    EXPECT_FALSE(state.receiveNotification(QByteArray::fromHex("5b08f0900000b40a0f125d")));
    EXPECT_TRUE(state.shouldRetry());
    EXPECT_FALSE(state.takeResponse());

    state.recordAttempt();
    EXPECT_TRUE(state.receiveNotification(QByteArray::fromHex("5b08f0900000b40a0f125d")));
    EXPECT_TRUE(state.takeResponse());
}

TEST(SoleInitRetryStateTest, DisconnectWhileRetryingRequiresNewCccdSuccess) {
    SoleInitRetryState state;
    ASSERT_TRUE(state.beginAfterNotifyCccdWrite(true, true, true));
    state.recordAttempt();
    state.cancel();

    EXPECT_FALSE(state.shouldRetry());
    EXPECT_EQ(state.attemptCount(), 0);
    EXPECT_FALSE(state.receiveNotification(QByteArray::fromHex("5b08f0900000b40a0f125d")));

    EXPECT_FALSE(state.beginAfterNotifyCccdWrite(true, false, true));
    EXPECT_FALSE(state.shouldRetry());
    EXPECT_TRUE(state.beginAfterNotifyCccdWrite(true, true, true));
    EXPECT_TRUE(state.shouldRetry());
}

TEST(SoleTelemetryGuardTest, RejectsCommandRepliesUntilRealTelemetryArrives) {
    SoleTelemetryGuard guard;
    EXPECT_FALSE(guard.isFresh(1000));
    EXPECT_FALSE(guard.recordVendorPacket(QByteArray::fromHex("5b0203015d"), 1000));
    EXPECT_FALSE(guard.recordVendorPacket(QByteArray::fromHex("5b0400f14f4b5d"), 1100));
    EXPECT_FALSE(guard.isFresh(1200));

    QByteArray malformed(18, char(0));
    EXPECT_FALSE(guard.recordVendorPacket(malformed, 1500));
    QByteArray telemetry(18, char(0));
    telemetry[0] = char(0x5b);
    telemetry[1] = char(0x0f);
    telemetry[2] = char(0x06);
    telemetry[17] = char(0x5d);
    EXPECT_TRUE(guard.recordVendorPacket(telemetry, 2000));
    EXPECT_TRUE(guard.isFresh(6999));
    EXPECT_TRUE(guard.isFresh(7000));
    EXPECT_FALSE(guard.isFresh(7001));
    EXPECT_FALSE(guard.isFresh(1999));

    guard.reset();
    EXPECT_FALSE(guard.isFresh(2001));
}

TEST(SoleTelemetryGuardTest, RejectsNonTelemetryEvenWithValidDelimiters) {
    SoleTelemetryGuard guard;
    QByteArray wrongHeader(18, char(0));
    wrongHeader[0] = char(0x5b);
    wrongHeader[17] = char(0x5d);
    EXPECT_FALSE(guard.recordVendorPacket(wrongHeader, 300));
    EXPECT_FALSE(guard.isFresh(301));
    EXPECT_TRUE(guard.recordVendorPacket(QByteArray::fromHex("5b0f06023b00000000000a0001000000015d"), 400));
    EXPECT_TRUE(guard.isFresh(401));
}

TEST(SolePassiveRepliesTest, AckOnlyInResponseToValidVendorNotification) {
    SolePassiveReplies replies;
    EXPECT_TRUE(replies.nextReply(1000).isEmpty());
    replies.observe(QByteArray::fromHex("5b0f06023b00000000000a0001000000015d"), 1000);
    EXPECT_EQ(replies.nextReply(1001), QByteArray::fromHex("5b0400064f4b5d"));
    replies.observe(QByteArray::fromHex("5b0210005d"), 1100);
    EXPECT_EQ(replies.nextReply(1101), QByteArray::fromHex("5b0400104f4b5d"));
    replies.observe(QByteArray::fromHex("5b030901005d"), 1200);
    EXPECT_EQ(replies.nextReply(1201), QByteArray::fromHex("5b0400094f4b5d"));
    replies.observe(QByteArray::fromHex("5b0400064f4b5d"), 1300); // incoming ACK
    EXPECT_TRUE(replies.nextReply(1301).isEmpty());
}

TEST(SolePassiveRepliesTest, StateEchoIsReceivedOnlyFreshAndSingleUse) {
    SolePassiveReplies replies;
    replies.observe(QByteArray::fromHex("5b0203035d"), 1000);
    replies.observe(QByteArray::fromHex("5b0203045d"), 1100);
    EXPECT_EQ(replies.pendingCount(), 1);
    EXPECT_EQ(replies.nextReply(1101), QByteArray::fromHex("5b0203045d"));
    EXPECT_TRUE(replies.nextReply(1102).isEmpty());
    replies.observe(QByteArray::fromHex("5b0203065d"), 2000);
    EXPECT_TRUE(replies.nextReply(2901).isEmpty());
    replies.observe(QByteArray::fromHex("5b0203025d"), 3000); // unknown state
    EXPECT_TRUE(replies.nextReply(3001).isEmpty());
}

TEST(SolePassiveRepliesTest, MalformedPacketNoAckAndRepeatedTelemetryCoalesces) {
    SolePassiveReplies replies;
    replies.observe(QByteArray::fromHex("5b02030300"), 1000);
    replies.observe(QByteArray::fromHex("5b0f06023b00000000000a0001000000015d"), 1001);
    replies.observe(QByteArray::fromHex("5b0f06023b00000000000a0301000000015d"), 1002);
    EXPECT_EQ(replies.pendingCount(), 1);
    EXPECT_EQ(replies.nextReply(1003), QByteArray::fromHex("5b0400064f4b5d"));
    EXPECT_TRUE(replies.nextReply(1004).isEmpty());
    replies.observe(QByteArray::fromHex("5b08f0900000b40a0f125d"), 2000); // identity
    EXPECT_TRUE(replies.nextReply(2001).isEmpty());
    replies.reset();
    EXPECT_EQ(replies.pendingCount(), 0);
}

TEST(SolePassiveRepliesTest, ExactOptInAndNoMotorModeEcho) {
    EXPECT_TRUE(SolePassiveReplies::useAckOnly(QStringLiteral("F80"), true));
    EXPECT_FALSE(SolePassiveReplies::useAckOnly(QStringLiteral("F80"), false));
    for (const auto &name : {"F80 Plus", "F85", "F63", "TRX7.5", "TT8", ""})
        EXPECT_FALSE(SolePassiveReplies::useAckOnly(QString::fromLatin1(name), true));
    SolePassiveReplies replies;
    for (const auto &hex : {"5b0203015d", "5b0203035d", "5b0203045d", "5b0203065d",
                            "5b0203075d", "5b0203805d", "5b0400404f4b5d", "5b1340005d"}) {
        replies.observe(QByteArray::fromHex(hex), 0, false);
        EXPECT_TRUE(replies.nextReply(0).isEmpty());
    }
}

// Complete vendor RX capture, BLE identifiers removed. Relative milliseconds, no wall-clock waits.
TEST(SolePassiveRepliesTest, LegacyConsoleReplay) {
    const char *frames[] = {
        "5b08f092010178050f125d",
        "5b0210005d",
        "5b0203805d",
        "5b030901005d",
        "5b0f0600290001000100140001000000015d",
        "5b13400101010101010101010101010101010101015d",
        "5b13400001010101010101010101010101010101015d",
        "5b13005d",
        "5b13400000010101010101010101010101010101015d",
        "5b13400100010101010101010101010101010101015d",
        "5b02005d",
        "5b0a32005e000300030c00005d",
        "5b0a005d",
        "5b030902005d",
        "5b03005d",
        "5b03105d",
    };
    const struct { int ms; int frame; } events[] = {
        {0, 0}, {5, 1}, {169, 2}, {492, 2}, {773, 2}, {997, 1}, {1092, 3},
        {1394, 4}, {1574, 5}, {1878, 6}, {1990, 1}, {2198, 6}, {2474, 5}, {2796, 6},
        {2987, 1}, {3080, 6}, {3395, 5}, {3681, 5}, {3979, 7}, {4295, 5}, {4577, 5},
        {4898, 6}, {4991, 1}, {5176, 6}, {5497, 5}, {5781, 6}, {5984, 1}, {6099, 6},
        {6375, 5}, {6699, 5}, {6999, 7}, {7278, 5}, {7599, 5}, {7879, 6}, {7990, 1},
        {8198, 6}, {8480, 5}, {8802, 6}, {8987, 1}, {9094, 6}, {9401, 5}, {9676, 5},
        {9973, 7}, {10293, 5}, {10595, 5}, {10894, 6}, {10984, 1}, {11175, 6}, {11496, 5},
        {11775, 6}, {11982, 1}, {12095, 6}, {12375, 5}, {12694, 5}, {12976, 7}, {13296, 5},
        {13577, 5}, {13896, 6}, {13987, 1}, {14194, 6}, {14478, 5}, {14795, 6}, {14980, 1},
        {15074, 6}, {15396, 5}, {15674, 5}, {15993, 7}, {16294, 5}, {16594, 5}, {16894, 6},
        {16989, 1}, {17174, 6}, {17495, 5}, {17795, 6}, {17982, 1}, {18095, 6}, {18376, 5},
        {18692, 5}, {18973, 7}, {19292, 5}, {19573, 5}, {19891, 6}, {19966, 1}, {20193, 8},
        {20493, 5}, {20792, 9}, {20979, 1}, {21093, 9}, {21374, 5}, {21692, 5}, {21973, 7},
        {22293, 5}, {22592, 5}, {22896, 9}, {22988, 1}, {23174, 9}, {23494, 5}, {23795, 9},
        {23981, 1}, {24094, 9}, {24395, 5}, {24695, 5}, {24994, 7}, {25293, 5}, {25574, 5},
        {25895, 9}, {25989, 1}, {26192, 9}, {26493, 5}, {26793, 9}, {26980, 1}, {27093, 9},
        {27392, 5}, {27694, 5}, {27994, 7}, {28297, 5}, {28594, 5}, {28895, 9}, {28986, 1},
        {29193, 9}, {29494, 5}, {29795, 9}, {29981, 1}, {30096, 9}, {30397, 5}, {30692, 5},
        {30975, 7}, {31294, 5}, {31574, 5}, {31893, 9}, {31985, 1}, {32192, 9}, {32495, 5},
        {32794, 9}, {32982, 1}, {33093, 9}, {33398, 5}, {33699, 5}, {33996, 7}, {34297, 5},
        {34598, 5}, {34900, 9}, {34991, 1}, {35201, 9}, {35501, 5}, {35802, 9}, {35985, 1},
        {36077, 9}, {36397, 5}, {36699, 5}, {36997, 7}, {37298, 5}, {37595, 5}, {37892, 9},
        {37988, 1}, {38196, 9}, {38520, 5}, {38797, 9}, {38983, 1}, {39099, 9}, {39397, 5},
        {39695, 5}, {39995, 7}, {40298, 5}, {40596, 5}, {40892, 9}, {40988, 1}, {41199, 9},
        {41499, 5}, {41799, 9}, {42002, 1}, {42100, 9}, {42401, 5}, {42701, 5}, {42998, 7},
        {43297, 5}, {43597, 5}, {43899, 9}, {43992, 1}, {44200, 9}, {44500, 5}, {44800, 9},
        {44982, 1}, {45098, 9}, {45398, 5}, {45698, 5}, {45995, 7}, {46297, 5}, {46598, 5},
        {46898, 9}, {46987, 1}, {47198, 9}, {47497, 5}, {47800, 9}, {48002, 1}, {48099, 9},
        {48402, 5}, {48701, 5}, {48997, 7}, {49299, 5}, {49596, 5}, {49899, 9}, {49988, 1},
        {50195, 9}, {50498, 5}, {50796, 9}, {50982, 1}, {51192, 9}, {51398, 5}, {51697, 5},
        {51995, 7}, {52297, 5}, {52597, 5}, {52917, 9}, {52991, 1}, {53199, 9}, {53498, 5},
        {53797, 9}, {54001, 1}, {54098, 2}, {54281, 0}, {54602, 2}, {54901, 2}, {54996, 1},
        {55205, 5}, {55506, 5}, {55791, 5}, {55989, 1}, {56106, 5}, {56403, 5}, {56701, 5},
        {57012, 7}, {57303, 5}, {57585, 5}, {57880, 5}, {57995, 1}, {58202, 5}, {58507, 5},
        {58804, 5}, {58990, 1}, {59103, 5}, {59403, 5}, {59701, 5}, {59984, 7}, {60302, 5},
        {60583, 5}, {60901, 5}, {60997, 1}, {61182, 5}, {61505, 5}, {61785, 5}, {61991, 1},
        {62101, 5}, {62385, 5}, {62702, 5}, {63000, 10}, {63301, 2}, {63583, 0}, {63786, 2},
        {63993, 1}, {64109, 11}, {64390, 11}, {64709, 11}, {65010, 12}, {65292, 11}, {65609, 11},
        {65891, 11}, {66001, 1}, {66190, 11}, {66511, 11}, {66790, 11}, {66998, 1}, {67120, 11},
        {67418, 11}, {67692, 11}, {68012, 12}, {68291, 11}, {68615, 11}, {68911, 11}, {68983, 1},
        {69191, 11}, {69509, 11}, {69793, 11}, {69999, 1}, {70109, 11}, {70409, 11}, {70691, 11},
        {70992, 12}, {71310, 11}, {71613, 11}, {71891, 11}, {72000, 1}, {72192, 11}, {72512, 11},
        {72818, 11}, {72997, 1}, {73093, 11}, {73411, 11}, {73692, 11}, {74015, 12}, {74292, 11},
        {74612, 11}, {74895, 11}, {75001, 1}, {75209, 11}, {75491, 11}, {75812, 11}, {75999, 1},
        {76107, 11}, {76393, 11}, {76721, 11}, {77029, 12}, {77289, 11}, {77609, 11}, {77907, 11},
        {78004, 1}, {78208, 11}, {78509, 11}, {78793, 11}, {78997, 1}, {79109, 11}, {79410, 11},
        {79685, 11}, {80004, 12}, {80305, 11}, {80605, 11}, {80905, 11}, {80998, 1}, {81185, 11},
        {81506, 11}, {81811, 11}, {81997, 1}, {82108, 11}, {82410, 11}, {82692, 11}, {83008, 12},
        {83309, 13}, {83592, 13}, {83895, 13}, {84006, 1}, {84249, 13}, {84519, 13}, {84819, 13},
        {84998, 1}, {85120, 13}, {85418, 13}, {85691, 13}, {85991, 14}, {86310, 13}, {86607, 13},
        {86909, 13}, {87000, 1}, {87236, 13}, {87511, 13}, {87795, 13}, {87994, 1}, {88090, 13},
        {88412, 13}, {88707, 13}, {89011, 14}, {89305, 13}, {89610, 13}, {89912, 13}, {90001, 1},
        {90194, 13}, {90511, 13}, {90808, 13}, {90996, 1}, {91110, 13}, {91404, 13}, {91704, 13},
        {92004, 15}, {92287, 13}, {92587, 13}, {92906, 13}, {92998, 1}, {93208, 13}, {93508, 13},
        {93807, 13}, {93992, 1}, {94103, 13}, {94405, 13}, {94686, 13}, {95003, 14}, {95304, 13},
    };
    SolePassiveReplies replies;
    SoleTelemetryGuard telemetry;
    int tick = 0, lastWrite = -300, samples = 0;
    int sent[256] = {};
    auto advance = [&](int until) {
        for (; tick < until; tick += 50) {
            if (tick - lastWrite < 300)
                continue;
            const auto response = replies.nextReply(tick);
            if (response.isEmpty())
                continue;
            ASSERT_EQ(response.size(), 7);
            EXPECT_EQ(response.left(3), QByteArray::fromHex("5b0400"));
            EXPECT_EQ(response.mid(4), QByteArray::fromHex("4f4b5d"));
            ++sent[quint8(response.at(3))];
            lastWrite = tick;
        }
    };
    for (const auto &event : events) {
        advance(event.ms);
        const auto packet = QByteArray::fromHex(frames[event.frame]);
        replies.observe(packet, event.ms, false);
        if (telemetry.recordVendorPacket(packet, event.ms)) {
            EXPECT_EQ(quint8(packet.at(10)), 20);
            ++samples;
        }
    }
    advance(97000);
    EXPECT_EQ(samples, 1);
    EXPECT_FALSE(telemetry.isFresh(97000));
    EXPECT_EQ(sent[0x06], 1);
    EXPECT_GT(sent[0x40], 0);
    EXPECT_GT(sent[0x32], 0);
    EXPECT_EQ(sent[0x03], 0);
    EXPECT_EQ(replies.pendingCount(), 0);
}
