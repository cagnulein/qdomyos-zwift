#ifndef FITSHOWROWER_H
#define FITSHOWROWER_H

#include "devices/rower.h"

#include <QBluetoothDeviceInfo>
#include <QDateTime>
#include <QElapsedTimer>
#include <QLowEnergyCharacteristic>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QTimer>

class QSettings;

class fitshowrower : public rower {
    Q_OBJECT

  public:
    struct Packet {
        bool valid = false;
        quint8 command = 0;
        quint8 subcommand = 0;
        quint8 status = 0;
        quint16 elapsedSeconds = 0;
        quint32 distanceMeters = 0;
        double calories = 0;
        quint16 strokeCount = 0;
        quint16 cadence = 0;
        double power = 0;
        quint8 heartRate = 0;
        quint8 maxResistance = 0;
        quint8 maxIncline = 0;
    };

    // Track hardware deltas separately from QZ's session-relative metric offset.
    struct DistanceTracker {
        qint64 previousMeters = -1;
        qint64 changeMs = -1;
        qint64 validUntilMs = -1;
        double kmh = 0;
        void resetSpeed() { changeMs = -1; validUntilMs = -1; kmh = 0; }
        void reconnect() { previousMeters = -1; resetSpeed(); }
        double speed(qint64 now) const { return now <= validUntilMs ? kmh : 0; }
        quint32 update(quint32 meters, qint64 now, bool active) {
            const qint64 old = previousMeters;
            previousMeters = meters;
            if (old < 0 || meters < old || !active) {
                resetSpeed();
                if (active) changeMs = now;
                return 0;
            }
            if (changeMs < 0) changeMs = now;
            if (meters == old) return 0;
            const quint32 delta = quint32(meters - old);
            const qint64 interval = now - changeMs;
            if (interval > 0) {
                const double estimate = delta * 3600.0 / interval;
                // Reject implausibly short intervals and stale samples, including counter jumps.
                if (estimate <= 30.0 && interval <= 30000) {
                    kmh = speed(now) > 0 ? 0.5 * kmh + 0.5 * estimate : estimate;
                    validUntilMs = now + qBound(qint64(3000), interval * 2, qint64(20000));
                } else {
                    kmh = 0;
                    validUntilMs = -1;
                }
            }
            changeMs = now;
            return delta;
        }
    };

    // Some FitShow rowers can report status=0 while their cumulative stroke count increases.
    // Keep the hardware baseline independent of QZ's per-workout metric offset.
    struct StrokeTracker {
        qint64 previous = -1;
        qint64 lastChangeMs = -1;
        double spm = 0;
        void resetRate() { lastChangeMs = -1; spm = 0; }
        void reconnect() { previous = -1; resetRate(); }
        bool active(qint64 now) const { return lastChangeMs >= 0 && now - lastChangeMs <= 8000; }
        double cadence(qint64 now) const { return active(now) ? spm : 0; }
        quint32 update(quint16 strokes, qint64 now, bool enabled) {
            const qint64 old = previous;
            previous = strokes;
            if (old < 0 || strokes < old || !enabled) {
                resetRate();
                return 0;
            }
            if (strokes == old) return 0;
            const quint32 delta = quint32(strokes - old);
            const qint64 interval = lastChangeMs < 0 ? 0 : now - lastChangeMs;
            const double estimate = interval > 0 ? delta * 60000.0 / interval : 0;
            spm = interval <= 8000 && estimate <= 120.0 ? estimate : 0;
            lastChangeMs = now;
            return delta;
        }
    };

    fitshowrower(bool noWriteResistance, bool noHeartService);
    void clearStats() override;
    void setPaused(bool p) override;
    bool connected() override;
    resistance_t maxResistance() override { return 0; }
    static Packet parsePacket(const QByteArray &frame);
    static bool validFrame(const QByteArray &frame);
    static bool isFitshowRowerDeviceName(const QString &name);
    static bool usesEstimatedPower(const QSettings &settings);
    static double estimatedPower(double speedKmh, bool active);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  signals:
    void disconnected();
    void debug(QString string);

  private slots:
    void update();
    void serviceDiscovered(const QBluetoothUuid &service);
    void serviceScanDone();
    void serviceStateChanged(QLowEnergyService::ServiceState state);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &value);
    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &value);
    void controllerError(QLowEnergyController::Error error);
    void serviceError(QLowEnergyService::ServiceError error);

  private:
    void writeFrame(const QByteArray &frame, const QString &description);
    void applyPacket(const Packet &packet);
    void createVirtualDevice();
    void updateEstimatedMetrics(qint64 now);

    QTimer refresh;
    QElapsedTimer distanceClock;
    DistanceTracker distanceTracker;
    bool rowingActive = false;
    bool estimatePower = false;
    StrokeTracker strokeTracker;
    quint16 nativeCadence = 0;
    QLowEnergyService *communicationService = nullptr;
    QLowEnergyCharacteristic writeCharacteristic;
    QLowEnergyCharacteristic notifyCharacteristic;
    QList<QByteArray> initializationFrames;
    int initializationIndex = 0;
    bool notificationsEnabled = false;
    bool initialized = false;
    bool pollStatus = true;
    bool noWriteResistance = false;
    bool noHeartService = false;
    QDateTime lastStroke = QDateTime::currentDateTime();
};

#endif
