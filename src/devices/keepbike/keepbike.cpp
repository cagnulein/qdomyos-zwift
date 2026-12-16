#include "keepbike.h"
#include "virtualdevices/virtualbike.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <chrono>
#include <math.h>

#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif

using namespace std::chrono_literals;


namespace {
uint16_t toUInt16LE(const QByteArray &packet, int offset) {
    return (static_cast<uint8_t>(packet.at(offset + 1)) << 8) | static_cast<uint8_t>(packet.at(offset));
}

bool readVarint(const QByteArray &packet, int &offset, quint32 &value) {
    value = 0;
    int shift = 0;
    while (offset < packet.size() && shift <= 28) {
        const uint8_t byte = static_cast<uint8_t>(packet.at(offset++));
        value |= static_cast<quint32>(byte & 0x7f) << shift;
        if ((byte & 0x80) == 0) {
            return true;
        }
        shift += 7;
    }
    return false;
}

void appendVarint(QByteArray &packet, quint32 value) {
    do {
        uint8_t byte = value & 0x7f;
        value >>= 7;
        if (value != 0) {
            byte |= 0x80;
        }
        packet.append(static_cast<char>(byte));
    } while (value != 0);
}

QByteArray toQByteArray(const KeepBikeProtocol::Bytes &bytes) {
    if (bytes.empty()) {
        return QByteArray();
    }
    return QByteArray(reinterpret_cast<const char *>(bytes.data()), static_cast<int>(bytes.size()));
}

KeepBikeProtocol::Bytes toProtocolBytes(const QByteArray &bytes) {
    if (bytes.isEmpty()) {
        return KeepBikeProtocol::Bytes();
    }
    const uint8_t *begin = reinterpret_cast<const uint8_t *>(bytes.constData());
    return KeepBikeProtocol::Bytes(begin, begin + bytes.size());
}
}

#ifdef Q_OS_IOS
extern quint8 QZ_EnableDiscoveryCharsAndDescripttors;
#endif

uint16_t keepbike::newProtocolCrc(const QByteArray &packet) {
    uint16_t crc = 0;
    for (const char rawByte : packet) {
        crc ^= static_cast<uint8_t>(rawByte) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1);
        }
    }
    return crc;
}

bool keepbike::isNewProtocolFrame(const QByteArray &packet) {
    if (packet.length() < 8 || static_cast<uint8_t>(packet.at(0)) != 0xa5 ||
        static_cast<uint8_t>(packet.at(1)) != 0xa5) {
        return false;
    }

    const uint16_t bodyLength = toUInt16LE(packet, 4);
    if (packet.length() != bodyLength + 8) {
        return false;
    }

    const uint16_t expectedCrc = toUInt16LE(packet, packet.length() - 2);
    return newProtocolCrc(packet.left(packet.length() - 2)) == expectedCrc;
}

QByteArray keepbike::buildNewProtocolFrame(uint16_t sequence, quint32 session, const QByteArray &payload,
                                           bool c1Mini) {
    const KeepBikeProtocol::Mode mode =
        c1Mini ? KeepBikeProtocol::Mode::C1Mini : KeepBikeProtocol::Mode::Legacy;
    return toQByteArray(KeepBikeProtocol::buildFrame(mode, sequence, session, toProtocolBytes(payload)));
}

QByteArray keepbike::buildNewProtocolResistancePayload(resistance_t resistance) {
    // 默认模式保持 master 的原版 106/7 + field 0x20 + 档位 × 1000 载荷。
    return toQByteArray(
        KeepBikeProtocol::buildResistancePayload(KeepBikeProtocol::Mode::Legacy, resistance));
}

QByteArray keepbike::buildNewProtocolC1MiniResistancePayload(resistance_t resistance) {
    // C1 Mini 官方 App 使用 106/6 + field 0x08 + 原始档位。
    return toQByteArray(
        KeepBikeProtocol::buildResistancePayload(KeepBikeProtocol::Mode::C1Mini, resistance));
}

