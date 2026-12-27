#ifndef TESTSETTINGSTESTSUITE_H
#define TESTSETTINGSTESTSUITE_H

#include "gtest/gtest.h"

class TestSettingsTestSuite: public testing::Test {

public:
    TestSettingsTestSuite();

    // Sets up the test fixture.
    //void SetUp() override;

    // Tears down the test fixture.
    // void TearDown() override;

    /**
     * @brief Test the overall functionality of a TestSetting object
     */
    void test_testSettings();

    /**
     * @brief Test that the destructor restores the original state of the QCoreApplication
     */
    void test_destructor();

    /**
     * @brief Test that translated switch labels can wrap without breaking the settings layout
     */
    void test_longTranslatedSwitchLabelsWrap();

    /**
     * @brief Test that a screen reader's press (VoiceOver's double tap) clicks a UiButton only while enabled and visible
     */
    void test_uiButtonScreenReaderPress();

    /**
     * @brief Test the edits of a text field that Voice Access asks for on Android (accessibletextedit.h)
     */
    void test_accessibleTextEdit();
};

TEST_F(TestSettingsTestSuite, TestTestSettings) {
    this->test_testSettings();
}

TEST_F(TestSettingsTestSuite, TestDestructor) {
    this->test_destructor();
}

TEST_F(TestSettingsTestSuite, TestLongTranslatedSwitchLabelsWrap) {
    this->test_longTranslatedSwitchLabelsWrap();
}

TEST_F(TestSettingsTestSuite, TestUiButtonScreenReaderPress) {
    this->test_uiButtonScreenReaderPress();
}

TEST_F(TestSettingsTestSuite, TestAccessibleTextEdit) {
    this->test_accessibleTextEdit();
}

#endif // TESTSETTINGSTESTSUITE_H
