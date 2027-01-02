#include "trainprogramtestsuite.h"
#include "devices/bike.h"
#include "trainprogram.h"
#include <QTemporaryDir>
#include <QTimer>
#include <QThread>
#include "devices/bluetooth.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "Tools/testsettings.h"
#include "homeform.h"
#include "fitdatabaseprocessor.h"
#include <QQmlApplicationEngine>
#include <QEventLoop>
#include <QDir>
#include <functional>

namespace {
struct FitshowDeviceSlot {
    using type = fitshowtreadmill *bluetooth::*;
    friend type fitshowDeviceSlot(FitshowDeviceSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessDeviceSlot {
    friend typename Tag::type fitshowDeviceSlot(Tag) { return Member; }
};
template struct AccessDeviceSlot<FitshowDeviceSlot, &bluetooth::fitshowTreadmill>;

struct FitshowFsProfileSlot {
    using type = bool fitshowtreadmill::*;
    friend type fitshowFsProfileSlot(FitshowFsProfileSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessFsProfileSlot {
    friend typename Tag::type fitshowFsProfileSlot(Tag) { return Member; }
};
template struct AccessFsProfileSlot<FitshowFsProfileSlot, &fitshowtreadmill::fs_connected>;

struct FitshowQueueSlot {
    using type = FitShowCommandQueue fitshowtreadmill::*;
    friend type fitshowQueueSlot(FitshowQueueSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessQueueSlot {
    friend typename Tag::type fitshowQueueSlot(Tag) { return Member; }
};
template struct AccessQueueSlot<FitshowQueueSlot, &fitshowtreadmill::m_writeQueue>;
struct FitshowArmedTimeSlot {
    using type = qint64 fitshowtreadmill::*;
    friend type fitshowArmedTimeSlot(FitshowArmedTimeSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessArmedTimeSlot {
    friend typename Tag::type fitshowArmedTimeSlot(Tag) { return Member; }
};
template struct AccessArmedTimeSlot<FitshowArmedTimeSlot, &fitshowtreadmill::m_workoutArmedAt>;

struct HomeProgramSlot {
    using type = trainprogram *homeform::*;
    friend type homeProgramSlot(HomeProgramSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessHomeProgramSlot {
    friend typename Tag::type homeProgramSlot(Tag) { return Member; }
};
template struct AccessHomeProgramSlot<HomeProgramSlot, &homeform::trainProgram>;
struct HomeStoppedSlot {
    using type = bool homeform::*;
    friend type homeStoppedSlot(HomeStoppedSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessHomeStoppedSlot {
    friend typename Tag::type homeStoppedSlot(Tag) { return Member; }
};
template struct AccessHomeStoppedSlot<HomeStoppedSlot, &homeform::stopped>;
struct HomeSpeedTimeSlot {
    using type = QDateTime homeform::*;
    friend type homeSpeedTimeSlot(HomeSpeedTimeSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessHomeSpeedTimeSlot {
    friend typename Tag::type homeSpeedTimeSlot(Tag) { return Member; }
};
template struct AccessHomeSpeedTimeSlot<HomeSpeedTimeSlot, &homeform::lastTrainingProgramSpeedChange>;
struct HomeSingletonSlot {
    using type = homeform **;
    friend type homeSingletonSlot(HomeSingletonSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessHomeSingletonSlot {
    friend typename Tag::type homeSingletonSlot(Tag) { return Member; }
};
template struct AccessHomeSingletonSlot<HomeSingletonSlot, &homeform::m_singleton>;
struct HomeFitProcessorSlot {
    using type = FitDatabaseProcessor *homeform::*;
    friend type homeFitProcessorSlot(HomeFitProcessorSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessHomeFitProcessorSlot {
    friend typename Tag::type homeFitProcessorSlot(Tag) { return Member; }
};
template struct AccessHomeFitProcessorSlot<HomeFitProcessorSlot, &homeform::fitProcessor>;
struct ProcessorDatabaseSlot {
    using type = QSqlDatabase FitDatabaseProcessor::*;
    friend type processorDatabaseSlot(ProcessorDatabaseSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessProcessorDatabaseSlot {
    friend typename Tag::type processorDatabaseSlot(Tag) { return Member; }
};
template struct AccessProcessorDatabaseSlot<ProcessorDatabaseSlot, &FitDatabaseProcessor::db>;

// Declared before the form so its worker outlives the form but not the test.
class ScopedHomeFitProcessor {
public:
    void capture(homeform &form) { processor = form.*homeFitProcessorSlot(HomeFitProcessorSlot{}); }
    ~ScopedHomeFitProcessor() {
        if (!processor) return;
        QThread *worker = processor->thread();
        QThread *owner = QThread::currentThread();
        // The processor owns its QThread: it must not delete itself on that thread.
        QObject::disconnect(worker, &QThread::finished, processor, &QObject::deleteLater);
        const bool moved = QMetaObject::invokeMethod(processor, [this, owner] {
            auto &db = processor->*processorDatabaseSlot(ProcessorDatabaseSlot{});
            db.close();
            db = QSqlDatabase();
            processor->moveToThread(owner);
        }, Qt::BlockingQueuedConnection);
        EXPECT_TRUE(moved);
        if (!moved) return;
        processor->stopProcessing();
        EXPECT_TRUE(worker->wait());
        delete processor;
        EXPECT_FALSE(QSqlDatabase::contains(FitDatabaseProcessor::DB_CONNECTION_NAME));
    }
private:
    FitDatabaseProcessor *processor = nullptr;
};
#ifndef Q_OS_IOS
struct HomeBrowserSlot {
    using type = QMdnsEngine::Browser *homeform::*;
    friend type homeBrowserSlot(HomeBrowserSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessHomeBrowserSlot {
    friend typename Tag::type homeBrowserSlot(Tag) { return Member; }
};
template struct AccessHomeBrowserSlot<HomeBrowserSlot, &homeform::iphone_browser>;
#endif
struct ProgramTimerSlot {
    using type = QTimer trainprogram::*;
    friend type programTimerSlot(ProgramTimerSlot);
};
template <typename Tag, typename Tag::type Member> struct AccessProgramTimerSlot {
    friend typename Tag::type programTimerSlot(Tag) { return Member; }
};
template struct AccessProgramTimerSlot<ProgramTimerSlot, &trainprogram::timer>;

// Replace only the BLE boundary: update, command queue and packet parser are real.
class ReplayFitshow : public fitshowtreadmill {
public:
    ReplayFitshow() : fitshowtreadmill(200, false, false) { initializeReplay(); }
    explicit ReplayFitshow(double initialSpeed) : fitshowtreadmill(200, false, false, initialSpeed) { initializeReplay(); }
    void initializeReplay() {
        findChild<QTimer *>()->stop();
        // Parser reads controller error state on RUNNING; never connect this stub.
        m_control = QLowEnergyController::createCentral(
            QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("00:00:00:00:00:01")), QStringLiteral("replay"), 0), this);
    }
    QList<QByteArray> writes;
    std::function<void(const QByteArray &)> onWrite;
    bool linkUp = true;
    bool closedLoopActive() const { return m_runnController.active(); }
    double closedLoopTarget() const { return m_runnController.target(); }
    double closedLoopCommand() const { return m_runnController.command(); }
    double pendingIncline() const { return requestInclination; }
    double physicalSpeed() { return rawSpeed.value(); }
    void tick() { ASSERT_TRUE(QMetaObject::invokeMethod(this, "update", Qt::DirectConnection)); }
    void startReplayTimer() { findChild<QTimer *>()->start(200); }
    void externalSpeed(double speed) { Speed = speed; }
    void priorSpeed(double speed) { lastSpeed = speed; }
    void receive(const char *hex) {
        ASSERT_TRUE(QMetaObject::invokeMethod(this, "characteristicChanged", Qt::DirectConnection,
                    Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()),
                    Q_ARG(QByteArray, QByteArray::fromHex(hex))));
    }
protected:
    bool transportConnected() const override { return linkUp; }
    bool transportReady() const override { return true; }
    void writeCharacteristic(const uint8_t *data, uint8_t size, const QString &) override {
        writes.append(QByteArray(reinterpret_cast<const char *>(data), size));
        if (onWrite) onWrite(writes.last());
    }
};
}

namespace {
void replayStartupOrdering(int scenario) {
    SCOPED_TRACE(scenario);
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow startup ordering"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow;
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    const QByteArray start = QByteArray::fromHex("02530100000000000000005203");
    const QByteArray bootstrap = QByteArray::fromHex("02530205005403");
    const QByteArray target = QByteArray::fromHex("02530268003903");
    if (scenario == 0 || scenario == 5) {
        const uint8_t unrelated[] = {0x54, 0x01};
        (device->*fitshowQueueSlot(FitshowQueueSlot{})).enqueue(unrelated, sizeof(unrelated), "unrelated");
    }
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart();
    if (scenario == 5)
        device->receive("025102035003"); // stale countdown before this Start is dispatched
    for (int i = 0; i < 10 && !device->writes.contains(start); ++i) { program.scheduler(); device->tick(); }
    ASSERT_TRUE(device->writes.contains(start));
    EXPECT_FALSE(device->writes.contains(target));
    if (scenario == 1 || scenario == 3 || scenario == 4) {
        device->receive("025102035003"); // countdown after START write, before its delayed ACK
        program.scheduler(); device->tick();
        EXPECT_FALSE(device->writes.contains(bootstrap));
        EXPECT_FALSE(device->writes.contains(target));
    }
    device->receive("025301035103"); device->tick();
    ASSERT_TRUE(device->writes.contains(bootstrap));
    device->receive(bootstrap.toHex().constData());
    if (scenario == 3) device->stop(false);
    if (scenario == 4) device->changeSpeed(6.0);
    if (scenario == 0 || scenario == 2) device->receive("025102035003");
    device->receive("025102025103"); device->receive("025102015203");
    program.scheduler(); device->tick();
    EXPECT_FALSE(device->writes.contains(target));
    if (scenario == 2) {
        device->receive("025103030002000000000000003300006003"); // RUNNING 0.3 during acceleration
        program.scheduler(); device->tick();
        EXPECT_FALSE(device->writes.contains(target));
    }
    device->receive("025103050002000000000000003300006603"); // RUNNING 0.5
    for (int i = 0; i < 8 && !device->writes.contains(target); ++i) { program.scheduler(); device->tick(); }
    if (scenario >= 3) {
        EXPECT_FALSE(device->writes.contains(target));
        if (scenario == 4)
            EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0253023c006d03")));
        else
            EXPECT_FALSE(device->closedLoopActive());
        return;
    }
    EXPECT_EQ(1, device->writes.count(target));
    EXPECT_FALSE(device->closedLoopActive());
}
}

TEST(FitShowProductionReplay, HomeformDestroysIphoneBrowserBeforeItsCache) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    struct RestoreDirectory {
        QString original = QDir::currentPath();
        ~RestoreDirectory() { QDir::setCurrent(original); }
    } restoreDirectory;
    ASSERT_TRUE(QDir::setCurrent(sandbox.path()));
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Homeform browser lifetime"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    QQmlApplicationEngine engine;
    engine.loadData("import QtQml 2.0\nQtObject { property QtObject home: QtObject { objectName: 'home' } }");
    ASSERT_FALSE(engine.rootObjects().isEmpty());
    struct RestoreSingleton {
        homeform **slot = homeSingletonSlot(HomeSingletonSlot{});
        homeform *original = *slot;
        ~RestoreSingleton() { *slot = original; }
    } restoreSingleton;
    QPointer<QMdnsEngine::Browser> browser;
    ScopedHomeFitProcessor history;
    {
        homeform form(&engine, &manager);
        history.capture(form);
        browser = form.*homeBrowserSlot(HomeBrowserSlot{});
        ASSERT_FALSE(browser.isNull());
        auto &program = form.*homeProgramSlot(HomeProgramSlot{});
        delete program;
        program = nullptr;
    }
    EXPECT_TRUE(browser.isNull());
    // Avoid leaving a live timer pointing at a destroyed cache in the failing case.
    delete browser.data();
#else
    GTEST_SKIP() << "HomeForm storage is isolated by temporary working directory only on Linux desktop";
#endif
}

static void replayHomeformStart(bool withIncline, int invalidateOwner = 0) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    struct RestoreDirectory {
        QString original = QDir::currentPath();
        ~RestoreDirectory() { QDir::setCurrent(original); }
    } restoreDirectory;
    ASSERT_TRUE(QDir::setCurrent(sandbox.path()));
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow Homeform Start"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn 7C46E232"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    if (invalidateOwner == 17) settings.qsettings.setValue(QZSettings::speed_gain, 1.03);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    QQmlApplicationEngine engine;
    engine.loadData("import QtQml 2.0\nQtObject { property QtObject home: QtObject { objectName: 'home' } }");
    ASSERT_FALSE(engine.rootObjects().isEmpty());
    struct RestoreSingleton {
        homeform **slot = homeSingletonSlot(HomeSingletonSlot{});
        homeform *original = *slot;
        ~RestoreSingleton() { *slot = original; }
    } restoreSingleton;
    ScopedHomeFitProcessor history;
    homeform form(&engine, &manager);
    history.capture(form);
    const QDateTime beforeSpeed = form.*homeSpeedTimeSlot(HomeSpeedTimeSlot{});
    for (QTimer *timer : form.findChildren<QTimer *>(QString(), Qt::FindDirectChildrenOnly)) timer->stop();
    auto &program = form.*homeProgramSlot(HomeProgramSlot{});
    delete program;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    if (withIncline) row.inclination = 4;
    program = new trainprogram({row}, &manager);
    EXPECT_TRUE(QMetaObject::invokeMethod(&form, "trainProgramSignals", Qt::DirectConnection));
    int ordinarySpeedRequests = 0, startupNotifications = 0;
    QList<double> ordinarySpeeds, ordinaryInclines;
    QObject::connect(program, &trainprogram::changeSpeed, &form, [&](double) { ++ordinarySpeedRequests; });
    QObject::connect(program, &trainprogram::changeSpeed, &form, [&](double speed) { ordinarySpeeds.append(speed); });
    QObject::connect(program, &trainprogram::changeInclination, &form, [&](double incline, double) { ordinaryInclines.append(incline); });
    QObject::connect(program, &trainprogram::workoutStartSpeedQueued, &form, [&](double) { ++startupNotifications; });
    QTimer &scheduler = program->*programTimerSlot(ProgramTimerSlot{});
    int schedulerTicks = 0;
    QObject::connect(&scheduler, &QTimer::timeout, &form, [&] { ++schedulerTicks; });
    const QByteArray start = QByteArray::fromHex("02530100000000000000005203");
    const QByteArray bootstrap = QByteArray::fromHex("02530208005903");
    const QByteArray target = QByteArray::fromHex(invalidateOwner == 16 ? "02530264003503" :
                                                   invalidateOwner == 17 ? "02530265003403" : "02530268003903");
    if (invalidateOwner == 16)
        device->receive("02500264003603"); // reported maximum: 10.0 km/h
    device->externalSpeed(0);
    device->startReplayTimer();
    form.*homeStoppedSlot(HomeStoppedSlot{}) = true;
    EXPECT_TRUE(QMetaObject::invokeMethod(&form, "Start", Qt::DirectConnection));
    EXPECT_TRUE(program->isStarted());
    if (invalidateOwner >= 12 && invalidateOwner <= 14) {
        int afterManualAck = -1;
        if (invalidateOwner == 13) {
            device->tick();
            device->receive("025301035103");
            device->tick();
            device->receive("02530208005903");
            device->receive("025102035003");
            device->receive("025102025103");
            device->receive("025102015203");
            device->receive("025103080002000000000000003300006b03");
            device->changeSpeed(6.0);
            QEventLoop manualLoop;
            QTimer acknowledge;
            int consumedManual = 0;
            bool acknowledgedManual = false;
            QObject::connect(&acknowledge, &QTimer::timeout, &manualLoop, [&] {
                while (consumedManual < device->writes.size()) {
                    const QByteArray frame = device->writes.at(consumedManual++);
                    if (frame == start) device->receive("025301035103");
                    else if (frame == bootstrap) device->receive("02530208005903");
                    else if (frame == QByteArray::fromHex("0253023c006d03")) {
                        device->receive("0253023c006d03");
                        acknowledgedManual = true;
                        manualLoop.quit();
                    }
                }
            });
            acknowledge.start(20);
            QTimer::singleShot(4000, &manualLoop, &QEventLoop::quit);
            manualLoop.exec();
            ASSERT_TRUE(acknowledgedManual);
            EXPECT_DOUBLE_EQ(0.8, device->physicalSpeed());
            afterManualAck = device->writes.size();
        }
        if (invalidateOwner == 14) EXPECT_TRUE(QMetaObject::invokeMethod(&form, "Stop", Qt::DirectConnection));
        device->externalSpeed(1.0); // Runn moves before the staged target is released.
        QEventLoop earlyLoop;
        QTimer::singleShot(2500, &earlyLoop, &QEventLoop::quit);
        earlyLoop.exec();
        if (invalidateOwner == 12) {
            EXPECT_EQ(ordinarySpeeds, QList<double>({10.4}));
            EXPECT_EQ(ordinaryInclines, QList<double>({4.0}));
            EXPECT_GE(program->state().ticks, 1);
            program->restart();
            program->scheduler();
            EXPECT_EQ(ordinarySpeeds, QList<double>({10.4, 10.4}));
            EXPECT_EQ(ordinaryInclines, QList<double>({4.0, 4.0}));
        } else {
            EXPECT_TRUE(ordinarySpeeds.isEmpty());
            EXPECT_FALSE(device->writes.contains(target));
            if (invalidateOwner == 13) {
                EXPECT_TRUE(ordinaryInclines.isEmpty());
                ASSERT_GE(afterManualAck, 0);
                for (int i = afterManualAck; i < device->writes.size(); ++i) {
                    const QByteArray frame = device->writes.at(i);
                    if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
                        EXPECT_NE(uint8_t(frame[3]), 8) << frame.toHex().constData();
                        EXPECT_NE(uint8_t(frame[3]), 104) << frame.toHex().constData();
                    }
                }
                EXPECT_TRUE(device->closedLoopActive());
                EXPECT_DOUBLE_EQ(6.0, device->closedLoopTarget());
                // A later explicit incline remains available once the motor reaches 6.
                device->receive("0251033c0002000000000000003300005f03");
                device->changeInclination(5, 5);
                QEventLoop inclineLoop;
                QTimer::singleShot(700, &inclineLoop, &QEventLoop::quit);
                inclineLoop.exec();
                EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0253023c056803")));
            }
        }
        EXPECT_EQ(startupNotifications, 0);
        EXPECT_GE(schedulerTicks, 2);
        device->stop(false);
        device->findChild<QTimer *>()->stop();
        delete program;
        program = nullptr;
        return;
    }
    QEventLoop loop;
    QTimer transport;
    int consumed = 0;
    int runningCount = 0;
    bool countdownFinished = false;
    bool targetAcknowledged = false;
    bool manualAcknowledged = false;
    int manualAckWriteCount = -1;
    int writesAtInvalidation = -1;
    bool invalidatedDuringWrite = false;
    QTimer running;
    device->onWrite = [&](const QByteArray &frame) {
        if (invalidateOwner < 6 || invalidateOwner >= 15 || invalidatedDuringWrite || frame != QByteArray::fromHex("02530268043d03"))
            return;
        invalidatedDuringWrite = true;
        EXPECT_FALSE(device->closedLoopActive());
        QEventLoop nested;
        QTimer::singleShot(0, &nested, [&] {
            writesAtInvalidation = device->writes.size();
            if (invalidateOwner == 6) { delete program; program = nullptr; }
            else if (invalidateOwner == 7) { program->restart(); scheduler.stop(); }
            else if (invalidateOwner == 8) { program->enabled = false; scheduler.stop(); }
            else if (invalidateOwner == 10) {
                scheduler.stop();
                running.stop();
                device->receive("025103140002000000000000003300007703");
            } else if (invalidateOwner == 11) {
                scheduler.stop();
                device->linkUp = false;
            } else { scheduler.stop(); }
            nested.quit();
        });
        nested.exec();
    };
    QObject::connect(&transport, &QTimer::timeout, &loop, [&] {
        while (consumed < device->writes.size()) {
            const QByteArray frame = device->writes.at(consumed++);
            if (frame == start) {
                QTimer::singleShot(100, &loop, [&] { device->receive("025301035103"); });
            } else if (frame == bootstrap) {
                QTimer::singleShot(100, &loop, [&] { device->receive("02530208005903"); });
                QTimer::singleShot(200, &loop, [&] { device->receive("025102035003"); });
                QTimer::singleShot(400, &loop, [&] { device->receive("025102025103"); });
                QTimer::singleShot(600, &loop, [&] { device->receive("025102015203"); countdownFinished = true; });
            } else if (frame == target) {
                device->receive(target.toHex().constData());
                targetAcknowledged = true;
                if (invalidateOwner == 18) {
                    EXPECT_TRUE(QMetaObject::invokeMethod(&form, "Stop", Qt::DirectConnection));
                    manualAckWriteCount = device->writes.size();
                    device->externalSpeed(1.0);
                    continue;
                }
                if (invalidateOwner == 15) {
                    EXPECT_DOUBLE_EQ(0.8, device->physicalSpeed());
                    device->changeSpeed(6.0);
                    continue;
                }
                device->externalSpeed(1.0); // let the actual first row advance
                if (invalidateOwner && invalidateOwner < 15) {
                    EXPECT_TRUE(QMetaObject::invokeMethod(program, "scheduler", Qt::DirectConnection));
                    EXPECT_EQ(4.0, device->pendingIncline());
                    if (invalidateOwner < 6) writesAtInvalidation = device->writes.size();
                }
                if (invalidateOwner == 1) {
                    delete program;
                    program = nullptr;
                } else if (invalidateOwner == 2) {
                    program->restart();
                    scheduler.stop();
                } else if (invalidateOwner == 3) {
                    scheduler.stop();
                    device->changeSpeed(6.0);
                } else if (invalidateOwner == 4) {
                    delete program;
                    program = new trainprogram({row}, &manager);
                } else if (invalidateOwner == 5) {
                    program->enabled = false;
                    scheduler.stop();
                }
            } else if (invalidateOwner == 15 && frame == QByteArray::fromHex("0253023c006d03")) {
                device->receive(frame.toHex().constData());
                manualAcknowledged = true;
                manualAckWriteCount = device->writes.size();
                EXPECT_DOUBLE_EQ(0.8, device->physicalSpeed());
                device->externalSpeed(1.0);
                program->scheduler();
            } else if (frame == QByteArray::fromHex("02530268043d03") ||
                       (invalidateOwner == 16 && frame == QByteArray::fromHex("02530264043103")) ||
                       (invalidateOwner == 17 && frame == QByteArray::fromHex("02530265043003"))) {
                device->receive(frame.toHex().constData());
            }
        }
    });
    QObject::connect(&running, &QTimer::timeout, &loop, [&] {
        if (countdownFinished) {
            ++runningCount;
            device->receive(targetAcknowledged && invalidateOwner != 15 && invalidateOwner != 18 ?
                            (invalidateOwner == 16 ? "025103640002000000000000003300000703" :
                             invalidateOwner == 17 ? "025103650002000000000000003300000603" :
                                                     "025103680002000000000000003300000b03") :
                            "025103080002000000000000003300006b03");
        }
    });
    transport.start(25); running.start(200);
    QTimer::singleShot(4500, &loop, &QEventLoop::quit);
    loop.exec();
    transport.stop(); running.stop();
    if (invalidateOwner == 15) {
        EXPECT_TRUE(targetAcknowledged);
        ASSERT_TRUE(manualAcknowledged);
        EXPECT_TRUE(ordinaryInclines.isEmpty());
        EXPECT_TRUE(ordinarySpeeds.isEmpty());
        EXPECT_GE(program->state().ticks, 1);
        for (int i = manualAckWriteCount; i < device->writes.size(); ++i) {
            const QByteArray frame = device->writes.at(i);
            if (frame.startsWith(QByteArray::fromHex("025302"))) {
                EXPECT_NE(uint8_t(frame[3]), 8) << frame.toHex().constData();
                EXPECT_NE(uint8_t(frame[3]), 104) << frame.toHex().constData();
            }
        }
        device->stop(false);
        device->findChild<QTimer *>()->stop();
        delete program; program = nullptr;
        return;
    }
    if (invalidateOwner == 18) {
        EXPECT_TRUE(targetAcknowledged);
        EXPECT_GE(manualAckWriteCount, 0);
        EXPECT_TRUE(ordinaryInclines.isEmpty());
        EXPECT_TRUE(ordinarySpeeds.isEmpty());
        EXPECT_FALSE(device->closedLoopActive());
        for (int i = manualAckWriteCount; i < device->writes.size(); ++i)
            EXPECT_FALSE(device->writes.at(i).startsWith(QByteArray::fromHex("025302")));
        device->stop(false);
        device->findChild<QTimer *>()->stop();
        delete program; program = nullptr;
        return;
    }
    if (invalidateOwner == 16 || invalidateOwner == 17) {
        EXPECT_TRUE(targetAcknowledged);
        EXPECT_EQ(1, device->writes.count(target));
        EXPECT_EQ(1, device->writes.count(QByteArray::fromHex(invalidateOwner == 16 ? "02530264043103" : "02530265043003")));
        EXPECT_TRUE(device->closedLoopActive());
        EXPECT_NEAR(invalidateOwner == 16 ? 10.0 : 10.1, device->closedLoopTarget(), 0.00001);
        EXPECT_NEAR(invalidateOwner == 16 ? 10.0 : 10.1, device->closedLoopCommand(), 0.00001);
        EXPECT_TRUE(settings.qsettings.value(QZSettings::treadmill_runn_closed_loop).toBool());
        EXPECT_EQ(1, startupNotifications);
        device->stop(false);
        device->findChild<QTimer *>()->stop();
        delete program; program = nullptr;
        return;
    }
    if (invalidateOwner && invalidateOwner != 9) {
        EXPECT_TRUE(targetAcknowledged);
        EXPECT_GE(runningCount, 3);
        if (invalidateOwner == 3) {
            EXPECT_TRUE(device->closedLoopActive());
            EXPECT_DOUBLE_EQ(6.0, device->closedLoopTarget());
        } else {
            EXPECT_FALSE(device->closedLoopActive());
        }
        EXPECT_EQ(1, device->writes.count(target));
        EXPECT_EQ(invalidateOwner >= 6 ? 1 : 0, device->writes.count(QByteArray::fromHex("02530268043d03")));
        if (invalidateOwner >= 6) EXPECT_TRUE(invalidatedDuringWrite);
        if (invalidateOwner == 10) EXPECT_DOUBLE_EQ(2.0, device->physicalSpeed());
        ASSERT_GE(writesAtInvalidation, 0);
        for (int i = writesAtInvalidation; i < device->writes.size(); ++i) {
            const QByteArray frame = device->writes.at(i);
            if (frame.startsWith(QByteArray::fromHex("025302")))
                EXPECT_TRUE(invalidateOwner == 3 && frame == QByteArray::fromHex("0253023c006d03"))
                    << "unexpected speed/incline frame " << frame.toHex().constData();
        }
        device->stop(false);
        device->findChild<QTimer *>()->stop();
        delete program;
        program = nullptr;
        return;
    }
    if (invalidateOwner != 9) EXPECT_GE(schedulerTicks, 3);
    EXPECT_GE(runningCount, 2);
    EXPECT_GE(device->writes.indexOf(start), 0);
    EXPECT_GT(device->writes.indexOf(bootstrap), device->writes.indexOf(start));
    EXPECT_GT(device->writes.indexOf(target), device->writes.indexOf(bootstrap));
    EXPECT_EQ(1, device->writes.count(target));
    EXPECT_EQ(withIncline ? 1 : 0, device->writes.count(QByteArray::fromHex("02530268043d03")));
    EXPECT_EQ(ordinarySpeedRequests, 0);
    EXPECT_EQ(startupNotifications, 1);
    EXPECT_GT(form.*homeSpeedTimeSlot(HomeSpeedTimeSlot{}), beforeSpeed);
    EXPECT_TRUE(device->closedLoopActive()) << "configured feedback must resume after acknowledged convergence";
    if (invalidateOwner == 9) EXPECT_TRUE(invalidatedDuringWrite);
    EXPECT_GT(program->totalElapsedTime(), QTime(0, 0));
    EXPECT_TRUE(settings.qsettings.value(QZSettings::treadmill_runn_closed_loop).toBool());
    scheduler.stop();
    // Feed the real controller through fresh Runn metrics and physical status.
    // A pre-convergence reading must not produce an immediate correction.
    const QByteArray correction = QByteArray::fromHex(withIncline ? "0253026a043f03" : "0253026a003b03");
    QEventLoop feedbackLoop;
    QTimer motorFeedback, runnFeedback, correctionAck;
    bool corrected = false;
    int feedbackConsumed = device->writes.size();
    QObject::connect(&correctionAck, &QTimer::timeout, &feedbackLoop, [&] {
        while (feedbackConsumed < device->writes.size()) {
            if (device->writes.at(feedbackConsumed++) == correction) {
                device->receive(correction.toHex().constData());
                corrected = true;
            }
        }
    });
    QObject::connect(&motorFeedback, &QTimer::timeout, &feedbackLoop, [&] {
        device->receive(withIncline ? (corrected ? "0251036a0402000000000000003300000d03"
                                                : "025103680402000000000000003300000f03")
                                    : (corrected ? "0251036a0002000000000000003300000903"
                                                 : "025103680002000000000000003300000b03"));
    });
    QObject::connect(&runnFeedback, &QTimer::timeout, &feedbackLoop, [&] { device->externalSpeed(9.8); });
    correctionAck.start(25); motorFeedback.start(200); runnFeedback.start(1000);
    QTimer::singleShot(3500, &feedbackLoop, &QEventLoop::quit);
    feedbackLoop.exec();
    EXPECT_EQ(device->writes.count(correction), 0) << "controller throttle must prevent early correction";
    QTimer::singleShot(6500, &feedbackLoop, &QEventLoop::quit);
    feedbackLoop.exec();
    EXPECT_EQ(device->writes.count(correction), 1) << "fresh Runn samples should correct the motor after the throttle";
    EXPECT_EQ(device->writes.count(target), 1) << "convergence must not resend the startup target";
    motorFeedback.stop(); runnFeedback.stop();
    device->stop(false);
    device->findChild<QTimer *>()->stop();
    scheduler.stop();
    delete program;
    program = nullptr;
#else
    Q_UNUSED(withIncline);
    Q_UNUSED(invalidateOwner);
    GTEST_SKIP() << "HomeForm storage is isolated by temporary working directory only on Linux desktop";
#endif
}

TEST(FitShowProductionReplay, SimulatedHomeformConvergenceRetainsInvalidInclineAndRearmsRunn) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    struct RestoreDirectory { QString original = QDir::currentPath(); ~RestoreDirectory() { QDir::setCurrent(original); } } restoreDirectory;
    ASSERT_TRUE(QDir::setCurrent(sandbox.path()));
    struct ResetClock { ~ResetClock() { QZClock::useRealTime(); } } resetClock;
    QZClock::simulate(1000000);
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow simulated convergence"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    QQmlApplicationEngine engine;
    engine.loadData("import QtQml 2.0\nQtObject { property QtObject home: QtObject { objectName: 'home' } }");
    ASSERT_FALSE(engine.rootObjects().isEmpty());
    struct RestoreSingleton { homeform **slot = homeSingletonSlot(HomeSingletonSlot{}); homeform *original = *slot;
        ~RestoreSingleton() { *slot = original; } } restoreSingleton;
    ScopedHomeFitProcessor history;
    homeform form(&engine, &manager);
    history.capture(form);
    for (QTimer *timer : form.findChildren<QTimer *>(QString(), Qt::FindDirectChildrenOnly)) timer->stop();
    auto &program = form.*homeProgramSlot(HomeProgramSlot{});
    delete program;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true; row.inclination = 4;
    program = new trainprogram({row}, &manager);
    ASSERT_TRUE(QMetaObject::invokeMethod(&form, "trainProgramSignals", Qt::DirectConnection));
    device->receive("0250030f00025e03");
    device->externalSpeed(0);
    form.*homeStoppedSlot(HomeStoppedSlot{}) = true;
    ASSERT_TRUE(QMetaObject::invokeMethod(&form, "Start", Qt::DirectConnection));
    for (int i = 0; i < 10 && !device->writes.contains(QByteArray::fromHex("02530100000000000000005203")); ++i) { program->scheduler(); device->tick(); }
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530100000000000000005203")));
    device->receive("025301035103"); device->tick();
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530208005903")));
    device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080402000000000000003300006f03");
    const QByteArray target = QByteArray::fromHex("02530268043d03");
    for (int i = 0; i < 10 && !device->writes.contains(target); ++i) { program->scheduler(); device->tick(); }
    ASSERT_TRUE(device->writes.contains(target)) << "writes: " << [&] { QByteArray all; for (const auto &w : device->writes) all += w.toHex() + ' '; return all.toStdString(); }();
    device->receive(target.toHex().constData());
    device->externalSpeed(1.0); program->scheduler();
    ASSERT_DOUBLE_EQ(4.0, device->pendingIncline());
    const int beforeConvergence = device->writes.size();
    for (int i = 0; i < 3; ++i) {
        QZClock::simulate(1000200 + 200 * i);
        device->receive(i == 2 ? "025103685202000000000000003300005903" :
                                  "025103680402000000000000003300000f03"); // final sample has invalid incline 82
    }
    EXPECT_EQ(1, device->writes.mid(beforeConvergence).count(target));
    EXPECT_TRUE(device->closedLoopActive());
    for (int i = 1; i <= 10; ++i) {
        QZClock::simulate(1000600 + i * 1000);
        device->externalSpeed(9.8);
        device->receive("025103680402000000000000003300000f03");
        device->tick();
    }
    EXPECT_EQ(1, device->writes.count(QByteArray::fromHex("0253026a043f03")));
    EXPECT_EQ(2, device->writes.count(target));
    for (const QByteArray &frame : device->writes.mid(beforeConvergence)) {
        if (frame.startsWith(QByteArray::fromHex("025302"))) {
            ASSERT_EQ(7, frame.size());
            EXPECT_TRUE(uint8_t(frame[3]) == 104 || uint8_t(frame[3]) == 106) << frame.toHex().constData();
        }
    }
    (program->*programTimerSlot(ProgramTimerSlot{})).stop();
    delete program; program = nullptr;
#else
    GTEST_SKIP() << "HomeForm storage is isolated by temporary working directory only on Linux desktop";
#endif
}

TEST(FitShowProductionReplay, HomeformStartRunsRealSchedulerWithCapturedResponses) { replayHomeformStart(true); }
TEST(FitShowProductionReplay, StopAfterReleaseWinsBeforeFirstRow) { replayHomeformStart(true, 18); }
TEST(FitShowProductionReplay, GainAdjustedRoundedWireSpeedConverges) { replayHomeformStart(true, 17); }
TEST(FitShowProductionReplay, ClampedStartupWireSpeedConverges) { replayHomeformStart(true, 16); }
TEST(FitShowProductionReplay, ManualAfterReleaseWinsBeforeFirstRow) { replayHomeformStart(true, 15); }
TEST(FitShowProductionReplay, EarlyRunnMotionAppliesFirstRowNormally) { replayHomeformStart(true, 12); }
TEST(FitShowProductionReplay, EarlyManualSpeedWinsOverRunnMotion) { replayHomeformStart(true, 13); }
TEST(FitShowProductionReplay, EarlyStopWinsOverRunnMotion) { replayHomeformStart(true, 14); }
TEST(FitShowProductionReplay, HomeformStartWithoutInclineRearmsRunn) { replayHomeformStart(false); }
TEST(FitShowProductionReplay, DestroyedWorkoutDoesNotRearmRunn) { replayHomeformStart(true, 1); }
TEST(FitShowProductionReplay, RestartedWorkoutDoesNotRearmRunn) { replayHomeformStart(true, 2); }
TEST(FitShowProductionReplay, ManualSpeedDoesNotRearmOldWorkout) { replayHomeformStart(true, 3); }
TEST(FitShowProductionReplay, ReplacedWorkoutDoesNotRearmRunn) { replayHomeformStart(true, 4); }
TEST(FitShowProductionReplay, DisabledWorkoutDoesNotRearmRunn) { replayHomeformStart(true, 5); }
TEST(FitShowProductionReplay, DestroyDuringInclineWriteDoesNotRearmRunn) { replayHomeformStart(true, 6); }
TEST(FitShowProductionReplay, RestartDuringInclineWriteDoesNotRearmRunn) { replayHomeformStart(true, 7); }
TEST(FitShowProductionReplay, DisableDuringInclineWriteDoesNotRearmRunn) { replayHomeformStart(true, 8); }
TEST(FitShowProductionReplay, ValidOwnerDuringInclineWriteRearmsRunn) { replayHomeformStart(true, 9); }
TEST(FitShowProductionReplay, NewerPhysicalTelemetryDuringInclineWriteWins) { replayHomeformStart(true, 10); }
TEST(FitShowProductionReplay, DisconnectDuringInclineWriteDoesNotRearmRunn) { replayHomeformStart(true, 11); }

TEST(FitShowProductionReplay, SensorMovesAfterReleaseBeforeDispatchFailsClosed) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow release sensor race"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QStringList messages;
    QObject::connect(device, &fitshowtreadmill::debug, device, [&](const QString &s) { messages.append(s); });
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler();
    ASSERT_FALSE((device->*fitshowQueueSlot(FitshowQueueSlot{})).isEmpty());
    device->externalSpeed(1.0); device->tick();
    EXPECT_FALSE(device->writes.contains(QByteArray::fromHex("02530268003903")));
    EXPECT_TRUE(messages.join(' ').contains(QStringLiteral("sensor"), Qt::CaseInsensitive));
    device->changeSpeed(6.0);
    for (int i = 0; i < 5; ++i) device->tick();
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0253023c006d03")));
}

TEST(FitShowProductionReplay, BusyQueueEventuallyAppliesFirstTarget) { replayStartupOrdering(0); }
TEST(FitShowProductionReplay, ConsoleTargetTwoDuringAccelerationNeverReplaysOldTarget) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow console target during acceleration"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); device->tick();
    const QByteArray target = QByteArray::fromHex("02530268003903");
    ASSERT_EQ(1, device->writes.count(target));
    device->receive(target.toHex().constData());
    device->changeInclination(4, 4);
    for (int raw : {10, 15, 20, 20, 20}) {
        QByteArray frame = QByteArray::fromHex("025103080002000000000000003300006b03");
        frame[3] = char(raw);
        unsigned char sum = 0;
        for (int i = 1; i < frame.size() - 2; ++i) sum ^= static_cast<unsigned char>(frame[i]);
        frame[frame.size() - 2] = char(sum);
        QThread::msleep(110);
        device->receive(frame.toHex().constData());
        program.scheduler(); device->tick();
    }
    EXPECT_EQ(1, device->writes.count(target));
    for (const QByteArray &frame : device->writes)
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02)
            EXPECT_NE(4, uint8_t(frame[4]));
    EXPECT_FALSE(device->closedLoopActive());
}
TEST(FitShowProductionReplay, PendingInclineAtReleaseUsesObservedIncline) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow release incline gate"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow;
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart();
    for (int i = 0; i < 10 && !device->writes.contains(QByteArray::fromHex("02530100000000000000005203")); ++i) { program.scheduler(); device->tick(); }
    device->receive("025301035103"); device->tick();
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530205005403")));
    device->receive("02530205005403");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103050002000000000000003300006603");
    device->changeInclination(4, 4);
    program.scheduler(); device->tick();
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("02530268003903")));
    for (const QByteArray &frame : device->writes)
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02 && uint8_t(frame[3]) == 104)
            EXPECT_EQ(uint8_t(frame[4]), 0);
    device->receive("02530268003903");
    for (int i = 0; i < 3; ++i) {
        QThread::msleep(110);
        device->receive("025103680002000000000000003300000b03");
        device->tick();
    }
    EXPECT_EQ(1, device->writes.count(QByteArray::fromHex("02530268043d03")));
}
TEST(FitShowProductionReplay, ExpiredOwnedFirstRowFailsClosed) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow expired first row"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow;
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true; row.inclination = 4;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    QObject::connect(&program, &trainprogram::changeInclination, device, &treadmill::changeInclination);
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart();
    for (int i = 0; i < 10 && !device->writes.contains(QByteArray::fromHex("02530100000000000000005203")); ++i) { program.scheduler(); device->tick(); }
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530100000000000000005203")));
    device->*fitshowArmedTimeSlot(FitshowArmedTimeSlot{}) = -1;
    program.scheduler();
    device->receive("025301035103"); device->tick();
    device->receive("02530205005403"); device->receive("025102015203");
    device->receive("025103050002000000000000003300006603");
    device->externalSpeed(1);
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    for (const QByteArray &frame : device->writes)
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
            EXPECT_NE(uint8_t(frame[3]), 104);
            EXPECT_EQ(uint8_t(frame[4]), 0);
        }
    int laterSpeeds = 0, laterInclines = 0;
    QObject::connect(&program, &trainprogram::changeSpeed, &program, [&](double) { ++laterSpeeds; });
    QObject::connect(&program, &trainprogram::changeInclination, &program, [&](double, double) { ++laterInclines; });
    program.restart(); // a later ordinary workout must not inherit the failed owner
    program.scheduler();
    for (int i = 0; i < 10; ++i) device->tick();
    EXPECT_EQ(laterSpeeds, 1);
    EXPECT_EQ(laterInclines, 1);
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("02530268043d03")));
}
TEST(FitShowProductionReplay, NewStartCancelsPreviousReleasedWorkoutTarget) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow second start"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); // releases target into queue, but has not dispatched it
    const QByteArray target = QByteArray::fromHex("02530268003903");
    ASSERT_FALSE(device->writes.contains(target));
    auto &queue = device->*fitshowQueueSlot(FitshowQueueSlot{});
    ASSERT_FALSE(queue.isEmpty());
    ASSERT_EQ(queue.headPayload(), (std::vector<uint8_t>{0x53, 0x02, 0x68, 0x00}));
    device->start();
    for (int i = 0; i < 10; ++i) device->tick();
    EXPECT_FALSE(device->writes.contains(target));
}
TEST(FitShowProductionReplay, EarlyCountdownEventuallyAppliesFirstTarget) { replayStartupOrdering(1); }
TEST(FitShowProductionReplay, IntermediateAccelerationEventuallyAppliesFirstTarget) { replayStartupOrdering(2); }
TEST(FitShowProductionReplay, EarlyCountdownThenStopCannotReleaseTarget) { replayStartupOrdering(3); }
TEST(FitShowProductionReplay, EarlyCountdownThenManualSpeedCannotReleaseTarget) { replayStartupOrdering(4); }
TEST(FitShowProductionReplay, CountdownBeforeStartDispatchCannotReleaseTarget) { replayStartupOrdering(5); }

TEST(FitShowProductionReplay, ActualDispatchedBootstrapSpeedReleasesFirstTarget) {
    for (double prior : {0.0, 1.2}) for (bool dispatchedStop : {false, true}) {
        SCOPED_TRACE(prior);
        SCOPED_TRACE(dispatchedStop);
        TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow dynamic bootstrap"));
        settings.activate(); settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::continuous_moving, false);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
        settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
        settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
        discoveryoptions options; options.startDiscovery = false; options.logs = false;
        bluetooth manager(options);
        auto *device = new ReplayFitshow; // production constructor default: no forced speed
        device->priorSpeed(prior);
        device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
        manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
        trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
        trainprogram program({row}, &manager);
        QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
        QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
        const QByteArray target = QByteArray::fromHex("02530268003903");
        const QTime elapsed = program.totalElapsedTime();
        device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
        device->receive("025301035103"); device->tick();
        ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530100000000000000005203")));
        ASSERT_FALSE(device->writes.isEmpty());
        const QByteArray bootstrap = device->writes.last();
        ASSERT_EQ(7, bootstrap.size());
        EXPECT_EQ(2, static_cast<unsigned char>(bootstrap[0]));
        EXPECT_EQ(0x53, static_cast<unsigned char>(bootstrap[1]));
        EXPECT_EQ(2, static_cast<unsigned char>(bootstrap[2]));
        EXPECT_EQ(prior == 0 ? 5 : 12, static_cast<unsigned char>(bootstrap[3]));
        EXPECT_EQ(static_cast<unsigned char>(bootstrap[1] ^ bootstrap[2] ^ bootstrap[3] ^ bootstrap[4]),
                  static_cast<unsigned char>(bootstrap[5]));
        EXPECT_EQ(3, static_cast<unsigned char>(bootstrap[6]));
        device->receive(bootstrap.toHex().constData());
        if (dispatchedStop) {
            (device->*fitshowQueueSlot(FitshowQueueSlot{})).enqueueStop();
            device->tick();
            ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("0253035003")));
            device->receive("0253035003");
        }
        device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
        QByteArray running = QByteArray::fromHex("025103080002000000000000003300006b03");
        running[3] = bootstrap[3];
        unsigned char checksum = 0;
        for (int i = 1; i < running.size() - 2; ++i) checksum ^= static_cast<unsigned char>(running[i]);
        running[running.size() - 2] = static_cast<char>(checksum);
        device->receive(running.toHex().constData());
        program.scheduler(); device->tick();
        EXPECT_EQ(dispatchedStop ? 0 : 1, device->writes.count(target));
        EXPECT_EQ(elapsed, program.totalElapsedTime());
        if (!dispatchedStop) device->receive(target.toHex().constData());
        for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
        EXPECT_EQ(dispatchedStop ? 0 : 1, device->writes.count(target));
        EXPECT_EQ(elapsed, program.totalElapsedTime());
    }
}