keepbike::NewProtocolMetrics keepbike::parseNewProtocolMetricsFrame(const QByteArray &packet) {
    NewProtocolMetrics metrics;
    if (!isNewProtocolFrame(packet)) {
        return metrics;
    }

    const QByteArray body = packet.mid(6, toUInt16LE(packet, 4));
    if (body.length() < 20 || body.left(6) != QByteArray::fromHex("ef2332165545")) {
        return metrics;
    }

    const QByteArray payload = body.mid(12);
    const QByteArray metricsPrefix = QByteArray::fromHex("01b53130362f37ff");
    if (!payload.startsWith(metricsPrefix)) {
        return metrics;
    }

    const QByteArray protobuf = payload.mid(metricsPrefix.length());
    int offset = 0;
    while (offset < protobuf.length()) {
        quint32 key = 0;
        if (!readVarint(protobuf, offset, key)) {
            return NewProtocolMetrics();
        }

        const quint32 field = key >> 3;
        const quint32 wireType = key & 0x07;
        if (wireType != 0) {
            return NewProtocolMetrics();
        }

        quint32 value = 0;
        if (!readVarint(protobuf, offset, value)) {
            return NewProtocolMetrics();
        }

        switch (field) {
        case 1:
            metrics.timestamp = value;
            break;
        case 2:
            metrics.elapsed = static_cast<uint16_t>(value);
            break;
        case 5:
            metrics.resistance = static_cast<uint16_t>(value);
            break;
        case 6:
            metrics.cadence = static_cast<uint16_t>(value);
            break;
        case 7:
            metrics.watt = static_cast<uint16_t>(value);
            break;
        case 8:
            metrics.status = static_cast<uint16_t>(value);
            break;
        default:
            break;
        }
    }

    metrics.valid = metrics.timestamp != 0;
    return metrics;
}

resistance_t keepbike::parseNewProtocolResistanceFrame(const QByteArray &packet) {
    return parseNewProtocolResistanceFrame(packet, false);
}

resistance_t keepbike::parseNewProtocolResistanceFrame(const QByteArray &packet, bool c1Mini) {
    const KeepBikeProtocol::Mode mode =
        c1Mini ? KeepBikeProtocol::Mode::C1Mini : KeepBikeProtocol::Mode::Legacy;
    return static_cast<resistance_t>(KeepBikeProtocol::parseResistance(mode, toProtocolBytes(packet)));
}

keepbike::keepbike(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset,
                   double bikeResistanceGain) {
#ifdef Q_OS_IOS
    QZ_EnableDiscoveryCharsAndDescripttors = true;
#endif
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->bikeResistanceGain = bikeResistanceGain;
    this->bikeResistanceOffset = bikeResistanceOffset;
    QSettings settings;
    keepC1Mini = settings.value(QZSettings::keep_bike_c1_mini, QZSettings::default_keep_bike_c1_mini).toBool();
    protocolSession.setMode(keepC1Mini ? KeepBikeProtocol::Mode::C1Mini : KeepBikeProtocol::Mode::Legacy);
    max_resistance = static_cast<resistance_t>(KeepBikeProtocol::maxResistance(protocolSession.mode()));
    initDone = false;
    newProtocolInitTimer = new QTimer(this);
    newProtocolInitTimer->setSingleShot(true);
    newProtocolInitTimer->setInterval(160);
    connect(refresh, &QTimer::timeout, this, &keepbike::update);
    refresh->start(300ms);
}

