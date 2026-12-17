#ifndef SPORTSTECHF75TREADMILL_H
#define SPORTSTECHF75TREADMILL_H

#include <QByteArray>
#include <QDateTime>
#include <QTimer>

#include "devices/treadmill.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualtreadmill.h"

class sportstechf75treadmill : public treadmill {
    Q_OBJECT
  public:
    sportstechf75treadmill(bool noHeartService);
    ~sportstechf75treadmill() override;

    bool connected() override;
    double minStepInclination() override { return 1.0; }
    double minStepSpeed() override { return 0.1; }
    bool physicalStartNeedsDeviceCommand() override { return true; }

    // Frame encoders and the key-event decoder have no device state, so the
    // tests in tst/ can check them without the console.
    static QByteArray otherCommandFrame(int title);
    static QByteArray runningProtocolFrame(int protocolSpeed, int incline, bool allowZero = false);
    static QByteArray commandFrame(int command, int data1, int data2);
    // Returns the key of a valid FD 20 key-event frame, or -1.
    static int keyFromFrame(const QByteArray &frame);
    // Distance in km covered at speedKph during elapsedMs.
    static double distanceIncrement(double speedKph, qint64 elapsedMs);

  private slots:
    void changeInclinationRequested(double grade, double percentage);
    void update();

  signals:
    void debug(QString string);

  private:
    void openSerial();
    void closeSerial();
    void configureRawPort();
    void readSerial();
    void parseFrames();
    void handleFrame(const QByteArray &frame);
    void handlePhysicalKey(int key);
    void changeSpeedByTileStep(int direction);
    void changeInclinationByTileStep(int direction);
    void sendFrame(const QByteArray &frame);
    void sendStartupCommand();
    void sendRunningCommand(double speed, int incline, bool allowZero = false);
    void sendRunningProtocolCommand(int protocolSpeed, int incline, bool allowZero = false);
    void publishCommandedMetrics(double speed, int incline);
    void sendCommand(int command, int data1, int data2);
    void updateDistanceAndCalories(double weight);
    QByteArray runningFrame(double speed, int incline, bool allowZero = false) const;
    bool serialAvailable() const;

    QDateTime lastMetricsUpdate;
    QTimer *refresh = nullptr;
    QByteArray receiveBuffer;
    bool serialOpened = false;
    bool commandActive = false;
    bool noHeartService = false;
    bool firstStateChanged = false;
    int runningCommandTicks = 0;
    int runningBurstFrames = 0;
    int startCountdownValue = -1;
    int startCountdownTicks = 0;
    int stopRunningFrameTicks = 0;
    int idleCommandTicks = 0;
    double lastCommandSpeed = -1.0;
    int lastCommandIncline = -100;
    bool stopRunningFramePending = false;
    bool pauseRampPending = false;
    bool stopRampPending = false;
    int pauseRampProtocolSpeed = -1;
    int pauseRampIncline = 0;
    int pauseRampTicks = 0;
};

#endif // SPORTSTECHF75TREADMILL_H
