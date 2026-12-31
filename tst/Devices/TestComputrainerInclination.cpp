#include <gtest/gtest.h>

#include <QMetaObject>
#include <memory>

#include "Tools/testsettings.h"
#include "devices/computrainerbike/computrainerbike.h"

// The CompuTrainer telemetry has no inclination: update() used to copy an uninitialized variable to the metric
// every 50 ms, over the value set by the app, by the training program or by the inclination buttons.

namespace {
class ComputrainerInclinationTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("ComputrainerInclination")};
    std::unique_ptr<computrainerbike> device;

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        // the serial thread ends by itself when the port can't be opened
        settings.qsettings.setValue(QZSettings::computrainer_serialport, QStringLiteral("qz-test-no-such-port"));
        settings.qsettings.sync();
        device.reset(new computrainerbike(false, false, 4, 1.0));
        update(); // the first call only ends the initialization
    }

    void update() { ASSERT_TRUE(QMetaObject::invokeMethod(device.get(), "update", Qt::DirectConnection)); }
};
} // namespace

TEST_F(ComputrainerInclinationTest, IsZeroBeforeAnyRequest) {
    update();
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 0);
}

TEST_F(ComputrainerInclinationTest, UpdateKeepsTheValueSetFromOutside) {
    device->setInclination(4.5); // what the app and the training program do
    update();
    update();
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 4.5);
}

TEST_F(ComputrainerInclinationTest, RequestedInclinationIsShown) {
    device->changeInclination(3, 3);
    update();
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 3);
    update();
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 3);
}

TEST_F(ComputrainerInclinationTest, ResistanceRequestDoesNotChangeTheInclination) {
    device->setInclination(2);
    device->changeResistance(10); // sent to the trainer as a gradient, but it isn't the inclination of the road
    update();
    EXPECT_DOUBLE_EQ(device->currentInclination().value(), 2);
}
