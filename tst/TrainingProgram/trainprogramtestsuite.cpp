#include "trainprogramtestsuite.h"
#include "devices/bike.h"
#include "trainprogram.h"
#include <QTemporaryDir>

namespace {
trainrow timedRow(int seconds) {
    trainrow row;
    row.duration = QTime(0, 0, 0, 0).addSecs(seconds);
    return row;
}

trainrow lapButtonRow() {
    trainrow row;
    row.waitForLap = true;
    return row;
}

trainrow heartRateAboveRow(int bpm) {
    trainrow row;
    row.HRabove = bpm;
    return row;
}
} // namespace

void TrainProgramTestSuite::test_lapButtonBarrierBlocksSkippedZeroDurationRow() {
    const QList<trainrow> rows = {timedRow(120), lapButtonRow(), timedRow(30)};

    EXPECT_EQ(trainprogram::firstBlockingLapButtonRow(rows, 0, 2), 1)
        << "A zero-duration lap-button row must block the transition to the later timed row.";
}

void TrainProgramTestSuite::test_lapButtonBarrierFindsRowBeforeWorkoutEnd() {
    const QList<trainrow> rows = {timedRow(120), lapButtonRow()};

    EXPECT_EQ(trainprogram::firstBlockingLapButtonRow(rows, 0, rows.length()), 1)
        << "A lap-button row must block the workout from ending just because its duration is zero.";
}

void TrainProgramTestSuite::test_lapButtonBarrierIgnoresRowsOutsideCandidateRange() {
    const QList<trainrow> rows = {timedRow(120), timedRow(30), lapButtonRow()};

    EXPECT_EQ(trainprogram::firstBlockingLapButtonRow(rows, 0, 1), -1)
        << "Only lap-button rows crossed by the candidate transition should block it.";
}

void TrainProgramTestSuite::test_heartRateThresholdBarrierBlocksSkippedZeroDurationRow() {
    const QList<trainrow> rows = {timedRow(120), heartRateAboveRow(155), timedRow(30)};

    EXPECT_EQ(trainprogram::firstBlockingTransitionRow(rows, 0, 2), 1)
        << "A zero-duration heart-rate threshold row must block the transition to the later timed row.";
}

void TrainProgramTestSuite::test_gpxInclinationFilterIsDisabledAtZero() {
    EXPECT_TRUE(trainprogram::shouldSendGpxInclination(1.0, 1.0, 0.0));
}

void TrainProgramTestSuite::test_gpxInclinationFilterSuppressesSmallChanges() {
    EXPECT_FALSE(trainprogram::shouldSendGpxInclination(1.0, 1.49, 0.5));
}

void TrainProgramTestSuite::test_gpxInclinationFilterAllowsThresholdChanges() {
    EXPECT_TRUE(trainprogram::shouldSendGpxInclination(1.0, 1.5, 0.5));
}

void TrainProgramTestSuite::test_pidHrModeRoundTripsKnownValues() {
    EXPECT_EQ(trainprogram::pidHrModeFromString(QStringLiteral("default")), treadmill_pid_hr_mode::Default);
    EXPECT_EQ(trainprogram::pidHrModeFromString(QStringLiteral("speed")), treadmill_pid_hr_mode::Speed);
    EXPECT_EQ(trainprogram::pidHrModeFromString(QStringLiteral("inclination")), treadmill_pid_hr_mode::Inclination);
    EXPECT_EQ(trainprogram::pidHrModeToString(treadmill_pid_hr_mode::Inclination), QStringLiteral("inclination"));
}

void TrainProgramTestSuite::test_pidHrModeWorkoutOverrideTakesPrecedence() {
    trainrow row;
    row.pidHrMode = treadmill_pid_hr_mode::Inclination;

    EXPECT_EQ(trainprogram::effectivePidHrMode(row, treadmill_pid_hr_mode::Speed),
              treadmill_pid_hr_mode::Inclination);

    row.pidHrMode = treadmill_pid_hr_mode::Default;
    EXPECT_EQ(trainprogram::effectivePidHrMode(row, treadmill_pid_hr_mode::Inclination),
              treadmill_pid_hr_mode::Inclination);
}

