#include "qfittestsuite.h"
#include "../../src/qfit.h"
#include "../../src/fithistorygrade.h"
#include "../../src/fit-sdk/fit_encode.hpp"
#include "../../src/fit-sdk/fit_file_id_mesg.hpp"
#include "../../src/fitdatabaseprocessor.h"
#include <QDateTime>
#include <QFile>
#include <QDir>
#include <QDebug>
#include <QEventLoop>
#include <QTimer>
#include <QSettings>
#include <QSqlQuery>
#include <QSqlDatabase>
#include "../../src/qzsettings.h"
#include "../../src/fit-sdk/fit_decode.hpp"
#include "../../src/fit-sdk/fit_record_mesg.hpp"
#include "../../src/fit-sdk/fit_session_mesg.hpp"
#include "../../src/fit-sdk/fit_lap_mesg.hpp"
#include "../../src/fit-sdk/fit_user_profile_mesg.hpp"
#include <fstream>
#include <vector>

QFitTestSuite::QFitTestSuite() : tempDir(nullptr) {
}

QFitTestSuite::~QFitTestSuite() {
    if (tempDir) {
        delete tempDir;
        tempDir = nullptr;
    }
}

void QFitTestSuite::SetUp() {
    tempDir = new QTemporaryDir();
    ASSERT_TRUE(tempDir->isValid()) << "Failed to create temporary directory";
}

void QFitTestSuite::TearDown() {
    if (tempDir) {
        delete tempDir;
        tempDir = nullptr;
    }
}

QList<SessionLine> QFitTestSuite::createTestSession() {
    QList<SessionLine> session;
    QDateTime startTime = QDateTime::currentDateTime();

    // Create a simple 10-minute workout session
    for (int i = 0; i < 600; i += 5) {  // 5 second intervals for 10 minutes
        SessionLine line;
        line.time = startTime.addSecs(i);
        line.elapsedTime = i;
        line.distance = i * 0.05;  // 3 km/h = 0.05 km per 5 seconds
        line.speed = 3.0;  // 3 km/h
        line.cadence = 60;
        line.heart = 120 + (i % 30);  // Varying HR between 120-150
        line.calories = i / 10;
        line.watt = 100;

        session.append(line);
    }

    return session;
}

QString QFitTestSuite::createNewFormatFitFile() {
    QString filename = tempDir->filePath("test_new_format.fit");
    QList<SessionLine> session = createTestSession();

    // Create a FIT file with developer fields
    qfit::save(filename, session, BIKE, QFIT_PROCESS_NONE, FIT_SPORT_CYCLING,
               "Test Workout Title",
               "Test Device",
               "PELOTON",
               "test_workout_id_123",
               "https://peloton.com/workout/123",
               "/path/to/training.zwo");

    return filename;
}

bool QFitTestSuite::verifyDeveloperFields(const QString& workoutName, const QString& workoutSource,
                                          const QString& pelotonWorkoutId, const QString& pelotonUrl,
                                          const QString& trainingProgramFile) {
    bool allCorrect = true;

    if (workoutName != "Test Workout Title") {
        qDebug() << "Workout name mismatch. Expected: 'Test Workout Title', Got:" << workoutName;
        allCorrect = false;
    }

    if (workoutSource != "PELOTON") {
        qDebug() << "Workout source mismatch. Expected: 'PELOTON', Got:" << workoutSource;
        allCorrect = false;
    }

    if (pelotonWorkoutId != "test_workout_id_123") {
        qDebug() << "Peloton workout ID mismatch. Expected: 'test_workout_id_123', Got:" << pelotonWorkoutId;
        allCorrect = false;
    }

    if (pelotonUrl != "https://peloton.com/workout/123") {
        qDebug() << "Peloton URL mismatch. Expected: 'https://peloton.com/workout/123', Got:" << pelotonUrl;
        allCorrect = false;
    }

    if (trainingProgramFile != "/path/to/training.zwo") {
        qDebug() << "Training program file mismatch. Expected: '/path/to/training.zwo', Got:" << trainingProgramFile;
        allCorrect = false;
    }

    return allCorrect;
}

void QFitTestSuite::test_newFormatDeveloperFields() {
    // Create a FIT file with new format
    QString filename = createNewFormatFitFile();
    ASSERT_TRUE(QFile::exists(filename)) << "Failed to create FIT file";

    // Copy to test-artifacts directory for download
    QDir artifactsDir("test-artifacts");
    if (!artifactsDir.exists()) {
        artifactsDir.mkpath(".");
    }
    QString artifactPath = "test-artifacts/test_new_format.fit";
    QFile::remove(artifactPath);
    QFile::copy(filename, artifactPath);
    qDebug() << "FIT file saved to:" << artifactPath;

    // Read the file back
    QList<SessionLine> session;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    QString workoutName;
    QString workoutSource;
    QString pelotonWorkoutId;
    QString pelotonUrl;
    QString trainingProgramFile;

    qfit::open(filename, &session, &sport, &workoutName, &workoutSource,
               &pelotonWorkoutId, &pelotonUrl, &trainingProgramFile);

    // Verify basic data was read
    EXPECT_FALSE(session.isEmpty()) << "Session should not be empty";
    EXPECT_EQ(sport, FIT_SPORT_CYCLING) << "Sport should be cycling";

    // Verify all developer fields were read correctly from WorkoutMesg
    EXPECT_TRUE(verifyDeveloperFields(workoutName, workoutSource, pelotonWorkoutId,
                                      pelotonUrl, trainingProgramFile))
        << "Developer fields should be read correctly from WorkoutMesg";

    qDebug() << "✓ New format developer fields test passed";
}