bool keepbike::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                   bool wait_for_response, bool write_without_response) {
    if (!gattCommunicationChannelService || !m_control ||
        gattCommunicationChannelService->state() != QLowEnergyService::ServiceState::ServiceDiscovered ||
        m_control->state() == QLowEnergyController::UnconnectedState) {
        qDebug() << QStringLiteral("writeCharacteristic error because the connection is closed");
        return false;
    }

    if (!gattWriteCharacteristic.isValid()) {
        qDebug() << QStringLiteral("gattWriteCharacteristic is invalid");
        return false;
    }

    // 检查特征能力后选择写入模式；默认模式仍为 WriteWithResponse。
    QLowEnergyService::WriteMode writeMode = QLowEnergyService::WriteWithResponse;
    if (write_without_response) {
        if (gattWriteCharacteristic.properties() & QLowEnergyCharacteristic::WriteNoResponse) {
            writeMode = QLowEnergyService::WriteWithoutResponse;
        } else {
            qDebug() << QStringLiteral("Keep Bike write characteristic lacks WriteNoResponse; falling back to WriteWithResponse");
        }
    }

    QEventLoop loop;
    QTimer timeout;
    const bool waitForCompletion = writeMode == QLowEnergyService::WriteWithResponse;
    if (waitForCompletion) {
        // 保持默认模式的原有等待逻辑。
        if (wait_for_response) {
            connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, &loop,
                    &QEventLoop::quit);
            timeout.singleShot(300ms, &loop, &QEventLoop::quit);
        } else {
            connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, &loop,
                    &QEventLoop::quit);
            timeout.singleShot(300ms, &loop, &QEventLoop::quit);
        }
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    // WriteWithoutResponse 不会产生 characteristicWritten，发送后直接返回；初始化节拍由定时器控制。
    gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer, writeMode);

    if (!disable_log) {
        qDebug() << QStringLiteral(" >> ") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + info;
    }

    if (waitForCompletion) {
        loop.exec();
    }
    return true;
}

void keepbike::forceResistance(resistance_t requestResistance) {
    if (newProtocol) {
        if (!protocolSession.allowsOperationalCommands()) {
            qDebug() << QStringLiteral("Keep Bike initialization in progress, resistance command ignored");
            return;
        }
        requestResistance = static_cast<resistance_t>(
            KeepBikeProtocol::clampResistance(protocolSession.mode(), requestResistance));
        if (keepC1Mini) {
            writeNewProtocolCommand(buildNewProtocolC1MiniResistancePayload(requestResistance),
                                    QStringLiteral("Keep C1 Mini resistance"));
        } else {
            writeNewProtocolCommand(buildNewProtocolResistancePayload(requestResistance),
                                    QStringLiteral("new protocol resistance"));
        }
        return;
    }

    uint8_t up[] = {0x5b, 0x02, 0xf1, 0x02, 0x5d};
    uint8_t down[] = {0x5b, 0x02, 0xf1, 0x03, 0x5d};

    /*if (requestSpeed > Speed.value()) {
        if (requestSpeedState == IDLE)
            requestSpeedState = UP;
        else if (requestSpeedState == DOWN) {
            requestSpeedState = IDLE;
            this->requestSpeed = -1;
            return;
        }

    if (gattCustomService)
        writeCharacteristic(up, sizeof(up), QStringLiteral("speed up"), false, true);
} else if (requestSpeed < Speed.value()) {
    if (requestSpeedState == IDLE)
        requestSpeedState = DOWN;
    else if (requestSpeedState == UP) {
        requestSpeedState = IDLE;
        this->requestSpeed = -1;
        return;
    }
    if (gattCustomService)
        writeCharacteristic(down, sizeof(down), QStringLiteral("speed down"), false, true);
} else {
    this->requestSpeed = -1;
    requestSpeedState = IDLE;
}*/
    writeCharacteristic(up, sizeof(up), QStringLiteral("up"), false, true);
}

void keepbike::update() {

    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        if (newProtocolInitTimer) {
            newProtocolInitTimer->stop();
        }
        protocolSession.reset();
        initDone = false;
        emit disconnected();
        return;
    }

    if (initRequest) {
        initRequest = false;
        btinit();
    } else if (bluetoothDevice.isValid() && m_control->state() == QLowEnergyController::DiscoveredState &&
               gattCommunicationChannelService && gattWriteCharacteristic.isValid() &&
               gattNotifyCharacteristic.isValid() && initDone) {

        update_metrics(false, watts());

        // updating the treadmill console every second
        if (sec1Update++ == (1000 / refresh->interval())) {
            sec1Update = 0;
            if (newProtocol) {
                sendPollNewProtocol();
            } else {
                uint8_t noOpData[] = {0x01, 0x53, 0x23, 0x00, 0x00};
                writeCharacteristic(noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
            }
        } else {
        }

        if (requestResistance != -1) {
            if (requestResistance > max_resistance)
                requestResistance = max_resistance;
            else if (requestResistance <= 0)
                requestResistance = 1;

            if (requestResistance != currentResistance().value()) {
                qDebug() << QStringLiteral("writing resistance ") + QString::number(requestResistance);
                forceResistance(requestResistance);
            }
            requestResistance = -1;
        }
        if (requestStart != -1) {
            qDebug() << QStringLiteral("starting...");

            // btinit();

            requestStart = -1;
            emit bikeStarted();
        }
        if (requestStop != -1) {
            qDebug() << QStringLiteral("stopping...");
            // writeCharacteristic(initDataF0C800B8, sizeof(initDataF0C800B8), "stop tape");
            requestStop = -1;
        }
    }
}

