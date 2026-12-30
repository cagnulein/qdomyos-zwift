#pragma once

#include <QString>
#include <QStringList>
#include <QRegularExpression>

// A session-only choice. A type is mandatory: the FTMS service does not identify equipment type.
struct GymUnnamedFtmsSelection {
    QString type;
    QString address;
    bool valid() const { return !type.isEmpty() && !address.isEmpty(); }
    bool matches(const QString &, const QString &candidateAddress) const {
        return valid() && !candidateAddress.isEmpty() &&
               address.compare(candidateAddress, Qt::CaseInsensitive) == 0;
    }
};

inline QStringList gymUnnamedFtmsOptions(bool gymMode, const QString &name, const QString &address, bool ftms) {
    if (!gymMode || !name.trimmed().isEmpty() || !ftms || address.isEmpty() ||
        address == QStringLiteral("00:00:00:00:00:00") ||
        address == QStringLiteral("{00000000-0000-0000-0000-000000000000}"))
        return {};
    return {QStringLiteral("Unnamed FTMS Treadmill [%1]").arg(address)};
}

inline GymUnnamedFtmsSelection parseGymUnnamedFtms(const QString &label) {
    const QRegularExpression expression(QStringLiteral("^Unnamed FTMS (Treadmill) \\[([^\\[\\]]+)\\]$"));
    const auto match = expression.match(label);
    if (!match.hasMatch())
        return {};
    const QString address = match.captured(2).trimmed();
    if (address.isEmpty() || address == QStringLiteral("00:00:00:00:00:00") ||
        address == QStringLiteral("{00000000-0000-0000-0000-000000000000}"))
        return {};
    return {match.captured(1), address};
}
