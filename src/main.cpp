#include <QApplication>
#include <QStyleFactory>
#include <stdio.h>
#include <stdlib.h>
#ifdef Q_OS_LINUX
#ifndef Q_OS_ANDROID
#include <unistd.h> // getuid
#include "EventHandler.h"
#endif
#endif
#ifdef Q_OS_ANDROID
#include <unistd.h> // _exit
#endif
#include <QQmlContext>
#include <qz_build_info.h>
#include <QTranslator>
#include <QLocale>
#include "logwriter.h"
#include "bluetooth.h"
#include "devices/domyostreadmill/domyostreadmill.h"
#include "homeform.h"
#include "mainwindow.h"
#include "qfit.h"
#include "virtualdevices/virtualtreadmill.h"
#include <QDir>
#include <QGuiApplication>
#include <QFileOpenEvent>
#include <QEvent>
#include <QLoggingCategory>
#include <QOperatingSystemVersion>
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QStandardPaths>
#include <QList>

// Android support logs must remain available even in optimized native builds.
#if defined(Q_OS_ANDROID) && defined(QT_NO_DEBUG_OUTPUT)
#error "QZ Android builds must keep qDebug output enabled"
#endif
#ifdef CHARTJS
#include <QtWebView/QtWebView>
#endif

#include "mqttpublisher.h"
#include "androidstatusbar.h"
#include "fontmanager.h"
#include "filesearcher.h"

#ifdef Q_OS_ANDROID
#include "accessibletextedit.h"
#include "keepawakehelper.h"
#include <QAccessible>
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QAtomicInt>
#include <QKeyEvent>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSemaphore>
#include <QSet>
#include <QSharedPointer>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QtAndroid>
#include <QtMath>
#include <QVector>
#include <QWindow>
#include <algorithm>
#include <chrono>
#include <jni.h>
#if QT_VERSION < QT_VERSION_CHECK(5, 15, 9)
#include <QtCore/private/qjni_p.h>
#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/private/qhighdpiscaling_p.h>
#include <qpa/qplatformaccessibility.h>
#include <qpa/qplatformintegration.h>
#endif
#endif

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
#include "windowonscreen.h"
#include <QScopeGuard>
#include <QScreen>
#include <QSharedPointer>
#include <QWindow>
#endif

#ifdef Q_OS_MACOS
#include "macos/lockscreen.h"
#endif

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

#include "osc.h"

#include "handleurl.h"
#include "mywhooshlink.h"
#include "authutils.h"

class OAuthCallbackEventFilter : public QObject {
  public:
    bool eventFilter(QObject *watched, QEvent *event) override {
#ifdef Q_OS_IOS
        Q_UNUSED(watched)
        if (event->type() == QEvent::FileOpen) {
            auto *fileEvent = static_cast<QFileOpenEvent *>(event);
            const QUrl url = fileEvent->url();
            qDebug() << "QZ iOS FileOpen event received" << sanitizedOAuthCallbackUrl(url);
            if (url.isValid() && url.host() == QStringLiteral("www.qzfitness.com") &&
                url.path().startsWith(QStringLiteral("/peloton/callback")) && homeform::singleton()) {
                qDebug() << "QZ iOS FileOpen matched Peloton callback";
                QMetaObject::invokeMethod(homeform::singleton(), "handleOAuthCallbackUrl", Qt::QueuedConnection,
                                          Q_ARG(QString, url.toString()));
            } else {
                qDebug() << "QZ iOS FileOpen ignored";
            }
        }
#else
        Q_UNUSED(watched)
        Q_UNUSED(event)
#endif
        return false;
    }
};

bool logs = true;
bool noWriteResistance = false;
bool noHeartService = true;
bool noConsole = false;
bool onlyVirtualBike = false;
bool onlyVirtualTreadmill = false;
bool testPeloton = false;
bool testHomeFitnessBudy = false;
bool testPowerZonePack = false;
QString peloton_username = "";
QString peloton_password = "";
QString pzp_username = "";
QString pzp_password = "";
bool fit_file_saved_on_quit = false;
QString mqtt_host = "";
int mqtt_port = -1;
QString mqtt_username = "";
QString mqtt_password = "";
QString mqtt_deviceid = "";
bool testResistance = false;
bool forceQml = true;
bool miles = false;
bool bluetooth_no_reconnection = false;
bool bluetooth_relaxed = false;
bool bike_cadence_sensor = false;
bool bike_power_sensor = false;
bool battery_service = false;
bool service_changed = false;
bool bike_wheel_revs = false;
bool run_cadence_sensor = false;
bool horizon_treadmill_7_8 = false;
bool horizon_treadmill_force_ftms = false;
bool nordictrack_10_treadmill = false;
bool proform_performance_300i_treadmill = false;
bool reebok_fr30_treadmill = false;
bool zwift_play = false;
bool zwift_click = false;
bool zwift_play_emulator = false;
bool virtual_device_bluetooth = true;
QString eventGearDevice = QStringLiteral("");
QString trainProgram;
QString deviceName = QLatin1String("");
uint32_t pollDeviceTime = 200;
int8_t bikeResistanceOffset = 4;
double bikeResistanceGain = 1.0;
QString power_sensor_name = QStringLiteral("Disabled");
bool power_sensor_as_treadmill = false;
bool smokeTest = false;
QString logfilename = QStringLiteral("debug-") +
                      QDateTime::currentDateTime()
                          .toString()
                          .replace(QStringLiteral(":"), QStringLiteral("_"))
                          .replace(QStringLiteral(" "), QStringLiteral("_"))
                          .replace(QStringLiteral("."), QStringLiteral("_")) +
                      QStringLiteral(".log");
QUrl profileToLoad;
static const QtMessageHandler QT_DEFAULT_MESSAGE_HANDLER = qInstallMessageHandler(0);

// Function to display help information and exit
void displayHelp() {
    // Test string for translation workflow - will be extracted by lupdate
    QString testTranslation = QCoreApplication::translate("main", "QDomyos-Zwift - Fitness Equipment Bridge");
    Q_UNUSED(testTranslation); // Suppress unused variable warning

    printf("qDomyos-Zwift Usage:\n");
    printf("General options:\n");
    printf("  -h, --help                    Display this help message and exit\n");
    printf("  -no-gui                       Run in non-GUI mode\n");
    printf("  -qml                          Force QML mode\n");
    printf("  -noqml                        Disable QML mode\n");
    printf("  -miles                        Use miles instead of kilometers\n");
    printf("  -no-console                   Disable console output\n");
    printf("  -no-log                       Disable logging\n");
    printf("  -profile <name>               Load specific profile\n");

    printf("\nDevice configuration:\n");
    printf("  -name <device_name>           Set device name\n");
    printf("  -poll-device-time <ms>        Set device polling time in milliseconds\n");
    printf("  -no-write-resistance          Disable resistance writing\n");
    printf("  -no-heart-service             Disable heart rate service\n");
    printf("  -heart-service                Enable heart rate service\n");
    printf("  -no-virtual-device-bluetooth  Disable virtual device bluetooth\n");

    printf("\nBike specific options:\n");
    printf("  -only-virtualbike             Run only virtual bike mode\n");
    printf("  -bike-resistance-gain <value> Set bike resistance gain\n");
    printf("  -bike-resistance-offset <value> Set bike resistance offset\n");
    printf("  -bike-cadence-sensor          Enable bike cadence sensor\n");
    printf("  -bike-power-sensor            Enable bike power sensor\n");
    printf("  -bike-wheel-revs              Enable bike wheel revolution tracking\n");
    printf("  -power-sensor-name <name>     Set power sensor name\n");
    printf("  -power-sensor-as-treadmill    Use power sensor as treadmill\n");

    printf("\nTreadmill specific options:\n");
    printf("  -only-virtualtreadmill        Run only virtual treadmill mode\n");
    printf("  -run-cadence-sensor           Enable run cadence sensor\n");
    printf("  -horizon-treadmill-7-8        Enable Horizon 7.8 treadmill support\n");
    printf("  -horizon-treadmill-force-ftms Force FTMS for Horizon treadmill\n");
    printf("  -nordictrack-10-treadmill     Enable NordicTrack 10 treadmill support\n");
    printf("  -proform-perf-300i-treadmill  Enable Proform Performance 300i support\n");
    printf("  -reebok_fr30_treadmill        Enable Reebok FR30 treadmill support\n");

    printf("\nBluetooth options:\n");
    printf("  -no-reconnection              Disable bluetooth reconnection\n");
    printf("  -bluetooth_relaxed            Enable relaxed bluetooth mode\n");
    printf("  -battery-service              Enable battery service\n");
    printf("  -service-changed              Enable service changed notifications\n");
    printf("  -bluetooth-event-gear-device <device> Set bluetooth event gear device\n");

    printf("\nIntegration options:\n");
    printf("  -zwift_play                   Enable Zwift Play\n");
    printf("  -zwift_click                  Enable Zwift Click\n");
    printf("  -zwift_play_emulator          Enable Zwift Play emulator\n");
    printf("  -test-peloton                 Enable Peloton test mode\n");
    printf("  -test-hfb                     Enable Home Fitness Buddy test mode\n");
    printf("  -test-pzp                     Enable Power Zone Pack test mode\n");
    printf("  -smoke-test                   Run smoke test (verify Qt loads, print SMOKE_OK, exit)\n");
    printf("  -train <program>              Specify training program\n");

    printf("\nPeloton options:\n");
    printf("  -peloton-username <username>  Set Peloton username\n");
    printf("  -peloton-password <password>  Set Peloton password\n");

    printf("\nPower Zone Pack options:\n");
    printf("  -pzp-username <username>      Set Power Zone Pack username\n");
    printf("  -pzp-password <password>      Set Power Zone Pack password\n");

    printf("\nMQTT options:\n");
    printf("  -mqtt-host <hostname>         Set MQTT broker hostname\n");
    printf("  -mqtt-port <port>             Set MQTT broker port (default: 1883)\n");
    printf("  -mqtt-username <username>     Set MQTT username\n");
    printf("  -mqtt-password <password>     Set MQTT password\n");
    printf("  -mqtt-deviceid <deviceid>     Set MQTT device ID\n");

    printf("\nOther options:\n");
    printf("  -test-resistance              Enable resistance testing\n");
    printf("  -fit-file-saved-on-quit       Save FIT file on application quit\n");

    exit(0);
}


#ifdef Q_CC_MSVC
#include <windows.h>
#include <dbghelp.h>
#include <rtcapi.h>
#include <cstdio>

void PrintStack() {
    CONTEXT context = {};
    RtlCaptureContext(&context);

    STACKFRAME64 stackFrame = {};
    stackFrame.AddrPC.Offset = context.Rip;  // Per x64, usa Rip
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context.Rbp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context.Rsp;
    stackFrame.AddrStack.Mode = AddrModeFlat;

    HANDLE process = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();

    SymInitialize(process, NULL, TRUE);

    while (StackWalk64(
        IMAGE_FILE_MACHINE_AMD64, process, thread, &stackFrame, &context,
        NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) {
        printf("Address: 0x%llx\n", stackFrame.AddrPC.Offset);
    }

    SymCleanup(process);
}

int __cdecl CustomRTCErrorHandler(int errorType, const wchar_t* filename, int linenumber, 
                           const wchar_t* moduleName, const wchar_t* format, ...)
{
    // Buffer for the formatted error message
    wchar_t errorMessage[512];
    va_list args;
    
    // Format the error message using varargs
    va_start(args, format);
    vswprintf(errorMessage, sizeof(errorMessage)/sizeof(wchar_t), format, args);
    va_end(args);
    
    // Print complete error information
    fwprintf(stderr, L"Runtime Error Check Failed!\n");
    fwprintf(stderr, L"Error Type: %d\n", errorType);
    fwprintf(stderr, L"File: %ls\n", filename ? filename : L"Unknown");
    fwprintf(stderr, L"Line: %d\n", linenumber);
    fwprintf(stderr, L"Module: %ls\n", moduleName ? moduleName : L"Unknown");
    fwprintf(stderr, L"Error Message: %ls\n", errorMessage);
    fwprintf(stderr, L"----------------------------------------\n");
    
    #ifdef _DEBUG
        __debugbreak();  // Break into debugger in debug builds
    #endif
  
    PrintStack();

    return 1;  // Return non-zero to indicate error was handled    
}
#endif

#ifdef Q_OS_WIN
#include <windows.h>
#include <io.h>

// QZ is a console program, so that -h and -no-gui can print. Started from Explorer or a shortcut it gets a
// console of its own, an empty window next to the one of QZ: close it. A console with other processes in it
// (QZ was started from cmd or PowerShell) stays, with the log in it.
static void closeOwnConsole() {
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) != 1)
        return;
    const bool in = _isatty(_fileno(stdin));
    // This closes the console handles too, and Windows gives their numbers to the next files QZ opens: printf
    // and the log would write into those
    FreeConsole();
    if (in)
        freopen("NUL", "r", stdin);
    freopen("NUL", "w", stdout);
    freopen("NUL", "w", stderr);
}

// The other way round for a start that needs one, see needsConsole(). From Windows 11 24H2 on, the manifest
// (windows/qdomyos-zwift.manifest) keeps Windows from making a console, and this function of the same Windows makes
// it, unless there is one already or the parent process asked for none. Older Windows has no such function and has
// made the console before main()
static void openConsole() {
    typedef HRESULT(WINAPI * AllocConsoleWithOptionsFunction)(void *options, int *result);
    const auto alloc = reinterpret_cast<AllocConsoleWithOptionsFunction>(reinterpret_cast<void *>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "AllocConsoleWithOptions")));
    int result = 0;
    if (!alloc || FAILED(alloc(nullptr, &result)) || result != 1) // 1 is ALLOC_CONSOLE_RESULT_NEW_CONSOLE
        return;
    // only the streams that go nowhere, not the ones redirected to a file or a pipe
    if (_fileno(stdin) < 0)
        freopen("CONIN$", "r", stdin);
    if (_fileno(stdout) < 0)
        freopen("CONOUT$", "w", stdout);
    if (_fileno(stderr) < 0)
        freopen("CONOUT$", "w", stderr);
}

static bool isRedirected(FILE *stream) { return _fileno(stream) >= 0 && !_isatty(_fileno(stream)); }

// Without a window of QZ the console is the only thing to end it with. With the output redirected to a file or a pipe
// the log has to get there: without a console window Qt sends its messages to the debugger and not to stderr
static bool needsConsole(bool hasWindow) { return !hasWindow || isRedirected(stdout) || isRedirected(stderr); }
#endif

