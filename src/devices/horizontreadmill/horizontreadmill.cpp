#include "horizontreadmill.h"
#include "paragonxtelemetry.h"
#include "homeform.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualtreadmill.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>

#include <QThread>
#include <math.h>
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#include <QLowEnergyConnectionParameters>
#endif
#include <chrono>

using namespace std::chrono_literals;

#ifdef Q_OS_IOS
extern quint8 QZ_EnableDiscoveryCharsAndDescripttors;
#endif

horizontreadmill::horizontreadmill(bool noWriteResistance, bool noHeartService) {

    startupClock.start();
    testProfileCRC();

    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &horizontreadmill::update);
    refresh->start(200ms);
}

void horizontreadmill::writeCharacteristic(QLowEnergyService *service, QLowEnergyCharacteristic characteristic,
                                           uint8_t *data, uint8_t data_len, QString info, bool disable_log,
                                           bool wait_for_response) {
    QEventLoop loop;
    QTimer timeout;

    if (!service) {
        qDebug() << "no gattCustomService available";
        return;
    }

    int timeA = 8000;
    int timeB = 3000;
    if (!gattCustomService) {
        timeA = timeB = 300; // for the normal treadmills, the timeout must be small, otherwise we are blocking the update timer on iOS
    }

    if (wait_for_response) {
        connect(this, &horizontreadmill::packetReceived, &loop, &QEventLoop::quit);
        timeout.singleShot(timeA, &loop, SLOT(quit())); // 6 seconds are important
    } else {
        connect(service, SIGNAL(characteristicWritten(QLowEnergyCharacteristic, QByteArray)), &loop, SLOT(quit()));
        timeout.singleShot(timeB, &loop, SLOT(quit()));
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    if (characteristic.properties() & QLowEnergyCharacteristic::WriteNoResponse) {
        service->writeCharacteristic(characteristic, *writeBuffer, QLowEnergyService::WriteWithoutResponse);
    } else {
        service->writeCharacteristic(characteristic, *writeBuffer);
    }

    if (!disable_log)
        qDebug() << " >> " << writeBuffer->toHex(' ') << " // " << info;

    loop.exec();
}

void horizontreadmill::waitForAPacket() {
    QEventLoop loop;
    QTimer timeout;
    connect(this, &horizontreadmill::packetReceived, &loop, &QEventLoop::quit);
    timeout.singleShot(3000, &loop, SLOT(quit()));
    loop.exec();
}

ParagonXTelemetry::NotificationResult
horizontreadmill::processParagonNotification(const QByteArray &newValue) {
    // This is the real production notification path. Unit tests call it with
    // captured BLE fragments and observe the driver's packetReceived signal.
    auto result = paragonPacketAssembler.accept(
        reinterpret_cast<const uint8_t *>(newValue.constData()),
        static_cast<std::size_t>(newValue.size()), [this]() {
            initPacketRecv = true;
            emit packetReceived();
        });
    const auto &buffer = paragonPacketAssembler.frame();
    lastPacketComplete = QByteArray(reinterpret_cast<const char *>(buffer.data()),
                                    static_cast<int>(buffer.size()));
    customRecv = paragonPacketAssembler.remaining();
    if (result.recovered) {
        qDebug() << "Paragon X: recovered truncated status frame at next BLE header";
    }
    if (result.completed) {
        emit debug(QStringLiteral(" << FULL ") + " " + lastPacketComplete.toHex(' '));
        qDebug() << "full custom packet received";
    }
    return result;
}

void horizontreadmill::applyParagonTelemetry(const ParagonXTelemetry::Metrics &metrics) {
    // Preserve the raw speed for diagnostics while exposing a true zero to
    // Zwift when the belt reports Pause/Stop (0x02/0x04).
    paragonSessionState.observe(metrics.machineState);
    parseSpeed(paragonSessionState.publishedSpeed(metrics.speedKmh));
    parseInclination(treadmillInclinationOverride(metrics.inclinePercent));
}

void horizontreadmill::btinit() {
    QSettings settings;
    QStringList horizon_treadmill_profile_users;
    horizon_treadmill_profile_users.append(
        settings.value(QZSettings::horizon_treadmill_profile_user1, QZSettings::default_horizon_treadmill_profile_user1)
            .toString());
    horizon_treadmill_profile_users.append(
        settings.value(QZSettings::horizon_treadmill_profile_user2, QZSettings::default_horizon_treadmill_profile_user2)
            .toString());
    horizon_treadmill_profile_users.append(
        settings.value(QZSettings::horizon_treadmill_profile_user3, QZSettings::default_horizon_treadmill_profile_user3)
            .toString());
    horizon_treadmill_profile_users.append(
        settings.value(QZSettings::horizon_treadmill_profile_user4, QZSettings::default_horizon_treadmill_profile_user4)
            .toString());
    horizon_treadmill_profile_users.append(
        settings.value(QZSettings::horizon_treadmill_profile_user5, QZSettings::default_horizon_treadmill_profile_user5)
            .toString());
    bool horizon_treadmill_omega_z =
        settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
    bool horizon_paragon_x =
        settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() || horizon_treadmill_omega_z;
    bool miles_unit =
        settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    static const QBluetoothUuid merachUnlockCharId(
        QStringLiteral("59554c55-0000-6666-8888-4d4552414348"));

    uint8_t initData01_paragon[] = {0x55, 0xaa, 0x00, 0x00, 0x02, 0x20, 0x00, 0x00, 0x00, 0x00, 0x0d, 0x0a};

    uint8_t initData02_paragon[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x02, 0x0e, 0x00, 0x42,
                                    0xef, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t initData03_paragon[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0d, 0x0a};

    uint8_t initData01[] = {0x55, 0xaa, 0x01, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00};

    uint8_t initData02[] = {0x55, 0xaa, 0x09, 0x00, 0x01, 0x00, 0x02, 0x00, 0xb7, 0xf1, 0x1a, 0x00};
    uint8_t initData03[] = {0x55, 0xaa, 0x0a, 0x00, 0x01, 0x00, 0x02, 0x00, 0xb7, 0xf1, 0x1a, 0x00};
    uint8_t initData04[] = {0x55, 0xaa, 0x0b, 0x00, 0x01, 0x00, 0x02, 0x00, 0xb7, 0xf1, 0x1a, 0x00};
    uint8_t initData05[] = {0x55, 0xaa, 0x0c, 0x00, 0x01, 0x00, 0x02, 0x00, 0xb7, 0xf1, 0x1a, 0x00};
    uint8_t initData06[] = {0x55, 0xaa, 0x0d, 0x00, 0x01, 0x00, 0x02, 0x00, 0xb7, 0xf1, 0x1a, 0x00};

    uint8_t initData2[] = {0x55, 0xaa, 0x0e, 0x00, 0x03, 0x14, 0x08, 0x00, 0x3f,
                           0x01, 0xe5, 0x07, 0x02, 0x08, 0x13, 0x12, 0x21, 0x00};
    uint8_t initData3[] = {0x55, 0xaa, 0x0f, 0x00, 0x03, 0x01, 0x01, 0x00, 0xd1, 0xf1, 0x01};
    uint8_t initData4[] = {0x55, 0xaa, 0x10, 0x00, 0x03, 0x10, 0x01, 0x00, 0xf0, 0xe1, 0x00};

    QByteArray username;
    for (int l = 0; l < horizon_treadmill_profile_users.length(); l++) {
        QString nickname = horizon_treadmill_profile_users.at(l);
        if (nickname.length() > 8)
            nickname = nickname.left(8);
        else if (nickname.length() == 0)
            nickname = "user";
        username = nickname.toLocal8Bit();
        for (int i = 0; i < 9; i++) {
            uint8_t Char;
            if (i < username.length())
                Char = username.at(i);
            if (nickname.length() <= i)
                Char = 0;
            switch (l) {
            case 0:
                initData7_2[11 + i] = Char;
                break;
            case 1:
                initData7_3[11 + i] = Char;
                break;
            case 2:
                initData7_4[11 + i] = Char;
                break;
            case 3:
                initData7_5[11 + i] = Char;
                break;
            default:
                initData7_6[11 + i] = Char;
                break;
            }
        }
    }

    // Set km/miles unit in profile data
    // miles_unit: false = km, true = miles
    // Byte 2: 0x01 = km, 0x00 = miles
    // Byte 10: 0x38 = km, 0x23 = miles
    uint8_t unit_byte2 = miles_unit ? 0x00 : 0x01;
    uint8_t unit_byte10 = miles_unit ? 0x23 : 0x38;

    initData10[2] = unit_byte2;
    initData10[10] = unit_byte10;
    initData10_1[2] = unit_byte2;
    initData10_1[10] = unit_byte10;
    initData10_2[2] = unit_byte2;
    initData10_2[10] = unit_byte10;
    initData10_3[2] = unit_byte2;
    initData10_3[10] = unit_byte10;
    initData10_4[2] = unit_byte2;
    initData10_4[10] = unit_byte10;
    initData10_5[2] = unit_byte2;
    initData10_5[10] = unit_byte10;
    initData10_6[2] = unit_byte2;
    initData10_6[10] = unit_byte10;

    updateProfileCRC();

    if (gattCustomService) {

        if (horizon_paragon_x) {
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData01_paragon,
                                sizeof(initData01_paragon), QStringLiteral("init"), false, true);

            waitForAPacket();
            waitForAPacket();
            waitForAPacket();
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData02_paragon,
                                sizeof(initData02_paragon), QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData03_paragon,
                                sizeof(initData03_paragon), QStringLiteral("init"), false, true);

        } else if (HORIZON_T202_04) {
            // the T202-04 never answers the profile upload below
            horizonT20204SendFrame(0x01, 0x02, nullptr, 0, QStringLiteral("T202-04 info"));
            waitForAPacket();
            horizonT20204SendPendingAcks();

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization completed!"));
            }
        } else {
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData01, sizeof(initData01),
                                QStringLiteral("init"), false, true);
            waitForAPacket();

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(0));
            }

        init1:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7, sizeof(initData7),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9, sizeof(initData9),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10, sizeof(initData10),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                if(gattFTMSService && homeform::singleton()) {
                    homeform::singleton()->setToastRequested(QObject::tr("Enable the 'Force Using FTMS' setting under the Settings->Treadmill Options->Horizon Treadmill options and restart the app"));
                }
                qDebug() << "init 1 not received";
                waitForAPacket();
                goto init1;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(15));
            }        

        init2:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7_1, sizeof(initData7_1),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9_1, sizeof(initData9_1),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10_1, sizeof(initData10_1),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 2 not received";
                waitForAPacket();
                goto init2;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(25));
            }            

        init3:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7_2, sizeof(initData7_2),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9_2, sizeof(initData9_2),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10_2, sizeof(initData10_2),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 3 not received";
                waitForAPacket();
                goto init3;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(35));
            }

        init4:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7_3, sizeof(initData7_3),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9_3, sizeof(initData9_3),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10_3, sizeof(initData10_3),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 4 not received";
                waitForAPacket();
                goto init4;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(50));
            }            

        init5:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7_4, sizeof(initData7_4),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9_4, sizeof(initData9_4),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10_4, sizeof(initData10_4),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 5 not received";
                waitForAPacket();
                goto init5;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(65));
            }

        init6:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7_5, sizeof(initData7_5),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9_5, sizeof(initData9_5),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10_5, sizeof(initData10_5),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 6 not received";
                waitForAPacket();
                goto init6;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(80));
            }            

        init7:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData7_6, sizeof(initData7_6),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData9_6, sizeof(initData9_6),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData10_6, sizeof(initData10_6),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData11, sizeof(initData11),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData12, sizeof(initData12),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData8, sizeof(initData8),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData13, sizeof(initData13),
                                QStringLiteral("init"), false, false);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData14, sizeof(initData14),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 7 not received";
                waitForAPacket();
                goto init7;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization in progress...%1%").arg(90));
            }

        init8:
            initPacketRecv = false;

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData02, sizeof(initData02),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData03, sizeof(initData03),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData04, sizeof(initData04),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData05, sizeof(initData05),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData06, sizeof(initData06),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData2, sizeof(initData2),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData3, sizeof(initData3),
                                QStringLiteral("init"), false, true);
            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData4, sizeof(initData4),
                                QStringLiteral("init"), false, true);

            if (!initPacketRecv) {
                qDebug() << "init 8 not received";
                waitForAPacket();
                goto init8;
            }

            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Treadmill initialization completed!"));
            }            
        }
        messageID = 0x10;
    }

    if(YPOO_MINI_PRO) {
        uint8_t write[] = {0x01, 0x00, 0x00, 0x03, 0x08, 0x00, 0x02, 0x09};
        writeCharacteristic(gattFTMSService, gattWriteCharControlPointIdYpooMiniPro, write, sizeof(write), "requestControl", false, false);
        QThread::msleep(500);
    }

    // RENPHO R-Q004: same unlock characteristic as the YPOO Mini Pro, code taken from the RENPHO Health app
    if(RENPHO_RQ004 && gattWriteCharControlPointIdYpooMiniPro.isValid()) {
        uint8_t write[] = {0x01, 0x00, 0x01, 0x02, 0x05, 0x03, 0x04, 0x06};
        writeCharacteristic(gattFTMSService, gattWriteCharControlPointIdYpooMiniPro, write, sizeof(write), "renphoUnlock", false, false);
        QThread::msleep(500);
    }

    if (MERACH_TREADMILL && gattMerachUnlockService && gattWriteCharMerachUnlock.isValid() &&
        gattWriteCharMerachUnlock.uuid() == merachUnlockCharId) {
        uint8_t unlock[] = {0xaa, 0x01, 0x00, 0x01, 0x55};
        writeCharacteristic(gattMerachUnlockService, gattWriteCharMerachUnlock, unlock, sizeof(unlock),
                            QStringLiteral("merachUnlock"), false, false);
        QThread::msleep(200);
    }

    if(anplus_treadmill) {
        QSettings settings;
        const bool moovio_lynx_konect_2_0 =
            settings.value(QZSettings::moovio_lynx_konect_2_0, QZSettings::default_moovio_lynx_konect_2_0).toBool();
        if (moovio_lynx_konect_2_0) {
            uint8_t write[] = {FTMS_REQUEST_CONTROL};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "requestControl", false,
                                false);
        }
    }

    if(wellfit_treadmill || SW_TREADMILL || YPOO_MINI_PRO) {
        uint8_t write[] = {FTMS_REQUEST_CONTROL};
        writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "requestControl", false,
                            false);
        QThread::msleep(500);
        writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "requestControl", false,
                            false);
    }

    initDone = true;
}

float horizontreadmill::float_one_point_round(float value) { return ((float)((int)(value * 10))) / 10; }

uint8_t horizontreadmill::ftmsStopParameter(const QString &name, bool pause) {
    return pause && name.compare(QStringLiteral("TM11GY"), Qt::CaseInsensitive) != 0 ? 0x02 : 0x01;
}

bool horizontreadmill::tm11gyCountdownEnabled() const {
    QSettings settings;
    return bluetoothDevice.name().compare(QStringLiteral("TM11GY"), Qt::CaseInsensitive) == 0 &&
        settings.value(QZSettings::treadmill_start_countdown, 0).toInt() > 0;
}

void horizontreadmill::beginTm11gyStart(qint64 now, int seconds) {
    if (!tm11gyCountdownEnabled() || seconds <= 0) return;
    tm11gyTracking = true;
    tm11gyReady = tm11gyTargetReleased = tm11gyStartupFailed = false;
    tm11gyFirstStatusAt = -1;
    tm11gyStartAt = now;
    tm11gyCountdownMs = qBound(0, seconds, 30) * 1000;
}

void horizontreadmill::processTm11gyStatus(const QByteArray &data, qint64 now) {
    // Both TM11GY captures show 04 at countdown start and completion.
    // Do not interpret one notification, duplicates or reported speed as readiness.
    if (!tm11gyTracking || tm11gyReady || tm11gyStartupFailed || data != QByteArray::fromHex("04") ||
        now < tm11gyStartAt || requestStop != -1 || requestPause != -1) return;
    if (tm11gyFirstStatusAt < 0) {
        tm11gyFirstStatusAt = now;
    } else if (now - tm11gyFirstStatusAt >= qMax(500, tm11gyCountdownMs - 500) &&
               now - tm11gyStartAt <= tm11gyCountdownMs + 5000) {
        tm11gyReady = true;
        qDebug() << "TM11GY physical countdown completed: second spaced 04 status";
    }
}

