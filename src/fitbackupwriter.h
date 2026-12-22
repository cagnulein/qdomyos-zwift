// fitbackupwriter.h
#ifndef FITBACKUPWRITER_H
#define FITBACKUPWRITER_H

#include <QObject>
#include <QFile>
#include "sessionline.h"
#include "fit_profile.hpp"
#include "qfit.h"
#include "bluetoothdevice.h"
#include "workoutsnapshot.h"

class FitBackupWriter : public QObject {
    Q_OBJECT
public:
    explicit FitBackupWriter(QObject *parent = nullptr);
    virtual ~FitBackupWriter();

public slots:
    void writeFitBackup(const QString &filename, 
                       const QList<SessionLine> &session,
                       BLUETOOTH_TYPE deviceType,
                       uint32_t processType,
                       FIT_SPORT workoutType,
                       const QString &workoutName,
                       const QString &deviceName);
    // One thread for writing and removing: a removal can't be overtaken by a write asked for before it
    // replaces: a file to remove once the snapshot is written, may be empty
    void writeWorkoutSnapshot(const QString &filename, const WorkoutSnapshot &snapshot, const QString &replaces);
    void removeFile(const QString &filename);
};

#endif // FITBACKUPWRITER_H
