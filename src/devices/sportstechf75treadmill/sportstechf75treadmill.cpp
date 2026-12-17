#include "sportstechf75treadmill.h"

#include <QDebug>
#include <QSettings>

#include "qzsettings.h"

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QtAndroid>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace {
constexpr int kBaudRate = 9600;
constexpr char kDevicePath[] = "/dev/ttyS1";
constexpr int kFrameStart = 0xFB;
constexpr int kFrameEnd = 0xFC;
constexpr int kTelemetryStart = 0xFD;
constexpr int kKeyEventFunction = 0x20;
// Key codes of the vendor app (ZY-Treadmill util/SerialPort.java). With the
// port in raw mode the console sends them as they are.
constexpr int kKeyEventStart = 0x47;
constexpr int kKeyEventStop = 0x48;
constexpr int kKeyEventSafetyKey = 0x49;
constexpr int kKeyEventInclineUp = 0x0D;
constexpr int kKeyEventOil = 0x69;
constexpr int kKeyEventStop2 = 0x6A;
constexpr int kKeyEventSpeedPlus = 0x0F;
constexpr int kKeyEventSpeedMinus = 0x10;
constexpr int kKeyEventSpeed4 = 0x2F;
constexpr int kKeyEventSpeed8 = 0x33;
constexpr int kKeyEventSpeed12 = 0x37;
constexpr int kKeyEventInclineMinus = 0x0E;
constexpr int kKeyEventIncline4 = 0x15;
constexpr int kKeyEventIncline8 = 0x19;
constexpr int kKeyEventIncline12 = 0x1D;
constexpr int kKeyEventHome = 0x0C;
constexpr int kKeyEventReturn = 0x02;
constexpr int kOtherCommand = 0xA6;

// FD functions with 6-byte frames: FD function payload value checksum FE.
bool isShortFrameFunction(uint8_t function) {
    return function == 0x20 || function == 0x60 || function == 0x21 || function == 0x55 || function == 0x10 ||
           function == 0x40 || function == 0x75 || function == 0x92;
}
constexpr int kCommandStart = 0xA2;
constexpr int kCommandStop = 0x00;
// The vendor sends A2 as a one-second countdown: 03, 02, 01, 00.
constexpr int kStartCountdownSeconds = 3;
constexpr int kTimerTicksPerSecond = 10;
constexpr int kInitialRunningFrames = 10;
constexpr int kSpeedProtocolScale = 10;
constexpr double kMaximumSpeedKph = 20.0;
constexpr int kMaximumProtocolSpeed = 200;
}

sportstechf75treadmill::sportstechf75treadmill(bool noHeartService) {
    this->noHeartService = noHeartService;
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    qDebug() << "Sportstech F75 diagnostic command tracing enabled";

    refresh = new QTimer(this);
    connect(refresh, &QTimer::timeout, this, &sportstechf75treadmill::update);
    openSerial();
    refresh->start(100);
}

sportstechf75treadmill::~sportstechf75treadmill() {
    if (refresh) {
        refresh->stop();
    }
    closeSerial();
}

bool sportstechf75treadmill::connected() {
    return serialOpened;
}

bool sportstechf75treadmill::serialAvailable() const {
    return serialOpened;
}

void sportstechf75treadmill::openSerial() {
#ifdef Q_OS_ANDROID
    QAndroidJniEnvironment env;
    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/Usbserial", "open",
        "(Landroid/content/Context;ILjava/lang/String;)V", QtAndroid::androidContext().object(), kBaudRate,
        QAndroidJniObject::fromString(QString::fromLatin1(kDevicePath)).object<jstring>());
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        qWarning() << "Sportstech F75: failed to open" << kDevicePath;
        return;
    }
    serialOpened = QAndroidJniObject::callStaticMethod<jboolean>(
        "org/cagnulen/qdomyoszwift/Usbserial", "isOpen", "()Z");
    if (!serialOpened) {
        qWarning() << "Sportstech F75: serial device is not open" << kDevicePath;
        return;
    }
    qDebug() << "Sportstech F75 serial opened at" << kDevicePath << kBaudRate;
    configureRawPort();
    sendStartupCommand();
#else
    qWarning() << "Sportstech F75 serial profile is available on Android only";
#endif
}

