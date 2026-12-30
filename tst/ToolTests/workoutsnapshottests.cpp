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
    using treadmill::StepCount;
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
    distance.counter = 7.75;
    s.metrics.insert(QStringLiteral("distance"), distance);
    s.session = {line(10.5, 1), line(0, 2)};
    s.session[0].afterInterruption = true;
    return s;
}

// every field of a row with a value of its own
trainrow fullRow() {
    trainrow r;
    r.duration = QTime(0, 1, 1);
    r.started = QDateTime(QDate(2026, 12, 22), QTime(18, 0, 2));
    r.ended = QDateTime(QDate(2026, 12, 22), QTime(18, 0, 3));
    r.distance = 4.5;
    r.speed = 5.5;
    r.lower_speed = 6.5;
    r.average_speed = 7.5;
    r.upper_speed = 8.5;
    r.fanspeed = 9.5;
    r.inclination = 10.5;
    r.lower_inclination = 11.5;
    r.average_inclination = 12.5;
    r.upper_inclination = 13.5;
    r.resistance = 14;
    r.lower_resistance = 15;
    r.average_resistance = 16;
    r.upper_resistance = 17;
    r.requested_peloton_resistance = 18;
    r.lower_requested_peloton_resistance = 19;
    r.average_requested_peloton_resistance = 20;
    r.upper_requested_peloton_resistance = 21;
    r.pace_intensity = 22;
    r.peloton_rower_intensity = 52;
    r.peloton_rower_difficulty = -1;
    r.cadence = 23;
    r.lower_cadence = 24;
    r.average_cadence = 25;
    r.upper_cadence = 26;
    r.forcespeed = true;
    r.loopTimeHR = 28;
    r.zoneHR = 29;
    r.HRmin = 30;
    r.HRmax = 31;
    r.pidHrMode = treadmill_pid_hr_mode::Inclination;
    r.HRabove = 33;
    r.HRbelow = 34;
    r.maxSpeed = 35.5;
    r.minSpeed = 36.5;
    r.maxInclination = 37.5;
    r.maxResistance = 38;
    r.power = 39;
    r.rampIsFtpFraction = true;
    r.rampPowerFromOriginal = 41.5;
    r.rampPowerToOriginal = 42.5;
    r.mets = 43;
    r.waitForLap = true;
    r.rampDuration = QTime(0, 1, 45);
    r.rampElapsed = QTime(0, 1, 46);
    r.gpxElapsed = QTime(0, 1, 47);
    r.latitude = 48.5;
    r.longitude = 49.5;
    r.altitude = 50.5;
    r.azimuth = 51.5;
    trainrow::TextEvent event;
    event.timeoffset = 7;
    event.message = QStringLiteral("Быстрее");
    r.textEvents = {event};
    return r;
}

// a workout that started at the given minute
WorkoutSnapshot workoutAt(int minute, int lines) {
    WorkoutSnapshot s = snapshot();
    s.session.clear();
    for (int i = 0; i < lines; i++) {
        SessionLine l = line(10, i + 1);
        l.time = QDateTime(QDate(2026, 12, 22), QTime(18, minute, 0)).addSecs(i);
        s.session.append(l);
    }
    return s;
}

// The console of treadmill A after 3 km, 250 kcal and 4000 steps, all three reported as totals
void consoleRide(TestTreadmill &t) {
    t.Distance = 3;
    t.KCal = 250;
    t.StepCount = 4000;
}

