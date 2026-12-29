#include "serialport.h"

#ifdef Q_OS_ANDROID
#include <QElapsedTimer>
#endif

/* ----------------------------------------------------------------------
 * CONSTRUCTOR/DESTRUCTOR
 * ---------------------------------------------------------------------- */
Serialport::Serialport(QString deviceFilename, uint32_t baudRate) {
    setDevice(deviceFilename);
    this->baudRate = baudRate;
}

Serialport::~Serialport() {}

void Serialport::setTimeout(int timeout) { this->_timeout = timeout; }

void Serialport::setDevice(const QString &devname) {
    if (!devname.isEmpty()) {
        deviceFilename = devname;
    }
}

void Serialport::setEndChar(uint8_t endChar) { this->endChar = endChar; }

bool Serialport::isOpen() const {
#ifdef WIN32
    return (devicePort != INVALID_HANDLE_VALUE); // Checks if the Windows handle is valid
#elif defined(Q_OS_ANDROID)
    return androidPortOpen;
#else
    return (devicePort != -1); // Checks if the file descriptor is valid on Linux/macOS
#endif
}

int Serialport::closePort() {
#ifdef WIN32
    if (devicePort == INVALID_HANDLE_VALUE)
        return 0; // not open yet: CsafeRunnerThread::run() closes the port before it opens it for the first time
    const int rc = (int)!CloseHandle(devicePort);
    devicePort = INVALID_HANDLE_VALUE;
    return rc;
#elif defined(Q_OS_ANDROID)
    bufRX.clear();
    androidPortOpen = false;
    return QAndroidJniObject::callStaticMethod<jboolean>("org/cagnulen/qdomyoszwift/Usbserial", "close", "()Z") ? 0 : -1;
#else
    tcflush(devicePort, TCIOFLUSH); // Clear out the buffer
    return close(devicePort);
#endif
}

