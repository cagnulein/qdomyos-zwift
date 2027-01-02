#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "devices/fitshowtreadmill/fitshowcommandqueue.h"

// The FitShow treadmill driver writes what FitShowCommandQueue::tick() returns
// on every poll (200 ms) and passes every valid frame to onFrame(). These tests
// replay that loop and compare the packets on the wire:
//   "W 53 06" - a command written, "P" - status poll (51), "-" - nothing written.

namespace {

using Queue = FitShowCommandQueue;

std::string tickOnce(Queue &q, bool *fellBackToStop = nullptr) {
    const Queue::Tick t = q.tick();
    if (fellBackToStop)
        *fellBackToStop = t.fellBackToStop;
    switch (t.action) {
    case Queue::Action::Write:
        q.noteDispatched(t.payload.data(), t.payload.size());
        return "W " + Queue::hex(t.payload);
    case Queue::Action::PollStatus:
        EXPECT_EQ(std::vector<uint8_t>({0x51}), t.payload);
        return "P";
    default:
        return "-";
    }
}

std::vector<std::string> ticks(Queue &q, int n) {
    std::vector<std::string> out;
    for (int i = 0; i < n; ++i)
        out.push_back(tickOnce(q));
    return out;
}

// A frame from the treadmill without header, checksum and footer.
void receive(Queue &q, std::vector<uint8_t> body) { q.onFrame(body.data(), body.size()); }

bool wroteCommand(const std::vector<std::string> &wire, const std::string &command) {
    for (const std::string &s : wire)
        if (s == "W " + command)
            return true;
    return false;
}

const uint8_t kSpeed[] = {0x53, 0x02, 0x32, 0x00};
const uint8_t kStart[] = {0x53, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kStop[] = {0x53, 0x03};

} // namespace

TEST(FitShowCommandQueue, WorkoutTargetRequiresFullMatchingEchoAndIsWrittenOnce) {
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "workout target", true);
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    receive(q, {0x53, 0x02}); // ambiguous short ACK
    EXPECT_EQ("-", tickOnce(q));
    EXPECT_EQ("-", tickOnce(q));
    receive(q, {0x53, 0x02, 0x32, 0x01}); // same speed, different incline
    EXPECT_EQ("-", tickOnce(q));
    EXPECT_EQ("-", tickOnce(q));
    receive(q, {0x53, 0x02});
    EXPECT_EQ("-", tickOnce(q));
    EXPECT_EQ("P", tickOnce(q)); // retry budget exhausted
    EXPECT_TRUE(q.isEmpty());
}

TEST(FitShowCommandQueue, OrdinaryTargetStillAcceptsShortEcho) {
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "ordinary target");
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    receive(q, {0x53, 0x02});
    EXPECT_TRUE(q.isEmpty());
}

// Synthetic transport-boundary replay: tick alone does not dispatch a write.
TEST(FitShowCommandQueue, SyntheticV11EchoRequiresMatchingDispatch) {
    for (uint8_t command : {uint8_t(0x09), uint8_t(0x0a)}) {
        Queue q;
        if (command == 0x0a) q.enqueuePause(false, true);
        else { const uint8_t payload[] = {0x53, 0x09}; q.enqueue(payload, sizeof(payload), "resume"); }
        receive(q, {0x53, command});
        EXPECT_FALSE(q.isEmpty());
        const auto next = q.tick();
        ASSERT_EQ(Queue::Action::Write, next.action);
        receive(q, {0x53, command});
        EXPECT_FALSE(q.isEmpty());
        const uint8_t unrelated[] = {0x53, 0x03};
        q.noteDispatched(unrelated, sizeof(unrelated));
        receive(q, {0x53, command});
        EXPECT_FALSE(q.isEmpty());
        q.noteDispatched(next.payload.data(), next.payload.size());
        receive(q, {0x53, command});
        EXPECT_TRUE(q.isEmpty());
    }
}

