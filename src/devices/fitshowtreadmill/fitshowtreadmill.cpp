#include "fitshowtreadmill.h"
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif
#include "virtualdevices/virtualtreadmill.h"
#include "homeform.h"
#include "trainprogram.h"
#include <QBluetoothLocalDevice>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <chrono>

using namespace std::chrono_literals;

#define BLE_SERIALOUTPUT_MAXSIZE 25

fitshowtreadmill::fitshowtreadmill(uint32_t pollDeviceTime, bool noConsole, bool noHeartService, double forceInitSpeed,
                                   double forceInitInclination) {
    Q_UNUSED(noConsole)

    m_fsResumeClock.start();
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    this->noHeartService = noHeartService;

    if (forceInitSpeed > 0) {
        lastSpeed = forceInitSpeed;
    }

    if (forceInitInclination > 0) {
        lastInclination = forceInitInclination;
    }
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    h = new lockscreen();
#endif

    refresh = new QTimer(this);
    initDone = false;
    QSettings settings;
    anyrun = settings.value(QZSettings::fitshow_anyrun, QZSettings::default_fitshow_anyrun).toBool();
    truetimer = settings.value(QZSettings::fitshow_truetimer, QZSettings::default_fitshow_truetimer).toBool();
    connect(refresh, &QTimer::timeout, this, &fitshowtreadmill::update);
    refresh->start(pollDeviceTime);
}

fitshowtreadmill::~fitshowtreadmill() {
    if (refresh) {
        refresh->stop();
        delete refresh;
    }
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    if (h)
        delete h;
#endif
}

void fitshowtreadmill::scheduleWrite(const uint8_t *data, uint8_t data_len, const QString &info) {
    m_writeQueue.enqueue(data, data_len, std::string(info.toUtf8().constData()));
}

void fitshowtreadmill::writeCharacteristic(const uint8_t *data, uint8_t data_len, const QString &info) {
    QEventLoop loop;
    QTimer timeout;

    connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, &loop, &QEventLoop::quit);
    timeout.singleShot(300ms, &loop, &QEventLoop::quit);

    if (writeBuffer) {
        delete writeBuffer;
    }
    writeBuffer = new QByteArray((const char *)data, data_len);

    if (!info.isEmpty()) {
        emit debug(QStringLiteral(" >>") + writeBuffer->toHex(' ') + QStringLiteral(" // ") + info);
    }

    if (gattWriteCharacteristic.properties() & QLowEnergyCharacteristic::WriteNoResponse) {
        gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer,
                                                             QLowEnergyService::WriteWithoutResponse);
    } else {
        gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic, *writeBuffer);
    }

    loop.exec();

    if (timeout.isActive() == false) {
        emit debug(QStringLiteral(" exit for timeout"));
    }
}

void fitshowtreadmill::noteQueuedWrite(const uint8_t *payload, size_t len) {
    m_writeQueue.noteDispatched(payload, len);
    if (m_workoutStartOwner && len >= 2 && payload[0] == FITSHOW_SYS_CONTROL &&
        payload[1] == FITSHOW_CONTROL_STOP) {
        cancelWorkoutStart();
    }
    if (m_workoutStartOwner && m_workoutStartAt < 0 && len == 10 &&
        payload[0] == FITSHOW_SYS_CONTROL && payload[1] == FITSHOW_CONTROL_READY_OR_START) {
        m_workoutStartAt = m_fsResumeClock.elapsed();
        m_workoutCountdown = -1;
    }
    // Bind motion evidence to the positive speed actually sent after this Start.
    if (m_workoutStartOwner && m_workoutStartAt >= 0 && len >= 2 &&
        payload[0] == FITSHOW_SYS_CONTROL && payload[1] == FITSHOW_CONTROL_TARGET_OR_RUN) {
        if (len != 4 || payload[2] == 0 ||
            (m_workoutBootstrapSpeed >= 0 && m_workoutBootstrapSpeed != payload[2])) {
            cancelWorkoutStart();
        } else if (m_workoutBootstrapSpeed < 0) {
            m_workoutBootstrapSpeed = payload[2];
        }
    }
    if (m_fsAwaitingResumeStart && m_fsResumeStartAt < 0 &&
        m_writeQueue.headDispatched(FITSHOW_CONTROL_RESUME_V11))
        m_fsResumeStartAt = m_fsResumeClock.elapsed();
}

bool fitshowtreadmill::checkIncomingPacket(const uint8_t *data, uint8_t data_len) const {
    if (data_len >= 4 && data[0] == FITSHOW_PKT_HEADER && data[data_len - 1] == FITSHOW_PKT_FOOTER) {
        int n4 = 0;
        int n5 = 1;
        int n6 = data_len - 2;

        while (true) {
            if (n5 >= n6) {
                break;
            }
            n4 ^= data[n5];
            ++n5;
        }
        return n4 == data[n6];
    } else
        return false;
}

bool fitshowtreadmill::writePayload(const uint8_t *array, uint8_t size, const QString &info) {
    if (size + 3 > BLE_SERIALOUTPUT_MAXSIZE) {
        return false;
    }
    uint8_t array2[BLE_SERIALOUTPUT_MAXSIZE];
    array2[0] = FITSHOW_PKT_HEADER;
    uint8_t n = 0, i = 0;
    while (i < size) {
        array2[i + 1] = array[i];
        n ^= array[i++];
    }
    array2[size + 1] = n;
    array2[size + 2] = FITSHOW_PKT_FOOTER;
    noteQueuedWrite(array, size);
    writeCharacteristic(array2, size + 3, info);
    return true;
}

double fitshowtreadmill::forceSpeedOrIncline(double requestSpeed, double requestIncline, bool sendOnce, bool workoutTarget) {
    if (MAX_SPEED > 0) {
        QSettings settings;
        // the treadmill send the speed in miles always
        double miles = 1;
        if (settings.value(QZSettings::fitshow_treadmill_miles, QZSettings::default_fitshow_treadmill_miles).toBool())
            miles = 1.60934;
        requestSpeed /= miles;
        requestSpeed *= 10.0;
        if (requestSpeed >= MAX_SPEED) {
            requestSpeed = MAX_SPEED;
        } else if (requestSpeed <= MIN_SPEED) {
            requestSpeed = MIN_SPEED;
        }
        if (requestIncline >= MAX_INCLINE) {
            requestIncline = MAX_INCLINE;
        } else if (requestIncline <= MIN_INCLINE) {
            requestIncline = MIN_INCLINE;
        }

        uint8_t writeIncline[] = {FITSHOW_SYS_CONTROL, FITSHOW_CONTROL_TARGET_OR_RUN, (uint8_t)(requestSpeed + 0.5),
                                  (uint8_t)(int)(requestIncline * (noblepro_connected ? 2.0 : 1.0))};
        const QString info = QStringLiteral("forceSpeedOrIncline speed=") + QString::number(requestSpeed) +
                             QStringLiteral(" incline=") + QString::number(requestIncline);
        if (sendOnce)
            writePayload(writeIncline, sizeof(writeIncline), info);
        else if (workoutTarget)
            m_writeQueue.enqueue(writeIncline, sizeof(writeIncline), std::string(info.toUtf8().constData()), true);
        else
            scheduleWrite(writeIncline, sizeof(writeIncline), info);
        // Return the encoded field in physical km/h, after all wire clamping and rounding.
        return (writeIncline[2] / 10.0) * miles;
    }
    return -1;
}

void fitshowtreadmill::cancelPendingStartTarget(const QString &reason) {
    m_startupCommandedSpeed = -1;
    m_startupCommandedAt = -1;
    cancelWorkoutStart();
    if (m_fsAwaitingResumeStart)
        discardQueuedFsControl(FITSHOW_CONTROL_RESUME_V11);
    m_fsAwaitingResumeStart = false;
    m_fsResumeStartObserved = false;
    m_fsResumeStartAt = -1;
    if (!m_startSpeedGate.waitingForRunning())
        return;

    emit debug(QStringLiteral("FitShow startup: discarding deferred speed/incline (%1)").arg(reason));
    requestSpeed = -1;
    requestInclination = -100;
    m_runnController.reset();
    m_startSpeedGate.cancel();
}

void fitshowtreadmill::clearStartupSession(bool cancelControls) {
    if (!m_startupSessionPending)
        return;
    ++m_startupSessionGeneration;
    m_startupSessionPending = false;
    QObject::disconnect(m_startupOwnerDestroyed);
    m_startupSessionOwner.clear();
    if (cancelControls) {
        m_writeQueue.cancelWorkoutTarget();
        m_workoutQueuedInclination = -100;
        requestInclination = -100;
        m_startupCommandedSpeed = -1;
        m_startupCommandedAt = -1;
        m_runnController.reset();
    }
}

void fitshowtreadmill::invalidateWorkoutSession(QObject *owner) {
    if (m_startupSessionPending && m_startupSessionOwner == owner)
        cancelWorkoutStart();
}

bool fitshowtreadmill::startupSessionInvalid() const {
    if (!m_startupSessionPending)
        return false;
    auto *program = qobject_cast<trainprogram *>(m_startupSessionOwner.data());
    return !m_startupSessionOwner || (program && (!program->enabled ||
           (m_startupCommandedSpeed >= 0 && !program->isStarted())));
}

void fitshowtreadmill::cancelWorkoutStart(WorkoutStartEnd reason) {
    QPointer<QObject> observer = m_workoutStartObserver;
    if (reason != WorkoutStartEnd::Released)
        clearStartupSession(true);
    if (m_workoutStartOwner && reason == WorkoutStartEnd::Expired)
        emit debug(QStringLiteral("WARNING: FitShow first workout target suppressed; timeout leaves control ownership uncertain. Set speed manually."));
    else if (m_workoutStartOwner && reason == WorkoutStartEnd::SensorMoved)
        emit debug(QStringLiteral("FitShow staged workout target cancelled: external sensor moved."));
    if (m_workoutStartOwner && (reason == WorkoutStartEnd::Expired || reason == WorkoutStartEnd::SensorMoved))
        requestInclination = -100; // An abandoned initial target must not escape through normal control.
    m_workoutStartOwner.clear();
    m_workoutStartSpeed = -1;
    m_workoutStartAt = -1;
    m_workoutArmedAt = -1;
    m_workoutMotionAt = -1;
    m_workoutCountdown = 0;
    m_workoutBootstrapSpeed = -1;
    m_workoutPreviousSpeed = -1;
    if (reason == WorkoutStartEnd::Superseded)
        m_workoutStartObserver.clear();
    if (observer)
        emit workoutStartEnded(observer, reason);
}

