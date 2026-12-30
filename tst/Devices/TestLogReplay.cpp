#include <gtest/gtest.h>

#include <QFile>
#include <QMap>
#include <QMetaObject>

#include "Tools/testsettings.h"
#include "devices/domyosbike/domyosbike.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "qzclock.h"

// The packets of real machines, taken from the debug logs of the issues with tools/log_to_replay.py, go through the
// real drivers. The expected numbers are the ones QZ printed for the same packets when the log was recorded (for FitShow
// see fitshow_numbers() in the script): a change of a driver that gives a console other numbers fails here.
//
// The CSV has the milliseconds from the first packet, the characteristic, the packet and the numbers, no names,
// addresses, dates or user ids. The characteristic is kept for later tests and not used yet.
//
// Each log can be played in two ways:
// - IMMEDIATE: the packets one after the other, with the real clock. Checks the numbers of each packet.
// - RECORDED: also with the intervals of the log. The clock is simulated, so nothing waits. Checks what the driver adds
//   up with the time too: distance, calories, elapsed time.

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
    bool receive(const QByteArray &packet) {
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
