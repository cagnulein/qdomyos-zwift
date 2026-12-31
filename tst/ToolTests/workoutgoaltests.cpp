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

TEST(WorkoutGoal, TheTileTakesTheWholeWidthUntilItIsSet) {
    const QString name = QStringLiteral("workout_goal");
    EXPECT_EQ(QSizeF(2, 1), homeform::tileCells(QString(), name));
    // one cell is not the default here: it is stored
    const QString one = homeform::tileSizesWith(QStringLiteral("watt:2x2"), name, QSizeF(1, 1));
    EXPECT_EQ(QStringLiteral("watt:2x2,workout_goal:1x1"), one);
    EXPECT_EQ(QSizeF(1, 1), homeform::tileCells(one, name));
    EXPECT_EQ(QStringLiteral("watt:2x2"), homeform::tileSizesWith(one, name, QSizeF(2, 1)));
}
