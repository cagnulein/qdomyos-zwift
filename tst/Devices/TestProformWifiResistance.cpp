#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QtMath>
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
    static proformwifibike::ConsoleGear reportedGear(proformwifibike &device) {
        return {device.consoleFrontGear, device.consoleRearGear};
    }
    static void manualLevel(proformwifibike &device, int level) { device.requestResistance = level; }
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
        settings.qsettings.setValue(QZSettings::proform_use_console_gears, true);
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
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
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
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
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

TEST_F(ProformWifiResistanceTest, DirectResistanceWaitsForIdentityAndSendsOnlyBoundedResistance) {
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
    nativeConsole();
    device->changeInclination(5, 5);
    tick();
    drain();
    EXPECT_TRUE(writes.isEmpty());
    Access::feed(*device, {{QStringLiteral("Model"), QStringLiteral("EBPF01915")}});
    tick();
    drain();
    EXPECT_TRUE(writes.isEmpty());
    for (int grade : {0, 1, 2, 15, -3, 98, 120}) {
        writes.clear();
        device->changeInclination(grade, grade);
        tick();
        ASSERT_TRUE(waitFor([&]() { return !writes.isEmpty(); }));
        ASSERT_EQ(writes.size(), 1);
        EXPECT_EQ(writes.first().size(), 1);
        EXPECT_TRUE(wrote(QStringLiteral("Resistance"), QString::number(qBound(1, grade + 2, 100))));
    }
    writes.clear();
    device->setAutoResistance(false);
    device->changeInclination(2, 2);
    tick();
    drain();
    EXPECT_TRUE(writes.isEmpty());
}

TEST_F(ProformWifiResistanceTest, DirectResistanceCoversEveryDriverLevel) {
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
    Access::feed(*device, {{QStringLiteral("Model"), QStringLiteral("EBPF01915")}});
    for (int level = 1; level <= 100; ++level) {
        Access::manualLevel(*device, level);
        tick();
    }
    ASSERT_TRUE(waitFor([&]() { return writes.size() >= 100; }));
    ASSERT_EQ(100, writes.size());
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(1, writes.at(i).size());
        EXPECT_EQ(QString::number(i + 1), writes.at(i).value(QStringLiteral("Resistance")).toString());
    }
}

TEST_F(ProformWifiResistanceTest, DirectLevelsUseConsoleLimitAndNeverWriteGears) {
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
    Access::feed(*device, {{QStringLiteral("Model"), QStringLiteral("EBPF01915")},
                           {QStringLiteral("Maximum Resistance"), QStringLiteral("24")}});
    nativeConsole();
    device->changeInclination(40, 40);
    tick();
    ASSERT_TRUE(waitFor([&]() { return wrote(QStringLiteral("Resistance"), QStringLiteral("24")); }));
    ASSERT_EQ(1, writes.size());
    EXPECT_EQ(1, writes.first().size());
}

TEST_F(ProformWifiResistanceTest, DirectResistanceDoesNotReplaceTdf4Path) {
    settings.qsettings.setValue(QZSettings::proform_use_console_gears, false);
    Access::feed(*device, {{QStringLiteral("Model"), QStringLiteral("EBPF01912V1")}});
    nativeConsole();
    device->changeInclination(4, 4);
    expectGear(3, 9);
}