void horizontreadmill::cancelStartupSpeed() {
    ++startupGeneration;
    tm11gyTracking = tm11gyReady = tm11gyTargetReleased = false;
    tm11gyFirstStatusAt = tm11gyStartAt = -1;
    startupDue = -1;
    startupSpeed = -1;
    startupWaiting = false;
    startupSpeedWrite = false;
    m_fsPendingStartSpeed = -1;
    m_fsStartupRetryWindowStarted = 0;
    m_fsStartupTargetSpeed = -1;
    m_fsStartupTargetReached = false;
    m_fsStartupRetryDone = false;
}

void horizontreadmill::start() {
    // A QZ Start is a separate path from the physical-resume workaround.
    physicalResumeSpeed.cancel();
    if (tm11gyCountdownEnabled()) {
        cancelStartupSpeed();
        tm11gyStartupFailed = false;
    }
    treadmill::start();
}

void horizontreadmill::stop(bool pause) {
    const qint64 speedAge = rawSpeed.lastChanged().msecsTo(QDateTime::currentDateTime());
    if (pause && physicalResumeEnabled() && requestStop == -1 && requestStart == -1 &&
        rawSpeed.lastChanged().isValid() && speedAge >= 0 && speedAge <= 3000)
        physicalResumeSpeed.pauseRequested(rawSpeed.valueRaw());
    else
        physicalResumeSpeed.cancel();
    cancelStartupSpeed();
    requestSpeed = -1;
    requestStart = -1;
    treadmill::stop(pause);
}

bool horizontreadmill::physicalResumeEnabled() const {
    return bluetoothDevice.name().startsWith(QStringLiteral("FS-"), Qt::CaseInsensitive);
}

void horizontreadmill::queueProgramSpeedAfterStart(double speed) {
    QSettings settings;
    // TM11GY Stop-for-Pause loses the row speed. Preserve the legacy zero-setting path.
    if (settings.value(QZSettings::treadmill_start_countdown, 0).toInt() > 0 &&
        bluetoothDevice.name().compare(QStringLiteral("TM11GY"), Qt::CaseInsensitive) == 0 &&
        qIsFinite(speed) && speed > 0 && speed <= 22 && requestStop == -1 && requestSpeed == -1)
        changeSpeed(speed); // Apply normal gain/limits once, before deferring the device target.
}

void horizontreadmill::prepareStartupSpeed(qint64 now, int seconds, bool ftms) {
    if (requestStop != -1 || requestPause != -1) {
        cancelStartupSpeed();
        requestSpeed = -1;
        requestStart = -1;
        return;
    }
    if (!autoResistanceEnable && (startupWaiting || startupDue >= 0)) {
        cancelStartupSpeed();
        requestSpeed = -1;
        return;
    }
    if (seconds <= 0 || !ftms) {
        if (startupWaiting || startupDue >= 0) cancelStartupSpeed();
        return;
    }
    if (tm11gyStartupFailed && requestStart == -1) {
        requestSpeed = -1;
        return;
    }
    if (requestStart != -1 && !startupWaiting) {
        tm11gyStartupFailed = false;
        startupWaiting = true;
        startupDue = -1;
        startupSpeed = -1;
    }
    if (!startupWaiting && startupDue < 0) return;
    if (requestSpeed != -1) {
        if (requestSpeed <= 0 || (tm11gyTracking && requestSpeed > 22) || !qIsFinite(requestSpeed)) {
            cancelStartupSpeed();
            return;
        }
        startupSpeed = requestSpeed; // A newer target replaces the deferred one.
        requestSpeed = -1;
    }
    if (startupWaiting) return;
    if (now > startupDue + 5000) {
        qDebug() << "FTMS startup target expired without a driver update";
        const bool failedTm11gy = tm11gyTracking;
        cancelStartupSpeed();
        tm11gyStartupFailed = failedTm11gy;
    } else if ((tm11gyTracking ? tm11gyReady : now >= startupDue) && startupSpeed > 0) {
        requestSpeed = startupSpeed;
        startupSpeed = -1;
        startupDue = -1;
        startupSpeedWrite = true;
        if (tm11gyTracking) tm11gyTargetReleased = true;
        qDebug() << "FTMS applying target after physical startup countdown" << requestSpeed;
    }
}

void horizontreadmill::armStartupSpeed(qint64 now, int seconds) {
    if (startupWaiting) {
        startupWaiting = false;
        startupDue = now + qBound(0, seconds, 30) * 1000;
    }
}

void horizontreadmill::updateFsStartupSpeed(qint64 nowMs) {
    if (FS_TREADMILL) {

        // Any explicit stop cancels a startup recovery. This also prevents a
        // manual stop during the 15-second window from being undone by a retry.
        if (requestStop != -1) {
            m_fsStartupRetryWindowStarted = 0;
            m_fsStartupTargetSpeed = -1.0;
            m_fsPendingStartSpeed = -1.0;
            m_fsStartupTargetReached = false;
            m_fsStartupRetryDone = false;
        }

        // Start/Resume is processed later in this update than speed requests.
        // Therefore release a deferred speed only on the following update, after
        // requestStart has been consumed by the driver.
        if (m_fsPendingStartSpeed > 1.1 && requestStart == -1) {
            requestSpeed = m_fsPendingStartSpeed;
            if (m_fsStartupRetryWindowStarted > 0 &&
                nowMs <= (m_fsStartupRetryWindowStarted + 15000)) {
                m_fsStartupTargetSpeed = m_fsPendingStartSpeed;
                m_fsStartupTargetReached = false;
                m_fsStartupRetryDone = false;
            }
            qDebug() << "FS treadmill: applying deferred post-start speed target"
                     << m_fsPendingStartSpeed;
            m_fsPendingStartSpeed = -1.0;
        }

        if (m_fsStartupRetryWindowStarted > 0) {
            if (nowMs > (m_fsStartupRetryWindowStarted + 15000)) {
                qDebug() << "FS treadmill: startup speed retry window expired";
                m_fsStartupRetryWindowStarted = 0;
                m_fsStartupTargetSpeed = -1.0;
                m_fsPendingStartSpeed = -1.0;
                m_fsStartupTargetReached = false;
                m_fsStartupRetryDone = false;
            } else if (m_fsStartupTargetSpeed > 1.1 && !m_fsStartupRetryDone) {
                const double currentSpeedValue = currentSpeed().value();
                const double targetTolerance = qMax(0.2, minStepSpeed());

                if (!m_fsStartupTargetReached && currentSpeedValue > 1.1 &&
                    qAbs(currentSpeedValue - m_fsStartupTargetSpeed) <= targetTolerance) {
                    m_fsStartupTargetReached = true;
                    qDebug() << "FS treadmill: startup target reached" << currentSpeedValue
                             << m_fsStartupTargetSpeed;
                } else if (m_fsStartupTargetReached && requestSpeed == -1 &&
                           !startupWaiting && startupDue < 0 && currentSpeedValue >= 0.9 &&
                           currentSpeedValue <= 1.1) {
                    requestSpeed = m_fsStartupTargetSpeed;
                    m_fsStartupRetryDone = true;
                    qDebug() << "FS treadmill: detected 1 km/h startup fallback, reapplying target"
                             << m_fsStartupTargetSpeed;
                }
            }
        }
    }

}


void horizontreadmill::update() {
    if (m_control->state() == QLowEnergyController::UnconnectedState) {

        physicalResumeSpeed.cancel();
        cancelStartupSpeed();
        requestSpeed = requestStart = -1;
        emit disconnected();
        return;
    }

    qDebug() << initRequest << firstStateChanged << bluetoothDevice.isValid();

    if (initRequest && firstStateChanged) {
        btinit();
        initRequest = false;
    } else if (bluetoothDevice.isValid() //&&

               // m_control->state() == QLowEnergyController::DiscoveredState //&&
               // gattCommunicationChannelService &&
               // gattWriteCharacteristic.isValid() &&
               // gattNotify1Characteristic.isValid() &&
               /*initDone*/) {

        QSettings settings;

        // A newer manual/program target takes precedence over the stored speed.
        if (physicalResumeSpeed.pending() && requestSpeed != -1)
            physicalResumeSpeed.cancel();
        const int startupSeconds = qBound(0, settings.value(QZSettings::treadmill_start_countdown, 0).toInt(), 30);
        prepareStartupSpeed(startupClock.elapsed(), startupSeconds, !gattCustomService && gattFTMSService);

        updateFsStartupSpeed(QDateTime::currentMSecsSinceEpoch());

        bool horizon_treadmill_omega_z =
            settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
        bool horizon_treadmill_7_8 =
            settings.value(QZSettings::horizon_treadmill_7_8, QZSettings::default_horizon_treadmill_7_8).toBool() || horizon_treadmill_omega_z;
        bool horizon_paragon_x =
            settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() || horizon_treadmill_omega_z;
        const bool moovio_lynx_konect_2_0 =
            settings.value(QZSettings::moovio_lynx_konect_2_0, QZSettings::default_moovio_lynx_konect_2_0).toBool();
        bool treadmill_direct_distance =
            settings.value(QZSettings::treadmill_direct_distance, QZSettings::default_treadmill_direct_distance).toBool();
        // Paragon X (not Omega Z): the console continues to report the last
        // speed while paused. Hold outgoing virtual speed at zero immediately
        // after a local Stop/Pause; do not let a Zwift grade or speed request
        // move the belt until the user resumes.
        const bool paragonOnly =
            gattCustomService &&
            settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() &&
            !horizon_treadmill_omega_z;
        if (paragonOnly) {
            if (requestStop != -1) {
                paragonSessionState.stopRequested();
                Speed = 0;
            } else if (requestStart != -1) {
                paragonSessionState.startRequested();
            }
            if (paragonSessionState.commandsSuspended() && requestStart == -1) {
                requestSpeed = -1;
                requestInclination = -100;
            }
        }
        update_metrics(!powerReceivedFromPowerSensor, watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()));

        if (firstDistanceCalculated) {
            QDateTime now = QDateTime::currentDateTime();
            KCal +=
                ((((0.048 * ((double)watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) +
            1.19) *
            settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
            200.0) /
            (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                        now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                            // kg * 3.5) / 200 ) / 60
            if (!treadmill_direct_distance) {
                Distance += ((Speed.value() / 3600000.0) *
                             ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
            }

            lastRefreshCharacteristicChanged = now;
        }

        // updating the treadmill console every second
        if (sec1Update++ == (1000 / refresh->interval())) {

            sec1Update = 0;
            if (HORIZON_T202_04 && gattCustomService && initDone) {
                horizonT20204SendPendingAcks();
                horizonT20204SendFrame(0x01, 0x12, nullptr, 0, QStringLiteral("T202-04 poll"));
            }
            if(trx3500_treadmill) {
                uint8_t write[] = {FTMS_START_RESUME};
                writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write),
                                "start simulation", false, false);
            }
            // updateDisplay(elapsed);
        }

        // this treadmill can't go below 1
        if(mobvoi_tmp_treadmill && requestSpeed < 1)
            requestSpeed = -1;

        if (requestSpeed != -1) {

            // Keep treadmill::changeSpeed() generic. FS/P30-specific translation belongs
            // here, where horizontreadmill turns the requested target into a device command.
            if (FS_TREADMILL && qFuzzyIsNull(requestSpeed)) {
                homeform *home = homeform::singleton();
                peloton *pelotonHandler = home ? home->getPelotonHandler() : nullptr;
                const bool pelotonBootcamp =
                    pelotonHandler && pelotonHandler->isBootcampWorkout();

                if (pelotonBootcamp && canStartStop()) {
                    qDebug() << "FS treadmill Peloton Bootcamp floor: translating speed 0 to physical Stop";
                    requestSpeed = -1;
                    m_fsStartupRetryWindowStarted = 0;
                    m_fsStartupTargetSpeed = -1.0;
                    m_fsPendingStartSpeed = -1.0;
                    m_fsStartupTargetReached = false;
                    m_fsStartupRetryDone = false;
                    stop(false);
                }
            }

            // trainprogram can queue Start/Resume and the next running target in the
            // same floor -> running transition. Since speed is processed before start
            // below, hold that target for the next driver update so Start/Resume goes first.
            if (requestSpeed != -1 && FS_TREADMILL &&
                requestStart != -1 && requestSpeed > 1.1) {
                m_fsPendingStartSpeed = requestSpeed;
                requestSpeed = -1;
                qDebug() << "FS treadmill: deferring speed target until start command has been sent"
                         << m_fsPendingStartSpeed;
            }

            if (requestSpeed != -1) {
                if (FS_TREADMILL && requestSpeed > 1.1 &&
                    m_fsStartupRetryWindowStarted > 0 &&
                    QDateTime::currentMSecsSinceEpoch() <=
                        (m_fsStartupRetryWindowStarted + 15000) &&
                    !m_fsStartupRetryDone) {
                    if (m_fsStartupTargetSpeed < 0.0 ||
                        qAbs(m_fsStartupTargetSpeed - requestSpeed) > 0.01) {
                        m_fsStartupTargetSpeed = requestSpeed;
                        m_fsStartupTargetReached = false;
                        qDebug() << "FS treadmill: armed startup speed target"
                                 << m_fsStartupTargetSpeed;
                    }
                }

            // In Runn closed-loop mode the displayed Speed belongs to the sensor,
            // not the motor. Check the motor's independent telemetry instead.
            const bool useMachineSpeed =
                settings.value(QZSettings::treadmill_runn_closed_loop,
                               QZSettings::default_treadmill_runn_closed_loop).toBool() &&
                settings.value(QZSettings::stryd_speed_instead_treadmill,
                               QZSettings::default_stryd_speed_instead_treadmill).toBool();
            const double speedForControl = useMachineSpeed ? rawSpeed.value() : currentSpeed().value();
            if (moovio_lynx_konect_2_0) {
                // ANPLUS-18136 advertises 0.8..20.0 km/h with 0.1 km/h steps.
                const double requestedSpeed = static_cast<double>(requestSpeed);
                requestSpeed = qMax(0.8, qMin(20.0, requestedSpeed));
                qDebug() << "requestSpeed after Moovio supported-range clamp=" << requestSpeed;
            }
            bool minSpeed =
                fabs(requestSpeed - float_one_point_round(speedForControl)) >= (minStepSpeed() - 0.09);
            bool forceSpeedNeed = checkIfForceSpeedNeeding(requestSpeed);
            qDebug() << "requestSpeed=" << requestSpeed << minSpeed << forceSpeedNeed
                     << float_one_point_round(speedForControl);
            if ((startupSpeedWrite || float_one_point_round(requestSpeed) != float_one_point_round(speedForControl)) &&
                (startupSpeedWrite || minSpeed) && requestSpeed >= 0 && requestSpeed <= 22 &&
                (startupSpeedWrite || forceSpeedNeed)) {
                emit debug(QStringLiteral("writing speed ") + QString::number(requestSpeed));
                forceSpeed(float_one_point_round(requestSpeed));
            }
                startupSpeedWrite = false;
                requestSpeed = -1;
            }
        }
        if (requestInclination != -100) {
            // The generic override table only covers 0..15%. Do not clamp ZIPRO Shred's
            // higher FTMS grades through the reverse lookup.
            const bool fit3000 = bluetoothDevice.name().compare(QStringLiteral("FIT3000"), Qt::CaseInsensitive) == 0;
            if (!adidas_treadmill && (!FS_TREADMILL || !areInclinationSettingsDefault()) &&
                !(zipro_shred_treadmill && requestInclination > 15.0)) {
                requestInclination = treadmillInclinationOverrideReverseMapped(requestInclination,
                                                                          (ks_esp_treadmill || fit3000) ? maxInclination : 15.0);
            }

            // this treadmill doesn't send the incline, so i'm forcing it manually
            if(schwinn_810_treadmill || FIT_TM) {
                Inclination = requestInclination;
            }

            qDebug() << "requestInclination=" << requestInclination;
            if (requestInclination < minInclination)
                requestInclination = minInclination;
            else {
                // the treadmill accepts only .5 steps
                requestInclination = std::llround(requestInclination * 2) / 2.0;
                if (moovio_lynx_konect_2_0) {
                    const double currentInclinationValue = currentInclination().value();
                    requestInclination = requestInclination > currentInclinationValue ? qCeil(requestInclination)
                                                                                     : qFloor(requestInclination);
                    qDebug() << "requestInclination after Moovio whole-percent rounding=" << requestInclination;
                }
                qDebug() << "requestInclination after rounding=" << requestInclination;
            }

            // this treadmill doesn't handle the 0.5%
            if(sole_f85_treadmill && requestInclination == 0.5)
                requestInclination = 1.0;

            if (requestInclination != currentInclination().value() && requestInclination >= minInclination &&
                requestInclination <= maxInclination) {
               
                emit debug(QStringLiteral("writing incline ") + QString::number(requestInclination));
                forceIncline(requestInclination);

                // this treadmill doesn't send the incline, so i'm forcing it manually
                if(SW_TREADMILL || mobvoi_treadmill || yesoul_treadmill) {
                    Inclination = requestInclination;
                }
            }
            requestInclination = -100;
        }
        // Keep T202-04 commands queued during connection; Stop takes precedence.
        const bool horizonT20204Waiting = HORIZON_T202_04 && !(gattCustomService && initDone);
        if (requestStart != -1 && requestStop == -1 && !horizonT20204Waiting) {
            const unsigned generation = startupGeneration;
            emit debug(QStringLiteral("starting..."));
            if (lastSpeed == 0.0) {

                lastSpeed = 0.5;
            }
            requestStart = -1;
            emit tapeStarted();
            if (gattCustomService && HORIZON_T202_04) {
                horizonT20204Start();
            } else if (gattCustomService) {
                if (!horizon_paragon_x) {
                    if (horizon_treadmill_7_8) {
                        messageID++;
                        // start
                        if (!horizonPaused) { // we can't use the paused, because it's updated while we're pressing the
                                              // start button
                            // 0x17 0x34 = 99 minutes (99 * 60 = 5940)
                            uint8_t write1[] = {0x55, 0xaa, 0x12, 0x00, 0x03, 0x02, 0x11, 0x00, 0x1a,
                                                0x17, 0x00, 0x00, 0x34, 0x17, 0x00, 0x00, 0x00, 0x00,
                                                0x00, 0x05, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x01};
                            int confirm = GenerateCRC_CCITT(&write1[10], 17);
                            write1[2] = messageID & 0xff;
                            write1[3] = messageID >> 8;
                            write1[8] = confirm & 0xff;
                            write1[9] = confirm >> 8;

                            writeCharacteristic(gattCustomService, gattWriteCharCustomService, write1, 20,
                                                QStringLiteral("requestStart"), false, false);
                            writeCharacteristic(gattCustomService, gattWriteCharCustomService, &write1[20],
                                                sizeof(write1) - 20, QStringLiteral("requestStart"), false, true);
                        } else {
                            // resume
                            uint8_t write1[] = {0x55, 0xaa, 0x13, 0x00, 0x03, 0x03, 0x01, 0x00, 0xd1, 0xf1, 0x01};
                            write1[2] = messageID & 0xff;
                            write1[3] = messageID >> 8;

                            writeCharacteristic(gattCustomService, gattWriteCharCustomService, write1, sizeof(write1),
                                                QStringLiteral("requestResume"), false, false);
                        }
                    } else {
                        uint8_t initData5[] = {0x55, 0xaa, 0x11, 0x00, 0x03, 0x02, 0x11, 0x00, 0x84, 0xbe,
                                               0x00, 0x00, 0x08, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05};
                        uint8_t initData6[] = {0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x01};

                        writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData5, sizeof(initData5),
                                            QStringLiteral("init"), false, false);
                        writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData6, sizeof(initData6),
                                            QStringLiteral("init"), false, true);
                        messageID++;
                    }
                } else {
                    uint8_t initData02_paragon[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x02, 0x0e, 0x00, 0x38,
                                                    0xce, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

                    // TODO: calculate the checksum if you change the speed and incline

                    // uint8_t initData03_paragon[] = {0x01, 0x14 /*2 km/h * 10 */, 0x00, 0x00 /* incline *10 */, 0x00,
                    // 0x00, 0x0d, 0x0a};
                    uint8_t initData03_paragon[] = {0x01, 0x38, 0x00, 0x0f, 0x00, 0x00, 0x0d, 0x0a};

                    writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData02_paragon,
                                        sizeof(initData02_paragon), QStringLiteral("starting"), false, false);
                    writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData03_paragon,
                                        sizeof(initData03_paragon), QStringLiteral("starting"), false, true);
                }
            } else if (gattFTMSService) {
                if (domyos_tc_treadmill)
                    domyos_tc_ftms_control_requested = true;
                uint8_t write[] = {FTMS_REQUEST_CONTROL};
                writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write),
                                    "requestControl", false, false);
                // writeCharacteristic runs an event loop: Stop/disconnect may arrive
                // while Request Control is in flight. Never start after cancellation.
                if (generation == startupGeneration && requestStop == -1) {
                beginTm11gyStart(startupClock.elapsed(), startupSeconds);
                write[0] = {FTMS_START_RESUME};
                writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write),
                                    "start simulation", false, false);
                }
            }
            if (generation == startupGeneration && !gattCustomService && gattFTMSService)
                armStartupSpeed(startupClock.elapsed(), startupSeconds);
            horizonPaused = false;
            lastStart = QDateTime::currentMSecsSinceEpoch();
            if (FS_TREADMILL && generation == startupGeneration) {
                m_fsStartupRetryWindowStarted = lastStart;
                m_fsStartupTargetSpeed = -1.0;
                m_fsStartupTargetReached = false;
                m_fsStartupRetryDone = false;
                qDebug() << "FS treadmill: startup speed retry window armed";
            }
        }
        if (requestStop != -1 && !horizonT20204Waiting) {
            emit debug(QStringLiteral("stopping..."));

            if (gattCustomService && HORIZON_T202_04) {
                horizonT20204Stop(requestPause != -1);
                requestPause = -1;
            } else if (gattCustomService) {
                if (!horizon_paragon_x) {
                    /*if (horizon_treadmill_7_8)*/ {
                        // stop
                        if (requestPause == -1) {
                            Speed = 0; // forcing the speed to be sure, maybe I could remove this
                            if (!settings
                                     .value(QZSettings::horizon_treadmill_disable_pause,
                                            QZSettings::default_horizon_treadmill_disable_pause)
                                     .toBool()) {
                                messageID++;
                                uint8_t write1[] = {0x55, 0xaa, 0x13, 0x00, 0x01, 0x14, 0x00, 0x00, 0x00, 0x00};
                                write1[2] = messageID & 0xff;
                                write1[3] = messageID >> 8;

                                writeCharacteristic(gattCustomService, gattWriteCharCustomService, write1,
                                                    sizeof(write1), QStringLiteral("requestStop"), false, true);
                            }
                            // pause
                        } else {
                            requestPause = -1;
                            Speed = 0; // forcing the speed to be sure, maybe I could remove this
                            if (!settings
                                     .value(QZSettings::horizon_treadmill_disable_pause,
                                            QZSettings::default_horizon_treadmill_disable_pause)
                                     .toBool()) {
                                messageID++;
                                uint8_t write1[] = {0x55, 0xaa, 0x12, 0x00, 0x03, 0x03, 0x01, 0x00, 0xf0, 0xe1, 0x00};
                                write1[2] = messageID & 0xff;
                                write1[3] = messageID >> 8;

                                writeCharacteristic(gattCustomService, gattWriteCharCustomService, write1,
                                                    sizeof(write1), QStringLiteral("requestPause"), false, false);
                                horizonPaused = true;
                            }
                        }
                    }
                } else {
                    // horizon paragon x
                    Speed = 0;
                    if (requestPause == -1) {
                        uint8_t write[] = {0x55, 0xaa, 0x00, 0x00, 0x02, 0x14, 0x00, 0x00, 0x00, 0x00, 0x0d, 0x0a};
                        writeCharacteristic(gattCustomService, gattWriteCharCustomService, write, sizeof(write),
                                            QStringLiteral("requestStop"), false, true);
                    } else {
                        requestPause = -1;
                        uint8_t write[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x0d, 0x0a};
                        writeCharacteristic(gattCustomService, gattWriteCharCustomService, write, sizeof(write),
                                            QStringLiteral("requestPause"), false, true);
                        horizonPaused = true;
                    }
                }
            } else if (gattFTMSService) {
                if (domyos_tc_treadmill)
                    domyos_tc_ftms_control_requested = false;
                if (requestPause == -1) {
                    uint8_t writeS[] = {FTMS_STOP_PAUSE, 0x01};

                    writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, writeS, sizeof(writeS),
                                        QStringLiteral("stop"), false, true);
                } else {
                    requestPause = -1;
                    Speed = 0; // forcing the speed to be sure, maybe I could remove this
                    uint8_t writeS[] = {FTMS_STOP_PAUSE, ftmsStopParameter(bluetoothDevice.name(), true)};

                    writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, writeS, sizeof(writeS),
                                        QStringLiteral("stop"), false, true);
                }
            }

            if(SW_TREADMILL) {
                Inclination = 0;
            }
            
            lastStop = QDateTime::currentMSecsSinceEpoch();

            requestStop = -1;
        }
        if (requestIncreaseFan != -1) {
            emit debug(QStringLiteral("increasing fan speed..."));

            // sendChangeFanSpeed(FanSpeed + 1);
            requestIncreaseFan = -1;
        } else if (requestDecreaseFan != -1) {
            emit debug(QStringLiteral("decreasing fan speed..."));

            // sendChangeFanSpeed(FanSpeed - 1);
            requestDecreaseFan = -1;
        }
    }
}