// What Continue and then Start call on the equipment (homeform::resumeUnfinishedWorkout(), update() once a second
// while it waits, Start_inner()). The console has sent nothing but zeros so far
void continueAndStart(TestTreadmill &t, const QMap<QString, metric::State> &state) {
    t.resumeWorkout(state, t.workoutCounters());
    for (int i = 0; i < 3; i++) {
        t.Distance = 0;
        t.holdResumedWorkout(state);
    }
    t.holdResumedWorkout(state);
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

    EXPECT_DOUBLE_EQ(7.75, b.metrics.value(QStringLiteral("distance")).counter);

    ASSERT_EQ(2, b.session.size());
    EXPECT_TRUE(b.session.at(0).afterInterruption);
    EXPECT_FALSE(b.session.at(1).afterInterruption);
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

TEST(WorkoutSnapshotTest, TheTrainingProgramSurvivesTheFile) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("workout-current.dat"));
    WorkoutSnapshot a = snapshot();
    a.program.rows = {trainrow(), fullRow()};
    a.program.loadedRows = {fullRow(), trainrow()};
    a.program.loadedDeviceType = TREADMILL;
    a.program.isFitWorkout = true;
    a.program.description = QStringLiteral("Intervals");
    a.program.tags = QStringLiteral("run");
    a.program.ticks = 754;
    a.program.offset = -3;
    a.program.currentStep = 1;
    a.program.currentStepDistance = 0.75;
    a.program.stepElapsed = 42;
    a.program.powerOffset = 15;
    a.program.resistanceOffset = -2;
    a.program.shownTextEvents = {QStringLiteral("0:1"), QStringLiteral("1:0")};
    a.routeFile = QStringLiteral("/sdcard/маршрут.gpx");
    a.stravaProgramTitle = QStringLiteral("Háčky – hills");
    ASSERT_TRUE(a.save(file));
    WorkoutSnapshot b;
    ASSERT_TRUE(b.load(file));

    ASSERT_EQ(2, b.program.rows.size());
    ASSERT_EQ(2, b.program.loadedRows.size());
    EXPECT_EQ(TREADMILL, b.program.loadedDeviceType);
    EXPECT_TRUE(b.program.isFitWorkout);
    EXPECT_EQ(a.program.description, b.program.description);
    EXPECT_EQ(a.program.tags, b.program.tags);
    EXPECT_EQ(754, b.program.ticks);
    EXPECT_EQ(-3, b.program.offset);
    EXPECT_EQ(1, b.program.currentStep);
    EXPECT_DOUBLE_EQ(0.75, b.program.currentStepDistance);
    EXPECT_EQ(42, b.program.stepElapsed);
    EXPECT_EQ(15, b.program.powerOffset);
    EXPECT_EQ(-2, b.program.resistanceOffset);
    EXPECT_EQ(a.program.shownTextEvents, b.program.shownTextEvents);
    EXPECT_EQ(a.routeFile, b.routeFile);
    EXPECT_EQ(a.stravaProgramTitle, b.stravaProgramTitle);
    EXPECT_TRUE(b.program.isRoute());
    EXPECT_TRUE(std::isnan(b.program.rows.at(0).latitude));
    EXPECT_FALSE(b.program.rows.at(0).waitForLap);

    const trainrow x = fullRow(), y = b.program.rows.at(1);
    EXPECT_EQ(x.duration, y.duration);
    EXPECT_EQ(x.started, y.started);
    EXPECT_EQ(x.ended, y.ended);
    EXPECT_EQ(x.distance, y.distance);
    EXPECT_EQ(x.speed, y.speed);
    EXPECT_EQ(x.lower_speed, y.lower_speed);
    EXPECT_EQ(x.average_speed, y.average_speed);
    EXPECT_EQ(x.upper_speed, y.upper_speed);
    EXPECT_EQ(x.fanspeed, y.fanspeed);
    EXPECT_EQ(x.inclination, y.inclination);
    EXPECT_EQ(x.lower_inclination, y.lower_inclination);
    EXPECT_EQ(x.average_inclination, y.average_inclination);
    EXPECT_EQ(x.upper_inclination, y.upper_inclination);
    EXPECT_EQ(x.resistance, y.resistance);
    EXPECT_EQ(x.lower_resistance, y.lower_resistance);
    EXPECT_EQ(x.average_resistance, y.average_resistance);
    EXPECT_EQ(x.upper_resistance, y.upper_resistance);
    EXPECT_EQ(x.requested_peloton_resistance, y.requested_peloton_resistance);
    EXPECT_EQ(x.lower_requested_peloton_resistance, y.lower_requested_peloton_resistance);
    EXPECT_EQ(x.average_requested_peloton_resistance, y.average_requested_peloton_resistance);
    EXPECT_EQ(x.upper_requested_peloton_resistance, y.upper_requested_peloton_resistance);
    EXPECT_EQ(x.pace_intensity, y.pace_intensity);
    EXPECT_EQ(x.peloton_rower_intensity, y.peloton_rower_intensity);
    EXPECT_EQ(x.peloton_rower_difficulty, y.peloton_rower_difficulty);
    EXPECT_EQ(x.cadence, y.cadence);
    EXPECT_EQ(x.lower_cadence, y.lower_cadence);
    EXPECT_EQ(x.average_cadence, y.average_cadence);
    EXPECT_EQ(x.upper_cadence, y.upper_cadence);
    EXPECT_EQ(x.forcespeed, y.forcespeed);
    EXPECT_EQ(x.loopTimeHR, y.loopTimeHR);
    EXPECT_EQ(x.zoneHR, y.zoneHR);
    EXPECT_EQ(x.HRmin, y.HRmin);
    EXPECT_EQ(x.HRmax, y.HRmax);
    EXPECT_EQ(x.pidHrMode, y.pidHrMode);
    EXPECT_EQ(x.HRabove, y.HRabove);
    EXPECT_EQ(x.HRbelow, y.HRbelow);
    EXPECT_EQ(x.maxSpeed, y.maxSpeed);
    EXPECT_EQ(x.minSpeed, y.minSpeed);
    EXPECT_EQ(x.maxInclination, y.maxInclination);
    EXPECT_EQ(x.maxResistance, y.maxResistance);
    EXPECT_EQ(x.power, y.power);
    EXPECT_EQ(x.rampIsFtpFraction, y.rampIsFtpFraction);
    EXPECT_EQ(x.rampPowerFromOriginal, y.rampPowerFromOriginal);
    EXPECT_EQ(x.rampPowerToOriginal, y.rampPowerToOriginal);
    EXPECT_EQ(x.mets, y.mets);
    EXPECT_EQ(x.waitForLap, y.waitForLap);
    EXPECT_EQ(x.rampDuration, y.rampDuration);
    EXPECT_EQ(x.rampElapsed, y.rampElapsed);
    EXPECT_EQ(x.gpxElapsed, y.gpxElapsed);
    EXPECT_EQ(x.latitude, y.latitude);
    EXPECT_EQ(x.longitude, y.longitude);
    EXPECT_EQ(x.altitude, y.altitude);
    EXPECT_EQ(x.azimuth, y.azimuth);
    ASSERT_EQ(1, y.textEvents.size());
    EXPECT_EQ(x.textEvents.at(0).timeoffset, y.textEvents.at(0).timeoffset);
    EXPECT_EQ(x.textEvents.at(0).message, y.textEvents.at(0).message);
    EXPECT_EQ(x.power, b.program.loadedRows.at(0).power);
}