// Real historical WebSocket telemetry and incoming grade requests, in original order:
// #2738, debug-Thu_Nov_7_22_08_46_2024.log (TDF 5.0 EBPF01915, 2x12)
// #5105, debug-Thu_Sep_17_19_32_17_2026.log (TDF4 EBPF01912V1, 3x10).
// Fixtures retain only protocol-relevant fields and relative milliseconds. Replay is immediate, not wall-clock.
// Since the logs predate resistance-only mode, acknowledgement of a newly commanded ratio must be simulated;
// the reported incline, original physical shifter key events and all recorded grade requests remain real.
namespace {
struct ProformReplayCase {
    const char *name;
    const char *fixture;
    bool resistanceOnly;
    bool consoleGears;
    int grades;
};

class ProformWifiHistoricalReplayTest : public ProformWifiResistanceTest,
                                        public ::testing::WithParamInterface<ProformReplayCase> {
  protected:
    int reportedIndex() {
        const auto actual = Access::reportedGear(*device);
        return proformwifibike::closestLadderIndex(ladder, front, rear, actual.front, actual.rear);
    }

    void expectNativeTarget(int targetIndex) {
        const auto target = ladder.at(targetIndex - 1);
        // A maximum of two commands is needed (one front, one rear). Acknowledge each separately.
        for (int step = 0; step < 3; ++step) {
            const int count = writes.size();
            tick();
            auto hasGearWrite = [&]() {
                for (int i = count; i < writes.size(); ++i)
                    if (writes.at(i).contains(QStringLiteral("Front Gear")) ||
                        writes.at(i).contains(QStringLiteral("Rear Gear")))
                        return true;
                return false;
            };
            if (reportedIndex() != targetIndex)
                ASSERT_TRUE(waitFor(hasGearWrite)) << "Missing native gear command";
            else
                drain();
            bool acknowledged = false;
            const int end = writes.size();
            for (int i = count; i < end; ++i) {
                const auto write = writes.at(i);
                EXPECT_FALSE(write.contains(QStringLiteral("Incline")));
                if (write.contains(QStringLiteral("Front Gear"))) {
                    EXPECT_FALSE(acknowledged) << "Front and rear must not be sent together";
                    EXPECT_EQ(write.value(QStringLiteral("Front Gear")).toString().toInt(), target.front);
                    acknowledged = true;
                    Access::feed(*device, {{QStringLiteral("Front Gear"), write.value(QStringLiteral("Front Gear"))}});
                }
                if (write.contains(QStringLiteral("Rear Gear"))) {
                    EXPECT_FALSE(acknowledged) << "Front and rear must not be sent together";
                    EXPECT_EQ(write.value(QStringLiteral("Rear Gear")).toString().toInt(), target.rear);
                    acknowledged = true;
                    Access::feed(*device, {{QStringLiteral("Rear Gear"), write.value(QStringLiteral("Rear Gear"))}});
                }
            }
            if (!acknowledged)
                break;
        }
        EXPECT_EQ(reportedIndex(), targetIndex);
    }

    void replay() {
        const auto c = GetParam();
        settings.qsettings.setValue(QZSettings::force_resistance_instead_inclination, c.resistanceOnly);
        settings.qsettings.setValue(QZSettings::proform_use_console_gears, c.consoleGears);
        settings.qsettings.setValue(QZSettings::gears_from_bike, true);
        QFile file(QStringLiteral(":/log-replay/") + QString::fromLatin1(c.fixture));
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        const bool direct = c.resistanceOnly && !c.consoleGears &&
                            QString::fromLatin1(c.fixture) == QStringLiteral("proform-tdf5-2738.jsonl");
        bool seenGrade = false;
        int gradeCount = 0;
        double lastGrade = 0;
        int line = 0;
        while (!file.atEnd()) {
            ++line;
            SCOPED_TRACE(::testing::Message() << c.name << " historical event " << line);
            QJsonParseError error;
            const auto row = QJsonDocument::fromJson(file.readLine(), &error).object();
            ASSERT_EQ(error.error, QJsonParseError::NoError);
            if (row.contains(QStringLiteral("values"))) {
                const auto values = row.value(QStringLiteral("values")).toObject();
                if (values.contains(QStringLiteral("Front Gearing"))) {
                    front = proformwifibike::parseGearing(values.value(QStringLiteral("Front Gearing")).toString());
                    rear = proformwifibike::parseGearing(values.value(QStringLiteral("Rear Gearing")).toString());
                    ladder = proformwifibike::buildGearLadder(front, rear);
                    ASSERT_GT(ladder.size(), 1);
                }
                Access::feed(*device, values);
                if (seenGrade && c.resistanceOnly)
                    EXPECT_DOUBLE_EQ(device->currentInclination().value(), lastGrade);
                // The old immediate-shifter path can write on a key release; drain before the next grade.
                if (values.contains(QStringLiteral("key")))
                    drain();
                continue;
            }

            ASSERT_TRUE(row.contains(QStringLiteral("grade")));
            const double grade = row.value(QStringLiteral("grade")).toDouble();
            const double percentage = row.value(QStringLiteral("percentage")).toDouble();
            const double baseGear = device->gears();
            const double gearModifier = device->gearsModifier();
            device->changeInclination(grade, percentage);
            if (direct) {
                const int count = writes.size();
                tick();
                ASSERT_TRUE(waitFor([&]() { return writes.size() > count; }));
                ASSERT_EQ(count + 1, writes.size());
                EXPECT_EQ(writes.last().value(QStringLiteral("Resistance")).toString(),
                          QString::number(qRound(qBound(1.0, grade + 2.0, 100.0))));
                EXPECT_DOUBLE_EQ(device->currentInclination().value(), grade);
            } else if (c.resistanceOnly) {
                // TDF4 keeps the native ladder; TDF5 uses it when console gears are enabled.
                EXPECT_EQ(device->maxGears(), double(ladder.size()));
                const int target = qBound(1, qRound(qMax(1.0, baseGear) + qRound(grade) + 2), int(ladder.size()));
                expectNativeTarget(target);
                EXPECT_DOUBLE_EQ(device->gears(), baseGear); // new synthetic acknowledgements are not user shifts
                EXPECT_DOUBLE_EQ(device->currentInclination().value(), grade);
            } else {
                // Legacy grade writing: #5555 enabled sends just grade, disabled adds the QZ gear modifier.
                const double expected = qMin(20.0, qRound((grade + (c.consoleGears ? 0.0 : gearModifier)) / 0.5) * 0.5);
                const int count = writes.size();
                tick();
                ASSERT_TRUE(waitFor([&]() {
                    for (int i = count; i < writes.size(); ++i)
                        if (writes.at(i).value(QStringLiteral("Incline")).toString() == QString::number(expected))
                            return true;
                    return false;
                })) << "Missing legacy inclination command";
            }
            lastGrade = grade;
            seenGrade = true;
            ++gradeCount;
        }
        EXPECT_EQ(gradeCount, c.grades);
        if (direct) {
            drain();
            ASSERT_EQ(writes.size(), gradeCount);
            for (const auto &write : writes) {
                EXPECT_EQ(write.size(), 1);
                EXPECT_TRUE(write.contains(QStringLiteral("Resistance")));
            }
        }
        if (c.resistanceOnly)
            expectNoIncline(); // includes the real console shifter events, not just slope requests
    }
};
} // namespace