TEST(FitShowCommandQueue, V11PauseRetriesThenFallsBackToStop) {
    Queue q;
    q.enqueuePause(false, true);
    EXPECT_EQ(std::vector<std::string>({"W 53 0a", "-", "W 53 0a", "-", "W 53 0a", "-", "W 53 03"}), ticks(q, 7));
}

TEST(FitShowCommandQueue, V11StatusIsLeftForDriverCapabilityAndRequestPolicy) {
    Queue q;
    q.enqueuePause(false, true);
    receive(q, {0x51, 0x0a});
    EXPECT_TRUE(q.pausePending());
}

TEST(FitShowCommandQueue, V11ResumeRemovalResetsHeadRetryAndPreservesFifo) {
    Queue q;
    const uint8_t resume[] = {0x53, 0x09};
    q.enqueue(resume, sizeof(resume), "resume");
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    EXPECT_EQ("W 53 09", tickOnce(q));
    q.removeControl(0x09);
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
}

TEST(FitShowCommandQueue, V11FallbackStopCanBeSuperseded) {
    Queue q;
    q.enqueuePause(false, true);
    ticks(q, 6);
    EXPECT_EQ("W 53 03", tickOnce(q));
    EXPECT_TRUE(q.cancelPause());
    q.enqueue(kStart, sizeof(kStart), "start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
}

TEST(FitShowCommandQueue, EmptyQueuePollsStatus) {
    Queue q;
    EXPECT_EQ(std::vector<std::string>({"P", "P"}), ticks(q, 2));
}

TEST(FitShowCommandQueue, OrdinaryCommandKeepsThreeWritesThenIsDropped) {
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    EXPECT_EQ(std::vector<std::string>({"W 53 02 32 00", "-", "W 53 02 32 00", "-", "W 53 02 32 00", "-", "P"}),
              ticks(q, 7));
    EXPECT_TRUE(q.isEmpty());
}

TEST(FitShowCommandQueue, OrdinaryEchoCompletesOnlyTheHead) {
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    receive(q, {0x53, 0x02, 0x32, 0x00});
    EXPECT_EQ("W 53 03", tickOnce(q));
}

TEST(FitShowCommandQueue, StatusFrameNeverCompletesAnotherCommand) {
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    q.enqueuePause(false);
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    receive(q, {0x51, 0x08});
    receive(q, {0x51, 0x0a});
    EXPECT_EQ(2u, q.size());
    EXPECT_EQ(std::vector<uint8_t>({0x53, 0x02, 0x32, 0x00}), q.headPayload());
    EXPECT_TRUE(q.pausePending());
}

TEST(FitShowCommandQueue, PauseAcknowledgedByEcho) {
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    receive(q, {0x53, 0x06});
    EXPECT_FALSE(q.pausePending());
    EXPECT_EQ(std::vector<std::string>({"P", "P", "P"}), ticks(q, 3));
}

// Fassi F 9.4 HRC with the Anyrun app (#646): 53 06 gets no echo, the next
// status frames are 02 51 03 52 03 (still running) and then the short frame
// 02 51 08 59 03 (paused).
TEST(FitShowCommandQueue, FassiShortPausedStatusWithoutEchoCompletesPause) {
    EXPECT_EQ(0x59, 0x51 ^ 0x08); // checksum of 02 51 08 59 03

    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    receive(q, {0x51, 0x03});
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x03});
    EXPECT_TRUE(q.pausePending());
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x08});
    EXPECT_FALSE(q.pausePending());

    // No second 53 06 (it might resume a toggling controller), no 53 0A, no Stop.
    const std::vector<std::string> wire = ticks(q, 20);
    EXPECT_FALSE(wroteCommand(wire, "53 06"));
    EXPECT_FALSE(wroteCommand(wire, "53 0a"));
    EXPECT_FALSE(wroteCommand(wire, "53 03"));
}