bool horizontreadmill::checkIfForceSpeedNeeding(double requestSpeed) {
    QSettings settings;
    bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    const double miles_conversion = 0.621371;

    if (gattCustomService && miles) {
        requestSpeed *= miles_conversion;

        uint8_t uReqSpeed = (uint8_t)(requestSpeed * 10);
        uint8_t uCurSpeed = (uint8_t)(lastHorizonForceSpeed * 10);

        lastHorizonForceSpeed = requestSpeed;

        return uReqSpeed != uCurSpeed;
    }
    return true;
}

// example frame: 55aa320003050400532c00150000
bool horizontreadmill::domyosTcNeedsFtmsPreamble() {
    if (startupWaiting || startupDue >= 0 || startupSpeedWrite)
        return false; // Incline/target writes must not restart the physical countdown.
    QSettings settings;
    if (bluetoothDevice.name().compare(QStringLiteral("TM11GY"), Qt::CaseInsensitive) == 0 &&
        settings.value(QZSettings::treadmill_start_countdown, 0).toInt() > 0)
        return false;
    return !domyos_tc_treadmill || !domyos_tc_ftms_control_requested || rawSpeed.value() == 0.0;
}

void horizontreadmill::forceSpeed(double requestSpeed) {
    if (gattCustomService && HORIZON_T202_04) {
        horizonT20204ForceSpeed(requestSpeed);
        return;
    }
    QSettings settings;
    const double miles_conversion = 0.621371;
    bool horizon_treadmill_omega_z =
        settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
    bool horizon_paragon_x =
        settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() || horizon_treadmill_omega_z;

    if (gattCustomService) {
        if (!horizon_paragon_x) {
            messageID++;
            uint8_t datas[4];
            double s = qRound(requestSpeed * 0.621371 * 10);
            datas[0] = 0;
            datas[1] = (uint8_t)(s)&0xff;
            datas[2] = (uint16_t)(s) >> 8;
            datas[3] = 0;
            int confirm = GenerateCRC_CCITT(datas, 4);
            uint8_t write[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x05, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            write[2] = messageID & 0xff;
            write[3] = messageID >> 8;
            write[8] = confirm & 0xff;
            write[9] = confirm >> 8;
            write[10] = datas[0];
            write[11] = datas[1];
            write[12] = datas[2];
            write[13] = datas[3];

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, write, sizeof(write),
                                QStringLiteral("forceSpeed"), false, true);
        } else {
            uint8_t datas[3];
            bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
            double miles_conversion = 1.0;
            if (miles)
                miles_conversion = 0.621371;
            double s = qRound(requestSpeed * miles_conversion * 10);
            datas[0] = (uint8_t)(s)&0xff;
            datas[1] = (uint16_t)(s) >> 8;
            datas[2] = 0x01;
            uint8_t initData02_paragon[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x05, 0x03, 0x00,
                                            0x00, 0x00, 0x6f, 0x00, 0x01, 0x0d, 0x0a};

            int confirm = GenerateCRC_CCITT(datas, 3);

            initData02_paragon[8] = confirm & 0xff;
            initData02_paragon[9] = confirm >> 8;

            initData02_paragon[10] = datas[0];
            initData02_paragon[11] = datas[1];
            initData02_paragon[12] = datas[2];

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData02_paragon,
                                sizeof(initData02_paragon), QStringLiteral("forceSpeed"), false, false);
        }
    } else if (gattFTMSService) {
        // for the Tecnogym Myrun
        if(!anplus_treadmill && !trx3500_treadmill && !wellfit_treadmill && !mobvoi_tmp_treadmill && !SW_TREADMILL && !ICONCEPT_FTMS_treadmill && !YPOO_MINI_PRO && !RENPHO_RQ004 && !T3G_PRO && !T3G_ELITE && !FS_TREADMILL && !SF_TREADMILL && !startupSpeedWrite && domyosTcNeedsFtmsPreamble()) {
            if (domyos_tc_treadmill)
                domyos_tc_ftms_control_requested = true;
            uint8_t write[] = {FTMS_REQUEST_CONTROL};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "requestControl", false,
                                false);
            write[0] = {FTMS_START_RESUME};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "start simulation",
                                false, false);
        }

        if(BOWFLEX_T9) {
            requestSpeed *= miles_conversion;   // this treadmill wants the speed in miles, at least seems so!!
        }
        if(TM4800 || TM6500 || T3G_ELITE || WT_TREADMILL || THERUN_T15 || MERACH_TREADMILL || JFTM_T202) {
            bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
            if(miles || JFTM_T202) {
                requestSpeed *= miles_conversion;   // JFTM T202 expects FTMS target speed in miles
            }
        }
        uint16_t speed_int = round(requestSpeed * (SW3925EAI_TREADMILL ? 10 : 100));
        uint8_t writeS[] = {FTMS_SET_TARGET_SPEED, 0x00, 0x00};
        if (SW3925EAI_TREADMILL) {
            // SW3925EAI reads the high byte as tenths of km/h.
            writeS[2] = speed_int & 0xFF;
        } else {
            writeS[1] = speed_int & 0xFF;
            writeS[2] = speed_int >> 8;
        }

        writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, writeS, sizeof(writeS),
                            QStringLiteral("forceSpeed"), false, false);
    }
}

