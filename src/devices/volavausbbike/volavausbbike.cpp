#include "volavausbbike.h"
#include "volavapower.h"
#ifndef Q_OS_IOS
#include "virtualdevices/virtualbike.h"
#include "keepawakehelper.h"
#include <QSettings>
#include <QMetaObject>
#include <QDebug>
#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#include <QAndroidJniEnvironment>
#include <QtAndroid>
#elif defined(Q_OS_WIN)
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

volavausbbike::volavausbbike(const QString &port, bool noHeartService, int8_t bikeResistanceOffset,
                             double bikeResistanceGain) : port(port) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    QSettings settings;
    filter.configure(settings.value(QZSettings::volava_usb_adc_low_resistance,
                                    QZSettings::default_volava_usb_adc_low_resistance).toInt(),
                     settings.value(QZSettings::volava_usb_adc_high_resistance,
                                    QZSettings::default_volava_usb_adc_high_resistance).toInt());
    if (settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool()) {
        auto *v = new virtualbike(this, true, noHeartService, bikeResistanceOffset, bikeResistanceGain);
        connect(v, &virtualbike::changeInclination, this, &volavausbbike::changeInclination);
        setVirtualDevice(v, VIRTUAL_DEVICE_MODE::PRIMARY);
    }
    connect(&refresh, &QTimer::timeout, this, &volavausbbike::update);
    refresh.start(200);
}

volavausbbike::~volavausbbike() {
    if (reader) {
        reader->requestInterruption();
        reader->wait();
        delete reader;
    }
}

void volavausbbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    Q_UNUSED(device);
    if (!reader) {
        emit debug(QStringLiteral("Volava USB: launching serial reader on %1 at 19200 baud").arg(port));
        // QThread::create is not available in the Android Qt build.
        class SerialReaderThread final : public QThread {
        public:
            explicit SerialReaderThread(volavausbbike *bike) : bike(bike) {}
        protected:
            void run() override { bike->readSerial(); }
        private:
            volavausbbike *bike;
        };
        reader = new SerialReaderThread(this);
        reader->start();
    }
}

