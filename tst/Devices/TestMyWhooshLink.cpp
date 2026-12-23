#include <gtest/gtest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QThread>
#include <QTcpSocket>
#include <functional>
#include "mywhooshlink.h"
#include "Tools/testsettings.h"

namespace {
bool waitFor(const std::function<bool()> &predicate, int timeout = 4000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (predicate()) return true;
        QThread::msleep(1);
    }
    return predicate();
}

class Remote {
public:
    QTcpSocket socket;
    QByteArray received;
    int gear = 15;
    int up = 0;
    int down = 0;
    int direct = 0;
    QByteArray frames;
    bool connectToLink() {
        socket.connectToHost(QHostAddress::LocalHost, 36867);
        if (!waitFor([&] { return socket.bytesAvailable() >= 3; })) return false;
        return socket.read(3) == QByteArray::fromHex("02ff01");
    }
    void read() {
        received += socket.readAll();
        // All button-state frames in these tests have one button/state pair.
        while (received.size() >= 3) {
            const QByteArray frame = received.left(3);
            received.remove(0, 3);
            frames += frame;
            EXPECT_EQ(quint8(frame[0]), 1);
            if (quint8(frame[1]) == 3 && quint8(frame[2]) >= 2) {
                gear = quint8(frame[2]) - 1;
                ++direct;
                continue;
            }
            if (quint8(frame[2]) != 1) continue;
            if (quint8(frame[1]) == 1) {
                ++gear;
                ++up;
            } else if (quint8(frame[1]) == 2) {
                gear = qMax(1, gear - 1);
                ++down;
            }
        }
    }
};

class MyWhooshLinkTest : public ::testing::Test {
protected:
    TestSettings settings{QStringLiteral("qz-test-org"), QStringLiteral("qz-test-openbikecontrol")};
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::mywhoosh_link_enabled, true);
        settings.qsettings.setValue(QZSettings::mywhoosh_link_override_gears, false);
        settings.qsettings.sync();
    }
};
}

TEST_F(MyWhooshLinkTest, AdvertisedGearSetSynchronizesWithoutRelativeReset) {
    MyWhooshLink link;
    Remote peer;
    ASSERT_TRUE(peer.connectToLink());
    // MyWhoosh 5.7 app-info, fragmented as it can be on a TCP stream.
    QByteArray info = QByteArray::fromHex("0401086d7977686f6f736805352e372e300e0102031011121314151617181940");
    peer.socket.write(info.left(8));
    peer.socket.flush();
    QCoreApplication::processEvents();
    peer.socket.write(info.mid(8));
    peer.socket.flush();
    ASSERT_TRUE(waitFor([&] { return peer.socket.bytesToWrite() == 0; }));
    // Let the server receive the fragmented TCP message before changing gear.
    QElapsedTimer settle;
    settle.start();
    while (settle.elapsed() < 100) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    link.syncGearValue(16);
    ASSERT_TRUE(waitFor([&] { peer.read(); return peer.direct == 1; }));
    EXPECT_EQ(peer.frames, QByteArray::fromHex("010311"));
    EXPECT_EQ(peer.gear, 16);
    EXPECT_EQ(peer.up + peer.down, 0);
    link.syncGearValue(15);
    ASSERT_TRUE(waitFor([&] { peer.read(); return peer.direct == 2; }));
    EXPECT_EQ(peer.frames.right(3), QByteArray::fromHex("010310"));
    EXPECT_EQ(peer.gear, 15);
}

TEST_F(MyWhooshLinkTest, ClientWithoutGearSetKeepsRelativeSynchronization) {
    MyWhooshLink link;
    Remote peer;
    ASSERT_TRUE(peer.connectToLink());
    // App-info explicitly advertises only shift-up and shift-down.
    peer.socket.write(QByteArray::fromHex("040104746573740131020102"));
    peer.socket.flush();
    QElapsedTimer settle;
    settle.start();
    while (settle.elapsed() < 100) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    link.syncGearValue(3);
    ASSERT_TRUE(waitFor([&] { peer.read(); return peer.gear == 3 && peer.up == 2; }));
    EXPECT_EQ(peer.down, 24);
    EXPECT_EQ(peer.direct, 0);
}