// example frame: 55aa3800030603005d0b0a0000
void horizontreadmill::forceIncline(double requestIncline) {
    if (gattCustomService && HORIZON_T202_04) {
        horizonT20204ForceIncline(requestIncline);
        return;
    }
    QSettings settings;
    bool horizon_treadmill_omega_z =
        settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
    bool horizon_paragon_x =
        settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() || horizon_treadmill_omega_z;

    if(tunturi_t60_treadmill)
        Inclination = treadmillInclinationOverride(requestIncline);

    if (gattCustomService) {
        if (!horizon_paragon_x) {
            messageID++;
            uint8_t datas[3];
            datas[0] = (uint8_t)(requestIncline * 10) & 0xff;
            datas[1] = (uint16_t)(requestIncline * 10) >> 8;
            datas[2] = 0;
            int confirm = GenerateCRC_CCITT(datas, 3);
            uint8_t write[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            write[2] = messageID & 0xff;
            write[3] = messageID >> 8;
            write[8] = confirm & 0xff;
            write[9] = confirm >> 8;
            write[10] = datas[0];
            write[11] = datas[1];
            write[12] = datas[2];

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, write, sizeof(write),
                                QStringLiteral("forceIncline"), false, true);
        } else {
            uint8_t initData02_paragon[] = {0x55, 0xaa, 0x00, 0x00, 0x03, 0x06, 0x02,
                                            0x00, 0x39, 0xcc, 0x4b, 0x00, 0x0d, 0x0a};

            uint8_t datas[2];
            datas[0] = (uint8_t)(requestIncline * 10) & 0xff;
            datas[1] = 0;

            int confirm = GenerateCRC_CCITT(datas, 2);

            initData02_paragon[8] = confirm & 0xff;
            initData02_paragon[9] = confirm >> 8;

            initData02_paragon[10] = datas[0];

            writeCharacteristic(gattCustomService, gattWriteCharCustomService, initData02_paragon,
                                sizeof(initData02_paragon), QStringLiteral("forceIncline"), false, false);
        }
    } else if (gattFTMSService) {
        // for the Tecnogym Myrun
        if(!anplus_treadmill && !trx3500_treadmill && !mobvoi_tmp_treadmill && !SW_TREADMILL && !ICONCEPT_FTMS_treadmill && !YPOO_MINI_PRO && !RENPHO_RQ004 && !T3G_PRO && !T3G_ELITE && !FS_TREADMILL && domyosTcNeedsFtmsPreamble()) {
            if (domyos_tc_treadmill)
                domyos_tc_ftms_control_requested = true;
            uint8_t write[] = {FTMS_REQUEST_CONTROL};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "requestControl", false,
                                false);
            write[0] = {FTMS_START_RESUME};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "start simulation",
                                false, false);
        }

        uint8_t writeS[] = {FTMS_SET_TARGET_INCLINATION, 0x00, 0x00};
        if (kettler_treadmill) {
            int16_t r = ((int16_t)(requestIncline * 10.0));

            if (r < 0)
                r = 0;
            else if (r > 100) // max 10% inclination
                r = 100;

            // send:  1/0 a  14 1e 28 32 3c 46 50 5a 64 6e 78 82 8c 96
            // recv:  0   5   a 14 19 1e 28 2d 32 3c 41 46 50 55 5a 64
            // recv:  0   5  10 20 25 30 40 45 50 60 65 70 80 85 90 100

            /*
             * Kinomap | TM
                01.0% | 00.5%
                02.0% | 01.0%
                03.0% | 02.0%
                04.0% | 02.5%
                05.0% | 03.0%
                06.0% | 04.0%
                07.0% | 04.5%
                08.0% | 05.0%
                09.0% | 06.0%
                10.0% | 06.5%
                11.0% | 07.0%
                12.0% | 08.0%
                13.0% | 08.5%
                14.0% | 09.0%
                15.0% | 10.0%
               */

            QHash<uint8_t, uint8_t> conversion;
            QHash<uint8_t, uint8_t> conversion1;
            conversion[0] = 0;
            conversion1[0] = 0;
            conversion[5] = 0x05;
            conversion1[5] = 0;
            conversion[10] = 0x14;
            conversion1[10] = 0;
            conversion[15] = 0x15;
            conversion1[15] = 0;
            conversion[20] = 0x1e;
            conversion1[20] = 0;
            conversion[25] = 0x25;
            conversion1[25] = 0;
            conversion[30] = 0x32;
            conversion1[30] = 0;
            conversion[35] = 0x35;
            conversion1[35] = 0;
            conversion[40] = 0x3c;
            conversion1[40] = 0;
            conversion[45] = 0x45;
            conversion1[45] = 0;
            conversion[50] = 0x50;
            conversion1[50] = 0;
            conversion[55] = 0x55;
            conversion1[55] = 0;
            conversion[60] = 0x5a;
            conversion1[60] = 0;
            conversion[65] = 0x65;
            conversion1[65] = 0;
            conversion[70] = 0x6e;
            conversion1[70] = 0;
            conversion[75] = 0x75;
            conversion1[75] = 0;
            conversion[80] = 0x78;
            conversion1[80] = 0;
            conversion[85] = 0x85;
            conversion1[85] = 0;
            conversion[90] = 0x8c;
            conversion1[90] = 0;
            conversion[95] = 0x95;
            conversion1[95] = 0;
            conversion[100] = 0x96;
            conversion1[100] = 0x00;
            conversion[105] = 0x05;
            conversion1[105] = 0x01;
            conversion[110] = 0x10;
            conversion1[110] = 0x01;
            conversion[115] = 0x15;
            conversion1[115] = 0x01;
            conversion[120] = 0x20;
            conversion1[120] = 0x01;

            writeS[1] = conversion[r];
            writeS[2] = conversion1[r];
        } else if(ICONCEPT_FTMS_treadmill) {
            if(requestInclination > 0 && requestInclination < 1) {
                writeS[1] = 0x3C;
                writeS[2] = 0x00;
            } else if(requestInclination >= 1 && requestInclination < 2) {
                writeS[1] = 0x82;
                writeS[2] = 0x00;
            } else if(requestInclination >= 2 && requestInclination < 3) {
                writeS[1] = 0xC8;
                writeS[2] = 0x00;
            } else if(requestInclination >= 3 && requestInclination < 4) {
                writeS[1] = 0x04;
                writeS[2] = 0x01;
            } else if(requestInclination >= 4 && requestInclination < 5) {
                writeS[1] = 0x4A;
                writeS[2] = 0x01;
            } else if(requestInclination >= 5 && requestInclination < 6) {
                writeS[1] = 0x90;
                writeS[2] = 0x01;
            } else if(requestInclination >= 6 && requestInclination < 7) {
                writeS[1] = 0xCC;
                writeS[2] = 0x01;
            } else if(requestInclination >= 7 && requestInclination < 8) {
                writeS[1] = 0x12;
                writeS[2] = 0x02;
            } else if(requestInclination >= 8 && requestInclination < 9) {
                writeS[1] = 0x58;
                writeS[2] = 0x02;
            } else if(requestInclination >= 9 && requestInclination < 10) {
                writeS[1] = 0x94;
                writeS[2] = 0x02;
            } else if(requestInclination >= 10 && requestInclination < 11) {
                writeS[1] = 0xDA;
                writeS[2] = 0x02;
            } else if(requestInclination >= 11 && requestInclination < 12) {
                writeS[1] = 0x20;
                writeS[2] = 0x03;
            } else if(requestInclination >= 12 && requestInclination < 13) {
                writeS[1] = 0x5C;
                writeS[2] = 0x03;
            } else if(requestInclination >= 13 && requestInclination < 14) {
                writeS[1] = 0xA2;
                writeS[2] = 0x03;
            } else if(requestInclination >= 14 && requestInclination < 15) {
                writeS[1] = 0xE8;
                writeS[2] = 0x03;
            } else {
                writeS[1] = 0x00;
                writeS[2] = 0x00;
            }
        } else if(T3G_PRO || T3G_ELITE) {
            if(requestInclination > 0 && requestInclination < 1) {
                writeS[1] = 0x10;
                writeS[2] = 0x00;
            } else if(requestInclination >= 1 && requestInclination < 2) {
                writeS[1] = 0x1a;
                writeS[2] = 0x00;
            } else if(requestInclination >= 2 && requestInclination < 3) {
                writeS[1] = 0x24;
                writeS[2] = 0x00;
            } else if(requestInclination >= 3 && requestInclination < 4) {
                writeS[1] = 0x2e;
                writeS[2] = 0x00;
            } else if(requestInclination >= 4 && requestInclination < 5) {
                writeS[1] = 0x38;
                writeS[2] = 0x00;
            } else if(requestInclination >= 5 && requestInclination < 6) {
                writeS[1] = 0x42;
                writeS[2] = 0x00;
            } else if(requestInclination >= 6 && requestInclination < 7) {
                writeS[1] = 0x4c;
                writeS[2] = 0x00;
            } else if(requestInclination >= 7 && requestInclination < 8) {
                writeS[1] = 0x56;
                writeS[2] = 0x00;
            } else if(requestInclination >= 8 && requestInclination < 9) {
                writeS[1] = 0x60;
                writeS[2] = 0x00;
            } else if(requestInclination >= 9 && requestInclination < 10) {
                writeS[1] = 0x6A;
                writeS[2] = 0x00;
            } else if(requestInclination >= 10 && requestInclination < 11) {
                writeS[1] = 0x74;
                writeS[2] = 0x00;
            } else {
                writeS[1] = 0x00;
                writeS[2] = 0x00;
            }
        } else {
            writeS[1] = ((int16_t)(requestIncline * 10.0)) & 0xFF;
            writeS[2] = ((int16_t)(requestIncline * 10.0)) >> 8;
        }

        writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, writeS, sizeof(writeS),
                            QStringLiteral("forceIncline"), false, false);
    }
}

void horizontreadmill::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

// treadmill_direct_distance: Distance is the treadmill counter. With treadmill_direct_distance_increment
// only its increase is added instead: the counter may already be running when QZ connects and may be
// reset on the treadmill during the workout. While QZ is paused the counter is followed but nothing is
// added, as with the distance calculated from speed. The counter is followed in both modes, so turning
// the option on during a workout adds nothing twice
void horizontreadmill::setDirectDistance(double treadmillDistance, bool increment) {
    QDateTime now = QDateTime::currentDateTime();
    if (!increment) {
        Distance = treadmillDistance;
    } else if (lastDirectDistance < 0) {
        qDebug() << "direct distance: first treadmill value" << treadmillDistance;
    } else if (treadmillDistance < lastDirectDistance) {
        qDebug() << "direct distance: treadmill counter reset from" << lastDirectDistance << "to" << treadmillDistance;
    } else {
        double increase = treadmillDistance - lastDirectDistance;
        // more than 100 m plus 40 km/h since the last change of the counter is a bad packet
        double maxIncrease = 0.1 + 40.0 * lastDirectDistanceChanged.msecsTo(now) / 3600000.0;
        if (increase > maxIncrease)
            qDebug() << "direct distance: increase ignored" << increase << "max" << maxIncrease;
        else if (!isPaused())
            Distance += increase;
    }
    if (treadmillDistance != lastDirectDistance)
        lastDirectDistanceChanged = now;
    lastDirectDistance = treadmillDistance;
}

void horizontreadmill::characteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                             const QByteArray &newValue) {
    processCharacteristic(characteristic.uuid(), newValue);
}

