#include "gtest/gtest.h"
#include "datafolder.h"

#include <QTemporaryDir>

namespace {
bool writeFile(const QString &path, const QByteArray &text, const QDateTime &modified) {
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly) &&
           file.write(text) == text.size() && file.flush() &&
           file.setFileTime(modified, QFileDevice::FileModificationTime);
}

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(missing)");
}

// The folder of an earlier version with a program and a route in it, and an empty new one
class DataFolderTest : public ::testing::Test {
  protected:
    void SetUp() override {
        ASSERT_TRUE(temp.isValid());
        ASSERT_TRUE(QDir().mkpath(to));
        old("training/ride.zwo", "zwo");
        old("gpx/route.gpx", "gpx");
    }
    void old(const QString &name, const QByteArray &text) {
        ASSERT_TRUE(writeFile(from + "/" + name, text, QDateTime::currentDateTime().addDays(-1)));
    }
    DataFolder::Result copy(const QString &computer = "pc") {
        return DataFolder::copyFrom(from, to, computer, "-" + computer);
    }
    QByteArray copied(const QString &name) { return readFile(to + "/" + name); }

    QTemporaryDir temp;
    const QString from = temp.filePath("qz-2.20");
    const QString to = temp.filePath("Documents/QZ");
};
} // namespace

TEST_F(DataFolderTest, CopiesTheUsersFilesOnlyAndLeavesTheOldFolder) {
    old("ddb.sqlite", "db");
    old("fit/a.fit", "a");
    old("training/Bike/Garmin/b.xml", "b");
    old("training/.deleted_c.zwo", "");
    old("profiles/me.qzs", "me");
    old("settings/s.qzs", "s");
    old("workout-current.dat", "now");
    old("older.fit", "older");
    old("0backup.fit", "backup");
    old("debug-1.log", "log");
    old("qdomyos-zwift.exe", "exe");
    old("python/x64/python.exe", "exe");

    EXPECT_EQ(copy().failed, 0);

    EXPECT_EQ(copied("ddb.sqlite"), "db");
    EXPECT_EQ(copied("fit/a.fit"), "a");
    EXPECT_EQ(copied("training/ride.zwo"), "zwo");
    EXPECT_EQ(copied("training/Bike/Garmin/b.xml"), "b");
    EXPECT_EQ(copied("training/.deleted_c.zwo"), "");
    EXPECT_EQ(copied("gpx/route.gpx"), "gpx");
    EXPECT_EQ(copied("profiles/me.qzs"), "me");
    EXPECT_EQ(copied("settings/s.qzs"), "s");
    EXPECT_EQ(copied("workout-current-pc.dat"), "now");
    EXPECT_EQ(copied("older.fit"), "older");
    EXPECT_FALSE(QFile::exists(to + "/0backup.fit"));
    EXPECT_FALSE(QFile::exists(to + "/debug-1.log"));
    EXPECT_FALSE(QFile::exists(to + "/qdomyos-zwift.exe"));
    EXPECT_FALSE(QFile::exists(to + "/python"));
    EXPECT_EQ(readFile(from + "/ddb.sqlite"), "db");
    EXPECT_EQ(readFile(from + "/fit/a.fit"), "a");
}

TEST_F(DataFolderTest, NothingInTheNewFolderIsReplaced) {
    const QDateTime now = QDateTime::currentDateTime();
    ASSERT_TRUE(writeFile(to + "/ddb.sqlite", "new db", now));
    ASSERT_TRUE(writeFile(to + "/profiles/me.qzs", "new me", now));
    ASSERT_TRUE(writeFile(to + "/fit/new.fit", "new", now));
    old("ddb.sqlite", "db");
    old("profiles/me.qzs", "me");
    old("fit/a.fit", "a");

    EXPECT_EQ(copy().failed, 0);

    EXPECT_EQ(copied("ddb.sqlite"), "new db");
    EXPECT_EQ(copied("profiles/me.qzs"), "new me");
    EXPECT_EQ(copied("fit/new.fit"), "new");
    EXPECT_EQ(copied("fit/a.fit"), "a"); // added to the new history from here
}

TEST_F(DataFolderTest, ADeletedWorkoutStaysDeletedAndALaterOneOfTheOldVersionIsCopied) {
    old("fit/a.fit", "a");
    ASSERT_EQ(copy().failed, 0);
    ASSERT_TRUE(QFile::remove(to + "/fit/a.fit"));
    ASSERT_TRUE(writeFile(from + "/fit/later.fit", "later", QDateTime::currentDateTime().addSecs(60)));

    EXPECT_EQ(copy().failed, 0);

    EXPECT_FALSE(QFile::exists(to + "/fit/a.fit"));
    EXPECT_EQ(copied("fit/later.fit"), "later");
}