// The file of the version before the training program: QZ was updated in the middle of a workout
TEST(WorkoutSnapshotTest, TheFileOfTheVersionBeforeIsRead) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("workout-current.dat"));
    ASSERT_TRUE(snapshot().save(file)); // no program or title: two empty/null QDataStream fields
    QFile f(file);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    QByteArray bytes = f.readAll();
    f.close();
    ASSERT_EQ(4, bytes.at(7));

    const auto loadsAs = [&](char version, const QByteArray &data) {
        QByteArray other = data;
        other[7] = version;
        QFile out(file);
        EXPECT_TRUE(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(other);
        out.close();
        WorkoutSnapshot s;
        const bool loaded = s.load(file);
        EXPECT_EQ(loaded ? 2 : 0, s.session.size());
        EXPECT_TRUE(s.program.isEmpty());
        EXPECT_TRUE(s.stravaProgramTitle.isEmpty());
        return loaded;
    };
    EXPECT_TRUE(loadsAs(3, bytes.left(bytes.size() - 4)));
    EXPECT_TRUE(loadsAs(2, bytes.left(bytes.size() - 8)));
    EXPECT_FALSE(loadsAs(1, bytes.left(bytes.size() - 8)));
    EXPECT_FALSE(loadsAs(5, bytes));
}

TEST(WorkoutSnapshotTest, StravaTitleSurvivesWithoutTrainingRows) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("stopped.dat"));
    WorkoutSnapshot a = snapshot();
    a.stravaProgramTitle = QStringLiteral("Hills – 5×4");
    ASSERT_TRUE(a.program.isEmpty());
    ASSERT_TRUE(a.save(file));
    WorkoutSnapshot b;
    ASSERT_TRUE(b.load(file));
    EXPECT_TRUE(b.program.isEmpty());
    EXPECT_EQ(a.stravaProgramTitle, b.stravaProgramTitle);
    const auto stopped = StravaProgramTitle::stopped(b.stravaProgramTitle, b.session.first().time);
    const auto saved = StravaProgramTitle::saved(stopped.forSession(b.session.first().time),
                                                QStringLiteral("recovered.fit"), false);
    EXPECT_EQ(a.stravaProgramTitle, saved.forUpload(QStringLiteral("recovered.fit"), true));
}