bool fitshowtreadmill::stageWorkoutStart(QObject *owner, double speed) {
    cancelWorkoutStart();
    if (!fs_connected || !owner || IS_RUNNING || !transportConnected() || !transportReady() ||
        requestStart == -1 || requestStop != -1 || requestPause != -1 || requestSpeed != -1 ||
        m_writeQueue.hasPendingMotionControl() || !autoResistanceEnable ||
        !std::isfinite(speed) || speed <= 0)
        return false;
    m_workoutStartOwner = owner;
    m_workoutStartObserver = owner;
    m_startupSessionOwner = owner;
    m_startupSessionPending = true;
    const quint64 generation = ++m_startupSessionGeneration;
    m_startupOwnerDestroyed = connect(owner, &QObject::destroyed, this, [this, generation] {
        if (m_startupSessionPending && m_startupSessionGeneration == generation) {
            m_workoutStartObserver.clear(); // Never signal a partially destroyed program.
            cancelWorkoutStart();
        }
    });
    m_workoutStartSpeed = speed;
    m_workoutArmedAt = m_fsResumeClock.elapsed();
    return true;
}

bool fitshowtreadmill::workoutStartRecoveryAllowed() {
    return autoResistanceEnable && transportConnected() && transportReady() &&
           requestStop == -1 && requestPause == -1 && !isPaused();
}

bool fitshowtreadmill::releaseWorkoutStart(QObject *owner, double speed) {
    const qint64 now = m_fsResumeClock.elapsed();
    if (!m_workoutStartOwner || m_workoutStartOwner != owner || speed != m_workoutStartSpeed ||
        !autoResistanceEnable || !transportConnected() || !transportReady() ||
        requestStop != -1 || requestPause != -1 || isPaused()) {
        cancelWorkoutStart();
        return false;
    }
    if (m_workoutArmedAt < 0 || now < m_workoutArmedAt || now - m_workoutArmedAt > 15000) {
        cancelWorkoutStart(WorkoutStartEnd::Expired);
        return false;
    }
    if (m_workoutStartAt < 0)
        return false;
    if (now < m_workoutStartAt || now - m_workoutStartAt > 15000) {
        cancelWorkoutStart(WorkoutStartEnd::Expired);
        return false;
    }
    if (m_workoutCountdown != 1 || m_workoutMotionAt < 0 || now < m_workoutMotionAt ||
        now - m_workoutMotionAt > 1500 || CURRENT_STATUS != FITSHOW_STATUS_RUNNING ||
        !m_writeQueue.isEmpty())
        return false;
    treadmill::changeSpeed(speed);
    const double target = requestSpeed;
    requestSpeed = -1;
    // Closed-loop feedback cannot identify a newer physical console target.
    // Defer feedback until the one-shot target is acknowledged and converges.
    m_runnController.reset();
    if (target >= 0 && MAX_SPEED > 0) {
        m_workoutStartOwner.clear(); // the target write must not supersede itself
        m_workoutQueuedInclination = -100;
        const double encodedSpeed = forceSpeedOrIncline(target, rawInclination.value(), false, true);
        emit debug(QStringLiteral("FitShow startup: target queued for one write; delivery and application are unconfirmed; automatic correction deferred"));
        m_startupCommandedSpeed = encodedSpeed;
        m_startupTargetAcknowledged = false;
        m_startupPreviousMotorSpeed = rawSpeed.value();
        m_startupCommandedAt = now;
        m_startupStableSamples = 0;
        m_startupTelemetryAt = -1;
        cancelWorkoutStart(WorkoutStartEnd::Released);
        return true;
    }
    cancelWorkoutStart();
    return false;
}

bool fitshowtreadmill::supportsFsPauseV11() const {
    return fs_connected && bluetoothDevice.name().startsWith(QStringLiteral("FS-"), Qt::CaseInsensitive) &&
           IS_PAUSE && !merach_t12_connected;
}

bool fitshowtreadmill::useFsResumeV11() const {
    return supportsFsPauseV11() && CURRENT_STATUS == FITSHOW_STATUS_PAUSED;
}

void fitshowtreadmill::queueStartCommand(bool resumeV11) {
    if (resumeV11) {
        const uint8_t resume[] = {FITSHOW_SYS_CONTROL, FITSHOW_CONTROL_RESUME_V11};
        scheduleWrite(resume, sizeof(resume), QStringLiteral("resume tape"));
    } else {
        const uint8_t start[] = {
            FITSHOW_SYS_CONTROL, FITSHOW_CONTROL_READY_OR_START,
            (FITSHOW_TREADMILL_SPORT_ID >> 0) & 0xFF,
            (FITSHOW_TREADMILL_SPORT_ID >> 8) & 0xFF,
            (FITSHOW_TREADMILL_SPORT_ID >> 16) & 0xFF,
            (FITSHOW_TREADMILL_SPORT_ID >> 24) & 0xFF,
            FITSHOW_SYS_MODE_NORMAL, 0x00, 0x00, 0x00
        };
        scheduleWrite(start, sizeof(start), QStringLiteral("init_start"));
    }
}

void fitshowtreadmill::discardQueuedFsControl(uint8_t command) {
    m_writeQueue.removeControl(command);
}

void fitshowtreadmill::cancelQueuedMotion() {
    m_startupCommandedSpeed = -1;
    m_startupCommandedAt = -1;
    m_writeQueue.cancelMotion();
    m_runnController.reset();
    m_workoutQueuedInclination = -100;
    requestStart = -1;
    requestSpeed = -1;
    requestInclination = -100;
}

void fitshowtreadmill::startTape() {
    pauseFallbackAllowed = false;
    cancelPendingPause(QStringLiteral("start requested"));
    emit debug(QStringLiteral("starting..."));
    if (lastSpeed == 0.0)
        lastSpeed = 0.5;

    // A superseded v1.1 Pause must not remain ahead of an explicit Start.
    if (supportsFsPauseV11())
        discardQueuedFsControl(FITSHOW_CONTROL_PAUSE_V11);

    const bool resumeV11 = useFsResumeV11();
    if (m_workoutStartOwner) {
        if (resumeV11)
            cancelWorkoutStart();
    }
    const bool fsResume = prepareFsResume();
    m_startSpeedGate.startSent();
    m_fsAwaitingResumeStart = resumeV11;
    m_fsResumeStartObserved = false;
    m_fsResumeStartAt = -1;
    queueStartCommand(resumeV11);
    // Do not reinitialise a genuine pause or send a zero incline on resume.
    if (!resumeV11)
        forceSpeedOrIncline(fsResume ? 0.5 : lastSpeed, lastInclination);
    emit debug(QStringLiteral("FitShow startup: waiting for RUNNING before applying workout speed"));
    lastStart = QZClock::currentMSecsSinceEpoch();
    requestStart = -1;
    emit tapeStarted();
}

void fitshowtreadmill::expireFsResumeStart(qint64 now) {
    if (m_fsAwaitingResumeStart && m_fsResumeStartAt >= 0 &&
        (now < m_fsResumeStartAt || now - m_fsResumeStartAt > 15000)) {
        cancelPendingStartTarget(QStringLiteral("v1.1 resume status timeout"));
        clearFsResume();
    }
}

void fitshowtreadmill::queueStopOrPause(bool pauseRequested) {
    pauseFallbackAllowed = pauseRequested;
    const uint8_t command = fitshowStopCommand(pauseRequested, merach_t12_connected, supportsFsPauseV11());
    const bool sendStop = command == FITSHOW_CONTROL_STOP;
    lastStop = QZClock::currentMSecsSinceEpoch();
    emit debug(sendStop ? QStringLiteral("stopping...") : QStringLiteral("pausing..."));
    if (pauseRequested)
        m_writeQueue.enqueuePause(merach_t12_connected, supportsFsPauseV11());
    else {
        cancelQueuedMotion();
        m_writeQueue.enqueueStop();
    }
}

void fitshowtreadmill::clearFsResume() {
    m_fsResume.cancel();
    m_fsPauseAt = -1;
    m_fsSawStopping = false;
    m_fsAppResume = false;
    m_fsV11EndResumeAt = -1;
    if (m_fsRestoreSpeedAt >= 0) {
        if (requestSpeed == m_fsRestoreSpeed)
            requestSpeed = -1;
        m_fsRestoreSpeedAt = -1;
        m_fsRestoreSpeed = -1;
    }
}

void fitshowtreadmill::expireFsPause(qint64 now) {
    // A snapshot from a long-abandoned pause must never affect a later start.
    if (m_fsPauseAt >= 0 && (now < m_fsPauseAt || now - m_fsPauseAt > 15 * 60 * 1000))
        clearFsResume();
}

bool fitshowtreadmill::prepareFsResume() {
    const bool fsResume = fs_connected && m_fsHadPause;
    if (fs_connected) {
        const qint64 now = m_fsResumeClock.elapsed();
        expireFsPause(now);
        if (requestSpeed != -1)
            clearFsResume();
        else {
            m_fsResume.statusResume(now);
            m_fsAppResume = fsResume;
        }
        m_fsHadPause = false;
    }
    return fsResume;
}

void fitshowtreadmill::start() {
    m_writeQueue.cancelWorkoutTarget();
    if (m_startupCommandedSpeed >= 0)
        requestInclination = -100;
    m_startupCommandedSpeed = -1;
    m_workoutQueuedInclination = -100;
    m_runnController.reset();
    cancelWorkoutStart();
    treadmill::start();
}

void fitshowtreadmill::stopWhenIdle() {
    if (fs_connected && (m_workoutStartOwner || m_startupSessionPending))
        stop(false);
}

void fitshowtreadmill::setPaused(bool paused) {
    if (paused) {
        if (m_startupCommandedSpeed >= 0)
            requestInclination = -100;
        m_startupCommandedSpeed = -1;
        m_writeQueue.cancelWorkoutTarget();
        m_runnController.reset();
        m_workoutQueuedInclination = -100;
        cancelWorkoutStart();
    }
    treadmill::setPaused(paused);
}

void fitshowtreadmill::setAutoResistance(bool value) {
    if (!value && autoResistanceEnable) {
        if (m_startupCommandedSpeed >= 0)
            requestInclination = -100;
        m_startupCommandedSpeed = -1;
        if (m_writeQueue.cancelWorkoutTarget()) {
            m_workoutQueuedInclination = -100;
            m_runnController.reset();
        }
        cancelWorkoutStart();
    }
    treadmill::setAutoResistance(value);
}

void fitshowtreadmill::changeSpeed(double speed) {
    if (m_startupCommandedSpeed >= 0) {
        requestInclination = -100;
        m_workoutQueuedInclination = -100;
        emit debug(QStringLiteral("FitShow startup: dropping deferred incline after speed override"));
    }
    if (m_writeQueue.cancelWorkoutTarget() && requestInclination == -100)
        requestInclination = m_workoutQueuedInclination;
    m_workoutQueuedInclination = -100;
    cancelWorkoutStart();
    // A later explicit or workout target always takes precedence.
    // Keep an already confirmed startup gate while a newer target replaces
    // the saved speed; transient END frames must not discard that target.
    const qint64 transitionAt = m_startSpeedGate.waitingForRunning() ? m_fsV11EndResumeAt : -1;
    clearFsResume();
    m_fsV11EndResumeAt = transitionAt;
    treadmill::changeSpeed(speed);
    // A genuinely newer speed request may be combined with a pending incline.
    if (requestSpeed >= 0)
        m_startupCommandedSpeed = -1;
}

