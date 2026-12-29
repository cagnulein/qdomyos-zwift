#ifndef ZWIFTWORKOUTTESTSUITE_H
#define ZWIFTWORKOUTTESTSUITE_H

#include "gtest/gtest.h"

class ZwiftWorkoutTestSuite: public testing::Test {

public:
    void test_intervalsTextIncline();
    void test_xmlWorkoutFileParsesPercentIncline();
    void test_xmlWorkoutFileParsesNegativeIncline();
    void test_xmlWorkoutFileParsesDirectSpeed();
    void test_simpleWorkoutStepFormatParsesSpeedAndIncline();
    void test_xmlExtensionWorkoutFileUsesZwiftParser();
    void test_textEventsOfARampGoToTheirSecond();
    void test_textEventsOfAnIntervalSetGoToTheirInterval();
    void test_textEventsStayOnASingleRow();
    void test_intervalsKeepTheCadenceOfEachPart();
};

TEST_F(ZwiftWorkoutTestSuite, XmlWorkoutFileParsesPercentIncline) {
    this->test_xmlWorkoutFileParsesPercentIncline();
}

TEST_F(ZwiftWorkoutTestSuite, XmlWorkoutFileParsesNegativeIncline) {
    this->test_xmlWorkoutFileParsesNegativeIncline();
}

TEST_F(ZwiftWorkoutTestSuite, XmlWorkoutFileParsesDirectSpeed) {
    this->test_xmlWorkoutFileParsesDirectSpeed();
}

TEST_F(ZwiftWorkoutTestSuite, SimpleWorkoutStepFormatParsesSpeedAndIncline) {
    this->test_simpleWorkoutStepFormatParsesSpeedAndIncline();
}

TEST_F(ZwiftWorkoutTestSuite, XmlExtensionWorkoutFileUsesZwiftParser) {
    this->test_xmlExtensionWorkoutFileUsesZwiftParser();
}

TEST_F(ZwiftWorkoutTestSuite, IntervalsTextIncline) {
    this->test_intervalsTextIncline();
}

TEST_F(ZwiftWorkoutTestSuite, TextEventsOfARampGoToTheirSecond) {
    this->test_textEventsOfARampGoToTheirSecond();
}

TEST_F(ZwiftWorkoutTestSuite, TextEventsOfAnIntervalSetGoToTheirInterval) {
    this->test_textEventsOfAnIntervalSetGoToTheirInterval();
}

TEST_F(ZwiftWorkoutTestSuite, TextEventsStayOnASingleRow) {
    this->test_textEventsStayOnASingleRow();
}

TEST_F(ZwiftWorkoutTestSuite, IntervalsKeepTheCadenceOfEachPart) {
    this->test_intervalsKeepTheCadenceOfEachPart();
}

#endif // ZWIFTWORKOUTTESTSUITE_H
