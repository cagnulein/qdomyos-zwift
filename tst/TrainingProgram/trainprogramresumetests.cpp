#include <QTemporaryDir>
#include <QThread>
#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "qzsettings.h"
#include "trainprogram.h"

// A training program goes on after a restart of QZ: trainprogram::state() before it, trainprogram::resume() after it
class TrainProgramResumeTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("Roberto Viola"), QStringLiteral("QDomyos-Zwift Training Program Resume")};
    bluetooth *manager = nullptr;
    QList<double> speeds;  // sent to the treadmill
    QList<int> powers;     // the same
    QList<QString> toasts; // the texts of the steps

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::fakedevice_treadmill, true);
        // the program runs although the belt of the fake treadmill stands
        settings.qsettings.setValue(QZSettings::continuous_moving, true);

        discoveryoptions options;
        options.startDiscovery = false;
        options.logs = false;
        manager = new bluetooth(options);
        manager->homeformLoaded = true;
        manager->deviceDiscovered(QBluetoothDeviceInfo(
            QBluetoothUuid(QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002")), QStringLiteral("ANY"), 0));
        ASSERT_NE(manager->device(), nullptr);
        ASSERT_EQ(TREADMILL, manager->device()->deviceType());
    }

    void TearDown() override {
        manager->restart();
        delete manager;
        settings.deactivate();
    }

    void listen(trainprogram &program) {
        speeds.clear();
        powers.clear();
        toasts.clear();
        QObject::connect(&program, &trainprogram::changeSpeed, [this](double speed) { speeds.append(speed); });
        QObject::connect(&program, &trainprogram::changePower, [this](int32_t power) { powers.append(power); });
        QObject::connect(&program, &trainprogram::toastRequest, [this](QString text) { toasts.append(text); });
    }

    static trainrow step(int seconds, double speed) {
        trainrow row;
        row.duration = QTime(0, 0, 0).addSecs(seconds);
        row.speed = speed;
        row.forcespeed = true;
        return row;
    }

    static QList<trainrow> threeSteps() { return {step(60, 8), step(60, 12), step(60, 10)}; }

    // the place 20 s into the second step
    static trainprogram::State secondStep(const QList<trainrow> &rows) {
        trainprogram::State s;
        s.rows = rows;
        s.loadedRows = rows;
        s.ticks = 80;
        s.currentStep = 1;
        s.stepElapsed = 20;
        return s;
    }
};

TEST_F(TrainProgramResumeTest, GoesOnFromTheStepItWasIn) {
    trainprogram before(threeSteps(), manager);
    before.restart();
    before.increaseElapsedTime(79);
    before.scheduler();
    const trainprogram::State place = before.state();
    ASSERT_EQ(1, place.currentStep);
    EXPECT_EQ(80, place.ticks);
    EXPECT_EQ(79, place.offset);

    trainprogram after(QList<trainrow>(), manager);
    listen(after);
    after.resume(place);
    EXPECT_TRUE(after.isStarted());
    EXPECT_TRUE(after.isHeld());
    EXPECT_EQ(1, after.currentRowIndex());
    EXPECT_EQ(QTime(0, 1, 40), after.remainingTime());

    // the workout waits for Start: nothing is sent, the place stays
    manager->device()->setPaused(true);
    after.scheduler();
    EXPECT_TRUE(speeds.isEmpty());
    EXPECT_EQ(80, after.state().ticks);

    // Start: the target of the interrupted step, once
    manager->device()->setPaused(false);
    after.scheduler();
    EXPECT_EQ(QList<double>{12}, speeds);
    EXPECT_FALSE(after.isHeld());
    EXPECT_EQ(1, after.currentRowIndex());
    after.scheduler();
    EXPECT_EQ(QList<double>{12}, speeds);
}

TEST_F(TrainProgramResumeTest, TheNextStepComesWhenItWouldHave) {
    trainprogram program(QList<trainrow>(), manager);
    listen(program);
    program.resume(secondStep(threeSteps()));
    program.scheduler();
    // the second step ends at 120; some seconds over: calls in a row look like a timer that is early to the scheduler
    program.increaseElapsedTime(45);
    program.scheduler();
    EXPECT_EQ(2, program.currentRowIndex());
    EXPECT_EQ((QList<double>{12, 10}), speeds);
}

TEST_F(TrainProgramResumeTest, TheFirstStepIsSentOnce) {
    trainprogram::State place;
    place.rows = place.loadedRows = threeSteps();
    trainprogram program(QList<trainrow>(), manager);
    listen(program);
    program.resume(place); // cut off before the first second of the program
    program.scheduler();
    EXPECT_EQ(0, program.currentRowIndex());
    EXPECT_EQ(QList<double>{8}, speeds);
}

TEST_F(TrainProgramResumeTest, TheOdometerOfTheWorkoutIsNotADistanceOfTheStep) {
    QList<trainrow> rows = threeSteps();
    rows[1].duration = QTime(0, 0, 0);
    rows[1].distance = 1.0;
    trainprogram::State place = secondStep(rows);
    place.currentStepDistance = 0.4;
    trainprogram program(QList<trainrow>(), manager);
    program.resume(place);

    // the totals of the interrupted workout come back after the program has been created
    metric::State distance;
    distance.value = 5;
    manager->device()->resumeWorkout({{QStringLiteral("distance"), distance}}, manager->device()->workoutCounters());
    ASSERT_NEAR(5, manager->device()->odometer(), 1e-6);

    program.scheduler();
    EXPECT_EQ(1, program.currentRowIndex());
    EXPECT_NEAR(0.4, program.state().currentStepDistance, 1e-6);
}

TEST_F(TrainProgramResumeTest, TheTimeOfTheStepGoesOn) {
    trainprogram program(QList<trainrow>(), manager);
    program.resume(secondStep(threeSteps()));
    EXPECT_EQ(20, program.state().stepElapsed);
    program.scheduler();
    EXPECT_NEAR(20, program.state().stepElapsed, 1);
}

TEST_F(TrainProgramResumeTest, TheWaitForStartIsNotAPartOfTheStep) {
    QList<trainrow> rows = threeSteps();
    rows[1].waitForLap = true; // its length is the time since it began
    trainprogram program(QList<trainrow>(), manager);
    listen(program);
    program.resume(secondStep(rows));
    manager->device()->setPaused(true);
    QThread::msleep(2100);
    program.scheduler();
    EXPECT_EQ(20, program.currentRowElapsedSeconds());
    EXPECT_EQ(20, program.state().stepElapsed) << "cut off once more before Start";
    EXPECT_TRUE(program.isHeld());

    manager->device()->setPaused(false);
    program.scheduler();
    EXPECT_EQ(QList<double>{12}, speeds);
    EXPECT_NEAR(20, program.currentRowElapsedSeconds(), 1);
    ASSERT_TRUE(program.advanceLapButtonStep());
    EXPECT_EQ(2, program.currentRowIndex());
    EXPECT_EQ((QList<double>{12, 10}), speeds);
}

TEST_F(TrainProgramResumeTest, LapBeforeStart) {
    QList<trainrow> rows = threeSteps();
    rows[1].waitForLap = true;
    trainprogram program(QList<trainrow>(), manager);
    program.resume(secondStep(rows));
    manager->device()->setPaused(true);
    QThread::msleep(2100);
    ASSERT_TRUE(program.advanceLapButtonStep());
    EXPECT_EQ(2, program.currentRowIndex());
    EXPECT_EQ(QTime(0, 0, 20), program.rows.at(1).duration);
    EXPECT_EQ(0, program.currentRowElapsedSeconds());
    EXPECT_TRUE(program.isHeld());
}

TEST_F(TrainProgramResumeTest, ATextAlreadyShownIsNotShownAgain) {
    QList<trainrow> rows = threeSteps();
    trainrow::TextEvent shown, next;
    shown.message = QStringLiteral("faster");
    next.timeoffset = 40;
    next.message = QStringLiteral("last seconds");
    rows[0].textEvents = {shown, next};
    trainprogram before(rows, manager);
    listen(before);
    before.restart();
    before.scheduler(); // the first call starts the step
    before.scheduler();
    ASSERT_EQ(QList<QString>{shown.message}, toasts);

    trainprogram after(QList<trainrow>(), manager);
    listen(after);
    after.resume(before.state());
    after.scheduler();
    EXPECT_TRUE(toasts.isEmpty());
}

// The time of a step runs in a pause too, but its texts wait for the end of the pause
TEST_F(TrainProgramResumeTest, ATextThatCameDueInAPauseIsShown) {
    QList<trainrow> rows = threeSteps();
    trainrow::TextEvent shown, due;
    shown.timeoffset = 5;
    shown.message = QStringLiteral("faster");
    due.timeoffset = 15;
    due.message = QStringLiteral("last seconds");
    rows[1].textEvents = {shown, due};
    trainprogram::State place = secondStep(rows); // 20 s into the step
    place.shownTextEvents = {QStringLiteral("1:0")};
    trainprogram program(QList<trainrow>(), manager);
    listen(program);
    program.resume(place);
    program.scheduler();
    EXPECT_EQ(QList<QString>{due.message}, toasts);
}

TEST_F(TrainProgramResumeTest, ThePowerTheUserAddedStays) {
    QList<trainrow> rows = threeSteps();
    for (trainrow &row : rows) {
        row.speed = -1;
        row.forcespeed = false;
        row.power = 200;
    }
    trainprogram before(rows, manager);
    before.restart();
    ASSERT_TRUE(before.adjustPowerOffsetForTrainingProgram(10));

    trainprogram after(QList<trainrow>(), manager);
    listen(after);
    after.resume(before.state());
    EXPECT_EQ(10, after.powerOffsetForTrainingProgram());
    after.scheduler();
    EXPECT_EQ(210, powers.value(0));
    ASSERT_TRUE(after.adjustPowerOffsetForTrainingProgram(5));
    EXPECT_EQ(215, after.currentRow().power);
    // the next workout with it starts from the program as it was opened
    after.restart();
    EXPECT_EQ(200, after.currentRow().power);
    EXPECT_FALSE(after.isHeld());
}

TEST_F(TrainProgramResumeTest, WithoutARunningProgramThereIsNoPlace) {
    trainprogram program(threeSteps(), manager);
    EXPECT_TRUE(program.state().isEmpty()) << "opened, not started";
    program.restart();
    EXPECT_FALSE(program.state().isEmpty());
    program.clearRows();
    EXPECT_TRUE(program.state().isEmpty()) << "stopped";

    // a place that is not in the program changes nothing
    trainprogram::State place = secondStep(threeSteps());
    place.currentStep = 3;
    trainprogram other(QList<trainrow>(), manager);
    other.resume(place);
    EXPECT_FALSE(other.isStarted());
    EXPECT_TRUE(other.rows.isEmpty());
}

TEST(TrainProgramStepsTest, ARampIsOneStep) {
    trainrow plain, rampStart, rampRest;
    rampRest.rampElapsed = QTime(0, 0, 1);
    const QList<trainrow> rows = {plain, rampStart, rampRest, rampRest, plain};
    EXPECT_EQ(3, trainprogram::logicalSteps(rows, rows.size()));
    EXPECT_EQ(2, trainprogram::logicalSteps(rows, 4));
    EXPECT_EQ(0, trainprogram::logicalSteps(rows, 0));
}

// Ramps: loadXML() splits an interval that goes gradually from one value to another into rows, compactRamps() gives the
// interval back to the Workout Editor
namespace {
QList<trainrow> savedAndLoaded(const trainrow &row, BLUETOOTH_TYPE type) {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("ramp.xml"));
    EXPECT_TRUE(trainprogram::saveXML(file, {row}, type));
    return trainprogram::loadXML(file, type);
}

// The rows follow each other without a gap and take the whole interval
void expectWholeInterval(const QList<trainrow> &rows, int seconds) {
    int elapsed = 0;
    for (const trainrow &row : rows) {
        const int length = QTime(0, 0, 0).secsTo(row.duration);
        EXPECT_GT(length, 0);
        EXPECT_EQ(elapsed, QTime(0, 0, 0).secsTo(row.rampElapsed));
        elapsed += length;
        EXPECT_EQ(seconds - elapsed, QTime(0, 0, 0).secsTo(row.rampDuration));
    }
    EXPECT_EQ(seconds, elapsed);
}
} // namespace

