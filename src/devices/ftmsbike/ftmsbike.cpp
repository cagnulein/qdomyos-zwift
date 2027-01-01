#include "ftmsbike.h"
#include "devices/cscbike/cscbike.h"
#include "devices/dyacomodels.h"
#include "devices/deviceregistry.h"
#include "horizon5r_defaults.h"
#include "speedracex_defaults.h"
#include "homeform.h"
#include "virtualdevices/virtualbike.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <QtMath>
#include <math.h>
#ifdef Q_OS_ANDROID
#include <QLowEnergyConnectionParameters>
#endif
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif
#include <chrono>
#include "wheelcircumference.h"

#ifdef Q_OS_IOS
extern quint8 QZ_EnableDiscoveryCharsAndDescripttors;
#endif

using namespace std::chrono_literals;

namespace {
bool isSmartBikeThreeDigitName(const QString &name) {
    const QString upperName = name.toUpper();
    const QString prefix = QStringLiteral("SMARTBIKE-");
    if (!upperName.startsWith(prefix) || upperName.length() != prefix.length() + 3) {
        return false;
    }

    for (int i = prefix.length(); i < upperName.length(); ++i) {
        if (!upperName.at(i).isDigit()) {
            return false;
        }
    }

    return true;
}

const QBluetoothUuid fsIb50Fff1Uuid(QStringLiteral("0000fff1-0000-1000-8000-00805f9b34fb"));

quint8 byteAt(const QByteArray &packet, int offset) {
    return static_cast<quint8>(packet.at(offset));
}
}

bool ftmsbike::parseCycplusNativeGear(const QByteArray &packet, qint16 *gear) {
    if (!gear || packet.size() != 62) {
        return false;
    }
    const quint16 rawGear = static_cast<quint16>(byteAt(packet, 54)) |
                            (static_cast<quint16>(byteAt(packet, 55)) << 8);
    *gear = static_cast<qint16>(rawGear);
    return true;
}

ftmsbike::ftmsbike(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset,
                   double bikeResistanceGain) {
    QSettings settings;
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->bikeResistanceGain = bikeResistanceGain;
    this->bikeResistanceOffset = bikeResistanceOffset;
    initDone = false;
    ergModeSupported = true; // by default ftms devices SHOULD have ergMode supported
    connect(refresh, &QTimer::timeout, this, &ftmsbike::update);
    refresh->start(settings.value(QZSettings::poll_device_time, QZSettings::default_poll_device_time).toInt());

    writeTimeoutTimer = new QTimer(this);
    writeTimeoutTimer->setSingleShot(true);
    connect(writeTimeoutTimer, &QTimer::timeout, this, [this]() {
        qDebug() << QStringLiteral("writeCharacteristic timeout - processing next in queue");
        if (uses16BitResistanceForDevice(bluetoothDevice.name()) &&
            currentWriteWaitingForResponse && writeBuffer && !writeBuffer->isEmpty() &&
            (uint8_t)writeBuffer->at(0) == FTMS_REQUEST_CONTROL) {
            matrixControlRequestPending = false;
            matrixControlGranted = false;
            initDone = false;
            matrixNextControlAttempt = QDateTime::currentDateTime().addMSecs(1500);
            qDebug() << "Matrix R30 XR: Request Control timed out, scheduling retry";
        }
        if (TC_BIKE && tcAck.waiting()) {
            tcAck.timeout();
            // Cancel stale queued targets, preserving unrelated writes.
            for (int i = writeQueue.size() - 1; i >= 0; --i) {
                const auto &queued = writeQueue.at(i);
                if (queued.service == gattFTMSService && !queued.data.isEmpty() &&
                    queued.characteristic.uuid() == QBluetoothUuid((quint16)0x2ad9) &&
                    (uint8_t)queued.data.at(0) == FTMS_SET_TARGET_RESISTANCE_LEVEL)
                    writeQueue.removeAt(i);
            }
            qWarning() << "TC resistance timeout: waiting for late response or reconnect";
        }
        completeCurrentWrite();
    });

    wheelCircumference::GearTable g;
    g.printTable();
}

bool ftmsbike::parseFsIb50Resistance(const QByteArray &packet, resistance_t *resistance) {
    if (!resistance || packet.size() != 15 || byteAt(packet, 0) != 0x02 || byteAt(packet, 1) != 0x42 ||
        byteAt(packet, 2) != 0x02 || byteAt(packet, 5) > 32) {
        return false;
    }

    *resistance = static_cast<resistance_t>(byteAt(packet, 5));
    return true;
}

bool ftmsbike::fsIb50ResistanceGearDelta(resistance_t previousResistance, resistance_t currentResistance,
                                         qint64 msecsSinceInclinationCommand,
                                         qint64 msecsSinceInclinationMetricChange, resistance_t *delta) {
    if (!delta) {
        return false;
    }

    *delta = 0;
    if (previousResistance < 0 || previousResistance > 32 || currentResistance < 0 || currentResistance > 32 ||
        previousResistance == currentResistance) {
        return false;
    }

    constexpr qint64 inclinationHysteresisMs = 2000;
    // GPX and virtual-bike inclination updates refresh the inherited
    // Inclination metric. Use that existing activity timestamp as well as the
    // concrete FTMS write timestamp because the FS-IB50 can report the
    // resulting resistance several seconds after the write.
    if ((msecsSinceInclinationCommand >= 0 && msecsSinceInclinationCommand < inclinationHysteresisMs) ||
        (msecsSinceInclinationMetricChange >= 0 && msecsSinceInclinationMetricChange < inclinationHysteresisMs)) {
        return false;
    }

    *delta = currentResistance - previousResistance;
    return true;
}

double ftmsbike::applyFsIb50GearGain(resistance_t gearDelta, double gearsGain) {
    return static_cast<double>(gearDelta) * gearsGain;
}

bool ftmsbike::physicalResistanceGearsEnabled(const QString &deviceName, bool optionEnabled) {
    // Model allowlist: this feature is validated ONLY on the H9110 BI9200.
    // Do not add other FTMS bikes without dedicated logs and tests.
    return optionEnabled && deviceName.compare(QStringLiteral("H9110 BI9200"), Qt::CaseInsensitive) == 0;
}

bool ftmsbike::domyosPhysicalResistanceGearsEnabled(const QString &deviceName, bool optionEnabled) {
    // Domyos 900 advertises as Domyos-Bike-<id>; the suffix identifies the unit.
    // The existing explicit opt-in is required because the name does not encode the model.
    return optionEnabled && deviceName.startsWith(QStringLiteral("Domyos-Bike-"), Qt::CaseInsensitive) &&
           deviceName.size() > QStringLiteral("Domyos-Bike-").size();
}

resistance_t ftmsbike::domyosResistanceIntentTarget(resistance_t desired, resistance_t previousAppBase,
                                                     resistance_t requested, bool fromApp) {
    // The local tile and ERG supply an absolute native level. Only subsequent
    // external grade updates are relative to the previous external base.
    if (!fromApp || previousAppBase < 0 || desired < 1)
        return qBound<resistance_t>(1, requested, 32);
    return relativeResistanceTarget(desired, previousAppBase, requested);
}

int ftmsbike::domyosNativeGearSteps(double previousGear, double newGear, double gain) {
    return qRound((newGear - previousGear) / (gain > 0 ? gain : 1.0));
}

bool ftmsbike::shouldRetryDomyosTarget(resistance_t rejectedTarget, resistance_t nativeLevel,
                                         resistance_t pendingRequest, bool gearChanged, bool relativeControl) {
    return rejectedTarget >= 1 && rejectedTarget <= 32 && rejectedTarget != nativeLevel &&
           pendingRequest == -1 && !gearChanged && !relativeControl;
}

bool ftmsbike::physicalResistanceGearDelta(resistance_t previousResistance, resistance_t currentResistance,
                                           qint64 millisecondsSinceControlCommand,
                                           const PhysicalResistanceGearLimits &limits, resistance_t *delta) {
    if (!delta)
        return false;
    *delta = 0;

    // This is a reusable classifier, not a model detector. Callers must first
    // verify model support and the explicit user opt-in.
    const resistance_t change = currentResistance - previousResistance;
    if (limits.minimumLevel > limits.maximumLevel || limits.maximumStep < 1 ||
        previousResistance < limits.minimumLevel || currentResistance < limits.minimumLevel ||
        previousResistance > limits.maximumLevel || currentResistance > limits.maximumLevel ||
        change == 0 || qAbs(change) > limits.maximumStep)
        return false;

    // FTMS slope, resistance and ERG commands can affect the same telemetry.
    // Never treat their immediate echoes as physical button presses.
    if (millisecondsSinceControlCommand >= 0 &&
        millisecondsSinceControlCommand < limits.controlEchoGuardMs)
        return false;

    *delta = change;
    return true;
}

bool ftmsbike::shouldReplayPhysicalGearChange(bool featureEnabled, bool physicalShiftPending) {
    // The motor already moved for a physical shift. Only replay QZ/Zwift-initiated
    // changes, or retain the untouched behavior when the feature is disabled.
    return !featureEnabled || !physicalShiftPending;
}

bool ftmsbike::shouldUseRelativeResistanceControl(bool featureEnabled, bool resistanceLevelMode,
                                                  bool autoResistanceEnabled, bool zwiftFtmsConnected,
                                                  int requestPower) {
    // Exact bike-model matching and explicit user opt-in are checked by
    // physicalResistanceGearsEnabled() before calling this generic gate.
    return featureEnabled && resistanceLevelMode && autoResistanceEnabled &&
           zwiftFtmsConnected && requestPower <= 0;
}

bool ftmsbike::matchesRecentResistanceCommand(resistance_t nativeLevel,
                                               const QList<PhysicalResistanceCommand> &commands,
                                               qint64 nowMs, qint64 guardMs) {
    // Delayed FTMS 0x2ACE notifications may match an earlier queued 0x04 write,
    // even after QZ has already sent a newer target. Keep all recent trajectories.
    for (const PhysicalResistanceCommand &command : commands) {
        const qint64 age = nowMs - command.sentAtMs;
        if (isExpectedResistanceCommandEcho(nativeLevel, command.fromLevel,
                                            command.targetLevel, age, guardMs))
            return true;
    }
    return false;
}

bool ftmsbike::isPhysicalResistanceCommandSettling(qint64 elapsedSinceWriteMs,
                                                    qint64 settlingWindowMs) {
    return elapsedSinceWriteMs >= 0 && elapsedSinceWriteMs < settlingWindowMs;
}

resistance_t ftmsbike::relativeResistanceTarget(resistance_t desiredLevel, resistance_t oldGradeBase,
                                                 resistance_t newGradeBase) {
    // Shift the CURRENT manual/native position by the gradient delta, not to an
    // absolute Zwift lookup level. No grade change means no resistance reset.
    return static_cast<resistance_t>(qBound<int>(1,
        static_cast<int>(desiredLevel) + newGradeBase - oldGradeBase, 32));
}

resistance_t ftmsbike::reanchorResistanceTarget(resistance_t observedLevel,
                                                resistance_t previousDesired,
                                                resistance_t lastCommandedLevel) {
    // A real handlebar shift has ALREADY moved the motor. Keep any pending
    // gradient ramp but anchor it to the observed native level, not to an
    // older command that the bike may have overshot or not yet reached.
    const int remainingGradeDelta = previousDesired >= 1 && lastCommandedLevel >= 1
        ? static_cast<int>(previousDesired) - lastCommandedLevel : 0;
    return static_cast<resistance_t>(qBound<int>(1,
        static_cast<int>(observedLevel) + remainingGradeDelta, 32));
}

resistance_t ftmsbike::limitedResistanceTarget(resistance_t anchorLevel, resistance_t desiredLevel,
                                                resistance_t maxStep) {
    if (maxStep < 1 || anchorLevel < 1)
        return anchorLevel;
    const int difference = static_cast<int>(desiredLevel) - anchorLevel;
    return static_cast<resistance_t>(qBound<int>(1,
        static_cast<int>(anchorLevel) + qBound<int>(-maxStep, difference, maxStep), 32));
}

bool ftmsbike::isExpectedResistanceCommandEcho(resistance_t nativeLevel, resistance_t levelBeforeCommand,
                                               resistance_t targetLevel, qint64 millisecondsSinceCommand,
                                               qint64 echoGuardMs) {
    if (targetLevel < 1 || millisecondsSinceCommand < 0 ||
        millisecondsSinceCommand >= echoGuardMs)
        return false;
    // No baseline yet: ignore the startup transition until a valid value arrives.
    if (levelBeforeCommand < 1)
        return true;
    return nativeLevel >= qMin(levelBeforeCommand, targetLevel) &&
           nativeLevel <= qMax(levelBeforeCommand, targetLevel);
}

bool ftmsbike::shouldWriteResistanceTarget(resistance_t targetLevel, resistance_t previousTargetLevel,
                                            resistance_t nativeLevel) {
    return targetLevel != previousTargetLevel && targetLevel != nativeLevel;
}

QByteArray ftmsbike::ftmsResistanceTargetPacket(resistance_t targetLevel, resistance_t minimumLevel,
                                                resistance_t maximumLevel) {
    if (minimumLevel > maximumLevel || minimumLevel < 0)
        return QByteArray();
    const int target = qBound<int>(minimumLevel, targetLevel, maximumLevel) * 10;
    // FTMS 0x04 target resistance has a signed 16-bit payload, in tenths.
    QByteArray packet;
    packet.append(static_cast<char>(FTMS_SET_TARGET_RESISTANCE_LEVEL));
    packet.append(static_cast<char>(target & 0xff));
    packet.append(static_cast<char>((target >> 8) & 0xff));
    return packet;
}

QList<QByteArray> ftmsbike::dyacoResistancePackets(resistance_t requestResistance) {
    const int level = qMax<int>(requestResistance, 0) * 10;
    QByteArray oneByte;
    oneByte.append(static_cast<char>(FTMS_SET_TARGET_RESISTANCE_LEVEL));
    oneByte.append(static_cast<char>(qMin(level, 255)));
    QByteArray twoBytes;
    twoBytes.append(static_cast<char>(FTMS_SET_TARGET_RESISTANCE_LEVEL));
    twoBytes.append(static_cast<char>(level & 0xff));
    twoBytes.append(static_cast<char>((level >> 8) & 0xff));
    return {oneByte, twoBytes};
}

resistance_t ftmsbike::effectiveRequestedResistance(resistance_t request, resistance_t additionalGearResistance,
                                                     bool alreadyIncludesGear) {
    return alreadyIncludesGear ? request : request + additionalGearResistance;
}

void ftmsbike::writeCharacteristicZwiftPlay(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                   bool wait_for_response) {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();

    if(!zwiftPlayService || !gears_zwift_ratio) {
        qDebug() << QStringLiteral("zwiftPlayService is null!");
        return;
    }

    enqueueWrite(zwiftPlayService, zwiftPlayWriteChar, data, data_len, info, disable_log, wait_for_response,
                 zwiftPlayWriteChar.properties() & QLowEnergyCharacteristic::WriteNoResponse);
}

bool ftmsbike::writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log,
                                   bool wait_for_response) {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();

    // The opt-in Toputure transport must never send a parallel native FTMS
    // motor command, even when the proprietary characteristic is unavailable.
    if (toputureFitShowMode)
        return false;

    if(!gattFTMSService) {
        qDebug() << QStringLiteral("gattFTMSService is null!");
        return false;
    }
    
    const bool isPowerTarget = data_len > 0 && data[0] == FTMS_SET_TARGET_POWER;

    if(zwiftPlayService && gears_zwift_ratio && !isPowerTarget) {
        qDebug() << QStringLiteral("zwiftPlayService is present!");
        return false;
    }

    const bool queued = enqueueWrite(gattFTMSService, gattWriteCharControlPointId, data, data_len, info,
                                     disable_log, wait_for_response,
                                     gattWriteCharControlPointId.properties() & QLowEnergyCharacteristic::WriteNoResponse &&
                                         !DOMYOS);

    // Track queued motor commands for the opted-in BI9200 and Domyos knob.
    // Delayed telemetry can reflect an older target rather than a physical shift.
    const bool knobOptIn = settings.value(QZSettings::gears_from_bike,
                                          QZSettings::default_gears_from_bike).toBool();
    const bool domyosKnob = domyosPhysicalResistanceGearsEnabled(bluetoothDevice.name(), knobOptIn);
    if (queued && data_len > 0 &&
        (physicalResistanceGearsEnabled(bluetoothDevice.name(), knobOptIn) || domyosKnob) &&
        (data[0] == FTMS_SET_TARGET_RESISTANCE_LEVEL ||
         data[0] == FTMS_SET_TARGET_INCLINATION ||
         data[0] == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS ||
         data[0] == FTMS_SET_TARGET_POWER)) {
        const QDateTime now = QDateTime::currentDateTime();
        lastPhysicalGearControlCommand = now;
        if (data[0] == FTMS_SET_TARGET_RESISTANCE_LEVEL &&
            (data_len >= 3 || (domyosKnob && data_len == 2))) {
            // Domyos normally uses 04 <level>, not the BI9200's 04 <tenths LE16>.
            const resistance_t newTarget = data_len == 2
                ? static_cast<resistance_t>(data[1])
                : static_cast<resistance_t>(qRound((static_cast<int>(data[1]) |
                                                   (static_cast<int>(data[2]) << 8)) / 10.0));
            const resistance_t fromLevel = lastPhysicalGearResistance > 0
                ? lastPhysicalGearResistance : newTarget;
            lastPhysicalGearTarget = newTarget;
            lastPhysicalResistanceWrite = now;
            recentPhysicalResistanceCommands.append(
                PhysicalResistanceCommand{fromLevel, newTarget, now.toMSecsSinceEpoch()});
            // Bound both age and memory even if the sensor stops reporting.
            constexpr qint64 commandHistoryMs = 4000;
            while (!recentPhysicalResistanceCommands.isEmpty() &&
                   (recentPhysicalResistanceCommands.size() > 12 ||
                    now.toMSecsSinceEpoch() - recentPhysicalResistanceCommands.first().sentAtMs > commandHistoryMs)) {
                recentPhysicalResistanceCommands.removeFirst();
            }
        } else {
            // Distinct from resistance-target echoes; only the conservative
            // 3-second guard applies to unknown incline or power responses.
            lastPhysicalGearOtherControlCommand = now;
        }
    }
    return queued;
}

bool ftmsbike::enqueueWrite(QLowEnergyService *service, const QLowEnergyCharacteristic &characteristic, uint8_t *data,
                            uint8_t data_len, const QString &info, bool disable_log, bool wait_for_response,
                            bool write_without_response) {
    if (!service || !characteristic.isValid()) {
        qDebug() << QStringLiteral("writeCharacteristic error because service/characteristic is invalid");
        return false;
    }

    WriteRequest request;
    request.data = QByteArray((const char *)data, data_len);
    request.info = info;
    request.disable_log = disable_log;
    request.wait_for_response = wait_for_response;
    request.service = service;
    request.characteristic = characteristic;
    request.write_without_response = write_without_response;

    if (TC_BIKE && service == gattFTMSService && characteristic.uuid() == QBluetoothUuid((quint16)0x2ad9) &&
        data_len > 0 && data[0] == FTMS_SET_TARGET_RESISTANCE_LEVEL) {
        if (tcAck.blocked())
            return false;
        request.wait_for_response = true;
        // Only unsent consecutive targets can be superseded, never the active write.
        if (!writeQueue.isEmpty() && writeQueue.last().service == service &&
            writeQueue.last().characteristic.uuid() == characteristic.uuid() &&
            !writeQueue.last().data.isEmpty() && (uint8_t)writeQueue.last().data.at(0) == data[0])
            writeQueue.removeLast();
    }
    writeQueue.enqueue(request);
    processWriteQueue();
    return true;
}

void ftmsbike::processWriteQueue() {
    if (isWriting || writeQueue.isEmpty()) {
        return;
    }

    WriteRequest request = writeQueue.dequeue();
    if (!request.service || request.service->state() != QLowEnergyService::ServiceDiscovered) {
        qDebug() << QStringLiteral("writeCharacteristic error because the connection is closed");
        writeQueue.clear();
        return;
    }

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray(request.data);

    isWriting = true;
    currentWriteWaitingForResponse = request.wait_for_response;
    currentWriteService = request.service;

    if (TC_BIKE && request.service == gattFTMSService &&
        request.characteristic.uuid() == QBluetoothUuid((quint16)0x2ad9) &&
        !writeBuffer->isEmpty() && (uint8_t)writeBuffer->at(0) == FTMS_SET_TARGET_RESISTANCE_LEVEL) {
        const int raw = writeBuffer->size() == 3
                            ? (uint8_t)writeBuffer->at(1) | ((uint8_t)writeBuffer->at(2) << 8) : 0;
        tcAck.sent(raw >= 10 && raw <= 410 && raw % 10 == 0 ? raw / 10 : 0);
        _ergTable.setCollectingEnabled(false);
    }

    if (request.write_without_response) {
        request.service->writeCharacteristic(request.characteristic, *writeBuffer, QLowEnergyService::WriteWithoutResponse);
    } else {
        request.service->writeCharacteristic(request.characteristic, *writeBuffer);
    }

    if (!request.disable_log) {
        emit debug(QStringLiteral(" >> ") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + request.info);
    }

    writeTimeoutTimer->start((tcAck.waiting() || uses16BitResistanceForDevice(bluetoothDevice.name())) ? 2000 : 300);
}