void keepbike::serviceDiscovered(const QBluetoothUuid &gatt) {
    qDebug() << QStringLiteral("serviceDiscovered ") + gatt.toString();
}

resistance_t keepbike::pelotonToBikeResistance(int pelotonResistance) {
    for (resistance_t i = 1; i < max_resistance; i++) {
        if (bikeResistanceToPeloton(i) <= pelotonResistance && bikeResistanceToPeloton(i + 1) >= pelotonResistance) {
            return i;
        }
    }
    if (pelotonResistance < bikeResistanceToPeloton(1))
        return 1;
    else
        return max_resistance;
}

double keepbike::bikeResistanceToPeloton(double resistance) {
    // 0,0097x3 - 0,4972x2 + 10,126x - 37,08
    double p = ((pow(resistance, 3) * 0.0097) - (0.4972 * pow(resistance, 2)) + (10.126 * resistance) - 37.08);
    if (p < 0) {
        p = 0;
    }
    return p;
}

void keepbike::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    QDateTime now = QDateTime::currentDateTime();
    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    Q_UNUSED(characteristic);

    if (isNewProtocolFrame(newValue)) {
        newProtocol = true;
        handleNewProtocolFrame(newValue);
        return;
    }

    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    qDebug() << " << " + newValue.toHex(' ');

    lastPacket = newValue;

    if (newValue.length() != 20) {
        return;
    }

    // double distance = GetDistanceFromPacket(newValue);

    Resistance = ((uint8_t)newValue.at(14));
    emit resistanceRead(Resistance.value());
    m_pelotonResistance = bikeResistanceToPeloton(Resistance.value());

    qDebug() << QStringLiteral("Current resistance: ") + QString::number(Resistance.value());

    if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
            .toString()
            .startsWith(QStringLiteral("Disabled"))) {
        Cadence = ((uint8_t)newValue.at(16));
    }

    /*if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
        Speed = ((uint8_t)newValue.at(18));
    } else*/
    {
        Speed = metric::calculateSpeedFromPower(
            watts(), Inclination.value(), Speed.value(),
            fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
    }

    m_watt = GetWattFromPacket(newValue);

    if (watts())
        KCal +=
            ((((0.048 * ((double)watts()) + 1.19) *
               settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
              200.0) /
             (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                            now)))); //(( (0.048* Output in watts +1.19) * body weight in kg
                                                              //* 3.5) / 200 ) / 60
    Distance += ((Speed.value() / 3600000.0) *
                 ((double)lastRefreshCharacteristicChanged.msecsTo(now)));

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    lastRefreshCharacteristicChanged = now;

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        Heart = (uint8_t)KeepAwakeHelper::heart();
    } else
#endif
    {
        if (heartRateBeltName.startsWith(QLatin1String("Disabled"))) {
            update_hr_from_external();
        }
    }

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    bool cadence = settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
    bool ios_peloton_workaround =
        settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
    if (ios_peloton_workaround && cadence && h && firstStateChanged) {
        h->virtualbike_setCadence(currentCrankRevolutions(), lastCrankEventTime());
        h->virtualbike_setHeartRate((uint8_t)metrics_override_heartrate());
    }
