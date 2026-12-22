#include <gtest/gtest.h>

#include <QFile>
#include <QTemporaryDir>

#include "devices/bike.h"
#include "devices/rower.h"
#include "devices/treadmill.h"
#include "workoutsnapshot.h"

namespace {

// the totals and averages of a device are protected: the drivers write them
class TestTreadmill : public treadmill {
  public:
    using treadmill::Cadence;
    using treadmill::Distance;
    using treadmill::elapsed;
    using treadmill::elevationAcc;
    using treadmill::hrZonesSeconds;
    using treadmill::KCal;
    using treadmill::Speed;
};

class TestBike : public bike {
  public:
    using bike::Distance;
    using bike::Inclination;
    using bike::negativeElevationAcc;
    using bike::StepCount;
};

class TestRower : public rower {
  public:
    using rower::StrokesCount;
};

SessionLine line(double speed, uint32_t elapsed) {
    return SessionLine(speed, -2, 1.5, 180, 12, 34, 140, 5.5, 85, 77.5, 10.25, 3.5, elapsed, true, 321, 24.5, 30,
                       9.5, QGeoCoordinate(45.1, 7.6, 250), 110, 240, 8.5, 1234, 90, 200, 15, -100, 10.5, 37.5, 33.5,
                       2.5, 55, QList<double>{810.5, 795}, QDateTime(QDate(2026, 12, 22), QTime(18, 40, 5)));
}

WorkoutSnapshot snapshot() {
    WorkoutSnapshot s;
    s.savedAt = QDateTime(QDate(2026, 12, 22), QTime(19, 22));
    s.deviceType = TREADMILL;
    s.deviceName = QStringLiteral("Дорожка");
    s.processFlag = 2;
    s.sport = 1;
    s.activityName = QStringLiteral("Run");
    s.instructorName = QStringLiteral("Coach");
    s.workoutName = QStringLiteral("Hills");
    s.pelotonRideId = QStringLiteral("abc");
    s.pelotonUrl = QStringLiteral("https://example.com/abc");
    metric::State distance;
    distance.value = 5.25;
    distance.lapValue = 1.25;
    s.metrics.insert(QStringLiteral("distance"), distance);
    s.session = {line(10.5, 1), line(0, 2)};
    return s;
}

// what treadmill A had done when QZ was closed
void ride(TestTreadmill &t) {
    t.elapsed = 600;
    t.Distance = 2;
    t.setLap();
    t.elapsed = 900;
    t.Distance = 3;
    t.KCal = 250;
    t.elevationAcc = 40;
    t.hrZonesSeconds[1].setValue(120);
    t.Speed = 10;
    t.Speed = 14;
}

} // namespace