void QFitTestSuite::test_recordAltitudeIncludesDescent() {
    QString filename = tempDir->filePath("test_descent_altitude.fit");
    QList<SessionLine> session;
    QDateTime startTime = QDateTime::currentDateTime();
    const double elevationGain[] = {0.0, 10.0, 10.0, 20.0};
    const double negativeElevationGain[] = {0.0, 0.0, 5.0, 5.0};

    for (int i = 0; i < 4; ++i) {
        SessionLine line;
        line.time = startTime.addSecs(i);
        line.elapsedTime = i;
        line.distance = i * 0.01;
        line.speed = 10.0;
        line.cadence = 60;
        line.elevationGain = elevationGain[i];
        line.negativeElevationGain = negativeElevationGain[i];
        session.append(line);
    }

    qfit::save(filename, session, BIKE, QFIT_PROCESS_NONE, FIT_SPORT_CYCLING);
    ASSERT_TRUE(QFile::exists(filename)) << "Failed to create FIT file";

    QList<SessionLine> decoded;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    qfit::open(filename, &decoded, &sport);

    ASSERT_EQ(decoded.size(), 4);
    const double expectedNetElevation[] = {0.0, 10.0, 5.0, 15.0};
    EXPECT_NEAR(decoded.last().fitPreviewTotalAscent, 20.0, 0.1);
    for (int i = 0; i < 4; ++i) {
        EXPECT_FALSE(decoded.at(i).coordinate.isValid())
            << "A FIT record without GPS positions must not acquire a valid coordinate";
        EXPECT_NEAR(decoded.at(i).elevationGain, expectedNetElevation[i], 0.25);
        EXPECT_NEAR(decoded.at(i).fitPreviewAltitude, expectedNetElevation[i], 0.25);
        EXPECT_NEAR(decoded.at(i).fitPreviewDistance, i * 10.0, 0.1);
    }
}

void QFitTestSuite::test_recordGpsCoordinatesRoundTrip() {
    const QString filename = tempDir->filePath("test_gps_coordinates.fit");
    QList<SessionLine> session;
    const QDateTime startTime = QDateTime::currentDateTime();
    const QGeoCoordinate coordinates[] = {
        QGeoCoordinate(44.529, 10.866, 275.5),
        QGeoCoordinate(-33.865, 151.209, 21.25)
    };

    for (int i = 0; i < 2; ++i) {
        SessionLine line;
        line.time = startTime.addSecs(i);
        line.elapsedTime = i;
        line.distance = i * 0.01;
        line.speed = 10.0;
        line.cadence = 60;
        line.elevationGain = 0.0;
        line.negativeElevationGain = 0.0;
        line.coordinate = coordinates[i];
        session.append(line);
    }

    qfit::save(filename, session, BIKE, QFIT_PROCESS_NONE, FIT_SPORT_CYCLING);
    ASSERT_TRUE(QFile::exists(filename));

    QList<SessionLine> decoded;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    qfit::open(filename, &decoded, &sport);

    ASSERT_EQ(decoded.size(), 2);
    for (int i = 0; i < 2; ++i) {
        const QGeoCoordinate &actual = decoded.at(i).coordinate;
        EXPECT_TRUE(actual.isValid());
        EXPECT_NEAR(actual.latitude(), coordinates[i].latitude(), 0.00001);
        EXPECT_NEAR(actual.longitude(), coordinates[i].longitude(), 0.00001);
        EXPECT_NEAR(actual.altitude(), coordinates[i].altitude(), 0.25);
        EXPECT_NEAR(decoded.at(i).fitPreviewAltitude, coordinates[i].altitude(), 0.25);
    }
}