TEST(FitShowProductionReplay, FirstWorkoutTargetReleasedAfterRunningWhileRunnIsZero) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow issue 4167 bootstrap"));
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    // The captured FS-... advertisement selects this profile in deviceDiscovered().
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    const QByteArray target = QByteArray::fromHex("02530268003903");
    const QTime elapsed = program.totalElapsedTime();
    QStringList debugLines;
    QObject::connect(device, &fitshowtreadmill::debug, &program, [&](const QString &line) { debugLines << line; });
    device->externalSpeed(0);
    device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick();
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("02530100000000000000005203"))) << "real Start command must reach BLE boundary";
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("02530208005903"))) << "captured 0.8 km/h bootstrap command must reach BLE boundary";
    device->receive("02530208005903");
    program.scheduler();
    device->receive("025102035003");
    device->receive("025102025103");
    device->receive("025102015203");
    EXPECT_FALSE(device->writes.contains(target)) << "target must wait for RUNNING";
    EXPECT_FALSE(device->closedLoopActive()) << "controller must wait for target release";
    EXPECT_EQ(program.totalElapsedTime(), elapsed);
    // The captured RUNNING status initially still reports zero machine speed.
    // Do not mistake that transitional frame for evidence of belt movement.
    device->receive("025103000000000000000000003600006403");
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    EXPECT_FALSE(device->writes.contains(target)) << "zero-speed RUNNING is not evidence of belt motion";
    EXPECT_FALSE(device->closedLoopActive());
    // The later captured status reports 0.8 km/h from the machine while Runn is zero.
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); device->tick();
    ASSERT_EQ(1, device->writes.count(target));
    // The console may now select 2.0 while the motor is still accelerating.
    // No target identifier is available, so neither the missing ACK nor the
    // rising telemetry authorizes retransmission or a stale combined incline.
    device->changeInclination(4, 4);
    for (int raw : {10, 11, 12, 13}) {
        QByteArray frame = QByteArray::fromHex("025103080002000000000000003300006b03");
        frame[3] = char(raw);
        unsigned char sum = 0;
        for (int i = 1; i < frame.size() - 2; ++i) sum ^= static_cast<unsigned char>(frame[i]);
        frame[frame.size() - 2] = char(sum);
        device->receive(frame.toHex().constData());
        program.scheduler(); device->tick();
    }
    for (int i = 0; i < 12; ++i) { program.scheduler(); device->tick(); }
    EXPECT_FALSE(device->closedLoopActive());
    EXPECT_EQ(device->writes.count(target), 1) << "unacknowledged target must never be retransmitted";
    EXPECT_TRUE(debugLines.join(QLatin1Char('\n')).contains(QStringLiteral("delivery is unknown")));
    EXPECT_FALSE((device->*fitshowQueueSlot(FitshowQueueSlot{})).hasPendingMotionControl());
    for (int i = 0; i < 3; ++i) {
        QThread::msleep(110);
        device->receive("025103680002000000000000003300000b03");
    }
    EXPECT_FALSE(device->closedLoopActive()) << "converged motor feedback is not a target ACK";
    for (const QByteArray &frame : device->writes)
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02 &&
            uint8_t(frame[4]) == 4)
            EXPECT_NE(uint8_t(frame[3]), 104) << "incline must not carry the old target";
    EXPECT_EQ(program.totalElapsedTime(), elapsed) << "zero Runn speed must not advance workout time";
    device->externalSpeed(1.0);
    program.scheduler();
    device->tick();
    EXPECT_EQ(program.totalElapsedTime(), elapsed.addSecs(1));
    EXPECT_EQ(device->writes.count(target), 1) << "the first row must not replay its target";
}

