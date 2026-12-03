#include "trxappgateusbtreadmill.h"
#include "trainprogram.h"
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif
#include "virtualdevices/virtualtreadmill.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QEventLoop>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <cmath>
#include <chrono>

using namespace std::chrono_literals;

trxappgateusbtreadmill::trxappgateusbtreadmill() {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    initDone = false;
    connect(refresh, &QTimer::timeout, this, &trxappgateusbtreadmill::update);
    refresh->start(200ms);
}

QByteArray trxappgateusbtreadmill::flowFitnessStartPacket() {
    return QByteArray::fromHex("f0a52ed30298");
}

QByteArray trxappgateusbtreadmill::flowFitnessStopPacket() {
    return QByteArray::fromHex("f0a52ed3049a");
}

bool trxappgateusbtreadmill::isFlowFitnessDeviceName(const QString &deviceName) {
    const QString prefix = QStringLiteral("TREADMILL");
    const QString upperName = deviceName.toUpper();
    if (!upperName.startsWith(prefix)) {
        return false;
    }

    const QString suffix = upperName.mid(prefix.length());
    if (suffix.isEmpty()) {
        return false;
    }

    for (const QChar c : suffix) {
        if (!c.isDigit()) {
            return false;
        }
    }
    return true;
}

bool trxappgateusbtreadmill::isIconsoleTx90DeviceName(const QString &deviceName) {
    const QString name = deviceName.toUpper();
    return name == QStringLiteral("ICONSOLE+0014") || name == QStringLiteral("I-CONSOLE+0014");
}

QByteArray trxappgateusbtreadmill::iconsoleSpeedProgramFrame(quint8 command, const QList<double> &speeds) {
    if (speeds.size() != 10 || (command != 0xa6 && command != 0xa7)) {
        return QByteArray();
    }

    QByteArray frame;
    frame.append(static_cast<char>(0xf0));
    frame.append(static_cast<char>(command));
    frame.append(static_cast<char>(0x01));
    frame.append(static_cast<char>(0xd3));
    for (const double speed : speeds) {
        if (!std::isfinite(speed) || speed < 0.0 || speed > 254.9) {
            return QByteArray();
        }
        const int deciKmh = qRound(speed * 10.0);
        frame.append(static_cast<char>((deciKmh / 100) + 1));
        frame.append(static_cast<char>((deciKmh % 100) + 1));
    }

    quint8 checksum = 0;
    for (const char byte : frame) {
        checksum = static_cast<quint8>(checksum + static_cast<quint8>(byte));
    }
    frame.append(static_cast<char>(checksum));
    return frame;
}

QByteArray trxappgateusbtreadmill::iconsoleKeepAliveFrame() {
    return QByteArray::fromHex("f0a201d366");
}

bool trxappgateusbtreadmill::shouldAutoStartFromTelemetry(bool isIconsoleTreadmill, bool readyStatusPattern,
                                                           bool alreadyReady) {
    return !isIconsoleTreadmill && readyStatusPattern && !alreadyReady;
}

bool trxappgateusbtreadmill::shouldRetryIconsoleInitialization(int completedAttempts) {
    return completedAttempts >= 0 && completedAttempts < 3;
}

bool trxappgateusbtreadmill::shouldAcceptIconsoleUploadCompletion(bool uploadSucceeded,
                                                                  bool latestRequestInvalidated) {
    return uploadSucceeded && !latestRequestInvalidated;
}

bool trxappgateusbtreadmill::shouldBlockIconsoleStart(bool uploadRequired, bool uploadPending, bool uploadSucceeded,
                                                       bool latestRequestInvalidated) {
    return uploadRequired && (uploadPending || !uploadSucceeded || latestRequestInvalidated);
}

bool trxappgateusbtreadmill::shouldContinueIconsoleUpload(bool frameWriteSucceeded, quint64 activeGeneration,
                                                          quint64 currentGeneration) {
    return frameWriteSucceeded && activeGeneration == currentGeneration;
}

bool trxappgateusbtreadmill::hasNewerPendingIconsoleWorkout(bool hasPendingFrames, quint64 activeGeneration,
                                                            quint64 pendingGeneration) {
    return hasPendingFrames && activeGeneration != pendingGeneration;
}

QList<QByteArray> trxappgateusbtreadmill::iconsoleInitializationFrames() {
    return {QByteArray::fromHex("f0a0000090"), QByteArray::fromHex("f0a001d364"),
            QByteArray::fromHex("f0a101d365")};
}

int trxappgateusbtreadmill::iconsoleExpectedResponseSize(quint8 requestCommand) {
    switch (requestCommand) {
    case 0xa0:
        return 5;
    case 0xa1:
        return 10;
    case 0xa2:
        return 19;
    case 0xa3:
        return 12;
    case 0xa4:
        return 16;
    case 0xa5:
    case 0xaf:
        return 6;
    case 0xac:
        return 8;
    case 0xa6:
    case 0xa7:
    case 0xa8:
    case 0xa9:
    case 0xaa:
        return 25;
    default:
        return 0;
    }
}

bool trxappgateusbtreadmill::iconsoleResponseMatches(quint8 requestCommand, const QByteArray &response) {
    const int expectedSize = iconsoleExpectedResponseSize(requestCommand);
    if (expectedSize == 0 || response.size() != expectedSize ||
        static_cast<quint8>(response.at(0)) != 0xf0 ||
        static_cast<quint8>(response.at(1)) != static_cast<quint8>(requestCommand + 0x10) ||
        static_cast<quint8>(response.at(2)) != 0x01 || static_cast<quint8>(response.at(3)) != 0xd3) {
        return false;
    }

    quint8 checksum = 0;
    for (int i = 0; i < response.size() - 1; ++i) {
        checksum = static_cast<quint8>(checksum + static_cast<quint8>(response.at(i)));
    }
    return checksum == static_cast<quint8>(response.back());
}

bool trxappgateusbtreadmill::takeIconsoleResponse(QByteArray &buffer, QByteArray &frame) {
    frame.clear();
    while (!buffer.isEmpty()) {
        const int start = buffer.indexOf(static_cast<char>(0xf0));
        if (start < 0) {
            buffer.clear();
            return false;
        }
        buffer.remove(0, start);
        if (buffer.size() < 2) {
            return false;
        }
        const quint8 command = static_cast<quint8>(buffer.at(1)) - 0x10;
        const int size = iconsoleExpectedResponseSize(command);
        if (size == 0) {
            buffer.remove(0, 1);
            continue;
        }
        if (buffer.size() < size) {
            return false;
        }
        if (!iconsoleResponseMatches(command, buffer.left(size))) {
            buffer.remove(0, 1);
            continue;
        }
        frame = buffer.left(size);
        buffer.remove(0, size);
        return true;
    }
    return false;
}

trxappgateusbtreadmill::IconsoleRunState
trxappgateusbtreadmill::iconsoleRunStateFromPacket(const QByteArray &packet) {
    if (!iconsoleResponseMatches(0xa2, packet)) {
        return IconsoleRunState::Unknown;
    }
    const quint8 key = static_cast<quint8>(packet.at(15));
    const quint8 console = static_cast<quint8>(packet.at(16));
    const quint8 workout = static_cast<quint8>(packet.at(17));
    if (key == 0x03 && console == 0x02 && workout == 0x02) {
        return IconsoleRunState::Ready;
    }
    if (key == 0x03 && console == 0x04 && workout == 0x03 && GetSpeedFromPacket(packet) > 0.0) {
        return IconsoleRunState::Running;
    }
    if (key == 0x04 && console == 0x04 && workout == 0x03) {
        return IconsoleRunState::Paused;
    }
    return IconsoleRunState::Unknown;
}

