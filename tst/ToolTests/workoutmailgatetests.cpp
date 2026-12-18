#include <gtest/gtest.h>
#include "workoutmailgate.h"

TEST(WorkoutMailGate, LiveChartsDoNotConsumeFinalMail) {
    bool mailSent = false;
    EXPECT_EQ(requestWorkoutMail(false, mailSent), WorkoutMailRequest::WorkoutNotStopped);
    EXPECT_FALSE(mailSent);
    // Reopening the charts while paused is still not an end-of-workout event.
    EXPECT_EQ(requestWorkoutMail(false, mailSent), WorkoutMailRequest::WorkoutNotStopped);
    EXPECT_FALSE(mailSent);

    EXPECT_EQ(requestWorkoutMail(true, mailSent), WorkoutMailRequest::Accepted);
    EXPECT_TRUE(mailSent);
    // Chart image completion and the QML fallback can both request the final email.
    EXPECT_EQ(requestWorkoutMail(true, mailSent), WorkoutMailRequest::Duplicate);
    EXPECT_TRUE(mailSent);
}

TEST(WorkoutMailGate, FinalChartsCanSendWithoutEarlierLiveCharts) {
    bool mailSent = false;
    EXPECT_EQ(requestWorkoutMail(true, mailSent), WorkoutMailRequest::Accepted);
    EXPECT_EQ(requestWorkoutMail(true, mailSent), WorkoutMailRequest::Duplicate);
}

TEST(WorkoutMailGate, NewWorkoutResetAllowsAnotherFinalMail) {
    bool mailSent = false;
    EXPECT_EQ(requestWorkoutMail(true, mailSent), WorkoutMailRequest::Accepted);
    mailSent = false; // homeform::Start clears the flag when restarting after Stop.
    EXPECT_EQ(requestWorkoutMail(false, mailSent), WorkoutMailRequest::WorkoutNotStopped);
    EXPECT_FALSE(mailSent);
    EXPECT_EQ(requestWorkoutMail(true, mailSent), WorkoutMailRequest::Accepted);
}