void horizontreadmill::processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &newValue) {
    if (physicalResumeEnabled() && uuid == QBluetoothUuid(quint16(0x2ADA))) {
        if (newValue == QByteArray::fromHex("0202"))
            physicalResumeSpeed.statusPause();
        else if (newValue == QByteArray::fromHex("04"))
            physicalResumeSpeed.statusResume(startupClock.elapsed());
        else if (newValue == QByteArray::fromHex("0201") || newValue == QByteArray::fromHex("03"))
            physicalResumeSpeed.cancel();
    }
    if (uuid == QBluetoothUuid(quint16(0x2ADA)))
        processTm11gyStatus(newValue, startupClock.elapsed());
    if (uuid == QBluetoothUuid(quint16(0x2ADA)) && !newValue.isEmpty() &&
        (quint8(newValue.at(0)) == 0x02 || quint8(newValue.at(0)) == 0x03)) {
        cancelStartupSpeed();
        requestSpeed = requestStart = -1;
    }

    double heart = 0; // NOTE : Should be initialized with a value to shut clang-analyzer's
                      // UndefinedBinaryOperatorResult
    // qDebug() << "characteristicChanged" << uuid << newValue << newValue.length();
    bool distanceEval = false;
    bool cadenceAvailable = false;
    QSettings settings;
    // bool horizon_paragon_x = settings.value(QZSettings::horizon_paragon_x,
    // QZSettings::default_horizon_paragon_x).toBool();
    bool disable_hr_frommachinery =
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool();
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    bool treadmill_direct_distance =
        settings.value(QZSettings::treadmill_direct_distance, QZSettings::default_treadmill_direct_distance).toBool();
    bool treadmill_direct_distance_increment =
        settings.value(QZSettings::treadmill_direct_distance_increment,
                       QZSettings::default_treadmill_direct_distance_increment).toBool();

    QDateTime now = QDateTime::currentDateTime();
    double weight = settings.value(QZSettings::weight, QZSettings::default_weight).toFloat();

    emit debug(QStringLiteral(" << ") + uuid.toString() + " " + QString::number(newValue.length()) +
               " " + newValue.toHex(' '));

    // Run BT-* treadmills report physical console actions through the FTMS
    // Fitness Machine Status characteristic. These existing treadmill signals
    // are connected to HomeForm's Start/Pause/StopFromDevice slots.
    if (run_bt_treadmill && uuid == QBluetoothUuid((quint16)0x2ADA)) {
        if (newValue.size() == 1 && (uint8_t)newValue.at(0) == 0x04) {
            // A genuine FTMS Start/Resume supersedes the one-time speed fallback.
            runBtInitialStartPending = false;
            if (isPaused()) {
                emit debug(QStringLiteral("RUN BT- FTMS physical Start/Resume"));
                emit buttonHWStart();
            }
        } else if (newValue.size() == 2 && (uint8_t)newValue.at(0) == 0x02) {
            // Fitness Machine Stopped or Paused by User.
            if ((uint8_t)newValue.at(1) == 0x01) {
                // Do not start another session from speed after a definitive Stop.
                runBtInitialStartPending = false;
                emit debug(QStringLiteral("RUN BT- FTMS physical Stop"));
                emit buttonHWStop();
            } else if ((uint8_t)newValue.at(1) == 0x02) {
                // Subsequent resumes must use the explicit FTMS 0x04 event.
                runBtInitialStartPending = false;
                if (!isPaused()) {
                    emit debug(QStringLiteral("RUN BT- FTMS physical Pause"));
                    emit buttonHWPause();
                }
            }
        }
    }

    const bool paragonOnly =
        settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() &&
        !settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
    ParagonXTelemetry::NotificationResult paragonNotification{};
    bool horizonT20204FrameComplete = false;
    if (uuid == QBluetoothUuid((quint16)0xFFF4)) {
        if (paragonOnly) {
            paragonNotification = processParagonNotification(newValue);
        } else {
            // Keep the original frame assembly and completion signals for
            // other Horizon models completely unchanged.
            if (newValue.at(0) == 0x55 && newValue.length() > 7) {
                lastPacketComplete.clear();
                customRecv = (((uint16_t)((uint8_t)newValue.at(7)) << 8) |
                              (uint16_t)((uint8_t)newValue.at(6))) + 10;
                qDebug() << "new custom packet received. Len expected: " << customRecv;
            }

            lastPacketComplete.append(newValue);
            customRecv -= newValue.length();
            if (customRecv <= 0) {
                emit debug(QStringLiteral(" << FULL ") + " " + lastPacketComplete.toHex(' '));
                qDebug() << "full custom packet received";
                initPacketRecv = true;
                customRecv = 0;
                if (HORIZON_T202_04 && lastPacketComplete.length() >= 10) {
                    horizonT20204FrameComplete = true;
                    const uint8_t type = (uint8_t)lastPacketComplete.at(4);
                    const uint8_t cmd = (uint8_t)lastPacketComplete.at(5);
                    // the console resends its messages and holds back the next ones until they are acknowledged
                    const uint16_t ack = (uint16_t)((type << 8) | cmd);
                    if ((type == 0x01 || type == 0x02) && cmd != 0x00 && cmd != 0x12 &&
                        !horizonT20204PendingAcks.contains(ack)) {
                        horizonT20204PendingAcks.append(ack);
                    }
                }
                emit packetReceived();
            }
        }
    }

    if (isPaused() && settings
                          .value(QZSettings::horizon_treadmill_suspend_stats_pause,
                                 QZSettings::default_horizon_treadmill_suspend_stats_pause)
                          .toBool()) {
        qDebug() << "treadmill paused so I'm ignoring the new metrics";
        return;
    }

    if (horizonT20204FrameComplete && lastPacketComplete.length() >= 10 + 0x37 &&
        (uint8_t)lastPacketComplete.at(4) == 0x01 && (uint8_t)lastPacketComplete.at(5) == 0x12) {
        // workout data: state - 7 at 0x25 (0..2 while the belt runs), mph * 1000 at 0x33, incline * 10 at 0x35
        const char *data = lastPacketComplete.constData() + 10;
        const uint8_t state = (uint8_t)data[0x25];
        const bool running = state <= 2;
        const uint16_t rawSpeed = (uint16_t)((uint8_t)data[0x33] | ((uint8_t)data[0x34] << 8));
        const uint16_t rawIncline = (uint16_t)((uint8_t)data[0x35] | ((uint8_t)data[0x36] << 8));
        if (running) {
            horizonT20204LearnUnits(rawSpeed);
        }
        double speed = rawSpeed / 1000.0 * 1.609344;
        if (horizonT20204Metric == 1) {
            speed = qRound(speed * 10.0) / 10.0; // 0.1 km/h steps, 1.0 km/h reads 0.9978
        }
        // the console reports the program speed while the belt is stopped
        parseSpeed(running ? speed : 0.0);
        emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()) +
                   QStringLiteral(" state: ") + QString::number(state));
        parseInclination(treadmillInclinationOverride((double)rawIncline / 10.0));
        emit debug(QStringLiteral("Current Inclination: ") + QString::number(Inclination.value()));
        const double elapsedMs = lastRefreshCharacteristicChanged.msecsTo(now);
        if (firstDistanceCalculated && watts(weight))
            KCal += ((0.048 * watts(weight) + 1.19) * weight * 3.5 / 200.0) / (60000.0 / elapsedMs);
        if (firstDistanceCalculated && !treadmill_direct_distance)
            Distance += Speed.value() / 3600000.0 * elapsedMs;
        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        distanceEval = true;
    } else if (uuid == QBluetoothUuid((quint16)0xFFF4) &&
        ((paragonOnly && (paragonNotification.recovered ||
                         (paragonNotification.completed && lastPacketComplete.size() > 70 &&
                          lastPacketComplete.at(0) == 0x55 && lastPacketComplete.at(5) == 0x17))) ||
         (!paragonOnly && lastPacketComplete.length() > 70 &&
          lastPacketComplete.at(0) == 0x55 && lastPacketComplete.at(5) == 0x17))) {
        ParagonXTelemetry::Metrics metrics{};
        const bool decoded =
            paragonOnly &&
            (paragonNotification.recovered
                 ? (metrics = paragonNotification.recoveredMetrics, true)
                 : ParagonXTelemetry::decode(
                       reinterpret_cast<const uint8_t *>(lastPacketComplete.constData()),
                       static_cast<std::size_t>(lastPacketComplete.size()), false, metrics));
        if (decoded) {
            applyParagonTelemetry(metrics);
        } else {
            // Retain the preexisting complete-frame parsing for every other
            // Horizon model (and any Paragon frame of an older format).
            double speedKmh = (((double)(((uint16_t)((uint8_t)lastPacketComplete.at(25)) << 8) |
                                           (uint16_t)((uint8_t)lastPacketComplete.at(24)))) /
                                100.0) * 1.60934;
            if (paragonOnly) {
                paragonSessionState.observe(static_cast<uint8_t>(lastPacketComplete.at(14)));
                speedKmh = paragonSessionState.publishedSpeed(speedKmh);
            }
            parseSpeed(speedKmh);
            parseInclinationOverride((double)((uint8_t)lastPacketComplete.at(30)) / 10.0);
        }
        emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        emit debug(QStringLiteral("Current Inclination: ") + QString::number(Inclination.value()));

        if (firstDistanceCalculated && watts(weight))
            KCal +=
                ((((0.048 * ((double)watts(weight)) +
                    1.19) *
                   weight * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                  // kg * 3.5) / 200 ) / 60

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

        if (firstDistanceCalculated && !treadmill_direct_distance)
            Distance += ((Speed.value() / 3600000.0) *
                         ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        distanceEval = true;
    } else if (uuid == QBluetoothUuid((quint16)0xFFF4) && newValue.length() > 70 &&
               newValue.at(0) == 0x55 && newValue.at(5) == 0x12) {
        parseSpeed((((double)(((uint16_t)((uint8_t)newValue.at(62)) << 8) | (uint16_t)((uint8_t)newValue.at(61)))) / 1000.0) *
                       1.60934); // miles/h
        emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));

        parseInclinationOverride((double)((uint8_t)newValue.at(63)) / 10.0);
        emit debug(QStringLiteral("Current Inclination: ") + QString::number(Inclination.value()));

        if (firstDistanceCalculated && watts(weight))
            KCal +=
                ((((0.048 * ((double)watts(weight)) +
                    1.19) *
                   weight * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                  // kg * 3.5) / 200 ) / 60

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

        if (firstDistanceCalculated && !treadmill_direct_distance)
            Distance += ((Speed.value() / 3600000.0) *
                         ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        distanceEval = true;
    } else if (uuid == QBluetoothUuid((quint16)0xFFF4) && newValue.length() == 29 &&
               newValue.at(0) == 0x55) {
        parseSpeed(((double)(((uint16_t)((uint8_t)newValue.at(15)) << 8) | (uint16_t)((uint8_t)newValue.at(14)))) / 10.0);
        emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));

        // Inclination = (double)((uint8_t)newValue.at(3)) / 10.0;
        // emit debug(QStringLiteral("Current Inclination: ") + QString::number(Inclination.value()));
        if (firstDistanceCalculated && watts(weight))
            KCal +=
                ((((0.048 * ((double)watts(weight)) +
                    1.19) *
                   weight * 3.5) /
                  200.0) /
                 (60000.0 / ((double)lastRefreshCharacteristicChanged.msecsTo(
                                now)))); //(( (0.048* Output in watts +1.19) * body weight in
        // kg * 3.5) / 200 ) / 60

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

        if (firstDistanceCalculated && !treadmill_direct_distance)
            Distance += ((Speed.value() / 3600000.0) *
                         ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));
        distanceEval = true;
    } else if (uuid == QBluetoothUuid((quint16)0xFFF4) && newValue.length() > 10 &&
               (uint8_t)newValue.at(0) == 0x55 && (uint8_t)newValue.at(1) == 0xAA && (uint8_t)newValue.at(2) == 0x00 &&
               (uint8_t)newValue.at(3) == 0x00 && (uint8_t)newValue.at(4) == 0x03 && (uint8_t)newValue.at(5) == 0x03 &&
               (uint8_t)newValue.at(6) == 0x01 && (uint8_t)newValue.at(7) == 0x00 && (uint8_t)newValue.at(8) == 0xf0 &&
               (uint8_t)newValue.at(9) == 0xe1 && (uint8_t)newValue.at(10) == 0x00) {

        Speed = 0;
        horizonPaused = true;
        qDebug() << "stop from the treadmill";
    } else if (TP1 && uuid == QBluetoothUuid((quint16)0x2ADA) && newValue.length() == 2 &&
               (uint8_t)newValue.at(0) == 0x02 && (uint8_t)newValue.at(1) == 0x01) {
        // TP1 treadmill start command received
        qDebug() << "TP1 treadmill: received start packet from treadmill, sending start command";
        emit debug(QStringLiteral("TP1 treadmill: received start packet from treadmill, sending start command"));

        if (gattFTMSService) {
            uint8_t write[] = {FTMS_REQUEST_CONTROL};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "requestControl", false, false);
            write[0] = {FTMS_START_RESUME};
            writeCharacteristic(gattFTMSService, gattWriteCharControlPointId, write, sizeof(write), "start TP1", false, false);
        }
    } else if (uuid == QBluetoothUuid((quint16)0x2AD2)) {
        union flags {
            struct {
                uint16_t moreData : 1;
                uint16_t avgSpeed : 1;
                uint16_t instantCadence : 1;
                uint16_t avgCadence : 1;
                uint16_t totDistance : 1;
                uint16_t resistanceLvl : 1;
                uint16_t instantPower : 1;
                uint16_t avgPower : 1;
                uint16_t expEnergy : 1;
                uint16_t heartRate : 1;
                uint16_t metabolic : 1;
                uint16_t elapsedTime : 1;
                uint16_t remainingTime : 1;
                uint16_t spare : 3;
            };

            uint16_t word_flags;
        };

        flags Flags;
        int index = 0;
        Flags.word_flags = (newValue.at(1) << 8) | newValue.at(0);
        index += 2;

        if (!Flags.moreData) {
            Speed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                  (uint16_t)((uint8_t)newValue.at(index)))) /
                        100.0;
            index += 2;
            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        }

        if (Flags.avgSpeed) {
            double avgSpeed;
            avgSpeed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index)))) /
                       100.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Speed: ") + QString::number(avgSpeed));
        }

        if (Flags.instantCadence) {
            if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                double cadence = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                    (uint16_t)((uint8_t)newValue.at(index)))) /
                          2.0;
                parseCadence(cadence);
                cadenceAvailable = true;
                if (cadence > 0)
                    lastDeviceCadenceMs = QDateTime::currentMSecsSinceEpoch();
            }
            index += 2;
            emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));
        }

        if (Flags.avgCadence) {
            double avgCadence;
            avgCadence = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index)))) /
                         2.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Cadence: ") + QString::number(avgCadence));
        }

        if (Flags.totDistance) {
            if (treadmill_direct_distance) {
                setDirectDistance(((double)((((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                                             (uint32_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                            (uint32_t)((uint8_t)newValue.at(index)))) /
                                      1000.0,
                                  treadmill_direct_distance_increment);
            }
            index += 3;
        }

        if (!treadmill_direct_distance) {
            Distance += ((Speed.value() / 3600000.0) *
                         ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
        }

        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

        if (Flags.resistanceLvl) {
            Resistance = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;
            emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
        }

        if (Flags.instantPower) {
            if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                           .toString()
                           .startsWith(QStringLiteral("Disabled")))
                m_watt = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;
            emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
        }

        if (Flags.avgPower && newValue.length() > index + 1) {
            double avgPower;
            avgPower = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;
            emit debug(QStringLiteral("Current Average Watt: ") + QString::number(avgPower));
        }

        if (Flags.expEnergy && newValue.length() > index + 1) {
            /*KCal = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                             (uint16_t)((uint8_t)newValue.at(index))));*/
            index += 2;

                   // energy per hour
            index += 2;

                   // energy per minute
            index += 1;
        }

        if (watts(weight))
            KCal += ((((0.048 * ((double)watts(weight)) + 1.19) *
                       weight * 3.5) /
                      200.0) /
                     (60000.0 /
                      ((double)lastRefreshCharacteristicChanged.msecsTo(
                          now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                   // kg * 3.5) / 200 ) / 60

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = (uint8_t)KeepAwakeHelper::heart();
        else
#endif
        {
            if (Flags.heartRate && !disable_hr_frommachinery && newValue.length() > index) {
                // Heart is set at the end of the function, as for 0x2ACD
                heart = ((double)(((uint8_t)newValue.at(index))));
                // index += 1; // NOTE: clang-analyzer-deadcode.DeadStores
                emit debug(QStringLiteral("Current Heart: ") + QString::number(heart));
            } else {
                Flags.heartRate = false;
            }
        }

        if (Flags.metabolic) {
            // todo
        }

        if (Flags.elapsedTime) {
            // todo
        }

        if (Flags.remainingTime) {
            // todo
        }

    } else if (uuid == QBluetoothUuid((quint16)0x2ACD)) {
        bool horizon_treadmill_7_0_at_24 = settings.value(QZSettings::horizon_treadmill_7_0_at_24, QZSettings::default_horizon_treadmill_7_0_at_24).toBool();
        bool horizon_treadmill_omega_z = settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
        bool horizon_treadmill_7_8 = settings.value(QZSettings::horizon_treadmill_7_8, QZSettings::default_horizon_treadmill_7_8).toBool() || horizon_treadmill_omega_z;
        bool miles = settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
        lastPacket = newValue;

        // default flags for this treadmill is 84 04

        union flags {
            struct {

                uint16_t moreData : 1;
                uint16_t avgSpeed : 1;
                uint16_t totalDistance : 1;
                uint16_t inclination : 1;
                uint16_t elevation : 1;
                uint16_t instantPace : 1;
                uint16_t averagePace : 1;
                uint16_t expEnergy : 1;
                uint16_t heartRate : 1;
                uint16_t metabolic : 1;
                uint16_t elapsedTime : 1;
                uint16_t remainingTime : 1;
                uint16_t forceBelt : 1;
                uint16_t spare : 3;
            };

            uint16_t word_flags;
        };

        flags Flags;
        int index = 0;
        Flags.word_flags = (newValue.at(1) << 8) | newValue.at(0);
        index += 2;
        const double miles_conversion = 0.621371;

        if (!Flags.moreData) {
            double speed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                     (uint16_t)((uint8_t)newValue.at(index)))) /
                           100.0;
            bool fitshow_treadmill_miles = settings.value(QZSettings::fitshow_treadmill_miles, QZSettings::default_fitshow_treadmill_miles).toBool();
            if(BOWFLEX_T9 && fitshow_treadmill_miles) {
                // this treadmill sends the speed in miles!
                speed *= miles_conversion;
            } else if(T3G_ELITE) {
                if(miles) {
                    // this treadmill sends the speed in miles when miles_unit is enabled!
                    speed /= miles_conversion;
                }
            } else if(THERUN_T15 && miles) {
                // this treadmill sends the speed in miles when miles_unit is enabled!
                speed /= miles_conversion;
            }
            if(!mobvoi_tmp_treadmill || (mobvoi_tmp_treadmill && !horizonPaused))
                parseSpeed(speed);
            if (physicalResumeEnabled()) {
                const double restore = physicalResumeSpeed.motion(
                    speed, startupClock.elapsed(), autoResistanceEnable && gattFTMSService && !gattCustomService,
                    requestSpeed != -1 || requestStart != -1 || requestStop != -1 || requestPause != -1);
                if (restore > 0) {
                    // This is the machine's raw speed, so do not apply gain/offset again.
                    requestSpeed = restore;
                    emit debug(QStringLiteral("FS physical resume: restoring motor speed ") + QString::number(restore));
                }
            }
            index += 2;
            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
        }

        if (Flags.avgSpeed) {
            double avgSpeed;
            avgSpeed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index)))) /
                       100.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Speed: ") + QString::number(avgSpeed));
        }

        if (Flags.totalDistance) {
            if (treadmill_direct_distance) {
                setDirectDistance(((double)((((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                                             (uint32_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                            (uint32_t)((uint8_t)newValue.at(index)))) /
                                      1000.0,
                                  treadmill_direct_distance_increment);
            }
            index += 3;
        }
        {
            if (firstDistanceCalculated && !isPaused() && !treadmill_direct_distance)
                Distance += ((Speed.value() / 3600000.0) *
                             ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
            distanceEval = true;
        }

        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

        if (Flags.inclination) {
            if(domyos_treadmill_ts100) {
                // Domyos TS100 has a fixed 15° inclination
                Inclination = 15;
            } else if(!tunturi_t60_treadmill && !ICONCEPT_FTMS_treadmill && !T01) {
                double incline = (double)((int16_t)(((int16_t)(int8_t)newValue.at(index + 1) << 8) |
                                                   (uint8_t)newValue.at(index))) / 10.0;
                // Vision T600 reports 6.6, 13.3, 20, 33.3 for 1, 2, 3, 5 percent.
                if (vision_treadmill)
                    incline *= 0.15;
                parseInclinationOverride(incline);
            } else if(ICONCEPT_FTMS_treadmill || T01) {
                uint8_t val1 = (uint8_t)newValue.at(index);
                uint8_t val2 = (uint8_t)newValue.at(index + 1);
                if(val1 == 0x3C && val2 == 0x00) {
                    Inclination = 1;
                } else if(val1 == 0x82 && val2 == 0x00) {
                    Inclination = 2;
                } else if(val1 == 0xC8 && val2 == 0x00) {
                    Inclination = 3;
                } else if(val1 == 0x04 && val2 == 0x01) {
                    Inclination = 4;
                } else if(val1 == 0x4A && val2 == 0x01) {
                    Inclination = 5;
                } else if(val1 == 0x90 && val2 == 0x01) {
                    Inclination = 6;
                } else if(val1 == 0xCC && val2 == 0x01) {
                    Inclination = 7;
                } else if(val1 == 0x12 && val2 == 0x02) {
                    Inclination = 8;
                } else if(val1 == 0x58 && val2 == 0x02) {
                    Inclination = 9;
                } else if(val1 == 0x94 && val2 == 0x02) {
                    Inclination = 10;
                } else if(val1 == 0xDA && val2 == 0x02) {
                    Inclination = 11;
                } else if(val1 == 0x20 && val2 == 0x03) {
                    Inclination = 12;
                } else if(val1 == 0x5C && val2 == 0x03) {
                    Inclination = 13;
                } else if(val1 == 0xA2 && val2 == 0x03) {
                    Inclination = 14;
                } else if(val1 == 0xE8 && val2 == 0x03) {
                    Inclination = 15;                    
                } else {
                    Inclination = 0;
                }
            }
            index += 4; // the ramo value is useless
            emit debug(QStringLiteral("Current Inclination: ") + QString::number(Inclination.value()));
        } else if(domyos_treadmill_ts100) {
            // Domyos TS100 has a fixed 15° inclination (no inclination flag in 2ACD)
            Inclination = 15;
            emit debug(QStringLiteral("Current Inclination (TS100 fixed): ") + QString::number(Inclination.value()));
        }

        if (Flags.elevation) {
            index += 4; // TODO
        }

        if (Flags.instantPace) {
            index += 1; // TODO
        }

        if (Flags.averagePace) {
            index += 1; // TODO
        }

        if (Flags.expEnergy) {
            /*KCal = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                             (uint16_t)((uint8_t)newValue.at(index))));*/
            index += 2;

            // energy per hour
            index += 2;

            // energy per minute
            index += 1;
        }
        if (firstDistanceCalculated &&
            watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()))
            KCal +=
                ((((0.048 *
                        ((double)watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) +
                    1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 /
                  ((double)lastRefreshCharacteristicChanged.msecsTo(
                      now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                        // kg * 3.5) / 200 ) / 60
        distanceEval = true;

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = (uint8_t)KeepAwakeHelper::heart();
        else
#endif
        {
            if (Flags.heartRate) {
                if (index < newValue.length()) {

                    heart = ((double)(((uint8_t)newValue.at(index))));
                    emit debug(QStringLiteral("Current Heart: ") + QString::number(heart));
                } else {
                    emit debug(QStringLiteral("Error on parsing heart!"));
                }
                index += 1;
            }
        }

        if (Flags.metabolic) {
            index += 1;
            // todo
        }

        if (Flags.elapsedTime) {
            if (index + 1 < newValue.length()) {
                static uint16_t old_local_elapsed = 0;
                static QDateTime last_local_elapsed_change = QDateTime::currentDateTime();
                uint16_t local_elapsed = ((((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                             (uint16_t)((uint8_t)newValue.at(index))));
                qDebug() << QStringLiteral("Local Time Elapsed") << local_elapsed;
                // this treadmill sends here if the user is really running
                if(old_local_elapsed != local_elapsed) {
                    last_local_elapsed_change = QDateTime::currentDateTime();
                    horizonPaused = false;
                }
                QDateTime current_time = QDateTime::currentDateTime();
                 // Only if more than 2 seconds have passed since the last update
                 if(mobvoi_tmp_treadmill && last_local_elapsed_change.secsTo(current_time) >= 2) {
                    Speed = 0;
                    horizonPaused = true;
                    qDebug() << "Forcing Speed to 0 since the treadmill saws that the user is not really running";
                }
                old_local_elapsed = local_elapsed;
            }
            index += 2;
        }

        if (Flags.remainingTime) {
            // todo
        }

        if (Flags.forceBelt) {
            // todo
        }
    } else if (uuid == QBluetoothUuid((quint16)0x2ACE)) {
        union flags {
            struct {
                uint32_t moreData : 1;
                uint32_t avgSpeed : 1;
                uint32_t totDistance : 1;
                uint32_t stepCount : 1;
                uint32_t strideCount : 1;
                uint32_t elevationGain : 1;
                uint32_t rampAngle : 1;
                uint32_t resistanceLvl : 1;
                uint32_t instantPower : 1;
                uint32_t avgPower : 1;
                uint32_t expEnergy : 1;
                uint32_t heartRate : 1;
                uint32_t metabolicEq : 1;
                uint32_t elapsedTime : 1;
                uint32_t remainingTime : 1;
                uint32_t movementDirection : 1;
                uint32_t spare : 8;
            };

            uint32_t word_flags;
        };

        flags Flags;
        int index = 0;
        Flags.word_flags = (newValue.at(2) << 16) | (newValue.at(1) << 8) | newValue.at(0);
        index += 3;

        if (!Flags.moreData && newValue.length() > index + 1) {
            parseSpeed(((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                              (uint16_t)((uint8_t)newValue.at(index)))) /
                       100.0);
            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
            index += 2;
        }

        if (Flags.avgSpeed && newValue.length() > index + 1) {
            double avgSpeed;
            avgSpeed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index)))) /
                       100.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Speed: ") + QString::number(avgSpeed));
        }

        if (Flags.totDistance && newValue.length() > index + 2) {
            if (treadmill_direct_distance) {
                setDirectDistance(((double)((((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                                             (uint32_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                            (uint32_t)((uint8_t)newValue.at(index)))) /
                                      1000.0,
                                  treadmill_direct_distance_increment);
            } else {
                if (firstDistanceCalculated)
                    Distance += ((Speed.value() / 3600000.0) *
                                 ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
            }
            index += 3;
            distanceEval = true;
        } else {
            if (firstDistanceCalculated && !treadmill_direct_distance)
                Distance += ((Speed.value() / 3600000.0) *
                             ((double)lastRefreshCharacteristicChanged.msecsTo(now)));
            distanceEval = true;
        }

        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

        if (Flags.stepCount && newValue.length() > index + 1) {
            if (settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                double cadence = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                    (uint16_t)((uint8_t)newValue.at(index))));
                parseCadence(cadence);
                cadenceAvailable = true;
                if (cadence > 0)
                    lastDeviceCadenceMs = QDateTime::currentMSecsSinceEpoch();
            }
            emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));

            index += 2;
            index += 2;
        }

        if (Flags.strideCount) {
            index += 2;
        }

        if (Flags.elevationGain) {
            index += 2;
            index += 2;
        }

        if (Flags.rampAngle) {
            index += 2;
            index += 2;
        }

        if (Flags.resistanceLvl && newValue.length() > index + 1) {
            Resistance = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;
            emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
        }

        if (Flags.instantPower && newValue.length() > index + 1) {
            if (!powerReceivedFromPowerSensor)
                m_watt = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
            emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
            index += 2;
        }

        if (Flags.avgPower && newValue.length() > index + 1) {
            double avgPower;
            avgPower = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index))));
            emit debug(QStringLiteral("Current Average Watt: ") + QString::number(avgPower));
            index += 2;
        }

        if (Flags.expEnergy && newValue.length() > index + 1) {
            /*KCal = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                             (uint16_t)((uint8_t)newValue.at(index))));*/
            index += 2;

            // energy per hour
            index += 2;

            // energy per minute
            index += 1;
        }

        if (firstDistanceCalculated &&
            watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()))
            KCal +=
                ((((0.048 *
                        ((double)watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) +
                    1.19) *
                   settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                  200.0) /
                 (60000.0 /
                  ((double)lastRefreshCharacteristicChanged.msecsTo(
                      now)))); //(( (0.048* Output in watts +1.19) * body weight in
                                                        // kg * 3.5) / 200 ) / 60
        distanceEval = true;

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = (uint8_t)KeepAwakeHelper::heart();
        else
#endif
        {
            if (Flags.heartRate && !disable_hr_frommachinery && newValue.length() > index) {
                // Heart is set at the end of the function, as for 0x2ACD
                heart = ((double)(((uint8_t)newValue.at(index))));
                // index += 1; // NOTE: clang-analyzer-deadcode.DeadStores
                emit debug(QStringLiteral("Current Heart: ") + QString::number(heart));
            } else {
                Flags.heartRate = false;
            }
        }

        if (Flags.metabolicEq) {
            // todo
        }

        if (Flags.elapsedTime) {
            // todo
        }

        if (Flags.remainingTime) {
            // todo
        }
    } else if (uuid == QBluetoothUuid::RSCMeasurement) {
        uint8_t flags = (uint8_t)newValue.at(0);
        bool InstantaneousStrideLengthPresent = (flags & 0x01);
        bool TotalDistancePresent = (flags & 0x02) ? true : false;
        bool WalkingorRunningStatusbits = (flags & 0x04) ? true : false;
        bool double_cadence = settings
                                  .value(QZSettings::powr_sensor_running_cadence_double,
                                         QZSettings::default_powr_sensor_running_cadence_double)
                                  .toBool();
        double cadence_multiplier = 1.0;
        if (double_cadence)
            cadence_multiplier = 2.0;

        // Unit is in m/s with a resolution of 1/256
        uint16_t speedMs = (((uint16_t)((uint8_t)newValue.at(2)) << 8) | (uint16_t)((uint8_t)newValue.at(1)));
        double speed = (((double)speedMs) / 256.0) * 3.6; // km/h
        double cadence = (uint8_t)newValue.at(3) * cadence_multiplier;
        if (newValue.length() >= 6 && InstantaneousStrideLengthPresent) {
            instantaneousStrideLengthCMAvailableFromDevice = true;
            InstantaneousStrideLengthCM =
                (((uint16_t)((uint8_t)newValue.at(5)) << 8) | (uint16_t)((uint8_t)newValue.at(4))) / 2;
            emit instantaneousStrideLengthChanged(InstantaneousStrideLengthCM.value());
            qDebug() << QStringLiteral("Current InstantaneousStrideLengthCM:") << InstantaneousStrideLengthCM.value();
            if (InstantaneousStrideLengthCM.value() == 0) {
                GroundContactMS.setValue(0);
                VerticalOscillationMM.setValue(0);
                emit groundContactChanged(GroundContactMS.value());
                emit verticalOscillationChanged(VerticalOscillationMM.value());
                qDebug() << QStringLiteral("Current GroundContactMS:") << GroundContactMS.value();
                qDebug() << QStringLiteral("Current VerticalOscillationMM:") << VerticalOscillationMM.value();
            }
        }

        // Set also when RSC is ignored below: once the sensor goes silent, the estimate must not get in before the
        // next RSC packet.
        if (cadence > 0)
            lastDeviceCadenceMs = QDateTime::currentMSecsSinceEpoch();
        // With a cadence sensor selected in the settings an external cadence wins over RSC, but only while it comes:
        // with a selected sensor that is off or not there RSC is still the real cadence. lastCadenceSensorMs is also
        // set by the running power sensor, which calls cadenceSensor() too.
        bool hasCadenceSensor =
            !settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                 .toString()
                 .startsWith(QStringLiteral("Disabled"));
        if (hasCadenceSensor && lastCadenceSensorMs > 0 &&
            QDateTime::currentMSecsSinceEpoch() - lastCadenceSensorMs < 3000) {
            emit debug(QStringLiteral("RSC cadence ignored, the external cadence sensor is used: ") +
                       QString::number(cadence));
        } else {
            parseCadence(cadence);
            cadenceAvailable = true;
            emit cadenceChanged(cadence);
            emit debug(QStringLiteral("Current Cadence: ") + QString::number(cadence));
        }
    }

    qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
        if (heart > 0 && !disable_hr_frommachinery) {
            Heart = heart;
            lastDeviceHeartMs = nowMs;
        } else {
            // The treadmill heart rate comes only in some packets (not in RSC): a value received in the last 3
            // seconds is still current, the external one is used only without it.
            bool deviceHeartRecent = !disable_hr_frommachinery && lastDeviceHeartMs > 0 &&
                                     nowMs - lastDeviceHeartMs < 3000;
            update_hr_from_external(!deviceHeartRecent);
        }
    } else {
        rememberUnusedDeviceHeart(heart);
    }

    bool watchCadence = cadenceFromAppleWatch();

    // Calculate cadence from speed if not available from FTMS/RSC or an external cadence sensor and no external
    // power sensor. They come in separate packets: a cadence received in the last 3 seconds is still current.
    bool deviceCadenceRecent = lastDeviceCadenceMs > 0 && nowMs - lastDeviceCadenceMs < 3000;
    bool sensorCadenceRecent = lastCadenceSensorMs > 0 && nowMs - lastCadenceSensorMs < 3000;
    if (!watchCadence && !cadenceAvailable && !deviceCadenceRecent && !sensorCadenceRecent && Speed.value() > 0) {
        bool garminCompanion =
            settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool();
        bool hasPowerSensor = !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                                  .toString()
                                  .startsWith(QStringLiteral("Disabled"));
        if (!hasPowerSensor && !garminCompanion) {
            double calculatedCadence = calculateCadenceFromSpeed(Speed.value());
            if (calculatedCadence > 0) {
                evaluateStepCount(true);
                parseCadence(calculatedCadence);
                emit debug(QStringLiteral("Current Cadence (calculated from speed): ") + QString::number(Cadence.value()));
            }
        }
    }

    if (Speed.value() > 0) {
        lastNonZeroSpeedTimestamp = QDateTime::currentMSecsSinceEpoch();
        lastStart = 0;
    } else
        lastStop = 0;

    if (distanceEval) {
        firstDistanceCalculated = true;
        lastRefreshCharacteristicChanged = now;
    }

    // m_control is null only when notifications are fed without a controller (regression tests)
    if (m_control && m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }
}

void horizontreadmill::stateChanged(QLowEnergyService::ServiceState state) {
    QSettings settings;
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    QBluetoothUuid _gattWriteCharCustomService((quint16)0xFFF3);
    QBluetoothUuid _gattWriteCharMerachUnlock(QStringLiteral("59554c55-0000-6666-8888-4d4552414348"));
    QBluetoothUuid _gattWriteCharControlPointId((quint16)0x2AD9);
    QBluetoothUuid _gattTreadmillDataId((quint16)0x2ACD);
    QBluetoothUuid _gattCrossTrainerDataId((quint16)0x2ACE);
    QBluetoothUuid _gattInclinationSupported((quint16)0x2AD5);
    QBluetoothUuid _YpooMiniProCharId(QStringLiteral("d18d2c10-c44c-11e8-a355-529269fb1459"));
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        qDebug() << QStringLiteral("stateChanged") << s->serviceUuid() << s->state();

        if(s->serviceUuid() == DomyosServiceId && DOMYOS) {
            settings.setValue(QZSettings::domyostreadmill_notfmts, true);
            settings.sync();
            if(homeform::singleton())
                homeform::singleton()->setToastRequested(QObject::tr("Domyos Treadmill presents itself like a FTMS but it's not. Restart QZ to apply the fix, thanks."));
            return;
        }

        if (s->state() != QLowEnergyService::ServiceDiscovered && s->state() != QLowEnergyService::InvalidService) {
            qDebug() << QStringLiteral("not all services discovered");
            return;
        }
    }

    qDebug() << QStringLiteral("all services discovered!");

    // a Matrix bike connected as a treadmill: QZ changes nothing by itself, homeform asks to set it in FTMS Bike
    if (!consoleTypeHintSent) {
        for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
            if (s->state() != QLowEnergyService::ServiceDiscovered ||
                s->serviceUuid() != QBluetoothUuid((quint16)0x1826))
                continue;
            QList<QBluetoothUuid> ftmsCharacteristics;
            const auto ftmsCharacteristicsList = s->characteristics();
            for (const QLowEnergyCharacteristic &c : ftmsCharacteristicsList)
                ftmsCharacteristics.append(c.uuid());
            const QString ftmsTreadmill =
                settings.value(QZSettings::ftms_treadmill, QZSettings::default_ftms_treadmill).toString();
            if (sendsOnlyBikeData(ftmsCharacteristics, bluetoothDevice.name(), ftmsTreadmill)) {
                consoleTypeHintSent = true;
                emit debug(QStringLiteral("FTMS service has only Indoor Bike Data: a bike connected as a treadmill"));
                emit consoleTypeHintFound(BikeDataConsoleTypeHint, bluetoothDevice.name());
            }
            break;
        }
    }

    notificationSubscribed = 0;

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (s->state() == QLowEnergyService::ServiceDiscovered) {
            // establish hook into notifications
            connect(s, &QLowEnergyService::characteristicChanged, this, &horizontreadmill::characteristicChanged);
            connect(s, &QLowEnergyService::characteristicWritten, this, &horizontreadmill::characteristicWritten);
            connect(s, &QLowEnergyService::characteristicRead, this, &horizontreadmill::characteristicRead);
            connect(
                s, static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &horizontreadmill::errorService);
            connect(s, &QLowEnergyService::descriptorWritten, this, &horizontreadmill::descriptorWritten);
            connect(s, &QLowEnergyService::descriptorRead, this, &horizontreadmill::descriptorRead);

            qDebug() << s->serviceUuid() << QStringLiteral("connected!");

            auto characteristics_list = s->characteristics();
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                qDebug() << QStringLiteral("char uuid") << c.uuid() << QStringLiteral("handle") << c.handle() << c.properties();

                if (c.uuid() == _gattWriteCharControlPointId) {
                    qDebug() << QStringLiteral("FTMS service and Control Point found");
                    gattWriteCharControlPointId = c;
                    gattFTMSService = s;
                } else if (c.uuid() == _gattTreadmillDataId && gattFTMSService == nullptr) {
                    // some treadmills doesn't have the control point so i need anyway to get the FTMS Service at least
                    gattFTMSService = s;
                } else if (c.uuid() == _gattCrossTrainerDataId && gattFTMSService == nullptr) {
                    // some treadmills doesn't have the control point and also are Cross Trainer devices so i need
                    // anyway to get the FTMS Service at least
                    gattFTMSService = s;
                } else if(c.uuid() == _YpooMiniProCharId && (YPOO_MINI_PRO || RENPHO_RQ004)) {
                    qDebug() << QStringLiteral("YPOO MINI PRO Control Point found");
                    gattWriteCharControlPointIdYpooMiniPro = c;
                }
                /* else if (c.uuid() == _gattInclinationSupported) {
                    s->readCharacteristic(c);
                    qDebug() << s->serviceUuid() << c.uuid() << "reading!";
                }*/

                if (MERACH_TREADMILL &&
                    (c.properties() & QLowEnergyCharacteristic::Write) &&
                    c.uuid() == _gattWriteCharMerachUnlock) {
                    qDebug() << QStringLiteral("Merach unlock Control Point found");
                    gattWriteCharMerachUnlock = c;
                    gattMerachUnlockService = s;
                } else if (c.properties() & QLowEnergyCharacteristic::Write &&
                    c.uuid() == _gattWriteCharCustomService &&
                    !BOWFLEX_T9 && !MX_TM && !RENPHO_RQ004 &&
                    !settings
                         .value(QZSettings::horizon_treadmill_force_ftms,
                                QZSettings::default_horizon_treadmill_force_ftms)
                         .toBool()) {
                    qDebug() << QStringLiteral("Custom service and Control Point found");
                    gattWriteCharCustomService = c;
                    gattCustomService = s;
                }
            }
        }
    }

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (s->state() == QLowEnergyService::ServiceDiscovered) {
            auto characteristics_list = s->characteristics();
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                auto descriptors_list = c.descriptors();
                for (const QLowEnergyDescriptor &d : qAsConst(descriptors_list)) {
                    qDebug() << QStringLiteral("descriptor uuid") << d.uuid() << QStringLiteral("handle") << d.handle();
                }

                if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify &&
                    // if it's a FTMS treadmill and has FTMS and/or RSC service too
                    ((((gattFTMSService && s->serviceUuid() == gattFTMSService->serviceUuid())
                       || (s->serviceUuid() == QBluetoothUuid::RunningSpeedAndCadence))
                      && !gattCustomService) ||
                     (gattCustomService && s->serviceUuid() == gattCustomService->serviceUuid()))) {
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                        notificationSubscribed++;
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("notification subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Indicate) == QLowEnergyCharacteristic::Indicate &&
                           // FTMS indications, plus the Merach unlock indication characteristic.
                           (((gattFTMSService && s->serviceUuid() == gattFTMSService->serviceUuid() &&
                              !gattCustomService) ||
                             (MERACH_TREADMILL && gattMerachUnlockService &&
                              s->serviceUuid() == gattMerachUnlockService->serviceUuid() &&
                              c.uuid() == _gattWriteCharMerachUnlock)))) {
                    QByteArray descriptor;
                    descriptor.append((char)0x02);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                        notificationSubscribed++;
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("indication subscribed!");
                }
            }
        }
    }

    // ******************************************* virtual treadmill init *************************************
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
        bool virtual_device_force_bike =
            settings.value(QZSettings::virtual_device_force_bike, QZSettings::default_virtual_device_force_bike)
                .toBool();
        if (virtual_device_enabled) {
            if (!virtual_device_force_bike) {
                debug("creating virtual treadmill interface...");
                auto virtualTreadmill = new virtualtreadmill(this, noHeartService);
                connect(virtualTreadmill, &virtualtreadmill::debug, this, &horizontreadmill::debug);
                connect(virtualTreadmill, &virtualtreadmill::changeInclination, this,
                        &horizontreadmill::changeInclinationRequested);
                connect(virtualTreadmill, &virtualtreadmill::ftmsCharacteristicChanged, this,
                        &horizontreadmill::ftmsCharacteristicChanged);
                this->setVirtualDevice(virtualTreadmill, VIRTUAL_DEVICE_MODE::PRIMARY);
            } else {
                debug("creating virtual bike interface...");
                auto virtualBike = new virtualbike(this);
                connect(virtualBike, &virtualbike::changeInclination, this,
                        &horizontreadmill::changeInclinationRequested);
                this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::ALTERNATIVE);
            }
        }
        firstStateChanged = 1;
        // ********************************************************************************************************
    }
}