void QFitTestSuite::test_workoutHistoryTreadmillGrade() {
    // A real FIT activity, created with the SDK rather than QZ's exporter. No grade
    // field, like existing QZ treadmill workouts. The history must recover it.
    const QString filename = tempDir->filePath("history_treadmill.fit");
    std::fstream file(filename.toStdString(), std::ios::in | std::ios::out | std::ios::trunc | std::ios::binary);
    ASSERT_TRUE(file.is_open());
    fit::Encode encoder(fit::ProtocolVersion::V20);
    encoder.Open(file);
    const FIT_DATE_TIME timestamp = 1100000000;
    fit::FileIdMesg id;
    id.SetType(FIT_FILE_ACTIVITY);
    id.SetTimeCreated(timestamp);
    encoder.Write(id);
    double altitude = 0.0, ascent = 0.0, distance = 0.0;
    for (int i = 0; i < 180; ++i) {
        const bool paused = i >= 85 && i < 95;
        const double slope = i < 30 ? 0.0 : i < 70 ? 5.0 : i < 120 ? 10.0 : -5.0;
        if (i && !paused) {
            distance += 2;
            altitude += slope * 2 / 100;
            ascent += qMax(0.0, slope * 2 / 100);
        }
        fit::RecordMesg record;
        record.SetTimestamp(timestamp + i);
        record.SetDistance(distance);
        record.SetAltitude(altitude);
        record.SetSpeed(paused ? 0 : 2);
        record.SetHeartRate(130);
        record.SetCadence(80);
        record.SetPower(110);
        record.SetResistance(0);
        record.SetCalories(i / 10);
        if (i == 155)
            record.SetGrade(-4.5); // if explicitly available, prefer it
        encoder.Write(record);
    }
    fit::SessionMesg summary;
    summary.SetTimestamp(timestamp + 179);
    summary.SetStartTime(timestamp);
    summary.SetSport(FIT_SPORT_RUNNING);
    summary.SetSubSport(FIT_SUB_SPORT_TREADMILL);
    summary.SetTotalAscent(qRound(ascent));
    encoder.Write(summary);
    ASSERT_TRUE(encoder.Close());
    file.close();

    QFile source(filename);
    ASSERT_TRUE(source.open(QIODevice::ReadOnly));
    const QByteArray before = source.readAll();
    source.close();

    QList<SessionLine> decoded;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    qfit::open(filename, &decoded, &sport);
    ASSERT_EQ(decoded.size(), 180);
    EXPECT_EQ(sport, FIT_SPORT_RUNNING);
    EXPECT_NEAR(decoded.last().fitPreviewTotalAscent, qRound(ascent), 0.01);
    FitHistoryGrade history;
    for (int i = 0; i < decoded.size(); ++i) {
        const SessionLine &sample = decoded.at(i);
        const double grade = history.add(sample.fitPreviewDistance, sample.fitPreviewAltitude, sample.fitPreviewGrade);
        if (i == 20) EXPECT_NEAR(grade, 0.0, 0.01);
        if (i == 55) EXPECT_NEAR(grade, 5.0, 2.01);
        if (i >= 85 && i < 95) EXPECT_TRUE(std::isnan(grade));
        if (i == 110) EXPECT_NEAR(grade, 10.0, 2.01);
        if (i == 150) EXPECT_NEAR(grade, -5.0, 2.01);
        if (i == 155) EXPECT_NEAR(grade, -4.5, 0.01);
    }
    ASSERT_TRUE(source.open(QIODevice::ReadOnly));
    EXPECT_TRUE(source.readAll() == before) << "Opening history must not modify the FIT";
    source.close();

    QDir().mkpath("test-artifacts");
    const QString artifact = "test-artifacts/history_treadmill.fit";
    QFile::remove(artifact);
    EXPECT_TRUE(QFile::copy(filename, artifact));

    // Real indoor cycling FIT for the Android before/after regression comparison.
    // Include altitude and ascent deliberately: cycling must retain resistance,
    // power and cadence without exposing the treadmill-only summary or grade axis.
    const QString bikeFilename = tempDir->filePath("history_bike.fit");
    std::fstream bikeFile(bikeFilename.toStdString(), std::ios::in | std::ios::out | std::ios::trunc | std::ios::binary);
    ASSERT_TRUE(bikeFile.is_open());
    fit::Encode bikeEncoder(fit::ProtocolVersion::V20);
    bikeEncoder.Open(bikeFile);
    fit::FileIdMesg bikeId;
    bikeId.SetType(FIT_FILE_ACTIVITY);
    bikeId.SetTimeCreated(timestamp);
    bikeEncoder.Write(bikeId);
    for (int i = 0; i < 180; ++i) {
        const int phase = i / 60;
        fit::RecordMesg record;
        record.SetTimestamp(timestamp + i);
        record.SetDistance(i * 8);
        record.SetAltitude(i * 0.2);
        record.SetSpeed(8);
        record.SetHeartRate(130 + phase * 10);
        record.SetCadence(80 + phase * 5);
        record.SetPower(140 + phase * 30);
        record.SetResistance(10 + phase * 5);
        record.SetCalories(i / 10);
        record.SetGrade(2.5);
        bikeEncoder.Write(record);
    }
    fit::SessionMesg bikeSummary;
    bikeSummary.SetTimestamp(timestamp + 179);
    bikeSummary.SetStartTime(timestamp);
    bikeSummary.SetSport(FIT_SPORT_CYCLING);
    bikeSummary.SetTotalAscent(36);
    bikeEncoder.Write(bikeSummary);
    ASSERT_TRUE(bikeEncoder.Close());
    bikeFile.close();

    QFile bikeSource(bikeFilename);
    ASSERT_TRUE(bikeSource.open(QIODevice::ReadOnly));
    const QByteArray bikeBefore = bikeSource.readAll();
    bikeSource.close();
    QList<SessionLine> bikeDecoded;
    FIT_SPORT bikeSport = FIT_SPORT_INVALID;
    qfit::open(bikeFilename, &bikeDecoded, &bikeSport);
    ASSERT_EQ(bikeDecoded.size(), 180);
    EXPECT_EQ(bikeSport, FIT_SPORT_CYCLING);
    EXPECT_NEAR(bikeDecoded.last().fitPreviewTotalAscent, 36, 0.01);
    EXPECT_NEAR(bikeDecoded.at(90).speed, 28.8, 0.01);
    EXPECT_EQ(bikeDecoded.at(90).watt, 170);
    EXPECT_EQ(bikeDecoded.at(90).cadence, 85);
    EXPECT_EQ(bikeDecoded.at(90).resistance, 15);
    ASSERT_TRUE(bikeSource.open(QIODevice::ReadOnly));
    EXPECT_TRUE(bikeSource.readAll() == bikeBefore);
    bikeSource.close();
    const QString bikeArtifact = "test-artifacts/history_bike.fit";
    QFile::remove(bikeArtifact);
    EXPECT_TRUE(QFile::copy(bikeFilename, bikeArtifact));
}

