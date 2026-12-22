#include <gtest/gtest.h>

#include "sessionline.h"

namespace {

// n seconds of a workout, every metric of second i being its own number plus i
QList<SessionLine> session(int n) {
    QList<SessionLine> lines;
    for (int i = 0; i < n; i++) {
        SessionLine line;
        line.watt = 100 + i;
        line.heart = 120 + i;
        line.cadence = 80 + i;
        line.speed = 25.5 + i;
        line.inclination = -2 + i;
        line.resistance = 10 + i;
        line.peloton_resistance = 30 + i;
        line.target_watt = 150 + i;
        line.target_cadence = 90 + i;
        line.target_speed = 12.5 + i;
        line.target_inclination = 1.5 + i;
        line.target_resistance = 15 + i;
        lines.append(line);
    }
    return lines;
}

QList<double> history(const QList<SessionLine> &lines, const char *metric, int seconds) {
    return SessionLine::history(lines, QString::fromLatin1(metric), seconds);
}

} // namespace

TEST(SessionHistoryTest, EveryMetricReadsItsOwnField) {
    const QList<SessionLine> lines = session(2);
    EXPECT_EQ(history(lines, "watt", 2), (QList<double>{100, 101}));
    EXPECT_EQ(history(lines, "heart", 2), (QList<double>{120, 121}));
    EXPECT_EQ(history(lines, "cadence", 2), (QList<double>{80, 81}));
    EXPECT_EQ(history(lines, "speed", 2), (QList<double>{25.5, 26.5}));
    EXPECT_EQ(history(lines, "inclination", 2), (QList<double>{-2, -1}));
    EXPECT_EQ(history(lines, "resistance", 2), (QList<double>{10, 11}));
    EXPECT_EQ(history(lines, "peloton_resistance", 2), (QList<double>{30, 31}));
    EXPECT_EQ(history(lines, "target_watt", 2), (QList<double>{150, 151}));
    EXPECT_EQ(history(lines, "target_cadence", 2), (QList<double>{90, 91}));
    EXPECT_EQ(history(lines, "target_speed", 2), (QList<double>{12.5, 13.5}));
    EXPECT_EQ(history(lines, "target_inclination", 2), (QList<double>{1.5, 2.5}));
    EXPECT_EQ(history(lines, "target_resistance", 2), (QList<double>{15, 16}));
}

TEST(SessionHistoryTest, TakesTheLastSecondsOldestFirst) {
    EXPECT_EQ(history(session(5), "watt", 3), (QList<double>{102, 103, 104}));
}

TEST(SessionHistoryTest, MilesConvertSpeedAlone) {
    const QList<SessionLine> lines = session(1);
    const auto miles = [&lines](const char *metric) {
        return SessionLine::history(lines, QString::fromLatin1(metric), 1, true);
    };
    EXPECT_DOUBLE_EQ(miles("speed").value(0), 25.5 * 0.621371);
    // stored in mph already
    EXPECT_EQ(miles("target_speed"), (QList<double>{12.5}));
    EXPECT_EQ(miles("watt"), (QList<double>{100}));
}

TEST(SessionHistoryTest, ShortSessionGivesWhatThereIs) {
    EXPECT_EQ(history(session(2), "watt", 600), (QList<double>{100, 101}));
}

TEST(SessionHistoryTest, NothingToShow) {
    EXPECT_TRUE(history(QList<SessionLine>(), "watt", 600).isEmpty());
    EXPECT_TRUE(history(session(3), "watt", 0).isEmpty());
    EXPECT_TRUE(history(session(3), "watt", -1).isEmpty());
    EXPECT_TRUE(history(session(3), "pace", 3).isEmpty());
}
