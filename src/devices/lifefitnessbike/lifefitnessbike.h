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

    // Both the write acknowledgement and the matching state notification are
    // required. CoreBluetooth may deliver them in either order.
    struct LoginExchange {
        QByteArray expected;
        bool acknowledged = false, notified = false;
        void begin(const QByteArray &state) { expected = state; acknowledged = notified = false; }
        void acknowledge() { acknowledged = true; }
        void observe(const QByteArray &state) { if (state == expected) notified = true; }
        bool complete() const { return acknowledged && notified; }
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
    enum class Phase { Idle, Discovering, StateSubscription, Start, Profile, Finish, DataSubscription, Ready, Failed };
    struct Subscription { QLowEnergyService *service; QLowEnergyDescriptor descriptor; };
    struct Write { QLowEnergyService *service; QLowEnergyCharacteristic characteristic; QByteArray value; };
    void discover();
    void checkServices();
    void clearServices();
    void fail(const char *reason);
    void subscribeNext();
    bool queueSubscription(QLowEnergyService *service, const QBluetoothUuid &uuid, bool required);
    void writeNext();
    void sendCommand(char command, const QByteArray &expected, Phase nextPhase);
    void advanceExchange();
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
    QTimer operationTimer, refresh;
    QElapsedTimer lastData, lastSpeedSample;
    bool reportedDistance = false;
    bool reportedEnergy = false;
    double crankFraction = 0;
};

#endif
