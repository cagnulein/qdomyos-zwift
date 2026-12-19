/*
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc., 51
 * Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#include "KettlerUSB.h"

#include <string>

#ifdef Q_OS_ANDROID
#include <QtAndroid>
#endif

/* ----------------------------------------------------------------------
 * CONSTRUCTOR/DESTRUCTOR
 * ---------------------------------------------------------------------- */
KettlerUSB::KettlerUSB(QObject *parent, QString devname, int baudrate) : QThread(parent) {
    devicePower = deviceHeartRate = deviceCadence = deviceSpeed = deviceDistance = 0.00;
    targetPower = DEFAULT_POWER;
    writePower = false;
    setDevice(devname);
    deviceStatus = 0;
    this->parent = parent;
    this->baudrate = baudrate;
}

KettlerUSB::~KettlerUSB() {}

/* ----------------------------------------------------------------------
 * SET
 * ---------------------------------------------------------------------- */
void KettlerUSB::setDevice(QString devname) {
    deviceFilename = devname;
}

void KettlerUSB::setPower(double power) {
    pvars.lock();
    if (power < 0)
        power = 0;
    this->targetPower = power;
    this->writePower = true;
    pvars.unlock();
}

/* ----------------------------------------------------------------------
 * GET
 * ---------------------------------------------------------------------- */
void KettlerUSB::getTelemetry(double &power, double &heartrate, double &cadence,
                              double &speed, double &distance, int &status) {
    pvars.lock();
    power = devicePower;
    heartrate = deviceHeartRate;
    cadence = deviceCadence;
    speed = deviceSpeed;
    distance = deviceDistance;
    status = deviceStatus;
    pvars.unlock();
}

/* ----------------------------------------------------------------------
 * PROTOCOL FUNCTIONS
 * ---------------------------------------------------------------------- */

void KettlerUSB::initSequence() {
    // Kettler initialization sequence from kettlerUSB2BLE
    // Commands: VE, ID, VE, KI, CA, RS, CM, SP1
    QStringList initCommands = {"VE", "ID", "VE", "KI", "CA", "RS", "CM", "SP1"};

#ifdef WIN32
    qDebug() << "Kettler Windows serial initialization started";
#endif
    for (const QString &cmd : initCommands) {
#ifdef WIN32
        const int written = sendCommand(cmd);
        if (written < 0)
            qWarning() << "Kettler Windows initialization command failed:" << cmd;
#else
        sendCommand(cmd);
#endif
        KettlerSleeper::msleep(150); // 150ms between commands
    }
#ifdef WIN32
    qDebug() << "Kettler Windows serial initialization commands completed";
#endif
}

void KettlerUSB::parseStatusResponse(const QString &response) {
    // Status response format (tab-separated):
    // HR RPM Speed Distance Power Energy Time CurrentPower
    // Example: 101\t047\t074\t002\t025\t0312\t01:12\t025

    // Ignore non-status responses (ACK, ERROR, etc.)
    if (response == "ACK" || response == "ERROR" || response.length() < 10) {
        qDebug() << "  Skipping non-status response:" << response;
        return;
    }

    QStringList fields = response.split('\t');
    if (fields.size() >= 8) {
        // Additional validation: check if fields contain numeric data
        bool validData = true;
        for (int i = 0; i < 8; i++) {
            if (i != 6) { // Skip time field (format HH:MM)
                bool ok;
                fields[i].toDouble(&ok);
                if (!ok && i != 3 && i != 5) { // Distance and Energy can be non-numeric sometimes
                    validData = false;
                    break;
                }
            }
        }

        if (validData) {
            pvars.lock();
            deviceHeartRate = fields[0].toDouble();
            deviceCadence = fields[1].toDouble();
            deviceSpeed = fields[2].toDouble() * 0.1; // Speed is in 0.1 km/h
            deviceDistance = fields[3].toDouble() * 100; // Distance is in 100m units
            devicePower = fields[7].toDouble(); // CurrentPower (last field)
            pvars.unlock();

            qDebug() << "Kettler Status: HR=" << deviceHeartRate
                     << " RPM=" << deviceCadence
                     << " Speed=" << deviceSpeed
                     << " Dist=" << deviceDistance
                     << " Power=" << devicePower;
        } else {
            qDebug() << "  Invalid status data (non-numeric fields):" << response;
        }
    } else {
        qDebug() << "  Invalid status format (expected 8 fields, got" << fields.size() << "):" << response;
    }
}

/* ----------------------------------------------------------------------
 * EXECUTIVE FUNCTIONS
 * ---------------------------------------------------------------------- */