void volavausbbike::readSerial() {
    auto deliver = [this](const QByteArray &chunk) {
        QMetaObject::invokeMethod(this, [this, chunk] { receive(chunk); }, Qt::QueuedConnection);
    };
    auto interrupted = [] { return QThread::currentThread()->isInterruptionRequested(); };
    while (!interrupted()) {
#ifdef Q_OS_ANDROID
        qDebug() << "Volava USB: requesting Android serial open" << port;
        const bool opened = QAndroidJniObject::callStaticMethod<jboolean>(
            "org/cagnulen/qdomyoszwift/Usbserial", "openVolava", "(Landroid/content/Context;ILjava/lang/String;)Z",
            QtAndroid::androidContext().object(), jint(19200), QAndroidJniObject::fromString(port).object<jstring>());
        qDebug() << "Volava USB: Android serial open result" << opened;
        if (opened) {
            QAndroidJniEnvironment env;
            QElapsedTimer idle;
            idle.start();
            while (!interrupted() && idle.elapsed() < 5000) {
                QAndroidJniObject array = QAndroidJniObject::callStaticObjectMethod(
                    "org/cagnulen/qdomyoszwift/Usbserial", "read", "()[B");
                const jint size = QAndroidJniObject::callStaticMethod<jint>(
                    "org/cagnulen/qdomyoszwift/Usbserial", "readLen", "()I");
                auto data = array.object<jbyteArray>();
                if (data && size > 0 && size <= env->GetArrayLength(data)) {
                    QByteArray chunk(size, '\0');
                    env->GetByteArrayRegion(data, 0, size, reinterpret_cast<jbyte *>(chunk.data()));
                    deliver(chunk);
                    idle.restart();
                } else {
                    QThread::msleep(50);
                }
            }
            qDebug() << "Volava USB: closing Android serial port (interrupted or telemetry timeout)";
            QAndroidJniObject::callStaticMethod<jboolean>("org/cagnulen/qdomyoszwift/Usbserial", "close", "()Z");
        }
#elif defined(Q_OS_WIN)
        QString name = port;
        if (name.startsWith("COM", Qt::CaseInsensitive))
            name.prepend(QStringLiteral("\\\\.\\"));
        HANDLE handle = CreateFileW(reinterpret_cast<LPCWSTR>(name.utf16()), GENERIC_READ | GENERIC_WRITE, 0,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            DCB dcb = {};
            dcb.DCBlength = sizeof(dcb);
            COMMTIMEOUTS timeouts = {};
            timeouts.ReadIntervalTimeout = MAXDWORD;
            if (GetCommState(handle, &dcb)) {
                dcb.BaudRate = CBR_19200; dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
                dcb.fBinary = TRUE; dcb.fParity = FALSE; dcb.fOutxCtsFlow = FALSE; dcb.fOutxDsrFlow = FALSE;
                dcb.fOutX = FALSE; dcb.fInX = FALSE; dcb.fDsrSensitivity = FALSE;
                dcb.fDtrControl = DTR_CONTROL_DISABLE; dcb.fRtsControl = RTS_CONTROL_DISABLE;
                if (SetCommState(handle, &dcb) && SetCommTimeouts(handle, &timeouts)) {
                    char buffer[512];
                    DWORD size = 0;
                    while (!interrupted() && ReadFile(handle, buffer, sizeof(buffer), &size, nullptr)) {
                        if (size) deliver(QByteArray(buffer, int(size)));
                        else QThread::msleep(20);
                    }
                }
            }
            CloseHandle(handle);
        }
#else
        int fd = ::open(port.toLocal8Bit().constData(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd >= 0) {
            termios config = {};
            if (tcgetattr(fd, &config) == 0) {
                cfmakeraw(&config);
                cfsetispeed(&config, B19200); cfsetospeed(&config, B19200);
                config.c_cflag |= CLOCAL | CREAD;
                config.c_cflag &= ~(PARENB | CSTOPB | CSIZE);
                config.c_cflag |= CS8;
#ifdef CRTSCTS
                config.c_cflag &= ~CRTSCTS;
#endif
                if (tcsetattr(fd, TCSANOW, &config) == 0) {
                    char buffer[512];
                    while (!interrupted()) {
                        const auto size = ::read(fd, buffer, sizeof(buffer));
                        if (size > 0) deliver(QByteArray(buffer, int(size)));
                        else if (size < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) break;
                        else QThread::msleep(20);
                    }
                }
            }
            ::close(fd);
        }
#endif
        for (int i = 0; i < 20 && !interrupted(); ++i)
            QThread::msleep(100);
    }
}

void volavausbbike::receive(const QByteArray &data) {
    for (const auto &p : parser.feed(data)) {
        const qint64 elapsed = lastPacket.isValid() ? lastPacket.restart() : 0;
        if (!lastPacket.isValid()) lastPacket.start();
        const bool wasOnline = online;
        online = true;
        if (p.cadence == 0) {
            cadenceFilter.reset();
            Cadence = 0;
        } else {
            Cadence = qRound(cadenceFilter.add(p.cadence));
        }
        const double resistance = filter.add(p.adc);
        Resistance = qRound(resistance);
        m_pelotonResistance = Resistance.value();
        // The original power lookup uses raw RPM and filtered resistance.
        QSettings settings;
        if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                .toString().startsWith(QLatin1String("Disabled")))
            m_watt = VolavaUSB::estimatePower(p.cadence, resistance);
        // Keep the existing QZ cadence-based speed estimate.
        Speed = Cadence.value() * 0.38;
        if (wasOnline && elapsed > 0 && elapsed < 3000) {
            Distance += Speed.value() * elapsed / 3600000.0;
            crankFraction += Cadence.value() * elapsed / 60000.0;
            while (crankFraction >= 1.0 && Cadence.value() > 0) {
                ++CrankRevs;
                LastCrankEventTime += uint16_t(61440.0 / Cadence.value());
                crankFraction -= 1.0;
            }
        }
        emit debug(QStringLiteral("Volava USB ADC %1 resistance %2 cadence %3 revolutions %4 power %5")
                       .arg(p.adc).arg(Resistance.value()).arg(p.cadence).arg(p.revolutions).arg(watts()));
        if (!wasOnline) emit connectedAndDiscovered();
    }
}

void volavausbbike::update() {
    if (online && lastPacket.elapsed() > 3000) {
        online = false;
        Cadence = 0;
        Speed = 0;
        m_watt = 0;
        filter.reset();
        cadenceFilter.reset();
        parser = VolavaUSB::Parser();
        crankFraction = 0;
    }
    if (online) {
        QSettings settings;
#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = uint8_t(KeepAwakeHelper::heart());
        else
#endif
        if (settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name)
                .toString().startsWith(QLatin1String("Disabled")))
            update_hr_from_external();
        update_metrics(false, watts());
    }
    requestResistance = -1;
    requestPower = -1;
    requestInclination = -100;
    if (requestStart != -1) { requestStart = -1; emit bikeStarted(); }
    requestStop = -1;
}

bool volavausbbike::connected() { return online; }
uint16_t volavausbbike::watts() { return online && Cadence.value() > 0 ? uint16_t(m_watt.value()) : 0; }
#endif