TEST(FitShowProductionReplay, LateBootstrapEchoCannotAcknowledgeDispatchedWorkoutTarget) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow late target echo"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    const QByteArray bootstrap = QByteArray::fromHex("02530208005903");
    const QByteArray target = QByteArray::fromHex("02530268003903");
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick();
    ASSERT_EQ(1, device->writes.count(bootstrap));
    device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); device->tick();
    ASSERT_EQ(1, device->writes.count(target));
    device->receive("02530208005903"); // late duplicate bootstrap echo
    device->tick(); device->tick();
    ASSERT_EQ(1, device->writes.count(target)) << "late bootstrap echo must not cause a retry";
    EXPECT_FALSE((device->*fitshowQueueSlot(FitshowQueueSlot{})).isEmpty());
    device->receive("02530268003903");
    EXPECT_TRUE((device->*fitshowQueueSlot(FitshowQueueSlot{})).isEmpty());
    for (int i = 0; i < 8; ++i) device->tick();
    EXPECT_EQ(1, device->writes.count(target)) << "matching target echo completes the one-shot target";
}

TEST(FitShowProductionReplay, ConvergedWorkoutTargetDoesNotRetryAfterLaterConsoleSpeed) {
    for (bool shortAck : {false, true}) for (bool gradual : {false, true}) {
        SCOPED_TRACE(::testing::Message() << "shortAck=" << shortAck << " gradual=" << gradual);
        TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow convergence retry"));
        settings.activate(); settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::continuous_moving, false);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
        settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
        settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
        discoveryoptions options; options.startDiscovery = false; options.logs = false;
        bluetooth manager(options);
        auto *device = new ReplayFitshow(0.8);
        device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
        manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
        trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
        trainprogram program({row}, &manager);
        QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
        QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
        device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
        device->receive("025301035103"); device->tick(); device->receive("02530208005903");
        device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
        device->receive("025103080002000000000000003300006b03");
        program.scheduler(); device->tick();
        const QByteArray target = QByteArray::fromHex("02530268003903");
        ASSERT_EQ(1, device->writes.count(target));
        if (shortAck) device->receive("0253025103");
        auto status = [device](int raw) {
            QByteArray frame = QByteArray::fromHex("025103080002000000000000003300006b03");
            frame[3] = char(raw);
            unsigned char sum = 0;
            for (int i = 1; i < frame.size() - 2; ++i) sum ^= static_cast<unsigned char>(frame[i]);
            frame[frame.size() - 2] = char(sum);
            device->receive(frame.toHex().constData());
        };
        status(103);
        device->tick(); device->tick();
        ASSERT_EQ(1, device->writes.count(target)) << "10.3 is below the 10.4 target";
        status(104); // a single target observation is not proof of sustained motion
        if (gradual) { status(103); status(102); status(90); }
        status(60);
        auto &queue = device->*fitshowQueueSlot(FitshowQueueSlot{});
        const uint8_t other[] = {0x52, 0x00};
        queue.enqueue(other, sizeof(other), "unrelated");
        device->changeInclination(4, 4);
        const int before = device->writes.size();
        device->tick();
        EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0252005203")));
        device->receive("0252005203");
        device->tick();
        EXPECT_EQ(1, device->writes.count(target));
        bool inclineSent = false;
        for (int i = before; i < device->writes.size(); ++i) {
            const QByteArray frame = device->writes.at(i);
            if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
                EXPECT_NE(uint8_t(frame[3]), 104) << frame.toHex().constData();
                inclineSent |= uint8_t(frame[3]) == 60 && uint8_t(frame[4]) == 4;
            }
        }
        EXPECT_TRUE(inclineSent);
        device->receive("0253023c046903"); // echo the actual 6.0 / incline 4 payload
        const int inclineCount = device->writes.count(QByteArray::fromHex("0253023c046903"));
        for (int i = 0; i < 8; ++i) device->tick();
        EXPECT_EQ(inclineCount, device->writes.count(QByteArray::fromHex("0253023c046903")));
    }
}

