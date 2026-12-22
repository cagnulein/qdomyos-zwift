#include "devices/wahookickrsnapbike/kickrfastgradepolicy.h"

#include <gtest/gtest.h>

using Policy = KickrFastGradePolicy;

namespace {
void send(Policy &policy, Policy::Time now, double terrain, double gear, bool feedback, std::uint16_t wireGrade) {
    const auto decision = policy.decide(now, terrain, gear, feedback);
    ASSERT_EQ(Policy::Send, decision.action);
    policy.sent(now, terrain, gear, decision.pulse, wireGrade);
}
}

TEST(KickrFastGradePolicy, OnlyOptInLegacyKickrWithoutWheelDiameter) {
    EXPECT_TRUE(Policy::enabledFor(true, true, false, false, true));
    EXPECT_FALSE(Policy::enabledFor(false, true, false, false, true));
    EXPECT_FALSE(Policy::enabledFor(true, false, false, false, true));
    EXPECT_FALSE(Policy::enabledFor(true, true, true, false, true));
    EXPECT_FALSE(Policy::enabledFor(true, true, false, true, true));
    EXPECT_FALSE(Policy::enabledFor(true, true, false, false, false));
}

TEST(KickrFastGradePolicy, ShiftCanSendWithoutWaitingForPreviousReplyButKeeps250msPacing) {
    Policy policy;
    send(policy, 0, -0.09, -2, false, 1);
    // Similar to the rapid series before the first lap in #5737.
    auto decision = policy.decide(99, -0.09, -1, false);
    EXPECT_EQ(Policy::Wait, decision.action);
    EXPECT_EQ(151, decision.delayMs);
    decision = policy.decide(250, -0.09, 0, false);
    EXPECT_EQ(Policy::Send, decision.action);
    EXPECT_NEAR(-0.09, decision.grade, 1e-9);
    EXPECT_FALSE(decision.pulse);
    policy.sent(250, -0.09, 0, false, 2);
    EXPECT_EQ(Policy::Wait, policy.decide(499, -0.09, 1, false).action);
    EXPECT_EQ(Policy::Send, policy.decide(500, -0.09, 1, false).action);
}

TEST(KickrFastGradePolicy, SlowAckDefersTerrainButLatestShiftBypassesIt) {
    Policy policy;
    send(policy, 0, -1.13, 0, false, 1);
    auto decision = policy.decide(750, -0.8, 0, false);
    EXPECT_EQ(Policy::Wait, decision.action);
    EXPECT_EQ(250, decision.delayMs);
    // Two more gear requests arrived before the lap marker. Resolve the
    // newest gear and terrain at send time, not the intermediate targets.
    decision = policy.decide(760, -0.7, 3, false);
    EXPECT_EQ(Policy::Send, decision.action);
    EXPECT_NEAR(2.3, decision.grade, 1e-9);
}

TEST(KickrFastGradePolicy, MatchingAckWakesLatestTerrainAfterPacing) {
    Policy policy;
    send(policy, 0, 0, 0, false, 100);
    EXPECT_FALSE(policy.acknowledged(100, 999));
    EXPECT_EQ(Policy::Wait, policy.decide(250, 1, 0, false).action);
    EXPECT_TRUE(policy.acknowledged(300, 100));
    auto decision = policy.decide(300, 2, 0, false);
    EXPECT_EQ(Policy::Send, decision.action);
    EXPECT_NEAR(2.0, decision.grade, 1e-9);
}

TEST(KickrFastGradePolicy, MissingAckCannotPermanentlyBlockTerrain) {
    Policy policy;
    send(policy, 0, 0, 0, false, 1);
    EXPECT_EQ(Policy::Wait, policy.decide(999, 1, 0, false).action);
    send(policy, 1000, 1, 0, false, 2);
    EXPECT_EQ(Policy::Wait, policy.decide(1500, 2, 0, false).action);
    EXPECT_EQ(Policy::Send, policy.decide(2000, 3, 0, false).action);
    EXPECT_FALSE(policy.acknowledged(3000, 1));
}

TEST(KickrFastGradePolicy, DeadbandIsCumulativeAndNeverHidesGearChange) {
    Policy policy;
    send(policy, 0, 1, 0, false, 1);
    EXPECT_TRUE(policy.acknowledged(150, 1));
    EXPECT_EQ(Policy::Skip, policy.decide(300, 1.04, 0, false).action);
    EXPECT_EQ(Policy::Send, policy.decide(300, 1.05, 0, false).action);
    EXPECT_EQ(Policy::Send, policy.decide(300, 1.01, 1, false).action);
}

TEST(KickrFastGradePolicy, ShiftFeedbackRestores350msAfterMatchingAck) {
    Policy policy;
    auto first = policy.decide(0, 1, 0, true);
    EXPECT_FALSE(first.pulse);
    send(policy, 0, 1, 0, true, 1);
    const auto up = policy.decide(250, 1, 1, true);
    EXPECT_EQ(Policy::Send, up.action);
    EXPECT_TRUE(up.pulse);
    EXPECT_NEAR(2.35, up.grade, 1e-9);
    policy.sent(250, 1, 1, true, 2);
    EXPECT_TRUE(policy.hasPulse());
    EXPECT_TRUE(policy.acknowledged(350, 1));
    EXPECT_FALSE(policy.acknowledged(400, 999));
    EXPECT_EQ(650, policy.decide(600, 1.1, 1, true).delayMs);
    EXPECT_TRUE(policy.acknowledged(650, 2));
    EXPECT_EQ(1, policy.decide(999, 1.1, 1, true).delayMs);
    const auto restore = policy.decide(1000, 1.1, 1, true);
    EXPECT_EQ(Policy::Send, restore.action);
    EXPECT_FALSE(restore.pulse);
    EXPECT_NEAR(2.1, restore.grade, 1e-9);
    policy.sent(1000, 1.1, 1, false, 3);
    EXPECT_FALSE(policy.hasPulse());
    EXPECT_EQ(Policy::Skip, policy.decide(1300, 1.1, 1, true).action);
}

