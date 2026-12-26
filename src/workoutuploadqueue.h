#ifndef WORKOUTUPLOADQUEUE_H
#define WORKOUTUPLOADQUEUE_H

#include <QDateTime>
#include <QQueue>
#include <QString>

// A saved workout and what it is called in the uploads: by the time the user answers where to upload it,
// another workout may have started.
struct WorkoutUpload {
    QString file;
    QDateTime saved;
    int deviceType = -1; // BLUETOOTH_TYPE, -1: no machine was connected
    QString activityName;
    QString instructorName;
    QString description;
    QString pelotonRideId;
};

// The saved workouts that wait for the answer, oldest first. Only the first one is asked about, and the next
// one not before the uploads of the answered one have started: they run event loops of their own.
class WorkoutUploadQueue {
  public:
    // true: ask about it now, false: it waits for the workouts before it
    bool add(const WorkoutUpload &workout) {
        waiting.enqueue(workout);
        return !uploading && waiting.size() == 1;
    }

    const WorkoutUpload &first() const { return waiting.head(); }

    // The answer is given: takes the workout it is about, false when nothing was asked
    bool take(WorkoutUpload &workout) {
        if (uploading || waiting.isEmpty())
            return false;
        workout = waiting.dequeue();
        uploading = true;
        return true;
    }

    // The uploads of the answered workout have started: true when there is another one to ask about
    bool finish() {
        uploading = false;
        return !waiting.isEmpty();
    }

    void clear() { waiting.clear(); }

  private:
    QQueue<WorkoutUpload> waiting;
    bool uploading = false;
};

#endif // WORKOUTUPLOADQUEUE_H