TEST(TrainProgramRampTest, ASpeedRampTakesItsWholeTime) {
    // 100 s in 60 steps of 0.1 km/h came out 61 s long
    for (int seconds : {1, 2, 45, 60, 61, 95, 100, 119, 180, 300}) {
        trainrow row;
        row.duration = QTime(0, 0, 0).addSecs(seconds);
        row.speed = 8;
        row.rampSpeedTo = 14;
        const QList<trainrow> rows = savedAndLoaded(row, TREADMILL);
        expectWholeInterval(rows, seconds);
        EXPECT_DOUBLE_EQ(8, rows.first().speed);
        EXPECT_TRUE(rows.first().forcespeed);
        if (seconds > 1) {
            EXPECT_DOUBLE_EQ(14, rows.last().speed);
        }
    }
}

TEST(TrainProgramRampTest, APowerRampIsSplitAsBefore) {
    trainrow row;
    row.duration = QTime(0, 2, 0);
    row.rampPowerFromOriginal = 100;
    row.rampPowerToOriginal = 200;
    QList<trainrow> rows = savedAndLoaded(row, BIKE);
    expectWholeInterval(rows, 120);
    ASSERT_EQ(100, rows.size());
    EXPECT_EQ(100, rows.first().power);
    EXPECT_EQ(199, rows.last().power);
    EXPECT_EQ(QTime(0, 0, 2), rows.at(4).duration); // the 20 s left over are spread

    // fewer seconds than watts: it was a second short
    row.duration = QTime(0, 0, 50);
    rows = savedAndLoaded(row, BIKE);
    expectWholeInterval(rows, 50);
    EXPECT_EQ(200, rows.last().power);
}

