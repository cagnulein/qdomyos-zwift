#include <gtest/gtest.h>

#include <QBluetoothUuid>
#include <QByteArray>

#include "Tools/testsettings.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "qzsettings.h"


class HorizonT20204TestAccess {
  public:
    static void enable(horizontreadmill &device) { device.HORIZON_T202_04 = true; }
    static void feed(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0xFFF4), packet);
    }
    static QList<uint16_t> pendingAcks(horizontreadmill &device) { return device.horizonT20204PendingAcks; }
    static int metric(horizontreadmill &device) { return device.horizonT20204Metric; }
    static void start(horizontreadmill &device) { device.horizonT20204Start(); }
    static void stop(horizontreadmill &device, bool pause) { device.horizonT20204Stop(pause); }
    static void forceSpeed(horizontreadmill &device, double speed) { device.horizonT20204ForceSpeed(speed); }
    static void forceIncline(horizontreadmill &device, double incline) { device.horizonT20204ForceIncline(incline); }
    static QList<QByteArray> sent(horizontreadmill &device) { return device.horizonT20204SentFrames; }
};

namespace {

uint16_t crc16Ccitt(const QByteArray &data) {
    uint16_t crc = 0xFFFF;
    for (char c : data) {
        crc ^= (uint16_t)((uint8_t)c) << 8;
        for (int i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

QByteArray frame(uint8_t type, uint8_t cmd, const QByteArray &payload) {
    const uint16_t crc = payload.isEmpty() ? 0 : crc16Ccitt(payload);
    QByteArray f;
    f.append(char(0x55));
    f.append(char(0xaa));
    f.append(char(0x22));
    f.append(char(0x00));
    f.append(char(type));
    f.append(char(cmd));
    f.append(char(payload.size() & 0xff));
    f.append(char(payload.size() >> 8));
    f.append(char(crc & 0xff));
    f.append(char(crc >> 8));
    return f + payload;
}

// state: workout state - 7 (0..2 while the belt runs), speed: mph * 1000, incline: % * 10
QByteArray workoutData(uint8_t state, uint16_t speed, uint16_t incline) {
    QByteArray p(0x58, char(0));
    p[0x25] = char(state);
    p[0x33] = char(speed & 0xff);
    p[0x34] = char(speed >> 8);
    p[0x35] = char(incline & 0xff);
    p[0x36] = char(incline >> 8);
    return frame(0x01, 0x12, p);
}

// real reply of a T202-04 to the information request
const QByteArray infoReply = QByteArray::fromHex(
    "55aa010001029200cdf50200030d1f020030303030303030303030303030303030303030303030303030303030303030303030303030302d"
    "303030302d303030302d303030302d3030303030303030303030300000050078000800c8000000780001000a00813b0200966c1200010101"
    "0000000000000000000000000000000005000000000000000000000000000100000000000000000000000000");

class HorizonT20204Test : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("HorizonT20204")};
    horizontreadmill device{false, false};

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        HorizonT20204TestAccess::enable(device);
    }

    void feed(const QByteArray &packet) { HorizonT20204TestAccess::feed(device, packet); }
    double speed() { return device.currentSpeed().value(); }
    // the frames QZ sent, without their sequence number
    QList<QByteArray> sent() {
        QList<QByteArray> frames;
        for (QByteArray f : HorizonT20204TestAccess::sent(device)) {
            f[2] = char(0x22);
            f[3] = char(0x00);
            frames.append(f);
        }
        return frames;
    }
    double incline() { return device.currentInclination().value(); }
};

} // namespace

TEST_F(HorizonT20204Test, InformationReplyIsAcknowledged) {
    ASSERT_EQ(infoReply.size(), 156);
    feed(infoReply);
    EXPECT_EQ(HorizonT20204TestAccess::pendingAcks(device), QList<uint16_t>({0x0102}));
    EXPECT_DOUBLE_EQ(speed(), 0);
}

TEST_F(HorizonT20204Test, WorkoutDataGivesSpeedAndIncline) {
    feed(workoutData(1, 3500, 25)); // 3.5 mph, 2.5%
    EXPECT_NEAR(speed(), 3.5 * 1.609344, 0.0001);
    EXPECT_DOUBLE_EQ(incline(), 2.5);
    EXPECT_TRUE(HorizonT20204TestAccess::pendingAcks(device).isEmpty());
}