TEST(FitShowCommandQueue, PausedStatusTenAlsoCompletesPause) {
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P"}), ticks(q, 3));
    receive(q, {0x51, 0x0a, 0x00, 0x00});
    EXPECT_FALSE(q.pausePending());
}

// Status 8 is known only from the short frame; in a full status frame it does
// not complete the Pause.
TEST(FitShowCommandQueue, StatusEightInFullFrameDoesNotCompletePause) {
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P"}), ticks(q, 3));
    receive(q, {0x51, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    EXPECT_TRUE(q.pausePending());
}

TEST(FitShowCommandQueue, StaleStatusDoesNotCompletePause) {
    Queue q;
    q.enqueuePause(false);
    receive(q, {0x51, 0x08}); // before the Pause was written
    EXPECT_TRUE(q.pausePending());
    EXPECT_EQ("W 53 06", tickOnce(q));
    receive(q, {0x51, 0x0a}); // already in flight, before the next poll
    EXPECT_TRUE(q.pausePending());
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x0a}); // may still answer a poll sent before the Pause
    EXPECT_TRUE(q.pausePending());
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x0a}); // the first poll after the write has gone out
    EXPECT_FALSE(q.pausePending());
}

// A second 53 06 could resume a controller that toggles Pause, so each step is
// written once and then only the status is polled.
TEST(FitShowCommandQueue, PauseStepIsWrittenOnceThenPolled) {
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P", "P", "P", "P", "W 53 0a"}), ticks(q, 7));
}

TEST(FitShowCommandQueue, AlternativePauseAcknowledgedByEcho) {
    Queue q;
    q.enqueuePause(false);
    ticks(q, 6); // 53 06 without an answer
    EXPECT_EQ("W 53 0a", tickOnce(q));
    receive(q, {0x53, 0x0a});
    EXPECT_FALSE(q.pausePending());
    EXPECT_FALSE(wroteCommand(ticks(q, 20), "53 03"));
}

TEST(FitShowCommandQueue, AlternativePauseConfirmedByStatus) {
    Queue q;
    q.enqueuePause(false);
    ticks(q, 6);
    EXPECT_EQ(std::vector<std::string>({"W 53 0a", "P", "P"}), ticks(q, 3));
    receive(q, {0x51, 0x0a});
    EXPECT_FALSE(q.pausePending());
    EXPECT_FALSE(wroteCommand(ticks(q, 20), "53 03"));
}

TEST(FitShowCommandQueue, LateEchoOfFirstPauseCompletesLadder) {
    Queue q;
    q.enqueuePause(false);
    ticks(q, 7); // ... and the first 53 0A
    receive(q, {0x53, 0x06});
    EXPECT_FALSE(q.pausePending());
}

// Blacklord D-TML-WP-SNU-HD-SIL (#5986) answers neither Pause.
TEST(FitShowCommandQueue, BlacklordFallsBackToStopAfterBothPauses) {
    EXPECT_EQ(0x50, 0x53 ^ 0x03); // 02 53 03 50 03

    Queue q;
    q.enqueuePause(false);
    std::vector<std::string> wire;
    int fallbackTick = -1;
    for (int i = 0; i < 19; ++i) {
        bool fellBack = false;
        wire.push_back(tickOnce(q, &fellBack));
        if (fellBack)
            fallbackTick = i;
    }
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P", "P", "P", "P", "W 53 0a", "P", "P", "P", "P", "P",
                                        "W 53 03", "-", "W 53 03", "-", "W 53 03", "-", "P"}),
              wire);
    EXPECT_EQ(12, fallbackTick);
    EXPECT_TRUE(q.isEmpty());
}

TEST(FitShowCommandQueue, FallbackStopCompletesByItsEcho) {
    Queue q;
    q.enqueuePause(false);
    ticks(q, 12);
    EXPECT_EQ("W 53 03", tickOnce(q));
    EXPECT_FALSE(q.pausePending()); // now an ordinary Stop
    receive(q, {0x53, 0x03});
    EXPECT_TRUE(q.isEmpty());
}

