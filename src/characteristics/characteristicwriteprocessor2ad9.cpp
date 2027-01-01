#include "characteristicwriteprocessor2ad9.h"
#include "devices/elliptical.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "treadmill.h"
#include <QSettings>
#include <QtMath>

CharacteristicWriteProcessor2AD9::CharacteristicWriteProcessor2AD9(double bikeResistanceGain,
                                                                   int8_t bikeResistanceOffset, bluetoothdevice *bike,
                                                                   CharacteristicNotifier2AD9 *notifier,
                                                                   QObject *parent)
    : CharacteristicWriteProcessor(bikeResistanceGain, bikeResistanceOffset, bike, parent), notifier(notifier) {}

int CharacteristicWriteProcessor2AD9::writeProcess(quint16 uuid, const QByteArray &data, QByteArray &reply) {
    if (data.size()) {
        BLUETOOTH_TYPE dt = Bike->deviceType();
        QSettings settings;
        char cmd = data.at(0);
        if (cmd == FTMS_SET_TARGET_POWER) {
            settings.setValue(QZSettings::zwift_erg, true);
        } else if (cmd == FTMS_SET_TARGET_INCLINATION ||
                   cmd == FTMS_SET_TARGET_RESISTANCE_LEVEL ||
                   cmd == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) {
            settings.setValue(QZSettings::zwift_erg, false);
        }
        if (dt == TREADMILL && cmd == FTMS_STOP_PAUSE) {
            quint8 result = FTMS_INVALID_PARAMETER;
            if (data.size() == 2 && (data.at(1) == 0x01 || data.at(1) == 0x02)) {
                const bool pause = data.at(1) == 0x02;
                // External workout completion follows the existing training-program end policy.
                // Keep Pause and manual/physical Stop independent of this preference.
                if (!pause && !settings.value(QZSettings::trainprogram_stop_at_end,
                                              QZSettings::default_trainprogram_stop_at_end).toBool()) {
                    // Preserve the legacy successful acknowledgement without any physical Stop.
                    result = FTMS_SUCCESS;
                    qDebug() << "FTMS treadmill stop ignored: Stop Treadmill at the End disabled";
                } else if (static_cast<treadmill *>(Bike)->requestFtmsStop(pause)) {
                    result = FTMS_SUCCESS;
                    emit ftmsCharacteristicChanged(QLowEnergyCharacteristic(), data);
                    qDebug() << "FTMS treadmill stop/pause queued" << quint8(data.at(1));
                } else {
                    result = FTMS_NOT_SUPPORTED;
                }
            }
            reply.append(quint8(FTMS_RESPONSE_CODE));
            reply.append(quint8(FTMS_STOP_PAUSE));
            reply.append(result);
            if (notifier)
                notifier->answer = reply;
            return CP_OK;
        }
        if (dt == BIKE || dt == ROWING) {
            emit ftmsCharacteristicChanged(QLowEnergyCharacteristic(), data);
            if (cmd == FTMS_SET_TARGET_RESISTANCE_LEVEL) {

                // Set Target Resistance
                changeResistanceLevel(data.at(1));
                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((quint8)FTMS_SET_TARGET_RESISTANCE_LEVEL);
                reply.append((quint8)FTMS_SUCCESS);
            } else if (cmd == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) // simulation parameter

            {
                qDebug() << QStringLiteral("indoor bike simulation parameters");
                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((quint8)FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS);
                reply.append((quint8)FTMS_SUCCESS);

                int16_t iresistance = (((uint8_t)data.at(3)) + (data.at(4) << 8));
                uint8_t crr = data.at(5);
                uint8_t cw = data.at(6);
                changeSlope(iresistance, crr, cw);
            } else if (cmd == FTMS_SET_TARGET_POWER) // erg mode

            {
                qDebug() << QStringLiteral("erg mode");
                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((quint8)FTMS_SET_TARGET_POWER);
                reply.append((quint8)FTMS_SUCCESS);

                uint16_t power = (((uint8_t)data.at(1)) + (data.at(2) << 8));
                changePowerFromApp(power);
            } else if (cmd == FTMS_START_RESUME) {
                qDebug() << QStringLiteral("start simulation!");

                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((quint8)FTMS_START_RESUME);
                reply.append((quint8)FTMS_SUCCESS);
            } else if (cmd == FTMS_STOP_PAUSE) {
                qDebug() << QStringLiteral("stop/pause simulation! ignoring it");

                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((quint8)FTMS_STOP_PAUSE);
                reply.append((quint8)FTMS_SUCCESS);
            } else if (cmd == FTMS_REQUEST_CONTROL) {
                qDebug() << QStringLiteral("control requested");

                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((char)FTMS_REQUEST_CONTROL);
                reply.append((quint8)FTMS_SUCCESS);
            } else {
                qDebug() << QStringLiteral("not supported");

                reply.append((quint8)FTMS_RESPONSE_CODE);
                reply.append((quint8)cmd);
                reply.append((quint8)FTMS_NOT_SUPPORTED);
            }
        } else if (dt == TREADMILL || dt == ELLIPTICAL) {
            // Forward FTMS writes (including Start/Stop) to listeners for treadmill/elliptical devices.
            emit ftmsCharacteristicChanged(QLowEnergyCharacteristic(), data);
            // Target values are little-endian bytes, including high-bit speed
            // fractions and signed inclination. Do not sign-extend the low byte.
            uint8_t a, b;
            if ((char)data.at(0) == 0x02) {
                // Set Target Speed
                a = data.at(1);
                b = data.at(2);

                uint16_t uspeed = a + (((uint16_t)b) << 8);
                double requestSpeed = (double)uspeed / 100.0;
                if (dt == TREADMILL) {
                    ((treadmill *)Bike)->changeSpeed(requestSpeed);
                }
                qDebug() << QStringLiteral("new requested speed ") + QString::number(requestSpeed);
            } else if ((char)data.at(0) == 0x03) // Set Target Inclination
            {
                a = data.at(1);
                b = data.at(2);

                int16_t sincline = a + (((int16_t)b) << 8);
                double requestIncline = (double)sincline / 10.0;

                if (dt == TREADMILL) {
                    auto *belt = static_cast<treadmill *>(Bike);
                    if (!belt->consumeVirtualGrade(requestIncline))
                        belt->changeInclination(requestIncline, requestIncline);
                }
                // Resistance as incline on Sole E95s Elliptical #419
                else if (dt == ELLIPTICAL) {
                    if(((elliptical *)Bike)->inclinationAvailableByHardware())
                        ((elliptical *)Bike)->changeInclination(requestIncline, requestIncline);
                    else
                        changeSlope(requestIncline * 100.0, 33, 34);
                }
                qDebug() << "new requested incline " + QString::number(requestIncline);
            } else if ((char)data.at(0) == 0x07) // Start request
            {
                // Bike->start();
                qDebug() << QStringLiteral("request to start");
            } else if ((char)data.at(0) == 0x08) // Stop request
            {
                // Elliptical behavior is unchanged; treadmill Stop is handled above.
                qDebug() << QStringLiteral("request to stop");
            } else if ((char)data.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) // simulation parameter
            {
                qDebug() << QStringLiteral("indoor bike simulation parameters");
                int16_t iresistance = (((uint8_t)data.at(3)) + (data.at(4) << 8));
                uint8_t crr = data.at(5);
                uint8_t cw = data.at(6);
                changeSlope(iresistance, crr, cw);
            }
            reply.append((quint8)FTMS_RESPONSE_CODE);
            reply.append((quint8)data.at(0));
            reply.append((quint8)FTMS_SUCCESS);
        }
        if (notifier) {
            notifier->answer = reply;
        }
        return CP_OK;
    } else
        return CP_INVALID;
}

void CharacteristicWriteProcessor2AD9::changeResistanceLevel(resistance_t level) {
    QSettings settings;
    bool force_resistance =
        settings.value(QZSettings::virtualbike_forceresistance, QZSettings::default_virtualbike_forceresistance)
            .toBool();
    bool erg_mode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();
    resistance_t uresistance = level / 10;
    if (force_resistance && !erg_mode) {
        if (Bike->deviceType() == BIKE) {
            ((bike *)Bike)->changeResistanceFromApp(uresistance);
        } else {
            Bike->changeResistance(uresistance);
        }
    }
    qDebug() << QStringLiteral("new requested resistance ") + QString::number(uresistance) +
                    QStringLiteral(" enabled ") + force_resistance;
}