#endif
#endif

    // these useless lines are needed to calculate the AVG resistance and AVG peloton resistance since
    // echelon just send the resistance values when it changes
    Resistance = Resistance.value();
    m_pelotonResistance = m_pelotonResistance.value();

    qDebug() << QStringLiteral("Current Local elapsed: ") + GetElapsedFromPacket(newValue).toString();
    qDebug() << QStringLiteral("Current Speed: ") + QString::number(Speed.value());
    qDebug() << QStringLiteral("Current Calculate Distance: ") + QString::number(Distance.value());
    qDebug() << QStringLiteral("Current Cadence: ") + QString::number(Cadence.value());
    // qDebug() << QStringLiteral("Current Distance: ") + QString::number(distance);
    qDebug() << QStringLiteral("Current CrankRevs: ") + QString::number(CrankRevs);
    qDebug() << QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime);
    qDebug() << QStringLiteral("Current Watt: ") + QString::number(watts());

    if (m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }
}

bool keepbike::handleNewProtocolFrame(const QByteArray &newValue) {
    const resistance_t resistance = parseNewProtocolResistanceFrame(newValue, keepC1Mini);
    if (resistance != -1) {
        lastPacket = newValue;
        Resistance = resistance;
        emit resistanceRead(Resistance.value());
        m_pelotonResistance = bikeResistanceToPeloton(Resistance.value());

        qDebug() << QStringLiteral("Keep Bike new protocol resistance: ") + QString::number(Resistance.value());
        return true;
    }

    const NewProtocolMetrics metrics = parseNewProtocolMetricsFrame(newValue);
    if (!metrics.valid) {
        return false;
    }

    QDateTime now = QDateTime::currentDateTime();
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();

    lastPacket = newValue;

    if (metrics.resistance > 0) {
        Resistance = metrics.resistance;
        emit resistanceRead(Resistance.value());
        m_pelotonResistance = bikeResistanceToPeloton(Resistance.value());
    }

    if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
            .toString()
            .startsWith(QStringLiteral("Disabled"))) {
        Cadence = metrics.cadence;
    }

    m_watt = metrics.watt;
    Speed = metric::calculateSpeedFromPower(watts(), Inclination.value(), Speed.value(),
                                            fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());

    if (watts())
        KCal +=
            ((((0.048 * ((double)watts()) + 1.19) *
               settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
              200.0) /
             (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(now))));

    Distance += ((Speed.value() / 3600000.0) *
                 ((double)lastRefreshCharacteristicChanged.msecsTo(now)));

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    lastRefreshCharacteristicChanged = now;

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool()) {
        Heart = (uint8_t)KeepAwakeHelper::heart();
    } else
#endif
    {
        if (heartRateBeltName.startsWith(QLatin1String("Disabled"))) {
            update_hr_from_external();
        }
    }

    qDebug() << QStringLiteral("Keep Bike new protocol elapsed: ") + QString::number(metrics.elapsed);
    qDebug() << QStringLiteral("Current resistance: ") + QString::number(Resistance.value());
    qDebug() << QStringLiteral("Current Speed: ") + QString::number(Speed.value());
    qDebug() << QStringLiteral("Current Calculate Distance: ") + QString::number(Distance.value());
    qDebug() << QStringLiteral("Current Cadence: ") + QString::number(Cadence.value());
    qDebug() << QStringLiteral("Current Watt: ") + QString::number(watts());

    return true;
}

QTime keepbike::GetElapsedFromPacket(const QByteArray &packet) {
    uint16_t convertedData = (packet.at(3) << 8) | packet.at(4);
    QTime t(0, convertedData / 60, convertedData % 60);
    return t;
}

double keepbike::GetDistanceFromPacket(const QByteArray &packet) {
    uint16_t convertedData = (packet.at(7) << 8) | packet.at(8);
    double data = ((double)convertedData) / 100.0f;
    return data;
}

double keepbike::GetWattFromPacket(const QByteArray &packet) {
    uint16_t convertedData = (packet.at(17) << 8) | packet.at(18);
    double data = ((double)convertedData);
    return data;
}

