#include "templateinfosenderbuilder.h"
#include "fithistorygrade.h"
#include "localipaddress.h"
#include "webtranslation.h"
#include "devices/bike.h"
#include "treadmill.h"
#include <QDirIterator>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QClipboard>
#include <QRegularExpression>
#include <QNetworkInterface>
#include <QStandardPaths>
#include <QTime>
#include <QQmlFile>
#include <algorithm>
#include <limits>
#include <cmath>
#ifdef Q_HTTPSERVER
#include "webserverinfosender.h"
#endif
#include "homeform.h"
#include "tcpclientinfosender.h"
#include "trainprogram.h"
#include "workouttextprocessor.h"
#include "zwiftworkout.h"
#include "workoutimport.h"
#include "qzsettings.h"
#include <chrono>
#ifdef Q_OS_IOS
#include "ios/workout_ai_bridge.h"
#endif

using namespace std::chrono_literals;

namespace {
constexpr int OPEN_ENDED_PREVIEW_SECONDS = 60;

int rowDurationSecondsForPreview(const trainrow &row) {
    const int duration = trainprogram::previewRowDurationSeconds(row);
    if (duration > 0)
        return duration;
    if (trainprogram::isBlockingTransitionRow(row))
        return OPEN_ENDED_PREVIEW_SECONDS;
    return 0;
}

QString openEndedRowLabel(const trainrow &row) {
    if (row.waitForLap)
        return QStringLiteral("Lap");
    if (row.HRabove > 0)
        return QStringLiteral("HR >%1 bpm").arg(row.HRabove);
    if (row.HRbelow > 0)
        return QStringLiteral("HR <%1 bpm").arg(row.HRbelow);
    return QStringLiteral("Open");
}
}

#define TRAINPROGRAM_FIELD_TO_STRING()                                                                      \
    item[QStringLiteral("duration")] = row.duration.toString();                                             \
    item[QStringLiteral("duration_s")] = QTime(0,0,0).secsTo(row.duration);                                 \
    item[QStringLiteral("visual_duration_s")] = rowDurationSecondsForPreview(row);                          \
    item[QStringLiteral("openEnded")] = trainprogram::isBlockingTransitionRow(row) &&                       \
                                        QTime(0,0,0).secsTo(row.duration) == 0;                              \
    item[QStringLiteral("segmentLabel")] = trainprogram::isBlockingTransitionRow(row) &&                    \
                                           QTime(0,0,0).secsTo(row.duration) == 0 ?                          \
                                           openEndedRowLabel(row) : QStringLiteral("");                      \
    item[QStringLiteral("waitForLap")] = row.waitForLap;                                                     \
    item[QStringLiteral("distance")] = row.distance;                                                        \
    item[QStringLiteral("speed")] = row.speed;                                                              \
    item[QStringLiteral("minSpeed")] = row.minSpeed;                                                        \
    item[QStringLiteral("maxSpeed")] = row.maxSpeed;                                                        \
    item[QStringLiteral("maxInclination")] = row.maxInclination; \
    item[QStringLiteral("fanspeed")] = row.fanspeed;                                                        \
    if (row.inclination >= -50) {\
        item[QStringLiteral("inclination")] = row.inclination;\
    }\
    item[QStringLiteral("resistance")] = row.resistance;                                                    \
    item[QStringLiteral("maxResistance")] = row.maxResistance;                                              \
    item[QStringLiteral("mets")] = row.mets;                                                                \
    item[QStringLiteral("pace_intensity")] = row.pace_intensity;                                            \
    item[QStringLiteral("lower_resistance")] = row.lower_resistance;                                        \
    item[QStringLiteral("upper_resistance")] = row.upper_resistance;                                        \
    item[QStringLiteral("requested_peloton_resistance")] = row.requested_peloton_resistance;                \
    item[QStringLiteral("lower_requested_peloton_resistance")] = row.lower_requested_peloton_resistance;    \
    item[QStringLiteral("upper_requested_peloton_resistance")] = row.upper_requested_peloton_resistance;    \
    item[QStringLiteral("power")] = row.power;                                                              \
    item[QStringLiteral("rampIsFtpFraction")] = row.rampIsFtpFraction;                                      \
    item[QStringLiteral("rampPowerFromOriginal")] = row.rampPowerFromOriginal;                               \
    item[QStringLiteral("rampPowerToOriginal")] = row.rampPowerToOriginal;                                   \
    item[QStringLiteral("cadence")] = row.cadence;                                                          \
    item[QStringLiteral("lower_cadence")] = row.lower_cadence;                                              \
    item[QStringLiteral("upper_cadence")] = row.upper_cadence;                                              \
    item[QStringLiteral("forcespeed")] = row.forcespeed;                                                    \
    item[QStringLiteral("loopTimeHR")] = row.loopTimeHR;                                                    \
    item[QStringLiteral("zoneHR")] = row.zoneHR;                                                            \
    item[QStringLiteral("HRmin")] = row.HRmin;                                                              \
    item[QStringLiteral("HRmax")] = row.HRmax;                                                              \
    item[QStringLiteral("pidHRMode")] = trainprogram::pidHrModeToString(row.pidHrMode);\
    item[QStringLiteral("HRabove")] = row.HRabove;                                                          \
    item[QStringLiteral("HRbelow")] = row.HRbelow;                                                          \
    item[QStringLiteral("latitude")] = row.latitude;                                                        \
    item[QStringLiteral("longitude")] = row.longitude;                                                      \
    item[QStringLiteral("altitude")] = row.altitude;                                                        \
    item[QStringLiteral("azimuth")] = row.azimuth;

namespace {
QString sanitizeTrainingProgramName(const QString &input) {
    return homeform::safeFileName(input, QStringLiteral("Workout"));
}

QString uniqueTrainingProgramName(const QString &trainingDir, const QString &baseName) {
    QString candidate = baseName;
    int suffix = 2;
    while (QFile::exists(trainingDir + candidate + QStringLiteral(".xml"))) {
        candidate = QStringLiteral("%1_%2").arg(baseName).arg(suffix++);
    }
    return candidate;
}

} // namespace


QHash<QString, TemplateInfoSenderBuilder *> TemplateInfoSenderBuilder::instanceMap;
TemplateInfoSenderBuilder::TemplateInfoSenderBuilder(QObject *parent) : QObject(parent) {
    engine = new QJSEngine(this);
    engine->installExtensions(QJSEngine::AllExtensions);
    connect(&updateTimer, &QTimer::timeout, this, &TemplateInfoSenderBuilder::onUpdateTimeout);
    updateTimer.setSingleShot(false);
}

TemplateInfoSenderBuilder::~TemplateInfoSenderBuilder() { stop(); }

void TemplateInfoSenderBuilder::onUpdateTimeout() {
    buildContext();
    QHash<QString, TemplateInfoSender *>::Iterator it;
    bool rv;
    for (it = templateInfoMap.begin(); it != templateInfoMap.end(); it++) {
        rv = it.value()->update(engine);
        if (!rv) {
            qDebug() << QStringLiteral("Error updating") << it.key() << QStringLiteral("template");
        }
    }
}

void TemplateInfoSenderBuilder::stop() {
    updateTimer.stop();
    QHash<QString, TemplateInfoSender *>::Iterator it;
    for (it = templateInfoMap.begin(); it != templateInfoMap.end(); it++) {
        it.value()->stop();
    }
}

TemplateInfoSenderBuilder *TemplateInfoSenderBuilder::getInstance(const QString &idInfo, const QStringList &folders,
                                                                  QObject *parent) {
    TemplateInfoSenderBuilder *instance = instanceMap.value(idInfo, nullptr);
    if (instance) {
        return instance;
    } else {
        instance = new TemplateInfoSenderBuilder(parent);
        instance->load(idInfo, folders);
        return instance;
    }
}

bool TemplateInfoSenderBuilder::validFileTemplateType(const QString &tp) const { return tp == TEMPLATE_TYPE_TCPCLIENT; }

void TemplateInfoSenderBuilder::createTemplatesFromFolder(const QString &idInfo, const QString &folder,
                                                          QStringList &dirTemplates) {
    QSettings settings;
    QDirIterator it(folder);
    QString content, templateId;
    // QString tempType; // NOTE: clazy-unused-non-triviak-variable
    QString fileName, filePath;
    QFileInfo fileInfo;
    while (it.hasNext()) {
        filePath = it.next();
        fileInfo = it.fileInfo();
        if (fileInfo.isFile() && fileInfo.completeSuffix() == QStringLiteral("qzt") &&
            (fileName = it.fileName()).length() > 4) {
            qDebug() << QStringLiteral("Template File Found") << filePath;
            QFile f(filePath);
            if (!f.open(QFile::ReadOnly | QFile::Text)) {
                continue;
            }
            QTextStream in(&f);
            if (f.size() && !(content = in.readAll()).isEmpty()) {
                templateId = fileName.left(fileName.length() - 4);
                int idx = templateId.lastIndexOf(QStringLiteral("-"));
                if (idx > 0) {
                    QString tempType = templateId.mid(idx + 1);
                    templateId = templateId.mid(0, idx);
                    templateId = idInfo + "_" + templateId;
                    qDebug() << QStringLiteral("Template type") << tempType << QStringLiteral(" id") << templateId;
                    templateFilesList.insert(templateId, filePath);
                    QString savedType =
                        settings.value(QStringLiteral("template_") + templateId + QStringLiteral("_type"), QString())
                            .toString();
                    if (savedType != tempType && validFileTemplateType(tempType)) {
                        settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_enabled"), false);
                        settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_type"), tempType);
                    } else if (settings
                                   .value(QStringLiteral("template_") + templateId + QStringLiteral("_enabled"), false)
                                   .toBool()) {
                        newTemplate(templateId, tempType, content);
                    } else {
                        qDebug() << QStringLiteral("Template") << templateId
                                 << QStringLiteral(" is disabled: not created");
                    }
                }
            }
        } else if (fileInfo.isDir()) {
            int idx = filePath.lastIndexOf('/');
            QString pathEl = idx < 0 ? filePath : filePath.mid(idx + 1);
            if (pathEl != QStringLiteral(".") && pathEl != QStringLiteral("..") && !dirTemplates.contains(pathEl)) {
                qDebug() << QStringLiteral("Template Dir Found") << filePath;
                dirTemplates += pathEl;
            }
        }
    }
}

void TemplateInfoSenderBuilder::load(const QString &idInfo, const QStringList &folders) {
    QSettings settings;
    stop();
    masterId = idInfo;
    foldersToLook = folders;
    templateInfoMap.clear();
    templateFilesList.clear();
    QStringList globalIdList, globalFolderList;
    int startIdIndex = 0;
    for (auto &tdir : folders) {
        qDebug() << QStringLiteral("Load start from") << tdir;
        startIdIndex = globalIdList.size();
        createTemplatesFromFolder(idInfo, tdir, globalIdList);
        for (int i = startIdIndex; i < globalIdList.size(); i++)
            globalFolderList.append(tdir + "/" + globalIdList.at(i));
    }
    if (!globalFolderList.isEmpty()) {
        QStringList addressList;
        qDebug() << QStringLiteral("Folder List") << globalFolderList;
        for (const QHostAddress &address : localipaddress::allIPv4()) {
            addressList += address.toString();
        }
        qDebug() << QStringLiteral("addressList ") << addressList;
        QString templateId = idInfo + "_" + QStringLiteral(TEMPLATE_PRIVATE_WEBSERVER_ID);
        settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_ips"), addressList);
        templateFilesList.insert(templateId, TEMPLATE_TYPE_WEBSERVER);
        QString temptype =
            settings.value(QStringLiteral("template_") + templateId + QStringLiteral("_type"), QString()).toString();
        settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_folders"), globalFolderList);
        settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_ips"), addressList);
        if (temptype != TEMPLATE_TYPE_WEBSERVER) {
            settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_type"),
                              QString(TEMPLATE_TYPE_WEBSERVER));
            settings.setValue(QStringLiteral("template_") + templateId + QStringLiteral("_enabled"), false);
        } else if (settings.value(QStringLiteral("template_") + templateId + QStringLiteral("_enabled"), false)
                       .toBool()) {
            newTemplate(templateId, TEMPLATE_TYPE_WEBSERVER,
                        QStringLiteral("JSON.stringify({msg: \"workout\", content: this.workout})"));
        } else {
            qDebug() << QStringLiteral("Template") << templateId << QStringLiteral(" is disabled: not created");
        }
    }
    qDebug() << QStringLiteral("Setting template_ids") << templateFilesList.keys();
    settings.setValue(QStringLiteral("template_") + idInfo + QStringLiteral("_ids"),
                      QStringList(templateFilesList.keys()));
}