void ftmsbike::completeCurrentWrite() {
    writeTimeoutTimer->stop();
    isWriting = false;
    currentWriteWaitingForResponse = false;
    currentWriteService = nullptr;
    processWriteQueue();
}

void ftmsbike::init() {
    if (toputureFitShowMode)
        return; // the captured FitShow session starts with polling, not FTMS Request Control
    if (uses16BitResistanceForDevice(bluetoothDevice.name())) {
        if (matrixControlGranted || matrixControlRequestPending || !matrixControlPointIndicationsReady ||
            (matrixNextControlAttempt.isValid() && QDateTime::currentDateTime() < matrixNextControlAttempt)) {
            return;
        }

        // The XR accepts resistance commands only after a successful Request Control
        // indication. START_RESUME (0x07) is not required: it returned 0x04
        // even in the successful 2026-11-13 customer trace.
        uint8_t request[] = {FTMS_REQUEST_CONTROL};
        if (writeCharacteristic(request, sizeof(request), "Matrix XR requestControl", false, true)) {
            matrixControlRequestPending = true;
        }
        return;
    }

    if (initDone || domyosRecoveringControl)
        return;

    if(ICSE || HAMMER || DRUMFIT) {
        uint8_t write[] = {FTMS_REQUEST_CONTROL};
        bool ret = writeCharacteristic(write, sizeof(write), "requestControl", false, true);
        write[0] = {FTMS_RESET};
        ret = writeCharacteristic(write, sizeof(write), "reset", false, true);
    }
    
    uint8_t write[] = {FTMS_REQUEST_CONTROL};
    bool ret = writeCharacteristic(write, sizeof(write), "requestControl", false, true);
    if (USDC_D700) {
        // Kinomap keeps this bike streaming by following request-control with STOP/PAUSE(0x01)
        // instead of the usual START/RESUME opcode.
        uint8_t usdcStart[] = {FTMS_STOP_PAUSE, 0x01};
        ret = writeCharacteristic(usdcStart, sizeof(usdcStart), "usdc d700 start workaround", false, true);
    } else if (WLT_BK) {
        // Kinomap starts WLT-BK bikes with REQUEST_CONTROL -> STOP -> START.
        // The write queue keeps STOP and START separated by the control-point ACK/timeout.
        uint8_t wltStop[] = {FTMS_STOP_PAUSE, 0x01};
        ret = writeCharacteristic(wltStop, sizeof(wltStop), "wlt-bk stop before start", false, true);
        uint8_t wltStart[] = {FTMS_START_RESUME};
        ret = writeCharacteristic(wltStart, sizeof(wltStart), "wlt-bk start after stop", false, true);
    } else {
        write[0] = {FTMS_START_RESUME};
        ret = writeCharacteristic(write, sizeof(write), "start simulation", false, true);
    }

    if(ret) {
        initDone = true;
        initRequest = false;
    }
}

ftmsbike::~ftmsbike() {
}

resistance_t ftmsbike::normalizedResistanceForDevice(const QString &deviceName, double rawResistance) {
    if (deviceName != QStringLiteral("ZBike2.0")) {
        return static_cast<resistance_t>(rawResistance);
    }

    if (!std::isfinite(rawResistance)) {
        return 0;
    }

    return qBound<resistance_t>(0, qRound((rawResistance - 50.0) / 10.0), 15);
}

resistance_t ftmsbike::rawResistanceForDevice(const QString &deviceName, resistance_t displayedResistance) {
    if (deviceName != QStringLiteral("ZBike2.0") || displayedResistance < 0) {
        return displayedResistance;
    }

    return qBound<resistance_t>(50, displayedResistance * 10 + 50, 200);
}

void ftmsbike::zwiftPlayInit() {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();

    if(zwiftPlayService && gears_zwift_ratio && !zwiftPlayInitQueued &&
       zwiftPlayWriteChar.isValid() && zwiftPlayService->state() == QLowEnergyService::ServiceDiscovered) {
        // Multiple CCCD callbacks may request initialization in one BLE connection.
        zwiftPlayInitQueued = true;
        uint8_t rideOn[] = {0x52, 0x69, 0x64, 0x65, 0x4f, 0x6e, 0x02, 0x01};
        writeCharacteristicZwiftPlay(rideOn, sizeof(rideOn), "rideOn", false, true);

        uint8_t init1[] = {0x41, 0x08, 0x05};
        writeCharacteristicZwiftPlay(init1, sizeof(init1), "init1", false, true);

        uint8_t init2[] = {0x04, 0x2a, 0x04, 0x10, 0xc0, 0xbb, 0x01};
        writeCharacteristicZwiftPlay(init2, sizeof(init2), "init2", false, true);

        uint8_t init3[] = {0x00, 0x08, 0x00};
        writeCharacteristicZwiftPlay(init3, sizeof(init3), "init3", false, true);

        writeCharacteristicZwiftPlay(init1, sizeof(init1), "init1", false, true);

        uint8_t init4[] = {0x00, 0x08, 0x88, 0x04};
        writeCharacteristicZwiftPlay(init4, sizeof(init4), "init4", false, true);

        uint8_t init5[] = {0x04, 0x2a, 0x0a, 0x10, 0xc0, 0xbb, 0x01, 0x20, 0xbf, 0x06, 0x28, 0xb4, 0x42};
        writeCharacteristicZwiftPlay(init5, sizeof(init5), "init5", false, true);

        // Preserve the simulation coefficients, but never replay captured nonzero grades at startup.
        uint8_t init6[] = {0x04, 0x22, 0x0a, 0x08, 0x00, 0x10, 0x00, 0x18, 0xec, 0x27, 0x20, 0x90, 0x03};
        writeCharacteristicZwiftPlay(init6, sizeof(init6), "init6", false, true);

        writeCharacteristicZwiftPlay(init2, sizeof(init2), "init2", false, true);
        writeCharacteristicZwiftPlay(init4, sizeof(init4), "init4", false, true);

        uint8_t init7[] = {0x04, 0x22, 0x02, 0x10, 0x00};
        writeCharacteristicZwiftPlay(init7, sizeof(init7), "init7", false, true);

        writeCharacteristicZwiftPlay(init2, sizeof(init2), "init2", false, true);
        writeCharacteristicZwiftPlay(init4, sizeof(init4), "init4", false, true);

        uint8_t init8[] = {0x04, 0x22, 0x02, 0x10, 0x00};
        writeCharacteristicZwiftPlay(init8, sizeof(init8), "init8", false, true);
    }
}

void ftmsbike::forcePower(int16_t requestPower) {
    const bool bodytoneSlope = usesSlopePowerForDevice(bluetoothDevice.name()) && m_slopeControlEnabled;
    if((resistance_lvl_mode || TITAN_7000) && !MAGNUS && !SS2K && !bodytoneSlope) {
        const resistance_t targetResistance = resistanceFromPowerRequest(requestPower);
        if (domyosKnobEnabled())
            changeResistance(targetResistance);
        else
            forceResistance(targetResistance);
    } else {
        uint8_t write[] = {FTMS_SET_TARGET_POWER, 0x00, 0x00};

        write[1] = ((uint16_t)requestPower) & 0xFF;
        write[2] = ((uint16_t)requestPower) >> 8;

        writeCharacteristic(write, sizeof(write), QStringLiteral("forcePower ") + QString::number(requestPower),
                            false, bodytoneSlope);

        powerForced = true;
    }
}

bool ftmsbike::isManualResistanceBike() const {
    return SMARTBIKE_3DIGIT || TX_500MB_IRON;
}

void ftmsbike::enableManualResistancePowerAdjustment(resistance_t resistance) {
    if (!isManualResistanceBike()) {
        return;
    }

    resistance_t clampedResistance = cscbike::clampedCustomResistance(resistance);
    manualResistanceTarget = clampedResistance;
    manualResistancePowerAdjustmentActive = true;
    Resistance = clampedResistance;
    emit resistanceRead(Resistance.value());

    if (!manualResistancePowerAdjustmentToastShown && homeform::singleton()) {
        homeform::singleton()->setToastRequested(
            QObject::tr("Custom CSC power table enabled: power now follows the configured resistance/watt points."));
        manualResistancePowerAdjustmentToastShown = true;
    }
}

uint16_t ftmsbike::wattsFromResistance(double resistance) {
    if(DU30_bike) {
        double y = 1.46193548 * Cadence.value() + 0.0000887836638 * Cadence.value() * resistance + 0.000625 * resistance * resistance + 0.0580645161 * Cadence.value() + 0.00292986091 * resistance + 6.48448135542904;
        return y;
    }
    return _ergTable.estimateWattage(Cadence.value(), resistance);
}


void ftmsbike::changePower(int32_t power) {
    if (toputureFitShowMode && autoResistance() && power > 0 && lastRequestedPower().value() <= 0) {
        toputureFitShowControl.cancel();
        toputureFitShowBaseValid = false;
        requestResistance = -1;
        requestInclination = -100;
    }
    if (domyosKnobEnabled() && power > 0 && lastRequestedPower().value() <= 0) {
        lastPhysicalGearAutomaticBaseValid = false;
        desiredPhysicalResistance = -1;
        domyosRejectedTarget = -1;
        m_lastErgResistance = 0;
        m_pendingErgResistance = -1;
    }
    if (usesSlopePowerForDevice(bluetoothDevice.name()) && !m_slopePowerChangeInProgress)
        stopBodytoneSlopePower();
    if (SMARTBIKE_3DIGIT) {
        RequestedPower = power;
        return;
    }
    bike::changePower(power);
}

bool ftmsbike::usesToputureFitShowForDevice(const QString &deviceName, bool optionEnabled) {
    if (!optionEnabled)
        return false;
    const QString name = deviceName.trimmed().toUpper();
    return name == QStringLiteral("TOPUTURE TEB5") || name == QStringLiteral("TOPUTURE TBE5") ||
           name.startsWith(QStringLiteral("TOPUTURE TEB5-")) ||
           name.startsWith(QStringLiteral("TOPUTURE TBE5-")) ||
           name.startsWith(QStringLiteral("TOPUTURE TEB5 ")) ||
           name.startsWith(QStringLiteral("TOPUTURE TBE5 "));
}

bool ftmsbike::usesSlopePowerForDevice(const QString &deviceName) {
    // Bodytone Active 500 only: AB500SMS-0018 accepted target power in both directions
    // in a Zwift HCI trace, while simulation grade changes left resistance stuck high.
    return deviceName.startsWith(QStringLiteral("AB500SMS-"), Qt::CaseInsensitive) ||
           deviceName.compare(QStringLiteral("AB500SMS"), Qt::CaseInsensitive) == 0;
}

void ftmsbike::stopBodytoneSlopePower() {
    if (!m_slopeControlEnabled)
        return;
    m_slopeControlEnabled = false;
    m_lastSlopeTargetPower = -1;
    m_slopePowerTimer.invalidate();
    requestPower = -1;
    requestResistance = -1;
    requestInclination = -100;
    lastRawRequestedInclinationValue = -100;
    lastPacketFromFTMS.clear();
}

void ftmsbike::changeInclination(double grade, double percentage) {
    bike::changeInclination(grade, percentage);
    if (usesSlopePowerForDevice(bluetoothDevice.name()) && m_slopeControlEnabled) {
        // The virtual bike already applies the configured grade gain/offset.
        // The shared bike model adds virtual gears exactly once.
        m_currentSlopePercent = grade;
        requestInclination = -100;
        updateSlopeTargetPower(true);
    }
}

resistance_t ftmsbike::resistanceFromPowerRequest(uint16_t power) {
    return _ergTable.resistanceFromPowerRequest(power, Cadence.value(), max_resistance);
}

bool ftmsbike::isMerachS29C(const QString &deviceName) {
    return deviceName.startsWith(QStringLiteral("MRK-S29C-"), Qt::CaseInsensitive);
}

QByteArray ftmsbike::encodeStandardResistanceLevel(resistance_t resistance) {
    // FTMS Set Target Resistance Level uses a 16-bit little-endian value in 0.1 units.
    const uint16_t scaled = static_cast<uint16_t>(resistance) * 10;
    QByteArray packet(3, '\0');
    packet[0] = static_cast<char>(FTMS_SET_TARGET_RESISTANCE_LEVEL);
    packet[1] = static_cast<char>(scaled & 0xFF);
    packet[2] = static_cast<char>((scaled >> 8) & 0xFF);
    return packet;
}

bool ftmsbike::uses16BitResistanceForDevice(const QString &deviceName) {
    // Apply the Matrix R30 XR FTMS control and 16-bit resistance workaround
    // to all MX-RB devices, regardless of their Bluetooth name suffix.
    return deviceName.startsWith(QStringLiteral("MX-RB "), Qt::CaseInsensitive);
}

bool ftmsbike::isMatchingFtmsControlResponse(const QBluetoothUuid &characteristicUuid,
                                              const QByteArray &response, uint8_t requestedOpcode) {
    return characteristicUuid == QBluetoothUuid((quint16)0x2AD9) && response.size() >= 3 &&
           (uint8_t)response.at(0) == FTMS_RESPONSE_CODE &&
           (uint8_t)response.at(1) == requestedOpcode;
}

bool ftmsbike::domyosKnobEnabled() const {
    QSettings settings;
    return domyosPhysicalResistanceGearsEnabled(bluetoothDevice.name(),
        settings.value(QZSettings::gears_from_bike, QZSettings::default_gears_from_bike).toBool());
}

bool ftmsbike::applyGearModifier() const {
    return !domyosKnobEnabled();
}

bool ftmsbike::replayResistanceOnGearChange() const {
    // The Toputure branch replays its saved (possibly negative) raw grade
    // level in update(), including raw -1 which is the base-class sentinel.
    return !toputureFitShowMode && !domyosKnobEnabled();
}

void ftmsbike::changeResistanceFromApp(resistance_t resistance) {
    if (toputureFitShowMode && autoResistance()) {
        // A new grade or resistance command ends the preceding software ERG.
        RequestedPower = 0;
        requestPower = -1;
        m_lastErgResistance = 0;
        m_pendingErgResistance = -1;
    }
    if (!domyosKnobEnabled()) {
        bike::changeResistanceFromApp(resistance);
        return;
    }
    if (autoResistance() && lastRequestedPower().value() > 0) {
        // A non-ERG application resistance request ends the previous power mode.
        RequestedPower = 0;
        requestPower = -1;
        m_lastErgResistance = 0;
        m_pendingErgResistance = -1;
        lastPhysicalGearAutomaticBaseValid = false;
    }
    domyosReceivingAppResistance = true;
    bike::changeResistanceFromApp(resistance);
    domyosReceivingAppResistance = false;
}

void ftmsbike::changeResistance(resistance_t resistance) {
    if (toputureFitShowMode) {
        // Preserve the shared grade/gear calculation, clamping only the final
        // motor target. Raw -1 is a legitimate downhill base in this mode.
        bike::changeResistance(resistance);
        if (autoResistance()) {
            toputureFitShowBase = resistance;
            toputureFitShowBaseValid = true;
            requestResistance = ToputureFitShow::clampLevel(requestResistance);
        }
        return;
    }
    bike::changeResistance(resistance);
    if (!domyosKnobEnabled() || !autoResistance() || requestResistance == -1)
        return;
    const resistance_t previousAppBase = lastPhysicalGearAutomaticBaseValid
        ? lastPhysicalGearAutomaticBase : -1;
    desiredPhysicalResistance = domyosResistanceIntentTarget(desiredPhysicalResistance,
        previousAppBase, requestResistance, domyosReceivingAppResistance);
    if (domyosReceivingAppResistance) {
        lastPhysicalGearAutomaticBase = requestResistance;
        lastPhysicalGearAutomaticBaseValid = true;
    }
    // Keep an absolute desired level separately; a deferred motor write must
    // never run through changeResistance or the gear modifiers again.
    domyosRejectedTarget = -1;
    requestResistance = -1;
    qDebug() << "Domyos resistance intent" << resistance << "app" << domyosReceivingAppResistance
             << "desired" << desiredPhysicalResistance;
}

void ftmsbike::observeDomyosPhysicalResistance(resistance_t nativeLevel, const QDateTime &now, bool enabled) {
    if (!enabled) {
        lastPhysicalGearResistance = -1;
        lastPhysicalGearTarget = -1;
        lastPhysicalGearAutomaticBase = -1;
        lastPhysicalGearAutomaticBaseValid = false;
        desiredPhysicalResistance = -1;
        recentPhysicalResistanceCommands.clear();
        lastPhysicalResistanceWrite = QDateTime();
        lastPhysicalGearOtherControlCommand = QDateTime();
        physicalGearChangePending = false;
        return;
    }

    // Ignore invalid levels without losing the last valid native baseline.
    if (nativeLevel < 1 || nativeLevel > 32)
        return;

    constexpr qint64 historyMs = 4000;
    const qint64 nowMs = now.toMSecsSinceEpoch();
    while (!recentPhysicalResistanceCommands.isEmpty() &&
           nowMs - recentPhysicalResistanceCommands.first().sentAtMs > historyMs)
        recentPhysicalResistanceCommands.removeFirst();

    const bool commandEcho = matchesRecentResistanceCommand(
        nativeLevel, recentPhysicalResistanceCommands, nowMs, historyMs);
    const qint64 sinceWrite = lastPhysicalResistanceWrite.isValid()
        ? lastPhysicalResistanceWrite.msecsTo(now) : -1;
    const qint64 sinceOther = lastPhysicalGearOtherControlCommand.isValid()
        ? lastPhysicalGearOtherControlCommand.msecsTo(now) : -1;
    const PhysicalResistanceGearLimits limits{1, 32, 5, 3000};
    resistance_t delta = 0;
    if (!commandEcho && !isPhysicalResistanceCommandSettling(sinceWrite, 2000) &&
        !(autoResistance() && lastRequestedPower().value() > 0) &&
        physicalResistanceGearDelta(lastPhysicalGearResistance, nativeLevel, sinceOther, limits, &delta)) {
        // A newer physical adjustment supersedes a rejected standalone target.
        domyosRejectedTarget = -1;
        qDebug() << "Domyos physical knob" << lastPhysicalGearResistance << nativeLevel << "delta" << delta;
        lastRawRequestedResistanceValue = -1;
        physicalGearChangePending = true;
        desiredPhysicalResistance = reanchorResistanceTarget(nativeLevel, desiredPhysicalResistance,
                                                             lastPhysicalGearTarget);
        lastPhysicalGearTarget = nativeLevel;
        QSettings settings;
        const double gain = settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble();
        const bool discreteGears = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool() ||
            settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
        setGears(gears() + applyFsIb50GearGain(delta, discreteGears || gain <= 0 ? 1.0 : gain));
    }
    lastPhysicalGearResistance = nativeLevel;
}

