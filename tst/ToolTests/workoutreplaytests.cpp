#include <gtest/gtest.h>

#include <QTemporaryDir>
#include <fstream>

#include "Tools/testsettings.h"
#include "devices/fakebike/fakebike.h"
#include "devices/fakerower/fakerower.h"
#include "fit_encode.hpp"
#include "fit_event_mesg.hpp"
#include "fit_file_id_mesg.hpp"
#include "fit_record_mesg.hpp"
#include "fit_session_mesg.hpp"
#include "qzclock.h"
#include "qzsettings.h"
#include "workoutreplay.h"

namespace {

using Sample = WorkoutReplay::Sample;
const FIT_DATE_TIME START = 1000000000;

fit::RecordMesg record(int second, int watt, int cadence, int heart, double metersPerSecond = -1) {
    fit::RecordMesg r;
    r.SetTimestamp(START + second);
    if (watt >= 0)
        r.SetPower(FIT_UINT16(watt));
    if (cadence >= 0)
        r.SetCadence(FIT_UINT8(cadence));
    if (heart >= 0)
        r.SetHeartRate(FIT_UINT8(heart));
    if (metersPerSecond >= 0)
        r.SetEnhancedSpeed(FIT_FLOAT32(metersPerSecond));
    return r;
}

fit::EventMesg timer(int second, FIT_EVENT_TYPE type) {
    fit::EventMesg e;
    e.SetTimestamp(START + second);
    e.SetEvent(FIT_EVENT_TIMER);
    e.SetEventType(type);
    return e;
}

const qint64 CLOCK_START = 1700000000000;

// An update() that takes time: 4 ms go by at each look at the power, on the clock of the test
template <class Device> class SlowDevice : public Device {
  public:
    SlowDevice() : Device(true, true, true) {}
    uint16_t watts() override {
        QZClock::simulate(QZClock::simulatedMs() + 4);
        return uint16_t(this->m_watt.value());
    }
    double kcal() { return this->KCal.value(); }
    // 50 updates, one every 200 ms: 10 s
    void run10Seconds() {
        for (int i = 1; i <= 50; i++) {
            QZClock::simulate(CLOCK_START + i * 200);
            ASSERT_TRUE(QMetaObject::invokeMethod(this, "update", Qt::DirectConnection));
        }
    }
};

} // namespace

class WorkoutReplayTests : public testing::Test {
  protected:
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        ASSERT_TRUE(dir.isValid());
        reset();
    }
    void TearDown() override {
        QZClock::useRealTime();
        reset();
        settings.qsettings.clear();
        settings.deactivate();
    }
    // the replay is one for the whole app
    void reset() {
        Sample s;
        replay->stop();
        replay->next(0, true, &s);
        replay->newSession();
    }
    QString write(FIT_SPORT sport, const QList<fit::Mesg> &messages) {
        const QString path = dir.filePath(QStringLiteral("My ride.fit"));
        std::fstream file(path.toLocal8Bit().constData(),
                          std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
        fit::Encode encode(fit::ProtocolVersion::V20);
        encode.Open(file);
        fit::FileIdMesg id;
        id.SetType(FIT_FILE_ACTIVITY);
        encode.Write(id);
        for (const fit::Mesg &m : messages)
            encode.Write(m);
        fit::SessionMesg session;
        session.SetSport(sport);
        encode.Write(session);
        encode.Close();
        return path;
    }
    WorkoutReplay::LoadResult load(const QString &path, WorkoutReplay::Kind expected = WorkoutReplay::KIND_BIKE) {
        kind = WorkoutReplay::KIND_NONE;
        return replay->load(path, expected, &kind);
    }

    TestSettings settings{"Roberto Viola", "QDomyos-Zwift Testing"};
    QTemporaryDir dir;
    WorkoutReplay *replay = WorkoutReplay::instance();
    WorkoutReplay::Kind kind = WorkoutReplay::KIND_NONE;
    Sample s;
};