TEST(WorkoutSnapshotTest, EveryFieldSurvivesTheFile) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("workout-current.dat"));
    const WorkoutSnapshot a = snapshot();
    ASSERT_TRUE(a.save(file));
    WorkoutSnapshot b;
    ASSERT_TRUE(b.load(file));

    EXPECT_EQ(a.savedAt, b.savedAt);
    EXPECT_EQ(a.deviceType, b.deviceType);
    EXPECT_EQ(a.deviceName, b.deviceName);
    EXPECT_EQ(a.processFlag, b.processFlag);
    EXPECT_EQ(a.sport, b.sport);
    EXPECT_EQ(a.activityName, b.activityName);
    EXPECT_EQ(a.instructorName, b.instructorName);
    EXPECT_EQ(a.workoutName, b.workoutName);
    EXPECT_EQ(a.pelotonRideId, b.pelotonRideId);
    EXPECT_EQ(a.pelotonUrl, b.pelotonUrl);
    EXPECT_DOUBLE_EQ(5.25, b.metrics.value(QStringLiteral("distance")).value);
    EXPECT_DOUBLE_EQ(1.25, b.metrics.value(QStringLiteral("distance")).lapValue);

    ASSERT_EQ(2, b.session.size());
    const SessionLine &x = a.session.at(0), &y = b.session.at(0);
    EXPECT_EQ(x.speed, y.speed);
    EXPECT_EQ(x.inclination, y.inclination);
    EXPECT_EQ(x.distance, y.distance);
    EXPECT_EQ(x.watt, y.watt);
    EXPECT_EQ(x.resistance, y.resistance);
    EXPECT_EQ(x.peloton_resistance, y.peloton_resistance);
    EXPECT_EQ(x.heart, y.heart);
    EXPECT_EQ(x.pace, y.pace);
    EXPECT_EQ(x.cadence, y.cadence);
    EXPECT_EQ(x.time, y.time);
    EXPECT_EQ(x.calories, y.calories);
    EXPECT_EQ(x.elevationGain, y.elevationGain);
    EXPECT_EQ(x.negativeElevationGain, y.negativeElevationGain);
    EXPECT_EQ(x.elapsedTime, y.elapsedTime);
    EXPECT_EQ(x.lapTrigger, y.lapTrigger);
    EXPECT_EQ(x.totalStrokes, y.totalStrokes);
    EXPECT_EQ(x.avgStrokesRate, y.avgStrokesRate);
    EXPECT_EQ(x.maxStrokesRate, y.maxStrokesRate);
    EXPECT_EQ(x.avgStrokesLength, y.avgStrokesLength);
    EXPECT_EQ(x.coordinate, y.coordinate);
    EXPECT_EQ(x.instantaneousStrideLengthCM, y.instantaneousStrideLengthCM);
    EXPECT_EQ(x.groundContactMS, y.groundContactMS);
    EXPECT_EQ(x.verticalOscillationMM, y.verticalOscillationMM);
    EXPECT_EQ(x.target_cadence, y.target_cadence);
    EXPECT_EQ(x.target_watt, y.target_watt);
    EXPECT_EQ(x.target_resistance, y.target_resistance);
    EXPECT_EQ(x.target_inclination, y.target_inclination);
    EXPECT_EQ(x.target_speed, y.target_speed);
    EXPECT_EQ(x.stepCount, y.stepCount);
    EXPECT_EQ(x.coreTemp, y.coreTemp);
    EXPECT_EQ(x.bodyTemp, y.bodyTemp);
    EXPECT_EQ(x.heatStrainIndex, y.heatStrainIndex);
    EXPECT_EQ(x.hrv, y.hrv);
    EXPECT_EQ(x.rrIntervals, y.rrIntervals);
}

TEST(WorkoutSnapshotTest, FileCutShortAnywhereIsRefused) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("whole.dat"));
    ASSERT_TRUE(snapshot().save(file));
    QFile whole(file);
    ASSERT_TRUE(whole.open(QIODevice::ReadOnly));
    const QByteArray bytes = whole.readAll();

    const QString cut = dir.filePath(QStringLiteral("cut.dat"));
    for (int size = 0; size < bytes.size(); size++) {
        QFile f(cut);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(bytes.left(size));
        f.close();
        WorkoutSnapshot s;
        EXPECT_FALSE(s.load(cut)) << size;
        EXPECT_TRUE(s.isEmpty()) << size;
    }
    WorkoutSnapshot s;
    EXPECT_FALSE(s.load(dir.filePath(QStringLiteral("missing.dat"))));
}

TEST(WorkoutSnapshotTest, IdleSecondsAreNotAWorkout) {
    SessionLine idle = line(0, 1);
    idle.watt = 0;
    idle.cadence = 0;
    EXPECT_EQ(1, WorkoutSnapshot::secondsWithData({idle, line(10, 2), idle}));
}

TEST(WorkoutSnapshotTest, TheTotalsGoOnFromTheInterruptedWorkout) {
    TestTreadmill a;
    ride(a);
    const auto state = a.workoutState();

    TestTreadmill b;
    b.resumeWorkout(state, b.workoutCounters());
    EXPECT_DOUBLE_EQ(900, b.elapsed.value());
    EXPECT_DOUBLE_EQ(300, b.elapsed.lapValue());
    EXPECT_DOUBLE_EQ(3, b.odometer());
    EXPECT_DOUBLE_EQ(1, b.lapOdometer());
    EXPECT_DOUBLE_EQ(250, b.calories().value());
    EXPECT_DOUBLE_EQ(40, b.elevationGain().value());
    EXPECT_EQ(120u, b.secondsForHeartZone(1));
    EXPECT_DOUBLE_EQ(12, b.currentSpeed().average());
    EXPECT_DOUBLE_EQ(14, b.currentSpeed().max());

    b.Distance += 0.5;
    b.elapsed += 60;
    b.hrZonesSeconds[1].setValue(b.hrZonesSeconds[1].value() + 1);
    b.Speed = 18;
    EXPECT_DOUBLE_EQ(3.5, b.odometer());
    EXPECT_DOUBLE_EQ(1.5, b.lapOdometer());
    EXPECT_DOUBLE_EQ(960, b.elapsed.value());
    EXPECT_EQ(121u, b.secondsForHeartZone(1));
    EXPECT_DOUBLE_EQ(14, b.currentSpeed().average());
}

