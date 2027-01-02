#include "homeform.h"
#include "mywhooshlink.h"
#include "devices/bike.h"
#include "requiredspeedgoal.h"
#include <QTranslator>
#include "devices/lifefitnesstreadmill/lifefitnessworkout.h"
#include "devices/echelonconnectsport/echelonconnectsport.h"
#include "devices/fakebike/fakebike.h"
#include "devices/fakerower/fakerower.h"
#include "devices/fitshowrower/fitshowrower.h"
#include "devices/ftmsrower/ftmsrower.h"
#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#include "ios/ios_liveactivity.h"
#include "ios/ios_background_keepalive.h"
#include "ios/ios_accessibility_helper.h"
#include "ios/ios_floating_metrics.h"
#endif
#include "localipaddress.h"
#include "devices/dircon/dirconmanager.h"
#include "mqttpublisher.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualrower.h"
#include "virtualdevices/virtualtreadmill.h"
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#include <jni.h>
#include <QAndroidJniObject>
#endif
#include <QAccessible>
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
#include "webtranslation.h"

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
#include <QQuickWindow>

#include <QRandomGenerator>
#include <QSettings>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QtEndian>
#ifdef Q_OS_ANDROID
#include <QtAndroid>
#endif
#include <QThread>
#include <QtMath>
#include <QTime>
#include <QTimer>
#include <QFile>
#include <QUuid>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QDataStream>
#include <QDeadlineTimer>
#include <algorithm>
#include <chrono>
#ifdef Q_OS_WIN
#include "datafolder.h"
#include <QTemporaryFile>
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

// The parts of the Next Rows tile, e.g. "km/h" and "00:40", with a middle dot between them
QString joinStepParts(const QString &first, const QString &second) {
    if (first.isEmpty() || second.isEmpty()) {
        return first + second;
    }
    return first + QLatin1Char(' ') + QChar(0x00B7) + QLatin1Char(' ') + second;
}

bool hasStepEnd(const trainrow &row) {
    return row.duration > QTime(0, 0, 0) || row.distance != -1 || trainprogram::isBlockingTransitionRow(row);
}

// What ends a step of the training program: a distance, the Lap button, a heart rate or a time
QString stepEnd(const trainrow &row, bool miles) {
    if (row.distance != -1) {
        const QString distance = QString::number(miles ? row.distance * 0.621371 : row.distance, 'f', 2);
        return miles ? homeform::tr("%1 mi").arg(distance) : homeform::tr("%1 km").arg(distance);
    }
    if (row.waitForLap) {
        return QCoreApplication::translate("settings-shortcuts", "Lap");
    }
    if (row.HRabove > 0) {
        return homeform::tr("%1 bpm").arg(QLatin1Char('>') + QString::number(row.HRabove));
    }
    if (row.HRbelow > 0) {
        return homeform::tr("%1 bpm").arg(QLatin1Char('<') + QString::number(row.HRbelow));
    }
    return row.duration.toString(row.duration.hour() > 0 ? QStringLiteral("h:mm:ss") : QStringLiteral("mm:ss"));
}

int powerZoneOf(int32_t power, double ftp) {
    const double ftpPerc = (power / ftp) * 100.0;
    const int upper[] = {56, 76, 91, 106, 121, 151};
    int zone = 1;
    for (int limit : upper) {
        if (ftpPerc < limit) {
            break;
        }
        zone++;
    }
    return zone;
}

// The target of a step: number and label for the tile (large and small), text for both in one line
struct StepTarget {
    QString number;
    QString label;
    QString text;
};

StepTarget stepTarget(const trainrow &row, double ftp, bool miles) {
    StepTarget target;
    if (row.requested_peloton_resistance != -1) {
        target.number = QString::number(row.requested_peloton_resistance);
        target.label = QStringLiteral("Peloton");
        target.text = target.label + QLatin1Char(' ') + target.number;
    } else if (row.resistance != -1) {
        target.number = QString::number(row.resistance);
        target.label = QCoreApplication::translate("settings-tiles", "Resistance");
        target.text = homeform::tr("Res. %1").arg(target.number);
    } else if (row.zoneHR != -1) {
        target.number = QString::number(row.zoneHR);
        target.label = QCoreApplication::translate("WebTranslations", "HR Zone");
        target.text = homeform::tr("HR Zone %1").arg(target.number);
    } else if (row.HRmin != -1 && row.HRmax != -1) {
        target.number = QString::number(row.HRmin) + QLatin1Char('-') + QString::number(row.HRmax);
        target.label = QCoreApplication::translate("WebTranslations", "bpm");
        target.text = homeform::tr("%1 bpm").arg(target.number);
    } else if (row.speed != -1 || row.inclination != -200) {
        const QString incline =
            row.inclination != -200 ? QString::number(row.inclination, 'f', 1) + QLatin1Char('%') : QString();
        if (row.speed != -1) {
            // the speed of a training program is always in km/h
            const QString speed = QString::number(miles ? row.speed * 0.621371 : row.speed, 'f', 1);
            const QString unit = miles ? QCoreApplication::translate("settings-tiles", "mph")
                                       : QCoreApplication::translate("settings-tiles", "km/h");
            target.number = joinStepParts(speed, incline);
            //: Small line of the Next Rows tile under the speed and the incline of the next step: %1 is the unit of the speed (km/h or mph)
            target.label = incline.isEmpty() ? unit : homeform::tr("%1, incline").arg(unit);
            target.text = joinStepParts(speed + QLatin1Char(' ') + unit, incline);
        } else {
            target.number = incline;
            target.label = QCoreApplication::translate("settings-tiles", "Inclination");
            target.text = target.label + QLatin1Char(' ') + incline;
        }
    } else if (row.power != -1) {
        const int zone = powerZoneOf(row.power, ftp);
        target.number = QLatin1Char('Z') + QString::number(zone);
        target.text = homeform::tr("Zone %1").arg(zone);
    }
    return target;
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
void DataObject::setIcon(const QString &v) {
    if (m_icon == v)
        return;
    m_icon = v;
    emit iconChanged(m_icon);
}
void DataObject::setValue(const QString &v) {
    m_value = v;
    emit valueChanged(m_value);
}
void DataObject::setSecondLine(const QString &value) {
    m_secondLine = value;
    m_averages.clear();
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
void DataObject::setChart(const QString &metric, bool full, int minutes) {
    if (m_chartMetric == metric && m_chartFull == full && m_chartMinutes == minutes)
        return;
    m_chartMetric = metric;
    m_chartFull = full;
    m_chartMinutes = minutes;
    emit chartChanged();
}
void DataObject::setCells(const QSizeF &cells) {
    if (m_cells == cells)
        return;
    m_cells = cells;
    emit cellsChanged();
}
void DataObject::setAveragesShown(bool shown) {
    if (m_averagesShown == shown)
        return;
    m_averagesShown = shown;
    emit averagesShownChanged();
}
void DataObject::setDrive(const QVariantMap &drive) {
    if (m_drive == drive)
        return;
    m_drive = drive;
    emit driveChanged();
}
void DataObject::setDrawing(const QString &drawing) {
    if (m_drawing == drawing)
        return;
    m_drawing = drawing;
    emit drawingChanged();
}
void DataObject::setLevel(const QVariantMap &level) {
    if (m_level == level)
        return;
    m_level = level;
    emit levelChanged();
}
// "AVG: " of the second line as the label of the chart: "AVG"
static QString statisticLabel(const QString &text) {
    QString label = text.trimmed();
    while (label.endsWith(QLatin1Char(':')) || label.endsWith(QChar(0xFF1A)))
        label = label.left(label.length() - 1).trimmed();
    return label;
}
void DataObject::setAverages(const QString &average, const QString &maximum, const QString &zone) {
    m_secondLine = (zone.isEmpty() ? QObject::tr("AVG: ") : zone + QObject::tr(" AVG: ")) + average +
                   QObject::tr(" MAX: ") + maximum;
    m_averages = {{QStringLiteral("averageLabel"), statisticLabel(QObject::tr("AVG: "))},
                  {QStringLiteral("average"), average},
                  {QStringLiteral("maximumLabel"), statisticLabel(QObject::tr("MAX: "))},
                  {QStringLiteral("maximum"), maximum},
                  {QStringLiteral("zone"), zone}};
    emit secondLineChanged(m_secondLine);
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
    m_requiredSpeedTargetAverageKmh = settings.value(QZSettings::required_speed_target_average_kmh,
                                                    QZSettings::default_required_speed_target_average_kmh).toDouble();
    if (!qIsFinite(m_requiredSpeedTargetAverageKmh) || m_requiredSpeedTargetAverageKmh <= 0.0 ||
        m_requiredSpeedTargetAverageKmh > 1000.0)
        m_requiredSpeedTargetAverageKmh = QZSettings::default_required_speed_target_average_kmh;
    m_requiredSpeedTargetDurationMinutes = settings.value(QZSettings::required_speed_target_duration_minutes,
                                                         QZSettings::default_required_speed_target_duration_minutes).toInt();
    if (m_requiredSpeedTargetDurationMinutes < 1 || m_requiredSpeedTargetDurationMinutes > 1439)
        m_requiredSpeedTargetDurationMinutes = QZSettings::default_required_speed_target_duration_minutes;
    m_requiredSpeedTargetAverageKmh2 = settings.value(QZSettings::required_speed_2_target_average_kmh,
                                                    QZSettings::default_required_speed_2_target_average_kmh).toDouble();
    if (!qIsFinite(m_requiredSpeedTargetAverageKmh2) || m_requiredSpeedTargetAverageKmh2 <= 0.0 ||
        m_requiredSpeedTargetAverageKmh2 > 1000.0)
        m_requiredSpeedTargetAverageKmh2 = QZSettings::default_required_speed_2_target_average_kmh;
    m_requiredSpeedTargetDurationMinutes2 = settings.value(QZSettings::required_speed_2_target_duration_minutes,
                                                         QZSettings::default_required_speed_2_target_duration_minutes).toInt();
    if (m_requiredSpeedTargetDurationMinutes2 < 1 || m_requiredSpeedTargetDurationMinutes2 > 1439)
        m_requiredSpeedTargetDurationMinutes2 = QZSettings::default_required_speed_2_target_duration_minutes;
    m_requiredSpeedTargetAverageKmh3 = settings.value(QZSettings::required_speed_3_target_average_kmh,
                                                    QZSettings::default_required_speed_3_target_average_kmh).toDouble();
    if (!qIsFinite(m_requiredSpeedTargetAverageKmh3) || m_requiredSpeedTargetAverageKmh3 <= 0.0 ||
        m_requiredSpeedTargetAverageKmh3 > 1000.0)
        m_requiredSpeedTargetAverageKmh3 = QZSettings::default_required_speed_3_target_average_kmh;
    m_requiredSpeedTargetDurationMinutes3 = settings.value(QZSettings::required_speed_3_target_duration_minutes,
                                                         QZSettings::default_required_speed_3_target_duration_minutes).toInt();
    if (m_requiredSpeedTargetDurationMinutes3 < 1 || m_requiredSpeedTargetDurationMinutes3 > 1439)
        m_requiredSpeedTargetDurationMinutes3 = QZSettings::default_required_speed_3_target_duration_minutes;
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
    rower_pace_level = new DataObject(QString(), QStringLiteral("icons/icons/pace.png"), QStringLiteral("1"),
                                      true, QStringLiteral("rower_pace_level"), 48, labelFontSize);
    target_speed = new DataObject(QString(),
                                  QStringLiteral("icons/icons/speed.png"), QStringLiteral("0.0"), true,
                                  QStringLiteral("target_speed"), 48, labelFontSize);
    required_speed = new DataObject(QString(), QStringLiteral("icons/icons/speed.png"),
                                    QStringLiteral("0.0"), false, QStringLiteral("required_speed"), 48, labelFontSize);
    required_speed_2 = new DataObject(QString(), QStringLiteral("icons/icons/speed.png"),
                                    QStringLiteral("0.0"), false, QStringLiteral("required_speed_2"), 48, labelFontSize);
    required_speed_3 = new DataObject(QString(), QStringLiteral("icons/icons/speed.png"),
                                    QStringLiteral("0.0"), false, QStringLiteral("required_speed_3"), 48, labelFontSize);
    target_incline =
        new DataObject(QString(), QStringLiteral("icons/icons/inclination.png"),
                       QStringLiteral("0.0"), true, QStringLiteral("target_inclination"), 48, labelFontSize);

    watt = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"), false,
                          QStringLiteral("watt"), 48, labelFontSize);
    weightLoss = new DataObject(QString(),
                                QStringLiteral("icons/icons/scale.png"), QStringLiteral("0"), false,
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
    workoutGoalTile = new DataObject(QString(), QStringLiteral("icons/icons/goal.png"), QString(QChar(0x2013)), false,
                                     QStringLiteral("workout_goal"), 48, labelFontSize);
    // the tile always has its picture in the modern look (GoalTile.qml)
    workoutGoalTile->setChart(QStringLiteral("goal"), false, 0);

    mets = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"), QStringLiteral("0"), false,
                          QStringLiteral("mets"), 48, labelFontSize);
    targetMets = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                QStringLiteral("0"), false, QStringLiteral("targetmets"), 48, labelFontSize);
    rss = new DataObject(QString(), QStringLiteral("icons/icons/watt.png"),
                                QStringLiteral("0"), false, QStringLiteral("rss"), 48, labelFontSize);
    steeringAngle = new DataObject(QString(), QStringLiteral("icons/icons/steering.png"),
                                   QStringLiteral("0"), false, QStringLiteral("steeringangle"), 48, labelFontSize);
    peloton_offset =
        new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0"),
                       true, QStringLiteral("peloton_offset"), valueElapsedFontSize, labelFontSize);
    peloton_remaining =
        new DataObject(QString(), QStringLiteral("icons/icons/clock.png"), QStringLiteral("0"),
                       true, QStringLiteral("peloton_remaining"), valueElapsedFontSize, labelFontSize);
    strokesCount = new DataObject(QString(), QStringLiteral("icons/icons/numbers.png"),
                                  QStringLiteral("0"), false, QStringLiteral("strokes_count"), 48, labelFontSize);
    strokesLength = new DataObject(QString(), QStringLiteral("icons/icons/ruler.png"),
                                   QStringLiteral("0"), false, QStringLiteral("strokes_length"), 48, labelFontSize);
    gears = new DataObject(QString(), QStringLiteral("icons/icons/gears.png"),
                           QStringLiteral("0"), true, QStringLiteral("gears"), 48, labelFontSize);
    biggearsPlus = new DataObject(QString(), QStringLiteral("icons/icons/gears.png"),
                                  QStringLiteral("0"), true, QStringLiteral("biggearsplus"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Gear +", QStringLiteral("red"));
    biggearsMinus = new DataObject(QString(), QStringLiteral("icons/icons/gears.png"),
                                  QStringLiteral("0"), true, QStringLiteral("biggearsminus"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Gear -", QStringLiteral("green"));
    steeringLeftButton = new DataObject(QString(), QStringLiteral("icons/icons/steering.png"),
                                       QStringLiteral("0"), false, QStringLiteral("steerleft"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "←", QStringLiteral("#345c86"));
    steeringRightButton = new DataObject(QString(), QStringLiteral("icons/icons/steering.png"),
                                        QStringLiteral("0"), false, QStringLiteral("steerright"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "→", QStringLiteral("#345c86"));
    navigationLeftButton = new DataObject(QString(), QStringLiteral("icons/icons/elevationgain.png"),
                                       QStringLiteral("0"), false, QStringLiteral("navleft"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Nav ←", QStringLiteral("#46654d"));
    navigationRightButton = new DataObject(QString(), QStringLiteral("icons/icons/elevationgain.png"),
                                        QStringLiteral("0"), false, QStringLiteral("navright"), 48, labelFontSize, QStringLiteral("white"), QLatin1String(""), 0, true, "Nav →", QStringLiteral("#46654d"));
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
        new DataObject(QString(), QStringLiteral("icons/icons/ruler.png"),
                       QStringLiteral("0"), false, QStringLiteral("stride_length"), 48, labelFontSize);
    groundContactMS = new DataObject(QString(), QStringLiteral("icons/icons/timer.png"),
                                     QStringLiteral("0"), false, QStringLiteral("ground_contact"), 48, labelFontSize);
    verticalOscillationMM =
        new DataObject(QString(), QStringLiteral("icons/icons/oscillation.png"),
                       QStringLiteral("0"), false, QStringLiteral("vertical_oscillation"), 48, labelFontSize);

    stepCount =
        new DataObject(QString(), QStringLiteral("icons/icons/steps.png"),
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

    coreTemperature = new DataObject(QString(), QStringLiteral("icons/icons/thermometer.png"),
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
    connect(bluetoothManager, &bluetooth::unknownFtmsMachineFound, this,
            [this](const QString &name) { consoleTypeHintFound(UnknownFtmsHint, name); });
    m_ftmsNoDataTimer.setInterval(1000);
    connect(&m_ftmsNoDataTimer, &QTimer::timeout, this, &homeform::ftmsNoDataCheck);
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
    QObject::connect(home, SIGNAL(start_clicked()), this, SLOT(Start()));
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
    m_pelotonAutoStart.setSingleShot(true);
    connect(&m_pelotonAutoStart, &QTimer::timeout, this, [this]() {
        if (resumedProgramGoesOn()) {
            // an unfinished workout goes on since the class was found: ask first
            m_pelotonAskStart = true;
            emit changePelotonAskStart(pelotonAskStart());
            return;
        }
        if (paused) {
            qDebug() << "starting due to peloton auto start";
            Start_inner(true);
        }
        peloton_start_workout();
    });
    connect(this, &homeform::userProfileChanged, this, [this]() {
        m_pelotonLoginState = -1; // until the login of this profile
        emit pelotonLoginChanged(m_pelotonLoginState);
    });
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
    // empty: no adapter or no Nearby devices permission, there is no name to change
    if(!bluetoothName.isEmpty() && (bluetoothName.length() > 9 || !regex.match(bluetoothName).hasMatch())) {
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
    // before the fit folder is read: a workout saved there now gets into the history with the others
    checkUnfinishedWorkout();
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

// the floating window was closed from its bubble (FloatingBubble): closed here, as with the Close of its page
JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_FloatingWindowGFG_nativeOnFloatingClosed(JNIEnv *env, jclass clazz) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "floatingOpen", Qt::QueuedConnection);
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
// on macOS the writable dir is Downloads, on Windows it can be the current dir (windowsDataDir()), so a plain *.jpg
// would hit the user's own files.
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
        // and of the button that minimizes it and of its bubble
        QAndroidJniObject::callStaticMethod<void>(
            "org/cagnulen/qdomyoszwift/FloatingHandler", "setBubbleLabels",
            "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
            QAndroidJniObject::fromString(tr("Minimize window")).object<jstring>(),
            QAndroidJniObject::fromString(tr("QZ workout window, minimized")).object<jstring>(),
            QAndroidJniObject::fromString(tr("Peloton question waiting for an answer")).object<jstring>(),
            QAndroidJniObject::fromString(tr("Move to the other side")).object<jstring>(),
            QAndroidJniObject::fromString(tr("Close window")).object<jstring>());

        QAndroidJniObject javaHtmlFile = QAndroidJniObject::fromString(htmlFile);
        
        // false without the overlay permission: no window opened, so the next tap has to open it
        floating_open = QAndroidJniObject::callStaticMethod<jboolean>(
            "org/cagnulen/qdomyoszwift/FloatingHandler", "show", "(Landroid/content/Context;IIIILjava/lang/String;)Z",
            QtAndroid::androidContext().object(), 
            settings.value("template_inner_QZWS_port", 6666).toInt(),
            // in dp (migrateFloatingSize())
            settings.value(QZSettings::floating_width_v2, QZSettings::default_floating_width_v2).toInt(),
            settings.value(QZSettings::floating_height_v2, QZSettings::default_floating_height_v2).toInt(),
            settings.value(QZSettings::floating_transparency, QZSettings::default_floating_transparency).toInt(),
            javaHtmlFile.object<jstring>());
    } else {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/FloatingHandler", "hide", "()V");
        floating_open = false;
    }
    emit floatingWindowOpenChanged(floating_open);
#endif
}

void homeform::floatingRestyle() {
#ifdef Q_OS_ANDROID
    // the page of the floating window reads its theme only when it opens (floatingOpen() puts it in the
    // address): a change of theme, accent or look while the window is open closes it and opens it again
    if (floating_open) {
        // a minimized window stays minimized, also one open only for its question: closing it clears the flags. In
        // this order: an answer that minimizes the window meanwhile sets _minimized before it clears the other
        const jboolean minimized =
            QAndroidJniObject::getStaticField<jboolean>("org/cagnulen/qdomyoszwift/FloatingHandler",
                                                        "_minimizeAfterAnswer") ||
            QAndroidJniObject::getStaticField<jboolean>("org/cagnulen/qdomyoszwift/FloatingHandler", "_minimized");
        floatingOpen();
        QAndroidJniObject::setStaticField<jboolean>("org/cagnulen/qdomyoszwift/FloatingHandler", "_minimized",
                                                    minimized);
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


bool homeform::pelotonStartsByItself(bool autoStart, qint64 classStart, qint64 now, bool resumedProgram) {
    return autoStart && qAbs(classStart - now) < 180 && !resumedProgram;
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
    m_pelotonAutoStart.stop();
    if (pelotonStartsByItself(peloton_auto_start_with_intro || peloton_auto_start_without_intro,
                              pelotonHandler->start_time, QDateTime::currentSecsSinceEpoch(),
                              resumedProgramGoesOn())) {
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
            // one start for all the classes found meanwhile
            m_pelotonAutoStart.start(timer * 1000);
        }
    } else {
        m_pelotonAskStart = true;
        emit changePelotonAskStart(pelotonAskStart());
    }
}

void homeform::pelotonWorkoutChanged(const QString &name, const QString &instructor) {

}

#ifdef Q_OS_WIN
QString homeform::dataFolderLog;

namespace {
// the computer and the running copy of QZ the workout snapshot belongs to, set by windowsDataDir()
QString snapshotSuffix;
QScopedPointer<QLockFile> snapshotLock;

// Documents/QZ, as on Android. Earlier versions wrote to the current folder, usually the one of the program: a new
// version unpacked to another folder started with an empty history. Their files are copied from there
QString windowsDataDir() {
    const QString current = QDir::currentPath();
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString dir = documents + QStringLiteral("/QZ");
    // Windows can keep a program out of Documents (Controlled folder access), and qfit cannot open a file under a user
    // name that is not in the code page of the system: the current folder then, as before
    QTemporaryFile probe(dir + QStringLiteral("/XXXXXX.tmp"));
    if (documents.isEmpty() || QString::fromLocal8Bit(dir.toLocal8Bit()) != dir || !QDir().mkpath(dir) ||
        !probe.open()) {
        snapshotSuffix = DataFolder::snapshotSuffix(current, QString(), QDir::tempPath(), snapshotLock);
        homeform::dataFolderLog =
            QStringLiteral(" (no access to %1) workout snapshot %2").arg(dir, snapshotSuffix);
        return current + QStringLiteral("/");
    }
    const QByteArray id = QSysInfo::machineUniqueId().isEmpty() ? QSysInfo::machineHostName().toUtf8()
                                                                : QSysInfo::machineUniqueId();
    const QString computer =
        QString::fromLatin1(QCryptographicHash::hash(id, QCryptographicHash::Sha1).toHex().left(8));
    snapshotSuffix =
        DataFolder::snapshotSuffix(dir, QStringLiteral("-") + computer, QDir::tempPath(), snapshotLock);
    homeform::dataFolderLog = QStringLiteral(" workout snapshot ") + snapshotSuffix + QStringLiteral(";");
    // the message handler comes later: main() logs the result
    auto copyFrom = [&](const QString &from) {
        const DataFolder::Result r = DataFolder::copyFrom(from, dir, computer, snapshotSuffix);
        homeform::dataFolderLog += QStringLiteral(" from ") + from +
                                   QStringLiteral(": %1 copied, %2 failed, %3 videos left%4;")
                                       .arg(r.copied)
                                       .arg(r.failed)
                                       .arg(r.videos)
                                       .arg(r.saved ? QString() : QStringLiteral(", the time not saved"));
    };
    copyFrom(current);
    // a shortcut can start QZ in another folder. Not applicationDirPath(): -profile gets here before QApplication
    wchar_t program[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, program, MAX_PATH);
    const QString programDir = QFileInfo(QString::fromWCharArray(program, int(length))).absolutePath();
    if (programDir.compare(current, Qt::CaseInsensitive) != 0) {
        copyFrom(programDir);
    }
    return dir + QStringLiteral("/");
}
} // namespace
#endif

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
    static const QString dir = windowsDataDir();
    path = dir;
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

        // after Stop the workout is saved, or waits for the RPE answer with the snapshot of Stop()
        if (!stopped) {
            storeWorkoutSnapshot(Qt::QueuedConnection);
        }
    }
}

namespace {
// Shorter than this is a connection, not a workout to ask about
const int MIN_UNFINISHED_SECONDS = 60;
// Older than this is a finished workout: saved to the history without a question
const qint64 MAX_UNFINISHED_AGE_SECONDS = 4 * 3600;

uint32_t fitProcessFlag(bluetoothdevice *dev) {
    return qobject_cast<m3ibike *>(dev) ? QFIT_PROCESS_DISTANCENOISE
                                        : (qobject_cast<fitshowrower *>(dev) ? QFIT_PROCESS_SESSION_DISTANCE
                                                                             : QFIT_PROCESS_NONE);
}

QString fitFileNameFor(const QDateTime &time) {
    return homeform::getWritableAppDir() + QStringLiteral("fit/") +
           time.toString().replace(QStringLiteral(":"), QStringLiteral("_")) + QStringLiteral(".fit");
}

// Written to the end: a full disk leaves a FIT file shorter than its header says
bool fitFileIsWhole(const QString &filename) {
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray header = file.read(8);
    if (header.size() < 8) {
        return false;
    }
    const qint64 headerSize = quint8(header.at(0));
    const qint64 dataSize = qFromLittleEndian<quint32>(header.constData() + 4);
    return dataSize > 0 && file.size() >= headerSize + dataSize + 2; // 2: the CRC
}

// The totals a line of the session holds
struct LineTotals {
    double distance, calories, ascent, descent, elapsed, strokes, steps;
};
LineTotals lineTotals(bluetoothdevice *dev) {
    QSettings settings;
    const bool consoleDistance = settings.value(QZSettings::treadmill_direct_distance,
                                                QZSettings::default_treadmill_direct_distance).toBool() ||
                                 qobject_cast<fitshowrower *>(dev);
    LineTotals t;
    t.distance = consoleDistance ? dev->odometer() : dev->currentDistance1s().value();
    t.calories = dev->calories().value();
    t.ascent = dev->elevationGain().value();
    t.descent = dev->negativeElevationGain().value();
    t.elapsed = QTime(0, 0, 0, 0).secsTo(dev->elapsedTime());
    t.strokes = dev->deviceType() == ROWING ? static_cast<rower *>(dev)->currentStrokesCount().value() : 0;
    t.steps = dev->workoutState()
                  .value(dev->deviceType() == JUMPROPE ? QStringLiteral("jumps") : QStringLiteral("steps"))
                  .value;
    return t;
}

QString workoutFile(const QString &name) {
    const QString dir = homeform::getWritableAppDir();
#ifdef Q_OS_WIN
    return dir + name + snapshotSuffix + QStringLiteral(".dat");
#else
    return dir + name + QStringLiteral(".dat");
#endif
}
} // namespace

QString homeform::currentWorkoutFile() { return workoutFile(QStringLiteral("workout-current")); }

QString homeform::unfinishedWorkoutFile() { return workoutFile(QStringLiteral("workout-unfinished")); }

void homeform::storeWorkoutSnapshot(Qt::ConnectionType connection, const QString &replaces,
                                    const QString &equipmentName) {
    bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
    const int seconds = WorkoutSnapshot::secondsWithData(Session);
    if (!dev || !fitBackupThread->isRunning() || seconds < MIN_UNFINISHED_SECONDS || seconds == m_savedSeconds) {
        return;
    }
    // A replay continued after a restart would lose the mark that keeps it from the uploads
    if (WorkoutReplay::instance()->usedInSession()) {
        return;
    }
    WorkoutSnapshot s;
    s.savedAt = QDateTime::currentDateTime();
    s.deviceType = dev->deviceType();
    // while it connects, the driver does not know the name yet
    s.deviceName = equipmentName.isEmpty() ? dev->bluetoothDevice.name() : equipmentName;
    s.processFlag = fitProcessFlag(dev);
    s.sport = stravaPelotonWorkoutType;
    s.activityName = stravaPelotonActivityName;
    s.instructorName = stravaPelotonInstructorName;
    s.workoutName = stravaWorkoutName;
    if (pelotonHandler && !pelotonHandler->current_ride_id.isEmpty()) {
        s.pelotonRideId = pelotonHandler->current_ride_id;
        s.pelotonUrl = pelotonHandler->getPelotonWorkoutUrl();
    } else {
        s.pelotonRideId = m_resumedPelotonRideId;
        s.pelotonUrl = m_resumedPelotonUrl;
    }
    s.metrics = dev->workoutState();
    s.session = Session;
    if (trainProgram) {
        s.program = trainProgram->state();
        if (s.program.isRoute()) {
            s.routeFile = gpxRouteFile;
        }
    }
    QMetaObject::invokeMethod(fitBackupWriter, "writeWorkoutSnapshot", connection,
                              Q_ARG(QString, currentWorkoutFile()), Q_ARG(WorkoutSnapshot, s),
                              Q_ARG(QString, replaces));
}

void homeform::discardWorkoutSnapshot(Qt::ConnectionType connection) {
    if (fitBackupThread->isRunning()) {
        QMetaObject::invokeMethod(fitBackupWriter, "removeFile", connection, Q_ARG(QString, currentWorkoutFile()));
    }
}

void homeform::checkUnfinishedWorkout() {
    const QString unfinished = unfinishedWorkoutFile();
    m_unfinishedWorkout = WorkoutSnapshot::takeInterrupted(
        currentWorkoutFile(), unfinished,
        [this](const WorkoutSnapshot &earlier) { return saveWorkoutToHistory(earlier); });
    if (m_unfinishedWorkout.isEmpty()) {
        return;
    }
    const qint64 age = m_unfinishedWorkout.savedAt.secsTo(QDateTime::currentDateTime());
    qDebug() << "unfinished workout:" << m_unfinishedWorkout.savedAt << "lines"
             << m_unfinishedWorkout.session.count() << "age" << age << "s";
    if (age >= 0 && age <= MAX_UNFINISHED_AGE_SECONDS) {
        return; // requestUnfinishedWorkout() asks
    }
    if (saveWorkoutToHistory(m_unfinishedWorkout)) {
        QFile::remove(unfinished);
        setToastRequested(tr("The unfinished workout was saved to the history."));
    }
    m_unfinishedWorkout = WorkoutSnapshot();
}

bool homeform::saveWorkoutToHistory(const WorkoutSnapshot &workout, QString *filename) {
    const QString file = fitFileNameFor(workout.savedAt);
    QString name;
    if (!workout.activityName.isEmpty() && !workout.instructorName.isEmpty()) {
        name = workout.activityName + QStringLiteral(" - ") + workout.instructorName;
    }
    qfit::save(file, workout.session, workout.deviceType, workout.processFlag, workout.sport, name,
               workout.deviceName, workout.pelotonRideId.isEmpty() ? QStringLiteral("QZ") : QStringLiteral("PELOTON"),
               workout.pelotonRideId, workout.pelotonUrl, QString());
    if (filename) {
        *filename = file;
    }
    const bool saved = fitFileIsWhole(file);
    qDebug() << "unfinished workout: saved to the history" << saved << file;
    return saved;
}

void homeform::setUnfinishedWorkoutRequested(bool value) {
    if (m_unfinishedWorkoutRequested != value) {
        m_unfinishedWorkoutRequested = value;
        emit unfinishedWorkoutRequestedChanged();
    }
}

QString homeform::unfinishedWorkoutText() const {
    if (m_unfinishedWorkout.isEmpty()) {
        return QString();
    }
    QSettings settings;
    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const SessionLine &last = m_unfinishedWorkout.session.constLast();
    QStringList numbers;
    numbers.append(QTime(0, 0, 0).addSecs(last.elapsedTime)
                       .toString(last.elapsedTime < 3600 ? QStringLiteral("m:ss") : QStringLiteral("h:mm:ss")));
    const double km = m_unfinishedWorkout.metrics.value(QStringLiteral("distance")).value;
    if (km > 0) {
        numbers.append(QString::number(miles ? km * 0.621371 : km, 'f', 2) + QLatin1Char(' ') +
                       (miles ? tr("mi") : tr("km")));
    }
    if (last.calories > 0) {
        numbers.append(QString::number(qRound(last.calories)) + QLatin1Char(' ') +
                       QCoreApplication::translate("WorkoutsHistory", "kcal"));
    }
    //: %1: date and time the workout started, %2: its time, distance and calories so far
    const QString workout = tr("The workout of %1 was interrupted: %2.")
                                .arg(QLocale().toString(m_unfinishedWorkout.session.constFirst().time,
                                                        QLocale::ShortFormat),
                                     numbers.join(QStringLiteral(", ")));
    const QString program = unfinishedProgramText();
    return program.isEmpty() ? workout : workout + QLatin1Char('\n') + program;
}

bool homeform::unfinishedProgramGoesOn() const {
    return !m_unfinishedWorkout.program.isEmpty() && (!trainProgram || trainProgram->rows.isEmpty()) &&
           !(pelotonHandler && pelotonHandler->isWorkoutInProgress());
}

QString homeform::unfinishedProgramText() const {
    if (!unfinishedProgramGoesOn()) {
        return QString();
    }
    QSettings settings;
    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const double unit = miles ? 0.621371 : 1.0;
    const trainprogram::State &program = m_unfinishedWorkout.program;
    if (program.isRoute()) {
        double done = program.currentStepDistance, total = 0;
        for (int i = 0; i < program.rows.size(); i++) {
            const double km = qMax(0.0, program.rows.at(i).distance);
            total += km;
            if (i < program.currentStep) {
                done += km;
            }
        }
        //: a GPX route. %1: the distance covered, %2: the length of the route, %3: the unit, km or mi
        return tr("Route: %1 of %2 %3.")
            .arg(QString::number(qMin(done, total) * unit, 'f', 2), QString::number(total * unit, 'f', 2),
                 miles ? tr("mi") : tr("km"));
    }
    const trainrow &row = program.currentRow();
    QStringList targets;
    if (row.forcespeed && row.speed > 0) {
        targets.append(QString::number(row.speed * unit, 'f', 1) + QLatin1Char(' ') +
                       (miles ? QCoreApplication::translate("WebTranslations", "mph")
                              : QCoreApplication::translate("WebTranslations", "km/h")));
    }
    if (m_unfinishedWorkout.deviceType == TREADMILL && row.inclination > -200) {
        targets.append(QString::number(row.inclination, 'f', 1) + QLatin1Char('%'));
    }
    if (row.power > 0) {
        targets.append(QString::number(row.power) + QLatin1Char(' ') +
                       QCoreApplication::translate("WebTranslations", "W"));
    }
    const int step = trainprogram::logicalSteps(program.rows, program.currentStep + 1);
    const int steps = trainprogram::logicalSteps(program.rows, program.rows.size());
    if (targets.isEmpty()) {
        return tr("Training program: step %1 of %2.").arg(step).arg(steps);
    }
    //: %3: the targets of the step, e.g. 12.0 km/h, 2.0%
    return tr("Training program: step %1 of %2, %3.").arg(step).arg(steps).arg(targets.join(QStringLiteral(", ")));
}

void homeform::resumeTrainingProgram() {
    const trainprogram::State &program = m_unfinishedWorkout.program;
    delete trainProgram;
    trainProgram = new trainprogram(QList<trainrow>(), bluetoothManager);
    trainProgram->resume(program);
    m_resumedProgram = trainProgram;
    if (program.isRoute()) {
        QString route = m_unfinishedWorkout.routeFile;
        if (!route.isEmpty() && !QFile::exists(route)) {
            // the folder of QZ may have moved, e.g. with an update on iOS
            route = getWritableAppDir() + "gpx/" + QFileInfo(route).fileName();
        }
        if (QFile::exists(route)) {
            gpxRouteFile = route;
        }
        setMapsVisible(true);
    }
    trainProgramSignals();
}

void homeform::requestUnfinishedWorkout() {
    if (!m_unfinishedWorkout.isEmpty() && !m_resumeWhenConnected) {
        setUnfinishedWorkoutRequested(true);
    }
}

void homeform::dismissUnfinishedWorkout() {
    setUnfinishedWorkoutRequested(false);
    m_unfinishedWorkout = WorkoutSnapshot();
}

void homeform::answerUnfinishedWorkout(bool resume) {
    if (!m_unfinishedWorkoutRequested) {
        return;
    }
    setUnfinishedWorkoutRequested(false);
    if (!resume) {
        saveUnfinishedWorkout();
    } else if (bluetoothManager && bluetoothManager->device()) {
        resumeUnfinishedWorkout(bluetoothManager->device()->bluetoothDevice.name());
    } else {
        m_resumeWhenConnected = true;
        setToastRequested(tr("The workout continues once the equipment is connected."));
    }
}

// To the workout history only: from there it can be uploaded, or deleted
bool homeform::saveUnfinishedWorkout() {
    QString filename;
    const bool saved = saveWorkoutToHistory(m_unfinishedWorkout, &filename);
    if (saved) {
        QFile::remove(unfinishedWorkoutFile());
        if (fitProcessor && workoutModel) {
            fitProcessor->processFile(filename);
            workoutModel->refresh();
        }
        setToastRequested(tr("The unfinished workout was saved to the history."));
    }
    m_unfinishedWorkout = WorkoutSnapshot();
    return saved;
}

void homeform::resumeUnfinishedWorkout(const QString &equipmentName) {
    const bool connecting = m_resumeWhenConnected;
    m_resumeWhenConnected = false;
    bluetoothdevice *dev = bluetoothManager->device();
    if (dev->deviceType() != m_unfinishedWorkout.deviceType) {
        qDebug() << "unfinished workout: another type of equipment" << m_unfinishedWorkout.deviceType
                 << dev->deviceType();
        saveUnfinishedWorkout();
        return;
    }

    // What was recorded before the answer: a workout under way is joined to the interrupted one. Anything else is
    // dropped: a stopped workout is saved already, the seconds of an idle machine are nothing to keep
    if (stopped || !m_sessionHasData) {
        dev->clearStats();
        Session.clear();
    }
    while (!Session.isEmpty() && !WorkoutSnapshot::hasData(Session.constFirst())) {
        Session.removeFirst();
    }
    const bool underWay = !Session.isEmpty();
    const LineTotals before = lineTotals(dev);
    const double odometerBefore = dev->odometer();
    dev->resumeWorkout(m_unfinishedWorkout.metricsFor(equipmentName),
                       underWay ? m_sessionBaseline : dev->workoutCounters());
    m_goalText.clear(); // a goal reached before the restart is not reached again
    const LineTotals after = lineTotals(dev);
    if (trainProgram) {
        trainProgram->odometerJumped(dev->odometer() - odometerBefore);
    }
    // Between the interrupted workout and the totals now: the console may have sent the total it kept, or started
    // again from zero, only after the first of these lines
    const SessionLine last = m_unfinishedWorkout.session.constLast();
    const auto joined = [](double interrupted, double line, double before, double after) {
        return qMax(interrupted, qMin(after, line + after - before));
    };
    for (SessionLine &line : Session) {
        line.distance = joined(last.distance, line.distance, before.distance, after.distance);
        line.calories = joined(last.calories, line.calories, before.calories, after.calories);
        line.elevationGain = joined(last.elevationGain, line.elevationGain, before.ascent, after.ascent);
        line.negativeElevationGain =
            joined(last.negativeElevationGain, line.negativeElevationGain, before.descent, after.descent);
        line.elapsedTime = joined(last.elapsedTime, line.elapsedTime, before.elapsed, after.elapsed);
        line.totalStrokes = joined(last.totalStrokes, line.totalStrokes, before.strokes, after.strokes);
        line.stepCount = joined(last.stepCount, line.stepCount, before.steps, after.steps);
    }
    m_nextLineAfterInterruption = !underWay;
    if (underWay) {
        Session.first().afterInterruption = true;
    }
    Session = m_unfinishedWorkout.session + Session;
    m_sessionHasData = true;
    m_savedSeconds = 0;
    currentUpdateJitter = 0;
    qDebug() << "unfinished workout: continued, lines" << Session.count() << "under way" << underWay;

    if (!pelotonHandler || !pelotonHandler->isWorkoutInProgress()) {
        stravaPelotonActivityName = m_unfinishedWorkout.activityName;
        stravaPelotonInstructorName = m_unfinishedWorkout.instructorName;
        stravaPelotonWorkoutType = m_unfinishedWorkout.sport;
        if (stravaWorkoutName.isEmpty()) {
            stravaWorkoutName = m_unfinishedWorkout.workoutName;
        }
        m_resumedPelotonRideId = m_unfinishedWorkout.pelotonRideId;
        m_resumedPelotonUrl = m_unfinishedWorkout.pelotonUrl;
        emit workoutNameChanged(workoutName());
        emit instructorNameChanged(instructorName());
    }

    if (!underWay) {
        // Paused with the numbers it had, until Start or until the belt moves (update()). The equipment gets no
        // command: it may be standing, or moving already
        paused = true;
        stopped = false;
        m_resumeHeld = true;
        m_resumedDevice = dev;
        dev->setPaused(true);
        emit workoutEventStateChanged(bluetoothdevice::PAUSED);
        emit workoutStateChanged();
    }
    if (unfinishedProgramGoesOn()) {
        const QString program = unfinishedProgramText();
        resumeTrainingProgram();
        setToastRequested(underWay ? program : program + QLatin1Char('\n') + tr("Press Start to go on."));
    }
    emit workoutHistoryChanged();
    emit workoutStartDateChanged(workoutStartDate());
    // connecting right now: the charts still hold the last equipment, maybe deleted. bluetoothDeviceConnected() does it
    if (!connecting) {
        innerTemplateManager->continueSession(Session);
        userTemplateManager->continueSession(Session);
    }

    // the file of the interrupted workout goes only once the joined one is written
    storeWorkoutSnapshot(Qt::QueuedConnection, unfinishedWorkoutFile(), equipmentName);
    if (!m_resumeHeld) {
        m_unfinishedWorkout = WorkoutSnapshot();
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

QString homeform::workoutStartDateSpoken() {
    return Session.isEmpty() ? QString() : WebTranslation::spokenDateTime(Session.constFirst().time);
}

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
    // "Nearby devices" is the name of the permission in Android. Two short lines: a long one is cut
    if (bluetoothManager->startedWithoutPermission())
        return tr("Allow \"Nearby devices\"\nand restart QZ");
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
    return bluetoothManager && !bluetoothManager->device() &&
           (bluetoothManager->bluetoothOff() || bluetoothManager->startedWithoutPermission());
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

QString homeform::machineHeartRateOfferText(int heart) const {
    if (m_machineHeartRateOfferFound)
        //: %1 is the name of the heart rate sensor, %2 the heart rate. Heart Rate Options is a section of the settings.
        return tr("%1 (HR sensor): no heart rate. The machine sends a heart rate of %2 bpm. Use it instead? You can choose the sensor again in Heart Rate Options.")
            .arg(m_machineHeartRateOfferSensor, QString::number(heart));
    //: %1 is the name of the heart rate sensor, %2 the heart rate. Heart Rate Options is a section of the settings.
    return tr("%1 (HR sensor) not found. The machine sends a heart rate of %2 bpm. Use it instead? You can choose the sensor again in Heart Rate Options.")
        .arg(m_machineHeartRateOfferSensor, QString::number(heart));
}

bool homeform::offerMachineHeartRate(const QString &sensorName, bool found) {
    QSettings settings;
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    const int heart = device ? device->unusedDeviceHeart() : 0;
    // with ANT+ on, the heart rate comes from its own sensor
    if (heart <= 0 || settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        return false;
    // the heart rate comes from somewhere else (a watch): nothing to replace. An older value is only left on the tile
    metric shown = device->currentHeart();
    if (shown.value() > 0 && shown.lastChanged().msecsTo(QDateTime::currentDateTimeUtc()) < 5000)
        return false;
    qDebug() << "machine heart rate offered:" << heart << "instead of" << sensorName;
    m_machineHeartRateOfferSensor = sensorName;
    m_machineHeartRateOfferFound = found;
    m_machineHeartRateOfferHeart = heart;
    m_machineHeartRateOfferSequence = shown.updateSequence();
    const QString text = machineHeartRateOfferText(heart);
    m_machineHeartRateOffer = QVariantMap{{QStringLiteral("text"), text}, {QStringLiteral("spoken"), text}};
    emit machineHeartRateOfferChanged();
    // the toast it replaces is announced too
    announceForAccessibility(text);
    return true;
}

void homeform::withdrawMachineHeartRateOffer(const QString &reason) {
    if (m_machineHeartRateOffer.isEmpty())
        return;
    qDebug() << "machine heart rate offer: withdrawn," << reason;
    m_machineHeartRateOffer.clear();
    emit machineHeartRateOfferChanged();
}

// Every second: the heart rate in the bar is the one of now, and the bar goes when there is nothing to offer any more
void homeform::updateMachineHeartRateOffer() {
    if (m_machineHeartRateOffer.isEmpty())
        return;
    QSettings settings;
    bluetoothdevice *device = bluetoothManager->device();
    // longer than for the offer itself: hands taken off the handlebar sensors for a moment don't close the bar
    const int heart = device ? device->unusedDeviceHeart(10000) : 0;
    if (settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
            .toString()
            .startsWith(QStringLiteral("Disabled"))) {
        withdrawMachineHeartRateOffer(QStringLiteral("no sensor is chosen"));
    } else if (heart <= 0) {
        withdrawMachineHeartRateOffer(QStringLiteral("the machine sends no heart rate"));
    } else if (device->currentHeart().value() > 0 &&
               device->currentHeart().updateSequence() != m_machineHeartRateOfferSequence) {
        // written since the bar appeared: a value left from before the sensor was chosen is not a heart rate that comes
        withdrawMachineHeartRateOffer(QStringLiteral("the heart rate comes"));
    } else if (heart != m_machineHeartRateOfferHeart) {
        m_machineHeartRateOfferHeart = heart;
        m_machineHeartRateOffer[QStringLiteral("text")] = machineHeartRateOfferText(heart);
        emit machineHeartRateOfferChanged();
    }
}

void homeform::machineHeartRateUse() {
    withdrawMachineHeartRateOffer(QStringLiteral("Use the machine"));
    QSettings settings;
    settings.setValue(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name);
    emit heartRateSensorChosenFromOffer(QZSettings::default_heart_rate_belt_name);
    reconnectHeartRateBelt(QZSettings::default_heart_rate_belt_name);
}

void homeform::machineHeartRateDismiss() { withdrawMachineHeartRateOffer(QStringLiteral("Not now")); }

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
    const bool ftmsHint = hint == UnknownFtmsHint || hint == NoDataFtmsHint;
    // every search finds the machine again: one bar at a time, and not after Not now
    if (ftmsHint && (!m_consoleTypeHint.isEmpty() || m_ftmsHintsClosed.contains(deviceName)))
        return;
    QVariantMap value;
    value.insert(QStringLiteral("hint"), hint);
    value.insert(QStringLiteral("name"), deviceName);
    // Toorx FTMS Bike: the iConsole hints only
    value.insert(QStringLiteral("ftms"), !ftmsHint && hint != horizontreadmill::BikeDataConsoleTypeHint &&
                                             trxappgateusbtreadmill::consoleTypeHintOffersFtms(deviceName));
    m_consoleTypeHint = value;
    emit consoleTypeHintChanged();
}

void homeform::consoleTypeHintDismiss(bool dontAskAgain) {
    const QString deviceName = m_consoleTypeHint.value(QStringLiteral("name")).toString();
    const int hint = m_consoleTypeHint.value(QStringLiteral("hint")).toInt();
    qDebug() << "console type hint:" << deviceName << (dontAskAgain ? "Don't ask again" : "closed");
    m_ftmsHintsClosed.insert(deviceName);
    m_consoleTypeHint.clear();
    emit consoleTypeHintChanged();
    if (hint == MachineWorksHint) {
        // Don't ask again and Send log: the machine is done with. It is not a console to be silent about
        if (dontAskAgain) {
            QSettings().setValue(QZSettings::ftms_hint_device, QZSettings::default_ftms_hint_device);
            emit ftmsHintDeviceSaved(QZSettings::default_ftms_hint_device);
        }
        return;
    }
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

void homeform::ftmsHintChoose() {
    const QString deviceName = m_consoleTypeHint.value(QStringLiteral("name")).toString();
    QSettings().setValue(QZSettings::ftms_hint_device, deviceName);
    emit ftmsHintDeviceSaved(deviceName);
    consoleTypeHintDismiss(false);
}

void homeform::ftmsHintHomeShown(bool shown) {
    m_ftmsHintHome = shown;
    m_ftmsNoDataSeconds = 0;
    const int hint = m_consoleTypeHint.value(QStringLiteral("hint")).toInt();
    if (!shown || (hint != UnknownFtmsHint && hint != NoDataFtmsHint))
        return;
    const QString manualDevice =
        QSettings().value(QZSettings::filter_device, QZSettings::default_filter_device).toString();
    // the hint 4 was about the strongest one, and the wizard chose another
    const bool anotherChosen =
        hint == UnknownFtmsHint && !manualDevice.isEmpty() && !manualDevice.startsWith(QStringLiteral("Disabled")) &&
        manualDevice.compare(m_consoleTypeHint.value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) != 0;
    if (anotherChosen || bluetooth::ftmsMachineChosen()) {
        m_consoleTypeHint.clear();
        emit consoleTypeHintChanged();
    }
}

// Started by deviceConnected(), every second until the first data
void homeform::ftmsNoDataCheck() {
    const bool connected = supportDeviceConnected();
    const bool data = connected && (supportMetricsActive() || bluetoothManager->device()->currentCadence().value() > 0);
    if (data)
        m_ftmsNoDataTimer.stop();
    if (!connected || data) {
        // the machine works, the rider had only not started yet; or it is not connected any more
        m_ftmsNoDataSeconds = 0;
        if (m_consoleTypeHint.value(QStringLiteral("hint")).toInt() == NoDataFtmsHint) {
            m_consoleTypeHint.clear();
            emit consoleTypeHintChanged();
        }
        return;
    }
    // in the wizard or in the settings nobody is exercising
    if (!m_ftmsHintHome)
        return;
    m_ftmsNoDataSeconds++;
    // once per stay on the home page: the timer goes on only to take the bar away. The driver may have turned FTMS
    // Bike, FTMS Treadmill or another setting on by itself meanwhile, and asks to restart QZ (fitplusbike,
    // fitshowtreadmill)
    if (m_ftmsNoDataSeconds == ftmsNoDataSeconds && m_restartsToApply.isEmpty() && !bluetooth::ftmsMachineChosen() &&
        bluetooth::advertisesFtms(bluetoothManager->device()->bluetoothDevice, bluetooth::ftmsAdvertisers()))
        consoleTypeHintFound(NoDataFtmsHint, bluetoothManager->device()->bluetoothDevice.name());
}

// After a workout with data on the machine whose type was chosen on the bar: its name and log let QZ connect it by
// itself for everyone. Only while there is a log to send, and once stopped: not on Save FIT in the middle of a
// workout. Any answer but Not now forgets the machine. True while the answer is still to come
bool homeform::offerMachineWorksHint() {
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (!device)
        return false;
    QSettings settings;
    const QString name = device->bluetoothDevice.name();
    if (name.isEmpty() ||
        name != settings.value(QZSettings::ftms_hint_device, QZSettings::default_ftms_hint_device).toString() ||
        !bluetooth::ftmsMachineChosen(name) ||
        !(firstSetupLog || settings.value(QZSettings::log_debug, QZSettings::default_log_debug).toBool()))
        return false;
    if (stopped && m_consoleTypeHint.isEmpty()) {
        m_consoleTypeHint.insert(QStringLiteral("hint"), MachineWorksHint);
        m_consoleTypeHint.insert(QStringLiteral("name"), name);
        emit consoleTypeHintChanged();
    }
    return true;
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

// Not QAccessible::isActive(): on Android Qt turns that on for any accessibility service (a password
// manager too), and on iOS once for the whole session. Only TalkBack turns touch exploration on
bool homeform::touchExplorationActive() const {
#ifdef Q_OS_ANDROID
    return QAndroidJniObject::callStaticMethod<jboolean>(
        "org/cagnulen/qdomyoszwift/CustomQtActivity", "touchExplorationOn", "(Landroid/content/Context;)Z",
        QtAndroid::androidActivity().object<jobject>());
#else
    return false;
#endif
}

// A notice has nothing to press, so no focus goes to it (main.cpp, findPopupFocus) and it is not read:
// the text is announced instead. The classic texts break their lines with <br>: read as plain text
void homeform::announceNotice(const QString &text) {
    const QString plain = Qt::mightBeRichText(text) ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
    if (plain.trimmed().isEmpty())
        return;
    // the same announcement as a toast (Android and iOS); nothing without a screen reader
    announceForAccessibility(plain.simplified());
}

namespace {

template <typename... Drivers> bool isOneOf(bluetoothdevice *device) {
    return (dynamic_cast<Drivers *>(device) || ...);
}

// connected() of these drivers says nothing: it is always true (serial, USB, ANT+, ADB, the native iOS code) or
// always the false of the base class
bool connectionStateMissing(bluetoothdevice *device) {
#ifdef Q_OS_IOS
    if (isOneOf<eliteariafan, zwiftclickremote>(device))
        return true;
    if (isOneOf<echelonconnectsport>(device) &&
        QSettings().value(QZSettings::ios_btdevice_native, QZSettings::default_ios_btdevice_native).toBool())
        return true;
#else
    if (isOneOf<computrainerbike, kettlerusbbike, freebeatbike, csaferower, technogymmyruntreadmillrfcomm>(device))
        return true;
#endif
    // looks for ConnectedState, which lasts only until the services are discovered: false during the ride
    if (isOneOf<kettlerracersbike>(device))
        return true;
    return isOneOf<antbike, android_antbike, pelotonbike, nordictrackifitadbtreadmill, nordictrackifitadbbike,
                   nordictrackifitadbelliptical, nordictrackifitadbrower, iconceptbike, iconceptelliptical,
                   toorxtreadmill>(device);
}

CurrentSetup::Link linkOf(bluetoothdevice *device) {
    if (isOneOf<fakebike, fakeelliptical, fakerower, faketreadmill>(device))
        return CurrentSetup::Simulated;
    if (connectionStateMissing(device))
        return CurrentSetup::Unknown;
    return device->connected() ? CurrentSetup::Connected : CurrentSetup::NotConnected;
}

} // namespace

// Reads the live objects. The settings only tell which sensors are chosen, so that a chosen one that is not
// connected is shown too; they never stand for something that works
CurrentSetup::Snapshot homeform::currentSetupSnapshot() {
    CurrentSetup::Snapshot setup;
    if (!bluetoothManager)
        return setup;

    QSettings settings;
    const auto isOn = [&settings](const QString &key, bool defaultValue) {
        return settings.value(key, defaultValue).toBool();
    };
    bluetoothdevice *device = bluetoothManager->device();

    if (device) {
        setup.trainer = true;
        setup.trainerType = device->deviceType();
        setup.trainerName = device->bluetoothDevice.name();
        setup.trainerAddress = bluetooth::deviceAddress(device->bluetoothDevice);
        setup.trainerLink = linkOf(device);
    } else {
        setup.trainerName = bluetoothManager->gymModeDevice();
        if (bluetoothManager->startedWithoutPermission())
            setup.search = CurrentSetup::NoPermission;
        else if (bluetoothManager->bluetoothOff())
            setup.search = CurrentSetup::BluetoothOff;
        else if (bluetoothManager->isSearching() || bluetoothManager->nextSearchMs())
            setup.search = CurrentSetup::Searching;
    }

    const auto accessories = bluetoothManager->accessories();
    for (const auto &accessory : accessories) {
        CurrentSetup::Sensor sensor;
        sensor.kind = accessory.first;
        sensor.name = accessory.second->bluetoothDevice.name();
        sensor.address = bluetooth::deviceAddress(accessory.second->bluetoothDevice);
        sensor.link = linkOf(accessory.second);
        setup.sensors.append(sensor);
    }

    // chosen in the settings, but not found yet
    const auto addChosen = [&setup, &settings](CurrentSetup::SensorKind kind, const QString &key,
                                               const QString &defaultValue, bool isTrainer) {
        const QString name = settings.value(key, defaultValue).toString();
        if (name.isEmpty() || name.startsWith(QStringLiteral("Disabled")))
            return;
        for (const CurrentSetup::Sensor &found : qAsConst(setup.sensors)) {
            if (found.kind == kind)
                return;
        }
        CurrentSetup::Sensor sensor;
        sensor.kind = kind;
        sensor.name = name;
        sensor.isTrainer = isTrainer;
        sensor.found = false;
        setup.sensors.append(sensor);
    };
    const QString speedSensor =
        settings.value(QZSettings::speed_sensor_name, QZSettings::default_speed_sensor_name).toString();
    const bool speedSensorAsBike = isOn(QZSettings::speed_sensor_as_bike, QZSettings::default_speed_sensor_as_bike) &&
                                   !speedSensor.isEmpty() && !speedSensor.startsWith(QStringLiteral("Disabled"));
    addChosen(CurrentSetup::HeartRate, QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name,
              false);
    addChosen(CurrentSetup::Cadence, QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name,
              !speedSensorAsBike &&
                  (isOn(QZSettings::cadence_sensor_as_bike, QZSettings::default_cadence_sensor_as_bike) ||
                   isOn(QZSettings::cadence_sensor_as_treadmill, QZSettings::default_cadence_sensor_as_treadmill)));
    addChosen(CurrentSetup::Power, QZSettings::power_sensor_name, QZSettings::default_power_sensor_name,
              isOn(QZSettings::power_sensor_as_bike, QZSettings::default_power_sensor_as_bike) ||
                  isOn(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill));
    // with ss2k_peloton on bluetooth.cpp does not connect it
    if (!isOn(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton))
        addChosen(CurrentSetup::SmartSpin2k, QZSettings::ftms_accessory_name, QZSettings::default_ftms_accessory_name,
                  false);
    addChosen(CurrentSetup::EliteRizer, QZSettings::elite_rizer_name, QZSettings::default_elite_rizer_name, false);
    addChosen(CurrentSetup::EliteSterzo, QZSettings::elite_sterzo_smart_name,
              QZSettings::default_elite_sterzo_smart_name, false);

#if defined(Q_OS_ANDROID) || (defined(Q_OS_IOS) && !defined(IO_UNDER_QT))
    // Heart rate that comes without a connection QZ can see: only its last value is known. The source is chosen as in
    // bluetoothdevice::update_hr_from_external()
    const auto addHeart = [&setup](CurrentSetup::SensorKind kind, int lastValue) {
        CurrentSetup::Sensor sensor;
        sensor.kind = kind;
        sensor.link = CurrentSetup::Unknown;
        sensor.lastValue = lastValue;
        setup.sensors.append(sensor);
    };
    const bool noBelt = settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
                            .toString()
                            .startsWith(QStringLiteral("Disabled"));
    const bool garmin = noBelt && isOn(QZSettings::garmin_companion, QZSettings::default_garmin_companion);
#endif
#ifdef Q_OS_ANDROID
    const bool ant = isOn(QZSettings::ant_heart, QZSettings::default_ant_heart);
    if (ant)
        addHeart(CurrentSetup::AntHeart, KeepAwakeHelper::heart());
    if (garmin) {
        addHeart(CurrentSetup::GarminHeart,
                 QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/Garmin", "getHR", "()I"));
    } else if (noBelt && !ant && wearHeartUsed) {
        const int heart = QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/WearableController",
                                                                    "getHeart", "()I");
        if (heart > 0) // without a value there may be no watch at all
            addHeart(CurrentSetup::WearHeart, heart);
    }
#elif defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    lockscreen watch;
    if (garmin)
        addHeart(CurrentSetup::GarminHeart, watch.getHR());
    else if (noBelt && watch.heartRate() > 0)
        addHeart(CurrentSetup::AppleWatchHeart, int(watch.heartRate()));
#endif

    setup.virtualEnabled = isOn(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled);
    if (virtualdevice *virtualDevice = device ? device->VirtualDevice() : nullptr) {
        setup.virtualKind = dynamic_cast<virtualbike *>(virtualDevice)        ? CurrentSetup::VirtualBike
                            : dynamic_cast<virtualtreadmill *>(virtualDevice) ? CurrentSetup::VirtualTreadmill
                            : dynamic_cast<virtualrower *>(virtualDevice)     ? CurrentSetup::VirtualRower
                                                                              : CurrentSetup::UnknownVirtual;
        setup.virtualProtocol = virtualDevice->protocol();
        setup.virtualName = virtualDevice->advertisedName();
        setup.virtualHeart = virtualDevice->heartRoute();
        setup.virtualGarmin = virtualDevice->garminUse();
#ifdef Q_OS_WIN
        // Qt, 6 too, cannot advertise on Windows (qlowenergycontroller_winrt.cpp, startAdvertising)
        setup.virtualProtocol.clear();
#endif
#ifdef Q_OS_ANDROID
        if (!setup.virtualProtocol.isEmpty()) { // its Bluetooth is used
            setup.virtualBluetoothOff = virtualdevice::bluetoothOff();
            // the GATT server could not be opened, or bluetooth_relaxed stopped the data
            setup.virtualStopped = !virtualDevice->connected();
            QStringList ownLinks{device->bluetoothDevice.address().toString()};
            for (const auto &accessory : accessories)
                ownLinks << accessory.second->bluetoothDevice.address().toString();
            setup.virtualLink =
                CurrentSetup::appLink(virtualDevice->appLinks(), virtualdevice::linkedDevices(), ownLinks);
        }
#else
        setup.virtualLink = !virtualDevice->appConnectionKnown() ? CurrentSetup::Unknown
                            : virtualDevice->appConnected()      ? CurrentSetup::Connected
                                                                 : CurrentSetup::NotConnected;
#endif
        if (const DirconManager *dircon = virtualDevice->dircon()) {
            setup.dircon.used = true;
            if (const DirconProcessor *service = dircon->serviceInUse()) {
                setup.dircon.name = service->name();
                setup.dircon.listening = service->isListening();
                setup.dircon.clients = service->clientsCount();
            }
        }
    }
#ifdef Q_OS_IOS
    // the drivers, but for the treadmills, then start the native virtual bike themselves
    // (lockscreen::virtualbike_ios()), without an object, once the trainer is connected
    else if (device && setup.trainerType != TREADMILL && setup.trainerLink != CurrentSetup::NotConnected &&
             isOn(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround) &&
             isOn(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor))
        setup.virtualKind = CurrentSetup::UnknownVirtual;
#endif

    const MyWhooshLink *openBikeControl = MyWhooshLink::instance();
    if (openBikeControl && openBikeControl->isEnabled()) {
        setup.openBikeControl.used = true;
        setup.openBikeControl.listening = openBikeControl->isRunning();
        setup.openBikeControl.clients = openBikeControl->clientsCount();
    }

    // main.cpp makes it a child of the bluetooth object, when a host is set
    if (const MQTTPublisher *mqtt = bluetoothManager->findChild<MQTTPublisher *>()) {
        setup.mqtt = true;
        setup.mqttHost = mqtt->host();
        setup.mqttConnected = mqtt->isConnected();
    }

    setup.pelotonLogin = pelotonLogin();
    setup.today = QDate::currentDate();
    setup.locale = appLocale();
    setup.previousDevices = m_previousDevices;
    return setup;
}

// A file, not a setting: the settings page keeps a copy of every setting and would write an old list back
static QString previousDevicesFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/previous-devices.json");
}

// Beside it, not in it: an older QZ reads the list as well
QString homeform::lastMachineFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/last-machine.txt");
}

QList<CurrentSetup::Device> homeform::loadPreviousDevices() {
    QFile file(previousDevicesFile());
    return file.open(QIODevice::ReadOnly) ? CurrentSetup::devicesFromJson(file.readAll())
                                          : QList<CurrentSetup::Device>();
}

void homeform::savePreviousDevices() {
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    QSaveFile file(previousDevicesFile());
    if (!file.open(QIODevice::WriteOnly) || file.write(CurrentSetup::devicesToJson(m_previousDevices)) < 0 ||
        !file.commit())
        qDebug() << "previous devices not saved" << file.fileName() << file.errorString();
}

// Every second: a device is written once a day, when it is connected, not when it is only found. A driver without a
// connection state (connectionStateMissing()) is written as soon as QZ uses it. A driver that keeps no Bluetooth name
// (USB, ANT+, some of the native iOS ones) is not written
void homeform::saveConnectedDevices() {
    if (!bluetoothManager)
        return;
    const QDate today = QDate::currentDate();
    QList<CurrentSetup::Device> connected;
    const auto add = [&](CurrentSetup::Device device, bluetoothdevice *object) {
        device.name = object->bluetoothDevice.name();
        device.address = bluetooth::deviceAddress(object->bluetoothDevice);
        device.lastUsed = today;
        const QString saved = today.toString(Qt::ISODate) + QLatin1Char(' ') + device.id();
        if (device.name.isEmpty() || m_savedDevices.contains(saved))
            return;
        const CurrentSetup::Link link = linkOf(object);
        if (link != CurrentSetup::Connected && link != CurrentSetup::Unknown)
            return;
        m_savedDevices.insert(saved);
        connected.append(device);
    };

    const auto accessories = bluetoothManager->accessories();
    for (const auto &accessory : accessories) {
        CurrentSetup::Device device;
        device.sensorKind = accessory.first;
        add(device, accessory.second);
    }
    if (bluetoothdevice *trainer = bluetoothManager->device()) {
        CurrentSetup::Device device;
        device.isTrainer = true;
        device.trainerType = trainer->deviceType();
        add(device, trainer);
        m_lastMachine.use(trainer->deviceType(), linkOf(trainer));
    }
    bool changed = false;
    for (const CurrentSetup::Device &device : qAsConst(connected))
        changed = CurrentSetup::addDevice(m_previousDevices, device) || changed;
    if (changed)
        savePreviousDevices();
}

QString homeform::lastMachine() const {
    bluetoothdevice *trainer = bluetoothManager ? bluetoothManager->device() : nullptr;
    return m_lastMachine.kind(trainer ? trainer->deviceType() : UNKNOWN, m_previousDevices);
}

void homeform::removePreviousDevice(const QString &id) {
    for (int i = m_previousDevices.size() - 1; i >= 0; i--) {
        if (m_previousDevices.at(i).id() == id)
            m_previousDevices.removeAt(i);
    }
    savePreviousDevices();
    m_savedDevices.clear(); // connected again today, it is written again
    updateCurrentSetup();
}

void homeform::trackEquipmentConnection() {
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (!device)
        return;
    const CurrentSetup::Link link = linkOf(device);
    if (link != CurrentSetup::Connected && link != CurrentSetup::NotConnected)
        return;

    // the sensors connected next to the machine go on without it
    bool cadence = false;
    bool power = false;
    const auto accessories = bluetoothManager->accessories();
    for (const auto &accessory : accessories) {
        if (accessory.first != CurrentSetup::Cadence && accessory.first != CurrentSetup::Power)
            continue;
        if (linkOf(accessory.second) != CurrentSetup::Connected)
            continue;
        cadence = true;
        if (accessory.first == CurrentSetup::Power)
            power = true;
    }
    // the other machines ignore the cadence of a sensor
    const BLUETOOTH_TYPE type = device->deviceType();
    cadence = cadence && (type == BIKE || type == ROWING || type == TREADMILL);
    bool speed = false;
    if (type == TREADMILL) {
        speed = power && QSettings()
                             .value(QZSettings::stryd_speed_instead_treadmill,
                                    QZSettings::default_stryd_speed_instead_treadmill)
                             .toBool();
        // a foot pod without power: the power is estimated from the speed of the treadmill
        power = power && static_cast<treadmill *>(device)->externalPowerMeasured();
    }
    device->setLiveSensors(speed, cadence, power);

    const auto change = device->trackConnection(link == CurrentSetup::Connected, !paused && !stopped,
                                                QDateTime::currentMSecsSinceEpoch());
    if (change == bluetoothdevice::ConnectionLost) {
        qDebug() << QStringLiteral("connection to the equipment lost, nothing more is counted from its last values");
        setToastUntilTapped(tr("Connection to the equipment lost. Its data is not recorded until it is back."),
                            QStringLiteral("equipment connection"));
    } else if (change == bluetoothdevice::ConnectionBack) {
        qDebug() << QStringLiteral("connection to the equipment is back");
        clearToasts(QStringLiteral("equipment connection"));
    }
}

void homeform::updateCurrentSetup() {
    if (!m_currentSetupShown)
        return;
    const QVariantList rows = CurrentSetup::rows(currentSetupSnapshot());
    if (rows != m_currentSetup) {
        m_currentSetup = rows;
        emit currentSetupChanged();
    }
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
    if (!includeLog)
        body += tr("Debug log not requested.") + QLatin1Char('\n');
    else
        attachmentPath = supportLogAttachment(body);
    return openSupportEmail(subject, body, attachmentPath);
}

// For the developer to read, so in English (but the line about the log, shared with composeSupportEmail()): the name
// and the services are what a new entry of the DeviceRegistry needs
bool homeform::composeMachineWorksEmail() {
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    const QString name = device ? device->bluetoothDevice.name()
                                : m_consoleTypeHint.value(QStringLiteral("name")).toString();
    QSettings settings;
    QString chosen;
    if (!name.compare(settings.value(QZSettings::ftms_bike).toString(), Qt::CaseInsensitive))
        chosen = QStringLiteral("FTMS Bike");
    else if (!name.compare(settings.value(QZSettings::ftms_treadmill).toString(), Qt::CaseInsensitive))
        chosen = QStringLiteral("FTMS Treadmill");
    else if (!name.compare(settings.value(QZSettings::ftms_rower).toString(), Qt::CaseInsensitive))
        chosen = QStringLiteral("FTMS Rower");
    else if (!name.compare(settings.value(QZSettings::ftms_elliptical).toString(), Qt::CaseInsensitive))
        chosen = QStringLiteral("FTMS Elliptical");
    QStringList services;
    if (device) {
        const QList<QBluetoothUuid> uuids = device->bluetoothDevice.serviceUuids();
        for (const QBluetoothUuid &uuid : uuids)
            services.append(uuid.toString());
    }
    QString body = QStringLiteral("Hi Roberto,\n\nmy machine works with QZ after I chose it in %1. "
                                  "Please add its name, so that QZ connects it by itself.\n\n"
                                  "Brand and model: \n\n"
                                  "--- QZ diagnostics ---\nDevice: %2\nSetting: %1\nServices: %3\n"
                                  "QZ version: %4\nPlatform: %5\n")
                       .arg(chosen, name, services.join(QStringLiteral(", ")), QApplication::applicationVersion(),
                            QSysInfo::prettyProductName());
#ifdef Q_OS_ANDROID
    body += QStringLiteral("Android gives QZ only the first service of each list in the advertisement\n");
#endif
    const QString attachmentPath = supportLogAttachment(body);
    return openSupportEmail(QStringLiteral("QZ new machine | %1 | %2").arg(name.left(60), chosen), body,
                            attachmentPath);
}

// The path of the compressed debug log, or empty; body says what happened
QString homeform::supportLogAttachment(QString &body) {
    QString attachmentPath;
    if (!firstSetupLog && !QSettings().value(QZSettings::log_debug, QZSettings::default_log_debug).toBool()) {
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

    return attachmentPath;
}

bool homeform::openSupportEmail(const QString &subject, QString body, const QString &attachmentPath) {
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
    releaseSteeringButtons();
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
    // Blocking: the process ends right after. Not saved (no equipment, no space): offered at the next start
    if (m_savedSeconds > 0 && m_savedSeconds == WorkoutSnapshot::secondsWithData(Session)) {
        discardWorkoutSnapshot(Qt::BlockingQueuedConnection);
    } else if (!stopped) {
        // the minute since the last backup too
        storeWorkoutSnapshot(Qt::BlockingQueuedConnection);
    }

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    // the summary may still wait for its charts to send the email (ChartJsTest.qml)
    emit quitting();
#endif

    // main() destroys the QML engine right after this, before bluetoothManager, and events are still delivered then:
    // a machine found at that moment reached sortTiles(), which uses the engine. What could still reach the engine
    // through this is cut off here
    bluetoothManager->endDiscovery();
    bluetoothManager->disconnect(this);
    trainProgram->disconnect(this);
    for (TemplateInfoSenderBuilder *manager : {userTemplateManager, innerTemplateManager}) {
        manager->disconnect(this);
        manager->stop(); // its timer reads the machine, as in bluetoothDeviceDisconnected()
    }
    timer->stop();
    backupTimer->stop();
    automaticShiftingTimer->stop();
    m_ftmsNoDataTimer.stop();
    if (clipboardWorkoutTimer)
        clipboardWorkoutTimer->stop();

    if (bluetoothManager->device()) {
        bluetoothManager->device()->disconnect(this);
        bluetoothManager->device()->disconnectBluetooth();
    }

#ifdef Q_OS_WIN
    // the snapshot is written: the process restart() starts next, or the user, can take it over
    snapshotLock.reset();
#endif
}

// The process ends right after this, and a thread that still sends the email of the workout ends with it
void homeform::finishMailOnQuit() {
    // a server that answers takes seconds; without an answer QZ does not stay in memory for all the attempts
    const QDeadlineTimer deadline(30000);
    for (const QPointer<QThread> &thread : qAsConst(m_mailThreads)) {
        if (!thread || thread->isFinished())
            continue;
        qDebug() << QStringLiteral("quitting: waiting for the workout email");
        // QZ opened again meanwhile needs the ports for the apps, and it tries this one only when it starts
        if (MyWhooshLink::instance())
            MyWhooshLink::instance()->stop();
        bool sent = thread->wait(3000);
        if (!sent) {
            // It takes longer: free the port of the virtual device too
            if (bluetoothManager->device())
                bluetoothManager->device()->closeVirtualDevice();
            sent = thread->wait(deadline);
        }
        qDebug() << QStringLiteral("quitting: the email thread") << (sent ? "is done" : "is still running");
    }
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

void homeform::setToastRequested(const QString &value, const QString &series) {
    m_pendingToasts.append(
        QVariantMap{{QStringLiteral("text"), value}, {QStringLiteral("series"), series}});
    emit toastAdded();
}

void homeform::setToastUntilTapped(const QString &value, const QString &series) {
    m_pendingToasts.append(QVariantMap{{QStringLiteral("text"), value},
                                       {QStringLiteral("series"), series},
                                       {QStringLiteral("untilTapped"), true}});
    emit toastAdded();
}

// in the same queue as the messages: a message sent before it is cleared, one sent after it stays
void homeform::clearToasts(const QString &series) { setToastRequested(QString(), series); }

QVariantList homeform::takeToasts() {
    const QVariantList toasts = m_pendingToasts;
    m_pendingToasts.clear();
    return toasts;
}

void homeform::onToastRequested(QString message) {
    if (message.isEmpty())
        return;

    QSettings settings;
    setToastRequested(message);

    // Use TTS if enabled
    if (settings.value(QZSettings::tts_enabled, QZSettings::default_tts_enabled).toBool()) {
        m_toastsSaidByTts.append(message);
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
    const bool saidByTts = m_toastsSaidByTts.removeOne(text);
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

// Android: the page puts TalkBack's focus back after it made its items again (the edit mode of the home
// page, a tile added or removed: the focused button is gone, and TalkBack went back to the top of the
// page). iOS: VoiceOver goes to the field for a color code (ColorComboBox)
void homeform::accessibilityFocus(QObject *item) {
#ifdef Q_OS_ANDROID
    if (!item || !QAccessible::isActive())
        return;
    QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(item);
    if (!iface || !iface->isValid())
        return;
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity", "accessibilityFocus",
                                              "(I)V", jint(QAccessible::uniqueId(iface)));
#elif defined(Q_OS_IOS)
    // The Qt of the iOS build takes VoiceOver to the element of this event (qtbase-7a512d1267-a11y-focus.patch)
    if (!item || !QAccessible::isActive())
        return;
    QAccessibleEvent event(item, QAccessible::Focus);
    QAccessible::updateAccessibility(&event);
#else
    Q_UNUSED(item)
#endif
}

// The iOS plugin of Qt keeps its list of elements until an item is made, shown, hidden or gone
// (qiosplatformaccessibility.mm, quiview_accessibility.mm). An item given another parent and back sends no such event
// in Qt 5, and from Qt 6.11 on one that the plugin does not heed (ParentChanged, qtdeclarative 2907ac9a11), so
// VoiceOver went over the tiles in the order from before a move until the edit mode was left
void homeform::accessibilityOrderChanged(QObject *item) {
#ifdef Q_OS_IOS
    QQuickItem *changed = qobject_cast<QQuickItem *>(item);
    if (changed && QAccessible::isActive())
        ios_accessibility_helper::accessibilityOrderChanged(changed->window());
#else
    Q_UNUSED(item)
#endif
}

// The order of the elements in the list of the iOS plugin is apparently their z-order for iOS as well, the first one on
// top (the message of qtbase 095604c9af), and Qt makes the list in the order of the children, without their z. With the
// page before the panel that is drawn over it, VoiceOver left the panel after a double tap on some of its controls, for
// an element of the page. What is drawn does not change as long as the item differs in z from the siblings it passes
void homeform::accessibilityStackBefore(QObject *item, QObject *sibling) {
#ifdef Q_OS_IOS
    QQuickItem *upper = qobject_cast<QQuickItem *>(item);
    QQuickItem *lower = qobject_cast<QQuickItem *>(sibling);
    QQuickItem *parent = upper ? upper->parentItem() : nullptr;
    if (!parent || !lower || lower->parentItem() != parent)
        return;
    const QList<QQuickItem *> before = parent->childItems();
    upper->stackBefore(lower);
    if (parent->childItems() != before)
        accessibilityOrderChanged(upper);
#else
    Q_UNUSED(item)
    Q_UNUSED(sibling)
#endif
}

// A ListView keeps the item of a row that its model moves (qquicklistview.cpp v5.15.2:3585, 3626) and leaves it at its
// old place among the children of contentItem, the order VoiceOver goes in. Qt 6.12 calls stackAfter() for the rows, but
// only in a list with sections (qtdeclarative b9e11d14c1); other lists wait for QTBUG-140463 and QTBUG-87073. An item
// keeps its parent, so a field being edited keeps the focus. Done with VoiceOver off too: it may be turned on later on
// the same page. On Android sortViewDelegates() (main.cpp) sorts by the place on the screen
void homeform::accessibilityRowsMoved(QObject *listView) {
#ifdef Q_OS_IOS
    if (!listView)
        return;
    QQuickItem *content = qvariant_cast<QQuickItem *>(listView->property("contentItem"));
    if (!content)
        return;
    // itemAtIndex() knows of the move only after the layout, which would come with the next frame
    QMetaObject::invokeMethod(listView, "forceLayout");
    const QList<QQuickItem *> before = content->childItems();
    const int count = listView->property("count").toInt();
    QQuickItem *previous = nullptr;
    for (int i = 0; i < count; ++i) {
        QQuickItem *row = nullptr;
        QMetaObject::invokeMethod(listView, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, i));
        if (!row || row->parentItem() != content)
            continue;
        if (previous)
            row->stackAfter(previous);
        previous = row;
    }
    if (content->childItems() != before)
        accessibilityOrderChanged(content);
#else
    Q_UNUSED(listView)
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

static bool isSpeedTileButton(const QString &name) {
    return name == QStringLiteral("speed_plus") || name == QStringLiteral("speed_minus") ||
           name.startsWith(QStringLiteral("preset_speed_"));
}

static bool isInclinationTileButton(const QString &name) {
    return name == QStringLiteral("inclination_plus") || name == QStringLiteral("inclination_minus") ||
           name.startsWith(QStringLiteral("preset_inclination_"));
}

// Whether a speed or inclination tile button of this treadmill does nothing with Auto Resistance off
// (treadmill::changeSpeed and changeInclination only record the request then) and would work with it on.
// T.Speed and T.Incline are not here: they still change the gain or offset then, and what they send is the last
// recorded request, so applying a press would drive the belt to the speed of an app that is being ignored
static bool treadmillTileNeedsAutoResistance(bluetoothdevice *dev, const QString &name) {
    const bool speedButton = isSpeedTileButton(name);
    if (!speedButton && !isInclinationTileButton(name)) {
        return false;
    }
    // wahoodircontreadmill sends the command with Auto Resistance off too: these tiles already work there
    if (dynamic_cast<wahoodircontreadmill *>(dev)) {
        return false;
    }
    // these never send a speed or an inclination to the treadmill, with Auto Resistance on or off
    if (dynamic_cast<bowflext216treadmill *>(dev) || dynamic_cast<bowflextreadmill *>(dev) ||
        dynamic_cast<kettlerrun7treadmill *>(dev) || dynamic_cast<lifefitnesstreadmill *>(dev) ||
        dynamic_cast<lifespantreadmill *>(dev) || dynamic_cast<nautilustreadmill *>(dev) ||
        dynamic_cast<octanetreadmill *>(dev) || dynamic_cast<truetreadmill *>(dev)) {
        return false;
    }
    // treadmill::simulateInclinationWithSpeed turns the inclination into a speed based on the last recorded
    // request, which can be the one of an app that is being ignored: never move the belt by that
    QSettings settings;
    if (!speedButton && settings
                            .value(QZSettings::treadmill_simulate_inclination_with_speed,
                                   QZSettings::default_treadmill_simulate_inclination_with_speed)
                            .toBool()) {
        return false;
    }
    // a Stryd has no belt to drive and trxappgateusbtreadmill has no speed command, only the inclination can be set
    if (speedButton && (dynamic_cast<strydrunpowersensor *>(dev) || dynamic_cast<trxappgateusbtreadmill *>(dev))) {
        return false;
    }
    // the drivers of these have no inclination command
    if (!speedButton && (dynamic_cast<kingsmithr1protreadmill *>(dev) || dynamic_cast<kingsmithr2treadmill *>(dev) ||
                         dynamic_cast<speraxtreadmill *>(dev))) {
        return false;
    }
    if (auto *proform = dynamic_cast<proformtreadmill *>(dev)) {
        // the generic mode drops the request while Auto Resistance is off when it writes it, so a press applied
        // here would never reach the treadmill: keep it as it is
        if (proform->isGenericMode()) {
            return false;
        }
        // the deck of the 105 CST is moved by hand: + and - already enter its inclination (see Plus), a preset
        // cannot move it
        if (!speedButton && proform->hasManualInclination()) {
            return false;
        }
    }
    return true;
}

int homeform::resistanceTilePressed(const QString &kind, const QString &name) {
    bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (!dev || dev->autoResistance()) {
        return 0;
    }
    if (dev->deviceType() == TREADMILL) {
        if (!treadmillTileNeedsAutoResistance(dev, name)) {
            return 0;
        }
        if (!m_resistanceTilesWithoutAutoResistance) {
            qDebug() << QStringLiteral("treadmill tile with auto resistance off: asking") << kind << name;
            return 2;
        }
        applyResistanceTileWithAutoResistanceOff(kind, name);
        return 1;
    }
    if (!isResistanceTileButton(name)) {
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
    // changeResistance() (on a treadmill changeSpeed() and changeInclination()) drops the request while Auto
    // Resistance is off; lift it for this press only, so apps and training programs keep being ignored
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

// The locale of the loaded translation
static QLocale translationLocale(QLocale::English);

QLocale homeform::appLocale() { return translationLocale; }

QString homeform::dateLocaleNameFor(const QLocale &app, const QLocale &system) {
    // the script too: Traditional and Simplified Chinese are one language. name() leaves the script out
    return app.language() == system.language() && app.script() == system.script() ? QString() : app.bcp47Name();
}

// Loads the translation for the app language setting: "auto" (or empty) follows the system locale,
// "en" is the built-in source language and needs no translator. A saved language with no translation
// acts as "auto", which is also what the list shows for it. "auto" on a Chinese system picks the file by
// script: zh_TW for Traditional, zh_CN for Simplified. Called at start and on a change.
void homeform::loadAppTranslation(const QString &language) {
    static QTranslator *translator = nullptr;
    translationLocale = QLocale(QLocale::English);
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
            translationLocale = QLocale(localeKey);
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
    inclination->setIcon(QStringLiteral("icons/icons/inclination.png"));
    negative_inclination->setName(tr("Descent (%1)").arg(meters));
    cadence->setName(tr("Cadence (rpm)"));
    cadence->setIcon(QStringLiteral("icons/icons/cadence.png"));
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
    target_cadence->setIcon(QStringLiteral("icons/icons/cadence.png"));
    target_power->setName(tr("T.Power(W)"));
    target_zone->setName(tr("T.Zone"));
    rower_pace_level->setName(tr("Pace Level"));
    target_speed->setName(tr("T.Speed (%1/h)").arg(unit));
    required_speed->setName(tr("Req. Speed (%1/h)").arg(unit));
    required_speed_2->setName(tr("Req. Speed %1 (%2/h)").arg(2).arg(unit));
    required_speed_3->setName(tr("Req. Speed %1 (%2/h)").arg(3).arg(unit));
    target_incline->setName(tr("T.Incline (%)"));
    watt->setName(tr("Watts"));
    weightLoss->setName(tr("Weight Loss(%1)").arg(weightLossUnit));
    avgWatt->setName(tr("AVG Watts"));
    avgWattLap->setName(tr("AVG Watt Lap"));
    wattKg->setName(tr("Watt/Kg"));
    ftp->setName(tr("FTP Zone"));
    heart->setName(tr("Heart (bpm)"));
    fan->setName(tr("Fan Speed"));
    jouls->setName(tr("KJoules"));
    elapsed->setName(tr("Elapsed"));
    moving_time->setName(tr("Moving T."));
    datetime->setName(tr("Clock"));
    lapElapsed->setName(tr("Lap Elapsed"));
    remaningTimeTrainingProgramCurrentRow->setName(tr("Time to Next"));
    //: Tile title: the next steps (rows) of the loaded workout program, not a table row and not rowing.
    nextRows->setName(tr("Next Rows"));
    updateWorkoutGoal();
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
    steeringLeftButton->setName(tr("Steer Left"));
    steeringRightButton->setName(tr("Steer Right"));
    steeringLeftButton->setLargeButtonLabel(QStringLiteral("←"));
    steeringRightButton->setLargeButtonLabel(QStringLiteral("→"));
    navigationLeftButton->setName(tr("Nav Left"));
    navigationRightButton->setName(tr("Nav Right"));
    navigationLeftButton->setLargeButtonLabel(tr("Nav Left"));
    navigationRightButton->setLargeButtonLabel(tr("Nav Right"));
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
    stepCount->setIcon(QStringLiteral("icons/icons/steps.png"));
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

QString homeform::tileChartStyle(const QString &charts, const QString &metric) {
    for (const QString &entry : charts.split(QLatin1Char(','))) {
        const QStringList parts = entry.split(QLatin1Char(':'));
        if (parts.size() == 2 && parts.at(0) == metric &&
            (parts.at(1) == QLatin1String("curve") || parts.at(1) == QLatin1String("full")))
            return parts.at(1);
    }
    return QStringLiteral("off");
}

QString homeform::tileChartsWith(const QString &charts, const QString &metric, const QString &style) {
    QStringList entries;
    for (const QString &entry : charts.split(QLatin1Char(','))) {
        if (!entry.isEmpty() && entry.split(QLatin1Char(':')).at(0) != metric)
            entries.append(entry);
    }
    if (style != QLatin1String("off"))
        entries.append(metric + QLatin1Char(':') + style);
    return entries.join(QLatin1Char(','));
}

// The history (SessionLine::history) the curve of a tile is drawn from. The curve has no scale, so a tile that follows
// a recorded metric has the curve of that one: the pace is the speed (faster is higher), Watt/Kg and METS go up and
// down with the power (bluetoothdevice::calculateMETS)
QString homeform::tileChartHistory(const QString &metric) {
    if (metric == QLatin1String("pace"))
        return QStringLiteral("speed");
    if (metric == QLatin1String("watt_kg") || metric == QLatin1String("mets"))
        return QStringLiteral("watt");
    return metric;
}

// The tiles that can show a chart and their names in tile_charts
QList<homeform::ChartableTile> homeform::chartableTiles() const {
    return {{watt, QStringLiteral("watt")},
            {heart, QStringLiteral("heart")},
            {cadence, QStringLiteral("cadence")},
            {speed, QStringLiteral("speed")},
            {inclination, QStringLiteral("inclination")},
            {resistance, QStringLiteral("resistance")},
            {peloton_resistance, QStringLiteral("peloton_resistance")},
            {pace, QStringLiteral("pace")},
            {wattKg, QStringLiteral("watt_kg")},
            {mets, QStringLiteral("mets")}};
}

QString homeform::tileChartMetric(QObject *tile) const {
    for (const ChartableTile &entry : chartableTiles()) {
        if (entry.tile == tile)
            return entry.metric;
    }
    return QString();
}

void homeform::storeTileChart(const QString &metric, const QString &style, int minutes) {
    QSettings settings;
    const QString charts = settings.value(QZSettings::tile_charts, QZSettings::default_tile_charts).toString();
    settings.setValue(QZSettings::tile_charts, tileChartsWith(charts, metric, style));
    settings.setValue(QZSettings::tile_chart_minutes, minutes);
}

void homeform::setTileChart(QObject *tile, const QString &style, int minutes) {
    const QString metric = tileChartMetric(tile);
    if (metric.isEmpty())
        return;
    qDebug() << "setTileChart" << metric << style << minutes;
    storeTileChart(metric, style, minutes);
    updateTileCharts();
}

void homeform::updateTileCharts() {
    QSettings settings;
    const QString charts = settings.value(QZSettings::tile_charts, QZSettings::default_tile_charts).toString();
    const int minutes = settings.value(QZSettings::tile_chart_minutes, QZSettings::default_tile_chart_minutes).toInt();
    for (const ChartableTile &entry : chartableTiles()) {
        const QString style = tileChartStyle(charts, entry.metric);
        entry.tile->setChart(style == QLatin1String("off") ? QString() : tileChartHistory(entry.metric),
                             style == QLatin1String("full"), minutes);
    }
}

// The setting may come from a file edited by hand or from another version: spaces and capitals do not matter, an entry
// that is not a size of 1 or 2 cells each way, or 1x0.5, is as if it was not there, the first good one of a tile counts
static QString tileSizeEntryName(const QString &entry) {
    return entry.split(QLatin1Char(':')).at(0).trimmed().toLower();
}

// The size of a tile that is not in the setting. The Goal tile takes the whole width: what is left, what is done and the time to go
static QSizeF defaultTileCells(const QString &name) {
    return name == QLatin1String("workout_goal") ? QSizeF(2, 1) : QSizeF(1, 1);
}

QSizeF homeform::tileCells(const QString &sizes, const QString &name) {
    for (const QString &entry : sizes.split(QLatin1Char(','))) {
        const QStringList parts = entry.split(QLatin1Char(':'));
        if (parts.size() != 2 || name.isEmpty() || tileSizeEntryName(entry) != name)
            continue;
        const QStringList cells = parts.at(1).toLower().split(QLatin1Char('x'));
        if (cells.size() != 2)
            continue;
        const QString rows = cells.at(1).trimmed();
        const QSize size(cells.at(0).trimmed().toInt(), rows.toInt());
        if (size.width() == 1 && rows == QLatin1String("0.5"))
            return QSizeF(1, 0.5);
        if (size.width() >= 1 && size.width() <= 2 && size.height() >= 1 && size.height() <= 2)
            return size;
    }
    return defaultTileCells(name);
}

QString homeform::tileSizesWith(const QString &sizes, const QString &name, const QSizeF &cells) {
    QStringList entries;
    for (const QString &entry : sizes.split(QLatin1Char(','))) {
        // those of other tiles stay as they are, also of the ones this version does not know
        const QString other = tileSizeEntryName(entry);
        if (!other.isEmpty() && other != name)
            entries.append(entry.trimmed());
    }
    if (cells != defaultTileCells(name))
        entries.append(QStringLiteral("%1:%2x%3").arg(name).arg(cells.width()).arg(cells.height()));
    return entries.join(QLatin1Char(','));
}

QString homeform::tileSizeName(QObject *tile) const {
    const QString prefix = QStringLiteral("tile_"), suffix = QStringLiteral("_enabled");
    const QString key = tileEnabledKey(tile);
    if (!key.startsWith(prefix) || !key.endsWith(suffix))
        return QString();
    return key.mid(prefix.size(), key.size() - prefix.size() - suffix.size());
}

void homeform::setTileCells(QObject *tile, int columns, double rows) {
    const QString name = tileSizeName(tile);
    if (name.isEmpty())
        return;
    qDebug() << "setTileCells" << name << columns << rows;
    QSettings settings;
    const QString sizes = settings.value(QZSettings::tile_sizes, QZSettings::default_tile_sizes).toString();
    const bool half = columns == 1 && rows == 0.5;
    const QSizeF cells = half ? QSizeF(1, 0.5) : QSizeF(qBound(1, columns, 2), qBound(1, qRound(rows), 2));
    settings.setValue(QZSettings::tile_sizes, tileSizesWith(sizes, name, cells));
    updateTileSizes();
}

void homeform::updateTileSizes() {
    QSettings settings;
    const QString sizes = settings.value(QZSettings::tile_sizes, QZSettings::default_tile_sizes).toString();
    for (auto it = m_tileKeys.constBegin(); it != m_tileKeys.constEnd(); ++it)
        static_cast<DataObject *>(it.key())->setCells(tileCells(sizes, tileSizeName(it.key())));
}

bool homeform::tileAveragesHidden(const QString &hidden, const QString &name) {
    for (const QString &entry : hidden.split(QLatin1Char(','))) {
        if (!name.isEmpty() && tileSizeEntryName(entry) == name)
            return true;
    }
    return false;
}

QString homeform::tileAveragesHiddenWith(const QString &hidden, const QString &name, bool shown) {
    QStringList entries;
    for (const QString &entry : hidden.split(QLatin1Char(','))) {
        // those of other tiles stay as they are, also of the ones this version does not know
        const QString other = tileSizeEntryName(entry);
        if (!other.isEmpty() && other != name)
            entries.append(entry.trimmed());
    }
    if (!shown)
        entries.append(name);
    return entries.join(QLatin1Char(','));
}

void homeform::setTileAveragesShown(QObject *tile, bool shown) {
    const QString name = tileSizeName(tile);
    if (name.isEmpty())
        return;
    qDebug() << "setTileAveragesShown" << name << shown;
    QSettings settings;
    const QString hidden =
        settings.value(QZSettings::tile_averages_hidden, QZSettings::default_tile_averages_hidden).toString();
    settings.setValue(QZSettings::tile_averages_hidden, tileAveragesHiddenWith(hidden, name, shown));
    updateTileAverages();
}

void homeform::updateTileAverages() {
    QSettings settings;
    const QString hidden =
        settings.value(QZSettings::tile_averages_hidden, QZSettings::default_tile_averages_hidden).toString();
    for (auto it = m_tileKeys.constBegin(); it != m_tileKeys.constEnd(); ++it)
        static_cast<DataObject *>(it.key())->setAveragesShown(!tileAveragesHidden(hidden, tileSizeName(it.key())));
}

QString homeform::gearsDrawing(const QString &setting) {
    return setting.trimmed().toLower() == QLatin1String("chain") ? QStringLiteral("chain") : QStringLiteral("cassette");
}

void homeform::setGearsDrawing(const QString &drawing) {
    qDebug() << "setGearsDrawing" << drawing;
    QSettings settings;
    settings.setValue(QZSettings::tile_gears_drawing, gearsDrawing(drawing));
    updateGearsDrawing();
}

void homeform::updateGearsDrawing() {
    QSettings settings;
    gears->setDrawing(
        gearsDrawing(settings.value(QZSettings::tile_gears_drawing, QZSettings::default_tile_gears_drawing).toString()));
}

QString homeform::resistanceDrawing(const QString &setting) {
    const QString drawing = setting.trimmed().toLower();
    return drawing == QLatin1String("arc") || drawing == QLatin1String("bar") ? drawing : QStringLiteral("steps");
}

void homeform::setResistanceDrawing(const QString &drawing) {
    qDebug() << "setResistanceDrawing" << drawing;
    QSettings settings;
    settings.setValue(QZSettings::tile_resistance_drawing, resistanceDrawing(drawing));
    updateResistanceDrawing();
}

void homeform::updateResistanceDrawing() {
    QSettings settings;
    resistance->setDrawing(resistanceDrawing(
        settings.value(QZSettings::tile_resistance_drawing, QZSettings::default_tile_resistance_drawing).toString()));
}

QVariantMap homeform::resistanceLevel(bluetoothdevice *device, bool asked) {
    QVariantMap level;
    const int limit = device->resistanceLimit();
    // the numbers of the tiles Resistance and T.Resistance, which have no decimals
    const int now = qRound(device->currentResistance().value());
    // Over its limit: this machine is not the one the driver knows. The maximum too: near the limit the drawing would come and
    // go, and the - button with it
    if (limit <= 0 || qMax(now, qRound(device->currentResistance().max())) > limit)
        return level;
    level.insert(QStringLiteral("limit"), limit);
    level.insert(QStringLiteral("now"), now);

    double requested = 0;
    if (device->deviceType() == BIKE)
        requested = ((bike *)device)->lastRequestedResistance().value();
    else if (device->deviceType() == ROWING)
        requested = ((rower *)device)->lastRequestedResistance().value();
    else if (device->deviceType() == ELLIPTICAL)
        requested = ((elliptical *)device)->lastRequestedResistance().value();
    const int target = qRound(requested);
    if (asked && target > 0 && target <= limit && target != now)
        level.insert(QStringLiteral("target"), target);
    return level;
}

void homeform::updateResistanceLevel() {
    // Only a workout has a target to keep: a level asked for with the + button, or by the app, is there in a moment, and the
    // request stays when the level is changed on the machine after that
    bool asked = false;
    if (trainProgram && trainProgram->isStarted()) {
        const trainrow row = trainProgram->currentRow();
        asked = row.resistance >= 0 && row.power == -1;
    }
    resistance->setLevel(resistanceLevel(bluetoothManager->device(), asked));
}

double homeform::recordedTargetIncline(const QString &tileValue) {
    bool requested = false;
    const double incline = tileValue.toDouble(&requested);
    return requested ? incline : -100;
}

QVariantList homeform::chartZones(const QList<double> &limits, const QStringList &colors) {
    QVariantList zones;
    for (int i = 0; i < colors.size() && i <= limits.size(); i++)
        zones.append(QVariantMap{{QStringLiteral("from"), i == 0 ? 0.0 : limits.at(i - 1)},
                                 {QStringLiteral("color"), colors.at(i)}});
    return zones;
}

// The limits and the colours of update(): the FTP Zone tile and the Heart tile
QVariantList homeform::chartZones(const QString &metric) {
    QSettings settings;
    if (metric == QLatin1String("watt")) {
        const double ftpSetting = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
        if (ftpSetting <= 0)
            return QVariantList();
        QList<double> limits;
        for (double percent : {56.0, 76.0, 91.0, 106.0, 121.0, 151.0})
            limits.append(percent * ftpSetting / 100.0);
        return chartZones(limits, {QStringLiteral("white"), QStringLiteral("limegreen"), QStringLiteral("gold"),
                                   QStringLiteral("orange"), QStringLiteral("darkorange"), QStringLiteral("orangered"),
                                   QStringLiteral("red")});
    }
    if (metric == QLatin1String("heart")) {
        const double maxHeartRate = heartRateMax();
        const double percents[] = {
            settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble(),
            settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble(),
            settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble(),
            settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4).toDouble()};
        QList<double> limits;
        for (double percent : percents)
            limits.append(percent * maxHeartRate / 100.0);
        return chartZones(limits, {QStringLiteral("lightsteelblue"), QStringLiteral("green"), QStringLiteral("yellow"),
                                   QStringLiteral("orange"), QStringLiteral("red")});
    }
    return QVariantList();
}

QString homeform::resistancePresetTileLabel(const QString &label, const QString &defaultLabel, double resistance) {
    if (label != defaultLabel) {
        return label;
    }
    // the resistance the button sets: the tile passes the value to changeResistance(resistance_t), a whole number
    //: Button of a preset tile: sets the resistance to %1 (the default label of the tile; "Res." is short for resistance)
    return tr("Res. %1").arg(static_cast<resistance_t>(resistance));
}

homeform::NextStepTile homeform::nextStepTile(const trainrow &next, const trainrow &following, double ftp,
                                              bool miles) {
    const QString noValue = QString(QChar(0x2013));
    if (!hasStepEnd(next)) {
        return {noValue, QString(), noValue};
    }
    const QString end = stepEnd(next, miles);
    const StepTarget target = stepTarget(next, ftp, miles);
    if (target.number.isEmpty()) {
        // a step without a target
        return {end, QString(), end};
    }
    if (target.label.isEmpty()) {
        // a power zone: the zone and its end are short enough for one line, the second line has the step after it
        const QString after =
            hasStepEnd(following) ? joinStepParts(stepTarget(following, ftp, miles).text, stepEnd(following, miles))
                                  : noValue;
        return {target.number + QLatin1Char(' ') + end, after, joinStepParts(target.text, end)};
    }
    return {target.number, joinStepParts(target.label, end), target.text};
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
        if (tile->visibleItem() && !tile->largeButton() && !tile->value().isEmpty()) {
            // The window has no second line, and without it the value of Next Rows does not say what it is
            const QString value = tile == nextRows ? nextStepText : tile->value();
            metrics.append(iosFloatingMetrics::Metric{tile->name(), value, tile->valueFontColor()});
        }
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
    releaseSteeringButtons();
    // Language and units may have changed in the settings; a device renames some tiles below
    setTileNames();

    QList<QObject *> list;
    if (!fillTiles(list, false))
        return;
    updateTileCharts();
    updateTileSizes();
    updateTileAverages();
    updateGearsDrawing();
    updateResistanceDrawing();
    dataList = list;

    engine->rootContext()->setContextProperty(QStringLiteral("appModel"), QVariant::fromValue(dataList));
    emit tilesSorted();
}

void homeform::addTile(QList<QObject *> &list, DataObject *tile, const QString &enabledKey, const QString &orderKey) {
    list.append(tile);
    m_tileKeys.insert(tile, qMakePair(enabledKey, orderKey));
}

// Edit mode of the home page (modern look): the tiles of this device type that are off.
// One entry per settings key, except steering and navigation: preview both
// directions of each pair. Either adds its pair.
QVariantList homeform::hiddenTiles() {
    QList<QObject *> all;
    QVariantList out;
    if (!fillTiles(all, true))
        return out;
    // after a start sortTiles() has met only the tiles that are on
    updateTileAverages();
    QSet<QString> keys;
    for (QObject *o : dataList)
        keys.insert(m_tileKeys.value(o).first);
    for (QObject *o : all) {
        const QString key = m_tileKeys.value(o).first;
        // a tile the device hides (visibleItem) would take an empty place once added
        if (key.isEmpty() || keys.contains(key) || !static_cast<DataObject *>(o)->visibleItem())
            continue;
        if (key != QZSettings::tile_steering_buttons_enabled && key != QZSettings::tile_navigation_buttons_enabled)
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
        // steps, not the turns of a crank
        cadence->setName(tr("Cadence (spm)"));
        cadence->setIcon(QStringLiteral("icons/icons/steps.png"));
        for (int i = 0; i < 100; i++) {
            // before the others: first on the page until it is moved, as its order is 0 at first
            if ((all || settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) &&
                settings.value(QZSettings::tile_workout_goal_order, QZSettings::default_tile_workout_goal_order).toInt() == i) {
                workoutGoalTile->setGridId(i);
                addTile(list, workoutGoalTile, QZSettings::tile_workout_goal_enabled, QZSettings::tile_workout_goal_order);
            }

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
            if ((all || settings.value(QZSettings::tile_required_speed_enabled,
                                       QZSettings::default_tile_required_speed_enabled).toBool()) &&
                settings.value(QZSettings::tile_required_speed_order,
                               QZSettings::default_tile_required_speed_order).toInt() == i) {
                required_speed->setGridId(i);
                addTile(list, required_speed, QZSettings::tile_required_speed_enabled, QZSettings::tile_required_speed_order);
            }
            if ((all || settings.value(QZSettings::tile_required_speed_2_enabled,
                                       QZSettings::default_tile_required_speed_2_enabled).toBool()) &&
                settings.value(QZSettings::tile_required_speed_2_order,
                               QZSettings::default_tile_required_speed_2_order).toInt() == i) {
                required_speed_2->setGridId(i);
                addTile(list, required_speed_2, QZSettings::tile_required_speed_2_enabled, QZSettings::tile_required_speed_2_order);
            }
            if ((all || settings.value(QZSettings::tile_required_speed_3_enabled,
                                       QZSettings::default_tile_required_speed_3_enabled).toBool()) &&
                settings.value(QZSettings::tile_required_speed_3_order,
                               QZSettings::default_tile_required_speed_3_order).toInt() == i) {
                required_speed_3->setGridId(i);
                addTile(list, required_speed_3, QZSettings::tile_required_speed_3_enabled, QZSettings::tile_required_speed_3_order);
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
        // steps, not the turns of a crank
        cadence->setName(tr("Cadence (spm)"));
        cadence->setIcon(QStringLiteral("icons/icons/steps.png"));
        for (int i = 0; i < 100; i++) {
            // before the others: first on the page until it is moved, as its order is 0 at first
            if ((all || settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) &&
                settings.value(QZSettings::tile_workout_goal_order, QZSettings::default_tile_workout_goal_order).toInt() == i) {
                workoutGoalTile->setGridId(i);
                addTile(list, workoutGoalTile, QZSettings::tile_workout_goal_enabled, QZSettings::tile_workout_goal_order);
            }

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
            // before the others: first on the page until it is moved, as its order is 0 at first
            if ((all || settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) &&
                settings.value(QZSettings::tile_workout_goal_order, QZSettings::default_tile_workout_goal_order).toInt() == i) {
                workoutGoalTile->setGridId(i);
                addTile(list, workoutGoalTile, QZSettings::tile_workout_goal_enabled, QZSettings::tile_workout_goal_order);
            }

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

            if (all || settings.value(QZSettings::tile_steering_buttons_enabled, QZSettings::default_tile_steering_buttons_enabled).toBool()) {
                const int steeringOrder = qBound(1, settings.value(QZSettings::tile_steering_buttons_order, QZSettings::default_tile_steering_buttons_order).toInt(), 99);
                if (steeringOrder == i + 1) {
                    steeringLeftButton->setGridId(i);
                    addTile(list, steeringLeftButton, QZSettings::tile_steering_buttons_enabled, QZSettings::tile_steering_buttons_order);
                }
                if (steeringOrder == i) {
                    steeringRightButton->setGridId(i);
                    addTile(list, steeringRightButton, QZSettings::tile_steering_buttons_enabled, QZSettings::tile_steering_buttons_order);
                }
            }

            if (all || settings.value(QZSettings::tile_navigation_buttons_enabled, QZSettings::default_tile_navigation_buttons_enabled).toBool()) {
                const int navigationOrder = qBound(1, settings.value(QZSettings::tile_navigation_buttons_order, QZSettings::default_tile_navigation_buttons_order).toInt(), 99);
                if (navigationOrder == i + 1) {
                    navigationLeftButton->setGridId(i);
                    addTile(list, navigationLeftButton, QZSettings::tile_navigation_buttons_enabled, QZSettings::tile_navigation_buttons_order);
                }
                if (navigationOrder == i) {
                    navigationRightButton->setGridId(i);
                    addTile(list, navigationRightButton, QZSettings::tile_navigation_buttons_enabled, QZSettings::tile_navigation_buttons_order);
                }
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

            // own keys, not tile_pace_*: the pace tile of the other device types is on by default
            if ((all || settings.value(QZSettings::tile_bike_pace_enabled, QZSettings::default_tile_bike_pace_enabled).toBool()) &&
                settings.value(QZSettings::tile_bike_pace_order, QZSettings::default_tile_bike_pace_order).toInt() == i) {
                pace->setGridId(i);
                addTile(list, pace, QZSettings::tile_bike_pace_enabled, QZSettings::tile_bike_pace_order);
            }
        }
    } else if (bluetoothManager->device()->deviceType() == ROWING) {
        // strokes, not the turns of a crank
        cadence->setName(tr("Stroke Rate"));
        cadence->setIcon(QStringLiteral("icons/icons/rowing.png"));
        target_cadence->setName(tr("T.Stroke Rate"));
        target_cadence->setIcon(QStringLiteral("icons/icons/rowing.png"));
        for (int i = 0; i < 100; i++) {
            // before the others: first on the page until it is moved, as its order is 0 at first
            if ((all || settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) &&
                settings.value(QZSettings::tile_workout_goal_order, QZSettings::default_tile_workout_goal_order).toInt() == i) {
                workoutGoalTile->setGridId(i);
                addTile(list, workoutGoalTile, QZSettings::tile_workout_goal_enabled, QZSettings::tile_workout_goal_order);
            }

            if ((all || settings.value(QZSettings::tile_rower_pace_level_enabled, false).toBool()) &&
                settings.value(QZSettings::tile_rower_pace_level_order, 86).toInt() == i) {
                rower_pace_level->setGridId(i);
                addTile(list, rower_pace_level, QZSettings::tile_rower_pace_level_enabled, QZSettings::tile_rower_pace_level_order);
            }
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
        // jumps, not the turns of a crank
        //: Tile title on a jump rope: jumps per minute
        cadence->setName(tr("Cadence (jpm)"));
        cadence->setIcon(QStringLiteral("icons/icons/jumprope.png"));
        //: Tile title on a jump rope: target jumps per minute
        target_cadence->setName(tr("T.Cadence(jpm)"));
        target_cadence->setIcon(QStringLiteral("icons/icons/jumprope.png"));
        for (int i = 0; i < 100; i++) {
            // before the others: first on the page until it is moved, as its order is 0 at first
            if ((all || settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) &&
                settings.value(QZSettings::tile_workout_goal_order, QZSettings::default_tile_workout_goal_order).toInt() == i) {
                workoutGoalTile->setGridId(i);
                addTile(list, workoutGoalTile, QZSettings::tile_workout_goal_enabled, QZSettings::tile_workout_goal_order);
            }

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
                inclination->setIcon(QStringLiteral("icons/icons/link.png"));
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
                stepCount->setIcon(QStringLiteral("icons/icons/numbers.png"));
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
            // before the others: first on the page until it is moved, as its order is 0 at first
            if ((all || settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) &&
                settings.value(QZSettings::tile_workout_goal_order, QZSettings::default_tile_workout_goal_order).toInt() == i) {
                workoutGoalTile->setGridId(i);
                addTile(list, workoutGoalTile, QZSettings::tile_workout_goal_enabled, QZSettings::tile_workout_goal_order);
            }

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
            // the pace tile has its own keys on bikes (tile_bike_pace_*): take the key addTile() stored for it
            if (d == pace && !m_tileKeys.value(pace).second.isEmpty()) return m_tileKeys.value(pace).second;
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
                {QStringLiteral("steerleft"),           QZSettings::tile_steering_buttons_order},
                {QStringLiteral("steerright"),          QZSettings::tile_steering_buttons_order},
                {QStringLiteral("navleft"),             QZSettings::tile_navigation_buttons_order},
                {QStringLiteral("navright"),            QZSettings::tile_navigation_buttons_order},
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

        // Steering buttons also share a single order key. Keep left before right.
        if (order.contains(steeringLeftButton) && order.contains(steeringRightButton)) {
            if (current == steeringLeftButton) {
                order.removeOne(steeringRightButton);
                order.insert(order.indexOf(steeringLeftButton) + 1, steeringRightButton);
            } else {
                order.removeOne(steeringLeftButton);
                order.insert(order.indexOf(steeringRightButton), steeringLeftButton);
            }
        }

        // Navigation buttons also share a single order key. Keep left before right.
        if (order.contains(navigationLeftButton) && order.contains(navigationRightButton)) {
            if (current == navigationLeftButton) {
                order.removeOne(navigationRightButton);
                order.insert(order.indexOf(navigationLeftButton) + 1, navigationRightButton);
            } else {
                order.removeOne(navigationLeftButton);
                order.insert(order.indexOf(navigationRightButton), navigationLeftButton);
            }
        }

        // The second tile of each pair is written last, so the shared key gets its place.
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
    // an FTMS machine connected by its name with a driver of another protocol: in the logs of the issues these
    // three got no data from some of them, and the FTMS setting of its type takes such a machine from them (all their
    // names but ADIDAS<digits> with FTMS Bike and MRK-T12-... with FTMS Treadmill)
    m_ftmsNoDataSeconds = 0;
    const bluetoothdevice *machine = bluetoothManager->device();
    if (!bluetooth::ftmsMachineChosen() &&
        (qobject_cast<const trxappgateusbbike *>(machine) || qobject_cast<const fitplusbike *>(machine) ||
         qobject_cast<const fitshowtreadmill *>(machine)))
        m_ftmsNoDataTimer.start();
    else
        m_ftmsNoDataTimer.stop();

    // if the device reconnects in the same session, the tiles shouldn't be created again
    static bool first = false;
    if (first) {
        bluetoothdevice *dev = bluetoothManager->device();
        if (m_resumeWhenConnected) {
            resumeUnfinishedWorkout(b.name());
        } else if (m_resumeHeld && dev != m_resumedDevice) {
            // connected again before Start as a new object, with no totals
            if (dev->deviceType() == m_unfinishedWorkout.deviceType) {
                dev->resumeWorkout(m_unfinishedWorkout.metricsFor(b.name()), dev->workoutCounters());
                m_goalText.clear();
                dev->setPaused(true);
                m_resumedDevice = dev;
            } else {
                m_resumeHeld = false;
                // its targets are for another type of equipment
                if (trainProgram && trainProgram->isHeld()) {
                    trainProgram->clearRows();
                }
                if (saveUnfinishedWorkout()) {
                    discardWorkoutSnapshot(Qt::QueuedConnection);
                }
                Session.clear();
                m_nextLineAfterInterruption = false;
                m_sessionHasData = false;
                m_savedSeconds = 0;
                m_resumedPelotonRideId.clear();
                m_resumedPelotonUrl.clear();
                paused = false;
                stopped = true;
                emit workoutHistoryChanged();
                emit workoutEventStateChanged(bluetoothdevice::STOPPED);
                emit workoutStateChanged();
            }
        }
        // a goal set or removed while the machine was away
        QSettings settings;
        if (dataList.contains(workoutGoalTile) !=
            settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool())
            sortTiles();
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

    if (m_resumeWhenConnected) {
        resumeUnfinishedWorkout(b.name());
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

void homeform::steeringButtonPressed(const QString &name, bool pressed) {
    // Navigation is an OpenBikeControl button, never a virtual steering angle.
    if (name == QStringLiteral("navleft") || name == QStringLiteral("navright")) {
        const bool navLeft = name == QStringLiteral("navleft");
        bool &state = navLeft ? navigationLeftPressed : navigationRightPressed;
        if (state == pressed)
            return;
        auto *link = MyWhooshLink::instance();
        if (pressed && (!link || !link->isEnabled() || !bluetoothManager ||
                        !bluetoothManager->device() || bluetoothManager->device()->deviceType() != BIKE))
            return;
        state = pressed;
        if (link && link->isEnabled())
            link->sendNavigation(navLeft ? MyWhooshLink::NavLeft : MyWhooshLink::NavRight, pressed);
        return;
    }
    const bool left = name == QStringLiteral("steerleft");
    if (!left && name != QStringLiteral("steerright"))
        return;

    bike *currentBike = nullptr;
    if (bluetoothManager && bluetoothManager->device() && bluetoothManager->device()->deviceType() == BIKE)
        currentBike = static_cast<bike *>(bluetoothManager->device());

    if (pressed && currentBike != steeringButtonBike.data()) {
        // Changing the steering bike must not release independent navigation buttons.
        steeringButtonPressed(QStringLiteral("steerleft"), false);
        steeringButtonPressed(QStringLiteral("steerright"), false);
    }
    if (pressed && !currentBike)
        return;

    bool &state = left ? steeringLeftPressed : steeringRightPressed;
    if (state == pressed)
        return;
    state = pressed;

    if (pressed)
        steeringButtonBike = currentBike;

    if (auto *link = MyWhooshLink::instance()) {
        if (link->isEnabled())
            link->sendSteering(left ? MyWhooshLink::SteerLeft : MyWhooshLink::SteerRight, pressed);
    }

    if (steeringButtonBike)
        steeringButtonBike->setDashboardSteering(steeringLeftPressed, steeringRightPressed);
    if (!steeringLeftPressed && !steeringRightPressed)
        steeringButtonBike.clear();
}

void homeform::releaseSteeringButtons() {
    steeringButtonPressed(QStringLiteral("steerleft"), false);
    steeringButtonPressed(QStringLiteral("steerright"), false);
    steeringButtonPressed(QStringLiteral("navleft"), false);
    steeringButtonPressed(QStringLiteral("navright"), false);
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

void homeform::changeRowerPaceLevel(int delta) {
    if (!bluetoothManager->device() || bluetoothManager->device()->deviceType() != ROWING)
        return;
    QSettings settings;
    const int level = peloton::rowingLevelStep(settings.value(QZSettings::peloton_rower_level,
                                             QZSettings::default_peloton_rower_level).toInt(), delta);
    settings.setValue(QZSettings::peloton_rower_level, level);
    rower_pace_level->setValue(QString::number(level));
    if (pelotonHandler && trainProgram && pelotonHandler->updateRowingLevel(trainProgram->rows, level)) {
        const trainrow current = trainProgram->currentRow();
        if (current.peloton_rower_intensity >= 0 && current.speed > 0)
            static_cast<rower *>(bluetoothManager->device())->changeSpeed(current.speed);
    }
}

void homeform::Plus(const QString &name) {
    if (name == QStringLiteral("rower_pace_level_plus")) { changeRowerPaceLevel(1); return; }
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
                } else {
                    bluetoothManager->device()->setDifficultOffset(bluetoothManager->device()->difficultOffset() + 0.1);
                    if (bluetoothManager->device()->difficultOffset() == 0) {
                        bluetoothManager->device()->setDifficultOffset(0.1);
                    }
                }

                ((treadmill *)bluetoothManager->device())
                    ->changeSpeed(((treadmill *)bluetoothManager->device())->lastRawSpeedRequested());
            }
        }
    } else if (name.contains(QStringLiteral("target_inclination"))) {
        if (bluetoothManager->device()) {

            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                bool treadmill_difficulty_gain_or_offset =
                    settings
                        .value(QZSettings::treadmill_difficulty_gain_or_offset,
                               QZSettings::default_treadmill_difficulty_gain_or_offset)
                        .toBool();

                if (!treadmill_difficulty_gain_or_offset) {
                    bluetoothManager->device()->setInclinationDifficult(
                        bluetoothManager->device()->inclinationDifficult() + 0.03);
                    if (bluetoothManager->device()->inclinationDifficult() == 0) {
                        bluetoothManager->device()->setInclinationDifficult(0.03);
                    }
                } else {
                    bluetoothManager->device()->setInclinationDifficultOffset(
                        bluetoothManager->device()->inclinationDifficultOffset() + 0.5);
                    if (bluetoothManager->device()->inclinationDifficultOffset() == 0) {
                        bluetoothManager->device()->setInclinationDifficultOffset(0.5);
                    }
                }

                ((treadmill *)bluetoothManager->device())
                    ->changeInclination(((treadmill *)bluetoothManager->device())->lastRawInclinationRequested(),
                                        ((treadmill *)bluetoothManager->device())->lastRawInclinationRequested());
            }
        }
    } else if (name.contains(QStringLiteral("speed"))) {
        if (bluetoothManager->device() && bluetoothManager->device()->deviceType() == TREADMILL) {
            // round up to the next .5 increment (.0 or .5)
            double speed = ((treadmill *)bluetoothManager->device())->currentSpeed().value();
            double requestedspeed = ((treadmill *)bluetoothManager->device())->requestedSpeed();
            double targetspeed = ((treadmill *)bluetoothManager->device())->currentTargetSpeed();
            qDebug() << QStringLiteral("Current Speed") << speed << QStringLiteral("Current Requested Speed")
                     << requestedspeed << QStringLiteral("Current Target Speed") << targetspeed;
            if (targetspeed != -1)
                speed = targetspeed;
            if (requestedspeed != -1)
                speed = requestedspeed;
            double minStepSpeed = ((treadmill *)bluetoothManager->device())->minStepSpeed();
            double step =
                settings.value(QZSettings::treadmill_step_speed, QZSettings::default_treadmill_step_speed).toDouble();
            if (!miles)
                step = ((double)qRound(step * 10.0)) / 10.0;
            if (step > minStepSpeed)
                minStepSpeed = step;
            int rest = 0;
            if (!miles)
                rest = (minStepSpeed * 10.0) - (((int)(speed * 10.0)) % (uint8_t)(minStepSpeed * 10.0));
            if (rest == 5 || rest == 0)
                speed = speed + minStepSpeed;
            else
                speed = speed + (((double)rest) / 10.0);

            ((treadmill *)bluetoothManager->device())->changeSpeed(speed);
            announceToVoiceOver((!miles ? tr("Speed %1 kilometers per hour") : tr("Speed %1 miles per hour")).arg(speed, 0, 'f', 1));
        }
    } else if (name.contains(QStringLiteral("external_inclination"))) {
        double elite_rizer_gain =
            settings.value(QZSettings::elite_rizer_gain, QZSettings::default_elite_rizer_gain).toDouble();
        elite_rizer_gain = elite_rizer_gain + 0.1;
        settings.setValue(QZSettings::elite_rizer_gain, elite_rizer_gain);
    } else if (name.contains(QStringLiteral("inclination"))) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                double step =
                    settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline)
                        .toDouble();
                if (step < ((treadmill *)bluetoothManager->device())->minStepInclination())
                    step = ((treadmill *)bluetoothManager->device())->minStepInclination();
                double perc = ((treadmill *)bluetoothManager->device())->currentInclination().value() + step;
                auto *proform = dynamic_cast<proformtreadmill *>(bluetoothManager->device());
                if (!proform || !proform->setManual105CstInclination(perc))
                    ((treadmill *)bluetoothManager->device())->changeInclination(perc, perc);
                else
                    perc = proform->currentInclination().value(); // kept in 0..15 %
                announceToVoiceOver(tr("Inclination %1 percent").arg(perc, 0, 'f', 1));
            } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                double step =
                    settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline)
                        .toDouble();
                if (step < ((elliptical *)bluetoothManager->device())->minStepInclination())
                    step = ((elliptical *)bluetoothManager->device())->minStepInclination();
                double perc = ((elliptical *)bluetoothManager->device())->currentInclination().value() + step;
                ((elliptical *)bluetoothManager->device())->changeInclination(perc, perc);
                announceToVoiceOver(tr("Inclination %1 percent").arg(perc, 0, 'f', 1));
            } else if (bluetoothManager->device()->deviceType() == BIKE) {
                double step =
                    settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline)
                        .toDouble();
                double perc = ((bike *)bluetoothManager->device())->currentInclination().value() + step;
                ((bike *)bluetoothManager->device())->changeInclination(perc, perc);
                announceToVoiceOver(tr("Inclination %1 percent").arg(perc, 0, 'f', 1));
            }
        }
    } else if (name.contains(QStringLiteral("pid_hr"))) {
        if (bluetoothManager->device()) {
            QSettings settings;
            QString zoneS =
                settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                    .toString();
            uint8_t zone =
                settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                    .toString()
                    .toUInt();

            if (!zoneS.compare(QStringLiteral("Disabled")))
                zone = 0;

            if (zone < 5) {
                zone++;
                settings.setValue(QZSettings::treadmill_pid_heart_zone, QString::number(zone));
            }

            if(trainProgram)
                trainProgram->overrideZoneHRForCurrentRow(zone);
        }
    } else if (name.contains("gears")) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == BIKE) {
                ((bike *)bluetoothManager->device())->gearUp();
            } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                ((elliptical *)bluetoothManager->device())
                    ->setGears(((elliptical *)bluetoothManager->device())->gears() +
                               settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble());
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                ((rower *)bluetoothManager->device())
                    ->setGears(((rower *)bluetoothManager->device())->gears() +
                               settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble());
            }
        }
    } else if (name.contains(QStringLiteral("target_resistance"))) {
        if (bluetoothManager->device()) {

            if (bluetoothManager->device()->deviceType() == BIKE && trainProgram &&
                trainProgram->adjustResistanceOffsetForTrainingProgram(resistanceOffsetJog)) {
                ((bike *)bluetoothManager->device())->changeResistance(trainProgram->currentRow().resistance);
            } else if (bluetoothManager->device()->deviceType() == BIKE ||
                bluetoothManager->device()->deviceType() == ELLIPTICAL ||
                bluetoothManager->device()->deviceType() == ROWING) {

                bluetoothManager->device()->setDifficult(bluetoothManager->device()->difficult() + 0.03);
                if (bluetoothManager->device()->difficult() == 0) {
                    bluetoothManager->device()->setDifficult(0.03);
                }

                if (bluetoothManager->device()->deviceType() == BIKE) {
                    ((bike *)bluetoothManager->device())
                        ->changeResistance(((bike *)bluetoothManager->device())->currentResistance().value());
                } else if (bluetoothManager->device()->deviceType() == ROWING) {
                    ((rower *)bluetoothManager->device())
                        ->changeResistance(((rower *)bluetoothManager->device())->currentResistance().value());
                } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                    ((elliptical *)bluetoothManager->device())
                        ->changeResistance(((elliptical *)bluetoothManager->device())->currentResistance().value());
                }
            }
        }
    } else if (name.contains(QStringLiteral("resistance")) || name.contains(QStringLiteral("peloton_resistance"))) {
        if (bluetoothManager->device()) {
            auto dev = bluetoothManager->device();
            double current = dev->currentResistance().value();
            double diff = dev->difficult();
            if (diff == 0) diff = 1.0; // safety
            resistance_t maxRes = dev->maxResistance();

            if (dev->deviceType() == BIKE) {
                double g = ((bike *)dev)->gears();
                double target = current + 1; // device-space target
                int raw = qRound((target - g) / diff);
                if (raw < 1) raw = 1;
                if (raw > maxRes) raw = maxRes;
                if (!name.contains(QStringLiteral("peloton_resistance"))) {
                    emit manualCscBikeResistanceAdjusted(raw);
                }
                ((bike *)dev)->changeResistance(raw);
                announceToVoiceOver(tr("Resistance %1").arg(target, 0, 'f', 0));
            } else if (dev->deviceType() == ROWING) {
                double g = ((rower *)dev)->gears();
                double target = current + 1; // device-space target
                int raw = qRound((target - g) / diff);
                if (raw < 1) raw = 1;
                if (raw > maxRes) raw = maxRes;
                ((rower *)dev)->changeResistance(raw);
                announceToVoiceOver(tr("Resistance %1").arg(target, 0, 'f', 0));
            } else if (dev->deviceType() == ELLIPTICAL) {
                double g = ((elliptical *)dev)->gears();
                double target = current + 1; // device-space target
                // elliptical::changeResistance does not use difficult(), but keep formula consistent
                int raw = qRound((target - g) / diff);
                if (raw < 1) raw = 1;
                if (raw > maxRes) raw = maxRes;
                ((elliptical *)dev)->changeResistance(raw);
                announceToVoiceOver(tr("Resistance %1").arg(target, 0, 'f', 0));
            }
        }
    } else if (name.contains(QStringLiteral("target_power"))) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == BIKE) {
                m_overridePower = true;
                ((bike *)bluetoothManager->device())
                    ->changePower(((bike *)bluetoothManager->device())->lastRequestedPower().value() + powerJog);
                if (trainProgram) {
                    trainProgram->adjustPowerOffsetForTrainingProgram(powerJog);
                }
                updateTargetPowerOverride((bike *)bluetoothManager->device());
            } else if (bluetoothManager->device()->deviceType() == TREADMILL) {
                m_overridePower = true;
                ((treadmill *)bluetoothManager->device())
                    ->changePower(((treadmill *)bluetoothManager->device())->lastRequestedPower().value() + powerJog);
                if (trainProgram) {
                    trainProgram->adjustPowerOffsetForTrainingProgram(powerJog);
                }
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                m_overridePower = true;
                ((rower *)bluetoothManager->device())
                    ->changePower(((rower *)bluetoothManager->device())->lastRequestedPower().value() + powerJog);
                if (trainProgram) {
                    trainProgram->adjustPowerOffsetForTrainingProgram(powerJog);
                }
            }
        }
    } else if (name.contains(QStringLiteral("fan"))) {
        QSettings settings;
        if (bluetoothManager->device()) {
            if (settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable)
                    .toBool() &&
                settings.value(QZSettings::fitmetria_fanfit_mode, QZSettings::default_fitmetria_fanfit_mode)
                    .toString()
                    .compare(QStringLiteral("Manual"))) {
                fanOverride += 10;
            } else if (settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable)
                           .toBool()) {
                bluetoothManager->device()->changeFanSpeed(bluetoothManager->device()->fanSpeed() + 10);
            } else
                bluetoothManager->device()->changeFanSpeed(bluetoothManager->device()->fanSpeed() + 1);
        }
    } else if (name.contains(QStringLiteral("remainingtimetrainprogramrow"))) {
        if (bluetoothManager->device() && trainProgram) {
            trainProgram->increaseElapsedTime(QTime(0, 0, 0).secsTo(trainProgram->currentRowRemainingTime()));
        }
    } else if (name.contains(QStringLiteral("peloton_offset")) || name.contains(QStringLiteral("peloton_remaining"))) {
        if (bluetoothManager->device() && trainProgram) {
            trainProgram->increaseElapsedTime(1);
        }
    } else if (name.contains(QStringLiteral("target_zone"))) {
        QSettings settings;
        double currentFtp = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
        if (currentFtp > 0 && bluetoothManager->device() && 
            bluetoothManager->device()->deviceType() == BIKE) {
            const int32_t currentTargetPower =
                targetZoneBasePower((bike *)bluetoothManager->device(), m_overridePower, trainProgram, currentFtp,
                                    appErgMode);
            if (currentTargetPower <= 0) {
                // no target and almost no power ridden: the tile would hold almost no load
                qDebug() << "Target zone plus ignored: no target and under 10% of FTP ridden";
                return;
            }
            // 0.1 of the zone the tile shows, in whole watts, as the training program offset below is in whole watts
            const int32_t newTargetPower = bike::targetZoneStepWatts(currentTargetPower, currentFtp, 1);
            const int32_t powerIncrement = newTargetPower - currentTargetPower;
            // as T.Power(W): the tile loop in update() keeps the target over the app's commands, and a running
            // training program keeps the change, which it would otherwise replace at its next tick
            settings.setValue(QZSettings::zwift_erg, true);
            m_overridePower = true;
            ((bike *)bluetoothManager->device())->changePower(newTargetPower);
            if (trainProgram) {
                trainProgram->adjustPowerOffsetForTrainingProgram(powerIncrement);
            }
            updateTargetPowerOverride((bike *)bluetoothManager->device());
            qDebug() << "Target power increased by" << powerIncrement << "W (0.1 zone) from" << currentTargetPower
                     << "to" << newTargetPower;
        }
    } else {
        qDebug() << name << QStringLiteral("not handled");

        qDebug() << "Plus" << name;
    }
}

void homeform::pelotonOffset_Plus() { Plus(QStringLiteral("peloton_offset")); }

void homeform::pelotonOffset_Minus() { Minus(QStringLiteral("peloton_offset")); }

void homeform::bluetoothDeviceConnected(bluetoothdevice *b) {
    // Rowing intensity is displayed, not adjusted. Other devices keep their existing controls.
    target_zone->setWritable(b->deviceType() != ROWING);
    // Plus/Minus change speed, target speed and target incline only on a treadmill: on other devices
    // these buttons did nothing, so show them only there.
    const bool treadmillControls = b->deviceType() == TREADMILL;
    speed->setWritable(treadmillControls);
    target_speed->setWritable(treadmillControls);
    target_incline->setWritable(treadmillControls);
    this->innerTemplateManager->start(b);
    this->userTemplateManager->start(b);
    if (b->isContinuedWorkout()) {
        this->innerTemplateManager->continueSession(Session);
        this->userTemplateManager->continueSession(Session);
    }
#ifndef Q_OS_IOS
    // heart rate received from apple watch while QZ is running on a different device via TCP socket (iphone_socket)
    connect(this, SIGNAL(heartRate(uint8_t)), b, SLOT(heartRate(uint8_t)));
#endif
    if (auto csc = dynamic_cast<cscbike *>(b)) {
        connect(this, &homeform::manualCscBikeResistanceAdjusted, csc, &cscbike::onManualResistanceAdjusted,
                Qt::UniqueConnection);
    }
}

void homeform::bluetoothDeviceDisconnected() {
    this->innerTemplateManager->stop();
    this->userTemplateManager->stop();
}

void homeform::Minus(const QString &name) {
    if (name == QStringLiteral("rower_pace_level_minus")) { changeRowerPaceLevel(-1); return; }
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    qDebug() << QStringLiteral("Minus") << name;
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
                    bluetoothManager->device()->setDifficult(bluetoothManager->device()->difficult() - 0.03);
                    if (bluetoothManager->device()->difficult() == 0) {
                        bluetoothManager->device()->setDifficult(-0.03);
                    }
                } else {
                    bluetoothManager->device()->setDifficultOffset(bluetoothManager->device()->difficultOffset() - 0.1);
                    if (bluetoothManager->device()->difficultOffset() == 0) {
                        bluetoothManager->device()->setDifficultOffset(-0.1);
                    }
                }

                ((treadmill *)bluetoothManager->device())
                    ->changeSpeed(((treadmill *)bluetoothManager->device())->lastRawSpeedRequested());
            }
        }
    } else if (name.contains(QStringLiteral("target_inclination"))) {
        if (bluetoothManager->device()) {

            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                bool treadmill_difficulty_gain_or_offset =
                    settings
                        .value(QZSettings::treadmill_difficulty_gain_or_offset,
                               QZSettings::default_treadmill_difficulty_gain_or_offset)
                        .toBool();

                if (!treadmill_difficulty_gain_or_offset) {
                    bluetoothManager->device()->setInclinationDifficult(
                        bluetoothManager->device()->inclinationDifficult() - 0.03);
                    if (bluetoothManager->device()->inclinationDifficult() == 0) {
                        bluetoothManager->device()->setInclinationDifficult(-0.03);
                    }
                } else {
                    bluetoothManager->device()->setInclinationDifficultOffset(
                        bluetoothManager->device()->inclinationDifficultOffset() - 0.5);
                    if (bluetoothManager->device()->inclinationDifficultOffset() == 0) {
                        bluetoothManager->device()->setInclinationDifficultOffset(-0.5);
                    }
                }

                ((treadmill *)bluetoothManager->device())
                    ->changeInclination(((treadmill *)bluetoothManager->device())->lastRawInclinationRequested(),
                                        ((treadmill *)bluetoothManager->device())->lastRawInclinationRequested());
            }
        }
    } else if (name.contains(QStringLiteral("speed"))) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                // round up to the next .5 increment (.0 or .5)
                double speed = ((treadmill *)bluetoothManager->device())->currentSpeed().value();
                double requestedspeed = ((treadmill *)bluetoothManager->device())->requestedSpeed();
                double targetspeed = ((treadmill *)bluetoothManager->device())->currentTargetSpeed();
                qDebug() << QStringLiteral("Current Speed") << speed << QStringLiteral("Current Requested Speed")
                         << requestedspeed << QStringLiteral("Current Target Speed") << targetspeed;
                if (targetspeed != -1)
                    speed = targetspeed;
                if (requestedspeed != -1 && requestedspeed < speed)
                    speed = requestedspeed;
                double minStepSpeed = ((treadmill *)bluetoothManager->device())->minStepSpeed();
                double step = settings.value(QZSettings::treadmill_step_speed, QZSettings::default_treadmill_step_speed)
                                  .toDouble();
                if (!miles)
                    step = ((double)qRound(step * 10.0)) / 10.0;
                if (step > minStepSpeed)
                    minStepSpeed = step;
                int rest = 0;
                if (!miles)
                    rest = (minStepSpeed * 10.0) - (((int)(speed * 10.0)) % (uint8_t)(minStepSpeed * 10.0));
                if (rest == 5 || rest == 0)
                    speed = speed - minStepSpeed;
                else
                    speed = speed - (((double)rest) / 10.0);
                ((treadmill *)bluetoothManager->device())->changeSpeed(speed);
                announceToVoiceOver((!miles ? tr("Speed %1 kilometers per hour") : tr("Speed %1 miles per hour")).arg(speed, 0, 'f', 1));
            }
        }
    } else if (name.contains(QStringLiteral("external_inclination"))) {
        double elite_rizer_gain =
            settings.value(QZSettings::elite_rizer_gain, QZSettings::default_elite_rizer_gain).toDouble();
        if (elite_rizer_gain)
            elite_rizer_gain = elite_rizer_gain - 0.1;
        settings.setValue(QZSettings::elite_rizer_gain, elite_rizer_gain);
    } else if (name.contains(QStringLiteral("inclination"))) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                double step =
                    settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline)
                        .toDouble();
                if (step < ((treadmill *)bluetoothManager->device())->minStepInclination())
                    step = ((treadmill *)bluetoothManager->device())->minStepInclination();
                double perc = ((treadmill *)bluetoothManager->device())->currentInclination().value() - step;
                auto *proform = dynamic_cast<proformtreadmill *>(bluetoothManager->device());
                if (!proform || !proform->setManual105CstInclination(perc))
                    ((treadmill *)bluetoothManager->device())->changeInclination(perc, perc);
                else
                    perc = proform->currentInclination().value(); // kept in 0..15 %
                announceToVoiceOver(tr("Inclination %1 percent").arg(perc, 0, 'f', 1));
            } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                double step =
                    settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline)
                        .toDouble();
                if (step < ((elliptical *)bluetoothManager->device())->minStepInclination())
                    step = ((elliptical *)bluetoothManager->device())->minStepInclination();
                double perc = ((elliptical *)bluetoothManager->device())->currentInclination().value() - step;
                ((elliptical *)bluetoothManager->device())->changeInclination(perc, perc);
                announceToVoiceOver(tr("Inclination %1 percent").arg(perc, 0, 'f', 1));
            } else if (bluetoothManager->device()->deviceType() == BIKE) {
                double step =
                    settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline)
                        .toDouble();
                double perc = ((bike *)bluetoothManager->device())->currentInclination().value() - step;
                ((bike *)bluetoothManager->device())->changeInclination(perc, perc);
                announceToVoiceOver(tr("Inclination %1 percent").arg(perc, 0, 'f', 1));
            }
        }
    } else if (name.contains(QStringLiteral("pid_hr"))) {
        if (bluetoothManager->device()) {
            QSettings settings;
            uint8_t zone =
                settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                    .toString()
                    .toUInt();
            if (zone > 1) {
                zone--;
                settings.setValue(QZSettings::treadmill_pid_heart_zone, QString::number(zone));
            } else {
                settings.setValue(QZSettings::treadmill_pid_heart_zone, QStringLiteral("Disabled"));
            }

            if(trainProgram)
                trainProgram->overrideZoneHRForCurrentRow(zone);
        }
    } else if (name.contains(QStringLiteral("gears"))) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == BIKE) {
                ((bike *)bluetoothManager->device())->gearDown();
            } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                ((elliptical *)bluetoothManager->device())
                    ->setGears(((elliptical *)bluetoothManager->device())->gears() -
                               settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble());
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                ((rower *)bluetoothManager->device())
                    ->setGears(((rower *)bluetoothManager->device())->gears() -
                               settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble());
            }
        }
    } else if (name.contains(QStringLiteral("target_resistance"))) {
        if (bluetoothManager->device()) {

            if (bluetoothManager->device()->deviceType() == BIKE && trainProgram &&
                trainProgram->adjustResistanceOffsetForTrainingProgram(-resistanceOffsetJog)) {
                ((bike *)bluetoothManager->device())->changeResistance(trainProgram->currentRow().resistance);
            } else if (bluetoothManager->device()->deviceType() == BIKE ||
                bluetoothManager->device()->deviceType() == ELLIPTICAL ||
                bluetoothManager->device()->deviceType() == ROWING) {

                bluetoothManager->device()->setDifficult(bluetoothManager->device()->difficult() - 0.03);
                if (bluetoothManager->device()->difficult() == 0) {
                    bluetoothManager->device()->setDifficult(-0.03);
                }

                if (bluetoothManager->device()->deviceType() == BIKE) {
                    ((bike *)bluetoothManager->device())
                        ->changeResistance(((bike *)bluetoothManager->device())->currentResistance().value());
                } else if (bluetoothManager->device()->deviceType() == ROWING) {
                    ((rower *)bluetoothManager->device())
                        ->changeResistance(((rower *)bluetoothManager->device())->currentResistance().value());
                } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                    ((elliptical *)bluetoothManager->device())
                        ->changeResistance(((elliptical *)bluetoothManager->device())->currentResistance().value());
                }
            }
        }
    } else if (name.contains(QStringLiteral("resistance")) || name.contains(QStringLiteral("peloton_resistance"))) {
        if (bluetoothManager->device()) {
            auto dev = bluetoothManager->device();
            double current = dev->currentResistance().value();
            double diff = dev->difficult();
            if (diff == 0) diff = 1.0; // safety
            resistance_t maxRes = dev->maxResistance();

            if (dev->deviceType() == BIKE) {
                double g = ((bike *)dev)->gears();
                double target = current - 1; // device-space target
                int raw = qRound((target - g) / diff);
                if (raw < 1) raw = 1;
                if (raw > maxRes) raw = maxRes;
                if (!name.contains(QStringLiteral("peloton_resistance"))) {
                    emit manualCscBikeResistanceAdjusted(raw);
                }
                ((bike *)dev)->changeResistance(raw);
                announceToVoiceOver(tr("Resistance %1").arg(target, 0, 'f', 0));
            } else if (dev->deviceType() == ROWING) {
                double g = ((rower *)dev)->gears();
                double target = current - 1; // device-space target
                int raw = qRound((target - g) / diff);
                if (raw < 1) raw = 1;
                if (raw > maxRes) raw = maxRes;
                ((rower *)dev)->changeResistance(raw);
                announceToVoiceOver(tr("Resistance %1").arg(target, 0, 'f', 0));
            } else if (dev->deviceType() == ELLIPTICAL) {
                double g = ((elliptical *)dev)->gears();
                double target = current - 1; // device-space target
                // elliptical::changeResistance does not use difficult(), but keep formula consistent
                int raw = qRound((target - g) / diff);
                if (raw < 1) raw = 1;
                if (raw > maxRes) raw = maxRes;
                ((elliptical *)dev)->changeResistance(raw);
                announceToVoiceOver(tr("Resistance %1").arg(target, 0, 'f', 0));
            }
        }
    } else if (name.contains(QStringLiteral("target_power"))) {
        if (bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == BIKE) {
                const int32_t currentPower = qRound(((bike *)bluetoothManager->device())->lastRequestedPower().value());
                const int32_t nextPower = currentPower > 0 ? qMax(1, currentPower - qRound(powerJog)) : 0;
                if (nextPower == currentPower) return;
                m_overridePower = true;
                ((bike *)bluetoothManager->device())->changePower(nextPower);
                if (trainProgram) {
                    trainProgram->adjustPowerOffsetForTrainingProgram(-powerJog);
                }
                updateTargetPowerOverride((bike *)bluetoothManager->device());
            } else if (bluetoothManager->device()->deviceType() == TREADMILL) {
                const int32_t currentPower = qRound(((treadmill *)bluetoothManager->device())->lastRequestedPower().value());
                const int32_t nextPower = currentPower > 0 ? qMax(1, currentPower - qRound(powerJog)) : 0;
                if (nextPower == currentPower) return;
                m_overridePower = true;
                ((treadmill *)bluetoothManager->device())->changePower(nextPower);
                if (trainProgram) {
                    trainProgram->adjustPowerOffsetForTrainingProgram(-powerJog);
                }
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                const int32_t currentPower = qRound(((rower *)bluetoothManager->device())->lastRequestedPower().value());
                const int32_t nextPower = currentPower > 0 ? qMax(1, currentPower - qRound(powerJog)) : 0;
                if (nextPower == currentPower) return;
                m_overridePower = true;
                ((rower *)bluetoothManager->device())->changePower(nextPower);
                if (trainProgram) {
                    trainProgram->adjustPowerOffsetForTrainingProgram(-powerJog);
                }
            }
        }
    } else if (name.contains(QStringLiteral("fan"))) {

        if (bluetoothManager->device()) {
            QSettings settings;
            if (settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable)
                    .toBool() &&
                settings.value(QZSettings::fitmetria_fanfit_mode, QZSettings::default_fitmetria_fanfit_mode)
                    .toString()
                    .compare(QStringLiteral("Manual"))) {
                fanOverride -= 10;
            } else if (settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable)
                           .toBool()) {
                bluetoothManager->device()->changeFanSpeed(bluetoothManager->device()->fanSpeed() - 10);
            } else
                bluetoothManager->device()->changeFanSpeed(bluetoothManager->device()->fanSpeed() - 1);
        }
    } else if (name.contains(QStringLiteral("remainingtimetrainprogramrow"))) {
        if (bluetoothManager->device() && trainProgram) {
            trainProgram->goToPreviousRow();
        }
    } else if (name.contains(QStringLiteral("peloton_offset")) || name.contains(QStringLiteral("peloton_remaining"))) {
        if (bluetoothManager->device() && trainProgram) {
            trainProgram->decreaseElapsedTime(1);
        }
    } else if (name.contains(QStringLiteral("target_zone"))) {
        QSettings settings;
        double currentFtp = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
        if (currentFtp > 0 && bluetoothManager->device() && 
            bluetoothManager->device()->deviceType() == BIKE) {
            const int32_t currentTargetPower =
                targetZoneBasePower((bike *)bluetoothManager->device(), m_overridePower, trainProgram, currentFtp,
                                    appErgMode);
            // 0.1 of the zone the tile shows, in whole watts; as T.Power(W): not below 1 W, so the tile loop in
            // update() (target > 0) keeps running
            const int32_t newTargetPower =
                currentTargetPower > 0 ? bike::targetZoneStepWatts(currentTargetPower, currentFtp, -1) : 0;
            if (newTargetPower == currentTargetPower) return;
            // the step actually taken, also near 1 W, so the training program offset matches the target
            const int32_t powerDecrement = currentTargetPower - newTargetPower;
            settings.setValue(QZSettings::zwift_erg, true);
            m_overridePower = true;
            ((bike *)bluetoothManager->device())->changePower(newTargetPower);
            if (trainProgram) {
                trainProgram->adjustPowerOffsetForTrainingProgram(-powerDecrement);
            }
            updateTargetPowerOverride((bike *)bluetoothManager->device());
            qDebug() << "Target power decreased by" << powerDecrement << "W (0.1 zone) from" << currentTargetPower
                     << "to" << newTargetPower;
        }
    } else {
        qDebug() << name << QStringLiteral("not handled");
        qDebug() << "Minus" << name;
    }
}

void homeform::Start() { Start_inner(true); }

void homeform::setTargetPowerReleaseVisible(bool value) {
    if (m_targetPowerReleaseVisible == value) {
        return;
    }
    m_targetPowerReleaseVisible = value;
    emit targetPowerReleaseVisibleChanged(value);
}

bool homeform::updateTargetPowerOverride(bike *device) {
    // the condition of the T.Power(W) loop in update(); also called right after +/- on the tile, so the app's
    // resistance is held from the first press and not only from the next update() tick.
    // A program without rows is no program (bike::trainingProgramRuns): Start after Pause or Stop marks even the
    // empty one as started (restart() and bikeStarted -> onTapeStarted()), and the loop would stay off until QZ is
    // restarted.
    const bool programRunning =
        trainProgram && bike::trainingProgramRuns(trainProgram->isStarted(), !trainProgram->rows.isEmpty());
    const bool loop = !programRunning && !device->ergModeSupportedAvailableBySoftware() &&
                      device->lastRequestedPower().value() > 0 && m_overridePower;
    device->setTargetPowerOverrideActive(loop);
    setTargetPowerReleaseVisible(device->targetPowerReleaseAvailable());
    return loop;
}

void homeform::clearTargetPowerOverride() {
    m_overridePower = false;
    if (m_overridePowerWarned)
        clearToasts(QStringLiteral("target power"));
    m_overridePowerWarned = false;
    if (bluetoothManager && bluetoothManager->device() && bluetoothManager->device()->deviceType() == BIKE) {
        ((bike *)bluetoothManager->device())->setTargetPowerOverrideActive(false);
    }
    setTargetPowerReleaseVisible(false);
}

void homeform::releaseTargetPower() {
    qDebug() << QStringLiteral("Return to app pressed");
    // unlike Start/Pause/Stop, the app's last command is applied now, not at its next frame
    clearTargetPowerOverride();
    if (bluetoothManager && bluetoothManager->device() && bluetoothManager->device()->deviceType() == BIKE) {
        ((bike *)bluetoothManager->device())->releaseTargetPowerToApp();
    }
}

void homeform::syncTreadmillStateFromDevice(bool running) {
    if (stopped || running == !paused) {
        return;
    }

    qDebug() << QStringLiteral("Synchronizing treadmill state from telemetry - running") << running;
    Start_inner(false);
}

void homeform::Start_inner(bool send_event_to_device) {
    QSettings settings;
    qDebug() << QStringLiteral("Start pressed - paused") << paused << QStringLiteral("stopped") << stopped;

    clearTargetPowerOverride();

    if (m_resumeHeld) {
        if (!bluetoothManager->device()) {
            setToastRequested(tr("The workout continues once the equipment is connected."));
            return;
        }
        m_resumeHeld = false;
        bluetoothManager->device()->holdResumedWorkout(m_unfinishedWorkout.metrics);
        m_unfinishedWorkout = WorkoutSnapshot();
    }

    if (settings.value(QZSettings::tts_enabled, QZSettings::default_tts_enabled).toBool() || isVoiceOverRunning())
        //: Text-to-speech: spoken when the workout is started or resumed with the Start button.
        speak(tr("Start pressed"));

    if (!paused && !stopped) {
        paused = true;
        if (bluetoothManager->device() && send_event_to_device) {
            bluetoothManager->device()->stop(paused);
        }
        emit workoutEventStateChanged(bluetoothdevice::PAUSED);
        // Pause Video if running and visible
        if ((trainProgram) && (videoVisible() == true)) {
            QObject *rootObject = engine->rootObjects().constFirst();
            auto *videoPlaybackHalf = rootObject->findChild<QObject *>(QStringLiteral("videoplaybackhalf"));
            auto videoPlaybackHalfPlayer = qvariant_cast<QMediaPlayer *>(videoPlaybackHalf->property("mediaObject"));
            videoPlaybackHalfPlayer->pause();
        }
    } else {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        // Keep QZ active in background only when the user explicitly enables it.
        if (settings.value(QZSettings::ios_background_keepalive, QZSettings::default_ios_background_keepalive)
                .toBool())
            iosBackgroundKeepAlive::start();
        // a replay is a copy of a recorded workout: not a second one in Apple Health
        const bool replay = WorkoutReplay::instance()->active() ||
                            (!stopped && WorkoutReplay::instance()->usedInSession());
        if(h && !h->appleWatchAppInstalled() && bluetoothManager->device() && !replay)
            h->startWorkout(bluetoothManager->device()->deviceType());
#endif
#endif
        if (bluetoothManager->device() && send_event_to_device) {
            bluetoothManager->device()->start();
        }

        if (watchLongBreak(QDateTime::currentDateTime()))
            watchWorkoutStarted = false;
        watchActiveAt = QDateTime::currentDateTime();
        setWatchAwake(true, !watchWorkoutStarted);

        if (stopped) {
            emit newWorkoutStarting();
            trainProgram->restart();
            if (bluetoothManager->device()) {

                trainProgram->sendMapStart(bluetoothManager->device());
                bluetoothManager->device()->dropResumedWorkout();
                bluetoothManager->device()->clearStats();
            }
            Session.clear();
            WorkoutReplay::instance()->newSession();
            m_nextLineAfterInterruption = false;
            m_sessionHasData = false;
            m_savedSeconds = 0;
            m_resumedPelotonRideId.clear();
            m_resumedPelotonUrl.clear();
            emit workoutHistoryChanged();
            chartImagesFilenames.clear();
            mailSent = false;

#ifdef Q_OS_IOS
            // due to #857
            if (!settings
                     .value(QZSettings::peloton_companion_workout_ocr,
                            QZSettings::default_companion_peloton_workout_ocr)
                     .toBool())
                this->innerTemplateManager->start(bluetoothManager->device());
#endif

            if (!pelotonHandler || (pelotonHandler && !pelotonHandler->isWorkoutInProgress())) {
                stravaPelotonActivityName = QLatin1String("");
                stravaPelotonInstructorName = QLatin1String("");
                movieFileName = QLatin1String("");
                stravaWorkoutName = QLatin1String("");
                stravaPelotonWorkoutType = FIT_SPORT_INVALID;
                emit workoutNameChanged(workoutName());
                emit instructorNameChanged(instructorName());
            }
            emit workoutEventStateChanged(bluetoothdevice::STARTED);
        } else {
            // if loading a training program (gpx or xml) directly from the startup of QZ, there is no way to start
            // the program otherwise
            if (!trainProgram->isStarted()) {
                qDebug() << QStringLiteral("starting training program from a resume");
                trainProgram->restart();
                trainProgram->sendMapStart(bluetoothManager->device());
            }
            emit workoutEventStateChanged(bluetoothdevice::RESUMED);
            // Resume Video if visible
            if ((trainProgram) && (videoVisible() == true)) {
                QObject *rootObject = engine->rootObjects().constFirst();
                auto *videoPlaybackHalf = rootObject->findChild<QObject *>(QStringLiteral("videoplaybackhalf"));
                auto videoPlaybackHalfPlayer =
                    qvariant_cast<QMediaPlayer *>(videoPlaybackHalf->property("mediaObject"));
                videoPlaybackHalfPlayer->play();
            }
        }

        paused = false;
        stopped = false;
    }

    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {

        emit stopIconChanged(stopIcon());
        emit stopTextChanged(stopText());
        emit stopColorChanged(stopColor());
        emit startIconChanged(startIcon());
        emit startTextChanged(startText());
        emit startColorChanged(startColor());
    }
    emit workoutStateChanged();

    if (bluetoothManager->device()) {
        bluetoothManager->device()->setPaused(paused | stopped);
    }
}

void homeform::StartFromDevice() {
    qDebug() << QStringLiteral("Physical start button pressed on device");
    Start_inner(false);  // false = don't send command back to device (it already started)
}

void homeform::PauseFromDevice() {
    qDebug() << QStringLiteral("Physical pause button pressed on device");
    if (m_resumeHeld)
        return; // paused already: Start_inner() would start the continued workout
    Start_inner(false);  // false = don't send command back to device
}

void homeform::StopFromDevice() {
    qDebug() << QStringLiteral("Physical stop button pressed on device - stopping app");

    // An idle/repeated status notification must not open an empty workout summary.
    // Keep the same no-workout guards used by Stop(), before entering the QML UI flow.
    auto *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (stopped || !device)
        return;
    // continued and not started yet: the idle status of the console must not end it
    if (m_resumeHeld && device->currentSpeed().value() == 0.0)
        return;

    if (device->deviceType() == TREADMILL && device->currentSpeed().value() == 0.0 &&
        QTime(0, 0, 0, 0).secsTo(device->elapsedTime()) == 0)
        return;

    // Home.qml::inner_stop() invokes the normal Stop() slot, then displays the
    // workout summary (or the optional RPE/feel dialog). Calling Stop() alone
    // saves the session but misses that UI flow. Physical Stop is definitive,
    // so there is no need for an additional confirmation dialog.
    QObject *home = engine && !engine->rootObjects().isEmpty()
                        ? engine->rootObjects().constFirst()->findChild<QObject *>(QStringLiteral("home"))
                        : nullptr;
    if (home && QMetaObject::invokeMethod(home, "inner_stop", Qt::DirectConnection))
        return;

    qWarning() << QStringLiteral("Physical stop: Home.qml unavailable, saving workout without summary");
    Stop();
}

void homeform::StartRequested() {
    Start();
    m_stopRequested = false;
    m_startRequested = true;
    emit stopRequestedChanged(m_stopRequested);
    emit startRequestedChanged(m_startRequested);
}

void homeform::StopRequested() {
    m_startRequested = false;
    m_stopRequested = true;
    emit startRequestedChanged(m_startRequested);
    emit stopRequestedChanged(m_stopRequested);
}

void homeform::StopFromTrainProgram(bool paused) {
    Stop();
}

void homeform::Stop() {
    QSettings settings;

    // a stop from the app, the console or a remote removes the black layer
    emit blackScreenDismissRequested();

    m_startRequested = false;
    // also a replay that waits for Start
    WorkoutReplay::instance()->stop();
    // like Start/Pause, Stop gives the load back to the external app or the bike
    clearTargetPowerOverride();

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    if(h && !h->appleWatchAppInstalled())
        h->stopWorkout();
    // End iOS Live Activity when workout stops
    ios_liveactivity::endLiveActivity();
    iosBackgroundKeepAlive::stop();
#endif
#endif

    qDebug() << QStringLiteral("Stop pressed - paused") << paused << QStringLiteral("stopped") << stopped;

    watchActiveAt = QDateTime();
    watchWorkoutStarted = false;
    if (watchAwake && watchAutoSleep())
        setWatchAwake(false);

    const auto device = bluetoothManager ? bluetoothManager->device() : nullptr;
    auto treadmillDevice = device && device->deviceType() == TREADMILL
        ? static_cast<treadmill *>(device) : nullptr;
    if (stopped) {
        if (treadmillDevice)
            treadmillDevice->stopWhenIdle();
        qDebug() << QStringLiteral("Stop pressed - already pressed, ignoring...");
        return;
    }

    if (treadmillDevice) {
        QTime zero(0, 0, 0, 0);
        if (treadmillDevice->currentSpeed().value() == 0.0 &&
            zero.secsTo(treadmillDevice->elapsedTime()) == 0) {
            treadmillDevice->stopWhenIdle();
            qDebug() << QStringLiteral("Stop pressed - nothing to do. Elapsed time is 0 and current speed is 0");
            return;
        }
    }

#ifdef Q_OS_IOS
    // due to #857
    if (!settings.value(QZSettings::peloton_companion_workout_ocr, QZSettings::default_companion_peloton_workout_ocr)
             .toBool())
        this->innerTemplateManager->reinit();
#endif

    if (settings.value(QZSettings::tts_enabled, QZSettings::default_tts_enabled).toBool() || isVoiceOverRunning())
        //: Text-to-speech: spoken when the workout is stopped with the Stop button.
        speak(tr("Stop pressed"));

    if (bluetoothManager->device()) {
        bluetoothManager->device()->stop(false);
    }

    // Capture the last hardware distance before freezing the session for immediate or deferred FIT saving.
    if (qobject_cast<fitshowrower *>(device) && !Session.isEmpty()) {
        Session.last().distance = device->odometer();
    }
    paused = false;
    stopped = true;
    if (m_resumeHeld) {
        m_resumeHeld = false;
        m_unfinishedWorkout = WorkoutSnapshot();
    }

    emit workoutEventStateChanged(bluetoothdevice::STOPPED);

    // Save session as training program only if it's not a Peloton workout
    if (!(pelotonHandler && !pelotonHandler->current_ride_id.isEmpty()) && m_resumedPelotonRideId.isEmpty()) {
        saveSessionAsTrainingProgram();
    }

    m_workoutRpe = -1;
    m_workoutFeel = -1;
    if (!settings.value(QZSettings::rpe_feel_popup_enabled, QZSettings::default_rpe_feel_popup_enabled).toBool()) {
        // Popup disabled: save (and upload) the FIT file right away, as before.
        fit_save_clicked();
    } else {
        // QML shows the RPE/feel popup and calls finalizeFitSave() once the user answers,
        // which writes the FIT file (with RPE/feel embedded) and triggers the uploads.
        // QZ closed before the answer: the next start finds the whole workout
        storeWorkoutSnapshot(Qt::QueuedConnection);
    }

    if (bluetoothManager->device()) {
        bluetoothManager->device()->setPaused(paused | stopped);
    }
    emit workoutStateChanged();

    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {

        emit stopIconChanged(stopIcon());
        emit stopTextChanged(stopText());
        emit stopColorChanged(stopColor());
        emit startIconChanged(startIcon());
        emit startTextChanged(startText());
        emit startColorChanged(startColor());

        // clearing the label on top because if it was running a training program, with stop the program will be terminated
        m_info = workoutName();
        m_infoFoundDevice.clear();
        emit infoChanged(m_info);
    }

    if (trainProgram) {
        trainProgram->clearRows();
    }

    if (!m_activeClipboardWorkoutFile.isEmpty() &&
        settings.value(QZSettings::trainprogram_clipboard_workout_enabled,
                       QZSettings::default_trainprogram_clipboard_workout_enabled).toBool()) {
        setClipboardWorkoutDeletePromptRequested(true);
    }
}

void homeform::Lap() {
    qDebug() << QStringLiteral("lap pressed");
    if (bluetoothManager) {
        if (bluetoothManager->device()) {

            bluetoothManager->device()->setLap();
            lapTrigger = true;
            if (trainProgram) {
                trainProgram->advanceLapButtonStep();
            }
        }
    }
}

bool homeform::labelHelp() { return m_labelHelp; }

QString homeform::stopText() {

    QSettings settings;
    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
        return tr("Stop");
    }
    return QLatin1String("");
}

QString homeform::stopIcon() { return QStringLiteral("icons/icons/stop.png"); }

QString homeform::startText() {

    QSettings settings;
    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
        if (stopped) {
            return tr("Start");
        } else if (paused) {
            // update() sends the label again every second.
            if (nothingToResume()) {
                return tr("Start");
            }
            // pressing it now continues the same workout, nothing is reset (see Start_inner)
            return tr("Resume");
        } else {
            return tr("Pause");
        }
    }
    return QLatin1String("");
}

// A treadmill standing still pauses itself before any workout (autoPauseWhenSpeedIsZero), and Pause works before the
// equipment connects: there is nothing to resume yet. m_sessionHasData also covers equipment connected again during a
// pause: its own time starts from zero, the workout goes on.
bool homeform::nothingToResume() {
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    return !m_sessionHasData && (!device || device->elapsedTime() == QTime(0, 0, 0, 0));
}

bool homeform::beltMoving() {
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    return device && device->deviceType() == TREADMILL && device->currentSpeed().value() > 0;
}

QString homeform::startIcon() {

    QSettings settings;
    if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
        if (paused || stopped) {
            return QStringLiteral("icons/icons/start.png");
        } else {
            return QStringLiteral("icons/icons/pause.png");
        }
    }
    return QLatin1String("");
}

void homeform::updateGearsValue() {
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    const QString previousGearValue = this->gears->value();
#endif
    updateGearsTile(this->gears, (bike *)bluetoothManager->device());
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    // Publish shifts when they happen instead of waiting for the 1 Hz homeform timer.
    // Keep other metrics at their usual cadence and avoid unnecessary PiP frames.
    if (previousGearValue != this->gears->value() && iosFloatingMetrics::running())
        updateFloatingMetrics();
#endif
}

void homeform::updateGearsTile(DataObject *tile, bike *device) {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
    bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
    bool zwift_gear_ui_aligned = settings.value(QZSettings::zwift_gear_ui_aligned, QZSettings::default_zwift_gear_ui_aligned).toBool();
    const double bikeGear = device->gears();
    double gear = bikeGear;
    double maxGearDefault = device->defaultMaxGears();
    double maxGear = device->maxGears();
    if (zwift_gear_ui_aligned && device->VirtualBike())
        gear = device->VirtualBike()->currentGear();
    if (gears_custom_table_enabled) {
        tile->setValue(QString::number(gear));
        tile->setSecondLine(tr("offset ") + QString::number(device->gearsModifier(), 'f', 1));
        tile->setDrive(QVariantMap());
    } else if (settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble() == 1.0 || gears_zwift_ratio || maxGear < maxGearDefault) {
        // Teeth only for a bike that shifts with the table, and of the gear the bike is in: the number can be the one of
        // Zwift (zwift_gear_ui_aligned). The Rouvy ratio is of its own protocol, for any bike
        const bool table = device->usesGearTable();
        const bool rouvyRatio = gear >= 1 && gear <= RouvyGearing::GearCount &&
            settings.value(QZSettings::rouvy_compatibility, QZSettings::default_rouvy_compatibility).toBool();
        tile->setValue(QString::number(gear));
        tile->setSecondLine(rouvyRatio ? wheelCircumference::gearsInfo(gear)
                            : table    ? wheelCircumference::gearsInfo(bikeGear)
                                       : QString());
        QVariantMap drive = table ? wheelCircumference::gearsDrive(bikeGear) : QVariantMap();
        // "of 12" belongs to the gears of the table, Zwift has 24
        if ((int)gear != (int)bikeGear)
            drive.remove(QStringLiteral("count"));
        tile->setDrive(drive);
    } else {
        tile->setValue(QString::number(gear, 'f', 1));
        tile->setSecondLine(QStringLiteral(""));
        tile->setDrive(QVariantMap());
    }
}

QString homeform::signal() {
    if (!bluetoothManager) {
        return QStringLiteral("icons/icons/signal-1.png");
    }

    if (!bluetoothManager->device()) {
        return QStringLiteral("icons/icons/signal-1.png");
    }

    int16_t rssi = bluetoothManager->device()->bluetoothDevice.rssi();
    if (rssi > -40) {
        return QStringLiteral("icons/icons/signal-3.png");
    } else if (rssi > -60) {
        return QStringLiteral("icons/icons/signal-2.png");
    }

    return QStringLiteral("icons/icons/signal-1.png");
}

// A Wahoo trainer gets its wheel circumference written at connection: at the first connection the
// driver holds its init until the user says whether QZ may do it. bluetooth.cpp marks as answered those
// whose last device already was that trainer (they connected it before the question existed). The flag
// lives only in QSettings, not in a QML Settings: writing a property of a Qt.labs.settings copy saves
// all the properties of that copy, which would bring back the values it read at startup
bool homeform::wahooWheelQuestionPending() {
    QSettings settings;
    if (settings.value(QZSettings::wahoo_wheel_question_answered, QZSettings::default_wahoo_wheel_question_answered)
            .toBool())
        return false;
    if (!m_wahooWheelQuestionShown) {
        m_wahooWheelQuestionShown = true;
        emit wahooWheelQuestionRequested();
    }
    return true;
}

void homeform::wahooWheelAnswer(bool writeWheelCircumference) {
    QSettings settings;
    if (!writeWheelCircumference)
        settings.setValue(QZSettings::wahoo_without_wheel_diameter, true);
    settings.setValue(QZSettings::wahoo_wheel_question_answered, true);
    qDebug() << QStringLiteral("Wahoo wheel circumference question answered, write:") << writeWheelCircumference;
    emit wahooWheelAnswered(settings.value(QZSettings::wahoo_without_wheel_diameter,
                                           QZSettings::default_wahoo_without_wheel_diameter)
                                .toBool());
}

void homeform::handleRestoreDefaultWheelDiameter() {
    if (bluetoothManager && bluetoothManager->device() &&
        bluetoothManager->device()->deviceType() == BIKE) {

        // Controlla se il dispositivo è un wahookickrsnapbike
        wahookickrsnapbike* kickrBike = dynamic_cast<wahookickrsnapbike*>(bluetoothManager->device());
        if (kickrBike) {
            kickrBike->restoreDefaultWheelDiameter();
        }
    }
}

// Heart rate from the QZ app for Wear OS: used when no heart rate sensor is chosen (Disabled) and not ANT+. Called
// when the machine connects and when Disabled is chosen in the settings, so that no restart is needed.
// beltName: the sensor chosen, given by the caller (the QML Settings stores a new choice only a moment later).
void homeform::startWearHeart(const QString &beltName) {
#ifdef Q_OS_ANDROID
    QSettings settings;
    if (wearHeartUsed || beltName.compare(QZSettings::default_heart_rate_belt_name) ||
        settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        return;
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/WearableController", "start",
                                              "(Landroid/content/Context;)V", QtAndroid::androidContext().object());
    wearHeartUsed = true;
    if (watchAutoSleep())
        setWatchAwake(false); // the watch sleeps until a workout starts
#else
    Q_UNUSED(beltName);
#endif
}

// QZ for Wear OS sends heart rate only during a workout: awake from Start (or the equipment
// moving) until Stop, or 5 minutes after it stopped moving. Wakes repeat every minute because
// the watch falls asleep by itself 3 minutes after the last one (so a dead phone can't leave
// it running). A watch app that doesn't know these messages ignores them.
// start: the first Start or movement of a workout, not a resume after a pause or HR sleep.
// Only a new workout (or one after a break of 30 minutes or more) overrides a manual STOP on the watch.
void homeform::setWatchAwake(bool awake, bool start) {
#ifdef Q_OS_ANDROID
    if (!wearHeartUsed)
        return;
    start = awake && start;
    if (start)
        watchWorkoutStarted = true;
    watchAwake = awake;
    if (awake)
        watchLastWake = QDateTime::currentDateTime();
    qDebug() << "watch heart rate" << (awake ? (start ? "start" : "wake") : "sleep");
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/WearableController", "setWatchAwake",
                                              "(Landroid/content/Context;ZZ)V",
                                              QtAndroid::androidContext().object(), (jboolean)awake,
                                              (jboolean)start);
#else
    Q_UNUSED(awake);
    Q_UNUSED(start);
#endif
}

// Off: the watch stays awake whenever QZ runs on the phone (workouts without speed or cadence)
bool homeform::watchAutoSleep() const {
    return QSettings().value(QZSettings::wear_hr_auto_sleep, QZSettings::default_wear_hr_auto_sleep).toBool();
}

// A break of 30 minutes or more counts as a new workout even without Stop, so a STOP pressed on
// the watch earlier doesn't keep it off when walking again later with QZ still open.
bool homeform::watchLongBreak(const QDateTime &now) const {
    return watchActiveAt.isValid() && watchActiveAt.secsTo(now) >= 30 * 60;
}

void homeform::watchHeartTick() {
    if (!wearHeartUsed)
        return;
    const QDateTime now = QDateTime::currentDateTime();
    bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
    // movement keeps it awake only during a workout: speed or cadence left over after Stop (or
    // while paused) does not wake the watch again
    const bool moving = dev && !stopped && !paused &&
                        (dev->currentSpeed().value() > 0 || dev->currentCadence().value() > 0);
    if (moving && watchLongBreak(now))
        watchWorkoutStarted = false;
    if (moving)
        watchActiveAt = now;
    const bool newWorkout = moving && !watchWorkoutStarted;
    const bool wanted = !watchAutoSleep() || (watchActiveAt.isValid() && watchActiveAt.secsTo(now) < 5 * 60);
    if (wanted && (newWorkout || !watchAwake || !watchLastWake.isValid() || watchLastWake.secsTo(now) >= 60))
        setWatchAwake(true, newWorkout);
    else if (!wanted && watchAwake)
        setWatchAwake(false);
}

// The devices return a 0:00 pace when the speed is 0 (no movement yet, standing still) and an invalid time for
// a negative speed or a pace of an hour or more: all mean "no pace", shown as a dash
static QString paceOrDash(const QTime &pace) {
    if (!pace.isValid() || pace == QTime(0, 0))
        return QString(QChar(0x2013));
    return pace.toString(QStringLiteral("m:ss"));
}

bool homeform::requiredSpeedUsesMiles() const {
    QSettings settings;
    return settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
}

void homeform::configureRequiredSpeedTarget(double averageSpeedKmh, int durationMinutes) {
    // Advisory display only: never change the physical treadmill speed.
    if (!requiredspeedgoal::validGoal(averageSpeedKmh, durationMinutes))
        return;
    m_requiredSpeedTargetAverageKmh = averageSpeedKmh;
    m_requiredSpeedTargetDurationMinutes = durationMinutes;
    QSettings settings;
    settings.setValue(QZSettings::required_speed_target_average_kmh, averageSpeedKmh);
    settings.setValue(QZSettings::required_speed_target_duration_minutes, durationMinutes);
    refreshRequiredSpeedTile();
}

void homeform::configureRequiredSpeedTarget2(double averageSpeedKmh, int durationMinutes) {
    // Advisory display only: never change the physical treadmill speed.
    if (!requiredspeedgoal::validGoal(averageSpeedKmh, durationMinutes))
        return;
    m_requiredSpeedTargetAverageKmh2 = averageSpeedKmh;
    m_requiredSpeedTargetDurationMinutes2 = durationMinutes;
    QSettings settings;
    settings.setValue(QZSettings::required_speed_2_target_average_kmh, averageSpeedKmh);
    settings.setValue(QZSettings::required_speed_2_target_duration_minutes, durationMinutes);
    refreshRequiredSpeedTile();
}

void homeform::configureRequiredSpeedTarget3(double averageSpeedKmh, int durationMinutes) {
    // Advisory display only: never change the physical treadmill speed.
    if (!requiredspeedgoal::validGoal(averageSpeedKmh, durationMinutes))
        return;
    m_requiredSpeedTargetAverageKmh3 = averageSpeedKmh;
    m_requiredSpeedTargetDurationMinutes3 = durationMinutes;
    QSettings settings;
    settings.setValue(QZSettings::required_speed_3_target_average_kmh, averageSpeedKmh);
    settings.setValue(QZSettings::required_speed_3_target_duration_minutes, durationMinutes);
    refreshRequiredSpeedTile();
}

// "5", "42.2": the goal as it is shown, a distance in miles is stored in kilometres
static double roundedDistance(double distance) { return qRound(distance * 10) / 10.0; }

QVariantMap homeform::workoutGoalMap(const QString &type, double goal, double done, int seconds, const QString &unit,
                                     const QString &look) {
    const bool timed = type == QLatin1String("time");
    const workoutgoal::Progress progress = workoutgoal::at(goal, done);
    const auto clock = [](double secs) {
        const int whole = static_cast<int>(secs);
        return QTime(0, 0, 0).addSecs(whole).toString(whole >= 3600 ? QStringLiteral("h:mm:ss") : QStringLiteral("m:ss"));
    };
    // the two numbers of the tile always add up to the goal
    const bool wholeNumbers = workoutgoal::isWhole(type);
    const double left = wholeNumbers ? std::ceil(progress.left - 1e-6) : workoutgoal::shownLeft(progress.left);
    const int decimals = wholeNumbers ? 0 : progress.reached ? 1 : workoutgoal::decimals(progress.left);
    const QString leftText = timed ? clock(progress.left) : QString::number(left, 'f', decimals);
    const QString doneText = timed ? clock(progress.done)
                                   : QString::number(progress.reached ? progress.done : qMax(0.0, goal - left), 'f', decimals);
    const QString whole = timed ? clock(goal) : QString::number(goal) + QLatin1Char(' ') + unit;
    //: Goal tile: the goal of the workout after what is done, "of 20 km", "of 30:00"
    const QString ofGoal = tr("of %1").arg(whole);
    //: Goal tile: the unit under what is left of the goal, "km left", or the number with it, "6.4 km left"
    const QString leftPattern = tr("%1 left", "goal of the workout");
    const bool showDone = progress.reached || look == QLatin1String("done");
    const int minutes = timed ? -1 : workoutgoal::minutesToGo(progress, seconds);
    QString line, more;
    if (progress.reached) {
        //: Goal tile: small line once the goal of the workout is behind
        line = tr("Goal reached");
        more = ofGoal;
    } else if (showDone) {
        line = ofGoal;
        more = leftPattern.arg(timed ? leftText : leftText + QLatin1Char(' ') + unit);
    } else {
        //: Goal tile: small line under the time that is left, "12:30" - "left"
        line = timed ? tr("left") : leftPattern.arg(unit);
        //: Goal tile: what is done and the goal, "13.6 of 20 km"
        more = tr("%1 of %2").arg(doneText, whole);
    }
    return QVariantMap{{QStringLiteral("value"), showDone ? doneText : leftText},
                       {QStringLiteral("line"), line},
                       {QStringLiteral("more"), more},
                       //: Goal tile: the time to the goal at the average speed so far
                       {QStringLiteral("eta"), minutes > 0 ? tr("about %1 min to go").arg(minutes) : QString()},
                       {QStringLiteral("part"), progress.part},
                       {QStringLiteral("reached"), progress.reached},
                       {QStringLiteral("look"), look}};
}

QString homeform::workoutGoalUnit(const QString &type, bool miles) {
    if (type == QLatin1String("calories"))
        return tr("kcal");
    if (type == QLatin1String("elevation"))
        return miles ? tr("ft") : tr("m", "unit: meters");
    return miles ? tr("mi") : tr("km");
}

void homeform::updateWorkoutGoal() {
    QSettings settings;
    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const double conversion = miles ? 0.621371 : 1.0;
    // without the machine (it was lost during the workout) its kind and the numbers stay
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (device)
        m_goalKind = device->deviceType();
    const QString type =
        workoutGoalTypeFor(m_goalKind, settings.value(QZSettings::workout_goal_type, QZSettings::default_workout_goal_type).toString());
    const QString look = settings.value(QZSettings::tile_workout_goal_look, QZSettings::default_tile_workout_goal_look).toString();
    const bool timed = type == QLatin1String("time");
    const int minutes = settings.value(QZSettings::workout_goal_minutes, QZSettings::default_workout_goal_minutes).toInt();
    const double distance =
        settings.value(QZSettings::workout_goal_distance, QZSettings::default_workout_goal_distance).toDouble() * conversion;
    const bool burned = type == QLatin1String("calories");
    const bool climbed = type == QLatin1String("elevation");
    const double metres = miles ? 3.28084 : 1.0;
    const double goal =
        timed     ? minutes * 60.0
        : burned  ? settings.value(QZSettings::workout_goal_calories, QZSettings::default_workout_goal_calories).toInt()
        : climbed ? qRound(settings.value(QZSettings::workout_goal_elevation, QZSettings::default_workout_goal_elevation).toDouble() * metres)
                  : roundedDistance(distance);
    const QString unit = workoutGoalUnit(type, miles);

    const int secondsBefore = m_goalSeconds;
    if (device) {
        m_goalSeconds = QTime(0, 0, 0).secsTo(device->elapsedTime());
        m_goalDistance = device->odometer();
        m_goalCalories = device->calories().value();
        m_goalElevation = device->elevationGain().value();
    }
    const double done = timed     ? m_goalSeconds
                        : burned  ? m_goalCalories
                        : climbed ? m_goalElevation * metres
                                  : m_goalDistance * conversion;

    const QString goalText = timed ? tr("%1 min").arg(minutes) : QString::number(goal) + QLatin1Char(' ') + unit;
    //: Tile title: the goal of the workout, "Goal: 20 km", "Goal: 30 min"
    QString title = tr("Goal: %1");
    if (climbed)
        //: Tile title: the goal of the workout is elevation gain, "Climb: 300 m"
        title = tr("Climb: %1");
    workoutGoalTile->setName(title.arg(goalText));
    // the classic look, half a row, a screen reader and the floating metrics show these two: always what is left
    const QVariantMap plain = workoutGoalMap(type, goal, done, m_goalSeconds, unit, QStringLiteral("left"));
    const bool reached = plain.value(QStringLiteral("reached")).toBool();
    workoutGoalTile->setValue(plain.value(QStringLiteral("value")).toString());
    const QString line = plain.value(QStringLiteral("line")).toString();
    //: Goal tile of the classic look, after what is left: "km left - 68% done"
    const QString part = tr("%1% done").arg(static_cast<int>(plain.value(QStringLiteral("part")).toDouble() * 100 + 1e-6));
    workoutGoalTile->setSecondLine(reached ? line : line + QStringLiteral(" \u00b7 ") + part);

    const bool sameGoal = goalText == m_goalText;
    if (device && sameGoal && workoutgoal::justReached(m_goalReached, reached, secondsBefore, m_goalSeconds) &&
        settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool()) {
        qDebug() << "workout goal reached" << goalText << m_goalSeconds << done;
        //: Message, also spoken: the goal of the workout, "Goal reached: 20 km"
        onToastRequested(tr("Goal reached: %1").arg(goalText));
    }
    m_goalText = goalText;
    m_goalReached = workoutgoal::staysReached(m_goalReached, reached, sameGoal, secondsBefore, m_goalSeconds);

    const QVariantMap map = workoutGoalMap(type, goal, done, m_goalSeconds, unit, look);
    if (map == m_workoutGoal)
        return;
    m_workoutGoal = map;
    emit workoutGoalChanged();
}

QString homeform::workoutGoalTypeFor(int kind, const QString &type) {
    // elevation gain is not a goal for a rower and a jump rope: they have no incline to set
    const bool climbs = kind != ROWING && kind != JUMPROPE;
    if (type == QLatin1String("time") || type == QLatin1String("calories") || (type == QLatin1String("elevation") && climbs))
        return type;
    return QStringLiteral("distance");
}

QVariantMap homeform::workoutGoalOptions() const {
    QSettings settings;
    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    // nothing after Stop: the next Start counts from zero
    QVariantMap done;
    if (!stopped)
        done = QVariantMap{{QStringLiteral("distance"), m_goalDistance},
                           {QStringLiteral("time"), m_goalSeconds},
                           {QStringLiteral("calories"), m_goalCalories},
                           {QStringLiteral("elevation"), m_goalElevation}};
    return workoutGoalOptionsFor(
        device ? device->deviceType() : m_goalKind, miles,
        settings.value(QZSettings::tile_workout_goal_enabled, QZSettings::default_tile_workout_goal_enabled).toBool(),
        settings.value(QZSettings::workout_goal_type, QZSettings::default_workout_goal_type).toString(),
        {{QStringLiteral("distance"), settings.value(QZSettings::workout_goal_distance, QZSettings::default_workout_goal_distance)},
         {QStringLiteral("time"), settings.value(QZSettings::workout_goal_minutes, QZSettings::default_workout_goal_minutes)},
         {QStringLiteral("calories"), settings.value(QZSettings::workout_goal_calories, QZSettings::default_workout_goal_calories)},
         {QStringLiteral("elevation"),
          settings.value(QZSettings::workout_goal_elevation, QZSettings::default_workout_goal_elevation)}},
        done);
}

QString homeform::workoutGoalDone(const QString &type, double done, bool miles) {
    // rounded down: not more than there is
    if (type == QLatin1String("time")) {
        const int minutes = static_cast<int>(done / 60);
        return minutes > 0 ? tr("%1 min").arg(minutes) : QString();
    }
    const double shown = type == QLatin1String("distance")    ? done * (miles ? 0.621371 : 1.0)
                         : type == QLatin1String("elevation") ? done * (miles ? 3.28084 : 1.0)
                                                              : done;
    const double steps = workoutgoal::isWhole(type) ? 1 : 10;
    const double rounded = std::floor(shown * steps + 1e-6) / steps;
    return rounded > 0 ? QString::number(rounded) + QLatin1Char(' ') + workoutGoalUnit(type, miles) : QString();
}

QVariantMap homeform::workoutGoalOptionsFor(int kind, bool miles, bool on, const QString &type, const QVariantMap &stored,
                                            const QVariantMap &done) {
    const auto goal = [miles, &done](const char *name, const QVariant &amount, double step, const QVariantList &presets,
                                     double minimum, double maximum) {
        const QString id = QString::fromLatin1(name);
        return QVariantMap{{QStringLiteral("type"), id},
                           {QStringLiteral("amount"), amount},
                           {QStringLiteral("unit"), workoutGoalUnit(id, miles)},
                           {QStringLiteral("step"), step},
                           {QStringLiteral("presets"), presets},
                           {QStringLiteral("minimum"), minimum},
                           {QStringLiteral("maximum"), maximum},
                           {QStringLiteral("whole"), id != QLatin1String("distance")},
                           {QStringLiteral("done"), workoutGoalDone(id, done.value(id).toDouble(), miles)}};
    };
    const bool bike = kind == BIKE;
    const bool rower = kind == ROWING;
    QVariantList goals;
    goals << goal("distance", roundedDistance(stored.value(QStringLiteral("distance")).toDouble() * (miles ? 0.621371 : 1.0)),
                  bike ? 5 : rower ? 0.5 : 1,
                  bike    ? QVariantList{5, 10, 20, 30}
                  : rower ? QVariantList{2, 5, 10, 15}
                          : QVariantList{3, 5, 10, 15},
                  workoutgoal::minimumDistance, workoutgoal::maximumDistance);
    goals << goal("time", stored.value(QStringLiteral("time")).toInt(), 5, QVariantList{20, 30, 45, 60}, workoutgoal::minimumMinutes,
                  workoutgoal::maximumMinutes);
    goals << goal("calories", stored.value(QStringLiteral("calories")).toInt(), 50, QVariantList{100, 200, 300, 500},
                  workoutgoal::minimumWhole, workoutgoal::maximumWhole);
    if (workoutGoalTypeFor(kind, QStringLiteral("elevation")) == QLatin1String("elevation")) {
        const QVariantList metres = bike ? QVariantList{100, 300, 500, 1000} : QVariantList{100, 200, 300, 500};
        const QVariantList feet = bike ? QVariantList{500, 1000, 2000, 3000} : QVariantList{300, 500, 1000, 1500};
        const int amount = qRound(stored.value(QStringLiteral("elevation")).toDouble() * (miles ? 3.28084 : 1.0));
        QVariantMap climb = goal("elevation", qMin(amount, workoutgoal::maximumWhole), miles ? 100 : 50, miles ? feet : metres,
                                 workoutgoal::minimumWhole, workoutgoal::maximumWhole);
        // a stair climber counts its steps
        climb.insert(QStringLiteral("needsIncline"), kind != STAIRCLIMBER);
        goals << climb;
    }
    return QVariantMap{{QStringLiteral("on"), on},
                       {QStringLiteral("type"), workoutGoalTypeFor(kind, type)},
                       {QStringLiteral("goals"), goals}};
}

void homeform::setWorkoutGoal(const QString &type, double amount) {
    qDebug() << "setWorkoutGoal" << type << amount;
    QSettings settings;
    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const int whole = qBound(workoutgoal::minimumWhole, qRound(amount), workoutgoal::maximumWhole);
    if (type == QLatin1String("time")) {
        settings.setValue(QZSettings::workout_goal_minutes,
                          qBound(workoutgoal::minimumMinutes, qRound(amount), workoutgoal::maximumMinutes));
        settings.setValue(QZSettings::workout_goal_type, type);
    } else if (type == QLatin1String("calories")) {
        settings.setValue(QZSettings::workout_goal_calories, whole);
        settings.setValue(QZSettings::workout_goal_type, type);
    } else if (type == QLatin1String("elevation")) {
        settings.setValue(QZSettings::workout_goal_elevation, miles ? whole / 3.28084 : whole);
        settings.setValue(QZSettings::workout_goal_type, type);
    } else {
        const double shown = qBound(workoutgoal::minimumDistance, amount, workoutgoal::maximumDistance);
        settings.setValue(QZSettings::workout_goal_distance, miles ? shown / 0.621371 : shown);
        settings.setValue(QZSettings::workout_goal_type, QStringLiteral("distance"));
    }
    settings.setValue(QZSettings::tile_workout_goal_enabled, true);
    updateWorkoutGoal();
    if (dataList.contains(workoutGoalTile))
        return;
    // queued, as in setTileEnabled(): the call may come from a tile of the model being replaced
    QMetaObject::invokeMethod(this, &homeform::sortTiles, Qt::QueuedConnection);
    if (!bluetoothManager || !bluetoothManager->device()) // the tiles are made when it is connected
        setToastRequested(tr("The goal is saved. Its tile appears once the equipment is connected."));
    else
        setToastRequested(tr("The Goal tile is added to the home page."));
}

void homeform::clearWorkoutGoal() {
    qDebug() << "clearWorkoutGoal";
    QSettings settings;
    settings.setValue(QZSettings::tile_workout_goal_enabled, false);
    QMetaObject::invokeMethod(this, &homeform::sortTiles, Qt::QueuedConnection);
}

void homeform::setWorkoutGoalLook(const QString &look) {
    qDebug() << "setWorkoutGoalLook" << look;
    QSettings settings;
    settings.setValue(QZSettings::tile_workout_goal_look, look);
    updateWorkoutGoal();
}

void homeform::refreshRequiredSpeedTile() {
    DataObject *tiles[] = {required_speed, required_speed_2, required_speed_3};
    const double averages[] = {m_requiredSpeedTargetAverageKmh, m_requiredSpeedTargetAverageKmh2, m_requiredSpeedTargetAverageKmh3};
    const int durations[] = {m_requiredSpeedTargetDurationMinutes, m_requiredSpeedTargetDurationMinutes2, m_requiredSpeedTargetDurationMinutes3};
    auto *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    for (int i = 0; i < 3; ++i) {
        if (!device || device->deviceType() != TREADMILL) {
            tiles[i]->setValue(tr("N/A"));
            tiles[i]->setSecondLine(QString());
            continue;
        }
        const auto result = requiredspeedgoal::calculate(averages[i], durations[i], QTime(0, 0).secsTo(device->elapsedTime()), device->odometer());
        const bool miles = requiredSpeedUsesMiles();
        if (result.state == requiredspeedgoal::State::TimeUp) tiles[i]->setValue(tr("Time up"));
        else if (result.state == requiredspeedgoal::State::Invalid) tiles[i]->setValue(tr("N/A"));
        else tiles[i]->setValue(QString::number(requiredspeedgoal::displaySpeed(result.kmh, miles), 'f', 1));
        tiles[i]->setSecondLine(tr("Avg %1 / %2 min").arg(QString::number(requiredspeedgoal::displaySpeed(averages[i], miles), 'f', 1)).arg(durations[i]));
    }
}

void homeform::update() {

    QSettings settings;
    watchHeartTick();
    updateWorkoutGoal();
    double currentHRZone = 1;
    double ftpZone = 1;

    // Timer jitter detection (same logic as trainprogram::scheduler)
    QDateTime now = QDateTime::currentDateTime();
    qint64 msecsElapsed = lastUpdateCall.msecsTo(now);
    
    // Reset jitter if it's getting too large
    if (qAbs(currentUpdateJitter) > 5000) {
        currentUpdateJitter = 0;
    }
    
    currentUpdateJitter += msecsElapsed - 1000;
    lastUpdateCall = now;

    qDebug() << "homeform::update fired!" << "elapsed:" << msecsElapsed << "jitter:" << currentUpdateJitter;

    if (settings.status() != QSettings::NoError) {
        qDebug() << "!!!!QSETTINGS ERROR!" << settings.status();
    }

    updateAndroidNotification(settings);
    saveConnectedDevices();
    updateCurrentSetup();
    trackEquipmentConnection();

    if ((paused || stopped) &&
        settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {

        emit stopIconChanged(stopIcon());
        emit stopTextChanged(stopText());
        emit startIconChanged(startIcon());
        emit startTextChanged(startText());
        emit startColorChanged(startColor());
        emit stopColorChanged(stopColor());
        // nothingToResume() and beltMoving() change without a press
        emit workoutStateChanged();
    }

    // nothing to offer any more: the heart rate came from elsewhere (a watch app, the machine), or meanwhile a sensor
    // was chosen (Connect on the bar would replace that choice) or, for a bar of the background search, the search
    // turned off in Heart Rate Options; a bar the user asked for with a tap stays with it off
    if (!m_heartRateSensorSuggestions.isEmpty()) {
        QString withdrawn;
        if (bluetoothManager->device() && bluetoothManager->device()->currentHeart().value() > 0)
            withdrawn = QStringLiteral("the heart rate comes");
        else if (!settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
                      .toString()
                      .startsWith(QStringLiteral("Disabled")))
            withdrawn = QStringLiteral("a sensor is chosen");
        else if (!m_heartRateSensorOfferOnTap &&
                 !settings.value(QZSettings::heart_rate_belt_suggest, QZSettings::default_heart_rate_belt_suggest)
                      .toBool())
            withdrawn = QStringLiteral("the background search is turned off");
        if (!withdrawn.isEmpty()) {
            qDebug() << "heart rate sensor offer: withdrawn," << withdrawn;
            m_heartRateSensorSuggestions.clear();
            m_heartRateSensorOfferOnTap = false;
            emit heartRateSensorSuggestionsChanged();
        }
    }
    updateMachineHeartRateOffer();

    if (bluetoothManager->device()) {

        if (m_resumeHeld) {
            bluetoothManager->device()->holdResumedWorkout(m_unfinishedWorkout.metrics);
        }

        double inclination = 0;
        double resistance = 0;
        double watts = 0;
        double pace = 0;
        double peloton_resistance = 0;
        uint8_t cadence = 0;
        uint32_t totalStrokes = 0;
        double avgStrokesRate = 0;
        double maxStrokesRate = 0;
        double avgStrokesLength = 0;
        double strideLength = 0;
        double groundContact = 0;
        double verticalOscillation = 0;
        double stepCount = 0;

        bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
        bool weight_kg_unit = settings.value(QZSettings::weight_kg_unit, QZSettings::default_weight_kg_unit).toBool();
        double ftpSetting = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
        const bool tileWattColorEnabled =
            settings.value(QZSettings::tile_watt_color_enabled, QZSettings::default_tile_watt_color_enabled).toBool();
        const bool tilePaceColorEnabled =
            settings.value(QZSettings::tile_pace_color_enabled, QZSettings::default_tile_pace_color_enabled).toBool();
        const auto setWattValueFontColor = [this, tileWattColorEnabled](const QString &color) {
            this->watt->setValueFontColor(tileWattColorEnabled ? color : QStringLiteral("white"));
        };
        const auto setPaceValueFontColor = [this, tilePaceColorEnabled](const QString &color) {
            this->pace->setValueFontColor(tilePaceColorEnabled ? color : QStringLiteral("white"));
        };
        if (!tileWattColorEnabled) {
            setWattValueFontColor(QStringLiteral("white"));
        }
        if (!tilePaceColorEnabled) {
            setPaceValueFontColor(QStringLiteral("white"));
        }
        double unit_conversion = 1.0;
        double meter_feet_conversion = 1.0;
        double cm_inches_conversion = 1.0;        
        uint8_t treadmill_pid_heart_zone =
            settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                .toString()
                .toUInt();
        QString treadmill_pid_heart_zone_string =
            settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                .toString();
        if (!treadmill_pid_heart_zone_string.compare(QStringLiteral("Disabled")))
            treadmill_pid_heart_zone = 0;
        if (trainProgram && trainProgram->currentRow().zoneHR >= 0)
            treadmill_pid_heart_zone = trainProgram->currentRow().zoneHR;

        if (miles) {
            unit_conversion = 0.621371;
            meter_feet_conversion = 3.28084;
            cm_inches_conversion = 0.393701;
        }

        // Get the time spent in each zone
        uint32_t seconds_zone1 = bluetoothManager->device()->secondsForHeartZone(0);
        uint32_t seconds_zone2 = bluetoothManager->device()->secondsForHeartZone(1);
        uint32_t seconds_zone3 = bluetoothManager->device()->secondsForHeartZone(2);
        uint32_t seconds_zone4 = bluetoothManager->device()->secondsForHeartZone(3);
        uint32_t seconds_zone5 = bluetoothManager->device()->secondsForHeartZone(4);

        // Check if individual mode is enabled
        bool individual_mode = settings.value(QZSettings::tile_hr_time_in_zone_individual_mode, QZSettings::default_tile_hr_time_in_zone_individual_mode).toBool();

        uint32_t display_zone1, display_zone2, display_zone3, display_zone4, display_zone5;
        
        if (individual_mode) {
            // Individual mode: show only time in specific zone
            display_zone1 = seconds_zone1;
            display_zone2 = seconds_zone2;
            display_zone3 = seconds_zone3;
            display_zone4 = seconds_zone4;
            display_zone5 = seconds_zone5;
        } else {
            // Progressive mode: show cumulative time (time in this zone or higher)
            display_zone1 = seconds_zone1 + seconds_zone2 + seconds_zone3 + seconds_zone4 + seconds_zone5;
            display_zone2 = seconds_zone2 + seconds_zone3 + seconds_zone4 + seconds_zone5;
            display_zone3 = seconds_zone3 + seconds_zone4 + seconds_zone5;
            display_zone4 = seconds_zone4 + seconds_zone5;
            display_zone5 = seconds_zone5;
        }

        // Update labels based on mode
        setHrZoneTileNames(individual_mode);

        // Update the UI for each tile
        tile_hr_time_in_zone_1->setValue(QTime(0, 0, 0).addSecs(display_zone1).toString("h:mm:ss"));
        tile_hr_time_in_zone_2->setValue(QTime(0, 0, 0).addSecs(display_zone2).toString("h:mm:ss"));
        tile_hr_time_in_zone_3->setValue(QTime(0, 0, 0).addSecs(display_zone3).toString("h:mm:ss"));
        tile_hr_time_in_zone_4->setValue(QTime(0, 0, 0).addSecs(display_zone4).toString("h:mm:ss"));
        tile_hr_time_in_zone_5->setValue(QTime(0, 0, 0).addSecs(display_zone5).toString("h:mm:ss"));

               // Set colors based on the zone
        tile_hr_time_in_zone_1->setValueFontColor(QStringLiteral("lightsteelblue"));
        tile_hr_time_in_zone_2->setValueFontColor(QStringLiteral("green"));
        tile_hr_time_in_zone_3->setValueFontColor(QStringLiteral("yellow"));
        tile_hr_time_in_zone_4->setValueFontColor(QStringLiteral("orange"));
        tile_hr_time_in_zone_5->setValueFontColor(QStringLiteral("red"));

        // Get the time spent in each heat zone
        uint32_t heat_seconds_zone1 = bluetoothManager->device()->secondsForHeatZone(0);
        uint32_t heat_seconds_zone2 = bluetoothManager->device()->secondsForHeatZone(1);
        uint32_t heat_seconds_zone3 = bluetoothManager->device()->secondsForHeatZone(2);
        uint32_t heat_seconds_zone4 = bluetoothManager->device()->secondsForHeatZone(3);

        // Calculate cumulative times (time in this heat zone or higher)
        //uint32_t heat_seconds_zone1_plus = heat_seconds_zone1 + heat_seconds_zone2 + heat_seconds_zone3 + heat_seconds_zone4;
        //uint32_t heat_seconds_zone2_plus = heat_seconds_zone2 + heat_seconds_zone3 + heat_seconds_zone4;
        //uint32_t heat_seconds_zone3_plus = heat_seconds_zone3 + heat_seconds_zone4;
        //uint32_t heat_seconds_zone4_plus = heat_seconds_zone4; // Zone 4 is already just zone 4

        // Update the UI for each heat tile
        tile_heat_time_in_zone_1->setValue(QTime(0, 0, 0).addSecs(heat_seconds_zone1).toString("h:mm:ss"));
        tile_heat_time_in_zone_2->setValue(QTime(0, 0, 0).addSecs(heat_seconds_zone2).toString("h:mm:ss"));
        tile_heat_time_in_zone_3->setValue(QTime(0, 0, 0).addSecs(heat_seconds_zone3).toString("h:mm:ss"));
        tile_heat_time_in_zone_4->setValue(QTime(0, 0, 0).addSecs(heat_seconds_zone4).toString("h:mm:ss"));

        // Set colors based on the heat zone
        tile_heat_time_in_zone_1->setValueFontColor(QStringLiteral("lightblue"));
        tile_heat_time_in_zone_2->setValueFontColor(QStringLiteral("yellow"));
        tile_heat_time_in_zone_3->setValueFontColor(QStringLiteral("orange"));
        tile_heat_time_in_zone_4->setValueFontColor(QStringLiteral("red"));

        emit signalChanged(signal());
        emit currentSpeedChanged(bluetoothManager->device()->currentSpeed().value());
        speed->setValue(QString::number(bluetoothManager->device()->currentSpeed().value() * unit_conversion, 'f', 1));
        speed->setAverages(
            QString::number((bluetoothManager->device())->currentSpeed().average() * unit_conversion, 'f', 1),
            QString::number((bluetoothManager->device())->currentSpeed().max() * unit_conversion, 'f', 1));
        // Heart rate display - show as percentage if enabled
        if (settings.value(QZSettings::tile_heart_show_as_percent, QZSettings::default_tile_heart_show_as_percent).toBool()) {
            double currentHR = bluetoothManager->device()->currentHeart().value();
            double maxHR = heartRateMax();
            double hrPercent = (currentHR / maxHR) * 100.0;
            heart->setValue(QString::number(hrPercent, 'f', 0) + "%");
        } else {
            heart->setValue(QString::number(bluetoothManager->device()->currentHeart().value(), 'f', 0));
        }
        hrv->setValue(QString::number(bluetoothManager->device()->currentHRV().value(), 'f', 2));
        hrv->setSecondLine(QObject::tr("AVG: ") +
                          QString::number(bluetoothManager->device()->currentHRV().average(), 'f', 2));
      

        bool activeOnly = settings.value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool();
        calories->setValue(QString::number(bluetoothManager->device()->calories().value(), 'f', 0));
        double caloriesPerMinute =
            (activeOnly ? bluetoothManager->device()->activeCalories().rate1s()
                        : bluetoothManager->device()->calories().rate1s()) *
            60.0;
        if (caloriesPerMinute < 0)
            caloriesPerMinute = 0;
        calories->setSecondLine(QString::number(caloriesPerMinute, 'f', 1) + tr(" /min"));
        if (!settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable).toBool())
            fan->setValue(QString::number(bluetoothManager->device()->fanSpeed()));
        else
            fan->setValue(QString::number(qRound(((double)bluetoothManager->device()->fanSpeed()) / 10.0) * 10.0));
        jouls->setValue(QString::number(bluetoothManager->device()->jouls().value() / 1000.0, 'f', 1));
        jouls->setSecondLine(QString::number(bluetoothManager->device()->jouls().rate1s() / 1000.0 * 60.0, 'f', 1) +
                             tr(" /min"));
        elapsed->setValue(bluetoothManager->device()->elapsedTime().toString(QStringLiteral("h:mm:ss")));
        moving_time->setValue(bluetoothManager->device()->movingTime().toString(QStringLiteral("h:mm:ss")));

        // degree sign as QChar, so the source stays ASCII; the unit comes from the CORE sensor
        const QString coreTemperatureUnit = QString(QChar(0x00B0)) + (bluetoothManager->device()->CoreTemperatureCelsius ? QStringLiteral("C") : QStringLiteral("F"));
        coreTemperature->setValue(QString::number(bluetoothManager->device()->CoreBodyTemperature.value(), 'f', 1) + coreTemperatureUnit);
        coreTemperature->setSecondLine(QString::number(bluetoothManager->device()->SkinTemperature.value(), 'f', 1) + coreTemperatureUnit + " HSI:" + QString::number(bluetoothManager->device()->HeatStrainIndex.value(), 'f', 1));
        
        // Update heat zone based on Heat Strain Index
        bluetoothManager->device()->setHeatZone(bluetoothManager->device()->HeatStrainIndex.value());

        if (trainProgram) {
            // sync the video with the zwo workout file
            if (videoVisible() == true && !bluetoothManager->device()->currentCordinate().isValid()) {
                QObject *rootObject = engine->rootObjects().constFirst();
                auto *videoPlaybackHalf = rootObject->findChild<QObject *>(QStringLiteral("videoplaybackhalf"));
                auto videoPlaybackHalfPlayer =
                    qvariant_cast<QMediaPlayer *>(videoPlaybackHalf->property("mediaObject"));
                double videoTimeStampSeconds = (double)videoPlaybackHalfPlayer->position() / 1000.0;
                QTime videoCurrent = QTime(0, 0, videoTimeStampSeconds);
                int delta = trainProgram->totalElapsedTime().secsTo(videoCurrent);
                if (qAbs(delta) > 1) {
                    videoPlaybackHalfPlayer->setPosition(QTime(0, 0, 0).secsTo(trainProgram->totalElapsedTime()) *
                                                         1000.0);
                }
            }

            // Without a loaded workout (free ride, an app driving the bike) these tiles show a dash
            // instead of placeholders like 0:00:00 (0/0) or -1.0
            const QString noValue = QString(QChar(0x2013));
            const bool noProgramRows = trainProgram->rows.isEmpty();

            peloton_offset->setValue(QString::number(trainProgram->offsetElapsedTime()) + tr(" sec."));
            if (noProgramRows) {
                peloton_remaining->setValue(noValue);
            } else {
                peloton_remaining->setValue(trainProgram->remainingTime().toString("h:mm:ss"));
            }
            peloton_remaining->setSecondLine(QString::number(trainProgram->offsetElapsedTime()) +
                                             tr(" sec."));
            if (noProgramRows) {
                remaningTimeTrainingProgramCurrentRow->setValue(noValue);
                remaningTimeTrainingProgramCurrentRow->setSecondLine(QString());
            } else {
                remaningTimeTrainingProgramCurrentRow->setValue(
                    trainProgram->currentRowRemainingTime().toString(QStringLiteral("h:mm:ss")));
                remaningTimeTrainingProgramCurrentRow->setSecondLine(
                    trainProgram->currentRowElapsedTime().toString(QStringLiteral("h:mm:ss")) +
                    QStringLiteral(" (") + QString::number(trainProgram->currentLogicalStep()) +
                    QStringLiteral("/") + QString::number(trainProgram->totalLogicalSteps()) +
                    QStringLiteral(")"));
            }
            // a row without a METS target keeps the default -1
            const double targetMetsValue = trainProgram->currentTargetMets();
            if (targetMetsValue > 0) {
                targetMets->setValue(QString::number(targetMetsValue, 'f', 1));
            } else {
                targetMets->setValue(noValue);
            }
            const NextStepTile nextStep = nextStepTile(trainProgram->getRowFromCurrent(1),
                                                       trainProgram->getRowFromCurrent(2), ftpSetting, miles);
            nextRows->setValue(nextStep.value);
            nextRows->setSecondLine(nextStep.secondLine);
            nextStepText = nextStep.text;
        }
        mets->setValue(QString::number(bluetoothManager->device()->currentMETS().value(), 'f', 1));
        mets->setAverages(QString::number(bluetoothManager->device()->currentMETS().average(), 'f', 1),
                          QString::number(bluetoothManager->device()->currentMETS().max(), 'f', 1));
        lapElapsed->setValue(bluetoothManager->device()->lapElapsedTime().toString(QStringLiteral("h:mm:ss")));
        // the same unit strings as the tile names in homeform::setTileNames()
        lapElapsed->setSecondLine(QString::number(bluetoothManager->device()->lapOdometer() * unit_conversion, 'f', 2) +
                                  QLatin1Char(' ') + (miles ? tr("mi") : tr("km")));
        avgWatt->setValue(QString::number(bluetoothManager->device()->wattsMetric().average(), 'f', 0));
        avgWattLap->setValue(QString::number(bluetoothManager->device()->wattsMetric().lapAverage(), 'f', 0));
        wattKg->setValue(QString::number(bluetoothManager->device()->wattKg().value(), 'f', 1));
        wattKg->setAverages(QString::number(bluetoothManager->device()->wattKg().average(), 'f', 1),
                            QString::number(bluetoothManager->device()->wattKg().max(), 'f', 1));
        QLocale locale = QLocale::system();

        // Format the time based on the locale
        QString timeFormat = locale.timeFormat(QLocale::ShortFormat);
        bool usesAMPMFormat = timeFormat.toUpper().contains("A");
        QDateTime currentTime = QDateTime::currentDateTime();

        QString formattedTime;
        if (usesAMPMFormat) {
            // The locale uses 12-hour format with AM/PM
            formattedTime = currentTime.toString("h:mm:ss AP");
        } else {
            // The locale uses 24-hour format
            formattedTime = currentTime.toString("H:mm:ss");
        }
        datetime->setValue(formattedTime);
        watts = bluetoothManager->device()->wattsMetricforUI();
        watt->setValue(QString::number(watts, 'f', 0));
        weightLoss->setValue(QString::number((miles && !weight_kg_unit) ? bluetoothManager->device()->weightLoss() * 35.274
                                                   : bluetoothManager->device()->weightLoss(),
                                             'f', 2));

        cadence = bluetoothManager->device()->currentCadence().value();
        this->cadence->setValue(QString::number(cadence));
        this->cadence->setAverages(
            QString::number(((bike *)bluetoothManager->device())->currentCadence().average(), 'f', 0),
            QString::number(((bike *)bluetoothManager->device())->currentCadence().max(), 'f', 0));


#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
            lockscreen h;
            static double volumeLast = -1;
            double currentVolume = h.getVolume() * 10.0;
            qDebug() << "volume" << volumeLast << currentVolume;
            QSettings settings;
            bool gears_volume_debouncing = settings.value(QZSettings::gears_volume_debouncing, QZSettings::default_gears_volume_debouncing).toBool();
            if (volumeLast == -1)
                qDebug() << "volume init";
            else if (volumeLast > currentVolume) {
                double diff = volumeLast - currentVolume;
                for (int i = 0; i < diff; i++) {
                    Minus(QStringLiteral("gears"));
                    if(gears_volume_debouncing) {
                        i = diff;
                        break;
                    }
                }
            } else if (volumeLast < currentVolume) {
                double diff = currentVolume - volumeLast;
                for (int i = 0; i < diff; i++) {
                    Plus(QStringLiteral("gears"));
                    if(gears_volume_debouncing) {
                        i = diff;
                        break;
                    }
                }
            }
            volumeLast = currentVolume;
        }
#endif
#endif

        if (bluetoothManager->device()->deviceType() == TREADMILL) {
            double _rss = ((treadmill *)bluetoothManager->device())->runningStressScore();
            odometer->setValue(QString::number(bluetoothManager->device()->odometer() * unit_conversion, 'f', 2));
            refreshRequiredSpeedTile();
            if (bluetoothManager->device()->currentSpeed().value()) {
                pace = 10000 / (((treadmill *)bluetoothManager->device())->currentPace().second() +
                                (((treadmill *)bluetoothManager->device())->currentPace().minute() * 60));
                if (pace < 0) {
                    pace = 0;
                }
            } else {

                pace = 0;
            }
            strideLength = ((treadmill *)bluetoothManager->device())->currentStrideLength().value();
            groundContact = ((treadmill *)bluetoothManager->device())->currentGroundContact().value();
            verticalOscillation = ((treadmill *)bluetoothManager->device())->currentVerticalOscillation().value();
            stepCount = ((treadmill *)bluetoothManager->device())->currentStepCount().value();
            inclination = ((treadmill *)bluetoothManager->device())->currentInclination().value();
            if (((treadmill *)bluetoothManager->device())->currentSpeed().value() > 2)
                this->pace->setValue(
                    ((treadmill *)bluetoothManager->device())->currentPace().toString(QStringLiteral("m:ss")));
            else
                this->pace->setValue(QString(QChar(0x2013)));
            this->pace->setAverages(paceOrDash(((treadmill *)bluetoothManager->device())->averagePace()),
                                    paceOrDash(((treadmill *)bluetoothManager->device())->maxPace()));
            this->avg_pace->setValue(paceOrDash(((treadmill *)bluetoothManager->device())->averagePace()));
            this->avg_pace->setSecondLine(QObject::tr("MAX: ") +
                                          paceOrDash(((treadmill *)bluetoothManager->device())->maxPace()));
            const double adjustedSpeed =
                ((treadmill *)bluetoothManager->device())->gradeAdjustedSpeed(
                    ((treadmill *)bluetoothManager->device())->currentSpeed().value(), inclination);
            if (((treadmill *)bluetoothManager->device())->currentSpeed().value() > 2 && adjustedSpeed > 0) {
                this->grade_adjusted_pace->setValue(
                    ((treadmill *)bluetoothManager->device())->speedToPace(adjustedSpeed).toString(QStringLiteral("m:ss")));
            } else {
                this->grade_adjusted_pace->setValue(QString(QChar(0x2013)));
            }
            this->grade_adjusted_pace->setSecondLine(tr("Incl: ") +
                                                     QString::number(inclination, 'f', 1) + QStringLiteral("%"));
            this->target_power->setValue(
                QString::number(((treadmill *)bluetoothManager->device())->lastRequestedPower().value(), 'f', 0));
            if (trainProgram && trainProgram->isStarted() && trainProgram->powerOffsetForTrainingProgram() != 0) {
                this->target_power->setSecondLine(
                    tr("%1%2W")
                        .arg(trainProgram->powerOffsetForTrainingProgram() > 0 ? QStringLiteral("+")
                                                                              : QStringLiteral(""))
                        .arg(trainProgram->powerOffsetForTrainingProgram()));
            } else {
                this->target_power->setSecondLine(QStringLiteral(""));
            }
            this->inclination->setValue(QString::number(inclination, 'f', 1));
            this->inclination->setAverages(
                QString::number(((treadmill *)bluetoothManager->device())->currentInclination().average(), 'f', 1),
                QString::number(((treadmill *)bluetoothManager->device())->currentInclination().max(), 'f', 1));

            this->stepCount->setValue(QString::number(
                ((treadmill *)bluetoothManager->device())->currentStepCount().value(), 'f', 0));
            this->rss->setValue(QString::number(_rss, 'f', 0));

            this->instantaneousStrideLengthCM->setValue(QString::number(strideLength, 'f', 0));
            this->instantaneousStrideLengthCM->setAverages(
                QString::number(((treadmill *)bluetoothManager->device())->currentStrideLength().average(), 'f', 0),
                QString::number(((treadmill *)bluetoothManager->device())->currentStrideLength().max(), 'f', 0));

            this->groundContactMS->setValue(QString::number(groundContact, 'f', 0));
            this->groundContactMS->setAverages(
                QString::number(((treadmill *)bluetoothManager->device())->currentGroundContact().average(), 'f', 0),
                QString::number(((treadmill *)bluetoothManager->device())->currentGroundContact().max(), 'f', 0));

            this->verticalOscillationMM->setValue(QString::number(verticalOscillation, 'f', 0));
            this->verticalOscillationMM->setAverages(
                QString::number(((treadmill *)bluetoothManager->device())->currentVerticalOscillation().average(), 'f', 0),
                QString::number(((treadmill *)bluetoothManager->device())->currentVerticalOscillation().max(), 'f', 0));

            // if there is no training program, the color is based on presets
            if (!trainProgram || trainProgram->currentRow().speed == -1 || trainProgram->currentRow().upper_speed == -1) {
                if (bluetoothManager->device()->currentSpeed().value() < 9) {
                    speed->setValueFontColor(QStringLiteral("white"));
                    setPaceValueFontColor(QStringLiteral("white"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 10) {
                    speed->setValueFontColor(QStringLiteral("limegreen"));
                    setPaceValueFontColor(QStringLiteral("limegreen"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 11) {
                    speed->setValueFontColor(QStringLiteral("gold"));
                    setPaceValueFontColor(QStringLiteral("gold"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 12) {
                    speed->setValueFontColor(QStringLiteral("orange"));
                    setPaceValueFontColor(QStringLiteral("orange"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 13) {
                    speed->setValueFontColor(QStringLiteral("darkorange"));
                    setPaceValueFontColor(QStringLiteral("darkorange"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 14) {
                    speed->setValueFontColor(QStringLiteral("orangered"));
                    setPaceValueFontColor(QStringLiteral("orangered"));
                } else {
                    speed->setValueFontColor(QStringLiteral("red"));
                    setPaceValueFontColor(QStringLiteral("red"));
                }
            } else {
                // Round speeds to 1 decimal place before comparison to avoid overly strict matching
                double currentSpeed = round(bluetoothManager->device()->currentSpeed().value() * 10.0) / 10.0;
                double upperSpeed = round(trainProgram->currentRow().upper_speed * 10.0) / 10.0;
                double lowerSpeed = round(trainProgram->currentRow().lower_speed * 10.0) / 10.0;

                // Check if speed is in target zone (green)
                if (currentSpeed <= upperSpeed && currentSpeed >= lowerSpeed) {
                    this->target_zone->setValueFontColor(QStringLiteral("limegreen"));
                    setPaceValueFontColor(QStringLiteral("limegreen"));
                }
                // Check if speed is close to target zone (orange)
                else if (currentSpeed <= (upperSpeed + 0.2) && currentSpeed >= (lowerSpeed - 0.2)) {
                    this->target_zone->setValueFontColor(QStringLiteral("orange"));
                    setPaceValueFontColor(QStringLiteral("orange"));
                }
                // Speed is out of range (red)
                else {
                    this->target_zone->setValueFontColor(QStringLiteral("red"));
                    setPaceValueFontColor(QStringLiteral("red"));
                }
            }

            // Use different zone names for walking vs running workouts
            bool isWalkingWorkout = pelotonHandler && pelotonHandler->isWalkingWorkout();

            switch (trainProgram->currentRow().pace_intensity) {
            case 0:
                //: Short tile value: Peloton running/walking pace target zone "Recovery" (not "record"); zones: (Recovery, Easy, Brisk, Moderate, Challenging, Very Hard, Max). Keep it short; abbreviations with a dot.
                this->target_zone->setValue(tr("Rec."));
                break;
            case 1:
                //: Short tile value: Peloton running/walking pace target zone (Recovery, Easy, Brisk, Moderate, Challenging, Very Hard, Max). Keep it short; abbreviations with a dot.
                this->target_zone->setValue(tr("Easy"));
                break;
            case 2:
                if (isWalkingWorkout) {
                    //: Short tile value: Peloton running/walking pace target zone (Recovery, Easy, Brisk, Moderate, Challenging, Very Hard, Max). Keep it short; abbreviations with a dot.
                    this->target_zone->setValue(tr("Brisk"));
                } else {
                    //: Short tile value: Peloton running/walking pace target zone (Recovery, Easy, Brisk, Moderate, Challenging, Very Hard, Max). Keep it short; abbreviations with a dot.
                    this->target_zone->setValue(tr("Moder."));
                }
                break;
            case 3:
                if (isWalkingWorkout) {
                    this->target_zone->setValue(tr("Power"));
                } else {
                    //: Short tile value: Peloton running/walking pace target zone (Recovery, Easy, Brisk, Moderate, Challenging, Very Hard, Max). Keep it short; abbreviations with a dot.
                    this->target_zone->setValue(tr("Chall."));
                }
                break;
            case 4:
                if (isWalkingWorkout) {
                    this->target_zone->setValue(tr("Max"));
                } else {
                    this->target_zone->setValue(tr("Hard"));
                }
                break;
            case 5:
                //: Short tile value: Peloton running/walking pace target zone (Recovery, Easy, Brisk, Moderate, Challenging, Very Hard, Max). Keep it short; abbreviations with a dot.
                this->target_zone->setValue(tr("V.Hard"));
                break;
            case 6:
                this->target_zone->setValue(tr("Max"));
                break;
            default:
                // no pace zone in this row (or no workout loaded): a dash, like the other workout tiles
                this->target_zone->setValue(QString(QChar(0x2013)));
                break;
            }

            if (trainProgram) {
                // in order to see the target pace of a peloton workout even if the speed force for treadmill is disabled
                // a row without a speed target keeps the default -1: a dash instead of an empty value and " - "
                const trainrow paceRow = trainProgram->currentRow();
                if (paceRow.speed > 0) {
                    this->target_pace->setValue(
                        ((treadmill *)bluetoothManager->device())->speedToPace(paceRow.speed).toString(QStringLiteral("m:ss")));
                } else {
                    this->target_pace->setValue(QString(QChar(0x2013)));
                }
                if (paceRow.lower_speed > 0 && paceRow.upper_speed > 0) {
                    this->target_pace->setSecondLine(((treadmill *)bluetoothManager->device())
                                                         ->speedToPace(paceRow.lower_speed)
                                                         .toString(QStringLiteral("m:ss")) +
                                                     " - " +
                                                     ((treadmill *)bluetoothManager->device())
                                                         ->speedToPace(paceRow.upper_speed)
                                                         .toString(QStringLiteral("m:ss")));
                } else {
                    this->target_pace->setSecondLine(QString());
                }
            } else {
                this->target_pace->setValue(
                    ((treadmill *)bluetoothManager->device())->lastRequestedPace().toString(QStringLiteral("m:ss")));
            }
            this->target_speed->setValue(QString::number(
                ((treadmill *)bluetoothManager->device())->lastRequestedSpeed().value() * unit_conversion, 'f', 1));
            const bool treadmill_difficulty_gain_or_offset =
                settings
                    .value(QZSettings::treadmill_difficulty_gain_or_offset,
                           QZSettings::default_treadmill_difficulty_gain_or_offset)
                    .toBool();
            this->target_speed->setSecondLine(treadmillAdjustmentLine(
                bluetoothManager->device()->difficult(),
                bluetoothManager->device()->difficultOffset() * unit_conversion, treadmill_difficulty_gain_or_offset,
                QStringLiteral(" ") + (miles ? QCoreApplication::translate("settings-tiles", "mph")
                                          : QCoreApplication::translate("settings-tiles", "km/h"))));
            this->target_incline->setValue(
                QString::number(((treadmill *)bluetoothManager->device())->lastRequestedInclination().value(), 'f', 1));
            this->target_incline->setSecondLine(treadmillAdjustmentLine(
                bluetoothManager->device()->inclinationDifficult(),
                bluetoothManager->device()->inclinationDifficultOffset(), treadmill_difficulty_gain_or_offset,
                QStringLiteral("%")));

            // originally born for #470. When the treadmill reaches the 0 speed it enters in the pause mode
            // so this logic should care about sync the treadmill state to the UI state
            if (((treadmill *)bluetoothManager->device())->autoPauseWhenSpeedIsZero() &&
                bluetoothManager->device()->currentSpeed().value() == 0 && paused == false && stopped == false) {
                qDebug() << QStringLiteral("autoPauseWhenSpeedIsZero!");
                Start_inner(false);
            } else if (((treadmill *)bluetoothManager->device())->autoStartWhenSpeedIsGreaterThenZero() &&
                       bluetoothManager->device()->currentSpeed().value() > 0 && (paused == true || stopped == true)) {
                qDebug() << QStringLiteral("autoStartWhenSpeedIsGreaterThenZero!");
                Start_inner(false);
            } else if (m_resumeHeld && bluetoothManager->device()->currentSpeed().value() > 0 &&
                       !settings.value(QZSettings::pause_on_start_treadmill,
                                       QZSettings::default_pause_on_start_treadmill).toBool()) {
                qDebug() << QStringLiteral("continued workout: the belt moves");
                Start_inner(false);
            }
        } else if (bluetoothManager->device()->deviceType() == STAIRCLIMBER) {
            odometer->setValue(QString::number(bluetoothManager->device()->odometer() * unit_conversion, 'f', 2));
            stepCount = ((stairclimber *)bluetoothManager->device())->currentStepCount().value();
            inclination = ((stairclimber *)bluetoothManager->device())->currentInclination().value();
            if (((stairclimber *)bluetoothManager->device())->currentSpeed().value() > 2)
                this->pace->setValue(
                    ((stairclimber *)bluetoothManager->device())->currentPace().toString(QStringLiteral("m:ss")));
            else
                this->pace->setValue(QString(QChar(0x2013)));
            this->pace->setAverages(paceOrDash(((stairclimber *)bluetoothManager->device())->averagePace()),
                                    paceOrDash(((stairclimber *)bluetoothManager->device())->maxPace()));
            this->avg_pace->setValue(paceOrDash(((stairclimber *)bluetoothManager->device())->averagePace()));
            this->avg_pace->setSecondLine(QObject::tr("MAX: ") +
                                          paceOrDash(((stairclimber *)bluetoothManager->device())->maxPace()));
            // the stair climber has no target pace: without this the tile kept its initial 0:00
            this->target_pace->setValue(QString(QChar(0x2013)));
            this->inclination->setValue(QString::number(inclination, 'f', 1));
            this->inclination->setAverages(
                QString::number(((stairclimber *)bluetoothManager->device())->currentInclination().average(), 'f', 1),
                QString::number(((stairclimber *)bluetoothManager->device())->currentInclination().max(), 'f', 1));

            this->stepCount->setValue(QString::number(
                ((stairclimber *)bluetoothManager->device())->currentStepCount().value(), 'f', 0));

                   // if there is no training program, the color is based on presets
            if (!trainProgram || trainProgram->currentRow().speed == -1 || trainProgram->currentRow().upper_speed == -1) {
                if (bluetoothManager->device()->currentSpeed().value() < 9) {
                    speed->setValueFontColor(QStringLiteral("white"));
                    setPaceValueFontColor(QStringLiteral("white"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 10) {
                    speed->setValueFontColor(QStringLiteral("limegreen"));
                    setPaceValueFontColor(QStringLiteral("limegreen"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 11) {
                    speed->setValueFontColor(QStringLiteral("gold"));
                    setPaceValueFontColor(QStringLiteral("gold"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 12) {
                    speed->setValueFontColor(QStringLiteral("orange"));
                    setPaceValueFontColor(QStringLiteral("orange"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 13) {
                    speed->setValueFontColor(QStringLiteral("darkorange"));
                    setPaceValueFontColor(QStringLiteral("darkorange"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 14) {
                    speed->setValueFontColor(QStringLiteral("orangered"));
                    setPaceValueFontColor(QStringLiteral("orangered"));
                } else {
                    speed->setValueFontColor(QStringLiteral("red"));
                    setPaceValueFontColor(QStringLiteral("red"));
                }
            } else {
                // Round speeds to 1 decimal place before comparison to avoid overly strict matching
                double currentSpeed = round(bluetoothManager->device()->currentSpeed().value() * 10.0) / 10.0;
                double upperSpeed = round(trainProgram->currentRow().upper_speed * 10.0) / 10.0;
                double lowerSpeed = round(trainProgram->currentRow().lower_speed * 10.0) / 10.0;

                       // Check if speed is in target zone (green)
                if (currentSpeed <= upperSpeed && currentSpeed >= lowerSpeed) {
                    this->target_zone->setValueFontColor(QStringLiteral("limegreen"));
                    setPaceValueFontColor(QStringLiteral("limegreen"));
                }
                // Check if speed is close to target zone (orange)
                else if (currentSpeed <= (upperSpeed + 0.2) && currentSpeed >= (lowerSpeed - 0.2)) {
                    this->target_zone->setValueFontColor(QStringLiteral("orange"));
                    setPaceValueFontColor(QStringLiteral("orange"));
                }
                // Speed is out of range (red)
                else {
                    this->target_zone->setValueFontColor(QStringLiteral("red"));
                    setPaceValueFontColor(QStringLiteral("red"));
                }
            }

            switch (trainProgram->currentRow().pace_intensity) {
            case 0:
                this->target_zone->setValue(tr("Rec."));
                break;
            case 1:
                this->target_zone->setValue(tr("Easy"));
                break;
            case 2:
                this->target_zone->setValue(tr("Moder."));
                break;
            case 3:
                this->target_zone->setValue(tr("Chall."));
                break;
            case 4:
                this->target_zone->setValue(tr("Hard"));
                break;
            case 5:
                this->target_zone->setValue(tr("V.Hard"));
                break;
            case 6:
                this->target_zone->setValue(tr("Max"));
                break;
            default:
                // no pace zone in this row (or no workout loaded)
                this->target_zone->setValue(QString(QChar(0x2013)));
                break;
            }
        } else if (bluetoothManager->device()->deviceType() == BIKE) {

            // bike has no pace of its own: bluetoothdevice computes it from the speed
            this->pace->setValue(paceOrDash(bluetoothManager->device()->currentPace()));
            this->pace->setAverages(paceOrDash(bluetoothManager->device()->averagePace()),
                                    paceOrDash(bluetoothManager->device()->maxPace()));

            bool pelotoncadence =
                settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();

            if (!pelotoncadence) {
                inclination = ((bike *)bluetoothManager->device())->currentInclination().value();
                this->inclination->setValue(QString::number(inclination, 'f', 1));
                this->inclination->setAverages(
                    QString::number(((bike *)bluetoothManager->device())->currentInclination().average(), 'f', 1),
                    QString::number(((bike *)bluetoothManager->device())->currentInclination().max(), 'f', 1));
            }
            if (bluetoothManager->externalInclination())
                extIncline->setValue(
                    QString::number(bluetoothManager->externalInclination()->currentInclination().value(), 'f', 1));
            double elite_rizer_gain =
                settings.value(QZSettings::elite_rizer_gain, QZSettings::default_elite_rizer_gain).toDouble();
            ergMode->setLargeButtonColor(settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool() ? "#008000" :"#8B0000");
            
            // Update automatic virtual shifting tile colors based on active profile
            int currentProfile = settings.value(QZSettings::automatic_virtual_shifting_profile, QZSettings::default_automatic_virtual_shifting_profile).toInt();
            autoVirtualShiftingCruise->setLargeButtonColor(currentProfile == 0 ? QStringLiteral("green") : QStringLiteral("red"));
            autoVirtualShiftingClimb->setLargeButtonColor(currentProfile == 1 ? QStringLiteral("green") : QStringLiteral("red"));
            autoVirtualShiftingSprint->setLargeButtonColor(currentProfile == 2 ? QStringLiteral("green") : QStringLiteral("red"));

            // Update power averaging tile text and color based on active mode
            bool power3s = settings.value(QZSettings::power_avg_3s, QZSettings::default_power_avg_3s).toBool();
            bool power5s = settings.value(QZSettings::power_avg_5s, QZSettings::default_power_avg_5s).toBool();
            if (!power3s && !power5s) {
                powerAvg->setLargeButtonLabel(tr("Off"));
                powerAvg->setLargeButtonColor(QStringLiteral("grey"));
            } else if (power3s) {
                powerAvg->setLargeButtonLabel(tr("3s avg"));
                powerAvg->setLargeButtonColor(QStringLiteral("green"));
            } else {
                powerAvg->setLargeButtonLabel(tr("5s avg"));
                powerAvg->setLargeButtonColor(QStringLiteral("blue"));
            }

            extIncline->setSecondLine(tr("Gain: ") + QString::number(elite_rizer_gain, 'f', 1));
            odometer->setValue(QString::number(bluetoothManager->device()->odometer() * unit_conversion, 'f', 2));
            resistance = ((bike *)bluetoothManager->device())->currentResistance().value();
            peloton_resistance = ((bike *)bluetoothManager->device())->pelotonResistance().value();
            this->peloton_resistance->setValue(QString::number(peloton_resistance, 'f', 0));
            this->target_resistance->setValue(
                QString::number(((bike *)bluetoothManager->device())->lastRequestedResistance().value(), 'f', 0));
            this->target_peloton_resistance->setValue(QString::number(
                ((bike *)bluetoothManager->device())->lastRequestedPelotonResistance().value(), 'f', 0));
            this->target_cadence->setValue(
                QString::number(((bike *)bluetoothManager->device())->lastRequestedCadence().value(), 'f', 0));
            this->target_power->setValue(
                QString::number(((bike *)bluetoothManager->device())->lastRequestedPower().value(), 'f', 0));
            const double rawInclination = ((bike *)bluetoothManager->device())->lastRequestedInclination();
            this->target_incline->setValue(rawInclination != -100 ? QString::number(rawInclination, 'f', 1) : QStringLiteral("N/A"));
            this->target_incline->setSecondLine(QStringLiteral(""));
            if (trainProgram && trainProgram->isStarted() && trainProgram->powerOffsetForTrainingProgram() != 0) {
                this->target_power->setSecondLine(
                    tr("%1%2W")
                        .arg(trainProgram->powerOffsetForTrainingProgram() > 0 ? QStringLiteral("+")
                                                                              : QStringLiteral(""))
                        .arg(trainProgram->powerOffsetForTrainingProgram()));
            } else {
                this->target_power->setSecondLine(QStringLiteral(""));
            }
            this->resistance->setValue(QString::number(resistance, 'f', 0));
            updateResistanceLevel();
            updateGearsValue();

            this->resistance->setAverages(
                QString::number(((bike *)bluetoothManager->device())->currentResistance().average(), 'f', 0),
                QString::number(((bike *)bluetoothManager->device())->currentResistance().max(), 'f', 0));
            this->peloton_resistance->setAverages(
                QString::number(((bike *)bluetoothManager->device())->pelotonResistance().average(), 'f', 0),
                QString::number(((bike *)bluetoothManager->device())->pelotonResistance().max(), 'f', 0));
            if (trainProgram && trainProgram->isStarted() && trainProgram->resistanceOffsetForTrainingProgram() != 0) {
                this->target_resistance->setSecondLine(
                    QStringLiteral("%1%2")
                        .arg(trainProgram->resistanceOffsetForTrainingProgram() > 0 ? QStringLiteral("+")
                                                                                    : QStringLiteral(""))
                        .arg(trainProgram->resistanceOffsetForTrainingProgram()));
            } else {
                // the difficulty gain that the + and - buttons of the tile change (bike::changeResistance)
                this->target_resistance->setSecondLine(
                    QString::number(qRound(bluetoothManager->device()->difficult() * 100.0)) + QLatin1Char('%'));
            }

            // degrees from every steering source (Elite Sterzo, Elite Rizer, Trixter); the degree sign as
            // QChar, so the source stays ASCII
            this->steeringAngle->setValue(
                QString::number(((bike *)bluetoothManager->device())->currentSteeringAngle().value(), 'f', 1) +
                QChar(0x00B0));

            if (updateTargetPowerOverride((bike *)bluetoothManager->device())) {
                qDebug() << QStringLiteral("using target power tile for ERG workout manually");
                ((bike *)bluetoothManager->device())
                    ->changePower(((bike *)bluetoothManager->device())->lastRequestedPower().value());

                virtualbike *virtualBike = ((bike *)bluetoothManager->device())->VirtualBike();
                if (!m_overridePowerWarned &&
                    bike::targetPowerOverridesExternalApp(
                        virtualBike ? virtualBike->whenLastFTMSFrameReceived() : 0,
                        QDateTime::currentMSecsSinceEpoch(),
                        settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool(),
                        bluetoothManager->device()->autoResistance())) {
                    m_overridePowerWarned = true;
                    qDebug() << QStringLiteral("target power tile is overriding the external app commands");
                    setToastUntilTapped(tr("QZ target power is overriding the app's commands. Pause QZ and resume it to give control back to the app."),
                                        QStringLiteral("target power"));
                }
            }

        } else if (bluetoothManager->device()->deviceType() == ROWING) {
            rower_pace_level->setValue(QString::number(qBound(1, settings.value(QZSettings::peloton_rower_level, QZSettings::default_peloton_rower_level).toInt(), 10)));
            if (bluetoothManager->device()->currentSpeed().value()) {
                pace = 10000 / (((rower *)bluetoothManager->device())->currentPace().second() +
                                (((rower *)bluetoothManager->device())->currentPace().minute() * 60));
                if (pace < 0) {
                    pace = 0;
                }
            } else {

                pace = 0;
            }

            this->gears->setValue(QString::number(((rower *)bluetoothManager->device())->gears()));
            this->gears->setDrive(QVariantMap());
            this->pace_last500m->setValue(paceOrDash(((rower *)bluetoothManager->device())->lastPace500m()));

            this->pace->setValue(paceOrDash(((rower *)bluetoothManager->device())->currentPace()));
            this->pace->setAverages(paceOrDash(((rower *)bluetoothManager->device())->averagePace()),
                                    paceOrDash(((rower *)bluetoothManager->device())->maxPace()));
            this->avg_pace->setValue(paceOrDash(((rower *)bluetoothManager->device())->averagePace()));
            this->avg_pace->setSecondLine(QObject::tr("MAX: ") +
                                          paceOrDash(((rower *)bluetoothManager->device())->maxPace()));
            // nothing requested yet (speed 0) gives a 0:00 pace: a dash, like the treadmill target pace
            if (((rower *)bluetoothManager->device())->lastRequestedSpeed().value() > 0) {
                this->target_pace->setValue(
                    ((rower *)bluetoothManager->device())->lastRequestedPace().toString(QStringLiteral("m:ss")));
            } else {
                this->target_pace->setValue(QString(QChar(0x2013)));
            }
            // Power-zone watt ranges belong to bikes, not to Peloton rowing effort cues.
            if (!this->target_zone->secondLine().isEmpty()) {
                this->target_zone->setSecondLine(QString());
            }
            if (trainProgram) {
                // a row without a pace range keeps the default -1: no " - " under the value
                if (trainProgram->currentRow().lower_speed > 0 && trainProgram->currentRow().upper_speed > 0) {
                    this->target_pace->setSecondLine(((rower *)bluetoothManager->device())
                                                         ->speedToPace(trainProgram->currentRow().lower_speed)
                                                         .toString(QStringLiteral("m:ss")) +
                                                     " - " +
                                                     ((rower *)bluetoothManager->device())
                                                         ->speedToPace(trainProgram->currentRow().upper_speed)
                                                         .toString(QStringLiteral("m:ss")));
                } else {
                    this->target_pace->setSecondLine(QString());
                }

                if (((rower *)bluetoothManager->device())->lastRequestedCadence().value() > 0) {
                    if (bluetoothManager->device()->currentSpeed().value() <= trainProgram->currentRow().upper_speed &&
                        bluetoothManager->device()->currentSpeed().value() >= trainProgram->currentRow().lower_speed) {
                        this->target_zone->setValueFontColor(QStringLiteral("limegreen"));
                        setPaceValueFontColor(QStringLiteral("limegreen"));
                    } else if (bluetoothManager->device()->currentSpeed().value() <=
                                   (trainProgram->currentRow().upper_speed + 0.2) &&
                               bluetoothManager->device()->currentSpeed().value() >=
                                   (trainProgram->currentRow().lower_speed - 0.2)) {
                        this->target_zone->setValueFontColor(QStringLiteral("orange"));
                        setPaceValueFontColor(QStringLiteral("orange"));
                    } else {
                        this->target_zone->setValueFontColor(QStringLiteral("red"));
                        setPaceValueFontColor(QStringLiteral("red"));
                    }
                } else {
                    this->target_zone->setValueFontColor(QStringLiteral("white"));
                    setPaceValueFontColor(QStringLiteral("white"));
                }
                switch (trainProgram->currentRow().pace_intensity) {
                case 0:
                    this->target_zone->setValue(tr("Rec."));
                    break;
                case 1:
                    this->target_zone->setValue(tr("Easy"));
                    break;
                case 2:
                    this->target_zone->setValue(tr("Moder."));
                    break;
                case 3:
                    this->target_zone->setValue(tr("Chall."));
                    break;
                case 4:
                    this->target_zone->setValue(tr("Max"));
                    break;
                default:
                    // no pace zone in this row (or no workout loaded)
                    this->target_zone->setValue(QString(QChar(0x2013)));
                    break;
                }
            } else {
                // Don't keep showing the previous Peloton cue after its workout ends.
                this->target_zone->setValue(QString(QChar(0x2013)));
                this->target_zone->setValueFontColor(QStringLiteral("white"));
            }
            odometer->setValue(QString::number(bluetoothManager->device()->odometer() * 1000.0, 'f', 0));
            resistance = ((rower *)bluetoothManager->device())->currentResistance().value();
            peloton_resistance = ((rower *)bluetoothManager->device())->pelotonResistance().value();
            totalStrokes = ((rower *)bluetoothManager->device())->currentStrokesCount().value();
            avgStrokesRate = ((rower *)bluetoothManager->device())->currentCadence().average();
            maxStrokesRate = ((rower *)bluetoothManager->device())->currentCadence().max();
            avgStrokesLength = ((rower *)bluetoothManager->device())->currentStrokesLength().average();
            this->strokesCount->setValue(
                QString::number(((rower *)bluetoothManager->device())->currentStrokesCount().value(), 'f', 0));
            this->strokesLength->setValue(
                QString::number(((rower *)bluetoothManager->device())->currentStrokesLength().value(), 'f', 2));

            this->target_speed->setValue(QString::number(
                ((rower *)bluetoothManager->device())->lastRequestedSpeed().value() * unit_conversion, 'f', 1));

            this->peloton_resistance->setValue(QString::number(peloton_resistance, 'f', 0));
            this->target_resistance->setValue(
                QString::number(((rower *)bluetoothManager->device())->lastRequestedResistance().value(), 'f', 0));
            this->target_peloton_resistance->setValue(QString::number(
                ((rower *)bluetoothManager->device())->lastRequestedPelotonResistance().value(), 'f', 0));
            this->target_cadence->setValue(
                QString::number(((rower *)bluetoothManager->device())->lastRequestedCadence().value(), 'f', 0));
            this->target_power->setValue(
                QString::number(((rower *)bluetoothManager->device())->lastRequestedPower().value(), 'f', 0));
            if (trainProgram && trainProgram->isStarted() && trainProgram->powerOffsetForTrainingProgram() != 0) {
                this->target_power->setSecondLine(
                    tr("%1%2W")
                        .arg(trainProgram->powerOffsetForTrainingProgram() > 0 ? QStringLiteral("+")
                                                                              : QStringLiteral(""))
                        .arg(trainProgram->powerOffsetForTrainingProgram()));
            } else {
                this->target_power->setSecondLine(QStringLiteral(""));
            }
            this->resistance->setValue(QString::number(resistance, 'f', 0));
            updateResistanceLevel();

            this->resistance->setAverages(
                QString::number(((rower *)bluetoothManager->device())->currentResistance().average(), 'f', 0),
                QString::number(((rower *)bluetoothManager->device())->currentResistance().max(), 'f', 0));
            this->peloton_resistance->setAverages(
                QString::number(((rower *)bluetoothManager->device())->pelotonResistance().average(), 'f', 0),
                QString::number(((rower *)bluetoothManager->device())->pelotonResistance().max(), 'f', 0));
            // the difficulty gain that the + and - buttons of the tile change (rower::changeResistance)
            this->target_resistance->setSecondLine(
                QString::number(qRound(bluetoothManager->device()->difficult() * 100.0)) + QLatin1Char('%'));
            this->strokesLength->setAverages(
                QString::number(((rower *)bluetoothManager->device())->currentStrokesLength().average(), 'f', 1),
                QString::number(((rower *)bluetoothManager->device())->currentStrokesLength().max(), 'f', 1));

            // if there is no training program, the color is based on presets
            if (!trainProgram || trainProgram->currentRow().speed == -1) {
                if (bluetoothManager->device()->currentSpeed().value() < 8) {
                    speed->setValueFontColor(QStringLiteral("white"));
                    setPaceValueFontColor(QStringLiteral("white"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 10) {
                    speed->setValueFontColor(QStringLiteral("limegreen"));
                    setPaceValueFontColor(QStringLiteral("limegreen"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 11) {
                    speed->setValueFontColor(QStringLiteral("gold"));
                    setPaceValueFontColor(QStringLiteral("gold"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 12) {
                    speed->setValueFontColor(QStringLiteral("orange"));
                    setPaceValueFontColor(QStringLiteral("orange"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 13) {
                    speed->setValueFontColor(QStringLiteral("darkorange"));
                    setPaceValueFontColor(QStringLiteral("darkorange"));
                } else if (bluetoothManager->device()->currentSpeed().value() < 14) {
                    speed->setValueFontColor(QStringLiteral("orangered"));
                    setPaceValueFontColor(QStringLiteral("orangered"));
                } else {
                    speed->setValueFontColor(QStringLiteral("red"));
                    setPaceValueFontColor(QStringLiteral("red"));
                }
            }

        } else if (bluetoothManager->device()->deviceType() == JUMPROPE) {
                odometer->setValue(QString::number(bluetoothManager->device()->odometer() * unit_conversion, 'f', 2));
                if (bluetoothManager->device()->currentSpeed().value()) {
                    pace = 10000 / (((treadmill *)bluetoothManager->device())->currentPace().second() +
                                    (((treadmill *)bluetoothManager->device())->currentPace().minute() * 60));
                    if (pace < 0) {
                        pace = 0;
                    }
                } else {

                    pace = 0;
                }
                stepCount = ((jumprope *)bluetoothManager->device())->JumpsCount.value();
                inclination = ((jumprope *)bluetoothManager->device())->JumpsSequence.value();
                if (((jumprope *)bluetoothManager->device())->currentSpeed().value() > 2)
                    this->pace->setValue(
                        ((jumprope *)bluetoothManager->device())->currentPace().toString(QStringLiteral("m:ss")));
                else
                    this->pace->setValue(QString(QChar(0x2013)));
                this->pace->setAverages(paceOrDash(((jumprope *)bluetoothManager->device())->averagePace()),
                                        paceOrDash(((jumprope *)bluetoothManager->device())->maxPace()));
                this->avg_pace->setValue(paceOrDash(((jumprope *)bluetoothManager->device())->averagePace()));
                this->avg_pace->setSecondLine(QObject::tr("MAX: ") +
                                              paceOrDash(((jumprope *)bluetoothManager->device())->maxPace()));
                // the jump rope has no target pace or zone: without this the tiles kept their initial 0:00 and 1
                this->target_pace->setValue(QString(QChar(0x2013)));
                this->target_zone->setValue(QString(QChar(0x2013)));
                this->inclination->setValue(QString::number(inclination, 'f', 0));
                this->inclination->setSecondLine("");
                this->stepCount->setValue(QString::number(stepCount, 'f', 0));

                // Sequence of jumps resetted and number of jumps > 0, so i have to start a new lap
                if(inclination == 0 && ((jumprope *)bluetoothManager->device())->JumpsCount.lapValue() > 0)
                    lapTrigger = true;

        } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {

            if (((elliptical *)bluetoothManager->device())->currentSpeed().value() > 2)
                this->pace->setValue(
                    ((elliptical *)bluetoothManager->device())->currentPace().toString(QStringLiteral("m:ss")));
            else
                this->pace->setValue(QString(QChar(0x2013)));
            this->pace->setAverages(paceOrDash(((elliptical *)bluetoothManager->device())->averagePace()),
                                    paceOrDash(((elliptical *)bluetoothManager->device())->maxPace()));
            this->avg_pace->setValue(paceOrDash(((elliptical *)bluetoothManager->device())->averagePace()));
            this->avg_pace->setSecondLine(QObject::tr("MAX: ") +
                                          paceOrDash(((elliptical *)bluetoothManager->device())->maxPace()));
            // the elliptical has no target pace: without this the tile kept its initial 0:00
            this->target_pace->setValue(QString(QChar(0x2013)));
            odometer->setValue(QString::number(bluetoothManager->device()->odometer() * unit_conversion, 'f', 2));
            resistance = ((elliptical *)bluetoothManager->device())->currentResistance().value();
            peloton_resistance = ((elliptical *)bluetoothManager->device())->pelotonResistance().value();
            this->peloton_resistance->setValue(QString::number(peloton_resistance, 'f', 0));
            this->target_resistance->setValue(
                QString::number(((elliptical *)bluetoothManager->device())->lastRequestedResistance().value(), 'f', 0));
            this->target_peloton_resistance->setValue(QString::number(
                ((elliptical *)bluetoothManager->device())->lastRequestedPelotonResistance().value(), 'f', 0));
            this->resistance->setValue(QString::number(resistance, 'f', 0));
            updateResistanceLevel();
            this->peloton_resistance->setAverages(
                QString::number(((elliptical *)bluetoothManager->device())->pelotonResistance().average(), 'f', 0),
                QString::number(((elliptical *)bluetoothManager->device())->pelotonResistance().max(), 'f', 0));
            // the difficulty set by the + and - buttons of the tile; elliptical::changeResistance does not apply it,
            // only drivers that read difficult() do
            this->target_resistance->setSecondLine(
                QString::number(qRound(bluetoothManager->device()->difficult() * 100.0)) + QLatin1Char('%'));
            inclination = ((elliptical *)bluetoothManager->device())->currentInclination().value();
            this->inclination->setValue(QString::number(inclination, 'f', 1));
            this->inclination->setAverages(
                QString::number(((elliptical *)bluetoothManager->device())->currentInclination().average(), 'f', 1),
                QString::number(((elliptical *)bluetoothManager->device())->currentInclination().max(), 'f', 1));

            this->gears->setValue(QString::number(((elliptical *)bluetoothManager->device())->gears()));
            this->gears->setDrive(QVariantMap());
            this->target_speed->setValue(QString::number(
                ((elliptical *)bluetoothManager->device())->lastRequestedSpeed().value() * unit_conversion, 'f', 1));

            this->target_cadence->setValue(
                QString::number(((elliptical *)bluetoothManager->device())->lastRequestedCadence().value(), 'f', 0));
        }

        // Common elevation and negative elevation handling for all device types
        // Negative elevation gain (descent)
        this->negative_inclination->setValue(
            QString::number(bluetoothManager->device()->negativeElevationGain().value() *
                            meter_feet_conversion, 'f', (miles ? 0 : 1)));
        // Check if speed and inclination are not zero before showing rate
        if (bluetoothManager->device()->currentSpeed().value() > 0 &&
            bluetoothManager->device()->currentInclination().value() < 0) {
            this->negative_inclination->setSecondLine(
                QString::number(bluetoothManager->device()->negativeElevationGain().rate1s() * 60.0 *
                                    meter_feet_conversion,
                                'f', (miles ? 0 : 1)) +
                tr(" /min"));
        } else {
            this->negative_inclination->setSecondLine("");
        }

        // Elevation gain (ascent)
        elevation->setValue(
            QString::number(bluetoothManager->device()->elevationGain().value() * meter_feet_conversion,
                            'f', (miles ? 0 : 1)));
        // Check if speed and inclination are not zero before showing rate
        if (bluetoothManager->device()->currentSpeed().value() > 0 &&
            bluetoothManager->device()->currentInclination().value() > 0) {
            elevation->setSecondLine(
                QString::number(bluetoothManager->device()->elevationGain().rate1s() * 60.0 *
                                    meter_feet_conversion,
                                'f', (miles ? 0 : 1)) +
                tr(" /min"));
        } else {
            elevation->setSecondLine("");
        }

        watt->setAverages(QString::number((bluetoothManager->device())->wattsMetric().average(), 'f', 0),
                          QString::number((bluetoothManager->device())->wattsMetric().max(), 'f', 0));

        if (trainProgram) {
            int8_t lower_requested_peloton_resistance = trainProgram->currentRow().lower_requested_peloton_resistance;
            int8_t upper_requested_peloton_resistance = trainProgram->currentRow().upper_requested_peloton_resistance;
            double lower_requested_peloton_resistance_to_bike_resistance = 0;
            if (bluetoothManager->device()->deviceType() == BIKE)
                lower_requested_peloton_resistance_to_bike_resistance =
                    ((bike *)bluetoothManager->device())->pelotonToBikeResistance(lower_requested_peloton_resistance);
            else if (bluetoothManager->device()->deviceType() == ROWING)
                lower_requested_peloton_resistance_to_bike_resistance =
                    ((rower *)bluetoothManager->device())->pelotonToBikeResistance(lower_requested_peloton_resistance);
            else if (bluetoothManager->device()->deviceType() == ELLIPTICAL)
                lower_requested_peloton_resistance_to_bike_resistance =
                    ((elliptical *)bluetoothManager->device())
                        ->pelotonToEllipticalResistance(lower_requested_peloton_resistance);

            if (lower_requested_peloton_resistance != -1) {
                this->target_peloton_resistance->setSecondLine(
                    tr("MIN: ") + QString::number(lower_requested_peloton_resistance, 'f', 0) +
                    QObject::tr(" MAX: ") + QString::number(upper_requested_peloton_resistance, 'f', 0));
            } else {
                this->target_peloton_resistance->setSecondLine(QLatin1String(""));
            }

            if (settings
                    .value(QZSettings::tile_peloton_resistance_color_enabled,
                           QZSettings::default_tile_peloton_resistance_color_enabled)
                    .toBool()) {
                if (lower_requested_peloton_resistance == -1) {
                    this->peloton_resistance->setValueFontColor(QStringLiteral("white"));
                } else if (resistance < lower_requested_peloton_resistance_to_bike_resistance) {
                    // we need to compare the real resistance and not the peloton resistance because most of the bikes
                    // have a 1:3 conversion so this compare will be always true even if the actual resistance is the
                    // same #1608
                    this->peloton_resistance->setValueFontColor(QStringLiteral("red"));
                } else if (((int8_t)qRound(peloton_resistance)) <= upper_requested_peloton_resistance) {
                    this->peloton_resistance->setValueFontColor(QStringLiteral("limegreen"));
                } else {
                    this->peloton_resistance->setValueFontColor(QStringLiteral("orange"));
                }
            }

            int16_t lower_cadence = trainProgram->currentRow().lower_cadence;
            int16_t upper_cadence = trainProgram->currentRow().upper_cadence;
            if (lower_cadence != -1) {
                this->target_cadence->setSecondLine(tr("MIN: ") + QString::number(lower_cadence, 'f', 0) +
                                                    QObject::tr(" MAX: ") + QString::number(upper_cadence, 'f', 0));
            } else {
                this->target_cadence->setSecondLine(QLatin1String(""));
            }

            if (settings.value(QZSettings::tile_cadence_color_enabled, QZSettings::default_tile_cadence_color_enabled)
                    .toBool()) {
                if (lower_cadence == -1) {
                    this->cadence->setValueFontColor(QStringLiteral("white"));
                } else if (cadence < lower_cadence) {
                    this->cadence->setValueFontColor(QStringLiteral("red"));
                } else if (cadence <= upper_cadence) {
                    this->cadence->setValueFontColor(QStringLiteral("limegreen"));
                } else {
                    this->cadence->setValueFontColor(QStringLiteral("orange"));
                }
            }
        }

        double ftpPerc = 0;
        QString ftpMinW = QStringLiteral("0");
        QString ftpMaxW = QStringLiteral("0");
        double requestedPerc = 0;
        double requestedZone = 1;
        QString requestedMinW = QStringLiteral("0");
        QString requestedMaxW = QStringLiteral("0");

        if (ftpSetting > 0) {
            ftpPerc = (watts / ftpSetting) * 100.0;
            if (bluetoothManager->device()->deviceType() == BIKE) {
                requestedPerc =
                    (((bike *)bluetoothManager->device())->lastRequestedPower().value() / ftpSetting) * 100.0;
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                requestedPerc =
                    (((rower *)bluetoothManager->device())->lastRequestedPower().value() / ftpSetting) * 100.0;
            }
        }
        if (ftpPerc < 56) {
            ftpMinW = QString::number(0, 'f', 0);
            ftpMaxW = QString::number(ftpSetting * 0.55, 'f', 0);
            ftpZone = 1;
            ftpZone += (ftpPerc / 56);
            if (ftpZone >= 1.95) { // double precision could cause unwanted approximation
                ftpZone = 1.9;
            }
            ftp->setValueFontColor(QStringLiteral("white"));
            setWattValueFontColor(QStringLiteral("white"));
        } else if (ftpPerc < 76) {

            ftpMinW = QString::number((ftpSetting * 0.55) + 1, 'f', 0);
            ftpMaxW = QString::number(ftpSetting * 0.75, 'f', 0);
            ftpZone = 2;
            ftpZone += ((ftpPerc - 56) / 20);
            if (ftpZone >= 2.95) { // double precision could cause unwanted approximation
                ftpZone = 2.9;
            }
            ftp->setValueFontColor(QStringLiteral("limegreen"));
            setWattValueFontColor(QStringLiteral("limegreen"));
        } else if (ftpPerc < 91) {

            ftpMinW = QString::number((ftpSetting * 0.75) + 1, 'f', 0);
            ftpMaxW = QString::number(ftpSetting * 0.90, 'f', 0);
            ftpZone = 3;
            ftpZone += ((ftpPerc - 76) / 15);
            if (ftpZone >= 3.95) { // double precision could cause unwanted approximation
                ftpZone = 3.9;
            }
            ftp->setValueFontColor(QStringLiteral("gold"));
            setWattValueFontColor(QStringLiteral("gold"));
        } else if (ftpPerc < 106) {

            ftpMinW = QString::number((ftpSetting * 0.90) + 1, 'f', 0);
            ftpMaxW = QString::number(ftpSetting * 1.05, 'f', 0);
            ftpZone = 4;
            ftpZone += ((ftpPerc - 91) / 15);
            if (ftpZone >= 4.95) { // double precision could cause unwanted approximation
                ftpZone = 4.9;
            }
            ftp->setValueFontColor(QStringLiteral("orange"));
            setWattValueFontColor(QStringLiteral("orange"));
        } else if (ftpPerc < 121) {

            ftpMinW = QString::number((ftpSetting * 1.05) + 1, 'f', 0);
            ftpMaxW = QString::number(ftpSetting * 1.20, 'f', 0);
            ftpZone = 5;
            ftpZone += ((ftpPerc - 106) / 15);
            if (ftpZone >= 5.95) { // double precision could cause unwanted approximation
                ftpZone = 5.9;
            }
            ftp->setValueFontColor(QStringLiteral("darkorange"));
            setWattValueFontColor(QStringLiteral("darkorange"));
        } else if (ftpPerc < 151) {

            ftpMinW = QString::number((ftpSetting * 1.20) + 1, 'f', 0);
            ftpMaxW = QString::number(ftpSetting * 1.50, 'f', 0);
            ftpZone = 6;
            ftpZone += ((ftpPerc - 121) / 30);
            if (ftpZone >= 6.95) { // double precision could cause unwanted approximation
                ftpZone = 6.9;
            }
            ftp->setValueFontColor(QStringLiteral("orangered"));
            setWattValueFontColor(QStringLiteral("orangered"));
        } else {

            ftpMinW = QString::number((ftpSetting * 1.50) + 1, 'f', 0);
            ftpMaxW = QStringLiteral("∞");
            ftpZone = 7;

            ftp->setValueFontColor(QStringLiteral("red"));
            setWattValueFontColor(QStringLiteral("red"));
        }
        bluetoothManager->device()->setPowerZone(ftpZone);
        ftp->setValue(QStringLiteral("Z") + QString::number(ftpZone, 'f', 1));
        ftp->setSecondLine(ftpMinW + QStringLiteral("-") + ftpMaxW + tr("W ") +
                           QString::number(ftpPerc, 'f', 0) + QStringLiteral("%"));

        if (bluetoothManager->device()->deviceType() == BIKE) {
            if (requestedPerc < 56) {

                requestedMinW = QString::number(0, 'f', 0);
                requestedMaxW = QString::number(ftpSetting * 0.55, 'f', 0);
                requestedZone = 1;
                requestedZone += (requestedPerc / 56);
                if (requestedZone >= 2) { // double precision could cause unwanted approximation
                    requestedZone = 1.9999;
                }
                target_zone->setValueFontColor(QStringLiteral("white"));
            } else if (requestedPerc < 76) {

                requestedMinW = QString::number((ftpSetting * 0.55) + 1, 'f', 0);
                requestedMaxW = QString::number(ftpSetting * 0.75, 'f', 0);
                requestedZone = 2;
                requestedZone += ((requestedPerc - 56) / 20);
                if (requestedZone >= 3) { // double precision could cause unwanted approximation
                    requestedZone = 2.9999;
                }
                target_zone->setValueFontColor(QStringLiteral("limegreen"));
            } else if (requestedPerc < 91) {

                requestedMinW = QString::number((ftpSetting * 0.75) + 1, 'f', 0);
                requestedMaxW = QString::number(ftpSetting * 0.90, 'f', 0);
                requestedZone = 3;
                requestedZone += ((requestedPerc - 76) / 15);
                if (requestedZone >= 4) { // double precision could cause unwanted approximation
                    requestedZone = 3.9999;
                }
                target_zone->setValueFontColor(QStringLiteral("gold"));
            } else if (requestedPerc < 106) {

                requestedMinW = QString::number((ftpSetting * 0.90) + 1, 'f', 0);
                requestedMaxW = QString::number(ftpSetting * 1.05, 'f', 0);
                requestedZone = 4;
                requestedZone += ((requestedPerc - 91) / 15);
                if (requestedZone >= 5) { // double precision could cause unwanted approximation
                    requestedZone = 4.9999;
                }
                target_zone->setValueFontColor(QStringLiteral("orange"));
            } else if (requestedPerc < 121) {

                requestedMinW = QString::number((ftpSetting * 1.05) + 1, 'f', 0);
                requestedMaxW = QString::number(ftpSetting * 1.20, 'f', 0);
                requestedZone = 5;
                requestedZone += ((requestedPerc - 106) / 15);
                if (requestedZone >= 6) { // double precision could cause unwanted approximation
                    requestedZone = 5.9999;
                }
                target_zone->setValueFontColor(QStringLiteral("darkorange"));
            } else if (requestedPerc < 151) {

                requestedMinW = QString::number((ftpSetting * 1.20) + 1, 'f', 0);
                requestedMaxW = QString::number(ftpSetting * 1.50, 'f', 0);
                requestedZone = 6;
                requestedZone += ((requestedPerc - 121) / 30);
                if (requestedZone >= 7) { // double precision could cause unwanted approximation
                    requestedZone = 6.9999;
                }
                target_zone->setValueFontColor(QStringLiteral("orangered"));
            } else {

                requestedMinW = QString::number((ftpSetting * 1.50) + 1, 'f', 0);
                requestedMaxW = QStringLiteral("∞");
                requestedZone = 7;

                target_zone->setValueFontColor(QStringLiteral("red"));
            }
            bluetoothManager->device()->setTargetPowerZone(requestedZone);
            target_zone->setValue(QStringLiteral("Z") + QString::number(requestedZone, 'f', 1));
            target_zone->setSecondLine(requestedMinW + QStringLiteral("-") + requestedMaxW + tr("W ") +
                                       QString::number(requestedPerc, 'f', 0) + QStringLiteral("%"));
        }

        QString Z;
        double maxHeartRate = heartRateMax();
        double percHeartRate = (bluetoothManager->device()->currentHeart().value() * 100) / maxHeartRate;
        double currentHRZoneDisplay =
            interpolatedHeartZone(percHeartRate,
                                  settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1)
                                      .toDouble(),
                                  settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2)
                                      .toDouble(),
                                  settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3)
                                      .toDouble(),
                                  settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4)
                                      .toDouble());
        double hrCurrentZoneRangeMin = 0;
        double hrCurrentZoneRangeMax = maxHeartRate;

        if (percHeartRate <
            settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble()) {
            currentHRZone = 1;
            currentHRZone +=
                (percHeartRate /
                 settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble());
            if (currentHRZone >= 2) { // double precision could cause unwanted approximation
                currentHRZone = 1.9999;
            }
            hrCurrentZoneRangeMax =
                ((settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble() *
                  maxHeartRate) /
                 100) -
                1;
            heart->setValueFontColor(QStringLiteral("lightsteelblue"));
        } else if (percHeartRate <
                   settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble()) {
            currentHRZone = 2;
            currentHRZone +=
                ((percHeartRate -
                  settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble()) /
                 (settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble() -
                  settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble()));
            if (currentHRZone >= 3) { // double precision could cause unwanted approximation
                currentHRZone = 2.9999;
            }
            hrCurrentZoneRangeMin =
                (settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble() *
                 maxHeartRate) /
                100;
            hrCurrentZoneRangeMax =
                ((settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble() *
                  maxHeartRate) /
                 100) -
                1;
            heart->setValueFontColor(QStringLiteral("green"));
        } else if (percHeartRate <
                   settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble()) {
            currentHRZone = 3;
            currentHRZone +=
                ((percHeartRate -
                  settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble()) /
                 (settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble() -
                  settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble()));
            if (currentHRZone >= 4) { // double precision could cause unwanted approximation
                currentHRZone = 3.9999;
            }
            hrCurrentZoneRangeMin =
                (settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble() *
                 maxHeartRate) /
                100;
            hrCurrentZoneRangeMax =
                ((settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble() *
                  maxHeartRate) /
                 100) -
                1;
            heart->setValueFontColor(QStringLiteral("yellow"));
        } else if (percHeartRate <
                   settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4).toDouble()) {
            currentHRZone = 4;
            currentHRZone +=
                ((percHeartRate -
                  settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble()) /
                 (settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4).toDouble() -
                  settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble()));
            if (currentHRZone >= 5) { // double precision could cause unwanted approximation
                currentHRZone = 4.9999;
            }
            hrCurrentZoneRangeMin =
                (settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble() *
                 maxHeartRate) /
                100;
            hrCurrentZoneRangeMax =
                ((settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4).toDouble() *
                  maxHeartRate) /
                 100) -
                1;
            heart->setValueFontColor(QStringLiteral("orange"));
        } else {
            currentHRZone = 5;
            heart->setValueFontColor(QStringLiteral("red"));
            hrCurrentZoneRangeMin =
                (settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4).toDouble() *
                 maxHeartRate) /
                100;
        }
        pidHR->setValue(QString::number(treadmill_pid_heart_zone));
        // whole beats: the zone limits are a percentage of the max heart rate, often x.5
        pidHR->setSecondLine(tr("%1 bpm").arg(QString::number(qRound(hrCurrentZoneRangeMin)) + QLatin1Char('-') +
                                              QString::number(qRound(hrCurrentZoneRangeMax))));
        switch (treadmill_pid_heart_zone) {
        case 5:
            pidHR->setValueFontColor(QStringLiteral("red"));
            break;
        case 4:
            pidHR->setValueFontColor(QStringLiteral("orange"));
            break;
        case 3:
            pidHR->setValueFontColor(QStringLiteral("yellow"));
            break;
        case 2:
            pidHR->setValueFontColor(QStringLiteral("green"));
            break;
        case 1:
            pidHR->setValueFontColor(QStringLiteral("lightsteelblue"));
            break;
        default:
        case 0:
            pidHR->setValueFontColor(QStringLiteral("white"));
            break;
        }
        bluetoothManager->device()->setHeartZone(currentHRZone);
        Z = QStringLiteral("Z") + QString::number(currentHRZoneDisplay, 'f', 1);

        // Heart rate second line - show as percentage if enabled
        if (settings.value(QZSettings::tile_heart_show_as_percent, QZSettings::default_tile_heart_show_as_percent).toBool()) {
            double maxHR = heartRateMax();
            double avgHRPercent = ((bluetoothManager->device())->currentHeart().average() / maxHR) * 100.0;
            double maxHRPercent = ((bluetoothManager->device())->currentHeart().max() / maxHR) * 100.0;
            heart->setAverages(QString::number(avgHRPercent, 'f', 0) + "%", QString::number(maxHRPercent, 'f', 0) + "%",
                               Z);
        } else {
            heart->setAverages(QString::number((bluetoothManager->device())->currentHeart().average(), 'f', 0),
                               QString::number((bluetoothManager->device())->currentHeart().max(), 'f', 0), Z);
        }

        /*
                if(trainProgram)
                {
                    trainProgramElapsedTime->setText(trainProgram->totalElapsedTime().toString("hh:mm:ss"));
                    trainProgramCurrentRowElapsedTime->setText(trainProgram->currentRowElapsedTime().toString("hh:mm:ss"));
                    trainProgramDuration->setText(trainProgram->duration().toString("hh:mm:ss"));

                    double distance = trainProgram->totalDistance();
                    if(distance > 0)
                    {
                        trainProgramTotalDistance->setText(QString::number(distance));
                    }
                    else
                        trainProgramTotalDistance->setText("N/A");
                }
        */

        updateTileCharts();

#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
        if (iosFloatingMetrics::running())
            updateFloatingMetrics();
#endif
        qDebug() << "homeform::update tiles updated!";

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_cadence, QZSettings::default_ant_cadence).toBool() &&
            KeepAwakeHelper::antObject(false)) {
            double v = bluetoothManager->device()->currentSpeed().value();
            v *= settings.value(QZSettings::ant_speed_gain, QZSettings::default_ant_speed_gain).toDouble();
            v += settings.value(QZSettings::ant_speed_offset, QZSettings::default_ant_speed_offset).toDouble();
            KeepAwakeHelper::antObject(false)->callMethod<void>("setCadenceSpeedPower", "(FII)V", (float)v, (int)watts,
                                                                (int)cadence);

            long distanceMeters = (long)(bluetoothManager->device()->odometer() * 1000.0);
            
            // Get heart rate
            int heartRate = (int)bluetoothManager->device()->currentHeart().value();
            
            // Calculate elapsed time in seconds
            double elapsedTimeSeconds = (double)(bluetoothManager->device()->elapsedTime().second() +
                (bluetoothManager->device()->elapsedTime().minute() * 60) +
                (bluetoothManager->device()->elapsedTime().hour() * 3600));
            
            // Get resistance and inclination values
            int resistance = 0;
            double inclination = 0.0;
            int antEquipmentType = 0x19; // ANT+ FE Trainer/Stationary Bike
            int strokeCount = 0;
            
            if (bluetoothManager->device()->deviceType() == BIKE) {
                resistance = (int)((bike*)bluetoothManager->device())->currentResistance().value();
                inclination = ((bike*)bluetoothManager->device())->currentInclination().value();
            } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                resistance = (int)((elliptical*)bluetoothManager->device())->currentResistance().value();
                inclination = ((elliptical*)bluetoothManager->device())->currentInclination().value();
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                antEquipmentType = 0x16; // ANT+ FE Rower
                resistance = (int)((rower*)bluetoothManager->device())->currentResistance().value();
                strokeCount = (int)((rower*)bluetoothManager->device())->currentStrokesCount().value();
            }
            
            // Call the extended metrics update via JNI
            KeepAwakeHelper::antObject(false)->callMethod<void>("updateBikeTransmitterExtendedMetrics", 
                "(JIDIDII)V",
                distanceMeters, 
                heartRate, 
                elapsedTimeSeconds, 
                resistance, 
                inclination,
                antEquipmentType,
                strokeCount);
        }
#endif

        if (settings.value(QZSettings::trainprogram_random, QZSettings::default_trainprogram_random).toBool()) {
            if (!paused && !stopped) {

                static QRandomGenerator r;
                r.seed(QDateTime::currentDateTime().toMSecsSinceEpoch());
                static uint32_t last_seconds = 0;
                uint32_t seconds = bluetoothManager->device()->elapsedTime().second() +
                                   (bluetoothManager->device()->elapsedTime().minute() * 60) +
                                   (bluetoothManager->device()->elapsedTime().hour() * 3600);
                if ((seconds / 60) <
                    settings.value(QZSettings::trainprogram_total, QZSettings::default_trainprogram_total).toUInt()) {
                    qDebug() << QStringLiteral("trainprogram random seconds ") + QString::number(seconds) +
                                    QStringLiteral(" last_change ") + last_seconds + QStringLiteral(" period ") +
                                    settings
                                        .value(QZSettings::trainprogram_period_seconds,
                                               QZSettings::default_trainprogram_period_seconds)
                                        .toUInt();
                    if (last_seconds == 0 ||
                        ((seconds - last_seconds) >= settings
                                                         .value(QZSettings::trainprogram_period_seconds,
                                                                QZSettings::default_trainprogram_period_seconds)
                                                         .toUInt())) {
                        bool done = false;

                        if (bluetoothManager->device()->deviceType() == TREADMILL &&
                            ((treadmill *)bluetoothManager->device())->currentSpeed().value() > 0.0f) {
                            double speed = settings
                                               .value(QZSettings::trainprogram_speed_min,
                                                      QZSettings::default_trainprogram_speed_min)
                                               .toDouble();
                            double incline = settings
                                                 .value(QZSettings::trainprogram_incline_min,
                                                        QZSettings::default_trainprogram_incline_min)
                                                 .toDouble();
                            if (!speed) {
                                speed = 1.0;
                            }
                            if (settings.value(QZSettings::trainprogram_speed_min,
                                               QZSettings::default_trainprogram_speed_min)
                                        .toDouble() != 0 &&
                                settings.value(QZSettings::trainprogram_speed_min,
                                               QZSettings::default_trainprogram_speed_min)
                                        .toDouble() < settings
                                                          .value(QZSettings::trainprogram_speed_max,
                                                                 QZSettings::default_trainprogram_speed_max)
                                                          .toDouble()) {
                                speed =
                                    (double)r.bounded((uint32_t)(settings
                                                                     .value(QZSettings::trainprogram_speed_min,
                                                                            QZSettings::default_trainprogram_speed_min)
                                                                     .toDouble() *
                                                                 10.0),
                                                      (uint32_t)(settings
                                                                     .value(QZSettings::trainprogram_speed_max,
                                                                            QZSettings::default_trainprogram_speed_max)
                                                                     .toDouble() *
                                                                 10.0)) /
                                    10.0;
                            }
                            if (settings
                                    .value(QZSettings::trainprogram_incline_min,
                                           QZSettings::default_trainprogram_incline_min)
                                    .toDouble() < settings
                                                      .value(QZSettings::trainprogram_incline_max,
                                                             QZSettings::default_trainprogram_incline_max)
                                                      .toDouble()) {
                                incline = (double)r.bounded(
                                              (uint32_t)(settings
                                                             .value(QZSettings::trainprogram_incline_min,
                                                                    QZSettings::default_trainprogram_incline_min)
                                                             .toDouble() *
                                                         10.0),
                                              (uint32_t)(settings
                                                             .value(QZSettings::trainprogram_incline_max,
                                                                    QZSettings::default_trainprogram_incline_max)
                                                             .toDouble() *
                                                         10.0)) /
                                          10.0;
                            }
                            ((treadmill *)bluetoothManager->device())->changeSpeedAndInclination(speed, incline);
                            done = true;
                        } else if (bluetoothManager->device()->deviceType() == BIKE) {
                            double resistance = settings
                                                    .value(QZSettings::trainprogram_resistance_min,
                                                           QZSettings::default_trainprogram_resistance_min)
                                                    .toUInt();
                            if (settings
                                    .value(QZSettings::trainprogram_resistance_min,
                                           QZSettings::default_trainprogram_resistance_min)
                                    .toUInt() < settings
                                                    .value(QZSettings::trainprogram_resistance_max,
                                                           QZSettings::default_trainprogram_resistance_max)
                                                    .toUInt()) {
                                resistance =
                                    (double)r.bounded(settings
                                                          .value(QZSettings::trainprogram_resistance_min,
                                                                 QZSettings::default_trainprogram_resistance_min)
                                                          .toUInt(),
                                                      settings
                                                          .value(QZSettings::trainprogram_resistance_max,
                                                                 QZSettings::default_trainprogram_resistance_max)
                                                          .toUInt());
                            }
                            ((bike *)bluetoothManager->device())->changeResistance(resistance);

                            done = true;
                        } else if (bluetoothManager->device()->deviceType() == ROWING) {
                            double resistance = settings
                                                    .value(QZSettings::trainprogram_resistance_min,
                                                           QZSettings::default_trainprogram_resistance_min)
                                                    .toUInt();
                            if (settings
                                    .value(QZSettings::trainprogram_resistance_min,
                                           QZSettings::default_trainprogram_resistance_min)
                                    .toUInt() < settings
                                                    .value(QZSettings::trainprogram_resistance_max,
                                                           QZSettings::default_trainprogram_resistance_max)
                                                    .toUInt()) {
                                resistance =
                                    (double)r.bounded(settings
                                                          .value(QZSettings::trainprogram_resistance_min,
                                                                 QZSettings::default_trainprogram_resistance_min)
                                                          .toUInt(),
                                                      settings
                                                          .value(QZSettings::trainprogram_resistance_max,
                                                                 QZSettings::default_trainprogram_resistance_max)
                                                          .toUInt());
                            }
                            ((rower *)bluetoothManager->device())->changeResistance(resistance);

                            done = true;
                        }

                        if (done) {
                            if (last_seconds == 0) {

                                r.seed(QDateTime::currentDateTime().currentMSecsSinceEpoch());
                                last_seconds = 1; // in order to avoid to re-enter here again if the user doesn't ride
                            } else {

                                last_seconds = seconds;
                            }
                        }
                    }
                } else if (bluetoothManager->device()->currentSpeed().value() > 0) {
                    if (bluetoothManager->device()->deviceType() == TREADMILL) {

                        ((treadmill *)bluetoothManager->device())->changeSpeedAndInclination(0, 0);
                    } else if (bluetoothManager->device()->deviceType() == BIKE) {

                        ((bike *)bluetoothManager->device())->changeResistance(1);
                    } else if (bluetoothManager->device()->deviceType() == ROWING) {

                        ((rower *)bluetoothManager->device())->changeResistance(1);
                    }
                }
            }
        } else if (!settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                        .toString()
                        .contains(QStringLiteral("Disabled")) ||
                   (trainProgram && trainProgram->currentRow().zoneHR >= 0)) {
            static uint32_t last_seconds_pid_heart_zone = 0;
            static uint32_t pid_heart_zone_small_inc_counter = 0;
            uint32_t seconds = bluetoothManager->device()->elapsedTime().second() +
                               (bluetoothManager->device()->elapsedTime().minute() * 60) +
                               (bluetoothManager->device()->elapsedTime().hour() * 3600);
            uint8_t delta = 10;
            bool trainprogram_pid_pushy = settings.value(QZSettings::trainprogram_pid_pushy, QZSettings::default_trainprogram_pid_pushy).toBool();
            double trainprogram_pid_hr_pushy_zone_limit = settings.value(QZSettings::trainprogram_pid_hr_pushy_zone_limit, QZSettings::default_trainprogram_pid_hr_pushy_zone_limit).toDouble();
            double trainprogram_pid_hr_recovery_zone_limit = settings.value(QZSettings::trainprogram_pid_hr_recovery_zone_limit, QZSettings::default_trainprogram_pid_hr_recovery_zone_limit).toDouble();
            bool fromTrainProgram = trainProgram && trainProgram->currentRow().zoneHR >= 0;
            double maxSpeed = 30;
            double minSpeed = 0;
            int8_t maxResistance = 100;
            static double lastInclination = 0;
            static double lastWattage = 0;

            if (fromTrainProgram) {
                delta = trainProgram->currentRow().loopTimeHR;
            }

            if (bluetoothManager->device()->deviceType() == TREADMILL &&
                !settings.value(QZSettings::trainprogram_pid_ignore_inclination, QZSettings::default_trainprogram_pid_ignore_inclination).toBool() &&
                bluetoothManager->device()->currentInclination().value() != lastInclination && lastWattage != 0) {
                last_seconds_pid_heart_zone = seconds;

                double weightKg = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
                double newspeed = 0;
                double bestSpeed = 0.1;
                double bestDifference = fabs(((treadmill *)bluetoothManager->device())->wattsCalc(weightKg, bestSpeed, bluetoothManager->device()->currentInclination().value()) - lastWattage);
                for (int speed = 1; speed <= 300; speed++) {
                    double s = ((double)speed) / 10.0;
                    double thisDifference = fabs(((treadmill *)bluetoothManager->device())->wattsCalc(weightKg, s, bluetoothManager->device()->currentInclination().value()) - lastWattage);
                    if (thisDifference < bestDifference) {
                        bestDifference = thisDifference;
                        bestSpeed = s;
                    }
                }
                // Now bestSpeed is the speed closest to the desired wattage
                newspeed = bestSpeed;
                qDebug() << QStringLiteral("changing speed to") << newspeed << "due to inclination changed";
                ((treadmill *)bluetoothManager->device())->changeSpeedAndInclination(newspeed, ((treadmill *)bluetoothManager->device())->currentInclination().value());
            }

            lastInclination = bluetoothManager->device()->currentInclination().value();
            lastWattage = bluetoothManager->device()->wattsMetric().value();

            if (last_seconds_pid_heart_zone == 0 || ((seconds - last_seconds_pid_heart_zone) >= delta)) {

                last_seconds_pid_heart_zone = seconds;

                uint8_t zone =
                    settings.value(QZSettings::treadmill_pid_heart_zone, QZSettings::default_treadmill_pid_heart_zone)
                        .toString()
                        .toUInt();
                if (fromTrainProgram) {
                    zone = trainProgram->currentRow().zoneHR;
                    if (zone > 0) {
                        settings.setValue(QZSettings::treadmill_pid_heart_zone, QString::number(zone));                        
                    } else {
                        settings.setValue(QZSettings::treadmill_pid_heart_zone, QStringLiteral("Disabled"));
                    }
                    if (trainProgram->currentRow().maxSpeed > 0) {
                        maxSpeed = trainProgram->currentRow().maxSpeed;
                    }
                    if (trainProgram->currentRow().minSpeed > 0) {
                        minSpeed = trainProgram->currentRow().minSpeed;
                    }
                    if (trainProgram->currentRow().maxResistance > 0) {
                        maxResistance = trainProgram->currentRow().maxResistance;
                    }
                }

                if (!stopped && !paused && bluetoothManager->device()->currentHeart().value() && zone > 0 &&
                    bluetoothManager->device()->currentSpeed().value() > 0.0f) {
                    // Skip HR PID adjustments for a period after training program changes speed
                    // This prevents race conditions where HR PID overwrites training program speed changes
                    qint64 msSinceSpeedChange = lastTrainingProgramSpeedChange.msecsTo(QDateTime::currentDateTime());
                    bool recentSpeedChange = (msSinceSpeedChange < (delta * 1000));
                    
                    if (!recentSpeedChange) {
                    if (bluetoothManager->device()->deviceType() == TREADMILL) {

                        const double currentSpeed = ((treadmill *)bluetoothManager->device())->currentSpeed().value();
                        const treadmill_pid_hr_mode globalPidMode = trainprogram::pidHrModeFromString(
                            settings.value(QZSettings::treadmill_pid_heart_control,
                                           QZSettings::default_treadmill_pid_heart_control)
                                .toString());
                        const treadmill_pid_hr_mode pidMode =
                            trainProgram ? trainprogram::effectivePidHrMode(trainProgram->currentRow(), globalPidMode)
                                         : globalPidMode;
                        const bool useInclinationPid =
                            pidMode == treadmill_pid_hr_mode::Inclination &&
                            ((treadmill *)bluetoothManager->device())->canHandleInclineChange();
                        if (zone < ((uint8_t)currentHRZone) && (useInclinationPid || currentSpeed > minSpeed)) {
                            if (adjustTreadmillPidHeartRate(false, minSpeed, maxSpeed, QStringLiteral("zone below target"))) {
                                pid_heart_zone_small_inc_counter = 0;
                            }
                        } else if (zone > ((uint8_t)currentHRZone) && (useInclinationPid || currentSpeed < maxSpeed)) {
                            if (adjustTreadmillPidHeartRate(true, minSpeed, maxSpeed, QStringLiteral("zone above target"))) {
                                pid_heart_zone_small_inc_counter = 0;
                            }
                        } else if (trainprogram_pid_pushy) {
                            double pushyZoneLimit = (double)zone + trainprogram_pid_hr_pushy_zone_limit;
                            // Slowdown threshold is symmetric: midpoint between pushyZoneLimit and zone top
                            // e.g. pushy=0.8: slowdown at zone+0.9, neutral band [0.8, 0.9]
                            double pushySlowdownThreshold = (double)zone + (1.0 + trainprogram_pid_hr_pushy_zone_limit) / 2.0;
                            double pushyHRZone = currentHRZone;
                            if (zone == 1) {
                                double zone1Limit =
                                    settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1)
                                        .toDouble();
                                double zone1LowerLimit = qBound(0.0, trainprogram_pid_hr_recovery_zone_limit, zone1Limit - 1.0);
                                double effectiveZone1Width = zone1Limit - zone1LowerLimit;
                                if (effectiveZone1Width > 0.0) {
                                    double maxHeartRate = heartRateMax();
                                    double currentHRPercent =
                                        (bluetoothManager->device()->currentHeart().value() * 100.0) / maxHeartRate;
                                    pushyHRZone =
                                        1.0 + ((currentHRPercent - zone1LowerLimit) / effectiveZone1Width);
                                    pushyHRZone = qBound(1.0, pushyHRZone, 1.9999);
                                }
                            }
                            double distanceToNextZone = ((double)zone + 1.0) - pushyHRZone;
                            if (pushyHRZone > pushySlowdownThreshold && (useInclinationPid || currentSpeed > minSpeed)) {
                                if (adjustTreadmillPidHeartRate(false, minSpeed, maxSpeed, QStringLiteral("pushy slowdown"))) {
                                    pid_heart_zone_small_inc_counter = 0;
                                }
                            } else if (pushyHRZone < pushyZoneLimit && distanceToNextZone > 0.0 &&
                                       (useInclinationPid || currentSpeed < maxSpeed)) {
                                pid_heart_zone_small_inc_counter++;
                                if (pid_heart_zone_small_inc_counter > (10 * distanceToNextZone)) {
                                    if (adjustTreadmillPidHeartRate(true, minSpeed, maxSpeed, QStringLiteral("pushy increase"))) {
                                        pid_heart_zone_small_inc_counter = 0;
                                    }
                                }
                            } else {
                                pid_heart_zone_small_inc_counter++;
                            }
                        }
                    } else if (bluetoothManager->device()->deviceType() == BIKE) {
                        bool ergMode = ((bike*)bluetoothManager->device())->ergModeSupportedAvailableByHardware();
                        bool inclinationAvailable = ((bike*)bluetoothManager->device())->inclinationAvailableBySoftware();

                        if(ergMode) {
                            // Use power control for bikes with erg mode support
                            double step = settings.value(QZSettings::pid_heart_zone_erg_mode_watt_step, QZSettings::default_pid_heart_zone_erg_mode_watt_step).toInt();
                            double current_target_watt = ((bike *)bluetoothManager->device())->lastRequestedPower().value();
                            if (zone < ((uint8_t)currentHRZone)) {
                                ((bike *)bluetoothManager->device())->changePower(current_target_watt - step);
                                pid_heart_zone_small_inc_counter = 0;
                            } else if (zone > ((uint8_t)currentHRZone)) {
                                ((bike *)bluetoothManager->device())->changePower(current_target_watt + step);
                                pid_heart_zone_small_inc_counter = 0;
                            } else if(trainprogram_pid_pushy) {
                                pid_heart_zone_small_inc_counter++;
                                if (pid_heart_zone_small_inc_counter > (5 * fabs(((float)zone) - currentHRZone))) {
                                    ((bike *)bluetoothManager->device())->changePower(current_target_watt + step);
                                    pid_heart_zone_small_inc_counter = 0;
                                }
                            }
                        } else if(inclinationAvailable) {
                            // Use inclination control for bikes without erg mode but with inclination support (e.g., ftmsbike)
                            double step = 0.5;
                            double currentInclination = ((bike *)bluetoothManager->device())->currentInclination().value();
                            if (zone < ((uint8_t)currentHRZone)) {
                                ((bike *)bluetoothManager->device())->changeInclination(currentInclination - step, currentInclination - step);
                                pid_heart_zone_small_inc_counter = 0;
                            } else if (zone > ((uint8_t)currentHRZone)) {
                                ((bike *)bluetoothManager->device())->changeInclination(currentInclination + step, currentInclination + step);
                                pid_heart_zone_small_inc_counter = 0;
                            } else if(trainprogram_pid_pushy) {
                                pid_heart_zone_small_inc_counter++;
                                if (pid_heart_zone_small_inc_counter > (5 * fabs(((float)zone) - currentHRZone))) {
                                    ((bike *)bluetoothManager->device())->changeInclination(currentInclination + step, currentInclination + step);
                                    pid_heart_zone_small_inc_counter = 0;
                                }
                            }
                        } else {
                            // Fallback to resistance control for bikes without erg mode or inclination
                            double step = 1;
                            bool ergMode = ((bike*)bluetoothManager->device())->ergModeSupportedAvailableBySoftware();
                            if(ergMode) {
                                step = settings.value(QZSettings::pid_heart_zone_erg_mode_watt_step, QZSettings::default_pid_heart_zone_erg_mode_watt_step).toInt();
                            }
                            resistance_t currentResistance =
                                ((bike *)bluetoothManager->device())->currentResistance().value();
                            double current_target_watt = ((bike *)bluetoothManager->device())->lastRequestedPower().value();
                            if (zone < ((uint8_t)currentHRZone)) {
                                if(ergMode)
                                    ((bike *)bluetoothManager->device())->changePower(current_target_watt - step);
                                else
                                    ((bike *)bluetoothManager->device())->changeResistance(currentResistance - step);
                                pid_heart_zone_small_inc_counter = 0;
                            } else if (zone > ((uint8_t)currentHRZone) && ((maxResistance >= currentResistance + step && !ergMode) || ergMode)) {
                                if(ergMode)
                                    ((bike *)bluetoothManager->device())->changePower(current_target_watt + step);
                                else
                                    ((bike *)bluetoothManager->device())->changeResistance(currentResistance + step);
                                pid_heart_zone_small_inc_counter = 0;
                            } else if(trainprogram_pid_pushy) {
                                pid_heart_zone_small_inc_counter++;
                                if (pid_heart_zone_small_inc_counter > (5 * fabs(((float)zone) - currentHRZone))) {
                                    if(ergMode)
                                        ((bike *)bluetoothManager->device())->changePower(current_target_watt + step);
                                    else
                                        ((bike *)bluetoothManager->device())->changeResistance(currentResistance + step);
                                    pid_heart_zone_small_inc_counter = 0;
                                }
                            }
                        }
                    } else if (bluetoothManager->device()->deviceType() == ROWING) {

                        const int step = 1;
                        resistance_t currentResistance =
                            ((rower *)bluetoothManager->device())->currentResistance().value();
                        if (zone < ((uint8_t)currentHRZone)) {

                            ((rower *)bluetoothManager->device())->changeResistance(currentResistance - step);
                        } else if (zone > ((uint8_t)currentHRZone)) {

                            ((rower *)bluetoothManager->device())->changeResistance(currentResistance + step);
                        }
                    }
                    }  // Close the if (!recentSpeedChange) block
                }
            }
        } else if ((settings.value(QZSettings::treadmill_pid_heart_min, QZSettings::default_treadmill_pid_heart_min)
                            .toInt() > 0 &&
                    settings.value(QZSettings::treadmill_pid_heart_max, QZSettings::default_treadmill_pid_heart_max)
                            .toInt() > 0) ||
                   (trainProgram && trainProgram->currentRow().HRmin > 0 && trainProgram->currentRow().HRmax > 0)) {
            static uint32_t last_seconds_pid_heart_zone = 0;
            static uint32_t pid_heart_zone_small_inc_counter = 0;
            bool trainprogram_pid_pushy = settings.value(QZSettings::trainprogram_pid_pushy, QZSettings::default_trainprogram_pid_pushy).toBool();
            uint32_t seconds = bluetoothManager->device()->elapsedTime().second() +
                               (bluetoothManager->device()->elapsedTime().minute() * 60) +
                               (bluetoothManager->device()->elapsedTime().hour() * 3600);
            uint8_t delta = 10;
            bool fromTrainProgram =
                trainProgram && trainProgram->currentRow().HRmin > 0 && trainProgram->currentRow().HRmax > 0;
            double maxSpeed = 30;
            double minSpeed = 0;
            int8_t maxResistance = 100;

            if (fromTrainProgram) {
                delta = trainProgram->currentRow().loopTimeHR;
            }

            if (last_seconds_pid_heart_zone == 0 || ((seconds - last_seconds_pid_heart_zone) >= delta)) {

                last_seconds_pid_heart_zone = seconds;

                int16_t hrmin =
                    settings.value(QZSettings::treadmill_pid_heart_min, QZSettings::default_treadmill_pid_heart_min)
                        .toInt();
                int16_t hrmax =
                    settings.value(QZSettings::treadmill_pid_heart_max, QZSettings::default_treadmill_pid_heart_max)
                        .toInt();
                if (fromTrainProgram) {
                    hrmin = trainProgram->currentRow().HRmin;
                    hrmax = trainProgram->currentRow().HRmax;
                    if (trainProgram->currentRow().maxSpeed > 0) {
                        maxSpeed = trainProgram->currentRow().maxSpeed;
                    }
                    if (trainProgram->currentRow().minSpeed > 0) {
                        minSpeed = trainProgram->currentRow().minSpeed;
                    }
                    if (trainProgram->currentRow().maxResistance > 0) {
                        maxResistance = trainProgram->currentRow().maxResistance;
                    }
                }

                if (hrmax == 0 || hrmax == -1)
                    hrmax = 220;

                if (!stopped && !paused && bluetoothManager->device()->currentHeart().value() &&
                    bluetoothManager->device()->currentSpeed().value() > 0.0f) {
                    qDebug() << QStringLiteral("PID HR Control - HR:") << bluetoothManager->device()->currentHeart().average20s()
                             << QStringLiteral("HRmin:") << hrmin << QStringLiteral("HRmax:") << hrmax
                             << QStringLiteral("fromTrainProgram:") << fromTrainProgram;

                    // Skip HR PID adjustments for a period after training program changes speed
                    // This prevents race conditions where HR PID overwrites training program speed changes
                    qint64 msSinceSpeedChange = lastTrainingProgramSpeedChange.msecsTo(QDateTime::currentDateTime());
                    bool recentSpeedChange = (msSinceSpeedChange < (delta * 1000));
                    
                    if (!recentSpeedChange) {
                    if (bluetoothManager->device()->deviceType() == TREADMILL) {

                        const double currentSpeed = ((treadmill *)bluetoothManager->device())->currentSpeed().value();
                        const treadmill_pid_hr_mode globalPidMode = trainprogram::pidHrModeFromString(
                            settings.value(QZSettings::treadmill_pid_heart_control,
                                           QZSettings::default_treadmill_pid_heart_control)
                                .toString());
                        const treadmill_pid_hr_mode pidMode =
                            trainProgram ? trainprogram::effectivePidHrMode(trainProgram->currentRow(), globalPidMode)
                                         : globalPidMode;
                        const bool useInclinationPid =
                            pidMode == treadmill_pid_hr_mode::Inclination &&
                            ((treadmill *)bluetoothManager->device())->canHandleInclineChange();
                        qDebug() << QStringLiteral("TREADMILL PID HR - currentSpeed:") << currentSpeed
                                 << QStringLiteral("minSpeed:") << minSpeed << QStringLiteral("maxSpeed:") << maxSpeed;

                        if (hrmax < bluetoothManager->device()->currentHeart().average20s() &&
                            (useInclinationPid || currentSpeed > minSpeed)) {
                            if (adjustTreadmillPidHeartRate(false, minSpeed, maxSpeed, QStringLiteral("HR above maximum"))) {
                                pid_heart_zone_small_inc_counter = 0;
                            }
                        } else if (hrmin > bluetoothManager->device()->currentHeart().average20s() &&
                                   (useInclinationPid || currentSpeed < maxSpeed)) {
                            if (adjustTreadmillPidHeartRate(true, minSpeed, maxSpeed, QStringLiteral("HR below minimum"))) {
                                pid_heart_zone_small_inc_counter = 0;
                            }
                        } else if ((useInclinationPid || currentSpeed < maxSpeed) &&
                                   hrmax >= bluetoothManager->device()->currentHeart().average20s() && trainprogram_pid_pushy) {
                            const double hrDistance = fabs(hrmax - bluetoothManager->device()->currentHeart().average20s());
                            const double threshold = hrDistance > 0.0 ? (30.0 / hrDistance) : 30.0;
                            qDebug() << QStringLiteral("TREADMILL PID HR - PUSHY mode, counter:") << pid_heart_zone_small_inc_counter
                                     << QStringLiteral("threshold:") << threshold;
                            pid_heart_zone_small_inc_counter++;
                            if (pid_heart_zone_small_inc_counter > threshold) {
                                if (adjustTreadmillPidHeartRate(true, minSpeed, maxSpeed, QStringLiteral("pushy increase"))) {
                                    pid_heart_zone_small_inc_counter = 0;
                                }
                            }
                        } else {
                            qDebug() << QStringLiteral("TREADMILL PID HR - No action taken (in zone or at limits)");
                        }
                    } else if (bluetoothManager->device()->deviceType() == BIKE) {

                        bool ergMode = ((bike*)bluetoothManager->device())->ergModeSupportedAvailableByHardware();
                        bool inclinationAvailable = ((bike*)bluetoothManager->device())->inclinationAvailableBySoftware();

                        if (ergMode) {
                            // Use power control for bikes with erg mode support
                            const int step = settings.value(QZSettings::pid_heart_zone_erg_mode_watt_step, QZSettings::default_pid_heart_zone_erg_mode_watt_step).toInt();
                            double current_target_watt = ((bike *)bluetoothManager->device())->lastRequestedPower().value();
                            qDebug() << QStringLiteral("BIKE PID HR - ergMode enabled, currentPower:") << current_target_watt;

                            if (hrmax < bluetoothManager->device()->currentHeart().average20s()) {
                                qDebug() << QStringLiteral("BIKE PID HR - HR > HRmax, DECREASING power from")
                                         << current_target_watt << QStringLiteral("to") << (current_target_watt - step);
                                ((bike *)bluetoothManager->device())->changePower(current_target_watt - step);
                            } else if (hrmin > bluetoothManager->device()->currentHeart().average20s()) {
                                qDebug() << QStringLiteral("BIKE PID HR - HR < HRmin, INCREASING power from")
                                         << current_target_watt << QStringLiteral("to") << (current_target_watt + step);
                                ((bike *)bluetoothManager->device())->changePower(current_target_watt + step);
                            } else {
                                qDebug() << QStringLiteral("BIKE PID HR - No action taken (in zone or at limits)");
                            }
                        } else if (inclinationAvailable) {
                            // Use inclination control for bikes without erg mode but with inclination support (e.g., ftmsbike)
                            const double step = 0.5;
                            double currentInclination = ((bike *)bluetoothManager->device())->currentInclination().value();
                            qDebug() << QStringLiteral("BIKE PID HR - Using inclination control, currentInclination:") << currentInclination;

                            if (hrmax < bluetoothManager->device()->currentHeart().average20s()) {
                                qDebug() << QStringLiteral("BIKE PID HR - HR > HRmax, DECREASING inclination from")
                                         << currentInclination << QStringLiteral("to") << (currentInclination - step);
                                ((bike *)bluetoothManager->device())->changeInclination(currentInclination - step, currentInclination - step);
                            } else if (hrmin > bluetoothManager->device()->currentHeart().average20s()) {
                                qDebug() << QStringLiteral("BIKE PID HR - HR < HRmin, INCREASING inclination from")
                                         << currentInclination << QStringLiteral("to") << (currentInclination + step);
                                ((bike *)bluetoothManager->device())->changeInclination(currentInclination + step, currentInclination + step);
                            } else {
                                qDebug() << QStringLiteral("BIKE PID HR - No action taken (in zone or at limits)");
                            }
                        } else {
                            const int step = 1;
                            resistance_t currentResistance =
                                ((bike *)bluetoothManager->device())->currentResistance().value();
                            qDebug() << QStringLiteral("BIKE PID HR - currentResistance:") << currentResistance
                                     << QStringLiteral("maxResistance:") << maxResistance;

                            if (hrmax < bluetoothManager->device()->currentHeart().average20s()) {
                                qDebug() << QStringLiteral("BIKE PID HR - HR > HRmax, DECREASING resistance from")
                                         << currentResistance << QStringLiteral("to") << (currentResistance - step);
                                ((bike *)bluetoothManager->device())->changeResistance(currentResistance - step);
                            } else if (hrmin > bluetoothManager->device()->currentHeart().average20s() &&
                                       currentResistance < maxResistance) {
                                resistance_t newResistance = std::min(static_cast<resistance_t>(currentResistance + step), static_cast<resistance_t>(maxResistance));
                                qDebug() << QStringLiteral("BIKE PID HR - HR < HRmin, INCREASING resistance from")
                                         << currentResistance << QStringLiteral("to") << newResistance;
                                ((bike *)bluetoothManager->device())->changeResistance(newResistance);
                            } else {
                                qDebug() << QStringLiteral("BIKE PID HR - No action taken (in zone or at limits)");
                            }
                        }
                    } else if (bluetoothManager->device()->deviceType() == ROWING) {

                        const int step = 1;
                        resistance_t currentResistance =
                            ((rower *)bluetoothManager->device())->currentResistance().value();
                        qDebug() << QStringLiteral("ROWING PID HR - currentResistance:") << currentResistance;

                        if (hrmax < bluetoothManager->device()->currentHeart().average20s()) {
                            qDebug() << QStringLiteral("ROWING PID HR - HR > HRmax, DECREASING resistance from")
                                     << currentResistance << QStringLiteral("to") << (currentResistance - step);
                            ((rower *)bluetoothManager->device())->changeResistance(currentResistance - step);
                        } else if (hrmin > bluetoothManager->device()->currentHeart().average20s()) {
                            qDebug() << QStringLiteral("ROWING PID HR - HR < HRmin, INCREASING resistance from")
                                     << currentResistance << QStringLiteral("to") << (currentResistance + step);
                            ((rower *)bluetoothManager->device())->changeResistance(currentResistance + step);
                         } else {
                             qDebug() << QStringLiteral("ROWING PID HR - No action taken (in zone or at limits)");
                         }
                     }
                    }  // Close the if (!recentSpeedChange) block
                }
            }
        }

        if (settings.value(QZSettings::fitmetria_fanfit_enable, QZSettings::default_fitmetria_fanfit_enable).toBool()) {
            if (!settings.value(QZSettings::fitmetria_fanfit_mode, QZSettings::default_fitmetria_fanfit_mode)
                     .toString()
                     .compare(QStringLiteral("Manual"))) {
                // do nothing here, the user change the fan value with the tile
            } else if (paused || stopped) {
                qDebug() << QStringLiteral("fitmetria_fanfit paused or stopped mode");
                bluetoothManager->device()->changeFanSpeed(0);
            }
            // Heart Mode
            else if (!settings.value(QZSettings::fitmetria_fanfit_mode, QZSettings::default_fitmetria_fanfit_mode)
                          .toString()
                          .compare(QStringLiteral("Heart"))) {
                qDebug() << QStringLiteral("fitmetria_fanfit heart mode")
                         << bluetoothManager->device()->currentHeart().value();
                const uint8_t min = 80;
                uint8_t v = 0;
                if (bluetoothManager->device()->currentHeart().value() > min && maxHeartRate > min)
                    v = ((bluetoothManager->device()->currentHeart().value() - min) * 100.0) /
                        (double)(maxHeartRate - min);
                bluetoothManager->device()->changeFanSpeed(v + fanOverride);
            }
            // Power Mode
            else if (!settings.value(QZSettings::fitmetria_fanfit_mode, QZSettings::default_fitmetria_fanfit_mode)
                          .toString()
                          .compare(QStringLiteral("Power"))) {
                qDebug() << QStringLiteral("fitmetria_fanfit power mode") << watts;
                const double percOverFtp = 1.20;
                const double min = 50;
                uint8_t v = 0;
                double a = (double)(((ftpSetting * percOverFtp) - min));
                if (watts >= min && a > 0)
                    v = ((watts - min) * 100.0) / a;
                bluetoothManager->device()->changeFanSpeed(v + fanOverride);
            }
            // Wind mode
            else if (!settings.value(QZSettings::fitmetria_fanfit_mode, QZSettings::default_fitmetria_fanfit_mode)
                          .toString()
                          .compare(QStringLiteral("Wind"))) {
                // Todo
                qDebug() << QStringLiteral("fitmetria_fanfit wind mode");
                // bluetoothManager->device()->changeFanSpeed((ftpZone - 1) * 1.5);
            }
        }

        if (!stopped && !paused) {
            if(settings.value(QZSettings::autolap_distance, QZSettings::default_autolap_distance).toDouble() != 0) {
                if (bluetoothManager->device()->currentDistance().lapValue() >=
                    settings.value(QZSettings::autolap_distance, QZSettings::default_autolap_distance).toDouble()) {
                        qDebug() << QStringLiteral("Autolap based on distance");
                        Lap();
                        setToastRequested(QObject::tr("AutoLap %1").arg(QString::number(settings.value(QZSettings::autolap_distance, QZSettings::default_autolap_distance).toDouble(), 'f', 1)));
                }
            }

            if (settings.value(QZSettings::tts_enabled, QZSettings::default_tts_enabled).toBool() || isVoiceOverRunning()) {
                static double tts_speed_played = 0;
                bool description =
                    settings.value(QZSettings::tts_description_enabled, QZSettings::default_tts_description_enabled)
                        .toBool();
                if (m_speech.state() == QTextToSpeech::Ready) {
                    if (++tts_summary_count >=
                        settings.value(QZSettings::tts_summary_sec, QZSettings::default_tts_summary_sec).toInt()) {
                        tts_summary_count = 0;

                        QString s;
                        if (settings.value(QZSettings::tts_act_speed, QZSettings::default_tts_act_speed).toBool())
                            s.append(
                                (description ? tr(", speed ") : ",") +
                                (!miles ? QString::number(bluetoothManager->device()->currentSpeed().value(), 'f', 1) +
                                              (description ? tr(" kilometers per hour") : "")
                                        : QString::number(bluetoothManager->device()->currentSpeed().value() *
                                                              unit_conversion,
                                                          'f', 1)) +
                                (description ? tr(" miles per hour") : ""));
                        if (settings.value(QZSettings::tts_avg_speed, QZSettings::default_tts_avg_speed).toBool())
                            s.append((description ? tr(", Average speed ") : ",") +
                                     (!miles ? QString::number(bluetoothManager->device()->currentSpeed().average(),
                                                               'f', 1) +
                                                   (description ? tr("kilometers per hour") : "")
                                             : QString::number(bluetoothManager->device()->currentSpeed().average() *
                                                                   unit_conversion,
                                                               'f', 1)) +
                                     (description ? tr(" miles per hour") : ""));
                        if (settings.value(QZSettings::tts_max_speed, QZSettings::default_tts_max_speed).toBool())
                            s.append((description ? tr(", Max speed ") : ",") +
                                     (!miles
                                          ? QString::number(bluetoothManager->device()->currentSpeed().max(), 'f', 1) +
                                                (description ? tr(" kilometers per hour") : "")
                                          : QString::number(bluetoothManager->device()->currentSpeed().max() *
                                                                unit_conversion,
                                                            'f', 1)) +
                                     (description ? tr(" miles per hour") : ""));
                        if (settings.value(QZSettings::tts_act_inclination, QZSettings::default_tts_act_inclination)
                                .toBool())
                            s.append((description ? tr(", inclination ") : ",") +
                                     QString::number(bluetoothManager->device()->currentInclination().value(), 'f', 1));
                        if (settings.value(QZSettings::tts_act_cadence, QZSettings::default_tts_act_cadence).toBool())
                            s.append((description ? tr(", cadence ") : ",") +
                                     QString::number(bluetoothManager->device()->currentCadence().value(), 'f', 0));
                        if (settings.value(QZSettings::tts_avg_cadence, QZSettings::default_tts_avg_cadence).toBool())
                            s.append((description ? tr(", Average cadence ") : ",") +
                                     QString::number(bluetoothManager->device()->currentCadence().average(), 'f', 0));
                        if (settings.value(QZSettings::tts_max_cadence, QZSettings::default_tts_max_cadence /* true */)
                                .toBool())
                            s.append((description ? tr(", Max cadence ") : ",") +
                                     QString::number(bluetoothManager->device()->currentCadence().max()));
                        if (settings.value(QZSettings::tts_act_elevation, QZSettings::default_tts_act_elevation)
                                .toBool())
                            s.append(
                                (description ? tr(", elevation ") : ",") +
                                (!miles ? QString::number(bluetoothManager->device()->elevationGain().value(), 'f', 1) +
                                              (description ? tr(" meters") : "")
                                        : QString::number(bluetoothManager->device()->elevationGain().value() *
                                                              meter_feet_conversion,
                                                          'f', 1)) +
                                (description ? tr(" feet") : ""));
                        if (settings.value(QZSettings::tts_act_calories, QZSettings::default_tts_act_calories).toBool())
                            s.append((description ? tr(", calories burned ") : ",") +
                                     QString::number(bluetoothManager->device()->calories().value(), 'f', 0));
                        if (settings.value(QZSettings::tts_act_odometer, QZSettings::default_tts_act_odometer).toBool())
                            s.append((description ? tr(", distance ") : ",") +
                                     (!miles ? QString::number(bluetoothManager->device()->odometer(), 'f', 1) +
                                                   (description ? tr("kilometers") : "")
                                             : QString::number(bluetoothManager->device()->odometer() * unit_conversion,
                                                               'f', 1)) +
                                     (description ? tr(" miles") : ""));
                        if (settings.value(QZSettings::tts_act_target_pace, QZSettings::default_tts_act_target_pace)
                                .toBool()) {
                            if (bluetoothManager->device()->deviceType() == ROWING)
                                s.append((description ? tr(", pace ") : ",") + ((rower *)bluetoothManager->device())
                                                                                   ->lastRequestedPace()
                                                                                   .toString(QStringLiteral("m:ss")));
                            else if (bluetoothManager->device()->deviceType() == TREADMILL)
                                s.append((description ? tr(", pace ") : ",") + ((treadmill *)bluetoothManager->device())
                                                                                   ->lastRequestedPace()
                                                                                   .toString(QStringLiteral("m:ss")));
                        }
                        if (settings.value(QZSettings::tts_act_pace, QZSettings::default_tts_act_pace).toBool())
                            s.append((description ? tr(", pace ") : ",") +
                                     bluetoothManager->device()->currentPace().toString(QStringLiteral("m:ss")));
                        if (settings.value(QZSettings::tts_avg_pace, QZSettings::default_tts_avg_pace).toBool())
                            s.append((description ? tr(", pace ") : ",") +
                                     bluetoothManager->device()->averagePace().toString(QStringLiteral("m:ss")));
                        if (settings.value(QZSettings::tts_max_pace, QZSettings::default_tts_max_pace).toBool())
                            s.append((description ? tr(", pace ") : ",") +
                                     bluetoothManager->device()->maxPace().toString(QStringLiteral("m:ss")));
                        if (settings.value(QZSettings::tts_act_resistance, QZSettings::default_tts_act_resistance)
                                .toBool())
                            s.append((description ? tr(", resistance ") : ",") +
                                     QString::number(bluetoothManager->device()->currentResistance().value(), 'f', 0));
                        if (settings.value(QZSettings::tts_avg_resistance, QZSettings::default_tts_avg_resistance)
                                .toBool())
                            s.append(
                                (description ? tr(", average resistance ") : ",") +
                                QString::number(bluetoothManager->device()->currentResistance().average(), 'f', 0));
                        if (settings.value(QZSettings::tts_max_resistance, QZSettings::default_tts_max_resistance)
                                .toBool())
                            s.append((description ? tr(", max resistance ") : ",") +
                                     QString::number(bluetoothManager->device()->currentResistance().max(), 'f', 0));
                        if (settings.value(QZSettings::tts_act_watt, QZSettings::default_tts_act_watt).toBool())
                            s.append((description ? tr(", watt ") : ",") +
                                     QString::number(bluetoothManager->device()->wattsMetric().value(), 'f', 0));
                        if (settings.value(QZSettings::tts_avg_watt, QZSettings::default_tts_avg_watt).toBool())
                            s.append((description ? tr(", average watt ") : ",") +
                                     QString::number(bluetoothManager->device()->wattsMetric().average(), 'f', 0));
                        if (settings.value(QZSettings::tts_max_watt, QZSettings::default_tts_max_watt).toBool())
                            s.append((description ? tr(", max watt ") : ",") +
                                     QString::number(bluetoothManager->device()->wattsMetric().max(), 'f', 0));
                        if (settings.value(QZSettings::tts_act_ftp, QZSettings::default_tts_act_ftp /* true */)
                                .toBool())
                            s.append((description ? QStringLiteral(", ftp ") : QStringLiteral(",")) + QString::number(ftpZone, 'f', 1));
                        if (settings.value(QZSettings::tts_act_heart, QZSettings::default_tts_act_heart).toBool())
                            s.append((description ? tr(", heart rate ") : ",") +
                                     QString::number(bluetoothManager->device()->currentHeart().value(), 'f', 0));
                        if (settings.value(QZSettings::tts_avg_heart, QZSettings::default_tts_avg_heart).toBool())
                            s.append((description ? tr(", average heart rate ") : ",") +
                                     QString::number(bluetoothManager->device()->currentHeart().average(), 'f', 0));
                        if (settings.value(QZSettings::tts_max_heart, QZSettings::default_tts_max_heart).toBool())
                            s.append((description ? tr(", max heart rate ") : ",") +
                                     QString::number(bluetoothManager->device()->currentHeart().max(), 'f', 0));
                        if (settings.value(QZSettings::tts_act_jouls, QZSettings::default_tts_act_jouls).toBool())
                            s.append((description ? tr(", joules ") : ",") +
                                     QString::number(bluetoothManager->device()->jouls().max(), 'f', 0));
                        if (settings.value(QZSettings::tts_act_elapsed, QZSettings::default_tts_act_elapsed).toBool())
                            s.append((description ? tr(", elapsed ") : ",") +
                                     QString::number(bluetoothManager->device()->elapsedTime().minute()) +
                                     (description ? tr(" minutes ") : "") +
                                     QString::number(bluetoothManager->device()->elapsedTime().second()) +
                                     (description ? tr(" seconds") : ""));
                        if (settings
                                .value(QZSettings::tts_act_peloton_resistance,
                                       QZSettings::default_tts_act_peloton_resistance)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", peloton resistance ") : ",") +
                                     QString::number(((bike *)bluetoothManager->device())->pelotonResistance().value(),
                                                     'f', 0));
                        if (settings
                                .value(QZSettings::tts_avg_peloton_resistance,
                                       QZSettings::default_tts_avg_peloton_resistance)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", average peloton resistance ") : ",") +
                                     QString::number(
                                         ((bike *)bluetoothManager->device())->pelotonResistance().average(), 'f', 0));
                        if (settings
                                .value(QZSettings::tts_max_peloton_resistance,
                                       QZSettings::default_tts_max_peloton_resistance)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", max peloton resistance ") : ",") +
                                     QString::number(((bike *)bluetoothManager->device())->pelotonResistance().max(),
                                                     'f', 0));
                        if (settings
                                .value(QZSettings::tts_act_target_peloton_resistance,
                                       QZSettings::default_tts_act_target_peloton_resistance)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", target peloton resistance ") : ",") +
                                     QString::number(
                                         ((bike *)bluetoothManager->device())->lastRequestedPelotonResistance().value(),
                                         'f', 0));
                        if (settings
                                .value(QZSettings::tts_act_target_cadence, QZSettings::default_tts_act_target_cadence)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", target cadence ") : ",") +
                                     QString::number(
                                         ((bike *)bluetoothManager->device())->lastRequestedCadence().value(), 'f', 0));
                        if (settings.value(QZSettings::tts_act_target_power, QZSettings::default_tts_act_target_power)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", target power ") : ",") +
                                     QString::number(((bike *)bluetoothManager->device())->lastRequestedPower().value(),
                                                     'f', 0));
                        if (settings.value(QZSettings::tts_act_target_zone, QZSettings::default_tts_act_target_zone)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == BIKE)
                            s.append((description ? tr(", target zone ") : ",") +
                                     QString::number(requestedZone, 'f', 1));
                        if (settings.value(QZSettings::tts_act_target_speed, QZSettings::default_tts_act_target_speed)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == TREADMILL)
                            s.append(
                                (description ? tr(", target speed ") : ",") +
                                (!miles ? QString::number(
                                              ((treadmill *)bluetoothManager->device())->lastRequestedSpeed().value(),
                                              'f', 1) +
                                              (description ? tr(" kilometers per hour") : "")
                                        : QString::number(
                                              ((treadmill *)bluetoothManager->device())->lastRequestedSpeed().value() *
                                                  unit_conversion,
                                              'f', 1)) +
                                (description ? tr(" miles per hour") : ""));
                        if (settings
                                .value(QZSettings::tts_act_target_incline, QZSettings::default_tts_act_target_incline)
                                .toBool() &&
                            bluetoothManager->device()->deviceType() == TREADMILL)
                            s.append((description ? tr(", target incline ") : ",") +
                                     QString::number(
                                         ((treadmill *)bluetoothManager->device())->lastRequestedInclination().value(),
                                         'f', 1));
                        if (settings.value(QZSettings::tts_act_watt_kg, QZSettings::default_tts_act_watt_kg).toBool())
                            s.append((description ? tr(", watt for kilograms ") : ",") +
                                     QString::number(bluetoothManager->device()->wattKg().value(), 'f', 1));
                        if (settings.value(QZSettings::tts_avg_watt_kg, QZSettings::default_tts_avg_watt_kg).toBool())
                            s.append((description ? tr(", average watt for kilograms") : ",") +
                                     QString::number(bluetoothManager->device()->wattKg().average(), 'f', 1));
                        if (settings.value(QZSettings::tts_max_watt_kg, QZSettings::default_tts_max_watt_kg).toBool())
                            s.append((description ? tr(", max watt for kilograms") : ",") +
                                     QString::number(bluetoothManager->device()->wattKg().max(), 'f', 1));

                        qDebug() << "tts" << s;
                        speak(s);
                    } else if (bluetoothManager->device()->deviceType() == TREADMILL &&
                               bluetoothManager->device()->currentSpeed().value() != tts_speed_played &&
                               settings.value(QZSettings::tts_act_speed, QZSettings::default_tts_act_speed).toBool()) {
                        tts_speed_played = bluetoothManager->device()->currentSpeed().value();
                        QString s;
                        //: Text-to-speech: spoken before the new speed value, e.g. "speed changed to" + "12.5" + " kilometers per hour". Must read naturally when the number follows.
                        s.append((description ? tr("speed changed to") : "") +
                                 (!miles ? QString::number(bluetoothManager->device()->currentSpeed().value(), 'f', 1) +
                                               (description ? tr(" kilometers per hour") : "")
                                         : QString::number(bluetoothManager->device()->currentSpeed().value() *
                                                               unit_conversion,
                                                           'f', 1)) +
                                 (description ? tr(" miles per hour") : ""));
                        qDebug() << "tts" << s;
                        speak(s);
                    }
                }
            }

            bool treadmill_direct_distance = settings.value(QZSettings::treadmill_direct_distance, QZSettings::default_treadmill_direct_distance).toBool();
            double distance1s = 0;

            // While the connection to the equipment is lost its metrics are the last ones received: record 0 instead
            const double recordedSpeed =
                bluetoothManager->device()->recordsSpeed() ? bluetoothManager->device()->currentSpeed().value() : 0;
            if (!bluetoothManager->device()->recordsSpeed())
                pace = 0;
            if (!bluetoothManager->device()->recordsPower())
                watts = 0;
            if (!bluetoothManager->device()->recordsCadence())
                cadence = 0;

            const auto *ftmsRower = qobject_cast<ftmsrower *>(bluetoothManager->device());
            if (treadmill_direct_distance || qobject_cast<fitshowrower *>(bluetoothManager->device()) ||
                (ftmsRower && ftmsRower->usesCalibratedDistance())) {
                distance1s = bluetoothManager->device()->odometer();
            } else {
                if(recordedSpeed > 0 && !isinf(recordedSpeed))
                    bluetoothManager->device()->addCurrentDistance1s(recordedSpeed / 3600.0);
                distance1s = bluetoothManager->device()->currentDistance1s().value();
            }

            qDebug() << "Current Distance 1s:" << distance1s << recordedSpeed << watts;

            // Calculate current elapsed time in seconds
            uint32_t currentElapsedSeconds = bluetoothManager->device()->elapsedTime().second() +
                (bluetoothManager->device()->elapsedTime().minute() * 60) +
                (bluetoothManager->device()->elapsedTime().hour() * 3600);

            if (Session.empty()) {
                currentUpdateJitter = 0;
            }

            // Check for timer jitter gaps and fill missing SessionLine records (same logic as trainprogram)
            if (!Session.empty() && qAbs(currentUpdateJitter) > 1000) {
                if (currentUpdateJitter > 1000) {
                    // We are late... fill the missing seconds with SessionLine records
                    int missedSeconds = currentUpdateJitter / 1000;
                    qDebug() << "Timer jitter detected: filling" << missedSeconds << "missing SessionLine records";
                    
                    // Create SessionLine records for each missed second using current device values
                    uint32_t lastRecordedTime = Session.last().elapsedTime;
                    for (int i = 1; i <= missedSeconds; i++) {
                        SessionLine gapFill(
                            recordedSpeed, inclination, distance1s,
                            watts, resistance, peloton_resistance, (uint8_t)bluetoothManager->device()->currentHeart().value(),
                            pace, cadence, bluetoothManager->device()->calories().value(),
                            bluetoothManager->device()->elevationGain().value(),
                            bluetoothManager->device()->negativeElevationGain().value(),
                            lastRecordedTime + i,  // Fill each missing second
                            lapTrigger, totalStrokes, avgStrokesRate, maxStrokesRate, avgStrokesLength,
                            bluetoothManager->device()->currentCordinate(), strideLength, groundContact, verticalOscillation, stepCount,
                            target_cadence->value().toDouble(), target_power->value().toDouble(), target_resistance->value().toDouble(),
                            recordedTargetIncline(target_incline->value()), targetSpeedKmh(bluetoothManager->device()),
                            bluetoothManager->device()->CoreBodyTemperature.value(), bluetoothManager->device()->SkinTemperature.value(), bluetoothManager->device()->HeatStrainIndex.value(),
                            0.0, QList<double>());
                        
                        gapFill.afterInterruption = m_nextLineAfterInterruption;
                        m_nextLineAfterInterruption = false;
                        Session.append(gapFill);
                        qDebug() << "Added gap-filling SessionLine for elapsed time:" << (lastRecordedTime + i);
                    }
                    
                    // Adjust jitter counter (same as trainprogram)
                    currentUpdateJitter -= (missedSeconds * 1000);
                } else if (currentUpdateJitter < -1000) {
                    // We are early (negative jitter)... remove excess SessionLine records
                    int excessSeconds = (-currentUpdateJitter) / 1000;
                    qDebug() << "Negative timer jitter detected: removing" << excessSeconds << "excess SessionLine records";
                    
                    // Remove excess SessionLine records from the end
                    for (int i = 0; i < excessSeconds && !Session.empty(); i++) {
                        if (Session.constLast().afterInterruption) {
                            m_nextLineAfterInterruption = true;
                        }
                        Session.removeLast();
                        qDebug() << "Removed excess SessionLine record";
                    }
                    
                    // Adjust jitter counter (same as trainprogram)
                    currentUpdateJitter += (excessSeconds * 1000);
                }
            }

            SessionLine s(
                recordedSpeed, inclination, distance1s,
                watts, resistance, peloton_resistance, (uint8_t)bluetoothManager->device()->currentHeart().value(),
                pace, cadence, bluetoothManager->device()->calories().value(),
                bluetoothManager->device()->elevationGain().value(),
                bluetoothManager->device()->negativeElevationGain().value(),
                currentElapsedSeconds,

                lapTrigger, totalStrokes, avgStrokesRate, maxStrokesRate, avgStrokesLength,
                bluetoothManager->device()->currentCordinate(), strideLength, groundContact, verticalOscillation, stepCount,
                target_cadence->value().toDouble(), target_power->value().toDouble(), target_resistance->value().toDouble(),
                recordedTargetIncline(target_incline->value()), targetSpeedKmh(bluetoothManager->device()),
                bluetoothManager->device()->CoreBodyTemperature.value(), bluetoothManager->device()->SkinTemperature.value(), bluetoothManager->device()->HeatStrainIndex.value(),
                bluetoothManager->device()->currentHRV().value(),
                bluetoothManager->device()->getRRIntervalsAndClear());

            if (!m_sessionHasData) {
                m_sessionBaseline = bluetoothManager->device()->workoutCounters();
                m_sessionHasData = WorkoutSnapshot::hasData(s);
            }
            s.afterInterruption = m_nextLineAfterInterruption;
            m_nextLineAfterInterruption = false;
            Session.append(s);
            emit workoutHistoryChanged();

            if (lapTrigger) {
                lapTrigger = false;
            }

#ifndef Q_OS_IOS
            if (iphone_socket && iphone_socket->state() == QAbstractSocket::ConnectedState) {
                QSettings mdns_settings;
                bool activeOnly = mdns_settings.value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool();
                
                QString toSend =
                    "SENDER=PAD#HR=" + QString::number(bluetoothManager->device()->currentHeart().value()) +
                    "#KCAL=" + QString::number(bluetoothManager->device()->calories().value()) +
                    (activeOnly ? "#TOTALKCAL=" + QString::number(bluetoothManager->device()->totalCalories().value()) : "") +
                    "#BCAD=" + QString::number(bluetoothManager->device()->currentCadence().value()) +
                    "#SPD=" + QString::number(bluetoothManager->device()->currentSpeed().value()) +
                    "#PWR=" + QString::number(bluetoothManager->device()->wattsMetric().value()) +
                    "#CAD=" + QString::number(bluetoothManager->device()->currentCadence().value()) +
                    "#ODO=" + QString::number(bluetoothManager->device()->odometer()) + "#";
                int write = iphone_socket->write(toSend.toLocal8Bit(), toSend.length());
                qDebug() << "iphone_socket send " << write << toSend;
            }
#endif
        }
        emit workoutStartDateChanged(workoutStartDate());

        // The state is settled from here: a treadmill standing still has been paused above
        // (autoPauseWhenSpeedIsZero). Shown right at the connection, the button said Pause until this first tick
        if (!m_workoutButtonsReady && !m_labelHelp) {
            m_workoutButtonsReady = true;
            emit workoutStateChanged();
        }
    }

    emit changeOfdevice();
    emit changeOflap();
}

bool homeform::getDevice() {

    static bool toggle = false;
    if (!this->bluetoothManager->device()) {

        // toggling the bluetooth icon
        toggle = !toggle;
        return toggle;
    }
    return this->bluetoothManager->device()->connected();
}

bool homeform::getLap() {
    if (!this->bluetoothManager->device()) {

        return false;
    }
    return true;
}

QString homeform::getFileNameFromContentUri(const QString &uriString) {
    qDebug() << "getFileNameFromContentUri" << uriString;
    if(!uriString.startsWith("content")) {
        return uriString;
    }
#ifdef Q_OS_ANDROID

    QAndroidJniObject jUriString = QAndroidJniObject::fromString(uriString);
    QAndroidJniObject jUri = QAndroidJniObject::callStaticObjectMethod("android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;", jUriString.object<jstring>());
    if (clearAndroidJniException("Uri.parse") || !jUri.isValid()) {
        return fallbackFileNameFromUri(uriString);
    }
    QAndroidJniObject result = QAndroidJniObject::callStaticObjectMethod(
        "org/cagnulen/qdomyoszwift/ContentHelper",
        "getFileName",
        "(Landroid/content/Context;Landroid/net/Uri;)Ljava/lang/String;",
        QtAndroid::androidContext().object(),
        jUri.object());
    if (clearAndroidJniException("ContentHelper.getFileName") || !result.isValid()) {
        return fallbackFileNameFromUri(uriString);
    }

    QString fileName = result.toString();
    if (fileName.isEmpty()) {
        fileName = fallbackFileNameFromUri(uriString);
    }
    return fileName;
#else
    return uriString;
#endif
}

QString homeform::copyAndroidContentsURI(QUrl file, QString subfolder) {
#ifdef Q_OS_ANDROID        
    qDebug() << "Android Version:" << QOperatingSystemVersion::current();
    const QString sourcePath = QQmlFile::urlToLocalFileOrQrc(file);
    const QString destinationDir = getWritableAppDir() + subfolder + "/";
    QDir().mkpath(destinationDir);

    if (!sourcePath.isEmpty() && sourcePath.startsWith(destinationDir)) {
        qDebug() << "no need to copy file, the file is already in QZ subfolder" << file << subfolder;
        return sourcePath;
    }

    QString filename;
    if (file.toString().startsWith(QStringLiteral("content"))) {
        filename = getFileNameFromContentUri(file.toString());
    }
    if (filename.isEmpty() && !sourcePath.isEmpty()) {
        filename = QFileInfo(sourcePath).fileName();
    }
    if (filename.isEmpty()) {
        filename = QFileInfo(file.fileName()).fileName();
    }
    if (filename.isEmpty()) {
        filename = QStringLiteral("imported_file");
    }

    const QString dest = destinationDir + filename;
    qDebug() << file.fileName() << sourcePath << filename;
    QFile::remove(dest);

    if (file.toString().startsWith(QStringLiteral("content"))) {
        QAndroidJniObject jUriString = QAndroidJniObject::fromString(file.toString());
        QAndroidJniObject jUri = QAndroidJniObject::callStaticObjectMethod(
            "android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;", jUriString.object<jstring>());
        if (clearAndroidJniException("Uri.parse for copy") || !jUri.isValid()) {
            qWarning() << "Unable to parse content URI for copy" << file;
            return QString();
        }

        QAndroidJniObject jDest = QAndroidJniObject::fromString(dest);
        jboolean copied = QAndroidJniObject::callStaticMethod<jboolean>(
            "org/cagnulen/qdomyoszwift/ContentHelper",
            "copyContentToFile",
            "(Landroid/content/Context;Landroid/net/Uri;Ljava/lang/String;)Z",
            QtAndroid::androidContext().object(),
            jUri.object(),
            jDest.object<jstring>());
        if (clearAndroidJniException("ContentHelper.copyContentToFile")) {
            QFile::remove(dest);
            return QString();
        }

        qDebug() << "copyContentToFile" << dest << static_cast<bool>(copied);
        if (!copied || !QFile::exists(dest)) {
            QFile::remove(dest);
            return QString();
        }
        return dest;
    }

    QFile fileFile(sourcePath);
    bool copy = fileFile.copy(dest);
    qDebug() << "copy" << dest << copy << fileFile.exists() << fileFile.isReadable();
    return copy ? dest : QString();
#endif
    return file.toString();
}

void homeform::profile_open_clicked(const QUrl &fileName) {
#ifdef Q_OS_ANDROID
    const QString copiedFile = copyAndroidContentsURI(fileName, "profiles");
    if (!copiedFile.isEmpty()) {
        loadSettings(QUrl::fromLocalFile(copiedFile));
    }
#else
    QFile file(QQmlFile::urlToLocalFileOrQrc(fileName));
    QFileInfo fileInfo(file);
    bool r = file.copy(getWritableAppDir() + "profiles/" + fileInfo.fileName());
    qDebug() << "profile copy" << r << getWritableAppDir() + "profiles/" + fileInfo.fileName();
#endif
}

void homeform::trainprogram_open_other_folder(const QUrl &fileName) {
    const QString copiedFile = copyAndroidContentsURI(fileName, "training");
    if (!copiedFile.isEmpty()) {
        trainprogram_open_clicked(QUrl::fromLocalFile(copiedFile));
    }
}

void homeform::gpx_open_other_folder(const QUrl &fileName) {
    const QString copiedFile = copyAndroidContentsURI(fileName, "gpx");
    if (!copiedFile.isEmpty()) {
        gpx_open_clicked(QUrl::fromLocalFile(copiedFile));
    }
}

bool homeform::startTrainingProgramFromFile(const QString &filePath) {
    if (filePath.isEmpty()) {
        return false;
    }
    QUrl url(filePath);
    if (!url.isValid() || (!url.isLocalFile() && url.scheme().isEmpty())) {
        url = QUrl::fromLocalFile(filePath);
    }
    QString localPath = QQmlFile::urlToLocalFileOrQrc(url);
    if (localPath.isEmpty() || !QFile::exists(localPath)) {
        return false;
    }
    trainprogram_open_clicked(QUrl::fromLocalFile(localPath));
    if (trainProgram && trainProgram->isFitWorkout)
        return !trainProgram->loadedRows.isEmpty() && trainProgram->fitWorkoutMatchesDevice();
    return true;
}

void homeform::openAndroidDocumentPicker(const QString &kind) {
#ifdef Q_OS_ANDROID
    int requestCode = 0;
    QString mimeType = QStringLiteral("*/*");
    QString destinationDir;
    if (kind == QStringLiteral("profile")) {
        requestCode = AndroidDocumentPickerProfileRequestCode;
        destinationDir = getWritableAppDir() + QStringLiteral("profiles/");
    } else if (kind == QStringLiteral("training")) {
        requestCode = AndroidDocumentPickerTrainingRequestCode;
        mimeType = QStringLiteral("*/*");
        destinationDir = getWritableAppDir() + QStringLiteral("training/");
    } else if (kind == QStringLiteral("gpx")) {
        requestCode = AndroidDocumentPickerGpxRequestCode;
        mimeType = QStringLiteral("*/*");
        destinationDir = getWritableAppDir() + QStringLiteral("gpx/");
    } else if (kind == QStringLiteral("settings")) {
        requestCode = AndroidDocumentPickerSettingsRequestCode;
        destinationDir = getWritableAppDir() + QStringLiteral("settings/");
    } else if (kind == QStringLiteral("fit")) {
        requestCode = AndroidDocumentPickerFitRequestCode;
        destinationDir = getWritableAppDir() + QStringLiteral("fit/");
    } else {
        qWarning() << "Unknown Android document picker kind" << kind;
        return;
    }

    QAndroidJniObject javaMimeType = QAndroidJniObject::fromString(mimeType);
    QAndroidJniObject javaDestinationDir = QAndroidJniObject::fromString(destinationDir);
    QtAndroid::androidActivity().callMethod<void>("openDocumentPicker", "(Ljava/lang/String;ILjava/lang/String;)V",
                                                  javaMimeType.object<jstring>(), requestCode,
                                                  javaDestinationDir.object<jstring>());
    if (clearAndroidJniException("CustomQtActivity.openDocumentPicker")) {
        return;
    }
#else
    Q_UNUSED(kind)
#endif
}

void homeform::handleAndroidDocumentPicked(int requestCode, const QString &localPath) {
#ifdef Q_OS_ANDROID
    // the Java side already copied the workouts into the fit folder; the folder import
    // passes one path per line
    if (requestCode == AndroidDocumentPickerFitRequestCode ||
        requestCode == AndroidDocumentPickerFitFolderRequestCode) {
        importFitFilesToHistory(localPath.split(QLatin1Char('\n'), Qt::SkipEmptyParts));
        return;
    }
    if (requestCode == AndroidDocumentPickerRestoreFolderRequestCode) {
        // the pass is over: the progress the Java side passed before this result goes away
        setFolderRestoreProgress(0, 0);
        const int restored = restoredFileCount(localPath);
        qDebug() << "files of a previous install restored:" << restored;
        const bool quiet = m_folderRestoreQuiet;
        m_folderRestoreQuiet = false;
        // the picker may have saved a grant on the QZ folder: the restore buttons go
        updateQzFolderGrantSaved();
        if (restored > 0) {
            setToastRequested(tr("Files of a previous installation restored: %1.").arg(restored));
        } else if (!quiet) {
            // nothing or only deletion markers (.deleted_) restored: the user asked, so say so
            setToastRequested(tr("No files of a previous installation were found."));
        } else if (quiet && qzFolderHasLockedFiles()) {
            // the saved grant restored nothing (folder moved or renamed): the user picks it again
            emit folderRestoreOfferRequested();
        }
        // nothing changed in the folders: the lists keep their place
        if (!localPath.isEmpty()) {
            emit folderFilesRestored();
        }
        return;
    }
    if (localPath.isEmpty()) {
        qWarning() << "Android document picker returned empty local path for request code" << requestCode;
        setToastRequested(tr("The file could not be copied to the QZ folder."));
        return;
    }

    const QUrl localUrl = QUrl::fromLocalFile(localPath);
    QString kind;
    switch (requestCode) {
    case AndroidDocumentPickerProfileRequestCode:
        kind = QStringLiteral("profile");
        break;
    case AndroidDocumentPickerTrainingRequestCode:
        kind = QStringLiteral("training");
        break;
    case AndroidDocumentPickerGpxRequestCode:
        kind = QStringLiteral("gpx");
        break;
    case AndroidDocumentPickerSettingsRequestCode:
        kind = QStringLiteral("settings");
        break;
    default:
        qWarning() << "Unknown Android document picker request code" << requestCode << localPath;
        return;
    }

    emit androidDocumentPicked(kind, localUrl);
#else
    Q_UNUSED(requestCode)
    Q_UNUSED(localPath)
#endif
}

void homeform::importFitFile(const QUrl &fileUrl) {
    const QString sourcePath = QQmlFile::urlToLocalFileOrQrc(fileUrl);
    const QFileInfo source(sourcePath);
    if (sourcePath.isEmpty() || !source.isFile()) {
        setToastRequested(tr("The workout file could not be opened."));
        return;
    }
    const QString destinationDir = getWritableAppDir() + QStringLiteral("fit/");
    QDir().mkpath(destinationDir);
    if (source.absolutePath() + QStringLiteral("/") == destinationDir) {
        importFitFilesToHistory(QStringList() << sourcePath);
        return;
    }

    // keep any workout with the same file name: same name and size is the same workout,
    // otherwise the copy gets a free "_N" name
    QString destination;
    for (int attempt = 0; attempt < 100 && destination.isEmpty(); attempt++) {
        const QString candidate = destinationDir +
                                  (attempt == 0 ? source.fileName()
                                                : QStringLiteral("%1_%2.%3")
                                                      .arg(source.completeBaseName())
                                                      .arg(attempt)
                                                      .arg(source.suffix()));
        if (QFileInfo::exists(candidate)) {
            if (QFileInfo(candidate).size() == source.size()) {
                destination = candidate;
            }
        } else if (QFile::copy(sourcePath, candidate)) {
            destination = candidate;
        }
    }
    if (destination.isEmpty()) {
        setToastRequested(tr("The workout file could not be copied."));
        return;
    }
    importFitFilesToHistory(QStringList() << destination);
}

// The history database is only a cache of the .fit files. After the app is reinstalled on
// Android 14+, ddb.sqlite in Documents/QZ belongs to the previous install: it can be neither
// opened nor removed nor replaced. A new database is then kept next to it (ddb-1.sqlite, ...)
// and filled again from the .fit files; once a folder import has removed the old ddb.sqlite,
// the next start goes back to that name and drops the spare ones. A spare left by an earlier
// install is locked the same way, so with every name taken the database goes to the private
// folder of the app instead.
QString homeform::historyDatabasePath() {
    const QString dir = getWritableAppDir();
    const QString mainPath = dir + QStringLiteral("ddb.sqlite");
    QString chosen;
    for (int i = 0; i < 20 && chosen.isEmpty(); i++) {
        const QString path = i == 0 ? mainPath : dir + QStringLiteral("ddb-%1.sqlite").arg(i);
        const bool existed = QFileInfo(path).size() > 0;
        QFile file(path);
        if (file.open(QIODevice::ReadWrite)) {
            file.close();
            chosen = path;
            m_historyDatabaseIsNew = !existed;
        } else {
            qDebug() << "history database not usable:" << path << file.errorString();
        }
    }
    if (chosen.isEmpty()) {
        const QString privateDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(privateDir);
        const QString privatePath = privateDir + QStringLiteral("/ddb.sqlite");
        m_historyDatabaseIsNew = QFileInfo(privatePath).size() == 0;
        qDebug() << "history database:" << privatePath << "new:" << m_historyDatabaseIsNew
                 << "(every name in the QZ folder is taken)";
        return privatePath;
    }
    if (chosen == mainPath) {
        QDirIterator spare(dir, QStringList() << QStringLiteral("ddb-*.sqlite*"), QDir::Files);
        while (spare.hasNext()) {
            QFile::remove(spare.next());
        }
        const QString privatePath =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/ddb.sqlite");
        QFile::remove(privatePath + QStringLiteral("-journal"));
        QFile::remove(privatePath);
    }
    qDebug() << "history database:" << chosen << "new:" << m_historyDatabaseIsNew;
    return chosen;
}

// After a reinstall (Android 14+) the files a previous install left in the QZ folder still
// answer to their names but cannot be opened, and the folder lists leave them out. The bundled
// programs and GPX routes, always copied at the first start, show it: one of them (or a
// deletion marker of one) that exists and does not open belongs to a previous install.
// Settings files and profiles have no bundled ones; the same restore pass takes them along.
bool homeform::qzFolderHasLockedFiles() {
#ifdef Q_OS_ANDROID
    const QString trainingDir = getWritableAppDir() + QStringLiteral("training/");
    QStringList paths;
    QDirIterator itZwo(QStringLiteral(":/zwo/"));
    while (itZwo.hasNext()) {
        itZwo.next();
        paths << trainingDir + itZwo.fileName() << trainingDir + QStringLiteral(".deleted_") + itZwo.fileName();
    }
    const QString gpxDir = getWritableAppDir() + QStringLiteral("gpx/");
    QDirIterator itGpx(QStringLiteral(":/gpx/"));
    while (itGpx.hasNext()) {
        itGpx.next();
        paths << gpxDir + itGpx.fileName() << gpxDir + QStringLiteral(".deleted_") + itGpx.fileName();
    }
    for (const QString &path : paths) {
        QFile file(path);
        if (file.exists() && !file.open(QIODevice::ReadOnly)) {
            qDebug() << "QZ folder: file of a previous install" << path;
            return true;
        }
    }
#endif
    return false;
}

bool homeform::startFolderRestore(bool allowPicker) {
#ifdef Q_OS_ANDROID
    QAndroidJniObject javaDestinationDir = QAndroidJniObject::fromString(getWritableAppDir());
    const jboolean started = QtAndroid::androidActivity().callMethod<jboolean>(
        "openRestoreFolderPicker", "(ILjava/lang/String;Z)Z", AndroidDocumentPickerRestoreFolderRequestCode,
        javaDestinationDir.object<jstring>(), static_cast<jboolean>(allowPicker));
    if (clearAndroidJniException("CustomQtActivity.openRestoreFolderPicker")) {
        return false;
    }
    return started;
#else
    Q_UNUSED(allowPicker)
    return false;
#endif
}

void homeform::updateQzFolderGrantSaved() {
#ifdef Q_OS_ANDROID
    const jboolean saved = QtAndroid::androidActivity().callMethod<jboolean>("hasQzFolderGrant", "()Z");
    if (clearAndroidJniException("CustomQtActivity.hasQzFolderGrant")) {
        return;
    }
    // the same choice of folder as getWritableAppDir(); before Android 11 the files of a
    // previous install stay readable, and the folder in Android/data goes away with the app
    QSettings settings;
    const bool documentsFolder =
        settings.value(QZSettings::android_documents_folder, QZSettings::default_android_documents_folder).toBool() ||
        QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::Android, 14);
    const bool restorable = documentsFolder && QtAndroid::androidSdkVersion() >= 30;
    if (m_qzFolderGrantSaved != static_cast<bool>(saved) || m_qzFolderRestorable != restorable) {
        m_qzFolderGrantSaved = saved;
        m_qzFolderRestorable = restorable;
        emit qzFolderGrantSavedChanged();
    }
#endif
}

// restored files among the paths, one per line, that the Java side passes; deletion markers
// of programs (.deleted_<name>) are restored too, but are not files the user sees
int homeform::restoredFileCount(const QString &paths) {
    int restored = 0;
    for (const QString &path : paths.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (!QFileInfo(path).fileName().startsWith(QLatin1Char('.'))) {
            restored++;
        }
    }
    return restored;
}

// A copy that an earlier restore left under its temporary name (the old file already removed)
// takes its real name; this needs no folder grant, so it runs on every visit of a list.
void homeform::recoverFolderRestoreCopies() {
#ifdef Q_OS_ANDROID
    QAndroidJniObject javaDirectory = QAndroidJniObject::fromString(getWritableAppDir());
    const QAndroidJniObject recovered = QtAndroid::androidActivity().callObjectMethod(
        "recoverFolderRestoreCopies", "(Ljava/lang/String;)Ljava/lang/String;", javaDirectory.object<jstring>());
    if (clearAndroidJniException("CustomQtActivity.recoverFolderRestoreCopies") || !recovered.isValid()) {
        return;
    }
    const QString paths = recovered.toString();
    if (paths.isEmpty()) {
        return;
    }
    const int restored = restoredFileCount(paths);
    qDebug() << "files of a previous install recovered from temporary copies:" << restored;
    if (restored > 0) {
        setToastRequested(tr("Files of a previous installation restored: %1.").arg(restored));
    }
    emit folderFilesRestored();
#endif
}

void homeform::folderPageOpened() {
    // the grant may have come or gone with the workout history recovery: it takes the same grant,
    // and gives it back when an import through it finds no workout in the QZ folder
    const bool hadGrant = m_qzFolderGrantSaved;
    updateQzFolderGrantSaved();
    recoverFolderRestoreCopies();
    if (!m_qzFolderRestorable) {
        return;
    }
    // a grant given elsewhere since the last visit hides the restore button, so the folders
    // are checked once more, quietly; a grant from this restore is already known here
    const bool grantNew = m_qzFolderGrantSaved && !hadGrant;
    if (m_folderRestoreTried && !grantNew) {
        return;
    }
    m_folderRestoreTried = true;
    const bool lockedFiles = qzFolderHasLockedFiles();
    // with a saved grant the folders are checked even when no bundled file shows a previous
    // install: files of the user alone cannot be told from the file API
    m_folderRestoreQuiet = true;
    if (startFolderRestore(false)) {
        return;
    }
    m_folderRestoreQuiet = false;
    if (lockedFiles) {
        emit folderRestoreOfferRequested();
    }
}

void homeform::offerFolderRestore() {
    // the quiet restore of this visit is still running: it reports what it restored itself
    if (m_folderRestoreQuiet) {
        qDebug() << "QZ folder: a restore is running, no question";
        return;
    }
    emit folderRestoreOfferRequested();
}

void homeform::restoreFolderFiles() {
    m_folderRestoreQuiet = false;
    startFolderRestore(true);
}

bool homeform::startFitFolderImport(bool allowPicker) {
#ifdef Q_OS_ANDROID
    // the old database can be removed only through the folder grant
    const bool removeOldDatabase = m_historyDatabasePath != getWritableAppDir() + QStringLiteral("ddb.sqlite");
    // the spare database in use sits among the old ones and must survive their removal
    const QFileInfo database(m_historyDatabasePath);
    const QString keepDatabase =
        database.absolutePath() + QStringLiteral("/") == getWritableAppDir() ? database.fileName() : QString();
    QAndroidJniObject javaDestinationDir = QAndroidJniObject::fromString(getWritableAppDir() + QStringLiteral("fit/"));
    QAndroidJniObject javaKeepDatabase = QAndroidJniObject::fromString(keepDatabase);
    const jboolean started = QtAndroid::androidActivity().callMethod<jboolean>(
        "openFitFolderPicker", "(ILjava/lang/String;ZLjava/lang/String;Z)Z", AndroidDocumentPickerFitFolderRequestCode,
        javaDestinationDir.object<jstring>(), static_cast<jboolean>(removeOldDatabase),
        javaKeepDatabase.object<jstring>(), static_cast<jboolean>(allowPicker));
    if (clearAndroidJniException("CustomQtActivity.openFitFolderPicker")) {
        return false;
    }
    return started;
#else
    Q_UNUSED(allowPicker)
    return false;
#endif
}

// A new spare history database means ddb.sqlite of a previous install sits in the QZ folder
// (Android 14+ after a reinstall), so its workouts are there too, hidden from the app. With a
// saved folder grant they are imported right away; without one, the user is asked once. A
// first install, or a database removed by hand, starts on ddb.sqlite and is not asked.
// workouts in the history database, read through the connection of the workout model
int homeform::historyWorkoutCount() {
    QSqlDatabase db = QSqlDatabase::database(FitDatabaseProcessor::DB_CONNECTION_NAME + QStringLiteral("_main"));
    if (!db.isOpen()) {
        return 0;
    }
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM workouts")) || !query.next()) {
        return 0;
    }
    return query.value(0).toInt();
}

void homeform::historyPageOpened() {
    m_historyPageOpened = true;
    maybeOfferHistoryRecovery();
}

// the offer waits for both the end of the start-up processing and the history page
void homeform::maybeOfferHistoryRecovery() {
    if (!m_historyRecoveryPending || !m_historyPageOpened) {
        return;
    }
    m_historyRecoveryPending = false;
    offerHistoryRecovery();
}

void homeform::offerHistoryRecovery() {
#ifdef Q_OS_ANDROID
    if (m_historyDatabasePath == getWritableAppDir() + QStringLiteral("ddb.sqlite")) {
        return;
    }
    m_fitImportQuiet = true;
    if (!startFitFolderImport(false)) {
        m_fitImportQuiet = false;
        emit historyRecoveryOfferRequested();
    }
#endif
}

void homeform::importFitFolder() {
#ifdef Q_OS_ANDROID
    startFitFolderImport(true);
#else
    // other platforms can read their own folder: take every workout file in it again
    QStringList files;
    QDirIterator it(getWritableAppDir() + QStringLiteral("fit"), QStringList() << QStringLiteral("*.fit")
                                                                              << QStringLiteral("*.FIT"),
                    QDir::Files);
    while (it.hasNext()) {
        files << it.next();
    }
    importFitFilesToHistory(files);
#endif
}

void homeform::importFitFilesToHistory(const QStringList &files) {
    if (!fitProcessor || !workoutModel) {
        return;
    }
    if (files.isEmpty()) {
        setFitImportRunning(false);
        if (m_fitImportQuiet) {
            // automatic import at start: the saved grant found nothing (folder gone), so ask
            m_fitImportQuiet = false;
            emit historyRecoveryOfferRequested();
            return;
        }
        setToastRequested(tr("No workout files (.fit) found."));
        return;
    }
    setFitImportRunning(true);
    QMetaObject::invokeMethod(fitProcessor, "importFiles", Qt::QueuedConnection, Q_ARG(QStringList, files));
}

// On Windows a leading dot does not hide a file, only the hidden attribute does: without it the
// list of programs shows the deletion markers (.deleted_<name>.zwo matches *.zwo)
void homeform::hideDeletionMarker(const QString &markerPath) {
#ifdef Q_OS_WIN
    const QString nativePath = QDir::toNativeSeparators(markerPath);
    const wchar_t *path = reinterpret_cast<const wchar_t *>(nativePath.utf16());
    const DWORD attributes = GetFileAttributesW(path);
    if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_HIDDEN)) {
        SetFileAttributesW(path, attributes | FILE_ATTRIBUTE_HIDDEN);
    }
#else
    Q_UNUSED(markerPath)
#endif
}

bool homeform::deleteTrainingProgramFile(const QString &fileUrl) {
    if (fileUrl.isEmpty()) {
        return false;
    }

    QUrl url(fileUrl);
    if (!url.isValid() || (!url.isLocalFile() && url.scheme().isEmpty())) {
        url = QUrl::fromLocalFile(fileUrl);
    }

    const QString localPath = QQmlFile::urlToLocalFileOrQrc(url);
    QFileInfo fileInfo(localPath);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        return false;
    }

    const QString trainingRoot = QDir(homeform::getWritableAppDir() + QStringLiteral("training")).canonicalPath();
    const QString canonicalFilePath = fileInfo.canonicalFilePath();
    if (trainingRoot.isEmpty() || canonicalFilePath.isEmpty() ||
        !canonicalFilePath.startsWith(trainingRoot + QStringLiteral("/"), Qt::CaseInsensitive)) {
        qDebug() << "deleteTrainingProgramFile: refusing to delete outside training folder" << localPath;
        return false;
    }

    if (!QFile::remove(canonicalFilePath)) {
        return false;
    }

    QFile markerFile(fileInfo.absolutePath() + QStringLiteral("/.deleted_") + fileInfo.fileName());
    if (markerFile.open(QIODevice::WriteOnly)) {
        markerFile.write("This file was intentionally deleted by the user");
        markerFile.close();
        hideDeletionMarker(markerFile.fileName());
    }
    return true;
}

void homeform::trainprogram_open_clicked(const QUrl &fileName) {
    qDebug() << QStringLiteral("trainprogram_open_clicked") << fileName;

    QFile file(QQmlFile::urlToLocalFileOrQrc(fileName));

    if (!file.fileName().isEmpty()) {
        {
            if (previewTrainProgram) {
                delete previewTrainProgram;
                previewTrainProgram = 0;
            }
            if (trainProgram) {
                delete trainProgram;
            }

            trainProgram = trainprogram::load(file.fileName(), bluetoothManager, file.fileName().right(3).toUpper());
            if (trainProgram->isFitWorkout) {
                const bool matchesDevice = trainProgram->fitWorkoutMatchesDevice();
                // A known incompatible sport is only exposed after a successful decode, so keep
                // that valid FIT too: the editor can read it without controlling the current device.
                if (!trainProgram->loadedRows.isEmpty() || !matchesDevice) {
                    const QString savedFit = workoutimport::keepFitInTrainingFolder(
                        file.fileName(), getWritableAppDir() + QStringLiteral("training/"));
                    if (savedFit.isEmpty()) {
                        setToastRequested(tr("The workout was opened but could not be saved."));
                    } else {
                        emit folderFilesRestored();
                    }
                }
                if (!matchesDevice) {
                    setToastRequested(tr("This workout sport does not match the connected device."));
                } else if (trainProgram->loadedRows.isEmpty()) {
                    setToastRequested(tr("The workout file could not be opened."));
                }
            }

            QString movieName = file.fileName().left(file.fileName().length() - 3) + "mp4";
            if (QFile::exists(movieName)) {
                qDebug() << movieName << QStringLiteral("exist!");
                movieFileName = QUrl::fromLocalFile(movieName);
                emit videoPathChanged(movieFileName);
                setVideoIconVisible(true);
                setVideoRate(1);
                trainingProgram()->setVideoAvailable(true);
            } else {
                qDebug() << movieName << QStringLiteral("doesn't exist!");
                movieFileName = "";
                setVideoIconVisible(false);
                trainingProgram()->setVideoAvailable(false);
            }

            stravaWorkoutName = QFileInfo(file.fileName()).completeBaseName();
            stravaPelotonInstructorName = QStringLiteral("");
            emit workoutNameChanged(workoutName());
            emit instructorNameChanged(instructorName());

            QSettings settings;
            if (settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
                m_info = workoutName();
                m_infoFoundDevice.clear();
                emit infoChanged(m_info);
            }
        }

        trainProgramSignals();
    }
}

void homeform::trainprogram_autostart_requested() {
    qDebug() << QStringLiteral("trainprogram_autostart_requested");
    // Do not autostart a rejected FIT or one for a different sport.
    // Preserve the existing behavior for all other workout formats.
    if (trainProgram && trainProgram->isFitWorkout &&
        (trainProgram->loadedRows.isEmpty() || !trainProgram->fitWorkoutMatchesDevice()))
        return;

    bluetoothdevice *dev = nullptr;
    if (bluetoothManager) {
        dev = bluetoothManager->device();
    }

    if (dev && !dev->isPaused()) {
        // Pause and resume QZ to start the program, without sending STOP/START
        // commands to the physical device (Domyos ellipticals lose console telemetry).
        QMetaObject::invokeMethod(this, [this]() { Start_inner(false); }, Qt::QueuedConnection);
        QThread::msleep(200);
        QMetaObject::invokeMethod(this, [this]() { Start_inner(false); }, Qt::QueuedConnection);
    } else {
        // Device is paused/stopped, call Start() once
        QMetaObject::invokeMethod(this, "Start", Qt::QueuedConnection);
    }
}

void homeform::checkClipboardForWorkout() {
    QClipboard *clipboard = QApplication::clipboard();
    const QString clipboardText = clipboard ? clipboard->text().trimmed() : QString();
    const QByteArray currentHash = QCryptographicHash::hash(clipboardText.toUtf8(), QCryptographicHash::Sha1);

    if (currentHash == m_lastClipboardWorkoutHash) {
        return;
    }

    m_lastClipboardWorkoutHash = currentHash;
    m_clipboardWorkoutPromptFile.clear();
    m_clipboardWorkoutPromptName.clear();
    emit clipboardWorkoutPromptNameChanged(m_clipboardWorkoutPromptName);
    setClipboardWorkoutPromptRequested(false);

    if (clipboardText.isEmpty()) {
        return;
    }

    const QString rootName = firstXmlElementName(clipboardText);
    if (rootName.isEmpty()) {
        return;
    }

    QString displayName;
    QString filePath;
    QList<trainrow> rows;
    const bool looksLikeZwo = rootName.compare(QStringLiteral("workout_file"), Qt::CaseInsensitive) == 0 ||
                              rootName.compare(QStringLiteral("Workout"), Qt::CaseInsensitive) == 0;

    if (looksLikeZwo) {
        QString description;
        QString tags;
        rows = zwiftworkout::load(clipboardText.toUtf8(), &description, &tags);
        if (rows.isEmpty()) {
            return;
        }
        filePath = uniqueClipboardWorkoutPath(QStringLiteral("zwo"), &displayName);
        if (!writeClipboardWorkoutFile(filePath, clipboardText)) {
            return;
        }
    } else {
        filePath = uniqueClipboardWorkoutPath(QStringLiteral("xml"), &displayName);
        if (!writeClipboardWorkoutFile(filePath, clipboardText)) {
            return;
        }

        BLUETOOTH_TYPE dtype = BLUETOOTH_TYPE::BIKE;
        if (bluetoothManager && bluetoothManager->device()) {
            dtype = bluetoothManager->device()->deviceType();
        }
        rows = trainprogram::loadXML(filePath, dtype);
        if (rows.isEmpty()) {
            QFile::remove(filePath);
            return;
        }
    }

    m_clipboardWorkoutPromptFile = filePath;
    m_clipboardWorkoutPromptName = displayName;
    emit clipboardWorkoutPromptNameChanged(m_clipboardWorkoutPromptName);
    setClipboardWorkoutPromptRequested(true);
}

void homeform::clipboard_accept_workout_prompt() {
    m_activeClipboardWorkoutFile = m_clipboardWorkoutPromptFile;
    clipboard_dismiss_workout_prompt();
}

void homeform::clipboard_dismiss_workout_prompt() {
    m_clipboardWorkoutPromptFile.clear();
    m_clipboardWorkoutPromptName.clear();
    emit clipboardWorkoutPromptNameChanged(m_clipboardWorkoutPromptName);
    setClipboardWorkoutPromptRequested(false);
}

void homeform::clipboard_delete_finished_workout() {
    if (!m_activeClipboardWorkoutFile.isEmpty()) {
        QFile::remove(m_activeClipboardWorkoutFile);
        m_activeClipboardWorkoutFile.clear();
    }
    setClipboardWorkoutDeletePromptRequested(false);
}

void homeform::clipboard_keep_finished_workout() {
    m_activeClipboardWorkoutFile.clear();
    setClipboardWorkoutDeletePromptRequested(false);
}

void homeform::handleOAuthCallbackUrl(const QString &callbackUrl) {
    qDebug() << "homeform::handleOAuthCallbackUrl received" << sanitizedOAuthCallbackUrl(callbackUrl);
    const QUrl url(callbackUrl);
    if (!url.isValid()) {
        qDebug() << "Ignoring invalid OAuth callback URL";
        return;
    }

    if (pelotonHandler) {
        qDebug() << "homeform::handleOAuthCallbackUrl routing to Peloton";
        pelotonHandler->handleOAuthCallbackUrl(url);
    }
}

void homeform::handleOAuthCallbackFromQml(const QString &callbackUrl) {
    handleOAuthCallbackUrl(callbackUrl);
}

void homeform::trainprogram_preview(const QUrl &fileName) {
    qDebug() << QStringLiteral("trainprogram_preview") << fileName;

    QFile file(QQmlFile::urlToLocalFileOrQrc(fileName));
    QString fileNameLocal = getFileNameFromContentUri(file.fileName());
    qDebug() << fileNameLocal;
    if (!fileNameLocal.isEmpty()) {
        {
            if (previewTrainProgram) {
                delete previewTrainProgram;
                previewTrainProgram = 0;
            }
            previewTrainProgram = trainprogram::load(file.fileName(), bluetoothManager, fileNameLocal.right(3).toUpper());
            emit previewWorkoutPointsChanged(preview_workout_points());
            emit previewWorkoutDescriptionChanged(previewWorkoutDescription());
            emit previewWorkoutTagsChanged(previewWorkoutTags());
        }
    }
}


void homeform::trainprogram_zwo_loaded(const QString &s) {
    qDebug() << QStringLiteral("trainprogram_zwo_loaded") << s;
    trainProgram = new trainprogram(zwiftworkout::loadJSON(s), bluetoothManager);
    if (trainProgram) {
        QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8());
        if (doc.isObject()) {
            QJsonObject obj = doc.object();
            if (obj.contains(QStringLiteral("name"))) {
                stravaPelotonActivityName = obj[QStringLiteral("name")].toString();
                stravaPelotonInstructorName = QStringLiteral("");
                emit workoutNameChanged(workoutName());
                emit instructorNameChanged(instructorName());

                QSettings settings;
                if (!settings.value(QZSettings::top_bar_enabled, QZSettings::default_top_bar_enabled).toBool()) {
                    return;
                }
                m_info = workoutName();
                m_infoFoundDevice.clear();
                emit infoChanged(m_info);
            }
        }
    }
    trainProgramSignals();
}

void homeform::gpx_save_clicked() {

    QString path = getWritableAppDir();

    if (bluetoothManager->device()) {
        gpx::save(path + QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
                      QStringLiteral(".gpx"),
                  Session, bluetoothManager->device()->deviceType());
    }
}

void homeform::saveSessionAsTrainingProgram() {
    if (Session.isEmpty()) {
        return;
    }

    QString path = getWritableAppDir();
    bluetoothdevice *dev = bluetoothManager->device();
    if (!dev) {
        return;
    }

    // Determine subdirectory based on device type
    QString subdir;
    if (dev->deviceType() == BIKE) {
        subdir = "ride/";
    } else if (dev->deviceType() == TREADMILL) {
        subdir = "run/";
    } else if (dev->deviceType() == ROWING) {
        subdir = "row/";
    } else {
        subdir = "workout/";
    }

    // Create the subdirectory if it doesn't exist
    QDir dir(path + subdir);
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    QString filename = path + subdir + 
                      QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
                      QStringLiteral("_session.xml");

    // Convert Session data to trainrow format
    QList<trainrow> rows;
    for (int i = 0; i < Session.size(); i++) {
        const SessionLine &sessionLine = Session[i];
        trainrow row;
        
        // Set duration to 1 second since we collect data every second
        row.duration = QTime(0, 0, 1);
        
        // Set target values based on device type
        if (dev->deviceType() == BIKE) {
            if (sessionLine.target_watt > 0) {
                row.power = static_cast<int32_t>(sessionLine.target_watt);
            }
            if (sessionLine.target_cadence > 0) {
                row.cadence = static_cast<int16_t>(sessionLine.target_cadence);
            }
            if (sessionLine.target_resistance >= 0) {
                row.resistance = sessionLine.target_resistance;
            }
        } else if (dev->deviceType() == TREADMILL) {
            if (sessionLine.target_speed > 0) {
                row.speed = sessionLine.target_speed;
            }
            if (sessionLine.target_inclination >= -50) {
                row.inclination = sessionLine.target_inclination;
            }
        }
        
        rows.append(row);
    }

    // Save the XML file
    if (trainprogram::saveXML(filename, rows, dev ? dev->deviceType() : UNKNOWN)) {
        lastTrainProgramFileSaved = filename;
        qDebug() << "Session saved as training program:" << filename;
    }
}

#ifdef Q_OS_ANDROID
static void healthConnectWriteWorkout(const QList<SessionLine> &session, bluetoothdevice *dev, const QString &workoutName) {
    if (!dev || session.isEmpty()) {
        return;
    }

    QJsonArray samples;
    for (const SessionLine &line : session) {
        if (!line.time.isValid()) {
            continue;
        }

        QJsonObject sample;
        sample.insert(QStringLiteral("time"), static_cast<double>(line.time.toMSecsSinceEpoch()));
        sample.insert(QStringLiteral("speed"), line.speed);
        sample.insert(QStringLiteral("inclination"), line.inclination);
        sample.insert(QStringLiteral("distance"), line.distance);
        sample.insert(QStringLiteral("watt"), static_cast<int>(line.watt));
        sample.insert(QStringLiteral("resistance"), line.resistance);
        sample.insert(QStringLiteral("peloton_resistance"), line.peloton_resistance);
        sample.insert(QStringLiteral("heart"), static_cast<int>(line.heart));
        sample.insert(QStringLiteral("pace"), line.pace);
        sample.insert(QStringLiteral("cadence"), static_cast<int>(line.cadence));
        sample.insert(QStringLiteral("calories"), line.calories);
        sample.insert(QStringLiteral("elevationGain"), line.elevationGain);
        sample.insert(QStringLiteral("negativeElevationGain"), line.negativeElevationGain);
        sample.insert(QStringLiteral("elapsedTime"), static_cast<int>(line.elapsedTime));
        sample.insert(QStringLiteral("totalStrokes"), static_cast<int>(line.totalStrokes));
        sample.insert(QStringLiteral("avgStrokesRate"), line.avgStrokesRate);
        sample.insert(QStringLiteral("maxStrokesRate"), line.maxStrokesRate);
        sample.insert(QStringLiteral("avgStrokesLength"), line.avgStrokesLength);
        sample.insert(QStringLiteral("instantaneousStrideLengthCM"), line.instantaneousStrideLengthCM);
        sample.insert(QStringLiteral("groundContactMS"), line.groundContactMS);
        sample.insert(QStringLiteral("verticalOscillationMM"), line.verticalOscillationMM);
        sample.insert(QStringLiteral("stepCount"), line.stepCount);
        sample.insert(QStringLiteral("coreTemp"), line.coreTemp);
        sample.insert(QStringLiteral("bodyTemp"), line.bodyTemp);
        sample.insert(QStringLiteral("heatStrainIndex"), line.heatStrainIndex);
        sample.insert(QStringLiteral("hrv"), line.hrv);
        if (line.afterInterruption) {
            sample.insert(QStringLiteral("afterInterruption"), true);
        }

        if (line.coordinate.isValid()) {
            sample.insert(QStringLiteral("latitude"), line.coordinate.latitude());
            sample.insert(QStringLiteral("longitude"), line.coordinate.longitude());
            sample.insert(QStringLiteral("altitude"), line.coordinate.altitude());
        }

        samples.append(sample);
    }

    if (samples.isEmpty()) {
        return;
    }

    QAndroidJniObject activity = QAndroidJniObject::callStaticObjectMethod(
        "org/qtproject/qt5/android/QtNative", "activity", "()Landroid/app/Activity;");
    if (!activity.isValid()) {
        qDebug() << "Health Connect upload skipped: Android activity is not available";
        return;
    }

    const QString title = workoutName.isEmpty() ? QStringLiteral("QZ workout") : workoutName;
    QAndroidJniObject jTitle = QAndroidJniObject::fromString(title);
    QAndroidJniObject jDeviceName = QAndroidJniObject::fromString(dev->bluetoothDevice.name());
    QAndroidJniObject jSamplesJson =
        QAndroidJniObject::fromString(QString::fromUtf8(QJsonDocument(samples).toJson(QJsonDocument::Compact)));

    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/HealthConnectHelper", "writeWorkoutJson",
        "(Landroid/content/Context;Ljava/lang/String;ILjava/lang/String;Ljava/lang/String;)V",
        activity.object<jobject>(), jTitle.object<jstring>(), static_cast<jint>(dev->deviceType()),
        jDeviceName.object<jstring>(), jSamplesJson.object<jstring>());
}
#endif

void homeform::fit_save_clicked() {

    bluetoothdevice *dev = bluetoothManager->device();
    if (dev) {
        QString filename = fitFileNameFor(QDateTime::currentDateTime());

        QString workoutName = "";
        if (!stravaPelotonActivityName.isEmpty() && !stravaPelotonInstructorName.isEmpty())
            workoutName = stravaPelotonActivityName + " - " + stravaPelotonInstructorName;

        // Determine workout source and metadata
        QString workoutSource = "QZ";
        QString pelotonWorkoutId = "";
        QString pelotonUrl = "";
        QString trainingProgramFile = "";
        
        if (pelotonHandler && !pelotonHandler->current_ride_id.isEmpty()) {
            workoutSource = "PELOTON";
            pelotonWorkoutId = pelotonHandler->current_ride_id;
            pelotonUrl = pelotonHandler->getPelotonWorkoutUrl();
            if (!lastTrainProgramFileSaved.isEmpty()) {
                trainingProgramFile = lastTrainProgramFileSaved;
            }
        } else {
            if (!m_resumedPelotonRideId.isEmpty()) {
                workoutSource = "PELOTON";
                pelotonWorkoutId = m_resumedPelotonRideId;
                pelotonUrl = m_resumedPelotonUrl;
            }
            // For non-Peloton workouts, use the session XML file if available
            if (!lastTrainProgramFileSaved.isEmpty()) {
                trainingProgramFile = lastTrainProgramFileSaved;
            }
        }
        
        qfit::save(filename, Session, dev->deviceType(),
                   fitProcessFlag(dev),
                   stravaPelotonWorkoutType, workoutName, dev->bluetoothDevice.name(),
                   workoutSource, pelotonWorkoutId, pelotonUrl, trainingProgramFile,
                   m_workoutRpe, m_workoutFeel);
        lastFitFileSaved = filename;
        // also when saved from the menu and the workout goes on: storeWorkoutSnapshot() waits for a new second
        if (fitFileIsWhole(filename)) {
            m_savedSeconds = WorkoutSnapshot::secondsWithData(Session);
            discardWorkoutSnapshot(Qt::QueuedConnection);
        }

        // Process the newly saved file immediately and refresh workout model
        if (fitProcessor && workoutModel) {
            fitProcessor->processFile(filename);
            workoutModel->refresh();
        }

        // A replay is a copy of a workout that is already recorded: it stays in the history of QZ and is not sent
        // to Health Connect, Strava, Garmin or Intervals.icu
        if (WorkoutReplay::instance()->usedInSession()) {
            qDebug() << QStringLiteral("fit_save_clicked: a replayed workout, no uploads") << filename;
            return;
        }

#ifdef Q_OS_ANDROID
        healthConnectWriteWorkout(Session, dev, workoutName);
#endif

        QSettings settings;

        const bool logStillNeeded = WorkoutSnapshot::secondsWithData(Session) >= 60 && offerMachineWorksHint();

        // The first workout with a minute of data ends the first-setup log (startFirstSetupLog()), from the next
        // start: the log is set up once per run. Session gets a line per second. While the log is still to be
        // offered (offerMachineWorksHint()) it goes on, 7 days at most
        if (!logStillNeeded &&
            settings.value(QZSettings::log_debug_first_setup, QZSettings::default_log_debug_first_setup).toBool()) {
            if (WorkoutSnapshot::secondsWithData(Session) >= 60) {
                qDebug() << "first-setup debug log: workout with data saved, off from the next start";
                settings.setValue(QZSettings::log_debug_first_setup, false);
            }
        }

        if (!settings.value(QZSettings::strava_accesstoken, QZSettings::default_strava_accesstoken)
                 .toString()
                 .isEmpty()) {

            QString mode = settings.value(QZSettings::strava_upload_mode, QZSettings::default_strava_upload_mode).toString();
            if(mode.startsWith("Always")) { // always
                strava_upload_file_prepare();
            } else if(mode.startsWith("Request")) {
                setStravaUploadRequested(true);
                emit stravaUploadRequestedChanged(true);
            }
        }

        // Garmin Connect upload (if enabled)
        bool garmin_enabled = settings.value(QZSettings::garmin_upload_enabled, QZSettings::default_garmin_upload_enabled).toBool();
        if (garmin_enabled && !settings.value(QZSettings::garmin_email, QZSettings::default_garmin_email).toString().isEmpty()) {
            garmin_upload_file_prepare();
        }

        // Intervals.icu upload (OAuth)
        bool intervalsicu_enabled = settings.value(QZSettings::intervalsicu_upload_enabled, QZSettings::default_intervalsicu_upload_enabled).toBool();

        if (intervalsicu_enabled) {
            // Check for access token
            if (!settings.value(QZSettings::intervalsicu_accesstoken, QZSettings::default_intervalsicu_accesstoken).toString().isEmpty()) {
                intervalsicu_upload_file_prepare();
            }
        }
    }
}

void homeform::strava_upload_file_prepare() {
    qDebug() << lastFitFileSaved;
    QFile f(lastFitFileSaved);
    f.open(QFile::OpenModeFlag::ReadOnly);
    QByteArray fitfile = f.readAll();
    strava_upload_file(fitfile, lastFitFileSaved);
    f.close();
}

void homeform::gpx_open_clicked(const QUrl &fileName) {
    qDebug() << QStringLiteral("gpx_open_clicked") << fileName;

    QFile file(QQmlFile::urlToLocalFileOrQrc(fileName));

    stravaWorkoutName = QFileInfo(file.fileName()).completeBaseName();
    emit workoutNameChanged(workoutName());
    if (!file.fileName().isEmpty()) {
        bool hasRouteSegments = false;
        {
            if (trainProgram) {

                delete trainProgram;
            }

            // KML to GPX https://www.gpsvisualizer.com/elevation
            gpx g;
            QList<trainrow> list;
            auto g_list = g.open(file.fileName(), bluetoothManager->device() ? bluetoothManager->device()->deviceType() : BIKE);
            gpxRouteFile = file.fileName();
            if (bluetoothManager->device())
                bluetoothManager->device()->setGPXFile(file.fileName());
            gpx_altitude_point_for_treadmill last;
            quint32 i = 0;
            list.reserve(g_list.size() + 1);
            for (const auto &p : g_list) {
                trainrow r;
                if (p.speed > 0 && i > 0) {
                    QGeoCoordinate p1(last.latitude, last.longitude);
                    QGeoCoordinate p2(p.latitude, p.longitude, p.elevation);
                    r.azimuth = p1.azimuthTo(p2);
                    r.speed = p.speed;
                    r.distance = p.distance;
                    r.duration = QTime(0, 0, 0, 0);
                    r.duration = r.duration.addSecs(p.seconds);
                    r.forcespeed = true;

                    r.altitude = last.elevation;
                    r.inclination = p.inclination;
                    r.latitude = last.latitude;
                    r.longitude = last.longitude;
                    r.gpxElapsed = QTime(0, 0, 0).addSecs(p.seconds);

                    list.append(r);

                } else {
                    if (i > 0) {
                        QGeoCoordinate p1(last.latitude, last.longitude);
                        QGeoCoordinate p2(p.latitude, p.longitude, p.elevation);
                        r.azimuth = p1.azimuthTo(p2);
                        r.distance = p.distance;
                        r.altitude = last.elevation;
                        r.inclination = p.inclination;
                        r.latitude = last.latitude;
                        r.longitude = last.longitude;
                        r.gpxElapsed = QTime(0, 0, 0).addSecs(p.seconds);

                        list.append(r);
                    }
                }

                last = p;
                i++;
            }
            setMapsVisible(true);
            if (g.getVideoURL().isEmpty() == false) {
                movieFileName = QUrl(g.getVideoURL());
                emit videoPathChanged(movieFileName);
                setVideoIconVisible(true);
            } else if (QFile::exists(file.fileName().replace(".gpx", ".mp4"))) {
                movieFileName = QUrl::fromLocalFile(file.fileName().replace(".gpx", ".mp4"));
                emit videoPathChanged(movieFileName);
                setVideoIconVisible(true);
            }
            hasRouteSegments = !list.isEmpty();
            trainProgram = new trainprogram(list, bluetoothManager, nullptr, nullptr, videoIconVisible());
        }

        trainProgramSignals();
        if (hasRouteSegments) {
            // Use the same QZ-only pause/resume as Start Workout, without stopping the equipment.
            trainprogram_autostart_requested();
            // The autostart is queued, and it does not always start the route: without equipment the same Start
            // pauses QZ. So the state is read after it.
            QMetaObject::invokeMethod(
                this, [this]() { emit gpxRouteOpened(!paused && !stopped); }, Qt::QueuedConnection);
        } else {
            setToastRequested(tr("The workout file could not be opened."));
        }
    }
}

void homeform::fitfile_preview_clicked(const QUrl &fileName) {
    qDebug() << QStringLiteral("fitfile_preview_clicked called with URL:") << fileName;
    qDebug() << QStringLiteral("URL toString:") << fileName.toString();
    qDebug() << QStringLiteral("URL toLocalFile:") << fileName.toLocalFile();

    // Use the full file path directly instead of reconstructing it
    QString filePath = fileName.toLocalFile();
    QFile file(filePath);
    qDebug() << "Opening FIT file:" << filePath;

    if (file.exists()) {
        QList<SessionLine> a;
        FIT_SPORT sport;
        QString workoutName;
        qfit::open(filePath, &a, &sport, &workoutName);
        qDebug() << "FIT file read:" << a.size() << "records, sport:" << sport << "workoutName:" << workoutName;
        if (!a.isEmpty()) {
            this->innerTemplateManager->previewSessionOnChart(&a, sport, workoutName);
            emit previewFitFile(filePath, QTime(0,0,0,0).addSecs(a.last().elapsedTime).toString(), workoutName);
        } else {
            qDebug() << "No data read from FIT file";
        }
    } else {
        qDebug() << "FIT file does not exist:" << filePath;
    }
}

void homeform::gpxpreview_open_clicked(const QUrl &fileName) {
    qDebug() << QStringLiteral("gpxpreview_open_clicked") << fileName;

    QFile file(QQmlFile::urlToLocalFileOrQrc(fileName));
    qDebug() << file.fileName();

    if (!file.fileName().isEmpty()) {
        gpx g;
        // Force no loop for preview to show actual GPX distance
        auto g_list = g.open(file.fileName(), bluetoothManager->device() ? bluetoothManager->device()->deviceType() : BIKE, true);
        gpx_preview.clearPath();
        for (const auto &p : g_list) {
            gpx_preview.addCoordinate(QGeoCoordinate(p.latitude, p.longitude, p.elevation));
        }
        // Set distance BEFORE setGeoPath to ensure QML onGeopathChanged has correct value
        pathController.setDistance(g.getTotalDistance());
        pathController.setGeoPath(gpx_preview);
        pathController.setCenter(gpx_preview.center());
    }
}

QStringList homeform::bluetoothDevices() {

    QStringList r;
    r.append(QStringLiteral("Disabled"));
    r.append(QStringLiteral("Wifi"));

    // Include network-discovered DIRCON equipment alongside Bluetooth devices.
    if (bluetoothManager) {
        for (const DirconDeviceInfo &dev : bluetoothManager->dirconDevices())
            r.append(dev.displayName);
    }

    // Collect named devices and sort by RSSI descending (strongest signal first)
    QList<QBluetoothDeviceInfo> sorted;
    for (const QBluetoothDeviceInfo &b : qAsConst(bluetoothManager->devices)) {
        if (!b.name().trimmed().isEmpty()) {
            sorted.append(b);
        }
    }
    std::sort(sorted.begin(), sorted.end(), [](const QBluetoothDeviceInfo &a, const QBluetoothDeviceInfo &b) {
        return a.rssi() > b.rssi();
    });

    for (const QBluetoothDeviceInfo &b : qAsConst(sorted)) {
        // Convert RSSI to proximity %: -40 dBm = 100%, -100 dBm = 0%
        int proximity = qBound(0, (int)((b.rssi() + 100) * 100 / 60), 100);
        r.append(QString("%1 (%2%)").arg(b.name()).arg(proximity));
    }
    return r;
}

QStringList homeform::metrics() { return bluetoothdevice::metrics(); }

QAbstractOAuth::ModifyParametersFunction
homeform::buildModifyParametersFunction(const QUrl &clientIdentifier, const QUrl &clientIdentifierSharedKey) {
    return [clientIdentifier, clientIdentifierSharedKey](QAbstractOAuth::Stage stage, QVariantMap *parameters) {
        if (stage == QAbstractOAuth::Stage::RequestingAuthorization) {
            parameters->insert(QStringLiteral("responseType"), QStringLiteral("code")); /* Request refresh token*/
            parameters->insert(QStringLiteral("approval_prompt"),
                               QStringLiteral("force")); /* force user check scope again */
            QByteArray code = parameters->value(QStringLiteral("code")).toByteArray();
            // DON'T TOUCH THIS LINE, THANKS Roberto Viola
            (*parameters)[QStringLiteral("code")] = QUrl::fromPercentEncoding(code); // NOTE: Old code replaced by
        }
        if (stage == QAbstractOAuth::Stage::RefreshingAccessToken) {
            parameters->insert(QStringLiteral("client_id"), clientIdentifier);
            parameters->insert(QStringLiteral("client_secret"), clientIdentifierSharedKey);
        }
    };
}

void homeform::strava_refreshtoken() {

    QSettings settings;
    // QUrlQuery params; //NOTE: clazy-unuse-non-tirial-variable

    if (settings.value(QZSettings::strava_refreshtoken).toString().isEmpty()) {

        strava_connect();
        return;
    }

    QNetworkRequest request(QUrl(QStringLiteral("https://www.strava.com/oauth/token?")));
    request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");

    // set params
    QString data;
    data += QStringLiteral("client_id=" STRAVA_CLIENT_ID_S);
#ifdef STRAVA_SECRET_KEY
    data += "&client_secret=";
    data += STRINGIFY(STRAVA_SECRET_KEY);
#endif
    data += QStringLiteral("&refresh_token=") + settings.value(QZSettings::strava_refreshtoken).toString();
    data += QStringLiteral("&grant_type=refresh_token");

    // make request
    if (manager) {

        delete manager;
        manager = nullptr;
    }
    manager = new QNetworkAccessManager(this);
    QNetworkReply *reply = manager->post(request, data.toLatin1());

    // blocking request
    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    qDebug() << QStringLiteral("HTTP response code: ") << statusCode;

    // oops, no dice
    if (reply->error() != 0) {
        qDebug() << QStringLiteral("Got error") << qUtf8Printable(reply->errorString());
        setToastRequested(QObject::tr("Strava Auth Failed!"));
        return;
    }

    // lets extract the access token, and possibly a new refresh token
    QByteArray r = reply->readAll();
    // the body has the access and refresh tokens; users may attach logs to public issues
    qDebug() << QStringLiteral("Got response:") << r.size() << QStringLiteral("bytes");

    QJsonParseError parseError;
    QJsonDocument document = QJsonDocument::fromJson(r, &parseError);

    // failed to parse result !?
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << tr("JSON parser error") << parseError.errorString();
    }

    QString access_token = document[QStringLiteral("access_token")].toString();
    QString refresh_token = document[QStringLiteral("refresh_token")].toString();

    settings.setValue(QZSettings::strava_accesstoken, access_token);
    settings.setValue(QZSettings::strava_refreshtoken, refresh_token);
    settings.setValue(QZSettings::strava_lastrefresh, QDateTime::currentDateTime());

    setToastRequested(QObject::tr("Strava Login OK!"));
}

bool homeform::strava_upload_file(const QByteArray &data, const QString &remotename) {

    strava_refreshtoken();

    QSettings settings;
    QString token = settings.value(QZSettings::strava_accesstoken).toString();

    qDebug() << "File size to upload:" << data.size() << "bytes";
    qDebug() << "Remote filename:" << remotename;

    // The V3 API doc said "https://api.strava.com" but it is not working yet
    QUrl url = QUrl(QStringLiteral("https://www.strava.com/api/v3/uploads"));
    QNetworkRequest request = QNetworkRequest(url);

    // QString boundary = QString::number(qrand() * (90000000000) / (RAND_MAX + 1) + 10000000000, 16);
    QString boundary = QVariant(QRandomGenerator::global()->generate()).toString() +
                       QVariant(QRandomGenerator::global()->generate()).toString() +
                       QVariant(QRandomGenerator::global()->generate()).toString(); // NOTE: qrand is deprecated

    // MULTIPART *****************

    QHttpMultiPart *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    multiPart->setBoundary(boundary.toLatin1());

    QHttpPart accessTokenPart;
    accessTokenPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                              QVariant(QStringLiteral("form-data; name=\"access_token\"")));
    accessTokenPart.setBody(token.toLatin1());
    multiPart->append(accessTokenPart);

    QHttpPart activityNamePart;
    activityNamePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                               QVariant(QStringLiteral("form-data; name=\"name\"")));

    QString prefix = QStringLiteral("");
    if (settings.value(QZSettings::strava_date_prefix, QZSettings::default_strava_date_prefix).toBool())
        prefix = " " + QDate::currentDate().toString(Qt::TextDate);

    // use metadata config if the user selected it
    QString activityName =
        QStringLiteral(" ") + settings.value(QZSettings::strava_suffix, QZSettings::default_strava_suffix).toString();
    if (!stravaPelotonActivityName.isEmpty()) {
        activityName = stravaPelotonActivityName + QStringLiteral(" - ") + stravaPelotonInstructorName + activityName;
        if (pelotonHandler &&
            settings.value(QZSettings::peloton_description_link, QZSettings::default_peloton_description_link).toBool())
            activityDescription =
                QStringLiteral("https://members.onepeloton.com/classes/cycling?modal=classDetailsModal&classId=") +
                pelotonHandler->current_ride_id;
    } else {
        QString activityLabel = QStringLiteral("Ride");
        if (bluetoothManager && bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                activityLabel = QStringLiteral("Run");
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                activityLabel = QStringLiteral("Row");
            }
        } else {
            activityLabel = uploadActivityLabelFromFitFile(remotename);
        }
        activityName = prefix + activityLabel + activityName;
    }
    activityNamePart.setHeader(QNetworkRequest::ContentTypeHeader,
                               QVariant(QStringLiteral("text/plain;charset=utf-8")));
    activityNamePart.setBody(activityName.toUtf8());
    if (activityName != QLatin1String("")) {
        multiPart->append(activityNamePart);
    }

    QHttpPart activityDescriptionPart;
    activityDescriptionPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                                      QVariant(QStringLiteral("form-data; name=\"description\"")));
    activityDescriptionPart.setHeader(QNetworkRequest::ContentTypeHeader,
                                      QVariant(QStringLiteral("text/plain;charset=utf-8")));
    activityDescriptionPart.setBody(activityDescription.toUtf8());
    if (activityDescription != QLatin1String("")) {
        multiPart->append(activityDescriptionPart);
    }

    // upload file data
    QString filename = QFileInfo(remotename).baseName();

    QHttpPart dataTypePart;
    dataTypePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                           QVariant(QStringLiteral("form-data; name=\"data_type\"")));
    dataTypePart.setBody("fit");
    multiPart->append(dataTypePart);

    QHttpPart externalIdPart;
    externalIdPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                             QVariant(QStringLiteral("form-data; name=\"external_id\"")));
    externalIdPart.setBody(filename.toUtf8());
    multiPart->append(externalIdPart);

    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QStringLiteral("application/octet-stream")));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"") + remotename +
                                QStringLiteral("\"; type=\"application/octet-stream\"")));
    filePart.setBody(data);
    multiPart->append(filePart);

    // this must be performed asynchronously and call made
    // to notifyWriteCompleted(QString remotename, QString message) when done
    if (manager) {

        delete manager;
        manager = 0;
    }
    manager = new QNetworkAccessManager(this);
    replyStrava = manager->post(request, multiPart);

   connect(replyStrava, &QNetworkReply::uploadProgress,
            [](qint64 bytesSent, qint64 bytesTotal) {
                qDebug() << "Upload progress:" << bytesSent << "/" << bytesTotal;
            });    

    // catch finished signal
    connect(replyStrava, &QNetworkReply::finished, this, &homeform::writeFileCompleted);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 13, 0))
    connect(replyStrava, &QNetworkReply::errorOccurred, this, &homeform::errorOccurredUploadStrava);
#endif
    return true;
}

void homeform::errorOccurredUploadStrava(QNetworkReply::NetworkError code) {
    qDebug() << "Strava upload error details:";
    qDebug() << "Error code:" << code;
    if(replyStrava) {
        qDebug() << "Error string:" << replyStrava->errorString();
        qDebug() << "HTTP status code:" << replyStrava->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        QByteArray errorData = replyStrava->readAll();
        qDebug() << "Error response body:" << QString(errorData);
        
        QJsonDocument jsonResponse = QJsonDocument::fromJson(errorData);
        if (!jsonResponse.isNull()) {
            qDebug() << "JSON error message:" << jsonResponse.toJson();
        }
        
        setToastUntilTapped(QObject::tr("Strava Upload Failed: %1").arg(replyStrava->errorString()));        
    } else {
        setToastUntilTapped(QObject::tr("Strava Upload Failed"));
    }
}

void homeform::writeFileCompleted() {
    qDebug() << QStringLiteral("strava upload completed!");

    QNetworkReply *reply = static_cast<QNetworkReply *>(QObject::sender());

    QString response = reply->readAll();
    // QString uploadError = QStringLiteral("invalid response or parser error");
    // NOTE: clazy-unused-non-trivial-variable

    qDebug() << "reply:" << response;

    // finished comes after an error too, errorOccurredUploadStrava() has told it
    if (reply->error() != QNetworkReply::NoError)
        return;

    setToastRequested(QObject::tr("Strava Upload Completed!"));
}

void homeform::onStravaGranted() {

    stravaAuthWebVisible = false;
    stravaWebVisibleChanged(stravaAuthWebVisible);
    QSettings settings;
    settings.setValue(QZSettings::strava_accesstoken, strava->token());
    settings.setValue(QZSettings::strava_refreshtoken, strava->refreshToken());
    settings.setValue(QZSettings::strava_lastrefresh, QDateTime::currentDateTime());
    qDebug() << QStringLiteral("strava authenticated successfully");
    strava_refreshtoken();
    setGeneralPopupVisible(true);
}

void homeform::onStravaAuthorizeWithBrowser(const QUrl &url) {

    // ui->textBrowser->append(tr("Open with browser:") + url.toString());
    QSettings settings;
    bool strava_auth_external_webbrowser =
        settings.value(QZSettings::strava_auth_external_webbrowser, QZSettings::default_strava_auth_external_webbrowser)
            .toBool();
#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS))
    strava_auth_external_webbrowser = true;
#endif
    stravaAuthUrl = url.toString();
    emit stravaAuthUrlChanged(stravaAuthUrl);

    if (strava_auth_external_webbrowser)
        QDesktopServices::openUrl(url);
    else {
        stravaAuthWebVisible = true;
        stravaWebVisibleChanged(stravaAuthWebVisible);
    }
}

void homeform::replyDataReceived(const QByteArray &v) {

    // The OAuth body contains access and refresh tokens; avoid logging it.
    if (v.contains("_token"))
        qDebug() << QStringLiteral("Strava reply received:") << v.size() << QStringLiteral("bytes");
    else
        qDebug() << v;

    QByteArray data;
    QSettings settings;
    QString s(v);
    QJsonDocument jsonResponse = QJsonDocument::fromJson(s.toUtf8());
    settings.setValue(QZSettings::strava_accesstoken, jsonResponse[QStringLiteral("access_token")]);
    settings.setValue(QZSettings::strava_refreshtoken, jsonResponse[QStringLiteral("refresh_token")]);
    settings.setValue(QZSettings::strava_expires, jsonResponse[QStringLiteral("expires_at")]);

    qDebug() << "Strava tokens received successfully, expires at:" << jsonResponse[QStringLiteral("expires_at")];

    QString urlstr = QStringLiteral("https://www.strava.com/oauth/token?");
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("client_id"), QStringLiteral(STRAVA_CLIENT_ID_S));
#ifdef STRAVA_SECRET_KEY
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
    params.addQueryItem("client_secret", STRINGIFY(STRAVA_SECRET_KEY));
#endif

    params.addQueryItem(QStringLiteral("code"), strava_code);
    data.append(params.query(QUrl::FullyEncoded).toUtf8());

    // trade-in the temporary access code retrieved by the Call-Back URL for the finale token
    QUrl url = QUrl(urlstr);

    QNetworkRequest request = QNetworkRequest(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));

    // now get the final token - but ignore errors
    if (manager) {

        delete manager;
        manager = 0;
    }
    manager = new QNetworkAccessManager(this);
    // connect(manager, SIGNAL(sslErrors(QNetworkReply*, const QList<QSslError> & )), this,
    // SLOT(onSslErrors(QNetworkReply*, const QList<QSslError> & ))); connect(manager,
    // SIGNAL(finished(QNetworkReply*)), this, SLOT(networkRequestFinished(QNetworkReply*)));
    manager->post(request, data);
}

void homeform::onSslErrors(QNetworkReply *reply, const QList<QSslError> &error) {

    reply->ignoreSslErrors();
    qDebug() << QStringLiteral("homeform::onSslErrors") << error;
}

void homeform::networkRequestFinished(QNetworkReply *reply) {

    QSettings settings;

    // we can handle SSL handshake errors, if we got here then some kind of protocol was agreed
    if (reply->error() == QNetworkReply::NoError || reply->error() == QNetworkReply::SslHandshakeFailedError) {

        QByteArray payload = reply->readAll(); // JSON
        QString refresh_token;
        QString access_token;

        // parse the response and extract the tokens, pretty much the same for all services
        // although polar choose to also pass a user id, which is needed for future calls
        QJsonParseError parseError;
        QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error == QJsonParseError::NoError) {
            refresh_token = document[QStringLiteral("refresh_token")].toString();
            access_token = document[QStringLiteral("access_token")].toString();
        }

        settings.setValue(QZSettings::strava_accesstoken, access_token);
        settings.setValue(QZSettings::strava_refreshtoken, refresh_token);
        settings.setValue(QZSettings::strava_lastrefresh, QDateTime::currentDateTime());

        qDebug() << "Strava tokens refreshed successfully";

    } else {

        // general error getting response
        QString error =
            QString(tr("Error retrieving access token, %1 (%2)")).arg(reply->errorString()).arg(reply->error());
        qDebug() << error << reply->url() << reply->readAll();
    }
}

void homeform::callbackReceived(const QVariantMap &values) {
    qDebug() << QStringLiteral("homeform::callbackReceived") << values;
    if (!values.value(QZSettings::code).toString().isEmpty()) {
        strava_code = values.value(QZSettings::code).toString();

        qDebug() << strava_code;
    }
}

QOAuth2AuthorizationCodeFlow *homeform::strava_connect() {
    if (manager) {

        delete manager;
        manager = nullptr;
    }
    if (strava) {

        delete strava;
        strava = nullptr;
    }
    if (stravaReplyHandler) {

        delete stravaReplyHandler;
        stravaReplyHandler = nullptr;
    }
    manager = new QNetworkAccessManager(this);
    OAuth2Parameter parameter;
    strava = new QOAuth2AuthorizationCodeFlow(manager, this);
    strava->setScope(QStringLiteral("activity:read_all,activity:write"));
    strava->setClientIdentifier(QStringLiteral(STRAVA_CLIENT_ID_S));
    strava->setAuthorizationUrl(QUrl(QStringLiteral("https://www.strava.com/oauth/authorize")));
    strava->setAccessTokenUrl(QUrl(QStringLiteral("https://www.strava.com/oauth/token")));
#ifdef STRAVA_SECRET_KEY
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
    strava->setClientIdentifierSharedKey(STRINGIFY(STRAVA_SECRET_KEY));
#elif defined(WIN32)
#pragma message("DEFINE STRAVA_SECRET_KEY!!!")
#else
#pragma message "DEFINE STRAVA_SECRET_KEY!!!"
#endif
    strava->setModifyParametersFunction(
        buildModifyParametersFunction(QUrl(QLatin1String("")), QUrl(QLatin1String(""))));
    stravaReplyHandler = new QOAuthHttpServerReplyHandler(QHostAddress(QStringLiteral("127.0.0.1")), 8091, this);
    connect(stravaReplyHandler, &QOAuthHttpServerReplyHandler::replyDataReceived, this, &homeform::replyDataReceived);
    connect(stravaReplyHandler, &QOAuthHttpServerReplyHandler::callbackReceived, this, &homeform::callbackReceived);

    strava->setReplyHandler(stravaReplyHandler);

    return strava;
}

void homeform::strava_connect_clicked() {
    QLoggingCategory::setFilterRules(QStringLiteral("qt.networkauth.*=true"));

    strava_connect();
    connect(strava, &QOAuth2AuthorizationCodeFlow::authorizeWithBrowser, this, &homeform::onStravaAuthorizeWithBrowser);
    connect(strava, &QOAuth2AuthorizationCodeFlow::granted, this, &homeform::onStravaGranted);

    strava->grant();
    // qDebug() <<
    // QAbstractOAuth2::post("https://www.strava.com/oauth/authorize?client_id=7976&scope=activity:read_all,activity:write&redirect_uri=http://127.0.0.1&response_type=code&approval_prompt=force");
}

void homeform::garmin_connect_login() {
    qDebug() << "Garmin Connect login requested";

    QSettings settings;
    QString email = settings.value(QZSettings::garmin_email, QZSettings::default_garmin_email).toString();
    QString password = settings.value(QZSettings::garmin_password, QZSettings::default_garmin_password).toString();

    if (email.isEmpty() || password.isEmpty()) {
        setToastRequested(QObject::tr("Garmin credentials not configured. Please set email and password in settings."));
        return;
    }

    // Initialize GarminConnect if not already done
    if (!garminConnect) {
        garminConnect = new GarminConnect(this);

        // Connect signals
        connect(garminConnect, &GarminConnect::authenticated, this, [this]() {
            setToastRequested(QObject::tr("Garmin Connect: Authentication successful!"));
            garminConnect->checkFtpUpdates();
        });

        connect(garminConnect, &GarminConnect::authenticationFailed, this, [this](const QString &error) {
            setToastRequested(QObject::tr("Garmin Connect Login Failed: %1").arg(error));
        });

        connect(garminConnect, &GarminConnect::uploadSucceeded, this, [this]() {
            setToastRequested(QObject::tr("Garmin Connect: Upload successful!"));
        });

        connect(garminConnect, &GarminConnect::uploadFailed, this, [this](const QString &error) {
            setToastUntilTapped(QObject::tr("Garmin Connect Upload Failed: %1").arg(error));
        });

        connect(garminConnect, &GarminConnect::mfaRequired, this, [this]() {
            qDebug() << "Garmin Connect: MFA code required - showing dialog";
            setGarminMfaRequested(true);
        });

        connect(garminConnect, &GarminConnect::workoutDownloaded, this,
                [this](const QString &filename, const QString &workoutName) {
                    setToastRequested(QObject::tr("Garmin workout saved: %1").arg(workoutName));
                    QString workoutDate;
                    const QString baseName = QFileInfo(filename).completeBaseName();
                    const int separatorPos = baseName.indexOf(QStringLiteral(" - "));
                    if (separatorPos > 0) {
                        const QString candidateDate = baseName.left(separatorPos).trimmed();
                        static const QRegularExpression isoDatePattern(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
                        if (isoDatePattern.match(candidateDate).hasMatch()) {
                            workoutDate = candidateDate;
                        }
                    }

                    m_pendingGarminWorkoutPromptFiles.append(filename);
                    m_pendingGarminWorkoutPromptNames.append(workoutName);
                    m_pendingGarminWorkoutPromptDates.append(workoutDate);
                    showNextGarminWorkoutPrompt();
                });

        connect(garminConnect, &GarminConnect::workoutDownloadFailed, this,
                [this](const QString &error) {
                    qDebug() << "Garmin: Workout download failed:" << error;
                });

        connect(garminConnect, &GarminConnect::ftpValuesAvailable, this,
                [this](int cyclingFtp, const QString &cyclingCreateTime,
                       int runningFtp, const QString &runningCreateTime) {
                    handleGarminFtpValues(cyclingFtp, cyclingCreateTime, runningFtp, runningCreateTime);
                });
    }

    // Always try to refresh token on startup for maximum token freshness
    // tryRefreshToken() handles all cases: valid tokens, expired access_token, etc.
    if (garminConnect->tryRefreshToken()) {
        qDebug() << "Garmin Connect: Token refresh successful, authenticated";
        setToastRequested(QObject::tr("Garmin Connect: Authenticated!"));
        emit garminConnect->authenticated();
        return;
    }

    // If already authenticated (refresh was skipped or not needed)
    if (garminConnect->isAuthenticated()) {
        qDebug() << "Garmin Connect: Already authenticated";
        setToastRequested(QObject::tr("Garmin Connect: Authenticated!"));
        emit garminConnect->authenticated();
        return;
    }

    // Full login required (no valid tokens available)
    qDebug() << "Garmin Connect: No valid tokens, performing full login";
    bool success = garminConnect->login(email, password);
    if (!success) {
        qDebug() << "Garmin login failed:" << garminConnect->lastError();
        // Only show error toast if it's not MFA required (MFA has its own dialog)
        if (!garminConnect->lastError().contains("MFA", Qt::CaseInsensitive)) {
            setToastRequested(QObject::tr("Garmin Connect: Login failed - %1").arg(garminConnect->lastError()));
        }
    }
}

void homeform::garmin_submit_mfa_code(const QString &mfaCode) {
    qDebug() << "Garmin MFA code submission requested";

    if (!garminConnect) {
        setToastRequested(QObject::tr("Garmin Connect not initialized"));
        return;
    }

    if (mfaCode.isEmpty()) {
        setToastRequested(QObject::tr("Please enter a valid MFA code"));
        return;
    }

    // Close the MFA dialog
    setGarminMfaRequested(false);

    // Submit MFA code to continue authentication (no need to restart login flow)
    // Note: This is async - results will be signaled via authenticated() or authenticationFailed()
    setToastRequested(QObject::tr("Submitting MFA code..."));
    garminConnect->submitMfaCode(mfaCode);
}

void homeform::garmin_connect_logout() {
    qDebug() << "Garmin Connect logout requested";

    if (garminConnect) {
        garminConnect->logout();
        qDebug() << "Garmin Connect: Logged out and tokens cleared";
    }
}

void homeform::showNextGarminWorkoutPrompt() {
    if (m_garminWorkoutPromptRequested || m_pendingGarminWorkoutPromptFiles.isEmpty()) {
        return;
    }

    m_garminWorkoutPromptFile = m_pendingGarminWorkoutPromptFiles.takeFirst();
    m_garminWorkoutPromptName = m_pendingGarminWorkoutPromptNames.isEmpty()
                                    ? QStringLiteral("Workout")
                                    : m_pendingGarminWorkoutPromptNames.takeFirst();
    m_garminWorkoutPromptDate = m_pendingGarminWorkoutPromptDates.isEmpty()
                                    ? QString()
                                    : m_pendingGarminWorkoutPromptDates.takeFirst();

    emit garminWorkoutPromptNameChanged(m_garminWorkoutPromptName);
    emit garminWorkoutPromptDateChanged(m_garminWorkoutPromptDate);
    setGarminWorkoutPromptRequested(true);
}

void homeform::garmin_start_downloaded_workout() {
    const QString workoutFile = m_garminWorkoutPromptFile;
    const QString workoutName = m_garminWorkoutPromptName;
    m_garminWorkoutPromptFile.clear();
    m_garminWorkoutPromptName.clear();
    m_garminWorkoutPromptDate.clear();
    emit garminWorkoutPromptNameChanged(m_garminWorkoutPromptName);
    emit garminWorkoutPromptDateChanged(m_garminWorkoutPromptDate);
    setGarminWorkoutPromptRequested(false);
    showNextGarminWorkoutPrompt();

    if (workoutFile.isEmpty()) {
        setToastRequested(QObject::tr("No Garmin workout file available"));
        return;
    }

    if (!startTrainingProgramFromFile(workoutFile)) {
        setToastRequested(QObject::tr("Failed to load Garmin workout: %1").arg(workoutName));
        return;
    }

    trainprogram_autostart_requested();
    setToastRequested(QObject::tr("Starting Garmin workout: %1").arg(workoutName));
}

void homeform::garmin_dismiss_downloaded_workout_prompt() {
    m_garminWorkoutPromptFile.clear();
    m_garminWorkoutPromptName.clear();
    m_garminWorkoutPromptDate.clear();
    emit garminWorkoutPromptNameChanged(m_garminWorkoutPromptName);
    emit garminWorkoutPromptDateChanged(m_garminWorkoutPromptDate);
    setGarminWorkoutPromptRequested(false);
    showNextGarminWorkoutPrompt();
}

void homeform::handleGarminFtpValues(int cyclingFtp, const QString &cyclingCreateTime,
                                     int runningFtp, const QString &runningCreateTime) {
    if (m_garminFtpPromptRequested) {
        return;
    }

    QSettings settings;
    QStringList updates;

    m_pendingGarminCyclingFtp = 0;
    m_pendingGarminRunningFtp = 0;
    m_pendingGarminCyclingFtpCreateTime.clear();
    m_pendingGarminRunningFtpCreateTime.clear();

    const int currentCyclingFtp =
        qRound(settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble());
    const QString seenCyclingCreateTime =
        settings.value(QZSettings::garmin_last_seen_cycling_ftp_create_time,
                       QZSettings::default_garmin_last_seen_cycling_ftp_create_time).toString();
    if (cyclingFtp > 0 && cyclingFtp != currentCyclingFtp &&
        !cyclingCreateTime.isEmpty() && cyclingCreateTime != seenCyclingCreateTime) {
        m_pendingGarminCyclingFtp = cyclingFtp;
        m_pendingGarminCyclingFtpCreateTime = cyclingCreateTime;
        updates << QObject::tr("Cycling FTP: %1 -> %2 W").arg(currentCyclingFtp).arg(cyclingFtp);
    }

    const int currentRunningFtp =
        qRound(settings.value(QZSettings::ftp_run, QZSettings::default_ftp_run).toDouble());
    const QString seenRunningCreateTime =
        settings.value(QZSettings::garmin_last_seen_running_ftp_create_time,
                       QZSettings::default_garmin_last_seen_running_ftp_create_time).toString();
    if (runningFtp > 0 && runningFtp != currentRunningFtp &&
        !runningCreateTime.isEmpty() && runningCreateTime != seenRunningCreateTime) {
        m_pendingGarminRunningFtp = runningFtp;
        m_pendingGarminRunningFtpCreateTime = runningCreateTime;
        updates << QObject::tr("Running FTP: %1 -> %2 W").arg(currentRunningFtp).arg(runningFtp);
    }

    if (updates.isEmpty()) {
        return;
    }

    m_garminFtpPromptMessage =
        QObject::tr("Garmin Connect has newer FTP values:\n\n%1\n\nDo you want to update QZ settings?")
            .arg(updates.join(QStringLiteral("\n")));
    emit garminFtpPromptMessageChanged(m_garminFtpPromptMessage);
    setGarminFtpPromptRequested(true);
}

void homeform::markPendingGarminFtpSeen() {
    QSettings settings;
    if (!m_pendingGarminCyclingFtpCreateTime.isEmpty()) {
        settings.setValue(QZSettings::garmin_last_seen_cycling_ftp_create_time,
                          m_pendingGarminCyclingFtpCreateTime);
    }
    if (!m_pendingGarminRunningFtpCreateTime.isEmpty()) {
        settings.setValue(QZSettings::garmin_last_seen_running_ftp_create_time,
                          m_pendingGarminRunningFtpCreateTime);
    }
}

void homeform::garmin_accept_ftp_update() {
    QSettings settings;
    QStringList updated;

    if (m_pendingGarminCyclingFtp > 0) {
        settings.setValue(QZSettings::ftp, m_pendingGarminCyclingFtp);
        updated << QObject::tr("cycling FTP");
    }
    if (m_pendingGarminRunningFtp > 0) {
        settings.setValue(QZSettings::ftp_run, m_pendingGarminRunningFtp);
        updated << QObject::tr("running FTP");
    }

    markPendingGarminFtpSeen();
    m_pendingGarminCyclingFtp = 0;
    m_pendingGarminRunningFtp = 0;
    m_pendingGarminCyclingFtpCreateTime.clear();
    m_pendingGarminRunningFtpCreateTime.clear();
    m_garminFtpPromptMessage.clear();
    emit garminFtpPromptMessageChanged(m_garminFtpPromptMessage);
    setGarminFtpPromptRequested(false);

    if (!updated.isEmpty()) {
        setToastRequested(QObject::tr("Updated Garmin %1").arg(updated.join(QObject::tr(" and "))));
    }
}

void homeform::garmin_dismiss_ftp_update() {
    markPendingGarminFtpSeen();
    m_pendingGarminCyclingFtp = 0;
    m_pendingGarminRunningFtp = 0;
    m_pendingGarminCyclingFtpCreateTime.clear();
    m_pendingGarminRunningFtpCreateTime.clear();
    m_garminFtpPromptMessage.clear();
    emit garminFtpPromptMessageChanged(m_garminFtpPromptMessage);
    setGarminFtpPromptRequested(false);
}

void homeform::echelon_switch_to_classic_bridge() {
    setEchelonBridgeSwitchPromptRequested(false);

    if (!bluetoothManager || !bluetoothManager->device()) {
        setToastRequested(QObject::tr("No active Echelon device found"));
        return;
    }

    if (auto *echelonBike = dynamic_cast<echelonconnectsport *>(bluetoothManager->device())) {
        echelonBike->switchToClassicVirtualBikeBridge();
        return;
    }

    if (auto *testBike = dynamic_cast<fakebike *>(bluetoothManager->device())) {
        testBike->switchToClassicVirtualBikeBridge();
        return;
    }

    setToastRequested(QObject::tr("The connected device is neither an Echelon Connect Sport nor a fakebike"));
}

void homeform::echelon_dismiss_bridge_switch_prompt() {
    setEchelonBridgeSwitchPromptRequested(false);
}

void homeform::echelon_enable_virtual_bridge() {
    setEchelonEnablePromptRequested(false);

    if (!bluetoothManager || !bluetoothManager->device()) {
        setToastRequested(QObject::tr("No active Echelon device found"));
        return;
    }

    if (auto *echelonBike = dynamic_cast<echelonconnectsport *>(bluetoothManager->device())) {
        echelonBike->enableVirtualEchelonBridge();
        return;
    }

    setToastRequested(QObject::tr("The connected device is not an Echelon Connect Sport"));
}

void homeform::echelon_dismiss_enable_prompt() {
    setEchelonEnablePromptRequested(false);
}

void homeform::backgroundNetworkLost() {
#ifdef Q_OS_ANDROID
    QSettings settings;
    if (settings.value(QZSettings::android_notification_v2, QZSettings::default_android_notification_v2).toBool() ||
        settings.value(QZSettings::android_notification_prompt_disabled,
                       QZSettings::default_android_notification_prompt_disabled)
            .toBool()) {
        return;
    }
    qDebug() << "backgroundNetworkLost: Android notification prompt on resume";
    if (QGuiApplication::applicationState() == Qt::ApplicationActive) {
        setAndroidNotificationPromptRequested(true);
    } else {
        m_androidNotificationPromptPending = true;
    }
#endif
}

void homeform::android_notification_prompt_enable() {
    setAndroidNotificationPromptRequested(false);
#ifdef Q_OS_ANDROID
    QSettings settings;
    settings.setValue(QZSettings::android_notification_v2, true);
    android_notification_apply(true);
    setToastRequested(QObject::tr("Android notification enabled"));
#endif
}

void homeform::android_notification_apply(bool enabled) {
#ifdef Q_OS_ANDROID
    if (enabled) {
        // same call bluetooth.cpp makes at startup: QZ is in the foreground now, so the service can
        // start right away and the running workout doesn't need a restart
        //: Android notification: title shown while QZ works in the background.
        QAndroidJniObject javaNotification = QAndroidJniObject::fromString(tr("QZ is running"));
        QAndroidJniObject::callStaticMethod<void>(
            "org/cagnulen/qdomyoszwift/NotificationClient", "notify", "(Landroid/content/Context;Ljava/lang/String;)V",
            QtAndroid::androidContext().object(), javaNotification.object<jstring>());
    } else {
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/NotificationClient", "hide", "()V");
    }
#else
    Q_UNUSED(enabled);
#endif
}

// Android 16 and newer: the text of the Live Update chip for a metric of bluetoothdevice::metrics() - the number
// and a short unit, only the number when both do not fit in the 7 characters suggested for the chip text. The time
// metrics as "mm:ss" or "h:mm:ss"; no value (no heart rate sensor, speed 0) - the workout time. Never empty: without a
// text AOSP shows the stopwatch, but OxygenOS (Live Alerts) shows the notification title, cut
QString homeform::androidLiveUpdateChipText(bluetoothdevice *device, const QString &metric, bool miles) {
    const int chipLength = 7;
    const double unitConversion = miles ? 0.621371 : 1.0;
    auto timeText = [](const QTime &time) {
        return time.toString(time.hour() > 0 ? QStringLiteral("h:mm:ss") : QStringLiteral("mm:ss"));
    };
    QString number;
    QString withUnit;
    if (metric == QLatin1String("Elapsed")) {
        number = timeText(device->elapsedTime());
    } else if (metric == QLatin1String("Moving Time")) {
        number = timeText(device->movingTime());
    } else if (metric == QLatin1String("Lap Elapsed")) {
        number = timeText(device->lapElapsedTime());
    } else if (metric == QLatin1String("Date Time")) {
        number = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    } else if (metric == QLatin1String("Heart Rate")) {
        const double heart = device->currentHeart().value();
        if (heart > 0) {
            number = QString::number(heart, 'f', 0);
            withUnit = tr("%1 bpm").arg(number);
        }
    } else if (metric == QLatin1String("Watt") || metric == QLatin1String("AVG Watt")) {
        const double watts =
            metric == QLatin1String("Watt") ? device->wattsMetric().value() : device->wattsMetric().average();
        if (watts > 0) {
            number = QString::number(watts, 'f', 0);
            withUnit = tr("%1 W").arg(number);
        }
    } else if (metric == QLatin1String("Speed")) {
        const double speed = device->currentSpeed().value() * unitConversion;
        if (speed > 0) {
            number = QString::number(speed, 'f', 1);
            withUnit = miles ? tr("%1 mph").arg(number) : tr("%1 km/h").arg(number);
        }
    } else if (metric == QLatin1String("Odometer")) {
        const double distance = device->odometer() * unitConversion;
        if (distance > 0) {
            number = QString::number(distance, 'f', 2);
            withUnit = miles ? tr("%1 mi").arg(number) : tr("%1 km").arg(number);
        }
    } else if (metric == QLatin1String("Pace")) {
        if (device->currentSpeed().value() > 0) {
            const QTime pace = device->currentPace();
            number = pace.toString(pace.hour() > 0 ? QStringLiteral("h:mm:ss") : QStringLiteral("m:ss"));
        }
    } else {
        // the rest as their tiles show them (filled for each kind of machine by update(), a second behind): the
        // machine's own value (metricValueForSetting() is 0 for most of them on a treadmill or a rower)
        DataObject *tile = nullptr;
        if (metric == QLatin1String("Inclination"))
            tile = inclination;
        else if (metric == QLatin1String("Cadence"))
            tile = cadence;
        else if (metric == QLatin1String("Elevation"))
            tile = elevation;
        else if (metric == QLatin1String("Calories"))
            tile = calories;
        else if (metric == QLatin1String("Resistance"))
            tile = resistance;
        else if (metric == QLatin1String("Weight Loss"))
            tile = weightLoss;
        else if (metric == QLatin1String("FTP"))
            tile = ftp;
        else if (metric == QLatin1String("Fan"))
            tile = fan;
        else if (metric == QLatin1String("Jouls"))
            tile = jouls;
        else if (metric == QLatin1String("Peloton Offset"))
            tile = peloton_offset;
        else if (metric == QLatin1String("Peloton Resistance"))
            tile = peloton_resistance;
        else if (metric == QLatin1String("Target Resistance"))
            tile = target_resistance;
        else if (metric == QLatin1String("Target Peloton Resistance"))
            tile = target_peloton_resistance;
        else if (metric == QLatin1String("Target Cadence"))
            tile = target_cadence;
        else if (metric == QLatin1String("Target Power"))
            tile = target_power;
        else if (metric == QLatin1String("Gear"))
            tile = gears;
        else if (metric == QLatin1String("Watt/Kg"))
            tile = wattKg;
        if (tile) {
            // the tile text, its number the part before the first space ("12 sec."); 0 or no number - no value
            const QString text = tile->value().trimmed();
            const int space = text.indexOf(QLatin1Char(' '));
            const QString first = space > 0 ? text.left(space) : text;
            bool isNumber = false;
            const double value = first.toDouble(&isNumber);
            if (isNumber && value != 0) {
                number = first;
                withUnit = text;
            }
        }
    }
    if (!withUnit.isEmpty() && withUnit.length() <= chipLength)
        return withUnit;
    if (number.isEmpty())
        return timeText(device->elapsedTime());
    return number;
}

void homeform::updateAndroidNotification(QSettings &settings) {
#ifdef Q_OS_ANDROID
    if (!settings.value(QZSettings::android_notification_v2, QZSettings::default_android_notification_v2).toBool())
        return;
    // the live line replaces "QZ is running" only while a machine is known; when it goes away, the plain title
    // comes back instead of the last values
    bluetoothdevice *device = bluetoothManager ? bluetoothManager->device() : nullptr;
    if (!device) {
        if (!androidNotificationLastTitle.isEmpty()) {
            androidNotificationLastTitle.clear();
            androidNotificationLastText.clear();
            androidNotificationLastChip.clear();
            //: Android notification: title shown while QZ works in the background.
            QAndroidJniObject javaTitle = QAndroidJniObject::fromString(tr("QZ is running"));
            // no machine, no workout: no Live Update chip (null)
            QAndroidJniObject::callStaticMethod<void>(
                "org/cagnulen/qdomyoszwift/NotificationClient", "update",
                "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;JZLjava/lang/String;)V",
                QtAndroid::androidContext().object(), javaTitle.object<jstring>(), javaTitle.object<jstring>(),
                static_cast<jlong>(0), static_cast<jboolean>(false), static_cast<jstring>(nullptr));
        }
        return;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const QTime elapsedTime = device->elapsedTime();
    const int elapsedSeconds = QTime(0, 0).secsTo(elapsedTime);
    if (elapsedSeconds != androidNotificationElapsedSeen) {
        androidNotificationElapsedSeen = elapsedSeconds;
        androidNotificationElapsedChanged = now;
    }

    // called every second by update(); the values are enough every other second
    if (androidNotificationLastPost.isValid() && androidNotificationLastPost.msecsTo(now) < 1900)
        return;

    // the workout time can stand still while the workout goes on (speed 0 without continuous_moving, the
    // machine went silent): the system stopwatch would run on, so then the title shows the time instead
    const bool clockRuns = !paused && !stopped && androidNotificationElapsedChanged.isValid() &&
                           androidNotificationElapsedChanged.msecsTo(now) < 3000;
    const QString separator = QStringLiteral(" ") + QChar(0x00B7) + QStringLiteral(" ");
    QString name = device->bluetoothDevice.name().trimmed();
    if (name.isEmpty())
        name = QStringLiteral("QZ");
    QString title = name + separator;
    // stopped first: pause_on_start sets both paused and stopped before the first Start
    if (stopped) {
        //: Android notification: the workout is stopped (title: machine name, state, time)
        title += tr("stopped");
    } else if (paused) {
        //: Android notification: the workout is paused (title: machine name, state, time)
        title += tr("paused");
    } else {
        //: Android notification: the workout is going on (title: machine name, state; the system shows the time)
        title += tr("in progress");
    }
    if (!clockRuns)
        title += separator + elapsedTime.toString(elapsedTime.hour() > 0 ? QStringLiteral("h:mm:ss")
                                                                          : QStringLiteral("mm:ss"));

    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const double unitConversion = miles ? 0.621371 : 1.0;
    QStringList values;
    const BLUETOOTH_TYPE type = device->deviceType();
    const double watts = device->wattsMetric().value();
    // machines that measure power show it also at 0 (paused); a treadmill only when it reports power
    if (type == BIKE || type == ROWING || type == ELLIPTICAL || watts > 0) {
        //: Android notification: power, %1 is the number
        values << tr("%1 W").arg(QString::number(watts, 'f', 0));
    }
    const double heart = device->currentHeart().value();
    if (heart > 0) {
        //: Android notification: heart rate, %1 is the number
        values << tr("%1 bpm").arg(QString::number(heart, 'f', 0));
    }
    const double speed = device->currentSpeed().value() * unitConversion;
    if (speed > 0) {
        const QString speedText = QString::number(speed, 'f', 1);
        if (miles) {
            //: Android notification: speed in miles per hour, %1 is the number
            values << tr("%1 mph").arg(speedText);
        } else {
            //: Android notification: speed in kilometers per hour, %1 is the number
            values << tr("%1 km/h").arg(speedText);
        }
    }
    const QString distanceText = QString::number(device->odometer() * unitConversion, 'f', 2);
    if (miles) {
        //: Android notification: distance in miles, %1 is the number
        values << tr("%1 mi").arg(distanceText);
    } else {
        //: Android notification: distance in kilometers, %1 is the number
        values << tr("%1 km").arg(distanceText);
    }
    const QString text = values.join(separator);

    // Android 16 and newer: a Live Update chip in the status bar during a workout, not before Start or after Stop.
    // Its text: on pause the word, else the chosen metric, or the workout time without a value
    const bool liveUpdate = !stopped;
    QString chip;
    if (stopped || QtAndroid::androidSdkVersion() < 36) {
        // no chip text: nothing to compare - before Android 16 the chip does not exist, and a changing metric (the
        // workout time without a value) would repost the same notification every update
    } else if (paused) {
        //: Android 16 Live Update: the status bar chip while the workout is paused. At most 7 characters, else the
        //: chip shows only the icon
        chip = tr("Paused");
        if (chip.length() > 7)
            chip.clear();
    } else {
        // a treadmill has its own metric: its watts are only an estimate, so the distance by default
        const QString metric =
            device->deviceType() == TREADMILL
                ? settings
                      .value(QZSettings::android_live_update_chip_metric_treadmill,
                             QZSettings::default_android_live_update_chip_metric_treadmill)
                      .toString()
                : settings
                      .value(QZSettings::android_live_update_chip_metric,
                             QZSettings::default_android_live_update_chip_metric)
                      .toString();
        chip = androidLiveUpdateChipText(device, metric, miles);
    }

    // the stopwatch counts by itself, and a paused line does not change: post only when the text changes (the title
    // tells stopped from the workout, so it covers the chip coming and going)
    if (title == androidNotificationLastTitle && text == androidNotificationLastText &&
        chip == androidNotificationLastChip)
        return;
    androidNotificationLastPost = now;
    androidNotificationLastTitle = title;
    androidNotificationLastText = text;
    androidNotificationLastChip = chip;

    QAndroidJniObject javaTitle = QAndroidJniObject::fromString(title);
    QAndroidJniObject javaText = QAndroidJniObject::fromString(text);
    QAndroidJniObject javaChip = QAndroidJniObject::fromString(chip);
    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/NotificationClient", "update",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;JZLjava/lang/String;)V",
        QtAndroid::androidContext().object(), javaTitle.object<jstring>(), javaText.object<jstring>(),
        static_cast<jlong>(QTime(0, 0).msecsTo(elapsedTime)), static_cast<jboolean>(clockRuns),
        liveUpdate ? javaChip.object<jstring>() : static_cast<jstring>(nullptr));
#else
    Q_UNUSED(settings);
#endif
}

void homeform::android_notification_prompt_dismiss(bool dontAskAgain) {
    setAndroidNotificationPromptRequested(false);
    if (dontAskAgain) {
        QSettings settings;
        settings.setValue(QZSettings::android_notification_prompt_disabled, true);
    }
}

bool homeform::isStravaLoggedIn() {
    QSettings settings;
    return !settings.value(QZSettings::strava_accesstoken, QZSettings::default_strava_accesstoken).toString().isEmpty();
}

bool homeform::isGarminUploadConfigured() {
    QSettings settings;
    return settings.value(QZSettings::garmin_upload_enabled, QZSettings::default_garmin_upload_enabled).toBool() &&
           !settings.value(QZSettings::garmin_email, QZSettings::default_garmin_email).toString().isEmpty() &&
           !settings.value(QZSettings::garmin_password, QZSettings::default_garmin_password).toString().isEmpty();
}

bool homeform::isPelotonLoggedIn() {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id, QZSettings::default_peloton_current_user_id).toString();
    if (!userId.isEmpty()) {
        QString key = QStringLiteral("peloton_accesstoken_") + userId;
        if (!settings.value(key).toString().isEmpty())
            return true;
    }
    return !settings.value(QZSettings::peloton_accesstoken, QZSettings::default_peloton_accesstoken).toString().isEmpty();
}

bool homeform::isIntervalsICULoggedIn() {
    QSettings settings;
    return !settings.value(QZSettings::intervalsicu_accesstoken, QZSettings::default_intervalsicu_accesstoken).toString().isEmpty();
}

bool homeform::isIntervalsICUUploadConfigured() {
    QSettings settings;
    return settings.value(QZSettings::intervalsicu_upload_enabled, QZSettings::default_intervalsicu_upload_enabled).toBool() &&
           !settings.value(QZSettings::intervalsicu_accesstoken, QZSettings::default_intervalsicu_accesstoken).toString().isEmpty() &&
           !settings.value(QZSettings::intervalsicu_athlete_id, QZSettings::default_intervalsicu_athlete_id).toString().isEmpty();
}

void homeform::shareWorkoutFile(const QString &filePath) {
    qDebug() << "shareWorkoutFile" << filePath;
    const QString failed = tr("The FIT file of this workout could not be shared");
#if defined(Q_OS_ANDROID)
    // FitShare checks the file and says a failure with a toast of Android: the workout page is a
    // WebView, which covers the toast of QML there
    QAndroidJniObject jPath = QAndroidJniObject::fromString(filePath);
    QAndroidJniObject jTitle = QAndroidJniObject::fromString(tr("Share FIT file"));
    QAndroidJniObject jFailed = QAndroidJniObject::fromString(failed);
    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/FitShare", "share",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
        QtAndroid::androidContext().object(), jPath.object<jstring>(), jTitle.object<jstring>(),
        jFailed.object<jstring>());
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
#else
    if (filePath.isEmpty() || !QFile::exists(filePath)) {
        qDebug() << "shareWorkoutFile: no such file";
        setToastRequested(failed);
        return;
    }
#if defined(Q_OS_IOS)
#ifndef IO_UNDER_QT
    lockscreen::shareFile(filePath.toUtf8().constData());
#endif
#else
    // no share sheet on a computer: the folder of the file, to send it from there
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(filePath).absolutePath()));
#endif
#endif
}

bool homeform::workoutReplayAvailable() const {
    QSettings settings;
    return settings.value(QZSettings::applewatch_fakedevice, QZSettings::default_applewatch_fakedevice).toBool() ||
           settings.value(QZSettings::fakedevice_rower, QZSettings::default_fakedevice_rower).toBool();
}

void homeform::startWorkoutReplay(const QString &filePath) {
    // a continued workout waits for Start: the replay would go into it and keep all of it from the uploads
    if (m_resumeHeld) {
        setToastRequested(tr("Finish the continued workout first"));
        return;
    }
    // no snapshots during a replay: the last seconds of the workout before it are stored now
    if (!stopped)
        storeWorkoutSnapshot(Qt::QueuedConnection);

    bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
    WorkoutReplay::Kind expected = WorkoutReplay::KIND_NONE;
    if (qobject_cast<fakebike *>(dev))
        expected = WorkoutReplay::KIND_BIKE;
    else if (qobject_cast<fakerower *>(dev))
        expected = WorkoutReplay::KIND_ROWER;

    WorkoutReplay *replay = WorkoutReplay::instance();
    WorkoutReplay::Kind fileKind = WorkoutReplay::KIND_NONE;
    switch (replay->load(filePath, expected, &fileKind)) {
    case WorkoutReplay::UNREADABLE:
        setToastRequested(tr("The workout file could not be read"));
        return;
    case WorkoutReplay::WRONG_KIND:
        //: %1 is the name of a setting
        setToastRequested(tr("To replay this workout, turn on only \"%1\" of the fake devices and restart QZ")
                              .arg(fileKind == WorkoutReplay::KIND_ROWER
                                       ? QCoreApplication::translate("settings", "Fake Rower")
                                       : QCoreApplication::translate("settings", "Fake Device (Bike)")));
        return;
    case WorkoutReplay::LOADED:
        break;
    }
    //: %1 is the name and the length of a workout
    setToastRequested((paused || stopped ? tr("Replay ready: %1. Press Start") : tr("Replay started: %1"))
                          .arg(replay->summary()));
}

void homeform::replayFinished() {
    setToastRequested(tr("The replay is over, the workout is paused"));
    // The time does not run on at 0 W. PauseFromDevice() toggles, so only when the workout runs by then, by the state
    // of the device too: a recreated one starts with paused = false
    QTimer::singleShot(0, this, [this]() {
        bluetoothdevice *dev = bluetoothManager ? bluetoothManager->device() : nullptr;
        if (!paused && !stopped && dev && !dev->isPaused())
            PauseFromDevice();
    });
}

void homeform::uploadHistoricalWorkoutToStrava(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QFile::OpenModeFlag::ReadOnly)) {
        setToastRequested(QObject::tr("Strava: unable to open FIT file"));
        return;
    }

    strava_upload_file(f.readAll(), filePath);
}

void homeform::uploadHistoricalWorkoutToGarmin(const QString &filePath) {
    if (filePath.isEmpty() || !QFile::exists(filePath)) {
        setToastRequested(QObject::tr("Garmin: FIT file not found"));
        return;
    }

    if (!isGarminUploadConfigured()) {
        setToastRequested(QObject::tr("Garmin is not configured"));
        return;
    }

    if (!garminConnect || !garminConnect->isAuthenticated()) {
        garmin_connect_login();
    }

    if (!garminConnect || !garminConnect->isAuthenticated()) {
        setToastRequested(QObject::tr("Garmin: Not authenticated. Please login first."));
        return;
    }

    setToastRequested(QObject::tr("Uploading to Garmin Connect..."));
    if (!garminConnect->uploadFitFile(filePath)) {
        setToastRequested(QObject::tr("Garmin: Upload failed - %1").arg(garminConnect->lastError()));
    }
}

void homeform::uploadHistoricalWorkoutToIntervalsICU(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QFile::OpenModeFlag::ReadOnly)) {
        setToastRequested(QObject::tr("Intervals.icu: unable to open FIT file"));
        return;
    }

    intervalsicu_upload_file(f.readAll(), filePath);
}

void homeform::strava_logout() {
    qDebug() << "Strava logout requested";
    QSettings settings;
    settings.setValue(QZSettings::strava_accesstoken, QStringLiteral(""));
    settings.setValue(QZSettings::strava_refreshtoken, QStringLiteral(""));
    settings.setValue(QZSettings::strava_lastrefresh, QStringLiteral(""));
    settings.setValue(QZSettings::strava_expires, QStringLiteral(""));
    if (strava) {
        strava->setToken(QStringLiteral(""));
        strava->setRefreshToken(QStringLiteral(""));
    }
    if (manager) {
        manager->setCookieJar(new QNetworkCookieJar(manager));
    }
    clearWebViewCache();
    qDebug() << "Strava: tokens cleared";
}

void homeform::peloton_logout() {
    qDebug() << "Peloton logout requested";
    if (pelotonHandler) {
        pelotonHandler->peloton_logout();
        m_pelotonLoginState = -1; // as before a login
        emit pelotonLoginChanged(m_pelotonLoginState);
    }
    clearWebViewCache();
}

void homeform::intervalsicu_logout() {
    qDebug() << "Intervals.icu logout requested";
    QSettings settings;
    settings.setValue(QZSettings::intervalsicu_accesstoken, QStringLiteral(""));
    settings.setValue(QZSettings::intervalsicu_refreshtoken, QStringLiteral(""));
    settings.setValue(QZSettings::intervalsicu_athlete_id, QStringLiteral(""));
    if (intervalsicu) {
        intervalsicu->setToken(QStringLiteral(""));
        intervalsicu->setRefreshToken(QStringLiteral(""));
    }
    if (intervalsicuManager) {
        intervalsicuManager->setCookieJar(new QNetworkCookieJar(intervalsicuManager));
    }
    clearWebViewCache();
    qDebug() << "Intervals.icu: tokens cleared";
}

void homeform::clearWebViewCache() {
#ifdef Q_OS_ANDROID
    QtAndroid::runOnAndroidThread([] {
        QAndroidJniObject cookieManager = QAndroidJniObject::callStaticObjectMethod(
            "android/webkit/CookieManager",
            "getInstance",
            "()Landroid/webkit/CookieManager;");
        if (cookieManager.isValid()) {
            cookieManager.callMethod<void>("removeAllCookies", "(Landroid/webkit/ValueCallback;)V",
                                          static_cast<jobject>(nullptr));
            cookieManager.callMethod<void>("flush", "()V");
        }
        QAndroidJniEnvironment env;
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        qDebug() << "Android: WebView cookies cleared";
    });
#endif
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    lockscreen::clearWebViewCache();
    qDebug() << "iOS: WebView cache cleared";
#endif
#endif
}

void homeform::notifyAccessibilityScreenChanged() {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    lockscreen::postAccessibilityScreenChanged();
#endif
#endif
}

void homeform::prepareEmbeddedWebViewForVoiceOver() {
#ifdef Q_OS_IOS
    ios_accessibility_helper::prepareEmbeddedWebViewForVoiceOver();
#endif
}

void homeform::setDrawerAccessibilityModal(bool modal) {
#ifdef Q_OS_IOS
    ios_accessibility_helper::setDrawerAccessibilityModal(modal);
#else
    Q_UNUSED(modal)
#endif
}

void homeform::setAccessibilityModalPopup(QObject *popup, bool modal) {
#ifdef Q_OS_IOS
    ios_accessibility_helper::setAccessibilityModalPopup(popup, modal);
#else
    Q_UNUSED(popup)
    Q_UNUSED(modal)
#endif
}

bool homeform::isVoiceOverRunning() {
#ifdef Q_OS_IOS
    return ios_accessibility_helper::isVoiceOverRunning();
#else
    return false;
#endif
}

void homeform::announceToVoiceOver(const QString &text) {
    // the texts are translated, so speak() reads them with a voice of the language of the translation
    if (isVoiceOverRunning())
        speak(text);
}

QString homeform::voiceOverPageText(int page, int pages) {
    return tr("Page %1 of %2").arg(page).arg(pages);
}

QPair<int, int> homeform::voiceOverPage(qreal first, qreal last, qreal view, qreal now) {
    if (view <= 0)
        return qMakePair(0, 0);
    last = qMax(first, last);
    const int pages = last - first >= 1 ? qFloor((last - first - 1) / view) + 2 : 1;
    const int page =
        pages == 1 || now > last - 1 ? pages : qBound(1, qFloor((now - first) / view + 0.5) + 1, pages - 1);
    return qMakePair(page, pages);
}

void homeform::onNativeWorkoutEditorClosedStatic() {
    // Invoked from the iOS main thread by the native editor's Close button.
    // Re-emit on the Qt object via a queued call so QML can pop the page safely.
    if (homeform::singleton()) {
        QMetaObject::invokeMethod(homeform::singleton(), "nativeWorkoutEditorClosed",
                                  Qt::QueuedConnection);
    }
}

void homeform::presentNativeWorkoutEditor() {
#ifdef Q_OS_IOS
    QSettings settings;
    int port = settings.value(QStringLiteral("template_inner_QZWS_port"), 6666).toInt();
    if (port == 0) {
        qDebug() << "presentNativeWorkoutEditor: QZWS port not ready";
        return;
    }
    QString url = QStringLiteral("http://localhost:%1/workouteditor/index.html").arg(port);
    qDebug() << "presentNativeWorkoutEditor:" << url;
    ios_accessibility_helper::setWorkoutEditorClosedCallback(&homeform::onNativeWorkoutEditorClosedStatic);
    ios_accessibility_helper::presentNativeWorkoutEditor(url.toUtf8().constData());
#endif
}

void homeform::dismissNativeWorkoutEditor() {
#ifdef Q_OS_IOS
    ios_accessibility_helper::dismissNativeWorkoutEditor();
#endif
}

void homeform::garmin_upload_file_prepare() {
    qDebug() << "Garmin upload file prepare" << lastFitFileSaved;

    QSettings settings;
    bool uploadEnabled = settings.value(QZSettings::garmin_upload_enabled, QZSettings::default_garmin_upload_enabled).toBool();

    if (!uploadEnabled) {
        qDebug() << "Garmin upload is disabled in settings";
        return;
    }

    // Check if Garmin Connect is initialized and authenticated
    if (!garminConnect) {
        qDebug() << "Garmin Connect not initialized, attempting login first...";
        garmin_connect_login();

        // Give it a moment to authenticate
        QEventLoop loop;
        QTimer::singleShot(2000, &loop, &QEventLoop::quit);
        loop.exec();
    } else if (!garminConnect->isAuthenticated()) {
        // Already initialized but not authenticated - attempt login
        qDebug() << "Garmin Connect not authenticated, attempting login...";
        garmin_connect_login();

        // Give it a moment to authenticate
        QEventLoop loop;
        QTimer::singleShot(2000, &loop, &QEventLoop::quit);
        loop.exec();
    }

    // Final check before upload
    if (!garminConnect || !garminConnect->isAuthenticated()) {
        setToastUntilTapped(QObject::tr("Garmin: Not authenticated. Please login first."));
        return;
    }

    // Upload to Garmin Connect using new uploadFitFile method
    qDebug() << "Garmin: Starting upload of" << lastFitFileSaved;
    setToastRequested(QObject::tr("Uploading to Garmin Connect..."));

    bool success = garminConnect->uploadFitFile(lastFitFileSaved);
    if (success) {
        qDebug() << "Garmin: Upload successful";
        setToastRequested(QObject::tr("Garmin: Upload successful!"));
    } else {
        qDebug() << "Garmin: Upload failed:" << garminConnect->lastError();
        setToastRequested(QObject::tr("Garmin: Upload failed - %1").arg(garminConnect->lastError()));
    }
}

void homeform::garmin_download_todays_workout() {
    if (!garminConnect) {
        qDebug() << "Garmin: Not initialized, skipping workout download";
        return;
    }
    QString trainingDir = getWritableAppDir() + QStringLiteral("training");
    setToastRequested(QObject::tr("Downloading Garmin daily workout..."));
    garminConnect->downloadTodaysWorkout(trainingDir);
}

bool homeform::generalPopupVisible() { return m_generalPopupVisible; }

void homeform::setGeneralPopupVisible(bool value) {

    m_generalPopupVisible = value;
    emit generalPopupVisibleChanged(m_generalPopupVisible);
}

bool homeform::pelotonPopupVisible() { return m_pelotonPopupVisible; }

void homeform::setPelotonPopupVisible(bool value) {

    m_pelotonPopupVisible = value;
    emit pelotonPopupVisibleChanged(m_pelotonPopupVisible);
}

bool homeform::licensePopupVisible() { return m_LicensePopupVisible; }

void homeform::setLicensePopupVisible(bool value) {

    m_LicensePopupVisible = value;
    emit licensePopupVisibleChanged(m_LicensePopupVisible);
}

bool homeform::mapsVisible() { return m_MapsVisible; }

void homeform::setMapsVisible(bool value) {

    m_MapsVisible = value;
    emit mapsVisibleChanged(m_MapsVisible);
}

bool homeform::videoIconVisible() { return m_VideoIconVisible; }

void homeform::setVideoIconVisible(bool value) {

    m_VideoIconVisible = value;
    emit videoIconVisibleChanged(m_VideoIconVisible);
}

bool homeform::chartIconVisible() { return m_ChartIconVisible; }

void homeform::setChartIconVisible(bool value) {

    m_ChartIconVisible = value;
    emit chartIconVisibleChanged(m_ChartIconVisible);
}

int homeform::videoPosition() { return m_VideoPosition; }

void homeform::setVideoPosition(int value) {

    m_VideoPosition = value;
    emit videoPositionChanged(m_VideoPosition);
}

double homeform::videoRate() { return m_VideoRate; }

void homeform::setVideoRate(double value) {

    m_VideoRate = value;
    emit videoRateChanged(m_VideoRate);
}

void homeform::smtpError(SmtpClient::SmtpError e) { qDebug() << QStringLiteral("SMTP ERROR") << e; }

QByteArray homeform::currentPelotonImage() {
    if (pelotonHandler && pelotonHandler->current_image_downloaded &&
        !pelotonHandler->current_image_downloaded->downloadedData().isEmpty())
        return pelotonHandler->current_image_downloaded->downloadedData();
    return QByteArray();
}

void homeform::sendMail() {

    QSettings settings;

    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    bool weight_kg_unit = settings.value(QZSettings::weight_kg_unit, QZSettings::default_weight_kg_unit).toBool();
    double unit_conversion = 1.0;
    double meter_feet_conversion = 1.0;
    QString meter_feet_unit = tr("meters");
    QString weightLossUnit = tr("Kg");
    double WeightLoss = 0;

    // TODO: add a condition to avoid sending mail when the user look at the chart while is riding
    if (settings.value(QZSettings::user_email, QZSettings::default_user_email).toString().length() == 0 ||
        !bluetoothManager->device()) {
        return;
    }

    if (mailSent) {
        qDebug() << QStringLiteral("sendMail already requested, ignoring duplicate");
        return;
    }
    mailSent = true;

    if (miles) {
        unit_conversion = 0.621371; // clang, don't touch it!
        meter_feet_conversion = 3.28084;
        meter_feet_unit = tr("feet");
    }
    // same rule as the Weight Loss tile: ounces only when the weight is not shown in kg
    if (miles && !weight_kg_unit) {
        weightLossUnit = tr("Oz");
    }
    WeightLoss = ((miles && !weight_kg_unit) ? bluetoothManager->device()->weightLoss() * 35.274
                                             : bluetoothManager->device()->weightLoss());

    // Now we create a MimeMessage object. This will be the email.

    MimeMessage *message = new MimeMessage;

    message->setSender(new EmailAddress(QStringLiteral("no-reply@qzapp.it"), QStringLiteral("QZ")));
    message->addRecipient(new EmailAddress(settings.value(QZSettings::user_email, QLatin1String("")).toString(),
                                          settings.value(QZSettings::user_email, QLatin1String("")).toString()));
    if (!Session.isEmpty()) {
        QString title = Session.constFirst().time.toString();
        if (!stravaPelotonActivityName.isEmpty()) {
            title +=
                QStringLiteral(" ") + stravaPelotonActivityName + QStringLiteral(" - ") + stravaPelotonInstructorName;
        }
        message->setSubject(title);
    } else {
        message->setSubject(QStringLiteral("Test"));
    }

    // Now add some text to the email.
    // First we create a MimeText object.

    MimeText *text = new MimeText;

    QString textMessage = tr("Great workout!") + QStringLiteral("\n\n");

    if (pelotonHandler) {
        if (!pelotonHandler->current_ride_id.isEmpty()) {
            textMessage +=
                stravaPelotonActivityName + QStringLiteral(" - ") + stravaPelotonInstructorName +
                QStringLiteral(" https://members.onepeloton.com/classes/cycling?modal=classDetailsModal&classId=") +
                pelotonHandler->current_ride_id;
        }
        if (!pelotonHandler->current_spotify_tracks.isEmpty()) {
            textMessage += QStringLiteral("\n") + tr("Spotify songs:") + QStringLiteral("\n");
            for (const QString &track : qAsConst(pelotonHandler->current_spotify_tracks)) {
                textMessage += QStringLiteral("- ") + track + QStringLiteral("\n");
            }
        }
    }

    textMessage += '\n';
    // Workout summary for the user, in the app language. The technical lines below (QZ version, devices,
    // debug log) stay in English: users forward this mail when they ask for support.
    textMessage +=
        tr("Average Speed: %1")
            .arg(QString::number(bluetoothManager->device()->currentSpeed().average() * unit_conversion, 'f', 1)) +
        QStringLiteral("\n");
    textMessage +=
        tr("Max Speed: %1")
            .arg(QString::number(bluetoothManager->device()->currentSpeed().max() * unit_conversion, 'f', 1)) +
        QStringLiteral("\n");
    textMessage +=
        tr("Calories burned: %1").arg(QString::number(bluetoothManager->device()->calories().value(), 'f', 0)) +
        QStringLiteral("\n");
    textMessage +=
        tr("Distance: %1").arg(QString::number(bluetoothManager->device()->odometer() * unit_conversion, 'f', 1)) +
        QStringLiteral("\n");
    textMessage += tr("Elevation Gain (%1): %2")
                       .arg(meter_feet_unit,
                            QString::number(bluetoothManager->device()->elevationGain().value() * meter_feet_conversion,
                                            'f', (miles ? 0 : 1))) +
                   QStringLiteral("\n");
    textMessage +=
        tr("Average Watt: %1").arg(QString::number(bluetoothManager->device()->wattsMetric().average(), 'f', 0)) +
        QStringLiteral("\n");
    textMessage += tr("Max Watt: %1").arg(QString::number(bluetoothManager->device()->wattsMetric().max(), 'f', 0)) +
                   QStringLiteral("\n");
    textMessage +=
        tr("Average Watt/Kg: %1").arg(QString::number(bluetoothManager->device()->wattKg().average(), 'f', 1)) + "\n";
    textMessage +=
        tr("Max Watt/Kg: %1").arg(QString::number(bluetoothManager->device()->wattKg().max(), 'f', 1)) + "\n";
    textMessage += tr("Average Heart Rate: %1")
                       .arg(QString::number(bluetoothManager->device()->currentHeart().average(), 'f', 0)) +
                   QStringLiteral("\n");
    textMessage +=
        tr("Max Heart Rate: %1").arg(QString::number(bluetoothManager->device()->currentHeart().max(), 'f', 0)) +
        QStringLiteral("\n");

    for(int i=0; i<bluetoothManager->device()->maxHeartZone(); i++) {
        textMessage +=
            tr("Heart Rate Z%1: %2")
                .arg(
                    QString::number(i + 1),
                    QTime(0, 0, 0, 0).addSecs(bluetoothManager->device()->secondsForHeartZone(i)).toString("H:mm:ss")) +
            QStringLiteral("\n");
    }

    textMessage +=
        tr("Total Output: %1").arg(QString::number(bluetoothManager->device()->jouls().max() / 1000.0, 'f', 0)) +
        QStringLiteral("\n");
    textMessage +=
        tr("Elapsed Time: %1").arg(bluetoothManager->device()->elapsedTime().toString()) + QStringLiteral("\n");
    textMessage +=
        tr("Moving Time: %1").arg(bluetoothManager->device()->movingTime().toString()) + QStringLiteral("\n");
    textMessage +=
        tr("Weight Loss (%1): %2").arg(weightLossUnit, QString::number(WeightLoss, 'f', 2)) + QStringLiteral("\n");
    double vo2max = metric::calculateVO2Max(&Session);
    if(vo2max)
        textMessage += tr("Estimated VO2Max: %1").arg(QString::number(vo2max, 'f', 0)) + QStringLiteral("\n");
    if(bluetoothManager->device()->deviceType() == BLUETOOTH_TYPE::TREADMILL) {
        textMessage +=
            tr("Running Stress Score: %1")
                .arg(QString::number(((treadmill *)bluetoothManager->device())->runningStressScore(), 'f', 0)) +
            QStringLiteral("\n");
    }
    // powerPeak() returns -1 when the workout is shorter than the window: such lines are left out
    double peak = metric::powerPeak(&Session, 5);
    double weightKg = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();
    if (peak >= 0) {
        textMessage += tr("5 Seconds Power: %1W %2W/Kg")
                           .arg(QString::number(peak, 'f', 0), QString::number(peak / weightKg, 'f', 1)) +
                       QStringLiteral("\n");
    }
    peak = metric::powerPeak(&Session, 60);
    if (peak >= 0) {
        textMessage += tr("1 Minute Power: %1W %2W/Kg")
                           .arg(QString::number(peak, 'f', 0), QString::number(peak / weightKg, 'f', 1)) +
                       QStringLiteral("\n");
    }
    peak = metric::powerPeak(&Session, 5 * 60);
    if (peak >= 0) {
        textMessage += tr("5 Minutes Power: %1W %2W/Kg")
                           .arg(QString::number(peak, 'f', 0), QString::number(peak / weightKg, 'f', 1)) +
                       QStringLiteral("\n");
    }

    // FTP
    double ftpSetting = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
    peak = metric::powerPeak(&Session, 20 * 60);
    if (peak >= 0) {
        peak = (peak * 0.95) * 0.95;
        textMessage += tr("Estimated FTP: %1W").arg(QString::number(peak, 'f', 0)) + QStringLiteral(" ");
        if (peak > ftpSetting) {
            textMessage +=
                QStringLiteral(" ") + tr("FTP IMPROVED +%1W!").arg(QString::number(peak - ftpSetting, 'f', 0));
        }
        textMessage += QStringLiteral("\n");
    }

    if (bluetoothManager->device()->deviceType() == BIKE) {
        textMessage +=
            tr("Average Cadence: %1")
                .arg(QString::number(((bike *)bluetoothManager->device())->currentCadence().average(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage += tr("Max Cadence: %1")
                           .arg(QString::number(((bike *)bluetoothManager->device())->currentCadence().max(), 'f', 0)) +
                       QStringLiteral("\n");
        textMessage +=
            tr("Average Resistance: %1")
                .arg(QString::number(((bike *)bluetoothManager->device())->currentResistance().average(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Max Resistance: %1")
                .arg(QString::number(((bike *)bluetoothManager->device())->currentResistance().max(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Average Peloton Resistance: %1")
                .arg(QString::number(((bike *)bluetoothManager->device())->pelotonResistance().average(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Max Peloton Resistance: %1")
                .arg(QString::number(((bike *)bluetoothManager->device())->pelotonResistance().max(), 'f', 0)) +
            QStringLiteral("\n");
    } else if (bluetoothManager->device()->deviceType() == ROWING) {
        textMessage +=
            tr("Average Cadence: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->currentCadence().average(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Max Cadence: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->currentCadence().max(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Average Resistance: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->currentResistance().average(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Max Resistance: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->currentResistance().max(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Average Peloton Resistance: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->pelotonResistance().average(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage +=
            tr("Max Peloton Resistance: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->pelotonResistance().max(), 'f', 0)) +
            QStringLiteral("\n");
        textMessage += tr("Average Pace: %1")
                           .arg(((rower *)bluetoothManager->device())->averagePace().toString(QStringLiteral("m:ss"))) +
                       QStringLiteral("\n");
        textMessage +=
            tr("Max Pace: %1").arg(((rower *)bluetoothManager->device())->maxPace().toString(QStringLiteral("m:ss"))) +
            QStringLiteral("\n");
        textMessage +=
            tr("Average Strokes Length: %1")
                .arg(QString::number(((rower *)bluetoothManager->device())->currentStrokesLength().average(), 'f', 1)) +
            "\n";
    } else if (bluetoothManager->device()->deviceType() == TREADMILL || bluetoothManager->device()->deviceType() == ELLIPTICAL) {
        textMessage +=
            tr("Average Pace: %1").arg((bluetoothManager->device())->averagePace().toString(QStringLiteral("m:ss"))) +
            QStringLiteral("\n");
        textMessage +=
            tr("Max Pace: %1").arg((bluetoothManager->device())->maxPace().toString(QStringLiteral("m:ss"))) +
            QStringLiteral("\n");
        // for stryd and similars
        if (bluetoothManager->device()->currentCadence().average() > 0) {
            textMessage += tr("Average Cadence: %1")
                               .arg(QString::number((bluetoothManager->device())->currentCadence().average(), 'f', 0)) +
                           QStringLiteral("\n");
            textMessage += tr("Max Cadence: %1")
                               .arg(QString::number((bluetoothManager->device())->currentCadence().max(), 'f', 0)) +
                           QStringLiteral("\n");
        }
    }
    textMessage += QStringLiteral("\n\nQZ version: ") + QApplication::applicationVersion();
#ifdef Q_OS_ANDROID
    textMessage += " - Android";
#endif
#ifdef Q_OS_IOS
    textMessage += " - iOS";
#endif
    if (bluetoothManager) {
        textMessage += QStringLiteral("\nDevice: ") + bluetoothManager->device()->bluetoothDevice.name();

        if (bluetoothManager->heartRateDevice()) {
            textMessage +=
                QStringLiteral("\nHR Device: ") + bluetoothManager->heartRateDevice()->bluetoothDevice.name();
        }
    }

#ifdef SMTP_SERVER
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
    textMessage += QStringLiteral("\n\nSMTP server: ") + QString(STRINGIFY(SMTP_SERVER));
#endif

    QStringList temporaryFilesForMail;
    QString compressedDebugLogForMail;
    QString debugLogMailNote;
    constexpr qint64 maxDebugLogAttachmentBytes = 10 * 1024 * 1024;
    const QStringList logCandidates =
        QDir(getWritableAppDir()).entryList(QStringList() << QStringLiteral("debug-*.log"), QDir::Files, QDir::Time);
    const QString logfilename = logCandidates.isEmpty() ? QString() : logCandidates.first();
    if (settings.value(QZSettings::log_debug).toBool() && !logfilename.isEmpty() &&
        QFile::exists(getWritableAppDir() + logfilename)) {
        const QString debugLogFileName = getWritableAppDir() + logfilename;
        QFile debugLogFile(debugLogFileName);
        if (debugLogFile.open(QIODevice::ReadOnly)) {
            bool gzipOk = false;
            const QByteArray compressedDebugLog = gzipCompress(debugLogFile.readAll(), &gzipOk);
            debugLogFile.close();

            const QString compressedDebugLogFileName =
                getWritableAppDir() + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral("_") +
                QFileInfo(debugLogFileName).fileName() + QStringLiteral(".gz");
            QFile compressedDebugLogFile(compressedDebugLogFileName);
            if (!gzipOk) {
                debugLogMailNote = QStringLiteral("\nDebug log not attached: unable to gzip log file.");
            } else if (compressedDebugLogFile.open(QIODevice::WriteOnly)) {
                compressedDebugLogFile.write(compressedDebugLog);
                compressedDebugLogFile.close();

                const qint64 compressedDebugLogSize = QFileInfo(compressedDebugLogFileName).size();
                if (compressedDebugLogSize <= maxDebugLogAttachmentBytes) {
                    compressedDebugLogForMail = compressedDebugLogFileName;
                    temporaryFilesForMail.append(compressedDebugLogFileName);
                    debugLogMailNote =
                        QStringLiteral("\nDebug log attached: ") + QFileInfo(compressedDebugLogFileName).fileName() +
                        QStringLiteral(" (") + QString::number(compressedDebugLogSize / 1024.0 / 1024.0, 'f', 1) +
                        QStringLiteral(" MB gzip compressed)");
                } else {
                    QFile::remove(compressedDebugLogFileName);
                    debugLogMailNote =
                        QStringLiteral("\nDebug log not attached: compressed file is ") +
                        QString::number(compressedDebugLogSize / 1024.0 / 1024.0, 'f', 1) +
                        QStringLiteral(" MB, above the 10.0 MB mail limit.");
                }
            } else {
                debugLogMailNote = QStringLiteral("\nDebug log not attached: unable to write compressed log file.");
            }
        } else {
            debugLogMailNote = QStringLiteral("\nDebug log not attached: unable to read log file.");
        }
    }
    textMessage += debugLogMailNote;

    text->setText(textMessage);
    message->addPart(text);

    QList<QString> chartImagesFilenamesForMail;
    for (const QString &f : qAsConst(chartImagesFilenames)) {
        const QString tempChartImage = getWritableAppDir() + QUuid::createUuid().toString(QUuid::WithoutBraces) +
                                       QStringLiteral("_mail.jpg");
        if (QFile::copy(f, tempChartImage)) {
            chartImagesFilenamesForMail.append(tempChartImage);
        }
    }

    for (const QString &f : qAsConst(chartImagesFilenamesForMail)) {

        // Create a MimeInlineFile object for each image
        MimeInlineFile *image = new MimeInlineFile((new QFile(f)));

        // An unique content id must be setted
        image->setContentId(f);
        image->setContentType(QStringLiteral("image/jpg"));
        message->addPart(image);
    }

    if (!lastFitFileSaved.isEmpty()) {

        // Create a MimeInlineFile object for each image
        MimeInlineFile *fit = new MimeInlineFile((new QFile(lastFitFileSaved)));

        // An unique content id must be setted
        fit->setContentId(lastFitFileSaved);
        fit->setContentType(QStringLiteral("application/octet-stream"));
        message->addPart(fit);
    }

    if (!lastTrainProgramFileSaved.isEmpty()) {

        // Create a MimeInlineFile object for each image
        MimeInlineFile *xml = new MimeInlineFile((new QFile(lastTrainProgramFileSaved)));

        // An unique content id must be setted
        xml->setContentId(lastTrainProgramFileSaved);
        xml->setContentType(QStringLiteral("application/octet-stream"));
        message->addPart(xml);
        lastTrainProgramFileSaved = "";
    }

    QString filenameJPG = QStringLiteral("");
    if (pelotonHandler && pelotonHandler->current_image_downloaded &&
        !pelotonHandler->current_image_downloaded->downloadedData().isEmpty()) {

        QString path = getWritableAppDir();
        QString filename = path +
                           QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
                           QStringLiteral("_peloton_image.png");
        filenameJPG =
            path + QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
            QStringLiteral("_peloton_image.jpg");
        QFile file(filename);
        file.open(QIODevice::WriteOnly);
        file.write(pelotonHandler->current_image_downloaded->downloadedData());
        file.close();
        QImage image(filename);
        QImageWriter writer(filename, "png");
        writer.setFileName(filenameJPG);
        writer.setFormat("jpg");
        writer.setQuality(30);
        writer.write(image);
        QFile::remove(filename);        

        // Create a MimeInlineFile object for each image
        MimeInlineFile *pelotonImage = new MimeInlineFile((new QFile(filenameJPG)));

        // An unique content id must be setted
        pelotonImage->setContentId(filenameJPG);
        pelotonImage->setContentType(QStringLiteral("image/jpg"));
        message->addPart(pelotonImage);
    }

    if (!compressedDebugLogForMail.isEmpty()) {
        MimeAttachment *log = new MimeAttachment(new QFile(compressedDebugLogForMail));
        log->setContentId(compressedDebugLogForMail);
        log->setContentType(QStringLiteral("application/gzip"));
        message->addPart(log);
    }

    MailSenderThread *mailThread = new MailSenderThread(message, filenameJPG, chartImagesFilenamesForMail, temporaryFilesForMail, this);
    QObject::connect(mailThread, &QThread::finished, mailThread, &QObject::deleteLater);
    m_mailThreads.removeAll(nullptr);
    m_mailThreads.append(mailThread);
    mailThread->start();
}

#if defined(Q_OS_ANDROID)

QString homeform::getBluetoothName()
{
    QAndroidJniObject bluetoothAdapter = QAndroidJniObject::callStaticObjectMethod(
        "android/bluetooth/BluetoothAdapter",
        "getDefaultAdapter",
        "()Landroid/bluetooth/BluetoothAdapter;");
    
    if (bluetoothAdapter.isValid()) {
        QAndroidJniObject name = bluetoothAdapter.callObjectMethod(
            "getName",
            "()Ljava/lang/String;");
        // getName() throws a SecurityException without the Nearby devices permission (Android 12+); Qt 5 leaves
        // it pending and the next JNI call would abort QZ (QTBUG-122135, fixed in Qt 6.7.1)
        if (clearAndroidJniException("BluetoothAdapter.getName()"))
            return QString();

        if (name.isValid()) {
            return name.toString();
        }
    }
    
    return QString();
}

QString homeform::getAndroidDataAppDir() {
    static QString path = "";

    if (path.length()) {
        return path;
    }

    QAndroidJniObject filesArr = QtAndroid::androidActivity().callObjectMethod(
        "getExternalFilesDirs", "(Ljava/lang/String;)[Ljava/io/File;", nullptr);
    jobjectArray dataArray = filesArr.object<jobjectArray>();
    QString out;
    if (dataArray) {
        QAndroidJniEnvironment env;
        jsize dataSize = env->GetArrayLength(dataArray);
        if (dataSize) {
            QAndroidJniObject mediaPath;
            QAndroidJniObject file;
            for (int i = 0; i < dataSize; i++) {
                file = env->GetObjectArrayElement(dataArray, i);
                if (!file.isValid())
                    continue;
                // isExternalStorageRemovable throws IllegalArgumentException on Waydroid/emulators
                // where vold can't resolve the storage volume — clear any pending exception.
                jboolean val = QAndroidJniObject::callStaticMethod<jboolean>(
                    "android/os/Environment", "isExternalStorageRemovable", "(Ljava/io/File;)Z", file.object());
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                    val = JNI_FALSE;
                }
                mediaPath = file.callObjectMethod("getAbsolutePath", "()Ljava/lang/String;");
                out = mediaPath.toString();
                if (!val)
                    break;
            }
        }
    }
    // Fallback to internal storage when external storage is unavailable (e.g. Waydroid)
    if (out.isEmpty()) {
        QAndroidJniObject internalDir = QtAndroid::androidActivity().callObjectMethod(
            "getFilesDir", "()Ljava/io/File;");
        if (internalDir.isValid()) {
            QAndroidJniObject internalPath = internalDir.callObjectMethod("getAbsolutePath", "()Ljava/lang/String;");
            out = internalPath.toString();
        }
    }
    path = out;
    return out;
}
#endif

quint64 homeform::cryptoKeySettingsProfiles() {
    QSettings settings;
    quint64 v = settings.value(QZSettings::cryptoKeySettingsProfiles, QZSettings::default_cryptoKeySettingsProfiles)
                    .toULongLong();
    if (!v) {
        QRandomGenerator r = QRandomGenerator();
        r.seed(QDateTime::currentMSecsSinceEpoch());
        v = r.generate64();
        settings.setValue(QZSettings::cryptoKeySettingsProfiles, v);
    }
    return v;
}

void homeform::saveSettings(const QUrl &filename) {
    Q_UNUSED(filename)
    QString path = getWritableAppDir();

    QDir().mkdir(path + QStringLiteral("settings/"));
    QSettings settings;
    QSettings settings2Save(path + QStringLiteral("settings/settings_") +
                                settings.value(QZSettings::profile_name).toString() + QStringLiteral("_") +
                                QDateTime::currentDateTime().toString("yyyyMMddhhmmss") + QStringLiteral(".qzs"),
                            QSettings::IniFormat);
    auto settigsAllKeys = settings.allKeys();
    for (const QString &s : qAsConst(settigsAllKeys)) {
        if (!s.contains(QZSettings::cryptoKeySettingsProfiles)) {
            if (!s.contains(QStringLiteral("password")) && !s.contains(QStringLiteral("token"))) {
                settings2Save.setValue(s, settings.value(s));
            } else {
                SimpleCrypt crypt;
                crypt.setKey(cryptoKeySettingsProfiles());
                settings2Save.setValue(s, crypt.encryptToString(settings.value(s).toString()));
            }
        }
    }
}

void homeform::loadSettings(const QUrl &filename) {

    QFile file(QQmlFile::urlToLocalFileOrQrc(filename));
    QString settingsFile = file.fileName();
#ifdef Q_OS_ANDROID
    const QString copiedSettingsFile = copyAndroidContentsURI(filename, "settings");
    if (!copiedSettingsFile.isEmpty()) {
        settingsFile = copiedSettingsFile;
    }
#endif

    qDebug() << "homeform::loadSettings" << file.fileName();

    QSettings settings;
    QSettings settings2Load(settingsFile, QSettings::IniFormat);
    // The access tokens of the Peloton users of this device and the time they came stay too: those of the file are older,
    // and QZ would ask Peloton for new ones
    QStringList pelotonKept;
    const QStringList settingsAllKeys = settings.allKeys();
    for (const QString &s : settingsAllKeys) {
        if (s.startsWith(QZSettings::peloton_accesstoken + "_") && !settings.value(s).toString().isEmpty()) {
            pelotonKept << s << QZSettings::peloton_expires + s.mid(QZSettings::peloton_accesstoken.length());
        }
    }
    auto settings2LoadAllKeys = settings2Load.allKeys();
    for (const QString &s : qAsConst(settings2LoadAllKeys)) {
        if (!s.contains(QZSettings::cryptoKeySettingsProfiles)) {
            // peloton refresh token must not be changed because it has one refresh token for peloton user saved locally on the device
            if (!s.contains(QStringLiteral("peloton_refreshtoken")) && !pelotonKept.contains(s)) {
                if (!s.contains(QStringLiteral("password")) && !s.contains(QStringLiteral("token"))) {
                    settings.setValue(s, settings2Load.value(s));
                } else {
                    SimpleCrypt crypt;
                    crypt.setKey(cryptoKeySettingsProfiles());
                    const QString value = crypt.decryptToString(settings2Load.value(s).toString());
                    // A file encrypted with another key (another installation) does not decrypt: SimpleCrypt
                    // returns an empty string, which would replace the current value (an empty peloton_password
                    // opens the Peloton authentication question at the start). Keep the current value instead
                    if (crypt.lastError() == SimpleCrypt::ErrorNoError) {
                        settings.setValue(s, value);
                    } else {
                        qDebug() << "homeform::loadSettings" << s << "not decrypted, current value kept";
                    }
                }
            }
        }
    }
#ifdef Q_OS_ANDROID
    // A profile saved by a version without the floating window size in dp has only the old size in pixels: the
    // size of that profile, converted as at the first start, rather than the size kept from the profile before
    bool convertSize = false;
    if (settings2Load.contains(QZSettings::floating_width) && !settings2Load.contains(QZSettings::floating_width_v2)) {
        settings.remove(QZSettings::floating_width_v2);
        convertSize = true;
    }
    if (settings2Load.contains(QZSettings::floating_height) &&
        !settings2Load.contains(QZSettings::floating_height_v2)) {
        settings.remove(QZSettings::floating_height_v2);
        convertSize = true;
    }
    if (convertSize) {
        settings.sync();
        migrateFloatingSize();
    }
#endif

    // Emit signal when settings are loaded as they might contain user profile changes
    if (homeform::singleton()) {
        emit homeform::singleton()->userProfileChanged();
        // the file has its own profile_name
        emit homeform::singleton()->profileNameChanged();
    }
}

void homeform::deleteSettings(const QUrl &filename) { QFile(filename.toLocalFile()).remove(); }
void homeform::restoreSettings() { 
    QZSettings::restoreAll(); 
    // Emit signal when settings are restored as this might affect user profiles
    emit userProfileChanged();
    // restoreAll puts back the default profile_name
    emit profileNameChanged();
}

QString homeform::getProfileDir() {
    QString path = getWritableAppDir() + "profiles";
    QDir().mkdir(path);
    return path;
}

void homeform::saveProfile(QString profilename) {
    qDebug() << "homeform::saveProfile";
    QString path = getProfileDir();

    QSettings settings;
    settings.setValue(QZSettings::profile_name, profilename);
    emit profileNameChanged();
    QSettings settings2Save(path + "/" + profilename + QStringLiteral(".qzs"), QSettings::IniFormat);
    auto settigsAllKeys = settings.allKeys();
    for (const QString &s : qAsConst(settigsAllKeys)) {
        if (!s.contains(QZSettings::cryptoKeySettingsProfiles)) {
            if (!s.contains(QStringLiteral("password")) && !s.contains(QStringLiteral("token"))) {
                settings2Save.setValue(s, settings.value(s));
            } else {
                SimpleCrypt crypt;
                crypt.setKey(cryptoKeySettingsProfiles());
                settings2Save.setValue(s, crypt.encryptToString(settings.value(s).toString()));
            }
        }
    }
}

void homeform::restart() {
#if !defined(Q_OS_DARWIN) && !defined(Q_OS_IOS) && !defined(Q_OS_WINRT)
    // after homeform::aboutToQuit(), which writes the workout under way: the new process looks for it at its start
    connect(qApp, &QCoreApplication::aboutToQuit, qApp,
            [] { QProcess::startDetached(qApp->arguments()[0], qApp->arguments()); });
#endif
    qApp->quit();
}

bool homeform::adjustTreadmillPidHeartRate(bool increaseLoad, double minSpeed, double maxSpeed,
                                             const QString &reason) {
    if (!bluetoothManager || !bluetoothManager->device() ||
        bluetoothManager->device()->deviceType() != TREADMILL) {
        return false;
    }

    QSettings settings;
    treadmill *device = static_cast<treadmill *>(bluetoothManager->device());
    treadmill_pid_hr_mode globalMode = trainprogram::pidHrModeFromString(
        settings.value(QZSettings::treadmill_pid_heart_control,
                       QZSettings::default_treadmill_pid_heart_control)
            .toString());
    treadmill_pid_hr_mode mode = globalMode;
    if (trainProgram) {
        mode = trainprogram::effectivePidHrMode(trainProgram->currentRow(), globalMode);
    }

    if (mode == treadmill_pid_hr_mode::Inclination && device->canHandleInclineChange()) {
        const double minInclination =
            settings.value(QZSettings::treadmill_incline_min, QZSettings::default_treadmill_incline_min).toDouble();
        double maxInclination =
            settings.value(QZSettings::treadmill_incline_max, QZSettings::default_treadmill_incline_max).toDouble();
        if (trainProgram && trainProgram->currentRow().maxInclination >= 0) {
            maxInclination = trainProgram->currentRow().maxInclination;
        }
        maxInclination = std::max(maxInclination, minInclination);
        const double currentInclination = device->currentInclination().value();
        const double step = device->minStepInclination();
        const double newInclination = increaseLoad
                                          ? std::min(currentInclination + step, maxInclination)
                                          : std::max(currentInclination - step, minInclination);
        if (qFuzzyCompare(currentInclination + 1.0, newInclination + 1.0)) {
            qDebug() << QStringLiteral("TREADMILL PID HR - inclination at limit") << currentInclination
                     << QStringLiteral("reason:") << reason;
            return false;
        }
        qDebug() << QStringLiteral("TREADMILL PID HR - actuator: inclination, reason:") << reason
                 << QStringLiteral("from") << currentInclination << QStringLiteral("to") << newInclination;
        device->changeInclination(newInclination, newInclination);
        return true;
    }

    if (mode == treadmill_pid_hr_mode::Inclination) {
        qWarning() << QStringLiteral("TREADMILL PID HR - inclination requested but unsupported; falling back to speed");
    }

    const double currentSpeed = device->currentSpeed().value();
    const double step = 0.2;
    const double newSpeed = increaseLoad ? std::min(currentSpeed + step, maxSpeed)
                                         : std::max(currentSpeed - step, minSpeed);
    if (qFuzzyCompare(currentSpeed + 1.0, newSpeed + 1.0)) {
        qDebug() << QStringLiteral("TREADMILL PID HR - speed at limit") << currentSpeed
                 << QStringLiteral("reason:") << reason;
        return false;
    }
    qDebug() << QStringLiteral("TREADMILL PID HR - actuator: speed, reason:") << reason
             << QStringLiteral("from") << currentSpeed << QStringLiteral("to") << newSpeed;
    device->changeSpeedAndInclination(newSpeed, device->currentInclination().value());
    return true;
}

double homeform::heartRateMax() {
    QSettings settings;
    double maxHeartRate = 220.0 - settings.value(QZSettings::age, QZSettings::default_age).toDouble();

    if (settings.value(QZSettings::heart_max_override_enable, QZSettings::default_heart_max_override_enable).toBool())
        maxHeartRate =
            settings.value(QZSettings::heart_max_override_value, QZSettings::default_heart_max_override_value)
                .toDouble();
    if (maxHeartRate == 0) {
        maxHeartRate = 190.0;
    }
    return maxHeartRate;
}

void homeform::clearFiles() {
    QString path = homeform::getWritableAppDir();
    QDir dir(path);
    QFileInfoList list = dir.entryInfoList(QDir::Files);
    foreach (QFileInfo f, list) {
        if (!f.suffix().toLower().compare("log") || !f.suffix().toLower().compare("jpg") ||
            !f.suffix().toLower().compare("fit") || !f.suffix().toLower().compare("png")) {
            QFile::remove(f.filePath());
        }
    }
}

int homeform::preview_workout_points() {
    int total = 0;
    if (previewTrainProgram) {
        for (const trainrow &row : qAsConst(previewTrainProgram->loadedRows))
            total += trainprogram::previewRowDurationSeconds(row);
    }
    return total;
}

#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS)) || (defined(Q_OS_ANDROID) && defined(LICENSE))
void homeform::licenseReply(QNetworkReply *reply) {
    QString r = reply->readAll();
    qDebug() << r;
    static std::chrono::steady_clock::time_point lastNoAckToast;
    if (r.contains("OK")) {
        tLicense.stop();
        lastNoAckToast = std::chrono::steady_clock::time_point{};
        setToastRequested(tr("License Approved!"));
    } else {
        const auto now = std::chrono::steady_clock::now();
        if (lastNoAckToast == std::chrono::steady_clock::time_point{} ||
            now - lastNoAckToast >= std::chrono::minutes(5)) {
            setToastRequested(tr("License not found"));
            lastNoAckToast = now;
        }
        licenseRequest();
    }
}

void homeform::licenseRequest() {
    QTimer::singleShot(30000, this, [this]() {
        QSettings settings;
        if (!mgr) {
            mgr = new QNetworkAccessManager(this);
            connect(mgr, &QNetworkAccessManager::finished, this, &homeform::licenseReply);
        }
        QUrl url(QStringLiteral("http://robertoviola.cloud:4010/?supporter=") +
                 settings.value(QZSettings::user_email, "").toString());
        QNetworkRequest request(url);
        mgr->get(request);
    });
}

void homeform::licenseTimeout() { setLicensePopupVisible(true); }
#endif

void homeform::changeTimestamp(QTime source, QTime actual) {
    QSettings settings;
    // only needed if a gpx is loaded and the video is visible, otherwise do nothing.
    if ((trainProgram) && (videoVisible() == true)) {
        QObject *rootObject = engine->rootObjects().constFirst();
        auto *videoPlaybackHalf = rootObject->findChild<QObject *>(QStringLiteral("videoplaybackhalf"));
        auto videoPlaybackHalfPlayer = qvariant_cast<QMediaPlayer *>(videoPlaybackHalf->property("mediaObject"));
        double videoTimeStampSeconds = (double)videoPlaybackHalfPlayer->position() / 1000.0;
        // Check for time differences between Video and gpx Data
        if (videoTimeStampSeconds != 0.0) {
            double videoLengthSeconds = ((double)(videoPlaybackHalfPlayer->duration() / 1000.0));
            double trainProgramLengthSeconds = ((double)(trainProgram->TotalGPXSecs()));
            int recordingFactor = 1;

            // if Video is > 60 secs Shorter it will be a speed adjusted one
            if ((trainProgramLengthSeconds - videoLengthSeconds) >= 60.0) {
                double recfac = ((trainProgramLengthSeconds / videoLengthSeconds) + 0.5);
                recordingFactor = ((int)(recfac));
                qDebug() << "Video Recording Factor" << recordingFactor << trainProgramLengthSeconds
                         << videoLengthSeconds << (videoLengthSeconds * ((double)(recordingFactor)))
                         << videoTimeStampSeconds << (videoTimeStampSeconds * ((double)(recordingFactor)));
                videoLengthSeconds = (videoLengthSeconds * ((double)(recordingFactor)));
                videoTimeStampSeconds = (videoTimeStampSeconds * ((double)(recordingFactor)));
            }

            // check if there is a difference >= 1 second
            if ((fabs(videoLengthSeconds - trainProgramLengthSeconds)) >= 1.0) {
                // correct Video TimeStamp by difference
                videoTimeStampSeconds = (videoTimeStampSeconds - videoLengthSeconds + trainProgramLengthSeconds);
            }

            qDebug() << videoTimeStampSeconds;
            // Video was just displayed, set the start Position
            if (videoMustBeReset) {
                double videoStartPos =
                    ((double)(QTime(0, 0, 0).secsTo(source)) + videoLengthSeconds - trainProgramLengthSeconds);
                // if videoStartPos is negativ the Video is shorter then the GPX. Wait for the gpx to reach a point
                // where the Video can be played
                if (videoStartPos >= 0.0) {
                    videoTimeStampSeconds = (videoStartPos - videoLengthSeconds + trainProgramLengthSeconds);
                    videoStartPos = videoStartPos / ((double)(recordingFactor));
                    qDebug() << "SetVideoStartPosition" << (videoStartPos * 1000.0);
                    videoPlaybackHalfPlayer->setPosition(videoStartPos * 1000.0);
                    videoMustBeReset = false;
                }
            }
            // Video is started now, calculate and set the Rate
            if (!videoMustBeReset) {
                // calculate and set the new Video Rate
                double rate = trainProgram->TimeRateFromGPX(
                    ((double)QTime(0, 0, 0).msecsTo(source)) / 1000.0, videoTimeStampSeconds,
                    bluetoothManager->device()->currentSpeed().average5s(), recordingFactor);
                rate = rate / ((double)(recordingFactor));
                setVideoRate(rate);
            } else {
                qDebug() << "videoMustBeReset = True";
            }
        } else {
            qDebug() << "videoTimeStampSeconds = 0";
        }
    }

    if (!videoVisible()) {
        // set the maximum Speed that the player can reached based on the Video speed.
        // When Video is not displayed (or not displayed any longer) remove the Limit
        if (bluetoothManager->device()->deviceType() == BIKE) {
            bike *dev = (bike *)bluetoothManager->device();
            dev->setSpeedLimit(0);
        }
        // Prepare for a possible Video play. Set the Start Position to 1 and a Rate so low that only a few frames
        // are played
        setVideoPosition(1);
        setVideoRate(0.01);
        videoMustBeReset = true;
    }
}

void homeform::videoSeekPosition(int ms) {
    QObject *rootObject = engine->rootObjects().constFirst();
    auto *videoPlaybackHalf = rootObject->findChild<QObject *>(QStringLiteral("videoplaybackhalf"));
    auto videoPlaybackHalfPlayer = qvariant_cast<QMediaPlayer *>(videoPlaybackHalf->property("mediaObject"));
    videoPlaybackHalfPlayer->setPosition(ms);
}

// ========== Intervals.icu Implementation ==========

#ifndef INTERVALSICU_CLIENT_ID
#define INTERVALSICU_CLIENT_ID "YOUR_CLIENT_ID"
#pragma message("DEFINE INTERVALSICU_CLIENT_ID!!!")
#endif
#define INTERVALSICU_CLIENT_ID_S STRINGIFY(INTERVALSICU_CLIENT_ID)

#ifndef INTERVALSICU_CLIENT_SECRET
#define INTERVALSICU_CLIENT_SECRET "YOUR_CLIENT_SECRET"
#pragma message("DEFINE INTERVALSICU_CLIENT_SECRET!!!")
#endif
#define INTERVALSICU_CLIENT_SECRET_S STRINGIFY(INTERVALSICU_CLIENT_SECRET)

static QString normalizeOAuthMacroValue(const QString &value) {
    QString normalized = value;
    if (normalized.size() >= 2 && normalized.startsWith('\"') && normalized.endsWith('\"')) {
        normalized = normalized.mid(1, normalized.size() - 2);
    }
    return normalized;
}

void homeform::intervalsicu_connect_clicked() {
    QLoggingCategory::setFilterRules(QStringLiteral("qt.networkauth.*=true"));

    // Use OAuth flow
    QOAuth2AuthorizationCodeFlow *oauth = intervalsicu_connect();
    if (oauth) {
        connect(oauth, &QOAuth2AuthorizationCodeFlow::granted,
                this, &homeform::onIntervalsICUGranted, Qt::UniqueConnection);
        connect(oauth, &QOAuth2AuthorizationCodeFlow::authorizeWithBrowser,
                this, &homeform::onIntervalsICUAuthorizeWithBrowser, Qt::UniqueConnection);
        oauth->grant();
    }
}

QOAuth2AuthorizationCodeFlow *homeform::intervalsicu_connect() {
    QSettings settings;

    if (!settings.value(QZSettings::intervalsicu_accesstoken).toString().isEmpty()) {
        qDebug() << "Intervals.icu already authenticated";
        setGeneralPopupVisible(true);
        return nullptr;
    }

    if (!intervalsicu) {
        // Create QNetworkAccessManager like Strava does - needed for proper SSL/TLS initialization
        if (intervalsicuManager) {
            delete intervalsicuManager;
            intervalsicuManager = nullptr;
        }
        intervalsicuManager = new QNetworkAccessManager(this);

        intervalsicu = new QOAuth2AuthorizationCodeFlow(intervalsicuManager, this);

        intervalsicu->setAuthorizationUrl(QUrl(QStringLiteral("https://intervals.icu/oauth/authorize")));
        // Don't set token URL - we handle token exchange manually in callbackReceivedIntervalsICU
        // because Qt's automatic flow doesn't work correctly with Intervals.icu API
        intervalsicu->setAccessTokenUrl(QUrl(QStringLiteral("https://intervals.icu/api/oauth/token")));

        intervalsicu->setClientIdentifier(normalizeOAuthMacroValue(QStringLiteral(INTERVALSICU_CLIENT_ID_S)));
#ifdef INTERVALSICU_CLIENT_SECRET_S
        intervalsicu->setClientIdentifierSharedKey(normalizeOAuthMacroValue(QStringLiteral(INTERVALSICU_CLIENT_SECRET_S)));
#endif
        intervalsicu->setScope(QStringLiteral("ACTIVITY:WRITE,CALENDAR:READ"));

        intervalsicu->setModifyParametersFunction(
            buildModifyParametersFunction(QUrl(QLatin1String("")), QUrl(QLatin1String("")))
        );

        if (!intervalsicuReplyHandler) {
            intervalsicuReplyHandler = new QOAuthHttpServerReplyHandler(QHostAddress(QStringLiteral("127.0.0.1")), 8485, this);
            connect(intervalsicuReplyHandler, &QOAuthHttpServerReplyHandler::replyDataReceived,
                    this, &homeform::replyDataReceivedIntervalsICU);
            connect(intervalsicuReplyHandler, &QOAuthHttpServerReplyHandler::callbackReceived,
                    this, &homeform::callbackReceivedIntervalsICU);
        }
        intervalsicu->setReplyHandler(intervalsicuReplyHandler);
    }

    return intervalsicu;
}

void homeform::onIntervalsICUGranted() {
    intervalsicuAuthWebVisible = false;
    intervalsicuWebVisibleChanged(intervalsicuAuthWebVisible);

    QSettings settings;
    settings.setValue(QZSettings::intervalsicu_accesstoken, intervalsicu->token());
    settings.setValue(QZSettings::intervalsicu_refreshtoken, intervalsicu->refreshToken());

    qDebug() << "Intervals.icu authenticated successfully";

    // Try to extract athlete ID from token response
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (reply) {
        QByteArray data = reply->readAll();
        QJsonDocument json = QJsonDocument::fromJson(data);
        QJsonObject obj = json.object();

        if (obj.contains("athlete")) {
            QJsonObject athlete = obj["athlete"].toObject();
            QString athleteId = athlete["id"].toString();
            settings.setValue(QZSettings::intervalsicu_athlete_id, athleteId);
            intervalsicuAthleteId = athleteId;
            qDebug() << "Intervals.icu athlete ID:" << athleteId;
        }
    }

    setGeneralPopupVisible(true);
}

void homeform::onIntervalsICUAuthorizeWithBrowser(const QUrl &url) {
    QSettings settings;
    bool strava_auth_external_webbrowser =
        settings.value(QZSettings::strava_auth_external_webbrowser, QZSettings::default_strava_auth_external_webbrowser)
            .toBool();
#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS))
    strava_auth_external_webbrowser = true;
#endif
    intervalsicuAuthUrl = url.toString();
    emit intervalsicuAuthUrlChanged(intervalsicuAuthUrl);

    if (strava_auth_external_webbrowser)
        QDesktopServices::openUrl(url);
    else {
        intervalsicuAuthWebVisible = true;
        emit intervalsicuWebVisibleChanged(intervalsicuAuthWebVisible);
    }
}

void homeform::callbackReceivedIntervalsICU(const QVariantMap &values) {
    if (values.contains("code")) {
        intervalsicuAuthCode = values.value("code").toString();
        qDebug() << "Intervals.icu: Authorization code received";

        const QString intervalsClientId = normalizeOAuthMacroValue(QStringLiteral(INTERVALSICU_CLIENT_ID_S));
        const QString intervalsClientSecret = normalizeOAuthMacroValue(QStringLiteral(INTERVALSICU_CLIENT_SECRET_S));
        qDebug() << "Intervals.icu: OAuth client diagnostics"
                 << "client_id=" << intervalsClientId
                 << "secret_length=" << intervalsClientSecret.length()
                 << "client_id_is_default=" << (intervalsClientId == QStringLiteral("YOUR_CLIENT_ID"))
                 << "secret_is_default=" << (intervalsClientSecret == QStringLiteral("YOUR_CLIENT_SECRET"));

        // Do manual token exchange like Strava does in replyDataReceived
        // Use the existing intervalsicuManager (already created with SSL configured)
        QString urlstr = QStringLiteral("https://intervals.icu/api/oauth/token");

#ifndef STRINGIFY
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
#endif

        QUrlQuery params;
        params.addQueryItem(QStringLiteral("client_id"), intervalsClientId);
#ifdef INTERVALSICU_CLIENT_SECRET_S
        params.addQueryItem(QStringLiteral("client_secret"), intervalsClientSecret);
#endif
        params.addQueryItem(QStringLiteral("code"), intervalsicuAuthCode);
        params.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));

        // Explicit redirect_uri required by Intervals.icu token endpoint
        const QUrl redirectUri = intervalsicuReplyHandler ? intervalsicuReplyHandler->callback()
                                                          : QUrl(QStringLiteral("http://127.0.0.1:8485/"));
        params.addQueryItem(QStringLiteral("redirect_uri"), redirectUri.toString());

        QByteArray data = params.query(QUrl::FullyEncoded).toUtf8();
        QUrl url(urlstr);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));

        qDebug() << "Intervals.icu: Sending token exchange request";

        // Use existing intervalsicuManager which is already configured with SSL/TLS
        if (!intervalsicuManager) {
            intervalsicuManager = new QNetworkAccessManager(this);
        }
        QNetworkReply *reply = intervalsicuManager->post(request, data);

        // Handle SSL errors - ignore them like Strava does
        connect(reply, &QNetworkReply::sslErrors, this, [reply](const QList<QSslError> &errors) {
            qDebug() << "Intervals.icu: SSL errors - ignoring:" << errors.size() << "error(s)";
            reply->ignoreSslErrors();
        });

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            QByteArray response = reply->readAll();

            if (reply->error() != QNetworkReply::NoError) {
                qDebug() << "Intervals.icu: Network error:" << reply->error();
                qDebug() << "Intervals.icu: Error string:" << reply->errorString();
                qDebug() << "Intervals.icu: HTTP status:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                qDebug() << "Intervals.icu: Error response body:" << QString::fromUtf8(response);
                setToastRequested(QObject::tr("Intervals.icu: Authentication failed"));
                reply->deleteLater();
                return;
            }

            int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            qDebug() << "Intervals.icu: Token exchange status code:" << statusCode;

            if (statusCode == 200) {
                QJsonDocument jsonResponse = QJsonDocument::fromJson(response);
                QJsonObject obj = jsonResponse.object();

                QSettings settings;
                if (obj.contains("access_token")) {
                    QString accessToken = obj["access_token"].toString();
                    settings.setValue(QZSettings::intervalsicu_accesstoken, accessToken);
                    qDebug() << "Intervals.icu: Access token saved";

                    if (obj.contains("refresh_token")) {
                        QString refreshToken = obj["refresh_token"].toString();
                        settings.setValue(QZSettings::intervalsicu_refreshtoken, refreshToken);
                        qDebug() << "Intervals.icu: Refresh token saved";
                    }

                    if (obj.contains("athlete")) {
                        QJsonObject athlete = obj["athlete"].toObject();
                        QString athleteId = athlete["id"].toString();
                        settings.setValue(QZSettings::intervalsicu_athlete_id, athleteId);
                        intervalsicuAthleteId = athleteId;
                        qDebug() << "Intervals.icu: Athlete ID saved";
                    }

                    // Close WebView and show success popup
                    intervalsicuAuthWebVisible = false;
                    intervalsicuWebVisibleChanged(intervalsicuAuthWebVisible);
                    setGeneralPopupVisible(true);

                    qDebug() << "Intervals.icu: Authentication completed successfully";
                } else {
                    qDebug() << "Intervals.icu: No access_token in response";
                    setToastRequested(QObject::tr("Intervals.icu: Authentication failed"));
                }
            } else {
                qDebug() << "Intervals.icu: Token exchange failed with status" << statusCode;
                setToastRequested(QObject::tr("Intervals.icu: Error %1").arg(statusCode));
            }

            reply->deleteLater();
        });
    }

    if (values.contains("error")) {
        QString error = values.value("error").toString();
        QString errorDesc = values.value("error_description").toString();
        qDebug() << "Intervals.icu: OAuth error occurred";
        setToastRequested(QObject::tr("Intervals.icu error: %1").arg(error));
    }
}

void homeform::replyDataReceivedIntervalsICU(const QByteArray &v) {
    qDebug() << "Intervals.icu: replyDataReceived";

    QSettings settings;
    QJsonDocument jsonResponse = QJsonDocument::fromJson(v);
    QJsonObject obj = jsonResponse.object();

    if (obj.contains("access_token")) {
        QString accessToken = obj["access_token"].toString();
        settings.setValue(QZSettings::intervalsicu_accesstoken, accessToken);
        qDebug() << "Intervals.icu: Access token saved";

        if (obj.contains("refresh_token")) {
            QString refreshToken = obj["refresh_token"].toString();
            settings.setValue(QZSettings::intervalsicu_refreshtoken, refreshToken);
            qDebug() << "Intervals.icu: Refresh token saved";
        }

        if (obj.contains("athlete")) {
            QJsonObject athlete = obj["athlete"].toObject();
            QString athleteId = athlete["id"].toString();
            settings.setValue(QZSettings::intervalsicu_athlete_id, athleteId);
            qDebug() << "Intervals.icu: Athlete ID saved:" << athleteId;
        }
    }
}

void homeform::intervalsicu_refreshtoken() {
    QSettings settings;

    if (settings.value(QZSettings::intervalsicu_refreshtoken).toString().isEmpty()) {
        qDebug() << "No Intervals.icu refresh token available";
        return;
    }

    QNetworkRequest request(QUrl(QStringLiteral("https://intervals.icu/api/oauth/token")));
    request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");

    const QString intervalsClientId = normalizeOAuthMacroValue(QStringLiteral(INTERVALSICU_CLIENT_ID_S));
    const QString intervalsClientSecret = normalizeOAuthMacroValue(QStringLiteral(INTERVALSICU_CLIENT_SECRET_S));

    QString data;
    data += QStringLiteral("client_id=") + intervalsClientId;
    data += QStringLiteral("&client_secret=") + intervalsClientSecret;
    data += QStringLiteral("&refresh_token=") + settings.value(QZSettings::intervalsicu_refreshtoken).toString();
    data += QStringLiteral("&grant_type=refresh_token");

    if (intervalsicuManager) {
        delete intervalsicuManager;
        intervalsicuManager = nullptr;
    }
    intervalsicuManager = new QNetworkAccessManager(this);
    QNetworkReply *reply = intervalsicuManager->post(request, data.toLatin1());

    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    QByteArray response = reply->readAll();
    QJsonDocument jsonResponse = QJsonDocument::fromJson(response);
    QJsonObject obj = jsonResponse.object();

    if (obj.contains("access_token")) {
        settings.setValue(QZSettings::intervalsicu_accesstoken, obj["access_token"].toString());
        if (obj.contains("refresh_token")) {
            settings.setValue(QZSettings::intervalsicu_refreshtoken, obj["refresh_token"].toString());
        }
        qDebug() << "Intervals.icu token refreshed successfully";
    } else {
        qDebug() << "Intervals.icu refresh HTTP status:"
                 << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        qDebug() << "Intervals.icu refresh error string:" << reply->errorString();
        qDebug() << "Intervals.icu refresh response body:" << QString::fromUtf8(response);
        qDebug() << "Intervals.icu token refresh failed";
    }
}

void homeform::intervalsicu_upload_file_prepare() {
    qDebug() << "Intervals.icu upload prepare:" << lastFitFileSaved;
    QFile f(lastFitFileSaved);
    if (!f.open(QFile::OpenModeFlag::ReadOnly)) {
        qDebug() << "Failed to open FIT file for Intervals.icu upload";
        return;
    }

    QByteArray fitfile = f.readAll();
    f.close();

    intervalsicu_upload_file(fitfile, lastFitFileSaved);
}

bool homeform::intervalsicu_upload_file(const QByteArray &data, const QString &remotename) {
    intervalsicu_refreshtoken();

    QSettings settings;
    QString token = settings.value(QZSettings::intervalsicu_accesstoken).toString();
    QString athleteId = settings.value(QZSettings::intervalsicu_athlete_id).toString();

    if (token.isEmpty()) {
        qDebug() << "Intervals.icu: No access token available";
        setToastRequested(QObject::tr("Intervals.icu: Not authenticated"));
        return false;
    }

    if (athleteId.isEmpty()) {
        qDebug() << "Intervals.icu: No athlete ID available";
        setToastRequested(QObject::tr("Intervals.icu: No athlete ID configured"));
        return false;
    }

    QUrl url(QString("https://intervals.icu/api/v1/athlete/%1/activities").arg(athleteId));
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", QString("Bearer %1").arg(token).toUtf8());

    QString boundary = QVariant(QRandomGenerator::global()->generate()).toString() +
                       QVariant(QRandomGenerator::global()->generate()).toString() +
                       QVariant(QRandomGenerator::global()->generate()).toString();

    QHttpMultiPart *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    multiPart->setBoundary(boundary.toLatin1());

    // Build activity name
    QString prefix = QStringLiteral("");
    if (settings.value(QZSettings::intervalsicu_date_prefix, QZSettings::default_intervalsicu_date_prefix).toBool()) {
        prefix = QDate::currentDate().toString(Qt::TextDate) + " ";
    }

    QString activityName;
    if (!stravaPelotonActivityName.isEmpty()) {
        activityName = stravaPelotonActivityName + QStringLiteral(" - ") + stravaPelotonInstructorName;
    } else {
        if (bluetoothManager && bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == TREADMILL) {
                activityName = prefix + QStringLiteral("Run");
            } else if (bluetoothManager->device()->deviceType() == ROWING) {
                activityName = prefix + QStringLiteral("Row");
            } else {
                activityName = prefix + QStringLiteral("Ride");
            }
        } else {
            activityName = prefix + uploadActivityLabelFromFitFile(remotename);
        }
    }

    QString suffix = settings.value(QZSettings::intervalsicu_suffix, QZSettings::default_intervalsicu_suffix).toString();
    if (!suffix.isEmpty()) {
        activityName += " " + suffix;
    }

    // Add activity name
    if (!activityName.isEmpty()) {
        QHttpPart namePart;
        namePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                          QVariant(QStringLiteral("form-data; name=\"name\"")));
        namePart.setBody(activityName.toUtf8());
        multiPart->append(namePart);
    }

    // Add description if available
    if (!activityDescription.isEmpty()) {
        QHttpPart descPart;
        descPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                          QVariant(QStringLiteral("form-data; name=\"description\"")));
        descPart.setBody(activityDescription.toUtf8());
        multiPart->append(descPart);
    }

    // Add file
    QString filename = QFileInfo(remotename).fileName();
    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QStringLiteral("application/octet-stream")));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                      QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"") + filename + QStringLiteral("\"")));
    filePart.setBody(data);
    multiPart->append(filePart);

    if (intervalsicuManager) {
        delete intervalsicuManager;
        intervalsicuManager = nullptr;
    }
    intervalsicuManager = new QNetworkAccessManager(this);
    replyIntervalsICU = intervalsicuManager->post(request, multiPart);

    connect(replyIntervalsICU, &QNetworkReply::uploadProgress,
            [](qint64 bytesSent, qint64 bytesTotal) {
                qDebug() << "Intervals.icu upload progress:" << bytesSent << "/" << bytesTotal;
            });

    connect(replyIntervalsICU, &QNetworkReply::finished,
            this, &homeform::writeFileCompletedIntervalsICU);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 13, 0))
    connect(replyIntervalsICU, &QNetworkReply::errorOccurred,
            this, &homeform::errorOccurredUploadIntervalsICU);
#endif

    qDebug() << "Intervals.icu upload started (OAuth)";
    return true;
}

void homeform::writeFileCompletedIntervalsICU() {
    qDebug() << "Intervals.icu upload completed!";

    QNetworkReply *reply = static_cast<QNetworkReply *>(QObject::sender());
    QByteArray response = reply->readAll();

    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (statusCode >= 200 && statusCode < 300) {
        setToastRequested(QObject::tr("Intervals.icu upload successful!"));
    } else {
        // Keep the debug log in English: it is read by a human when a user sends it (#5188). Translate only the toast.
        qDebug() << "Intervals.icu upload failed (HTTP" << statusCode << ")" << response;
        setToastRequested(QObject::tr("Intervals.icu upload failed (HTTP %1)").arg(statusCode));
    }

    reply->deleteLater();
}

void homeform::errorOccurredUploadIntervalsICU(QNetworkReply::NetworkError code) {
    qDebug() << "Intervals.icu upload error details:";
    qDebug() << "Error code:" << code;

    if (replyIntervalsICU) {
        qDebug() << "Error string:" << replyIntervalsICU->errorString();
        qDebug() << "HTTP status code:" << replyIntervalsICU->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        setToastUntilTapped(QObject::tr("Intervals.icu upload failed: %1").arg(replyIntervalsICU->errorString()));
    } else {
        setToastUntilTapped(QObject::tr("Intervals.icu upload failed"));
    }
}

void homeform::intervalsicu_download_todays_workout_clicked() {
    qDebug() << "Intervals.icu: Download today's workout requested";
    intervalsicu_download_todays_workout();
}

void homeform::intervalsicu_download_todays_workout() {
    QSettings settings;
    QString athleteId = settings.value(QZSettings::intervalsicu_athlete_id).toString();

    if (athleteId.isEmpty()) {
        qDebug() << "Intervals.icu: No athlete ID configured";
        setToastRequested(QObject::tr("Intervals.icu: Configure athlete ID first"));
        return;
    }

    // Get today's date in ISO format (YYYY-MM-DD)
    QString today = QDate::currentDate().toString(Qt::ISODate);

    // Build API URL to get today's events
    // API: GET /api/v1/athlete/{id}/events?oldest={date}&newest={date}&category=WORKOUT
    QString urlString = QString("https://intervals.icu/api/v1/athlete/%1/events?oldest=%2&newest=%2&category=WORKOUT")
                        .arg(athleteId)
                        .arg(today);

    QUrl url(urlString);
    QNetworkRequest request(url);

    // Set OAuth authentication
    intervalsicu_refreshtoken();
    QString token = settings.value(QZSettings::intervalsicu_accesstoken).toString();
    if (token.isEmpty()) {
        qDebug() << "Intervals.icu: No access token available";
        setToastRequested(QObject::tr("Intervals.icu: Please authenticate first"));
        return;
    }
    request.setRawHeader("Authorization", QString("Bearer %1").arg(token).toUtf8());

    if (intervalsicuManager) {
        delete intervalsicuManager;
        intervalsicuManager = nullptr;
    }
    intervalsicuManager = new QNetworkAccessManager(this);

    QNetworkReply *reply = intervalsicuManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, athleteId]() {
        intervalsicu_download_workout_completed(reply);
    });

    qDebug() << "Intervals.icu: Requesting workouts for" << today;
    setToastRequested(QObject::tr("Downloading workout from Intervals.icu..."));
}

void homeform::intervalsicu_download_workout_completed(QNetworkReply *reply) {
    QByteArray response = reply->readAll();
    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    qDebug() << "Intervals.icu: Download response status:" << statusCode;

    if (statusCode != 200) {
        // Keep the debug log in English: it is read by a human when a user sends it (#5188). Translate only the toast.
        qDebug() << "Intervals.icu: failed to get workouts (HTTP" << statusCode << ")";
        setToastRequested(QObject::tr("Intervals.icu: %1")
                              .arg(QObject::tr("Failed to get workouts (HTTP %1)").arg(statusCode)));
        reply->deleteLater();
        return;
    }

    // Parse JSON response
    QJsonDocument jsonDoc = QJsonDocument::fromJson(response);
    if (!jsonDoc.isArray()) {
        qDebug() << "Intervals.icu: Invalid response format";
        setToastRequested(QObject::tr("Intervals.icu: Invalid response"));
        reply->deleteLater();
        return;
    }

    QJsonArray events = jsonDoc.array();
    if (events.isEmpty()) {
        qDebug() << "Intervals.icu: No workouts planned for today";
        setToastRequested(QObject::tr("No workouts planned for today on Intervals.icu"));
        reply->deleteLater();
        return;
    }

    qDebug() << "Intervals.icu: Found" << events.size() << "workout(s) for today";

    // Process each workout
    QSettings settings;
    QString athleteId = settings.value(QZSettings::intervalsicu_athlete_id).toString();
    QString token = settings.value(QZSettings::intervalsicu_accesstoken).toString();

    int downloadCount = 0;
    for (const QJsonValue &eventValue : events) {
        QJsonObject event = eventValue.toObject();

        // Get event ID and name
        int eventId = event["id"].toInt();
        QString workoutName = event["name"].toString();

        if (workoutName.isEmpty()) {
            workoutName = QString("Workout_%1").arg(eventId);
        }

        qDebug() << "Intervals.icu: Downloading workout" << eventId << "-" << workoutName;

        // Build download URL for ZWO format
        QString downloadUrl = QString("https://intervals.icu/api/v1/athlete/%1/events/%2/download.zwo")
                              .arg(athleteId)
                              .arg(eventId);

        QUrl downloadUrlObj(downloadUrl);
        QNetworkRequest downloadRequest(downloadUrlObj);

        // Set OAuth authentication
        downloadRequest.setRawHeader("Authorization", QString("Bearer %1").arg(token).toUtf8());

        QNetworkAccessManager *downloadManager = new QNetworkAccessManager(this);
        QNetworkReply *downloadReply = downloadManager->get(downloadRequest);

        connect(downloadReply, &QNetworkReply::finished, this, [this, downloadReply, workoutName, event, eventId]() {
            QByteArray zwoContent = downloadReply->readAll();
            int statusCode = downloadReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

            if (statusCode == 200 && !zwoContent.isEmpty()) {
                // Create intervals-icu subdirectory in training folder
                QString trainingDir = homeform::getWritableAppDir() + QStringLiteral("training");
                QString intervalsDir = trainingDir + QStringLiteral("/intervals-icu");

                QDir dir;
                if (!dir.exists(intervalsDir)) {
                    dir.mkpath(intervalsDir);
                    qDebug() << "Intervals.icu: Created directory" << intervalsDir;
                }

                // Sanitize filename
                QString safeName = safeFileName(workoutName, QStringLiteral("Workout"));

                // Add date prefix
                QString today = QDate::currentDate().toString("yyyy-MM-dd");
                const QString sportSuffix = intervalsWorkoutFileSuffix(event, zwoContent);
                QString filename = QString("%1/%2_%3_%4.zwo").arg(intervalsDir).arg(today).arg(safeName).arg(sportSuffix);

                // Save ZWO file
                QFile file(filename);
                if (file.open(QIODevice::WriteOnly)) {
                    file.write(zwoContent);
                    file.close();
                    qDebug() << "Intervals.icu: Workout saved to" << filename;
                    setToastRequested(QObject::tr("Workout saved: %1").arg(safeName));
                } else {
                    qDebug() << "Intervals.icu: Failed to save workout to" << filename;
                    setToastRequested(QObject::tr("Failed to save workout file"));
                }
            } else {
                qDebug() << "Intervals.icu: Failed to download workout" << eventId << "- HTTP" << statusCode;
            }

            downloadReply->deleteLater();
        });

        downloadCount++;
    }

    if (downloadCount > 0) {
        QString msg = QString("Downloading %1 workout(s)...").arg(downloadCount);
        qDebug() << "Intervals.icu:" << msg;
    }

    reply->deleteLater();
}

// ========== End Intervals.icu Implementation ==========

#ifdef Q_OS_ANDROID
extern "C" {
    JNIEXPORT void JNICALL
    Java_org_cagnulen_qdomyoszwift_ChannelService_nativeSetResistance(JNIEnv *env, jclass clazz, jint resistance) {
        qDebug() << "Native: ANT+ Setting resistance to:" << resistance;
        
        if (homeform::singleton()->bluetoothManager && homeform::singleton()->bluetoothManager->device()) {
            BLUETOOTH_TYPE deviceType = homeform::singleton()->bluetoothManager->device()->deviceType();
            
            if (deviceType == BIKE || 
                deviceType == ROWING || 
                deviceType == ELLIPTICAL) {
                
                bike* b = dynamic_cast<bike*>(homeform::singleton()->bluetoothManager->device());
                if (b) {
                    resistance_t maxRes = b->maxResistance();
                    resistance_t scaledResistance = (resistance_t)((resistance / 100.0) * maxRes);
                    if (scaledResistance < 1) scaledResistance = 1;
                    if (scaledResistance > maxRes) scaledResistance = maxRes;

                    qDebug() << "Native: ANT+ Max resistance:" << maxRes << "Scaled resistance:" << scaledResistance;

                    b->changeResistance(scaledResistance);
                }
                qDebug() << "Applied ANT+ resistance change:" << resistance;
            } else {
                qDebug() << "Device type does not support resistance change";
            }
        } else {
            qDebug() << "No bluetooth device connected";
        }
    }

    JNIEXPORT void JNICALL
    Java_org_cagnulen_qdomyoszwift_ChannelService_nativeSetPower(JNIEnv *env, jclass clazz, jint power) {
        qDebug() << "Native: ANT+ Setting power to:" << power << "W";
        
        if (homeform::singleton()->bluetoothManager && homeform::singleton()->bluetoothManager->device()) {
            BLUETOOTH_TYPE deviceType = homeform::singleton()->bluetoothManager->device()->deviceType();
            
            if (deviceType == BIKE || 
                deviceType == ROWING || 
                deviceType == ELLIPTICAL ||
                deviceType == TREADMILL) {
                
                homeform::singleton()->bluetoothManager->device()->changePower(power);
                qDebug() << "Applied ANT+ power change:" << power << "W";
            } else {
                qDebug() << "Device type does not support power change";
            }
        } else {
            qDebug() << "No bluetooth device connected";
        }
    }

    JNIEXPORT void JNICALL
    Java_org_cagnulen_qdomyoszwift_ChannelService_nativeSetInclination(JNIEnv *env, jclass clazz, jdouble inclination) {
        qDebug() << "Native: ANT+ Setting inclination to:" << inclination << "%";
        
        if (homeform::singleton()->bluetoothManager && homeform::singleton()->bluetoothManager->device()) {
            BLUETOOTH_TYPE deviceType = homeform::singleton()->bluetoothManager->device()->deviceType();
            
            if (deviceType == BIKE || 
                deviceType == TREADMILL || 
                deviceType == ELLIPTICAL) {
                
                homeform::singleton()->bluetoothManager->device()->changeInclination(inclination, inclination);
                qDebug() << "Applied ANT+ inclination change:" << inclination << "%";
            } else {
                qDebug() << "Device type does not support inclination change";
            }
        } else {
            qDebug() << "No bluetooth device connected";
        }
    }
}
#endif
// Force rebuild for Q_INVOKABLE changes