TEST(FitShowCommandQueue, MerachT12PauseIsUnchanged) {
    Queue q;
    q.enqueuePause(true);
    EXPECT_EQ(std::vector<std::string>({"W 53 0a", "-", "W 53 0a", "-", "W 53 0a", "-", "P"}), ticks(q, 7));
    EXPECT_TRUE(q.isEmpty());
}

TEST(FitShowCommandQueue, MerachT12PauseCompletesByEcho) {
    Queue q;
    q.enqueuePause(true);
    EXPECT_EQ("W 53 0a", tickOnce(q));
    receive(q, {0x53, 0x0a});
    EXPECT_TRUE(q.isEmpty());
}

// The driver handles Start as: cancelPause(), then the start packets.
TEST(FitShowCommandQueue, StartSupersedesPendingPause) {
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P"}), ticks(q, 2));
    EXPECT_TRUE(q.cancelPause());
    q.enqueue(kStart, sizeof(kStart), "init_start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
    receive(q, {0x53, 0x01});
    const std::vector<std::string> wire = ticks(q, 20);
    EXPECT_FALSE(wroteCommand(wire, "53 06"));
    EXPECT_FALSE(wroteCommand(wire, "53 0a"));
    EXPECT_FALSE(wroteCommand(wire, "53 03"));
}

// The driver handles explicit Stop as: cancelPause(), then 53 03.
TEST(FitShowCommandQueue, ExplicitStopDoesNotWaitForPauseLadder) {
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P"}), ticks(q, 2));
    EXPECT_TRUE(q.cancelPause());
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("W 53 03", tickOnce(q)); // on the next tick, not after 53 0A
    receive(q, {0x53, 0x03});
    EXPECT_FALSE(wroteCommand(ticks(q, 20), "53 0a"));
}

TEST(FitShowCommandQueue, StopDuringAlternativePauseIsWrittenOnNextTick) {
    Queue q;
    q.enqueuePause(false);
    ticks(q, 8); // in the 53 0A step
    EXPECT_TRUE(q.cancelPause());
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("W 53 03", tickOnce(q));
}

TEST(FitShowCommandQueue, DisconnectCancelsPauseLadder) {
    Queue q;
    q.enqueuePause(false);
    tickOnce(q);
    EXPECT_TRUE(q.cancelPause());
    EXPECT_TRUE(q.isEmpty());
    EXPECT_FALSE(q.cancelPause());
    EXPECT_EQ("P", tickOnce(q));
}

TEST(FitShowCommandQueue, CancelPauseKeepsOtherCommandsInOrder) {
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    q.enqueuePause(false);
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_TRUE(q.cancelPause());
    EXPECT_EQ(2u, q.size());
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    receive(q, {0x53, 0x02});
    EXPECT_EQ("W 53 03", tickOnce(q));
}

TEST(FitShowCommandQueue, NewPauseReplacesPendingPause) {
    Queue q;
    q.enqueuePause(false);
    ticks(q, 7);
    q.enqueuePause(false);
    EXPECT_EQ(1u, q.size());
    EXPECT_EQ("W 53 06", tickOnce(q)); // the ladder starts again
}

// Packet-level replay of historical captures. Times are relative to the
// observed control write; queue ticks are simulated at the driver's nominal
// 200 ms interval. This tests response handling, not motor motion or BLE timing.
// Frame bodies below omit the 02 header, XOR checksum and 03 footer.

TEST(FitShowCommandQueue, HistoricalFassiAnyrunSilentPause) {
    // #646, hci.zip: after 53 06, RUNNING at +84 ms, short PAUSED
    // at +184, +487, +784 ms. Anyrun polled at +100 and +403 ms;
    // QZ uses its 200-ms ticks instead. The repeated status must suffice.
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    receive(q, {0x51, 0x03, 0x0a, 0x01, 0x01, 0x39, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00});
    receive(q, {0x51, 0x08}); // +184: before first simulated poll
    EXPECT_TRUE(q.pausePending());
    EXPECT_EQ(std::vector<std::string>({"P", "P"}), ticks(q, 2));
    receive(q, {0x51, 0x08}); // +487: after second simulated poll
    EXPECT_FALSE(q.pausePending());
    EXPECT_EQ(std::vector<std::string>(13, "P"), ticks(q, 13));
}

TEST(FitShowCommandQueue, HistoricalTunturiT80SilentPauseAndResume) {
    // #4524, debug-Thu_Apr_30_12_22_01_2026.log: 53 06 at 12:24:36,
    // no echo; short PAUSED at +716 and +813 ms, START at +1198 ms.
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    EXPECT_EQ(std::vector<std::string>(3, "P"), ticks(q, 3));
    receive(q, {0x51, 0x08});
    EXPECT_FALSE(q.pausePending());
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x08});
    EXPECT_EQ("P", tickOnce(q));
    EXPECT_FALSE(q.cancelPause());
    q.enqueue(kStart, sizeof(kStart), "init_start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
    receive(q, {0x53, 0x01, 0x05}); // actual START response
    EXPECT_EQ(std::vector<std::string>(13, "P"), ticks(q, 13));
}

