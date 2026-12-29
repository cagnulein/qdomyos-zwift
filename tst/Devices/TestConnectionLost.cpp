#include <gtest/gtest.h>

#include <QThread>

#include "Tools/testsettings.h"
#include "devices/bike.h"
#include "devices/elliptical.h"
#include "devices/fitshowrower/fitshowrower.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "devices/rower.h"
#include "devices/sportsplusbike/sportsplusbike.h"
#include "devices/treadmill.h"
#include "qzsettings.h"

// The treadmill of #6099 lost the Bluetooth connection at 6 km/h and 15 %: QZ went on adding distance and ascent
// from these last values for 40 minutes.

class ConnectionLostTestAccess {
  public:
    // a status packet of a running FitShow treadmill
    static void feed(fitshowtreadmill &device, quint8 tenthsOfKmh) {
        QByteArray payload = QByteArray::fromHex("5103000005000000000000000000");
        payload[2] = static_cast<char>(tenthsOfKmh);
        quint8 checksum = 0;
        for (char byte : payload)
            checksum ^= static_cast<quint8>(byte);
        QByteArray frame(1, char(2));
        frame += payload;
        frame += char(checksum);
        frame += char(3);
        device.characteristicChanged(QLowEnergyCharacteristic(), frame);
    }
    static QDateTime lastPacket(const fitshowtreadmill &device) { return device.lastTimeCharacteristicChanged; }

    // the totals of a FitShow rower
    static void feed(fitshowrower &device, quint32 meters, double kcal, quint16 strokes) {
        if (!device.distanceClock.isValid())
            device.distanceClock.start();
        fitshowrower::Packet packet;
        packet.valid = true;
        packet.command = 0x43;
        packet.subcommand = 0x01;
        packet.distanceMeters = meters;
        packet.calories = kcal;
        packet.strokeCount = strokes;
        device.applyPacket(packet);
    }

    static void makeHt(sportsplusbike &device) { device.ht_variant_bike = true; }
    // 25.0 km/h
    static void feedSpeed(sportsplusbike &device) {
        device.characteristicChanged(QLowEnergyCharacteristic(), QByteArray::fromHex("200002500000000000000000"));
    }
    // 120 W
    static void feedPower(sportsplusbike &device) {
        device.characteristicChanged(QLowEnergyCharacteristic(), QByteArray::fromHex("201000000000000000012000"));
    }
    static double watts(sportsplusbike &device) { return device.watts(); }
    static QDateTime lastPacket(const sportsplusbike &device) { return device.lastRefreshCharacteristicChanged; }
    static QDateTime lastSpeedPacket(const sportsplusbike &device) { return device.lastTimeCharChanged; }
};

namespace {
using Access = ConnectionLostTestAccess;

// The real drivers, with a controller that is never connected
template <class Base> class DriverUnderTest : public Base {
  public:
    using Base::Base;
    void makeController() {
        const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")),
                                        QStringLiteral("TEST"), 0);
        this->bluetoothDevice = info;
        this->m_control = QLowEnergyController::createCentral(info, this);
    }
    double kcal() { return this->KCal.value(); }
    double km() { return this->Distance.value(); }
};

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
    double countedTime() { return this->countedSeconds(); }
    void consoleTime(double seconds) { this->elapsed = seconds; }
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

// A sensor that comes or goes during the interruption: its counters follow it at once
TEST_F(ConnectionLostTest, ASensorConnectedDuringTheInterruption) {
    LostDevice<treadmill> device;
    start(device);
    device.count(1, 0.1);
    lose(device);
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
    EXPECT_DOUBLE_EQ(device.steps(), 10);

    device.setLiveSensors(true, true, true);
    device.count(1, 5); // may cover the time without the sensor
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
    EXPECT_DOUBLE_EQ(device.steps(), 10);
    device.setLiveSensors(true, true, true); // homeform repeats it every second
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.2, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 20);
    EXPECT_DOUBLE_EQ(device.kcal(), 1); // the calories are those of the machine

    device.trackConnection(true, true, 60000);
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.3, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 30);
}

