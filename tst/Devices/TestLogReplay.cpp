#include <gtest/gtest.h>

#include <QFile>
#include <QMap>
#include <QMetaObject>

#include "Tools/testsettings.h"
#include "devices/domyosbike/domyosbike.h"
#include "devices/domyoselliptical/domyoselliptical.h"
#include "devices/domyostreadmill/domyostreadmill.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/kingsmithr1protreadmill/kingsmithr1protreadmill.h"
#include "devices/strydrunpowersensor/strydrunpowersensor.h"
#include "devices/trxappgateusbtreadmill/trxappgateusbtreadmill.h"
#include "qzclock.h"

// The packets of real machines, taken from the debug logs of the issues with tools/log_to_replay.py, go through the
// real drivers. The expected numbers are the ones QZ printed for the same packets when the log was recorded (for FitShow
// see fitshow_numbers() in the script, for the FTMS bikes ftms_bike_numbers()): a change of a driver that gives a
// console other numbers fails here.
//
// The CSV has the milliseconds from the first packet, the characteristic, the packet and the numbers, no names,
// addresses, dates or user ids. The characteristic is kept for later tests and not used yet.
//
// The log of a driver that uses QZClock can be played in two ways, the others only as IMMEDIATE:
// - IMMEDIATE: the packets one after the other, with the real clock. Checks the numbers of each packet.
// - RECORDED: also with the intervals of the log. The clock is simulated, so nothing waits. Checks what the driver adds
//   up with the time too: distance, calories, elapsed time.

class FtmsBikeLogReplayAccess {
  public:
    static void indoorBikeData(ftmsbike &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid(quint16(0x2AD2)), packet);
    }
};

class RunPodTestAccess {
  public:
    static void speedPacket(strydrunpowersensor &device, const char *hex) {
        device.processCharacteristic(QBluetoothUuid(QBluetoothUuid::RSCMeasurement), QByteArray::fromHex(hex));
    }
    static void turnsPacket(strydrunpowersensor &device, const char *hex) {
        device.processCharacteristic(QBluetoothUuid(QBluetoothUuid::CSCMeasurement), QByteArray::fromHex(hex));
    }
    static void hold(strydrunpowersensor &device, bool on) { device.holdCounters(on); }
};

namespace {
struct Timing {
    bool recorded;
    // the intervals of the log are multiplied by this
    int stretch;
    // the packets after these milliseconds are left out, 0: none
    qint64 until;
};
const Timing IMMEDIATE{false, 1, 0};
const Timing RECORDED{true, 1, 0};
const Timing RECORDED_TWICE_AS_SLOW{true, 2, 0};

// What the driver has added up at the end of a log
struct Totals {
    double distance = 0;
    double calories = 0;
    double elapsed = 0;
};

// The simulated time, back to the real one at the end. The driver has to be created after it
class SimulatedClock {
  public:
    explicit SimulatedClock(bool on) : m_on(on) { at(0); }
    ~SimulatedClock() { QZClock::useRealTime(); }
    void at(qint64 ms) {
        if (m_on)
            QZClock::simulate(START + ms);
    }

  private:
    static const qint64 START = 1700000000000;
    const bool m_on;
};

// The period of the refresh timer of each driver
const int DOMYOS_REFRESH_MS = 300;
const int FITSHOW_REFRESH_MS = 200;

struct Row {
    int line;
    qint64 ms;
    QByteArray packet;
    QMap<QString, double> expected;
};

QList<Row> readRows(const QString &name) {
    QList<Row> rows;
    QFile file(QStringLiteral(":/log-replay/") + name);
    if (!file.open(QIODevice::ReadOnly)) {
        ADD_FAILURE() << "no file " << qPrintable(name);
        return rows;
    }
    const QList<QByteArray> columns = file.readLine().trimmed().split(',');
    int line = 1;
    while (!file.atEnd()) {
        ++line;
        const QList<QByteArray> fields = file.readLine().trimmed().split(',');
        if (fields.size() != columns.size()) {
            ADD_FAILURE() << qPrintable(name) << " line " << line << ": wrong number of fields";
            return {};
        }
        Row row;
        row.line = line;
        row.ms = fields.at(0).toLongLong();
        row.packet = QByteArray::fromHex(fields.at(2));
        for (int i = 3; i < fields.size(); ++i) {
            if (!fields.at(i).isEmpty())
                row.expected.insert(QString::fromLatin1(columns.at(i)), fields.at(i).toDouble());
        }
        rows.append(row);
    }
    return rows;
}

// The real driver, with a controller that is never connected
template <class Driver> class Replayed : public Driver {
  public:
    using Driver::Driver;
    void connectAs(const QString &name) {
        const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55")), name, 0);
        this->bluetoothDevice = info;
        this->m_control = QLowEnergyController::createCentral(info, this);
    }
    virtual bool receive(const QByteArray &packet) {
        return QMetaObject::invokeMethod(this, "characteristicChanged", Qt::DirectConnection,
                                         Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()),
                                         Q_ARG(QByteArray, packet));
    }
    // The part of update(), the slot of the refresh timer, that depends on the time. The rest needs a connection
    void refresh(double watts) { this->update_metrics(true, watts); }
    Totals totals() {
        Totals result;
        result.distance = this->Distance.value();
        result.calories = this->KCal.value();
        result.elapsed = this->elapsed.value();
        return result;
    }
};

