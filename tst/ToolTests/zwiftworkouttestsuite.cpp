#include "zwiftworkouttestsuite.h"

#include "trainprogram.h"
#include "zwiftworkout.h"

#include <QDir>
#include <QTemporaryFile>

static const char *kRunningWorkoutXml = R"xml(<workout_file>
    <author>RestOrTrain AI</author>
    <name>QZ Stress Test (9m)</name>
    <description>9-minute manual verification workout</description>
    <sportType>running</sportType>
    <workout>
        <SteadyState Duration="60" Power="0.5" Incline="0.0"/>
        <SteadyState Duration="60" Power="0.8" Incline="0.0"/>
        <SteadyState Duration="60" Power="0.6" Incline="0.0"/>
        <SteadyState Duration="60" Power="0.6" Incline="2.0"/>
        <SteadyState Duration="60" Power="0.6" Incline="5.0"/>
        <SteadyState Duration="60" Power="0.6" Incline="1.0"/>
        <SteadyState Duration="60" Power="0.7" Incline="3.0"/>
        <SteadyState Duration="60" Power="0.5" Incline="6.0"/>
        <SteadyState Duration="60" Power="0.4" Incline="0.0"/>
    </workout>
</workout_file>)xml";

void ZwiftWorkoutTestSuite::test_xmlWorkoutFileParsesPercentIncline() {
    const QList<trainrow> rows = zwiftworkout::load(QByteArray(kRunningWorkoutXml));

    ASSERT_EQ(rows.length(), 9);
    EXPECT_DOUBLE_EQ(rows.at(0).inclination, 0.0);
    EXPECT_DOUBLE_EQ(rows.at(3).inclination, 2.0);
    EXPECT_DOUBLE_EQ(rows.at(4).inclination, 5.0);
    EXPECT_DOUBLE_EQ(rows.at(5).inclination, 1.0);
    EXPECT_DOUBLE_EQ(rows.at(7).inclination, 6.0);
}

void ZwiftWorkoutTestSuite::test_xmlWorkoutFileParsesNegativeIncline() {
    static const char *kNegativeInclineWorkoutXml = R"xml(<workout_file>
        <sportType>running</sportType>
        <workout>
            <SteadyState Duration="60" Power="0.6" Incline="-0.05"/>
            <SteadyState Duration="60" Power="0.6" Incline="-2.0"/>
        </workout>
    </workout_file>)xml";

    const QList<trainrow> rows = zwiftworkout::load(QByteArray(kNegativeInclineWorkoutXml));

    ASSERT_EQ(rows.length(), 2);
    EXPECT_DOUBLE_EQ(rows.at(0).inclination, -5.0);
    EXPECT_DOUBLE_EQ(rows.at(1).inclination, -2.0);
}

void ZwiftWorkoutTestSuite::test_xmlWorkoutFileParsesDirectSpeed() {
    static const char *kSpeedInclineWorkoutXml = R"xml(<workout_file>
        <sportType>run</sportType>
        <workout>
            <SteadyState Duration="120" Speed="1.6666667" Incline="2"/>
            <SteadyState Duration="120" Speed="2.3611111" Incline="5"/>
        </workout>
    </workout_file>)xml";

    const QList<trainrow> rows = zwiftworkout::load(QByteArray(kSpeedInclineWorkoutXml));

    ASSERT_EQ(rows.length(), 2);
    EXPECT_NEAR(rows.at(0).speed, 6.0, 0.001);
    EXPECT_DOUBLE_EQ(rows.at(0).inclination, 2.0);
    EXPECT_NEAR(rows.at(1).speed, 8.5, 0.001);
    EXPECT_DOUBLE_EQ(rows.at(1).inclination, 5.0);
}

void ZwiftWorkoutTestSuite::test_simpleWorkoutStepFormatParsesSpeedAndIncline() {
    static const char *kStepWorkoutXml = R"xml(<Workout>
      <Name>QZ MyRun Precision Test</Name>
      <Description>Validation of Speed and Incline Auto-Control</Description>
      <Steps>
        <Step Duration="120" Speed="6.0" Incline="0.00" />
        <Step Duration="120" Speed="6.0" Incline="0.02" />
        <Step Duration="120" Speed="8.5" Incline="-0.05" />
      </Steps>
    </Workout>)xml";

    const QList<trainrow> rows = zwiftworkout::load(QByteArray(kStepWorkoutXml));

    ASSERT_EQ(rows.length(), 3);
    EXPECT_DOUBLE_EQ(rows.at(0).speed, 6.0);
    EXPECT_DOUBLE_EQ(rows.at(0).inclination, 0.0);
    EXPECT_DOUBLE_EQ(rows.at(1).speed, 6.0);
    EXPECT_DOUBLE_EQ(rows.at(1).inclination, 2.0);
    EXPECT_DOUBLE_EQ(rows.at(2).speed, 8.5);
    EXPECT_DOUBLE_EQ(rows.at(2).inclination, -5.0);
}