TEST(StravaProgramTitleTest, DeferredSaveBelongsToStoppedSessionAndSavedFit) {
    const QDateTime first = snapshot().session.first().time;
    const QDateTime next = first.addSecs(3600);
    QString loaded = QStringLiteral("  Intervals  ");
    const auto stopped = StravaProgramTitle::stopped(loaded, first);
    loaded = QStringLiteral("New program");
    EXPECT_EQ(QStringLiteral("Intervals"), stopped.forSession(first));
    EXPECT_TRUE(stopped.forSession(next).isEmpty());
    EXPECT_TRUE(stopped.forSession(QDateTime()).isEmpty());
    const auto saved = StravaProgramTitle::saved(stopped.forSession(first), QStringLiteral("old.fit"), false);
    EXPECT_EQ(QStringLiteral("Intervals"), saved.forUpload(QStringLiteral("old.fit"), true));
    EXPECT_TRUE(saved.forUpload(QStringLiteral("other.fit"), true).isEmpty());
    EXPECT_TRUE(saved.forUpload(QStringLiteral("old.fit"), false).isEmpty());
    EXPECT_TRUE(saved.forUpload(QString(), true).isEmpty());
    EXPECT_EQ(QStringLiteral("New program"), loaded);
}

TEST(StravaProgramTitleTest, PelotonDefaultOffHistoricalAndUnnamedKeepLegacyTitle) {
    const QString file = QStringLiteral("ride.fit");
    const auto peloton = StravaProgramTitle::saved(QStringLiteral("Intervals"), file, true);
    const auto empty = StravaProgramTitle::saved(QStringLiteral("   "), file, false);
    const auto named = StravaProgramTitle::saved(QStringLiteral("Intervals"), file, false);
    const QString suffix = QStringLiteral(" #QZ");
    const QString base = QStringLiteral(" Run");
    EXPECT_TRUE(peloton.forUpload(file, true).isEmpty());
    EXPECT_TRUE(empty.forUpload(file, true).isEmpty());
    EXPECT_EQ(base + suffix, StravaProgramTitle::format(base, named.forUpload(file, false), suffix));
    EXPECT_EQ(base + suffix, StravaProgramTitle::format(base, named.forUpload(QStringLiteral("historical.fit"), true), suffix));
    EXPECT_EQ(QStringLiteral(" Run - Intervals #QZ"), StravaProgramTitle::format(base, named.forUpload(file, true), suffix));
    EXPECT_EQ(QStringLiteral(" 2026 Run - Intervals custom"), StravaProgramTitle::format(QStringLiteral(" 2026 Run"), named.forUpload(file, true), QStringLiteral(" custom")));
}

// The workout is worth more than its program
TEST(WorkoutSnapshotTest, AProgramWithoutItsPlaceIsLeftOut) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("workout-current.dat"));
    WorkoutSnapshot a = snapshot();
    a.program.rows = {trainrow()};
    a.program.currentStep = 1;
    ASSERT_TRUE(a.save(file));
    WorkoutSnapshot b;
    ASSERT_TRUE(b.load(file));
    EXPECT_EQ(2, b.session.size());
    EXPECT_TRUE(b.program.isEmpty());
}

TEST(WorkoutSnapshotTest, FileCutShortAnywhereIsRefused) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("whole.dat"));
    WorkoutSnapshot withProgram = snapshot();
    withProgram.program.rows = {trainrow()};
    withProgram.stravaProgramTitle = QStringLiteral("Intervals");
    ASSERT_TRUE(withProgram.save(file));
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

// Start is pressed before the first packet of the console, which kept its totals: 3.1 km, not 6.1
TEST(WorkoutSnapshotTest, TheFirstConsoleTotalAfterStartIsNotAddedWhenKept) {
    TestTreadmill a;
    consoleRide(a);
    TestTreadmill b;
    continueAndStart(b, a.workoutState());
    b.Distance = 0; // a console may send zeros once more
    b.Distance = 3.1;
    b.KCal = 256;
    b.StepCount = 4100;
    EXPECT_NEAR(3, b.odometer(), 1e-9);
    EXPECT_NEAR(250, b.KCal.value(), 1e-9);
    EXPECT_NEAR(4000, b.StepCount.value(), 1e-9);
    EXPECT_NEAR(0, b.Distance.valueWithoutResumed(), 1e-9);

    b.Distance = 3.3;
    b.KCal = 270;
    b.StepCount = 4350;
    EXPECT_NEAR(3.2, b.odometer(), 1e-9);
    EXPECT_NEAR(264, b.KCal.value(), 1e-9);
    EXPECT_NEAR(4250, b.StepCount.value(), 1e-9);

    // the belt starts, and only now the console begins again from zero
    b.Distance = 0;
    b.Distance = 0.1;
    EXPECT_NEAR(3.3, b.odometer(), 1e-9);
}