TEST(FitShowProductionReplay, ShortPhysicalPauseCancelsPendingAndUnacknowledgedWorkoutMotion) {
    for (bool dispatched : {false, true}) for (bool pause : {false, true}) {
        SCOPED_TRACE(::testing::Message() << "dispatched=" << dispatched << " pause=" << pause);
        TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow short physical pause"));
        settings.activate(); settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::continuous_moving, false);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
        settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
        settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
        discoveryoptions options; options.startDiscovery = false; options.logs = false;
        bluetooth manager(options);
        auto *device = new ReplayFitshow(0.8);
        device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
        manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
        trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
        trainprogram program({row}, &manager);
        QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
        QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
        device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
        device->receive("025301035103"); device->tick(); device->receive("02530208005903");
        device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
        device->receive("025103080002000000000000003300006b03");
        auto &queue = device->*fitshowQueueSlot(FitshowQueueSlot{});
        const uint8_t other[] = {0x52, 0x00};
        program.scheduler();
        const QByteArray target = QByteArray::fromHex("02530268003903");
        ASSERT_FALSE(queue.isEmpty());
        const auto queuedTarget = queue.headPayload();
        ASSERT_EQ(QByteArray::fromHex("53026800"),
                  QByteArray(reinterpret_cast<const char *>(queuedTarget.data()), int(queuedTarget.size())));
        if (dispatched) device->tick();
        ASSERT_EQ(dispatched ? 1 : 0, device->writes.count(target));
        queue.enqueue(other, sizeof(other), "unrelated");
        device->changeInclination(4, 4);
        const int before = device->writes.size();
        device->receive(pause ? "0251085903" : "0251005103");
        for (int i = 0; i < 12; ++i) device->tick();
        if (pause) {
            for (int i = before; i < device->writes.size(); ++i)
                EXPECT_NE(QByteArray::fromHex("5302"), device->writes[i].mid(1, 2)) << device->writes[i].toHex().constData();
            EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0252005203")));
        } else {
            EXPECT_EQ(device->writes.count(target), 1);
        }
    }
}