bool trxappgateusbtreadmill::buildIconsoleWorkoutFrames(const QList<trainrow> &rows, QList<QByteArray> *frames,
                                                        QString *error) {
    if (!frames) {
        return false;
    }
    frames->clear();
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (rows.isEmpty()) {
        return fail(QStringLiteral("iConsole programs require at least one row"));
    }

    struct WorkoutStage {
        double speed;
        double incline;
        int durationSeconds;
    };
    QList<WorkoutStage> stages;
    qint64 totalDurationSeconds = 0;
    for (const trainrow &row : rows) {
        const int durationSeconds = QTime(0, 0, 0).secsTo(row.duration);
        if (!row.duration.isValid() || row.duration.msec() != 0 || durationSeconds <= 0 || row.waitForLap ||
            row.distance > 0.0 || row.rampDuration != QTime(0, 0, 0) || row.rampElapsed != QTime(0, 0, 0) ||
            !std::isfinite(row.speed)) {
            return fail(QStringLiteral("iConsole programs require positive-duration whole-second timed rows without distance, Lap or ramps and with finite speeds"));
        }

        if (row.speed < 0.0 || row.speed > 254.9) {
            return fail(QStringLiteral("iConsole program speed is outside the encodable range"));
        }
        const double speed = row.speed;
        const double incline = !std::isfinite(row.inclination) || row.inclination == -200.0
                                   ? 0.0
                                   : qBound(0.0, row.inclination, 254.0);
        stages.append({speed, incline, durationSeconds});
        totalDurationSeconds += durationSeconds;
    }

    // A4 encodes total minutes + 1; only 10/20 minutes are hardware-verified.
    // Do not round a fractional total or overflow the one-byte field.
    if (totalDurationSeconds % 60 != 0 || totalDurationSeconds < 60 || totalDurationSeconds > 254 * 60) {
        return fail(QStringLiteral("iConsole total duration must be 1 to 254 whole minutes; duration is not rescaled"));
    }
    if (stages.size() > 20) {
        return fail(QStringLiteral("iConsole programs support at most twenty timed rows"));
    }

    // Preserve the verified equal-slot uploads whenever all row boundaries fit.
    const int equalSlotSeconds = totalDurationSeconds % 20 == 0 ? totalDurationSeconds / 20 : 0;
    bool useEqualSlots = equalSlotSeconds > 0;
    for (const WorkoutStage &stage : stages) {
        if (equalSlotSeconds == 0 || stage.durationSeconds % equalSlotSeconds != 0) {
            useEqualSlots = false;
        }
    }
    QList<WorkoutStage> workoutSlots;
    for (const WorkoutStage &stage : stages) {
        if (useEqualSlots) {
            for (int slot = 0; slot < stage.durationSeconds / equalSlotSeconds; ++slot) {
                workoutSlots.append({stage.speed, stage.incline, equalSlotSeconds});
            }
        } else {
            workoutSlots.append(stage);
        }
    }
    // Fill the fixed twenty slots by splitting intervals at unchanged targets.
    // Each original boundary and every second remain intact; no padding/truncation.
    while (workoutSlots.size() < 20) {
        int longest = 0;
        for (int slot = 1; slot < workoutSlots.size(); ++slot) {
            if (workoutSlots.at(slot).durationSeconds > workoutSlots.at(longest).durationSeconds) {
                longest = slot;
            }
        }
        WorkoutStage second = workoutSlots.at(longest);
        workoutSlots[longest].durationSeconds /= 2;
        second.durationSeconds -= workoutSlots.at(longest).durationSeconds;
        workoutSlots.insert(longest + 1, second);
    }

    QList<double> speedSlots;
    QByteArray inclinePayload;
    QList<int> slotDurations;
    for (const WorkoutStage &slot : workoutSlots) {
        speedSlots.append(slot.speed);
        inclinePayload.append(static_cast<char>(qRound(slot.incline) + 1));
        slotDurations.append(slot.durationSeconds);
    }

    auto frameWithPayload = [](quint8 command, const QByteArray &payload) {
        QByteArray frame;
        frame.append(static_cast<char>(0xf0));
        frame.append(static_cast<char>(command));
        frame.append(static_cast<char>(0x01));
        frame.append(static_cast<char>(0xd3));
        frame.append(payload);
        quint8 checksum = 0;
        for (const char byte : frame) {
            checksum = static_cast<quint8>(checksum + static_cast<quint8>(byte));
        }
        frame.append(static_cast<char>(checksum));
        return frame;
    };

    QByteArray modePayload;
    modePayload.append(static_cast<char>(0x02));
    modePayload.append(QByteArray(6, static_cast<char>(0x01)));

    QByteArray parameterPayload;
    const quint8 totalMinutesParameter = static_cast<quint8>(totalDurationSeconds / 60 + 1);
    parameterPayload.append(static_cast<char>(totalMinutesParameter));
    parameterPayload.append(QByteArray(10, static_cast<char>(0x01)));

    const QList<double> speedFirst = speedSlots.mid(0, 10);
    const QList<double> speedSecond = speedSlots.mid(10, 10);
    const QByteArray speedA6 = iconsoleSpeedProgramFrame(0xa6, speedFirst);
    const QByteArray speedA7 = iconsoleSpeedProgramFrame(0xa7, speedSecond);
    if (speedA6.isEmpty() || speedA7.isEmpty()) {
        return fail(QStringLiteral("iConsole program contains an unsupported speed"));
    }

    auto durationFrame = [&frameWithPayload, &slotDurations](quint8 command, int firstSlot) {
        QByteArray payload;
        for (int slot = firstSlot; slot < firstSlot + 10; ++slot) {
            const int duration = slotDurations.at(slot);
            payload.append(static_cast<char>((duration / 60) + 1));
            payload.append(static_cast<char>((duration % 60) + 1));
        }
        return frameWithPayload(command, payload);
    };

    frames->append(frameWithPayload(0xa3, modePayload));
    frames->append(frameWithPayload(0xa4, parameterPayload));
    frames->append(speedA6);
    frames->append(speedA7);
    frames->append(frameWithPayload(0xa8, inclinePayload));
    frames->append(durationFrame(0xa9, 0));
    frames->append(durationFrame(0xaa, 10));
    frames->append(frameWithPayload(0xaf, QByteArray(1, static_cast<char>(0x02))));
    return true;
}

void trxappgateusbtreadmill::setTrainingProgram(const QList<trainrow> &rows) {
    if (!iconsoleTreadmill) {
        return;
    }
    const quint64 requestGeneration = ++iconsoleWorkoutRequestGeneration;
    readyToStart = false;
    iconsoleAwaitingBeltStart = false;
    iconsoleStartWaitLogged = false;

    QList<QByteArray> frames;
    QString error;
    if (!buildIconsoleWorkoutFrames(rows, &frames, &error)) {
        iconsoleWorkoutUploadRequired = true;
        iconsoleWorkoutUploadPending = false;
        iconsoleWorkoutUploadSucceeded = false;
        iconsoleWorkoutRequestInvalidated = true;
        pendingIconsoleWorkoutFrames.clear();
        emit debug(QStringLiteral("iConsole workout not uploaded; Start is blocked: ") + error);
        return;
    }

    pendingIconsoleWorkoutFrames = frames;
    pendingIconsoleWorkoutGeneration = requestGeneration;
    iconsoleWorkoutUploadRequired = true;
    iconsoleWorkoutUploadPending = true;
    iconsoleWorkoutUploadSucceeded = false;
    iconsoleWorkoutRequestInvalidated = false;
    if (shouldSkipIconsoleTransaction(iconsoleTreadmill, iconsoleTransactionInProgress)) {
        emit debug(QStringLiteral("iConsole workout upload deferred until the active transaction completes"));
        return;
    }

    emit debug(QStringLiteral("iConsole workout queued with %1 frames").arg(pendingIconsoleWorkoutFrames.size()));
    // Run from update(), after the caller has finished queuing its Start action.
}

