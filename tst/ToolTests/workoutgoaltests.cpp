#include <gtest/gtest.h>

#include "homeform.h"
#include "workoutgoal.h"
#include <limits>

using namespace workoutgoal;

static QVariantMap distanceGoal(double goal, double done, const char *look = "left", int seconds = 1800) {
    return homeform::workoutGoalMap(QStringLiteral("distance"), goal, done, seconds, QStringLiteral("km"),
                                    QString::fromLatin1(look));
}

static QVariantMap timeGoal(int minutes, int seconds, const char *look = "left") {
    return homeform::workoutGoalMap(QStringLiteral("time"), minutes * 60, seconds, seconds, QStringLiteral("km"),
                                    QString::fromLatin1(look));
}

static std::string text(const QVariantMap &map, const char *key) {
    return map.value(QString::fromLatin1(key)).toString().toUtf8().constData();
}

TEST(WorkoutGoal, CountsWhatIsDoneAndLeft) {
    const Progress progress = at(20, 13.6);
    EXPECT_DOUBLE_EQ(13.6, progress.done);
    EXPECT_NEAR(6.4, progress.left, 1e-9);
    EXPECT_NEAR(0.68, progress.part, 1e-9);
    EXPECT_FALSE(progress.reached);

    EXPECT_TRUE(at(20, 20).reached);
    EXPECT_NEAR(1.1, at(20, 22).part, 1e-9);
    EXPECT_DOUBLE_EQ(0, at(20, 22).left);
}

TEST(WorkoutGoal, SmallStepsAddUpToTheGoal) {
    double km = 0;
    for (int i = 0; i < 5000; i++)
        km += 0.001;
    EXPECT_TRUE(at(5, km).reached);
}

TEST(WorkoutGoal, BadNumbersAreNoProgress) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(at(0, 5).reached);
    EXPECT_FALSE(at(-1, 5).reached);
    EXPECT_FALSE(at(nan, 5).reached);
    EXPECT_DOUBLE_EQ(0, at(5, nan).part);
    EXPECT_DOUBLE_EQ(0, at(5, -1).part);
}

TEST(WorkoutGoal, NothingLeftIsShownOnlyOnceReached) {
    EXPECT_DOUBLE_EQ(6.4, shownLeft(6.4));
    EXPECT_DOUBLE_EQ(6.4, shownLeft(6.31));
    EXPECT_DOUBLE_EQ(0.36, shownLeft(0.351));
    EXPECT_DOUBLE_EQ(0.01, shownLeft(0.0001));
    EXPECT_EQ(1, decimals(1));
    EXPECT_EQ(2, decimals(0.99));
}

TEST(WorkoutGoal, TheTimeToGoFollowsTheAverageSpeed) {
    // 13.6 km in 29:09, 6.4 km to go
    EXPECT_EQ(14, minutesToGo(at(20, 13.6), 1749));
    EXPECT_EQ(1, minutesToGo(at(5, 4.99), 1200));
    // nothing to count from
    EXPECT_EQ(-1, minutesToGo(at(20, 0.2), 59));
    EXPECT_EQ(-1, minutesToGo(at(20, 0), 600));
    EXPECT_EQ(-1, minutesToGo(at(1000, 0.02), 600));
    EXPECT_EQ(-1, minutesToGo(at(20, 21), 1749));
}

TEST(WorkoutGoal, IsReachedOnce) {
    EXPECT_TRUE(justReached(false, true, 1799, 1800));
    EXPECT_FALSE(justReached(true, true, 1800, 1801));
    EXPECT_FALSE(justReached(false, false, 1700, 1701));
    // the time without a connection comes all at once with the first packet after it
    EXPECT_TRUE(justReached(false, true, 1790, 1820));
    // a machine that has counted for a while when QZ connects
    EXPECT_FALSE(justReached(false, true, 0, 1900));
    // a new workout
    EXPECT_FALSE(justReached(false, true, 1900, 0));
}

TEST(WorkoutGoal, CaloriesThatGoDownAreNotReachedAgain) {
    // the heart rate is lost and comes back: the calories are counted another way in between
    bool stays = false;
    int messages = 0, seconds = 600;
    for (double kcal : {299.0, 301.0, 250.0, 302.0}) {
        const bool now = at(300, kcal).reached;
        messages += justReached(stays, now, seconds, seconds + 1) ? 1 : 0;
        stays = staysReached(stays, now, true, seconds, seconds + 1);
        seconds++;
    }
    EXPECT_EQ(1, messages);
    // another goal and a new workout begin anew
    EXPECT_FALSE(staysReached(true, false, false, 600, 601));
    EXPECT_FALSE(staysReached(true, false, true, 600, 0));
}