TEST_F(ConnectionLostTest, ASensorLostDuringTheInterruption) {
    LostDevice<treadmill> device;
    start(device);
    device.setLiveSensors(true, true, true);
    lose(device);
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
    EXPECT_DOUBLE_EQ(device.steps(), 10);

    device.setLiveSensors(false, false, false);
    device.count(1, 0.1);
    device.count(1, 0.1);
    EXPECT_FALSE(device.recordsSpeed());
    EXPECT_FALSE(device.recordsCadence());
    EXPECT_FALSE(device.recordsPower());
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
    EXPECT_DOUBLE_EQ(device.steps(), 10);

    device.trackConnection(true, true, 60000);
    device.count(50, 5); // the whole interruption
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.2, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 20);
}

TEST_F(ConnectionLostTest, StrokesFollowTheSensor) {
    LostRower device;
    start(device);
    device.setLiveSensors(false, true, false);
    lose(device);
    device.strokes(5);
    device.setLiveSensors(false, false, false);
    device.strokes(5);
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 5);
    device.setLiveSensors(false, true, false);
    device.strokes(100); // may cover the time without the sensor
    device.strokes(1);
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 6);
}

TEST_F(ConnectionLostTest, ASensorChangesNothingWhileConnected) {
    LostDevice<treadmill> device;
    start(device);
    device.setLiveSensors(true, true, true);
    device.count(1, 0.1);
    device.setLiveSensors(false, false, false);
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.2, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 20);
    EXPECT_DOUBLE_EQ(device.kcal(), 2);
}

// Stop during the interruption, the connection comes back, Start
TEST_F(ConnectionLostTest, ANewWorkoutAfterTheConnectionIsBack) {
    LostDevice<treadmill> device;
    start(device);
    device.count(1, 0.1);
    lose(device);
    device.tick();
    device.setPaused(true);
    EXPECT_EQ(device.trackConnection(true, false, 60000), bluetoothdevice::ConnectionBack);
    device.count(50, 5); // the whole interruption, in the workout that is over
    device.tick();

    device.clearStats();
    device.setPaused(false);
    EXPECT_FALSE(device.connectionLost());
    EXPECT_EQ(device.elapsedSeconds(), 0);
    EXPECT_EQ(device.countedTime(), 0);
    device.packet(6.0, 15.0, 140, 197);
    device.count(1, 0.1);
    device.tick();
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 10);
    EXPECT_GT(device.elapsedSeconds(), 0);
    EXPECT_NEAR(device.countedTime(), device.elapsedSeconds(), 1e-9);
    EXPECT_NEAR(device.movingSeconds(), device.elapsedSeconds(), 1e-9);
    EXPECT_GT(device.joules(), 0);
    EXPECT_GT(device.elevationGain().value(), 0);
}

// Start before the first packet after the interruption: that packet covers it, and is not a part of the new workout
TEST_F(ConnectionLostTest, ANewWorkoutBeforeTheFirstPacket) {
    LostDevice<treadmill> device;
    start(device);
    lose(device);
    device.setPaused(true);
    device.trackConnection(true, false, 60000);
    device.clearStats();
    device.setPaused(false);
    device.count(50, 5);
    EXPECT_DOUBLE_EQ(device.kcal(), 0);
    EXPECT_DOUBLE_EQ(device.km(), 0);
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
}

// Stop and Start while the machine is still missing: nothing is counted until it is back
TEST_F(ConnectionLostTest, ANewWorkoutWithoutTheConnection) {
    LostDevice<treadmill> device;
    start(device);
    device.count(1, 0.1);
    lose(device);
    device.tick();
    device.setPaused(true);
    device.trackConnection(false, false, 20000);
    device.clearStats();
    device.setPaused(false);
    EXPECT_EQ(device.countedTime(), 0);

    EXPECT_EQ(device.trackConnection(false, true, 21000), bluetoothdevice::ConnectionUnchanged);
    EXPECT_TRUE(device.connectionLost());
    device.count(1, 0.1);
    device.tick();
    EXPECT_DOUBLE_EQ(device.kcal(), 0);
    EXPECT_DOUBLE_EQ(device.km(), 0);
    EXPECT_EQ(device.movingSeconds(), 0);
    EXPECT_GT(device.elapsedSeconds(), 0);
    EXPECT_NEAR(device.countedTime(), 0, 1e-9);

    device.trackConnection(true, true, 60000);
    device.count(50, 5);
    device.tick();
    const double notCounted = device.elapsedSeconds();
    device.count(1, 0.1);
    device.tick();
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
    EXPECT_NEAR(device.countedTime(), device.elapsedSeconds() - notCounted, 1e-9);
    EXPECT_NEAR(device.movingSeconds(), device.countedTime(), 1e-9);
}