int KettlerUSB::start() {
    QThread::start();
    return 0;
}

int KettlerUSB::restart() {
    int status;
    pvars.lock();
    status = this->deviceStatus;
    pvars.unlock();

    if (status & KETTLER_RUNNING && status & KETTLER_PAUSED) {
        status &= ~KETTLER_PAUSED;
        pvars.lock();
        this->deviceStatus = status;
        pvars.unlock();
        return 0;
    }
    return 2;
}

int KettlerUSB::stop() {
    pvars.lock();
    deviceStatus = 0;
    pvars.unlock();
    return 0;
}

int KettlerUSB::pause() {
    int status;
    pvars.lock();
    status = this->deviceStatus;
    pvars.unlock();

    if (status & KETTLER_PAUSED)
        return 2;
    else if (!(status & KETTLER_RUNNING))
        return 4;
    else {
        status |= KETTLER_PAUSED;
        pvars.lock();
        this->deviceStatus = status;
        pvars.unlock();
        return 0;
    }
}

int KettlerUSB::quit(int code) {
    exit(code);
    return 0;
}

/* ----------------------------------------------------------------------
 * THREADED CODE - MAIN RUN LOOP
 * ---------------------------------------------------------------------- */
void KettlerUSB::run() {
    int curstatus;
    double curPower = targetPower;
    bool curWritePower = false;
    bool isDeviceOpen = false;

    // Initialize
    pvars.lock();
    this->deviceStatus = KETTLER_RUNNING;
    this->devicePower = 0;
    this->deviceHeartRate = 0;
    this->deviceCadence = 0;
    this->deviceSpeed = 0;
    this->deviceDistance = 0;
    pvars.unlock();

    // Open the device
    if (const int openError = openPort()) {
        qWarning() << "Kettler serial port open failed:" << deviceFilename << "error:" << openError;
        pvars.lock();
        deviceStatus = 0;
        pvars.unlock();
#ifdef WIN32
        qDebug() << "Kettler Windows serial worker stopped before initialization";
#endif
        quit(2);
        return;
    } else {
        isDeviceOpen = true;
    }

    // Send initialization sequence
    initSequence();

    // Flush buffer after init to clear any leftover responses
    KettlerSleeper::msleep(500);
    flushSerialBuffer();

    // Wait 3 seconds before first poll (as per kettlerUSB2BLE)
    KettlerSleeper::msleep(3000);

    while (1) {
        if (isDeviceOpen) {
            // Check if we need to write power
            pvars.lock();
            curWritePower = this->writePower;
            curPower = this->targetPower;
            pvars.unlock();

            if (curWritePower) {
                // Send power command
                QString powerCmd = QString("PW%1").arg((int)curPower);
                sendCommand(powerCmd);

                pvars.lock();
                this->writePower = false;
                pvars.unlock();

                // Read and discard response (usually ACK or a number)
                KettlerSleeper::msleep(150);
                QString pwResponse = readResponse();
                if (!pwResponse.isEmpty()) {
                    qDebug() << "  PW response (discarded):" << pwResponse;
                }

                // Immediately send ST to get fresh status
                sendCommand("ST");
                QString response = readResponse();
                if (!response.isEmpty()) {
                    parseStatusResponse(response);
                }
            } else {
                // Normal status poll
                sendCommand("ST");
                QString response = readResponse();
                if (!response.isEmpty()) {
                    parseStatusResponse(response);
                }
            }

            // Reduced polling interval from 2000ms to 500ms for faster response
            KettlerSleeper::msleep(500);
        }

        // Check status
        pvars.lock();
        curstatus = this->deviceStatus;
        pvars.unlock();

        if (!(curstatus & KETTLER_RUNNING)) {
            closePort();
            quit(0);
            return;
        }

        if ((curstatus & KETTLER_PAUSED) && isDeviceOpen) {
            closePort();
            isDeviceOpen = false;
        } else if (!(curstatus & KETTLER_PAUSED) && (curstatus & KETTLER_RUNNING) && !isDeviceOpen) {
            if (openPort()) {
                quit(2);
                return;
            }
            isDeviceOpen = true;
            initSequence();
            KettlerSleeper::msleep(3000);
        }
    }
}

void KettlerSleeper::msleep(unsigned long msecs) {
    QThread::msleep(msecs);
}

/* ----------------------------------------------------------------------
 * LOW LEVEL DEVICE IO ROUTINES
 * ---------------------------------------------------------------------- */

