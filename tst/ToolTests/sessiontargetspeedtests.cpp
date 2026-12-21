#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/bike.h"
#include "devices/elliptical.h"
#include "devices/rower.h"
#include "devices/treadmill.h"
#include "homeform.h"
#include "qzsettings.h"

// The session is saved as a training program after Stop, and the speed of a program is in km/h. The target speed
// of the session came from the T.Speed tile, so with miles a 10 km/h run was saved as 6.2.

namespace {

class SessionTargetSpeedTest : public ::testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("SessionTargetSpeed")};

    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::miles_unit, true);
        settings.qsettings.sync();
    }
    void TearDown() override { settings.qsettings.clear(); }

    // the target the session records after the device was asked for this speed
    template <class Device> static double recorded(double kmh) {
        Device device;
        device.changeSpeed(kmh);
        return homeform::targetSpeedKmh(&device);
    }
};

} // namespace

TEST_F(SessionTargetSpeedTest, StaysInKmhWithMiles) {
    EXPECT_DOUBLE_EQ(10.0, recorded<treadmill>(10.0));
    EXPECT_DOUBLE_EQ(10.0, recorded<rower>(10.0));
    EXPECT_DOUBLE_EQ(10.0, recorded<elliptical>(10.0));
}

TEST_F(SessionTargetSpeedTest, IsNotRoundedAsTheTile) {
    // 6 mph
    EXPECT_DOUBLE_EQ(9.656, recorded<treadmill>(9.656));
}

TEST_F(SessionTargetSpeedTest, NoTargetIsZero) {
    treadmill notAskedYet;
    EXPECT_DOUBLE_EQ(0.0, homeform::targetSpeedKmh(&notAskedYet));
    bike noTargetSpeed;
    EXPECT_DOUBLE_EQ(0.0, homeform::targetSpeedKmh(&noTargetSpeed));
}