TEST(FitShowProductionReplay, PendingInclineDoesNotReplayBootstrapSpeedAfterRelease) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow incline after release"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    device->changeInclination(4, 4);
    program.scheduler();
    device->tick();
    const QByteArray target = QByteArray::fromHex("02530268003903");
    ASSERT_TRUE(device->writes.contains(target));
    device->receive("02530268003903");
    for (int i = 0; i < 8; ++i) device->tick();
    const int targetIndex = device->writes.indexOf(target);
    EXPECT_EQ(device->writes.count(target), 1);
    for (int i = targetIndex + 1; i < device->writes.size(); ++i) {
        const QByteArray frame = device->writes.at(i);
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
            EXPECT_EQ(uint8_t(frame[3]), 104) << frame.toHex().constData();
        }
    }
}

TEST(FitShowProductionReplay, InclineWaitsForPhysicalConvergence) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow incline following target"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    QObject::connect(&program, &trainprogram::changeInclination, device, &treadmill::changeInclination);
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); device->tick();
    const QByteArray target = QByteArray::fromHex("02530268003903");
    ASSERT_TRUE(device->writes.contains(target));
    device->receive("02530268003903");
    const int first = device->writes.size();
    emit program.changeInclination(4, 4);
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    device->receive("0251030a0002000000000000003300006903"); // RUNNING 1.0; a lower console target is indistinguishable
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    bool inclineSent = false;
    for (int i = first; i < device->writes.size(); ++i) {
        const QByteArray frame = device->writes.at(i);
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
            EXPECT_EQ(uint8_t(frame[3]), 104) << frame.toHex().constData();
            inclineSent |= uint8_t(frame[4]) == 4;
        }
    }
    EXPECT_FALSE(inclineSent) << "incline must wait for physical convergence, not reuse cached 10.4";
    device->receive("025103690002000000000000003300000a03");
    QThread::msleep(1600); // A lone old status must not count toward three fresh samples.
    for (int i = 0; i < 2; ++i) {
        device->receive("025103690002000000000000003300000a03");
        QThread::msleep(110);
    }
    EXPECT_FALSE(device->closedLoopActive());
    // The full echo and three spaced samples permit one physical-speed incline.
    device->receive("025103690002000000000000003300000a03");
    device->tick();
    EXPECT_EQ(1, device->writes.count(QByteArray::fromHex("02530269043c03")));
    device->receive("0251033c0002000000000000003300005f03"); // console 6.0
    device->changeSpeed(6.0);
    device->changeInclination(5, 5);
    const int manualIndex = device->writes.size();
    for (int i = 0; i < 8; ++i) device->tick();
    for (int i = manualIndex; i < device->writes.size(); ++i) {
        if (device->writes[i].size() == 7 && uint8_t(device->writes[i][1]) == 0x53 && uint8_t(device->writes[i][2]) == 0x02) {
            EXPECT_NE(uint8_t(device->writes[i][3]), 104);
        }
    }
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0253023c056803")));
}