void sportstechf75treadmill::configureRawPort() {
#ifdef Q_OS_ANDROID
    // Usbserial.open runs `stty … raw`, but the logged key frames show that
    // IUCLC and ICRNL stayed on. Set the line discipline here like the vendor
    // app does (libserial_port.so: cfmakeraw, tcsetattr). The settings belong
    // to the tty, so they apply to the descriptor that Usbserial keeps open.
    const int fd = ::open(kDevicePath, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        qWarning() << "Sportstech F75: raw setup cannot open" << kDevicePath << strerror(errno);
        return;
    }
    struct termios options;
    if (tcgetattr(fd, &options) != 0) {
        qWarning() << "Sportstech F75: tcgetattr failed" << strerror(errno);
        ::close(fd);
        return;
    }
    qDebug() << "Sportstech F75 termios before raw: iflag" << Qt::hex << options.c_iflag << "oflag"
             << options.c_oflag << "lflag" << options.c_lflag << Qt::dec;
    cfmakeraw(&options);
    // cfmakeraw keeps IUCLC (it has no effect without IEXTEN); clear it too so
    // that the log below is unambiguous.
    options.c_iflag &= ~(IUCLC | IXOFF | IXANY);
    cfsetispeed(&options, B9600);
    cfsetospeed(&options, B9600);
    if (tcsetattr(fd, TCSANOW, &options) != 0) {
        qWarning() << "Sportstech F75: tcsetattr failed, received keys and sent frames may be changed by the tty"
                   << strerror(errno);
    } else if (tcgetattr(fd, &options) == 0) {
        qDebug() << "Sportstech F75 termios after raw: iflag" << Qt::hex << options.c_iflag << "oflag"
                 << options.c_oflag << "lflag" << options.c_lflag << Qt::dec;
        // tcsetattr succeeds when any of the changes is applied, so check.
        if ((options.c_iflag & (IUCLC | ICRNL | IXON)) || (options.c_oflag & OPOST) ||
            (options.c_lflag & (ICANON | IEXTEN | ECHO | ISIG))) {
            qWarning() << "Sportstech F75: the tty is still not raw";
        }
    }
    ::close(fd);
#endif
}

void sportstechf75treadmill::closeSerial() {
#ifdef Q_OS_ANDROID
    QAndroidJniEnvironment env;
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Usbserial", "close", "()V");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
#endif
    serialOpened = false;
}

void sportstechf75treadmill::readSerial() {
#ifdef Q_OS_ANDROID
    if (!serialAvailable()) {
        return;
    }

    QAndroidJniEnvironment env;
    QAndroidJniObject data = QAndroidJniObject::callStaticObjectMethod(
        "org/cagnulen/qdomyoszwift/Usbserial", "read", "()[B");
    const jint length = QAndroidJniObject::callStaticMethod<jint>(
        "org/cagnulen/qdomyoszwift/Usbserial", "readLen", "()I");
    if (env->ExceptionCheck() || length <= 0) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        return;
    }

    jbyteArray bytes = data.object<jbyteArray>();
    if (!bytes) {
        return;
    }
    jbyte *raw = env->GetByteArrayElements(bytes, nullptr);
    if (raw) {
        const QByteArray chunk(reinterpret_cast<const char *>(raw), length);
        qDebug() << "Sportstech F75 RX chunk" << chunk.toHex(' ');
        receiveBuffer.append(chunk);
        qDebug() << "Sportstech F75 RX buffer" << receiveBuffer.toHex(' ');
        env->ReleaseByteArrayElements(bytes, raw, JNI_ABORT);
    }
#else
    Q_UNUSED(receiveBuffer);
#endif
}

QByteArray sportstechf75treadmill::otherCommandFrame(int title) {
    // SendOtherCommand(title, new int[12]) of the vendor app: byte 1 is
    // (byte) -90 = 0xA6. Frame: FB A6 title payload[12] checksum FC, with
    // the checksum over bytes 1..14.
    QByteArray frame(17, static_cast<char>(0));
    frame[0] = static_cast<char>(kFrameStart);
    frame[1] = static_cast<char>(kOtherCommand);
    frame[2] = static_cast<char>(title & 0xFF);
    frame[15] = static_cast<char>((kOtherCommand + title) & 0xFF);
    frame[16] = static_cast<char>(kFrameEnd);
    return frame;
}

void sportstechf75treadmill::sendStartupCommand() {
#ifdef Q_OS_ANDROID
    if (serialAvailable()) {
        // The vendor service sends SendOtherCommand(16) and then (32) at
        // start (ControlerService.onCreate); the console answers FD A6 20
        // with its unit system. FB 00 first resets the controller.
        sendCommand(kCommandStop, 0, 0);
        sendFrame(otherCommandFrame(0x10));
        sendFrame(otherCommandFrame(0x20));
    }
#endif
}

