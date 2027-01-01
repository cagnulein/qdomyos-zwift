#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QtWebSockets/QWebSocketServer>
#include <functional>
#include <memory>

#include "Tools/testsettings.h"
#include "characteristics/characteristicwriteprocessor2ad9.h"
#include "devices/proformwifibike/proformwifibike.h"
#include "qzsettings.h"

class ProformWifiResistanceTestAccess {
  public:
    static void stopTimer(proformwifibike &device) { device.refresh->stop(); }
    static void tick(proformwifibike &device) {
        // Allow consecutive writes deterministically without changing production retry timing.
        device.gearWriteTime = QDateTime();
        device.innerWriteResistance();
    }
    static void feed(proformwifibike &device, const QJsonObject &values) {
        device.characteristicChanged(QString::fromUtf8(
            QJsonDocument(QJsonObject{{QStringLiteral("values"), values}}).toJson(QJsonDocument::Compact)));
    }
};

namespace {
using Access = ProformWifiResistanceTestAccess;

// TDF Pro 5.0 console gearing reported in #5543. Test the actual driver against a local WebSocket server,
// including on-wire set commands and console feedback (no Bluetooth device or physical trainer required).
class ProformWifiResistanceTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("ProformWifiResistance")};
    QWebSocketServer server{QStringLiteral("TDF5 test"), QWebSocketServer::NonSecureMode};
    std::unique_ptr<proformwifibike> device;
    QWebSocket *peer = nullptr;
    QList<QJsonObject> writes;
    QList<int> front{30, 39, 53};
    QList<int> rear{23, 21, 19, 18, 17, 16, 15, 14, 13, 12, 11};
    QList<proformwifibike::ConsoleGear> ladder = proformwifibike::buildGearLadder(front, rear);

    bool waitFor(const std::function<bool()> &condition, int timeoutMs = 3000) {
        QElapsedTimer timer;
        timer.start();
        while (!condition() && timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(1);
        }
        return condition();
    }

    void drain() { waitFor([]() { return false; }, 25); }

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.setValue(QZSettings::force_resistance_instead_inclination, true);
        settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
        settings.qsettings.setValue(QZSettings::gears_zwift_ratio, false);
        settings.qsettings.setValue(QZSettings::gears_custom_table_enabled, false);
        settings.qsettings.setValue(QZSettings::gears_offset, 0);
        settings.qsettings.setValue(QZSettings::bike_resistance_offset, 2);
        settings.qsettings.setValue(QZSettings::bike_resistance_gain_f, 1.0);
        settings.qsettings.setValue(QZSettings::zwift_erg, false);
        ASSERT_TRUE(server.listen(QHostAddress::LocalHost, 0));
        settings.qsettings.setValue(QZSettings::proformtdf4ip,
                                    QStringLiteral("127.0.0.1:%1").arg(server.serverPort()));
        settings.qsettings.sync();
        device.reset(new proformwifibike(false, false, 2, 1.0));
        Access::stopTimer(*device);
        ASSERT_TRUE(waitFor([&]() { return server.hasPendingConnections(); }));
        peer = server.nextPendingConnection();
        ASSERT_NE(peer, nullptr);
        QObject::connect(peer, &QWebSocket::textMessageReceived, &server, [&](const QString &message) {
            writes.append(QJsonDocument::fromJson(message.toUtf8()).object().value(QStringLiteral("values")).toObject());
        });
        ASSERT_TRUE(waitFor([&]() { return device->connected(); }));
    }

    void TearDown() override {
        device.reset();
        if (peer) {
            peer->close();
            delete peer;
        }
        settings.deactivate();
    }

    void reportGear(int index) {
        const auto g = ladder.at(index - 1);
        Access::feed(*device, {{QStringLiteral("Front Gear"), QString::number(g.front)},
                               {QStringLiteral("Rear Gear"), QString::number(g.rear)},
                               {QStringLiteral("Actual Incline"), QStringLiteral("0")}});
    }

    void nativeConsole(int index = 3) {
        const auto g = ladder.at(index - 1);
        Access::feed(*device, {{QStringLiteral("Features"), QStringLiteral("Use Gears")},
                               {QStringLiteral("Front Gearing"), QStringLiteral("30, 39, 53")},
                               {QStringLiteral("Rear Gearing"), QStringLiteral("23, 21, 19, 18, 17, 16, 15, 14, 13, 12, 11")},
                               {QStringLiteral("Front Gear"), QString::number(g.front)},
                               {QStringLiteral("Rear Gear"), QString::number(g.rear)},
                               {QStringLiteral("Maximum Incline"), QStringLiteral("20")},
                               {QStringLiteral("Actual Incline"), QStringLiteral("0")}});
        if (device->gears() != index)
            device->setGears(index);
    }

    void tick() { Access::tick(*device); }

    bool wrote(const QString &key, const QString &value) const {
        for (const auto &write : writes)
            if (write.value(key).toString() == value && write.contains(key))
                return true;
        return false;
    }

    void expectNoIncline() {
        drain();
        for (const auto &write : writes)
            EXPECT_FALSE(write.contains(QStringLiteral("Incline")));
    }

    // Follow the serial front/rear acknowledgement protocol, asserting the exact physical gear target.
    void expectGear(int fromIndex, int toIndex) {
        auto actual = ladder.at(fromIndex - 1);
        const auto target = ladder.at(toIndex - 1);
        while (actual.front != target.front || actual.rear != target.rear) {
            const bool frontChange = actual.front != target.front;
            const QString key = frontChange ? QStringLiteral("Front Gear") : QStringLiteral("Rear Gear");
            const int value = frontChange ? target.front : target.rear;
            const int count = writes.size();
            tick();
            ASSERT_TRUE(waitFor([&]() {
                for (int i = count; i < writes.size(); ++i)
                    if (writes.at(i).value(key).toString() == QString::number(value))
                        return true;
                return false;
            })) << "Missing native gear command";
            if (frontChange)
                actual.front = value;
            else
                actual.rear = value;
            Access::feed(*device, {{QStringLiteral("Front Gear"), QString::number(actual.front)},
                                   {QStringLiteral("Rear Gear"), QString::number(actual.rear)},
                                   {QStringLiteral("Actual Incline"), QStringLiteral("0")}});
        }
        tick(); // finish acknowledged target
        expectNoIncline();
    }
};
} // namespace