TEST(TrainProgramRampTest, SeveralTargetsRampInOneInterval) {
    trainrow row;
    row.duration = QTime(0, 5, 0);
    row.speed = 10;
    row.rampSpeedTo = 5;
    row.inclination = 6;
    row.rampInclinationTo = -1;
    const QList<trainrow> rows = savedAndLoaded(row, TREADMILL);
    expectWholeInterval(rows, 300); // the interval once, not once for each target
    EXPECT_DOUBLE_EQ(5, rows.last().speed);
    EXPECT_DOUBLE_EQ(-1, rows.last().inclination);
    for (int i = 1; i < rows.size(); i++) {
        EXPECT_LE(rows.at(i).speed, rows.at(i - 1).speed);
        EXPECT_LE(rows.at(i).inclination, rows.at(i - 1).inclination);
    }
}

TEST(TrainProgramRampTest, ResistanceAndCadenceGoByWholeNumbers) {
    trainrow row;
    row.duration = QTime(0, 1, 50);
    row.resistance = 15;
    row.rampResistanceTo = 25;
    QList<trainrow> rows = savedAndLoaded(row, BIKE);
    expectWholeInterval(rows, 110);
    ASSERT_EQ(11, rows.size()); // each level as long as the others
    for (int i = 0; i < rows.size(); i++) {
        EXPECT_EQ(15 + i, rows.at(i).resistance);
        EXPECT_EQ(QTime(0, 0, 10), rows.at(i).duration);
    }

    trainrow cadence;
    cadence.duration = QTime(0, 0, 30);
    cadence.cadence = 90;
    cadence.rampCadenceTo = 80;
    rows = savedAndLoaded(cadence, ROWING);
    expectWholeInterval(rows, 30);
    EXPECT_EQ(90, rows.first().cadence);
    EXPECT_EQ(80, rows.last().cadence);
}