void trxappgateusbtreadmill::uploadPendingIconsoleWorkout() {
    if (shouldSkipIconsoleTransaction(iconsoleTreadmill, iconsoleTransactionInProgress) || !iconsoleTreadmill ||
        !initDone || !gattCommunicationChannelService || pendingIconsoleWorkoutFrames.isEmpty()) {
        return;
    }

    IconsoleTransactionScope transactionScope(iconsoleTransactionInProgress, true);
    bool uploadSucceeded = true;
    while (!pendingIconsoleWorkoutFrames.isEmpty()) {
        const QList<QByteArray> frames = pendingIconsoleWorkoutFrames;
        const quint64 activeGeneration = pendingIconsoleWorkoutGeneration;
        pendingIconsoleWorkoutFrames.clear();
        iconsoleWorkoutUploadPending = false;
        bool activeRequestSuperseded = false;

        for (const QByteArray &frame : frames) {
            if (requestStop != -1) {
                // Finish the configuration through AF, but never send Start.
                // A partially selected program was left behind in the user's
                // blocked-console session; no abort command is captured.
                requestStart = -1;
            }
            if (frame.size() < 6) {
                emit debug(QStringLiteral("iConsole workout frame has invalid size"));
                uploadSucceeded = false;
                break;
            }
            for (int offset = 0; offset < frame.size(); offset += 20) {
                if (activeGeneration != iconsoleWorkoutRequestGeneration) {
                    activeRequestSuperseded = true;
                    break;
                }
                const QByteArray part = frame.mid(offset, 20);
                const bool isLastPart = offset + part.size() == frame.size();
                const bool frameWriteSucceeded =
                    writeCharacteristic(reinterpret_cast<uint8_t *>(const_cast<char *>(part.constData())),
                                        static_cast<uint8_t>(part.size()), QStringLiteral("iConsole workout frame"),
                                        false, isLastPart, isLastPart ? static_cast<quint8>(frame.at(1)) : 0);
                if (!shouldContinueIconsoleUpload(frameWriteSucceeded, activeGeneration,
                                                  iconsoleWorkoutRequestGeneration)) {
                    if (frameWriteSucceeded) {
                        activeRequestSuperseded = true;
                        emit debug(QStringLiteral("iConsole workout upload canceled because a newer request arrived"));
                    } else {
                        uploadSucceeded = false;
                        emit debug(QStringLiteral("iConsole workout upload stopped: missing or invalid response for %1")
                                       .arg(QString::number(static_cast<quint8>(frame.at(1)), 16)));
                    }
                    break;
                }
            }
            if (!uploadSucceeded || activeRequestSuperseded) {
                break;
            }
            QThread::msleep(100);
        }

        if (!uploadSucceeded) {
            if (hasNewerPendingIconsoleWorkout(!pendingIconsoleWorkoutFrames.isEmpty(), activeGeneration,
                                               pendingIconsoleWorkoutGeneration)) {
                iconsoleWorkoutUploadPending = true;
                iconsoleWorkoutUploadSucceeded = false;
                initDone = false;
                initRequest = true;
                emit debug(QStringLiteral("iConsole upload failed after a newer request arrived; "
                                           "reinitializing before retry"));
            } else {
                if (!pendingIconsoleWorkoutFrames.isEmpty()) {
                    emit debug(QStringLiteral("iConsole deferred workout discarded after upload failure"));
                    pendingIconsoleWorkoutFrames.clear();
                }
                iconsoleWorkoutUploadPending = false;
            }
            break;
        }

        if (activeRequestSuperseded) {
            if (pendingIconsoleWorkoutFrames.isEmpty()) {
                break;
            }
            emit debug(QStringLiteral("iConsole upload superseded; sending the latest workout request"));
            continue;
        }
        if (pendingIconsoleWorkoutFrames.isEmpty()) {
            break;
        }
        emit debug(QStringLiteral("iConsole upload complete; sending the deferred workout"));
    }

    iconsoleWorkoutUploadSucceeded =
        shouldAcceptIconsoleUploadCompletion(uploadSucceeded, iconsoleWorkoutRequestInvalidated);
    if (iconsoleWorkoutUploadSucceeded) {
        emit debug(QStringLiteral("iConsole workout acknowledged by treadmill"));
    } else if (iconsoleWorkoutRequestInvalidated) {
        emit debug(QStringLiteral("iConsole workout request rejected; Start remains blocked"));
    }
}

bool trxappgateusbtreadmill::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info,
                                                 bool disable_log, bool wait_for_response,
                                                 quint8 expectedIconsoleResponse) {
    // The nested response wait processes timer events; suppress reentrant iConsole polling and uploads.
    IconsoleTransactionScope transactionScope(iconsoleTransactionInProgress,
                                              iconsoleTreadmill && wait_for_response);
    QEventLoop loop;
    bool receivedResponse = false;
    bool writeCompleted = false;
    QByteArray responseBuffer;

    if (expectedIconsoleResponse != 0) {
        // BC echoes the three AC payload bytes; ignore a stale ACK for another target.
        const QByteArray expectedInclinePayload = expectedIconsoleResponse == 0xac && data_len == 8
            ? QByteArray(reinterpret_cast<const char *>(data + 4), 3) : QByteArray();
        connect(this, &trxappgateusbtreadmill::packetReceived, &loop,
                [this, &loop, &responseBuffer, &receivedResponse, expectedIconsoleResponse,
                 expectedInclinePayload](const QByteArray &packet) {
                    responseBuffer.append(packet);
                    const int expectedSize = iconsoleExpectedResponseSize(expectedIconsoleResponse);
                    while (expectedSize > 0 && !responseBuffer.isEmpty()) {
                        const int start = responseBuffer.indexOf(static_cast<char>(0xf0));
                        if (start < 0) {
                            responseBuffer.clear();
                            return;
                        }
                        if (start > 0) {
                            responseBuffer.remove(0, start);
                        }
                        if (responseBuffer.size() < 2) {
                            return;
                        }
                        if (static_cast<quint8>(responseBuffer.at(1)) !=
                            static_cast<quint8>(expectedIconsoleResponse + 0x10)) {
                            responseBuffer.remove(0, 1);
                            continue;
                        }
                        if (responseBuffer.size() < expectedSize) {
                            return;
                        }
                        if (iconsoleResponseMatches(expectedIconsoleResponse, responseBuffer.left(expectedSize))) {
                            if (expectedIconsoleResponse == 0xac && responseBuffer.mid(4, 3) != expectedInclinePayload) {
                                responseBuffer.remove(0, expectedSize);
                                continue;
                            }
                            receivedResponse = true;
                            loop.quit();
                            return;
                        }
                        responseBuffer.remove(0, 1);
                    }
                });
    } else {
        if (wait_for_response) {
            connect(this, &trxappgateusbtreadmill::packetReceived, &loop,
                    [&loop, &receivedResponse](const QByteArray &) {
                        receivedResponse = true;
                        loop.quit();
                    });
        } else {
            connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, &loop,
                    [&loop, &writeCompleted](const QLowEnergyCharacteristic &, const QByteArray &) {
                        writeCompleted = true;
                        loop.quit();
                    });
        }
    }

    QTimer::singleShot(expectedIconsoleResponse != 0 ? 1500 : 300, &loop, &QEventLoop::quit);

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    if ((gattWriteCharacteristic.properties() & QLowEnergyCharacteristic::WriteNoResponse) && !iconsoleTreadmill &&
        (treadmill_type != TYPE::ADIDAS && treadmill_type != TYPE::DKN && treadmill_type != TYPE::DKN_2 &&
         treadmill_type != TYPE::DKN_3)) {
        gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer,
                                                             QLowEnergyService::WriteWithoutResponse);
    } else {
        gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer);
    }

    if (!disable_log) {
        emit debug(QStringLiteral(" >> ") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + info);
    }

    loop.exec();

    if (!receivedResponse && !writeCompleted) {
        emit debug(QStringLiteral(" exit for timeout"));
    }
    return expectedIconsoleResponse != 0 ? receivedResponse : (wait_for_response ? receivedResponse : writeCompleted);
}

void trxappgateusbtreadmill::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0)
        percentage = 0;
    changeInclination(grade, percentage);
}

void trxappgateusbtreadmill::forceIncline(double requestIncline) {
    if (iconsoleTreadmill) {
        // Kinomap HCI: AC payload is incline + 1, 0x64, 0x64; BC echoes it.
        if (!std::isfinite(requestIncline)) {
            return;
        }
        // Conservative experimental cap: 12% has previously been demonstrated
        // on this hardware in native programs; live testing starts at 0–3%.
        const int target = qRound(qBound(0.0, requestIncline, 12.0));
        if (target == currentInclination().value()) {
            return;
        }
        uint8_t write[] = {0xf0, 0xac, 0x01, 0xd3, 0x01, 0x64, 0x64, 0x39};
        write[4] = static_cast<uint8_t>(target + 1);
        write[7] = static_cast<uint8_t>(write[4] + 0x38);
        if (!writeCharacteristic(write, sizeof(write), QStringLiteral("iConsole live incline"), false, true, 0xac)) {
            emit debug(QStringLiteral("iConsole live incline not acknowledged; waiting for a new request"));
        }
        return;
    }
    QSettings settings;
    bool reebok_fr30_treadmill =
        settings.value(QZSettings::reebok_fr30_treadmill, QZSettings::default_reebok_fr30_treadmill).toBool();

    if (requestIncline < 0)
        requestIncline = 0;
    if (treadmill_type == TYPE::ADIDAS) {
        uint8_t write[] = {0xf0, 0xac, 0x5b, 0xd3, 0x08, 0x64, 0x64, 0x9a};
        write[4] = (requestIncline + 1);
        write[7] = write[4] + 0x92;

        writeCharacteristic(write, sizeof(write), QStringLiteral("forceIncline"), false, true);
    } else if (treadmill_type == TYPE::FLOW_FITNESS) {
        uint8_t write[] = {0xf0, 0xac, 0x2e, 0xd3, 0x01, 0x64, 0x64, 0x66};
        write[4] = (requestIncline + 1);
        write[7] = write[4] + 0x65;

        writeCharacteristic(write, sizeof(write), QStringLiteral("forceIncline"), false, true);
    } else if (!reebok_fr30_treadmill) {
        uint8_t write[] = {0xf0, 0xac, 0x01, 0xd3, 0x03, 0x64, 0x64, 0x3b};
        write[4] = (requestIncline + 1);
        write[7] = write[4] + 0x38;

        writeCharacteristic(write, sizeof(write), QStringLiteral("forceIncline"), false, true);
    } else {
        uint8_t write[] = {0xf0, 0xac, 0x32, 0xd3, 0x01, 0x64, 0x64, 0x6a};
        write[4] = (requestIncline + 1);
        write[7] = write[4] + 0x69;

        writeCharacteristic(write, sizeof(write), QStringLiteral("forceIncline"), false, true);
    }
}