TEST(WorkoutGoal, TextsOfADistance) {
    const QVariantMap left = distanceGoal(20, 13.6);
    EXPECT_EQ("6.4", text(left, "value"));
    EXPECT_EQ("km left", text(left, "line"));
    EXPECT_EQ("13.6 of 20 km", text(left, "more"));
    EXPECT_EQ("about 14 min to go", text(left, "eta"));

    const QVariantMap done = distanceGoal(20, 13.6, "done");
    EXPECT_EQ("13.6", text(done, "value"));
    EXPECT_EQ("of 20 km", text(done, "line"));
    EXPECT_EQ("6.4 km left", text(done, "more"));

    // the two numbers add up to the goal, also when both are rounded
    const QVariantMap almost = distanceGoal(5, 4.655);
    EXPECT_EQ("0.35", text(almost, "value"));
    EXPECT_EQ("4.65 of 5 km", text(almost, "more"));
    EXPECT_EQ("42.2", text(distanceGoal(42.2, 0), "value"));
    EXPECT_EQ("0.0 of 42.2 km", text(distanceGoal(42.2, 0), "more"));
}

TEST(WorkoutGoal, TextsOfATime) {
    const QVariantMap left = timeGoal(30, 1050);
    EXPECT_EQ("12:30", text(left, "value"));
    EXPECT_EQ("left", text(left, "line"));
    EXPECT_EQ("17:30 of 30:00", text(left, "more"));
    EXPECT_EQ("", text(left, "eta"));
    EXPECT_EQ("1:15:00", text(timeGoal(90, 900), "value"));
    EXPECT_EQ("of 1:30:00", text(timeGoal(90, 900, "done"), "line"));
}

TEST(WorkoutGoal, ReachedShowsWhatIsDoneInEveryLook) {
    for (const char *look : {"left", "done", "ring"}) {
        const QVariantMap map = distanceGoal(20, 20.62, look);
        EXPECT_TRUE(map.value(QStringLiteral("reached")).toBool()) << look;
        EXPECT_EQ("20.6", text(map, "value")) << look;
        EXPECT_EQ("Goal reached", text(map, "line")) << look;
        EXPECT_EQ("of 20 km", text(map, "more")) << look;
        EXPECT_EQ("", text(map, "eta")) << look;
    }
    EXPECT_EQ("30:05", text(timeGoal(30, 1805), "value"));
}

TEST(WorkoutGoal, TextsOfCaloriesAndElevation) {
    const auto goal = [](const char *type, double amount, double done, const char *unit, const char *look = "left") {
        return homeform::workoutGoalMap(QString::fromLatin1(type), amount, done, 1200, QString::fromLatin1(unit),
                                        QString::fromLatin1(look));
    };
    const QVariantMap burned = goal("calories", 300, 180.4, "kcal");
    EXPECT_EQ("120", text(burned, "value"));
    EXPECT_EQ("kcal left", text(burned, "line"));
    EXPECT_EQ("180 of 300 kcal", text(burned, "more"));
    EXPECT_EQ("about 13 min to go", text(burned, "eta"));
    // not 0 before it is reached
    EXPECT_EQ("1", text(goal("calories", 300, 299.9, "kcal"), "value"));

    const QVariantMap climbed = goal("elevation", 300, 120.5, "m");
    EXPECT_EQ("180", text(climbed, "value"));
    EXPECT_EQ("m left", text(climbed, "line"));
    EXPECT_EQ("120 of 300 m", text(climbed, "more"));
    EXPECT_EQ("about 30 min to go", text(climbed, "eta"));
    EXPECT_EQ("180 m left", text(goal("elevation", 300, 120.5, "m", "done"), "more"));
    EXPECT_EQ("304", text(goal("elevation", 300, 304.2, "m"), "value"));
}

static QVariantMap offered(int kind, const char *goal, bool miles = false) {
    const QVariantMap stored{{QStringLiteral("distance"), 5.0},
                             {QStringLiteral("time"), 30},
                             {QStringLiteral("calories"), 300},
                             {QStringLiteral("elevation"), miles ? 1000 / 3.28084 : 300.0}};
    const QVariantMap options = homeform::workoutGoalOptionsFor(kind, miles, true, QStringLiteral("elevation"), stored);
    for (const QVariant &one : options.value(QStringLiteral("goals")).toList())
        if (one.toMap().value(QStringLiteral("type")).toString() == QLatin1String(goal))
            return one.toMap();
    return QVariantMap{{QStringLiteral("instead"), options.value(QStringLiteral("type"))}};
}