void fitshowtreadmill::stop(bool pause) {
    pauseFallbackAllowed = pause;
    if (fs_connected) {
        clearFsResume();
        m_fsHadPause = pause;
        const QDateTime now = QZClock::currentDateTime();
        const qint64 age = rawSpeed.lastChanged().msecsTo(now);
        if (pause && requestStop == -1 && requestStart == -1 &&
            rawSpeed.lastChanged().isValid() && age >= 0 && age <= 3000) {
            m_fsResume.pauseRequested(rawSpeed.valueRaw());
            if (m_fsResume.pending())
                m_fsPauseAt = m_fsResumeClock.elapsed();
        }
    }
    // Cancel unsent commands and retries immediately, before the next poll can
    // dispatch them. A write already handed to BLE cannot be recalled.
    cancelQueuedMotion();
    cancelPendingStartTarget(pause ? QStringLiteral("pause requested") : QStringLiteral("stop requested"));
    requestPause = pause ? 1 : -1;
    treadmill::stop(pause);
}

bool fitshowtreadmill::transportConnected() const {
    return m_control && m_control->state() != QLowEnergyController::UnconnectedState;
}

bool fitshowtreadmill::transportReady() const {
    return bluetoothDevice.isValid() && m_control->state() == QLowEnergyController::DiscoveredState &&
           gattCommunicationChannelService && gattWriteCharacteristic.isValid() &&
           gattNotifyCharacteristic.isValid() && initDone;
}

void fitshowtreadmill::update() {
    if (startupSessionInvalid())
        cancelWorkoutStart();
    if (!transportConnected()) {
        cancelQueuedMotion();
        cancelPendingStartTarget(QStringLiteral("disconnected"));
        cancelPendingPause(QStringLiteral("disconnected"));
        m_writeQueue.forgetStatus();
        clearFsResume();
        m_fsHadPause = false;
        emit disconnected();
        return;
    }

    if (initRequest) {
        QSettings settings;
        initRequest = false;        
        btinit(settings.value(QZSettings::atletica_lightspeed_treadmill, QZSettings::default_atletica_lightspeed_treadmill).toBool());
    } else if (transportReady()) {
        QSettings settings;
        // ******************************************* virtual treadmill init *************************************
        if (!firstInit && searchStopped && !this->hasVirtualDevice()) {
            bool virtual_device_enabled =
                settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
            if (virtual_device_enabled) {
                emit debug(QStringLiteral("creating virtual treadmill interface..."));
                auto virtualTreadMill = new virtualtreadmill(this, noHeartService);
                connect(virtualTreadMill, &virtualtreadmill::debug, this, &fitshowtreadmill::debug);
                connect(virtualTreadMill, &virtualtreadmill::changeInclination, this,
                        &fitshowtreadmill::changeInclinationRequested);
                this->setVirtualDevice(virtualTreadMill, VIRTUAL_DEVICE_MODE::PRIMARY);
                firstInit = 1;
            }
        }
        // ********************************************************************************************************

        emit debug(QStringLiteral("fitshow Treadmill RSSI ") + QString::number(bluetoothDevice.rssi()));

        update_metrics(true, watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()));

        // The FitShow controller acknowledges speed commands during START
        // countdown without applying them. Keep the most recent requested
        // workout speed/incline until physical RUNNING status is confirmed.
        // Stop always wins over a pending target.
        expireFsResumeStart(m_fsResumeClock.elapsed());
        if (m_startupCommandedSpeed >= 0 &&
            (!autoResistanceEnable || m_startupCommandedAt < 0 ||
             m_fsResumeClock.elapsed() < m_startupCommandedAt ||
             m_fsResumeClock.elapsed() - m_startupCommandedAt > 15000)) {
            if (requestInclination != -100)
                emit debug(QStringLiteral("FitShow startup: dropping deferred incline; motor speed did not converge"));
            requestInclination = -100;
            m_writeQueue.cancelWorkoutTarget();
            m_workoutQueuedInclination = -100;
            m_runnController.reset();
            m_startupCommandedSpeed = -1;
            clearStartupSession(true);
        }
        if (requestStop != -1) {
            cancelPendingStartTarget(QStringLiteral("stop or pause requested"));
            requestSpeed = -1;
            requestInclination = -100;
            if (fs_connected)
                requestStart = -1;
        }
        const bool canSendTarget = m_startSpeedGate.canSendTarget(requestStart != -1, requestStop != -1);

        // A restored target is only valid for fresh RUNNING feedback. Send it
        // once when the BLE queue is free instead of queuing motor retries.
        if (m_fsRestoreSpeedAt >= 0) {
            const qint64 now = m_fsResumeClock.elapsed();
            // The base treadmill controller can replace requestSpeed directly.
            if (requestSpeed != m_fsRestoreSpeed || !canSendTarget || !autoResistanceEnable ||
                CURRENT_STATUS != FITSHOW_STATUS_RUNNING ||
                now < m_fsRestoreSpeedAt || now - m_fsRestoreSpeedAt > 1500)
                clearFsResume();
        }
        if (requestSpeed != -1 && canSendTarget && (m_fsRestoreSpeedAt < 0 || m_writeQueue.isEmpty())) {
            const bool restoreOnce = m_fsRestoreSpeedAt >= 0;
            m_fsRestoreSpeedAt = -1;
            m_fsRestoreSpeed = -1;
            if (requestSpeed != rawSpeed.value()) {
                emit debug(QStringLiteral("writing speed ") + QString::number(requestSpeed));
                double inc = rawInclination.value();
                if (requestInclination != -100 && !m_workoutStartOwner && m_startupCommandedSpeed < 0) {
                    // only 0.5 or 1 changes otherwise it beeps forever
                    double a = 1.0 / minStepInclination();
                    inc = qRound(treadmillInclinationOverrideReverse(requestInclination) * a) / a;
                    requestInclination = -100;
                }
                const double target = requestSpeed;
                requestSpeed = -1;
                forceSpeedOrIncline(target, inc, restoreOnce);
                if (restoreOnce)
                    return;
            }
            requestSpeed = -1;
        }

        const bool waitingForStartupSpeed = m_startupCommandedSpeed >= 0 || m_workoutStartOwner;
        if (requestInclination != -100 && canSendTarget && m_fsRestoreSpeedAt < 0 &&
            !waitingForStartupSpeed) {
            double inc = rawInclination.value();
            // only 0.5 or 1 changes otherwise it beeps forever
            double a = 1.0 / minStepInclination();
            requestInclination = qRound(treadmillInclinationOverrideReverse(requestInclination) * a) / a;
            if (requestInclination != inc || inclineIgnored) {
                emit debug(QStringLiteral("writing incline ") + QString::number(requestInclination));
                inc = requestInclination;
                double speed = rawSpeed.value();
                if (requestSpeed != -1) {
                    speed = requestSpeed;
                    requestSpeed = -1;
                }
                forceSpeedOrIncline(speed, inc);
            }
            requestInclination = -100;
        }
        if (requestStart != -1)
            startTape();
        if (requestStop != -1) {
            // The workout's paused state is not the requested action:
            // Stop pressed after Pause must still send the physical Stop command.
            const bool pauseRequested = requestPause != -1;
            requestPause = -1;
            requestStop = -1;

            // A new Pause or an explicit Stop replaces a pending Pause at once:
            // Stop must not wait for the Pause ladder to time out.
            cancelPendingPause(pauseRequested ? QStringLiteral("pause requested again")
                                              : QStringLiteral("stop requested"));
            queueStopOrPause(pauseRequested);
        }

        // The sensor can move after the first row is released but before its
        // tagged command reaches the transport. Never cancel manual controls.
        if (m_startupSessionPending && m_writeQueue.hasUndispatchedWorkoutTarget() && Speed.value() > 0) {
            emit debug(QStringLiteral("WARNING: FitShow first workout target suppressed: sensor moved before dispatch; set speed manually."));
            cancelWorkoutStart(WorkoutStartEnd::SensorMoved);
        }
        const FitShowCommandQueue::Tick tick = m_writeQueue.tick();
        for (const std::string &line : tick.log)
            emit debug(QString::fromUtf8(line.c_str()));
        if (tick.fellBackToStop) {
            pauseFallbackAllowed = false;
            lastStop = QZClock::currentMSecsSinceEpoch();
        }
        if (tick.action == FitShowCommandQueue::Action::Write) {
            writePayload(tick.payload.data(), static_cast<uint8_t>(tick.payload.size()), QString::fromUtf8(tick.info.c_str()));
        } else if (tick.action == FitShowCommandQueue::Action::PollStatus) {
            writePayload(tick.payload.data(), static_cast<uint8_t>(tick.payload.size()));
        }
    }
}

void fitshowtreadmill::cancelPendingPause(const QString &reason) {
    if (m_writeQueue.cancelPause())
        emit debug(QStringLiteral("FitShow Pause cancelled (%1)").arg(reason));
}

void fitshowtreadmill::serviceDiscovered(const QBluetoothUuid &gatt) {
    uint32_t servRepr = gatt.toUInt32();
    QBluetoothUuid nobleproconnect(QStringLiteral("0000ae00-0000-1000-8000-00805f9b34fb"));
    emit debug(QStringLiteral("serviceDiscovered ") + gatt.toString() + QStringLiteral(" ") +
               QString::number(servRepr));
    if ((gatt == nobleproconnect && serviceId.isNull()) || servRepr == 0xfff0 || (servRepr == 0xffe0 && serviceId.isNull())) {
        qDebug() << "adding" << gatt.toString() << "as the default service";
        serviceId = gatt; // NOTE: clazy-rule-of-tow
    }
    if(gatt == QBluetoothUuid((quint16)0x1826) && !fs_connected && !tunturi_t80_connected && !merach_t12_connected) {
        QSettings settings;
        settings.setValue(QZSettings::ftms_treadmill, bluetoothDevice.name());
        qDebug() << "forcing FTMS treadmill since it has FTMS";
        if(homeform::singleton())
            homeform::singleton()->requestRestartToApply(QObject::tr("FTMS treadmill found, restart the app to apply the change"));
    }
}

void fitshowtreadmill::sendSportData() {
    if (!anyrun) {
        uint8_t writeSport[] = {FITSHOW_SYS_DATA, FITSHOW_DATA_SPORT};
        scheduleWrite(writeSport, sizeof(writeSport), QStringLiteral("SendSportsData"));
    }
}

