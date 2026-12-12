#include <gtest/gtest.h>
#include "devices/bike.h"
#include "devices/elliptical.h"
#include "devices/rower.h"
#include "devices/treadmill.h"

namespace {
template <typename Device> class HeartZoneDevice : public Device {
  public:
    void receiveHeartRate() { this->Heart.setValue(130); }
};

template <typename Device> void checkHeartZoneCounters() {
    HeartZoneDevice<Device> device;
    device.setPaused(false);
    device.receiveHeartRate();
    for (int i = 0; i < device.maxHeartZone(); ++i) {
        device.setHeartZone(i + 1);
        device.setHeartZone(i + 1);
    }

    device.setLap();
    device.setPaused(true);
    device.setHeartZone(1);
    device.setPaused(false);
    for (int i = 0; i < device.maxHeartZone(); ++i)
        ASSERT_EQ(2u, device.secondsForHeartZone(i));

    device.clearStats();
    EXPECT_DOUBLE_EQ(130, device.currentHeart().value());
    for (int i = 0; i < device.maxHeartZone(); ++i) {
        EXPECT_EQ(0u, device.secondsForHeartZone(i));
        // Catch an offset-only reset when setHeartZone increments value() again.
        device.setHeartZone(i + 1);
        EXPECT_EQ(1u, device.secondsForHeartZone(i));
    }
}
} // namespace

TEST(HeartZoneCounters, BaseDeviceRestart) { checkHeartZoneCounters<bluetoothdevice>(); }
TEST(HeartZoneCounters, BikeRestart) { checkHeartZoneCounters<bike>(); }
TEST(HeartZoneCounters, TreadmillRestart) { checkHeartZoneCounters<treadmill>(); }
TEST(HeartZoneCounters, RowerRestart) { checkHeartZoneCounters<rower>(); }
TEST(HeartZoneCounters, EllipticalRestart) { checkHeartZoneCounters<elliptical>(); }
