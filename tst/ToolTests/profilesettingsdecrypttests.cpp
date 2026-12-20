#include <gtest/gtest.h>

#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>

#include "Tools/testsettings.h"
#include "homeform.h"
#include "qzsettings.h"
#include "simplecrypt.h"

// homeform::loadSettings() with a profile or settings file: the keys with "password" in the name are encrypted
// with cryptoKeySettingsProfiles, which is random for each installation
namespace {
class ProfileSettingsDecryptTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("ProfileSettingsDecrypt")};
    QTemporaryDir dir;

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        ASSERT_TRUE(dir.isValid());
    }

    void TearDown() override { settings.qsettings.clear(); }

    static QString encrypt(quint64 key, const QString &value) {
        SimpleCrypt crypt;
        crypt.setKey(key);
        return crypt.encryptToString(value);
    }

    // A profile file as homeform::saveProfile() writes it: plain keys as they are, passwords encrypted
    QString writeProfile(quint64 key, const QString &pelotonPassword, const QString &zwiftPassword) {
        const QString path = dir.filePath(QStringLiteral("profile.qzs"));
        QSettings profile(path, QSettings::IniFormat);
        profile.setValue(QZSettings::peloton_password, encrypt(key, pelotonPassword));
        profile.setValue(QZSettings::zwift_password, encrypt(key, zwiftPassword));
        profile.setValue(QZSettings::ftp, 250.0);
        profile.sync();
        return path;
    }

    QString stored(const QString &key) { return QSettings().value(key).toString(); }
};
} // namespace

TEST_F(ProfileSettingsDecryptTest, ProfileOfThisInstallationIsDecrypted) {
    const QString path = writeProfile(homeform::cryptoKeySettingsProfiles(), QStringLiteral("peloton-secret"),
                                      QStringLiteral("zwift-secret"));

    homeform::loadSettings(QUrl::fromLocalFile(path));

    EXPECT_EQ(stored(QZSettings::peloton_password), QStringLiteral("peloton-secret"));
    EXPECT_EQ(stored(QZSettings::zwift_password), QStringLiteral("zwift-secret"));
    EXPECT_EQ(QSettings().value(QZSettings::ftp).toDouble(), 250.0);
}

TEST_F(ProfileSettingsDecryptTest, ProfileOfAnotherInstallationKeepsTheCurrentPasswords) {
    const quint64 key = homeform::cryptoKeySettingsProfiles();
    QSettings().setValue(QZSettings::peloton_password, QZSettings::default_peloton_password);
    QSettings().setValue(QZSettings::zwift_password, QStringLiteral("current-zwift"));
    const QString path =
        writeProfile(key ^ Q_UINT64_C(0x5A5A5A5A5A5A5A5A), QStringLiteral("password"), QStringLiteral("other-zwift"));

    homeform::loadSettings(QUrl::fromLocalFile(path));

    // not an empty string: an empty peloton_password opens the Peloton authentication question at the start
    EXPECT_EQ(stored(QZSettings::peloton_password), QZSettings::default_peloton_password);
    EXPECT_EQ(stored(QZSettings::zwift_password), QStringLiteral("current-zwift"));
    // the keys that are not encrypted are still loaded
    EXPECT_EQ(QSettings().value(QZSettings::ftp).toDouble(), 250.0);
}

// "New Profile" in profiles.qml: the current profile is saved (Yes in "Save Current Profile?"), then
// homeform::restoreSettings() calls QZSettings::restoreAll(); later the saved profile is loaded again
TEST_F(ProfileSettingsDecryptTest, ProfileSavedBeforeNewProfileIsDecryptedAfterRestoreAll) {
    const quint64 key = homeform::cryptoKeySettingsProfiles();
    const QString path = writeProfile(key, QStringLiteral("peloton-secret"), QStringLiteral("zwift-secret"));

    QZSettings::restoreAll();

    EXPECT_EQ(homeform::cryptoKeySettingsProfiles(), key);
    EXPECT_EQ(stored(QZSettings::peloton_password), QZSettings::default_peloton_password);

    homeform::loadSettings(QUrl::fromLocalFile(path));

    EXPECT_EQ(stored(QZSettings::peloton_password), QStringLiteral("peloton-secret"));
    EXPECT_EQ(stored(QZSettings::zwift_password), QStringLiteral("zwift-secret"));
}