// Most drivers don't update without a connection: the first update after it must not bring the time before Start
TEST_F(ConnectionLostTest, TheTimeBeforeStartIsNotInTheNewWorkout) {
    LostDevice<treadmill> device;
    start(device);
    lose(device);
    device.setPaused(true);
    QThread::msleep(1000);
    device.trackConnection(false, false, 20000);
    device.clearStats();
    device.setPaused(false);
    device.trackConnection(false, true, 21000);
    device.trackConnection(true, true, 60000);
    device.tick();
    EXPECT_GT(device.elapsedSeconds(), 0);
    EXPECT_LT(device.elapsedSeconds(), 0.9);
    EXPECT_NEAR(device.countedTime(), 0, 1e-9);
}

// Pause and Resume during the interruption: the time before the pause counts, the pause does not
TEST_F(ConnectionLostTest, ThePauseDuringTheInterruptionIsNotCounted) {
    LostDevice<treadmill> device;
    start(device);
    lose(device);
    const double before = device.elapsedSeconds();
    QThread::msleep(500);
    device.setPaused(true);
    device.trackConnection(false, false, 20000);
    EXPECT_GT(device.elapsedSeconds() - before, 0.45);
    const double atPause = device.elapsedSeconds();
    QThread::msleep(1000);
    device.trackConnection(false, false, 21000);
    EXPECT_DOUBLE_EQ(device.elapsedSeconds(), atPause);
    device.setPaused(false);
    device.trackConnection(false, true, 22000);
    device.trackConnection(true, true, 60000);
    device.tick();
    EXPECT_GT(device.elapsedSeconds(), atPause);
    EXPECT_LT(device.elapsedSeconds() - atPause, 0.9);
    // nothing else was counted in all this time
    EXPECT_NEAR(device.countedTime(), before, 1e-9);
}

// Stop in the first 10 seconds, before the interruption counts as one
TEST_F(ConnectionLostTest, ANewWorkoutAfterAnEarlyStop) {
    LostDevice<treadmill> device;
    start(device);
    device.setLiveSensors(true, true, true);
    device.trackConnection(false, true, 1000);
    device.setPaused(true);
    device.trackConnection(false, false, 3000);
    device.clearStats();
    device.setPaused(false);
    EXPECT_EQ(device.trackConnection(false, true, 300000), bluetoothdevice::ConnectionLost);
    device.trackConnection(false, true, 301000);
    device.trackConnection(true, true, 360000);
    device.count(50, 5);
    EXPECT_DOUBLE_EQ(device.km(), 0);
    EXPECT_DOUBLE_EQ(device.steps(), 0);
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 10);
}

// The same, and the machine is back before Start
TEST_F(ConnectionLostTest, ANewWorkoutAfterAnEarlyStopAndTheConnection) {
    LostDevice<treadmill> device;
    start(device);
    device.trackConnection(false, true, 1000);
    device.setPaused(true);
    device.trackConnection(false, false, 3000);
    EXPECT_EQ(device.trackConnection(true, false, 300000), bluetoothdevice::ConnectionUnchanged);
    device.clearStats();
    device.setPaused(false);
    device.trackConnection(true, true, 301000);
    device.count(50, 5); // the time without the connection
    EXPECT_DOUBLE_EQ(device.kcal(), 0);
    EXPECT_DOUBLE_EQ(device.km(), 0);
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
}

// A machine that connects for the first time while QZ is stopped loses nothing
TEST_F(ConnectionLostTest, TheFirstConnectionLosesNothing) {
    LostDevice<treadmill> device;
    device.trackConnection(false, false, 0);
    device.trackConnection(true, false, 5000);
    device.count(1, 0.1);
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
    EXPECT_DOUBLE_EQ(device.km(), 0.1);
}

