#ifndef WORKOUTMAILGATE_H
#define WORKOUTMAILGATE_H

enum class WorkoutMailRequest { Duplicate, Accepted };

// Final-chart callbacks and the fallback can both request the mail; accept only the first.
inline WorkoutMailRequest requestWorkoutMail(bool &mailSent) {
    if (mailSent)
        return WorkoutMailRequest::Duplicate;
    mailSent = true;
    return WorkoutMailRequest::Accepted;
}

#endif // WORKOUTMAILGATE_H