void ftmsbike::forceResistance(resistance_t requestResistance) {
    if (toputureFitShowMode) {
        if (autoResistance() && toputureFitShowSubscribed && toputureFitShowClock.isValid()) {
            const int level = ToputureFitShow::clampLevel(requestResistance);
            if (!toputureFitShowControl.request(level, toputureFitShowClock.elapsed()))
                emit debug(QStringLiteral("Toputure FitShow: ignoring target until fresh status arrives"));
        }
        return;
    }
    if (DOMYOS) {
        if (domyosRecoveringControl) {
            domyosRejectedTarget = qBound<resistance_t>(1, requestResistance, 32);
            return;
        }
        lastDomyosResistanceCommand = QDateTime::currentDateTime();
        lastDomyosRequestedResistance = requestResistance;
    }
    enableManualResistancePowerAdjustment(requestResistance);

    // This 0x04 FTMS format is currently enabled ONLY for the BI9200 with
    // gears_from_bike=true and resistance-level mode. Keep all other bikes'
    // original packets and write cadence intact.
    QSettings physicalGearSettings;
    if (resistance_lvl_mode &&
        physicalResistanceGearsEnabled(bluetoothDevice.name(),
            physicalGearSettings.value(QZSettings::gears_from_bike,
                                       QZSettings::default_gears_from_bike).toBool())) {
        const resistance_t targetLevel = qBound<resistance_t>(1, requestResistance, 32);
        if (!shouldWriteResistanceTarget(targetLevel, lastPhysicalGearTarget, lastPhysicalGearResistance)) {
            // A physical shift already at the desired target needs no replay.
            // Update the desired level so Zwift's next identical slope won't undo it.
            lastPhysicalGearTarget = targetLevel;
            return;
        }
        QByteArray packet = ftmsResistanceTargetPacket(targetLevel, 1, 32);
        if (!packet.isEmpty()) {
            qDebug() << "BI9200 resistance target" << targetLevel << packet.toHex(' ');
            writeCharacteristic(reinterpret_cast<uint8_t *>(packet.data()),
                                static_cast<uint8_t>(packet.size()),
                                QStringLiteral("forceResistance ") + QString::number(targetLevel));
        }
        return;
    }
    if (ZIPRO_RAVE) {
        // Always use FTMS simulation (0x11) on Zipro Rave, even for manual
        // resistance and ERG's power-to-resistance output. Keep resistance_lvl_mode
        // for QZ's virtual ERG handling and continuous cadence recalculation.
        if (requestResistance < 1)
            requestResistance = 1;
        if (max_resistance > 0 && requestResistance > max_resistance)
            requestResistance = max_resistance;

        // Empirical Zipro Rave map: FTMS simulation grade 0..15% -> resistance
        // 1,3,5,7,9,11,13,15,18,20,22,24,26,28,30,32.
        // Invert this monotonic map, interpolating between measured levels.
        // This mapping is specific to Rave; do not use the global bike gain/
        // offset or the auto-learned inclination table for it.
        static const uint8_t resistanceAtGrade[] = {
            1, 3, 5, 7, 9, 11, 13, 15, 18, 20, 22, 24, 26, 28, 30, 32
        };
        const double target = qBound(1.0, static_cast<double>(requestResistance), 32.0);
        double grade = 15.0;
        if (target <= resistanceAtGrade[0]) {
            grade = 0.0;
        } else {
            for (int g = 1; g <= 15; ++g) {
                if (target <= resistanceAtGrade[g]) {
                    const double lower = resistanceAtGrade[g - 1];
                    const double upper = resistanceAtGrade[g];
                    grade = (g - 1) + (target - lower) / (upper - lower);
                    break;
                }
            }
        }
        qDebug() << "Zipro Rave resistance to FTMS 0x11 grade:" << requestResistance << grade;
        forceInclination(grade);
        return;
    }

    if (MOK_FITNESS) {
        // The MOK Fitness S10 Ultra NAKs the FTMS control point (0x2AD9) for resistance changes.
        // Its own app changes resistance with a single write to 0xFFF2: AF 05 04 <level> AA.
        if (requestResistance < 0) {
            qDebug() << "Negative resistance detected:" << requestResistance << "using fallback value 1";
            requestResistance = 1;
        }
        if (max_resistance > 0 && requestResistance > max_resistance) {
            qDebug() << "Resistance" << requestResistance << "exceeds max_resistance" << max_resistance << "- clamping";
            requestResistance = max_resistance;
        }

        Resistance = requestResistance;

        if (gattMokFitnessService && gattWriteCharMokFitnessId.isValid()) {
            uint8_t write[] = {0xAF, 0x05, 0x04, (uint8_t)requestResistance, 0xAA};
            enqueueWrite(gattMokFitnessService, gattWriteCharMokFitnessId, write, sizeof(write),
                        QStringLiteral("forceResistance MOK ") + QString::number(requestResistance), false, false,
                        gattWriteCharMokFitnessId.properties() & QLowEnergyCharacteristic::WriteNoResponse);
        } else {
            qDebug() << QStringLiteral("MOK Fitness resistance characteristic (0xFFF2) not found");
        }
        return;
    }

    QSettings settings;
    bool ergModeNotSupported = (requestPower > 0 && !ergModeSupported);
    if (!settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool() &&
        resistance_lvl_mode == false && _3G_Cardio_RB == false && JFBK5_0 == false && WLT_BK == false) {

        uint8_t write[] = {FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS, 0x00, 0x00, 0x00, 0x00, 0x28, 0x19};

        double fr = (((double)requestResistance) * bikeResistanceGain) + ((double)bikeResistanceOffset);
        if(ergModeNotSupported) {
            if(requestResistance < 0) {
                qDebug() << "Negative resistance detected:" << requestResistance << "using fallback value 1";
                requestResistance = 1;
            }
            requestResistance = _inclinationResistanceTable.estimateInclination(requestResistance) * 10.0;
            qDebug() << "ergMode Not Supported so the resistance will be" << requestResistance;
        } else {
            requestResistance = fr;
        }    

        if(TITAN_7000)
            Resistance = requestResistance;

        write[3] = ((uint16_t)requestResistance * 10) & 0xFF;
        write[4] = ((uint16_t)requestResistance * 10) >> 8;

        writeCharacteristic(write, sizeof(write),
                            QStringLiteral("forceResistance ") + QString::number(requestResistance));
    } else {

        if(requestResistance < 0) {
            qDebug() << "Negative resistance detected:" << requestResistance << "using fallback value 1";
            requestResistance = 1;
        }

        // DrumFit accepts the 0x01xx FTMS range needed with higher offsets.
        // Clamp its encoded target separately below instead of using 32.
        if(max_resistance > 0 && requestResistance > max_resistance && !DRUMFIT) {
            qDebug() << "Resistance" << requestResistance << "exceeds max_resistance" << max_resistance << "- clamping";
            requestResistance = max_resistance;
        }

        if(SL010 || SPORT01 || TOPUTURE_TEB5 || FS_YK)
            Resistance = requestResistance;

        // TC-prefix bikes acknowledged short 0x04 <level> writes but only provided ~65 W at
        // QZ level 41, versus ~400 W at the console maximum. Try the standard FTMS
        // 16-bit, 0.1-unit payload without changing any other device's routing.
        if (TC_BIKE) {
            if (tcAck.blocked())
                return;
            requestResistance = qBound<resistance_t>(1, requestResistance, 41);
            QByteArray write = encodeStandardResistanceLevel(requestResistance);
            writeCharacteristic(reinterpret_cast<uint8_t *>(write.data()), write.size(),
                                QStringLiteral("forceResistance ") + QString::number(requestResistance), false, true);
        } else if(JFBK5_0 || DIRETO_XR || YPBM || FIT_BK || ZIPRO_RAVE || SPEEDRACEX || MRK_S28 || USDC_D700 || FS_YK || TUNTURI_E50_168 || VIFHTR ||
           INCONDI_S150I || FS_SB_RCR || HS_5000L || DRUMFIT ||
           uses16BitResistanceForDevice(bluetoothDevice.name()) || isMerachS29C(bluetoothDevice.name()) ||
           (settings.value(QZSettings::force_resistance_instead_inclination,
                           QZSettings::default_force_resistance_instead_inclination).toBool() &&
            settings.value(QZSettings::resistance_compatibility,
                           QZSettings::default_resistance_compatibility).toBool())) {
            if (uses16BitResistanceForDevice(bluetoothDevice.name()))
                matrixLastResistanceCommand = requestResistance;
            uint8_t write[] = {FTMS_SET_TARGET_RESISTANCE_LEVEL, 0x00, 0x00};
            uint16_t encodedResistance = static_cast<uint16_t>(requestResistance) * 10;
            // DrumFit appears to apply only the low byte to physical resistance.
            // 0x01F4 (50.0) still increases resistance, but 0x0226 (55.0)
            // wraps it down. Cap at 0x01FF, not 0x00FF, to preserve the
            // working 0x01xx range (physical maximum 25.5).
            if (DRUMFIT && encodedResistance > 0x01FF) {
                qDebug() << "DRUMFIT FTMS resistance exceeds 51.1, clamping" << requestResistance;
                encodedResistance = 0x01FF;
            }
            write[1] = encodedResistance & 0xFF;
            write[2] = encodedResistance >> 8;
            writeCharacteristic(write, sizeof(write),
                                QStringLiteral("forceResistance ") + QString::number(requestResistance));
        } else if (DYACO_BIKE) {
            const QList<QByteArray> packets = dyacoResistancePackets(requestResistance);
            for (QByteArray packet : packets)
                writeCharacteristic((uint8_t *)packet.data(), packet.size(),
                                    QStringLiteral("forceResistance ") + QString::number(requestResistance));
        } else {
            uint8_t write[] = {FTMS_SET_TARGET_RESISTANCE_LEVEL, 0x00};
            if(_3G_Cardio_RB || SL010 || MRK_S36C || WLT_BK || SOLE_B94)
                requestResistance = requestResistance * 10;
            write[1] = ((uint8_t)(requestResistance));
            writeCharacteristic(write, sizeof(write),
                                QStringLiteral("forceResistance ") + QString::number(requestResistance));
        }
    }
}

void ftmsbike::forceInclination(double requestInclination) {
    // These bikes are driven by resistance level only: the vendor app never sends simulation parameters
    if (DYACO_BIKE)
        return;

    if (toputureFitShowMode)
        return; // shared inclination-to-resistance conversion supplies the target
    if (FS_IB50) {
        lastFsIb50InclinationCommand = QDateTime::currentDateTime();
    }

    // FTMS SET_INDOOR_BIKE_SIMULATION_PARAMS command
    // Byte 0: OpCode
    // Byte 1-2: Wind Speed (sint16, 0.001 m/s)
    // Byte 3-4: Grade/Inclination (sint16, 0.01%)
    // Byte 5-6: Coefficient of Rolling Resistance (uint8, 0.0001)

    uint8_t write[] = {FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS, 0x00, 0x00, 0x00, 0x00, 0x28, 0x19};

    // Convert inclination to FTMS format (multiply by 100 for 0.01% units)
    int16_t inclination = (int16_t)(requestInclination * 100.0);

    // Pack Grade in bytes 3-4 as little-endian sint16
    write[3] = ((uint16_t)inclination) & 0xFF;
    write[4] = ((uint16_t)inclination) >> 8;

    writeCharacteristic(write, sizeof(write),
                        QStringLiteral("forceInclination ") + QString::number(requestInclination));
}

void ftmsbike::sendZwiftPlayInclination(double inclination) {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
    QByteArray message = lockscreen::zwift_hub_inclinationCommand(inclination);
#else
    QByteArray message;
#endif
#elif defined(Q_OS_ANDROID)
    QAndroidJniObject result = QAndroidJniObject::callStaticObjectMethod(
        "org/cagnulen/qdomyoszwift/ZwiftHubBike",
        "inclinationCommand",
        "(D)[B",
        inclination);

    if(!result.isValid()) {
        qDebug() << "inclinationCommand returned invalid value";
        return;
    }

    jbyteArray array = result.object<jbyteArray>();
    QAndroidJniEnvironment env;
    jbyte* bytes = env->GetByteArrayElements(array, nullptr);
    jsize length = env->GetArrayLength(array);

    QByteArray message((char*)bytes, length);

    env->ReleaseByteArrayElements(array, bytes, JNI_ABORT);
#else
    QByteArray message;
    qDebug() << "implement zwift hub protobuf!";
    return;
#endif
    writeCharacteristicZwiftPlay((uint8_t*)message.data(), message.length(), "gearInclination", false, false);
    gearInclinationSent = true;
}

QLowEnergyController::ControllerState ftmsbike::trainerControllerState() const {
    return m_control ? m_control->state() : QLowEnergyController::UnconnectedState;
}

bool ftmsbike::trainerControlPointAvailable() const {
    return gattWriteCharControlPointId.isValid();
}