void fitshowtreadmill::characteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                             const QByteArray &newValue) {
    // qDebug() << "characteristicChanged" << characteristic.uuid() << newValue << newValue.length();
    QSettings settings;
    QString heartRateBeltName =
        settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    bool disable_hr_frommachinery =
        settings.value(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin).toBool();
    Q_UNUSED(characteristic);
    bool cadenceAvailable = false;
    bool stepCountAvailable = false;
    QByteArray value = newValue;

    emit debug(QStringLiteral(" << ") + QString::number(value.length()) + QStringLiteral(" ") + value.toHex(' '));

    emit debug(QStringLiteral("packetReceived!"));
    emit packetReceived();

    lastPacket = value;

    if(characteristic.uuid() == QBluetoothUuid((quint16)0x2a53) && value.length() >= 4) {
        bool hasExternalCadenceSensor =
            !settings.value(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name)
                 .toString()
                 .startsWith(QStringLiteral("Disabled"));
        bool ignoreTreadmillCadence =
            settings.value(QZSettings::power_sensor_cadence_instead_treadmill,
                           QZSettings::default_power_sensor_cadence_instead_treadmill)
                .toBool();
        bool garminCompanionEnabled =
            settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool();

        if (!hasExternalCadenceSensor && !ignoreTreadmillCadence && !garminCompanionEnabled) {
            evaluateStepCount();
            parseCadence((uint8_t)value.at(3));
            cadenceAvailable = true;
            if ((uint8_t)value.at(3) > 0)
                lastRscCadenceMs = QZClock::currentMSecsSinceEpoch();
            emit debug(QStringLiteral("Current cadence: ") + QString::number(Cadence.value()));
        } else {
            emit debug(QStringLiteral("Current cadence from treadmill ignored due to settings/external source"));
        }
        cadenceFromAppleWatch();
        return;
    }

    const uint8_t *full_array = (uint8_t *)value.constData();
    uint8_t full_len = value.length();
    if (!checkIncomingPacket(full_array, full_len)) {
        emit debug(QStringLiteral("Invalid packet"));
        return;
    }
    const uint8_t *array = full_array + 1;
    const uint8_t cmd = array[0];
    const uint8_t par = array[1];

    uint8_t len = full_len - 3;
    if (m_startupCommandedSpeed >= 0 && m_writeQueue.headDispatchedWorkoutTarget()) {
        const auto &payload = m_writeQueue.headPayload();
        if (len == payload.size() && std::equal(payload.begin(), payload.end(), array)) {
            m_startupTargetAcknowledged = true;
            m_startupStableSamples = 0;
            m_startupTelemetryAt = -1;
        }
    }
    if (m_fsAwaitingResumeStart && cmd == FITSHOW_SYS_CONTROL && par == FITSHOW_CONTROL_RESUME_V11 &&
        m_writeQueue.headDispatched(FITSHOW_CONTROL_RESUME_V11))
        m_fsResumeStartObserved = true;
    const std::string answered = m_writeQueue.onFrame(array, len);
    if (!answered.empty())
        emit debug(QString::fromUtf8(answered.c_str()));
    if (cmd == FITSHOW_SYS_INFO) {
        if (par == FITSHOW_INFO_SPEED) {
            if (full_len > 6) {
                MAX_SPEED = full_array[3];
                MIN_SPEED = full_array[4];
                emit debug(QStringLiteral("Speed between ") + QString::number(MIN_SPEED) + QStringLiteral(" and ") +
                           QString::number(MAX_SPEED));
                if (full_len > 7) {
                    UNIT = full_array[5];
                }
            }
        } else if (par == FITSHOW_INFO_UNKNOWN) {
            if (full_len >= 9) {
                MAX_SPEED = full_array[3];
                MIN_SPEED = full_array[4];
                MAX_INCLINE = full_array[5];
                MIN_INCLINE = (int8_t)full_array[6];
                inclineRangeKnown = true;
                IS_HRC = (bool)full_array[7];
                COUNTDOWN_VALUE = full_array[8];
            }
        } else if (par == FITSHOW_INFO_INCLINE) {
            if (full_len < 7) {
                MAX_INCLINE = 0;
                IS_PAUSE = false;
                emit debug(QStringLiteral("Incline not supported"));
            } else {
                MAX_INCLINE = full_array[3];
                MIN_INCLINE = (int8_t)full_array[4];
                inclineRangeKnown = true;
                IS_PAUSE = full_len > 7 && (full_array[5] & 0x2) != 0x0;
                emit debug(QStringLiteral("FitShow v1.1 Pause advertised: ") + QString::number(IS_PAUSE));
                emit debug(QStringLiteral("Incline between ") + QString::number(MIN_INCLINE) + QStringLiteral(" and ") +
                           QString::number(MAX_INCLINE));
            }
        } else if (par == FITSHOW_INFO_MODEL) {
            if (full_len > 7) {
                uint16_t second = (full_array[5] << 8) | full_array[4];
                DEVICE_ID_NAME = QStringLiteral("%1-%2")
                                     .arg(full_array[3], 2, 16, QLatin1Char('0'))
                                     .arg(second, 4, 16, QLatin1Char('0'));
                emit debug(QStringLiteral("DEVICE ") + DEVICE_ID_NAME);
            }
        } else if (par == FITSHOW_INFO_TOTAL) {
            if (full_len > 8) {
                TOTAL = (full_array[6] << 24 | full_array[5] << 16 | full_array[4] << 8 | full_array[3]);
                emit debug(QStringLiteral("TOTAL ") + QString::number(TOTAL));
            } else {
                TOTAL = -1;
            }
        } else if (par == FITSHOW_INFO_DATE) {
            if (full_len > 7) {
                FACTORY_DATE = QDate(full_array[3] + 2000, full_array[4], full_array[5]);
                emit debug(QStringLiteral("DATE ") + FACTORY_DATE.toString());
            } else {
                FACTORY_DATE = QDate();
            }
        }
    } else if (cmd == FITSHOW_SYS_CONTROL) {
        SYS_CONTROL_CMD = par;
        emit debug(QStringLiteral("SYS_CONTROL received ok: par ") + QString::number(par));
        if (par == FITSHOW_CONTROL_TARGET_OR_RUN) {
            QString dbg;
            if (full_len > 5) {
                dbg = QStringLiteral("Control echo speed ") + QString::number(full_array[3] / 10.0);
                if (full_len > 6) {
                    dbg += QStringLiteral("; echoed incline: ") + QString::number(full_array[4]);
                }
            }
            emit debug(dbg);
        }
    }
    if (cmd == FITSHOW_SYS_STATUS) {
        const quint64 physicalStatusSequence = ++m_physicalStatusSequence;
        // Status 8 denotes pause only in the observed two-byte status body.
        // Do not infer a full device state from it; invalidate only the tagged
        // workout target and its retained speed-bearing incline request.
        if (par == FITSHOW_STATUS_PAUSED_SHORT && len == 2) {
            const bool retainedSpeed = m_startupCommandedSpeed >= 0;
            const bool removedTarget = m_writeQueue.cancelWorkoutTarget();
            if (retainedSpeed || removedTarget) {
                m_startupCommandedSpeed = -1;
                m_startupCommandedAt = -1;
                m_runnController.reset();
                m_workoutQueuedInclination = -100;
                if (retainedSpeed)
                    requestInclination = -100;
            }
        }
        const int previousStatus = CURRENT_STATUS;
        CURRENT_STATUS = par;
        if (m_workoutStartOwner && m_workoutStartAt >= 0 &&
            par != FITSHOW_STATUS_START && par != FITSHOW_STATUS_RUNNING)
            cancelWorkoutStart();
        if (m_workoutStartOwner && m_workoutStartAt >= 0 &&
            par == FITSHOW_STATUS_RUNNING && m_workoutCountdown != 1)
            cancelWorkoutStart();
        if (m_fsRestoreSpeedAt >= 0 &&
            (par != FITSHOW_STATUS_RUNNING || full_len < 16 || array[2] != MIN_SPEED))
            clearFsResume();
        emit debug(QStringLiteral("STATUS ") + QString::number(par));
        // A genuine paused status is sufficient confirmation even if the
        // controller did not echo the v1.1 Pause command.
        if (par == FITSHOW_STATUS_PAUSED && supportsFsPauseV11() && pauseFallbackAllowed &&
            m_writeQueue.headDispatched(FITSHOW_CONTROL_PAUSE_V11)) {
            discardQueuedFsControl(FITSHOW_CONTROL_PAUSE_V11);
            pauseFallbackAllowed = false;
        }
        if (par == FITSHOW_STATUS_START) {
            if (m_workoutStartOwner && m_workoutStartAt >= 0) {
                const int next = len > 2 ? array[2] : 0;
                if ((m_workoutCountdown == -1 && next == 3) ||
                    (m_workoutCountdown > 1 && next == m_workoutCountdown - 1) ||
                    (m_workoutCountdown > 0 && next == m_workoutCountdown))
                    m_workoutCountdown = next;
                else
                    cancelWorkoutStart();
            }
            m_workoutMotionAt = -1;
            if (m_fsAwaitingResumeStart && m_fsResumeStartAt >= 0) {
                discardQueuedFsControl(FITSHOW_CONTROL_RESUME_V11);
                m_fsResumeStartObserved = true;
            }
            if (fs_connected) {
                const qint64 now = m_fsResumeClock.elapsed();
                expireFsPause(now);
                if (requestSpeed != -1 || requestStop != -1)
                    clearFsResume();
                else
                    m_fsResume.statusResume(now);
            }
            if (len > 2) {
                COUNTDOWN_VALUE = array[2];
                emit debug(QStringLiteral("CONTDOWN ") + QString::number(COUNTDOWN_VALUE));
            }
        } else if (par == FITSHOW_STATUS_RUNNING || par == FITSHOW_STATUS_STOP || par == FITSHOW_STATUS_PAUSED ||
                   par == FITSHOW_STATUS_END) {
            if (full_len >= 16) {
                const qint64 now = m_fsResumeClock.elapsed();
                expireFsResumeStart(now);
                expireFsPause(now);
                const bool atMinimumSpeed = MIN_SPEED > 0 && array[2] == MIN_SPEED;
                // Some v1.1 FS consoles report END while starting from a
                // confirmed pause, with the belt already at minimum speed.
                // Treat it as a bounded transition only in that sequence.
                const bool newV11EndResume = par == FITSHOW_STATUS_END && supportsFsPauseV11() &&
                    previousStatus == FITSHOW_STATUS_PAUSED && atMinimumSpeed && rawSpeed.valueRaw() == 0.0 &&
                    requestStop == -1 && requestPause == -1 &&
                    ((m_fsAwaitingResumeStart && m_fsResumeStartObserved) ||
                     (m_fsHadPause && m_fsResume.pending()));
                if (newV11EndResume) {
                    m_fsV11EndResumeAt = now;
                    m_fsResume.statusResume(now);
                    emit debug(QStringLiteral("FitShow resume: transitional END after pause"));
                }
                const bool v11EndResume = par == FITSHOW_STATUS_END && atMinimumSpeed &&
                    (previousStatus == FITSHOW_STATUS_PAUSED || previousStatus == FITSHOW_STATUS_END) &&
                    m_fsV11EndResumeAt >= 0 &&
                    now >= m_fsV11EndResumeAt && now - m_fsV11EndResumeAt <= 15000 &&
                    requestStop == -1 && requestPause == -1;
                const bool resumingThroughEnd = m_fsV11EndResumeAt >= 0;
                if (par == FITSHOW_STATUS_RUNNING) {
                    m_fsV11EndResumeAt = -1;
                    const bool resumeConfirmed = !m_fsAwaitingResumeStart || m_fsResumeStartObserved;
                    if (resumeConfirmed && m_fsAwaitingResumeStart)
                        discardQueuedFsControl(FITSHOW_CONTROL_RESUME_V11);
                    if (resumeConfirmed) {
                        m_fsAwaitingResumeStart = false;
                        m_fsResumeStartObserved = false;
                        m_fsResumeStartAt = -1;
                    }
                    IS_RUNNING = true;
                    if (resumeConfirmed && m_startSpeedGate.waitingForRunning()) {
                        m_startSpeedGate.runningConfirmed();
                        emit debug(QStringLiteral("FitShow startup: RUNNING confirmed; releasing deferred workout target"));
                    }
                } else {
                    // A physical stop/pause invalidates speed-bearing workout
                    // frames immediately, including an unacknowledged retry and
                    // an incline frame carrying the retained startup speed.
                    // Do not cancel the v1.1 resume command or the transient END.
                    if (par == FITSHOW_STATUS_STOP || par == FITSHOW_STATUS_PAUSED ||
                        (par == FITSHOW_STATUS_END && !v11EndResume)) {
                        const bool retainedSpeed = m_startupCommandedSpeed >= 0;
                        const bool removedTarget = m_writeQueue.cancelWorkoutTarget();
                        if (retainedSpeed || removedTarget) {
                            m_startupCommandedSpeed = -1;
                            m_startupCommandedAt = -1;
                            m_runnController.reset();
                            m_workoutQueuedInclination = -100;
                            if (retainedSpeed)
                                requestInclination = -100;
                        }
                    }
                    if (par == FITSHOW_STATUS_STOP || (par == FITSHOW_STATUS_END && !v11EndResume) ||
                        (par == FITSHOW_STATUS_PAUSED &&
                         (!m_fsAwaitingResumeStart || m_fsResumeStartObserved)))
                        cancelPendingStartTarget(QStringLiteral("stopped before RUNNING"));
                    IS_STATUS_STUDY = false;
                    IS_STATUS_ERRO = false;
                    IS_STATUS_SAFETY = false;
                    IS_RUNNING = false;
                }

                double speed = array[2] / 10.0;
                if (m_workoutStartOwner && m_workoutStartAt >= 0) {
                    const qint64 now = m_fsResumeClock.elapsed();
                    if (par == FITSHOW_STATUS_RUNNING && m_workoutCountdown == 1 &&
                        m_workoutBootstrapSpeed > 0 && array[2] == m_workoutBootstrapSpeed && now >= m_workoutStartAt &&
                        now - m_workoutStartAt <= 15000)
                        m_workoutMotionAt = now;
                    else if (par != FITSHOW_STATUS_RUNNING ||
                             (m_workoutBootstrapSpeed > 0 &&
                              (array[2] > m_workoutBootstrapSpeed ||
                               (m_workoutPreviousSpeed >= 0 && array[2] < m_workoutPreviousSpeed))))
                        cancelWorkoutStart();
                    else {
                        m_workoutMotionAt = -1;
                        if (m_workoutBootstrapSpeed > 0)
                            m_workoutPreviousSpeed = array[2];
                    }
                }
                double incline = (int8_t)array[3];
                if (fs_connected) {
                    if (par == FITSHOW_STATUS_STOP || par == FITSHOW_STATUS_PAUSED) {
                        if (supportsFsPauseV11() && m_fsResume.awaitingMotion() &&
                            (par == FITSHOW_STATUS_STOP || resumingThroughEnd))
                            clearFsResume();
                        else {
                            m_fsSawStopping = true;
                            if (speed == 0.0)
                                m_fsResume.statusPause();
                        }
                    } else if (par == FITSHOW_STATUS_END && !v11EndResume) {
                        clearFsResume();
                    } else if (par == FITSHOW_STATUS_RUNNING &&
                               (!m_fsAwaitingResumeStart || m_fsResumeStartObserved)) {
                        const double miles = settings.value(QZSettings::fitshow_treadmill_miles,
                                                            QZSettings::default_fitshow_treadmill_miles).toBool() ? 1.60934 : 1.0;
                        const double motorSpeed = speed * miles;
                        if (startupSessionInvalid())
                            cancelWorkoutStart();
                        if (m_startupCommandedSpeed >= 0) {
                            // Never infer that telemetry identifies the console's
                            // current target, even when the motor appears stable.
                            const bool physicalOverride = m_startupPreviousMotorSpeed >= 0 &&
                                motorSpeed < m_startupPreviousMotorSpeed - 0.001;
                            // Telemetry is not an acknowledgement and does not identify
                            // the console's selected target.
                            const bool converged = motorSpeed >= m_startupCommandedSpeed - 0.1 &&
                                motorSpeed <= m_startupCommandedSpeed + 0.1;
                            if (physicalOverride && m_writeQueue.cancelWorkoutTarget()) {
                                emit debug(QStringLiteral("FitShow startup: target acknowledgement unknown; not retrying"));
                                m_workoutQueuedInclination = -100;
                            }
                            if (physicalOverride) {
                                requestInclination = -100;
                                m_startupCommandedSpeed = -1;
                                clearStartupSession(true);
                                emit debug(QStringLiteral("FitShow startup: dropping deferred incline after motor speed decreased"));
                            } else {
                                if (!m_startupTargetAcknowledged || !converged) {
                                    m_startupStableSamples = 0;
                                    m_startupTelemetryAt = -1;
                                } else if (m_startupTelemetryAt < 0 || now - m_startupTelemetryAt >= 100) {
                                    m_startupStableSamples = (m_startupTelemetryAt >= 0 &&
                                        now - m_startupTelemetryAt > 1500) ? 1 : m_startupStableSamples + 1;
                                    m_startupTelemetryAt = now;
                                    if (m_startupStableSamples >= 3 && m_startupSessionPending && m_startupSessionOwner && autoResistanceEnable &&
                                        transportConnected() && transportReady() && requestSpeed == -1 &&
                                        requestStop == -1 && requestPause == -1 && !isPaused() &&
                                        m_startupCommandedAt >= 0 && now >= m_startupCommandedAt &&
                                        now - m_startupCommandedAt <= 15000 && m_writeQueue.isEmpty()) {
                                        const double startupMotorCommand = m_startupCommandedSpeed;
                                        const quint64 startupGeneration = m_startupSessionGeneration;
                                        const QPointer<QObject> startupOwner = m_startupSessionOwner;
                                        const double priorPhysicalSpeed = rawSpeed.value();
                                        const qint64 priorPhysicalAt = m_lastPhysicalTelemetryAt;
                                        m_startupCommandedSpeed = -1;
                                        m_startupCommandedAt = -1;
                                        if (requestInclination != -100) {
                                            const double step = 1.0 / minStepInclination();
                                            const double targetIncline = qRound(treadmillInclinationOverrideReverse(requestInclination) * step) / step;
                                            requestInclination = -100;
                                            // This frame has not yet updated rawInclination/inclineIgnored.
                                            const double currentIncline = MAX_INCLINE == 0 ? 0.0 :
                                                (noblepro_connected ? incline / 2.0 : incline);
                                            const bool currentInclineInvalid = inclineRangeKnown &&
                                                (currentIncline < qMin(0, MIN_INCLINE) || currentIncline > MAX_INCLINE);
                                            if (currentInclineInvalid || targetIncline != currentIncline)
                                                forceSpeedOrIncline(motorSpeed, targetIncline, true);
                                            emit debug(QStringLiteral("FitShow startup: released deferred incline once after acknowledged speed convergence"));
                                        }
                                        if (m_physicalStatusSequence != physicalStatusSequence) {
                                            if (m_startupSessionPending && m_startupSessionGeneration == startupGeneration)
                                                cancelWorkoutStart();
                                            return; // A nested, newer status owns telemetry and lifecycle state.
                                        }
                                        auto *program = qobject_cast<trainprogram *>(startupOwner.data());
                                        const bool stillOwned = startupOwner && m_startupSessionPending &&
                                            m_startupSessionGeneration == startupGeneration &&
                                            m_startupSessionOwner == startupOwner &&
                                            (!program || (program->enabled && program->isStarted())) &&
                                            autoResistanceEnable && transportConnected() && transportReady() &&
                                            requestSpeed == -1 && requestStop == -1 && requestPause == -1 && !isPaused() &&
                                            priorPhysicalAt >= 0 && m_lastPhysicalTelemetryAt == priorPhysicalAt &&
                                            m_fsResumeClock.elapsed() >= priorPhysicalAt &&
                                            m_fsResumeClock.elapsed() - priorPhysicalAt <= 1500 &&
                                            rawSpeed.value() == priorPhysicalSpeed &&
                                            std::abs(priorPhysicalSpeed - motorSpeed) <= 0.1;
                                        if (!stillOwned) {
                                            if (m_startupSessionPending && m_startupSessionGeneration == startupGeneration)
                                                cancelWorkoutStart();
                                        } else {
                                            // Restore feedback only for the still-current startup target;
                                            // start() seeds state without emitting another motor request.
                                            const bool closedLoopEnabled =
                                                settings.value(QZSettings::treadmill_runn_closed_loop, QZSettings::default_treadmill_runn_closed_loop).toBool() &&
                                                settings.value(QZSettings::stryd_speed_instead_treadmill, QZSettings::default_stryd_speed_instead_treadmill).toBool() &&
                                                !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name).toString().startsWith(QStringLiteral("Disabled")) &&
                                                !settings.value(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill).toBool();
                                            if (closedLoopEnabled && startupMotorCommand >= 5.0 && m_lastRawSpeedRequested >= 5.0) {
                                                // Exclude sensor samples stamped in the same millisecond as convergence.
                                                m_runnController.start(startupMotorCommand, startupMotorCommand,
                                                                       QZClock::currentMSecsSinceEpoch() + 1);
                                            }
                                            clearStartupSession(false);
                                        }
                                    }
                                }
                            }
                            m_startupPreviousMotorSpeed = motorSpeed;
                        }
                        // If a physical restart already reports a higher speed, the
                        // user may have changed it on the console; do not override it.
                        const double physicalStartLimit = qMax(1.0, (MIN_SPEED / 10.0) * miles) + 0.2;
                        if (m_fsResume.awaitingMotion() && !m_fsAppResume && motorSpeed > physicalStartLimit)
                            clearFsResume();
                        // A RUNNING frame can arrive after QZ requests Pause but
                        // before the console receives it. Keep the saved speed
                        // until the pause is acknowledged. Only reject a higher
                        // speed once the resume sequence has actually begun.
                        if ((resumingThroughEnd || (supportsFsPauseV11() && m_fsResume.awaitingMotion())) &&
                            !atMinimumSpeed)
                            clearFsResume();
                        const double restore = m_fsResume.motion(
                            motorSpeed, now, autoResistanceEnable,
                            requestSpeed != -1 || requestStart != -1 || requestStop != -1 || requestPause != -1);
                        if (restore > 0.0) {
                            requestSpeed = restore; // Raw motor speed: do not reapply gain.
                            if (supportsFsPauseV11()) {
                                m_fsRestoreSpeedAt = now;
                                m_fsRestoreSpeed = restore;
                            }
                            emit debug(QStringLiteral("FitShow resume: restoring motor speed ") + QString::number(restore));
                        }
                        if (restore > 0.0) {
                            m_fsHadPause = false;
                            m_fsV11EndResumeAt = -1;
                        }
                    }
                }
                uint16_t seconds_elapsed = anyrun ? array[4] * 60 + array[5] : array[4] | array[5] << 8;
                double distance = (anyrun ? (array[7] | array[6] << 8) : (array[6] | array[7] << 8)) / 10.0;
                double kcal = anyrun ? (array[9] | array[8] << 8) : (array[8] | array[9] << 8);
                uint16_t step_count = anyrun ? (array[11] | array[10] << 8) : (array[10] | array[11] << 8);
                // final byte b2 = array[13]; Mark_zuli???
                double heart = array[12];

                if (MAX_INCLINE == 0) {
                    qDebug() << QStringLiteral("inclination out of range, resetting it to 0...") << incline;
                    incline = 0;
                }

                qint64 distanceElapsedMs = 0;
                if (!firstCharacteristicChanged) {
                    if (watts(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat()))
                        KCal +=
                            ((((0.048 * ((double)watts(
                                            settings.value(QZSettings::weight, QZSettings::default_weight).toFloat())) +
                                1.19) *
                               settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() * 3.5) /
                              200.0) /
                             (60000.0 /
                              ((double)lastTimeCharacteristicChanged.msecsTo(
                                  QZClock::currentDateTime())))); //(( (0.048* Output in watts +1.19) * body weight in
                                                                    // kg * 3.5) / 200 ) / 60
                    distanceElapsedMs = lastTimeCharacteristicChanged.msecsTo(QZClock::currentDateTime());
                    lastTimeCharacteristicChanged = QZClock::currentDateTime();
                }

                if (step_count > 0) {
                    StepCount = step_count;
                    stepCountAvailable = true;
                }

                emit debug(QStringLiteral("Current elapsed from treadmill: ") + QString::number(seconds_elapsed));
                emit debug(QStringLiteral("Current speed: ") + QString::number(speed));
                emit debug(QStringLiteral("Current heart: ") + QString::number(heart));
                emit debug(QStringLiteral("Current Distance: ") + QString::number(distance));
                emit debug(QStringLiteral("Current KCal from the Machine: ") + QString::number(kcal));
                emit debug(QStringLiteral("Current KCal: ") + QString::number(KCal.value()));
                emit debug(QStringLiteral("Current step countl: ") + QString::number(step_count));

                if (m_control->error() != QLowEnergyController::NoError) {
                    qDebug() << QStringLiteral("QLowEnergyController ERROR!!") << m_control->errorString();
                }

                if (speed > 0) {
                    lastStart =
                        0; // telling to the UI that it could be autostoppable when the speed it will reach again 0
                } else {
                    lastStop = 0;
                }

                // the treadmill send the speed in miles always
                double miles = 1;
                if (settings.value(QZSettings::fitshow_treadmill_miles, QZSettings::default_fitshow_treadmill_miles)
                        .toBool())
                    miles = 1.60934;

                // Always update the treadmill speed used for motor control and corrections.
                // When a Runn/Stryd sensor is selected, keep its speed in Speed instead.
                const double machineSpeed = IS_RUNNING ? speed * miles : 0.0;
                parseSpeed(machineSpeed);
                m_lastPhysicalTelemetryAt = m_fsResumeClock.elapsed();
                if (!IS_RUNNING) {
                    Speed = 0.0;
                }

                const double gain = settings.value(QZSettings::speed_gain, QZSettings::default_speed_gain).toDouble();
                const double offset = settings.value(QZSettings::speed_offset, QZSettings::default_speed_offset).toDouble();
                Distance += distanceSpeed(speed, Speed.value(), gain, offset) * distanceElapsedMs / 3600000.0;
                emit debug(QStringLiteral("Current Distance Calculated: ") + QString::number(Distance.value()));

                if (!settings.value(QZSettings::stryd_speed_instead_treadmill,
                                    QZSettings::default_stryd_speed_instead_treadmill).toBool() &&
                    Speed.value() != speed) {
                    emit speedChanged(speed);
                }

                if (noblepro_connected)
                    incline /= 2;
                // the Trinfit T15 Pro (-5..40) sends 82 until the first command after the start: keep the last value
                inclineIgnored = inclineRangeKnown && (incline < qMin(0, MIN_INCLINE) || incline > MAX_INCLINE);
                if (inclineIgnored)
                    incline = rawInclination.value();

                rawInclination = incline;
                Inclination = treadmillInclinationOverride(incline);
                if (Inclination.value() != incline) {
                    emit inclinationChanged(0, incline);
                }
                emit debug(QStringLiteral("Current incline: ") + QString::number(Inclination.value()));

                if (truetimer)
                    elapsed = seconds_elapsed;
#ifdef Q_OS_ANDROID
                if (settings.value(QZSettings::ant_heart, QZSettings::default_ant_heart).toBool())
                    Heart = (uint8_t)KeepAwakeHelper::heart();
                else
#endif
                {
                    if (settings.value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString().startsWith(QStringLiteral("Disabled"))) {
                        bool garminCompanionEnabledForHeart =
                            settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool();
                        if (heart == 0 || disable_hr_frommachinery || garminCompanionEnabledForHeart)
                            update_hr_from_external();
                        else 
                            Heart = heart;
                    }
                }

                if (speed > 0) {
                    lastSpeed = speed;
                    lastInclination = incline;
                }

                firstCharacteristicChanged = false;
                if (par != FITSHOW_STATUS_RUNNING) {
                    sendSportData();
                }
            }
        } else {
            if (par == FITSHOW_STATUS_NORMAL) {
                if (m_fsV11EndResumeAt >= 0) {
                    cancelPendingStartTarget(QStringLiteral("idle during v1.1 resume"));
                    clearFsResume();
                }
                // Some FS controllers send NORMAL instead of a zero-speed STOP packet.
                if (fs_connected && m_fsSawStopping) {
                    expireFsPause(m_fsResumeClock.elapsed());
                    m_fsResume.statusPause();
                }
                sendSportData();
                IS_STATUS_STUDY = false;
                IS_STATUS_ERRO = false;
                IS_STATUS_SAFETY = false;
                IS_RUNNING = false;
            } else if (par == FITSHOW_STATUS_STUDY) {
                IS_STATUS_STUDY = true;
            } else if (par == FITSHOW_STATUS_ERROR) {
                cancelQueuedMotion();
                cancelPendingStartTarget(QStringLiteral("treadmill error"));
                clearFsResume();
                if (len > 2) {
                    IS_STATUS_ERRO = true;
                    ERRNO = array[2];
                    sendSportData();
                }
            } else if (par == FITSHOW_STATUS_SAFETY) {
                cancelQueuedMotion();
                cancelPendingStartTarget(QStringLiteral("safety key removed"));
                clearFsResume();
                ERRNO = 100;
                IS_STATUS_SAFETY = true;
                sendSportData();
            }
            const bool wasMoving = Speed.value() != 0.0;
            parseSpeed(0.0);
            Speed = 0.0;
            if (wasMoving) {
                emit speedChanged(0.0);
            }
            if (Inclination.value() != 0.0) {
                Inclination = 0.0;
                emit inclinationChanged(0.0, 0.0);
            }
        }
        // The belt stands: the idle and countdown packets have no speed, the paused ones keep the last speed. Without a
        // time the next packet adds no distance and no calories, it only starts to count again. In STOP the belt slows
        // down and still counts.
        const bool beltMoves = full_len >= 16 && (par == FITSHOW_STATUS_RUNNING || par == FITSHOW_STATUS_STOP ||
                                                  par == FITSHOW_STATUS_END);
        if (!beltMoves)
            lastTimeCharacteristicChanged = QDateTime();
    } else if (cmd == FITSHOW_SYS_DATA) {
        if (par == FITSHOW_DATA_INFO) {
            if (len > 13) {
                SPORT_ID = array[6] | array[7] << 8 | array[8] << 16 | array[9] << 24;
                USER_ID = array[2] | array[3] << 8 | array[4] << 16 | array[5] << 24;
                RUN_WAY = array[10];
                int indoorrun_TIME_DATA = array[12] | array[13] << 8;
                if (RUN_WAY == FITSHOW_SYS_MODE_TIMER) {
                    INDOORRUN_MODE = 2;
                    INDOORRUN_TIME_DATA = indoorrun_TIME_DATA;
                } else if (RUN_WAY == FITSHOW_SYS_MODE_DISTANCE) {
                    INDOORRUN_MODE = 1;
                    INDOORRUN_DISTANCE_DATA = indoorrun_TIME_DATA;
                } else if (RUN_WAY == FITSHOW_SYS_MODE_CALORIE) {
                    INDOORRUN_MODE = 3;
                    INDOORRUN_CALORIE_DATA = indoorrun_TIME_DATA / 10;
                } else if (RUN_WAY == FITSHOW_SYS_MODE_PROGRAMS) {
                    INDOORRUN_MODE = 4;
                    INDOORRUN_TIME_DATA = indoorrun_TIME_DATA;
                    INDOORRUN_PARAM_NUM = array[11];
                } else {
                    INDOORRUN_MODE = 0;
                }
                emit debug(QStringLiteral("USER_ID = %1").arg(USER_ID));
                emit debug(QStringLiteral("SPORT_ID = %1").arg(SPORT_ID));
                emit debug(QStringLiteral("RUN_WAY = %1").arg(RUN_WAY));
                emit debug(QStringLiteral("INDOORRUN_MODE = %1").arg(INDOORRUN_MODE));
                emit debug(QStringLiteral("INDOORRUN_TIME_DATA = %1").arg(INDOORRUN_TIME_DATA));
                emit debug(QStringLiteral("INDOORRUN_PARAM_NUM = %1").arg(INDOORRUN_PARAM_NUM));
                emit debug(QStringLiteral("INDOORRUN_CALORIE_DATA = %1").arg(INDOORRUN_CALORIE_DATA));
                emit debug(QStringLiteral("INDOORRUN_DISTANCE_DATA = %1").arg(INDOORRUN_DISTANCE_DATA));
            }
        } else if (par == FITSHOW_DATA_SPORT) {
            if (len > 9) {
                double kcal = array[6] | array[7] << 8;
                uint16_t seconds_elapsed = array[2] | array[3] << 8;
                double distance = array[4] | array[5] << 8;
                uint16_t step_count = array[8] | array[9] << 8;

                if (step_count > 0) {
                    StepCount = step_count;
                    stepCountAvailable = true;
                }

                emit debug(QStringLiteral("Current elapsed from treadmill: ") + QString::number(seconds_elapsed));
                emit debug(QStringLiteral("Current step countl: ") + QString::number(step_count));
                emit debug(QStringLiteral("Current KCal from the machine: ") + QString::number(kcal));
                emit debug(QStringLiteral("Current Distance from the machine: ") + QString::number(distance));
                // KCal = kcal;
                if (truetimer)
                    elapsed = seconds_elapsed;
                // Distance = distance;
            }
        }
    }

    // The RSC and the external sensor cadence come in separate packets: a value received in the last 3 seconds
    // is still current.
    qint64 nowMs = QZClock::currentMSecsSinceEpoch();
    bool rscCadenceRecent = lastRscCadenceMs > 0 && nowMs - lastRscCadenceMs < 3000;
    bool sensorCadenceRecent = lastCadenceSensorMs > 0 && nowMs - lastCadenceSensorMs < 3000;
    if (!cadenceFromAppleWatch() && !cadenceAvailable && !rscCadenceRecent && !sensorCadenceRecent &&
        Speed.value() > 0) {
        bool garminCompanion =
            settings.value(QZSettings::garmin_companion, QZSettings::default_garmin_companion).toBool();
        bool hasPowerSensor = !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                                  .toString()
                                  .startsWith(QStringLiteral("Disabled"));
        if (!hasPowerSensor && !garminCompanion) {
            double calculatedCadence = calculateCadenceFromSpeed(Speed.value());
            if (calculatedCadence > 0) {
                if (!stepCountAvailable)
                    evaluateStepCount(true);
                parseCadence(calculatedCadence);
                emit debug(QStringLiteral("Current Cadence (calculated from speed): ") +
                           QString::number(Cadence.value()));
            }
        }
    }
}