void QFitTestSuite::test_databaseReadability() {
    // Create a FIT file with new format
    QString filename = createNewFormatFitFile();
    ASSERT_TRUE(QFile::exists(filename)) << "Failed to create FIT file";

    // Copy to test-artifacts directory for download
    QDir artifactsDir("test-artifacts");
    if (!artifactsDir.exists()) {
        artifactsDir.mkpath(".");
    }
    QString artifactPath = "test-artifacts/test_database_readability.fit";
    QFile::remove(artifactPath);
    QFile::copy(filename, artifactPath);
    qDebug() << "FIT file saved to:" << artifactPath;

    // Create a temporary database path
    QString dbPath = tempDir->filePath("test_db.sqlite");

    // Create a FIT database processor with the database path
    FitDatabaseProcessor processor(dbPath);

    // Setup event loop to wait for async processing
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);  // 5 second timeout

    // Process the FIT file
    bool processed = false;
    QObject::connect(&processor, &FitDatabaseProcessor::fileProcessed,
                     [&processed, &loop](const QString&) {
                         processed = true;
                         loop.quit();
                     });

    bool error = false;
    QString errorMsg;
    QObject::connect(&processor, &FitDatabaseProcessor::error,
                     [&error, &errorMsg, &loop](const QString& msg) {
                         qDebug() << "Database processor error:" << msg;
                         error = true;
                         errorMsg = msg;
                         loop.quit();
                     });

    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

    processor.processFile(filename);
    timeout.start();

    // Wait for processing to complete or timeout
    loop.exec();
    timeout.stop();

    EXPECT_TRUE(processed) << "FIT file should be processed successfully by database";
    EXPECT_FALSE(error) << "No errors should occur during database processing. Error: "
                        << errorMsg.toStdString();

    // Copy database file to test-artifacts directory for download
    if (QFile::exists(dbPath)) {
        QString dbArtifactPath = "test-artifacts/test_database.sqlite";
        QFile::remove(dbArtifactPath);
        QFile::copy(dbPath, dbArtifactPath);
        qDebug() << "Database file saved to:" << dbArtifactPath;
    }

    qDebug() << "✓ Database readability test passed";
}

namespace {
// As a Garmin device writes it: no calories in the records, the speed only as enhanced_speed. With gaps
// some records have no distance, heart rate, cadence and power either. recordCalories: in the first records only
void writeGarminFit(const QString &filename, bool gaps, int recordCalories = -1) {
    std::fstream file(filename.toStdString(), std::ios::in | std::ios::out | std::ios::trunc | std::ios::binary);
    ASSERT_TRUE(file.is_open());
    fit::Encode encoder(fit::ProtocolVersion::V20);
    encoder.Open(file);
    const FIT_DATE_TIME timestamp = 1100000000;
    fit::FileIdMesg id;
    id.SetType(FIT_FILE_ACTIVITY);
    id.SetTimeCreated(timestamp);
    encoder.Write(id);
    for (int i = 0; i < 120; ++i) {
        fit::RecordMesg record;
        record.SetTimestamp(timestamp + i);
        record.SetEnhancedSpeed(3.5);
        if (!gaps || (i > 10 && i < 100)) {
            record.SetDistance(i * 3.5);
            record.SetHeartRate(150);
            record.SetCadence(22);
            record.SetPower(140);
        }
        if (recordCalories >= 0 && i < 60)
            record.SetCalories(recordCalories);
        encoder.Write(record);
    }
    fit::SessionMesg summary;
    summary.SetTimestamp(timestamp + 119);
    summary.SetStartTime(timestamp);
    summary.SetSport(FIT_SPORT_ROWING);
    summary.SetTotalCalories(274);
    encoder.Write(summary);
    ASSERT_TRUE(encoder.Close());
}
} // namespace

TEST(QFitImport, MissingFieldsAreNotNumbers) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString path = tempDir.filePath("garmin_gaps.fit");
    writeGarminFit(path, true);
    QList<SessionLine> decoded;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    qfit::open(path, &decoded, &sport);
    ASSERT_EQ(decoded.size(), 120);
    for (const int i : {0, 119}) {
        EXPECT_EQ(decoded.at(i).heart, 0);
        EXPECT_EQ(decoded.at(i).cadence, 0);
        EXPECT_EQ(decoded.at(i).watt, 0);
        EXPECT_EQ(decoded.at(i).resistance, 0);
        EXPECT_NEAR(decoded.at(i).speed, 12.6, 0.01);
        EXPECT_EQ(decoded.at(i).instantaneousStrideLengthCM, 0);
        EXPECT_EQ(decoded.at(i).verticalOscillationMM, 0);
        EXPECT_EQ(decoded.at(i).groundContactMS, 0);
    }
    EXPECT_EQ(decoded.at(50).heart, 150);
    EXPECT_EQ(decoded.at(50).cadence, 22);
    EXPECT_EQ(decoded.at(50).watt, 140);
    EXPECT_DOUBLE_EQ(decoded.first().distance, 0);
    EXPECT_NEAR(decoded.last().distance, 99 * 3.5 / 1000, 0.0001);
    EXPECT_DOUBLE_EQ(decoded.at(118).calories, 0);
    EXPECT_DOUBLE_EQ(decoded.last().calories, 274);

    // the calories of the records win over the summary, and a gap keeps them
    const QString withCalories = tempDir.filePath("with_calories.fit");
    writeGarminFit(withCalories, false, 90);
    decoded.clear();
    qfit::open(withCalories, &decoded, &sport);
    ASSERT_EQ(decoded.size(), 120);
    EXPECT_DOUBLE_EQ(decoded.last().calories, 90);
}

