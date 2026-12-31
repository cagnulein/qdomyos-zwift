#ifndef WINDOWS_OCR_PROCESS_H
#define WINDOWS_OCR_PROCESS_H

#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>

struct WindowsOcrResult {
    QString output;
    QString error;
    bool success = false;
};

inline WindowsOcrResult runWindowsOcrProcess(const QString &program, const QStringList &arguments,
                                            const QProcessEnvironment &environment) {
    QProcess process;
    process.setProcessEnvironment(environment);
    process.start(program, arguments);
    const bool finished = process.waitForFinished(-1);
    WindowsOcrResult result;
    result.output = QString::fromLocal8Bit(process.readAllStandardOutput());
    result.error = QString::fromLocal8Bit(process.readAllStandardError());
    result.success = finished && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (!finished && result.error.isEmpty())
        result.error = process.errorString();
    return result;
}

inline unsigned long windowsOcrRetryDelayMs(const WindowsOcrResult &result) {
    return result.success && !result.output.trimmed().isEmpty() ? 0 : 5000;
}

#endif