QCoreApplication *createApplication(int &argc, char *argv[]) {

    QSettings settings;
    bool nogui = false;
    QString missingProfile;

    for (int i = 1; i < argc; ++i) {
        if (!qstrcmp(argv[i], "-h") || !qstrcmp(argv[i], "--help")) {
            displayHelp();
            // displayHelp() will exit the program
        }
        if (!qstrcmp(argv[i], "-no-gui")) {
            nogui = true;
            forceQml = false;
        }
        if (!qstrcmp(argv[i], "-qml"))
            forceQml = true;
        if (!qstrcmp(argv[i], "-noqml"))
            forceQml = false;
        if (!qstrcmp(argv[i], "-miles"))
            miles = true;
        if (!qstrcmp(argv[i], "-no-console"))
            noConsole = true;
        if (!qstrcmp(argv[i], "-test-resistance"))
            testResistance = true;
        if (!qstrcmp(argv[i], "-no-virtual-device-bluetooth"))
            virtual_device_bluetooth = false;
        if (!qstrcmp(argv[i], "-no-log"))
            logs = false;
        if (!qstrcmp(argv[i], "-no-write-resistance"))
            noWriteResistance = true;
        if (!qstrcmp(argv[i], "-no-heart-service"))
            noHeartService = true;
        if (!qstrcmp(argv[i], "-heart-service"))
            noHeartService = false;
        if (!qstrcmp(argv[i], "-only-virtualbike"))
            onlyVirtualBike = true;
        if (!qstrcmp(argv[i], "-only-virtualtreadmill"))
            onlyVirtualTreadmill = true;
        if (!qstrcmp(argv[i], "-no-reconnection"))
            bluetooth_no_reconnection = true;
        if (!qstrcmp(argv[i], "-bluetooth_relaxed"))
            bluetooth_relaxed = true;
        if (!qstrcmp(argv[i], "-bike-cadence-sensor"))
            bike_cadence_sensor = true;
        if (!qstrcmp(argv[i], "-bike-power-sensor"))
            bike_power_sensor = true;
        if (!qstrcmp(argv[i], "-battery-service"))
            battery_service = true;
        if (!qstrcmp(argv[i], "-service-changed"))
            service_changed = true;
        if (!qstrcmp(argv[i], "-bike-wheel-revs"))
            bike_wheel_revs = true;
        if (!qstrcmp(argv[i], "-run-cadence-sensor"))
            run_cadence_sensor = true;
        if (!qstrcmp(argv[i], "-horizon-treadmill-7-8"))
            horizon_treadmill_7_8 = true; 
        if (!qstrcmp(argv[i], "-horizon-treadmill-force-ftms"))
            horizon_treadmill_force_ftms = true; 
        if (!qstrcmp(argv[i], "-nordictrack-10-treadmill"))
            nordictrack_10_treadmill = true;
        if (!qstrcmp(argv[i], "-proform-perf-300i-treadmill"))
            proform_performance_300i_treadmill = true;
        if (!qstrcmp(argv[i], "-reebok_fr30_treadmill"))
            reebok_fr30_treadmill = true;
        if (!qstrcmp(argv[i], "-zwift_play"))
            zwift_play = true;
        if (!qstrcmp(argv[i], "-zwift_click"))
            zwift_click = true;
        if (!qstrcmp(argv[i], "-zwift_play_emulator"))
            zwift_play_emulator = true;
        if (!qstrcmp(argv[i], "-test-peloton"))
            testPeloton = true;
        if (!qstrcmp(argv[i], "-test-hfb"))
            testHomeFitnessBudy = true;
        if (!qstrcmp(argv[i], "-test-pzp"))
            testPowerZonePack = true;
        if (!qstrcmp(argv[i], "-smoke-test")) {
            smokeTest = true;
            nogui = true;
        }
        if (!qstrcmp(argv[i], "-train")) {

            trainProgram = argv[++i];
        }
        if (!qstrcmp(argv[i], "-name")) {

            deviceName = argv[++i];
        }
        if (!qstrcmp(argv[i], "-bluetooth-event-gear-device")) {

            eventGearDevice = argv[++i];
        }
        if (!qstrcmp(argv[i], "-peloton-username")) {

            peloton_username = argv[++i];
        }
        if (!qstrcmp(argv[i], "-peloton-password")) {

            peloton_password = argv[++i];
        }
        if (!qstrcmp(argv[i], "-pzp-username")) {

            pzp_username = argv[++i];
        }
        if (!qstrcmp(argv[i], "-pzp-password")) {

            pzp_password = argv[++i];
        }
        if (!qstrcmp(argv[i], "-poll-device-time")) {

            pollDeviceTime = atol(argv[++i]);
        }
        if (!qstrcmp(argv[i], "-bike-resistance-gain")) {

            bikeResistanceGain = atof(argv[++i]);
        }
        if (!qstrcmp(argv[i], "-bike-resistance-offset")) {

            bikeResistanceOffset = atoi(argv[++i]);
        }
        if (!qstrcmp(argv[i], "-fit-file-saved-on-quit")) {
            fit_file_saved_on_quit = true;
        }
        if (!qstrcmp(argv[i], "-profile")) {
            QString profileName = argv[++i];
            if (QFile::exists(homeform::getProfileDir() + "/" + profileName + ".qzs")) {
                profileToLoad = QUrl::fromLocalFile(homeform::getProfileDir() + "/" + profileName + ".qzs");
            } else {
                missingProfile = homeform::getProfileDir() + "/" + profileName;
            }
        }
        if (!qstrcmp(argv[i], "-power-sensor-name")) {
            power_sensor_name = argv[++i];
        }
        if (!qstrcmp(argv[i], "-power-sensor-as-treadmill")) {
            power_sensor_as_treadmill = true;
        }
        if (!qstrcmp(argv[i], "-mqtt-host")) {
            mqtt_host = argv[++i];
        }
        if (!qstrcmp(argv[i], "-mqtt-port")) {
            mqtt_port = atoi(argv[++i]);
        }
        if (!qstrcmp(argv[i], "-mqtt-username")) {
            mqtt_username = argv[++i];
        }
        if (!qstrcmp(argv[i], "-mqtt-password")) {
            mqtt_password = argv[++i];
        }
        if (!qstrcmp(argv[i], "-mqtt-deviceid")) {
            mqtt_deviceid = argv[++i];
        }
    }

#ifdef Q_OS_WIN
    // not with -noqml: some of its modes (-only-virtualbike, -test-peloton) have no window to end QZ with
    if (needsConsole(!nogui && forceQml))
        openConsole();
    else
        closeOwnConsole();
#endif
    // Only now: with its first message Qt decides for good if there is a console to write to
    if (!missingProfile.isEmpty())
        qDebug() << missingProfile << "not found!";

    if (nogui) {
        return new QCoreApplication(argc, argv);
    } else if (forceQml) {
        return new QApplication(argc, argv);
    } else {

        QApplication *a = new QApplication(argc, argv);

        a->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

        /*QFont defaultFont = QApplication::font();
        defaultFont.setPointSize(defaultFont.pointSize()+2);
        qApp->setFont(defaultFont);*/

        // modify palette to dark
        QPalette darkPalette;
        darkPalette.setColor(QPalette::Window, QColor(53, 53, 53));
        darkPalette.setColor(QPalette::WindowText, Qt::white);
        darkPalette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(127, 127, 127));
        darkPalette.setColor(QPalette::Base, QColor(42, 42, 42));
        darkPalette.setColor(QPalette::AlternateBase, QColor(66, 66, 66));
        darkPalette.setColor(QPalette::ToolTipBase, Qt::white);
        darkPalette.setColor(QPalette::ToolTipText, Qt::white);
        darkPalette.setColor(QPalette::Text, Qt::white);
        darkPalette.setColor(QPalette::Disabled, QPalette::Text, QColor(127, 127, 127));
        darkPalette.setColor(QPalette::Dark, QColor(35, 35, 35));
        darkPalette.setColor(QPalette::Shadow, QColor(20, 20, 20));
        darkPalette.setColor(QPalette::Button, QColor(53, 53, 53));
        darkPalette.setColor(QPalette::ButtonText, Qt::white);
        darkPalette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(127, 127, 127));
        darkPalette.setColor(QPalette::BrightText, Qt::red);
        darkPalette.setColor(QPalette::Link, QColor(42, 130, 218));
        darkPalette.setColor(QPalette::Highlight, QColor(42, 130, 218));
        darkPalette.setColor(QPalette::Disabled, QPalette::Highlight, QColor(80, 80, 80));
        darkPalette.setColor(QPalette::HighlightedText, Qt::white);
        darkPalette.setColor(QPalette::Disabled, QPalette::HighlightedText, QColor(127, 127, 127));

        qApp->setPalette(darkPalette);

        return a;
    }
}

// Global thread and writer instance
static QThread *logThread = nullptr;
static LogWriter *logWriter = nullptr;

void initializeLogThread() {
    if (!logThread) {
        logThread = new QThread();
        logWriter = new LogWriter();
        logWriter->moveToThread(logThread);
        logThread->start();
    }
}

void myMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg) {

    // QSettings only for the first call: this runs for every log line, even with the debug log off
    static bool logdebug =
        QSettings().value(QZSettings::log_debug, QZSettings::default_log_debug).toBool() || homeform::firstSetupLog;
#if defined(Q_OS_LINUX) // Linux OS does not read settings file for now
    if ( (logs == false && !forceQml) || (logdebug == false && forceQml))
#else
    if (logdebug == false)
#endif
    {
        // Qt aborts after a fatal message: print it even with the log off
        if (type == QtFatalMsg)
            (*QT_DEFAULT_MESSAGE_HANDLER)(type, context, msg);
        return;
    }

    // QByteArray localMsg = msg.toLocal8Bit(); // NOTE: clazy-unused-non-trivial-variable
    const char *file = context.file ? context.file : "";
    const char *function = context.function ? context.function : "";
    QString txt = QDateTime::currentDateTime().toString() + QStringLiteral(" ") +
                  QString::number(QDateTime::currentMSecsSinceEpoch()) + QStringLiteral(" ");
    switch (type) {
    case QtInfoMsg:
        txt += QStringLiteral("Info: %1 %2 %3\n").arg(file, function, msg); // NOTE: clazy-qstring-arg
        break;
    case QtDebugMsg:
        txt += QStringLiteral("Debug: %1 %2 %3\n").arg(file, function, msg); // NOTE: clazy-qstring-arg
        break;
    case QtWarningMsg:
        txt += QStringLiteral("Warning: %1 %2 %3\n").arg(file, function, msg); // NOTE: clazy-qstring-arg
        break;
    case QtCriticalMsg:
        txt += QStringLiteral("Critical: %1 %2 %3\n").arg(file, function, msg); // NOTE: clazy-qstring-arg
        break;
    case QtFatalMsg:
        txt += QStringLiteral("Fatal: %1 %2 %3\n").arg(file, function, msg); // NOTE: clazy-qstring-arg
        // the log thread would not get to this line before the abort: write it here
        if (logs == true || logdebug == true)
            LogWriter().writeLog(homeform::getWritableAppDir() + logfilename, txt);
        (*QT_DEFAULT_MESSAGE_HANDLER)(type, context, msg);
        abort();
    }

    if (logs == true || logdebug == true) {

        QString path = homeform::getWritableAppDir();

        // Ensure thread is initialized
        initializeLogThread();

        // Write log in the worker thread
        QMetaObject::invokeMethod(logWriter, "writeLog",
                                 Qt::QueuedConnection,
                                 Q_ARG(QString, path + logfilename),
                                 Q_ARG(QString, txt));

    }
    (*QT_DEFAULT_MESSAGE_HANDLER)(type, context, msg);
}

#ifdef Q_OS_ANDROID
// A Flickable a screen reader scrolls (scrollItemIntoView(), pageFlickable()): an interactive one, or
// one the page scrolls with a MouseArea of its own and says so with scrolledByPage: true (the grid of
// the home page while its tiles are moved)
static bool scrollsForScreenReader(QQuickItem *flickable) {
    return flickable->inherits("QQuickFlickable") &&
           (flickable->property("interactive").toBool() || flickable->property("scrolledByPage").toBool());
}

// The contentY a Flickable can be scrolled to, from top to bottom, with its margins and origin
static void contentYRange(QQuickItem *flickable, qreal *top, qreal *bottom) {
    const qreal originY = flickable->property("originY").toReal();
    *top = originY - flickable->property("topMargin").toReal();
    *bottom = qMax(*top, originY + flickable->property("contentHeight").toReal() +
                             flickable->property("bottomMargin").toReal() - flickable->height());
}

// How much of the top of a Flickable an item drawn over its content hides: a child of the Flickable itself,
// not of its contentItem, starting at the top and shorter than half the view (the copy of the header of the
// open section in the modern look, UiStickyHeader.qml; a scroll bar runs the whole height and is not
// counted), with the parts of it shown below its edge (the rows fade out under the copy while the section
// goes on below it), as qzCoveredTop() of ios_app_delegate.mm for VoiceOver
static qreal coveredTop(QQuickItem *flickable) {
    QQuickItem *content = qvariant_cast<QQuickItem *>(flickable->property("contentItem"));
    const qreal half = flickable->height() / 2;
    qreal covered = 0;
    const auto children = flickable->childItems();
    for (QQuickItem *child : children) {
        if (child == content || !child->isVisible() || child->opacity() <= 0)
            continue;
        if (child->y() > 1 || child->height() >= half)
            continue;
        qreal bottom = child->y() + child->height();
        const auto parts = child->childItems();
        for (QQuickItem *part : parts)
            if (part->isVisible() && part->opacity() > 0 && part->height() < half)
                bottom = qMax(bottom, child->y() + part->y() + part->height());
        covered = qMax(covered, bottom);
    }
    // and what the page says is laid over the top of the view from outside it (coveredTop: the app
    // toolbar over the tile grid of the home page, Home.qml)
    covered = qMax(covered, flickable->property("coveredTop").toReal());
    // under half of the view, so a page scrolled past it still moves forward
    return qMax(qreal(0), qMin(covered, half - 1));
}

// Android scrolls its own lists to the item TalkBack moves to, Qt 5.15 does not: TalkBack would
// stop on an item below the screen, draw its frame there and miss it with a double tap. Each
// Flickable whose content holds the item (a ScrollView, a ListView in it) is scrolled just enough to
// show it below what covers its top (coveredTop()), not under it; an item drawn over the view (the
// header copy) does not scroll with the content and moves nothing. One that is not interactive is left
// alone, unless the page scrolls it with a MouseArea of its own and says so with scrolledByPage: true
// (the grid of the home page while its tiles are moved).
static bool scrollItemIntoView(QQuickItem *item) {
    bool scrolled = false;
    for (QQuickItem *flickable = item->parentItem(); flickable; flickable = flickable->parentItem()) {
        if (!scrollsForScreenReader(flickable))
            continue;
        QQuickItem *content = qvariant_cast<QQuickItem *>(flickable->property("contentItem"));
        QQuickItem *up = item->parentItem();
        while (up && up != content)
            up = up->parentItem();
        if (!up)
            continue;
        // A row that scrolls sideways (MachineChips.qml) is scrolled so too: it has a sidewaysMargin, the room its arrows take
        const QVariant sidewaysMargin = flickable->property("sidewaysMargin");
        if (sidewaysMargin.isValid()) {
            const QRectF rect = item->mapRectToItem(flickable, QRectF(0, 0, item->width(), item->height()));
            const qreal left = rect.left() - sidewaysMargin.toReal();
            const qreal right = rect.right() + sidewaysMargin.toReal() - flickable->width();
            const qreal contentX = flickable->property("contentX").toReal();
            const qreal end = flickable->property("contentWidth").toReal() - flickable->width();
            const qreal target = qBound(qreal(0), contentX + (left < 0 ? left : right > 0 ? qMin(left, right) : 0), qMax(qreal(0), end));
            if (target != contentX) {
                flickable->setProperty("contentX", target);
                scrolled = true;
            }
            continue;
        }
        const qreal height = flickable->height();
        qreal top, bottom;
        contentYRange(flickable, &top, &bottom);
        // measured again once after a move: the header copy over the new place can be taller
        for (int i = 0; i < 2; ++i) {
            const QRectF rect = item->mapRectToItem(flickable, QRectF(0, 0, item->width(), item->height()));
            const qreal cover = coveredTop(flickable);
            // as Android's ScrollView: an item that already covers the whole view stays where it is,
            // one taller than the view is shown from its top
            qreal delta = 0;
            if (rect.top() < cover - 1 && rect.bottom() <= height)
                delta = rect.top() - cover;
            else if (rect.top() > cover + 1 && rect.bottom() > height + 1)
                delta = qMin(rect.bottom() - height, rect.top() - cover);
            const qreal contentY = flickable->property("contentY").toReal();
            const qreal target = qMax(top, qMin(contentY + delta, bottom));
            if (qAbs(target - contentY) < 1)
                break;
            flickable->setProperty("contentY", target);
            scrolled = true;
        }
    }
    return scrolled;
}

static bool isReachable(QAccessibleInterface *iface);

// CustomQtActivity: TalkBack put its focus on this accessible object (Android UI thread). Below Android 9
// that focus can land under an open modal popup (CustomQtActivity refuses it from 9 on): the page there is
// not moved (isReachable())
extern "C" JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeScrollToAccessibleObject(JNIEnv *env, jclass clazz, jint id) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (!QCoreApplication::instance())
        return;
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [id] {
            QAccessibleInterface *iface = QAccessible::accessibleInterface(QAccessible::Id(id));
            QQuickItem *item = iface && iface->isValid() && isReachable(iface)
                                   ? qobject_cast<QQuickItem *>(iface->object())
                                   : nullptr;
            if (item && item->isVisible() && scrollItemIntoView(item))
                QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                          "accessibilityTreeChanged", "()V");
        },
        Qt::QueuedConnection);
}

// The space key a keyboard presses a Qt Quick Controls button with (Qt thread)
static void pressWithSpace(QQuickItem *button) {
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QCoreApplication::sendEvent(button, &press);
    QCoreApplication::sendEvent(button, &release);
}

// A ListView or a GridView (QQuickItemView) creates its delegates in the order it needs them, not in
// the order of its model, and puts each in its contentItem (qquickitemview.cpp v5.15.0:2371, 2412),
// while Qt gives the children of an item in the order they were created (QAccessibleQuickItem::
// childItems(), qaccessiblequickitem.cpp v5.15.0:156-176; still so in Qt 6.8, v6.8.0:390-413). A list that
// opens in its middle (UiComboBox at its value) creates the items above the first one it shows after
// it, and TalkBack's swipe went from that item up instead of down. So the children that are, or are
// inside, the items of the contentItem of one view - its delegates, and its header, footer and section
// headings too, which it puts there as well (:2503, qquicklistview.cpp v5.15.0:1033) - go by the place
// of that item, top to bottom and then left to right; the children inside one such item, and all the
// others, keep their order.
static QQuickItem *viewDelegate(QQuickItem *item, const QQuickItem *stop) {
    for (QQuickItem *it = item; it && it != stop; it = it->parentItem()) {
        QQuickItem *content = it->parentItem();
        QQuickItem *view = content && content != stop ? content->parentItem() : nullptr;
        if (view && view->inherits("QQuickItemView") &&
            qvariant_cast<QQuickItem *>(view->property("contentItem")) == content)
            return it;
    }
    return nullptr;
}

static void sortViewDelegates(QVector<QAccessibleInterface *> &children, const QQuickItem *stop) {
    struct Entry {
        int slot;
        const QQuickItem *view;
        const QQuickItem *delegate;
    };
    QVector<Entry> entries;
    for (int i = 0; i < children.size(); ++i) {
        QAccessibleInterface *child = children.at(i);
        QQuickItem *item = child && child->isValid() ? qobject_cast<QQuickItem *>(child->object()) : nullptr;
        if (const QQuickItem *delegate = viewDelegate(item, stop))
            entries.append({i, delegate->parentItem()->parentItem(), delegate});
    }
    if (entries.size() < 2)
        return;
    const QVector<QAccessibleInterface *> before = children;
    QVector<bool> done(entries.size(), false);
    for (int e = 0; e < entries.size(); ++e) {
        if (done.at(e))
            continue;
        QVector<int> group; // the entries of one view, in Qt's order
        for (int f = e; f < entries.size(); ++f) {
            if (!done.at(f) && entries.at(f).view == entries.at(e).view) {
                group.append(f);
                done[f] = true;
            }
        }
        QVector<int> order = group;
        std::stable_sort(order.begin(), order.end(), [&entries](int a, int b) {
            const QQuickItem *first = entries.at(a).delegate;
            const QQuickItem *second = entries.at(b).delegate;
            if (first->y() != second->y())
                return first->y() < second->y();
            return first->x() < second->x();
        });
        // the slots of this view's children stay theirs, in the new order
        for (int k = 0; k < group.size(); ++k)
            children[entries.at(group.at(k)).slot] = before.at(entries.at(order.at(k)).slot);
    }
}

// The ListView or GridView that is the content of a popup (the list of a ComboBox, a Menu): such a view
// has no node of its own (it has no accessible role), its items are children of the popup's node
static QQuickItem *popupListView(QQuickItem *popupItem) {
    if (!popupItem || !popupItem->inherits("QQuickPopupItem"))
        return nullptr;
    QQuickItem *view = qvariant_cast<QQuickItem *>(popupItem->property("contentItem"));
    return view && view->inherits("QQuickItemView") ? view : nullptr;
}