void fitshowtreadmill::btinit(bool startTape) {
    if (merach_t12_connected) {
        // Replay the official Merach app initialization before using FitShow control.
        if (!gattMerachUnlockService || !gattMerachUnlockCharacteristic.isValid()) {
            emit debug(QStringLiteral("Merach T12 unlock characteristic missing"));
            return;
        }
        const QByteArray unlock = QByteArray::fromHex("aa01000155");
        gattMerachUnlockService->writeCharacteristic(gattMerachUnlockCharacteristic, unlock);
        emit debug(QStringLiteral(" >> ") + unlock.toHex(' ') + QStringLiteral(" // Merach unlock"));
        const uint8_t model[] = {FITSHOW_SYS_INFO, FITSHOW_INFO_MODEL};
        const uint8_t incline[] = {FITSHOW_SYS_INFO, FITSHOW_INFO_INCLINE};
        const uint8_t prepare[] = {FITSHOW_SYS_CONTROL, 0x09};
        scheduleWrite(model, sizeof(model), QStringLiteral("Merach model"));
        scheduleWrite(incline, sizeof(incline), QStringLiteral("Merach incline limits"));
        scheduleWrite(prepare, sizeof(prepare), QStringLiteral("Merach prepare"));
        initDone = true;
        return;
    }
    uint8_t initInfos[] = {FITSHOW_INFO_SPEED, FITSHOW_INFO_INCLINE, FITSHOW_INFO_TOTAL, FITSHOW_INFO_DATE};
    uint8_t initDataStart1[] = {FITSHOW_SYS_INFO, FITSHOW_INFO_UNKNOWN};

    QDateTime now = QDateTime::currentDateTime();
    uint8_t initDataStart0[] = {FITSHOW_SYS_INFO,
                                FITSHOW_INFO_MODEL,
                                (uint8_t)(now.date().year() - 2000),
                                (uint8_t)(now.date().month()),
                                (uint8_t)(now.date().day()),
                                (uint8_t)(now.time().hour()),
                                (uint8_t)(now.time().minute()),
                                (uint8_t)(now.time().second())};

    uint8_t startTape1[] = {
        FITSHOW_SYS_CONTROL,
        FITSHOW_CONTROL_READY_OR_START,
        (FITSHOW_TREADMILL_SPORT_ID >> 0) & 0xFF,
        (FITSHOW_TREADMILL_SPORT_ID >> 8) & 0xFF,
        (FITSHOW_TREADMILL_SPORT_ID >> 16) & 0xFF,
        (FITSHOW_TREADMILL_SPORT_ID >> 24) & 0xFF,
        FITSHOW_SYS_MODE_NORMAL,
        0x00, // number of blocks (u8)
        0x00,
        0x00 // mode-dependent value (u16le)
    };       // to verify
    QSettings settings;
    int user_id = settings.value(QZSettings::fitshow_user_id, QZSettings::default_fitshow_user_id).toInt();
    uint8_t weight = (uint8_t)(settings.value(QZSettings::weight, QZSettings::default_weight).toFloat() + 0.5);
    uint8_t initUserData[] = {FITSHOW_SYS_CONTROL, FITSHOW_CONTROL_USER, 0, 0, 0, 0, 0, 0};
    initUserData[2] = (user_id >> 0) & 0xFF;
    initUserData[3] = (user_id >> 8) & 0xFF;
    initUserData[4] = 110;
    initUserData[5] = 30; // age
    initUserData[6] = weight;
    initUserData[7] = 170; // height
    scheduleWrite(initUserData, sizeof(initUserData) - (!anyrun ? 1 : 0), QStringLiteral("init_user"));
    if (!anyrun)
        scheduleWrite(initDataStart0, sizeof(initDataStart0),
                      QStringLiteral("init ") + QString::number(initDataStart0[1]));
    for (uint8_t i = 0; i < sizeof(initInfos); i++) {
        if (!anyrun)
            initDataStart1[1] = initInfos[i];
        scheduleWrite(initDataStart1, sizeof(initDataStart1),
                      QStringLiteral("init ") + QString::number(initDataStart1[1]));
        if (anyrun)
            break;
    }

    if (startTape) {
        m_startSpeedGate.startSent();
        scheduleWrite(startTape1, sizeof(startTape1), QStringLiteral("init_start"));
        forceSpeedOrIncline(lastSpeed, lastInclination);
    }

    // initUserData[0] = FITSHOW_SYS_DATA;
    // initUserData[1] = FITSHOW_DATA_INFO;
    // scheduleWrite(initUserData, sizeof(initUserData) - 2, QStringLiteral("check what is going on for given user"));

    initDone = true;
}