// The same, but the console started its totals again: all it counts is new
TEST(WorkoutSnapshotTest, TheFirstConsoleTotalAfterStartIsAddedWhenReset) {
    TestTreadmill a;
    consoleRide(a);
    TestTreadmill b;
    continueAndStart(b, a.workoutState());
    b.Distance = 0.02;
    b.KCal = 2;
    b.StepCount = 30;
    EXPECT_NEAR(3.02, b.odometer(), 1e-9);
    EXPECT_NEAR(252, b.KCal.value(), 1e-9);
    EXPECT_NEAR(4030, b.StepCount.value(), 1e-9);
    b.Distance = 0.2;
    b.KCal = 14;
    b.StepCount = 250;
    EXPECT_NEAR(3.2, b.odometer(), 1e-9);
    EXPECT_NEAR(264, b.KCal.value(), 1e-9);
    EXPECT_NEAR(4250, b.StepCount.value(), 1e-9);
}

// One packet with zero, or with a wrong small total, from a console that kept its totals: 3.1, 0, 3.2
TEST(WorkoutSnapshotTest, ASingleWrongTotalIsNotARestart) {
    TestTreadmill a;
    consoleRide(a);
    for (const double wrong : {0.0, 0.003}) {
        TestTreadmill b;
        continueAndStart(b, a.workoutState());
        b.Distance = 3.1;
        b.KCal = 256;
        b.StepCount = 4100;
        b.Distance = wrong;
        b.KCal = wrong;
        b.StepCount = wrong;
        // nothing is lost meanwhile
        EXPECT_NEAR(3 + wrong, b.odometer(), 1e-9);
        EXPECT_NEAR(250 + wrong, b.KCal.value(), 1e-9);
        b.Distance = 3.2;
        b.KCal = 263;
        b.StepCount = 4230;
        EXPECT_NEAR(3.1, b.odometer(), 1e-9) << wrong;
        EXPECT_NEAR(0.1, b.Distance.valueWithoutResumed(), 1e-9) << wrong;
        EXPECT_NEAR(257, b.KCal.value(), 1e-9) << wrong;
        EXPECT_NEAR(4130, b.StepCount.value(), 1e-9) << wrong;
        // again: zeros in a row, and the same total after them
        b.Distance = 0;
        b.Distance = 0;
        b.Distance = 3.2;
        EXPECT_NEAR(3.1, b.odometer(), 1e-9) << wrong;
        b.Distance = 3.5;
        EXPECT_NEAR(3.4, b.odometer(), 1e-9) << wrong;
        // a real restart is still seen after that
        b.Distance = 0;
        b.Distance = 0.1;
        b.Distance = 0.2;
        EXPECT_NEAR(3.6, b.odometer(), 1e-9) << wrong;
    }
}

// 3.1, 0, 0.1: the console has started again, and may go past its old total later, also after a gap
TEST(WorkoutSnapshotTest, ARestartAfterTheFirstTotalIsCounted) {
    TestTreadmill a;
    consoleRide(a);
    TestTreadmill b;
    continueAndStart(b, a.workoutState());
    b.Distance = 3.1;
    b.KCal = 256;
    b.StepCount = 4100;
    b.Distance = 0;
    b.KCal = 0;
    b.StepCount = 0;
    EXPECT_NEAR(3, b.odometer(), 1e-9);
    b.Distance = 0.1;
    b.KCal = 7;
    b.StepCount = 130;
    EXPECT_NEAR(3.1, b.odometer(), 1e-9);
    EXPECT_NEAR(257, b.KCal.value(), 1e-9);
    EXPECT_NEAR(4130, b.StepCount.value(), 1e-9);
    b.Distance = 0.2;
    EXPECT_NEAR(3.2, b.odometer(), 1e-9);
    b.Distance = 3.2; // no packets for a while
    EXPECT_NEAR(6.2, b.odometer(), 1e-9);
}