// Whether an item lies in an item of the list of a popup (popupListView(), viewDelegate()) that is wholly
// out of the list, above or below what it shows. Qt 5.15 does not clip by the list: such an item still on
// the window is neither invisible nor offscreen (qaccessiblequickitem.cpp v5.15.0:190-193), so one partly
// on the screen, above the list, was visible to TalkBack: with the items in the order of their place
// (sortViewDelegates()) the one above the item a list opened at was the first visible stop of the popup,
// and in the emulator log, about half a second after the focus went to that item (popupsOpened()), the
// focus moved there, not by our code, and the list scrolled to it. A list of Android gives TalkBack the
// items it shows; past the edge TalkBack scrolls the list, which is a scroll view for it (pageFlickable()).
static bool outOfPopupList(QQuickItem *item) {
    QQuickItem *delegate = viewDelegate(item, nullptr);
    if (!delegate)
        return false;
    QQuickItem *view = delegate->parentItem()->parentItem();
    if (popupListView(view->parentItem()) != view)
        return false;
    const QRectF rect = delegate->mapRectToItem(view, QRectF(0, 0, delegate->width(), delegate->height()));
    return rect.bottom() <= 0.5 || rect.top() >= view->height() - 0.5;
}

// The children of an accessible object in the order TalkBack walks them. Qt 5.15.0 gives those of a
// Page, and so of a Dialog (its popup item is a QQuickPage), in the order the header, the footer and
// the content were set as children of the page, not as they are shown: the footer came before the
// content and the header last (QTBUG-75042). TalkBack read the buttons at the bottom of the support
// dialog first, and after the close button of its header it found nothing more: the swipe was lost.
// As Qt does since 5.15.3 and 6.0.2 (qtquickcontrols2 4b1acb290d, QAccessibleQuickPage), the header
// comes first and the footer last, the rest keeps its order. Unlike Qt, a child goes by the part of
// the page it is in, not only when it is that part: a header or a footer that is a plain Item is no
// accessible object, and its buttons and texts are children of the page one by one (Qt 6 leaves those
// where they are). Every walk of the children for TalkBack goes through this function
// (reachableChildren() too), but not the hit test of touchedChildAt(), which keeps Qt's order.
static QVector<QAccessibleInterface *> accessibleChildren(QAccessibleInterface *iface) {
    QVector<QAccessibleInterface *> children;
    const int count = iface->childCount();
    for (int i = 0; i < count; ++i)
        children.append(iface->child(i));
    sortViewDelegates(children, qobject_cast<QQuickItem *>(iface->object()));
    QQuickItem *page = qobject_cast<QQuickItem *>(iface->object());
    if (!page || !page->inherits("QQuickPage"))
        return children;
    const QQuickItem *header = qobject_cast<QQuickItem *>(page->property("header").value<QObject *>());
    const QQuickItem *footer = qobject_cast<QQuickItem *>(page->property("footer").value<QObject *>());
    if (!header && !footer)
        return children;
    QVector<QAccessibleInterface *> top, middle, bottom;
    for (QAccessibleInterface *child : qAsConst(children)) {
        // the child item of the page that this child is, or is inside
        const QQuickItem *part = child && child->isValid() ? qobject_cast<QQuickItem *>(child->object()) : nullptr;
        while (part && part->parentItem() != page)
            part = part->parentItem();
        if (part && part == header)
            top.append(child);
        else if (part && part == footer)
            bottom.append(child);
        else
            middle.append(child);
    }
    return top + middle + bottom;
}

// A modal popup (a side menu, a dialog) takes the presses below it, but Qt still gives a screen reader
// all the window: TalkBack's swipes walk the page under the open menu, and a touch on a menu entry finds
// the page (Qt 5.15.0 QAccessibleQuickWindow::childAt, qaccessiblequickview.cpp:128-140; still so in
// Qt 6.9, QTBUG-138496). As a dialog of Android is a window of its own, while a modal popup is open the
// window's children a screen reader gets are that popup and the popups opened after it (a notice over
// a dialog); without one - all of them, as before. QQuickPopup puts the item of a popup it opens in
// the window's overlay (qquickpopup.cpp:434) and shows it (:441, ObjectShow), and hides it when it
// closed (:484, ObjectHide), so a shown popup item is an open popup, in the order they opened. Shown
// is QQuickItem::isVisible(), not the invisible state: that one is set at opacity 0 too
// (qaccessiblequickitem.cpp:190), and a dialog that fades in is at 0 when ObjectShow has TalkBack
// read the tree again - nothing tells it when the fade ends.
static bool isPopupItem(QAccessibleInterface *iface) {
    QObject *object = iface ? iface->object() : nullptr;
    return object && object->inherits("QQuickPopupItem");
}

static QVector<QAccessibleInterface *> reachableChildren(QAccessibleInterface *iface) {
    QVector<QAccessibleInterface *> children;
    int modal = -1;
    const bool window = iface->role() == QAccessible::Window;
    for (QAccessibleInterface *child : accessibleChildren(iface)) {
        if (!child || !child->isValid())
            continue;
        children.append(child);
        if (!window || !isPopupItem(child))
            continue;
        const QQuickItem *item = qobject_cast<QQuickItem *>(child->object());
        // the item's QObject parent is its popup (qquickpopupitem.cpp:164)
        const QObject *popup = child->object()->parent();
        if (item && item->isVisible() && popup && popup->property("modal").toBool())
            modal = children.size() - 1;
    }
    if (modal < 0)
        return children;
    QVector<QAccessibleInterface *> above;
    for (int i = modal; i < children.size(); ++i) {
        if (isPopupItem(children.at(i)))
            above.append(children.at(i));
    }
    return above;
}

// Whether a screen reader may act on this object: it lies in a child of the window that
// reachableChildren() gives. TalkBack's focus stays where it was when a menu opens over it (the menu
// button), and a double tap or a scroll there would press or move what is under the modal popup.
static bool isReachable(QAccessibleInterface *iface) {
    QAccessibleInterface *top = iface;
    QAccessibleInterface *parent = top ? top->parent() : nullptr;
    while (parent && parent->isValid() && parent->role() != QAccessible::Window &&
           parent->role() != QAccessible::Application) {
        top = parent;
        parent = top->parent();
    }
    if (!top || !parent || !parent->isValid() || parent->role() != QAccessible::Window)
        return true;
    return reachableChildren(parent).contains(top);
}

// A text for TalkBack: a StaticText (Text, Label) or a Heading (a title over a part of the page: "Available
// tiles" of the edit mode of the home page). Qt counts a Heading as no text (isTextRole() of
// qaccessiblequickitem.cpp v6.8.2:415-418, StaticText and EditableText), so it is no stop on Android and a
// touch on it gives the whole window (QTBUG-93290, closed as Invalid with Accessible.focusable: true on
// each heading); Android's own heading is a TextView marked with setHeading() (nodeData(), populateNode()).
// Outside the namespace androidAccessibility: findPopupFocus() reads it too
static bool textRole(QAccessible::Role role) {
    return role == QAccessible::StaticText || role == QAccessible::Heading;
}

// How TalkBack's double tap presses an accessible object (Qt thread). A Qt Quick Controls button
// gets the space key a keyboard presses it with (nextCheckState() with exclusive groups, clicked(),
// its Action): QQuickAbstractButton has no accessible press in Qt 5.15, and Qt's press action
// would run its Accessible.onPressAction, or flip the checked of a switch, even when it is disabled
// or hidden, though a finger's tap on it does nothing; so a button that is disabled or hidden is not
// pressed. Anything else (e.g. a Rectangle or a MouseArea with Accessible.onPressAction) gets its
// press action, or else its toggle action, as Qt does since 5.15.3 and 6.0.1 (qtbase fd20bc2277,
// QTBUG-79611), whatever its state, as in Qt 6 and as Qt 5.15.0 ran it: the Bluetooth icon of the
// home page, on the screen, is hidden by Qt 5.15's state() and hidden or disabled by
// QQuickItem::isVisible()/isEnabled() on every emulator API level, so such a check would leave its
// press to TalkBack's tap. As in Qt 6, a role that has a press of its own (Button, CheckBox,
// RadioButton) lists it without a handler too, and such an object is "pressed" with no handler
// run: any other item given such a role needs Accessible.onPressAction (or onToggleAction).
// Nothing under an open modal popup is pressed (isReachable()): TalkBack then taps the node, and the
// popup takes that tap as a finger's.
enum class ClickKind { None, Key, Press, Toggle };

static ClickKind clickKind(QAccessibleInterface *iface) {
    if (!iface || !iface->isValid() || !iface->actionInterface() || !isReachable(iface))
        return ClickKind::None;
    QQuickItem *item = qobject_cast<QQuickItem *>(iface->object());
    if (item && item->inherits("QQuickAbstractButton"))
        return item->isVisible() && item->isEnabled() ? ClickKind::Key : ClickKind::None;
    const QStringList actions = iface->actionInterface()->actionNames();
    if (actions.contains(QAccessibleActionInterface::pressAction()))
        return ClickKind::Press;
    if (actions.contains(QAccessibleActionInterface::toggleAction()))
        return ClickKind::Toggle;
    return ClickKind::None;
}

static void runClick(QAccessibleInterface *iface, ClickKind kind) {
    if (kind == ClickKind::Key) {
        if (QQuickItem *button = qobject_cast<QQuickItem *>(iface->object()))
            pressWithSpace(button);
    } else if (kind != ClickKind::None) {
        iface->actionInterface()->doAction(kind == ClickKind::Press ? QAccessibleActionInterface::pressAction()
                                                                    : QAccessibleActionInterface::toggleAction());
    }
}

// The object TalkBack pressed last and until when (steady clock, s) a change of its name is passed
// to CustomQtActivity (androidAccessibilityUpdate): the tiles change their names every second, and
// only the pressed one is of use there. Seconds in an int: a 64-bit atomic is not sure on the
// 32-bit ABIs
static QAtomicInt accessiblePressedId(-1);
static QAtomicInt accessiblePressedUntil(0);

static int steadySecs() {
    return int(std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
                   .count());
}

// CustomQtActivity: TalkBack's double tap on this accessible object (Android UI thread). Qt 5.15.0
// runs the press of an object that is not a button and answers false even so, and does nothing for
// a button and answers false; on false TalkBack taps the middle of the node too: such an object was
// pressed twice (a settings section opened its page twice), and the tap misses the indicator of a
// switch with a MouseArea over it (IndicatorOnlySwitch) and may hit something else on a moved page.
// Here the object is pressed as clickKind() says and true is answered; with nothing to press, false
// is answered and TalkBack's tap is the press. CustomQtActivity then sends the clicked event itself
// (when the node is still there), later, so Qt's performAction() (clickAction() below) and the read
// of the description Qt's Java part makes on true are not reached.
// The object is looked up and pressed on the Qt thread, where QML items are created and destroyed
// (as Qt 6 does with runInObjectContext()), right after each other in the same call, so the object
// found is the one pressed; this thread waits only for the lookup, not for what the press runs.
// Qt 5.15 has no guard against a Qt thread that waits for this one, so the wait is limited: when the
// Qt thread is busy that long, nothing is pressed (not later either), false is answered and
// TalkBack's tap is the only press. 3 s: the Qt thread can be busy for well over a second while a
// device connects, and Android waits 5 s for the answer to an accessibility action, counted from
// TalkBack's request (the Android UI thread may still be busy with something else then), after which
// it takes the answer as false and TalkBack would tap too (Qt 6 waits with no limit).
extern "C" JNIEXPORT jboolean JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeAccessibleClick(JNIEnv *env, jclass clazz, jint id) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    if (!QCoreApplication::instance())
        return false;
    struct Click {
        QSemaphore found;
        QAtomicInt state; // 0 waiting, 1 started on the Qt thread, 2 given up by this thread
        ClickKind kind = ClickKind::None;
    };
    const QSharedPointer<Click> pending = QSharedPointer<Click>::create();
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [pending, id] {
            if (!pending->state.testAndSetOrdered(0, 1))
                return;
            QAccessibleInterface *iface = QAccessible::accessibleInterface(QAccessible::Id(id));
            const ClickKind kind = clickKind(iface);
            pending->kind = kind;
            pending->found.release();
            if (kind != ClickKind::None) {
                accessiblePressedId.storeRelease(id);
                accessiblePressedUntil.storeRelease(steadySecs() + 4);
            }
            runClick(iface, kind);
        },
        Qt::QueuedConnection);
    if (!pending->found.tryAcquire(1, 3000)) {
        if (pending->state.testAndSetOrdered(0, 2))
            return false;
        // started just now: the lookup does not wait for this thread
        pending->found.acquire();
    }
    return pending->kind != ClickKind::None;
}

// The item with the input focus for the accessibility services (Qt thread): the active focus item of the
// window or, when that is no accessible object (the TextInput of a SpinBox), its nearest ancestor that is one.
// One item only: Qt calls focused each focus scope around it too (hasActiveFocus(), qaccessiblequickitem.cpp:206,
// 5.15.0), a Pane, a Page and a popup, while Android has one view with the input focus, and in later Android
// (14 and 16) a service takes the focused node it read last for it (AccessibilityCache.add())
static const QQuickItem *inputFocusItem() {
    const QQuickWindow *window = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
    for (QQuickItem *item = window ? window->activeFocusItem() : nullptr; item; item = item->parentItem()) {
        const QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(item);
        if (iface && iface->isValid())
            return item;
    }
    return nullptr;
}

// What an edit a service asks for (accessibletextedit.h) does to this accessible object, or None when it
// cannot (Qt thread): only a text field that can be edited, as populateNode() makes an EditText of it, and
// nothing under an open modal popup (isReachable()). Qt has none of these actions on Android, in 5.15 nor
// in 6 (QtAccessibilityDelegate.performActionForVirtualViewId() of the dev branch answers click, focus,
// scroll, expand and collapse only), so they did nothing.
static accessibleTextEdit::Kind editKind(QAccessibleInterface *iface, jint action, const QString &text, jint start,
                                         jint end) {
    if (!iface || !iface->isValid() || iface->role() != QAccessible::EditableText || !isReachable(iface))
        return accessibleTextEdit::Kind::None;
    const QAccessible::State state = iface->state();
    const QQuickItem *item = qobject_cast<QQuickItem *>(iface->object());
    // as nodeData() lists the actions (editableText), and readOnly of the item too
    if (!item || !state.editable || state.readOnly || item->property("readOnly").toBool() || !item->isEnabled())
        return accessibleTextEdit::Kind::None;
    return accessibleTextEdit::kindOf(item, item == inputFocusItem(), action, text, start, end);
}

// CustomQtActivity: an edit action on this accessible object (Android UI thread). As for
// nativeAccessibleClick() above, the object is looked up and edited on the Qt thread right after each
// other in the same call, this thread waits for the lookup only (the text set may start a search of
// the settings), at most 3 s, and with the Qt thread busy that long nothing is edited and false is
// answered.
extern "C" JNIEXPORT jboolean JNICALL Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeAccessibleEdit(
    JNIEnv *env, jclass clazz, jint id, jint action, jstring jtext, jint start, jint end) {
    Q_UNUSED(clazz)
    if (!QCoreApplication::instance())
        return false;
    QString text;
    if (jtext) {
        const jchar *chars = env->GetStringChars(jtext, nullptr);
        if (chars) {
            text = QString(reinterpret_cast<const QChar *>(chars), env->GetStringLength(jtext));
            env->ReleaseStringChars(jtext, chars);
        }
    }
    struct Edit {
        QSemaphore found;
        QAtomicInt state; // 0 waiting, 1 started on the Qt thread, 2 given up by this thread
        accessibleTextEdit::Kind kind = accessibleTextEdit::Kind::None;
    };
    const QSharedPointer<Edit> pending = QSharedPointer<Edit>::create();
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [pending, id, action, text, start, end] {
            if (!pending->state.testAndSetOrdered(0, 1))
                return;
            QAccessibleInterface *iface = QAccessible::accessibleInterface(QAccessible::Id(id));
            const accessibleTextEdit::Kind kind = editKind(iface, action, text, start, end);
            pending->kind = kind;
            pending->found.release();
            if (kind == accessibleTextEdit::Kind::None)
                return;
            accessibleTextEdit::run(qobject_cast<QQuickItem *>(iface->object()), kind, text, start, end);
            // the services read the field anew: Qt 5.15.0 tells them of no change
            QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityTreeChanged", "()V");
        },
        Qt::QueuedConnection);
    if (!pending->found.tryAcquire(1, 3000)) {
        if (pending->state.testAndSetOrdered(0, 2))
            return false;
        // started just now: the lookup does not wait for this thread
        pending->found.acquire();
    }
    return pending->kind != accessibleTextEdit::Kind::None;
}

#if QT_VERSION < QT_VERSION_CHECK(5, 15, 9)
// Qt 5.15 runs the functions its accessibility layer gives Java (QtNativeAccessibility) on the
// Android UI thread, while the QML items and accessible interfaces they read are made and
// destroyed on the Qt thread. A screen reader that reads a page Qt is building or removing (the
// settings of the tiles: some 90 items) crashes QZ (QTBUG-95764; here in QAccessibleCache), and
// turning accessibility on while QZ is open makes Qt Quick objects on the wrong thread
// (QTBUG-144911). Qt runs them on the Qt thread since 6.2.4 and 5.15.9 (qtbase e0c61193ea), and
// setActive() too since 6.8.10 (4708e204c2). Here they are registered over Qt's own: the code of
// Qt 5.15.0's androidjniaccessibility.cpp, with what touches Qt objects moved to the Qt thread.
// Unlike Qt 6 the wait is limited, as for nativeAccessibleClick() above: Qt 5.15.0's accessibility
// layer takes no guard against a Qt thread that waits for the Android UI thread (QTBUG-105958; Qt 6
// also skips the wait while the event loop is stopped, QTBUG-102594, which QZ's manifest turns off
// with android.app.background_running). After 2 s a read gives up with the answer for an object
// that is gone, the next reads answer that at once until the Qt thread runs again, and then
// TalkBack is told to read the tree anew. A press or scroll waits for the lookup only, not for
// what it runs (the event Qt's Java part sends after it reads the object, after what it runs).
namespace androidAccessibility {

static QAtomicInt qtThreadStuck; // 1 after a read gave up, until the Qt thread runs again

// The result of func run on the Qt thread, or fallback when that thread did not start it within
// 2 s (neither func nor after is run then). after(result) runs on the Qt thread once the result is
// given, in the same call, so nothing else runs there in between (a press right after its lookup);
// the calling thread does not wait for it. On the Qt thread both are run directly.
template <typename T, typename Func, typename After>
static T runOnQtThread(const T &fallback, Func func, After after) {
    QCoreApplication *app = QCoreApplication::instance();
    if (!app)
        return fallback;
    if (QThread::currentThread() == app->thread()) {
        const T result = func();
        after(result);
        return result;
    }
    if (qtThreadStuck.loadAcquire())
        return fallback;
    struct Call {
        QSemaphore done;
        QAtomicInt state; // 0 waiting, 1 started on the Qt thread, 2 given up by this thread
        T result;
    };
    const QSharedPointer<Call> call = QSharedPointer<Call>::create();
    call->result = fallback;
    QMetaObject::invokeMethod(
        app,
        [call, func, after] {
            if (!call->state.testAndSetOrdered(0, 1))
                return;
            const T result = func();
            call->result = result;
            call->done.release();
            after(result);
        },
        Qt::QueuedConnection);
    if (!call->done.tryAcquire(1, 2000)) {
        if (call->state.testAndSetOrdered(0, 2)) {
            qtThreadStuck.storeRelease(1);
            qWarning() << "accessibility: the Qt thread did not answer in 2 s, answering empty until it runs";
            // queued after the flag is set, so it is cleared once the Qt thread runs again; the
            // empty answers given meanwhile are what TalkBack cached, so it reads the tree anew
            QMetaObject::invokeMethod(
                app,
                [] {
                    if (qtThreadStuck.fetchAndStoreOrdered(0) == 1 && QAccessible::isActive())
                        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                                  "accessibilityTreeChanged", "()V");
                },
                Qt::QueuedConnection);
            return fallback;
        }
        // started just now: a read of the accessibility tree does not wait for this thread
        call->done.acquire();
    }
    return call->result;
}