void horizontreadmill::changeInclinationRequested(double grade, double percentage) {
    if (percentage < minInclination)
        percentage = minInclination;
    changeInclination(grade, percentage);
}

void horizontreadmill::ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                                 const QByteArray &newValue) {
    Q_UNUSED(characteristic);

    if (newValue.isEmpty()) {
        return;
    }

    // SW treadmills: forward FTMS Start (0x07) from virtual treadmill to the real treadmill only if stopped.
    if ((quint8)newValue.at(0) == 0x07 && SW_TREADMILL && currentSpeed().value() == 0.0) {
        qDebug() << "SW FTMS start received from virtual treadmill -> starting real treadmill";
        start();
    }
}

void horizontreadmill::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + QStringLiteral(" ") + newValue.toHex(' '));

    if (notificationSubscribed)
        notificationSubscribed--;

    if (!notificationSubscribed) {
        if(homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Treadmill ready"));
        }
        initRequest = true;
        emit connectedAndDiscovered();
    }
}

void horizontreadmill::descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorRead ") << descriptor.name() << descriptor.uuid() << newValue.toHex(' ');
}

void horizontreadmill::characteristicWritten(const QLowEnergyCharacteristic &characteristic,
                                             const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void horizontreadmill::characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicRead ") << characteristic.uuid() << newValue.toHex(' ');
    QBluetoothUuid _gattInclinationSupported((quint16)0x2AD5);
    if(characteristic.uuid() == _gattInclinationSupported && newValue.length() > 2) {
        minInclination = ((double)(
             (int16_t)(
                 ((int16_t)(int8_t)newValue.at(1) << 8) |
                 (uint8_t)newValue.at(0)
                 )
             ) /
         10.0);
        qDebug() << "new minInclination is " << minInclination;
    }
}