TEST_F(MyWhooshLinkTest, DuplicateConnectionsDoNotResetOrDuplicateGearCommands) {
    MyWhooshLink link;
    ASSERT_TRUE(link.isRunning());
    Remote first, second, third;
    ASSERT_TRUE(first.connectToLink());
    link.syncGearValue(18);
    ASSERT_TRUE(waitFor([&] { first.read(); return first.gear == 18 && first.up == 17; }));
    EXPECT_EQ(first.down, 24);

    ASSERT_TRUE(second.connectToLink());
    link.syncGearValue(19);
    ASSERT_TRUE(third.connectToLink());
    link.syncGearValue(20);
    ASSERT_TRUE(waitFor([&] { first.read(); return first.gear == 20; }));
    second.read();
    third.read();
    EXPECT_EQ(first.down, 24);
    EXPECT_EQ(first.up, 19);
    EXPECT_EQ(second.up + second.down, 0);
    EXPECT_EQ(third.up + third.down, 0);

    // A surviving socket of the same peer takes over without a new hard reset.
    second.gear = first.gear;
    first.socket.disconnectFromHost();
    ASSERT_TRUE(waitFor([&] { return first.socket.state() == QAbstractSocket::UnconnectedState; }));
    link.syncGearValue(21);
    ASSERT_TRUE(waitFor([&] { second.read(); return second.gear == 21; }));
    third.read();
    EXPECT_EQ(second.up, 1);
    EXPECT_EQ(second.down, 0);
    EXPECT_EQ(third.up + third.down, 0);
}

TEST_F(MyWhooshLinkTest, LatestTargetDoesNotCancelUnfinishedResetOrShiftSequence) {
    MyWhooshLink link;
    ASSERT_TRUE(link.isRunning());
    Remote first, duplicate;
    ASSERT_TRUE(first.connectToLink());
    link.syncGearValue(18);
    ASSERT_TRUE(waitFor([&] { first.read(); return first.down >= 3; }));
    ASSERT_TRUE(duplicate.connectToLink());
    link.syncGearValue(19);
    link.syncGearValue(20);
    ASSERT_TRUE(waitFor([&] { first.read(); return first.up >= 3; }));
    link.syncGearValue(8);
    link.syncGearValue(10);
    ASSERT_TRUE(waitFor([&] { first.read(); return first.gear == 10 && first.up >= 9; }));
    duplicate.read();
    EXPECT_EQ(first.down, 24);
    EXPECT_EQ(first.up, 9);
    EXPECT_EQ(duplicate.up + duplicate.down, 0);

    // Relative actions (Align Gear disabled) still produce one press and release.
    link.handleGearDown();
    ASSERT_TRUE(waitFor([&] { first.read(); return first.gear == 9; }));
    duplicate.read();
    EXPECT_EQ(first.down, 25);
    EXPECT_EQ(duplicate.up + duplicate.down, 0);
}

TEST_F(MyWhooshLinkTest, FullyDisconnectedPeerStartsFreshSynchronization) {
    MyWhooshLink link;
    ASSERT_TRUE(link.isRunning());
    {
        Remote first;
        ASSERT_TRUE(first.connectToLink());
        link.syncGearValue(3);
        ASSERT_TRUE(waitFor([&] { first.read(); return first.gear == 3 && first.up == 2; }));
        first.socket.disconnectFromHost();
        ASSERT_TRUE(waitFor([&] { return first.socket.state() == QAbstractSocket::UnconnectedState; }));
    }
    Remote fresh;
    ASSERT_TRUE(fresh.connectToLink());
    link.syncGearValue(4);
    ASSERT_TRUE(waitFor([&] { fresh.read(); return fresh.gear == 4 && fresh.up == 3; }));
    EXPECT_EQ(fresh.down, 24);
}