template <typename T, typename Func> static T runOnQtThread(const T &fallback, Func func) {
    return runOnQtThread(fallback, func, [](const T &) {});
}

// The rest runs on the Qt thread, unless said otherwise

static QAccessibleInterface *interfaceFromId(jint objectId) {
    if (objectId == -1) {
        QWindow *window = QGuiApplication::focusWindow();
        return window ? window->accessibleRoot() : nullptr;
    }
    return QAccessible::accessibleInterface(QAccessible::Id(objectId));
}

// QAccessibleBridgeUtils of Qt 5.15.0: a value control can be stepped up and down
static QStringList effectiveActionNames(QAccessibleInterface *iface) {
    QStringList actions;
    if (QAccessibleActionInterface *actionIface = iface->actionInterface())
        actions = actionIface->actionNames();
    if (iface->valueInterface()) {
        if (!actions.contains(QAccessibleActionInterface::increaseAction()))
            actions << QAccessibleActionInterface::increaseAction();
        if (!actions.contains(QAccessibleActionInterface::decreaseAction()))
            actions << QAccessibleActionInterface::decreaseAction();
    }
    return actions;
}

static void performEffectiveAction(QAccessibleInterface *iface, const QString &actionName) {
    if (QAccessibleActionInterface *actionIface = iface->actionInterface()) {
        if (actionIface->actionNames().contains(actionName)) {
            actionIface->doAction(actionName);
            return;
        }
    }
    QAccessibleValueInterface *valueIface = iface->valueInterface();
    if (!valueIface)
        return;
    bool ok;
    const QVariant current = valueIface->currentValue();
    double step = valueIface->minimumStepSize().toDouble(&ok);
    if (!ok || qFuzzyIsNull(step)) {
        const double min = valueIface->minimumValue().toDouble(&ok);
        if (!ok)
            return;
        const double max = valueIface->maximumValue().toDouble(&ok);
        if (!ok)
            return;
        step = (max - min) / 10;
        if (current.userType() != QMetaType::Float && current.userType() != QMetaType::Double)
            step = qCeil(step);
    }
    const double value = current.toDouble(&ok);
    if (!ok)
        return;
    if (actionName == QAccessibleActionInterface::decreaseAction())
        step = -step;
    valueIface->setCurrentValue(value + step);
}

// The name of a text without its markup: a Label takes its text as it is for its accessible name
// (qquicklabel.cpp), tags and all, and TalkBack read them aloud (QTBUG-67880, open). As Qt Widgets
// does for a QLabel (QAccessibleDisplay::text): a rich or styled text, or an AutoText that
// Qt::mightBeRichText(), goes through QTextDocument. A name of its own (other than the text) is kept.
static QString plainName(QAccessibleInterface *iface, const QString &name) {
    QObject *object = iface->object();
    if (!object || name.isEmpty() || object->property("text").toString() != name)
        return name;
    const QVariant format = object->property("textFormat");
    if (!format.isValid())
        return name;
    // QQuickText::TextFormat: PlainText 0, RichText 1, AutoText 2, MarkdownText 3, StyledText 4
    const int value = format.toInt();
    if (value != 1 && value != 4 && !(value == 2 && Qt::mightBeRichText(name)))
        return name;
    QTextDocument document;
    document.setHtml(name);
    return document.toPlainText();
}

static QString accessibleDescription(QAccessibleInterface *iface) {
    QString description;
    if (iface && iface->isValid()) {
        description = plainName(iface, iface->text(QAccessible::Name));
        if (description.isEmpty())
            description = iface->text(QAccessible::Description);
        if (description.isEmpty()) {
            description = iface->text(QAccessible::Value);
            if (description.isEmpty()) {
                if (QAccessibleValueInterface *valueIface = iface->valueInterface())
                    description = valueIface->currentValue().toString();
            }
        }
    }
    return description;
}

// What populateNode() sets on an AccessibilityNodeInfo
struct NodeData {
    bool valid = false;
    QString description;
    bool hasSelection = false;
    int selectionStart = 0;
    int selectionEnd = 0;
    bool enabled = false;
    bool checkable = false;
    bool checked = false;
    bool focusable = false;
    bool focused = false;
    bool visible = false;
    bool clickable = false;
    bool increase = false;
    bool decrease = false;
    bool editableText = false;
    bool heading = false;
    // a page (pageFlickable()) that can be scrolled forward (down) or backward (up)
    bool pageForward = false;
    bool pageBackward = false;
    // a text field that can be edited (editKind()): pasted into; the one with the keyboard focus (editing)
    // gives its text, but for a password, and is also set and selected (replaceable)
    bool editActions = false;
    bool editing = false;
    bool replaceable = false;
    bool password = false;
    QString text;
};

// The Flickable an accessible object scrolls as a page for TalkBack, as Android's ScrollView does: a
// ScrollView (its Flickable, contentItem), or a Flickable (but not the one of a ScrollView, which has a
// node of its own) that scrollItemIntoView() scrolls too (scrollsForScreenReader()), vertically; for a
// popup, the list that is its content (popupListView(): the list has no node of its own). Qt 5.15
// makes a node scrollable only with increase or decrease actions, which of the scrolling items only a
// ScrollBar has (androidjniaccessibility.cpp:268,275-281, qaccessiblequickitem.cpp:239-243, 5.15.0), so a
// swipe past the last item on the screen went to the scroll bar and back to the top, and the items below
// the screen were reached only by touch (QTBUG-103499, open). Qt 6.13 names a scrollable Pane or Client
// a ScrollView, as here (qtbase 6c9dc8245a, QTBUG-152892), but still makes a node scrollable only so or
// for a List role (isScrollableNode() of androidjniaccessibility.cpp, dev), which a ScrollView is not.
static QQuickItem *pageFlickable(QAccessibleInterface *iface) {
    QQuickItem *item = qobject_cast<QQuickItem *>(iface->object());
    if (!item)
        return nullptr;
    // a popup whose content is a list (popupListView()): the list scrolls for the popup's node
    if (QQuickItem *list = popupListView(item))
        return scrollsForScreenReader(list) && list->property("flickableDirection").toInt() != 1 ? list : nullptr;
    if (item->inherits("QQuickScrollView")) {
        item = qvariant_cast<QQuickItem *>(item->property("contentItem"));
    } else if (QAccessibleInterface *parent = iface->parent()) {
        // the Flickable of a ScrollView that has a node of its own: that node is the page
        QQuickItem *parentItem = qobject_cast<QQuickItem *>(parent->object());
        if (parentItem && parentItem == item->parentItem() && parentItem->inherits("QQuickScrollView"))
            return nullptr;
    }
    // QQuickFlickable::HorizontalFlick
    if (!item || !scrollsForScreenReader(item) || item->property("flickableDirection").toInt() == 1)
        return nullptr;
    return item;
}

// Whether an accessible object is a page (pageFlickable()) with something to scroll, wherever it is now
static bool scrollingPage(QAccessibleInterface *iface) {
    QQuickItem *flickable = iface && iface->isValid() ? pageFlickable(iface) : nullptr;
    if (!flickable)
        return false;
    qreal top, bottom;
    contentYRange(flickable, &top, &bottom);
    return bottom > top + 0.5;
}

// The vertical scroll bar of a page that scrolls (scrollingPage()), and its horizontal one when that has
// nothing to scroll (size 1: ScrollView makes both, the horizontal one is in the tree even when not shown,
// and it took the swipe past the last item in the same way). It is no node for TalkBack, as Android's
// ScrollView exposes none: TalkBack scrolls a page only when the next item it would focus is not in it
// (isAutoScrollEdgeListItem() of TalkBack's TraversalStrategyUtils), and the scroll bar, on the screen and
// after the items, took the swipe past the last item on the screen; a swipe from it scrolled the page to
// its end, past the items that came into view, as they come before the bar in TalkBack's order. So the
// page does not list it (childIdListForAccessibleObject()) and a touch finds what is under it (hitTest()):
// focused, it would be no item of TalkBack's traversal, and the next swipe would find nothing.
static bool pageScrollBar(QAccessibleInterface *iface) {
    if (!iface || !iface->isValid() || iface->role() != QAccessible::ScrollBar)
        return false;
    QObject *bar = iface->object();
    if (!bar)
        return false;
    // Qt::Vertical; a horizontal bar with something to scroll stays: it is the only way to scroll sideways
    if (bar->property("orientation").toInt() != 2 && bar->property("size").toReal() < 1.0)
        return false;
    return scrollingPage(iface->parent());
}

// Whether an ancestor of this accessible object is a stop of TalkBack's own: focusable, or pressed by a
// double tap (clickKind()); the text in it is then read with that ancestor, as Android does with the
// text of a clickable view's children
static bool insideActionable(QAccessibleInterface *iface) {
    for (QAccessibleInterface *parent = iface->parent(); parent && parent->isValid(); parent = parent->parent()) {
        const QAccessible::Role role = parent->role();
        if (role == QAccessible::Window || role == QAccessible::Application)
            return false;
        if (parent->state().focusable || clickKind(parent) != ClickKind::None)
            return true;
    }
    return false;
}

// Whether an item is not shown at a point of the screen: an item above it clips its content and does not hold
// the point, or it lies in an item of a list that is wholly out of the list. A ListView keeps such items for a
// while (cacheBuffer) and does not paint them, also without clip (setCulled(), qquicklistview.cpp
// v5.15.0:826-832), but they stay visible for QQuickItem and for its accessible object
static bool hiddenAt(QQuickItem *item, const QPoint &pos) {
    if (QQuickItem *delegate = viewDelegate(item, nullptr)) {
        const QQuickItem *view = delegate->parentItem()->parentItem();
        const QRectF rect = delegate->mapRectToItem(view, QRectF(0, 0, delegate->width(), delegate->height()));
        if (rect.bottom() <= 0.5 || rect.top() >= view->height() - 0.5 || rect.right() <= 0.5 ||
            rect.left() >= view->width() - 0.5)
            return true;
    }
    for (const QQuickItem *parent = item->parentItem(); parent; parent = parent->parentItem())
        if (parent->clip() && !QRectF(0, 0, parent->width(), parent->height()).contains(parent->mapFromGlobal(pos)))
            return true;
    return false;
}

static QAccessibleInterface *touchedChildAt(QAccessibleInterface *iface, const QPoint &pos, bool shownOnly);

// The object shown under a point among those below item, the last painted first, as
// QAccessibleQuickItem::childAt() of 5.15.0 (its paint order: by z, then as declared), without what is
// hidden there (hiddenAt()). nodes: the items that are accessible children of the object
static QAccessibleInterface *shownChildAt(const QQuickItem *item, const QSet<QObject *> &nodes, const QPoint &pos) {
    QList<QQuickItem *> kids = item->childItems();
    std::stable_sort(kids.begin(), kids.end(), [](QQuickItem *a, QQuickItem *b) { return a->z() < b->z(); });
    for (int i = kids.size() - 1; i >= 0; --i) {
        QQuickItem *kid = kids.at(i);
        if (!nodes.contains(kid)) {
            if (QAccessibleInterface *found = shownChildAt(kid, nodes, pos))
                return found;
            continue;
        }
        QAccessibleInterface *child = QAccessible::queryAccessibleInterface(kid);
        if (!child || !child->isValid() || hiddenAt(kid, pos) || pageScrollBar(child))
            continue;
        if (QAccessibleInterface *found = touchedChildAt(child, pos, true))
            return found;
        if (!child->state().invisible && child->rect().contains(pos))
            return child;
    }
    return nullptr;
}

// What childAt() finds under a point (the deepest visible object, QAccessibleQuickItem::childAt() of
// 5.15.0), but not the scroll bar of a page (pageScrollBar()): then the visible child of the page under it,
// from the last child, or else the page itself. Nor an item out of the list of a popup (outOfPopupList()):
// childAt() does not clip by the list, which has no node, so a touch just above the popup found the item
// scrolled out there. The same goes for a list or a Flickable of a page without a node: the row of a list of
// files scrolled out above it took the touches of the filter and of the parent folder button. So with
// shownOnly an object that is hidden at the point (hiddenAt()) gives way to the one shown there
static QAccessibleInterface *touchedChildAt(QAccessibleInterface *iface, const QPoint &pos, bool shownOnly) {
    QAccessibleInterface *child = iface->childAt(pos.x(), pos.y());
    QQuickItem *childItem = child ? qobject_cast<QQuickItem *>(child->object()) : nullptr;
    if (childItem && outOfPopupList(childItem))
        return nullptr;
    if (shownOnly && childItem && hiddenAt(childItem, pos)) {
        const QQuickItem *item = qobject_cast<QQuickItem *>(iface->object());
        if (!item)
            return nullptr;
        QSet<QObject *> nodes;
        for (int i = 0; i < iface->childCount(); ++i)
            if (QAccessibleInterface *node = iface->child(i))
                nodes.insert(node->object());
        return shownChildAt(item, nodes, pos);
    }
    if (!pageScrollBar(child))
        return child;
    QAccessibleInterface *page = child->parent();
    for (int i = page->childCount() - 1; i >= 0; --i) {
        QAccessibleInterface *other = page->child(i);
        if (!other || !other->isValid() || other->state().invisible || pageScrollBar(other) ||
            !other->rect().contains(pos))
            continue;
        QQuickItem *otherItem = qobject_cast<QQuickItem *>(other->object());
        if (!shownOnly || !otherItem || !hiddenAt(otherItem, pos))
            return other;
    }
    return page;
}

// Whether a point is in the top band of a page that something declared before the page covers: the
// band its "coveredTop" property names (the home tile grid under the toolbar, Home.qml), for the page
// itself and anything in it. Only the property, not coveredTop(): a sticky header copy is a child of
// its Flickable and is touched there
static bool underCoveredTop(QAccessibleInterface *iface, const QPoint &pos) {
    for (QAccessibleInterface *a = iface; a && a->isValid(); a = a->parent()) {
        const QAccessible::Role role = a->role();
        if (role == QAccessible::Window || role == QAccessible::Application)
            return false;
        QQuickItem *item = qobject_cast<QQuickItem *>(a->object());
        if (!item)
            continue;
        const QVariant cover = item->property("coveredTop");
        if (cover.isValid())
            return pos.y() < a->rect().top() + cover.toReal();
    }
    return false;
}

// The deepest accessible object under a point of the screen (logical pixels), as a touch finds it.
// QAccessibleQuickWindow::childAt (qaccessiblequickview.cpp:128-140 of v5.15.0) over the children a
// screen reader may reach (reachableChildren): with a modal popup open, a touch beside it finds
// nothing rather than the page under it; past the scroll bar of a page (touchedChildAt()). A find in
// the band of a page under the toolbar (underCoveredTop()) does not count, and the touch goes on to
// the children declared before, the toolbar: the home grid reaches up under it, and its own rect
// (QAccessibleQuickItem::childAt returns the child whose rect holds the point) or a tile scrolled up
// there took the touches of the toolbar buttons. shownOnly: touchedChildAt()
static QAccessibleInterface *accessibleAt(const QPoint &pos, bool shownOnly = true) {
    QAccessibleInterface *root = interfaceFromId(-1);
    if (!root || !root->isValid())
        return nullptr;
    const QVector<QAccessibleInterface *> children = reachableChildren(root);
    for (int i = children.size() - 1; i >= 0; --i) {
        QAccessibleInterface *candidate = children.at(i);
        if (candidate->state().invisible)
            continue;
        QAccessibleInterface *child = touchedChildAt(candidate, pos, shownOnly);
        if (!child && candidate->rect().contains(pos))
            child = candidate;
        QAccessibleInterface *lastChild = nullptr;
        while (child && child != lastChild) {
            lastChild = child;
            child = touchedChildAt(child, pos, shownOnly);
        }
        if (lastChild && !underCoveredTop(lastChild, pos))
            return lastChild;
    }
    return nullptr;
}

// Whether a touch on the middle of this text finds another object, focusable or pressable (or inside
// one), laid over it and saying the same words (a MouseArea named as the Label it covers: the profile
// chip of the side menu). That object is the stop; the text is none, so a swipe stops where a touch
// does. Another text that a control merely covers (a page under the heart rate sensor bar) stays one.
static bool coveredByActionable(QAccessibleInterface *iface, const QString &text) {
    const QRect rect = iface->rect();
    if (rect.isEmpty())
        return false;
    // a text scrolled out of the view is hidden there together with the object over it
    QQuickItem *item = qobject_cast<QQuickItem *>(iface->object());
    QAccessibleInterface *hit = accessibleAt(rect.center(), !item || !hiddenAt(item, rect.center()));
    if (!hit || hit == iface || !hit->isValid())
        return false;
    for (QAccessibleInterface *node = hit; node && node->isValid(); node = node->parent()) {
        const QAccessible::Role role = node->role();
        if (role == QAccessible::Window || role == QAccessible::Application)
            return false;
        if (node->state().focusable || clickKind(node) != ClickKind::None)
            return accessibleDescription(node).contains(text);
    }
    return false;
}