QByteArray sportstechf75treadmill::runningProtocolFrame(int protocolSpeed, int incline, bool allowZero) {
    // The vendor sends this A0 running-parameter frame after the A2 countdown.
    // The first three values are workout counters; zero is safe for the first
    // control probe while the proven speed/incline fields remain at offsets 8/9.
    // Frame: FB A0 time[2] distance[2] calories[2] speed incline checksum FC.
    QByteArray frame(12, static_cast<char>(0));
    frame[0] = static_cast<char>(kFrameStart);
    frame[1] = static_cast<char>(0xA0);
    frame[8] = static_cast<char>(qBound(allowZero ? 0 : kSpeedProtocolScale, protocolSpeed, kMaximumProtocolSpeed));
    frame[9] = static_cast<char>(qBound(0, incline, 255));

    int checksum = 0;
    for (int i = 1; i <= 9; ++i) {
        checksum += static_cast<uint8_t>(frame.at(i));
    }
    frame[10] = static_cast<char>(checksum & 0xFF);
    frame[11] = static_cast<char>(kFrameEnd);
    return frame;
}

QByteArray sportstechf75treadmill::runningFrame(double speed, int incline, bool allowZero) const {
    // QZ keeps speed in km/h; the A0 wire field is deci-km/h.
    return runningProtocolFrame(qRound(qBound(0.0, speed, kMaximumSpeedKph) * kSpeedProtocolScale), incline, allowZero);
}

void sportstechf75treadmill::sendRunningProtocolCommand(int protocolSpeed, int incline, bool allowZero) {
#ifdef Q_OS_ANDROID
    if (serialAvailable()) {
        sendFrame(runningProtocolFrame(protocolSpeed, incline, allowZero));
    }
#else
    Q_UNUSED(protocolSpeed);
    Q_UNUSED(incline);
    Q_UNUSED(allowZero);
#endif
}

void sportstechf75treadmill::sendRunningCommand(double speed, int incline, bool allowZero) {
#ifdef Q_OS_ANDROID
    if (serialAvailable()) {
        sendFrame(runningFrame(speed, incline, allowZero));
    }
#else
    Q_UNUSED(speed);
    Q_UNUSED(incline);
    Q_UNUSED(allowZero);
#endif
}

void sportstechf75treadmill::publishCommandedMetrics(double speed, int incline) {
    // The vendor A0 frame carries the controller state that the vendor app is
    // commanding. This console does not provide a non-zero measured speed or
    // incline frame while running, so expose that state to QZ as a display
    // proxy until a real RX measurement is identified. Keep the distinction
    // explicit in the log and never leave stale values after pause/stop.
    const bool changed = currentSpeed().value() != speed || currentInclination().value() != incline;
    if (changed) {
        qDebug() << "Sportstech F75 commanded metrics proxy speed" << speed << "incline" << incline;
    }
    // Sample the proxy on every 100 ms driver tick so its average is weighted
    // by time rather than by the number of command changes.
    speedSensor(speed);
    inclinationSensor(incline, incline);
}

QByteArray sportstechf75treadmill::commandFrame(int command, int data1, int data2) {
    // This is the exact six-byte frame built by the APK's SerialPort class:
    // FB command data1 data2 checksum FC, checksum over command..data2.
    // Keep zero exclusive to the explicit stop command. This guard belongs at
    // the frame encoder so every active caller is protected, even if a future
    // path bypasses update()'s requested-speed normalization.
    if (command == 0x0A && data2 > 250) {
        data1 |= 0x80;
        data2 -= 250;
    }

    QByteArray frame;
    frame.append(static_cast<char>(kFrameStart));
    frame.append(static_cast<char>(command & 0xFF));
    frame.append(static_cast<char>(data1 & 0xFF));
    frame.append(static_cast<char>(data2 & 0xFF));
    frame.append(static_cast<char>((command + data1 + data2) & 0xFF));
    frame.append(static_cast<char>(kFrameEnd));
    qDebug() << "Sportstech F75 commandFrame command" << command << "data1" << data1 << "data2" << data2
             << "frame" << frame.toHex(' ');
    return frame;
}

