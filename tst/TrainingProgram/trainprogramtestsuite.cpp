#include "trainprogramtestsuite.h"
#include "devices/bike.h"
#include "trainprogram.h"
#include <QTemporaryDir>
#include <QXmlStreamReader>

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

void TrainProgramTestSuite::test_xmlWorkoutMapRoute() {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    trainrow first = timedRow(300);
    first.latitude = 28.4009794;
    first.longitude = -16.3240967;
    first.resistance = 2;
    trainrow second = timedRow(120);
    second.latitude = 28.4010266;
    second.longitude = -16.3247887;
    second.resistance = 6;
    const trainrow noPosition = timedRow(60);
    QList<trainrow> rows{first, noPosition, second};
    const QString file = directory.filePath(QStringLiteral("route.xml"));
    ASSERT_TRUE(trainprogram::saveXML(file, rows, ROWING));
    const auto loaded = trainprogram::loadXML(file, ROWING);
    ASSERT_EQ(loaded.size(), 3);
    const QByteArray route = trainprogram::routeGpx(loaded);
    ASSERT_FALSE(route.isEmpty());
    QXmlStreamReader reader(route);
    int count = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QStringLiteral("trkpt")) {
            EXPECT_NEAR(reader.attributes().value(QStringLiteral("lat")).toDouble(),
                        count == 0 ? first.latitude : second.latitude, 1e-8);
            EXPECT_NEAR(reader.attributes().value(QStringLiteral("lon")).toDouble(),
                        count == 0 ? first.longitude : second.longitude, 1e-8);
            ++count;
        }
    }
    EXPECT_FALSE(reader.hasError());
    EXPECT_EQ(count, 2);
    EXPECT_EQ(loaded.at(0).resistance, 2);
    EXPECT_EQ(loaded.at(2).resistance, 6);
    EXPECT_EQ(loaded.at(0).duration, first.duration);
    EXPECT_EQ(loaded.at(2).duration, second.duration);
    EXPECT_TRUE(trainprogram::routeGpx({noPosition, first}).isEmpty());
    EXPECT_TRUE(trainprogram::routeGpx({noPosition}).isEmpty());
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