// The console counts the time by itself: what QZ has added to it at Stop would be missing in the new workout
TEST_F(ConnectionLostTest, TheTimeOfTheConsoleStaysAsItIs) {
    LostDevice<treadmill> device;
    start(device);
    device.consoleTime(300);
    lose(device);
    QThread::msleep(100);
    device.setPaused(true);
    device.trackConnection(false, false, 20000);
    device.clearStats();
    device.setPaused(false);
    device.trackConnection(true, true, 60000);
    device.consoleTime(300);
    EXPECT_EQ(device.elapsedSeconds(), 0);
    device.consoleTime(310);
    EXPECT_EQ(device.elapsedSeconds(), 10);
}

// With a live speed sensor the distance is not held, but the first packet covers also the time before Start
TEST_F(ConnectionLostTest, ANewWorkoutWithALiveSensor) {
    LostDevice<treadmill> device;
    start(device);
    device.setLiveSensors(true, true, true);
    lose(device);
    device.setPaused(true);
    device.trackConnection(false, false, 20000);
    device.clearStats();
    device.setPaused(false);
    device.trackConnection(false, true, 21000);
    device.trackConnection(true, true, 60000);
    device.count(50, 5);
    EXPECT_DOUBLE_EQ(device.km(), 0);
    EXPECT_DOUBLE_EQ(device.steps(), 0);
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
    EXPECT_DOUBLE_EQ(device.steps(), 10);

    // connected again before Start
    lose(device);
    device.setPaused(true);
    device.trackConnection(false, false, 70000);
    device.trackConnection(true, false, 80000);
    device.clearStats();
    device.setPaused(false);
    device.count(50, 5);
    EXPECT_NEAR(device.km(), 0, 1e-9);
    device.count(1, 0.1);
    EXPECT_NEAR(device.km(), 0.1, 1e-9);
}

// The console may set the time of the new workout before QZ has added a second to it
TEST_F(ConnectionLostTest, TheTimeLeftOutEndsWithTheWorkout) {
    LostDevice<treadmill> device;
    start(device);
    lose(device);
    device.tick();
    device.tick();
    EXPECT_LT(device.countedTime(), device.elapsedSeconds());
    device.clearStats();
    device.consoleTime(100);
    EXPECT_GT(device.elapsedSeconds(), 90);
    EXPECT_DOUBLE_EQ(device.countedTime(), device.elapsedSeconds());
}

// Without an interruption the FitShow treadmill counts speed x time of every packet, as before
TEST_F(ConnectionLostTest, FitShowTreadmillDistanceOfANormalWorkout) {
    DriverUnderTest<fitshowtreadmill> device;
    device.makeController();
    device.trackConnection(true, true, 0);
    Access::feed(device, 100);
    Access::feed(device, 100); // the clock of the driver starts with the second packet
    EXPECT_EQ(device.km(), 0);

    double expected = 0;
    double tolerance = 0;
    const auto ride = [&]() {
        for (int i = 0; i < 10; i++) {
            const quint8 speed = i % 2 ? 100 : 60;
            const QDateTime before = Access::lastPacket(device);
            QThread::msleep(20);
            Access::feed(device, speed);
            device.trackConnection(true, true, i * 1000);
            const double kmPerMs = speed / 10.0 / 3600000.0;
            expected += kmPerMs * before.msecsTo(Access::lastPacket(device));
            tolerance += kmPerMs * 5; // the driver reads the clock twice
        }
    };
    ride();
    EXPECT_GT(expected, 0);
    EXPECT_NEAR(device.km(), expected, tolerance);

    // the next workout starts from zero
    device.clearStats();
    EXPECT_EQ(device.km(), 0);
    expected = 0;
    tolerance = 0;
    ride();
    EXPECT_NEAR(device.km(), expected, tolerance);
}

TEST_F(ConnectionLostTest, FitShowTreadmillDistanceStops) {
    DriverUnderTest<fitshowtreadmill> device;
    device.makeController();
    device.trackConnection(true, true, 0);
    for (int i = 0; i < 4; i++) {
        QThread::msleep(20);
        Access::feed(device, 100);
    }
    const double km = device.km();
    EXPECT_GT(km, 0);
    device.trackConnection(false, true, 1000);
    ASSERT_EQ(device.trackConnection(false, true, 11000), bluetoothdevice::ConnectionLost);
    QThread::msleep(100);
    device.trackConnection(true, true, 60000);
    Access::feed(device, 100); // the whole interruption
    EXPECT_DOUBLE_EQ(device.km(), km);
    QThread::msleep(20);
    Access::feed(device, 100);
    EXPECT_GT(device.km(), km);
}