TemplateInfoSender *TemplateInfoSenderBuilder::newTemplate(const QString &id, const QString &tp,
                                                           const QString &dataTempl) {
    TemplateInfoSender *tempInfo = nullptr;
#ifdef Q_HTTPSERVER
    if (tp == TEMPLATE_TYPE_WEBSERVER) {
        tempInfo = new WebServerInfoSender(id, this);
    } else
#endif
        if (tp == TEMPLATE_TYPE_TCPCLIENT) {
        tempInfo = new TcpClientInfoSender(id, this);
    }
    if (tempInfo) {
        TemplateInfoSender *old;
        if ((old = templateInfoMap.value(id, 0))) {
            delete old;
        }
        qDebug() << QStringLiteral("Template Registered") << id << QStringLiteral(" type") << tp
                 << QStringLiteral(" Template") << dataTempl;
        templateInfoMap.insert(id, tempInfo);
        tempInfo->init(dataTempl);
        connect(tempInfo, &TemplateInfoSender::onDataReceived, this, &TemplateInfoSenderBuilder::onDataReceived);
    }
    return tempInfo;
}

void TemplateInfoSenderBuilder::reinit() { load(masterId, foldersToLook); }

void TemplateInfoSenderBuilder::clearSessionArray() {
    int len = sessionArray.count();
    for (int i = 0; i < len; i++) {
        sessionArray.removeAt(0);
    }
}

void TemplateInfoSenderBuilder::clearPreviewSessionArray() {
    int len = previewSessionArray.count();
    for (int i = 0; i < len; i++) {
        previewSessionArray.removeAt(0);
    }
}

void TemplateInfoSenderBuilder::start(bluetoothdevice *dev) {
    device = nullptr;
    clearSessionArray();
    buildContext(true);
    device = dev;
    activityDescription = QLatin1String("");
    updateTimer.start(1s);
}

QStringList TemplateInfoSenderBuilder::templateIdList() const { return templateFilesList.keys(); }