int KettlerUSB::sendCommand(const QString &command) {
    QString fullCommand = command + "\r\n";
    QByteArray data = fullCommand.toLatin1();
    return rawWrite(data.constData(), data.size());
}

QString KettlerUSB::readResponse() {
    QString response = rawRead();
    return response.trimmed();
}

int KettlerUSB::closePort() {
#ifdef WIN32
    if (devicePort == INVALID_HANDLE_VALUE)
        return 0;
    const BOOL closed = CloseHandle(devicePort);
    const DWORD error = closed ? ERROR_SUCCESS : GetLastError();
    devicePort = INVALID_HANDLE_VALUE;
    if (closed)
        qDebug() << "Kettler Windows serial closed:" << deviceFilename;
    else
        qWarning() << "Kettler CloseHandle failed:" << deviceFilename << "Win32 error:" << error;
    return closed ? 0 : -1;
#else
    tcflush(devicePort, TCIOFLUSH);
    return close(devicePort);
#endif
}

int KettlerUSB::openPort() {
#ifdef Q_OS_ANDROID
    // Call Java Usbserial with configured baud rate for Kettler
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Usbserial", "open",
                                              "(Landroid/content/Context;I)V",
                                              QtAndroid::androidContext().object(),
                                              baudrate);
#elif !defined(WIN32)
    // LINUX AND MAC USES TERMIO / IOCTL / STDIO

#if defined(Q_OS_MACX)
    int ldisc = TTYDISC;
#else
    int ldisc = N_TTY;
#endif

    if ((devicePort = open(deviceFilename.toLatin1(), O_RDWR | O_NOCTTY | O_NONBLOCK)) == -1)
        return errno;

    tcflush(devicePort, TCIOFLUSH);

    if (ioctl(devicePort, TIOCSETD, &ldisc) == -1)
        return errno;

    tcgetattr(devicePort, &deviceSettings);

    cfmakeraw(&deviceSettings);
    // Convert int baudrate to speed_t constant
    speed_t speed;
    switch (baudrate) {
        case 57600: speed = B57600; break;
        case 9600:
        default: speed = B9600; break;
    }
    cfsetspeed(&deviceSettings, speed);

    deviceSettings.c_iflag &=
        ~(IGNBRK | BRKINT | ICRNL | INLCR | PARMRK | INPCK | ICANON | ISTRIP | IXON | IXOFF | IXANY);
    deviceSettings.c_iflag |= IGNPAR;
    deviceSettings.c_cflag &= (~CSIZE & ~CSTOPB);
    deviceSettings.c_oflag = 0;

#if defined(Q_OS_MACX)
    deviceSettings.c_cflag &= (~CCTS_OFLOW & ~CRTS_IFLOW);
    deviceSettings.c_cflag |= (CS8 | CLOCAL | CREAD | HUPCL);
#else
    deviceSettings.c_cflag &= (~CRTSCTS);
    deviceSettings.c_cflag |= (CS8 | CLOCAL | CREAD | HUPCL);
#endif
    deviceSettings.c_lflag = 0;
    deviceSettings.c_cc[VMIN] = 0;
    deviceSettings.c_cc[VTIME] = 10; // 1 second timeout

    if (tcsetattr(devicePort, TCSANOW, &deviceSettings) == -1)
        return errno;
    tcgetattr(devicePort, &deviceSettings);

    tcflush(devicePort, TCIOFLUSH);