TEST_F(HorizonT20204Test, WorkoutDataSplitInNotifications) {
    const QByteArray data = workoutData(0, 6000, 0);
    feed(data.left(20));
    EXPECT_DOUBLE_EQ(speed(), 0);
    feed(data.mid(20));
    EXPECT_NEAR(speed(), 6.0 * 1.609344, 0.0001);
}

TEST_F(HorizonT20204Test, SpeedIsZeroWhenTheBeltDoesNotRun) {
    feed(workoutData(1, 3500, 0));
    feed(workoutData(uint8_t(2 - 7), 2000, 0)); // console idle: it reports the speed of the selected program
    EXPECT_DOUBLE_EQ(speed(), 0);
}

TEST_F(HorizonT20204Test, ConsoleMessagesAreAcknowledgedOnce) {
    feed(frame(0x02, 0x02, QByteArray(14, char(0)))); // status sent when Start is pressed on the console
    feed(frame(0x01, 0x17, QByteArray(7, char(0))));
    feed(frame(0x01, 0x17, QByteArray(7, char(0))));
    feed(frame(0x02, 0x00, QByteArray::fromHex("0500"))); // acknowledge of a speed command: not acknowledged
    EXPECT_EQ(HorizonT20204TestAccess::pendingAcks(device), QList<uint16_t>({0x0202, 0x0117}));
}

TEST_F(HorizonT20204Test, MetricConsoleIsDetected) {
    feed(workoutData(1, 4969, 0)); // 8.0 km/h shown on the console
    EXPECT_EQ(HorizonT20204TestAccess::metric(device), 1);
    EXPECT_DOUBLE_EQ(speed(), 8.0);
    feed(workoutData(1, 620, 0)); // 1.0 km/h, read from a T202-04
    EXPECT_DOUBLE_EQ(speed(), 1.0);
}

TEST_F(HorizonT20204Test, ImperialConsoleNeedsThreeSpeeds) {
    feed(workoutData(1, 3000, 0));
    feed(workoutData(1, 3000, 0));
    feed(workoutData(1, 3100, 0));
    EXPECT_EQ(HorizonT20204TestAccess::metric(device), -1);
    feed(workoutData(1, 3200, 0));
    EXPECT_EQ(HorizonT20204TestAccess::metric(device), 0);
}

TEST_F(HorizonT20204Test, UnitsAreNotLearnedWhileTheBeltDoesNotRun) {
    feed(workoutData(uint8_t(2 - 7), 4969, 0));
    EXPECT_EQ(HorizonT20204TestAccess::metric(device), -1);
}

TEST_F(HorizonT20204Test, StartIsTheStartKey) {
    HorizonT20204TestAccess::start(device);
    ASSERT_EQ(sent().size(), 1);
    EXPECT_EQ(sent().at(0), frame(0x02, 0x03, QByteArray(1, char(0x01))));
}

TEST_F(HorizonT20204Test, PauseIsThePauseKey) {
    HorizonT20204TestAccess::stop(device, true);
    ASSERT_EQ(sent().size(), 1);
    EXPECT_EQ(sent().at(0), frame(0x02, 0x03, QByteArray(1, char(0x00))));
}

TEST_F(HorizonT20204Test, StopEndsTheWorkout) {
    HorizonT20204TestAccess::stop(device, false);
    ASSERT_EQ(sent().size(), 1);
    EXPECT_EQ(sent().at(0), frame(0x01, 0x14, QByteArray()));
}

TEST_F(HorizonT20204Test, DisablePauseSendsNothing) {
    settings.qsettings.setValue(QZSettings::horizon_treadmill_disable_pause, true);
    HorizonT20204TestAccess::stop(device, true);
    HorizonT20204TestAccess::stop(device, false);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(HorizonT20204Test, SpeedIsSentInTheConsoleUnits) {
    HorizonT20204TestAccess::forceSpeed(device, 5.0);
    EXPECT_TRUE(sent().isEmpty()); // units not known yet
    feed(workoutData(1, 4969, 0)); // metric console
    HorizonT20204TestAccess::forceSpeed(device, 5.5);
    ASSERT_EQ(sent().size(), 1);
    EXPECT_EQ(sent().at(0), frame(0x02, 0x05, QByteArray::fromHex("37000000")));
}

TEST_F(HorizonT20204Test, InclineIsSent) {
    HorizonT20204TestAccess::forceIncline(device, 3.5);
    ASSERT_EQ(sent().size(), 1);
    EXPECT_EQ(sent().at(0), frame(0x02, 0x06, QByteArray::fromHex("230000")));
}