// The console kept its totals while QZ was closed, and sends them once connected
TEST(WorkoutSnapshotTest, TheConsoleTotalIsNotCountedTwice) {
    TestTreadmill a;
    ride(a);
    const auto state = a.workoutState();

    TestTreadmill b;
    b.resumeWorkout(state, b.workoutCounters());
    b.Distance = 3.1; // the first packet of the console, before Start
    b.elevationAcc += 7;
    b.holdResumedWorkout(state);
    EXPECT_DOUBLE_EQ(40, b.elevationGain().value());
    EXPECT_DOUBLE_EQ(0, b.elevationGain().valueWithoutResumed());
    EXPECT_DOUBLE_EQ(3, b.odometer());
    EXPECT_DOUBLE_EQ(1, b.lapOdometer());
    b.Distance = 3.6;
    EXPECT_NEAR(3.5, b.odometer(), 1e-9);
    EXPECT_NEAR(0.5, b.Distance.valueWithoutResumed(), 1e-9);
}

// The question was answered while the user was running already
TEST(WorkoutSnapshotTest, AWorkoutUnderWayIsJoined) {
    TestTreadmill a;
    ride(a);

    TestTreadmill b;
    b.Distance = 3.1; // the total of the console at the first second with data
    const auto baseline = b.workoutCounters();
    b.Distance = 3.4;
    b.Speed = 18;
    b.elevationAcc += 5;
    b.resumeWorkout(a.workoutState(), baseline);
    EXPECT_NEAR(3.3, b.odometer(), 1e-9);
    EXPECT_DOUBLE_EQ(45, b.elevationGain().value());
    EXPECT_DOUBLE_EQ(14, b.currentSpeed().average());
}

TEST(WorkoutSnapshotTest, TheNextWorkoutStartsFromZero) {
    TestTreadmill a;
    ride(a);
    TestTreadmill b;
    b.resumeWorkout(a.workoutState(), b.workoutCounters());
    b.Distance += 0.5;
    b.dropResumedWorkout();
    b.clearStats();
    EXPECT_DOUBLE_EQ(0, b.odometer());
    EXPECT_DOUBLE_EQ(0, b.elapsed.value());
    EXPECT_DOUBLE_EQ(0, b.elevationGain().value());
    EXPECT_EQ(0u, b.secondsForHeartZone(1));
    EXPECT_DOUBLE_EQ(0, b.currentSpeed().average());

    // rower::clearStats() keeps the raw count of the strokes, but not those of the interrupted workout
    TestRower c;
    c.StrokesCount = 700;
    TestRower d;
    d.resumeWorkout(c.workoutState(), d.workoutCounters());
    d.StrokesCount = 5;
    EXPECT_DOUBLE_EQ(705, d.currentStrokesCount().value());
    d.dropResumedWorkout();
    d.clearStats();
    EXPECT_DOUBLE_EQ(5, d.currentStrokesCount().value());

    // the same with strokes made before Start, and a console that starts the next workout from zero
    TestRower g;
    g.resumeWorkout(c.workoutState(), g.workoutCounters());
    g.StrokesCount = 20;
    g.holdResumedWorkout(c.workoutState());
    g.StrokesCount = 50;
    EXPECT_DOUBLE_EQ(730, g.currentStrokesCount().value());
    g.dropResumedWorkout();
    g.clearStats();
    g.StrokesCount = 0;
    EXPECT_DOUBLE_EQ(0, g.currentStrokesCount().value());
    g.StrokesCount = 3;
    EXPECT_DOUBLE_EQ(3, g.currentStrokesCount().value());

    // bike::clearStats() keeps these three: only the interrupted workout goes
    TestBike e;
    e.StepCount = 900;
    e.negativeElevationAcc += 40;
    e.Inclination = 8;
    TestBike f;
    f.resumeWorkout(e.workoutState(), f.workoutCounters());
    f.StepCount += 10;
    f.negativeElevationAcc += 2;
    EXPECT_DOUBLE_EQ(910, f.StepCount.value());
    EXPECT_DOUBLE_EQ(42, f.negativeElevationAcc.value());
    EXPECT_DOUBLE_EQ(8, f.Inclination.max());
    f.dropResumedWorkout();
    f.clearStats();
    EXPECT_DOUBLE_EQ(10, f.StepCount.value());
    EXPECT_DOUBLE_EQ(2, f.negativeElevationAcc.value());
    EXPECT_DOUBLE_EQ(0, f.Inclination.max());
}