TEST(QFitImport, HistoryReadsAgainWorkoutsStoredWithMissingValues) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    ASSERT_TRUE(QDir(tempDir.path()).mkdir("fit"));
    const QString root = QDir(tempDir.path()).canonicalPath();
    const QString fitDir = root + "/fit";
    writeGarminFit(fitDir + "/garmin.fit", false);
    writeGarminFit(fitDir + "/other.fit", true);
    const QString dbPath = root + "/history.sqlite";

    // The pass QZ makes at its start, without its thread: that one deletes the processor when it stops
    const QString previousDir = QDir::currentPath();
    const auto scan = [&]() {
        FitDatabaseProcessor processor(dbPath);
        ASSERT_TRUE(QDir::setCurrent(fitDir)); // no processDirectory(): the folder is the current one
        EXPECT_TRUE(QMetaObject::invokeMethod(&processor, "doWork", Qt::DirectConnection));
        QDir::setCurrent(previousDir);
    };
    const auto sql = [&](const QString &text) {
        QList<QVariantList> rows;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "missing_values_test");
            db.setDatabaseName(dbPath);
            EXPECT_TRUE(db.open());
            QSqlQuery query(db);
            EXPECT_TRUE(query.exec(text)) << qPrintable(text);
            while (query.next())
                rows << QVariantList{query.value(0), query.value(1), query.value(2)};
        }
        QSqlDatabase::removeDatabase("missing_values_test");
        return rows;
    };

    scan();
    // as the versions before stored it; a workout without its file, or with another file in its place, must stay
    sql("UPDATE workouts SET total_calories = 65535, avg_speed = 0");
    sql("INSERT INTO workouts (file_hash, file_path, total_calories) VALUES ('gone', 'fit/gone.fit', 65535)");
    sql("UPDATE workouts SET file_hash = 'replaced' WHERE file_path = 'fit/other.fit'");
    scan();

    const QString all = "SELECT file_path, total_calories, avg_speed FROM workouts ORDER BY file_path, id";
    const QList<QVariantList> rows = sql(all);
    ASSERT_EQ(rows.size(), 4); // other.fit twice: the old workout and the file there is now
    EXPECT_EQ(rows[0][0].toString(), QString("fit/garmin.fit"));
    EXPECT_EQ(rows[0][1].toInt(), 274);
    EXPECT_NEAR(rows[0][2].toDouble(), 12.6, 0.01);
    EXPECT_EQ(rows[1][0].toString(), QString("fit/gone.fit"));
    EXPECT_EQ(rows[2][1].toInt(), 65535);
    EXPECT_EQ(rows[3][1].toInt(), 274);

    // read again once, not at every start
    const QString ids = "SELECT id, file_path, file_hash FROM workouts ORDER BY id";
    const QList<QVariantList> before = sql(ids);
    scan();
    EXPECT_EQ(sql(ids), before);
}

TEST(QFitExport, HalfCadenceSessionStatistics) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());

    QList<SessionLine> workout;
    const QDateTime start = QDateTime::currentDateTime();
    const std::vector<FIT_UINT8> originalCadences = {150, 151, 160, 164};
    for (int i = 0; i < static_cast<int>(originalCadences.size()); ++i) {
        SessionLine line;
        line.time = start.addSecs(i);
        line.elapsedTime = i;
        line.speed = 8.0;
        line.distance = i * 0.01;
        line.cadence = originalCadences[i];
        line.heart = 120;
        line.watt = 100;
        workout.append(line);
    }

    struct CadenceReader : fit::MesgListener {
        std::vector<FIT_UINT8> records;
        FIT_UINT8 average = 0;
        FIT_UINT8 maximum = 0;
        bool hasSession = false;

        void OnMesg(fit::Mesg &mesg) override {
            if (mesg.GetNum() == FIT_MESG_NUM_RECORD) {
                records.push_back(fit::RecordMesg(mesg).GetCadence());
            } else if (mesg.GetNum() == FIT_MESG_NUM_SESSION) {
                fit::SessionMesg summary(mesg);
                average = summary.GetAvgCadence();
                maximum = summary.GetMaxCadence();
                hasSession = true;
            }
        }
    };

    QSettings settings;
    const QString key = QZSettings::powr_sensor_running_cadence_half_on_strava;
    const bool existed = settings.contains(key);
    const QVariant previous = settings.value(key);

    const auto verify = [&](BLUETOOTH_TYPE device, FIT_SPORT sport, bool half, const QString &name) {
        settings.setValue(key, half);
        settings.sync();
        const QString path = tempDir.filePath(name);
        qfit::save(path, workout, device, QFIT_PROCESS_NONE, sport);

        std::ifstream file(path.toStdString(), std::ios::binary);
        ASSERT_TRUE(file.is_open()) << "Missing FIT file: " << path.toStdString();

        fit::Decode decoder;
        CadenceReader reader;
        ASSERT_TRUE(decoder.Read(file, reader));
        ASSERT_TRUE(reader.hasSession);
        const std::vector<FIT_UINT8> expected = half
            ? std::vector<FIT_UINT8>{75, 75, 80, 82}
            : originalCadences;
        EXPECT_EQ(expected, reader.records);
        EXPECT_EQ(half ? 78 : 156, reader.average);
        EXPECT_EQ(half ? 82 : 164, reader.maximum);
    };

    verify(TREADMILL, FIT_SPORT_RUNNING, false, "running_full.fit");
    verify(TREADMILL, FIT_SPORT_RUNNING, true, "running_half.fit");
    verify(BIKE, FIT_SPORT_CYCLING, false, "cycling_full.fit");
    verify(BIKE, FIT_SPORT_CYCLING, true, "cycling_half.fit");

    if (existed)
        settings.setValue(key, previous);
    else
        settings.remove(key);
    settings.sync();
}


