#include <gtest/gtest.h>
#include "devices/androidbluetoothrecovery.h"
#include "devices/bike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "Tools/testsettings.h"
#include "templateinfosenderbuilder.h"
#include <QDir>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTemporaryDir>

TEST(AndroidBluetoothRecovery, RecoversOnceAfterAdapterIsOn) {
    AndroidBluetoothRecovery recovery;
    EXPECT_FALSE(recovery.observe(12, 0)); // normal startup
    EXPECT_FALSE(recovery.observe(13, 1)); // turning off
    EXPECT_FALSE(recovery.observe(10, 1)); // off
    EXPECT_FALSE(recovery.observe(11, 1)); // turning on
    EXPECT_TRUE(recovery.observe(12, 1));
    EXPECT_FALSE(recovery.observe(12, 1));
    EXPECT_TRUE(recovery.observe(12, 2)); // broadcast caught an entire outage between polls
    EXPECT_FALSE(recovery.observe(12, 2));
}

TEST(AndroidBluetoothRecovery, DoesNotRecoverWhenInitiallyOff) {
    AndroidBluetoothRecovery recovery;
    EXPECT_FALSE(recovery.observe(10, 0));
    EXPECT_FALSE(recovery.observe(11, 0));
    EXPECT_FALSE(recovery.observe(12, 0));
}

namespace {
class RecoveryTestBike : public bike {
  public:
    void seedWorkout() {
        elapsed.setValue(100, false);
        moving.setValue(95, false);
        Distance.setValue(2.5, false);
        KCal.setValue(40, false);
        m_watt.setValue(180, false);
        m_watt.setValue(200, false);
        m_rawWatt.setValue(190, false);
        requestPower = 250;
        setAutoResistance(false);
        setPaused(true);
    }
    int pendingPower() const { return requestPower; }
    double recentPower() { return m_watt.average5s(); }
};
}

TEST(AndroidBluetoothRecovery, PreservesWorkoutButNotStaleReadingsOrCommands) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("AndroidBluetoothRecovery")};
    settings.activate();
    settings.qsettings.clear();
    RecoveryTestBike original;
    original.seedWorkout();
    auto restore = original.captureBluetoothWorkoutState();
    RecoveryTestBike replacement;
    restore(replacement);
    EXPECT_EQ(replacement.elapsedTime(), original.elapsedTime());
    EXPECT_EQ(replacement.movingTime(), original.movingTime());
    EXPECT_DOUBLE_EQ(replacement.currentDistance().value(), original.currentDistance().value());
    EXPECT_DOUBLE_EQ(replacement.calories().value(), original.calories().value());
    EXPECT_DOUBLE_EQ(replacement.wattsMetric().average(), original.wattsMetric().average());
    EXPECT_DOUBLE_EQ(replacement.wattsMetric().value(), 0);
    EXPECT_DOUBLE_EQ(replacement.recentPower(), 0);
    EXPECT_EQ(replacement.pendingPower(), -1);
    EXPECT_TRUE(replacement.isPaused());
    EXPECT_FALSE(replacement.autoResistance());
}

TEST(AndroidBluetoothRecovery, RestartsTemplateWebserverOnSamePort) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("RecoveryTemplateWebserver")};
    settings.activate();
    settings.qsettings.clear();

    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(QDir(directory.path()).mkdir(QStringLiteral("chartjs")));
    const QString id = QStringLiteral("recovery_test");
    const QString key = QStringLiteral("template_") + id + QStringLiteral("_" TEMPLATE_PRIVATE_WEBSERVER_ID "_");
    settings.qsettings.setValue(key + QStringLiteral("type"), TEMPLATE_TYPE_WEBSERVER);
    settings.qsettings.setValue(key + QStringLiteral("enabled"), true);
    settings.qsettings.setValue(key + QStringLiteral("port"), 0);
    settings.qsettings.sync();

    QObject owner;
    auto *builder = TemplateInfoSenderBuilder::getInstance(id, {directory.path()}, &owner);
    auto *sender = builder->findChild<TemplateInfoSender *>();
    if (!sender)
        GTEST_SKIP() << "Qt HTTP server module is unavailable in this build";

    ASSERT_TRUE(sender->isRunning());
    const quint16 port = QSettings().value(key + QStringLiteral("port")).toUInt();
    ASSERT_NE(port, 0);
    auto reachable = [port]() {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, port);
        return socket.waitForConnected(1000);
    };
    ASSERT_TRUE(reachable());

    builder->start(nullptr);
    EXPECT_TRUE(sender->isRunning());
    EXPECT_EQ(QSettings().value(key + QStringLiteral("port")).toUInt(), port);

    // Mirror homeform's disconnect/connect callbacks, twice, without BLE hardware.
    for (int i = 0; i < 2; ++i) {
        builder->stop();
        ASSERT_FALSE(sender->isRunning());
        builder->start(nullptr);
        ASSERT_TRUE(sender->isRunning());
        EXPECT_EQ(QSettings().value(key + QStringLiteral("port")).toUInt(), port);
        EXPECT_TRUE(reachable());
    }
    builder->stop();
}

// Exercise the real FTMS callback: after recovery QZ constructs a new trainer, and
// connectedAndDiscovered must fire again so its external power sensor is reattached.
class FtmsBikeRecoveryTestAccess {
  public:
    static void descriptorWritten(ftmsbike &trainer) {
        trainer.descriptorWritten(QLowEnergyDescriptor(), QByteArray::fromHex("0100"));
    }
};

TEST(AndroidBluetoothRecovery, FtmsBikeAnnouncesEachRecreatedInstanceOnce) {
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("FtmsBikeRecovery")};
    settings.activate();
    settings.qsettings.clear();
    int announcements = 0;
    {
        ftmsbike original(false, false, 0, 1.0);
        QObject::connect(&original, &bluetoothdevice::connectedAndDiscovered,
                         [&announcements]() { ++announcements; });
        FtmsBikeRecoveryTestAccess::descriptorWritten(original);
        FtmsBikeRecoveryTestAccess::descriptorWritten(original);
        EXPECT_EQ(announcements, 1);
    }
    {
        ftmsbike replacement(false, false, 0, 1.0);
        QObject::connect(&replacement, &bluetoothdevice::connectedAndDiscovered,
                         [&announcements]() { ++announcements; });
        FtmsBikeRecoveryTestAccess::descriptorWritten(replacement);
        FtmsBikeRecoveryTestAccess::descriptorWritten(replacement);
        EXPECT_EQ(announcements, 2);
    }
}
