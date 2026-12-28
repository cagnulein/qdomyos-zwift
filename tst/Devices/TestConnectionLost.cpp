#include <gtest/gtest.h>

#include <QThread>

#include "Tools/testsettings.h"
#include "devices/bike.h"
#include "devices/elliptical.h"
#include "devices/rower.h"
#include "devices/treadmill.h"
#include "qzsettings.h"

// The treadmill of #6099 lost the Bluetooth connection at 6 km/h and 15 %: QZ went on adding distance and ascent
// from these last values for 40 minutes.

namespace {
template <class Base> class LostDevice : public Base {
  public:
    void packet(double speed, double inclination, double cadence, double power) {
        this->Speed = speed;
        this->Inclination = inclination;
        this->Cadence = cadence;
        this->m_watt = power;
    }
    // one update of the driver, 20 ms after the previous one
    void tick() {
        QThread::msleep(20);
        this->update_metrics(false, 0);
    }
    // what the drivers do with a packet
    void count(double kcal, double km) {
        this->KCal += kcal;
        this->Distance += km;
        this->StepCount += 10;
    }
    void consoleTotal(double km) { this->Distance = km; }
    void consoleIncrease(double km) { this->Distance.addMeasured(km); }
    double kcal() { return this->KCal.value(); }
    double km() { return this->Distance.value(); }
    double steps() { return this->StepCount.value(); }
    double joules() { return this->m_jouls.value(); }
    double movingSeconds() { return this->moving.value(); }
    double elapsedSeconds() { return this->elapsed.value(); }
};

class LostRower : public LostDevice<rower> {
  public:
    void strokes(double count) { StrokesCount += count; }
};

class ConnectionLostTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("ConnectionLost")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
    }
    void TearDown() override { settings.deactivate(); }

    template <class Device> void start(Device &device) {
        device.trackConnection(true, true, 0);
        device.packet(6.0, 15.0, 140, 197);
        device.tick(); // the first update sets the watts to zero
        device.packet(6.0, 15.0, 140, 197);
        device.tick();
    }
    template <class Device> void lose(Device &device) {
        device.trackConnection(false, true, 1000);
        ASSERT_EQ(device.trackConnection(false, true, 11000), bluetoothdevice::ConnectionLost);
    }

    // The counters stop while the connection is lost; the first update after it covers the interruption: skipped too
    template <class Device> void expectTheCountersStop() {
        Device device;
        start(device);
        const double before = device.elevationGain().value();
        EXPECT_GT(before, 0);
        lose(device);
        const double ascent = device.elevationGain().value();
        const double joules = device.joules();
        EXPECT_GT(joules, 0);
        const double moving = device.movingSeconds();
        const double elapsed = device.elapsedSeconds();
        device.tick();
        device.tick();
        EXPECT_EQ(device.elevationGain().value(), ascent);
        EXPECT_EQ(device.joules(), joules);
        EXPECT_EQ(device.movingSeconds(), moving);
        EXPECT_GT(device.elapsedSeconds(), elapsed);

        EXPECT_EQ(device.trackConnection(true, true, 60000), bluetoothdevice::ConnectionBack);
        device.tick();
        EXPECT_EQ(device.elevationGain().value(), ascent);
        device.tick();
        EXPECT_GT(device.elevationGain().value(), ascent);
        EXPECT_GT(device.joules(), joules);
        EXPECT_GT(device.movingSeconds(), moving);
    }
};
} // namespace

TEST_F(ConnectionLostTest, LostAfterTenSecondsOnce) {
    LostDevice<treadmill> device;
    start(device);
    EXPECT_EQ(device.trackConnection(false, true, 1000), bluetoothdevice::ConnectionUnchanged);
    EXPECT_EQ(device.trackConnection(false, true, 10999), bluetoothdevice::ConnectionUnchanged);
    EXPECT_FALSE(device.connectionLost());
    EXPECT_EQ(device.trackConnection(false, true, 11000), bluetoothdevice::ConnectionLost);
    EXPECT_TRUE(device.connectionLost());
    EXPECT_EQ(device.trackConnection(false, true, 12000), bluetoothdevice::ConnectionUnchanged);
}

// The drivers send the current speed together with a new incline: a zero would stop the belt after a reconnection
TEST_F(ConnectionLostTest, TheMetricsKeepTheirValues) {
    LostDevice<treadmill> device;
    start(device);
    lose(device);
    device.tick();
    EXPECT_EQ(device.currentSpeed().value(), 6.0);
    EXPECT_EQ(device.currentInclination().value(), 15.0);
}

TEST_F(ConnectionLostTest, TreadmillCountersStop) { expectTheCountersStop<LostDevice<treadmill>>(); }
TEST_F(ConnectionLostTest, EllipticalCountersStop) { expectTheCountersStop<LostDevice<elliptical>>(); }
TEST_F(ConnectionLostTest, BikeCountersStop) { expectTheCountersStop<LostDevice<bike>>(); }