// This driver looks at the characteristic: the files have only the packets of the Indoor Bike Data
class ReplayedFtmsBike : public Replayed<ftmsbike> {
  public:
    using Replayed<ftmsbike>::Replayed;
    bool receive(const QByteArray &packet) override {
        FtmsBikeLogReplayAccess::indoorBikeData(*this, packet);
        return true;
    }
};

class LogReplayTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("LogReplay")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
    }
    void TearDown() override { settings.deactivate(); }

    template <class Driver, class Values, class Watts>
    void replay(Replayed<Driver> &device, int refreshMs, const QString &name, int packets, const Timing &timing,
                SimulatedClock &clock, Values values, Watts watts) {
        const QList<Row> rows = readRows(name);
        ASSERT_EQ(rows.size(), packets);
        qint64 nextRefresh = 0;
        for (const Row &row : rows) {
            ASSERT_FALSE(row.expected.isEmpty());
            if (timing.until && row.ms > timing.until)
                break;
            if (timing.recorded) {
                const qint64 now = row.ms * timing.stretch;
                for (; nextRefresh < now; nextRefresh += refreshMs) {
                    clock.at(nextRefresh);
                    device.refresh(watts());
                }
                clock.at(now);
            }
            ASSERT_TRUE(device.receive(row.packet));
            const QMap<QString, double> actual = values();
            for (auto it = row.expected.constBegin(); it != row.expected.constEnd(); ++it) {
                ASSERT_TRUE(actual.contains(it.key())) << qPrintable(it.key());
                EXPECT_NEAR(actual.value(it.key()), it.value(), 0.0001)
                    << qPrintable(it.key()) << ", " << qPrintable(name) << " line " << row.line << ", "
                    << row.ms << " ms, " << row.packet.toHex(' ').constData();
            }
        }
    }

    Totals replayDomyosBike(const QString &name, int packets, const Timing &timing) {
        SimulatedClock clock(timing.recorded);
        Replayed<domyosbike> device;
        device.connectAs(QStringLiteral("Domyos-Bike"));
        bike &values = device;
        replay(
            device, DOMYOS_REFRESH_MS, name, packets, timing, clock,
            [&values]() {
                return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                             {QStringLiteral("cadence"), values.currentCadence().value()},
                                             {QStringLiteral("resistance"), values.currentResistance().value()},
                                             {QStringLiteral("watts"), double(values.watts())}};
            },
            [&values]() { return double(values.watts()); });
        return device.totals();
    }

    Totals replayFitShowTreadmill(const QString &name, int packets, const Timing &timing, double weight = 75) {
        settings.qsettings.setValue(QZSettings::weight, weight);
        SimulatedClock clock(timing.recorded);
        Replayed<fitshowtreadmill> device;
        device.connectAs(QStringLiteral("FitShow"));
        treadmill &values = device;
        replay(
            device, FITSHOW_REFRESH_MS, name, packets, timing, clock,
            [&values]() {
                return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                             {QStringLiteral("inclination"), values.currentInclination().value()},
                                             {QStringLiteral("steps"), values.currentStepCount().value()}};
            },
            [&values, weight]() { return double(values.watts(weight)); });
        return device.totals();
    }

    // Only the numbers of each packet: these drivers do not use QZClock, so their logs can only be played IMMEDIATE
    template <class Driver> void replayTreadmill(const QString &name, int packets, const QString &deviceName) {
        SimulatedClock clock(false);
        Replayed<Driver> device;
        device.connectAs(deviceName);
        treadmill &values = device;
        replay(
            device, 0, name, packets, IMMEDIATE, clock,
            [&values]() {
                return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                             {QStringLiteral("inclination"), values.currentInclination().value()},
                                             {QStringLiteral("steps"), values.currentStepCount().value()}};
            },
            []() { return 0.0; });
    }

    // The speed only for a log without "Speed calculates on Power": that one depends on the time
    void replayFtmsBike(const QString &name, int packets, const QString &deviceName) {
        settings.qsettings.setValue(QZSettings::speed_power_based, false);
        SimulatedClock clock(false);
        ReplayedFtmsBike device(false, false, 4, 1.0);
        device.connectAs(deviceName);
        bike &values = device;
        replay(
            device, 0, name, packets, IMMEDIATE, clock,
            [&values]() {
                return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                             {QStringLiteral("cadence"), values.currentCadence().value()},
                                             {QStringLiteral("resistance"), values.currentResistance().value()},
                                             {QStringLiteral("watts"), double(values.watts())}};
            },
            []() { return 0.0; });
    }

    void replayDomyosElliptical(const QString &name, int packets) {
        SimulatedClock clock(false);
        Replayed<domyoselliptical> device;
        device.connectAs(QStringLiteral("Domyos-EL"));
        elliptical &values = device;
        replay(
            device, 0, name, packets, IMMEDIATE, clock,
            [&device, &values]() {
                return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                             {QStringLiteral("cadence"), values.currentCadence().value()},
                                             {QStringLiteral("resistance"), values.currentResistance().value()},
                                             {QStringLiteral("inclination"), values.currentInclination().value()},
                                             {QStringLiteral("calories"), device.totals().calories}};
            },
            []() { return 0.0; });
    }
};
} // namespace

