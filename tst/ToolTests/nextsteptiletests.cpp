#include <gtest/gtest.h>

#include "homeform.h"

// The Next Rows tile: the next step of the training program (homeform::nextStepTile)

namespace {

const double ftp = 200.0;

QString line(const QString &first, const QString &second) {
    return first + QLatin1Char(' ') + QChar(0x00B7) + QLatin1Char(' ') + second;
}

trainrow timed(int minutes, int seconds, int hours = 0) {
    trainrow row;
    row.duration = QTime(hours, minutes, seconds);
    return row;
}

void expectTile(const homeform::NextStepTile &tile, const QString &value, const QString &secondLine,
                const QString &text) {
    EXPECT_EQ(value, tile.value);
    EXPECT_EQ(secondLine, tile.secondLine);
    EXPECT_EQ(text, tile.text);
}

} // namespace

TEST(NextStepTile, NoNextStepShowsADash) {
    const QString dash = QString(QChar(0x2013));
    expectTile(homeform::nextStepTile(trainrow(), trainrow(), ftp, false), dash, QString(), dash);
}

TEST(NextStepTile, SpeedAndInclineFollowTheUnitOfTheApp) {
    trainrow row = timed(0, 40);
    row.speed = 10.0;
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), QStringLiteral("10.0"),
               line(QStringLiteral("km/h"), QStringLiteral("00:40")), QStringLiteral("10.0 km/h"));

    row.inclination = 1.0;
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), line(QStringLiteral("10.0"), QStringLiteral("1.0%")),
               line(QStringLiteral("km/h, incline"), QStringLiteral("00:40")),
               line(QStringLiteral("10.0 km/h"), QStringLiteral("1.0%")));
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, true), line(QStringLiteral("6.2"), QStringLiteral("1.0%")),
               line(QStringLiteral("mph, incline"), QStringLiteral("00:40")),
               line(QStringLiteral("6.2 mph"), QStringLiteral("1.0%")));

    row.speed = -1;
    row.inclination = 0.0;
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), QStringLiteral("0.0%"),
               line(QStringLiteral("Inclination"), QStringLiteral("00:40")), QStringLiteral("Inclination 0.0%"));
}

TEST(NextStepTile, EndOfTheStep) {
    trainrow row = timed(0, 0);
    row.resistance = 12;
    row.distance = 1.5;
    EXPECT_EQ(line(QStringLiteral("Resistance"), QStringLiteral("1.50 km")),
              homeform::nextStepTile(row, trainrow(), ftp, false).secondLine);
    EXPECT_EQ(line(QStringLiteral("Resistance"), QStringLiteral("0.93 mi")),
              homeform::nextStepTile(row, trainrow(), ftp, true).secondLine);

    row.distance = -1;
    row.waitForLap = true;
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), QStringLiteral("12"),
               line(QStringLiteral("Resistance"), QStringLiteral("Lap")), QStringLiteral("Res. 12"));

    row.waitForLap = false;
    row.HRabove = 140;
    EXPECT_EQ(line(QStringLiteral("Resistance"), QStringLiteral(">140 bpm")),
              homeform::nextStepTile(row, trainrow(), ftp, false).secondLine);
    row.HRabove = -1;
    row.HRbelow = 120;
    EXPECT_EQ(line(QStringLiteral("Resistance"), QStringLiteral("<120 bpm")),
              homeform::nextStepTile(row, trainrow(), ftp, false).secondLine);

    // the hours are not cut off
    row = timed(30, 0, 1);
    row.resistance = 12;
    EXPECT_EQ(line(QStringLiteral("Resistance"), QStringLiteral("1:30:00")),
              homeform::nextStepTile(row, trainrow(), ftp, false).secondLine);
}

TEST(NextStepTile, HeartRateAndPelotonResistance) {
    trainrow row = timed(5, 0);
    row.zoneHR = 3;
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), QStringLiteral("3"),
               line(QStringLiteral("HR Zone"), QStringLiteral("05:00")), QStringLiteral("HR Zone 3"));

    row.zoneHR = -1;
    row.HRmin = 120;
    row.HRmax = 139;
    const QString range = QStringLiteral("120") + QChar(0x2013) + QStringLiteral("139");
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), range,
               line(QStringLiteral("bpm"), QStringLiteral("05:00")), range + QStringLiteral(" bpm"));

    row.requested_peloton_resistance = 35;
    expectTile(homeform::nextStepTile(row, trainrow(), ftp, false), QStringLiteral("35"),
               line(QStringLiteral("Peloton"), QStringLiteral("05:00")), QStringLiteral("Peloton 35"));
}

TEST(NextStepTile, PowerShowsTheStepAfterItToo) {
    trainrow row = timed(1, 0);
    row.power = 130; // 65% of FTP
    trainrow following = timed(0, 30);
    following.power = 200;
    expectTile(homeform::nextStepTile(row, following, ftp, false), QStringLiteral("Z2 01:00"),
               line(QStringLiteral("Zone 4"), QStringLiteral("00:30")),
               line(QStringLiteral("Zone 2"), QStringLiteral("01:00")));

    // every kind of step after it, not only resistance and power
    following.power = -1;
    following.zoneHR = 2;
    EXPECT_EQ(line(QStringLiteral("HR Zone 2"), QStringLiteral("00:30")),
              homeform::nextStepTile(row, following, ftp, false).secondLine);
    EXPECT_EQ(QString(QChar(0x2013)), homeform::nextStepTile(row, trainrow(), ftp, false).secondLine);
}

TEST(NextStepTile, PowerZoneLimits) {
    const int power[] = {111, 112, 151, 152, 181, 182, 211, 212, 241, 242, 301, 302};
    const int zone[] = {1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7};
    for (int i = 0; i < 12; i++) {
        trainrow row = timed(1, 0);
        row.power = power[i];
        EXPECT_EQ(QStringLiteral("Z%1 01:00").arg(zone[i]), homeform::nextStepTile(row, trainrow(), ftp, false).value)
            << power[i];
    }
}

TEST(NextStepTile, StepWithoutATargetShowsItsEnd) {
    const QString end = QStringLiteral("05:00");
    expectTile(homeform::nextStepTile(timed(5, 0), trainrow(), ftp, false), end, QString(), end);
}
