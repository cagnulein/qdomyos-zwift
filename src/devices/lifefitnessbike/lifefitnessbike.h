#ifndef LIFEFITNESSBIKE_H
#define LIFEFITNESSBIKE_H

#include "devices/bike.h"
#include <QBluetoothDeviceInfo>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QElapsedTimer>
#include <QQueue>
#include <QTimer>

// Discover SE3/SE3HD guest-mode telemetry. No FTMS control point is required.
class lifefitnessbike : public bike {
  public:
    struct IndoorBikeData {
        bool valid = false;
        bool hasSpeed = false, hasCadence = false, hasPower = false;
        bool hasDistance = false, hasResistance = false, hasEnergy = false, hasHeart = false;
        double speed = 0, cadence = 0, distanceKm = 0, resistance = 0;
        int power = 0, energy = 0, heart = 0;
    };

    // Require a write acknowledgement and the expected state (notification or
    // explicit read after an acknowledged write). Events may arrive in either order.
    struct LoginExchange {
        QByteArray expected;
        bool acknowledged = false, notified = false, readAttempted = false, readPending = false;
        bool startIdleSeen = false, earlyRecoveryArmed = false;
        void begin(const QByteArray &state) {
            expected = state;
            acknowledged = notified = readAttempted = readPending = false;
            startIdleSeen = earlyRecoveryArmed = false;
        }
        void acknowledge() { acknowledged = true; }
        void observe(const QByteArray &state) {
            if (state == expected) notified = true;
            if (expected == QByteArray::fromHex("07") && state == QByteArray::fromHex("0400"))
                startIdleSeen = true;
        }
        // 04 00 is not a proven rejection; allow a brief grace period for 07.
        // Never shorten the deadline while an ATT write/read is outstanding.
        bool armEarlyRecovery() {
            if (!startIdleSeen || !acknowledged || notified || readPending || earlyRecoveryArmed)
                return false;
            earlyRecoveryArmed = true;
            return true;
        }
        bool complete() const { return acknowledged && notified && !readPending; }
        bool beginRecoveryRead(bool readable) {
            if (!readable || !acknowledged || notified || readAttempted)
                return false;
            readAttempted = readPending = true;
            return true;
        }
        void finishRecoveryRead(const QByteArray &state) {
            if (!readPending) return;
            readPending = false;
            observe(state);
        }
    };

    // Never replay an outstanding ATT write. Each retry starts on a fresh link.
    struct LoginAttempts {
        int count = 0;
        bool canStart() const { return count < 3; }
        int startDelayMs() const { return count == 0 ? 500 : count == 1 ? 1500 : 3000; }
        int reconnectDelayMs() const { return canStart() ? 1000 : 10000; }
        bool begin() {
            if (!canStart()) return false;
            ++count;
            return true;
        }
        void reset() { count = 0; }
    };

    explicit lifefitnessbike(bool noHeartService);
    static bool matchesDeviceName(const QString &name, bool enabled);
    enum class DiscoveryAction { NoMatch, KeepCurrent, CreateBike };
    static DiscoveryAction discoveryAction(const QString &name, bool enabled, bool bikeSelected, bool treadmillSelected) {
        if (!matchesDeviceName(name, enabled || bikeSelected))
            return DiscoveryAction::NoMatch;
        return bikeSelected || treadmillSelected ? DiscoveryAction::KeepCurrent : DiscoveryAction::CreateBike;
    }
    static IndoorBikeData parseIndoorBikeData(const QByteArray &packet);
    static QList<QPair<QBluetoothUuid, QByteArray>> guestProfileWrites();
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
    bool connected() override;
    uint16_t watts() override;
    bool inclinationAvailableByHardware() override { return false; }
    bool inclinationAvailableBySoftware() override { return false; }
    bool ergModeSupportedAvailableBySoftware() override { return false; }
    bool applyGearModifier() const override { return false; }
    bool replayResistanceOnGearChange() const override { return false; }
    void changeResistance(resistance_t) override {}
    void changeResistanceFromApp(resistance_t) override {}
    void changePower(int32_t) override {}
    void changeInclination(double, double) override {}

  private:
    friend class LifeFitnessSE3HDHeartTest;
    enum class Phase { Idle, Discovering, StateSubscription, StartDelay, Start, Profile, ProfileDelay, Finish, DataSubscription, Ready, Failed };
    struct Subscription { QLowEnergyService *service; QLowEnergyDescriptor descriptor; };
    struct Write { QLowEnergyService *service; QLowEnergyCharacteristic characteristic; QByteArray value; };
    void discover();
    void checkServices();
    void clearServices();
    void fail(const char *reason);
    void operationTimedOut();
    void subscribeNext();
    bool queueSubscription(QLowEnergyService *service, const QBluetoothUuid &uuid, bool required);
    void writeNext();
    void sendCommand(char command, const QByteArray &expected, Phase nextPhase);
    void advanceExchange();
    void maybeArmEarlyRecovery();
    void onNotification(const QLowEnergyCharacteristic &characteristic, const QByteArray &value);
    void receiveData(const QByteArray &value);
    void update();
    void ready();

    Phase phase = Phase::Idle;
    bool noHeartService;
    QLowEnergyService *ftms = nullptr, *login = nullptr, *profile = nullptr;
    QList<QLowEnergyService *> services;
    QQueue<Subscription> subscriptions;
    QQueue<Write> writes;
    LoginExchange exchange;
    LoginAttempts loginAttempts;
    QTimer operationTimer, reconnectTimer, refresh;
    QElapsedTimer lastData, lastSpeedSample;
    bool bikeHeartActive = false;
    quint64 bikeHeartSequence = 0;
    bool reportedDistance = false;
    bool reportedEnergy = false;
    double crankFraction = 0;
};

#endif
