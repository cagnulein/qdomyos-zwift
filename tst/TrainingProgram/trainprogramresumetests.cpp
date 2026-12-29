#include <QThread>
#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "qzsettings.h"
#include "trainprogram.h"
#include "zwiftworkout.h"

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

    // Exercise the real scheduler and its lap signal at a boundary, using the
    // same state/clock seam as the existing resume tests. No wall-clock wait
    // for a long warm-up or a treadmill odometer simulation is necessary.
    void expectAutoLapAtBoundary(const QList<trainrow> &rows, int completed, bool expected) {
        SCOPED_TRACE(completed);
        ASSERT_LT(completed + 1, rows.size());
        trainprogram::State place;
        place.rows = place.loadedRows = rows;
        place.currentStep = completed;
        for (int i = 0; i <= completed; ++i)
            place.ticks += QTime(0, 0, 0).secsTo(rows.at(i).duration);
        place.stepElapsed = QTime(0, 0, 0).secsTo(rows.at(completed).duration);
        if (rows.at(completed).distance > 0)
            place.currentStepDistance = rows.at(completed).distance;

        trainprogram program(QList<trainrow>(), manager);
        QList<int> laps;
        QObject::connect(&program, &trainprogram::lap, [&] { laps.append(program.currentRowIndex()); });
        program.resume(place);
        program.scheduler();
        ASSERT_EQ(completed + 1, program.currentRowIndex());
        EXPECT_EQ(expected ? QList<int>{completed} : QList<int>{}, laps);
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


TEST_F(TrainProgramResumeTest, AutoLapAtRunningWarmupBoundaryAndMixedIntervals) {
    settings.qsettings.setValue(QZSettings::trainprogram_auto_lap_on_segment, true);
    // Reconstruct the reported workout structure: a three-mile progression
    // represented by a time-exported warmup, followed by eight sets of
    // 30 s uphill, 1/16 mi jog, 75 s uphill, 0.14 mi walk, and a 2 mi cooldown.
    // The user's actual ZWO was not available.
    QList<trainrow> rows = zwiftworkout::load(QByteArray(R"xml(
        <workout_file><sportType>run</sportType><durationType>time</durationType>
        <workout><Warmup Duration="1625" PowerLow="0.85" PowerHigh="0.99"
                         Pace="2" Incline="0.005"/></workout></workout_file>)xml"));
    ASSERT_GT(rows.size(), 1);
    const int warmupRows = rows.size();
    ASSERT_GT(QTime(0, 0, 0).secsTo(rows.last().rampDuration), 0);
    ASSERT_GT(QTime(0, 0, 0).secsTo(rows.last().rampElapsed), 0);

    auto distanceStep = [](double miles, double speed, double incline) {
        trainrow row = step(0, speed);
        row.distance = miles * 1.609344;
        row.inclination = incline;
        return row;
    };
    for (int repeat = 0; repeat < 8; ++repeat) {
        trainrow uphill = step(30, 60 * 1.609344 / 8.0);
        uphill.inclination = 5;
        rows.append(uphill);
        rows.append(distanceStep(0.0625, 60 * 1.609344 / (9 + 31.0 / 60), 1));
        uphill = step(75, 60 * 1.609344 / (8 + 57.0 / 60));
        uphill.inclination = 5;
        rows.append(uphill);
        rows.append(distanceStep(0.14, 60 * 1.609344 / 20, 1));
    }
    rows.append(distanceStep(2, 60 * 1.609344 / (9 + 14.0 / 60), 0.5));

    // No false laps inside the ramp, one at the end, and one at each
    // succeeding time/distance interval, including the last recovery.
    for (int i = 0; i < warmupRows - 1; ++i)
        expectAutoLapAtBoundary(rows, i, false);
    for (int i = warmupRows - 1; i < rows.size() - 1; ++i)
        expectAutoLapAtBoundary(rows, i, true);

    settings.qsettings.setValue(QZSettings::trainprogram_auto_lap_on_segment, false);
    expectAutoLapAtBoundary(rows, warmupRows - 1, false);
    expectAutoLapAtBoundary(rows, warmupRows, false);
    expectAutoLapAtBoundary(rows, warmupRows + 1, false);
}

TEST_F(TrainProgramResumeTest, AutoLapAtConsecutivePowerRampsAndPlainSteps) {
    settings.qsettings.setValue(QZSettings::trainprogram_auto_lap_on_segment, true);
    const auto rows = zwiftworkout::load(QByteArray(R"xml(
        <workout_file><sportType>bike</sportType><workout>
        <Warmup Duration="3" PowerLow="0.5" PowerHigh="0.75"/>
        <Ramp Duration="3" PowerLow="0.75" PowerHigh="1.0"/>
        <SteadyState Duration="30" Power="1.0"/>
        <Cooldown Duration="3" PowerLow="0.7" PowerHigh="0.4"/>
        </workout></workout_file>)xml"));
    ASSERT_EQ(rows.size(), 10);
    for (int i = 0; i < rows.size() - 1; ++i)
        expectAutoLapAtBoundary(rows, i, i == 2 || i == 5 || i == 6);

    // Non-ramp steps retain their existing lap behavior.
    expectAutoLapAtBoundary(threeSteps(), 0, true);
    expectAutoLapAtBoundary(threeSteps(), 1, true);
}