TEST(FitShowCommandQueue, HistoricalTunturiT80DelayedPauseEcho) {
    // #4524, same Apr 30 log: 12:23:38 pause, ACK +519 ms,
    // short PAUSED +618 ms. No second 53 06 or fallback is needed.
    Queue q;
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    EXPECT_EQ(std::vector<std::string>(2, "P"), ticks(q, 2));
    receive(q, {0x53, 0x06});
    EXPECT_FALSE(q.pausePending());
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x08});
    EXPECT_EQ(std::vector<std::string>(13, "P"), ticks(q, 13));
}

TEST(FitShowCommandQueue, HistoricalTunturiT80StopRetry) {
    // #4524, Apr 30 log: 12:28:51 explicit STOP, RUNNING at +244
    // and +320 ms, retry +403 ms, ACK +422 ms; historical ordinary
    // retry behavior must remain unchanged.
    Queue q;
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("W 53 03", tickOnce(q));
    EXPECT_EQ("-", tickOnce(q));
    receive(q, {0x51, 0x03, 0x1b, 0x06, 0x05, 0x00, 0x00, 0x14, 0x00, 0x13, 0x65, 0x01, 0x00, 0x06});
    receive(q, {0x51, 0x03, 0x1b, 0x06, 0x05, 0x01, 0x00, 0x15, 0x00, 0x13, 0x66, 0x01, 0x00, 0x06});
    EXPECT_EQ("W 53 03", tickOnce(q));
    receive(q, {0x53, 0x03});
    EXPECT_EQ("P", tickOnce(q));
}

TEST(FitShowCommandQueue, HistoricalTunturiT60StopEcho) {
    // #641, debug-Mon_Feb_7_21_52_51_2022.log: confirmed reliable
    // session; 21:53:12 STOP, ACK +114 ms, NORMAL +313 ms.
    Queue q;
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("W 53 03", tickOnce(q));
    receive(q, {0x53, 0x03});
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x00});
    EXPECT_EQ(std::vector<std::string>(6, "P"), ticks(q, 6));
}

TEST(FitShowCommandQueue, HistoricalJtxFitShowStartAndSpeedEcho) {
    // #4167, debug-Sat_Oct_10_10_47_32_2026.log: 10:47:49 START
    // response includes countdown byte 03; 0.8 km/h target follows.
    // This exercises queue matching only (not the separate start-speed gate).
    Queue q;
    const uint8_t target[] = {0x53, 0x02, 0x08, 0x00};
    q.enqueue(kStart, sizeof(kStart), "init_start");
    q.enqueue(target, sizeof(target), "speed");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
    receive(q, {0x53, 0x01, 0x03});
    EXPECT_EQ("W 53 02 08 00", tickOnce(q));
    receive(q, {0x53, 0x02, 0x08, 0x00});
    EXPECT_EQ("P", tickOnce(q));
    receive(q, {0x51, 0x02, 0x03});
    EXPECT_TRUE(q.isEmpty());
}

