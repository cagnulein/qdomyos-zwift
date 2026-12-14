#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QTranslator>

#include "homeform.h"
#include "qzsettings.h"

// The resistance preset tiles: the default label ("Res. 10") is shown in the language of the app and with the
// resistance the tile sets; a label of the user is shown as it is.

namespace {

// a translator that knows only the string of the default label, as the .ts files of the app do
class ResistanceLabelTranslator : public QTranslator {
  public:
    QString translate(const char *context, const char *sourceText, const char *disambiguation = nullptr,
                      int n = -1) const override {
        Q_UNUSED(disambiguation)
        Q_UNUSED(n)
        if (QLatin1String(context) == QLatin1String("homeform") && QLatin1String(sourceText) == QLatin1String("Res. %1")) {
            return QStringLiteral("Сопр. %1");
        }
        return QString();
    }
    bool isEmpty() const override { return false; }
};

} // namespace

TEST(ResistancePresetTileLabel, DefaultLabelShowsTheResistanceOfTheTile) {
    EXPECT_EQ(QStringLiteral("Res. 10"),
              homeform::resistancePresetTileLabel(QZSettings::default_tile_preset_resistance_2_label,
                                                  QZSettings::default_tile_preset_resistance_2_label,
                                                  QZSettings::default_tile_preset_resistance_2_value));
    // the value changed and the label not: the tile shows the resistance it sets, not the old number
    EXPECT_EQ(QStringLiteral("Res. 15"),
              homeform::resistancePresetTileLabel(QStringLiteral("Res. 10"), QStringLiteral("Res. 10"), 15.0));
    // a fraction typed in the settings: the button sets the whole number (changeResistance takes resistance_t)
    EXPECT_EQ(QStringLiteral("Res. 12"),
              homeform::resistancePresetTileLabel(QStringLiteral("Res. 10"), QStringLiteral("Res. 10"), 12.5));
}

TEST(ResistancePresetTileLabel, LabelOfTheUserIsShownAsItIs) {
    EXPECT_EQ(QStringLiteral("Hill"),
              homeform::resistancePresetTileLabel(QStringLiteral("Hill"), QStringLiteral("Res. 10"), 10.0));
    // the default label of another tile is a label of the user for this one
    EXPECT_EQ(QStringLiteral("Res. 20"),
              homeform::resistancePresetTileLabel(QStringLiteral("Res. 20"), QStringLiteral("Res. 10"), 10.0));
    EXPECT_EQ(QString(), homeform::resistancePresetTileLabel(QString(), QStringLiteral("Res. 10"), 10.0));
}

TEST(ResistancePresetTileLabel, DefaultLabelIsTranslated) {
    ResistanceLabelTranslator translator;
    QCoreApplication::installTranslator(&translator);
    const QString defaultLabel =
        homeform::resistancePresetTileLabel(QStringLiteral("Res. 25"), QStringLiteral("Res. 25"), 25.0);
    const QString userLabel = homeform::resistancePresetTileLabel(QStringLiteral("Hill"), QStringLiteral("Res. 25"), 25.0);
    QCoreApplication::removeTranslator(&translator);

    EXPECT_EQ(QStringLiteral("Сопр. 25"), defaultLabel);
    EXPECT_EQ(QStringLiteral("Hill"), userLabel);
}
