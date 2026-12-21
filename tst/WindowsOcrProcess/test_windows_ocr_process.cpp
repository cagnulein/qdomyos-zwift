#include "../../src/windows_ocr_process.h"
#include <QCoreApplication>
#include <QTextStream>
#include <cstdlib>

static void require(bool condition, const char *message) {
    if (!condition) {
        QTextStream(stderr) << message << Qt::endl;
        std::exit(1);
    }
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.contains("--success")) {
        QTextStream(stdout) << "8.5;2.0" << Qt::endl;
        return 0;
    }
    if (args.contains("--empty"))
        return 0;
    if (args.contains("--failure")) {
        QTextStream(stderr) << "ModuleNotFoundError: No module named 'paddleocr'" << Qt::endl;
        return 1;
    }

    const auto env = QProcessEnvironment::systemEnvironment();
    const auto executable = QCoreApplication::applicationFilePath();
    const WindowsOcrResult failed = runWindowsOcrProcess(executable, {"--failure"}, env);
    require(!failed.success && failed.error.contains("ModuleNotFoundError"), "failed OCR process not reported");
    require(windowsOcrRetryDelayMs(failed) == 5000, "failure must back off");
    const WindowsOcrResult empty = runWindowsOcrProcess(executable, {"--empty"}, env);
    require(empty.success && windowsOcrRetryDelayMs(empty) == 5000, "empty output must back off");
    const WindowsOcrResult recovered = runWindowsOcrProcess(executable, {"--success"}, env);
    require(recovered.success && recovered.output.trimmed() == "8.5;2.0", "OCR did not recover");
    require(windowsOcrRetryDelayMs(recovered) == 0, "successful OCR must not be delayed");
    const WindowsOcrResult missing = runWindowsOcrProcess(executable + "-missing", {}, env);
    require(!missing.success && windowsOcrRetryDelayMs(missing) == 5000, "missing interpreter must back off");
    return 0;
}
