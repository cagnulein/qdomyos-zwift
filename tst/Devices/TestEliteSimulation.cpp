#include <gtest/gtest.h>

#include "devices/stagesbike/stagesbike.h"

// The Elite simulation command as stagesbike::update() sends it: 02, the grade (little endian, 0.01% from -200%),
// then crr, wind resistance, wind and drafting.
static QByteArray frame(double grade) { return stagesbike::setSimulationMode(grade, 0.005, 0.5, 0.0, 1.0); }

static int gradeField(double grade) {
    const QByteArray f = frame(grade);
    return static_cast<quint8>(f.at(1)) | (static_cast<quint8>(f.at(2)) << 8);
}

TEST(EliteSimulation, WholeFrame) {
    EXPECT_EQ(frame(0).toHex(), QByteArray("02204e64327f64"));
    EXPECT_EQ(frame(1).toHex(), QByteArray("02844e64327f64"));
}

TEST(EliteSimulation, GradeIsInPercent) {
    EXPECT_EQ(gradeField(0), 20000);
    EXPECT_EQ(gradeField(0.2), 20020);
    EXPECT_EQ(gradeField(1), 20100);
    EXPECT_EQ(gradeField(5), 20500);
    EXPECT_EQ(gradeField(-1.09), 19891);
    EXPECT_EQ(gradeField(-5), 19500);
}

// From the log of an Elite trainer: -2.01% went out as 65437, a 454% climb
TEST(EliteSimulation, DescentStaysBelowFlat) {
    EXPECT_EQ(gradeField(-2.01), 19799);
    EXPECT_LT(gradeField(-20), gradeField(-2.01));
}

TEST(EliteSimulation, GradeDoesNotWrapAround) {
    EXPECT_EQ(gradeField(250), 45000);
    EXPECT_EQ(gradeField(1000), 45000);
    EXPECT_EQ(gradeField(-200), 0);
    EXPECT_EQ(gradeField(-1000), 0);
}
