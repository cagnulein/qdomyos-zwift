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
