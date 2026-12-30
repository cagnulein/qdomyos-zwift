#include <gtest/gtest.h>
#include <QQueue>
#include <QByteArray>
#include "devices/domyostreadmill/domyoswritequeue.h"

namespace {
struct Request {
    DomyosWriteKind kind;
    int value;
    QByteArray data;
    bool wait_for_response = false;
};
}

TEST(DomyosWriteQueue, ReplacesOnlyUnsentDisplayFrames) {
    QQueue<Request> q;
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 1});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, 42});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 2});
    ASSERT_EQ(q.size(), 2);
    EXPECT_EQ(q.dequeue().value, 42);
    EXPECT_EQ(q.dequeue().value, 2);
}

TEST(DomyosWriteQueue, PreservesStartedFrameTailAndCommands) {
    QQueue<Request> q;
    // The sender marks a started frame's tail as a non-replaceable command.
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, 11});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 2});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, 99});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 3});
    ASSERT_EQ(q.size(), 3);
    EXPECT_EQ(q.dequeue().value, 11);
    EXPECT_EQ(q.dequeue().value, 99);
    EXPECT_EQ(q.dequeue().value, 3);
}

TEST(DomyosWriteQueue, PreservesEveryNonDisplayWriteInOrder) {
    QQueue<Request> q;
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, 1}); // speed
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 30});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, 2}); // incline
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 31});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, 3}); // stop
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 33});
    ASSERT_EQ(q.size(), 4);
    EXPECT_EQ(q.dequeue().value, 1);
    EXPECT_EQ(q.dequeue().value, 2);
    EXPECT_EQ(q.dequeue().value, 3);
    EXPECT_EQ(q.dequeue().value, 33);
}

TEST(DomyosWriteQueue, SplitsFrameAndPreservesTailWhenNewDisplayArrives) {
    QQueue<Request> q;
    Request first{DomyosWriteKind::Display, 1, QByteArray("abcdefghijklmnopqrstUVWXYZZ"), false};
    splitDomyosDisplayWrite(q, first);
    ASSERT_EQ(first.data, QByteArray("abcdefghijklmnopqrst"));
    ASSERT_FALSE(first.wait_for_response);
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 2, QByteArray("new frame"), false});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 3, QByteArray("newest frame"), false});
    ASSERT_EQ(q.size(), 2);
    const auto tail = q.dequeue();
    EXPECT_EQ(tail.data, QByteArray("UVWXYZZ"));
    EXPECT_TRUE(tail.wait_for_response);
    EXPECT_EQ(q.dequeue().value, 3);
}

TEST(DomyosWriteGate, TransportTimeoutAndEarlyResponseDoNotAdvance) {
    DomyosWriteGate gate;
    gate.begin(true);
    EXPECT_FALSE(gate.timeoutMayAdvance());
    EXPECT_FALSE(gate.response());
    EXPECT_FALSE(gate.timeoutMayAdvance());
    EXPECT_TRUE(gate.acknowledged());
}

TEST(DomyosWriteGate, ResponseTimeoutStartsOnlyAfterTransportAck) {
    DomyosWriteGate gate;
    gate.begin(true);
    EXPECT_FALSE(gate.acknowledged());
    EXPECT_TRUE(gate.timeoutMayAdvance());
    gate.reset();
    gate.begin(false);
    EXPECT_FALSE(gate.timeoutMayAdvance());
    EXPECT_TRUE(gate.acknowledged());
}

TEST(DomyosWriteGate, LateTransportCompletionReleasesOnlyLatestDisplay) {
    DomyosWriteGate gate;
    QQueue<Request> q;
    gate.begin(false);
    for (int i = 0; i < 100; ++i) {
        EXPECT_FALSE(gate.timeoutMayAdvance());
        enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, i});
        if (i == 0 || i == 50)
            enqueueDomyosWrite(q, Request{DomyosWriteKind::Command, i});
    }
    EXPECT_TRUE(gate.acknowledged());
    ASSERT_EQ(q.size(), 3);
    EXPECT_EQ(q.dequeue().value, 0);
    EXPECT_EQ(q.dequeue().value, 50);
    EXPECT_EQ(q.dequeue().value, 99);
}