void fitshowtreadmill::stateChanged(QLowEnergyService::ServiceState state) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceState>();
    emit debug(QStringLiteral("BTLE stateChanged ") + QString::fromLocal8Bit(metaEnum.valueToKey(state)));

    if(gattCommunicationRSCService != nullptr && (gattCommunicationRSCService->state() != QLowEnergyService::ServiceDiscovered ||
        gattCommunicationChannelService->state() != QLowEnergyService::ServiceDiscovered)) {
        qDebug() << QStringLiteral("not all services discovered");
        return;        
    }

    if (merach_t12_connected) {
        if (gattCommunicationChannelService->state() != QLowEnergyService::ServiceDiscovered ||
            !gattMerachUnlockService || gattMerachUnlockService->state() != QLowEnergyService::ServiceDiscovered)
            return;
        gattMerachUnlockCharacteristic = gattMerachUnlockService->characteristic(
            QBluetoothUuid(QStringLiteral("59554c55-0000-6666-8888-4d4552414348")));
    }

    if (state == QLowEnergyService::ServiceDiscovered) {
        uint32_t id32;
        auto characteristics_list = gattCommunicationChannelService->characteristics();
        for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
            qDebug() << QStringLiteral("c -> ") << c.uuid() << c.properties();
            id32 = c.uuid().toUInt32();
            auto descriptors_list = c.descriptors();
            for (const QLowEnergyDescriptor &d : qAsConst(descriptors_list)) {
                qDebug() << QStringLiteral("d -> ") << d.uuid();
            }
            if (id32 == 0xffe1 || id32 == 0xfff2 || id32 == 0xae01) {
                gattWriteCharacteristic = c;
            } else if (id32 == 0xffe4 || id32 == 0xfff1 || id32 == 0xae02) {
                gattNotifyCharacteristic = c;
            }
        }

        if (!gattWriteCharacteristic.isValid()) {
            qDebug() << QStringLiteral("gattWriteCharacteristic not valid");
            return;
        }
        if (!gattNotifyCharacteristic.isValid()) {
            qDebug() << QStringLiteral("gattNotifyCharacteristic not valid");
            return;
        }

        // establish hook into notifications
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicChanged, this,
                &fitshowtreadmill::characteristicChanged);
        connect(gattCommunicationChannelService, &QLowEnergyService::characteristicWritten, this,
                &fitshowtreadmill::characteristicWritten);
        connect(gattCommunicationChannelService,
                static_cast<void (QLowEnergyService::*)(QLowEnergyService::ServiceError)>(&QLowEnergyService::error),
                this, &fitshowtreadmill::errorService);
        connect(gattCommunicationChannelService, &QLowEnergyService::descriptorWritten, this,
                &fitshowtreadmill::descriptorWritten);

        QByteArray descriptor;
        descriptor.append((char)0x01);
        descriptor.append((char)0x00);
        gattCommunicationChannelService->writeDescriptor(
            gattNotifyCharacteristic.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
    }

    if(gattCommunicationRSCService != nullptr) {
        connect(gattCommunicationRSCService, &QLowEnergyService::characteristicChanged, this, &fitshowtreadmill::characteristicChanged);

        qDebug() << gattCommunicationRSCService->serviceUuid() << QStringLiteral("connected!");

        auto characteristics_list = gattCommunicationRSCService->characteristics();
        for (const QLowEnergyCharacteristic &c : qAsConst(characteristics_list)) {
            auto descriptors_list = c.descriptors();
            for (const QLowEnergyDescriptor &d : qAsConst(descriptors_list)) {
                qDebug() << QStringLiteral("descriptor uuid") << d.uuid() << QStringLiteral("handle") << d.handle();
            }

            if ((c.properties() & QLowEnergyCharacteristic::Notify) == QLowEnergyCharacteristic::Notify) {
                QByteArray descriptor;
                descriptor.append((char)0x01);
                descriptor.append((char)0x00);
                if (c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).isValid()) {
                    gattCommunicationRSCService->writeDescriptor(c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration), descriptor);
                } else {
                    qDebug() << QStringLiteral("ClientCharacteristicConfiguration") << c.uuid()
                                << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).uuid()
                                << c.descriptor(QBluetoothUuid::ClientCharacteristicConfiguration).handle()
                                << QStringLiteral(" is not valid");
                }

                qDebug() << gattCommunicationRSCService->serviceUuid() << c.uuid() << QStringLiteral("notification subscribed!");
            }
        }        
    }
}

