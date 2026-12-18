#ifndef WEBTRANSLATION_H
#define WEBTRANSLATION_H

#include <QDateTime>
#include <QJsonObject>
#include <QString>

class WebTranslation {
  public:
    static QJsonObject translations();
    // A date and time in words, in the language of the translation, for a screen reader
    static QString spokenDateTime(const QDateTime &time);
};

#endif // WEBTRANSLATION_H