void horizontreadmill::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

    initRequest = false;
    firstStateChanged = 0;
    auto services_list = m_control->services();

    // Check if DOMYOS device has native service
    QBluetoothUuid _FTMSServiceId((quint16)0x1826);
    bool hasNativeDomyosService = false;

    if (DOMYOS) {
        for (const QBluetoothUuid &s : qAsConst(services_list)) {
            if (s == DomyosServiceId) {
                hasNativeDomyosService = true;
                qDebug() << "Native Domyos service found";
                break;
            }
        }
    }

    for (const QBluetoothUuid &s : qAsConst(services_list)) {
            // If DOMYOS without native service, discover only FTMS (1826)
            if (DOMYOS && !hasNativeDomyosService && s != _FTMSServiceId) {
                qDebug() << s << "skipping (DOMYOS-TC will use only FTMS)";
                continue;
            }
            if (TM55_TREADMILL && s != _FTMSServiceId) {
                qDebug() << s << "skipping (TM55 treadmill will use only FTMS 0x1826)";
                continue;
            }
            // with BlueZ the T202-04's 0x1801 service never finishes discovering
            if (HORIZON_T202_04 && s != QBluetoothUuid((quint16)0xFFF0)) {
                qDebug() << s << "skipping (T202-04 uses only 0xFFF0)";
                continue;
            }

            qDebug() << s << "discovering...";
            gattCommunicationChannelService.append(m_control->createServiceObject(s));
            connect(gattCommunicationChannelService.constLast(), &QLowEnergyService::stateChanged, this,
                    &horizontreadmill::stateChanged);
            gattCommunicationChannelService.constLast()->discoverDetails();
    }
}