namespace {

const std::vector<uint8_t> kShortNormal = {0x51, 0x00};
const std::vector<uint8_t> kRunning = {0x51, 0x03, 0x0a, 0x01, 0x01, 0x39, 0x00,
                                       0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00};

// An idle treadmill: the short NORMAL frame IDLE_STATUS_FRAMES times in a row.
void idleRun(Queue &q) {
    for (int i = 0; i < Queue::IDLE_STATUS_FRAMES; ++i)
        receive(q, kShortNormal);
}

// Pause written after the given status (IDLE_STATUS_FRAMES frames in a row),
// then the 53 06 step: every poll is answered with the given frame. Returns
// the wire from the Pause write on.
std::vector<std::string> pauseStep(Queue &q, const std::vector<uint8_t> &before, const std::vector<uint8_t> &reply) {
    for (int i = 0; i < Queue::IDLE_STATUS_FRAMES; ++i)
        receive(q, before);
    q.enqueuePause(false);
    std::vector<std::string> wire;
    wire.push_back(tickOnce(q));
    for (int i = 0; i < 5; ++i) {
        wire.push_back(tickOnce(q));
        receive(q, reply);
    }
    return wire;
}

} // namespace

TEST(FitShowCommandQueue, HistoricalTunturiT80IdlePauseNeedsNoFallback) {
    // #4524, Apr 30 log: 12:22:39 pause while idle, never echoed; the
    // treadmill kept answering the short NORMAL frame 02 51 00 51 03 (checksum
    // 51) and the next START came +2199 ms later. Without this rule 53 0A would
    // go out at +1200 ms (the START would then cancel the ladder before Stop).
    Queue q;
    EXPECT_EQ("P", tickOnce(q));
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P", "P", "P", "P"}), pauseStep(q, kShortNormal, kShortNormal));
    EXPECT_TRUE(q.pausePending()); // decided at the end of the step, not on the first NORMAL
    EXPECT_EQ("P", tickOnce(q));
    EXPECT_FALSE(q.pausePending());
    receive(q, kShortNormal);
    const std::vector<std::string> wire = ticks(q, 20);
    EXPECT_FALSE(wroteCommand(wire, "53 0a"));
    EXPECT_FALSE(wroteCommand(wire, "53 03"));
    EXPECT_FALSE(wroteCommand(wire, "53 06"));

    // The user's Start afterwards is written at once.
    q.enqueue(kStart, sizeof(kStart), "init_start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
}

// The same trace with the driver's own traffic: every short NORMAL status
// makes the driver queue SendSportsData (52 00), before and behind the Pause.
TEST(FitShowCommandQueue, T80IdlePauseWithSportDataTraffic) {
    const uint8_t sport[] = {0x52, 0x00};
    Queue q;
    std::vector<std::string> wire;
    auto statusReply = [&]() {
        receive(q, kShortNormal);
        q.enqueue(sport, sizeof(sport), "SendSportsData");
    };
    for (int i = 0; i < Queue::IDLE_STATUS_FRAMES; ++i) {
        statusReply();
        EXPECT_EQ("W 52 00", tickOnce(q));
        receive(q, {0x52, 0x00, 0x00, 0x00}); // a sport data answer does not break the NORMAL run
    }
    q.enqueuePause(false);
    for (int i = 0; i < 12; ++i) {
        const std::string w = tickOnce(q);
        wire.push_back(w);
        if (w == "P")
            statusReply();
        else if (w == "W 52 00")
            receive(q, {0x52, 0x00, 0x00, 0x00});
    }
    EXPECT_TRUE(wroteCommand(wire, "53 06"));
    EXPECT_FALSE(wroteCommand(wire, "53 0a"));
    EXPECT_FALSE(wroteCommand(wire, "53 03"));
    EXPECT_FALSE(q.pausePending());
}

// A late status from before the Start (04 stopping after an earlier Stop)
// does not show the Start took effect: a NORMAL after it is still stale.
TEST(FitShowCommandQueue, LateStoppingStatusAfterStartKeepsNormalStale) {
    Queue q;
    idleRun(q);
    q.enqueue(kStart, sizeof(kStart), "init_start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
    receive(q, {0x51, 0x04});
    receive(q, {0x53, 0x01});
    pauseStep(q, kShortNormal, kShortNormal);
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// A running belt is never taken for idle, even if NORMAL follows the write:
// the treadmill may have stopped on 53 06, the ladder goes on as before.
TEST(FitShowCommandQueue, RunningBeforePauseIsNotIdle) {
    Queue q;
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P", "P", "P", "P"}), pauseStep(q, kRunning, kShortNormal));
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

TEST(FitShowCommandQueue, RunningAfterIdlePauseIsNotIdle) {
    Queue q;
    idleRun(q);
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kShortNormal);
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kShortNormal);
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kRunning); // the belt moves: not idle any more
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kShortNormal);
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kShortNormal);
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// #4524, debug-Sat_Apr_11_09_16_05_2026.log, 10:15:01: the T80 was started
// from its console, counted down (51 02 05), sent the short NORMAL frame for
// 3.5 s and counted down again, with no 53 01 from QZ. A Pause written in that
// gap is not idle, however long the NORMAL run.
TEST(FitShowCommandQueue, NormalAfterCountdownIsNotIdle) {
    Queue q;
    receive(q, {0x51, 0x02, 0x05});
    receive(q, {0x51, 0x02, 0x05});
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P", "P", "P", "P"}), pauseStep(q, kShortNormal, kShortNormal));
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// Running, stopped, then idle: the countdown is forgotten once another status came.
TEST(FitShowCommandQueue, CountdownThenRunningThenNormalIsIdle) {
    Queue q;
    receive(q, {0x51, 0x02, 0x05});
    receive(q, kRunning);
    receive(q, {0x51, 0x04});
    pauseStep(q, kShortNormal, kShortNormal);
    EXPECT_EQ("P", tickOnce(q));
    EXPECT_FALSE(q.pausePending());
}

// Fewer than IDLE_STATUS_FRAMES short NORMAL frames before the write: not idle.
TEST(FitShowCommandQueue, ShortNormalRunBeforePauseIsNotIdle) {
    Queue q;
    receive(q, kRunning);
    receive(q, kShortNormal);
    receive(q, kShortNormal);
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ("P", tickOnce(q));
        receive(q, kShortNormal);
    }
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// NORMAL is trusted only in the short frame, as in the T80 trace.
TEST(FitShowCommandQueue, NormalInFullFrameIsNotIdle) {
    const std::vector<uint8_t> fullNormal = {0x51, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                             0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    Queue q;
    pauseStep(q, fullNormal, fullNormal);
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// Too few fresh replies (lost notifications) - the ladder goes on.
TEST(FitShowCommandQueue, IdleNeedsRepeatedFreshNormal) {
    Queue q;
    idleRun(q);
    q.enqueuePause(false);
    EXPECT_EQ("W 53 06", tickOnce(q));
    receive(q, kShortNormal); // in flight: not counted
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kShortNormal); // may answer a poll sent before the write: not counted
    EXPECT_EQ("P", tickOnce(q));
    receive(q, kShortNormal);
    EXPECT_EQ(std::vector<std::string>({"P", "P", "P"}), ticks(q, 3));
    receive(q, kShortNormal);
    EXPECT_EQ("W 53 0a", tickOnce(q)); // only 2 counted, IDLE_STATUS_FRAMES is 3
}

// NORMAL read before a Start is stale: the belt may be about to move.
TEST(FitShowCommandQueue, NormalBeforeStartIsStale) {
    Queue q;
    idleRun(q);
    q.enqueue(kStart, sizeof(kStart), "init_start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
    receive(q, {0x53, 0x01});
    std::vector<std::string> wire = pauseStep(q, kShortNormal, kShortNormal);
    EXPECT_EQ("W 53 06", wire.front());
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// After the Start took effect (countdown, running) and the belt stopped
// again, NORMAL means idle once more.
TEST(FitShowCommandQueue, NormalAfterStartedAndStoppedIsIdle) {
    Queue q;
    q.enqueue(kStart, sizeof(kStart), "init_start");
    EXPECT_EQ("W 53 01 00 00 00 00 00 00 00 00", tickOnce(q));
    receive(q, {0x53, 0x01});
    receive(q, {0x51, 0x02, 0x03});
    receive(q, kRunning);
    pauseStep(q, kShortNormal, kShortNormal);
    EXPECT_EQ("P", tickOnce(q));
    EXPECT_FALSE(q.pausePending());
}

TEST(FitShowCommandQueue, ConnectionLossForgetsIdleStatus) {
    Queue q;
    idleRun(q);
    q.forgetStatus();
    q.enqueuePause(false);
    tickOnce(q);
    for (int i = 0; i < 5; ++i) {
        tickOnce(q);
        receive(q, kShortNormal);
    }
    EXPECT_EQ("W 53 0a", tickOnce(q));
}

// Idle only shortens the 53 06 step; Merach T12 keeps its own Pause.
TEST(FitShowCommandQueue, MerachT12PauseWhileIdleIsUnchanged) {
    Queue q;
    idleRun(q);
    q.enqueuePause(true);
    EXPECT_EQ(std::vector<std::string>({"W 53 0a", "-", "W 53 0a", "-", "W 53 0a", "-", "P"}), ticks(q, 7));
}

// The driver handles explicit Stop as: cancelPause(), then 53 03 at the end
// of the queue. Commands queued before the Stop keep their order and the
// Pause is never written; a Stop does not jump the queue (as before this PR).
TEST(FitShowCommandQueue, StopSupersedesQueuedPauseBehindOtherCommands) {
    const uint8_t incline[] = {0x53, 0x02, 0x32, 0x05};
    Queue q;
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    q.enqueuePause(false);
    q.enqueue(incline, sizeof(incline), "incline");
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    EXPECT_TRUE(q.cancelPause());
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("-", tickOnce(q));
    receive(q, {0x53, 0x02, 0x32, 0x00});
    EXPECT_EQ("W 53 02 32 05", tickOnce(q));
    receive(q, {0x53, 0x02, 0x32, 0x05});
    EXPECT_EQ("W 53 03", tickOnce(q));
    receive(q, {0x53, 0x03});
    EXPECT_TRUE(q.isEmpty());
}

// Stop while the Pause ladder is at the head and other commands wait behind
// it: the ladder goes at once, the waiting commands follow, then the Stop.
TEST(FitShowCommandQueue, StopSupersedesActivePauseWithCommandsBehind) {
    Queue q;
    q.enqueuePause(false);
    q.enqueue(kSpeed, sizeof(kSpeed), "speed");
    EXPECT_EQ(std::vector<std::string>({"W 53 06", "P", "P"}), ticks(q, 3));
    EXPECT_TRUE(q.cancelPause());
    q.enqueue(kStop, sizeof(kStop), "stop tape");
    EXPECT_EQ("W 53 02 32 00", tickOnce(q));
    receive(q, {0x53, 0x02});
    EXPECT_EQ("W 53 03", tickOnce(q));
    receive(q, {0x53, 0x03});
    const std::vector<std::string> wire = ticks(q, 20);
    EXPECT_FALSE(wroteCommand(wire, "53 06"));
    EXPECT_FALSE(wroteCommand(wire, "53 0a"));
}