void ftmsbike::update() {

    QSettings settings;
    const auto controllerState = trainerControllerState();

    if (controllerState == QLowEnergyController::UnconnectedState) {
        if (uses16BitResistanceForDevice(bluetoothDevice.name())) {
            matrixControlPointIndicationsReady = false;
            matrixControlGranted = false;
            matrixControlRequestPending = false;
            matrixNextControlAttempt = QDateTime();
            initDone = false;
        }
        emit disconnected();
        return;
    }

    if (initRequest) {
        zwiftPlayInit();

        // when we are emulating the zwift protocol, zwift doesn't senf the start simulation frames, so we have to send them
        if(settings.value(QZSettings::zwift_play_emulator, QZSettings::default_zwift_play_emulator).toBool())
            init();

        initRequest = false;
    } else if (bluetoothDevice.isValid() &&
               controllerState == QLowEnergyController::DiscoveredState //&&
                                                                           // gattCommunicationChannelService &&
                                                                           // gattWriteCharacteristic.isValid() &&
                                                                           // gattNotify1Characteristic.isValid() &&
               /*initDone*/) {
        if (TC_BIKE) {
            const QDateTime now = QDateTime::currentDateTime();
            const qint64 powerAge = m_rawWatt.lastChanged().msecsTo(now);
            const qint64 resistanceAge = Resistance.valueChanged().msecsTo(now);
            _ergTable.setCollectingEnabled(
                (tcAck.canLearn() || (native_resistance_received && !tcAck.waiting() && !tcAck.blocked())) &&
                tcPowerSampleValid && powerAge >= 0 && powerAge <= 2000 &&
                !isPaused() && Cadence.value() > 0 && m_watt.value() > 0 &&
                Resistance.value() >= 1 && Resistance.value() <= max_resistance &&
                resistanceAge >= 3000);
        }
        update_metrics(false, watts());

        // updating the treadmill console every second
        if (sec1Update++ == (500 / refresh->interval())) {
            sec1Update = 0;
            // updateDisplay(elapsed);
        }

        if (powerForced && !autoResistance()) {
            qDebug() << QStringLiteral("disabling resistance ") << QString::number(currentResistance().value());
            powerForced = false;
            requestPower = -1;
            init();
            forceResistance(rawResistanceForDevice(bluetoothDevice.name(), currentResistance().value()));
        }

        auto virtualBike = this->VirtualBike();
        const bool ftmsConnected = virtualBike && virtualBike->ftmsDeviceConnected();
        if (!ftmsConnected || !autoResistance())
            lastPacketFromFTMS.clear();
        bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();

        const bool bodytone = usesSlopePowerForDevice(bluetoothDevice.name());
        if (bodytone && m_slopeControlEnabled &&
            (!autoResistance() || (virtualBike && !virtualBike->ftmsDeviceConnected()))) {
            stopBodytoneSlopePower();
        }
        const bool bodytoneSlope = bodytone && m_slopeControlEnabled;
        if (bodytoneSlope) {
            // Do not let slope-derived resistance requests (or gear-only writes)
            // compete with the native target-power controller.
            requestResistance = -1;
            requestInclination = -100;
            if (gattFTMSService && gattWriteCharControlPointId.isValid() &&
                gattFTMSService->state() == QLowEnergyService::ServiceDiscovered &&
                !isWriting && writeQueue.isEmpty()) {
                updateSlopeTargetPower();
            }
        }

        if (toputureFitShowMode) {
            const bool appConnected = virtualBike && virtualBike->ftmsDeviceConnected();
            if (!autoResistance() || requestStop != -1 ||
                (toputureFitShowAppConnected && !appConnected))
                cancelToputureFitShowRequests();
            toputureFitShowAppConnected = appConnected;
        }

        const bool gearChanged = !R200_nativeGearObserved && lastGearValue != gears();
        if (toputureFitShowMode && gearChanged && lastGearValue != -1 &&
            autoResistance() && requestResistance == -1 && toputureFitShowBaseValid &&
            lastRequestedPower().value() <= 0) {
            changeResistance(toputureFitShowBase);
        }
        const bool physicalGearOption = settings.value(QZSettings::gears_from_bike,
                                                       QZSettings::default_gears_from_bike).toBool();
        const bool domyosKnob = domyosPhysicalResistanceGearsEnabled(bluetoothDevice.name(), physicalGearOption);
        const bool physicalGearFeatureEnabled = physicalResistanceGearsEnabled(
            bluetoothDevice.name(), physicalGearOption) || domyosKnob;
        const bool replayGearChange =
            shouldReplayPhysicalGearChange(physicalGearFeatureEnabled, physicalGearChangePending);
        // Only the BI9200 and Domyos knob profile with physical-gear opt-in
        // and an active FTMS route use relative grade control. Other models
        // and opt-out sessions keep their legacy behavior.
        const bool relativePhysicalGearControl = shouldUseRelativeResistanceControl(
            physicalGearFeatureEnabled && !domyosKnob, resistance_lvl_mode, autoResistance(),
            virtualBike && virtualBike->ftmsDeviceConnected(), requestPower);
        if (domyosKnob) {
            const bool appConnected = virtualBike && virtualBike->ftmsDeviceConnected();
            if (domyosAppSessionConnected && !appConnected) {
                lastPhysicalGearAutomaticBaseValid = false;
                if (lastRequestedPower().value() > 0) {
                    RequestedPower = 0;
                    requestPower = -1;
                    m_lastErgResistance = 0;
                    m_pendingErgResistance = -1;
                    desiredPhysicalResistance = -1;
                }
            }
            domyosAppSessionConnected = appConnected;
        } else {
            domyosGearBaselineValid = false;
            domyosAppSessionConnected = false;
        }
        // The Domyos firmware can revoke FTMS permission while still streaming
        // telemetry. Preserve the newest requests and wait for an explicit
        // Request Control success before sending another resistance command.
        if (domyosRecoveringControl) {
            if (!domyosKnob) {
                domyosRecoveringControl = false;
                domyosRecoveryRequestAt = QDateTime();
                domyosRejectedTarget = -1;
            } else {
                const QDateTime now = QDateTime::currentDateTime();
                if (now >= domyosResistanceRetryAfter && !isWriting && writeQueue.isEmpty() &&
                    (!domyosRecoveryRequestAt.isValid() || domyosRecoveryRequestAt.msecsTo(now) >= 3000)) {
                    uint8_t control[] = {FTMS_REQUEST_CONTROL};
                    if (writeCharacteristic(control, sizeof(control), "Domyos recover requestControl", false, true))
                        domyosRecoveryRequestAt = now;
                }
                return;
            }
        }
        if (domyosKnob) {
            if (!autoResistance()) {
                desiredPhysicalResistance = -1;
                lastPhysicalGearAutomaticBaseValid = false;
                domyosRejectedTarget = -1;
            } else {
                // A physical shift already moved the motor. Only software shifts
                // need a new target, in native levels rather than display units.
                if (gearChanged && replayGearChange && domyosGearBaselineValid && lastRequestedPower().value() <= 0) {
                    const double gain = settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble();
                    const bool discreteGears = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool() ||
                        settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
                    const int steps = domyosNativeGearSteps(lastGearValue, gears(), discreteGears ? 1.0 : gain);
                    const resistance_t anchor = desiredPhysicalResistance >= 1 ? desiredPhysicalResistance : lastPhysicalGearResistance;
                    if (anchor >= 1)
                        desiredPhysicalResistance = qBound<int>(1, anchor + steps, 32);
                    domyosRejectedTarget = -1;
                }
                if (desiredPhysicalResistance < 1 && domyosRejectedTarget >= 1)
                    desiredPhysicalResistance = domyosRejectedTarget;
                domyosRejectedTarget = -1;
                const QDateTime now = QDateTime::currentDateTime();
                const qint64 sinceWrite = lastPhysicalResistanceWrite.isValid()
                    ? lastPhysicalResistanceWrite.msecsTo(now) : 4000;
                if (desiredPhysicalResistance >= 1 && lastPhysicalGearResistance >= 1 &&
                    now >= domyosResistanceRetryAfter && lastDomyosResistanceCommand.msecsTo(now) >= 1500 &&
                    !isWriting && writeQueue.isEmpty()) {
                    const resistance_t anchor = lastPhysicalGearTarget >= 1 && sinceWrite < 4000
                        ? lastPhysicalGearTarget : lastPhysicalGearResistance;
                    const resistance_t next = limitedResistanceTarget(anchor, desiredPhysicalResistance, 2);
                    if (next != lastPhysicalGearResistance && (next != lastPhysicalGearTarget || sinceWrite >= 4000)) {
                        init();
                        forceResistance(next);
                    }
                }
            }
            requestResistance = -1;
        } else if (relativePhysicalGearControl) {
            if (desiredPhysicalResistance < 1) {
                desiredPhysicalResistance = lastPhysicalGearResistance >= 1
                    ? lastPhysicalGearResistance
                    : static_cast<resistance_t>(qBound<int>(1, requestResistance, 32));
            }
            if (requestResistance != -1) {
                // lastRawRequestedResistanceValue is the Zwift-derived grade
                // resistance BEFORE bike::changeResistance adds QZ's gear.
                // It stays independent of native physical changes and does not
                // amplify an FTMS echo into the next Zwift command.
                const resistance_t rawGradeBase = lastRawRequestedResistanceValue >= 0
                    ? lastRawRequestedResistanceValue
                    : (lastPhysicalGearAutomaticBaseValid ? lastPhysicalGearAutomaticBase
                       : static_cast<resistance_t>(requestResistance - gearsModifier()));
                if (lastPhysicalGearAutomaticBaseValid &&
                    rawGradeBase != lastPhysicalGearAutomaticBase) {
                    const resistance_t previousDesired = desiredPhysicalResistance;
                    desiredPhysicalResistance = relativeResistanceTarget(
                        desiredPhysicalResistance, lastPhysicalGearAutomaticBase, rawGradeBase);
                    qDebug() << "BI9200 relative grade" << lastPhysicalGearAutomaticBase
                             << rawGradeBase << "desired" << previousDesired
                             << desiredPhysicalResistance;
                }
                lastPhysicalGearAutomaticBase = rawGradeBase;
                lastPhysicalGearAutomaticBaseValid = true;
            }
            if (gearChanged && replayGearChange && lastGearValue >= 0) {
                const resistance_t uiShift = static_cast<resistance_t>(qRound(gears() - lastGearValue));
                desiredPhysicalResistance = static_cast<resistance_t>(
                    qBound<int>(1, desiredPhysicalResistance + uiShift, 32));
                qDebug() << "BI9200 UI gear" << uiShift
                         << "desired" << desiredPhysicalResistance;
            }
            // A maximum two-level move once per 1200ms avoids an abrupt jump
            // after a new slope while retaining a cumulative grade target.
            const QDateTime now = QDateTime::currentDateTime();
            const qint64 sinceWrite = lastPhysicalResistanceWrite.isValid()
                ? lastPhysicalResistanceWrite.msecsTo(now) : 1200;
            // Preserve the Domyos control-point rate limit and error backoff.
            const bool domyosWriteReady = !domyosKnob ||
                (now >= domyosResistanceRetryAfter && lastDomyosResistanceCommand.msecsTo(now) >= 1500);
            if (desiredPhysicalResistance >= 1 && sinceWrite >= 1200 && domyosWriteReady) {
                const resistance_t anchor = lastPhysicalGearTarget >= 1 && sinceWrite < 4000
                    ? lastPhysicalGearTarget
                    : (lastPhysicalGearResistance >= 1 ? lastPhysicalGearResistance
                       : lastPhysicalGearTarget);
                const resistance_t nextTarget = limitedResistanceTarget(
                    anchor, desiredPhysicalResistance, 2);
                if (shouldWriteResistanceTarget(nextTarget, lastPhysicalGearTarget,
                                                lastPhysicalGearResistance)) {
                    qDebug() << "BI9200 ramped target" << anchor
                             << "desired" << desiredPhysicalResistance
                             << "next" << nextTarget;
                    init();
                    forceResistance(nextTarget);
                }
            }
            requestResistance = -1;
        } else {
            if (physicalGearFeatureEnabled) {
                // A new Zwift session starts from the bike's CURRENT native
                // level; it must not inherit an old workout's grade offset.
                desiredPhysicalResistance = -1;
                lastPhysicalGearAutomaticBaseValid = false;
            }

        // A new Matrix XR connection must not turn the initial gear change
        // (-1 -> 0) into an unsolicited resistance command before 2AD9 is ready.
        if (!bodytoneSlope && (requestResistance != -1 ||
            (gearChanged && !toputureFitShowMode && replayGearChange && (!FS_IB50 || !fsIb50PhysicalGearChangePending) &&
             !uses16BitResistanceForDevice(bluetoothDevice.name())))) {
            bool deferResistanceRequest = false;
            if (requestResistance > 100) {
                requestResistance = 100;
            } // TODO, use the bluetooth value
            else if (requestResistance == 0) {
                requestResistance = 1;
            }

            double gearMultiplier = 5;
            // bike::changeResistance() already includes gearsModifier() when
            // the custom resistance/watt table is enabled.
            // Do not apply it a second time in this FTMS path.
            if (toputureFitShowMode || R200_nativeGearObserved || cscbike::useCustomResistancePowerTable())
                gearMultiplier = 0;
            else if (REEBOK || TUNTURI_E50_168)
                gearMultiplier = 1;
            const resistance_t additionalGearResistance =
                settings.value(QZSettings::gears_custom_table_enabled,
                               QZSettings::default_gears_custom_table_enabled).toBool()
                    ? 0 : static_cast<resistance_t>(gearsModifier() * gearMultiplier);
            // bike::changeResistance() already included the gear modifier.
            // Preserve the latest Zwift grade's base so that on-screen QZ
            // gear-only changes use the same scale instead of a second *5.
            const bool physicalGearResistanceMode = physicalGearFeatureEnabled && resistance_lvl_mode;
            if (physicalGearResistanceMode && requestResistance != -1) {
                lastPhysicalGearAutomaticBase =
                    requestResistance - static_cast<resistance_t>(applyGearModifier() ? gearsModifier() : 0);
            } else if (physicalGearResistanceMode && (!virtualBike || !virtualBike->ftmsDeviceConnected())) {
                lastPhysicalGearAutomaticBase = -1;
            }
            resistance_t rR = effectiveRequestedResistance(
                requestResistance, additionalGearResistance,
                physicalGearResistanceMode && requestResistance != -1);
            if (physicalGearResistanceMode && requestResistance == -1 &&
                lastPhysicalGearAutomaticBase >= 0 && virtualBike && virtualBike->ftmsDeviceConnected()) {
                rR = lastPhysicalGearAutomaticBase +
                     static_cast<resistance_t>(applyGearModifier() ? gearsModifier() : 0);
            }

            if (toputureFitShowMode || rR != currentResistance().value() || lastGearValue != gears()) {
                bool ergModeNotSupported = (requestPower > 0 && !ergModeSupported);
                qDebug() << QStringLiteral("writing resistance ") << requestResistance << ergModeNotSupported << requestPower << resistance_lvl_mode;
                // if the FTMS is connected, the ftmsCharacteristicChanged event will do all the stuff because it's a
                // FTMS bike. This condition handles the peloton requests
                if (((virtualBike && !virtualBike->ftmsDeviceConnected()) || !virtualBike || resistance_lvl_mode || ergModeNotSupported) &&
                    (requestPower == 0 || requestPower == -1 || resistance_lvl_mode || ergModeNotSupported)) {
                    if (DOMYOS) {
                        QDateTime now = QDateTime::currentDateTime();
                        const qint64 sinceLastDomyosResistance = lastDomyosResistanceCommand.msecsTo(now);
                        if (now < domyosResistanceRetryAfter) {
                            qDebug() << "Deferring DOMYOS resistance write due to control-point backoff"
                                     << "requested:" << rR
                                     << "retryAfterMs:" << now.msecsTo(domyosResistanceRetryAfter);
                            deferResistanceRequest = true;
                        } else if (sinceLastDomyosResistance >= 0 && sinceLastDomyosResistance < 1500) {
                            qDebug() << "Deferring DOMYOS resistance write due to rate limit"
                                     << "requested:" << rR
                                     << "elapsedMs:" << sinceLastDomyosResistance;
                            deferResistanceRequest = true;
                        }
                    }                    

                    if (uses16BitResistanceForDevice(bluetoothDevice.name()) && !matrixControlGranted) {
                        init();
                        deferResistanceRequest = true;
                    } else if (deferResistanceRequest) {
                        requestResistance = rR;
                    } else {
                        init();
                        forceResistance(rR);
                    }
                }
            }
            if (!deferResistanceRequest) {
                requestResistance = -1;
            }
        }
        
        } // Opted-in physical gear relative controller

        // Standalone GPX/training-program grade and software gear changes.
        bool inclinationSent = false;
        double standaloneGrade = 0.0;
        const auto standaloneAction = standaloneInclinationForUpdate(
            virtualBike && virtualBike->ftmsDeviceConnected(), bodytoneSlope, replayGearChange, standaloneGrade);
        if (standaloneAction != StandaloneInclinationAction::None) {
            if (standaloneAction == StandaloneInclinationAction::NewRequest)
                emit debug(QStringLiteral("writing inclination ") + QString::number(requestInclination));
            forceInclination(standaloneGrade);
            inclinationSent = true;
            if (standaloneAction == StandaloneInclinationAction::NewRequest)
                requestInclination = -100;
        }

        const QByteArray gearReplay = pendingSimulationGearReplay(
            ftmsConnected, replayGearChange && !domyosKnob && !bodytoneSlope,
            zwiftPlayService && gears_zwift_ratio);
        if (!gearReplay.isEmpty()) {
            qDebug() << "injecting fake ftms frame in order to send the new gear value ASAP" << gearReplay.toHex(' ');
            ftmsCharacteristicChanged(QLowEnergyCharacteristic(), gearReplay);
        }

        if(!toputureFitShowMode && zwiftPlayService && gears_zwift_ratio && lastGearValue != gears()) {
            // Workaround: gear commands don't work until an inclination command has been sent first
            if (!gearInclinationSent) {
                qDebug() << "Sending neutral initial inclination command before first gear command";
                sendZwiftPlayInclination(0.0);
            }

            QSettings settings;
            wheelCircumference::GearTable table;
            wheelCircumference::GearTable::GearInfo g = table.getGear((int)gears());
            double original_ratio = ((double)settings.value(QZSettings::gear_crankset_size, QZSettings::default_gear_crankset_size).toDouble()) /
            ((double)settings.value(QZSettings::gear_cog_size, QZSettings::default_gear_cog_size).toDouble());

            double current_ratio = ((double)g.crankset / (double)g.rearCog);

            uint32_t gear_value = static_cast<uint32_t>(10000.0 * (current_ratio/original_ratio) * (42.0/14.0));

            qDebug() << "zwift hub gear current ratio" << current_ratio << g.crankset << g.rearCog << "gear_value" << gear_value << "original_ratio" << original_ratio;

#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
            QByteArray proto = lockscreen::zwift_hub_setGearsCommand(gear_value);
#else
            QByteArray proto;
#endif
#elif defined Q_OS_ANDROID
            QAndroidJniObject result = QAndroidJniObject::callStaticObjectMethod(
                "org/cagnulen/qdomyoszwift/ZwiftHubBike",
                "setGearCommand",
                "(I)[B",
                gear_value);

            if (!result.isValid()) {
                qDebug() << "setGearCommand returned invalid value";
                return;
            }

            jbyteArray array = result.object<jbyteArray>();
            QAndroidJniEnvironment env;
            jbyte* bytes = env->GetByteArrayElements(array, nullptr);
            jsize length = env->GetArrayLength(array);

            QByteArray proto((char*)bytes, length);

            env->ReleaseByteArrayElements(array, bytes, JNI_ABORT);
#else
            QByteArray proto;
            qDebug() << "ERROR: gear message not handled!";
            return;
#endif
            writeCharacteristicZwiftPlay((uint8_t*)proto.data(), proto.length(), "gear", false, true);

            uint8_t gearApply[] = {0x00, 0x08, 0x88, 0x04};
            writeCharacteristicZwiftPlay(gearApply, sizeof(gearApply), "gearApply", false, true);
        }

        lastGearValue = gears();
        if (domyosKnob)
            domyosGearBaselineValid = true;
        // Clear after processing one update; on-screen QZ shifts and future
        // Zwift grade commands must retain their regular behavior.
        physicalGearChangePending = false;
        if (!FS_IB50 || inclinationSent) {
            fsIb50PhysicalGearChangePending = false;
        }

        // Power request routing logic:
        // 1. No virtualBike: route directly to bike
        // 2. VirtualBike not connected to FTMS: route directly to bike  
        // 3. ZwiftPlay with gear ratio: route directly to bike
        // 4. ErgMode supported + power sensor: use delta power system (bypass FTMS routing)
        bool power_sensor = !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                                .toString()
                                .startsWith(QStringLiteral("Disabled"));
        if (bodytoneSlope) {
            if (requestPower != -1 && gattFTMSService && gattWriteCharControlPointId.isValid() &&
                gattFTMSService->state() == QLowEnergyService::ServiceDiscovered &&
                !isWriting && writeQueue.isEmpty()) {
                init();
                forcePower(requestPower);
                requestPower = -1;
            }
        } else if (requestPower != -1 && (!virtualBike || !virtualBike->ftmsDeviceConnected() || (zwiftPlayService != nullptr && gears_zwift_ratio) || (ergModeSupported && power_sensor))) {
            qDebug() << QStringLiteral("writing power") << requestPower;
            init();
            forcePower(requestPower);
            requestPower = -1;
        }
        // Continuous ERG for resistance-level bikes:
        // Re-evaluate resistance when cadence changes to maintain target power.
        // Without this, resistance is only set once when Zwift sends a new power target,
        // and cadence changes don't trigger resistance adjustment.
        if (resistance_lvl_mode && !ergModeSupported && !isManualResistanceBike() &&
            lastRequestedPower().value() > 0 && autoResistance()) {
            resistance_t newR = resistanceFromPowerRequest(
                (uint16_t)lastRequestedPower().value());
            if (newR > 0 && newR != m_lastErgResistance) {
                // Debounce: only commit a resistance change once the new value has been
                // requested consistently for ERG_RESISTANCE_DEBOUNCE_MS. Cadence noise right
                // at a lookup-table boundary can otherwise flip newR back and forth every
                // update() cycle even after quantizing the cadence (see resistanceFromPowerRequest).
                const int ERG_RESISTANCE_DEBOUNCE_MS = 2000;
                if (newR != m_pendingErgResistance) {
                    m_pendingErgResistance = newR;
                    m_pendingErgResistanceTime = QDateTime::currentDateTime();
                } else if (m_pendingErgResistanceTime.msecsTo(QDateTime::currentDateTime()) >=
                           ERG_RESISTANCE_DEBOUNCE_MS) {
                    // ERG death spiral protection: below 50 RPM, only allow resistance decreases
                    if (Cadence.value() > 0 && Cadence.value() < 50 && newR > m_lastErgResistance) {
                        qDebug() << "ERG death spiral protection: cadence" << Cadence.value()
                                 << "< 50, blocking resistance increase"
                                 << m_lastErgResistance << "->" << newR;
                    } else {
                        qDebug() << "continuous ERG: cadence" << Cadence.value()
                                 << "target" << lastRequestedPower().value()
                                 << "resistance" << m_lastErgResistance << "->" << newR;
                        if (domyosKnob)
                            changeResistance(newR);
                        else
                            forceResistance(newR);
                        m_lastErgResistance = newR;
                    }
                }
            } else {
                m_pendingErgResistance = -1;
            }
        }

        if (toputureFitShowMode)
            updateToputureFitShow();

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

            QSettings settings;
            if (settings.value(QZSettings::ss2k_peloton, QZSettings::default_ss2k_peloton).toBool()) {
                uint8_t write[] = {FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS, 0x00, 0x00, 0x00, 0x00, 0x28, 0x19};

                writeCharacteristic(write, sizeof(write), QStringLiteral("init SS2K"));
            }
        }
    }
}

void ftmsbike::cancelToputureFitShowRequests() {
    toputureFitShowControl.cancel();
    toputureFitShowBaseValid = false;
    requestResistance = -1;
    requestInclination = -100;
    requestPower = -1;
    RequestedPower = 0;
    lastRawRequestedResistanceValue = -1;
    lastRawRequestedInclinationValue = -100;
    lastPacketFromFTMS.clear();
    m_lastErgResistance = 0;
    m_pendingErgResistance = -1;
}

void ftmsbike::resetToputureFitShow() {
    cancelToputureFitShowRequests();
    toputureFitShowControl.reset();
    toputureFitShowClock.start();
    toputureFitShowSubscribed = false;
    toputureFitShowService = nullptr;
    toputureFitShowWrite = QLowEnergyCharacteristic();
    toputureFitShowNotify = QLowEnergyCharacteristic();
    toputureFitShowStatusSeen = false;
    toputureFitShowAppConnected = false;
}

void ftmsbike::updateToputureFitShow() {
    if (!toputureFitShowSubscribed || !toputureFitShowService ||
        !toputureFitShowWrite.isValid() ||
        toputureFitShowService->state() != QLowEnergyService::ServiceDiscovered)
        return;

    const qint64 now = toputureFitShowClock.elapsed();
    if (toputureFitShowStatusSeen && !toputureFitShowControl.fresh(now)) {
        // Do not integrate stale speed/power or send a stale target after the
        // proprietary stream has stopped. External sensors keep ownership.
        cancelToputureFitShowRequests();
        toputureFitShowStatusSeen = false;
        QSettings settings;
        const bool noExternalPower = settings.value(QZSettings::power_sensor_name,
            QZSettings::default_power_sensor_name).toString().startsWith(QStringLiteral("Disabled"));
        if (noExternalPower) {
            m_watt = 0;
            if (settings.value(QZSettings::cadence_sensor_name,
                QZSettings::default_cadence_sensor_name).toString().startsWith(QStringLiteral("Disabled")))
                Cadence = 0;
        }
        Speed = 0;
        emit debug(QStringLiteral("Toputure FitShow status timed out"));
    }

    const int previousFailed = toputureFitShowControl.failedLevel();
    const auto frame = toputureFitShowControl.tick(now, autoResistance());
    if (toputureFitShowControl.failedLevel() && toputureFitShowControl.failedLevel() != previousFailed)
        emit debug(QStringLiteral("Toputure FitShow target not confirmed: %1")
                       .arg(toputureFitShowControl.failedLevel()));
    if (frame.size) {
        const QByteArray bytes(reinterpret_cast<const char *>(frame.bytes.data()), int(frame.size));
        toputureFitShowService->writeCharacteristic(toputureFitShowWrite, bytes,
                                                   QLowEnergyService::WriteWithoutResponse);
        if (frame.size == 7)
            emit debug(QStringLiteral("Toputure FitShow resistance >> ") + bytes.toHex(' '));
    }
}

void ftmsbike::processToputureFitShow(const QByteArray &frame) {
    if (!toputureFitShowSubscribed || !toputureFitShowClock.isValid())
        return;
    const auto *data = reinterpret_cast<const uint8_t *>(frame.constData());
    if (ToputureFitShow::isResistanceAck(data, std::size_t(frame.size()))) {
        toputureFitShowControl.ack();
        return;
    }
    ToputureFitShow::Status status;
    if (!ToputureFitShow::parseStatus(data, std::size_t(frame.size()), status))
        return;

    toputureFitShowStatusSeen = true;
    toputureFitShowControl.observe(status.resistance, toputureFitShowClock.elapsed());
    Resistance = status.resistance;
    native_resistance_received = true;

    // Normalize only this validated proprietary status to the existing
    // indoor-bike-data parser: speed, cadence, measured resistance, watts.
    // Reuse its distance, power formula, sensor selection and crank metrics.
    QByteArray indoorBikeData = QByteArray::fromHex("6400");
    const auto append16 = [&indoorBikeData](uint16_t value) {
        indoorBikeData.append(char(value & 0xff));
        indoorBikeData.append(char(value >> 8));
    };
    append16(status.speedHundredths);
    append16(uint16_t(status.cadence) * 2);
    append16(status.resistance);
    append16(uint16_t((uint32_t(status.powerTenths) + 5) / 10));
    processCharacteristic(QBluetoothUuid((quint16)0x2ad2), indoorBikeData);
}

void ftmsbike::serviceDiscovered(const QBluetoothUuid &gatt) {
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString());
}

bool ftmsbike::shouldUseCalculatedResistanceFallback(const QDateTime &now) {
    if (native_resistance_received) {
        return false;
    }

    if (!calculatedResistanceFallbackSince.isValid()) {
        calculatedResistanceFallbackSince = now;
        return false;
    }

    // Some FTMS bikes send native resistance on a later packet than cadence/power.
    // Wait briefly before promoting the calculated Peloton value into Resistance.
    return calculatedResistanceFallbackSince.msecsTo(now) >= 3000;
}

void ftmsbike::characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    handleNotification(characteristic.uuid(), newValue,
                       toputureFitShowService && sender() == toputureFitShowService);
}

// Keep the transport gate ahead of queue completion and metric integration.
// Normalized vendor status goes straight to processCharacteristic, not back here.
void ftmsbike::handleNotification(const QBluetoothUuid &uuid, const QByteArray &newValue, bool fromVendorService) {
    if (toputureFitShowMode) {
        if (fromVendorService && uuid == QBluetoothUuid((quint16)0xfff1)) {
            processToputureFitShow(newValue);
            return;
        }
        // FFF1 is the authoritative cadence/speed/level source in this mode.
        // Mixing the two transports double-counts distance and overwrites watts.
        if (uuid == QBluetoothUuid((quint16)0x2ad2) ||
            uuid == QBluetoothUuid((quint16)0x2ace))
            return;
    }
    if (TC_BIKE && sender() == gattFTMSService &&
        isMatchingFtmsControlResponse(uuid, newValue, FTMS_SET_TARGET_RESISTANCE_LEVEL)) {
        if (tcAck.blocked()) {
            tcAck.finish(false); // Drain only. Do not complete a subsequent unrelated write.
            return;
        }
        if (tcAck.waiting() && isWriting && currentWriteWaitingForResponse && sender() == currentWriteService) {
            const int accepted = tcAck.finish((uint8_t)newValue.at(2) == FTMS_SUCCESS);
            if (accepted > 0 && !native_resistance_received) {
                Resistance = accepted;
                emit resistanceRead(Resistance.value());
            }
        }
    }
    if (isWriting && currentWriteWaitingForResponse && sender() == currentWriteService) {
        // Only an ACK for the queued opcode can advance the Matrix control-point
        // queue. Unrelated notifications, or late ACKs, must not release it.
        const bool domyosRecoveryAck = domyosRecoveringControl && writeBuffer && !writeBuffer->isEmpty() &&
            static_cast<uint8_t>(writeBuffer->at(0)) == FTMS_REQUEST_CONTROL;
        if ((!tcAck.waiting() && !uses16BitResistanceForDevice(bluetoothDevice.name()) && !domyosRecoveryAck) ||
            (writeBuffer && !writeBuffer->isEmpty() &&
             isMatchingFtmsControlResponse(uuid, newValue,
                                           (uint8_t)writeBuffer->at(0)))) {
            completeCurrentWrite();
        }
    }

    processCharacteristic(uuid, newValue);
}