void sportstechf75treadmill::sendFrame(const QByteArray &frame) {
#ifdef Q_OS_ANDROID
    if (!serialAvailable()) {
        return;
    }

    QAndroidJniEnvironment env;
    qDebug() << "Sportstech F75 sendFrame before JNI write" << frame.size() << "bytes" << frame.toHex(' ');
    jbyteArray bytes = env->NewByteArray(frame.size());
    env->SetByteArrayRegion(bytes, 0, frame.size(), reinterpret_cast<const jbyte *>(frame.constData()));
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Usbserial", "write", "([B)V", bytes);
    env->DeleteLocalRef(bytes);
    qDebug() << "Sportstech F75 TX" << frame.toHex(' ');
#else
    Q_UNUSED(frame);
#endif
}

void sportstechf75treadmill::sendCommand(int command, int data1, int data2) {
    sendFrame(commandFrame(command, data1, data2));
}

void sportstechf75treadmill::changeSpeedByTileStep(int direction) {
    QSettings settings;
    const bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    double speed = currentSpeed().value();
    const double requestedSpeedValue = requestedSpeed();
    const double targetSpeed = currentTargetSpeed();
    if (targetSpeed != -1) {
        speed = targetSpeed;
    }
    if (requestedSpeedValue != -1 && (direction > 0 || requestedSpeedValue < speed)) {
        speed = requestedSpeedValue;
    }

    double minStep = minStepSpeed();
    double step = settings.value(QZSettings::treadmill_step_speed, QZSettings::default_treadmill_step_speed).toDouble();
    if (!miles) {
        step = static_cast<double>(qRound(step * 10.0)) / 10.0;
    }
    if (step > minStep) {
        minStep = step;
    }

    int rest = 0;
    if (!miles) {
        rest = (minStep * 10.0) - (((int)(speed * 10.0)) % (uint8_t)(minStep * 10.0));
    }
    if (rest == 5 || rest == 0) {
        speed += direction > 0 ? minStep : -minStep;
    } else {
        speed += direction > 0 ? (static_cast<double>(rest) / 10.0) : -(static_cast<double>(rest) / 10.0);
    }
    qDebug() << "Sportstech F75 physical speed step" << direction << "target" << speed;
    changeSpeed(speed);
}

void sportstechf75treadmill::changeInclinationByTileStep(int direction) {
    QSettings settings;
    double step = settings.value(QZSettings::treadmill_step_incline, QZSettings::default_treadmill_step_incline).toDouble();
    if (step < minStepInclination()) {
        step = minStepInclination();
    }
    const double inclination = currentInclination().value() + (direction > 0 ? step : -step);
    qDebug() << "Sportstech F75 physical incline step" << direction << "target" << inclination;
    changeInclination(inclination, inclination);
}

void sportstechf75treadmill::handlePhysicalKey(int key) {
    if (key == kKeyEventStart) {
        // QZ's Start action is also its pause/resume toggle. The UI slot
        // receives this signal with send_event_to_device=false, so the
        // physical Start/Resume action is not echoed to the UART.
        emit buttonHWStart();
    } else if (key == kKeyEventSafetyKey) {
        // The safety key was pulled: stop at once, without the gradual
        // normal-stop path.
        emit buttonHWEmergencyStop();
    } else if (key == kKeyEventStop || key == kKeyEventStop2) {
        // The vendor app delays 0x48 (pause) by 500 ms and drops it when 0x6A
        // (stop without a pause) follows (ControlerService, keys 72 and 106),
        // so one press may send both. QZ has no pause on these keys: both stop,
        // and homeform::Stop() ignores the second call (stopped).
        emit buttonHWStop();
    } else if (key == kKeyEventInclineUp) {
        emit buttonHWInclineUp();
    } else if (key == kKeyEventOil) {
        // Lubrication reminder of the vendor app: nothing to do in QZ.
        qDebug() << "Sportstech F75 lubrication key";
    } else if (key == kKeyEventSpeedPlus) {
        changeSpeedByTileStep(1);
    } else if (key == kKeyEventSpeedMinus) {
        changeSpeedByTileStep(-1);
    } else if (key == kKeyEventSpeed4 || key == kKeyEventSpeed8 || key == kKeyEventSpeed12) {
        const double speed = key == kKeyEventSpeed4 ? 4.0 : (key == kKeyEventSpeed8 ? 8.0 : 12.0);
        qDebug() << "Sportstech F75 physical speed preset" << speed;
        changeSpeed(speed);
    } else if (key == kKeyEventInclineMinus) {
        changeInclinationByTileStep(-1);
    } else if (key == kKeyEventIncline4 || key == kKeyEventIncline8 || key == kKeyEventIncline12) {
        const double inclination = key == kKeyEventIncline4 ? 4.0 : (key == kKeyEventIncline8 ? 8.0 : 12.0);
        qDebug() << "Sportstech F75 physical incline preset" << inclination;
        changeInclination(inclination, inclination);
    } else if (key == kKeyEventHome || key == kKeyEventReturn) {
        qDebug() << "Sportstech F75 physical navigation key" << Qt::hex << key << Qt::dec;
        if (key == kKeyEventHome) {
            emit buttonHWHome();
        } else {
            emit buttonHWBack();
        }
    } else {
        qDebug() << "Sportstech F75 unhandled physical key event" << Qt::hex << key << Qt::dec;
    }
}

int sportstechf75treadmill::keyFromFrame(const QByteArray &frame) {
    if (frame.size() != 6 || static_cast<uint8_t>(frame.at(0)) != kTelemetryStart ||
        static_cast<uint8_t>(frame.at(1)) != kKeyEventFunction || static_cast<uint8_t>(frame.at(5)) != 0xFE) {
        return -1;
    }

    const int function = static_cast<uint8_t>(frame.at(1));
    const int payload = static_cast<uint8_t>(frame.at(2));
    const int key = static_cast<uint8_t>(frame.at(3));
    const int reportedChecksum = static_cast<uint8_t>(frame.at(4));
    if (payload != 0x01) {
        return -1;
    }
    // The vendor app accepts only this checksum (ControlerService, FD 20 01).
    if (reportedChecksum == ((function + payload + key) & 0xFF)) {
        return key;
    }

    // A tty that is not in raw mode changes the frame before QZ reads it:
    // IUCLC lower-cases 0x41-0x5A and ICRNL turns 0x0D into 0x0A
    // (e.g. Start 47 68 arrives as 67 68). Try the bytes the console may
    // have sent, so the keys still work if the raw setup failed.
    int keys[2] = {key, -1};
    int checksums[2] = {reportedChecksum, -1};
    if (key >= 0x61 && key <= 0x7A) {
        keys[1] = key - 0x20;
    } else if (key == 0x0A) {
        keys[1] = 0x0D;
    }
    if (reportedChecksum >= 0x61 && reportedChecksum <= 0x7A) {
        checksums[1] = reportedChecksum - 0x20;
    } else if (reportedChecksum == 0x0A) {
        checksums[1] = 0x0D;
    }
    for (int k : keys) {
        for (int c : checksums) {
            if (k >= 0 && c >= 0 && c == ((function + payload + k) & 0xFF)) {
                return k;
            }
        }
    }
    return -1;
}

double sportstechf75treadmill::distanceIncrement(double speedKph, qint64 elapsedMs) {
    if (speedKph <= 0 || elapsedMs <= 0) {
        return 0;
    }
    return speedKph * static_cast<double>(elapsedMs) / 3600000.0;
}

void sportstechf75treadmill::updateDistanceAndCalories(double weight) {
    // The console sends no distance or calorie frame, so integrate them here
    // like the other treadmills without one (e.g. bowflextreadmill).
    const QDateTime now = QDateTime::currentDateTime();
    if (!lastMetricsUpdate.isValid()) {
        lastMetricsUpdate = now;
        return;
    }
    const qint64 elapsedMs = lastMetricsUpdate.msecsTo(now);
    lastMetricsUpdate = now;
    const double speed = currentSpeed().value();
    if (speed <= 0 || elapsedMs <= 0) {
        return;
    }

    const double power = watts(weight);
    if (power > 0) {
        // ((0.048 * watts + 1.19) * weight in kg * 3.5 / 200) kcal per minute
        KCal += (((0.048 * power + 1.19) * weight * 3.5) / 200.0) * (static_cast<double>(elapsedMs) / 60000.0);
    }
    Distance += distanceIncrement(speed, elapsedMs);
}

void sportstechf75treadmill::handleFrame(const QByteArray &frame) {
    qDebug() << "Sportstech F75 RX candidate" << frame.toHex(' ');
    if (frame.size() != 6 || static_cast<uint8_t>(frame.at(0)) != kTelemetryStart ||
        static_cast<uint8_t>(frame.at(5)) != 0xFE) {
        qDebug() << "Sportstech F75 RX ignored frame" << frame.toHex(' ');
        return;
    }

    const int function = static_cast<uint8_t>(frame.at(1));
    if (function == kKeyEventFunction) {
        const int key = keyFromFrame(frame);
        if (key < 0) {
            qWarning() << "Sportstech F75 key-event checksum error" << frame.toHex(' ');
            return;
        }

        qDebug() << "Sportstech F75 physical key event" << Qt::hex << key << Qt::dec;
        handlePhysicalKey(key);
        return;
    }

    if (function != 0x60) {
        qDebug() << "Sportstech F75 RX ignored function" << Qt::hex << function << Qt::dec;
        return;
    }

    const int incline = static_cast<uint8_t>(frame.at(2));
    const int protocolSpeed = static_cast<uint8_t>(frame.at(3));
    const int checksum = (static_cast<uint8_t>(frame.at(1)) + incline + protocolSpeed) & 0xFF;
    if (checksum != static_cast<uint8_t>(frame.at(4))) {
        qWarning() << "Sportstech F75 RX checksum error" << frame.toHex(' ');
        return;
    }

    // The APK's six-byte 0x60 telemetry frame is:
    // FD 60 incline speed checksum FE. Speed is in deci-km/h on the wire.
    const double speed = static_cast<double>(protocolSpeed) / kSpeedProtocolScale;
    qDebug() << "Sportstech F75 RX telemetry speed" << speed << "protocol" << protocolSpeed << "incline" << incline;
    speedSensor(speed);
    inclinationSensor(incline, incline);
}

void sportstechf75treadmill::parseFrames() {
    while (true) {
        const int start = receiveBuffer.indexOf(static_cast<char>(kTelemetryStart));
        if (start < 0) {
            receiveBuffer.clear();
            return;
        }
        if (start > 0) {
            receiveBuffer.remove(0, start);
        }
        if (receiveBuffer.size() < 2) {
            return;
        }

        const uint8_t function = static_cast<uint8_t>(receiveBuffer.at(1));
        int frameLength = 0;
        if (isShortFrameFunction(function)) {
            frameLength = 6;
        } else if (function == kOtherCommand) {
            // Reply to the A6 startup frames (the vendor app reads 17 bytes);
            // QZ does not use it, it is only logged whole.
            frameLength = 17;
            // A shorter or broken reply must not swallow or hold back the
            // key frame after it: if a whole 6-byte frame starts inside these
            // 17 bytes, drop one byte and parse from there.
            const int lastStart = qMin(static_cast<int>(receiveBuffer.size()), frameLength) - 6;
            bool frameInside = false;
            for (int i = 2; i <= lastStart && !frameInside; ++i) {
                frameInside = static_cast<uint8_t>(receiveBuffer.at(i)) == kTelemetryStart &&
                              isShortFrameFunction(static_cast<uint8_t>(receiveBuffer.at(i + 1))) &&
                              static_cast<uint8_t>(receiveBuffer.at(i + 5)) == 0xFE;
            }
            if (frameInside) {
                qDebug() << "Sportstech F75 RX dropped byte" << receiveBuffer.left(1).toHex(' ');
                receiveBuffer.remove(0, 1);
                continue;
            }
        } else {
            // Unknown FD functions are discarded one byte at a time so that a
            // later valid frame can still be recovered from the stream.
            qDebug() << "Sportstech F75 RX unknown FD function" << Qt::hex << function
                     << Qt::dec << receiveBuffer.toHex(' ');
            receiveBuffer.remove(0, 1);
            continue;
        }
        if (receiveBuffer.size() < frameLength) {
            qDebug() << "Sportstech F75 RX partial frame" << receiveBuffer.toHex(' ')
                     << "need" << frameLength;
            return;
        }

        if (frameLength == 17 && static_cast<uint8_t>(receiveBuffer.at(16)) != 0xFE) {
            // Not a whole A6 reply: drop one byte so that a key frame inside
            // it is not lost.
            qDebug() << "Sportstech F75 RX dropped byte" << receiveBuffer.left(1).toHex(' ');
            receiveBuffer.remove(0, 1);
            continue;
        }

        const QByteArray frame = receiveBuffer.left(frameLength);
        receiveBuffer.remove(0, frameLength);
        handleFrame(frame);
    }
}

void sportstechf75treadmill::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0) {
        percentage = 0;
    }
    changeInclination(grade, percentage);
}

