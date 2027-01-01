#ifndef WORKOUTGOAL_H
#define WORKOUTGOAL_H

#include <QString>
#include <QtGlobal>
#include <cmath>

// The goal of the workout: a distance, a time, calories or elevation gain, chosen in WorkoutGoalPopup.qml and shown on the
// Goal tile. For display only, it never controls the machine
namespace workoutgoal {

constexpr double minimumDistance = 0.1;
constexpr double maximumDistance = 1000;
constexpr int minimumMinutes = 1;
constexpr int maximumMinutes = 1439;
// of calories and of elevation gain, in metres or feet as it is shown
constexpr int minimumWhole = 1;
constexpr int maximumWhole = 30000;

struct Progress {
    double done = 0;
    double left = 0;
    // 0 - 1, more once the goal is behind
    double part = 0;
    bool reached = false;
};

inline Progress at(double goal, double done) {
    Progress progress;
    if (!std::isfinite(goal) || goal <= 0)
        return progress;
    progress.done = std::isfinite(done) ? qMax(0.0, done) : 0;
    progress.left = qMax(0.0, goal - progress.done);
    // 5 km counted by small steps may be a hair less than 5
    progress.reached = progress.left < 1e-6;
    progress.part = progress.reached ? qMax(1.0, progress.done / goal) : progress.done / goal;
    return progress;
}

// What is left of a distance, never less than it is: "6.4", under one unit "0.36". Not "0.00" before the goal is reached
inline double shownLeft(double left) {
    const double steps = left < 1 ? 100 : 10;
    return std::ceil(left * steps - 1e-6) / steps;
}

inline int decimals(double left) { return left < 1 ? 2 : 1; }

// Calories and elevation gain are shown without decimals
inline bool isWhole(const QString &type) { return type == QLatin1String("calories") || type == QLatin1String("elevation"); }

// Minutes to the goal at the average speed so far, at least 1. -1 in the first minute and while there is nothing to count from
inline int minutesToGo(const Progress &progress, int seconds) {
    if (progress.reached || seconds < 60 || progress.done < 0.01)
        return -1;
    const double minutes = progress.left / progress.done * seconds / 60.0;
    return minutes > maximumMinutes ? -1 : qMax(1, qRound(minutes));
}

// The goal was reached since the last look. Not with the first numbers of a machine, which may have counted before QZ came
inline bool justReached(bool before, bool now, int secondsBefore, int seconds) {
    return now && !before && secondsBefore > 0 && seconds >= secondsBefore;
}

// For justReached() of the next look: the goal stays reached until another goal or a new workout. Calories may go down and up
// again: they are counted from the heart rate only while there is one
inline bool staysReached(bool before, bool now, bool sameGoal, int secondsBefore, int seconds) {
    return now || (before && sameGoal && seconds >= secondsBefore);
}

} // namespace workoutgoal

#endif // WORKOUTGOAL_H