void TrainProgramTestSuite::test_pidHrModeAndMaxInclinationRoundTripThroughXml() {
    QTemporaryDir temporaryDir;
    ASSERT_TRUE(temporaryDir.isValid());

    trainrow row;
    row.duration = QTime(0, 0, 10);
    row.pidHrMode = treadmill_pid_hr_mode::Inclination;
    row.maxInclination = 12.5;

    const QString filename = temporaryDir.filePath(QStringLiteral("pid-incline.xml"));
    ASSERT_TRUE(trainprogram::saveXML(filename, {row}, TREADMILL));

    const QList<trainrow> loaded = trainprogram::loadXML(filename, TREADMILL);
    ASSERT_EQ(loaded.size(), 1);
    EXPECT_EQ(loaded.first().pidHrMode, treadmill_pid_hr_mode::Inclination);
    EXPECT_DOUBLE_EQ(loaded.first().maxInclination, 12.5);
}

void TrainProgramTestSuite::test_ziproShredHighInclineXmlValuesArePreserved() {
    QTemporaryDir temporaryDir;
    ASSERT_TRUE(temporaryDir.isValid());
    QList<trainrow> rows;
    for (double incline : {5.0, 15.0, 22.0, 25.0, 40.0}) {
        trainrow row;
        row.duration = QTime(0, 0, 30);
        row.speed = 3.0;
        row.inclination = incline;
        row.zoneHR = 0;
        row.forcespeed = true;
        rows.append(row);
    }
    const QString filename = temporaryDir.filePath(QStringLiteral("zipro-shred-high-incline.xml"));
    ASSERT_TRUE(trainprogram::saveXML(filename, rows, TREADMILL));
    const QList<trainrow> loaded = trainprogram::loadXML(filename, TREADMILL);
    ASSERT_EQ(loaded.size(), rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        EXPECT_DOUBLE_EQ(loaded.at(i).inclination, rows.at(i).inclination);
        EXPECT_DOUBLE_EQ(loaded.at(i).speed, 3.0);
        EXPECT_TRUE(loaded.at(i).forcespeed);
        EXPECT_EQ(loaded.at(i).zoneHR, 0);
    }
}


void TrainProgramTestSuite::test_seekWithinTimeOnlyWorkout() {
    trainprogram program({timedRow(60), timedRow(120), timedRow(30)}, nullptr);
    program.restart();
    EXPECT_TRUE(program.seekToElapsedSeconds(75));
    EXPECT_EQ(program.currentRowIndex(), 1);
    EXPECT_EQ(program.offsetElapsedTime(), 75);

    EXPECT_TRUE(program.seekToElapsedSeconds(60));
    EXPECT_EQ(program.currentRowIndex(), 1);
    EXPECT_EQ(program.offsetElapsedTime(), 60);

    EXPECT_FALSE(program.seekToElapsedSeconds(210));
    EXPECT_EQ(program.currentRowIndex(), 1);
    EXPECT_EQ(program.offsetElapsedTime(), 60);
}

void TrainProgramTestSuite::test_seekRejectsBlockingAndDistanceRows() {
    trainprogram blocked({timedRow(60), lapButtonRow(), timedRow(30)}, nullptr);
    blocked.restart();
    EXPECT_FALSE(blocked.seekToElapsedSeconds(65));
    EXPECT_EQ(blocked.currentRowIndex(), 0);

    trainrow distance = timedRow(60);
    distance.distance = 0.3;
    trainprogram byDistance({timedRow(60), distance}, nullptr);
    byDistance.restart();
    EXPECT_FALSE(byDistance.seekToElapsedSeconds(65));
    EXPECT_EQ(byDistance.currentRowIndex(), 0);
}