int Serialport::openPort() {
#ifdef Q_OS_ANDROID
    // CSAFE runs at 9600 baud (open(Context) would use 2400, the Computrainer default). A port name that starts with
    // /dev/ opens that local serial port, "auto" tries /dev/ttyS4 and /dev/ttyS0..3, any other name opens the first
    // USB serial adapter.
    bufRX.clear();
    androidPortOpen = QAndroidJniObject::callStaticMethod<jboolean>(
        "org/cagnulen/qdomyoszwift/Usbserial", "openCsafe", "(Landroid/content/Context;ILjava/lang/String;)Z",
        QtAndroid::androidContext().object(), static_cast<jint>(baudRate),
        QAndroidJniObject::fromString(deviceFilename).object<jstring>());
    if (!androidPortOpen)
        return -1;
#elif !defined(WIN32)

    // LINUX AND MAC USES TERMIO / IOCTL / STDIO

#if defined(Q_OS_MACX)
    int ldisc = TTYDISC;
#else
    int ldisc = N_TTY; // LINUX
#endif

    if ((devicePort = open(deviceFilename.toLatin1(), O_RDWR | O_NOCTTY | O_NONBLOCK)) == -1)
        return errno;

    tcflush(devicePort, TCIOFLUSH); // clear out the garbage

    if (ioctl(devicePort, TIOCSETD, &ldisc) == -1)
        return errno;

    // get current settings for the port
    tcgetattr(devicePort, &deviceSettings);

    // set raw mode i.e. ignbrk, brkint, parmrk, istrip, inlcr, igncr, icrnl, ixon
    //                   noopost, cs8, noecho, noechonl, noicanon, noisig, noiexn
    cfmakeraw(&deviceSettings);

    // set baud rate
    switch (baudRate) {
    case 2400:
        cfsetispeed(&deviceSettings, B2400);
        cfsetospeed(&deviceSettings, B2400);
        break;
    case 9600:
        cfsetispeed(&deviceSettings, B9600);
        cfsetospeed(&deviceSettings, B9600);
        break;
    case 19200:
        cfsetispeed(&deviceSettings, B19200);
        cfsetospeed(&deviceSettings, B19200);
        break;
    case 38400:
        cfsetispeed(&deviceSettings, B38400);
        cfsetospeed(&deviceSettings, B38400);
        break;
    case 57600:
        cfsetispeed(&deviceSettings, B57600);
        cfsetospeed(&deviceSettings, B57600);
        break;
    case 115200:
        cfsetispeed(&deviceSettings, B115200);
        cfsetospeed(&deviceSettings, B115200);
        break;
    default:
        qWarning("Invalid baud rate, defaulting to 9600");
        cfsetispeed(&deviceSettings, B9600);
        cfsetospeed(&deviceSettings, B9600);
        break;
    }

    // further attributes
    deviceSettings.c_iflag &=
        ~(IGNBRK | BRKINT | ICRNL | INLCR | PARMRK | INPCK | ICANON | ISTRIP | IXON | IXOFF | IXANY);
    deviceSettings.c_iflag |= IGNPAR;
    deviceSettings.c_cflag &= (~CSIZE & ~CSTOPB);
    deviceSettings.c_oflag = 0;

#if defined(Q_OS_MACX)
    deviceSettings.c_cflag &= (~CCTS_OFLOW & ~CRTS_IFLOW); // no hardware flow control
    deviceSettings.c_cflag |= (CS8 | CLOCAL | CREAD | HUPCL);
#else
    deviceSettings.c_cflag &= (~CRTSCTS); // no hardware flow control
    deviceSettings.c_cflag |= (CS8 | CLOCAL | CREAD | HUPCL);
#endif
    deviceSettings.c_lflag = 0;
    deviceSettings.c_cc[VSTART] = 0x11;
    deviceSettings.c_cc[VSTOP] = 0x13;
    deviceSettings.c_cc[VEOF] = 0x20;
    deviceSettings.c_cc[VMIN] = 0;
    deviceSettings.c_cc[VTIME] = 0;

    // set those attributes
    if (tcsetattr(devicePort, TCSANOW, &deviceSettings) == -1)
        return errno;
    tcgetattr(devicePort, &deviceSettings);

    tcflush(devicePort, TCIOFLUSH); // clear out the garbage
#else
    // WINDOWS USES SET/GETCOMMSTATE AND READ/WRITEFILE

    COMMTIMEOUTS timeouts; // timeout settings on serial ports

    // if deviceFilename references a port above COM9
    // then we need to open "\\.\COMX" not "COMX"
    QString portSpec;
    int portnum = deviceFilename.midRef(3).toString().toInt();
    if (portnum < 10)
        portSpec = deviceFilename;
    else
        portSpec = "\\\\.\\" + deviceFilename;
    wchar_t deviceFilenameW[32]; // \\.\COM32 needs 9 characters, 32 should be enough?
    MultiByteToWideChar(CP_ACP, 0, portSpec.toLatin1(), -1, (LPWSTR)deviceFilenameW, sizeof(deviceFilenameW));

    // win32 commport API
    devicePort = CreateFile(deviceFilenameW, GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_DELETE | FILE_SHARE_WRITE | FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);

    if (devicePort == INVALID_HANDLE_VALUE)
        return -1;

    if (GetCommState(devicePort, &deviceSettings) == false)
        return -1;

    switch (baudRate) {
    case 2400:
        deviceSettings.BaudRate = CBR_2400;
        break;
    case 9600:
        deviceSettings.BaudRate = CBR_9600;
        break;
    case 19200:
        deviceSettings.BaudRate = CBR_19200;
        break;
    case 38400: // 38400
        deviceSettings.BaudRate = CBR_38400;
        break;
    case 57600: // 57600
        deviceSettings.BaudRate = CBR_57600;
        break;
    case 115200: // 115200
        deviceSettings.BaudRate = CBR_115200;
        break;
    default:
        qWarning("Invalid baud rate, defaulting to 9600");
        deviceSettings.BaudRate = CBR_9600;
        break;
    }
    // so we've opened the comm port lets set it up for
    deviceSettings.fParity = NOPARITY;
    deviceSettings.ByteSize = 8;
    deviceSettings.StopBits = ONESTOPBIT;
    deviceSettings.XonChar = 11;
    deviceSettings.XoffChar = 13;
    deviceSettings.EofChar = 0x0;
    deviceSettings.ErrorChar = 0x0;
    deviceSettings.EvtChar = 0x0;
    deviceSettings.fBinary = true;
    deviceSettings.fOutX = 0;
    deviceSettings.fInX = 0;
    deviceSettings.XonLim = 0;
    deviceSettings.XoffLim = 0;
    deviceSettings.fRtsControl = RTS_CONTROL_ENABLE;
    deviceSettings.fDtrControl = DTR_CONTROL_ENABLE;
    deviceSettings.fOutxCtsFlow = FALSE; // TRUE;

    if (SetCommState(devicePort, &deviceSettings) == false) {
        closePort();
        return -1;
    }

    timeouts.ReadIntervalTimeout = 0;
    timeouts.ReadTotalTimeoutConstant = 1000;
    timeouts.ReadTotalTimeoutMultiplier = 50;
    timeouts.WriteTotalTimeoutConstant = 2000;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    SetCommTimeouts(devicePort, &timeouts);

#endif

    // success
    return 0;
}

int Serialport::dataAvailable() {
    if (!isOpen()) {
        return -1;
    }

#ifdef Q_OS_ANDROID
    // Usbserial cannot tell how many bytes are waiting (readLen() is the size of the last read), so only the bytes
    // that rawRead() kept for the next frame count
    return bufRX.count();
#elif defined(WIN32)
    COMSTAT cs;
    if (!ClearCommError(devicePort, NULL, &cs)) {
        return -1;
    }
    return static_cast<size_t>(cs.cbInQue);
#else
    int count = 0;
    if (-1 == ioctl(devicePort, FIONREAD, &count)) {
        return 0;
    } else {
        return static_cast<size_t>(count);
    }
#endif
}