static NodeData nodeData(jint objectId) {
    NodeData data;
    QAccessibleInterface *iface = interfaceFromId(objectId);
    if (!iface || !iface->isValid())
        return data;
    data.valid = true;
    const QAccessible::State state = iface->state();
    const QStringList actions = effectiveActionNames(iface);
    // Under an open modal popup nothing is pressed or moved (clickKind(), scroll()): no action is shown either
    const bool reachable = isReachable(iface);
    data.clickable = reachable && (actions.contains(QAccessibleActionInterface::pressAction()) ||
                                   actions.contains(QAccessibleActionInterface::toggleAction()));
    data.increase = reachable && actions.contains(QAccessibleActionInterface::increaseAction());
    data.decrease = reachable && actions.contains(QAccessibleActionInterface::decreaseAction());
    data.description = accessibleDescription(iface);
    if (QAccessibleTextInterface *textIface = iface->textInterface()) {
        if (textIface->selectionCount() > 0) {
            data.hasSelection = true;
            textIface->selection(0, &data.selectionStart, &data.selectionEnd);
        }
    }
    data.enabled = !state.disabled;
    data.checkable = state.checkable;
    data.checked = state.checked;
    // A text (Text, Label: StaticText) is focusable, as in Qt since 5.15.9 and 6.2.5 (qtdeclarative
    // 9c5f772b5e, QTBUG-77371): else TalkBack neither stops on a text of its own (the text of the heart
    // rate sensor bar) nor lets a touch focus it. Unlike Qt, not a text inside a focusable or pressable
    // item (an entry of the side menu, a tile): TalkBack reads it with that item, and focusable it would
    // be a second stop with the same words. As in Qt, Accessible.focusable: false does not take a text out
    // (QAccessibleQuickItem::state() of Qt 6 sets focusable for a text role over it); a text that is to
    // be passed over takes Accessible.ignored: true. An empty text (a value before the first data) is no stop,
    // nor a text a touch would not find, under a pressable object of its own (coveredByActionable()).
    // A heading is such a text too (textRole()).
    data.focusable = state.focusable || (textRole(iface->role()) && !data.description.isEmpty() &&
                                         !insideActionable(iface) && !coveredByActionable(iface, data.description));
    data.heading = iface->role() == QAccessible::Heading;
    data.focused = iface->object() && iface->object() == inputFocusItem();
    // Nothing under an open modal popup is visible to TalkBack either, as in Qt 6.12.1 (qtbase
    // c33aab9c6b, QTBUG-140200): TalkBack keeps nodes of the page it read before the popup opened, and
    // CustomQtActivity gives no focus to such a node. Android 9+ only: CustomQtActivity drops the
    // nodes cached as not visible with a pane change when the popup hides, and there is none before
    static const bool paneChanges = QtAndroid::androidSdkVersion() >= 28;
    QQuickItem *item = qobject_cast<QQuickItem *>(iface->object());
    data.visible = !state.invisible && (reachable || !paneChanges) && !(item && outOfPopupList(item));
    data.editableText = iface->role() == QAccessible::EditableText && state.editable && !state.readOnly &&
                        (!item || item->isEnabled());
    data.editActions = data.editableText && reachable && item;
    // What the field being edited holds: a service that types into it (Voice Access) puts the word into the
    // text it reads and sets the whole (accessibletextedit.h). Only the field with the keyboard focus:
    // TalkBack says the text of an EditText that has one and then neither its content description nor its
    // hint (EditTextDescription.nameDescription() and getHintDescription() of TalkBack), so a swipe over
    // the settings would say "72" and no more "Player Weight: 72". Not of a password field: Qt 5.15's value
    // of a field is its text property (qaccessiblequickitem.cpp:372-379, 5.15.0), the password itself,
    // which echoMode only hides on the screen
    data.password = data.editableText && item && accessibleTextEdit::isPassword(item);
    if (data.editActions) {
        data.editing = data.focused;
        data.replaceable = accessibleTextEdit::isReplaceable(item, data.editing);
    }
    // nor how long a password is, or what part of it is selected
    if (data.password)
        data.hasSelection = false;
    if (data.editing && !data.password) {
        const accessibleTextEdit::Content content =
            accessibleTextEdit::content(item, iface->text(QAccessible::Value));
        data.text = content.text;
        // the cursor, as an EditText gives it, where nothing is selected: an empty selection there
        if (!data.hasSelection) {
            data.hasSelection = true;
            data.selectionStart = data.selectionEnd = content.cursor;
        }
    }
    // only a page TalkBack sees (data.visible) and may move (reachable): scroll() refuses one it does not
    if (QQuickItem *flickable = data.visible && reachable ? pageFlickable(iface) : nullptr) {
        qreal top, bottom;
        contentYRange(flickable, &top, &bottom);
        const qreal contentY = flickable->property("contentY").toReal();
        data.pageForward = contentY < bottom - 0.5;
        data.pageBackward = contentY > top + 0.5;
    }
    return data;
}

// Scrolls a page (pageFlickable()) one screen forward or backward, to its end at most, as Android's
// ScrollView does for TalkBack (performAccessibilityActionInternal: the height of the view). TalkBack goes
// on to the next item after the TYPE_VIEW_SCROLLED event of the node it scrolled (AutoScrollInterpreter of
// TalkBack), which Qt's Java part sends when scroll() answers true (QtAccessibilityDelegate.java:409-418,
// 5.15.0), and Android drops the nodes it cached under that node on that event (AccessibilityCache); the
// event reads the node's description on the Qt thread, after this scroll. What covers the top of the
// page (coveredTop()) is left out of the screen: forward, the row that was just below the screen comes
// up just below it, not under it; backward, the row just under it goes down to the bottom of the screen.
static void scrollPage(jint objectId, bool forward) {
    QAccessibleInterface *iface = interfaceFromId(objectId);
    QQuickItem *flickable = iface && iface->isValid() ? pageFlickable(iface) : nullptr;
    if (!flickable)
        return;
    qreal top, bottom;
    contentYRange(flickable, &top, &bottom);
    const qreal contentY = flickable->property("contentY").toReal();
    const qreal height = flickable->height();
    if (!forward) {
        const qreal target = qMax(top, contentY - (height - coveredTop(flickable)));
        if (target != contentY)
            flickable->setProperty("contentY", target);
        return;
    }
    const qreal target = qMin(contentY + height, bottom);
    if (target != contentY)
        flickable->setProperty("contentY", target);
    // the copy of the section header is known only where the page comes to (UiStickyHeader.qml follows
    // contentY at once, and its height with it): the row right below the old screen must not stay under
    // it. Measured again once after the step back, as the copy there can be taller (as qzTurnPage() of
    // ios_app_delegate.mm). The cover is under half of the view, so the page still moves forward.
    for (int i = 0; i < 2; ++i) {
        const qreal at = flickable->property("contentY").toReal();
        const qreal back = qMin(at, contentY + height - coveredTop(flickable));
        if (back >= at || back <= contentY + 1)
            break;
        flickable->setProperty("contentY", back);
    }
}

// The functions Java calls, on the Android UI thread

static jclass rectClass = nullptr;
static jmethodID rectConstructor = nullptr;
static jmethodID addActionMethod = nullptr;
static jmethodID setCheckableMethod = nullptr;
static jmethodID setCheckedMethod = nullptr;
static jmethodID setClickableMethod = nullptr;
static jmethodID setContentDescriptionMethod = nullptr;
static jmethodID setEnabledMethod = nullptr;
static jmethodID setFocusableMethod = nullptr;
static jmethodID setFocusedMethod = nullptr;
static jmethodID setScrollableMethod = nullptr;
static jmethodID setTextSelectionMethod = nullptr;
static jmethodID setVisibleToUserMethod = nullptr;
static jmethodID setClassNameMethod = nullptr;
static jmethodID setEditableMethod = nullptr;
static jmethodID setHeadingMethod = nullptr;
static jmethodID setTextMethod = nullptr;
static jmethodID setInputTypeMethod = nullptr;
static jmethodID setPasswordMethod = nullptr;

// Not waited for (Qt 6.8.10); on the Qt thread (restoreLostAccessibility()) it applies at once
static void setActive(JNIEnv *, jclass, jboolean active) {
    QCoreApplication *app = QCoreApplication::instance();
    if (!app)
        return;
    const bool on = active;
    const auto apply = [on] {
        QPlatformIntegration *integration = QGuiApplicationPrivate::platformIntegration();
        QPlatformAccessibility *accessibility = integration ? integration->accessibility() : nullptr;
        if (accessibility)
            accessibility->setActive(on);
    };
    if (QThread::currentThread() == app->thread())
        apply();
    else
        QMetaObject::invokeMethod(app, apply, Qt::QueuedConnection);
}

static jintArray childIdListForAccessibleObject(JNIEnv *env, jclass, jint objectId) {
    const QVector<jint> ids = runOnQtThread(QVector<jint>(), [objectId] {
        QVector<jint> ids;
        QAccessibleInterface *iface = interfaceFromId(objectId);
        if (iface && iface->isValid()) {
            const QVector<QAccessibleInterface *> children = reachableChildren(iface);
            for (QAccessibleInterface *child : children) {
                if (!pageScrollBar(child))
                    ids.append(jint(QAccessible::uniqueId(child)));
            }
        }
        return ids;
    });
    jintArray array = env->NewIntArray(jsize(ids.size()));
    env->SetIntArrayRegion(array, 0, jsize(ids.size()), ids.constData());
    return array;
}

static jint parentId(JNIEnv *, jclass, jint objectId) {
    return runOnQtThread(jint(-1), [objectId] {
        QAccessibleInterface *iface = interfaceFromId(objectId);
        if (iface && iface->isValid()) {
            QAccessibleInterface *parent = iface->parent();
            if (parent && parent->isValid()) {
                if (parent->role() == QAccessible::Application)
                    return jint(-1);
                return jint(QAccessible::uniqueId(parent));
            }
        }
        return jint(-1);
    });
}

static jstring descriptionForAccessibleObject(JNIEnv *env, jclass, jint objectId) {
    const QString description =
        runOnQtThread(QString(), [objectId] { return accessibleDescription(interfaceFromId(objectId)); });
    return env->NewString(reinterpret_cast<const jchar *>(description.constData()), jsize(description.size()));
}

static jobject screenRect(JNIEnv *env, jclass, jint objectId) {
    const QRect rect = runOnQtThread(QRect(), [objectId] {
        QAccessibleInterface *iface = interfaceFromId(objectId);
        if (iface && iface->isValid())
            return QHighDpi::toNativePixels(iface->rect(), iface->window());
        return QRect();
    });
    return env->NewObject(rectClass, rectConstructor, rect.left(), rect.top(), rect.right(), rect.bottom());
}

static jint hitTest(JNIEnv *, jclass, jfloat x, jfloat y) {
    return runOnQtThread(jint(-1), [x, y] {
        QAccessibleInterface *root = interfaceFromId(-1);
        if (root && root->isValid()) {
            const QPoint pos = QHighDpi::fromNativePixels(QPoint(int(x), int(y)), root->window());
            // accessibleAt(): with a modal popup open, only it and the popups opened after it, and past
            // the scroll bar of a page
            if (QAccessibleInterface *hit = accessibleAt(pos))
                return jint(QAccessible::uniqueId(hit));
        }
        return jint(-1);
    });
}

// TalkBack's double tap, when CustomQtActivity does not answer it itself (Qt has set its
// accessibility delegate, first or again, and CustomQtActivity has not wrapped it yet): pressed as
// nativeAccessibleClick() does, right after the lookup in the same call, and true is answered
// (Qt 5.15.0 answered false after the press too, and TalkBack tapped as well); with nothing to press, or the Qt thread busy for 2 s, false is
// answered and nothing is pressed. On true Qt's Java part sends a clicked event with the
// description of the object, and that read waits for the press, as in Qt 6.
static jboolean clickAction(JNIEnv *, jclass, jint objectId) {
    const ClickKind kind = runOnQtThread(
        ClickKind::None, [objectId] { return clickKind(interfaceFromId(objectId)); },
        [objectId](ClickKind found) {
            QAccessibleInterface *iface = interfaceFromId(objectId);
            if (found != ClickKind::None && iface && iface->isValid() && iface->actionInterface())
                runClick(iface, found);
        });
    return kind != ClickKind::None;
}

// A value control is stepped, and a page (pageFlickable()) that can move that way is scrolled, on the Qt
// thread right after the lookup, in the same call: the object found is the one moved, and no modal popup
// can open between the check (isReachable()) and the step
enum class ScrollKind { None, Action, Page };

static jboolean scroll(jint objectId, const QString &actionName) {
    const bool forward = actionName == QAccessibleActionInterface::increaseAction();
    const ScrollKind kind = runOnQtThread(
        ScrollKind::None,
        [objectId, actionName, forward] {
            QAccessibleInterface *iface = interfaceFromId(objectId);
            // nothing under an open modal popup is moved (isReachable())
            if (!iface || !iface->isValid() || !isReachable(iface))
                return ScrollKind::None;
            if (effectiveActionNames(iface).contains(actionName))
                return ScrollKind::Action;
            const NodeData data = nodeData(objectId);
            return (forward ? data.pageForward : data.pageBackward) ? ScrollKind::Page : ScrollKind::None;
        },
        [objectId, actionName, forward](ScrollKind found) {
            if (found == ScrollKind::Action) {
                QAccessibleInterface *iface = interfaceFromId(objectId);
                if (iface && iface->isValid())
                    performEffectiveAction(iface, actionName);
            } else if (found == ScrollKind::Page) {
                scrollPage(objectId, forward);
            }
        });
    return kind != ScrollKind::None;
}

static jboolean scrollForward(JNIEnv *, jclass, jint objectId) {
    return scroll(objectId, QAccessibleActionInterface::increaseAction());
}

static jboolean scrollBackward(JNIEnv *, jclass, jint objectId) {
    return scroll(objectId, QAccessibleActionInterface::decreaseAction());
}

static jboolean populateNode(JNIEnv *env, jclass, jint objectId, jobject node) {
    const NodeData data = runOnQtThread(NodeData(), [objectId] { return nodeData(objectId); });
    if (!data.valid)
        return false;
    if (data.hasSelection)
        env->CallVoidMethod(node, setTextSelectionMethod, data.selectionStart, data.selectionEnd);
    env->CallVoidMethod(node, setEnabledMethod, jboolean(data.enabled));
    env->CallVoidMethod(node, setCheckableMethod, jboolean(data.checkable));
    env->CallVoidMethod(node, setCheckedMethod, jboolean(data.checked));
    env->CallVoidMethod(node, setFocusableMethod, jboolean(data.focusable));
    env->CallVoidMethod(node, setFocusedMethod, jboolean(data.focused));
    env->CallVoidMethod(node, setVisibleToUserMethod, jboolean(data.visible));
    const bool forward = data.increase || data.pageForward;
    const bool backward = data.decrease || data.pageBackward;
    env->CallVoidMethod(node, setScrollableMethod, jboolean(forward || backward));
    env->CallVoidMethod(node, setClickableMethod, jboolean(data.clickable));
    if (data.clickable)
        env->CallVoidMethod(node, addActionMethod, jint(16)); // ACTION_CLICK
    if (forward)
        env->CallVoidMethod(node, addActionMethod, jint(4096)); // ACTION_SCROLL_FORWARD
    if (backward)
        env->CallVoidMethod(node, addActionMethod, jint(8192)); // ACTION_SCROLL_BACKWARD
    // TalkBack scrolls by itself, when a swipe goes past the last item on the screen, only a node of a list
    // or a scroll view (FILTER_AUTO_SCROLL of TalkBack's AccessibilityNodeInfoUtils), as Qt 6.13 names one
    if ((data.pageForward || data.pageBackward) && setClassNameMethod) {
        jstring className = env->NewStringUTF("android.widget.ScrollView");
        env->CallVoidMethod(node, setClassNameMethod, className);
        env->DeleteLocalRef(className);
    }
    // A text field (TextField, TextArea: EditableText) is an android.widget.EditText that can be edited,
    // as in Qt since 6.8.4 LTS/6.9.2 (qtbase fd1915aba4, QTBUG-137806: the class by role) and 5.15.3 LTS
    // (fd20bc2277, QTBUG-79611: setEditable): else TalkBack neither says "edit box" nor that a double
    // tap edits it. Qt's Java part has set its own class name before this call
    // (QtAccessibilityDelegate.getNodeForVirtualViewId()), which every other role keeps here, but a page
    // (above).
    // Accessible sets editable for EditableText itself (qquickaccessibleattached.cpp:399-401, 5.15.0),
    // but keeps it on a read-only field (only readOnly is set, qquicktextarea.cpp:483-488) and 5.15.0
    // never reports a disabled item (QAccessibleQuickItem::state()): such a field stays a plain node, not
    // an edit box it would not let you edit. Unlike Qt 6, editable only for a text field: a SpinBox
    // (editable too, qquickspinbox.cpp:578) stays the slider it is (CustomQtActivity, SeekBar).
    if (data.editableText) {
        if (setClassNameMethod) {
            jstring className = env->NewStringUTF("android.widget.EditText");
            env->CallVoidMethod(node, setClassNameMethod, className);
            env->DeleteLocalRef(className);
        }
        if (setEditableMethod)
            env->CallVoidMethod(node, setEditableMethod, jboolean(true));
        // A text input type and, for the field being edited (nodeData()), its text, as in Qt since 6.11.2
        // (qtbase 66acbeda7c, QTBUG-118858). Unlike Qt 6 the name is not set as the hint too: it stays the
        // content description, and TalkBack says both of an empty field. The edits a service makes with the
        // actions below are run by CustomQtActivity (nativeAccessibleEdit in this file): neither Qt 5.15 nor
        // Qt 6 has them. Cut and copy only with a selection, as an EditText.
        // InputType.TYPE_CLASS_TEXT, for a password with TYPE_TEXT_VARIATION_PASSWORD
        if (setInputTypeMethod)
            env->CallVoidMethod(node, setInputTypeMethod, jint(data.password ? 0x00000081 : 0x00000001));
        if (setPasswordMethod)
            env->CallVoidMethod(node, setPasswordMethod, jboolean(data.password));
        if (data.editing && !data.password && setTextMethod) {
            jstring text =
                env->NewString(reinterpret_cast<const jchar *>(data.text.constData()), jsize(data.text.size()));
            env->CallVoidMethod(node, setTextMethod, text);
            env->DeleteLocalRef(text);
        }
        if (data.editActions)
            env->CallVoidMethod(node, addActionMethod, jint(accessibleTextEdit::ActionPaste));
        if (data.replaceable) {
            env->CallVoidMethod(node, addActionMethod, jint(accessibleTextEdit::ActionSetText));
            env->CallVoidMethod(node, addActionMethod, jint(accessibleTextEdit::ActionSetSelection));
        }
        if (data.editActions && data.hasSelection && data.selectionStart != data.selectionEnd) {
            env->CallVoidMethod(node, addActionMethod, jint(accessibleTextEdit::ActionCut));
            env->CallVoidMethod(node, addActionMethod, jint(accessibleTextEdit::ActionCopy));
        }
    }
    // A heading (textRole()) is marked so, as Qt 6 does (populateNode() of androidjniaccessibility.cpp,
    // v6.8.2:531-532): TalkBack says "heading" and stops there when it moves by headings
    if (setHeadingMethod)
        env->CallVoidMethod(node, setHeadingMethod, jboolean(data.heading));
    jstring description =
        env->NewString(reinterpret_cast<const jchar *>(data.description.constData()), jsize(data.description.size()));
    env->CallVoidMethod(node, setContentDescriptionMethod, description);
    env->DeleteLocalRef(description);
    return true;
}

