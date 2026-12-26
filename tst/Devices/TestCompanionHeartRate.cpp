#include <gtest/gtest.h>
#include <QThread>
#include "companionheartrate.h"
#include "devices/treadmill.h"
#include "qzsettings.h"

TEST(CompanionHeartRate, SelectedBleSensorCannotBeOverwrittenByPhone) {
    // Anonymized sequence from the 2026-11-25 Android debug log:
    // the selected BLE belt reports 85 bpm, then the nearby phone reports 92.
    double currentHeart = 85;
    int deliveries = 0;
    auto receive = [&](double hr) { currentHeart = hr; ++deliveries; };
    const QString selected = QStringLiteral("Selected BLE belt");
    dispatchCompanionHeartRate(QStringLiteral("SENDER=PHONE#HR=92#BCAD=87.0#SPD=22.3#"), selected, receive);
    EXPECT_EQ(currentHeart, 85);
    dispatchCompanionHeartRate(QStringLiteral("SENDER=PHONE#HR=0#"), selected, receive);
    EXPECT_EQ(currentHeart, 85);
    EXPECT_EQ(deliveries, 0);
}

TEST(CompanionHeartRate, SelectedSensorWinsEvenBeforeFirstBleReading) {
    double currentHeart = 0;
    dispatchCompanionHeartRate(QStringLiteral("SENDER=PHONE#HR=92#"),
                              QStringLiteral("Selected BLE belt"),
                              [&](double hr) { currentHeart = hr; });
    EXPECT_EQ(currentHeart, 0);
}

TEST(CompanionHeartRate, NoSelectedBeltPreservesCompanionDelivery) {
    for (const QString &beltName : {QZSettings::default_heart_rate_belt_name, QString(), QStringLiteral("Disabled (none)")}) {
        double currentHeart = 0;
        int deliveries = 0;
        auto receive = [&](double hr) { currentHeart = hr; ++deliveries; };
        dispatchCompanionHeartRate(QStringLiteral("SENDER=PHONE#HR=92#BCAD=87.0#"), beltName, receive);
        EXPECT_EQ(currentHeart, 92);
        dispatchCompanionHeartRate(QStringLiteral("SENDER=PHONE#HR=0#"), beltName, receive);
        EXPECT_EQ(currentHeart, 0);
        EXPECT_EQ(deliveries, 2);
        dispatchCompanionHeartRate(QStringLiteral("SENDER=PHONE#BCAD=87.0#"), beltName, receive);
        EXPECT_EQ(deliveries, 2);
    }
}

TEST(CompanionHeartRate, ChangingSelectionTakesEffectOnNextPacket) {
    double currentHeart = 85;
    auto receive = [&](double hr) { currentHeart = hr; };
    const QString packet = QStringLiteral("SENDER=PHONE#HR=92#");
    dispatchCompanionHeartRate(packet, QStringLiteral("Selected BLE belt"), receive);
    EXPECT_EQ(currentHeart, 85);
    dispatchCompanionHeartRate(packet, QZSettings::default_heart_rate_belt_name, receive);
    EXPECT_EQ(currentHeart, 92);
}

// What the companion's values do to the heart rate of the device: a zero, or no message at all, ends only the
// companion's own reading.
namespace {
class CompanionTestTreadmill : public treadmill {
  public:
    void setPacketHeart(double heart) { Heart = heart; } // what a driver does on a packet with a heart rate
    double heart() { return currentHeart().value(); }
    using bluetoothdevice::watchHeartRate; // what a driver calls on a packet without a heart rate on Android
    // homeform::update(), so many milliseconds after now
    void secondTick(qint64 afterMs) { checkCompanionHeartRate(QDateTime::currentMSecsSinceEpoch() + afterMs); }
};
const qint64 silence = bluetoothdevice::COMPANION_HEART_TIMEOUT_MS;
} // namespace

TEST(CompanionHeartRateDevice, ZeroDoesNotClearTheTreadmill) {
    CompanionTestTreadmill device;
    device.setPacketHeart(150);
    device.companionHeartRate(0);
    EXPECT_EQ(device.heart(), 150);
}

