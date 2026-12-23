#include "homeform.h"
#include <QTranslator>
#include "devices/lifefitnesstreadmill/lifefitnessworkout.h"
#include "devices/echelonconnectsport/echelonconnectsport.h"
#include "devices/fakebike/fakebike.h"
#include "devices/fitshowrower/fitshowrower.h"
#include "devices/paferstreadmill/paferstreadmill.h"
#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#include "ios/ios_liveactivity.h"
#include "ios/ios_background_keepalive.h"
#include "ios/ios_floating_metrics.h"
#endif
#include "localipaddress.h"
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#include <jni.h>
#include <QAccessible>
#include <QAndroidJniObject>
#endif
#include "fitdatabaseprocessor.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include "material.h"
#include "qfit.h"
#include "simplecrypt.h"
#include "templateinfosenderbuilder.h"
#include "workoutmodel.h"
#include "zwiftworkout.h"
#include "workoutimport.h"
#include "authutils.h"

#include <QAbstractOAuth2>
#include <QApplication>
#include <QByteArray>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGeoCoordinate>
#include <QHttpMultiPart>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkCookieJar>
#include <QNetworkInterface>
#include <QOAuth2AuthorizationCodeFlow>
#include <QOAuthHttpServerReplyHandler>
#include <QProcess>
#include <QQmlContext>
#include <QQmlFile>

#include <QRandomGenerator>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#ifdef Q_OS_ANDROID
#include <QtAndroid>
#endif
#include <QThread>
#include <QTime>
#include <QTimer>
#include <QFile>
#include <QUuid>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QDataStream>
#include <algorithm>
#include <chrono>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

#ifdef Q_OS_IOS
// Implemented by ios/support_email.mm; always built for Qt iOS including IO_UNDER_QT.
extern "C" void qzComposeSupportEmail(const char *recipient, const char *subject,
                                       const char *body, const char *attachmentPath);
#endif

homeform *homeform::m_singleton = 0;
using namespace std::chrono_literals;

namespace {
// QFile::copy() gives the copy the permissions of the source, and a file in the resources is
// read-only: on Windows a bundled program copied that way cannot be deleted. Copies made by
// earlier versions are fixed too, as this runs at every start.
void makeBundledCopyWritable(const QString &path) {
    QFile file(path);
    if (file.exists() && !(file.permissions() & QFileDevice::WriteOwner)) {
        file.setPermissions(file.permissions() | QFileDevice::WriteOwner);
    }
}

// The text of a power zone preset tile. The default label ("Zone 3") is English: while the user keeps it,
// the tile shows it in the language of the app (translated, the text of the default). Any other label is
// shown as it is.
QString zonePresetTileLabel(const QString &label, const QString &defaultLabel, const QString &translated) {
    return label == defaultLabel ? translated : label;
}

// The text of a speed preset tile. The default labels ("5km/h" in qzsettings.cpp, "5 km/h" in settings.qml)
// are English and in km/h: while the user keeps the default label, the tile shows its speed
// value in the unit and language of the app. Any other label is shown as it is.
QString speedPresetTileLabel(const QString &label, QString defaultLabel, double kmh, bool miles) {
    if (QString(label).remove(QLatin1Char(' ')) != defaultLabel.remove(QLatin1Char(' '))) {
        return label;
    }
    QString value = QString::number(miles ? kmh * 0.621371 : kmh, 'f', 1);
    if (value.endsWith(QStringLiteral(".0"))) {
        value.chop(2);
    }
    // the same strings as the speed fields of the tiles settings page, so no new strings
    return value + QLatin1Char(' ') +
           (miles ? QCoreApplication::translate("settings-tiles", "mph")
                  : QCoreApplication::translate("settings-tiles", "km/h"));
}

// Second line of the treadmill target speed and target incline tiles: the adjustment that the + and - buttons of
// the tile apply on top of the requested value (treadmill::changeSpeed: requested * gain + offset). The gain is
// shown as a percentage of the requested value; the offset is shown in the unit of the tile, and the setting
// treadmill_difficulty_gain_or_offset says which one the buttons change. No words, so no new strings.
QString treadmillAdjustmentLine(double gain, double offset, bool offsetMode, const QString &offsetUnit) {
    // the buttons add and subtract 0.03, 0.1 and 0.5, so round before comparing:
    // 0.1 + 0.1 + 0.1 - 0.1 - 0.1 - 0.1 is not 0
    const int gainPercent = qRound(gain * 100.0);
    const int offsetTenths = qRound(offset * 10.0);
    QString line;
    if (!offsetMode || gainPercent != 100) {
        line = QString::number(gainPercent) + QLatin1Char('%');
    }
    if (offsetMode || offsetTenths != 0) {
        if (!line.isEmpty()) {
            line += QLatin1Char(' ');
        }
        line += (offsetTenths > 0 ? QStringLiteral("+") : QString()) + QString::number(offsetTenths / 10.0, 'f', 1) +
                offsetUnit;
    }
    return line;
}

QString uploadActivityLabelFromSport(FIT_SPORT sport) {
    switch (sport) {
    case FIT_SPORT_RUNNING:
    case FIT_SPORT_WALKING:
        return QStringLiteral("Run");
    case FIT_SPORT_ROWING:
        return QStringLiteral("Row");
    default:
        return QStringLiteral("Ride");
    }
}

QString sanitizeClipboardWorkoutName(const QString &input) {
    QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) {
        trimmed = QStringLiteral("Clipboard_Workout");
    }
    QRegularExpression invalid(QStringLiteral("[^A-Za-z0-9_\\- ]"));
    trimmed.replace(invalid, QStringLiteral("_"));
    trimmed.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral("_"));
    return trimmed;
}

QString uniqueClipboardWorkoutPath(const QString &extension, QString *displayName) {
    const QString trainingDir = homeform::getWritableAppDir() + QStringLiteral("training/");
    QDir dir(trainingDir);
    if (!dir.exists()) {
        dir.mkpath(QStringLiteral("."));
    }

    const QString baseName = sanitizeClipboardWorkoutName(
        QStringLiteral("Clipboard_Workout_%1")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"))));
    QString candidate = baseName;
    int suffix = 2;
    while (QFile::exists(trainingDir + candidate + QStringLiteral(".") + extension)) {
        candidate = QStringLiteral("%1_%2").arg(baseName).arg(suffix++);
    }
    if (displayName) {
        *displayName = candidate + QStringLiteral(".") + extension;
    }
    return trainingDir + candidate + QStringLiteral(".") + extension;
}

QString firstXmlElementName(const QString &xml) {
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            return reader.name().toString();
        }
    }
    return QString();
}

bool writeClipboardWorkoutFile(const QString &path, const QString &content) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    file.write(content.toUtf8());
    file.close();
    return true;
}

QString workoutFileSuffixFromSportText(const QString &sportText) {
    const QString sport = sportText.trimmed().toLower();
    if (sport.contains(QStringLiteral("run")) ||
        sport.contains(QStringLiteral("tread")) ||
        sport.contains(QStringLiteral("walk"))) {
        return QStringLiteral("Run");
    }
    if (sport.contains(QStringLiteral("cycl")) ||
        sport.contains(QStringLiteral("bike")) ||
        sport.contains(QStringLiteral("ride"))) {
        return QStringLiteral("Ride");
    }
    if (sport.contains(QStringLiteral("row"))) {
        return QStringLiteral("Row");
    }
    if (sport.contains(QStringLiteral("swim"))) {
        return QStringLiteral("Swim");
    }
    return QStringLiteral("Workout");
}

QString intervalsWorkoutFileSuffix(const QJsonObject &event, const QByteArray &zwoContent) {
    const QStringList eventSportKeys = {
        QStringLiteral("type"),
        QStringLiteral("sport"),
        QStringLiteral("sportType"),
        QStringLiteral("sport_type"),
        QStringLiteral("activityType"),
        QStringLiteral("activity_type")
    };

    for (const QString &key : eventSportKeys) {
        const QString suffix = workoutFileSuffixFromSportText(event.value(key).toString());
        if (suffix != QStringLiteral("Workout")) {
            return suffix;
        }
    }

    const QString zwoText = QString::fromUtf8(zwoContent);
    const QRegularExpression sportTypeExpression(QStringLiteral("<sportType>\\s*([^<]+)\\s*</sportType>"),
                                                 QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = sportTypeExpression.match(zwoText);
    if (match.hasMatch()) {
        const QString suffix = workoutFileSuffixFromSportText(match.captured(1));
        if (suffix != QStringLiteral("Workout")) {
            return suffix;
        }
    }

    return QStringLiteral("Workout");
}

QString uploadActivityLabelFromFitFile(const QString &fitFilePath) {
    if (!QFile::exists(fitFilePath)) {
        return QStringLiteral("Ride");
    }

    QList<SessionLine> session;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    qfit::open(fitFilePath, &session, &sport);
    return uploadActivityLabelFromSport(sport);
}

#ifdef Q_OS_ANDROID
bool clearAndroidJniException(const char *context) {
    QAndroidJniEnvironment env;
    if (!env->ExceptionCheck()) {
        return false;
    }

    env->ExceptionDescribe();
    env->ExceptionClear();
    qWarning() << "Android JNI exception cleared during" << context;
    return true;
}

QString fallbackFileNameFromUri(const QString &uriString) {
    QUrl url(uriString);
    QString fileName = url.fileName();
    if (!fileName.isEmpty()) {
        return fileName;
    }

    const QString lastSegment = url.path().section('/', -1);
    if (!lastSegment.isEmpty()) {
        return lastSegment;
    }

    return QStringLiteral("imported_file");
}

constexpr int AndroidDocumentPickerProfileRequestCode = 4101;
constexpr int AndroidDocumentPickerTrainingRequestCode = 4102;
constexpr int AndroidDocumentPickerGpxRequestCode = 4103;
constexpr int AndroidDocumentPickerSettingsRequestCode = 4104;
constexpr int AndroidDocumentPickerFitRequestCode = 4105;
constexpr int AndroidDocumentPickerFitFolderRequestCode = 4106;
constexpr int AndroidDocumentPickerRestoreFolderRequestCode = 4107;
constexpr jint AndroidActivityResultOk = -1;
#endif
double interpolatedHeartZone(double percentHeartRate, double zone1, double zone2, double zone3, double zone4) {
    const double z1 = std::max(1.0, zone1);
    const double z2 = zone2 > z1 ? zone2 : z1 + 10.0;
    const double z3 = zone3 > z2 ? zone3 : z2 + 10.0;
    const double z4 = zone4 > z3 ? zone4 : z3 + 10.0;

    if (percentHeartRate < z1)
        return std::max(0.0, percentHeartRate / z1);
    if (percentHeartRate < z2)
        return 1.0 + ((percentHeartRate - z1) / (z2 - z1));
    if (percentHeartRate < z3)
        return 2.0 + ((percentHeartRate - z2) / (z3 - z2));
    if (percentHeartRate < z4)
        return 3.0 + ((percentHeartRate - z3) / (z4 - z3));

    const double top = z4 < 100.0 ? 100.0 : z4 + 10.0;
    return 4.0 + ((percentHeartRate - z4) / (top - z4));
}

quint32 crc32ForGzip(const QByteArray &data) {
    quint32 crc = 0xffffffffU;
    for (const char byte : data) {
        crc ^= static_cast<quint8>(byte);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
        }
    }
    return crc ^ 0xffffffffU;
}

void appendLittleEndian32(QByteArray *data, quint32 value) {
    data->append(static_cast<char>(value & 0xffU));
    data->append(static_cast<char>((value >> 8) & 0xffU));
    data->append(static_cast<char>((value >> 16) & 0xffU));
    data->append(static_cast<char>((value >> 24) & 0xffU));
}

QByteArray gzipCompress(const QByteArray &data, bool *ok) {
    if (ok) {
        *ok = false;
    }

    const QByteArray qtCompressed = qCompress(data, 9);
    if (qtCompressed.size() < 11) {
        return QByteArray();
    }

    QByteArray gzip;
    gzip.reserve(qtCompressed.size() + 18);
    gzip.append('\x1f');
    gzip.append('\x8b');
    gzip.append('\x08');
    gzip.append('\x00');
    appendLittleEndian32(&gzip, 0);
    gzip.append('\x02');
    gzip.append('\xff');

    gzip.append(qtCompressed.constData() + 6, qtCompressed.size() - 10);
    appendLittleEndian32(&gzip, crc32ForGzip(data));
    appendLittleEndian32(&gzip, static_cast<quint32>(data.size()));

    if (ok) {
        *ok = true;
    }
    return gzip;
}

class MailSenderThread : public QThread {
  public:
    MailSenderThread(MimeMessage *message, const QString &filenameJPG, const QList<QString> &chartImagesFilenamesForMail,
                     const QList<QString> &temporaryFilesForMail, homeform *toastTarget)
        : message(message), filenameJPG(filenameJPG), chartImagesFilenamesForMail(chartImagesFilenamesForMail),
          temporaryFilesForMail(temporaryFilesForMail), toastTarget(toastTarget) {}

  protected:
    void run() override {
        auto showToast = [this](const QString &msg) {
            // setToastRequested() is neither a slot nor Q_INVOKABLE, a call by name does not find it.
            // Queued to the thread of homeform.
            QMetaObject::invokeMethod(
                toastTarget, [target = toastTarget, msg]() { target->setToastRequested(msg); }, Qt::QueuedConnection);
        };

#ifdef SMTP_SERVER
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
        SmtpClient smtp(STRINGIFY(SMTP_SERVER), 587, SmtpClient::TlsConnection);
#else
#pragma message "stmp server is unset!"
        qDebug() << QStringLiteral("SMTP server is unset, email not sent");
        SmtpClient smtp(QLatin1String(""), 25, SmtpClient::TlsConnection);
        delete message;
        return;
#endif

// We need to set the username (your email address) and the password
// for smtp authentication.
#ifdef SMTP_PASSWORD
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
        smtp.setUser(STRINGIFY(SMTP_USERNAME));
#else
#pragma message "smtp username is unset!"
        qDebug() << QStringLiteral("SMTP username is unset, email not sent");
        delete message;
        return;
#endif
#ifdef SMTP_PASSWORD
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
        smtp.setPassword(STRINGIFY(SMTP_PASSWORD));
#else
#pragma message "smtp password is unset!"
        qDebug() << QStringLiteral("SMTP password is unset, email not sent");
        delete message;
        return;
#endif

        // responseTimeout: time to wait for each SMTP command reply (including
        // "250 OK" after DATA). 30s gives Brevo time to accept a large attachment
        // without the client timing out and retrying (which would send a duplicate).
        // sendMessageTimeout: time allowed for the raw socket write of the body; 120s
        // covers a 10MB attachment even on a slow mobile connection.
        smtp.setResponseTimeout(30000);
        smtp.setSendMessageTimeout(120000);

        showToast(QObject::tr("Sending workout email..."));

        bool r = false;
        uint8_t i = 0;
        while (!r) {
            qDebug() << "trying to send email #" << i;
            r = smtp.connectToHost() && smtp.login() && smtp.sendMail(*message);
            if (i++ == 3)
                break;
            if (!r)
                smtp.quit();
        }
        smtp.quit();

        if (r)
            showToast(QObject::tr("Workout email sent successfully"));
        else
            showToast(QObject::tr("Failed to send workout email"));

        if (!filenameJPG.isEmpty())
            QFile::remove(filenameJPG);
        for (const QString &f : qAsConst(chartImagesFilenamesForMail)) {
            QFile::remove(f);
        }
        for (const QString &f : qAsConst(temporaryFilesForMail)) {
            QFile::remove(f);
        }
        delete message;
    }

  private:
    MimeMessage *message;
    QString filenameJPG;
    QList<QString> chartImagesFilenamesForMail;
    QList<QString> temporaryFilesForMail;
    homeform *toastTarget;
};
} // namespace

#ifndef STRAVA_CLIENT_ID
#define STRAVA_CLIENT_ID 7976
#if defined(WIN32)
#pragma message("DEFINE STRAVA_CLIENT_ID!!!")
#else
#pragma message "DEFINE STRAVA_CLIENT_ID!!!"
#endif
#endif
#define STRAVA_CLIENT_ID_S STRINGIFY(STRAVA_CLIENT_ID)

DataObject::DataObject(const QString &name, const QString &icon, const QString &value, bool writable, const QString &id,
                       int valueFontSize, int labelFontSize, const QString &valueFontColor, const QString &secondLine,
                       const int gridId, bool largeButton, QString largeButtonLabel, QString largeButtonColor) {
    m_name = name;
    m_icon = icon;
    m_value = value;
    m_secondLine = secondLine;
    m_writable = writable;
    m_id = id;
    m_valueFontSize = valueFontSize;
    m_valueFontColor = valueFontColor;
    m_labelFontSize = labelFontSize;
    m_gridId = gridId;
    m_largeButton = largeButton;
    m_largeButtonLabel = largeButtonLabel;
    m_largeButtonColor = largeButtonColor;

    emit plusNameChanged(plusName());   // NOTE: clazy-incorrecrt-emit
    emit minusNameChanged(minusName()); // NOTE: clazy-incorrecrt-emit
    emit identificatorChanged(identificator());
    emit largeButtonChanged(this->largeButton());
    emit largeButtonLabelChanged(this->largeButtonLabel());
    emit largeButtonColorChanged(this->largeButtonColor());
}

void DataObject::setName(const QString &v) {
    m_name = v;
    emit nameChanged(m_name);
}
void DataObject::setValue(const QString &v) {
    m_value = v;
    emit valueChanged(m_value);
}
void DataObject::setSecondLine(const QString &value) {
    m_secondLine = value;
    emit secondLineChanged(m_secondLine);
}
void DataObject::setValueFontSize(int value) {
    m_valueFontSize = value;
    emit valueFontSizeChanged(m_valueFontSize);
}
void DataObject::setValueFontColor(const QString &value) {
    m_valueFontColor = value;
    emit valueFontColorChanged(m_valueFontColor);
}
void DataObject::setLargeButtonColor(const QString &color) {
    m_largeButtonColor = color;
    emit largeButtonColorChanged(m_largeButtonColor);
}
void DataObject::setLargeButtonLabel(const QString &label) {
    m_largeButtonLabel = label;
    emit largeButtonLabelChanged(m_largeButtonLabel);
}
void DataObject::setLabelFontSize(int value) {
    m_labelFontSize = value;
    emit labelFontSizeChanged(m_labelFontSize);
}
void DataObject::setWritable(bool writable) {
    if (m_writable == writable) {
        return;
    }
    m_writable = writable;
    emit writableChanged(m_writable);
}
void DataObject::setGridId(int id) {
    m_gridId = id;
    emit gridIdChanged(m_gridId);
}
void DataObject::setVisible(bool visible) {
    m_visible = visible;
    emit visibleChanged(m_visible);
}

homeform::homeform(QQmlApplicationEngine *engine, bluetooth *bl) {
    m_singleton = this;
    // the Android notification prompt waits for the user to come back to QZ
    if (QGuiApplication *guiApp = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(guiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive && m_androidNotificationPromptPending) {
                m_androidNotificationPromptPending = false;
                setAndroidNotificationPromptRequested(true);
            }
        });
    }
    QSettings settings;
#ifdef Q_OS_ANDROID
    m_locationServices = QAndroidJniObject::callStaticMethod<jboolean>("org/cagnulen/qdomyoszwift/LocationHelper", "start",
                                              "(Landroid/content/Context;)Z", QtAndroid::androidContext().object());
    if(m_locationServices) {
        QSettings settings;
        // so if someone pressed the skip message but now he forgot to enable GPS it will prompt out
        settings.setValue(QZSettings::skipLocationServicesDialog, QZSettings::default_skipLocationServicesDialog);
    }
#endif

#ifdef Q_OS_IOS
    const int labelFontSize = 14;
    const int valueElapsedFontSize = 36;
#elif defined Q_OS_ANDROID
    const int labelFontSize = 16;
    const int valueElapsedFontSize = 36;
#else
    const int labelFontSize = 10;
    const int valueElapsedFontSize = 30;
#endif

    stravaAuthWebVisible = false;
    stravaWebVisibleChanged(stravaAuthWebVisible);
    intervalsicuAuthWebVisible = false;
    intervalsicuWebVisibleChanged(intervalsicuAuthWebVisible);

    QString innerId = QStringLiteral("inner");
    QString sKey = QStringLiteral("template_") + innerId + QStringLiteral("_" TEMPLATE_PRIVATE_WEBSERVER_ID "_");

    QString path = homeform::getWritableAppDir() + QStringLiteral("QZTemplates");
    this->userTemplateManager = TemplateInfoSenderBuilder::getInstance(
        QStringLiteral("user"), QStringList({path, QStringLiteral(":/templates/")}), this);

    settings.setValue(sKey + QStringLiteral("enabled"), true);
    settings.setValue(sKey + QStringLiteral("type"), TEMPLATE_TYPE_WEBSERVER);
    settings.setValue(sKey + QStringLiteral("port"), 0);
    this->innerTemplateManager =
        TemplateInfoSenderBuilder::getInstance(innerId, QStringList({QStringLiteral(":/inner_templates/")}), this);

    speed = new DataObject(QString(),
                           QStringLiteral("icons/icons/speed.png"), QStringLiteral("0.0"), true,
                           QStringLiteral("speed"), 48, labelFontSize);
    inclination = new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                                 QStringLiteral("0.0"), true, QStringLiteral("inclination"), 48, labelFontSize);
    negative_inclination = new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                                 QStringLiteral("0.0"), false, QStringLiteral("negative_inclination"), 48, labelFontSize);
    cadence = new DataObject(QString(), QStringLiteral("icons/icons/cadence.png"),
                             QStringLiteral("0"), false, QStringLiteral("cadence"), 48, labelFontSize);
    elevation = new DataObject(QString(),
                               QStringLiteral("icons/icons/elevationgain.png"), QStringLiteral("0"), false,
                               QStringLiteral("elevation"), 48, labelFontSize);
    calories = new DataObject(QString(), QStringLiteral("icons/icons/kcal.png"),
                              QStringLiteral("0"), false, QStringLiteral("calories"), 48, labelFontSize);
    odometer = new DataObject(QString(),
                              QStringLiteral("icons/icons/odometer.png"), QStringLiteral("0.0"), false,
                              QStringLiteral("odometer"), 48, labelFontSize);
    pace =
        new DataObject(QString(), QStringLiteral("icons/icons/pace.png"),
                       QStringLiteral("0:00"), false, QStringLiteral("pace"), 48, labelFontSize);

    avg_pace =
        new DataObject(QString(), QStringLiteral("icons/icons/pace.png"),
                       QStringLiteral("0:00"), false, QStringLiteral("avg_pace"), 48, labelFontSize);

    grade_adjusted_pace =
        new DataObject(QString(),
                       QStringLiteral("icons/icons/pace.png"), QStringLiteral("0:00"), false,
                       QStringLiteral("grade_adjusted_pace"), 48, labelFontSize);

    target_pace =
        new DataObject(QString(), QStringLiteral("icons/icons/pace.png"),
                       QStringLiteral("0:00"), false, QStringLiteral("pace"), 48, labelFontSize);

    pace_last500m = new DataObject(QString(),
                                   QStringLiteral("icons/icons/pace.png"), QStringLiteral("0:00"), false,
                                   QStringLiteral("pace"), 48, labelFontSize);

    resistance = new DataObject(QString(), QStringLiteral("icons/icons/resistance.png"),
                                QStringLiteral("0"), true, QStringLiteral("resistance"), 48, labelFontSize);
    peloton_resistance =
        new DataObject(QString(), QStringLiteral("icons/icons/resistance.png"),
                       QStringLiteral("0"), true, QStringLiteral("peloton_resistance"), 48, labelFontSize);
    target_resistance =
        new DataObject(QString(), QStringLiteral("icons/icons/resistance.png"), QStringLiteral("0"),
                       true, QStringLiteral("target_resistance"), 48, labelFontSize);
    target_peloton_resistance =
        new DataObject(QString(), QStringLiteral("icons/icons/resistance.png"),
                       QStringLiteral("0"), false, QStringLiteral("target_peloton_resistance"), 48, labelFontSize);
    target_cadence = new DataObject(QString(), QStringLiteral("icons/icons/cadence.png"),
                                    QStringLiteral("0"), false, QStringLiteral("target_cadence"), 48, labelFontSize);
    target_power = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                  QStringLiteral("0"), true, QStringLiteral("target_power"), 48, labelFontSize);
    target_zone = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("1"),
                                 true, QStringLiteral("target_zone"), 48, labelFontSize);
    target_speed = new DataObject(QString(),
                                  QStringLiteral("icons/icons/speed.png"), QStringLiteral("0.0"), true,
                                  QStringLiteral("target_speed"), 48, labelFontSize);
    target_incline =
        new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                       QStringLiteral("0.0"), true, QStringLiteral("target_inclination"), 48, labelFontSize);

    watt = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"), false,
                          QStringLiteral("watt"), 48, labelFontSize);
    weightLoss = new DataObject(QString(),
                                QStringLiteral("icons/icons/kcal.png"), QStringLiteral("0"), false,
                                QStringLiteral("weight_loss"), 48, labelFontSize);
    avgWatt = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"),
                             false, QStringLiteral("avgWatt"), 48, labelFontSize);
    avgWattLap = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                QStringLiteral("0"), false, QStringLiteral("avgWattLap"), 48, labelFontSize);
    wattKg = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"),
                            false, QStringLiteral("watt_kg"), 48, labelFontSize);
    ftp = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"), false,
                         QStringLiteral("ftp"), 48, labelFontSize);
    heart = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                           QStringLiteral("0"), false, QStringLiteral("heart"), 48, labelFontSize);
    fan = new DataObject(QString(), QStringLiteral("icons/icons/fan.png"), QStringLiteral("0"), true,
                         QStringLiteral("fan"), 48, labelFontSize);
    jouls = new DataObject(QString(), QStringLiteral("icons/icons/joul.png"), QStringLiteral("0"), false,
                           QStringLiteral("joul"), 48, labelFontSize);
    elapsed =
        new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0:00:00"),
                       false, QStringLiteral("elapsed"), valueElapsedFontSize, labelFontSize);
    moving_time =
        new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0:00:00"),
                       false, QStringLiteral("moving_time"), valueElapsedFontSize, labelFontSize);
    datetime = new DataObject(QString(), QStringLiteral("icons/icons/clock.png"),
                              QTime::currentTime().toString(QStringLiteral("hh:mm:ss")), false,
                              QStringLiteral("datetime"), valueElapsedFontSize, labelFontSize);
    lapElapsed = new DataObject(QString(), QStringLiteral("icons/icons/clock.png"),
                                QStringLiteral("0:00:00"), false, QStringLiteral("lapElapsed"), valueElapsedFontSize,
                                labelFontSize);
    remaningTimeTrainingProgramCurrentRow = new DataObject(
        QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0:00:00"), true,
        QStringLiteral("remainingtimetrainprogramrow"), valueElapsedFontSize, labelFontSize);

    nextRows = new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QString(QChar(0x2013)),
                       false, QStringLiteral("nextrows"), valueElapsedFontSize, labelFontSize);

    mets = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"), false,
                          QStringLiteral("mets"), 48, labelFontSize);
    targetMets = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                QStringLiteral("0"), false, QStringLiteral("targetmets"), 48, labelFontSize);
    rss = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                QStringLiteral("0"), false, QStringLiteral("rss"), 48, labelFontSize);
    steeringAngle = new DataObject(QString(), QStringLiteral("icons/icons/cadence.png"),
                                   QStringLiteral("0"), false, QStringLiteral("steeringangle"), 48, labelFontSize);
    peloton_offset =
        new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0"),
                       true, QStringLiteral("peloton_offset"), valueElapsedFontSize, labelFontSize);
    peloton_remaining =
        new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0"),
                       true, QStringLiteral("peloton_remaining"), valueElapsedFontSize, labelFontSize);
    strokesCount = new DataObject(QString(), QStringLiteral("icons/icons/cadence.png"),
                                  QStringLiteral("0"), false, QStringLiteral("strokes_count"), 48, labelFontSize);
    strokesLength = new DataObject(QString(), QStringLiteral("icons/icons/cadence.png"),
                                   QStringLiteral("0"), false, QStringLiteral("strokes_length"), 48, labelFontSize);
    gears = new DataObject(QString(), QStringLiteral("icons/icons/elevationgain.png"),
                           QStringLiteral("0"), true, QStringLiteral("gears"), 48, labelFontSize);
    biggearsPlus = new DataObject(QString(), QStringLiteral("icons/icons/elevationgain.png"),
                                  QStringLiteral("0"), true, QStringLiteral("biggearsplus"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Gear +", QStringLiteral("red"));
    biggearsMinus = new DataObject(QString(), QStringLiteral("icons/icons/elevationgain.png"),
                                  QStringLiteral("0"), true, QStringLiteral("biggearsminus"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Gear -", QStringLiteral("green"));
    autoVirtualShiftingCruise = new DataObject(QString(), QStringLiteral("icons/icons/speed.png"),
                                              QStringLiteral("0"), true, QStringLiteral("autoVirtualShiftingCruise"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Cruise", QStringLiteral("red"));
    autoVirtualShiftingClimb = new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                                             QStringLiteral("0"), true, QStringLiteral("autoVirtualShiftingClimb"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Climb", QStringLiteral("red"));
    autoVirtualShiftingSprint = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                              QStringLiteral("0"), true, QStringLiteral("autoVirtualShiftingSprint"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Sprint", QStringLiteral("red"));
    powerAvg = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                             QStringLiteral("0"), true, QStringLiteral("powerAvg"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, tr("Off"), QStringLiteral("grey"));
    hrv = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                         QStringLiteral("0"), false, QStringLiteral("hrv"), 48, labelFontSize);
    blackScreen = new DataObject(
        "", "", "", false, QStringLiteral("black_screen"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true, QStringLiteral("BLACK SCREEN"), "#696969");
    pidHR = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                           QStringLiteral("0"), true, QStringLiteral("pid_hr"), 48, labelFontSize);
    extIncline = new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                                QStringLiteral("0.0"), true, QStringLiteral("external_inclination"), 48, labelFontSize);
    instantaneousStrideLengthCM =
        new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                       QStringLiteral("0"), false, QStringLiteral("stride_length"), 48, labelFontSize);
    groundContactMS = new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                                     QStringLiteral("0"), false, QStringLiteral("ground_contact"), 48, labelFontSize);
    verticalOscillationMM =
        new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                       QStringLiteral("0"), false, QStringLiteral("vertical_oscillation"), 48, labelFontSize);

    stepCount =
        new DataObject(QString(), QStringLiteral("icons/icons/pace.png"),
                       QStringLiteral("0"), false, QStringLiteral("step_count"), 48, labelFontSize);

    ergMode = new DataObject(
        "", "", "", false, QStringLiteral("erg_mode"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true, QStringLiteral("ERG MODE"), "#696969");

    preset_resistance_1 = new DataObject(
        "", "", "", false, QStringLiteral("preset_resistance_1"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_resistance_1_label, QZSettings::default_tile_preset_resistance_1_label)
            .toString(),
        settings.value(QZSettings::tile_preset_resistance_1_color, QZSettings::default_tile_preset_resistance_1_color)
            .toString());
    preset_resistance_2 = new DataObject(
        "", "", "", false, QStringLiteral("preset_resistance_2"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_resistance_2_label, QZSettings::default_tile_preset_resistance_2_label)
            .toString(),
        settings.value(QZSettings::tile_preset_resistance_2_color, QZSettings::default_tile_preset_resistance_2_color)
            .toString());
    preset_resistance_3 = new DataObject(
        "", "", "", false, QStringLiteral("preset_resistance_3"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_resistance_3_label, QZSettings::default_tile_preset_resistance_3_label)
            .toString(),
        settings.value(QZSettings::tile_preset_resistance_3_color, QZSettings::default_tile_preset_resistance_3_color)
            .toString());
    preset_resistance_4 = new DataObject(
        "", "", "", false, QStringLiteral("preset_resistance_4"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_resistance_4_label, QZSettings::default_tile_preset_resistance_4_label)
            .toString(),
        settings.value(QZSettings::tile_preset_resistance_4_color, QZSettings::default_tile_preset_resistance_4_color)
            .toString());
    preset_resistance_5 = new DataObject(
        "", "", "", false, QStringLiteral("preset_resistance_5"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_resistance_5_label, QZSettings::default_tile_preset_resistance_5_label)
            .toString(),
        settings.value(QZSettings::tile_preset_resistance_5_color, QZSettings::default_tile_preset_resistance_5_color)
            .toString());
    preset_speed_1 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_1"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_1_label, QZSettings::default_tile_preset_speed_1_label).toString(),
        settings.value(QZSettings::tile_preset_speed_1_color, QZSettings::default_tile_preset_speed_1_color)
            .toString());
    preset_speed_2 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_2"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_2_label, QZSettings::default_tile_preset_speed_2_label).toString(),
        settings.value(QZSettings::tile_preset_speed_2_color, QZSettings::default_tile_preset_speed_2_color)
            .toString());
    preset_speed_3 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_3"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_3_label, QZSettings::default_tile_preset_speed_3_label).toString(),
        settings.value(QZSettings::tile_preset_speed_3_color, QZSettings::default_tile_preset_speed_3_color)
            .toString());
    preset_speed_4 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_4"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_4_label, QZSettings::default_tile_preset_speed_4_label).toString(),
        settings.value(QZSettings::tile_preset_speed_4_color, QZSettings::default_tile_preset_speed_4_color)
            .toString());
    preset_speed_5 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_5"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_5_label, QZSettings::default_tile_preset_speed_5_label).toString(),
        settings.value(QZSettings::tile_preset_speed_5_color, QZSettings::default_tile_preset_speed_5_color)
            .toString());
    preset_speed_6 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_6"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_6_label, QZSettings::default_tile_preset_speed_6_label).toString(),
        settings.value(QZSettings::tile_preset_speed_6_color, QZSettings::default_tile_preset_speed_6_color)
            .toString());
    preset_speed_7 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_7"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_7_label, QZSettings::default_tile_preset_speed_7_label).toString(),
        settings.value(QZSettings::tile_preset_speed_7_color, QZSettings::default_tile_preset_speed_7_color)
            .toString());
    preset_speed_8 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_8"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_8_label, QZSettings::default_tile_preset_speed_8_label).toString(),
        settings.value(QZSettings::tile_preset_speed_8_color, QZSettings::default_tile_preset_speed_8_color)
            .toString());
    preset_speed_9 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_9"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_9_label, QZSettings::default_tile_preset_speed_9_label).toString(),
        settings.value(QZSettings::tile_preset_speed_9_color, QZSettings::default_tile_preset_speed_9_color)
            .toString());
    preset_speed_10 = new DataObject(
        "", "", "", false, QStringLiteral("preset_speed_10"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_speed_10_label, QZSettings::default_tile_preset_speed_10_label).toString(),
        settings.value(QZSettings::tile_preset_speed_10_color, QZSettings::default_tile_preset_speed_10_color)
            .toString());
    preset_inclination_1 = new DataObject(
        "", "", "", false, QStringLiteral("preset_inclination_1"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_inclination_1_label, QZSettings::default_tile_preset_inclination_1_label)
            .toString(),
        settings.value(QZSettings::tile_preset_inclination_1_color, QZSettings::default_tile_preset_inclination_1_color)
            .toString());
    preset_inclination_2 = new DataObject(
        "", "", "", false, QStringLiteral("preset_inclination_2"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_inclination_2_label, QZSettings::default_tile_preset_inclination_2_label)
            .toString(),
        settings.value(QZSettings::tile_preset_inclination_2_color, QZSettings::default_tile_preset_inclination_2_color)
            .toString());
    preset_inclination_3 = new DataObject(
        "", "", "", false, QStringLiteral("preset_inclination_3"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_inclination_3_label, QZSettings::default_tile_preset_inclination_3_label)
            .toString(),
        settings.value(QZSettings::tile_preset_inclination_3_color, QZSettings::default_tile_preset_inclination_3_color)
            .toString());
    preset_inclination_4 = new DataObject(
        "", "", "", false, QStringLiteral("preset_inclination_4"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_inclination_4_label, QZSettings::default_tile_preset_inclination_4_label)
            .toString(),
        settings.value(QZSettings::tile_preset_inclination_4_color, QZSettings::default_tile_preset_inclination_4_color)
            .toString());
    preset_inclination_5 = new DataObject(
        "", "", "", false, QStringLiteral("preset_inclination_5"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_inclination_5_label, QZSettings::default_tile_preset_inclination_5_label)
            .toString(),
        settings.value(QZSettings::tile_preset_inclination_5_color, QZSettings::default_tile_preset_inclination_5_color)
            .toString());
    preset_powerzone_1 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_1"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_1_label, QZSettings::default_tile_preset_powerzone_1_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_1_color, QZSettings::default_tile_preset_powerzone_1_color).toString());

    preset_powerzone_2 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_2"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_2_label, QZSettings::default_tile_preset_powerzone_2_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_2_color, QZSettings::default_tile_preset_powerzone_2_color).toString());

    preset_powerzone_3 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_3"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_3_label, QZSettings::default_tile_preset_powerzone_3_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_3_color, QZSettings::default_tile_preset_powerzone_3_color).toString());

    preset_powerzone_4 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_4"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_4_label, QZSettings::default_tile_preset_powerzone_4_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_4_color, QZSettings::default_tile_preset_powerzone_4_color).toString());

    preset_powerzone_5 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_5"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_5_label, QZSettings::default_tile_preset_powerzone_5_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_5_color, QZSettings::default_tile_preset_powerzone_5_color).toString());

    preset_powerzone_6 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_6"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_6_label, QZSettings::default_tile_preset_powerzone_6_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_6_color, QZSettings::default_tile_preset_powerzone_6_color).toString());

    preset_powerzone_7 = new DataObject(
        "", "", "", false, QStringLiteral("preset_powerzone_7"), 48, labelFontSize, QStringLiteral("white"),
        QLatin1String(""), 0, true,
        settings.value(QZSettings::tile_preset_powerzone_7_label, QZSettings::default_tile_preset_powerzone_7_label).toString(),
        settings.value(QZSettings::tile_preset_powerzone_7_color, QZSettings::default_tile_preset_powerzone_7_color).toString());

    tile_hr_time_in_zone_1 = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                                            QStringLiteral("0:00:00"), false, QStringLiteral("tile_hr_time_in_zone_1"), valueElapsedFontSize, labelFontSize);

    tile_hr_time_in_zone_2 = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                                            QStringLiteral("0:00:00"), false, QStringLiteral("tile_hr_time_in_zone_2"), valueElapsedFontSize, labelFontSize);

    tile_hr_time_in_zone_3 = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                                            QStringLiteral("0:00:00"), false, QStringLiteral("tile_hr_time_in_zone_3"), valueElapsedFontSize, labelFontSize);

    tile_hr_time_in_zone_4 = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                                            QStringLiteral("0:00:00"), false, QStringLiteral("tile_hr_time_in_zone_4"), valueElapsedFontSize, labelFontSize);

    tile_hr_time_in_zone_5 = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                                            QStringLiteral("0:00:00"), false, QStringLiteral("tile_hr_time_in_zone_5"), valueElapsedFontSize, labelFontSize);

    tile_heat_time_in_zone_1 = new DataObject(QString(), QStringLiteral("icons/icons/fan.png"),
                                              QStringLiteral("0:00:00"), false, QStringLiteral("tile_heat_time_in_zone_1"), valueElapsedFontSize, labelFontSize);

    tile_heat_time_in_zone_2 = new DataObject(QString(), QStringLiteral("icons/icons/fan.png"),
                                              QStringLiteral("0:00:00"), false, QStringLiteral("tile_heat_time_in_zone_2"), valueElapsedFontSize, labelFontSize);

    tile_heat_time_in_zone_3 = new DataObject(QString(), QStringLiteral("icons/icons/fan.png"),
                                              QStringLiteral("0:00:00"), false, QStringLiteral("tile_heat_time_in_zone_3"), valueElapsedFontSize, labelFontSize);

    tile_heat_time_in_zone_4 = new DataObject(QString(), QStringLiteral("icons/icons/fan.png"),
                                              QStringLiteral("0:00:00"), false, QStringLiteral("tile_heat_time_in_zone_4"), valueElapsedFontSize, labelFontSize);

    coreTemperature = new DataObject(QString(), QStringLiteral("icons/icons/heart_red.png"),
                                  QStringLiteral("0"), false, QStringLiteral("coretemperature"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""));

    setTileNames();

    if (!settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {

        m_topBarHeight = 0;
        emit topBarHeightChanged(m_topBarHeight); // NOTE: clazy-incorrecrt-emit
        m_info = QLatin1String("");
        m_infoFoundDevice.clear();
        emit infoChanged(m_info); // NOTE: clazy-incorrecrt-emit
    }

    stravaPelotonActivityName = QLatin1String("");
    stravaPelotonInstructorName = QLatin1String("");
    activityDescription = QLatin1String("");
    stravaWorkoutName = QLatin1String("");
    movieFileName = QUrl("");

#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS)) || (defined(Q_OS_ANDROID) && defined(LICENSE))
#ifndef STEAM_STORE
    connect(engine, &QQmlApplicationEngine::quit, &QGuiApplication::quit);
    connect(&tLicense, &QTimer::timeout, this, &homeform::licenseTimeout);
    tLicense.start(600000);
    licenseRequest();
#endif
#endif

    this->bluetoothManager = bl;
    this->engine = engine;
    connect(bluetoothManager, &bluetooth::bluetoothDeviceConnected, this, &homeform::bluetoothDeviceConnected);
    connect(bluetoothManager, &bluetooth::bluetoothDeviceDisconnected, this, &homeform::bluetoothDeviceDisconnected);
    connect(bluetoothManager, &bluetooth::deviceFound, this, &homeform::deviceFound);
    connect(bluetoothManager, &bluetooth::manualDeviceNotFound, this, [this](const QString &name) {
        setToastRequested(
            QObject::tr("QZ is looking for %1. Please wake it up or change this device under the Manual Device "
                        "setting in Advanced Settings.")
                .arg(name));
    });
    connect(bluetoothManager, &bluetooth::deviceConnected, this, &homeform::deviceConnected);
    connect(bluetoothManager, &bluetooth::heartRateSensorFound, this, &homeform::heartRateSensorFound);
    connect(bluetoothManager, &bluetooth::ftmsAccessoryConnected, this, &homeform::ftmsAccessoryConnected);
    connect(bluetoothManager, &bluetooth::deviceConnected, this, &homeform::trainProgramSignals);
    connect(this, &homeform::workoutNameChanged, this->userTemplateManager,
            &TemplateInfoSenderBuilder::onWorkoutNameChanged);
    connect(this, &homeform::workoutStartDateChanged, this->userTemplateManager,
            &TemplateInfoSenderBuilder::onWorkoutStartDate);
    connect(this, &homeform::instructorNameChanged, this->userTemplateManager,
            &TemplateInfoSenderBuilder::onInstructorName);
    connect(this, &homeform::workoutEventStateChanged, this->userTemplateManager,
            &TemplateInfoSenderBuilder::workoutEventStateChanged);
    connect(this->userTemplateManager, &TemplateInfoSenderBuilder::activityDescriptionChanged, this,
            &homeform::setActivityDescription);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::chartSaved, this, &homeform::chartSaved);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::lap, this, &homeform::Lap);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::floatingClose, this, &homeform::floatingOpen);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::autoResistance, this,
            &homeform::toggleAutoResistance);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::chartFullscreenChanged, this,
            &homeform::chartFullscreenChanged);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::pelotonOffset_Plus, this,
            &homeform::pelotonOffset_Plus);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::pelotonOffset_Minus, this,
            &homeform::pelotonOffset_Minus);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::gears_Plus, this, &homeform::gearUp);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::gears_Minus, this, &homeform::gearDown);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::speed_Plus, this, &homeform::speedPlus);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::speed_Minus, this, &homeform::speedMinus);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::inclination_Plus, this, &homeform::inclinationPlus);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::inclination_Minus, this, &homeform::inclinationMinus);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::resistance_Plus, this, [this]() { Plus(QStringLiteral("resistance")); });
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::resistance_Minus, this, [this]() { Minus(QStringLiteral("resistance")); });
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::pelotonOffset, this, &homeform::pelotonOffset);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::pelotonAskStart, this, &homeform::pelotonAskStart);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::peloton_start_workout, this,
            &homeform::peloton_start_workout);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::peloton_abort_workout, this,
            &homeform::peloton_abort_workout);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::Start, this, &homeform::StartRequested);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::Pause, this, &homeform::Start);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::Stop, this, &homeform::StopRequested);
    connect(this, &homeform::workoutNameChanged, this->innerTemplateManager,
            &TemplateInfoSenderBuilder::onWorkoutNameChanged);
    connect(this, &homeform::workoutStartDateChanged, this->innerTemplateManager,
            &TemplateInfoSenderBuilder::onWorkoutStartDate);
    connect(this, &homeform::instructorNameChanged, this->innerTemplateManager,
            &TemplateInfoSenderBuilder::onInstructorName);
    connect(this, &homeform::workoutEventStateChanged, this->innerTemplateManager,
            &TemplateInfoSenderBuilder::workoutEventStateChanged);
    connect(this->innerTemplateManager, &TemplateInfoSenderBuilder::activityDescriptionChanged, this,
            &homeform::setActivityDescription);
    engine->rootContext()->setContextProperty(QStringLiteral("rootItem"), (QObject *)this);
    connect(this, &homeform::restoreDefaultWheelDiameter, this, &homeform::handleRestoreDefaultWheelDiameter);

    this->trainProgram = new trainprogram(QList<trainrow>(), bl);

    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &homeform::update);
    timer->start(1s);

    backupTimer = new QTimer(this);
    connect(backupTimer, &QTimer::timeout, this, &homeform::backup);
    backupTimer->start(1min);

    automaticShiftingTimer = new QTimer(this);
    connect(automaticShiftingTimer, &QTimer::timeout, this, &homeform::ten_hz);
    
    if (settings.value(QZSettings::automatic_virtual_shifting_enabled, QZSettings::default_automatic_virtual_shifting_enabled).toBool()) {
        automaticShiftingTimer->start(100); // 100ms = 10Hz
    }

    if (settings.value(QZSettings::trainprogram_clipboard_workout_enabled,
                       QZSettings::default_trainprogram_clipboard_workout_enabled)
            .toBool()) {
        clipboardWorkoutTimer = new QTimer(this);
        connect(clipboardWorkoutTimer, &QTimer::timeout, this, &homeform::checkClipboardForWorkout);
        clipboardWorkoutTimer->start(5s);
    }

    // Initialize FIT backup thread
    fitBackupThread = new QThread(this);
    fitBackupWriter = new FitBackupWriter();
    fitBackupWriter->moveToThread(fitBackupThread);
    fitBackupThread->start();

    QObject *rootObject = engine->rootObjects().constFirst();
    QObject *home = rootObject->findChild<QObject *>(QStringLiteral("home"));
    QObject *stack = rootObject;
    engine->rootContext()->setContextProperty("pathController", &pathController);
    QObject::connect(home, SIGNAL(start_clicked()), this, SLOT(StartFromButton()));
    QObject::connect(home, SIGNAL(stop_clicked()), this, SLOT(Stop()));
    QObject::connect(stack, SIGNAL(trainprogram_open_clicked(QUrl)), this, SLOT(trainprogram_open_clicked(QUrl)));
    QObject::connect(stack, SIGNAL(trainprogram_open_other_folder(QUrl)), this, SLOT(trainprogram_open_other_folder(QUrl)));
    QObject::connect(stack, SIGNAL(gpx_open_other_folder(QUrl)), this, SLOT(gpx_open_other_folder(QUrl)));
    QObject::connect(stack, SIGNAL(profile_open_clicked(QUrl)), this, SLOT(profile_open_clicked(QUrl)));
    QObject::connect(stack, SIGNAL(trainprogram_preview(QUrl)), this, SLOT(trainprogram_preview(QUrl)));
    QObject::connect(stack, SIGNAL(gpxpreview_open_clicked(QUrl)), this, SLOT(gpxpreview_open_clicked(QUrl)));
    QObject::connect(stack, SIGNAL(fitfile_preview_clicked(QUrl)), this, SLOT(fitfile_preview_clicked(QUrl)));
    QObject::connect(stack, SIGNAL(trainprogram_zwo_loaded(QString)), this, SLOT(trainprogram_zwo_loaded(QString)));
    QObject::connect(stack, SIGNAL(trainprogram_autostart_requested()), this, SLOT(trainprogram_autostart_requested()));
    QObject::connect(stack, SIGNAL(gpx_open_clicked(QUrl)), this, SLOT(gpx_open_clicked(QUrl)));
    QObject::connect(stack, SIGNAL(gpx_save_clicked()), this, SLOT(gpx_save_clicked()));
    QObject::connect(stack, SIGNAL(fit_save_clicked()), this, SLOT(fit_save_clicked()));
    QObject::connect(stack, SIGNAL(strava_connect_clicked()), this, SLOT(strava_connect_clicked()));
    QObject::connect(stack, SIGNAL(refresh_bluetooth_devices_clicked()), this,
                     SLOT(refresh_bluetooth_devices_clicked()));
    QObject::connect(home, SIGNAL(lap_clicked()), this, SLOT(Lap()));
    QObject::connect(home, SIGNAL(peloton_start_workout()), this, SLOT(peloton_start_workout()));
    QObject::connect(home, SIGNAL(peloton_abort_workout()), this, SLOT(peloton_abort_workout()));
    QObject::connect(stack, SIGNAL(loadSettings(QUrl)), this, SLOT(loadSettings(QUrl)));
    QObject::connect(stack, SIGNAL(saveSettings(QUrl)), this, SLOT(saveSettings(QUrl)));
    QObject::connect(stack, SIGNAL(deleteSettings(QUrl)), this, SLOT(deleteSettings(QUrl)));
    QObject::connect(stack, SIGNAL(restoreSettings()), this, SLOT(restoreSettings()));
    QObject::connect(stack, SIGNAL(saveProfile(QString)), this, SLOT(saveProfile(QString)));
    QObject::connect(stack, SIGNAL(restart()), this, SLOT(restart()));

    QObject::connect(stack, SIGNAL(volumeUp()), this, SLOT(volumeUp()));
    QObject::connect(stack, SIGNAL(volumeDown()), this, SLOT(volumeDown()));
    QObject::connect(stack, SIGNAL(keyMediaPrevious()), this, SLOT(keyMediaPrevious()));
    QObject::connect(stack, SIGNAL(keyMediaNext()), this, SLOT(keyMediaNext()));
    QObject::connect(stack, SIGNAL(floatingOpen()), this, SLOT(floatingOpen()));
    QObject::connect(stack, SIGNAL(floatingRestyle()), this, SLOT(floatingRestyle()));
    // the theme of the web pages (ui.webTheme): a page open in a browser takes a new one from QZ
    if (QObject *ui = stack->property("ui").value<QObject *>())
        innerTemplateManager->followWebTheme(ui);
    QObject::connect(stack, SIGNAL(openFloatingWindowBrowser()), this, SLOT(openFloatingWindowBrowser()));
    QObject::connect(stack, SIGNAL(strava_upload_file_prepare()), this, SLOT(strava_upload_file_prepare()));
    QObject::connect(stack, SIGNAL(intervalsicu_connect_clicked()), this, SLOT(intervalsicu_connect_clicked()));
    QObject::connect(stack, SIGNAL(intervalsicu_upload_file_prepare()), this, SLOT(intervalsicu_upload_file_prepare()));
    QObject::connect(stack, SIGNAL(intervalsicu_download_todays_workout_clicked()), this, SLOT(intervalsicu_download_todays_workout_clicked()));

    qDebug() << "homeform constructor events linked";

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    QObject::connect(engine, &QQmlApplicationEngine::quit, &QGuiApplication::quit);
#endif

    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
        emit stopIconChanged(stopIcon());     // NOTE: clazy-incorrecrt-emit
        emit stopTextChanged(stopText());     // NOTE: clazy-incorrecrt-emit
        emit startIconChanged(startIcon());   // NOTE: clazy-incorrecrt-emit
        emit startTextChanged(startText());   // NOTE: clazy-incorrecrt-emit
        emit startColorChanged(startColor()); // NOTE: clazy-incorrecrt-emit
        emit stopColorChanged(stopColor());   // NOTE: clazy-incorrecrt-emit
    }

    emit tile_orderChanged(tile_order()); // NOTE: clazy-incorrecrt-emit

    pelotonHandler = new peloton(bl);
    connect(pelotonHandler, &peloton::workoutStarted, this, &homeform::pelotonWorkoutStarted);
    connect(pelotonHandler, &peloton::workoutChanged, this, &homeform::pelotonWorkoutChanged);
    connect(pelotonHandler, &peloton::loginState, this, &homeform::pelotonLoginState);
    connect(pelotonHandler, &peloton::pzpLoginState, this, &homeform::pzpLoginState);
    connect(pelotonHandler, &peloton::pelotonAuthUrlChanged, this, &homeform::pelotonAuthUrlChanged);
    connect(pelotonHandler, &peloton::pelotonWebVisibleChanged, this, &homeform::pelotonWebVisibleChanged);
    connect(stack, SIGNAL(peloton_connect_clicked()), pelotonHandler, SLOT(peloton_connect_clicked()));

    // copying bundles zwo files in the right path if necessary
    QDirIterator itZwo(":/zwo/");
    QDir().mkdir(getWritableAppDir() + "training/");
    while (itZwo.hasNext()) {
        qDebug() << itZwo.next() << itZwo.fileName();
        QString targetPath = getWritableAppDir() + "training/" + itZwo.fileName();
        QString markerPath = getWritableAppDir() + "training/.deleted_" + itZwo.fileName();
        // Only copy if file doesn't exist AND no deletion marker exists
        if (!QFile(targetPath).exists() && !QFile(markerPath).exists()) {
            QFile::copy(":/zwo/" + itZwo.fileName(), targetPath);
        }
        makeBundledCopyWritable(targetPath);
    }

    QDirIterator itGpx(":/gpx/");
    QDir().mkdir(getWritableAppDir() + "gpx/");
    while (itGpx.hasNext()) {
        qDebug() << itGpx.next() << itGpx.fileName();
        QString targetPath = getWritableAppDir() + "gpx/" + itGpx.fileName();
        QString markerPath = getWritableAppDir() + "gpx/.deleted_" + itGpx.fileName();
        // Only copy if file doesn't exist AND no deletion marker exists
        if (!QFile(targetPath).exists() && !QFile(markerPath).exists()) {
            QFile::copy(":/gpx/" + itGpx.fileName(), targetPath);
        }
        makeBundledCopyWritable(targetPath);
    }

#ifdef Q_OS_WIN
    // deletion markers that earlier versions left visible
    QDirIterator itMarker(getWritableAppDir() + "training", QStringList() << QStringLiteral(".deleted_*"),
                          QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (itMarker.hasNext()) {
        hideDeletionMarker(itMarker.next());
    }
#endif

    removeOldWorkoutImages();

    QDirIterator itFit(getWritableAppDir(), QStringList() << "*.fit", QDir::Files);
    qDebug() << itFit.path();
    QDir().mkdir(getWritableAppDir() + "fit");
    while (itFit.hasNext()) {
        qDebug() << itFit.filePath() << itFit.fileName() << itFit.filePath().replace(itFit.path(), "");
        if (!QFile(getWritableAppDir() + "fit/" + itFit.next().replace(itFit.path(), "")).exists() && !itFit.fileName().contains("backup")) {
            if(QFile::copy(itFit.filePath(), getWritableAppDir() + "fit/" + itFit.filePath().replace(itFit.path(), "")))
                QFile::remove(itFit.filePath());
        }
    }


#ifdef Q_OS_ANDROID

    QString bluetoothName = getBluetoothName();
    qDebug() << "getBluetoothName()" << bluetoothName;

    QRegularExpression regex("^[A-Za-z0-9 ]+$");
    if(bluetoothName.length() > 9 || !regex.match(bluetoothName).hasMatch()) {
        setToastRequested(QObject::tr("Bluetooth name too long, change it to a 4 letters one in the android settings and use only A-Z or 0-9 characters"));
    }
    
    // Android 14 restrics access to /Android/data folder
    bool android_documents_folder = settings.value(QZSettings::android_documents_folder, QZSettings::default_android_documents_folder).toBool();
    if (android_documents_folder || QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::Android, 14)) {
        QDirIterator itAndroid(getAndroidDataAppDir(), QDirIterator::Subdirectories);
        QDir().mkdir(getWritableAppDir());
        QDir().mkdir(getProfileDir());
        while (itAndroid.hasNext()) {
            qDebug() << itAndroid.filePath() << itAndroid.fileName() << itAndroid.filePath().replace(itAndroid.path(), "");
            if (!QFile(getWritableAppDir() + itAndroid.next().replace(itAndroid.path(), "")).exists()) {
                if(QFile::copy(itAndroid.filePath(), getWritableAppDir() + itAndroid.filePath().replace(itAndroid.path(), "")))
                       QFile::remove(itAndroid.filePath());
            }
        }
    }
#endif

    m_historyDatabasePath = historyDatabasePath();
    fitProcessor = new FitDatabaseProcessor(m_historyDatabasePath);
    connect(fitProcessor, &FitDatabaseProcessor::fileProcessed,
            this, [](const QString& filename) {
                qDebug() << "FitDatabaseProcessor Processing:" << filename;
            });
    // the history page shows it: the new files of the fit folder at start, the files of an import
    connect(fitProcessor, &FitDatabaseProcessor::progress,
            this, [this](int processed, int total) {
                qDebug() << "FitDatabaseProcessor Progress:" << processed << "/" << total;
                setFitImportProgress(true, processed, total);
            });
    connect(fitProcessor, &FitDatabaseProcessor::error,
            this, [](const QString& error) {
                qDebug() << "FitDatabaseProcessor Error:" << error;
            });
    workoutModel = new WorkoutModel(m_historyDatabasePath);
    engine->rootContext()->setContextProperty("workoutModel", workoutModel);
    
    connect(fitProcessor, &FitDatabaseProcessor::processingStopped,
            this, [this]() {
                qDebug() << "FitDatabaseProcessor Processing stopped - refreshing workout model";
                setFitImportProgress(true, 0, 0);
                workoutModel->setDatabaseProcessing(false);
                workoutModel->refresh();
                if (!m_historyRecoveryChecked) {
                    m_historyRecoveryChecked = true;
                    // asked on the history page, where the missing workouts are noticed: on a
                    // spare database (ddb.sqlite of a previous install is there) that holds no
                    // workout yet. "New file" alone is not enough: a spare left by an earlier
                    // test install may still open with its old content.
                    m_historyRecoveryPending =
                        m_historyDatabasePath != getWritableAppDir() + QStringLiteral("ddb.sqlite") &&
                        historyWorkoutCount() == 0;
                    maybeOfferHistoryRecovery();
                }
            });
    connect(fitProcessor, &FitDatabaseProcessor::importFinished,
            this, [this](int added, int alreadyInHistory, int unreadable, bool databaseOpen) {
                qDebug() << "FitDatabaseProcessor import: added" << added << "already" << alreadyInHistory
                         << "unreadable" << unreadable << "database open" << databaseOpen;
                setFitImportProgress(true, 0, 0);
                setFitImportRunning(false);
                const bool quiet = m_fitImportQuiet;
                m_fitImportQuiet = false;
                workoutModel->refresh();
                if (!databaseOpen) {
                    setToastRequested(tr("The workout history database could not be opened."));
                    return;
                }
                if (quiet && added == 0) {
                    return;
                }
                QString message = tr("Workouts imported: %1.").arg(added);
                if (alreadyInHistory > 0) {
                    message += QStringLiteral(" ") + tr("Already in the history: %1.").arg(alreadyInHistory);
                }
                if (unreadable > 0) {
                    message += QStringLiteral(" ") + tr("Without workout data: %1.").arg(unreadable);
                }
                setToastRequested(message);
            });
    fitProcessor->processDirectory(getWritableAppDir() + "fit");

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QBluetoothDeviceInfo b;
    deviceConnected(b);
#endif

    if (settings.value(QZSettings::peloton_bike_ocr, QZSettings::default_peloton_bike_ocr).toBool()) {
        QBluetoothDeviceInfo b;
        deviceConnected(b);
    }

#ifndef Q_OS_IOS
    iphone_browser = new QMdnsEngine::Browser(&iphone_server, "_qz_iphone._tcp.local.", &iphone_cache);

    QObject::connect(iphone_browser, &QMdnsEngine::Browser::serviceAdded, [](const QMdnsEngine::Service &service) {
        homeform::singleton()->iphone_service = service;
        qDebug() << service.name() << service.hostname() << service.port() << "discovered!";

        if (homeform::singleton()->iphone_resolver)
            delete homeform::singleton()->iphone_resolver;
        homeform::singleton()->iphone_resolver = new QMdnsEngine::Resolver(
            &homeform::singleton()->iphone_server, service.hostname(), &homeform::singleton()->iphone_cache);
        QObject::connect(homeform::singleton()->iphone_resolver, &QMdnsEngine::Resolver::resolved,
                         [](const QHostAddress &address) {
                             qDebug() << "resolved to" << address;
                             if (address.protocol() == QAbstractSocket::IPv4Protocol &&
                                 (homeform::singleton()->iphone_socket == nullptr ||
                                  !homeform::singleton()->iphone_address.isEqual(address))) {
                                 if (homeform::singleton()->iphone_socket)
                                     delete homeform::singleton()->iphone_socket;
                                 homeform::singleton()->iphone_socket = new QTcpSocket();
                                 QObject::connect(homeform::singleton()->iphone_socket, &QTcpSocket::connected,
                                                  []() { qDebug() << "iphone_socket connected!"; });
                                 QObject::connect(homeform::singleton()->iphone_socket, &QTcpSocket::readyRead, []() {
                                     QString rec = homeform::singleton()->iphone_socket->readAll();
                                     qDebug() << "iphone_socket received << " << rec;
                                     QStringList fields = rec.split("#");
                                     foreach (QString f, fields) {
                                         if (f.contains("HR")) {
                                             QStringList values = f.split("=");
                                             if (values.length() > 1) {
                                                 double hr = values[1].toDouble();
                                                 emit homeform::singleton()->heartRate(hr);
#ifndef IO_UNDER_QT
                                                 lockscreen ls;
                                                 ls.setHeartRate((unsigned char)hr);
#endif
                                             }
                                         }
                                     }
                                 });

                                 homeform::singleton()->iphone_address = address;
                                 homeform::singleton()->iphone_socket->connectToHost(
                                     address, homeform::singleton()->iphone_service.port());
                             }
                         });
    });

    QObject::connect(iphone_browser, &QMdnsEngine::Browser::serviceUpdated, [](const QMdnsEngine::Service &service) {
        homeform::singleton()->iphone_service = service;
        qDebug() << service.name() << service.hostname() << service.port() << "updated!";

        if (homeform::singleton()->iphone_resolver)
            delete homeform::singleton()->iphone_resolver;
        homeform::singleton()->iphone_resolver = new QMdnsEngine::Resolver(
            &homeform::singleton()->iphone_server, service.hostname(), &homeform::singleton()->iphone_cache);
        QObject::connect(homeform::singleton()->iphone_resolver, &QMdnsEngine::Resolver::resolved,
                         [](const QHostAddress &address) {
                             if (address.protocol() == QAbstractSocket::IPv4Protocol &&
                                 (homeform::singleton()->iphone_socket == nullptr ||
                                  !homeform::singleton()->iphone_address.isEqual(address))) {
                                 if (homeform::singleton()->iphone_socket)
                                     delete homeform::singleton()->iphone_socket;
                                 qDebug() << "resolved to" << address;
                                 homeform::singleton()->iphone_socket = new QTcpSocket();
                                 QObject::connect(homeform::singleton()->iphone_socket, &QTcpSocket::connected,
                                                  []() { qDebug() << "iphone_socket connected!"; });
                                 QObject::connect(homeform::singleton()->iphone_socket, &QTcpSocket::readyRead, []() {
                                     QString rec = homeform::singleton()->iphone_socket->readAll();
                                     qDebug() << "iphone_socket received << " << rec;
                                     QStringList fields = rec.split("#");
                                     foreach (QString f, fields) {
                                         if (f.contains("HR")) {
                                             QStringList values = f.split("=");
                                             if (values.length() > 1) {
                                                 double hr = values[1].toDouble();
                                                 emit homeform::singleton()->heartRate(hr);
#ifndef IO_UNDER_QT
                                                 lockscreen ls;
                                                 ls.setHeartRate((unsigned char)hr);
#endif
                                             }
                                         }
                                     }
                                 });
                                 homeform::singleton()->iphone_address = address;
                                 homeform::singleton()->iphone_socket->connectToHost(
                                     address, homeform::singleton()->iphone_service.port());
                             }
                         });
    });
#else
#ifndef IO_UNDER_QT
    h = new lockscreen();
    h->appleWatchAppInstalled();
#endif
#endif

    if (QSslSocket::supportsSsl()) {
        qDebug() << "SSL supported";
    } else {
        qDebug() << "SSL non supported";
    }
    
#ifdef Q_OS_ANDROID
    QAndroidJniObject javaPath = QAndroidJniObject::fromString(getWritableAppDir());
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Shortcuts", "createShortcutsForFiles",
                                                "(Ljava/lang/String;Landroid/content/Context;)V", javaPath.object<jstring>(), QtAndroid::androidContext().object());

    // Only register MediaButtonReceiver if volume_change_gears is enabled
    if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
        qDebug() << "Registering MediaButtonReceiver for volume gear control";
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/MediaButtonReceiver",
                                                  "registerReceiver",
                                                  "(Landroid/content/Context;)V",
                                                  QtAndroid::androidContext().object());
    }
#endif

    // Auto-download today's workout from Intervals.icu on startup (after 10 seconds delay)
    QTimer::singleShot(10000, this, [this]() {
        QSettings settings;
        bool intervalsicu_enabled = settings.value(QZSettings::intervalsicu_upload_enabled, QZSettings::default_intervalsicu_upload_enabled).toBool();
        QString athleteId = settings.value(QZSettings::intervalsicu_athlete_id).toString();
        QString token = settings.value(QZSettings::intervalsicu_accesstoken).toString();

        // Check if Intervals.icu is configured (OAuth)
        bool isConfigured = !token.isEmpty() && !athleteId.isEmpty();

        if (intervalsicu_enabled && isConfigured) {
            qDebug() << "Intervals.icu: Auto-downloading today's workout...";
            // Run in separate thread to avoid blocking UI
            QTimer::singleShot(0, this, [this]() {
                intervalsicu_download_todays_workout();
            });
        } else {
            qDebug() << "Intervals.icu: Auto-download skipped (not configured or not enabled)";
        }
    });

    // Check Garmin Connect authentication status on startup (after 5 seconds delay)
    QTimer::singleShot(5000, this, [this]() {
        QSettings settings;
        bool garmin_enabled = settings.value(QZSettings::garmin_upload_enabled, QZSettings::default_garmin_upload_enabled).toBool();
        QString email = settings.value(QZSettings::garmin_email, QZSettings::default_garmin_email).toString();
        QString password = settings.value(QZSettings::garmin_password, QZSettings::default_garmin_password).toString();

        // Check if Garmin Connect is enabled and credentials are configured
        if (garmin_enabled && !email.isEmpty() && !password.isEmpty()) {
            qDebug() << "Garmin Connect: Checking authentication status on startup";
            // Simply call the existing login method - it will handle initialization and authentication check
            garmin_connect_login();
        } else {
            qDebug() << "Garmin Connect: Startup check skipped (not enabled or credentials not configured)";
        }
    });

    // Auto-download today's Garmin workout at startup (after 15 seconds to allow auth to complete)
    QTimer::singleShot(15000, this, [this]() {
        QSettings settings;
        bool garmin_enabled = settings.value(QZSettings::garmin_upload_enabled, QZSettings::default_garmin_upload_enabled).toBool();
        bool garmin_download_workouts_on_start = settings.value(QZSettings::garmin_download_workouts_on_start,
                                                                 QZSettings::default_garmin_download_workouts_on_start)
                                                     .toBool();
        if (garmin_enabled && garmin_download_workouts_on_start &&
            garminConnect && garminConnect->isAuthenticated()) {
            qDebug() << "Garmin Connect: Auto-downloading today's workout...";
            garmin_download_todays_workout();
        } else {
            qDebug() << "Garmin Connect: Workout auto-download skipped (not configured or not authenticated)";
        }
    });

    // The Bluetooth manager exists before this object. Start any deferred
    // discovery/direct SPP connection only now that UI slots are connected.
    bluetoothManager->onHomeformReady();
}

#ifdef Q_OS_ANDROID
extern "C" {
JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeOnOAuthCallback(JNIEnv *env, jclass clazz, jstring callbackUrl) {
    Q_UNUSED(clazz)
    if (!callbackUrl) {
        return;
    }

    const char *callbackChars = env->GetStringUTFChars(callbackUrl, nullptr);
    const QString url = QString::fromUtf8(callbackChars ? callbackChars : "");
    if (callbackChars) {
        env->ReleaseStringUTFChars(callbackUrl, callbackChars);
    }

    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "handleOAuthCallbackUrl", Qt::QueuedConnection,
                                  Q_ARG(QString, url));
    }
}

// a restore of the QZ folder is copying file done of total: the list pages show how far it is
JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeOnFolderRestoreProgress(JNIEnv *env, jclass clazz, jint done,
                                                                              jint total) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "setFolderRestoreProgress", Qt::QueuedConnection,
                                  Q_ARG(int, done), Q_ARG(int, total));
    }
}

// a workout import from a folder is copying file done of total out of it; 0, 0 when the copy is over
JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeOnFitImportProgress(JNIEnv *env, jclass clazz, jint done,
                                                                          jint total) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "setFitImportProgress", Qt::QueuedConnection,
                                  Q_ARG(bool, false), Q_ARG(int, done), Q_ARG(int, total));
    }
}

// the floating window was resized by its corner handle (FloatingWindowGFG): its new size in dp
JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_FloatingWindowGFG_nativeOnFloatingResized(JNIEnv *env, jclass clazz, jint widthDp,
                                                                         jint heightDp) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "saveFloatingSize", Qt::QueuedConnection,
                                  Q_ARG(int, widthDp), Q_ARG(int, heightDp));
    }
}

// a workout import was picked: the copy is about to start, show it is running
JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeOnFitImportStarted(JNIEnv *env, jclass clazz) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "setFitImportRunning", Qt::QueuedConnection,
                                  Q_ARG(bool, true));
    }
}

JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeOnDocumentPicked(JNIEnv *env, jclass clazz, jint requestCode,
                                                                       jint resultCode, jstring localPathString) {
    Q_UNUSED(clazz)
    if (resultCode != AndroidActivityResultOk || !homeform::singleton()) {
        // a cancelled picker ends a workout import that may already show as running
        if (homeform::singleton() && (requestCode == AndroidDocumentPickerFitRequestCode ||
                                      requestCode == AndroidDocumentPickerFitFolderRequestCode)) {
            QMetaObject::invokeMethod(homeform::singleton(), "setFitImportRunning", Qt::QueuedConnection,
                                      Q_ARG(bool, false));
        }
        return;
    }

    QString localPath;
    if (localPathString) {
        const char *pathChars = env->GetStringUTFChars(localPathString, nullptr);
        localPath = QString::fromUtf8(pathChars ? pathChars : "");
        if (pathChars) {
            env->ReleaseStringUTFChars(localPathString, pathChars);
        }
    }

    // an empty path goes through as well: a folder import without any workout and a picked file
    // that could not be copied both have to tell the user so
    QMetaObject::invokeMethod(homeform::singleton(), "handleAndroidDocumentPicked", Qt::QueuedConnection,
                              Q_ARG(int, static_cast<int>(requestCode)), Q_ARG(QString, localPath));
}

JNIEXPORT void JNICALL
  Java_org_cagnulen_qdomyoszwift_MediaButtonReceiver_nativeOnMediaButtonEvent(JNIEnv *env, jobject obj, jint prev, jint current, jint max) {
    qDebug() << "Media button event: current =" << current << "max =" << max << "prev =" << prev;
    static QDateTime volumeLastChange = QDateTime::currentDateTime();
    QSettings settings;
    bool gears_volume_debouncing = settings.value(QZSettings::gears_volume_debouncing, QZSettings::default_gears_volume_debouncing).toBool();

    if (!settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
      qDebug() << "volume_change_gears disabled!"; 
      return;
    }
  
    if(gears_volume_debouncing && volumeLastChange.msecsTo(QDateTime::currentDateTime()) < 500) {
      qDebug() << "volume debouncing"; 
      return;
    }
  
    if(prev > current)
      homeform::singleton()->Minus(QStringLiteral("gears"));
    else
      homeform::singleton()->Plus(QStringLiteral("gears"));      

    volumeLastChange = QDateTime::currentDateTime();
  }
}
#endif

void homeform::setActivityDescription(QString desc) { activityDescription = desc; }

void homeform::chartSaved(QString fileName) {
    if (!stopped)
        return;
    chartImagesFilenames.append(fileName);
    if (chartImagesFilenames.length() >= 9) {
        sendMail();
        qDebug() << "removing chart images";
        for (const QString &f : qAsConst(chartImagesFilenames)) {
            QFile::remove(f);
        }
        chartImagesFilenames.clear();
    }
}

static bool isDigits(const QString &s) {
    if (s.isEmpty())
        return false;
    for (const QChar &c : s) {
        if (!c.isDigit())
            return false;
    }
    return true;
}

// True for the image names QZ writes: "Tue Oct 14 10_23_45 2026.jpg" (QDateTime::toString() with ':' -> '_'),
// the same with a "_<chart>" suffix before the extension, or a "<uuid>_mail.jpg" copy.
static bool isQzWorkoutImageName(const QString &fileName) {
    const QString name = fileName.toLower();
    if (name.endsWith(QStringLiteral("_mail.jpg"))) {
        const QString uuid = name.left(name.length() - 9);
        if (uuid.length() != 36)
            return false;
        for (const QChar &c : uuid) {
            if (!(c.isDigit() || (c >= QLatin1Char('a') && c <= QLatin1Char('f')) || c == QLatin1Char('-')))
                return false;
        }
        return true;
    }
    if (!name.endsWith(QStringLiteral(".jpg")) && !name.endsWith(QStringLiteral(".png")))
        return false;
    // weekday, month, day, hh_mm_ss, yyyy[_chart]
    const QStringList parts = name.left(name.length() - 4).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.length() != 5)
        return false;
    if (parts[2].length() > 2 || !isDigits(parts[2]))
        return false;
    const QStringList time = parts[3].split(QLatin1Char('_'));
    if (time.length() != 3)
        return false;
    for (const QString &t : time) {
        if (t.length() != 2 || !isDigits(t))
            return false;
    }
    const QString year = parts[4].left(4);
    return isDigits(year) && year.length() == 4 && (parts[4].length() == 4 || parts[4].at(4) == QLatin1Char('_'));
}

// The screenshot and the chart images of each workout stay in the app folder for good (#157):
// remove the ones older than 30 days. Only names written by QZ are matched (isQzWorkoutImageName):
// on macOS/Windows the writable dir is Downloads / the current dir, so a plain *.jpg would hit the user's own files.
void homeform::removeOldWorkoutImages() {
    const QDateTime limit = QDateTime::currentDateTime().addDays(-30);
    const QFileInfoList list =
        QDir(getWritableAppDir())
            .entryInfoList(QStringList() << QStringLiteral("*.jpg") << QStringLiteral("*.png"), QDir::Files);
    int removed = 0;
    for (const QFileInfo &f : list) {
        if (!isQzWorkoutImageName(f.fileName()) || f.lastModified() >= limit)
            continue;
        if (QFile::remove(f.filePath()))
            removed++;
        else
            // e.g. Android 11+: files left by a previous installation can't be removed by the new one
            qDebug() << "cannot remove old workout image" << f.fileName();
    }
    qDebug() << "removed old workout images" << removed << "of" << list.length() << "images";
}

void homeform::keyMediaPrevious() {
    qDebug() << QStringLiteral("keyMediaPrevious");
    QSettings settings;
    if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
        Minus(QStringLiteral("gears"));
        Minus(QStringLiteral("gears"));
        Minus(QStringLiteral("gears"));
        Minus(QStringLiteral("gears"));
        Minus(QStringLiteral("gears"));
    }
}

void homeform::keyMediaNext() {
    qDebug() << QStringLiteral("keyMediaNext");
    QSettings settings;
    if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
        Plus(QStringLiteral("gears"));
        Plus(QStringLiteral("gears"));
        Plus(QStringLiteral("gears"));
        Plus(QStringLiteral("gears"));
        Plus(QStringLiteral("gears"));
    }
}

void homeform::volumeUp() {
    qDebug() << QStringLiteral("volumeUp");
    QSettings settings;
    if (bluetoothManager->device() && bluetoothManager->device()->deviceType() == TREADMILL) {
        Plus(QStringLiteral("speed"));
    } else if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
        Plus(QStringLiteral("gears"));
    }
}

void homeform::volumeDown() {
    qDebug() << QStringLiteral("volumeDown");
    QSettings settings;
    if (bluetoothManager->device() && bluetoothManager->device()->deviceType() == TREADMILL) {
        Minus(QStringLiteral("speed"));
    } else if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
        Minus(QStringLiteral("gears"));
    }
}

void homeform::floatingOpen() {
#ifdef Q_OS_ANDROID
    if (!floating_open) {

        QSettings settings;
        // Get the floating window type setting (0 = classic, 1 = horizontal)
        int floatingWindowType = settings.value(QZSettings::floatingwindow_type, QZSettings::default_floatingwindow_type).toInt();
        
        // Determine which HTML file to use based on the setting
        QString htmlFile = (floatingWindowType == 0) ? "floating.htm" : "hfloating.htm";

        // Modern look: its dark palette as the URL fragment of the page (qz-theme-bridge.js reads it, as on
        // the chart pages); empty in the classic look, so the window stays as it was
        if (engine && !engine->rootObjects().isEmpty()) {
            QObject *ui = engine->rootObjects().constFirst()->property("ui").value<QObject *>();
            QVariant fragment;
            if (ui && QMetaObject::invokeMethod(ui, "floatingThemeFragment", Q_RETURN_ARG(QVariant, fragment)))
                htmlFile += fragment.toString();
        }

        // TalkBack labels of the resize handle of the window
        QAndroidJniObject::callStaticMethod<void>(
            "org/cagnulen/qdomyoszwift/FloatingHandler", "setResizeLabels",
            "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
            QAndroidJniObject::fromString(tr("Resize window")).object<jstring>(),
            QAndroidJniObject::fromString(tr("Larger window")).object<jstring>(),
            QAndroidJniObject::fromString(tr("Smaller window")).object<jstring>());

        QAndroidJniObject javaHtmlFile = QAndroidJniObject::fromString(htmlFile);
        
        QAndroidJniObject::callStaticMethod<void>(
            "org/cagnulen/qdomyoszwift/FloatingHandler", "show", "(Landroid/content/Context;IIIILjava/lang/String;)V",
            QtAndroid::androidContext().object(), 
            settings.value("template_inner_QZWS_port", 6666).toInt(),
            // in dp (migrateFloatingSize())
            settings.value(QZSettings::floating_width_v2, QZSettings::default_floating_width_v2).toInt(),
            settings.value(QZSettings::floating_height_v2, QZSettings::default_floating_height_v2).toInt(),
            settings.value(QZSettings::floating_transparency, QZSettings::default_floating_transparency).toInt(),
            javaHtmlFile.object<jstring>());
    } else {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/FloatingHandler", "hide", "()V");
    }
    floating_open = !floating_open;
#endif
}

void homeform::floatingRestyle() {
#ifdef Q_OS_ANDROID
    // the page of the floating window reads its theme only when it opens (floatingOpen() puts it in the
    // address): a change of theme, accent or look while the window is open closes it and opens it again
    if (floating_open) {
        floatingOpen();
        floatingOpen();
    }
#endif
}

void homeform::openFloatingWindowBrowser() {
    QSettings settings;
    QHostAddress a;
    foreach (QNetworkInterface netInterface, QNetworkInterface::allInterfaces()) {
        // Return only the first non-loopback MAC Address
        QString addr = netInterface.hardwareAddress();
        if (!(netInterface.flags() & QNetworkInterface::IsLoopBack) && !addr.isEmpty()) {
            const auto entries = netInterface.addressEntries();
            for (const QNetworkAddressEntry &newEntry : entries) {
                qDebug() << newEntry.ip().toIPv4Address();
                if (!newEntry.ip().isLoopback()) {
                    a = newEntry.ip();
                    break;
                }
            }
        }
    }
    // Modern look: the theme of the app (light or dark, as the app is now) as the URL fragment, read by
    // qz-theme-bridge.js, and floating-modern.css lays the page out for a browser window; empty in the classic
    // look, so the page stays as it was
    QString theme;
    if (engine && !engine->rootObjects().isEmpty()) {
        QObject *ui = engine->rootObjects().constFirst()->property("ui").value<QObject *>();
        QVariant fragment;
        if (ui && QMetaObject::invokeMethod(ui, "webThemeFragment", Q_RETURN_ARG(QVariant, fragment)))
            theme = fragment.toString();
    }
    QString url = "http://" + localipaddress::getIP(a).toString() + ":" +
                  QString::number(settings.value("template_inner_QZWS_port", 6666).toInt()) + "/floating/floating.htm" +
                  theme;
    QDesktopServices::openUrl(url);
}

void homeform::peloton_abort_workout() {
    m_pelotonAskStart = false;
    emit changePelotonAskStart(pelotonAskStart());
    qDebug() << QStringLiteral("peloton_abort_workout!");
    pelotonAbortedName = pelotonAskedName;
    pelotonAbortedInstructor = pelotonAskedInstructor;
}

void homeform::peloton_start_workout() {

    QSettings settings;
    stravaPelotonActivityName = pelotonAskedName;
    stravaPelotonInstructorName = pelotonAskedInstructor;
    if (pelotonHandler) {
        if (pelotonHandler->current_workout_type.toLower().startsWith("meditation") ||
            pelotonHandler->current_workout_type.toLower().startsWith("cardio") ||
            pelotonHandler->current_workout_type.toLower().startsWith("strength") ||
            pelotonHandler->current_workout_type.toLower().startsWith("stretching") ||
            pelotonHandler->current_workout_type.toLower().startsWith("yoga"))
            stravaPelotonWorkoutType = FIT_SPORT_GENERIC;
        else if (pelotonHandler->isWalkingWorkout())
            stravaPelotonWorkoutType = FIT_SPORT_WALKING;
        else if (pelotonHandler->current_workout_type.toLower().startsWith("running"))
            stravaPelotonWorkoutType = FIT_SPORT_RUNNING;
        else if (pelotonHandler->current_workout_type.toLower().startsWith("circuit"))
            stravaPelotonWorkoutType = FIT_SPORT_GENERIC;
        else
            stravaPelotonWorkoutType = FIT_SPORT_INVALID;

        pelotonHandler->downloadImage();
    } else {
        stravaPelotonWorkoutType = FIT_SPORT_INVALID;
    }
    emit workoutNameChanged(workoutName());
    emit instructorNameChanged(instructorName());

    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
        m_info = stravaPelotonActivityName;
        m_infoFoundDevice.clear();
        emit infoChanged(m_info);
    }

    m_pelotonAskStart = false;
    emit changePelotonAskStart(pelotonAskStart());
    qDebug() << QStringLiteral("peloton_start_workout!");
    if (pelotonHandler && !pelotonHandler->trainrows.isEmpty()) {
        if (trainProgram) {
            // useless, cause a treadmill to stop
            // emit trainProgram->stop(false);

            delete trainProgram;
            trainProgram = nullptr;
        }
        trainProgram = new trainprogram(pelotonHandler->trainrows, bluetoothManager);
        if (!stravaPelotonActivityName.isEmpty() && !stravaPelotonInstructorName.isEmpty()) {
            QString path = getWritableAppDir() + "training/" + workoutNameBasedOnBluetoothDevice() + "/" +
                           stravaPelotonInstructorName + "/";
            QDir().mkpath(path);
            lastTrainProgramFileSaved =
                path + stravaPelotonActivityName.replace("/", "-") + " - " + stravaPelotonInstructorName + ".xml";
            trainProgram->save(lastTrainProgramFileSaved);
        }
        trainProgramSignals();
        trainProgram->restart();
    }
}

void homeform::pzpLoginState(bool ok) {

    m_pzpLoginState = (ok ? 1 : 0);
    emit pzpLoginChanged(m_pzpLoginState);
}

void homeform::pelotonLoginState(bool ok) {

    m_pelotonLoginState = (ok ? 1 : 0);
    emit pelotonLoginChanged(m_pelotonLoginState);
    if (!ok) {
        setToastRequested(QObject::tr("Peloton Login Error!"));        
    }
}

void homeform::zwiftLoginState(bool ok) {

    m_zwiftLoginState = (ok ? 1 : 0);
    emit zwiftLoginChanged(m_zwiftLoginState);
    if (!ok) {
        setToastRequested(QObject::tr("Zwift Login Error!"));
    }
}


void homeform::pelotonWorkoutStarted(const QString &name, const QString &instructor) {
    pelotonAskedName = name;
    pelotonAskedInstructor = instructor;

    if (!pelotonAskedName.compare(pelotonAbortedName) && !pelotonAskedInstructor.compare(pelotonAbortedInstructor)) {
        qDebug() << QStringLiteral("Peloton class aborted before");
        return;
    }
    pelotonAbortedName.clear();
    pelotonAbortedInstructor.clear();

    if (pelotonHandler) {
        switch (pelotonHandler->currentApi()) {
        case peloton::homefitnessbuddy_api:
            m_pelotonProvider = QStringLiteral("Metrics are provided from https://www.homefitnessbuddy.com");
            break;
        case peloton::powerzonepack_api:
            m_pelotonProvider = QStringLiteral("Metrics are provided from https://pzpack.com");
            break;
        case peloton::no_metrics:
            m_pelotonProvider = QStringLiteral("No metrics are provided for this class");
            break;
        default:
            m_pelotonProvider = QStringLiteral("Metrics are provided from https://onepeloton.com");
            break;
        }
    }
    emit changePelotonProvider(pelotonProvider());
    int peloton_start_offset = pelotonHandler->getIntroOffset();
    qDebug() << "peloton_start_time" << pelotonHandler->start_time << "current epoch" << QDateTime::currentSecsSinceEpoch() << qAbs(pelotonHandler->start_time - QDateTime::currentSecsSinceEpoch()) << peloton_start_offset;
    QSettings settings;
    bool peloton_auto_start_with_intro = settings.value(QZSettings::peloton_auto_start_with_intro, QZSettings::default_peloton_auto_start_with_intro).toBool();
    bool peloton_auto_start_without_intro = settings.value(QZSettings::peloton_auto_start_without_intro, QZSettings::default_peloton_auto_start_without_intro).toBool();
    if(qAbs(pelotonHandler->start_time - QDateTime::currentSecsSinceEpoch()) < 180 && (peloton_auto_start_with_intro || peloton_auto_start_without_intro)) {
        // auto start is possible!        
        int timer = 0;        

        if(peloton_auto_start_with_intro) {
            setToastRequested(QObject::tr("Peloton workout auto started! It will start automatically after the intro! %1 - %2").arg(name, instructor));
            timer = (pelotonHandler->start_time - QDateTime::currentSecsSinceEpoch()) + (peloton_start_offset + 4);  // + 64; // // 4 average time to buffer and 60 to the intro
        } else {
            setToastRequested(QObject::tr("Peloton workout auto started skipping the intro! %1 - %2").arg(name, instructor));
            timer = (pelotonHandler->start_time - QDateTime::currentSecsSinceEpoch()) + 6;  // 6 average time to push skip intro and wait the 3 seconds of the intro
        }
        if(timer <= 0) {
            if(paused) {
                qDebug() << "starting due to peloton auto start";
                Start_inner(true);
            }
            peloton_start_workout();
        } else {
            QTimer::singleShot(timer * 1000, this, [this]() {
                if(paused) {
                    qDebug() << "starting due to peloton auto start";
                    Start_inner(true);
                }
                peloton_start_workout();
            });
        }
    } else {
        m_pelotonAskStart = true;
        emit changePelotonAskStart(pelotonAskStart());
    }
}

void homeform::pelotonWorkoutChanged(const QString &name, const QString &instructor) {

}

QString homeform::getWritableAppDir() {
    QString path = QLatin1String("");
#if defined(Q_OS_ANDROID)
    QSettings settings;
    bool android_documents_folder = settings.value(QZSettings::android_documents_folder, QZSettings::default_android_documents_folder).toBool();
    if (android_documents_folder || QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::Android, 14)) {
        path = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/QZ/";
        QDir().mkdir(path);
        // Create .nomedia file to prevent gallery indexing
        QFile nomediaFile(path + ".nomedia");
        if (!nomediaFile.exists()) {
            nomediaFile.open(QIODevice::WriteOnly);
            nomediaFile.close();
        }
    } else {
        path = getAndroidDataAppDir() + "/";
    }
#elif defined(Q_OS_MACOS) || defined(Q_OS_OSX)
    path = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/";
#elif defined(Q_OS_IOS)
    path = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/";
#elif defined(Q_OS_WINDOWS)
    path = QDir::currentPath() + "/";
#endif
    return path;
}

// "file://" + path is not a valid URL when the path starts with a drive letter ("file://C:/..." makes C the
// host) or is relative (Linux: getWritableAppDir() is empty), so QML folder lists built that way show the
// working directory or nothing; QUrl::fromLocalFile builds the right one on every platform
QUrl homeform::localFileUrl(const QString &path) {
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
}

// Keep any letters (Cyrillic, accents, CJK...): only replace characters a file name cannot hold
QString homeform::safeFileName(const QString &name, const QString &fallback) {
    QString safe = name.trimmed();
    safe.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1F]")), QStringLiteral("_"));
    safe.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral("_"));
    // File names are limited to 255 bytes and non-Latin letters take 2-3 bytes each in UTF-8
    safe.truncate(100);
    safe.remove(QRegularExpression(QStringLiteral("^\\.+|\\.+$")));
    if (safe.isEmpty()) {
        safe = fallback;
    }
    return safe;
}

void homeform::backup() {

    static uint8_t index = 0;
    qDebug() << QStringLiteral("scheduling fit file backup...");

    QString path = getWritableAppDir();
    bluetoothdevice *dev = bluetoothManager->device();
    if (dev) {

        QString filename = path + QString::number(index) + backupFitFileName;
        
        // Use thread to write FIT backup file
        QMetaObject::invokeMethod(fitBackupWriter, "writeFitBackup",
                                 Qt::QueuedConnection,
                                 Q_ARG(QString, filename),
                                 Q_ARG(QList<SessionLine>, Session),
                                 Q_ARG(BLUETOOTH_TYPE, dev->deviceType()),
                                 Q_ARG(uint32_t, qobject_cast<m3ibike *>(dev) ? QFIT_PROCESS_DISTANCENOISE : QFIT_PROCESS_NONE),
                                 Q_ARG(FIT_SPORT, stravaPelotonWorkoutType),
                                 Q_ARG(QString, workoutName()),
                                 Q_ARG(QString, dev->bluetoothDevice.name()));

        index++;
        if (index > 1) {
            index = 0;
        }
    }
}

void homeform::ten_hz() {
    // Automatic Virtual Shifting logic - only for bikes and when device is connected
    if (!bluetoothManager->device() || bluetoothManager->device()->deviceType() != BIKE) {
        return;
    }
    
    QSettings settings;
    if (!settings.value(QZSettings::automatic_virtual_shifting_enabled, QZSettings::default_automatic_virtual_shifting_enabled).toBool()) {
        return;
    }
    
    uint8_t cadence = bluetoothManager->device()->currentCadence().value();
    if (cadence == 0) {
        return; // No cadence data available
    }
    
    // Get selected profile (0=cruise, 1=climb, 2=sprint)
    int profile = settings.value(QZSettings::automatic_virtual_shifting_profile, QZSettings::default_automatic_virtual_shifting_profile).toInt();
    
    int gearUpCadenceThreshold, gearDownCadenceThreshold;
    float gearUpTimeThreshold, gearDownTimeThreshold;
    
    // Load settings based on selected profile
    switch (profile) {
        case 1: // Climb profile
            gearUpCadenceThreshold = settings.value(QZSettings::automatic_virtual_shifting_climb_gear_up_cadence, QZSettings::default_automatic_virtual_shifting_climb_gear_up_cadence).toInt();
            gearUpTimeThreshold = settings.value(QZSettings::automatic_virtual_shifting_climb_gear_up_time, QZSettings::default_automatic_virtual_shifting_climb_gear_up_time).toFloat();
            gearDownCadenceThreshold = settings.value(QZSettings::automatic_virtual_shifting_climb_gear_down_cadence, QZSettings::default_automatic_virtual_shifting_climb_gear_down_cadence).toInt();
            gearDownTimeThreshold = settings.value(QZSettings::automatic_virtual_shifting_climb_gear_down_time, QZSettings::default_automatic_virtual_shifting_climb_gear_down_time).toFloat();
            break;
        case 2: // Sprint profile
            gearUpCadenceThreshold = settings.value(QZSettings::automatic_virtual_shifting_sprint_gear_up_cadence, QZSettings::default_automatic_virtual_shifting_sprint_gear_up_cadence).toInt();
            gearUpTimeThreshold = settings.value(QZSettings::automatic_virtual_shifting_sprint_gear_up_time, QZSettings::default_automatic_virtual_shifting_sprint_gear_up_time).toFloat();
            gearDownCadenceThreshold = settings.value(QZSettings::automatic_virtual_shifting_sprint_gear_down_cadence, QZSettings::default_automatic_virtual_shifting_sprint_gear_down_cadence).toInt();
            gearDownTimeThreshold = settings.value(QZSettings::automatic_virtual_shifting_sprint_gear_down_time, QZSettings::default_automatic_virtual_shifting_sprint_gear_down_time).toFloat();
            break;
        default: // Cruise profile (0)
            gearUpCadenceThreshold = settings.value(QZSettings::automatic_virtual_shifting_gear_up_cadence, QZSettings::default_automatic_virtual_shifting_gear_up_cadence).toInt();
            gearUpTimeThreshold = settings.value(QZSettings::automatic_virtual_shifting_gear_up_time, QZSettings::default_automatic_virtual_shifting_gear_up_time).toFloat();
            gearDownCadenceThreshold = settings.value(QZSettings::automatic_virtual_shifting_gear_down_cadence, QZSettings::default_automatic_virtual_shifting_gear_down_cadence).toInt();
            gearDownTimeThreshold = settings.value(QZSettings::automatic_virtual_shifting_gear_down_time, QZSettings::default_automatic_virtual_shifting_gear_down_time).toFloat();
            break;
    }
    
    QDateTime now = QDateTime::currentDateTime();
    
    // Check for gear up condition
    if (cadence >= gearUpCadenceThreshold) {
        // Start or continue timing for gear up
        if (automaticShiftingGearUpStartTime.isNull() || automaticShiftingGearUpStartTime.msecsTo(now) < 0) {
            automaticShiftingGearUpStartTime = now;
        }
        // Reset gear down timer since we're above gear up threshold
        automaticShiftingGearDownStartTime = now;
        
        // Check if enough time has passed for gear up
        if (automaticShiftingGearUpStartTime.msecsTo(now) >= (gearUpTimeThreshold * 1000)) {
            qDebug() << "Automatic gear up triggered: cadence" << cadence << "threshold" << gearUpCadenceThreshold << "time" << automaticShiftingGearUpStartTime.msecsTo(now) / 1000.0;
            ((bike *)bluetoothManager->device())->gearUp();
            // Reset both timers after shifting
            automaticShiftingGearUpStartTime = now;
            automaticShiftingGearDownStartTime = now;
        }
    }
    // Check for gear down condition
    else if (cadence <= gearDownCadenceThreshold) {
        // Start or continue timing for gear down
        if (automaticShiftingGearDownStartTime.isNull() || automaticShiftingGearDownStartTime.msecsTo(now) < 0) {
            automaticShiftingGearDownStartTime = now;
        }
        // Reset gear up timer since we're below gear down threshold
        automaticShiftingGearUpStartTime = now;
        
        // Check if enough time has passed for gear down
        if (automaticShiftingGearDownStartTime.msecsTo(now) >= (gearDownTimeThreshold * 1000)) {
            qDebug() << "Automatic gear down triggered: cadence" << cadence << "threshold" << gearDownCadenceThreshold << "time" << automaticShiftingGearDownStartTime.msecsTo(now) / 1000.0;
            ((bike *)bluetoothManager->device())->gearDown();
            // Reset both timers after shifting
            automaticShiftingGearUpStartTime = now;
            automaticShiftingGearDownStartTime = now;
        }
    }
    // Cadence is between thresholds - reset both timers
    else {
        automaticShiftingGearUpStartTime = now;
        automaticShiftingGearDownStartTime = now;
    }
}

QString homeform::stopColor() { return QStringLiteral("#00000000"); }

QString homeform::startColor() {
    static uint8_t startColorToggle = 0;
    if (paused || stopped) {
        if (startColorToggle) {

            startColorToggle = 0;
            return QStringLiteral("red");
        } else {

            startColorToggle = 1;
            return QStringLiteral("#00000000");
        }
    }
    return QStringLiteral("#00000000");
}

void homeform::refresh_bluetooth_devices_clicked() {

    bluetoothManager->onlyDiscover = true;
    bluetoothManager->restart();
}

QString homeform::bluetoothSearchStatus() {
    if (!bluetoothManager || bluetoothManager->device())
        return QString();
    // with Bluetooth off no Bluetooth search runs: the line said "Searching for the device..." (or the
    // start value "Connecting...") until it was switched on
    if (bluetoothManager->bluetoothOff())
        return tr("Bluetooth is off");
    // Gym mode: the trainer is picked, QZ looks for it and connects - say which one, while a search runs
    // or is due. A search that has given up still says to tap the Bluetooth icon; after a scan that
    // failed (Location off) none runs or is due, and the line stays empty as before
    if (!bluetoothManager->gymModeDevice().isEmpty() &&
        (bluetoothManager->isSearching() || bluetoothManager->nextSearchMs()))
        return tr("Connecting to %1...").arg(bluetoothManager->gymModeDevice());
    // while scanning, the last device found shows that QZ is finding something (useful for troubleshooting)
    const QString scanning = lastFoundDevice.isEmpty() ? tr("Searching for the device...")
                                                       : tr("%1 found").arg(lastFoundDevice);
    if (bluetoothManager->isSearching())
        return scanning;
    if (bluetoothManager->searchStopped())
        return tr("Search stopped, tap the Bluetooth icon");
    if (!bluetoothManager->nextSearchMs())
        return QString();
    const qint64 left = bluetoothManager->nextSearchMs() - QDateTime::currentMSecsSinceEpoch();
    // the timer may fire a little late: the search is about to start
    if (left <= 0)
        return scanning;
    const QString countdown = tr("Next search in %1 s").arg((left + 999) / 1000);
    // the device name may be long: the countdown goes to a second line
    if (lastFoundDevice.isEmpty())
        return countdown;
    return tr("%1 found").arg(lastFoundDevice) + QStringLiteral("\n") + countdown;
}

bool homeform::bluetoothSearchStopped() {
    return bluetoothManager && !bluetoothManager->device() && !bluetoothManager->isSearching() &&
           bluetoothManager->searchStopped();
}

bool homeform::bluetoothSearchOff() {
    return bluetoothManager && !bluetoothManager->device() && bluetoothManager->bluetoothOff();
}

void homeform::bluetoothSearchNow() {
    if (!bluetoothManager || bluetoothManager->device())
        return;
    const int waitSec = bluetoothManager->searchNow();
    if (waitSec > 0)
        setToastRequested(tr("Android allows 5 Bluetooth searches in 30 s, the next one starts in %1 s").arg(waitSec));
}

int homeform::bluetoothNextSearchSeconds() {
    if (!bluetoothManager || bluetoothManager->device())
        return -1;
    if (bluetoothManager->isSearching())
        return 0;
    if (!bluetoothManager->nextSearchMs())
        return -1;
    const qint64 left = bluetoothManager->nextSearchMs() - QDateTime::currentMSecsSinceEpoch();
    // rounded up as in bluetoothSearchStatus(): both say the same number
    return left > 0 ? int((left + 999) / 1000) : 0;
}

void homeform::selectGymModeDevice(const QString &deviceName) {
    if (!bluetoothManager)
        return;

    bluetoothManager->selectGymModeDevice(deviceName);
}

// A heart rate sensor nearby while none is chosen: offered in a bar over the pages, the strongest first
// (an rssi of 0 or more is no signal given: last). A sensor found again only updates its signal.
// onTap: found by the search a tap on the heart rate tile or the Bluetooth icon started
void homeform::heartRateSensorFound(const QString &name, const QString &address, int rssi, bool onTap) {
    QSettings settings;
    if (!bluetooth::heartRateSensorOffered(
            onTap,
            settings.value(QZSettings::heart_rate_belt_suggest, QZSettings::default_heart_rate_belt_suggest).toBool(),
            !settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
                 .toString()
                 .startsWith(QStringLiteral("Disabled")),
            bluetoothManager->device() && bluetoothManager->device()->currentHeart().value() > 0,
            heartRateSensorsDismissed.contains(address)))
        return;
    // the user asked: from now on the bar is the answer to that tap
    if (onTap)
        m_heartRateSensorOfferOnTap = true;

    QVariantMap sensor;
    sensor[QStringLiteral("name")] = name;
    sensor[QStringLiteral("address")] = address;
    sensor[QStringLiteral("rssi")] = rssi;
    int i = 0;
    while (i < m_heartRateSensorSuggestions.size() &&
           m_heartRateSensorSuggestions.at(i).toMap().value(QStringLiteral("address")).toString() != address)
        i++;
    if (i < m_heartRateSensorSuggestions.size())
        m_heartRateSensorSuggestions.removeAt(i);
    else
        qDebug() << "heart rate sensor offered:" << name << address << "rssi" << rssi;
    auto strength = [](int rssi) { return rssi < 0 ? rssi : -1000; };
    i = 0;
    while (i < m_heartRateSensorSuggestions.size() &&
           strength(m_heartRateSensorSuggestions.at(i).toMap().value(QStringLiteral("rssi")).toInt()) >=
               strength(rssi))
        i++;
    m_heartRateSensorSuggestions.insert(i, sensor);
    emit heartRateSensorSuggestionsChanged();
}

void homeform::heartRateSensorSuggestionConnect(const QString &name, const QString &address) {
    qDebug() << "heart rate sensor offer: Connect" << name << address;
    m_heartRateSensorSuggestions.clear();
    m_heartRateSensorOfferOnTap = false;
    emit heartRateSensorSuggestionsChanged();
    QSettings settings;
    settings.setValue(QZSettings::heart_rate_belt_name, name);
    emit heartRateSensorChosenFromOffer(name);
    if (bluetoothManager)
        bluetoothManager->reconnectHeartRateBelt(name, address);
}

void homeform::heartRateSensorSuggestionDismiss(bool dontAskAgain) {
    qDebug() << "heart rate sensor offer:" << (dontAskAgain ? "Don't ask again" : "Not now");
    for (const QVariant &sensor : qAsConst(m_heartRateSensorSuggestions))
        heartRateSensorsDismissed.insert(sensor.toMap().value(QStringLiteral("address")).toString());
    m_heartRateSensorSuggestions.clear();
    m_heartRateSensorOfferOnTap = false;
    emit heartRateSensorSuggestionsChanged();
    if (dontAskAgain) {
        QSettings settings;
        settings.setValue(QZSettings::heart_rate_belt_suggest, false);
        emit heartRateSensorOfferTurnedOff();
    }
}

void homeform::consoleTypeHintFound(int hint, const QString &deviceName) {
    QSettings settings;
    const QString dismissed =
        settings.value(QZSettings::console_type_hint_dismissed, QZSettings::default_console_type_hint_dismissed)
            .toString();
    const bool firstSetup =
        settings.value(QZSettings::log_debug_first_setup, QZSettings::default_log_debug_first_setup).toBool();
    qDebug() << "console type hint" << hint << deviceName << "first setup" << firstSetup << "dismissed before"
             << consoleTypeHintDismissed(dismissed, deviceName);
    if (!consoleTypeHintShown(firstSetup, dismissed, deviceName))
        return;
    QVariantMap value;
    value.insert(QStringLiteral("hint"), hint);
    value.insert(QStringLiteral("name"), deviceName);
    // Toorx FTMS Bike: the iConsole hints only
    value.insert(QStringLiteral("ftms"), hint != horizontreadmill::BikeDataConsoleTypeHint &&
                                             trxappgateusbtreadmill::consoleTypeHintOffersFtms(deviceName));
    m_consoleTypeHint = value;
    emit consoleTypeHintChanged();
}

void homeform::consoleTypeHintDismiss(bool dontAskAgain) {
    const QString deviceName = m_consoleTypeHint.value(QStringLiteral("name")).toString();
    qDebug() << "console type hint:" << deviceName << (dontAskAgain ? "Don't ask again" : "closed");
    m_consoleTypeHint.clear();
    emit consoleTypeHintChanged();
    if (dontAskAgain && !deviceName.isEmpty()) {
        QSettings settings;
        const QString dismissed =
            settings.value(QZSettings::console_type_hint_dismissed, QZSettings::default_console_type_hint_dismissed)
                .toString();
        const QString saved = consoleTypeHintDismissedWith(dismissed, deviceName);
        settings.setValue(QZSettings::console_type_hint_dismissed, saved);
        emit consoleTypeHintDismissedSaved(saved);
    }
}

// Only a new install still being set up asks (the first-setup period of startFirstSetupLog(): never connected a
// device before, until the first workout with data or for 7 days): who uses QZ already has the console working or
// set by hand, and is not asked
bool homeform::consoleTypeHintShown(bool firstSetup, const QString &dismissed, const QString &deviceName) {
    return firstSetup && !consoleTypeHintDismissed(dismissed, deviceName);
}

bool homeform::consoleTypeHintDismissed(const QString &dismissed, const QString &deviceName) {
    if (deviceName.isEmpty())
        return false;
    const QStringList names = dismissed.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &name : names) {
        if (name.compare(deviceName, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QString homeform::consoleTypeHintDismissedWith(const QString &dismissed, const QString &deviceName) {
    if (deviceName.isEmpty() || consoleTypeHintDismissed(dismissed, deviceName))
        return dismissed;
    // a name with a comma can't be kept in the list: it is not asked again in this session only
    if (deviceName.contains(QLatin1Char(',')))
        return dismissed;
    return dismissed.isEmpty() ? deviceName : dismissed + QLatin1Char(',') + deviceName;
}

bool homeform::firstSetupLog = false;

// A new user who can't get the machine working has no debug log to send with the support email: a QZ that has
// never connected a device turns the log on by itself, until the first workout with data (fit_save_clicked())
// or for 7 days. Decided once, at the first start of a QZ with this code: who has connected before keeps the
// log as set. Returns whether the first-setup period is still running (main.cpp turns the log on for it only
// when the log is off otherwise)
bool homeform::startFirstSetupLog() {
    QSettings settings;
    if (!settings.contains(QZSettings::log_debug_first_setup)) {
        const bool start = neverConnected();
        settings.setValue(QZSettings::log_debug_first_setup, start);
        if (start) {
            settings.setValue(QZSettings::log_debug_first_setup_since, QDate::currentDate().toString(Qt::ISODate));
        }
    }
    if (!settings.value(QZSettings::log_debug_first_setup, QZSettings::default_log_debug_first_setup).toBool()) {
        return false;
    }
    const QDate since = QDate::fromString(
        settings.value(QZSettings::log_debug_first_setup_since, QZSettings::default_log_debug_first_setup_since)
            .toString(),
        Qt::ISODate);
    const qint64 days = since.isValid() ? since.daysTo(QDate::currentDate()) : -1;
    if (days < 0 || days >= 7) {
        settings.setValue(QZSettings::log_debug_first_setup, false);
        return false;
    }
    return true;
}

// The modern look for a new install: a QZ that has never connected a device (the first start after the
// install, or one that never got as far as a device) opens in the modern look; who used QZ before keeps the
// classic look and is asked once on the home page (requestModernOffer()). default_ui_modern stays false, so
// the saved settings of everyone else are untouched. Decided once, at the first start of a QZ with this code
void homeform::startModernForNewInstall() {
    QSettings settings;
    if (settings.value(QZSettings::ui_modern_new_install_checked, QZSettings::default_ui_modern_new_install_checked)
            .toBool()) {
        return;
    }
    settings.setValue(QZSettings::ui_modern_new_install_checked, true);
    if (settings.value(QZSettings::ui_modern, QZSettings::default_ui_modern).toBool()) {
        qDebug() << "modern look for a new install: already on";
        return;
    }
    if (neverConnected()) {
        settings.setValue(QZSettings::ui_modern, true);
        qDebug() << "modern look for a new install: turned on";
    } else {
        settings.setValue(QZSettings::ui_modern_offer_pending, true);
        qDebug() << "modern look for a new install: used before, the home page will ask";
    }
}

// The Android floating window is sized in dp by floating_width_v2/floating_height_v2. The old floating_width and
// floating_height are physical pixels, and stay as they are for older versions. Once, for each new key that is not
// saved yet: an old value changed by the user becomes the same size on this screen in dp (value / density), an old
// value left at its default gives the new default. A new key already saved (a downgrade and upgrade, a profile with
// the new keys) is never overwritten; loadSettings() removes it only for a profile saved by an older version
void homeform::migrateFloatingSize() {
#ifdef Q_OS_ANDROID
    QSettings settings;
    if (settings.contains(QZSettings::floating_width_v2) && settings.contains(QZSettings::floating_height_v2)) {
        return;
    }
    // the density the floating window uses (FloatingWindowGFG: getResources().getDisplayMetrics().density)
    float density = 0;
    QAndroidJniObject context = QtAndroid::androidContext();
    if (context.isValid()) {
        QAndroidJniObject metrics =
            context.callObjectMethod("getResources", "()Landroid/content/res/Resources;")
                .callObjectMethod("getDisplayMetrics", "()Landroid/util/DisplayMetrics;");
        if (metrics.isValid()) {
            density = metrics.getField<jfloat>("density");
        }
    }
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    if (density <= 0) {
        // not known (not expected on Android): no conversion, the new keys keep their defaults
        qDebug() << "floating window size: no display density, not converted";
        return;
    }
    auto convert = [&settings, density](const QString &oldKey, int oldDefault, const QString &newKey, int newDefault) {
        if (settings.contains(newKey)) {
            return;
        }
        const int oldValue = settings.value(oldKey, oldDefault).toInt();
        int value = newDefault;
        if (oldValue != oldDefault && oldValue > 0) {
            value = qMax(1, qRound(oldValue / density));
        }
        settings.setValue(newKey, value);
        qDebug() << "floating window size:" << oldKey << oldValue << "px ->" << newKey << value << "dp, density"
                 << density;
    };
    convert(QZSettings::floating_width, QZSettings::default_floating_width, QZSettings::floating_width_v2,
            QZSettings::default_floating_width_v2);
    convert(QZSettings::floating_height, QZSettings::default_floating_height, QZSettings::floating_height_v2,
            QZSettings::default_floating_height_v2);
#endif
}

void homeform::requestModernOffer(bool fromMenu) {
    if (!fromMenu) {
        QSettings settings;
        if (!settings.value(QZSettings::ui_modern_offer_pending, QZSettings::default_ui_modern_offer_pending)
                 .toBool()) {
            return;
        }
        // Turned on in the settings meanwhile: nothing to ask
        if (settings.value(QZSettings::ui_modern, QZSettings::default_ui_modern).toBool()) {
            settings.setValue(QZSettings::ui_modern_offer_pending, false);
            return;
        }
    }
    if (!m_modernOfferRequested) {
        m_modernOfferRequested = true;
        emit modernOfferRequestedChanged(true);
    }
}

void homeform::answerModernOffer() {
    QSettings().setValue(QZSettings::ui_modern_offer_pending, false);
    if (m_modernOfferRequested) {
        m_modernOfferRequested = false;
        emit modernOfferRequestedChanged(false);
    }
}

bool homeform::hasConnectedDevice() const {
    return bluetoothManager && bluetoothManager->device();
}

bool homeform::supportDeviceConnected() const {
    return bluetoothManager && bluetoothManager->device() && bluetoothManager->device()->connected();
}

bool homeform::supportMetricsActive() const {
    if (!supportDeviceConnected())
        return false;
    auto *device = bluetoothManager->device();
    // No single metric is universal: treadmills report speed, power meters report watts.
    return device->currentSpeed().value() > 0.01 || device->wattsMetric().value() > 0.5;
}

bool homeform::composeSupportEmail(const QString &description, const QString &reason, bool includeLog) {
    auto *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    QString deviceName = device ? device->bluetoothDevice.name() : tr("No device detected");
    deviceName.replace(QRegularExpression(QStringLiteral("[\\r\\n]+")), QStringLiteral(" "));
    const QString issue = reason.isEmpty() ? tr("Support request") : reason;
#if defined(Q_OS_IOS)
    const QString platform = QStringLiteral("iOS");
#elif defined(Q_OS_ANDROID)
    const QString platform = QStringLiteral("Android");
#else
    const QString platform = QSysInfo::prettyProductName();
#endif

    const QString subject = tr("QZ issue | %1 | %2 | %3")
                                .arg(deviceName.left(60), platform, issue.left(60));
    QStringList bodyLines = {
        tr("Hi Roberto,"),
        QString(),
        tr("I need help with QZ."),
        QString(),
        tr("Problem:"),
        description.trimmed().isEmpty()
            ? tr("[Please describe the issue]")
            : description.trimmed().left(4000),
        QString(),
        tr("Expected behavior:"),
        tr("[Please describe what should happen]"),
        QString(),
        tr("--- QZ diagnostics ---"),
        tr("QZ version: %1").arg(QApplication::applicationVersion()),
        tr("Platform: %1 (%2)").arg(platform, QSysInfo::prettyProductName()),
        tr("Profile: %1").arg(QSettings().value(QZSettings::profile_name, QZSettings::default_profile_name).toString()),
        tr("Device: %1").arg(deviceName),
        tr("Connection: %1").arg(supportDeviceConnected() ? tr("Connected") : tr("Not connected")),
        tr("Speed: %1 km/h").arg(device ? QString::number(device->currentSpeed().value(), 'f', 2) : tr("Not available")),
        tr("Power: %1 W").arg(device ? QString::number(device->wattsMetric().value(), 'f', 0) : tr("Not available")),
        tr("Detected situation: %1").arg(issue)
    };
    QString body = bodyLines.join(QLatin1Char('\n')) + QLatin1Char('\n');

    // Never send anything automatically: the user reviews the native compose screen.
    // Reuse the same gzip format as the existing workout-summary email, but keep a
    // separate temporary copy in the platform cache for safe Android URI sharing.
    QString attachmentPath;
    if (!includeLog) {
        body += tr("Debug log not requested.") + QLatin1Char('\n');
    } else if (!firstSetupLog && !QSettings().value(QZSettings::log_debug, QZSettings::default_log_debug).toBool()) {
        body += tr("Debug log disabled. Enable debug logging and restart QZ before reproducing.") + QLatin1Char('\n');
    } else {
        const QStringList candidates = QDir(getWritableAppDir()).entryList(
            QStringList() << QStringLiteral("debug-*.log"), QDir::Files, QDir::Time);
        if (candidates.isEmpty()) {
            body += tr("Debug log not found.") + QLatin1Char('\n');
        } else {
            QFile log(getWritableAppDir() + candidates.first());
            constexpr qint64 maxRawBytes = 64LL * 1024 * 1024;
            constexpr qint64 maxCompressedBytes = 10LL * 1024 * 1024;
            if (log.size() > maxRawBytes || !log.open(QIODevice::ReadOnly)) {
                body += tr("Debug log unavailable or too large to prepare.") + QLatin1Char('\n');
            } else {
                bool ok = false;
                const QByteArray compressed = gzipCompress(log.readAll(), &ok);
                const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
                if (ok && !compressed.isEmpty() && compressed.size() <= maxCompressedBytes &&
                    QDir().mkpath(cache)) {
                    // Prune old temporary reports, but keep recent ones while a mail
                    // app may still be holding the shared content URI.
                    QDir cacheDir(cache);
                    const auto oldReports = cacheDir.entryInfoList(
                        QStringList() << QStringLiteral("qz-support-*.log.gz"), QDir::Files);
                    for (const QFileInfo &oldReport : oldReports) {
                        if (oldReport.lastModified().secsTo(QDateTime::currentDateTime()) > 24 * 60 * 60)
                            QFile::remove(oldReport.absoluteFilePath());
                    }
                    const QString destination = QDir(cache).filePath(
                        QStringLiteral("qz-support-%1.log.gz").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
                    QFile attachment(destination);
                    if (attachment.open(QIODevice::WriteOnly) &&
                        attachment.write(compressed) == compressed.size()) {
                        attachment.close();
                        attachmentPath = destination;
                        body += tr("Debug log attached (gzip).") + QLatin1Char('\n');
                    } else {
                        attachment.close();
                        QFile::remove(destination);
                        body += tr("Could not write debug log attachment.") + QLatin1Char('\n');
                    }
                } else {
                    body += tr("Could not compress debug log or attachment exceeds 10 MB.") + QLatin1Char('\n');
                }
            }
        }
    }

    const QString recipient = QStringLiteral("roberto.viola83@gmail.com");
#if defined(Q_OS_IOS)
    const QByteArray toUtf8 = recipient.toUtf8();
    const QByteArray subjectUtf8 = subject.toUtf8();
    const QByteArray bodyUtf8 = body.toUtf8();
    const QByteArray attachmentUtf8 = attachmentPath.toUtf8();
    qzComposeSupportEmail(toUtf8.constData(), subjectUtf8.constData(),
                          bodyUtf8.constData(), attachmentUtf8.constData());
    return true;
#elif defined(Q_OS_ANDROID)
    const QAndroidJniObject to = QAndroidJniObject::fromString(recipient);
    const QAndroidJniObject title = QAndroidJniObject::fromString(subject);
    const QAndroidJniObject text = QAndroidJniObject::fromString(body);
    const QAndroidJniObject file = QAndroidJniObject::fromString(attachmentPath);
    const bool opened = QAndroidJniObject::callStaticMethod<jboolean>(
        "org/cagnulen/qdomyoszwift/SupportEmail", "compose",
        "(Landroid/app/Activity;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Z",
        QtAndroid::androidActivity().object<jobject>(), to.object<jstring>(),
        title.object<jstring>(), text.object<jstring>(), file.object<jstring>());
    if (!opened)
        setToastRequested(tr("Unable to open an email application"));
    return opened;
#else
    // Desktop fallback: mailto cannot attach files. Keep the body and report that
    // the user must manually attach the prepared log.
    if (!attachmentPath.isEmpty())
        body += QLatin1Char('\n') + tr("Please attach the generated debug log manually") + QStringLiteral(": ") + attachmentPath;
    QUrl url(QStringLiteral("mailto:") + recipient);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("subject"), subject);
    query.addQueryItem(QStringLiteral("body"), body);
    url.setQuery(query);
    return QDesktopServices::openUrl(url);
#endif
}


homeform::~homeform() {
    // Cleanup FIT backup thread
    if (fitBackupThread && fitBackupThread->isRunning()) {
        fitBackupThread->quit();
        fitBackupThread->wait();
    }
    if (fitBackupWriter) {
        delete fitBackupWriter;
    }
    
    gpx_save_clicked();
    fit_save_clicked();
}

void homeform::aboutToQuit() {
    qDebug() << "homeform::aboutToQuit()";

#ifdef Q_OS_ANDROID
    // closing floating window
    if (floating_open)
        floatingOpen();
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/NotificationClient", "hide", "()V");
#endif

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    // End iOS Live Activity
    ios_liveactivity::endLiveActivity();
#endif
#endif

    QSettings settings;
    if (settings.value(QZSettings::fit_file_saved_on_quit, QZSettings::default_fit_file_saved_on_quit).toBool()) {
        qDebug() << "fit_file_saved_on_quit true";
        fit_save_clicked();
    }

    if (bluetoothManager->device())
        bluetoothManager->device()->disconnectBluetooth();
}

void homeform::trainProgramSignals() {
    if (bluetoothManager->device()) {
        disconnect(trainProgram, &trainprogram::start, bluetoothManager->device(), &bluetoothdevice::start);
        disconnect(trainProgram, &trainprogram::stop, bluetoothManager->device(), &bluetoothdevice::stop);
        disconnect(trainProgram, &trainprogram::stop, this, &homeform::StopFromTrainProgram);
        disconnect(trainProgram, &trainprogram::lap, this, &homeform::Lap);
        disconnect(trainProgram, &trainprogram::programFinished, this, &homeform::blackScreenDismissRequested);
        disconnect(trainProgram, &trainprogram::changeSpeed, ((treadmill *)bluetoothManager->device()),
                   &treadmill::changeSpeed);
        disconnect(trainProgram, &trainprogram::changeSpeed, this,
                   &homeform::onTrainingProgramSpeedChanged);
        disconnect(trainProgram, &trainprogram::changeInclination, ((treadmill *)bluetoothManager->device()),
                   &treadmill::changeInclination);
        disconnect(trainProgram, &trainprogram::changeNextInclination300Meters, bluetoothManager->device(),
                   &bluetoothdevice::changeNextInclination300Meters);
        disconnect(trainProgram, &trainprogram::changeInclination, ((bike *)bluetoothManager->device()),
                   &bike::changeInclination);
        disconnect(trainProgram, &trainprogram::changeFanSpeed, ((treadmill *)bluetoothManager->device()),
                   &treadmill::changeFanSpeed);
        disconnect(trainProgram, &trainprogram::changeSpeedAndInclination, ((treadmill *)bluetoothManager->device()),
                   &treadmill::changeSpeedAndInclination);
        disconnect(trainProgram, &trainprogram::changeResistance, ((bike *)bluetoothManager->device()),
                   &bike::changeResistance);
        disconnect(trainProgram, &trainprogram::changeRequestedPelotonResistance, ((bike *)bluetoothManager->device()),
                   &bike::changeRequestedPelotonResistance);
        disconnect(trainProgram, &trainprogram::changeCadence, ((bike *)bluetoothManager->device()),
                   &bike::changeCadence);
        disconnect(trainProgram, &trainprogram::changePower, ((treadmill *)bluetoothManager->device()), &treadmill::changePower);
        disconnect(trainProgram, &trainprogram::intervalTransitionApplied, ((treadmill *)bluetoothManager->device()),
                   &treadmill::onTrainingProgramTransition);
        disconnect(trainProgram, &trainprogram::changePower, ((bike *)bluetoothManager->device()), &bike::changePower);
        disconnect(trainProgram, &trainprogram::changePower, ((rower *)bluetoothManager->device()),
                   &rower::changePower);
        disconnect(trainProgram, &trainprogram::changeSpeed, ((rower *)bluetoothManager->device()),
                   &rower::changeSpeed);
        disconnect(trainProgram, &trainprogram::changeCadence, ((elliptical *)bluetoothManager->device()),
                   &elliptical::changeCadence);
        disconnect(trainProgram, &trainprogram::changePower, ((elliptical *)bluetoothManager->device()),
                   &elliptical::changePower);
        disconnect(trainProgram, &trainprogram::changeInclination, ((elliptical *)bluetoothManager->device()),
                   &elliptical::changeInclination);
        disconnect(trainProgram, &trainprogram::changeResistance, ((elliptical *)bluetoothManager->device()),
                   &elliptical::changeResistance);
        disconnect(trainProgram, &trainprogram::changeRequestedPelotonResistance,
                   ((elliptical *)bluetoothManager->device()), &elliptical::changeRequestedPelotonResistance);
        disconnect(((treadmill *)bluetoothManager->device()), &treadmill::tapeStarted, trainProgram,
                   &trainprogram::onTapeStarted);
        disconnect(((treadmill *)bluetoothManager->device()), &treadmill::buttonHWStart, this,
                   &homeform::StartFromDevice);
        disconnect(((treadmill *)bluetoothManager->device()), &treadmill::buttonHWPause, this,
                   &homeform::PauseFromDevice);
        disconnect(((treadmill *)bluetoothManager->device()), &treadmill::buttonHWStop, this,
                   &homeform::StopFromDevice);
        disconnect(((bike *)bluetoothManager->device()), &bike::bikeStarted, trainProgram,
                   &trainprogram::onTapeStarted);
        disconnect(trainProgram, &trainprogram::changeGeoPosition, bluetoothManager->device(),
                   &bluetoothdevice::changeGeoPosition);
        disconnect(this, &homeform::workoutEventStateChanged, bluetoothManager->device(),
                   &bluetoothdevice::workoutEventStateChanged);
        disconnect(trainProgram, &trainprogram::changeTimestamp, this, &homeform::changeTimestamp);
        disconnect(trainProgram, &trainprogram::toastRequest, this, &homeform::onToastRequested);
        disconnect(trainProgram, &trainprogram::intervalTransitionApplied, this,
                   &homeform::onTrainingProgramIntervalTransition);
        disconnect(trainProgram, &trainprogram::zwiftLoginState, this, &homeform::zwiftLoginState);

        connect(trainProgram, &trainprogram::start, bluetoothManager->device(), &bluetoothdevice::start);
        connect(trainProgram, &trainprogram::stop, bluetoothManager->device(), &bluetoothdevice::stop);
        connect(trainProgram, &trainprogram::stop, this, &homeform::StopFromTrainProgram);
        connect(trainProgram, &trainprogram::lap, this, &homeform::Lap);
        // the end of the program removes the black layer even when "Stop at the end" is off
        connect(trainProgram, &trainprogram::programFinished, this, &homeform::blackScreenDismissRequested);
        connect(trainProgram, &trainprogram::toastRequest, this, &homeform::onToastRequested);
        connect(trainProgram, &trainprogram::intervalTransitionApplied, this,
                &homeform::onTrainingProgramIntervalTransition);
        // Connect training program speed changes to reset HR PID timer
        connect(trainProgram, &trainprogram::changeSpeed, this,
                &homeform::onTrainingProgramSpeedChanged);
        if (bluetoothManager->device()->deviceType() == TREADMILL) {
            connect(trainProgram, &trainprogram::changeSpeed, ((treadmill *)bluetoothManager->device()),
                    &treadmill::changeSpeed);
            connect(trainProgram, &trainprogram::changeFanSpeed, ((treadmill *)bluetoothManager->device()),
                    &treadmill::changeFanSpeed);
            connect(trainProgram, &trainprogram::changeInclination, ((treadmill *)bluetoothManager->device()),
                    &treadmill::changeInclination);
            connect(trainProgram, &trainprogram::changeSpeedAndInclination, ((treadmill *)bluetoothManager->device()),
                    &treadmill::changeSpeedAndInclination);
            connect(trainProgram, &trainprogram::intervalTransitionApplied, ((treadmill *)bluetoothManager->device()),
                    &treadmill::onTrainingProgramTransition);
            connect(((treadmill *)bluetoothManager->device()), &treadmill::tapeStarted, trainProgram,
                    &trainprogram::onTapeStarted);
            connect(((treadmill *)bluetoothManager->device()), &treadmill::buttonHWStart, this,
                    &homeform::StartFromDevice);
            connect(((treadmill *)bluetoothManager->device()), &treadmill::buttonHWPause, this,
                    &homeform::PauseFromDevice);
            connect(((treadmill *)bluetoothManager->device()), &treadmill::buttonHWStop, this,
                    &homeform::StopFromDevice);
            connect(trainProgram, &trainprogram::changePower, ((treadmill *)bluetoothManager->device()), &treadmill::changePower);
        } else if (bluetoothManager->device()->deviceType() == BIKE) {
            connect(trainProgram, &trainprogram::changeCadence, ((bike *)bluetoothManager->device()),
                    &bike::changeCadence);
            connect(trainProgram, &trainprogram::changePower, ((bike *)bluetoothManager->device()), &bike::changePower);
            connect(trainProgram, &trainprogram::changeInclination, ((bike *)bluetoothManager->device()),
                    &bike::changeInclination);
            connect(trainProgram, &trainprogram::changeResistance, ((bike *)bluetoothManager->device()),
                    &bike::changeResistance);
            connect(trainProgram, &trainprogram::changeRequestedPelotonResistance, ((bike *)bluetoothManager->device()),
                    &bike::changeRequestedPelotonResistance);
            connect(((bike *)bluetoothManager->device()), &bike::bikeStarted, trainProgram,
                    &trainprogram::onTapeStarted);
        } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
            connect(trainProgram, &trainprogram::changeCadence, ((elliptical *)bluetoothManager->device()),
                    &elliptical::changeCadence);
            connect(trainProgram, &trainprogram::changePower, ((elliptical *)bluetoothManager->device()),
                    &elliptical::changePower);
            connect(trainProgram, &trainprogram::changeInclination, ((elliptical *)bluetoothManager->device()),
                    &elliptical::changeInclination);
            connect(trainProgram, &trainprogram::changeResistance, ((elliptical *)bluetoothManager->device()),
                    &elliptical::changeResistance);
            connect(trainProgram, &trainprogram::changeRequestedPelotonResistance,
                    ((elliptical *)bluetoothManager->device()), &elliptical::changeRequestedPelotonResistance);
        } else if (bluetoothManager->device()->deviceType() == ROWING) {
            connect(trainProgram, &trainprogram::changePower, ((rower *)bluetoothManager->device()),
                    &rower::changePower);
            connect(trainProgram, &trainprogram::changeResistance, ((rower *)bluetoothManager->device()),
                    &rower::changeResistance);
            connect(trainProgram, &trainprogram::changeCadence, ((rower *)bluetoothManager->device()),
                    &rower::changeCadence);
            connect(trainProgram, &trainprogram::changeSpeed, ((rower *)bluetoothManager->device()),
                    &rower::changeSpeed);
        }
        connect(trainProgram, &trainprogram::changeNextInclination300Meters, bluetoothManager->device(),
                &bluetoothdevice::changeNextInclination300Meters);
        connect(trainProgram, &trainprogram::changeGeoPosition, bluetoothManager->device(),
                &bluetoothdevice::changeGeoPosition);
        if (!gpxRouteFile.isEmpty() && bluetoothManager->device()->currentGPXBase64().isEmpty())
            bluetoothManager->device()->setGPXFile(gpxRouteFile);
        trainProgram->sendMapStart(bluetoothManager->device());
        connect(trainProgram, &trainprogram::changeTimestamp, this, &homeform::changeTimestamp);
        connect(this, &homeform::workoutEventStateChanged, bluetoothManager->device(),
                &bluetoothdevice::workoutEventStateChanged);
        connect(trainProgram, &trainprogram::zwiftLoginState, this, &homeform::zwiftLoginState);

        if (auto *lifeFitness = dynamic_cast<lifefitnesstreadmill *>(bluetoothManager->device())) {
            lifefitnessworkout::Program program;
            lifefitnessworkout::Profile profile;
            QSettings settings;
            profile.age = settings.value(QZSettings::age, QZSettings::default_age).toInt();
            profile.gender = settings.value(QZSettings::sex, QZSettings::default_sex).toString().compare(
                                 QStringLiteral("Female"), Qt::CaseInsensitive) == 0
                                 ? 1
                                 : 0;
            profile.weightKg = settings.value(QZSettings::weight, QZSettings::default_weight).toDouble();
            profile.heightCm = settings.value(QZSettings::height, QZSettings::default_height).toDouble();

            QString error;
            if (trainProgram && lifefitnessworkout::buildProgram(trainProgram->rows, trainProgram->description, profile,
                                                                  program, &error)) {
                lifeFitness->setLifeFitnessWorkout(program.summaryFrames, program.detailFrames);
            } else {
                lifeFitness->setLifeFitnessWorkout({}, {});
                if (!error.isEmpty())
                    qDebug() << QStringLiteral("Life Fitness workout not prepared:") << error;
            }
        }

        if (trainProgram) {
            // chartTargetWorkout() also returns true for pure heart-rate-driven rows (HRabove/HRbelow/zoneHR/etc,
            // e.g. Garmin-style HR triggered segments). Those don't have a target power/speed of their own, so a
            // treadmill running one of them should still get the speed/inclination chart (which also renders the
            // heart panel), not the bike/power chart.
            bool treadmillMode = bluetoothManager->device()->deviceType() == TREADMILL &&
                                  !trainProgram->powerzoneWorkout() &&
                                  (trainProgram->speedInclinationTargetWorkout() || trainProgram->chartTargetWorkout());
            setChartTreadmillMode(treadmillMode);
            bool chartWorkout = trainProgram->chartTargetWorkout() || trainProgram->speedInclinationTargetWorkout();
            setChartIconVisible(chartWorkout);
            if (chartFooterVisible()) {
                if (chartWorkout) {
                    // reloading
                    setChartFooterVisible(false);
                    setChartFooterVisible(true);
                } else {
                    setChartFooterVisible(false);
                }
            }
        }

        qDebug() << QStringLiteral("trainProgram associated to a device");
    } else {
        qDebug() << QStringLiteral("trainProgram NOT associated to a device");
    }
}

void homeform::onToastRequested(QString message) {
    QSettings settings;
    setToastRequested(message);

    // Use TTS if enabled
    if (settings.value(QZSettings::tts_enabled, QZSettings::default_tts_enabled).toBool()) {
        m_toastSaidByTts = message;
        speak(message);
    }
}

// The spoken texts are translated, so they are spoken with a voice of the language of the loaded
// translation: each translation names its language in the string below, and without a translation
// (or with an empty one) it stays "en". The voice is chosen once the engine is ready - on Android it
// binds after the constructor and a language set before that is dropped - and again when the
// translation changes. English when the engine has no voice for the language; then the language is
// tried again on the next phrase, so a voice installed meanwhile is picked up without a restart.
void homeform::speak(const QString &text) {
    //: Text-to-speech: not a word to translate - the code of the language of this translation, such as "de", "pt_BR" or "zh_CN". The voice that reads the translated texts aloud is chosen by it.
    QString language = tr("en", "TTS voice language").trimmed();

    if (language != m_speechLanguage && m_speech.state() == QTextToSpeech::Ready) {
        QLocale locale(language);
        // English, or a code QLocale does not know (C), is spoken with the English voice.
        bool wanted = locale.language() != QLocale::English && locale.language() != QLocale::C;
        // setLocale() emits localeChanged only when the engine took the language. Since Qt 6 it also
        // returns without the signal when the engine already has this language (qtexttospeech.cpp
        // v6.8.0:1187-1188), so that case counts as taken too.
        bool taken = wanted && m_speech.locale() == locale;
        if (wanted) {
            QMetaObject::Connection c =
                connect(&m_speech, &QTextToSpeech::localeChanged, this, [&taken]() { taken = true; });
            m_speech.setLocale(locale);
            disconnect(c);
        }
        if (!taken) {
            m_speech.setLocale(QLocale::English);
        }
        if (taken || !wanted) {
            m_speechLanguage = language;
        }
        qDebug() << "tts language" << language << "voice of the language" << taken << "voice"
                 << m_speech.voice().name();
    }
    m_speech.say(text);
}

// A toast is drawn by QML only, so a screen reader says nothing about it. Qt 5.15 cannot announce:
// QAccessibleAnnouncementEvent and Accessible.announce() come with Qt 6.8, and Android and iOS get them
// from Qt 6.9.2 (6.8.5 LTS) - as the same TYPE_ANNOUNCEMENT event and UIAccessibilityAnnouncementNotification
// as here. Nothing without a screen reader.
void homeform::announceForAccessibility(const QString &text) {
    // only the next toast can be the one TTS has just said
    const bool saidByTts = (text == m_toastSaidByTts);
    m_toastSaidByTts.clear();
    if (text.isEmpty() || saidByTts) {
        return;
    }
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                              "announceForAccessibility", "(Ljava/lang/String;)V",
                                              QAndroidJniObject::fromString(text).object<jstring>());
#endif
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    lockscreen::announceForAccessibility(text.toUtf8().constData());
#endif
#endif
}

// The page puts TalkBack's focus back after it made its items again (the edit mode of the home page,
// a tile added or removed: the focused button is gone, and TalkBack went back to the top of the
// page)
void homeform::accessibilityFocus(QObject *item) {
#ifdef Q_OS_ANDROID
    if (!item || !QAccessible::isActive())
        return;
    QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(item);
    if (!iface || !iface->isValid())
        return;
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity", "accessibilityFocus",
                                              "(I)V", jint(QAccessible::uniqueId(iface)));
#else
    Q_UNUSED(item)
#endif
}

void homeform::onTrainingProgramIntervalTransition() {
    QSettings settings;
    if (settings.value(QZSettings::trainprogram_sound_on_segment,
                       QZSettings::default_trainprogram_sound_on_segment)
            .toBool()) {
        emit trainingProgramIntervalSoundRequested();
    }
}

void homeform::onTrainingProgramSpeedChanged(double speed) {
    // Record the timestamp when the training program changed speed
    // This is used by the HR PID controller to avoid race conditions
    lastTrainingProgramSpeedChange = QDateTime::currentDateTime();
}


QStringList homeform::tile_order() {

    QStringList r;
    r.reserve(100);
    for (int i = 0; i < 100; i++) {
        r.append(QString::number(i));
    }
    return r;
}

// these events are coming from the SS2K, so when the auto resistance is off, this event shouldn't be processed
void homeform::gearUp() {
    if (autoResistance()) {
        Plus(QStringLiteral("gears"));
        // Reset automatic shifting timers when user manually changes gears
        automaticShiftingGearUpStartTime = QDateTime::currentDateTime();
        automaticShiftingGearDownStartTime = QDateTime::currentDateTime();
    }
}

void homeform::gearDown() {
    if (autoResistance()) {
        Minus(QStringLiteral("gears"));
        // Reset automatic shifting timers when user manually changes gears
        automaticShiftingGearUpStartTime = QDateTime::currentDateTime();
        automaticShiftingGearDownStartTime = QDateTime::currentDateTime();
    }
}

void homeform::externalControllerGearUp() {
    const bool useManualResistance = dynamic_cast<cscbike *>(bluetoothManager->device()) &&
                                      cscbike::useCustomResistancePowerTable();
    if (useManualResistance || autoResistance()) {
        Plus(useManualResistance ? QStringLiteral("resistance") : QStringLiteral("gears"));
        automaticShiftingGearUpStartTime = QDateTime::currentDateTime();
        automaticShiftingGearDownStartTime = QDateTime::currentDateTime();
    }
}

void homeform::externalControllerGearDown() {
    const bool useManualResistance = dynamic_cast<cscbike *>(bluetoothManager->device()) &&
                                      cscbike::useCustomResistancePowerTable();
    if (useManualResistance || autoResistance()) {
        Minus(useManualResistance ? QStringLiteral("resistance") : QStringLiteral("gears"));
        automaticShiftingGearUpStartTime = QDateTime::currentDateTime();
        automaticShiftingGearDownStartTime = QDateTime::currentDateTime();
    }
}

static bool isResistanceTileButton(const QString &name) {
    return name == QStringLiteral("resistance_plus") || name == QStringLiteral("resistance_minus") ||
           name == QStringLiteral("target_resistance_plus") || name == QStringLiteral("target_resistance_minus") ||
           name.startsWith(QStringLiteral("preset_resistance_"));
}

int homeform::resistanceTilePressed(const QString &kind, const QString &name) {
    bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (!dev || dev->autoResistance() || !isResistanceTileButton(name)) {
        return 0;
    }
    // only bikes and rowers drop the level with Auto Resistance off (elliptical::changeResistance always applies it)
    if (dev->deviceType() != BIKE && dev->deviceType() != ROWING) {
        return 0;
    }
    // a CSC sensor has no resistance to set: these tiles only feed its power estimate and already work.
    // Skandika sends lastRequestedResistance() with Auto Resistance off, so these tiles already work there too.
    // Renpho releases the control of the bike on every update while Auto Resistance is off, so a level
    // applied here would never be written: keep it as it is
    if (dynamic_cast<cscbike *>(dev) || dynamic_cast<skandikawiribike *>(dev) || dynamic_cast<renphobike *>(dev)) {
        return 0;
    }
    if (!m_resistanceTilesWithoutAutoResistance) {
        qDebug() << QStringLiteral("resistance tile with auto resistance off: asking") << kind << name;
        return 2;
    }
    applyResistanceTileWithAutoResistanceOff(kind, name);
    return 1;
}

void homeform::applyResistanceTileWithAutoResistanceOff(const QString &kind, const QString &name) {
    bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (!dev) {
        return;
    }
    m_resistanceTilesWithoutAutoResistance = true;
    qDebug() << QStringLiteral("resistance tile with auto resistance off") << kind << name;
    // changeResistance() drops the level while Auto Resistance is off; lift it for this press only, so apps and
    // training programs keep being ignored
    const bool autoResistanceWas = dev->autoResistance();
    dev->setAutoResistance(true);
    if (kind == QStringLiteral("plus")) {
        Plus(name);
    } else if (kind == QStringLiteral("minus")) {
        Minus(name);
    } else {
        LargeButton(name);
    }
    dev->setAutoResistance(autoResistanceWas);
}

void homeform::speedPlus() {
    Plus(QStringLiteral("speed"));
}

void homeform::speedMinus() {
    Minus(QStringLiteral("speed"));
}

void homeform::inclinationPlus() {
    Plus(QStringLiteral("inclination"));
}

void homeform::inclinationMinus() {
    Minus(QStringLiteral("inclination"));
}

void homeform::ftmsAccessoryConnected(smartspin2k *d) {
    connect(this, &homeform::autoResistanceChanged, d, &smartspin2k::autoResistanceChanged);
    connect(d, &smartspin2k::gearUp, this, &homeform::externalControllerGearUp);
    connect(d, &smartspin2k::gearDown, this, &homeform::externalControllerGearDown);
}

// Share of the strings a translation needs to be offered in the app language list
static const int minTranslatedPercent = 50;

// How many strings a compiled translation holds, which QTranslator does not tell. A .qm file is a
// 16-byte header and then sections (a tag, a length); the Hashes one has 8 bytes for each string.
static int translatedStrings(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return 0;
    }
    const quint8 hashesSection = 0x42;
    QDataStream data(&file);
    data.skipRawData(16);
    while (!data.atEnd()) {
        quint8 tag = 0;
        quint32 length = 0;
        data >> tag >> length;
        if (tag == hashesSection) {
            return length / 8;
        }
        data.skipRawData(length);
    }
    return 0;
}

static QStringList findTranslatedLanguages() {
    const QDir translations(QStringLiteral(":/translations/translations"));
    const QString prefix = QStringLiteral("qdomyos-zwift_");
    QMap<QString, int> strings;
    int most = 0;
    for (const QString &file : translations.entryList({prefix + QStringLiteral("*.qm")})) {
        const int count = translatedStrings(translations.filePath(file));
        strings.insert(QFileInfo(file).completeBaseName().mid(prefix.length()), count);
        most = qMax(most, count);
    }

    // The total is not in the files: the fullest translation counts as all the strings
    QStringList languages;
    for (auto it = strings.constBegin(); it != strings.constEnd(); ++it) {
        // As in loadAppTranslation: a regional language with no strings shows its base one (pt_BR -> pt)
        const int count = it.value() > 0 ? it.value() : strings.value(it.key().section(QLatin1Char('_'), 0, 0));
        if (count > 0 && count * 100 >= most * minTranslatedPercent) {
            languages.append(it.key());
        }
    }
    qDebug() << "Translated app languages:" << languages;
    return languages;
}

// The languages of the app language list, taken from the translations of this build: a translation
// that gets far enough shows up by itself. Settings asks each time it opens, the files are read once.
QStringList homeform::translatedLanguages() {
    static const QStringList languages = findTranslatedLanguages();
    return languages;
}

// Loads the translation for the app language setting: "auto" (or empty) follows the system locale,
// "en" is the built-in source language and needs no translator. A saved language with no translation
// acts as "auto", which is also what the list shows for it. "auto" on a Chinese system picks the file by
// script: zh_TW for Traditional, zh_CN for Simplified. Called at start and on a change.
void homeform::loadAppTranslation(const QString &language) {
    static QTranslator *translator = nullptr;
    if (translator) {
        QCoreApplication::removeTranslator(translator);
    } else {
        translator = new QTranslator(QCoreApplication::instance());
    }

    QString configuredLanguage = language.trimmed();
    const bool followSystem =
        configuredLanguage.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0 || configuredLanguage.isEmpty();
    QString locale = followSystem ? QLocale::system().name() : configuredLanguage;
    locale.replace(QLatin1Char('-'), QLatin1Char('_'));
    // The Chinese translation files go by script, zh_TW Traditional Han and zh_CN Simplified Han, while a system
    // locale is named by region (zh_HK, zh_MO, zh_SG): QTranslator does not map one to the other either
    // (QTBUG-147455). The locale of Android drops the script in Qt 5 ("zh-Hant-US" is zh_CN), the first entry of
    // the system language list keeps it.
    if (followSystem && QLocale::system().language() == QLocale::Chinese) {
        const QLocale first(QLocale::system().uiLanguages().value(0));
        const QLocale chinese = first.language() == QLocale::Chinese ? first : QLocale::system();
        locale = chinese.script() == QLocale::TraditionalHanScript ? QStringLiteral("zh_TW") : QStringLiteral("zh_CN");
    }

    auto tryLoadTranslation = [&](const QString &localeKey, const QString &sourceLabel) -> bool {
        if (localeKey.isEmpty()) {
            return false;
        }
        if (translator->load(QStringLiteral(":/translations/translations/qdomyos-zwift_") + localeKey)) {
            // A file with no translated strings loads fine but would keep the app in English:
            // skip it, so a regional locale falls back to its language (pt_BR -> pt)
            if (translator->isEmpty()) {
                qDebug() << "Translation file is empty for" << sourceLabel << ":" << localeKey;
                return false;
            }
            QCoreApplication::installTranslator(translator);
            qDebug() << "Translation loaded successfully for" << sourceLabel << ":" << localeKey;
            return true;
        }
        return false;
    };

    // "en" is the built-in source language, so we don't load any translator for it.
    if (locale.startsWith(QStringLiteral("en"), Qt::CaseInsensitive)) {
        qDebug() << "Language setting resolves to English. Using built-in source strings.";
    } else {
        bool loaded = tryLoadTranslation(locale, QStringLiteral("locale"));
        if (!loaded && locale.contains(QLatin1Char('_'))) {
            loaded = tryLoadTranslation(locale.section(QLatin1Char('_'), 0, 0), QStringLiteral("language"));
        }
        // Qt names the Norwegian locales nb_NO and nn_NO, the translation file is "no" (QTBUG-107781)
        const QString languageCode = locale.section(QLatin1Char('_'), 0, 0);
        if (!loaded && (languageCode == QStringLiteral("nb") || languageCode == QStringLiteral("nn"))) {
            loaded = tryLoadTranslation(QStringLiteral("no"), QStringLiteral("language"));
        }
        if (!loaded && !followSystem) {
            loadAppTranslation(QStringLiteral("auto"));
            return;
        }
        if (!loaded) {
            qDebug() << "No translation available for locale:" << locale << "- using default (English)";
        }
    }
}

void homeform::setAppLanguage(const QString &language) {
    loadAppTranslation(language);
    // qsTr() bindings in QML follow by themselves; the tile titles are set again in sortTiles()
    engine->retranslate();
    sortTiles();
    // the web pages took their texts when they were loaded: the open ones ask for them again
    emit appLanguageChanged();
#ifdef Q_OS_ANDROID
    // and so did the notification, which is up once a device is connected
    QSettings settings;
    if (bluetoothManager && bluetoothManager->device() &&
        settings.value(QZSettings::android_notification_v2, QZSettings::default_android_notification_v2).toBool())
        android_notification_apply(true);
#endif
}

// The tile titles, in the current language and units: set when the tiles are made and again in
// sortTiles() (back from the settings, a change of language). A device renames some of them there.
void homeform::setTileNames() {
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    bool weight_kg_unit = settings.value(QZSettings::weight_kg_unit, QZSettings::default_weight_kg_unit).toBool();
    // Units shown in the tile names; only displayed, never compared or saved
    QString unit = tr("km");
    QString meters = tr("m", "unit: meters");
    QString weightLossUnit = tr("Kg");
    QString cm = tr("cm");
    if (miles) {
        unit = tr("mi");
        meters = tr("ft");
        cm = tr("in", "unit: inches");
    }
    // Same condition as the value in update(): with "Use kg for weight" it stays in kg
    if (miles && !weight_kg_unit) {
        weightLossUnit = tr("Oz");
    }

    speed->setName(tr("Speed (%1/h)").arg(unit));
    inclination->setName(tr("Inclination (%)"));
    negative_inclination->setName(tr("Descent (%1)").arg(meters));
    cadence->setName(tr("Cadence (rpm)"));
    elevation->setName(tr("Elev. Gain (%1)").arg(meters));
    calories->setName(tr("Calories (KCal)"));
    odometer->setName(tr("Odometer (%1)").arg(unit));
    pace->setName(tr("Pace (m/%1)").arg(unit));
    avg_pace->setName(tr("Avg Pace (m/%1)").arg(unit));
    grade_adjusted_pace->setName(tr("GAP (m/%1)").arg(unit));
    target_pace->setName(tr("T.Pace(m/%1)").arg(unit));
    pace_last500m->setName(tr("Pace 500m (m/%1)").arg(unit));
    resistance->setName(tr("Resistance"));
    peloton_resistance->setName(tr("Peloton R(%)"));
    target_resistance->setName(tr("Target R."));
    target_peloton_resistance->setName(tr("T.Peloton R(%)"));
    target_cadence->setName(tr("T.Cadence(rpm)"));
    target_power->setName(tr("T.Power(W)"));
    target_zone->setName(tr("T.Zone"));
    target_speed->setName(tr("T.Speed (%1/h)").arg(unit));
    target_incline->setName(tr("T.Incline (%)"));
    watt->setName(tr("Watts"));
    weightLoss->setName(tr("Weight Loss(%1)").arg(weightLossUnit));
    avgWatt->setName(tr("AVG Watts"));
    avgWattLap->setName(tr("AVG Watt Lap"));
    wattKg->setName(tr("Watt/Kg"));
    ftp->setName(tr("FTP Zone"));
    heart->setName(tr("Heart (bpm)"));
    fan->setName(tr("Fan Speed"));
    jouls->setName(tr("KJouls"));
    elapsed->setName(tr("Elapsed"));
    moving_time->setName(tr("Moving T."));
    datetime->setName(tr("Clock"));
    lapElapsed->setName(tr("Lap Elapsed"));
    remaningTimeTrainingProgramCurrentRow->setName(tr("Time to Next"));
    //: Tile title: the next steps (rows) of the loaded workout program, not a table row and not rowing.
    nextRows->setName(tr("Next Rows"));
    mets->setName(tr("METS"));
    targetMets->setName(tr("Target METS"));
    rss->setName(tr("RSS"));
    steeringAngle->setName(tr("Steering"));
    peloton_offset->setName(tr("Peloton Offset"));
    peloton_remaining->setName(tr("Peloton Rem."));
    strokesCount->setName(tr("Strokes Count"));
    strokesLength->setName(tr("Strokes Length"));
    gears->setName(tr("Gears"));
    biggearsPlus->setName(tr("GearsPlus"));
    biggearsMinus->setName(tr("GearsMinus"));
    autoVirtualShiftingCruise->setName(tr("Cruise"));
    autoVirtualShiftingClimb->setName(tr("Climb"));
    autoVirtualShiftingSprint->setName(tr("Sprint"));
    // the text on these button tiles: the name above is read by a screen reader only
    //: Button tile on the home page: one virtual gear up
    biggearsPlus->setLargeButtonLabel(tr("Gear +"));
    //: Button tile on the home page: one virtual gear down
    biggearsMinus->setLargeButtonLabel(tr("Gear -"));
    autoVirtualShiftingCruise->setLargeButtonLabel(tr("Cruise"));
    autoVirtualShiftingClimb->setLargeButtonLabel(tr("Climb"));
    autoVirtualShiftingSprint->setLargeButtonLabel(tr("Sprint"));
    //: Button tile on the home page: turns the ERG mode (the trainer holds the target power) on and off
    ergMode->setLargeButtonLabel(tr("ERG MODE"));
    //: Button tile on the home page: covers QZ with a black layer during a workout (OLED screens); press and hold
    //: anywhere to remove it
    blackScreen->setLargeButtonLabel(tr("BLACK SCREEN"));
    powerAvg->setName(tr("Power Avg"));
    hrv->setName(tr("HRV (ms)"));
    pidHR->setName(tr("PID Heart"));
    extIncline->setName(tr("Ext.Inclin.(%)"));
    instantaneousStrideLengthCM->setName(tr("Stride L.(%1)").arg(cm));
    groundContactMS->setName(tr("Ground C.(ms)"));
    verticalOscillationMM->setName(tr("Vert.Osc.(mm)"));
    stepCount->setName(tr("Step Count"));
    setHrZoneTileNames(settings.value(QZSettings::tile_hr_time_in_zone_individual_mode,
                                      QZSettings::default_tile_hr_time_in_zone_individual_mode)
                           .toBool());
    //: Tile title: time spent in heat zone %1, from a CORE body temperature sensor
    const QString heatZone = tr("Heat Zone %1");
    tile_heat_time_in_zone_1->setName(heatZone.arg(1));
    tile_heat_time_in_zone_2->setName(heatZone.arg(2));
    tile_heat_time_in_zone_3->setName(heatZone.arg(3));
    tile_heat_time_in_zone_4->setName(heatZone.arg(4));
    //: Tile title: core body temperature, from a CORE sensor
    coreTemperature->setName(tr("Core Temp"));

    // The speed preset buttons: the default label follows the unit and the language
    preset_speed_1->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_1_label, QZSettings::default_tile_preset_speed_1_label).toString(),
        QZSettings::default_tile_preset_speed_1_label,
        settings.value(QZSettings::tile_preset_speed_1_value, QZSettings::default_tile_preset_speed_1_value).toDouble(),
        miles));
    preset_speed_2->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_2_label, QZSettings::default_tile_preset_speed_2_label).toString(),
        QZSettings::default_tile_preset_speed_2_label,
        settings.value(QZSettings::tile_preset_speed_2_value, QZSettings::default_tile_preset_speed_2_value).toDouble(),
        miles));
    preset_speed_3->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_3_label, QZSettings::default_tile_preset_speed_3_label).toString(),
        QZSettings::default_tile_preset_speed_3_label,
        settings.value(QZSettings::tile_preset_speed_3_value, QZSettings::default_tile_preset_speed_3_value).toDouble(),
        miles));
    preset_speed_4->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_4_label, QZSettings::default_tile_preset_speed_4_label).toString(),
        QZSettings::default_tile_preset_speed_4_label,
        settings.value(QZSettings::tile_preset_speed_4_value, QZSettings::default_tile_preset_speed_4_value).toDouble(),
        miles));
    preset_speed_5->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_5_label, QZSettings::default_tile_preset_speed_5_label).toString(),
        QZSettings::default_tile_preset_speed_5_label,
        settings.value(QZSettings::tile_preset_speed_5_value, QZSettings::default_tile_preset_speed_5_value).toDouble(),
        miles));
    preset_speed_6->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_6_label, QZSettings::default_tile_preset_speed_6_label).toString(),
        QZSettings::default_tile_preset_speed_6_label,
        settings.value(QZSettings::tile_preset_speed_6_value, QZSettings::default_tile_preset_speed_6_value).toDouble(),
        miles));
    preset_speed_7->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_7_label, QZSettings::default_tile_preset_speed_7_label).toString(),
        QZSettings::default_tile_preset_speed_7_label,
        settings.value(QZSettings::tile_preset_speed_7_value, QZSettings::default_tile_preset_speed_7_value).toDouble(),
        miles));
    preset_speed_8->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_8_label, QZSettings::default_tile_preset_speed_8_label).toString(),
        QZSettings::default_tile_preset_speed_8_label,
        settings.value(QZSettings::tile_preset_speed_8_value, QZSettings::default_tile_preset_speed_8_value).toDouble(),
        miles));
    preset_speed_9->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_9_label, QZSettings::default_tile_preset_speed_9_label).toString(),
        QZSettings::default_tile_preset_speed_9_label,
        settings.value(QZSettings::tile_preset_speed_9_value, QZSettings::default_tile_preset_speed_9_value).toDouble(),
        miles));
    preset_speed_10->setLargeButtonLabel(speedPresetTileLabel(
        settings.value(QZSettings::tile_preset_speed_10_label, QZSettings::default_tile_preset_speed_10_label).toString(),
        QZSettings::default_tile_preset_speed_10_label,
        settings.value(QZSettings::tile_preset_speed_10_value, QZSettings::default_tile_preset_speed_10_value).toDouble(),
        miles));

    // The resistance preset buttons: the default label follows the language and the resistance of the tile
    preset_resistance_1->setLargeButtonLabel(resistancePresetTileLabel(
        settings.value(QZSettings::tile_preset_resistance_1_label, QZSettings::default_tile_preset_resistance_1_label).toString(),
        QZSettings::default_tile_preset_resistance_1_label,
        settings.value(QZSettings::tile_preset_resistance_1_value, QZSettings::default_tile_preset_resistance_1_value).toDouble()));
    preset_resistance_2->setLargeButtonLabel(resistancePresetTileLabel(
        settings.value(QZSettings::tile_preset_resistance_2_label, QZSettings::default_tile_preset_resistance_2_label).toString(),
        QZSettings::default_tile_preset_resistance_2_label,
        settings.value(QZSettings::tile_preset_resistance_2_value, QZSettings::default_tile_preset_resistance_2_value).toDouble()));
    preset_resistance_3->setLargeButtonLabel(resistancePresetTileLabel(
        settings.value(QZSettings::tile_preset_resistance_3_label, QZSettings::default_tile_preset_resistance_3_label).toString(),
        QZSettings::default_tile_preset_resistance_3_label,
        settings.value(QZSettings::tile_preset_resistance_3_value, QZSettings::default_tile_preset_resistance_3_value).toDouble()));
    preset_resistance_4->setLargeButtonLabel(resistancePresetTileLabel(
        settings.value(QZSettings::tile_preset_resistance_4_label, QZSettings::default_tile_preset_resistance_4_label).toString(),
        QZSettings::default_tile_preset_resistance_4_label,
        settings.value(QZSettings::tile_preset_resistance_4_value, QZSettings::default_tile_preset_resistance_4_value).toDouble()));
    preset_resistance_5->setLargeButtonLabel(resistancePresetTileLabel(
        settings.value(QZSettings::tile_preset_resistance_5_label, QZSettings::default_tile_preset_resistance_5_label).toString(),
        QZSettings::default_tile_preset_resistance_5_label,
        settings.value(QZSettings::tile_preset_resistance_5_value, QZSettings::default_tile_preset_resistance_5_value).toDouble()));

    // The power zone preset buttons: the default label follows the language
    //: Button of a preset tile: sets the power target to power zone %1 (the default label of the tile)
    const QString powerZone = tr("Zone %1");
    const QPair<DataObject *, QPair<QString, QString>> powerZonePresets[] = {
        {preset_powerzone_1, {QZSettings::tile_preset_powerzone_1_label, QZSettings::default_tile_preset_powerzone_1_label}},
        {preset_powerzone_2, {QZSettings::tile_preset_powerzone_2_label, QZSettings::default_tile_preset_powerzone_2_label}},
        {preset_powerzone_3, {QZSettings::tile_preset_powerzone_3_label, QZSettings::default_tile_preset_powerzone_3_label}},
        {preset_powerzone_4, {QZSettings::tile_preset_powerzone_4_label, QZSettings::default_tile_preset_powerzone_4_label}},
        {preset_powerzone_5, {QZSettings::tile_preset_powerzone_5_label, QZSettings::default_tile_preset_powerzone_5_label}},
        {preset_powerzone_6, {QZSettings::tile_preset_powerzone_6_label, QZSettings::default_tile_preset_powerzone_6_label}},
        {preset_powerzone_7, {QZSettings::tile_preset_powerzone_7_label, QZSettings::default_tile_preset_powerzone_7_label}},
    };
    for (int i = 0; i < 7; i++) {
        const QString &key = powerZonePresets[i].second.first;
        const QString &defaultLabel = powerZonePresets[i].second.second;
        powerZonePresets[i].first->setLargeButtonLabel(
            zonePresetTileLabel(settings.value(key, defaultLabel).toString(), defaultLabel, powerZone.arg(i + 1)));
    }
}

QString homeform::resistancePresetTileLabel(const QString &label, const QString &defaultLabel, double resistance) {
    if (label != defaultLabel) {
        return label;
    }
    // the resistance the button sets: the tile passes the value to changeResistance(resistance_t), a whole number
    //: Button of a preset tile: sets the resistance to %1 (the default label of the tile; "Res." is short for resistance)
    return tr("Res. %1").arg(static_cast<resistance_t>(resistance));
}

double homeform::targetSpeedKmh(bluetoothdevice *device) {
    switch (device->deviceType()) {
    case TREADMILL:
        return ((treadmill *)device)->lastRequestedSpeed().value();
    case ROWING:
        return ((rower *)device)->lastRequestedSpeed().value();
    case ELLIPTICAL:
        return ((elliptical *)device)->lastRequestedSpeed().value();
    default:
        return 0;
    }
}

// The heart rate zone tiles show the time in zone N and above ("N+"), or in zone N only
void homeform::setHrZoneTileNames(bool individualMode) {
    DataObject *tiles[] = {tile_hr_time_in_zone_1, tile_hr_time_in_zone_2, tile_hr_time_in_zone_3,
                           tile_hr_time_in_zone_4, tile_hr_time_in_zone_5};
    for (int i = 0; i < 5; i++) {
        // zone 5 is the last one, "5+" would be the same
        if (individualMode || i == 4) {
            //: Tile title: time spent in heart rate zone %1 only
            tiles[i]->setName(tr("HR Zone %1").arg(i + 1));
        } else {
            //: Tile title: time spent in heart rate zone %1 and in the zones above it
            tiles[i]->setName(tr("HR Zone %1+").arg(i + 1));
        }
    }
}

bool homeform::floatingMetricsSupported() {
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    return iosFloatingMetrics::supported();
#else
    return false;
#endif
}

void homeform::toggleFloatingMetrics() {
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    const bool running = iosFloatingMetrics::running();
    const bool supported = iosFloatingMetrics::supported();
    qDebug() << "Floating metrics: toggle requested, running" << running << "supported" << supported;
    if (running) {
        iosFloatingMetrics::stop();
    } else if (supported) {
        updateFloatingMetrics();
        iosFloatingMetrics::start();
    }
#endif
}

void homeform::updateFloatingMetrics() {
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    QList<iosFloatingMetrics::Metric> metrics;
    for (QObject *object : dataList) {
        DataObject *tile = static_cast<DataObject *>(object);
        if (tile->visibleItem() && !tile->largeButton() && !tile->value().isEmpty())
            metrics.append(iosFloatingMetrics::Metric{tile->name(), tile->value(), tile->valueFontColor()});
    }
    iosFloatingMetrics::update(metrics, tr("No enabled metrics"));
#endif
}

QList<double> homeform::metricHistory(const QString &metric, int seconds) const {
    QSettings settings;
    return SessionLine::history(Session, metric, seconds,
                                settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool());
}

void homeform::sortTiles() {
    // Language and units may have changed in the settings; a device renames some tiles below
    setTileNames();

    QList<QObject *> list;
    if (!fillTiles(list, false))
        return;
    dataList = list;

    engine->rootContext()->setContextProperty(QStringLiteral("appModel"), QVariant::fromValue(dataList));
    emit tilesSorted();
}

void homeform::addTile(QList<QObject *> &list, DataObject *tile, const QString &enabledKey, const QString &orderKey) {
    list.append(tile);
    m_tileKeys.insert(tile, qMakePair(enabledKey, orderKey));
}

// Edit mode of the home page (modern look): the tiles of this device type that are off.
// One entry per settings key: the two gear tiles share theirs and are shown as one
QVariantList homeform::hiddenTiles() {
    QList<QObject *> all;
    QVariantList out;
    if (!fillTiles(all, true))
        return out;
    QSet<QString> keys;
    for (QObject *o : dataList)
        keys.insert(m_tileKeys.value(o).first);
    for (QObject *o : all) {
        const QString key = m_tileKeys.value(o).first;
        // a tile the device hides (visibleItem) would take an empty place once added
        if (key.isEmpty() || keys.contains(key) || !static_cast<DataObject *>(o)->visibleItem())
            continue;
        keys.insert(key);
        out.append(QVariant::fromValue(o));
    }
    return out;
}

QString homeform::tileEnabledKey(QObject *tile) const { return m_tileKeys.value(tile).first; }

// A tile on (at the end of the tiles shown) or off, from the edit mode of the home page.
// The grid is rebuilt once this call has returned (queued, not at once): the call comes from a
// delegate of the model being replaced. Queued, not 100 ms later as after moveTile(): a second
// tap a moment later counts the places the first one gave
void homeform::setTileEnabled(QObject *tile, bool enabled) {
    if (!tile || !m_tileKeys.contains(tile))
        return;
    const QPair<QString, QString> keys = m_tileKeys.value(tile);
    QSettings settings;
    qDebug() << "setTileEnabled" << static_cast<DataObject *>(tile)->name() << enabled << keys.first;
    if (enabled) {
        // after the last tile shown: one past the highest place of the enabled tiles (gridId is
        // the place sortTiles() used, with the default order of this device type when the key
        // is not stored), within the 100 places sortTiles() reads
        int last = -1;
        for (QObject *o : dataList)
            last = qMax(last, static_cast<DataObject *>(o)->gridId());
        // Tiles that share one order key take places one after another up to the key: Gears + and
        // Gears - (tile_biggears_order) stand at key - 1 and key, so the key of the pair is one more
        // past the last place, or one of them lands on the place of the last tile
        int sharing = 0;
        for (auto it = m_tileKeys.constBegin(); it != m_tileKeys.constEnd(); ++it)
            if (it.value().second == keys.second)
                sharing++;
        settings.setValue(keys.second, qMin(last + qMax(1, sharing), 99));
    }
    settings.setValue(keys.first, enabled);
    QMetaObject::invokeMethod(this, &homeform::sortTiles, Qt::QueuedConnection);
}

// The tiles of the current device type in their order: the enabled ones, or with all every tile
// the type can show (the tiles to add in the edit mode of the home page). The keys of each
// tile are kept for setTileEnabled(). False with no device yet
bool homeform::fillTiles(QList<QObject *> &list, bool all) {

    QSettings settings;
    bool pelotoncadence =
        settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();

    if (!bluetoothManager || !bluetoothManager->device())
        return false;

    if (bluetoothManager->device()->deviceType() == TREADMILL) {
        for (int i = 0; i < 100; i++) {
            if ((all || settings.value(QZSettings::tile_speed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_speed_order, 0).toInt() == i) {

                speed->setGridId(i);
                addTile(list, speed, QZSettings::tile_speed_enabled, QZSettings::tile_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_inclination_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_inclination_order, 0).toInt() == i) {
                inclination->setGridId(i);
                addTile(list, inclination, QZSettings::tile_inclination_enabled, QZSettings::tile_inclination_order);
            }

            if ((all || settings.value(QZSettings::tile_elevation_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elevation_order, 0).toInt() == i) {
                elevation->setGridId(i);
                addTile(list, elevation, QZSettings::tile_elevation_enabled, QZSettings::tile_elevation_order);
            }

            if ((all || settings.value(QZSettings::tile_elapsed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elapsed_order, 0).toInt() == i) {
                elapsed->setGridId(i);
                addTile(list, elapsed, QZSettings::tile_elapsed_enabled, QZSettings::tile_elapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_moving_time_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_moving_time_order, 19).toInt() == i) {
                moving_time->setGridId(i);
                addTile(list, moving_time, QZSettings::tile_moving_time_enabled, QZSettings::tile_moving_time_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_offset_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_offset_order, 20).toInt() == i) {
                peloton_offset->setGridId(i);
                addTile(list, peloton_offset, QZSettings::tile_peloton_offset_enabled, QZSettings::tile_peloton_offset_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_remaining_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_remaining_order, 20).toInt() == i) {
                peloton_remaining->setGridId(i);
                addTile(list, peloton_remaining, QZSettings::tile_peloton_remaining_enabled, QZSettings::tile_peloton_remaining_order);
            }

            if ((all || settings.value(QZSettings::tile_calories_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_calories_order, 0).toInt() == i) {
                calories->setGridId(i);
                addTile(list, calories, QZSettings::tile_calories_enabled, QZSettings::tile_calories_order);
            }

            if ((all || settings.value(QZSettings::tile_odometer_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_odometer_order, 0).toInt() == i) {
                odometer->setGridId(i);
                addTile(list, odometer, QZSettings::tile_odometer_enabled, QZSettings::tile_odometer_order);
            }

            if ((all || settings.value(QZSettings::tile_pace_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_pace_order, 0).toInt() == i) {
                pace->setGridId(i);
                addTile(list, pace, QZSettings::tile_pace_enabled, QZSettings::tile_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_pace_enabled, QZSettings::default_tile_avg_pace_enabled).toBool()) &&
                settings.value(QZSettings::tile_avg_pace_order, QZSettings::default_tile_avg_pace_order).toInt() == i) {
                avg_pace->setGridId(i);
                addTile(list, avg_pace, QZSettings::tile_avg_pace_enabled, QZSettings::tile_avg_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_grade_adjusted_pace_enabled,
                               QZSettings::default_tile_grade_adjusted_pace_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_grade_adjusted_pace_order,
                               QZSettings::default_tile_grade_adjusted_pace_order)
                        .toInt() == i) {
                grade_adjusted_pace->setGridId(i);
                addTile(list, grade_adjusted_pace, QZSettings::tile_grade_adjusted_pace_enabled, QZSettings::tile_grade_adjusted_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_watt_order, 0).toInt() == i) {
                watt->setGridId(i);
                addTile(list, watt, QZSettings::tile_watt_enabled, QZSettings::tile_watt_order);
            }

            if ((all || settings.value(QZSettings::tile_weight_loss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_weight_loss_order, 24).toInt() == i) {
                weightLoss->setGridId(i);
                addTile(list, weightLoss, QZSettings::tile_weight_loss_enabled, QZSettings::tile_weight_loss_order);
            }

            if ((all || settings.value(QZSettings::tile_avgwatt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avgwatt_order, 0).toInt() == i) {
                avgWatt->setGridId(i);
                addTile(list, avgWatt, QZSettings::tile_avgwatt_enabled, QZSettings::tile_avgwatt_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_watt_lap_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avg_watt_lap_order, 0).toInt() == i) {
                avgWattLap->setGridId(i);
                addTile(list, avgWattLap, QZSettings::tile_avg_watt_lap_enabled, QZSettings::tile_avg_watt_lap_order);
            }

            if ((all || settings.value(QZSettings::tile_ftp_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_ftp_order, 0).toInt() == i) {
                ftp->setGridId(i);
                addTile(list, ftp, QZSettings::tile_ftp_enabled, QZSettings::tile_ftp_order);
            }

            if ((all || settings.value(QZSettings::tile_jouls_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_jouls_order, 0).toInt() == i) {
                jouls->setGridId(i);
                addTile(list, jouls, QZSettings::tile_jouls_enabled, QZSettings::tile_jouls_order);
            }

            if ((all || settings.value(QZSettings::tile_heart_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_heart_order, 0).toInt() == i) {
                heart->setGridId(i);
                addTile(list, heart, QZSettings::tile_heart_enabled, QZSettings::tile_heart_order);
            }

            if ((all || settings.value(QZSettings::tile_hrv_enabled, QZSettings::default_tile_hrv_enabled).toBool()) &&
                settings.value(QZSettings::tile_hrv_order, QZSettings::default_tile_hrv_order).toInt() == i) {
                hrv->setGridId(i);
                addTile(list, hrv, QZSettings::tile_hrv_enabled, QZSettings::tile_hrv_order);
            }
            if ((all || settings.value(QZSettings::tile_black_screen_enabled, QZSettings::default_tile_black_screen_enabled).toBool()) &&
                settings.value(QZSettings::tile_black_screen_order, QZSettings::default_tile_black_screen_order).toInt() == i) {
                blackScreen->setGridId(i);
                addTile(list, blackScreen, QZSettings::tile_black_screen_enabled, QZSettings::tile_black_screen_order);
            }

            if ((all || settings.value(QZSettings::tile_fan_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_fan_order, 0).toInt() == i) {
                fan->setGridId(i);
                addTile(list, fan, QZSettings::tile_fan_enabled, QZSettings::tile_fan_order);
            }

            if ((all || settings.value(QZSettings::tile_datetime_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_datetime_order, 0).toInt() == i) {
                datetime->setGridId(i);
                addTile(list, datetime, QZSettings::tile_datetime_enabled, QZSettings::tile_datetime_order);
            }

            if ((all || settings.value(QZSettings::tile_lapelapsed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_lapelapsed_order, 18).toInt() == i) {
                lapElapsed->setGridId(i);
                addTile(list, lapElapsed, QZSettings::tile_lapelapsed_enabled, QZSettings::tile_lapelapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_kg_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_watt_kg_order, 24).toInt() == i) {
                wattKg->setGridId(i);
                addTile(list, wattKg, QZSettings::tile_watt_kg_enabled, QZSettings::tile_watt_kg_order);
            }

            if ((all || settings.value(QZSettings::tile_remainingtimetrainprogramrow_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_remainingtimetrainprogramrow_order, 27).toInt() == i) {

                remaningTimeTrainingProgramCurrentRow->setGridId(i);
                addTile(list, remaningTimeTrainingProgramCurrentRow, QZSettings::tile_remainingtimetrainprogramrow_enabled, QZSettings::tile_remainingtimetrainprogramrow_order);
            }

            if ((all || settings.value(QZSettings::tile_nextrowstrainprogram_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_nextrowstrainprogram_order, 31).toInt() == i) {

                nextRows->setGridId(i);
                addTile(list, nextRows, QZSettings::tile_nextrowstrainprogram_enabled, QZSettings::tile_nextrowstrainprogram_order);
            }

            if ((all || settings.value(QZSettings::tile_mets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_mets_order, 28).toInt() == i) {

                mets->setGridId(i);
                addTile(list, mets, QZSettings::tile_mets_enabled, QZSettings::tile_mets_order);
            }
            if ((all || settings.value(QZSettings::tile_targetmets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_targetmets_order, 29).toInt() == i) {

                targetMets->setGridId(i);
                addTile(list, targetMets, QZSettings::tile_targetmets_enabled, QZSettings::tile_targetmets_order);
            }

            if ((all || settings.value(QZSettings::tile_target_speed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_speed_order, 28).toInt() == i) {
                target_speed->setGridId(i);
                addTile(list, target_speed, QZSettings::tile_target_speed_enabled, QZSettings::tile_target_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_target_incline_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_incline_order, 29).toInt() == i) {
                target_incline->setGridId(i);
                addTile(list, target_incline, QZSettings::tile_target_incline_enabled, QZSettings::tile_target_incline_order);
            }

            if ((all || settings.value(QZSettings::tile_cadence_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_cadence_order, 30).toInt() == i) {
                cadence->setGridId(i);
                addTile(list, cadence, QZSettings::tile_cadence_enabled, QZSettings::tile_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_pid_hr_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_pid_hr_order, 31).toInt() == i) {
                pidHR->setGridId(i);
                addTile(list, pidHR, QZSettings::tile_pid_hr_enabled, QZSettings::tile_pid_hr_order);
            }

            if ((all || settings.value(QZSettings::tile_instantaneous_stride_length_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_instantaneous_stride_length_order, 32).toInt() == i) {
                instantaneousStrideLengthCM->setGridId(i);
                addTile(list, instantaneousStrideLengthCM, QZSettings::tile_instantaneous_stride_length_enabled, QZSettings::tile_instantaneous_stride_length_order);
            }

            if ((all || settings.value(QZSettings::tile_ground_contact_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_ground_contact_order, 33).toInt() == i) {
                groundContactMS->setGridId(i);
                addTile(list, groundContactMS, QZSettings::tile_ground_contact_enabled, QZSettings::tile_ground_contact_order);
            }

            if ((all || settings.value(QZSettings::tile_vertical_oscillation_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_vertical_oscillation_order, 34).toInt() == i) {
                verticalOscillationMM->setGridId(i);
                addTile(list, verticalOscillationMM, QZSettings::tile_vertical_oscillation_enabled, QZSettings::tile_vertical_oscillation_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_speed_1_enabled, QZSettings::default_tile_preset_speed_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_1_order, QZSettings::default_tile_preset_speed_1_order)
                        .toInt() == i) {
                preset_speed_1->setGridId(i);
                addTile(list, preset_speed_1, QZSettings::tile_preset_speed_1_enabled, QZSettings::tile_preset_speed_1_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_2_enabled, QZSettings::default_tile_preset_speed_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_2_order, QZSettings::default_tile_preset_speed_2_order)
                        .toInt() == i) {
                preset_speed_2->setGridId(i);
                addTile(list, preset_speed_2, QZSettings::tile_preset_speed_2_enabled, QZSettings::tile_preset_speed_2_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_3_enabled, QZSettings::default_tile_preset_speed_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_3_order, QZSettings::default_tile_preset_speed_3_order)
                        .toInt() == i) {
                preset_speed_3->setGridId(i);
                addTile(list, preset_speed_3, QZSettings::tile_preset_speed_3_enabled, QZSettings::tile_preset_speed_3_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_4_enabled, QZSettings::default_tile_preset_speed_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_4_order, QZSettings::default_tile_preset_speed_4_order)
                        .toInt() == i) {
                preset_speed_4->setGridId(i);
                addTile(list, preset_speed_4, QZSettings::tile_preset_speed_4_enabled, QZSettings::tile_preset_speed_4_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_5_enabled, QZSettings::default_tile_preset_speed_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_5_order, QZSettings::default_tile_preset_speed_5_order)
                        .toInt() == i) {
                preset_speed_5->setGridId(i);
                addTile(list, preset_speed_5, QZSettings::tile_preset_speed_5_enabled, QZSettings::tile_preset_speed_5_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_6_enabled, QZSettings::default_tile_preset_speed_6_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_6_order, QZSettings::default_tile_preset_speed_6_order)
                        .toInt() == i) {
                preset_speed_6->setGridId(i);
                addTile(list, preset_speed_6, QZSettings::tile_preset_speed_6_enabled, QZSettings::tile_preset_speed_6_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_7_enabled, QZSettings::default_tile_preset_speed_7_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_7_order, QZSettings::default_tile_preset_speed_7_order)
                        .toInt() == i) {
                preset_speed_7->setGridId(i);
                addTile(list, preset_speed_7, QZSettings::tile_preset_speed_7_enabled, QZSettings::tile_preset_speed_7_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_8_enabled, QZSettings::default_tile_preset_speed_8_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_8_order, QZSettings::default_tile_preset_speed_8_order)
                        .toInt() == i) {
                preset_speed_8->setGridId(i);
                addTile(list, preset_speed_8, QZSettings::tile_preset_speed_8_enabled, QZSettings::tile_preset_speed_8_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_9_enabled, QZSettings::default_tile_preset_speed_9_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_9_order, QZSettings::default_tile_preset_speed_9_order)
                        .toInt() == i) {
                preset_speed_9->setGridId(i);
                addTile(list, preset_speed_9, QZSettings::tile_preset_speed_9_enabled, QZSettings::tile_preset_speed_9_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_10_enabled, QZSettings::default_tile_preset_speed_10_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_10_order, QZSettings::default_tile_preset_speed_10_order)
                        .toInt() == i) {
                preset_speed_10->setGridId(i);
                addTile(list, preset_speed_10, QZSettings::tile_preset_speed_10_enabled, QZSettings::tile_preset_speed_10_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_1_enabled,
                           QZSettings::default_tile_preset_inclination_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_1_order,
                               QZSettings::default_tile_preset_inclination_1_order)
                        .toInt() == i) {
                preset_inclination_1->setGridId(i);
                addTile(list, preset_inclination_1, QZSettings::tile_preset_inclination_1_enabled, QZSettings::tile_preset_inclination_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_2_enabled,
                           QZSettings::default_tile_preset_inclination_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_2_order,
                               QZSettings::default_tile_preset_inclination_2_order)
                        .toInt() == i) {
                preset_inclination_2->setGridId(i);
                addTile(list, preset_inclination_2, QZSettings::tile_preset_inclination_2_enabled, QZSettings::tile_preset_inclination_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_3_enabled,
                           QZSettings::default_tile_preset_inclination_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_3_order,
                               QZSettings::default_tile_preset_inclination_3_order)
                        .toInt() == i) {
                preset_inclination_3->setGridId(i);
                addTile(list, preset_inclination_3, QZSettings::tile_preset_inclination_3_enabled, QZSettings::tile_preset_inclination_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_4_enabled,
                           QZSettings::default_tile_preset_inclination_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_4_order,
                               QZSettings::default_tile_preset_inclination_4_order)
                        .toInt() == i) {
                preset_inclination_4->setGridId(i);
                addTile(list, preset_inclination_4, QZSettings::tile_preset_inclination_4_enabled, QZSettings::tile_preset_inclination_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_5_enabled,
                           QZSettings::default_tile_preset_inclination_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_5_order,
                               QZSettings::default_tile_preset_inclination_5_order)
                        .toInt() == i) {
                preset_inclination_5->setGridId(i);
                addTile(list, preset_inclination_5, QZSettings::tile_preset_inclination_5_enabled, QZSettings::tile_preset_inclination_5_order);
            }

            if ((all || settings.value(QZSettings::tile_target_pace_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_pace_order, 50).toInt() == i) {
                target_pace->setGridId(i);
                addTile(list, target_pace, QZSettings::tile_target_pace_enabled, QZSettings::tile_target_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_step_count_enabled, QZSettings::default_tile_step_count_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_step_count_order, QZSettings::default_tile_step_count_order)
                        .toInt() == i) {

                stepCount->setGridId(i);
                addTile(list, stepCount, QZSettings::tile_step_count_enabled, QZSettings::tile_step_count_order);
            }            

            if ((all || settings.value(QZSettings::tile_rss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_rss_order, 53).toInt() == i) {
                rss->setGridId(i);
                addTile(list, rss, QZSettings::tile_rss_enabled, QZSettings::tile_rss_order);
            }

            if ((all || settings.value(QZSettings::tile_target_power_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_power_order, 20).toInt() == i) {
                target_power->setGridId(i);
                addTile(list, target_power, QZSettings::tile_target_power_enabled, QZSettings::tile_target_power_order);
            }

            if ((all || settings.value(QZSettings::tile_target_zone_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_zone_order, 24).toInt() == i) {
                target_zone->setGridId(i);
                addTile(list, target_zone, QZSettings::tile_target_zone_enabled, QZSettings::tile_target_zone_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_1_order, 0).toInt() == i) {
                tile_hr_time_in_zone_1->setGridId(i);
                addTile(list, tile_hr_time_in_zone_1, QZSettings::tile_hr_time_in_zone_1_enabled, QZSettings::tile_hr_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_2_order, 0).toInt() == i) {
                tile_hr_time_in_zone_2->setGridId(i);
                addTile(list, tile_hr_time_in_zone_2, QZSettings::tile_hr_time_in_zone_2_enabled, QZSettings::tile_hr_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_3_order, 0).toInt() == i) {
                tile_hr_time_in_zone_3->setGridId(i);
                addTile(list, tile_hr_time_in_zone_3, QZSettings::tile_hr_time_in_zone_3_enabled, QZSettings::tile_hr_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_4_order, 0).toInt() == i) {
                tile_hr_time_in_zone_4->setGridId(i);
                addTile(list, tile_hr_time_in_zone_4, QZSettings::tile_hr_time_in_zone_4_enabled, QZSettings::tile_hr_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_5_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_5_order, 0).toInt() == i) {
                tile_hr_time_in_zone_5->setGridId(i);
                addTile(list, tile_hr_time_in_zone_5, QZSettings::tile_hr_time_in_zone_5_enabled, QZSettings::tile_hr_time_in_zone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_1_order, 0).toInt() == i) {
                tile_heat_time_in_zone_1->setGridId(i);
                addTile(list, tile_heat_time_in_zone_1, QZSettings::tile_heat_time_in_zone_1_enabled, QZSettings::tile_heat_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_2_order, 0).toInt() == i) {
                tile_heat_time_in_zone_2->setGridId(i);
                addTile(list, tile_heat_time_in_zone_2, QZSettings::tile_heat_time_in_zone_2_enabled, QZSettings::tile_heat_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_3_order, 0).toInt() == i) {
                tile_heat_time_in_zone_3->setGridId(i);
                addTile(list, tile_heat_time_in_zone_3, QZSettings::tile_heat_time_in_zone_3_enabled, QZSettings::tile_heat_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_4_order, 0).toInt() == i) {
                tile_heat_time_in_zone_4->setGridId(i);
                addTile(list, tile_heat_time_in_zone_4, QZSettings::tile_heat_time_in_zone_4_enabled, QZSettings::tile_heat_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_coretemperature_enabled, QZSettings::default_tile_coretemperature_enabled).toBool()) &&
                settings.value(QZSettings::tile_coretemperature_order, QZSettings::default_tile_coretemperature_order).toInt() == i) {
                coreTemperature->setGridId(i);
                addTile(list, coreTemperature, QZSettings::tile_coretemperature_enabled, QZSettings::tile_coretemperature_order);
            }

            if ((all || settings.value(QZSettings::tile_negative_inclination_enabled, QZSettings::default_tile_negative_inclination_enabled).toBool()) &&
                settings.value(QZSettings::tile_negative_inclination_order, QZSettings::default_tile_negative_inclination_order).toInt() == i) {
                negative_inclination->setGridId(i);
                addTile(list, negative_inclination, QZSettings::tile_negative_inclination_enabled, QZSettings::tile_negative_inclination_order);
            }
        }
    } else     if (bluetoothManager->device()->deviceType() == STAIRCLIMBER) {
        for (int i = 0; i < 100; i++) {
            if ((all || settings.value(QZSettings::tile_speed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_speed_order, 0).toInt() == i) {

                speed->setGridId(i);
                addTile(list, speed, QZSettings::tile_speed_enabled, QZSettings::tile_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_inclination_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_inclination_order, 0).toInt() == i) {
                inclination->setGridId(i);
                addTile(list, inclination, QZSettings::tile_inclination_enabled, QZSettings::tile_inclination_order);
            }

            if ((all || settings.value(QZSettings::tile_elevation_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elevation_order, 0).toInt() == i) {
                elevation->setGridId(i);
                addTile(list, elevation, QZSettings::tile_elevation_enabled, QZSettings::tile_elevation_order);
            }

            if ((all || settings.value(QZSettings::tile_elapsed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elapsed_order, 0).toInt() == i) {
                elapsed->setGridId(i);
                addTile(list, elapsed, QZSettings::tile_elapsed_enabled, QZSettings::tile_elapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_moving_time_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_moving_time_order, 19).toInt() == i) {
                moving_time->setGridId(i);
                addTile(list, moving_time, QZSettings::tile_moving_time_enabled, QZSettings::tile_moving_time_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_offset_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_offset_order, 20).toInt() == i) {
                peloton_offset->setGridId(i);
                addTile(list, peloton_offset, QZSettings::tile_peloton_offset_enabled, QZSettings::tile_peloton_offset_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_remaining_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_remaining_order, 20).toInt() == i) {
                peloton_remaining->setGridId(i);
                addTile(list, peloton_remaining, QZSettings::tile_peloton_remaining_enabled, QZSettings::tile_peloton_remaining_order);
            }

            if ((all || settings.value(QZSettings::tile_calories_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_calories_order, 0).toInt() == i) {
                calories->setGridId(i);
                addTile(list, calories, QZSettings::tile_calories_enabled, QZSettings::tile_calories_order);
            }

            if ((all || settings.value(QZSettings::tile_odometer_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_odometer_order, 0).toInt() == i) {
                odometer->setGridId(i);
                addTile(list, odometer, QZSettings::tile_odometer_enabled, QZSettings::tile_odometer_order);
            }

            if ((all || settings.value(QZSettings::tile_pace_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_pace_order, 0).toInt() == i) {
                pace->setGridId(i);
                addTile(list, pace, QZSettings::tile_pace_enabled, QZSettings::tile_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_pace_enabled, QZSettings::default_tile_avg_pace_enabled).toBool()) &&
                settings.value(QZSettings::tile_avg_pace_order, QZSettings::default_tile_avg_pace_order).toInt() == i) {
                avg_pace->setGridId(i);
                addTile(list, avg_pace, QZSettings::tile_avg_pace_enabled, QZSettings::tile_avg_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_watt_order, 0).toInt() == i) {
                watt->setGridId(i);
                addTile(list, watt, QZSettings::tile_watt_enabled, QZSettings::tile_watt_order);
            }

            if ((all || settings.value(QZSettings::tile_weight_loss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_weight_loss_order, 24).toInt() == i) {
                weightLoss->setGridId(i);
                addTile(list, weightLoss, QZSettings::tile_weight_loss_enabled, QZSettings::tile_weight_loss_order);
            }

            if ((all || settings.value(QZSettings::tile_avgwatt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avgwatt_order, 0).toInt() == i) {
                avgWatt->setGridId(i);
                addTile(list, avgWatt, QZSettings::tile_avgwatt_enabled, QZSettings::tile_avgwatt_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_watt_lap_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avg_watt_lap_order, 0).toInt() == i) {
                avgWattLap->setGridId(i);
                addTile(list, avgWattLap, QZSettings::tile_avg_watt_lap_enabled, QZSettings::tile_avg_watt_lap_order);
            }

            if ((all || settings.value(QZSettings::tile_ftp_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_ftp_order, 0).toInt() == i) {
                ftp->setGridId(i);
                addTile(list, ftp, QZSettings::tile_ftp_enabled, QZSettings::tile_ftp_order);
            }

            if ((all || settings.value(QZSettings::tile_jouls_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_jouls_order, 0).toInt() == i) {
                jouls->setGridId(i);
                addTile(list, jouls, QZSettings::tile_jouls_enabled, QZSettings::tile_jouls_order);
            }

            if ((all || settings.value(QZSettings::tile_heart_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_heart_order, 0).toInt() == i) {
                heart->setGridId(i);
                addTile(list, heart, QZSettings::tile_heart_enabled, QZSettings::tile_heart_order);
            }

            if ((all || settings.value(QZSettings::tile_hrv_enabled, QZSettings::default_tile_hrv_enabled).toBool()) &&
                settings.value(QZSettings::tile_hrv_order, QZSettings::default_tile_hrv_order).toInt() == i) {
                hrv->setGridId(i);
                addTile(list, hrv, QZSettings::tile_hrv_enabled, QZSettings::tile_hrv_order);
            }
            if ((all || settings.value(QZSettings::tile_black_screen_enabled, QZSettings::default_tile_black_screen_enabled).toBool()) &&
                settings.value(QZSettings::tile_black_screen_order, QZSettings::default_tile_black_screen_order).toInt() == i) {
                blackScreen->setGridId(i);
                addTile(list, blackScreen, QZSettings::tile_black_screen_enabled, QZSettings::tile_black_screen_order);
            }

            if ((all || settings.value(QZSettings::tile_fan_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_fan_order, 0).toInt() == i) {
                fan->setGridId(i);
                addTile(list, fan, QZSettings::tile_fan_enabled, QZSettings::tile_fan_order);
            }

            if ((all || settings.value(QZSettings::tile_datetime_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_datetime_order, 0).toInt() == i) {
                datetime->setGridId(i);
                addTile(list, datetime, QZSettings::tile_datetime_enabled, QZSettings::tile_datetime_order);
            }

            if ((all || settings.value(QZSettings::tile_lapelapsed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_lapelapsed_order, 18).toInt() == i) {
                lapElapsed->setGridId(i);
                addTile(list, lapElapsed, QZSettings::tile_lapelapsed_enabled, QZSettings::tile_lapelapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_kg_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_watt_kg_order, 24).toInt() == i) {
                wattKg->setGridId(i);
                addTile(list, wattKg, QZSettings::tile_watt_kg_enabled, QZSettings::tile_watt_kg_order);
            }

            if ((all || settings.value(QZSettings::tile_remainingtimetrainprogramrow_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_remainingtimetrainprogramrow_order, 27).toInt() == i) {

                remaningTimeTrainingProgramCurrentRow->setGridId(i);
                addTile(list, remaningTimeTrainingProgramCurrentRow, QZSettings::tile_remainingtimetrainprogramrow_enabled, QZSettings::tile_remainingtimetrainprogramrow_order);
            }

            if ((all || settings.value(QZSettings::tile_nextrowstrainprogram_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_nextrowstrainprogram_order, 31).toInt() == i) {

                nextRows->setGridId(i);
                addTile(list, nextRows, QZSettings::tile_nextrowstrainprogram_enabled, QZSettings::tile_nextrowstrainprogram_order);
            }

            if ((all || settings.value(QZSettings::tile_mets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_mets_order, 28).toInt() == i) {

                mets->setGridId(i);
                addTile(list, mets, QZSettings::tile_mets_enabled, QZSettings::tile_mets_order);
            }
            if ((all || settings.value(QZSettings::tile_targetmets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_targetmets_order, 29).toInt() == i) {

                targetMets->setGridId(i);
                addTile(list, targetMets, QZSettings::tile_targetmets_enabled, QZSettings::tile_targetmets_order);
            }

            if ((all || settings.value(QZSettings::tile_target_speed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_speed_order, 28).toInt() == i) {
                target_speed->setGridId(i);
                addTile(list, target_speed, QZSettings::tile_target_speed_enabled, QZSettings::tile_target_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_target_incline_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_incline_order, 29).toInt() == i) {
                target_incline->setGridId(i);
                addTile(list, target_incline, QZSettings::tile_target_incline_enabled, QZSettings::tile_target_incline_order);
            }

            if ((all || settings.value(QZSettings::tile_cadence_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_cadence_order, 30).toInt() == i) {
                cadence->setGridId(i);
                addTile(list, cadence, QZSettings::tile_cadence_enabled, QZSettings::tile_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_pid_hr_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_pid_hr_order, 31).toInt() == i) {
                pidHR->setGridId(i);
                addTile(list, pidHR, QZSettings::tile_pid_hr_enabled, QZSettings::tile_pid_hr_order);
            }

            if ((all || settings.value(QZSettings::tile_instantaneous_stride_length_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_instantaneous_stride_length_order, 32).toInt() == i) {
                instantaneousStrideLengthCM->setGridId(i);
                addTile(list, instantaneousStrideLengthCM, QZSettings::tile_instantaneous_stride_length_enabled, QZSettings::tile_instantaneous_stride_length_order);
            }

            if ((all || settings.value(QZSettings::tile_ground_contact_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_ground_contact_order, 33).toInt() == i) {
                groundContactMS->setGridId(i);
                addTile(list, groundContactMS, QZSettings::tile_ground_contact_enabled, QZSettings::tile_ground_contact_order);
            }

            if ((all || settings.value(QZSettings::tile_vertical_oscillation_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_vertical_oscillation_order, 34).toInt() == i) {
                verticalOscillationMM->setGridId(i);
                addTile(list, verticalOscillationMM, QZSettings::tile_vertical_oscillation_enabled, QZSettings::tile_vertical_oscillation_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_speed_1_enabled, QZSettings::default_tile_preset_speed_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_1_order, QZSettings::default_tile_preset_speed_1_order)
                        .toInt() == i) {
                preset_speed_1->setGridId(i);
                addTile(list, preset_speed_1, QZSettings::tile_preset_speed_1_enabled, QZSettings::tile_preset_speed_1_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_2_enabled, QZSettings::default_tile_preset_speed_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_2_order, QZSettings::default_tile_preset_speed_2_order)
                        .toInt() == i) {
                preset_speed_2->setGridId(i);
                addTile(list, preset_speed_2, QZSettings::tile_preset_speed_2_enabled, QZSettings::tile_preset_speed_2_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_3_enabled, QZSettings::default_tile_preset_speed_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_3_order, QZSettings::default_tile_preset_speed_3_order)
                        .toInt() == i) {
                preset_speed_3->setGridId(i);
                addTile(list, preset_speed_3, QZSettings::tile_preset_speed_3_enabled, QZSettings::tile_preset_speed_3_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_4_enabled, QZSettings::default_tile_preset_speed_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_4_order, QZSettings::default_tile_preset_speed_4_order)
                        .toInt() == i) {
                preset_speed_4->setGridId(i);
                addTile(list, preset_speed_4, QZSettings::tile_preset_speed_4_enabled, QZSettings::tile_preset_speed_4_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_5_enabled, QZSettings::default_tile_preset_speed_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_5_order, QZSettings::default_tile_preset_speed_5_order)
                        .toInt() == i) {
                preset_speed_5->setGridId(i);
                addTile(list, preset_speed_5, QZSettings::tile_preset_speed_5_enabled, QZSettings::tile_preset_speed_5_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_6_enabled, QZSettings::default_tile_preset_speed_6_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_6_order, QZSettings::default_tile_preset_speed_6_order)
                        .toInt() == i) {
                preset_speed_6->setGridId(i);
                addTile(list, preset_speed_6, QZSettings::tile_preset_speed_6_enabled, QZSettings::tile_preset_speed_6_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_7_enabled, QZSettings::default_tile_preset_speed_7_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_7_order, QZSettings::default_tile_preset_speed_7_order)
                        .toInt() == i) {
                preset_speed_7->setGridId(i);
                addTile(list, preset_speed_7, QZSettings::tile_preset_speed_7_enabled, QZSettings::tile_preset_speed_7_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_8_enabled, QZSettings::default_tile_preset_speed_8_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_8_order, QZSettings::default_tile_preset_speed_8_order)
                        .toInt() == i) {
                preset_speed_8->setGridId(i);
                addTile(list, preset_speed_8, QZSettings::tile_preset_speed_8_enabled, QZSettings::tile_preset_speed_8_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_9_enabled, QZSettings::default_tile_preset_speed_9_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_9_order, QZSettings::default_tile_preset_speed_9_order)
                        .toInt() == i) {
                preset_speed_9->setGridId(i);
                addTile(list, preset_speed_9, QZSettings::tile_preset_speed_9_enabled, QZSettings::tile_preset_speed_9_order);
            }
            if ((all || settings.value(QZSettings::tile_preset_speed_10_enabled, QZSettings::default_tile_preset_speed_10_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_speed_10_order, QZSettings::default_tile_preset_speed_10_order)
                        .toInt() == i) {
                preset_speed_10->setGridId(i);
                addTile(list, preset_speed_10, QZSettings::tile_preset_speed_10_enabled, QZSettings::tile_preset_speed_10_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_1_enabled,
                           QZSettings::default_tile_preset_inclination_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_1_order,
                               QZSettings::default_tile_preset_inclination_1_order)
                        .toInt() == i) {
                preset_inclination_1->setGridId(i);
                addTile(list, preset_inclination_1, QZSettings::tile_preset_inclination_1_enabled, QZSettings::tile_preset_inclination_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_2_enabled,
                           QZSettings::default_tile_preset_inclination_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_2_order,
                               QZSettings::default_tile_preset_inclination_2_order)
                        .toInt() == i) {
                preset_inclination_2->setGridId(i);
                addTile(list, preset_inclination_2, QZSettings::tile_preset_inclination_2_enabled, QZSettings::tile_preset_inclination_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_3_enabled,
                           QZSettings::default_tile_preset_inclination_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_3_order,
                               QZSettings::default_tile_preset_inclination_3_order)
                        .toInt() == i) {
                preset_inclination_3->setGridId(i);
                addTile(list, preset_inclination_3, QZSettings::tile_preset_inclination_3_enabled, QZSettings::tile_preset_inclination_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_4_enabled,
                           QZSettings::default_tile_preset_inclination_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_4_order,
                               QZSettings::default_tile_preset_inclination_4_order)
                        .toInt() == i) {
                preset_inclination_4->setGridId(i);
                addTile(list, preset_inclination_4, QZSettings::tile_preset_inclination_4_enabled, QZSettings::tile_preset_inclination_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_5_enabled,
                           QZSettings::default_tile_preset_inclination_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_5_order,
                               QZSettings::default_tile_preset_inclination_5_order)
                        .toInt() == i) {
                preset_inclination_5->setGridId(i);
                addTile(list, preset_inclination_5, QZSettings::tile_preset_inclination_5_enabled, QZSettings::tile_preset_inclination_5_order);
            }

            if ((all || settings.value(QZSettings::tile_target_pace_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_pace_order, 50).toInt() == i) {
                target_pace->setGridId(i);
                addTile(list, target_pace, QZSettings::tile_target_pace_enabled, QZSettings::tile_target_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_step_count_enabled, QZSettings::default_tile_step_count_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_step_count_order, QZSettings::default_tile_step_count_order)
                        .toInt() == i) {

                stepCount->setGridId(i);
                addTile(list, stepCount, QZSettings::tile_step_count_enabled, QZSettings::tile_step_count_order);
            }

            if ((all || settings.value(QZSettings::tile_rss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_rss_order, 53).toInt() == i) {
                rss->setGridId(i);
                addTile(list, rss, QZSettings::tile_rss_enabled, QZSettings::tile_rss_order);
            }

            if ((all || settings.value(QZSettings::tile_target_power_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_power_order, 20).toInt() == i) {
                target_power->setGridId(i);
                addTile(list, target_power, QZSettings::tile_target_power_enabled, QZSettings::tile_target_power_order);
            }

            if ((all || settings.value(QZSettings::tile_target_incline_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_incline_order, 28).toInt() == i) {
                target_incline->setGridId(i);
                addTile(list, target_incline, QZSettings::tile_target_incline_enabled, QZSettings::tile_target_incline_order);
            }

            if ((all || settings.value(QZSettings::tile_target_zone_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_zone_order, 24).toInt() == i) {
                target_zone->setGridId(i);
                addTile(list, target_zone, QZSettings::tile_target_zone_enabled, QZSettings::tile_target_zone_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_1_order, 0).toInt() == i) {
                tile_hr_time_in_zone_1->setGridId(i);
                addTile(list, tile_hr_time_in_zone_1, QZSettings::tile_hr_time_in_zone_1_enabled, QZSettings::tile_hr_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_2_order, 0).toInt() == i) {
                tile_hr_time_in_zone_2->setGridId(i);
                addTile(list, tile_hr_time_in_zone_2, QZSettings::tile_hr_time_in_zone_2_enabled, QZSettings::tile_hr_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_3_order, 0).toInt() == i) {
                tile_hr_time_in_zone_3->setGridId(i);
                addTile(list, tile_hr_time_in_zone_3, QZSettings::tile_hr_time_in_zone_3_enabled, QZSettings::tile_hr_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_4_order, 0).toInt() == i) {
                tile_hr_time_in_zone_4->setGridId(i);
                addTile(list, tile_hr_time_in_zone_4, QZSettings::tile_hr_time_in_zone_4_enabled, QZSettings::tile_hr_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_5_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_5_order, 0).toInt() == i) {
                tile_hr_time_in_zone_5->setGridId(i);
                addTile(list, tile_hr_time_in_zone_5, QZSettings::tile_hr_time_in_zone_5_enabled, QZSettings::tile_hr_time_in_zone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_1_order, 0).toInt() == i) {
                tile_heat_time_in_zone_1->setGridId(i);
                addTile(list, tile_heat_time_in_zone_1, QZSettings::tile_heat_time_in_zone_1_enabled, QZSettings::tile_heat_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_2_order, 0).toInt() == i) {
                tile_heat_time_in_zone_2->setGridId(i);
                addTile(list, tile_heat_time_in_zone_2, QZSettings::tile_heat_time_in_zone_2_enabled, QZSettings::tile_heat_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_3_order, 0).toInt() == i) {
                tile_heat_time_in_zone_3->setGridId(i);
                addTile(list, tile_heat_time_in_zone_3, QZSettings::tile_heat_time_in_zone_3_enabled, QZSettings::tile_heat_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_4_order, 0).toInt() == i) {
                tile_heat_time_in_zone_4->setGridId(i);
                addTile(list, tile_heat_time_in_zone_4, QZSettings::tile_heat_time_in_zone_4_enabled, QZSettings::tile_heat_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_coretemperature_enabled, QZSettings::default_tile_coretemperature_enabled).toBool()) &&
                settings.value(QZSettings::tile_coretemperature_order, QZSettings::default_tile_coretemperature_order).toInt() == i) {
                coreTemperature->setGridId(i);
                addTile(list, coreTemperature, QZSettings::tile_coretemperature_enabled, QZSettings::tile_coretemperature_order);
            }

            if ((all || settings.value(QZSettings::tile_negative_inclination_enabled, QZSettings::default_tile_negative_inclination_enabled).toBool()) &&
                settings.value(QZSettings::tile_negative_inclination_order, QZSettings::default_tile_negative_inclination_order).toInt() == i) {
                negative_inclination->setGridId(i);
                addTile(list, negative_inclination, QZSettings::tile_negative_inclination_enabled, QZSettings::tile_negative_inclination_order);
            }
        }
    } else if (bluetoothManager->device()->deviceType() == BIKE) {
        for (int i = 0; i < 100; i++) {
            if ((all || settings.value(QZSettings::tile_speed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_speed_order, 0).toInt() == i) {

                speed->setGridId(i);
                addTile(list, speed, QZSettings::tile_speed_enabled, QZSettings::tile_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_cadence_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_cadence_order, 0).toInt() == i) {
                cadence->setGridId(i);
                addTile(list, cadence, QZSettings::tile_cadence_enabled, QZSettings::tile_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_elevation_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elevation_order, 0).toInt() == i) {
                elevation->setGridId(i);
                addTile(list, elevation, QZSettings::tile_elevation_enabled, QZSettings::tile_elevation_order);
            }

            if ((all || settings.value(QZSettings::tile_elapsed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elapsed_order, 0).toInt() == i) {
                elapsed->setGridId(i);
                addTile(list, elapsed, QZSettings::tile_elapsed_enabled, QZSettings::tile_elapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_moving_time_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_moving_time_order, 19).toInt() == i) {
                moving_time->setGridId(i);
                addTile(list, moving_time, QZSettings::tile_moving_time_enabled, QZSettings::tile_moving_time_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_offset_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_offset_order, 20).toInt() == i) {
                peloton_offset->setGridId(i);
                addTile(list, peloton_offset, QZSettings::tile_peloton_offset_enabled, QZSettings::tile_peloton_offset_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_remaining_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_remaining_order, 20).toInt() == i) {
                peloton_remaining->setGridId(i);
                addTile(list, peloton_remaining, QZSettings::tile_peloton_remaining_enabled, QZSettings::tile_peloton_remaining_order);
            }

            if ((all || settings.value(QZSettings::tile_calories_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_calories_order, 0).toInt() == i) {
                calories->setGridId(i);
                addTile(list, calories, QZSettings::tile_calories_enabled, QZSettings::tile_calories_order);
            }

            if ((all || settings.value(QZSettings::tile_odometer_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_odometer_order, 0).toInt() == i) {
                odometer->setGridId(i);
                addTile(list, odometer, QZSettings::tile_odometer_enabled, QZSettings::tile_odometer_order);
            }

            if ((all || settings.value(QZSettings::tile_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_resistance_order, 0).toInt() == i) {
                resistance->setGridId(i);
                addTile(list, resistance, QZSettings::tile_resistance_enabled, QZSettings::tile_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_peloton_resistance_order, 0).toInt() == i) {
                peloton_resistance->setGridId(i);
                addTile(list, peloton_resistance, QZSettings::tile_peloton_resistance_enabled, QZSettings::tile_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_watt_order, 0).toInt() == i) {
                watt->setGridId(i);
                addTile(list, watt, QZSettings::tile_watt_enabled, QZSettings::tile_watt_order);
            }

            if ((all || settings.value(QZSettings::tile_weight_loss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_weight_loss_order, 24).toInt() == i) {
                weightLoss->setGridId(i);
                addTile(list, weightLoss, QZSettings::tile_weight_loss_enabled, QZSettings::tile_weight_loss_order);
            }

            if ((all || settings.value(QZSettings::tile_avgwatt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avgwatt_order, 0).toInt() == i) {
                avgWatt->setGridId(i);
                addTile(list, avgWatt, QZSettings::tile_avgwatt_enabled, QZSettings::tile_avgwatt_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_watt_lap_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avg_watt_lap_order, 0).toInt() == i) {
                avgWattLap->setGridId(i);
                addTile(list, avgWattLap, QZSettings::tile_avg_watt_lap_enabled, QZSettings::tile_avg_watt_lap_order);
            }

            if ((all || settings.value(QZSettings::tile_ftp_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_ftp_order, 0).toInt() == i) {
                ftp->setGridId(i);
                addTile(list, ftp, QZSettings::tile_ftp_enabled, QZSettings::tile_ftp_order);
            }

            if ((all || settings.value(QZSettings::tile_jouls_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_jouls_order, 0).toInt() == i) {
                jouls->setGridId(i);
                addTile(list, jouls, QZSettings::tile_jouls_enabled, QZSettings::tile_jouls_order);
            }

            if ((all || settings.value(QZSettings::tile_heart_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_heart_order, 0).toInt() == i) {
                heart->setGridId(i);
                addTile(list, heart, QZSettings::tile_heart_enabled, QZSettings::tile_heart_order);
            }

            if ((all || settings.value(QZSettings::tile_hrv_enabled, QZSettings::default_tile_hrv_enabled).toBool()) &&
                settings.value(QZSettings::tile_hrv_order, QZSettings::default_tile_hrv_order).toInt() == i) {
                hrv->setGridId(i);
                addTile(list, hrv, QZSettings::tile_hrv_enabled, QZSettings::tile_hrv_order);
            }
            if ((all || settings.value(QZSettings::tile_black_screen_enabled, QZSettings::default_tile_black_screen_enabled).toBool()) &&
                settings.value(QZSettings::tile_black_screen_order, QZSettings::default_tile_black_screen_order).toInt() == i) {
                blackScreen->setGridId(i);
                addTile(list, blackScreen, QZSettings::tile_black_screen_enabled, QZSettings::tile_black_screen_order);
            }

            if ((all || settings.value(QZSettings::tile_fan_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_fan_order, 0).toInt() == i) {
                fan->setGridId(i);
                addTile(list, fan, QZSettings::tile_fan_enabled, QZSettings::tile_fan_order);
            }

            if ((all || settings.value(QZSettings::tile_datetime_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_datetime_order, 0).toInt() == i) {
                datetime->setGridId(i);
                addTile(list, datetime, QZSettings::tile_datetime_enabled, QZSettings::tile_datetime_order);
            }

            if ((all || settings.value(QZSettings::tile_target_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_target_resistance_order, 0).toInt() == i) {
                target_resistance->setGridId(i);
                addTile(list, target_resistance, QZSettings::tile_target_resistance_enabled, QZSettings::tile_target_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_target_peloton_resistance_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_peloton_resistance_order, 21).toInt() == i) {
                target_peloton_resistance->setGridId(i);
                addTile(list, target_peloton_resistance, QZSettings::tile_target_peloton_resistance_enabled, QZSettings::tile_target_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_target_cadence_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_cadence_order, 19).toInt() == i) {
                target_cadence->setGridId(i);
                addTile(list, target_cadence, QZSettings::tile_target_cadence_enabled, QZSettings::tile_target_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_target_power_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_power_order, 20).toInt() == i) {
                target_power->setGridId(i);
                addTile(list, target_power, QZSettings::tile_target_power_enabled, QZSettings::tile_target_power_order);
            }

            if ((all || settings.value(QZSettings::tile_target_zone_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_zone_order, 24).toInt() == i) {
                target_zone->setGridId(i);
                addTile(list, target_zone, QZSettings::tile_target_zone_enabled, QZSettings::tile_target_zone_order);
            }

            if ((all || settings.value(QZSettings::tile_lapelapsed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_lapelapsed_order, 18).toInt() == i) {
                lapElapsed->setGridId(i);
                addTile(list, lapElapsed, QZSettings::tile_lapelapsed_enabled, QZSettings::tile_lapelapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_kg_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_watt_kg_order, 24).toInt() == i) {
                wattKg->setGridId(i);
                addTile(list, wattKg, QZSettings::tile_watt_kg_enabled, QZSettings::tile_watt_kg_order);
            }
            if ((all || settings.value(QZSettings::tile_gears_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_gears_order, 25).toInt() == i) {
                gears->setGridId(i);
                addTile(list, gears, QZSettings::tile_gears_enabled, QZSettings::tile_gears_order);
            }

            if ((all || settings.value(QZSettings::tile_remainingtimetrainprogramrow_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_remainingtimetrainprogramrow_order, 27).toInt() == i) {

                remaningTimeTrainingProgramCurrentRow->setGridId(i);
                addTile(list, remaningTimeTrainingProgramCurrentRow, QZSettings::tile_remainingtimetrainprogramrow_enabled, QZSettings::tile_remainingtimetrainprogramrow_order);
            }

            if ((all || settings.value(QZSettings::tile_nextrowstrainprogram_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_nextrowstrainprogram_order, 31).toInt() == i) {

                nextRows->setGridId(i);
                addTile(list, nextRows, QZSettings::tile_nextrowstrainprogram_enabled, QZSettings::tile_nextrowstrainprogram_order);
            }

            if ((all || settings.value(QZSettings::tile_mets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_mets_order, 28).toInt() == i) {
                mets->setGridId(i);
                addTile(list, mets, QZSettings::tile_mets_enabled, QZSettings::tile_mets_order);
            }
            if ((all || settings.value(QZSettings::tile_targetmets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_targetmets_order, 29).toInt() == i) {
                targetMets->setGridId(i);
                addTile(list, targetMets, QZSettings::tile_targetmets_enabled, QZSettings::tile_targetmets_order);
            }
            // the proform studio is the only bike managed with an inclination properties.
            // In order to don't break the tiles layout to all the bikes users, i enable this
            // only if this bike is selected
            // since i'm adding the inclination from zwift in this tile, in order to preserve the
            // layour for legacy users, i'm not showing this one if the peloton cadence sensor setting
            // is enabled (assuming that if someone has it, he doesn't want an inclination tile)
            if (!pelotoncadence) {
                if ((all || settings.value(QZSettings::tile_inclination_enabled, true).toBool()) &&
                    settings.value(QZSettings::tile_inclination_order, 29).toInt() == i) {
                    inclination->setGridId(i);
                    addTile(list, inclination, QZSettings::tile_inclination_enabled, QZSettings::tile_inclination_order);
                }
            }
            if ((all || settings.value(QZSettings::tile_steering_angle_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_steering_angle_order, 30).toInt() == i) {

                steeringAngle->setGridId(i);
                addTile(list, steeringAngle, QZSettings::tile_steering_angle_enabled, QZSettings::tile_steering_angle_order);
            }

            if ((all || settings.value(QZSettings::tile_pid_hr_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_pid_hr_order, 31).toInt() == i) {
                pidHR->setGridId(i);
                addTile(list, pidHR, QZSettings::tile_pid_hr_enabled, QZSettings::tile_pid_hr_order);
            }

            if ((all || settings.value(QZSettings::tile_ext_incline_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_ext_incline_order, 32).toInt() == i) {
                extIncline->setGridId(i);
                addTile(list, extIncline, QZSettings::tile_ext_incline_enabled, QZSettings::tile_ext_incline_order);
            }

            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_1_enabled,
                           QZSettings::default_tile_preset_inclination_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_1_order,
                               QZSettings::default_tile_preset_inclination_1_order)
                        .toInt() == i) {
                preset_inclination_1->setGridId(i);
                addTile(list, preset_inclination_1, QZSettings::tile_preset_inclination_1_enabled, QZSettings::tile_preset_inclination_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_2_enabled,
                           QZSettings::default_tile_preset_inclination_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_2_order,
                               QZSettings::default_tile_preset_inclination_2_order)
                        .toInt() == i) {
                preset_inclination_2->setGridId(i);
                addTile(list, preset_inclination_2, QZSettings::tile_preset_inclination_2_enabled, QZSettings::tile_preset_inclination_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_3_enabled,
                           QZSettings::default_tile_preset_inclination_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_3_order,
                               QZSettings::default_tile_preset_inclination_3_order)
                        .toInt() == i) {
                preset_inclination_3->setGridId(i);
                addTile(list, preset_inclination_3, QZSettings::tile_preset_inclination_3_enabled, QZSettings::tile_preset_inclination_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_4_enabled,
                           QZSettings::default_tile_preset_inclination_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_4_order,
                               QZSettings::default_tile_preset_inclination_4_order)
                        .toInt() == i) {
                preset_inclination_4->setGridId(i);
                addTile(list, preset_inclination_4, QZSettings::tile_preset_inclination_4_enabled, QZSettings::tile_preset_inclination_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_5_enabled,
                           QZSettings::default_tile_preset_inclination_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_5_order,
                               QZSettings::default_tile_preset_inclination_5_order)
                        .toInt() == i) {
                preset_inclination_5->setGridId(i);
                addTile(list, preset_inclination_5, QZSettings::tile_preset_inclination_5_enabled, QZSettings::tile_preset_inclination_5_order);
            }

            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_1_enabled,
                           QZSettings::default_tile_preset_resistance_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_1_order,
                               QZSettings::default_tile_preset_resistance_1_order)
                        .toInt() == i) {
                preset_resistance_1->setGridId(i);
                addTile(list, preset_resistance_1, QZSettings::tile_preset_resistance_1_enabled, QZSettings::tile_preset_resistance_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_2_enabled,
                           QZSettings::default_tile_preset_resistance_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_2_order,
                               QZSettings::default_tile_preset_resistance_2_order)
                        .toInt() == i) {
                preset_resistance_2->setGridId(i);
                addTile(list, preset_resistance_2, QZSettings::tile_preset_resistance_2_enabled, QZSettings::tile_preset_resistance_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_3_enabled,
                           QZSettings::default_tile_preset_resistance_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_3_order,
                               QZSettings::default_tile_preset_resistance_3_order)
                        .toInt() == i) {
                preset_resistance_3->setGridId(i);
                addTile(list, preset_resistance_3, QZSettings::tile_preset_resistance_3_enabled, QZSettings::tile_preset_resistance_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_4_enabled,
                           QZSettings::default_tile_preset_resistance_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_4_order,
                               QZSettings::default_tile_preset_resistance_4_order)
                        .toInt() == i) {
                preset_resistance_4->setGridId(i);
                addTile(list, preset_resistance_4, QZSettings::tile_preset_resistance_4_enabled, QZSettings::tile_preset_resistance_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_5_enabled,
                           QZSettings::default_tile_preset_resistance_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_5_order,
                               QZSettings::default_tile_preset_resistance_5_order)
                        .toInt() == i) {
                preset_resistance_5->setGridId(i);
                addTile(list, preset_resistance_5, QZSettings::tile_preset_resistance_5_enabled, QZSettings::tile_preset_resistance_5_order);
            }
            if ((all || settings.value(QZSettings::tile_erg_mode_enabled, QZSettings::default_tile_erg_mode_enabled).toBool()) &&
                settings.value(QZSettings::tile_erg_mode_order, QZSettings::default_tile_erg_mode_order).toInt() == i) {
                ergMode->setGridId(i);
                addTile(list, ergMode, QZSettings::tile_erg_mode_enabled, QZSettings::tile_erg_mode_order);
            }

            if ((all || settings.value(QZSettings::tile_biggears_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_biggears_order, 54).toInt() == i + (settings.value(QZSettings::tile_biggears_swap, QZSettings::default_tile_biggears_swap).toBool() ? 1 : 0)) {
                biggearsPlus->setGridId(i);
                addTile(list, biggearsPlus, QZSettings::tile_biggears_enabled, QZSettings::tile_biggears_order);
            }

            if ((all || settings.value(QZSettings::tile_biggears_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_biggears_order, 54).toInt() == i + (settings.value(QZSettings::tile_biggears_swap, QZSettings::default_tile_biggears_swap).toBool() ? 0 : 1)) {
                biggearsMinus->setGridId(i);
                addTile(list, biggearsMinus, QZSettings::tile_biggears_enabled, QZSettings::tile_biggears_order);
            }

            // Automatic Virtual Shifting tiles
            if ((all || settings.value(QZSettings::tile_auto_virtual_shifting_cruise_enabled, QZSettings::default_tile_auto_virtual_shifting_cruise_enabled).toBool()) &&
                settings.value(QZSettings::tile_auto_virtual_shifting_cruise_order, QZSettings::default_tile_auto_virtual_shifting_cruise_order).toInt() == i) {
                autoVirtualShiftingCruise->setGridId(i);
                addTile(list, autoVirtualShiftingCruise, QZSettings::tile_auto_virtual_shifting_cruise_enabled, QZSettings::tile_auto_virtual_shifting_cruise_order);
            }

            if ((all || settings.value(QZSettings::tile_auto_virtual_shifting_climb_enabled, QZSettings::default_tile_auto_virtual_shifting_climb_enabled).toBool()) &&
                settings.value(QZSettings::tile_auto_virtual_shifting_climb_order, QZSettings::default_tile_auto_virtual_shifting_climb_order).toInt() == i) {
                autoVirtualShiftingClimb->setGridId(i);
                addTile(list, autoVirtualShiftingClimb, QZSettings::tile_auto_virtual_shifting_climb_enabled, QZSettings::tile_auto_virtual_shifting_climb_order);
            }

            if ((all || settings.value(QZSettings::tile_auto_virtual_shifting_sprint_enabled, QZSettings::default_tile_auto_virtual_shifting_sprint_enabled).toBool()) &&
                settings.value(QZSettings::tile_auto_virtual_shifting_sprint_order, QZSettings::default_tile_auto_virtual_shifting_sprint_order).toInt() == i) {
                autoVirtualShiftingSprint->setGridId(i);
                addTile(list, autoVirtualShiftingSprint, QZSettings::tile_auto_virtual_shifting_sprint_enabled, QZSettings::tile_auto_virtual_shifting_sprint_order);
            }

            if ((all || settings.value(QZSettings::tile_power_avg_enabled, QZSettings::default_tile_power_avg_enabled).toBool()) &&
                settings.value(QZSettings::tile_power_avg_order, QZSettings::default_tile_power_avg_order).toInt() == i) {
                powerAvg->setGridId(i);
                addTile(list, powerAvg, QZSettings::tile_power_avg_enabled, QZSettings::tile_power_avg_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_1_enabled, QZSettings::default_tile_preset_powerzone_1_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_1_order, QZSettings::default_tile_preset_powerzone_1_order).toInt() == i) {
                preset_powerzone_1->setGridId(i);
                addTile(list, preset_powerzone_1, QZSettings::tile_preset_powerzone_1_enabled, QZSettings::tile_preset_powerzone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_2_enabled, QZSettings::default_tile_preset_powerzone_2_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_2_order, QZSettings::default_tile_preset_powerzone_2_order).toInt() == i) {
                preset_powerzone_2->setGridId(i);
                addTile(list, preset_powerzone_2, QZSettings::tile_preset_powerzone_2_enabled, QZSettings::tile_preset_powerzone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_3_enabled, QZSettings::default_tile_preset_powerzone_3_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_3_order, QZSettings::default_tile_preset_powerzone_3_order).toInt() == i) {
                preset_powerzone_3->setGridId(i);
                addTile(list, preset_powerzone_3, QZSettings::tile_preset_powerzone_3_enabled, QZSettings::tile_preset_powerzone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_4_enabled, QZSettings::default_tile_preset_powerzone_4_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_4_order, QZSettings::default_tile_preset_powerzone_4_order).toInt() == i) {
                preset_powerzone_4->setGridId(i);
                addTile(list, preset_powerzone_4, QZSettings::tile_preset_powerzone_4_enabled, QZSettings::tile_preset_powerzone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_5_enabled, QZSettings::default_tile_preset_powerzone_5_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_5_order, QZSettings::default_tile_preset_powerzone_5_order).toInt() == i) {
                preset_powerzone_5->setGridId(i);
                addTile(list, preset_powerzone_5, QZSettings::tile_preset_powerzone_5_enabled, QZSettings::tile_preset_powerzone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_6_enabled, QZSettings::default_tile_preset_powerzone_6_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_6_order, QZSettings::default_tile_preset_powerzone_6_order).toInt() == i) {
                preset_powerzone_6->setGridId(i);
                addTile(list, preset_powerzone_6, QZSettings::tile_preset_powerzone_6_enabled, QZSettings::tile_preset_powerzone_6_order);
            }

            if ((all || settings.value(QZSettings::tile_preset_powerzone_7_enabled, QZSettings::default_tile_preset_powerzone_7_enabled).toBool()) &&
                settings.value(QZSettings::tile_preset_powerzone_7_order, QZSettings::default_tile_preset_powerzone_7_order).toInt() == i) {
                preset_powerzone_7->setGridId(i);
                addTile(list, preset_powerzone_7, QZSettings::tile_preset_powerzone_7_enabled, QZSettings::tile_preset_powerzone_7_order);
            }


            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_1_order, 0).toInt() == i) {
                tile_hr_time_in_zone_1->setGridId(i);
                addTile(list, tile_hr_time_in_zone_1, QZSettings::tile_hr_time_in_zone_1_enabled, QZSettings::tile_hr_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_2_order, 0).toInt() == i) {
                tile_hr_time_in_zone_2->setGridId(i);
                addTile(list, tile_hr_time_in_zone_2, QZSettings::tile_hr_time_in_zone_2_enabled, QZSettings::tile_hr_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_3_order, 0).toInt() == i) {
                tile_hr_time_in_zone_3->setGridId(i);
                addTile(list, tile_hr_time_in_zone_3, QZSettings::tile_hr_time_in_zone_3_enabled, QZSettings::tile_hr_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_4_order, 0).toInt() == i) {
                tile_hr_time_in_zone_4->setGridId(i);
                addTile(list, tile_hr_time_in_zone_4, QZSettings::tile_hr_time_in_zone_4_enabled, QZSettings::tile_hr_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_5_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_5_order, 0).toInt() == i) {
                tile_hr_time_in_zone_5->setGridId(i);
                addTile(list, tile_hr_time_in_zone_5, QZSettings::tile_hr_time_in_zone_5_enabled, QZSettings::tile_hr_time_in_zone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_1_order, 0).toInt() == i) {
                tile_heat_time_in_zone_1->setGridId(i);
                addTile(list, tile_heat_time_in_zone_1, QZSettings::tile_heat_time_in_zone_1_enabled, QZSettings::tile_heat_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_2_order, 0).toInt() == i) {
                tile_heat_time_in_zone_2->setGridId(i);
                addTile(list, tile_heat_time_in_zone_2, QZSettings::tile_heat_time_in_zone_2_enabled, QZSettings::tile_heat_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_3_order, 0).toInt() == i) {
                tile_heat_time_in_zone_3->setGridId(i);
                addTile(list, tile_heat_time_in_zone_3, QZSettings::tile_heat_time_in_zone_3_enabled, QZSettings::tile_heat_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_4_order, 0).toInt() == i) {
                tile_heat_time_in_zone_4->setGridId(i);
                addTile(list, tile_heat_time_in_zone_4, QZSettings::tile_heat_time_in_zone_4_enabled, QZSettings::tile_heat_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_coretemperature_enabled, QZSettings::default_tile_coretemperature_enabled).toBool()) &&
                settings.value(QZSettings::tile_coretemperature_order, QZSettings::default_tile_coretemperature_order).toInt() == i) {
                coreTemperature->setGridId(i);
                addTile(list, coreTemperature, QZSettings::tile_coretemperature_enabled, QZSettings::tile_coretemperature_order);
            }
        }
    } else if (bluetoothManager->device()->deviceType() == ROWING) {
        for (int i = 0; i < 100; i++) {
            if ((all || settings.value(QZSettings::tile_speed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_speed_order, 0).toInt() == i) {
                speed->setGridId(i);
                addTile(list, speed, QZSettings::tile_speed_enabled, QZSettings::tile_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_cadence_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_cadence_order, 0).toInt() == i) {
                cadence->setGridId(i);
                cadence->setName(tr("Stroke Rate"));
                addTile(list, cadence, QZSettings::tile_cadence_enabled, QZSettings::tile_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_elevation_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elevation_order, 0).toInt() == i) {
                elevation->setGridId(i);
                addTile(list, elevation, QZSettings::tile_elevation_enabled, QZSettings::tile_elevation_order);
            }

            if ((all || settings.value(QZSettings::tile_elapsed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elapsed_order, 0).toInt() == i) {
                elapsed->setGridId(i);
                addTile(list, elapsed, QZSettings::tile_elapsed_enabled, QZSettings::tile_elapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_moving_time_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_moving_time_order, 19).toInt() == i) {
                moving_time->setGridId(i);
                addTile(list, moving_time, QZSettings::tile_moving_time_enabled, QZSettings::tile_moving_time_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_offset_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_offset_order, 20).toInt() == i) {
                peloton_offset->setGridId(i);
                addTile(list, peloton_offset, QZSettings::tile_peloton_offset_enabled, QZSettings::tile_peloton_offset_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_remaining_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_remaining_order, 20).toInt() == i) {
                peloton_remaining->setGridId(i);
                addTile(list, peloton_remaining, QZSettings::tile_peloton_remaining_enabled, QZSettings::tile_peloton_remaining_order);
            }

            if ((all || settings.value(QZSettings::tile_calories_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_calories_order, 0).toInt() == i) {
                calories->setGridId(i);
                addTile(list, calories, QZSettings::tile_calories_enabled, QZSettings::tile_calories_order);
            }

            if ((all || settings.value(QZSettings::tile_odometer_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_odometer_order, 0).toInt() == i) {
                odometer->setGridId(i);
                odometer->setName(tr("Odometer (m)"));
                addTile(list, odometer, QZSettings::tile_odometer_enabled, QZSettings::tile_odometer_order);
            }

            if ((all || settings.value(QZSettings::tile_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_resistance_order, 0).toInt() == i) {
                resistance->setGridId(i);
                addTile(list, resistance, QZSettings::tile_resistance_enabled, QZSettings::tile_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_peloton_resistance_order, 0).toInt() == i) {
                peloton_resistance->setGridId(i);
                addTile(list, peloton_resistance, QZSettings::tile_peloton_resistance_enabled, QZSettings::tile_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_watt_order, 0).toInt() == i) {
                watt->setGridId(i);
                addTile(list, watt, QZSettings::tile_watt_enabled, QZSettings::tile_watt_order);
            }

            if ((all || settings.value(QZSettings::tile_weight_loss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_weight_loss_order, 24).toInt() == i) {
                weightLoss->setGridId(i);
                addTile(list, weightLoss, QZSettings::tile_weight_loss_enabled, QZSettings::tile_weight_loss_order);
            }

            if ((all || settings.value(QZSettings::tile_avgwatt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avgwatt_order, 0).toInt() == i) {
                avgWatt->setGridId(i);
                addTile(list, avgWatt, QZSettings::tile_avgwatt_enabled, QZSettings::tile_avgwatt_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_watt_lap_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avg_watt_lap_order, 0).toInt() == i) {
                avgWattLap->setGridId(i);
                addTile(list, avgWattLap, QZSettings::tile_avg_watt_lap_enabled, QZSettings::tile_avg_watt_lap_order);
            }

            if ((all || settings.value(QZSettings::tile_ftp_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_ftp_order, 0).toInt() == i) {
                ftp->setGridId(i);
                addTile(list, ftp, QZSettings::tile_ftp_enabled, QZSettings::tile_ftp_order);
            }

            if ((all || settings.value(QZSettings::tile_jouls_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_jouls_order, 0).toInt() == i) {
                jouls->setGridId(i);
                addTile(list, jouls, QZSettings::tile_jouls_enabled, QZSettings::tile_jouls_order);
            }

            if ((all || settings.value(QZSettings::tile_heart_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_heart_order, 0).toInt() == i) {
                heart->setGridId(i);
                addTile(list, heart, QZSettings::tile_heart_enabled, QZSettings::tile_heart_order);
            }

            if ((all || settings.value(QZSettings::tile_hrv_enabled, QZSettings::default_tile_hrv_enabled).toBool()) &&
                settings.value(QZSettings::tile_hrv_order, QZSettings::default_tile_hrv_order).toInt() == i) {
                hrv->setGridId(i);
                addTile(list, hrv, QZSettings::tile_hrv_enabled, QZSettings::tile_hrv_order);
            }
            if ((all || settings.value(QZSettings::tile_black_screen_enabled, QZSettings::default_tile_black_screen_enabled).toBool()) &&
                settings.value(QZSettings::tile_black_screen_order, QZSettings::default_tile_black_screen_order).toInt() == i) {
                blackScreen->setGridId(i);
                addTile(list, blackScreen, QZSettings::tile_black_screen_enabled, QZSettings::tile_black_screen_order);
            }

            if ((all || settings.value(QZSettings::tile_fan_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_fan_order, 0).toInt() == i) {
                fan->setGridId(i);
                addTile(list, fan, QZSettings::tile_fan_enabled, QZSettings::tile_fan_order);
            }

            if ((all || settings.value(QZSettings::tile_datetime_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_datetime_order, 0).toInt() == i) {
                datetime->setGridId(i);
                addTile(list, datetime, QZSettings::tile_datetime_enabled, QZSettings::tile_datetime_order);
            }

            if ((all || settings.value(QZSettings::tile_target_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_target_resistance_order, 0).toInt() == i) {
                target_resistance->setGridId(i);
                addTile(list, target_resistance, QZSettings::tile_target_resistance_enabled, QZSettings::tile_target_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_target_peloton_resistance_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_peloton_resistance_order, 21).toInt() == i) {
                target_peloton_resistance->setGridId(i);
                addTile(list, target_peloton_resistance, QZSettings::tile_target_peloton_resistance_enabled, QZSettings::tile_target_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_target_cadence_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_cadence_order, 19).toInt() == i) {
                target_cadence->setGridId(i);
                addTile(list, target_cadence, QZSettings::tile_target_cadence_enabled, QZSettings::tile_target_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_target_power_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_power_order, 20).toInt() == i) {
                target_power->setGridId(i);
                addTile(list, target_power, QZSettings::tile_target_power_enabled, QZSettings::tile_target_power_order);
            }

            if ((all || settings.value(QZSettings::tile_lapelapsed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_lapelapsed_order, 18).toInt() == i) {
                lapElapsed->setGridId(i);
                addTile(list, lapElapsed, QZSettings::tile_lapelapsed_enabled, QZSettings::tile_lapelapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_strokes_length_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_strokes_length_order, 21).toInt() == i) {
                strokesLength->setGridId(i);
                addTile(list, strokesLength, QZSettings::tile_strokes_length_enabled, QZSettings::tile_strokes_length_order);
            }

            if ((all || settings.value(QZSettings::tile_strokes_count_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_strokes_count_order, 22).toInt() == i) {
                strokesCount->setGridId(i);
                addTile(list, strokesCount, QZSettings::tile_strokes_count_enabled, QZSettings::tile_strokes_count_order);
            }

            if ((all || settings.value(QZSettings::tile_pace_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_pace_order, 0).toInt() == i) {
                pace->setGridId(i);
                pace->setName(tr("Pace (m/500m)"));
                addTile(list, pace, QZSettings::tile_pace_enabled, QZSettings::tile_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_pace_enabled, QZSettings::default_tile_avg_pace_enabled).toBool()) &&
                settings.value(QZSettings::tile_avg_pace_order, QZSettings::default_tile_avg_pace_order).toInt() == i) {
                avg_pace->setGridId(i);
                avg_pace->setName(tr("Avg Pace (m/500m)"));
                addTile(list, avg_pace, QZSettings::tile_avg_pace_enabled, QZSettings::tile_avg_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_kg_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_watt_kg_order, 24).toInt() == i) {
                wattKg->setGridId(i);
                addTile(list, wattKg, QZSettings::tile_watt_kg_enabled, QZSettings::tile_watt_kg_order);
            }

            if ((all || settings.value(QZSettings::tile_remainingtimetrainprogramrow_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_remainingtimetrainprogramrow_order, 27).toInt() == i) {
                remaningTimeTrainingProgramCurrentRow->setGridId(i);
                addTile(list, remaningTimeTrainingProgramCurrentRow, QZSettings::tile_remainingtimetrainprogramrow_enabled, QZSettings::tile_remainingtimetrainprogramrow_order);
            }

            if ((all || settings.value(QZSettings::tile_nextrowstrainprogram_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_nextrowstrainprogram_order, 31).toInt() == i) {

                nextRows->setGridId(i);
                addTile(list, nextRows, QZSettings::tile_nextrowstrainprogram_enabled, QZSettings::tile_nextrowstrainprogram_order);
            }

            if ((all || settings.value(QZSettings::tile_mets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_mets_order, 28).toInt() == i) {
                mets->setGridId(i);
                addTile(list, mets, QZSettings::tile_mets_enabled, QZSettings::tile_mets_order);
            }
            if ((all || settings.value(QZSettings::tile_targetmets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_targetmets_order, 29).toInt() == i) {
                targetMets->setGridId(i);
                addTile(list, targetMets, QZSettings::tile_targetmets_enabled, QZSettings::tile_targetmets_order);
            }

            if ((all || settings.value(QZSettings::tile_pid_hr_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_pid_hr_order, 31).toInt() == i) {
                pidHR->setGridId(i);
                addTile(list, pidHR, QZSettings::tile_pid_hr_enabled, QZSettings::tile_pid_hr_order);
            }

            if ((all || settings.value(QZSettings::tile_target_zone_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_zone_order, 24).toInt() == i) {
                target_zone->setGridId(i);
                addTile(list, target_zone, QZSettings::tile_target_zone_enabled, QZSettings::tile_target_zone_order);
            }

            if ((all || settings.value(QZSettings::tile_pace_last500m_enabled, QZSettings::default_tile_pace_last500m_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_pace_last500m_order, QZSettings::default_tile_pace_last500m_order)
                        .toInt() == i) {

                pace_last500m->setGridId(i);
                addTile(list, pace_last500m, QZSettings::tile_pace_last500m_enabled, QZSettings::tile_pace_last500m_order);
            }

            if ((all || settings.value(QZSettings::tile_target_speed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_speed_order, 28).toInt() == i) {
                target_speed->setGridId(i);
                addTile(list, target_speed, QZSettings::tile_target_speed_enabled, QZSettings::tile_target_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_target_pace_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_pace_order, 50).toInt() == i) {
                target_pace->setGridId(i);
                target_pace->setName(tr("T.Pace(m/500m)"));
                addTile(list, target_pace, QZSettings::tile_target_pace_enabled, QZSettings::tile_target_pace_order);
            }

            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_1_enabled,
                           QZSettings::default_tile_preset_resistance_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_1_order,
                               QZSettings::default_tile_preset_resistance_1_order)
                        .toInt() == i) {
                preset_resistance_1->setGridId(i);
                addTile(list, preset_resistance_1, QZSettings::tile_preset_resistance_1_enabled, QZSettings::tile_preset_resistance_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_2_enabled,
                           QZSettings::default_tile_preset_resistance_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_2_order,
                               QZSettings::default_tile_preset_resistance_2_order)
                        .toInt() == i) {
                preset_resistance_2->setGridId(i);
                addTile(list, preset_resistance_2, QZSettings::tile_preset_resistance_2_enabled, QZSettings::tile_preset_resistance_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_3_enabled,
                           QZSettings::default_tile_preset_resistance_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_3_order,
                               QZSettings::default_tile_preset_resistance_3_order)
                        .toInt() == i) {
                preset_resistance_3->setGridId(i);
                addTile(list, preset_resistance_3, QZSettings::tile_preset_resistance_3_enabled, QZSettings::tile_preset_resistance_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_4_enabled,
                           QZSettings::default_tile_preset_resistance_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_4_order,
                               QZSettings::default_tile_preset_resistance_4_order)
                        .toInt() == i) {
                preset_resistance_4->setGridId(i);
                addTile(list, preset_resistance_4, QZSettings::tile_preset_resistance_4_enabled, QZSettings::tile_preset_resistance_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_5_enabled,
                           QZSettings::default_tile_preset_resistance_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_5_order,
                               QZSettings::default_tile_preset_resistance_5_order)
                        .toInt() == i) {
                preset_resistance_5->setGridId(i);
                addTile(list, preset_resistance_5, QZSettings::tile_preset_resistance_5_enabled, QZSettings::tile_preset_resistance_5_order);
            }
            if ((all || settings.value(QZSettings::tile_gears_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_gears_order, 51).toInt() == i) {
                gears->setGridId(i);
                addTile(list, gears, QZSettings::tile_gears_enabled, QZSettings::tile_gears_order);
            }


            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_1_order, 0).toInt() == i) {
                tile_hr_time_in_zone_1->setGridId(i);
                addTile(list, tile_hr_time_in_zone_1, QZSettings::tile_hr_time_in_zone_1_enabled, QZSettings::tile_hr_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_2_order, 0).toInt() == i) {
                tile_hr_time_in_zone_2->setGridId(i);
                addTile(list, tile_hr_time_in_zone_2, QZSettings::tile_hr_time_in_zone_2_enabled, QZSettings::tile_hr_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_3_order, 0).toInt() == i) {
                tile_hr_time_in_zone_3->setGridId(i);
                addTile(list, tile_hr_time_in_zone_3, QZSettings::tile_hr_time_in_zone_3_enabled, QZSettings::tile_hr_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_4_order, 0).toInt() == i) {
                tile_hr_time_in_zone_4->setGridId(i);
                addTile(list, tile_hr_time_in_zone_4, QZSettings::tile_hr_time_in_zone_4_enabled, QZSettings::tile_hr_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_5_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_5_order, 0).toInt() == i) {
                tile_hr_time_in_zone_5->setGridId(i);
                addTile(list, tile_hr_time_in_zone_5, QZSettings::tile_hr_time_in_zone_5_enabled, QZSettings::tile_hr_time_in_zone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_1_order, 0).toInt() == i) {
                tile_heat_time_in_zone_1->setGridId(i);
                addTile(list, tile_heat_time_in_zone_1, QZSettings::tile_heat_time_in_zone_1_enabled, QZSettings::tile_heat_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_2_order, 0).toInt() == i) {
                tile_heat_time_in_zone_2->setGridId(i);
                addTile(list, tile_heat_time_in_zone_2, QZSettings::tile_heat_time_in_zone_2_enabled, QZSettings::tile_heat_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_3_order, 0).toInt() == i) {
                tile_heat_time_in_zone_3->setGridId(i);
                addTile(list, tile_heat_time_in_zone_3, QZSettings::tile_heat_time_in_zone_3_enabled, QZSettings::tile_heat_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_4_order, 0).toInt() == i) {
                tile_heat_time_in_zone_4->setGridId(i);
                addTile(list, tile_heat_time_in_zone_4, QZSettings::tile_heat_time_in_zone_4_enabled, QZSettings::tile_heat_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_coretemperature_enabled, QZSettings::default_tile_coretemperature_enabled).toBool()) &&
                settings.value(QZSettings::tile_coretemperature_order, QZSettings::default_tile_coretemperature_order).toInt() == i) {
                coreTemperature->setGridId(i);
                addTile(list, coreTemperature, QZSettings::tile_coretemperature_enabled, QZSettings::tile_coretemperature_order);
            }
        }
    } else if (bluetoothManager->device()->deviceType() == JUMPROPE) {
        for (int i = 0; i < 100; i++) {
            if ((all || settings.value(QZSettings::tile_speed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_speed_order, 0).toInt() == i) {
                speed->setGridId(i);
                addTile(list, speed, QZSettings::tile_speed_enabled, QZSettings::tile_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_cadence_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_cadence_order, 0).toInt() == i) {
                cadence->setGridId(i);
                addTile(list, cadence, QZSettings::tile_cadence_enabled, QZSettings::tile_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_elevation_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elevation_order, 0).toInt() == i) {
                elevation->setGridId(i);
                addTile(list, elevation, QZSettings::tile_elevation_enabled, QZSettings::tile_elevation_order);
            }

            if ((all || settings.value(QZSettings::tile_elapsed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elapsed_order, 0).toInt() == i) {
                elapsed->setGridId(i);
                addTile(list, elapsed, QZSettings::tile_elapsed_enabled, QZSettings::tile_elapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_moving_time_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_moving_time_order, 19).toInt() == i) {
                moving_time->setGridId(i);
                addTile(list, moving_time, QZSettings::tile_moving_time_enabled, QZSettings::tile_moving_time_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_offset_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_offset_order, 20).toInt() == i) {
                peloton_offset->setGridId(i);
                addTile(list, peloton_offset, QZSettings::tile_peloton_offset_enabled, QZSettings::tile_peloton_offset_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_remaining_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_remaining_order, 20).toInt() == i) {
                peloton_remaining->setGridId(i);
                addTile(list, peloton_remaining, QZSettings::tile_peloton_remaining_enabled, QZSettings::tile_peloton_remaining_order);
            }

            if ((all || settings.value(QZSettings::tile_inclination_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_inclination_order, 29).toInt() == i) {
                inclination->setGridId(i);
                //: Tile title on a jump rope: jumps in a row without a miss
                inclination->setName(tr("Sequence"));
                addTile(list, inclination, QZSettings::tile_inclination_enabled, QZSettings::tile_inclination_order);
            }

            if ((all || settings.value(QZSettings::tile_calories_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_calories_order, 0).toInt() == i) {
                calories->setGridId(i);
                addTile(list, calories, QZSettings::tile_calories_enabled, QZSettings::tile_calories_order);
            }

            if ((all || settings.value(QZSettings::tile_odometer_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_odometer_order, 0).toInt() == i) {
                odometer->setGridId(i);
                addTile(list, odometer, QZSettings::tile_odometer_enabled, QZSettings::tile_odometer_order);
            }

            if ((all || settings.value(QZSettings::tile_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_resistance_order, 0).toInt() == i) {
                resistance->setGridId(i);
                addTile(list, resistance, QZSettings::tile_resistance_enabled, QZSettings::tile_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_peloton_resistance_order, 0).toInt() == i) {
                peloton_resistance->setGridId(i);
                addTile(list, peloton_resistance, QZSettings::tile_peloton_resistance_enabled, QZSettings::tile_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_watt_order, 0).toInt() == i) {
                watt->setGridId(i);
                addTile(list, watt, QZSettings::tile_watt_enabled, QZSettings::tile_watt_order);
            }

            if ((all || settings.value(QZSettings::tile_weight_loss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_weight_loss_order, 24).toInt() == i) {
                weightLoss->setGridId(i);
                addTile(list, weightLoss, QZSettings::tile_weight_loss_enabled, QZSettings::tile_weight_loss_order);
            }

            if ((all || settings.value(QZSettings::tile_avgwatt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avgwatt_order, 0).toInt() == i) {
                avgWatt->setGridId(i);
                addTile(list, avgWatt, QZSettings::tile_avgwatt_enabled, QZSettings::tile_avgwatt_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_watt_lap_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avg_watt_lap_order, 0).toInt() == i) {
                avgWattLap->setGridId(i);
                addTile(list, avgWattLap, QZSettings::tile_avg_watt_lap_enabled, QZSettings::tile_avg_watt_lap_order);
            }

            if ((all || settings.value(QZSettings::tile_ftp_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_ftp_order, 0).toInt() == i) {
                ftp->setGridId(i);
                addTile(list, ftp, QZSettings::tile_ftp_enabled, QZSettings::tile_ftp_order);
            }

            if ((all || settings.value(QZSettings::tile_jouls_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_jouls_order, 0).toInt() == i) {
                jouls->setGridId(i);
                addTile(list, jouls, QZSettings::tile_jouls_enabled, QZSettings::tile_jouls_order);
            }

            if ((all || settings.value(QZSettings::tile_heart_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_heart_order, 0).toInt() == i) {
                heart->setGridId(i);
                addTile(list, heart, QZSettings::tile_heart_enabled, QZSettings::tile_heart_order);
            }

            if ((all || settings.value(QZSettings::tile_hrv_enabled, QZSettings::default_tile_hrv_enabled).toBool()) &&
                settings.value(QZSettings::tile_hrv_order, QZSettings::default_tile_hrv_order).toInt() == i) {
                hrv->setGridId(i);
                addTile(list, hrv, QZSettings::tile_hrv_enabled, QZSettings::tile_hrv_order);
            }
            if ((all || settings.value(QZSettings::tile_black_screen_enabled, QZSettings::default_tile_black_screen_enabled).toBool()) &&
                settings.value(QZSettings::tile_black_screen_order, QZSettings::default_tile_black_screen_order).toInt() == i) {
                blackScreen->setGridId(i);
                addTile(list, blackScreen, QZSettings::tile_black_screen_enabled, QZSettings::tile_black_screen_order);
            }

            if ((all || settings.value(QZSettings::tile_fan_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_fan_order, 0).toInt() == i) {
                fan->setGridId(i);
                addTile(list, fan, QZSettings::tile_fan_enabled, QZSettings::tile_fan_order);
            }

            if ((all || settings.value(QZSettings::tile_datetime_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_datetime_order, 0).toInt() == i) {
                datetime->setGridId(i);
                addTile(list, datetime, QZSettings::tile_datetime_enabled, QZSettings::tile_datetime_order);
            }

            if ((all || settings.value(QZSettings::tile_target_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_target_resistance_order, 0).toInt() == i) {
                target_resistance->setGridId(i);
                addTile(list, target_resistance, QZSettings::tile_target_resistance_enabled, QZSettings::tile_target_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_target_peloton_resistance_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_peloton_resistance_order, 21).toInt() == i) {
                target_peloton_resistance->setGridId(i);
                addTile(list, target_peloton_resistance, QZSettings::tile_target_peloton_resistance_enabled, QZSettings::tile_target_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_target_cadence_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_cadence_order, 19).toInt() == i) {
                target_cadence->setGridId(i);
                addTile(list, target_cadence, QZSettings::tile_target_cadence_enabled, QZSettings::tile_target_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_target_power_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_power_order, 20).toInt() == i) {
                target_power->setGridId(i);
                addTile(list, target_power, QZSettings::tile_target_power_enabled, QZSettings::tile_target_power_order);
            }

            if ((all || settings.value(QZSettings::tile_lapelapsed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_lapelapsed_order, 18).toInt() == i) {
                lapElapsed->setGridId(i);
                addTile(list, lapElapsed, QZSettings::tile_lapelapsed_enabled, QZSettings::tile_lapelapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_strokes_length_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_strokes_length_order, 21).toInt() == i) {
                strokesLength->setGridId(i);
                addTile(list, strokesLength, QZSettings::tile_strokes_length_enabled, QZSettings::tile_strokes_length_order);
            }

            if ((all || settings.value(QZSettings::tile_strokes_count_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_strokes_count_order, 22).toInt() == i) {
                strokesCount->setGridId(i);
                addTile(list, strokesCount, QZSettings::tile_strokes_count_enabled, QZSettings::tile_strokes_count_order);
            }

            if ((all || settings.value(QZSettings::tile_pace_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_pace_order, 0).toInt() == i) {
                pace->setGridId(i);
                addTile(list, pace, QZSettings::tile_pace_enabled, QZSettings::tile_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_pace_enabled, QZSettings::default_tile_avg_pace_enabled).toBool()) &&
                settings.value(QZSettings::tile_avg_pace_order, QZSettings::default_tile_avg_pace_order).toInt() == i) {
                avg_pace->setGridId(i);
                addTile(list, avg_pace, QZSettings::tile_avg_pace_enabled, QZSettings::tile_avg_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_kg_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_watt_kg_order, 24).toInt() == i) {
                wattKg->setGridId(i);
                addTile(list, wattKg, QZSettings::tile_watt_kg_enabled, QZSettings::tile_watt_kg_order);
            }

            if ((all || settings.value(QZSettings::tile_step_count_enabled, QZSettings::default_tile_step_count_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_step_count_order, QZSettings::default_tile_step_count_order)
                        .toInt() == i) {

                stepCount->setGridId(i);
                stepCount->setName(tr("Jumps Count"));
                addTile(list, stepCount, QZSettings::tile_step_count_enabled, QZSettings::tile_step_count_order);
            }

            if ((all || settings.value(QZSettings::tile_remainingtimetrainprogramrow_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_remainingtimetrainprogramrow_order, 27).toInt() == i) {
                remaningTimeTrainingProgramCurrentRow->setGridId(i);
                addTile(list, remaningTimeTrainingProgramCurrentRow, QZSettings::tile_remainingtimetrainprogramrow_enabled, QZSettings::tile_remainingtimetrainprogramrow_order);
            }

            if ((all || settings.value(QZSettings::tile_nextrowstrainprogram_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_nextrowstrainprogram_order, 31).toInt() == i) {

                nextRows->setGridId(i);
                addTile(list, nextRows, QZSettings::tile_nextrowstrainprogram_enabled, QZSettings::tile_nextrowstrainprogram_order);
            }

            if ((all || settings.value(QZSettings::tile_mets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_mets_order, 28).toInt() == i) {
                mets->setGridId(i);
                addTile(list, mets, QZSettings::tile_mets_enabled, QZSettings::tile_mets_order);
            }
            if ((all || settings.value(QZSettings::tile_targetmets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_targetmets_order, 29).toInt() == i) {
                targetMets->setGridId(i);
                addTile(list, targetMets, QZSettings::tile_targetmets_enabled, QZSettings::tile_targetmets_order);
            }

            if ((all || settings.value(QZSettings::tile_pid_hr_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_pid_hr_order, 31).toInt() == i) {
                pidHR->setGridId(i);
                addTile(list, pidHR, QZSettings::tile_pid_hr_enabled, QZSettings::tile_pid_hr_order);
            }

            if ((all || settings.value(QZSettings::tile_target_zone_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_zone_order, 24).toInt() == i) {
                target_zone->setGridId(i);
                addTile(list, target_zone, QZSettings::tile_target_zone_enabled, QZSettings::tile_target_zone_order);
            }

            if ((all || settings.value(QZSettings::tile_target_speed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_speed_order, 28).toInt() == i) {
                target_speed->setGridId(i);
                addTile(list, target_speed, QZSettings::tile_target_speed_enabled, QZSettings::tile_target_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_target_pace_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_pace_order, 50).toInt() == i) {
                target_pace->setGridId(i);
                addTile(list, target_pace, QZSettings::tile_target_pace_enabled, QZSettings::tile_target_pace_order);
            }

            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_1_enabled,
                           QZSettings::default_tile_preset_resistance_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_1_order,
                               QZSettings::default_tile_preset_resistance_1_order)
                        .toInt() == i) {
                preset_resistance_1->setGridId(i);
                addTile(list, preset_resistance_1, QZSettings::tile_preset_resistance_1_enabled, QZSettings::tile_preset_resistance_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_2_enabled,
                           QZSettings::default_tile_preset_resistance_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_2_order,
                               QZSettings::default_tile_preset_resistance_2_order)
                        .toInt() == i) {
                preset_resistance_2->setGridId(i);
                addTile(list, preset_resistance_2, QZSettings::tile_preset_resistance_2_enabled, QZSettings::tile_preset_resistance_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_3_enabled,
                           QZSettings::default_tile_preset_resistance_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_3_order,
                               QZSettings::default_tile_preset_resistance_3_order)
                        .toInt() == i) {
                preset_resistance_3->setGridId(i);
                addTile(list, preset_resistance_3, QZSettings::tile_preset_resistance_3_enabled, QZSettings::tile_preset_resistance_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_4_enabled,
                           QZSettings::default_tile_preset_resistance_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_4_order,
                               QZSettings::default_tile_preset_resistance_4_order)
                        .toInt() == i) {
                preset_resistance_4->setGridId(i);
                addTile(list, preset_resistance_4, QZSettings::tile_preset_resistance_4_enabled, QZSettings::tile_preset_resistance_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_5_enabled,
                           QZSettings::default_tile_preset_resistance_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_5_order,
                               QZSettings::default_tile_preset_resistance_5_order)
                        .toInt() == i) {
                preset_resistance_5->setGridId(i);
                addTile(list, preset_resistance_5, QZSettings::tile_preset_resistance_5_enabled, QZSettings::tile_preset_resistance_5_order);
            }
            if ((all || settings.value(QZSettings::tile_gears_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_gears_order, 51).toInt() == i) {
                gears->setGridId(i);
                addTile(list, gears, QZSettings::tile_gears_enabled, QZSettings::tile_gears_order);
            }


            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_1_order, 0).toInt() == i) {
                tile_hr_time_in_zone_1->setGridId(i);
                addTile(list, tile_hr_time_in_zone_1, QZSettings::tile_hr_time_in_zone_1_enabled, QZSettings::tile_hr_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_2_order, 0).toInt() == i) {
                tile_hr_time_in_zone_2->setGridId(i);
                addTile(list, tile_hr_time_in_zone_2, QZSettings::tile_hr_time_in_zone_2_enabled, QZSettings::tile_hr_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_3_order, 0).toInt() == i) {
                tile_hr_time_in_zone_3->setGridId(i);
                addTile(list, tile_hr_time_in_zone_3, QZSettings::tile_hr_time_in_zone_3_enabled, QZSettings::tile_hr_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_4_order, 0).toInt() == i) {
                tile_hr_time_in_zone_4->setGridId(i);
                addTile(list, tile_hr_time_in_zone_4, QZSettings::tile_hr_time_in_zone_4_enabled, QZSettings::tile_hr_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_5_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_5_order, 0).toInt() == i) {
                tile_hr_time_in_zone_5->setGridId(i);
                addTile(list, tile_hr_time_in_zone_5, QZSettings::tile_hr_time_in_zone_5_enabled, QZSettings::tile_hr_time_in_zone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_1_order, 0).toInt() == i) {
                tile_heat_time_in_zone_1->setGridId(i);
                addTile(list, tile_heat_time_in_zone_1, QZSettings::tile_heat_time_in_zone_1_enabled, QZSettings::tile_heat_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_2_order, 0).toInt() == i) {
                tile_heat_time_in_zone_2->setGridId(i);
                addTile(list, tile_heat_time_in_zone_2, QZSettings::tile_heat_time_in_zone_2_enabled, QZSettings::tile_heat_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_3_order, 0).toInt() == i) {
                tile_heat_time_in_zone_3->setGridId(i);
                addTile(list, tile_heat_time_in_zone_3, QZSettings::tile_heat_time_in_zone_3_enabled, QZSettings::tile_heat_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_4_order, 0).toInt() == i) {
                tile_heat_time_in_zone_4->setGridId(i);
                addTile(list, tile_heat_time_in_zone_4, QZSettings::tile_heat_time_in_zone_4_enabled, QZSettings::tile_heat_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_coretemperature_enabled, QZSettings::default_tile_coretemperature_enabled).toBool()) &&
                settings.value(QZSettings::tile_coretemperature_order, QZSettings::default_tile_coretemperature_order).toInt() == i) {
                coreTemperature->setGridId(i);
                addTile(list, coreTemperature, QZSettings::tile_coretemperature_enabled, QZSettings::tile_coretemperature_order);
            }
        }
    } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
        for (int i = 0; i < 100; i++) {
            if ((all || settings.value(QZSettings::tile_speed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_speed_order, 0).toInt() == i) {
                speed->setGridId(i);
                addTile(list, speed, QZSettings::tile_speed_enabled, QZSettings::tile_speed_order);
            }

            if ((all || settings.value(QZSettings::tile_cadence_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_cadence_order, 0).toInt() == i) {
                cadence->setGridId(i);
                addTile(list, cadence, QZSettings::tile_cadence_enabled, QZSettings::tile_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_inclination_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_inclination_order, 0).toInt() == i) {
                inclination->setGridId(i);
                addTile(list, inclination, QZSettings::tile_inclination_enabled, QZSettings::tile_inclination_order);
            }

            if ((all || settings.value(QZSettings::tile_elevation_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elevation_order, 0).toInt() == i) {
                elevation->setGridId(i);
                addTile(list, elevation, QZSettings::tile_elevation_enabled, QZSettings::tile_elevation_order);
            }

            if ((all || settings.value(QZSettings::tile_elapsed_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_elapsed_order, 0).toInt() == i) {
                elapsed->setGridId(i);
                addTile(list, elapsed, QZSettings::tile_elapsed_enabled, QZSettings::tile_elapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_moving_time_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_moving_time_order, 19).toInt() == i) {
                moving_time->setGridId(i);
                addTile(list, moving_time, QZSettings::tile_moving_time_enabled, QZSettings::tile_moving_time_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_offset_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_offset_order, 20).toInt() == i) {
                peloton_offset->setGridId(i);
                addTile(list, peloton_offset, QZSettings::tile_peloton_offset_enabled, QZSettings::tile_peloton_offset_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_remaining_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_peloton_remaining_order, 20).toInt() == i) {
                peloton_remaining->setGridId(i);
                addTile(list, peloton_remaining, QZSettings::tile_peloton_remaining_enabled, QZSettings::tile_peloton_remaining_order);
            }

            if ((all || settings.value(QZSettings::tile_calories_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_calories_order, 0).toInt() == i) {
                calories->setGridId(i);
                addTile(list, calories, QZSettings::tile_calories_enabled, QZSettings::tile_calories_order);
            }

            if ((all || settings.value(QZSettings::tile_odometer_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_odometer_order, 0).toInt() == i) {
                odometer->setGridId(i);
                addTile(list, odometer, QZSettings::tile_odometer_enabled, QZSettings::tile_odometer_order);
            }

            if ((all || settings.value(QZSettings::tile_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_resistance_order, 0).toInt() == i) {
                resistance->setGridId(i);
                addTile(list, resistance, QZSettings::tile_resistance_enabled, QZSettings::tile_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_peloton_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_peloton_resistance_order, 0).toInt() == i) {
                peloton_resistance->setGridId(i);
                addTile(list, peloton_resistance, QZSettings::tile_peloton_resistance_enabled, QZSettings::tile_peloton_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_watt_order, 0).toInt() == i) {
                watt->setGridId(i);
                addTile(list, watt, QZSettings::tile_watt_enabled, QZSettings::tile_watt_order);
            }

            if ((all || settings.value(QZSettings::tile_weight_loss_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_weight_loss_order, 24).toInt() == i) {
                weightLoss->setGridId(i);
                addTile(list, weightLoss, QZSettings::tile_weight_loss_enabled, QZSettings::tile_weight_loss_order);
            }

            if ((all || settings.value(QZSettings::tile_avgwatt_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avgwatt_order, 0).toInt() == i) {
                avgWatt->setGridId(i);
                addTile(list, avgWatt, QZSettings::tile_avgwatt_enabled, QZSettings::tile_avgwatt_order);
            }

            if ((all || settings.value(QZSettings::tile_avg_watt_lap_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_avg_watt_lap_order, 0).toInt() == i) {
                avgWattLap->setGridId(i);
                addTile(list, avgWattLap, QZSettings::tile_avg_watt_lap_enabled, QZSettings::tile_avg_watt_lap_order);
            }

            if ((all || settings.value(QZSettings::tile_ftp_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_ftp_order, 0).toInt() == i) {
                ftp->setGridId(i);
                addTile(list, ftp, QZSettings::tile_ftp_enabled, QZSettings::tile_ftp_order);
            }

            if ((all || settings.value(QZSettings::tile_jouls_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_jouls_order, 0).toInt() == i) {
                jouls->setGridId(i);
                addTile(list, jouls, QZSettings::tile_jouls_enabled, QZSettings::tile_jouls_order);
            }

            if ((all || settings.value(QZSettings::tile_heart_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_heart_order, 0).toInt() == i) {
                heart->setGridId(i);
                addTile(list, heart, QZSettings::tile_heart_enabled, QZSettings::tile_heart_order);
            }

            if ((all || settings.value(QZSettings::tile_hrv_enabled, QZSettings::default_tile_hrv_enabled).toBool()) &&
                settings.value(QZSettings::tile_hrv_order, QZSettings::default_tile_hrv_order).toInt() == i) {
                hrv->setGridId(i);
                addTile(list, hrv, QZSettings::tile_hrv_enabled, QZSettings::tile_hrv_order);
            }
            if ((all || settings.value(QZSettings::tile_black_screen_enabled, QZSettings::default_tile_black_screen_enabled).toBool()) &&
                settings.value(QZSettings::tile_black_screen_order, QZSettings::default_tile_black_screen_order).toInt() == i) {
                blackScreen->setGridId(i);
                addTile(list, blackScreen, QZSettings::tile_black_screen_enabled, QZSettings::tile_black_screen_order);
            }

            if ((all || settings.value(QZSettings::tile_fan_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_fan_order, 0).toInt() == i) {
                fan->setGridId(i);
                addTile(list, fan, QZSettings::tile_fan_enabled, QZSettings::tile_fan_order);
            }

            if ((all || settings.value(QZSettings::tile_datetime_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_datetime_order, 0).toInt() == i) {
                datetime->setGridId(i);
                addTile(list, datetime, QZSettings::tile_datetime_enabled, QZSettings::tile_datetime_order);
            }

            if ((all || settings.value(QZSettings::tile_target_resistance_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_target_resistance_order, 0).toInt() == i) {
                target_resistance->setGridId(i);
                addTile(list, target_resistance, QZSettings::tile_target_resistance_enabled, QZSettings::tile_target_resistance_order);
            }

            if ((all || settings.value(QZSettings::tile_lapelapsed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_lapelapsed_order, 18).toInt() == i) {
                lapElapsed->setGridId(i);
                addTile(list, lapElapsed, QZSettings::tile_lapelapsed_enabled, QZSettings::tile_lapelapsed_order);
            }

            if ((all || settings.value(QZSettings::tile_watt_kg_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_watt_kg_order, 24).toInt() == i) {
                wattKg->setGridId(i);
                addTile(list, wattKg, QZSettings::tile_watt_kg_enabled, QZSettings::tile_watt_kg_order);
            }

            if ((all || settings.value(QZSettings::tile_remainingtimetrainprogramrow_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_remainingtimetrainprogramrow_order, 27).toInt() == i) {
                remaningTimeTrainingProgramCurrentRow->setGridId(i);
                addTile(list, remaningTimeTrainingProgramCurrentRow, QZSettings::tile_remainingtimetrainprogramrow_enabled, QZSettings::tile_remainingtimetrainprogramrow_order);
            }

            if ((all || settings.value(QZSettings::tile_nextrowstrainprogram_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_nextrowstrainprogram_order, 31).toInt() == i) {

                nextRows->setGridId(i);
                addTile(list, nextRows, QZSettings::tile_nextrowstrainprogram_enabled, QZSettings::tile_nextrowstrainprogram_order);
            }

            if ((all || settings.value(QZSettings::tile_mets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_mets_order, 28).toInt() == i) {
                mets->setGridId(i);
                addTile(list, mets, QZSettings::tile_mets_enabled, QZSettings::tile_mets_order);
            }
            if ((all || settings.value(QZSettings::tile_targetmets_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_targetmets_order, 29).toInt() == i) {
                targetMets->setGridId(i);
                addTile(list, targetMets, QZSettings::tile_targetmets_enabled, QZSettings::tile_targetmets_order);
            }

            if ((all || settings.value(QZSettings::tile_pid_hr_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_pid_hr_order, 31).toInt() == i) {
                pidHR->setGridId(i);
                addTile(list, pidHR, QZSettings::tile_pid_hr_enabled, QZSettings::tile_pid_hr_order);
            }

            if ((all || settings.value(QZSettings::tile_target_cadence_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_cadence_order, 19).toInt() == i) {
                target_cadence->setGridId(i);
                addTile(list, target_cadence, QZSettings::tile_target_cadence_enabled, QZSettings::tile_target_cadence_order);
            }

            if ((all || settings.value(QZSettings::tile_target_speed_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_speed_order, 28).toInt() == i) {
                target_speed->setGridId(i);
                addTile(list, target_speed, QZSettings::tile_target_speed_enabled, QZSettings::tile_target_speed_order);
            }

            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_1_enabled,
                           QZSettings::default_tile_preset_inclination_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_1_order,
                               QZSettings::default_tile_preset_inclination_1_order)
                        .toInt() == i) {
                preset_inclination_1->setGridId(i);
                addTile(list, preset_inclination_1, QZSettings::tile_preset_inclination_1_enabled, QZSettings::tile_preset_inclination_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_2_enabled,
                           QZSettings::default_tile_preset_inclination_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_2_order,
                               QZSettings::default_tile_preset_inclination_2_order)
                        .toInt() == i) {
                preset_inclination_2->setGridId(i);
                addTile(list, preset_inclination_2, QZSettings::tile_preset_inclination_2_enabled, QZSettings::tile_preset_inclination_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_3_enabled,
                           QZSettings::default_tile_preset_inclination_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_3_order,
                               QZSettings::default_tile_preset_inclination_3_order)
                        .toInt() == i) {
                preset_inclination_3->setGridId(i);
                addTile(list, preset_inclination_3, QZSettings::tile_preset_inclination_3_enabled, QZSettings::tile_preset_inclination_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_4_enabled,
                           QZSettings::default_tile_preset_inclination_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_4_order,
                               QZSettings::default_tile_preset_inclination_4_order)
                        .toInt() == i) {
                preset_inclination_4->setGridId(i);
                addTile(list, preset_inclination_4, QZSettings::tile_preset_inclination_4_enabled, QZSettings::tile_preset_inclination_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_inclination_5_enabled,
                           QZSettings::default_tile_preset_inclination_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_inclination_5_order,
                               QZSettings::default_tile_preset_inclination_5_order)
                        .toInt() == i) {
                preset_inclination_5->setGridId(i);
                addTile(list, preset_inclination_5, QZSettings::tile_preset_inclination_5_enabled, QZSettings::tile_preset_inclination_5_order);
            }

            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_1_enabled,
                           QZSettings::default_tile_preset_resistance_1_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_1_order,
                               QZSettings::default_tile_preset_resistance_1_order)
                        .toInt() == i) {
                preset_resistance_1->setGridId(i);
                addTile(list, preset_resistance_1, QZSettings::tile_preset_resistance_1_enabled, QZSettings::tile_preset_resistance_1_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_2_enabled,
                           QZSettings::default_tile_preset_resistance_2_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_2_order,
                               QZSettings::default_tile_preset_resistance_2_order)
                        .toInt() == i) {
                preset_resistance_2->setGridId(i);
                addTile(list, preset_resistance_2, QZSettings::tile_preset_resistance_2_enabled, QZSettings::tile_preset_resistance_2_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_3_enabled,
                           QZSettings::default_tile_preset_resistance_3_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_3_order,
                               QZSettings::default_tile_preset_resistance_3_order)
                        .toInt() == i) {
                preset_resistance_3->setGridId(i);
                addTile(list, preset_resistance_3, QZSettings::tile_preset_resistance_3_enabled, QZSettings::tile_preset_resistance_3_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_4_enabled,
                           QZSettings::default_tile_preset_resistance_4_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_4_order,
                               QZSettings::default_tile_preset_resistance_4_order)
                        .toInt() == i) {
                preset_resistance_4->setGridId(i);
                addTile(list, preset_resistance_4, QZSettings::tile_preset_resistance_4_enabled, QZSettings::tile_preset_resistance_4_order);
            }
            if ((all || settings
                    .value(QZSettings::tile_preset_resistance_5_enabled,
                           QZSettings::default_tile_preset_resistance_5_enabled)
                    .toBool()) &&
                settings.value(QZSettings::tile_preset_resistance_5_order,
                               QZSettings::default_tile_preset_resistance_5_order)
                        .toInt() == i) {
                preset_resistance_5->setGridId(i);
                addTile(list, preset_resistance_5, QZSettings::tile_preset_resistance_5_enabled, QZSettings::tile_preset_resistance_5_order);
            }
            if ((all || settings.value(QZSettings::tile_gears_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_gears_order, 25).toInt() == i) {
                gears->setGridId(i);
                addTile(list, gears, QZSettings::tile_gears_enabled, QZSettings::tile_gears_order);
            }

            if ((all || settings.value(QZSettings::tile_target_pace_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_target_pace_order, 50).toInt() == i) {
                target_pace->setGridId(i);
                addTile(list, target_pace, QZSettings::tile_target_pace_enabled, QZSettings::tile_target_pace_order);
            }

            if ((all || settings.value(QZSettings::tile_pace_enabled, true).toBool()) &&
                settings.value(QZSettings::tile_pace_order, 51).toInt() == i) {
                pace->setGridId(i);
                addTile(list, pace, QZSettings::tile_pace_enabled, QZSettings::tile_pace_order);
            }


            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_1_order, 0).toInt() == i) {
                tile_hr_time_in_zone_1->setGridId(i);
                addTile(list, tile_hr_time_in_zone_1, QZSettings::tile_hr_time_in_zone_1_enabled, QZSettings::tile_hr_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_2_order, 0).toInt() == i) {
                tile_hr_time_in_zone_2->setGridId(i);
                addTile(list, tile_hr_time_in_zone_2, QZSettings::tile_hr_time_in_zone_2_enabled, QZSettings::tile_hr_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_3_order, 0).toInt() == i) {
                tile_hr_time_in_zone_3->setGridId(i);
                addTile(list, tile_hr_time_in_zone_3, QZSettings::tile_hr_time_in_zone_3_enabled, QZSettings::tile_hr_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_4_order, 0).toInt() == i) {
                tile_hr_time_in_zone_4->setGridId(i);
                addTile(list, tile_hr_time_in_zone_4, QZSettings::tile_hr_time_in_zone_4_enabled, QZSettings::tile_hr_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_hr_time_in_zone_5_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_hr_time_in_zone_5_order, 0).toInt() == i) {
                tile_hr_time_in_zone_5->setGridId(i);
                addTile(list, tile_hr_time_in_zone_5, QZSettings::tile_hr_time_in_zone_5_enabled, QZSettings::tile_hr_time_in_zone_5_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_1_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_1_order, 0).toInt() == i) {
                tile_heat_time_in_zone_1->setGridId(i);
                addTile(list, tile_heat_time_in_zone_1, QZSettings::tile_heat_time_in_zone_1_enabled, QZSettings::tile_heat_time_in_zone_1_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_2_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_2_order, 0).toInt() == i) {
                tile_heat_time_in_zone_2->setGridId(i);
                addTile(list, tile_heat_time_in_zone_2, QZSettings::tile_heat_time_in_zone_2_enabled, QZSettings::tile_heat_time_in_zone_2_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_3_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_3_order, 0).toInt() == i) {
                tile_heat_time_in_zone_3->setGridId(i);
                addTile(list, tile_heat_time_in_zone_3, QZSettings::tile_heat_time_in_zone_3_enabled, QZSettings::tile_heat_time_in_zone_3_order);
            }

            if ((all || settings.value(QZSettings::tile_heat_time_in_zone_4_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_heat_time_in_zone_4_order, 0).toInt() == i) {
                tile_heat_time_in_zone_4->setGridId(i);
                addTile(list, tile_heat_time_in_zone_4, QZSettings::tile_heat_time_in_zone_4_enabled, QZSettings::tile_heat_time_in_zone_4_order);
            }

            if ((all || settings.value(QZSettings::tile_coretemperature_enabled, QZSettings::default_tile_coretemperature_enabled).toBool()) &&
                settings.value(QZSettings::tile_coretemperature_order, QZSettings::default_tile_coretemperature_order).toInt() == i) {
                coreTemperature->setGridId(i);
                addTile(list, coreTemperature, QZSettings::tile_coretemperature_enabled, QZSettings::tile_coretemperature_order);
            }

            if ((all || settings.value(QZSettings::tile_negative_inclination_enabled, QZSettings::default_tile_negative_inclination_enabled).toBool()) &&
                settings.value(QZSettings::tile_negative_inclination_order, QZSettings::default_tile_negative_inclination_order).toInt() == i) {
                negative_inclination->setGridId(i);
                addTile(list, negative_inclination, QZSettings::tile_negative_inclination_enabled, QZSettings::tile_negative_inclination_order);
            }
        }
    }

    return true;
}

void homeform::moveTile(QString name, int newIndex, int oldIndex) {
    QSettings settings;
    // The tile is taken by its place in the grid (appModel is dataList), not by its name: the button
    // tiles (ERG mode, the presets) have no name, and a lookup by name found the first of them,
    // whichever one was dragged. The name only confirms the place.
    DataObject *current = nullptr;
    if (oldIndex >= 0 && oldIndex < dataList.size() &&
        !((DataObject *)dataList.at(oldIndex))->name().compare(name))
        current = (DataObject *)dataList.at(oldIndex);
    if (current) {
        qDebug() << "moveTile" << name << newIndex << oldIndex;

        // Some DataObject m_ids don't match their QZSettings _order key (camelCase vs snake_case).
        // This lambda returns the correct settings key for a given DataObject.
        auto orderKey = [this](const DataObject *d) -> QString {
            // These two tiles share the m_id "pace" with the pace tile, so the m_id can't tell them apart
            if (d == pace_last500m) return QZSettings::tile_pace_last500m_order;
            if (d == target_pace) return QZSettings::tile_target_pace_order;
            static const QHash<QString, QString> overrides = {
                {QStringLiteral("avgWattLap"),          QStringLiteral("tile_avg_watt_lap_order")},
                {QStringLiteral("joul"),                QStringLiteral("tile_jouls_order")},
                {QStringLiteral("steeringangle"),       QStringLiteral("tile_steering_angle_order")},
                {QStringLiteral("stride_length"),       QStringLiteral("tile_instantaneous_stride_length_order")},
                {QStringLiteral("external_inclination"),QStringLiteral("tile_ext_incline_order")},
                {QStringLiteral("target_inclination"),  QStringLiteral("tile_target_incline_order")},
                {QStringLiteral("nextrows"),            QStringLiteral("tile_nextrowstrainprogram_order")},
                {QStringLiteral("powerAvg"),            QStringLiteral("tile_power_avg_order")},
                {QStringLiteral("autoVirtualShiftingCruise"), QStringLiteral("tile_auto_virtual_shifting_cruise_order")},
                {QStringLiteral("autoVirtualShiftingClimb"),  QStringLiteral("tile_auto_virtual_shifting_climb_order")},
                {QStringLiteral("autoVirtualShiftingSprint"), QStringLiteral("tile_auto_virtual_shifting_sprint_order")},
                // both gear tiles use one key: sortTiles() puts them on two places next to each other
                {QStringLiteral("biggearsplus"),        QStringLiteral("tile_biggears_order")},
                {QStringLiteral("biggearsminus"),       QStringLiteral("tile_biggears_order")},
            };
            auto it = overrides.constFind(d->m_id);
            if (it != overrides.constEnd()) return it.value();
            // the time in zone tiles already have the "tile_" prefix in their m_id
            if (d->m_id.startsWith(QStringLiteral("tile_")))
                return d->m_id.toLower() + QStringLiteral("_order");
            return QStringLiteral("tile_") + d->m_id.toLower() + QStringLiteral("_order");
        };

        // The new order of the tiles: the moved tile at newIndex
        QList<DataObject *> order;
        foreach (QObject *d, dataList) {
            if (d != current)
                order.append((DataObject *)d);
        }
        order.insert(qBound(0, newIndex, order.size()), current);

        // The two gear tiles share one key: sortTiles() shows them next to each other, on the
        // places key - 1 and key. Keep the pair together, around the gear tile that was moved
        bool swap = settings.value(QZSettings::tile_biggears_swap, QZSettings::default_tile_biggears_swap).toBool();
        DataObject *firstGear = swap ? biggearsPlus : biggearsMinus;
        DataObject *secondGear = swap ? biggearsMinus : biggearsPlus;
        if (order.contains(firstGear) && order.contains(secondGear)) {
            if (current == firstGear) {
                order.removeOne(secondGear);
                order.insert(order.indexOf(firstGear) + 1, secondGear);
            } else {
                order.removeOne(firstGear);
                order.insert(order.indexOf(secondGear), firstGear);
            }
        }

        // the second gear tile is written after the first one, so the shared key gets its place
        for (int i = 0; i < order.size(); i++) {
            settings.setValue(orderKey(order.at(i)), i);
        }

        // very dirty, but i needed a way to synchronize QML with C++
        QTimer::singleShot(100, this, &homeform::sortTilesTimeout);
    }
}

void homeform::sortTilesTimeout() { sortTiles(); }

void homeform::deviceConnected(QBluetoothDeviceInfo b) {

    qDebug() << "deviceConnected" << bluetoothManager << engine;
    if (bluetoothManager)
        qDebug() << bluetoothManager->device();

    if (bluetoothManager->device() == nullptr)
        return;

    // a console connected as a treadmill that is a bike or an elliptical (iConsole, Matrix). Before the guard
    // below: the driver is created again in the same session (Bluetooth off and on), and a bar about the previous
    // device doesn't stay
    if (!m_consoleTypeHint.isEmpty()) {
        m_consoleTypeHint.clear();
        emit consoleTypeHintChanged();
    }
    if (trxappgateusbtreadmill *trx = qobject_cast<trxappgateusbtreadmill *>(bluetoothManager->device()))
        connect(trx, &trxappgateusbtreadmill::consoleTypeHintFound, this, &homeform::consoleTypeHintFound,
                Qt::UniqueConnection);
    // a Matrix CTM... bike connected as a treadmill (horizontreadmill::sendsOnlyBikeData)
    if (horizontreadmill *horizon = qobject_cast<horizontreadmill *>(bluetoothManager->device()))
        connect(horizon, &horizontreadmill::consoleTypeHintFound, this, &homeform::consoleTypeHintFound,
                Qt::UniqueConnection);

    // if the device reconnects in the same session, the tiles shouldn't be created again
    static bool first = false;
    if (first) {
        return;
    }
    first = true;

    if (b.isValid())
        deviceFound(b.name());

    m_labelHelp = false;
    emit changeLabelHelp(m_labelHelp);

    QSettings settings;

    if (settings.value(QZSettings::pause_on_start, QZSettings::default_pause_on_start).toBool() &&
        bluetoothManager->device()->deviceType() != TREADMILL) {
        Start();
        stopped = true; // when you will press start while you did some kms in pause mode from the beginning, the stats must be resetted
    } else if (settings.value(QZSettings::pause_on_start_treadmill, QZSettings::default_pause_on_start_treadmill)
                   .toBool() &&
               bluetoothManager->device()->deviceType() == TREADMILL) {
        Start_inner(false); // because if you sent the start command to a treadmill it could start the tape
        stopped = true; // when you will press start while you did some kms in pause mode from the beginning, the stats must be resetted
    }

    sortTiles();

    QObject *rootObject = engine->rootObjects().constFirst();
    QObject *home = rootObject->findChild<QObject *>(QStringLiteral("home"));
    QObject::connect(home, SIGNAL(plus_clicked(QString)), this, SLOT(Plus(QString)));
    QObject::connect(home, SIGNAL(minus_clicked(QString)), this, SLOT(Minus(QString)));
    QObject::connect(home, SIGNAL(largeButton_clicked(QString)), this, SLOT(LargeButton(QString)));

    emit workoutNameChanged(workoutName());
    emit instructorNameChanged(instructorName());

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::floating_startup, QZSettings::default_floating_startup).toBool()) {
        floatingOpen();
    }

    startWearHeart(
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString());
#endif

    if (settings.value(QZSettings::gears_restore_value, QZSettings::default_gears_restore_value).toBool() ||
        settings.value(QZSettings::restore_specific_gear, QZSettings::default_restore_specific_gear).toBool()) {
        if (bluetoothManager->device()->deviceType() == BIKE) {
            ((bike *)bluetoothManager->device())
                ->setGears(settings.value(QZSettings::gears_current_value, QZSettings::default_gears_current_value)
                               .toDouble());
        } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
            ((elliptical *)bluetoothManager->device())
                ->setGears(settings.value(QZSettings::gears_current_value, QZSettings::default_gears_current_value)
                               .toDouble());
        } else if (bluetoothManager->device()->deviceType() == ROWING) {
            ((rower *)bluetoothManager->device())
                ->setGears(settings.value(QZSettings::gears_current_value, QZSettings::default_gears_current_value)
                               .toDouble());
        }

    }
}

void homeform::deviceFound(const QString &name) {
    if (name.trimmed().isEmpty()) {
        return;
    }

    lastFoundDevice = name;
    emit bluetoothDevicesChanged(bluetoothDevices());

    if (m_labelHelp == false) {
        return;
    }

    QSettings settings;
    if (!settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
        return;
    }
    m_infoFoundDevice = name;
    emit infoChanged(info());
}

void homeform::LargeButton(const QString &name) {
    QSettings settings;
    qDebug() << QStringLiteral("LargeButton") << name;
    // the black layer does not need a device
    if (name == QStringLiteral("black_screen")) {
        emit blackScreenRequested();
        return;
    }
    if (!bluetoothManager || !bluetoothManager->device())
        return;

    if (name.startsWith(QStringLiteral("preset_powerzone_")) || name.contains(QStringLiteral("target_power")) ||
        name.contains(QStringLiteral("target_zone"))) {
        settings.setValue(QZSettings::zwift_erg, true);
    } else if (name.contains(QStringLiteral("resistance")) || name.contains(QStringLiteral("inclination"))) {
        settings.setValue(QZSettings::zwift_erg, false);
    }

    if (bluetoothManager->device()->deviceType() == BIKE || 
        bluetoothManager->device()->deviceType() == ELLIPTICAL ||
        bluetoothManager->device()->deviceType() == ROWING) {
        if (name.startsWith(QStringLiteral("preset_powerzone_"))) {
            double ftp = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
            int zoneNum = name.right(1).toInt(); // Gets last digit from preset_powerzone_X
            QString zoneSetting = QString("tile_preset_powerzone_%1_value").arg(zoneNum);
            double zoneValue = settings.value(zoneSetting, zoneNum).toDouble();
            double targetWatts = bike::powerZoneValueToWatts(zoneValue, ftp);
            bluetoothManager->device()->changePower(targetWatts);
        } else if (name.contains(QStringLiteral("erg_mode"))) {
            settings.setValue(QZSettings::zwift_erg, !settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool());
        } else if (name.contains(QStringLiteral("preset_resistance_1"))) {
            const resistance_t resistanceValue = settings
                                                     .value(QZSettings::tile_preset_resistance_1_value,
                                                            QZSettings::default_tile_preset_resistance_1_value)
                                                     .toDouble();
            emit manualCscBikeResistanceAdjusted(resistanceValue);
            bluetoothManager->device()->changeResistance(resistanceValue);
        } else if (name.contains(QStringLiteral("preset_resistance_2"))) {
            const resistance_t resistanceValue = settings
                                                     .value(QZSettings::tile_preset_resistance_2_value,
                                                            QZSettings::default_tile_preset_resistance_2_value)
                                                     .toDouble();
            emit manualCscBikeResistanceAdjusted(resistanceValue);
            bluetoothManager->device()->changeResistance(resistanceValue);
        } else if (name.contains(QStringLiteral("preset_resistance_3"))) {
            const resistance_t resistanceValue = settings
                                                     .value(QZSettings::tile_preset_resistance_3_value,
                                                            QZSettings::default_tile_preset_resistance_3_value)
                                                     .toDouble();
            emit manualCscBikeResistanceAdjusted(resistanceValue);
            bluetoothManager->device()->changeResistance(resistanceValue);
        } else if (name.contains(QStringLiteral("preset_resistance_4"))) {
            const resistance_t resistanceValue = settings
                                                     .value(QZSettings::tile_preset_resistance_4_value,
                                                            QZSettings::default_tile_preset_resistance_4_value)
                                                     .toDouble();
            emit manualCscBikeResistanceAdjusted(resistanceValue);
            bluetoothManager->device()->changeResistance(resistanceValue);
        } else if (name.contains(QStringLiteral("preset_resistance_5"))) {
            const resistance_t resistanceValue = settings
                                                     .value(QZSettings::tile_preset_resistance_5_value,
                                                            QZSettings::default_tile_preset_resistance_5_value)
                                                     .toDouble();
            emit manualCscBikeResistanceAdjusted(resistanceValue);
            bluetoothManager->device()->changeResistance(resistanceValue);
        } else if (name.contains(QStringLiteral("preset_inclination_1"))) {
            ((bike *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_1_value,
                                               QZSettings::default_tile_preset_inclination_1_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_1_value,
                                               QZSettings::default_tile_preset_inclination_1_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_2"))) {
            ((bike *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_2_value,
                                               QZSettings::default_tile_preset_inclination_2_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_2_value,
                                               QZSettings::default_tile_preset_inclination_2_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_3"))) {
            ((bike *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_3_value,
                                               QZSettings::default_tile_preset_inclination_3_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_3_value,
                                               QZSettings::default_tile_preset_inclination_3_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_4"))) {
            ((bike *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_4_value,
                                               QZSettings::default_tile_preset_inclination_4_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_4_value,
                                               QZSettings::default_tile_preset_inclination_4_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_5"))) {
            ((bike *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_5_value,
                                               QZSettings::default_tile_preset_inclination_5_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_5_value,
                                               QZSettings::default_tile_preset_inclination_5_value)
                                        .toDouble());
        }
    } else if (bluetoothManager->device()->deviceType() == TREADMILL) {
        if (name == QStringLiteral("preset_speed_1")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_1_value, QZSettings::default_tile_preset_speed_1_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_2")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_2_value, QZSettings::default_tile_preset_speed_2_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_3")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_3_value, QZSettings::default_tile_preset_speed_3_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_4")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_4_value, QZSettings::default_tile_preset_speed_4_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_5")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_5_value, QZSettings::default_tile_preset_speed_5_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_6")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_6_value, QZSettings::default_tile_preset_speed_6_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_7")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_7_value, QZSettings::default_tile_preset_speed_7_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_8")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_8_value, QZSettings::default_tile_preset_speed_8_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_9")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_9_value, QZSettings::default_tile_preset_speed_9_value)
                        .toDouble());
        } else if (name == QStringLiteral("preset_speed_10")) {
            ((treadmill *)bluetoothManager->device())
                ->changeSpeed(
                    settings.value(QZSettings::tile_preset_speed_10_value, QZSettings::default_tile_preset_speed_10_value)
                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_1"))) {
            ((treadmill *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_1_value,
                                               QZSettings::default_tile_preset_inclination_1_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_1_value,
                                               QZSettings::default_tile_preset_inclination_1_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_2"))) {
            ((treadmill *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_2_value,
                                               QZSettings::default_tile_preset_inclination_2_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_2_value,
                                               QZSettings::default_tile_preset_inclination_2_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_3"))) {
            ((treadmill *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_3_value,
                                               QZSettings::default_tile_preset_inclination_3_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_3_value,
                                               QZSettings::default_tile_preset_inclination_3_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_4"))) {
            ((treadmill *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_4_value,
                                               QZSettings::default_tile_preset_inclination_4_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_4_value,
                                               QZSettings::default_tile_preset_inclination_4_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_5"))) {
            ((treadmill *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_5_value,
                                               QZSettings::default_tile_preset_inclination_5_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_5_value,
                                               QZSettings::default_tile_preset_inclination_5_value)
                                        .toDouble());
        }
    } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
        if (name.contains(QStringLiteral("preset_resistance_1"))) {
            bluetoothManager->device()->changeResistance(settings
                                                             .value(QZSettings::tile_preset_resistance_1_value,
                                                                    QZSettings::default_tile_preset_resistance_1_value)
                                                             .toDouble());
        } else if (name.contains(QStringLiteral("preset_resistance_2"))) {
            bluetoothManager->device()->changeResistance(settings
                                                             .value(QZSettings::tile_preset_resistance_2_value,
                                                                    QZSettings::default_tile_preset_resistance_2_value)
                                                             .toDouble());
        } else if (name.contains(QStringLiteral("preset_resistance_3"))) {
            bluetoothManager->device()->changeResistance(settings
                                                             .value(QZSettings::tile_preset_resistance_3_value,
                                                                    QZSettings::default_tile_preset_resistance_3_value)
                                                             .toDouble());
        } else if (name.contains(QStringLiteral("preset_resistance_4"))) {
            bluetoothManager->device()->changeResistance(settings
                                                             .value(QZSettings::tile_preset_resistance_4_value,
                                                                    QZSettings::default_tile_preset_resistance_4_value)
                                                             .toDouble());
        } else if (name.contains(QStringLiteral("preset_resistance_5"))) {
            bluetoothManager->device()->changeResistance(settings
                                                             .value(QZSettings::tile_preset_resistance_5_value,
                                                                    QZSettings::default_tile_preset_resistance_5_value)
                                                             .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_1"))) {
            ((elliptical *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_1_value,
                                               QZSettings::default_tile_preset_inclination_1_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_1_value,
                                               QZSettings::default_tile_preset_inclination_1_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_2"))) {
            ((elliptical *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_2_value,
                                               QZSettings::default_tile_preset_inclination_2_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_2_value,
                                               QZSettings::default_tile_preset_inclination_2_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_3"))) {
            ((elliptical *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_3_value,
                                               QZSettings::default_tile_preset_inclination_3_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_3_value,
                                               QZSettings::default_tile_preset_inclination_3_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_4"))) {
            ((elliptical *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_4_value,
                                               QZSettings::default_tile_preset_inclination_4_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_4_value,
                                               QZSettings::default_tile_preset_inclination_4_value)
                                        .toDouble());
        } else if (name.contains(QStringLiteral("preset_inclination_5"))) {
            ((elliptical *)bluetoothManager->device())
                ->changeInclination(settings
                                        .value(QZSettings::tile_preset_inclination_5_value,
                                               QZSettings::default_tile_preset_inclination_5_value)
                                        .toDouble(),
                                    settings
                                        .value(QZSettings::tile_preset_inclination_5_value,
                                               QZSettings::default_tile_preset_inclination_5_value)
                                        .toDouble());
        }
    }

    if(name.contains(QStringLiteral("biggearsplus"))) {
        gearUp();
    } else if(name.contains(QStringLiteral("biggearsminus"))) {
        gearDown();
    } else if(name.contains(QStringLiteral("autoVirtualShiftingCruise"))) {
        // Switch to Cruise profile (0)
        settings.setValue(QZSettings::automatic_virtual_shifting_profile, 0);
    } else if(name.contains(QStringLiteral("autoVirtualShiftingClimb"))) {
        // Switch to Climb profile (1)
        settings.setValue(QZSettings::automatic_virtual_shifting_profile, 1);
    } else if(name.contains(QStringLiteral("autoVirtualShiftingSprint"))) {
        // Switch to Sprint profile (2)
        settings.setValue(QZSettings::automatic_virtual_shifting_profile, 2);
    } else if(name.contains(QStringLiteral("powerAvg"))) {
        // Cycle through power averaging modes: Off -> 3s -> 5s -> Off
        bool power3s = settings.value(QZSettings::power_avg_3s, QZSettings::default_power_avg_3s).toBool();
        bool power5s = settings.value(QZSettings::power_avg_5s, QZSettings::default_power_avg_5s).toBool();

        if (!power3s && !power5s) {
            // Currently Off, switch to 3s
            settings.setValue(QZSettings::power_avg_3s, true);
            settings.setValue(QZSettings::power_avg_5s, false);
        } else if (power3s) {
            // Currently 3s, switch to 5s
            settings.setValue(QZSettings::power_avg_3s, false);
            settings.setValue(QZSettings::power_avg_5s, true);
        } else {
            // Currently 5s, switch to Off
            settings.setValue(QZSettings::power_avg_3s, false);
            settings.setValue(QZSettings::power_avg_5s, false);
        }
    }
}

bool homeform::handleKeyboardShortcut(const QString &sequence) {
    const QString normalizedSequence = sequence.trimmed().toUpper();
    if (normalizedSequence.isEmpty() || m_nativeShortcutCaptureSuspended) {
        return false;
    }

    QSettings settings;
    if (!settings.value(QZSettings::shortcuts_enabled, QZSettings::default_shortcuts_enabled).toBool()) {
        return false;
    }

    const auto matches = [&settings, &normalizedSequence](const QString &settingName,
                                                           const QString &defaultValue) {
        return normalizedSequence.compare(settings.value(settingName, defaultValue).toString().trimmed(),
                                          Qt::CaseInsensitive) == 0;
    };

    if (matches(QZSettings::shortcut_speed_plus, QZSettings::default_shortcut_speed_plus)) {
        Plus(QStringLiteral("speed"));
    } else if (matches(QZSettings::shortcut_speed_minus, QZSettings::default_shortcut_speed_minus)) {
        Minus(QStringLiteral("speed"));
    } else if (matches(QZSettings::shortcut_inclination_plus, QZSettings::default_shortcut_inclination_plus)) {
        Plus(QStringLiteral("inclination"));
    } else if (matches(QZSettings::shortcut_inclination_minus, QZSettings::default_shortcut_inclination_minus)) {
        Minus(QStringLiteral("inclination"));
    } else if (matches(QZSettings::shortcut_resistance_plus, QZSettings::default_shortcut_resistance_plus)) {
        Plus(QStringLiteral("resistance"));
    } else if (matches(QZSettings::shortcut_resistance_minus, QZSettings::default_shortcut_resistance_minus)) {
        Minus(QStringLiteral("resistance"));
    } else if (matches(QZSettings::shortcut_peloton_resistance_plus,
                       QZSettings::default_shortcut_peloton_resistance_plus)) {
        Plus(QStringLiteral("peloton_resistance"));
    } else if (matches(QZSettings::shortcut_peloton_resistance_minus,
                       QZSettings::default_shortcut_peloton_resistance_minus)) {
        Minus(QStringLiteral("peloton_resistance"));
    } else if (matches(QZSettings::shortcut_target_resistance_plus,
                       QZSettings::default_shortcut_target_resistance_plus)) {
        Plus(QStringLiteral("target_resistance"));
    } else if (matches(QZSettings::shortcut_target_resistance_minus,
                       QZSettings::default_shortcut_target_resistance_minus)) {
        Minus(QStringLiteral("target_resistance"));
    } else if (matches(QZSettings::shortcut_target_power_plus, QZSettings::default_shortcut_target_power_plus)) {
        Plus(QStringLiteral("target_power"));
    } else if (matches(QZSettings::shortcut_target_power_minus, QZSettings::default_shortcut_target_power_minus)) {
        Minus(QStringLiteral("target_power"));
    } else if (matches(QZSettings::shortcut_target_zone_plus, QZSettings::default_shortcut_target_zone_plus)) {
        Plus(QStringLiteral("target_zone"));
    } else if (matches(QZSettings::shortcut_target_zone_minus, QZSettings::default_shortcut_target_zone_minus)) {
        Minus(QStringLiteral("target_zone"));
    } else if (matches(QZSettings::shortcut_target_speed_plus, QZSettings::default_shortcut_target_speed_plus)) {
        Plus(QStringLiteral("target_speed"));
    } else if (matches(QZSettings::shortcut_target_speed_minus, QZSettings::default_shortcut_target_speed_minus)) {
        Minus(QStringLiteral("target_speed"));
    } else if (matches(QZSettings::shortcut_target_incline_plus,
                       QZSettings::default_shortcut_target_incline_plus)) {
        Plus(QStringLiteral("target_inclination"));
    } else if (matches(QZSettings::shortcut_target_incline_minus,
                       QZSettings::default_shortcut_target_incline_minus)) {
        Minus(QStringLiteral("target_inclination"));
    } else if (matches(QZSettings::shortcut_fan_plus, QZSettings::default_shortcut_fan_plus)) {
        Plus(QStringLiteral("fan"));
    } else if (matches(QZSettings::shortcut_fan_minus, QZSettings::default_shortcut_fan_minus)) {
        Minus(QStringLiteral("fan"));
    } else if (matches(QZSettings::shortcut_peloton_offset_plus,
                       QZSettings::default_shortcut_peloton_offset_plus)) {
        Plus(QStringLiteral("peloton_offset"));
    } else if (matches(QZSettings::shortcut_peloton_offset_minus,
                       QZSettings::default_shortcut_peloton_offset_minus)) {
        Minus(QStringLiteral("peloton_offset"));
    } else if (matches(QZSettings::shortcut_peloton_remaining_plus,
                       QZSettings::default_shortcut_peloton_remaining_plus)) {
        Plus(QStringLiteral("peloton_remaining"));
    } else if (matches(QZSettings::shortcut_peloton_remaining_minus,
                       QZSettings::default_shortcut_peloton_remaining_minus)) {
        Minus(QStringLiteral("peloton_remaining"));
    } else if (matches(QZSettings::shortcut_remaining_time_plus,
                       QZSettings::default_shortcut_remaining_time_plus)) {
        Plus(QStringLiteral("remainingtimetrainprogramrow"));
    } else if (matches(QZSettings::shortcut_remaining_time_minus,
                       QZSettings::default_shortcut_remaining_time_minus)) {
        Minus(QStringLiteral("remainingtimetrainprogramrow"));
    } else if (matches(QZSettings::shortcut_gears_plus, QZSettings::default_shortcut_gears_plus)) {
        Plus(QStringLiteral("gears"));
    } else if (matches(QZSettings::shortcut_gears_minus, QZSettings::default_shortcut_gears_minus)) {
        Minus(QStringLiteral("gears"));
    } else if (matches(QZSettings::shortcut_pid_hr_plus, QZSettings::default_shortcut_pid_hr_plus)) {
        Plus(QStringLiteral("pid_hr"));
    } else if (matches(QZSettings::shortcut_pid_hr_minus, QZSettings::default_shortcut_pid_hr_minus)) {
        Minus(QStringLiteral("pid_hr"));
    } else if (matches(QZSettings::shortcut_ext_incline_plus, QZSettings::default_shortcut_ext_incline_plus)) {
        Plus(QStringLiteral("external_inclination"));
    } else if (matches(QZSettings::shortcut_ext_incline_minus, QZSettings::default_shortcut_ext_incline_minus)) {
        Minus(QStringLiteral("external_inclination"));
    } else if (matches(QZSettings::shortcut_biggears_plus, QZSettings::default_shortcut_biggears_plus)) {
        LargeButton(QStringLiteral("biggearsplus"));
    } else if (matches(QZSettings::shortcut_biggears_minus, QZSettings::default_shortcut_biggears_minus)) {
        LargeButton(QStringLiteral("biggearsminus"));
    } else if (matches(QZSettings::shortcut_avs_cruise, QZSettings::default_shortcut_avs_cruise)) {
        LargeButton(QStringLiteral("autoVirtualShiftingCruise"));
    } else if (matches(QZSettings::shortcut_avs_climb, QZSettings::default_shortcut_avs_climb)) {
        LargeButton(QStringLiteral("autoVirtualShiftingClimb"));
    } else if (matches(QZSettings::shortcut_avs_sprint, QZSettings::default_shortcut_avs_sprint)) {
        LargeButton(QStringLiteral("autoVirtualShiftingSprint"));
    } else if (matches(QZSettings::shortcut_power_avg, QZSettings::default_shortcut_power_avg)) {
        LargeButton(QStringLiteral("powerAvg"));
    } else if (matches(QZSettings::shortcut_erg_mode, QZSettings::default_shortcut_erg_mode)) {
        LargeButton(QStringLiteral("erg_mode"));
    } else if (matches(QZSettings::shortcut_preset_resistance_1,
                       QZSettings::default_shortcut_preset_resistance_1)) {
        LargeButton(QStringLiteral("preset_resistance_1"));
    } else if (matches(QZSettings::shortcut_preset_resistance_2,
                       QZSettings::default_shortcut_preset_resistance_2)) {
        LargeButton(QStringLiteral("preset_resistance_2"));
    } else if (matches(QZSettings::shortcut_preset_resistance_3,
                       QZSettings::default_shortcut_preset_resistance_3)) {
        LargeButton(QStringLiteral("preset_resistance_3"));
    } else if (matches(QZSettings::shortcut_preset_resistance_4,
                       QZSettings::default_shortcut_preset_resistance_4)) {
        LargeButton(QStringLiteral("preset_resistance_4"));
    } else if (matches(QZSettings::shortcut_preset_resistance_5,
                       QZSettings::default_shortcut_preset_resistance_5)) {
        LargeButton(QStringLiteral("preset_resistance_5"));
    } else if (matches(QZSettings::shortcut_preset_speed_1, QZSettings::default_shortcut_preset_speed_1)) {
        LargeButton(QStringLiteral("preset_speed_1"));
    } else if (matches(QZSettings::shortcut_preset_speed_2, QZSettings::default_shortcut_preset_speed_2)) {
        LargeButton(QStringLiteral("preset_speed_2"));
    } else if (matches(QZSettings::shortcut_preset_speed_3, QZSettings::default_shortcut_preset_speed_3)) {
        LargeButton(QStringLiteral("preset_speed_3"));
    } else if (matches(QZSettings::shortcut_preset_speed_4, QZSettings::default_shortcut_preset_speed_4)) {
        LargeButton(QStringLiteral("preset_speed_4"));
    } else if (matches(QZSettings::shortcut_preset_speed_5, QZSettings::default_shortcut_preset_speed_5)) {
        LargeButton(QStringLiteral("preset_speed_5"));
    } else if (matches(QZSettings::shortcut_preset_speed_6, QZSettings::default_shortcut_preset_speed_6)) {
        LargeButton(QStringLiteral("preset_speed_6"));
    } else if (matches(QZSettings::shortcut_preset_speed_7, QZSettings::default_shortcut_preset_speed_7)) {
        LargeButton(QStringLiteral("preset_speed_7"));
    } else if (matches(QZSettings::shortcut_preset_speed_8, QZSettings::default_shortcut_preset_speed_8)) {
        LargeButton(QStringLiteral("preset_speed_8"));
    } else if (matches(QZSettings::shortcut_preset_speed_9, QZSettings::default_shortcut_preset_speed_9)) {
        LargeButton(QStringLiteral("preset_speed_9"));
    } else if (matches(QZSettings::shortcut_preset_speed_10, QZSettings::default_shortcut_preset_speed_10)) {
        LargeButton(QStringLiteral("preset_speed_10"));
    } else if (matches(QZSettings::shortcut_preset_inclination_1,
                       QZSettings::default_shortcut_preset_inclination_1)) {
        LargeButton(QStringLiteral("preset_inclination_1"));
    } else if (matches(QZSettings::shortcut_preset_inclination_2,
                       QZSettings::default_shortcut_preset_inclination_2)) {
        LargeButton(QStringLiteral("preset_inclination_2"));
    } else if (matches(QZSettings::shortcut_preset_inclination_3,
                       QZSettings::default_shortcut_preset_inclination_3)) {
        LargeButton(QStringLiteral("preset_inclination_3"));
    } else if (matches(QZSettings::shortcut_preset_inclination_4,
                       QZSettings::default_shortcut_preset_inclination_4)) {
        LargeButton(QStringLiteral("preset_inclination_4"));
    } else if (matches(QZSettings::shortcut_preset_inclination_5,
                       QZSettings::default_shortcut_preset_inclination_5)) {
        LargeButton(QStringLiteral("preset_inclination_5"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_1,
                       QZSettings::default_shortcut_preset_powerzone_1)) {
        LargeButton(QStringLiteral("preset_powerzone_1"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_2,
                       QZSettings::default_shortcut_preset_powerzone_2)) {
        LargeButton(QStringLiteral("preset_powerzone_2"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_3,
                       QZSettings::default_shortcut_preset_powerzone_3)) {
        LargeButton(QStringLiteral("preset_powerzone_3"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_4,
                       QZSettings::default_shortcut_preset_powerzone_4)) {
        LargeButton(QStringLiteral("preset_powerzone_4"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_5,
                       QZSettings::default_shortcut_preset_powerzone_5)) {
        LargeButton(QStringLiteral("preset_powerzone_5"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_6,
                       QZSettings::default_shortcut_preset_powerzone_6)) {
        LargeButton(QStringLiteral("preset_powerzone_6"));
    } else if (matches(QZSettings::shortcut_preset_powerzone_7,
                       QZSettings::default_shortcut_preset_powerzone_7)) {
        LargeButton(QStringLiteral("preset_powerzone_7"));
    } else if (matches(QZSettings::shortcut_auto_resistance, QZSettings::default_shortcut_auto_resistance)) {
        toggleAutoResistance();
    } else if (matches(QZSettings::shortcut_lap, QZSettings::default_shortcut_lap)) {
        Lap();
    } else if (matches(QZSettings::shortcut_start_stop, QZSettings::default_shortcut_start_stop)) {
        StartRequested();
    } else if (matches(QZSettings::shortcut_stop, QZSettings::default_shortcut_stop)) {
        StopRequested();
    } else {
        return false;
    }

    return true;
}

 

// T.Zone +/-: the watts the step (bike::targetZoneStepWatts) starts from (bike::targetZoneStartPower), 0 when
// there is nothing to start from. The program row sets the power with the same check as
// trainprogram::adjustPowerOffsetForTrainingProgram. With an app in ERG the last requested power is what QZ keeps
// on the bike: the app sends its target only when it changes, and virtualbike::bikeProvider re-sends the last
// requested power with the same check (virtualbike::resendLastTargetPower), also after Pause/Start or a power
// zone preset. appErgMode is zwift_erg as it was before this press, as an applied T.Zone press sets it to true.
// Whether the tile holds a target: bike::targetZoneTileHoldsTarget, and no running program (bike::trainingProgramRuns,
// the same rule as the T.Power(W) loop in updateTargetPowerOverride).
static int32_t targetZoneBasePower(bike *dev, bool overridePower, trainprogram *program, double ftp,
                                   bool appErgMode) {
    const bool programRuns = program && bike::trainingProgramRuns(program->isStarted(), !program->rows.isEmpty());
    const bool programPower = programRuns && program->currentRow().power != -1;
    virtualbike *virtualBike = dev->VirtualBike();
    const qint64 lastAppFrame = virtualBike ? virtualBike->whenLastFTMSFrameReceived() : 0;
    const bool appActive = lastAppFrame > 0 && QDateTime::currentMSecsSinceEpoch() <= lastAppFrame + 2000;
    const bool appErg = lastAppFrame > 0 && appErgMode;
    const bool ownErg = dev->ergModeSupportedAvailableBySoftware();
    const bool tileHolds = bike::targetZoneTileHoldsTarget(overridePower, ownErg, appActive);
    return bike::targetZoneStartPower(tileHolds, programRuns, programPower, appErg,
                                      dev->lastRequestedPower().value(), dev->wattsMetric().average5s(), ftp);
}

void homeform::Plus(const QString &name) {
    QSettings settings;

    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    qDebug() << QStringLiteral("Plus") << name;
    // what the app was sending before this press, for the T.Zone start below
    const bool appErgMode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();
    // T.Zone sets it below, only when the press is applied
    if (name.contains(QStringLiteral("target_power"))) {
        settings.setValue(QZSettings::zwift_erg, true);
    } else if (name.contains(QStringLiteral("resistance")) || name.contains(QStringLiteral("inclination"))) {
        settings.setValue(QZSettings::zwift_erg, false);
    }
    if (name.contains(QStringLiteral("target_speed")) || name.contains(QStringLiteral("target_pace"))) {
        if (bluetoothManager->device()) {

            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                bool treadmill_difficulty_gain_or_offset =
                    settings
                        .value(QZSettings::treadmill_difficulty_gain_or_offset,
                               QZSettings::default_treadmill_difficulty_gain_or_offset)
                        .toBool();

                if (!treadmill_difficulty_gain_or_offset) {
                    bluetoothManager->device()->setDifficult(bluetoothManager->device()->difficult() + 0.03);
                    if (bluetoothManager->device()->difficult() == 0) {
                        bluetoothManager->device()->setDifficult(0.03);
                    }
                }ß]üá¼­zÊ&ŠÛ^u˜€¡•±¥Ñ•}É¥é•É}…¥¸¤(€€€€€€€€€€€•±¥Ñ•}É¥é•É}…¥¸€ô•±¥Ñ•}É¥é•É}…¥¸€´€À¸Äì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé•±¥Ñ•}É¥é•É}…¥¸°•±¥Ñ•}É¥é•É}…¥¸¤ì(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰¥¹±¥¹…Ñ¥½¸ˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”ÍÑ•À€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}ÍÑ•Á}¥¹±¥¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}ÍÑ•Á}¥¹±¥¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€€€€€¥˜€¡ÍÑ•À€ð€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ¥¹MÑ•Á%¹±¥¹…Ñ¥½¸ ¤¤(€€€€€€€€€€€€€€€€€€€ÍÑ•À€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ¥¹MÑ•Á%¹±¥¹…Ñ¥½¸ ¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Á•ÉŒ€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€´ÍÑ•Àì(€€€€€€€€€€€€€€€…ÕÑ¼€©ÁÉ½™½É´€ô‘å¹…µ¥}…ÍÐñÁÉ½™½ÉµÑÉ•…‘µ¥±°€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€€€€€¥˜€ …ÁÉ½™½É´ñð€…ÁÉ½™½É´´ùÍ•Ñ5…¹Õ…°ÄÀÕÍÑ%¹±¥¹…Ñ¥½¸¡Á•ÉŒ¤¤(€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡Á•ÉŒ°Á•ÉŒ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”ÍÑ•À€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}ÍÑ•Á}¥¹±¥¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}ÍÑ•Á}¥¹±¥¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€€€€€¥˜€¡ÍÑ•À€ð€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ¥¹MÑ•Á%¹±¥¹…Ñ¥½¸ ¤¤(€€€€€€€€€€€€€€€€€€€ÍÑ•À€ô€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ¥¹MÑ•Á%¹±¥¹…Ñ¥½¸ ¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Á•ÉŒ€ô€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€´ÍÑ•Àì(€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡Á•ÉŒ°Á•ÉŒ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”ÍÑ•À€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}ÍÑ•Á}¥¹±¥¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}ÍÑ•Á}¥¹±¥¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€´ù¡…¹•%¹±¥¹…Ñ¥½¸  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€´ÍÑ•À°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€´ÍÑ•À¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á¥‘}¡Èˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€€€€€Õ¥¹Ðá}Ðé½¹”€ô(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤ì(€€€€€€€€€€€¥˜€¡é½¹”€ø€Ä¤ì(€€€€€€€€€€€€€€€é½¹”´´ì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EMÑÉ¥¹œèé¹Õµ‰•È¡é½¹”¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EMÑÉ¥¹1¥Ñ•É…° ‰¥Í…‰±•ˆ¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜¡ÑÉ…¥¹AÉ½É…´¤(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù½Ù•ÉÉ¥‘•i½¹•!I½ÉÕÉÉ•¹ÑI½Ü¡é½¹”¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰•…ÉÌˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…É½Ý¸ ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€´ùÍ•Ñ•…ÉÌ  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…ÉÌ ¤€´(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•…ÉÍ}…¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•…ÉÍ}…¥¸¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€´ùÍ•Ñ•…ÉÌ  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…ÉÌ ¤€´(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•…ÉÍ}…¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•…ÉÍ}…¥¸¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ…É•Ñ}É•Í¥ÍÑ…¹”ˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì((€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-€˜˜ÑÉ…¥¹AÉ½É…´€˜˜(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù…‘©ÕÍÑI•Í¥ÍÑ…¹•=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ µÉ•Í¥ÍÑ…¹•=™™Í•Ñ)½œ¤¤ì(€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹É•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-ñð(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0ñð(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì((€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•Ñ¥™™¥Õ±Ð¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ð ¤€´€À¸ÀÌ¤ì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ð ¤€ôô€À¤ì(€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•Ñ¥™™¥Õ±Ð ´À¸ÀÌ¤ì(€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€´ù¡…¹•I•Í¥ÍÑ…¹”  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€´ù¡…¹•I•Í¥ÍÑ…¹”  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€´ù¡…¹•I•Í¥ÍÑ…¹”  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰É•Í¥ÍÑ…¹”ˆ¤¤ñð¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}É•Í¥ÍÑ…¹”ˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€…ÕÑ¼‘•Ø€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤ì(€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ð€ô‘•Ø´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€‘½Õ‰±”‘¥™˜€ô‘•Ø´ù‘¥™™¥Õ±Ð ¤ì(€€€€€€€€€€€¥˜€¡‘¥™˜€ôô€À¤‘¥™˜€ô€Ä¸Àì€¼¼Í…™•Ñä(€€€€€€€€€€€É•Í¥ÍÑ…¹•}Ðµ…áI•Ì€ô‘•Ø´ùµ…áI•Í¥ÍÑ…¹” ¤ì((€€€€€€€€€€€¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”œ€ô€ ¡‰¥­”€¨¥‘•Ø¤´ù•…ÉÌ ¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Ñ…É•Ð€ôÕÉÉ•¹Ð€´€Äì€¼¼‘•Ù¥”µÍÁ…”Ñ…É•Ð(€€€€€€€€€€€€€€€¥¹ÐÉ…Ü€ôÅI½Õ¹ ¡Ñ…É•Ð€´œ¤€¼‘¥™˜¤ì(€€€€€€€€€€€€€€€¥˜€¡É…Ü€ð€Ä¤É…Ü€ô€Äì(€€€€€€€€€€€€€€€¥˜€¡É…Ü€øµ…áI•Ì¤É…Ü€ôµ…áI•Ìì(€€€€€€€€€€€€€€€¥˜€ …¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}É•Í¥ÍÑ…¹”ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€•µ¥Ðµ…¹Õ…±Í	¥­•I•Í¥ÍÑ…¹•‘©ÕÍÑ•¡É…Ü¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‘•Ø¤´ù¡…¹•I•Í¥ÍÑ…¹”¡É…Ü¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”œ€ô€ ¡É½Ý•È€¨¥‘•Ø¤´ù•…ÉÌ ¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Ñ…É•Ð€ôÕÉÉ•¹Ð€´€Äì€¼¼‘•Ù¥”µÍÁ…”Ñ…É•Ð(€€€€€€€€€€€€€€€¥¹ÐÉ…Ü€ôÅI½Õ¹ ¡Ñ…É•Ð€´œ¤€¼‘¥™˜¤ì(€€€€€€€€€€€€€€€¥˜€¡É…Ü€ð€Ä¤É…Ü€ô€Äì(€€€€€€€€€€€€€€€¥˜€¡É…Ü€øµ…áI•Ì¤É…Ü€ôµ…áI•Ìì(€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‘•Ø¤´ù¡…¹•I•Í¥ÍÑ…¹”¡É…Ü¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”œ€ô€ ¡•±±¥ÁÑ¥…°€¨¥‘•Ø¤´ù•…ÉÌ ¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Ñ…É•Ð€ôÕÉÉ•¹Ð€´€Äì€¼¼‘•Ù¥”µÍÁ…”Ñ…É•Ð(€€€€€€€€€€€€€€€€¼¼•±±¥ÁÑ¥…°èé¡…¹•I•Í¥ÍÑ…¹”‘½•Ì¹½ÐÕÍ”‘¥™™¥Õ±Ð ¤°‰ÕÐ­••À™½ÉµÕ±„½¹Í¥ÍÑ•¹Ð(€€€€€€€€€€€€€€€¥¹ÐÉ…Ü€ôÅI½Õ¹ ¡Ñ…É•Ð€´œ¤€¼‘¥™˜¤ì(€€€€€€€€€€€€€€€¥˜€¡É…Ü€ð€Ä¤É…Ü€ô€Äì(€€€€€€€€€€€€€€€¥˜€¡É…Ü€øµ…áI•Ì¤É…Ü€ôµ…áI•Ìì(€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‘•Ø¤´ù¡…¹•I•Í¥ÍÑ…¹”¡É…Ü¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ…É•Ñ}Á½Ý•Èˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}ÐÕÉÉ•¹ÑA½Ý•È€ôÅI½Õ¹  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}Ð¹•áÑA½Ý•È€ôÕÉÉ•¹ÑA½Ý•È€ø€À€üÅ5…à Ä°ÕÉÉ•¹ÑA½Ý•È€´ÅI½Õ¹¡Á½Ý•É)½œ¤¤€è€Àì(€€€€€€€€€€€€€€€¥˜€¡¹•áÑA½Ý•È€ôôÕÉÉ•¹ÑA½Ý•È¤É•ÑÕÉ¸ì(€€€€€€€€€€€€€€€µ}½Ù•ÉÉ¥‘•A½Ý•È€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡¹•áÑA½Ý•È¤ì(€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù…‘©ÕÍÑA½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ µÁ½Ý•É)½œ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ÕÁ‘…Ñ•Q…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}ÐÕÉÉ•¹ÑA½Ý•È€ôÅI½Õ¹  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}Ð¹•áÑA½Ý•È€ôÕÉÉ•¹ÑA½Ý•È€ø€À€üÅ5…à Ä°ÕÉÉ•¹ÑA½Ý•È€´ÅI½Õ¹¡Á½Ý•É)½œ¤¤€è€Àì(€€€€€€€€€€€€€€€¥˜€¡¹•áÑA½Ý•È€ôôÕÉÉ•¹ÑA½Ý•È¤É•ÑÕÉ¸ì(€€€€€€€€€€€€€€€µ}½Ù•ÉÉ¥‘•A½Ý•È€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡¹•áÑA½Ý•È¤ì(€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù…‘©ÕÍÑA½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ µÁ½Ý•É)½œ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}ÐÕÉÉ•¹ÑA½Ý•È€ôÅI½Õ¹  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}Ð¹•áÑA½Ý•È€ôÕÉÉ•¹ÑA½Ý•È€ø€À€üÅ5…à Ä°ÕÉÉ•¹ÑA½Ý•È€´ÅI½Õ¹¡Á½Ý•É)½œ¤¤€è€Àì(€€€€€€€€€€€€€€€¥˜€¡¹•áÑA½Ý•È€ôôÕÉÉ•¹ÑA½Ý•È¤É•ÑÕÉ¸ì(€€€€€€€€€€€€€€€µ}½Ù•ÉÉ¥‘•A½Ý•È€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡¹•áÑA½Ý•È¤ì(€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù…‘©ÕÍÑA½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ µÁ½Ý•É)½œ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰™…¸ˆ¤¤¤ì((€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰5…¹Õ…°ˆ¤¤¤ì(€€€€€€€€€€€€€€€™…¹=Ù•ÉÉ¥‘”€´ô€ÄÀì(€€€€€€€€€€€ô•±Í”¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•…¹MÁ••¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù™…¹MÁ•• ¤€´€ÄÀ¤ì(€€€€€€€€€€€ô•±Í”(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•…¹MÁ••¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù™…¹MÁ•• ¤€´€Ä¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰É•µ…¥¹¥¹Ñ¥µ•ÑÉ…¥¹ÁÉ½É…µÉ½Üˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù½Q½AÉ•Ù¥½ÕÍI½Ü ¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}½™™Í•Ðˆ¤¤ñð¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}É•µ…¥¹¥¹œˆ¤¤¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù‘•É•…Í•±…ÁÍ•‘Q¥µ” Ä¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡¹…µ”¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ…É•Ñ}é½¹”ˆ¤¤¤ì(€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€‘½Õ‰±”ÕÉÉ•¹ÑÑÀ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÀ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™ÑÀ¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€¥˜€¡ÕÉÉ•¹ÑÑÀ€ø€À€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜€(€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}ÐÕÉÉ•¹ÑQ…É•ÑA½Ý•È€ô(€€€€€€€€€€€€€€€Ñ…É•Ñi½¹•	…Í•A½Ý•È ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤°µ}½Ù•ÉÉ¥‘•A½Ý•È°ÑÉ…¥¹AÉ½É…´°ÕÉÉ•¹ÑÑÀ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€…ÁÁÉ5½‘”¤ì(€€€€€€€€€€€€¼¼€À¸Ä½˜Ñ¡”é½¹”Ñ¡”Ñ¥±”Í¡½ÝÌ°¥¸Ý¡½±”Ý…ÑÑÌì…ÌP¹A½Ý•È¡\¤è¹½Ð‰•±½Ü€Ä\°Í¼Ñ¡”Ñ¥±”±½½À¥¸(€€€€€€€€€€€€¼¼ÕÁ‘…Ñ” ¤€¡Ñ…É•Ð€ø€À¤­••ÁÌÉÕ¹¹¥¹œ(€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}Ð¹•ÝQ…É•ÑA½Ý•È€ô(€€€€€€€€€€€€€€€ÕÉÉ•¹ÑQ…É•ÑA½Ý•È€ø€À€ü‰¥­”èéÑ…É•Ñi½¹•MÑ•Á]…ÑÑÌ¡ÕÉÉ•¹ÑQ…É•ÑA½Ý•È°ÕÉÉ•¹ÑÑÀ°€´Ä¤€è€Àì(€€€€€€€€€€€¥˜€¡¹•ÝQ…É•ÑA½Ý•È€ôôÕÉÉ•¹ÑQ…É•ÑA½Ý•È¤É•ÑÕÉ¸ì(€€€€€€€€€€€€¼¼Ñ¡”ÍÑ•À…ÑÕ…±±äÑ…­•¸°…±Í¼¹•…È€Ä\°Í¼Ñ¡”ÑÉ…¥¹¥¹œÁÉ½É…´½™™Í•Ðµ…Ñ¡•ÌÑ¡”Ñ…É•Ð(€€€€€€€€€€€½¹ÍÐ¥¹ÐÌÉ}ÐÁ½Ý•É•É•µ•¹Ð€ôÕÉÉ•¹ÑQ…É•ÑA½Ý•È€´¹•ÝQ…É•ÑA½Ý•Èì(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèééÝ¥™Ñ}•Éœ°ÑÉÕ”¤ì(€€€€€€€€€€€µ}½Ù•ÉÉ¥‘•A½Ý•È€ôÑÉÕ”ì(€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡¹•ÝQ…É•ÑA½Ý•È¤ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù…‘©ÕÍÑA½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ µÁ½Ý•É•É•µ•¹Ð¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€ÕÁ‘…Ñ•Q…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Q…É•ÐÁ½Ý•È‘•É•…Í•‰äˆ€ððÁ½Ý•É•É•µ•¹Ð€ðð€‰\€ À¸Äé½¹”¤™É½´ˆ€ððÕÉÉ•¹ÑQ…É•ÑA½Ý•È(€€€€€€€€€€€€€€€€€€€€€ðð€‰Ñ¼ˆ€ðð¹•ÝQ…É•ÑA½Ý•Èì(€€€€€€€ô(€€€ô•±Í”ì(€€€€€€€Å•‰Õœ ¤€ðð¹…µ”€ððEMÑÉ¥¹1¥Ñ•É…° ‰¹½Ð¡…¹‘±•ˆ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰5¥¹ÕÌˆ€ðð¹…µ”ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéMÑ…ÉÑÉ½µ	ÕÑÑ½¸ ¤ì(€€€¥˜€ ¡Á…ÕÍ•ñðÍÑ½ÁÁ•¤€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€¥˜€¡…ÕÑ¼€©Á…™•ÉÌ€ôÅ½‰©•Ñ}…ÍÐñÁ…™•ÉÍÑÉ•…‘µ¥±°€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤¤(€€€€€€€€€€€Á…™•ÉÌ´ù…ÉµiàÈÁ5…¹Õ…±MÑ…ÉÐ ¤ì(€€€ô(€€€MÑ…ÉÐ ¤ì)ô()Ù½¥¡½µ•™½É´èéMÑ…ÉÐ ¤ìMÑ…ÉÑ}¥¹¹•È¡ÑÉÕ”¤ìô()Ù½¥¡½µ•™½É´èéÍ•ÑQ…É•ÑA½Ý•ÉI•±•…Í•Y¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì(€€€¥˜€¡µ}Ñ…É•ÑA½Ý•ÉI•±•…Í•Y¥Í¥‰±”€ôôÙ…±Õ”¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€µ}Ñ…É•ÑA½Ý•ÉI•±•…Í•Y¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥ÐÑ…É•ÑA½Ý•ÉI•±•…Í•Y¥Í¥‰±•¡…¹•¡Ù…±Õ”¤ì)ô()‰½½°¡½µ•™½É´èéÕÁ‘…Ñ•Q…É•ÑA½Ý•É=Ù•ÉÉ¥‘”¡‰¥­”€©‘•Ù¥”¤ì(€€€€¼¼Ñ¡”½¹‘¥Ñ¥½¸½˜Ñ¡”P¹A½Ý•È¡\¤±½½À¥¸ÕÁ‘…Ñ” ¤ì…±Í¼…±±•É¥¡Ð…™Ñ•È€¬¼´½¸Ñ¡”Ñ¥±”°Í¼Ñ¡”…ÁÀÌ(€€€€¼¼É•Í¥ÍÑ…¹”¥Ì¡•±™É½´Ñ¡”™¥ÉÍÐÁÉ•ÍÌ…¹¹½Ð½¹±ä™É½´Ñ¡”¹•áÐÕÁ‘…Ñ” ¤Ñ¥¬¸(€€€€¼¼ÁÉ½É…´Ý¥Ñ¡½ÕÐÉ½ÝÌ¥Ì¹¼ÁÉ½É…´€¡‰¥­”èéÑÉ…¥¹¥¹AÉ½É…µIÕ¹Ì¤èMÑ…ÉÐ…™Ñ•ÈA…ÕÍ”½ÈMÑ½Àµ…É­Ì•Ù•¸Ñ¡”(€€€€¼¼•µÁÑä½¹”…ÌÍÑ…ÉÑ•€¡É•ÍÑ…ÉÐ ¤…¹‰¥­•MÑ…ÉÑ•€´ø½¹Q…Á•MÑ…ÉÑ• ¤¤°…¹Ñ¡”±½½ÀÝ½Õ±ÍÑ…ä½™˜Õ¹Ñ¥°Eh¥Ì(€€€€¼¼É•ÍÑ…ÉÑ•¸(€€€½¹ÍÐ‰½½°ÁÉ½É…µIÕ¹¹¥¹œ€ô(€€€€€€€ÑÉ…¥¹AÉ½É…´€˜˜‰¥­”èéÑÉ…¥¹¥¹AÉ½É…µIÕ¹Ì¡ÑÉ…¥¹AÉ½É…´´ù¥ÍMÑ…ÉÑ• ¤°€…ÑÉ…¥¹AÉ½É…´´ùÉ½ÝÌ¹¥ÍµÁÑä ¤¤ì(€€€½¹ÍÐ‰½½°±½½À€ô€…ÁÉ½É…µIÕ¹¹¥¹œ€˜˜€…‘•Ù¥”´ù•É5½‘•MÕÁÁ½ÉÑ•‘Ù…¥±…‰±•	åM½™ÑÝ…É” ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€‘•Ù¥”´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤€ø€À€˜˜µ}½Ù•ÉÉ¥‘•A½Ý•Èì(€€€‘•Ù¥”´ùÍ•ÑQ…É•ÑA½Ý•É=Ù•ÉÉ¥‘•Ñ¥Ù”¡±½½À¤ì(€€€Í•ÑQ…É•ÑA½Ý•ÉI•±•…Í•Y¥Í¥‰±”¡‘•Ù¥”´ùÑ…É•ÑA½Ý•ÉI•±•…Í•Ù…¥±…‰±” ¤¤ì(€€€É•ÑÕÉ¸±½½Àì)ô()Ù½¥¡½µ•™½É´èé±•…ÉQ…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¤ì(€€€µ}½Ù•ÉÉ¥‘•A½Ý•È€ô™…±Í”ì(€€€µ}½Ù•ÉÉ¥‘•A½Ý•É]…É¹•€ô™…±Í”ì(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÍ•ÑQ…É•ÑA½Ý•É=Ù•ÉÉ¥‘•Ñ¥Ù”¡™…±Í”¤ì(€€€ô(€€€Í•ÑQ…É•ÑA½Ý•ÉI•±•…Í•Y¥Í¥‰±”¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èéÉ•±•…Í•Q…É•ÑA½Ý•È ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰I•ÑÕÉ¸Ñ¼…ÁÀÁÉ•ÍÍ•ˆ¤ì(€€€€¼¼Õ¹±¥­”MÑ…ÉÐ½A…ÕÍ”½MÑ½À°Ñ¡”…ÁÀÌ±…ÍÐ½µµ…¹¥Ì…ÁÁ±¥•¹½Ü°¹½Ð…Ð¥ÑÌ¹•áÐ™É…µ”(€€€±•…ÉQ…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¤ì(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÉ•±•…Í•Q…É•ÑA½Ý•ÉQ½ÁÀ ¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÍå¹QÉ•…‘µ¥±±MÑ…Ñ•É½µ•Ù¥”¡‰½½°ÉÕ¹¹¥¹œ¤ì(€€€¥˜€¡ÍÑ½ÁÁ•ñðÉÕ¹¹¥¹œ€ôô€…Á…ÕÍ•¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰Må¹¡É½¹¥é¥¹œÑÉ•…‘µ¥±°ÍÑ…Ñ”™É½´Ñ•±•µ•ÑÉä€´ÉÕ¹¹¥¹œˆ¤€ððÉÕ¹¹¥¹œì(€€€MÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èéMÑ…ÉÑ}¥¹¹•È¡‰½½°Í•¹‘}•Ù•¹Ñ}Ñ½}‘•Ù¥”¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰MÑ…ÉÐÁÉ•ÍÍ•€´Á…ÕÍ•ˆ¤€ððÁ…ÕÍ•€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÍÑ½ÁÁ•ˆ¤€ððÍÑ½ÁÁ•ì((€€€±•…ÉQ…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¤ì((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}•¹…‰±•¤¹Ñ½	½½° ¤¤(€€€€€€€€¼¼èQ•áÐµÑ¼µÍÁ•• èÍÁ½­•¸Ý¡•¸Ñ¡”Ý½É­½ÕÐ¥ÌÍÑ…ÉÑ•½ÈÉ•ÍÕµ•Ý¥Ñ Ñ¡”MÑ…ÉÐ‰ÕÑÑ½¸¸(€€€€€€€ÍÁ•…¬¡ÑÈ ‰MÑ…ÉÐÁÉ•ÍÍ•ˆ¤¤ì((€€€¥˜€ …Á…ÕÍ•€˜˜€…ÍÑ½ÁÁ•¤ì(€€€€€€€Á…ÕÍ•€ôÑÉÕ”ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜Í•¹‘}•Ù•¹Ñ}Ñ½}‘•Ù¥”¤ì(€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍÑ½À¡Á…ÕÍ•¤ì(€€€€€€€ô(€€€€€€€•µ¥ÐÝ½É­½ÕÑÙ•¹ÑMÑ…Ñ•¡…¹•¡‰±Õ•Ñ½½Ñ¡‘•Ù¥”èéAUM¤ì(€€€€€€€€¼¼A…ÕÍ”Y¥‘•¼¥˜ÉÕ¹¹¥¹œ…¹Ù¥Í¥‰±”(€€€€€€€¥˜€ ¡ÑÉ…¥¹AÉ½É…´¤€˜˜€¡Ù¥‘•½Y¥Í¥‰±” ¤€ôôÑÉÕ”¤¤ì(€€€€€€€€€€€E=‰©•Ð€©É½½Ñ=‰©•Ð€ô•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹½¹ÍÑ¥ÉÍÐ ¤ì(€€€€€€€€€€€…ÕÑ¼€©Ù¥‘•½A±…å‰…­!…±˜€ôÉ½½Ñ=‰©•Ð´ù™¥¹‘¡¥±ñE=‰©•Ð€¨ø¡EMÑÉ¥¹1¥Ñ•É…° ‰Ù¥‘•½Á±…å‰…­¡…±˜ˆ¤¤ì(€€€€€€€€€€€…ÕÑ¼Ù¥‘•½A±…å‰…­!…±™A±…å•È€ôÅÙ…É¥…¹Ñ}…ÍÐñE5•‘¥…A±…å•È€¨ø¡Ù¥‘•½A±…å‰…­!…±˜´ùÁÉ½Á•ÉÑä ‰µ•‘¥…=‰©•Ðˆ¤¤ì(€€€€€€€€€€€Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÁ…ÕÍ” ¤ì(€€€€€€€ô(€€€ô•±Í”ì(¥™‘•˜E}=M}%=L(¥™¹‘•˜%=}U9I}EP(€€€€€€€€¼¼-••ÀEh…Ñ¥Ù”¥¸‰…­É½Õ¹½¹±äÝ¡•¸Ñ¡”ÕÍ•È•áÁ±¥¥Ñ±ä•¹…‰±•Ì¥Ð¸(€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥½Í}‰…­É½Õ¹‘}­••Á…±¥Ù”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥½Í}‰…­É½Õ¹‘}­••Á…±¥Ù”¤(€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€¥½Í	…­É½Õ¹‘-••Á±¥Ù”èéÍÑ…ÉÐ ¤ì(€€€€€€€¥˜¡ €˜˜€… ´ù…ÁÁ±•]…Ñ¡ÁÁ%¹ÍÑ…±±• ¤€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€ ´ùÍÑ…ÉÑ]½É­½ÕÐ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤¤ì(•¹‘¥˜(•¹‘¥˜(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜Í•¹‘}•Ù•¹Ñ}Ñ½}‘•Ù¥”¤ì(€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍÑ…ÉÐ ¤ì(€€€€€€€ô((€€€€€€€¥˜€¡Ý…Ñ¡1½¹	É•…¬¡E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¤¤(€€€€€€€€€€€Ý…Ñ¡]½É­½ÕÑMÑ…ÉÑ•€ô™…±Í”ì(€€€€€€€Ý…Ñ¡Ñ¥Ù•Ð€ôE…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤ì(€€€€€€€Í•Ñ]…Ñ¡Ý…­”¡ÑÉÕ”°€…Ý…Ñ¡]½É­½ÕÑMÑ…ÉÑ•¤ì((€€€€€€€¥˜€¡ÍÑ½ÁÁ•¤ì(€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ùÉ•ÍÑ…ÉÐ ¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì((€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ùÍ•¹‘5…ÁMÑ…ÉÐ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù±•…ÉMÑ…ÑÌ ¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€M•ÍÍ¥½¸¹±•…È ¤ì(€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑ!¥ÍÑ½Éå¡…¹• ¤ì(€€€€€€€€€€€¡…ÉÑ%µ…•Í¥±•¹…µ•Ì¹±•…È ¤ì(€€€€€€€€€€€µ…¥±M•¹Ð€ô™…±Í”ì((¥™‘•˜E}=M}%=L(€€€€€€€€€€€€¼¼‘Õ”Ñ¼€ŒàÔÜ(€€€€€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ•±½Ñ½¹}½µÁ…¹¥½¹}Ý½É­½ÕÑ}½È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}½µÁ…¹¥½¹}Á•±½Ñ½¹}Ý½É­½ÕÑ}½È¤(€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù¥¹¹•ÉQ•µÁ±…Ñ•5…¹…•È´ùÍÑ…ÉÐ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(•¹‘¥˜((€€€€€€€€€€€¥˜€ …Á•±½Ñ½¹!…¹‘±•Èñð€¡Á•±½Ñ½¹!…¹‘±•È€˜˜€…Á•±½Ñ½¹!…¹‘±•È´ù¥Í]½É­½ÕÑ%¹AÉ½É•ÍÌ ¤¤¤ì(€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€ôE1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì(€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”€ôE1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì(€€€€€€€€€€€€€€€µ½Ù¥•¥±•9…µ”€ôE1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì(€€€€€€€€€€€€€€€ÍÑÉ…Ù…]½É­½ÕÑ9…µ”€ôE1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì(€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹]½É­½ÕÑQåÁ”€ô%Q}MA=IQ}%9Y1%ì(€€€€€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑ9…µ•¡…¹•¡Ý½É­½ÕÑ9…µ” ¤¤ì(€€€€€€€€€€€€€€€•µ¥Ð¥¹ÍÑÉÕÑ½É9…µ•¡…¹•¡¥¹ÍÑÉÕÑ½É9…µ” ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑÙ•¹ÑMÑ…Ñ•¡…¹•¡‰±Õ•Ñ½½Ñ¡‘•Ù¥”èéMQIQ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€€¼¼¥˜±½…‘¥¹œ„ÑÉ…¥¹¥¹œÁÉ½É…´€¡Áà½Èáµ°¤‘¥É•Ñ±ä™É½´Ñ¡”ÍÑ…ÉÑÕÀ½˜Eh°Ñ¡•É”¥Ì¹¼Ý…äÑ¼ÍÑ…ÉÐ(€€€€€€€€€€€€¼¼Ñ¡”ÁÉ½É…´½Ñ¡•ÉÝ¥Í”(€€€€€€€€€€€¥˜€ …ÑÉ…¥¹AÉ½É…´´ù¥ÍMÑ…ÉÑ• ¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÍÑ…ÉÑ¥¹œÑÉ…¥¹¥¹œÁÉ½É…´™É½´„É•ÍÕµ”ˆ¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ùÉ•ÍÑ…ÉÐ ¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ùÍ•¹‘5…ÁMÑ…ÉÐ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑÙ•¹ÑMÑ…Ñ•¡…¹•¡‰±Õ•Ñ½½Ñ¡‘•Ù¥”èéIMU5¤ì(€€€€€€€€€€€€¼¼I•ÍÕµ”Y¥‘•¼¥˜Ù¥Í¥‰±”(€€€€€€€€€€€¥˜€ ¡ÑÉ…¥¹AÉ½É…´¤€˜˜€¡Ù¥‘•½Y¥Í¥‰±” ¤€ôôÑÉÕ”¤¤ì(€€€€€€€€€€€€€€€E=‰©•Ð€©É½½Ñ=‰©•Ð€ô•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹½¹ÍÑ¥ÉÍÐ ¤ì(€€€€€€€€€€€€€€€…ÕÑ¼€©Ù¥‘•½A±…å‰…­!…±˜€ôÉ½½Ñ=‰©•Ð´ù™¥¹‘¡¥±ñE=‰©•Ð€¨ø¡EMÑÉ¥¹1¥Ñ•É…° ‰Ù¥‘•½Á±…å‰…­¡…±˜ˆ¤¤ì(€€€€€€€€€€€€€€€…ÕÑ¼Ù¥‘•½A±…å‰…­!…±™A±…å•È€ô(€€€€€€€€€€€€€€€€€€€ÅÙ…É¥…¹Ñ}…ÍÐñE5•‘¥…A±…å•È€¨ø¡Ù¥‘•½A±…å‰…­!…±˜´ùÁÉ½Á•ÉÑä ‰µ•‘¥…=‰©•Ðˆ¤¤ì(€€€€€€€€€€€€€€€Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÁ±…ä ¤ì(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€Á…ÕÍ•€ô™…±Í”ì(€€€€€€€ÍÑ½ÁÁ•€ô™…±Í”ì(€€€ô((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì((€€€€€€€•µ¥ÐÍÑ½Á%½¹¡…¹•¡ÍÑ½Á%½¸ ¤¤ì(€€€€€€€•µ¥ÐÍÑ½ÁQ•áÑ¡…¹•¡ÍÑ½ÁQ•áÐ ¤¤ì(€€€€€€€•µ¥ÐÍÑ½Á½±½É¡…¹•¡ÍÑ½Á½±½È ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑ%½¹¡…¹•¡ÍÑ…ÉÑ%½¸ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑQ•áÑ¡…¹•¡ÍÑ…ÉÑQ•áÐ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑ½±½É¡…¹•¡ÍÑ…ÉÑ½±½È ¤¤ì(€€€ô((€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•ÑA…ÕÍ•¡Á…ÕÍ•ðÍÑ½ÁÁ•¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéMÑ…ÉÑÉ½µ•Ù¥” ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰A¡åÍ¥…°ÍÑ…ÉÐ‰ÕÑÑ½¸ÁÉ•ÍÍ•½¸‘•Ù¥”ˆ¤ì(€€€MÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ì€€¼¼™…±Í”€ô‘½¸ÐÍ•¹½µµ…¹‰…¬Ñ¼‘•Ù¥”€¡¥Ð…±É•…‘äÍÑ…ÉÑ•¤)ô()Ù½¥¡½µ•™½É´èéA…ÕÍ•É½µ•Ù¥” ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰A¡åÍ¥…°Á…ÕÍ”‰ÕÑÑ½¸ÁÉ•ÍÍ•½¸‘•Ù¥”ˆ¤ì(€€€MÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ì€€¼¼™…±Í”€ô‘½¸ÐÍ•¹½µµ…¹‰…¬Ñ¼‘•Ù¥”)ô()Ù½¥¡½µ•™½É´èéMÑ½ÁÉ½µ•Ù¥” ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰A¡åÍ¥…°ÍÑ½À‰ÕÑÑ½¸ÁÉ•ÍÍ•½¸‘•Ù¥”€´ÍÑ½ÁÁ¥¹œ…ÁÀˆ¤ì((€€€€¼¼¸¥‘±”½É•Á•…Ñ•ÍÑ…ÑÕÌ¹½Ñ¥™¥…Ñ¥½¸µÕÍÐ¹½Ð½Á•¸…¸•µÁÑäÝ½É­½ÕÐÍÕµµ…Éä¸(€€€€¼¼-••ÀÑ¡”Í…µ”¹¼µÝ½É­½ÕÐÕ…É‘ÌÕÍ•‰äMÑ½À ¤°‰•™½É”•¹Ñ•É¥¹œÑ¡”E50U$™±½Ü¸(€€€…ÕÑ¼€©‘•Ù¥”€ô‰±Õ•Ñ½½Ñ¡5…¹…•È€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€è¹Õ±±ÁÑÈì(€€€¥˜€¡ÍÑ½ÁÁ•ñð€…‘•Ù¥”¤(€€€€€€€É•ÑÕÉ¸ì((€€€¥˜€¡‘•Ù¥”´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10€˜˜‘•Ù¥”´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ôô€À¸À€˜˜(€€€€€€€EQ¥µ” À°€À°€À°€À¤¹Í•ÍQ¼¡‘•Ù¥”´ù•±…ÁÍ•‘Q¥µ” ¤¤€ôô€À¤(€€€€€€€É•ÑÕÉ¸ì((€€€€¼¼!½µ”¹Åµ°èé¥¹¹•É}ÍÑ½À ¤¥¹Ù½­•ÌÑ¡”¹½Éµ…°MÑ½À ¤Í±½Ð°Ñ¡•¸‘¥ÍÁ±…åÌÑ¡”(€€€€¼¼Ý½É­½ÕÐÍÕµµ…Éä€¡½ÈÑ¡”½ÁÑ¥½¹…°IA½™••°‘¥…±½œ¤¸…±±¥¹œMÑ½À ¤…±½¹”(€€€€¼¼Í…Ù•ÌÑ¡”Í•ÍÍ¥½¸‰ÕÐµ¥ÍÍ•ÌÑ¡…ÐU$™±½Ü¸A¡åÍ¥…°MÑ½À¥Ì‘•™¥¹¥Ñ¥Ù”°(€€€€¼¼Í¼Ñ¡•É”¥Ì¹¼¹••™½È…¸…‘‘¥Ñ¥½¹…°½¹™¥Éµ…Ñ¥½¸‘¥…±½œ¸(€€€E=‰©•Ð€©¡½µ”€ô•¹¥¹”€˜˜€…•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹¥ÍµÁÑä ¤(€€€€€€€€€€€€€€€€€€€€€€€€ü•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹½¹ÍÑ¥ÉÍÐ ¤´ù™¥¹‘¡¥±ñE=‰©•Ð€¨ø¡EMÑÉ¥¹1¥Ñ•É…° ‰¡½µ”ˆ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€è¹Õ±±ÁÑÈì(€€€¥˜€¡¡½µ”€˜˜E5•Ñ…=‰©•Ðèé¥¹Ù½­•5•Ñ¡½¡¡½µ”°€‰¥¹¹•É}ÍÑ½Àˆ°EÐèé¥É•Ñ½¹¹•Ñ¥½¸¤¤(€€€€€€€É•ÑÕÉ¸ì((€€€Å]…É¹¥¹œ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰A¡åÍ¥…°ÍÑ½Àè!½µ”¹Åµ°Õ¹…Ù…¥±…‰±”°Í…Ù¥¹œÝ½É­½ÕÐÝ¥Ñ¡½ÕÐÍÕµµ…Éäˆ¤ì(€€€MÑ½À ¤ì)ô()Ù½¥¡½µ•™½É´èéMÑ…ÉÑI•ÅÕ•ÍÑ• ¤ì(€€€MÑ…ÉÐ ¤ì(€€€µ}ÍÑ½ÁI•ÅÕ•ÍÑ•€ô™…±Í”ì(€€€µ}ÍÑ…ÉÑI•ÅÕ•ÍÑ•€ôÑÉÕ”ì(€€€•µ¥ÐÍÑ½ÁI•ÅÕ•ÍÑ•‘¡…¹•¡µ}ÍÑ½ÁI•ÅÕ•ÍÑ•¤ì(€€€•µ¥ÐÍÑ…ÉÑI•ÅÕ•ÍÑ•‘¡…¹•¡µ}ÍÑ…ÉÑI•ÅÕ•ÍÑ•¤ì)ô()Ù½¥¡½µ•™½É´èéMÑ½ÁI•ÅÕ•ÍÑ• ¤ì(€€€µ}ÍÑ…ÉÑI•ÅÕ•ÍÑ•€ô™…±Í”ì(€€€µ}ÍÑ½ÁI•ÅÕ•ÍÑ•€ôÑÉÕ”ì(€€€•µ¥ÐÍÑ…ÉÑI•ÅÕ•ÍÑ•‘¡…¹•¡µ}ÍÑ…ÉÑI•ÅÕ•ÍÑ•¤ì(€€€•µ¥ÐÍÑ½ÁI•ÅÕ•ÍÑ•‘¡…¹•¡µ}ÍÑ½ÁI•ÅÕ•ÍÑ•¤ì)ô()Ù½¥¡½µ•™½É´èéMÑ½ÁÉ½µQÉ…¥¹AÉ½É…´¡‰½½°Á…ÕÍ•¤ì(€€€MÑ½À ¤ì)ô()Ù½¥¡½µ•™½É´èéMÑ½À ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì((€€€€¼¼„ÍÑ½À™É½´Ñ¡”…ÁÀ°Ñ¡”½¹Í½±”½È„É•µ½Ñ”É•µ½Ù•ÌÑ¡”‰±…¬±…å•È(€€€•µ¥Ð‰±…­MÉ••¹¥Íµ¥ÍÍI•ÅÕ•ÍÑ• ¤ì((€€€µ}ÍÑ…ÉÑI•ÅÕ•ÍÑ•€ô™…±Í”ì(€€€€¼¼±¥­”MÑ…ÉÐ½A…ÕÍ”°MÑ½À¥Ù•ÌÑ¡”±½…‰…¬Ñ¼Ñ¡”•áÑ•É¹…°…ÁÀ½ÈÑ¡”‰¥­”(€€€±•…ÉQ…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¤ì((¥™‘•˜E}=M}%=L(¥™¹‘•˜%=}U9I}EP(€€€¥˜¡ €˜˜€… ´ù…ÁÁ±•]…Ñ¡ÁÁ%¹ÍÑ…±±• ¤¤(€€€€€€€ ´ùÍÑ½Á]½É­½ÕÐ ¤ì(€€€€¼¼¹¥=L1¥Ù”Ñ¥Ù¥ÑäÝ¡•¸Ý½É­½ÕÐÍÑ½ÁÌ(€€€¥½Í}±¥Ù•…Ñ¥Ù¥Ñäèé•¹‘1¥Ù•Ñ¥Ù¥Ñä ¤ì(€€€¥½Í	…­É½Õ¹‘-••Á±¥Ù”èéÍÑ½À ¤ì(•¹‘¥˜(•¹‘¥˜((€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰MÑ½ÀÁÉ•ÍÍ•€´Á…ÕÍ•ˆ¤€ððÁ…ÕÍ•€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÍÑ½ÁÁ•ˆ¤€ððÍÑ½ÁÁ•ì((€€€Ý…Ñ¡Ñ¥Ù•Ð€ôE…Ñ•Q¥µ” ¤ì(€€€Ý…Ñ¡]½É­½ÕÑMÑ…ÉÑ•€ô™…±Í”ì(€€€¥˜€¡Ý…Ñ¡Ý…­”€˜˜Ý…Ñ¡ÕÑ½M±••À ¤¤(€€€€€€€Í•Ñ]…Ñ¡Ý…­”¡™…±Í”¤ì((€€€½¹ÍÐ…ÕÑ¼‘•Ù¥”€ô‰±Õ•Ñ½½Ñ¡5…¹…•È€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€è¹Õ±±ÁÑÈì(€€€…ÕÑ¼ÑÉ•…‘µ¥±±•Ù¥”€ô‘•Ù¥”€˜˜‘•Ù¥”´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10(€€€€€€€€üÍÑ…Ñ¥}…ÍÐñÑÉ•…‘µ¥±°€¨ø¡‘•Ù¥”¤€è¹Õ±±ÁÑÈì(€€€¥˜€¡ÍÑ½ÁÁ•¤ì(€€€€€€€¥˜€¡ÑÉ•…‘µ¥±±•Ù¥”¤(€€€€€€€€€€€ÑÉ•…‘µ¥±±•Ù¥”´ùÍÑ½Á]¡•¹%‘±” ¤ì(€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰MÑ½ÀÁÉ•ÍÍ•€´…±É•…‘äÁÉ•ÍÍ•°¥¹½É¥¹œ¸¸¸ˆ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡ÑÉ•…‘µ¥±±•Ù¥”¤ì(€€€€€€€EQ¥µ”é•É¼ À°€À°€À°€À¤ì(€€€€€€€¥˜€¡ÑÉ•…‘µ¥±±•Ù¥”´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ôô€À¸À€˜˜(€€€€€€€€€€€é•É¼¹Í•ÍQ¼¡ÑÉ•…‘µ¥±±•Ù¥”´ù•±…ÁÍ•‘Q¥µ” ¤¤€ôô€À¤ì(€€€€€€€€€€€ÑÉ•…‘µ¥±±•Ù¥”´ùÍÑ½Á]¡•¹%‘±” ¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰MÑ½ÀÁÉ•ÍÍ•€´¹½Ñ¡¥¹œÑ¼‘¼¸±…ÁÍ•Ñ¥µ”¥Ì€À…¹ÕÉÉ•¹ÐÍÁ••¥Ì€Àˆ¤ì(€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€ô(€€€ô((¥™‘•˜E}=M}%=L(€€€€¼¼‘Õ”Ñ¼€ŒàÔÜ(€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ•±½Ñ½¹}½µÁ…¹¥½¹}Ý½É­½ÕÑ}½È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}½µÁ…¹¥½¹}Á•±½Ñ½¹}Ý½É­½ÕÑ}½È¤(€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€Ñ¡¥Ì´ù¥¹¹•ÉQ•µÁ±…Ñ•5…¹…•È´ùÉ•¥¹¥Ð ¤ì(•¹‘¥˜((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}•¹…‰±•¤¹Ñ½	½½° ¤¤(€€€€€€€€¼¼èQ•áÐµÑ¼µÍÁ•• èÍÁ½­•¸Ý¡•¸Ñ¡”Ý½É­½ÕÐ¥ÌÍÑ½ÁÁ•Ý¥Ñ Ñ¡”MÑ½À‰ÕÑÑ½¸¸(€€€€€€€ÍÁ•…¬¡ÑÈ ‰MÑ½ÀÁÉ•ÍÍ•ˆ¤¤ì((€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍÑ½À¡™…±Í”¤ì(€€€ô((€€€€¼¼…ÁÑÕÉ”Ñ¡”±…ÍÐ¡…É‘Ý…É”‘¥ÍÑ…¹”‰•™½É”™É••é¥¹œÑ¡”Í•ÍÍ¥½¸™½È¥µµ•‘¥…Ñ”½È‘•™•ÉÉ•%PÍ…Ù¥¹œ¸(€€€¥˜€¡Å½‰©•Ñ}…ÍÐñ™¥ÑÍ¡½ÝÉ½Ý•È€¨ø¡‘•Ù¥”¤€˜˜€…M•ÍÍ¥½¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€M•ÍÍ¥½¸¹±…ÍÐ ¤¹‘¥ÍÑ…¹”€ô‘•Ù¥”´ù½‘½µ•Ñ•È ¤ì(€€€ô(€€€Á…ÕÍ•€ô™…±Í”ì(€€€ÍÑ½ÁÁ•€ôÑÉÕ”ì((€€€•µ¥ÐÝ½É­½ÕÑÙ•¹ÑMÑ…Ñ•¡…¹•¡‰±Õ•Ñ½½Ñ¡‘•Ù¥”èéMQ=AA¤ì((€€€€¼¼M…Ù”Í•ÍÍ¥½¸…ÌÑÉ…¥¹¥¹œÁÉ½É…´½¹±ä¥˜¥ÐÌ¹½Ð„A•±½Ñ½¸Ý½É­½ÕÐ(€€€¥˜€ „¡Á•±½Ñ½¹!…¹‘±•È€˜˜€…Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}É¥‘•}¥¹¥ÍµÁÑä ¤¤¤ì(€€€€€€€Í…Ù•M•ÍÍ¥½¹ÍQÉ…¥¹¥¹AÉ½É…´ ¤ì(€€€ô((€€€µ}Ý½É­½ÕÑIÁ”€ô€´Äì(€€€µ}Ý½É­½ÕÑ••°€ô€´Äì(€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÉÁ•}™••±}Á½ÁÕÁ}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÉÁ•}™••±}Á½ÁÕÁ}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€€¼¼A½ÁÕÀ‘¥Í…‰±•èÍ…Ù”€¡…¹ÕÁ±½…¤Ñ¡”%P™¥±”É¥¡Ð…Ý…ä°…Ì‰•™½É”¸(€€€€€€€™¥Ñ}Í…Ù•}±¥­• ¤ì(€€€ô(€€€€¼¼•±Í”èE50Í¡½ÝÌÑ¡”IA½™••°Á½ÁÕÀ…¹…±±Ì™¥¹…±¥é•¥ÑM…Ù” ¤½¹”Ñ¡”ÕÍ•È…¹ÍÝ•ÉÌ°(€€€€¼¼Ý¡¥ ÝÉ¥Ñ•ÌÑ¡”%P™¥±”€¡Ý¥Ñ IA½™••°•µ‰•‘‘•¤…¹ÑÉ¥•ÉÌÑ¡”ÕÁ±½…‘Ì¸((€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•ÑA…ÕÍ•¡Á…ÕÍ•ðÍÑ½ÁÁ•¤ì(€€€ô((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì((€€€€€€€•µ¥ÐÍÑ½Á%½¹¡…¹•¡ÍÑ½Á%½¸ ¤¤ì(€€€€€€€•µ¥ÐÍÑ½ÁQ•áÑ¡…¹•¡ÍÑ½ÁQ•áÐ ¤¤ì(€€€€€€€•µ¥ÐÍÑ½Á½±½É¡…¹•¡ÍÑ½Á½±½È ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑ%½¹¡…¹•¡ÍÑ…ÉÑ%½¸ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑQ•áÑ¡…¹•¡ÍÑ…ÉÑQ•áÐ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑ½±½É¡…¹•¡ÍÑ…ÉÑ½±½È ¤¤ì((€€€€€€€€¼¼±•…É¥¹œÑ¡”±…‰•°½¸Ñ½À‰•…ÕÍ”¥˜¥ÐÝ…ÌÉÕ¹¹¥¹œ„ÑÉ…¥¹¥¹œÁÉ½É…´°Ý¥Ñ ÍÑ½ÀÑ¡”ÁÉ½É…´Ý¥±°‰”Ñ•Éµ¥¹…Ñ•(€€€€€€€µ}¥¹™¼€ôÝ½É­½ÕÑ9…µ” ¤ì(€€€€€€€µ}¥¹™½½Õ¹‘•Ù¥”¹±•…È ¤ì(€€€€€€€•µ¥Ð¥¹™½¡…¹•¡µ}¥¹™¼¤ì(€€€ô((€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€ÑÉ…¥¹AÉ½É…´´ù±•…ÉI½ÝÌ ¤ì(€€€ô((€€€¥˜€ …µ}…Ñ¥Ù•±¥Á‰½…É‘]½É­½ÕÑ¥±”¹¥ÍµÁÑä ¤€˜˜(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}±¥Á‰½…É‘}Ý½É­½ÕÑ}•¹…‰±•°(€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}±¥Á‰½…É‘}Ý½É­½ÕÑ}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€Í•Ñ±¥Á‰½…É‘]½É­½ÕÑ•±•Ñ•AÉ½µÁÑI•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé1…À ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰±…ÀÁÉ•ÍÍ•ˆ¤ì(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì((€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•Ñ1…À ¤ì(€€€€€€€€€€€±…ÁQÉ¥•È€ôÑÉÕ”ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ù…‘Ù…¹•1…Á	ÕÑÑ½¹MÑ•À ¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô)ô()‰½½°¡½µ•™½É´èé±…‰•±!•±À ¤ìÉ•ÑÕÉ¸µ}±…‰•±!•±Àìô()EMÑÉ¥¹œ¡½µ•™½É´èéÍÑ½ÁQ•áÐ ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€É•ÑÕÉ¸ÑÈ ‰MÑ½Àˆ¤ì(€€€ô(€€€É•ÑÕÉ¸E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì)ô()EMÑÉ¥¹œ¡½µ•™½É´èéÍÑ½Á%½¸ ¤ìÉ•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½ÍÑ½À¹Á¹œˆ¤ìô()EMÑÉ¥¹œ¡½µ•™½É´èéÍÑ…ÉÑQ•áÐ ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€¥˜€¡Á…ÕÍ•ñðÍÑ½ÁÁ•¤ì(€€€€€€€€€€€É•ÑÕÉ¸ÑÈ ‰MÑ…ÉÐˆ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€É•ÑÕÉ¸ÑÈ ‰A…ÕÍ”ˆ¤ì(€€€€€€€ô(€€€ô(€€€É•ÑÕÉ¸E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì)ô()EMÑÉ¥¹œ¡½µ•™½É´èéÍÑ…ÉÑ%½¸ ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€¥˜€¡Á…ÕÍ•ñðÍÑ½ÁÁ•¤ì(€€€€€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½ÍÑ…ÉÐ¹Á¹œˆ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½Á…ÕÍ”¹Á¹œˆ¤ì(€€€€€€€ô(€€€ô(€€€É•ÑÕÉ¸E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤ì)ô()Ù½¥¡½µ•™½É´èéÕÁ‘…Ñ••…ÉÍY…±Õ” ¤ì(¥˜‘•™¥¹•¡E}=M}%=L¤€˜˜€…‘•™¥¹•¡%=}U9I}EP¤(€€€½¹ÍÐEMÑÉ¥¹œÁÉ•Ù¥½ÕÍ•…ÉY…±Õ”€ôÑ¡¥Ì´ù•…ÉÌ´ùÙ…±Õ” ¤ì(•¹‘¥˜(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€‰½½°•…ÉÍ}éÝ¥™Ñ}É…Ñ¥¼€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•…ÉÍ}éÝ¥™Ñ}É…Ñ¥¼°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•…ÉÍ}éÝ¥™Ñ}É…Ñ¥¼¤¹Ñ½	½½° ¤ì(€€€‰½½°•…ÉÍ}ÕÍÑ½µ}Ñ…‰±•}•¹…‰±•€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•…ÉÍ}ÕÍÑ½µ}Ñ…‰±•}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•…ÉÍ}ÕÍÑ½µ}Ñ…‰±•}•¹…‰±•¤¹Ñ½	½½° ¤ì(€€€‰½½°éÝ¥™Ñ}•…É}Õ¥}…±¥¹•€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèééÝ¥™Ñ}•…É}Õ¥}…±¥¹•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}éÝ¥™Ñ}•…É}Õ¥}…±¥¹•¤¹Ñ½	½½° ¤ì(€€€‘½Õ‰±”•…È€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…ÉÌ ¤ì(€€€‘½Õ‰±”µ…á•…É•™…Õ±Ð€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù‘•™…Õ±Ñ5…á•…ÉÌ ¤ì(€€€‘½Õ‰±”µ…á•…È€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…á•…ÉÌ ¤ì(€€€¥˜¡éÝ¥™Ñ}•…É}Õ¥}…±¥¹•€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùY¥ÉÑÕ…±	¥­” ¤¤(€€€€€€€•…È€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùY¥ÉÑÕ…±	¥­” ¤´ùÕÉÉ•¹Ñ•…È ¤ì(€€€¥˜€¡•…ÉÍ}ÕÍÑ½µ}Ñ…‰±•}•¹…‰±•¤ì(€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡•…È¤¤ì(€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑM•½¹‘1¥¹”¡ÑÈ ‰½™™Í•Ð€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…ÉÍ5½‘¥™¥•È ¤°€˜œ°€Ä¤¤ì(€€€ô•±Í”¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•…ÉÍ}…¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•…ÉÍ}…¥¸¤¹Ñ½½Õ‰±” ¤€ôô€Ä¸Àñð•…ÉÍ}éÝ¥™Ñ}É…Ñ¥¼ñðµ…á•…È€ðµ…á•…É•™…Õ±Ð¤ì(€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡•…È¤¤ì(€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑM•½¹‘1¥¹”¡Ý¡••±¥ÉÕµ™•É•¹”èé•…ÉÍ%¹™¼¡•…È¤¤ì(€€€ô•±Í”ì(€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡•…È°€˜œ°€Ä¤¤ì(€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€ô(¥˜‘•™¥¹•¡E}=M}%=L¤€˜˜€…‘•™¥¹•¡%=}U9I}EP¤(€€€€¼¼AÕ‰±¥Í Í¡¥™ÑÌÝ¡•¸Ñ¡•ä¡…ÁÁ•¸¥¹ÍÑ•…½˜Ý…¥Ñ¥¹œ™½ÈÑ¡”€Ä!è¡½µ•™½É´Ñ¥µ•È¸(€€€€¼¼-••À½Ñ¡•Èµ•ÑÉ¥Ì…ÐÑ¡•¥ÈÕÍÕ…°…‘•¹”…¹…Ù½¥Õ¹¹••ÍÍ…ÉäA¥@™É…µ•Ì¸(€€€¥˜€¡ÁÉ•Ù¥½ÕÍ•…ÉY…±Õ”€„ôÑ¡¥Ì´ù•…ÉÌ´ùÙ…±Õ” ¤€˜˜¥½Í±½…Ñ¥¹5•ÑÉ¥ÌèéÉÕ¹¹¥¹œ ¤¤(€€€€€€€ÕÁ‘…Ñ•±½…Ñ¥¹5•ÑÉ¥Ì ¤ì(•¹‘¥˜)ô()EMÑÉ¥¹œ¡½µ•™½É´èéÍ¥¹…° ¤ì(€€€¥˜€ …‰±Õ•Ñ½½Ñ¡5…¹…•È¤ì(€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½Í¥¹…°´Ä¹Á¹œˆ¤ì(€€€ô((€€€¥˜€ …‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½Í¥¹…°´Ä¹Á¹œˆ¤ì(€€€ô((€€€¥¹ÐÄÙ}ÐÉÍÍ¤€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‰±Õ•Ñ½½Ñ¡•Ù¥”¹ÉÍÍ¤ ¤ì(€€€¥˜€¡ÉÍÍ¤€ø€´ÐÀ¤ì(€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½Í¥¹…°´Ì¹Á¹œˆ¤ì(€€€ô•±Í”¥˜€¡ÉÍÍ¤€ø€´ØÀ¤ì(€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½Í¥¹…°´È¹Á¹œˆ¤ì(€€€ô((€€€É•ÑÕÉ¸EMÑÉ¥¹1¥Ñ•É…° ‰¥½¹Ì½¥½¹Ì½Í¥¹…°´Ä¹Á¹œˆ¤ì)ô((¼¼]…¡½¼ÑÉ…¥¹•È•ÑÌ¥ÑÌÝ¡••°¥ÉÕµ™•É•¹”ÝÉ¥ÑÑ•¸…Ð½¹¹•Ñ¥½¸è…ÐÑ¡”™¥ÉÍÐ½¹¹•Ñ¥½¸Ñ¡”(¼¼‘É¥Ù•È¡½±‘Ì¥ÑÌ¥¹¥ÐÕ¹Ñ¥°Ñ¡”ÕÍ•ÈÍ…åÌÝ¡•Ñ¡•ÈEhµ…ä‘¼¥Ð¸‰±Õ•Ñ½½Ñ ¹ÁÀµ…É­Ì…Ì…¹ÍÝ•É•Ñ¡½Í”(¼¼Ý¡½Í”±…ÍÐ‘•Ù¥”…±É•…‘äÝ…ÌÑ¡…ÐÑÉ…¥¹•È€¡Ñ¡•ä½¹¹•Ñ•¥Ð‰•™½É”Ñ¡”ÅÕ•ÍÑ¥½¸•á¥ÍÑ•¤¸Q¡”™±…œ(¼¼±¥Ù•Ì½¹±ä¥¸EM•ÑÑ¥¹Ì°¹½Ð¥¸„E50M•ÑÑ¥¹ÌèÝÉ¥Ñ¥¹œ„ÁÉ½Á•ÉÑä½˜„EÐ¹±…‰Ì¹Í•ÑÑ¥¹Ì½ÁäÍ…Ù•Ì(¼¼…±°Ñ¡”ÁÉ½Á•ÉÑ¥•Ì½˜Ñ¡…Ð½Áä°Ý¡¥ Ý½Õ±‰É¥¹œ‰…¬Ñ¡”Ù…±Õ•Ì¥ÐÉ•……ÐÍÑ…ÉÑÕÀ)‰½½°¡½µ•™½É´èéÝ…¡½½]¡••±EÕ•ÍÑ¥½¹A•¹‘¥¹œ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ…¡½½}Ý¡••±}ÅÕ•ÍÑ¥½¹}…¹ÍÝ•É•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý…¡½½}Ý¡••±}ÅÕ•ÍÑ¥½¹}…¹ÍÝ•É•¤(€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€¥˜€ …µ}Ý…¡½½]¡••±EÕ•ÍÑ¥½¹M¡½Ý¸¤ì(€€€€€€€µ}Ý…¡½½]¡••±EÕ•ÍÑ¥½¹M¡½Ý¸€ôÑÉÕ”ì(€€€€€€€•µ¥ÐÝ…¡½½]¡••±EÕ•ÍÑ¥½¹I•ÅÕ•ÍÑ• ¤ì(€€€ô(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()Ù½¥¡½µ•™½É´èéÝ…¡½½]¡••±¹ÍÝ•È¡‰½½°ÝÉ¥Ñ•]¡••±¥ÉÕµ™•É•¹”¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€ …ÝÉ¥Ñ•]¡••±¥ÉÕµ™•É•¹”¤(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ…¡½½}Ý¥Ñ¡½ÕÑ}Ý¡••±}‘¥…µ•Ñ•È°ÑÉÕ”¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ…¡½½}Ý¡••±}ÅÕ•ÍÑ¥½¹}…¹ÍÝ•É•°ÑÉÕ”¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰]…¡½¼Ý¡••°¥ÉÕµ™•É•¹”ÅÕ•ÍÑ¥½¸…¹ÍÝ•É•°ÝÉ¥Ñ”èˆ¤€ððÝÉ¥Ñ•]¡••±¥ÉÕµ™•É•¹”ì(€€€•µ¥ÐÝ…¡½½]¡••±¹ÍÝ•É•¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ…¡½½}Ý¥Ñ¡½ÕÑ}Ý¡••±}‘¥…µ•Ñ•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý…¡½½}Ý¥Ñ¡½ÕÑ}Ý¡••±}‘¥…µ•Ñ•È¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤ì)ô()Ù½¥¡½µ•™½É´èé¡…¹‘±•I•ÍÑ½É••™…Õ±Ñ]¡••±¥…µ•Ñ•È ¤ì(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì((€€€€€€€€¼¼½¹ÑÉ½±±„Í”¥°‘¥ÍÁ½Í¥Ñ¥Ù¼ƒ Õ¸Ý…¡½½­¥­ÉÍ¹…Á‰¥­”(€€€€€€€Ý…¡½½­¥­ÉÍ¹…Á‰¥­”¨­¥­É	¥­”€ô‘å¹…µ¥}…ÍÐñÝ…¡½½­¥­ÉÍ¹…Á‰¥­”¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€¥˜€¡­¥­É	¥­”¤ì(€€€€€€€€€€€­¥­É	¥­”´ùÉ•ÍÑ½É••™…Õ±Ñ]¡••±¥…µ•Ñ•È ¤ì(€€€€€€€ô(€€€ô)ô((¼¼!•…ÉÐÉ…Ñ”™É½´Ñ¡”Eh…ÁÀ™½È]•…È=LèÕÍ•Ý¡•¸¹¼¡•…ÉÐÉ…Ñ”Í•¹Í½È¥Ì¡½Í•¸€¡¥Í…‰±•¤…¹¹½Ð9P¬¸…±±•(¼¼Ý¡•¸Ñ¡”µ…¡¥¹”½¹¹•ÑÌ…¹Ý¡•¸¥Í…‰±•¥Ì¡½Í•¸¥¸Ñ¡”Í•ÑÑ¥¹Ì°Í¼Ñ¡…Ð¹¼É•ÍÑ…ÉÐ¥Ì¹••‘•¸(¼¼‰•±Ñ9…µ”èÑ¡”Í•¹Í½È¡½Í•¸°¥Ù•¸‰äÑ¡”…±±•È€¡Ñ¡”E50M•ÑÑ¥¹ÌÍÑ½É•Ì„¹•Ü¡½¥”½¹±ä„µ½µ•¹Ð±…Ñ•È¤¸)Ù½¥¡½µ•™½É´èéÍÑ…ÉÑ]•…É!•…ÉÐ¡½¹ÍÐEMÑÉ¥¹œ€™‰•±Ñ9…µ”¤ì(¥™‘•˜E}=M}9I=%(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€¡Ý•…É!•…ÉÑUÍ•ñð‰•±Ñ9…µ”¹½µÁ…É”¡EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}‰•±Ñ}¹…µ”¤ñð(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹Ñ}¡•…ÉÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹Ñ}¡•…ÉÐ¤¹Ñ½	½½° ¤¤(€€€€€€€É•ÑÕÉ¸ì(€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø ‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½]•…É…‰±•½¹ÑÉ½±±•Èˆ°€‰ÍÑ…ÉÐˆ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐì¥Xˆ°EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤¤ì(€€€Ý•…É!•…ÉÑUÍ•€ôÑÉÕ”ì(€€€¥˜€¡Ý…Ñ¡ÕÑ½M±••À ¤¤(€€€€€€€Í•Ñ]…Ñ¡Ý…­”¡™…±Í”¤ì€¼¼Ñ¡”Ý…Ñ Í±••ÁÌÕ¹Ñ¥°„Ý½É­½ÕÐÍÑ…ÉÑÌ(•±Í”(€€€E}U9UM¡‰•±Ñ9…µ”¤ì(•¹‘¥˜)ô((¼¼Eh™½È]•…È=LÍ•¹‘Ì¡•…ÉÐÉ…Ñ”½¹±ä‘ÕÉ¥¹œ„Ý½É­½ÕÐè…Ý…­”™É½´MÑ…ÉÐ€¡½ÈÑ¡”•ÅÕ¥Áµ•¹Ð(¼¼µ½Ù¥¹œ¤Õ¹Ñ¥°MÑ½À°½È€Ôµ¥¹ÕÑ•Ì…™Ñ•È¥ÐÍÑ½ÁÁ•µ½Ù¥¹œ¸]…­•ÌÉ•Á•…Ð•Ù•Éäµ¥¹ÕÑ”‰•…ÕÍ”(¼¼Ñ¡”Ý…Ñ ™…±±Ì…Í±••À‰ä¥ÑÍ•±˜€Ìµ¥¹ÕÑ•Ì…™Ñ•ÈÑ¡”±…ÍÐ½¹”€¡Í¼„‘•…Á¡½¹”…¸Ð±•…Ù”(¼¼¥ÐÉÕ¹¹¥¹œ¤¸Ý…Ñ …ÁÀÑ¡…Ð‘½•Í¸Ð­¹½ÜÑ¡•Í”µ•ÍÍ…•Ì¥¹½É•ÌÑ¡•´¸(¼¼ÍÑ…ÉÐèÑ¡”™¥ÉÍÐMÑ…ÉÐ½Èµ½Ù•µ•¹Ð½˜„Ý½É­½ÕÐ°¹½Ð„É•ÍÕµ”…™Ñ•È„Á…ÕÍ”½È!HÍ±••À¸(¼¼=¹±ä„¹•ÜÝ½É­½ÕÐ€¡½È½¹”…™Ñ•È„‰É•…¬½˜€ÌÀµ¥¹ÕÑ•Ì½Èµ½É”¤½Ù•ÉÉ¥‘•Ì„µ…¹Õ…°MQ=@½¸Ñ¡”Ý…Ñ ¸)Ù½¥¡½µ•™½É´èéÍ•Ñ]…Ñ¡Ý…­”¡‰½½°…Ý…­”°‰½½°ÍÑ…ÉÐ¤ì(¥™‘•˜E}=M}9I=%(€€€¥˜€ …Ý•…É!•…ÉÑUÍ•¤(€€€€€€€É•ÑÕÉ¸ì(€€€ÍÑ…ÉÐ€ô…Ý…­”€˜˜ÍÑ…ÉÐì(€€€¥˜€¡ÍÑ…ÉÐ¤(€€€€€€€Ý…Ñ¡]½É­½ÕÑMÑ…ÉÑ•€ôÑÉÕ”ì(€€€Ý…Ñ¡Ý…­”€ô…Ý…­”ì(€€€¥˜€¡…Ý…­”¤(€€€€€€€Ý…Ñ¡1…ÍÑ]…­”€ôE…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤ì(€€€Å•‰Õœ ¤€ðð€‰Ý…Ñ ¡•…ÉÐÉ…Ñ”ˆ€ðð€¡…Ý…­”€ü€¡ÍÑ…ÉÐ€ü€‰ÍÑ…ÉÐˆ€è€‰Ý…­”ˆ¤€è€‰Í±••Àˆ¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø ‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½]•…É…‰±•½¹ÑÉ½±±•Èˆ°€‰Í•Ñ]…Ñ¡Ý…­”ˆ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐíih¥Xˆ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°€¡©‰½½±•…¸¥…Ý…­”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡©‰½½±•…¸¥ÍÑ…ÉÐ¤ì(•±Í”(€€€E}U9UM¡…Ý…­”¤ì(€€€E}U9UM¡ÍÑ…ÉÐ¤ì(•¹‘¥˜)ô((¼¼=™˜èÑ¡”Ý…Ñ ÍÑ…åÌ…Ý…­”Ý¡•¹•Ù•ÈEhÉÕ¹Ì½¸Ñ¡”Á¡½¹”€¡Ý½É­½ÕÑÌÝ¥Ñ¡½ÕÐÍÁ••½È…‘•¹”¤)‰½½°¡½µ•™½É´èéÝ…Ñ¡ÕÑ½M±••À ¤½¹ÍÐì(€€€É•ÑÕÉ¸EM•ÑÑ¥¹Ì ¤¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ•…É}¡É}…ÕÑ½}Í±••À°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý•…É}¡É}…ÕÑ½}Í±••À¤¹Ñ½	½½° ¤ì)ô((¼¼‰É•…¬½˜€ÌÀµ¥¹ÕÑ•Ì½Èµ½É”½Õ¹ÑÌ…Ì„¹•ÜÝ½É­½ÕÐ•Ù•¸Ý¥Ñ¡½ÕÐMÑ½À°Í¼„MQ=@ÁÉ•ÍÍ•½¸(¼¼Ñ¡”Ý…Ñ •…É±¥•È‘½•Í¸Ð­••À¥Ð½™˜Ý¡•¸Ý…±­¥¹œ……¥¸±…Ñ•ÈÝ¥Ñ EhÍÑ¥±°½Á•¸¸)‰½½°¡½µ•™½É´èéÝ…Ñ¡1½¹	É•…¬¡½¹ÍÐE…Ñ•Q¥µ”€™¹½Ü¤½¹ÍÐì(€€€É•ÑÕÉ¸Ý…Ñ¡Ñ¥Ù•Ð¹¥ÍY…±¥ ¤€˜˜Ý…Ñ¡Ñ¥Ù•Ð¹Í•ÍQ¼¡¹½Ü¤€øô€ÌÀ€¨€ØÀì)ô()Ù½¥¡½µ•™½É´èéÝ…Ñ¡!•…ÉÑQ¥¬ ¤ì(€€€¥˜€ …Ý•…É!•…ÉÑUÍ•¤(€€€€€€€É•ÑÕÉ¸ì(€€€½¹ÍÐE…Ñ•Q¥µ”¹½Ü€ôE…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤ì(€€€‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ø€ô‰±Õ•Ñ½½Ñ¡5…¹…•È€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€è¹Õ±±ÁÑÈì(€€€€¼¼µ½Ù•µ•¹Ð­••ÁÌ¥Ð…Ý…­”½¹±ä‘ÕÉ¥¹œ„Ý½É­½ÕÐèÍÁ••½È…‘•¹”±•™Ð½Ù•È…™Ñ•ÈMÑ½À€¡½È(€€€€¼¼Ý¡¥±”Á…ÕÍ•¤‘½•Ì¹½ÐÝ…­”Ñ¡”Ý…Ñ ……¥¸(€€€½¹ÍÐ‰½½°µ½Ù¥¹œ€ô‘•Ø€˜˜€…ÍÑ½ÁÁ•€˜˜€…Á…ÕÍ•€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€¡‘•Ø´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€Àñð‘•Ø´ùÕÉÉ•¹Ñ…‘•¹” ¤¹Ù…±Õ” ¤€ø€À¤ì(€€€¥˜€¡µ½Ù¥¹œ€˜˜Ý…Ñ¡1½¹	É•…¬¡¹½Ü¤¤(€€€€€€€Ý…Ñ¡]½É­½ÕÑMÑ…ÉÑ•€ô™…±Í”ì(€€€¥˜€¡µ½Ù¥¹œ¤(€€€€€€€Ý…Ñ¡Ñ¥Ù•Ð€ô¹½Üì(€€€½¹ÍÐ‰½½°¹•Ý]½É­½ÕÐ€ôµ½Ù¥¹œ€˜˜€…Ý…Ñ¡]½É­½ÕÑMÑ…ÉÑ•ì(€€€½¹ÍÐ‰½½°Ý…¹Ñ•€ô€…Ý…Ñ¡ÕÑ½M±••À ¤ñð€¡Ý…Ñ¡Ñ¥Ù•Ð¹¥ÍY…±¥ ¤€˜˜Ý…Ñ¡Ñ¥Ù•Ð¹Í•ÍQ¼¡¹½Ü¤€ð€Ô€¨€ØÀ¤ì(€€€¥˜€¡Ý…¹Ñ•€˜˜€¡¹•Ý]½É­½ÕÐñð€…Ý…Ñ¡Ý…­”ñð€…Ý…Ñ¡1…ÍÑ]…­”¹¥ÍY…±¥ ¤ñðÝ…Ñ¡1…ÍÑ]…­”¹Í•ÍQ¼¡¹½Ü¤€øô€ØÀ¤¤(€€€€€€€Í•Ñ]…Ñ¡Ý…­”¡ÑÉÕ”°¹•Ý]½É­½ÕÐ¤ì(€€€•±Í”¥˜€ …Ý…¹Ñ•€˜˜Ý…Ñ¡Ý…­”¤(€€€€€€€Í•Ñ]…Ñ¡Ý…­”¡™…±Í”¤ì)ô((¼¼Q¡”‘•Ù¥•ÌÉ•ÑÕÉ¸„€ÀèÀÀÁ…”Ý¡•¸Ñ¡”ÍÁ••¥Ì€À€¡¹¼µ½Ù•µ•¹Ðå•Ð°ÍÑ…¹‘¥¹œÍÑ¥±°¤…¹…¸¥¹Ù…±¥Ñ¥µ”™½È(¼¼„¹•…Ñ¥Ù”ÍÁ••½È„Á…”½˜…¸¡½ÕÈ½Èµ½É”è…±°µ•…¸€‰¹¼Á…”ˆ°Í¡½Ý¸…Ì„‘…Í )ÍÑ…Ñ¥ŒEMÑÉ¥¹œÁ…•=É…Í ¡½¹ÍÐEQ¥µ”€™Á…”¤ì(€€€¥˜€ …Á…”¹¥ÍY…±¥ ¤ñðÁ…”€ôôEQ¥µ” À°€À¤¤(€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤ì(€€€É•ÑÕÉ¸Á…”¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤ì)ô()Ù½¥¡½µ•™½É´èéÕÁ‘…Ñ” ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Ý…Ñ¡!•…ÉÑQ¥¬ ¤ì(€€€‘½Õ‰±”ÕÉÉ•¹Ñ!Ii½¹”€ô€Äì(€€€‘½Õ‰±”™ÑÁi½¹”€ô€Äì((€€€€¼¼Q¥µ•È©¥ÑÑ•È‘•Ñ•Ñ¥½¸€¡Í…µ”±½¥Œ…ÌÑÉ…¥¹ÁÉ½É…´èéÍ¡•‘Õ±•È¤(€€€E…Ñ•Q¥µ”¹½Ü€ôE…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤ì(€€€Å¥¹ÐØÐµÍ•Í±…ÁÍ•€ô±…ÍÑUÁ‘…Ñ•…±°¹µÍ•ÍQ¼¡¹½Ü¤ì(€€€€(€€€€¼¼I•Í•Ð©¥ÑÑ•È¥˜¥ÐÌ•ÑÑ¥¹œÑ½¼±…É”(€€€¥˜€¡Å‰Ì¡ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È¤€ø€ÔÀÀÀ¤ì(€€€€€€€ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€ô€Àì(€€€ô(€€€€(€€€ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€¬ôµÍ•Í±…ÁÍ•€´€ÄÀÀÀì(€€€±…ÍÑUÁ‘…Ñ•…±°€ô¹½Üì((€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èéÕÁ‘…Ñ”™¥É•„ˆ€ðð€‰•±…ÁÍ•èˆ€ððµÍ•Í±…ÁÍ•€ðð€‰©¥ÑÑ•Èèˆ€ððÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•Èì((€€€¥˜€¡Í•ÑÑ¥¹Ì¹ÍÑ…ÑÕÌ ¤€„ôEM•ÑÑ¥¹Ìèé9½ÉÉ½È¤ì(€€€€€€€Å•‰Õœ ¤€ðð€ˆ„„„…EMQQ%9LII=H„ˆ€ððÍ•ÑÑ¥¹Ì¹ÍÑ…ÑÕÌ ¤ì(€€€ô((€€€ÕÁ‘…Ñ•¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¸¡Í•ÑÑ¥¹Ì¤ì((€€€¥˜€ ¡Á…ÕÍ•ñðÍÑ½ÁÁ•¤€˜˜(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì((€€€€€€€•µ¥ÐÍÑ½Á%½¹¡…¹•¡ÍÑ½Á%½¸ ¤¤ì(€€€€€€€•µ¥ÐÍÑ½ÁQ•áÑ¡…¹•¡ÍÑ½ÁQ•áÐ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑ%½¹¡…¹•¡ÍÑ…ÉÑ%½¸ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑQ•áÑ¡…¹•¡ÍÑ…ÉÑQ•áÐ ¤¤ì(€€€€€€€•µ¥ÐÍÑ…ÉÑ½±½É¡…¹•¡ÍÑ…ÉÑ½±½È ¤¤ì(€€€€€€€•µ¥ÐÍÑ½Á½±½É¡…¹•¡ÍÑ½Á½±½È ¤¤ì(€€€ô((€€€€¼¼¹½Ñ¡¥¹œÑ¼½™™•È…¹äµ½É”èÑ¡”¡•…ÉÐÉ…Ñ”…µ”™É½´•±Í•Ý¡•É”€¡„Ý…Ñ …ÁÀ°Ñ¡”µ…¡¥¹”¤°½Èµ•…¹Ý¡¥±”„Í•¹Í½È(€€€€¼¼Ý…Ì¡½Í•¸€¡½¹¹•Ð½¸Ñ¡”‰…ÈÝ½Õ±É•Á±…”Ñ¡…Ð¡½¥”¤½È°™½È„‰…È½˜Ñ¡”‰…­É½Õ¹Í•…É °Ñ¡”Í•…É (€€€€¼¼ÑÕÉ¹•½™˜¥¸!•…ÉÐI…Ñ”=ÁÑ¥½¹Ìì„‰…ÈÑ¡”ÕÍ•È…Í­•™½ÈÝ¥Ñ „Ñ…ÀÍÑ…åÌÝ¥Ñ ¥Ð½™˜(€€€¥˜€ …µ}¡•…ÉÑI…Ñ•M•¹Í½ÉMÕ•ÍÑ¥½¹Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€EMÑÉ¥¹œÝ¥Ñ¡‘É…Ý¸ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€ø€À¤(€€€€€€€€€€€Ý¥Ñ¡‘É…Ý¸€ôEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¡”¡•…ÉÐÉ…Ñ”½µ•Ìˆ¤ì(€€€€€€€•±Í”¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}‰•±Ñ}¹…µ”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}‰•±Ñ}¹…µ”¤(€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€¹ÍÑ…ÉÑÍ]¥Ñ ¡EMÑÉ¥¹1¥Ñ•É…° ‰¥Í…‰±•ˆ¤¤¤(€€€€€€€€€€€Ý¥Ñ¡‘É…Ý¸€ôEMÑÉ¥¹1¥Ñ•É…° ‰„Í•¹Í½È¥Ì¡½Í•¸ˆ¤ì(€€€€€€€•±Í”¥˜€ …µ}¡•…ÉÑI…Ñ•M•¹Í½É=™™•É=¹Q…À€˜˜(€€€€€€€€€€€€€€€€€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}‰•±Ñ}ÍÕ•ÍÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}‰•±Ñ}ÍÕ•ÍÐ¤(€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€Ý¥Ñ¡‘É…Ý¸€ôEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¡”‰…­É½Õ¹Í•…É ¥ÌÑÕÉ¹•½™˜ˆ¤ì(€€€€€€€¥˜€ …Ý¥Ñ¡‘É…Ý¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰¡•…ÉÐÉ…Ñ”Í•¹Í½È½™™•ÈèÝ¥Ñ¡‘É…Ý¸°ˆ€ððÝ¥Ñ¡‘É…Ý¸ì(€€€€€€€€€€€µ}¡•…ÉÑI…Ñ•M•¹Í½ÉMÕ•ÍÑ¥½¹Ì¹±•…È ¤ì(€€€€€€€€€€€µ}¡•…ÉÑI…Ñ•M•¹Í½É=™™•É=¹Q…À€ô™…±Í”ì(€€€€€€€€€€€•µ¥Ð¡•…ÉÑI…Ñ•M•¹Í½ÉMÕ•ÍÑ¥½¹Í¡…¹• ¤ì(€€€€€€€ô(€€€ô((€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì((€€€€€€€‘½Õ‰±”¥¹±¥¹…Ñ¥½¸€ô€Àì(€€€€€€€‘½Õ‰±”É•Í¥ÍÑ…¹”€ô€Àì(€€€€€€€‘½Õ‰±”Ý…ÑÑÌ€ô€Àì(€€€€€€€‘½Õ‰±”Á…”€ô€Àì(€€€€€€€‘½Õ‰±”Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ô€Àì(€€€€€€€Õ¥¹Ðá}Ð…‘•¹”€ô€Àì(€€€€€€€Õ¥¹ÐÌÉ}ÐÑ½Ñ…±MÑÉ½­•Ì€ô€Àì(€€€€€€€‘½Õ‰±”…ÙMÑÉ½­•ÍI…Ñ”€ô€Àì(€€€€€€€‘½Õ‰±”µ…áMÑÉ½­•ÍI…Ñ”€ô€Àì(€€€€€€€‘½Õ‰±”…ÙMÑÉ½­•Í1•¹Ñ €ô€Àì(€€€€€€€‘½Õ‰±”ÍÑÉ¥‘•1•¹Ñ €ô€Àì(€€€€€€€‘½Õ‰±”É½Õ¹‘½¹Ñ…Ð€ô€Àì(€€€€€€€‘½Õ‰±”Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¸€ô€Àì(€€€€€€€‘½Õ‰±”ÍÑ•Á½Õ¹Ð€ô€Àì((€€€€€€€‰½½°µ¥±•Ì€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèéµ¥±•Í}Õ¹¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}µ¥±•Í}Õ¹¥Ð¤¹Ñ½	½½° ¤ì(€€€€€€€‰½½°Ý•¥¡Ñ}­}Õ¹¥Ð€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ•¥¡Ñ}­}Õ¹¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý•¥¡Ñ}­}Õ¹¥Ð¤¹Ñ½	½½° ¤ì(€€€€€€€‘½Õ‰±”™ÑÁM•ÑÑ¥¹œ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÀ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™ÑÀ¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€½¹ÍÐ‰½½°Ñ¥±•]…ÑÑ½±½É¹…‰±•€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}Ý…ÑÑ}½±½É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}Ý…ÑÑ}½±½É}•¹…‰±•¤¹Ñ½	½½° ¤ì(€€€€€€€½¹ÍÐ‰½½°Ñ¥±•A…•½±½É¹…‰±•€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}Á…•}½±½É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}Á…•}½±½É}•¹…‰±•¤¹Ñ½	½½° ¤ì(€€€€€€€½¹ÍÐ…ÕÑ¼Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È€ômÑ¡¥Ì°Ñ¥±•]…ÑÑ½±½É¹…‰±•‘t¡½¹ÍÐEMÑÉ¥¹œ€™½±½È¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÝ…ÑÐ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡Ñ¥±•]…ÑÑ½±½É¹…‰±•€ü½±½È€èEMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€ôì(€€€€€€€½¹ÍÐ…ÕÑ¼Í•ÑA…•Y…±Õ•½¹Ñ½±½È€ômÑ¡¥Ì°Ñ¥±•A…•½±½É¹…‰±•‘t¡½¹ÍÐEMÑÉ¥¹œ€™½±½È¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡Ñ¥±•A…•½±½É¹…‰±•€ü½±½È€èEMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€ôì(€€€€€€€¥˜€ …Ñ¥±•]…ÑÑ½±½É¹…‰±•¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€ô(€€€€€€€¥˜€ …Ñ¥±•A…•½±½É¹…‰±•¤ì(€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€ô(€€€€€€€‘½Õ‰±”Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸€ô€Ä¸Àì(€€€€€€€‘½Õ‰±”µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸€ô€Ä¸Àì(€€€€€€€‘½Õ‰±”µ}¥¹¡•Í}½¹Ù•ÉÍ¥½¸€ô€Ä¸Àì€€€€€€€€(€€€€€€€Õ¥¹Ðá}ÐÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤(€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤ì(€€€€€€€EMÑÉ¥¹œÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹•}ÍÑÉ¥¹œ€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤(€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€¥˜€ …ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹•}ÍÑÉ¥¹œ¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰¥Í…‰±•ˆ¤¤¤(€€€€€€€€€€€ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”€ô€Àì(€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹é½¹•!H€øô€À¤(€€€€€€€€€€€ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹é½¹•!Hì((€€€€€€€¥˜€¡µ¥±•Ì¤ì(€€€€€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸€ô€À¸ØÈÄÌÜÄì(€€€€€€€€€€€µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸€ô€Ì¸ÈàÀàÐì(€€€€€€€€€€€µ}¥¹¡•Í}½¹Ù•ÉÍ¥½¸€ô€À¸ÌäÌÜÀÄì(€€€€€€€ô((€€€€€€€€¼¼•ÐÑ¡”Ñ¥µ”ÍÁ•¹Ð¥¸•… é½¹”(€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Í}é½¹”Ä€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…ÉÑi½¹” À¤ì(€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Í}é½¹”È€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…ÉÑi½¹” Ä¤ì(€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Í}é½¹”Ì€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…ÉÑi½¹” È¤ì(€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Í}é½¹”Ð€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…ÉÑi½¹” Ì¤ì(€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Í}é½¹”Ô€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…ÉÑi½¹” Ð¤ì((€€€€€€€€¼¼¡•¬¥˜¥¹‘¥Ù¥‘Õ…°µ½‘”¥Ì•¹…‰±•(€€€€€€€‰½½°¥¹‘¥Ù¥‘Õ…±}µ½‘”€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•}¥¹‘¥Ù¥‘Õ…±}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•}¥¹‘¥Ù¥‘Õ…±}µ½‘”¤¹Ñ½	½½° ¤ì((€€€€€€€Õ¥¹ÐÌÉ}Ð‘¥ÍÁ±…å}é½¹”Ä°‘¥ÍÁ±…å}é½¹”È°‘¥ÍÁ±…å}é½¹”Ì°‘¥ÍÁ±…å}é½¹”Ð°‘¥ÍÁ±…å}é½¹”Ôì(€€€€€€€€(€€€€€€€¥˜€¡¥¹‘¥Ù¥‘Õ…±}µ½‘”¤ì(€€€€€€€€€€€€¼¼%¹‘¥Ù¥‘Õ…°µ½‘”èÍ¡½Ü½¹±äÑ¥µ”¥¸ÍÁ•¥™¥Œé½¹”(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ä€ôÍ•½¹‘Í}é½¹”Äì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”È€ôÍ•½¹‘Í}é½¹”Èì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ì€ôÍ•½¹‘Í}é½¹”Ìì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ð€ôÍ•½¹‘Í}é½¹”Ðì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ô€ôÍ•½¹‘Í}é½¹”Ôì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€€¼¼AÉ½É•ÍÍ¥Ù”µ½‘”èÍ¡½ÜÕµÕ±…Ñ¥Ù”Ñ¥µ”€¡Ñ¥µ”¥¸Ñ¡¥Ìé½¹”½È¡¥¡•È¤(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ä€ôÍ•½¹‘Í}é½¹”Ä€¬Í•½¹‘Í}é½¹”È€¬Í•½¹‘Í}é½¹”Ì€¬Í•½¹‘Í}é½¹”Ð€¬Í•½¹‘Í}é½¹”Ôì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”È€ôÍ•½¹‘Í}é½¹”È€¬Í•½¹‘Í}é½¹”Ì€¬Í•½¹‘Í}é½¹”Ð€¬Í•½¹‘Í}é½¹”Ôì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ì€ôÍ•½¹‘Í}é½¹”Ì€¬Í•½¹‘Í}é½¹”Ð€¬Í•½¹‘Í}é½¹”Ôì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ð€ôÍ•½¹‘Í}é½¹”Ð€¬Í•½¹‘Í}é½¹”Ôì(€€€€€€€€€€€‘¥ÍÁ±…å}é½¹”Ô€ôÍ•½¹‘Í}é½¹”Ôì(€€€€€€€ô((€€€€€€€€¼¼UÁ‘…Ñ”±…‰•±Ì‰…Í•½¸µ½‘”(€€€€€€€Í•Ñ!Éi½¹•Q¥±•9…µ•Ì¡¥¹‘¥Ù¥‘Õ…±}µ½‘”¤ì((€€€€€€€€¼¼UÁ‘…Ñ”Ñ¡”U$™½È•… Ñ¥±”(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ä´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡‘¥ÍÁ±…å}é½¹”Ä¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|È´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡‘¥ÍÁ±…å}é½¹”È¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ì´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡‘¥ÍÁ±…å}é½¹”Ì¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ð´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡‘¥ÍÁ±…å}é½¹”Ð¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ô´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡‘¥ÍÁ±…å}é½¹”Ô¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì((€€€€€€€€€€€€€€€¼¼M•Ð½±½ÉÌ‰…Í•½¸Ñ¡”é½¹”(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ä´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥¡ÑÍÑ••±‰±Õ”ˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|È´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ì´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰å•±±½Üˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ð´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€Ñ¥±•}¡É}Ñ¥µ•}¥¹}é½¹•|Ô´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì((€€€€€€€€¼¼•ÐÑ¡”Ñ¥µ”ÍÁ•¹Ð¥¸•… ¡•…Ðé½¹”(€€€€€€€Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”Ä€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…Ñi½¹” À¤ì(€€€€€€€Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”È€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…Ñi½¹” Ä¤ì(€€€€€€€Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”Ì€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…Ñi½¹” È¤ì(€€€€€€€Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”Ð€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…Ñi½¹” Ì¤ì((€€€€€€€€¼¼…±Õ±…Ñ”ÕµÕ±…Ñ¥Ù”Ñ¥µ•Ì€¡Ñ¥µ”¥¸Ñ¡¥Ì¡•…Ðé½¹”½È¡¥¡•È¤(€€€€€€€€¼½Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”Å}Á±ÕÌ€ô¡•…Ñ}Í•½¹‘Í}é½¹”Ä€¬¡•…Ñ}Í•½¹‘Í}é½¹”È€¬¡•…Ñ}Í•½¹‘Í}é½¹”Ì€¬¡•…Ñ}Í•½¹‘Í}é½¹”Ðì(€€€€€€€€¼½Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”É}Á±ÕÌ€ô¡•…Ñ}Í•½¹‘Í}é½¹”È€¬¡•…Ñ}Í•½¹‘Í}é½¹”Ì€¬¡•…Ñ}Í•½¹‘Í}é½¹”Ðì(€€€€€€€€¼½Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”Í}Á±ÕÌ€ô¡•…Ñ}Í•½¹‘Í}é½¹”Ì€¬¡•…Ñ}Í•½¹‘Í}é½¹”Ðì(€€€€€€€€¼½Õ¥¹ÐÌÉ}Ð¡•…Ñ}Í•½¹‘Í}é½¹”Ñ}Á±ÕÌ€ô¡•…Ñ}Í•½¹‘Í}é½¹”Ðì€¼¼i½¹”€Ð¥Ì…±É•…‘ä©ÕÍÐé½¹”€Ð((€€€€€€€€¼¼UÁ‘…Ñ”Ñ¡”U$™½È•… ¡•…ÐÑ¥±”(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|Ä´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡¡•…Ñ}Í•½¹‘Í}é½¹”Ä¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|È´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡¡•…Ñ}Í•½¹‘Í}é½¹”È¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|Ì´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡¡•…Ñ}Í•½¹‘Í}é½¹”Ì¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|Ð´ùÍ•ÑY…±Õ”¡EQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡¡•…Ñ}Í•½¹‘Í}é½¹”Ð¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì((€€€€€€€€¼¼M•Ð½±½ÉÌ‰…Í•½¸Ñ¡”¡•…Ðé½¹”(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|Ä´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥¡Ñ‰±Õ”ˆ¤¤ì(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|È´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰å•±±½Üˆ¤¤ì(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|Ì´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€Ñ¥±•}¡•…Ñ}Ñ¥µ•}¥¹}é½¹•|Ð´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì((€€€€€€€•µ¥ÐÍ¥¹…±¡…¹•¡Í¥¹…° ¤¤ì(€€€€€€€•µ¥ÐÕÉÉ•¹ÑMÁ••‘¡…¹•¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤¤ì(€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€ÍÁ••´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹…Ù•É…” ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤€¬(€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹µ…à ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€€¼¼!•…ÉÐÉ…Ñ”‘¥ÍÁ±…ä€´Í¡½Ü…ÌÁ•É•¹Ñ…”¥˜•¹…‰±•(€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}¡•…ÉÑ}Í¡½Ý}…Í}Á•É•¹Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}¡•…ÉÑ}Í¡½Ý}…Í}Á•É•¹Ð¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ!H€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€‘½Õ‰±”µ…á!H€ô¡•…ÉÑI…Ñ•5…à ¤ì(€€€€€€€€€€€‘½Õ‰±”¡ÉA•É•¹Ð€ô€¡ÕÉÉ•¹Ñ!H€¼µ…á!H¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡¡ÉA•É•¹Ð°€˜œ°€À¤€¬€ˆ”ˆ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€ô(€€€€€€€¡ÉØ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!IX ¤¹Ù…±Õ” ¤°€˜œ°€È¤¤ì(€€€€€€€¡ÉØ´ùÍ•ÑM•½¹‘1¥¹”¡E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!IX ¤¹…Ù•É…” ¤°€˜œ°€È¤¤ì(€€€€€€((€€€€€€€‰½½°…Ñ¥Ù•=¹±ä€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…±½É¥•Í}…Ñ¥Ù•}½¹±ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…±½É¥•Í}…Ñ¥Ù•}½¹±ä¤¹Ñ½	½½° ¤ì(€€€€€€€…±½É¥•Ì´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€‘½Õ‰±”…±½É¥•ÍA•É5¥¹ÕÑ”€ô(€€€€€€€€€€€€¡…Ñ¥Ù•=¹±ä€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…Ñ¥Ù•…±½É¥•Ì ¤¹É…Ñ”ÅÌ ¤(€€€€€€€€€€€€€€€€€€€€€€€€è‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹É…Ñ”ÅÌ ¤¤€¨(€€€€€€€€€€€€ØÀ¸Àì(€€€€€€€¥˜€¡…±½É¥•ÍA•É5¥¹ÕÑ”€ð€À¤(€€€€€€€€€€€…±½É¥•ÍA•É5¥¹ÕÑ”€ô€Àì(€€€€€€€…±½É¥•Ì´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œèé¹Õµ‰•È¡…±½É¥•ÍA•É5¥¹ÕÑ”°€˜œ°€Ä¤€¬ÑÈ ˆ€½µ¥¸ˆ¤¤ì(€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€™…¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù™…¹MÁ•• ¤¤¤ì(€€€€€€€•±Í”(€€€€€€€€€€€™…¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÅI½Õ¹  ¡‘½Õ‰±”¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù™…¹MÁ•• ¤¤€¼€ÄÀ¸À¤€¨€ÄÀ¸À¤¤ì(€€€€€€€©½Õ±Ì´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù©½Õ±Ì ¤¹Ù…±Õ” ¤€¼€ÄÀÀÀ¸À°€˜œ°€Ä¤¤ì(€€€€€€€©½Õ±Ì´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù©½Õ±Ì ¤¹É…Ñ”ÅÌ ¤€¼€ÄÀÀÀ¸À€¨€ØÀ¸À°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÑÈ ˆ€½µ¥¸ˆ¤¤ì(€€€€€€€•±…ÁÍ•´ùÍ•ÑY…±Õ”¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤¤¤ì(€€€€€€€µ½Ù¥¹}Ñ¥µ”´ùÍ•ÑY…±Õ”¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùµ½Ù¥¹Q¥µ” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤¤¤ì((€€€€€€€€¼¼‘•É•”Í¥¸…ÌE¡…È°Í¼Ñ¡”Í½ÕÉ”ÍÑ…åÌM%$ìÑ¡”Õ¹¥Ð½µ•Ì™É½´Ñ¡”=IÍ•¹Í½È(€€€€€€€½¹ÍÐEMÑÉ¥¹œ½É•Q•µÁ•É…ÑÕÉ•U¹¥Ð€ôEMÑÉ¥¹œ¡E¡…È ÁàÀÁÀ¤¤€¬€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½É•Q•µÁ•É…ÑÕÉ••±Í¥ÕÌ€üEMÑÉ¥¹1¥Ñ•É…° ‰ˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ‰ˆ¤¤ì(€€€€€€€½É•Q•µÁ•É…ÑÕÉ”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½É•	½‘åQ•µÁ•É…ÑÕÉ”¹Ù…±Õ” ¤°€˜œ°€Ä¤€¬½É•Q•µÁ•É…ÑÕÉ•U¹¥Ð¤ì(€€€€€€€½É•Q•µÁ•É…ÑÕÉ”´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùM­¥¹Q•µÁ•É…ÑÕÉ”¹Ù…±Õ” ¤°€˜œ°€Ä¤€¬½É•Q•µÁ•É…ÑÕÉ•U¹¥Ð€¬€ˆ!M$èˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù!•…ÑMÑÉ…¥¹%¹‘•à¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€€(€€€€€€€€¼¼UÁ‘…Ñ”¡•…Ðé½¹”‰…Í•½¸!•…ÐMÑÉ…¥¸%¹‘•à(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•Ñ!•…Ñi½¹”¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù!•…ÑMÑÉ…¥¹%¹‘•à¹Ù…±Õ” ¤¤ì((€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€¼¼Íå¹ŒÑ¡”Ù¥‘•¼Ý¥Ñ Ñ¡”éÝ¼Ý½É­½ÕÐ™¥±”(€€€€€€€€€€€¥˜€¡Ù¥‘•½Y¥Í¥‰±” ¤€ôôÑÉÕ”€˜˜€…‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ½É‘¥¹…Ñ” ¤¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€€€€€E=‰©•Ð€©É½½Ñ=‰©•Ð€ô•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹½¹ÍÑ¥ÉÍÐ ¤ì(€€€€€€€€€€€€€€€…ÕÑ¼€©Ù¥‘•½A±…å‰…­!…±˜€ôÉ½½Ñ=‰©•Ð´ù™¥¹‘¡¥±ñE=‰©•Ð€¨ø¡EMÑÉ¥¹1¥Ñ•É…° ‰Ù¥‘•½Á±…å‰…­¡…±˜ˆ¤¤ì(€€€€€€€€€€€€€€€…ÕÑ¼Ù¥‘•½A±…å‰…­!…±™A±…å•È€ô(€€€€€€€€€€€€€€€€€€€ÅÙ…É¥…¹Ñ}…ÍÐñE5•‘¥…A±…å•È€¨ø¡Ù¥‘•½A±…å‰…­!…±˜´ùÁÉ½Á•ÉÑä ‰µ•‘¥…=‰©•Ðˆ¤¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ô€¡‘½Õ‰±”¥Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÁ½Í¥Ñ¥½¸ ¤€¼€ÄÀÀÀ¸Àì(€€€€€€€€€€€€€€€EQ¥µ”Ù¥‘•½ÕÉÉ•¹Ð€ôEQ¥µ” À°€À°Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì¤ì(€€€€€€€€€€€€€€€¥¹Ð‘•±Ñ„€ôÑÉ…¥¹AÉ½É…´´ùÑ½Ñ…±±…ÁÍ•‘Q¥µ” ¤¹Í•ÍQ¼¡Ù¥‘•½ÕÉÉ•¹Ð¤ì(€€€€€€€€€€€€€€€¥˜€¡Å‰Ì¡‘•±Ñ„¤€ø€Ä¤ì(€€€€€€€€€€€€€€€€€€€Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÍ•ÑA½Í¥Ñ¥½¸¡EQ¥µ” À°€À°€À¤¹Í•ÍQ¼¡ÑÉ…¥¹AÉ½É…´´ùÑ½Ñ…±±…ÁÍ•‘Q¥µ” ¤¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀÀÀ¸À¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€€¼¼]¥Ñ¡½ÕÐ„±½…‘•Ý½É­½ÕÐ€¡™É•”É¥‘”°…¸…ÁÀ‘É¥Ù¥¹œÑ¡”‰¥­”¤Ñ¡•Í”Ñ¥±•ÌÍ¡½Ü„‘…Í (€€€€€€€€€€€€¼¼¥¹ÍÑ•…½˜Á±…•¡½±‘•ÉÌ±¥­”€ÀèÀÀèÀÀ€ À¼À¤½È€´Ä¸À(€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œ¹½Y…±Õ”€ôEMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤ì(€€€€€€€€€€€½¹ÍÐ‰½½°¹½AÉ½É…µI½ÝÌ€ôÑÉ…¥¹AÉ½É…´´ùÉ½ÝÌ¹¥ÍµÁÑä ¤ì((€€€€€€€€€€€Á•±½Ñ½¹}½™™Í•Ð´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÑÉ…¥¹AÉ½É…´´ù½™™Í•Ñ±…ÁÍ•‘Q¥µ” ¤¤€¬ÑÈ ˆÍ•Œ¸ˆ¤¤ì(€€€€€€€€€€€¥˜€¡¹½AÉ½É…µI½ÝÌ¤ì(€€€€€€€€€€€€€€€Á•±½Ñ½¹}É•µ…¥¹¥¹œ´ùÍ•ÑY…±Õ”¡¹½Y…±Õ”¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Á•±½Ñ½¹}É•µ…¥¹¥¹œ´ùÍ•ÑY…±Õ”¡ÑÉ…¥¹AÉ½É…´´ùÉ•µ…¥¹¥¹Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€Á•±½Ñ½¹}É•µ…¥¹¥¹œ´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÑÉ…¥¹AÉ½É…´´ù½™™Í•Ñ±…ÁÍ•‘Q¥µ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÑÈ ˆÍ•Œ¸ˆ¤¤ì(€€€€€€€€€€€¥˜€¡¹½AÉ½É…µI½ÝÌ¤ì(€€€€€€€€€€€€€€€É•µ…¹¥¹Q¥µ•QÉ…¥¹¥¹AÉ½É…µÕÉÉ•¹ÑI½Ü´ùÍ•ÑY…±Õ”¡¹½Y…±Õ”¤ì(€€€€€€€€€€€€€€€É•µ…¹¥¹Q¥µ•QÉ…¥¹¥¹AÉ½É…µÕÉÉ•¹ÑI½Ü´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€É•µ…¹¥¹Q¥µ•QÉ…¥¹¥¹AÉ½É…µÕÉÉ•¹ÑI½Ü´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½ÝI•µ…¥¹¥¹Q¥µ” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€É•µ…¹¥¹Q¥µ•QÉ…¥¹¥¹AÉ½É…µÕÉÉ•¹ÑI½Ü´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ý±…ÁÍ•‘Q¥µ” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹Ñ1½¥…±MÑ•À ¤¤€¬(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ¼ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡ÑÉ…¥¹AÉ½É…´´ùÑ½Ñ…±1½¥…±MÑ•ÁÌ ¤¤€¬(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ¤ˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€€¼¼„É½ÜÝ¥Ñ¡½ÕÐ„5QLÑ…É•Ð­••ÁÌÑ¡”‘•™…Õ±Ð€´Ä(€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”Ñ…É•Ñ5•ÑÍY…±Õ”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑQ…É•Ñ5•ÑÌ ¤ì(€€€€€€€€€€€¥˜€¡Ñ…É•Ñ5•ÑÍY…±Õ”€ø€À¤ì(€€€€€€€€€€€€€€€Ñ…É•Ñ5•ÑÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡Ñ…É•Ñ5•ÑÍY…±Õ”°€˜œ°€Ä¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ…É•Ñ5•ÑÌ´ùÍ•ÑY…±Õ”¡¹½Y…±Õ”¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€ÑÉ…¥¹É½Ü¹•áÐ€ôÑÉ…¥¹AÉ½É…´´ù•ÑI½ÝÉ½µÕÉÉ•¹Ð Ä¤ì(€€€€€€€€€€€ÑÉ…¥¹É½Ü¹•áÑ|Ä€ôÑÉ…¥¹AÉ½É…´´ù•ÑI½ÝÉ½µÕÉÉ•¹Ð È¤ì(€€€€€€€€€€€¥˜€¡¹•áÐ¹‘ÕÉ…Ñ¥½¸¹Í•½¹ ¤€„ô€Àñð¹•áÐ¹‘ÕÉ…Ñ¥½¸¹µ¥¹ÕÑ” ¤€„ô€Àñð¹•áÐ¹‘ÕÉ…Ñ¥½¸¹¡½ÕÈ ¤€„ô€Àñð(€€€€€€€€€€€€€€€¹•áÐ¹‘¥ÍÑ…¹”€„ô€´Äñð¹•áÐ¹Ý…¥Ñ½É1…Àñð¹•áÐ¹!I…‰½Ù”€ø€Àñð¹•áÐ¹!I‰•±½Ü€ø€À¤ì(€€€€€€€€€€€€€€€EMÑÉ¥¹œ‘ÕÉ…Ñ¥½¸€ô¹•áÐ¹‘ÕÉ…Ñ¥½¸¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰µ´éÍÌˆ¤¤ì(€€€€€€€€€€€€€€€¥˜¡¹•áÐ¹‘¥ÍÑ…¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¸€ôEMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹‘¥ÍÑ…¹”°€˜œ€°€Ä¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹Ý…¥Ñ½É1…À¤ì(€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¸€ôEMÑÉ¥¹1¥Ñ•É…° ‰1…Àˆ¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹!I…‰½Ù”€ø€À¤ì(€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¸€ôEMÑÉ¥¹1¥Ñ•É…° ˆøˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹!I…‰½Ù”¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ‰Á´ˆ¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹!I‰•±½Ü€ø€À¤ì(€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¸€ôEMÑÉ¥¹1¥Ñ•É…° ˆðˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹!I‰•±½Ü¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ‰Á´ˆ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€¥˜€¡¹•áÐ¹É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰AHˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹É•Í¥ÍÑ…¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰Hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹É•Í¥ÍÑ…¹”¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹é½¹•!H€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰!Hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹é½¹•!H¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹!Iµ¥¸€„ô€´Ä€˜˜¹•áÐ¹!Iµ…à€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰!Hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹!Iµ¥¸¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ´ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹!Iµ…à¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹ÍÁ••€„ô€´Ä€˜˜¹•áÐ¹¥¹±¥¹…Ñ¥½¸€„ô€´ÈÀÀ¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰Lˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹ÍÁ••°€˜œ€°€Ä¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰$ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹¥¹±¥¹…Ñ¥½¸°€˜œ€°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹ÍÁ••€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰Lˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹ÍÁ••°€˜œ€°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹¥¹±¥¹…Ñ¥½¸€„ô€´ÈÀÀ¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰$ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÐ¹¥¹±¥¹…Ñ¥½¸°€˜œ€°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¹•áÐ¹Á½Ý•È€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€‘½Õ‰±”™ÑÁA•ÉŒ€ô€¡¹•áÐ¹Á½Ý•È€¼™ÑÁM•ÑÑ¥¹œ¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€€€€€€€€€Õ¥¹Ðá}Ð™ÑÁi½¹”€ô€Äì(€€€€€€€€€€€€€€€€€€€¥˜€¡™ÑÁA•ÉŒ€ð€ÔØ¤ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Äì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÜØ¤ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Èì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€äÄ¤ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ìì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÀØ¤ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ðì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÈÄ¤ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ôì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÔÄ¤ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Øì(€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Üì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁi½¹”¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡¹•áÑ|Ä¹‘ÕÉ…Ñ¥½¸¹Í•½¹ ¤€„ô€Àñð¹•áÑ|Ä¹‘ÕÉ…Ñ¥½¸¹µ¥¹ÕÑ” ¤€„ô€Àñð¹•áÑ|Ä¹‘ÕÉ…Ñ¥½¸¹¡½ÕÈ ¤€„ô€Àñð¹•áÑ|Ä¹‘¥ÍÑ…¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œ‘ÕÉ…Ñ¥½¹|Ä€ô¹•áÑ|Ä¹‘ÕÉ…Ñ¥½¸¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰µ´éÍÌˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜¡¹•áÑ|Ä¹‘¥ÍÑ…¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¹|Ä€ôEMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÑ|Ä¹‘¥ÍÑ…¹”°€˜œ€°€Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¹•áÑ|Ä¹É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€„ô€´Ä¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰AHˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÑ|Ä¹É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬‘ÕÉ…Ñ¥½¹|Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€•±Í”¥˜€¡¹•áÑ|Ä¹É•Í¥ÍÑ…¹”€„ô€´Ä¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ‰Hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡¹•áÑ|Ä¹É•Í¥ÍÑ…¹”¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¹|Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€•±Í”¥˜€¡¹•áÑ|Ä¹Á½Ý•È€„ô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”™ÑÁA•ÉŒ€ô€¡¹•áÑ|Ä¹Á½Ý•È€¼™ÑÁM•ÑÑ¥¹œ¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Õ¥¹Ðá}Ð™ÑÁi½¹”€ô€Äì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡™ÑÁA•ÉŒ€ð€ÔØ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Äì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÜØ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Èì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€äÄ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ìì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÀØ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ðì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÈÄ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ôì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÔÄ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Øì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Üì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ‰hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁi½¹”¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘ÕÉ…Ñ¥½¹|Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡¹½Y…±Õ”¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑY…±Õ”¡¹½Y…±Õ”¤ì(€€€€€€€€€€€€€€€¹•áÑI½ÝÌ´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€€€€€µ•ÑÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ5QL ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€µ•ÑÌ´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ5QL ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ5QL ¤¹µ…à ¤°€˜œ°€Ä¤¤ì(€€€€€€€±…Á±…ÁÍ•´ùÍ•ÑY…±Õ”¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù±…Á±…ÁÍ•‘Q¥µ” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤¤¤ì(€€€€€€€€¼¼Ñ¡”Í…µ”Õ¹¥ÐÍÑÉ¥¹Ì…ÌÑ¡”Ñ¥±”¹…µ•Ì¥¸¡½µ•™½É´èéÍ•ÑQ¥±•9…µ•Ì ¤(€€€€€€€±…Á±…ÁÍ•´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù±…Á=‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€È¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€E1…Ñ¥¸Å¡…È œ€œ¤€¬€¡µ¥±•Ì€üÑÈ ‰µ¤ˆ¤€èÑÈ ‰­´ˆ¤¤¤ì(€€€€€€€…Ù]…ÑÐ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹…Ù•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€…Ù]…ÑÑ1…À´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹±…ÁÙ•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€Ý…ÑÑ-œ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€Ý…ÑÑ-œ´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹µ…à ¤°€˜œ°€Ä¤¤ì(€€€€€€€E1½…±”±½…±”€ôE1½…±”èéÍåÍÑ•´ ¤ì((€€€€€€€€¼¼½Éµ…ÐÑ¡”Ñ¥µ”‰…Í•½¸Ñ¡”±½…±”(€€€€€€€EMÑÉ¥¹œÑ¥µ•½Éµ…Ð€ô±½…±”¹Ñ¥µ•½Éµ…Ð¡E1½…±”èéM¡½ÉÑ½Éµ…Ð¤ì(€€€€€€€‰½½°ÕÍ•Í5A5½Éµ…Ð€ôÑ¥µ•½Éµ…Ð¹Ñ½UÁÁ•È ¤¹½¹Ñ…¥¹Ì ‰ˆ¤ì(€€€€€€€E…Ñ•Q¥µ”ÕÉÉ•¹ÑQ¥µ”€ôE…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤ì((€€€€€€€EMÑÉ¥¹œ™½Éµ…ÑÑ•‘Q¥µ”ì(€€€€€€€¥˜€¡ÕÍ•Í5A5½Éµ…Ð¤ì(€€€€€€€€€€€€¼¼Q¡”±½…±”ÕÍ•Ì€ÄÈµ¡½ÕÈ™½Éµ…ÐÝ¥Ñ 4½A4(€€€€€€€€€€€™½Éµ…ÑÑ•‘Q¥µ”€ôÕÉÉ•¹ÑQ¥µ”¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌ@ˆ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€€¼¼Q¡”±½…±”ÕÍ•Ì€ÈÐµ¡½ÕÈ™½Éµ…Ð(€€€€€€€€€€€™½Éµ…ÑÑ•‘Q¥µ”€ôÕÉÉ•¹ÑQ¥µ”¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤ì(€€€€€€€ô(€€€€€€€‘…Ñ•Ñ¥µ”´ùÍ•ÑY…±Õ”¡™½Éµ…ÑÑ•‘Q¥µ”¤ì(€€€€€€€Ý…ÑÑÌ€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥™½ÉU$ ¤ì(€€€€€€€Ý…ÑÐ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡Ý…ÑÑÌ°€˜œ°€À¤¤ì(€€€€€€€Ý•¥¡Ñ1½ÍÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È ¡µ¥±•Ì€˜˜€…Ý•¥¡Ñ}­}Õ¹¥Ð¤€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ•¥¡Ñ1½ÍÌ ¤€¨€ÌÔ¸ÈÜÐ(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€è‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ•¥¡Ñ1½ÍÌ ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€È¤¤ì((€€€€€€€…‘•¹”€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€Ñ¡¥Ì´ù…‘•¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡…‘•¹”¤¤ì(€€€€€€€Ñ¡¥Ì´ù…‘•¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(((¥™‘•˜E}=M}%=L(¥™¹‘•˜%=}U9I}EP(€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÙ½±Õµ•}¡…¹•}•…ÉÌ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ù½±Õµ•}¡…¹•}•…ÉÌ¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€±½­ÍÉ••¸ ì(€€€€€€€€€€€ÍÑ…Ñ¥Œ‘½Õ‰±”Ù½±Õµ•1…ÍÐ€ô€´Äì(€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹ÑY½±Õµ”€ô ¹•ÑY½±Õµ” ¤€¨€ÄÀ¸Àì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Ù½±Õµ”ˆ€ððÙ½±Õµ•1…ÍÐ€ððÕÉÉ•¹ÑY½±Õµ”ì(€€€€€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€€€€€‰½½°•…ÉÍ}Ù½±Õµ•}‘•‰½Õ¹¥¹œ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•…ÉÍ}Ù½±Õµ•}‘•‰½Õ¹¥¹œ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•…ÉÍ}Ù½±Õµ•}‘•‰½Õ¹¥¹œ¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€¥˜€¡Ù½±Õµ•1…ÍÐ€ôô€´Ä¤(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Ù½±Õµ”¥¹¥Ðˆì(€€€€€€€€€€€•±Í”¥˜€¡Ù½±Õµ•1…ÍÐ€øÕÉÉ•¹ÑY½±Õµ”¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”‘¥™˜€ôÙ½±Õµ•1…ÍÐ€´ÕÉÉ•¹ÑY½±Õµ”ì(€€€€€€€€€€€€€€€™½È€¡¥¹Ð¤€ô€Àì¤€ð‘¥™˜ì¤¬¬¤ì(€€€€€€€€€€€€€€€€€€€5¥¹ÕÌ¡EMÑÉ¥¹1¥Ñ•É…° ‰•…ÉÌˆ¤¤ì(€€€€€€€€€€€€€€€€€€€¥˜¡•…ÉÍ}Ù½±Õµ•}‘•‰½Õ¹¥¹œ¤ì(€€€€€€€€€€€€€€€€€€€€€€€¤€ô‘¥™˜ì(€€€€€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”¥˜€¡Ù½±Õµ•1…ÍÐ€ðÕÉÉ•¹ÑY½±Õµ”¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”‘¥™˜€ôÕÉÉ•¹ÑY½±Õµ”€´Ù½±Õµ•1…ÍÐì(€€€€€€€€€€€€€€€™½È€¡¥¹Ð¤€ô€Àì¤€ð‘¥™˜ì¤¬¬¤ì(€€€€€€€€€€€€€€€€€€€A±ÕÌ¡EMÑÉ¥¹1¥Ñ•É…° ‰•…ÉÌˆ¤¤ì(€€€€€€€€€€€€€€€€€€€¥˜¡•…ÉÍ}Ù½±Õµ•}‘•‰½Õ¹¥¹œ¤ì(€€€€€€€€€€€€€€€€€€€€€€€¤€ô‘¥™˜ì(€€€€€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€€€€€Ù½±Õµ•1…ÍÐ€ôÕÉÉ•¹ÑY½±Õµ”ì(€€€€€€€ô(•¹‘¥˜(•¹‘¥˜((€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€€€€€‘½Õ‰±”}ÉÍÌ€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÉÕ¹¹¥¹MÑÉ•ÍÍM½É” ¤ì(€€€€€€€€€€€½‘½µ•Ñ•È´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€È¤¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€Á…”€ô€ÄÀÀÀÀ€¼€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤¤ì(€€€€€€€€€€€€€€€¥˜€¡Á…”€ð€À¤ì(€€€€€€€€€€€€€€€€€€€Á…”€ô€Àì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì((€€€€€€€€€€€€€€€Á…”€ô€Àì(€€€€€€€€€€€ô(€€€€€€€€€€€ÍÑÉ¥‘•1•¹Ñ €ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ¥‘•1•¹Ñ  ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€É½Õ¹‘½¹Ñ…Ð€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑÉ½Õ¹‘½¹Ñ…Ð ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¸€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑY•ÉÑ¥…±=Í¥±±…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€ÍÑ•Á½Õ¹Ð€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑ•Á½Õ¹Ð ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€¥˜€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€È¤(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬Á…•=É…Í   ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬Á…•=É…Í   ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡E=‰©•ÐèéÑÈ ‰5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á…•=É…Í   ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”…‘©ÕÍÑ•‘MÁ••€ô(€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÉ…‘•‘©ÕÍÑ•‘MÁ•• (€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤°¥¹±¥¹…Ñ¥½¸¤ì(€€€€€€€€€€€¥˜€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€È€˜˜…‘©ÕÍÑ•‘MÁ••€ø€À¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÉ…‘•}…‘©ÕÍÑ•‘}Á…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÍÁ••‘Q½A…”¡…‘©ÕÍÑ•‘MÁ••¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÉ…‘•}…‘©ÕÍÑ•‘}Á…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€Ñ¡¥Ì´ùÉ…‘•}…‘©ÕÍÑ•‘}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡ÑÈ ‰%¹°è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡¥¹±¥¹…Ñ¥½¸°€˜œ°€Ä¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ”ˆ¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ù¥ÍMÑ…ÉÑ• ¤€˜˜ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€„ô€À¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€ÑÈ ˆ”Ä”É\ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ˆ¬ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡¥¹±¥¹…Ñ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹µ…à ¤°€˜œ°€Ä¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÍÑ•Á½Õ¹Ð´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑ•Á½Õ¹Ð ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÉÍÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡}ÉÍÌ°€˜œ°€À¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ù¥¹ÍÑ…¹Ñ…¹•½ÕÍMÑÉ¥‘•1•¹Ñ¡4´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÍÑÉ¥‘•1•¹Ñ °€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹ÍÑ…¹Ñ…¹•½ÕÍMÑÉ¥‘•1•¹Ñ¡4´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ¥‘•1•¹Ñ  ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ¥‘•1•¹Ñ  ¤¹µ…à ¤°€˜œ°€À¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÉ½Õ¹‘½¹Ñ…Ñ5L´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡É½Õ¹‘½¹Ñ…Ð°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÉ½Õ¹‘½¹Ñ…Ñ5L´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑÉ½Õ¹‘½¹Ñ…Ð ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑÉ½Õ¹‘½¹Ñ…Ð ¤¹µ…à ¤°€˜œ°€À¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÙ•ÉÑ¥…±=Í¥±±…Ñ¥½¹54´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¸°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÙ•ÉÑ¥…±=Í¥±±…Ñ¥½¹54´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑY•ÉÑ¥…±=Í¥±±…Ñ¥½¸ ¤¹…Ù•É…” ¤°€˜œ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑY•ÉÑ¥…±=Í¥±±…Ñ¥½¸ ¤¹µ…à ¤°€˜œ°€À¤¤ì((€€€€€€€€€€€€¼¼¥˜Ñ¡•É”¥Ì¹¼ÑÉ…¥¹¥¹œÁÉ½É…´°Ñ¡”½±½È¥Ì‰…Í•½¸ÁÉ•Í•ÑÌ(€€€€€€€€€€€¥˜€ …ÑÉ…¥¹AÉ½É…´ñðÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÍÁ••€ôô€´ÄñðÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€ôô€´Ä¤ì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ä¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÀ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÄ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÈ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÌ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÐ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€¼¼I½Õ¹ÍÁ••‘ÌÑ¼€Ä‘•¥µ…°Á±…”‰•™½É”½µÁ…É¥Í½¸Ñ¼…Ù½¥½Ù•É±äÍÑÉ¥Ðµ…Ñ¡¥¹œ(€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹ÑMÁ••€ôÉ½Õ¹¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨€ÄÀ¸À¤€¼€ÄÀ¸Àì(€€€€€€€€€€€€€€€‘½Õ‰±”ÕÁÁ•ÉMÁ••€ôÉ½Õ¹¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€¨€ÄÀ¸À¤€¼€ÄÀ¸Àì(€€€€€€€€€€€€€€€‘½Õ‰±”±½Ý•ÉMÁ••€ôÉ½Õ¹¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}ÍÁ••€¨€ÄÀ¸À¤€¼€ÄÀ¸Àì((€€€€€€€€€€€€€€€€¼¼¡•¬¥˜ÍÁ••¥Ì¥¸Ñ…É•Ðé½¹”€¡É••¸¤(€€€€€€€€€€€€€€€¥˜€¡ÕÉÉ•¹ÑMÁ••€ðôÕÁÁ•ÉMÁ••€˜˜ÕÉÉ•¹ÑMÁ••€øô±½Ý•ÉMÁ••¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€¼¼¡•¬¥˜ÍÁ••¥Ì±½Í”Ñ¼Ñ…É•Ðé½¹”€¡½É…¹”¤(€€€€€€€€€€€€€€€•±Í”¥˜€¡ÕÉÉ•¹ÑMÁ••€ðô€¡ÕÁÁ•ÉMÁ••€¬€À¸È¤€˜˜ÕÉÉ•¹ÑMÁ••€øô€¡±½Ý•ÉMÁ••€´€À¸È¤¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€¼¼MÁ••¥Ì½ÕÐ½˜É…¹”€¡É•¤(€€€€€€€€€€€€€€€•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€€¼¼UÍ”‘¥™™•É•¹Ðé½¹”¹…µ•Ì™½ÈÝ…±­¥¹œÙÌÉÕ¹¹¥¹œÝ½É­½ÕÑÌ(€€€€€€€€€€€‰½½°¥Í]…±­¥¹]½É­½ÕÐ€ôÁ•±½Ñ½¹!…¹‘±•È€˜˜Á•±½Ñ½¹!…¹‘±•È´ù¥Í]…±­¥¹]½É­½ÕÐ ¤ì((€€€€€€€€€€€ÍÝ¥Ñ €¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹Á…•}¥¹Ñ•¹Í¥Ñä¤ì(€€€€€€€€€€€…Í”€Àè(€€€€€€€€€€€€€€€€¼¼èM¡½ÉÐÑ¥±”Ù…±Õ”èA•±½Ñ½¸ÉÕ¹¹¥¹œ½Ý…±­¥¹œÁ…”Ñ…É•Ðé½¹”€‰I•½Ù•Éäˆ€¡¹½Ð€‰É•½Éˆ¤ìé½¹•Ìè€¡I•½Ù•Éä°…Íä°	É¥Í¬°5½‘•É…Ñ”°¡…±±•¹¥¹œ°Y•Éä!…É°5…à¤¸-••À¥ÐÍ¡½ÉÐì…‰‰É•Ù¥…Ñ¥½¹ÌÝ¥Ñ „‘½Ð¸(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰I•Œ¸ˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Äè(€€€€€€€€€€€€€€€€¼¼èM¡½ÉÐÑ¥±”Ù…±Õ”èA•±½Ñ½¸ÉÕ¹¹¥¹œ½Ý…±­¥¹œÁ…”Ñ…É•Ðé½¹”€¡I•½Ù•Éä°…Íä°	É¥Í¬°5½‘•É…Ñ”°¡…±±•¹¥¹œ°Y•Éä!…É°5…à¤¸-••À¥ÐÍ¡½ÉÐì…‰‰É•Ù¥…Ñ¥½¹ÌÝ¥Ñ „‘½Ð¸(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰…Íäˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Èè(€€€€€€€€€€€€€€€¥˜€¡¥Í]…±­¥¹]½É­½ÕÐ¤ì(€€€€€€€€€€€€€€€€€€€€¼¼èM¡½ÉÐÑ¥±”Ù…±Õ”èA•±½Ñ½¸ÉÕ¹¹¥¹œ½Ý…±­¥¹œÁ…”Ñ…É•Ðé½¹”€¡I•½Ù•Éä°…Íä°	É¥Í¬°5½‘•É…Ñ”°¡…±±•¹¥¹œ°Y•Éä!…É°5…à¤¸-••À¥ÐÍ¡½ÉÐì…‰‰É•Ù¥…Ñ¥½¹ÌÝ¥Ñ „‘½Ð¸(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰	É¥Í¬ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€¼¼èM¡½ÉÐÑ¥±”Ù…±Õ”èA•±½Ñ½¸ÉÕ¹¹¥¹œ½Ý…±­¥¹œÁ…”Ñ…É•Ðé½¹”€¡I•½Ù•Éä°…Íä°	É¥Í¬°5½‘•É…Ñ”°¡…±±•¹¥¹œ°Y•Éä!…É°5…à¤¸-••À¥ÐÍ¡½ÉÐì…‰‰É•Ù¥…Ñ¥½¹ÌÝ¥Ñ „‘½Ð¸(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5½‘•È¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Ìè(€€€€€€€€€€€€€€€¥˜€¡¥Í]…±­¥¹]½É­½ÕÐ¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰A½Ý•Èˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€¼¼èM¡½ÉÐÑ¥±”Ù…±Õ”èA•±½Ñ½¸ÉÕ¹¹¥¹œ½Ý…±­¥¹œÁ…”Ñ…É•Ðé½¹”€¡I•½Ù•Éä°…Íä°	É¥Í¬°5½‘•É…Ñ”°¡…±±•¹¥¹œ°Y•Éä!…É°5…à¤¸-••À¥ÐÍ¡½ÉÐì…‰‰É•Ù¥…Ñ¥½¹ÌÝ¥Ñ „‘½Ð¸(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰¡…±°¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Ðè(€€€€€€€€€€€€€€€¥˜€¡¥Í]…±­¥¹]½É­½ÕÐ¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5…àˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰!…Éˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Ôè(€€€€€€€€€€€€€€€€¼¼èM¡½ÉÐÑ¥±”Ù…±Õ”èA•±½Ñ½¸ÉÕ¹¹¥¹œ½Ý…±­¥¹œÁ…”Ñ…É•Ðé½¹”€¡I•½Ù•Éä°…Íä°	É¥Í¬°5½‘•É…Ñ”°¡…±±•¹¥¹œ°Y•Éä!…É°5…à¤¸-••À¥ÐÍ¡½ÉÐì…‰‰É•Ù¥…Ñ¥½¹ÌÝ¥Ñ „‘½Ð¸(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰X¹!…Éˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Øè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5…àˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€‘•™…Õ±Ðè(€€€€€€€€€€€€€€€€¼¼¹¼Á…”é½¹”¥¸Ñ¡¥ÌÉ½Ü€¡½È¹¼Ý½É­½ÕÐ±½…‘•¤è„‘…Í °±¥­”Ñ¡”½Ñ¡•ÈÝ½É­½ÕÐÑ¥±•Ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€¼¼¥¸½É‘•ÈÑ¼Í•”Ñ¡”Ñ…É•ÐÁ…”½˜„Á•±½Ñ½¸Ý½É­½ÕÐ•Ù•¸¥˜Ñ¡”ÍÁ••™½É”™½ÈÑÉ•…‘µ¥±°¥Ì‘¥Í…‰±•(€€€€€€€€€€€€€€€€¼¼„É½ÜÝ¥Ñ¡½ÕÐ„ÍÁ••Ñ…É•Ð­••ÁÌÑ¡”‘•™…Õ±Ð€´Äè„‘…Í ¥¹ÍÑ•…½˜…¸•µÁÑäÙ…±Õ”…¹€ˆ€´€ˆ(€€€€€€€€€€€€€€€½¹ÍÐÑÉ…¥¹É½ÜÁ…•I½Ü€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤ì(€€€€€€€€€€€€€€€¥˜€¡Á…•I½Ü¹ÍÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÍÁ••‘Q½A…”¡Á…•I½Ü¹ÍÁ••¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€¥˜€¡Á…•I½Ü¹±½Ý•É}ÍÁ••€ø€À€˜˜Á…•I½Ü¹ÕÁÁ•É}ÍÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑM•½¹‘1¥¹”  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€´ùÍÁ••‘Q½A…”¡Á…•I½Ü¹±½Ý•É}ÍÁ••¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ˆ€´€ˆ€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€´ùÍÁ••‘Q½A…”¡Á…•I½Ü¹ÕÁÁ•É}ÍÁ••¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}ÍÁ••´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘MÁ•• ¤¹Ù…±Õ” ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€€€€€½¹ÍÐ‰½½°ÑÉ•…‘µ¥±±}‘¥™™¥Õ±Ñå}…¥¹}½É}½™™Í•Ð€ô(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}‘¥™™¥Õ±Ñå}…¥¹}½É}½™™Í•Ð°(€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}‘¥™™¥Õ±Ñå}…¥¹}½É}½™™Í•Ð¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}ÍÁ••´ùÍ•ÑM•½¹‘1¥¹”¡ÑÉ•…‘µ¥±±‘©ÕÍÑµ•¹Ñ1¥¹” (€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ð ¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ñ=™™Í•Ð ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°ÑÉ•…‘µ¥±±}‘¥™™¥Õ±Ñå}…¥¹}½É}½™™Í•Ð°(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬€¡µ¥±•Ì€üE½É•ÁÁ±¥…Ñ¥½¸èéÑÉ…¹Í±…Ñ” ‰Í•ÑÑ¥¹ÌµÑ¥±•Ìˆ°€‰µÁ ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èE½É•ÁÁ±¥…Ñ¥½¸èéÑÉ…¹Í±…Ñ” ‰Í•ÑÑ¥¹ÌµÑ¥±•Ìˆ°€‰­´½ ˆ¤¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}¥¹±¥¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}¥¹±¥¹”´ùÍ•ÑM•½¹‘1¥¹”¡ÑÉ•…‘µ¥±±‘©ÕÍÑµ•¹Ñ1¥¹” (€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¥¹±¥¹…Ñ¥½¹¥™™¥Õ±Ð ¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¥¹±¥¹…Ñ¥½¹¥™™¥Õ±Ñ=™™Í•Ð ¤°ÑÉ•…‘µ¥±±}‘¥™™¥Õ±Ñå}…¥¹}½É}½™™Í•Ð°(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ”ˆ¤¤¤ì((€€€€€€€€€€€€¼¼½É¥¥¹…±±ä‰½É¸™½È€ŒÐÜÀ¸]¡•¸Ñ¡”ÑÉ•…‘µ¥±°É•…¡•ÌÑ¡”€ÀÍÁ••¥Ð•¹Ñ•ÉÌ¥¸Ñ¡”Á…ÕÍ”µ½‘”(€€€€€€€€€€€€¼¼Í¼Ñ¡¥Ì±½¥ŒÍ¡½Õ±…É”…‰½ÕÐÍå¹ŒÑ¡”ÑÉ•…‘µ¥±°ÍÑ…Ñ”Ñ¼Ñ¡”U$ÍÑ…Ñ”(€€€€€€€€€€€¥˜€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…ÕÑ½A…ÕÍ•]¡•¹MÁ••‘%Íi•É¼ ¤€˜˜(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ôô€À€˜˜Á…ÕÍ•€ôô™…±Í”€˜˜ÍÑ½ÁÁ•€ôô™…±Í”¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰…ÕÑ½A…ÕÍ•]¡•¹MÁ••‘%Íi•É¼„ˆ¤ì(€€€€€€€€€€€€€€€MÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ì(€€€€€€€€€€€ô•±Í”¥˜€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…ÕÑ½MÑ…ÉÑ]¡•¹MÁ••‘%ÍÉ•…Ñ•ÉQ¡•¹i•É¼ ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À€˜˜€¡Á…ÕÍ•€ôôÑÉÕ”ñðÍÑ½ÁÁ•€ôôÑÉÕ”¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰…ÕÑ½MÑ…ÉÑ]¡•¹MÁ••‘%ÍÉ•…Ñ•ÉQ¡•¹i•É¼„ˆ¤ì(€€€€€€€€€€€€€€€MÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôMQ%I1%5	H¤ì(€€€€€€€€€€€½‘½µ•Ñ•È´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€È¤¤ì(€€€€€€€€€€€ÍÑ•Á½Õ¹Ð€ô€ ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑ•Á½Õ¹Ð ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€¥˜€  ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€È¤(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€ ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬Á…•=É…Í   ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬Á…•=É…Í   ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡E=‰©•ÐèéÑÈ ‰5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á…•=É…Í   ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€€¼¼Ñ¡”ÍÑ…¥È±¥µ‰•È¡…Ì¹¼Ñ…É•ÐÁ…”èÝ¥Ñ¡½ÕÐÑ¡¥ÌÑ¡”Ñ¥±”­•ÁÐ¥ÑÌ¥¹¥Ñ¥…°€ÀèÀÀ(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡¥¹±¥¹…Ñ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹µ…à ¤°€˜œ°€Ä¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÍÑ•Á½Õ¹Ð´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡ÍÑ…¥É±¥µ‰•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑ•Á½Õ¹Ð ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì((€€€€€€€€€€€€€€€€€€€¼¼¥˜Ñ¡•É”¥Ì¹¼ÑÉ…¥¹¥¹œÁÉ½É…´°Ñ¡”½±½È¥Ì‰…Í•½¸ÁÉ•Í•ÑÌ(€€€€€€€€€€€¥˜€ …ÑÉ…¥¹AÉ½É…´ñðÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÍÁ••€ôô€´ÄñðÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€ôô€´Ä¤ì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ä¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÀ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÄ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÈ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÌ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÐ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€¼¼I½Õ¹ÍÁ••‘ÌÑ¼€Ä‘•¥µ…°Á±…”‰•™½É”½µÁ…É¥Í½¸Ñ¼…Ù½¥½Ù•É±äÍÑÉ¥Ðµ…Ñ¡¥¹œ(€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹ÑMÁ••€ôÉ½Õ¹¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨€ÄÀ¸À¤€¼€ÄÀ¸Àì(€€€€€€€€€€€€€€€‘½Õ‰±”ÕÁÁ•ÉMÁ••€ôÉ½Õ¹¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€¨€ÄÀ¸À¤€¼€ÄÀ¸Àì(€€€€€€€€€€€€€€€‘½Õ‰±”±½Ý•ÉMÁ••€ôÉ½Õ¹¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}ÍÁ••€¨€ÄÀ¸À¤€¼€ÄÀ¸Àì((€€€€€€€€€€€€€€€€€€€€€€€¼¼¡•¬¥˜ÍÁ••¥Ì¥¸Ñ…É•Ðé½¹”€¡É••¸¤(€€€€€€€€€€€€€€€¥˜€¡ÕÉÉ•¹ÑMÁ••€ðôÕÁÁ•ÉMÁ••€˜˜ÕÉÉ•¹ÑMÁ••€øô±½Ý•ÉMÁ••¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€¼¼¡•¬¥˜ÍÁ••¥Ì±½Í”Ñ¼Ñ…É•Ðé½¹”€¡½É…¹”¤(€€€€€€€€€€€€€€€•±Í”¥˜€¡ÕÉÉ•¹ÑMÁ••€ðô€¡ÕÁÁ•ÉMÁ••€¬€À¸È¤€˜˜ÕÉÉ•¹ÑMÁ••€øô€¡±½Ý•ÉMÁ••€´€À¸È¤¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€¼¼MÁ••¥Ì½ÕÐ½˜É…¹”€¡É•¤(€€€€€€€€€€€€€€€•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€ÍÝ¥Ñ €¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹Á…•}¥¹Ñ•¹Í¥Ñä¤ì(€€€€€€€€€€€…Í”€Àè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰I•Œ¸ˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Äè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰…Íäˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Èè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5½‘•È¸ˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Ìè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰¡…±°¸ˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Ðè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰!…Éˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Ôè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰X¹!…Éˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€…Í”€Øè(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5…àˆ¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€‘•™…Õ±Ðè(€€€€€€€€€€€€€€€€¼¼¹¼Á…”é½¹”¥¸Ñ¡¥ÌÉ½Ü€¡½È¹¼Ý½É­½ÕÐ±½…‘•¤(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì((€€€€€€€€€€€‰½½°Á•±½Ñ½¹…‘•¹”€ô(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé‰¥­•}…‘•¹•}Í•¹Í½È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}‰¥­•}…‘•¹•}Í•¹Í½È¤¹Ñ½	½½° ¤ì((€€€€€€€€€€€¥˜€ …Á•±½Ñ½¹…‘•¹”¤ì(€€€€€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡¥¹±¥¹…Ñ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹µ…à ¤°€˜œ°€Ä¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù•áÑ•É¹…±%¹±¥¹…Ñ¥½¸ ¤¤(€€€€€€€€€€€€€€€•áÑ%¹±¥¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù•áÑ•É¹…±%¹±¥¹…Ñ¥½¸ ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€€€€€‘½Õ‰±”•±¥Ñ•}É¥é•É}…¥¸€ô(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé•±¥Ñ•}É¥é•É}…¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}•±¥Ñ•}É¥é•É}…¥¸¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€•É5½‘”´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèééÝ¥™Ñ}•Éœ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}éÝ¥™Ñ}•Éœ¤¹Ñ½	½½° ¤€ü€ˆŒÀÀàÀÀÀˆ€èˆŒáÀÀÀÀˆ¤ì(€€€€€€€€€€€€(€€€€€€€€€€€€¼¼UÁ‘…Ñ”…ÕÑ½µ…Ñ¥ŒÙ¥ÉÑÕ…°Í¡¥™Ñ¥¹œÑ¥±”½±½ÉÌ‰…Í•½¸…Ñ¥Ù”ÁÉ½™¥±”(€€€€€€€€€€€¥¹ÐÕÉÉ•¹ÑAÉ½™¥±”€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…ÕÑ½µ…Ñ¥}Ù¥ÉÑÕ…±}Í¡¥™Ñ¥¹}ÁÉ½™¥±”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…ÕÑ½µ…Ñ¥}Ù¥ÉÑÕ…±}Í¡¥™Ñ¥¹}ÁÉ½™¥±”¤¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€…ÕÑ½Y¥ÉÑÕ…±M¡¥™Ñ¥¹ÉÕ¥Í”´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡ÕÉÉ•¹ÑAÉ½™¥±”€ôô€À€üEMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€…ÕÑ½Y¥ÉÑÕ…±M¡¥™Ñ¥¹±¥µˆ´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡ÕÉÉ•¹ÑAÉ½™¥±”€ôô€Ä€üEMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€…ÕÑ½Y¥ÉÑÕ…±M¡¥™Ñ¥¹MÁÉ¥¹Ð´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡ÕÉÉ•¹ÑAÉ½™¥±”€ôô€È€üEMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì((€€€€€€€€€€€€¼¼UÁ‘…Ñ”Á½Ý•È…Ù•É…¥¹œÑ¥±”Ñ•áÐ…¹½±½È‰…Í•½¸…Ñ¥Ù”µ½‘”(€€€€€€€€€€€‰½½°Á½Ý•ÈÍÌ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ½Ý•É}…Ù|ÍÌ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á½Ý•É}…Ù|ÍÌ¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€‰½½°Á½Ý•ÈÕÌ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ½Ý•É}…Ù|ÕÌ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á½Ý•É}…Ù|ÕÌ¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€¥˜€ …Á½Ý•ÈÍÌ€˜˜€…Á½Ý•ÈÕÌ¤ì(€€€€€€€€€€€€€€€Á½Ý•ÉÙœ´ùÍ•Ñ1…É•	ÕÑÑ½¹1…‰•°¡ÑÈ ‰=™˜ˆ¤¤ì(€€€€€€€€€€€€€€€Á½Ý•ÉÙœ´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•äˆ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡Á½Ý•ÈÍÌ¤ì(€€€€€€€€€€€€€€€Á½Ý•ÉÙœ´ùÍ•Ñ1…É•	ÕÑÑ½¹1…‰•°¡ÑÈ ˆÍÌ…Ùœˆ¤¤ì(€€€€€€€€€€€€€€€Á½Ý•ÉÙœ´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Á½Ý•ÉÙœ´ùÍ•Ñ1…É•	ÕÑÑ½¹1…‰•°¡ÑÈ ˆÕÌ…Ùœˆ¤¤ì(€€€€€€€€€€€€€€€Á½Ý•ÉÙœ´ùÍ•Ñ1…É•	ÕÑÑ½¹½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‰±Õ”ˆ¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€•áÑ%¹±¥¹”´ùÍ•ÑM•½¹‘1¥¹”¡ÑÈ ‰…¥¸è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡•±¥Ñ•}É¥é•É}…¥¸°€˜œ°€Ä¤¤ì(€€€€€€€€€€€½‘½µ•Ñ•È´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€È¤¤ì(€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}…‘•¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘…‘•¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”É…Ý%¹±¥¹…Ñ¥½¸€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘%¹±¥¹…Ñ¥½¸ ¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}¥¹±¥¹”´ùÍ•ÑY…±Õ”¡É…Ý%¹±¥¹…Ñ¥½¸€„ô€´ÄÀÀ€üEMÑÉ¥¹œèé¹Õµ‰•È¡É…Ý%¹±¥¹…Ñ¥½¸°€˜œ°€Ä¤€èEMÑÉ¥¹1¥Ñ•É…° ‰8½ˆ¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}¥¹±¥¹”´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ù¥ÍMÑ…ÉÑ• ¤€˜˜ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€„ô€À¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€ÑÈ ˆ”Ä”É\ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ˆ¬ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€Ñ¡¥Ì´ùÉ•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€ÕÁ‘…Ñ••…ÉÍY…±Õ” ¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÉ•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ù¥ÍMÑ…ÉÑ• ¤€˜˜ÑÉ…¥¹AÉ½É…´´ùÉ•Í¥ÍÑ…¹•=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€„ô€À¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ”Ä”Èˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÉ•Í¥ÍÑ…¹•=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ˆ¬ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÉ•Í¥ÍÑ…¹•=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€¼¼Ñ¡”‘¥™™¥Õ±Ñä…¥¸Ñ¡…ÐÑ¡”€¬…¹€´‰ÕÑÑ½¹Ì½˜Ñ¡”Ñ¥±”¡…¹”€¡‰¥­”èé¡…¹•I•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡ÅI½Õ¹¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ð ¤€¨€ÄÀÀ¸À¤¤€¬E1…Ñ¥¸Å¡…È œ”œ¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€€¼¼‘•É••Ì™É½´•Ù•ÉäÍÑ••É¥¹œÍ½ÕÉ”€¡±¥Ñ”MÑ•Éé¼°±¥Ñ”I¥é•È°QÉ¥áÑ•È¤ìÑ¡”‘•É•”Í¥¸…Ì(€€€€€€€€€€€€¼¼E¡…È°Í¼Ñ¡”Í½ÕÉ”ÍÑ…åÌM%$(€€€€€€€€€€€Ñ¡¥Ì´ùÍÑ••É¥¹¹±”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑ••É¥¹¹±” ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€E¡…È ÁàÀÁÀ¤¤ì((€€€€€€€€€€€¥˜€¡ÕÁ‘…Ñ•Q…É•ÑA½Ý•É=Ù•ÉÉ¥‘” ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÕÍ¥¹œÑ…É•ÐÁ½Ý•ÈÑ¥±”™½ÈIÝ½É­½ÕÐµ…¹Õ…±±äˆ¤ì(€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€´ù¡…¹•A½Ý•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤¤ì((€€€€€€€€€€€€€€€Ù¥ÉÑÕ…±‰¥­”€©Ù¥ÉÑÕ…±	¥­”€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùY¥ÉÑÕ…±	¥­” ¤ì(€€€€€€€€€€€€€€€¥˜€ …µ}½Ù•ÉÉ¥‘•A½Ý•É]…É¹•€˜˜(€€€€€€€€€€€€€€€€€€€‰¥­”èéÑ…É•ÑA½Ý•É=Ù•ÉÉ¥‘•ÍáÑ•É¹…±ÁÀ (€€€€€€€€€€€€€€€€€€€€€€€Ù¥ÉÑÕ…±	¥­”€üÙ¥ÉÑÕ…±	¥­”´ùÝ¡•¹1…ÍÑQ5MÉ…µ•I••¥Ù• ¤€è€À°(€€€€€€€€€€€€€€€€€€€€€€€E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ5M•ÍM¥¹•Á½  ¤°(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèééÝ¥™Ñ}•Éœ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}éÝ¥™Ñ}•Éœ¤¹Ñ½	½½° ¤°(€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…ÕÑ½I•Í¥ÍÑ…¹” ¤¤¤ì(€€€€€€€€€€€€€€€€€€€µ}½Ù•ÉÉ¥‘•A½Ý•É]…É¹•€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ…É•ÐÁ½Ý•ÈÑ¥±”¥Ì½Ù•ÉÉ¥‘¥¹œÑ¡”•áÑ•É¹…°…ÁÀ½µµ…¹‘Ìˆ¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰EhÑ…É•ÐÁ½Ý•È¥Ì½Ù•ÉÉ¥‘¥¹œÑ¡”…ÁÀÌ½µµ…¹‘Ì¸A…ÕÍ”Eh…¹É•ÍÕµ”¥ÐÑ¼¥Ù”½¹ÑÉ½°‰…¬Ñ¼Ñ¡”…ÁÀ¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€Á…”€ô€ÄÀÀÀÀ€¼€  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤¤ì(€€€€€€€€€€€€€€€¥˜€¡Á…”€ð€À¤ì(€€€€€€€€€€€€€€€€€€€Á…”€ô€Àì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì((€€€€€€€€€€€€€€€Á…”€ô€Àì(€€€€€€€€€€€ô((€€€€€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…ÉÌ ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ…•}±…ÍÐÔÀÁ´´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑA…”ÔÀÁ´ ¤¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬Á…•=É…Í   ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬Á…•=É…Í   ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡E=‰©•ÐèéÑÈ ‰5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á…•=É…Í   ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€€¼¼¹½Ñ¡¥¹œÉ•ÅÕ•ÍÑ•å•Ð€¡ÍÁ••€À¤¥Ù•Ì„€ÀèÀÀÁ…”è„‘…Í °±¥­”Ñ¡”ÑÉ•…‘µ¥±°Ñ…É•ÐÁ…”(€€€€€€€€€€€¥˜€  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘MÁ•• ¤¹Ù…±Õ” ¤€ø€À¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€€¼¼A½Ý•Èµé½¹”Ý…ÑÐÉ…¹•Ì‰•±½¹œÑ¼‰¥­•Ì°¹½ÐÑ¼A•±½Ñ½¸É½Ý¥¹œ•™™½ÉÐÕ•Ì¸(€€€€€€€€€€€¥˜€ …Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•½¹‘1¥¹” ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€¼¼„É½ÜÝ¥Ñ¡½ÕÐ„Á…”É…¹”­••ÁÌÑ¡”‘•™…Õ±Ð€´Äè¹¼€ˆ€´€ˆÕ¹‘•ÈÑ¡”Ù…±Õ”(€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}ÍÁ••€ø€À€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑM•½¹‘1¥¹”  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€´ùÍÁ••‘Q½A…”¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}ÍÁ••¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ˆ€´€ˆ€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€´ùÍÁ••‘Q½A…”¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€¥˜€  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘…‘•¹” ¤¹Ù…±Õ” ¤€ø€À¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ðôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€˜˜(€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€øôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}ÍÁ••¤ì(€€€€€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ðô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}ÍÁ••€¬€À¸È¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€øô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}ÍÁ••€´€À¸È¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ÍÝ¥Ñ €¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹Á…•}¥¹Ñ•¹Í¥Ñä¤ì(€€€€€€€€€€€€€€€…Í”€Àè(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰I•Œ¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€…Í”€Äè(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰…Íäˆ¤¤ì(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€…Í”€Èè(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5½‘•È¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€…Í”€Ìè(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰¡…±°¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€…Í”€Ðè(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡ÑÈ ‰5…àˆ¤¤ì(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€‘•™…Õ±Ðè(€€€€€€€€€€€€€€€€€€€€¼¼¹¼Á…”é½¹”¥¸Ñ¡¥ÌÉ½Ü€¡½È¹¼Ý½É­½ÕÐ±½…‘•¤(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€¼¼½¸Ð­••ÀÍ¡½Ý¥¹œÑ¡”ÁÉ•Ù¥½ÕÌA•±½Ñ½¸Õ”…™Ñ•È¥ÑÌÝ½É­½ÕÐ•¹‘Ì¸(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€½‘½µ•Ñ•È´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨€ÄÀÀÀ¸À°€˜œ°€À¤¤ì(€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ô€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Ñ½Ñ…±MÑÉ½­•Ì€ô€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í½Õ¹Ð ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€…ÙMÑÉ½­•ÍI…Ñ”€ô€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤ì(€€€€€€€€€€€µ…áMÑÉ½­•ÍI…Ñ”€ô€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹µ…à ¤ì(€€€€€€€€€€€…ÙMÑÉ½­•Í1•¹Ñ €ô€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í1•¹Ñ  ¤¹…Ù•É…” ¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÍÑÉ½­•Í½Õ¹Ð´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í½Õ¹Ð ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÍÑÉ½­•Í1•¹Ñ ´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í1•¹Ñ  ¤¹Ù…±Õ” ¤°€˜œ°€È¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}ÍÁ••´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘MÁ•• ¤¹Ù…±Õ” ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}…‘•¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘…‘•¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ù¥ÍMÑ…ÉÑ• ¤€˜˜ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€„ô€À¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€ÑÈ ˆ”Ä”É\ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ˆ¬ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡ÑÉ…¥¹AÉ½É…´´ùÁ½Ý•É=™™Í•Ñ½ÉQÉ…¥¹¥¹AÉ½É…´ ¤¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á½Ý•È´ùÍ•ÑM•½¹‘1¥¹”¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€Ñ¡¥Ì´ùÉ•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÉ•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€¼¼Ñ¡”‘¥™™¥Õ±Ñä…¥¸Ñ¡…ÐÑ¡”€¬…¹€´‰ÕÑÑ½¹Ì½˜Ñ¡”Ñ¥±”¡…¹”€¡É½Ý•Èèé¡…¹•I•Í¥ÍÑ…¹”¤(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡ÅI½Õ¹¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ð ¤€¨€ÄÀÀ¸À¤¤€¬E1…Ñ¥¸Å¡…È œ”œ¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÍÑÉ½­•Í1•¹Ñ ´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í1•¹Ñ  ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í1•¹Ñ  ¤¹µ…à ¤°€˜œ°€Ä¤¤ì((€€€€€€€€€€€€¼¼¥˜Ñ¡•É”¥Ì¹¼ÑÉ…¥¹¥¹œÁÉ½É…´°Ñ¡”½±½È¥Ì‰…Í•½¸ÁÉ•Í•ÑÌ(€€€€€€€€€€€¥˜€ …ÑÉ…¥¹AÉ½É…´ñðÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÍÁ••€ôô€´Ä¤ì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€à¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÀ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÄ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÈ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÌ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ð€ÄÐ¤ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€ÍÁ••´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑA…•Y…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô)U5AI=A¤ì(€€€€€€€€€€€€€€€½‘½µ•Ñ•È´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€È¤¤ì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€€€€€€€€€Á…”€ô€ÄÀÀÀÀ€¼€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡Á…”€ð€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€Á…”€ô€Àì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô•±Í”ì((€€€€€€€€€€€€€€€€€€€Á…”€ô€Àì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ÍÑ•Á½Õ¹Ð€ô€ ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù)ÕµÁÍ½Õ¹Ð¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù)ÕµÁÍM•ÅÕ•¹”¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€¥˜€  ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€È¤(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€€€€€ ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬Á…•=É…Í   ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤€¬(€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬Á…•=É…Í   ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡E=‰©•ÐèéÑÈ ‰5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á…•=É…Í   ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€€€€€€¼¼Ñ¡”©ÕµÀÉ½Á”¡…Ì¹¼Ñ…É•ÐÁ…”½Èé½¹”èÝ¥Ñ¡½ÕÐÑ¡¥ÌÑ¡”Ñ¥±•Ì­•ÁÐÑ¡•¥È¥¹¥Ñ¥…°€ÀèÀÀ…¹€Ä(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡¥¹±¥¹…Ñ¥½¸°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” ˆˆ¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÍÑ•Á½Õ¹Ð´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÍÑ•Á½Õ¹Ð°€˜œ°€À¤¤ì((€€€€€€€€€€€€€€€€¼¼M•ÅÕ•¹”½˜©ÕµÁÌÉ•Í•ÑÑ•…¹¹Õµ‰•È½˜©ÕµÁÌ€ø€À°Í¼¤¡…Ù”Ñ¼ÍÑ…ÉÐ„¹•Ü±…À(€€€€€€€€€€€€€€€¥˜¡¥¹±¥¹…Ñ¥½¸€ôô€À€˜˜€ ¡©ÕµÁÉ½Á”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù)ÕµÁÍ½Õ¹Ð¹±…ÁY…±Õ” ¤€ø€À¤(€€€€€€€€€€€€€€€€€€€±…ÁQÉ¥•È€ôÑÉÕ”ì((€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì((€€€€€€€€€€€¥˜€  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€È¤(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ…”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬Á…•=É…Í   ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬Á…•=É…Í   ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑY…±Õ”¡Á…•=É…Í   ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù…Ù}Á…”´ùÍ•ÑM•½¹‘1¥¹”¡E=‰©•ÐèéÑÈ ‰5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á…•=É…Í   ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¤¤ì(€€€€€€€€€€€€¼¼Ñ¡”•±±¥ÁÑ¥…°¡…Ì¹¼Ñ…É•ÐÁ…”èÝ¥Ñ¡½ÕÐÑ¡¥ÌÑ¡”Ñ¥±”­•ÁÐ¥ÑÌ¥¹¥Ñ¥…°€ÀèÀÀ(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á…”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œ¡E¡…È ÁàÈÀÄÌ¤¤¤ì(€€€€€€€€€€€½‘½µ•Ñ•È´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€È¤¤ì(€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ô€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÉ•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€¼¼Ñ¡”‘¥™™¥Õ±ÑäÍ•Ð‰äÑ¡”€¬…¹€´‰ÕÑÑ½¹Ì½˜Ñ¡”Ñ¥±”ì•±±¥ÁÑ¥…°èé¡…¹•I•Í¥ÍÑ…¹”‘½•Ì¹½Ð…ÁÁ±ä¥Ð°(€€€€€€€€€€€€¼¼½¹±ä‘É¥Ù•ÉÌÑ¡…ÐÉ•…‘¥™™¥Õ±Ð ¤‘¼(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡ÅI½Õ¹¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘¥™™¥Õ±Ð ¤€¨€ÄÀÀ¸À¤¤€¬E1…Ñ¥¸Å¡…È œ”œ¤¤ì(€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡¥¹±¥¹…Ñ¥½¸°€˜œ°€Ä¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹µ…à ¤°€˜œ°€Ä¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ù•…ÉÌ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•…ÉÌ ¤¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}ÍÁ••´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘MÁ•• ¤¹Ù…±Õ” ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤ì((€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}…‘•¹”´ùÍ•ÑY…±Õ” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘…‘•¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€ô((€€€€€€€€¼¼½µµ½¸•±•Ù…Ñ¥½¸…¹¹•…Ñ¥Ù”•±•Ù…Ñ¥½¸¡…¹‘±¥¹œ™½È…±°‘•Ù¥”ÑåÁ•Ì(€€€€€€€€¼¼9•…Ñ¥Ù”•±•Ù…Ñ¥½¸…¥¸€¡‘•Í•¹Ð¤(€€€€€€€Ñ¡¥Ì´ù¹•…Ñ¥Ù•}¥¹±¥¹…Ñ¥½¸´ùÍ•ÑY…±Õ” (€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¹•…Ñ¥Ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€¡µ¥±•Ì€ü€À€è€Ä¤¤¤ì(€€€€€€€€¼¼¡•¬¥˜ÍÁ••…¹¥¹±¥¹…Ñ¥½¸…É”¹½Ðé•É¼‰•™½É”Í¡½Ý¥¹œÉ…Ñ”(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À€˜˜(€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€ð€À¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¹•…Ñ¥Ù•}¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¹•…Ñ¥Ù•±•Ù…Ñ¥½¹…¥¸ ¤¹É…Ñ”ÅÌ ¤€¨€ØÀ¸À€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€¡µ¥±•Ì€ü€À€è€Ä¤¤€¬(€€€€€€€€€€€€€€€ÑÈ ˆ€½µ¥¸ˆ¤¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Ñ¡¥Ì´ù¹•…Ñ¥Ù•}¥¹±¥¹…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” ˆˆ¤ì(€€€€€€€ô((€€€€€€€€¼¼±•Ù…Ñ¥½¸…¥¸€¡…Í•¹Ð¤(€€€€€€€•±•Ù…Ñ¥½¸´ùÍ•ÑY…±Õ” (€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤€¨µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€¡µ¥±•Ì€ü€À€è€Ä¤¤¤ì(€€€€€€€€¼¼¡•¬¥˜ÍÁ••…¹¥¹±¥¹…Ñ¥½¸…É”¹½Ðé•É¼‰•™½É”Í¡½Ý¥¹œÉ…Ñ”(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À€˜˜(€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€ø€À¤ì(€€€€€€€€€€€•±•Ù…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹É…Ñ”ÅÌ ¤€¨€ØÀ¸À€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€¡µ¥±•Ì€ü€À€è€Ä¤¤€¬(€€€€€€€€€€€€€€€ÑÈ ˆ€½µ¥¸ˆ¤¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€•±•Ù…Ñ¥½¸´ùÍ•ÑM•½¹‘1¥¹” ˆˆ¤ì(€€€€€€€ô((€€€€€€€Ý…ÑÐ´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€E=‰©•ÐèéÑÈ ‰Yè€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹µ…à ¤°€˜œ°€À¤¤ì((€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€¥¹Ðá}Ð±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”ì(€€€€€€€€€€€¥¹Ðá}ÐÕÁÁ•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”ì(€€€€€€€€€€€‘½Õ‰±”±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}Ñ½}‰¥­•}É•Í¥ÍÑ…¹”€ô€Àì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}Ñ½}‰¥­•}É•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹Q½	¥­•I•Í¥ÍÑ…¹”¡±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤(€€€€€€€€€€€€€€€±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}Ñ½}‰¥­•}É•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹Q½	¥­•I•Í¥ÍÑ…¹”¡±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤(€€€€€€€€€€€€€€€±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}Ñ½}‰¥­•}É•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€ ¡•±±¥ÁÑ¥…°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€´ùÁ•±½Ñ½¹Q½±±¥ÁÑ¥…±I•Í¥ÍÑ…¹”¡±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤ì((€€€€€€€€€€€¥˜€¡±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹” (€€€€€€€€€€€€€€€€€€€ÑÈ ‰5%8è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡ÕÁÁ•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑM•½¹‘1¥¹”¡E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}½±½É}•¹…‰±•°(€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}½±½É}•¹…‰±•¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€¥˜€¡±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”€ôô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡É•Í¥ÍÑ…¹”€ð±½Ý•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹•}Ñ½}‰¥­•}É•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€€€€€€€€€€¼¼Ý”¹••Ñ¼½µÁ…É”Ñ¡”É•…°É•Í¥ÍÑ…¹”…¹¹½ÐÑ¡”Á•±½Ñ½¸É•Í¥ÍÑ…¹”‰•…ÕÍ”µ½ÍÐ½˜Ñ¡”‰¥­•Ì(€€€€€€€€€€€€€€€€€€€€¼¼¡…Ù”„€ÄèÌ½¹Ù•ÉÍ¥½¸Í¼Ñ¡¥Ì½µÁ…É”Ý¥±°‰”…±Ý…åÌÑÉÕ”•Ù•¸¥˜Ñ¡”…ÑÕ…°É•Í¥ÍÑ…¹”¥ÌÑ¡”(€€€€€€€€€€€€€€€€€€€€¼¼Í…µ”€ŒÄØÀà(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€  ¡¥¹Ðá}Ð¥ÅI½Õ¹¡Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤¤€ðôÕÁÁ•É}É•ÅÕ•ÍÑ•‘}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€¥¹ÐÄÙ}Ð±½Ý•É}…‘•¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½Ý•É}…‘•¹”ì(€€€€€€€€€€€¥¹ÐÄÙ}ÐÕÁÁ•É}…‘•¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹ÕÁÁ•É}…‘•¹”ì(€€€€€€€€€€€¥˜€¡±½Ý•É}…‘•¹”€„ô€´Ä¤ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}…‘•¹”´ùÍ•ÑM•½¹‘1¥¹”¡ÑÈ ‰5%8è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡±½Ý•É}…‘•¹”°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡ÕÁÁ•É}…‘•¹”°€˜œ°€À¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Ñ¡¥Ì´ùÑ…É•Ñ}…‘•¹”´ùÍ•ÑM•½¹‘1¥¹”¡E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}…‘•¹•}½±½É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}…‘•¹•}½±½É}•¹…‰±•¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€¥˜€¡±½Ý•É}…‘•¹”€ôô€´Ä¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ù…‘•¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡…‘•¹”€ð±½Ý•É}…‘•¹”¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ù…‘•¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡…‘•¹”€ðôÕÁÁ•É}…‘•¹”¤ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ù…‘•¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì´ù…‘•¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€‘½Õ‰±”™ÑÁA•ÉŒ€ô€Àì(€€€€€€€EMÑÉ¥¹œ™ÑÁ5¥¹\€ôEMÑÉ¥¹1¥Ñ•É…° ˆÀˆ¤ì(€€€€€€€EMÑÉ¥¹œ™ÑÁ5…á\€ôEMÑÉ¥¹1¥Ñ•É…° ˆÀˆ¤ì(€€€€€€€‘½Õ‰±”É•ÅÕ•ÍÑ•‘A•ÉŒ€ô€Àì(€€€€€€€‘½Õ‰±”É•ÅÕ•ÍÑ•‘i½¹”€ô€Äì(€€€€€€€EMÑÉ¥¹œÉ•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹1¥Ñ•É…° ˆÀˆ¤ì(€€€€€€€EMÑÉ¥¹œÉ•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹1¥Ñ•É…° ˆÀˆ¤ì((€€€€€€€¥˜€¡™ÑÁM•ÑÑ¥¹œ€ø€À¤ì(€€€€€€€€€€€™ÑÁA•ÉŒ€ô€¡Ý…ÑÑÌ€¼™ÑÁM•ÑÑ¥¹œ¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘A•ÉŒ€ô(€€€€€€€€€€€€€€€€€€€€  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤€¼™ÑÁM•ÑÑ¥¹œ¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘A•ÉŒ€ô(€€€€€€€€€€€€€€€€€€€€  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤€¼™ÑÁM•ÑÑ¥¹œ¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€ô(€€€€€€€ô(€€€€€€€¥˜€¡™ÑÁA•ÉŒ€ð€ÔØ¤ì(€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È À°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÔÔ°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Äì(€€€€€€€€€€€™ÑÁi½¹”€¬ô€¡™ÑÁA•ÉŒ€¼€ÔØ¤ì(€€€€€€€€€€€¥˜€¡™ÑÁi½¹”€øô€Ä¸äÔ¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ä¸äì(€€€€€€€€€€€ô(€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÜØ¤ì((€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÔÔ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÜÔ°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Èì(€€€€€€€€€€€™ÑÁi½¹”€¬ô€ ¡™ÑÁA•ÉŒ€´€ÔØ¤€¼€ÈÀ¤ì(€€€€€€€€€€€¥˜€¡™ÑÁi½¹”€øô€È¸äÔ¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€È¸äì(€€€€€€€€€€€ô(€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€äÄ¤ì((€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÜÔ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€À¸äÀ°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Ìì(€€€€€€€€€€€™ÑÁi½¹”€¬ô€ ¡™ÑÁA•ÉŒ€´€ÜØ¤€¼€ÄÔ¤ì(€€€€€€€€€€€¥˜€¡™ÑÁi½¹”€øô€Ì¸äÔ¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ì¸äì(€€€€€€€€€€€ô(€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÀØ¤ì((€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€À¸äÀ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÀÔ°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Ðì(€€€€€€€€€€€™ÑÁi½¹”€¬ô€ ¡™ÑÁA•ÉŒ€´€äÄ¤€¼€ÄÔ¤ì(€€€€€€€€€€€¥˜€¡™ÑÁi½¹”€øô€Ð¸äÔ¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ð¸äì(€€€€€€€€€€€ô(€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÈÄ¤ì((€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÀÔ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÈÀ°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Ôì(€€€€€€€€€€€™ÑÁi½¹”€¬ô€ ¡™ÑÁA•ÉŒ€´€ÄÀØ¤€¼€ÄÔ¤ì(€€€€€€€€€€€¥˜€¡™ÑÁi½¹”€øô€Ô¸äÔ¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ô¸äì(€€€€€€€€€€€ô(€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡™ÑÁA•ÉŒ€ð€ÄÔÄ¤ì((€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÈÀ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÔÀ°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Øì(€€€€€€€€€€€™ÑÁi½¹”€¬ô€ ¡™ÑÁA•ÉŒ€´€ÄÈÄ¤€¼€ÌÀ¤ì(€€€€€€€€€€€¥˜€¡™ÑÁi½¹”€øô€Ø¸äÔ¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€™ÑÁi½¹”€ô€Ø¸äì(€€€€€€€€€€€ô(€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€ô•±Í”ì((€€€€€€€€€€€™ÑÁ5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÔÀ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€™ÑÁ5…á\€ôEMÑÉ¥¹1¥Ñ•É…° ‹Š"xˆ¤ì(€€€€€€€€€€€™ÑÁi½¹”€ô€Üì((€€€€€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€Í•Ñ]…ÑÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€ô(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•ÑA½Ý•Éi½¹”¡™ÑÁi½¹”¤ì(€€€€€€€™ÑÀ´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁi½¹”°€˜œ°€Ä¤¤ì(€€€€€€€™ÑÀ´ùÍ•ÑM•½¹‘1¥¹”¡™ÑÁ5¥¹\€¬EMÑÉ¥¹1¥Ñ•É…° ˆ´ˆ¤€¬™ÑÁ5…á\€¬ÑÈ ‰\€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁA•ÉŒ°€˜œ°€À¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ”ˆ¤¤ì((€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€ð€ÔØ¤ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È À°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÔÔ°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Äì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€¬ô€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€¼€ÔØ¤ì(€€€€€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘i½¹”€øô€È¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ä¸ääääì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€ð€ÜØ¤ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÔÔ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÜÔ°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Èì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€¬ô€ ¡É•ÅÕ•ÍÑ•‘A•ÉŒ€´€ÔØ¤€¼€ÈÀ¤ì(€€€€€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘i½¹”€øô€Ì¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€È¸ääääì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥µ•É••¸ˆ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€ð€äÄ¤ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€À¸ÜÔ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€À¸äÀ°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ìì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€¬ô€ ¡É•ÅÕ•ÍÑ•‘A•ÉŒ€´€ÜØ¤€¼€ÄÔ¤ì(€€€€€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘i½¹”€øô€Ð¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ì¸ääääì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½±ˆ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€ð€ÄÀØ¤ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€À¸äÀ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÀÔ°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ðì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€¬ô€ ¡É•ÅÕ•ÍÑ•‘A•ÉŒ€´€äÄ¤€¼€ÄÔ¤ì(€€€€€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘i½¹”€øô€Ô¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ð¸ääääì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€ð€ÄÈÄ¤ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÀÔ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÈÀ°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ôì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€¬ô€ ¡É•ÅÕ•ÍÑ•‘A•ÉŒ€´€ÄÀØ¤€¼€ÄÔ¤ì(€€€€€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘i½¹”€øô€Ø¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ô¸ääääì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰‘…É­½É…¹”ˆ¤¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡É•ÅÕ•ÍÑ•‘A•ÉŒ€ð€ÄÔÄ¤ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÈÀ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÔÀ°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Øì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€¬ô€ ¡É•ÅÕ•ÍÑ•‘A•ÉŒ€´€ÄÈÄ¤€¼€ÌÀ¤ì(€€€€€€€€€€€€€€€¥˜€¡É•ÅÕ•ÍÑ•‘i½¹”€øô€Ü¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Ø¸ääääì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹•É•ˆ¤¤ì(€€€€€€€€€€€ô•±Í”ì((€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5¥¹\€ôEMÑÉ¥¹œèé¹Õµ‰•È ¡™ÑÁM•ÑÑ¥¹œ€¨€Ä¸ÔÀ¤€¬€Ä°€˜œ°€À¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘5…á\€ôEMÑÉ¥¹1¥Ñ•É…° ‹Š"xˆ¤ì(€€€€€€€€€€€€€€€É•ÅÕ•ÍÑ•‘i½¹”€ô€Üì((€€€€€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•ÑQ…É•ÑA½Ý•Éi½¹”¡É•ÅÕ•ÍÑ•‘i½¹”¤ì(€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡É•ÅÕ•ÍÑ•‘i½¹”°€˜œ°€Ä¤¤ì(€€€€€€€€€€€Ñ…É•Ñ}é½¹”´ùÍ•ÑM•½¹‘1¥¹”¡É•ÅÕ•ÍÑ•‘5¥¹\€¬EMÑÉ¥¹1¥Ñ•É…° ˆ´ˆ¤€¬É•ÅÕ•ÍÑ•‘5…á\€¬ÑÈ ‰\€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡É•ÅÕ•ÍÑ•‘A•ÉŒ°€˜œ°€À¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ”ˆ¤¤ì(€€€€€€€ô((€€€€€€€EMÑÉ¥¹œhì(€€€€€€€‘½Õ‰±”µ…á!•…ÉÑI…Ñ”€ô¡•…ÉÑI…Ñ•5…à ¤ì(€€€€€€€‘½Õ‰±”Á•É!•…ÉÑI…Ñ”€ô€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€¨€ÄÀÀ¤€¼µ…á!•…ÉÑI…Ñ”ì(€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ!Ii½¹•¥ÍÁ±…ä€ô(€€€€€€€€€€€¥¹Ñ•ÉÁ½±…Ñ•‘!•…ÉÑi½¹”¡Á•É!•…ÉÑI…Ñ”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ð¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€‘½Õ‰±”¡ÉÕÉÉ•¹Ñi½¹•I…¹•5¥¸€ô€Àì(€€€€€€€‘½Õ‰±”¡ÉÕÉÉ•¹Ñi½¹•I…¹•5…à€ôµ…á!•…ÉÑI…Ñ”ì((€€€€€€€¥˜€¡Á•É!•…ÉÑI…Ñ”€ð(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Äì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€¬ô(€€€€€€€€€€€€€€€€¡Á•É!•…ÉÑI…Ñ”€¼(€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€¥˜€¡ÕÉÉ•¹Ñ!Ii½¹”€øô€È¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Ä¸ääääì(€€€€€€€€€€€ô(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5…à€ô(€€€€€€€€€€€€€€€€ ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€€ÄÀÀ¤€´(€€€€€€€€€€€€€€€€Äì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥¡ÑÍÑ••±‰±Õ”ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡Á•É!•…ÉÑI…Ñ”€ð(€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Èì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€¬ô(€€€€€€€€€€€€€€€€ ¡Á•É!•…ÉÑI…Ñ”€´(€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤¹Ñ½½Õ‰±” ¤¤€¼(€€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤¹Ñ½½Õ‰±” ¤€´(€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤¹Ñ½½Õ‰±” ¤¤¤ì(€€€€€€€€€€€¥˜€¡ÕÉÉ•¹Ñ!Ii½¹”€øô€Ì¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€È¸ääääì(€€€€€€€€€€€ô(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5¥¸€ô(€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€ÄÀÀì(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5…à€ô(€€€€€€€€€€€€€€€€ ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€€ÄÀÀ¤€´(€€€€€€€€€€€€€€€€Äì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡Á•É!•…ÉÑI…Ñ”€ð(€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Ìì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€¬ô(€€€€€€€€€€€€€€€€ ¡Á•É!•…ÉÑI…Ñ”€´(€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤¹Ñ½½Õ‰±” ¤¤€¼(€€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤¹Ñ½½Õ‰±” ¤€´(€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤¹Ñ½½Õ‰±” ¤¤¤ì(€€€€€€€€€€€¥˜€¡ÕÉÉ•¹Ñ!Ii½¹”€øô€Ð¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Ì¸ääääì(€€€€€€€€€€€ô(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5¥¸€ô(€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”È¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€ÄÀÀì(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5…à€ô(€€€€€€€€€€€€€€€€ ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€€ÄÀÀ¤€´(€€€€€€€€€€€€€€€€Äì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰å•±±½Üˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡Á•É!•…ÉÑI…Ñ”€ð(€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ð¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Ðì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€¬ô(€€€€€€€€€€€€€€€€ ¡Á•É!•…ÉÑI…Ñ”€´(€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤¹Ñ½½Õ‰±” ¤¤€¼(€€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ð¤¹Ñ½½Õ‰±” ¤€´(€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤¹Ñ½½Õ‰±” ¤¤¤ì(€€€€€€€€€€€¥˜€¡ÕÉÉ•¹Ñ!Ii½¹”€øô€Ô¤ì€¼¼‘½Õ‰±”ÁÉ•¥Í¥½¸½Õ±…ÕÍ”Õ¹Ý…¹Ñ•…ÁÁÉ½á¥µ…Ñ¥½¸(€€€€€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Ð¸ääääì(€€€€€€€€€€€ô(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5¥¸€ô(€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ì¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€ÄÀÀì(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5…à€ô(€€€€€€€€€€€€€€€€ ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ð¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€€ÄÀÀ¤€´(€€€€€€€€€€€€€€€€Äì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€ÕÉÉ•¹Ñ!Ii½¹”€ô€Ôì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€¡ÉÕÉÉ•¹Ñi½¹•I…¹•5¥¸€ô(€€€€€€€€€€€€€€€€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ð¤¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€µ…á!•…ÉÑI…Ñ”¤€¼(€€€€€€€€€€€€€€€€ÄÀÀì(€€€€€€€ô(€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ”¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤¤ì(€€€€€€€€¼¼Ý¡½±”‰•…ÑÌèÑ¡”é½¹”±¥µ¥ÑÌ…É”„Á•É•¹Ñ…”½˜Ñ¡”µ…à¡•…ÉÐÉ…Ñ”°½™Ñ•¸à¸Ô(€€€€€€€Á¥‘!H´ùÍ•ÑM•½¹‘1¥¹”¡ÑÈ ˆ”Ä‰Á´ˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡ÅI½Õ¹¡¡ÉÕÉÉ•¹Ñi½¹•I…¹•5¥¸¤¤€¬E1…Ñ¥¸Å¡…È œ´œ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡ÅI½Õ¹¡¡ÉÕÉÉ•¹Ñi½¹•I…¹•5…à¤¤¤¤ì(€€€€€€€ÍÝ¥Ñ €¡ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤ì(€€€€€€€…Í”€Ôè(€€€€€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ˆ¤¤ì(€€€€€€€€€€€‰É•…¬ì(€€€€€€€…Í”€Ðè(€€€€€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰½É…¹”ˆ¤¤ì(€€€€€€€€€€€‰É•…¬ì(€€€€€€€…Í”€Ìè(€€€€€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰å•±±½Üˆ¤¤ì(€€€€€€€€€€€‰É•…¬ì(€€€€€€€…Í”€Èè(€€€€€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰É••¸ˆ¤¤ì(€€€€€€€€€€€‰É•…¬ì(€€€€€€€…Í”€Äè(€€€€€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥¡ÑÍÑ••±‰±Õ”ˆ¤¤ì(€€€€€€€€€€€‰É•…¬ì(€€€€€€€‘•™…Õ±Ðè(€€€€€€€…Í”€Àè(€€€€€€€€€€€Á¥‘!H´ùÍ•ÑY…±Õ•½¹Ñ½±½È¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý¡¥Ñ”ˆ¤¤ì(€€€€€€€€€€€‰É•…¬ì(€€€€€€€ô(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•Ñ!•…ÉÑi½¹”¡ÕÉÉ•¹Ñ!Ii½¹”¤ì(€€€€€€€h€ôEMÑÉ¥¹1¥Ñ•É…° ‰hˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡ÕÉÉ•¹Ñ!Ii½¹•¥ÍÁ±…ä°€˜œ°€Ä¤ì((€€€€€€€€¼¼!•…ÉÐÉ…Ñ”Í•½¹±¥¹”€´Í¡½Ü…ÌÁ•É•¹Ñ…”¥˜•¹…‰±•(€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ¥±•}¡•…ÉÑ}Í¡½Ý}…Í}Á•É•¹Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ¥±•}¡•…ÉÑ}Í¡½Ý}…Í}Á•É•¹Ð¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€‘½Õ‰±”µ…á!H€ô¡•…ÉÑI…Ñ•5…à ¤ì(€€€€€€€€€€€‘½Õ‰±”…Ù!IA•É•¹Ð€ô€ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…” ¤€¼µ…á!H¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€‘½Õ‰±”µ…á!IA•É•¹Ð€ô€ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹µ…à ¤€¼µ…á!H¤€¨€ÄÀÀ¸Àì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑM•½¹‘1¥¹”¡h€¬E=‰©•ÐèéÑÈ ˆYè€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡…Ù!IA•É•¹Ð°€˜œ°€À¤€¬€ˆ”ˆ€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡µ…á!IA•É•¹Ð°€˜œ°€À¤€¬€ˆ”ˆ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€¡•…ÉÐ´ùÍ•ÑM•½¹‘1¥¹”¡h€¬E=‰©•ÐèéÑÈ ˆYè€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…” ¤°€˜œ°€À¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€E=‰©•ÐèéÑÈ ˆ5`è€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€ô((€€€€€€€€¼¨(€€€€€€€€€€€€€€€¥˜¡ÑÉ…¥¹AÉ½É…´¤(€€€€€€€€€€€€€€€ì(€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…µ±…ÁÍ•‘Q¥µ”´ùÍ•ÑQ•áÐ¡ÑÉ…¥¹AÉ½É…´´ùÑ½Ñ…±±…ÁÍ•‘Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ‰¡ éµ´éÍÌˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…µÕÉÉ•¹ÑI½Ý±…ÁÍ•‘Q¥µ”´ùÍ•ÑQ•áÐ¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ý±…ÁÍ•‘Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ‰¡ éµ´éÍÌˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…µÕÉ…Ñ¥½¸´ùÍ•ÑQ•áÐ¡ÑÉ…¥¹AÉ½É…´´ù‘ÕÉ…Ñ¥½¸ ¤¹Ñ½MÑÉ¥¹œ ‰¡ éµ´éÍÌˆ¤¤ì((€€€€€€€€€€€€€€€€€€€‘½Õ‰±”‘¥ÍÑ…¹”€ôÑÉ…¥¹AÉ½É…´´ùÑ½Ñ…±¥ÍÑ…¹” ¤ì(€€€€€€€€€€€€€€€€€€€¥˜¡‘¥ÍÑ…¹”€ø€À¤(€€€€€€€€€€€€€€€€€€€ì(€€€€€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…µQ½Ñ…±¥ÍÑ…¹”´ùÍ•ÑQ•áÐ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‘¥ÍÑ…¹”¤¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…µQ½Ñ…±¥ÍÑ…¹”´ùÍ•ÑQ•áÐ ‰8½ˆ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€¨¼((¥˜‘•™¥¹•¡E}=M}%=L¤€˜˜€…‘•™¥¹•¡%=}U9I}EP¤(€€€€€€€¥˜€¡¥½Í±½…Ñ¥¹5•ÑÉ¥ÌèéÉÕ¹¹¥¹œ ¤¤(€€€€€€€€€€€ÕÁ‘…Ñ•±½…Ñ¥¹5•ÑÉ¥Ì ¤ì(•¹‘¥˜(€€€€€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èéÕÁ‘…Ñ”Ñ¥±•ÌÕÁ‘…Ñ•„ˆì((¥™‘•˜E}=M}9I=%(€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹Ñ}…‘•¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹Ñ}…‘•¹”¤¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€-••ÁÝ…­•!•±Á•Èèé…¹Ñ=‰©•Ð¡™…±Í”¤¤ì(€€€€€€€€€€€‘½Õ‰±”Ø€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€Ø€¨ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹Ñ}ÍÁ••‘}…¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹Ñ}ÍÁ••‘}…¥¸¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€Ø€¬ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹Ñ}ÍÁ••‘}½™™Í•Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹Ñ}ÍÁ••‘}½™™Í•Ð¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€-••ÁÝ…­•!•±Á•Èèé…¹Ñ=‰©•Ð¡™…±Í”¤´ù…±±5•Ñ¡½ñÙ½¥ø ‰Í•Ñ…‘•¹•MÁ••‘A½Ý•Èˆ°€ˆ¡%$¥Xˆ°€¡™±½…Ð¥Ø°€¡¥¹Ð¥Ý…ÑÑÌ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡¥¹Ð¥…‘•¹”¤ì((€€€€€€€€€€€±½¹œ‘¥ÍÑ…¹•5•Ñ•ÉÌ€ô€¡±½¹œ¤¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨€ÄÀÀÀ¸À¤ì(€€€€€€€€€€€€(€€€€€€€€€€€€¼¼•Ð¡•…ÉÐÉ…Ñ”(€€€€€€€€€€€¥¹Ð¡•…ÉÑI…Ñ”€ô€¡¥¹Ð¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€(€€€€€€€€€€€€¼¼…±Õ±…Ñ”•±…ÁÍ•Ñ¥µ”¥¸Í•½¹‘Ì(€€€€€€€€€€€‘½Õ‰±”•±…ÁÍ•‘Q¥µ•M•½¹‘Ì€ô€¡‘½Õ‰±”¤¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤€¬(€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹¡½ÕÈ ¤€¨€ÌØÀÀ¤¤ì(€€€€€€€€€€€€(€€€€€€€€€€€€¼¼•ÐÉ•Í¥ÍÑ…¹”…¹¥¹±¥¹…Ñ¥½¸Ù…±Õ•Ì(€€€€€€€€€€€¥¹ÐÉ•Í¥ÍÑ…¹”€ô€Àì(€€€€€€€€€€€‘½Õ‰±”¥¹±¥¹…Ñ¥½¸€ô€À¸Àì(€€€€€€€€€€€¥¹Ð…¹ÑÅÕ¥Áµ•¹ÑQåÁ”€ô€ÁàÄäì€¼¼9P¬QÉ…¥¹•È½MÑ…Ñ¥½¹…Éä	¥­”(€€€€€€€€€€€¥¹ÐÍÑÉ½­•½Õ¹Ð€ô€Àì(€€€€€€€€€€€€(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô€¡¥¹Ð¤ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô€¡¥¹Ð¤ ¡•±±¥ÁÑ¥…°¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸€ô€ ¡•±±¥ÁÑ¥…°¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€…¹ÑÅÕ¥Áµ•¹ÑQåÁ”€ô€ÁàÄØì€¼¼9P¬I½Ý•È(€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô€¡¥¹Ð¤ ¡É½Ý•È¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€ÍÑÉ½­•½Õ¹Ð€ô€¡¥¹Ð¤ ¡É½Ý•È¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í½Õ¹Ð ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€€(€€€€€€€€€€€€¼¼…±°Ñ¡”•áÑ•¹‘•µ•ÑÉ¥ÌÕÁ‘…Ñ”Ù¥„)9$(€€€€€€€€€€€-••ÁÝ…­•!•±Á•Èèé…¹Ñ=‰©•Ð¡™…±Í”¤´ù…±±5•Ñ¡½ñÙ½¥ø ‰ÕÁ‘…Ñ•	¥­•QÉ…¹Íµ¥ÑÑ•ÉáÑ•¹‘•‘5•ÑÉ¥Ìˆ°€(€€€€€€€€€€€€€€€€ˆ¡)%%%$¥Xˆ°(€€€€€€€€€€€€€€€‘¥ÍÑ…¹•5•Ñ•ÉÌ°€(€€€€€€€€€€€€€€€¡•…ÉÑI…Ñ”°€(€€€€€€€€€€€€€€€•±…ÁÍ•‘Q¥µ•M•½¹‘Ì°€(€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹”°€(€€€€€€€€€€€€€€€¥¹±¥¹…Ñ¥½¸°(€€€€€€€€€€€€€€€…¹ÑÅÕ¥Áµ•¹ÑQåÁ”°(€€€€€€€€€€€€€€€ÍÑÉ½­•½Õ¹Ð¤ì(€€€€€€€ô(•¹‘¥˜((€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É…¹‘½´°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É…¹‘½´¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€¥˜€ …Á…ÕÍ•€˜˜€…ÍÑ½ÁÁ•¤ì((€€€€€€€€€€€€€€€ÍÑ…Ñ¥ŒEI…¹‘½µ•¹•É…Ñ½ÈÈì(€€€€€€€€€€€€€€€È¹Í••¡E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½5M•ÍM¥¹•Á½  ¤¤ì(€€€€€€€€€€€€€€€ÍÑ…Ñ¥ŒÕ¥¹ÐÌÉ}Ð±…ÍÑ}Í•½¹‘Ì€ô€Àì(€€€€€€€€€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Ì€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹¡½ÕÈ ¤€¨€ÌØÀÀ¤ì(€€€€€€€€€€€€€€€¥˜€ ¡Í•½¹‘Ì€¼€ØÀ¤€ð(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Ñ½Ñ…°°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Ñ½Ñ…°¤¹Ñ½U%¹Ð ¤¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹ÁÉ½É…´É…¹‘½´Í•½¹‘Ì€ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡Í•½¹‘Ì¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ±…ÍÑ}¡…¹”€ˆ¤€¬±…ÍÑ}Í•½¹‘Ì€¬EMÑÉ¥¹1¥Ñ•É…° ˆÁ•É¥½€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á•É¥½‘}Í•½¹‘Ì°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á•É¥½‘}Í•½¹‘Ì¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡±…ÍÑ}Í•½¹‘Ì€ôô€Àñð(€€€€€€€€€€€€€€€€€€€€€€€€ ¡Í•½¹‘Ì€´±…ÍÑ}Í•½¹‘Ì¤€øôÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á•É¥½‘}Í•½¹‘Ì°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á•É¥½‘}Í•½¹‘Ì¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€‰½½°‘½¹”€ô™…±Í”ì((€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À¸Á˜¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÍÁ••€ôÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”¥¹±¥¹”€ôÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€ …ÍÁ••¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÍÁ••€ô€Ä¸Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€„ô€À€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€ðÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÍÁ••€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘½Õ‰±”¥È¹‰½Õ¹‘• ¡Õ¥¹ÐÌÉ}Ð¤¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀ¸À¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡Õ¥¹ÐÌÉ}Ð¤¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}ÍÁ••‘}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀ¸À¤¤€¼(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀ¸Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€ðÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥¹±¥¹”€ô€¡‘½Õ‰±”¥È¹‰½Õ¹‘• (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡Õ¥¹ÐÌÉ}Ð¤¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀ¸À¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡Õ¥¹ÐÌÉ}Ð¤¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}¥¹±¥¹•}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀ¸À¤¤€¼(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÄÀ¸Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•MÁ••‘¹‘%¹±¥¹…Ñ¥½¸¡ÍÁ••°¥¹±¥¹”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½¹”€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”É•Í¥ÍÑ…¹”€ôÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤€ðÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘½Õ‰±”¥È¹‰½Õ¹‘•¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡É•Í¥ÍÑ…¹”¤ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½¹”€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”É•Í¥ÍÑ…¹”€ôÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤€ðÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘½Õ‰±”¥È¹‰½Õ¹‘•¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}É•Í¥ÍÑ…¹•}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡É•Í¥ÍÑ…¹”¤ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½¹”€ôÑÉÕ”ì(€€€€€€€€€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡‘½¹”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡±…ÍÑ}Í•½¹‘Ì€ôô€À¤ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€È¹Í••¡E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹ÕÉÉ•¹Ñ5M•ÍM¥¹•Á½  ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€±…ÍÑ}Í•½¹‘Ì€ô€Äì€¼¼¥¸½É‘•ÈÑ¼…Ù½¥Ñ¼É”µ•¹Ñ•È¡•É”……¥¸¥˜Ñ¡”ÕÍ•È‘½•Í¸ÐÉ¥‘”(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€±…ÍÑ}Í•½¹‘Ì€ôÍ•½¹‘Ìì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì((€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•MÁ••‘¹‘%¹±¥¹…Ñ¥½¸ À°€À¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì((€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹” Ä¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì((€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹” Ä¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô•±Í”¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰¥Í…‰±•ˆ¤¤ñð(€€€€€€€€€€€€€€€€€€€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹é½¹•!H€øô€À¤¤ì(€€€€€€€€€€€ÍÑ…Ñ¥ŒÕ¥¹ÐÌÉ}Ð±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ô€Àì(€€€€€€€€€€€ÍÑ…Ñ¥ŒÕ¥¹ÐÌÉ}ÐÁ¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Ì€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹¡½ÕÈ ¤€¨€ÌØÀÀ¤ì(€€€€€€€€€€€Õ¥¹Ðá}Ð‘•±Ñ„€ô€ÄÀì(€€€€€€€€€€€‰½½°ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€‘½Õ‰±”ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}ÁÕÍ¡å}é½¹•}±¥µ¥Ð€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}ÁÕÍ¡å}é½¹•}±¥µ¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}ÁÕÍ¡å}é½¹•}±¥µ¥Ð¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€‘½Õ‰±”ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}É•½Ù•Éå}é½¹•}±¥µ¥Ð€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}É•½Ù•Éå}é½¹•}±¥µ¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}É•½Ù•Éå}é½¹•}±¥µ¥Ð¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€‰½½°™É½µQÉ…¥¹AÉ½É…´€ôÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹é½¹•!H€øô€Àì(€€€€€€€€€€€‘½Õ‰±”µ…áMÁ••€ô€ÌÀì(€€€€€€€€€€€‘½Õ‰±”µ¥¹MÁ••€ô€Àì(€€€€€€€€€€€¥¹Ðá}Ðµ…áI•Í¥ÍÑ…¹”€ô€ÄÀÀì(€€€€€€€€€€€ÍÑ…Ñ¥Œ‘½Õ‰±”±…ÍÑ%¹±¥¹…Ñ¥½¸€ô€Àì(€€€€€€€€€€€ÍÑ…Ñ¥Œ‘½Õ‰±”±…ÍÑ]…ÑÑ…”€ô€Àì((€€€€€€€€€€€¥˜€¡™É½µQÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€‘•±Ñ„€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½½ÁQ¥µ•!Hì(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10€˜˜(€€€€€€€€€€€€€€€€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¥¹½É•}¥¹±¥¹…Ñ¥½¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¥¹½É•}¥¹±¥¹…Ñ¥½¸¤¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤€„ô±…ÍÑ%¹±¥¹…Ñ¥½¸€˜˜±…ÍÑ]…ÑÑ…”€„ô€À¤ì(€€€€€€€€€€€€€€€±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ôÍ•½¹‘Ìì((€€€€€€€€€€€€€€€‘½Õ‰±”Ý•¥¡Ñ-œ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ•¥¡Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý•¥¡Ð¤¹Ñ½±½…Ð ¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”¹•ÝÍÁ••€ô€Àì(€€€€€€€€€€€€€€€‘½Õ‰±”‰•ÍÑMÁ••€ô€À¸Äì(€€€€€€€€€€€€€€€‘½Õ‰±”‰•ÍÑ¥™™•É•¹”€ô™…‰Ì  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÝ…ÑÑÍ…±Œ¡Ý•¥¡Ñ-œ°‰•ÍÑMÁ••°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤¤€´±…ÍÑ]…ÑÑ…”¤ì(€€€€€€€€€€€€€€€™½È€¡¥¹ÐÍÁ••€ô€ÄìÍÁ••€ðô€ÌÀÀìÍÁ••¬¬¤ì(€€€€€€€€€€€€€€€€€€€‘½Õ‰±”Ì€ô€ ¡‘½Õ‰±”¥ÍÁ••¤€¼€ÄÀ¸Àì(€€€€€€€€€€€€€€€€€€€‘½Õ‰±”Ñ¡¥Í¥™™•É•¹”€ô™…‰Ì  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÝ…ÑÑÍ…±Œ¡Ý•¥¡Ñ-œ°Ì°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤¤€´±…ÍÑ]…ÑÑ…”¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡Ñ¡¥Í¥™™•É•¹”€ð‰•ÍÑ¥™™•É•¹”¤ì(€€€€€€€€€€€€€€€€€€€€€€€‰•ÍÑ¥™™•É•¹”€ôÑ¡¥Í¥™™•É•¹”ì(€€€€€€€€€€€€€€€€€€€€€€€‰•ÍÑMÁ••€ôÌì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€¼¼9½Ü‰•ÍÑMÁ••¥ÌÑ¡”ÍÁ••±½Í•ÍÐÑ¼Ñ¡”‘•Í¥É•Ý…ÑÑ…”(€€€€€€€€€€€€€€€¹•ÝÍÁ••€ô‰•ÍÑMÁ••ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰¡…¹¥¹œÍÁ••Ñ¼ˆ¤€ðð¹•ÝÍÁ••€ðð€‰‘Õ”Ñ¼¥¹±¥¹…Ñ¥½¸¡…¹•ˆì(€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•MÁ••‘¹‘%¹±¥¹…Ñ¥½¸¡¹•ÝÍÁ••°€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€±…ÍÑ%¹±¥¹…Ñ¥½¸€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€±…ÍÑ]…ÑÑ…”€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹Ù…±Õ” ¤ì((€€€€€€€€€€€¥˜€¡±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ôô€Àñð€ ¡Í•½¹‘Ì€´±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”¤€øô‘•±Ñ„¤¤ì((€€€€€€€€€€€€€€€±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ôÍ•½¹‘Ìì((€€€€€€€€€€€€€€€Õ¥¹Ðá}Ðé½¹”€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½U%¹Ð ¤ì(€€€€€€€€€€€€€€€¥˜€¡™É½µQÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€€€€é½¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹é½¹•!Hì(€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EMÑÉ¥¹œèé¹Õµ‰•È¡é½¹”¤¤ì€€€€€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}é½¹”°EMÑÉ¥¹1¥Ñ•É…° ‰¥Í…‰±•ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áMÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€µ…áMÁ••€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áMÁ••ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ¥¹MÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€µ¥¹MÁ••€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ¥¹MÁ••ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áI•Í¥ÍÑ…¹”€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€µ…áI•Í¥ÍÑ…¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áI•Í¥ÍÑ…¹”ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€¥˜€ …ÍÑ½ÁÁ•€˜˜€…Á…ÕÍ•€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€˜˜é½¹”€ø€À€˜˜(€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À¸Á˜¤ì(€€€€€€€€€€€€€€€€€€€€¼¼M­¥À!HA%…‘©ÕÍÑµ•¹ÑÌ™½È„Á•É¥½…™Ñ•ÈÑÉ…¥¹¥¹œÁÉ½É…´¡…¹•ÌÍÁ••(€€€€€€€€€€€€€€€€€€€€¼¼Q¡¥ÌÁÉ•Ù•¹ÑÌÉ…”½¹‘¥Ñ¥½¹ÌÝ¡•É”!HA%½Ù•ÉÝÉ¥Ñ•ÌÑÉ…¥¹¥¹œÁÉ½É…´ÍÁ••¡…¹•Ì(€€€€€€€€€€€€€€€€€€€Å¥¹ÐØÐµÍM¥¹•MÁ••‘¡…¹”€ô±…ÍÑQÉ…¥¹¥¹AÉ½É…µMÁ••‘¡…¹”¹µÍ•ÍQ¼¡E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¤ì(€€€€€€€€€€€€€€€€€€€‰½½°É••¹ÑMÁ••‘¡…¹”€ô€¡µÍM¥¹•MÁ••‘¡…¹”€ð€¡‘•±Ñ„€¨€ÄÀÀÀ¤¤ì(€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€¥˜€ …É••¹ÑMÁ••‘¡…¹”¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì((€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”ÕÉÉ•¹ÑMÁ••€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”±½‰…±A¥‘5½‘”€ôÑÉ…¥¹ÁÉ½É…´èéÁ¥‘!É5½‘•É½µMÑÉ¥¹œ (€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}½¹ÑÉ½°°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}½¹ÑÉ½°¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”Á¥‘5½‘”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´€üÑÉ…¥¹ÁÉ½É…´èé•™™•Ñ¥Ù•A¥‘!É5½‘”¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤°±½‰…±A¥‘5½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€è±½‰…±A¥‘5½‘”ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‰½½°ÕÍ•%¹±¥¹…Ñ¥½¹A¥€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘5½‘”€ôôÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”èé%¹±¥¹…Ñ¥½¸€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…¹!…¹‘±•%¹±¥¹•¡…¹” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ð€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤€˜˜€¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€øµ¥¹MÁ••¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡™…±Í”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰é½¹”‰•±½ÜÑ…É•Ðˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡é½¹”€ø€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤€˜˜€¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€ðµ…áMÁ••¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡ÑÉÕ”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰é½¹”…‰½Ù”Ñ…É•Ðˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÁÕÍ¡åi½¹•1¥µ¥Ð€ô€¡‘½Õ‰±”¥é½¹”€¬ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}ÁÕÍ¡å}é½¹•}±¥µ¥Ðì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼M±½Ý‘½Ý¸Ñ¡É•Í¡½±¥ÌÍåµµ•ÑÉ¥Œèµ¥‘Á½¥¹Ð‰•ÑÝ••¸ÁÕÍ¡åi½¹•1¥µ¥Ð…¹é½¹”Ñ½À(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼”¹œ¸ÁÕÍ¡äôÀ¸àèÍ±½Ý‘½Ý¸…Ðé½¹”¬À¸ä°¹•ÕÑÉ…°‰…¹lÀ¸à°€À¸åt(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÁÕÍ¡åM±½Ý‘½Ý¹Q¡É•Í¡½±€ô€¡‘½Õ‰±”¥é½¹”€¬€ Ä¸À€¬ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}ÁÕÍ¡å}é½¹•}±¥µ¥Ð¤€¼€È¸Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÁÕÍ¡å!Ii½¹”€ôÕÉÉ•¹Ñ!Ii½¹”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ôô€Ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”é½¹”Å1¥µ¥Ð€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}É…Ñ•}é½¹”Ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}É…Ñ•}é½¹”Ä¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”é½¹”Å1½Ý•É1¥µ¥Ð€ôÅ	½Õ¹ À¸À°ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}¡É}É•½Ù•Éå}é½¹•}±¥µ¥Ð°é½¹”Å1¥µ¥Ð€´€Ä¸À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”•™™•Ñ¥Ù•i½¹”Å]¥‘Ñ €ôé½¹”Å1¥µ¥Ð€´é½¹”Å1½Ý•É1¥µ¥Ðì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡•™™•Ñ¥Ù•i½¹”Å]¥‘Ñ €ø€À¸À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”µ…á!•…ÉÑI…Ñ”€ô¡•…ÉÑI…Ñ•5…à ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ!IA•É•¹Ð€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€¨€ÄÀÀ¸À¤€¼µ…á!•…ÉÑI…Ñ”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÁÕÍ¡å!Ii½¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Ä¸À€¬€ ¡ÕÉÉ•¹Ñ!IA•É•¹Ð€´é½¹”Å1½Ý•É1¥µ¥Ð¤€¼•™™•Ñ¥Ù•i½¹”Å]¥‘Ñ ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÁÕÍ¡å!Ii½¹”€ôÅ	½Õ¹ Ä¸À°ÁÕÍ¡å!Ii½¹”°€Ä¸ääää¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”‘¥ÍÑ…¹•Q½9•áÑi½¹”€ô€ ¡‘½Õ‰±”¥é½¹”€¬€Ä¸À¤€´ÁÕÍ¡å!Ii½¹”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡ÁÕÍ¡å!Ii½¹”€øÁÕÍ¡åM±½Ý‘½Ý¹Q¡É•Í¡½±€˜˜€¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€øµ¥¹MÁ••¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡™…±Í”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰ÁÕÍ¡äÍ±½Ý‘½Ý¸ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡ÁÕÍ¡å!Ii½¹”€ðÁÕÍ¡åi½¹•1¥µ¥Ð€˜˜‘¥ÍÑ…¹•Q½9•áÑi½¹”€ø€À¸À€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€ðµ…áMÁ••¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È¬¬ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ø€ ÄÀ€¨‘¥ÍÑ…¹•Q½9•áÑi½¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡ÑÉÕ”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰ÁÕÍ¡ä¥¹É•…Í”ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È¬¬ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€€€€€€€€€€€€€‰½½°•É5½‘”€ô€ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•É5½‘•MÕÁÁ½ÉÑ•‘Ù…¥±…‰±•	å!…É‘Ý…É” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€‰½½°¥¹±¥¹…Ñ¥½¹Ù…¥±…‰±”€ô€ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¥¹±¥¹…Ñ¥½¹Ù…¥±…‰±•	åM½™ÑÝ…É” ¤ì((€€€€€€€€€€€€€€€€€€€€€€€¥˜¡•É5½‘”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼UÍ”Á½Ý•È½¹ÑÉ½°™½È‰¥­•ÌÝ¥Ñ •Éœµ½‘”ÍÕÁÁ½ÉÐ(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÍÑ•À€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ¥‘}¡•…ÉÑ}é½¹•}•É}µ½‘•}Ý…ÑÑ}ÍÑ•À°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á¥‘}¡•…ÉÑ}é½¹•}•É}µ½‘•}Ý…ÑÑ}ÍÑ•À¤¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ð€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡é½¹”€ø€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜¡ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È¬¬ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ø€ Ô€¨™…‰Ì  ¡™±½…Ð¥é½¹”¤€´ÕÉÉ•¹Ñ!Ii½¹”¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜¡¥¹±¥¹…Ñ¥½¹Ù…¥±…‰±”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼UÍ”¥¹±¥¹…Ñ¥½¸½¹ÑÉ½°™½È‰¥­•ÌÝ¥Ñ¡½ÕÐ•Éœµ½‘”‰ÕÐÝ¥Ñ ¥¹±¥¹…Ñ¥½¸ÍÕÁÁ½ÉÐ€¡”¹œ¸°™ÑµÍ‰¥­”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÍÑ•À€ô€À¸Ôì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ð€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€´ÍÑ•À°ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡é½¹”€ø€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À°ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜¡ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È¬¬ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ø€ Ô€¨™…‰Ì  ¡™±½…Ð¥é½¹”¤€´ÕÉÉ•¹Ñ!Ii½¹”¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À°ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼…±±‰…¬Ñ¼É•Í¥ÍÑ…¹”½¹ÑÉ½°™½È‰¥­•ÌÝ¥Ñ¡½ÕÐ•Éœµ½‘”½È¥¹±¥¹…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÍÑ•À€ô€Äì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰½½°•É5½‘”€ô€ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•É5½‘•MÕÁÁ½ÉÑ•‘Ù…¥±…‰±•	åM½™ÑÝ…É” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜¡•É5½‘”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÍÑ•À€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ¥‘}¡•…ÉÑ}é½¹•}•É}µ½‘•}Ý…ÑÑ}ÍÑ•À°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á¥‘}¡•…ÉÑ}é½¹•}•É}µ½‘•}Ý…ÑÑ}ÍÑ•À¤¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}ÐÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ð€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜¡•É5½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡é½¹”€ø€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤€˜˜€ ¡µ…áI•Í¥ÍÑ…¹”€øôÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À€˜˜€…•É5½‘”¤ñð•É5½‘”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜¡•É5½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜¡ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È¬¬ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ø€ Ô€¨™…‰Ì  ¡™±½…Ð¥é½¹”¤€´ÕÉÉ•¹Ñ!Ii½¹”¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜¡•É5½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€•±Í”(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì((€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÍÑ•À€ô€Äì(€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}ÐÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡é½¹”€ð€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡é½¹”€ø€ ¡Õ¥¹Ðá}Ð¥ÕÉÉ•¹Ñ!Ii½¹”¤¤ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô€€¼¼±½Í”Ñ¡”¥˜€ …É••¹ÑMÁ••‘¡…¹”¤‰±½¬(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô•±Í”¥˜€ ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½%¹Ð ¤€ø€À€˜˜(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ…à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½%¹Ð ¤€ø€À¤ñð(€€€€€€€€€€€€€€€€€€€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹!Iµ¥¸€ø€À€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹!Iµ…à€ø€À¤¤ì(€€€€€€€€€€€ÍÑ…Ñ¥ŒÕ¥¹ÐÌÉ}Ð±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ô€Àì(€€€€€€€€€€€ÍÑ…Ñ¥ŒÕ¥¹ÐÌÉ}ÐÁ¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€‰½½°ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€Õ¥¹ÐÌÉ}ÐÍ•½¹‘Ì€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹¡½ÕÈ ¤€¨€ÌØÀÀ¤ì(€€€€€€€€€€€Õ¥¹Ðá}Ð‘•±Ñ„€ô€ÄÀì(€€€€€€€€€€€‰½½°™É½µQÉ…¥¹AÉ½É…´€ô(€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹!Iµ¥¸€ø€À€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹!Iµ…à€ø€Àì(€€€€€€€€€€€‘½Õ‰±”µ…áMÁ••€ô€ÌÀì(€€€€€€€€€€€‘½Õ‰±”µ¥¹MÁ••€ô€Àì(€€€€€€€€€€€¥¹Ðá}Ðµ…áI•Í¥ÍÑ…¹”€ô€ÄÀÀì((€€€€€€€€€€€¥˜€¡™É½µQÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€‘•±Ñ„€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹±½½ÁQ¥µ•!Hì(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜€¡±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ôô€Àñð€ ¡Í•½¹‘Ì€´±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”¤€øô‘•±Ñ„¤¤ì((€€€€€€€€€€€€€€€±…ÍÑ}Í•½¹‘Í}Á¥‘}¡•…ÉÑ}é½¹”€ôÍ•½¹‘Ìì((€€€€€€€€€€€€€€€¥¹ÐÄÙ}Ð¡Éµ¥¸€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ¥¸¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€€€€€¥¹ÐÄÙ}Ð¡Éµ…à€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ…à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}µ…à¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€€€€€¥˜€¡™É½µQÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€€€€€¡Éµ¥¸€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹!Iµ¥¸ì(€€€€€€€€€€€€€€€€€€€¡Éµ…à€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹!Iµ…àì(€€€€€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áMÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€µ…áMÁ••€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áMÁ••ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ¥¹MÁ••€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€µ¥¹MÁ••€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ¥¹MÁ••ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áI•Í¥ÍÑ…¹”€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€µ…áI•Í¥ÍÑ…¹”€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…áI•Í¥ÍÑ…¹”ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€¥˜€¡¡Éµ…à€ôô€Àñð¡Éµ…à€ôô€´Ä¤(€€€€€€€€€€€€€€€€€€€¡Éµ…à€ô€ÈÈÀì((€€€€€€€€€€€€€€€¥˜€ …ÍÑ½ÁÁ•€˜˜€…Á…ÕÍ•€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€˜˜(€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À¸Á˜¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰A%!H½¹ÑÉ½°€´!Hèˆ¤€ðð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰!Iµ¥¸èˆ¤€ðð¡Éµ¥¸€ððEMÑÉ¥¹1¥Ñ•É…° ‰!Iµ…àèˆ¤€ðð¡Éµ…à(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰™É½µQÉ…¥¹AÉ½É…´èˆ¤€ðð™É½µQÉ…¥¹AÉ½É…´ì((€€€€€€€€€€€€€€€€€€€€¼¼M­¥À!HA%…‘©ÕÍÑµ•¹ÑÌ™½È„Á•É¥½…™Ñ•ÈÑÉ…¥¹¥¹œÁÉ½É…´¡…¹•ÌÍÁ••(€€€€€€€€€€€€€€€€€€€€¼¼Q¡¥ÌÁÉ•Ù•¹ÑÌÉ…”½¹‘¥Ñ¥½¹ÌÝ¡•É”!HA%½Ù•ÉÝÉ¥Ñ•ÌÑÉ…¥¹¥¹œÁÉ½É…´ÍÁ••¡…¹•Ì(€€€€€€€€€€€€€€€€€€€Å¥¹ÐØÐµÍM¥¹•MÁ••‘¡…¹”€ô±…ÍÑQÉ…¥¹¥¹AÉ½É…µMÁ••‘¡…¹”¹µÍ•ÍQ¼¡E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¤ì(€€€€€€€€€€€€€€€€€€€‰½½°É••¹ÑMÁ••‘¡…¹”€ô€¡µÍM¥¹•MÁ••‘¡…¹”€ð€¡‘•±Ñ„€¨€ÄÀÀÀ¤¤ì(€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€¥˜€ …É••¹ÑMÁ••‘¡…¹”¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì((€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”ÕÉÉ•¹ÑMÁ••€ô€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”±½‰…±A¥‘5½‘”€ôÑÉ…¥¹ÁÉ½É…´èéÁ¥‘!É5½‘•É½µMÑÉ¥¹œ (€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}½¹ÑÉ½°°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}½¹ÑÉ½°¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”Á¥‘5½‘”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´€üÑÉ…¥¹ÁÉ½É…´èé•™™•Ñ¥Ù•A¥‘!É5½‘”¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤°±½‰…±A¥‘5½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€è±½‰…±A¥‘5½‘”ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‰½½°ÕÍ•%¹±¥¹…Ñ¥½¹A¥€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘5½‘”€ôôÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”èé%¹±¥¹…Ñ¥½¸€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…¹!…¹‘±•%¹±¥¹•¡…¹” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´ÕÉÉ•¹ÑMÁ••èˆ¤€ððÕÉÉ•¹ÑMÁ••(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰µ¥¹MÁ••èˆ¤€ððµ¥¹MÁ••€ððEMÑÉ¥¹1¥Ñ•É…° ‰µ…áMÁ••èˆ¤€ððµ…áMÁ••ì((€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¡Éµ…à€ð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€øµ¥¹MÁ••¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡™…±Í”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰!H…‰½Ù”µ…á¥µÕ´ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¡Éµ¥¸€ø‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€ðµ…áMÁ••¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡ÑÉÕ”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰!H‰•±½Üµ¥¹¥µÕ´ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€ ¡ÕÍ•%¹±¥¹…Ñ¥½¹A¥ñðÕÉÉ•¹ÑMÁ••€ðµ…áMÁ••¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡Éµ…à€øô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤€˜˜ÑÉ…¥¹ÁÉ½É…µ}Á¥‘}ÁÕÍ¡ä¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”¡É¥ÍÑ…¹”€ô™…‰Ì¡¡Éµ…à€´‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”Ñ¡É•Í¡½±€ô¡É¥ÍÑ…¹”€ø€À¸À€ü€ ÌÀ¸À€¼¡É¥ÍÑ…¹”¤€è€ÌÀ¸Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´AUM!dµ½‘”°½Õ¹Ñ•Èèˆ¤€ððÁ¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¡É•Í¡½±èˆ¤€ððÑ¡É•Í¡½±ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È¬¬ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€øÑ¡É•Í¡½±¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡ÑÉÕ”°µ¥¹MÁ••°µ…áMÁ••°EMÑÉ¥¹1¥Ñ•É…° ‰ÁÕÍ¡ä¥¹É•…Í”ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Á¥‘}¡•…ÉÑ}é½¹•}Íµ…±±}¥¹}½Õ¹Ñ•È€ô€Àì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´9¼…Ñ¥½¸Ñ…­•¸€¡¥¸é½¹”½È…Ð±¥µ¥ÑÌ¤ˆ¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì((€€€€€€€€€€€€€€€€€€€€€€€‰½½°•É5½‘”€ô€ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù•É5½‘•MÕÁÁ½ÉÑ•‘Ù…¥±…‰±•	å!…É‘Ý…É” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€‰½½°¥¹±¥¹…Ñ¥½¹Ù…¥±…‰±”€ô€ ¡‰¥­”¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¥¹±¥¹…Ñ¥½¹Ù…¥±…‰±•	åM½™ÑÝ…É” ¤ì((€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡•É5½‘”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼UÍ”Á½Ý•È½¹ÑÉ½°™½È‰¥­•ÌÝ¥Ñ •Éœµ½‘”ÍÕÁÁ½ÉÐ(€€€€€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÍÑ•À€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ¥‘}¡•…ÉÑ}é½¹•}•É}µ½‘•}Ý…ÑÑ}ÍÑ•À°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á¥‘}¡•…ÉÑ}é½¹•}•É}µ½‘•}Ý…ÑÑ}ÍÑ•À¤¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´•É5½‘”•¹…‰±•°ÕÉÉ•¹ÑA½Ý•Èèˆ¤€ððÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐì((€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¡Éµ…à€ð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´!H€ø!Iµ…à°IM%9Á½Ý•È™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¡Éµ¥¸€ø‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´!H€ð!Iµ¥¸°%9IM%9Á½Ý•È™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•A½Ý•È¡ÕÉÉ•¹Ñ}Ñ…É•Ñ}Ý…ÑÐ€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´9¼…Ñ¥½¸Ñ…­•¸€¡¥¸é½¹”½È…Ð±¥µ¥ÑÌ¤ˆ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¥¹±¥¹…Ñ¥½¹Ù…¥±…‰±”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€¼¼UÍ”¥¹±¥¹…Ñ¥½¸½¹ÑÉ½°™½È‰¥­•ÌÝ¥Ñ¡½ÕÐ•Éœµ½‘”‰ÕÐÝ¥Ñ ¥¹±¥¹…Ñ¥½¸ÍÕÁÁ½ÉÐ€¡”¹œ¸°™ÑµÍ‰¥­”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”ÍÑ•À€ô€À¸Ôì(€€€€€€€€€€€€€€€€€€€€€€€€€€€‘½Õ‰±”ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€ô€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´UÍ¥¹œ¥¹±¥¹…Ñ¥½¸½¹ÑÉ½°°ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸èˆ¤€ððÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¡Éµ…à€ð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´!H€ø!Iµ…à°IM%9¥¹±¥¹…Ñ¥½¸™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€´ÍÑ•À°ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¡Éµ¥¸€ø‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´!H€ð!Iµ¥¸°%9IM%9¥¹±¥¹…Ñ¥½¸™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À°ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´9¼…Ñ¥½¸Ñ…­•¸€¡¥¸é½¹”½È…Ð±¥µ¥ÑÌ¤ˆ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÍÑ•À€ô€Äì(€€€€€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}ÐÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”èˆ¤€ððÕÉÉ•¹ÑI•Í¥ÍÑ…¹”(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰µ…áI•Í¥ÍÑ…¹”èˆ¤€ððµ…áI•Í¥ÍÑ…¹”ì((€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¡Éµ…à€ð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´!H€ø!Iµ…à°IM%9É•Í¥ÍÑ…¹”™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¡Éµ¥¸€ø‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ðµ…áI•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}Ð¹•ÝI•Í¥ÍÑ…¹”€ôÍÑèéµ¥¸¡ÍÑ…Ñ¥}…ÍÐñÉ•Í¥ÍÑ…¹•}Ðø¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À¤°ÍÑ…Ñ¥}…ÍÐñÉ•Í¥ÍÑ…¹•}Ðø¡µ…áI•Í¥ÍÑ…¹”¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´!H€ð!Iµ¥¸°%9IM%9É•Í¥ÍÑ…¹”™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð¹•ÝI•Í¥ÍÑ…¹”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡¹•ÝI•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰	%-A%!H€´9¼…Ñ¥½¸Ñ…­•¸€¡¥¸é½¹”½È…Ð±¥µ¥ÑÌ¤ˆ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì((€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÍÑ•À€ô€Äì(€€€€€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}ÐÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ô(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰I=]%9A%!H€´ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”èˆ¤€ððÕÉÉ•¹ÑI•Í¥ÍÑ…¹”ì((€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¡Éµ…à€ð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰I=]%9A%!H€´!H€ø!Iµ…à°IM%9É•Í¥ÍÑ…¹”™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€´ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡¡Éµ¥¸€ø‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…”ÈÁÌ ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰I=]%9A%!H€´!H€ð!Iµ¥¸°%9IM%9É•Í¥ÍÑ…¹”™É½´ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð€¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù¡…¹•I•Í¥ÍÑ…¹”¡ÕÉÉ•¹ÑI•Í¥ÍÑ…¹”€¬ÍÑ•À¤ì(€€€€€€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰I=]%9A%!H€´9¼…Ñ¥½¸Ñ…­•¸€¡¥¸é½¹”½È…Ð±¥µ¥ÑÌ¤ˆ¤ì(€€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô€€¼¼±½Í”Ñ¡”¥˜€ …É••¹ÑMÁ••‘¡…¹”¤‰±½¬(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}•¹…‰±”¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”¤(€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰5…¹Õ…°ˆ¤¤¤ì(€€€€€€€€€€€€€€€€¼¼‘¼¹½Ñ¡¥¹œ¡•É”°Ñ¡”ÕÍ•È¡…¹”Ñ¡”™…¸Ù…±Õ”Ý¥Ñ Ñ¡”Ñ¥±”(€€€€€€€€€€€ô•±Í”¥˜€¡Á…ÕÍ•ñðÍÑ½ÁÁ•¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰™¥Ñµ•ÑÉ¥…}™…¹™¥ÐÁ…ÕÍ•½ÈÍÑ½ÁÁ•µ½‘”ˆ¤ì(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•…¹MÁ•• À¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€€¼¼!•…ÉÐ5½‘”(€€€€€€€€€€€•±Í”¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰!•…ÉÐˆ¤¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰™¥Ñµ•ÑÉ¥…}™…¹™¥Ð¡•…ÉÐµ½‘”ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€ðð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€½¹ÍÐÕ¥¹Ðá}Ðµ¥¸€ô€àÀì(€€€€€€€€€€€€€€€Õ¥¹Ðá}ÐØ€ô€Àì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€øµ¥¸€˜˜µ…á!•…ÉÑI…Ñ”€øµ¥¸¤(€€€€€€€€€€€€€€€€€€€Ø€ô€ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤€´µ¥¸¤€¨€ÄÀÀ¸À¤€¼(€€€€€€€€€€€€€€€€€€€€€€€€¡‘½Õ‰±”¤¡µ…á!•…ÉÑI…Ñ”€´µ¥¸¤ì(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•…¹MÁ••¡Ø€¬™…¹=Ù•ÉÉ¥‘”¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€€¼¼A½Ý•È5½‘”(€€€€€€€€€€€•±Í”¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰A½Ý•Èˆ¤¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰™¥Ñµ•ÑÉ¥…}™…¹™¥ÐÁ½Ý•Èµ½‘”ˆ¤€ððÝ…ÑÑÌì(€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”Á•É=Ù•ÉÑÀ€ô€Ä¸ÈÀì(€€€€€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”µ¥¸€ô€ÔÀì(€€€€€€€€€€€€€€€Õ¥¹Ðá}ÐØ€ô€Àì(€€€€€€€€€€€€€€€‘½Õ‰±”„€ô€¡‘½Õ‰±”¤  ¡™ÑÁM•ÑÑ¥¹œ€¨Á•É=Ù•ÉÑÀ¤€´µ¥¸¤¤ì(€€€€€€€€€€€€€€€¥˜€¡Ý…ÑÑÌ€øôµ¥¸€˜˜„€ø€À¤(€€€€€€€€€€€€€€€€€€€Ø€ô€ ¡Ý…ÑÑÌ€´µ¥¸¤€¨€ÄÀÀ¸À¤€¼„ì(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•…¹MÁ••¡Ø€¬™…¹=Ù•ÉÉ¥‘”¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€€¼¼]¥¹µ½‘”(€€€€€€€€€€€•±Í”¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™¥Ñµ•ÑÉ¥…}™…¹™¥Ñ}µ½‘”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰]¥¹ˆ¤¤¤ì(€€€€€€€€€€€€€€€€¼¼Q½‘¼(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰™¥Ñµ•ÑÉ¥…}™…¹™¥ÐÝ¥¹µ½‘”ˆ¤ì(€€€€€€€€€€€€€€€€¼¼‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•…¹MÁ•• ¡™ÑÁi½¹”€´€Ä¤€¨€Ä¸Ô¤ì(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€¥˜€ …ÍÑ½ÁÁ•€˜˜€…Á…ÕÍ•¤ì(€€€€€€€€€€€¥˜¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…ÕÑ½±…Á}‘¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…ÕÑ½±…Á}‘¥ÍÑ…¹”¤¹Ñ½½Õ‰±” ¤€„ô€À¤ì(€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ¥ÍÑ…¹” ¤¹±…ÁY…±Õ” ¤€øô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…ÕÑ½±…Á}‘¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…ÕÑ½±…Á}‘¥ÍÑ…¹”¤¹Ñ½½Õ‰±” ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÕÑ½±…À‰…Í•½¸‘¥ÍÑ…¹”ˆ¤ì(€€€€€€€€€€€€€€€€€€€€€€€1…À ¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰ÕÑ½1…À€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…ÕÑ½±…Á}‘¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…ÕÑ½±…Á}‘¥ÍÑ…¹”¤¹Ñ½½Õ‰±” ¤°€˜œ°€Ä¤¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€ÍÑ…Ñ¥Œ‘½Õ‰±”ÑÑÍ}ÍÁ••‘}Á±…å•€ô€Àì(€€€€€€€€€€€€€€€‰½½°‘•ÍÉ¥ÁÑ¥½¸€ô(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}‘•ÍÉ¥ÁÑ¥½¹}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}‘•ÍÉ¥ÁÑ¥½¹}•¹…‰±•¤(€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤ì(€€€€€€€€€€€€€€€¥˜€¡µ}ÍÁ•• ¹ÍÑ…Ñ” ¤€ôôEQ•áÑQ½MÁ•• èéI•…‘ä¤ì(€€€€€€€€€€€€€€€€€€€¥˜€ ¬­ÑÑÍ}ÍÕµµ…Éå}½Õ¹Ð€øô(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}ÍÕµµ…Éå}Í•Œ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}ÍÕµµ…Éå}Í•Œ¤¹Ñ½%¹Ð ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€ÑÑÍ}ÍÕµµ…Éå}½Õ¹Ð€ô€Àì((€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œÌì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}ÍÁ••°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}ÍÁ••¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°ÍÁ••€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì€üEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥±•ÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}ÍÁ••°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}ÍÁ••¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ù•É…”ÍÁ••€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì€üEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹…Ù•É…” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ‰­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹…Ù•É…” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥±•ÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}ÍÁ••°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}ÍÁ••¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°5…àÍÁ••€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€üEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹µ…à ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹µ…à ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥±•ÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}¥¹±¥¹…Ñ¥½¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}¥¹±¥¹…Ñ¥½¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°¥¹±¥¹…Ñ¥½¸€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}…‘•¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}…‘•¹”¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…‘•¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}…‘•¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}…‘•¹”¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ù•É…”…‘•¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}…‘•¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}…‘•¹”€¼¨ÑÉÕ”€¨¼¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°5…à…‘•¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹µ…à ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}•±•Ù…Ñ¥½¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}•±•Ù…Ñ¥½¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°•±•Ù…Ñ¥½¸€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì€üEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ•Ñ•ÉÌˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ™••Ðˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}…±½É¥•Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}…±½É¥•Ì¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…±½É¥•Ì‰ÕÉ¹•€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}½‘½µ•Ñ•È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}½‘½µ•Ñ•È¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°‘¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì€üEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ‰­¥±½µ•Ñ•ÉÌˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥±•Ìˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}Á…”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}Á…”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Á…”€ˆ¤€è€ˆ°ˆ¤€¬€ ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€´ù±…ÍÑI•ÅÕ•ÍÑ•‘A…” ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Á…”€ˆ¤€è€ˆ°ˆ¤€¬€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€´ù±…ÍÑI•ÅÕ•ÍÑ•‘A…” ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Á…”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Á…”¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Á…”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}Á…”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}Á…”¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Á…”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…Ù•É…•A…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}Á…”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}Á…”¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Á…”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùµ…áA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}É•Í¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°É•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}É•Í¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…Ù•É…”É•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}É•Í¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°µ…àÉ•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ý…ÑÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ý…ÑÐ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ý…ÑÐ€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}Ý…ÑÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}Ý…ÑÐ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…Ù•É…”Ý…ÑÐ€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹…Ù•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}Ý…ÑÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}Ý…ÑÐ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°µ…àÝ…ÑÐ€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}™ÑÀ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}™ÑÀ€¼¨ÑÉÕ”€¨¼¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üEMÑÉ¥¹1¥Ñ•É…° ˆ°™ÑÀ€ˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ˆ°ˆ¤¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡™ÑÁi½¹”°€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}¡•…ÉÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}¡•…ÉÐ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°¡•…ÉÐÉ…Ñ”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}¡•…ÉÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}¡•…ÉÐ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…Ù•É…”¡•…ÉÐÉ…Ñ”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}¡•…ÉÐ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}¡•…ÉÐ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°µ…à¡•…ÉÐÉ…Ñ”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}©½Õ±Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}©½Õ±Ì¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°©½Õ±Ì€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù©½Õ±Ì ¤¹µ…à ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}•±…ÁÍ•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}•±…ÁÍ•¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°•±…ÁÍ•€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹µ¥¹ÕÑ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥¹ÕÑ•Ì€ˆ¤€è€ˆˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Í•½¹ ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆÍ•½¹‘Ìˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Á•±½Ñ½¸É•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…Ù•É…”Á•±½Ñ½¸É•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°µ…àÁ•±½Ñ½¸É•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹µ…à ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ñ…É•ÐÁ•±½Ñ½¸É•Í¥ÍÑ…¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}…‘•¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}…‘•¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ñ…É•Ð…‘•¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘…‘•¹” ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}Á½Ý•È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}Á½Ý•È¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ñ…É•ÐÁ½Ý•È€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘A½Ý•È ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€À¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}é½¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}é½¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ñ…É•Ðé½¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡É•ÅÕ•ÍÑ•‘i½¹”°€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}ÍÁ••°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}ÍÁ••¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ñ…É•ÐÍÁ••€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì€üEMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘MÁ•• ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘MÁ•• ¤¹Ù…±Õ” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥±•ÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ñ…É•Ñ}¥¹±¥¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ñ…É•Ñ}¥¹±¥¹”¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ñ…É•Ð¥¹±¥¹”€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È (€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù±…ÍÑI•ÅÕ•ÍÑ•‘%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}Ý…ÑÑ}­œ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}Ý…ÑÑ}­œ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°Ý…ÑÐ™½È­¥±½É…µÌ€ˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ù}Ý…ÑÑ}­œ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ù}Ý…ÑÑ}­œ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°…Ù•É…”Ý…ÑÐ™½È­¥±½É…µÌˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}µ…á}Ý…ÑÑ}­œ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}µ…á}Ý…ÑÑ}­œ¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ°µ…àÝ…ÑÐ™½È­¥±½É…µÌˆ¤€è€ˆ°ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹µ…à ¤°€˜œ°€Ä¤¤ì((€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰ÑÑÌˆ€ððÌì(€€€€€€€€€€€€€€€€€€€€€€€ÍÁ•…¬¡Ì¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€„ôÑÑÍ}ÍÁ••‘}Á±…å•€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÑÍ}…Ñ}ÍÁ••°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÑÍ}…Ñ}ÍÁ••¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€ÑÑÍ}ÍÁ••‘}Á±…å•€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œÌì(€€€€€€€€€€€€€€€€€€€€€€€€¼¼èQ•áÐµÑ¼µÍÁ•• èÍÁ½­•¸‰•™½É”Ñ¡”¹•ÜÍÁ••Ù…±Õ”°”¹œ¸€‰ÍÁ••¡…¹•Ñ¼ˆ€¬€ˆÄÈ¸Ôˆ€¬€ˆ­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈˆ¸5ÕÍÐÉ•…¹…ÑÕÉ…±±äÝ¡•¸Ñ¡”¹Õµ‰•È™½±±½ÝÌ¸(€€€€€€€€€€€€€€€€€€€€€€€Ì¹…ÁÁ•¹ ¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ‰ÍÁ••¡…¹•Ñ¼ˆ¤€è€ˆˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ …µ¥±•Ì€üEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆ­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡‘•ÍÉ¥ÁÑ¥½¸€üÑÈ ˆµ¥±•ÌÁ•È¡½ÕÈˆ¤€è€ˆˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰ÑÑÌˆ€ððÌì(€€€€€€€€€€€€€€€€€€€€€€€ÍÁ•…¬¡Ì¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€‰½½°ÑÉ•…‘µ¥±±}‘¥É•Ñ}‘¥ÍÑ…¹”€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}‘¥É•Ñ}‘¥ÍÑ…¹”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}‘¥É•Ñ}‘¥ÍÑ…¹”¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€‘½Õ‰±”‘¥ÍÑ…¹”ÅÌ€ô€Àì(€€€€€€€€€€€¥˜€¡ÑÉ•…‘µ¥±±}‘¥É•Ñ}‘¥ÍÑ…¹”ñðÅ½‰©•Ñ}…ÍÐñ™¥ÑÍ¡½ÝÉ½Ý•È€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤¤ì(€€€€€€€€€€€€€€€‘¥ÍÑ…¹”ÅÌ€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€¥˜¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À€˜˜€…¥Í¥¹˜¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤¤¤(€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…‘‘ÕÉÉ•¹Ñ¥ÍÑ…¹”ÅÌ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¼€ÌØÀÀ¸À¤¤ì(€€€€€€€€€€€€€€€‘¥ÍÑ…¹”ÅÌ€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ¥ÍÑ…¹”ÅÌ ¤¹Ù…±Õ” ¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰ÕÉÉ•¹Ð¥ÍÑ…¹”€ÅÌèˆ€ðð‘¥ÍÑ…¹”ÅÌ€ðð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ððÝ…ÑÑÌì((€€€€€€€€€€€€¼¼…±Õ±…Ñ”ÕÉÉ•¹Ð•±…ÁÍ•Ñ¥µ”¥¸Í•½¹‘Ì(€€€€€€€€€€€Õ¥¹ÐÌÉ}ÐÕÉÉ•¹Ñ±…ÁÍ•‘M•½¹‘Ì€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Í•½¹ ¤€¬(€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹µ¥¹ÕÑ” ¤€¨€ØÀ¤€¬(€€€€€€€€€€€€€€€€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹¡½ÕÈ ¤€¨€ÌØÀÀ¤ì((€€€€€€€€€€€¥˜€¡M•ÍÍ¥½¸¹•µÁÑä ¤¤ì(€€€€€€€€€€€€€€€ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€ô€Àì(€€€€€€€€€€€ô((€€€€€€€€€€€€¼¼¡•¬™½ÈÑ¥µ•È©¥ÑÑ•È…ÁÌ…¹™¥±°µ¥ÍÍ¥¹œM•ÍÍ¥½¹1¥¹”É•½É‘Ì€¡Í…µ”±½¥Œ…ÌÑÉ…¥¹ÁÉ½É…´¤(€€€€€€€€€€€¥˜€ …M•ÍÍ¥½¸¹•µÁÑä ¤€˜˜Å‰Ì¡ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È¤€ø€ÄÀÀÀ¤ì(€€€€€€€€€€€€€€€¥˜€¡ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€ø€ÄÀÀÀ¤ì(€€€€€€€€€€€€€€€€€€€€¼¼]”…É”±…Ñ”¸¸¸™¥±°Ñ¡”µ¥ÍÍ¥¹œÍ•½¹‘ÌÝ¥Ñ M•ÍÍ¥½¹1¥¹”É•½É‘Ì(€€€€€€€€€€€€€€€€€€€¥¹Ðµ¥ÍÍ•‘M•½¹‘Ì€ôÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€¼€ÄÀÀÀì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Q¥µ•È©¥ÑÑ•È‘•Ñ•Ñ•è™¥±±¥¹œˆ€ððµ¥ÍÍ•‘M•½¹‘Ì€ðð€‰µ¥ÍÍ¥¹œM•ÍÍ¥½¹1¥¹”É•½É‘Ìˆì(€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€€¼¼É•…Ñ”M•ÍÍ¥½¹1¥¹”É•½É‘Ì™½È•… µ¥ÍÍ•Í•½¹ÕÍ¥¹œÕÉÉ•¹Ð‘•Ù¥”Ù…±Õ•Ì(€€€€€€€€€€€€€€€€€€€Õ¥¹ÐÌÉ}Ð±…ÍÑI•½É‘•‘Q¥µ”€ôM•ÍÍ¥½¸¹±…ÍÐ ¤¹•±…ÁÍ•‘Q¥µ”ì(€€€€€€€€€€€€€€€€€€€™½È€¡¥¹Ð¤€ô€Äì¤€ðôµ¥ÍÍ•‘M•½¹‘Ìì¤¬¬¤ì(€€€€€€€€€€€€€€€€€€€€€€€M•ÍÍ¥½¹1¥¹”…Á¥±° (€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤°¥¹±¥¹…Ñ¥½¸°‘¥ÍÑ…¹”ÅÌ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ý…ÑÑÌ°É•Í¥ÍÑ…¹”°Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€¡Õ¥¹Ðá}Ð¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€Á…”°…‘•¹”°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¹•…Ñ¥Ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€±…ÍÑI•½É‘•‘Q¥µ”€¬¤°€€¼¼¥±°•… µ¥ÍÍ¥¹œÍ•½¹(€€€€€€€€€€€€€€€€€€€€€€€€€€€±…ÁQÉ¥•È°Ñ½Ñ…±MÑÉ½­•Ì°…ÙMÑÉ½­•ÍI…Ñ”°µ…áMÑÉ½­•ÍI…Ñ”°…ÙMÑÉ½­•Í1•¹Ñ °(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ½É‘¥¹…Ñ” ¤°ÍÑÉ¥‘•1•¹Ñ °É½Õ¹‘½¹Ñ…Ð°Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¸°ÍÑ•Á½Õ¹Ð°(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ñ…É•Ñ}…‘•¹”´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°Ñ…É•Ñ}Á½Ý•È´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°Ñ…É•Ñ}É•Í¥ÍÑ…¹”´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ñ…É•Ñ}¥¹±¥¹”´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°Ñ…É•ÑMÁ••‘-µ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½É•	½‘åQ•µÁ•É…ÑÕÉ”¹Ù…±Õ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùM­¥¹Q•µÁ•É…ÑÕÉ”¹Ù…±Õ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù!•…ÑMÑÉ…¥¹%¹‘•à¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€À¸À°E1¥ÍÐñ‘½Õ‰±”ø ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€€€€€M•ÍÍ¥½¸¹…ÁÁ•¹¡…Á¥±°¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰‘‘•…Àµ™¥±±¥¹œM•ÍÍ¥½¹1¥¹”™½È•±…ÁÍ•Ñ¥µ”èˆ€ðð€¡±…ÍÑI•½É‘•‘Q¥µ”€¬¤¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€€¼¼‘©ÕÍÐ©¥ÑÑ•È½Õ¹Ñ•È€¡Í…µ”…ÌÑÉ…¥¹ÁÉ½É…´¤(€€€€€€€€€€€€€€€€€€€ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€´ô€¡µ¥ÍÍ•‘M•½¹‘Ì€¨€ÄÀÀÀ¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€ð€´ÄÀÀÀ¤ì(€€€€€€€€€€€€€€€€€€€€¼¼]”…É”•…É±ä€¡¹•…Ñ¥Ù”©¥ÑÑ•È¤¸¸¸É•µ½Ù”•á•ÍÌM•ÍÍ¥½¹1¥¹”É•½É‘Ì(€€€€€€€€€€€€€€€€€€€¥¹Ð•á•ÍÍM•½¹‘Ì€ô€ µÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È¤€¼€ÄÀÀÀì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰9•…Ñ¥Ù”Ñ¥µ•È©¥ÑÑ•È‘•Ñ•Ñ•èÉ•µ½Ù¥¹œˆ€ðð•á•ÍÍM•½¹‘Ì€ðð€‰•á•ÍÌM•ÍÍ¥½¹1¥¹”É•½É‘Ìˆì(€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€€¼¼I•µ½Ù”•á•ÍÌM•ÍÍ¥½¹1¥¹”É•½É‘Ì™É½´Ñ¡”•¹(€€€€€€€€€€€€€€€€€€€™½È€¡¥¹Ð¤€ô€Àì¤€ð•á•ÍÍM•½¹‘Ì€˜˜€…M•ÍÍ¥½¸¹•µÁÑä ¤ì¤¬¬¤ì(€€€€€€€€€€€€€€€€€€€€€€€M•ÍÍ¥½¸¹É•µ½Ù•1…ÍÐ ¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰I•µ½Ù••á•ÍÌM•ÍÍ¥½¹1¥¹”É•½Éˆì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€€€€€€¼¼‘©ÕÍÐ©¥ÑÑ•È½Õ¹Ñ•È€¡Í…µ”…ÌÑÉ…¥¹ÁÉ½É…´¤(€€€€€€€€€€€€€€€€€€€ÕÉÉ•¹ÑUÁ‘…Ñ•)¥ÑÑ•È€¬ô€¡•á•ÍÍM•½¹‘Ì€¨€ÄÀÀÀ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€M•ÍÍ¥½¹1¥¹”Ì (€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤°¥¹±¥¹…Ñ¥½¸°‘¥ÍÑ…¹”ÅÌ°(€€€€€€€€€€€€€€€Ý…ÑÑÌ°É•Í¥ÍÑ…¹”°Á•±½Ñ½¹}É•Í¥ÍÑ…¹”°€¡Õ¥¹Ðá}Ð¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€Á…”°…‘•¹”°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¹•…Ñ¥Ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€ÕÉÉ•¹Ñ±…ÁÍ•‘M•½¹‘Ì°((€€€€€€€€€€€€€€€±…ÁQÉ¥•È°Ñ½Ñ…±MÑÉ½­•Ì°…ÙMÑÉ½­•ÍI…Ñ”°µ…áMÑÉ½­•ÍI…Ñ”°…ÙMÑÉ½­•Í1•¹Ñ °(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ½É‘¥¹…Ñ” ¤°ÍÑÉ¥‘•1•¹Ñ °É½Õ¹‘½¹Ñ…Ð°Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¸°ÍÑ•Á½Õ¹Ð°(€€€€€€€€€€€€€€€Ñ…É•Ñ}…‘•¹”´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°Ñ…É•Ñ}Á½Ý•È´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°Ñ…É•Ñ}É•Í¥ÍÑ…¹”´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°(€€€€€€€€€€€€€€€Ñ…É•Ñ}¥¹±¥¹”´ùÙ…±Õ” ¤¹Ñ½½Õ‰±” ¤°Ñ…É•ÑMÁ••‘-µ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½É•	½‘åQ•µÁ•É…ÑÕÉ”¹Ù…±Õ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùM­¥¹Q•µÁ•É…ÑÕÉ”¹Ù…±Õ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù!•…ÑMÑÉ…¥¹%¹‘•à¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!IX ¤¹Ù…±Õ” ¤°(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•ÑII%¹Ñ•ÉÙ…±Í¹‘±•…È ¤¤ì((€€€€€€€€€€€M•ÍÍ¥½¸¹…ÁÁ•¹¡Ì¤ì(€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑ!¥ÍÑ½Éå¡…¹• ¤ì((€€€€€€€€€€€¥˜€¡±…ÁQÉ¥•È¤ì(€€€€€€€€€€€€€€€±…ÁQÉ¥•È€ô™…±Í”ì(€€€€€€€€€€€ô((¥™¹‘•˜E}=M}%=L(€€€€€€€€€€€¥˜€¡¥Á¡½¹•}Í½­•Ð€˜˜¥Á¡½¹•}Í½­•Ð´ùÍÑ…Ñ” ¤€ôôE‰ÍÑÉ…ÑM½­•Ðèé½¹¹•Ñ•‘MÑ…Ñ”¤ì(€€€€€€€€€€€€€€€EM•ÑÑ¥¹Ìµ‘¹Í}Í•ÑÑ¥¹Ìì(€€€€€€€€€€€€€€€‰½½°…Ñ¥Ù•=¹±ä€ôµ‘¹Í}Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…±½É¥•Í}…Ñ¥Ù•}½¹±ä°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…±½É¥•Í}…Ñ¥Ù•}½¹±ä¤¹Ñ½	½½° ¤ì(€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€EMÑÉ¥¹œÑ½M•¹€ô(€€€€€€€€€€€€€€€€€€€€‰M9HõA!Hôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€ˆ-0ôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹Ù…±Õ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€¡…Ñ¥Ù•=¹±ä€ü€ˆQ=Q1-0ôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÑ½Ñ…±…±½É¥•Ì ¤¹Ù…±Õ” ¤¤€è€ˆˆ¤€¬(€€€€€€€€€€€€€€€€€€€€ˆ	ôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹Ù…±Õ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€ˆMAôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€ˆA]Hôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹Ù…±Õ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€ˆôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹Ù…±Õ” ¤¤€¬(€€€€€€€€€€€€€€€€€€€€ˆ=<ôˆ€¬EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤¤€¬€ˆŒˆì(€€€€€€€€€€€€€€€¥¹ÐÝÉ¥Ñ”€ô¥Á¡½¹•}Í½­•Ð´ùÝÉ¥Ñ”¡Ñ½M•¹¹Ñ½1½…°á	¥Ð ¤°Ñ½M•¹¹±•¹Ñ  ¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰¥Á¡½¹•}Í½­•ÐÍ•¹€ˆ€ððÝÉ¥Ñ”€ððÑ½M•¹ì(€€€€€€€€€€€ô(•¹‘¥˜(€€€€€€€ô(€€€€€€€•µ¥ÐÝ½É­½ÕÑMÑ…ÉÑ…Ñ•¡…¹•¡Ý½É­½ÕÑMÑ…ÉÑ…Ñ” ¤¤ì(€€€ô((€€€•µ¥Ð¡…¹•=™‘•Ù¥” ¤ì(€€€•µ¥Ð¡…¹•=™±…À ¤ì)ô()‰½½°¡½µ•™½É´èé•Ñ•Ù¥” ¤ì((€€€ÍÑ…Ñ¥Œ‰½½°Ñ½±”€ô™…±Í”ì(€€€¥˜€ …Ñ¡¥Ì´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì((€€€€€€€€¼¼Ñ½±¥¹œÑ¡”‰±Õ•Ñ½½Ñ ¥½¸(€€€€€€€Ñ½±”€ô€…Ñ½±”ì(€€€€€€€É•ÑÕÉ¸Ñ½±”ì(€€€ô(€€€É•ÑÕÉ¸Ñ¡¥Ì´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½¹¹•Ñ• ¤ì)ô()‰½½°¡½µ•™½É´èé•Ñ1…À ¤ì(€€€¥˜€ …Ñ¡¥Ì´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì((€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()EMÑÉ¥¹œ¡½µ•™½É´èé•Ñ¥±•9…µ•É½µ½¹Ñ•¹ÑUÉ¤¡½¹ÍÐEMÑÉ¥¹œ€™ÕÉ¥MÑÉ¥¹œ¤ì(€€€Å•‰Õœ ¤€ðð€‰•Ñ¥±•9…µ•É½µ½¹Ñ•¹ÑUÉ¤ˆ€ððÕÉ¥MÑÉ¥¹œì(€€€¥˜ …ÕÉ¥MÑÉ¥¹œ¹ÍÑ…ÉÑÍ]¥Ñ  ‰½¹Ñ•¹Ðˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ÕÉ¥MÑÉ¥¹œì(€€€ô(¥™‘•˜E}=M}9I=%((€€€E¹‘É½¥‘)¹¥=‰©•Ð©UÉ¥MÑÉ¥¹œ€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡ÕÉ¥MÑÉ¥¹œ¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©UÉ¤€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥=‰©•Ñ5•Ñ¡½ ‰…¹‘É½¥½¹•Ð½UÉ¤ˆ°€‰Á…ÉÍ”ˆ°€ˆ¡1©…Ù„½±…¹œ½MÑÉ¥¹œì¥1…¹‘É½¥½¹•Ð½UÉ¤ìˆ°©UÉ¥MÑÉ¥¹œ¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰UÉ¤¹Á…ÉÍ”ˆ¤ñð€…©UÉ¤¹¥ÍY…±¥ ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±±‰…­¥±•9…µ•É½µUÉ¤¡ÕÉ¥MÑÉ¥¹œ¤ì(€€€ô(€€€E¹‘É½¥‘)¹¥=‰©•ÐÉ•ÍÕ±Ð€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥=‰©•Ñ5•Ñ¡½ (€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½½¹Ñ•¹Ñ!•±Á•Èˆ°(€€€€€€€€‰•Ñ¥±•9…µ”ˆ°(€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1…¹‘É½¥½¹•Ð½UÉ¤ì¥1©…Ù„½±…¹œ½MÑÉ¥¹œìˆ°(€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°(€€€€€€€©UÉ¤¹½‰©•Ð ¤¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰½¹Ñ•¹Ñ!•±Á•È¹•Ñ¥±•9…µ”ˆ¤ñð€…É•ÍÕ±Ð¹¥ÍY…±¥ ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±±‰…­¥±•9…µ•É½µUÉ¤¡ÕÉ¥MÑÉ¥¹œ¤ì(€€€ô((€€€EMÑÉ¥¹œ™¥±•9…µ”€ôÉ•ÍÕ±Ð¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€¡™¥±•9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€™¥±•9…µ”€ô™…±±‰…­¥±•9…µ•É½µUÉ¤¡ÕÉ¥MÑÉ¥¹œ¤ì(€€€ô(€€€É•ÑÕÉ¸™¥±•9…µ”ì(•±Í”(€€€É•ÑÕÉ¸ÕÉ¥MÑÉ¥¹œì(•¹‘¥˜)ô()EMÑÉ¥¹œ¡½µ•™½É´èé½Áå¹‘É½¥‘½¹Ñ•¹ÑÍUI$¡EUÉ°™¥±”°EMÑÉ¥¹œÍÕ‰™½±‘•È¤ì(¥™‘•˜E}=M}9I=%€€€€€€€€(€€€Å•‰Õœ ¤€ðð€‰¹‘É½¥Y•ÉÍ¥½¸èˆ€ððE=Á•É…Ñ¥¹MåÍÑ•µY•ÉÍ¥½¸èéÕÉÉ•¹Ð ¤ì(€€€½¹ÍÐEMÑÉ¥¹œÍ½ÕÉ•A…Ñ €ôEEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±”¤ì(€€€½¹ÍÐEMÑÉ¥¹œ‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬ÍÕ‰™½±‘•È€¬€ˆ¼ˆì(€€€E¥È ¤¹µ­Á…Ñ ¡‘•ÍÑ¥¹…Ñ¥½¹¥È¤ì((€€€¥˜€ …Í½ÕÉ•A…Ñ ¹¥ÍµÁÑä ¤€˜˜Í½ÕÉ•A…Ñ ¹ÍÑ…ÉÑÍ]¥Ñ ¡‘•ÍÑ¥¹…Ñ¥½¹¥È¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰¹¼¹••Ñ¼½Áä™¥±”°Ñ¡”™¥±”¥Ì…±É•…‘ä¥¸EhÍÕ‰™½±‘•Èˆ€ðð™¥±”€ððÍÕ‰™½±‘•Èì(€€€€€€€É•ÑÕÉ¸Í½ÕÉ•A…Ñ ì(€€€ô((€€€EMÑÉ¥¹œ™¥±•¹…µ”ì(€€€¥˜€¡™¥±”¹Ñ½MÑÉ¥¹œ ¤¹ÍÑ…ÉÑÍ]¥Ñ ¡EMÑÉ¥¹1¥Ñ•É…° ‰½¹Ñ•¹Ðˆ¤¤¤ì(€€€€€€€™¥±•¹…µ”€ô•Ñ¥±•9…µ•É½µ½¹Ñ•¹ÑUÉ¤¡™¥±”¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€ô(€€€¥˜€¡™¥±•¹…µ”¹¥ÍµÁÑä ¤€˜˜€…Í½ÕÉ•A…Ñ ¹¥ÍµÁÑä ¤¤ì(€€€€€€€™¥±•¹…µ”€ôE¥±•%¹™¼¡Í½ÕÉ•A…Ñ ¤¹™¥±•9…µ” ¤ì(€€€ô(€€€¥˜€¡™¥±•¹…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€™¥±•¹…µ”€ôE¥±•%¹™¼¡™¥±”¹™¥±•9…µ” ¤¤¹™¥±•9…µ” ¤ì(€€€ô(€€€¥˜€¡™¥±•¹…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€™¥±•¹…µ”€ôEMÑÉ¥¹1¥Ñ•É…° ‰¥µÁ½ÉÑ•‘}™¥±”ˆ¤ì(€€€ô((€€€½¹ÍÐEMÑÉ¥¹œ‘•ÍÐ€ô‘•ÍÑ¥¹…Ñ¥½¹¥È€¬™¥±•¹…µ”ì(€€€Å•‰Õœ ¤€ðð™¥±”¹™¥±•9…µ” ¤€ððÍ½ÕÉ•A…Ñ €ðð™¥±•¹…µ”ì(€€€E¥±”èéÉ•µ½Ù”¡‘•ÍÐ¤ì((€€€¥˜€¡™¥±”¹Ñ½MÑÉ¥¹œ ¤¹ÍÑ…ÉÑÍ]¥Ñ ¡EMÑÉ¥¹1¥Ñ•É…° ‰½¹Ñ•¹Ðˆ¤¤¤ì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð©UÉ¥MÑÉ¥¹œ€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡™¥±”¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð©UÉ¤€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥=‰©•Ñ5•Ñ¡½ (€€€€€€€€€€€€‰…¹‘É½¥½¹•Ð½UÉ¤ˆ°€‰Á…ÉÍ”ˆ°€ˆ¡1©…Ù„½±…¹œ½MÑÉ¥¹œì¥1…¹‘É½¥½¹•Ð½UÉ¤ìˆ°©UÉ¥MÑÉ¥¹œ¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€€€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰UÉ¤¹Á…ÉÍ”™½È½Áäˆ¤ñð€…©UÉ¤¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€Å]…É¹¥¹œ ¤€ðð€‰U¹…‰±”Ñ¼Á…ÉÍ”½¹Ñ•¹ÐUI$™½È½Áäˆ€ðð™¥±”ì(€€€€€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹œ ¤ì(€€€€€€€ô((€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð©•ÍÐ€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡‘•ÍÐ¤ì(€€€€€€€©‰½½±•…¸½Á¥•€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñ©‰½½±•…¸ø (€€€€€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½½¹Ñ•¹Ñ!•±Á•Èˆ°(€€€€€€€€€€€€‰½Áå½¹Ñ•¹ÑQ½¥±”ˆ°(€€€€€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1…¹‘É½¥½¹•Ð½UÉ¤í1©…Ù„½±…¹œ½MÑÉ¥¹œì¥hˆ°(€€€€€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°(€€€€€€€€€€€©UÉ¤¹½‰©•Ð ¤°(€€€€€€€€€€€©•ÍÐ¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€€€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰½¹Ñ•¹Ñ!•±Á•È¹½Áå½¹Ñ•¹ÑQ½¥±”ˆ¤¤ì(€€€€€€€€€€€E¥±”èéÉ•µ½Ù”¡‘•ÍÐ¤ì(€€€€€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹œ ¤ì(€€€€€€€ô((€€€€€€€Å•‰Õœ ¤€ðð€‰½Áå½¹Ñ•¹ÑQ½¥±”ˆ€ðð‘•ÍÐ€ððÍÑ…Ñ¥}…ÍÐñ‰½½°ø¡½Á¥•¤ì(€€€€€€€¥˜€ …½Á¥•ñð€…E¥±”èé•á¥ÍÑÌ¡‘•ÍÐ¤¤ì(€€€€€€€€€€€E¥±”èéÉ•µ½Ù”¡‘•ÍÐ¤ì(€€€€€€€€€€€É•ÑÕÉ¸EMÑÉ¥¹œ ¤ì(€€€€€€€ô(€€€€€€€É•ÑÕÉ¸‘•ÍÐì(€€€ô((€€€E¥±”™¥±•¥±”¡Í½ÕÉ•A…Ñ ¤ì(€€€‰½½°½Áä€ô™¥±•¥±”¹½Áä¡‘•ÍÐ¤ì(€€€Å•‰Õœ ¤€ðð€‰½Áäˆ€ðð‘•ÍÐ€ðð½Áä€ðð™¥±•¥±”¹•á¥ÍÑÌ ¤€ðð™¥±•¥±”¹¥ÍI•…‘…‰±” ¤ì(€€€É•ÑÕÉ¸½Áä€ü‘•ÍÐ€èEMÑÉ¥¹œ ¤ì(•¹‘¥˜(€€€É•ÑÕÉ¸™¥±”¹Ñ½MÑÉ¥¹œ ¤ì)ô()Ù½¥¡½µ•™½É´èéÁÉ½™¥±•}½Á•¹}±¥­•¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(¥™‘•˜E}=M}9I=%(€€€½¹ÍÐEMÑÉ¥¹œ½Á¥•‘¥±”€ô½Áå¹‘É½¥‘½¹Ñ•¹ÑÍUI$¡™¥±•9…µ”°€‰ÁÉ½™¥±•Ìˆ¤ì(€€€¥˜€ …½Á¥•‘¥±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€±½…‘M•ÑÑ¥¹Ì¡EUÉ°èé™É½µ1½…±¥±”¡½Á¥•‘¥±”¤¤ì(€€€ô(•±Í”(€€€E¥±”™¥±”¡EEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•9…µ”¤¤ì(€€€E¥±•%¹™¼™¥±•%¹™¼¡™¥±”¤ì(€€€‰½½°È€ô™¥±”¹½Áä¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬€‰ÁÉ½™¥±•Ì¼ˆ€¬™¥±•%¹™¼¹™¥±•9…µ” ¤¤ì(€€€Å•‰Õœ ¤€ðð€‰ÁÉ½™¥±”½Áäˆ€ððÈ€ðð•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬€‰ÁÉ½™¥±•Ì¼ˆ€¬™¥±•%¹™¼¹™¥±•9…µ” ¤ì(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èéÑÉ…¥¹ÁÉ½É…µ}½Á•¹}½Ñ¡•É}™½±‘•È¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€½¹ÍÐEMÑÉ¥¹œ½Á¥•‘¥±”€ô½Áå¹‘É½¥‘½¹Ñ•¹ÑÍUI$¡™¥±•9…µ”°€‰ÑÉ…¥¹¥¹œˆ¤ì(€€€¥˜€ …½Á¥•‘¥±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€ÑÉ…¥¹ÁÉ½É…µ}½Á•¹}±¥­•¡EUÉ°èé™É½µ1½…±¥±”¡½Á¥•‘¥±”¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÁá}½Á•¹}½Ñ¡•É}™½±‘•È¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€½¹ÍÐEMÑÉ¥¹œ½Á¥•‘¥±”€ô½Áå¹‘É½¥‘½¹Ñ•¹ÑÍUI$¡™¥±•9…µ”°€‰Áàˆ¤ì(€€€¥˜€ …½Á¥•‘¥±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€Áá}½Á•¹}±¥­•¡EUÉ°èé™É½µ1½…±¥±”¡½Á¥•‘¥±”¤¤ì(€€€ô)ô()‰½½°¡½µ•™½É´èéÍÑ…ÉÑQÉ…¥¹¥¹AÉ½É…µÉ½µ¥±”¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•A…Ñ ¤ì(€€€¥˜€¡™¥±•A…Ñ ¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô(€€€EUÉ°ÕÉ°¡™¥±•A…Ñ ¤ì(€€€¥˜€ …ÕÉ°¹¥ÍY…±¥ ¤ñð€ …ÕÉ°¹¥Í1½…±¥±” ¤€˜˜ÕÉ°¹Í¡•µ” ¤¹¥ÍµÁÑä ¤¤¤ì(€€€€€€€ÕÉ°€ôEUÉ°èé™É½µ1½…±¥±”¡™¥±•A…Ñ ¤ì(€€€ô(€€€EMÑÉ¥¹œ±½…±A…Ñ €ôEEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡ÕÉ°¤ì(€€€¥˜€¡±½…±A…Ñ ¹¥ÍµÁÑä ¤ñð€…E¥±”èé•á¥ÍÑÌ¡±½…±A…Ñ ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô(€€€ÑÉ…¥¹ÁÉ½É…µ}½Á•¹}±¥­•¡EUÉ°èé™É½µ1½…±¥±”¡±½…±A…Ñ ¤¤ì(€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ù¥Í¥Ñ]½É­½ÕÐ¤(€€€€€€€É•ÑÕÉ¸€…ÑÉ…¥¹AÉ½É…´´ù±½…‘•‘I½ÝÌ¹¥ÍµÁÑä ¤€˜˜ÑÉ…¥¹AÉ½É…´´ù™¥Ñ]½É­½ÕÑ5…Ñ¡•Í•Ù¥” ¤ì(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()Ù½¥¡½µ•™½É´èé½Á•¹¹‘É½¥‘½Õµ•¹ÑA¥­•È¡½¹ÍÐEMÑÉ¥¹œ€™­¥¹¤ì(¥™‘•˜E}=M}9I=%(€€€¥¹ÐÉ•ÅÕ•ÍÑ½‘”€ô€Àì(€€€EMÑÉ¥¹œµ¥µ•QåÁ”€ôEMÑÉ¥¹1¥Ñ•É…° ˆ¨¼¨ˆ¤ì(€€€EMÑÉ¥¹œ‘•ÍÑ¥¹…Ñ¥½¹¥Èì(€€€¥˜€¡­¥¹€ôôEMÑÉ¥¹1¥Ñ•É…° ‰ÁÉ½™¥±”ˆ¤¤ì(€€€€€€€É•ÅÕ•ÍÑ½‘”€ô¹‘É½¥‘½Õµ•¹ÑA¥­•ÉAÉ½™¥±•I•ÅÕ•ÍÑ½‘”ì(€€€€€€€‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÁÉ½™¥±•Ì¼ˆ¤ì(€€€ô•±Í”¥˜€¡­¥¹€ôôEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œˆ¤¤ì(€€€€€€€É•ÅÕ•ÍÑ½‘”€ô¹‘É½¥‘½Õµ•¹ÑA¥­•ÉQÉ…¥¹¥¹I•ÅÕ•ÍÑ½‘”ì(€€€€€€€µ¥µ•QåÁ”€ôEMÑÉ¥¹1¥Ñ•É…° ˆ¨¼¨ˆ¤ì(€€€€€€€‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œ¼ˆ¤ì(€€€ô•±Í”¥˜€¡­¥¹€ôôEMÑÉ¥¹1¥Ñ•É…° ‰Áàˆ¤¤ì(€€€€€€€É•ÅÕ•ÍÑ½‘”€ô¹‘É½¥‘½Õµ•¹ÑA¥­•ÉÁáI•ÅÕ•ÍÑ½‘”ì(€€€€€€€µ¥µ•QåÁ”€ôEMÑÉ¥¹1¥Ñ•É…° ˆ¨¼¨ˆ¤ì(€€€€€€€‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰Áà¼ˆ¤ì(€€€ô•±Í”¥˜€¡­¥¹€ôôEMÑÉ¥¹1¥Ñ•É…° ‰Í•ÑÑ¥¹Ìˆ¤¤ì(€€€€€€€É•ÅÕ•ÍÑ½‘”€ô¹‘É½¥‘½Õµ•¹ÑA¥­•ÉM•ÑÑ¥¹ÍI•ÅÕ•ÍÑ½‘”ì(€€€€€€€‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰Í•ÑÑ¥¹Ì¼ˆ¤ì(€€€ô•±Í”¥˜€¡­¥¹€ôôEMÑÉ¥¹1¥Ñ•É…° ‰™¥Ðˆ¤¤ì(€€€€€€€É•ÅÕ•ÍÑ½‘”€ô¹‘É½¥‘½Õµ•¹ÑA¥­•É¥ÑI•ÅÕ•ÍÑ½‘”ì(€€€€€€€‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰™¥Ð¼ˆ¤ì(€€€ô•±Í”ì(€€€€€€€Å]…É¹¥¹œ ¤€ðð€‰U¹­¹½Ý¸¹‘É½¥‘½Õµ•¹ÐÁ¥­•È­¥¹ˆ€ðð­¥¹ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…5¥µ•QåÁ”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡µ¥µ•QåÁ”¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…•ÍÑ¥¹…Ñ¥½¹¥È€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡‘•ÍÑ¥¹…Ñ¥½¹¥È¤ì(€€€EÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±5•Ñ¡½ñÙ½¥ø ‰½Á•¹½Õµ•¹ÑA¥­•Èˆ°€ˆ¡1©…Ù„½±…¹œ½MÑÉ¥¹œí%1©…Ù„½±…¹œ½MÑÉ¥¹œì¥Xˆ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€©…Ù…5¥µ•QåÁ”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°É•ÅÕ•ÍÑ½‘”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€©…Ù…•ÍÑ¥¹…Ñ¥½¹¥È¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰ÕÍÑ½µEÑÑ¥Ù¥Ñä¹½Á•¹½Õµ•¹ÑA¥­•Èˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(•±Í”(€€€E}U9UM¡­¥¹¤(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé¡…¹‘±•¹‘É½¥‘½Õµ•¹ÑA¥­•¡¥¹ÐÉ•ÅÕ•ÍÑ½‘”°½¹ÍÐEMÑÉ¥¹œ€™±½…±A…Ñ ¤ì(¥™‘•˜E}=M}9I=%(€€€€¼¼Ñ¡”)…Ù„Í¥‘”…±É•…‘ä½Á¥•Ñ¡”Ý½É­½ÕÑÌ¥¹Ñ¼Ñ¡”™¥Ð™½±‘•ÈìÑ¡”™½±‘•È¥µÁ½ÉÐ(€€€€¼¼Á…ÍÍ•Ì½¹”Á…Ñ Á•È±¥¹”(€€€¥˜€¡É•ÅÕ•ÍÑ½‘”€ôô¹‘É½¥‘½Õµ•¹ÑA¥­•É¥ÑI•ÅÕ•ÍÑ½‘”ñð(€€€€€€€É•ÅÕ•ÍÑ½‘”€ôô¹‘É½¥‘½Õµ•¹ÑA¥­•É¥Ñ½±‘•ÉI•ÅÕ•ÍÑ½‘”¤ì(€€€€€€€¥µÁ½ÉÑ¥Ñ¥±•ÍQ½!¥ÍÑ½Éä¡±½…±A…Ñ ¹ÍÁ±¥Ð¡E1…Ñ¥¸Å¡…È q¸œ¤°EÐèéM­¥ÁµÁÑåA…ÉÑÌ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€¥˜€¡É•ÅÕ•ÍÑ½‘”€ôô¹‘É½¥‘½Õµ•¹ÑA¥­•ÉI•ÍÑ½É•½±‘•ÉI•ÅÕ•ÍÑ½‘”¤ì(€€€€€€€€¼¼Ñ¡”Á…ÍÌ¥Ì½Ù•ÈèÑ¡”ÁÉ½É•ÍÌÑ¡”)…Ù„Í¥‘”Á…ÍÍ•‰•™½É”Ñ¡¥ÌÉ•ÍÕ±Ð½•Ì…Ý…ä(€€€€€€€Í•Ñ½±‘•ÉI•ÍÑ½É•AÉ½É•ÍÌ À°€À¤ì(€€€€€€€½¹ÍÐ¥¹ÐÉ•ÍÑ½É•€ôÉ•ÍÑ½É•‘¥±•½Õ¹Ð¡±½…±A…Ñ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰™¥±•Ì½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°É•ÍÑ½É•èˆ€ððÉ•ÍÑ½É•ì(€€€€€€€½¹ÍÐ‰½½°ÅÕ¥•Ð€ôµ}™½±‘•ÉI•ÍÑ½É•EÕ¥•Ðì(€€€€€€€µ}™½±‘•ÉI•ÍÑ½É•EÕ¥•Ð€ô™…±Í”ì(€€€€€€€€¼¼Ñ¡”Á¥­•Èµ…ä¡…Ù”Í…Ù•„É…¹Ð½¸Ñ¡”Eh™½±‘•ÈèÑ¡”É•ÍÑ½É”‰ÕÑÑ½¹Ì¼(€€€€€€€ÕÁ‘…Ñ•Eé½±‘•ÉÉ…¹ÑM…Ù• ¤ì(€€€€€€€¥˜€¡É•ÍÑ½É•€ø€À¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰¥±•Ì½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±±…Ñ¥½¸É•ÍÑ½É•è€”Ä¸ˆ¤¹…Éœ¡É•ÍÑ½É•¤¤ì(€€€€€€€ô•±Í”¥˜€ …ÅÕ¥•Ð¤ì(€€€€€€€€€€€€¼¼¹½Ñ¡¥¹œ½È½¹±ä‘•±•Ñ¥½¸µ…É­•ÉÌ€ ¹‘•±•Ñ•‘|¤É•ÍÑ½É•èÑ¡”ÕÍ•È…Í­•°Í¼Í…äÍ¼(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰9¼™¥±•Ì½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±±…Ñ¥½¸Ý•É”™½Õ¹¸ˆ¤¤ì(€€€€€€€ô•±Í”¥˜€¡ÅÕ¥•Ð€˜˜Åé½±‘•É!…Í1½­•‘¥±•Ì ¤¤ì(€€€€€€€€€€€€¼¼Ñ¡”Í…Ù•É…¹ÐÉ•ÍÑ½É•¹½Ñ¡¥¹œ€¡™½±‘•Èµ½Ù•½ÈÉ•¹…µ•¤èÑ¡”ÕÍ•ÈÁ¥­Ì¥Ð……¥¸(€€€€€€€€€€€•µ¥Ð™½±‘•ÉI•ÍÑ½É•=™™•ÉI•ÅÕ•ÍÑ• ¤ì(€€€€€€€ô(€€€€€€€€¼¼¹½Ñ¡¥¹œ¡…¹•¥¸Ñ¡”™½±‘•ÉÌèÑ¡”±¥ÍÑÌ­••ÀÑ¡•¥ÈÁ±…”(€€€€€€€¥˜€ …±½…±A…Ñ ¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€•µ¥Ð™½±‘•É¥±•ÍI•ÍÑ½É• ¤ì(€€€€€€€ô(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€¥˜€¡±½…±A…Ñ ¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å]…É¹¥¹œ ¤€ðð€‰¹‘É½¥‘½Õµ•¹ÐÁ¥­•ÈÉ•ÑÕÉ¹••µÁÑä±½…°Á…Ñ ™½ÈÉ•ÅÕ•ÍÐ½‘”ˆ€ððÉ•ÅÕ•ÍÑ½‘”ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰Q¡”™¥±”½Õ±¹½Ð‰”½Á¥•Ñ¼Ñ¡”Eh™½±‘•È¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€½¹ÍÐEUÉ°±½…±UÉ°€ôEUÉ°èé™É½µ1½…±¥±”¡±½…±A…Ñ ¤ì(€€€EMÑÉ¥¹œ­¥¹ì(€€€ÍÝ¥Ñ €¡É•ÅÕ•ÍÑ½‘”¤ì(€€€…Í”¹‘É½¥‘½Õµ•¹ÑA¥­•ÉAÉ½™¥±•I•ÅÕ•ÍÑ½‘”è(€€€€€€€­¥¹€ôEMÑÉ¥¹1¥Ñ•É…° ‰ÁÉ½™¥±”ˆ¤ì(€€€€€€€‰É•…¬ì(€€€…Í”¹‘É½¥‘½Õµ•¹ÑA¥­•ÉQÉ…¥¹¥¹I•ÅÕ•ÍÑ½‘”è(€€€€€€€­¥¹€ôEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œˆ¤ì(€€€€€€€‰É•…¬ì(€€€…Í”¹‘É½¥‘½Õµ•¹ÑA¥­•ÉÁáI•ÅÕ•ÍÑ½‘”è(€€€€€€€­¥¹€ôEMÑÉ¥¹1¥Ñ•É…° ‰Áàˆ¤ì(€€€€€€€‰É•…¬ì(€€€…Í”¹‘É½¥‘½Õµ•¹ÑA¥­•ÉM•ÑÑ¥¹ÍI•ÅÕ•ÍÑ½‘”è(€€€€€€€­¥¹€ôEMÑÉ¥¹1¥Ñ•É…° ‰Í•ÑÑ¥¹Ìˆ¤ì(€€€€€€€‰É•…¬ì(€€€‘•™…Õ±Ðè(€€€€€€€Å]…É¹¥¹œ ¤€ðð€‰U¹­¹½Ý¸¹‘É½¥‘½Õµ•¹ÐÁ¥­•ÈÉ•ÅÕ•ÍÐ½‘”ˆ€ððÉ•ÅÕ•ÍÑ½‘”€ðð±½…±A…Ñ ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€•µ¥Ð…¹‘É½¥‘½Õµ•¹ÑA¥­•¡­¥¹°±½…±UÉ°¤ì(•±Í”(€€€E}U9UM¡É•ÅÕ•ÍÑ½‘”¤(€€€E}U9UM¡±½…±A…Ñ ¤(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé¥µÁ½ÉÑ¥Ñ¥±”¡½¹ÍÐEUÉ°€™™¥±•UÉ°¤ì(€€€½¹ÍÐEMÑÉ¥¹œÍ½ÕÉ•A…Ñ €ôEEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•UÉ°¤ì(€€€½¹ÍÐE¥±•%¹™¼Í½ÕÉ”¡Í½ÕÉ•A…Ñ ¤ì(€€€¥˜€¡Í½ÕÉ•A…Ñ ¹¥ÍµÁÑä ¤ñð€…Í½ÕÉ”¹¥Í¥±” ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰Q¡”Ý½É­½ÕÐ™¥±”½Õ±¹½Ð‰”½Á•¹•¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€½¹ÍÐEMÑÉ¥¹œ‘•ÍÑ¥¹…Ñ¥½¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰™¥Ð¼ˆ¤ì(€€€E¥È ¤¹µ­Á…Ñ ¡‘•ÍÑ¥¹…Ñ¥½¹¥È¤ì(€€€¥˜€¡Í½ÕÉ”¹…‰Í½±ÕÑ•A…Ñ  ¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¼ˆ¤€ôô‘•ÍÑ¥¹…Ñ¥½¹¥È¤ì(€€€€€€€¥µÁ½ÉÑ¥Ñ¥±•ÍQ½!¥ÍÑ½Éä¡EMÑÉ¥¹1¥ÍÐ ¤€ððÍ½ÕÉ•A…Ñ ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼­••À…¹äÝ½É­½ÕÐÝ¥Ñ Ñ¡”Í…µ”™¥±”¹…µ”èÍ…µ”¹…µ”…¹Í¥é”¥ÌÑ¡”Í…µ”Ý½É­½ÕÐ°(€€€€¼¼½Ñ¡•ÉÝ¥Í”Ñ¡”½Áä•ÑÌ„™É•”€‰}8ˆ¹…µ”(€€€EMÑÉ¥¹œ‘•ÍÑ¥¹…Ñ¥½¸ì(€€€™½È€¡¥¹Ð…ÑÑ•µÁÐ€ô€Àì…ÑÑ•µÁÐ€ð€ÄÀÀ€˜˜‘•ÍÑ¥¹…Ñ¥½¸¹¥ÍµÁÑä ¤ì…ÑÑ•µÁÐ¬¬¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œ…¹‘¥‘…Ñ”€ô‘•ÍÑ¥¹…Ñ¥½¹¥È€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¡…ÑÑ•µÁÐ€ôô€À€üÍ½ÕÉ”¹™¥±•9…µ” ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹1¥Ñ•É…° ˆ”Å|”È¸”Ìˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡Í½ÕÉ”¹½µÁ±•Ñ•	…Í•9…µ” ¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡…ÑÑ•µÁÐ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡Í½ÕÉ”¹ÍÕ™™¥à ¤¤¤ì(€€€€€€€¥˜€¡E¥±•%¹™¼èé•á¥ÍÑÌ¡…¹‘¥‘…Ñ”¤¤ì(€€€€€€€€€€€¥˜€¡E¥±•%¹™¼¡…¹‘¥‘…Ñ”¤¹Í¥é” ¤€ôôÍ½ÕÉ”¹Í¥é” ¤¤ì(€€€€€€€€€€€€€€€‘•ÍÑ¥¹…Ñ¥½¸€ô…¹‘¥‘…Ñ”ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”¥˜€¡E¥±”èé½Áä¡Í½ÕÉ•A…Ñ °…¹‘¥‘…Ñ”¤¤ì(€€€€€€€€€€€‘•ÍÑ¥¹…Ñ¥½¸€ô…¹‘¥‘…Ñ”ì(€€€€€€€ô(€€€ô(€€€¥˜€¡‘•ÍÑ¥¹…Ñ¥½¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰Q¡”Ý½É­½ÕÐ™¥±”½Õ±¹½Ð‰”½Á¥•¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€¥µÁ½ÉÑ¥Ñ¥±•ÍQ½!¥ÍÑ½Éä¡EMÑÉ¥¹1¥ÍÐ ¤€ðð‘•ÍÑ¥¹…Ñ¥½¸¤ì)ô((¼¼Q¡”¡¥ÍÑ½Éä‘…Ñ…‰…Í”¥Ì½¹±ä„…¡”½˜Ñ¡”€¹™¥Ð™¥±•Ì¸™Ñ•ÈÑ¡”…ÁÀ¥ÌÉ•¥¹ÍÑ…±±•½¸(¼¼¹‘É½¥€ÄÐ¬°‘‘ˆ¹ÍÅ±¥Ñ”¥¸½Õµ•¹ÑÌ½Eh‰•±½¹ÌÑ¼Ñ¡”ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°è¥Ð…¸‰”¹•¥Ñ¡•È(¼¼½Á•¹•¹½ÈÉ•µ½Ù•¹½ÈÉ•Á±…•¸¹•Ü‘…Ñ…‰…Í”¥ÌÑ¡•¸­•ÁÐ¹•áÐÑ¼¥Ð€¡‘‘ˆ´Ä¹ÍÅ±¥Ñ”°€¸¸¸¤(¼¼…¹™¥±±•……¥¸™É½´Ñ¡”€¹™¥Ð™¥±•Ìì½¹”„™½±‘•È¥µÁ½ÉÐ¡…ÌÉ•µ½Ù•Ñ¡”½±‘‘ˆ¹ÍÅ±¥Ñ”°(¼¼Ñ¡”¹•áÐÍÑ…ÉÐ½•Ì‰…¬Ñ¼Ñ¡…Ð¹…µ”…¹‘É½ÁÌÑ¡”ÍÁ…É”½¹•Ì¸ÍÁ…É”±•™Ð‰ä…¸•…É±¥•È(¼¼¥¹ÍÑ…±°¥Ì±½­•Ñ¡”Í…µ”Ý…ä°Í¼Ý¥Ñ •Ù•Éä¹…µ”Ñ…­•¸Ñ¡”‘…Ñ…‰…Í”½•ÌÑ¼Ñ¡”ÁÉ¥Ù…Ñ”(¼¼™½±‘•È½˜Ñ¡”…ÁÀ¥¹ÍÑ•…¸)EMÑÉ¥¹œ¡½µ•™½É´èé¡¥ÍÑ½Éå…Ñ…‰…Í•A…Ñ  ¤ì(€€€½¹ÍÐEMÑÉ¥¹œ‘¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì(€€€½¹ÍÐEMÑÉ¥¹œµ…¥¹A…Ñ €ô‘¥È€¬EMÑÉ¥¹1¥Ñ•É…° ‰‘‘ˆ¹ÍÅ±¥Ñ”ˆ¤ì(€€€EMÑÉ¥¹œ¡½Í•¸ì(€€€™½È€¡¥¹Ð¤€ô€Àì¤€ð€ÈÀ€˜˜¡½Í•¸¹¥ÍµÁÑä ¤ì¤¬¬¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œÁ…Ñ €ô¤€ôô€À€üµ…¥¹A…Ñ €è‘¥È€¬EMÑÉ¥¹1¥Ñ•É…° ‰‘‘ˆ´”Ä¹ÍÅ±¥Ñ”ˆ¤¹…Éœ¡¤¤ì(€€€€€€€½¹ÍÐ‰½½°•á¥ÍÑ•€ôE¥±•%¹™¼¡Á…Ñ ¤¹Í¥é” ¤€ø€Àì(€€€€€€€E¥±”™¥±”¡Á…Ñ ¤ì(€€€€€€€¥˜€¡™¥±”¹½Á•¸¡E%=•Ù¥”èéI•…‘]É¥Ñ”¤¤ì(€€€€€€€€€€€™¥±”¹±½Í” ¤ì(€€€€€€€€€€€¡½Í•¸€ôÁ…Ñ ì(€€€€€€€€€€€µ}¡¥ÍÑ½Éå…Ñ…‰…Í•%Í9•Ü€ô€…•á¥ÍÑ•ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰¡¥ÍÑ½Éä‘…Ñ…‰…Í”¹½ÐÕÍ…‰±”èˆ€ððÁ…Ñ €ðð™¥±”¹•ÉÉ½ÉMÑÉ¥¹œ ¤ì(€€€€€€€ô(€€€ô(€€€¥˜€¡¡½Í•¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œÁÉ¥Ù…Ñ•¥È€ôEMÑ…¹‘…É‘A…Ñ¡ÌèéÝÉ¥Ñ…‰±•1½…Ñ¥½¸¡EMÑ…¹‘…É‘A…Ñ¡ÌèéÁÁ…Ñ…1½…Ñ¥½¸¤ì(€€€€€€€E¥È ¤¹µ­Á…Ñ ¡ÁÉ¥Ù…Ñ•¥È¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œÁÉ¥Ù…Ñ•A…Ñ €ôÁÉ¥Ù…Ñ•¥È€¬EMÑÉ¥¹1¥Ñ•É…° ˆ½‘‘ˆ¹ÍÅ±¥Ñ”ˆ¤ì(€€€€€€€µ}¡¥ÍÑ½Éå…Ñ…‰…Í•%Í9•Ü€ôE¥±•%¹™¼¡ÁÉ¥Ù…Ñ•A…Ñ ¤¹Í¥é” ¤€ôô€Àì(€€€€€€€Å•‰Õœ ¤€ðð€‰¡¥ÍÑ½Éä‘…Ñ…‰…Í”èˆ€ððÁÉ¥Ù…Ñ•A…Ñ €ðð€‰¹•Üèˆ€ððµ}¡¥ÍÑ½Éå…Ñ…‰…Í•%Í9•Ü(€€€€€€€€€€€€€€€€€ðð€ˆ¡•Ù•Éä¹…µ”¥¸Ñ¡”Eh™½±‘•È¥ÌÑ…­•¸¤ˆì(€€€€€€€É•ÑÕÉ¸ÁÉ¥Ù…Ñ•A…Ñ ì(€€€ô(€€€¥˜€¡¡½Í•¸€ôôµ…¥¹A…Ñ ¤ì(€€€€€€€E¥É%Ñ•É…Ñ½ÈÍÁ…É”¡‘¥È°EMÑÉ¥¹1¥ÍÐ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰‘‘ˆ´¨¹ÍÅ±¥Ñ”¨ˆ¤°E¥Èèé¥±•Ì¤ì(€€€€€€€Ý¡¥±”€¡ÍÁ…É”¹¡…Í9•áÐ ¤¤ì(€€€€€€€€€€€E¥±”èéÉ•µ½Ù”¡ÍÁ…É”¹¹•áÐ ¤¤ì(€€€€€€€ô(€€€€€€€½¹ÍÐEMÑÉ¥¹œÁÉ¥Ù…Ñ•A…Ñ €ô(€€€€€€€€€€€EMÑ…¹‘…É‘A…Ñ¡ÌèéÝÉ¥Ñ…‰±•1½…Ñ¥½¸¡EMÑ…¹‘…É‘A…Ñ¡ÌèéÁÁ…Ñ…1½…Ñ¥½¸¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ½‘‘ˆ¹ÍÅ±¥Ñ”ˆ¤ì(€€€€€€€E¥±”èéÉ•µ½Ù”¡ÁÉ¥Ù…Ñ•A…Ñ €¬EMÑÉ¥¹1¥Ñ•É…° ˆµ©½ÕÉ¹…°ˆ¤¤ì(€€€€€€€E¥±”èéÉ•µ½Ù”¡ÁÉ¥Ù…Ñ•A…Ñ ¤ì(€€€ô(€€€Å•‰Õœ ¤€ðð€‰¡¥ÍÑ½Éä‘…Ñ…‰…Í”èˆ€ðð¡½Í•¸€ðð€‰¹•Üèˆ€ððµ}¡¥ÍÑ½Éå…Ñ…‰…Í•%Í9•Üì(€€€É•ÑÕÉ¸¡½Í•¸ì)ô((¼¼™Ñ•È„É•¥¹ÍÑ…±°€¡¹‘É½¥€ÄÐ¬¤Ñ¡”™¥±•Ì„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°±•™Ð¥¸Ñ¡”Eh™½±‘•ÈÍÑ¥±°(¼¼…¹ÍÝ•ÈÑ¼Ñ¡•¥È¹…µ•Ì‰ÕÐ…¹¹½Ð‰”½Á•¹•°…¹Ñ¡”™½±‘•È±¥ÍÑÌ±•…Ù”Ñ¡•´½ÕÐ¸Q¡”‰Õ¹‘±•(¼¼ÁÉ½É…µÌ…¹A`É½ÕÑ•Ì°…±Ý…åÌ½Á¥•…ÐÑ¡”™¥ÉÍÐÍÑ…ÉÐ°Í¡½Ü¥Ðè½¹”½˜Ñ¡•´€¡½È„(¼¼‘•±•Ñ¥½¸µ…É­•È½˜½¹”¤Ñ¡…Ð•á¥ÍÑÌ…¹‘½•Ì¹½Ð½Á•¸‰•±½¹ÌÑ¼„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°¸(¼¼M•ÑÑ¥¹Ì™¥±•Ì…¹ÁÉ½™¥±•Ì¡…Ù”¹¼‰Õ¹‘±•½¹•ÌìÑ¡”Í…µ”É•ÍÑ½É”Á…ÍÌÑ…­•ÌÑ¡•´…±½¹œ¸)‰½½°¡½µ•™½É´èéÅé½±‘•É!…Í1½­•‘¥±•Ì ¤ì(¥™‘•˜E}=M}9I=%(€€€½¹ÍÐEMÑÉ¥¹œÑÉ…¥¹¥¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œ¼ˆ¤ì(€€€EMÑÉ¥¹1¥ÍÐÁ…Ñ¡Ìì(€€€E¥É%Ñ•É…Ñ½È¥ÑiÝ¼¡EMÑÉ¥¹1¥Ñ•É…° ˆè½éÝ¼¼ˆ¤¤ì(€€€Ý¡¥±”€¡¥ÑiÝ¼¹¡…Í9•áÐ ¤¤ì(€€€€€€€¥ÑiÝ¼¹¹•áÐ ¤ì(€€€€€€€Á…Ñ¡Ì€ððÑÉ…¥¹¥¹¥È€¬¥ÑiÝ¼¹™¥±•9…µ” ¤€ððÑÉ…¥¹¥¹¥È€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¹‘•±•Ñ•‘|ˆ¤€¬¥ÑiÝ¼¹™¥±•9…µ” ¤ì(€€€ô(€€€½¹ÍÐEMÑÉ¥¹œÁá¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰Áà¼ˆ¤ì(€€€E¥É%Ñ•É…Ñ½È¥ÑÁà¡EMÑÉ¥¹1¥Ñ•É…° ˆè½Áà¼ˆ¤¤ì(€€€Ý¡¥±”€¡¥ÑÁà¹¡…Í9•áÐ ¤¤ì(€€€€€€€¥ÑÁà¹¹•áÐ ¤ì(€€€€€€€Á…Ñ¡Ì€ððÁá¥È€¬¥ÑÁà¹™¥±•9…µ” ¤€ððÁá¥È€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¹‘•±•Ñ•‘|ˆ¤€¬¥ÑÁà¹™¥±•9…µ” ¤ì(€€€ô(€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™Á…Ñ €èÁ…Ñ¡Ì¤ì(€€€€€€€E¥±”™¥±”¡Á…Ñ ¤ì(€€€€€€€¥˜€¡™¥±”¹•á¥ÍÑÌ ¤€˜˜€…™¥±”¹½Á•¸¡E%=•Ù¥”èéI•…‘=¹±ä¤¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Eh™½±‘•Èè™¥±”½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°ˆ€ððÁ…Ñ ì(€€€€€€€€€€€É•ÑÕÉ¸ÑÉÕ”ì(€€€€€€€ô(€€€ô(•¹‘¥˜(€€€É•ÑÕÉ¸™…±Í”ì)ô()‰½½°¡½µ•™½É´èéÍÑ…ÉÑ½±‘•ÉI•ÍÑ½É”¡‰½½°…±±½ÝA¥­•È¤ì(¥™‘•˜E}=M}9I=%(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…•ÍÑ¥¹…Ñ¥½¹¥È€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤¤ì(€€€½¹ÍÐ©‰½½±•…¸ÍÑ…ÉÑ•€ôEÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±5•Ñ¡½ñ©‰½½±•…¸ø (€€€€€€€€‰½Á•¹I•ÍÑ½É•½±‘•ÉA¥­•Èˆ°€ˆ¡%1©…Ù„½±…¹œ½MÑÉ¥¹œíh¥hˆ°¹‘É½¥‘½Õµ•¹ÑA¥­•ÉI•ÍÑ½É•½±‘•ÉI•ÅÕ•ÍÑ½‘”°(€€€€€€€©…Ù…•ÍÑ¥¹…Ñ¥½¹¥È¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°ÍÑ…Ñ¥}…ÍÐñ©‰½½±•…¸ø¡…±±½ÝA¥­•È¤¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰ÕÍÑ½µEÑÑ¥Ù¥Ñä¹½Á•¹I•ÍÑ½É•½±‘•ÉA¥­•Èˆ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô(€€€É•ÑÕÉ¸ÍÑ…ÉÑ•ì(•±Í”(€€€E}U9UM¡…±±½ÝA¥­•È¤(€€€É•ÑÕÉ¸™…±Í”ì(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èéÕÁ‘…Ñ•Eé½±‘•ÉÉ…¹ÑM…Ù• ¤ì(¥™‘•˜E}=M}9I=%(€€€½¹ÍÐ©‰½½±•…¸Í…Ù•€ôEÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±5•Ñ¡½ñ©‰½½±•…¸ø ‰¡…ÍEé½±‘•ÉÉ…¹Ðˆ°€ˆ ¥hˆ¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰ÕÍÑ½µEÑÑ¥Ù¥Ñä¹¡…ÍEé½±‘•ÉÉ…¹Ðˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€€¼¼Ñ¡”Í…µ”¡½¥”½˜™½±‘•È…Ì•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì‰•™½É”¹‘É½¥€ÄÄÑ¡”™¥±•Ì½˜„(€€€€¼¼ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°ÍÑ…äÉ•…‘…‰±”°…¹Ñ¡”™½±‘•È¥¸¹‘É½¥½‘…Ñ„½•Ì…Ý…äÝ¥Ñ Ñ¡”…ÁÀ(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€½¹ÍÐ‰½½°‘½Õµ•¹ÑÍ½±‘•È€ô(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}‘½Õµ•¹ÑÍ}™½±‘•È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹‘É½¥‘}‘½Õµ•¹ÑÍ}™½±‘•È¤¹Ñ½	½½° ¤ñð(€€€€€€€E=Á•É…Ñ¥¹MåÍÑ•µY•ÉÍ¥½¸èéÕÉÉ•¹Ð ¤€øôE=Á•É…Ñ¥¹MåÍÑ•µY•ÉÍ¥½¸¡E=Á•É…Ñ¥¹MåÍÑ•µY•ÉÍ¥½¸èé¹‘É½¥°€ÄÐ¤ì(€€€½¹ÍÐ‰½½°É•ÍÑ½É…‰±”€ô‘½Õµ•¹ÑÍ½±‘•È€˜˜EÑ¹‘É½¥èé…¹‘É½¥‘M‘­Y•ÉÍ¥½¸ ¤€øô€ÌÀì(€€€¥˜€¡µ}Åé½±‘•ÉÉ…¹ÑM…Ù•€„ôÍÑ…Ñ¥}…ÍÐñ‰½½°ø¡Í…Ù•¤ñðµ}Åé½±‘•ÉI•ÍÑ½É…‰±”€„ôÉ•ÍÑ½É…‰±”¤ì(€€€€€€€µ}Åé½±‘•ÉÉ…¹ÑM…Ù•€ôÍ…Ù•ì(€€€€€€€µ}Åé½±‘•ÉI•ÍÑ½É…‰±”€ôÉ•ÍÑ½É…‰±”ì(€€€€€€€•µ¥ÐÅé½±‘•ÉÉ…¹ÑM…Ù•‘¡…¹• ¤ì(€€€ô(•¹‘¥˜)ô((¼¼É•ÍÑ½É•™¥±•Ì…µ½¹œÑ¡”Á…Ñ¡Ì°½¹”Á•È±¥¹”°Ñ¡…ÐÑ¡”)…Ù„Í¥‘”Á…ÍÍ•Ìì‘•±•Ñ¥½¸µ…É­•ÉÌ(¼¼½˜ÁÉ½É…µÌ€ ¹‘•±•Ñ•‘|ñ¹…µ”ø¤…É”É•ÍÑ½É•Ñ½¼°‰ÕÐ…É”¹½Ð™¥±•ÌÑ¡”ÕÍ•ÈÍ••Ì)¥¹Ð¡½µ•™½É´èéÉ•ÍÑ½É•‘¥±•½Õ¹Ð¡½¹ÍÐEMÑÉ¥¹œ€™Á…Ñ¡Ì¤ì(€€€¥¹ÐÉ•ÍÑ½É•€ô€Àì(€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™Á…Ñ €èÁ…Ñ¡Ì¹ÍÁ±¥Ð¡E1…Ñ¥¸Å¡…È q¸œ¤°EÐèéM­¥ÁµÁÑåA…ÉÑÌ¤¤ì(€€€€€€€¥˜€ …E¥±•%¹™¼¡Á…Ñ ¤¹™¥±•9…µ” ¤¹ÍÑ…ÉÑÍ]¥Ñ ¡E1…Ñ¥¸Å¡…È œ¸œ¤¤¤ì(€€€€€€€€€€€É•ÍÑ½É•¬¬ì(€€€€€€€ô(€€€ô(€€€É•ÑÕÉ¸É•ÍÑ½É•ì)ô((¼¼½ÁäÑ¡…Ð…¸•…É±¥•ÈÉ•ÍÑ½É”±•™ÐÕ¹‘•È¥ÑÌÑ•µÁ½É…Éä¹…µ”€¡Ñ¡”½±™¥±”…±É•…‘äÉ•µ½Ù•¤(¼¼Ñ…­•Ì¥ÑÌÉ•…°¹…µ”ìÑ¡¥Ì¹••‘Ì¹¼™½±‘•ÈÉ…¹Ð°Í¼¥ÐÉÕ¹Ì½¸•Ù•ÉäÙ¥Í¥Ð½˜„±¥ÍÐ¸)Ù½¥¡½µ•™½É´èéÉ•½Ù•É½±‘•ÉI•ÍÑ½É•½Á¥•Ì ¤ì(¥™‘•˜E}=M}9I=%(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…¥É•Ñ½Éä€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤¤ì(€€€½¹ÍÐE¹‘É½¥‘)¹¥=‰©•ÐÉ•½Ù•É•€ôEÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±=‰©•Ñ5•Ñ¡½ (€€€€€€€€‰É•½Ù•É½±‘•ÉI•ÍÑ½É•½Á¥•Ìˆ°€ˆ¡1©…Ù„½±…¹œ½MÑÉ¥¹œì¥1©…Ù„½±…¹œ½MÑÉ¥¹œìˆ°©…Ù…¥É•Ñ½Éä¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰ÕÍÑ½µEÑÑ¥Ù¥Ñä¹É•½Ù•É½±‘•ÉI•ÍÑ½É•½Á¥•Ìˆ¤ñð€…É•½Ù•É•¹¥ÍY…±¥ ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€½¹ÍÐEMÑÉ¥¹œÁ…Ñ¡Ì€ôÉ•½Ù•É•¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€¡Á…Ñ¡Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€½¹ÍÐ¥¹ÐÉ•ÍÑ½É•€ôÉ•ÍÑ½É•‘¥±•½Õ¹Ð¡Á…Ñ¡Ì¤ì(€€€Å•‰Õœ ¤€ðð€‰™¥±•Ì½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°É•½Ù•É•™É½´Ñ•µÁ½É…Éä½Á¥•Ìèˆ€ððÉ•ÍÑ½É•ì(€€€¥˜€¡É•ÍÑ½É•€ø€À¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰¥±•Ì½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±±…Ñ¥½¸É•ÍÑ½É•è€”Ä¸ˆ¤¹…Éœ¡É•ÍÑ½É•¤¤ì(€€€ô(€€€•µ¥Ð™½±‘•É¥±•ÍI•ÍÑ½É• ¤ì(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé™½±‘•ÉA…•=Á•¹• ¤ì(€€€€¼¼Ñ¡”É…¹Ðµ…ä¡…Ù”½µ”½È½¹”Ý¥Ñ Ñ¡”Ý½É­½ÕÐ¡¥ÍÑ½ÉäÉ•½Ù•Éäè¥ÐÑ…­•ÌÑ¡”Í…µ”É…¹Ð°(€€€€¼¼…¹¥Ù•Ì¥Ð‰…¬Ý¡•¸…¸¥µÁ½ÉÐÑ¡É½Õ ¥Ð™¥¹‘Ì¹¼Ý½É­½ÕÐ¥¸Ñ¡”Eh™½±‘•È(€€€½¹ÍÐ‰½½°¡…‘É…¹Ð€ôµ}Åé½±‘•ÉÉ…¹ÑM…Ù•ì(€€€ÕÁ‘…Ñ•Eé½±‘•ÉÉ…¹ÑM…Ù• ¤ì(€€€É•½Ù•É½±‘•ÉI•ÍÑ½É•½Á¥•Ì ¤ì(€€€¥˜€ …µ}Åé½±‘•ÉI•ÍÑ½É…‰±”¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€€¼¼„É…¹Ð¥Ù•¸•±Í•Ý¡•É”Í¥¹”Ñ¡”±…ÍÐÙ¥Í¥Ð¡¥‘•ÌÑ¡”É•ÍÑ½É”‰ÕÑÑ½¸°Í¼Ñ¡”™½±‘•ÉÌ(€€€€¼¼…É”¡•­•½¹”µ½É”°ÅÕ¥•Ñ±äì„É…¹Ð™É½´Ñ¡¥ÌÉ•ÍÑ½É”¥Ì…±É•…‘ä­¹½Ý¸¡•É”(€€€½¹ÍÐ‰½½°É…¹Ñ9•Ü€ôµ}Åé½±‘•ÉÉ…¹ÑM…Ù•€˜˜€…¡…‘É…¹Ðì(€€€¥˜€¡µ}™½±‘•ÉI•ÍÑ½É•QÉ¥•€˜˜€…É…¹Ñ9•Ü¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€µ}™½±‘•ÉI•ÍÑ½É•QÉ¥•€ôÑÉÕ”ì(€€€½¹ÍÐ‰½½°±½­•‘¥±•Ì€ôÅé½±‘•É!…Í1½­•‘¥±•Ì ¤ì(€€€€¼¼Ý¥Ñ „Í…Ù•É…¹ÐÑ¡”™½±‘•ÉÌ…É”¡•­••Ù•¸Ý¡•¸¹¼‰Õ¹‘±•™¥±”Í¡½ÝÌ„ÁÉ•Ù¥½ÕÌ(€€€€¼¼¥¹ÍÑ…±°è™¥±•Ì½˜Ñ¡”ÕÍ•È…±½¹”…¹¹½Ð‰”Ñ½±™É½´Ñ¡”™¥±”A$(€€€µ}™½±‘•ÉI•ÍÑ½É•EÕ¥•Ð€ôÑÉÕ”ì(€€€¥˜€¡ÍÑ…ÉÑ½±‘•ÉI•ÍÑ½É”¡™…±Í”¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€µ}™½±‘•ÉI•ÍÑ½É•EÕ¥•Ð€ô™…±Í”ì(€€€¥˜€¡±½­•‘¥±•Ì¤ì(€€€€€€€•µ¥Ð™½±‘•ÉI•ÍÑ½É•=™™•ÉI•ÅÕ•ÍÑ• ¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé½™™•É½±‘•ÉI•ÍÑ½É” ¤ì(€€€€¼¼Ñ¡”ÅÕ¥•ÐÉ•ÍÑ½É”½˜Ñ¡¥ÌÙ¥Í¥Ð¥ÌÍÑ¥±°ÉÕ¹¹¥¹œè¥ÐÉ•Á½ÉÑÌÝ¡…Ð¥ÐÉ•ÍÑ½É•¥ÑÍ•±˜(€€€¥˜€¡µ}™½±‘•ÉI•ÍÑ½É•EÕ¥•Ð¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰Eh™½±‘•Èè„É•ÍÑ½É”¥ÌÉÕ¹¹¥¹œ°¹¼ÅÕ•ÍÑ¥½¸ˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€•µ¥Ð™½±‘•ÉI•ÍÑ½É•=™™•ÉI•ÅÕ•ÍÑ• ¤ì)ô()Ù½¥¡½µ•™½É´èéÉ•ÍÑ½É•½±‘•É¥±•Ì ¤ì(€€€µ}™½±‘•ÉI•ÍÑ½É•EÕ¥•Ð€ô™…±Í”ì(€€€ÍÑ…ÉÑ½±‘•ÉI•ÍÑ½É”¡ÑÉÕ”¤ì)ô()‰½½°¡½µ•™½É´èéÍÑ…ÉÑ¥Ñ½±‘•É%µÁ½ÉÐ¡‰½½°…±±½ÝA¥­•È¤ì(¥™‘•˜E}=M}9I=%(€€€€¼¼Ñ¡”½±‘…Ñ…‰…Í”…¸‰”É•µ½Ù•½¹±äÑ¡É½Õ Ñ¡”™½±‘•ÈÉ…¹Ð(€€€½¹ÍÐ‰½½°É•µ½Ù•=±‘…Ñ…‰…Í”€ôµ}¡¥ÍÑ½Éå…Ñ…‰…Í•A…Ñ €„ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰‘‘ˆ¹ÍÅ±¥Ñ”ˆ¤ì(€€€€¼¼Ñ¡”ÍÁ…É”‘…Ñ…‰…Í”¥¸ÕÍ”Í¥ÑÌ…µ½¹œÑ¡”½±½¹•Ì…¹µÕÍÐÍÕÉÙ¥Ù”Ñ¡•¥ÈÉ•µ½Ù…°(€€€½¹ÍÐE¥±•%¹™¼‘…Ñ…‰…Í”¡µ}¡¥ÍÑ½Éå…Ñ…‰…Í•A…Ñ ¤ì(€€€½¹ÍÐEMÑÉ¥¹œ­••Á…Ñ…‰…Í”€ô(€€€€€€€‘…Ñ…‰…Í”¹…‰Í½±ÕÑ•A…Ñ  ¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¼ˆ¤€ôô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€ü‘…Ñ…‰…Í”¹™¥±•9…µ” ¤€èEMÑÉ¥¹œ ¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…•ÍÑ¥¹…Ñ¥½¹¥È€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰™¥Ð¼ˆ¤¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…-••Á…Ñ…‰…Í”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡­••Á…Ñ…‰…Í”¤ì(€€€½¹ÍÐ©‰½½±•…¸ÍÑ…ÉÑ•€ôEÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±5•Ñ¡½ñ©‰½½±•…¸ø (€€€€€€€€‰½Á•¹¥Ñ½±‘•ÉA¥­•Èˆ°€ˆ¡%1©…Ù„½±…¹œ½MÑÉ¥¹œíi1©…Ù„½±…¹œ½MÑÉ¥¹œíh¥hˆ°¹‘É½¥‘½Õµ•¹ÑA¥­•É¥Ñ½±‘•ÉI•ÅÕ•ÍÑ½‘”°(€€€€€€€©…Ù…•ÍÑ¥¹…Ñ¥½¹¥È¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°ÍÑ…Ñ¥}…ÍÐñ©‰½½±•…¸ø¡É•µ½Ù•=±‘…Ñ…‰…Í”¤°(€€€€€€€©…Ù…-••Á…Ñ…‰…Í”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°ÍÑ…Ñ¥}…ÍÐñ©‰½½±•…¸ø¡…±±½ÝA¥­•È¤¤ì(€€€¥˜€¡±•…É¹‘É½¥‘)¹¥á•ÁÑ¥½¸ ‰ÕÍÑ½µEÑÑ¥Ù¥Ñä¹½Á•¹¥Ñ½±‘•ÉA¥­•Èˆ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô(€€€É•ÑÕÉ¸ÍÑ…ÉÑ•ì(•±Í”(€€€E}U9UM¡…±±½ÝA¥­•È¤(€€€É•ÑÕÉ¸™…±Í”ì(•¹‘¥˜)ô((¼¼¹•ÜÍÁ…É”¡¥ÍÑ½Éä‘…Ñ…‰…Í”µ•…¹Ì‘‘ˆ¹ÍÅ±¥Ñ”½˜„ÁÉ•Ù¥½ÕÌ¥¹ÍÑ…±°Í¥ÑÌ¥¸Ñ¡”Eh™½±‘•È(¼¼€¡¹‘É½¥€ÄÐ¬…™Ñ•È„É•¥¹ÍÑ…±°¤°Í¼¥ÑÌÝ½É­½ÕÑÌ…É”Ñ¡•É”Ñ½¼°¡¥‘‘•¸™É½´Ñ¡”…ÁÀ¸]¥Ñ „(¼¼Í…Ù•™½±‘•ÈÉ…¹ÐÑ¡•ä…É”¥µÁ½ÉÑ•É¥¡Ð…Ý…äìÝ¥Ñ¡½ÕÐ½¹”°Ñ¡”ÕÍ•È¥Ì…Í­•½¹”¸(¼¼™¥ÉÍÐ¥¹ÍÑ…±°°½È„‘…Ñ…‰…Í”É•µ½Ù•‰ä¡…¹°ÍÑ…ÉÑÌ½¸‘‘ˆ¹ÍÅ±¥Ñ”…¹¥Ì¹½Ð…Í­•¸(¼¼Ý½É­½ÕÑÌ¥¸Ñ¡”¡¥ÍÑ½Éä‘…Ñ…‰…Í”°É•…Ñ¡É½Õ Ñ¡”½¹¹•Ñ¥½¸½˜Ñ¡”Ý½É­½ÕÐµ½‘•°)¥¹Ð¡½µ•™½É´èé¡¥ÍÑ½Éå]½É­½ÕÑ½Õ¹Ð ¤ì(€€€EMÅ±…Ñ…‰…Í”‘ˆ€ôEMÅ±…Ñ…‰…Í”èé‘…Ñ…‰…Í”¡¥Ñ…Ñ…‰…Í•AÉ½•ÍÍ½Èèé	}=99Q%=9}95€¬EMÑÉ¥¹1¥Ñ•É…° ‰}µ…¥¸ˆ¤¤ì(€€€¥˜€ …‘ˆ¹¥Í=Á•¸ ¤¤ì(€€€€€€€É•ÑÕÉ¸€Àì(€€€ô(€€€EMÅ±EÕ•ÉäÅÕ•Éä¡‘ˆ¤ì(€€€¥˜€ …ÅÕ•Éä¹•á•Œ¡EMÑÉ¥¹1¥Ñ•É…° ‰M1P=U9P ¨¤I=4Ý½É­½ÕÑÌˆ¤¤ñð€…ÅÕ•Éä¹¹•áÐ ¤¤ì(€€€€€€€É•ÑÕÉ¸€Àì(€€€ô(€€€É•ÑÕÉ¸ÅÕ•Éä¹Ù…±Õ” À¤¹Ñ½%¹Ð ¤ì)ô()Ù½¥¡½µ•™½É´èé¡¥ÍÑ½ÉåA…•=Á•¹• ¤ì(€€€µ}¡¥ÍÑ½ÉåA…•=Á•¹•€ôÑÉÕ”ì(€€€µ…å‰•=™™•É!¥ÍÑ½ÉåI•½Ù•Éä ¤ì)ô((¼¼Ñ¡”½™™•ÈÝ…¥ÑÌ™½È‰½Ñ Ñ¡”•¹½˜Ñ¡”ÍÑ…ÉÐµÕÀÁÉ½•ÍÍ¥¹œ…¹Ñ¡”¡¥ÍÑ½ÉäÁ…”)Ù½¥¡½µ•™½É´èéµ…å‰•=™™•É!¥ÍÑ½ÉåI•½Ù•Éä ¤ì(€€€¥˜€ …µ}¡¥ÍÑ½ÉåI•½Ù•ÉåA•¹‘¥¹œñð€…µ}¡¥ÍÑ½ÉåA…•=Á•¹•¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€µ}¡¥ÍÑ½ÉåI•½Ù•ÉåA•¹‘¥¹œ€ô™…±Í”ì(€€€½™™•É!¥ÍÑ½ÉåI•½Ù•Éä ¤ì)ô()Ù½¥¡½µ•™½É´èé½™™•É!¥ÍÑ½ÉåI•½Ù•Éä ¤ì(¥™‘•˜E}=M}9I=%(€€€¥˜€¡µ}¡¥ÍÑ½Éå…Ñ…‰…Í•A…Ñ €ôô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰‘‘ˆ¹ÍÅ±¥Ñ”ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€µ}™¥Ñ%µÁ½ÉÑEÕ¥•Ð€ôÑÉÕ”ì(€€€¥˜€ …ÍÑ…ÉÑ¥Ñ½±‘•É%µÁ½ÉÐ¡™…±Í”¤¤ì(€€€€€€€µ}™¥Ñ%µÁ½ÉÑEÕ¥•Ð€ô™…±Í”ì(€€€€€€€•µ¥Ð¡¥ÍÑ½ÉåI•½Ù•Éå=™™•ÉI•ÅÕ•ÍÑ• ¤ì(€€€ô(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé¥µÁ½ÉÑ¥Ñ½±‘•È ¤ì(¥™‘•˜E}=M}9I=%(€€€ÍÑ…ÉÑ¥Ñ½±‘•É%µÁ½ÉÐ¡ÑÉÕ”¤ì(•±Í”(€€€€¼¼½Ñ¡•ÈÁ±…Ñ™½ÉµÌ…¸É•…Ñ¡•¥È½Ý¸™½±‘•ÈèÑ…­”•Ù•ÉäÝ½É­½ÕÐ™¥±”¥¸¥Ð……¥¸(€€€EMÑÉ¥¹1¥ÍÐ™¥±•Ìì(€€€E¥É%Ñ•É…Ñ½È¥Ð¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰™¥Ðˆ¤°EMÑÉ¥¹1¥ÍÐ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ˆ¨¹™¥Ðˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ˆ¨¹%Pˆ¤°(€€€€€€€€€€€€€€€€€€€E¥Èèé¥±•Ì¤ì(€€€Ý¡¥±”€¡¥Ð¹¡…Í9•áÐ ¤¤ì(€€€€€€€™¥±•Ì€ðð¥Ð¹¹•áÐ ¤ì(€€€ô(€€€¥µÁ½ÉÑ¥Ñ¥±•ÍQ½!¥ÍÑ½Éä¡™¥±•Ì¤ì(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé¥µÁ½ÉÑ¥Ñ¥±•ÍQ½!¥ÍÑ½Éä¡½¹ÍÐEMÑÉ¥¹1¥ÍÐ€™™¥±•Ì¤ì(€€€¥˜€ …™¥ÑAÉ½•ÍÍ½Èñð€…Ý½É­½ÕÑ5½‘•°¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€¥˜€¡™¥±•Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•Ñ¥Ñ%µÁ½ÉÑIÕ¹¹¥¹œ¡™…±Í”¤ì(€€€€€€€¥˜€¡µ}™¥Ñ%µÁ½ÉÑEÕ¥•Ð¤ì(€€€€€€€€€€€€¼¼…ÕÑ½µ…Ñ¥Œ¥µÁ½ÉÐ…ÐÍÑ…ÉÐèÑ¡”Í…Ù•É…¹Ð™½Õ¹¹½Ñ¡¥¹œ€¡™½±‘•È½¹”¤°Í¼…Í¬(€€€€€€€€€€€µ}™¥Ñ%µÁ½ÉÑEÕ¥•Ð€ô™…±Í”ì(€€€€€€€€€€€•µ¥Ð¡¥ÍÑ½ÉåI•½Ù•Éå=™™•ÉI•ÅÕ•ÍÑ• ¤ì(€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€ô(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰9¼Ý½É­½ÕÐ™¥±•Ì€ ¹™¥Ð¤™½Õ¹¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€Í•Ñ¥Ñ%µÁ½ÉÑIÕ¹¹¥¹œ¡ÑÉÕ”¤ì(€€€E5•Ñ…=‰©•Ðèé¥¹Ù½­•5•Ñ¡½¡™¥ÑAÉ½•ÍÍ½È°€‰¥µÁ½ÉÑ¥±•Ìˆ°EÐèéEÕ•Õ•‘½¹¹•Ñ¥½¸°E}I¡EMÑÉ¥¹1¥ÍÐ°™¥±•Ì¤¤ì)ô((¼¼=¸]¥¹‘½ÝÌ„±•…‘¥¹œ‘½Ð‘½•Ì¹½Ð¡¥‘”„™¥±”°½¹±äÑ¡”¡¥‘‘•¸…ÑÑÉ¥‰ÕÑ”‘½•ÌèÝ¥Ñ¡½ÕÐ¥ÐÑ¡”(¼¼±¥ÍÐ½˜ÁÉ½É…µÌÍ¡½ÝÌÑ¡”‘•±•Ñ¥½¸µ…É­•ÉÌ€ ¹‘•±•Ñ•‘|ñ¹…µ”ø¹éÝ¼µ…Ñ¡•Ì€¨¹éÝ¼¤)Ù½¥¡½µ•™½É´èé¡¥‘••±•Ñ¥½¹5…É­•È¡½¹ÍÐEMÑÉ¥¹œ€™µ…É­•ÉA…Ñ ¤ì(¥™‘•˜E}=M}]%8(€€€½¹ÍÐEMÑÉ¥¹œ¹…Ñ¥Ù•A…Ñ €ôE¥ÈèéÑ½9…Ñ¥Ù•M•Á…É…Ñ½ÉÌ¡µ…É­•ÉA…Ñ ¤ì(€€€½¹ÍÐÝ¡…É}Ð€©Á…Ñ €ôÉ•¥¹Ñ•ÉÁÉ•Ñ}…ÍÐñ½¹ÍÐÝ¡…É}Ð€¨ø¡¹…Ñ¥Ù•A…Ñ ¹ÕÑ˜ÄØ ¤¤ì(€€€½¹ÍÐ]=I…ÑÑÉ¥‰ÕÑ•Ì€ô•Ñ¥±•ÑÑÉ¥‰ÕÑ•Í\¡Á…Ñ ¤ì(€€€¥˜€¡…ÑÑÉ¥‰ÕÑ•Ì€„ô%9Y1%}%1}QQI%	UQL€˜˜€„¡…ÑÑÉ¥‰ÕÑ•Ì€˜%1}QQI%	UQ}!%8¤¤ì(€€€€€€€M•Ñ¥±•ÑÑÉ¥‰ÕÑ•Í\¡Á…Ñ °…ÑÑÉ¥‰ÕÑ•Ìð%1}QQI%	UQ}!%8¤ì(€€€ô(•±Í”(€€€E}U9UM¡µ…É­•ÉA…Ñ ¤(•¹‘¥˜)ô()‰½½°¡½µ•™½É´èé‘•±•Ñ•QÉ…¥¹¥¹AÉ½É…µ¥±”¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•UÉ°¤ì(€€€¥˜€¡™¥±•UÉ°¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€EUÉ°ÕÉ°¡™¥±•UÉ°¤ì(€€€¥˜€ …ÕÉ°¹¥ÍY…±¥ ¤ñð€ …ÕÉ°¹¥Í1½…±¥±” ¤€˜˜ÕÉ°¹Í¡•µ” ¤¹¥ÍµÁÑä ¤¤¤ì(€€€€€€€ÕÉ°€ôEUÉ°èé™É½µ1½…±¥±”¡™¥±•UÉ°¤ì(€€€ô((€€€½¹ÍÐEMÑÉ¥¹œ±½…±A…Ñ €ôEEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡ÕÉ°¤ì(€€€E¥±•%¹™¼™¥±•%¹™¼¡±½…±A…Ñ ¤ì(€€€¥˜€ …™¥±•%¹™¼¹•á¥ÍÑÌ ¤ñð€…™¥±•%¹™¼¹¥Í¥±” ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€½¹ÍÐEMÑÉ¥¹œÑÉ…¥¹¥¹I½½Ð€ôE¥È¡¡½µ•™½É´èé•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œˆ¤¤¹…¹½¹¥…±A…Ñ  ¤ì(€€€½¹ÍÐEMÑÉ¥¹œ…¹½¹¥…±¥±•A…Ñ €ô™¥±•%¹™¼¹…¹½¹¥…±¥±•A…Ñ  ¤ì(€€€¥˜€¡ÑÉ…¥¹¥¹I½½Ð¹¥ÍµÁÑä ¤ñð…¹½¹¥…±¥±•A…Ñ ¹¥ÍµÁÑä ¤ñð(€€€€€€€€……¹½¹¥…±¥±•A…Ñ ¹ÍÑ…ÉÑÍ]¥Ñ ¡ÑÉ…¥¹¥¹I½½Ð€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¼ˆ¤°EÐèé…Í•%¹Í•¹Í¥Ñ¥Ù”¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰‘•±•Ñ•QÉ…¥¹¥¹AÉ½É…µ¥±”èÉ•™ÕÍ¥¹œÑ¼‘•±•Ñ”½ÕÑÍ¥‘”ÑÉ…¥¹¥¹œ™½±‘•Èˆ€ðð±½…±A…Ñ ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€¥˜€ …E¥±”èéÉ•µ½Ù”¡…¹½¹¥…±¥±•A…Ñ ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€E¥±”µ…É­•É¥±”¡™¥±•%¹™¼¹…‰Í½±ÕÑ•A…Ñ  ¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¼¹‘•±•Ñ•‘|ˆ¤€¬™¥±•%¹™¼¹™¥±•9…µ” ¤¤ì(€€€¥˜€¡µ…É­•É¥±”¹½Á•¸¡E%=•Ù¥”èé]É¥Ñ•=¹±ä¤¤ì(€€€€€€€µ…É­•É¥±”¹ÝÉ¥Ñ” ‰Q¡¥Ì™¥±”Ý…Ì¥¹Ñ•¹Ñ¥½¹…±±ä‘•±•Ñ•‰äÑ¡”ÕÍ•Èˆ¤ì(€€€€€€€µ…É­•É¥±”¹±½Í” ¤ì(€€€€€€€¡¥‘••±•Ñ¥½¹5…É­•È¡µ…É­•É¥±”¹™¥±•9…µ” ¤¤ì(€€€ô(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()Ù½¥¡½µ•™½É´èéÑÉ…¥¹ÁÉ½É…µ}½Á•¹}±¥­•¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹ÁÉ½É…µ}½Á•¹}±¥­•ˆ¤€ðð™¥±•9…µ”ì((€€€E¥±”™¥±”¡EEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•9…µ”¤¤ì((€€€¥˜€ …™¥±”¹™¥±•9…µ” ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€ì(€€€€€€€€€€€¥˜€¡ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€‘•±•Ñ”ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´ì(€€€€€€€€€€€€€€€ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´€ô€Àì(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€‘•±•Ñ”ÑÉ…¥¹AÉ½É…´ì(€€€€€€€€€€€ô((€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´€ôÑÉ…¥¹ÁÉ½É…´èé±½…¡™¥±”¹™¥±•9…µ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È°™¥±”¹™¥±•9…µ” ¤¹É¥¡Ð Ì¤¹Ñ½UÁÁ•È ¤¤ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´´ù¥Í¥Ñ]½É­½ÕÐ¤ì(€€€€€€€€€€€€€€€½¹ÍÐ‰½½°µ…Ñ¡•Í•Ù¥”€ôÑÉ…¥¹AÉ½É…´´ù™¥Ñ]½É­½ÕÑ5…Ñ¡•Í•Ù¥” ¤ì(€€€€€€€€€€€€€€€€¼¼­¹½Ý¸¥¹½µÁ…Ñ¥‰±”ÍÁ½ÉÐ¥Ì½¹±ä•áÁ½Í•…™Ñ•È„ÍÕ•ÍÍ™Õ°‘•½‘”°Í¼­••À(€€€€€€€€€€€€€€€€¼¼Ñ¡…ÐÙ…±¥%PÑ½¼èÑ¡”•‘¥Ñ½È…¸É•…¥ÐÝ¥Ñ¡½ÕÐ½¹ÑÉ½±±¥¹œÑ¡”ÕÉÉ•¹Ð‘•Ù¥”¸(€€€€€€€€€€€€€€€¥˜€ …ÑÉ…¥¹AÉ½É…´´ù±½…‘•‘I½ÝÌ¹¥ÍµÁÑä ¤ñð€…µ…Ñ¡•Í•Ù¥”¤ì(€€€€€€€€€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œÍ…Ù•‘¥Ð€ôÝ½É­½ÕÑ¥µÁ½ÉÐèé­••Á¥Ñ%¹QÉ…¥¹¥¹½±‘•È (€€€€€€€€€€€€€€€€€€€€€€€™¥±”¹™¥±•9…µ” ¤°•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œ¼ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡Í…Ù•‘¥Ð¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰Q¡”Ý½É­½ÕÐÝ…Ì½Á•¹•‰ÕÐ½Õ±¹½Ð‰”Í…Ù•¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€•µ¥Ð™½±‘•É¥±•ÍI•ÍÑ½É• ¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€¥˜€ …µ…Ñ¡•Í•Ù¥”¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰Q¡¥ÌÝ½É­½ÕÐÍÁ½ÉÐ‘½•Ì¹½Ðµ…Ñ Ñ¡”½¹¹•Ñ•‘•Ù¥”¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô•±Í”¥˜€¡ÑÉ…¥¹AÉ½É…´´ù±½…‘•‘I½ÝÌ¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰Q¡”Ý½É­½ÕÐ™¥±”½Õ±¹½Ð‰”½Á•¹•¸ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô((€€€€€€€€€€€EMÑÉ¥¹œµ½Ù¥•9…µ”€ô™¥±”¹™¥±•9…µ” ¤¹±•™Ð¡™¥±”¹™¥±•9…µ” ¤¹±•¹Ñ  ¤€´€Ì¤€¬€‰µÀÐˆì(€€€€€€€€€€€¥˜€¡E¥±”èé•á¥ÍÑÌ¡µ½Ù¥•9…µ”¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððµ½Ù¥•9…µ”€ððEMÑÉ¥¹1¥Ñ•É…° ‰•á¥ÍÐ„ˆ¤ì(€€€€€€€€€€€€€€€µ½Ù¥•¥±•9…µ”€ôEUÉ°èé™É½µ1½…±¥±”¡µ½Ù¥•9…µ”¤ì(€€€€€€€€€€€€€€€•µ¥ÐÙ¥‘•½A…Ñ¡¡…¹•¡µ½Ù¥•¥±•9…µ”¤ì(€€€€€€€€€€€€€€€Í•ÑY¥‘•½%½¹Y¥Í¥‰±”¡ÑÉÕ”¤ì(€€€€€€€€€€€€€€€Í•ÑY¥‘•½I…Ñ” Ä¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹¥¹AÉ½É…´ ¤´ùÍ•ÑY¥‘•½Ù…¥±…‰±”¡ÑÉÕ”¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ððµ½Ù¥•9…µ”€ððEMÑÉ¥¹1¥Ñ•É…° ‰‘½•Í¸Ð•á¥ÍÐ„ˆ¤ì(€€€€€€€€€€€€€€€µ½Ù¥•¥±•9…µ”€ô€ˆˆì(€€€€€€€€€€€€€€€Í•ÑY¥‘•½%½¹Y¥Í¥‰±”¡™…±Í”¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹¥¹AÉ½É…´ ¤´ùÍ•ÑY¥‘•½Ù…¥±…‰±”¡™…±Í”¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€ÍÑÉ…Ù…]½É­½ÕÑ9…µ”€ôE¥±•%¹™¼¡™¥±”¹™¥±•9…µ” ¤¤¹½µÁ±•Ñ•	…Í•9…µ” ¤ì(€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”€ôEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤ì(€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑ9…µ•¡…¹•¡Ý½É­½ÕÑ9…µ” ¤¤ì(€€€€€€€€€€€•µ¥Ð¥¹ÍÑÉÕÑ½É9…µ•¡…¹•¡¥¹ÍÑÉÕÑ½É9…µ” ¤¤ì((€€€€€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€µ}¥¹™¼€ôÝ½É­½ÕÑ9…µ” ¤ì(€€€€€€€€€€€€€€€µ}¥¹™½½Õ¹‘•Ù¥”¹±•…È ¤ì(€€€€€€€€€€€€€€€•µ¥Ð¥¹™½¡…¹•¡µ}¥¹™¼¤ì(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€ÑÉ…¥¹AÉ½É…µM¥¹…±Ì ¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÑÉ…¥¹ÁÉ½É…µ}…ÕÑ½ÍÑ…ÉÑ}É•ÅÕ•ÍÑ• ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹ÁÉ½É…µ}…ÕÑ½ÍÑ…ÉÑ}É•ÅÕ•ÍÑ•ˆ¤ì(€€€€¼¼¼¹½Ð…ÕÑ½ÍÑ…ÉÐ„É•©•Ñ•%P½È½¹”™½È„‘¥™™•É•¹ÐÍÁ½ÉÐ¸(€€€€¼¼AÉ•Í•ÉÙ”Ñ¡”•á¥ÍÑ¥¹œ‰•¡…Ù¥½È™½È…±°½Ñ¡•ÈÝ½É­½ÕÐ™½Éµ…ÑÌ¸(€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ù¥Í¥Ñ]½É­½ÕÐ€˜˜(€€€€€€€€¡ÑÉ…¥¹AÉ½É…´´ù±½…‘•‘I½ÝÌ¹¥ÍµÁÑä ¤ñð€…ÑÉ…¥¹AÉ½É…´´ù™¥Ñ]½É­½ÕÑ5…Ñ¡•Í•Ù¥” ¤¤¤(€€€€€€€É•ÑÕÉ¸ì((€€€‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ø€ô¹Õ±±ÁÑÈì(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È¤ì(€€€€€€€‘•Ø€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤ì(€€€ô((€€€¥˜€¡‘•Ø€˜˜€…‘•Ø´ù¥ÍA…ÕÍ• ¤¤ì(€€€€€€€€¼¼A…ÕÍ”…¹É•ÍÕµ”EhÑ¼ÍÑ…ÉÐÑ¡”ÁÉ½É…´°Ý¥Ñ¡½ÕÐÍ•¹‘¥¹œMQ=@½MQIP(€€€€€€€€¼¼½µµ…¹‘ÌÑ¼Ñ¡”Á¡åÍ¥…°‘•Ù¥”€¡½µå½Ì•±±¥ÁÑ¥…±Ì±½Í”½¹Í½±”Ñ•±•µ•ÑÉä¤¸(€€€€€€€E5•Ñ…=‰©•Ðèé¥¹Ù½­•5•Ñ¡½¡Ñ¡¥Ì°mÑ¡¥Ít ¤ìMÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ìô°EÐèéEÕ•Õ•‘½¹¹•Ñ¥½¸¤ì(€€€€€€€EQ¡É•…èéµÍ±••À ÈÀÀ¤ì(€€€€€€€E5•Ñ…=‰©•Ðèé¥¹Ù½­•5•Ñ¡½¡Ñ¡¥Ì°mÑ¡¥Ít ¤ìMÑ…ÉÑ}¥¹¹•È¡™…±Í”¤ìô°EÐèéEÕ•Õ•‘½¹¹•Ñ¥½¸¤ì(€€€ô•±Í”ì(€€€€€€€€¼¼•Ù¥”¥ÌÁ…ÕÍ•½ÍÑ½ÁÁ•°…±°MÑ…ÉÐ ¤½¹”(€€€€€€€E5•Ñ…=‰©•Ðèé¥¹Ù½­•5•Ñ¡½¡Ñ¡¥Ì°€‰MÑ…ÉÐˆ°EÐèéEÕ•Õ•‘½¹¹•Ñ¥½¸¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé¡•­±¥Á‰½…É‘½É]½É­½ÕÐ ¤ì(€€€E±¥Á‰½…É€©±¥Á‰½…É€ôEÁÁ±¥…Ñ¥½¸èé±¥Á‰½…É ¤ì(€€€½¹ÍÐEMÑÉ¥¹œ±¥Á‰½…É‘Q•áÐ€ô±¥Á‰½…É€ü±¥Á‰½…É´ùÑ•áÐ ¤¹ÑÉ¥µµ• ¤€èEMÑÉ¥¹œ ¤ì(€€€½¹ÍÐE	åÑ•ÉÉ…äÕÉÉ•¹Ñ!…Í €ôEÉåÁÑ½É…Á¡¥!…Í èé¡…Í ¡±¥Á‰½…É‘Q•áÐ¹Ñ½UÑ˜à ¤°EÉåÁÑ½É…Á¡¥!…Í èéM¡„Ä¤ì((€€€¥˜€¡ÕÉÉ•¹Ñ!…Í €ôôµ}±…ÍÑ±¥Á‰½…É‘]½É­½ÕÑ!…Í ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€µ}±…ÍÑ±¥Á‰½…É‘]½É­½ÕÑ!…Í €ôÕÉÉ•¹Ñ!…Í ì(€€€µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ¥±”¹±•…È ¤ì(€€€µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ”¹±•…È ¤ì(€€€•µ¥Ð±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ•¡…¹•¡µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ”¤ì(€€€Í•Ñ±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì((€€€¥˜€¡±¥Á‰½…É‘Q•áÐ¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€½¹ÍÐEMÑÉ¥¹œÉ½½Ñ9…µ”€ô™¥ÉÍÑaµ±±•µ•¹Ñ9…µ”¡±¥Á‰½…É‘Q•áÐ¤ì(€€€¥˜€¡É½½Ñ9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€EMÑÉ¥¹œ‘¥ÍÁ±…å9…µ”ì(€€€EMÑÉ¥¹œ™¥±•A…Ñ ì(€€€E1¥ÍÐñÑÉ…¥¹É½ÜøÉ½ÝÌì(€€€½¹ÍÐ‰½½°±½½­Í1¥­•iÝ¼€ôÉ½½Ñ9…µ”¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý½É­½ÕÑ}™¥±”ˆ¤°EÐèé…Í•%¹Í•¹Í¥Ñ¥Ù”¤€ôô€Àñð(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€É½½Ñ9…µ”¹½µÁ…É”¡EMÑÉ¥¹1¥Ñ•É…° ‰]½É­½ÕÐˆ¤°EÐèé…Í•%¹Í•¹Í¥Ñ¥Ù”¤€ôô€Àì((€€€¥˜€¡±½½­Í1¥­•iÝ¼¤ì(€€€€€€€EMÑÉ¥¹œ‘•ÍÉ¥ÁÑ¥½¸ì(€€€€€€€EMÑÉ¥¹œÑ…Ìì(€€€€€€€É½ÝÌ€ôéÝ¥™ÑÝ½É­½ÕÐèé±½…¡±¥Á‰½…É‘Q•áÐ¹Ñ½UÑ˜à ¤°€™‘•ÍÉ¥ÁÑ¥½¸°€™Ñ…Ì¤ì(€€€€€€€¥˜€¡É½ÝÌ¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€ô(€€€€€€€™¥±•A…Ñ €ôÕ¹¥ÅÕ•±¥Á‰½…É‘]½É­½ÕÑA…Ñ ¡EMÑÉ¥¹1¥Ñ•É…° ‰éÝ¼ˆ¤°€™‘¥ÍÁ±…å9…µ”¤ì(€€€€€€€¥˜€ …ÝÉ¥Ñ•±¥Á‰½…É‘]½É­½ÕÑ¥±”¡™¥±•A…Ñ °±¥Á‰½…É‘Q•áÐ¤¤ì(€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€ô(€€€ô•±Í”ì(€€€€€€€™¥±•A…Ñ €ôÕ¹¥ÅÕ•±¥Á‰½…É‘]½É­½ÕÑA…Ñ ¡EMÑÉ¥¹1¥Ñ•É…° ‰áµ°ˆ¤°€™‘¥ÍÁ±…å9…µ”¤ì(€€€€€€€¥˜€ …ÝÉ¥Ñ•±¥Á‰½…É‘]½É­½ÕÑ¥±”¡™¥±•A…Ñ °±¥Á‰½…É‘Q•áÐ¤¤ì(€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€ô((€€€€€€€	1UQ==Q!}QeA‘ÑåÁ”€ô	1UQ==Q!}QeAèé	%-ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€‘ÑåÁ”€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤ì(€€€€€€€ô(€€€€€€€É½ÝÌ€ôÑÉ…¥¹ÁÉ½É…´èé±½…‘a50¡™¥±•A…Ñ °‘ÑåÁ”¤ì(€€€€€€€¥˜€¡É½ÝÌ¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€E¥±”èéÉ•µ½Ù”¡™¥±•A…Ñ ¤ì(€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€ô(€€€ô((€€€µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ¥±”€ô™¥±•A…Ñ ì(€€€µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ”€ô‘¥ÍÁ±…å9…µ”ì(€€€•µ¥Ð±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ•¡…¹•¡µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ”¤ì(€€€Í•Ñ±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì)ô()Ù½¥¡½µ•™½É´èé±¥Á‰½…É‘}…•ÁÑ}Ý½É­½ÕÑ}ÁÉ½µÁÐ ¤ì(€€€µ}…Ñ¥Ù•±¥Á‰½…É‘]½É­½ÕÑ¥±”€ôµ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ¥±”ì(€€€±¥Á‰½…É‘}‘¥Íµ¥ÍÍ}Ý½É­½ÕÑ}ÁÉ½µÁÐ ¤ì)ô()Ù½¥¡½µ•™½É´èé±¥Á‰½…É‘}‘¥Íµ¥ÍÍ}Ý½É­½ÕÑ}ÁÉ½µÁÐ ¤ì(€€€µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ¥±”¹±•…È ¤ì(€€€µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ”¹±•…È ¤ì(€€€•µ¥Ð±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ•¡…¹•¡µ}±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑ9…µ”¤ì(€€€Í•Ñ±¥Á‰½…É‘]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èé±¥Á‰½…É‘}‘•±•Ñ•}™¥¹¥Í¡•‘}Ý½É­½ÕÐ ¤ì(€€€¥˜€ …µ}…Ñ¥Ù•±¥Á‰½…É‘]½É­½ÕÑ¥±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€E¥±”èéÉ•µ½Ù”¡µ}…Ñ¥Ù•±¥Á‰½…É‘]½É­½ÕÑ¥±”¤ì(€€€€€€€µ}…Ñ¥Ù•±¥Á‰½…É‘]½É­½ÕÑ¥±”¹±•…È ¤ì(€€€ô(€€€Í•Ñ±¥Á‰½…É‘]½É­½ÕÑ•±•Ñ•AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èé±¥Á‰½…É‘}­••Á}™¥¹¥Í¡•‘}Ý½É­½ÕÐ ¤ì(€€€µ}…Ñ¥Ù•±¥Á‰½…É‘]½É­½ÕÑ¥±”¹±•…È ¤ì(€€€Í•Ñ±¥Á‰½…É‘]½É­½ÕÑ•±•Ñ•AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èé¡…¹‘±•=ÕÑ¡…±±‰…­UÉ°¡½¹ÍÐEMÑÉ¥¹œ€™…±±‰…­UÉ°¤ì(€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èé¡…¹‘±•=ÕÑ¡…±±‰…­UÉ°É••¥Ù•ˆ€ððÍ…¹¥Ñ¥é•‘=ÕÑ¡…±±‰…­UÉ°¡…±±‰…­UÉ°¤ì(€€€½¹ÍÐEUÉ°ÕÉ°¡…±±‰…­UÉ°¤ì(€€€¥˜€ …ÕÉ°¹¥ÍY…±¥ ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹½É¥¹œ¥¹Ù…±¥=ÕÑ …±±‰…¬UI0ˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èé¡…¹‘±•=ÕÑ¡…±±‰…­UÉ°É½ÕÑ¥¹œÑ¼A•±½Ñ½¸ˆì(€€€€€€€Á•±½Ñ½¹!…¹‘±•È´ù¡…¹‘±•=ÕÑ¡…±±‰…­UÉ°¡ÕÉ°¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé¡…¹‘±•=ÕÑ¡…±±‰…­É½µEµ°¡½¹ÍÐEMÑÉ¥¹œ€™…±±‰…­UÉ°¤ì(€€€¡…¹‘±•=ÕÑ¡…±±‰…­UÉ°¡…±±‰…­UÉ°¤ì)ô()Ù½¥¡½µ•™½É´èéÑÉ…¥¹ÁÉ½É…µ}ÁÉ•Ù¥•Ü¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹ÁÉ½É…µ}ÁÉ•Ù¥•Üˆ¤€ðð™¥±•9…µ”ì((€€€E¥±”™¥±”¡EEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•9…µ”¤¤ì(€€€EMÑÉ¥¹œ™¥±•9…µ•1½…°€ô•Ñ¥±•9…µ•É½µ½¹Ñ•¹ÑUÉ¤¡™¥±”¹™¥±•9…µ” ¤¤ì(€€€Å•‰Õœ ¤€ðð™¥±•9…µ•1½…°ì(€€€¥˜€ …™¥±•9…µ•1½…°¹¥ÍµÁÑä ¤¤ì(€€€€€€€ì(€€€€€€€€€€€¥˜€¡ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´¤ì(€€€€€€€€€€€€€€€‘•±•Ñ”ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´ì(€€€€€€€€€€€€€€€ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´€ô€Àì(€€€€€€€€€€€ô(€€€€€€€€€€€ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´€ôÑÉ…¥¹ÁÉ½É…´èé±½…¡™¥±”¹™¥±•9…µ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È°™¥±•9…µ•1½…°¹É¥¡Ð Ì¤¹Ñ½UÁÁ•È ¤¤ì(€€€€€€€€€€€•µ¥ÐÁÉ•Ù¥•Ý]½É­½ÕÑA½¥¹ÑÍ¡…¹•¡ÁÉ•Ù¥•Ý}Ý½É­½ÕÑ}Á½¥¹ÑÌ ¤¤ì(€€€€€€€€€€€•µ¥ÐÁÉ•Ù¥•Ý]½É­½ÕÑ•ÍÉ¥ÁÑ¥½¹¡…¹•¡ÁÉ•Ù¥•Ý]½É­½ÕÑ•ÍÉ¥ÁÑ¥½¸ ¤¤ì(€€€€€€€€€€€•µ¥ÐÁÉ•Ù¥•Ý]½É­½ÕÑQ…Í¡…¹•¡ÁÉ•Ù¥•Ý]½É­½ÕÑQ…Ì ¤¤ì(€€€€€€€ô(€€€ô)ô(()Ù½¥¡½µ•™½É´èéÑÉ…¥¹ÁÉ½É…µ}éÝ½}±½…‘•¡½¹ÍÐEMÑÉ¥¹œ€™Ì¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹ÁÉ½É…µ}éÝ½}±½…‘•ˆ¤€ððÌì(€€€ÑÉ…¥¹AÉ½É…´€ô¹•ÜÑÉ…¥¹ÁÉ½É…´¡éÝ¥™ÑÝ½É­½ÕÐèé±½…‘)M=8¡Ì¤°‰±Õ•Ñ½½Ñ¡5…¹…•È¤ì(€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€E)Í½¹½Õµ•¹Ð‘½Œ€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡Ì¹Ñ½UÑ˜à ¤¤ì(€€€€€€€¥˜€¡‘½Œ¹¥Í=‰©•Ð ¤¤ì(€€€€€€€€€€€E)Í½¹=‰©•Ð½‰¨€ô‘½Œ¹½‰©•Ð ¤ì(€€€€€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰¹…µ”ˆ¤¤¤ì(€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€ô½‰©mEMÑÉ¥¹1¥Ñ•É…° ‰¹…µ”ˆ¥t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”€ôEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤ì(€€€€€€€€€€€€€€€•µ¥ÐÝ½É­½ÕÑ9…µ•¡…¹•¡Ý½É­½ÕÑ9…µ” ¤¤ì(€€€€€€€€€€€€€€€•µ¥Ð¥¹ÍÑÉÕÑ½É9…µ•¡…¹•¡¥¹ÍÑÉÕÑ½É9…µ” ¤¤ì((€€€€€€€€€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€€€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑ½Á}‰…É}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ñ½Á}‰…É}•¹…‰±•¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€µ}¥¹™¼€ôÝ½É­½ÕÑ9…µ” ¤ì(€€€€€€€€€€€€€€€µ}¥¹™½½Õ¹‘•Ù¥”¹±•…È ¤ì(€€€€€€€€€€€€€€€•µ¥Ð¥¹™½¡…¹•¡µ}¥¹™¼¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô(€€€ÑÉ…¥¹AÉ½É…µM¥¹…±Ì ¤ì)ô()Ù½¥¡½µ•™½É´èéÁá}Í…Ù•}±¥­• ¤ì((€€€EMÑÉ¥¹œÁ…Ñ €ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì((€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€ÁàèéÍ…Ù”¡Á…Ñ €¬E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¹É•Á±…”¡EMÑÉ¥¹1¥Ñ•É…° ˆèˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ¹Áàˆ¤°(€€€€€€€€€€€€€€€€€M•ÍÍ¥½¸°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÍ…Ù•M•ÍÍ¥½¹ÍQÉ…¥¹¥¹AÉ½É…´ ¤ì(€€€¥˜€¡M•ÍÍ¥½¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€EMÑÉ¥¹œÁ…Ñ €ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì(€€€‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ø€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤ì(€€€¥˜€ …‘•Ø¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼•Ñ•Éµ¥¹”ÍÕ‰‘¥É•Ñ½Éä‰…Í•½¸‘•Ù¥”ÑåÁ”(€€€EMÑÉ¥¹œÍÕ‰‘¥Èì(€€€¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€ÍÕ‰‘¥È€ô€‰É¥‘”¼ˆì(€€€ô•±Í”¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€ÍÕ‰‘¥È€ô€‰ÉÕ¸¼ˆì(€€€ô•±Í”¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€ÍÕ‰‘¥È€ô€‰É½Ü¼ˆì(€€€ô•±Í”ì(€€€€€€€ÍÕ‰‘¥È€ô€‰Ý½É­½ÕÐ¼ˆì(€€€ô((€€€€¼¼É•…Ñ”Ñ¡”ÍÕ‰‘¥É•Ñ½Éä¥˜¥Ð‘½•Í¸Ð•á¥ÍÐ(€€€E¥È‘¥È¡Á…Ñ €¬ÍÕ‰‘¥È¤ì(€€€¥˜€ …‘¥È¹•á¥ÍÑÌ ¤¤ì(€€€€€€€‘¥È¹µ­Á…Ñ  ˆ¸ˆ¤ì(€€€ô((€€€EMÑÉ¥¹œ™¥±•¹…µ”€ôÁ…Ñ €¬ÍÕ‰‘¥È€¬€(€€€€€€€€€€€€€€€€€€€€€E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¹É•Á±…”¡EMÑÉ¥¹1¥Ñ•É…° ˆèˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰}Í•ÍÍ¥½¸¹áµ°ˆ¤ì((€€€€¼¼½¹Ù•ÉÐM•ÍÍ¥½¸‘…Ñ„Ñ¼ÑÉ…¥¹É½Ü™½Éµ…Ð(€€€E1¥ÍÐñÑÉ…¥¹É½ÜøÉ½ÝÌì(€€€™½È€¡¥¹Ð¤€ô€Àì¤€ðM•ÍÍ¥½¸¹Í¥é” ¤ì¤¬¬¤ì(€€€€€€€½¹ÍÐM•ÍÍ¥½¹1¥¹”€™Í•ÍÍ¥½¹1¥¹”€ôM•ÍÍ¥½¹m¥tì(€€€€€€€ÑÉ…¥¹É½ÜÉ½Üì(€€€€€€€€(€€€€€€€€¼¼M•Ð‘ÕÉ…Ñ¥½¸Ñ¼€ÄÍ•½¹Í¥¹”Ý”½±±•Ð‘…Ñ„•Ù•ÉäÍ•½¹(€€€€€€€É½Ü¹‘ÕÉ…Ñ¥½¸€ôEQ¥µ” À°€À°€Ä¤ì(€€€€€€€€(€€€€€€€€¼¼M•ÐÑ…É•ÐÙ…±Õ•Ì‰…Í•½¸‘•Ù¥”ÑåÁ”(€€€€€€€¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€¥˜€¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}Ý…ÑÐ€ø€À¤ì(€€€€€€€€€€€€€€€É½Ü¹Á½Ý•È€ôÍÑ…Ñ¥}…ÍÐñ¥¹ÐÌÉ}Ðø¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}Ý…ÑÐ¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}…‘•¹”€ø€À¤ì(€€€€€€€€€€€€€€€É½Ü¹…‘•¹”€ôÍÑ…Ñ¥}…ÍÐñ¥¹ÐÄÙ}Ðø¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}…‘•¹”¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}É•Í¥ÍÑ…¹”€øô€À¤ì(€€€€€€€€€€€€€€€É½Ü¹É•Í¥ÍÑ…¹”€ôÍ•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}É•Í¥ÍÑ…¹”ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”¥˜€¡‘•Ø´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€€€€€¥˜€¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}ÍÁ••€ø€À¤ì(€€€€€€€€€€€€€€€É½Ü¹ÍÁ••€ôÍ•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}ÍÁ••ì(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡Í•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}¥¹±¥¹…Ñ¥½¸€øô€´ÔÀ¤ì(€€€€€€€€€€€€€€€É½Ü¹¥¹±¥¹…Ñ¥½¸€ôÍ•ÍÍ¥½¹1¥¹”¹Ñ…É•Ñ}¥¹±¥¹…Ñ¥½¸ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€€€€€€(€€€€€€€É½ÝÌ¹…ÁÁ•¹¡É½Ü¤ì(€€€ô((€€€€¼¼M…Ù”Ñ¡”a50™¥±”(€€€¥˜€¡ÑÉ…¥¹ÁÉ½É…´èéÍ…Ù•a50¡™¥±•¹…µ”°É½ÝÌ°‘•Ø€ü‘•Ø´ù‘•Ù¥•QåÁ” ¤€èU9-9=]8¤¤ì(€€€€€€€±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•€ô™¥±•¹…µ”ì(€€€€€€€Å•‰Õœ ¤€ðð€‰M•ÍÍ¥½¸Í…Ù•…ÌÑÉ…¥¹¥¹œÁÉ½É…´èˆ€ðð™¥±•¹…µ”ì(€€€ô)ô((¥™‘•˜E}=M}9I=%)ÍÑ…Ñ¥ŒÙ½¥¡•…±Ñ¡½¹¹•Ñ]É¥Ñ•]½É­½ÕÐ¡½¹ÍÐE1¥ÍÐñM•ÍÍ¥½¹1¥¹”ø€™Í•ÍÍ¥½¸°‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ø°½¹ÍÐEMÑÉ¥¹œ€™Ý½É­½ÕÑ9…µ”¤ì(€€€¥˜€ …‘•ØñðÍ•ÍÍ¥½¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E)Í½¹ÉÉ…äÍ…µÁ±•Ìì(€€€™½È€¡½¹ÍÐM•ÍÍ¥½¹1¥¹”€™±¥¹”€èÍ•ÍÍ¥½¸¤ì(€€€€€€€¥˜€ …±¥¹”¹Ñ¥µ”¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€½¹Ñ¥¹Õ”ì(€€€€€€€ô((€€€€€€€E)Í½¹=‰©•ÐÍ…µÁ±”ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ¥µ”ˆ¤°ÍÑ…Ñ¥}…ÍÐñ‘½Õ‰±”ø¡±¥¹”¹Ñ¥µ”¹Ñ½5M•ÍM¥¹•Á½  ¤¤¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰ÍÁ••ˆ¤°±¥¹”¹ÍÁ••¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰¥¹±¥¹…Ñ¥½¸ˆ¤°±¥¹”¹¥¹±¥¹…Ñ¥½¸¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰‘¥ÍÑ…¹”ˆ¤°±¥¹”¹‘¥ÍÑ…¹”¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰Ý…ÑÐˆ¤°ÍÑ…Ñ¥}…ÍÐñ¥¹Ðø¡±¥¹”¹Ý…ÑÐ¤¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰É•Í¥ÍÑ…¹”ˆ¤°±¥¹”¹É•Í¥ÍÑ…¹”¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}É•Í¥ÍÑ…¹”ˆ¤°±¥¹”¹Á•±½Ñ½¹}É•Í¥ÍÑ…¹”¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰¡•…ÉÐˆ¤°ÍÑ…Ñ¥}…ÍÐñ¥¹Ðø¡±¥¹”¹¡•…ÉÐ¤¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰Á…”ˆ¤°±¥¹”¹Á…”¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰…‘•¹”ˆ¤°ÍÑ…Ñ¥}…ÍÐñ¥¹Ðø¡±¥¹”¹…‘•¹”¤¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰…±½É¥•Ìˆ¤°±¥¹”¹…±½É¥•Ì¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰•±•Ù…Ñ¥½¹…¥¸ˆ¤°±¥¹”¹•±•Ù…Ñ¥½¹…¥¸¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰¹•…Ñ¥Ù•±•Ù…Ñ¥½¹…¥¸ˆ¤°±¥¹”¹¹•…Ñ¥Ù•±•Ù…Ñ¥½¹…¥¸¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰•±…ÁÍ•‘Q¥µ”ˆ¤°ÍÑ…Ñ¥}…ÍÐñ¥¹Ðø¡±¥¹”¹•±…ÁÍ•‘Q¥µ”¤¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ½Ñ…±MÑÉ½­•Ìˆ¤°ÍÑ…Ñ¥}…ÍÐñ¥¹Ðø¡±¥¹”¹Ñ½Ñ…±MÑÉ½­•Ì¤¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÙMÑÉ½­•ÍI…Ñ”ˆ¤°±¥¹”¹…ÙMÑÉ½­•ÍI…Ñ”¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰µ…áMÑÉ½­•ÍI…Ñ”ˆ¤°±¥¹”¹µ…áMÑÉ½­•ÍI…Ñ”¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÙMÑÉ½­•Í1•¹Ñ ˆ¤°±¥¹”¹…ÙMÑÉ½­•Í1•¹Ñ ¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰¥¹ÍÑ…¹Ñ…¹•½ÕÍMÑÉ¥‘•1•¹Ñ¡4ˆ¤°±¥¹”¹¥¹ÍÑ…¹Ñ…¹•½ÕÍMÑÉ¥‘•1•¹Ñ¡4¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰É½Õ¹‘½¹Ñ…Ñ5Lˆ¤°±¥¹”¹É½Õ¹‘½¹Ñ…Ñ5L¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¹54ˆ¤°±¥¹”¹Ù•ÉÑ¥…±=Í¥±±…Ñ¥½¹54¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰ÍÑ•Á½Õ¹Ðˆ¤°±¥¹”¹ÍÑ•Á½Õ¹Ð¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰½É•Q•µÀˆ¤°±¥¹”¹½É•Q•µÀ¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰‰½‘åQ•µÀˆ¤°±¥¹”¹‰½‘åQ•µÀ¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰¡•…ÑMÑÉ…¥¹%¹‘•àˆ¤°±¥¹”¹¡•…ÑMÑÉ…¥¹%¹‘•à¤ì(€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÉØˆ¤°±¥¹”¹¡ÉØ¤ì((€€€€€€€¥˜€¡±¥¹”¹½½É‘¥¹…Ñ”¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰±…Ñ¥ÑÕ‘”ˆ¤°±¥¹”¹½½É‘¥¹…Ñ”¹±…Ñ¥ÑÕ‘” ¤¤ì(€€€€€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰±½¹¥ÑÕ‘”ˆ¤°±¥¹”¹½½É‘¥¹…Ñ”¹±½¹¥ÑÕ‘” ¤¤ì(€€€€€€€€€€€Í…µÁ±”¹¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰…±Ñ¥ÑÕ‘”ˆ¤°±¥¹”¹½½É‘¥¹…Ñ”¹…±Ñ¥ÑÕ‘” ¤¤ì(€€€€€€€ô((€€€€€€€Í…µÁ±•Ì¹…ÁÁ•¹¡Í…µÁ±”¤ì(€€€ô((€€€¥˜€¡Í…µÁ±•Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E¹‘É½¥‘)¹¥=‰©•Ð…Ñ¥Ù¥Ñä€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥=‰©•Ñ5•Ñ¡½ (€€€€€€€€‰½Éœ½ÅÑÁÉ½©•Ð½ÅÐÔ½…¹‘É½¥½EÑ9…Ñ¥Ù”ˆ°€‰…Ñ¥Ù¥Ñäˆ°€ˆ ¥1…¹‘É½¥½…ÁÀ½Ñ¥Ù¥Ñäìˆ¤ì(€€€¥˜€ ……Ñ¥Ù¥Ñä¹¥ÍY…±¥ ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰!•…±Ñ ½¹¹•ÐÕÁ±½…Í­¥ÁÁ•è¹‘É½¥…Ñ¥Ù¥Ñä¥Ì¹½Ð…Ù…¥±…‰±”ˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€½¹ÍÐEMÑÉ¥¹œÑ¥Ñ±”€ôÝ½É­½ÕÑ9…µ”¹¥ÍµÁÑä ¤€üEMÑÉ¥¹1¥Ñ•É…° ‰EhÝ½É­½ÕÐˆ¤€èÝ½É­½ÕÑ9…µ”ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©Q¥Ñ±”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡Ñ¥Ñ±”¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©•Ù¥•9…µ”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡‘•Ø´ù‰±Õ•Ñ½½Ñ¡•Ù¥”¹¹…µ” ¤¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©M…µÁ±•Í)Í½¸€ô(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡EMÑÉ¥¹œèé™É½µUÑ˜à¡E)Í½¹½Õµ•¹Ð¡Í…µÁ±•Ì¤¹Ñ½)Í½¸¡E)Í½¹½Õµ•¹Ðèé½µÁ…Ð¤¤¤ì((€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø (€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½!•…±Ñ¡½¹¹•Ñ!•±Á•Èˆ°€‰ÝÉ¥Ñ•]½É­½ÕÑ)Í½¸ˆ°(€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1©…Ù„½±…¹œ½MÑÉ¥¹œí%1©…Ù„½±…¹œ½MÑÉ¥¹œí1©…Ù„½±…¹œ½MÑÉ¥¹œì¥Xˆ°(€€€€€€€…Ñ¥Ù¥Ñä¹½‰©•Ðñ©½‰©•Ðø ¤°©Q¥Ñ±”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°ÍÑ…Ñ¥}…ÍÐñ©¥¹Ðø¡‘•Ø´ù‘•Ù¥•QåÁ” ¤¤°(€€€€€€€©•Ù¥•9…µ”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°©M…µÁ±•Í)Í½¸¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì)ô(•¹‘¥˜()Ù½¥¡½µ•™½É´èé™¥Ñ}Í…Ù•}±¥­• ¤ì((€€€EMÑÉ¥¹œÁ…Ñ €ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì(€€€‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ø€ô‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤ì(€€€¥˜€¡‘•Ø¤ì(€€€€€€€EMÑÉ¥¹œ™¥±•¹…µ”€ôÁ…Ñ €¬€‰™¥Ð¼ˆ€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¹É•Á±…”¡EMÑÉ¥¹1¥Ñ•É…° ˆèˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ¹™¥Ðˆ¤ì((€€€€€€€EMÑÉ¥¹œÝ½É­½ÕÑ9…µ”€ô€ˆˆì(€€€€€€€¥˜€ …ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”¹¥ÍµÁÑä ¤€˜˜€…ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”¹¥ÍµÁÑä ¤¤(€€€€€€€€€€€Ý½É­½ÕÑ9…µ”€ôÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€¬€ˆ€´€ˆ€¬ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”ì((€€€€€€€€¼¼•Ñ•Éµ¥¹”Ý½É­½ÕÐÍ½ÕÉ”…¹µ•Ñ…‘…Ñ„(€€€€€€€EMÑÉ¥¹œÝ½É­½ÕÑM½ÕÉ”€ô€‰Ehˆì(€€€€€€€EMÑÉ¥¹œÁ•±½Ñ½¹]½É­½ÕÑ%€ô€ˆˆì(€€€€€€€EMÑÉ¥¹œÁ•±½Ñ½¹UÉ°€ô€ˆˆì(€€€€€€€EMÑÉ¥¹œÑÉ…¥¹¥¹AÉ½É…µ¥±”€ô€ˆˆì(€€€€€€€€(€€€€€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È€˜˜€…Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}É¥‘•}¥¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Ý½É­½ÕÑM½ÕÉ”€ô€‰A1=Q=8ˆì(€€€€€€€€€€€Á•±½Ñ½¹]½É­½ÕÑ%€ôÁ•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}É¥‘•}¥ì(€€€€€€€€€€€Á•±½Ñ½¹UÉ°€ôÁ•±½Ñ½¹!…¹‘±•È´ù•ÑA•±½Ñ½¹]½É­½ÕÑUÉ° ¤ì(€€€€€€€€€€€¥˜€ …±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹¥¹AÉ½É…µ¥±”€ô±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€€¼¼½È¹½¸µA•±½Ñ½¸Ý½É­½ÕÑÌ°ÕÍ”Ñ¡”Í•ÍÍ¥½¸a50™¥±”¥˜…Ù…¥±…‰±”(€€€€€€€€€€€¥˜€ …±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹¥¹AÉ½É…µ¥±”€ô±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€€€€€€(€€€€€€€Å™¥ÐèéÍ…Ù”¡™¥±•¹…µ”°M•ÍÍ¥½¸°‘•Ø´ù‘•Ù¥•QåÁ” ¤°(€€€€€€€€€€€€€€€€€€Å½‰©•Ñ}…ÍÐñ´Í¥‰¥­”€¨ø¡‘•Ø¤€üE%Q}AI=MM}%MQ99=%M€è(€€€€€€€€€€€€€€€€€€€¡Å½‰©•Ñ}…ÍÐñ™¥ÑÍ¡½ÝÉ½Ý•È€¨ø¡‘•Ø¤€üE%Q}AI=MM}MMM%=9}%MQ9€èE%Q}AI=MM}9=9¤°(€€€€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹]½É­½ÕÑQåÁ”°Ý½É­½ÕÑ9…µ”°‘•Ø´ù‰±Õ•Ñ½½Ñ¡•Ù¥”¹¹…µ” ¤°(€€€€€€€€€€€€€€€€€€Ý½É­½ÕÑM½ÕÉ”°Á•±½Ñ½¹]½É­½ÕÑ%°Á•±½Ñ½¹UÉ°°ÑÉ…¥¹¥¹AÉ½É…µ¥±”°(€€€€€€€€€€€€€€€€€€µ}Ý½É­½ÕÑIÁ”°µ}Ý½É­½ÕÑ••°¤ì(€€€€€€€±…ÍÑ¥Ñ¥±•M…Ù•€ô™¥±•¹…µ”ì((€€€€€€€€¼¼AÉ½•ÍÌÑ¡”¹•Ý±äÍ…Ù•™¥±”¥µµ•‘¥…Ñ•±ä…¹É•™É•Í Ý½É­½ÕÐµ½‘•°(€€€€€€€¥˜€¡™¥ÑAÉ½•ÍÍ½È€˜˜Ý½É­½ÕÑ5½‘•°¤ì(€€€€€€€€€€€™¥ÑAÉ½•ÍÍ½È´ùÁÉ½•ÍÍ¥±”¡™¥±•¹…µ”¤ì(€€€€€€€€€€€Ý½É­½ÕÑ5½‘•°´ùÉ•™É•Í  ¤ì(€€€€€€€ô((¥™‘•˜E}=M}9I=%(€€€€€€€¡•…±Ñ¡½¹¹•Ñ]É¥Ñ•]½É­½ÕÐ¡M•ÍÍ¥½¸°‘•Ø°Ý½É­½ÕÑ9…µ”¤ì(•¹‘¥˜((€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì((€€€€€€€€¼¼Q¡”™¥ÉÍÐÝ½É­½ÕÐÝ¥Ñ „µ¥¹ÕÑ”½˜‘…Ñ„•¹‘ÌÑ¡”™¥ÉÍÐµÍ•ÑÕÀ±½œ€¡ÍÑ…ÉÑ¥ÉÍÑM•ÑÕÁ1½œ ¤¤°™É½´Ñ¡”¹•áÐ(€€€€€€€€¼¼ÍÑ…ÉÐèÑ¡”±½œ¥ÌÍ•ÐÕÀ½¹”Á•ÈÉÕ¸¸M•ÍÍ¥½¸•ÑÌ„±¥¹”Á•ÈÍ•½¹(€€€€€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé±½}‘•‰Õ}™¥ÉÍÑ}Í•ÑÕÀ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}±½}‘•‰Õ}™¥ÉÍÑ}Í•ÑÕÀ¤¹Ñ½	½½° ¤¤ì(€€€€€€€€€€€¥¹ÐÍ•½¹‘Í]¥Ñ¡…Ñ„€ô€Àì(€€€€€€€€€€€™½È€¡½¹ÍÐM•ÍÍ¥½¹1¥¹”€™±¥¹”€èM•ÍÍ¥½¸¤ì(€€€€€€€€€€€€€€€¥˜€¡±¥¹”¹ÍÁ••€ø€Àñð±¥¹”¹Ý…ÑÐ€ø€Àñð±¥¹”¹…‘•¹”€ø€À¤ì(€€€€€€€€€€€€€€€€€€€Í•½¹‘Í]¥Ñ¡…Ñ„¬¬ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€€€€€¥˜€¡Í•½¹‘Í]¥Ñ¡…Ñ„€øô€ØÀ¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰™¥ÉÍÐµÍ•ÑÕÀ‘•‰Õœ±½œèÝ½É­½ÕÐÝ¥Ñ ‘…Ñ„Í…Ù•°½™˜™É½´Ñ¡”¹•áÐÍÑ…ÉÐˆì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé±½}‘•‰Õ}™¥ÉÍÑ}Í•ÑÕÀ°™…±Í”¤ì(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}…•ÍÍÑ½­•¸¤(€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€¹¥ÍµÁÑä ¤¤ì((€€€€€€€€€€€EMÑÉ¥¹œµ½‘”€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}ÕÁ±½…‘}µ½‘”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}ÕÁ±½…‘}µ½‘”¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€¥˜¡µ½‘”¹ÍÑ…ÉÑÍ]¥Ñ  ‰±Ý…åÌˆ¤¤ì€¼¼…±Ý…åÌ(€€€€€€€€€€€€€€€ÍÑÉ…Ù…}ÕÁ±½…‘}™¥±•}ÁÉ•Á…É” ¤ì(€€€€€€€€€€€ô•±Í”¥˜¡µ½‘”¹ÍÑ…ÉÑÍ]¥Ñ  ‰I•ÅÕ•ÍÐˆ¤¤ì(€€€€€€€€€€€€€€€Í•ÑMÑÉ…Ù…UÁ±½…‘I•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì(€€€€€€€€€€€€€€€•µ¥ÐÍÑÉ…Ù…UÁ±½…‘I•ÅÕ•ÍÑ•‘¡…¹•¡ÑÉÕ”¤ì(€€€€€€€€€€€ô(€€€€€€€ô((€€€€€€€€¼¼…Éµ¥¸½¹¹•ÐÕÁ±½…€¡¥˜•¹…‰±•¤(€€€€€€€‰½½°…Éµ¥¹}•¹…‰±•€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}ÕÁ±½…‘}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}ÕÁ±½…‘}•¹…‰±•¤¹Ñ½	½½° ¤ì(€€€€€€€¥˜€¡…Éµ¥¹}•¹…‰±•€˜˜€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}•µ…¥°°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}•µ…¥°¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€…Éµ¥¹}ÕÁ±½…‘}™¥±•}ÁÉ•Á…É” ¤ì(€€€€€€€ô((€€€€€€€€¼¼%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…€¡=ÕÑ ¤(€€€€€€€‰½½°¥¹Ñ•ÉÙ…±Í¥Õ}•¹…‰±•€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}•¹…‰±•¤¹Ñ½	½½° ¤ì((€€€€€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Õ}•¹…‰±•¤ì(€€€€€€€€€€€€¼¼¡•¬™½È…•ÍÌÑ½­•¸(€€€€€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}™¥±•}ÁÉ•Á…É” ¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô)ô()Ù½¥¡½µ•™½É´èéÍÑÉ…Ù…}ÕÁ±½…‘}™¥±•}ÁÉ•Á…É” ¤ì(€€€Å•‰Õœ ¤€ðð±…ÍÑ¥Ñ¥±•M…Ù•ì(€€€E¥±”˜¡±…ÍÑ¥Ñ¥±•M…Ù•¤ì(€€€˜¹½Á•¸¡E¥±”èé=Á•¹5½‘•±…œèéI•…‘=¹±ä¤ì(€€€E	åÑ•ÉÉ…ä™¥Ñ™¥±”€ô˜¹É•…‘±° ¤ì(€€€ÍÑÉ…Ù…}ÕÁ±½…‘}™¥±”¡™¥Ñ™¥±”°±…ÍÑ¥Ñ¥±•M…Ù•¤ì(€€€˜¹±½Í” ¤ì)ô()Ù½¥¡½µ•™½É´èéÁá}½Á•¹}±¥­•¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰Áá}½Á•¹}±¥­•ˆ¤€ðð™¥±•9…µ”ì((€€€E¥±”™¥±”¡EEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•9…µ”¤¤ì((€€€ÍÑÉ…Ù…]½É­½ÕÑ9…µ”€ôE¥±•%¹™¼¡™¥±”¹™¥±•9…µ” ¤¤¹½µÁ±•Ñ•	…Í•9…µ” ¤ì(€€€•µ¥ÐÝ½É­½ÕÑ9…µ•¡…¹•¡Ý½É­½ÕÑ9…µ” ¤¤ì(€€€¥˜€ …™¥±”¹™¥±•9…µ” ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€‰½½°¡…ÍI½ÕÑ•M•µ•¹ÑÌ€ô™…±Í”ì(€€€€€€€ì(€€€€€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì((€€€€€€€€€€€€€€€‘•±•Ñ”ÑÉ…¥¹AÉ½É…´ì(€€€€€€€€€€€ô((€€€€€€€€€€€€¼¼-50Ñ¼A`¡ÑÑÁÌè¼½ÝÝÜ¹ÁÍÙ¥ÍÕ…±¥é•È¹½´½•±•Ù…Ñ¥½¸(€€€€€€€€€€€Áàœì(€€€€€€€€€€€E1¥ÍÐñÑÉ…¥¹É½Üø±¥ÍÐì(€€€€€€€€€€€…ÕÑ¼}±¥ÍÐ€ôœ¹½Á•¸¡™¥±”¹™¥±•9…µ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€è	%-¤ì(€€€€€€€€€€€ÁáI½ÕÑ•¥±”€ô™¥±”¹™¥±•9…µ” ¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤(€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•ÑAa¥±”¡™¥±”¹™¥±•9…µ” ¤¤ì(€€€€€€€€€€€Áá}…±Ñ¥ÑÕ‘•}Á½¥¹Ñ}™½É}ÑÉ•…‘µ¥±°±…ÍÐì(€€€€€€€€€€€ÅÕ¥¹ÐÌÈ¤€ô€Àì(€€€€€€€€€€€±¥ÍÐ¹É•Í•ÉÙ”¡}±¥ÍÐ¹Í¥é” ¤€¬€Ä¤ì(€€€€€€€€€€€™½È€¡½¹ÍÐ…ÕÑ¼€™À€è}±¥ÍÐ¤ì(€€€€€€€€€€€€€€€ÑÉ…¥¹É½ÜÈì(€€€€€€€€€€€€€€€¥˜€¡À¹ÍÁ••€ø€À€˜˜¤€ø€À¤ì(€€€€€€€€€€€€€€€€€€€E•½½½É‘¥¹…Ñ”ÀÄ¡±…ÍÐ¹±…Ñ¥ÑÕ‘”°±…ÍÐ¹±½¹¥ÑÕ‘”¤ì(€€€€€€€€€€€€€€€€€€€E•½½½É‘¥¹…Ñ”ÀÈ¡À¹±…Ñ¥ÑÕ‘”°À¹±½¹¥ÑÕ‘”°À¹•±•Ù…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€€€€€È¹…é¥µÕÑ €ôÀÄ¹…é¥µÕÑ¡Q¼¡ÀÈ¤ì(€€€€€€€€€€€€€€€€€€€È¹ÍÁ••€ôÀ¹ÍÁ••ì(€€€€€€€€€€€€€€€€€€€È¹‘¥ÍÑ…¹”€ôÀ¹‘¥ÍÑ…¹”ì(€€€€€€€€€€€€€€€€€€€È¹‘ÕÉ…Ñ¥½¸€ôEQ¥µ” À°€À°€À°€À¤ì(€€€€€€€€€€€€€€€€€€€È¹‘ÕÉ…Ñ¥½¸€ôÈ¹‘ÕÉ…Ñ¥½¸¹…‘‘M•Ì¡À¹Í•½¹‘Ì¤ì(€€€€€€€€€€€€€€€€€€€È¹™½É•ÍÁ••€ôÑÉÕ”ì((€€€€€€€€€€€€€€€€€€€È¹…±Ñ¥ÑÕ‘”€ô±…ÍÐ¹•±•Ù…Ñ¥½¸ì(€€€€€€€€€€€€€€€€€€€È¹¥¹±¥¹…Ñ¥½¸€ôÀ¹¥¹±¥¹…Ñ¥½¸ì(€€€€€€€€€€€€€€€€€€€È¹±…Ñ¥ÑÕ‘”€ô±…ÍÐ¹±…Ñ¥ÑÕ‘”ì(€€€€€€€€€€€€€€€€€€€È¹±½¹¥ÑÕ‘”€ô±…ÍÐ¹±½¹¥ÑÕ‘”ì(€€€€€€€€€€€€€€€€€€€È¹Áá±…ÁÍ•€ôEQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡À¹Í•½¹‘Ì¤ì((€€€€€€€€€€€€€€€€€€€±¥ÍÐ¹…ÁÁ•¹¡È¤ì((€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€¥˜€¡¤€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€E•½½½É‘¥¹…Ñ”ÀÄ¡±…ÍÐ¹±…Ñ¥ÑÕ‘”°±…ÍÐ¹±½¹¥ÑÕ‘”¤ì(€€€€€€€€€€€€€€€€€€€€€€€E•½½½É‘¥¹…Ñ”ÀÈ¡À¹±…Ñ¥ÑÕ‘”°À¹±½¹¥ÑÕ‘”°À¹•±•Ù…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€€€€€€€€€È¹…é¥µÕÑ €ôÀÄ¹…é¥µÕÑ¡Q¼¡ÀÈ¤ì(€€€€€€€€€€€€€€€€€€€€€€€È¹‘¥ÍÑ…¹”€ôÀ¹‘¥ÍÑ…¹”ì(€€€€€€€€€€€€€€€€€€€€€€€È¹…±Ñ¥ÑÕ‘”€ô±…ÍÐ¹•±•Ù…Ñ¥½¸ì(€€€€€€€€€€€€€€€€€€€€€€€È¹¥¹±¥¹…Ñ¥½¸€ôÀ¹¥¹±¥¹…Ñ¥½¸ì(€€€€€€€€€€€€€€€€€€€€€€€È¹±…Ñ¥ÑÕ‘”€ô±…ÍÐ¹±…Ñ¥ÑÕ‘”ì(€€€€€€€€€€€€€€€€€€€€€€€È¹±½¹¥ÑÕ‘”€ô±…ÍÐ¹±½¹¥ÑÕ‘”ì(€€€€€€€€€€€€€€€€€€€€€€€È¹Áá±…ÁÍ•€ôEQ¥µ” À°€À°€À¤¹…‘‘M•Ì¡À¹Í•½¹‘Ì¤ì((€€€€€€€€€€€€€€€€€€€€€€€±¥ÍÐ¹…ÁÁ•¹¡È¤ì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€±…ÍÐ€ôÀì(€€€€€€€€€€€€€€€¤¬¬ì(€€€€€€€€€€€ô(€€€€€€€€€€€Í•Ñ5…ÁÍY¥Í¥‰±”¡ÑÉÕ”¤ì(€€€€€€€€€€€¥˜€¡œ¹•ÑY¥‘•½UI0 ¤¹¥ÍµÁÑä ¤€ôô™…±Í”¤ì(€€€€€€€€€€€€€€€µ½Ù¥•¥±•9…µ”€ôEUÉ°¡œ¹•ÑY¥‘•½UI0 ¤¤ì(€€€€€€€€€€€€€€€•µ¥ÐÙ¥‘•½A…Ñ¡¡…¹•¡µ½Ù¥•¥±•9…µ”¤ì(€€€€€€€€€€€€€€€Í•ÑY¥‘•½%½¹Y¥Í¥‰±”¡ÑÉÕ”¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡E¥±”èé•á¥ÍÑÌ¡™¥±”¹™¥±•9…µ” ¤¹É•Á±…” ˆ¹Áàˆ°€ˆ¹µÀÐˆ¤¤¤ì(€€€€€€€€€€€€€€€µ½Ù¥•¥±•9…µ”€ôEUÉ°èé™É½µ1½…±¥±”¡™¥±”¹™¥±•9…µ” ¤¹É•Á±…” ˆ¹Áàˆ°€ˆ¹µÀÐˆ¤¤ì(€€€€€€€€€€€€€€€•µ¥ÐÙ¥‘•½A…Ñ¡¡…¹•¡µ½Ù¥•¥±•9…µ”¤ì(€€€€€€€€€€€€€€€Í•ÑY¥‘•½%½¹Y¥Í¥‰±”¡ÑÉÕ”¤ì(€€€€€€€€€€€ô(€€€€€€€€€€€¡…ÍI½ÕÑ•M•µ•¹ÑÌ€ô€…±¥ÍÐ¹¥ÍµÁÑä ¤ì(€€€€€€€€€€€ÑÉ…¥¹AÉ½É…´€ô¹•ÜÑÉ…¥¹ÁÉ½É…´¡±¥ÍÐ°‰±Õ•Ñ½½Ñ¡5…¹…•È°¹Õ±±ÁÑÈ°¹Õ±±ÁÑÈ°Ù¥‘•½%½¹Y¥Í¥‰±” ¤¤ì(€€€€€€€ô((€€€€€€€ÑÉ…¥¹AÉ½É…µM¥¹…±Ì ¤ì(€€€€€€€¥˜€¡¡…ÍI½ÕÑ•M•µ•¹ÑÌ¤ì(€€€€€€€€€€€€¼¼UÍ”Ñ¡”Í…µ”Ehµ½¹±äÁ…ÕÍ”½É•ÍÕµ”…ÌMÑ…ÉÐ]½É­½ÕÐ°Ý¥Ñ¡½ÕÐÍÑ½ÁÁ¥¹œÑ¡”•ÅÕ¥Áµ•¹Ð¸(€€€€€€€€€€€ÑÉ…¥¹ÁÉ½É…µ}…ÕÑ½ÍÑ…ÉÑ}É•ÅÕ•ÍÑ• ¤ì(€€€€€€€ô(€€€ô)ô()Ù½¥¡½µ•™½É´èé™¥Ñ™¥±•}ÁÉ•Ù¥•Ý}±¥­•¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰™¥Ñ™¥±•}ÁÉ•Ù¥•Ý}±¥­•…±±•Ý¥Ñ UI0èˆ¤€ðð™¥±•9…µ”ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰UI0Ñ½MÑÉ¥¹œèˆ¤€ðð™¥±•9…µ”¹Ñ½MÑÉ¥¹œ ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰UI0Ñ½1½…±¥±”èˆ¤€ðð™¥±•9…µ”¹Ñ½1½…±¥±” ¤ì((€€€€¼¼UÍ”Ñ¡”™Õ±°™¥±”Á…Ñ ‘¥É•Ñ±ä¥¹ÍÑ•…½˜É•½¹ÍÑÉÕÑ¥¹œ¥Ð(€€€EMÑÉ¥¹œ™¥±•A…Ñ €ô™¥±•9…µ”¹Ñ½1½…±¥±” ¤ì(€€€E¥±”™¥±”¡™¥±•A…Ñ ¤ì(€€€Å•‰Õœ ¤€ðð€‰=Á•¹¥¹œ%P™¥±”èˆ€ðð™¥±•A…Ñ ì((€€€¥˜€¡™¥±”¹•á¥ÍÑÌ ¤¤ì(€€€€€€€E1¥ÍÐñM•ÍÍ¥½¹1¥¹”ø„ì(€€€€€€€%Q}MA=IPÍÁ½ÉÐì(€€€€€€€EMÑÉ¥¹œÝ½É­½ÕÑ9…µ”ì(€€€€€€€Å™¥Ðèé½Á•¸¡™¥±•A…Ñ °€™„°€™ÍÁ½ÉÐ°€™Ý½É­½ÕÑ9…µ”¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%P™¥±”É•…èˆ€ðð„¹Í¥é” ¤€ðð€‰É•½É‘Ì°ÍÁ½ÉÐèˆ€ððÍÁ½ÉÐ€ðð€‰Ý½É­½ÕÑ9…µ”èˆ€ððÝ½É­½ÕÑ9…µ”ì(€€€€€€€¥˜€ …„¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Ñ¡¥Ì´ù¥¹¹•ÉQ•µÁ±…Ñ•5…¹…•È´ùÁÉ•Ù¥•ÝM•ÍÍ¥½¹=¹¡…ÉÐ ™„°ÍÁ½ÉÐ°Ý½É­½ÕÑ9…µ”¤ì(€€€€€€€€€€€•µ¥ÐÁÉ•Ù¥•Ý¥Ñ¥±”¡™¥±•A…Ñ °EQ¥µ” À°À°À°À¤¹…‘‘M•Ì¡„¹±…ÍÐ ¤¹•±…ÁÍ•‘Q¥µ”¤¹Ñ½MÑÉ¥¹œ ¤°Ý½É­½ÕÑ9…µ”¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰9¼‘…Ñ„É•…™É½´%P™¥±”ˆì(€€€€€€€ô(€€€ô•±Í”ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%P™¥±”‘½•Ì¹½Ð•á¥ÍÐèˆ€ðð™¥±•A…Ñ ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÁáÁÉ•Ù¥•Ý}½Á•¹}±¥­•¡½¹ÍÐEUÉ°€™™¥±•9…µ”¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÁáÁÉ•Ù¥•Ý}½Á•¹}±¥­•ˆ¤€ðð™¥±•9…µ”ì((€€€E¥±”™¥±”¡EEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•9…µ”¤¤ì(€€€Å•‰Õœ ¤€ðð™¥±”¹™¥±•9…µ” ¤ì((€€€¥˜€ …™¥±”¹™¥±•9…µ” ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€Áàœì(€€€€€€€€¼¼½É”¹¼±½½À™½ÈÁÉ•Ù¥•ÜÑ¼Í¡½Ü…ÑÕ…°A`‘¥ÍÑ…¹”(€€€€€€€…ÕÑ¼}±¥ÍÐ€ôœ¹½Á•¸¡™¥±”¹™¥±•9…µ” ¤°‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€è	%-°ÑÉÕ”¤ì(€€€€€€€Áá}ÁÉ•Ù¥•Ü¹±•…ÉA…Ñ  ¤ì(€€€€€€€™½È€¡½¹ÍÐ…ÕÑ¼€™À€è}±¥ÍÐ¤ì(€€€€€€€€€€€Áá}ÁÉ•Ù¥•Ü¹…‘‘½½É‘¥¹…Ñ”¡E•½½½É‘¥¹…Ñ”¡À¹±…Ñ¥ÑÕ‘”°À¹±½¹¥ÑÕ‘”°À¹•±•Ù…Ñ¥½¸¤¤ì(€€€€€€€ô(€€€€€€€€¼¼M•Ð‘¥ÍÑ…¹”	=IÍ•Ñ•½A…Ñ Ñ¼•¹ÍÕÉ”E50½¹•½Á…Ñ¡¡…¹•¡…Ì½ÉÉ•ÐÙ…±Õ”(€€€€€€€Á…Ñ¡½¹ÑÉ½±±•È¹Í•Ñ¥ÍÑ…¹”¡œ¹•ÑQ½Ñ…±¥ÍÑ…¹” ¤¤ì(€€€€€€€Á…Ñ¡½¹ÑÉ½±±•È¹Í•Ñ•½A…Ñ ¡Áá}ÁÉ•Ù¥•Ü¤ì(€€€€€€€Á…Ñ¡½¹ÑÉ½±±•È¹Í•Ñ•¹Ñ•È¡Áá}ÁÉ•Ù¥•Ü¹•¹Ñ•È ¤¤ì(€€€ô)ô()EMÑÉ¥¹1¥ÍÐ¡½µ•™½É´èé‰±Õ•Ñ½½Ñ¡•Ù¥•Ì ¤ì((€€€EMÑÉ¥¹1¥ÍÐÈì(€€€È¹…ÁÁ•¹¡EMÑÉ¥¹1¥Ñ•É…° ‰¥Í…‰±•ˆ¤¤ì(€€€È¹…ÁÁ•¹¡EMÑÉ¥¹1¥Ñ•É…° ‰]¥™¤ˆ¤¤ì((€€€€¼¼%¹±Õ‘”¹•ÑÝ½É¬µ‘¥Í½Ù•É•%I=8•ÅÕ¥Áµ•¹Ð…±½¹Í¥‘”	±Õ•Ñ½½Ñ ‘•Ù¥•Ì¸(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È¤ì(€€€€€€€™½È€¡½¹ÍÐ¥É½¹•Ù¥•%¹™¼€™‘•Ø€è‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘¥É½¹•Ù¥•Ì ¤¤(€€€€€€€€€€€È¹…ÁÁ•¹¡‘•Ø¹‘¥ÍÁ±…å9…µ”¤ì(€€€ô((€€€€¼¼½±±•Ð¹…µ•‘•Ù¥•Ì…¹Í½ÉÐ‰äIMM$‘•Í•¹‘¥¹œ€¡ÍÑÉ½¹•ÍÐÍ¥¹…°™¥ÉÍÐ¤(€€€E1¥ÍÐñE	±Õ•Ñ½½Ñ¡•Ù¥•%¹™¼øÍ½ÉÑ•ì(€€€™½È€¡½¹ÍÐE	±Õ•Ñ½½Ñ¡•Ù¥•%¹™¼€™ˆ€èÅÍ½¹ÍÐ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥•Ì¤¤ì(€€€€€€€¥˜€ …ˆ¹¹…µ” ¤¹ÑÉ¥µµ• ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Í½ÉÑ•¹…ÁÁ•¹¡ˆ¤ì(€€€€€€€ô(€€€ô(€€€ÍÑèéÍ½ÉÐ¡Í½ÉÑ•¹‰•¥¸ ¤°Í½ÉÑ•¹•¹ ¤°mt¡½¹ÍÐE	±Õ•Ñ½½Ñ¡•Ù¥•%¹™¼€™„°½¹ÍÐE	±Õ•Ñ½½Ñ¡•Ù¥•%¹™¼€™ˆ¤ì(€€€€€€€É•ÑÕÉ¸„¹ÉÍÍ¤ ¤€øˆ¹ÉÍÍ¤ ¤ì(€€€ô¤ì((€€€™½È€¡½¹ÍÐE	±Õ•Ñ½½Ñ¡•Ù¥•%¹™¼€™ˆ€èÅÍ½¹ÍÐ¡Í½ÉÑ•¤¤ì(€€€€€€€€¼¼½¹Ù•ÉÐIMM$Ñ¼ÁÉ½á¥µ¥Ñä€”è€´ÐÀ‘	´€ô€ÄÀÀ”°€´ÄÀÀ‘	´€ô€À”(€€€€€€€¥¹ÐÁÉ½á¥µ¥Ñä€ôÅ	½Õ¹ À°€¡¥¹Ð¤ ¡ˆ¹ÉÍÍ¤ ¤€¬€ÄÀÀ¤€¨€ÄÀÀ€¼€ØÀ¤°€ÄÀÀ¤ì(€€€€€€€È¹…ÁÁ•¹¡EMÑÉ¥¹œ ˆ”Ä€ ”È”¤ˆ¤¹…Éœ¡ˆ¹¹…µ” ¤¤¹…Éœ¡ÁÉ½á¥µ¥Ñä¤¤ì(€€€ô(€€€É•ÑÕÉ¸Èì)ô()EMÑÉ¥¹1¥ÍÐ¡½µ•™½É´èéµ•ÑÉ¥Ì ¤ìÉ•ÑÕÉ¸‰±Õ•Ñ½½Ñ¡‘•Ù¥”èéµ•ÑÉ¥Ì ¤ìô()E‰ÍÑÉ…Ñ=ÕÑ èé5½‘¥™åA…É…µ•Ñ•ÉÍÕ¹Ñ¥½¸)¡½µ•™½É´èé‰Õ¥±‘5½‘¥™åA…É…µ•Ñ•ÉÍÕ¹Ñ¥½¸¡½¹ÍÐEUÉ°€™±¥•¹Ñ%‘•¹Ñ¥™¥•È°½¹ÍÐEUÉ°€™±¥•¹Ñ%‘•¹Ñ¥™¥•ÉM¡…É•‘-•ä¤ì(€€€É•ÑÕÉ¸m±¥•¹Ñ%‘•¹Ñ¥™¥•È°±¥•¹Ñ%‘•¹Ñ¥™¥•ÉM¡…É•‘-•åt¡E‰ÍÑÉ…Ñ=ÕÑ èéMÑ…”ÍÑ…”°EY…É¥…¹Ñ5…À€©Á…É…µ•Ñ•ÉÌ¤ì(€€€€€€€¥˜€¡ÍÑ…”€ôôE‰ÍÑÉ…Ñ=ÕÑ èéMÑ…”èéI•ÅÕ•ÍÑ¥¹ÕÑ¡½É¥é…Ñ¥½¸¤ì(€€€€€€€€€€€Á…É…µ•Ñ•ÉÌ´ù¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰É•ÍÁ½¹Í•QåÁ”ˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰½‘”ˆ¤¤ì€¼¨I•ÅÕ•ÍÐÉ•™É•Í Ñ½­•¸¨¼(€€€€€€€€€€€Á…É…µ•Ñ•ÉÌ´ù¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁÉ½Ù…±}ÁÉ½µÁÐˆ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰™½É”ˆ¤¤ì€¼¨™½É”ÕÍ•È¡•¬Í½Á”……¥¸€¨¼(€€€€€€€€€€€E	åÑ•ÉÉ…ä½‘”€ôÁ…É…µ•Ñ•ÉÌ´ùÙ…±Õ”¡EMÑÉ¥¹1¥Ñ•É…° ‰½‘”ˆ¤¤¹Ñ½	åÑ•ÉÉ…ä ¤ì(€€€€€€€€€€€€¼¼=8PQ=U Q!%L1%9°Q!9-LI½‰•ÉÑ¼Y¥½±„(€€€€€€€€€€€€ ©Á…É…µ•Ñ•ÉÌ¥mEMÑÉ¥¹1¥Ñ•É…° ‰½‘”ˆ¥t€ôEUÉ°èé™É½µA•É•¹Ñ¹½‘¥¹œ¡½‘”¤ì€¼¼9=Qè=±½‘”É•Á±…•‰ä(€€€€€€€ô(€€€€€€€¥˜€¡ÍÑ…”€ôôE‰ÍÑÉ…Ñ=ÕÑ èéMÑ…”èéI•™É•Í¡¥¹•ÍÍQ½­•¸¤ì(€€€€€€€€€€€Á…É…µ•Ñ•ÉÌ´ù¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}¥ˆ¤°±¥•¹Ñ%‘•¹Ñ¥™¥•È¤ì(€€€€€€€€€€€Á…É…µ•Ñ•ÉÌ´ù¥¹Í•ÉÐ¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}Í•É•Ðˆ¤°±¥•¹Ñ%‘•¹Ñ¥™¥•ÉM¡…É•‘-•ä¤ì(€€€€€€€ô(€€€ôì)ô()Ù½¥¡½µ•™½É´èéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸ ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€¼¼EUÉ±EÕ•ÉäÁ…É…µÌì€¼½9=Qè±…éäµÕ¹ÕÍ”µ¹½¸µÑ¥É¥…°µÙ…É¥…‰±”((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤ì((€€€€€€€ÍÑÉ…Ù…}½¹¹•Ð ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ¡EUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½ÝÝÜ¹ÍÑÉ…Ù„¹½´½½…ÕÑ ½Ñ½­•¸üˆ¤¤¤ì(€€€É•ÅÕ•ÍÐ¹Í•ÑI…Ý!•…‘•È ‰½¹Ñ•¹ÐµQåÁ”ˆ°€‰…ÁÁ±¥…Ñ¥½¸½àµÝÝÜµ™½É´µÕÉ±•¹½‘•ˆ¤ì((€€€€¼¼Í•ÐÁ…É…µÌ(€€€EMÑÉ¥¹œ‘…Ñ„ì(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}¥ôˆMQIY}1%9Q}%}L¤ì(¥™‘•˜MQIY}MIQ}-d(€€€‘…Ñ„€¬ô€ˆ™±¥•¹Ñ}Í•É•Ðôˆì(€€€‘…Ñ„€¬ôMQI%9%d¡MQIY}MIQ}-d¤ì(•¹‘¥˜(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ˆ™É•™É•Í¡}Ñ½­•¸ôˆ¤€¬Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ˆ™É…¹Ñ}ÑåÁ”õÉ•™É•Í¡}Ñ½­•¸ˆ¤ì((€€€€¼¼µ…­”É•ÅÕ•ÍÐ(€€€¥˜€¡µ…¹…•È¤ì((€€€€€€€‘•±•Ñ”µ…¹…•Èì(€€€€€€€µ…¹…•È€ô¹Õ±±ÁÑÈì(€€€ô(€€€µ…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ôµ…¹…•È´ùÁ½ÍÐ¡É•ÅÕ•ÍÐ°‘…Ñ„¹Ñ½1…Ñ¥¸Ä ¤¤ì((€€€€¼¼‰±½­¥¹œÉ•ÅÕ•ÍÐ(€€€EÙ•¹Ñ1½½À±½½Àì(€€€½¹¹•Ð¡É•Á±ä°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°€™±½½À°€™EÙ•¹Ñ1½½ÀèéÅÕ¥Ð¤ì(€€€±½½À¹•á•Œ ¤ì((€€€¥¹ÐÍÑ…ÑÕÍ½‘”€ôÉ•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰!QQ@É•ÍÁ½¹Í”½‘”è€ˆ¤€ððÍÑ…ÑÕÍ½‘”ì((€€€€¼¼½½ÁÌ°¹¼‘¥”(€€€¥˜€¡É•Á±ä´ù•ÉÉ½È ¤€„ô€À¤ì(€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰½Ð•ÉÉ½Èˆ¤€ððÅUÑ˜áAÉ¥¹Ñ…‰±”¡É•Á±ä´ù•ÉÉ½ÉMÑÉ¥¹œ ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑÉ…Ù„ÕÑ …¥±•„ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼±•ÑÌ•áÑÉ…ÐÑ¡”…•ÍÌÑ½­•¸°…¹Á½ÍÍ¥‰±ä„¹•ÜÉ•™É•Í Ñ½­•¸(€€€E	åÑ•ÉÉ…äÈ€ôÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€€¼¼Ñ¡”‰½‘ä¡…ÌÑ¡”…•ÍÌ…¹É•™É•Í Ñ½­•¹ÌìÕÍ•ÉÌµ…ä…ÑÑ… ±½ÌÑ¼ÁÕ‰±¥Œ¥ÍÍÕ•Ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰½ÐÉ•ÍÁ½¹Í”èˆ¤€ððÈ¹Í¥é” ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰‰åÑ•Ìˆ¤ì((€€€E)Í½¹A…ÉÍ•ÉÉ½ÈÁ…ÉÍ•ÉÉ½Èì(€€€E)Í½¹½Õµ•¹Ð‘½Õµ•¹Ð€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡È°€™Á…ÉÍ•ÉÉ½È¤ì((€€€€¼¼™…¥±•Ñ¼Á…ÉÍ”É•ÍÕ±Ð€„ü(€€€¥˜€¡Á…ÉÍ•ÉÉ½È¹•ÉÉ½È€„ôE)Í½¹A…ÉÍ•ÉÉ½Èèé9½ÉÉ½È¤ì(€€€€€€€Å•‰Õœ ¤€ððÑÈ ‰)M=8Á…ÉÍ•È•ÉÉ½Èˆ¤€ððÁ…ÉÍ•ÉÉ½È¹•ÉÉ½ÉMÑÉ¥¹œ ¤ì(€€€ô((€€€EMÑÉ¥¹œ…•ÍÍ}Ñ½­•¸€ô‘½Õµ•¹ÑmEMÑÉ¥¹1¥Ñ•É…° ‰…•ÍÍ}Ñ½­•¸ˆ¥t¹Ñ½MÑÉ¥¹œ ¤ì(€€€EMÑÉ¥¹œÉ•™É•Í¡}Ñ½­•¸€ô‘½Õµ•¹ÑmEMÑÉ¥¹1¥Ñ•É…° ‰É•™É•Í¡}Ñ½­•¸ˆ¥t¹Ñ½MÑÉ¥¹œ ¤ì((€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°…•ÍÍ}Ñ½­•¸¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸°É•™É•Í¡}Ñ½­•¸¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}±…ÍÑÉ•™É•Í °E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¤ì((€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑÉ…Ù„1½¥¸=,„ˆ¤¤ì)ô()‰½½°¡½µ•™½É´èéÍÑÉ…Ù…}ÕÁ±½…‘}™¥±”¡½¹ÍÐE	åÑ•ÉÉ…ä€™‘…Ñ„°½¹ÍÐEMÑÉ¥¹œ€™É•µ½Ñ•¹…µ”¤ì((€€€ÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸ ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œÑ½­•¸€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€Å•‰Õœ ¤€ðð€‰¥±”Í¥é”Ñ¼ÕÁ±½…èˆ€ðð‘…Ñ„¹Í¥é” ¤€ðð€‰‰åÑ•Ìˆì(€€€Å•‰Õœ ¤€ðð€‰I•µ½Ñ”™¥±•¹…µ”èˆ€ððÉ•µ½Ñ•¹…µ”ì((€€€€¼¼Q¡”XÌA$‘½ŒÍ…¥€‰¡ÑÑÁÌè¼½…Á¤¹ÍÑÉ…Ù„¹½´ˆ‰ÕÐ¥Ð¥Ì¹½ÐÝ½É­¥¹œå•Ð(€€€EUÉ°ÕÉ°€ôEUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½ÝÝÜ¹ÍÑÉ…Ù„¹½´½…Á¤½ØÌ½ÕÁ±½…‘Ìˆ¤¤ì(€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ€ôE9•ÑÝ½É­I•ÅÕ•ÍÐ¡ÕÉ°¤ì((€€€€¼¼EMÑÉ¥¹œ‰½Õ¹‘…Éä€ôEMÑÉ¥¹œèé¹Õµ‰•È¡ÅÉ…¹ ¤€¨€ äÀÀÀÀÀÀÀÀÀÀ¤€¼€¡I9}5`€¬€Ä¤€¬€ÄÀÀÀÀÀÀÀÀÀÀ°€ÄØ¤ì(€€€EMÑÉ¥¹œ‰½Õ¹‘…Éä€ôEY…É¥…¹Ð¡EI…¹‘½µ•¹•É…Ñ½Èèé±½‰…° ¤´ù•¹•É…Ñ” ¤¤¹Ñ½MÑÉ¥¹œ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EI…¹‘½µ•¹•É…Ñ½Èèé±½‰…° ¤´ù•¹•É…Ñ” ¤¤¹Ñ½MÑÉ¥¹œ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EI…¹‘½µ•¹•É…Ñ½Èèé±½‰…° ¤´ù•¹•É…Ñ” ¤¤¹Ñ½MÑÉ¥¹œ ¤ì€¼¼9=QèÅÉ…¹¥Ì‘•ÁÉ•…Ñ•((€€€€¼¼5U1Q%AIP€¨¨¨¨¨¨¨¨¨¨¨¨¨¨¨¨¨((€€€E!ÑÑÁ5Õ±Ñ¥A…ÉÐ€©µÕ±Ñ¥A…ÉÐ€ô¹•ÜE!ÑÑÁ5Õ±Ñ¥A…ÉÐ¡E!ÑÑÁ5Õ±Ñ¥A…ÉÐèé½Éµ…Ñ…QåÁ”¤ì(€€€µÕ±Ñ¥A…ÉÐ´ùÍ•Ñ	½Õ¹‘…Éä¡‰½Õ¹‘…Éä¹Ñ½1…Ñ¥¸Ä ¤¤ì((€€€E!ÑÑÁA…ÉÐ…•ÍÍQ½­•¹A…ÉÐì(€€€…•ÍÍQ½­•¹A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰…•ÍÍ}Ñ½­•¹pˆˆ¤¤¤ì(€€€…•ÍÍQ½­•¹A…ÉÐ¹Í•Ñ	½‘ä¡Ñ½­•¸¹Ñ½1…Ñ¥¸Ä ¤¤ì(€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡…•ÍÍQ½­•¹A…ÉÐ¤ì((€€€E!ÑÑÁA…ÉÐ…Ñ¥Ù¥Ñå9…µ•A…ÉÐì(€€€…Ñ¥Ù¥Ñå9…µ•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰¹…µ•pˆˆ¤¤¤ì((€€€EMÑÉ¥¹œÁÉ•™¥à€ôEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤ì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}‘…Ñ•}ÁÉ•™¥à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}‘…Ñ•}ÁÉ•™¥à¤¹Ñ½	½½° ¤¤(€€€€€€€ÁÉ•™¥à€ô€ˆ€ˆ€¬E…Ñ”èéÕÉÉ•¹Ñ…Ñ” ¤¹Ñ½MÑÉ¥¹œ¡EÐèéQ•áÑ…Ñ”¤ì((€€€€¼¼ÕÍ”µ•Ñ…‘…Ñ„½¹™¥œ¥˜Ñ¡”ÕÍ•ÈÍ•±•Ñ•¥Ð(€€€EMÑÉ¥¹œ…Ñ¥Ù¥Ñå9…µ”€ô(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}ÍÕ™™¥à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}ÍÕ™™¥à¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€ …ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€´€ˆ¤€¬ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”€¬…Ñ¥Ù¥Ñå9…µ”ì(€€€€€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È€˜˜(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ•±½Ñ½¹}‘•ÍÉ¥ÁÑ¥½¹}±¥¹¬°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á•±½Ñ½¹}‘•ÍÉ¥ÁÑ¥½¹}±¥¹¬¤¹Ñ½	½½° ¤¤(€€€€€€€€€€€…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¸€ô(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½µ•µ‰•ÉÌ¹½¹•Á•±½Ñ½¸¹½´½±…ÍÍ•Ì½å±¥¹œýµ½‘…°õ±…ÍÍ•Ñ…¥±Í5½‘…°™±…ÍÍ%ôˆ¤€¬(€€€€€€€€€€€€€€€Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}É¥‘•}¥ì(€€€ô•±Í”ì(€€€€€€€EMÑÉ¥¹œ…Ñ¥Ù¥Ñå1…‰•°€ôEMÑÉ¥¹1¥Ñ•É…° ‰I¥‘”ˆ¤ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€€€€€€€€€…Ñ¥Ù¥Ñå1…‰•°€ôEMÑÉ¥¹1¥Ñ•É…° ‰IÕ¸ˆ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€…Ñ¥Ù¥Ñå1…‰•°€ôEMÑÉ¥¹1¥Ñ•É…° ‰I½Üˆ¤ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€…Ñ¥Ù¥Ñå1…‰•°€ôÕÁ±½…‘Ñ¥Ù¥Ñå1…‰•±É½µ¥Ñ¥±”¡É•µ½Ñ•¹…µ”¤ì(€€€€€€€ô(€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÁÉ•™¥à€¬…Ñ¥Ù¥Ñå1…‰•°€¬…Ñ¥Ù¥Ñå9…µ”ì(€€€ô(€€€…Ñ¥Ù¥Ñå9…µ•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹ÑQåÁ•!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ•áÐ½Á±…¥¸í¡…ÉÍ•ÐõÕÑ˜´àˆ¤¤¤ì(€€€…Ñ¥Ù¥Ñå9…µ•A…ÉÐ¹Í•Ñ	½‘ä¡…Ñ¥Ù¥Ñå9…µ”¹Ñ½UÑ˜à ¤¤ì(€€€¥˜€¡…Ñ¥Ù¥Ñå9…µ”€„ôE1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤ì(€€€€€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡…Ñ¥Ù¥Ñå9…µ•A…ÉÐ¤ì(€€€ô((€€€E!ÑÑÁA…ÉÐ…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¹A…ÉÐì(€€€…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¹A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰‘•ÍÉ¥ÁÑ¥½¹pˆˆ¤¤¤ì(€€€…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¹A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹ÑQåÁ•!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ•áÐ½Á±…¥¸í¡…ÉÍ•ÐõÕÑ˜´àˆ¤¤¤ì(€€€…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¹A…ÉÐ¹Í•Ñ	½‘ä¡…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¸¹Ñ½UÑ˜à ¤¤ì(€€€¥˜€¡…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¸€„ôE1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤ì(€€€€€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¹A…ÉÐ¤ì(€€€ô((€€€€¼¼ÕÁ±½…™¥±”‘…Ñ„(€€€EMÑÉ¥¹œ™¥±•¹…µ”€ôE¥±•%¹™¼¡É•µ½Ñ•¹…µ”¤¹‰…Í•9…µ” ¤ì((€€€E!ÑÑÁA…ÉÐ‘…Ñ…QåÁ•A…ÉÐì(€€€‘…Ñ…QåÁ•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰‘…Ñ…}ÑåÁ•pˆˆ¤¤¤ì(€€€‘…Ñ…QåÁ•A…ÉÐ¹Í•Ñ	½‘ä ‰™¥Ðˆ¤ì(€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡‘…Ñ…QåÁ•A…ÉÐ¤ì((€€€E!ÑÑÁA…ÉÐ•áÑ•É¹…±%‘A…ÉÐì(€€€•áÑ•É¹…±%‘A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰•áÑ•É¹…±}¥‘pˆˆ¤¤¤ì(€€€•áÑ•É¹…±%‘A…ÉÐ¹Í•Ñ	½‘ä¡™¥±•¹…µ”¹Ñ½UÑ˜à ¤¤ì(€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡•áÑ•É¹…±%‘A…ÉÐ¤ì((€€€E!ÑÑÁA…ÉÐ™¥±•A…ÉÐì(€€€™¥±•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹ÑQåÁ•!•…‘•È°EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½½Ñ•ÐµÍÑÉ•…´ˆ¤¤¤ì(€€€™¥±•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰™¥±•pˆì™¥±•¹…µ”õpˆˆ¤€¬É•µ½Ñ•¹…µ”€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰pˆìÑåÁ”õp‰…ÁÁ±¥…Ñ¥½¸½½Ñ•ÐµÍÑÉ•…µpˆˆ¤¤¤ì(€€€™¥±•A…ÉÐ¹Í•Ñ	½‘ä¡‘…Ñ„¤ì(€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡™¥±•A…ÉÐ¤ì((€€€€¼¼Ñ¡¥ÌµÕÍÐ‰”Á•É™½Éµ•…Íå¹¡É½¹½ÕÍ±ä…¹…±°µ…‘”(€€€€¼¼Ñ¼¹½Ñ¥™å]É¥Ñ•½µÁ±•Ñ•¡EMÑÉ¥¹œÉ•µ½Ñ•¹…µ”°EMÑÉ¥¹œµ•ÍÍ…”¤Ý¡•¸‘½¹”(€€€¥˜€¡µ…¹…•È¤ì((€€€€€€€‘•±•Ñ”µ…¹…•Èì(€€€€€€€µ…¹…•È€ô€Àì(€€€ô(€€€µ…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€É•Á±åMÑÉ…Ù„€ôµ…¹…•È´ùÁ½ÍÐ¡É•ÅÕ•ÍÐ°µÕ±Ñ¥A…ÉÐ¤ì((€€½¹¹•Ð¡É•Á±åMÑÉ…Ù„°€™E9•ÑÝ½É­I•Á±äèéÕÁ±½…‘AÉ½É•ÍÌ°(€€€€€€€€€€€mt¡Å¥¹ÐØÐ‰åÑ•ÍM•¹Ð°Å¥¹ÐØÐ‰åÑ•ÍQ½Ñ…°¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰UÁ±½…ÁÉ½É•ÍÌèˆ€ðð‰åÑ•ÍM•¹Ð€ðð€ˆ¼ˆ€ðð‰åÑ•ÍQ½Ñ…°ì(€€€€€€€€€€€ô¤ì€€€€((€€€€¼¼…Ñ ™¥¹¥Í¡•Í¥¹…°(€€€½¹¹•Ð¡É•Á±åMÑÉ…Ù„°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°Ñ¡¥Ì°€™¡½µ•™½É´èéÝÉ¥Ñ•¥±•½µÁ±•Ñ•¤ì(¥˜€¡EQ}YIM%=8€øôEQ}YIM%=9}!, Ô°€ÄÌ°€À¤¤(€€€½¹¹•Ð¡É•Á±åMÑÉ…Ù„°€™E9•ÑÝ½É­I•Á±äèé•ÉÉ½É=ÕÉÉ•°Ñ¡¥Ì°€™¡½µ•™½É´èé•ÉÉ½É=ÕÉÉ•‘UÁ±½…‘MÑÉ…Ù„¤ì(•¹‘¥˜(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()Ù½¥¡½µ•™½É´èé•ÉÉ½É=ÕÉÉ•‘UÁ±½…‘MÑÉ…Ù„¡E9•ÑÝ½É­I•Á±äèé9•ÑÝ½É­ÉÉ½È½‘”¤ì(€€€Å•‰Õœ ¤€ðð€‰MÑÉ…Ù„ÕÁ±½…•ÉÉ½È‘•Ñ…¥±Ìèˆì(€€€Å•‰Õœ ¤€ðð€‰ÉÉ½È½‘”èˆ€ðð½‘”ì(€€€¥˜¡É•Á±åMÑÉ…Ù„¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰ÉÉ½ÈÍÑÉ¥¹œèˆ€ððÉ•Á±åMÑÉ…Ù„´ù•ÉÉ½ÉMÑÉ¥¹œ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰!QQ@ÍÑ…ÑÕÌ½‘”èˆ€ððÉ•Á±åMÑÉ…Ù„´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì((€€€€€€€E	åÑ•ÉÉ…ä•ÉÉ½É…Ñ„€ôÉ•Á±åMÑÉ…Ù„´ùÉ•…‘±° ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰ÉÉ½ÈÉ•ÍÁ½¹Í”‰½‘äèˆ€ððEMÑÉ¥¹œ¡•ÉÉ½É…Ñ„¤ì(€€€€€€€€(€€€€€€€E)Í½¹½Õµ•¹Ð©Í½¹I•ÍÁ½¹Í”€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡•ÉÉ½É…Ñ„¤ì(€€€€€€€¥˜€ …©Í½¹I•ÍÁ½¹Í”¹¥Í9Õ±° ¤¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰)M=8•ÉÉ½Èµ•ÍÍ…”èˆ€ðð©Í½¹I•ÍÁ½¹Í”¹Ñ½)Í½¸ ¤ì(€€€€€€€ô(€€€€€€€€(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑÉ…Ù„UÁ±½……¥±•è€”Äˆ¤¹…Éœ¡É•Á±åMÑÉ…Ù„´ù•ÉÉ½ÉMÑÉ¥¹œ ¤¤¤ì€€€€€€€€(€€€ô•±Í”ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑÉ…Ù„UÁ±½……¥±•ˆ¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÝÉ¥Ñ•¥±•½µÁ±•Ñ• ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÍÑÉ…Ù„ÕÁ±½…½µÁ±•Ñ•„ˆ¤ì((€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ôÍÑ…Ñ¥}…ÍÐñE9•ÑÝ½É­I•Á±ä€¨ø¡E=‰©•ÐèéÍ•¹‘•È ¤¤ì((€€€EMÑÉ¥¹œÉ•ÍÁ½¹Í”€ôÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€€¼¼EMÑÉ¥¹œÕÁ±½…‘ÉÉ½È€ôEMÑÉ¥¹1¥Ñ•É…° ‰¥¹Ù…±¥É•ÍÁ½¹Í”½ÈÁ…ÉÍ•È•ÉÉ½Èˆ¤ì(€€€€¼¼9=Qè±…éäµÕ¹ÕÍ•µ¹½¸µÑÉ¥Ù¥…°µÙ…É¥…‰±”((€€€Å•‰Õœ ¤€ðð€‰É•Á±äèˆ€ððÉ•ÍÁ½¹Í”ì((€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑÉ…Ù„UÁ±½…½µÁ±•Ñ•„ˆ¤¤ì)ô()Ù½¥¡½µ•™½É´èé½¹MÑÉ…Ù…É…¹Ñ• ¤ì((€€€ÍÑÉ…Ù…ÕÑ¡]•‰Y¥Í¥‰±”€ô™…±Í”ì(€€€ÍÑÉ…Ù…]•‰Y¥Í¥‰±•¡…¹•¡ÍÑÉ…Ù…ÕÑ¡]•‰Y¥Í¥‰±”¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°ÍÑÉ…Ù„´ùÑ½­•¸ ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸°ÍÑÉ…Ù„´ùÉ•™É•Í¡Q½­•¸ ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}±…ÍÑÉ•™É•Í °E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰ÍÑÉ…Ù„…ÕÑ¡•¹Ñ¥…Ñ•ÍÕ•ÍÍ™Õ±±äˆ¤ì(€€€ÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸ ¤ì(€€€Í•Ñ•¹•É…±A½ÁÕÁY¥Í¥‰±”¡ÑÉÕ”¤ì)ô()Ù½¥¡½µ•™½É´èé½¹MÑÉ…Ù…ÕÑ¡½É¥é•]¥Ñ¡	É½ÝÍ•È¡½¹ÍÐEUÉ°€™ÕÉ°¤ì((€€€€¼¼Õ¤´ùÑ•áÑ	É½ÝÍ•È´ù…ÁÁ•¹¡ÑÈ ‰=Á•¸Ý¥Ñ ‰É½ÝÍ•Èèˆ¤€¬ÕÉ°¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€‰½½°ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È€ô(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È¤(€€€€€€€€€€€€¹Ñ½	½½° ¤ì(¥˜‘•™¥¹•¡E}=M}]%8¤ñð€¡‘•™¥¹•¡E}=M}5¤€˜˜€…‘•™¥¹•¡E}=M}%=L¤¤(€€€ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È€ôÑÉÕ”ì(•¹‘¥˜(€€€ÍÑÉ…Ù…ÕÑ¡UÉ°€ôÕÉ°¹Ñ½MÑÉ¥¹œ ¤ì(€€€•µ¥ÐÍÑÉ…Ù…ÕÑ¡UÉ±¡…¹•¡ÍÑÉ…Ù…ÕÑ¡UÉ°¤ì((€€€¥˜€¡ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È¤(€€€€€€€E•Í­Ñ½ÁM•ÉÙ¥•Ìèé½Á•¹UÉ°¡ÕÉ°¤ì(€€€•±Í”ì(€€€€€€€ÍÑÉ…Ù…ÕÑ¡]•‰Y¥Í¥‰±”€ôÑÉÕ”ì(€€€€€€€ÍÑÉ…Ù…]•‰Y¥Í¥‰±•¡…¹•¡ÍÑÉ…Ù…ÕÑ¡]•‰Y¥Í¥‰±”¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÉ•Á±å…Ñ…I••¥Ù•¡½¹ÍÐE	åÑ•ÉÉ…ä€™Ø¤ì((€€€€¼¼Q¡”=ÕÑ ‰½‘ä½¹Ñ…¥¹Ì…•ÍÌ…¹É•™É•Í Ñ½­•¹Ìì…Ù½¥±½¥¹œ¥Ð¸(€€€¥˜€¡Ø¹½¹Ñ…¥¹Ì ‰}Ñ½­•¸ˆ¤¤(€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰MÑÉ…Ù„É•Á±äÉ••¥Ù•èˆ¤€ððØ¹Í¥é” ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰‰åÑ•Ìˆ¤ì(€€€•±Í”(€€€€€€€Å•‰Õœ ¤€ððØì((€€€E	åÑ•ÉÉ…ä‘…Ñ„ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œÌ¡Ø¤ì(€€€E)Í½¹½Õµ•¹Ð©Í½¹I•ÍÁ½¹Í”€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡Ì¹Ñ½UÑ˜à ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°©Í½¹I•ÍÁ½¹Í•mEMÑÉ¥¹1¥Ñ•É…° ‰…•ÍÍ}Ñ½­•¸ˆ¥t¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸°©Í½¹I•ÍÁ½¹Í•mEMÑÉ¥¹1¥Ñ•É…° ‰É•™É•Í¡}Ñ½­•¸ˆ¥t¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}•áÁ¥É•Ì°©Í½¹I•ÍÁ½¹Í•mEMÑÉ¥¹1¥Ñ•É…° ‰•áÁ¥É•Í}…Ðˆ¥t¤ì((€€€Å•‰Õœ ¤€ðð€‰MÑÉ…Ù„Ñ½­•¹ÌÉ••¥Ù•ÍÕ•ÍÍ™Õ±±ä°•áÁ¥É•Ì…Ðèˆ€ðð©Í½¹I•ÍÁ½¹Í•mEMÑÉ¥¹1¥Ñ•É…° ‰•áÁ¥É•Í}…Ðˆ¥tì((€€€EMÑÉ¥¹œÕÉ±ÍÑÈ€ôEMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½ÝÝÜ¹ÍÑÉ…Ù„¹½´½½…ÕÑ ½Ñ½­•¸üˆ¤ì(€€€EUÉ±EÕ•ÉäÁ…É…µÌì(€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}¥ˆ¤°EMÑÉ¥¹1¥Ñ•É…°¡MQIY}1%9Q}%}L¤¤ì(¥™‘•˜MQIY}MIQ}-d(‘•™¥¹”}MQH¡à¤€à(‘•™¥¹”MQI%9%d¡à¤}MQH¡à¤(€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´ ‰±¥•¹Ñ}Í•É•Ðˆ°MQI%9%d¡MQIY}MIQ}-d¤¤ì(•¹‘¥˜((€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰½‘”ˆ¤°ÍÑÉ…Ù…}½‘”¤ì(€€€‘…Ñ„¹…ÁÁ•¹¡Á…É…µÌ¹ÅÕ•Éä¡EUÉ°èéÕ±±å¹½‘•¤¹Ñ½UÑ˜à ¤¤ì((€€€€¼¼ÑÉ…‘”µ¥¸Ñ¡”Ñ•µÁ½É…Éä…•ÍÌ½‘”É•ÑÉ¥•Ù•‰äÑ¡”…±°µ	…¬UI0™½ÈÑ¡”™¥¹…±”Ñ½­•¸(€€€EUÉ°ÕÉ°€ôEUÉ°¡ÕÉ±ÍÑÈ¤ì((€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ€ôE9•ÑÝ½É­I•ÅÕ•ÍÐ¡ÕÉ°¤ì(€€€É•ÅÕ•ÍÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹ÑQåÁ•!•…‘•È°EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½àµÝÝÜµ™½É´µÕÉ±•¹½‘•ˆ¤¤ì((€€€€¼¼¹½Ü•ÐÑ¡”™¥¹…°Ñ½­•¸€´‰ÕÐ¥¹½É”•ÉÉ½ÉÌ(€€€¥˜€¡µ…¹…•È¤ì((€€€€€€€‘•±•Ñ”µ…¹…•Èì(€€€€€€€µ…¹…•È€ô€Àì(€€€ô(€€€µ…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€€¼¼½¹¹•Ð¡µ…¹…•È°M%90¡ÍÍ±ÉÉ½ÉÌ¡E9•ÑÝ½É­I•Á±ä¨°½¹ÍÐE1¥ÍÐñEMÍ±ÉÉ½Èø€˜€¤¤°Ñ¡¥Ì°(€€€€¼¼M1=P¡½¹MÍ±ÉÉ½ÉÌ¡E9•ÑÝ½É­I•Á±ä¨°½¹ÍÐE1¥ÍÐñEMÍ±ÉÉ½Èø€˜€¤¤¤ì½¹¹•Ð¡µ…¹…•È°(€€€€¼¼M%90¡™¥¹¥Í¡•¡E9•ÑÝ½É­I•Á±ä¨¤¤°Ñ¡¥Ì°M1=P¡¹•ÑÝ½É­I•ÅÕ•ÍÑ¥¹¥Í¡•¡E9•ÑÝ½É­I•Á±ä¨¤¤¤ì(€€€µ…¹…•È´ùÁ½ÍÐ¡É•ÅÕ•ÍÐ°‘…Ñ„¤ì)ô()Ù½¥¡½µ•™½É´èé½¹MÍ±ÉÉ½ÉÌ¡E9•ÑÝ½É­I•Á±ä€©É•Á±ä°½¹ÍÐE1¥ÍÐñEMÍ±ÉÉ½Èø€™•ÉÉ½È¤ì((€€€É•Á±ä´ù¥¹½É•MÍ±ÉÉ½ÉÌ ¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰¡½µ•™½É´èé½¹MÍ±ÉÉ½ÉÌˆ¤€ðð•ÉÉ½Èì)ô()Ù½¥¡½µ•™½É´èé¹•ÑÝ½É­I•ÅÕ•ÍÑ¥¹¥Í¡•¡E9•ÑÝ½É­I•Á±ä€©É•Á±ä¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì((€€€€¼¼Ý”…¸¡…¹‘±”MM0¡…¹‘Í¡…­”•ÉÉ½ÉÌ°¥˜Ý”½Ð¡•É”Ñ¡•¸Í½µ”­¥¹½˜ÁÉ½Ñ½½°Ý…Ì…É••(€€€¥˜€¡É•Á±ä´ù•ÉÉ½È ¤€ôôE9•ÑÝ½É­I•Á±äèé9½ÉÉ½ÈñðÉ•Á±ä´ù•ÉÉ½È ¤€ôôE9•ÑÝ½É­I•Á±äèéMÍ±!…¹‘Í¡…­•…¥±•‘ÉÉ½È¤ì((€€€€€€€E	åÑ•ÉÉ…äÁ…å±½…€ôÉ•Á±ä´ùÉ•…‘±° ¤ì€¼¼)M=8(€€€€€€€EMÑÉ¥¹œÉ•™É•Í¡}Ñ½­•¸ì(€€€€€€€EMÑÉ¥¹œ…•ÍÍ}Ñ½­•¸ì((€€€€€€€€¼¼Á…ÉÍ”Ñ¡”É•ÍÁ½¹Í”…¹•áÑÉ…ÐÑ¡”Ñ½­•¹Ì°ÁÉ•ÑÑäµÕ Ñ¡”Í…µ”™½È…±°Í•ÉÙ¥•Ì(€€€€€€€€¼¼…±Ñ¡½Õ Á½±…È¡½½Í”Ñ¼…±Í¼Á…ÍÌ„ÕÍ•È¥°Ý¡¥ ¥Ì¹••‘•™½È™ÕÑÕÉ”…±±Ì(€€€€€€€E)Í½¹A…ÉÍ•ÉÉ½ÈÁ…ÉÍ•ÉÉ½Èì(€€€€€€€E)Í½¹½Õµ•¹Ð‘½Õµ•¹Ð€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡Á…å±½…°€™Á…ÉÍ•ÉÉ½È¤ì(€€€€€€€¥˜€¡Á…ÉÍ•ÉÉ½È¹•ÉÉ½È€ôôE)Í½¹A…ÉÍ•ÉÉ½Èèé9½ÉÉ½È¤ì(€€€€€€€€€€€É•™É•Í¡}Ñ½­•¸€ô‘½Õµ•¹ÑmEMÑÉ¥¹1¥Ñ•É…° ‰É•™É•Í¡}Ñ½­•¸ˆ¥t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€…•ÍÍ}Ñ½­•¸€ô‘½Õµ•¹ÑmEMÑÉ¥¹1¥Ñ•É…° ‰…•ÍÍ}Ñ½­•¸ˆ¥t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€ô((€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°…•ÍÍ}Ñ½­•¸¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸°É•™É•Í¡}Ñ½­•¸¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}±…ÍÑÉ•™É•Í °E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¤ì((€€€€€€€Å•‰Õœ ¤€ðð€‰MÑÉ…Ù„Ñ½­•¹ÌÉ•™É•Í¡•ÍÕ•ÍÍ™Õ±±äˆì((€€€ô•±Í”ì((€€€€€€€€¼¼•¹•É…°•ÉÉ½È•ÑÑ¥¹œÉ•ÍÁ½¹Í”(€€€€€€€EMÑÉ¥¹œ•ÉÉ½È€ô(€€€€€€€€€€€EMÑÉ¥¹œ¡ÑÈ ‰ÉÉ½ÈÉ•ÑÉ¥•Ù¥¹œ…•ÍÌÑ½­•¸°€”Ä€ ”È¤ˆ¤¤¹…Éœ¡É•Á±ä´ù•ÉÉ½ÉMÑÉ¥¹œ ¤¤¹…Éœ¡É•Á±ä´ù•ÉÉ½È ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð•ÉÉ½È€ððÉ•Á±ä´ùÕÉ° ¤€ððÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé…±±‰…­I••¥Ù•¡½¹ÍÐEY…É¥…¹Ñ5…À€™Ù…±Õ•Ì¤ì(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰¡½µ•™½É´èé…±±‰…­I••¥Ù•ˆ¤€ððÙ…±Õ•Ìì(€€€¥˜€ …Ù…±Õ•Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé½‘”¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€ÍÑÉ…Ù…}½‘”€ôÙ…±Õ•Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé½‘”¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€€€€€Å•‰Õœ ¤€ððÍÑÉ…Ù…}½‘”ì(€€€ô)ô()E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Ü€©¡½µ•™½É´èéÍÑÉ…Ù…}½¹¹•Ð ¤ì(€€€¥˜€¡µ…¹…•È¤ì((€€€€€€€‘•±•Ñ”µ…¹…•Èì(€€€€€€€µ…¹…•È€ô¹Õ±±ÁÑÈì(€€€ô(€€€¥˜€¡ÍÑÉ…Ù„¤ì((€€€€€€€‘•±•Ñ”ÍÑÉ…Ù„ì(€€€€€€€ÍÑÉ…Ù„€ô¹Õ±±ÁÑÈì(€€€ô(€€€¥˜€¡ÍÑÉ…Ù…I•Á±å!…¹‘±•È¤ì((€€€€€€€‘•±•Ñ”ÍÑÉ…Ù…I•Á±å!…¹‘±•Èì(€€€€€€€ÍÑÉ…Ù…I•Á±å!…¹‘±•È€ô¹Õ±±ÁÑÈì(€€€ô(€€€µ…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€=ÕÑ ÉA…É…µ•Ñ•ÈÁ…É…µ•Ñ•Èì(€€€ÍÑÉ…Ù„€ô¹•ÜE=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Ü¡µ…¹…•È°Ñ¡¥Ì¤ì(€€€ÍÑÉ…Ù„´ùÍ•ÑM½Á”¡EMÑÉ¥¹1¥Ñ•É…° ‰…Ñ¥Ù¥ÑäéÉ•…‘}…±°±…Ñ¥Ù¥ÑäéÝÉ¥Ñ”ˆ¤¤ì(€€€ÍÑÉ…Ù„´ùÍ•Ñ±¥•¹Ñ%‘•¹Ñ¥™¥•È¡EMÑÉ¥¹1¥Ñ•É…°¡MQIY}1%9Q}%}L¤¤ì(€€€ÍÑÉ…Ù„´ùÍ•ÑÕÑ¡½É¥é…Ñ¥½¹UÉ°¡EUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½ÝÝÜ¹ÍÑÉ…Ù„¹½´½½…ÕÑ ½…ÕÑ¡½É¥é”ˆ¤¤¤ì(€€€ÍÑÉ…Ù„´ùÍ•Ñ•ÍÍQ½­•¹UÉ°¡EUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½ÝÝÜ¹ÍÑÉ…Ù„¹½´½½…ÕÑ ½Ñ½­•¸ˆ¤¤¤ì(¥™‘•˜MQIY}MIQ}-d(‘•™¥¹”}MQH¡à¤€à(‘•™¥¹”MQI%9%d¡à¤}MQH¡à¤(€€€ÍÑÉ…Ù„´ùÍ•Ñ±¥•¹Ñ%‘•¹Ñ¥™¥•ÉM¡…É•‘-•ä¡MQI%9%d¡MQIY}MIQ}-d¤¤ì(•±¥˜‘•™¥¹•¡]%8ÌÈ¤(ÁÉ…µ„µ•ÍÍ…” ‰%9MQIY}MIQ}-d„„„ˆ¤(•±Í”(ÁÉ…µ„µ•ÍÍ…”€‰%9MQIY}MIQ}-d„„„ˆ(•¹‘¥˜(€€€ÍÑÉ…Ù„´ùÍ•Ñ5½‘¥™åA…É…µ•Ñ•ÉÍÕ¹Ñ¥½¸ (€€€€€€€‰Õ¥±‘5½‘¥™åA…É…µ•Ñ•ÉÍÕ¹Ñ¥½¸¡EUÉ°¡E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤°EUÉ°¡E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤¤¤ì(€€€ÍÑÉ…Ù…I•Á±å!…¹‘±•È€ô¹•ÜE=ÕÑ¡!ÑÑÁM•ÉÙ•ÉI•Á±å!…¹‘±•È¡E!½ÍÑ‘‘É•ÍÌ¡EMÑÉ¥¹1¥Ñ•É…° ˆÄÈÜ¸À¸À¸Äˆ¤¤°€àÀäÄ°Ñ¡¥Ì¤ì(€€€½¹¹•Ð¡ÍÑÉ…Ù…I•Á±å!…¹‘±•È°€™E=ÕÑ¡!ÑÑÁM•ÉÙ•ÉI•Á±å!…¹‘±•ÈèéÉ•Á±å…Ñ…I••¥Ù•°Ñ¡¥Ì°€™¡½µ•™½É´èéÉ•Á±å…Ñ…I••¥Ù•¤ì(€€€½¹¹•Ð¡ÍÑÉ…Ù…I•Á±å!…¹‘±•È°€™E=ÕÑ¡!ÑÑÁM•ÉÙ•ÉI•Á±å!…¹‘±•Èèé…±±‰…­I••¥Ù•°Ñ¡¥Ì°€™¡½µ•™½É´èé…±±‰…­I••¥Ù•¤ì((€€€ÍÑÉ…Ù„´ùÍ•ÑI•Á±å!…¹‘±•È¡ÍÑÉ…Ù…I•Á±å!…¹‘±•È¤ì((€€€É•ÑÕÉ¸ÍÑÉ…Ù„ì)ô()Ù½¥¡½µ•™½É´èéÍÑÉ…Ù…}½¹¹•Ñ}±¥­• ¤ì(€€€E1½¥¹…Ñ•½ÉäèéÍ•Ñ¥±Ñ•ÉIÕ±•Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰ÅÐ¹¹•ÑÝ½É­…ÕÑ ¸¨õÑÉÕ”ˆ¤¤ì((€€€ÍÑÉ…Ù…}½¹¹•Ð ¤ì(€€€½¹¹•Ð¡ÍÑÉ…Ù„°€™E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Üèé…ÕÑ¡½É¥é•]¥Ñ¡	É½ÝÍ•È°Ñ¡¥Ì°€™¡½µ•™½É´èé½¹MÑÉ…Ù…ÕÑ¡½É¥é•]¥Ñ¡	É½ÝÍ•È¤ì(€€€½¹¹•Ð¡ÍÑÉ…Ù„°€™E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½ÜèéÉ…¹Ñ•°Ñ¡¥Ì°€™¡½µ•™½É´èé½¹MÑÉ…Ù…É…¹Ñ•¤ì((€€€ÍÑÉ…Ù„´ùÉ…¹Ð ¤ì(€€€€¼¼Å•‰Õœ ¤€ðð(€€€€¼¼E‰ÍÑÉ…Ñ=ÕÑ ÈèéÁ½ÍÐ ‰¡ÑÑÁÌè¼½ÝÝÜ¹ÍÑÉ…Ù„¹½´½½…ÕÑ ½…ÕÑ¡½É¥é”ý±¥•¹Ñ}¥ôÜäÜØ™Í½Á”õ…Ñ¥Ù¥ÑäéÉ•…‘}…±°±…Ñ¥Ù¥ÑäéÝÉ¥Ñ”™É•‘¥É•Ñ}ÕÉ¤õ¡ÑÑÀè¼¼ÄÈÜ¸À¸À¸Ä™É•ÍÁ½¹Í•}ÑåÁ”õ½‘”™…ÁÁÉ½Ù…±}ÁÉ½µÁÐõ™½É”ˆ¤ì)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}½¹¹•Ñ}±½¥¸ ¤ì(€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ð±½¥¸É•ÅÕ•ÍÑ•ˆì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œ•µ…¥°€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}•µ…¥°°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}•µ…¥°¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€EMÑÉ¥¹œÁ…ÍÍÝ½É€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}Á…ÍÍÝ½É°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}Á…ÍÍÝ½É¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€¥˜€¡•µ…¥°¹¥ÍµÁÑä ¤ñðÁ…ÍÍÝ½É¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸É•‘•¹Ñ¥…±Ì¹½Ð½¹™¥ÕÉ•¸A±•…Í”Í•Ð•µ…¥°…¹Á…ÍÍÝ½É¥¸Í•ÑÑ¥¹Ì¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼%¹¥Ñ¥…±¥é”…Éµ¥¹½¹¹•Ð¥˜¹½Ð…±É•…‘ä‘½¹”(€€€¥˜€ ……Éµ¥¹½¹¹•Ð¤ì(€€€€€€€…Éµ¥¹½¹¹•Ð€ô¹•Ü…Éµ¥¹½¹¹•Ð¡Ñ¡¥Ì¤ì((€€€€€€€€¼¼½¹¹•ÐÍ¥¹…±Ì(€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•Ðèé…ÕÑ¡•¹Ñ¥…Ñ•°Ñ¡¥Ì°mÑ¡¥Ít ¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•ÐèÕÑ¡•¹Ñ¥…Ñ¥½¸ÍÕ•ÍÍ™Õ°„ˆ¤¤ì(€€€€€€€€€€€…Éµ¥¹½¹¹•Ð´ù¡•­ÑÁUÁ‘…Ñ•Ì ¤ì(€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•Ðèé…ÕÑ¡•¹Ñ¥…Ñ¥½¹…¥±•°Ñ¡¥Ì°mÑ¡¥Ít¡½¹ÍÐEMÑÉ¥¹œ€™•ÉÉ½È¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•Ð1½¥¸…¥±•è€”Äˆ¤¹…Éœ¡•ÉÉ½È¤¤ì(€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•ÐèéÕÁ±½…‘MÕ••‘•°Ñ¡¥Ì°mÑ¡¥Ít ¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•ÐèUÁ±½…ÍÕ•ÍÍ™Õ°„ˆ¤¤ì(€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•ÐèéÕÁ±½…‘…¥±•°Ñ¡¥Ì°mÑ¡¥Ít¡½¹ÍÐEMÑÉ¥¹œ€™•ÉÉ½È¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•ÐUÁ±½……¥±•è€”Äˆ¤¹…Éœ¡•ÉÉ½È¤¤ì(€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•Ðèéµ™…I•ÅÕ¥É•°Ñ¡¥Ì°mÑ¡¥Ít ¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ðè5½‘”É•ÅÕ¥É•€´Í¡½Ý¥¹œ‘¥…±½œˆì(€€€€€€€€€€€Í•Ñ…Éµ¥¹5™…I•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì(€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•ÐèéÝ½É­½ÕÑ½Ý¹±½…‘•°Ñ¡¥Ì°(€€€€€€€€€€€€€€€mÑ¡¥Ít¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•¹…µ”°½¹ÍÐEMÑÉ¥¹œ€™Ý½É­½ÕÑ9…µ”¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸Ý½É­½ÕÐÍ…Ù•è€”Äˆ¤¹…Éœ¡Ý½É­½ÕÑ9…µ”¤¤ì(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œÝ½É­½ÕÑ…Ñ”ì(€€€€€€€€€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œ‰…Í•9…µ”€ôE¥±•%¹™¼¡™¥±•¹…µ”¤¹½µÁ±•Ñ•	…Í•9…µ” ¤ì(€€€€€€€€€€€€€€€€€€€½¹ÍÐ¥¹ÐÍ•Á…É…Ñ½ÉA½Ì€ô‰…Í•9…µ”¹¥¹‘•á=˜¡EMÑÉ¥¹1¥Ñ•É…° ˆ€´€ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡Í•Á…É…Ñ½ÉA½Ì€ø€À¤ì(€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œ…¹‘¥‘…Ñ•…Ñ”€ô‰…Í•9…µ”¹±•™Ð¡Í•Á…É…Ñ½ÉA½Ì¤¹ÑÉ¥µµ• ¤ì(€€€€€€€€€€€€€€€€€€€€€€€ÍÑ…Ñ¥Œ½¹ÍÐEI•Õ±…ÉáÁÉ•ÍÍ¥½¸¥Í½…Ñ•A…ÑÑ•É¸¡EMÑÉ¥¹1¥Ñ•É…° ‰yqq‘ìÑôµqq‘ìÉôµqq‘ìÉôˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥˜€¡¥Í½…Ñ•A…ÑÑ•É¸¹µ…Ñ ¡…¹‘¥‘…Ñ•…Ñ”¤¹¡…Í5…Ñ  ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€€€€€Ý½É­½ÕÑ…Ñ”€ô…¹‘¥‘…Ñ•…Ñ”ì(€€€€€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±•Ì¹…ÁÁ•¹¡™¥±•¹…µ”¤ì(€€€€€€€€€€€€€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ•Ì¹…ÁÁ•¹¡Ý½É­½ÕÑ9…µ”¤ì(€€€€€€€€€€€€€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ•Ì¹…ÁÁ•¹¡Ý½É­½ÕÑ…Ñ”¤ì(€€€€€€€€€€€€€€€€€€€Í¡½Ý9•áÑ…Éµ¥¹]½É­½ÕÑAÉ½µÁÐ ¤ì(€€€€€€€€€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•ÐèéÝ½É­½ÕÑ½Ý¹±½…‘…¥±•°Ñ¡¥Ì°(€€€€€€€€€€€€€€€mÑ¡¥Ít¡½¹ÍÐEMÑÉ¥¹œ€™•ÉÉ½È¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸è]½É­½ÕÐ‘½Ý¹±½…™…¥±•èˆ€ðð•ÉÉ½Èì(€€€€€€€€€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡…Éµ¥¹½¹¹•Ð°€™…Éµ¥¹½¹¹•Ðèé™ÑÁY…±Õ•ÍÙ…¥±…‰±”°Ñ¡¥Ì°(€€€€€€€€€€€€€€€mÑ¡¥Ít¡¥¹Ðå±¥¹ÑÀ°½¹ÍÐEMÑÉ¥¹œ€™å±¥¹É•…Ñ•Q¥µ”°(€€€€€€€€€€€€€€€€€€€€€€¥¹ÐÉÕ¹¹¥¹ÑÀ°½¹ÍÐEMÑÉ¥¹œ€™ÉÕ¹¹¥¹É•…Ñ•Q¥µ”¤ì(€€€€€€€€€€€€€€€€€€€¡…¹‘±•…Éµ¥¹ÑÁY…±Õ•Ì¡å±¥¹ÑÀ°å±¥¹É•…Ñ•Q¥µ”°ÉÕ¹¹¥¹ÑÀ°ÉÕ¹¹¥¹É•…Ñ•Q¥µ”¤ì(€€€€€€€€€€€€€€€ô¤ì(€€€ô((€€€€¼¼±Ý…åÌÑÉäÑ¼É•™É•Í Ñ½­•¸½¸ÍÑ…ÉÑÕÀ™½Èµ…á¥µÕ´Ñ½­•¸™É•Í¡¹•ÍÌ(€€€€¼¼ÑÉåI•™É•Í¡Q½­•¸ ¤¡…¹‘±•Ì…±°…Í•ÌèÙ…±¥Ñ½­•¹Ì°•áÁ¥É•…•ÍÍ}Ñ½­•¸°•ÑŒ¸(€€€¥˜€¡…Éµ¥¹½¹¹•Ð´ùÑÉåI•™É•Í¡Q½­•¸ ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•ÐèQ½­•¸É•™É•Í ÍÕ•ÍÍ™Õ°°…ÕÑ¡•¹Ñ¥…Ñ•ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•ÐèÕÑ¡•¹Ñ¥…Ñ•„ˆ¤¤ì(€€€€€€€•µ¥Ð…Éµ¥¹½¹¹•Ð´ù…ÕÑ¡•¹Ñ¥…Ñ• ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼%˜…±É•…‘ä…ÕÑ¡•¹Ñ¥…Ñ•€¡É•™É•Í Ý…ÌÍ­¥ÁÁ•½È¹½Ð¹••‘•¤(€€€¥˜€¡…Éµ¥¹½¹¹•Ð´ù¥ÍÕÑ¡•¹Ñ¥…Ñ• ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ðè±É•…‘ä…ÕÑ¡•¹Ñ¥…Ñ•ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•ÐèÕÑ¡•¹Ñ¥…Ñ•„ˆ¤¤ì(€€€€€€€•µ¥Ð…Éµ¥¹½¹¹•Ð´ù…ÕÑ¡•¹Ñ¥…Ñ• ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼Õ±°±½¥¸É•ÅÕ¥É•€¡¹¼Ù…±¥Ñ½­•¹Ì…Ù…¥±…‰±”¤(€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ðè9¼Ù…±¥Ñ½­•¹Ì°Á•É™½Éµ¥¹œ™Õ±°±½¥¸ˆì(€€€‰½½°ÍÕ•ÍÌ€ô…Éµ¥¹½¹¹•Ð´ù±½¥¸¡•µ…¥°°Á…ÍÍÝ½É¤ì(€€€¥˜€ …ÍÕ•ÍÌ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸±½¥¸™…¥±•èˆ€ðð…Éµ¥¹½¹¹•Ð´ù±…ÍÑÉÉ½È ¤ì(€€€€€€€€¼¼=¹±äÍ¡½Ü•ÉÉ½ÈÑ½…ÍÐ¥˜¥ÐÌ¹½Ð5É•ÅÕ¥É•€¡5¡…Ì¥ÑÌ½Ý¸‘¥…±½œ¤(€€€€€€€¥˜€ ……Éµ¥¹½¹¹•Ð´ù±…ÍÑÉÉ½È ¤¹½¹Ñ…¥¹Ì ‰5ˆ°EÐèé…Í•%¹Í•¹Í¥Ñ¥Ù”¤¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•Ðè1½¥¸™…¥±•€´€”Äˆ¤¹…Éœ¡…Éµ¥¹½¹¹•Ð´ù±…ÍÑÉÉ½È ¤¤¤ì(€€€€€€€ô(€€€ô)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}ÍÕ‰µ¥Ñ}µ™…}½‘”¡½¹ÍÐEMÑÉ¥¹œ€™µ™…½‘”¤ì(€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸5½‘”ÍÕ‰µ¥ÍÍ¥½¸É•ÅÕ•ÍÑ•ˆì((€€€¥˜€ ……Éµ¥¹½¹¹•Ð¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•Ð¹½Ð¥¹¥Ñ¥…±¥é•ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡µ™…½‘”¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰A±•…Í”•¹Ñ•È„Ù…±¥5½‘”ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼±½Í”Ñ¡”5‘¥…±½œ(€€€Í•Ñ…Éµ¥¹5™…I•ÅÕ•ÍÑ•¡™…±Í”¤ì((€€€€¼¼MÕ‰µ¥Ð5½‘”Ñ¼½¹Ñ¥¹Õ”…ÕÑ¡•¹Ñ¥…Ñ¥½¸€¡¹¼¹••Ñ¼É•ÍÑ…ÉÐ±½¥¸™±½Ü¤(€€€€¼¼9½Ñ”èQ¡¥Ì¥Ì…Íå¹Œ€´É•ÍÕ±ÑÌÝ¥±°‰”Í¥¹…±•Ù¥„…ÕÑ¡•¹Ñ¥…Ñ• ¤½È…ÕÑ¡•¹Ñ¥…Ñ¥½¹…¥±• ¤(€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÕ‰µ¥ÑÑ¥¹œ5½‘”¸¸¸ˆ¤¤ì(€€€…Éµ¥¹½¹¹•Ð´ùÍÕ‰µ¥Ñ5™…½‘”¡µ™…½‘”¤ì)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}½¹¹•Ñ}±½½ÕÐ ¤ì(€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ð±½½ÕÐÉ•ÅÕ•ÍÑ•ˆì((€€€¥˜€¡…Éµ¥¹½¹¹•Ð¤ì(€€€€€€€…Éµ¥¹½¹¹•Ð´ù±½½ÕÐ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ðè1½•½ÕÐ…¹Ñ½­•¹Ì±•…É•ˆì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÍ¡½Ý9•áÑ…Éµ¥¹]½É­½ÕÑAÉ½µÁÐ ¤ì(€€€¥˜€¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•ñðµ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±•Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±”€ôµ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±•Ì¹Ñ…­•¥ÉÍÐ ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”€ôµ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ•Ì¹¥ÍµÁÑä ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€üEMÑÉ¥¹1¥Ñ•É…° ‰]½É­½ÕÐˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èµ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ•Ì¹Ñ…­•¥ÉÍÐ ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ”€ôµ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ•Ì¹¥ÍµÁÑä ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€üEMÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èµ}Á•¹‘¥¹…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ•Ì¹Ñ…­•¥ÉÍÐ ¤ì((€€€•µ¥Ð…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ•¡…¹•¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”¤ì(€€€•µ¥Ð…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ•¡…¹•¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ”¤ì(€€€Í•Ñ…Éµ¥¹]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}ÍÑ…ÉÑ}‘½Ý¹±½…‘•‘}Ý½É­½ÕÐ ¤ì(€€€½¹ÍÐEMÑÉ¥¹œÝ½É­½ÕÑ¥±”€ôµ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±”ì(€€€½¹ÍÐEMÑÉ¥¹œÝ½É­½ÕÑ9…µ”€ôµ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±”¹±•…È ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”¹±•…È ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ”¹±•…È ¤ì(€€€•µ¥Ð…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ•¡…¹•¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”¤ì(€€€•µ¥Ð…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ•¡…¹•¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ”¤ì(€€€Í•Ñ…Éµ¥¹]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì(€€€Í¡½Ý9•áÑ…Éµ¥¹]½É­½ÕÑAÉ½µÁÐ ¤ì((€€€¥˜€¡Ý½É­½ÕÑ¥±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰9¼…Éµ¥¸Ý½É­½ÕÐ™¥±”…Ù…¥±…‰±”ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€ …ÍÑ…ÉÑQÉ…¥¹¥¹AÉ½É…µÉ½µ¥±”¡Ý½É­½ÕÑ¥±”¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…¥±•Ñ¼±½……Éµ¥¸Ý½É­½ÕÐè€”Äˆ¤¹…Éœ¡Ý½É­½ÕÑ9…µ”¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€ÑÉ…¥¹ÁÉ½É…µ}…ÕÑ½ÍÑ…ÉÑ}É•ÅÕ•ÍÑ• ¤ì(€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑ…ÉÑ¥¹œ…Éµ¥¸Ý½É­½ÕÐè€”Äˆ¤¹…Éœ¡Ý½É­½ÕÑ9…µ”¤¤ì)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}‘¥Íµ¥ÍÍ}‘½Ý¹±½…‘•‘}Ý½É­½ÕÑ}ÁÉ½µÁÐ ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ¥±”¹±•…È ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”¹±•…È ¤ì(€€€µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ”¹±•…È ¤ì(€€€•µ¥Ð…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ•¡…¹•¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ9…µ”¤ì(€€€•µ¥Ð…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ•¡…¹•¡µ}…Éµ¥¹]½É­½ÕÑAÉ½µÁÑ…Ñ”¤ì(€€€Í•Ñ…Éµ¥¹]½É­½ÕÑAÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì(€€€Í¡½Ý9•áÑ…Éµ¥¹]½É­½ÕÑAÉ½µÁÐ ¤ì)ô()Ù½¥¡½µ•™½É´èé¡…¹‘±•…Éµ¥¹ÑÁY…±Õ•Ì¡¥¹Ðå±¥¹ÑÀ°½¹ÍÐEMÑÉ¥¹œ€™å±¥¹É•…Ñ•Q¥µ”°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¥¹ÐÉÕ¹¹¥¹ÑÀ°½¹ÍÐEMÑÉ¥¹œ€™ÉÕ¹¹¥¹É•…Ñ•Q¥µ”¤ì(€€€¥˜€¡µ}…Éµ¥¹ÑÁAÉ½µÁÑI•ÅÕ•ÍÑ•¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹1¥ÍÐÕÁ‘…Ñ•Ìì((€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÀ€ô€Àì(€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÀ€ô€Àì(€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÁÉ•…Ñ•Q¥µ”¹±•…È ¤ì(€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÁÉ•…Ñ•Q¥µ”¹±•…È ¤ì((€€€½¹ÍÐ¥¹ÐÕÉÉ•¹Ñå±¥¹ÑÀ€ô(€€€€€€€ÅI½Õ¹¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÀ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™ÑÀ¤¹Ñ½½Õ‰±” ¤¤ì(€€€½¹ÍÐEMÑÉ¥¹œÍ••¹å±¥¹É•…Ñ•Q¥µ”€ô(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}±…ÍÑ}Í••¹}å±¥¹}™ÑÁ}É•…Ñ•}Ñ¥µ”°(€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}±…ÍÑ}Í••¹}å±¥¹}™ÑÁ}É•…Ñ•}Ñ¥µ”¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€¡å±¥¹ÑÀ€ø€À€˜˜å±¥¹ÑÀ€„ôÕÉÉ•¹Ñå±¥¹ÑÀ€˜˜(€€€€€€€€…å±¥¹É•…Ñ•Q¥µ”¹¥ÍµÁÑä ¤€˜˜å±¥¹É•…Ñ•Q¥µ”€„ôÍ••¹å±¥¹É•…Ñ•Q¥µ”¤ì(€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÀ€ôå±¥¹ÑÀì(€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÁÉ•…Ñ•Q¥µ”€ôå±¥¹É•…Ñ•Q¥µ”ì(€€€€€€€ÕÁ‘…Ñ•Ì€ððE=‰©•ÐèéÑÈ ‰å±¥¹œQ@è€”Ä€´ø€”È\ˆ¤¹…Éœ¡ÕÉÉ•¹Ñå±¥¹ÑÀ¤¹…Éœ¡å±¥¹ÑÀ¤ì(€€€ô((€€€½¹ÍÐ¥¹ÐÕÉÉ•¹ÑIÕ¹¹¥¹ÑÀ€ô(€€€€€€€ÅI½Õ¹¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÁ}ÉÕ¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™ÑÁ}ÉÕ¸¤¹Ñ½½Õ‰±” ¤¤ì(€€€½¹ÍÐEMÑÉ¥¹œÍ••¹IÕ¹¹¥¹É•…Ñ•Q¥µ”€ô(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}±…ÍÑ}Í••¹}ÉÕ¹¹¥¹}™ÑÁ}É•…Ñ•}Ñ¥µ”°(€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}±…ÍÑ}Í••¹}ÉÕ¹¹¥¹}™ÑÁ}É•…Ñ•}Ñ¥µ”¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€¡ÉÕ¹¹¥¹ÑÀ€ø€À€˜˜ÉÕ¹¹¥¹ÑÀ€„ôÕÉÉ•¹ÑIÕ¹¹¥¹ÑÀ€˜˜(€€€€€€€€…ÉÕ¹¹¥¹É•…Ñ•Q¥µ”¹¥ÍµÁÑä ¤€˜˜ÉÕ¹¹¥¹É•…Ñ•Q¥µ”€„ôÍ••¹IÕ¹¹¥¹É•…Ñ•Q¥µ”¤ì(€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÀ€ôÉÕ¹¹¥¹ÑÀì(€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÁÉ•…Ñ•Q¥µ”€ôÉÕ¹¹¥¹É•…Ñ•Q¥µ”ì(€€€€€€€ÕÁ‘…Ñ•Ì€ððE=‰©•ÐèéÑÈ ‰IÕ¹¹¥¹œQ@è€”Ä€´ø€”È\ˆ¤¹…Éœ¡ÕÉÉ•¹ÑIÕ¹¹¥¹ÑÀ¤¹…Éœ¡ÉÕ¹¹¥¹ÑÀ¤ì(€€€ô((€€€¥˜€¡ÕÁ‘…Ñ•Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€µ}…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…”€ô(€€€€€€€E=‰©•ÐèéÑÈ ‰…Éµ¥¸½¹¹•Ð¡…Ì¹•Ý•ÈQ@Ù…±Õ•Ìéq¹q¸”Åq¹q¹¼å½ÔÝ…¹ÐÑ¼ÕÁ‘…Ñ”EhÍ•ÑÑ¥¹Ìüˆ¤(€€€€€€€€€€€€¹…Éœ¡ÕÁ‘…Ñ•Ì¹©½¥¸¡EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤¤¤ì(€€€•µ¥Ð…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…•¡…¹•¡µ}…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…”¤ì(€€€Í•Ñ…Éµ¥¹ÑÁAÉ½µÁÑI•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì)ô()Ù½¥¡½µ•™½É´èéµ…É­A•¹‘¥¹…Éµ¥¹ÑÁM••¸ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€ …µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÁÉ•…Ñ•Q¥µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}±…ÍÑ}Í••¹}å±¥¹}™ÑÁ}É•…Ñ•}Ñ¥µ”°(€€€€€€€€€€€€€€€€€€€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÁÉ•…Ñ•Q¥µ”¤ì(€€€ô(€€€¥˜€ …µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÁÉ•…Ñ•Q¥µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}±…ÍÑ}Í••¹}ÉÕ¹¹¥¹}™ÑÁ}É•…Ñ•}Ñ¥µ”°(€€€€€€€€€€€€€€€€€€€€€€€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÁÉ•…Ñ•Q¥µ”¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}…•ÁÑ}™ÑÁ}ÕÁ‘…Ñ” ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹1¥ÍÐÕÁ‘…Ñ•ì((€€€¥˜€¡µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÀ€ø€À¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÀ°µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÀ¤ì(€€€€€€€ÕÁ‘…Ñ•€ððE=‰©•ÐèéÑÈ ‰å±¥¹œQ@ˆ¤ì(€€€ô(€€€¥˜€¡µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÀ€ø€À¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÁ}ÉÕ¸°µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÀ¤ì(€€€€€€€ÕÁ‘…Ñ•€ððE=‰©•ÐèéÑÈ ‰ÉÕ¹¹¥¹œQ@ˆ¤ì(€€€ô((€€€µ…É­A•¹‘¥¹…Éµ¥¹ÑÁM••¸ ¤ì(€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÀ€ô€Àì(€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÀ€ô€Àì(€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÁÉ•…Ñ•Q¥µ”¹±•…È ¤ì(€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÁÉ•…Ñ•Q¥µ”¹±•…È ¤ì(€€€µ}…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…”¹±•…È ¤ì(€€€•µ¥Ð…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…•¡…¹•¡µ}…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…”¤ì(€€€Í•Ñ…Éµ¥¹ÑÁAÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì((€€€¥˜€ …ÕÁ‘…Ñ•¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰UÁ‘…Ñ•…Éµ¥¸€”Äˆ¤¹…Éœ¡ÕÁ‘…Ñ•¹©½¥¸¡E=‰©•ÐèéÑÈ ˆ…¹€ˆ¤¤¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}‘¥Íµ¥ÍÍ}™ÑÁ}ÕÁ‘…Ñ” ¤ì(€€€µ…É­A•¹‘¥¹…Éµ¥¹ÑÁM••¸ ¤ì(€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÀ€ô€Àì(€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÀ€ô€Àì(€€€µ}Á•¹‘¥¹…Éµ¥¹å±¥¹ÑÁÉ•…Ñ•Q¥µ”¹±•…È ¤ì(€€€µ}Á•¹‘¥¹…Éµ¥¹IÕ¹¹¥¹ÑÁÉ•…Ñ•Q¥µ”¹±•…È ¤ì(€€€µ}…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…”¹±•…È ¤ì(€€€•µ¥Ð…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…•¡…¹•¡µ}…Éµ¥¹ÑÁAÉ½µÁÑ5•ÍÍ…”¤ì(€€€Í•Ñ…Éµ¥¹ÑÁAÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èé•¡•±½¹}ÍÝ¥Ñ¡}Ñ½}±…ÍÍ¥}‰É¥‘” ¤ì(€€€Í•Ñ¡•±½¹	É¥‘•MÝ¥Ñ¡AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì((€€€¥˜€ …‰±Õ•Ñ½½Ñ¡5…¹…•Èñð€…‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰9¼…Ñ¥Ù”¡•±½¸‘•Ù¥”™½Õ¹ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡…ÕÑ¼€©•¡•±½¹	¥­”€ô‘å¹…µ¥}…ÍÐñ•¡•±½¹½¹¹•ÑÍÁ½ÉÐ€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤¤ì(€€€€€€€•¡•±½¹	¥­”´ùÍÝ¥Ñ¡Q½±…ÍÍ¥Y¥ÉÑÕ…±	¥­•	É¥‘” ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡…ÕÑ¼€©Ñ•ÍÑ	¥­”€ô‘å¹…µ¥}…ÍÐñ™…­•‰¥­”€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤¤ì(€€€€€€€Ñ•ÍÑ	¥­”´ùÍÝ¥Ñ¡Q½±…ÍÍ¥Y¥ÉÑÕ…±	¥­•	É¥‘” ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰Q¡”½¹¹•Ñ•‘•Ù¥”¥Ì¹•¥Ñ¡•È…¸¡•±½¸½¹¹•ÐMÁ½ÉÐ¹½È„™…­•‰¥­”ˆ¤¤ì)ô()Ù½¥¡½µ•™½É´èé•¡•±½¹}‘¥Íµ¥ÍÍ}‰É¥‘•}ÍÝ¥Ñ¡}ÁÉ½µÁÐ ¤ì(€€€Í•Ñ¡•±½¹	É¥‘•MÝ¥Ñ¡AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èé•¡•±½¹}•¹…‰±•}Ù¥ÉÑÕ…±}‰É¥‘” ¤ì(€€€Í•Ñ¡•±½¹¹…‰±•AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì((€€€¥˜€ …‰±Õ•Ñ½½Ñ¡5…¹…•Èñð€…‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰9¼…Ñ¥Ù”¡•±½¸‘•Ù¥”™½Õ¹ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡…ÕÑ¼€©•¡•±½¹	¥­”€ô‘å¹…µ¥}…ÍÐñ•¡•±½¹½¹¹•ÑÍÁ½ÉÐ€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤¤ì(€€€€€€€•¡•±½¹	¥­”´ù•¹…‰±•Y¥ÉÑÕ…±¡•±½¹	É¥‘” ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰Q¡”½¹¹•Ñ•‘•Ù¥”¥Ì¹½Ð…¸¡•±½¸½¹¹•ÐMÁ½ÉÐˆ¤¤ì)ô()Ù½¥¡½µ•™½É´èé•¡•±½¹}‘¥Íµ¥ÍÍ}•¹…‰±•}ÁÉ½µÁÐ ¤ì(€€€Í•Ñ¡•±½¹¹…‰±•AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì)ô()Ù½¥¡½µ•™½É´èé‰…­É½Õ¹‘9•ÑÝ½É­1½ÍÐ ¤ì(¥™‘•˜E}=M}9I=%(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ØÈ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ØÈ¤¹Ñ½	½½° ¤ñð(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ÁÉ½µÁÑ}‘¥Í…‰±•°(€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ÁÉ½µÁÑ}‘¥Í…‰±•¤(€€€€€€€€€€€€¹Ñ½	½½° ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€Å•‰Õœ ¤€ðð€‰‰…­É½Õ¹‘9•ÑÝ½É­1½ÍÐè¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸ÁÉ½µÁÐ½¸É•ÍÕµ”ˆì(€€€¥˜€¡EÕ¥ÁÁ±¥…Ñ¥½¸èé…ÁÁ±¥…Ñ¥½¹MÑ…Ñ” ¤€ôôEÐèéÁÁ±¥…Ñ¥½¹Ñ¥Ù”¤ì(€€€€€€€Í•Ñ¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹AÉ½µÁÑI•ÅÕ•ÍÑ•¡ÑÉÕ”¤ì(€€€ô•±Í”ì(€€€€€€€µ}…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹AÉ½µÁÑA•¹‘¥¹œ€ôÑÉÕ”ì(€€€ô(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ÁÉ½µÁÑ}•¹…‰±” ¤ì(€€€Í•Ñ¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì(¥™‘•˜E}=M}9I=%(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ØÈ°ÑÉÕ”¤ì(€€€…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}…ÁÁ±ä¡ÑÉÕ”¤ì(€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸•¹…‰±•ˆ¤¤ì(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}…ÁÁ±ä¡‰½½°•¹…‰±•¤ì(¥™‘•˜E}=M}9I=%(€€€¥˜€¡•¹…‰±•¤ì(€€€€€€€€¼¼Í…µ”…±°‰±Õ•Ñ½½Ñ ¹ÁÀµ…­•Ì…ÐÍÑ…ÉÑÕÀèEh¥Ì¥¸Ñ¡”™½É•É½Õ¹¹½Ü°Í¼Ñ¡”Í•ÉÙ¥”…¸(€€€€€€€€¼¼ÍÑ…ÉÐÉ¥¡Ð…Ý…ä…¹Ñ¡”ÉÕ¹¹¥¹œÝ½É­½ÕÐ‘½•Í¸Ð¹••„É•ÍÑ…ÉÐ(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÑ¥Ñ±”Í¡½Ý¸Ý¡¥±”EhÝ½É­Ì¥¸Ñ¡”‰…­É½Õ¹¸(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…9½Ñ¥™¥…Ñ¥½¸€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡ÑÈ ‰Eh¥ÌÉÕ¹¹¥¹œˆ¤¤ì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø (€€€€€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½9½Ñ¥™¥…Ñ¥½¹±¥•¹Ðˆ°€‰¹½Ñ¥™äˆ°€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1©…Ù„½±…¹œ½MÑÉ¥¹œì¥Xˆ°(€€€€€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°©…Ù…9½Ñ¥™¥…Ñ¥½¸¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€ô•±Í”ì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø ‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½9½Ñ¥™¥…Ñ¥½¹±¥•¹Ðˆ°€‰¡¥‘”ˆ°€ˆ ¥Xˆ¤ì(€€€ô(•±Í”(€€€E}U9UM¡•¹…‰±•¤ì(•¹‘¥˜)ô((¼¼¹‘É½¥€ÄØ…¹¹•Ý•ÈèÑ¡”Ñ•áÐ½˜Ñ¡”1¥Ù”UÁ‘…Ñ”¡¥À™½È„µ•ÑÉ¥Œ½˜‰±Õ•Ñ½½Ñ¡‘•Ù¥”èéµ•ÑÉ¥Ì ¤€´Ñ¡”¹Õµ‰•È(¼¼…¹„Í¡½ÉÐÕ¹¥Ð°½¹±äÑ¡”¹Õµ‰•ÈÝ¡•¸‰½Ñ ‘¼¹½Ð™¥Ð¥¸Ñ¡”€Ü¡…É…Ñ•ÉÌÍÕ•ÍÑ•™½ÈÑ¡”¡¥ÀÑ•áÐ¸Q¡”Ñ¥µ”(¼¼µ•ÑÉ¥Ì…Ì€‰µ´éÍÌˆ½È€‰ éµ´éÍÌˆì¹¼Ù…±Õ”€¡¹¼¡•…ÉÐÉ…Ñ”Í•¹Í½È°ÍÁ••€À¤€´Ñ¡”Ý½É­½ÕÐÑ¥µ”¸9•Ù•È•µÁÑäèÝ¥Ñ¡½ÕÐ„(¼¼Ñ•áÐ=M@Í¡½ÝÌÑ¡”ÍÑ½ÁÝ…Ñ °‰ÕÐ=áå•¹=L€¡1¥Ù”±•ÉÑÌ¤Í¡½ÝÌÑ¡”¹½Ñ¥™¥…Ñ¥½¸Ñ¥Ñ±”°ÕÐ)EMÑÉ¥¹œ¡½µ•™½É´èé…¹‘É½¥‘1¥Ù•UÁ‘…Ñ•¡¥ÁQ•áÐ¡‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ù¥”°½¹ÍÐEMÑÉ¥¹œ€™µ•ÑÉ¥Œ°‰½½°µ¥±•Ì¤ì(€€€½¹ÍÐ¥¹Ð¡¥Á1•¹Ñ €ô€Üì(€€€½¹ÍÐ‘½Õ‰±”Õ¹¥Ñ½¹Ù•ÉÍ¥½¸€ôµ¥±•Ì€ü€À¸ØÈÄÌÜÄ€è€Ä¸Àì(€€€…ÕÑ¼Ñ¥µ•Q•áÐ€ômt¡½¹ÍÐEQ¥µ”€™Ñ¥µ”¤ì(€€€€€€€É•ÑÕÉ¸Ñ¥µ”¹Ñ½MÑÉ¥¹œ¡Ñ¥µ”¹¡½ÕÈ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ‰µ´éÍÌˆ¤¤ì(€€€ôì(€€€EMÑÉ¥¹œ¹Õµ‰•Èì(€€€EMÑÉ¥¹œÝ¥Ñ¡U¹¥Ðì(€€€¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰±…ÁÍ•ˆ¤¤ì(€€€€€€€¹Õµ‰•È€ôÑ¥µ•Q•áÐ¡‘•Ù¥”´ù•±…ÁÍ•‘Q¥µ” ¤¤ì(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰5½Ù¥¹œQ¥µ”ˆ¤¤ì(€€€€€€€¹Õµ‰•È€ôÑ¥µ•Q•áÐ¡‘•Ù¥”´ùµ½Ù¥¹Q¥µ” ¤¤ì(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰1…À±…ÁÍ•ˆ¤¤ì(€€€€€€€¹Õµ‰•È€ôÑ¥µ•Q•áÐ¡‘•Ù¥”´ù±…Á±…ÁÍ•‘Q¥µ” ¤¤ì(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰…Ñ”Q¥µ”ˆ¤¤ì(€€€€€€€¹Õµ‰•È€ôEQ¥µ”èéÕÉÉ•¹ÑQ¥µ” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰! éµ´ˆ¤¤ì(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰!•…ÉÐI…Ñ”ˆ¤¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”¡•…ÉÐ€ô‘•Ù¥”´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤ì(€€€€€€€¥˜€¡¡•…ÉÐ€ø€À¤ì(€€€€€€€€€€€¹Õµ‰•È€ôEMÑÉ¥¹œèé¹Õµ‰•È¡¡•…ÉÐ°€˜œ°€À¤ì(€€€€€€€€€€€Ý¥Ñ¡U¹¥Ð€ôÑÈ ˆ”Ä‰Á´ˆ¤¹…Éœ¡¹Õµ‰•È¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰]…ÑÐˆ¤ñðµ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰Y]…ÑÐˆ¤¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”Ý…ÑÑÌ€ô(€€€€€€€€€€€µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰]…ÑÐˆ¤€ü‘•Ù¥”´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹Ù…±Õ” ¤€è‘•Ù¥”´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹…Ù•É…” ¤ì(€€€€€€€¥˜€¡Ý…ÑÑÌ€ø€À¤ì(€€€€€€€€€€€¹Õµ‰•È€ôEMÑÉ¥¹œèé¹Õµ‰•È¡Ý…ÑÑÌ°€˜œ°€À¤ì(€€€€€€€€€€€Ý¥Ñ¡U¹¥Ð€ôÑÈ ˆ”Ä\ˆ¤¹…Éœ¡¹Õµ‰•È¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰MÁ••ˆ¤¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”ÍÁ••€ô‘•Ù¥”´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨Õ¹¥Ñ½¹Ù•ÉÍ¥½¸ì(€€€€€€€¥˜€¡ÍÁ••€ø€À¤ì(€€€€€€€€€€€¹Õµ‰•È€ôEMÑÉ¥¹œèé¹Õµ‰•È¡ÍÁ••°€˜œ°€Ä¤ì(€€€€€€€€€€€Ý¥Ñ¡U¹¥Ð€ôµ¥±•Ì€üÑÈ ˆ”ÄµÁ ˆ¤¹…Éœ¡¹Õµ‰•È¤€èÑÈ ˆ”Ä­´½ ˆ¤¹…Éœ¡¹Õµ‰•È¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰=‘½µ•Ñ•Èˆ¤¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”‘¥ÍÑ…¹”€ô‘•Ù¥”´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ½¹Ù•ÉÍ¥½¸ì(€€€€€€€¥˜€¡‘¥ÍÑ…¹”€ø€À¤ì(€€€€€€€€€€€¹Õµ‰•È€ôEMÑÉ¥¹œèé¹Õµ‰•È¡‘¥ÍÑ…¹”°€˜œ°€È¤ì(€€€€€€€€€€€Ý¥Ñ¡U¹¥Ð€ôµ¥±•Ì€üÑÈ ˆ”Äµ¤ˆ¤¹…Éœ¡¹Õµ‰•È¤€èÑÈ ˆ”Ä­´ˆ¤¹…Éœ¡¹Õµ‰•È¤ì(€€€€€€€ô(€€€ô•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰A…”ˆ¤¤ì(€€€€€€€¥˜€¡‘•Ù¥”´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€ø€À¤ì(€€€€€€€€€€€½¹ÍÐEQ¥µ”Á…”€ô‘•Ù¥”´ùÕÉÉ•¹ÑA…” ¤ì(€€€€€€€€€€€¹Õµ‰•È€ôÁ…”¹Ñ½MÑÉ¥¹œ¡Á…”¹¡½ÕÈ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤€èEMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤ì(€€€€€€€ô(€€€ô•±Í”ì(€€€€€€€€¼¼Ñ¡”É•ÍÐ…ÌÑ¡•¥ÈÑ¥±•ÌÍ¡½ÜÑ¡•´€¡™¥±±•™½È•… ­¥¹½˜µ…¡¥¹”‰äÕÁ‘…Ñ” ¤°„Í•½¹‰•¡¥¹¤èÑ¡”(€€€€€€€€¼¼µ…¡¥¹”Ì½Ý¸Ù…±Õ”€¡µ•ÑÉ¥Y…±Õ•½ÉM•ÑÑ¥¹œ ¤¥Ì€À™½Èµ½ÍÐ½˜Ñ¡•´½¸„ÑÉ•…‘µ¥±°½È„É½Ý•È¤(€€€€€€€…Ñ…=‰©•Ð€©Ñ¥±”€ô¹Õ±±ÁÑÈì(€€€€€€€¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰%¹±¥¹…Ñ¥½¸ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô¥¹±¥¹…Ñ¥½¸ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰…‘•¹”ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô…‘•¹”ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰±•Ù…Ñ¥½¸ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô•±•Ù…Ñ¥½¸ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰…±½É¥•Ìˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô…±½É¥•Ìì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰I•Í¥ÍÑ…¹”ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÉ•Í¥ÍÑ…¹”ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰]•¥¡Ð1½ÍÌˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÝ•¥¡Ñ1½ÍÌì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰Q@ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô™ÑÀì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰…¸ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô™…¸ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰)½Õ±Ìˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô©½Õ±Ìì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰A•±½Ñ½¸=™™Í•Ðˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÁ•±½Ñ½¹}½™™Í•Ðì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰A•±½Ñ½¸I•Í¥ÍÑ…¹”ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÁ•±½Ñ½¹}É•Í¥ÍÑ…¹”ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰Q…É•ÐI•Í¥ÍÑ…¹”ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÑ…É•Ñ}É•Í¥ÍÑ…¹”ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰Q…É•ÐA•±½Ñ½¸I•Í¥ÍÑ…¹”ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÑ…É•Ñ}Á•±½Ñ½¹}É•Í¥ÍÑ…¹”ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰Q…É•Ð…‘•¹”ˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÑ…É•Ñ}…‘•¹”ì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰Q…É•ÐA½Ý•Èˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÑ…É•Ñ}Á½Ý•Èì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰•…Èˆ¤¤(€€€€€€€€€€€Ñ¥±”€ô•…ÉÌì(€€€€€€€•±Í”¥˜€¡µ•ÑÉ¥Œ€ôôE1…Ñ¥¸ÅMÑÉ¥¹œ ‰]…ÑÐ½-œˆ¤¤(€€€€€€€€€€€Ñ¥±”€ôÝ…ÑÑ-œì(€€€€€€€¥˜€¡Ñ¥±”¤ì(€€€€€€€€€€€€¼¼Ñ¡”Ñ¥±”Ñ•áÐ°¥ÑÌ¹Õµ‰•ÈÑ¡”Á…ÉÐ‰•™½É”Ñ¡”™¥ÉÍÐÍÁ…”€ ˆÄÈÍ•Œ¸ˆ¤ì€À½È¹¼¹Õµ‰•È€´¹¼Ù…±Õ”(€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œÑ•áÐ€ôÑ¥±”´ùÙ…±Õ” ¤¹ÑÉ¥µµ• ¤ì(€€€€€€€€€€€½¹ÍÐ¥¹ÐÍÁ…”€ôÑ•áÐ¹¥¹‘•á=˜¡E1…Ñ¥¸Å¡…È œ€œ¤¤ì(€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œ™¥ÉÍÐ€ôÍÁ…”€ø€À€üÑ•áÐ¹±•™Ð¡ÍÁ…”¤€èÑ•áÐì(€€€€€€€€€€€‰½½°¥Í9Õµ‰•È€ô™…±Í”ì(€€€€€€€€€€€½¹ÍÐ‘½Õ‰±”Ù…±Õ”€ô™¥ÉÍÐ¹Ñ½½Õ‰±” ™¥Í9Õµ‰•È¤ì(€€€€€€€€€€€¥˜€¡¥Í9Õµ‰•È€˜˜Ù…±Õ”€„ô€À¤ì(€€€€€€€€€€€€€€€¹Õµ‰•È€ô™¥ÉÍÐì(€€€€€€€€€€€€€€€Ý¥Ñ¡U¹¥Ð€ôÑ•áÐì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô(€€€¥˜€ …Ý¥Ñ¡U¹¥Ð¹¥ÍµÁÑä ¤€˜˜Ý¥Ñ¡U¹¥Ð¹±•¹Ñ  ¤€ðô¡¥Á1•¹Ñ ¤(€€€€€€€É•ÑÕÉ¸Ý¥Ñ¡U¹¥Ðì(€€€¥˜€¡¹Õµ‰•È¹¥ÍµÁÑä ¤¤(€€€€€€€É•ÑÕÉ¸Ñ¥µ•Q•áÐ¡‘•Ù¥”´ù•±…ÁÍ•‘Q¥µ” ¤¤ì(€€€É•ÑÕÉ¸¹Õµ‰•Èì)ô()Ù½¥¡½µ•™½É´èéÕÁ‘…Ñ•¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¸¡EM•ÑÑ¥¹Ì€™Í•ÑÑ¥¹Ì¤ì(¥™‘•˜E}=M}9I=%(€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ØÈ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ØÈ¤¹Ñ½	½½° ¤¤(€€€€€€€É•ÑÕÉ¸ì(€€€€¼¼Ñ¡”±¥Ù”±¥¹”É•Á±…•Ì€‰Eh¥ÌÉÕ¹¹¥¹œˆ½¹±äÝ¡¥±”„µ…¡¥¹”¥Ì­¹½Ý¸ìÝ¡•¸¥Ð½•Ì…Ý…ä°Ñ¡”Á±…¥¸Ñ¥Ñ±”(€€€€¼¼½µ•Ì‰…¬¥¹ÍÑ•…½˜Ñ¡”±…ÍÐÙ…±Õ•Ì(€€€‰±Õ•Ñ½½Ñ¡‘•Ù¥”€©‘•Ù¥”€ô‰±Õ•Ñ½½Ñ¡5…¹…•È€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤€è¹Õ±±ÁÑÈì(€€€¥˜€ …‘•Ù¥”¤ì(€€€€€€€¥˜€ ……¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ¥Ñ±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ¥Ñ±”¹±•…È ¤ì(€€€€€€€€€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ•áÐ¹±•…È ¤ì(€€€€€€€€€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑ¡¥À¹±•…È ¤ì(€€€€€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÑ¥Ñ±”Í¡½Ý¸Ý¡¥±”EhÝ½É­Ì¥¸Ñ¡”‰…­É½Õ¹¸(€€€€€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…Q¥Ñ±”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡ÑÈ ‰Eh¥ÌÉÕ¹¹¥¹œˆ¤¤ì(€€€€€€€€€€€€¼¼¹¼µ…¡¥¹”°¹¼Ý½É­½ÕÐè¹¼1¥Ù”UÁ‘…Ñ”¡¥À€¡¹Õ±°¤(€€€€€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø (€€€€€€€€€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½9½Ñ¥™¥…Ñ¥½¹±¥•¹Ðˆ°€‰ÕÁ‘…Ñ”ˆ°(€€€€€€€€€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1©…Ù„½±…¹œ½MÑÉ¥¹œí1©…Ù„½±…¹œ½MÑÉ¥¹œí)i1©…Ù„½±…¹œ½MÑÉ¥¹œì¥Xˆ°(€€€€€€€€€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°©…Ù…Q¥Ñ±”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°©…Ù…Q¥Ñ±”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°(€€€€€€€€€€€€€€€ÍÑ…Ñ¥}…ÍÐñ©±½¹œø À¤°ÍÑ…Ñ¥}…ÍÐñ©‰½½±•…¸ø¡™…±Í”¤°ÍÑ…Ñ¥}…ÍÐñ©ÍÑÉ¥¹œø¡¹Õ±±ÁÑÈ¤¤ì(€€€€€€€ô(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€½¹ÍÐE…Ñ•Q¥µ”¹½Ü€ôE…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤ì(€€€½¹ÍÐEQ¥µ”•±…ÁÍ•‘Q¥µ”€ô‘•Ù¥”´ù•±…ÁÍ•‘Q¥µ” ¤ì(€€€½¹ÍÐ¥¹Ð•±…ÁÍ•‘M•½¹‘Ì€ôEQ¥µ” À°€À¤¹Í•ÍQ¼¡•±…ÁÍ•‘Q¥µ”¤ì(€€€¥˜€¡•±…ÁÍ•‘M•½¹‘Ì€„ô…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹±…ÁÍ•‘M••¸¤ì(€€€€€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹±…ÁÍ•‘M••¸€ô•±…ÁÍ•‘M•½¹‘Ìì(€€€€€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹±…ÁÍ•‘¡…¹•€ô¹½Üì(€€€ô((€€€€¼¼…±±••Ù•ÉäÍ•½¹‰äÕÁ‘…Ñ” ¤ìÑ¡”Ù…±Õ•Ì…É”•¹½Õ •Ù•Éä½Ñ¡•ÈÍ•½¹(€€€¥˜€¡…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑA½ÍÐ¹¥ÍY…±¥ ¤€˜˜…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑA½ÍÐ¹µÍ•ÍQ¼¡¹½Ü¤€ð€ÄäÀÀ¤(€€€€€€€É•ÑÕÉ¸ì((€€€€¼¼Ñ¡”Ý½É­½ÕÐÑ¥µ”…¸ÍÑ…¹ÍÑ¥±°Ý¡¥±”Ñ¡”Ý½É­½ÕÐ½•Ì½¸€¡ÍÁ••€ÀÝ¥Ñ¡½ÕÐ½¹Ñ¥¹Õ½ÕÍ}µ½Ù¥¹œ°Ñ¡”(€€€€¼¼µ…¡¥¹”Ý•¹ÐÍ¥±•¹Ð¤èÑ¡”ÍåÍÑ•´ÍÑ½ÁÝ…Ñ Ý½Õ±ÉÕ¸½¸°Í¼Ñ¡•¸Ñ¡”Ñ¥Ñ±”Í¡½ÝÌÑ¡”Ñ¥µ”¥¹ÍÑ•…(€€€½¹ÍÐ‰½½°±½­IÕ¹Ì€ô€…Á…ÕÍ•€˜˜€…ÍÑ½ÁÁ•€˜˜…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹±…ÁÍ•‘¡…¹•¹¥ÍY…±¥ ¤€˜˜(€€€€€€€€€€€€€€€€€€€€€€€€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹±…ÁÍ•‘¡…¹•¹µÍ•ÍQ¼¡¹½Ü¤€ð€ÌÀÀÀì(€€€½¹ÍÐEMÑÉ¥¹œÍ•Á…É…Ñ½È€ôEMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬E¡…È ÁàÀÁÜ¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤ì(€€€EMÑÉ¥¹œ¹…µ”€ô‘•Ù¥”´ù‰±Õ•Ñ½½Ñ¡•Ù¥”¹¹…µ” ¤¹ÑÉ¥µµ• ¤ì(€€€¥˜€¡¹…µ”¹¥ÍµÁÑä ¤¤(€€€€€€€¹…µ”€ôEMÑÉ¥¹1¥Ñ•É…° ‰Ehˆ¤ì(€€€EMÑÉ¥¹œÑ¥Ñ±”€ô¹…µ”€¬Í•Á…É…Ñ½Èì(€€€€¼¼ÍÑ½ÁÁ•™¥ÉÍÐèÁ…ÕÍ•}½¹}ÍÑ…ÉÐÍ•ÑÌ‰½Ñ Á…ÕÍ•…¹ÍÑ½ÁÁ•‰•™½É”Ñ¡”™¥ÉÍÐMÑ…ÉÐ(€€€¥˜€¡ÍÑ½ÁÁ•¤ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÑ¡”Ý½É­½ÕÐ¥ÌÍÑ½ÁÁ•€¡Ñ¥Ñ±”èµ…¡¥¹”¹…µ”°ÍÑ…Ñ”°Ñ¥µ”¤(€€€€€€€Ñ¥Ñ±”€¬ôÑÈ ‰ÍÑ½ÁÁ•ˆ¤ì(€€€ô•±Í”¥˜€¡Á…ÕÍ•¤ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÑ¡”Ý½É­½ÕÐ¥ÌÁ…ÕÍ•€¡Ñ¥Ñ±”èµ…¡¥¹”¹…µ”°ÍÑ…Ñ”°Ñ¥µ”¤(€€€€€€€Ñ¥Ñ±”€¬ôÑÈ ‰Á…ÕÍ•ˆ¤ì(€€€ô•±Í”ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÑ¡”Ý½É­½ÕÐ¥Ì½¥¹œ½¸€¡Ñ¥Ñ±”èµ…¡¥¹”¹…µ”°ÍÑ…Ñ”ìÑ¡”ÍåÍÑ•´Í¡½ÝÌÑ¡”Ñ¥µ”¤(€€€€€€€Ñ¥Ñ±”€¬ôÑÈ ‰¥¸ÁÉ½É•ÍÌˆ¤ì(€€€ô(€€€¥˜€ …±½­IÕ¹Ì¤(€€€€€€€Ñ¥Ñ±”€¬ôÍ•Á…É…Ñ½È€¬•±…ÁÍ•‘Q¥µ”¹Ñ½MÑÉ¥¹œ¡•±…ÁÍ•‘Q¥µ”¹¡½ÕÈ ¤€ø€À€üEMÑÉ¥¹1¥Ñ•É…° ‰ éµ´éÍÌˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEMÑÉ¥¹1¥Ñ•É…° ‰µ´éÍÌˆ¤¤ì((€€€½¹ÍÐ‰½½°µ¥±•Ì€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèéµ¥±•Í}Õ¹¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}µ¥±•Í}Õ¹¥Ð¤¹Ñ½	½½° ¤ì(€€€½¹ÍÐ‘½Õ‰±”Õ¹¥Ñ½¹Ù•ÉÍ¥½¸€ôµ¥±•Ì€ü€À¸ØÈÄÌÜÄ€è€Ä¸Àì(€€€EMÑÉ¥¹1¥ÍÐÙ…±Õ•Ìì(€€€½¹ÍÐ	1UQ==Q!}QeAÑåÁ”€ô‘•Ù¥”´ù‘•Ù¥•QåÁ” ¤ì(€€€½¹ÍÐ‘½Õ‰±”Ý…ÑÑÌ€ô‘•Ù¥”´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹Ù…±Õ” ¤ì(€€€€¼¼µ…¡¥¹•ÌÑ¡…Ðµ•…ÍÕÉ”Á½Ý•ÈÍ¡½Ü¥Ð…±Í¼…Ð€À€¡Á…ÕÍ•¤ì„ÑÉ•…‘µ¥±°½¹±äÝ¡•¸¥ÐÉ•Á½ÉÑÌÁ½Ý•È(€€€¥˜€¡ÑåÁ”€ôô	%-ñðÑåÁ”€ôôI=]%9ñðÑåÁ”€ôô11%AQ%0ñðÝ…ÑÑÌ€ø€À¤ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÁ½Ý•È°€”Ä¥ÌÑ¡”¹Õµ‰•È(€€€€€€€Ù…±Õ•Ì€ððÑÈ ˆ”Ä\ˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Ý…ÑÑÌ°€˜œ°€À¤¤ì(€€€ô(€€€½¹ÍÐ‘½Õ‰±”¡•…ÉÐ€ô‘•Ù¥”´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹Ù…±Õ” ¤ì(€€€¥˜€¡¡•…ÉÐ€ø€À¤ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸è¡•…ÉÐÉ…Ñ”°€”Ä¥ÌÑ¡”¹Õµ‰•È(€€€€€€€Ù…±Õ•Ì€ððÑÈ ˆ”Ä‰Á´ˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡¡•…ÉÐ°€˜œ°€À¤¤ì(€€€ô(€€€½¹ÍÐ‘½Õ‰±”ÍÁ••€ô‘•Ù¥”´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤€¨Õ¹¥Ñ½¹Ù•ÉÍ¥½¸ì(€€€¥˜€¡ÍÁ••€ø€À¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œÍÁ••‘Q•áÐ€ôEMÑÉ¥¹œèé¹Õµ‰•È¡ÍÁ••°€˜œ°€Ä¤ì(€€€€€€€¥˜€¡µ¥±•Ì¤ì(€€€€€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÍÁ••¥¸µ¥±•ÌÁ•È¡½ÕÈ°€”Ä¥ÌÑ¡”¹Õµ‰•È(€€€€€€€€€€€Ù…±Õ•Ì€ððÑÈ ˆ”ÄµÁ ˆ¤¹…Éœ¡ÍÁ••‘Q•áÐ¤ì(€€€€€€€ô•±Í”ì(€€€€€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸èÍÁ••¥¸­¥±½µ•Ñ•ÉÌÁ•È¡½ÕÈ°€”Ä¥ÌÑ¡”¹Õµ‰•È(€€€€€€€€€€€Ù…±Õ•Ì€ððÑÈ ˆ”Ä­´½ ˆ¤¹…Éœ¡ÍÁ••‘Q•áÐ¤ì(€€€€€€€ô(€€€ô(€€€½¹ÍÐEMÑÉ¥¹œ‘¥ÍÑ…¹•Q•áÐ€ôEMÑÉ¥¹œèé¹Õµ‰•È¡‘•Ù¥”´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ½¹Ù•ÉÍ¥½¸°€˜œ°€È¤ì(€€€¥˜€¡µ¥±•Ì¤ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸è‘¥ÍÑ…¹”¥¸µ¥±•Ì°€”Ä¥ÌÑ¡”¹Õµ‰•È(€€€€€€€Ù…±Õ•Ì€ððÑÈ ˆ”Äµ¤ˆ¤¹…Éœ¡‘¥ÍÑ…¹•Q•áÐ¤ì(€€€ô•±Í”ì(€€€€€€€€¼¼è¹‘É½¥¹½Ñ¥™¥…Ñ¥½¸è‘¥ÍÑ…¹”¥¸­¥±½µ•Ñ•ÉÌ°€”Ä¥ÌÑ¡”¹Õµ‰•È(€€€€€€€Ù…±Õ•Ì€ððÑÈ ˆ”Ä­´ˆ¤¹…Éœ¡‘¥ÍÑ…¹•Q•áÐ¤ì(€€€ô(€€€½¹ÍÐEMÑÉ¥¹œÑ•áÐ€ôÙ…±Õ•Ì¹©½¥¸¡Í•Á…É…Ñ½È¤ì((€€€€¼¼¹‘É½¥€ÄØ…¹¹•Ý•Èè„1¥Ù”UÁ‘…Ñ”¡¥À¥¸Ñ¡”ÍÑ…ÑÕÌ‰…È‘ÕÉ¥¹œ„Ý½É­½ÕÐ°¹½Ð‰•™½É”MÑ…ÉÐ½È…™Ñ•ÈMÑ½À¸(€€€€¼¼%ÑÌÑ•áÐè½¸Á…ÕÍ”Ñ¡”Ý½É°•±Í”Ñ¡”¡½Í•¸µ•ÑÉ¥Œ°½ÈÑ¡”Ý½É­½ÕÐÑ¥µ”Ý¥Ñ¡½ÕÐ„Ù…±Õ”(€€€½¹ÍÐ‰½½°±¥Ù•UÁ‘…Ñ”€ô€…ÍÑ½ÁÁ•ì(€€€EMÑÉ¥¹œ¡¥Àì(€€€¥˜€¡ÍÑ½ÁÁ•ñðEÑ¹‘É½¥èé…¹‘É½¥‘M‘­Y•ÉÍ¥½¸ ¤€ð€ÌØ¤ì(€€€€€€€€¼¼¹¼¡¥ÀÑ•áÐè¹½Ñ¡¥¹œÑ¼½µÁ…É”€´‰•™½É”¹‘É½¥€ÄØÑ¡”¡¥À‘½•Ì¹½Ð•á¥ÍÐ°…¹„¡…¹¥¹œµ•ÑÉ¥Œ€¡Ñ¡”(€€€€€€€€¼¼Ý½É­½ÕÐÑ¥µ”Ý¥Ñ¡½ÕÐ„Ù…±Õ”¤Ý½Õ±É•Á½ÍÐÑ¡”Í…µ”¹½Ñ¥™¥…Ñ¥½¸•Ù•ÉäÕÁ‘…Ñ”(€€€ô•±Í”¥˜€¡Á…ÕÍ•¤ì(€€€€€€€€¼¼è¹‘É½¥€ÄØ1¥Ù”UÁ‘…Ñ”èÑ¡”ÍÑ…ÑÕÌ‰…È¡¥ÀÝ¡¥±”Ñ¡”Ý½É­½ÕÐ¥ÌÁ…ÕÍ•¸Ðµ½ÍÐ€Ü¡…É…Ñ•ÉÌ°•±Í”Ñ¡”(€€€€€€€€¼¼è¡¥ÀÍ¡½ÝÌ½¹±äÑ¡”¥½¸(€€€€€€€¡¥À€ôÑÈ ‰A…ÕÍ•ˆ¤ì(€€€€€€€¥˜€¡¡¥À¹±•¹Ñ  ¤€ø€Ü¤(€€€€€€€€€€€¡¥À¹±•…È ¤ì(€€€ô•±Í”ì(€€€€€€€€¼¼„ÑÉ•…‘µ¥±°¡…Ì¥ÑÌ½Ý¸µ•ÑÉ¥Œè¥ÑÌÝ…ÑÑÌ…É”½¹±ä…¸•ÍÑ¥µ…Ñ”°Í¼Ñ¡”‘¥ÍÑ…¹”‰ä‘•™…Õ±Ð(€€€€€€€½¹ÍÐEMÑÉ¥¹œµ•ÑÉ¥Œ€ô(€€€€€€€€€€€‘•Ù¥”´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10(€€€€€€€€€€€€€€€€üÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}±¥Ù•}ÕÁ‘…Ñ•}¡¥Á}µ•ÑÉ¥}ÑÉ•…‘µ¥±°°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹‘É½¥‘}±¥Ù•}ÕÁ‘…Ñ•}¡¥Á}µ•ÑÉ¥}ÑÉ•…‘µ¥±°¤(€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤(€€€€€€€€€€€€€€€€èÍ•ÑÑ¥¹Ì(€€€€€€€€€€€€€€€€€€€€€€¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}±¥Ù•}ÕÁ‘…Ñ•}¡¥Á}µ•ÑÉ¥Œ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…¹‘É½¥‘}±¥Ù•}ÕÁ‘…Ñ•}¡¥Á}µ•ÑÉ¥Œ¤(€€€€€€€€€€€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€¡¥À€ô…¹‘É½¥‘1¥Ù•UÁ‘…Ñ•¡¥ÁQ•áÐ¡‘•Ù¥”°µ•ÑÉ¥Œ°µ¥±•Ì¤ì(€€€ô((€€€€¼¼Ñ¡”ÍÑ½ÁÝ…Ñ ½Õ¹ÑÌ‰ä¥ÑÍ•±˜°…¹„Á…ÕÍ•±¥¹”‘½•Ì¹½Ð¡…¹”èÁ½ÍÐ½¹±äÝ¡•¸Ñ¡”Ñ•áÐ¡…¹•Ì€¡Ñ¡”Ñ¥Ñ±”(€€€€¼¼Ñ•±±ÌÍÑ½ÁÁ•™É½´Ñ¡”Ý½É­½ÕÐ°Í¼¥Ð½Ù•ÉÌÑ¡”¡¥À½µ¥¹œ…¹½¥¹œ¤(€€€¥˜€¡Ñ¥Ñ±”€ôô…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ¥Ñ±”€˜˜Ñ•áÐ€ôô…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ•áÐ€˜˜(€€€€€€€¡¥À€ôô…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑ¡¥À¤(€€€€€€€É•ÑÕÉ¸ì(€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑA½ÍÐ€ô¹½Üì(€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ¥Ñ±”€ôÑ¥Ñ±”ì(€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑQ•áÐ€ôÑ•áÐì(€€€…¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹1…ÍÑ¡¥À€ô¡¥Àì((€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…Q¥Ñ±”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡Ñ¥Ñ±”¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…Q•áÐ€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡Ñ•áÐ¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…Ù…¡¥À€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡¡¥À¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø (€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½9½Ñ¥™¥…Ñ¥½¹±¥•¹Ðˆ°€‰ÕÁ‘…Ñ”ˆ°(€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1©…Ù„½±…¹œ½MÑÉ¥¹œí1©…Ù„½±…¹œ½MÑÉ¥¹œí)i1©…Ù„½±…¹œ½MÑÉ¥¹œì¥Xˆ°(€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°©…Ù…Q¥Ñ±”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°©…Ù…Q•áÐ¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°(€€€€€€€ÍÑ…Ñ¥}…ÍÐñ©±½¹œø¡EQ¥µ” À°€À¤¹µÍ•ÍQ¼¡•±…ÁÍ•‘Q¥µ”¤¤°ÍÑ…Ñ¥}…ÍÐñ©‰½½±•…¸ø¡±½­IÕ¹Ì¤°(€€€€€€€±¥Ù•UÁ‘…Ñ”€ü©…Ù…¡¥À¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤€èÍÑ…Ñ¥}…ÍÐñ©ÍÑÉ¥¹œø¡¹Õ±±ÁÑÈ¤¤ì(•±Í”(€€€E}U9UM¡Í•ÑÑ¥¹Ì¤ì(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ÁÉ½µÁÑ}‘¥Íµ¥ÍÌ¡‰½½°‘½¹ÑÍ­…¥¸¤ì(€€€Í•Ñ¹‘É½¥‘9½Ñ¥™¥…Ñ¥½¹AÉ½µÁÑI•ÅÕ•ÍÑ•¡™…±Í”¤ì(€€€¥˜€¡‘½¹ÑÍ­…¥¸¤ì(€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé…¹‘É½¥‘}¹½Ñ¥™¥…Ñ¥½¹}ÁÉ½µÁÑ}‘¥Í…‰±•°ÑÉÕ”¤ì(€€€ô)ô()‰½½°¡½µ•™½É´èé¥ÍMÑÉ…Ù…1½•‘%¸ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€É•ÑÕÉ¸€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤ì)ô()‰½½°¡½µ•™½É´èé¥Í…Éµ¥¹UÁ±½…‘½¹™¥ÕÉ• ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€É•ÑÕÉ¸Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}ÕÁ±½…‘}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}ÕÁ±½…‘}•¹…‰±•¤¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}•µ…¥°°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}•µ…¥°¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤€˜˜(€€€€€€€€€€€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}Á…ÍÍÝ½É°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}Á…ÍÍÝ½É¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤ì)ô()‰½½°¡½µ•™½É´èé¥ÍA•±½Ñ½¹1½•‘%¸ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œÕÍ•É%€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ•±½Ñ½¹}ÕÉÉ•¹Ñ}ÕÍ•É}¥°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á•±½Ñ½¹}ÕÉÉ•¹Ñ}ÕÍ•É}¥¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€ …ÕÍ•É%¹¥ÍµÁÑä ¤¤ì(€€€€€€€EMÑÉ¥¹œ­•ä€ôEMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}…•ÍÍÑ½­•¹|ˆ¤€¬ÕÍ•É%ì(€€€€€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡­•ä¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤(€€€€€€€€€€€É•ÑÕÉ¸ÑÉÕ”ì(€€€ô(€€€É•ÑÕÉ¸€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁ•±½Ñ½¹}…•ÍÍÑ½­•¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Á•±½Ñ½¹}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤ì)ô()‰½½°¡½µ•™½É´èé¥Í%¹Ñ•ÉÙ…±Í%U1½•‘%¸ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€É•ÑÕÉ¸€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤ì)ô()‰½½°¡½µ•™½É´èé¥Í%¹Ñ•ÉÙ…±Í%UUÁ±½…‘½¹™¥ÕÉ• ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€É•ÑÕÉ¸Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}•¹…‰±•¤¹Ñ½	½½° ¤€˜˜(€€€€€€€€€€€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤€˜˜(€€€€€€€€€€€…Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤ì)ô()Ù½¥¡½µ•™½É´èéÍ¡…É•]½É­½ÕÑ¥±”¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•A…Ñ ¤ì(€€€Å•‰Õœ ¤€ðð€‰Í¡…É•]½É­½ÕÑ¥±”ˆ€ðð™¥±•A…Ñ ì(€€€½¹ÍÐEMÑÉ¥¹œ™…¥±•€ôÑÈ ‰Q¡”%P™¥±”½˜Ñ¡¥ÌÝ½É­½ÕÐ½Õ±¹½Ð‰”Í¡…É•ˆ¤ì(¥˜‘•™¥¹•¡E}=M}9I=%¤(€€€€¼¼¥ÑM¡…É”¡•­ÌÑ¡”™¥±”…¹Í…åÌ„™…¥±ÕÉ”Ý¥Ñ „Ñ½…ÍÐ½˜¹‘É½¥èÑ¡”Ý½É­½ÕÐÁ…”¥Ì„(€€€€¼¼]•‰Y¥•Ü°Ý¡¥ ½Ù•ÉÌÑ¡”Ñ½…ÍÐ½˜E50Ñ¡•É”(€€€E¹‘É½¥‘)¹¥=‰©•Ð©A…Ñ €ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡™¥±•A…Ñ ¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©Q¥Ñ±”€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡ÑÈ ‰M¡…É”%P™¥±”ˆ¤¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð©…¥±•€ôE¹‘É½¥‘)¹¥=‰©•Ðèé™É½µMÑÉ¥¹œ¡™…¥±•¤ì(€€€E¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñÙ½¥ø (€€€€€€€€‰½Éœ½…¹Õ±•¸½Å‘½µå½ÍéÝ¥™Ð½¥ÑM¡…É”ˆ°€‰Í¡…É”ˆ°(€€€€€€€€ˆ¡1…¹‘É½¥½½¹Ñ•¹Ð½½¹Ñ•áÐí1©…Ù„½±…¹œ½MÑÉ¥¹œí1©…Ù„½±…¹œ½MÑÉ¥¹œí1©…Ù„½±…¹œ½MÑÉ¥¹œì¥Xˆ°(€€€€€€€EÑ¹‘É½¥èé…¹‘É½¥‘½¹Ñ•áÐ ¤¹½‰©•Ð ¤°©A…Ñ ¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°©Q¥Ñ±”¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤°(€€€€€€€©…¥±•¹½‰©•Ðñ©ÍÑÉ¥¹œø ¤¤ì(€€€E¹‘É½¥‘)¹¥¹Ù¥É½¹µ•¹Ð•¹Øì(€€€¥˜€¡•¹Ø´ùá•ÁÑ¥½¹¡•¬ ¤¤ì(€€€€€€€•¹Ø´ùá•ÁÑ¥½¹•ÍÉ¥‰” ¤ì(€€€€€€€•¹Ø´ùá•ÁÑ¥½¹±•…È ¤ì(€€€ô(•±Í”(€€€¥˜€¡™¥±•A…Ñ ¹¥ÍµÁÑä ¤ñð€…E¥±”èé•á¥ÍÑÌ¡™¥±•A…Ñ ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰Í¡…É•]½É­½ÕÑ¥±”è¹¼ÍÕ ™¥±”ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡™…¥±•¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(¥˜‘•™¥¹•¡E}=M}%=L¤(¥™¹‘•˜%=}U9I}EP(€€€±½­ÍÉ••¸èéÍ¡…É•¥±”¡™¥±•A…Ñ ¹Ñ½UÑ˜à ¤¹½¹ÍÑ…Ñ„ ¤¤ì(•¹‘¥˜(•±Í”(€€€€¼¼¹¼Í¡…É”Í¡••Ð½¸„½µÁÕÑ•ÈèÑ¡”™½±‘•È½˜Ñ¡”™¥±”°Ñ¼Í•¹¥Ð™É½´Ñ¡•É”(€€€E•Í­Ñ½ÁM•ÉÙ¥•Ìèé½Á•¹UÉ°¡EUÉ°èé™É½µ1½…±¥±”¡E¥±•%¹™¼¡™¥±•A…Ñ ¤¹…‰Í½±ÕÑ•A…Ñ  ¤¤¤ì(•¹‘¥˜(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èéÕÁ±½…‘!¥ÍÑ½É¥…±]½É­½ÕÑQ½MÑÉ…Ù„¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•A…Ñ ¤ì(€€€E¥±”˜¡™¥±•A…Ñ ¤ì(€€€¥˜€ …˜¹½Á•¸¡E¥±”èé=Á•¹5½‘•±…œèéI•…‘=¹±ä¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰MÑÉ…Ù„èÕ¹…‰±”Ñ¼½Á•¸%P™¥±”ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€ÍÑÉ…Ù…}ÕÁ±½…‘}™¥±”¡˜¹É•…‘±° ¤°™¥±•A…Ñ ¤ì)ô()Ù½¥¡½µ•™½É´èéÕÁ±½…‘!¥ÍÑ½É¥…±]½É­½ÕÑQ½…Éµ¥¸¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•A…Ñ ¤ì(€€€¥˜€¡™¥±•A…Ñ ¹¥ÍµÁÑä ¤ñð€…E¥±”èé•á¥ÍÑÌ¡™¥±•A…Ñ ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸è%P™¥±”¹½Ð™½Õ¹ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€ …¥Í…Éµ¥¹UÁ±½…‘½¹™¥ÕÉ• ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸¥Ì¹½Ð½¹™¥ÕÉ•ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€ ……Éµ¥¹½¹¹•Ðñð€……Éµ¥¹½¹¹•Ð´ù¥ÍÕÑ¡•¹Ñ¥…Ñ• ¤¤ì(€€€€€€€…Éµ¥¹}½¹¹•Ñ}±½¥¸ ¤ì(€€€ô((€€€¥˜€ ……Éµ¥¹½¹¹•Ðñð€……Éµ¥¹½¹¹•Ð´ù¥ÍÕÑ¡•¹Ñ¥…Ñ• ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸è9½Ð…ÕÑ¡•¹Ñ¥…Ñ•¸A±•…Í”±½¥¸™¥ÉÍÐ¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰UÁ±½…‘¥¹œÑ¼…Éµ¥¸½¹¹•Ð¸¸¸ˆ¤¤ì(€€€¥˜€ ……Éµ¥¹½¹¹•Ð´ùÕÁ±½…‘¥Ñ¥±”¡™¥±•A…Ñ ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸èUÁ±½…™…¥±•€´€”Äˆ¤¹…Éœ¡…Éµ¥¹½¹¹•Ð´ù±…ÍÑÉÉ½È ¤¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÕÁ±½…‘!¥ÍÑ½É¥…±]½É­½ÕÑQ½%¹Ñ•ÉÙ…±Í%T¡½¹ÍÐEMÑÉ¥¹œ€™™¥±•A…Ñ ¤ì(€€€E¥±”˜¡™¥±•A…Ñ ¤ì(€€€¥˜€ …˜¹½Á•¸¡E¥±”èé=Á•¹5½‘•±…œèéI•…‘=¹±ä¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÕ¹…‰±”Ñ¼½Á•¸%P™¥±”ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}™¥±”¡˜¹É•…‘±° ¤°™¥±•A…Ñ ¤ì)ô()Ù½¥¡½µ•™½É´èéÍÑÉ…Ù…}±½½ÕÐ ¤ì(€€€Å•‰Õœ ¤€ðð€‰MÑÉ…Ù„±½½ÕÐÉ•ÅÕ•ÍÑ•ˆì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…•ÍÍÑ½­•¸°EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}É•™É•Í¡Ñ½­•¸°EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}±…ÍÑÉ•™É•Í °EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}•áÁ¥É•Ì°EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€¥˜€¡ÍÑÉ…Ù„¤ì(€€€€€€€ÍÑÉ…Ù„´ùÍ•ÑQ½­•¸¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€€€€€ÍÑÉ…Ù„´ùÍ•ÑI•™É•Í¡Q½­•¸¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€ô(€€€¥˜€¡µ…¹…•È¤ì(€€€€€€€µ…¹…•È´ùÍ•Ñ½½­¥•)…È¡¹•ÜE9•ÑÝ½É­½½­¥•)…È¡µ…¹…•È¤¤ì(€€€ô(€€€±•…É]•‰Y¥•Ý…¡” ¤ì(€€€Å•‰Õœ ¤€ðð€‰MÑÉ…Ù„èÑ½­•¹Ì±•…É•ˆì)ô()Ù½¥¡½µ•™½É´èéÁ•±½Ñ½¹}±½½ÕÐ ¤ì(€€€Å•‰Õœ ¤€ðð€‰A•±½Ñ½¸±½½ÕÐÉ•ÅÕ•ÍÑ•ˆì(€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È¤ì(€€€€€€€Á•±½Ñ½¹!…¹‘±•È´ùÁ•±½Ñ½¹}±½½ÕÐ ¤ì(€€€ô(€€€±•…É]•‰Y¥•Ý…¡” ¤ì)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}±½½ÕÐ ¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ô±½½ÕÐÉ•ÅÕ•ÍÑ•ˆì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸°EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥°EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Ô¤ì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•ÑQ½­•¸¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•ÑI•™É•Í¡Q½­•¸¡EMÑÉ¥¹1¥Ñ•É…° ˆˆ¤¤ì(€€€ô(€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤ì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È´ùÍ•Ñ½½­¥•)…È¡¹•ÜE9•ÑÝ½É­½½­¥•)…È¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤¤ì(€€€ô(€€€±•…É]•‰Y¥•Ý…¡” ¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÑ½­•¹Ì±•…É•ˆì)ô()Ù½¥¡½µ•™½É´èé±•…É]•‰Y¥•Ý…¡” ¤ì(¥™‘•˜E}=M}9I=%(€€€EÑ¹‘É½¥èéÉÕ¹=¹¹‘É½¥‘Q¡É•…¡mtì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð½½­¥•5…¹…•È€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥=‰©•Ñ5•Ñ¡½ (€€€€€€€€€€€€‰…¹‘É½¥½Ý•‰­¥Ð½½½­¥•5…¹…•Èˆ°(€€€€€€€€€€€€‰•Ñ%¹ÍÑ…¹”ˆ°(€€€€€€€€€€€€ˆ ¥1…¹‘É½¥½Ý•‰­¥Ð½½½­¥•5…¹…•Èìˆ¤ì(€€€€€€€¥˜€¡½½­¥•5…¹…•È¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€½½­¥•5…¹…•È¹…±±5•Ñ¡½ñÙ½¥ø ‰É•µ½Ù•±±½½­¥•Ìˆ°€ˆ¡1…¹‘É½¥½Ý•‰­¥Ð½Y…±Õ•…±±‰…¬ì¥Xˆ°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€ÍÑ…Ñ¥}…ÍÐñ©½‰©•Ðø¡¹Õ±±ÁÑÈ¤¤ì(€€€€€€€€€€€½½­¥•5…¹…•È¹…±±5•Ñ¡½ñÙ½¥ø ‰™±ÕÍ ˆ°€ˆ ¥Xˆ¤ì(€€€€€€€ô(€€€€€€€E¹‘É½¥‘)¹¥¹Ù¥É½¹µ•¹Ð•¹Øì(€€€€€€€¥˜€¡•¹Ø´ùá•ÁÑ¥½¹¡•¬ ¤¤ì(€€€€€€€€€€€•¹Ø´ùá•ÁÑ¥½¹±•…È ¤ì(€€€€€€€ô(€€€€€€€Å•‰Õœ ¤€ðð€‰¹‘É½¥è]•‰Y¥•Ü½½­¥•Ì±•…É•ˆì(€€€ô¤ì(•¹‘¥˜(¥™‘•˜E}=M}%=L(¥™¹‘•˜%=}U9I}EP(€€€±½­ÍÉ••¸èé±•…É]•‰Y¥•Ý…¡” ¤ì(€€€Å•‰Õœ ¤€ðð€‰¥=Lè]•‰Y¥•Ü…¡”±•…É•ˆì(•¹‘¥˜(•¹‘¥˜)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}ÕÁ±½…‘}™¥±•}ÁÉ•Á…É” ¤ì(€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸ÕÁ±½…™¥±”ÁÉ•Á…É”ˆ€ðð±…ÍÑ¥Ñ¥±•M…Ù•ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€‰½½°ÕÁ±½…‘¹…‰±•€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…Éµ¥¹}ÕÁ±½…‘}•¹…‰±•°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…Éµ¥¹}ÕÁ±½…‘}•¹…‰±•¤¹Ñ½	½½° ¤ì((€€€¥˜€ …ÕÁ±½…‘¹…‰±•¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸ÕÁ±½…¥Ì‘¥Í…‰±•¥¸Í•ÑÑ¥¹Ìˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼¡•¬¥˜…Éµ¥¸½¹¹•Ð¥Ì¥¹¥Ñ¥…±¥é•…¹…ÕÑ¡•¹Ñ¥…Ñ•(€€€¥˜€ ……Éµ¥¹½¹¹•Ð¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ð¹½Ð¥¹¥Ñ¥…±¥é•°…ÑÑ•µÁÑ¥¹œ±½¥¸™¥ÉÍÐ¸¸¸ˆì(€€€€€€€…Éµ¥¹}½¹¹•Ñ}±½¥¸ ¤ì((€€€€€€€€¼¼¥Ù”¥Ð„µ½µ•¹ÐÑ¼…ÕÑ¡•¹Ñ¥…Ñ”(€€€€€€€EÙ•¹Ñ1½½À±½½Àì(€€€€€€€EQ¥µ•ÈèéÍ¥¹±•M¡½Ð ÈÀÀÀ°€™±½½À°€™EÙ•¹Ñ1½½ÀèéÅÕ¥Ð¤ì(€€€€€€€±½½À¹•á•Œ ¤ì(€€€ô•±Í”¥˜€ ……Éµ¥¹½¹¹•Ð´ù¥ÍÕÑ¡•¹Ñ¥…Ñ• ¤¤ì(€€€€€€€€¼¼±É•…‘ä¥¹¥Ñ¥…±¥é•‰ÕÐ¹½Ð…ÕÑ¡•¹Ñ¥…Ñ•€´…ÑÑ•µÁÐ±½¥¸(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸½¹¹•Ð¹½Ð…ÕÑ¡•¹Ñ¥…Ñ•°…ÑÑ•µÁÑ¥¹œ±½¥¸¸¸¸ˆì(€€€€€€€…Éµ¥¹}½¹¹•Ñ}±½¥¸ ¤ì((€€€€€€€€¼¼¥Ù”¥Ð„µ½µ•¹ÐÑ¼…ÕÑ¡•¹Ñ¥…Ñ”(€€€€€€€EÙ•¹Ñ1½½À±½½Àì(€€€€€€€EQ¥µ•ÈèéÍ¥¹±•M¡½Ð ÈÀÀÀ°€™±½½À°€™EÙ•¹Ñ1½½ÀèéÅÕ¥Ð¤ì(€€€€€€€±½½À¹•á•Œ ¤ì(€€€ô((€€€€¼¼¥¹…°¡•¬‰•™½É”ÕÁ±½…(€€€¥˜€ ……Éµ¥¹½¹¹•Ðñð€……Éµ¥¹½¹¹•Ð´ù¥ÍÕÑ¡•¹Ñ¥…Ñ• ¤¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸è9½Ð…ÕÑ¡•¹Ñ¥…Ñ•¸A±•…Í”±½¥¸™¥ÉÍÐ¸ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼UÁ±½…Ñ¼…Éµ¥¸½¹¹•ÐÕÍ¥¹œ¹•ÜÕÁ±½…‘¥Ñ¥±”µ•Ñ¡½(€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸èMÑ…ÉÑ¥¹œÕÁ±½…½˜ˆ€ðð±…ÍÑ¥Ñ¥±•M…Ù•ì(€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰UÁ±½…‘¥¹œÑ¼…Éµ¥¸½¹¹•Ð¸¸¸ˆ¤¤ì((€€€‰½½°ÍÕ•ÍÌ€ô…Éµ¥¹½¹¹•Ð´ùÕÁ±½…‘¥Ñ¥±”¡±…ÍÑ¥Ñ¥±•M…Ù•¤ì(€€€¥˜€¡ÍÕ•ÍÌ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸èUÁ±½…ÍÕ•ÍÍ™Õ°ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸èUÁ±½…ÍÕ•ÍÍ™Õ°„ˆ¤¤ì(€€€ô•±Í”ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸èUÁ±½…™…¥±•èˆ€ðð…Éµ¥¹½¹¹•Ð´ù±…ÍÑÉÉ½È ¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…Éµ¥¸èUÁ±½…™…¥±•€´€”Äˆ¤¹…Éœ¡…Éµ¥¹½¹¹•Ð´ù±…ÍÑÉÉ½È ¤¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé…Éµ¥¹}‘½Ý¹±½…‘}Ñ½‘…åÍ}Ý½É­½ÕÐ ¤ì(€€€¥˜€ ……Éµ¥¹½¹¹•Ð¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…Éµ¥¸è9½Ð¥¹¥Ñ¥…±¥é•°Í­¥ÁÁ¥¹œÝ½É­½ÕÐ‘½Ý¹±½…ˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€EMÑÉ¥¹œÑÉ…¥¹¥¹¥È€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œˆ¤ì(€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰½Ý¹±½…‘¥¹œ…Éµ¥¸‘…¥±äÝ½É­½ÕÐ¸¸¸ˆ¤¤ì(€€€…Éµ¥¹½¹¹•Ð´ù‘½Ý¹±½…‘Q½‘…åÍ]½É­½ÕÐ¡ÑÉ…¥¹¥¹¥È¤ì)ô()‰½½°¡½µ•™½É´èé•¹•É…±A½ÁÕÁY¥Í¥‰±” ¤ìÉ•ÑÕÉ¸µ}•¹•É…±A½ÁÕÁY¥Í¥‰±”ìô()Ù½¥¡½µ•™½É´èéÍ•Ñ•¹•É…±A½ÁÕÁY¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì((€€€µ}•¹•É…±A½ÁÕÁY¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥Ð•¹•É…±A½ÁÕÁY¥Í¥‰±•¡…¹•¡µ}•¹•É…±A½ÁÕÁY¥Í¥‰±”¤ì)ô()‰½½°¡½µ•™½É´èéÁ•±½Ñ½¹A½ÁÕÁY¥Í¥‰±” ¤ìÉ•ÑÕÉ¸µ}Á•±½Ñ½¹A½ÁÕÁY¥Í¥‰±”ìô()Ù½¥¡½µ•™½É´èéÍ•ÑA•±½Ñ½¹A½ÁÕÁY¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì((€€€µ}Á•±½Ñ½¹A½ÁÕÁY¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥ÐÁ•±½Ñ½¹A½ÁÕÁY¥Í¥‰±•¡…¹•¡µ}Á•±½Ñ½¹A½ÁÕÁY¥Í¥‰±”¤ì)ô()‰½½°¡½µ•™½É´èé±¥•¹Í•A½ÁÕÁY¥Í¥‰±” ¤ìÉ•ÑÕÉ¸µ}1¥•¹Í•A½ÁÕÁY¥Í¥‰±”ìô()Ù½¥¡½µ•™½É´èéÍ•Ñ1¥•¹Í•A½ÁÕÁY¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì((€€€µ}1¥•¹Í•A½ÁÕÁY¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥Ð±¥•¹Í•A½ÁÕÁY¥Í¥‰±•¡…¹•¡µ}1¥•¹Í•A½ÁÕÁY¥Í¥‰±”¤ì)ô()‰½½°¡½µ•™½É´èéµ…ÁÍY¥Í¥‰±” ¤ìÉ•ÑÕÉ¸µ}5…ÁÍY¥Í¥‰±”ìô()Ù½¥¡½µ•™½É´èéÍ•Ñ5…ÁÍY¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì((€€€µ}5…ÁÍY¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥Ðµ…ÁÍY¥Í¥‰±•¡…¹•¡µ}5…ÁÍY¥Í¥‰±”¤ì)ô()‰½½°¡½µ•™½É´èéÙ¥‘•½%½¹Y¥Í¥‰±” ¤ìÉ•ÑÕÉ¸µ}Y¥‘•½%½¹Y¥Í¥‰±”ìô()Ù½¥¡½µ•™½É´èéÍ•ÑY¥‘•½%½¹Y¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì((€€€µ}Y¥‘•½%½¹Y¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥ÐÙ¥‘•½%½¹Y¥Í¥‰±•¡…¹•¡µ}Y¥‘•½%½¹Y¥Í¥‰±”¤ì)ô()‰½½°¡½µ•™½É´èé¡…ÉÑ%½¹Y¥Í¥‰±” ¤ìÉ•ÑÕÉ¸µ}¡…ÉÑ%½¹Y¥Í¥‰±”ìô()Ù½¥¡½µ•™½É´èéÍ•Ñ¡…ÉÑ%½¹Y¥Í¥‰±”¡‰½½°Ù…±Õ”¤ì((€€€µ}¡…ÉÑ%½¹Y¥Í¥‰±”€ôÙ…±Õ”ì(€€€•µ¥Ð¡…ÉÑ%½¹Y¥Í¥‰±•¡…¹•¡µ}¡…ÉÑ%½¹Y¥Í¥‰±”¤ì)ô()¥¹Ð¡½µ•™½É´èéÙ¥‘•½A½Í¥Ñ¥½¸ ¤ìÉ•ÑÕÉ¸µ}Y¥‘•½A½Í¥Ñ¥½¸ìô()Ù½¥¡½µ•™½É´èéÍ•ÑY¥‘•½A½Í¥Ñ¥½¸¡¥¹ÐÙ…±Õ”¤ì((€€€µ}Y¥‘•½A½Í¥Ñ¥½¸€ôÙ…±Õ”ì(€€€•µ¥ÐÙ¥‘•½A½Í¥Ñ¥½¹¡…¹•¡µ}Y¥‘•½A½Í¥Ñ¥½¸¤ì)ô()‘½Õ‰±”¡½µ•™½É´èéÙ¥‘•½I…Ñ” ¤ìÉ•ÑÕÉ¸µ}Y¥‘•½I…Ñ”ìô()Ù½¥¡½µ•™½É´èéÍ•ÑY¥‘•½I…Ñ”¡‘½Õ‰±”Ù…±Õ”¤ì((€€€µ}Y¥‘•½I…Ñ”€ôÙ…±Õ”ì(€€€•µ¥ÐÙ¥‘•½I…Ñ•¡…¹•¡µ}Y¥‘•½I…Ñ”¤ì)ô()Ù½¥¡½µ•™½É´èéÍµÑÁÉÉ½È¡MµÑÁ±¥•¹ÐèéMµÑÁÉÉ½È”¤ìÅ•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰M5Q@II=Hˆ¤€ðð”ìô()E	åÑ•ÉÉ…ä¡½µ•™½É´èéÕÉÉ•¹ÑA•±½Ñ½¹%µ…” ¤ì(€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È€˜˜Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}¥µ…•}‘½Ý¹±½…‘•€˜˜(€€€€€€€€…Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}¥µ…•}‘½Ý¹±½…‘•´ù‘½Ý¹±½…‘•‘…Ñ„ ¤¹¥ÍµÁÑä ¤¤(€€€€€€€É•ÑÕÉ¸Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}¥µ…•}‘½Ý¹±½…‘•´ù‘½Ý¹±½…‘•‘…Ñ„ ¤ì(€€€É•ÑÕÉ¸E	åÑ•ÉÉ…ä ¤ì)ô()Ù½¥¡½µ•™½É´èéÍ•¹‘5…¥° ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì((€€€‰½½°µ¥±•Ì€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèéµ¥±•Í}Õ¹¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}µ¥±•Í}Õ¹¥Ð¤¹Ñ½	½½° ¤ì(€€€‰½½°Ý•¥¡Ñ}­}Õ¹¥Ð€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ•¥¡Ñ}­}Õ¹¥Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý•¥¡Ñ}­}Õ¹¥Ð¤¹Ñ½	½½° ¤ì(€€€‘½Õ‰±”Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸€ô€Ä¸Àì(€€€‘½Õ‰±”µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸€ô€Ä¸Àì(€€€EMÑÉ¥¹œµ•Ñ•É}™••Ñ}Õ¹¥Ð€ôÑÈ ‰µ•Ñ•ÉÌˆ¤ì(€€€EMÑÉ¥¹œÝ•¥¡Ñ1½ÍÍU¹¥Ð€ôÑÈ ‰-œˆ¤ì(€€€‘½Õ‰±”]•¥¡Ñ1½ÍÌ€ô€Àì((€€€€¼¼Q=<è…‘„½¹‘¥Ñ¥½¸Ñ¼…Ù½¥Í•¹‘¥¹œµ…¥°Ý¡•¸Ñ¡”ÕÍ•È±½½¬…ÐÑ¡”¡…ÉÐÝ¡¥±”¥ÌÉ¥‘¥¹œ(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÕÍ•É}•µ…¥°°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÕÍ•É}•µ…¥°¤¹Ñ½MÑÉ¥¹œ ¤¹±•¹Ñ  ¤€ôô€Àñð(€€€€€€€€…‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€¥˜€¡µ…¥±M•¹Ð¤ì(€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰Í•¹‘5…¥°…±É•…‘äÉ•ÅÕ•ÍÑ•°¥¹½É¥¹œ‘ÕÁ±¥…Ñ”ˆ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€µ…¥±M•¹Ð€ôÑÉÕ”ì((€€€¥˜€¡µ¥±•Ì¤ì(€€€€€€€Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸€ô€À¸ØÈÄÌÜÄì€¼¼±…¹œ°‘½¸ÐÑ½Õ ¥Ð„(€€€€€€€µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸€ô€Ì¸ÈàÀàÐì(€€€€€€€µ•Ñ•É}™••Ñ}Õ¹¥Ð€ôÑÈ ‰™••Ðˆ¤ì(€€€ô(€€€€¼¼Í…µ”ÉÕ±”…ÌÑ¡”]•¥¡Ð1½ÍÌÑ¥±”è½Õ¹•Ì½¹±äÝ¡•¸Ñ¡”Ý•¥¡Ð¥Ì¹½ÐÍ¡½Ý¸¥¸­œ(€€€¥˜€¡µ¥±•Ì€˜˜€…Ý•¥¡Ñ}­}Õ¹¥Ð¤ì(€€€€€€€Ý•¥¡Ñ1½ÍÍU¹¥Ð€ôÑÈ ‰=èˆ¤ì(€€€ô(€€€]•¥¡Ñ1½ÍÌ€ô€ ¡µ¥±•Ì€˜˜€…Ý•¥¡Ñ}­}Õ¹¥Ð¤€ü‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ•¥¡Ñ1½ÍÌ ¤€¨€ÌÔ¸ÈÜÐ(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€è‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ•¥¡Ñ1½ÍÌ ¤¤ì((€€€€¼¼9½ÜÝ”É•…Ñ”„5¥µ•5•ÍÍ…”½‰©•Ð¸Q¡¥ÌÝ¥±°‰”Ñ¡”•µ…¥°¸((€€€5¥µ•5•ÍÍ…”€©µ•ÍÍ…”€ô¹•Ü5¥µ•5•ÍÍ…”ì((€€€µ•ÍÍ…”´ùÍ•ÑM•¹‘•È¡¹•Üµ…¥±‘‘É•ÍÌ¡EMÑÉ¥¹1¥Ñ•É…° ‰¹¼µÉ•Á±åÅé…ÁÀ¹¥Ðˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰Ehˆ¤¤¤ì(€€€µ•ÍÍ…”´ù…‘‘I•¥Á¥•¹Ð¡¹•Üµ…¥±‘‘É•ÍÌ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÕÍ•É}•µ…¥°°E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤¹Ñ½MÑÉ¥¹œ ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÕÍ•É}•µ…¥°°E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤¹Ñ½MÑÉ¥¹œ ¤¤¤ì(€€€¥˜€ …M•ÍÍ¥½¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€EMÑÉ¥¹œÑ¥Ñ±”€ôM•ÍÍ¥½¸¹½¹ÍÑ¥ÉÍÐ ¤¹Ñ¥µ”¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€¥˜€ …ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Ñ¥Ñ±”€¬ô(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€´€ˆ¤€¬ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”ì(€€€€€€€ô(€€€€€€€µ•ÍÍ…”´ùÍ•ÑMÕ‰©•Ð¡Ñ¥Ñ±”¤ì(€€€ô•±Í”ì(€€€€€€€µ•ÍÍ…”´ùÍ•ÑMÕ‰©•Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰Q•ÍÐˆ¤¤ì(€€€ô((€€€€¼¼9½Ü…‘Í½µ”Ñ•áÐÑ¼Ñ¡”•µ…¥°¸(€€€€¼¼¥ÉÍÐÝ”É•…Ñ”„5¥µ•Q•áÐ½‰©•Ð¸((€€€5¥µ•Q•áÐ€©Ñ•áÐ€ô¹•Ü5¥µ•Q•áÐì((€€€EMÑÉ¥¹œÑ•áÑ5•ÍÍ…”€ôÑÈ ‰É•…ÐÝ½É­½ÕÐ„ˆ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¹q¸ˆ¤ì((€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È¤ì(€€€€€€€¥˜€ …Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}É¥‘•}¥¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€€€€€ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€´€ˆ¤€¬ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”€¬(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ¡ÑÑÁÌè¼½µ•µ‰•ÉÌ¹½¹•Á•±½Ñ½¸¹½´½±…ÍÍ•Ì½å±¥¹œýµ½‘…°õ±…ÍÍ•Ñ…¥±Í5½‘…°™±…ÍÍ%ôˆ¤€¬(€€€€€€€€€€€€€€€Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}É¥‘•}¥ì(€€€€€€€ô(€€€€€€€¥˜€ …Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}ÍÁ½Ñ¥™å}ÑÉ…­Ì¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤€¬ÑÈ ‰MÁ½Ñ¥™äÍ½¹Ìèˆ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€€€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™ÑÉ…¬€èÅÍ½¹ÍÐ¡Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}ÍÁ½Ñ¥™å}ÑÉ…­Ì¤¤ì(€€€€€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôEMÑÉ¥¹1¥Ñ•É…° ˆ´€ˆ¤€¬ÑÉ…¬€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô((€€€Ñ•áÑ5•ÍÍ…”€¬ô€q¸œì(€€€€¼¼]½É­½ÕÐÍÕµµ…Éä™½ÈÑ¡”ÕÍ•È°¥¸Ñ¡”…ÁÀ±…¹Õ…”¸Q¡”Ñ•¡¹¥…°±¥¹•Ì‰•±½Ü€¡EhÙ•ÉÍ¥½¸°‘•Ù¥•Ì°(€€€€¼¼‘•‰Õœ±½œ¤ÍÑ…ä¥¸¹±¥Í èÕÍ•ÉÌ™½ÉÝ…ÉÑ¡¥Ìµ…¥°Ý¡•¸Ñ¡•ä…Í¬™½ÈÍÕÁÁ½ÉÐ¸(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰Ù•É…”MÁ••è€”Äˆ¤(€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹…Ù•É…” ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰5…àMÁ••è€”Äˆ¤(€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹µ…à ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰…±½É¥•Ì‰ÕÉ¹•è€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù…±½É¥•Ì ¤¹Ù…±Õ” ¤°€˜œ°€À¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰¥ÍÑ…¹”è€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù½‘½µ•Ñ•È ¤€¨Õ¹¥Ñ}½¹Ù•ÉÍ¥½¸°€˜œ°€Ä¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰±•Ù…Ñ¥½¸…¥¸€ ”Ä¤è€”Èˆ¤(€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡µ•Ñ•É}™••Ñ}Õ¹¥Ð°(€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±•Ù…Ñ¥½¹…¥¸ ¤¹Ù…±Õ” ¤€¨µ•Ñ•É}™••Ñ}½¹Ù•ÉÍ¥½¸°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€˜œ°€¡µ¥±•Ì€ü€À€è€Ä¤¤¤€¬(€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰Ù•É…”]…ÑÐè€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰5…à]…ÑÐè€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑÍ5•ÑÉ¥Œ ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰Ù•É…”]…ÑÐ½-œè€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹…Ù•É…” ¤°€˜œ°€Ä¤¤€¬€‰q¸ˆì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰5…à]…ÑÐ½-œè€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÝ…ÑÑ-œ ¤¹µ…à ¤°€˜œ°€Ä¤¤€¬€‰q¸ˆì(€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰Ù•É…”!•…ÉÐI…Ñ”è€”Äˆ¤(€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰5…à!•…ÉÐI…Ñ”è€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ!•…ÉÐ ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì((€€€™½È¡¥¹Ð¤ôÀì¤ñ‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùµ…á!•…ÉÑi½¹” ¤ì¤¬¬¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰!•…ÉÐI…Ñ”h”Äè€”Èˆ¤(€€€€€€€€€€€€€€€€¹…Éœ (€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡¤€¬€Ä¤°(€€€€€€€€€€€€€€€€€€€EQ¥µ” À°€À°€À°€À¤¹…‘‘M•Ì¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÍ•½¹‘Í½É!•…ÉÑi½¹”¡¤¤¤¹Ñ½MÑÉ¥¹œ ‰ éµ´éÍÌˆ¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô((€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰Q½Ñ…°=ÕÑÁÕÐè€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù©½Õ±Ì ¤¹µ…à ¤€¼€ÄÀÀÀ¸À°€˜œ°€À¤¤€¬(€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰±…ÁÍ•Q¥µ”è€”Äˆ¤¹…Éœ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù•±…ÁÍ•‘Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰5½Ù¥¹œQ¥µ”è€”Äˆ¤¹…Éœ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùµ½Ù¥¹Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€ÑÈ ‰]•¥¡Ð1½ÍÌ€ ”Ä¤è€”Èˆ¤¹…Éœ¡Ý•¥¡Ñ1½ÍÍU¹¥Ð°EMÑÉ¥¹œèé¹Õµ‰•È¡]•¥¡Ñ1½ÍÌ°€˜œ°€È¤¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€‘½Õ‰±”Ù¼Éµ…à€ôµ•ÑÉ¥Œèé…±Õ±…Ñ•Y<É5…à ™M•ÍÍ¥½¸¤ì(€€€¥˜¡Ù¼Éµ…à¤(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰ÍÑ¥µ…Ñ•Y<É5…àè€”Äˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Ù¼Éµ…à°€˜œ°€À¤¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€¥˜¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	1UQ==Q!}QeAèéQI5%10¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰IÕ¹¹¥¹œMÑÉ•ÍÌM½É”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡ÑÉ•…‘µ¥±°€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÉÕ¹¹¥¹MÑÉ•ÍÍM½É” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô(€€€€¼¼Á½Ý•ÉA•…¬ ¤É•ÑÕÉ¹Ì€´ÄÝ¡•¸Ñ¡”Ý½É­½ÕÐ¥ÌÍ¡½ÉÑ•ÈÑ¡…¸Ñ¡”Ý¥¹‘½ÜèÍÕ ±¥¹•Ì…É”±•™Ð½ÕÐ(€€€‘½Õ‰±”Á•…¬€ôµ•ÑÉ¥ŒèéÁ½Ý•ÉA•…¬ ™M•ÍÍ¥½¸°€Ô¤ì(€€€‘½Õ‰±”Ý•¥¡Ñ-œ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÝ•¥¡Ð°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}Ý•¥¡Ð¤¹Ñ½±½…Ð ¤ì(€€€¥˜€¡Á•…¬€øô€À¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ˆÔM•½¹‘ÌA½Ý•Èè€”Å\€”É\½-œˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬°€˜œ°€À¤°EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬€¼Ý•¥¡Ñ-œ°€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô(€€€Á•…¬€ôµ•ÑÉ¥ŒèéÁ½Ý•ÉA•…¬ ™M•ÍÍ¥½¸°€ØÀ¤ì(€€€¥˜€¡Á•…¬€øô€À¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ˆÄ5¥¹ÕÑ”A½Ý•Èè€”Å\€”É\½-œˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬°€˜œ°€À¤°EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬€¼Ý•¥¡Ñ-œ°€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô(€€€Á•…¬€ôµ•ÑÉ¥ŒèéÁ½Ý•ÉA•…¬ ™M•ÍÍ¥½¸°€Ô€¨€ØÀ¤ì(€€€¥˜€¡Á•…¬€øô€À¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ˆÔ5¥¹ÕÑ•ÌA½Ý•Èè€”Å\€”É\½-œˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬°€˜œ°€À¤°EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬€¼Ý•¥¡Ñ-œ°€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô((€€€€¼¼Q@(€€€‘½Õ‰±”™ÑÁM•ÑÑ¥¹œ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé™ÑÀ°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}™ÑÀ¤¹Ñ½½Õ‰±” ¤ì(€€€Á•…¬€ôµ•ÑÉ¥ŒèéÁ½Ý•ÉA•…¬ ™M•ÍÍ¥½¸°€ÈÀ€¨€ØÀ¤ì(€€€¥˜€¡Á•…¬€øô€À¤ì(€€€€€€€Á•…¬€ô€¡Á•…¬€¨€À¸äÔ¤€¨€À¸äÔì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰ÍÑ¥µ…Ñ•Q@è€”Å\ˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬°€˜œ°€À¤¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤ì(€€€€€€€¥˜€¡Á•…¬€ø™ÑÁM•ÑÑ¥¹œ¤ì(€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ˆ¤€¬ÑÈ ‰Q@%5AI=Y€¬”Å\„ˆ¤¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È¡Á•…¬€´™ÑÁM•ÑÑ¥¹œ°€˜œ°€À¤¤ì(€€€€€€€ô(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô((€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”…‘•¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰5…à…‘•¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”I•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…àI•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”A•±½Ñ½¸I•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…àA•±½Ñ½¸I•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”…‘•¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…à…‘•¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”I•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…àI•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑI•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”A•±½Ñ½¸I•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…àA•±½Ñ½¸I•Í¥ÍÑ…¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÁ•±½Ñ½¹I•Í¥ÍÑ…¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰Ù•É…”A…”è€”Äˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…àA…”è€”Äˆ¤¹…Éœ  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”MÑÉ½­•Ì1•¹Ñ è€”Äˆ¤(€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È  ¡É½Ý•È€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹ÑMÑÉ½­•Í1•¹Ñ  ¤¹…Ù•É…” ¤°€˜œ°€Ä¤¤€¬(€€€€€€€€€€€€‰q¸ˆì(€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10ñð‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô11%AQ%0¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰Ù•É…”A…”è€”Äˆ¤¹…Éœ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ù…Ù•É…•A…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€ÑÈ ‰5…àA…”è€”Äˆ¤¹…Éœ ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùµ…áA…” ¤¹Ñ½MÑÉ¥¹œ¡EMÑÉ¥¹1¥Ñ•É…° ‰´éÍÌˆ¤¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€€¼¼™½ÈÍÑÉå…¹Í¥µ¥±…ÉÌ(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤€ø€À¤ì(€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰Ù•É…”…‘•¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹…Ù•É…” ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôÑÈ ‰5…à…‘•¹”è€”Äˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡EMÑÉ¥¹œèé¹Õµ‰•È ¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤´ùÕÉÉ•¹Ñ…‘•¹” ¤¹µ…à ¤°€˜œ°€À¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¸ˆ¤ì(€€€€€€€ô(€€€ô(€€€Ñ•áÑ5•ÍÍ…”€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰q¹q¹EhÙ•ÉÍ¥½¸è€ˆ¤€¬EÁÁ±¥…Ñ¥½¸èé…ÁÁ±¥…Ñ¥½¹Y•ÉÍ¥½¸ ¤ì(¥™‘•˜E}=M}9I=%(€€€Ñ•áÑ5•ÍÍ…”€¬ô€ˆ€´¹‘É½¥ˆì(•¹‘¥˜(¥™‘•˜E}=M}%=L(€€€Ñ•áÑ5•ÍÍ…”€¬ô€ˆ€´¥=Lˆì(•¹‘¥˜(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È¤ì(€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰q¹•Ù¥”è€ˆ¤€¬‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‰±Õ•Ñ½½Ñ¡•Ù¥”¹¹…µ” ¤ì((€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù¡•…ÉÑI…Ñ••Ù¥” ¤¤ì(€€€€€€€€€€€Ñ•áÑ5•ÍÍ…”€¬ô(€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¹!H•Ù¥”è€ˆ¤€¬‰±Õ•Ñ½½Ñ¡5…¹…•È´ù¡•…ÉÑI…Ñ••Ù¥” ¤´ù‰±Õ•Ñ½½Ñ¡•Ù¥”¹¹…µ” ¤ì(€€€€€€€ô(€€€ô((¥™‘•˜M5QA}MIYH(‘•™¥¹”}MQH¡à¤€à(‘•™¥¹”MQI%9%d¡à¤}MQH¡à¤(€€€Ñ•áÑ5•ÍÍ…”€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰q¹q¹M5Q@Í•ÉÙ•Èè€ˆ¤€¬EMÑÉ¥¹œ¡MQI%9%d¡M5QA}MIYH¤¤ì(•¹‘¥˜((€€€EMÑÉ¥¹1¥ÍÐÑ•µÁ½É…Éå¥±•Í½É5…¥°ì(€€€EMÑÉ¥¹œ½µÁÉ•ÍÍ•‘•‰Õ1½½É5…¥°ì(€€€EMÑÉ¥¹œ‘•‰Õ1½5…¥±9½Ñ”ì(€€€½¹ÍÑ•áÁÈÅ¥¹ÐØÐµ…á•‰Õ1½ÑÑ…¡µ•¹Ñ	åÑ•Ì€ô€ÄÀ€¨€ÄÀÈÐ€¨€ÄÀÈÐì(€€€½¹ÍÐEMÑÉ¥¹1¥ÍÐ±½…¹‘¥‘…Ñ•Ì€ô(€€€€€€€E¥È¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤¤¹•¹ÑÉå1¥ÍÐ¡EMÑÉ¥¹1¥ÍÐ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰‘•‰Õœ´¨¹±½œˆ¤°E¥Èèé¥±•Ì°E¥ÈèéQ¥µ”¤ì(€€€½¹ÍÐEMÑÉ¥¹œ±½™¥±•¹…µ”€ô±½…¹‘¥‘…Ñ•Ì¹¥ÍµÁÑä ¤€üEMÑÉ¥¹œ ¤€è±½…¹‘¥‘…Ñ•Ì¹™¥ÉÍÐ ¤ì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé±½}‘•‰Õœ¤¹Ñ½	½½° ¤€˜˜€…±½™¥±•¹…µ”¹¥ÍµÁÑä ¤€˜˜(€€€€€€€E¥±”èé•á¥ÍÑÌ¡•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬±½™¥±•¹…µ”¤¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œ‘•‰Õ1½¥±•9…µ”€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬±½™¥±•¹…µ”ì(€€€€€€€E¥±”‘•‰Õ1½¥±”¡‘•‰Õ1½¥±•9…µ”¤ì(€€€€€€€¥˜€¡‘•‰Õ1½¥±”¹½Á•¸¡E%=•Ù¥”èéI•…‘=¹±ä¤¤ì(€€€€€€€€€€€‰½½°é¥Á=¬€ô™…±Í”ì(€€€€€€€€€€€½¹ÍÐE	åÑ•ÉÉ…ä½µÁÉ•ÍÍ•‘•‰Õ1½œ€ôé¥Á½µÁÉ•ÍÌ¡‘•‰Õ1½¥±”¹É•…‘±° ¤°€™é¥Á=¬¤ì(€€€€€€€€€€€‘•‰Õ1½¥±”¹±½Í” ¤ì((€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œ½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”€ô(€€€€€€€€€€€€€€€•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EUÕ¥èéÉ•…Ñ•UÕ¥ ¤¹Ñ½MÑÉ¥¹œ¡EUÕ¥èé]¥Ñ¡½ÕÑ	É…•Ì¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤€¬(€€€€€€€€€€€€€€€E¥±•%¹™¼¡‘•‰Õ1½¥±•9…µ”¤¹™¥±•9…µ” ¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¹èˆ¤ì(€€€€€€€€€€€E¥±”½µÁÉ•ÍÍ•‘•‰Õ1½¥±”¡½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”¤ì(€€€€€€€€€€€¥˜€ …é¥Á=¬¤ì(€€€€€€€€€€€€€€€‘•‰Õ1½5…¥±9½Ñ”€ôEMÑÉ¥¹1¥Ñ•É…° ‰q¹•‰Õœ±½œ¹½Ð…ÑÑ…¡•èÕ¹…‰±”Ñ¼é¥À±½œ™¥±”¸ˆ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡½µÁÉ•ÍÍ•‘•‰Õ1½¥±”¹½Á•¸¡E%=•Ù¥”èé]É¥Ñ•=¹±ä¤¤ì(€€€€€€€€€€€€€€€½µÁÉ•ÍÍ•‘•‰Õ1½¥±”¹ÝÉ¥Ñ”¡½µÁÉ•ÍÍ•‘•‰Õ1½œ¤ì(€€€€€€€€€€€€€€€½µÁÉ•ÍÍ•‘•‰Õ1½¥±”¹±½Í” ¤ì((€€€€€€€€€€€€€€€½¹ÍÐÅ¥¹ÐØÐ½µÁÉ•ÍÍ•‘•‰Õ1½M¥é”€ôE¥±•%¹™¼¡½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”¤¹Í¥é” ¤ì(€€€€€€€€€€€€€€€¥˜€¡½µÁÉ•ÍÍ•‘•‰Õ1½M¥é”€ðôµ…á•‰Õ1½ÑÑ…¡µ•¹Ñ	åÑ•Ì¤ì(€€€€€€€€€€€€€€€€€€€½µÁÉ•ÍÍ•‘•‰Õ1½½É5…¥°€ô½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”ì(€€€€€€€€€€€€€€€€€€€Ñ•µÁ½É…Éå¥±•Í½É5…¥°¹…ÁÁ•¹¡½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”¤ì(€€€€€€€€€€€€€€€€€€€‘•‰Õ1½5…¥±9½Ñ”€ô(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¹•‰Õœ±½œ…ÑÑ…¡•è€ˆ¤€¬E¥±•%¹™¼¡½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”¤¹™¥±•9…µ” ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ€ ˆ¤€¬EMÑÉ¥¹œèé¹Õµ‰•È¡½µÁÉ•ÍÍ•‘•‰Õ1½M¥é”€¼€ÄÀÈÐ¸À€¼€ÄÀÈÐ¸À°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ5é¥À½µÁÉ•ÍÍ•¤ˆ¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€E¥±”èéÉ•µ½Ù”¡½µÁÉ•ÍÍ•‘•‰Õ1½¥±•9…µ”¤ì(€€€€€€€€€€€€€€€€€€€‘•‰Õ1½5…¥±9½Ñ”€ô(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰q¹•‰Õœ±½œ¹½Ð…ÑÑ…¡•è½µÁÉ•ÍÍ•™¥±”¥Ì€ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œèé¹Õµ‰•È¡½µÁÉ•ÍÍ•‘•‰Õ1½M¥é”€¼€ÄÀÈÐ¸À€¼€ÄÀÈÐ¸À°€˜œ°€Ä¤€¬(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ˆ5°…‰½Ù”Ñ¡”€ÄÀ¸À5µ…¥°±¥µ¥Ð¸ˆ¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€‘•‰Õ1½5…¥±9½Ñ”€ôEMÑÉ¥¹1¥Ñ•É…° ‰q¹•‰Õœ±½œ¹½Ð…ÑÑ…¡•èÕ¹…‰±”Ñ¼ÝÉ¥Ñ”½µÁÉ•ÍÍ•±½œ™¥±”¸ˆ¤ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€‘•‰Õ1½5…¥±9½Ñ”€ôEMÑÉ¥¹1¥Ñ•É…° ‰q¹•‰Õœ±½œ¹½Ð…ÑÑ…¡•èÕ¹…‰±”Ñ¼É•…±½œ™¥±”¸ˆ¤ì(€€€€€€€ô(€€€ô(€€€Ñ•áÑ5•ÍÍ…”€¬ô‘•‰Õ1½5…¥±9½Ñ”ì((€€€Ñ•áÐ´ùÍ•ÑQ•áÐ¡Ñ•áÑ5•ÍÍ…”¤ì(€€€µ•ÍÍ…”´ù…‘‘A…ÉÐ¡Ñ•áÐ¤ì((€€€E1¥ÍÐñEMÑÉ¥¹œø¡…ÉÑ%µ…•Í¥±•¹…µ•Í½É5…¥°ì(€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™˜€èÅÍ½¹ÍÐ¡¡…ÉÑ%µ…•Í¥±•¹…µ•Ì¤¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œÑ•µÁ¡…ÉÑ%µ…”€ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EUÕ¥èéÉ•…Ñ•UÕ¥ ¤¹Ñ½MÑÉ¥¹œ¡EUÕ¥èé]¥Ñ¡½ÕÑ	É…•Ì¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰}µ…¥°¹©Áœˆ¤ì(€€€€€€€¥˜€¡E¥±”èé½Áä¡˜°Ñ•µÁ¡…ÉÑ%µ…”¤¤ì(€€€€€€€€€€€¡…ÉÑ%µ…•Í¥±•¹…µ•Í½É5…¥°¹…ÁÁ•¹¡Ñ•µÁ¡…ÉÑ%µ…”¤ì(€€€€€€€ô(€€€ô((€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™˜€èÅÍ½¹ÍÐ¡¡…ÉÑ%µ…•Í¥±•¹…µ•Í½É5…¥°¤¤ì((€€€€€€€€¼¼É•…Ñ”„5¥µ•%¹±¥¹•¥±”½‰©•Ð™½È•… ¥µ…”(€€€€€€€5¥µ•%¹±¥¹•¥±”€©¥µ…”€ô¹•Ü5¥µ•%¹±¥¹•¥±” ¡¹•ÜE¥±”¡˜¤¤¤ì((€€€€€€€€¼¼¸Õ¹¥ÅÕ”½¹Ñ•¹Ð¥µÕÍÐ‰”Í•ÑÑ•(€€€€€€€¥µ…”´ùÍ•Ñ½¹Ñ•¹Ñ%¡˜¤ì(€€€€€€€¥µ…”´ùÍ•Ñ½¹Ñ•¹ÑQåÁ”¡EMÑÉ¥¹1¥Ñ•É…° ‰¥µ…”½©Áœˆ¤¤ì(€€€€€€€µ•ÍÍ…”´ù…‘‘A…ÉÐ¡¥µ…”¤ì(€€€ô((€€€¥˜€ …±…ÍÑ¥Ñ¥±•M…Ù•¹¥ÍµÁÑä ¤¤ì((€€€€€€€€¼¼É•…Ñ”„5¥µ•%¹±¥¹•¥±”½‰©•Ð™½È•… ¥µ…”(€€€€€€€5¥µ•%¹±¥¹•¥±”€©™¥Ð€ô¹•Ü5¥µ•%¹±¥¹•¥±” ¡¹•ÜE¥±”¡±…ÍÑ¥Ñ¥±•M…Ù•¤¤¤ì((€€€€€€€€¼¼¸Õ¹¥ÅÕ”½¹Ñ•¹Ð¥µÕÍÐ‰”Í•ÑÑ•(€€€€€€€™¥Ð´ùÍ•Ñ½¹Ñ•¹Ñ%¡±…ÍÑ¥Ñ¥±•M…Ù•¤ì(€€€€€€€™¥Ð´ùÍ•Ñ½¹Ñ•¹ÑQåÁ”¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½½Ñ•ÐµÍÑÉ•…´ˆ¤¤ì(€€€€€€€µ•ÍÍ…”´ù…‘‘A…ÉÐ¡™¥Ð¤ì(€€€ô((€€€¥˜€ …±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•¹¥ÍµÁÑä ¤¤ì((€€€€€€€€¼¼É•…Ñ”„5¥µ•%¹±¥¹•¥±”½‰©•Ð™½È•… ¥µ…”(€€€€€€€5¥µ•%¹±¥¹•¥±”€©áµ°€ô¹•Ü5¥µ•%¹±¥¹•¥±” ¡¹•ÜE¥±”¡±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•¤¤¤ì((€€€€€€€€¼¼¸Õ¹¥ÅÕ”½¹Ñ•¹Ð¥µÕÍÐ‰”Í•ÑÑ•(€€€€€€€áµ°´ùÍ•Ñ½¹Ñ•¹Ñ%¡±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•¤ì(€€€€€€€áµ°´ùÍ•Ñ½¹Ñ•¹ÑQåÁ”¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½½Ñ•ÐµÍÑÉ•…´ˆ¤¤ì(€€€€€€€µ•ÍÍ…”´ù…‘‘A…ÉÐ¡áµ°¤ì(€€€€€€€±…ÍÑQÉ…¥¹AÉ½É…µ¥±•M…Ù•€ô€ˆˆì(€€€ô((€€€EMÑÉ¥¹œ™¥±•¹…µ•)A€ôEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤ì(€€€¥˜€¡Á•±½Ñ½¹!…¹‘±•È€˜˜Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}¥µ…•}‘½Ý¹±½…‘•€˜˜(€€€€€€€€…Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}¥µ…•}‘½Ý¹±½…‘•´ù‘½Ý¹±½…‘•‘…Ñ„ ¤¹¥ÍµÁÑä ¤¤ì((€€€€€€€EMÑÉ¥¹œÁ…Ñ €ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì(€€€€€€€EMÑÉ¥¹œ™¥±•¹…µ”€ôÁ…Ñ €¬(€€€€€€€€€€€€€€€€€€€€€€€€€€E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¹É•Á±…”¡EMÑÉ¥¹1¥Ñ•É…° ˆèˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰}Á•±½Ñ½¹}¥µ…”¹Á¹œˆ¤ì(€€€€€€€™¥±•¹…µ•)A€ô(€€€€€€€€€€€Á…Ñ €¬E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ¤¹É•Á±…”¡EMÑÉ¥¹1¥Ñ•É…° ˆèˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤¤€¬(€€€€€€€€€€€EMÑÉ¥¹1¥Ñ•É…° ‰}Á•±½Ñ½¹}¥µ…”¹©Áœˆ¤ì(€€€€€€€E¥±”™¥±”¡™¥±•¹…µ”¤ì(€€€€€€€™¥±”¹½Á•¸¡E%=•Ù¥”èé]É¥Ñ•=¹±ä¤ì(€€€€€€€™¥±”¹ÝÉ¥Ñ”¡Á•±½Ñ½¹!…¹‘±•È´ùÕÉÉ•¹Ñ}¥µ…•}‘½Ý¹±½…‘•´ù‘½Ý¹±½…‘•‘…Ñ„ ¤¤ì(€€€€€€€™¥±”¹±½Í” ¤ì(€€€€€€€E%µ…”¥µ…”¡™¥±•¹…µ”¤ì(€€€€€€€E%µ…•]É¥Ñ•ÈÝÉ¥Ñ•È¡™¥±•¹…µ”°€‰Á¹œˆ¤ì(€€€€€€€ÝÉ¥Ñ•È¹Í•Ñ¥±•9…µ”¡™¥±•¹…µ•)A¤ì(€€€€€€€ÝÉ¥Ñ•È¹Í•Ñ½Éµ…Ð ‰©Áœˆ¤ì(€€€€€€€ÝÉ¥Ñ•È¹Í•ÑEÕ…±¥Ñä ÌÀ¤ì(€€€€€€€ÝÉ¥Ñ•È¹ÝÉ¥Ñ”¡¥µ…”¤ì(€€€€€€€E¥±”èéÉ•µ½Ù”¡™¥±•¹…µ”¤ì€€€€€€€€((€€€€€€€€¼¼É•…Ñ”„5¥µ•%¹±¥¹•¥±”½‰©•Ð™½È•… ¥µ…”(€€€€€€€5¥µ•%¹±¥¹•¥±”€©Á•±½Ñ½¹%µ…”€ô¹•Ü5¥µ•%¹±¥¹•¥±” ¡¹•ÜE¥±”¡™¥±•¹…µ•)A¤¤¤ì((€€€€€€€€¼¼¸Õ¹¥ÅÕ”½¹Ñ•¹Ð¥µÕÍÐ‰”Í•ÑÑ•(€€€€€€€Á•±½Ñ½¹%µ…”´ùÍ•Ñ½¹Ñ•¹Ñ%¡™¥±•¹…µ•)A¤ì(€€€€€€€Á•±½Ñ½¹%µ…”´ùÍ•Ñ½¹Ñ•¹ÑQåÁ”¡EMÑÉ¥¹1¥Ñ•É…° ‰¥µ…”½©Áœˆ¤¤ì(€€€€€€€µ•ÍÍ…”´ù…‘‘A…ÉÐ¡Á•±½Ñ½¹%µ…”¤ì(€€€ô((€€€¥˜€ …½µÁÉ•ÍÍ•‘•‰Õ1½½É5…¥°¹¥ÍµÁÑä ¤¤ì(€€€€€€€5¥µ•ÑÑ…¡µ•¹Ð€©±½œ€ô¹•Ü5¥µ•ÑÑ…¡µ•¹Ð¡¹•ÜE¥±”¡½µÁÉ•ÍÍ•‘•‰Õ1½½É5…¥°¤¤ì(€€€€€€€±½œ´ùÍ•Ñ½¹Ñ•¹Ñ%¡½µÁÉ•ÍÍ•‘•‰Õ1½½É5…¥°¤ì(€€€€€€€±½œ´ùÍ•Ñ½¹Ñ•¹ÑQåÁ”¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½é¥Àˆ¤¤ì(€€€€€€€µ•ÍÍ…”´ù…‘‘A…ÉÐ¡±½œ¤ì(€€€ô((€€€5…¥±M•¹‘•ÉQ¡É•…€©µ…¥±Q¡É•…€ô¹•Ü5…¥±M•¹‘•ÉQ¡É•…¡µ•ÍÍ…”°™¥±•¹…µ•)A°¡…ÉÑ%µ…•Í¥±•¹…µ•Í½É5…¥°°Ñ•µÁ½É…Éå¥±•Í½É5…¥°°Ñ¡¥Ì¤ì(€€€E=‰©•Ðèé½¹¹•Ð¡µ…¥±Q¡É•…°€™EQ¡É•…èé™¥¹¥Í¡•°µ…¥±Q¡É•…°€™E=‰©•Ðèé‘•±•Ñ•1…Ñ•È¤ì(€€€µ…¥±Q¡É•…´ùÍÑ…ÉÐ ¤ì)ô((¥˜‘•™¥¹•¡E}=M}9I=%¤()EMÑÉ¥¹œ¡½µ•™½É´èé•Ñ	±Õ•Ñ½½Ñ¡9…µ” ¤)ì(€€€E¹‘É½¥‘)¹¥=‰©•Ð‰±Õ•Ñ½½Ñ¡‘…ÁÑ•È€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥=‰©•Ñ5•Ñ¡½ (€€€€€€€€‰…¹‘É½¥½‰±Õ•Ñ½½Ñ ½	±Õ•Ñ½½Ñ¡‘…ÁÑ•Èˆ°(€€€€€€€€‰•Ñ•™…Õ±Ñ‘…ÁÑ•Èˆ°(€€€€€€€€ˆ ¥1…¹‘É½¥½‰±Õ•Ñ½½Ñ ½	±Õ•Ñ½½Ñ¡‘…ÁÑ•Èìˆ¤ì(€€€€(€€€¥˜€¡‰±Õ•Ñ½½Ñ¡‘…ÁÑ•È¹¥ÍY…±¥ ¤¤ì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð¹…µ”€ô‰±Õ•Ñ½½Ñ¡‘…ÁÑ•È¹…±±=‰©•Ñ5•Ñ¡½ (€€€€€€€€€€€€‰•Ñ9…µ”ˆ°(€€€€€€€€€€€€ˆ ¥1©…Ù„½±…¹œ½MÑÉ¥¹œìˆ¤ì(€€€€€€€€(€€€€€€€¥˜€¡¹…µ”¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€É•ÑÕÉ¸¹…µ”¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€ô(€€€ô(€€€€(€€€É•ÑÕÉ¸EMÑÉ¥¹œ ¤ì)ô()EMÑÉ¥¹œ¡½µ•™½É´èé•Ñ¹‘É½¥‘…Ñ…ÁÁ¥È ¤ì(€€€ÍÑ…Ñ¥ŒEMÑÉ¥¹œÁ…Ñ €ô€ˆˆì((€€€¥˜€¡Á…Ñ ¹±•¹Ñ  ¤¤ì(€€€€€€€É•ÑÕÉ¸Á…Ñ ì(€€€ô((€€€E¹‘É½¥‘)¹¥=‰©•Ð™¥±•ÍÉÈ€ôEÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±=‰©•Ñ5•Ñ¡½ (€€€€€€€€‰•ÑáÑ•É¹…±¥±•Í¥ÉÌˆ°€ˆ¡1©…Ù„½±…¹œ½MÑÉ¥¹œì¥m1©…Ù„½¥¼½¥±”ìˆ°¹Õ±±ÁÑÈ¤ì(€€€©½‰©•ÑÉÉ…ä‘…Ñ…ÉÉ…ä€ô™¥±•ÍÉÈ¹½‰©•Ðñ©½‰©•ÑÉÉ…äø ¤ì(€€€EMÑÉ¥¹œ½ÕÐì(€€€¥˜€¡‘…Ñ…ÉÉ…ä¤ì(€€€€€€€E¹‘É½¥‘)¹¥¹Ù¥É½¹µ•¹Ð•¹Øì(€€€€€€€©Í¥é”‘…Ñ…M¥é”€ô•¹Ø´ù•ÑÉÉ…å1•¹Ñ ¡‘…Ñ…ÉÉ…ä¤ì(€€€€€€€¥˜€¡‘…Ñ…M¥é”¤ì(€€€€€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ðµ•‘¥…A…Ñ ì(€€€€€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð™¥±”ì(€€€€€€€€€€€™½È€¡¥¹Ð¤€ô€Àì¤€ð‘…Ñ…M¥é”ì¤¬¬¤ì(€€€€€€€€€€€€€€€™¥±”€ô•¹Ø´ù•Ñ=‰©•ÑÉÉ…å±•µ•¹Ð¡‘…Ñ…ÉÉ…ä°¤¤ì(€€€€€€€€€€€€€€€¥˜€ …™¥±”¹¥ÍY…±¥ ¤¤(€€€€€€€€€€€€€€€€€€€½¹Ñ¥¹Õ”ì(€€€€€€€€€€€€€€€€¼¼¥ÍáÑ•É¹…±MÑ½É…•I•µ½Ù…‰±”Ñ¡É½ÝÌ%±±•…±ÉÕµ•¹Ñá•ÁÑ¥½¸½¸]…å‘É½¥½•µÕ±…Ñ½ÉÌ(€€€€€€€€€€€€€€€€¼¼Ý¡•É”Ù½±…¸ÐÉ•Í½±Ù”Ñ¡”ÍÑ½É…”Ù½±Õµ”ƒŠP±•…È…¹äÁ•¹‘¥¹œ•á•ÁÑ¥½¸¸(€€€€€€€€€€€€€€€©‰½½±•…¸Ù…°€ôE¹‘É½¥‘)¹¥=‰©•Ðèé…±±MÑ…Ñ¥5•Ñ¡½ñ©‰½½±•…¸ø (€€€€€€€€€€€€€€€€€€€€‰…¹‘É½¥½½Ì½¹Ù¥É½¹µ•¹Ðˆ°€‰¥ÍáÑ•É¹…±MÑ½É…•I•µ½Ù…‰±”ˆ°€ˆ¡1©…Ù„½¥¼½¥±”ì¥hˆ°™¥±”¹½‰©•Ð ¤¤ì(€€€€€€€€€€€€€€€¥˜€¡•¹Ø´ùá•ÁÑ¥½¹¡•¬ ¤¤ì(€€€€€€€€€€€€€€€€€€€•¹Ø´ùá•ÁÑ¥½¹±•…È ¤ì(€€€€€€€€€€€€€€€€€€€Ù…°€ô)9%}1Mì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€µ•‘¥…A…Ñ €ô™¥±”¹…±±=‰©•Ñ5•Ñ¡½ ‰•Ñ‰Í½±ÕÑ•A…Ñ ˆ°€ˆ ¥1©…Ù„½±…¹œ½MÑÉ¥¹œìˆ¤ì(€€€€€€€€€€€€€€€½ÕÐ€ôµ•‘¥…A…Ñ ¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€€€€€¥˜€ …Ù…°¤(€€€€€€€€€€€€€€€€€€€‰É•…¬ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô(€€€€¼¼…±±‰…¬Ñ¼¥¹Ñ•É¹…°ÍÑ½É…”Ý¡•¸•áÑ•É¹…°ÍÑ½É…”¥ÌÕ¹…Ù…¥±…‰±”€¡”¹œ¸]…å‘É½¥¤(€€€¥˜€¡½ÕÐ¹¥ÍµÁÑä ¤¤ì(€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð¥¹Ñ•É¹…±¥È€ôEÑ¹‘É½¥èé…¹‘É½¥‘Ñ¥Ù¥Ñä ¤¹…±±=‰©•Ñ5•Ñ¡½ (€€€€€€€€€€€€‰•Ñ¥±•Í¥Èˆ°€ˆ ¥1©…Ù„½¥¼½¥±”ìˆ¤ì(€€€€€€€¥˜€¡¥¹Ñ•É¹…±¥È¹¥ÍY…±¥ ¤¤ì(€€€€€€€€€€€E¹‘É½¥‘)¹¥=‰©•Ð¥¹Ñ•É¹…±A…Ñ €ô¥¹Ñ•É¹…±¥È¹…±±=‰©•Ñ5•Ñ¡½ ‰•Ñ‰Í½±ÕÑ•A…Ñ ˆ°€ˆ ¥1©…Ù„½±…¹œ½MÑÉ¥¹œìˆ¤ì(€€€€€€€€€€€½ÕÐ€ô¥¹Ñ•É¹…±A…Ñ ¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€ô(€€€ô(€€€Á…Ñ €ô½ÕÐì(€€€É•ÑÕÉ¸½ÕÐì)ô(•¹‘¥˜()ÅÕ¥¹ÐØÐ¡½µ•™½É´èéÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€ÅÕ¥¹ÐØÐØ€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì¤(€€€€€€€€€€€€€€€€€€€€¹Ñ½U1½¹1½¹œ ¤ì(€€€¥˜€ …Ø¤ì(€€€€€€€EI…¹‘½µ•¹•É…Ñ½ÈÈ€ôEI…¹‘½µ•¹•É…Ñ½È ¤ì(€€€€€€€È¹Í••¡E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ5M•ÍM¥¹•Á½  ¤¤ì(€€€€€€€Ø€ôÈ¹•¹•É…Ñ”ØÐ ¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì°Ø¤ì(€€€ô(€€€É•ÑÕÉ¸Øì)ô()Ù½¥¡½µ•™½É´èéÍ…Ù•M•ÑÑ¥¹Ì¡½¹ÍÐEUÉ°€™™¥±•¹…µ”¤ì(€€€E}U9UM¡™¥±•¹…µ”¤(€€€EMÑÉ¥¹œÁ…Ñ €ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì((€€€E¥È ¤¹µ­‘¥È¡Á…Ñ €¬EMÑÉ¥¹1¥Ñ•É…° ‰Í•ÑÑ¥¹Ì¼ˆ¤¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹ÌÉM…Ù”¡Á…Ñ €¬EMÑÉ¥¹1¥Ñ•É…° ‰Í•ÑÑ¥¹Ì½Í•ÑÑ¥¹Í|ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÁÉ½™¥±•}¹…µ”¤¹Ñ½MÑÉ¥¹œ ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰|ˆ¤€¬(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€E…Ñ•Q¥µ”èéÕÉÉ•¹Ñ…Ñ•Q¥µ” ¤¹Ñ½MÑÉ¥¹œ ‰åååå55‘‘¡¡µµÍÌˆ¤€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¹ÅéÌˆ¤°(€€€€€€€€€€€€€€€€€€€€€€€€€€€EM•ÑÑ¥¹Ìèé%¹¥½Éµ…Ð¤ì(€€€…ÕÑ¼Í•ÑÑ¥Í±±-•åÌ€ôÍ•ÑÑ¥¹Ì¹…±±-•åÌ ¤ì(€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™Ì€èÅÍ½¹ÍÐ¡Í•ÑÑ¥Í±±-•åÌ¤¤ì(€€€€€€€¥˜€ …Ì¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹ÌèéÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì¤¤ì(€€€€€€€€€€€¥˜€ …Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á…ÍÍÝ½Éˆ¤¤€˜˜€…Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ½­•¸ˆ¤¤¤ì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹ÌÉM…Ù”¹Í•ÑY…±Õ”¡Ì°Í•ÑÑ¥¹Ì¹Ù…±Õ”¡Ì¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€M¥µÁ±•ÉåÁÐÉåÁÐì(€€€€€€€€€€€€€€€ÉåÁÐ¹Í•Ñ-•ä¡ÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì ¤¤ì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹ÌÉM…Ù”¹Í•ÑY…±Õ”¡Ì°ÉåÁÐ¹•¹ÉåÁÑQ½MÑÉ¥¹œ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡Ì¤¹Ñ½MÑÉ¥¹œ ¤¤¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô)ô()Ù½¥¡½µ•™½É´èé±½…‘M•ÑÑ¥¹Ì¡½¹ÍÐEUÉ°€™™¥±•¹…µ”¤ì((€€€E¥±”™¥±”¡EEµ±¥±”èéÕÉ±Q½1½…±¥±•=ÉEÉŒ¡™¥±•¹…µ”¤¤ì(€€€EMÑÉ¥¹œÍ•ÑÑ¥¹Í¥±”€ô™¥±”¹™¥±•9…µ” ¤ì(¥™‘•˜E}=M}9I=%(€€€½¹ÍÐEMÑÉ¥¹œ½Á¥•‘M•ÑÑ¥¹Í¥±”€ô½Áå¹‘É½¥‘½¹Ñ•¹ÑÍUI$¡™¥±•¹…µ”°€‰Í•ÑÑ¥¹Ìˆ¤ì(€€€¥˜€ …½Á¥•‘M•ÑÑ¥¹Í¥±”¹¥ÍµÁÑä ¤¤ì(€€€€€€€Í•ÑÑ¥¹Í¥±”€ô½Á¥•‘M•ÑÑ¥¹Í¥±”ì(€€€ô(•¹‘¥˜((€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èé±½…‘M•ÑÑ¥¹Ìˆ€ðð™¥±”¹™¥±•9…µ” ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹ÌÉ1½…¡Í•ÑÑ¥¹Í¥±”°EM•ÑÑ¥¹Ìèé%¹¥½Éµ…Ð¤ì(€€€…ÕÑ¼Í•ÑÑ¥¹ÌÉ1½…‘±±-•åÌ€ôÍ•ÑÑ¥¹ÌÉ1½…¹…±±-•åÌ ¤ì(€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™Ì€èÅÍ½¹ÍÐ¡Í•ÑÑ¥¹ÌÉ1½…‘±±-•åÌ¤¤ì(€€€€€€€¥˜€ …Ì¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹ÌèéÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì¤¤ì(€€€€€€€€€€€€¼¼Á•±½Ñ½¸É•™É•Í Ñ½­•¸µÕÍÐ¹½Ð‰”¡…¹•‰•…ÕÍ”¥Ð¡…Ì½¹”É•™É•Í Ñ½­•¸™½ÈÁ•±½Ñ½¸ÕÍ•ÈÍ…Ù•±½…±±ä½¸Ñ¡”‘•Ù¥”(€€€€€€€€€€€¥˜ …Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á•±½Ñ½¹}É•™É•Í¡Ñ½­•¸ˆ¤¤¤ì(€€€€€€€€€€€€€€€¥˜€ …Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á…ÍÍÝ½Éˆ¤¤€˜˜€…Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ½­•¸ˆ¤¤¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡Ì°Í•ÑÑ¥¹ÌÉ1½…¹Ù…±Õ”¡Ì¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€M¥µÁ±•ÉåÁÐÉåÁÐì(€€€€€€€€€€€€€€€€€€€ÉåÁÐ¹Í•Ñ-•ä¡ÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì ¤¤ì(€€€€€€€€€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œÙ…±Õ”€ôÉåÁÐ¹‘•ÉåÁÑQ½MÑÉ¥¹œ¡Í•ÑÑ¥¹ÌÉ1½…¹Ù…±Õ”¡Ì¤¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€€€€€€€€€€€€€€¼¼™¥±”•¹ÉåÁÑ•Ý¥Ñ …¹½Ñ¡•È­•ä€¡…¹½Ñ¡•È¥¹ÍÑ…±±…Ñ¥½¸¤‘½•Ì¹½Ð‘•ÉåÁÐèM¥µÁ±•ÉåÁÐ(€€€€€€€€€€€€€€€€€€€€¼¼É•ÑÕÉ¹Ì…¸•µÁÑäÍÑÉ¥¹œ°Ý¡¥ Ý½Õ±É•Á±…”Ñ¡”ÕÉÉ•¹ÐÙ…±Õ”€¡…¸•µÁÑäÁ•±½Ñ½¹}Á…ÍÍÝ½É(€€€€€€€€€€€€€€€€€€€€¼¼½Á•¹ÌÑ¡”A•±½Ñ½¸…ÕÑ¡•¹Ñ¥…Ñ¥½¸ÅÕ•ÍÑ¥½¸…ÐÑ¡”ÍÑ…ÉÐ¤¸-••ÀÑ¡”ÕÉÉ•¹ÐÙ…±Õ”¥¹ÍÑ•…(€€€€€€€€€€€€€€€€€€€¥˜€¡ÉåÁÐ¹±…ÍÑÉÉ½È ¤€ôôM¥µÁ±•ÉåÁÐèéÉÉ½É9½ÉÉ½È¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡Ì°Ù…±Õ”¤ì(€€€€€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èé±½…‘M•ÑÑ¥¹Ìˆ€ððÌ€ðð€‰¹½Ð‘•ÉåÁÑ•°ÕÉÉ•¹ÐÙ…±Õ”­•ÁÐˆì(€€€€€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô(¥™‘•˜E}=M}9I=%(€€€€¼¼ÁÉ½™¥±”Í…Ù•‰ä„Ù•ÉÍ¥½¸Ý¥Ñ¡½ÕÐÑ¡”™±½…Ñ¥¹œÝ¥¹‘½ÜÍ¥é”¥¸‘À¡…Ì½¹±äÑ¡”½±Í¥é”¥¸Á¥á•±ÌèÑ¡”(€€€€¼¼Í¥é”½˜Ñ¡…ÐÁÉ½™¥±”°½¹Ù•ÉÑ•…Ì…ÐÑ¡”™¥ÉÍÐÍÑ…ÉÐ°É…Ñ¡•ÈÑ¡…¸Ñ¡”Í¥é”­•ÁÐ™É½´Ñ¡”ÁÉ½™¥±”‰•™½É”(€€€‰½½°½¹Ù•ÉÑM¥é”€ô™…±Í”ì(€€€¥˜€¡Í•ÑÑ¥¹ÌÉ1½…¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹Ìèé™±½…Ñ¥¹}Ý¥‘Ñ ¤€˜˜€…Í•ÑÑ¥¹ÌÉ1½…¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹Ìèé™±½…Ñ¥¹}Ý¥‘Ñ¡}ØÈ¤¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹É•µ½Ù”¡EiM•ÑÑ¥¹Ìèé™±½…Ñ¥¹}Ý¥‘Ñ¡}ØÈ¤ì(€€€€€€€½¹Ù•ÉÑM¥é”€ôÑÉÕ”ì(€€€ô(€€€¥˜€¡Í•ÑÑ¥¹ÌÉ1½…¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹Ìèé™±½…Ñ¥¹}¡•¥¡Ð¤€˜˜(€€€€€€€€…Í•ÑÑ¥¹ÌÉ1½…¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹Ìèé™±½…Ñ¥¹}¡•¥¡Ñ}ØÈ¤¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹É•µ½Ù”¡EiM•ÑÑ¥¹Ìèé™±½…Ñ¥¹}¡•¥¡Ñ}ØÈ¤ì(€€€€€€€½¹Ù•ÉÑM¥é”€ôÑÉÕ”ì(€€€ô(€€€¥˜€¡½¹Ù•ÉÑM¥é”¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Íå¹Œ ¤ì(€€€€€€€µ¥É…Ñ•±½…Ñ¥¹M¥é” ¤ì(€€€ô(•¹‘¥˜((€€€€¼¼µ¥ÐÍ¥¹…°Ý¡•¸Í•ÑÑ¥¹Ì…É”±½…‘•…ÌÑ¡•äµ¥¡Ð½¹Ñ…¥¸ÕÍ•ÈÁÉ½™¥±”¡…¹•Ì(€€€¥˜€¡¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤¤ì(€€€€€€€•µ¥Ð¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ùÕÍ•ÉAÉ½™¥±•¡…¹• ¤ì(€€€€€€€€¼¼Ñ¡”™¥±”¡…Ì¥ÑÌ½Ý¸ÁÉ½™¥±•}¹…µ”(€€€€€€€•µ¥Ð¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ùÁÉ½™¥±•9…µ•¡…¹• ¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé‘•±•Ñ•M•ÑÑ¥¹Ì¡½¹ÍÐEUÉ°€™™¥±•¹…µ”¤ìE¥±”¡™¥±•¹…µ”¹Ñ½1½…±¥±” ¤¤¹É•µ½Ù” ¤ìô)Ù½¥¡½µ•™½É´èéÉ•ÍÑ½É•M•ÑÑ¥¹Ì ¤ì€(€€€EiM•ÑÑ¥¹ÌèéÉ•ÍÑ½É•±° ¤ì€(€€€€¼¼µ¥ÐÍ¥¹…°Ý¡•¸Í•ÑÑ¥¹Ì…É”É•ÍÑ½É•…ÌÑ¡¥Ìµ¥¡Ð…™™•ÐÕÍ•ÈÁÉ½™¥±•Ì(€€€•µ¥ÐÕÍ•ÉAÉ½™¥±•¡…¹• ¤ì(€€€€¼¼É•ÍÑ½É•±°ÁÕÑÌ‰…¬Ñ¡”‘•™…Õ±ÐÁÉ½™¥±•}¹…µ”(€€€•µ¥ÐÁÉ½™¥±•9…µ•¡…¹• ¤ì)ô()EMÑÉ¥¹œ¡½µ•™½É´èé•ÑAÉ½™¥±•¥È ¤ì(€€€EMÑÉ¥¹œÁ…Ñ €ô•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬€‰ÁÉ½™¥±•Ìˆì(€€€E¥È ¤¹µ­‘¥È¡Á…Ñ ¤ì(€€€É•ÑÕÉ¸Á…Ñ ì)ô()Ù½¥¡½µ•™½É´èéÍ…Ù•AÉ½™¥±”¡EMÑÉ¥¹œÁÉ½™¥±•¹…µ”¤ì(€€€Å•‰Õœ ¤€ðð€‰¡½µ•™½É´èéÍ…Ù•AÉ½™¥±”ˆì(€€€EMÑÉ¥¹œÁ…Ñ €ô•ÑAÉ½™¥±•¥È ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹ÌèéÁÉ½™¥±•}¹…µ”°ÁÉ½™¥±•¹…µ”¤ì(€€€•µ¥ÐÁÉ½™¥±•9…µ•¡…¹• ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹ÌÉM…Ù”¡Á…Ñ €¬€ˆ¼ˆ€¬ÁÉ½™¥±•¹…µ”€¬EMÑÉ¥¹1¥Ñ•É…° ˆ¹ÅéÌˆ¤°EM•ÑÑ¥¹Ìèé%¹¥½Éµ…Ð¤ì(€€€…ÕÑ¼Í•ÑÑ¥Í±±-•åÌ€ôÍ•ÑÑ¥¹Ì¹…±±-•åÌ ¤ì(€€€™½È€¡½¹ÍÐEMÑÉ¥¹œ€™Ì€èÅÍ½¹ÍÐ¡Í•ÑÑ¥Í±±-•åÌ¤¤ì(€€€€€€€¥˜€ …Ì¹½¹Ñ…¥¹Ì¡EiM•ÑÑ¥¹ÌèéÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì¤¤ì(€€€€€€€€€€€¥˜€ …Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Á…ÍÍÝ½Éˆ¤¤€˜˜€…Ì¹½¹Ñ…¥¹Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰Ñ½­•¸ˆ¤¤¤ì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹ÌÉM…Ù”¹Í•ÑY…±Õ”¡Ì°Í•ÑÑ¥¹Ì¹Ù…±Õ”¡Ì¤¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€M¥µÁ±•ÉåÁÐÉåÁÐì(€€€€€€€€€€€€€€€ÉåÁÐ¹Í•Ñ-•ä¡ÉåÁÑ½-•åM•ÑÑ¥¹ÍAÉ½™¥±•Ì ¤¤ì(€€€€€€€€€€€€€€€Í•ÑÑ¥¹ÌÉM…Ù”¹Í•ÑY…±Õ”¡Ì°ÉåÁÐ¹•¹ÉåÁÑQ½MÑÉ¥¹œ¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡Ì¤¹Ñ½MÑÉ¥¹œ ¤¤¤ì(€€€€€€€€€€€ô(€€€€€€€ô(€€€ô)ô()Ù½¥¡½µ•™½É´èéÉ•ÍÑ…ÉÐ ¤ì(€€€ÅÁÀ´ùÅÕ¥Ð ¤ì(¥˜€…‘•™¥¹•¡E}=M}I]%8¤€˜˜€…‘•™¥¹•¡E}=M}%=L¤€˜˜€…‘•™¥¹•¡E}=M}]%9IP¤(€€€EAÉ½•ÍÌèéÍÑ…ÉÑ•Ñ…¡•¡ÅÁÀ´ù…ÉÕµ•¹ÑÌ ¥lÁt°ÅÁÀ´ù…ÉÕµ•¹ÑÌ ¤¤ì(•¹‘¥˜)ô()‰½½°¡½µ•™½É´èé…‘©ÕÍÑQÉ•…‘µ¥±±A¥‘!•…ÉÑI…Ñ”¡‰½½°¥¹É•…Í•1½…°‘½Õ‰±”µ¥¹MÁ••°‘½Õ‰±”µ…áMÁ••°(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œ€™É•…Í½¸¤ì(€€€¥˜€ …‰±Õ•Ñ½½Ñ¡5…¹…•Èñð€…‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤ñð(€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€„ôQI5%10¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€ÑÉ•…‘µ¥±°€©‘•Ù¥”€ôÍÑ…Ñ¥}…ÍÐñÑÉ•…‘µ¥±°€¨ø¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€ÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”±½‰…±5½‘”€ôÑÉ…¥¹ÁÉ½É…´èéÁ¥‘!É5½‘•É½µMÑÉ¥¹œ (€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}½¹ÑÉ½°°(€€€€€€€€€€€€€€€€€€€€€€EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}Á¥‘}¡•…ÉÑ}½¹ÑÉ½°¤(€€€€€€€€€€€€¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€ÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”µ½‘”€ô±½‰…±5½‘”ì(€€€¥˜€¡ÑÉ…¥¹AÉ½É…´¤ì(€€€€€€€µ½‘”€ôÑÉ…¥¹ÁÉ½É…´èé•™™•Ñ¥Ù•A¥‘!É5½‘”¡ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤°±½‰…±5½‘”¤ì(€€€ô((€€€¥˜€¡µ½‘”€ôôÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”èé%¹±¥¹…Ñ¥½¸€˜˜‘•Ù¥”´ù…¹!…¹‘±•%¹±¥¹•¡…¹” ¤¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”µ¥¹%¹±¥¹…Ñ¥½¸€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}¥¹±¥¹•}µ¥¸°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}¥¹±¥¹•}µ¥¸¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€‘½Õ‰±”µ…á%¹±¥¹…Ñ¥½¸€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÑÉ•…‘µ¥±±}¥¹±¥¹•}µ…à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÑÉ•…‘µ¥±±}¥¹±¥¹•}µ…à¤¹Ñ½½Õ‰±” ¤ì(€€€€€€€¥˜€¡ÑÉ…¥¹AÉ½É…´€˜˜ÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…á%¹±¥¹…Ñ¥½¸€øô€À¤ì(€€€€€€€€€€€µ…á%¹±¥¹…Ñ¥½¸€ôÑÉ…¥¹AÉ½É…´´ùÕÉÉ•¹ÑI½Ü ¤¹µ…á%¹±¥¹…Ñ¥½¸ì(€€€€€€€ô(€€€€€€€µ…á%¹±¥¹…Ñ¥½¸€ôÍÑèéµ…à¡µ…á%¹±¥¹…Ñ¥½¸°µ¥¹%¹±¥¹…Ñ¥½¸¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€ô‘•Ù¥”´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”ÍÑ•À€ô‘•Ù¥”´ùµ¥¹MÑ•Á%¹±¥¹…Ñ¥½¸ ¤ì(€€€€€€€½¹ÍÐ‘½Õ‰±”¹•Ý%¹±¥¹…Ñ¥½¸€ô¥¹É•…Í•1½…(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€üÍÑèéµ¥¸¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬ÍÑ•À°µ…á%¹±¥¹…Ñ¥½¸¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èÍÑèéµ…à¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€´ÍÑ•À°µ¥¹%¹±¥¹…Ñ¥½¸¤ì(€€€€€€€¥˜€¡ÅÕééå½µÁ…É”¡ÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€¬€Ä¸À°¹•Ý%¹±¥¹…Ñ¥½¸€¬€Ä¸À¤¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´¥¹±¥¹…Ñ¥½¸…Ð±¥µ¥Ðˆ¤€ððÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸(€€€€€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰É•…Í½¸èˆ¤€ððÉ•…Í½¸ì(€€€€€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€€€€€ô(€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´…ÑÕ…Ñ½Èè¥¹±¥¹…Ñ¥½¸°É•…Í½¸èˆ¤€ððÉ•…Í½¸(€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰™É½´ˆ¤€ððÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð¹•Ý%¹±¥¹…Ñ¥½¸ì(€€€€€€€‘•Ù¥”´ù¡…¹•%¹±¥¹…Ñ¥½¸¡¹•Ý%¹±¥¹…Ñ¥½¸°¹•Ý%¹±¥¹…Ñ¥½¸¤ì(€€€€€€€É•ÑÕÉ¸ÑÉÕ”ì(€€€ô((€€€¥˜€¡µ½‘”€ôôÑÉ•…‘µ¥±±}Á¥‘}¡É}µ½‘”èé%¹±¥¹…Ñ¥½¸¤ì(€€€€€€€Å]…É¹¥¹œ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´¥¹±¥¹…Ñ¥½¸É•ÅÕ•ÍÑ•‰ÕÐÕ¹ÍÕÁÁ½ÉÑ•ì™…±±¥¹œ‰…¬Ñ¼ÍÁ••ˆ¤ì(€€€ô((€€€½¹ÍÐ‘½Õ‰±”ÕÉÉ•¹ÑMÁ••€ô‘•Ù¥”´ùÕÉÉ•¹ÑMÁ•• ¤¹Ù…±Õ” ¤ì(€€€½¹ÍÐ‘½Õ‰±”ÍÑ•À€ô€À¸Èì(€€€½¹ÍÐ‘½Õ‰±”¹•ÝMÁ••€ô¥¹É•…Í•1½…€üÍÑèéµ¥¸¡ÕÉÉ•¹ÑMÁ••€¬ÍÑ•À°µ…áMÁ••¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èÍÑèéµ…à¡ÕÉÉ•¹ÑMÁ••€´ÍÑ•À°µ¥¹MÁ••¤ì(€€€¥˜€¡ÅÕééå½µÁ…É”¡ÕÉÉ•¹ÑMÁ••€¬€Ä¸À°¹•ÝMÁ••€¬€Ä¸À¤¤ì(€€€€€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´ÍÁ••…Ð±¥µ¥Ðˆ¤€ððÕÉÉ•¹ÑMÁ••(€€€€€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰É•…Í½¸èˆ¤€ððÉ•…Í½¸ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô(€€€Å•‰Õœ ¤€ððEMÑÉ¥¹1¥Ñ•É…° ‰QI5%10A%!H€´…ÑÕ…Ñ½ÈèÍÁ••°É•…Í½¸èˆ¤€ððÉ•…Í½¸(€€€€€€€€€€€€€ððEMÑÉ¥¹1¥Ñ•É…° ‰™É½´ˆ¤€ððÕÉÉ•¹ÑMÁ••€ððEMÑÉ¥¹1¥Ñ•É…° ‰Ñ¼ˆ¤€ðð¹•ÝMÁ••ì(€€€‘•Ù¥”´ù¡…¹•MÁ••‘¹‘%¹±¥¹…Ñ¥½¸¡¹•ÝMÁ••°‘•Ù¥”´ùÕÉÉ•¹Ñ%¹±¥¹…Ñ¥½¸ ¤¹Ù…±Õ” ¤¤ì(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()‘½Õ‰±”¡½µ•™½É´èé¡•…ÉÑI…Ñ•5…à ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€‘½Õ‰±”µ…á!•…ÉÑI…Ñ”€ô€ÈÈÀ¸À€´Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé…”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}…”¤¹Ñ½½Õ‰±” ¤ì((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}µ…á}½Ù•ÉÉ¥‘•}•¹…‰±”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}µ…á}½Ù•ÉÉ¥‘•}•¹…‰±”¤¹Ñ½	½½° ¤¤(€€€€€€€µ…á!•…ÉÑI…Ñ”€ô(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¡•…ÉÑ}µ…á}½Ù•ÉÉ¥‘•}Ù…±Õ”°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¡•…ÉÑ}µ…á}½Ù•ÉÉ¥‘•}Ù…±Õ”¤(€€€€€€€€€€€€€€€€¹Ñ½½Õ‰±” ¤ì(€€€¥˜€¡µ…á!•…ÉÑI…Ñ”€ôô€À¤ì(€€€€€€€µ…á!•…ÉÑI…Ñ”€ô€ÄäÀ¸Àì(€€€ô(€€€É•ÑÕÉ¸µ…á!•…ÉÑI…Ñ”ì)ô()Ù½¥¡½µ•™½É´èé±•…É¥±•Ì ¤ì(€€€EMÑÉ¥¹œÁ…Ñ €ô¡½µ•™½É´èé•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤ì(€€€E¥È‘¥È¡Á…Ñ ¤ì(€€€E¥±•%¹™½1¥ÍÐ±¥ÍÐ€ô‘¥È¹•¹ÑÉå%¹™½1¥ÍÐ¡E¥Èèé¥±•Ì¤ì(€€€™½É•… €¡E¥±•%¹™¼˜°±¥ÍÐ¤ì(€€€€€€€¥˜€ …˜¹ÍÕ™™¥à ¤¹Ñ½1½Ý•È ¤¹½µÁ…É” ‰±½œˆ¤ñð€…˜¹ÍÕ™™¥à ¤¹Ñ½1½Ý•È ¤¹½µÁ…É” ‰©Áœˆ¤ñð(€€€€€€€€€€€€…˜¹ÍÕ™™¥à ¤¹Ñ½1½Ý•È ¤¹½µÁ…É” ‰™¥Ðˆ¤ñð€…˜¹ÍÕ™™¥à ¤¹Ñ½1½Ý•È ¤¹½µÁ…É” ‰Á¹œˆ¤¤ì(€€€€€€€€€€€E¥±”èéÉ•µ½Ù”¡˜¹™¥±•A…Ñ  ¤¤ì(€€€€€€€ô(€€€ô)ô()¥¹Ð¡½µ•™½É´èéÁÉ•Ù¥•Ý}Ý½É­½ÕÑ}Á½¥¹ÑÌ ¤ì(€€€¥¹ÐÑ½Ñ…°€ô€Àì(€€€¥˜€¡ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´¤ì(€€€€€€€™½È€¡½¹ÍÐÑÉ…¥¹É½Ü€™É½Ü€èÅÍ½¹ÍÐ¡ÁÉ•Ù¥•ÝQÉ…¥¹AÉ½É…´´ù±½…‘•‘I½ÝÌ¤¤(€€€€€€€€€€€Ñ½Ñ…°€¬ôÑÉ…¥¹ÁÉ½É…´èéÁÉ•Ù¥•ÝI½ÝÕÉ…Ñ¥½¹M•½¹‘Ì¡É½Ü¤ì(€€€ô(€€€É•ÑÕÉ¸Ñ½Ñ…°ì)ô((¥˜‘•™¥¹•¡E}=M}]%8¤ñð€¡‘•™¥¹•¡E}=M}5¤€˜˜€…‘•™¥¹•¡E}=M}%=L¤¤ñð€¡‘•™¥¹•¡E}=M}9I=%¤€˜˜‘•™¥¹•¡1%9M¤¤)Ù½¥¡½µ•™½É´èé±¥•¹Í•I•Á±ä¡E9•ÑÝ½É­I•Á±ä€©É•Á±ä¤ì(€€€EMÑÉ¥¹œÈ€ôÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€Å•‰Õœ ¤€ððÈì(€€€ÍÑ…Ñ¥ŒÍÑèé¡É½¹¼èéÍÑ•…‘å}±½¬èéÑ¥µ•}Á½¥¹Ð±…ÍÑ9½­Q½…ÍÐì(€€€¥˜€¡È¹½¹Ñ…¥¹Ì ‰=,ˆ¤¤ì(€€€€€€€Ñ1¥•¹Í”¹ÍÑ½À ¤ì(€€€€€€€±…ÍÑ9½­Q½…ÍÐ€ôÍÑèé¡É½¹¼èéÍÑ•…‘å}±½¬èéÑ¥µ•}Á½¥¹Ñíôì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰1¥•¹Í”ÁÁÉ½Ù•„ˆ¤¤ì(€€€ô•±Í”ì(€€€€€€€½¹ÍÐ…ÕÑ¼¹½Ü€ôÍÑèé¡É½¹¼èéÍÑ•…‘å}±½¬èé¹½Ü ¤ì(€€€€€€€¥˜€¡±…ÍÑ9½­Q½…ÍÐ€ôôÍÑèé¡É½¹¼èéÍÑ•…‘å}±½¬èéÑ¥µ•}Á½¥¹Ñíôñð(€€€€€€€€€€€¹½Ü€´±…ÍÑ9½­Q½…ÍÐ€øôÍÑèé¡É½¹¼èéµ¥¹ÕÑ•Ì Ô¤¤ì(€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡ÑÈ ‰1¥•¹Í”¹½Ð™½Õ¹ˆ¤¤ì(€€€€€€€€€€€±…ÍÑ9½­Q½…ÍÐ€ô¹½Üì(€€€€€€€ô(€€€€€€€±¥•¹Í•I•ÅÕ•ÍÐ ¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé±¥•¹Í•I•ÅÕ•ÍÐ ¤ì(€€€EQ¥µ•ÈèéÍ¥¹±•M¡½Ð ÌÀÀÀÀ°Ñ¡¥Ì°mÑ¡¥Ít ¤ì(€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€¥˜€ …µÈ¤ì(€€€€€€€€€€€µÈ€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€€€€€€€€€½¹¹•Ð¡µÈ°€™E9•ÑÝ½É­•ÍÍ5…¹…•Èèé™¥¹¥Í¡•°Ñ¡¥Ì°€™¡½µ•™½É´èé±¥•¹Í•I•Á±ä¤ì(€€€€€€€ô(€€€€€€€EUÉ°ÕÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÀè¼½É½‰•ÉÑ½Ù¥½±„¹±½ÕèÐÀÄÀ¼ýÍÕÁÁ½ÉÑ•Èôˆ¤€¬(€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÕÍ•É}•µ…¥°°€ˆˆ¤¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ¡ÕÉ°¤ì(€€€€€€€µÈ´ù•Ð¡É•ÅÕ•ÍÐ¤ì(€€€ô¤ì)ô()Ù½¥¡½µ•™½É´èé±¥•¹Í•Q¥µ•½ÕÐ ¤ìÍ•Ñ1¥•¹Í•A½ÁÕÁY¥Í¥‰±”¡ÑÉÕ”¤ìô(•¹‘¥˜()Ù½¥¡½µ•™½É´èé¡…¹•Q¥µ•ÍÑ…µÀ¡EQ¥µ”Í½ÕÉ”°EQ¥µ”…ÑÕ…°¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€¼¼½¹±ä¹••‘•¥˜„Áà¥Ì±½…‘•…¹Ñ¡”Ù¥‘•¼¥ÌÙ¥Í¥‰±”°½Ñ¡•ÉÝ¥Í”‘¼¹½Ñ¡¥¹œ¸(€€€¥˜€ ¡ÑÉ…¥¹AÉ½É…´¤€˜˜€¡Ù¥‘•½Y¥Í¥‰±” ¤€ôôÑÉÕ”¤¤ì(€€€€€€€E=‰©•Ð€©É½½Ñ=‰©•Ð€ô•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹½¹ÍÑ¥ÉÍÐ ¤ì(€€€€€€€…ÕÑ¼€©Ù¥‘•½A±…å‰…­!…±˜€ôÉ½½Ñ=‰©•Ð´ù™¥¹‘¡¥±ñE=‰©•Ð€¨ø¡EMÑÉ¥¹1¥Ñ•É…° ‰Ù¥‘•½Á±…å‰…­¡…±˜ˆ¤¤ì(€€€€€€€…ÕÑ¼Ù¥‘•½A±…å‰…­!…±™A±…å•È€ôÅÙ…É¥…¹Ñ}…ÍÐñE5•‘¥…A±…å•È€¨ø¡Ù¥‘•½A±…å‰…­!…±˜´ùÁÉ½Á•ÉÑä ‰µ•‘¥…=‰©•Ðˆ¤¤ì(€€€€€€€‘½Õ‰±”Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ô€¡‘½Õ‰±”¥Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÁ½Í¥Ñ¥½¸ ¤€¼€ÄÀÀÀ¸Àì(€€€€€€€€¼¼¡•¬™½ÈÑ¥µ”‘¥™™•É•¹•Ì‰•ÑÝ••¸Y¥‘•¼…¹Áà…Ñ„(€€€€€€€¥˜€¡Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€„ô€À¸À¤ì(€€€€€€€€€€€‘½Õ‰±”Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€ô€ ¡‘½Õ‰±”¤¡Ù¥‘•½A±…å‰…­!…±™A±…å•È´ù‘ÕÉ…Ñ¥½¸ ¤€¼€ÄÀÀÀ¸À¤¤ì(€€€€€€€€€€€‘½Õ‰±”ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì€ô€ ¡‘½Õ‰±”¤¡ÑÉ…¥¹AÉ½É…´´ùQ½Ñ…±AaM•Ì ¤¤¤ì(€€€€€€€€€€€¥¹ÐÉ•½É‘¥¹…Ñ½È€ô€Äì((€€€€€€€€€€€€¼¼¥˜Y¥‘•¼¥Ì€ø€ØÀÍ•ÌM¡½ÉÑ•È¥ÐÝ¥±°‰”„ÍÁ••…‘©ÕÍÑ•½¹”(€€€€€€€€€€€¥˜€ ¡ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì€´Ù¥‘•½1•¹Ñ¡M•½¹‘Ì¤€øô€ØÀ¸À¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”É•™…Œ€ô€ ¡ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì€¼Ù¥‘•½1•¹Ñ¡M•½¹‘Ì¤€¬€À¸Ô¤ì(€€€€€€€€€€€€€€€É•½É‘¥¹…Ñ½È€ô€ ¡¥¹Ð¤¡É•™…Œ¤¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Y¥‘•¼I•½É‘¥¹œ…Ñ½Èˆ€ððÉ•½É‘¥¹…Ñ½È€ððÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì(€€€€€€€€€€€€€€€€€€€€€€€€€ððÙ¥‘•½1•¹Ñ¡M•½¹‘Ì€ðð€¡Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€¨€ ¡‘½Õ‰±”¤¡É•½É‘¥¹…Ñ½È¤¤¤(€€€€€€€€€€€€€€€€€€€€€€€€€ððÙ¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ðð€¡Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€¨€ ¡‘½Õ‰±”¤¡É•½É‘¥¹…Ñ½È¤¤¤ì(€€€€€€€€€€€€€€€Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€ô€¡Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€¨€ ¡‘½Õ‰±”¤¡É•½É‘¥¹…Ñ½È¤¤¤ì(€€€€€€€€€€€€€€€Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ô€¡Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€¨€ ¡‘½Õ‰±”¤¡É•½É‘¥¹…Ñ½È¤¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€€¼¼¡•¬¥˜Ñ¡•É”¥Ì„‘¥™™•É•¹”€øô€ÄÍ•½¹(€€€€€€€€€€€¥˜€ ¡™…‰Ì¡Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€´ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì¤¤€øô€Ä¸À¤ì(€€€€€€€€€€€€€€€€¼¼½ÉÉ•ÐY¥‘•¼Q¥µ•MÑ…µÀ‰ä‘¥™™•É•¹”(€€€€€€€€€€€€€€€Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ô€¡Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€´Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€¬ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€Å•‰Õœ ¤€ððÙ¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ìì(€€€€€€€€€€€€¼¼Y¥‘•¼Ý…Ì©ÕÍÐ‘¥ÍÁ±…å•°Í•ÐÑ¡”ÍÑ…ÉÐA½Í¥Ñ¥½¸(€€€€€€€€€€€¥˜€¡Ù¥‘•½5ÕÍÑ	•I•Í•Ð¤ì(€€€€€€€€€€€€€€€‘½Õ‰±”Ù¥‘•½MÑ…ÉÑA½Ì€ô(€€€€€€€€€€€€€€€€€€€€ ¡‘½Õ‰±”¤¡EQ¥µ” À°€À°€À¤¹Í•ÍQ¼¡Í½ÕÉ”¤¤€¬Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€´ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì¤ì(€€€€€€€€€€€€€€€€¼¼¥˜Ù¥‘•½MÑ…ÉÑA½Ì¥Ì¹•…Ñ¥ØÑ¡”Y¥‘•¼¥ÌÍ¡½ÉÑ•ÈÑ¡•¸Ñ¡”A`¸]…¥Ð™½ÈÑ¡”ÁàÑ¼É•… „Á½¥¹Ð(€€€€€€€€€€€€€€€€¼¼Ý¡•É”Ñ¡”Y¥‘•¼…¸‰”Á±…å•(€€€€€€€€€€€€€€€¥˜€¡Ù¥‘•½MÑ…ÉÑA½Ì€øô€À¸À¤ì(€€€€€€€€€€€€€€€€€€€Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ô€¡Ù¥‘•½MÑ…ÉÑA½Ì€´Ù¥‘•½1•¹Ñ¡M•½¹‘Ì€¬ÑÉ…¥¹AÉ½É…µ1•¹Ñ¡M•½¹‘Ì¤ì(€€€€€€€€€€€€€€€€€€€Ù¥‘•½MÑ…ÉÑA½Ì€ôÙ¥‘•½MÑ…ÉÑA½Ì€¼€ ¡‘½Õ‰±”¤¡É•½É‘¥¹…Ñ½È¤¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰M•ÑY¥‘•½MÑ…ÉÑA½Í¥Ñ¥½¸ˆ€ðð€¡Ù¥‘•½MÑ…ÉÑA½Ì€¨€ÄÀÀÀ¸À¤ì(€€€€€€€€€€€€€€€€€€€Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÍ•ÑA½Í¥Ñ¥½¸¡Ù¥‘•½MÑ…ÉÑA½Ì€¨€ÄÀÀÀ¸À¤ì(€€€€€€€€€€€€€€€€€€€Ù¥‘•½5ÕÍÑ	•I•Í•Ð€ô™…±Í”ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô(€€€€€€€€€€€€¼¼Y¥‘•¼¥ÌÍÑ…ÉÑ•¹½Ü°…±Õ±…Ñ”…¹Í•ÐÑ¡”I…Ñ”(€€€€€€€€€€€¥˜€ …Ù¥‘•½5ÕÍÑ	•I•Í•Ð¤ì(€€€€€€€€€€€€€€€€¼¼…±Õ±…Ñ”…¹Í•ÐÑ¡”¹•ÜY¥‘•¼I…Ñ”(€€€€€€€€€€€€€€€‘½Õ‰±”É…Ñ”€ôÑÉ…¥¹AÉ½É…´´ùQ¥µ•I…Ñ•É½µA` (€€€€€€€€€€€€€€€€€€€€ ¡‘½Õ‰±”¥EQ¥µ” À°€À°€À¤¹µÍ•ÍQ¼¡Í½ÕÉ”¤¤€¼€ÄÀÀÀ¸À°Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì°(€€€€€€€€€€€€€€€€€€€‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ùÕÉÉ•¹ÑMÁ•• ¤¹…Ù•É…”ÕÌ ¤°É•½É‘¥¹…Ñ½È¤ì(€€€€€€€€€€€€€€€É…Ñ”€ôÉ…Ñ”€¼€ ¡‘½Õ‰±”¤¡É•½É‘¥¹…Ñ½È¤¤ì(€€€€€€€€€€€€€€€Í•ÑY¥‘•½I…Ñ”¡É…Ñ”¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Ù¥‘•½5ÕÍÑ	•I•Í•Ð€ôQÉÕ”ˆì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰Ù¥‘•½Q¥µ•MÑ…µÁM•½¹‘Ì€ô€Àˆì(€€€€€€€ô(€€€ô((€€€¥˜€ …Ù¥‘•½Y¥Í¥‰±” ¤¤ì(€€€€€€€€¼¼Í•ÐÑ¡”µ…á¥µÕ´MÁ••Ñ¡…ÐÑ¡”Á±…å•È…¸É•…¡•‰…Í•½¸Ñ¡”Y¥‘•¼ÍÁ••¸(€€€€€€€€¼¼]¡•¸Y¥‘•¼¥Ì¹½Ð‘¥ÍÁ±…å•€¡½È¹½Ð‘¥ÍÁ±…å•…¹ä±½¹•È¤É•µ½Ù”Ñ¡”1¥µ¥Ð(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôô	%-¤ì(€€€€€€€€€€€‰¥­”€©‘•Ø€ô€¡‰¥­”€¨¥‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤ì(€€€€€€€€€€€‘•Ø´ùÍ•ÑMÁ••‘1¥µ¥Ð À¤ì(€€€€€€€ô(€€€€€€€€¼¼AÉ•Á…É”™½È„Á½ÍÍ¥‰±”Y¥‘•¼Á±…ä¸M•ÐÑ¡”MÑ…ÉÐA½Í¥Ñ¥½¸Ñ¼€Ä…¹„I…Ñ”Í¼±½ÜÑ¡…Ð½¹±ä„™•Ü™É…µ•Ì(€€€€€€€€¼¼…É”Á±…å•(€€€€€€€Í•ÑY¥‘•½A½Í¥Ñ¥½¸ Ä¤ì(€€€€€€€Í•ÑY¥‘•½I…Ñ” À¸ÀÄ¤ì(€€€€€€€Ù¥‘•½5ÕÍÑ	•I•Í•Ð€ôÑÉÕ”ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÙ¥‘•½M••­A½Í¥Ñ¥½¸¡¥¹ÐµÌ¤ì(€€€E=‰©•Ð€©É½½Ñ=‰©•Ð€ô•¹¥¹”´ùÉ½½Ñ=‰©•ÑÌ ¤¹½¹ÍÑ¥ÉÍÐ ¤ì(€€€…ÕÑ¼€©Ù¥‘•½A±…å‰…­!…±˜€ôÉ½½Ñ=‰©•Ð´ù™¥¹‘¡¥±ñE=‰©•Ð€¨ø¡EMÑÉ¥¹1¥Ñ•É…° ‰Ù¥‘•½Á±…å‰…­¡…±˜ˆ¤¤ì(€€€…ÕÑ¼Ù¥‘•½A±…å‰…­!…±™A±…å•È€ôÅÙ…É¥…¹Ñ}…ÍÐñE5•‘¥…A±…å•È€¨ø¡Ù¥‘•½A±…å‰…­!…±˜´ùÁÉ½Á•ÉÑä ‰µ•‘¥…=‰©•Ðˆ¤¤ì(€€€Ù¥‘•½A±…å‰…­!…±™A±…å•È´ùÍ•ÑA½Í¥Ñ¥½¸¡µÌ¤ì)ô((¼¼€ôôôôôôôôôô%¹Ñ•ÉÙ…±Ì¹¥Ô%µÁ±•µ•¹Ñ…Ñ¥½¸€ôôôôôôôôôô((¥™¹‘•˜%9QIY1M%U}1%9Q}%(‘•™¥¹”%9QIY1M%U}1%9Q}%€‰e=UI}1%9Q}%ˆ(ÁÉ…µ„µ•ÍÍ…” ‰%9%9QIY1M%U}1%9Q}%„„„ˆ¤(•¹‘¥˜(‘•™¥¹”%9QIY1M%U}1%9Q}%}LMQI%9%d¡%9QIY1M%U}1%9Q}%¤((¥™¹‘•˜%9QIY1M%U}1%9Q}MIP(‘•™¥¹”%9QIY1M%U}1%9Q}MIP€‰e=UI}1%9Q}MIPˆ(ÁÉ…µ„µ•ÍÍ…” ‰%9%9QIY1M%U}1%9Q}MIP„„„ˆ¤(•¹‘¥˜(‘•™¥¹”%9QIY1M%U}1%9Q}MIQ}LMQI%9%d¡%9QIY1M%U}1%9Q}MIP¤()ÍÑ…Ñ¥ŒEMÑÉ¥¹œ¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡½¹ÍÐEMÑÉ¥¹œ€™Ù…±Õ”¤ì(€€€EMÑÉ¥¹œ¹½Éµ…±¥é•€ôÙ…±Õ”ì(€€€¥˜€¡¹½Éµ…±¥é•¹Í¥é” ¤€øô€È€˜˜¹½Éµ…±¥é•¹ÍÑ…ÉÑÍ]¥Ñ  pˆœ¤€˜˜¹½Éµ…±¥é•¹•¹‘Í]¥Ñ  pˆœ¤¤ì(€€€€€€€¹½Éµ…±¥é•€ô¹½Éµ…±¥é•¹µ¥ Ä°¹½Éµ…±¥é•¹Í¥é” ¤€´€È¤ì(€€€ô(€€€É•ÑÕÉ¸¹½Éµ…±¥é•ì)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}½¹¹•Ñ}±¥­• ¤ì(€€€E1½¥¹…Ñ•½ÉäèéÍ•Ñ¥±Ñ•ÉIÕ±•Ì¡EMÑÉ¥¹1¥Ñ•É…° ‰ÅÐ¹¹•ÑÝ½É­…ÕÑ ¸¨õÑÉÕ”ˆ¤¤ì((€€€€¼¼UÍ”=ÕÑ ™±½Ü(€€€E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Ü€©½…ÕÑ €ô¥¹Ñ•ÉÙ…±Í¥Õ}½¹¹•Ð ¤ì(€€€¥˜€¡½…ÕÑ ¤ì(€€€€€€€½¹¹•Ð¡½…ÕÑ °€™E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½ÜèéÉ…¹Ñ•°(€€€€€€€€€€€€€€€Ñ¡¥Ì°€™¡½µ•™½É´èé½¹%¹Ñ•ÉÙ…±Í%UÉ…¹Ñ•°EÐèéU¹¥ÅÕ•½¹¹•Ñ¥½¸¤ì(€€€€€€€½¹¹•Ð¡½…ÕÑ °€™E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Üèé…ÕÑ¡½É¥é•]¥Ñ¡	É½ÝÍ•È°(€€€€€€€€€€€€€€€Ñ¡¥Ì°€™¡½µ•™½É´èé½¹%¹Ñ•ÉÙ…±Í%UÕÑ¡½É¥é•]¥Ñ¡	É½ÝÍ•È°EÐèéU¹¥ÅÕ•½¹¹•Ñ¥½¸¤ì(€€€€€€€½…ÕÑ ´ùÉ…¹Ð ¤ì(€€€ô)ô()E=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Ü€©¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}½¹¹•Ð ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì((€€€¥˜€ …Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ô…±É•…‘ä…ÕÑ¡•¹Ñ¥…Ñ•ˆì(€€€€€€€Í•Ñ•¹•É…±A½ÁÕÁY¥Í¥‰±”¡ÑÉÕ”¤ì(€€€€€€€É•ÑÕÉ¸¹Õ±±ÁÑÈì(€€€ô((€€€¥˜€ …¥¹Ñ•ÉÙ…±Í¥Ô¤ì(€€€€€€€€¼¼É•…Ñ”E9•ÑÝ½É­•ÍÍ5…¹…•È±¥­”MÑÉ…Ù„‘½•Ì€´¹••‘•™½ÈÁÉ½Á•ÈMM0½Q1L¥¹¥Ñ¥…±¥é…Ñ¥½¸(€€€€€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤ì(€€€€€€€€€€€‘•±•Ñ”¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•Èì(€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹Õ±±ÁÑÈì(€€€€€€€ô(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì((€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô€ô¹•ÜE=ÕÑ ÉÕÑ¡½É¥é…Ñ¥½¹½‘•±½Ü¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È°Ñ¡¥Ì¤ì((€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•ÑÕÑ¡½É¥é…Ñ¥½¹UÉ°¡EUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½½…ÕÑ ½…ÕÑ¡½É¥é”ˆ¤¤¤ì(€€€€€€€€¼¼½¸ÐÍ•ÐÑ½­•¸UI0€´Ý”¡…¹‘±”Ñ½­•¸•á¡…¹”µ…¹Õ…±±ä¥¸…±±‰…­I••¥Ù•‘%¹Ñ•ÉÙ…±Í%T(€€€€€€€€¼¼‰•…ÕÍ”EÐÌ…ÕÑ½µ…Ñ¥Œ™±½Ü‘½•Í¸ÐÝ½É¬½ÉÉ•Ñ±äÝ¥Ñ %¹Ñ•ÉÙ…±Ì¹¥ÔA$(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•Ñ•ÍÍQ½­•¹UÉ°¡EUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½…Á¤½½…ÕÑ ½Ñ½­•¸ˆ¤¤¤ì((€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•Ñ±¥•¹Ñ%‘•¹Ñ¥™¥•È¡¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡EMÑÉ¥¹1¥Ñ•É…°¡%9QIY1M%U}1%9Q}%}L¤¤¤ì(¥™‘•˜%9QIY1M%U}1%9Q}MIQ}L(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•Ñ±¥•¹Ñ%‘•¹Ñ¥™¥•ÉM¡…É•‘-•ä¡¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡EMÑÉ¥¹1¥Ñ•É…°¡%9QIY1M%U}1%9Q}MIQ}L¤¤¤ì(•¹‘¥˜(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•ÑM½Á”¡EMÑÉ¥¹1¥Ñ•É…° ‰Q%Y%Qdé]I%Q±19HéIˆ¤¤ì((€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•Ñ5½‘¥™åA…É…µ•Ñ•ÉÍÕ¹Ñ¥½¸ (€€€€€€€€€€€‰Õ¥±‘5½‘¥™åA…É…µ•Ñ•ÉÍÕ¹Ñ¥½¸¡EUÉ°¡E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤°EUÉ°¡E1…Ñ¥¸ÅMÑÉ¥¹œ ˆˆ¤¤¤(€€€€€€€€¤ì((€€€€€€€¥˜€ …¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È¤ì(€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È€ô¹•ÜE=ÕÑ¡!ÑÑÁM•ÉÙ•ÉI•Á±å!…¹‘±•È¡E!½ÍÑ‘‘É•ÍÌ¡EMÑÉ¥¹1¥Ñ•É…° ˆÄÈÜ¸À¸À¸Äˆ¤¤°€àÐàÔ°Ñ¡¥Ì¤ì(€€€€€€€€€€€½¹¹•Ð¡¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È°€™E=ÕÑ¡!ÑÑÁM•ÉÙ•ÉI•Á±å!…¹‘±•ÈèéÉ•Á±å…Ñ…I••¥Ù•°(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì°€™¡½µ•™½É´èéÉ•Á±å…Ñ…I••¥Ù•‘%¹Ñ•ÉÙ…±Í%T¤ì(€€€€€€€€€€€½¹¹•Ð¡¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È°€™E=ÕÑ¡!ÑÑÁM•ÉÙ•ÉI•Á±å!…¹‘±•Èèé…±±‰…­I••¥Ù•°(€€€€€€€€€€€€€€€€€€€Ñ¡¥Ì°€™¡½µ•™½É´èé…±±‰…­I••¥Ù•‘%¹Ñ•ÉÙ…±Í%T¤ì(€€€€€€€ô(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Ô´ùÍ•ÑI•Á±å!…¹‘±•È¡¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È¤ì(€€€ô((€€€É•ÑÕÉ¸¥¹Ñ•ÉÙ…±Í¥Ôì)ô()Ù½¥¡½µ•™½É´èé½¹%¹Ñ•ÉÙ…±Í%UÉ…¹Ñ• ¤ì(€€€¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡]•‰Y¥Í¥‰±”€ô™…±Í”ì(€€€¥¹Ñ•ÉÙ…±Í¥Õ]•‰Y¥Í¥‰±•¡…¹•¡¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡]•‰Y¥Í¥‰±”¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°¥¹Ñ•ÉÙ…±Í¥Ô´ùÑ½­•¸ ¤¤ì(€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸°¥¹Ñ•ÉÙ…±Í¥Ô´ùÉ•™É•Í¡Q½­•¸ ¤¤ì((€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ô…ÕÑ¡•¹Ñ¥…Ñ•ÍÕ•ÍÍ™Õ±±äˆì((€€€€¼¼QÉäÑ¼•áÑÉ…Ð…Ñ¡±•Ñ”%™É½´Ñ½­•¸É•ÍÁ½¹Í”(€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ôÅ½‰©•Ñ}…ÍÐñE9•ÑÝ½É­I•Á±ä¨ø¡Í•¹‘•È ¤¤ì(€€€¥˜€¡É•Á±ä¤ì(€€€€€€€E	åÑ•ÉÉ…ä‘…Ñ„€ôÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€€€€€E)Í½¹½Õµ•¹Ð©Í½¸€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡‘…Ñ„¤ì(€€€€€€€E)Í½¹=‰©•Ð½‰¨€ô©Í½¸¹½‰©•Ð ¤ì((€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰…Ñ¡±•Ñ”ˆ¤¤ì(€€€€€€€€€€€E)Í½¹=‰©•Ð…Ñ¡±•Ñ”€ô½‰©l‰…Ñ¡±•Ñ”‰t¹Ñ½=‰©•Ð ¤ì(€€€€€€€€€€€EMÑÉ¥¹œ…Ñ¡±•Ñ•%€ô…Ñ¡±•Ñ•l‰¥‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥°…Ñ¡±•Ñ•%¤ì(€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥ÕÑ¡±•Ñ•%€ô…Ñ¡±•Ñ•%ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ô…Ñ¡±•Ñ”%èˆ€ðð…Ñ¡±•Ñ•%ì(€€€€€€€ô(€€€ô((€€€Í•Ñ•¹•É…±A½ÁÕÁY¥Í¥‰±”¡ÑÉÕ”¤ì)ô()Ù½¥¡½µ•™½É´èé½¹%¹Ñ•ÉÙ…±Í%UÕÑ¡½É¥é•]¥Ñ¡	É½ÝÍ•È¡½¹ÍÐEUÉ°€™ÕÉ°¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€‰½½°ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È€ô(€€€€€€€Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹ÌèéÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È¤(€€€€€€€€€€€€¹Ñ½	½½° ¤ì(¥˜‘•™¥¹•¡E}=M}]%8¤ñð€¡‘•™¥¹•¡E}=M}5¤€˜˜€…‘•™¥¹•¡E}=M}%=L¤¤(€€€ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È€ôÑÉÕ”ì(•¹‘¥˜(€€€¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡UÉ°€ôÕÉ°¹Ñ½MÑÉ¥¹œ ¤ì(€€€•µ¥Ð¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡UÉ±¡…¹•¡¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡UÉ°¤ì((€€€¥˜€¡ÍÑÉ…Ù…}…ÕÑ¡}•áÑ•É¹…±}Ý•‰‰É½ÝÍ•È¤(€€€€€€€E•Í­Ñ½ÁM•ÉÙ¥•Ìèé½Á•¹UÉ°¡ÕÉ°¤ì(€€€•±Í”ì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡]•‰Y¥Í¥‰±”€ôÑÉÕ”ì(€€€€€€€•µ¥Ð¥¹Ñ•ÉÙ…±Í¥Õ]•‰Y¥Í¥‰±•¡…¹•¡¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡]•‰Y¥Í¥‰±”¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé…±±‰…­I••¥Ù•‘%¹Ñ•ÉÙ…±Í%T¡½¹ÍÐEY…É¥…¹Ñ5…À€™Ù…±Õ•Ì¤ì(€€€¥˜€¡Ù…±Õ•Ì¹½¹Ñ…¥¹Ì ‰½‘”ˆ¤¤ì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡½‘”€ôÙ…±Õ•Ì¹Ù…±Õ” ‰½‘”ˆ¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÕÑ¡½É¥é…Ñ¥½¸½‘”É••¥Ù•ˆì((€€€€€€€½¹ÍÐEMÑÉ¥¹œ¥¹Ñ•ÉÙ…±Í±¥•¹Ñ%€ô¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡EMÑÉ¥¹1¥Ñ•É…°¡%9QIY1M%U}1%9Q}%}L¤¤ì(€€€€€€€½¹ÍÐEMÑÉ¥¹œ¥¹Ñ•ÉÙ…±Í±¥•¹ÑM•É•Ð€ô¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡EMÑÉ¥¹1¥Ñ•É…°¡%9QIY1M%U}1%9Q}MIQ}L¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè=ÕÑ ±¥•¹Ð‘¥…¹½ÍÑ¥Ìˆ(€€€€€€€€€€€€€€€€€ðð€‰±¥•¹Ñ}¥ôˆ€ðð¥¹Ñ•ÉÙ…±Í±¥•¹Ñ%(€€€€€€€€€€€€€€€€€ðð€‰Í•É•Ñ}±•¹Ñ ôˆ€ðð¥¹Ñ•ÉÙ…±Í±¥•¹ÑM•É•Ð¹±•¹Ñ  ¤(€€€€€€€€€€€€€€€€€ðð€‰±¥•¹Ñ}¥‘}¥Í}‘•™…Õ±Ðôˆ€ðð€¡¥¹Ñ•ÉÙ…±Í±¥•¹Ñ%€ôôEMÑÉ¥¹1¥Ñ•É…° ‰e=UI}1%9Q}%ˆ¤¤(€€€€€€€€€€€€€€€€€ðð€‰Í•É•Ñ}¥Í}‘•™…Õ±Ðôˆ€ðð€¡¥¹Ñ•ÉÙ…±Í±¥•¹ÑM•É•Ð€ôôEMÑÉ¥¹1¥Ñ•É…° ‰e=UI}1%9Q}MIPˆ¤¤ì((€€€€€€€€¼¼¼µ…¹Õ…°Ñ½­•¸•á¡…¹”±¥­”MÑÉ…Ù„‘½•Ì¥¸É•Á±å…Ñ…I••¥Ù•(€€€€€€€€¼¼UÍ”Ñ¡”•á¥ÍÑ¥¹œ¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€¡…±É•…‘äÉ•…Ñ•Ý¥Ñ MM0½¹™¥ÕÉ•¤(€€€€€€€EMÑÉ¥¹œÕÉ±ÍÑÈ€ôEMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½…Á¤½½…ÕÑ ½Ñ½­•¸ˆ¤ì((¥™¹‘•˜MQI%9%d(‘•™¥¹”}MQH¡à¤€à(‘•™¥¹”MQI%9%d¡à¤}MQH¡à¤(•¹‘¥˜((€€€€€€€EUÉ±EÕ•ÉäÁ…É…µÌì(€€€€€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}¥ˆ¤°¥¹Ñ•ÉÙ…±Í±¥•¹Ñ%¤ì(¥™‘•˜%9QIY1M%U}1%9Q}MIQ}L(€€€€€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}Í•É•Ðˆ¤°¥¹Ñ•ÉÙ…±Í±¥•¹ÑM•É•Ð¤ì(•¹‘¥˜(€€€€€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰½‘”ˆ¤°¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡½‘”¤ì(€€€€€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰É…¹Ñ}ÑåÁ”ˆ¤°EMÑÉ¥¹1¥Ñ•É…° ‰…ÕÑ¡½É¥é…Ñ¥½¹}½‘”ˆ¤¤ì((€€€€€€€€¼¼áÁ±¥¥ÐÉ•‘¥É•Ñ}ÕÉ¤É•ÅÕ¥É•‰ä%¹Ñ•ÉÙ…±Ì¹¥ÔÑ½­•¸•¹‘Á½¥¹Ð(€€€€€€€½¹ÍÐEUÉ°É•‘¥É•ÑUÉ¤€ô¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È€ü¥¹Ñ•ÉÙ…±Í¥ÕI•Á±å!…¹‘±•È´ù…±±‰…¬ ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€èEUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÀè¼¼ÄÈÜ¸À¸À¸ÄèàÐàÔ¼ˆ¤¤ì(€€€€€€€Á…É…µÌ¹…‘‘EÕ•Éå%Ñ•´¡EMÑÉ¥¹1¥Ñ•É…° ‰É•‘¥É•Ñ}ÕÉ¤ˆ¤°É•‘¥É•ÑUÉ¤¹Ñ½MÑÉ¥¹œ ¤¤ì((€€€€€€€E	åÑ•ÉÉ…ä‘…Ñ„€ôÁ…É…µÌ¹ÅÕ•Éä¡EUÉ°èéÕ±±å¹½‘•¤¹Ñ½UÑ˜à ¤ì(€€€€€€€EUÉ°ÕÉ°¡ÕÉ±ÍÑÈ¤ì(€€€€€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ¡ÕÉ°¤ì(€€€€€€€É•ÅÕ•ÍÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹ÑQåÁ•!•…‘•È°EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½àµÝÝÜµ™½É´µÕÉ±•¹½‘•ˆ¤¤ì((€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèM•¹‘¥¹œÑ½­•¸•á¡…¹”É•ÅÕ•ÍÐˆì((€€€€€€€€¼¼UÍ”•á¥ÍÑ¥¹œ¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•ÈÝ¡¥ ¥Ì…±É•…‘ä½¹™¥ÕÉ•Ý¥Ñ MM0½Q1L(€€€€€€€¥˜€ …¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤ì(€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€€€€€ô(€€€€€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ô¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È´ùÁ½ÍÐ¡É•ÅÕ•ÍÐ°‘…Ñ„¤ì((€€€€€€€€¼¼!…¹‘±”MM0•ÉÉ½ÉÌ€´¥¹½É”Ñ¡•´±¥­”MÑÉ…Ù„‘½•Ì(€€€€€€€½¹¹•Ð¡É•Á±ä°€™E9•ÑÝ½É­I•Á±äèéÍÍ±ÉÉ½ÉÌ°Ñ¡¥Ì°mÉ•Á±åt¡½¹ÍÐE1¥ÍÐñEMÍ±ÉÉ½Èø€™•ÉÉ½ÉÌ¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèMM0•ÉÉ½ÉÌ€´¥¹½É¥¹œèˆ€ðð•ÉÉ½ÉÌ¹Í¥é” ¤€ðð€‰•ÉÉ½È¡Ì¤ˆì(€€€€€€€€€€€É•Á±ä´ù¥¹½É•MÍ±ÉÉ½ÉÌ ¤ì(€€€€€€€ô¤ì((€€€€€€€½¹¹•Ð¡É•Á±ä°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°Ñ¡¥Ì°mÑ¡¥Ì°É•Á±åt ¤ì(€€€€€€€€€€€E	åÑ•ÉÉ…äÉ•ÍÁ½¹Í”€ôÉ•Á±ä´ùÉ•…‘±° ¤ì((€€€€€€€€€€€¥˜€¡É•Á±ä´ù•ÉÉ½È ¤€„ôE9•ÑÝ½É­I•Á±äèé9½ÉÉ½È¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9•ÑÝ½É¬•ÉÉ½Èèˆ€ððÉ•Á±ä´ù•ÉÉ½È ¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÉÉ½ÈÍÑÉ¥¹œèˆ€ððÉ•Á±ä´ù•ÉÉ½ÉMÑÉ¥¹œ ¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè!QQ@ÍÑ…ÑÕÌèˆ€ððÉ•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÉÉ½ÈÉ•ÍÁ½¹Í”‰½‘äèˆ€ððEMÑÉ¥¹œèé™É½µUÑ˜à¡É•ÍÁ½¹Í”¤ì(€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÕÑ¡•¹Ñ¥…Ñ¥½¸™…¥±•ˆ¤¤ì(€€€€€€€€€€€€€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì(€€€€€€€€€€€€€€€É•ÑÕÉ¸ì(€€€€€€€€€€€ô((€€€€€€€€€€€¥¹ÐÍÑ…ÑÕÍ½‘”€ôÉ•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèQ½­•¸•á¡…¹”ÍÑ…ÑÕÌ½‘”èˆ€ððÍÑ…ÑÕÍ½‘”ì((€€€€€€€€€€€¥˜€¡ÍÑ…ÑÕÍ½‘”€ôô€ÈÀÀ¤ì(€€€€€€€€€€€€€€€E)Í½¹½Õµ•¹Ð©Í½¹I•ÍÁ½¹Í”€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡É•ÍÁ½¹Í”¤ì(€€€€€€€€€€€€€€€E)Í½¹=‰©•Ð½‰¨€ô©Í½¹I•ÍÁ½¹Í”¹½‰©•Ð ¤ì((€€€€€€€€€€€€€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€€€€€€€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰…•ÍÍ}Ñ½­•¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œ…•ÍÍQ½­•¸€ô½‰©l‰…•ÍÍ}Ñ½­•¸‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°…•ÍÍQ½­•¸¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè•ÍÌÑ½­•¸Í…Ù•ˆì((€€€€€€€€€€€€€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰É•™É•Í¡}Ñ½­•¸ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œÉ•™É•Í¡Q½­•¸€ô½‰©l‰É•™É•Í¡}Ñ½­•¸‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸°É•™É•Í¡Q½­•¸¤ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèI•™É•Í Ñ½­•¸Í…Ù•ˆì(€€€€€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰…Ñ¡±•Ñ”ˆ¤¤ì(€€€€€€€€€€€€€€€€€€€€€€€E)Í½¹=‰©•Ð…Ñ¡±•Ñ”€ô½‰©l‰…Ñ¡±•Ñ”‰t¹Ñ½=‰©•Ð ¤ì(€€€€€€€€€€€€€€€€€€€€€€€EMÑÉ¥¹œ…Ñ¡±•Ñ•%€ô…Ñ¡±•Ñ•l‰¥‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€€€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥°…Ñ¡±•Ñ•%¤ì(€€€€€€€€€€€€€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥ÕÑ¡±•Ñ•%€ô…Ñ¡±•Ñ•%ì(€€€€€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÑ¡±•Ñ”%Í…Ù•ˆì(€€€€€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€€€€€€¼¼±½Í”]•‰Y¥•Ü…¹Í¡½ÜÍÕ•ÍÌÁ½ÁÕÀ(€€€€€€€€€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡]•‰Y¥Í¥‰±”€ô™…±Í”ì(€€€€€€€€€€€€€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ]•‰Y¥Í¥‰±•¡…¹•¡¥¹Ñ•ÉÙ…±Í¥ÕÕÑ¡]•‰Y¥Í¥‰±”¤ì(€€€€€€€€€€€€€€€€€€€Í•Ñ•¹•É…±A½ÁÕÁY¥Í¥‰±”¡ÑÉÕ”¤ì((€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÕÑ¡•¹Ñ¥…Ñ¥½¸½µÁ±•Ñ•ÍÕ•ÍÍ™Õ±±äˆì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼…•ÍÍ}Ñ½­•¸¥¸É•ÍÁ½¹Í”ˆì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÕÑ¡•¹Ñ¥…Ñ¥½¸™…¥±•ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèQ½­•¸•á¡…¹”™…¥±•Ý¥Ñ ÍÑ…ÑÕÌˆ€ððÍÑ…ÑÕÍ½‘”ì(€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÉÉ½È€”Äˆ¤¹…Éœ¡ÍÑ…ÑÕÍ½‘”¤¤ì(€€€€€€€€€€€ô((€€€€€€€€€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì(€€€€€€€ô¤ì(€€€ô((€€€¥˜€¡Ù…±Õ•Ì¹½¹Ñ…¥¹Ì ‰•ÉÉ½Èˆ¤¤ì(€€€€€€€EMÑÉ¥¹œ•ÉÉ½È€ôÙ…±Õ•Ì¹Ù…±Õ” ‰•ÉÉ½Èˆ¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€EMÑÉ¥¹œ•ÉÉ½É•ÍŒ€ôÙ…±Õ•Ì¹Ù…±Õ” ‰•ÉÉ½É}‘•ÍÉ¥ÁÑ¥½¸ˆ¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè=ÕÑ •ÉÉ½È½ÕÉÉ•ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥Ô•ÉÉ½Èè€”Äˆ¤¹…Éœ¡•ÉÉ½È¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èéÉ•Á±å…Ñ…I••¥Ù•‘%¹Ñ•ÉÙ…±Í%T¡½¹ÍÐE	åÑ•ÉÉ…ä€™Ø¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÉ•Á±å…Ñ…I••¥Ù•ˆì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€E)Í½¹½Õµ•¹Ð©Í½¹I•ÍÁ½¹Í”€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡Ø¤ì(€€€E)Í½¹=‰©•Ð½‰¨€ô©Í½¹I•ÍÁ½¹Í”¹½‰©•Ð ¤ì((€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰…•ÍÍ}Ñ½­•¸ˆ¤¤ì(€€€€€€€EMÑÉ¥¹œ…•ÍÍQ½­•¸€ô½‰©l‰…•ÍÍ}Ñ½­•¸‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°…•ÍÍQ½­•¸¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè•ÍÌÑ½­•¸Í…Ù•ˆì((€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰É•™É•Í¡}Ñ½­•¸ˆ¤¤ì(€€€€€€€€€€€EMÑÉ¥¹œÉ•™É•Í¡Q½­•¸€ô½‰©l‰É•™É•Í¡}Ñ½­•¸‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸°É•™É•Í¡Q½­•¸¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèI•™É•Í Ñ½­•¸Í…Ù•ˆì(€€€€€€€ô((€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰…Ñ¡±•Ñ”ˆ¤¤ì(€€€€€€€€€€€E)Í½¹=‰©•Ð…Ñ¡±•Ñ”€ô½‰©l‰…Ñ¡±•Ñ”‰t¹Ñ½=‰©•Ð ¤ì(€€€€€€€€€€€EMÑÉ¥¹œ…Ñ¡±•Ñ•%€ô…Ñ¡±•Ñ•l‰¥‰t¹Ñ½MÑÉ¥¹œ ¤ì(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥°…Ñ¡±•Ñ•%¤ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÑ¡±•Ñ”%Í…Ù•èˆ€ðð…Ñ¡±•Ñ•%ì(€€€€€€€ô(€€€ô)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì((€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰9¼%¹Ñ•ÉÙ…±Ì¹¥ÔÉ•™É•Í Ñ½­•¸…Ù…¥±…‰±”ˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ¡EUÉ°¡EMÑÉ¥¹1¥Ñ•É…° ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½…Á¤½½…ÕÑ ½Ñ½­•¸ˆ¤¤¤ì(€€€É•ÅÕ•ÍÐ¹Í•ÑI…Ý!•…‘•È ‰½¹Ñ•¹ÐµQåÁ”ˆ°€‰…ÁÁ±¥…Ñ¥½¸½àµÝÝÜµ™½É´µÕÉ±•¹½‘•ˆ¤ì((€€€½¹ÍÐEMÑÉ¥¹œ¥¹Ñ•ÉÙ…±Í±¥•¹Ñ%€ô¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡EMÑÉ¥¹1¥Ñ•É…°¡%9QIY1M%U}1%9Q}%}L¤¤ì(€€€½¹ÍÐEMÑÉ¥¹œ¥¹Ñ•ÉÙ…±Í±¥•¹ÑM•É•Ð€ô¹½Éµ…±¥é•=ÕÑ¡5…É½Y…±Õ”¡EMÑÉ¥¹1¥Ñ•É…°¡%9QIY1M%U}1%9Q}MIQ}L¤¤ì((€€€EMÑÉ¥¹œ‘…Ñ„ì(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ‰±¥•¹Ñ}¥ôˆ¤€¬¥¹Ñ•ÉÙ…±Í±¥•¹Ñ%ì(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ˆ™±¥•¹Ñ}Í•É•Ðôˆ¤€¬¥¹Ñ•ÉÙ…±Í±¥•¹ÑM•É•Ðì(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ˆ™É•™É•Í¡}Ñ½­•¸ôˆ¤€¬Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€‘…Ñ„€¬ôEMÑÉ¥¹1¥Ñ•É…° ˆ™É…¹Ñ}ÑåÁ”õÉ•™É•Í¡}Ñ½­•¸ˆ¤ì((€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤ì(€€€€€€€‘•±•Ñ”¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•Èì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹Õ±±ÁÑÈì(€€€ô(€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ô¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È´ùÁ½ÍÐ¡É•ÅÕ•ÍÐ°‘…Ñ„¹Ñ½1…Ñ¥¸Ä ¤¤ì((€€€EÙ•¹Ñ1½½À±½½Àì(€€€½¹¹•Ð¡É•Á±ä°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°€™±½½À°€™EÙ•¹Ñ1½½ÀèéÅÕ¥Ð¤ì(€€€±½½À¹•á•Œ ¤ì((€€€E	åÑ•ÉÉ…äÉ•ÍÁ½¹Í”€ôÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€E)Í½¹½Õµ•¹Ð©Í½¹I•ÍÁ½¹Í”€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡É•ÍÁ½¹Í”¤ì(€€€E)Í½¹=‰©•Ð½‰¨€ô©Í½¹I•ÍÁ½¹Í”¹½‰©•Ð ¤ì((€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰…•ÍÍ}Ñ½­•¸ˆ¤¤ì(€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸°½‰©l‰…•ÍÍ}Ñ½­•¸‰t¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€¥˜€¡½‰¨¹½¹Ñ…¥¹Ì ‰É•™É•Í¡}Ñ½­•¸ˆ¤¤ì(€€€€€€€€€€€Í•ÑÑ¥¹Ì¹Í•ÑY…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸°½‰©l‰É•™É•Í¡}Ñ½­•¸‰t¹Ñ½MÑÉ¥¹œ ¤¤ì(€€€€€€€ô(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÑ½­•¸É•™É•Í¡•ÍÕ•ÍÍ™Õ±±äˆì(€€€ô•±Í”ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÉ•™É•Í !QQ@ÍÑ…ÑÕÌèˆ(€€€€€€€€€€€€€€€€€ððÉ•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÉ•™É•Í •ÉÉ½ÈÍÑÉ¥¹œèˆ€ððÉ•Á±ä´ù•ÉÉ½ÉMÑÉ¥¹œ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÉ•™É•Í É•ÍÁ½¹Í”‰½‘äèˆ€ððEMÑÉ¥¹œèé™É½µUÑ˜à¡É•ÍÁ½¹Í”¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÑ½­•¸É•™É•Í ™…¥±•ˆì(€€€ô)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}™¥±•}ÁÉ•Á…É” ¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…ÁÉ•Á…É”èˆ€ðð±…ÍÑ¥Ñ¥±•M…Ù•ì(€€€E¥±”˜¡±…ÍÑ¥Ñ¥±•M…Ù•¤ì(€€€¥˜€ …˜¹½Á•¸¡E¥±”èé=Á•¹5½‘•±…œèéI•…‘=¹±ä¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰…¥±•Ñ¼½Á•¸%P™¥±”™½È%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…ˆì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E	åÑ•ÉÉ…ä™¥Ñ™¥±”€ô˜¹É•…‘±° ¤ì(€€€˜¹±½Í” ¤ì((€€€¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}™¥±”¡™¥Ñ™¥±”°±…ÍÑ¥Ñ¥±•M…Ù•¤ì)ô()‰½½°¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}ÕÁ±½…‘}™¥±”¡½¹ÍÐE	åÑ•ÉÉ…ä€™‘…Ñ„°½¹ÍÐEMÑÉ¥¹œ€™É•µ½Ñ•¹…µ”¤ì(€€€¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸ ¤ì((€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œÑ½­•¸€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€EMÑÉ¥¹œ…Ñ¡±•Ñ•%€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€¥˜€¡Ñ½­•¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼…•ÍÌÑ½­•¸…Ù…¥±…‰±”ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9½Ð…ÕÑ¡•¹Ñ¥…Ñ•ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€¥˜€¡…Ñ¡±•Ñ•%¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼…Ñ¡±•Ñ”%…Ù…¥±…‰±”ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼…Ñ¡±•Ñ”%½¹™¥ÕÉ•ˆ¤¤ì(€€€€€€€É•ÑÕÉ¸™…±Í”ì(€€€ô((€€€EUÉ°ÕÉ°¡EMÑÉ¥¹œ ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½…Á¤½ØÄ½…Ñ¡±•Ñ”¼”Ä½…Ñ¥Ù¥Ñ¥•Ìˆ¤¹…Éœ¡…Ñ¡±•Ñ•%¤¤ì(€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ¡ÕÉ°¤ì(€€€É•ÅÕ•ÍÐ¹Í•ÑI…Ý!•…‘•È ‰ÕÑ¡½É¥é…Ñ¥½¸ˆ°EMÑÉ¥¹œ ‰	•…É•È€”Äˆ¤¹…Éœ¡Ñ½­•¸¤¹Ñ½UÑ˜à ¤¤ì((€€€EMÑÉ¥¹œ‰½Õ¹‘…Éä€ôEY…É¥…¹Ð¡EI…¹‘½µ•¹•É…Ñ½Èèé±½‰…° ¤´ù•¹•É…Ñ” ¤¤¹Ñ½MÑÉ¥¹œ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EI…¹‘½µ•¹•É…Ñ½Èèé±½‰…° ¤´ù•¹•É…Ñ” ¤¤¹Ñ½MÑÉ¥¹œ ¤€¬(€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EI…¹‘½µ•¹•É…Ñ½Èèé±½‰…° ¤´ù•¹•É…Ñ” ¤¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€E!ÑÑÁ5Õ±Ñ¥A…ÉÐ€©µÕ±Ñ¥A…ÉÐ€ô¹•ÜE!ÑÑÁ5Õ±Ñ¥A…ÉÐ¡E!ÑÑÁ5Õ±Ñ¥A…ÉÐèé½Éµ…Ñ…QåÁ”¤ì(€€€µÕ±Ñ¥A…ÉÐ´ùÍ•Ñ	½Õ¹‘…Éä¡‰½Õ¹‘…Éä¹Ñ½1…Ñ¥¸Ä ¤¤ì((€€€€¼¼	Õ¥±…Ñ¥Ù¥Ñä¹…µ”(€€€EMÑÉ¥¹œÁÉ•™¥à€ôEMÑÉ¥¹1¥Ñ•É…° ˆˆ¤ì(€€€¥˜€¡Í•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}‘…Ñ•}ÁÉ•™¥à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}‘…Ñ•}ÁÉ•™¥à¤¹Ñ½	½½° ¤¤ì(€€€€€€€ÁÉ•™¥à€ôE…Ñ”èéÕÉÉ•¹Ñ…Ñ” ¤¹Ñ½MÑÉ¥¹œ¡EÐèéQ•áÑ…Ñ”¤€¬€ˆ€ˆì(€€€ô((€€€EMÑÉ¥¹œ…Ñ¥Ù¥Ñå9…µ”ì(€€€¥˜€ …ÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÍÑÉ…Ù…A•±½Ñ½¹Ñ¥Ù¥Ñå9…µ”€¬EMÑÉ¥¹1¥Ñ•É…° ˆ€´€ˆ¤€¬ÍÑÉ…Ù…A•±½Ñ½¹%¹ÍÑÉÕÑ½É9…µ”ì(€€€ô•±Í”ì(€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôQI5%10¤ì(€€€€€€€€€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÁÉ•™¥à€¬EMÑÉ¥¹1¥Ñ•É…° ‰IÕ¸ˆ¤ì(€€€€€€€€€€€ô•±Í”¥˜€¡‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤€ôôI=]%9¤ì(€€€€€€€€€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÁÉ•™¥à€¬EMÑÉ¥¹1¥Ñ•É…° ‰I½Üˆ¤ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÁÉ•™¥à€¬EMÑÉ¥¹1¥Ñ•É…° ‰I¥‘”ˆ¤ì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€…Ñ¥Ù¥Ñå9…µ”€ôÁÉ•™¥à€¬ÕÁ±½…‘Ñ¥Ù¥Ñå1…‰•±É½µ¥Ñ¥±”¡É•µ½Ñ•¹…µ”¤ì(€€€€€€€ô(€€€ô((€€€EMÑÉ¥¹œÍÕ™™¥à€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}ÍÕ™™¥à°EiM•ÑÑ¥¹Ìèé‘•™…Õ±Ñ}¥¹Ñ•ÉÙ…±Í¥Õ}ÍÕ™™¥à¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€ …ÍÕ™™¥à¹¥ÍµÁÑä ¤¤ì(€€€€€€€…Ñ¥Ù¥Ñå9…µ”€¬ô€ˆ€ˆ€¬ÍÕ™™¥àì(€€€ô((€€€€¼¼‘…Ñ¥Ù¥Ñä¹…µ”(€€€¥˜€ ……Ñ¥Ù¥Ñå9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€E!ÑÑÁA…ÉÐ¹…µ•A…ÉÐì(€€€€€€€¹…µ•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰¹…µ•pˆˆ¤¤¤ì(€€€€€€€¹…µ•A…ÉÐ¹Í•Ñ	½‘ä¡…Ñ¥Ù¥Ñå9…µ”¹Ñ½UÑ˜à ¤¤ì(€€€€€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡¹…µ•A…ÉÐ¤ì(€€€ô((€€€€¼¼‘‘•ÍÉ¥ÁÑ¥½¸¥˜…Ù…¥±…‰±”(€€€¥˜€ ……Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€E!ÑÑÁA…ÉÐ‘•ÍA…ÉÐì(€€€€€€€‘•ÍA…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰‘•ÍÉ¥ÁÑ¥½¹pˆˆ¤¤¤ì(€€€€€€€‘•ÍA…ÉÐ¹Í•Ñ	½‘ä¡…Ñ¥Ù¥Ñå•ÍÉ¥ÁÑ¥½¸¹Ñ½UÑ˜à ¤¤ì(€€€€€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡‘•ÍA…ÉÐ¤ì(€€€ô((€€€€¼¼‘™¥±”(€€€EMÑÉ¥¹œ™¥±•¹…µ”€ôE¥±•%¹™¼¡É•µ½Ñ•¹…µ”¤¹™¥±•9…µ” ¤ì(€€€E!ÑÑÁA…ÉÐ™¥±•A…ÉÐì(€€€™¥±•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹ÑQåÁ•!•…‘•È°EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰…ÁÁ±¥…Ñ¥½¸½½Ñ•ÐµÍÑÉ•…´ˆ¤¤¤ì(€€€™¥±•A…ÉÐ¹Í•Ñ!•…‘•È¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé½¹Ñ•¹Ñ¥ÍÁ½Í¥Ñ¥½¹!•…‘•È°(€€€€€€€€€€€€€€€€€€€€€EY…É¥…¹Ð¡EMÑÉ¥¹1¥Ñ•É…° ‰™½É´µ‘…Ñ„ì¹…µ”õp‰™¥±•pˆì™¥±•¹…µ”õpˆˆ¤€¬™¥±•¹…µ”€¬EMÑÉ¥¹1¥Ñ•É…° ‰pˆˆ¤¤¤ì(€€€™¥±•A…ÉÐ¹Í•Ñ	½‘ä¡‘…Ñ„¤ì(€€€µÕ±Ñ¥A…ÉÐ´ù…ÁÁ•¹¡™¥±•A…ÉÐ¤ì((€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤ì(€€€€€€€‘•±•Ñ”¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•Èì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹Õ±±ÁÑÈì(€€€ô(€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€É•Á±å%¹Ñ•ÉÙ…±Í%T€ô¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È´ùÁ½ÍÐ¡É•ÅÕ•ÍÐ°µÕ±Ñ¥A…ÉÐ¤ì((€€€½¹¹•Ð¡É•Á±å%¹Ñ•ÉÙ…±Í%T°€™E9•ÑÝ½É­I•Á±äèéÕÁ±½…‘AÉ½É•ÍÌ°(€€€€€€€€€€€mt¡Å¥¹ÐØÐ‰åÑ•ÍM•¹Ð°Å¥¹ÐØÐ‰åÑ•ÍQ½Ñ…°¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…ÁÉ½É•ÍÌèˆ€ðð‰åÑ•ÍM•¹Ð€ðð€ˆ¼ˆ€ðð‰åÑ•ÍQ½Ñ…°ì(€€€€€€€€€€€ô¤ì((€€€½¹¹•Ð¡É•Á±å%¹Ñ•ÉÙ…±Í%T°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°(€€€€€€€€€€€Ñ¡¥Ì°€™¡½µ•™½É´èéÝÉ¥Ñ•¥±•½µÁ±•Ñ•‘%¹Ñ•ÉÙ…±Í%T¤ì(¥˜€¡EQ}YIM%=8€øôEQ}YIM%=9}!, Ô°€ÄÌ°€À¤¤(€€€½¹¹•Ð¡É•Á±å%¹Ñ•ÉÙ…±Í%T°€™E9•ÑÝ½É­I•Á±äèé•ÉÉ½É=ÕÉÉ•°(€€€€€€€€€€€Ñ¡¥Ì°€™¡½µ•™½É´èé•ÉÉ½É=ÕÉÉ•‘UÁ±½…‘%¹Ñ•ÉÙ…±Í%T¤ì(•¹‘¥˜((€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…ÍÑ…ÉÑ•€¡=ÕÑ ¤ˆì(€€€É•ÑÕÉ¸ÑÉÕ”ì)ô()Ù½¥¡½µ•™½É´èéÝÉ¥Ñ•¥±•½µÁ±•Ñ•‘%¹Ñ•ÉÙ…±Í%T ¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…½µÁ±•Ñ•„ˆì((€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ôÍÑ…Ñ¥}…ÍÐñE9•ÑÝ½É­I•Á±ä€¨ø¡E=‰©•ÐèéÍ•¹‘•È ¤¤ì(€€€E	åÑ•ÉÉ…äÉ•ÍÁ½¹Í”€ôÉ•Á±ä´ùÉ•…‘±° ¤ì((€€€¥¹ÐÍÑ…ÑÕÍ½‘”€ôÉ•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì(€€€¥˜€¡ÍÑ…ÑÕÍ½‘”€øô€ÈÀÀ€˜˜ÍÑ…ÑÕÍ½‘”€ð€ÌÀÀ¤ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…ÍÕ•ÍÍ™Õ°„ˆ¤¤ì(€€€ô•±Í”ì(€€€€€€€€¼¼-••ÀÑ¡”‘•‰Õœ±½œ¥¸¹±¥Í è¥Ð¥ÌÉ•…‰ä„¡Õµ…¸Ý¡•¸„ÕÍ•ÈÍ•¹‘Ì¥Ð€ ŒÔÄàà¤¸QÉ…¹Í±…Ñ”½¹±äÑ¡”Ñ½…ÍÐ¸(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…™…¥±•€¡!QQ@ˆ€ððÍÑ…ÑÕÍ½‘”€ðð€ˆ¤ˆ€ððÉ•ÍÁ½¹Í”ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…™…¥±•€¡!QQ@€”Ä¤ˆ¤¹…Éœ¡ÍÑ…ÑÕÍ½‘”¤¤ì(€€€ô((€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì)ô()Ù½¥¡½µ•™½É´èé•ÉÉ½É=ÕÉÉ•‘UÁ±½…‘%¹Ñ•ÉÙ…±Í%T¡E9•ÑÝ½É­I•Á±äèé9•ÑÝ½É­ÉÉ½È½‘”¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…•ÉÉ½È‘•Ñ…¥±Ìèˆì(€€€Å•‰Õœ ¤€ðð€‰ÉÉ½È½‘”èˆ€ðð½‘”ì((€€€¥˜€¡É•Á±å%¹Ñ•ÉÙ…±Í%T¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰ÉÉ½ÈÍÑÉ¥¹œèˆ€ððÉ•Á±å%¹Ñ•ÉÙ…±Í%T´ù•ÉÉ½ÉMÑÉ¥¹œ ¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰!QQ@ÍÑ…ÑÕÌ½‘”èˆ€ððÉ•Á±å%¹Ñ•ÉÙ…±Í%T´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì((€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…™…¥±•è€”Äˆ¤¹…Éœ¡É•Á±å%¹Ñ•ÉÙ…±Í%T´ù•ÉÉ½ÉMÑÉ¥¹œ ¤¤¤ì(€€€ô•±Í”ì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔÕÁ±½…™…¥±•ˆ¤¤ì(€€€ô)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}‘½Ý¹±½…‘}Ñ½‘…åÍ}Ý½É­½ÕÑ}±¥­• ¤ì(€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè½Ý¹±½…Ñ½‘…äÌÝ½É­½ÕÐÉ•ÅÕ•ÍÑ•ˆì(€€€¥¹Ñ•ÉÙ…±Í¥Õ}‘½Ý¹±½…‘}Ñ½‘…åÍ}Ý½É­½ÕÐ ¤ì)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}‘½Ý¹±½…‘}Ñ½‘…åÍ}Ý½É­½ÕÐ ¤ì(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œ…Ñ¡±•Ñ•%€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€¥˜€¡…Ñ¡±•Ñ•%¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼…Ñ¡±•Ñ”%½¹™¥ÕÉ•ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥Ôè½¹™¥ÕÉ”…Ñ¡±•Ñ”%™¥ÉÍÐˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼•ÐÑ½‘…äÌ‘…Ñ”¥¸%M<™½Éµ…Ð€¡eeedµ54µ¤(€€€EMÑÉ¥¹œÑ½‘…ä€ôE…Ñ”èéÕÉÉ•¹Ñ…Ñ” ¤¹Ñ½MÑÉ¥¹œ¡EÐèé%M=…Ñ”¤ì((€€€€¼¼	Õ¥±A$UI0Ñ¼•ÐÑ½‘…äÌ•Ù•¹ÑÌ(€€€€¼¼A$èP€½…Á¤½ØÄ½…Ñ¡±•Ñ”½í¥‘ô½•Ù•¹ÑÌý½±‘•ÍÐõí‘…Ñ•ô™¹•Ý•ÍÐõí‘…Ñ•ô™…Ñ•½Éäõ]=I-=UP(€€€EMÑÉ¥¹œÕÉ±MÑÉ¥¹œ€ôEMÑÉ¥¹œ ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½…Á¤½ØÄ½…Ñ¡±•Ñ”¼”Ä½•Ù•¹ÑÌý½±‘•ÍÐô”È™¹•Ý•ÍÐô”È™…Ñ•½Éäõ]=I-=UPˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡…Ñ¡±•Ñ•%¤(€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡Ñ½‘…ä¤ì((€€€EUÉ°ÕÉ°¡ÕÉ±MÑÉ¥¹œ¤ì(€€€E9•ÑÝ½É­I•ÅÕ•ÍÐÉ•ÅÕ•ÍÐ¡ÕÉ°¤ì((€€€€¼¼M•Ð=ÕÑ …ÕÑ¡•¹Ñ¥…Ñ¥½¸(€€€¥¹Ñ•ÉÙ…±Í¥Õ}É•™É•Í¡Ñ½­•¸ ¤ì(€€€EMÑÉ¥¹œÑ½­•¸€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€¥˜€¡Ñ½­•¸¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼…•ÍÌÑ½­•¸…Ù…¥±…‰±”ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥ÔèA±•…Í”…ÕÑ¡•¹Ñ¥…Ñ”™¥ÉÍÐˆ¤¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô(€€€É•ÅÕ•ÍÐ¹Í•ÑI…Ý!•…‘•È ‰ÕÑ¡½É¥é…Ñ¥½¸ˆ°EMÑÉ¥¹œ ‰	•…É•È€”Äˆ¤¹…Éœ¡Ñ½­•¸¤¹Ñ½UÑ˜à ¤¤ì((€€€¥˜€¡¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È¤ì(€€€€€€€‘•±•Ñ”¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•Èì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹Õ±±ÁÑÈì(€€€ô(€€€¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì((€€€E9•ÑÝ½É­I•Á±ä€©É•Á±ä€ô¥¹Ñ•ÉÙ…±Í¥Õ5…¹…•È´ù•Ð¡É•ÅÕ•ÍÐ¤ì(€€€½¹¹•Ð¡É•Á±ä°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°Ñ¡¥Ì°mÑ¡¥Ì°É•Á±ä°…Ñ¡±•Ñ•%‘t ¤ì(€€€€€€€¥¹Ñ•ÉÙ…±Í¥Õ}‘½Ý¹±½…‘}Ý½É­½ÕÑ}½µÁ±•Ñ•¡É•Á±ä¤ì(€€€ô¤ì((€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèI•ÅÕ•ÍÑ¥¹œÝ½É­½ÕÑÌ™½Èˆ€ððÑ½‘…äì(€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰½Ý¹±½…‘¥¹œÝ½É­½ÕÐ™É½´%¹Ñ•ÉÙ…±Ì¹¥Ô¸¸¸ˆ¤¤ì)ô()Ù½¥¡½µ•™½É´èé¥¹Ñ•ÉÙ…±Í¥Õ}‘½Ý¹±½…‘}Ý½É­½ÕÑ}½µÁ±•Ñ•¡E9•ÑÝ½É­I•Á±ä€©É•Á±ä¤ì(€€€E	åÑ•ÉÉ…äÉ•ÍÁ½¹Í”€ôÉ•Á±ä´ùÉ•…‘±° ¤ì(€€€¥¹ÐÍÑ…ÑÕÍ½‘”€ôÉ•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì((€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè½Ý¹±½…É•ÍÁ½¹Í”ÍÑ…ÑÕÌèˆ€ððÍÑ…ÑÕÍ½‘”ì((€€€¥˜€¡ÍÑ…ÑÕÍ½‘”€„ô€ÈÀÀ¤ì(€€€€€€€€¼¼-••ÀÑ¡”‘•‰Õœ±½œ¥¸¹±¥Í è¥Ð¥ÌÉ•…‰ä„¡Õµ…¸Ý¡•¸„ÕÍ•ÈÍ•¹‘Ì¥Ð€ ŒÔÄàà¤¸QÉ…¹Í±…Ñ”½¹±äÑ¡”Ñ½…ÍÐ¸(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè™…¥±•Ñ¼•ÐÝ½É­½ÕÑÌ€¡!QQ@ˆ€ððÍÑ…ÑÕÍ½‘”€ðð€ˆ¤ˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥Ôè€”Äˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡E=‰©•ÐèéÑÈ ‰…¥±•Ñ¼•ÐÝ½É­½ÕÑÌ€¡!QQ@€”Ä¤ˆ¤¹…Éœ¡ÍÑ…ÑÕÍ½‘”¤¤¤ì(€€€€€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€€¼¼A…ÉÍ”)M=8É•ÍÁ½¹Í”(€€€E)Í½¹½Õµ•¹Ð©Í½¹½Œ€ôE)Í½¹½Õµ•¹Ðèé™É½µ)Í½¸¡É•ÍÁ½¹Í”¤ì(€€€¥˜€ …©Í½¹½Œ¹¥ÍÉÉ…ä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè%¹Ù…±¥É•ÍÁ½¹Í”™½Éµ…Ðˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰%¹Ñ•ÉÙ…±Ì¹¥Ôè%¹Ù…±¥É•ÍÁ½¹Í”ˆ¤¤ì(€€€€€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€E)Í½¹ÉÉ…ä•Ù•¹ÑÌ€ô©Í½¹½Œ¹…ÉÉ…ä ¤ì(€€€¥˜€¡•Ù•¹ÑÌ¹¥ÍµÁÑä ¤¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè9¼Ý½É­½ÕÑÌÁ±…¹¹•™½ÈÑ½‘…äˆì(€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰9¼Ý½É­½ÕÑÌÁ±…¹¹•™½ÈÑ½‘…ä½¸%¹Ñ•ÉÙ…±Ì¹¥Ôˆ¤¤ì(€€€€€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì(€€€€€€€É•ÑÕÉ¸ì(€€€ô((€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè½Õ¹ˆ€ðð•Ù•¹ÑÌ¹Í¥é” ¤€ðð€‰Ý½É­½ÕÐ¡Ì¤™½ÈÑ½‘…äˆì((€€€€¼¼AÉ½•ÍÌ•… Ý½É­½ÕÐ(€€€EM•ÑÑ¥¹ÌÍ•ÑÑ¥¹Ìì(€€€EMÑÉ¥¹œ…Ñ¡±•Ñ•%€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…Ñ¡±•Ñ•}¥¤¹Ñ½MÑÉ¥¹œ ¤ì(€€€EMÑÉ¥¹œÑ½­•¸€ôÍ•ÑÑ¥¹Ì¹Ù…±Õ”¡EiM•ÑÑ¥¹Ìèé¥¹Ñ•ÉÙ…±Í¥Õ}…•ÍÍÑ½­•¸¤¹Ñ½MÑÉ¥¹œ ¤ì((€€€¥¹Ð‘½Ý¹±½…‘½Õ¹Ð€ô€Àì(€€€™½È€¡½¹ÍÐE)Í½¹Y…±Õ”€™•Ù•¹ÑY…±Õ”€è•Ù•¹ÑÌ¤ì(€€€€€€€E)Í½¹=‰©•Ð•Ù•¹Ð€ô•Ù•¹ÑY…±Õ”¹Ñ½=‰©•Ð ¤ì((€€€€€€€€¼¼•Ð•Ù•¹Ð%…¹¹…µ”(€€€€€€€¥¹Ð•Ù•¹Ñ%€ô•Ù•¹Ñl‰¥‰t¹Ñ½%¹Ð ¤ì(€€€€€€€EMÑÉ¥¹œÝ½É­½ÕÑ9…µ”€ô•Ù•¹Ñl‰¹…µ”‰t¹Ñ½MÑÉ¥¹œ ¤ì((€€€€€€€¥˜€¡Ý½É­½ÕÑ9…µ”¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€Ý½É­½ÕÑ9…µ”€ôEMÑÉ¥¹œ ‰]½É­½ÕÑ|”Äˆ¤¹…Éœ¡•Ù•¹Ñ%¤ì(€€€€€€€ô((€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè½Ý¹±½…‘¥¹œÝ½É­½ÕÐˆ€ðð•Ù•¹Ñ%€ðð€ˆ´ˆ€ððÝ½É­½ÕÑ9…µ”ì((€€€€€€€€¼¼	Õ¥±‘½Ý¹±½…UI0™½Èi]<™½Éµ…Ð(€€€€€€€EMÑÉ¥¹œ‘½Ý¹±½…‘UÉ°€ôEMÑÉ¥¹œ ‰¡ÑÑÁÌè¼½¥¹Ñ•ÉÙ…±Ì¹¥Ô½…Á¤½ØÄ½…Ñ¡±•Ñ”¼”Ä½•Ù•¹ÑÌ¼”È½‘½Ý¹±½…¹éÝ¼ˆ¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡…Ñ¡±•Ñ•%¤(€€€€€€€€€€€€€€€€€€€€€€€€€€€€€€¹…Éœ¡•Ù•¹Ñ%¤ì((€€€€€€€EUÉ°‘½Ý¹±½…‘UÉ±=‰¨¡‘½Ý¹±½…‘UÉ°¤ì(€€€€€€€E9•ÑÝ½É­I•ÅÕ•ÍÐ‘½Ý¹±½…‘I•ÅÕ•ÍÐ¡‘½Ý¹±½…‘UÉ±=‰¨¤ì((€€€€€€€€¼¼M•Ð=ÕÑ …ÕÑ¡•¹Ñ¥…Ñ¥½¸(€€€€€€€‘½Ý¹±½…‘I•ÅÕ•ÍÐ¹Í•ÑI…Ý!•…‘•È ‰ÕÑ¡½É¥é…Ñ¥½¸ˆ°EMÑÉ¥¹œ ‰	•…É•È€”Äˆ¤¹…Éœ¡Ñ½­•¸¤¹Ñ½UÑ˜à ¤¤ì((€€€€€€€E9•ÑÝ½É­•ÍÍ5…¹…•È€©‘½Ý¹±½…‘5…¹…•È€ô¹•ÜE9•ÑÝ½É­•ÍÍ5…¹…•È¡Ñ¡¥Ì¤ì(€€€€€€€E9•ÑÝ½É­I•Á±ä€©‘½Ý¹±½…‘I•Á±ä€ô‘½Ý¹±½…‘5…¹…•È´ù•Ð¡‘½Ý¹±½…‘I•ÅÕ•ÍÐ¤ì((€€€€€€€½¹¹•Ð¡‘½Ý¹±½…‘I•Á±ä°€™E9•ÑÝ½É­I•Á±äèé™¥¹¥Í¡•°Ñ¡¥Ì°mÑ¡¥Ì°‘½Ý¹±½…‘I•Á±ä°Ý½É­½ÕÑ9…µ”°•Ù•¹Ð°•Ù•¹Ñ%‘t ¤ì(€€€€€€€€€€€E	åÑ•ÉÉ…äéÝ½½¹Ñ•¹Ð€ô‘½Ý¹±½…‘I•Á±ä´ùÉ•…‘±° ¤ì(€€€€€€€€€€€¥¹ÐÍÑ…ÑÕÍ½‘”€ô‘½Ý¹±½…‘I•Á±ä´ù…ÑÑÉ¥‰ÕÑ”¡E9•ÑÝ½É­I•ÅÕ•ÍÐèé!ÑÑÁMÑ…ÑÕÍ½‘•ÑÑÉ¥‰ÕÑ”¤¹Ñ½%¹Ð ¤ì((€€€€€€€€€€€¥˜€¡ÍÑ…ÑÕÍ½‘”€ôô€ÈÀÀ€˜˜€…éÝ½½¹Ñ•¹Ð¹¥ÍµÁÑä ¤¤ì(€€€€€€€€€€€€€€€€¼¼É•…Ñ”¥¹Ñ•ÉÙ…±Ìµ¥ÔÍÕ‰‘¥É•Ñ½Éä¥¸ÑÉ…¥¹¥¹œ™½±‘•È(€€€€€€€€€€€€€€€EMÑÉ¥¹œÑÉ…¥¹¥¹¥È€ô¡½µ•™½É´èé•Ñ]É¥Ñ…‰±•ÁÁ¥È ¤€¬EMÑÉ¥¹1¥Ñ•É…° ‰ÑÉ…¥¹¥¹œˆ¤ì(€€€€€€€€€€€€€€€EMÑÉ¥¹œ¥¹Ñ•ÉÙ…±Í¥È€ôÑÉ…¥¹¥¹¥È€¬EMÑÉ¥¹1¥Ñ•É…° ˆ½¥¹Ñ•ÉÙ…±Ìµ¥Ôˆ¤ì((€€€€€€€€€€€€€€€E¥È‘¥Èì(€€€€€€€€€€€€€€€¥˜€ …‘¥È¹•á¥ÍÑÌ¡¥¹Ñ•ÉÙ…±Í¥È¤¤ì(€€€€€€€€€€€€€€€€€€€‘¥È¹µ­Á…Ñ ¡¥¹Ñ•ÉÙ…±Í¥È¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥ÔèÉ•…Ñ•‘¥É•Ñ½Éäˆ€ðð¥¹Ñ•ÉÙ…±Í¥Èì(€€€€€€€€€€€€€€€ô((€€€€€€€€€€€€€€€€¼¼M…¹¥Ñ¥é”™¥±•¹…µ”(€€€€€€€€€€€€€€€EMÑÉ¥¹œÍ…™•9…µ”€ôÍ…™•¥±•9…µ”¡Ý½É­½ÕÑ9…µ”°EMÑÉ¥¹1¥Ñ•É…° ‰]½É­½ÕÐˆ¤¤ì((€€€€€€€€€€€€€€€€¼¼‘‘…Ñ”ÁÉ•™¥à(€€€€€€€€€€€€€€€EMÑÉ¥¹œÑ½‘…ä€ôE…Ñ”èéÕÉÉ•¹Ñ…Ñ” ¤¹Ñ½MÑÉ¥¹œ ‰åååäµ54µ‘ˆ¤ì(€€€€€€€€€€€€€€€½¹ÍÐEMÑÉ¥¹œÍÁ½ÉÑMÕ™™¥à€ô¥¹Ñ•ÉÙ…±Í]½É­½ÕÑ¥±•MÕ™™¥à¡•Ù•¹Ð°éÝ½½¹Ñ•¹Ð¤ì(€€€€€€€€€€€€€€€EMÑÉ¥¹œ™¥±•¹…µ”€ôEMÑÉ¥¹œ ˆ”Ä¼”É|”Í|”Ð¹éÝ¼ˆ¤¹…Éœ¡¥¹Ñ•ÉÙ…±Í¥È¤¹…Éœ¡Ñ½‘…ä¤¹…Éœ¡Í…™•9…µ”¤¹…Éœ¡ÍÁ½ÉÑMÕ™™¥à¤ì((€€€€€€€€€€€€€€€€¼¼M…Ù”i]<™¥±”(€€€€€€€€€€€€€€€E¥±”™¥±”¡™¥±•¹…µ”¤ì(€€€€€€€€€€€€€€€¥˜€¡™¥±”¹½Á•¸¡E%=•Ù¥”èé]É¥Ñ•=¹±ä¤¤ì(€€€€€€€€€€€€€€€€€€€™¥±”¹ÝÉ¥Ñ”¡éÝ½½¹Ñ•¹Ð¤ì(€€€€€€€€€€€€€€€€€€€™¥±”¹±½Í” ¤ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè]½É­½ÕÐÍ…Ù•Ñ¼ˆ€ðð™¥±•¹…µ”ì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰]½É­½ÕÐÍ…Ù•è€”Äˆ¤¹…Éœ¡Í…™•9…µ”¤¤ì(€€€€€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè…¥±•Ñ¼Í…Ù”Ý½É­½ÕÐÑ¼ˆ€ðð™¥±•¹…µ”ì(€€€€€€€€€€€€€€€€€€€Í•ÑQ½…ÍÑI•ÅÕ•ÍÑ•¡E=‰©•ÐèéÑÈ ‰…¥±•Ñ¼Í…Ù”Ý½É­½ÕÐ™¥±”ˆ¤¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôè…¥±•Ñ¼‘½Ý¹±½…Ý½É­½ÕÐˆ€ðð•Ù•¹Ñ%€ðð€ˆ´!QQ@ˆ€ððÍÑ…ÑÕÍ½‘”ì(€€€€€€€€€€€ô((€€€€€€€€€€€‘½Ý¹±½…‘I•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì(€€€€€€€ô¤ì((€€€€€€€‘½Ý¹±½…‘½Õ¹Ð¬¬ì(€€€ô((€€€¥˜€¡‘½Ý¹±½…‘½Õ¹Ð€ø€À¤ì(€€€€€€€EMÑÉ¥¹œµÍœ€ôEMÑÉ¥¹œ ‰½Ý¹±½…‘¥¹œ€”ÄÝ½É­½ÕÐ¡Ì¤¸¸¸ˆ¤¹…Éœ¡‘½Ý¹±½…‘½Õ¹Ð¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰%¹Ñ•ÉÙ…±Ì¹¥Ôèˆ€ððµÍœì(€€€ô((€€€É•Á±ä´ù‘•±•Ñ•1…Ñ•È ¤ì)ô((¼¼€ôôôôôôôôôô¹%¹Ñ•ÉÙ…±Ì¹¥Ô%µÁ±•µ•¹Ñ…Ñ¥½¸€ôôôôôôôôôô((¥™‘•˜E}=M}9I=%)•áÑ•É¸€‰ˆì(€€€)9%aA=IPÙ½¥)9%10(€€€)…Ù…}½É}…¹Õ±•¹}Å‘½µå½ÍéÝ¥™Ñ}¡…¹¹•±M•ÉÙ¥•}¹…Ñ¥Ù•M•ÑI•Í¥ÍÑ…¹”¡)9%¹Ø€©•¹Ø°©±…ÍÌ±…éè°©¥¹ÐÉ•Í¥ÍÑ…¹”¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰9…Ñ¥Ù”è9P¬M•ÑÑ¥¹œÉ•Í¥ÍÑ…¹”Ñ¼èˆ€ððÉ•Í¥ÍÑ…¹”ì(€€€€€€€€(€€€€€€€¥˜€¡¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€	1UQ==Q!}QeA‘•Ù¥•QåÁ”€ô¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤ì(€€€€€€€€€€€€(€€€€€€€€€€€¥˜€¡‘•Ù¥•QåÁ”€ôô	%-ñð€(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôôI=]%9ñð€(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€‰¥­”¨ˆ€ô‘å¹…µ¥}…ÍÐñ‰¥­”¨ø¡¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€€€€€¥˜€¡ˆ¤ì(€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}Ðµ…áI•Ì€ôˆ´ùµ…áI•Í¥ÍÑ…¹” ¤ì(€€€€€€€€€€€€€€€€€€€É•Í¥ÍÑ…¹•}ÐÍ…±•‘I•Í¥ÍÑ…¹”€ô€¡É•Í¥ÍÑ…¹•}Ð¤ ¡É•Í¥ÍÑ…¹”€¼€ÄÀÀ¸À¤€¨µ…áI•Ì¤ì(€€€€€€€€€€€€€€€€€€€¥˜€¡Í…±•‘I•Í¥ÍÑ…¹”€ð€Ä¤Í…±•‘I•Í¥ÍÑ…¹”€ô€Äì(€€€€€€€€€€€€€€€€€€€¥˜€¡Í…±•‘I•Í¥ÍÑ…¹”€øµ…áI•Ì¤Í…±•‘I•Í¥ÍÑ…¹”€ôµ…áI•Ìì((€€€€€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰9…Ñ¥Ù”è9P¬5…àÉ•Í¥ÍÑ…¹”èˆ€ððµ…áI•Ì€ðð€‰M…±•É•Í¥ÍÑ…¹”èˆ€ððÍ…±•‘I•Í¥ÍÑ…¹”ì((€€€€€€€€€€€€€€€€€€€ˆ´ù¡…¹•I•Í¥ÍÑ…¹”¡Í…±•‘I•Í¥ÍÑ…¹”¤ì(€€€€€€€€€€€€€€€ô(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰ÁÁ±¥•9P¬É•Í¥ÍÑ…¹”¡…¹”èˆ€ððÉ•Í¥ÍÑ…¹”ì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰•Ù¥”ÑåÁ”‘½•Ì¹½ÐÍÕÁÁ½ÉÐÉ•Í¥ÍÑ…¹”¡…¹”ˆì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰9¼‰±Õ•Ñ½½Ñ ‘•Ù¥”½¹¹•Ñ•ˆì(€€€€€€€ô(€€€ô((€€€)9%aA=IPÙ½¥)9%10(€€€)…Ù…}½É}…¹Õ±•¹}Å‘½µå½ÍéÝ¥™Ñ}¡…¹¹•±M•ÉÙ¥•}¹…Ñ¥Ù•M•ÑA½Ý•È¡)9%¹Ø€©•¹Ø°©±…ÍÌ±…éè°©¥¹ÐÁ½Ý•È¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰9…Ñ¥Ù”è9P¬M•ÑÑ¥¹œÁ½Ý•ÈÑ¼èˆ€ððÁ½Ý•È€ðð€‰\ˆì(€€€€€€€€(€€€€€€€¥˜€¡¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€	1UQ==Q!}QeA‘•Ù¥•QåÁ”€ô¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤ì(€€€€€€€€€€€€(€€€€€€€€€€€¥˜€¡‘•Ù¥•QåÁ”€ôô	%-ñð€(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôôI=]%9ñð€(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôô11%AQ%0ñð(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôôQI5%10¤ì(€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•A½Ý•È¡Á½Ý•È¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰ÁÁ±¥•9P¬Á½Ý•È¡…¹”èˆ€ððÁ½Ý•È€ðð€‰\ˆì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰•Ù¥”ÑåÁ”‘½•Ì¹½ÐÍÕÁÁ½ÉÐÁ½Ý•È¡…¹”ˆì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰9¼‰±Õ•Ñ½½Ñ ‘•Ù¥”½¹¹•Ñ•ˆì(€€€€€€€ô(€€€ô((€€€)9%aA=IPÙ½¥)9%10(€€€)…Ù…}½É}…¹Õ±•¹}Å‘½µå½ÍéÝ¥™Ñ}¡…¹¹•±M•ÉÙ¥•}¹…Ñ¥Ù•M•Ñ%¹±¥¹…Ñ¥½¸¡)9%¹Ø€©•¹Ø°©±…ÍÌ±…éè°©‘½Õ‰±”¥¹±¥¹…Ñ¥½¸¤ì(€€€€€€€Å•‰Õœ ¤€ðð€‰9…Ñ¥Ù”è9P¬M•ÑÑ¥¹œ¥¹±¥¹…Ñ¥½¸Ñ¼èˆ€ðð¥¹±¥¹…Ñ¥½¸€ðð€ˆ”ˆì(€€€€€€€€(€€€€€€€¥˜€¡¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È€˜˜¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤¤ì(€€€€€€€€€€€	1UQ==Q!}QeA‘•Ù¥•QåÁ”€ô¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù‘•Ù¥•QåÁ” ¤ì(€€€€€€€€€€€€(€€€€€€€€€€€¥˜€¡‘•Ù¥•QåÁ”€ôô	%-ñð€(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôôQI5%10ñð€(€€€€€€€€€€€€€€€‘•Ù¥•QåÁ”€ôô11%AQ%0¤ì(€€€€€€€€€€€€€€€€(€€€€€€€€€€€€€€€¡½µ•™½É´èéÍ¥¹±•Ñ½¸ ¤´ù‰±Õ•Ñ½½Ñ¡5…¹…•È´ù‘•Ù¥” ¤´ù¡…¹•%¹±¥¹…Ñ¥½¸¡¥¹±¥¹…Ñ¥½¸°¥¹±¥¹…Ñ¥½¸¤ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰ÁÁ±¥•9P¬¥¹±¥¹…Ñ¥½¸¡…¹”èˆ€ðð¥¹±¥¹…Ñ¥½¸€ðð€ˆ”ˆì(€€€€€€€€€€€ô•±Í”ì(€€€€€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰•Ù¥”ÑåÁ”‘½•Ì¹½ÐÍÕÁÁ½ÉÐ¥¹±¥¹…Ñ¥½¸¡…¹”ˆì(€€€€€€€€€€€ô(€€€€€€€ô•±Í”ì(€€€€€€€€€€€Å•‰Õœ ¤€ðð€‰9¼‰±Õ•Ñ½½Ñ ‘•Ù¥”½¹¹•Ñ•ˆì(€€€€€€€ô(€€€ô)ô(•¹‘¥˜(¼¼½É”É•‰Õ¥±™½ÈE}%9Y=-	1¡…¹•Ì(