void ftmsbike::processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &newValue) {
    QDateTime now = QDateTime::currentDateTime();
    // qDebug() << "characteristicChanged" << uuid << newValue << newValue.length();
    QSettings settings;
    bool disable_hr_frommachinery =
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool();
    double heart = 0; // the heart rate in this notification, set at the end of the function
    bool watt_ignore_builtin =
        settings.value(QZSettings::watt_ignore_builtin, QZSettings::default_watt_ignore_builtin).toBool();
    bool externalCadenceSensorEnabled =
        !settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
             .toString()
             .startsWith(QStringLiteral("Disabled"));
    bool externalPowerSensorEnabled =
        !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
             .toString()
             .startsWith(QStringLiteral("Disabled"));
    bool useMachineCadence = !externalCadenceSensorEnabled && !externalPowerSensorEnabled;

    qDebug() << uuid << newValue.length() << QStringLiteral(" << ") << newValue.toHex(' ');

    lastPacket = newValue;

    if (FS_IB50 && uuid == fsIb50Fff1Uuid) {
        resistance_t fsIb50Resistance = 0;
        if (!parseFsIb50Resistance(newValue, &fsIb50Resistance)) {
            qDebug() << QStringLiteral("FS-IB50 unexpected FFF1 packet") << newValue.size() << newValue.toHex(' ');
            return;
        }

        const qint64 msecsSinceInclinationCommand =
            lastFsIb50InclinationCommand.isValid() ? lastFsIb50InclinationCommand.msecsTo(now) : -1;
        const qint64 msecsSinceInclinationMetricChange =
            currentInclination().lastChanged().isValid() ? currentInclination().lastChanged().msecsTo(now) : -1;
        resistance_t gearDelta = 0;
        if (fsIb50ResistanceGearDelta(lastFsIb50Resistance, fsIb50Resistance, msecsSinceInclinationCommand,
                                      msecsSinceInclinationMetricChange, &gearDelta)) {
            qDebug() << QStringLiteral("FS-IB50 physical gear change") << lastFsIb50Resistance << fsIb50Resistance
                     << "delta" << gearDelta << "since inclination" << msecsSinceInclinationCommand;
            lastRawRequestedResistanceValue = -1;
            fsIb50PhysicalGearChangePending = true;
            const double gearsGain =
                settings.value(QZSettings::gears_gain, QZSettings::default_gears_gain).toDouble();
            const double scaledGearDelta = applyFsIb50GearGain(gearDelta, gearsGain);
            qDebug() << QStringLiteral("FS-IB50 scaled physical gear change") << scaledGearDelta
                     << "gain" << gearsGain;
            setGears(gears() + scaledGearDelta);
        }
        lastFsIb50Resistance = fsIb50Resistance;
        resistance_received = true;
        native_resistance_received = true;
        calculatedResistanceFallbackSince = QDateTime();
        Resistance = fsIb50Resistance;
        emit resistanceRead(Resistance.value());
        emit debug(QStringLiteral("Current Resistance (FS-IB50 FFF1): ") + QString::number(Resistance.value()));
        return;
    }

    if (DU30_bike && uuid == fsIb50Fff1Uuid && newValue.length() >= 14) {
        resistance_received = true;
        native_resistance_received = true;
        calculatedResistanceFallbackSince = QDateTime();
        Resistance = (double)(newValue.at(5));
        emit resistanceRead(Resistance.value());
        emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
        return;
    }

    if (uuid == QBluetoothUuid((quint16)0x2A19) && !D2RIDE) { // Battery Service
        if(newValue.length() > 0) {
            uint8_t b = (uint8_t)newValue.at(0);
            if(b != battery_level)
                if(homeform::singleton())
                    homeform::singleton()->setToastRequested(QObject::tr("%1 Battery Level %2 %").arg(bluetoothDevice.name(), QString::number(b)));
            battery_level = b;
        }
        return;
    }

    if (uuid == QBluetoothUuid((quint16)0x2AD9) && newValue.length() >= 3) {
        const uint8_t responseCode = (uint8_t)newValue.at(0);
        const uint8_t requestCode = (uint8_t)newValue.at(1);
        const uint8_t resultCode = (uint8_t)newValue.at(2);

        if (uses16BitResistanceForDevice(bluetoothDevice.name()) && responseCode == FTMS_RESPONSE_CODE) {
            if (requestCode == FTMS_REQUEST_CONTROL) {
                matrixControlRequestPending = false;
                matrixControlGranted = (resultCode == FTMS_SUCCESS);
                initDone = matrixControlGranted;
                if (!matrixControlGranted)
                    matrixNextControlAttempt = now.addMSecs(1500);
                else
                    matrixNextControlAttempt = QDateTime();
                qDebug() << "Matrix R30 XR Request Control result:" << resultCode
                         << "granted:" << matrixControlGranted;
            } else if (requestCode == FTMS_SET_TARGET_RESISTANCE_LEVEL &&
                       resultCode == FTMS_CONTROL_NOT_PERMITTED) {
                matrixControlGranted = false;
                matrixControlRequestPending = false;
                initDone = false;
                matrixNextControlAttempt = now.addMSecs(1500);
                // Retry the last requested target only after control is regained.
                if (matrixLastResistanceCommand >= 1)
                    requestResistance = matrixLastResistanceCommand;
                qDebug() << "Matrix R30 XR resistance rejected: reacquiring control";
            }
        }

        if (domyosRecoveringControl && responseCode == FTMS_RESPONSE_CODE && requestCode == FTMS_REQUEST_CONTROL) {
            if (resultCode == FTMS_SUCCESS) {
                domyosRecoveringControl = false;
                domyosRecoveryRequestAt = QDateTime();
                initDone = true;
                qDebug() << "DOMYOS control recovered; retrying latest target";
            } else {
                domyosResistanceRetryAfter = now.addMSecs(3000);
                domyosRecoveryRequestAt = QDateTime();
            }
        }

        if (DOMYOS && responseCode == FTMS_RESPONSE_CODE && requestCode == FTMS_SET_TARGET_RESISTANCE_LEVEL) {
            if (resultCode == FTMS_CONTROL_NOT_PERMITTED) {
                domyosResistanceRetryAfter = now.addMSecs(3000);
                initDone = false;
                if (domyosPhysicalResistanceGearsEnabled(bluetoothDevice.name(),
                        settings.value(QZSettings::gears_from_bike, QZSettings::default_gears_from_bike).toBool())) {
                    domyosRecoveringControl = true;
                    domyosRecoveryRequestAt = QDateTime();
                    domyosRejectedTarget = qBound<resistance_t>(1, lastDomyosRequestedResistance, 32);
                    // A rejected command is neither an applied target nor a motor echo.
                    lastPhysicalGearTarget = -1;
                    if (!recentPhysicalResistanceCommands.isEmpty())
                        recentPhysicalResistanceCommands.removeLast();
                    lastPhysicalResistanceWrite = QDateTime();
                }
                qDebug() << "DOMYOS resistance command rejected with CONTROL_NOT_PERMITTED"
                         << "lastRequestedResistance:" << lastDomyosRequestedResistance
                         << "backoffUntil:" << domyosResistanceRetryAfter;
            } else if (resultCode == FTMS_SUCCESS) {
                domyosResistanceRetryAfter = now;
            }
        }

        if (bluetoothDevice.name().toUpper().startsWith("ICONSOLE+") &&
            responseCode == FTMS_RESPONSE_CODE && requestCode == FTMS_SET_TARGET_POWER &&
            resultCode == FTMS_CONTROL_NOT_PERMITTED) {
            qDebug() << QStringLiteral("iConsole+ rejected FTMS target power - switching to resistance ERG emulation");
            resistance_lvl_mode = true;
            ergModeSupported = false;
        }
    }
    
    if(uuid == QBluetoothUuid(QStringLiteral("00000002-19ca-4651-86e5-fa29dcdd09d1")) && newValue.at(0) == 0x03) {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        m_watt =  lockscreen::zwift_hub_getPowerFromBuffer(newValue.mid(1));
        qDebug() << "Current power: " << m_watt.value();

        if (useMachineCadence) {
            Cadence =  lockscreen::zwift_hub_getCadenceFromBuffer(newValue.mid(1));
        }
        qDebug() << "Current cadence: " << Cadence.value();
#endif
#endif
        return;
    }

    // T2 and R200 use the same 62-byte CYCPLUS BC2 vendor notification.
    // R200's BC2 changes the physical trainer gear itself: reflect it in the
    // QZ tile, but do NOT generate additional virtual shifts/resistance writes.
    if ((T2 || CYCPLUS_R200) &&
        uuid == QBluetoothUuid(QStringLiteral("6e400003-b5a3-f393-e0a9-e50e24dcca9e"))) {
        qint16 nativeGear = 0;
        if (parseCycplusNativeGear(newValue, &nativeGear)) {
            if (CYCPLUS_R200) {
                R200_nativeGearObserved = true;
                if (m_gears != nativeGear) {
                    qDebug() << QStringLiteral("R200 native gear") << nativeGear << QStringLiteral("previous value") << m_gears;
                    m_gears = nativeGear;
                    if (homeform::singleton()) {
                        homeform::singleton()->updateGearsValue();
                    }
                }
                // Prevent the periodic update from interpreting a display-only
                // notification as a QZ gear command to be sent back to the bike.
                lastGearValue = gears();
            } else {
                qDebug() << QStringLiteral("T2 gears event, actual gear") << nativeGear
                         << QStringLiteral("previous value") << T2_lastGear;
                if (nativeGear < T2_lastGear) {
                    for (int i = 0; i < T2_lastGear - nativeGear; ++i) {
                        gearDown();
                    }
                } else if (nativeGear > T2_lastGear) {
                    for (int i = 0; i < nativeGear - T2_lastGear; ++i) {
                        gearUp();
                    }
                }
                T2_lastGear = nativeGear;
            }
            return;
        }
    }

    // Wattbike Atom First Generation - Display Gears
    if(WATTBIKE && uuid == QBluetoothUuid(QStringLiteral("b4cc1224-bc02-4cae-adb9-1217ad2860d1")) &&
        newValue.length() > 3 && newValue.at(1) == 0x03 && (uint8_t)newValue.at(2) == 0xb6) {
        uint8_t gear = newValue.at(3);
        qDebug() << "watt bike gears" << gear;
        setGears(gear);
    }

    auto applyToputureTEB5Watt = [&]() {
        const double k[32] = {0.60, 0.64, 0.68, 0.72, 0.76, 0.80, 0.84, 0.88, 0.92, 0.96, 1.00, 1.05, 1.10, 1.15, 1.20, 1.26, 1.32, 1.39, 1.46, 1.54, 1.62, 1.70, 1.79, 1.88, 1.97, 2.05, 2.12, 2.18, 2.24, 2.30, 2.35, 2.40};
        const double ac = 0.01243107769;
        const double bc = 1.145964912;
        const double cc = -23.50977444;
        const double baseline_watt = ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc;
        int resistance_level = (int)Resistance.value();
        if (resistance_level < 1) resistance_level = 1;
        if (resistance_level > 32) resistance_level = 32;
        m_watt = baseline_watt * k[resistance_level - 1];
        if (m_watt.value() < 0) m_watt = 0;
        emit debug(QStringLiteral("Current Watt (TOPUTURE_TEB5 formula - R%1 x%2): %3")
            .arg(resistance_level).arg(k[resistance_level - 1]).arg(m_watt.value()));
    };

    if (uuid == QBluetoothUuid((quint16)0x2AD2)) {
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

        // clean time in case for a long period we don't receive values
        if(lastRefreshCharacteristicChanged2AD2.secsTo(now) > secondsToResetTimer) {
            qDebug() << "clearing lastRefreshCharacteristicChanged2AD2" << lastRefreshCharacteristicChanged2AD2 << now;
            lastRefreshCharacteristicChanged2AD2 = now;
        }

        flags Flags;
        int index = 0;

        // potential bug, a casting to uint8 is required for the single byte values to avoid negative values
        if (newValue.length() < 2) {
            qDebug() << "Invalid FTMS 0x2AD2 packet length" << newValue.length();
            return;
        }

        Flags.word_flags = (((uint16_t)((uint8_t)newValue.at(1))) << 8) |
                           ((uint16_t)((uint8_t)newValue.at(0)));
        index += 2;

        if (!Flags.moreData) {
            if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                Speed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                  (uint16_t)((uint8_t)newValue.at(index)))) /
                        100.0;
            } else {
                Speed = metric::calculateSpeedFromPower(
                    watts(), Inclination.value(), Speed.value(),
                    fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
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
            // Use average speed if instant speed is not available (moreData flag set)
            if (Flags.moreData) {
                if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                    Speed = avgSpeed;
                    emit debug(QStringLiteral("Current Speed (from average): ") + QString::number(Speed.value()));
                }
            }
        }

        if (Flags.instantCadence) {
            if (useMachineCadence) {
                Cadence = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                    (uint16_t)((uint8_t)newValue.at(index)))) /
                          2.0;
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
            // Use average cadence if instant cadence is not available
            if (!Flags.instantCadence) {
                if (useMachineCadence) {
                    Cadence = avgCadence;
                    emit debug(QStringLiteral("Current Cadence (from average): ") + QString::number(Cadence.value()));
                }
            }
        }

        if (Flags.totDistance) {

            /*
             * the distance sent from the most trainers is a total distance, so it's useless for QZ
             *
            Distance = ((double)((((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                                  (uint32_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint32_t)((uint8_t)newValue.at(index)))) /
                       1000.0;*/
            index += 3;
        }

        Distance += ((Speed.value() / 3600000.0) *
                     ((double)lastRefreshCharacteristicChanged2AD2.msecsTo(now)));

        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

        if (Flags.resistanceLvl) {
            if (newValue.size() < index + 2)
                return;
            double d = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));            
            index += 2;
            if (domyosPhysicalResistanceGearsEnabled(bluetoothDevice.name(), true)) {
                observeDomyosPhysicalResistance(static_cast<resistance_t>(d), now,
                    domyosPhysicalResistanceGearsEnabled(bluetoothDevice.name(),
                        settings.value(QZSettings::gears_from_bike, QZSettings::default_gears_from_bike).toBool()));
            }
            if(d > 0) {
                if(BIKE_)
                    d = d / 10.0;
                // for this bike, i will use the resistance that I set directly because the bike sends a different ratio.
                if(!SL010 && !TITAN_7000 && !SPORT01 && !TOPUTURE_TEB5 && !FS_YK && !FS_IB50 && !isManualResistanceBike()) {
                    Resistance = normalizedResistanceForDevice(bluetoothDevice.name(), d);
                    native_resistance_received = true;
                    calculatedResistanceFallbackSince = QDateTime();
                }
                if (isManualResistanceBike()) {
                    emit debug(QStringLiteral("Ignoring native resistance for manual resistance mode: ") +
                               QString::number(d));
                } else {
                    emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
                    emit resistanceRead(Resistance.value());
                    resistance_received = true;
                }
            }
        }
            double ac = 0.01243107769;
            double bc = 1.145964912;
            double cc = -23.50977444;

            double ar = 0.1469553975;
            double br = -5.841344538;
            double cr = 97.62165482;

            if (Cadence.value() && m_watt.value()) {
                double res =
                    (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                                (cr - (m_watt.value() * 132.0 /
                                                        (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
                        br) /
                        (2.0 * ar)) *
                        settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
                        settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();

                if (isnan(res)) {
                    if (Cadence.value() > 0) {
                        // let's keep the last good value
                    } else {
                        m_pelotonResistance = 0;
                    }
                } else {
                    m_pelotonResistance = res;
                }

                if (!TC_BIKE && !resistance_received && !DU30_bike && !SL010 && !FS_YK && !FS_IB50 && !FS_SB_RCR && !isManualResistanceBike() &&
                    shouldUseCalculatedResistanceFallback(now)) {
                    Resistance = m_pelotonResistance;
                    emit resistanceRead(Resistance.value());
                    emit debug(QStringLiteral("Current Resistance (calculated fallback): ") +
                               QString::number(Resistance.value()));
                }
            }
   

        if (Flags.instantPower) {
            // power table from an user
            if (isManualResistanceBike() && manualResistancePowerAdjustmentActive &&
                (SMARTBIKE_3DIGIT || cscbike::useCustomResistancePowerTable())) {
                m_watt = cscbike::customResistanceAdjustedWatts(currentCadence().value(), manualResistanceTarget);
                emit debug(QStringLiteral("Current Watt (custom resistance table): ") + QString::number(m_watt.value()));
            } else if (MOK_FITNESS && cscbike::useCustomResistancePowerTable()) {
                m_watt = cscbike::customResistanceAdjustedWatts(currentCadence().value(), Resistance.value());
                emit debug(QStringLiteral("Current Watt (custom resistance table): ") + QString::number(m_watt.value()));
            } else if(DU30_bike) {
                m_watt = wattsFromResistance(Resistance.value());
                emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
            } else if (SPORT01 && settings.value(QZSettings::toputure_teb1, QZSettings::default_toputure_teb1).toBool()) {
                // Custom power calculation for SPORT01
                // Resistance multipliers for levels 1-10
                const double k[10] = {0.60, 0.75, 0.85, 0.95, 1.00, 1.18, 1.40, 1.70, 2.00, 2.40};

                // Baseline power curve coefficients (MyWhoosh cadence-power at resistance 5)
                double ac = 0.01243107769;
                double bc = 1.145964912;
                double cc = -23.50977444;

                // Calculate baseline power from cadence (resistance level 5 baseline)
                double baseline_watt = ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc;

                // Get current resistance level (1-10) and apply multiplier
                int resistance_level = (int)Resistance.value();
                if(resistance_level < 1) resistance_level = 1;
                if(resistance_level > 10) resistance_level = 10;

                // Apply resistance multiplier
                m_watt = baseline_watt * k[resistance_level - 1];

                if(m_watt.value() < 0) m_watt = 0;

                emit debug(QStringLiteral("Current Watt (SPORT01 formula - R%1 x%2): %3")
                    .arg(resistance_level).arg(k[resistance_level - 1]).arg(m_watt.value()));
            } else if (TOPUTURE_TEB5 && settings.value(QZSettings::toputure_teb1, QZSettings::default_toputure_teb1).toBool()) {
                if (!toputureFitShowMode || !externalPowerSensorEnabled)
                    applyToputureTEB5Watt();
            } else if (MRK_S26C) {
                m_watt = Cadence.value() * (Resistance.value() * 1.16);
                emit debug(QStringLiteral("Current Watt (MRK-S26C formula): ") + QString::number(m_watt.value()));
            } else if ((LYDSTO || DMASUN) && watt_ignore_builtin) {
                m_watt = wattFromHR(true);
                emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
            } else if (TX_500MB_IRON && watt_ignore_builtin && !externalPowerSensorEnabled && !externalCadenceSensorEnabled) {
                qDebug() << QStringLiteral("Ignoring FTMS built-in wattage: using power from heart rate because power and cadence sensors are disabled");
                m_watt = wattFromHR(true);
                emit debug(QStringLiteral("Current Watt from HR: ") + QString::number(m_watt.value()));
            } else {
                double ftms_watt = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                   (uint16_t)((uint8_t)newValue.at(index))));
                if (TC_BIKE && !tcFtmsOverlay.acceptPower(ftms_watt, Cadence.value(),
                                                              Resistance.value(), RequestedPower.value())) {
                    tcPowerSampleValid = false;
                    qDebug() << "TC FTMS: ignoring implausible power:" << ftms_watt
                             << "- keeping last valid power";
                } else {
                    if (TC_BIKE)
                        tcPowerSampleValid = true;
                    m_rawWatt = ftms_watt;  // Always update rawWatt from FTMS bike data
                    if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                            .toString()
                            .startsWith(QStringLiteral("Disabled"))) {
                        m_watt = ftms_watt;  // Only update watt if no external power sensor
                    }
                }

                if(!wattReceived && m_watt.value() > 0) {
                    wattReceived = true;
                }
            }
            index += 2;
            emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
        } else if(DOMYOS) {
            // doesn't send power at all and the resistance either
            m_watt = wattFromHR(true);
            emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
        }

        if (Flags.avgPower && newValue.length() > index + 1) {
            double avgPower;
            avgPower = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index))));
            index += 2;
            emit debug(QStringLiteral("Current Average Watt: ") + QString::number(avgPower));
            // Use average power if instant power is zero or not available
            if ((!Flags.instantPower || m_watt.value() == 0) && avgPower > 0 && !wattReceived) {
                if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                        .toString()
                        .startsWith(QStringLiteral("Disabled"))) {
                    m_watt = avgPower;
                    emit debug(QStringLiteral("Current Watt (from average): ") + QString::number(m_watt.value()));
                }
            }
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

        if (watts())
            KCal += ((metric::cyclingCaloriesPerMinute(((double)watts()), settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) /
                     (60000.0 /
                      ((double)lastRefreshCharacteristicChanged2AD2.msecsTo(
                          now))));

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = (uint8_t)KeepAwakeHelper::heart();
        else
#endif
        {
            if (Flags.heartRate && !disable_hr_frommachinery && newValue.length() > index) {
                // Heart is set at the end of the function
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

        lastRefreshCharacteristicChanged2AD2 = now;
        ftmsFrameReceived = true;
    } else if (uuid == QBluetoothUuid::CyclingPowerMeasurement && !ftmsFrameReceived) {
        uint16_t flags = (((uint16_t)((uint8_t)newValue.at(1)) << 8) | (uint16_t)((uint8_t)newValue.at(0)));
        bool cadence_present = false;
        bool wheel_revs = false;
        bool crank_rev_present = false;
        uint16_t time_division = 1024;
        uint8_t index = 4;

        if (newValue.length() > 3) {
            double ftms_watt = (((uint16_t)((uint8_t)newValue.at(3)) << 8) | (uint16_t)((uint8_t)newValue.at(2)));
            m_rawWatt = ftms_watt;  // Always update rawWatt from FTMS bike data
            if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                    .toString()
                    .startsWith(QStringLiteral("Disabled"))) {
                m_watt = ftms_watt;  // Only update watt if no external power sensor
                emit powerChanged(m_watt.value());
            }
            emit debug(QStringLiteral("Current watt: ") + QString::number(m_watt.value()));
        }

        if(THINK_X) {

            if ((flags & 0x1) == 0x01) // Pedal Power Balance Present
            {
                index += 1;
            }
            if ((flags & 0x2) == 0x02) // Pedal Power Balance Reference
            {
            }
            if ((flags & 0x4) == 0x04) // Accumulated Torque Present
            {
                index += 2;
            }
            if ((flags & 0x8) == 0x08) // Accumulated Torque Source
            {
            }

            if ((flags & 0x10) == 0x10) // Wheel Revolution Data Present
            {
                cadence_present = true;
                wheel_revs = true;
            }

            if ((flags & 0x20) == 0x20) // Crank Revolution Data Present
            {
                cadence_present = true;
                crank_rev_present = true;
            }

            if (cadence_present) {
                if (wheel_revs && !crank_rev_present) {
                    time_division = 2048;
                    CrankRevs =
                        (((uint32_t)((uint8_t)newValue.at(index + 3)) << 24) |
                         ((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                         ((uint32_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint32_t)((uint8_t)newValue.at(index)));
                    index += 4;

                    LastCrankEventTime =
                        (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));

                    index += 2; // wheel event time

                } else if (wheel_revs && crank_rev_present) {
                    index += 4; // wheel revs
                    index += 2; // wheel event time
                }

                if (crank_rev_present) {
                    CrankRevs =
                        (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
                    index += 2;

                    LastCrankEventTime =
                        (((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) | (uint16_t)((uint8_t)newValue.at(index)));
                    index += 2;
                }

                int32_t deltaT = LastCrankEventTime - oldLastCrankEventTime;
                if (deltaT < 0) {
                    deltaT = LastCrankEventTime + 65536 - oldLastCrankEventTime;
                }

                // The first packet has the turns counted before: only a start to count from. The same for the first turn
                // after a minute (half a minute for the wheel): the time of the trainer starts again every 65536 ticks
                const bool revsKnown =
                    lastRevsChanged.isValid() && lastRevsChanged.msecsTo(now) < 60000 * 1024 / time_division;
                if (!lastRevsChanged.isValid() || CrankRevs != oldCrankRevs)
                    lastRevsChanged = now;

                if (useMachineCadence) {
                    if (revsKnown && CrankRevs != oldCrankRevs && deltaT) {
                        double cadence = ((CrankRevs - oldCrankRevs) / deltaT) * time_division * 60;
                        if (!crank_rev_present)
                            cadence =
                                cadence /
                                2; // I really don't like this, there is no relationship between wheel rev and crank rev
                        if (cadence >= 0) {
                            Cadence = cadence;
                        }
                        lastGoodCadence = now;
                    } else if (lastGoodCadence.msecsTo(now) > 2000) {
                        Cadence = 0;
                    }
                }

                qDebug() << QStringLiteral("Current Cadence: ") << Cadence.value() << CrankRevs << oldCrankRevs << deltaT
                         << time_division << LastCrankEventTime << oldLastCrankEventTime;

                oldLastCrankEventTime = LastCrankEventTime;
                oldCrankRevs = CrankRevs;

                if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                    Speed = Cadence.value() * settings
                                                  .value(QZSettings::cadence_sensor_speed_ratio,
                                                         QZSettings::default_cadence_sensor_speed_ratio)
                                                  .toDouble();
                } else {
                    Speed = metric::calculateSpeedFromPower(
                        watts(), Inclination.value(), Speed.value(),
                        fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
                }
                emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));

                Distance += ((Speed.value() / 3600000.0) *
                             ((double)lastRefreshCharacteristicChangedPower.msecsTo(now)));
                emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

                // if we change this, also change the wattsFromResistance function. We can create a standard function in
                // order to have all the costants in one place (I WANT MORE TIME!!!)
                double ac = 0.01243107769;
                double bc = 1.145964912;
                double cc = -23.50977444;

                double ar = 0.1469553975;
                double br = -5.841344538;
                double cr = 97.62165482;

                double res =
                    (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                               (cr - (m_watt.value() * 132.0 /
                                                      (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
                       br) /
                      (2.0 * ar)) *
                     settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
                    settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();

                if (isnan(res)) {
                    if (Cadence.value() > 0) {
                        // let's keep the last good value
                    } else {
                        m_pelotonResistance = 0;
                    }
                } else {
                    m_pelotonResistance = res;
                }

                qDebug() << QStringLiteral("Current Peloton Resistance: ") + QString::number(m_pelotonResistance.value());

                if (!TC_BIKE && !FS_YK && !FS_IB50 && !FS_SB_RCR && !isManualResistanceBike()) {
                    if (settings.value(QZSettings::schwinn_bike_resistance, QZSettings::default_schwinn_bike_resistance)
                            .toBool())
                        Resistance = pelotonToBikeResistance(m_pelotonResistance.value());
                    else
                        Resistance = m_pelotonResistance;
                    emit resistanceRead(Resistance.value());
                    qDebug() << QStringLiteral("Current Resistance Calculated: ") + QString::number(Resistance.value());
                }

                if (watts())
                    KCal +=
                        ((metric::cyclingCaloriesPerMinute(((double)watts()), settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) /
                         (60000.0 / ((double)lastRefreshCharacteristicChangedPower.msecsTo(
                                        now))));
                emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

                lastRefreshCharacteristicChangedPower = now;
            }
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
        if (newValue.length() < 3) {
            qDebug() << "Invalid FTMS 0x2ACE packet length" << newValue.length();
            return;
        }

        Flags.word_flags = (((uint32_t)((uint8_t)newValue.at(2))) << 16) |
                           (((uint32_t)((uint8_t)newValue.at(1))) << 8) |
                           ((uint32_t)((uint8_t)newValue.at(0)));
        index += 3;

        auto ensureBytesAvailable = [&](int bytesNeeded, const QString &fieldName) {
            if (newValue.length() < (index + bytesNeeded)) {
                qDebug() << "FTMS 0x2ACE packet too short for" << fieldName << "length" << newValue.length()
                         << "index" << index << "needed" << bytesNeeded;
                return false;
            }
            return true;
        };

        if (!Flags.moreData) {
            if (!ensureBytesAvailable(2, QStringLiteral("speed")))
                return;

            if (!settings.value(QZSettings::speed_power_based, QZSettings::default_speed_power_based).toBool()) {
                Speed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                  (uint16_t)((uint8_t)newValue.at(index)))) /
                        100.0;
            } else {
                Speed = metric::calculateSpeedFromPower(
                    watts(), Inclination.value(), Speed.value(),
                    fabs(now.msecsTo(Speed.lastChanged()) / 1000.0), this->speedLimit());
            }
            emit debug(QStringLiteral("Current Speed: ") + QString::number(Speed.value()));
            index += 2;
        }

        if (Flags.avgSpeed) {
            if (!ensureBytesAvailable(2, QStringLiteral("average speed")))
                return;

            double avgSpeed;
            avgSpeed = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index)))) /
                       100.0;
            index += 2;
            emit debug(QStringLiteral("Current Average Speed: ") + QString::number(avgSpeed));
        }

        if (Flags.totDistance) {
            if (!ensureBytesAvailable(3, QStringLiteral("total distance")))
                return;

            // The JH30 PRO also sends Indoor Bike Data, which already integrates session
            // distance. Its Cross Trainer total can include an earlier console workout.
            if (!JOROTO_JH30PRO) {
                Distance = ((double)((((uint32_t)((uint8_t)newValue.at(index + 2)) << 16) |
                                      (uint32_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                     (uint32_t)((uint8_t)newValue.at(index)))) /
                           (TUNTURI_E50_168 ? 10000.0 : 1000.0);
            }
            index += 3;
        } else {
            // Only calculate distance if 2AD2 hasn't already done it recently (within 2000ms)
            if (lastRefreshCharacteristicChanged2AD2.msecsTo(now) > 2000) {
                Distance += ((Speed.value() / 3600000.0) *
                ((double)lastRefreshCharacteristicChanged2ACE.msecsTo(now)));
            }
        }

        emit debug(QStringLiteral("Current Distance: ") + QString::number(Distance.value()));

        if (Flags.stepCount) {
            if (!ensureBytesAvailable(4, QStringLiteral("step count")))
                return;

            if (useMachineCadence) {
                Cadence = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                    (uint16_t)((uint8_t)newValue.at(index))));
            }
            emit debug(QStringLiteral("Current Cadence: ") + QString::number(Cadence.value()));

            index += 2;
            index += 2;
        }

        if (Flags.strideCount) {
            if (!ensureBytesAvailable(2, QStringLiteral("stride count")))
                return;
            index += 2;
        }

        if (Flags.elevationGain) {
            if (!ensureBytesAvailable(4, QStringLiteral("elevation gain")))
                return;
            index += 2;
            index += 2;
        }

        if (Flags.rampAngle) {
            if (!ensureBytesAvailable(4, QStringLiteral("ramp angle")))
                return;
            index += 2;
            index += 2;
        }

        if (Flags.resistanceLvl) {
            if (!ensureBytesAvailable(2, QStringLiteral("resistance")))
                return;

            // This opt-in is currently allowlisted ONLY for H9110 BI9200.
            // Its physical +/- buttons appear as native 0x2ACE resistance changes.
            const bool physicalGearFeatureEnabled = physicalResistanceGearsEnabled(
                bluetoothDevice.name(), settings.value(QZSettings::gears_from_bike,
                                                       QZSettings::default_gears_from_bike).toBool());
            if (physicalGearFeatureEnabled) {
                const resistance_t nativeLevel = static_cast<resistance_t>(
                    static_cast<uint16_t>(static_cast<uint8_t>(newValue.at(index))) |
                    (static_cast<uint16_t>(static_cast<uint8_t>(newValue.at(index + 1))) << 8));
                constexpr qint64 commandHistoryMs = 4000;
                const qint64 nowMs = now.toMSecsSinceEpoch();
                while (!recentPhysicalResistanceCommands.isEmpty() &&
                       nowMs - recentPhysicalResistanceCommands.first().sentAtMs > commandHistoryMs)
                    recentPhysicalResistanceCommands.removeFirst();

                const bool commandEcho = matchesRecentResistanceCommand(
                    nativeLevel, recentPhysicalResistanceCommands, nowMs, commandHistoryMs);
                const qint64 sinceResistanceWriteMs = lastPhysicalResistanceWrite.isValid()
                    ? lastPhysicalResistanceWrite.msecsTo(now) : -1;
                // Delayed motor responses may overshoot the command target.
                // In build 1707, 4->6 was reported 1.5 s after a target of 5
                // and was falsely counted as a +2 physical shift. A settling
                // window prevents this feedback even outside the target range.
                const bool resistanceSettling = isPhysicalResistanceCommandSettling(
                    sinceResistanceWriteMs, 2000);
                const qint64 sinceOtherControlMs = lastPhysicalGearOtherControlCommand.isValid()
                    ? lastPhysicalGearOtherControlCommand.msecsTo(now) : -1;
                const bool otherControlEcho = sinceOtherControlMs >= 0 && sinceOtherControlMs < 3000;
                const PhysicalResistanceGearLimits bi9200Limits{1, 32, 5, 3000};
                resistance_t gearDelta = 0;
                // Only unscripted changes OUTSIDE every recent command's
                // response trajectory can count as a hardware shift.
                if (!commandEcho && !resistanceSettling && !otherControlEcho &&
                    physicalResistanceGearDelta(lastPhysicalGearResistance, nativeLevel,
                                                -1, bi9200Limits, &gearDelta)) {
                    qDebug() << QStringLiteral("BH BI9200 physical shift")
                             << lastPhysicalGearResistance << nativeLevel << "delta" << gearDelta;
                    lastRawRequestedResistanceValue = -1;
                    physicalGearChangePending = true;
                    desiredPhysicalResistance = reanchorResistanceTarget(
                        nativeLevel, desiredPhysicalResistance, lastPhysicalGearTarget);
                    // A physical press moves the motor itself; do not replay it.
                    lastPhysicalGearTarget = nativeLevel;
                    setGears(gears() + gearDelta);
                }
                lastPhysicalGearResistance = nativeLevel;
            } else if (bluetoothDevice.name().compare(QStringLiteral("H9110 BI9200"), Qt::CaseInsensitive) == 0) {
                // A runtime opt-out must not leave a pending shift or stale baseline.
                lastPhysicalGearResistance = -1;
                lastPhysicalGearTarget = -1;
                lastPhysicalGearAutomaticBase = -1;
                lastPhysicalGearAutomaticBaseValid = false;
                desiredPhysicalResistance = -1;
                recentPhysicalResistanceCommands.clear();
                lastPhysicalResistanceWrite = QDateTime();
                lastPhysicalGearOtherControlCommand = QDateTime();
                physicalGearChangePending = false;
            }

            if(!TITAN_7000 && !FS_YK && !FS_IB50 && !isManualResistanceBike()) {
                Resistance = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                       (uint16_t)((uint8_t)newValue.at(index))));
                emit resistanceRead(Resistance.value());
                resistance_received = true;
                native_resistance_received = true;
                calculatedResistanceFallbackSince = QDateTime();
            } else if (isManualResistanceBike()) {
                const double ignoredResistance =
                    ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                              (uint16_t)((uint8_t)newValue.at(index))));
                emit debug(QStringLiteral("Ignoring native resistance for manual resistance mode: ") +
                           QString::number(ignoredResistance));
            }
            index += 2;
            emit debug(QStringLiteral("Current Resistance: ") + QString::number(Resistance.value()));
        } else if(!DU30_bike) {
            double ac = 0.01243107769;
            double bc = 1.145964912;
            double cc = -23.50977444;

            double ar = 0.1469553975;
            double br = -5.841344538;
            double cr = 97.62165482;

            if (Cadence.value() && m_watt.value()) {
                double res =
                    (((sqrt(pow(br, 2.0) - 4.0 * ar *
                                               (cr - (m_watt.value() * 132.0 /
                                                      (ac * pow(Cadence.value(), 2.0) + bc * Cadence.value() + cc)))) -
                       br) /
                      (2.0 * ar)) *
                     settings.value(QZSettings::peloton_gain, QZSettings::default_peloton_gain).toDouble()) +
                    settings.value(QZSettings::peloton_offset, QZSettings::default_peloton_offset).toDouble();

                if (isnan(res)) {
                    if (Cadence.value() > 0) {
                        // let's keep the last good value
                    } else {
                        m_pelotonResistance = 0;
                    }
                } else {
                    m_pelotonResistance = res;
                }

                if (!TC_BIKE && !FS_YK && !FS_IB50 && !FS_SB_RCR && !isManualResistanceBike() && shouldUseCalculatedResistanceFallback(now)) {
                    Resistance = m_pelotonResistance;
                    emit resistanceRead(Resistance.value());
                    emit debug(QStringLiteral("Current Resistance (calculated fallback): ") +
                               QString::number(Resistance.value()));
                }
            }
        }

        if (Flags.instantPower) {
            if (!ensureBytesAvailable(2, QStringLiteral("instant power")))
                return;

            if (TOPUTURE_TEB5 && settings.value(QZSettings::toputure_teb1, QZSettings::default_toputure_teb1).toBool()) {
                // The 0x2ACE characteristic carries a raw watt value that is unrealistically low.
                // Use the same formula as the 0x2AD2 handler to avoid oscillation (#4828).
                applyToputureTEB5Watt();
            } else if (isManualResistanceBike() && manualResistancePowerAdjustmentActive &&
                       !SMARTBIKE_3DIGIT && cscbike::useCustomResistancePowerTable()) {
                m_watt = cscbike::customResistanceAdjustedWatts(currentCadence().value(), manualResistanceTarget);
                emit debug(QStringLiteral("Current Watt (custom resistance table): ") + QString::number(m_watt.value()));
            } else if (TX_500MB_IRON && watt_ignore_builtin && !externalPowerSensorEnabled && !externalCadenceSensorEnabled) {
                qDebug() << QStringLiteral("Ignoring FTMS 0x2ACE built-in wattage: using power from heart rate because power and cadence sensors are disabled");
                m_watt = wattFromHR(true);
                emit debug(QStringLiteral("Current Watt from HR (0x2ACE): ") + QString::number(m_watt.value()));
            } else {
                double ftms_watt = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                       (uint16_t)((uint8_t)newValue.at(index))));
                if (TC_BIKE && !tcFtmsOverlay.acceptPower(ftms_watt, Cadence.value(),
                                                              Resistance.value(), RequestedPower.value())) {
                    tcPowerSampleValid = false;
                    qDebug() << "TC FTMS: ignoring implausible 0x2ACE power:" << ftms_watt
                             << "- keeping last valid power";
                } else {
                    if (TC_BIKE)
                        tcPowerSampleValid = true;
                    m_rawWatt = ftms_watt;
                    if (settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                            .toString()
                            .startsWith(QStringLiteral("Disabled"))) {
                        m_watt = ftms_watt;
                    }
                }
                emit debug(QStringLiteral("Current Watt: ") + QString::number(m_watt.value()));
            }
            index += 2;
        }

        if (Flags.avgPower) {
            if (!ensureBytesAvailable(2, QStringLiteral("average power")))
                return;

            double avgPower;
            avgPower = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                                 (uint16_t)((uint8_t)newValue.at(index))));
            emit debug(QStringLiteral("Current Average Watt: ") + QString::number(avgPower));
            index += 2;
        }

        if (Flags.expEnergy) {
            if (!ensureBytesAvailable(5, QStringLiteral("expended energy")))
                return;

            /*KCal = ((double)(((uint16_t)((uint8_t)newValue.at(index + 1)) << 8) |
                             (uint16_t)((uint8_t)newValue.at(index))));*/
            index += 2;

            // energy per hour
            index += 2;

            // energy per minute
            index += 1;
        }

        if (watts() && !ftmsFrameReceived)
            KCal += ((metric::cyclingCaloriesPerMinute(((double)watts()), settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) /
                        (60000.0 /
                        ((double)lastRefreshCharacteristicChanged2ACE.msecsTo(
                            now))));

        emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));