TEST(DomyosWriteQueue, BikeDistanceAndMetricsRemainDistinctAndKeepStartedTail) {
    QQueue<Request> q;
    const QByteArray distance = QByteArray::fromHex("f0cd01000001ffffffffffffffffffffffffffffffffffffffff00");
    const QByteArray metrics = QByteArray::fromHex("f0cb030000ff01000002010000000100000101000001ffffffff00");
    enqueueDomyosWrite(q, Request{DomyosWriteKind::DistanceDisplay, 1, distance, true});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 2, metrics, true});
    auto first = q.dequeue();
    splitDomyosDisplayWrite(q, first);
    ASSERT_EQ(first.data, distance.left(20));
    enqueueDomyosWrite(q, Request{DomyosWriteKind::DistanceDisplay, 3, distance, true});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 4, metrics, true});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::DistanceDisplay, 5, distance, true});
    ASSERT_EQ(q.size(), 3);
    const auto tail = q.dequeue();
    EXPECT_EQ(tail.data, distance.mid(20));
    EXPECT_TRUE(tail.wait_for_response);
    EXPECT_EQ(q.dequeue().value, 4);
    EXPECT_EQ(q.dequeue().value, 5);
}

TEST(DomyosWriteQueue, BikeResistanceFramesKeepBothFragmentsAndOrder) {
    QQueue<Request> q;
    const QByteArray resistance = QByteArray::fromHex("f0adffffffffffffffff02ffffffffffff0001ffffff00");
    enqueueDomyosWrite(q, Request{DomyosWriteKind::SplitCommand, 1, resistance, false});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 2});
    enqueueDomyosWrite(q, Request{DomyosWriteKind::SplitCommand, 3, resistance, false});
    auto first = q.dequeue();
    splitDomyosDisplayWrite(q, first);
    enqueueDomyosWrite(q, Request{DomyosWriteKind::Display, 4});
    ASSERT_EQ(q.size(), 3);
    EXPECT_EQ(first.data, resistance.left(20));
    EXPECT_FALSE(first.wait_for_response);
    const auto tail = q.dequeue();
    EXPECT_EQ(tail.data, resistance.mid(20));
    EXPECT_FALSE(tail.wait_for_response);
    EXPECT_EQ(q.dequeue().value, 3);
    EXPECT_EQ(q.dequeue().value, 4);
}

TEST(DomyosInitProgress, BikeStartupOrderAndGroupedRetry) {
    DomyosInitProgress p;
    DomyosWriteGate gate;
    // Seven single-fragment groups, then four two-fragment groups in the Start sequence.
    const int groups[] = {1,1,1,1,1,1,1,2,2,2,2};
    for (int i = 0; i < 7; ++i) {
        ASSERT_EQ(p.group(), i);
        ASSERT_EQ(p.fragment(), 0);
        gate.begin(true);
        EXPECT_FALSE(gate.timeoutMayAdvance());
        EXPECT_FALSE(gate.response());
        ASSERT_TRUE(gate.acknowledged());
        p.finishFragment(true, groups[i]);
    }
    for (int i = 7; i < 11; ++i) {
        ASSERT_EQ(p.group(), i);
        gate.begin(false);
        ASSERT_TRUE(gate.acknowledged());
        p.finishFragment(true, groups[i]);
        ASSERT_EQ(p.fragment(), 1);
        gate.begin(true);
        ASSERT_FALSE(gate.acknowledged());
        ASSERT_TRUE(gate.timeoutMayAdvance());
        p.finishFragment(false, groups[i]); // response timeout after transport completion
        ASSERT_EQ(p.group(), i);
        ASSERT_EQ(p.fragment(), 0);
        p.finishFragment(true, groups[i]);
        p.finishFragment(true, groups[i]);
    }
    EXPECT_TRUE(p.done(11));
}

TEST(DomyosInitProgress, CancelAndDisconnectNeverReplayOldCommands) {
    DomyosInitProgress p;
    p.finishFragment(true, 2);
    p.cancel();
    EXPECT_FALSE(p.shouldAbort()); // started group must send its tail
    p.finishFragment(false, 2); // timeout: do not retry once cancelled
    EXPECT_TRUE(p.shouldAbort());
    p.reset(); // disconnect
    EXPECT_EQ(p.group(), 0);
    EXPECT_EQ(p.fragment(), 0);
    EXPECT_FALSE(p.shouldAbort());
    p.finishFragment(true, 2);
    p.cancel();
    p.finishFragment(true, 2);
    EXPECT_TRUE(p.shouldAbort());
}
