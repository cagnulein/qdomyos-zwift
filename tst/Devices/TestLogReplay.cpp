#include <gtest/gtest.h>

#include <QFile>
#include <QMap>
#include <QMetaObject>

#include "Tools/testsettings.h"
#include "devices/domyosbike/domyosbike.h"
#include "devices/fitshowtreadmill/fitshowtreadmill.h"

// The packets of real machines, taken from the debug logs of the issues with tools/log_to_replay.py, go through the
// real drivers. The expected numbers are the ones QZ printed for the same packets when the log was recorded (for FitShow
// see fitshow_numbers() in the script): a change of a driver that gives a console other numbers fails here.
//
// The CSV has the milliseconds from the first packet, the characteristic, the packet and the numbers, no names,
// addresses, dates or user ids. The drivers use the real clock and get the packets one after the other here, so the
// time and the characteristic are kept for later tests and not used yet.

namespace {
struct Row {
    int line;
    QByteArray ms;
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
        row.ms = fields.at(0);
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
};

class LogReplayTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("LogReplay")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
    }
    void TearDown() override { settings.deactivate(); }

    template <class Driver, class Values>
    void replay(Replayed<Driver> &device, const QString &name, int packets, Values values) {
        const QList<Row> rows = readRows(name);
        ASSERT_EQ(rows.size(), packets);
        for (const Row &row : rows) {
            ASSERT_FALSE(row.expected.isEmpty());
            ASSERT_TRUE(device.receive(row.packet));
            const QMap<QString, double> actual = values();
            for (auto it = row.expected.constBegin(); it != row.expected.constEnd(); ++it) {
                ASSERT_TRUE(actual.contains(it.key())) << qPrintable(it.key());
                EXPECT_NEAR(actual.value(it.key()), it.value(), 0.0001)
                    << qPrintable(it.key()) << ", " << qPrintable(name) << " line " << row.line << ", "
                    << row.ms.constData() << " ms, " << row.packet.toHex(' ').constData();
            }
        }
    }

    void replayDomyosBike(const QString &name, int packets) {
        Replayed<domyosbike> device;
        device.connectAs(QStringLiteral("Domyos-Bike"));
        bike &values = device;
        replay(device, name, packets, [&values]() {
            return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                         {QStringLiteral("cadence"), values.currentCadence().value()},
                                         {QStringLiteral("resistance"), values.currentResistance().value()},
                                         {QStringLiteral("watts"), double(values.watts())}};
        });
    }

    void replayFitShowTreadmill(const QString &name, int packets) {
        Replayed<fitshowtreadmill> device;
        device.connectAs(QStringLiteral("FitShow"));
        treadmill &values = device;
        replay(device, name, packets, [&values]() {
            return QMap<QString, double>{{QStringLiteral("speed"), values.currentSpeed().value()},
                                         {QStringLiteral("inclination"), values.currentInclination().value()},
                                         {QStringLiteral("steps"), values.currentStepCount().value()}};
        });
    }
};
} // namespace

// #4717
TEST_F(LogReplayTest, DomyosBikeEB900B) { replayDomyosBike(QStringLiteral("domyos-eb900b.csv"), 684); }

// #4524
TEST_F(LogReplayTest, FitShowTunturiT80) { replayFitShowTreadmill(QStringLiteral("fitshow-tunturi-t80.csv"), 1177); }

// #4808: a decline, -5 %. The first packets of this console have 82 % and are not in the file
TEST_F(LogReplayTest, FitShowTrinfitT15) { replayFitShowTreadmill(QStringLiteral("fitshow-trinfit-t15.csv"), 285); }

// #1214
TEST_F(LogReplayTest, FitShowWinfita) { replayFitShowTreadmill(QStringLiteral("fitshow-winfita.csv"), 267); }