TEST_P(ProformWifiHistoricalReplayTest, RecordedTelemetryAndGradeCommands) {
    replay();
}

INSTANTIATE_TEST_SUITE_P(
    HistoricalTdfLogs, ProformWifiHistoricalReplayTest,
    ::testing::Values(
        ProformReplayCase{"Tdf5_BothOff", "proform-tdf5-2738.jsonl", false, false, 49},
        ProformReplayCase{"Tdf5_ConsoleOnly", "proform-tdf5-2738.jsonl", false, true, 49},
        ProformReplayCase{"Tdf5_ResistanceOnly", "proform-tdf5-2738.jsonl", true, false, 49},
        ProformReplayCase{"Tdf5_BothOn", "proform-tdf5-2738.jsonl", true, true, 49},
        ProformReplayCase{"Tdf4_BothOff", "proform-tdf4-5105.jsonl", false, false, 161},
        ProformReplayCase{"Tdf4_ConsoleOnly", "proform-tdf4-5105.jsonl", false, true, 161},
        ProformReplayCase{"Tdf4_ResistanceOnly", "proform-tdf4-5105.jsonl", true, false, 161},
        ProformReplayCase{"Tdf4_BothOn", "proform-tdf4-5105.jsonl", true, true, 161}),
    [](const ::testing::TestParamInfo<ProformReplayCase> &info) { return info.param.name; });