TEST_F(ProformWifiResistanceTest, GpxGradeUsesNativeGearsAndKeepsVirtualGearAndInclination) {
    nativeConsole();
    EXPECT_DOUBLE_EQ(device->gears(), 3);
    device->changeInclination(4, 4); // same slot used by GPX/training program
    expectGear(3, 9); // 3 + round(4 * 1) + 2
    reportGear(9); // repeated console feedback must not change QZ gear or displayed grade
    EXPECT_DOUBLE_EQ(device->gears(), 3);
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 4);
    const int count = writes.size();
    tick();
    drain();
    EXPECT_EQ(writes.size(), count);
    device->changeInclination(-3, -3);
    expectGear(9, 2);
    EXPECT_DOUBLE_EQ(device->gears(), 3);
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), -3);
}

TEST_F(ProformWifiResistanceTest, FtmsSlopeAppliesInclinationAndResistanceCalibrationOnce) {
    nativeConsole();
    settings.qsettings.setValue(QZSettings::zwift_inclination_gain, 2.0);
    settings.qsettings.setValue(QZSettings::zwift_inclination_offset, 1.0);
    settings.qsettings.setValue(QZSettings::bike_resistance_gain_f, 2.0);
    settings.qsettings.setValue(QZSettings::bike_resistance_offset, 1);
    CharacteristicWriteProcessor2AD9 processor(2.0, 1, device.get(), nullptr);
    QObject::connect(&processor, &CharacteristicWriteProcessor::changeInclination,
                     device.get(), &proformwifibike::changeInclination);
    processor.changeSlope(200, 40, 0); // received +2%, calibrated +5%
    expectGear(3, 14); // 3 + round(5 * 2) + 1; not calibrated twice
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 5);
    EXPECT_DOUBLE_EQ(device->gears(), 3);
}

