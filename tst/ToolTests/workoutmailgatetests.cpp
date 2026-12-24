#include <gtest/gtest.h>
#include "workoutmailgate.h"

TEST(WorkoutMailGate, FirstFinalMailRequestSetsFlag) {
    bool mailSent = false;
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Accepted);
    EXPECT_TRUE(mailSent);
}

TEST(WorkoutMailGate, DuplicateFinalMailRequestsAreIgnored) {
    bool mailSent = false;
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Accepted);
    // Chart image completion and the QML fallback can both request the final email.
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Duplicate);
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Duplicate);
    EXPECT_TRUE(mailSent);
}

TEST(WorkoutMailGate, NewWorkoutResetAllowsAnotherFinalMail) {
    bool mailSent = false;
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Accepted);
    mailSent = false; // homeform::Start clears the flag when restarting after Stop.
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Accepted);
    EXPECT_TRUE(mailSent);
    EXPECT_EQ(requestWorkoutMail(mailSent), WorkoutMailRequest::Duplicate);
}