TEST(CompanionHeartRateDevice, ValidValueIsUsed) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    EXPECT_EQ(device.heart(), 92);
    device.companionHeartRate(95);
    EXPECT_EQ(device.heart(), 95);
}

TEST(CompanionHeartRateDevice, ZeroEndsItsOwnValue) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    device.companionHeartRate(0);
    EXPECT_EQ(device.heart(), 0);
}

TEST(CompanionHeartRateDevice, SilenceEndsItsOwnValue) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    device.secondTick(silence - 1000);
    EXPECT_EQ(device.heart(), 92);
    device.secondTick(silence);
    EXPECT_EQ(device.heart(), 0);
}

TEST(CompanionHeartRateDevice, NewerTreadmillValueStays) {
    // 92 too: the same number from another source is still a newer value
    for (const double newer : {150.0, 92.0}) {
        CompanionTestTreadmill zero;
        zero.companionHeartRate(92);
        zero.setPacketHeart(newer);
        zero.companionHeartRate(0);
        EXPECT_EQ(zero.heart(), newer);

        CompanionTestTreadmill silent;
        silent.companionHeartRate(92);
        silent.setPacketHeart(newer);
        silent.secondTick(silence);
        EXPECT_EQ(silent.heart(), newer);
    }
}

TEST(CompanionHeartRateDevice, NewerBeltValueStays) {
    // heartRate() is the slot a heart rate belt is connected to
    CompanionTestTreadmill zero;
    zero.companionHeartRate(92);
    zero.heartRate(85);
    zero.companionHeartRate(0);
    EXPECT_EQ(zero.heart(), 85);

    CompanionTestTreadmill silent;
    silent.companionHeartRate(92);
    silent.heartRate(85);
    silent.secondTick(silence);
    EXPECT_EQ(silent.heart(), 85);
}

TEST(CompanionHeartRateDevice, EveryMessageExtendsTheTime) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    const qint64 afterFirst = QDateTime::currentMSecsSinceEpoch();
    QThread::msleep(20);
    device.companionHeartRate(92);
    device.checkCompanionHeartRate(afterFirst + silence);
    EXPECT_EQ(device.heart(), 92);
}

TEST(CompanionHeartRateDevice, ZeroEndsItsOwnValueAfterTheTreadmill) {
    CompanionTestTreadmill device;
    device.setPacketHeart(150);
    device.companionHeartRate(92);
    EXPECT_EQ(device.heart(), 92);
    device.companionHeartRate(0);
    EXPECT_EQ(device.heart(), 0);
}

TEST(CompanionHeartRateDevice, PhoneWithoutAWatchKeepsTheCompanion) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    for (int packet = 0; packet < 4; ++packet) {
        device.watchHeartRate(0);
        EXPECT_EQ(device.heart(), 92);
    }
    // and it still ends
    device.secondTick(silence);
    EXPECT_EQ(device.heart(), 0);
}

TEST(CompanionHeartRateDevice, WatchOfThePhoneIsUsed) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    device.watchHeartRate(110);
    EXPECT_EQ(device.heart(), 110);
    device.companionHeartRate(0);
    EXPECT_EQ(device.heart(), 110);
    device.watchHeartRate(0);
    EXPECT_EQ(device.heart(), 0);
}

TEST(CompanionHeartRateDevice, WatchZeroStillEndsAnOldTreadmillValue) {
    CompanionTestTreadmill alone;
    alone.setPacketHeart(150);
    alone.watchHeartRate(0);
    EXPECT_EQ(alone.heart(), 0);

    CompanionTestTreadmill afterCompanion;
    afterCompanion.companionHeartRate(92);
    afterCompanion.setPacketHeart(150);
    afterCompanion.watchHeartRate(0);
    EXPECT_EQ(afterCompanion.heart(), 0);
}

TEST(CompanionHeartRateDevice, WorksAgainAfterSilence) {
    CompanionTestTreadmill device;
    device.companionHeartRate(92);
    device.secondTick(silence);
    device.companionHeartRate(97);
    EXPECT_EQ(device.heart(), 97);
    device.secondTick(0);
    EXPECT_EQ(device.heart(), 97);
}
