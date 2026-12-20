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
const quint64 kKey = Q_UINT64_C(0x0123456789ABCDEF);
const quint64 kOtherKey = kKey ^ Q_UINT64_C(0x5A5A5A5A5A5A5A5A);

class ProfileSettingsDecryptTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("ProfileSettingsDecrypt")};
    QTemporaryDir dir;

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        // the key of this installation: homeform::cryptoKeySettingsProfiles() makes a new one only when it is 0
        QSettings().setValue(QZSettings::cryptoKeySettingsProfiles, kKey);
        ASSERT_TRUE(dir.isValid());
    }

    void TearDown() override { settings.qsettings.clear(); }

    static QString encrypt(quint64 key, const QString &value) {
        SimpleCrypt crypt;
        crypt.setKey(key);
        return crypt.encryptToString(value);
    }

    // all the settings with "password" in the name
    static QStringList passwordKeys() {
        return {QZSettings::garmin_password,       QZSettings::peloton_password, QZSettings::pzp_password,
                QZSettings::life_fitness_password, QZSettings::zwift_password,   QZSettings::mqtt_password};
    }

    // A profile file as homeform::saveProfile() writes it: plain keys as they are, passwords encrypted.
    // Each password is prefix + its key name
    QString writeProfile(quint64 key, const QString &prefix) {
        const QString path = dir.filePath(QStringLiteral("profile.qzs"));
        QSettings profile(path, QSettings::IniFormat);
        for (const QString &k : passwordKeys()) {
            profile.setValue(k, encrypt(key, prefix + k));
        }
        profile.setValue(QZSettings::ftp, 250.0);
        profile.sync();
        return path;
    }

    QString stored(const QString &key) { return QSettings().value(key).toString(); }
};
} // namespace

TEST_F(ProfileSettingsDecryptTest, ProfileOfThisInstallationIsDecrypted) {
    const QString path = writeProfile(kKey, QStringLiteral("secret-"));

    homeform::loadSettings(QUrl::fromLocalFile(path));

    for (const QString &k : passwordKeys()) {
        EXPECT_EQ(stored(k), QStringLiteral("secret-") + k) << std::string(k.toUtf8().constData());
    }
    EXPECT_DOUBLE_EQ(QSettings().value(QZSettings::ftp).toDouble(), 250.0);
}

TEST_F(ProfileSettingsDecryptTest, ProfileOfAnotherInstallationKeepsTheCurrentPasswords) {
    for (const QString &k : passwordKeys()) {
        QSettings().setValue(k, QStringLiteral("current-") + k);
    }
    QSettings().setValue(QZSettings::peloton_password, QZSettings::default_peloton_password);
    const QString path = writeProfile(kOtherKey, QStringLiteral("other-"));

    homeform::loadSettings(QUrl::fromLocalFile(path));

    // not an empty string: an empty peloton_password opens the Peloton authentication question at the start
    EXPECT_EQ(stored(QZSettings::peloton_password), QZSettings::default_peloton_password);
    for (const QString &k : passwordKeys()) {
        if (k != QZSettings::peloton_password) {
            EXPECT_EQ(stored(k), QStringLiteral("current-") + k) << std::string(k.toUtf8().constData());
        }
    }
    // the keys that are not encrypted are still loaded
    EXPECT_DOUBLE_EQ(QSettings().value(QZSettings::ftp).toDouble(), 250.0);
}

// "New Profile" in profiles.qml: the current profile is saved (Yes in "Save Current Profile?"), then
// homeform::restoreSettings() calls QZSettings::restoreAll(); later the saved profile is loaded again
TEST_F(ProfileSettingsDecryptTest, ProfileSavedBeforeNewProfileIsDecryptedAfterRestoreAll) {
    const QString path = writeProfile(kKey, QStringLiteral("secret-"));

    QZSettings::restoreAll();

    EXPECT_EQ(QSettings().value(QZSettings::cryptoKeySettingsProfiles).toULongLong(), kKey);
    EXPECT_EQ(stored(QZSettings::peloton_password), QZSettings::default_peloton_password);

    homeform::loadSettings(QUrl::fromLocalFile(path));

    for (const QString &k : passwordKeys()) {
        EXPECT_EQ(stored(k), QStringLiteral("secret-") + k) << std::string(k.toUtf8().constData());
    }
}