// The FitShow rower sends totals: the distance is their increase, the rest is taken as it is
TEST_F(ConnectionLostTest, FitShowRowerCountersOfANormalWorkout) {
    DriverUnderTest<fitshowrower> device(false, false);
    device.trackConnection(true, true, 0);
    Access::feed(device, 100, 5, 10);
    EXPECT_EQ(device.km(), 0);
    Access::feed(device, 110, 6, 14);
    Access::feed(device, 125, 7, 20);
    EXPECT_NEAR(device.km(), 0.025, 1e-9);
    EXPECT_DOUBLE_EQ(device.kcal(), 7);
    EXPECT_DOUBLE_EQ(device.currentStrokesCount().value(), 20);

    device.setPaused(true);
    Access::feed(device, 200, 7, 20);
    device.setPaused(false);
    EXPECT_NEAR(device.km(), 0.025, 1e-9);

    device.clearStats();
    Access::feed(device, 230, 8, 26);
    EXPECT_NEAR(device.km(), 0.03, 1e-9);
    EXPECT_DOUBLE_EQ(device.kcal(), 1);
}

// Without an interruption the SportsPlus HT bike counts the calories of the power of every packet, as before
TEST_F(ConnectionLostTest, SportsPlusHtCountersOfANormalWorkout) {
    DriverUnderTest<sportsplusbike> device(false, false);
    device.makeController();
    Access::makeHt(device);
    device.trackConnection(true, true, 0);
    Access::feedSpeed(device);
    Access::feedPower(device);

    const double weight = settings.qsettings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    double kcal = device.kcal();
    double km = device.km();
    const auto ride = [&]() {
        for (int i = 0; i < 10; i++) {
            const QDateTime before = Access::lastPacket(device);
            const QDateTime speedBefore = Access::lastSpeedPacket(device);
            QThread::msleep(20);
            if (i % 2) {
                Access::feedPower(device);
            } else {
                Access::feedSpeed(device);
                km += 25.0 / 3600000.0 * speedBefore.msecsTo(Access::lastSpeedPacket(device));
            }
            kcal += metric::cyclingCaloriesPerMinute(Access::watts(device), weight) / 60000.0 *
                    before.msecsTo(Access::lastPacket(device));
            device.trackConnection(true, true, i * 1000);
        }
    };
    ride();
    EXPECT_EQ(Access::watts(device), 120);
    EXPECT_GT(device.kcal(), 0);
    EXPECT_NEAR(device.kcal(), kcal, 1e-9);
    EXPECT_NEAR(device.km(), km, 1e-9);

    device.clearStats();
    EXPECT_EQ(device.kcal(), 0);
    EXPECT_EQ(device.km(), 0);
    kcal = 0;
    km = 0;
    ride();
    EXPECT_NEAR(device.kcal(), kcal, 1e-9);
    EXPECT_NEAR(device.km(), km, 1e-9);
}

TEST_F(ConnectionLostTest, SportsPlusHtCountersStop) {
    DriverUnderTest<sportsplusbike> device(false, false);
    device.makeController();
    Access::makeHt(device);
    device.trackConnection(true, true, 0);
    for (int i = 0; i < 3; i++) {
        QThread::msleep(20);
        Access::feedSpeed(device);
        Access::feedPower(device);
    }
    const double kcal = device.kcal();
    EXPECT_GT(kcal, 0);
    device.trackConnection(false, true, 1000);
    ASSERT_EQ(device.trackConnection(false, true, 11000), bluetoothdevice::ConnectionLost);
    QThread::msleep(100);
    device.trackConnection(true, true, 60000);
    Access::feedPower(device); // the whole interruption
    EXPECT_DOUBLE_EQ(device.kcal(), kcal);
    QThread::msleep(20);
    Access::feedPower(device);
    EXPECT_GT(device.kcal(), kcal);
}