#else
    // Use a canonical Win32 device path for every numbered COM port.
    QString portSpec = deviceFilename.trimmed();
    if (portSpec.isEmpty()) {
        qWarning() << "Kettler serial port is not configured";
        return -1;
    }

    const QString devicePrefix = QStringLiteral("\\\\.\\");
    const QString portName = portSpec.startsWith(devicePrefix) ? portSpec.mid(devicePrefix.size()) : portSpec;
    if (portName.startsWith(QStringLiteral("COM"), Qt::CaseInsensitive)) {
        bool validPortNumber = false;
        const int portNumber = portName.mid(3).toInt(&validPortNumber);
        if (!validPortNumber || portNumber < 1) {
            qWarning() << "Kettler invalid Windows COM port:" << deviceFilename;
            return -1;
        }
        const QString dosName = QStringLiteral("COM%1").arg(portNumber);
        portSpec = devicePrefix + dosName;
        const std::wstring wideDosName = dosName.toStdWString();
        wchar_t target[1024] = {};
        const DWORD mappingLength = QueryDosDeviceW(wideDosName.c_str(), target, DWORD(sizeof(target) / sizeof(target[0])));
        const DWORD mappingError = mappingLength ? ERROR_SUCCESS : GetLastError();
        if (mappingLength)
            qDebug() << "Kettler Windows COM mapping present:" << dosName;
        else
            qWarning() << "Kettler QueryDosDeviceW failed:" << dosName << "Win32 error:" << mappingError;
    }

    const std::wstring widePortSpec = portSpec.toStdWString();
    qDebug() << "Kettler CreateFileW starting:" << "configured:" << deviceFilename << "path:" << portSpec
             << "requested baud:" << baudrate << "PID:" << GetCurrentProcessId() << "exclusive read/write";
    devicePort = CreateFileW(widePortSpec.c_str(), GENERIC_READ | GENERIC_WRITE,
                             0, nullptr, OPEN_EXISTING, 0, nullptr);
    const DWORD openError = devicePort == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
    if (devicePort == INVALID_HANDLE_VALUE) {
        qWarning() << "Kettler CreateFileW failed:" << portSpec << "Win32 error:" << openError;
        return -1;
    }
    qDebug() << "Kettler CreateFileW succeeded:" << portSpec;

    deviceSettings = {};
    deviceSettings.DCBlength = sizeof(deviceSettings);
    if (!GetCommState(devicePort, &deviceSettings)) {
        const DWORD error = GetLastError();
        qWarning() << "Kettler GetCommState failed:" << portSpec << "Win32 error:" << error;
        closePort();
        return -1;
    }
    qDebug() << "Kettler GetCommState succeeded:" << "previous baud:" << deviceSettings.BaudRate;

    // Preserve the configurable 9600/57600 baud modes; use 8N1 without flow control.
    switch (baudrate) {
        case 57600: deviceSettings.BaudRate = CBR_57600; break;
        case 9600:
        default: deviceSettings.BaudRate = CBR_9600; break;
    }
    deviceSettings.Parity = NOPARITY;
    deviceSettings.fParity = FALSE;
    deviceSettings.ByteSize = 8;
    deviceSettings.StopBits = ONESTOPBIT;
    deviceSettings.fBinary = TRUE;
    deviceSettings.fOutX = FALSE;
    deviceSettings.fInX = FALSE;
    deviceSettings.fOutxCtsFlow = FALSE;
    deviceSettings.fOutxDsrFlow = FALSE;
    deviceSettings.fDsrSensitivity = FALSE;
    deviceSettings.fRtsControl = RTS_CONTROL_ENABLE;
    deviceSettings.fDtrControl = DTR_CONTROL_ENABLE;

    if (!SetCommState(devicePort, &deviceSettings)) {
        const DWORD error = GetLastError();
        qWarning() << "Kettler SetCommState failed:" << portSpec << "Win32 error:" << error;
        closePort();
        return -1;
    }

    qDebug() << "Kettler SetCommState succeeded:" << "baud:" << deviceSettings.BaudRate
             << "8N1, no flow control, DTR and RTS enabled";

    // rawRead() already has a 500 ms line-assembly loop. ReadFile must
    // return available bytes immediately instead of waiting for a 256-byte
    // buffer (the old 2000 + 50 * 256 ms timeout could stall each poll).
    COMMTIMEOUTS timeouts = {};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutConstant = 0;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 2000;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    if (!SetCommTimeouts(devicePort, &timeouts)) {
        const DWORD error = GetLastError();
        qWarning() << "Kettler SetCommTimeouts failed:" << portSpec << "Win32 error:" << error;
        closePort();
        return -1;
    }

    qDebug() << "Kettler SetCommTimeouts succeeded: immediate read, 2000 ms write timeout";
    qDebug() << "Kettler Windows serial opened:" << portSpec << "baud:" << deviceSettings.BaudRate;
#endif

    return 0;
}