// #4717
TEST_F(LogReplayTest, DomyosBikeEB900B) { replayDomyosBike(QStringLiteral("domyos-eb900b.csv"), 684, IMMEDIATE); }

// #4524
TEST_F(LogReplayTest, FitShowTunturiT80) {
    replayFitShowTreadmill(QStringLiteral("fitshow-tunturi-t80.csv"), 1177, IMMEDIATE);
}

// #4808: a decline, -5 %. The first packets of this console have 82 % and are not in the file
TEST_F(LogReplayTest, FitShowTrinfitT15) {
    replayFitShowTreadmill(QStringLiteral("fitshow-trinfit-t15.csv"), 285, IMMEDIATE);
}

// #1214
TEST_F(LogReplayTest, FitShowWinfita) {
    replayFitShowTreadmill(QStringLiteral("fitshow-winfita.csv"), 267, IMMEDIATE);
}

// #1303
TEST_F(LogReplayTest, FitShowNoblePro) {
    replayFitShowTreadmill(QStringLiteral("fitshow-noblepro.csv"), 737, IMMEDIATE);
}

// #6335
TEST_F(LogReplayTest, DomyosTreadmillTC1316) {
    replayTreadmill<domyostreadmill>(QStringLiteral("domyos-tc.csv"), 284, QStringLiteral("Domyos-TC"));
}

// #2011
TEST_F(LogReplayTest, DomyosEllipticalEL0557) { replayDomyosElliptical(QStringLiteral("domyos-el.csv"), 552); }

// #5452: after each packet comes a second one, only with the elapsed time
TEST_F(LogReplayTest, FtmsBikeTwoPackets) {
    replayFtmsBike(QStringLiteral("ftms-bike-b94.csv"), 1442, QStringLiteral("B94"));
}

// #5898: all the fields in one packet of 30 bytes. This log and the next one had "Speed calculates on Power" on: the
// speed is not checked
TEST_F(LogReplayTest, FtmsBikeAllTheFields) {
    replayFtmsBike(QStringLiteral("ftms-bike-rave.csv"), 965, QStringLiteral("Rave"));
}