void ZwiftWorkoutTestSuite::test_xmlExtensionWorkoutFileUsesZwiftParser() {
    QTemporaryFile file(QDir::tempPath() + "/qz-zwo-like-XXXXXX.xml");
    ASSERT_TRUE(file.open());
    file.write(kRunningWorkoutXml);
    file.close();

    trainprogram *program = trainprogram::load(file.fileName(), nullptr, QStringLiteral("XML"));
    ASSERT_NE(program, nullptr);
    ASSERT_EQ(program->rows.length(), 9);
    EXPECT_DOUBLE_EQ(program->rows.at(3).inclination, 2.0);
    EXPECT_DOUBLE_EQ(program->rows.at(7).inclination, 6.0);
    delete program;
}

void ZwiftWorkoutTestSuite::test_intervalsTextIncline() {
    // The five steps from Dave's Intervals.icu export, with identifying metadata omitted.
    const QByteArray workout = R"xml(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<workout_file>
    <sportType>run</sportType>
    <durationType>time</durationType>
    <workout>
        <SteadyState show_avg="1" Power="0.469" pace="2" CadenceHigh="115" CadenceLow="95" Duration="120">
            <textevent message="Baseline (inc:0) | HR 90-129 bpm" duration="10"/>
        </SteadyState>
        <SteadyState show_avg="1" Power="0.469" pace="2" CadenceHigh="115" CadenceLow="95" Duration="120">
            <textevent message="Hill (inc:1) | HR 90-129 bpm" duration="10"/>
        </SteadyState>
        <SteadyState show_avg="1" Power="0.469" pace="2" CadenceHigh="115" CadenceLow="95" Duration="120">
            <textevent message="Hill (inc:1.5) | HR 90-129 bpm" duration="10"/>
        </SteadyState>
        <SteadyState show_avg="1" Power="0.469" pace="2" CadenceHigh="115" CadenceLow="95" Duration="120">
            <textevent message="Hill (inc:3) | HR 90-129 bpm" duration="10"/>
        </SteadyState>
        <SteadyState show_avg="1" Power="0.469" pace="2" CadenceHigh="115" CadenceLow="95" Duration="120">
            <textevent message="Recovery (inc:0) | HR 90-129 bpm" duration="10"/>
        </SteadyState>
    </workout>
</workout_file>)xml";
    const auto rows = zwiftworkout::load(workout);
    QByteArray withoutText = workout;
    withoutText.replace("(inc:", "(ignored:");
    const auto baseline = zwiftworkout::load(withoutText);
    ASSERT_EQ(rows.size(), 5);
    ASSERT_EQ(baseline.size(), rows.size());
    const double inclines[] = {0, 1, 1.5, 3, 0};
    for (int i = 0; i < rows.size(); ++i) {
        EXPECT_DOUBLE_EQ(rows.at(i).inclination, inclines[i]);
        EXPECT_DOUBLE_EQ(rows.at(i).speed, baseline.at(i).speed);
        EXPECT_EQ(rows.at(i).duration, baseline.at(i).duration);
    }

    // An explicit incline in any step disables text fallback for the whole file.
    QByteArray explicitWorkout = workout;
    const int first = explicitWorkout.indexOf("Duration=\"120\"");
    explicitWorkout.insert(first + QByteArray("Duration=\"120\"").size(), " Incline=\"0.02\"");
    const auto explicitRows = zwiftworkout::load(explicitWorkout);
    const auto explicitBaseline = zwiftworkout::load(QByteArray(explicitWorkout).replace("(inc:", "(ignored:"));
    ASSERT_EQ(explicitRows.size(), 5);
    ASSERT_EQ(explicitBaseline.size(), 5);
    EXPECT_DOUBLE_EQ(explicitRows.at(0).inclination, 2.0);
    for (int i = 0; i < explicitRows.size(); ++i)
        EXPECT_DOUBLE_EQ(explicitRows.at(i).inclination, explicitBaseline.at(i).inclination);

    const QByteArray invalid = R"xml(<workout_file><sportType>run</sportType><durationType>time</durationType><workout>
        <SteadyState Duration="60" Power="0.5"><textevent message="(inc:bad)"/></SteadyState>
        <SteadyState Duration="60" Power="0.5"><textevent timeoffset="30" message="(inc:3)"/></SteadyState>
        <SteadyState Duration="60" Power="0.5"><textevent message="(inc:1) (inc:2)"/></SteadyState>
    </workout></workout_file>)xml";
    QByteArray ignored = invalid;
    ignored.replace("(inc:", "(ignored:");
    const auto invalidRows = zwiftworkout::load(invalid);
    const auto ignoredRows = zwiftworkout::load(ignored);
    ASSERT_EQ(invalidRows.size(), 3);
    ASSERT_EQ(ignoredRows.size(), 3);
    for (int i = 0; i < invalidRows.size(); ++i)
        EXPECT_DOUBLE_EQ(invalidRows.at(i).inclination, ignoredRows.at(i).inclination);
}