#ifdef Q_OS_ANDROID
        if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
            Heart = (uint8_t)KeepAwakeHelper::heart();
        else
#endif
        {
            if (Flags.heartRate && !disable_hr_frommachinery) {
                if (!ensureBytesAvailable(1, QStringLiteral("heart rate")))
                    return;

                // Heart is set at the end of the function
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

        lastRefreshCharacteristicChanged2ACE = now;
    } else {
        return;
    }

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    // The heart rate comes only in 0x2AD2 and 0x2ACE, and not in every one of them (a 0x2AD2 split with "more data");
    // 0x2A63 has none and reaches here until the first 0x2AD2
    updateHeartFromDeviceOrExternal(heart);

    if(resistance_received && requestPower == -1) {
        // Apply the same gears modification as in ftmsCharacteristicChanged
        double gears_modified_inclination = Inclination.value();
        if (gears() != 0) {
            gears_modified_inclination += (gearsModifier() * GEARS_SLOPE_MULTIPLIER / 100.0);
        }
        _inclinationResistanceTable.collectData(gears_modified_inclination,
                                                rawResistanceForDevice(bluetoothDevice.name(), Resistance.value()),
                                                m_watt.value());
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

    emit debug(QStringLiteral("Current CrankRevs: ") + QString::number(CrankRevs));
    emit debug(QStringLiteral("Last CrankEventTime: ") + QString::number(LastCrankEventTime));

    // m_control is null only when notifications are fed without a controller (regression tests)
    if (m_control && m_control->error() != QLowEnergyController::NoError) {
        qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
    }
}

void ftmsbike::stateChanged(QLowEnergyService::ServiceState state) {
    QSettings settings;
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (!s) {
            qDebug() << QStringLiteral("stateChanged skipping null service object");
            continue;
        }
        qDebug() << QStringLiteral("stateChanged") << s->serviceUuid() << s->state();
        if (s->state() != QLowEnergyService::ServiceDiscovered && s->state() != QLowEnergyService::InvalidService) {
            qDebug() << QStringLiteral("not all services discovered");
            return;
        }
    }

    if (state != QLowEnergyService::ServiceState::ServiceDiscovered) {
        qDebug() << QStringLiteral("ignoring this state");
        return;
    }

    qDebug() << QStringLiteral("all services discovered!");

    for (QLowEnergyService *s : qAsConst(gattCommunicationChannelService)) {
        if (!s) {
            qDebug() << QStringLiteral("skipping null service object during subscription setup");
            continue;
        }
        if (s->state() == QLowEnergyService::ServiceDiscovered) {
            // establish hook into notifications
            connect(s, &QLowEnergyService::characteristicChanged, this, &ftmsbike::characteristicChanged);
            connect(s, &QLowEnergyService::characteristicWritten, this, &ftmsbike::characteristicWritten);
            connect(s, &QLowEnergyService::characteristicRead, this, &ftmsbike::characteristicRead);
            connect(
                s, static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &ftmsbike::errorService);
            connect(s, &QLowEnergyService::descriptorWritten, this, &ftmsbike::descriptorWritten);
            connect(s, &QLowEnergyService::descriptorRead, this, &ftmsbike::descriptorRead);

            qDebug() << s->serviceUuid() << QStringLiteral("connected!");

            // Mirror the captured FitShow client: subscribe to proprietary
            // status and HR only. Do not start a parallel FTMS session.
            if (toputureFitShowMode &&
                s->serviceUuid() != QBluetoothUuid((quint16)0xfff0) &&
                s->serviceUuid() != QBluetoothUuid((quint16)0x180d))
                continue;

            if (ICSE) {
                QBluetoothUuid ftmsService((quint16)0x1826);
                QBluetoothUuid CSCService((quint16)0x1816);
                if (s->serviceUuid() != ftmsService && s->serviceUuid() != CSCService) {
                    qDebug() << QStringLiteral("ICSE bike wants to be subscribed only to FTMS and CSC services in order "
                                               "to send metrics")
                             << s->serviceUuid();
                    continue;
                }
            }
            
            if (DeviceRegistry::requiresRestrictedFtmsBikeStartup(
                    bluetoothDevice.name(),
                    settings.value(QZSettings::hammer_racer_s, QZSettings::default_hammer_racer_s).toBool()) ||
                HS_5000L || SCH_190U || SCH_290R || DOMYOS || SMB1 || FIT_BK || USDC_D700 || WLT_BK || H9115 || DRUMFIT) {
                QBluetoothUuid ftmsService((quint16)0x1826);
                if (s->serviceUuid() != ftmsService) {
                    qDebug() << QStringLiteral("restricted FTMS bike wants to be subscribed only to FTMS service in order "
                                               "to send metrics")
                             << s->serviceUuid();
                    continue;
                }
            }

            auto characteristics_list = s->characteristics();
            for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
                qDebug() << QStringLiteral("char uuid") << c.uuid() << QStringLiteral("handle") << c.handle() << c.properties();
                auto descriptors_list = c.descriptors();
                for (const QLowEnergyDescriptor &d : qAsConst(descriptors_list)) {
                    qDebug() << QStringLiteral("descriptor uuid") << d.uuid() << QStringLiteral("handle") << d.handle();
                }

                if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify) {
                    QByteArray descriptor;
                    descriptor.append((char)0x01);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("notification subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Indicate) ==
                           QLowEnergyCharacteristic::Indicate) {
                    QByteArray descriptor;
                    descriptor.append((char)0x02);
                    descriptor.append((char)0x00);
                    if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                        s->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                    } else {
                        qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                 << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                 << QStringLiteral(" is not valid");
                    }

                    qDebug() << s->serviceUuid() << c.uuid() << QStringLiteral("indication subscribed!");
                } else if ((c.properties() & QLowEnergyCharacteristic::Read) == QLowEnergyCharacteristic::Read) {
                    // s->readCharacteristic(c);
                    // qDebug() << s->serviceUuid() << c.uuid() << "reading!";
                }

                QBluetoothUuid _gattWriteCharControlPointId((quint16)0x2AD9);
                if ((c.properties() & QLowEnergyCharacteristic::Write || c.properties() & QLowEnergyCharacteristic::WriteNoResponse) && c.uuid() == _gattWriteCharControlPointId) {
                    qDebug() << QStringLiteral("FTMS service and Control Point found");
                    gattWriteCharControlPointId = c;
                    gattFTMSService = s;
                }

                QBluetoothUuid _zwiftPlayWriteCharControlPointId(QStringLiteral("00000003-19ca-4651-86e5-fa29dcdd09d1"));
                if (c.uuid() == _zwiftPlayWriteCharControlPointId) {
                    qDebug() << QStringLiteral("Zwift Play service and Control Point found");
                    zwiftPlayWriteChar = c;
                    zwiftPlayService = s;
                }

                if (toputureFitShowMode && s->serviceUuid() == QBluetoothUuid((quint16)0xfff0)) {
                    if (c.uuid() == QBluetoothUuid((quint16)0xfff2) &&
                        (c.properties() & QLowEnergyCharacteristic::WriteNoResponse)) {
                        toputureFitShowWrite = c;
                        toputureFitShowService = s;
                    } else if (c.uuid() == QBluetoothUuid((quint16)0xfff1) &&
                               (c.properties() & QLowEnergyCharacteristic::Notify)) {
                        toputureFitShowNotify = c;
                    }
                }

                QBluetoothUuid _mokFitnessWriteCharId((quint16)0xFFF2);
                if (MOK_FITNESS &&
                    (c.properties() & QLowEnergyCharacteristic::Write ||
                     c.properties() & QLowEnergyCharacteristic::WriteNoResponse) &&
                    c.uuid() == _mokFitnessWriteCharId) {
                    qDebug() << QStringLiteral("MOK Fitness resistance control characteristic found");
                    gattWriteCharMokFitnessId = c;
                    gattMokFitnessService = s;
                }
            }
        }
    }

    if (toputureFitShowMode && (!toputureFitShowService || !toputureFitShowNotify.isValid())) {
        emit debug(QStringLiteral("Toputure FitShow: FFF0/FFF1/FFF2 missing; native FTMS control disabled"));
        if (homeform::singleton())
            homeform::singleton()->setToastRequested(QObject::tr("Toputure FitShow service not found. Disable Toputure FitShow control and restart QZ to use standard FTMS."));
    }

    if(gattFTMSService == nullptr && DOMYOS) {
        settings.setValue(QZSettings::domyosbike_notfmts, true);
        if(homeform::singleton())
            homeform::singleton()->requestRestartToApply(QObject::tr("Domyos bike presents itself like a FTMS but it's not. Restart QZ to apply the fix, thanks."));
    } else if(gattFTMSService == nullptr && PM5) {
        settings.setValue(QZSettings::ftms_rower, bluetoothDevice.name());
        if(homeform::singleton())
            homeform::singleton()->requestRestartToApply(QObject::tr("PM5 rower found. Restart QZ to apply the fix, thanks."));
    }

    if (gattFTMSService && gattWriteCharControlPointId.isValid() &&
        (DeviceRegistry::requiresRestrictedFtmsBikeStartup(
             bluetoothDevice.name(),
             settings.value(QZSettings::hammer_racer_s, QZSettings::default_hammer_racer_s).toBool()) ||
         HS_5000L || SCH_290R || SMB1 || FIT_BK || WLT_BK || H9115 || DRUMFIT)) {
        init();
    }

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
            // connect(virtualBike,&virtualbike::debug ,this,&ftmsbike::debug);
            connect(virtualBike, &virtualbike::changeInclination, this, &ftmsbike::changeInclination);
            connect(virtualBike, &virtualbike::ftmsCharacteristicChanged, this, &ftmsbike::ftmsCharacteristicChanged);
            this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
        }
    }
    firstStateChanged = 1;
    // ********************************************************************************************************
}