TEST(FitShowProductionReplay, RunnRowInclineWaitsForPhysicalConvergence) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow Runn row incline"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4;
    row.forcespeed = true; row.inclination = 4;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    QObject::connect(&program, &trainprogram::changeInclination, device, &treadmill::changeInclination);
    int inclineSignals = 0;
    QObject::connect(&program, &trainprogram::changeInclination, &program,
                     [&](double, double) { ++inclineSignals; });
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); device->tick();
    const QByteArray target = QByteArray::fromHex("02530268003903");
    ASSERT_TRUE(device->writes.contains(target));
    device->receive("02530268003903");
    const int first = device->writes.size();
    device->externalSpeed(1.0);
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    EXPECT_GE(inclineSignals, 1);
    for (int i = first; i < device->writes.size(); ++i) {
        const QByteArray frame = device->writes.at(i);
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
            EXPECT_EQ(uint8_t(frame[3]), 104) << frame.toHex().constData();
        }
    }
    bool inclineSent = false;
    for (int i = first; i < device->writes.size(); ++i) {
        const QByteArray frame = device->writes.at(i);
        if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02) {
            EXPECT_EQ(uint8_t(frame[3]), 104) << frame.toHex().constData();
            inclineSent |= uint8_t(frame[4]) == 4;
        }
    }
    EXPECT_FALSE(inclineSent); // preserve the intent until physical speed converges
    for (int i = 0; i < 3; ++i) {
        QThread::msleep(110);
        device->receive("025103680002000000000000003300000b03");
    }
    device->tick();
    EXPECT_EQ(1, device->writes.count(QByteArray::fromHex("02530268043d03")));
}

TEST(FitShowProductionReplay, StartupInclineTimeoutDropsIntentWithoutBootstrapFallback) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow incline timeout"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    QStringList debugMessages;
    QObject::connect(device, &fitshowtreadmill::debug, &program, [&](const QString &s) { debugMessages << s; });
    device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick(); device->receive("02530208005903");
    device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
    device->receive("025103080002000000000000003300006b03");
    program.scheduler(); device->tick();
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530268003903")));
    device->receive("02530268003903");
    device->changeInclination(4, 4);
    device->receive("0251030a0002000000000000003300006903");
    const int first = device->writes.size();
    device->tick();
    QThread::msleep(15100);
    device->tick();
    for (int i = first; i < device->writes.size(); ++i)
        EXPECT_FALSE(device->writes[i].size() == 7 && uint8_t(device->writes[i][1]) == 0x53 &&
                     uint8_t(device->writes[i][2]) == 0x02) << device->writes[i].toHex().constData();
    EXPECT_TRUE(debugMessages.join('\n').contains(QStringLiteral("dropping deferred incline")));
}

TEST(FitShowProductionReplay, PhysicalStatusCancelsQueuedOrDispatchedWorkoutTarget) {
    for (int status : {4, 10, 1, 5, 6}) {
        for (int dispatched : {0, 1, 2}) {
            SCOPED_TRACE(status);
            SCOPED_TRACE(dispatched);
            TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow physical status cancellation"));
            settings.activate(); settings.qsettings.clear();
            settings.qsettings.setValue(QZSettings::continuous_moving, false);
            settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
            settings.qsettings.setValue(QZSettings::dircon_yes, false);
            settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
            settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
            settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
            settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
            discoveryoptions options; options.startDiscovery = false; options.logs = false;
            bluetooth manager(options);
            auto *device = new ReplayFitshow(0.8);
            device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
            manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
            trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
            trainprogram program({row}, &manager);
            QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
            QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
            device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
            device->receive("025301035103"); device->tick(); device->receive("02530208005903");
            device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
            device->receive("025103080002000000000000003300006b03");
            program.scheduler();
            const QByteArray target = QByteArray::fromHex("02530268003903");
            if (dispatched) device->tick();
            ASSERT_EQ(device->writes.count(target), dispatched ? 1 : 0);
            if (dispatched == 2) {
                device->changeInclination(4, 4);
                device->tick(); // queue the retained-speed incline behind the unacknowledged target
            }
            const uint8_t unrelated[] = {0x50, 0x77};
            (device->*fitshowQueueSlot(FitshowQueueSlot{})).enqueue(unrelated, sizeof(unrelated), "non-motion test");
            const int beforeStatus = device->writes.size();
            QByteArray packet = QByteArray::fromHex("025103080002000000000000003300006b03");
            packet[2] = char(status); packet[packet.size() - 2] = char(0x6b ^ 3 ^ status);
            const QByteArray hex = packet.toHex();
            device->receive(hex.constData());
            for (int i = 0; i < 12; ++i) device->tick();
            EXPECT_EQ(device->writes.count(target), dispatched ? 1 : 0);
            bool sportDataSent = false;
            for (int i = beforeStatus; i < device->writes.size(); ++i) {
                const QByteArray frame = device->writes.at(i);
                ASSERT_FALSE(frame.size() >= 3 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02)
                    << frame.toHex().constData();
                sportDataSent |= frame.size() >= 3 && uint8_t(frame[1]) == 0x52;
            }
            EXPECT_TRUE(sportDataSent) << "status-generated non-motion command must survive";
            EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0250772703")))
                << "previously queued non-motion command must survive";
        }
    }
}

