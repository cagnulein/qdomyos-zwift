#ifndef ELITEREALAXIOMUSB_H
#define ELITEREALAXIOMUSB_H

#include "devices/bike.h"
#include "realaxiomprotocol.h"
#include <QAndroidJniObject>
#include <QElapsedTimer>
#include <QTimer>

class eliterealaxiomusb : public bike {
  public:
    eliterealaxiomusb(bool noWriteResistance, bool noHeartService);
    ~eliterealaxiomusb() override;

    bool connected() override { return verified; }
    resistance_t maxResistance() override { return RealAxiomProtocol::maximumTestedLevel; }
    uint16_t watts() override { return m_watt.value(); }
    void changePower(int32_t) override {}
    void changeInclination(double, double) override {}
    void changeResistanceFromApp(resistance_t) override {}
    bool applyGearModifier() const override { return false; }
    bool replayResistanceOnGearChange() const override { return false; }

  private:
    void update();
    void processFrames(const QByteArray &data);
    void resetPort();
    bool send(const QByteArray &data);
    bool sendLevel(int level);

    QAndroidJniObject usb;
    QTimer refresh;
    QElapsedTimer clock;
    QByteArray receiveBuffer;
    qint64 nextOpen = 0;
    qint64 probeStarted = 0;
    qint64 lastTelemetry = 0;
    qint64 lastLevelWrite = 0;
    bool portOpen = false;
    bool identified = false;
    bool verified = false;
    bool noWriteResistance;
    bool noHeartService;
    double crankFraction = 0;
};

#endif