// Keep the pre-existing standalone choice separate from virtual FTMS replay.
ftmsbike::StandaloneInclinationAction ftmsbike::standaloneInclinationForUpdate(
    bool ftmsConnected, bool bodytoneSlope, bool replayAllowed, double &grade) {
    if (toputureFitShowMode || ftmsConnected || bodytoneSlope)
        return StandaloneInclinationAction::None;
    if (requestInclination != -100) {
        grade = requestInclination + gearsModifier();
        return StandaloneInclinationAction::NewRequest;
    }
    if (!FS_IB50 && replayAllowed && lastGearValue != gears() && lastRawRequestedInclinationValue != -100) {
        grade = lastRawRequestedInclinationValue + gearsModifier();
        return StandaloneInclinationAction::GearChange;
    }
    return StandaloneInclinationAction::None;
}

// The virtual FTMS client owns simulation while connected. Its changeSlope()
// callback also sets requestInclination, which is consumed only by the standalone
// (e.g. GPX) path. That pending value must not suppress a software gear shift.
QByteArray ftmsbike::pendingSimulationGearReplay(bool ftmsConnected, bool replayAllowed, bool nativeGears) {
    QSettings settings;
    const bool ergMode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();
    if (toputureFitShowMode || !ftmsConnected || !autoResistance() || !replayAllowed || FS_IB50 || R200_nativeGearObserved ||
        nativeGears || ergMode || lastGearValue == gears() || lastPacketFromFTMS.size() < 7 ||
        byteAt(lastPacketFromFTMS, 0) != FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS)
        return {};
    return lastPacketFromFTMS;
}

QByteArray ftmsbike::simulationFrameWithGears(const QByteArray &frame) {
    QSettings settings;
    QByteArray b = frame;
    const double min_inclination = settings.value(QZSettings::min_inclination, QZSettings::default_min_inclination).toDouble();
    const double offset = settings.value(QZSettings::zwift_inclination_offset, QZSettings::default_zwift_inclination_offset).toDouble();
    const double gain = settings.value(QZSettings::zwift_inclination_gain, QZSettings::default_zwift_inclination_gain).toDouble();

    // Cache the unmodified frame, including wind, CRR and CW. The iOS bridge
    // can supply QByteArray::fromRawData(), so the cache must own its bytes.
    lastPacketFromFTMS = QByteArray(frame.constData(), frame.size());
    qDebug() << "lastPacketFromFTMS" << lastPacketFromFTMS.toHex(' ');
    int16_t slope = static_cast<int16_t>(static_cast<uint16_t>(byteAt(b, 3)) |
                                         (static_cast<uint16_t>(byteAt(b, 4)) << 8));
    if (gears() != 0 && !R200_nativeGearObserved)
        slope += (gearsModifier() * GEARS_SLOPE_MULTIPLIER);
    if (min_inclination > (((double)slope) / 100.0)) {
        slope = min_inclination * 100;
        qDebug() << "grade override due to min_inclination " << min_inclination;
    }
    slope *= gain;
    slope += (offset * 100);
    b[3] = slope & 0xFF;
    b[4] = slope >> 8;
    qDebug() << "applying gears mod" << gears() << slope;
    return b;
}

void ftmsbike::forgetAppCommand() {
    bike::forgetAppCommand();
    // Once the external controller leaves, its pending grade must not fall
    // through into the standalone GPX path on the next update.
    if (!lastPacketFromFTMS.isEmpty() || (VirtualBike() && VirtualBike()->ftmsDeviceConnected())) {
        requestInclination = -100;
        lastRawRequestedInclinationValue = -100;
        requestPower = -1;
    }
    lastPacketFromFTMS.clear();
}

void ftmsbike::ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (newValue.isEmpty())
        return;

    // Discard the previous SIM frame when the client requests a different
    // control mode or ends/restarts control, even if the new command is not
    // routed to the physical control point (e.g. software ERG).
    switch (byteAt(newValue, 0)) {
    case FTMS_REQUEST_CONTROL:
    case FTMS_RESET:
    case FTMS_SET_TARGET_SPEED:
    case FTMS_SET_TARGET_INCLINATION:
    case FTMS_SET_TARGET_RESISTANCE_LEVEL:
    case FTMS_SET_TARGET_POWER:
    case FTMS_STOP_PAUSE:
    case FTMS_SPIN_DOWN_CONTROL:
        lastPacketFromFTMS.clear();
        break;
    case FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS:
        if (newValue.size() < 7) {
            lastPacketFromFTMS.clear();
            return;
        }
        // Only a SIM command routed through the normal FTMS gear path below
        // is eligible for replay. Native gears and filtered commands must not
        // leave a previous SIM frame eligible.
        lastPacketFromFTMS.clear();
        break;
    default:
        break;
    }
    if (toputureFitShowMode) {
        // 2AD9 emits this signal before CharacteristicWriteProcessor calls
        // changeSlope/changeResistanceLevel/changePowerFromApp. Do not duplicate
        // their shared conversion or send raw FTMS frames to the physical bike.
        if (!newValue.isEmpty()) {
            const quint8 opcode = byteAt(newValue, 0);
            if (opcode == FTMS_STOP_PAUSE || opcode == FTMS_RESET || opcode == FTMS_REQUEST_CONTROL)
                cancelToputureFitShowRequests();
        }
        return;
    }
    if (usesSlopePowerForDevice(bluetoothDevice.name()) && !newValue.isEmpty()) {
        const quint8 opcode = byteAt(newValue, 0);
        if (opcode == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) {
            // Never forward SIM to this bike. The virtual device's changeInclination
            // signal supplies the adjusted grade to the shared slope-power model.
            if (newValue.size() >= 7 && autoResistance()) {
                if (!m_slopeControlEnabled) {
                    requestPower = -1;
                    lastPacketFromFTMS.clear();
                }
                m_slopeControlEnabled = true;
            }
            return;
        }
        if (opcode == FTMS_SET_TARGET_POWER || opcode == FTMS_SET_TARGET_RESISTANCE_LEVEL ||
            opcode == FTMS_SET_TARGET_INCLINATION || opcode == FTMS_RESET ||
            opcode == FTMS_STOP_PAUSE || opcode == FTMS_REQUEST_CONTROL) {
            stopBodytoneSlopePower();
        }
    }

    QSettings settings;
    bool power_sensor = !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                            .toString()
                            .startsWith(QStringLiteral("Disabled"));
    
    bool ergModeNotSupported = (requestPower > 0 && !ergModeSupported);
    bool isPowerCommand = (newValue.length() > 0 && (uint8_t)newValue.at(0) == FTMS_SET_TARGET_POWER);
    const bool raveSimulationCommand = ZIPRO_RAVE && newValue.length() >= 7 &&
        (uint8_t)newValue.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS;
    const bool raveResistanceCommand = ZIPRO_RAVE && newValue.length() >= 3 &&
        (uint8_t)newValue.at(0) == FTMS_SET_TARGET_RESISTANCE_LEVEL;

    // FTMS routing filter logic:
    // - Block simulation commands (0x11) when resistance_lvl_mode=true
    // - Allow power commands (0x05) only when no external power sensor (delta power system handles external sensors)
    bool allowPowerRouting = (!power_sensor && ergModeSupported && isPowerCommand);
    
    // Rave accepts simulation parameters: bypass the resistance-level filter
    // only for 0x11 and still honor the auto-resistance toggle.
    if (!autoResistance() ||
        (!raveSimulationCommand && ((resistance_lvl_mode && !allowPowerRouting) || ergModeNotSupported))) {
        if (raveResistanceCommand && autoResistance()) {
            // Convert incoming Zwift FTMS 0x04 tenths to QZ levels; physical
            // output from forceResistance() will be 0x11, never 0x04.
            const uint16_t rawResistance = static_cast<uint8_t>(newValue.at(1)) |
                (static_cast<uint16_t>(static_cast<uint8_t>(newValue.at(2))) << 8);
            changeResistance(qRound(rawResistance / 10.0));
        } else if (isPowerCommand && !ergModeSupported && resistance_lvl_mode && autoResistance() && newValue.length() > 2) {
            uint16_t power = (((uint8_t)newValue.at(1)) + (newValue.at(2) << 8));
            qDebug() << "routing power command through changePower() for resistance_lvl_mode bike, power:" << power;
            changePower(power);
        } else {
            qDebug() << "ignoring routing FTMS packet to the bike from virtualbike because of auto resistance OFF or resistance lvl mode is on or ergModeNotSupported"
                     << characteristic.uuid() << newValue.toHex(' ') << "ergModeNotSupported:" << ergModeNotSupported
                     << "resistance_lvl_mode:" << resistance_lvl_mode << "power_sensor:" << power_sensor << "isPowerCommand:" << isPowerCommand;
        }
        return;
    }

    QByteArray b = newValue;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();

    if (trainerControlPointAvailable()) {
        qDebug() << "routing FTMS packet to the bike from virtualbike" << characteristic.uuid() << newValue.toHex(' ');

        // D500V2 workaround: track request control (0x00) and start simulation (0x07) commands
        // If we receive simulation params (0x11) without start simulation, inject it first
        if (D500V2 && b.length() > 0) {
            uint8_t commandCode = (uint8_t)b.at(0);

            if (commandCode == FTMS_REQUEST_CONTROL) {
                // Command 0x00: Request Control - expect start simulation next
                awaiting_start_simulation_after_request_control = true;
                qDebug() << "D500V2 workaround: received REQUEST_CONTROL (0x00), now awaiting START_RESUME (0x07)";
            } else if (commandCode == FTMS_START_RESUME) {
                // Command 0x07: Start Resume - no longer awaiting
                awaiting_start_simulation_after_request_control = false;
                qDebug() << "D500V2 workaround: received START_RESUME (0x07), ready for simulation params";
            } else if (commandCode == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS && D500V2 && awaiting_start_simulation_after_request_control) {
                // Command 0x11: Set Simulation Params - but we're still awaiting start simulation
                // For D500V2, inject the start simulation command (0x07) first
                qDebug() << "D500V2 workaround: received SET_INDOOR_BIKE_SIMULATION_PARAMS (0x11) without START_RESUME, injecting 0x07 first";
                uint8_t startSimulation[] = {FTMS_START_RESUME};
                writeCharacteristic(startSimulation, sizeof(startSimulation), "injectWrite [D500V2 workaround: start simulation 0x07]", false, true);
                awaiting_start_simulation_after_request_control = false;
            }
        }

        // handling gears
        if (b.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS && (zwiftPlayService == nullptr || !gears_zwift_ratio)) {
            b = simulationFrameWithGears(b);

        } else if(b.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS && zwiftPlayService != nullptr && gears_zwift_ratio) {
            int16_t slope = (((uint8_t)b.at(3)) + (b.at(4) << 8));
            sendZwiftPlayInclination(((double)slope) / 100.0);
            return;
        } else if(b.at(0) == FTMS_SET_TARGET_POWER && !ergModeSupported) {
            qDebug() << "discarding";
            return;
        } else if(b.at(0) == FTMS_SET_TARGET_POWER && b.length() > 2) {
            // handling watt gain and offset for erg mode
            double watt_gain = settings.value(QZSettings::watt_gain, QZSettings::default_watt_gain).toDouble();
            double watt_offset = settings.value(QZSettings::watt_offset, QZSettings::default_watt_offset).toDouble();
            double bike_power_offset = settings.value(QZSettings::bike_power_offset, QZSettings::default_bike_power_offset).toDouble();

            if (watt_gain != 1.0 || watt_offset != 0 || bike_power_offset != 0) {
                uint16_t powerRequested = (((uint8_t)b.at(1)) + (b.at(2) << 8));
                qDebug() << "applying watt_gain/watt_offset from" << powerRequested;
                powerRequested = ((powerRequested / watt_gain) - watt_offset + bike_power_offset);
                qDebug() << "to" << powerRequested;

                b[1] = powerRequested & 0xFF;
                b[2] = powerRequested >> 8;
            }
        } else if(b.at(0) == FTMS_SET_TARGET_RESISTANCE_LEVEL && bikeResistanceGain != 1.0) {
            if(b.length() == 2) {
                uint8_t resistance = (uint8_t)b.at(1);
                qDebug() << "applying bikeResistanceGain to FTMS_SET_TARGET_RESISTANCE_LEVEL (1-byte) from" << resistance;
                resistance = (uint8_t)qRound(((double)resistance) * bikeResistanceGain);
                qDebug() << "to" << resistance;
                b[1] = resistance;
            } else if(b.length() >= 3) {
                uint16_t resistance = (((uint8_t)b.at(1)) + ((uint8_t)b.at(2) << 8));
                qDebug() << "applying bikeResistanceGain to FTMS_SET_TARGET_RESISTANCE_LEVEL (2-byte) from" << resistance;
                resistance = (uint16_t)qRound(((double)resistance) * bikeResistanceGain);
                qDebug() << "to" << resistance;
                b[1] = resistance & 0xFF;
                b[2] = resistance >> 8;
            }
        }
        // gears on erg mode is quite useless and it's confusing
        /* else if(b.at(0) == FTMS_SET_TARGET_POWER && b.length() > 2) {
            lastPacketFromFTMS.clear();
            for(int i=0; i<b.length(); i++)
                lastPacketFromFTMS.append(b.at(i));
            qDebug() << "lastPacketFromFTMS" << lastPacketFromFTMS.toHex(' ');
            int16_t power = (((uint8_t)b.at(1)) + (b.at(2) << 8));
            if (gears() != 0) {
                power += (gears() * 10);
            }
            b[1] = power & 0xFF;
            b[2] = power >> 8;
            qDebug() << "applying gears mod" << gears() << gearsZwiftRatio() << power;
        }*/

        if (FS_IB50 && !b.isEmpty() && b.at(0) == FTMS_SET_INDOOR_BIKE_SIMULATION_PARAMS) {
            lastFsIb50InclinationCommand = QDateTime::currentDateTime();
        }
        writeCharacteristic((uint8_t*)b.data(), b.length(), "injectWrite ", false, true);
    }
}

void ftmsbike::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    static bool connectedAndDiscoveredOk = false;
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + QStringLiteral(" ") + newValue.toHex(' '));

    if (uses16BitResistanceForDevice(bluetoothDevice.name()) &&
        gattWriteCharControlPointId.isValid() &&
        descriptor.handle() == gattWriteCharControlPointId
                                   .descriptor(QBluetoothUuid::ClientCharacteristicConfiguration)
                                   .handle() &&
        newValue == QByteArray::fromHex("0200")) {
        matrixControlPointIndicationsReady = true;
        qDebug() << "Matrix R30 XR FTMS 2AD9 indications enabled";
    }

    if (toputureFitShowMode && sender() == toputureFitShowService &&
        toputureFitShowNotify.isValid() &&
        descriptor.handle() == toputureFitShowNotify.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle() &&
        newValue == QByteArray::fromHex("0100")) {
        toputureFitShowSubscribed = true;
        emit debug(QStringLiteral("Toputure FitShow FFF1 notifications enabled"));
    }

    initRequest = true;
    if(!connectedAndDiscoveredOk) {
        connectedAndDiscoveredOk = true;
        emit connectedAndDiscovered();
    }    
}

void ftmsbike::descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    qDebug() << QStringLiteral("descriptorRead ") << descriptor.name() << descriptor.uuid() << newValue.toHex(' ');
}

void ftmsbike::characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    if (isWriting && !currentWriteWaitingForResponse && sender() == currentWriteService) {
        completeCurrentWrite();
    }

    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void ftmsbike::characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue) {
    qDebug() << QStringLiteral("characteristicRead ") << characteristic.uuid() << newValue.toHex(' ');
}

void ftmsbike::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));
    if (toputureFitShowMode)
        resetToputureFitShow();

#ifdef Q_OS_ANDROID
    QLowEnergyConnectionParameters c;
    c.setIntervalRange(24, 40);
    c.setLatency(0);
    c.setSupervisionTimeout(420);
    m_control->requestConnectionUpdate(c);