void trxappgateusbtreadmill::forceSpeed(double requestSpeed) {}

void trxappgateusbtreadmill::update() {
    QSettings settings;
    bool jtx_fitness_sprint_treadmill =
        settings.value(QZSettings::jtx_fitness_sprint_treadmill, QZSettings::default_jtx_fitness_sprint_treadmill)
            .toBool();
    // qDebug() << treadmill.isValid() << m_control->state() << gattCommunicationChannelService <<
    // gattWriteCharacteristic.isValid() << gattNotifyCharacteristic.isValid() << initDone;

    if (!m_control) {
        return;
    }

    if (m_control->state() == QLowEnergyController::UnconnectedState) {
        emit disconnected();
        return;
    }

    if (shouldSkipIconsoleTransaction(iconsoleTreadmill, iconsoleTransactionInProgress)) {
        return;
    }

    if (initRequest) {
        initRequest = false;
        btinit(false);
    } else if (bluetoothDevice.isValid() && m_control->state() == QLowEnergyController::DiscoveredState &&
               gattCommunicationChannelService && gattWriteCharacteristic.isValid() &&
               gattNotifyCharacteristic.isValid() && initDone) {
        if (iconsoleTreadmill && iconsoleWorkoutUploadPending) {
            uploadPendingIconsoleWorkout();
            return;
        }

        QSettings settings;
        update_metrics(true, watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()));

        // updating the treadmill console every second
        if (sec1update++ == (1000 / refresh->interval())) {
            sec1update = 0;
            // updateDisplay(elapsed);
        }

        bool toorx30 = settings.value(QZSettings::toorx_3_0, QZSettings::default_toorx_3_0).toBool();
        bool iconsolePollSucceeded = false;
        if (iconsoleTreadmill) {
            QByteArray noOpData = iconsoleKeepAliveFrame();
            iconsolePollSucceeded = writeCharacteristic(reinterpret_cast<uint8_t *>(noOpData.data()),
                                static_cast<uint8_t>(noOpData.size()), QStringLiteral("noOp"), false, true, 0xa2);
        } else if (treadmill_type == TYPE::FLOW_FITNESS) {
            const uint8_t noOpData[] = {0xf0, 0xa2, 0x2e, 0xd3, 0x93};
            writeCharacteristic((uint8_t *)noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
        } else if (treadmill_type == TYPE::REEBOK || treadmill_type == TYPE::REEBOK_2) {
            const uint8_t noOpData[] = {0xf0, 0xa2, 0x32, 0xd3, 0x97};
            writeCharacteristic((uint8_t *)noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
        } else if (treadmill_type == TYPE::DKN_2) {
            const uint8_t noOpData[] = {0xf0, 0xa2, 0x04, 0x01, 0x97};
            writeCharacteristic((uint8_t *)noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
        } else if (treadmill_type == TYPE::ADIDAS) {
            const uint8_t noOpData[] = {0xf0, 0xa2, 0x5b, 0xd3, 0xc0};
            writeCharacteristic((uint8_t *)noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
        } else if (treadmill_type == TYPE::DKN || treadmill_type == TYPE::DKN_2 || treadmill_type == TYPE::DKN_3 || toorx30 == false ||
                   jtx_fitness_sprint_treadmill) {
            const uint8_t noOpData[] = {0xf0, 0xa2, 0x01, 0xd3, 0x66};
            writeCharacteristic((uint8_t *)noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
        } else {
            const uint8_t noOpData[] = {0xf0, 0xa2, 0x23, 0xd3, 0x88};
            writeCharacteristic((uint8_t *)noOpData, sizeof(noOpData), QStringLiteral("noOp"), false, true);
        }

        // Kinomap selects an open-ended manual profile (A3=04, zero time in A4).
        // Prepare it once, only from fresh idle telemetry, never over a native
        // workout or after the physical Start has already been pressed.
        if (iconsoleTreadmill && iconsolePollSucceeded && iconsoleConsoleIdle &&
            !iconsoleManualModeAttempted && !iconsoleWorkoutUploadRequired &&
            requestStart == -1 && requestStop == -1) {
            iconsoleManualModeAttempted = true;
            IconsoleTransactionScope transactionScope(iconsoleTransactionInProgress, true);
            const QList<QByteArray> frames = {
                QByteArray::fromHex("f0a301d30401010101010171"),
                QByteArray::fromHex("f0ac01d301646439"),
                QByteArray::fromHex("f0a401d3010101010101010101010173"),
                QByteArray::fromHex("f0af01d30275")};
            bool prepared = true;
            for (QByteArray frame : frames) {
                if (iconsoleWorkoutUploadRequired || requestStart != -1 || requestStop != -1 ||
                    !m_control || m_control->state() != QLowEnergyController::DiscoveredState ||
                    !gattCommunicationChannelService || !gattWriteCharacteristic.isValid() ||
                    !writeCharacteristic(reinterpret_cast<uint8_t *>(frame.data()),
                                         static_cast<uint8_t>(frame.size()), QStringLiteral("iConsole manual profile"),
                                         false, true, static_cast<quint8>(frame.at(1)))) {
                    prepared = false;
                    break;
                }
            }
            emit debug(prepared ? QStringLiteral("iConsole manual profile acknowledged; use physical Start")
                                : QStringLiteral("iConsole manual profile interrupted or not acknowledged"));
            return;
        }

        if (requestSpeed != -1) {
            if (requestSpeed != currentSpeed().value()) {
                emit debug(QStringLiteral("writing speed ") + QString::number(requestSpeed));
                forceSpeed(requestSpeed);
            }
            requestSpeed = -1;
        }
        if (iconsoleTreadmill && requestInclination != -100) {
            // Leave the native program's inclination timeline to the console.
            // Consume before the nested wait so a newer request is not lost.
            const double target = requestInclination;
            requestInclination = -100;
            if (!iconsoleWorkoutUploadRequired && requestStop == -1 && iconsolePollSucceeded &&
                currentSpeed().value() > 0.0) {
                forceIncline(target);
            }
        } else if (requestInclination != -100) {
            // only 0.5 changes otherwise it beeps forever
            if (jtx_fitness_sprint_treadmill)
                requestInclination = qRound(requestInclination * 2.0) / 2.0;

            if (requestInclination != currentInclination().value()) {
                emit debug(QStringLiteral("writing incline ") + QString::number(requestInclination));
                forceIncline(requestInclination);
            }
            requestInclination = -100;
        }
        // Stop may arrive during a nested upload/poll wait. It cancels a
        // deferred Start, so finishing an upload cannot restart the belt.
        if (iconsoleTreadmill && requestStop != -1) {
            requestStart = -1;
            iconsoleAwaitingBeltStart = false;
            iconsoleStartWaitLogged = false;
        }
        if (requestStart != -1) {
            if (iconsoleTreadmill && iconsoleWorkoutUploadPending) {
                emit debug(QStringLiteral("iConsole Start deferred until the queued workout is acknowledged"));
            } else if (iconsoleTreadmill &&
                shouldBlockIconsoleStart(iconsoleWorkoutUploadRequired, iconsoleWorkoutUploadPending,
                                         iconsoleWorkoutUploadSucceeded, iconsoleWorkoutRequestInvalidated)) {
                emit debug(QStringLiteral("iConsole start skipped because workout upload was not acknowledged"));
                requestStart = -1;
            } else if (iconsoleTreadmill && !readyToStart) {
                if (!iconsoleStartWaitLogged) {
                    emit debug(QStringLiteral("iConsole Start queued; waiting for console-ready B2 status 03 02 02"));
                    iconsoleStartWaitLogged = true;
                }
            } else {
                bool startCommandSucceeded = true;
                if (iconsoleTreadmill) {
                    requestStart = -1;
                    iconsoleTransactionInProgress = true;
                }
                emit debug(QStringLiteral("starting..."));
                // btinit(true);
                if (iconsoleTreadmill) {
                    const uint8_t startTape[] = {0xf0, 0xa5, 0x01, 0xd3, 0x02, 0x6b};
                    startCommandSucceeded = writeCharacteristic((uint8_t *)startTape, sizeof(startTape),
                                                                QStringLiteral("startTape"), false, true, 0xa5);
                    iconsoleTransactionInProgress = false;
                } else if (treadmill_type == TYPE::FLOW_FITNESS) {
                    QByteArray startTape = flowFitnessStartPacket();
                    writeCharacteristic(reinterpret_cast<uint8_t *>(startTape.data()),
                                        static_cast<uint8_t>(startTape.size()), QStringLiteral("startTape"), false, true);
                } else if (treadmill_type == TYPE::REEBOK || treadmill_type == TYPE::REEBOK_2) {
                    const uint8_t startTape[] = {0xf0, 0xa5, 0x32, 0xd3, 0x02, 0x9c};
                    writeCharacteristic((uint8_t *)startTape, sizeof(startTape), QStringLiteral("startTape"), false, true);
                } else if (treadmill_type == TYPE::DKN || treadmill_type == TYPE::DKN_2 || toorx30 == false) {
                    const uint8_t startTape[] = {0xf0, 0xa5, 0x01, 0xd3, 0x02, 0x6b};
                    writeCharacteristic((uint8_t *)startTape, sizeof(startTape), QStringLiteral("startTape"), false, true);
                } else if (treadmill_type == TYPE::ADIDAS) {
                    const uint8_t startTape[] = {0xf0, 0xa5, 0x5b, 0xd3, 0x02, 0xc5};
                    writeCharacteristic((uint8_t *)startTape, sizeof(startTape), QStringLiteral("startTape"), false, true);
                    writeCharacteristic((uint8_t *)startTape, sizeof(startTape), QStringLiteral("startTape"), false, true);
                } else {
                    const uint8_t startTape[] = {0xf0, 0xa5, 0x23, 0xd3, 0x02, 0x8d};
                    writeCharacteristic((uint8_t *)startTape, sizeof(startTape), QStringLiteral("startTape"), false, true);
                }
                if (startCommandSucceeded) {
                    if (iconsoleTreadmill) {
                        iconsoleStartWaitLogged = false;
                        iconsoleAwaitingBeltStart = true;
                        readyToStart = false;
                        emit debug(QStringLiteral("iConsole B5 acknowledged; waiting for running B2 telemetry"));
                    } else {
                        emit tapeStarted();
                    }
                } else {
                    emit debug(QStringLiteral("iConsole start not acknowledged; workout clock not started"));
                }
                requestStart = -1;
            }
        }
        if (requestStop != -1) {
            emit debug(QStringLiteral("stopping..."));
            // writeCharacteristic(initDataF0C800B8, sizeof(initDataF0C800B8), "stop tape");

            if (treadmill_type == TYPE::FLOW_FITNESS) {
                QByteArray stopTape = flowFitnessStopPacket();
                writeCharacteristic(reinterpret_cast<uint8_t *>(stopTape.data()),
                                    static_cast<uint8_t>(stopTape.size()), QStringLiteral("stopTape"), false, true);
            } else if (treadmill_type == TYPE::ADIDAS) {
                const uint8_t stopTape[] = {0xf0, 0xa5, 0x5b, 0xd3, 0x04, 0xc7};
                writeCharacteristic((uint8_t *)stopTape, sizeof(stopTape), QStringLiteral("stopTape"), false, true);
            }

            requestStop = -1;
        }
        if (requestIncreaseFan != -1) {
            emit debug(QStringLiteral("increasing fan speed..."));
            // changeFanSpeed(FanSpeed + 1);
            requestIncreaseFan = -1;
        } else if (requestDecreaseFan != -1) {
            emit debug(QStringLiteral("decreasing fan speed..."));
            // changeFanSpeed(FanSpeed - 1);
            requestDecreaseFan = -1;
        }
    }
}

void trxappgateusbtreadmill::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

void trxappgateusbtreadmill::characteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                                   const QByteArray &newValue) {
    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    Q_UNUSED(characteristic);
    if (iconsoleTreadmill) {
        emit debug(QStringLiteral(" << ") + newValue.toHex(' '));
        iconsoleReceiveBuffer.append(newValue);
        QByteArray frame;
        while (takeIconsoleResponse(iconsoleReceiveBuffer, frame)) {
            // ACKs must never enter the telemetry buffer. Decode B2 only, even
            // when ACKs and telemetry share one notification or are fragmented.
            if (static_cast<quint8>(frame.at(1)) == 0xb2) {
                lastPacket = frame;
                processTelemetryPacket();
            }
            emit packetReceived(frame);
        }
        return;
    }
    emit packetReceived(newValue);

    emit debug(QStringLiteral(" << ") + newValue.toHex(' '));

    lastPacket.append(newValue);

    qDebug() << "actual lastPacket" << lastPacket.toHex(' ');

    const bool isFlowFitness = treadmill_type == TYPE::FLOW_FITNESS;
    const auto isTelemetryFrameType = [isFlowFitness](uint8_t frameType) {
        return frameType == 0xb2 || (isFlowFitness && frameType == 0xb0);
    };

    // Flow Fitness emits this five-byte ACK between commands. Do not keep it in
    // the reassembly buffer or it would be prepended to the next telemetry frame.
    if (isFlowFitness && lastPacket.length() == 5 &&
        static_cast<uint8_t>(lastPacket.at(0)) == 0xf0 &&
        static_cast<uint8_t>(lastPacket.at(1)) == 0xb0 &&
        static_cast<uint8_t>(lastPacket.at(2)) == 0x2e &&
        static_cast<uint8_t>(lastPacket.at(3)) == 0xd3 &&
        static_cast<uint8_t>(lastPacket.at(4)) == 0xa1) {
        lastPacket.clear();
        return;
    }

    // Focus Fitness Senator 54 iplus #1790. Flow Fitness can also send complete
    // telemetry with frame type b0, so allow both b0 and b2 to be reassembled.
    const bool fragmentableTelemetry =
        lastPacket.length() > 1 && static_cast<uint8_t>(lastPacket.at(0)) == 0xf0 &&
        isTelemetryFrameType(static_cast<uint8_t>(lastPacket.at(1)));
    if ((newValue.length() < 18 && lastPacket.length() > 2 && !fragmentableTelemetry) || lastPacket.length() > 19) {
        if (lastPacket.length() == 3 && static_cast<uint8_t>(lastPacket.at(1)) == 0xf0 &&
            isTelemetryFrameType(static_cast<uint8_t>(lastPacket.at(2)))) {
            const char frameType = lastPacket.at(2);
            lastPacket.clear();
            lastPacket.append(static_cast<char>(0xf0));
            lastPacket.append(frameType);
            return;
        }
        lastPacket.clear();
        return;
    }

    if ((lastPacket.length() != 19 && treadmill_type != TYPE::DKN_2) ||
        (lastPacket.length() != 18 && treadmill_type == TYPE::DKN_2)) {
        return;
    }

    processTelemetryPacket();
}

void trxappgateusbtreadmill::processTelemetryPacket() {
    QSettings settings;
    const QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    FlowFitnessMetrics flowFitnessMetrics;
    if (treadmill_type == TYPE::FLOW_FITNESS) {
        flowFitnessMetrics = flowFitnessMetricsFromPacket(lastPacket);
        if (!flowFitnessMetrics.valid) {
            lastPacket.clear();
            return;
        }
    }

    bool beltStartDetected = false;
    if (iconsoleTreadmill) {
        const IconsoleRunState state = iconsoleRunStateFromPacket(lastPacket);
        iconsoleConsoleIdle = lastPacket.mid(15, 3) == QByteArray::fromHex("040402") &&
                              GetSpeedFromPacket(lastPacket) == 0.0;
        const bool wasReady = readyToStart;
        readyToStart = state == IconsoleRunState::Ready;
        // Preserve the legacy console-Start handshake for a manual session.
        // Loading a profile alone must not invent an explicit QZ Start action.
        if (readyToStart && !wasReady && requestStop == -1 && !iconsoleWorkoutUploadRequired) {
            requestStart = 1;
        }
        if (state == IconsoleRunState::Running && iconsoleAwaitingBeltStart && requestStop == -1) {
            iconsoleAwaitingBeltStart = false;
            beltStartDetected = true;
        }
        if (state == IconsoleRunState::Paused) {
            iconsoleAwaitingBeltStart = false;
        }
    }

    if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
        if (shouldAutoStartFromTelemetry(iconsoleTreadmill, lastPacket.at(15) == 0x03 && lastPacket.at(16) == 0x02,
                                         readyToStart)) {
            readyToStart = true;
            requestStart = 1;
        }
    } else if (treadmill_type != TYPE::REEBOK && treadmill_type != TYPE::REEBOK_2 && treadmill_type != TYPE::DKN &&
               treadmill_type != TYPE::DKN_2 && treadmill_type != TYPE::FLOW_FITNESS) {
        if (shouldAutoStartFromTelemetry(iconsoleTreadmill, lastPacket.at(16) == 0x04 && lastPacket.at(17) == 0x03,
                                         readyToStart)) {
            readyToStart = true;
            requestStart = 1;
        }
    }

    double speed = 0.0;
    double incline = 0.0;
    double kcal = 0.0;
    double distance = 0.0;
    if (treadmill_type == TYPE::FLOW_FITNESS) {
        speed = flowFitnessMetrics.speed;
        incline = flowFitnessMetrics.inclination;
        kcal = flowFitnessMetrics.kcal;
        distance = flowFitnessMetrics.distance;
    } else {
        speed = GetSpeedFromPacket(lastPacket);
        incline = GetInclinationFromPacket(lastPacket);
        kcal = GetKcalFromPacket(lastPacket);
        distance = GetDistanceFromPacket(lastPacket);
    }

#ifdef Q_OS_ANDROID
    if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
        Heart = (uint8_t)KeepAwakeHelper::heart();
    else
#endif
    {
        if (heartRateBeltName.startsWith(QStringLiteral("Disabled"))) {
            update_hr_from_external();
        } else if (heartRateBeltName == bluetoothDevice.name()) {
            Heart = treadmill_type == TYPE::FLOW_FITNESS ? flowFitnessMetrics.heart : GetHeartFromPacket(lastPacket);
        }
    }
    FanSpeed = 0;

    QTime now = QTime::currentTime();
    if (!firstCharChanged) {
        Distance += ((speed / 3600.0) / (1000.0 / (lastTimeCharChanged.msecsTo(now))));
        if (watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()))
            KCal += ((((0.048 * ((double)watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) + 1.19) *
                       settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                      200.0) /
                     (60000.0 / ((double)lastTimeCharChanged.msecsTo(
                                     now)))); //(( (0.048* Output in watts +1.19) * body
                                                 // weight in kg * 3.5) / 200 ) / 60
        kcal = KCal.value();
    }
    lastTimeCharChanged = now;

    cadenceFromAppleWatch();

    emit debug(QStringLiteral("Current speed: ") + QString::number(speed));
    emit debug(QStringLiteral("Current incline: ") + QString::number(incline));
    emit debug(QStringLiteral("Current heart: ") + QString::number(Heart.value()));
    emit debug(QStringLiteral("Current KCal: ") + QString::number(kcal));
    emit debug(QStringLiteral("Current Distance: ") + QString::number(distance));
    emit debug(QStringLiteral("Current Elapsed from the treadmill (not used): ") +
               QString::number(GetElapsedFromPacket(lastPacket)));
    emit debug(QStringLiteral("Current Distance Calculated: ") + QString::number(Distance.value()));

    if (m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }

    Speed = speed;
    Inclination = incline;
    if (firstCharChanged)
        KCal = kcal;

    firstCharChanged = false;

    lastPacket.clear();
    if (beltStartDetected) {
        emit tapeStarted();
    }
}

trxappgateusbtreadmill::FlowFitnessMetrics trxappgateusbtreadmill::flowFitnessMetricsFromPacket(const QByteArray &packet) {
    FlowFitnessMetrics metrics;
    // The complete Flow Fitness telemetry record is 19 bytes. Captures use b0
    // and b2 telemetry frame types; other response types are command replies.
    if (packet.size() != 19 || static_cast<uint8_t>(packet.at(0)) != 0xf0 ||
        (static_cast<uint8_t>(packet.at(1)) != 0xb0 && static_cast<uint8_t>(packet.at(1)) != 0xb2) ||
        static_cast<uint8_t>(packet.at(2)) != 0x2e || static_cast<uint8_t>(packet.at(3)) != 0xd3) {
        return metrics;
    }

    metrics.elapsed = GetElapsedFromPacket(packet);
    metrics.speed = GetSpeedFromPacket(packet);
    metrics.inclination = GetInclinationFromPacket(packet);
    metrics.kcal = GetKcalFromPacket(packet);
    metrics.distance = GetDistanceFromPacket(packet);
    metrics.heart = GetHeartFromPacket(packet);
    metrics.valid = true;
    return metrics;
}

uint16_t trxappgateusbtreadmill::GetElapsedFromPacket(const QByteArray &packet) {
    uint16_t convertedData = (static_cast<uint8_t>(packet.at(4)) - 1);
    convertedData += ((static_cast<uint8_t>(packet.at(5)) - 1) * 60);
    return convertedData;
}

double trxappgateusbtreadmill::GetSpeedFromPacket(const QByteArray &packet) {
    uint16_t convertedData = (static_cast<uint8_t>(packet.at(13)) - 1) +
                             ((static_cast<uint16_t>(static_cast<uint8_t>(packet.at(12))) - 1) * 100);
    double data = (double)(convertedData) / 10.0f;
    return data;
}

double trxappgateusbtreadmill::GetKcalFromPacket(const QByteArray &packet) {
    uint16_t convertedData = ((static_cast<uint16_t>(static_cast<uint8_t>(packet.at(8))) - 1) << 8) |
                             (static_cast<uint8_t>(packet.at(9)) - 1);
    return (double)(convertedData);
}

double trxappgateusbtreadmill::GetDistanceFromPacket(const QByteArray &packet) {
    uint16_t convertedData = ((static_cast<uint16_t>(static_cast<uint8_t>(packet.at(6))) - 1) * 100) +
                             (static_cast<uint8_t>(packet.at(7)) - 1);
    double data = ((double)(convertedData)) / 100.0f;
    return data;
}

uint16_t trxappgateusbtreadmill::GetHeartFromPacket(const QByteArray &packet) {
    return (static_cast<uint16_t>(static_cast<uint8_t>(packet.at(10)) - 1) * 100) +
           (static_cast<uint16_t>(static_cast<uint8_t>(packet.at(11))) - 1);
}

double trxappgateusbtreadmill::GetInclinationFromPacket(const QByteArray &packet) {
    uint16_t convertedData = static_cast<uint8_t>(packet.at(14));
    double data = (convertedData - 1);
    if (data < 0) {
        return 0;
    }
    return data;
}

void trxappgateusbtreadmill::waitForAPacket() {
    QEventLoop loop;
    QTimer timeout;
    connect(this, &trxappgateusbtreadmill::packetReceived, &loop, &QEventLoop::quit);
    timeout.singleShot(3000, &loop, SLOT(quit()));
    loop.exec();
}

void trxappgateusbtreadmill::btinit(bool startTape) {
    Q_UNUSED(startTape);
    QSettings settings;
    bool toorx30 = settings.value(QZSettings::toorx_3_0, QZSettings::default_toorx_3_0).toBool();
    bool jtx_fitness_sprint_treadmill =
        settings.value(QZSettings::jtx_fitness_sprint_treadmill, QZSettings::default_jtx_fitness_sprint_treadmill)
            .toBool();

    if (iconsoleTreadmill) {
        ++iconsoleInitializationAttempts;
        iconsoleTransactionInProgress = true;
        const QList<QByteArray> initializationFrames = iconsoleInitializationFrames();
        for (const QByteArray &frame : initializationFrames) {
            if (!writeCharacteristic(reinterpret_cast<uint8_t *>(const_cast<char *>(frame.constData())),
                                     static_cast<uint8_t>(frame.size()), QStringLiteral("iConsole initialization"),
                                     false, true, static_cast<quint8>(frame.at(1)))) {
                iconsoleTransactionInProgress = false;
                initDone = false;
                emit debug(QStringLiteral("iConsole initialization stopped: missing or invalid response for %1")
                               .arg(QString::number(static_cast<quint8>(frame.at(1)), 16)));
                if (shouldRetryIconsoleInitialization(iconsoleInitializationAttempts)) {
                    emit debug(QStringLiteral("iConsole initialization retry scheduled in 1 second (%1 of 3)")
                                   .arg(iconsoleInitializationAttempts + 1));
                    QTimer::singleShot(1000, this, [this]() {
                        if (iconsoleTreadmill && !initDone && m_control &&
                            m_control->state() == QLowEnergyController::DiscoveredState) {
                            initRequest = true;
                        }
                    });
                } else {
                    emit debug(QStringLiteral("iConsole initialization failed after 3 attempts"));
                }
                return;
            }
        }
        iconsoleTransactionInProgress = false;
        iconsoleInitializationAttempts = 0;
    } else if (treadmill_type == TYPE::FLOW_FITNESS) {
        // Flow Fitness Runner DTM2000i frames observed in the HCI capture.
        const uint8_t initData1[] = {0xf0, 0xa0, 0x02, 0x02, 0x94};
        const uint8_t initData2[] = {0xf0, 0xa0, 0x2e, 0xd3, 0x91};
        const uint8_t initData3[] = {0xf0, 0xa5, 0x2e, 0xd3, 0x04, 0x9a};
        const uint8_t initData4[] = {0xf0, 0xa1, 0x2e, 0xd3, 0x92};
        const uint8_t initData5[] = {0xf0, 0xac, 0x2e, 0xd3, 0x01, 0x64, 0x64, 0x66};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
    } else if (treadmill_type == TYPE::DKN || treadmill_type == TYPE::DKN_3) {
        const uint8_t initData1[] = {0xf0, 0xa0, 0x02, 0x02, 0x94};
        const uint8_t initData2[] = {0xf0, 0xa0, 0x01, 0xd3, 0x64};
        const uint8_t initData3[] = {0xf0, 0xa5, 0x01, 0xd3, 0x04, 0x6d};
        const uint8_t initData4[] = {0xf0, 0xa1, 0x01, 0xd3, 0x65};
        const uint8_t initData5[] = {0xf0, 0xa3, 0x01, 0xd3, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x47, 0xb7};
        const uint8_t initData6[] = {0xf0, 0xac, 0x01, 0xd3, 0x01, 0x64, 0x64, 0x39};
        const uint8_t initData7[] = {0xf0, 0xa4, 0x01, 0xd3, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x0b, 0x01, 0x01, 0x7d};
        const uint8_t initData8[] = {0xf0, 0xaf, 0x01, 0xd3, 0x02, 0x75};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData7, sizeof(initData7), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData8, sizeof(initData8), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);

    } else if (treadmill_type == TYPE::ADIDAS) {
        const uint8_t initData1[] = {0xf0, 0xa0, 0x02, 0x02, 0x94};
        const uint8_t initData2[] = {0xf0, 0xa0, 0x5b, 0xd3, 0xbe};
        const uint8_t initData3[] = {0xf0, 0xa5, 0x5b, 0xd3, 0x04, 0xc7};
        const uint8_t initData4[] = {0xf0, 0xa1, 0x5b, 0xd3, 0xbf};
        const uint8_t initData5[] = {0xf0, 0xa3, 0x5b, 0xd3, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x47, 0x11};
        const uint8_t initData6[] = {0xf0, 0xac, 0x5b, 0xd3, 0x01, 0x64, 0x64, 0x93};
        const uint8_t initData7[] = {0xf0, 0xa4, 0x5b, 0xd3, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x0b, 0x01, 0x01, 0xd7};
        const uint8_t initData8[] = {0xf0, 0xaf, 0x5b, 0xd3, 0x02, 0xcf};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData7, sizeof(initData7), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData8, sizeof(initData8), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, false);
        QThread::msleep(400);

    } else if (treadmill_type == TYPE::REEBOK || treadmill_type == TYPE::REEBOK_2) {
        const uint8_t initData1[] = {0xf0, 0xa0, 0x01, 0x01, 0x92};
        const uint8_t initData2[] = {0xf0, 0xa0, 0x32, 0xd3, 0x95};
        const uint8_t initData3[] = {0xf0, 0xa1, 0x32, 0xd3, 0x96};
        const uint8_t initData4[] = {0xf0, 0xa5, 0x32, 0xd3, 0x04, 0x9e};
        const uint8_t initData5[] = {0xf0, 0xa3, 0x32, 0xd3, 0x01, 0x15, 0x01, 0x02, 0x51, 0x01, 0x51, 0x54};
        const uint8_t initData6[] = {0xf0, 0xa4, 0x32, 0xd3, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0xa4};
        const uint8_t initData7[] = {0xf0, 0xaf, 0x32, 0xd3, 0x02, 0xa6};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData7, sizeof(initData7), QStringLiteral("init"), false, true);
        QThread::msleep(400);
    } else if (treadmill_type == TYPE::DKN_2) {
        const uint8_t initData1[] = {0xf0, 0xa0, 0x04, 0x01, 0x95};
        const uint8_t initData2[] = {0xf0, 0xa5, 0x04, 0x01, 0x04, 0x9e};
        const uint8_t initData3[] = {0xf0, 0xa1, 0x04, 0x01, 0x96};
        const uint8_t initData4[] = {0xf0, 0xa3, 0x04, 0x01, 0x04, 0x9c};
        const uint8_t initData5[] = {0xf0, 0xac, 0x04, 0x01, 0x01, 0x64, 0x64, 0x6a};
        const uint8_t initData6[] = {0xf0, 0xa4, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x02, 0x02, 0x01, 0x01, 0xa6};
        const uint8_t initData7[] = {0xf0, 0xa4, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0xa4};
        const uint8_t initData8[] = {0xf0, 0xa4, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x06, 0x01, 0x01, 0xa9};
        const uint8_t initData9[] = {0xf0, 0xa2, 0x04, 0x01, 0x97};
        const uint8_t initData10[] = {0xf0, 0xa5, 0x04, 0x01, 0x02, 0x9c};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData7, sizeof(initData7), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData8, sizeof(initData8), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData9, sizeof(initData9), QStringLiteral("init"), false, true);
        QThread::msleep(400);
        writeCharacteristic((uint8_t *)initData10, sizeof(initData10), QStringLiteral("init"), false, true);
        QThread::msleep(400);
    } else if (toorx30 == false || jtx_fitness_sprint_treadmill) {
        const uint8_t initData1[] = {0xf0, 0xa0, 0x01, 0x01, 0x92};
        const uint8_t initData2[] = {0xf0, 0xa5, 0x01, 0xd3, 0x04, 0x6d};
        const uint8_t initData3[] = {0xf0, 0xa0, 0x01, 0xd3, 0x64};
        const uint8_t initData4[] = {0xf0, 0xa1, 0x01, 0xd3, 0x65};
        const uint8_t initData5[] = {0xf0, 0xa3, 0x01, 0xd3, 0x01, 0x15, 0x01, 0x02, 0x51, 0x01, 0x51, 0x23};
        const uint8_t initData6[] = {0xf0, 0xa4, 0x01, 0xd3, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x73};
        const uint8_t initData7[] = {0xf0, 0xaf, 0x01, 0xd3, 0x02, 0x75};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2 || jtx_fitness_sprint_treadmill) {
            writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
            QThread::msleep(400);
            writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
            QThread::msleep(400);
            writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
        writeCharacteristic((uint8_t *)initData7, sizeof(initData7), QStringLiteral("init"), false, true);
        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::IRUNNING_2) {
            QThread::msleep(400);
        }
    } else {
        const uint8_t initData1[] = {0xf0, 0xa0, 0x01, 0x01, 0x92};
        const uint8_t initData2[] = {0xf0, 0xa5, 0x23, 0xd3, 0x04, 0x8f};
        const uint8_t initData3[] = {0xf0, 0xa0, 0x23, 0xd3, 0x86};
        const uint8_t initData4[] = {0xf0, 0xa1, 0x23, 0xd3, 0x87};
        const uint8_t initData5[] = {0xf0, 0xa3, 0x23, 0xd3, 0x01, 0x15, 0x01, 0x02, 0x51, 0x01, 0x51, 0x45};
        const uint8_t initData6[] = {0xf0, 0xa4, 0x23, 0xd3, 0x01, 0x01, 0x01, 0x01,
                                     0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x95};
        const uint8_t initData7[] = {0xf0, 0xaf, 0x23, 0xd3, 0x02, 0x97};

        writeCharacteristic((uint8_t *)initData1, sizeof(initData1), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData2, sizeof(initData2), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData3, sizeof(initData3), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData4, sizeof(initData4), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData5, sizeof(initData5), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData6, sizeof(initData6), QStringLiteral("init"), false, true);
        writeCharacteristic((uint8_t *)initData7, sizeof(initData7), QStringLiteral("init"), false, true);
    }
    initDone = true;
    uploadPendingIconsoleWorkout();
}