void TrainProgramTestSuite::test_liveSeekRequiresSupportedRunningTargetWorkout() {
    trainrow target = timedRow(60);
    target.speed = 3;
    trainprogram timed({target, target}, nullptr);
    EXPECT_FALSE(timed.canSeekElapsedSeconds());
    timed.restart();
    EXPECT_TRUE(timed.canSeekElapsedSeconds());
    EXPECT_TRUE(timed.seekToElapsedSeconds(30));
    EXPECT_FALSE(timed.seekToElapsedSeconds(120));

    trainprogram noTarget({timedRow(60)}, nullptr);
    noTarget.restart();
    EXPECT_FALSE(noTarget.canSeekElapsedSeconds());
    trainrow distance = target;
    distance.distance = 1;
    trainprogram distanceProgram({target, distance}, nullptr);
    distanceProgram.restart();
    EXPECT_FALSE(distanceProgram.canSeekElapsedSeconds());
    trainprogram blocked({target, lapButtonRow()}, nullptr);
    blocked.restart();
    EXPECT_FALSE(blocked.canSeekElapsedSeconds());

namespace {
class MapTestBike : public bike {};

trainrow routeRow(double latitude, double longitude) {
    trainrow row = timedRow(60);
    row.latitude = latitude;
    row.longitude = longitude;
    row.altitude = 45;
    row.azimuth = 90;
    row.distance = 0.5;
    return row;
}
} // namespace

void TrainProgramTestSuite::test_MapStartIsKnownBeforeTheEquipmentMoves() {
    MapTestBike device;
    trainprogram program({routeRow(51.25, -0.5), routeRow(51.26, -0.51)}, nullptr);
    EXPECT_FALSE(device.mapCoordinate().isValid());

    program.sendMapStart(&device);

    EXPECT_DOUBLE_EQ(device.mapCoordinate().latitude(), 51.25);
    EXPECT_DOUBLE_EQ(device.mapCoordinate().longitude(), -0.5);
    EXPECT_DOUBLE_EQ(device.mapCoordinate().altitude(), 45);
    EXPECT_DOUBLE_EQ(device.mapAzimuth(), 90);
    EXPECT_NEAR(device.mapAverageAzimuthNext300m(), 90, 1e-6);
    EXPECT_FALSE(device.currentCordinate().isValid())
        << "The video, the FIT file, MQTT and OSC must not see a position before the equipment moves.";
}

void TrainProgramTestSuite::test_MapStartGivesWayToTheTrainingProgram() {
    MapTestBike device;
    trainprogram program({routeRow(51.25, -0.5)}, nullptr);
    program.sendMapStart(&device);

    device.changeGeoPosition(QGeoCoordinate(51.3, -0.6, 50), 180, 170);

    EXPECT_NEAR(device.mapCoordinate().latitude(), 51.3, 1e-6);
    EXPECT_NEAR(device.mapCoordinate().longitude(), -0.6, 1e-6);
    EXPECT_DOUBLE_EQ(device.mapAzimuth(), 180);
    EXPECT_DOUBLE_EQ(device.mapAverageAzimuthNext300m(), 170);
}

void TrainProgramTestSuite::test_MapStartOfTheNextRouteReplacesTheOldPosition() {
    MapTestBike device;
    device.changeGeoPosition(QGeoCoordinate(51.3, -0.6, 50), 180, 170);
    trainprogram program({routeRow(46.5, 10.4)}, nullptr);

    program.sendMapStart(&device);

    EXPECT_DOUBLE_EQ(device.mapCoordinate().latitude(), 46.5);
    EXPECT_NEAR(device.currentCordinate().latitude(), 51.3, 1e-6);
}

void TrainProgramTestSuite::test_WorkoutWithoutCoordinatesHasNoMapStart() {
    MapTestBike device;
    trainprogram route({routeRow(51.25, -0.5)}, nullptr);
    route.sendMapStart(&device);

    trainprogram workout({timedRow(60)}, nullptr);
    workout.sendMapStart(&device);
    EXPECT_FALSE(device.mapCoordinate().isValid());

    route.sendMapStart(&device);
    trainprogram empty(QList<trainrow>(), nullptr);
    empty.sendMapStart(&device);
    EXPECT_FALSE(device.mapCoordinate().isValid());

    empty.sendMapStart(nullptr); // no equipment: nothing to do, no crash
}
