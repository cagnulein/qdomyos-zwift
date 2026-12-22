#include "windows_zwift_workout_paddleocr_thread.h"
#include "windows_ocr_process.h"
#include "devices/elliptical.h"
#include "devices/treadmill.h"
#if __has_include("aiserver.h")
#include "aiserver.h"
#endif
#include <QDateTime>
#include <QElapsedTimer>
#include <QDebug>
#include <QFile>
#include <QMetaEnum>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QThread>
#include <chrono>
#include <cmath>
#include <math.h>

using namespace std::chrono_literals;

windows_zwift_workout_paddleocr_thread::windows_zwift_workout_paddleocr_thread(bluetoothdevice *device) {
    this->device = device;
    emit debug("windows_zwift_workout_paddleocr_thread created!");
}

void windows_zwift_workout_paddleocr_thread::run() {
    float lastInclination = -100;
    float lastSpeed = -100;
#if defined(Q_OS_WINDOWS) && !defined(AISERVER)
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PATH", env.value("PATH") + ";" + QCoreApplication::applicationDirPath() + "\\python\\x64");
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(QCoreApplication::applicationDirPath());
#endif
    while (!isInterruptionRequested()) {
#if defined(Q_OS_WINDOWS) && !defined(AISERVER)
        WindowsOcrResult result;
        if (process.state() == QProcess::NotRunning) {
            process.start(QCoreApplication::applicationDirPath() + "\\python\\x64\\python.exe",
                          QStringList() << "-u" << "zwift-workout.py" << "--loop");
            if (!process.waitForStarted(10000)) {
                emit debug("OCR worker failed to start: " + process.errorString());
                QThread::msleep(5000);
                continue;
            }
        }
        QElapsedTimer timeout;
        timeout.start();
        while (!process.canReadLine() && process.state() != QProcess::NotRunning &&
               !isInterruptionRequested() && timeout.elapsed() < 60000) {
            process.waitForReadyRead(500);
            const QString error = QString::fromLocal8Bit(process.readAllStandardError());
            if (!error.isEmpty()) emit debug("python << ERR " + error);
        }
        if (isInterruptionRequested()) {
            process.kill();
            process.waitForFinished(5000);
            break;
        }
        if (!process.canReadLine()) {
            if (process.state() != QProcess::NotRunning) {
                emit debug("OCR worker timed out");
                process.kill();
                process.waitForFinished(5000);
            }
            QThread::msleep(5000);
            continue;
        }
        const QString line = QString::fromLocal8Bit(process.readLine()).trimmed();
        if (!line.startsWith("QZ_OCR:")) continue;
        result.success = true;
        result.output = line.mid(7);
#else
        WindowsOcrResult result = runPython("zwift-workout.py");
#endif
        const unsigned long delayMs = windowsOcrRetryDelayMs(result);
        if (delayMs) {
            QThread::msleep(delayMs);
            continue;
        }
        const QString ret = result.output;
        if (ret.length() > 0) {
            QStringList list = ret.split(";");
            if (list.length() >= 2) {
                bool speedValid = false, inclineValid = false;
                const double speed = list.at(0).trimmed().toDouble(&speedValid);
                const double incline = list.at(1).trimmed().toDouble(&inclineValid);
                speedValid = speedValid && std::isfinite(speed) && speed >= 0;
                inclineValid = inclineValid && std::isfinite(incline);
                emit ocrReading(speedValid, speed, inclineValid, incline);
                emit debug("windows_zwift_workout_paddleocr_thread onInclination " + list.at(1) + " onSpeed " +
                           list.at(0).toFloat());
                if (!list.at(1).toUpper().contains("NONE")) {
                    float inc = list.at(1).toFloat();
                    if (inc != lastInclination)
                        emit onInclination(inc, inc);
                    lastInclination = inc;
                }
                if (!list.at(0).toUpper().contains("NONE")) {
                    float speed = list.at(0).toFloat();
                    if (speed != lastSpeed)
                        emit onSpeed(speed);
                    lastSpeed = speed;
                }
            }
        }
    }
}

WindowsOcrResult windows_zwift_workout_paddleocr_thread::runPython(QString command) {
#ifdef Q_OS_WINDOWS
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    QString currentPath = env.value("PATH");
    QString updatedPath = currentPath + ";" + QCoreApplication::applicationDirPath() + "\\python\\x64;C:\\Program Files\\CodeProject\\AI\\modules\\OCR\\bin\\windows\\python37\\venv\\Scripts";
    env.insert("PATH", updatedPath);

    qDebug() << "run >> " << command;
#ifndef AISERVER
    const QString python = "python\\x64\\python.exe";
#else
    const QString python = "C:\\Program Files\\CodeProject\\AI\\modules\\OCR\\bin\\windows\\python37\\venv\\Scripts\\python.exe";
#endif
    QProcess process;
    process.setProcessEnvironment(env);
    process.start(python, command.split(' '));
    while (process.state() != QProcess::NotRunning && !isInterruptionRequested())
        process.waitForFinished(500);
    if (isInterruptionRequested() && process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(5000);
    }
    WindowsOcrResult result;
    result.output = QString::fromLocal8Bit(process.readAllStandardOutput());
    result.error = QString::fromLocal8Bit(process.readAllStandardError());
    result.success = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0 && !isInterruptionRequested();
    emit debug("python << OUT " + result.output);
    emit debug("python << ERR " + result.error);
#else
    WindowsOcrResult result;
#endif
    return result;
}