TEST_F(WorkoutReplayTests, SecondsOfTheFileComeOneByOne) {
    ASSERT_EQ(load(write(FIT_SPORT_CYCLING, {record(0, 100, 80, 120), record(1, 150, 85, 121), record(2, 200, 90, 122)})),
              WorkoutReplay::LOADED);
    EXPECT_EQ(kind, WorkoutReplay::KIND_BIKE);
    EXPECT_EQ(replay->summary(), QStringLiteral("My ride, 0:03"));

    EXPECT_EQ(replay->next(200, false, &s), WorkoutReplay::RUNNING);
    EXPECT_EQ(s.watt, 100);
    EXPECT_EQ(replay->next(1000, false, &s), WorkoutReplay::RUNNING);
    EXPECT_EQ(s.watt, 150);
    EXPECT_EQ(s.cadence, 85);
    EXPECT_EQ(s.heart, 121);
    EXPECT_LT(s.speed, 0); // not in the file
    // a pause of the workout does not move the replay
    replay->next(5000, true, &s);
    EXPECT_EQ(replay->positionSec(), 1);
    EXPECT_EQ(replay->next(1000, false, &s), WorkoutReplay::RUNNING);
    EXPECT_EQ(s.watt, 200);
    // the end is reported once, with the heart rate to clear
    EXPECT_EQ(replay->next(1000, false, &s), WorkoutReplay::FINISHED_NOW);
    EXPECT_TRUE(s.clearHeart);
    EXPECT_FALSE(replay->heartFromFile());
    EXPECT_EQ(replay->next(1000, false, &s), WorkoutReplay::INACTIVE);
}

TEST_F(WorkoutReplayTests, AFileOfAnotherKindDoesNotStopTheRunningReplay) {
    ASSERT_EQ(load(write(FIT_SPORT_CYCLING, {record(0, 100, 80, 120), record(1, 150, 85, 121)})), WorkoutReplay::LOADED);
    replay->next(200, false, &s);
    const QString rowing = write(FIT_SPORT_ROWING, {record(0, 120, 24, 130), record(1, 120, 24, 130)});
    EXPECT_EQ(load(rowing), WorkoutReplay::WRONG_KIND);
    EXPECT_EQ(kind, WorkoutReplay::KIND_ROWER);
    EXPECT_EQ(replay->next(200, false, &s), WorkoutReplay::RUNNING);
    EXPECT_EQ(s.watt, 100);
}

TEST_F(WorkoutReplayTests, AFileThatCannotBeReplayedIsRefused) {
    EXPECT_EQ(load(dir.filePath(QStringLiteral("missing.fit"))), WorkoutReplay::UNREADABLE);
    EXPECT_EQ(load(write(FIT_SPORT_CYCLING, {})), WorkoutReplay::UNREADABLE);
    QFile text(dir.filePath(QStringLiteral("text.fit")));
    ASSERT_TRUE(text.open(QFile::WriteOnly));
    text.write("this is not a FIT file, only a few words");
    text.close();
    EXPECT_EQ(load(text.fileName()), WorkoutReplay::UNREADABLE);
    EXPECT_FALSE(replay->active());
}

// fit_save_clicked() of homeform does not upload a marked workout
TEST_F(WorkoutReplayTests, TheWorkoutOfAReplayIsMarkedUntilTheNextOne) {
    ASSERT_EQ(load(write(FIT_SPORT_CYCLING, {record(0, 100, 80, 120), record(1, 150, 85, 121)})), WorkoutReplay::LOADED);
    replay->next(200, true, &s);
    EXPECT_FALSE(replay->usedInSession()); // chosen, but not a second of it is in the workout
    replay->newSession();
    replay->next(200, false, &s);
    EXPECT_TRUE(replay->usedInSession());
    replay->stop();
    EXPECT_EQ(replay->next(200, true, &s), WorkoutReplay::STOPPED_NOW);
    EXPECT_TRUE(replay->usedInSession());
    replay->newSession();
    EXPECT_FALSE(replay->usedInSession());
}