// The zero comes while the continued workout still waits for Start, the total after it
TEST(WorkoutSnapshotTest, ASingleZeroBeforeStartIsNotARestart) {
    metric::State s;
    s.value = 3;
    s.lapValue = 1;
    s.counter = 3;
    for (const double next : {3.2, 0.1}) {
        metric b;
        b.resume(s, metric::RESUME_COUNTER, 0);
        for (const double before : {3.1, 0.0}) {
            b = before;
            b.holdResumed(s, metric::RESUME_COUNTER);
            EXPECT_NEAR(3, b.value(), 1e-9);
        }
        b = next; // Start
        EXPECT_NEAR(3.1, b.value(), 1e-9) << next;
        EXPECT_NEAR(1.1, b.lapValue(), 1e-9) << next;
    }
}

// Wrong totals before Start, where the totals are held once a second: "hold" is holdResumed(), "add" is what the
// driver adds between the packets
TEST(WorkoutSnapshotTest, WrongTotalsBeforeStartAreNotARestart) {
    metric::State s;
    s.value = 3;
    s.lapValue = 1;
    s.counter = 3;
    const auto hold = [&s](metric &b) { b.holdResumed(s, metric::RESUME_COUNTER); };

    // the zero comes twice, and the driver has added to the first one
    metric a;
    a.resume(s, metric::RESUME_COUNTER, 0);
    a = 3.1;
    hold(a);
    a = 0;
    hold(a);
    a += 0.005;
    hold(a);
    a = 0;
    hold(a);
    a = 3.2; // Start
    EXPECT_NEAR(3.1, a.value(), 1e-9);
    EXPECT_NEAR(1.1, a.lapValue(), 1e-9);

    // a small wrong total, then a zero, before Start or after it
    for (const bool started : {false, true}) {
        metric b;
        b.resume(s, metric::RESUME_COUNTER, 0);
        b = 3.1;
        hold(b);
        b = 0.003;
        hold(b);
        b = 0;
        if (!started) {
            hold(b);
        }
        b = 3.2;
        EXPECT_NEAR(3.1, b.value(), 1e-9) << started;
    }

    // a real restart, with a zero between its totals
    metric c;
    c.resume(s, metric::RESUME_COUNTER, 0);
    for (const double before : {3.1, 0.0, 0.1, 0.0}) {
        c = before;
        hold(c);
    }
    c = 0.1; // Start
    c = 0.2;
    EXPECT_NEAR(3.2, c.value(), 1e-9);

    // the total and a zero came before Continue already
    metric d;
    d = 3.1;
    d = 0;
    d.resume(s, metric::RESUME_COUNTER, 0);
    d += 0.005;
    hold(d);
    d = 0;
    hold(d);
    d = 3.2; // Start: the first total since Continue is the new zero point
    EXPECT_NEAR(3, d.value(), 1e-9);
    d = 3.3;
    EXPECT_NEAR(3.1, d.value(), 1e-9);
}

// What the driver adds between the packets, and a lap taken between the zero and the next total
TEST(WorkoutSnapshotTest, ASingleZeroKeepsTheLapAndWhatTheDriverAdded) {
    metric::State s;
    s.value = 3;
    s.lapValue = 1;
    s.counter = 3;
    for (const bool lap : {false, true}) {
        metric b;
        b.resume(s, metric::RESUME_COUNTER, 0);
        b = 3.1;
        b += 0.02;
        b = 0;
        if (lap) {
            b.setLap(true);
        }
        b += 0.005;
        b = 3.11; // below the counter of the driver
        EXPECT_NEAR(3.01, b.value(), 1e-9);
        b = 3.22;
        EXPECT_NEAR(3.12, b.value(), 1e-9);
        EXPECT_NEAR(lap ? 0.1 : 1.12, b.lapValue(), 1e-9);
    }
}

// The console was reset during the interrupted workout: its counter was below the total QZ showed
TEST(WorkoutSnapshotTest, TheConsoleCounterDecidesNotTheTotalShown) {
    TestTreadmill a;
    consoleRide(a);
    TestTreadmill b;
    continueAndStart(b, a.workoutState());
    b.Distance = 0.5; // 3.5 km shown, 0.5 on the console
    // cut off again, and once more before the console sent anything
    TestTreadmill c;
    continueAndStart(c, b.workoutState());
    TestTreadmill d;
    continueAndStart(d, c.workoutState());
    d.Distance = 0.6;
    EXPECT_NEAR(3.5, d.odometer(), 1e-9);
    d.Distance = 0.8;
    EXPECT_NEAR(3.7, d.odometer(), 1e-9);
}

