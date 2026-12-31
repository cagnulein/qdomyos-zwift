#include "windows_zwift_incline_paddleocr_thread.h"
#include "devices/elliptical.h"
#if __has_include("aiserver.h")
#include "aiserver.h"
#endif
#include "treadmill.h"
#include <QDateTime>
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

windows_zwift_incline_paddleocr_thread::windows_zwift_incline_paddleocr_thread(bluetoothdevice *device) {
    this->device = device;
    emit debug("windows_zwift_incline_paddleocr_thread created!");
}

void windows_zwift_incline_paddleocr_thread::run() {
    while (!isInterruptionRequested()) {
        QSettings settings;
        QString ret;
        const bool climbPortal = settings.value(QZSettings::zwift_ocr_climb_portal, QZSettings::default_zwift_ocr_climb_portal).toBool();
        if (climbPortal)
            ret = runPython("zwift-incline-climb-portal.py");
        else
            ret = runPython("zwift-incline.py");
        bool valid = false;
        const double incline = ret.trimmed().toDouble(&valid);
        if (valid && std::isfinite(incline)) {
            emit debug("windows_zwift_incline_paddleocr_thread onInclination " + QString::number(incline));
            emit onInclination(incline, incline, climbPortal);
        }
        msleep(100);
    }
}

QString windows_zwift_incline_paddleocr_thread::runPython(QString command) {
#ifdef Q_OS_WINDOWS
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    QString currentPath = env.value("PATH");
    QString updatedPath = currentPath + ";" + QCoreApplication::applicationDirPath() + "\\python\\x64;C:\\Program Files\\CodeProject\\AI\\modules\\OCR\\bin\\windows\\python37\\venv\\Scripts";
    env.insert("PATH", updatedPath);

    QProcess process;
    process.setProcessEnvironment(env);
    //qDebug() << "env >> " << env.value("PATH");
    qDebug() << "run >> " << command;
#ifndef AISERVER    
    process.start("python\\x64\\python.exe", QStringList(command.split(' ')));
#else
    process.start("C:\\Program Files\\CodeProject\\AI\\modules\\OCR\\bin\\windows\\python37\\venv\\Scripts\\python.exe", QStringList(command.split(' ')));
#endif
    while (process.state() != QProcess::NotRunning && !isInterruptionRequested())
        process.waitForFinished(500);
    if (isInterruptionRequested() && process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(5000);
    }

    QString out = process.readAllStandardOutput();
    QString err = process.readAllStandardError();

    emit debug("python << OUT " + out);
    emit debug("python << ERR " + err);
#else
    QString out;
#endif
    return out;
}