// #6407: a packet of 8 bytes, with the speed, the cadence and the power
TEST_F(LogReplayTest, FtmsBikeShortPacket) {
    replayFtmsBike(QStringLiteral("ftms-bike-kickr.csv"), 727, QStringLiteral("Wahoo KICKR"));
}

// #2304: the first packet, which QZ ignored in the log, is not in the file
TEST_F(LogReplayTest, KingSmithWalkingPad) {
    replayTreadmill<kingsmithr1protreadmill>(QStringLiteral("kingsmith-walkingpad.csv"), 319,
                                             QStringLiteral("WalkingPad"));
}

// #1865
TEST_F(LogReplayTest, ToorxTreadmill) {
    replayTreadmill<trxappgateusbtreadmill>(QStringLiteral("toorx-treadmill.csv"), 1127, QStringLiteral("TOORX"));
}

// The distance and the calories are the last ones QZ printed in the log, when it counted them with the real clock. The
// time in the log is the one of the packet, QZ read the clock a few milliseconds later
TEST_F(LogReplayTest, FitShowTunturiT80WithTime) {
    // Up to the last packet of the moving belt
    const Timing untilTheStop{true, 1, 200795};
    const double weight = 65; // from the log
    const Totals totals =
        replayFitShowTreadmill(QStringLiteral("fitshow-tunturi-t80.csv"), 1177, untilTheStop, weight);
    // that build also counted the first interval, 0.1 seconds
    EXPECT_NEAR(totals.distance, 0.141117, 0.00003);
    EXPECT_NEAR(totals.calories, 16.808, 0.01);
    EXPECT_NEAR(totals.elapsed, 200.795, FITSHOW_REFRESH_MS / 1000.0);

    // For 47 seconds the console then sends only packets without a speed, and after them one more with the old speed.
    // The belt did not move
    const Totals all = replayFitShowTreadmill(QStringLiteral("fitshow-tunturi-t80.csv"), 1177, RECORDED, weight);
    EXPECT_NEAR(all.distance, totals.distance, 1e-9);
    EXPECT_NEAR(all.calories, totals.calories, 1e-6);
    EXPECT_NEAR(all.elapsed, 258.481, FITSHOW_REFRESH_MS / 1000.0);
}

// Four starts. Between them the belt stands for 10, 36 and 54 seconds: idle, or paused with the last speed still in the
// packets. It ends with a pause of 37 seconds
TEST_F(LogReplayTest, FitShowNobleProResumeWithTime) {
    const Totals totals = replayFitShowTreadmill(QStringLiteral("fitshow-noblepro.csv"), 737, RECORDED);
    // the console counts 2 + 101 + 10 + 19 whole meters, from 0 at each start
    EXPECT_GE(totals.distance, 0.132);
    EXPECT_LE(totals.distance, 0.136);
    // speed x interval while the belt moves, without the first interval, which the driver never counts
    EXPECT_NEAR(totals.distance, 0.134445, 0.00001);
}

// Two packets of this moving belt are 4.7 seconds apart: that time counts. The expected distance is the sum of speed x
// interval, without the first one, which the driver never counts. The calories of this log are wrong: they come from a
// power below zero
TEST_F(LogReplayTest, FitShowTrinfitT15WithTime) {
    const Totals totals = replayFitShowTreadmill(QStringLiteral("fitshow-trinfit-t15.csv"), 285, RECORDED);
    EXPECT_NEAR(totals.distance, 0.022591, 0.00001);
}

TEST_F(LogReplayTest, FitShowWinfitaWithTime) {
    const Totals totals = replayFitShowTreadmill(QStringLiteral("fitshow-winfita.csv"), 267, RECORDED);
    EXPECT_NEAR(totals.distance, 0.0083145, 0.00001);
    EXPECT_NEAR(totals.calories, 1.87012, 0.01);
    EXPECT_NEAR(totals.elapsed, 58.939, FITSHOW_REFRESH_MS / 1000.0);
}

// This log has no distance of QZ: the expected one is the sum of speed x interval of the file. The calories are the
// ones of the console
TEST_F(LogReplayTest, DomyosBikeEB900BWithTime) {
    const Totals totals = replayDomyosBike(QStringLiteral("domyos-eb900b.csv"), 684, RECORDED);
    EXPECT_NEAR(totals.distance, 0.7587, 0.0001);
    EXPECT_DOUBLE_EQ(totals.calories, 14);
    EXPECT_NEAR(totals.elapsed, 272.820, DOMYOS_REFRESH_MS / 1000.0);
}