TEST_F(ConnectionLostTest, WhatTheDriversCountStops) {
    LostDevice<treadmill> device;
    start(device);
    device.count(1, 0.1);
    lose(device);
    device.count(1, 0.1);
    device.trackConnection(true, true, 60000);
    device.count(50, 5); // the first packet covers the whole interruption
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
    EXPECT_DOUBLE_EQ(device.steps(), 10);
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.kcal(), 2);
    EXPECT_DOUBLE_EQ(device.km(), 0.2);
    EXPECT_DOUBLE_EQ(device.steps(), 20);
}

TEST_F(ConnectionLostTest, StrokesStop) {
    LostRower device;
    start(device);
    device.strokes(5);
    lose(device);
    device.strokes(5);
    device.trackConnection(true, true, 60000);
    device.strokes(100); // the whole interruption
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 5);
    device.strokes(1);
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 6);
}

// The total stands still, so the resting calories of this time must not be taken off from it
TEST_F(ConnectionLostTest, ActiveCaloriesDontFall) {
    settings.qsettings.setValue(QZSettings::calories_active_only, true);
    LostDevice<bike> device;
    start(device);
    device.count(1, 0);
    lose(device);
    const double active = device.calories().value();
    const double elapsed = device.elapsedSeconds();
    EXPECT_GT(active, 0);
    device.tick();
    device.tick();
    EXPECT_GT(device.elapsedSeconds(), elapsed);
    EXPECT_DOUBLE_EQ(device.calories().value(), active);

    // a new workout starts from zero
    device.clearStats();
    EXPECT_DOUBLE_EQ(device.calories().value(), 0);
}

// A console that counts by itself went on without QZ: its total is right
TEST_F(ConnectionLostTest, TheTotalOfTheConsoleIsTaken) {
    LostDevice<treadmill> device;
    start(device);
    device.consoleTotal(1.0);
    lose(device);
    device.trackConnection(true, true, 60000);
    device.consoleTotal(1.5);
    EXPECT_DOUBLE_EQ(device.km(), 1.5);
}

TEST_F(ConnectionLostTest, TheIncreaseOfTheConsoleIsTaken) {
    LostDevice<treadmill> device;
    start(device);
    device.consoleIncrease(1.0);
    lose(device);
    device.consoleIncrease(0.5); // before homeform has seen the connection
    device.trackConnection(true, true, 60000);
    device.consoleIncrease(0.1);
    EXPECT_DOUBLE_EQ(device.km(), 1.6);
}

// The packet comes before homeform has seen the connection: nothing of the interruption is counted
TEST_F(ConnectionLostTest, ThePacketBeforeConnectionBack) {
    LostDevice<treadmill> device;
    start(device);
    lose(device);
    device.count(50, 5);
    device.trackConnection(true, true, 60000);
    device.count(0.01, 0.001); // one small share is lost with it
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
}

TEST_F(ConnectionLostTest, OnlyTheLiveSensorsAreRecorded) {
    LostDevice<treadmill> device;
    start(device);
    device.setLiveSensors(false, true, false);
    EXPECT_TRUE(device.recordsSpeed());
    lose(device);
    EXPECT_FALSE(device.recordsSpeed());
    EXPECT_TRUE(device.recordsCadence());
    EXPECT_FALSE(device.recordsPower());
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.km(), 0);
    EXPECT_DOUBLE_EQ(device.steps(), 10); // from the cadence of the sensor
}

TEST_F(ConnectionLostTest, ShortInterruptionChangesNothing) {
    LostDevice<treadmill> device;
    start(device);
    const double ascent = device.elevationGain().value();
    device.trackConnection(false, true, 1000);
    device.trackConnection(false, true, 9000);
    EXPECT_EQ(device.trackConnection(true, true, 10000), bluetoothdevice::ConnectionUnchanged);
    // a new interruption counts from its own start
    EXPECT_EQ(device.trackConnection(false, true, 12000), bluetoothdevice::ConnectionUnchanged);
    device.tick();
    EXPECT_GT(device.elevationGain().value(), ascent);
}

TEST_F(ConnectionLostTest, NothingWhilePausedOrStopped) {
    LostDevice<treadmill> device;
    start(device);
    device.trackConnection(false, false, 1000);
    EXPECT_EQ(device.trackConnection(false, false, 60000), bluetoothdevice::ConnectionUnchanged);
    // resumed while the treadmill is still missing
    EXPECT_EQ(device.trackConnection(false, true, 61000), bluetoothdevice::ConnectionLost);
}

TEST_F(ConnectionLostTest, NothingForAMachineAtRest) {
    LostDevice<treadmill> device;
    device.trackConnection(true, true, 0);
    device.packet(0, 0, 0, 0);
    device.trackConnection(false, true, 1000);
    EXPECT_EQ(device.trackConnection(false, true, 60000), bluetoothdevice::ConnectionUnchanged);
}

TEST_F(ConnectionLostTest, NothingBeforeTheFirstConnection) {
    LostDevice<treadmill> device;
    device.packet(6.0, 0, 0, 0);
    device.trackConnection(false, true, 0);
    EXPECT_EQ(device.trackConnection(false, true, 60000), bluetoothdevice::ConnectionUnchanged);
}