// On the Qt thread in main(), once QApplication exists; Qt's own functions answer until then
static void registerOverQt() {
    QAndroidJniEnvironment env;
    // a lookup that fails leaves an exception, and no JNI call may follow it: each is cleared at once
    const auto findClass = [&env](const char *name) {
        jclass found = env->FindClass(name);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return jclass(nullptr);
        }
        return found;
    };
    const auto findMethod = [&env](jclass clazz, const char *name, const char *signature) {
        jmethodID found = env->GetMethodID(clazz, name, signature);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return jmethodID(nullptr);
        }
        return found;
    };
    jclass nativeClass =
        QJNIEnvironmentPrivate::findClass("org/qtproject/qt5/android/accessibility/QtNativeAccessibility", env);
    if (env->ExceptionCheck())
        env->ExceptionClear();
    jclass nodeClass = findClass("android/view/accessibility/AccessibilityNodeInfo");
    jclass rect = findClass("android/graphics/Rect");
    if (!nativeClass || !nodeClass || !rect) {
        qWarning() << "accessibility: Qt's accessibility classes not found, its functions stay on the Android UI thread";
        return;
    }
    rectClass = static_cast<jclass>(env->NewGlobalRef(rect));
    rectConstructor = findMethod(rect, "<init>", "(IIII)V");
    addActionMethod = findMethod(nodeClass, "addAction", "(I)V");
    setCheckableMethod = findMethod(nodeClass, "setCheckable", "(Z)V");
    setCheckedMethod = findMethod(nodeClass, "setChecked", "(Z)V");
    setClickableMethod = findMethod(nodeClass, "setClickable", "(Z)V");
    setContentDescriptionMethod = findMethod(nodeClass, "setContentDescription", "(Ljava/lang/CharSequence;)V");
    setEnabledMethod = findMethod(nodeClass, "setEnabled", "(Z)V");
    setFocusableMethod = findMethod(nodeClass, "setFocusable", "(Z)V");
    setFocusedMethod = findMethod(nodeClass, "setFocused", "(Z)V");
    setScrollableMethod = findMethod(nodeClass, "setScrollable", "(Z)V");
    setTextSelectionMethod = findMethod(nodeClass, "setTextSelection", "(II)V");
    setVisibleToUserMethod = findMethod(nodeClass, "setVisibleToUser", "(Z)V");
    // not required: without them a text field only stays the plain node of Qt 5.15.0
    setClassNameMethod = findMethod(nodeClass, "setClassName", "(Ljava/lang/CharSequence;)V");
    setEditableMethod = findMethod(nodeClass, "setEditable", "(Z)V");
    // Android 9 (API 28) and later: before it a heading is only the text it is
    setHeadingMethod = findMethod(nodeClass, "setHeading", "(Z)V");
    setTextMethod = findMethod(nodeClass, "setText", "(Ljava/lang/CharSequence;)V");
    setInputTypeMethod = findMethod(nodeClass, "setInputType", "(I)V");
    setPasswordMethod = findMethod(nodeClass, "setPassword", "(Z)V");
    env->DeleteLocalRef(nodeClass);
    env->DeleteLocalRef(rect);
    if (!rectConstructor || !addActionMethod || !setCheckableMethod || !setCheckedMethod || !setClickableMethod ||
        !setContentDescriptionMethod || !setEnabledMethod || !setFocusableMethod || !setFocusedMethod ||
        !setScrollableMethod || !setTextSelectionMethod || !setVisibleToUserMethod) {
        qWarning() << "accessibility: a method of AccessibilityNodeInfo not found, Qt's functions stay on the Android UI thread";
        return;
    }
    static const JNINativeMethod methods[] = {
        {"setActive", "(Z)V", reinterpret_cast<void *>(setActive)},
        {"childIdListForAccessibleObject", "(I)[I", reinterpret_cast<void *>(childIdListForAccessibleObject)},
        {"parentId", "(I)I", reinterpret_cast<void *>(parentId)},
        {"descriptionForAccessibleObject", "(I)Ljava/lang/String;",
         reinterpret_cast<void *>(descriptionForAccessibleObject)},
        {"screenRect", "(I)Landroid/graphics/Rect;", reinterpret_cast<void *>(screenRect)},
        {"hitTest", "(FF)I", reinterpret_cast<void *>(hitTest)},
        {"populateNode", "(ILandroid/view/accessibility/AccessibilityNodeInfo;)Z", reinterpret_cast<void *>(populateNode)},
        {"clickAction", "(I)Z", reinterpret_cast<void *>(clickAction)},
        {"scrollForward", "(I)Z", reinterpret_cast<void *>(scrollForward)},
        {"scrollBackward", "(I)Z", reinterpret_cast<void *>(scrollBackward)},
    };
    if (env->RegisterNatives(nativeClass, methods, sizeof(methods) / sizeof(methods[0])) < 0) {
        env->ExceptionClear();
        qWarning() << "accessibility: RegisterNatives failed, Qt's functions stay on the Android UI thread";
        return;
    }
    qDebug() << "accessibility: Qt's accessibility functions run on the Qt thread";
}

// The accessible id of the text field being edited (nodeData()), or -1 (Qt thread)
static jint editedField() {
    const QQuickItem *item = inputFocusItem();
    QAccessibleInterface *iface =
        item ? QAccessible::queryAccessibleInterface(const_cast<QQuickItem *>(item)) : nullptr;
    if (!iface || iface->role() != QAccessible::EditableText)
        return -1;
    const jint id = jint(QAccessible::uniqueId(iface));
    return nodeData(id).editing ? id : -1;
}

} // namespace androidAccessibility

// CustomQtActivity: the text field the keyboard types into, for the input focus of the services
// (QtEditTextDelegate); -1 when there is none or the Qt thread is busy
extern "C" JNIEXPORT jint JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_nativeAccessibleEditedField(JNIEnv *env, jclass clazz) {
    Q_UNUSED(env)
    Q_UNUSED(clazz)
    return androidAccessibility::runOnQtThread(jint(-1), [] { return androidAccessibility::editedField(); });
}
#endif

#if QT_VERSION < QT_VERSION_CHECK(5, 15, 3)
// Before 5.15.3 Qt sends a screen reader on Android no event at all (its notifyAccessibilityUpdate()
// is a FIXME), so TalkBack keeps the nodes it cached: after a page is pushed it still walks the page
// under it, after a scroll it still has the rows where they were. Three things change what TalkBack
// should see. A page or a popup that shows or hides: Qt reports ObjectShow/ObjectHide for its items
// to the update handler below, which replaces Qt's own (empty) one. A list that stops scrolling: a
// Flickable reports nothing, but emits movementEnded(), so when a finger is lifted each Flickable
// that is moving is connected to it. The text field being edited (androidAccessibilityUpdate()).
// All of them start one zero timer, so the many items a page shows at once give CustomQtActivity a
// single call. None of this runs while accessibility is off.
// The timer is made in main() on the Qt thread; Qt 5.15 runs some accessibility actions on the
// Android UI thread (unless androidAccessibility::registerOverQt() moved them to the Qt thread),
// so a show or hide that comes from there starts it through a queued call.
static void popupsOpened();

static QTimer *accessibilityRefreshTimer() {
    static QTimer *timer = nullptr;
    if (!timer) {
        timer = new QTimer(QCoreApplication::instance());
        timer->setSingleShot(true);
        timer->setInterval(0);
        QObject::connect(timer, &QTimer::timeout, [] {
            if (!QAccessible::isActive())
                return;
            QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityTreeChanged", "()V");
            popupsOpened();
        });
    }
    return timer;
}

// Accessible.ignored: a decorative item, e.g. a tile icon that blinks every 500 ms on the home page
static bool accessibleIgnored(QObject *object) {
    const QObjectList children = object->children();
    for (QObject *child : children) {
        if (child->inherits("QQuickAccessibleAttached"))
            return child->property("ignored").toBool();
    }
    return false;
}

// Where TalkBack's focus goes when a modal popup opened: its first object, in TalkBack's order, that
// TalkBack stops on (focusable, or pressed by a double tap) or that is a text of its own (a title, a
// question: a text inside a stop is read with it, and the walk does not go into a stop), so a dialog
// is read from its title, as a dialog of Android is. A popup with nothing to press or focus (a notice)
// keeps no focus: hasStop false.
// A stop that is selected (Accessible.selected: the item of the shown value in the open list of
// UiComboBox) takes the focus instead: else a long list, which Qt opens
// with that item at its top (qquickcombobox.cpp v5.15.0:343-350), jumped back to its first item
// when the focus went there (scrollItemIntoView). VoiceOver starts on the same item (UiComboBox).
struct PopupFocus {
    jint first = -1;
    jint selected = -1;
    bool hasStop = false;
};

static void findPopupFocus(QAccessibleInterface *iface, PopupFocus &found, int depth = 0) {
    if (!iface || !iface->isValid() || depth > 32)
        return;
    // in TalkBack's order: a dialog from its header, not from the buttons of its footer
    const QVector<QAccessibleInterface *> children = accessibleChildren(iface);
    // after the first stop the walk goes on only for a selected one (the item of a list)
    for (int i = 0; i < children.size() && found.selected == -1; ++i) {
        QAccessibleInterface *child = children.at(i);
        if (!child || !child->isValid())
            continue;
        QQuickItem *item = qobject_cast<QQuickItem *>(child->object());
        // nor an item out of the popup's list: TalkBack does not see it (nodeData(), outOfPopupList())
        if (item && (!item->isVisible() || outOfPopupList(item)))
            continue;
        const QAccessible::State state = child->state();
        if (state.focusable || clickKind(child) != ClickKind::None) {
            found.hasStop = true;
            if (found.first == -1)
                found.first = jint(QAccessible::uniqueId(child));
            if (state.selected)
                found.selected = jint(QAccessible::uniqueId(child));
        } else if (textRole(child->role())) {
            if (found.first == -1 && !child->text(QAccessible::Name).isEmpty())
                found.first = jint(QAccessible::uniqueId(child));
        } else {
            findPopupFocus(child, found, depth + 1);
        }
    }
}

// The items of modal popups shown and not opened yet: QQuickPopup emits opened() once its enter
// transition finished (qquickpopup.cpp:470-477) - the side menu slid in, the rows of a list made - and
// that starts the refresh timer, which then moves the focus into them (popupsOpened())
static QList<QPointer<QObject>> &openingPopupItems() {
    static QList<QPointer<QObject>> items;
    return items;
}

// The items of popups shown at least once: a popup removed while open (a Loader switched off, a
// destroy()) may send no hide - QQuickPopup's destructor closes it (setParentItem(nullptr),
// qquickpopup.cpp:820-826, 1625-1627), but with an exit transition the item is deleted before
// that transition hides it - so its destroyed() gives the focus back as a hide would
static QSet<QObject *> &watchedPopupItems() {
    static QSet<QObject *> items;
    return items;
}

static void popupsOpened() {
    QList<QPointer<QObject>> &items = openingPopupItems();
    for (int i = items.size() - 1; i >= 0; --i) {
        QObject *popupItem = items.at(i);
        QObject *popup = popupItem ? popupItem->parent() : nullptr;
        if (popup && !popup->property("opened").toBool())
            continue;
        QAccessibleInterface *iface = popupItem ? QAccessible::queryAccessibleInterface(popupItem) : nullptr;
        // a popup under a modal one opened at about the same time (two questions at the start) is out of
        // TalkBack's reach (reachableChildren): the focus goes into the one on top, and this one stays
        // in the list, so it gets the focus when the top one closes (ObjectHide runs this again)
        if (iface && iface->isValid() && !isReachable(iface))
            continue;
        items.removeAt(i);
        if (!iface || !iface->isValid())
            continue;
        PopupFocus found;
        findPopupFocus(iface, found);
        const jint target = found.selected != -1 ? found.selected : found.first;
        if (found.hasStop && target != -1)
            QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityPopupOpened", "(II)V",
                                                      jint(QAccessible::uniqueId(iface)), target);
    }
}

// The refresh of accessibilityRefreshTimer() from any thread
static void startAccessibilityRefresh() {
    QTimer *timer = accessibilityRefreshTimer();
    if (QThread::currentThread() == timer->thread())
        timer->start();
    else
        QMetaObject::invokeMethod(timer, "start", Qt::QueuedConnection);
}

// The text field being edited gives its text, cursor and selection (androidAccessibility::nodeData()):
// when it takes the keyboard focus, and from then on at each change of them and of the focus, the
// services read it anew. Else a service would put its next word into the text it read before the user
// typed on the keyboard, and the typed one would be lost. By the signals of the field: a TextArea sends
// no accessibility event for its cursor (qquicktextedit.cpp, 5.15.0), and no field for a word being
// composed or for the focus it loses. Several signals of one change start the timer once, and what it
// does changes no field, so it does not come back here
static void watchEditedField(QObject *object, QAccessibleInterface *iface) {
    QQuickItem *field = qobject_cast<QQuickItem *>(object);
    if (!field || !field->hasActiveFocus() || !iface || !iface->isValid() || iface->role() != QAccessible::EditableText ||
        !(field->inherits("QQuickTextInput") || field->inherits("QQuickTextEdit")))
        return;
    QTimer *timer = accessibilityRefreshTimer();
    QObject::connect(field, SIGNAL(textChanged()), timer, SLOT(start()), Qt::UniqueConnection);
    QObject::connect(field, SIGNAL(preeditTextChanged()), timer, SLOT(start()), Qt::UniqueConnection);
    QObject::connect(field, SIGNAL(cursorPositionChanged()), timer, SLOT(start()), Qt::UniqueConnection);
    QObject::connect(field, SIGNAL(selectedTextChanged()), timer, SLOT(start()), Qt::UniqueConnection);
    QObject::connect(field, SIGNAL(activeFocusChanged(bool)), timer, SLOT(start()), Qt::UniqueConnection);
    // one filter for all fields, on their thread; installed again it is still there once
    // (qobject.cpp:2231-2232, 5.15.0)
    if (QThread::currentThread() == timer->thread()) {
        static QObject *composedCursor = new accessibleTextEdit::ComposedCursorFilter(timer);
        field->installEventFilter(composedCursor);
    }
    startAccessibilityRefresh();
}

// A service turned on while a text field is being edited: no focus event comes for that field, so it is
// watched from here. Of a word being composed at that moment the cursor is taken to be at its end until
// the next input method event
class EditedFieldActivation : public QAccessible::ActivationObserver {
  public:
    void accessibilityActiveChanged(bool active) override {
        if (!active)
            return;
        // on the Qt thread, and after the other observers: Qt Quick Controls give the field its role in
        // theirs (qquicktextfield.cpp:354-362, 5.15.0)
        QMetaObject::invokeMethod(
            accessibilityRefreshTimer(),
            [] {
                QObject *field = QAccessible::isActive() ? QGuiApplication::focusObject() : nullptr;
                if (field)
                    watchEditedField(field, QAccessible::queryAccessibleInterface(field));
            },
            Qt::QueuedConnection);
    }
};