// The same packets, with intervals twice as long
TEST_F(LogReplayTest, FitShowIntervalsChangeTheTotals) {
    const QString name = QStringLiteral("fitshow-winfita.csv");
    const Totals normal = replayFitShowTreadmill(name, 267, RECORDED);
    const Totals slow = replayFitShowTreadmill(name, 267, RECORDED_TWICE_AS_SLOW);
    ASSERT_GT(normal.distance, 0);
    ASSERT_GT(normal.calories, 0);
    EXPECT_NEAR(slow.distance, normal.distance * 2, 1e-9);
    EXPECT_NEAR(slow.calories, normal.calories * 2, 1e-6);
    EXPECT_NEAR(slow.elapsed, normal.elapsed * 2, 2.5 * FITSHOW_REFRESH_MS / 1000.0);
}

TEST_F(LogReplayTest, DomyosBikeIntervalsChangeTheTotals) {
    const QString name = QStringLiteral("domyos-eb900b.csv");
    // the calories of the console do not depend on the intervals
    EXPECT_DOUBLE_EQ(replayDomyosBike(name, 684, RECORDED_TWICE_AS_SLOW).calories, 14);

    settings.qsettings.setValue(QZSettings::kcal_ignore_builtin, true);
    const Totals normal = replayDomyosBike(name, 684, RECORDED);
    const Totals slow = replayDomyosBike(name, 684, RECORDED_TWICE_AS_SLOW);
    ASSERT_GT(normal.distance, 0);
    ASSERT_GT(normal.calories, 0);
    EXPECT_NEAR(slow.distance, normal.distance * 2, 1e-9);
    EXPECT_NEAR(slow.calories, normal.calories * 2, 1e-6);
    EXPECT_NEAR(slow.elapsed, normal.elapsed * 2, 2.5 * DOMYOS_REFRESH_MS / 1000.0);
}

// #1098: a Zwift RunPod as the treadmill, all the speed packets of the log. When the runner stops the pod sends the speed 0
// once and then nothing until the next step, 17 and 64 seconds later: the runner stood there
TEST_F(LogReplayTest, ZwiftRunPodStandingWithTime) {
    settings.qsettings.setValue(QZSettings::power_sensor_as_treadmill, true);
    settings.qsettings.setValue(QZSettings::speed_offset, 5); // from the log
    struct Step {
        qint64 ms;
        const char *packet;
        double kmh;
        // what QZ printed that the packet added, 0 for the first packet and for the ones that added a stand
        double km;
    };
    const Step steps[] = {
        {0, "03ee0344570122000000", 14.1469, 0},
        {2232, "03920344ea0051000000", 12.8531, 0.0216373 - 0.0105733},
        {7179, "03000000000051000000", 0, 0},
        {24279, "0714035bca0065000000", 11.0813, 0},
        {28460, "07970258a10099000000", 9.32344, 0.114633 - 0.0980098},
        {31872, "075402569500b6000000", 8.38125, 0.127301 - 0.114633},
        {37199, "030000000000b6000000", 0, 0},
        {101040, "03a6012fd000cb000000", 5.93438, 0},
        {107883, "030000000000cb000000", 0, 0},
    };
    SimulatedClock clock(true);
    Replayed<strydrunpowersensor> pod(false, false, true);
    pod.connectAs(QStringLiteral("Zwift RunPod"));
    treadmill &values = pod;
    double expected = 0;
    for (const Step &step : steps) {
        clock.at(step.ms);
        RunPodTestAccess::speedPacket(pod, step.packet);
        expected += step.km;
        EXPECT_NEAR(values.currentSpeed().value(), step.kmh > 0 ? step.kmh + 5 : 0, 0.0001) << step.ms << " ms";
        EXPECT_NEAR(pod.totals().distance, expected, 0.0001) << step.ms << " ms";
    }
    EXPECT_GT(expected, 0.04);
}