TEST(QFitExport, RowingStrokeFieldsAndCadenceAreNotHalved) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QSettings settings;
    const QString key = QZSettings::powr_sensor_running_cadence_half_on_strava;
    struct RestoreSetting {
        QSettings &settings;
        QString key;
        bool existed;
        QVariant previous;
        ~RestoreSetting() {
            if (existed) settings.setValue(key, previous);
            else settings.remove(key);
            settings.sync();
        }
    } restore{settings, key, settings.contains(key), settings.value(key)};
    settings.setValue(key, true);
    settings.sync();

    QList<SessionLine> workout;
    const auto start = QDateTime::currentDateTime();
    for (int i = 0; i < 4; ++i) {
        SessionLine line;
        line.time = start.addSecs(i);
        line.elapsedTime = i;
        line.speed = 8.0;
        line.distance = i * 0.01;
        line.cadence = 20 + i * 2;
        line.watt = 30;
        line.totalStrokes = i + 1;
        line.avgStrokesRate = 23;
        line.maxStrokesRate = 26;
        line.lapTrigger = i == 1;
        workout.append(line);
    }
    struct Reader : fit::MesgListener {
        std::vector<fit::RecordMesg> records;
        std::vector<fit::LapMesg> laps;
        std::vector<fit::SessionMesg> sessions;
        void OnMesg(fit::Mesg &mesg) override {
            if (mesg.GetNum() == FIT_MESG_NUM_RECORD) records.emplace_back(mesg);
            if (mesg.GetNum() == FIT_MESG_NUM_LAP) laps.emplace_back(mesg);
            if (mesg.GetNum() == FIT_MESG_NUM_SESSION) sessions.emplace_back(mesg);
        }
    };
    const QString path = directory.filePath("rowing.fit");
    qfit::save(path, workout, ROWING);
    std::ifstream file(path.toStdString(), std::ios::binary);
    ASSERT_TRUE(file.is_open());
    fit::Decode decoder;
    Reader reader;
    ASSERT_TRUE(decoder.Read(file, reader));
    ASSERT_EQ(reader.records.size(), 4u);
    ASSERT_EQ(reader.sessions.size(), 1u);
    ASSERT_EQ(reader.laps.size(), 2u);
    for (size_t i = 0; i < reader.records.size(); ++i) {
        EXPECT_EQ(reader.records[i].GetCadence(), 20 + i * 2);
        EXPECT_TRUE(reader.records[i].IsTotalCyclesValid());
        EXPECT_EQ(reader.records[i].GetTotalCycles(), i + 1);
    }
    const auto &summary = reader.sessions.front();
    EXPECT_EQ(summary.GetSport(), FIT_SPORT_ROWING);
    EXPECT_EQ(summary.GetSubSport(), FIT_SUB_SPORT_INDOOR_ROWING);
    EXPECT_EQ(summary.GetTotalCycles(), 4u);
    EXPECT_EQ(summary.GetAvgCadence(), 23);
    EXPECT_EQ(summary.GetMaxCadence(), 26);
    for (const auto &lap : reader.laps) {
        EXPECT_EQ(lap.GetSubSport(), FIT_SUB_SPORT_INDOOR_ROWING);
        EXPECT_EQ(lap.GetTotalCycles(), 2u);
    }
    EXPECT_EQ(reader.laps[0].GetAvgCadence(), 21);
    EXPECT_EQ(reader.laps[1].GetAvgCadence(), 25);

    // Round-trip the field presence, not just a decoded zero. Preserve a
    // real external power stream even on the console with invalid native watts.
    auto checkPower = [&](const QString &model, int watts, bool present, const QString &name) {
        for (auto &row : workout)
            row.watt = watts;
        const QString output = directory.filePath(name);
        qfit::save(output, workout, ROWING, QFIT_PROCESS_NONE, FIT_SPORT_INVALID, "", model);
        std::ifstream input(output.toStdString(), std::ios::binary);
        ASSERT_TRUE(input.is_open());
        Reader decoded;
        fit::Decode decode;
        ASSERT_TRUE(decode.Read(input, decoded));
        ASSERT_EQ(4u, decoded.records.size());
        for (const auto &record : decoded.records) {
            EXPECT_EQ(present, bool(record.IsPowerValid()));
            if (present)
                EXPECT_EQ(watts, record.GetPower());
        }
    };
    checkPower("FS-4B6400", 0, false, "no_power.fit");
    checkPower("FS-4B6400", 125, true, "external_power.fit");
    checkPower("FS-442900", 125, true, "native_power.fit");
    checkPower("FS-442900", 0, true, "idle_power.fit");
}


