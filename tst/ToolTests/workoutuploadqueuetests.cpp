#include <gtest/gtest.h>

#include "workoutuploadqueue.h"

static WorkoutUpload workout(const QString &file, const QString &name = QString()) {
    WorkoutUpload w;
    w.file = file;
    w.activityName = name;
    return w;
}

TEST(WorkoutUploadQueue, TwoWorkoutsSavedBeforeTheFirstAnswer) {
    WorkoutUploadQueue queue;
    EXPECT_TRUE(queue.add(workout("first.fit", "Climb")));
    // the open question stays about the first workout
    EXPECT_FALSE(queue.add(workout("second.fit", "Sprint")));
    EXPECT_EQ(queue.first().file, QString("first.fit"));

    WorkoutUpload answered;
    ASSERT_TRUE(queue.take(answered));
    EXPECT_EQ(answered.file, QString("first.fit"));
    EXPECT_EQ(answered.activityName, QString("Climb"));

    ASSERT_TRUE(queue.finish());
    EXPECT_EQ(queue.first().file, QString("second.fit"));
    ASSERT_TRUE(queue.take(answered));
    EXPECT_EQ(answered.file, QString("second.fit"));
    EXPECT_EQ(answered.activityName, QString("Sprint"));
    EXPECT_FALSE(queue.finish());
}

TEST(WorkoutUploadQueue, WorkoutSavedDuringAnUploadWaitsForItsEnd) {
    WorkoutUploadQueue queue;
    WorkoutUpload answered;
    queue.add(workout("first.fit"));
    ASSERT_TRUE(queue.take(answered));

    EXPECT_FALSE(queue.add(workout("second.fit")));
    // no question is open: an answer now would be about nothing
    EXPECT_FALSE(queue.take(answered));
    EXPECT_EQ(answered.file, QString("first.fit"));

    EXPECT_TRUE(queue.finish());
    EXPECT_EQ(queue.first().file, QString("second.fit"));
}

TEST(WorkoutUploadQueue, SecondAnswerToOneQuestionIsIgnored) {
    WorkoutUploadQueue queue;
    WorkoutUpload answered;
    EXPECT_FALSE(queue.take(answered));
    queue.add(workout("first.fit"));
    ASSERT_TRUE(queue.take(answered));
    EXPECT_FALSE(queue.finish());
    EXPECT_FALSE(queue.take(answered));

    // the next workout is asked about at once
    EXPECT_TRUE(queue.add(workout("second.fit")));
}

TEST(WorkoutUploadQueue, ClearedWhenNoServiceIsLeft) {
    WorkoutUploadQueue queue;
    WorkoutUpload answered;
    queue.add(workout("first.fit"));
    queue.add(workout("second.fit"));
    queue.clear();
    EXPECT_FALSE(queue.take(answered));
    EXPECT_TRUE(queue.add(workout("third.fit")));
}
