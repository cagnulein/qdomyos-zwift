#ifndef IO_UNDER_QT
#import <Foundation/Foundation.h>
#import "workout_ai_bridge.h"

#include "../homeform.h"
#include "../trainprogram.h"
#include "../workouttextprocessor.h"
#include <QDir>
#include <QMetaObject>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QUrl>
#include <QRegularExpression>

namespace {
QString sanitizeWorkoutName(const QString &input) {
    QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) {
        trimmed = QStringLiteral("AI_Workout");
    }
    trimmed.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_\\- ]")), QStringLiteral("_"));
    trimmed.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral("_"));
    return trimmed;
}

NSString *pendingRequestPath(BOOL legacy = NO) {
    NSArray<NSString *> *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    NSString *documents = [paths firstObject];
    return [documents stringByAppendingPathComponent:legacy ? @"pending_workout_ai.json" : @"pending_workout_ai_preview.json"];
}

bool saveWorkoutPreviewJson(const QString &canonicalJson, QString *errorOut) {
    const auto doc = QJsonDocument::fromJson(canonicalJson.toUtf8());
    const auto deviceType = trainprogram::deviceTypeFromXmlKey(doc.object().value(QStringLiteral("device")).toString());
    if (deviceType == UNKNOWN) {
        if (errorOut) *errorOut = QStringLiteral("Unknown workout device");
        return false;
    }
    WorkoutTextProcessor::Result result = WorkoutTextProcessor::fromCanonicalJson(canonicalJson);
    if (result.rows.isEmpty()) {
        if (errorOut) {
            *errorOut = result.warning.isEmpty() ? QStringLiteral("Unable to parse canonical workout JSON")
                                                 : result.warning;
        }
        return false;
    }

    const QString workoutName = QStringLiteral("AI_Preview_") + sanitizeWorkoutName(result.title).left(80) +
                                QStringLiteral("_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString trainingDir = homeform::getWritableAppDir() + QStringLiteral("training/");
    QDir dir(trainingDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unable to create training directory");
        }
        return false;
    }

    const QString filePath = trainingDir + workoutName + QStringLiteral(".xml");
    if (!trainprogram::saveXML(filePath, result.rows, deviceType)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unable to save generated workout");
        }
        return false;
    }

    // Preview only: never load the active training program or issue equipment commands.
    if (auto *form = homeform::singleton())
        emit form->generatedWorkoutPreviewAvailable(QUrl::fromLocalFile(filePath));
    return true;
}

bool queueCanonicalPreview(NSString *canonicalJson, NSString **errorOut) {
    if (!canonicalJson || canonicalJson.length == 0) {
        if (errorOut) {
            *errorOut = @"Canonical workout JSON is empty";
        }
        return false;
    }

    NSDictionary *payload = @{ @"canonicalJson": canonicalJson };
    NSError *writeError = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:payload options:0 error:&writeError];
    if (!data || writeError) {
        if (errorOut) {
            *errorOut = writeError.localizedDescription ?: @"Unable to serialize pending workout request";
        }
        return false;
    }
    if (![data writeToFile:pendingRequestPath() options:NSDataWritingAtomic error:&writeError]) {
        if (errorOut) {
            *errorOut = writeError.localizedDescription ?: @"Unable to persist pending workout request";
        }
        return false;
    }
    return true;
}
} // namespace

static char *dupNSString(NSString *value) {
    if (!value) {
        return nullptr;
    }
    const char *utf8 = value.UTF8String;
    if (!utf8) {
        return nullptr;
    }
    size_t length = strlen(utf8);
    char *buffer = static_cast<char *>(malloc(length + 1));
    if (!buffer) {
        return nullptr;
    }
    memcpy(buffer, utf8, length + 1);
    return buffer;
}

bool ios_workout_ai_queue_canonical_workout(const char *canonicalJson, char **outError) {
    @autoreleasepool {
        NSString *canonicalWorkout = [NSString stringWithUTF8String:canonicalJson ?: ""];
        NSString *error = nil;
        BOOL ok;
        @synchronized (@"QZWorkoutPreviewQueue") {
            ok = queueCanonicalPreview(canonicalWorkout, &error);
        }
        if (ok) {
            dispatch_async(dispatch_get_main_queue(), ^{
                ios_workout_ai_consume_pending_request_if_needed();
            });
        }
        if (outError) {
            *outError = dupNSString(error);
        }
        return ok;
    }
}

void ios_workout_ai_consume_pending_request_if_needed(void) {
    @autoreleasepool {
        @synchronized (@"QZWorkoutPreviewQueue") {
            NSFileManager *manager = [NSFileManager defaultManager];
            // Drop old requests, including any previously persisted automatic start.
            [manager removeItemAtPath:pendingRequestPath(YES) error:nil];
            if (!homeform::singleton())
                return;
            NSData *data = [NSData dataWithContentsOfFile:pendingRequestPath()];
            if (!data)
                return;
            // Consume once before processing: repeated activation cannot replay it.
            if (![manager removeItemAtPath:pendingRequestPath() error:nil])
                return;
            NSError *readError = nil;
            NSDictionary *payload = [NSJSONSerialization JSONObjectWithData:data options:0 error:&readError];
            if (![payload isKindOfClass:[NSDictionary class]] || readError)
                return;
            NSString *canonicalJson = payload[@"canonicalJson"];
            if (![canonicalJson isKindOfClass:[NSString class]] || canonicalJson.length == 0)
                return;
            QString errorText;
            if (!saveWorkoutPreviewJson(QString::fromUtf8(canonicalJson.UTF8String), &errorText))
                homeform::singleton()->setToastRequested(errorText);
        }
    }
}

void ios_workout_ai_free_string(char *value) {
    if (value) {
        free(value);
    }
}

#endif
