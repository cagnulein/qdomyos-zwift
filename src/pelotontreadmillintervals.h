#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QtGlobal>
#include <algorithm>

namespace PelotonTreadmillIntervals {
struct Slice {
    int seconds;
    bool freestyle;
};

// Peloton sometimes labels a targetless running interval as floor, and can merge
// it with the following actual floor segment. Metadata offsets exclude the intro.
inline QList<Slice> splitFloor(int start, int end, const QJsonArray &segments, int intro) {
    if (start < 0 || end < start || end >= 86400)
        return {};
    if (intro != 0 && intro != 60)
        return {{end - start + 1, false}};

    struct Range { int start; int end; };
    QList<Range> freeRanges;
    for (const auto &value : segments) {
        const auto segment = value.toObject();
        if (segment.value(QStringLiteral("metrics_type")).toString() != QStringLiteral("running") ||
            !segment.value(QStringLiteral("start_time_offset")).isDouble() ||
            !segment.value(QStringLiteral("length")).isDouble())
            continue;
        const int parentStart = segment.value(QStringLiteral("start_time_offset")).toInt(-1);
        const int parentLength = segment.value(QStringLiteral("length")).toInt();
        if (parentStart < 0 || parentLength <= 0 || parentStart >= 86400 || parentLength >= 86400)
            continue;
        const int left = qMax(start, parentStart + intro);
        const int right = qMin(end + 1, parentStart + parentLength + intro);
        if (left >= right)
            continue;

        bool hasFreestyle = false;
        const auto subsegments = segment.value(QStringLiteral("subsegments_v2")).toArray();
        for (const auto &subValue : subsegments) {
            const auto sub = subValue.toObject();
            if (sub.value(QStringLiteral("display_name")).toString().compare(
                    QStringLiteral("Freestyle Pace"), Qt::CaseInsensitive) != 0 ||
                !sub.value(QStringLiteral("offset")).isDouble() ||
                !sub.value(QStringLiteral("length")).isDouble())
                continue;
            const int subStart = sub.value(QStringLiteral("offset")).toInt(-1);
            const int length = sub.value(QStringLiteral("length")).toInt();
            if (subStart < 0 || subStart >= 86400 || length <= 0 || length >= 86400 ||
                subStart + intro >= right || subStart + intro + length <= left)
                continue;
            const auto movements = sub.value(QStringLiteral("movements")).toArray();
            for (const auto &movement : movements) {
                if (movement.toObject().value(QStringLiteral("slug")).toString() == QStringLiteral("run")) {
                    hasFreestyle = true;
                    break;
                }
            }
            if (hasFreestyle)
                break;
        }
        // Keep the entire targetless portion inside this running segment manual,
        // including small differences between instructor and target-metric offsets.
        if (hasFreestyle)
            freeRanges.append({left, right});
    }
    std::sort(freeRanges.begin(), freeRanges.end(), [](const Range &a, const Range &b) {
        return a.start < b.start;
    });

    QList<Slice> result;
    int cursor = start;
    for (const Range &range : freeRanges) {
        if (range.end <= cursor)
            continue;
        if (range.start > cursor)
            result.append({range.start - cursor, false});
        const int freeStart = qMax(cursor, range.start);
        if (!result.isEmpty() && result.last().freestyle)
            result.last().seconds += range.end - freeStart;
        else
            result.append({range.end - freeStart, true});
        cursor = range.end;
    }
    if (cursor <= end)
        result.append({end + 1 - cursor, false});
    return result;
}
} // namespace PelotonTreadmillIntervals