int Serialport::rawWrite(uint8_t *bytes, int size) {
    qDebug() << "Writing data:" << QByteArray((const char *)bytes, size).toHex();
    int rc = 0;
    if (!isOpen()) {
        qDebug() << "Port not open";
        return -1;
    }

#ifdef Q_OS_ANDROID

    QAndroidJniEnvironment env;
    jbyteArray d = env->NewByteArray(size);
    if (!d)
        return -1;
    env->SetByteArrayRegion(d, 0, size, reinterpret_cast<const jbyte *>(bytes));
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Usbserial", "write", "([B)V", d);
    env->DeleteLocalRef(d); // the runner thread loops here forever, free the array right away (as KettlerUSB does)
#elif defined(WIN32)
    DWORD cBytes;
    rc = WriteFile(devicePort, bytes, size, &cBytes, NULL);
    if (!rc)
        return -1;
    return rc;

#else
    int ibytes;
    ioctl(devicePort, FIONREAD, &ibytes);

    // timeouts are less critical for writing, since vols are low
    rc = write(devicePort, bytes, size);

    // but it is good to avoid buffer overflow since the
    // computrainer microcontroller has almost no RAM
    if (rc != -1)
        tcdrain(devicePort); // wait till its gone.

    ioctl(devicePort, FIONREAD, &ibytes);
#endif

    return rc;
}

int Serialport::rawRead(uint8_t bytes[], int size, bool line) {
    int rc = 0;

#ifdef Q_OS_ANDROID

    int fullLen = 0;
    cleanFrame = false;

    // Similar to the Linux path below: stop at endChar in line mode, give up after _timeout ms for the whole call (a
    // USB read itself may wait up to 2 s more). A CSAFE answer is shorter than the buffer, so waiting for "size"
    // bytes would block this thread forever.
    // Bytes left over from the previous read come first.
    while (bufRX.count() && fullLen < size) {
        const uint8_t byte = static_cast<uint8_t>(bufRX.takeFirst());
        bytes[fullLen++] = byte;
        if (line && byte == endChar) {
            cleanFrame = true;
            return fullLen;
        }
    }

    QAndroidJniEnvironment env;
    QElapsedTimer timer;
    timer.start();
    while (fullLen < size && timer.elapsed() < _timeout) {
        QAndroidJniObject dd =
            QAndroidJniObject::callStaticObjectMethod("org/cagnulen/qdomyoszwift/Usbserial", "read", "()[B");
        jint len = QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/Usbserial", "readLen", "()I");
        jbyteArray d = dd.object<jbyteArray>();
        if (len <= 0 || !d) {
            QThread::msleep(50);
            continue;
        }

        jbyte *b = env->GetByteArrayElements(d, 0);
        if (!b)
            continue;
        qDebug() << len << QByteArray((const char *)b, len).toHex(' ');
        bool frameEnd = false;
        int i = 0;
        while (i < len && fullLen < size && !frameEnd) {
            const uint8_t byte = static_cast<uint8_t>(b[i++]);
            bytes[fullLen++] = byte;
            frameEnd = line && byte == endChar;
        }
        // whatever follows the frame is kept for the next call
        while (i < len) {
            bufRX.append(b[i++]);
        }
        env->ReleaseByteArrayElements(d, b, JNI_ABORT);

        if (frameEnd) {
            cleanFrame = true;
            return fullLen;
        }
    }

    return fullLen > 0 ? fullLen : -1;
#elif defined(WIN32)
    Q_UNUSED(size);
    // Readfile deals with timeouts and readyread issues
    DWORD cBytes;
    rc = ReadFile(devicePort, bytes, 7, &cBytes, NULL);
    if (rc)
        return (int)cBytes;
    else
        return (-1);

#else

    int timeout = 0, i = 0;
    uint8_t byte;

    // read one byte at a time sleeping when no data ready
    // until we timeout waiting then return error
    for (i = 0; i < size; i++) {
        timeout = 0;
        rc = 0;
        while (rc == 0 && timeout < _timeout) {
            rc = read(devicePort, &byte, 1);
            if (rc == -1)
                return -1;
            else if (rc == 0) {
                QThread::msleep(50); // sleep for 1/20th of a second
                // std::this_thread::sleep_for(std::chrono::milliseconds(50));
                timeout += 50;
            } else {
                bytes[i] = byte;
                if (line && endChar == byte) {
                    return i + 1;
                }
            }
        }
        if (timeout >= _timeout)
            return i > 0 ? i : -1;
    }

    qDebug() << i << QString::fromLocal8Bit((const char *)bytes, i);
    return i;

#endif
}
