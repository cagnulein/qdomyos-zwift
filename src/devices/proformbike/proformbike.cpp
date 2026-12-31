#include "proformbike.h"
#include <cmath>
#include <algorithm>

#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif
#include "virtualdevices/virtualbike.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <chrono>
#include <math.h>

using namespace std::chrono_literals;

proformbike::proformbike(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset,
                         double bikeResistanceGain) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->bikeResistanceGain = bikeResistanceGain;
    this->bikeResistanceOffset = bikeResistanceOffset;
    initDone = false;
    const QSettings settings;
    genericFitPro = settings.value(QZSettings::proform_bike_generic, QZSettings::default_proform_bike_generic).toBool();
    connect(refresh, &QTimer::timeout, this, &proformbike::update);
    refresh->start(200ms);
}

void proformbike::writeCharacteristic(const uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                      bool wait_for_response) {
    QEventLoop loop;
    QTimer timeout;
    if (wait_for_response) {
        if (nordictrack_vx450) {
            // Like the working VX450 client, wait for the last response fragment.
            connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, &loop,
                    [&loop](const QLowEnergyCharacteristic &, const QByteArray &value) {
                        if (value.size() >= 2 && (uint8_t)value.at(0) == 0xff)
                            loop.quit();
                    });
            timeout.singleShot(1000ms, &loop, &QEventLoop::quit);
        } else {
            connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, &loop, &QEventLoop::quit);
            timeout.singleShot(300ms, &loop, &QEventLoop::quit);
        }
    } else {
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, &loop, &QEventLoop::quit);
        timeout.singleShot(300ms, &loop, &QEventLoop::quit);
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer);

    if (!disable_log) {
        emit debug(QStringLiteral(" >> ") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + info);
    }

    loop.exec();
}

resistance_t proformbike::resistanceFromPowerRequest(uint16_t power) {
    QSettings settings;
    double watt_gain = settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
    double watt_offset = settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();

    if (proform_225_csx_PFEX32925_INT_0) {
        return _ergTable.resistanceFromPowerRequest(power, Cadence.value(), max_resistance);
    }

    qDebug() << QStringLiteral("resistanceFromPowerRequest") << Cadence.value();

    if (Cadence.value() == 0)
        return 1;

    resistance_t best_resistance_match = 1;
    int min_watt_difference = 1000; 

    for (resistance_t i = 1; i < max_resistance; i++) {
        uint16_t current_watts = (wattsFromResistance(i) * watt_gain) + watt_offset;
        uint16_t next_watts = (wattsFromResistance(i + 1) * watt_gain) + watt_offset;

        if (current_watts <= power && next_watts >= power) {
            qDebug() << current_watts << next_watts << power;
            return i;
        }

        int diff = abs(current_watts - power);
        if (diff < min_watt_difference) {
            min_watt_difference = diff;
            best_resistance_match = i;
            qDebug() << QStringLiteral("best match") << best_resistance_match << "with watts" << current_watts << "diff" << diff;
        }
    }

    qDebug() << "Bracketing not found, best match:" << best_resistance_match;
    return best_resistance_match;
}

uint16_t proformbike::wattsFromResistance(resistance_t resistance) {

    if (currentCadence().value() == 0)
        return 0;

    if (proform_225_csx_PFEX32925_INT_0)
        return _ergTable.estimateWattage(Cadence.value(), resistance);

    switch (resistance) {
    case 0:
    case 1:
        // -13.5 + 0.999x + 0.00993x²
        return (-13.5 + (0.999 * currentCadence().value()) + (0.00993 * pow(currentCadence().value(), 2)));
    case 2:
        // -17.7 + 1.2x + 0.0116x²
        return (-17.7 + (1.2 * currentCadence().value()) + (0.0116 * pow(currentCadence().value(), 2)));

    case 3:
        // -17.5 + 1.24x + 0.014x²
        return (-17.5 + (1.24 * currentCadence().value()) + (0.014 * pow(currentCadence().value(), 2)));

    case 4:
        // -20.9 + 1.43x + 0.016x²
        return (-20.9 + (1.43 * currentCadence().value()) + (0.016 * pow(currentCadence().value(), 2)));

    case 5:
        // -27.9 + 1.75x+0.0172x²
        return (-27.9 + (1.75 * currentCadence().value()) + (0.0172 * pow(currentCadence().value(), 2)));

    case 6:
        // -26.7 + 1.9x + 0.0201x²
        return (-26.7 + (1.9 * currentCadence().value()) + (0.0201 * pow(currentCadence().value(), 2)));

    case 7:
        // -33.5 + 2.23x + 0.0225x²
        return (-33.5 + (2.23 * currentCadence().value()) + (0.0225 * pow(currentCadence().value(), 2)));

    case 8:
        // -36.5+2.5x+0.0262x²
        return (-36.5 + (2.5 * currentCadence().value()) + (0.0262 * pow(currentCadence().value(), 2)));

    case 9:
        // -38+2.62x+0.0305x²
        return (-38.0 + (2.62 * currentCadence().value()) + (0.0305 * pow(currentCadence().value(), 2)));

    case 10:
        // -41.2+2.85x+0.0327x²
        return (-41.2 + (2.85 * currentCadence().value()) + (0.0327 * pow(currentCadence().value(), 2)));

    case 11:
        // -43.4+3.01x+0.0359x²
        return (-43.4 + (3.01 * currentCadence().value()) + (0.0359 * pow(currentCadence().value(), 2)));

    case 12:
        // -46.8+3.23x+0.0364x²
        return (-46.8 + (3.23 * currentCadence().value()) + (0.0364 * pow(currentCadence().value(), 2)));

    case 13:
        // -49+3.39x+0.0371x²
        return (-49.0 + (3.39 * currentCadence().value()) + (0.0371 * pow(currentCadence().value(), 2)));

    case 14:
        // -53.4+3.55x+0.0383x²
        return (-53.4 + (3.55 * currentCadence().value()) + (0.0383 * pow(currentCadence().value(), 2)));

    case 15:
        // -49.9+3.37x+0.0429x²
        return (-49.9 + (3.37 * currentCadence().value()) + (0.0429 * pow(currentCadence().value(), 2)));

    case 16:
    default:
        // -47.1+3.25x+0.0464x²
        return (-47.1 + (3.25 * currentCadence().value()) + (0.0464 * pow(currentCadence().value(), 2)));
    }
}