double keepbike::GetSpeedFromPacket(const QByteArray &packet) {
    uint16_t convertedData = (packet.at(11) << 8) | packet.at(12);
    double data = ((double)convertedData) / 100.0f;
    return data;
}

void keepbike::btinit() {
    uint8_t initData1[] = {0x01, 0x4b, 0xf6, 0x00, 0x2e, 0x35, 0x36, 0x64, 0x61, 0x34,
                           0x32, 0x61, 0x64, 0x64, 0x30, 0x36, 0x63, 0x39, 0x39, 0x38};
    uint8_t initData2[] = {0x01, 0x45, 0x01, 0x35, 0x31, 0x30, 0x39, 0x35, 0x31,
                           0x39, 0x34, 0x64, 0x00, 0x36, 0x62, 0x33, 0x21, 0xc8};
    uint8_t initData3[] = {0x01, 0x45, 0x02, 0x63, 0x38, 0x66, 0x65, 0x63, 0x65,
                           0x35, 0x37, 0x36, 0x38, 0x63, 0x66, 0x33, 0x33, 0x30};
    uint8_t initData4[] = {0x01, 0x50, 0x03, 0x34};
    uint8_t initData5[] = {0x01, 0x53, 0x21, 0x00, 0x00};
    uint8_t initData6[] = {0x04, 0x53, 0x22, 0x00, 0x00, 0x80};
    uint8_t initData7[] = {0x01, 0x53, 0x2a, 0x00, 0x00};

    if (newProtocolInitTimer) {
        newProtocolInitTimer->stop();
    }
    protocolSession.reset();
    initDone = false;

    writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, true);
    writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, true);
    writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, true);
    writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, true);
    writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, true);
    writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, true);
    writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, true);
    writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
    writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, true);

    if (keepC1Mini) {
        btinitC1MiniNewProtocol();
    } else {
        btinitNewProtocol();
        restoreLastResistance();
    }
}

quint32 keepbike::newProtocolSessionValue(const QByteArray &payload, quint16 frameIndex,
                                          quint16 &sessionCounter) {
    return KeepBikeProtocol::sessionValue(toProtocolBytes(payload), frameIndex, sessionCounter);
}

bool keepbike::writeNewProtocolCommand(const QByteArray &payload, const QString &info,
                                        bool wait_for_response) {
    const KeepBikeProtocol::Bytes frameBytes =
        protocolSession.buildOperationalFrame(toProtocolBytes(payload));
    if (frameBytes.empty()) {
        qDebug() << QStringLiteral("Keep Bike initialization not complete, skipping ") + info;
        return false;
    }
    QByteArray frame = toQByteArray(frameBytes);
    // C1 Mini 新协议帧使用 WriteWithoutResponse；默认模式保持原有等待逻辑。
    const bool c1Mini = protocolSession.mode() == KeepBikeProtocol::Mode::C1Mini;
    return writeCharacteristic(reinterpret_cast<uint8_t *>(frame.data()), static_cast<uint8_t>(frame.length()), info,
                                false, c1Mini ? false : wait_for_response, c1Mini);
}

void keepbike::btinitNewProtocol() {
    protocolSession.startInitialization(
        static_cast<quint32>(QDateTime::currentMSecsSinceEpoch() & 0xffffffff));
    while (protocolSession.hasInitFrame()) {
        const KeepBikeProtocol::BuiltInitFrame step = protocolSession.nextInitFrame();
        if (!step.valid) {
            break;
        }
        QByteArray frame = toQByteArray(step.frame);
        writeCharacteristic(reinterpret_cast<uint8_t *>(frame.data()), static_cast<uint8_t>(frame.length()),
                            QString::fromStdString(step.info), false, true);
        protocolSession.completeInitFrame();
    }
    initDone = true;
}

void keepbike::btinitC1MiniNewProtocol() {
    if (newProtocolInitTimer) {
        newProtocolInitTimer->stop();
    }
    const quint64 generation = protocolSession.startInitialization(0);
    // C1 Mini 总是使用新协议路径，不依赖通知帧已经到来才切换轮询与阻力写入。
    newProtocol = true;
    initDone = false;
    processC1MiniInitStep(generation);
}