static void androidAccessibilityUpdate(QAccessibleEvent *event) {
    // A new name of the object TalkBack just pressed (nativeAccessibleClick): a button that shows a
    // value in its name gets the new one from the device about a second after the press, and
    // CustomQtActivity tells TalkBack, which else says the old name it keeps in its cache
    if (event->type() == QAccessible::NameChanged || event->type() == QAccessible::DescriptionChanged) {
        const int pressed = accessiblePressedId.loadAcquire();
        if (pressed != -1 && steadySecs() <= accessiblePressedUntil.loadAcquire() && event->accessibleInterface()
            && int(QAccessible::uniqueId(event->accessibleInterface())) == pressed)
            QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityNameChanged", "(I)V", jint(pressed));
        return;
    }
    if (event->type() == QAccessible::Focus || event->type() == QAccessible::TextCaretMoved ||
        event->type() == QAccessible::TextUpdated) {
        watchEditedField(event->object(), event->accessibleInterface());
        return;
    }
    if (event->type() != QAccessible::ObjectShow && event->type() != QAccessible::ObjectHide)
        return;
    if (!event->object() || accessibleIgnored(event->object()))
        return;
    QTimer *timer = accessibilityRefreshTimer();
    // A popup (its item: QQuickPopup shows and hides it, qquickpopup.cpp:441, 484): CustomQtActivity
    // keeps TalkBack's focus when it shows and gives it back when it hides, and a modal one (a side
    // menu, a dialog) takes the focus once it opened, as TalkBack does with a dialog of Android: else
    // the focus stays on the button that opened it, under the popup. A popup that is not modal (a
    // notice) leaves the focus where it is. The key is the item's accessible id, the same for the show
    // and the hide; the item's QObject parent is its popup (qquickpopupitem.cpp:164). Its opened() is
    // connected to the refresh timer by name: QQuickPopup's header is private to Qt.
    if (event->object()->inherits("QQuickPopupItem") && event->accessibleInterface()) {
        QObject *popupItem = event->object();
        const jint key = jint(QAccessible::uniqueId(event->accessibleInterface()));
        // the popup and the list of popups opening are read and changed on the Qt thread only
        const bool onQtThread = QThread::currentThread() == timer->thread();
        if (event->type() == QAccessible::ObjectShow) {
            QObject *popup = onQtThread ? popupItem->parent() : nullptr;
            // modal from its show: the page under it is out of reach from then (reachableChildren), not
            // only once it opened (a popup closed before its enter transition ends, or with no stop)
            const bool modal = popup && popup->property("modal").toBool();
            QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityPopupShown", "(IZ)V", key,
                                                      jboolean(modal));
            if (onQtThread && !watchedPopupItems().contains(popupItem)) {
                watchedPopupItems().insert(popupItem);
                QObject::connect(popupItem, &QObject::destroyed, [key](QObject *item) {
                    watchedPopupItems().remove(item);
                    if (QAccessible::isActive()) {
                        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                                  "accessibilityPopupHidden", "(I)V", key);
                        // no ObjectHide comes, so a popup that waited under this one gets the focus here
                        accessibilityRefreshTimer()->start();
                    }
                });
            }
            if (modal) {
                const QMetaObject *meta = popup->metaObject();
                const int opened = meta->indexOfSignal("opened()");
                const int start = timer->metaObject()->indexOfSlot("start()");
                if (opened >= 0 && start >= 0) {
                    if (!openingPopupItems().contains(popupItem))
                        openingPopupItems().append(popupItem);
                    QObject::connect(popup, meta->method(opened), timer, timer->metaObject()->method(start),
                                     Qt::UniqueConnection);
                }
            }
        } else {
            if (onQtThread)
                openingPopupItems().removeAll(popupItem);
            QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityPopupHidden", "(I)V", key);
        }
    }
    startAccessibilityRefresh();
}

static void watchMovingFlickables(QQuickItem *item) {
    // a hidden page of a StackView cannot be scrolling
    if (!item->isVisible())
        return;
    if (item->inherits("QQuickFlickable") && item->property("moving").toBool())
        QObject::connect(item, SIGNAL(movementEnded()), accessibilityRefreshTimer(), SLOT(start()),
                         Qt::UniqueConnection);
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        watchMovingFlickables(child);
}

// Sees a finger lifted from the window before its items do, while a dragged Flickable still moves
class ScrollEndWatcher : public QObject {
  public:
    using QObject::QObject;

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if ((event->type() == QEvent::TouchEnd || event->type() == QEvent::MouseButtonRelease) &&
            QAccessible::isActive()) {
            QQuickWindow *window = qobject_cast<QQuickWindow *>(watched);
            if (window && window->contentItem())
                watchMovingFlickables(window->contentItem());
        }
        return false;
    }
};
#endif

// Qt 5.15 turns its accessibility on when Android reports it enabled. The report comes on the
// Android UI thread, and when it comes before Qt published its platform integration (a service
// such as TalkBack already on at launch), Qt logs "Could not activate platform accessibility" and
// stays off. Qt Quick Controls then set no role or name: buttons are missing from TalkBack's tree,
// a group box has no title, a spin box takes no focus (QTBUG-77320, fixed in later Qt the same way:
// keep the report and apply it once the integration exists). Qt publishes the integration from an
// event it posts while QApplication is constructed, so a call queued after that runs once it is
// published: either Qt has got the report by then, or Android already says accessibility is on
// and one setActive() is enough.
static void restoreLostAccessibility() {
    if (QAccessible::isActive())
        return;
    if (QAndroidJniObject::callStaticMethod<jboolean>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                      "accessibilityOn", "(Landroid/content/Context;)Z",
                                                      QtAndroid::androidContext().object())) {
        QAndroidJniObject::callStaticMethod<void>("org/qtproject/qt5/android/accessibility/QtNativeAccessibility",
                                                  "setActive", "(Z)V", jboolean(true));
        qDebug() << "accessibility: Qt lost Android's report at launch, active after setActive:" << QAccessible::isActive();
    }
}
#endif

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
// The main window on a PC opens as it was when QZ was closed: maximized or not, and with the place and size it has
// when it is not maximized. Until there is something saved it opens as main.qml says, maximized.
struct DesktopWindowState {
    QRect geometry;      // when not maximized, without the frame, as QWindow::geometry()
    int titleHeight = 0; // of the title bar, above geometry
    bool maximized = true;
};

// Not in the settings of the app: all of those go into the saved settings and the profiles, which may be loaded on
// another PC
static const char desktopWindowSettings[] = "qDomyos-Zwift-window";

static DesktopWindowState loadDesktopWindowState() {
    QSettings settings(QCoreApplication::organizationName(), QLatin1String(desktopWindowSettings));
    DesktopWindowState state;
    const QRect saved = settings.value(QStringLiteral("geometry")).toRect();
    if (!saved.isValid())
        return state;
    // The screen may be gone or smaller since then
    QScreen *screen = QGuiApplication::screenAt(saved.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return state;
    state.titleHeight = settings.value(QStringLiteral("titleHeight")).toInt();
    state.maximized = settings.value(QStringLiteral("maximized"), true).toBool();
    state.geometry = windowOnScreen(saved, state.titleHeight, screen->availableGeometry());
    return state;
}

static void saveDesktopWindowState(const DesktopWindowState &state) {
    if (!state.geometry.isValid())
        return;
    QSettings settings(QCoreApplication::organizationName(), QLatin1String(desktopWindowSettings));
    settings.setValue(QStringLiteral("geometry"), state.geometry);
    settings.setValue(QStringLiteral("titleHeight"), state.titleHeight);
    settings.setValue(QStringLiteral("maximized"), state.maximized);
}

// Follows the window while it is open: at the exit it may be closed already, and a maximized window does not tell what
// place and size it goes back to
static void rememberDesktopWindow(QWindow *window, const DesktopWindowState &opened) {
    const auto state = QSharedPointer<DesktopWindowState>::create(opened);
    // Also saved a second after the last change: a crash or an ended task has no aboutToQuit
    QTimer *const saveSoon = new QTimer(window);
    saveSoon->setSingleShot(true);
    saveSoon->setInterval(1000);
    QObject::connect(saveSoon, &QTimer::timeout, window, [state] { saveDesktopWindowState(*state); });
    const auto update = [window, state, saveSoon] {
        const QScreen *screen = window->screen();
        if (!screen)
            return;
        const QRect available = screen->availableGeometry();
        // A window being minimized or closed (the other values) keeps what it was before that
        if (window->visibility() == QWindow::Windowed) {
            // On Windows a window being maximized or put on the full screen gets its new size before its state
            if (window->frameGeometry().united(window->geometry()).contains(available))
                return;
            state->geometry = window->geometry();
            state->titleHeight = window->frameMargins().top();
            state->maximized = false;
        } else if (window->visibility() == QWindow::Maximized || window->visibility() == QWindow::FullScreen) {
            state->maximized = true;
            // Moved to another screen while maximized: next time on that screen
            if (state->geometry.isValid() && !screen->geometry().contains(state->geometry.center()))
                state->geometry.moveCenter(available.center());
        } else {
            return;
        }
        saveSoon->start();
    };
    QObject::connect(window, &QWindow::xChanged, window, update);
    QObject::connect(window, &QWindow::yChanged, window, update);
    QObject::connect(window, &QWindow::widthChanged, window, update);
    QObject::connect(window, &QWindow::heightChanged, window, update);
    QObject::connect(window, &QWindow::screenChanged, window, update);
    QObject::connect(window, &QWindow::visibilityChanged, window, update);
    update();
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [state] { saveDesktopWindowState(*state); });
}
#endif

int main(int argc, char *argv[]) {
#ifdef Q_OS_WIN32
    qputenv("QT_MULTIMEDIA_PREFERRED_PLUGINS", "windowsmediafoundation");
#endif

#ifdef Q_CC_MSVC
  _RTC_SetErrorFuncW(CustomRTCErrorHandler);
#endif
  
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    QScopedPointer<QCoreApplication> app(createApplication(argc, argv));
#else
#ifdef Q_OS_IOS
    HandleURL *URLHandler = new HandleURL();
    QDesktopServices::setUrlHandler("org.cagnulein.ConnectIQComms-ciq", URLHandler, "handleURL");
#endif

    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QScopedPointer<QApplication> app(new QApplication(argc, argv));
#endif

    OAuthCallbackEventFilter oauthCallbackEventFilter;
    app->installEventFilter(&oauthCallbackEventFilter);
#ifdef CHARTJS
    QtWebView::initialize();
#endif

#ifdef Q_OS_LINUX
#ifndef Q_OS_ANDROID
    if (getuid() && !testPeloton && !testHomeFitnessBudy && !testPowerZonePack && !smokeTest) {

        printf("Runme as root!\n");
        return -1;
    } else
        printf("%s", "OK, you are root.\n");
#endif
#endif

    if (smokeTest) {
        printf("SMOKE_OK\n");
        return 0;
    }

    app->setOrganizationName(QStringLiteral("Roberto Viola"));
    app->setOrganizationDomain(QStringLiteral("robertoviola.cloud"));
    app->setApplicationName(QStringLiteral("qDomyos-Zwift"));

    QSettings settings;

#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    QString profileName = "";
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    profileName = lockscreen::get_action_profile();
    lockscreen::nslog(QString("quick_action profile " + profileName).toLatin1());
#endif
#else
    QAndroidJniObject javaPath = QAndroidJniObject::fromString(homeform::getWritableAppDir());
    QAndroidJniObject r = QAndroidJniObject::callStaticObjectMethod("org/cagnulen/qdomyoszwift/Shortcuts", "getProfileExtras",
                                                "(Landroid/content/Context;)Ljava/lang/String;", QtAndroid::androidContext().object());
    profileName = r.toString();
#endif
    
    QFileInfo pp(profileName);
    profileName = pp.baseName();
    
    if(profileName.count()) {
        if (QFile::exists(homeform::getProfileDir() + "/" + profileName + ".qzs")) {
            profileToLoad = QUrl::fromLocalFile(homeform::getProfileDir() + "/" + profileName + ".qzs");
        } else {
            qDebug() << homeform::getProfileDir() + "/" + profileName << "not found!";
        }
    }
#endif

    if (!profileToLoad.isEmpty()) {
        homeform::loadSettings(profileToLoad);
    }

    // Before myMessageOutput() reads it: a new user's QZ writes the debug log until the first workout with data
    // (homeform::startFirstSetupLog()). A log on only for this stops growing at 50 MB per run
#if defined(Q_OS_LINUX) // as in myMessageOutput(): without QML the log follows -no-log, not log_debug
    const bool logOnAnyway =
        forceQml ? settings.value(QZSettings::log_debug, QZSettings::default_log_debug).toBool() : logs;
#else
    const bool logOnAnyway = settings.value(QZSettings::log_debug, QZSettings::default_log_debug).toBool();
#endif
    if (homeform::startFirstSetupLog() && !logOnAnyway) {
        homeform::firstSetupLog = true;
        LogWriter::maxFileSize = 50 * 1024 * 1024;
    }

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)

    if (fit_file_saved_on_quit) {
        settings.setValue(QZSettings::fit_file_saved_on_quit, true);
        qDebug() << "fit_file_saved_on_quit"
                 << settings.value(QZSettings::fit_file_saved_on_quit, QZSettings::default_fit_file_saved_on_quit);
    }

    if (forceQml)
#endif
    {
        bool defaultNoHeartService = !noHeartService;

        // some Android 6 doesn't support wake lock
        if (QOperatingSystemVersion::current() < QOperatingSystemVersion(QOperatingSystemVersion::Android, 7) &&
            !settings.value(QZSettings::android_wakelock).isValid()) {
            settings.setValue(QZSettings::android_wakelock, false);
        }

        noHeartService = settings.value(QZSettings::bike_heartrate_service, defaultNoHeartService).toBool();
        bikeResistanceOffset = settings.value(QZSettings::bike_resistance_offset, bikeResistanceOffset).toInt();
        bikeResistanceGain = settings.value(QZSettings::bike_resistance_gain_f, bikeResistanceGain).toDouble();
        deviceName = settings.value(QZSettings::filter_device, QZSettings::default_filter_device).toString();
        pollDeviceTime = settings.value(QZSettings::poll_device_time, QZSettings::default_poll_device_time).toInt();
    }
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    else {
        settings.setValue(QZSettings::miles_unit, miles);
        settings.setValue(QZSettings::bluetooth_no_reconnection, bluetooth_no_reconnection);
        settings.setValue(QZSettings::bluetooth_relaxed, bluetooth_relaxed);
        settings.setValue(QZSettings::bike_cadence_sensor, bike_cadence_sensor);
        settings.setValue(QZSettings::bike_power_sensor, bike_power_sensor);
        settings.setValue(QZSettings::battery_service, battery_service);
        settings.setValue(QZSettings::service_changed, service_changed);
        settings.setValue(QZSettings::bike_wheel_revs, bike_wheel_revs);
        settings.setValue(QZSettings::run_cadence_sensor, run_cadence_sensor);
        settings.setValue(QZSettings::horizon_treadmill_7_8, horizon_treadmill_7_8);
        settings.setValue(QZSettings::horizon_treadmill_force_ftms, horizon_treadmill_force_ftms);
        settings.setValue(QZSettings::nordictrack_10_treadmill, nordictrack_10_treadmill);
        settings.setValue(QZSettings::proform_performance_300i, proform_performance_300i_treadmill);
        settings.setValue(QZSettings::reebok_fr30_treadmill, reebok_fr30_treadmill);
        settings.setValue(QZSettings::zwift_click, zwift_click);
        settings.setValue(QZSettings::zwift_play, zwift_play);
        settings.setValue(QZSettings::zwift_play_emulator, zwift_play_emulator);
        settings.setValue(QZSettings::virtual_device_bluetooth, virtual_device_bluetooth);
        settings.setValue(QZSettings::power_sensor_name, power_sensor_name);
        settings.setValue(QZSettings::power_sensor_as_treadmill, power_sensor_as_treadmill);
        if (mqtt_host.length() > 0) {
            settings.setValue(QZSettings::mqtt_host, mqtt_host);
        }
        if (mqtt_port != -1) {
            settings.setValue(QZSettings::mqtt_port, mqtt_port);
        }
        if (mqtt_username.length() > 0) {
            settings.setValue(QZSettings::mqtt_username, mqtt_username);
        }
        if (mqtt_password.length() > 0) {
            settings.setValue(QZSettings::mqtt_password, mqtt_password);
        }
        if (mqtt_deviceid.length() > 0) {
            settings.setValue(QZSettings::mqtt_deviceid, mqtt_deviceid);
        }
    }
#endif

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::volume_change_gears, QZSettings::default_volume_change_gears).toBool()) {
        qDebug() << "handling volume keys";
        qputenv("QT_ANDROID_VOLUME_KEYS", "1"); // "1" is dummy
    }
#endif
    
    // Register custom meta types used in queued invocations
    qRegisterMetaType<SessionLine>("SessionLine");
    qRegisterMetaType<QList<SessionLine>>("QList<SessionLine>");
    qRegisterMetaType<BLUETOOTH_TYPE>("BLUETOOTH_TYPE");
    qRegisterMetaType<uint32_t>("uint32_t");
    qRegisterMetaType<FIT_SPORT>("FIT_SPORT");
    qRegisterMetaType<WorkoutSnapshot>("WorkoutSnapshot");

#ifdef Q_OS_WIN
    // The first call chooses the folder and copies the files of an earlier version to it: before the handler, which
    // needs the folder for each message
    homeform::getWritableAppDir();
#endif
    qInstallMessageHandler(myMessageOutput);
    qDebug() << QStringLiteral("version ") << app->applicationVersion();
#ifdef Q_OS_WIN
    qDebug().noquote() << "data folder" << homeform::getWritableAppDir() + homeform::dataFolderLog;
#endif
    // Foreground/background switches: Android may throttle or kill QZ in the background, and without this the
    // log can't tell whether a lost connection to Zwift happened while QZ was on screen
    if (QGuiApplication *guiApp = qobject_cast<QGuiApplication *>(app.data())) {
        QObject::connect(guiApp, &QGuiApplication::applicationStateChanged,
                         [](Qt::ApplicationState state) { qDebug() << "applicationStateChanged" << state; });
        // the signal only reports changes: log the state QZ starts in (background when Android restarts it)
        qDebug() << "applicationState at start" << guiApp->applicationState();
    }

    // Before the QML is loaded, so a new install opens in the modern look at once; after the message handler, so
    // the decision is in the debug log
    homeform::startModernForNewInstall();
    // Before the QML is loaded too: settings.qml would save the default floating window size in dp first
    homeform::migrateFloatingSize();

    // myMessageOutput() drops every message when the log is off (same condition as there), so don't
    // build the messages nobody reads: the dump of all the settings and the Qt Bluetooth debug output,
    // which Qt formats for every packet once its category is enabled
    const bool logdebug =
        settings.value(QZSettings::log_debug, QZSettings::default_log_debug).toBool() || homeform::firstSetupLog;
#if defined(Q_OS_LINUX) // Linux OS does not read settings file for now
    const bool logEnabled = forceQml ? logdebug : logs;
#else
    const bool logEnabled = logdebug;
#endif
    if (logEnabled) {
        if (homeform::firstSetupLog) {
            qDebug() << "first-setup debug log on since"
                     << settings.value(QZSettings::log_debug_first_setup_since,
                                       QZSettings::default_log_debug_first_setup_since)
                            .toString();
        }
        QLoggingCategory::setFilterRules(QStringLiteral("qt.bluetooth* = true"));
        foreach (QString s, settings.allKeys()) {
            if (!QZSettings::isSensitiveSettingKey(s)) {
                qDebug() << s << settings.value(s);
            }
        }
    }

#if 0
    qDebug() << "-";
    qDebug() << "Settings from QZSettings";
    QZSettings::qDebugAllSettings();
    qDebug() << "-";
#endif

