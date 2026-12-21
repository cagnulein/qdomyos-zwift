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