TEST(QFitExport, TreadmillNativeStepsInSessionAndLaps) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    QList<SessionLine> workout;
    const QDateTime start = QDateTime::currentDateTime();
    const std::vector<FIT_UINT32> steps = {0, 31, 83, 120, 193};
    for (int i = 0; i < static_cast<int>(steps.size()); ++i) {
        SessionLine line(4.5, 0, i * 0.001, 100, 0, 0, 100, 0, 90, 0,
                         0, 0, i, i == 2, 0, 0, 0, 0, QGeoCoordinate(),
                         0, 0, 0, steps[i], 0, 0, 0, 0, 0, 0, 0, 0, 0,
                         QList<double>(), start.addSecs(i));
        workout.append(line);
    }
    struct StepReader : fit::MesgListener {
        FIT_UINT32 total = FIT_UINT32_INVALID;
        std::vector<FIT_UINT32> laps;
        void OnMesg(fit::Mesg &mesg) override {
            if (mesg.GetNum() == FIT_MESG_NUM_SESSION)
                total = fit::SessionMesg(mesg).GetTotalCycles();
            else if (mesg.GetNum() == FIT_MESG_NUM_LAP)
                laps.push_back(fit::LapMesg(mesg).GetTotalCycles());
        }
    };
    QSettings settings;
    const QString key = QZSettings::powr_sensor_running_cadence_half_on_strava;
    struct RestoreSetting {
        QSettings &settings;
        QString key;
        bool existed;
        QVariant previous;
        ~RestoreSetting() {
            if (existed)
                settings.setValue(key, previous);
            else
                settings.remove(key);
            settings.sync();
        }
    } restore{settings, key, settings.contains(key), settings.value(key)};

    const auto verify = [&](FIT_SPORT sport, bool half, FIT_UINT32 total,
                            FIT_UINT32 expectedCycles, std::vector<FIT_UINT32> expectedLaps) {
        settings.setValue(key, half);
        settings.sync();
        workout.last().stepCount = total;
        const QString path = tempDir.filePath(QString::number(sport) + ".fit");
        qfit::save(path, workout, TREADMILL, QFIT_PROCESS_NONE, sport);
        std::ifstream file(path.toStdString(), std::ios::binary);
        ASSERT_TRUE(file.is_open());
        fit::Decode decoder;
        StepReader reader;
        ASSERT_TRUE(decoder.Read(file, reader));
        EXPECT_EQ(expectedCycles, reader.total);
        EXPECT_EQ(expectedLaps, reader.laps);
        file.close();
        // Reopening must be independent of the current half-cadence preference.
        settings.setValue(key, !half);
        settings.sync();
        QList<SessionLine> reopened;
        FIT_SPORT reopenedSport = FIT_SPORT_INVALID;
        qfit::open(path, &reopened, &reopenedSport);
        ASSERT_FALSE(reopened.isEmpty());
        EXPECT_EQ(sport, reopenedSport);
        if (sport == FIT_SPORT_RUNNING || sport == FIT_SPORT_WALKING)
            EXPECT_DOUBLE_EQ(static_cast<double>(total), reopened.last().stepCount);
    };
    for (FIT_SPORT sport : {FIT_SPORT_RUNNING, FIT_SPORT_WALKING}) {
        verify(sport, false, 193, 193, {83, 110});
        verify(sport, true, 193, 96, {41, 55});
        verify(sport, true, 194, 97, {41, 56});
        // An odd single step remains available to QZ even with zero full cycles.
        verify(sport, true, 1, 0, {0, 0});
    }
    // A non-running/walking sport override retains the existing export behavior.
    verify(FIT_SPORT_CYCLING, true, 193, 193, {83, 110});
}


TEST(QFitExport, TreadmillGradePreservesFractionalIncline) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const std::vector<double> grades = {0.0, 2.5, 7.25, -1.5};
    QList<SessionLine> workout;
    const QDateTime start = QDateTime::currentDateTime();
    for (int i = 0; i < static_cast<int>(grades.size()); ++i) {
        workout.append(SessionLine(8.0, grades[i], i * 0.01, 100, 0, 0, 120, 0, 80, 0,
                                  0, 0, i, false, 0, 0, 0, 0, QGeoCoordinate(),
                                  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                  QList<double>(), start.addSecs(i)));
        EXPECT_DOUBLE_EQ(grades[i], workout.last().inclination);
    }

    struct GradeReader : fit::MesgListener {
        std::vector<double> grades;
        std::vector<bool> valid;
        void OnMesg(fit::Mesg &mesg) override {
            if (mesg.GetNum() != FIT_MESG_NUM_RECORD)
                return;
            fit::RecordMesg record(mesg);
            valid.push_back(record.IsGradeValid());
            grades.push_back(record.IsGradeValid() ? record.GetGrade() : 0.0);
        }
    };

    const auto verify = [&](BLUETOOTH_TYPE type, FIT_SPORT sport, const QString &name) {
        const QString path = tempDir.filePath(name);
        qfit::save(path, workout, type, QFIT_PROCESS_NONE, sport);
        std::ifstream file(path.toStdString(), std::ios::binary);
        ASSERT_TRUE(file.is_open());
        fit::Decode decoder;
        GradeReader reader;
        ASSERT_TRUE(decoder.Read(file, reader));
        ASSERT_EQ(grades.size(), reader.grades.size());
        for (size_t i = 0; i < grades.size(); ++i) {
            EXPECT_EQ(type == TREADMILL, reader.valid[i]);
            if (type == TREADMILL)
                EXPECT_NEAR(grades[i], reader.grades[i], 0.01);
        }
    };
    verify(TREADMILL, FIT_SPORT_RUNNING, "running_grade.fit");
    verify(TREADMILL, FIT_SPORT_WALKING, "walking_grade.fit");
    verify(BIKE, FIT_SPORT_CYCLING, "cycling_no_grade.fit");
}

