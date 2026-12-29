#include <gtest/gtest.h>

#include <QLocale>

#include "homeform.h"

// The dates written in words (the calendar of the workout history) are in the language of the app. The locale of
// the system is kept when it is in this language: it knows the region too.

namespace {

QString nameFor(const char *app, const char *system) {
    return homeform::dateLocaleNameFor(QLocale(QString::fromLatin1(app)), QLocale(QString::fromLatin1(system)));
}

} // namespace

TEST(DateLocale, AnotherLanguageThanTheSystem) {
    const QLocale english(nameFor("en", "uk_UA"));
    EXPECT_EQ(QLocale::English, english.language());
    EXPECT_EQ(QStringLiteral("December"), english.standaloneMonthName(12));

    EXPECT_EQ(QLocale::Ukrainian, QLocale(nameFor("uk", "en_US")).language());
    EXPECT_EQ(QLocale::Portuguese, QLocale(nameFor("pt_BR", "de_DE")).language());
}

TEST(DateLocale, TheLanguageOfTheSystemKeepsItsRegion) {
    // an empty name is the locale of the system for Qt.locale()
    EXPECT_EQ(QString(), nameFor("en", "en_GB"));
    EXPECT_EQ(QString(), nameFor("de", "de_AT"));
    EXPECT_EQ(QString(), nameFor("uk", "uk_UA"));
    EXPECT_EQ(QString(), nameFor("zh_TW", "zh_HK"));
}

TEST(DateLocale, AnotherScriptOfTheSameLanguage) {
    const QLocale traditional(nameFor("zh_TW", "zh_CN"));
    EXPECT_EQ(QLocale::Chinese, traditional.language());
    EXPECT_EQ(QLocale::TraditionalHanScript, traditional.script());

    const QLocale simplified(nameFor("zh_CN", "zh_TW"));
    EXPECT_EQ(QLocale::Chinese, simplified.language());
    EXPECT_EQ(QLocale::SimplifiedHanScript, simplified.script());

    // the name has to carry the script: sr_RS is Cyrillic
    const QLocale latin(nameFor("sr_Latn_RS", "sr_Cyrl_RS"));
    EXPECT_EQ(QLocale::Serbian, latin.language());
    EXPECT_EQ(QLocale::LatinScript, latin.script());
}