TEST(FitShowProductionReplay, WorkoutTargetAckStopAndManualOverrideCancelRetries) {
    for (int action = 0; action < 10; ++action) {
        SCOPED_TRACE(action);
        TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow queued target cancellation"));
        settings.activate(); settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::continuous_moving, false);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
        settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
        settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
        discoveryoptions options; options.startDiscovery = false; options.logs = false;
        bluetooth manager(options);
        auto *device = new ReplayFitshow(0.8);
        device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
        manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
        trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
        trainprogram program({row}, &manager);
        QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
        QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
        device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
        device->receive("025301035103"); device->tick(); device->receive("02530208005903");
        device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
        device->receive("025103080002000000000000003300006b03");
        if (action == 6) device->changeInclination(4, 4);
        program.scheduler();
        if (action == 7) device->receive("02530208005903"); // late ACK to the bootstrap, before target dispatch
        if (action == 8) device->stop(false);
        if (action == 9) device->changeSpeed(5.0);
        device->tick();
        const QByteArray target = QByteArray::fromHex("02530268003903");
        ASSERT_EQ(device->writes.count(target), action >= 8 ? 0 : 1);
        if (action == 0) device->receive("02530268003903");
        if (action == 1) device->stop(false);
        if (action == 2) device->stop(true);
        if (action == 3) device->changeSpeed(5.0);
        if (action == 4) device->receive("025105015503");
        if (action == 5) { device->linkUp = false; device->tick(); device->linkUp = true; }
        if (action == 6) device->changeSpeed(5.0);
        if (action == 1 || action == 2 || action == 4 || action == 5)
            EXPECT_FALSE(device->closedLoopActive());
        for (int i = 0; i < 12; ++i) device->tick();
        EXPECT_EQ(device->writes.count(target), action >= 8 ? 0 : 1);
        if (action == 6) {
            bool preservedIncline = false;
            for (const QByteArray &frame : device->writes)
                if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02 &&
                    uint8_t(frame[3]) != 104 && uint8_t(frame[4]) == 4)
                    preservedIncline = true;
            EXPECT_FALSE(preservedIncline) << "manual speed override must discard the pending incline";
        }
    }
}

TEST(FitShowProductionReplay, DisableAutoControlCancelsReleasedTargetAndDeferredIncline) {
    for (int scenario = 0; scenario < 4; ++scenario) {
        const bool afterDispatch = scenario & 1;
        const bool tickWhileDisabled = scenario & 2;
        SCOPED_TRACE(scenario);
        SCOPED_TRACE(afterDispatch);
        TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow disable queued target"));
        settings.activate(); settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::continuous_moving, false);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::dircon_yes, false);
        settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
        settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
        settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
        settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
        discoveryoptions options; options.startDiscovery = false; options.logs = false;
        bluetooth manager(options);
        auto *device = new ReplayFitshow(0.8);
        device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
        manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
        trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
        trainprogram program({row}, &manager);
        QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
        QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
        device->externalSpeed(0); device->start(); program.armFitShowWorkoutStart(); device->tick();
        device->receive("025301035103"); device->tick(); device->receive("02530208005903");
        device->receive("025102035003"); device->receive("025102025103"); device->receive("025102015203");
        device->receive("025103080002000000000000003300006b03");
        device->changeInclination(4, 4);
        program.scheduler();
        const QByteArray target = QByteArray::fromHex("02530268003903");
        if (afterDispatch) device->tick();
        ASSERT_EQ(device->writes.count(target), afterDispatch ? 1 : 0);
        bluetoothdevice *base = device;
        base->setAutoResistance(false);
        if (tickWhileDisabled) {
            for (int i = 0; i < 12; ++i) device->tick();
            EXPECT_EQ(device->writes.count(target), afterDispatch ? 1 : 0);
        }
        base->setAutoResistance(true); // no poll between toggles: cancellation must be synchronous
        for (int i = 0; i < 12; ++i) device->tick();
        EXPECT_EQ(device->writes.count(target), afterDispatch ? 1 : 0);
        device->changeSpeed(5.0);
        device->tick();
        QByteArray manualFrame;
        for (const QByteArray &frame : device->writes)
            if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02 &&
                uint8_t(frame[3]) == 50)
                manualFrame = frame;
        ASSERT_FALSE(manualFrame.isEmpty());
        base->setAutoResistance(false);
        base->setAutoResistance(true);
        for (int i = 0; i < 12; ++i) device->tick();
        EXPECT_EQ(device->writes.count(manualFrame), 3) << "manual command retries must remain queued";
        bool manualSpeed = false, preservedIncline = false;
        for (const QByteArray &frame : device->writes)
            if (frame.size() == 7 && uint8_t(frame[1]) == 0x53 && uint8_t(frame[2]) == 0x02 &&
                uint8_t(frame[3]) != 104) {
                manualSpeed |= uint8_t(frame[3]) == 50;
                preservedIncline |= uint8_t(frame[4]) == 4;
            }
        EXPECT_TRUE(manualSpeed);
        EXPECT_FALSE(preservedIncline); // disabling auto cancels startup incline intent
        EXPECT_EQ(device->writes.count(target), afterDispatch ? 1 : 0);
    }
}

TEST(FitShowProductionReplay, SensorMovesBeforeStartDispatchFailsClosed) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow early sensor"));
    settings.activate(); settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    int requests = 0;
    QObject::connect(&program, &trainprogram::changeSpeed, &program, [&](double) { ++requests; });
    device->externalSpeed(0);
    device->start(); program.armFitShowWorkoutStart();
    device->externalSpeed(1.0); program.scheduler();
    device->tick(); device->receive("025301035103"); device->tick();
    device->receive("02530208005903");
    device->receive("025103080002000000000000003300006b03");
    const QByteArray target = QByteArray::fromHex("02530268003903");
    for (int i = 0; i < 8 && !device->writes.contains(target); ++i) { program.scheduler(); device->tick(); }
    ASSERT_EQ(device->writes.count(target), 0);
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    EXPECT_EQ(requests, 0);
    EXPECT_EQ(device->writes.count(target), 0);
}

namespace {
// No scheduler call occurs until after the user action. Keep the external
// sensor at zero, but replay the later machine RUNNING packet as in the log.
void replayUserActionBeforeFirstSchedulerTick(int action) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow issue 4167 ownership"));
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    int workoutSpeedRequests = 0;
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    QObject::connect(&program, &trainprogram::changeSpeed, &program, [&](double) { ++workoutSpeedRequests; });
    device->externalSpeed(0);
    device->start(); program.armFitShowWorkoutStart(); device->tick();
    device->receive("025301035103"); device->tick();
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530100000000000000005203")));
    ASSERT_TRUE(device->writes.contains(QByteArray::fromHex("02530208005903")));
    device->receive("02530208005903");
    if (action == 1)
        device->stop(false);
    else if (action == 2)
        device->stop(true);
    else if (action == 0)
        device->changeSpeed(6.0);
    else if (action == 4) {
        device->linkUp = false;
        device->tick();
        device->linkUp = true;
    } else if (action == 6) {
        device->setPaused(true);
        device->setPaused(false);
    } else if (action == 7) {
        device->start();
    }
    device->tick();
    if (action != 3) {
        device->receive("025102035003");
        if (action != 8)
            device->receive("025102025103");
        device->receive("025102015203");
    }
    if (action == 5)
        device->externalSpeed(1.0);
    device->receive("025103000000000000000000003600006403");
    device->receive(action == 9 ? "025103090002000000000000003300006a03"
                                : "025103080002000000000000003300006b03");
    const QByteArray target = QByteArray::fromHex("02530268003903");
    if (action == 10) {
        for (int i = 0; i < 8 && !device->writes.contains(target); ++i) { program.scheduler(); device->tick(); }
        ASSERT_EQ(device->writes.count(target), 1);
    }
    for (int i = 0; i < 12; ++i) { program.scheduler(); device->tick(); }
    if (action == 2) {
        device->start();
        device->tick();
        device->receive("025102035003");
        device->receive("025103080002000000000000003300006b03");
    }
    if (action == 2 || action == 3 || action == 4) {
        device->externalSpeed(1.0);
        for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    }
    if (action == 10) {
        EXPECT_EQ(workoutSpeedRequests, 0);
        EXPECT_EQ(device->writes.count(target), 1);
        if (action == 10) {
            for (int i = 0; i < 12; ++i) { program.scheduler(); device->tick(); }
            EXPECT_EQ(device->writes.count(target), 1) << "a dropped target must not be replayed";
        }
    } else if (action == 5) {
        EXPECT_EQ(workoutSpeedRequests, 1);
        EXPECT_GE(device->writes.count(target), 1); // ordinary queue may retry an unacknowledged write
    } else {
        EXPECT_EQ(workoutSpeedRequests, 0) << "the superseded first row must not request speed";
        EXPECT_FALSE(device->writes.contains(QByteArray::fromHex("02530268003903")))
            << "the superseded 10.4 target must not reach the BLE boundary";
    }
    if (action == 1)
        EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0253035003")))
            << "the Stop command must reach the BLE boundary";
    else if (action == 0)
        EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("0253023c006d03")))
            << "the manual 6.0 target must still reach the BLE boundary";
}
}

TEST(FitShowProductionReplay, ManualSpeedBeforeFirstSchedulerTickSupersedesFirstTarget) {
    replayUserActionBeforeFirstSchedulerTick(0);
}

TEST(FitShowProductionReplay, StopBeforeFirstSchedulerTickCancelsFirstTarget) {
    replayUserActionBeforeFirstSchedulerTick(1);
}

TEST(FitShowProductionReplay, PauseBeforeFirstSchedulerTickCancelsFirstTarget) {
    replayUserActionBeforeFirstSchedulerTick(2);
}

TEST(FitShowProductionReplay, RunningWithoutCountdownDoesNotReleaseOwnedTarget) {
    replayUserActionBeforeFirstSchedulerTick(3);
}

TEST(FitShowProductionReplay, DisconnectCancelsOwnedTarget) {
    replayUserActionBeforeFirstSchedulerTick(4);
}

TEST(FitShowProductionReplay, SensorMotionBeforeReleaseUsesNormalFirstRow) {
    replayUserActionBeforeFirstSchedulerTick(5);
}

TEST(FitShowProductionReplay, DroppedTargetIsNotAutomaticallyReplayed) {
    replayUserActionBeforeFirstSchedulerTick(10);
}

TEST(FitShowProductionReplay, PauseStateToggleCancelsOwnedTarget) {
    replayUserActionBeforeFirstSchedulerTick(6);
}

TEST(FitShowProductionReplay, AnotherStartCancelsPreviousOwnership) {
    replayUserActionBeforeFirstSchedulerTick(7);
}

TEST(FitShowProductionReplay, IncompleteCountdownFailsClosed) {
    replayUserActionBeforeFirstSchedulerTick(8);
}

TEST(FitShowProductionReplay, DifferentPhysicalSpeedCancelsOwnedTarget) {
    replayUserActionBeforeFirstSchedulerTick(9);
}