void proformbike::forceResistance(resistance_t requestResistance) {
    if (nordictrack_vx450) {
        if (requestResistance >= 1 && requestResistance <= 20) {
            const uint8_t resrequest[] = {0xfe, 0x02, 0x0d, 0x02};
            uint8_t packet[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint16_t rawResistance = requestResistance * 500 - 1;
            packet[11] = static_cast<uint8_t>(rawResistance & 0xff);
            packet[12] = static_cast<uint8_t>(rawResistance >> 8);
            for (int i = 6; i <= 13; ++i) {
                packet[14] += packet[i];
            }
            writeCharacteristic(resrequest, sizeof(resrequest), QStringLiteral("resrequest"), false, false);
            writeCharacteristic(packet, sizeof(packet),
                                QStringLiteral("resistance") + QString::number(requestResistance), false, true);
        }
    } else if(proform_bike_PFEVEX71316_0) {
        // Value: 0012020402120812020400000004000000000700
        // Value: ff040001002c0000000000000000000000000000

        // Value: 0012020402120812020400000004000000001000
        // Value: ff04000100350000000000000000000000000000

        const uint8_t res1[] = {0xfe, 0x02, 0x16, 0x03};
        uint8_t res2[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x12, 0x08, 0x12, 0x02, 0x04,
                          0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00};

        res2[18] = requestResistance;

        uint8_t res3[] = {0xff, 0x04, 0x00, 0x10, 0x00, 0x35, 0x00, 0x00, 0x00, 0x00,
                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        res3[5] = 0x25 + requestResistance;

        writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, false);
        writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, false);
        writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);        
    } else if (proform_studio || proform_tdf_10) {
        const uint8_t res1[] = {0xfe, 0x02, 0x16, 0x03};
        uint8_t res2[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x12, 0x08, 0x12, 0x02, 0x04,
                          0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06};

        res2[18] = requestResistance;

        uint8_t res3[] = {0xff, 0x04, 0x00, 0x1b, 0x00, 0x4b, 0x00, 0x00, 0x00, 0x00,
                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        res3[5] = 0x45 + requestResistance;

        writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, false);
        writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, false);
        writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
    } else if (nordictrack_gx_le) {
        static const uint8_t res[][20] = {
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x05, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x08, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x0b, 0x00, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x0e, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x11, 0x00, 0x27, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x14, 0x00, 0x2a, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x17, 0x00, 0x2d, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x1a, 0x00, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x20, 0x00, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00},
            {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x26, 0x00, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00},
        };
        const uint8_t gxLeResistanceRequest[] = {0xfe, 0x02, 0x0d, 0x02};
        if (requestResistance >= 1 && requestResistance <= 10) {
            writeCharacteristic((uint8_t *)gxLeResistanceRequest, sizeof(gxLeResistanceRequest),
                                QStringLiteral("resrequest"), false, false);
            writeCharacteristic((uint8_t *)res[requestResistance - 1], sizeof(res[requestResistance - 1]),
                                QStringLiteral("resistance") + QString::number(requestResistance), false, true);
        }
    } else if (proform_xbike) {
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x84, 0x03, 0x00, 0x9e, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt3920
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x6c, 0x07, 0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt994
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x54, 0x0b, 0x00, 0x76, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt1325
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x3c, 0x0f, 0x00, 0x62, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt1636
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x24, 0x13, 0x00, 0x4e, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt1786
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x0c, 0x17, 0x00, 0x3a, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt1905
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xf4, 0x1a, 0x00, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt2015
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xdc, 0x1e, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt2134
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xc4, 0x22, 0x00, 0xfd, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt2209
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xac, 0x26, 0x00, 0xe9, 0x00, 0x00, 0x00, 0x00, 0x00};  // pkt2293

        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
        writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        }
    } else if (proform_hybrid_trainer_PFEL03815 || proform_bike_sb) {
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x32, 0x02, 0x00, 0x4b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xa3, 0x04, 0x00, 0xbe, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x14, 0x07, 0x00, 0x32, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x85, 0x09, 0x00, 0xa5, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xf6, 0x0b, 0x00, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x67, 0x0e, 0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xd8, 0x10, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x49, 0x13, 0x00, 0x73, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xba, 0x15, 0x00, 0xe6, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x2b, 0x18, 0x00, 0x5a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x9c, 0x1a, 0x00, 0xcd, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x0d, 0x1d, 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x7e, 0x1f, 0x00, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xef, 0x21, 0x00, 0x27, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x60, 0x24, 0x00, 0x9b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xd1, 0x26, 0x00, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
        writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        }
    } else if (proform_csx210) {
        // ProForm CSX210 specific resistance frames (1-16)
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x02,
                                0x00, 0x10, 0x01, 0x00, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x02,
                                0x00, 0x10, 0x03, 0x00, 0x27, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x52, 0x07, 0x00, 0x70, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xc3, 0x09, 0x00, 0xe3, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x34, 0x0c, 0x00, 0x57, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xa5, 0x0e, 0x00, 0xca, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x16, 0x11, 0x00, 0x3e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x87, 0x13, 0x00, 0xb1, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xf8, 0x15, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x69, 0x18, 0x00, 0x98, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xda, 0x1a, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x4b, 0x1d, 0x00, 0x7f, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xbc, 0x1f, 0x00, 0xf2, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x2d, 0x22, 0x00, 0x66, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x9e, 0x24, 0x00, 0xd9, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x0f, 0x27, 0x00, 0x4d, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
        writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        }
    } else if (nordictrack_gx_4_5_pro) {
        // Nordic Track GX 4.5 Pro - 25 resistance levels
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x8f, 0x01, 0x00, 0xa7, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x1f, 0x03, 0x00, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xaf, 0x04, 0x00, 0xca, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x3f, 0x06, 0x00, 0x5c, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xcf, 0x07, 0x00, 0xed, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x5f, 0x09, 0x00, 0x7f, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xef, 0x0a, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x7f, 0x0c, 0x00, 0xa2, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x0f, 0x0e, 0x00, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x9f, 0x0f, 0x00, 0xc5, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x2f, 0x11, 0x00, 0x57, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xbf, 0x12, 0x00, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x4f, 0x14, 0x00, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xdf, 0x15, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x6f, 0x17, 0x00, 0x9d, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xff, 0x18, 0x00, 0x2e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res17[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x8f, 0x1a, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res18[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x1f, 0x1c, 0x00, 0x52, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res19[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xaf, 0x1d, 0x00, 0xe3, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res20[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x3f, 0x1f, 0x00, 0x75, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res21[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xcf, 0x20, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res22[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x5f, 0x22, 0x00, 0x98, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res23[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xef, 0x23, 0x00, 0x29, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res24[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x7f, 0x25, 0x00, 0xbb, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res25[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x0f, 0x27, 0x00, 0x4d, 0x00, 0x00, 0x00, 0x00, 0x00};

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        case 17:
            writeCharacteristic((uint8_t *)res17, sizeof(res17), QStringLiteral("resistance17"), false, true);
            break;
        case 18:
            writeCharacteristic((uint8_t *)res18, sizeof(res18), QStringLiteral("resistance18"), false, true);
            break;
        case 19:
            writeCharacteristic((uint8_t *)res19, sizeof(res19), QStringLiteral("resistance19"), false, true);
            break;
        case 20:
            writeCharacteristic((uint8_t *)res20, sizeof(res20), QStringLiteral("resistance20"), false, true);
            break;
        case 21:
            writeCharacteristic((uint8_t *)res21, sizeof(res21), QStringLiteral("resistance21"), false, true);
            break;
        case 22:
            writeCharacteristic((uint8_t *)res22, sizeof(res22), QStringLiteral("resistance22"), false, true);
            break;
        case 23:
            writeCharacteristic((uint8_t *)res23, sizeof(res23), QStringLiteral("resistance23"), false, true);
            break;
        case 24:
            writeCharacteristic((uint8_t *)res24, sizeof(res24), QStringLiteral("resistance24"), false, true);
            break;
        case 25:
            writeCharacteristic((uint8_t *)res25, sizeof(res25), QStringLiteral("resistance25"), false, true);
            break;
        }
    } else if (nordictrack_gx_2_7 || proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0) {
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xc2, 0x01, 0x00, 0xda, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xb6, 0x03, 0x00, 0xd0, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xaa, 0x05, 0x00, 0xc6, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x9e, 0x07, 0x00, 0xbc, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x92, 0x09, 0x00, 0xb2, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x86, 0x0b, 0x00, 0xa8, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x7a, 0x0d, 0x00, 0x9e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x6e, 0x0f, 0x00, 0x94, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x62, 0x11, 0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x56, 0x13, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x4a, 0x15, 0x00, 0x76, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x3e, 0x17, 0x00, 0x6c, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x32, 0x19, 0x00, 0x62, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x26, 0x1b, 0x00, 0x58, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x1a, 0x1d, 0x00, 0x4e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x0e, 0x1f, 0x00, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res17[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x02, 0x21, 0x00, 0x3a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res18[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xf6, 0x22, 0x00, 0x2f, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res19[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xea, 0x24, 0x00, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res20[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xde, 0x26, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
        writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        case 17:
            writeCharacteristic((uint8_t *)res17, sizeof(res17), QStringLiteral("resistance17"), false, true);
            break;
        case 18:
            writeCharacteristic((uint8_t *)res18, sizeof(res18), QStringLiteral("resistance18"), false, true);
            break;
        case 19:
            writeCharacteristic((uint8_t *)res19, sizeof(res19), QStringLiteral("resistance19"), false, true);
            break;
        case 20:
            writeCharacteristic((uint8_t *)res20, sizeof(res20), QStringLiteral("resistance20"), false, true);
            break;
        }
    } else if (proform_bike_325_csx) {
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x98, 0x01, 0x00, 0xb0, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x5f, 0x03, 0x00, 0x79, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x25, 0x05, 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xec, 0x06, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xb2, 0x08, 0x00, 0xd1, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x79, 0x0a, 0x00, 0x9a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x3f, 0x0c, 0x00, 0x62, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x06, 0x0e, 0x00, 0x2b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xcc, 0x0f, 0x00, 0xf2, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x93, 0x11, 0x00, 0xbb, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x5a, 0x13, 0x00, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x20, 0x15, 0x00, 0x4c, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xe7, 0x16, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xad, 0x18, 0x00, 0xdc, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x74, 0x1a, 0x00, 0xa5, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x3a, 0x1c, 0x00, 0x6d, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res17[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x01, 0x1e, 0x00, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res18[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xc7, 0x1f, 0x00, 0xfd, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res19[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x8e, 0x21, 0x00, 0xc6, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res20[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x54, 0x23, 0x00, 0x8e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res21[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x1b, 0x25, 0x00, 0x57, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res22[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xe2, 0x26, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
        writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        case 17:
            writeCharacteristic((uint8_t *)res17, sizeof(res17), QStringLiteral("resistance17"), false, true);
            break;
        case 18:
            writeCharacteristic((uint8_t *)res18, sizeof(res18), QStringLiteral("resistance18"), false, true);
            break;
        case 19:
            writeCharacteristic((uint8_t *)res19, sizeof(res19), QStringLiteral("resistance19"), false, true);
            break;
        case 20:
            writeCharacteristic((uint8_t *)res20, sizeof(res20), QStringLiteral("resistance20"), false, true);
            break;
        case 21:
            writeCharacteristic((uint8_t *)res21, sizeof(res21), QStringLiteral("resistance21"), false, true);
            break;            
        case 22:
            writeCharacteristic((uint8_t *)res22, sizeof(res22), QStringLiteral("resistance22"), false, true);
            break;
        }
    } else if (proform_bike_325_csx_PFEX439210INT_0) {
        // ProForm 325 CSX PFEX439210INT.0 resistance frames - corrected values
        const uint8_t res1[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xc5, 0x01, 0x00, 0xe6, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 1
        const uint8_t res2[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x8b, 0x03, 0x00, 0xae, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 2
        const uint8_t res3[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x51, 0x05, 0x00, 0x76, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 3
        const uint8_t res4[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x17, 0x07, 0x00, 0x3e, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 4
        const uint8_t res5[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xdd, 0x08, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 5
        const uint8_t res6[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xa3, 0x0a, 0x00, 0xcd, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 6
        const uint8_t res7[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x69, 0x0c, 0x00, 0x95, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 7
        const uint8_t res8[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x2f, 0x0e, 0x00, 0x5d, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 8
        const uint8_t res9[] =  {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xf5, 0x0f, 0x00, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 9
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xbb, 0x11, 0x00, 0xec, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 10
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x81, 0x13, 0x00, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 11
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x47, 0x15, 0x00, 0x7c, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 12
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x0d, 0x17, 0x00, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 13
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xd3, 0x18, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 14
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x99, 0x1a, 0x00, 0xd3, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 15
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x5f, 0x1c, 0x00, 0x9b, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 16
        const uint8_t res17[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x25, 0x1e, 0x00, 0x63, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 17
        const uint8_t res18[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xeb, 0x1f, 0x00, 0x2a, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 18
        const uint8_t res19[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xb1, 0x21, 0x00, 0xf2, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 19
        const uint8_t res20[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x77, 0x23, 0x00, 0xba, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 20
        const uint8_t res21[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x3d, 0x25, 0x00, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 21
        const uint8_t res22[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x03, 0x27, 0x00, 0x4a, 0x00, 0x00, 0x00, 0x00, 0x00}; // Level 22

        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
        writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        case 17:
            writeCharacteristic((uint8_t *)res17, sizeof(res17), QStringLiteral("resistance17"), false, true);
            break;
        case 18:
            writeCharacteristic((uint8_t *)res18, sizeof(res18), QStringLiteral("resistance18"), false, true);
            break;
        case 19:
            writeCharacteristic((uint8_t *)res19, sizeof(res19), QStringLiteral("resistance19"), false, true);
            break;
        case 20:
            writeCharacteristic((uint8_t *)res20, sizeof(res20), QStringLiteral("resistance20"), false, true);
            break;
        case 21:
            writeCharacteristic((uint8_t *)res21, sizeof(res21), QStringLiteral("resistance21"), false, true);
            break;
        case 22:
            writeCharacteristic((uint8_t *)res22, sizeof(res22), QStringLiteral("resistance22"), false, true);
            break;
        }
    } else if(nordictrack_GX4_5_bike || nordictrack_gx_44_pro || nordictrack_vr21) {
        const uint8_t res25[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xe8, 0x26, 0x00, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res24[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x58, 0x25, 0x00, 0x94, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res23[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xc8, 0x23, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res22[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x38, 0x22, 0x00, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res21[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xa8, 0x20, 0x00, 0xdf, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res20[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x18, 0x1f, 0x00, 0x4e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res19[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x88, 0x1d, 0x00, 0xbc, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res18[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xf8, 0x1b, 0x00, 0x2a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res17[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x68, 0x1a, 0x00, 0x99, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xd8, 0x18, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x48, 0x17, 0x00, 0x76, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xb8, 0x15, 0x00, 0xe4, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x28, 0x14, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x98, 0x12, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x08, 0x11, 0x00, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x78, 0x0f, 0x00, 0x9e, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xe8, 0x0d, 0x00, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x58, 0x0c, 0x00, 0x7b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xc8, 0x0a, 0x00, 0xe9, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x38, 0x09, 0x00, 0x58, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xa8, 0x07, 0x00, 0xc6, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x18, 0x06, 0x00, 0x35, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x88, 0x04, 0x00, 0xa3, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0xf8, 0x02, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01, 0x04, 0x68, 0x01, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00};

        if(nordictrack_vr21) {
            uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
            writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);
        }

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        case 17:
            writeCharacteristic((uint8_t *)res17, sizeof(res17), QStringLiteral("resistance17"), false, true);
            break;
        case 18:
            writeCharacteristic((uint8_t *)res18, sizeof(res18), QStringLiteral("resistance18"), false, true);
            break;
        case 19:
            writeCharacteristic((uint8_t *)res19, sizeof(res19), QStringLiteral("resistance19"), false, true);
            break;
        case 20:
            writeCharacteristic((uint8_t *)res20, sizeof(res20), QStringLiteral("resistance20"), false, true);
            break;
        case 21:
            writeCharacteristic((uint8_t *)res21, sizeof(res21), QStringLiteral("resistance21"), false, true);
            break;
        case 22:
            writeCharacteristic((uint8_t *)res22, sizeof(res22), QStringLiteral("resistance22"), false, true);
            break;
        case 23:
            writeCharacteristic((uint8_t *)res23, sizeof(res23), QStringLiteral("resistance23"), false, true);
            break;
        case 24:
            writeCharacteristic((uint8_t *)res24, sizeof(res24), QStringLiteral("resistance24"), false, true);
            break;
        case 25:
            writeCharacteristic((uint8_t *)res25, sizeof(res25), QStringLiteral("resistance25"), false, true);
            break;            
        }
    } else {
        const uint8_t res1[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x32, 0x02, 0x00, 0x4b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res2[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xa3, 0x04, 0x00, 0xbe, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res3[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x14, 0x07, 0x00, 0x32, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res4[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x85, 0x09, 0x00, 0xa5, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res5[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xf6, 0x0b, 0x00, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res6[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x67, 0x0e, 0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xd8, 0x10, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res8[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0x49, 0x13, 0x00, 0x73, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res9[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                0x04, 0xba, 0x15, 0x00, 0xe6, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res10[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x2b, 0x18, 0x00, 0x5a, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res11[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x9c, 0x1a, 0x00, 0xcd, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res12[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x0d, 0x1d, 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res13[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x7e, 0x1f, 0x00, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res14[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xef, 0x21, 0x00, 0x27, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res15[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0x60, 0x24, 0x00, 0x9b, 0x00, 0x00, 0x00, 0x00, 0x00};
        const uint8_t res16[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x01,
                                 0x04, 0xd1, 0x26, 0x00, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00};

        if(proform_cycle_trainer_300_ci) {
            uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};
            writeCharacteristic((uint8_t *)noOpData7, sizeof(noOpData7), QStringLiteral("resrequest"), false, false);            
        }

        switch (requestResistance) {
        case 1:
            writeCharacteristic((uint8_t *)res1, sizeof(res1), QStringLiteral("resistance1"), false, true);
            break;
        case 2:
            writeCharacteristic((uint8_t *)res2, sizeof(res2), QStringLiteral("resistance2"), false, true);
            break;
        case 3:
            writeCharacteristic((uint8_t *)res3, sizeof(res3), QStringLiteral("resistance3"), false, true);
            break;
        case 4:
            writeCharacteristic((uint8_t *)res4, sizeof(res4), QStringLiteral("resistance4"), false, true);
            break;
        case 5:
            writeCharacteristic((uint8_t *)res5, sizeof(res5), QStringLiteral("resistance5"), false, true);
            break;
        case 6:
            writeCharacteristic((uint8_t *)res6, sizeof(res6), QStringLiteral("resistance6"), false, true);
            break;
        case 7:
            writeCharacteristic((uint8_t *)res7, sizeof(res7), QStringLiteral("resistance7"), false, true);
            break;
        case 8:
            writeCharacteristic((uint8_t *)res8, sizeof(res8), QStringLiteral("resistance8"), false, true);
            break;
        case 9:
            writeCharacteristic((uint8_t *)res9, sizeof(res9), QStringLiteral("resistance9"), false, true);
            break;
        case 10:
            writeCharacteristic((uint8_t *)res10, sizeof(res10), QStringLiteral("resistance10"), false, true);
            break;
        case 11:
            writeCharacteristic((uint8_t *)res11, sizeof(res11), QStringLiteral("resistance11"), false, true);
            break;
        case 12:
            writeCharacteristic((uint8_t *)res12, sizeof(res12), QStringLiteral("resistance12"), false, true);
            break;
        case 13:
            writeCharacteristic((uint8_t *)res13, sizeof(res13), QStringLiteral("resistance13"), false, true);
            break;
        case 14:
            writeCharacteristic((uint8_t *)res14, sizeof(res14), QStringLiteral("resistance14"), false, true);
            break;
        case 15:
            writeCharacteristic((uint8_t *)res15, sizeof(res15), QStringLiteral("resistance15"), false, true);
            break;
        case 16:
            writeCharacteristic((uint8_t *)res16, sizeof(res16), QStringLiteral("resistance16"), false, true);
            break;
        }
    }
}

void proformbike::forceIncline(double incline) {
    uint8_t write[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x08, 0x09, 0x02, 0x01,
                       0x02, 0x38, 0xff, 0x00, 0x4d, 0x00, 0x00, 0x00, 0x00, 0x00};

    write[11] = ((uint16_t)(incline * 100)) & 0x00FF;
    write[12] = ((((uint16_t)(incline * 100)) & 0xFF00) >> 8) & 0x00FF;
    write[14] = write[6] + write[7] + write[8] + write[9] + write[10] + write[11] + write[12];

    writeCharacteristic((uint8_t *)write, sizeof(write), QStringLiteral("incline ") + QString::number(incline), false,
                        true);
}

bool proformbike::innerWriteResistance() {
    if (requestResistance != -1) {
        if (requestResistance > max_resistance) {
            requestResistance = max_resistance;
        } else if (requestResistance == 0) {
            requestResistance = 1;
        }

        if (requestResistance != currentResistance().value()) {
            emit debug(QStringLiteral("writing resistance ") + QString::number(requestResistance));
            forceResistance(requestResistance);
        }
        requestResistance = -1;
        return true;
    }
    return false;
}

void proformbike::update() {
    if (!m_control)
        return;
    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        emit disconnected();
        return;
    }

    if (genericFitPro) {
        updateGenericFitPro();
        return;
    }

    if (initRequest) {
        initRequest = false;
        btinit();
    } else if (bluetoothDevice.isValid() && m_control->state() == QLowEnergyController::DiscoveredState &&
               gattCommunicationChannelService && gattWriteCharacteristic.isValid() &&
               gattNotify1Characteristic.isValid() && initDone) {
        update_metrics(true, watts());

        uint8_t noOpData1[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t noOpData2[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00,
                               0x0f, 0xbc, 0x90, 0x70, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00};
        uint8_t noOpData3[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x08, 0x5d, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData4[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t noOpData5[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                               0x0d, 0x3c, 0x9c, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData6[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData7[] = {0xfe, 0x02, 0x0d, 0x02};

        // proform_bike_225_csx
        uint8_t noOpData2_proform_bike_225_csx[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_proform_bike_225_csx[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_proform_bike_225_csx[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x08, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData6_proform_bike_225_csx[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};


        // proform_bike_sb
        uint8_t noOpData2_proform_bike_sb[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                               0x0d, 0x3c, 0x9e, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_proform_bike_sb[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xb5, 0x00, 0x00, 0x00,
                                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_proform_bike_sb[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x00,
                                               0x03, 0x80, 0x00, 0x40, 0xd5, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_tour_de_france_clc
        uint8_t noOpData2_proform_tour_de_france_clc[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00,
                                                          0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData3_proform_tour_de_france_clc[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0xfd, 0x00,
                                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData6_proform_tour_de_france_clc[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xb3, 0x00, 0x00, 0x00,
                                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_studio
        uint8_t noOpData2_proform_studio[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x08, 0x15, 0x02, 0x00,
                                              0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData3_proform_studio[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0xbe, 0x00,
                                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData4_proform_studio[] = {0xfe, 0x02, 0x14, 0x03};
        uint8_t noOpData5_proform_studio[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x10, 0x08, 0x10, 0x02, 0x00,
                                              0x0a, 0x3e, 0x90, 0x30, 0x04, 0x00, 0x00, 0x50, 0x00, 0x00};
        uint8_t noOpData6_proform_studio[] = {0xff, 0x02, 0x08, 0x7e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // nordictrack gx 2.7
        uint8_t noOpData2_nordictrack_gx_2_7[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                                  0x0d, 0x3c, 0x9e, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_nordictrack_gx_2_7[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb9, 0x00, 0x00, 0x00,
                                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_nordictrack_gx_2_7[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x00,
                                                  0x03, 0x80, 0x00, 0x40, 0xd5, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_cycle_trainer_400
        uint8_t noOpData2_proform_cycle_trainer_400[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00,
                                                         0x0f, 0x80, 0x08, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData3_proform_cycle_trainer_400[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x05, 0x00,
                                                         0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData6_proform_cycle_trainer_400[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xad, 0x00, 0x00, 0x00,
                                                         0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_hybrid_trainer_PFEL03815
        uint8_t noOpData2_proform_hybrid_trainer_PFEL03815[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07,
                                                                0x13, 0x02, 0x00, 0x0d, 0x3c, 0x9e, 0x31,
                                                                0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_proform_hybrid_trainer_PFEL03815[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb9,
                                                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData4_proform_hybrid_trainer_PFEL03815[] = {0xfe, 0x02, 0x11, 0x02};
        uint8_t noOpData5_proform_hybrid_trainer_PFEL03815[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07,
                                                                0x0d, 0x02, 0x00, 0x07, 0xbc, 0x90, 0x70,
                                                                0x00, 0x00, 0x00, 0x40, 0x19, 0x00};

        // proform_bike_PFEVEX71316_1
        uint8_t noOpData2_proform_bike_PFEVEX71316_1[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x08, 0x15, 0x02, 0x00,
                                                          0x0f, 0xb6, 0x10, 0x30, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData3_proform_bike_PFEVEX71316_1[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x38, 0x00,
                                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_proform_bike_PFEVEX71316_1[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x08, 0x13, 0x02, 0x00,
                                                          0x0d, 0x09, 0x8e, 0x41, 0x00, 0x00, 0x40, 0x50, 0x00, 0x80};
        uint8_t noOpData6_proform_bike_PFEVEX71316_1[] = {0xff, 0x05, 0x18, 0x00, 0x00, 0x81, 0xab, 0x00, 0x00, 0x00,
                                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_bike_PFEVEX71316_0
        uint8_t noOpData1_proform_bike_PFEVEX71316_0[] = {0xfe, 0x02, 0x14, 0x03};

        uint8_t noOpData2_proform_bike_PFEVEX71316_0[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x10, 0x08, 0x10, 0x02, 0x00,
                                                        0x0a, 0x3e, 0x90, 0x30, 0x04, 0x00, 0x00, 0x50, 0x00, 0x00};

        uint8_t noOpData3_proform_bike_PFEVEX71316_0[] = {0xff, 0x02, 0x18, 0x8e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                                        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t noOpData4_proform_bike_PFEVEX71316_0[] = {0xfe, 0x02, 0x17, 0x03};

        uint8_t noOpData5_proform_bike_PFEVEX71316_0[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x08, 0x13, 0x02, 0x00,
                                                        0x0d, 0x81, 0x0e, 0x41, 0x00, 0x00, 0x40, 0x00, 0x00, 0x80};

        uint8_t noOpData6_proform_bike_PFEVEX71316_0[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xaa, 0x00, 0x00, 0x00,
                                                        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t noOpData2_proform_bike_325_csx[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x9e, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_proform_bike_325_csx[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_proform_bike_325_csx[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x00, 0x03, 0x80, 0x00, 0x40, 0xd5, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_xbike
        uint8_t noOpData2_proform_xbike[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                             0x0d, 0x3c, 0x9c, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_proform_xbike[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xb3, 0x00, 0x00, 0x00,
                                             0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_proform_xbike[] = {0xff, 0x0d, 0x02, 0x04, 0x02, 0x09, 0x07, 0x09, 0x02, 0x00,
                                             0x03, 0x80, 0x00, 0x40, 0xd5, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_csx210
        uint8_t noOpData1_proform_csx210[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t noOpData2_proform_csx210[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                              0x0d, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData3_proform_csx210[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0xb9, 0x00, 0x00, 0x00,
                                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData4_proform_csx210[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t noOpData5_proform_csx210[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                              0x0d, 0x3c, 0x96, 0x71, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData6_proform_csx210[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xfd, 0x00, 0x00, 0x00,
                                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // proform_bike_325_csx_PFEX439210INT_0
        uint8_t noOpData2_proform_bike_325_csx_PFEX439210INT_0[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                                                    0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_proform_bike_325_csx_PFEX439210INT_0[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00,
                                                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData5_proform_bike_325_csx_PFEX439210INT_0[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00,
                                                                    0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData6_proform_bike_325_csx_PFEX439210INT_0[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00,
                                                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // nordictrack gx 4.5 pro
        uint8_t noOpData1_nordictrack_gx_4_5_pro[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t noOpData2_nordictrack_gx_4_5_pro[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x9c, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t noOpData3_nordictrack_gx_4_5_pro[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t noOpData4_nordictrack_gx_4_5_pro[] = {0xfe, 0x02, 0x0d, 0x02};
        uint8_t noOpData5_nordictrack_gx_4_5_pro[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t noOpData6_nordictrack_gx_4_5_pro[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0xbc, 0x90, 0x70, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00};
        uint8_t noOpData7_nordictrack_gx_4_5_pro[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x08, 0x5d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        if (nordictrack_vx450) {
            // Insert control only between complete polling cycles; never skip a fragment.
            if (counterPoll == 0)
                innerWriteResistance();
            const uint8_t vx450Poll1[] = {0xfe, 0x02, 0x13, 0x03};
            const uint8_t vx450Poll2[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x0f, 0x07, 0x0f, 0x02, 0x00,
                                          0x09, 0x3c, 0x96, 0x71, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            const uint8_t vx450Poll3[] = {0xff, 0x01, 0x74, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t vx450Poll4[] = {0xfe, 0x02, 0x0b, 0x02};
            const uint8_t vx450Poll5[] = {0xff, 0x0b, 0x02, 0x04, 0x02, 0x07, 0x07, 0x07, 0x02, 0x00,
                                          0x01, 0x80, 0x91, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            switch (counterPoll) {
            case 0: writeCharacteristic(vx450Poll1, sizeof(vx450Poll1), QStringLiteral("noOp")); break;
            case 1: writeCharacteristic(vx450Poll2, sizeof(vx450Poll2), QStringLiteral("noOp")); break;
            case 2: writeCharacteristic(vx450Poll3, sizeof(vx450Poll3), QStringLiteral("noOp"), false, true); break;
            case 3: writeCharacteristic(vx450Poll4, sizeof(vx450Poll4), QStringLiteral("noOp")); break;
            case 4: writeCharacteristic(vx450Poll5, sizeof(vx450Poll5), QStringLiteral("noOp"), false, true); break;
            }
        } else if (nordictrack_gx_le) {
            const uint8_t gxLePoll1[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLePoll2[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLePoll3[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLePoll4[] = {0xfe, 0x02, 0x0c, 0x02};
            const uint8_t gxLePoll5[] = {0xff, 0x0c, 0x02, 0x04, 0x02, 0x08, 0x07, 0x08, 0x02, 0x00, 0x02, 0x00, 0x10, 0x23, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLePoll6[] = {0xfe, 0x02, 0x17, 0x03};
            const uint8_t gxLePoll7[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            const uint8_t gxLePoll8[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            switch (counterPoll) {
            case 0: writeCharacteristic((uint8_t *)gxLePoll1, sizeof(gxLePoll1), QStringLiteral("noOp")); break;
            case 1: writeCharacteristic((uint8_t *)gxLePoll2, sizeof(gxLePoll2), QStringLiteral("noOp")); break;
            case 2: writeCharacteristic((uint8_t *)gxLePoll3, sizeof(gxLePoll3), QStringLiteral("noOp")); break;
            case 3:
                innerWriteResistance();
                writeCharacteristic((uint8_t *)gxLePoll4, sizeof(gxLePoll4), QStringLiteral("noOp"));
                writeCharacteristic((uint8_t *)gxLePoll5, sizeof(gxLePoll5), QStringLiteral("noOp"));
                break;
            case 4: writeCharacteristic((uint8_t *)gxLePoll6, sizeof(gxLePoll6), QStringLiteral("noOp")); break;
            case 5: writeCharacteristic((uint8_t *)gxLePoll7, sizeof(gxLePoll7), QStringLiteral("noOp")); break;
            case 6: writeCharacteristic((uint8_t *)gxLePoll8, sizeof(gxLePoll8), QStringLiteral("noOp")); break;
            }
        } else {
        switch (counterPoll) {
        case 0:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData1_nordictrack_gx_4_5_pro, sizeof(noOpData1_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
            } else if (proform_csx210) {
                writeCharacteristic(noOpData1_proform_csx210, sizeof(noOpData1_proform_csx210), QStringLiteral("noOp"));
            } else if (nordictrack_gx_2_7 || nordictrack_vr21 || proform_cycle_trainer_300_ci || proform_hybrid_trainer_PFEL03815 || proform_bike_sb || proform_bike_225_csx || proform_bike_325_csx || proform_bike_325_csx_PFEX439210INT_0 || proform_xbike || proform_225_csx_PFEX32925_INT_0) {
                writeCharacteristic(noOpData4, sizeof(noOpData4), QStringLiteral("noOp"));
            } else if(proform_bike_PFEVEX71316_0) {
                writeCharacteristic(noOpData1_proform_bike_PFEVEX71316_0, sizeof(noOpData1_proform_bike_PFEVEX71316_0), QStringLiteral("noOp"));
            } else {
                writeCharacteristic(noOpData1, sizeof(noOpData1), QStringLiteral("noOp"));
            }
            break;
        case 1:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData2_nordictrack_gx_4_5_pro, sizeof(noOpData2_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
            } else if (proform_csx210) {
                writeCharacteristic(noOpData2_proform_csx210, sizeof(noOpData2_proform_csx210), QStringLiteral("noOp"));
            } else if (proform_xbike) {
                writeCharacteristic(noOpData2_proform_xbike, sizeof(noOpData2_proform_xbike), QStringLiteral("noOp"));
            } else if (proform_studio || proform_tdf_10)
                writeCharacteristic(noOpData2_proform_studio, sizeof(noOpData2_proform_studio), QStringLiteral("noOp"));
            else if (proform_bike_325_csx) {
                writeCharacteristic(noOpData2_proform_bike_325_csx, sizeof(noOpData2_proform_bike_325_csx),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_325_csx_PFEX439210INT_0) {
                writeCharacteristic(noOpData2_proform_bike_325_csx_PFEX439210INT_0, sizeof(noOpData2_proform_bike_325_csx_PFEX439210INT_0),
                                    QStringLiteral("noOp"));
            } else if(proform_bike_PFEVEX71316_0) {
                writeCharacteristic(noOpData2_proform_bike_PFEVEX71316_0, sizeof(noOpData2_proform_bike_PFEVEX71316_0), QStringLiteral("noOp"));
            } else if (nordictrack_gx_2_7 || nordictrack_vr21 || proform_cycle_trainer_300_ci) {
                writeCharacteristic(noOpData2_nordictrack_gx_2_7, sizeof(noOpData2_nordictrack_gx_2_7),
                                    QStringLiteral("noOp"));
            } else if (proform_hybrid_trainer_PFEL03815) {
                writeCharacteristic(noOpData2_proform_hybrid_trainer_PFEL03815,
                                    sizeof(noOpData2_proform_hybrid_trainer_PFEL03815), QStringLiteral("noOp"));
            } else if (proform_tour_de_france_clc) {
                writeCharacteristic(noOpData2_proform_tour_de_france_clc, sizeof(noOpData2_proform_tour_de_france_clc),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0)
                writeCharacteristic(noOpData2_proform_bike_225_csx, sizeof(noOpData2_proform_bike_225_csx),
                                    QStringLiteral("noOp"));
            else if (proform_cycle_trainer_400)
                writeCharacteristic(noOpData2_proform_cycle_trainer_400, sizeof(noOpData2_proform_cycle_trainer_400),
                                    QStringLiteral("noOp"));
            else if (proform_bike_sb)
                writeCharacteristic(noOpData2_proform_bike_sb, sizeof(noOpData2_proform_bike_sb),
                                    QStringLiteral("noOp"));
            else if (proform_bike_PFEVEX71316_1)
                writeCharacteristic(noOpData2_proform_bike_PFEVEX71316_1, sizeof(noOpData2_proform_bike_PFEVEX71316_1),
                                    QStringLiteral("noOp"));
            else
                writeCharacteristic(noOpData2, sizeof(noOpData2), QStringLiteral("noOp"));
            break;
        case 2:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData3_nordictrack_gx_4_5_pro, sizeof(noOpData3_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
            } else if (proform_csx210) {
                writeCharacteristic(noOpData3_proform_csx210, sizeof(noOpData3_proform_csx210), QStringLiteral("noOp"));
            } else if (proform_xbike) {
                writeCharacteristic(noOpData3_proform_xbike, sizeof(noOpData3_proform_xbike), QStringLiteral("noOp"));
            } else if (proform_studio || proform_tdf_10)
                writeCharacteristic(noOpData3_proform_studio, sizeof(noOpData3_proform_studio), QStringLiteral("noOp"));
            else if (proform_bike_325_csx) {
                writeCharacteristic(noOpData3_proform_bike_325_csx, sizeof(noOpData3_proform_bike_325_csx),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_325_csx_PFEX439210INT_0) {
                writeCharacteristic(noOpData3_proform_bike_325_csx_PFEX439210INT_0, sizeof(noOpData3_proform_bike_325_csx_PFEX439210INT_0),
                                    QStringLiteral("noOp"));
            } else if (proform_tour_de_france_clc) {
                writeCharacteristic(noOpData3_proform_tour_de_france_clc, sizeof(noOpData3_proform_tour_de_france_clc),
                                    QStringLiteral("noOp"));
            } else if(proform_bike_PFEVEX71316_0) {
                writeCharacteristic(noOpData3_proform_bike_PFEVEX71316_0, sizeof(noOpData3_proform_bike_PFEVEX71316_0), QStringLiteral("noOp"));
            } else if (nordictrack_gx_2_7 || nordictrack_vr21 || proform_cycle_trainer_300_ci) {
                writeCharacteristic(noOpData3_nordictrack_gx_2_7, sizeof(noOpData3_nordictrack_gx_2_7),
                                    QStringLiteral("noOp"));
            } else if (proform_hybrid_trainer_PFEL03815) {
                writeCharacteristic(noOpData3_proform_hybrid_trainer_PFEL03815,
                                    sizeof(noOpData3_proform_hybrid_trainer_PFEL03815), QStringLiteral("noOp"));
            } else if (proform_cycle_trainer_400) {
                writeCharacteristic(noOpData3_proform_cycle_trainer_400, sizeof(noOpData3_proform_cycle_trainer_400),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0)
                writeCharacteristic(noOpData3_proform_bike_225_csx, sizeof(noOpData3_proform_bike_225_csx),
                                    QStringLiteral("noOp"));
            else if (proform_bike_sb)
                writeCharacteristic(noOpData3_proform_bike_sb, sizeof(noOpData3_proform_bike_sb),
                                    QStringLiteral("noOp"));
            else if (proform_bike_PFEVEX71316_1)
                writeCharacteristic(noOpData3_proform_bike_PFEVEX71316_1, sizeof(noOpData3_proform_bike_PFEVEX71316_1),
                                    QStringLiteral("noOp"));
            else
                writeCharacteristic(noOpData3, sizeof(noOpData3), QStringLiteral("noOp"));
            break;
        case 3:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData4_nordictrack_gx_4_5_pro, sizeof(noOpData4_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
                innerWriteResistance();
            } else if (proform_csx210) {
                writeCharacteristic(noOpData4_proform_csx210, sizeof(noOpData4_proform_csx210), QStringLiteral("noOp"));
            } else if (proform_xbike) {
                innerWriteResistance();
                writeCharacteristic(noOpData7, sizeof(noOpData7), QStringLiteral("noOp"));
            } else if (proform_studio || proform_tdf_10)
                writeCharacteristic(noOpData4_proform_studio, sizeof(noOpData4_proform_studio), QStringLiteral("noOp"));
            else if (nordictrack_gx_2_7 || nordictrack_vr21 || proform_cycle_trainer_300_ci) {
                innerWriteResistance();
                writeCharacteristic(noOpData7, sizeof(noOpData7), QStringLiteral("noOp"));
            } else if (proform_hybrid_trainer_PFEL03815) {
                innerWriteResistance();
                writeCharacteristic(noOpData4_proform_hybrid_trainer_PFEL03815,
                                    sizeof(noOpData4_proform_hybrid_trainer_PFEL03815), QStringLiteral("noOp"));
            } else if(proform_bike_PFEVEX71316_0) {
                writeCharacteristic(noOpData4_proform_bike_PFEVEX71316_0, sizeof(noOpData4_proform_bike_PFEVEX71316_0), QStringLiteral("noOp"));
            } else if (proform_bike_sb || proform_bike_325_csx || proform_bike_325_csx_PFEX439210INT_0) {
                innerWriteResistance();
                writeCharacteristic(noOpData7, sizeof(noOpData7), QStringLiteral("noOp"));
            } else if(proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0) {
                writeCharacteristic(noOpData1, sizeof(noOpData1), QStringLiteral("noOp"));
            } else
                writeCharacteristic(noOpData4, sizeof(noOpData4), QStringLiteral("noOp"));
            break;
        case 4:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData5_nordictrack_gx_4_5_pro, sizeof(noOpData5_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
            } else if (proform_csx210) {
                writeCharacteristic(noOpData5_proform_csx210, sizeof(noOpData5_proform_csx210), QStringLiteral("noOp"));
            } else if (proform_xbike) {
                writeCharacteristic(noOpData5_proform_xbike, sizeof(noOpData5_proform_xbike), QStringLiteral("noOp"));
            } else if (proform_studio || proform_tdf_10) {
                writeCharacteristic(noOpData5_proform_studio, sizeof(noOpData5_proform_studio), QStringLiteral("noOp"));
            } else if (nordictrack_gx_2_7 || nordictrack_vr21 || proform_cycle_trainer_300_ci) {
                writeCharacteristic(noOpData5_nordictrack_gx_2_7, sizeof(noOpData5_nordictrack_gx_2_7),
                                    QStringLiteral("noOp"));
            } else if (proform_hybrid_trainer_PFEL03815) {
                writeCharacteristic(noOpData5_proform_hybrid_trainer_PFEL03815,
                                    sizeof(noOpData5_proform_hybrid_trainer_PFEL03815), QStringLiteral("noOp"));
            } else if(proform_bike_PFEVEX71316_0) {
                writeCharacteristic(noOpData5_proform_bike_PFEVEX71316_0, sizeof(noOpData5_proform_bike_PFEVEX71316_0), QStringLiteral("noOp"));
            } else if (proform_bike_325_csx) {
                writeCharacteristic(noOpData5_proform_bike_325_csx, sizeof(noOpData5_proform_bike_325_csx),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_325_csx_PFEX439210INT_0) {
                writeCharacteristic(noOpData5_proform_bike_325_csx_PFEX439210INT_0, sizeof(noOpData5_proform_bike_325_csx_PFEX439210INT_0),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0) {
                writeCharacteristic(noOpData5_proform_bike_225_csx, sizeof(noOpData5_proform_bike_225_csx),
                                    QStringLiteral("noOp"));
            } else if (proform_bike_sb)
                writeCharacteristic(noOpData5_proform_bike_sb, sizeof(noOpData5_proform_bike_sb),
                                    QStringLiteral("noOp"));
            else if (proform_bike_PFEVEX71316_1)
                writeCharacteristic(noOpData5_proform_bike_PFEVEX71316_1, sizeof(noOpData5_proform_bike_PFEVEX71316_1),
                                    QStringLiteral("noOp"));
            else
                writeCharacteristic(noOpData5, sizeof(noOpData5), QStringLiteral("noOp"));
            break;
        case 5:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData6_nordictrack_gx_4_5_pro, sizeof(noOpData6_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
            } else if (proform_csx210) {
                writeCharacteristic(noOpData6_proform_csx210, sizeof(noOpData6_proform_csx210), QStringLiteral("noOp"));
            } else if (proform_studio || proform_tdf_10)
                writeCharacteristic(noOpData6_proform_studio, sizeof(noOpData6_proform_studio), QStringLiteral("noOp"));
            else if (proform_tour_de_france_clc) {
                writeCharacteristic(noOpData6_proform_tour_de_france_clc, sizeof(noOpData6_proform_tour_de_france_clc),
                                    QStringLiteral("noOp"));
            } else if(proform_bike_PFEVEX71316_0) {
                writeCharacteristic(noOpData6_proform_bike_PFEVEX71316_0, sizeof(noOpData6_proform_bike_PFEVEX71316_0), QStringLiteral("noOp"), false, true);
                if (!innerWriteResistance() && requestInclination != -100) {
                    writeCharacteristic(noOpData7, sizeof(noOpData7), QStringLiteral("noOp"));
                    // only 0.5 steps ara available
                    double inc = qRound(requestInclination * 2.0) / 2.0;
                    if (inc != currentInclination().value()) {
                        emit debug(QStringLiteral("writing inclination ") + QString::number(requestInclination) +
                                   " rounded " + QString::number(inc));
                        forceIncline(inc);
                    }
                    requestInclination = -100;
                }
            } else if (proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0) {
                writeCharacteristic(noOpData6_proform_bike_225_csx, sizeof(noOpData6_proform_bike_225_csx),
                                    QStringLiteral("noOp"), false, true);
                innerWriteResistance();
            }
            else if (proform_cycle_trainer_400)
                writeCharacteristic(noOpData6_proform_cycle_trainer_400, sizeof(noOpData6_proform_cycle_trainer_400),
                                    QStringLiteral("noOp"));
            else if (proform_bike_PFEVEX71316_1)
                writeCharacteristic(noOpData6_proform_bike_PFEVEX71316_1, sizeof(noOpData6_proform_bike_PFEVEX71316_1),
                                    QStringLiteral("noOp"));
            else
                writeCharacteristic(noOpData6, sizeof(noOpData6), QStringLiteral("noOp"));
            break;
        case 6:
            if (nordictrack_gx_4_5_pro) {
                writeCharacteristic(noOpData7_nordictrack_gx_4_5_pro, sizeof(noOpData7_nordictrack_gx_4_5_pro), QStringLiteral("noOp"));
            } else {
                if (proform_studio || proform_tdf_10) {
                    innerWriteResistance();
                }
                writeCharacteristic(noOpData7, sizeof(noOpData7), QStringLiteral("noOp"));
                if (!proform_studio && !proform_tdf_10) {
                    innerWriteResistance();
                }
            }

            if (requestInclination != -100 && (proform_studio || proform_tdf_10)) {
                // only 0.5 steps ara available
                double inc = qRound(requestInclination * 2.0) / 2.0;
                if (inc != currentInclination().value()) {
                    emit debug(QStringLiteral("writing inclination ") + QString::number(requestInclination) +
                               " rounded " + QString::number(inc));
                    forceIncline(inc);
                }
                requestInclination = -100;
            }
            break;
        }
        }

        counterPoll++;
        if (counterPoll > 6) {
            counterPoll = 0;
        } else if(counterPoll == 6 && (nordictrack_gx_4_5_pro || proform_bike_225_csx || proform_225_csx_PFEX32925_INT_0 || proform_bike_PFEVEX71316_0)) {
            counterPoll = 0;
        } else if (counterPoll == 6 &&
                   (proform_tour_de_france_clc || proform_cycle_trainer_400 || proform_bike_PFEVEX71316_1) &&
                   requestResistance == -1) {
            // this bike sends the frame noOpData7 only when it needs to change the resistance
            counterPoll = 0;
        } else if (counterPoll == 5 && (nordictrack_vx450 || nordictrack_gx_2_7 || nordictrack_vr21 || proform_cycle_trainer_300_ci || proform_hybrid_trainer_PFEL03815 || proform_bike_sb || proform_bike_325_csx || proform_xbike)) {
            counterPoll = 0;
        }

        // updating the treadmill console every second
        if (sec1Update++ == (500 / refresh->interval())) {
            sec1Update = 0;
            // updateDisplay(elapsed);
        }

        if (requestStart != -1) {
            emit debug(QStringLiteral("starting..."));

            // btinit();

            requestStart = -1;
            emit bikeStarted();
        }
        if (requestStop != -1) {
            emit debug(QStringLiteral("stopping..."));
            // writeCharacteristic(initDataF0C800B8, sizeof(initDataF0C800B8), "stop tape");
            requestStop = -1;
        }
    }
}

bool proformbike::inclinationAvailableByHardware() {
    if (proform_studio || proform_tdf_10 || proform_bike_PFEVEX71316_0)
        return true;
    else
        return false;
}

resistance_t proformbike::pelotonToBikeResistance(int pelotonResistance) {
    if (pelotonResistance <= 10) {
        return 1;
    }
    if (pelotonResistance <= 20) {
        return 2;
    }
    if (pelotonResistance <= 25) {
        return 3;
    }
    if (pelotonResistance <= 30) {
        return 4;
    }
    if (pelotonResistance <= 35) {
        return 5;
    }
    if (pelotonResistance <= 40) {
        return 6;
    }
    if (pelotonResistance <= 45) {
        return 7;
    }
    if (pelotonResistance <= 50) {
        return 8;
    }
    if (pelotonResistance <= 55) {
        return 9;
    }
    if (pelotonResistance <= 60) {
        return 10;
    }
    if (pelotonResistance <= 65) {
        return 11;
    }
    if (pelotonResistance <= 70) {
        return 12;
    }
    if (pelotonResistance <= 75) {
        return 13;
    }
    if (pelotonResistance <= 80) {
        return 14;
    }
    if (pelotonResistance <= 85) {
        return 15;
    }
    if (pelotonResistance <= 100) {
        return 16;
    }
    return Resistance.value();
}

void proformbike::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void proformbike::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (genericFitPro) {
        if (sender() == gattCommunicationChannelService && characteristic == gattNotify1Characteristic &&
            !genericFitProWrites.empty() && genericFitProWriteIndex + 1 >= genericFitProWrites.size() &&
            genericFitProReply.empty()) {
            genericFitProReply = genericFitProAssembler.append({newValue.begin(), newValue.end()});
            finishGenericFitProReply();
        }
        return;
    }

    QDateTime now = QDateTime::currentDateTime();
    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    Q_UNUSED(characteristic);
    QSettings settings;
    bool proform_tdf_jonseed_watt =
            settings.value(QZSettings::proform_tdf_jonseed_watt, QZSettings::default_proform_tdf_jonseed_watt).toBool();
    double cadence_gain = settings.value(QZSettings::cadence_gain, QZSettings::default_cadence_gain).toDouble();
    double cadence_offset = settings.value(QZSettings::cadence_offset, QZSettings::default_cadence_offset).toDouble();

    emit debug(QStringLiteral(" << ") + newValue.toHex(' '));

    lastPacket = newValue;

    if (proform_studio || proform_tdf_10 || proform_bike_PFEVEX71316_0) {
        if (newValue.length() != 20 ||
            // frames with power
            (newValue.at(0) != 0x00 && newValue.at(0) != 0x01) || newValue.at(1) != 0x12 ||
            (newValue.at(0) == 0x00 &&
             (newValue.at(2) != 0x01 || newValue.at(3) != 0x04 || newValue.at(4) != 0x02 || (proform_bike_PFEVEX71316_0 ? newValue.at(5) != 0x30 : newValue.at(5) != 0x2c))) ||
            (proform_bike_PFEVEX71316_0 && (uint8_t)newValue.at(2) == 0xFF && (uint8_t)newValue.at(3) == 0xFF) ||
            (proform_bike_PFEVEX71316_0 && (uint8_t)newValue.at(14) == 0xFF && (uint8_t)newValue.at(15) == 0xFF && 
             (uint8_t)newValue.at(16) == 0xFF && (uint8_t)newValue.at(17) == 0xFF)) {
            return;
        }

        if (newValue.at(0) == 0x00) {
            m_watts = ((uint16_t)(((uint8_t)newValue.at(15)) << 8) + (uint16_t)((uint8_t)newValue.at(14)));
            if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                Speed = ((double)((uint16_t)(((uint8_t)newValue.at(13)) << 8) + (uint16_t)((uint8_t)newValue.at(12))) /
                         100.0);
            } else {
                Speed = metric::calculateSpeedFromPower(
                    watts(), Inclination.value(), Speed.value(),
                    fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
            }

            double incline =
                ((double)((int16_t)(((int8_t)newValue.at(11)) << 8) + (int16_t)((uint8_t)newValue.at(10))) / 100.0);

            if ((uint16_t)(qAbs(incline) * 10) % 5 == 0) {
                Inclination = incline;
                emit debug(QStringLiteral("Current Inclination: ") + QString::number(incline));
            } else {
                emit debug(QStringLiteral("Filtering bad inclination"));
            }
        } else {

            Resistance = newValue.at(19);
            m_pelotonResistance = (100 / 32) * Resistance.value();
            emit resistanceRead(Resistance.value());

            if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                Cadence = (((uint8_t)newValue.at(2)) * cadence_gain) + cadence_offset;
            }
        }
    } else if (proform_bike_PFEVEX71316_1) {
        if (newValue.length() == 20 && newValue.at(0) == 0x00 && newValue.at(1) == 0x12 && newValue.at(2) == 0x01 &&
            newValue.at(3) == 0x04 && newValue.at(4) == 0x02 && newValue.at(5) == 0x2f && newValue.at(6) == 0x08 &&
            newValue.at(7) == 0x2f && newValue.at(8) == 0x02 && newValue.at(9) == 0x02 && newValue.at(10) == 0x00 &&
            newValue.at(11) == 0x00 && newValue.at(14) == 0x5a) {
            m_watt = ((uint16_t)(((uint8_t)newValue.at(13)) << 8) + (uint16_t)((uint8_t)newValue.at(12)));
        } else if (newValue.length() == 20 && newValue.at(0) == 0x00 && newValue.at(1) == 0x12 &&
                   newValue.at(2) == 0x01 && newValue.at(3) == 0x04 && newValue.at(4) == 0x02 &&
                   newValue.at(5) == 0x2f && newValue.at(6) == 0x08 && newValue.at(7) == 0x2f &&
                   newValue.at(8) == 0x02 && newValue.at(9) == 0x02 && newValue.at(10) != 0x00 &&
                   newValue.at(11) != 0x00 && newValue.at(14) == 0x5a) {

            if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                Speed = ((double)((uint16_t)(((uint8_t)newValue.at(13)) << 8) + (uint16_t)((uint8_t)newValue.at(12))) /
                         100.0);
            } else {
                Speed = metric::calculateSpeedFromPower(
                    watts(), Inclination.value(), Speed.value(),
                    fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
            }

            double incline =
                ((double)((int16_t)(((int8_t)newValue.at(11)) << 8) + (int16_t)((uint8_t)newValue.at(10))) / 100.0);

            if ((uint16_t)(qAbs(incline) * 10) % 5 == 0) {
                Inclination = incline;
                emit debug(QStringLiteral("Current Inclination: ") + QString::number(incline));
            } else {
                emit debug(QStringLiteral("Filtering bad inclination"));
            }

            if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                Cadence = (((uint8_t)newValue.at(18)) * cadence_gain) + cadence_offset;
            }
        }
    } else {

        if (newValue.length() != 20 || newValue.at(0) != 0x00 || newValue.at(1) != 0x12 || newValue.at(2) != 0x01 ||
            newValue.at(3) != 0x04 ||
            (((uint8_t)newValue.at(12)) == 0xFF && ((uint8_t)newValue.at(13)) == 0xFF &&
             ((uint8_t)newValue.at(14)) == 0xFF && ((uint8_t)newValue.at(15)) == 0xFF &&
             ((uint8_t)newValue.at(16)) == 0xFF && ((uint8_t)newValue.at(17)) == 0xFF &&
             ((uint8_t)newValue.at(18)) == 0xFF && ((uint8_t)newValue.at(19)) == 0xFF)) {
            return;
        }

        if (nordictrack_vx450) {
            if (newValue.at(0) != 0x00 || newValue.at(1) != 0x12 || newValue.at(2) != 0x01 ||
                newValue.at(3) != 0x04 || newValue.at(4) != 0x02 || (uint8_t)newValue.at(5) != 0x2c ||
                (uint8_t)newValue.at(6) != 0x07 ||
                (uint8_t)newValue.at(7) != 0x2c || (uint8_t)newValue.at(8) != 0x02 ||
                (uint8_t)newValue.at(9) != 0x02) {
                return;
            }
            const uint16_t rawResistance = (uint8_t)newValue.at(10) | ((uint16_t)(uint8_t)newValue.at(11) << 8);
            const uint16_t resistanceLevel = (rawResistance + 1U) / 500U;
            // An unknown startup resistance must not discard valid power and cadence.
            if ((rawResistance + 1U) % 500U == 0U && resistanceLevel >= 1 && resistanceLevel <= 20) {
                Resistance = resistanceLevel;
                m_pelotonResistance = Resistance.value() * 5;
            }
        }

        // wattage needs to be calculate always as a local variable because it's used as a filter for strange values
        // from proform even if the proform_tdf_jonseed_watt is ON.
        m_watts = ((uint16_t)(((uint8_t)newValue.at(13)) << 8) + (uint16_t)((uint8_t)newValue.at(12)));

        // filter some strange values from proform
        if (m_watts > 3000) {
            m_watts = 0;
        } else {
            if (nordictrack_vx450) {
                // VX450 resistance was handled above.
            } else if(proform_225_csx_PFEX32925_INT_0) {
                switch ((uint8_t)newValue.at(11)) {
                case 0:
                case 1:
                    Resistance = 1;
                    m_pelotonResistance = 1;
                    break;
                case 3:
                    Resistance = 2;
                    m_pelotonResistance = 4;
                    break;
                case 5:
                    Resistance = 3;
                    m_pelotonResistance = 9;
                    break;
                case 7:
                    Resistance = 4;
                    m_pelotonResistance = 13;
                    break;
                case 9:
                    Resistance = 5;
                    m_pelotonResistance = 18;
                    break;
                case 0x0b:
                    Resistance = 6;
                    m_pelotonResistance = 23;
                    break;
                case 0x0d:
                    Resistance = 7;
                    m_pelotonResistance = 27;
                    break;
                case 0x0f:
                    Resistance = 8;
                    m_pelotonResistance = 32;
                    break;
                case 0x11:
                    Resistance = 9;
                    m_pelotonResistance = 37;
                    break;
                case 0x13:
                    Resistance = 10;
                    m_pelotonResistance = 42;
                    break;
                case 0x15:
                    Resistance = 11;
                    m_pelotonResistance = 46;
                    break;
                case 0x17:
                    Resistance = 12;
                    m_pelotonResistance = 50;
                    break;
                case 0x19:
                    Resistance = 13;
                    m_pelotonResistance = 55;
                    break;
                case 0x1b:
                    Resistance = 14;
                    m_pelotonResistance = 59;
                    break;
                case 0x1d:
                    Resistance = 15;
                    m_pelotonResistance = 63;
                    break;
                case 0x1f:
                    Resistance = 16;
                    m_pelotonResistance = 68;
                    break;
                case 0x21:
                    Resistance = 17;
                    m_pelotonResistance = 73;
                    break;
                case 0x22:
                case 0x23:
                    Resistance = 18;
                    m_pelotonResistance = 77;
                    break;
                case 0x24:
                case 0x25:
                    Resistance = 19;
                    m_pelotonResistance = 82;
                    break;
                case 0x26:
                case 0x27:
                    Resistance = 20;
                    m_pelotonResistance = 86;
                    break;
                }
            } else if(nordictrack_GX4_5_bike || nordictrack_gx_44_pro || nordictrack_vr21) {
                switch ((uint8_t)newValue.at(11)) {
                case 0:
                case 1:
                    Resistance = 1;
                    m_pelotonResistance = 1;
                    break;
                case 2:
                    Resistance = 2;
                    m_pelotonResistance = 4;
                    break;                 
                case 4:
                    Resistance = 3;
                    m_pelotonResistance = 9;
                    break;                 
                case 6:
                    Resistance = 4;
                    m_pelotonResistance = 13;
                    break;                  
                case 7:
                    Resistance = 5;
                    m_pelotonResistance = 18;
                    break;                  
                case 9:
                    Resistance = 6;
                    m_pelotonResistance = 23;
                    break;                   
                case 0x0a:
                    Resistance = 7;
                    m_pelotonResistance = 27;
                    break;                  
                case 0x0c:
                    Resistance = 8;
                    m_pelotonResistance = 32;
                    break;                  
                case 0x0d:
                    Resistance = 9;
                    m_pelotonResistance = 37;
                    break;                  
                case 0x0f:
                    Resistance = 10;
                    m_pelotonResistance = 42;
                    break;                  
                case 0x11:
                    Resistance = 11;
                    m_pelotonResistance = 46;
                    break;                  
                case 0x12:
                    Resistance = 12;
                    m_pelotonResistance = 50;
                    break;                  
                case 0x14:
                    Resistance = 13;
                    m_pelotonResistance = 55;
                    break;                  
                case 0x15:
                    Resistance = 14;
                    m_pelotonResistance = 59;
                    break;                  
                case 0x17:
                    Resistance = 15;
                    m_pelotonResistance = 63;
                    break;                  
                case 0x18:
                    Resistance = 16;
                    m_pelotonResistance = 68;
                    break;                  
                case 0x1a:
                    Resistance = 17;
                    m_pelotonResistance = 73;
                    break;                  
                case 0x1b:
                    Resistance = 18;
                    m_pelotonResistance = 77;
                    break;                  
                case 0x1d:
                    Resistance = 19;
                    m_pelotonResistance = 82;
                    break;                  
                case 0x1f:
                    Resistance = 20;
                    m_pelotonResistance = 86;
                    break;                  
                case 0x20:
                    Resistance = 21;
                    m_pelotonResistance = 90;
                    break;                  
                case 0x22:
                    Resistance = 22;
                    m_pelotonResistance = 93;
                    break;                 
                case 0x23:
                    Resistance = 23;
                    m_pelotonResistance = 95;
                    break;                  
                case 0x25:
                    Resistance = 24;
                    m_pelotonResistance = 98;
                    break;                  
                case 0x26:
                    Resistance = 25;
                    m_pelotonResistance = 100;
                    break;                   
                }
            } else if(proform_bike_325_csx_PFEX439210INT_0) {
                switch ((uint8_t)newValue.at(11)) {
                case 0:
                case 1:
                    Resistance = 1;
                    m_pelotonResistance = 1;
                    break;
                case 3:
                    Resistance = 2;
                    m_pelotonResistance = 4;
                    break;                 
                case 5:
                    Resistance = 3;
                    m_pelotonResistance = 9;
                    break; 
                case 7:
                    Resistance = 4;
                    m_pelotonResistance = 13;
                    break;                                  
                case 8:
                    Resistance = 5;
                    m_pelotonResistance = 18;
                    break;                  
                case 0x0a:
                    Resistance = 6;
                    m_pelotonResistance = 23;
                    break;                   
                case 0x0c:
                    Resistance = 7;
                    m_pelotonResistance = 27;
                    break;                  
                case 0x0e:
                    Resistance = 8;
                    m_pelotonResistance = 32;
                    break;                  
                case 0x0f:
                    Resistance = 9;
                    m_pelotonResistance = 37;
                    break;                  
                case 0x11:
                    Resistance = 10;
                    m_pelotonResistance = 42;
                    break;                  
                case 0x13:
                    Resistance = 11;
                    m_pelotonResistance = 46;
                    break;                  
                case 0x15:
                    Resistance = 12;
                    m_pelotonResistance = 50;
                    break; 
                case 0x17:
                    Resistance = 13;
                    m_pelotonResistance = 55;
                    break;                  
                case 0x18:
                    Resistance = 14;
                    m_pelotonResistance = 59;
                    break;                  
                case 0x1a:
                    Resistance = 15;
                    m_pelotonResistance = 63;
                    break;                  
                case 0x1c:
                    Resistance = 16;
                    m_pelotonResistance = 68;
                    break;                  
                case 0x1e:
                    Resistance = 17;
                    m_pelotonResistance = 73;
                    break;                  
                case 0x1f:
                    Resistance = 18;
                    m_pelotonResistance = 77;
                    break;                  
                case 0x21:
                    Resistance = 19;
                    m_pelotonResistance = 82;
                    break;                  
                case 0x23:
                    Resistance = 20;
                    m_pelotonResistance = 86;
                    break;                  
                case 0x25:
                    Resistance = 21;
                    m_pelotonResistance = 90;
                    break; 
                case 0x27:
                    Resistance = 22;
                    m_pelotonResistance = 100;
                    break;                 
                }       
            } else if(proform_bike_325_csx) {
                switch ((uint8_t)newValue.at(11)) {
                case 0:
                case 1:
                    Resistance = 1;
                    m_pelotonResistance = 1;
                    break;
                case 3:
                    Resistance = 2;
                    m_pelotonResistance = 4;
                    break;                 
                case 5:
                    Resistance = 3;
                    m_pelotonResistance = 9;
                    break;                 
                case 6:
                    Resistance = 4;
                    m_pelotonResistance = 13;
                    break;                  
                case 7:
                case 8:
                    Resistance = 5;
                    m_pelotonResistance = 18;
                    break;                  
                case 0x0a:
                    Resistance = 6;
                    m_pelotonResistance = 23;
                    break;                   
                case 0x0c:
                    Resistance = 7;
                    m_pelotonResistance = 27;
                    break;                  
                case 0x0e:
                    Resistance = 8;
                    m_pelotonResistance = 32;
                    break;                  
                case 0x0f:
                    Resistance = 9;
                    m_pelotonResistance = 37;
                    break;                  
                case 0x11:
                    Resistance = 10;
                    m_pelotonResistance = 42;
                    break;                  
                case 0x13:
                    Resistance = 11;
                    m_pelotonResistance = 46;
                    break;                  
                case 0x15:
                    Resistance = 12;
                    m_pelotonResistance = 50;
                    break;                  
                case 0x16:
                    Resistance = 13;
                    m_pelotonResistance = 55;
                    break;                  
                case 0x18:
                    Resistance = 14;
                    m_pelotonResistance = 59;
                    break;                  
                case 0x1a:
                    Resistance = 15;
                    m_pelotonResistance = 63;
                    break;                  
                case 0x1c:
                    Resistance = 16;
                    m_pelotonResistance = 68;
                    break;                  
                case 0x1e:
                    Resistance = 17;
                    m_pelotonResistance = 73;
                    break;                  
                case 0x1f:
                    Resistance = 18;
                    m_pelotonResistance = 77;
                    break;                  
                case 0x21:
                    Resistance = 19;
                    m_pelotonResistance = 82;
                    break;                  
                case 0x23:
                    Resistance = 20;
                    m_pelotonResistance = 86;
                    break;                  
                case 0x25:
                    Resistance = 21;
                    m_pelotonResistance = 90;
                    break;                  
                case 0x26:
                    Resistance = 22;
                    m_pelotonResistance = 100;
                    break;                 
                }                                                                                                                                                                                                                                                                                                                                                                                                                                                                      
            } else if (proform_hybrid_trainer_PFEL03815 || proform_bike_sb) {
                switch ((uint8_t)newValue.at(11)) {
                case 0:
                    Resistance = 0;
                    m_pelotonResistance = 0;
                    break;
                case 2:
                    Resistance = 1;
                    m_pelotonResistance = 10;
                    break;
                case 4:
                    Resistance = 2;
                    m_pelotonResistance = 20;
                    break;
                case 7:
                case 8:
                    Resistance = 3;
                    m_pelotonResistance = 25;
                    break;
                case 9:
                    Resistance = 4;
                    m_pelotonResistance = 30;
                    break;
                case 0xb:
                case 0xc:
                    Resistance = 5;
                    m_pelotonResistance = 35;
                    break;
                case 0xe:
                    Resistance = 6;
                    m_pelotonResistance = 40;
                    break;
                case 0x10:
                case 0x11:
                    Resistance = 7;
                    m_pelotonResistance = 45;
                    break;
                case 0x13:
                    Resistance = 8;
                    m_pelotonResistance = 50;
                    break;
                case 0x15:
                    Resistance = 9;
                    m_pelotonResistance = 55;
                    break;
                case 0x18:
                    Resistance = 10;
                    m_pelotonResistance = 60;
                    break;
                case 0x1a:
                    Resistance = 11;
                    m_pelotonResistance = 65;
                    break;
                case 0x1d:
                    Resistance = 12;
                    m_pelotonResistance = 70;
                    break;
                case 0x1f:
                    Resistance = 13;
                    m_pelotonResistance = 80;
                    break;
                case 0x21:
                case 0x22:
                    Resistance = 14;
                    m_pelotonResistance = 90;
                    break;
                case 0x24:
                    Resistance = 15;
                    m_pelotonResistance = 95;
                    break;
                case 0x26:
                case 0x27:
                    Resistance = 16;
                    m_pelotonResistance = 100;
                    break;
                }
            } else if (nordictrack_gx_le) {
                switch ((uint8_t)newValue.at(11)) {
                case 0x00:
                case 0x05:
                    Resistance = 1;
                    m_pelotonResistance = 10;
                    break;
                case 0x08:
                    Resistance = 2;
                    m_pelotonResistance = 20;
                    break;
                case 0x0b:
                    Resistance = 3;
                    m_pelotonResistance = 30;
                    break;
                case 0x0e:
                    Resistance = 4;
                    m_pelotonResistance = 40;
                    break;
                case 0x11:
                    Resistance = 5;
                    m_pelotonResistance = 50;
                    break;
                case 0x14:
                    Resistance = 6;
                    m_pelotonResistance = 60;
                    break;
                case 0x17:
                    Resistance = 7;
                    m_pelotonResistance = 70;
                    break;
                case 0x1a:
                    Resistance = 8;
                    m_pelotonResistance = 80;
                    break;
                case 0x20:
                    Resistance = 9;
                    m_pelotonResistance = 90;
                    break;
                case 0x26:
                    Resistance = 10;
                    m_pelotonResistance = 100;
                    break;
                default:
                    break;
                }
            } else if (proform_xbike) {
                switch ((uint8_t)newValue.at(11)) {
                case 0x07:
                    Resistance = 2;
                    m_pelotonResistance = 25;
                    break;
                case 0x0b:
                case 0x0c:
                    Resistance = 3;
                    m_pelotonResistance = 35;
                    break;
                case 0x0f:
                    Resistance = 4;
                    m_pelotonResistance = 40;
                    break;
                case 0x13:
                    Resistance = 5;
                    m_pelotonResistance = 50;
                    break;
                case 0x17:
                    Resistance = 6;
                    m_pelotonResistance = 60;
                    break;
                case 0x1a:
                case 0x1b:
                    Resistance = 7;
                    m_pelotonResistance = 65;
                    break;
                case 0x1e:
                case 0x1f:
                    Resistance = 8;
                    m_pelotonResistance = 75;
                    break;
                case 0x22:
                case 0x23:
                case 0x24:
                    Resistance = 9;
                    m_pelotonResistance = 85;
                    break;
                case 0x26:
                case 0x27:
                    Resistance = 10;
                    m_pelotonResistance = 100;
                    break;
                    /* when the proform bike is changing the resistance, it sends some strange values, so i'm keeping
                    the last good one default: Resistance = 0; m_pelotonResistance = 0; break;
                    */
                default:
                    Resistance = 1;
                    m_pelotonResistance = 10;
                }
            } else if(nordictrack_gx_4_5_pro) {
                switch ((uint8_t)newValue.at(11)) {
                case 0x00:
                case 0x01:
                    Resistance = 1;
                    m_pelotonResistance = 10;
                    break;
                case 0x02:
                case 0x03:
                    Resistance = 2;
                    m_pelotonResistance = 20;
                    break;
                case 0x04:
                case 0x05:
                    Resistance = 3;
                    m_pelotonResistance = 25;
                    break;
                case 0x06:                
                    Resistance = 4;
                    m_pelotonResistance = 30;
                    break;
                case 0x07:
                case 0x08:
                    Resistance = 5;
                    m_pelotonResistance = 33;
                    break;
                case 0x09:
                    Resistance = 6;
                    m_pelotonResistance = 35;
                    break;
                case 0x0A:
                case 0x0b:
                    Resistance = 7;
                    m_pelotonResistance = 38;
                    break;
                case 0x0c:
                case 0x0d:
                    Resistance = 8;
                    m_pelotonResistance = 40;
                    break;
                case 0x0e:
                    Resistance = 9;
                    m_pelotonResistance = 45;
                    break;
                case 0x0f:
                case 0x10:
                    Resistance = 10;
                    m_pelotonResistance = 50;
                    break;
                case 0x11:
                    Resistance = 11;
                    m_pelotonResistance = 55;
                    break;
                case 0x12:
                case 0x13:
                    Resistance = 12;
                    m_pelotonResistance = 60;
                    break;
                case 0x14:
                    Resistance = 13;
                    m_pelotonResistance = 63;
                    break;
                case 0x15:
                case 0x16:
                    Resistance = 14;
                    m_pelotonResistance = 65;
                    break;
                case 0x17:
                    Resistance = 15;
                    m_pelotonResistance = 68;
                case 0x18:
                case 0x19:
                    Resistance = 16;
                    m_pelotonResistance = 70;
                    break;
                case 0x1a:
                case 0x1b:
                    Resistance = 17;
                    m_pelotonResistance = 75;
                    break;
                case 0x1c:
                    Resistance = 18;
                    m_pelotonResistance = 80;
                    break;
                case 0x1d:
                    Resistance = 19;
                    m_pelotonResistance = 85;
                    break;
                case 0x1f:
                    Resistance = 20;
                    m_pelotonResistance = 100;
                    break;
                case 0x20:
                    Resistance = 21;
                    m_pelotonResistance = 100;
                    break;
                case 0x22:
                    Resistance = 22;
                    m_pelotonResistance = 100;
                    break;
                case 0x23:
                    Resistance = 23;
                    m_pelotonResistance = 100;
                    break;
                case 0x25:
                    Resistance = 24;
                    m_pelotonResistance = 100;
                    break;
                case 0x27:
                    Resistance = 25;
                    m_pelotonResistance = 100;
                    break;
                }
            } else if (!nordictrack_gx_2_7) {
                switch ((uint8_t)newValue.at(11)) {
                case 0x00:
                case 0x02:
                    Resistance = 1;
                    m_pelotonResistance = 10;
                    break;
                case 0x04:
                    Resistance = 2;
                    m_pelotonResistance = 20;
                    break;
                case 0x07:
                    Resistance = 3;
                    m_pelotonResistance = 25;
                    break;
                case 0x09:
                    Resistance = 4;
                    m_pelotonResistance = 30;
                    break;
                case 0x0b:
                case 0x0c:
                    Resistance = 5;
                    m_pelotonResistance = 35;
                    break;
                case 0x0e:
                    Resistance = 6;
                    m_pelotonResistance = 40;
                    break;
                case 0x10:
                case 0x11:
                    Resistance = 7;
                    m_pelotonResistance = 45;
                    break;
                case 0x13:
                    Resistance = 8;
                    m_pelotonResistance = 50;
                    break;
                case 0x15:
                    Resistance = 9;
                    m_pelotonResistance = 55;
                    break;
                case 0x18:
                    Resistance = 10;
                    m_pelotonResistance = 60;
                    break;
                case 0x1a:
                    Resistance = 11;
                    m_pelotonResistance = 65;
                    break;
                case 0x1d:
                    Resistance = 12;
                    m_pelotonResistance = 70;
                    break;
                case 0x1f:
                    Resistance = 13;
                    m_pelotonResistance = 75;
                    break;
                case 0x21:
                case 0x22:
                    Resistance = 14;
                    m_pelotonResistance = 80;
                    break;
                case 0x24:
                    Resistance = 15;
                    m_pelotonResistance = 85;
                    break;
                case 0x26:
                case 0x27:
                    Resistance = 16;
                    m_pelotonResistance = 100;
                    break;
                    /* when the proform bike is changing the resistance, it sends some strange values, so i'm keeping
                    the last good one default: Resistance = 0; m_pelotonResistance = 0; break;
                    */
                }
            } else {
                switch ((uint8_t)newValue.at(11)) {
                case 0x00:
                case 0x01:
                    Resistance = 1;
                    m_pelotonResistance = 10;
                    break;
                case 0x03:
                    Resistance = 2;
                    m_pelotonResistance = 20;
                    break;
                case 0x05:
                    Resistance = 3;
                    m_pelotonResistance = 25;
                    break;
                case 0x07:
                    Resistance = 4;
                    m_pelotonResistance = 30;
                    break;
                case 0x09:
                    Resistance = 5;
                    m_pelotonResistance = 33;
                    break;
                case 0x0b:
                    Resistance = 6;
                    m_pelotonResistance = 35;
                    break;
                case 0x0d:
                    Resistance = 7;
                    m_pelotonResistance = 38;
                    break;
                case 0x0f:
                    Resistance = 8;
                    m_pelotonResistance = 40;
                    break;
                case 0x11:
                    Resistance = 9;
                    m_pelotonResistance = 45;
                    break;
                case 0x13:
                    Resistance = 10;
                    m_pelotonResistance = 50;
                    break;
                case 0x15:
                    Resistance = 11;
                    m_pelotonResistance = 55;
                    break;
                case 0x17:
                    Resistance = 12;
                    m_pelotonResistance = 60;
                    break;
                case 0x19:
                    Resistance = 13;
                    m_pelotonResistance = 63;
                    break;
                case 0x1b:
                    Resistance = 14;
                    m_pelotonResistance = 65;
                    break;
                case 0x1d:
                    Resistance = 15;
                    m_pelotonResistance = 68;
                case 0x1f:
                    Resistance = 16;
                    m_pelotonResistance = 70;
                    break;
                case 0x21:
                    Resistance = 17;
                    m_pelotonResistance = 75;
                    break;
                case 0x22:
                case 0x23:
                    Resistance = 18;
                    m_pelotonResistance = 80;
                    break;
                case 0x24:
                    Resistance = 19;
                    m_pelotonResistance = 85;
                    break;
                case 0x26:
                case 0x27:
                    Resistance = 20;
                    m_pelotonResistance = 100;
                    break;
                }
            }
            emit resistanceRead(Resistance.value());

            if (proform_tdf_jonseed_watt) {
                m_watts = wattsFromResistance(Resistance.value());
                if (m_watts > 3000)
                    m_watts = 0;
            }

            if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                Cadence = (((uint8_t)newValue.at(18)) * cadence_gain) + cadence_offset;
            }

            if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                Speed = (settings.value(QZSettings::proform_wheel_ratio, QZSettings::default_proform_wheel_ratio)
                             .toDouble()) *
                        ((double)Cadence.value());
            } else {
                Speed = metric::calculateSpeedFromPower(
                    watts(), Inclination.value(), Speed.value(),
                    fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
            }
        }
    }
    publishPacketMetrics(now, settings);
}

void proformbike::publishPacketMetrics(const QDateTime &now, const QSettings &settings) {
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    if (watts())
        KCal += ((metric::cyclingCaloriesPerMinute(((double)watts()), settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                now))));
    // KCal = (((uint16_t)((uint8_t)newValue.at(15)) << 8) + (uint16_t)((uint8_t) newValue.at(14)));
    Distance += ((Speed.value() / 3600000.0) *
                 ((double)lastRefreshCharacteristicChanged.msecsTo(now)));

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    lastRefreshCharacteristicChanged = now;

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        Heart = (uint8_t)KeepAwakeHelper::heart();
    else
#endif
    {
        if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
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

    emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
    emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
    emit debug(QStringLiteral("Current Calculate Distance: ") + QString::number(Distance.value()));
    emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));
    // debug("Current Distance: " + QString::number(distance));
    emit debug(QStringLiteral("Current CrankRevs: ") + QString::number(CrankRevs));
    emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime));
    emit debug(QStringLiteral("Current Watt: ") + QString::number(watts()));

    if (m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }
}

void proformbike::updateGenericFitPro() {
    // ERG and inclination remain unsupported in this experimental mode.
    requestPower = -1;
    requestInclination = -100;
    if (requestStart != -1) {
        requestStart = -1;
        if (initDone)
            emit bikeStarted();
    }
    requestStop = requestPause = -1;

    if (genericFitProFailed || !gattCommunicationChannelService ||
        m_control->state() != QLowEnergyController::DiscoveredState || (!initRequest && !genericFitProTimer.isValid()))
        return;

    if (initRequest) {
        initRequest = false;
        genericFitProSession = {};
        requestResistance = -1;
        genericFitProTimer.invalidate();
    }

    if (initDone)
        update_metrics(true, watts());
    if (!genericFitProWrites.empty()) {
        if (genericFitProTimer.hasExpired(3000))
            failGenericFitPro(QStringLiteral("timed out waiting for a complete reply"));
        return;
    }
    if (genericFitProTimer.isValid() && !genericFitProTimer.hasExpired(500))
        return;

    if (requestResistance != -1 && (!autoResistanceEnable || !initDone ||
                                   !genericFitProSession.canControlResistance() || genericFitProSession.readyForResistance())) {
        if (autoResistanceEnable && initDone && genericFitProSession.canControlResistance()) {
            const auto limit = genericFitProSession.maxResistance;
            const double level = requestResistance;
            if (std::isfinite(level) && level >= 0 && limit)
                genericFitProSession.queueResistance(static_cast<unsigned>(std::max(1.0, std::min(double(limit), std::round(level)))));
        }
        requestResistance = -1;
    }
    genericFitProWrites = genericFitProSession.request();
    genericFitProWriteIndex = 0;
    genericFitProAssembler.reset();
    genericFitProReply.clear();
    genericFitProTimer.start();
    sendGenericFitProChunk();
}

void proformbike::sendGenericFitProChunk() {
    if (genericFitProWriteIndex >= genericFitProWrites.size())
        return;

    const auto &chunk = genericFitProWrites[genericFitProWriteIndex];
    const QByteArray payload(reinterpret_cast<const char *>(chunk.data()), static_cast<int>(chunk.size()));
    emit debug(QStringLiteral("FitPro bike >> ") + payload.toHex(' '));
    gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, payload,
                                                         QLowEnergyService::WriteWithResponse);
}

void proformbike::finishGenericFitProReply() {
    if (genericFitProReply.empty() || genericFitProWriteIndex != genericFitProWrites.size())
        return;

    using Result = ProformBikeFitPro::ReadSession::Result;
    const auto result = genericFitProSession.onReply(genericFitProReply);
    genericFitProReply.clear();
    if (result == Result::Ignore)
        return;

    genericFitProWrites.clear();
    genericFitProWriteIndex = 0;
    genericFitProTimer.restart();
    if (result == Result::Unsupported) {
        failGenericFitPro(QStringLiteral("unsupported device or read command rejected"));
        return;
    }
    if (result == Result::ControlRejected)
        emit debug(QStringLiteral("FitPro bike: control rejected; continuing read-only"));
    if (result != Result::Metrics)
        return;

    const QSettings settings;
    const auto &sample = genericFitProSession.telemetry;
    Speed = genericFitProSession.speedKph();
    m_watts = sample.watts <= 3000 ? sample.watts : 0;
    if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
            .toString().startsWith(QStringLiteral("Disabled"))) {
        const double gain = settings.value(QZSettings::cadence_gain, QZSettings::default_cadence_gain).toDouble();
        const double offset = settings.value(QZSettings::cadence_offset, QZSettings::default_cadence_offset).toDouble();
        Cadence = sample.cadence == 0xffff ? 0 : sample.cadence * gain + offset;
    }
    const auto resistance = genericFitProSession.resistanceLevel();
    if (resistance) {
        max_resistance = genericFitProSession.maxResistance;
        Resistance = resistance;
        m_pelotonResistance = Resistance.value() * 100.0 / max_resistance;
        emit resistanceRead(Resistance.value());
    }

    if (m_watts == 0 || settings.value(QZSettings::proform_tdf_jonseed_watt, QZSettings::default_proform_tdf_jonseed_watt).toBool()) {
        m_watts = resistance ? wattsFromResistance(Resistance.value()) : 0;
        if (m_watts > 3000)
            m_watts = 0;
    }

    const auto now = QDateTime::currentDateTime();
    if (!initDone)
        lastRefreshCharacteristicChanged = now;
    publishPacketMetrics(now, settings);
    if (!initDone) {
        initDone = true;
        emit connectedAndDiscovered();
    }
}

void proformbike::failGenericFitPro(const QString &reason) {
    genericFitProFailed = true;
    initDone = false;
    genericFitProWrites.clear();
    genericFitProReply.clear();
    genericFitProAssembler.reset();
    genericFitProWriteIndex = 0;
    const QSettings settings;
    if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
            .toString().startsWith(QStringLiteral("Disabled")))
        Cadence = 0;
    Speed = 0;
    m_watts = 0;
    update_metrics(true, 0);
    emit debug(QStringLiteral("FitPro bike: ") + reason);
}

void proformbike::btinit() {

    QSettings settings;
    proform_studio = settings.value(QZSettings::proform_studio, QZSettings::default_proform_studio).toBool();
    proform_tdf_10 = settings.value(QZSettings::proform_tdf_10, QZSettings::default_proform_tdf_10).toBool();
    nordictrack_GX4_5_bike = settings.value(QZSettings::nordictrack_GX4_5_bike, QZSettings::default_nordictrack_GX4_5_bike).toBool();
    nordictrack_gx_2_7 = settings.value(QZSettings::nordictrack_gx_2_7, QZSettings::default_nordictrack_gx_2_7).toBool();
    proform_hybrid_trainer_PFEL03815 = settings.value(QZSettings::proform_hybrid_trainer_PFEL03815, QZSettings::default_proform_hybrid_trainer_PFEL03815).toBool();
    proform_bike_sb = settings.value(QZSettings::proform_bike_sb, QZSettings::default_proform_bike_sb).toBool();
    proform_cycle_trainer_300_ci = settings.value(QZSettings::proform_cycle_trainer_300_ci, QZSettings::default_proform_cycle_trainer_300_ci).toBool();
    proform_bike_225_csx = settings.value(QZSettings::proform_bike_225_csx, QZSettings::default_proform_bike_225_csx).toBool();
    proform_bike_325_csx = settings.value(QZSettings::proform_bike_325_csx, QZSettings::default_proform_bike_325_csx).toBool();
    proform_tour_de_france_clc = settings.value(QZSettings::proform_tour_de_france_clc, QZSettings::default_proform_tour_de_france_clc).toBool();
    proform_studio_NTEX71021 = settings.value(QZSettings::proform_studio_NTEX71021, QZSettings::default_proform_studio_NTEX71021).toBool();
    freemotion_coachbike_b22_7 = settings.value(QZSettings::freemotion_coachbike_b22_7, QZSettings::default_freemotion_coachbike_b22_7).toBool();
    proform_cycle_trainer_400 = settings.value(QZSettings::proform_cycle_trainer_400, QZSettings::default_proform_cycle_trainer_400).toBool();
    proform_bike_PFEVEX71316_1 = settings.value(QZSettings::proform_bike_PFEVEX71316_1, QZSettings::default_proform_bike_PFEVEX71316_1).toBool();
    nordictrack_gx_44_pro = settings.value(QZSettings::nordictrack_gx_44_pro, QZSettings::default_nordictrack_gx_44_pro).toBool();
    proform_bike_PFEVEX71316_0 = settings.value(QZSettings::proform_bike_PFEVEX71316_0, QZSettings::default_proform_bike_PFEVEX71316_0).toBool();
    proform_xbike = settings.value(QZSettings::proform_xbike, QZSettings::default_proform_xbike).toBool();
    proform_225_csx_PFEX32925_INT_0 = settings.value(QZSettings::proform_225_csx_PFEX32925_INT_0, QZSettings::default_proform_225_csx_PFEX32925_INT_0).toBool();
    proform_csx210 = settings.value(QZSettings::proform_csx210, QZSettings::default_proform_csx210).toBool();
    nordictrack_vr21 = settings.value(QZSettings::nordictrack_vr21, QZSettings::default_nordictrack_vr21).toBool();
    proform_bike_325_csx_PFEX439210INT_0 = settings.value(QZSettings::proform_bike_325_csx_PFEX439210INT_0, QZSettings::default_proform_bike_325_csx_PFEX439210INT_0).toBool();
    nordictrack_gx_le = settings.value(QZSettings::nordictrack_gx_le, QZSettings::default_nordictrack_gx_le).toBool();
    nordictrack_vx450 = settings.value(QZSettings::nordictrack_vx450, QZSettings::default_nordictrack_vx450).toBool();
    nordictrack_gx_4_5_pro = settings.value(QZSettings::nordictrack_gx_4_5_pro, QZSettings::default_nordictrack_gx_4_5_pro).toBool();


    if(nordictrack_GX4_5_bike || nordictrack_gx_4_5_pro)
        max_resistance = 25;
    if(nordictrack_gx_le)
        max_resistance = 10;
    if(proform_csx210)
        max_resistance = 16;
    if(nordictrack_vr21)
        max_resistance = 25;
    if (nordictrack_vx450)
        max_resistance = 20;

    if (nordictrack_vx450) {
        // Captured VX450 initialization sequence (single capture).
        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData6[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xfe, 0x02, 0x0b, 0x02};
        uint8_t initData8[] = {0xff, 0x0b, 0x02, 0x04, 0x02, 0x07, 0x02, 0x07, 0x82, 0x00,
                               0x00, 0x00, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData10[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                                0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData11[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData12[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData13[] = {0xfe, 0x02, 0x2c, 0x04};
        uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                0x00, 0x69, 0x38, 0x15, 0xe0, 0xb9, 0x90, 0x7d, 0x58, 0x39};
        uint8_t initData15[] = {0x01, 0x12, 0x18, 0xf5, 0xd0, 0xc9, 0xa0, 0x8d, 0x98, 0x69,
                                0x78, 0x75, 0x40, 0x59, 0x50, 0x5d, 0x58, 0x59, 0x58, 0x55};
        uint8_t initData16[] = {0xff, 0x08, 0x50, 0x49, 0x40, 0x60, 0x02, 0x00, 0x00, 0x50,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData17[] = {0xfe, 0x02, 0x13, 0x03};
        uint8_t initData18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x0f, 0x07, 0x0f, 0x02, 0x00,
                                0x09, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
        uint8_t initData19[] = {0xff, 0x01, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData20[] = {0xfe, 0x02, 0x13, 0x03};
        uint8_t initData21[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x0f, 0x07, 0x0f, 0x02, 0x00,
                                0x09, 0x3c, 0x96, 0x71, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
        uint8_t initData22[] = {0xff, 0x01, 0x74, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData23[] = {0xfe, 0x02, 0x11, 0x02};
        uint8_t initData24[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07, 0x0d, 0x02, 0x05,
                                0x00, 0x00, 0x00, 0x00, 0x08, 0x58, 0x02, 0x00, 0x7d, 0x00};
        uint8_t initData25[] = {0xfe, 0x02, 0x0b, 0x02};
        uint8_t initData26[] = {0xff, 0x0b, 0x02, 0x04, 0x02, 0x07, 0x07, 0x07, 0x02, 0x00,
                                0x01, 0x80, 0x91, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData27[] = {0xfe, 0x02, 0x11, 0x02};
        uint8_t initData28[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07, 0x0d, 0x02, 0x05,
                                0x00, 0x00, 0x00, 0x00, 0x08, 0x58, 0x02, 0x00, 0x7d, 0x00};
        uint8_t initData29[] = {0xfe, 0x02, 0x10, 0x02};
        uint8_t initData30[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x04,
                                0x00, 0x00, 0x00, 0x02, 0xe4, 0x1f, 0x00, 0x1e, 0x00, 0x00};

        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(205);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(225);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(115);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(295);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
        QThread::msleep(225);
        writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
        writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
        QThread::msleep(200);
        writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
        writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
        writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
        writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
        QThread::msleep(265);
        writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
        writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
        writeCharacteristic(initData19, sizeof(initData19), QStringLiteral("init"), false, false);
        QThread::msleep(230);
        writeCharacteristic(initData20, sizeof(initData20), QStringLiteral("init"), false, false);
        QThread::msleep(25);
        writeCharacteristic(initData21, sizeof(initData21), QStringLiteral("init"), false, false);
        QThread::msleep(15);
        writeCharacteristic(initData22, sizeof(initData22), QStringLiteral("init"), false, false);
        QThread::msleep(320);
        writeCharacteristic(initData23, sizeof(initData23), QStringLiteral("init"), false, false);
        writeCharacteristic(initData24, sizeof(initData24), QStringLiteral("init"), false, false);
        QThread::msleep(135);
        writeCharacteristic(initData25, sizeof(initData25), QStringLiteral("init"), false, false);
        writeCharacteristic(initData26, sizeof(initData26), QStringLiteral("init"), false, false);
        QThread::msleep(270);
        writeCharacteristic(initData27, sizeof(initData27), QStringLiteral("init"), false, false);
        QThread::msleep(45);
        writeCharacteristic(initData28, sizeof(initData28), QStringLiteral("init"), false, false);
        QThread::msleep(180);
        writeCharacteristic(initData29, sizeof(initData29), QStringLiteral("init"), false, false);
        writeCharacteristic(initData30, sizeof(initData30), QStringLiteral("init"), false, false);
    } else if (settings.value(QZSettings::proform_studio, QZSettings::default_proform_studio).toBool()) {

        max_resistance = 32;

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x08, 0x04, 0x80, 0x8c,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x08, 0x04, 0x88, 0x94,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData6[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                               0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                               0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x2c, 0x04};

        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x08, 0x28, 0x90, 0x04,
                                0x00, 0x68, 0xec, 0x62, 0xee, 0x6c, 0xf8, 0x7e, 0x0a, 0x80};
        uint8_t initData11[] = {0x01, 0x12, 0x14, 0xaa, 0x36, 0xc4, 0x70, 0xe6, 0x82, 0x38,
                                0xdc, 0x72, 0x1e, 0xbc, 0x48, 0xee, 0xba, 0x50, 0xe4, 0xba};
        uint8_t initData12[] = {0xff, 0x08, 0x46, 0x14, 0xe0, 0x88, 0x02, 0x00, 0x00, 0x66,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
        QThread::msleep(400);
     } else if (proform_225_csx_PFEX32925_INT_0) {
        max_resistance = 20;

        // Using the packet sequences from the 225 csx.c log file
        uint8_t init1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                           0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init3[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                           0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init5[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init6[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                           0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init7[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t init8[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                           0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init9[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t init10[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                            0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init11[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init12[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init13[] = {0xfe, 0x02, 0x2c, 0x04};
        uint8_t init14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07,
                            0x01, 0xde, 0x84, 0x20, 0xca, 0x72, 0x28, 0xc4, 0x76, 0x26};
        uint8_t init15[] = {0x01, 0x12, 0xec, 0x98, 0x42, 0x0a, 0xd0, 0x6c, 0x2e, 0xee,
                            0xd4, 0x90, 0x5a, 0x02, 0xf8, 0xb4, 0x66, 0x56, 0x3c, 0xe8};
        uint8_t init16[] = {0xff, 0x08, 0xd2, 0xba, 0xa0, 0xa0, 0x02, 0x00, 0x00, 0x4f,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init17[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init19[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init20[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init21[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init22[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init23[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init24[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00,
                            0x0f, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
        uint8_t init25[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x08, 0x5d, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // Write the initialization sequence
        writeCharacteristic(init1, sizeof(init1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init2, sizeof(init2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init3, sizeof(init3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init4, sizeof(init4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init5, sizeof(init5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init6, sizeof(init6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init7, sizeof(init7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init8, sizeof(init8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init9, sizeof(init9), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init10, sizeof(init10), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init11, sizeof(init11), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init12, sizeof(init12), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init13, sizeof(init13), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init14, sizeof(init14), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init15, sizeof(init15), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init16, sizeof(init16), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init17, sizeof(init17), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init18, sizeof(init18), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init19, sizeof(init19), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init20, sizeof(init20), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init21, sizeof(init21), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init22, sizeof(init22), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init23, sizeof(init23), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init24, sizeof(init24), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init25, sizeof(init25), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t init26[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init27[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init28[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init29[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init30[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init31[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init32[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init33[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init34[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init35[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init36[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                            0x0d, 0x3c, 0x96, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
        uint8_t init37[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb1, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init38[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init39[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00,
                            0x0f, 0x80, 0x08, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init40[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x05, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        writeCharacteristic(init26, sizeof(init26), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init27, sizeof(init27), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init28, sizeof(init28), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init29, sizeof(init29), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init30, sizeof(init30), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init31, sizeof(init31), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init32, sizeof(init32), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init33, sizeof(init33), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init34, sizeof(init34), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init35, sizeof(init35), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init36, sizeof(init36), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init37, sizeof(init37), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init38, sizeof(init38), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init39, sizeof(init39), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init40, sizeof(init40), QStringLiteral("init"), false, false);
        QThread::msleep(400);
    } else if (settings.value(QZSettings::proform_xbike, QZSettings::default_proform_xbike).toBool()) {
        max_resistance = 10;

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData6[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                               0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                               0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x2c, 0x04};
        uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07, 0x01, 0xdb, 0x20, 0x77, 0xc4, 0x13, 0x60, 0xb7, 0x1c, 0x7b};
        uint8_t initData11[] = {0x01, 0x12, 0xc0, 0x27, 0x84, 0xe3, 0x40, 0xa7, 0x0c, 0x9b, 0xe0, 0x77, 0xc4, 0x53, 0xa0, 0x37, 0xbc, 0x3b, 0x80, 0x07};
        uint8_t initData12[] = {0xFF, 0x08, 0x84, 0x03, 0x80, 0x88, 0x02, 0x00, 0x00, 0xEE, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData13[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData15[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData16[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t initData17[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData18[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        uint8_t xbike_pkt582[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t xbike_pkt585[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x00,
                                  0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
        uint8_t xbike_pkt588[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0x51, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t xbike_pkt594[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t xbike_pkt599[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t xbike_pkt602[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t xbike_pkt607[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t xbike_pkt610[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t xbike_pkt613[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t xbike_pkt618[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t xbike_pkt621[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t xbike_pkt624[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

               // The initialization sequence requires specific timing between messages
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt582, sizeof(xbike_pkt582), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt585, sizeof(xbike_pkt585), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt588, sizeof(xbike_pkt588), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt594, sizeof(xbike_pkt594), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt599, sizeof(xbike_pkt599), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt602, sizeof(xbike_pkt602), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt607, sizeof(xbike_pkt607), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt610, sizeof(xbike_pkt610), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt613, sizeof(xbike_pkt613), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt618, sizeof(xbike_pkt618), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt621, sizeof(xbike_pkt621), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(xbike_pkt624, sizeof(xbike_pkt624), QStringLiteral("init"), false, false);
        QThread::msleep(400);
    } else if (settings.value(QZSettings::nordictrack_gx_44_pro, QZSettings::default_nordictrack_gx_44_pro).toBool()) {
        max_resistance = 25;  // Most NordicTrack bikes use resistance range 1-25

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData6[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                               0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                               0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x2c, 0x04};
        uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                0x00, 0x22, 0x34, 0x44, 0x52, 0x6e, 0x88, 0x90, 0xbe, 0xda};
        uint8_t initData11[] = {0x01, 0x12, 0xfc, 0x1c, 0x3a, 0x56, 0x90, 0xb8, 0xc6, 0x12,
                                0x24, 0x74, 0x82, 0xde, 0x18, 0x20, 0x6e, 0xaa, 0xec, 0x2c};
        uint8_t initData12[] = {0xff, 0x08, 0x6a, 0xa6, 0x20, 0x80, 0x02, 0x00, 0x00, 0xa7,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData13[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData15[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData16[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t initData17[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData18[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // The initialization sequence requires specific timing between messages
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
        QThread::msleep(400);
    } else if (settings.value(QZSettings::proform_bike_PFEVEX71316_0, QZSettings::default_proform_bike_PFEVEX71316_0)
                   .toBool()) {
        max_resistance = 26;

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x08, 0x04, 0x80, 0x8c,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x08, 0x04, 0x88, 0x94,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData6[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                               0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                               0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x2c, 0x04};

        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x08, 0x28, 0x90, 0x04,
                                0x00, 0xc1, 0x58, 0xfd, 0x90, 0x31, 0xd0, 0x75, 0x28, 0xc1};
        uint8_t initData11[] = {0x01, 0x12, 0x78, 0x2d, 0xc0, 0x71, 0x20, 0xf5, 0x88, 0x41,
                                0x18, 0xdd, 0x90, 0x51, 0x10, 0xd5, 0x88, 0x41, 0x38, 0xed};
        uint8_t initData12[] = {0xff, 0x08, 0xa0, 0x91, 0x40, 0x78, 0x02, 0x00, 0x00, 0x11,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData13[] = {0xfe, 0x02, 0x17, 0x03};
        writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x08, 0x13, 0x02, 0x00, 
                            0x0d, 0x00, 0x10, 0x00, 0xdc, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
        writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData15[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0x6e, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData16[] = {0xfe, 0x02, 0x17, 0x03};
        writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData17[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x08, 0x13, 0x02, 0x0c,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData18[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xaa, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData19[] = {0xfe, 0x02, 0x17, 0x03};
        writeCharacteristic(initData19, sizeof(initData19), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData20[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x08, 0x13, 0x02, 0x0c,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData20, sizeof(initData20), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        uint8_t initData21[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xaa, 0x00, 0x00, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData21, sizeof(initData21), QStringLiteral("init"), false, false);
        QThread::msleep(400);

    } else if (settings.value(QZSettings::proform_tdf_10, QZSettings::default_proform_tdf_10).toBool() ||
               settings.value(QZSettings::proform_bike_PFEVEX71316_1, QZSettings::default_proform_bike_PFEVEX71316_1)
                   .toBool()) {
        max_resistance = 26;

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x08, 0x04, 0x80, 0x8c,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x08, 0x04, 0x88, 0x94,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData6[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                               0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                               0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x2c, 0x04};

        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        if (settings.value(QZSettings::proform_bike_PFEVEX71316_1, QZSettings::default_proform_bike_PFEVEX71316_1)
                .toBool()) {
            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x08, 0x28, 0x90, 0x04,
                                    0x00, 0xc1, 0x58, 0xfd, 0x90, 0x31, 0xd0, 0x75, 0x28, 0xc1};
            uint8_t initData11[] = {0x01, 0x12, 0x78, 0x2d, 0xc0, 0x71, 0x20, 0xf5, 0x88, 0x41,
                                    0x18, 0xdd, 0x90, 0x51, 0x10, 0xd5, 0x88, 0x41, 0x38, 0xed};
            uint8_t initData12[] = {0xff, 0x08, 0xa0, 0x91, 0x40, 0x88, 0x02, 0x00, 0x00, 0x21,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else {
            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x08, 0x28, 0x90, 0x04,
                                    0x00, 0x40, 0x0c, 0xca, 0x9e, 0x64, 0x38, 0xf6, 0xda, 0xa8};
            uint8_t initData11[] = {0x01, 0x12, 0x74, 0x42, 0x26, 0x0c, 0xf0, 0xae, 0xb2, 0x90,
                                    0x7c, 0x5a, 0x2e, 0x34, 0x08, 0xe6, 0xea, 0xf8, 0xc4, 0xd2};
            uint8_t initData12[] = {0xff, 0x08, 0xd6, 0xdc, 0xe0, 0x88, 0x02, 0x00, 0x00, 0x0e,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        }
    } else if (settings.value(QZSettings::proform_bike_325_csx, QZSettings::default_proform_bike_325_csx).toBool()) {
        max_resistance = 22;

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData3[] = {0xfe, 0x02, 0x08, 0x02};
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData5[] = {0xfe, 0x02, 0x08, 0x02};
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData6[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData7[] = {0xfe, 0x02, 0x0a, 0x02};
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData8[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00, 0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData9[] = {0xfe, 0x02, 0x0a, 0x02};
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData10[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00, 0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData11[] = {0xfe, 0x02, 0x08, 0x02};
        writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData12[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData13[] = {0xfe, 0x02, 0x2c, 0x04};
        writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04, 0x00, 0xd4, 0x7c, 0x1e, 0xc6, 0x60, 0x18, 0xb2, 0x62, 0x1c};
        writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData15[] = {0x01, 0x12, 0xc4, 0x76, 0x3e, 0xe8, 0xb0, 0x4a, 0x0a, 0xc4, 0x8c, 0x4e, 0x36, 0xf0, 0xa8, 0x62, 0x52, 0x0c, 0xf4, 0xa6};
        writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData16[] = {0xff, 0x08, 0x8e, 0x78, 0x60, 0x80, 0x02, 0x00, 0x00, 0xb1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData17[] = {0xfe, 0x02, 0x19, 0x03};
        writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData19[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData19, sizeof(initData19), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData20[] = {0xfe, 0x02, 0x17, 0x03};
        writeCharacteristic(initData20, sizeof(initData20), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData21[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData21, sizeof(initData21), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData22[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData22, sizeof(initData22), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData23[] = {0xfe, 0x02, 0x17, 0x03};
        writeCharacteristic(initData23, sizeof(initData23), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData24[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
        writeCharacteristic(initData24, sizeof(initData24), QStringLiteral("init"), false, false);
        QThread::msleep(400);


        uint8_t initData25[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0x51, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        writeCharacteristic(initData25, sizeof(initData25), QStringLiteral("init"), false, false);
        QThread::msleep(400);

    } else {

        uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData5[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t initData6[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                               0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData7[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                               0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t initData9[] = {0xfe, 0x02, 0x2c, 0x04};

        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
        QThread::msleep(400);

        if (settings.value(QZSettings::proform_tour_de_france_clc, QZSettings::default_proform_tour_de_france_clc)
                .toBool()) {

            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07,
                                    0x01, 0xb9, 0xf8, 0x45, 0x80, 0xc9, 0x10, 0x6d, 0xb8, 0x09};
            uint8_t initData11[] = {0x01, 0x12, 0x58, 0xa5, 0xf0, 0x59, 0xa0, 0x1d, 0x78, 0xd9,
                                    0x38, 0x85, 0xe0, 0x49, 0xd0, 0x2d, 0xb8, 0x09, 0x98, 0xe5};
            uint8_t initData12[] = {0xff, 0x08, 0x70, 0xf9, 0x40, 0x98, 0x02, 0x00, 0x00, 0xfc,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (proform_bike_sb) {
            max_resistance = 16;

            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07,
                                    0x01, 0x86, 0x64, 0x38, 0x1a, 0xfa, 0xe8, 0xcc, 0xa6, 0x9e};
            uint8_t initData11[] = {0x01, 0x12, 0x8c, 0x60, 0x52, 0x42, 0x50, 0x24, 0x3e, 0x36,
                                    0x34, 0x08, 0x0a, 0x0a, 0x38, 0x3c, 0x36, 0x2e, 0x5c, 0x50};
            uint8_t initData12[] = {0xff, 0x08, 0x42, 0x72, 0xa0, 0x88, 0x02, 0x00, 0x00, 0x0f,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (nordictrack_gx_2_7) {
            max_resistance = 20;

            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                    0x00, 0x9e, 0x84, 0x60, 0x4a, 0x32, 0x28, 0x04, 0xf6, 0xe6};
            uint8_t initData11[] = {0x01, 0x12, 0xec, 0xd8, 0xc2, 0xca, 0xd0, 0xac, 0xae, 0xae,
                                    0xd4, 0xd0, 0xda, 0xc2, 0xf8, 0xf4, 0xe6, 0x16, 0x3c, 0x28};
            uint8_t initData12[] = {0xff, 0x08, 0x52, 0x7a, 0xa0, 0x80, 0x02, 0x00, 0x00, 0x6b,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (proform_cycle_trainer_400) {
            max_resistance = 16;

            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07,
                                    0x01, 0x52, 0x74, 0x94, 0xb2, 0xde, 0x08, 0x20, 0x5e, 0x8a};
            uint8_t initData11[] = {0x01, 0x12, 0xbc, 0xec, 0x1a, 0x46, 0x90, 0xa8, 0xe6, 0x22,
                                    0x64, 0xa4, 0xe2, 0x2e, 0x98, 0xd0, 0x0e, 0x7a, 0xac, 0x1c};
            uint8_t initData12[] = {0xff, 0x08, 0x4a, 0xb6, 0x20, 0x98, 0x02, 0x00, 0x00, 0x93,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (proform_cycle_trainer_300_ci) {
            max_resistance = 16;

            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                    0x00, 0x10, 0xcc, 0x7a, 0x3e, 0xf4, 0xb8, 0x66, 0x3a, 0xf8};
            uint8_t initData11[] = {0x01, 0x12, 0xb4, 0x72, 0x46, 0x1c, 0xf0, 0xbe, 0x92, 0x40,
                                    0x3c, 0xea, 0xce, 0xa4, 0x88, 0x76, 0x4a, 0x28, 0x04, 0xe2};
            uint8_t initData12[] = {0xff, 0x08, 0xf6, 0xcc, 0xe0, 0x80, 0x02, 0x00, 0x00, 0xb5, 
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);            

            uint8_t noOpData0[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t noOpData1[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData2[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData3[] = {0xfe, 0x02, 0x19, 0x03};
            uint8_t noOpData4[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData5[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData6[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t noOpData7[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
            uint8_t noOpData8[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0x51, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData9[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t noOpData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData11[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData12[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t noOpData13[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData14[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData15[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t noOpData16[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData17[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData18[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t noOpData19[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x9e, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
            uint8_t noOpData20[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t noOpData21[] = {0xfe, 0x02, 0x11, 0x02};
            uint8_t noOpData22[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07, 0x0d, 0x02, 0x00, 0x07, 0xbc, 0x90, 0x70, 0x00, 0x00, 0x00, 0x40, 0x19, 0x00};

            writeCharacteristic(noOpData0, sizeof(noOpData0), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData1, sizeof(noOpData1), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData2, sizeof(noOpData2), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData3, sizeof(noOpData3), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData4, sizeof(noOpData4), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData5, sizeof(noOpData5), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData6, sizeof(noOpData6), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData7, sizeof(noOpData7), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData8, sizeof(noOpData8), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData9, sizeof(noOpData9), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData10, sizeof(noOpData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData11, sizeof(noOpData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData12, sizeof(noOpData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData13, sizeof(noOpData13), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData14, sizeof(noOpData14), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData15, sizeof(noOpData15), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData16, sizeof(noOpData16), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData17, sizeof(noOpData17), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData18, sizeof(noOpData18), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData19, sizeof(noOpData19), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData20, sizeof(noOpData20), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData21, sizeof(noOpData21), QStringLiteral("init"), false, false);
            QThread::msleep(400);

            writeCharacteristic(noOpData22, sizeof(noOpData22), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (nordictrack_gx_4_5_pro) {
            max_resistance = 25;

            uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07, 0x01, 0x99, 0x78, 0x65, 0x40, 0x29, 0x10, 0x0d, 0xf8, 0xe9};
            uint8_t initData15[] = {0x01, 0x12, 0xd8, 0xc5, 0xb0, 0xb9, 0xa0, 0xbd, 0xb8, 0xb9, 0xb8, 0xa5, 0xa0, 0xa9, 0xd0, 0xcd, 0xf8, 0xe9, 0x18, 0x05};
            uint8_t initData16[] = {0xff, 0x08, 0x30, 0x59, 0x40, 0x98, 0x02, 0x00, 0x00, 0x1c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData17[] = {0xfe, 0x02, 0x19, 0x03};
            uint8_t initData18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData19[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            // Execution
            writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData19, sizeof(initData19), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            
        } else if (proform_bike_225_csx) {
            max_resistance = 20;
            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07, 0x01, 0xd2, 0x74, 0x14, 0xb2, 0x5e, 0x08, 0xa0, 0x5e, 0x0a};
            uint8_t initData11[] = {0x01, 0x12, 0xbc, 0x6c, 0x1a, 0xc6, 0x90, 0x28, 0xe6, 0xa2, 0x64, 0x24, 0xe2, 0xae, 0x98, 0x50, 0x0e, 0xfa, 0xac, 0x9c};
            uint8_t initData12[] = {0xff, 0x08, 0x4a, 0x36, 0x20, 0x98, 0x02, 0x00, 0x00, 0x13, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (proform_hybrid_trainer_PFEL03815) {
            max_resistance = 16;
            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                    0x00, 0xb8, 0xac, 0x92, 0x8e, 0x7c, 0x78, 0x6e, 0x6a, 0x50};
            uint8_t initData11[] = {0x01, 0x12, 0x54, 0x5a, 0x56, 0x54, 0x70, 0x76, 0x62, 0x68,
                                    0x9c, 0x82, 0xbe, 0xac, 0xc8, 0xfe, 0x1a, 0x00, 0x24, 0x4a};
            uint8_t initData12[] = {0xff, 0x08, 0x66, 0x84, 0xe0, 0x80, 0x02, 0x00, 0x00, 0x8d,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (proform_csx210) {
            // ProForm CSX210 initialization sequence with 16 max resistance

            uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
            uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                                   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData3[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                                   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                                   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData5[] = {0xfe, 0x02, 0x0b, 0x02};
            uint8_t initData6[] = {0xff, 0x0b, 0x02, 0x04, 0x02, 0x07, 0x02, 0x07, 0x82, 0x00,
                                   0x00, 0x00, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData7[] = {0xfe, 0x02, 0x0a, 0x02};
            uint8_t initData8[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                                   0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData9[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                                   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData10[] = {0xfe, 0x02, 0x2c, 0x04};

                   // Execute initial setup sequence
            writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);

                   // Main initialization sequence
            uint8_t initData11[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                    0x00, 0xb2, 0xf4, 0x34, 0x72, 0xbe, 0x08, 0x40, 0x9e, 0xea};
            uint8_t initData12[] = {0x01, 0x12, 0x3c, 0x8c, 0xda, 0x26, 0x90, 0xc8, 0x26, 0x82,
                                    0xe4, 0x44, 0xa2, 0x0e, 0x98, 0xf0, 0x4e, 0xda, 0x2c, 0xbc};
            uint8_t initData13[] = {0xff, 0x08, 0x0a, 0x96, 0x20, 0x80, 0x02, 0x00, 0x00, 0x17,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
            QThread::msleep(400);

                   // Service discovery and configuration sequence
            uint8_t initData14[] = {0xfe, 0x02, 0x19, 0x03};
            uint8_t initData15[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData16[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData17[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t initData18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData19[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData20[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                    0x0d, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
            uint8_t initData21[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0x51, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData19, sizeof(initData19), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData20, sizeof(initData20), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData21, sizeof(initData21), QStringLiteral("init"), false, false);
            QThread::msleep(400);

                   // Additional configuration and status frames
            uint8_t initData22[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                    0x0d, 0x3c, 0x96, 0x71, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            uint8_t initData23[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xfd, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData24[] = {0xfe, 0x02, 0x11, 0x02};
            uint8_t initData25[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07, 0x0d, 0x02, 0x05,
                                    0x00, 0x00, 0x00, 0x00, 0x08, 0x58, 0x02, 0x00, 0x7d, 0x00};

            writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData22, sizeof(initData22), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData23, sizeof(initData23), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData24, sizeof(initData24), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData25, sizeof(initData25), QStringLiteral("init"), false, false);
            QThread::msleep(400);

                   // Final status and configuration frames
            uint8_t initData26[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                    0x0d, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData27[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0xb9, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData28[] = {0xfe, 0x02, 0x10, 0x02};
            uint8_t initData29[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x04,
                                    0x00, 0x00, 0x00, 0x02, 0x98, 0x21, 0x00, 0xd4, 0x00, 0x00};
            uint8_t initData30[] = {0xfe, 0x02, 0x10, 0x02};
            uint8_t initData31[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x05,
                                    0x00, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x2b, 0x00, 0x00};
            uint8_t initData32[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t initData33[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData34[] = {0xff, 0x05, 0x00, 0x80, 0x00, 0x00, 0xa8, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            uint8_t initData35[] = {0xfe, 0x02, 0x17, 0x03};
            uint8_t initData36[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                    0x0d, 0x3c, 0x96, 0x71, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            uint8_t initData37[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x81, 0xfd, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData28, sizeof(initData28), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData29, sizeof(initData29), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData26, sizeof(initData26), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData27, sizeof(initData27), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData30, sizeof(initData30), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData31, sizeof(initData31), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData32, sizeof(initData32), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData33, sizeof(initData33), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData34, sizeof(initData34), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData35, sizeof(initData35), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData36, sizeof(initData36), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData37, sizeof(initData37), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (nordictrack_vr21) {
          // NordicTrack VR21 initialization sequence with 25 max resistance
  
          uint8_t initData1[] = {0xfe, 0x02, 0x08, 0x02};
          uint8_t initData2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87,
                                 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData3[] = {0xfe, 0x02, 0x08, 0x02};
          uint8_t initData4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b,
                                 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData5[] = {0xfe, 0x02, 0x08, 0x02};
          uint8_t initData6[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93,
                                 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData7[] = {0xfe, 0x02, 0x0a, 0x02};
          uint8_t initData8[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x82, 0x00,
                                 0x00, 0x8a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData9[] = {0xfe, 0x02, 0x0a, 0x02};
          uint8_t initData10[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00,
                                  0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData11[] = {0xfe, 0x02, 0x08, 0x02};
          uint8_t initData12[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData13[] = {0xfe, 0x02, 0x2c, 0x04};
          uint8_t initData14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x04,
                                  0x00, 0xda, 0xd4, 0xcc, 0xc2, 0xc6, 0xc8, 0xc8, 0xce, 0xc2};
          uint8_t initData15[] = {0x01, 0x12, 0xdc, 0xd4, 0xea, 0xfe, 0x10, 0x00, 0x36, 0x2a,
                                  0x44, 0x7c, 0x92, 0xb6, 0xd8, 0xf8, 0x1e, 0x32, 0x4c, 0x64};
          uint8_t initData16[] = {0xff, 0x08, 0xba, 0xce, 0x20, 0x80, 0x02, 0x00, 0x00, 0xef,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData17[] = {0xfe, 0x02, 0x19, 0x03};
          uint8_t initData18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData19[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData20[] = {0xfe, 0x02, 0x17, 0x03};
          uint8_t initData21[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData22[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData23[] = {0xfe, 0x02, 0x17, 0x03};
          uint8_t initData24[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData25[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData26[] = {0xfe, 0x02, 0x17, 0x03};
          uint8_t initData27[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                  0x0d, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
          uint8_t initData28[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x10, 0x51, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
          uint8_t initData29[] = {0xfe, 0x02, 0x17, 0x03};
          uint8_t initData30[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00,
                                  0x0d, 0x3c, 0x9e, 0x31, 0x00, 0x00, 0x40, 0x40, 0x00, 0x80};
          uint8_t initData31[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xb9, 0x00, 0x00, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  
          // Execute initialization sequence
          writeCharacteristic(initData1, sizeof(initData1), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData2, sizeof(initData2), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData3, sizeof(initData3), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData4, sizeof(initData4), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData5, sizeof(initData5), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData6, sizeof(initData6), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData7, sizeof(initData7), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData8, sizeof(initData8), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData9, sizeof(initData9), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData13, sizeof(initData13), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData14, sizeof(initData14), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData15, sizeof(initData15), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData16, sizeof(initData16), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData17, sizeof(initData17), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData18, sizeof(initData18), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData19, sizeof(initData19), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData20, sizeof(initData20), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData21, sizeof(initData21), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData22, sizeof(initData22), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData23, sizeof(initData23), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData24, sizeof(initData24), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData25, sizeof(initData25), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData26, sizeof(initData26), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData27, sizeof(initData27), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData28, sizeof(initData28), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData29, sizeof(initData29), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData30, sizeof(initData30), QStringLiteral("init"), false, false);
          QThread::msleep(400);
          writeCharacteristic(initData31, sizeof(initData31), QStringLiteral("init"), false, false);
          QThread::msleep(400);
        } else if (nordictrack_gx_le) {
            max_resistance = 10;
            // Initialization captured from iFit HCI snoop for NordicTrack GX LE.
            const uint8_t gxLeInit1[] = {0xfe, 0x02, 0x08, 0x02};
            const uint8_t gxLeInit2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit3[] = {0xfe, 0x02, 0x08, 0x02};
            const uint8_t gxLeInit4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit5[] = {0xfe, 0x02, 0x08, 0x02};
            const uint8_t gxLeInit6[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit7[] = {0xfe, 0x02, 0x0b, 0x02};
            const uint8_t gxLeInit8[] = {0xff, 0x0b, 0x02, 0x04, 0x02, 0x07, 0x02, 0x07, 0x82, 0x00, 0x00, 0x00, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit9[] = {0xfe, 0x02, 0x0a, 0x02};
            const uint8_t gxLeInit10[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00, 0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit11[] = {0xfe, 0x02, 0x08, 0x02};
            const uint8_t gxLeInit12[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit13[] = {0xfe, 0x02, 0x2c, 0x04};
            const uint8_t gxLeInit14[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07, 0x01, 0xaa, 0x94, 0x7c, 0x62, 0x56, 0x48, 0x38, 0x2e, 0x12};
            const uint8_t gxLeInit15[] = {0x01, 0x12, 0x1c, 0x04, 0x0a, 0x0e, 0x10, 0x10, 0x16, 0x1a, 0x04, 0x0c, 0x32, 0x26, 0x58, 0x48, 0x7e, 0x62, 0x8c, 0xb4};
            const uint8_t gxLeInit16[] = {0xff, 0x08, 0xda, 0xfe, 0x20, 0xa0, 0x02, 0x00, 0x00, 0x43, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit17[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLeInit18[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit19[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit20[] = {0xfe, 0x02, 0x17, 0x03};
            const uint8_t gxLeInit21[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit22[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit23[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLeInit24[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
            const uint8_t gxLeInit25[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x08, 0x5d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit26[] = {0xfe, 0x02, 0x11, 0x02};
            const uint8_t gxLeInit27[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07, 0x0d, 0x02, 0x05, 0x00, 0x00, 0x00, 0x00, 0x08, 0x58, 0x02, 0x00, 0x7d, 0x00};
            const uint8_t gxLeInit28[] = {0xfe, 0x02, 0x11, 0x02};
            const uint8_t gxLeInit29[] = {0xff, 0x11, 0x02, 0x04, 0x02, 0x0d, 0x07, 0x0d, 0x02, 0x05, 0x00, 0x00, 0x00, 0x00, 0x08, 0x58, 0x02, 0x00, 0x7d, 0x00};
            const uint8_t gxLeInit30[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLeInit31[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit32[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit33[] = {0xfe, 0x02, 0x10, 0x02};
            const uint8_t gxLeInit34[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x04, 0x00, 0x00, 0x00, 0x02, 0xe4, 0x1f, 0x00, 0x1e, 0x00, 0x00};
            const uint8_t gxLeInit35[] = {0xfe, 0x02, 0x17, 0x03};
            const uint8_t gxLeInit36[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            const uint8_t gxLeInit37[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit38[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLeInit39[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit40[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit41[] = {0xfe, 0x02, 0x0c, 0x02};
            const uint8_t gxLeInit42[] = {0xff, 0x0c, 0x02, 0x04, 0x02, 0x08, 0x07, 0x08, 0x02, 0x00, 0x02, 0x00, 0x10, 0x23, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit43[] = {0xfe, 0x02, 0x17, 0x03};
            const uint8_t gxLeInit44[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            const uint8_t gxLeInit45[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit46[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLeInit47[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit48[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit49[] = {0xfe, 0x02, 0x0c, 0x02};
            const uint8_t gxLeInit50[] = {0xff, 0x0c, 0x02, 0x04, 0x02, 0x08, 0x07, 0x08, 0x02, 0x00, 0x02, 0x00, 0x10, 0x23, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit51[] = {0xfe, 0x02, 0x17, 0x03};
            const uint8_t gxLeInit52[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            const uint8_t gxLeInit53[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit54[] = {0xfe, 0x02, 0x19, 0x03};
            const uint8_t gxLeInit55[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit56[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            const uint8_t gxLeInit57[] = {0xfe, 0x02, 0x17, 0x03};
            const uint8_t gxLeInit58[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
            const uint8_t gxLeInit59[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(gxLeInit1, sizeof(gxLeInit1), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit2, sizeof(gxLeInit2), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit3, sizeof(gxLeInit3), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit4, sizeof(gxLeInit4), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit5, sizeof(gxLeInit5), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit6, sizeof(gxLeInit6), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit7, sizeof(gxLeInit7), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit8, sizeof(gxLeInit8), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit9, sizeof(gxLeInit9), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit10, sizeof(gxLeInit10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit11, sizeof(gxLeInit11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit12, sizeof(gxLeInit12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit13, sizeof(gxLeInit13), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit14, sizeof(gxLeInit14), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit15, sizeof(gxLeInit15), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit16, sizeof(gxLeInit16), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit17, sizeof(gxLeInit17), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit18, sizeof(gxLeInit18), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit19, sizeof(gxLeInit19), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit20, sizeof(gxLeInit20), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit21, sizeof(gxLeInit21), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit22, sizeof(gxLeInit22), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit23, sizeof(gxLeInit23), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit24, sizeof(gxLeInit24), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit25, sizeof(gxLeInit25), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit26, sizeof(gxLeInit26), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit27, sizeof(gxLeInit27), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit28, sizeof(gxLeInit28), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit29, sizeof(gxLeInit29), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit30, sizeof(gxLeInit30), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit31, sizeof(gxLeInit31), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit32, sizeof(gxLeInit32), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit33, sizeof(gxLeInit33), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit34, sizeof(gxLeInit34), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit35, sizeof(gxLeInit35), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit36, sizeof(gxLeInit36), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit37, sizeof(gxLeInit37), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit38, sizeof(gxLeInit38), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit39, sizeof(gxLeInit39), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit40, sizeof(gxLeInit40), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit41, sizeof(gxLeInit41), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit42, sizeof(gxLeInit42), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit43, sizeof(gxLeInit43), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit44, sizeof(gxLeInit44), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit45, sizeof(gxLeInit45), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit46, sizeof(gxLeInit46), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit47, sizeof(gxLeInit47), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit48, sizeof(gxLeInit48), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit49, sizeof(gxLeInit49), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit50, sizeof(gxLeInit50), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit51, sizeof(gxLeInit51), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit52, sizeof(gxLeInit52), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit53, sizeof(gxLeInit53), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit54, sizeof(gxLeInit54), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit55, sizeof(gxLeInit55), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit56, sizeof(gxLeInit56), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit57, sizeof(gxLeInit57), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit58, sizeof(gxLeInit58), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(gxLeInit59, sizeof(gxLeInit59), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        } else if (proform_bike_325_csx_PFEX439210INT_0) {
        // ProForm 325 CSX PFEX439210INT.0 initialization sequence
        max_resistance = 22;

        // Initialization frames extracted from btsnoop log (frames 630-1700)
        uint8_t init1[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init2[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init3[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init4[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init5[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init6[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init7[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init8[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x81, 0x87, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init9[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init10[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x80, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init11[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init12[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x07, 0x04, 0x88, 0x93, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init13[] = {0xfe, 0x02, 0x0b, 0x02};
        uint8_t init14[] = {0xff, 0x0b, 0x02, 0x04, 0x02, 0x07, 0x02, 0x07, 0x82, 0x00, 0x00, 0x00, 0x8b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init15[] = {0xfe, 0x02, 0x0a, 0x02};
        uint8_t init16[] = {0xff, 0x0a, 0x02, 0x04, 0x02, 0x06, 0x02, 0x06, 0x84, 0x00, 0x00, 0x8c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init17[] = {0xfe, 0x02, 0x08, 0x02};
        uint8_t init18[] = {0xff, 0x08, 0x02, 0x04, 0x02, 0x04, 0x02, 0x04, 0x95, 0x9b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init19[] = {0xfe, 0x02, 0x2c, 0x04};
        uint8_t init20[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07, 0x01, 0xba, 0x54, 0xec, 0x82, 0x26, 0xc8, 0x68, 0x0e, 0xa2};
        uint8_t init21[] = {0x01, 0x12, 0x5c, 0xf4, 0xaa, 0x5e, 0x10, 0xa0, 0x76, 0x0a, 0xc4, 0x9c, 0x52, 0x16, 0xd8, 0x98, 0x5e, 0x12, 0xcc, 0x84};
        uint8_t init22[] = {0xff, 0x08, 0x7a, 0x2e, 0x20, 0x98, 0x02, 0x00, 0x00, 0x2b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init23[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init24[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init25[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init26[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init27[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init28[] = {0xff, 0x05, 0x00, 0x80, 0x01, 0x00, 0xa9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init29[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init30[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x00, 0x10, 0x00, 0xc0, 0x1c, 0x4c, 0x00, 0x00, 0xe0};
        uint8_t init31[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x08, 0x5d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init32[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init33[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
        uint8_t init34[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init35[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init36[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init37[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init38[] = {0xfe, 0x02, 0x10, 0x02};
        uint8_t init39[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x04, 0x00, 0x00, 0x00, 0x02, 0xe4, 0x1f, 0x00, 0x1e, 0x00, 0x00};
        uint8_t init40[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init41[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init42[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init43[] = {0xfe, 0x02, 0x10, 0x02};
        uint8_t init44[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x05, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x2a, 0x00, 0x00};
        uint8_t init45[] = {0xfe, 0x02, 0x0c, 0x02};
        uint8_t init46[] = {0xff, 0x0c, 0x02, 0x04, 0x02, 0x08, 0x07, 0x08, 0x02, 0x00, 0x02, 0x00, 0x10, 0x23, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init47[] = {0xfe, 0x02, 0x10, 0x02};
        uint8_t init48[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x04, 0x00, 0x00, 0x00, 0x02, 0xe4, 0x1f, 0x00, 0x1e, 0x00, 0x00};
        uint8_t init49[] = {0xfe, 0x02, 0x10, 0x02};
        uint8_t init50[] = {0xff, 0x10, 0x02, 0x04, 0x02, 0x0c, 0x07, 0x0c, 0x02, 0x05, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x2a, 0x00, 0x00};
        uint8_t init51[] = {0xfe, 0x02, 0x17, 0x03};
        uint8_t init52[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x13, 0x07, 0x13, 0x02, 0x00, 0x0d, 0x3c, 0x96, 0x31, 0x00, 0x10, 0x40, 0x40, 0x00, 0x80};
        uint8_t init53[] = {0xff, 0x05, 0x00, 0x00, 0x00, 0x85, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init54[] = {0xfe, 0x02, 0x0c, 0x02};
        uint8_t init55[] = {0xff, 0x0c, 0x02, 0x04, 0x02, 0x08, 0x07, 0x08, 0x02, 0x00, 0x02, 0x00, 0x10, 0x23, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init56[] = {0xfe, 0x02, 0x19, 0x03};
        uint8_t init57[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x15, 0x07, 0x15, 0x02, 0x00, 0x0f, 0x80, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        uint8_t init58[] = {0xff, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x10, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

        // Write initialization sequence
        writeCharacteristic(init1, sizeof(init1), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init2, sizeof(init2), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init3, sizeof(init3), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init4, sizeof(init4), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init5, sizeof(init5), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init6, sizeof(init6), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init7, sizeof(init7), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init8, sizeof(init8), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init9, sizeof(init9), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init10, sizeof(init10), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init11, sizeof(init11), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init12, sizeof(init12), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init13, sizeof(init13), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init14, sizeof(init14), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init15, sizeof(init15), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init16, sizeof(init16), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init17, sizeof(init17), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init18, sizeof(init18), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init19, sizeof(init19), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init20, sizeof(init20), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init21, sizeof(init21), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init22, sizeof(init22), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init23, sizeof(init23), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init24, sizeof(init24), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init25, sizeof(init25), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init26, sizeof(init26), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init27, sizeof(init27), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init28, sizeof(init28), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init29, sizeof(init29), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init30, sizeof(init30), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init31, sizeof(init31), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init32, sizeof(init32), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init33, sizeof(init33), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init34, sizeof(init34), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init35, sizeof(init35), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init36, sizeof(init36), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init37, sizeof(init37), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init38, sizeof(init38), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init39, sizeof(init39), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init40, sizeof(init40), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init41, sizeof(init41), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init42, sizeof(init42), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init43, sizeof(init43), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init44, sizeof(init44), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init45, sizeof(init45), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init46, sizeof(init46), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init47, sizeof(init47), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init48, sizeof(init48), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init49, sizeof(init49), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init50, sizeof(init50), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init51, sizeof(init51), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init52, sizeof(init52), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init53, sizeof(init53), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init54, sizeof(init54), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init55, sizeof(init55), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init56, sizeof(init56), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init57, sizeof(init57), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        writeCharacteristic(init58, sizeof(init58), QStringLiteral("init"), false, false);
        QThread::msleep(400);
        } else {

            uint8_t initData10[] = {0x00, 0x12, 0x02, 0x04, 0x02, 0x28, 0x07, 0x28, 0x90, 0x07,
                                    0x01, 0x10, 0xcc, 0x7a, 0x3e, 0xf4, 0xb8, 0x66, 0x3a, 0xf8};
            uint8_t initData11[] = {0x01, 0x12, 0xb4, 0x72, 0x46, 0x1c, 0xf0, 0xbe, 0x92, 0x40,
                                    0x3c, 0xea, 0xce, 0xa4, 0x88, 0x76, 0x4a, 0x28, 0x04, 0xe2};
            uint8_t initData12[] = {0xff, 0x08, 0xf6, 0xcc, 0xe0, 0x98, 0x02, 0x00, 0x00, 0xd1,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

            writeCharacteristic(initData10, sizeof(initData10), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData11, sizeof(initData11), QStringLiteral("init"), false, false);
            QThread::msleep(400);
            writeCharacteristic(initData12, sizeof(initData12), QStringLiteral("init"), false, false);
            QThread::msleep(400);
        }
    }

    initDone = true;
}

void proformbike::stateChanged(QLowEnergyService::ServiceState state) {
    if (genericFitPro && sender() != gattCommunicationChannelService)
        return;

    QBluetoothUuid _gattWriteCharacteristicId(QStringLiteral("00001534-1412-efde-1523-785feabcd123"));
    QBluetoothUuid _gattNotify1CharacteristicId(QStringLiteral("00001535-1412-efde-1523-785feabcd123"));

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    if (state == QLowEnergyService::ServiceDiscovered) {
        // qDebug() << gattCommunicationChannelService->characteristics();

        gattWriteCharacteristic = gattCommunicationChannelService->characteristic(_gattWriteCharacteristicId);
        gattNotify1Characteristic = gattCommunicationChannelService->characteristic(_gattNotify1CharacteristicId);
        if (genericFitPro &&
            (!gattWriteCharacteristic.isValid() || !gattNotify1Characteristic.isValid() ||
             !gattWriteCharacteristic.properties().testFlag(QLowEnergyCharacteristic::Write) ||
             !gattNotify1Characteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid())) {
            failGenericFitPro(QStringLiteral("required GATT characteristics unavailable"));
            return;
        }
        Q_ASSERT(gattWriteCharacteristic.isValid());
        Q_ASSERT(gattNotify1Characteristic.isValid());

        // establish hook into notifications
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, this,
                &proformbike::characteristicChanged);
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, this,
                &proformbike::characteristicWritten);
        connect(gattCommunicationChannelService,
                static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &proformbike::errorService);
        connect(gattCommunicationChannelService, &QLowEnergyService::descriptorWritten, this,
                &proformbike::descriptorWritten);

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
                emit debug(QStringLiteral("creating virtual bike interface..."));
                auto virtualBike =
                    new virtualbike(this, noWriteResistance, noHeartService, bikeResistanceOffset, bikeResistanceGain);
                // connect(virtualBike,&virtualbike::debug ,this,&proformbike::debug);
                connect(virtualBike, &virtualbike::changeInclination, this, &proformbike::changeInclination);
                this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
            }
        }
        firstStateChanged = 1;
        // ********************************************************************************************************

        QByteArray descriptor;
        descriptor.append((char)0x01);
        descriptor.append((char)0x00);
        gattCommunicationChannelService->writeDescriptor(
            gattNotify1Characteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
    }
}

void proformbike::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));

    if (genericFitPro) {
        if (sender() == gattCommunicationChannelService &&
            descriptor == gattNotify1Characteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration) &&
            newValue == QByteArray::fromHex("0100")) {
            initRequest = true;
        }
        return;
    }
    initRequest = true;
    emit connectedAndDiscovered();
}

void proformbike::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
    if (!genericFitPro || sender() != gattCommunicationChannelService || characteristic != gattWriteCharacteristic ||
        genericFitProWriteIndex >= genericFitProWrites.size())
        return;

    const auto &chunk = genericFitProWrites[genericFitProWriteIndex];
    if (newValue != QByteArray(reinterpret_cast<const char *>(chunk.data()), static_cast<int>(chunk.size()))) {
        failGenericFitPro(QStringLiteral("unexpected BLE write acknowledgement"));
        return;
    }
    ++genericFitProWriteIndex;
    sendGenericFitProChunk();
    finishGenericFitProReply();
}

void proformbike::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

    QBluetoothUuid _gattCommunicationChannelServiceId(QStringLiteral("00001533-1412-efde-1523-785feabcd123"));

    gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId);
    if (genericFitPro && !gattCommunicationChannelService) {
        failGenericFitPro(QStringLiteral("FitPro service unavailable"));
        return;
    }
    connect(gattCommunicationChannelService, &QLowEnergyService::stateChanged, this, &proformbike::stateChanged);
    gattCommunicationChannelService->discoverDetails();
}

void proformbike::errorService(QLowEnergyService::ServiceError err) {
    if (genericFitPro && sender() == gattCommunicationChannelService &&
        (err == QLowEnergyService::CharacteristicWriteError || err == QLowEnergyService::DescriptorWriteError)) {
        failGenericFitPro(QStringLiteral("BLE write failed"));
    }
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("proformbike::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void proformbike::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("proformbike::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void proformbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + " (" + device.address().toString() + ')');
    // if (device.name().startsWith(QStringLiteral("I_EB")))
    {
        bluetoothDevice = device;

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &proformbike::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &proformbike::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &proformbike::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &proformbike::controllerStateChanged);

        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, [this](QLowEnergyController::Error error) {
                    Q_UNUSED(error);
                    Q_UNUSED(this);
                    emit debug(QStringLiteral("Cannot connect to remote device."));
                    emit disconnected();
                });
        connect(m_control, &QLowEnergyController::connected, this, [this]() {
            Q_UNUSED(this);
            emit debug(QStringLiteral("Controller connected. Search services..."));
            m_control->discoverServices();
        });
        connect(m_control, &QLowEnergyController::disconnected, this, [this]() {
            Q_UNUSED(this);
            emit debug(QStringLiteral("LowEnergy controller disconnected"));
            emit disconnected();
        });

        // Connect
        m_control->connectToDevice();
        return;
    }
}

bool proformbike::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState && (!genericFitPro || initDone);
}

uint16_t proformbike::watts() {
    if (currentCadence().value() == 0) {
        return 0;
    }

    return m_watts;
}

void proformbike::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");
        if (genericFitPro) {
            failGenericFitPro(QStringLiteral("disconnected"));
            initRequest = false;
            genericFitProFailed = false;
            genericFitProTimer.invalidate();
        }
        initDone = false;
        connectBackLater();
    }
}