// QZ adds up the distance by itself until the console sends its total
TEST(WorkoutSnapshotTest, WhatWasAddedBeforeTheFirstTotalStays) {
    TestTreadmill a;
    consoleRide(a);
    TestTreadmill b;
    continueAndStart(b, a.workoutState());
    b.Distance += 0.05;
    b.Distance = 3.1;
    EXPECT_NEAR(3.05, b.odometer(), 1e-9);
    b.Distance = 3.2;
    EXPECT_NEAR(3.15, b.odometer(), 1e-9);
}

// Another machine: its counter has nothing to do with the one of the interrupted workout
TEST(WorkoutSnapshotTest, TheCounterOfAnotherConsoleIsNotCompared) {
    TestTreadmill a;
    consoleRide(a);
    WorkoutSnapshot s = snapshot();
    s.metrics = a.workoutState();
    EXPECT_DOUBLE_EQ(3, s.metricsFor(s.deviceName).value(QStringLiteral("distance")).counter);
    TestTreadmill b;
    continueAndStart(b, s.metricsFor(QStringLiteral("another")));
    b.Distance = 1.5; // from earlier today
    EXPECT_NEAR(3, b.odometer(), 1e-9);
    b.Distance = 1.7;
    EXPECT_NEAR(3.2, b.odometer(), 1e-9);
}

// The driver took the calories of the console once and added its own estimate since: ahead of the console now
TEST(WorkoutSnapshotTest, AKeptTotalMayBeBelowTheCounterOfTheDriver) {
    TestTreadmill a;
    a.KCal = 230;
    a.KCal += 40;
    TestTreadmill b;
    continueAndStart(b, a.workoutState());
    b.KCal = 250;
    EXPECT_NEAR(270, b.KCal.value(), 1e-9);
    b.KCal += 5;
    EXPECT_NEAR(275, b.KCal.value(), 1e-9);
}

// Answered while running already, and the console sent its total only after the first seconds
TEST(WorkoutSnapshotTest, AWorkoutUnderWayIsJoinedWithoutTheTotalTheConsoleKept) {
    TestTreadmill a;
    consoleRide(a);

    TestTreadmill b;
    b.Speed = 10;
    const auto baseline = b.workoutCounters();
    b.Distance = 3.1;
    b.Distance = 3.4;
    b.resumeWorkout(a.workoutState(), baseline);
    EXPECT_NEAR(3.3, b.odometer(), 1e-9);

    // the console began from zero
    TestTreadmill c;
    c.Speed = 10;
    const auto zero = c.workoutCounters();
    c.Distance = 0.01;
    c.Distance = 0.3;
    c.resumeWorkout(a.workoutState(), zero);
    EXPECT_NEAR(3.3, c.odometer(), 1e-9);

    // it kept its total at first, and began from zero when the belt started
    TestTreadmill d;
    d.Distance = 3.1;
    const auto kept = d.workoutCounters();
    d.Distance = 0.3;
    d.resumeWorkout(a.workoutState(), kept);
    EXPECT_NEAR(3.3, d.odometer(), 1e-9);
    d.Distance = 0.4;
    EXPECT_NEAR(3.4, d.odometer(), 1e-9);

    // the same, answered later: already more than half of the total it kept
    TestTreadmill e;
    e.Distance = 3.1;
    const auto later = e.workoutCounters();
    e.Distance = 0; // the zero comes first
    e.Distance = 0.1;
    e.Distance = 2;
    e.resumeWorkout(a.workoutState(), later);
    EXPECT_NEAR(5, e.odometer(), 1e-9);

    // it kept the total while idle, began from zero at Start, and went past that total before the answer
    TestTreadmill f;
    f.Distance = 3.1;
    f.Distance = 0;
    const auto started = f.workoutCounters();
    f.Distance = 0.1;
    f.Distance = 2;
    f.Distance = 3.5;
    f.resumeWorkout(a.workoutState(), started);
    EXPECT_NEAR(6.5, f.odometer(), 1e-9);

    // only a zero in between at the moment of the answer: the console has not started again
    TestTreadmill g;
    g.Distance = 3.1;
    const auto between = g.workoutCounters();
    g.Distance = 0;
    g.resumeWorkout(a.workoutState(), between);
    EXPECT_NEAR(3, g.odometer(), 1e-9);
    g.Distance = 3.1;
    EXPECT_NEAR(3, g.odometer(), 1e-9);
    g.Distance = 3.2;
    EXPECT_NEAR(3.1, g.odometer(), 1e-9);

    // the same, and the driver has added to the zero before the answer
    for (const double next : {3.1, 0.003}) {
        TestTreadmill h;
        h.Distance = 3.1;
        const auto idle = h.workoutCounters();
        h.Distance = 0;
        h.Distance += 0.002;
        h.resumeWorkout(a.workoutState(), idle);
        EXPECT_NEAR(3.002, h.odometer(), 1e-9);
        h.Distance = next;
        EXPECT_NEAR(next > 1 ? 3.002 : 3.003, h.odometer(), 1e-9);
    }

    // a single wrong packet is not a new start
    TestTreadmill i;
    i.Distance = 3.1;
    const auto wrong = i.workoutCounters();
    i.Distance = 0.5;
    i.Distance = 3.2;
    i.Distance = 3.4;
    i.resumeWorkout(a.workoutState(), wrong);
    EXPECT_NEAR(3.3, i.odometer(), 1e-9);
}