TEST_F(ProformWifiResistanceTest, GearChangeAddsToLastGradeAndPhysicalShiftChangesBaselineRelatively) {
    nativeConsole();
    device->changeInclination(2, 2);
    expectGear(3, 7);
    device->setGears(4);
    expectGear(7, 8);
    reportGear(9); // user manually shifts the console one effective gear harder
    EXPECT_DOUBLE_EQ(device->gears(), 5);
    device->changeInclination(0, 0);
    expectGear(9, 7); // slope removed; baseline 5 + offset 2
}

TEST_F(ProformWifiResistanceTest, ExtremeGradesClampToNativeLadderAndRecover) {
    nativeConsole();
    device->changeInclination(100, 100);
    expectGear(3, ladder.size());
    device->changeInclination(-99, -99);
    expectGear(ladder.size(), 1);
    device->changeInclination(0, 0);
    expectGear(1, 5);
    EXPECT_DOUBLE_EQ(device->gears(), 3);
}

TEST_F(ProformWifiResistanceTest, SettingOffKeepsNativeGearAndInclinePaths) {
    settings.qsettings.setValue(QZSettings::force_resistance_instead_inclination, false);
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, true);
    nativeConsole();
    device->changeInclination(4, 4);
    tick();
    ASSERT_TRUE(waitFor([&]() { return wrote(QStringLiteral("Incline"), QStringLiteral("4")); }));
    for (const auto &write : writes) {
        EXPECT_FALSE(write.contains(QStringLiteral("Front Gear")));
        EXPECT_FALSE(write.contains(QStringLiteral("Rear Gear")));
    }
}

TEST_F(ProformWifiResistanceTest, SettingOffWithoutNativeGearsKeepsLegacyInclinePlusGear) {
    settings.qsettings.setValue(QZSettings::force_resistance_instead_inclination, false);
    device->setGears(3);
    device->changeInclination(4, 4);
    tick();
    ASSERT_TRUE(waitFor([&]() { return wrote(QStringLiteral("Incline"), QStringLiteral("7")); }));
}

TEST_F(ProformWifiResistanceTest, UnsupportedConsoleNeverFallsBackToIncline) {
    Access::feed(*device, {{QStringLiteral("Features"), QStringLiteral("No gears")},
                           {QStringLiteral("Maximum Incline"), QStringLiteral("20")}});
    device->changeInclination(4, 4);
    tick();
    expectNoIncline();
    for (const auto &write : writes) {
        EXPECT_FALSE(write.contains(QStringLiteral("Front Gear")));
        EXPECT_FALSE(write.contains(QStringLiteral("Rear Gear")));
    }
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 4);
}

TEST_F(ProformWifiResistanceTest, AutoResistanceOffDoesNotApplyNewGrade) {
    nativeConsole();
    device->setAutoResistance(false);
    device->changeInclination(5, 5);
    tick();
    expectNoIncline();
    EXPECT_TRUE(writes.isEmpty());
}

TEST_F(ProformWifiResistanceTest, ErgStillWritesTargetWattsNotGradeOrGear) {
    nativeConsole();
    settings.qsettings.setValue(QZSettings::zwift_erg, true);
    device->changePower(160);
    device->changeInclination(5, 5);
    tick();
    ASSERT_TRUE(waitFor([&]() { return wrote(QStringLiteral("Target Watts"), QStringLiteral("160")); }));
    expectNoIncline();
    for (const auto &write : writes) {
        EXPECT_FALSE(write.contains(QStringLiteral("Front Gear")));
        EXPECT_FALSE(write.contains(QStringLiteral("Rear Gear")));
    }
}

TEST_F(ProformWifiResistanceTest, NonIncliningProformKeepsExistingDirectResistance) {
    Access::feed(*device, {{QStringLiteral("Maximum Incline"), QStringLiteral("0")}});
    device->changeResistance(10);
    tick();
    ASSERT_TRUE(waitFor([&]() { return wrote(QStringLiteral("Resistance"), QStringLiteral("10")); }));
    expectNoIncline();
}

TEST_F(ProformWifiResistanceTest, PendingGradeWaitsForNativeConsoleTelemetry) {
    device->changeInclination(4, 4);
    tick();
    expectNoIncline();
    for (const auto &write : writes) {
        EXPECT_FALSE(write.contains(QStringLiteral("Front Gear")));
        EXPECT_FALSE(write.contains(QStringLiteral("Rear Gear")));
    }
    nativeConsole();
    expectGear(3, 9);
}