#endif

    initRequest = false;
    auto services_list = m_control->services();
    QBluetoothUuid ftmsService((quint16)0x1826);
    bool JK_fitness_577 = bluetoothDevice.name().toUpper().startsWith("DHZ-");
    for (const QBluetoothUuid &s : qAsConst(services_list)) {
        if ((JK_fitness_577 && s == ftmsService) || !JK_fitness_577) {
            QLowEnergyService *service = m_control->createServiceObject(s);
            if (!service) {
                qWarning() << QStringLiteral("createServiceObject returned null for service") << s;
                continue;
            }

            gattCommunicationChannelService.append(service);
            connect(service, &QLowEnergyService::stateChanged, this, &ftmsbike::stateChanged);
            service->discoverDetails();

            // watt bikes has the 6 as default gear value
            if(s == QBluetoothUuid(QStringLiteral("b4cc1223-bc02-4cae-adb9-1217ad2860d1")) && SS2K == false) {
                WATTBIKE = true;
                qDebug() << QStringLiteral("restoring gear 6 to watt bikes");
                setGears(6);
            }
        }
    }
}

void ftmsbike::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("ftmsbike::errorService") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void ftmsbike::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("ftmsbike::error") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

resistance_t ftmsbike::pelotonToBikeResistance(int pelotonResistance) {
    return (pelotonResistance * max_resistance) / 100;
}

void ftmsbike::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    QSettings settings;
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    {
        bluetoothDevice = device;
        if (TC_BIKE) {
            TC_BIKE = false;
            max_resistance = 100;
            resistance_lvl_mode = false;
            ergModeSupported = true;
            _ergTable.setCollectingEnabled(true);
        }
        tcAck = TcResistanceAck();
        JOROTO_JH30PRO = device.name().startsWith(QStringLiteral("JOROTO-JH30PRO"), Qt::CaseInsensitive);
        domyosGearBaselineValid = false;
        domyosAppSessionConnected = false;
        domyosReceivingAppResistance = false;
        domyosRecoveringControl = false;
        domyosRecoveryRequestAt = QDateTime();
        domyosRejectedTarget = -1;
        lastFsIb50Resistance = -1;
        lastFsIb50InclinationCommand = QDateTime();
        lastPhysicalGearResistance = -1;
        lastPhysicalGearControlCommand = QDateTime();
        lastPhysicalGearTarget = -1;
        lastPhysicalGearAutomaticBase = -1;
        lastPhysicalGearAutomaticBaseValid = false;
        desiredPhysicalResistance = -1;
        recentPhysicalResistanceCommands.clear();
        lastPhysicalResistanceWrite = QDateTime();
        lastPhysicalGearOtherControlCommand = QDateTime();
        physicalGearChangePending = false;
        if (bluetoothDevice.name().toUpper().startsWith("SUITO")) {
            qDebug() << QStringLiteral("SUITO found");
            max_resistance = 16;
        } else if ((bluetoothDevice.name().toUpper().startsWith("MAGNUS "))) {
            qDebug() << QStringLiteral("MAGNUS found");
            MAGNUS = true;
            resistance_lvl_mode = true;            
            ergModeSupported = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("DU30-"))) {
            qDebug() << QStringLiteral("DU30 found");
            max_resistance = 32;
            DU30_bike = true;
        } else if (useTcResistance(device.name(),
                       settings.value(QZSettings::force_resistance_instead_inclination,
                                      QZSettings::default_force_resistance_instead_inclination).toBool())) {
            qDebug() << QStringLiteral("TC-prefix FTMS bike found - using acknowledged resistance for software ERG");
            TC_BIKE = true;
            tcPowerSampleValid = false;
            _ergTable.setCollectingEnabled(false);
            tcFtmsOverlay = TcFtmsOverlay();
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 41;
        } else if ((bluetoothDevice.name().toUpper().startsWith("ICSE") && bluetoothDevice.name().length() == 4)) {
            qDebug() << QStringLiteral("ICSE found");
            ICSE = true;
            secondsToResetTimer = 15;
            autoResistanceEnable = false;  // Disable auto resistance for ICSE bikes
            qDebug() << QStringLiteral("ICSE: autoResistance disabled by default");
        } else if ((bluetoothDevice.name().toUpper().startsWith("DOMYOS"))) {
            qDebug() << QStringLiteral("DOMYOS found");
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 32;
            DOMYOS = true;
        } else if (bluetoothDevice.name().toUpper().startsWith("INCONDI S150I")) {
            qDebug() << QStringLiteral("inCondi S150i found - using resistance-level ERG emulation");
            INCONDI_S150I = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 24;
        } else if (bluetoothDevice.name().toUpper().startsWith("D500V2")) {
            qDebug() << QStringLiteral("D500V2 found - enabling workaround for start simulation command");
            D500V2 = true;           
        } else if ((bluetoothDevice.name().toUpper().startsWith("3G CARDIO RB"))) {
            qDebug() << QStringLiteral("_3G_Cardio_RB found");
            _3G_Cardio_RB = true;
        } else if((bluetoothDevice.name().toUpper().startsWith("SCH_190U"))) {
            qDebug() << QStringLiteral("SCH_190U found");
            SCH_190U = true;
            max_resistance = 100;
        } else if((bluetoothDevice.name().toUpper().startsWith("SCH_290R"))) {
            qDebug() << QStringLiteral("SCH_290R found");
            SCH_290R = true;
            max_resistance = 100;
        } else if(bluetoothDevice.name().toUpper().startsWith("D2RIDE")) {
            qDebug() << QStringLiteral("D2RIDE found");
            D2RIDE = true;
        } else if(bluetoothDevice.name().toUpper().startsWith("VFSPINBIKE")) {
            qDebug() << QStringLiteral("VFSPINBIKE found");
            VFSPINBIKE = true;
        } else if(bluetoothDevice.name().toUpper().startsWith("SMARTSPIN2K")) {
            qDebug() << QStringLiteral("SS2K found");
            SS2K = true;
        } else if(bluetoothDevice.name().toUpper().startsWith("DIRETO XR")) {
            qDebug() << QStringLiteral("DIRETO XR found");
            DIRETO_XR = true;
        } else if(bluetoothDevice.name().toUpper().startsWith("JFBK5.0") || bluetoothDevice.name().toUpper().startsWith("JFBK7.0")) {
            qDebug() << QStringLiteral("JFBK5.0 found");
            resistance_lvl_mode = true;
            ergModeSupported = false;
            JFBK5_0 = true;
            if (bluetoothDevice.name().compare(QStringLiteral("JFBK5.0R"), Qt::CaseInsensitive) == 0) {
                _ergTable.loadDefaultData(kHorizon5RDefaultErgData);
                _ergTable.setCadenceResistanceBandStep(5);
            }
        } else if((bluetoothDevice.name().toUpper().startsWith("BIKE-"))) {
            qDebug() << QStringLiteral("BIKE- found");
            BIKE_ = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("SMB1"))) {
            qDebug() << QStringLiteral("SMB1 found");
            SMB1 = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("SPAX-BK-"))) {
            qDebug() << QStringLiteral("SPAX-BK found");
            resistance_lvl_mode = true;
            ergModeSupported = false;
        } else if ((bluetoothDevice.name().toUpper().startsWith("LYDSTO"))) {
            qDebug() << QStringLiteral("LYDSTO found");
            LYDSTO = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("DMASUN-") && bluetoothDevice.name().toUpper().endsWith("-BIKE"))) {
            qDebug() << QStringLiteral("DMASUN bike found");
            DMASUN = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("SL010-"))) {
            qDebug() << QStringLiteral("SL010 found");
            SL010 = true;
            max_resistance = 25;
            resistance_lvl_mode = true;
            ergModeSupported = false;
        } else if ((bluetoothDevice.name().toUpper().startsWith("REEBOK"))) {
            qDebug() << QStringLiteral("REEBOK found");
            REEBOK = true;
            max_resistance = 32;
            resistance_lvl_mode = true;
            ergModeSupported = false;
        } else if ((bluetoothDevice.name().toUpper().startsWith("RAVE"))) {
            qDebug() << QStringLiteral("Zipro Rave found");
            max_resistance = 32;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            ZIPRO_RAVE = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("TITAN 7000"))) {
            qDebug() << QStringLiteral("Titan 7000 found");
            TITAN_7000 = true;
        } else if (bluetoothDevice.name().toUpper().startsWith(QStringLiteral("R200 "))) {
            qDebug() << QStringLiteral("CYCPLUS R200 found");
            CYCPLUS_R200 = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith("T2 "))) {
            qDebug() << QStringLiteral("T2 found");
            T2 = true;
        } else if ((bluetoothDevice.name().toUpper().startsWith(QStringLiteral("FIT-BK-")))) {
            qDebug() << QStringLiteral("FIT-BK found");
            FIT_BK = true;
            ergModeSupported = false; // this bike doesn't have ERG mode natively
        } else if ((bluetoothDevice.name().toUpper().startsWith(QStringLiteral("EXPERT-SX9")))) {
            qDebug() << QStringLiteral("EXPERT-SX9 found");
            EXPERT_SX9 = true;
            ergModeSupported = false; // this bike doesn't have ERG mode natively            
        } else if (((bluetoothDevice.name().toUpper().startsWith("YS_G1MPLUS")))) {
            qDebug() << QStringLiteral("YS_G1MPLUS found");
            YS_G1MPLUS = true;
            max_resistance = 100;
        } else if (bluetoothDevice.name().toUpper().startsWith(QStringLiteral("PM5"))) {
            PM5 = true;
            qDebug() << QStringLiteral("PM5 found");
        } else if(device.name().toUpper().startsWith(QStringLiteral("THINK X")) || device.name().toUpper().startsWith(QStringLiteral("THINK-"))) {
            THINK_X = true;
            qDebug() << "THINK X workaround enabled!";
        } else if(device.name().toUpper().startsWith(QStringLiteral("WLT8828"))) {
            qDebug() << QStringLiteral("WLT8828 found");
            WLT8828 = true;
            max_resistance = 100;
            resistance_lvl_mode = true;
            ergModeSupported = false; // this bike doesn't have ERG mode natively
        } else if(device.name().toUpper().startsWith("VANRYSEL-HT")) {
            qDebug() << QStringLiteral("VANRYSEL-HT found");
            VANRYSEL_HT = true;
        } else if(device.name().toUpper().startsWith("MRK-S26C-")) {
            qDebug() << QStringLiteral("MRK-S26C found");
            MRK_S26C = true;
        } else if (isMerachS29C(device.name())) {
            qDebug() << QStringLiteral("MRK-S29C found");
            resistance_lvl_mode = true;
        } else if(device.name().toUpper().startsWith("MRK-S28-")) {
            qDebug() << QStringLiteral("MRK-S28 found");
            MRK_S28 = true;
            resistance_lvl_mode = true;
        } else if(device.name().toUpper().startsWith("MRK-S36C-")) {
            qDebug() << QStringLiteral("MRK-S36C found");
            MRK_S36C = true;
            resistance_lvl_mode = true;
            ergModeSupported = false; // this bike doesn't have ERG mode natively, target power must be converted to resistance
        } else if (device.name().toUpper().startsWith("HS-5000L")) {
            qDebug() << QStringLiteral("HS-5000L found");
            HS_5000L = true;
        } else if(device.name().toUpper().startsWith("HAMMER")) {
            qDebug() << QStringLiteral("HAMMER found");
            HAMMER = true;
        } else if(device.name().toUpper().startsWith("H9115 LYON")) {
            qDebug() << QStringLiteral("H9115 LYON found");
            H9115 = true;
        } else if (device.name().toUpper().endsWith(QStringLiteral("DRUMFIT"))) {
            const QString drumFitPrefix = device.name().left(device.name().length() - QStringLiteral("DRUMFIT").length());
            bool numericPrefix = !drumFitPrefix.isEmpty();
            for (const QChar character : drumFitPrefix) {
                if (!character.isDigit()) {
                    numericPrefix = false;
                    break;
                }
            }
            if (numericPrefix) {
                qDebug() << QStringLiteral("DRUMFIT found");
                DRUMFIT = true;
                max_resistance = 32;
                resistance_lvl_mode = true;
                ergModeSupported = true;
            }
        } else if(device.name().toUpper().startsWith("YPBM") && device.name().length() == 10) {
            qDebug() << QStringLiteral("YPBM found");
            YPBM = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 32;
        } else if(device.name().toUpper().startsWith("TOPUTURE TBE5") ||
                  device.name().toUpper().startsWith("TOPUTURE TEB5")) {
            qDebug() << QStringLiteral("TOPUTURE TEB5 found");
            TOPUTURE_TEB5 = true;
            toputureFitShowMode = usesToputureFitShowForDevice(device.name(),
                settings.value(QZSettings::toputure_teb5_fitshow,
                               QZSettings::default_toputure_teb5_fitshow).toBool());
            if (toputureFitShowMode) {
                resistance_lvl_mode = true;
                resetToputureFitShow();
                qDebug() << "Toputure TEB5 FitShow control enabled";
            }
            max_resistance = 32;
            ergModeSupported = false;
            Resistance = 1;
        } else if(device.name().toUpper().startsWith("SPORT01")) {
            qDebug() << QStringLiteral("SPORT01 found");
            SPORT01 = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 10;
            Resistance = 1; // Initialize resistance to 1 for SPORT01
        } else if(device.name().toUpper().startsWith("MOKFITNESS-")) {
            qDebug() << QStringLiteral("MOKFITNESS found");
            MOK_FITNESS = true;
            max_resistance = 32;
            ergModeSupported = false; // this bike doesn't have ERG mode natively
        } else if(device.name().toUpper().startsWith("TX-500MB IRON")) {
            qDebug() << QStringLiteral("TX-500MB IRON found - enabling manual resistance mode");
            TX_500MB_IRON = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            Resistance = 1;
            max_resistance = cscbike::customResistanceMax();
        } else if (isSmartBikeThreeDigitName(device.name())) {
            qDebug() << QStringLiteral("SMARTBIKE-### found");
            SMARTBIKE_3DIGIT = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            Resistance = 1;
            max_resistance = cscbike::customResistanceMax();
        } else if(device.name().toUpper().startsWith("FS-SB-RCR")) {
            qDebug() << QStringLiteral("FS-SB-RCR found - keeping native resistance levels");
            FS_SB_RCR = true;
        } else if (device.name().toUpper().startsWith("GB3.0-")) {
            // GB3.0 advertises target power, but 0x05 does not change resistance.
            // Its tested 0x04 commands use the generic two-byte resistance-level format.
            qDebug() << QStringLiteral("Gymstick GB3.0 found - using FTMS resistance-level control");
            resistance_lvl_mode = true;
            ergModeSupported = false;
        } else if(device.name().toUpper().startsWith("FS-YK-")) {
            qDebug() << QStringLiteral("FS-YK- found");
            FS_YK = true;
            resistance_lvl_mode = true;
            ergModeSupported = false; // this bike doesn't have ERG mode natively
            max_resistance = 24;
        } else if (device.name().compare(QStringLiteral("FS-IB50"), Qt::CaseInsensitive) == 0) {
            qDebug() << QStringLiteral("FS-IB50 found");
            FS_IB50 = true;
            max_resistance = 32;
        } else if(device.name().compare(QStringLiteral("S18"), Qt::CaseInsensitive) == 0) {
            qDebug() << QStringLiteral("S18 found");
            S18 = true;
            max_resistance = 24;
        } else if(device.name().toUpper().startsWith("SPEEDRACEX")) {
            qDebug() << QStringLiteral("SpeedRaceX found");
            SPEEDRACEX = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 32;
            _ergTable.loadDefaultData(kSpeedRaceXDefaultErgData);
        } else if (device.name().toUpper().startsWith("USDC-D700-")) {
            qDebug() << QStringLiteral("USDC-D700 found");
            USDC_D700 = true;
            resistance_lvl_mode = true;
        } else if (device.name().toUpper().startsWith("WLT-BK-")) {
            qDebug() << QStringLiteral("WLT-BK found");
            WLT_BK = true;
            max_resistance = 24;
        } else if (device.name().toUpper().startsWith("ICONSOLE+")) {
            qDebug() << QStringLiteral("iConsole+ found as FTMS bike - probing native ERG support");
            resistance_lvl_mode = false;
            ergModeSupported = true;
            max_resistance = 24;
        } else if (device.name().compare(QStringLiteral("Tunturi E50-168"), Qt::CaseInsensitive) == 0) {
            qDebug() << QStringLiteral("Tunturi E50-168 found - enabling direct resistance and distance workaround");
            TUNTURI_E50_168 = true;
            resistance_lvl_mode = true;
            max_resistance = 48;
        } else if (device.name().toUpper().startsWith(QStringLiteral("B94"))) {
            qDebug() << QStringLiteral("SOLE B94 found - sending resistance level in 0.1 units");
            SOLE_B94 = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 20;
        } else if (isDyacoModelName(device.name(), dyacoFtmsBikes())) {
            // The vendor app sends Set Target Resistance Level as level x 10 (0.1 units, as in the FTMS spec)
            qDebug() << QStringLiteral("Dyaco FTMS bike found - sending resistance level in 0.1 units");
            DYACO_BIKE = true;
            resistance_lvl_mode = true;
            ergModeSupported = false; // the app never sends target power or simulation parameters
        } else if (device.name().toUpper().startsWith(QStringLiteral("VIFHTR"))) {
            qDebug() << QStringLiteral("VIFHTR found - using 32-level resistance control in 0.1 units");
            VIFHTR = true;
            resistance_lvl_mode = true;
            ergModeSupported = false;
            max_resistance = 32;
        }


        if(settings.value(QZSettings::force_resistance_instead_inclination, QZSettings::default_force_resistance_instead_inclination).toBool()) {
            resistance_lvl_mode = true;
        }

        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &ftmsbike::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &ftmsbike::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &ftmsbike::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &ftmsbike::controllerStateChanged);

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

bool ftmsbike::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

void ftmsbike::setWheelDiameter(double diameter) {
    uint8_t write[] = {FTMS_SET_WHEEL_CIRCUMFERENCE, 0x00, 0x00};

    diameter = diameter * 10.0;

    write[1] = ((uint16_t)diameter) & 0xFF;
    write[2] = ((uint16_t)diameter) >> 8;

    writeCharacteristic(write, sizeof(write), QStringLiteral("setWheelCircumference ") + QString::number(diameter));
}

uint16_t ftmsbike::watts() {
    if (currentCadence().value() == 0 && !VANRYSEL_HT) {
        return 0;
    }

    if (isManualResistanceBike() && manualResistancePowerAdjustmentActive &&
        (SMARTBIKE_3DIGIT || cscbike::useCustomResistancePowerTable())) {
        return cscbike::customResistanceAdjustedWatts(currentCadence().value(), manualResistanceTarget);
    }

    return m_watt.value();
}

void ftmsbike::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        qDebug() << QStringLiteral("trying to connect back again...");
        lastPacketFromFTMS.clear();
        if (TC_BIKE) {
            writeTimeoutTimer->stop();
            writeQueue.clear();
            currentWriteService = nullptr;
            currentWriteWaitingForResponse = isWriting = false;
            tcAck = TcResistanceAck();
            tcFtmsOverlay = TcFtmsOverlay();
            native_resistance_received = false;
            tcPowerSampleValid = false;
            _ergTable.setCollectingEnabled(false);
            requestResistance = -1;
        }
        if (toputureFitShowMode)
            resetToputureFitShow();
        if (domyosKnobEnabled()) {
            domyosGearBaselineValid = false;
            domyosAppSessionConnected = false;
            lastPhysicalGearResistance = -1;
            lastPhysicalGearTarget = -1;
            desiredPhysicalResistance = -1;
            lastPhysicalGearAutomaticBaseValid = false;
            recentPhysicalResistanceCommands.clear();
            lastPhysicalResistanceWrite = QDateTime();
            physicalGearChangePending = false;
        }
        domyosRecoveringControl = false;
        domyosRecoveryRequestAt = QDateTime();
        domyosRejectedTarget = -1;
        initDone = false;
        zwiftPlayInitQueued = false;
        gearInclinationSent = false;
        if (R200_nativeGearObserved) {
            // The trainer can reset its native gear after reconnecting.
            R200_nativeGearObserved = false;
            m_gears = 0;
            lastGearValue = 0;
            if (homeform::singleton()) {
                homeform::singleton()->updateGearsValue();
            }
        }
        if (usesSlopePowerForDevice(bluetoothDevice.name()))
            stopBodytoneSlopePower();
        connectBackLater();
    }
}

// Only the gear command of the Zwift Play service carries a ratio of the table, see update(). Without it the gear is an
// offset of the slope or the resistance
bool ftmsbike::usesGearTable() const {
    QSettings settings;
    return !toputureFitShowMode && zwiftPlayServiceAvailable() &&
           settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
}

double ftmsbike::maxGears() {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
    bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();

    if(gears_custom_table_enabled) {
        return 24;
    } else if((zwiftPlayService != nullptr) && gears_zwift_ratio) {
        wheelCircumference::GearTable g;
        return g.maxGears;
    } else if(WATTBIKE) {
        return 22;
    } else {
        return 9999.0;
    }
}

double ftmsbike::minGears() {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
    bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();

    if(gears_custom_table_enabled) {
        return 1;
    } else if((zwiftPlayService != nullptr) && gears_zwift_ratio ) {
        return 1;
    } else if(WATTBIKE) {
        return 1;
    } else {
        return -9999.0;
    }
}