void TemplateInfoSenderBuilder::onGetSettings(const QJsonValue &val, TemplateInfoSender *tempSender) {
    QJsonObject outObj;
    QSettings settings;
    QStringList keys = settings.allKeys();
    QJsonValue keys_req;
    QJsonArray keys_arr;
    QVariantList keys_to_retrieve;
    if (val.isObject() && (keys_req = val.toObject()[QStringLiteral("keys")]).isArray() &&
        !(keys_arr = keys_req.toArray()).isEmpty()) {
        keys_to_retrieve = keys_arr.toVariantList();
        QString key;
        for (auto &kk : keys_to_retrieve) {
            key = kk.toString();
            if (key.startsWith(QStringLiteral("$"))) {
                outObj.insert(key, 1);
                QRegExp regex(key.mid(1));
                for (auto &keypresent : settings.allKeys()) {
                    if (regex.indexIn(keypresent) >= 0 && !QZSettings::isSensitiveSettingKey(keypresent)) {
                        outObj.insert(keypresent, QJsonValue::fromVariant(settings.value(keypresent)));
                    }
                }
            } else if (QZSettings::isSensitiveSettingKey(key)) {
                continue;
            } else if (settings.contains(key)) {
                outObj.insert(key, QJsonValue::fromVariant(settings.value(key)));
            } else {
                outObj.insert(key, QJsonValue());
            }
        }
    } else {
        for (auto &key : settings.allKeys()) {
            if (!QZSettings::isSensitiveSettingKey(key)) {
                outObj.insert(key, QJsonValue::fromVariant(settings.value(key)));
            }
        }
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_getsettings");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetResistance(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject obj, outObj;
    QJsonValue resVal;
    outObj[QStringLiteral("value")] = QJsonValue(QJsonValue::Null);
    if (device && msgContent.isObject() && (obj = msgContent.toObject()).contains(QStringLiteral("value")) &&
        (resVal = msgContent[QStringLiteral("value")]).isDouble()) {
        BLUETOOTH_TYPE tp = device->deviceType();
        if (tp == BIKE || tp == ROWING) {
            int res;
            if ((res = resVal.toInt()) >= 0 && res < std::numeric_limits<resistance_t>::max()) {
                ((bike *)device)->changeResistance((resistance_t)res);
                outObj[QStringLiteral("value")] = res;
            }
        } else {
            double resd;
            ((treadmill *)device)->changeInclination(resVal.toDouble(), resd = resVal.toDouble());
            outObj[QStringLiteral("value")] = resd;
        }
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setresistance");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetFanSpeed(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject obj, outObj;
    QJsonValue resVal;
    int res;
    outObj[QStringLiteral("value")] = QJsonValue(QJsonValue::Null);
    if (device && msgContent.isObject() && (obj = msgContent.toObject()).contains(QStringLiteral("value")) &&
        (resVal = msgContent[QStringLiteral("value")]).isDouble() && (res = resVal.toInt()) >= 0 && res < 255) {
        outObj[QStringLiteral("value")] = res;
        ((bike *)device)->changeFanSpeed((uint8_t)res);
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setfanspeed");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetPower(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject obj, outObj;
    QJsonValue resVal;
    outObj[QStringLiteral("value")] = QJsonValue(QJsonValue::Null);
    if (device && msgContent.isObject() && (obj = msgContent.toObject()).contains(QStringLiteral("value")) &&
        (resVal = msgContent[QStringLiteral("value")]).isDouble() &&
        (device->deviceType() == BIKE || device->deviceType() == ROWING)) {
        int val;
        if ((val = resVal.toInt()) > 0) {
            ((bike *)device)->changePower((uint32_t)val);
            outObj[QStringLiteral("value")] = val;
        }
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setpower");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetCadence(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject obj, outObj;
    QJsonValue resVal;
    outObj[QStringLiteral("value")] = QJsonValue(QJsonValue::Null);
    if (device && msgContent.isObject() && (obj = msgContent.toObject()).contains(QStringLiteral("value")) &&
        (resVal = msgContent[QStringLiteral("value")]).isDouble() &&
        (device->deviceType() == BIKE || device->deviceType() == ROWING)) {
        int val;
        if ((val = resVal.toInt()) > 0) {
            ((bike *)device)->changeCadence((uint16_t)val);
            outObj[QStringLiteral("value")] = val;
        }
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setcadence");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetSpeed(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject obj, outObj;
    QJsonValue resVal;
    double vald;
    outObj[QStringLiteral("value")] = QJsonValue(QJsonValue::Null);
    if (device && msgContent.isObject() && (obj = msgContent.toObject()).contains(QStringLiteral("value")) &&
        (resVal = msgContent[QStringLiteral("value")]).isDouble() &&
        device->deviceType() == TREADMILL && (vald = resVal.toDouble()) >= 0) {
        ((treadmill *)device)->changeSpeed(vald);
        outObj[QStringLiteral("value")] = vald;
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setspeed");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetDifficult(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject obj, outObj;
    QJsonValue resVal;
    outObj[QStringLiteral("value")] = QJsonValue(QJsonValue::Null);
    double vald;
    if (device && msgContent.isObject() && (obj = msgContent.toObject()).contains(QStringLiteral("value")) &&
        (resVal = msgContent[QStringLiteral("value")]).isDouble() && (vald = resVal.toDouble()) >= 0) {
        device->setDifficult(vald);
        outObj[QStringLiteral("value")] = vald;
    }
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setdifficult");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSetSettings(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    if (!msgContent.isObject()) {
        return;
    }
    QJsonObject obj = msgContent.toObject();
    QStringList keys = obj.keys();
    QJsonValue val;
    QVariant valConv;
    QVariant settingVal;
    QJsonObject outObj;
    QSettings settings;
    for (auto &key : keys) {
        if (QZSettings::isSensitiveSettingKey(key)) {
            continue;
        }
        val = obj[key];
        valConv = val.toVariant();
        if (settings.contains(key)) {
            settingVal = settings.value(key);
            if (valConv.type() != settingVal.type() && valConv.canConvert(settingVal.type())) {
                // QSettings backends don't always round-trip the original type (e.g. bool
                // coming back as QString/int), so coerce instead of silently dropping the update.
                valConv.convert(settingVal.type());
            }
        }
        settings.setValue(key, valConv);
        outObj.insert(key, QJsonValue::fromVariant(valConv));
    }
    settings.sync();
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_setsettings");
    main[QStringLiteral("content")] = outObj;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onLoadTrainingPrograms(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject main;
    QJsonArray outArr;
    QJsonObject outObj;

    // Get path from content
    QString path;
    QJsonObject content = msgContent.toObject();
    if (content.contains(QStringLiteral("path"))) {
        path = content.value(QStringLiteral("path")).toString();
    }

    // Build full directory path
    QString basePath = homeform::getWritableAppDir() + QStringLiteral("training");
    QString fullPath = path.isEmpty() ? basePath : (basePath + QStringLiteral("/") + path);

    // The Workout Editor needs to see workouts saved in source/type subfolders
    // such as ride/Garmin and run/Garmin, not only files in training/.
    QDirIterator it(fullPath,
                    QStringList() << QStringLiteral("*.xml") << QStringLiteral("*.zwo")
                                  << QStringLiteral("*.fit") << QStringLiteral("*.FIT"),
                    QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    QList<QFileInfo> files;
    while (it.hasNext()) {
        it.next();
        files.append(it.fileInfo());
    }
    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.absoluteFilePath().compare(b.absoluteFilePath(), Qt::CaseInsensitive) < 0;
    });

    QDir baseDir(basePath);
    for (const QFileInfo &fileInfo : qAsConst(files)) {
        QString relativePath = baseDir.relativeFilePath(fileInfo.absoluteFilePath());
        relativePath.replace(QStringLiteral("\\"), QStringLiteral("/"));

        QJsonObject item;
        item[QStringLiteral("name")] = relativePath;
        item[QStringLiteral("fileName")] = fileInfo.fileName();
        item[QStringLiteral("relativePath")] = relativePath;
        item[QStringLiteral("isFolder")] = false;
        item[QStringLiteral("path")] = fileInfo.absoluteFilePath();
        item[QStringLiteral("url")] = QUrl::fromLocalFile(fileInfo.absoluteFilePath()).toString();
        outArr.append(item);
    }

    outObj[QStringLiteral("files")] = outArr;
    outObj[QStringLiteral("path")] = path;
    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_loadtrainingprograms");
    main[QStringLiteral("type")] = QStringLiteral("trainingfiles");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGetTrainingProgram(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject main;
    QJsonArray outArr;
    QJsonObject outObj;
    QString fileXml;
    QList<trainrow> lst;
    BLUETOOTH_TYPE programDevice = UNKNOWN;
    const QString requestedUrl = msgContent.toObject().value(QStringLiteral("url")).toString();
    if (!requestedUrl.isEmpty()) {
        // Read a FIT for editing without replacing the active workout or requiring a matching device.
        // Accept only files inside the training directory, including its subfolders.
        const QString root = QDir(homeform::getWritableAppDir() + QStringLiteral("training")).canonicalPath();
        const QFileInfo info(QQmlFile::urlToLocalFileOrQrc(QUrl(requestedUrl)));
        const QString path = info.canonicalFilePath();
        if (!root.isEmpty() && !path.isEmpty() && info.isFile() &&
            path.startsWith(root + QStringLiteral("/")) &&
            info.suffix().compare(QStringLiteral("FIT"), Qt::CaseInsensitive) == 0) {
            lst = workoutimport::load(path, QStringLiteral("FIT"), nullptr, &programDevice);
            fileXml = QDir(root).relativeFilePath(path);
        }
    } else if (homeform::singleton() && homeform::singleton()->trainingProgram()) {
        lst = homeform::singleton()->trainingProgram()->loadedRows;
        programDevice = homeform::singleton()->trainingProgram()->loadedDeviceType;
    }
    if (!lst.isEmpty()) {
        int idx = 0;
        while (idx < lst.size()) {
            const trainrow &curRow = lst[idx];
            if (curRow.rampPowerFromOriginal >= 0.0) {
                double fromOrig = curRow.rampPowerFromOriginal;
                double toOrig = curRow.rampPowerToOriginal;
                bool isFtp = curRow.rampIsFtpFraction;
                trainrow firstRow = curRow;
                int totalSecs = 0;
                while (idx < lst.size() &&
                       lst[idx].rampPowerFromOriginal == fromOrig &&
                       lst[idx].rampPowerToOriginal == toOrig) {
                    totalSecs += QTime(0,0,0).secsTo(lst[idx].duration);
                    idx++;
                }
                QJsonObject item;
                {
                    trainrow compactRow = firstRow;
                    compactRow.duration = QTime(0,0,0).addSecs(totalSecs);
                    compactRow.rampPowerFromOriginal = -1.0;
                    compactRow.rampPowerToOriginal = -1.0;
                    const trainrow &row = compactRow;
                    TRAINPROGRAM_FIELD_TO_STRING();
                }
                item[QStringLiteral("duration")] = QTime(0,0,0).addSecs(totalSecs).toString(QStringLiteral("hh:mm:ss"));
                if (isFtp) {
                    item[QStringLiteral("powerzonefrom")] = fromOrig;
                    item[QStringLiteral("powerzoneto")] = toOrig;
                    item[QStringLiteral("powerrampunit")] = QStringLiteral("% FTP");
                } else {
                    item[QStringLiteral("powerfrom")] = (int)fromOrig;
                    item[QStringLiteral("powerto")] = (int)toOrig;
                    item[QStringLiteral("powerrampunit")] = QStringLiteral("W");
                }
                outArr.append(item);
            } else {
                QJsonObject item;
                const trainrow &row = curRow;
                TRAINPROGRAM_FIELD_TO_STRING();
                if (!curRow.textEvents.isEmpty()) {
                    QJsonArray textEvents;
                    for (const auto &evt : curRow.textEvents) {
                        QJsonObject textEvent;
                        textEvent[QStringLiteral("timeoffset")] = static_cast<int>(evt.timeoffset);
                        textEvent[QStringLiteral("message")] = evt.message;
                        textEvents.append(textEvent);
                    }
                    item[QStringLiteral("textEvents")] = textEvents;
                }
                outArr.append(item);
                idx++;
            }
        }
        outObj[QStringLiteral("device")] = trainprogram::deviceTypeToXmlKey(programDevice);
    }
    outObj[QStringLiteral("list")] = outArr;
    outObj[QStringLiteral("name")] = fileXml;
    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_gettrainingprogram");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onTrainingProgramPreview(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject content = msgContent.toObject();
    QString urlString = content.value(QStringLiteral("url")).toString();

    if (urlString.isEmpty()) {
        return;
    }

    QUrl url(urlString);
    QString filePath = QQmlFile::urlToLocalFileOrQrc(url);
    QString extension = QFileInfo(filePath).suffix().toUpper();

    // Load the training program - use zwiftworkout::load for ZWO/ZWO-like files
    QList<trainrow> rows;
    QString description, tags;
    QJsonObject main;
    QJsonObject outObj;

    if (extension == QStringLiteral("FIT")) {
        BLUETOOTH_TYPE fitDevice = UNKNOWN;
        rows = workoutimport::load(filePath, extension, &description, &fitDevice);
        outObj[QStringLiteral("device")] = trainprogram::deviceTypeToXmlKey(fitDevice);
    } else if (zwiftworkout::isZwiftWorkoutFile(filePath, extension)) {
        rows = zwiftworkout::load(filePath, &description, &tags);
    } else {
        const BLUETOOTH_TYPE fallback = device ? device->deviceType() : BIKE;
        const BLUETOOTH_TYPE programDevice = trainprogram::xmlDeviceType(filePath, fallback);
        rows = trainprogram::loadXML(filePath, programDevice);
        outObj[QStringLiteral("device")] = trainprogram::deviceTypeToXmlKey(programDevice);
    }

    // Build workout preview data
    QJsonArray watts, speed, inclination, resistance, cadence, segments;

    if (!rows.isEmpty()) {
        // Calculate total duration
        int totalSeconds = 0;
        for (const trainrow &r : rows) {
            totalSeconds += rowDurationSecondsForPreview(r);
        }

        outObj[QStringLiteral("points")] = totalSeconds;
        outObj[QStringLiteral("description")] = description.isEmpty() ? QFileInfo(filePath).baseName() : description;
        outObj[QStringLiteral("tags")] = tags;
        outObj[QStringLiteral("hasOpenEndedSteps")] = false;

        // Build data arrays
        for (const trainrow &r : rows) {
            const int duration = rowDurationSecondsForPreview(r);
            const bool openEnded = trainprogram::isBlockingTransitionRow(r) && QTime(0, 0, 0).secsTo(r.duration) == 0;
            const QString segmentLabel = openEnded ? openEndedRowLabel(r) : QStringLiteral("");
            const int segmentStart = watts.size();

            if (openEnded) {
                outObj[QStringLiteral("hasOpenEndedSteps")] = true;
                QJsonObject segment;
                segment[QStringLiteral("start")] = segmentStart;
                segment[QStringLiteral("duration")] = duration;
                segment[QStringLiteral("end")] = segmentStart + duration;
                segment[QStringLiteral("openEnded")] = true;
                segment[QStringLiteral("label")] = segmentLabel;
                segments.append(segment);
            }

            for (int i = 0; i < duration; i++) {
                int currentSecond = watts.size();

                // Watts
                QJsonObject wattPoint;
                wattPoint[QStringLiteral("x")] = currentSecond;
                wattPoint[QStringLiteral("y")] = r.power;
                if (openEnded) {
                    wattPoint[QStringLiteral("openEnded")] = true;
                    wattPoint[QStringLiteral("segmentLabel")] = segmentLabel;
                }
                watts.append(wattPoint);

                // Speed
                if (r.speed >= 0) {
                    QJsonObject speedPoint;
                    speedPoint[QStringLiteral("x")] = currentSecond;
                    speedPoint[QStringLiteral("y")] = r.speed;
                    if (openEnded) {
                        speedPoint[QStringLiteral("openEnded")] = true;
                        speedPoint[QStringLiteral("segmentLabel")] = segmentLabel;
                    }
                    speed.append(speedPoint);
                }

                // Inclination
                if (r.inclination >= -50) {
                    QJsonObject incPoint;
                    incPoint[QStringLiteral("x")] = currentSecond;
                    incPoint[QStringLiteral("y")] = r.inclination;
                    if (openEnded) {
                        incPoint[QStringLiteral("openEnded")] = true;
                        incPoint[QStringLiteral("segmentLabel")] = segmentLabel;
                    }
                    inclination.append(incPoint);
                }

                // Resistance
                if (r.resistance >= 0) {
                    QJsonObject resPoint;
                    resPoint[QStringLiteral("x")] = currentSecond;
                    resPoint[QStringLiteral("y")] = r.resistance;
                    if (openEnded) {
                        resPoint[QStringLiteral("openEnded")] = true;
                        resPoint[QStringLiteral("segmentLabel")] = segmentLabel;
                    }
                    resistance.append(resPoint);
                }

                // Cadence
                if (r.cadence >= 0) {
                    QJsonObject cadPoint;
                    cadPoint[QStringLiteral("x")] = currentSecond;
                    cadPoint[QStringLiteral("y")] = r.cadence;
                    if (openEnded) {
                        cadPoint[QStringLiteral("openEnded")] = true;
                        cadPoint[QStringLiteral("segmentLabel")] = segmentLabel;
                    }
                    cadence.append(cadPoint);
                }
            }
        }

        // Determine device type
        QString deviceType = QStringLiteral("bike");
        if (speed.size() > 0 && watts.size() == 0) {
            deviceType = QStringLiteral("treadmill");
        } else if (watts.size() == 0 && resistance.size() > 0) {
            deviceType = QStringLiteral("elliptical");
        }

        outObj[QStringLiteral("watts")] = watts;
        outObj[QStringLiteral("speed")] = speed;
        outObj[QStringLiteral("inclination")] = inclination;
        outObj[QStringLiteral("resistance")] = resistance;
        outObj[QStringLiteral("cadence")] = cadence;
        outObj[QStringLiteral("segments")] = segments;
        outObj[QStringLiteral("deviceType")] = deviceType;
    }

    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_trainprogram_preview");
    main[QStringLiteral("type")] = QStringLiteral("workoutpreview");
    QJsonDocument response(main);
    tempSender->send(response.toJson());
}

void TemplateInfoSenderBuilder::onGetWorkoutPreview(TemplateInfoSender *tempSender) {
    if (!homeform::singleton()) {
        return;
    }

    homeform *hf = homeform::singleton();

    // Build workout preview data from homeform properties
    QJsonObject main;
    QJsonObject outObj;
    QJsonArray watts, speed, inclination, resistance, cadence;

    int points = hf->preview_workout_points();

    if (points > 0) {
        QList<double> wattsData = hf->preview_workout_watt();
        QList<double> speedData = hf->preview_workout_speed();
        QList<double> inclinationData = hf->preview_workout_inclination();
        QList<double> resistanceData = hf->preview_workout_resistance();
        QList<double> cadenceData = hf->preview_workout_cadence();

        outObj[QStringLiteral("points")] = points;
        outObj[QStringLiteral("description")] = hf->previewWorkoutDescription();
        outObj[QStringLiteral("tags")] = hf->previewWorkoutTags();

        // Build data arrays with x,y points
        for (int i = 0; i < points; i++) {
            // Watts
            if (i < wattsData.size()) {
                QJsonObject wattPoint;
                wattPoint[QStringLiteral("x")] = i;
                wattPoint[QStringLiteral("y")] = wattsData[i];
                watts.append(wattPoint);
            }

            // Speed
            if (i < speedData.size()) {
                QJsonObject speedPoint;
                speedPoint[QStringLiteral("x")] = i;
                speedPoint[QStringLiteral("y")] = speedData[i];
                speed.append(speedPoint);
            }

            // Inclination
            if (i < inclinationData.size() && inclinationData[i] >= -50) {
                QJsonObject incPoint;
                incPoint[QStringLiteral("x")] = i;
                incPoint[QStringLiteral("y")] = inclinationData[i];
                inclination.append(incPoint);
            }

            // Resistance
            if (i < resistanceData.size()) {
                QJsonObject resPoint;
                resPoint[QStringLiteral("x")] = i;
                resPoint[QStringLiteral("y")] = resistanceData[i];
                resistance.append(resPoint);
            }

            // Cadence
            if (i < cadenceData.size()) {
                QJsonObject cadPoint;
                cadPoint[QStringLiteral("x")] = i;
                cadPoint[QStringLiteral("y")] = cadenceData[i];
                cadence.append(cadPoint);
            }
        }

        // Determine device type
        QString deviceType = QStringLiteral("bike");
        if (speed.size() > 0 && watts.size() == 0) {
            deviceType = QStringLiteral("treadmill");
        } else if (watts.size() == 0 && resistance.size() > 0) {
            deviceType = QStringLiteral("elliptical");
        }

        outObj[QStringLiteral("watts")] = watts;
        outObj[QStringLiteral("speed")] = speed;
        outObj[QStringLiteral("inclination")] = inclination;
        outObj[QStringLiteral("resistance")] = resistance;
        outObj[QStringLiteral("cadence")] = cadence;
        outObj[QStringLiteral("deviceType")] = deviceType;

        // The zones of the power tile, by the FTP of the settings: empty without an FTP
        outObj[QStringLiteral("powerZones")] = QJsonArray::fromVariantList(hf->chartZones(QStringLiteral("watt")));

        // Add miles_unit setting
        QSettings settings;
        outObj[QStringLiteral("miles_unit")] = settings.value(QStringLiteral("miles_unit"), false).toBool();
    }

    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_workoutpreview");
    main[QStringLiteral("type")] = QStringLiteral("workoutpreview");
    QJsonDocument response(main);
    tempSender->send(response.toJson());
}

void TemplateInfoSenderBuilder::onTrainingProgramOpen(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject content = msgContent.toObject();
    QString urlString = content.value(QStringLiteral("url")).toString();

    if (urlString.isEmpty() || !homeform::singleton()) {
        return;
    }

    QUrl url(urlString);
    QMetaObject::invokeMethod(homeform::singleton(), "trainprogram_open_clicked", Qt::QueuedConnection, Q_ARG(QUrl, url));
}

void TemplateInfoSenderBuilder::onTrainingProgramAutostart(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    qDebug() << "[TemplateInfoSenderBuilder] onTrainingProgramAutostart called";
    if (!homeform::singleton()) {
        qDebug() << "[TemplateInfoSenderBuilder] homeform singleton is null!";
        return;
    }

    // Get the QML stack and emit the signal there, so main.qml can intercept it
    // This is important for WorkoutEditor to close properly
    QQmlApplicationEngine *engine = homeform::singleton()->getEngine();
    if (engine && !engine->rootObjects().isEmpty()) {
        QObject *stack = engine->rootObjects().constFirst();
        qDebug() << "[TemplateInfoSenderBuilder] Emitting trainprogram_autostart_requested signal on QML stack";
        QMetaObject::invokeMethod(stack, "trainprogram_autostart_requested", Qt::QueuedConnection);
    } else {
        qDebug() << "[TemplateInfoSenderBuilder] QML stack is null, calling homeform slot directly";
        QMetaObject::invokeMethod(homeform::singleton(), "trainprogram_autostart_requested", Qt::QueuedConnection);
    }
}

void TemplateInfoSenderBuilder::onWorkoutEditorEnv(TemplateInfoSender *tempSender) {
    QJsonObject outObj;
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    outObj[QStringLiteral("miles")] = miles;
    outObj[QStringLiteral("supportsPromptGeneration")] = true;
    outObj[QStringLiteral("dictationHint")] =
        QStringLiteral("You can type or use your mobile keyboard dictation inside the prompt box.");
    outObj[QStringLiteral("ftp")] = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
    if (device) {
        outObj[QStringLiteral("device")] = trainprogram::deviceTypeToXmlKey(device->deviceType());
    } else {
        outObj[QStringLiteral("device")] = QStringLiteral("treadmill");
    }
    outObj[QStringLiteral("translations")] = WebTranslation::translations();
    QJsonObject main;
    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_workouteditor_env");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onWorkoutEditorGenerateFromText(const QJsonValue &msgContent,
                                                                TemplateInfoSender *tempSender) {
    if (!tempSender || !msgContent.isObject()) {
        return;
    }

    const QJsonObject content = msgContent.toObject();
    const QString prompt = content.value(QStringLiteral("prompt")).toString().trimmed();
    const QString deviceKey = content.value(QStringLiteral("device")).toString().trimmed();

    QJsonObject main;
    QJsonObject outObj;

    if (prompt.isEmpty()) {
        outObj[QStringLiteral("error")] = QStringLiteral("Prompt is empty");
        main[QStringLiteral("content")] = outObj;
        main[QStringLiteral("msg")] = QStringLiteral("R_workouteditor_generate_from_text");
        QJsonDocument out(main);
        tempSender->send(out.toJson());
        return;
    }

    WorkoutTextProcessor::Result result;

#ifdef Q_OS_IOS
    char *canonicalJson = nullptr;
    char *providerError = nullptr;
    if (ios_workout_ai_generate_canonical_json(prompt.toUtf8().constData(), deviceKey.toUtf8().constData(),
                                               &canonicalJson, &providerError)) {
        result = WorkoutTextProcessor::fromCanonicalJson(QString::fromUtf8(canonicalJson ? canonicalJson : ""),
                                                         deviceKey);
    }
    QString iosError = providerError ? QString::fromUtf8(providerError) : QString();
    ios_workout_ai_free_string(canonicalJson);
    ios_workout_ai_free_string(providerError);
    if (result.rows.isEmpty()) {
        result = WorkoutTextProcessor::fromPromptFallback(prompt, deviceKey);
        if (!iosError.isEmpty()) {
            result.warning = QStringLiteral("Apple AI unavailable, fallback used: %1").arg(iosError);
        }
    }
#else
    result = WorkoutTextProcessor::fromPromptFallback(prompt, deviceKey);
#endif

    QJsonArray outArr;
    for (const auto &row : result.rows) {
        QJsonObject item;
        TRAINPROGRAM_FIELD_TO_STRING();
        outArr.append(item);
    }

    outObj[QStringLiteral("list")] = outArr;
    outObj[QStringLiteral("name")] =
        sanitizeTrainingProgramName(result.title.isEmpty() ? QStringLiteral("Prompt Workout") : result.title);
    if (!result.warning.isEmpty()) {
        outObj[QStringLiteral("warning")] = result.warning;
    }
    if (result.rows.isEmpty()) {
        outObj[QStringLiteral("error")] = QStringLiteral("Unable to generate a workout from the prompt");
    }

    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_workouteditor_generate_from_text");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onWorkoutEditorStart(const QJsonValue &msgContent,
                                                     TemplateInfoSender *tempSender) {
    QString programName;
    if (msgContent.isObject()) {
        programName = msgContent.toObject().value(QStringLiteral("name")).toString();
    } else if (msgContent.isString()) {
        programName = msgContent.toString();
    }
    if (programName.endsWith(QStringLiteral(".xml"), Qt::CaseInsensitive)) {
        programName.chop(4);
    }
    programName = sanitizeTrainingProgramName(programName);

    QString filename = programName + QStringLiteral(".xml");
    QString fullPath = homeform::getWritableAppDir() + QStringLiteral("training/") + filename;

    bool ok = false;
    if (homeform::singleton()) {
        // Check if file exists
        if (QFile::exists(fullPath) && homeform::singleton()->canStartGeneratedWorkout(QUrl::fromLocalFile(fullPath))) {
            // Use the same approach as workoutmodel.cpp - create QUrl from local file
            QUrl fileUrl = QUrl::fromLocalFile(fullPath);
            homeform::singleton()->trainprogram_open_clicked(fileUrl);

            // Automatically start the workout
            // Check if device is currently paused
            bluetoothdevice *dev = nullptr;
            if (homeform::singleton()->bluetoothManager) {
                dev = homeform::singleton()->bluetoothManager->device();
            }

            if (dev && !dev->isPaused()) {
                // Device is running (not paused), need to pause first then start
                qDebug() << "Device is running, calling Start() twice (pause then start)";
                QMetaObject::invokeMethod(homeform::singleton(), "Start", Qt::QueuedConnection);
                QThread::msleep(200); // Small delay between calls
                QMetaObject::invokeMethod(homeform::singleton(), "Start", Qt::QueuedConnection);
            } else {
                // Device is paused or stopped, just start
                qDebug() << "Device is paused/stopped, calling Start() once";
                QMetaObject::invokeMethod(homeform::singleton(), "Start", Qt::QueuedConnection);
            }

            ok = true;
        } else {
            qDebug() << "Training program file not found:" << fullPath;
            ok = false;
        }
    }

    QJsonObject outObj;
    outObj[QStringLiteral("ok")] = ok;
    outObj[QStringLiteral("name")] = programName;
    outObj[QStringLiteral("path")] = fullPath;
    if (!ok) {
        outObj[QStringLiteral("message")] = QStringLiteral("Unable to start training program");
    }

    QJsonObject main;
    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_workouteditor_start");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onWebTranslations(TemplateInfoSender *tempSender) {
    QJsonObject main;
    main[QStringLiteral("content")] = WebTranslation::translations();
    main[QStringLiteral("msg")] = QStringLiteral("R_webtranslations");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

// The theme of the app for a page opened by its address in a browser of another device, where the URL has no
// theme fragment (floating.htm typed on a PC): the object of window.ui.webTheme in main.qml, as
// webThemeFragment() gives it to a page opened by QZ; null in the classic look
void TemplateInfoSenderBuilder::onGetTheme(TemplateInfoSender *tempSender) {
    QJsonObject main;
    main[QStringLiteral("content")] = webTheme();
    main[QStringLiteral("msg")] = QStringLiteral("R_gettheme");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

QJsonValue TemplateInfoSenderBuilder::webTheme() {
    QQmlApplicationEngine *engine = homeform::singleton() ? homeform::singleton()->getEngine() : nullptr;
    if (engine && !engine->rootObjects().isEmpty()) {
        QObject *ui = engine->rootObjects().constFirst()->property("ui").value<QObject *>();
        if (ui) {
            QVariant value = ui->property("webTheme");
            // the object of a var property: read as a map, through a QJSValue if it comes as one
            if (value.userType() == qMetaTypeId<QJSValue>())
                value = value.value<QJSValue>().toVariant();
            QVariantMap map = value.toMap();
            if (!map.isEmpty())
                return QJsonObject::fromVariantMap(map);
        }
    }
    return QJsonValue();
}

static QByteArray webThemeKey(const QJsonValue &theme) {
    return QJsonDocument(QJsonObject{{QStringLiteral("theme"), theme}}).toJson(QJsonDocument::Compact);
}

// ui of main.qml (homeform): a change of its webTheme goes to the pages, see onWebThemeChanged()
void TemplateInfoSenderBuilder::followWebTheme(QObject *ui) {
    lastWebTheme = webThemeKey(webTheme());
    connect(ui, SIGNAL(webThemeChanged()), this, SLOT(onWebThemeChanged()));
}

// A change of theme, accent or look (ui.webTheme of main.qml) while a page is open: "theme" to every page, as
// floating.htm in a browser read its theme only when it loaded (the overlay is opened again by
// homeform::floatingRestyle()). Sent only when the theme really changed: the binding of webTheme can give
// the same object again. Only to the web server: a TCP client template gets what its own template writes, not
// the messages of the pages
void TemplateInfoSenderBuilder::onWebThemeChanged() {
    QJsonValue theme = webTheme();
    QByteArray now = webThemeKey(theme);
    if (now == lastWebTheme)
        return;
    lastWebTheme = now;
#ifdef Q_HTTPSERVER
    QJsonObject main;
    main[QStringLiteral("content")] = theme;
    main[QStringLiteral("msg")] = QStringLiteral("theme");
    QString out = QJsonDocument(main).toJson();
    for (TemplateInfoSender *sender : qAsConst(templateInfoMap))
        if (sender->inherits("WebServerInfoSender"))
            sender->send(out);
#endif
}

void TemplateInfoSenderBuilder::onAppendActivityDescription(const QJsonValue &msgContent,
                                                            TemplateInfoSender *tempSender) {
    QJsonObject content;
    QJsonValue descV;
    if (!device || (content = msgContent.toObject()).isEmpty() || !content.contains(QStringLiteral("desc")) ||
        !(descV = content.value(QStringLiteral("desc"))).isString())
        return;
    QString desc = descV.toString();
    if (content.contains(QStringLiteral("append")) && content.value(QStringLiteral("append")).toBool()) {
        activityDescription =
            activityDescription.isEmpty() ? desc : activityDescription + QStringLiteral("\r\n") + desc;
    } else
        activityDescription = desc;
    emit activityDescriptionChanged(activityDescription);
    QJsonObject main;
    main[QStringLiteral("content")] = activityDescription;
    main[QStringLiteral("msg")] = QStringLiteral("R_appendactivitydescription");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGetPreviewSessionArray(TemplateInfoSender *tempSender) {
    QJsonObject main;
    main[QStringLiteral("content")] = previewSessionArray;
    main[QStringLiteral("msg")] = QStringLiteral("R_getpreviewsessionarray");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGetSessionArray(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject main;
    // {"from": n} asks only for the points from index n on (the live update of the charts page):
    // the whole session of a long workout is megabytes. A part has its own answer name with
    // "from": the answer goes to every open page, and the other pages take R_getsessionarray
    // as the whole session
    int from = msgContent.toObject().value(QStringLiteral("from")).toInt(-1);
    if (from >= 0 && from <= sessionArray.size()) {
        QJsonArray part;
        for (int i = from; i < sessionArray.size(); i++)
            part.append(sessionArray.at(i));
        main[QStringLiteral("content")] = part;
        main[QStringLiteral("from")] = from;
        main[QStringLiteral("msg")] = QStringLiteral("R_getsessionarraypart");
    } else {
        main[QStringLiteral("content")] = sessionArray;
        main[QStringLiteral("msg")] = QStringLiteral("R_getsessionarray");
    }
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGetGPXBase64(TemplateInfoSender *tempSender) {
    if (!device)
        return;
    QJsonObject main;
    main[QStringLiteral("content")] = device->currentGPXBase64();
    main[QStringLiteral("msg")] = QStringLiteral("R_getgpxbase64");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGetLatLon(TemplateInfoSender *tempSender) {
    if (!device)
        return;
    QJsonObject main;
    const QGeoCoordinate position = device->mapCoordinate();
    main[QStringLiteral("content")] = QString::number(position.latitude(), 'g', 18) + "," +
                                      QString::number(position.longitude(), 'g', 18) + "," +
                                      QString::number(position.altitude(), 'g', 18) + "," +
                                      QString::number(device->mapAzimuth(), 'g', 18) + "," +
                                      QString::number(device->mapAverageAzimuthNext300m());
    main[QStringLiteral("msg")] = QStringLiteral("R_getlatlon");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onNextInclination300Meters(TemplateInfoSender *tempSender) {
    if (!device)
        return;
    QJsonObject main;
    QList<MetersByInclination> ii = device->nextInclination300Meters();
    QString values = "";
    for (int i = 0; i < ii.length(); i++) {
        values += QString::number(ii.at(i).meters, 'g', 0) + "," + QString::number(ii.at(i).inclination, 'g', 1) + ",";
    }
    main[QStringLiteral("content")] = values;
    main[QStringLiteral("msg")] = QStringLiteral("R_getnextinclination");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onStart(TemplateInfoSender *tempSender) {
    emit Start();
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_start");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onPause(TemplateInfoSender *tempSender) {
    emit Pause();
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_pause");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onStop(TemplateInfoSender *tempSender) {
    emit Stop();
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_stop");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSaveTrainingProgram(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QString fileName;
    QJsonArray rows;
    QJsonObject content;
    if ((content = msgContent.toObject()).isEmpty() ||
        (fileName = content.value(QStringLiteral("name")).toString()).isEmpty() ||
        (rows = content.value(QStringLiteral("list")).toArray()).isEmpty()) {
        return;
    }
    if (fileName.endsWith(QStringLiteral(".xml"), Qt::CaseInsensitive)) {
        fileName.chop(4);
    }
    fileName = sanitizeTrainingProgramName(fileName);
    BLUETOOTH_TYPE programDevice =
        trainprogram::deviceTypeFromXmlKey(content.value(QStringLiteral("device")).toString());
    if (programDevice == UNKNOWN && device) {
        programDevice = device->deviceType();
    }
    QList<trainrow> trainRows;
    trainRows.reserve(rows.size() + 1);
    for (const auto &r : qAsConst(rows)) {
        QJsonObject row = r.toObject();
        trainrow tR;
        if (row.contains(QStringLiteral("duration")) || row.contains(QStringLiteral("distance"))) {
            if (row.contains(QStringLiteral("duration"))) {
                tR.duration = QTime::fromString(row[QStringLiteral("duration")].toString(), QStringLiteral("hh:mm:ss"));
            }
            if (row.contains(QStringLiteral("distance"))) {
                tR.distance = row[QStringLiteral("distance")].toDouble();
            }
            if (row.contains(QStringLiteral("speed"))) {
                tR.speed = row[QStringLiteral("speed")].toDouble();
            }
            if (row.contains(QStringLiteral("minSpeed"))) {
                tR.minSpeed = row[QStringLiteral("minSpeed")].toDouble();
            }
            if (row.contains(QStringLiteral("maxSpeed"))) {
                tR.maxSpeed = row[QStringLiteral("maxSpeed")].toDouble();
            }
            if (row.contains(QStringLiteral("maxInclination"))) {
                tR.maxInclination = row[QStringLiteral("maxInclination")].toDouble();
            }
            if (row.contains(QStringLiteral("fanspeed"))) {
                tR.fanspeed = row[QStringLiteral("fanspeed")].toInt();
            }
            if (row.contains(QStringLiteral("inclination"))) {
                tR.inclination = row[QStringLiteral("inclination")].toDouble();
            }
            if (row.contains(QStringLiteral("resistance"))) {
                tR.resistance = row[QStringLiteral("resistance")].toInt();
            }
            if (row.contains(QStringLiteral("maxResistance"))) {
                tR.maxResistance = row[QStringLiteral("maxResistance")].toInt();
            }
            if (row.contains(QStringLiteral("requested_peloton_resistance"))) {
                tR.requested_peloton_resistance = row[QStringLiteral("requested_peloton_resistance")].toInt();
            }
            if (row.contains(QStringLiteral("power"))) {
                tR.power = row[QStringLiteral("power")].toInt();
            }
            if (row.contains(QStringLiteral("powerfrom")) && row.contains(QStringLiteral("powerto"))) {
                double from = row[QStringLiteral("powerfrom")].toDouble();
                double to = row[QStringLiteral("powerto")].toDouble();
                tR.power = (int)from;
                tR.rampPowerFromOriginal = from;
                tR.rampPowerToOriginal = to;
                tR.rampIsFtpFraction = false;
            }
            if (row.contains(QStringLiteral("powerzonefrom")) && row.contains(QStringLiteral("powerzoneto"))) {
                QSettings localSettings;
                double from = row[QStringLiteral("powerzonefrom")].toDouble();
                double to = row[QStringLiteral("powerzoneto")].toDouble();
                double ftp = localSettings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
                tR.power = (int)(from * ftp);
                tR.rampPowerFromOriginal = from;
                tR.rampPowerToOriginal = to;
                tR.rampIsFtpFraction = true;
            }
            if (row.contains(QStringLiteral("cadence"))) {
                tR.cadence = row[QStringLiteral("cadence")].toInt();
            }
            if (row.contains(QStringLiteral("lower_cadence"))) {
                tR.lower_cadence = row[QStringLiteral("lower_cadence")].toInt();
            }
            if (row.contains(QStringLiteral("upper_cadence"))) {
                tR.upper_cadence = row[QStringLiteral("upper_cadence")].toInt();
            }
            if (row.contains(QStringLiteral("mets"))) {
                tR.mets = row[QStringLiteral("mets")].toInt();
            }
            if (row.contains(QStringLiteral("forcespeed"))) {
                tR.forcespeed = row.value(QStringLiteral("forcespeed")).toVariant().toBool();
            }
            if (row.contains(QStringLiteral("waitForLap"))) {
                tR.waitForLap = row.value(QStringLiteral("waitForLap")).toBool();
            }
            if (row.contains(QStringLiteral("loopTimeHR"))) {
                tR.loopTimeHR = row[QStringLiteral("loopTimeHR")].toInt();
            }
            if (row.contains(QStringLiteral("zoneHR"))) {
                tR.zoneHR = row[QStringLiteral("zoneHR")].toInt();
            }
            if (row.contains(QStringLiteral("HRmin"))) {
                tR.HRmin = row[QStringLiteral("HRmin")].toInt();
            }
            if (row.contains(QStringLiteral("HRmax"))) {
                tR.HRmax = row[QStringLiteral("HRmax")].toInt();
            }
            if (row.contains(QStringLiteral("pidHRMode"))) {
                tR.pidHrMode = trainprogram::pidHrModeFromString(row[QStringLiteral("pidHRMode")].toString());
            }
            if (row.contains(QStringLiteral("HRabove"))) {
                tR.HRabove = row[QStringLiteral("HRabove")].toInt();
            }
            if (row.contains(QStringLiteral("HRbelow"))) {
                tR.HRbelow = row[QStringLiteral("HRbelow")].toInt();
            }
            if (row.contains(QStringLiteral("latitude"))) {
                tR.latitude = row[QStringLiteral("latitude")].toDouble();
            }
            if (row.contains(QStringLiteral("longitude"))) {
                tR.longitude = row[QStringLiteral("longitude")].toDouble();
            }
            if (row.contains(QStringLiteral("altitude"))) {
                tR.altitude = row[QStringLiteral("altitude")].toDouble();
            }
            if (row.contains(QStringLiteral("azimuth"))) {
                tR.azimuth = row[QStringLiteral("azimuth")].toDouble();
            }
            // Load textEvents if present
            if (row.contains(QStringLiteral("textEvents"))) {
                QJsonArray textEventsArray = row[QStringLiteral("textEvents")].toArray();
                for (const auto &te : qAsConst(textEventsArray)) {
                    QJsonObject textEvent = te.toObject();
                    if (textEvent.contains(QStringLiteral("timeoffset")) &&
                        textEvent.contains(QStringLiteral("message"))) {
                        trainrow::TextEvent evt;
                        evt.timeoffset = textEvent[QStringLiteral("timeoffset")].toInt();
                        evt.message = textEvent[QStringLiteral("message")].toString();
                        tR.textEvents.append(evt);
                    }
                }
            }
            trainRows.append(tR);
        }
    }
    QJsonObject main, outObj;
    QString trainingDir(homeform::getWritableAppDir() + QStringLiteral("training/"));
    QDir dir(trainingDir);
    if (!dir.exists()) {
        dir.mkpath(QStringLiteral("."));
    }
    // Explicit Save on a FIT creates an editable XML copy; never replace an unrelated XML.
    if (content.value(QStringLiteral("sourceFit")).toBool())
        fileName = uniqueTrainingProgramName(trainingDir, fileName);
    outObj[QStringLiteral("name")] = fileName;
    if (trainprogram::saveXML(trainingDir + fileName + QStringLiteral(".xml"), trainRows, programDevice)) {
        outObj[QStringLiteral("list")] = trainRows.size();
        outObj[QStringLiteral("device")] = trainprogram::deviceTypeToXmlKey(programDevice);
    } else {
        outObj[QStringLiteral("list")] = 0;
    }
    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_savetrainingprogram");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onPasteTrainingProgramFromClipboard(const QJsonValue &msgContent,
                                                                    TemplateInfoSender *tempSender) {
    QJsonObject main, outObj;
    outObj[QStringLiteral("ok")] = false;

    QClipboard *clipboard = QGuiApplication::clipboard();
    const QString xml = clipboard ? clipboard->text().trimmed() : QString();
    if (xml.isEmpty()) {
        outObj[QStringLiteral("message")] = QStringLiteral("Clipboard is empty");
    } else {
        QString requestedName;
        if (msgContent.isObject()) {
            requestedName = msgContent.toObject().value(QStringLiteral("name")).toString();
        }
        if (requestedName.endsWith(QStringLiteral(".xml"), Qt::CaseInsensitive)) {
            requestedName.chop(4);
        }
        if (requestedName.trimmed().isEmpty()) {
            requestedName = QStringLiteral("Clipboard_Workout_%1")
                                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
        }

        const QString trainingDir = homeform::getWritableAppDir() + QStringLiteral("training/");
        QDir dir(trainingDir);
        if (!dir.exists()) {
            dir.mkpath(QStringLiteral("."));
        }
        const QString fileName = uniqueTrainingProgramName(trainingDir, sanitizeTrainingProgramName(requestedName));

        const QString fullPath = trainingDir + fileName + QStringLiteral(".xml");
        QFile file(fullPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            outObj[QStringLiteral("message")] = QStringLiteral("Unable to create workout file");
        } else {
            file.write(xml.toUtf8());
            file.close();

            QList<trainrow> rows = trainprogram::loadXML(fullPath, device ? device->deviceType() : TREADMILL);
            if (rows.isEmpty()) {
                QFile::remove(fullPath);
                outObj[QStringLiteral("message")] = QStringLiteral("Clipboard XML is not a valid QZ workout");
            } else {
                QJsonArray outArr;
                for (auto &row : rows) {
                    QJsonObject item;
                    TRAINPROGRAM_FIELD_TO_STRING();
                    outArr.append(item);
                }
                outObj[QStringLiteral("ok")] = true;
                outObj[QStringLiteral("name")] = fileName + QStringLiteral(".xml");
                outObj[QStringLiteral("path")] = fullPath;
                outObj[QStringLiteral("list")] = outArr;
            }
        }
    }

    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_pastetrainingprogramclipboard");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onDeleteTrainingProgram(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject content;
    QString fileUrl;
    if ((content = msgContent.toObject()).isEmpty() ||
        (fileUrl = content.value(QStringLiteral("url")).toString()).isEmpty()) {
        qDebug() << "onDeleteTrainingProgram: invalid content";
        return;
    }

    // Convert URL to local file path
    QUrl url(fileUrl);
    QString filePath = url.toLocalFile();

    qDebug() << "onDeleteTrainingProgram: attempting to delete" << filePath;

    QJsonObject main, outObj;
    bool success = false;

    if (QFile::exists(filePath)) {
        if (QFile::remove(filePath)) {
            qDebug() << "onDeleteTrainingProgram: successfully deleted" << filePath;
            success = true;
            outObj[QStringLiteral("success")] = true;
            outObj[QStringLiteral("message")] = QStringLiteral("Workout deleted successfully");

            // Create a marker file to prevent repopulation of default files
            QFileInfo fileInfo(filePath);
            QString fileName = fileInfo.fileName();
            QString directory = fileInfo.absolutePath();
            QString markerPath = directory + "/.deleted_" + fileName;

            QFile markerFile(markerPath);
            if (markerFile.open(QIODevice::WriteOnly)) {
                markerFile.write("This file was intentionally deleted by the user");
                markerFile.close();
                homeform::hideDeletionMarker(markerPath);
                qDebug() << "onDeleteTrainingProgram: created deletion marker at" << markerPath;
            } else {
                qDebug() << "onDeleteTrainingProgram: failed to create deletion marker at" << markerPath;
            }
        } else {
            qDebug() << "onDeleteTrainingProgram: failed to delete" << filePath;
            outObj[QStringLiteral("success")] = false;
            outObj[QStringLiteral("message")] = QStringLiteral("Failed to delete file");
        }
    } else {
        qDebug() << "onDeleteTrainingProgram: file does not exist" << filePath;
        outObj[QStringLiteral("success")] = false;
        outObj[QStringLiteral("message")] = QStringLiteral("File not found");
    }

    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_deletetrainingprogram");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onLap(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit lap();
    main[QStringLiteral("msg")] = QStringLiteral("R_lap");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onPelotonOffsetPlus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit pelotonOffset_Plus();
    main[QStringLiteral("msg")] = QStringLiteral("R_pelotonoffset_plus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onPelotonOffsetMinus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit pelotonOffset_Minus();
    main[QStringLiteral("msg")] = QStringLiteral("R_pelotonoffset_minus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGearsPlus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit gears_Plus();
    main[QStringLiteral("msg")] = QStringLiteral("R_gears_plus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGearsMinus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit gears_Minus();
    main[QStringLiteral("msg")] = QStringLiteral("R_gears_minus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSpeedPlus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit speed_Plus();
    main[QStringLiteral("msg")] = QStringLiteral("R_speed_plus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSpeedMinus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit speed_Minus();
    main[QStringLiteral("msg")] = QStringLiteral("R_speed_minus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onInclinationPlus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit inclination_Plus();
    main[QStringLiteral("msg")] = QStringLiteral("R_inclination_plus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onInclinationMinus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit inclination_Minus();
    main[QStringLiteral("msg")] = QStringLiteral("R_inclination_minus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onResistancePlus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit resistance_Plus();
    main[QStringLiteral("msg")] = QStringLiteral("R_resistance_plus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onResistanceMinus(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit resistance_Minus();
    main[QStringLiteral("msg")] = QStringLiteral("R_resistance_minus");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onPelotonStartWorkout(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit peloton_start_workout();
    main[QStringLiteral("msg")] = QStringLiteral("R_peloton_start_workout");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onPelotonAbortWorkout(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit peloton_abort_workout();
    main[QStringLiteral("msg")] = QStringLiteral("R_peloton_abort_workout");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onFloatingClose(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit floatingClose();
    main[QStringLiteral("msg")] = QStringLiteral("R_floating_close");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onAutoresistance(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    Q_UNUSED(msgContent);
    QJsonObject main, outObj;
    emit autoResistance();
    main[QStringLiteral("msg")] = QStringLiteral("R_autoresistance");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

// A chart page tells here, not in its title, that a chart is spread over it: the iOS web view of
// Qt 5.15 sends titleChanged only when a load ends (qtwebview b8573d6247, QTBUG-114495, fixed in
// Qt 6.5.2). The answer carries the state back, so the page knows which of its messages it answers
void TemplateInfoSenderBuilder::onChartFullscreen(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    bool fullscreen = msgContent.toBool();
    emit chartFullscreenChanged(fullscreen);
    QJsonObject main;
    main[QStringLiteral("msg")] = QStringLiteral("R_chartfullscreen");
    main[QStringLiteral("content")] = fullscreen;
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onSaveChart(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QString filename;
    QString image;
    QJsonObject content;
    if ((content = msgContent.toObject()).isEmpty() ||
        (filename = content.value(QStringLiteral("name")).toString()).isEmpty() ||
        (image = content.value(QStringLiteral("image")).toString()).isEmpty()) {
        return;
    }
    QString path = homeform::getWritableAppDir();
    QJsonObject main, outObj;
    QString filenameScreenshot =
        path + QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
        QStringLiteral("_") + filename.replace(QStringLiteral(":"), QStringLiteral("_")) + QStringLiteral(".png");

    QPixmap imagep;
    imagep.loadFromData(QByteArray::fromBase64(image.toLocal8Bit().replace("data:image/png;base64,", "")));
    imagep.save(filenameScreenshot);

    emit chartSaved(filenameScreenshot);

    outObj[QStringLiteral("name")] = filename;
    main[QStringLiteral("content")] = outObj;
    main[QStringLiteral("msg")] = QStringLiteral("R_savechart");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onGetPelotonImage(const QJsonValue &msgContent, TemplateInfoSender *tempSender) {
    QJsonObject main;
    QString base64 = "";
    if (homeform::singleton() && !homeform::singleton()->currentPelotonImage().isEmpty())
        base64 = homeform::singleton()->currentPelotonImage().toBase64();
    main[QStringLiteral("content")] = base64;
    main[QStringLiteral("msg")] = QStringLiteral("R_getpelotonimage");
    QJsonDocument out(main);
    tempSender->send(out.toJson());
}

void TemplateInfoSenderBuilder::onDataReceived(const QByteArray &data) {
    TemplateInfoSender *sender = qobject_cast<TemplateInfoSender *>(this->sender());
    if (!sender) {
        return;
    }
    QJsonDocument jsonResponse = QJsonDocument::fromJson(data);
    if (jsonResponse.isObject()) {
        QJsonObject jsonObject = jsonResponse.object();
        if (jsonObject.contains(QStringLiteral("msg"))) {
            QJsonValue msgType = jsonObject[QStringLiteral("msg")];
            if (msgType.isString()) {
                QString msg = msgType.toString();
                if (msg == QStringLiteral("getsettings")) {
                    onGetSettings(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("getlatlon")) {
                    onGetLatLon(sender);
                    return;
                } else if (msg == QStringLiteral("getnextinclination")) {
                    onNextInclination300Meters(sender);
                    return;
                } else if (msg == QStringLiteral("getgpxbase64")) {
                    onGetGPXBase64(sender);
                    return;
                } else if (msg == QStringLiteral("setresistance")) {
                    onSetResistance(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("setpower")) {
                    onSetPower(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("setcadence")) {
                    onSetCadence(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("setdifficult")) {
                    onSetDifficult(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("setspeed")) {
                    onSetSpeed(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("setfanspeed")) {
                    onSetFanSpeed(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("setsettings")) {
                    onSetSettings(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("loadtrainingprograms")) {
                    onLoadTrainingPrograms(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("trainprogram_preview")) {
                    onTrainingProgramPreview(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("getworkoutpreview")) {
                    onGetWorkoutPreview(sender);
                    return;
                } else if (msg == QStringLiteral("trainprogram_open_clicked")) {
                    onTrainingProgramOpen(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("trainprogram_autostart_requested")) {
                    onTrainingProgramAutostart(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("gettrainingprogram")) {
                    onGetTrainingProgram(jsonObject[QStringLiteral("content")], sender);
                    return;                    
                } else if (msg == QStringLiteral("workouteditor_env")) {
                    onWorkoutEditorEnv(sender);
                    return;
                } else if (msg == QStringLiteral("workouteditor_generate_from_text")) {
                    onWorkoutEditorGenerateFromText(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("workouteditor_start")) {
                    onWorkoutEditorStart(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("webtranslations")) {
                    onWebTranslations(sender);
                    return;
                } else if (msg == QStringLiteral("gettheme")) {
                    onGetTheme(sender);
                    return;
                } else if (msg == QStringLiteral("ping")) {
                    // floating.htm in a browser asks every few seconds: no answer means the link is gone even
                    // when the socket has not closed (the phone left the network)
                    QJsonObject main;
                    main[QStringLiteral("msg")] = QStringLiteral("R_ping");
                    sender->send(QJsonDocument(main).toJson());
                    return;
                } else if (msg == QStringLiteral("appendactivitydescription")) {
                    onAppendActivityDescription(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("savetrainingprogram")) {
                    onSaveTrainingProgram(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("pastetrainingprogramclipboard")) {
                    onPasteTrainingProgramFromClipboard(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("deletetrainingprogram")) {
                    onDeleteTrainingProgram(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("savechart")) {
                    onSaveChart(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("getpelotonimage")) {
                    onGetPelotonImage(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("lap")) {
                    onLap(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("pelotonoffset_plus")) {
                    onPelotonOffsetPlus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("pelotonoffset_minus")) {
                    onPelotonOffsetMinus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("gears_plus")) {
                    onGearsPlus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("gears_minus")) {
                    onGearsMinus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("speed_plus")) {
                    onSpeedPlus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("speed_minus")) {
                    onSpeedMinus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("inclination_plus")) {
                    onInclinationPlus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("inclination_minus")) {
                    onInclinationMinus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("resistance_plus")) {
                    onResistancePlus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("resistance_minus")) {
                    onResistanceMinus(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("peloton_start_workout")) {
                    onPelotonStartWorkout(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("peloton_abort_workout")) {
                    onPelotonAbortWorkout(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("floating_close")) {
                    onFloatingClose(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("autoresistance")) {
                    onAutoresistance(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("chartfullscreen")) {
                    onChartFullscreen(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("getsessionarray")) {
                    onGetSessionArray(jsonObject[QStringLiteral("content")], sender);
                    return;
                } else if (msg == QStringLiteral("getpreviewsessionarray")) {
                    onGetPreviewSessionArray(sender);
                    return;
                }
                if (msg == QStringLiteral("start")) {
                    onStart(sender);
                    return;
                }
                if (msg == QStringLiteral("pause")) {
                    onPause(sender);
                    return;
                }
                if (msg == QStringLiteral("stop")) {
                    onStop(sender);
                    return;
                }
            }
        }
    }
    // qDebug() << QStringLiteral("Unrecognized message") << data;
}

void TemplateInfoSenderBuilder::buildContext(bool forceReinit) {
    QJSValue glob = engine->globalObject();
    QJSValue obj;
    QSettings settings;

    if (!homeform::singleton()) {
        qDebug() << QStringLiteral("homeform::singleton() not available. You should never see this!");
        return;
    }

    if (!glob.hasOwnProperty(QStringLiteral("workout")) || forceReinit) {
        obj = engine->newObject();
        glob.setProperty(QStringLiteral("workout"), obj);
    } else
        obj = glob.property(QStringLiteral("workout"));

    if (!glob.hasOwnProperty(QStringLiteral("settings")) || forceReinit) {
        QJSValue sett = engine->newObject();
        glob.setProperty(QStringLiteral("settings"), sett);
        QVariant::Type typesett;
        QVariant valsett;
        int i = 0;
        auto allKeys_list = settings.allKeys();
        for (const auto &key : allKeys_list) {
            valsett.setValue(settings.value(key));
            typesett = valsett.type();
            if (typesett == QVariant::Int) {
                sett.setProperty(key, valsett.toInt());
            } else if (typesett == QVariant::Double) {
                sett.setProperty(key, valsett.toDouble());
            } else if (typesett == QVariant::String) {
                sett.setProperty(key, valsett.toString());
            } else if (typesett == QVariant::Bool) {
                sett.setProperty(key, valsett.toBool());
            } else if (typesett == QVariant::UInt) {
                sett.setProperty(key, valsett.toUInt());
            } else if (typesett == QVariant::StringList) {
                QStringList settL = valsett.toStringList();
                QJSValue settLJ = engine->newArray(settL.size());
                i = 0;
                for (const auto &settLK : qAsConst(settL)) {
                    settLJ.setProperty(i++, settLK);
                }
                sett.setProperty(key, settLJ);
            }
        }
        obj.setProperty(QStringLiteral("BIKE_TYPE"), (int)BIKE);
        obj.setProperty(QStringLiteral("ELLIPTICAL_TYPE"), (int)ELLIPTICAL);
        obj.setProperty(QStringLiteral("ROWING_TYPE"), (int)ROWING);
        obj.setProperty(QStringLiteral("TREADMILL_TYPE"), (int)TREADMILL);
        obj.setProperty(QStringLiteral("UNKNOWN_TYPE"), (int)UNKNOWN);
    }
    if (!device) {
        obj.setProperty(QStringLiteral("deviceId"), QJSValue());
    } else {
        QTime el = device->elapsedTime();
        QTime elLap = device->lapElapsedTime();
        QString name;
        QString nickName;
        BLUETOOTH_TYPE tp = device->deviceType();

        metric dep;
#ifdef Q_OS_IOS
        obj.setProperty("deviceId", device->bluetoothDevice.deviceUuid().toString());
#else
        obj.setProperty(QStringLiteral("deviceId"), device->bluetoothDevice.address().toString());
#endif
        obj.setProperty(QStringLiteral("deviceName"),
                        (name = device->bluetoothDevice.name()).isEmpty() ? QString(QStringLiteral("N/A")) : name);
        obj.setProperty(QStringLiteral("deviceRSSI"), device->bluetoothDevice.rssi());
        obj.setProperty(QStringLiteral("deviceType"), (int)device->deviceType());
        obj.setProperty(QStringLiteral("deviceConnected"), (bool)device->connected());
        obj.setProperty(QStringLiteral("devicePaused"), (bool)device->isPaused());
        obj.setProperty(QStringLiteral("elapsed_s"), el.second());
        obj.setProperty(QStringLiteral("elapsed_m"), el.minute());
        obj.setProperty(QStringLiteral("elapsed_h"), el.hour());
        obj.setProperty(QStringLiteral("lapelapsed_s"), elLap.second());
        obj.setProperty(QStringLiteral("lapelapsed_m"), elLap.minute());
        obj.setProperty(QStringLiteral("lapelapsed_h"), elLap.hour());
        el = device->currentPace();
        obj.setProperty(QStringLiteral("pace_s"), el.second());
        obj.setProperty(QStringLiteral("pace_m"), el.minute());
        obj.setProperty(QStringLiteral("pace_h"), el.hour());
        obj.setProperty(QStringLiteral("pace_color"), homeform::singleton()->pace->valueFontColor());
        el = device->averagePace();
        obj.setProperty(QStringLiteral("avgpace_s"), el.second());
        obj.setProperty(QStringLiteral("avgpace_m"), el.minute());
        obj.setProperty(QStringLiteral("avgpace_h"), el.hour());
        el = device->maxPace();
        obj.setProperty(QStringLiteral("maxpace_s"), el.second());
        obj.setProperty(QStringLiteral("maxpace_m"), el.minute());
        obj.setProperty(QStringLiteral("maxpace_h"), el.hour());
        el = device->movingTime();
        obj.setProperty(QStringLiteral("moving_s"), el.second());
        obj.setProperty(QStringLiteral("moving_m"), el.minute());
        obj.setProperty(QStringLiteral("moving_h"), el.hour());
        obj.setProperty(QStringLiteral("speed"), (dep = device->currentSpeed()).value());
        obj.setProperty(QStringLiteral("speed_avg"), dep.average());
        obj.setProperty(QStringLiteral("speed_color"), homeform::singleton()->speed->valueFontColor());
        obj.setProperty(QStringLiteral("speed_lapavg"), dep.lapAverage());
        obj.setProperty(QStringLiteral("speed_lapmax"), dep.lapMax());
        obj.setProperty(QStringLiteral("calories"), device->calories().value());
        obj.setProperty(QStringLiteral("distance"), device->odometer());
        obj.setProperty(QStringLiteral("heart"), (dep = device->currentHeart()).value());
        obj.setProperty(QStringLiteral("heart_color"), homeform::singleton()->heart->valueFontColor());
        obj.setProperty(QStringLiteral("heart_avg"), dep.average());
        obj.setProperty(QStringLiteral("heart_lapavg"), dep.lapAverage());
        obj.setProperty(QStringLiteral("heart_max"), dep.max());
        obj.setProperty(QStringLiteral("heart_lapmax"), dep.lapMax());
        obj.setProperty(QStringLiteral("target_heart_above"), 0);
        obj.setProperty(QStringLiteral("target_heart_below"), 0);
        if (homeform::singleton()->trainingProgram()) {
            const trainrow currentRow = homeform::singleton()->trainingProgram()->getRowFromCurrent(0);
            if (currentRow.HRabove > 0)
                obj.setProperty(QStringLiteral("target_heart_above"), currentRow.HRabove);
            if (currentRow.HRbelow > 0)
                obj.setProperty(QStringLiteral("target_heart_below"), currentRow.HRbelow);
        }
        obj.setProperty(QStringLiteral("jouls"), device->jouls().value());
        obj.setProperty(QStringLiteral("elevation"), device->elevationGain().value());
        obj.setProperty(QStringLiteral("difficult"), device->difficult());
        obj.setProperty(QStringLiteral("watts"), (device->wattsMetricforUI()));
        dep = device->wattsMetric();
        obj.setProperty(QStringLiteral("watts_avg"), dep.average());
        obj.setProperty(QStringLiteral("watts_color"), homeform::singleton()->watt->valueFontColor());
        obj.setProperty(QStringLiteral("watts_lapavg"), dep.lapAverage());
        obj.setProperty(QStringLiteral("watts_max"), dep.max());
        obj.setProperty(QStringLiteral("watts_lapmax"), dep.lapMax());
        obj.setProperty(QStringLiteral("kgwatts"), (dep = device->wattKg()).value());
        obj.setProperty(QStringLiteral("kgwatts_avg"), dep.average());
        obj.setProperty(QStringLiteral("kgwatts_max"), dep.max());
        obj.setProperty(QStringLiteral("workoutName"), workoutName);
        obj.setProperty(QStringLiteral("workoutStartDate"), workoutStartDate);
        obj.setProperty(QStringLiteral("instructorName"), instructorName);
        obj.setProperty(QStringLiteral("latitude"), device->currentCordinate().latitude());
        obj.setProperty(QStringLiteral("longitude"), device->currentCordinate().longitude());
        obj.setProperty(QStringLiteral("altitude"), device->currentCordinate().altitude());
        obj.setProperty(QStringLiteral("peloton_offset"), pelotonOffset());
        obj.setProperty(QStringLiteral("peloton_ask_start"), pelotonAskStart());
        obj.setProperty(QStringLiteral("autoresistance"), homeform::singleton()->autoResistance());
        obj.setProperty(QStringLiteral("nextrow"), homeform::singleton()->nextRows->value());
        if (homeform::singleton()->trainingProgram()) {
            trainprogram *program = homeform::singleton()->trainingProgram();
            const trainrow currentRow = program->getRowFromCurrent(0);
            // homeform keeps a program object even without a loaded workout, so -1 is for the empty one too
            obj.setProperty(QStringLiteral("training_row_index"),
                            program->rows.isEmpty() ? -1 : program->currentRowIndex());
            obj.setProperty(QStringLiteral("training_row_elapsed"), program->currentRowElapsedSeconds());
            obj.setProperty(QStringLiteral("training_row_open_ended"), trainprogram::isBlockingTransitionRow(currentRow));
            obj.setProperty(QStringLiteral("training_row_wait_for_lap"), currentRow.waitForLap);
            el = program->currentRowRemainingTime();
            obj.setProperty(QStringLiteral("row_remaining_time_s"), el.second());
            obj.setProperty(QStringLiteral("row_remaining_time_m"), el.minute());
            obj.setProperty(QStringLiteral("row_remaining_time_h"), el.hour());
        } else {
            obj.setProperty(QStringLiteral("training_row_index"), -1);
            obj.setProperty(QStringLiteral("training_row_elapsed"), 0);
            obj.setProperty(QStringLiteral("training_row_open_ended"), false);
            obj.setProperty(QStringLiteral("training_row_wait_for_lap"), false);
            obj.setProperty(QStringLiteral("row_remaining_time_s"), 0);
            obj.setProperty(QStringLiteral("row_remaining_time_m"), 0);
            obj.setProperty(QStringLiteral("row_remaining_time_h"), 0);
        }
        if (homeform::singleton()->trainingProgram()) {
            el = homeform::singleton()->trainingProgram()->remainingTime();
            obj.setProperty(QStringLiteral("remaining_time_s"), el.second());
            obj.setProperty(QStringLiteral("remaining_time_m"), el.minute());
            obj.setProperty(QStringLiteral("remaining_time_h"), el.hour());
        } else {
            obj.setProperty(QStringLiteral("remaining_time_s"), 0);
            obj.setProperty(QStringLiteral("remaining_time_m"), 0);
            obj.setProperty(QStringLiteral("remaining_time_h"), 0);
        }
        obj.setProperty(
            QStringLiteral("nickName"),
            (nickName = settings.value(QZSettings::user_nickname, QZSettings::default_user_nickname).toString())
                    .isEmpty()
                ? QString(QStringLiteral("N/A"))
                : nickName);
        if (tp == BIKE) {
            obj.setProperty(QStringLiteral("gears"), ((bike *)device)->gears());
            obj.setProperty(QStringLiteral("target_resistance"), ((bike *)device)->lastRequestedResistance().value());
            obj.setProperty(QStringLiteral("target_peloton_resistance"),
                            ((bike *)device)->lastRequestedPelotonResistance().value());
            obj.setProperty(QStringLiteral("target_cadence"), ((bike *)device)->lastRequestedCadence().value());
            obj.setProperty(QStringLiteral("target_power"), ((bike *)device)->lastRequestedPower().value());
            obj.setProperty(QStringLiteral("power_zone"), ((bike *)device)->currentPowerZone().value());
            obj.setProperty(QStringLiteral("power_zone_lapavg"), ((bike *)device)->currentPowerZone().lapAverage());
            obj.setProperty(QStringLiteral("power_zone_lapmax"), ((bike *)device)->currentPowerZone().lapMax());
            obj.setProperty(QStringLiteral("target_power_zone"), ((bike *)device)->targetPowerZone().value());
            obj.setProperty(QStringLiteral("power_zone_color"), homeform::singleton()->ftp->valueFontColor());
            obj.setProperty(QStringLiteral("target_power_zone_color"), homeform::singleton()->target_zone->valueFontColor());
            obj.setProperty(QStringLiteral("peloton_resistance"),
                            (dep = ((bike *)device)->pelotonResistance()).value());
            obj.setProperty(QStringLiteral("peloton_resistance_avg"), dep.average());
            obj.setProperty(QStringLiteral("peloton_resistance_color"), homeform::singleton()->peloton_resistance->valueFontColor());
            obj.setProperty(QStringLiteral("peloton_resistance_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("peloton_resistance_lapmax"), dep.lapMax());
            obj.setProperty(QStringLiteral("peloton_req_resistance"),
                            (dep = ((bike *)device)->lastRequestedPelotonResistance()).value());
            obj.setProperty(QStringLiteral("cadence"), (dep = ((bike *)device)->currentCadence()).value());
            obj.setProperty(QStringLiteral("cadence_color"), homeform::singleton()->cadence->valueFontColor());
            obj.setProperty(QStringLiteral("cadence_avg"), dep.average());
            obj.setProperty(QStringLiteral("cadence_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("cadence_lapmax"), dep.lapMax());
            obj.setProperty(QStringLiteral("resistance"), (dep = ((bike *)device)->currentResistance()).value());
            obj.setProperty(QStringLiteral("resistance_avg"), dep.average());
            obj.setProperty(QStringLiteral("resistance_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("resistance_lapmax"), dep.lapMax());
            obj.setProperty(QStringLiteral("cranks"), ((bike *)device)->currentCrankRevolutions());
            obj.setProperty(QStringLiteral("cranktime"), ((bike *)device)->lastCrankEventTime());
            obj.setProperty(QStringLiteral("req_power"), (dep = ((bike *)device)->lastRequestedPower()).value());
            obj.setProperty(QStringLiteral("req_cadence"), (dep = ((bike *)device)->lastRequestedCadence()).value());
            obj.setProperty(QStringLiteral("req_resistance"),
                            (dep = ((bike *)device)->lastRequestedResistance()).value());
            obj.setProperty(QStringLiteral("inclination"),
                            (dep = ((bike *)device)->currentInclination()).value());
            obj.setProperty(QStringLiteral("inclination_avg"), dep.average());
        } else if (tp == ROWING) {
            obj.setProperty(QStringLiteral("gears"), ((rower *)device)->gears());
            el = ((rower *)device)->lastRequestedPace();
            obj.setProperty(QStringLiteral("target_speed"), ((rower *)device)->lastRequestedSpeed().value());
            obj.setProperty(QStringLiteral("target_pace_s"), el.second());
            obj.setProperty(QStringLiteral("target_pace_m"), el.minute());
            obj.setProperty(QStringLiteral("target_pace_h"), el.hour());
            obj.setProperty(QStringLiteral("peloton_resistance"),
                            (dep = ((rower *)device)->pelotonResistance()).value());
            obj.setProperty(QStringLiteral("peloton_resistance_avg"), dep.average());
            obj.setProperty(QStringLiteral("cadence"), (dep = ((rower *)device)->currentCadence()).value());
            obj.setProperty(QStringLiteral("cadence_color"), homeform::singleton()->cadence->valueFontColor());
            obj.setProperty(QStringLiteral("cadence_avg"), dep.average());
            obj.setProperty(QStringLiteral("cadence_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("cadence_lapmax"), dep.lapMax());

            // use to preserve compatibility to dochart.js and floating.htm
            obj.setProperty(QStringLiteral("req_cadence"), (dep = ((rower *)device)->lastRequestedCadence()).value());
            obj.setProperty(QStringLiteral("target_cadence"), (dep = ((rower *)device)->lastRequestedCadence()).value());
            
            obj.setProperty(QStringLiteral("resistance"), (dep = ((rower *)device)->currentResistance()).value());
            obj.setProperty(QStringLiteral("resistance_avg"), dep.average());
            obj.setProperty(QStringLiteral("cranks"), ((rower *)device)->currentCrankRevolutions());
            obj.setProperty(QStringLiteral("cranktime"), ((rower *)device)->lastCrankEventTime());
            obj.setProperty(QStringLiteral("strokescount"), ((rower *)device)->currentStrokesCount().value());
            obj.setProperty(QStringLiteral("strokeslength"), ((rower *)device)->currentStrokesLength().value());
        } else if (tp == TREADMILL) {
            obj.setProperty(QStringLiteral("target_speed"), ((treadmill *)device)->lastRequestedSpeed().value());
            el = ((treadmill *)device)->lastRequestedPace();
            obj.setProperty(QStringLiteral("target_pace_s"), el.second());
            obj.setProperty(QStringLiteral("target_pace_m"), el.minute());
            obj.setProperty(QStringLiteral("target_pace_h"), el.hour());
            obj.setProperty(QStringLiteral("target_inclination"),
                            ((treadmill *)device)->lastRequestedInclination().value());
            obj.setProperty(QStringLiteral("cadence"), (dep = ((treadmill *)device)->currentCadence()).value());
            obj.setProperty(QStringLiteral("stepCount"), ((treadmill *)device)->currentStepCount().value());
            obj.setProperty(QStringLiteral("stepCountLabel"), QCoreApplication::translate("homeform", "Step Count"));
            obj.setProperty(QStringLiteral("cadence_color"), homeform::singleton()->cadence->valueFontColor());
            obj.setProperty(QStringLiteral("cadence_avg"), dep.average());
            obj.setProperty(QStringLiteral("cadence_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("cadence_lapmax"), dep.lapMax());
            obj.setProperty(QStringLiteral("inclination"), (dep = ((treadmill *)device)->currentInclination()).value());
            obj.setProperty(QStringLiteral("inclination_avg"), dep.average());
            obj.setProperty(QStringLiteral("inclination_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("inclination_lapmax"), dep.lapMax());
            obj.setProperty(QStringLiteral("stridelength"),
                            (dep = ((treadmill *)device)->currentStrideLength()).value());
            obj.setProperty(QStringLiteral("groundcontact"),
                            (dep = ((treadmill *)device)->currentGroundContact()).value());
            obj.setProperty(QStringLiteral("verticaloscillation"),
                            (dep = ((treadmill *)device)->currentVerticalOscillation()).value());
        } else if (tp == ELLIPTICAL) {
            obj.setProperty(QStringLiteral("resistance"), (dep = ((elliptical *)device)->currentResistance()).value());
            obj.setProperty(QStringLiteral("resistance_avg"), dep.average());
            obj.setProperty(QStringLiteral("cadence"), (dep = ((elliptical *)device)->currentCadence()).value());
            obj.setProperty(QStringLiteral("cadence_color"), homeform::singleton()->cadence->valueFontColor());
            obj.setProperty(QStringLiteral("cadence_avg"), dep.average());
            obj.setProperty(QStringLiteral("cadence_lapavg"), dep.lapAverage());
            obj.setProperty(QStringLiteral("cadence_lapmax"), dep.lapMax());
            obj.setProperty(QStringLiteral("inclination"),
                            (dep = ((elliptical *)device)->currentInclination()).value());
            obj.setProperty(QStringLiteral("inclination_avg"), dep.average());
        }
        // as in the recorded workout: nothing from the last values of a lost connection. The tiles keep them, so the live
        // charts, which draw this message, are told
        const auto notRecorded = [&obj](const QString &name, bool yes) {
            if (yes)
                obj.setProperty(name, true);
            else
                obj.deleteProperty(name);
        };
        notRecorded(QStringLiteral("speed_not_recorded"), !device->recordsSpeed());
        notRecorded(QStringLiteral("watts_not_recorded"), !device->recordsPower());
        if (!device->isPaused()) {
            QJsonObject point = QJsonObject::fromVariantMap(obj.toVariant().toMap());
            if (!device->recordsSpeed())
                point[QStringLiteral("speed")] = 0;
            if (!device->recordsCadence())
                point[QStringLiteral("cadence")] = 0;
            if (!device->recordsPower())
                point[QStringLiteral("watts")] = 0;
            sessionArray.append(point);
        }
    }
}

void TemplateInfoSenderBuilder::workoutEventStateChanged(bluetoothdevice::WORKOUT_EVENT_STATE state) {
    if (state == bluetoothdevice::STARTED) {
        clearSessionArray();
    }
}

void TemplateInfoSenderBuilder::continueSession(const QList<SessionLine> &session) {
    if (!device) {
        return;
    }
    buildContext();
    // The names, the averages and the fields this type of equipment has: as in the points of the live session
    const QJsonObject now =
        QJsonObject::fromVariantMap(engine->globalObject().property(QStringLiteral("workout")).toVariant().toMap());
    sessionArray = QJsonArray();
    for (const SessionLine &line : session) {
        QJsonObject point = now;
        const auto set = [&point](const QString &name, double value) {
            const auto it = point.find(name);
            if (it != point.end()) {
                it.value() = value;
            }
        };
        const int seconds = line.elapsedTime;
        set(QStringLiteral("elapsed_s"), seconds % 60);
        set(QStringLiteral("elapsed_m"), (seconds % 3600) / 60);
        set(QStringLiteral("elapsed_h"), seconds / 3600);
        set(QStringLiteral("speed"), line.speed);
        set(QStringLiteral("calories"), line.calories);
        set(QStringLiteral("distance"), line.distance);
        set(QStringLiteral("heart"), line.heart);
        set(QStringLiteral("elevation"), line.elevationGain);
        set(QStringLiteral("watts"), line.watt);
        set(QStringLiteral("cadence"), line.cadence);
        set(QStringLiteral("resistance"), line.resistance);
        set(QStringLiteral("peloton_resistance"), line.peloton_resistance);
        set(QStringLiteral("inclination"), line.inclination);
        set(QStringLiteral("stepCount"), line.stepCount);
        set(QStringLiteral("strokescount"), line.totalStrokes);
        set(QStringLiteral("strokeslength"), line.avgStrokesLength);
        set(QStringLiteral("req_power"), line.target_watt);
        set(QStringLiteral("req_cadence"), line.target_cadence);
        set(QStringLiteral("req_resistance"), line.target_resistance);
        set(QStringLiteral("target_inclination"), line.target_inclination);
        // The charts under the tiles draw the plan of the training program from the first point with one of these:
        // the program is not continued, a new one starts after these points
        set(QStringLiteral("target_power"), 0);
        set(QStringLiteral("target_speed"), -1);
        // not kept in a line of the session
        set(QStringLiteral("peloton_req_resistance"), 0);
        sessionArray.append(point);
    }
}

void TemplateInfoSenderBuilder::previewSessionOnChart(QList<SessionLine> *session, FIT_SPORT sport) {
    previewSessionOnChart(session, sport, "");
}

void TemplateInfoSenderBuilder::previewSessionOnChart(QList<SessionLine> *session, FIT_SPORT sport, const QString &workoutName) {
    auto startTime = std::chrono::high_resolution_clock::now();
    qDebug() << "previewSessionOnChart: Starting with" << session->size() << "elements";
    
    clearPreviewSessionArray();
    auto afterClear = std::chrono::high_resolution_clock::now();
    qDebug() << "Clear took:" << std::chrono::duration_cast<std::chrono::milliseconds>(afterClear - startTime).count() << "ms";
    
    buildContext(true);
    auto afterContext = std::chrono::high_resolution_clock::now();
    qDebug() << "buildContext took:" << std::chrono::duration_cast<std::chrono::milliseconds>(afterContext - afterClear).count() << "ms";
    
    if (session->isEmpty()) {
        return;
    }
    
    // Pre-calculate stats for performance
    double avgWatts = 0, maxWatts = 0, avgHeart = 0, maxHeart = 0, avgSpeed = 0, maxSpeed = 0, avgCadence = 0, maxCadence = 0;
    double totalWatts = 0, totalHeart = 0, totalSpeed = 0, totalCadence = 0;
    int validWatts = 0, validHeart = 0, validSpeed = 0, validCadence = 0;
    
    // Single optimized pass
    for (const SessionLine &s : *session) {
        if (s.watt > 0) { totalWatts += s.watt; validWatts++; maxWatts = qMax((double)s.watt, maxWatts); }
        if (s.heart > 0) { totalHeart += s.heart; validHeart++; maxHeart = qMax((double)s.heart, maxHeart); }
        if (s.speed > 0) { totalSpeed += s.speed; validSpeed++; maxSpeed = qMax(s.speed, maxSpeed); }
        if (s.cadence > 0) { totalCadence += s.cadence; validCadence++; maxCadence = qMax((double)s.cadence, maxCadence); }
    }
    
    avgWatts = validWatts > 0 ? totalWatts / validWatts : 0;
    avgHeart = validHeart > 0 ? totalHeart / validHeart : 0;
    avgSpeed = validSpeed > 0 ? totalSpeed / validSpeed : 0;
    avgCadence = validCadence > 0 ? totalCadence / validCadence : 0;
    
    auto afterStats = std::chrono::high_resolution_clock::now();
    qDebug() << "Stats calculation took:" << std::chrono::duration_cast<std::chrono::milliseconds>(afterStats - afterContext).count() << "ms";
    
    // Pre-calculate common values outside the loop
    QSettings settings;
    const QString nickName = settings.value(QZSettings::user_nickname, QZSettings::default_user_nickname).toString();
    const QString displayNickName = nickName.isEmpty() ? QStringLiteral("N/A") : nickName;
    const QString displayWorkoutName = workoutName.isEmpty() ? QStringLiteral("FIT Workout") : workoutName;
    const QString instructorName = QStringLiteral("");
    
    // Get properly formatted date from first session element for summary display
    const QString workoutStartDateFormatted = !session->isEmpty() ? session->first().time.toString() : QStringLiteral("");
    
    auto afterPreCalc = std::chrono::high_resolution_clock::now();
    qDebug() << "Pre-calculation took:" << std::chrono::duration_cast<std::chrono::milliseconds>(afterPreCalc - afterStats).count() << "ms";
    
    // Reserve space for better performance
    previewSessionArray = QJsonArray();
    
    qDebug() << "Starting main loop with" << session->size() << "elements";
    int processedItems = 0;
    
    // Pre-create template QJsonObject for reuse
    QJsonObject itemTemplate;
    itemTemplate[QStringLiteral("speed_avg")] = avgSpeed;
    itemTemplate[QStringLiteral("speed_max")] = maxSpeed;
    itemTemplate[QStringLiteral("heart_avg")] = avgHeart;
    itemTemplate[QStringLiteral("heart_max")] = maxHeart;
    itemTemplate[QStringLiteral("watts_avg")] = avgWatts;
    itemTemplate[QStringLiteral("watts_max")] = maxWatts;
    itemTemplate[QStringLiteral("workoutName")] = displayWorkoutName;
    itemTemplate[QStringLiteral("instructorName")] = instructorName;
    itemTemplate[QStringLiteral("nickName")] = displayNickName;
    itemTemplate[QStringLiteral("cadence_avg")] = avgCadence;
    itemTemplate[QStringLiteral("cadence_max")] = maxCadence;
    if (!session->isEmpty() && (sport == FIT_SPORT_RUNNING || sport == FIT_SPORT_WALKING)) {
        itemTemplate[QStringLiteral("stepCount")] = session->last().stepCount;
        itemTemplate[QStringLiteral("stepCountLabel")] = QCoreApplication::translate("homeform", "Step Count");
    }
    itemTemplate[QStringLiteral("workoutStartDate")] = workoutStartDateFormatted;
    
    // Only the history preview uses these FIT fields. Never modify SessionLine's live metrics.
    const bool running = sport == FIT_SPORT_RUNNING || sport == FIT_SPORT_WALKING;
    if (running && std::isfinite(session->last().fitPreviewTotalAscent))
        itemTemplate[QStringLiteral("total_ascent")] = session->last().fitPreviewTotalAscent;
    FitHistoryGrade historyGrade;

    // Simple optimized loop - no coordinates
    for (const SessionLine &s : *session) {
        QJsonObject item = itemTemplate; // Copy template (includes workoutStartDate)
        
        // Time calculation (optimized)
        const int totalSeconds = s.elapsedTime;
        item[QStringLiteral("elapsed_s")] = totalSeconds % 60;
        item[QStringLiteral("elapsed_m")] = (totalSeconds % 3600) / 60;
        item[QStringLiteral("elapsed_h")] = totalSeconds / 3600;
        
        // Variable properties only
        item[QStringLiteral("speed")] = s.speed;
        item[QStringLiteral("calories")] = s.calories;
        item[QStringLiteral("distance")] = s.distance;
        item[QStringLiteral("heart")] = s.heart;
        item[QStringLiteral("elevation")] = s.elevationGain;
        item[QStringLiteral("watts")] = s.watt;
        
        // Sport-specific properties
        if (sport == FIT_SPORT_CYCLING) {
            item[QStringLiteral("cadence")] = s.cadence;
            item[QStringLiteral("resistance")] = s.resistance;
        } else if (sport == FIT_SPORT_ROWING) {
            item[QStringLiteral("cadence")] = s.cadence;
            item[QStringLiteral("resistance")] = s.resistance;
            item[QStringLiteral("strokescount")] = static_cast<int>(s.totalStrokes);
            item[QStringLiteral("strokeslength")] = static_cast<double>(s.avgStrokesLength);
        } else if (running) {
            const double grade = historyGrade.add(s.fitPreviewDistance, s.fitPreviewAltitude, s.fitPreviewGrade);
            if (std::isfinite(grade))
                item[QStringLiteral("inclination")] = grade;
            item[QStringLiteral("stridelength")] = s.instantaneousStrideLengthCM;
            item[QStringLiteral("groundcontact")] = s.groundContactMS;
            item[QStringLiteral("verticaloscillation")] = s.verticalOscillationMM;
        } else if (sport == FIT_SUB_SPORT_ELLIPTICAL) {
            item[QStringLiteral("cadence")] = s.cadence;
            item[QStringLiteral("resistance")] = s.resistance;
            item[QStringLiteral("inclination")] = s.inclination;
        }
        
        previewSessionArray.append(item);
        processedItems++;
        
        // Log progress every 1000 items
        if (processedItems % 1000 == 0) {
            auto currentTime = std::chrono::high_resolution_clock::now();
            qDebug() << "Processed" << processedItems << "items, elapsed:" 
                     << std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - afterPreCalc).count() << "ms";
        }
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto totalTime = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();
    auto loopTime = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - afterPreCalc).count();
    
    qDebug() << "previewSessionOnChart: Added" << previewSessionArray.size() << "elements to preview array";
    qDebug() << "Total time:" << totalTime << "ms, Main loop time:" << loopTime << "ms";
    qDebug() << "Average per item:" << (session->size() > 0 ? (double)loopTime / session->size() : 0) << "ms";
}