TEST_F(DataFolderTest, TheNextStartFinishesACopyCutOff) {
    old("fit/a.fit", "whole");
    ASSERT_TRUE(writeFile(to + "/fit/a.fit.part", "wh", QDateTime::currentDateTime()));

    EXPECT_EQ(copy().failed, 0);

    EXPECT_EQ(copied("fit/a.fit"), "whole");
    EXPECT_FALSE(QFile::exists(to + "/fit/a.fit.part"));
}

TEST_F(DataFolderTest, TheNextStartTriesOnlyTheFailedFileAgain) {
    old("fit/a.fit", "a");
    old("workout-current.dat", "now");
    ASSERT_TRUE(writeFile(to + "/fit", "in the way", QDateTime::currentDateTime()));

    const DataFolder::Result first = copy();
    EXPECT_EQ(first.failed, 1);
    EXPECT_EQ(first.copied, 3);
    EXPECT_TRUE(first.saved);
    EXPECT_EQ(copied("workout-current-pc.dat"), "now");

    // saved and removed by QZ, deleted by the user
    ASSERT_TRUE(QFile::remove(to + "/workout-current-pc.dat"));
    ASSERT_TRUE(QFile::remove(to + "/gpx/route.gpx"));
    EXPECT_EQ(copy().failed, 1);
    ASSERT_TRUE(QFile::remove(to + "/fit"));

    // out of reach at one start, there again at the next
    ASSERT_TRUE(QDir().rename(from + "/fit", from + "/away"));
    EXPECT_EQ(copy().copied, 0);
    ASSERT_TRUE(QDir().rename(from + "/away", from + "/fit"));

    EXPECT_EQ(copy().copied, 1);
    EXPECT_EQ(copied("fit/a.fit"), "a");
    EXPECT_FALSE(QFile::exists(to + "/workout-current-pc.dat"));
    EXPECT_FALSE(QFile::exists(to + "/gpx/route.gpx"));
}

TEST_F(DataFolderTest, TheTimeOfAnotherComputerDoesNotCount) {
    ASSERT_EQ(copy("pc").copied, 2);
    old("fit/a.fit", "a"); // the same path on the other PC has files of its own, older than that copy

    EXPECT_EQ(copy("pc").copied, 0);
    EXPECT_EQ(copy("laptop").copied, 1);
    EXPECT_EQ(copied("fit/a.fit"), "a");
}

TEST_F(DataFolderTest, VideosAreLeftInTheOldFolder) {
    old("gpx/route.mp4", "video");
    old("training/Bike/RIDE.MP4", "video");

    const DataFolder::Result result = copy();
    EXPECT_EQ(result.videos, 2);
    EXPECT_EQ(result.copied, 2);
    EXPECT_FALSE(QFile::exists(to + "/gpx/route.mp4"));
    EXPECT_FALSE(QFile::exists(to + "/training/Bike"));
}

TEST_F(DataFolderTest, SaysWhenTheTimeIsNotSaved) {
    ASSERT_TRUE(QDir().mkpath(to + "/copied-folders-pc.ini")); // a folder in the way of the file

    const DataFolder::Result result = copy();
    EXPECT_EQ(result.copied, 2);
    EXPECT_FALSE(result.saved);
}

TEST_F(DataFolderTest, ADatabaseInUseIsNotCopied) {
    old("ddb.sqlite", "half");
    old("ddb.sqlite-journal", "journal");
    old("fit/a.fit", "a");

    EXPECT_EQ(copy().failed, 0);

    EXPECT_FALSE(QFile::exists(to + "/ddb.sqlite"));
    EXPECT_EQ(copied("fit/a.fit"), "a");
}

TEST_F(DataFolderTest, AFolderOfAnotherProgramIsLeftAlone) {
    const QString other = temp.filePath("other");
    ASSERT_TRUE(writeFile(other + "/settings/app.ini", "ini", QDateTime::currentDateTime()));

    EXPECT_EQ(DataFolder::copyFrom(other, to, "pc", "-pc").copied, 0);

    EXPECT_FALSE(QFile::exists(to + "/settings"));
}