void keepbike::processC1MiniInitStep(quint64 generation) {
    if (!keepC1Mini || !protocolSession.isCurrentGeneration(generation) ||
        !protocolSession.initInProgress() || !protocolSession.hasInitFrame()) {
        return;
    }
    if (!m_control || m_control->state() == QLowEnergyController::UnconnectedState ||
        !gattCommunicationChannelService ||
        gattCommunicationChannelService->state() != QLowEnergyService::ServiceDiscovered ||
        !gattWriteCharacteristic.isValid()) {
        qDebug() << QStringLiteral("Keep C1 Mini initialization interrupted: connection unavailable");
        if (newProtocolInitTimer) {
            newProtocolInitTimer->stop();
        }
        initDone = false;
        protocolSession.reset();
        return;
    }

    const KeepBikeProtocol::BuiltInitFrame step = protocolSession.nextInitFrame(generation);
    if (!step.valid) {
        return;
    }
    QByteArray frame = toQByteArray(step.frame);
    qDebug() << QStringLiteral("Keep C1 Mini init: ") + QString::fromStdString(step.info);
    const bool sent = writeCharacteristic(reinterpret_cast<uint8_t *>(frame.data()),
                                         static_cast<uint8_t>(frame.length()), QString::fromStdString(step.info),
                                         false, false, true);
    if (!protocolSession.isCurrentGeneration(generation)) {
        // 等待期间连接已切换或新初始化已开始，旧回调不再操作任何状态。
        return;
    }
    if (!sent) {
        qDebug() << QStringLiteral("Keep C1 Mini initialization write failed; waiting for reconnect");
        if (newProtocolInitTimer) {
            newProtocolInitTimer->stop();
        }
        initDone = false;
        protocolSession.reset();
        return;
    }
    if (!protocolSession.completeInitFrame(generation)) {
        return;
    }
    if (protocolSession.initialized()) {
        initDone = true;
        qDebug() << QStringLiteral("Keep C1 Mini initialization complete");
        restoreLastResistance();
        return;
    }
    scheduleC1MiniInitStep(generation);
}

void keepbike::scheduleC1MiniInitStep(quint64 generation) {
    if (!newProtocolInitTimer || !protocolSession.isCurrentGeneration(generation) ||
        !protocolSession.initInProgress()) {
        return;
    }
    newProtocolInitTimer->stop();
    disconnect(newProtocolInitTimer, nullptr, this, nullptr);
    connect(newProtocolInitTimer, &QTimer::timeout, this,
            [this, generation]() { processC1MiniInitStep(generation); });
    // 每一步之间保持 160ms 间隔；全部 24 帧完成后 Session 才放行普通指令。
    newProtocolInitTimer->start(160);
}

void keepbike::restoreLastResistance() {
    if (lastResistanceBeforeDisconnection != -1) {
        qDebug() << QStringLiteral("forcing resistance to ") + QString::number(lastResistanceBeforeDisconnection) +
                        QStringLiteral(". It was the last value before the disconnection.");
        forceResistance(lastResistanceBeforeDisconnection);
        lastResistanceBeforeDisconnection = -1;
    }
}

void keepbike::sendPollNewProtocol() {
    writeNewProtocolCommand(QByteArray::fromHex("01b53130362f37"), QStringLiteral("new protocol metrics poll"));
}