TEST(KickrFastGradePolicy, MissingOrLatePulseAckCannotExtendRestoreDeadline) {
    for (bool lateAck : {false, true}) {
        Policy policy;
        send(policy, 0, 0, 0, true, 1);
        send(policy, 250, 0, 1, true, 2);
        if (lateAck) {
            EXPECT_TRUE(policy.acknowledged(1150, 2));
        }
        const auto waiting = policy.decide(1249, 0.02, 1, true);
        EXPECT_EQ(Policy::Wait, waiting.action);
        EXPECT_EQ(1, waiting.delayMs);
        const auto restore = policy.decide(1250, 0.02, 1, true);
        EXPECT_EQ(Policy::Send, restore.action);
        EXPECT_FALSE(restore.pulse);
        EXPECT_NEAR(1.02, restore.grade, 1e-9);
    }
}

TEST(KickrFastGradePolicy, RapidOppositeShiftReplacesPulseAndUsesLatestTerrain) {
    Policy policy;
    send(policy, 0, 0, 0, true, 1);
    send(policy, 250, 0, 1, true, 2);
    EXPECT_EQ(Policy::Wait, policy.decide(400, 0.1, 0, true).action);
    auto down = policy.decide(500, 0.1, 0, true);
    EXPECT_EQ(Policy::Send, down.action);
    EXPECT_TRUE(down.pulse);
    EXPECT_NEAR(-0.25, down.grade, 1e-9);
    policy.sent(500, 0.1, 0, true, 3);
    EXPECT_TRUE(policy.acknowledged(550, 2));
    EXPECT_EQ(600, policy.decide(900, 0.2, 0, true).delayMs);
    EXPECT_TRUE(policy.acknowledged(920, 3));
    EXPECT_EQ(Policy::Wait, policy.decide(1269, 0.2, 0, true).action);
    auto restore = policy.decide(1270, 0.2, 0, true);
    EXPECT_EQ(Policy::Send, restore.action);
    EXPECT_NEAR(0.2, restore.grade, 1e-9);
    EXPECT_FALSE(restore.pulse);
}

TEST(KickrFastGradePolicy, EarlierReplyWithSameGradeDoesNotAcknowledgePulse) {
    Policy policy;
    send(policy, 0, 0, 0, true, 7);
    send(policy, 250, -1.35, 1, true, 7);
    EXPECT_TRUE(policy.acknowledged(400, 7));
    EXPECT_EQ(500, policy.decide(750, -1.35, 1, true).delayMs);
    EXPECT_TRUE(policy.acknowledged(800, 7));
    EXPECT_EQ(Policy::Wait, policy.decide(1149, -1.35, 1, true).action);
    EXPECT_EQ(Policy::Send, policy.decide(1150, -1.35, 1, true).action);
}

TEST(KickrFastGradePolicy, ModeChangeCancelsFeedbackAndReconnectResetsPacing) {
    Policy policy;
    send(policy, 0, 0, 0, true, 1);
    send(policy, 250, 0, 1, true, 2);
    policy.cancelTarget();
    EXPECT_FALSE(policy.hasPulse());
    EXPECT_FALSE(policy.hasTarget());
    EXPECT_FALSE(policy.acknowledged(300, 2));
    EXPECT_EQ(Policy::Wait, policy.decide(300, 0, 1, true).action);
    const auto returnToSim = policy.decide(500, 0, 1, true);
    EXPECT_EQ(Policy::Send, returnToSim.action);
    EXPECT_FALSE(returnToSim.pulse);
    policy.sent(500, 0, 1, false, 3);
    policy.reset();
    EXPECT_EQ(Policy::Send, policy.decide(501, 0, 1, true).action);
}

TEST(KickrFastGradePolicy, ConfiguredFeedbackIsSignedAndHeldAfterAck) {
    Policy policy;
    policy.configureShiftFeedback(60, 125);
    send(policy, 0, 0, 0, true, 1);
    const auto down = policy.decide(250, 1, -1, true);
    ASSERT_EQ(Policy::Send, down.action);
    EXPECT_NEAR(-0.60, down.grade, 1e-9);
    EXPECT_TRUE(down.pulse);
    policy.sent(250, 1, -1, true, 2);
    ASSERT_TRUE(policy.acknowledged(450, 2));
    EXPECT_EQ(1, policy.decide(1699, 1.1, -1, true).delayMs);
    const auto restore = policy.decide(1700, 1.1, -1, true);
    EXPECT_EQ(Policy::Send, restore.action);
    EXPECT_NEAR(0.1, restore.grade, 1e-9);
    EXPECT_FALSE(restore.pulse);
}

TEST(KickrFastGradePolicy, LongFeedbackSettingsCannotExtendMissingAckTimeout) {
    Policy policy;
    policy.configureShiftFeedback(1000, 2000);
    send(policy, 0, 0, 0, true, 1);
    const auto up = policy.decide(250, 0, 1, true);
    ASSERT_EQ(Policy::Send, up.action);
    EXPECT_NEAR(2.0, up.grade, 1e-9);
    policy.sent(250, 0, 1, true, 2);
    ASSERT_TRUE(policy.acknowledged(1250, 2));
    EXPECT_EQ(Policy::Send, policy.decide(1250, 0, 1, true).action);
}
