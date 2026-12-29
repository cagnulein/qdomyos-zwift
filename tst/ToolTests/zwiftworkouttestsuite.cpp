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

// Every text event of the rows as "second of the workout: message"
static QStringList textEventTimes(const QList<trainrow> &rows) {
    QStringList times;
    int start = 0;
    for (const trainrow &row : rows) {
        const int duration = QTime(0, 0, 0, 0).secsTo(row.duration);
        for (const trainrow::TextEvent &evt : row.textEvents) {
            // the training program shows an event only while its row is running
            if (evt.timeoffset == 0 || static_cast<int>(evt.timeoffset) < duration)
                times.append(QStringLiteral("%1: %2").arg(start + evt.timeoffset).arg(evt.message));
        }
        start += duration;
    }
    return times;
}

void ZwiftWorkoutTestSuite::test_textEventsOfARampGoToTheirSecond() {
    const QByteArray bike = R"xml(<workout_file><sportType>bike</sportType><workout>
        <Warmup Duration="300" PowerLow="0.4" PowerHigh="0.7">
            <textevent timeoffset="0" message="Welcome"/>
            <textevent timeoffset="20" message="Spin easy"/>
            <textevent timeoffset="60.000004" message="One minute done"/>
        </Warmup>
        <Cooldown Duration="120" PowerLow="0.6" PowerHigh="0.4">
            <textevent timeoffset="119" message="Well done"/>
        </Cooldown>
    </workout></workout_file>)xml";
    const QStringList expected = {QStringLiteral("0: Welcome"), QStringLiteral("20: Spin easy"),
                                  QStringLiteral("60: One minute done"), QStringLiteral("419: Well done")};
    EXPECT_EQ(textEventTimes(zwiftworkout::load(bike)), expected);

    QByteArray run = bike;
    run.replace("<sportType>bike</sportType>", "<sportType>run</sportType><durationType>time</durationType>");
    EXPECT_EQ(textEventTimes(zwiftworkout::load(run)), expected);
}

void ZwiftWorkoutTestSuite::test_textEventsOfAnIntervalSetGoToTheirInterval() {
    const QList<trainrow> rows = zwiftworkout::load(QByteArray(R"xml(<workout_file><sportType>bike</sportType><workout>
        <SteadyState Duration="60" Power="0.5"/>
        <IntervalsT Repeat="4" OnDuration="30" OffDuration="60" OnPower="1.2" OffPower="0.5">
            <textevent timeoffset="5" message="Go"/>
            <textevent timeoffset="30" message="Easy"/>
            <textevent timeoffset="120" message="Two down"/>
            <textevent timeoffset="355" message="Almost there"/>
        </IntervalsT>
    </workout></workout_file>)xml"));

    ASSERT_EQ(rows.length(), 9);
    EXPECT_EQ(textEventTimes(rows), (QStringList{QStringLiteral("65: Go"), QStringLiteral("90: Easy"),
                                                 QStringLiteral("180: Two down"), QStringLiteral("415: Almost there")}));
    ASSERT_EQ(rows.at(4).textEvents.length(), 1);
    EXPECT_EQ(rows.at(4).textEvents.first().timeoffset, 0u);
}

void ZwiftWorkoutTestSuite::test_textEventsStayOnASingleRow() {
    QList<trainrow> rows = zwiftworkout::load(QByteArray(R"xml(<workout_file><sportType>bike</sportType><workout>
        <SteadyState Duration="60" Power="0.5">
            <textevent timeoffset="10" message="First line"/>
            <textevent timeoffset="10" message="Second line"/>
        </SteadyState>
        <SteadyState Duration="60" Power="0.6"/>
    </workout></workout_file>)xml"));
    ASSERT_EQ(rows.length(), 2);
    ASSERT_EQ(rows.at(0).textEvents.length(), 2);
    EXPECT_EQ(rows.at(0).textEvents.at(0).timeoffset, 10u);
    EXPECT_EQ(rows.at(0).textEvents.at(1).timeoffset, 10u);
    EXPECT_TRUE(rows.at(1).textEvents.isEmpty());

    // The steps of a run by distance have no duration to count with
    rows = zwiftworkout::load(QByteArray(R"xml(<workout_file><sportType>run</sportType>
        <durationType>distance</durationType><workout>
        <IntervalsT Repeat="2" OnDuration="400" OffDuration="200" OnPower="1.0" OffPower="0.7">
            <textevent timeoffset="15" message="Relax your shoulders"/>
        </IntervalsT>
    </workout></workout_file>)xml"));
    ASSERT_EQ(rows.length(), 4);
    ASSERT_EQ(rows.at(0).textEvents.length(), 1);
    EXPECT_EQ(rows.at(0).textEvents.first().timeoffset, 15u);
}

void ZwiftWorkoutTestSuite::test_intervalsKeepTheCadenceOfEachPart() {
    const auto cadences = [](const QList<trainrow> &rows) {
        QList<int> out;
        for (const trainrow &row : rows)
            out.append(row.cadence);
        return out;
    };

    QByteArray xml = R"xml(<workout_file><sportType>bike</sportType><workout>
        <SteadyState Duration="60" Power="0.5" Cadence="90"/>
        <IntervalsT Repeat="2" OnDuration="30" OffDuration="60" OnPower="1.2" OffPower="0.5" Cadence="110" CadenceResting="85"/>
    </workout></workout_file>)xml";
    EXPECT_EQ(cadences(zwiftworkout::load(xml)), (QList<int>{90, 110, 85, 110, 85}));

    // Without CadenceResting there is no target for the rest
    xml.replace(" CadenceResting=\"85\"", "");
    EXPECT_EQ(cadences(zwiftworkout::load(xml)), (QList<int>{90, 110, -1, 110, -1}));

    xml.replace(" Cadence=\"110\"", "");
    EXPECT_EQ(cadences(zwiftworkout::load(xml)), (QList<int>{90, -1, -1, -1, -1}));

    const QString json = QStringLiteral(R"json({"sportType":"bike","workout":[{"type":"IntervalsT","Repeat":2,
        "OnDuration":30,"OffDuration":60,"OnPower":1.2,"OffPower":0.5,"Cadence":110,"CadenceResting":85}]})json");
    EXPECT_EQ(cadences(zwiftworkout::loadJSON(json)), (QList<int>{110, 85, 110, 85}));
}