TEST_F(WorkoutReplayTests, APauseOfTheFileIsCut) {
    ASSERT_EQ(load(write(FIT_SPORT_CYCLING,
                         {record(0, 100, 80, 120), record(1, 100, 80, 120), timer(1, FIT_EVENT_TYPE_STOP_ALL),
                          timer(601, FIT_EVENT_TYPE_START), record(602, 200, 90, 130), record(603, 200, 90, 130)})),
              WorkoutReplay::LOADED);
    EXPECT_EQ(replay->durationSec(), 4);
}

TEST_F(WorkoutReplayTests, WithoutTimerEventsOnlyALongGapIsAPause) {
    // smart recording: a point every few seconds stays, a gap of 10 minutes does not
    EXPECT_EQ(WorkoutReplay::timeline({0, 7, 15, 615}, {}), (QVector<double>{0, 7, 15, 16}));
    // the only event is the stop at the end
    EXPECT_EQ(WorkoutReplay::timeline({0, 1, 601, 602}, {{602, 1000000}}), (QVector<double>{0, 1, 2, 3}));
    // a clock that went back
    EXPECT_EQ(WorkoutReplay::timeline({10, 5, 6}, {}), (QVector<double>{0, 0, 1}));
}

TEST_F(WorkoutReplayTests, ARestOfARowingFileHasNoPower) {
    QVector<Sample> samples(20);
    QVector<double> time, distances;
    for (int i = 0; i < samples.size(); i++) {
        samples[i].watt = 120;
        samples[i].cadence = i == 12 ? 55 : 22; // the first stroke after the rest
        samples[i].heart = 140;
        samples[i].speed = 12;
        time.append(i);
        distances.append(i < 4 ? i * 3 : i < 12 ? 12 : 12 + (i - 11) * 3); // stands from 4 to 11
    }
    EXPECT_EQ(WorkoutReplay::markRowingRests(samples, time, distances), 7);
    EXPECT_EQ(samples.at(4).watt, 120); // the last stroke
    EXPECT_EQ(samples.at(5).watt, 0);
    EXPECT_EQ(samples.at(11).cadence, 0);
    EXPECT_EQ(samples.at(11).heart, 140);
    EXPECT_EQ(samples.at(12).watt, 120);
    EXPECT_EQ(samples.at(12).cadence, 22);
}

TEST_F(WorkoutReplayTests, ARowingFileWithoutPowerGetsItFromTheSpeed) {
    ASSERT_EQ(load(write(FIT_SPORT_ROWING, {record(0, -1, 24, -1, 4.0), record(1, -1, 24, -1, 4.0)}),
                   WorkoutReplay::KIND_ROWER),
              WorkoutReplay::LOADED);
    replay->next(200, false, &s);
    EXPECT_NEAR(s.watt, 2.8 * 4 * 4 * 4, 0.5);
    EXPECT_NEAR(s.speed, 14.4, 0.1);
}

