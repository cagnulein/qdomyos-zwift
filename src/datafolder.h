#ifndef DATAFOLDER_H
#define DATAFOLDER_H

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QString>
#include <QStringList>

namespace DataFolder {

// The whole file or none: a copy cut off (the PC switched off) stays as .part and is made again at the next start
inline bool copyFile(const QString &from, const QString &to) {
    const QString part = to + QStringLiteral(".part");
    QFile::remove(part);
    return QDir().mkpath(QFileInfo(to).absolutePath()) && QFile::copy(from, part) && QFile::rename(part, to);
}

struct Result {
    int copied = 0;
    int failed = 0;
    int videos = 0; // left in the old folder
    bool saved = true;
};

// Copies the user's files of the folder an earlier version of QZ kept them in. That folder is left as it is, and a file
// already in the new one is never replaced: with two histories the .fit files of both come together, and QZ adds the
// new ones to its database at start. copied-folders-<computer>.ini has, for each folder, the time of the last copy and
// the files that failed: later only those and what an earlier version wrote there since are copied, so a workout
// deleted in the new folder does not come back. One file for each computer: OneDrive can share Documents between two
inline Result copyFrom(const QString &from, const QString &to, const QString &computer) {
    Result result;
    const QDir source(from);
    // every start of QZ made both: without them this is not a folder of QZ
    if (!source.exists(QStringLiteral("training")) || !source.exists(QStringLiteral("gpx"))) {
        return result;
    }

    QSettings done(to + QStringLiteral("/copied-folders-%1.ini").arg(computer), QSettings::IniFormat);
    const QString key = source.absolutePath().toLower();
    QStringList retry = done.value(key).toStringList(); // the time first
    const qint64 last = retry.isEmpty() ? 0 : retry.takeFirst().toLongLong();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    QStringList files;
    const QStringList folders = {QStringLiteral("fit"),      QStringLiteral("training"), QStringLiteral("gpx"),
                                 QStringLiteral("profiles"), QStringLiteral("settings"), QStringLiteral("QZTemplates")};
    for (const QString &folder : folders) {
        // hidden ones too: the deletion markers of the bundled programs
        QDirIterator it(source.filePath(folder), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            files << it.next();
        }
    }
    // old versions kept the workouts next to the program; homeform moves them to the fit folder
    const QStringList oldFits = source.entryList(QStringList() << QStringLiteral("*.fit"), QDir::Files);
    for (const QString &name : oldFits) {
        if (!name.contains(QStringLiteral("backup"))) {
            files << source.filePath(name);
        }
    }
    // with a journal the database is in use or was cut off: QZ makes a new one from the .fit files
    if (!source.exists(QStringLiteral("ddb.sqlite-journal"))) {
        files << source.filePath(QStringLiteral("ddb.sqlite"));
    }
    files << source.filePath(QStringLiteral("workout-current.dat"))
          << source.filePath(QStringLiteral("workout-unfinished.dat"));

    QStringList state(QString::number(now));
    for (const QString &path : files) {
        const QFileInfo file(path);
        const QString name = source.relativeFilePath(path);
        const QString target = to + QLatin1Char('/') + name;
        if (!file.exists() || QFileInfo::exists(target)) {
            continue;
        }
        // the video of a route or a program can be gigabytes, and the window waits for the copy
        if (name.endsWith(QStringLiteral(".mp4"), Qt::CaseInsensitive)) {
            result.videos++;
        } else if (file.lastModified().toMSecsSinceEpoch() >= last || retry.contains(name)) {
            if (copyFile(path, target)) {
                result.copied++;
            } else {
                state << name;
                result.failed++;
            }
        }
    }
    // a failed file that is out of reach this time, as a folder OneDrive has not brought yet, is not forgotten
    for (const QString &name : retry) {
        if (!files.contains(source.filePath(name))) {
            state << name;
        }
    }
    done.setValue(key, state);
    done.sync();
    result.saved = done.status() == QSettings::NoError;
    return result;
}

} // namespace DataFolder

#endif // DATAFOLDER_H