void fitshowtreadmill::descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    emit debug(QStringLiteral("descriptorWritten ") + descriptor.name() + QStringLiteral(" ") + newValue.toHex(' '));

    initRequest = true;
    emit connectedAndDiscovered();
}

void fitshowtreadmill::characteristicWritten(const QLowEnergyCharacteristic &characteristic,
                                             const QByteArray &newValue) {
    Q_UNUSED(characteristic);
    emit debug(QStringLiteral("characteristicWritten ") + newValue.toHex(' '));
}

void fitshowtreadmill::askFitshowBikeQuestion(const QString &reason) {
    QSettings settings;
    if (fitshowBikeQuestionAsked ||
        settings.value(QZSettings::fitplus_bike, QZSettings::default_fitplus_bike).toBool() ||
        !settings.value(QZSettings::fitshow_bike_question, QZSettings::default_fitshow_bike_question).toBool())
        return;
    fitshowBikeQuestionAsked = true;
    qDebug() << reason << "- asking whether it is a bike";
    if (homeform::singleton())
        homeform::singleton()->requestFitshowBikeQuestion();
}

void fitshowtreadmill::askFitshowRowerQuestion() {
    QSettings settings;
    if (fitshowRowerQuestionAsked ||
        settings.value(QZSettings::fitshow_rower, QZSettings::default_fitshow_rower).toBool() ||
        !settings.value(QZSettings::fitshow_rower_question, QZSettings::default_fitshow_rower_question).toBool())
        return;
    fitshowRowerQuestionAsked = true;
    qDebug() << "FitShow advertisement says it is a rower - asking whether it is a rower";
    if (homeform::singleton())
        homeform::singleton()->requestFitshowRowerQuestion();
}