// The connection is lost and comes back while the runner stands. The first packet after it adds nothing, the second one
// counts again
TEST_F(LogReplayTest, ZwiftRunPodConnectionBackWhileStandingWithTime) {
    settings.qsettings.setValue(QZSettings::power_sensor_as_treadmill, true);
    SimulatedClock clock(true);
    Replayed<strydrunpowersensor> pod(false, false, true);
    pod.connectAs(QStringLiteral("Zwift RunPod"));
    // the time from the connection to the first packet is not a run
    clock.at(30000);
    RunPodTestAccess::speedPacket(pod, "0714035bca0065000000");
    EXPECT_DOUBLE_EQ(pod.totals().distance, 0);
    clock.at(31000);
    RunPodTestAccess::speedPacket(pod, "03000000000065000000");
    RunPodTestAccess::hold(pod, true);
    RunPodTestAccess::hold(pod, false);
    clock.at(91000);
    RunPodTestAccess::speedPacket(pod, "0714035bca0065000000");
    EXPECT_DOUBLE_EQ(pod.totals().distance, 0);
    clock.at(101000);
    RunPodTestAccess::speedPacket(pod, "0714035bca0065000000");
    EXPECT_NEAR(pod.totals().distance, 11.0813 / 360, 0.0001);
}

// Packets missing while the runner moves: that time still counts
TEST_F(LogReplayTest, ZwiftRunPodMissingPacketsWithTime) {
    settings.qsettings.setValue(QZSettings::power_sensor_as_treadmill, true);
    SimulatedClock clock(true);
    Replayed<strydrunpowersensor> pod(false, false, true);
    pod.connectAs(QStringLiteral("Zwift RunPod"));
    RunPodTestAccess::speedPacket(pod, "0714035bca0065000000");
    clock.at(60000);
    RunPodTestAccess::speedPacket(pod, "0714035bca0065000000");
    EXPECT_NEAR(pod.totals().distance, 11.0813 / 60, 0.0001);
}

// A wheel sensor on the belt as the treadmill (Cadence Sensor as Treadmill). The first packet is the one of #4693, the
// belt stands: 183 turns counted before
TEST_F(LogReplayTest, WheelSensorTreadmillWithTime) {
    settings.qsettings.setValue(QZSettings::cadence_sensor_as_treadmill, true);
    settings.qsettings.setValue(QZSettings::cadence_sensor_speed_ratio, 0.1);
    struct Step {
        qint64 ms;
        const char *packet;
        double cadence;
        const char *what;
    };
    const Step steps[] = {
        {0, "01b7000000f2ce", 0, "first packet"},
        {1000, "01b7000000f2ce", 0, "standing"},
        {2000, "01b8000000f2d2", 60, "a turn in 1024 ticks"},
        {3000, "01b9000000f2d6", 60, "the next one"},
        {5500, "01b9000000f2d6", 0, "standing"},
        {43000, "01ba000000f276", 1.5, "a turn after 40 s: 40960 ticks do not fit in 15 bits"},
        {44000, "01bb000000f27a", 60, "moving again"},
        {45000, "0101000000f27e", 60, "the sensor starts from 0 again, the value stays"},
        {46000, "0102000000f282", 60, "and counts on"},
        {116000, "0177000000f29a", 0, "no packets for 70 s, 117 turns: the time of the sensor has only 6 s more"},
        {117000, "0178000000f29e", 60, "counts on"},
        {150000, "0178000000f29e", 0, "standing, the packets go on"},
        {186000, "0178000000f29e", 0, "still standing"},
        {187000, "0179000000f2b6", 0, "a turn after a stand of 70 s: again only 6 s more in the packet"},
        {188000, "017a000000f2ba", 60, "moving again"},
    };
    SimulatedClock clock(true);
    Replayed<strydrunpowersensor> sensor(false, false, true);
    sensor.connectAs(QStringLiteral("CAD-SIM"));
    treadmill &values = sensor;
    for (const Step &step : steps) {
        clock.at(step.ms);
        RunPodTestAccess::turnsPacket(sensor, step.packet);
        EXPECT_NEAR(values.currentCadence().value(), step.cadence, 0.001) << step.what;
        EXPECT_NEAR(values.currentSpeed().value(), step.cadence * 0.1, 0.001) << step.what;
    }
}