void keepbike::stateChanged(QLowEnergyService::ServiceState state) {
    QBluetoothUuid _gattWriteCharacteristicId((quint16)0xff02);
    QBluetoothUuid _gattNotifyCharacteristicId((quint16)0xff01);

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    qDebug() << QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state));

    if (state == QLowEnergyService::ServiceDiscovered) {
        // qDebug() << gattCommunicationChannelService->characteristics();

        gattWriteCharacteristic = gattCommunicationChannelService->characteristic(_gattWriteCharacteristicId);
        gattNotifyCharacteristic = gattCommunicationChannelService->characteristic(_gattNotifyCharacteristicId);
        if(!gattWriteCharacteristic.isValid()) {
            gattWriteCharacteristic = gattCommunicationChannelService->characteristic(_gattNotifyCharacteristicId);
        }
        Q_ASSERT(gattNotifyCharacteristic.isValid());

        // establish hook into notifications
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, this,
                &keepbike::characteristicChanged);
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, this,
                &keepbike::characteristicWritten);
        connect(gattCommunicationChannelService,
                static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &keepbike::errorService);
        connect(gattCommunicationChannelService, &QLowEnergyService::descriptorWritten, this,
                &keepbike::descriptorWritten);

        // ******************************************* virtual bike init *************************************
        if (!firstStateChanged && !this->hasVirtualDevice()
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
            && !h
#endif
#endif
        ) {
            QSettings settings;
            bool virtual_device_enabled =
                settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
            bool cadence =
                settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
            bool ios_peloton_workaround =
                settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
            if (ios_peloton_workaround && cadence) {
                qDebug() << "ios_peloton_workaround activated!";
                h = new lockscreen();
                h->virtualbike_ios();
            } else
#endif
#endif
                if (virtual_device_enabled) {
                qDebug() << QStringLiteral("creating virtual bike interface...");
                auto virtualBike =
                    new virtualbike(this, noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // connect(virtualBike,&virtualbike::debug ,this,&keepbike::debug);
                connect(virtualBike, &virtualbike::changeInclination, this, &keepbike::changeInclination);
                this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
            }
        }
        firstStateChanged = 1;
        // ********************************************************************************************************

        QByteArray descriptor;
        descriptor.append((char)0x01);
        descriptor.append((char)0x00);
        gattCommunicationChannelService->writeDescriptor(
            gattNotifyCharacteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
    }
}

void keepbike::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorWritten ") + descriptor.name() + QStringLiteral(" ") + newValue.toHex(' ');

    initRequest = true;
    emit connectedAndDiscovered();
}

void keepbike::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    qDebug() << QStringLiteral("characteristicWritten ") + newValue.toHex(' ');
}

void keepbike::serviceScanDone(void) {
    qDebug() << QStringLiteral("serviceScanDone");

    QBluetoothUuid _gattCommunicationChannelServiceId((quint16)0x00ff);

    gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId);
    connect(gattCommunicationChannelService, &QLowEnergyService::stateChanged, this, &keepbike::stateChanged);
    gattCommunicationChannelService->discoverDetails();
}

void keepbike::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    qDebug() << QStringLiteral("keepbike::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
                    m_control->errorString();
}

void keepbike::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    qDebug() << QStringLiteral("keepbike::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
                    m_control->errorString();
}

void keepbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    qDebug() << QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
                    device.address().toString() + ')';
    {
        bluetoothDevice = device;

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &keepbike::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &keepbike::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &keepbike::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &keepbike::controllerStateChanged);

        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, [this](QLowEnergyController::Error error) {
                    Q_UNUSED(error);
                    Q_UNUSED(this);
                    qDebug() << QStringLiteral("Cannot connect to remote device.");
                    emit disconnected();
                });
        connect(m_control, &QLowEnergyController::connected, this, [this]() {
            Q_UNUSED(this);
            qDebug() << QStringLiteral("Controller connected. Search services...");
            m_control->discoverServices();
        });
        connect(m_control, &QLowEnergyController::disconnected, this, [this]() {
            Q_UNUSED(this);
            qDebug() << QStringLiteral("LowEnergy controller disconnected");
            emit disconnected();
        });

        // Connect
        m_control->connectToDevice();
        return;
    }
}

bool keepbike::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

uint16_t keepbike::watts() {
    if (currentCadence().value() == 0) {
        return 0;
    }
    return m_watt.value();
}

void keepbike::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        lastResistanceBeforeDisconnection = Resistance.value();
        qDebug() << QStringLiteral("trying to connect back again...");
        if (newProtocolInitTimer) {
            newProtocolInitTimer->stop();
        }
        protocolSession.reset();
        initDone = false;
        initRequest = false;
        connectBackLater();
    }
}