TEST_F(WorkoutReplayTests, TheFakeBikeGivesTheValuesOfTheFile) {
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("My belt"));
    settings.qsettings.setValue(QZSettings::watt_gain, 1.5); // the file has it already
    settings.qsettings.setValue(QZSettings::speed_gain, 1.5);
    fakebike bike(true, true, true);
    // the first update of a new device only starts its clock, the power stays 0
    ASSERT_TRUE(QMetaObject::invokeMethod(&bike, "update", Qt::DirectConnection));
    ASSERT_EQ(load(write(FIT_SPORT_CYCLING, {record(0, 210, 88, 133, 9.0), record(60, 210, 88, 133, 9.0)})),
              WorkoutReplay::LOADED);
    bike.setPaused(false);
    bike.changePower(90); // a request of the app on the virtual device
    ASSERT_TRUE(QMetaObject::invokeMethod(&bike, "update", Qt::DirectConnection));
    EXPECT_EQ(bike.wattsMetric().value(), 210);
    EXPECT_EQ(bike.currentCadence().value(), 88);
    EXPECT_NEAR(bike.currentSpeed().value(), 32.4, 0.1);
    EXPECT_EQ(bike.currentHeart().value(), 133);
    // the sensors do not overwrite the file
    bike.heartRate(99);
    bike.cadenceSensor(0);
    bike.powerSensor(0);
    EXPECT_EQ(bike.currentHeart().value(), 133);
    EXPECT_EQ(bike.currentCadence().value(), 88);
    EXPECT_EQ(bike.wattsMetric().value(), 210);

    settings.qsettings.setValue(QZSettings::watt_gain, 1.0);
    replay->stop();
    ASSERT_TRUE(QMetaObject::invokeMethod(&bike, "update", Qt::DirectConnection));
    EXPECT_EQ(bike.wattsMetric().value(), 0);
    EXPECT_EQ(bike.currentHeart().value(), 0);
    bike.heartRate(99);
    EXPECT_EQ(bike.currentHeart().value(), 99);
    // and the request of the app drives the bike again
    ASSERT_TRUE(QMetaObject::invokeMethod(&bike, "update", Qt::DirectConnection));
    EXPECT_NEAR(bike.wattsMetric().value(), 90, 90 * 0.21);
}

TEST_F(WorkoutReplayTests, TheFakeRowerGivesTheValuesOfTheFile) {
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("My belt"));
    fakerower rower(true, true, true);
    ASSERT_EQ(load(write(FIT_SPORT_ROWING, {record(0, 150, 26, 141, 3.5), record(60, 150, 26, 141, 3.5)}),
                   WorkoutReplay::KIND_ROWER),
              WorkoutReplay::LOADED);
    rower.setPaused(false);
    ASSERT_TRUE(QMetaObject::invokeMethod(&rower, "update", Qt::DirectConnection));
    EXPECT_EQ(rower.wattsMetric().value(), 150);
    EXPECT_EQ(rower.currentCadence().value(), 26);
    EXPECT_NEAR(rower.currentSpeed().value(), 12.6, 0.1);
    EXPECT_EQ(rower.currentHeart().value(), 141);
}

// the time update() itself takes is neither lost nor counted twice
TEST_F(WorkoutReplayTests, TheReplayOnTheFakeBikeKeepsTheTimeOfTheClock) {
    ASSERT_EQ(load(write(FIT_SPORT_CYCLING, {record(0, 200, 90, -1, 10.0), record(60, 200, 90, -1, 10.0)})),
              WorkoutReplay::LOADED);
    QZClock::simulate(CLOCK_START);
    SlowDevice<fakebike> bike;
    bike.setPaused(false);
    bike.run10Seconds();
    EXPECT_EQ(replay->positionSec(), 10);
    EXPECT_NEAR(bike.currentDistance().value(), 0.1, 0.0001); // 10 s at 10 m/s
    EXPECT_NEAR(bike.kcal(), metric::cyclingCaloriesPerMinute(200, QZSettings::default_weight) / 6, 0.001);
}

TEST_F(WorkoutReplayTests, TheReplayOnTheFakeRowerKeepsTheTimeOfTheClock) {
    ASSERT_EQ(load(write(FIT_SPORT_ROWING, {record(0, 150, 24, -1, 4.0), record(60, 150, 24, -1, 4.0)}),
                   WorkoutReplay::KIND_ROWER),
              WorkoutReplay::LOADED);
    QZClock::simulate(CLOCK_START);
    SlowDevice<fakerower> rower;
    rower.setPaused(false);
    rower.run10Seconds();
    EXPECT_EQ(replay->positionSec(), 10);
    EXPECT_NEAR(rower.currentDistance().value(), 0.04, 0.0001); // 10 s at 4 m/s
}