// The turns of the wheel are a 32 bit counter: 70000, then 70001
TEST_F(LogReplayTest, WheelSensorTreadmillAbove65535Turns) {
    settings.qsettings.setValue(QZSettings::cadence_sensor_as_treadmill, true);
    Replayed<strydrunpowersensor> sensor(false, false, true);
    sensor.connectAs(QStringLiteral("CAD-SIM"));
    treadmill &values = sensor;
    RunPodTestAccess::turnsPacket(sensor, "01701101000000");
    RunPodTestAccess::turnsPacket(sensor, "01711101000004");
    EXPECT_NEAR(values.currentCadence().value(), 60, 0.001);
}

TEST(QZClockTest, IsTheRealTimeUnlessATestSimulatesIt) {
    const qint64 before = QDateTime::currentMSecsSinceEpoch();
    const qint64 ms = QZClock::currentMSecsSinceEpoch();
    const qint64 local = QZClock::currentDateTime().toMSecsSinceEpoch();
    const QDateTime utc = QZClock::currentDateTimeUtc();
    const qint64 after = QDateTime::currentMSecsSinceEpoch();
    EXPECT_LE(before, ms);
    EXPECT_LE(ms, local);
    EXPECT_LE(local, utc.toMSecsSinceEpoch());
    EXPECT_LE(utc.toMSecsSinceEpoch(), after);
    EXPECT_EQ(utc.timeSpec(), Qt::UTC);
    EXPECT_EQ(QZClock::currentDateTime().timeSpec(), Qt::LocalTime);

    {
        SimulatedClock clock(true);
        QZElapsedTimer timer;
        timer.start();
        const QDateTime start = QZClock::currentDateTime();
        EXPECT_EQ(QZClock::currentDateTimeUtc().timeSpec(), Qt::UTC);
        clock.at(1500);
        EXPECT_EQ(start.msecsTo(QZClock::currentDateTime()), 1500);
        EXPECT_EQ(timer.elapsed(), 1500);
    }
    EXPECT_LT(QZClock::simulatedMs(), 0);
    QZElapsedTimer timer;
    timer.start();
    EXPECT_GE(timer.elapsed(), 0);
    EXPECT_LT(timer.elapsed(), 60000);
}

TEST(DomyosControlTest, ReplaysMotorRepliesWithoutReleasingOnTelemetry) {
    // EL900 capture: 20 + 3 byte resistance command, then a 23 byte reply;
    // the 26 byte status can arrive while either motor is still busy.
    const auto status = QByteArray::fromHex("f0bc000000000000000000000000010001006400000100000114");
    const auto resistance = QByteArray::fromHex("f0bdffffffffffffffff02ffffffffffff0001ffffff9f");
    const auto incline = QByteArray::fromHex("f0f305e8");
    auto accepts = [](DomyosControl::Reply reply, const QByteArray &frame) {
        return reply.matches(frame.constData(), frame.size());
    };
    const DomyosControl::Reply level(0xbd, 2), slope(0xf3, 5);
    EXPECT_FALSE(accepts(level, status));
    EXPECT_FALSE(accepts(level, incline));
    EXPECT_FALSE(accepts(level, resistance.left(20)));
    EXPECT_TRUE(accepts(level, resistance));
    EXPECT_FALSE(accepts(DomyosControl::Reply(0xbd, 3), resistance));
    EXPECT_FALSE(accepts(slope, status));
    EXPECT_FALSE(accepts(slope, resistance));
    EXPECT_FALSE(accepts(slope, QByteArray::fromHex("f0f304e7")));
    EXPECT_FALSE(accepts(slope, QByteArray::fromHex("f0f305e9")));
    EXPECT_TRUE(accepts(slope, incline));
    EXPECT_TRUE(accepts(DomyosControl::Reply(), status));
}

TEST(DomyosControlTest, DirectLevelsAndIdleQueue) {
    EXPECT_EQ(1, DomyosControl::directLevel(0));
    EXPECT_EQ(2, DomyosControl::directLevel(1.5));
    EXPECT_EQ(5, DomyosControl::directLevel(5));
    EXPECT_EQ(15, DomyosControl::directLevel(16));
    EXPECT_TRUE(DomyosControl::allowPeriodicWrite(false, true));
    EXPECT_FALSE(DomyosControl::allowPeriodicWrite(true, true));
    EXPECT_FALSE(DomyosControl::allowPeriodicWrite(false, false));
}