TEST(TrainProgramRampTest, TheEditorGetsTheIntervalBack) {
    trainrow row;
    row.duration = QTime(0, 1, 40);
    row.speed = 6.5;
    row.rampSpeedTo = 10.2;
    row.inclination = 1;
    row.rampInclinationTo = 4.3;
    trainrow::TextEvent name, later;
    name.message = QStringLiteral("Warm up");
    later.timeoffset = 70;
    later.message = QStringLiteral("30 seconds left");
    row.textEvents = {name, later};
    trainrow plain;
    plain.duration = QTime(0, 1, 0);
    plain.speed = 10.2;
    trainrow power;
    power.duration = QTime(0, 0, 30);
    power.rampPowerFromOriginal = 0.5;
    power.rampPowerToOriginal = 0.75;
    power.rampIsFtpFraction = true;

    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("ramp.xml"));
    // the same ramp twice in a row stays two intervals
    ASSERT_TRUE(trainprogram::saveXML(file, {row, row, plain, power, power}, TREADMILL));
    const QList<trainrow> rows = trainprogram::compactRamps(trainprogram::loadXML(file, TREADMILL));
    ASSERT_EQ(5, rows.size());
    for (int i : {0, 1}) {
        EXPECT_EQ(row.duration, rows.at(i).duration);
        EXPECT_DOUBLE_EQ(6.5, rows.at(i).speed);
        EXPECT_DOUBLE_EQ(10.2, rows.at(i).rampSpeedTo);
        EXPECT_DOUBLE_EQ(1, rows.at(i).inclination);
        EXPECT_DOUBLE_EQ(4.3, rows.at(i).rampInclinationTo);
        ASSERT_EQ(2, rows.at(i).textEvents.size());
        EXPECT_EQ(0u, rows.at(i).textEvents.at(0).timeoffset);
        EXPECT_EQ(name.message, rows.at(i).textEvents.at(0).message);
        EXPECT_EQ(70u, rows.at(i).textEvents.at(1).timeoffset);
        EXPECT_EQ(later.message, rows.at(i).textEvents.at(1).message);
    }
    EXPECT_DOUBLE_EQ(-1, rows.at(2).rampSpeedTo);
    EXPECT_EQ(QTime(0, 0, 30), rows.at(4).duration);
    EXPECT_DOUBLE_EQ(0.75, rows.at(4).rampPowerToOriginal);
    EXPECT_TRUE(rows.at(4).rampIsFtpFraction);
}