void fitshowtreadmill::serviceScanDone(void) {
    emit debug(QStringLiteral("serviceScanDone"));

    gattCommunicationChannelService = m_control->createServiceObject(serviceId);
    if (!gattCommunicationChannelService) {
        qDebug() << "service not valid";
        return;
    }    
    connect(gattCommunicationChannelService, &QLowEnergyService::stateChanged, this, &fitshowtreadmill::stateChanged);
#ifdef _MSC_VER
    // QTBluetooth bug on Win10 (https://bugreports.qt.io/browse/QTBUG-78488)
    QTimer::singleShot(0, [=]() { gattCommunicationChannelService->discoverDetails(); });
#else
    gattCommunicationChannelService->discoverDetails();
#endif

    // FitShow bikes use FS- names too, so don't switch on our own: ask the user once per session; No turns the
    // question off for good. The module says in its advertisement whether it is a treadmill, a bike or a rower:
    // ask about a bike only when it says bike, about a rower only when it says rower (below), never for any other
    // type (treadmill, elliptical, ...). Without
    // that data (no manufacturer data in the advertisement) fall back to FTMS Indoor Bike Data (2AD2), which some
    // FitShow treadmills expose as well.
    int advertisedType = FITSHOW_TYPE_UNKNOWN;
    if (fs_connected) {
        const QVector<quint16> manufacturerIds = bluetoothDevice.manufacturerIds();
        for (quint16 id : manufacturerIds) {
            advertisedType = fitshowAdvertisedType(id, bluetoothDevice.manufacturerData(id));
            if (advertisedType != FITSHOW_TYPE_UNKNOWN)
                break;
        }
        qDebug() << "FitShow advertised type" << advertisedType;
        if (fitshowAdvertisedTypeIsBike(advertisedType))
            askFitshowBikeQuestion(QStringLiteral("FitShow advertisement says it is a bike"));
        // FitShow rowers end up here too unless "FitShow Rower" is on: the same question, only from the
        // advertisement (no fallback when the type is unknown)
        else if (fitshowAdvertisedTypeIsRower(advertisedType))
            askFitshowRowerQuestion();
    }
    if (fs_connected && !fitshowBikeQuestionAsked && advertisedType == FITSHOW_TYPE_UNKNOWN) {
        gattFTMSProbeService = m_control->createServiceObject(QBluetoothUuid((quint16)0x1826));
        if (gattFTMSProbeService) {
            connect(gattFTMSProbeService, &QLowEnergyService::stateChanged, this,
                    [this](QLowEnergyService::ServiceState state) {
                        if (state != QLowEnergyService::ServiceDiscovered ||
                            !gattFTMSProbeService->characteristic(QBluetoothUuid((quint16)0x2AD2)).isValid())
                            return;
                        askFitshowBikeQuestion(QStringLiteral("FitShow device with FTMS Indoor Bike Data"));
                    });
#ifdef _MSC_VER
            QTimer::singleShot(0, [=]() { gattFTMSProbeService->discoverDetails(); });
#else
            gattFTMSProbeService->discoverDetails();
#endif
        }
    }

    if (merach_t12_connected) {
        gattMerachUnlockService = m_control->createServiceObject(
            QBluetoothUuid(QStringLiteral("59554c55-8000-6666-8888-4d4552414348")));
        if (!gattMerachUnlockService) {
            emit debug(QStringLiteral("Merach T12 unlock service missing"));
            return;
        }
        connect(gattMerachUnlockService, &QLowEnergyService::stateChanged, this, &fitshowtreadmill::stateChanged);
        gattMerachUnlockService->discoverDetails();
        return;
    }

    // useful for the cadence
    gattCommunicationRSCService = m_control->createServiceObject(QBluetoothUuid((quint16)0x1814));
    if (!gattCommunicationRSCService) {
        qDebug() << "gattCommunicationFTMSService not valid";
        return;
    } 

#ifdef _MSC_VER
    // QTBluetooth bug on Win10 (https://bugreports.qt.io/browse/QTBUG-78488)
    QTimer::singleShot(0, [=]() { gattCommunicationRSCService->discoverDetails(); });
#else
    gattCommunicationRSCService->discoverDetails();
#endif       
}

void fitshowtreadmill::errorService(QLowEnergyService::ServiceError err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyService::ServiceError>();
    emit debug(QStringLiteral("fitshowtreadmill::errorService ") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void fitshowtreadmill::error(QLowEnergyController::Error err) {
    QMetaEnum metaEnum = QMetaEnum::fromType<QLowEnergyController::Error>();
    emit debug(QStringLiteral("fitshowtreadmill::error ") + QString::fromLocal8Bit(metaEnum.valueToKey(err)) +
               m_control->errorString());
}

void fitshowtreadmill::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    emit debug(QStringLiteral("Found new device: ") + device.name() + QStringLiteral(" (") +
               device.address().toString() + ')');
    if (device.name().toUpper().startsWith(QStringLiteral("MRK-T12-"))) {
        merach_t12_connected = true;
    } else if (device.name().toUpper().startsWith(QStringLiteral("FS-")) ||
        device.name().toUpper().startsWith(QStringLiteral("TR510-T"))) {
        qDebug() << "FS FIX!";
        fs_connected = true;
    } else if (device.name().toUpper().startsWith(QStringLiteral("NOBLEPRO CONNECT"))) {
        qDebug() << "NOBLEPRO FIX!";
        minStepInclinationValue = 0.5;
        noblepro_connected = true;
    } else if (device.name().toUpper().startsWith(QStringLiteral("TUNTURI T80-"))) {
        qDebug() << "TUNTURI T80 detected - ignoring FTMS forcing";
        tunturi_t80_connected = true;
    }

    {
        bluetoothDevice = device;
        m_control = QLowEnergyController::createCentral(bluetoothDevice, this);
        connect(m_control, &QLowEnergyController::serviceDiscovered, this, &fitshowtreadmill::serviceDiscovered);
        connect(m_control, &QLowEnergyController::discoveryFinished, this, &fitshowtreadmill::serviceScanDone);
        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, &fitshowtreadmill::error);
        connect(m_control, &QLowEnergyController::stateChanged, this, &fitshowtreadmill::controllerStateChanged);

        connect(m_control,
                static_cast<void (QLowEnergyController::*)(QLowEnergyController::Error)>(&QLowEnergyController::error),
                this, [this](QLowEnergyController::Error error) {
                    Q_UNUSED(error);
                    Q_UNUSED(this);
                    emit debug(QStringLiteral("Cannot connect to remote device."));
                    searchStopped = false;
                    emit disconnected();
                });
        connect(m_control, &QLowEnergyController::connected, this, [this]() {
            Q_UNUSED(this);
            emit debug(QStringLiteral("Controller connected. Search services..."));
            m_control->discoverServices();
        });
        connect(m_control, &QLowEnergyController::disconnected, this, [this]() {
            cancelWorkoutStart();
            Q_UNUSED(this);
            emit debug(QStringLiteral("LowEnergy controller disconnected"));
            searchStopped = false;
            emit disconnected();
        });

        // Connect
        m_control->connectToDevice();
        return;
    }
}

bool fitshowtreadmill::connected() {
    if (!m_control) {
        return false;
    }
    return m_control->state() == QLowEnergyController::DiscoveredState;
}

void fitshowtreadmill::searchingStop() { searchStopped = true; }

void fitshowtreadmill::controllerStateChanged(QLowEnergyController::ControllerState state) {
    qDebug() << QStringLiteral("controllerStateChanged") << state;
    if (state == QLowEnergyController::UnconnectedState && m_control) {
        cancelQueuedMotion();
        cancelPendingPause(QStringLiteral("connection lost"));
        m_writeQueue.forgetStatus();
        pauseFallbackAllowed = false;
        IS_PAUSE = false;
        CURRENT_STATUS = FITSHOW_STATUS_NORMAL;
        clearFsResume();
        m_fsHadPause = false;
        cancelPendingStartTarget(QStringLiteral("connection lost"));
        qDebug() << QStringLiteral("trying to connect back again...");
        initDone = false;
        connectBackLater();
    }
}

bool fitshowtreadmill::autoPauseWhenSpeedIsZero() {
    if (rawSpeed.value() == 0 && (lastStart == 0 || QZClock::currentMSecsSinceEpoch() > (lastStart + 10000)))
        return true;
    else
        return false;
}

bool fitshowtreadmill::autoStartWhenSpeedIsGreaterThenZero() {
    if (rawSpeed.value() > 0 && (lastStop == 0 || QZClock::currentMSecsSinceEpoch() > (lastStop + 25000)) && requestStop == -1)
        return true;
    else
        return false;
}

double fitshowtreadmill::minStepInclination() { return minStepInclinationValue; }

void fitshowtreadmill::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0)
        percentage = 0;
    changeInclination(qRound(grade), qRound(percentage));
}