// QZ was closed after the continued workout was written and before the file of the interrupted one was removed
TEST(WorkoutSnapshotTest, TheSameWorkoutInBothFilesIsOfferedOnce) {
    QTemporaryDir dir;
    const QString current = dir.filePath(QStringLiteral("workout-current.dat"));
    const QString unfinished = dir.filePath(QStringLiteral("workout-unfinished.dat"));
    ASSERT_TRUE(workoutAt(10, 100).save(unfinished));
    ASSERT_TRUE(workoutAt(10, 160).save(current));

    int saved = 0;
    const auto toHistory = [&saved](const WorkoutSnapshot &) {
        saved++;
        return true;
    };
    WorkoutSnapshot s = WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory);
    EXPECT_EQ(160, s.session.size());
    EXPECT_EQ(0, saved);
    EXPECT_FALSE(QFile::exists(current));
    EXPECT_TRUE(QFile::exists(unfinished));

    // no answer, the next start: the same question, still nothing in the history
    s = WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory);
    EXPECT_EQ(160, s.session.size());
    EXPECT_EQ(0, saved);

    // continued and not a line recorded yet: the two files are equal
    ASSERT_TRUE(QFile::copy(unfinished, current));
    s = WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory);
    EXPECT_EQ(160, s.session.size());
    EXPECT_EQ(0, saved);
}

// The question was left without an answer, and another workout was cut off
TEST(WorkoutSnapshotTest, TwoInterruptedWorkoutsAreBothKept) {
    QTemporaryDir dir;
    const QString current = dir.filePath(QStringLiteral("workout-current.dat"));
    const QString unfinished = dir.filePath(QStringLiteral("workout-unfinished.dat"));
    ASSERT_TRUE(workoutAt(10, 100).save(unfinished));
    ASSERT_TRUE(workoutAt(40, 70).save(current));

    QList<int> saved;
    bool room = false; // the disk is full
    const auto toHistory = [&](const WorkoutSnapshot &w) {
        if (room) {
            saved.append(w.session.size());
        }
        return room;
    };
    WorkoutSnapshot s = WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory);
    EXPECT_EQ(100, s.session.size());
    EXPECT_TRUE(QFile::exists(current));

    room = true;
    s = WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory);
    EXPECT_EQ(70, s.session.size());
    EXPECT_EQ(QList<int>{100}, saved);
    EXPECT_FALSE(QFile::exists(current));
    s = WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory);
    EXPECT_EQ(70, s.session.size());
    EXPECT_EQ(1, saved.size());
}

TEST(WorkoutSnapshotTest, OnlyWholeFilesAreOffered) {
    QTemporaryDir dir;
    const QString current = dir.filePath(QStringLiteral("workout-current.dat"));
    const QString unfinished = dir.filePath(QStringLiteral("workout-unfinished.dat"));
    const auto toHistory = [](const WorkoutSnapshot &) {
        ADD_FAILURE();
        return true;
    };
    EXPECT_TRUE(WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory).isEmpty());

    QFile broken(current);
    ASSERT_TRUE(broken.open(QIODevice::WriteOnly));
    broken.write("QZWS");
    broken.close();
    ASSERT_TRUE(workoutAt(10, 100).save(unfinished));
    EXPECT_EQ(100, WorkoutSnapshot::takeInterrupted(current, unfinished, toHistory).session.size());
    EXPECT_FALSE(QFile::exists(current));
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