// Nothing was continued: dropResumedWorkout() leaves every total and average alone
TEST(WorkoutSnapshotTest, AnOrdinaryWorkoutIsLeftAlone) {
    TestTreadmill t;
    ride(t);
    t.dropResumedWorkout();
    EXPECT_DOUBLE_EQ(3, t.odometer());
    EXPECT_DOUBLE_EQ(1, t.lapOdometer());
    EXPECT_DOUBLE_EQ(12, t.currentSpeed().average());
    // a console that starts again from zero is shown as it is, as before
    t.Distance = 0.1;
    EXPECT_DOUBLE_EQ(0.1, t.odometer());
}

// The console kept 3.1 km while QZ was closed, and starts again from zero at Start
TEST(WorkoutSnapshotTest, TheConsoleStartsAgainFromZero) {
    TestTreadmill a;
    ride(a);
    const auto state = a.workoutState();

    TestTreadmill b;
    b.resumeWorkout(state, b.workoutCounters());
    b.Distance = 3.1;
    b.holdResumedWorkout(state);
    b.Distance = 0;
    EXPECT_NEAR(3, b.odometer(), 1e-9);
    EXPECT_NEAR(1, b.lapOdometer(), 1e-9);
    b.Distance = 0.2;
    EXPECT_NEAR(3.2, b.odometer(), 1e-9);
    EXPECT_NEAR(1.2, b.lapOdometer(), 1e-9);
    EXPECT_NEAR(0.2, b.Distance.valueWithoutResumed(), 1e-9);
    EXPECT_DOUBLE_EQ(0.2, b.Distance.counter());

    // later in the workout: what was covered since Start stays
    TestTreadmill c;
    c.resumeWorkout(state, c.workoutCounters());
    c.Distance = 3.1;
    c.holdResumedWorkout(state);
    c.Distance = 4.1;
    c.Distance = 0.5;
    EXPECT_NEAR(4.5, c.odometer(), 1e-9);
    EXPECT_NEAR(1.5, c.Distance.valueWithoutResumed(), 1e-9);
    // still held: the total goes back to that of the interrupted workout
    c.holdResumedWorkout(state);
    EXPECT_NEAR(3, c.odometer(), 1e-9);

    // a total that only wavers around its offset has not started again
    TestTreadmill d;
    d.resumeWorkout(state, d.workoutCounters());
    d.Distance = 3.1;
    d.holdResumedWorkout(state);
    d.Distance = 3.0;
    d.Distance = 3.2;
    EXPECT_NEAR(3.1, d.odometer(), 1e-9);
}

// A stepper sends the ascent as a total too, as the console of a treadmill the distance
TEST(WorkoutSnapshotTest, TheAscentOfTheConsoleGoesOn) {
    TestTreadmill a;
    a.elevationAcc = 40;
    const auto state = a.workoutState();
    TestTreadmill b;
    b.resumeWorkout(state, b.workoutCounters());
    b.elevationAcc = 41;
    b.holdResumedWorkout(state);
    b.elevationAcc = 43;
    EXPECT_DOUBLE_EQ(42, b.elevationGain().value());
    EXPECT_DOUBLE_EQ(2, b.elevationGain().valueWithoutResumed());
    b.elevationAcc = 1;
    EXPECT_DOUBLE_EQ(43, b.elevationGain().value());
}

// The position on the map is reckoned from the distance since the last point of the route
TEST(WorkoutSnapshotTest, TheMapDoesNotJump) {
    TestTreadmill a;
    ride(a);
    TestTreadmill b;
    b.changeGeoPosition(QGeoCoordinate(45, 7, 200), 90, 90);
    b.resumeWorkout(a.workoutState(), b.workoutCounters());
    EXPECT_NEAR(0, b.currentCordinate().distanceTo(QGeoCoordinate(45, 7, 200)), 0.01);
}

TEST(WorkoutSnapshotTest, TreadmillCaloriesModelDoesNotCountTheInterruptedWorkoutTwice) {
    TreadmillCalories calories;
    calories.resume(true, 250, 280);
    EXPECT_TRUE(calories.modelUsed());
    EXPECT_DOUBLE_EQ(280, calories.shown(250)); // the weight loss tile goes by it
    TreadmillCalories::Tick t;
    t.legacyKcal = 251;
    EXPECT_DOUBLE_EQ(1, calories.tick(t));
    EXPECT_DOUBLE_EQ(281, calories.shown(251));
}