#if 0 // test gpx or fit export
    QList<SessionLine> l;
    for(int i =0; i< 500; i++)
    {
        QDateTime d = QDateTime::currentDateTime();
        l.append(SessionLine(i%20,i%10,i,i%300,i%10,i%180,i%6,i%120,i,i, d));
    }
    QString path = homeform::getWritableAppDir();
    qfit::save(path + QDateTime::currentDateTime().toString().replace(":", "_") + ".fit", l, BIKE);
    return 0;
#endif

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    if (!forceQml) {
        if (onlyVirtualBike) {
            virtualbike V(new bike(), noWriteResistance,
                          noHeartService); // FIXED: clang-analyzer-cplusplus.NewDeleteLeaks - potential leak

            Q_UNUSED(V)
            return app->exec();
        } else if (onlyVirtualTreadmill) {
            virtualtreadmill V(new treadmill(),
                               noHeartService); // FIXED: clang-analyzer-cplusplus.NewDeleteLeaks - potential leak

            Q_UNUSED(V)
            return app->exec();
        } else if (testPeloton) {
            settings.setValue(QZSettings::peloton_username, peloton_username);
            settings.setValue(QZSettings::peloton_password, peloton_password);
            peloton *p = new peloton(0, 0);
            p->setTestMode(true);
            QObject::connect(p, &peloton::loginState, [&](bool ok) {
                if (ok) {
                } else {
                    exit(1);
                }
            });
            QObject::connect(p, &peloton::workoutStarted,
                             [&](QString workout_name, QString instructor) { app->exit(0); });
            return app->exec();
        } else if (testHomeFitnessBudy) {
            homefitnessbuddy *h = new homefitnessbuddy(0, 0);
            QObject::connect(h, &homefitnessbuddy::loginState, [&](bool ok) {
                if (ok) {
                    h->searchWorkout(QDate(2021, 8, 21), "Matt Wilpers", 2700, "");
                    QObject::connect(h, &homefitnessbuddy::workoutStarted, [&](QList<trainrow> *list) {
                        if (list->length() > 0)
                            app->exit(0);
                        else
                            app->exit(2);
                    });
                } else {
                    exit(1);
                }
            });
            return app->exec();
        } else if (testPowerZonePack) {
            powerzonepack *h = new powerzonepack(0, 0);
            QObject::connect(h, &powerzonepack::loginState, [&](bool ok) {
                if (ok) {
                    h->searchWorkout("d6a54e1ce634437bb172f61eb1588b27");
                    QObject::connect(h, &powerzonepack::workoutStarted, [&](QList<trainrow> *list) {
                        if (list->length() > 0)
                            app->exit(0);
                        else
                            app->exit(2);
                    });
                } else {
                    exit(1);
                }
            });
            return app->exec();
        }
    }
#endif

    settings.setValue(QZSettings::app_opening,
                      settings.value(QZSettings::app_opening, QZSettings::default_app_opening).toInt() + 1);

#if defined(Q_OS_ANDROID)
    auto result = QtAndroid::checkPermission(QString("android.permission.READ_EXTERNAL_STORAGE"));
    if (result == QtAndroid::PermissionResult::Denied) {
        QtAndroid::PermissionResultMap resultHash =
            QtAndroid::requestPermissionsSync(QStringList({"android.permission.READ_EXTERNAL_STORAGE"}));
        if (resultHash["android.permission.READ_EXTERNAL_STORAGE"] == QtAndroid::PermissionResult::Denied)
            qDebug() << "READ_EXTERNAL_STORAGE denied!";
    }

    // Android 11 and earlier require Location permission for Bluetooth scanning.
    // The patched Qt backend uses Nearby devices alone on Android 12+ when
    // BLUETOOTH_SCAN is declared with neverForLocation.
    const int androidSdkVersion =
        QAndroidJniObject::getStaticField<jint>("android/os/Build$VERSION", "SDK_INT");
    if (androidSdkVersion <= 30) {
        const QString locationPermission = QStringLiteral("android.permission.ACCESS_FINE_LOCATION");
        if (QtAndroid::checkPermission(locationPermission) == QtAndroid::PermissionResult::Denied) {
            const QtAndroid::PermissionResultMap locationResult =
                QtAndroid::requestPermissionsSync(QStringList({locationPermission}));
            if (locationResult.value(locationPermission) == QtAndroid::PermissionResult::Denied)
                qWarning() << "Bluetooth scanning may be blocked by missing legacy Location permission:"
                           << locationPermission;
        }
    }

    // BLUETOOTH and BLUETOOTH_ADMIN are legacy, install-time-only permissions.
    // They are not available on API 31+ once maxSdkVersion=30 is set.
    if (androidSdkVersion <= 30) {
        result = QtAndroid::checkPermission(QString("android.permission.BLUETOOTH"));
        if (result == QtAndroid::PermissionResult::Denied) {
            QtAndroid::PermissionResultMap resultHash =
                QtAndroid::requestPermissionsSync(QStringList({"android.permission.BLUETOOTH"}));
            if (resultHash["android.permission.BLUETOOTH"] == QtAndroid::PermissionResult::Denied)
                qDebug() << "BLUETOOTH denied!";
        }

        result = QtAndroid::checkPermission(QString("android.permission.BLUETOOTH_ADMIN"));
        if (result == QtAndroid::PermissionResult::Denied) {
            QtAndroid::PermissionResultMap resultHash =
                QtAndroid::requestPermissionsSync(QStringList({"android.permission.BLUETOOTH_ADMIN"}));
            if (resultHash["android.permission.BLUETOOTH_ADMIN"] == QtAndroid::PermissionResult::Denied)
                qDebug() << "BLUETOOTH_ADMIN denied!";
        }

    }

    result = QtAndroid::checkPermission(QString("android.permission.BLUETOOTH_SCAN"));
    if (result == QtAndroid::PermissionResult::Denied) {
        QtAndroid::PermissionResultMap resultHash =
            QtAndroid::requestPermissionsSync(QStringList({"android.permission.BLUETOOTH_SCAN"}));
        if (resultHash["android.permission.BLUETOOTH_SCAN"] == QtAndroid::PermissionResult::Denied)
            qDebug() << "BLUETOOTH_SCAN denied!";
    }

    result = QtAndroid::checkPermission(QString("android.permission.BLUETOOTH_ADVERTISE"));
    if (result == QtAndroid::PermissionResult::Denied) {
        QtAndroid::PermissionResultMap resultHash =
            QtAndroid::requestPermissionsSync(QStringList({"android.permission.BLUETOOTH_ADVERTISE"}));
        if (resultHash["android.permission.BLUETOOTH_ADVERTISE"] == QtAndroid::PermissionResult::Denied)
            qDebug() << "BLUETOOTH_ADVERTISE denied!";
    }

    result = QtAndroid::checkPermission(QString("android.permission.BLUETOOTH_CONNECT"));
    if (result == QtAndroid::PermissionResult::Denied) {
        QtAndroid::PermissionResultMap resultHash =
            QtAndroid::requestPermissionsSync(QStringList({"android.permission.BLUETOOTH_CONNECT"}));
        if (resultHash["android.permission.BLUETOOTH_CONNECT"] == QtAndroid::PermissionResult::Denied)
            qDebug() << "BLUETOOTH_CONNECT denied!";
    }

    // API 37 blocks direct LAN sockets (including TCP, UDP and mDNS) unless the
    // Nearby devices / Local network permission is granted. Request it before
    // starting the device managers, which may publish or discover LAN services.
    // Earlier Android versions have implicit LAN access through INTERNET.
    if (QAndroidJniObject::getStaticField<jint>("android/os/Build$VERSION", "SDK_INT") >= 37) {
        const QString localNetworkPermission = QStringLiteral("android.permission.ACCESS_LOCAL_NETWORK");
        if (QtAndroid::checkPermission(localNetworkPermission) == QtAndroid::PermissionResult::Denied) {
            const QtAndroid::PermissionResultMap localResult =
                QtAndroid::requestPermissionsSync(QStringList({localNetworkPermission}));
            if (localResult.value(localNetworkPermission) == QtAndroid::PermissionResult::Denied)
                qWarning() << "ACCESS_LOCAL_NETWORK denied: LAN-based equipment, DIRCON, and"
                           << "network discovery may not work. Grant Nearby devices in Android settings.";
        }
    }

    result = QtAndroid::checkPermission(QString("android.permission.POST_NOTIFICATIONS"));
    if (result == QtAndroid::PermissionResult::Denied) {
        QtAndroid::PermissionResultMap resultHash =
            QtAndroid::requestPermissionsSync(QStringList({"android.permission.POST_NOTIFICATIONS"}));
        if (resultHash["android.permission.POST_NOTIFICATIONS"] == QtAndroid::PermissionResult::Denied)
            qDebug() << "POST_NOTIFICATIONS denied!";
    }    
#endif

    /* test virtual echelon
     * settings.setValue(QZSettings::virtual_device_echelon, true);
    virtualbike* V = new virtualbike(new bike(), noWriteResistance, noHeartService);
    Q_UNUSED(V)
    return app->exec();*/
    bluetooth bl(logs, deviceName, noWriteResistance, noHeartService, pollDeviceTime, noConsole, testResistance,
                 bikeResistanceOffset,
                 bikeResistanceGain); // FIXED: clang-analyzer-cplusplus.NewDeleteLeaks - potential leak
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    // Runs when main() returns: the window is gone by then with the QML engine, and restart() has started the new QZ
    const auto finishMail = qScopeGuard([] {
        if (homeform::singleton())
            homeform::singleton()->finishMailOnQuit();
    });
#endif

    QString mqtt_host = settings.value(QZSettings::mqtt_host, QZSettings::default_mqtt_host).toString();
    int mqtt_port = settings.value(QZSettings::mqtt_port, QZSettings::default_mqtt_port).toInt();
    QString mqtt_username = settings.value(QZSettings::mqtt_username, QZSettings::default_mqtt_username).toString();
    QString mqtt_password = settings.value(QZSettings::mqtt_password, QZSettings::default_mqtt_password).toString();
    if(mqtt_host.length() > 0) {
        new MQTTPublisher(mqtt_host, mqtt_port, mqtt_username, mqtt_password, &bl, &bl);
    }

    QString OSC_ip = settings.value(QZSettings::OSC_ip, QZSettings::default_OSC_ip).toString();
    if(OSC_ip.length() > 0) {
        OSC* osc = new OSC(&bl);
    }

    // MyWhoosh Link integration
    bool mywhoosh_link_enabled = settings.value(QZSettings::mywhoosh_link_enabled, QZSettings::default_mywhoosh_link_enabled).toBool();
    if(mywhoosh_link_enabled) {
        MyWhooshLink* mywhooshLink = new MyWhooshLink(&bl);
    }

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    lockscreen h;
    h.request();
#endif
#endif

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    if (forceQml)
#endif
    {
        AndroidStatusBar::registerQmlType();

#ifdef Q_OS_ANDROID
        FontManager fontManager;
        fontManager.initializeEmojiFont();
#endif

        // Standard dialog buttons (MessageDialog Yes/No/Abort...) are labelled by the Qt platform
        // theme, and Qt's own translations are not shipped with the app. Listing the theme's
        // strings here lets lupdate put them into our .ts files, so the app translator covers them.
        static const char *const qtStandardButtonTexts[] = {
            QT_TRANSLATE_NOOP("QAndroidPlatformTheme", "Yes"),
            QT_TRANSLATE_NOOP("QAndroidPlatformTheme", "Yes to All"),
            QT_TRANSLATE_NOOP("QAndroidPlatformTheme", "No"),
            QT_TRANSLATE_NOOP("QAndroidPlatformTheme", "No to All"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "OK"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Save"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Save All"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Open"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "&Yes"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Yes to &All"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "&No"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "N&o to All"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Abort"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Retry"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Ignore"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Close"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Cancel"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Discard"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Help"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Apply"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Reset"),
            QT_TRANSLATE_NOOP("QPlatformTheme", "Restore Defaults"),
        };
        Q_UNUSED(qtStandardButtonTexts);

        // Load translations based on explicit app setting or system locale.
        homeform::loadAppTranslation(
            settings.value(QZSettings::app_language, QZSettings::default_app_language).toString());

        QQmlApplicationEngine engine;
        const QUrl url(QStringLiteral("qrc:/main.qml"));
        QObject::connect(
            &engine, &QQmlApplicationEngine::objectCreated, qobject_cast<QGuiApplication *>(app.data()),
            [url](QObject *obj, const QUrl &objUrl) {
                if (!obj && url == objUrl)
                    QCoreApplication::exit(-1);
            },
            Qt::QueuedConnection);

#ifdef Q_OS_ANDROID
        engine.rootContext()->setContextProperty("OS_VERSION", QVariant("Android"));
#elif defined(Q_OS_IOS)
        engine.rootContext()->setContextProperty("OS_VERSION", QVariant("iOS"));
#else
        engine.rootContext()->setContextProperty("OS_VERSION", QVariant("Other"));
#endif
#ifdef CHARTJS
        engine.rootContext()->setContextProperty("CHARTJS", QVariant(true));
#else
        engine.rootContext()->setContextProperty("CHARTJS", QVariant(false));
#endif
#ifdef Q_OS_ANDROID
        engine.rootContext()->setContextProperty("fontManager", &fontManager);
#endif
        engine.rootContext()->setContextProperty("qzBuildCommit", QStringLiteral(QZ_BUILD_COMMIT));
        engine.rootContext()->setContextProperty("qzBuildUtc", QStringLiteral(QZ_BUILD_UTC));
        // Expose FileSearcher for fast recursive file searching
        FileSearcher fileSearcher;
        engine.rootContext()->setContextProperty("fileSearcher", &fileSearcher);

#if defined(Q_OS_ANDROID) && QT_VERSION < QT_VERSION_CHECK(5, 15, 9)
        androidAccessibility::registerOverQt();
#endif
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
        // These replace the values of main.qml before the window is shown, so it does not jump. The visibility is always
        // set: its binding in main.qml would maximize the window again when the bindings are evaluated again (homeform
        // sets rootItem some seconds after the window is shown, and retranslate() when the language is changed)
        const DesktopWindowState windowState = loadDesktopWindowState();
        QVariantMap properties{
            {QStringLiteral("visibility"), int(windowState.maximized ? QWindow::Maximized : QWindow::Windowed)}};
        if (windowState.geometry.isValid()) {
            properties.insert(QStringLiteral("x"), windowState.geometry.x());
            properties.insert(QStringLiteral("y"), windowState.geometry.y());
            properties.insert(QStringLiteral("width"), windowState.geometry.width());
            properties.insert(QStringLiteral("height"), windowState.geometry.height());
        }
        engine.setInitialProperties(properties);
#endif
        engine.load(url);
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
        if (!engine.rootObjects().isEmpty()) {
            if (QWindow *window = qobject_cast<QWindow *>(engine.rootObjects().constFirst()))
                rememberDesktopWindow(window, windowState);
        }
#endif
#ifdef Q_OS_ANDROID
        QTimer::singleShot(0, [] { restoreLostAccessibility(); });
#if QT_VERSION < QT_VERSION_CHECK(5, 15, 3)
        accessibilityRefreshTimer();
        QAccessible::installUpdateHandler(androidAccessibilityUpdate);
        static EditedFieldActivation editedFieldActivation;
        QAccessible::installActivationObserver(&editedFieldActivation);
        if (!engine.rootObjects().isEmpty()) {
            if (QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->installEventFilter(new ScrollEndWatcher(window));
        }
#endif
#endif
        homeform *h = new homeform(&engine, &bl);
        QObject::connect(app.data(), &QCoreApplication::aboutToQuit, h,
                         &homeform::aboutToQuit); // NOTE: clazy-unneeded-cast
#ifdef Q_OS_ANDROID
        // Qt 5.15.0 calls exit() twice when QZ closes: from its thread after main() returns and from
        // System.exit() in QtActivityDelegate.onDestroy(). Their static destructors abort the process:
        // two at once in the QML type data ("Cannot remove multiple registrations for QtQuick 2"), and
        // any of them while the hwui threads still use their mutex (QTBUG-82617). An atexit() handler
        // registered last runs first: the first exit() ends the process without them, the locals of
        // main() are destroyed by then. Registered at aboutToQuit, not at startup, to come after the
        // static objects of the QML plugins loaded during the run. QT_ANDROID_NO_EXIT_CALL (Qt 5.15.4)
        // skips only the exit() of the Qt thread.
        QObject::connect(app.data(), &QCoreApplication::aboutToQuit, [] { atexit([] { _exit(0); }); });
#endif

        {
#ifdef Q_OS_ANDROID
            KeepAwakeHelper helper;
#elif defined Q_OS_MACOS
            lockScreen();
#elif defined Q_OS_IOS
#ifndef IO_UNDER_QT
            lockscreen yc;
            yc.setTimerDisabled();
#endif
#endif
            // screen and CPU will stay awake during this section
            // lock will be released when helper object goes out of scope
#ifdef Q_OS_ANDROID
            // CustomQtActivity.onDestroy() must not wait for Qt before this
            QTimer::singleShot(0, [] {
                QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity",
                                                          "qtEventLoopStarted", "()V");
            });
#endif
#if defined(Q_CC_MSVC) && defined(CHARTJS)
            // Qt WebEngine sometimes never finishes in ~QApplication: its post routine stops a thread that
            // waits for the GPU thread (qtwebengine commit 27216f1d15 fixes it in Qt 6.9), and the process of
            // QZ stays without a window. The post routine added last runs first: the process ends before it,
            // the other locals of main() are destroyed by then
            static int exitCode;
            exitCode = app->exec();
            qAddPostRoutine([] { TerminateProcess(GetCurrentProcess(), exitCode); });
            return exitCode;
#else
            return app->exec();
#endif
        }
#ifdef Q_OS_MACOS
        unlockScreen();
#endif
    }
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    else {
        bl.homeformLoaded = true;
    }
#endif

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    if (qobject_cast<QApplication *>(app.data())) {
        // start GUI version...
        MainWindow *W = 0;
        if (trainProgram.isEmpty()) {
            W = new MainWindow(&bl);
        } else {
            W = new MainWindow(&bl, trainProgram);
        }
        W->show();
    } else {
        // start non-GUI version...
    }

#ifdef Q_OS_LINUX
#ifndef Q_OS_ANDROID
    if(eventGearDevice.length())
        new BluetoothHandler(&bl, eventGearDevice);
#endif
#endif
    return app->exec();
#endif
}