void sportstechf75treadmill::update() {
    if (!serialAvailable()) {
        return;
    }

    readSerial();
    parseFrames();

    QSettings settings;
    const double weight = settings.value(QZSettings::weight, QZSettings::default_weight).toDouble();
    update_metrics(true, watts(weight));

    // Keep the standard QZ virtual-device behavior for treadmill profiles.
    if (!firstStateChanged && !hasVirtualDevice()) {
        const bool virtualDeviceEnabled =
            settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
        const bool forceBike =
            settings.value(QZSettings::virtual_device_force_bike, QZSettings::default_virtual_device_force_bike).toBool();
        if (virtualDeviceEnabled) {
            if (!forceBike) {
                emit debug(QStringLiteral("creating virtual treadmill interface..."));
                auto virtualTreadmill = new virtualtreadmill(this, noHeartService);
                connect(virtualTreadmill, &virtualtreadmill::debug, this, &sportstechf75treadmill::debug);
                connect(virtualTreadmill, &virtualtreadmill::changeInclination, this,
                        &sportstechf75treadmill::changeInclinationRequested);
                setVirtualDevice(virtualTreadmill, VIRTUAL_DEVICE_MODE::PRIMARY);
            } else {
                emit debug(QStringLiteral("creating virtual bike interface..."));
                auto virtualBike = new virtualbike(this);
                connect(virtualBike, &virtualbike::changeInclination, this,
                        &sportstechf75treadmill::changeInclinationRequested);
                setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::ALTERNATIVE);
            }
        }
        emit connectedAndDiscovered();
        firstStateChanged = true;
    }

    const double rawRequestedSpeed = lastRequestedSpeed().value();
    const double requestedSpeed = qBound(0.0, rawRequestedSpeed, kMaximumSpeedKph);
    const int requestedIncline = qBound(0, qRound(lastRequestedInclination().value()), 25);
    // The vendor app starts the belt with a non-zero target speed.  QZ can
    // otherwise reach Start with a zero target, which produces an A2 start
    // frame that leaves the controller stopped.  Keep the minimum only for
    // the active command path; a later user speed request replaces it.
    const double commandSpeed = qMax(0.1, requestedSpeed);

    if (requestStart != -1) {
        requestEmergencyStop = false;
        qDebug() << "Sportstech F75 START speed raw" << rawRequestedSpeed << "requested" << requestedSpeed
                 << "command" << commandSpeed << "incline" << requestedIncline
                 << "countdown" << kStartCountdownSeconds;
        // The vendor starts with A2 00 03, then decrements once per second.
        sendCommand(kCommandStart, 0, kStartCountdownSeconds);
        requestStart = -1;
        commandActive = false;
        startCountdownValue = kStartCountdownSeconds - 1;
        startCountdownTicks = 0;
        runningCommandTicks = 0;
        runningBurstFrames = 0;
        stopRunningFramePending = false;
        stopRampPending = false;
        pauseRampPending = false;
        pauseRampProtocolSpeed = -1;
        pauseRampTicks = 0;
        stopRunningFrameTicks = 0;
        lastCommandSpeed = commandSpeed;
        lastCommandIncline = requestedIncline;
        emit tapeStarted();
    }

    bool stopRequestedThisTick = false;
    if (requestStop != -1) {
        const bool pauseRequested = requestPause != -1;
        const bool emergencyStopRequested = requestEmergencyStop;
        qDebug() << "Sportstech F75 STOP"
                 << (emergencyStopRequested ? "emergency" : (pauseRequested ? "pause" : "stop"));
        if (emergencyStopRequested) {
            // Emergency stop is immediate: do not enter the normal A0 ramp and
            // do not allow the next periodic keep-alive to restart the belt.
            sendCommand(kCommandStop, 0, 0);
            pauseRampPending = false;
            stopRampPending = false;
            stopRunningFramePending = false;
            pauseRampProtocolSpeed = -1;
        } else if (pauseRequested) {
            // The vendor pauses by ramping the A0 speed field down by one
            // deci-km/h every 100 ms. It does not send FB 00 at the start of
            // this ramp; that command is reserved for the final Stop action.
            pauseRampProtocolSpeed = qBound(0, qRound(lastCommandSpeed * kSpeedProtocolScale), 255);
            pauseRampIncline = qBound(0, lastCommandIncline, 255);
            pauseRampTicks = 0;
            pauseRampPending = true;
            stopRampPending = false;
            stopRunningFramePending = false;
        } else {
            // A normal F75 stop uses the same smooth A0 speed ramp as pause.
            // Keep the final FB 00 command until the belt has reached zero.
            pauseRampProtocolSpeed = qBound(0, qRound(lastCommandSpeed * kSpeedProtocolScale), 255);
            pauseRampIncline = qBound(0, lastCommandIncline, 255);
            pauseRampTicks = 0;
            pauseRampPending = true;
            stopRampPending = true;
            stopRunningFramePending = false;
        }
        requestStop = -1;
        requestPause = -1;
        requestEmergencyStop = false;
        commandActive = false;
        startCountdownValue = -1;
        startCountdownTicks = 0;
        runningCommandTicks = 0;
        runningBurstFrames = 0;
        lastCommandSpeed = -1.0;
        lastCommandIncline = -100;
    }

    if (stopRunningFramePending && !stopRequestedThisTick && ++stopRunningFrameTicks >= 1) {
        sendRunningCommand(0, 0, true);
        stopRunningFramePending = false;
        stopRunningFrameTicks = 0;
    }

    if (pauseRampPending) {
        if (pauseRampProtocolSpeed > 0) {
            --pauseRampProtocolSpeed;
            if (pauseRampProtocolSpeed == 0) {
                // The vendor marks the paused state with incline=0xFF after
                // the speed ramp reaches zero.
                sendRunningProtocolCommand(0, 0xFF, true);
                if (stopRampPending) {
                    sendCommand(kCommandStop, 0, 0);
                    stopRampPending = false;
                    pauseRampPending = false;
                }
            } else {
                sendRunningProtocolCommand(pauseRampProtocolSpeed, pauseRampIncline, true);
            }
            pauseRampTicks = 0;
        } else if (stopRampPending) {
            sendRunningProtocolCommand(0, 0xFF, true);
            sendCommand(kCommandStop, 0, 0);
            stopRampPending = false;
            pauseRampPending = false;
            pauseRampTicks = 0;
        } else if (++pauseRampTicks >= kTimerTicksPerSecond) {
            sendRunningProtocolCommand(0, 0xFF, true);
            pauseRampTicks = 0;
        }
    }

    // Do not send A0 during the countdown. The vendor emits A2 02, A2 01 and
    // A2 00 at roughly one-second intervals before the first running frame.
    if (!commandActive && startCountdownValue >= 0) {
        if (++startCountdownTicks >= kTimerTicksPerSecond) {
            sendCommand(kCommandStart, 0, startCountdownValue);
            startCountdownTicks = 0;
            if (startCountdownValue == 0) {
                startCountdownValue = -1;
                commandActive = true;
                runningCommandTicks = 0;
                runningBurstFrames = kInitialRunningFrames;
                qDebug() << "Sportstech F75 countdown complete; starting A0 running frames";
            } else {
                --startCountdownValue;
            }
        }
    }

    bool runningFrameSent = false;
    if (commandActive && (commandSpeed != lastCommandSpeed || requestedIncline != lastCommandIncline)) {
        qDebug() << "Sportstech F75 RUN speed raw" << rawRequestedSpeed << "requested" << requestedSpeed
                 << "command" << commandSpeed << "incline" << requestedIncline;
        sendRunningCommand(commandSpeed, requestedIncline);
        runningCommandTicks = 0;
        runningBurstFrames = 0;
        lastCommandSpeed = commandSpeed;
        lastCommandIncline = requestedIncline;
        runningFrameSent = true;
    }

    // The vendor sends A0 every ~100 ms for the first ten frames, then every
    // ~1 s. This cadence is part of the start/run contract for this console.
    if (commandActive && !runningFrameSent) {
        if (runningBurstFrames > 0) {
            sendRunningCommand(commandSpeed, requestedIncline);
            --runningBurstFrames;
            runningCommandTicks = 0;
        } else if (++runningCommandTicks >= kTimerTicksPerSecond) {
            sendRunningCommand(commandSpeed, requestedIncline);
            runningCommandTicks = 0;
        }
    }

    // Idle (no countdown, no run, no pause or stop ramp): the vendor app sends
    // FB 00 once a second in this state (ControlerService, status 10), and the
    // console may need it before it reports the physical Start.
    const bool idle = !commandActive && startCountdownValue < 0 && !pauseRampPending && !stopRampPending;
    if (idle) {
        if (++idleCommandTicks >= kTimerTicksPerSecond) {
            sendCommand(kCommandStop, 0, 0);
            idleCommandTicks = 0;
        }
    } else {
        idleCommandTicks = 0;
    }

    publishCommandedMetrics(commandActive ? commandSpeed : 0, commandActive ? requestedIncline : 0);
    updateDistanceAndCalories(weight);
}