void trxappgateusbtreadmill::stateChanged(QLowEnergyService::ServiceState state) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    if (state == QLowEnergyService::ServiceDiscovered) {
        auto characteristics_list = gattCommunicationChannelService->characteristics();
        for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
            emit debug("characteristic " + c.uuid().toString());
        }

        QString uuidWrite = QStringLiteral("0000fff2-0000-1000-8000-00805f9b34fb");
        QString uuidNotify = QStringLiteral("0000fff1-0000-1000-8000-00805f9b34fb");
        QString uuidNotify2 = QStringLiteral("49535343-ACA3-481C-91EC-D85E28A60318");

        if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::REEBOK || treadmill_type == TYPE::DKN_2 ||
            treadmill_type == TYPE::DKN_3 || treadmill_type == TYPE::FLOW_FITNESS) {
            uuidWrite = QStringLiteral("49535343-8841-43f4-a8d4-ecbe34729bb3");
            uuidNotify = QStringLiteral("49535343-1E4D-4BD9-BA61-23C647249616");
        }

        QBluetoothUuid _gattWriteCharacteristicId((QString)uuidWrite);
        QBluetoothUuid _gattNotifyCharacteristicId((QString)uuidNotify);
        QBluetoothUuid _gattNotify2CharacteristicId((QString)uuidNotify2);

        gattWriteCharacteristic = gattCommunicationChannelService->characteristic(_gattWriteCharacteristicId);
        gattNotifyCharacteristic = gattCommunicationChannelService->characteristic(_gattNotifyCharacteristicId);
        if (treadmill_type == TYPE::DKN_2)
            gattNotify2Characteristic = gattCommunicationChannelService->characteristic(_gattNotify2CharacteristicId);
        Q_ASSERT(gattWriteCharacteristic.isValid());
        Q_ASSERT(gattNotifyCharacteristic.isValid());

        // establish hook into notifications
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, this,
                &trxappgateusbtreadmill::characteristicChanged);
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, this,
                &trxappgateusbtreadmill::characteristicWritten);
        connect(gattCommunicationChannelService,
                static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &trxappgateusbtreadmill::errorService);
        connect(gattCommunicationChannelService, &QLowEnergyService::descriptorWritten, this,
                &trxappgateusbtreadmill::descriptorWritten);

        // ******************************************* virtual treadmill init *************************************
        if (!firstVirtualTreadmill && !this->hasVirtualDevice()) {
            QSettings settings;
            bool virtual_device_enabled =
                settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
            if (virtual_device_enabled) {
                emit debug(QStringLiteral("creating virtual treadmill interface..."));
                auto virtualTreadMill = new virtualtreadmill(this, false);
                connect(virtualTreadMill, &virtualtreadmill::debug, this, &trxappgateusbtreadmill::debug);
                connect(virtualTreadMill, &virtualtreadmill::changeInclination, this,
                        &trxappgateusbtreadmill::changeInclinationRequested);
                this->setVirtualDevice(virtualTreadMill, VIRTUAL_DEVICE_MODE::PRIMARY);
            }
        }
        firstVirtualTreadmill = 1;
        // ********************************************************************************************************

        QByteArray descriptor;
        descriptor.append((char)0x01);
        descriptor.append((char)0x00);
        gattCommunicationChannelService->writeDescriptor(
            gattNotifyCharacteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);

        if (treadmill_type == TYPE::DKN_2 && gattNotify2Characteristic.isValid())
            gattCommunicationChannelService->writeDescriptor(
                gattNotify2Characteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
    }
}