TEST(TrainProgramRampTest, AnImportedPowerRampStaysAsItIs) {
    // a ZWO or ERG file: the watts of each second, without the ends
    QList<trainrow> rows;
    for (int i = 0; i < 5; i++) {
        trainrow row;
        row.duration = QTime(0, 0, 1);
        row.rampElapsed = QTime(0, 0, i);
        row.power = 100 + i * 3;
        rows.append(row);
    }
    EXPECT_EQ(5, trainprogram::compactRamps(rows).size());
}

TEST_F(TrainProgramResumeTest, ARampSendsOnlyWhatChanges) {
    trainrow ramp = step(60, 8);
    ramp.rampSpeedTo = 9;
    ramp.inclination = 2;
    trainrow next = step(60, 9);
    next.inclination = 2;
    QList<trainrow> rows = trainprogram::expandRamp(ramp, 200);
    const int rampRows = rows.size();
    ASSERT_GT(rampRows, 5);
    rows.append(next);

    trainprogram program(rows, manager);
    listen(program);
    int transitions = 0, intervals = 0;
    QObject::connect(&program, &trainprogram::intervalTransitionApplied, [&transitions]() { ++transitions; });
    QObject::connect(&program, &trainprogram::intervalStarted, [&intervals]() { ++intervals; });
    QList<double> inclinations;
    QObject::connect(&program, &trainprogram::changeInclination,
                     [&inclinations](double grade, double) { inclinations.append(grade); });
    program.restart();
    program.scheduler();
    EXPECT_EQ(QList<double>{8}, speeds);
    EXPECT_EQ(QList<double>{2}, inclinations);

    // the runner may have changed the incline by now: the next step of the speed does not bring it back
    program.increaseElapsedTime(20);
    program.scheduler();
    EXPECT_EQ(2, speeds.size());
    EXPECT_GT(speeds.last(), 8);
    EXPECT_EQ(QList<double>{2}, inclinations);

    // the next interval sends all its targets
    program.increaseElapsedTime(45);
    program.scheduler();
    EXPECT_EQ(rampRows, program.currentRowIndex());
    EXPECT_DOUBLE_EQ(9, speeds.last());
    EXPECT_EQ((QList<double>{2, 2}), inclinations);
    EXPECT_EQ(3, transitions);
    EXPECT_EQ(2, intervals);
}