void horizontreadmill::errorService(QLowEnergyService::ServiceError err) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("horizontreadmill::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void horizontreadmill::error(QLowEnergyController::Error err) {

    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("horizontreadmill::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void horizontreadmill::deviceDiscovered(const QBluetoothDeviceInfo &device) {

    // ***************************************************************************************************************
    // horizon treadmill and F80 treadmill, so if we want to add inclination support we have to separate the 2
    // devices
    // ***************************************************************************************************************

    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        QSettings settings;
        bluetoothDevice = device;
        vision_treadmill = device.name().toUpper().startsWith(QStringLiteral("VISION ID "));
        if (vision_treadmill) {
            qDebug() << QStringLiteral("VISION TREADMILL workaround ON!");
        }
        domyos_tc_treadmill = device.name().toUpper().startsWith(QStringLiteral("DOMYOS-TC-"));
        domyos_tc_ftms_control_requested = false;
        ks_esp_treadmill = device.name().toUpper().startsWith(QStringLiteral("KS-ESP-"));
        if (ks_esp_treadmill) {
            maxInclination = 25.0;
            qDebug() << QStringLiteral("KS-ESP treadmill: 25% max inclination");
        }
        JFTM_T202 = device.name().toUpper().startsWith(QStringLiteral("JFTM T202"));
        HORIZON_T202_04 = device.name().toUpper().startsWith(QStringLiteral("HORIZON T202-4"));
        if (HORIZON_T202_04) {
            qDebug() << QStringLiteral("HORIZON T202-04 workaround ON!");
        }
        SW3925EAI_TREADMILL = device.name().toUpper().startsWith(QStringLiteral("SW3925EAI-"));
        if (SW3925EAI_TREADMILL) {
            qDebug() << QStringLiteral("SW3925EAI FTMS speed workaround ON!");
        }

        if (device.name().toUpper().startsWith(QStringLiteral("MOBVOI TMP"))) {
            mobvoi_tmp_treadmill = true;
            qDebug() << QStringLiteral("MOBVOI TMP workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("MOBVOI TM"))) {
            mobvoi_treadmill = true;
            qDebug() << QStringLiteral("MOBVOI TM workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("KETTLER TREADMILL"))) {
            kettler_treadmill = true;
            qDebug() << QStringLiteral("KETTLER TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("WELLFIT TM"))) {
            wellfit_treadmill = true;
            qDebug() << QStringLiteral("WELLFIT TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("ANPLUS-"))) {
            anplus_treadmill = true;
            qDebug() << QStringLiteral("ANPLUS TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("RUN BT-"))) {
            run_bt_treadmill = true;
            qDebug() << QStringLiteral("RUN BT- TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("TUNTURI T60-")) ||
                   device.name().toUpper().startsWith(QStringLiteral("TUNTURI T90-"))) {
            tunturi_t60_treadmill = true;
            qDebug() << QStringLiteral("TUNTURI T60 TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("F85"))) {
            sole_f85_treadmill = true;
            settings.setValue(QZSettings::treadmill_step_incline, 1.0); // this treadmill doesn't handle 0.5 inclination
            minInclination = -5.0;
            qDebug() << QStringLiteral("SOLE F85 TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("F89"))) {
            sole_f89_treadmill = true;
            minInclination = -5.0;
            qDebug() << QStringLiteral("SOLE F89 TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("TT8"))) {
            sole_tt8_treadmill = true;
            minInclination = -6.0;
            qDebug() << QStringLiteral("SOLE TT8 TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("ADIDAS"))) {
            adidas_treadmill = true;
            minInclination = -6.0;
            maxInclination = 40.0;
            qDebug() << QStringLiteral("ADIDAS TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("SHRED"))) {
            zipro_shred_treadmill = true;
            maxInclination = 40.0;
            qDebug() << QStringLiteral("ZIPRO SHRED TREADMILL 40% inclination enabled");
        } else if (device.name().toUpper().startsWith(QStringLiteral("S77"))) {
            sole_s77_treadmill = true;
            qDebug() << QStringLiteral("SOLE S77 TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("SCHWINN 810"))) {
            schwinn_810_treadmill = true;
            qDebug() << QStringLiteral("Schwinn 810 TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("YESOUL")) ||
                   device.name().toUpper().startsWith(QStringLiteral("YS_W2"))) {
            yesoul_treadmill = true;
            qDebug() << QStringLiteral("YESOUL TREADMILL workaround ON!");
        } else if (device.name().toUpper().startsWith(QStringLiteral("TREADMILL"))) { // Technogym Run
            technogymrun = true;
            qDebug() << QStringLiteral("Technogym Run TREADMILL workaround ON!");
        } else if(device.name().toUpper().startsWith(QStringLiteral("SW"))) {
            qDebug() << QStringLiteral("SW TREADMILL workaround ON!");
            SW_TREADMILL = true;
            disableAutoPause = true;
        } else if(device.name().toUpper().startsWith("HORIZON_7.8AT")) {
            HORIZON_78AT_treadmill = true;
            qDebug() << QStringLiteral("HORIZON_7.8AT workaround ON!");
        } else if(device.name().toUpper().startsWith("T01_")) {
            QSettings settings;
            T01 = true;
            iconcept_ftms_treadmill_inclination_table = settings.value(QZSettings::iconcept_ftms_treadmill_inclination_table, QZSettings::default_iconcept_ftms_treadmill_inclination_table).toBool();
            if(iconcept_ftms_treadmill_inclination_table) {
                ICONCEPT_FTMS_treadmill = true;
                qDebug() << QStringLiteral("ICONCEPT_FTMS_treadmill workaround ON!");
            } else {
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("T01_ device detected. If you see strange inclination values, enable 'IConcept FTMS Treadmill' in Treadmill Options settings."));
            }
        } else if ((device.name().toUpper().startsWith("DOMYOS"))) {
            qDebug() << QStringLiteral("DOMYOS found");
            DOMYOS = true;
            domyos_treadmill_ts100 = settings.value(QZSettings::domyos_treadmill_ts100, QZSettings::default_domyos_treadmill_ts100).toBool();
            if(domyos_treadmill_ts100) {
                qDebug() << QStringLiteral("Domyos TS100 mode ON - Fixed 15° inclination");
            }
        } else if ((device.name().toUpper().startsWith(QStringLiteral("BFX_T9")))) {
            qDebug() << QStringLiteral("BOWFLEX T9 found");
            BOWFLEX_T9 = true;
        } else if ((device.name().toUpper().startsWith(QStringLiteral("YPOO-MINI PRO-")))) {
            qDebug() << QStringLiteral("YPOO-MINI PRO found");
            YPOO_MINI_PRO = true;
        } else if (device.name().toUpper() == QStringLiteral("R-Q004")) {
            qDebug() << QStringLiteral("RENPHO R-Q004 found");
            RENPHO_RQ004 = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("MX-TM "))) {
            qDebug() << QStringLiteral("MX-TM found");
            MX_TM = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("FIT-TM-"))) {
            qDebug() << QStringLiteral("FIT-TM- found (real inclination)");
            FIT_TM = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("FIT-"))) {
            qDebug() << QStringLiteral("FIT- found");
            FIT = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("3G PRO "))) {
            qDebug() << QStringLiteral("3G PRO");
            T3G_PRO = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("3G ELITE "))) {
            qDebug() << QStringLiteral("3G ELITE");
            T3G_ELITE = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("TP1")) && device.name().length() == 3) {
            qDebug() << QStringLiteral("TP1 treadmill found");
            TP1 = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("TM4800-"))) {
            qDebug() << QStringLiteral("TM4800 treadmill found");
            TM4800 = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("TM4500"))) {
            qDebug() << QStringLiteral("TM4500 treadmill found");
            TM4500 = true;
            minInclination = -3.0;
        } else if (device.name().toUpper().startsWith(QStringLiteral("TM6500-"))) {
            qDebug() << QStringLiteral("TM6500 treadmill found");
            TM6500 = true;
            minInclination = -3.0;
        } else if (device.name().toUpper().startsWith(QStringLiteral("TM55-"))) {
            qDebug() << QStringLiteral("TM55 treadmill found; will use only FTMS service (0x1826)");
            TM55_TREADMILL = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("MRK-T"))) {
            qDebug() << QStringLiteral("MERACH treadmill workaround ON!");
            MERACH_TREADMILL = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("WT")) && device.name().length() == 5) {
            qDebug() << QStringLiteral("WT treadmill found");
            WT_TREADMILL = true;
        } else if (device.name().toUpper().startsWith(QStringLiteral("THERUN  T15"))) {
            qDebug() << QStringLiteral("THERUN T15 treadmill found");
            THERUN_T15 = true;
        } else if (device.name().compare(QStringLiteral("FIT3000"), Qt::CaseInsensitive) == 0) {
            // Go4Fit FIT3000: console range -6..48; whole-percent FTMS targets.
            // Keep the generic FTMS request-control/start sequence unchanged.
            minInclination = -6.0;
            maxInclination = 48.0;
            settings.setValue(QZSettings::treadmill_step_incline, 1.0);
            qDebug() << QStringLiteral("FIT3000 treadmill: -6..48 inclination enabled");
        } else if (device.name().startsWith(QStringLiteral("FS-"))) {
            qDebug() << QStringLiteral("FS- treadmill found");
            FS_TREADMILL = true;
            // FS- console range is -6..48 (approximately -3.5%..46% physical grade; support case 2026-10-31).
            minInclination = -6.0;
            maxInclination = 48.0;
        } else if (device.name().toUpper().startsWith(QStringLiteral("SF-T"))) {
            qDebug() << QStringLiteral("SF-T treadmill found");
            SF_TREADMILL = true;
        }

        if (device.name().toUpper().startsWith(QStringLiteral("TRX3500"))) {
            trx3500_treadmill = true;
            qDebug() << QStringLiteral("TRX3500 TREADMILL workaround ON!");            
#ifdef Q_OS_IOS            
            QZ_EnableDiscoveryCharsAndDescripttors = false;
#endif            
        } else if(device.name().toUpper().startsWith(QStringLiteral("TRX4500"))) {
            qDebug() << QStringLiteral("TRX4500 TREADMILL workaround ON!");
#ifdef Q_OS_IOS
            QZ_EnableDiscoveryCharsAndDescripttors = false;
#endif
        } else {
#ifdef Q_OS_IOS            
            QZ_EnableDiscoveryCharsAndDescripttors = true;
#endif            
        }

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &horizontreadmill::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &horizontreadmill::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &horizontreadmill::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &horizontreadmill::controllerStateChanged);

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

bool horizontreadmill::sendsOnlyBikeData(const QList<QBluetoothUuid> &ftmsCharacteristics, const QString &deviceName,
                                         const QString &ftmsTreadmill) {
    // the same name test as the CTM line of bluetooth::deviceDiscovered
    if (!deviceName.toUpper().startsWith(QStringLiteral("CTM")) || deviceName.length() < 15 ||
        deviceName.compare(ftmsTreadmill, Qt::CaseInsensitive) == 0)
        return false;
    return ftmsCharacteristics.contains(QBluetoothUuid((quint16)0x2AD2)) &&
           !ftmsCharacteristics.contains(QBluetoothUuid((quint16)0x2ACD)) &&
           !ftmsCharacteristics.contains(QBluetoothUuid((quint16)0x2ACE));
}

bool horizontreadmill::connected() {
    if (!m_control) {

        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

void horizontreadmill::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState) {
        physicalResumeSpeed.cancel();
        domyos_tc_ftms_control_requested = false;
        cancelStartupSpeed();
        requestSpeed = requestStart = -1;
    }
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");

        initDone = false;
        connectBackLater();
    }
}

const int CRC_TABLE[256] = {
    0,     4129,  8258,  12387, 16516, 20645, 24774, 28903, 33032, 37161, 41290, 45419, 49548, 53677, 57806, 61935,
    4657,  528,   12915, 8786,  21173, 17044, 29431, 25302, 37689, 33560, 45947, 41818, 54205, 50076, 62463, 58334,
    9314,  13379, 1056,  5121,  25830, 29895, 17572, 21637, 42346, 46411, 34088, 38153, 58862, 62927, 50604, 54669,
    13907, 9842,  5649,  1584,  30423, 26358, 22165, 18100, 46939, 42874, 38681, 34616, 63455, 59390, 55197, 51132,
    18628, 22757, 26758, 30887, 2112,  6241,  10242, 14371, 51660, 55789, 59790, 63919, 35144, 39273, 43274, 47403,
    23285, 19156, 31415, 27286, 6769,  2640,  14899, 10770, 56317, 52188, 64447, 60318, 39801, 35672, 47931, 43802,
    27814, 31879, 19684, 23749, 11298, 15363, 3168,  7233,  60846, 64911, 52716, 56781, 44330, 48395, 36200, 40265,
    32407, 28342, 24277, 20212, 15891, 11826, 7761,  3696,  65439, 61374, 57309, 53244, 48923, 44858, 40793, 36728,
    37256, 33193, 45514, 41451, 53516, 49453, 61774, 57711, 4224,  161,   12482, 8419,  20484, 16421, 28742, 24679,
    33721, 37784, 41979, 46042, 49981, 54044, 58239, 62302, 689,   4752,  8947,  13010, 16949, 21012, 25207, 29270,
    46570, 42443, 38312, 34185, 62830, 58703, 54572, 50445, 13538, 9411,  5280,  1153,  29798, 25671, 21540, 17413,
    42971, 47098, 34713, 38840, 59231, 63358, 50973, 55100, 9939,  14066, 1681,  5808,  26199, 30326, 17941, 22068,
    55628, 51565, 63758, 59695, 39368, 35305, 47498, 43435, 22596, 18533, 30726, 26663, 6336,  2273,  14466, 10403,
    52093, 56156, 60223, 64286, 35833, 39896, 43963, 48026, 19061, 23124, 27191, 31254, 2801,  6864,  10931, 14994,
    64814, 60687, 56684, 52557, 48554, 44427, 40424, 36297, 31782, 27655, 23652, 19525, 15522, 11395, 7392,  3265,
    61215, 65342, 53085, 57212, 44955, 49082, 36825, 40952, 28183, 32310, 20053, 24180, 11923, 16050, 3793,  7920,
};

// Horizon T202-04 (console firmware V3.002), service FFF0 only.
// Frame: 55 AA | seq | type | cmd | length | CRC-16/CCITT of the payload (0 if empty) | payload, all LE.
// 01/02 info, 01/12 workout data, 01/14 stop, 02/03 [1] start or resume / [0] pause, 02/05 speed * 10 in the
// console units, 02/06 incline * 10, xx/00 [cmd, 0] acknowledge.
void horizontreadmill::horizonT20204SendFrame(uint8_t type, uint8_t cmd, const uint8_t *payload, uint8_t len,
                                              const QString &info) {
    uint8_t frame[20] = {0x55, 0xaa};
    if (len > sizeof(frame) - 10) {
        return;
    }
    messageID++;
    frame[2] = messageID & 0xff;
    frame[3] = messageID >> 8;
    frame[4] = type;
    frame[5] = cmd;
    frame[6] = len;
    if (len > 0) {
        memcpy(&frame[10], payload, len);
        const uint16_t crc = (uint16_t)GenerateCRC_CCITT(&frame[10], len);
        frame[8] = crc & 0xff;
        frame[9] = crc >> 8;
    }
    horizonT20204SentFrames.append(QByteArray((const char *)frame, 10 + len));
    if (horizonT20204SentFrames.size() > 8) {
        horizonT20204SentFrames.removeFirst();
    }
    if (gattCustomService) {
        writeCharacteristic(gattCustomService, gattWriteCharCustomService, frame, 10 + len, info, false, false);
    }
}

void horizontreadmill::horizonT20204Start() {
    const uint8_t payload[] = {0x01};
    horizonT20204SendFrame(0x02, 0x03, payload, sizeof(payload), QStringLiteral("T202-04 start"));
}

void horizontreadmill::horizonT20204Stop(bool pause) {
    QSettings settings;
    Speed = 0;
    if (settings.value(QZSettings::horizon_treadmill_disable_pause, QZSettings::default_horizon_treadmill_disable_pause)
            .toBool()) {
        return;
    }
    if (pause) {
        const uint8_t payload[] = {0x00};
        horizonT20204SendFrame(0x02, 0x03, payload, sizeof(payload), QStringLiteral("T202-04 pause"));
        horizonPaused = true;
    } else {
        horizonT20204SendFrame(0x01, 0x14, nullptr, 0, QStringLiteral("T202-04 stop"));
    }
}

void horizontreadmill::horizonT20204SendPendingAcks() {
    while (!horizonT20204PendingAcks.isEmpty()) {
        const uint16_t ack = horizonT20204PendingAcks.takeFirst();
        const uint8_t payload[] = {(uint8_t)(ack & 0xff), 0x00};
        horizonT20204SendFrame(ack >> 8, 0x00, payload, sizeof(payload), QStringLiteral("T202-04 ack"));
    }
}

// The speed field is always mph * 1000, converted from the 0.1 step speed shown on the console: a multiple of 100
// in mph, almost never one in km/h. The speed command takes the units shown.
void horizontreadmill::horizonT20204LearnUnits(uint16_t rawSpeed) {
    if (horizonT20204Metric != -1 || rawSpeed == 0) {
        return;
    }
    if (rawSpeed % 100 != 0) {
        horizonT20204Metric = 1;
        qDebug() << QStringLiteral("T202-04 console shows km/h");
    } else if (!horizonT20204ImperialSpeeds.contains(rawSpeed)) {
        horizonT20204ImperialSpeeds.append(rawSpeed);
        if (horizonT20204ImperialSpeeds.size() >= 3) {
            horizonT20204Metric = 0;
            qDebug() << QStringLiteral("T202-04 console shows mph");
        }
    }
}

void horizontreadmill::horizonT20204ForceSpeed(double requestSpeed) {
    if (horizonT20204Metric == -1) {
        qDebug() << QStringLiteral("T202-04: console units not known yet, speed not sent");
        return;
    }
    const double speed = horizonT20204Metric == 1 ? requestSpeed : requestSpeed / 1.609344;
    const uint16_t s = (uint16_t)qRound(speed * 10.0);
    const uint8_t payload[] = {(uint8_t)(s & 0xff), (uint8_t)(s >> 8), 0x00, 0x00};
    horizonT20204SendFrame(0x02, 0x05, payload, sizeof(payload), QStringLiteral("T202-04 forceSpeed"));
}

void horizontreadmill::horizonT20204ForceIncline(double requestIncline) {
    const uint16_t i = (uint16_t)qRound(qMax(requestIncline, 0.0) * 10.0);
    const uint8_t payload[] = {(uint8_t)(i & 0xff), (uint8_t)(i >> 8), 0x00};
    horizonT20204SendFrame(0x02, 0x06, payload, sizeof(payload), QStringLiteral("T202-04 forceIncline"));
}

// https://crccalc.com/
int horizontreadmill::GenerateCRC_CCITT(uint8_t *PUPtr8, int PU16_Count, int crcStart) {
    if (PU16_Count == 0) {
        return 0;
    }
    int crc = crcStart;
    for (int i = 0; i < PU16_Count; i++) {
        int c = CRC_TABLE[((crc & 65280) >> 8) ^ ((PUPtr8[i] & 255) & 255)];
        crc = ((crc << 8) & 65280) ^ c;
    }
    return crc;
}

bool horizontreadmill::autoPauseWhenSpeedIsZero() {
    // RUN BT- uses explicit FTMS console events instead of zero-speed heuristics.
    if (run_bt_treadmill)
        return false;
    if(disableAutoPause == true)
        return false;

    if (homeform::singleton() && homeform::singleton()->getPelotonHandler() &&
        homeform::singleton()->getPelotonHandler()->isBootcampWorkout()) {
        qDebug() << "autoPauseWhenSpeedIsZero disabled for active Peloton Bootcamp";
        return false;
    }

    // Merach sometimes emits a single transient FTMS speed=0 frame while the treadmill is still running.
    // Without a small debounce QZ treats that glitch as a real pause and starts blinking the start button.
    if (MERACH_TREADMILL && lastNonZeroSpeedTimestamp != 0 &&
        QDateTime::currentMSecsSinceEpoch() <= (lastNonZeroSpeedTimestamp + 3000))
        return false;

    if (lastStart == 0 || QDateTime::currentMSecsSinceEpoch() > (lastStart + 10000))
        return true;
    else
        return false;
}

bool horizontreadmill::autoStartWhenSpeedIsGreaterThenZero() {
    if (run_bt_treadmill) {
        // RUN BT- does not send FTMS 0x04 for the first physical Start.
        // HomeForm polls this method even at zero speed, so require an observed
        // zero -> positive transition and consume it just once per connection.
        // Do not use speed for later Pause/Resume cycles or after Stop.
        if (!runBtInitialStartPending)
            return false;
        if (currentSpeed().value() <= 0.0) {
            runBtSeenZeroSpeed = true;
            return false;
        }
        if (!runBtSeenZeroSpeed)
            return false;
        runBtInitialStartPending = false;
        emit debug(QStringLiteral("RUN BT- initial belt motion: starting QZ workout"));
        return true;
    }
    QSettings settings;
    bool horizon_treadmill_omega_z =
        settings.value(QZSettings::horizon_treadmill_omega_z, QZSettings::default_horizon_treadmill_omega_z).toBool();
    bool horizon_treadmill_7_8 =
        settings.value(QZSettings::horizon_treadmill_7_8, QZSettings::default_horizon_treadmill_7_8).toBool() || horizon_treadmill_omega_z;
    bool horizon_paragon_x =
        settings.value(QZSettings::horizon_paragon_x, QZSettings::default_horizon_paragon_x).toBool() || horizon_treadmill_omega_z;

    // the horizon starts with a strange speed, since that i can auto start (maybe the best way to solve this
    // is to understand why it's starting with this strange speed)
    if (!horizon_paragon_x && !horizon_treadmill_7_8 && !mobvoi_tmp_treadmill && !vision_treadmill)
        return false;

    if ((lastStop == 0 || QDateTime::currentMSecsSinceEpoch() > (lastStop + 25000)) && requestStop == -1)
        return true;
    else
        return false;
}

void horizontreadmill::updateProfileCRC() {
    int confirm = GenerateCRC_CCITT(&initData7[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9, sizeof(initData9), confirm);
    confirm = GenerateCRC_CCITT(initData10, sizeof(initData10), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7[8] = (confirm & 0xff);
    initData7[9] = (confirm >> 8);

    confirm = GenerateCRC_CCITT(&initData7_1[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_1, sizeof(initData9_1), confirm);
    confirm = GenerateCRC_CCITT(initData10_1, sizeof(initData10_1), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7_1[8] = (confirm & 0xff);
    initData7_1[9] = (confirm >> 8);

    confirm = GenerateCRC_CCITT(&initData7_2[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_2, sizeof(initData9_2), confirm);
    confirm = GenerateCRC_CCITT(initData10_2, sizeof(initData10_2), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7_2[8] = (confirm & 0xff);
    initData7_2[9] = (confirm >> 8);

    confirm = GenerateCRC_CCITT(&initData7_3[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_3, sizeof(initData9_3), confirm);
    confirm = GenerateCRC_CCITT(initData10_3, sizeof(initData10_3), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7_3[8] = (confirm & 0xff);
    initData7_3[9] = (confirm >> 8);

    confirm = GenerateCRC_CCITT(&initData7_4[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_4, sizeof(initData9_4), confirm);
    confirm = GenerateCRC_CCITT(initData10_4, sizeof(initData10_4), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7_4[8] = (confirm & 0xff);
    initData7_4[9] = (confirm >> 8);

    confirm = GenerateCRC_CCITT(&initData7_5[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_5, sizeof(initData9_5), confirm);
    confirm = GenerateCRC_CCITT(initData10_5, sizeof(initData10_5), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7_5[8] = (confirm & 0xff);
    initData7_5[9] = (confirm >> 8);

    confirm = GenerateCRC_CCITT(&initData7_6[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_6, sizeof(initData9_6), confirm);
    confirm = GenerateCRC_CCITT(initData10_6, sizeof(initData10_6), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    initData7_6[8] = (confirm & 0xff);
    initData7_6[9] = (confirm >> 8);
}

void horizontreadmill::testProfileCRC() {
    int confirm = GenerateCRC_CCITT(&initData7[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9, sizeof(initData9), confirm);
    confirm = GenerateCRC_CCITT(initData10, sizeof(initData10), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7[8] == (confirm & 0xff));
    assert(initData7[9] == (confirm >> 8));

    confirm = GenerateCRC_CCITT(&initData7_1[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_1, sizeof(initData9_1), confirm);
    confirm = GenerateCRC_CCITT(initData10_1, sizeof(initData10_1), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7_1[8] == (confirm & 0xff));
    assert(initData7_1[9] == (confirm >> 8));

    confirm = GenerateCRC_CCITT(&initData7_2[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_2, sizeof(initData9_2), confirm);
    confirm = GenerateCRC_CCITT(initData10_2, sizeof(initData10_2), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7_2[8] == (confirm & 0xff));
    assert(initData7_2[9] == (confirm >> 8));

    confirm = GenerateCRC_CCITT(&initData7_3[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_3, sizeof(initData9_3), confirm);
    confirm = GenerateCRC_CCITT(initData10_3, sizeof(initData10_3), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7_3[8] == (confirm & 0xff));
    assert(initData7_3[9] == (confirm >> 8));

    confirm = GenerateCRC_CCITT(&initData7_4[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_4, sizeof(initData9_4), confirm);
    confirm = GenerateCRC_CCITT(initData10_4, sizeof(initData10_4), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7_4[8] == (confirm & 0xff));
    assert(initData7_4[9] == (confirm >> 8));

    confirm = GenerateCRC_CCITT(&initData7_5[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_5, sizeof(initData9_5), confirm);
    confirm = GenerateCRC_CCITT(initData10_5, sizeof(initData10_5), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7_5[8] == (confirm & 0xff));
    assert(initData7_5[9] == (confirm >> 8));

    confirm = GenerateCRC_CCITT(&initData7_6[10], 10);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData9_6, sizeof(initData9_6), confirm);
    confirm = GenerateCRC_CCITT(initData10_6, sizeof(initData10_6), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData11, sizeof(initData11), confirm);
    confirm = GenerateCRC_CCITT(initData12, sizeof(initData12), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData8, sizeof(initData8), confirm);
    confirm = GenerateCRC_CCITT(initData13, sizeof(initData13), confirm);
    confirm = GenerateCRC_CCITT(initData14, sizeof(initData14), confirm);

    assert(initData7_6[8] == (confirm & 0xff));
    assert(initData7_6[9] == (confirm >> 8));
}

double horizontreadmill::minStepInclination() {
    if (bluetoothDevice.name().compare(QStringLiteral("FIT3000"), Qt::CaseInsensitive) == 0)
        return 1.0;
    QSettings settings;
    bool toorx_ftms_treadmill = settings.value(QZSettings::toorx_ftms_treadmill, QZSettings::default_toorx_ftms_treadmill).toBool();
    if (kettler_treadmill || T01 || trx3500_treadmill || toorx_ftms_treadmill || sole_tt8_treadmill || ICONCEPT_FTMS_treadmill || SW_TREADMILL || sole_s77_treadmill || FIT || T3G_PRO || T3G_ELITE || run_bt_treadmill)
        return 1.0;
    else
        return 0.5;
}

double horizontreadmill::minStepSpeed() { return 0.1; }