int KettlerUSB::rawWrite(const char *bytes, int size) {
    qDebug() << "Kettler TX:" << QByteArray(bytes, size);

    int rc = 0;

#ifdef Q_OS_ANDROID
    QAndroidJniEnvironment env;
    jbyteArray d = env->NewByteArray(size);
    jbyte *b = env->GetByteArrayElements(d, 0);
    for (int i = 0; i < size; i++)
        b[i] = bytes[i];
    env->SetByteArrayRegion(d, 0, size, b);
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/Usbserial", "write", "([B)V", d);
    rc = size;
#elif defined(WIN32)
    DWORD cBytes = 0;
    if (!WriteFile(devicePort, bytes, static_cast<DWORD>(size), &cBytes, nullptr)) {
        const DWORD error = GetLastError();
        qWarning() << "Kettler WriteFile failed:" << "requested bytes:" << size << "Win32 error:" << error;
        return -1;
    }
    if (cBytes != static_cast<DWORD>(size)) {
        qWarning() << "Kettler serial short write:" << cBytes << "of" << size;
        return -1;
    }
    return static_cast<int>(cBytes);
#else
    rc = write(devicePort, bytes, size);
    if (rc != -1)
        tcdrain(devicePort);
#endif

    return rc;
}

QString KettlerUSB::rawRead() {
    QString result;

#ifdef Q_OS_ANDROID
    QAndroidJniObject dd =
        QAndroidJniObject::callStaticObjectMethod("org/cagnulen/qdomyoszwift/Usbserial", "read", "()[B");
    jint len = QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/Usbserial", "readLen", "()I");

    if (len > 0) {
        QAndroidJniEnvironment env;
        jbyteArray d = dd.object<jbyteArray>();
        jbyte *b = env->GetByteArrayElements(d, 0);

        QByteArray data;
        for (int i = 0; i < len; i++) {
            data.append(b[i]);
        }

        rxBuffer.append(data);

        // Look for complete line (ends with \r\n)
        int lineEnd = rxBuffer.indexOf("\r\n");
        if (lineEnd >= 0) {
            result = QString::fromLatin1(rxBuffer.left(lineEnd));
            rxBuffer.remove(0, lineEnd + 2);
        }
    }
#else
    // A single read returns whatever the adapter has buffered: often the tail
    // of one answer and the start of the next. Parsing such a fragment shifted
    // every field by one (cadence read the speed, power the energy). Collect
    // bytes until a complete line is there (at most ~500 ms), then return the
    // newest complete line and keep any partial one for the next call.
#if defined(WIN32)
    DWORD receivedBytes = 0;
    bool readFailed = false;
#endif
    for (int waited = 0; waited <= 500; waited += 20) {
        char buffer[256];
#if defined(WIN32)
        DWORD cBytes = 0;
        if (!ReadFile(devicePort, buffer, sizeof(buffer), &cBytes, nullptr)) {
            const DWORD error = GetLastError();
            qWarning() << "Kettler ReadFile failed:" << "buffered bytes:" << rxBuffer.size()
                       << "Win32 error:" << error;
            readFailed = true;
            break;
        }
        receivedBytes += cBytes;
        if (cBytes > 0)
            rxBuffer.append(buffer, static_cast<int>(cBytes));
#else
        int rc = read(devicePort, buffer, sizeof(buffer));
        if (rc > 0)
            rxBuffer.append(buffer, rc);
#endif
        int lastEnd = rxBuffer.lastIndexOf("\r\n");
        if (lastEnd >= 0) {
            QByteArray lines = rxBuffer.left(lastEnd);
            int prevEnd = lines.lastIndexOf("\r\n");
            result = QString::fromLatin1(prevEnd >= 0 ? lines.mid(prevEnd + 2) : lines);
            rxBuffer.remove(0, lastEnd + 2);
            break;
        }
        KettlerSleeper::msleep(20);
    }
#if defined(WIN32)
    if (result.isEmpty() && !readFailed)
        qDebug() << "Kettler Windows serial response timeout:" << "bytes received:" << receivedBytes
                 << "partial bytes buffered:" << rxBuffer.size();
#endif
#endif

    if (!result.isEmpty()) {
        qDebug() << "Kettler RX:" << result;
    }

    return result;
}

void KettlerUSB::flushSerialBuffer() {
    qDebug() << "Flushing serial buffer...";
#ifdef Q_OS_ANDROID
    // Clear Android buffer
    rxBuffer.clear();
    // Read and discard any pending data
    QAndroidJniObject::callStaticObjectMethod("org/cagnulen/qdomyoszwift/Usbserial", "read", "()[B");
#elif defined(WIN32)
    rxBuffer.clear();
    if (!PurgeComm(devicePort, PURGE_RXCLEAR | PURGE_TXCLEAR)) {
        const DWORD error = GetLastError();
        qWarning() << "Kettler PurgeComm failed: Win32 error:" << error;
    } else {
        qDebug() << "Kettler Windows serial buffers cleared";
    }
#else
    rxBuffer.clear();
    tcflush(devicePort, TCIOFLUSH);
#endif
}

bool KettlerUSB::discover(QString filename) {
    if (filename.isEmpty())
        return false;

    setDevice(filename);

    if (openPort())
        return false;

    // Try sending VE command and see if we get a response
    sendCommand("VE");
    KettlerSleeper::msleep(500);
    QString response = readResponse();

    closePort();

    return !response.isEmpty();
}
