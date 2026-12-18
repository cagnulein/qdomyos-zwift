#ifndef WORKOUTMAILGATE_H
#define WORKOUTMAILGATE_H

enum class WorkoutMailRequest { WorkoutNotStopped, Duplicate, Accepted };

// Opening the charts (including while paused) must not consume the end-of-workout mail.
inline WorkoutMailRequest requestWorkoutMail(bool stopped, bool &mailSent) {
    if (!stopped)
        return WorkoutMailRequest::WorkoutNotStopped;
    if (mailSent)
        return WorkoutMailRequest::Duplicate;
    mailSent = true;
    return WorkoutMailRequest::Accepted;
}

#endif // WORKOUTMAILGATE_H