void trxappgateusbtreadmill::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + " " + newValue.toHex(' '));

    if (iconsoleTreadmill) {
        initDone = false;
        iconsoleInitializationAttempts = 0;
    }
    initRequest = true;
    emit connectedAndDiscovered();
}

void trxappgateusbtreadmill::characteristicWritten(const QLowEnergyCharacteristic &characteristic,
                                                   const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void trxappgateusbtreadmill::serviceScanDone(void) {
    qDebug() << QStringLiteral("serviceScanDone") << treadmill_type;

    QString uuid = QStringLiteral("0000fff0-0000-1000-8000-00805f9b34fb");
    if (treadmill_type == TYPE::IRUNNING || treadmill_type == TYPE::REEBOK || treadmill_type == TYPE::DKN_2 ||
        treadmill_type == TYPE::FLOW_FITNESS) {
        uuid = QStringLiteral("49535343-FE7D-4AE5-8FA9-9FAFD205E455");
    }

    QBluetoothUuid _gattCommunicationChannelServiceId((QString)uuid);
    gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId);

    if (gattCommunicationChannelService == nullptr) {
        if (treadmill_type == TYPE::IRUNNING) {
            uuid = QStringLiteral("0000fff0-0000-1000-8000-00805f9b34fb");
            QBluetoothUuid _gattCommunicationChannelServiceId2((QString)uuid);
            gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId2);
            if (gattCommunicationChannelService == nullptr) {
                qDebug() << QStringLiteral("invalid service") << uuid;
                return;
            } else {
                treadmill_type = TYPE::IRUNNING_2;
                qDebug() << QStringLiteral("treadmill_type IRUNNING_2");
            }
        } else if (treadmill_type == TYPE::REEBOK) {
            uuid = QStringLiteral("0000fff0-0000-1000-8000-00805f9b34fb");
            QBluetoothUuid _gattCommunicationChannelServiceId2((QString)uuid);
            gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId2);
            if (gattCommunicationChannelService == nullptr) {
                qDebug() << QStringLiteral("invalid service") << uuid;
                return;
            } else {
                treadmill_type = TYPE::REEBOK_2;
                qDebug() << QStringLiteral("treadmill_type REEBOK_2");
            }
        } else if (treadmill_type == TYPE::DKN) {
            uuid = QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455");
            QBluetoothUuid _gattCommunicationChannelServiceId2((QString)uuid);
            gattCommunicationChannelService = m_control->createServiceObject(_gattCommunicationChannelServiceId2);
            if (gattCommunicationChannelService == nullptr) {
                qDebug() << QStringLiteral("invalid service") << uuid;
                return;
            } else {
                treadmill_type = TYPE::DKN_3;
                qDebug() << QStringLiteral("treadmill_type DKN_3");
            }            
        } else {
            qDebug() << QStringLiteral("invalid service") << uuid;
            return;
        }
    }

    connect(gattCommunicationChannelService, &QLowEnergyService::stateChanged, this,
            &trxappgateusbtreadmill::stateChanged);
    gattCommunicationChannelService->discoverDetails();
}