TEST(FitShowProductionReplay, UnownedLegacyStartStillSendsFirstRowOnceMoving) {
    TestSettings settings(QStringLiteral("QZ tests"), QStringLiteral("Fitshow issue 4167 legacy"));
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::continuous_moving, false);
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.setValue(QZSettings::fitshow_treadmill_miles, false);
    settings.qsettings.setValue(QZSettings::stryd_speed_instead_treadmill, true);
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Runn"));
    settings.qsettings.setValue(QZSettings::treadmill_runn_closed_loop, true);
    discoveryoptions options; options.startDiscovery = false; options.logs = false;
    bluetooth manager(options);
    auto *device = new ReplayFitshow(0.8);
    device->*fitshowFsProfileSlot(FitshowFsProfileSlot{}) = true;
    manager.*fitshowDeviceSlot(FitshowDeviceSlot{}) = device;
    trainrow row; row.duration = QTime(0, 0).addSecs(600); row.speed = 10.4; row.forcespeed = true;
    trainprogram program({row}, &manager);
    QObject::connect(device, &treadmill::tapeStarted, &program, &trainprogram::onTapeStarted);
    QObject::connect(&program, &trainprogram::changeSpeed, device, &treadmill::changeSpeed);
    device->start(); device->tick();
    device->receive("025301035103"); device->tick();
    device->receive("02530208005903");
    device->receive("025103080002000000000000003300006b03");
    device->externalSpeed(1.0);
    for (int i = 0; i < 8; ++i) { program.scheduler(); device->tick(); }
    EXPECT_TRUE(device->writes.contains(QByteArray::fromHex("02530268003903")));
}

namespace {
trainrow timedRow(int seconds) {
    trainrow row;
    row.duration = QTime(0, 0, 0, 0).addSecs(seconds);
    return row;
}

trainrow lapButtonRow() {
    trainrow row;
    row.waitForLap = true;
    return row;
}

trainrow heartRateAboveRow(int bpm) {
    trainrow row;
    row.HRabove = bpm;
    return row;
}
} // namespace

void TrainProgramTestSuite::test_lapButtonBarrierBlocksSkippedZeroDurationRow() {
    const QList<trainrow> rows = {timedRow(120), lapButtonRow(), timedRow(30)};

    EXPECT_EQ(trainprogram::firstBlockingLapButtonRow(rows, 0, 2), 1)
        << "A zero-duration lap-button row must block the transition to the later timed row.";
}

void TrainProgramTestSuite::test_lapButtonBarrierFindsRowBeforeWorkoutEnd() {
    const QList<trainrow> rows = {timedRow(120), lapButtonRow()};

    EXPECT_EQ(trainprogram::firstBlockingLapButtonRow(rows, 0, rows.length()), 1)
        << "A lap-button row must block the workout from ending just because its duration is zero.";
}

void TrainProgramTestSuite::test_lapButtonBarrierIgnoresRowsOutsideCandidateRange() {
    const QList<trainrow> rows = {timedRow(120), timedRow(30), lapButtonRow()};

    EXPECT_EQ(trainprogram::firstBlockingLapButtonRow(rows, 0, 1), -1)
        << "Only lap-button rows crossed by the candidate transition should block it.";
}

void TrainProgramTestSuite::test_heartRateThresholdBarrierBlocksSkippedZeroDurationRow() {
    const QList<trainrow> rows = {timedRow(120), heartRateAboveRow(155), timedRow(30)};

    EXPECT_EQ(trainprogram::firstBlockingTransitionRow(rows, 0, 2), 1)
        << "A zero-duration heart-rate threshold row must block the transition to the later timed row.";
}

void TrainProgramTestSuite::test_gpxInclinationFilterIsDisabledAtZero() {
    EXPECT_TRUE(trainprogram::shouldSendGpxInclination(1.0, 1.0, 0.0));
}

void TrainProgramTestSuite::test_gpxInclinationFilterSuppressesSmallChanges() {
    EXPECT_FALSE(trainprogram::shouldSendGpxInclination(1.0, 1.49, 0.5));
}

void TrainProgramTestSuite::test_gpxInclinationFilterAllowsThresholdChanges() {
    EXPECT_TRUE(trainprogram::shouldSendGpxInclination(1.0, 1.5, 0.5));
}

void TrainProgramTestSuite::test_pidHrModeRoundTripsKnownValues() {
    EXPECT_EQ(trainprogram::pidHrModeFromString(QStringLiteral("default")), treadmill_pid_hr_mode::Default);
    EXPECT_EQ(trainprogram::pidHrModeFromString(QStringLiteral("speed")), treadmill_pid_hr_mode::Speed);
    EXPECT_EQ(trainprogram::pidHrModeFromString(QStringLiteral("inclination")), treadmill_pid_hr_mode::Inclination);
    EXPECT_EQ(trainprogram::pidHrModeToString(treadmill_pid_hr_mode::Inclination), QStringLiteral("inclination"));
}

void TrainProgramTestSuite::test_pidHrModeWorkoutOverrideTakesPrecedence() {
    trainrow row;
    row.pidHrMode = treadmill_pid_hr_mode::Inclination;

    EXPECT_EQ(trainprogram::effectivePidHrMode(row, treadmill_pid_hr_mode::Speed),
              treadmill_pid_hr_mode::Inclination);

    row.pidHrMode = treadmill_pid_hr_mode::Default;
    EXPECT_EQ(trainprogram::effectivePidHrMode(row, treadmill_pid_hr_mode::Inclination),
              treadmill_pid_hr_mode::Inclination);
}

void TrainProgramTestSuite::test_pidHrModeAndMaxInclinationRoundTripThroughXml() {
    QTemporaryDir temporaryDir;
    ASSERT_TRUE(temporaryDir.isValid());

    trainrow row;
    row.duration = QTime(0, 0, 10);
    row.pidHrMode = treadmill_pid_hr_mode::Inclination;
    row.maxInclination = 12.5;

    const QString filename = temporaryDir.filePath(QStringLiteral("pid-incline.xml"));
    ASSERT_TRUE(trainprogram::saveXML(filename, {row}, TREADMILL));

    const QList<trainrow> loaded = trainprogram::loadXML(filename, TREADMILL);
    ASSERT_EQ(loaded.size(), 1);
    EXPECT_EQ(loaded.first().pidHrMode, treadmill_pid_hr_mode::Inclination);
    EXPECT_DOUBLE_EQ(loaded.first().maxInclination, 12.5);
}

void TrainProgramTestSuite::test_ziproShredHighInclineXmlValuesArePreserved() {
    QTemporaryDir temporaryDir;
    ASSERT_TRUE(temporaryDir.isValid());
    QList<trainrow> rows;
    for (double incline : {5.0, 15.0, 22.0, 25.0, 40.0}) {
        trainrow row;
        row.duration = QTime(0, 0, 30);
        row.speed = 3.0;
        row.inclination = incline;
        row.zoneHR = 0;
        row.forcespeed = true;
        rows.append(row);
    }
    const QString filename = temporaryDir.filePath(QStringLiteral("zipro-shred-high-incline.xml"));
    ASSERT_TRUE(trainprogram::saveXML(filename, rows, TREADMILL));
    const QList<trainrow> loaded = trainprogram::loadXML(filename, TREADMILL);
    ASSERT_EQ(loaded.size(), rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        EXPECT_DOUBLE_EQ(loaded.at(i).inclination, rows.at(i).inclination);
        EXPECT_DOUBLE_EQ(loaded.at(i).speed, 3.0);
        EXPECT_TRUE(loaded.at(i).forcespeed);
        EXPECT_EQ(loaded.at(i).zoneHR, 0);
    }
}

namespace {
class MapTestBike : public bike {};

trainrow routeRow(double latitude, double longitude) {
    trainrow row = timedRow(60);
    row.latitude = latitude;
    row.longitude = longitude;
    row.altitude = 45;
    row.azimuth = 90;
    row.distance = 0.5;
    return row;
}
} // namespace

void TrainProgramTestSuite::test_MapStartIsKnownBeforeTheEquipmentMoves() {
    MapTestBike device;
    trainprogram program({routeRow(51.25, -0.5), routeRow(51.26, -0.51)}, nullptr);
    EXPECT_FALSE(device.mapCoordinate().isValid());

    program.sendMapStart(&device);

    EXPECT_DOUBLE_EQ(device.mapCoordinate().latitude(), 51.25);
    EXPECT_DOUBLE_EQ(device.mapCoordinate().longitude(), -0.5);
    EXPECT_DOUBLE_EQ(device.mapCoordinate().altitude(), 45);
    EXPECT_DOUBLE_EQ(device.mapAzimuth(), 90);
    EXPECT_NEAR(device.mapAverageAzimuthNext300m(), 90, 1e-6);
    EXPECT_FALSE(device.currentCordinate().isValid())
        << "The video, the FIT file, MQTT and OSC must not see a position before the equipment moves.";
}

void TrainProgramTestSuite::test_MapStartGivesWayToTheTrainingProgram() {
    MapTestBike device;
    trainprogram program({routeRow(51.25, -0.5)}, nullptr);
    program.sendMapStart(&device);

    device.changeGeoPosition(QGeoCoordinate(51.3, -0.6, 50), 180, 170);

    EXPECT_NEAR(device.mapCoordinate().latitude(), 51.3, 1e-6);
    EXPECT_NEAR(device.mapCoordinate().longitude(), -0.6, 1e-6);
    EXPECT_DOUBLE_EQ(device.mapAzimuth(), 180);
    EXPECT_DOUBLE_EQ(device.mapAverageAzimuthNext300m(), 170);
}

void TrainProgramTestSuite::test_MapStartOfTheNextRouteReplacesTheOldPosition() {
    MapTestBike device;
    device.changeGeoPosition(QGeoCoordinate(51.3, -0.6, 50), 180, 170);
    trainprogram program({routeRow(46.5, 10.4)}, nullptr);

    program.sendMapStart(&device);

    EXPECT_DOUBLE_EQ(device.mapCoordinate().latitude(), 46.5);
    EXPECT_NEAR(device.currentCordinate().latitude(), 51.3, 1e-6);
}

void TrainProgramTestSuite::test_WorkoutWithoutCoordinatesHasNoMapStart() {
    MapTestBike device;
    trainprogram route({routeRow(51.25, -0.5)}, nullptr);
    route.sendMapStart(&device);

    trainprogram workout({timedRow(60)}, nullptr);
    workout.sendMapStart(&device);
    EXPECT_FALSE(device.mapCoordinate().isValid());

    route.sendMapStart(&device);
    trainprogram empty(QList<trainrow>(), nullptr);
    empty.sendMapStart(&device);
    EXPECT_FALSE(device.mapCoordinate().isValid());

    empty.sendMapStart(nullptr); // no equipment: nothing to do, no crash
}