TEST(QFitExport, LongStringsAreCutTo254Utf8Bytes) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    QList<SessionLine> workout;
    const QDateTime start = QDateTime::currentDateTime();
    for (int i = 0; i < 3; ++i) {
        SessionLine line;
        line.time = start.addSecs(i);
        line.elapsedTime = i;
        line.speed = 20.0;
        line.distance = i * 0.01;
        workout.append(line);
    }

    struct NicknameReader : fit::MesgListener {
        QString nickname;
        void OnMesg(fit::Mesg &mesg) override {
            if (mesg.GetNum() != FIT_MESG_NUM_USER_PROFILE)
                return;
            const FIT_WSTRING name = fit::UserProfileMesg(mesg).GetFriendlyName();
            nickname = QString::fromWCharArray(name.c_str(), static_cast<int>(name.size()));
        }
    };

    QSettings settings;
    const QString key = QZSettings::user_nickname;
    struct RestoreSetting {
        QSettings &settings;
        QString key;
        bool existed;
        QVariant previous;
        ~RestoreSetting() {
            if (existed)
                settings.setValue(key, previous);
            else
                settings.remove(key);
            settings.sync();
        }
    } restore{settings, key, settings.contains(key), settings.value(key)};

    // UTF-8 bytes of one character: a - 1, zhe - 2, euro - 3, emoji (a surrogate pair in UTF-16) - 4
    const QString a = QStringLiteral("a");
    const QString zhe = QString(QChar(0x0416));
    const QString euro = QString(QChar(0x20AC));
    const QString emoji = QString(QChar(0xD83D)) + QChar(0xDEB4);
    struct Case {
        const char *name;
        QString text;
        QString expected;
    };
    const std::vector<Case> cases = {
        {"254 bytes", a.repeated(254), a.repeated(254)},
        {"254 bytes, Cyrillic", zhe.repeated(127), zhe.repeated(127)},
        {"255 bytes", a.repeated(255), a.repeated(254)},
        {"256 bytes", a.repeated(256), a.repeated(254)},
        {"300 bytes", a.repeated(300), a.repeated(254)},
        {"300 bytes, Cyrillic", zhe.repeated(150), zhe.repeated(127)},
        {"Cyrillic letter on the limit", a + zhe.repeated(150), a + zhe.repeated(126)},
        {"3-byte character on the limit", a.repeated(252) + euro, a.repeated(252)},
        {"emoji ends at 255 bytes", a.repeated(251) + emoji, a.repeated(251)},
        {"emoji starts at 254 bytes", a.repeated(253) + emoji, a.repeated(253)},
    };

    int number = 0;
    for (const Case &c : cases) {
        SCOPED_TRACE(c.name);
        settings.setValue(key, c.text);
        settings.sync();
        const QString path = tempDir.filePath(QString::number(number++) + ".fit");
        qfit::save(path, workout, BIKE, QFIT_PROCESS_NONE, FIT_SPORT_CYCLING, c.text, "Test Device", c.text, c.text,
                   c.text, c.text);

        std::ifstream file(path.toLocal8Bit().constData(), std::ios::binary);
        ASSERT_TRUE(file.is_open());
        fit::Decode decoder;
        NicknameReader reader;
        EXPECT_TRUE(decoder.Read(file, reader));
        file.close();
        EXPECT_STREQ(c.expected.toUtf8().constData(), reader.nickname.toUtf8().constData());

        QList<SessionLine> reopened;
        FIT_SPORT sport = FIT_SPORT_INVALID;
        QString title, source, pelotonId, pelotonUrl, program;
        qfit::open(path, &reopened, &sport, &title, &source, &pelotonId, &pelotonUrl, &program);
        EXPECT_EQ(workout.size(), reopened.size());
        EXPECT_STREQ(c.expected.toUtf8().constData(), title.toUtf8().constData());
        EXPECT_STREQ(c.expected.toUtf8().constData(), source.toUtf8().constData());
        EXPECT_STREQ(c.expected.toUtf8().constData(), pelotonId.toUtf8().constData());
        EXPECT_STREQ(c.expected.toUtf8().constData(), pelotonUrl.toUtf8().constData());
        EXPECT_STREQ(c.expected.toUtf8().constData(), program.toUtf8().constData());
    }
}

TEST(FitDatabasePaths, OldAbsolutePathsBecomeRelative) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString dbPath = tempDir.filePath("ddb.sqlite");
    // an empty list only opens the database, which makes the table and moves the old paths
    const auto open = [&dbPath] { FitDatabaseProcessor(dbPath).importFiles({}); };
    open();

    const QString connection = "FitDatabasePaths";
    QStringList paths;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(dbPath);
        ASSERT_TRUE(db.open());
        QSqlQuery query(db);
        for (const QString &path : {QFileInfo(dbPath).absolutePath() + "/fit/a.fit", QString("/old/fit/b.fit"),
                                    QString("/fit/qz/fit/c.fit"), QString("fit/d.fit"), QString("/other/e.fit")}) {
            query.prepare("INSERT INTO workouts (file_hash, file_path) VALUES (?, ?)");
            query.addBindValue(path);
            query.addBindValue(path);
            ASSERT_TRUE(query.exec());
        }
        query.finish();
        db.close();

        open();

        ASSERT_TRUE(db.open());
        QSqlQuery result("SELECT file_path FROM workouts ORDER BY id", db);
        while (result.next())
            paths << result.value(0).toString();
    }
    QSqlDatabase::removeDatabase(connection);

    EXPECT_EQ(paths, QStringList({"fit/a.fit", "fit/b.fit", "fit/c.fit", "fit/d.fit", "/other/e.fit"}));
}