TEST_F(DataFolderTest, EachComputerHasTheSnapshotOfItsOwnWorkout) {
    old("workout-current.dat", "pc");
    old("workout-unfinished.dat", "asked");
    copy("pc");
    old("workout-current.dat", "laptop");
    copy("laptop");

    EXPECT_EQ(copied("workout-current-pc.dat"), "pc");
    EXPECT_EQ(copied("workout-unfinished-pc.dat"), "asked");
    EXPECT_EQ(copied("workout-current-laptop.dat"), "laptop");
    EXPECT_FALSE(QFile::exists(to + "/workout-current.dat"));
}

TEST_F(DataFolderTest, TheSecondCopyGetsTheSnapshotItBrought) {
    old("workout-current.dat", "old");

    DataFolder::copyFrom(from, to, "pc", "-pc-2");

    EXPECT_EQ(copied("workout-current-pc-2.dat"), "old");
    EXPECT_FALSE(QFile::exists(to + "/workout-current-pc.dat"));
}

TEST_F(DataFolderTest, EachRunningCopyHasANumber) {
    // left by a copy that crashed: there is no process with this number
    ASSERT_TRUE(writeFile(to + "/qdomyos-zwift-1.lock",
                          "999999999\nqdomyos-zwift\n" + QSysInfo::machineHostName().toUtf8() + "\n",
                          QDateTime::currentDateTime()));
    QScopedPointer<QLockFile> first, second, third;

    EXPECT_EQ(DataFolder::runningCopy(to, first), 1);
    EXPECT_EQ(DataFolder::runningCopy(to, second), 2);
    first.reset();
    EXPECT_EQ(DataFolder::runningCopy(to, third), 1);
}

TEST_F(DataFolderTest, TheSnapshotOfARunningCopyIsLeftAlone) {
    QScopedPointer<QLockFile> first, second;
    ASSERT_EQ(DataFolder::snapshotSuffix(to, "-pc", temp.path(), first), "-pc");
    ASSERT_TRUE(writeFile(to + "/workout-current-pc.dat", "under way", QDateTime::currentDateTime()));

    EXPECT_EQ(DataFolder::snapshotSuffix(to, "-pc", temp.path(), second), "-pc-2");
    EXPECT_EQ(copied("workout-current-pc.dat"), "under way");
    EXPECT_FALSE(QFile::exists(to + "/workout-current-pc-2.dat"));
}

TEST_F(DataFolderTest, ARestartFindsTheSnapshot) {
    QScopedPointer<QLockFile> before, after;
    ASSERT_EQ(DataFolder::snapshotSuffix(to, "-pc", temp.path(), before), "-pc");
    ASSERT_TRUE(writeFile(to + "/workout-current-pc.dat", "cut off", QDateTime::currentDateTime()));
    before.reset(); // homeform::aboutToQuit(), before homeform::restart() starts the new process

    EXPECT_EQ(DataFolder::snapshotSuffix(to, "-pc", temp.path(), after), "-pc");
    EXPECT_EQ(copied("workout-current-pc.dat"), "cut off");
}

TEST_F(DataFolderTest, TheSnapshotOfACopyThatEndedIsTakenOver) {
    const QDateTime now = QDateTime::currentDateTime();
    ASSERT_TRUE(writeFile(to + "/workout-current-pc-2.dat", "cut off", now));
    ASSERT_TRUE(writeFile(to + "/workout-current-laptop-2.dat", "of the laptop", now));
    ASSERT_TRUE(writeFile(to + "/workout-unfinished-pc.dat", "own", now));
    ASSERT_TRUE(writeFile(to + "/workout-unfinished-pc-2.dat", "later", now));
    QScopedPointer<QLockFile> held;

    EXPECT_EQ(DataFolder::snapshotSuffix(to, "-pc", temp.path(), held), "-pc");

    EXPECT_EQ(copied("workout-current-pc.dat"), "cut off");
    EXPECT_FALSE(QFile::exists(to + "/workout-current-pc-2.dat"));
    EXPECT_EQ(copied("workout-current-laptop-2.dat"), "of the laptop");
    // its own is not replaced: the other one waits for the next start
    EXPECT_EQ(copied("workout-unfinished-pc.dat"), "own");
    EXPECT_EQ(copied("workout-unfinished-pc-2.dat"), "later");
}

TEST_F(DataFolderTest, WithoutALockTheCopyIsTheFirstOne) {
    QScopedPointer<QLockFile> held;
    EXPECT_EQ(DataFolder::runningCopy(temp.filePath("no such folder"), held), 1);
    EXPECT_TRUE(held.isNull());
}