void trxappgateusbtreadmill::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("trxappgateusbtreadmill::errorService") +
               QString::fromLocal8Bit(metaEnum.valueToKey(err)) + m_control->errorString());
}

void trxappgateusbtreadmill::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("trxappgateusbtreadmill::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void trxappgateusbtreadmill::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    QSettings settings;
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');

    bool dkn_endurun_treadmill =
        settings.value(QZSettings::dkn_endurun_treadmill, QZSettings::default_dkn_endurun_treadmill).toBool();
    const bool flowFitnessEnabled =
        settings.value(QZSettings::flow_fitness_runner_dtm2000i, QZSettings::default_flow_fitness_runner_dtm2000i).toBool();
    const bool flowFitnessDevice = flowFitnessEnabled && isFlowFitnessDeviceName(device.name());

    if (flowFitnessDevice ||
        device.name().startsWith(QStringLiteral("TOORX")) || device.name().startsWith(QStringLiteral("V-RUN")) ||
        device.name().startsWith(QStringLiteral("FS-")) ||
        device.name().toUpper().startsWith(QStringLiteral("I-CONSOLE+")) ||
        device.name().toUpper().startsWith(QStringLiteral("I-RUNNING")) ||
        device.name().startsWith(QStringLiteral("F63")) ||
        device.name().toUpper().startsWith(QStringLiteral("REEBOK")) ||
        device.name().toUpper().startsWith(QStringLiteral("ICONSOLE+")) ||
        device.name().toUpper().startsWith(QStringLiteral("DKN RUN")) ||
        device.name().toUpper().startsWith(QStringLiteral("K80_")) ||
        device.name().toUpper().startsWith(QStringLiteral("XT900")) ||
        device.name().toUpper().startsWith(QStringLiteral("ADIDAS ")) ||
        device.name().toUpper().startsWith(QStringLiteral("XT485"))) {
        // Scope the captured session/workout protocol to Matthias's TX90.
        // Other iConsole treadmills keep the pre-existing IRUNNING path.
        iconsoleTreadmill = isIconsoleTx90DeviceName(device.name());
        if (iconsoleTreadmill) {
            refresh->setInterval(500);
        }
        if (flowFitnessDevice) {
            treadmill_type = TYPE::FLOW_FITNESS;
        } else if (dkn_endurun_treadmill) {
            treadmill_type = TYPE::DKN;
        } else if (device.name().toUpper().startsWith(QStringLiteral("DKN RUN"))) {
            treadmill_type = TYPE::DKN_2;
        } else if (device.name().toUpper().startsWith(QStringLiteral("I-RUNNING")) ||
                   device.name().toUpper().startsWith(QStringLiteral("ICONSOLE+")) ||
                   device.name().toUpper().startsWith(QStringLiteral("I-CONSOLE+")) ||
                   device.name().startsWith(QStringLiteral("F63")) ||
                   device.name().toUpper().startsWith(QStringLiteral("DKN RUN")) ||
                   device.name().toUpper().startsWith(QStringLiteral("XT900")) ||
                   device.name().toUpper().startsWith(QStringLiteral("XT485"))) {
            treadmill_type = TYPE::IRUNNING;
        } else if (device.name().toUpper().startsWith(QStringLiteral("REEBOK"))) {
            treadmill_type = TYPE::REEBOK;
        } else if (device.name().toUpper().startsWith(QStringLiteral("ADIDAS "))) {
            treadmill_type = TYPE::ADIDAS;
        } else {
            treadmill_type = TYPE::TRXAPPGATE;
        }

        bluetoothDevice = device;
        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &trxappgateusbtreadmill::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &trxappgateusbtreadmill::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &trxappgateusbtreadmill::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &trxappgateusbtreadmill::controllerStateChanged);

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

bool trxappgateusbtreadmill::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

void trxappgateusbtreadmill::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");
        initDone = false;
        iconsoleReceiveBuffer.clear();
        lastPacket.clear();
        if (iconsoleTreadmill) {
            iconsoleWorkoutUploadSucceeded = false;
            iconsoleAwaitingBeltStart = false;
            iconsoleStartWaitLogged = false;
            iconsoleManualModeAttempted = false;
            iconsoleConsoleIdle = false;
            readyToStart = false;
            requestStart = -1;
            requestInclination = -100;
        }
        connectBackLater();
    }
}

double trxappgateusbtreadmill::minStepInclination() { return 1.0; }