TEST(WorkoutGoal, EveryMachineHasItsNumbers) {
    const QString presets = QStringLiteral("presets"), step = QStringLiteral("step");
    EXPECT_EQ((QVariantList{5, 10, 20, 30}), offered(BIKE, "distance").value(presets).toList());
    EXPECT_DOUBLE_EQ(0.5, offered(ROWING, "distance").value(step).toDouble());
    EXPECT_DOUBLE_EQ(1, offered(TREADMILL, "distance").value(step).toDouble());
    for (int kind : {BIKE, TREADMILL, ROWING, ELLIPTICAL, JUMPROPE, STAIRCLIMBER, UNKNOWN}) {
        EXPECT_EQ((QVariantList{100, 200, 300, 500}), offered(kind, "calories").value(presets).toList()) << kind;
        EXPECT_DOUBLE_EQ(50, offered(kind, "calories").value(step).toDouble()) << kind;
    }
    EXPECT_EQ((QVariantList{100, 300, 500, 1000}), offered(BIKE, "elevation").value(presets).toList());
    for (int kind : {TREADMILL, ELLIPTICAL, STAIRCLIMBER, UNKNOWN})
        EXPECT_EQ((QVariantList{100, 200, 300, 500}), offered(kind, "elevation").value(presets).toList()) << kind;
    EXPECT_DOUBLE_EQ(50, offered(BIKE, "elevation").value(step).toDouble());

    const QVariantMap feet = offered(TREADMILL, "elevation", true);
    EXPECT_EQ("ft", text(feet, "unit"));
    EXPECT_EQ(1000, feet.value(QStringLiteral("amount")).toInt());
    EXPECT_DOUBLE_EQ(100, feet.value(step).toDouble());
}

TEST(WorkoutGoal, NoElevationWithoutAnIncline) {
    const QString elevation = QStringLiteral("elevation");
    EXPECT_EQ(QStringLiteral("distance"), homeform::workoutGoalTypeFor(ROWING, elevation));
    EXPECT_EQ(elevation, homeform::workoutGoalTypeFor(BIKE, elevation));
    EXPECT_EQ(QStringLiteral("calories"), homeform::workoutGoalTypeFor(ROWING, QStringLiteral("calories")));
    EXPECT_EQ(QStringLiteral("distance"), homeform::workoutGoalTypeFor(BIKE, QStringLiteral("other")));
    EXPECT_TRUE(offered(BIKE, "elevation").value(QStringLiteral("needsIncline")).toBool());
    EXPECT_FALSE(offered(STAIRCLIMBER, "elevation").value(QStringLiteral("needsIncline")).toBool());
    // the window then opens with the distance
    EXPECT_EQ("distance", text(offered(ROWING, "elevation"), "instead"));
    EXPECT_EQ("distance", text(offered(JUMPROPE, "elevation"), "instead"));
}

TEST(WorkoutGoal, TheWindowSaysWhatIsDoneAlready) {
    const auto done = [](const char *type, double amount, bool miles = false) {
        return std::string(homeform::workoutGoalDone(QString::fromLatin1(type), amount, miles).toUtf8().constData());
    };
    EXPECT_EQ("1.2 km", done("distance", 1.29));
    EXPECT_EQ("2 km", done("distance", 2.04));
    EXPECT_EQ("1.2 mi", done("distance", 2, true));
    EXPECT_EQ("7 min", done("time", 479));
    EXPECT_EQ("80 kcal", done("calories", 80.9));
    EXPECT_EQ("32 ft", done("elevation", 10, true));
    // nothing yet: no line
    EXPECT_EQ("", done("distance", 0.09));
    EXPECT_EQ("", done("time", 59));
    EXPECT_EQ("", done("elevation", 0));
    EXPECT_EQ("", text(offered(BIKE, "distance"), "done"));

    const QVariantMap now{{QStringLiteral("distance"), 1.29},
                          {QStringLiteral("time"), 479},
                          {QStringLiteral("calories"), 80.9},
                          {QStringLiteral("elevation"), 12.5}};
    const QVariantList goals = homeform::workoutGoalOptionsFor(BIKE, false, true, QStringLiteral("time"), QVariantMap(), now)
                                   .value(QStringLiteral("goals"))
                                   .toList();
    ASSERT_EQ(4, goals.size());
    EXPECT_EQ("1.2 km", text(goals.at(0).toMap(), "done"));
    EXPECT_EQ("7 min", text(goals.at(1).toMap(), "done"));
    EXPECT_EQ("80 kcal", text(goals.at(2).toMap(), "done"));
    EXPECT_EQ("12 m", text(goals.at(3).toMap(), "done"));
}

TEST(WorkoutGoal, TheTileTakesTheWholeWidthUntilItIsSet) {
    const QString name = QStringLiteral("workout_goal");
    EXPECT_EQ(QSizeF(2, 1), homeform::tileCells(QString(), name));
    // one cell is not the default here: it is stored
    const QString one = homeform::tileSizesWith(QStringLiteral("watt:2x2"), name, QSizeF(1, 1));
    EXPECT_EQ(QStringLiteral("watt:2x2,workout_goal:1x1"), one);
    EXPECT_EQ(QSizeF(1, 1), homeform::tileCells(one, name));
    EXPECT_EQ(QStringLiteral("watt:2x2"), homeform::tileSizesWith(one, name, QSizeF(2, 1)));
}