TEST_F(TrainProgramResumeTest, AJumpIntoAnotherRampSendsAllItsTargets) {
    trainrow ramp = step(60, 8);
    ramp.rampSpeedTo = 9;
    ramp.inclination = 2;
    const QList<trainrow> one = trainprogram::expandRamp(ramp, 200);
    trainprogram program(one + one, manager);
    listen(program);
    int transitions = 0, intervals = 0;
    QObject::connect(&program, &trainprogram::intervalTransitionApplied, [&transitions]() { ++transitions; });
    QObject::connect(&program, &trainprogram::intervalStarted, [&intervals]() { ++intervals; });
    QList<double> inclinations;
    QObject::connect(&program, &trainprogram::changeInclination,
                     [&inclinations](double grade, double) { inclinations.append(grade); });
    program.restart();
    program.scheduler();
    program.increaseElapsedTime(90); // the timer stood: over the start of the second ramp
    program.scheduler();
    EXPECT_GT(program.currentRowIndex(), one.size());
    EXPECT_EQ((QList<double>{2, 2}), inclinations);
    EXPECT_EQ(2, transitions);
    EXPECT_EQ(2, intervals);
}

TEST_F(TrainProgramResumeTest, AnInclineRampSendsTheSpeedAgainWithoutAHeartZone) {
    // zonehr="0": homeform compensates the speed for a change of the incline, the next step sends it again
    trainrow ramp = step(60, 8);
    ramp.zoneHR = 0;
    ramp.inclination = 1;
    ramp.rampInclinationTo = 4;
    trainprogram program(trainprogram::expandRamp(ramp, 200), manager);
    listen(program);
    program.restart();
    program.scheduler();
    program.increaseElapsedTime(20);
    program.scheduler();
    EXPECT_EQ((QList<double>{8, 8}), speeds);
}

TEST_F(TrainProgramResumeTest, ARampWithoutInclineKeepsTheSpeedOfTheRunner) {
    trainrow ramp = step(60, 8);
    ramp.zoneHR = 0;
    ramp.cadence = 80;
    ramp.rampCadenceTo = 90;
    trainprogram program(trainprogram::expandRamp(ramp, 200), manager);
    listen(program);
    program.restart();
    program.scheduler();
    program.increaseElapsedTime(20);
    program.scheduler();
    EXPECT_GT(program.currentRowIndex(), 0);
    EXPECT_EQ(QList<double>{8}, speeds);
}
