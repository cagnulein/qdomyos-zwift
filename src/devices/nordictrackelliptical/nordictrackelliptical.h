#ifndef NORDITRACKELLIPTICAL_H
#define NORDITRACKELLIPTICAL_H

#include <QBluetoothDeviceDiscoveryAgent>
#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qbytearray.h>

#ifndef Q_OS_ANDROID
#include <QtCore/qcoreapplication.h>
#else
#include <QtGui/qguiapplication.h>
#endif
#include <QtCore/qlist.h>
#include <QtCore/qmutex.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qtimer.h>

#include <QDateTime>
#include <QElapsedTimer>
#include "fitproelliptical.h"
#include <QObject>
#include <QString>

#include "devices/elliptical.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class nordictrackelliptical : public elliptical {
    Q_OBJECT
  public:
    nordictrackelliptical(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset,
                          double bikeResistanceGain);
    bool connected() override;
    uint16_t watts() override;
    int pelotonToEllipticalResistance(int pelotonResistance) override;
    bool inclinationAvailableByHardware()  override {
      if (genericFitPro) return false;
      if(nordictrack_elliptical_c7_5 || nordictrack_se7i || nordictrack_elliptical_s700)
        return true;
      else
        return false;
    }

    /**
     * @brief Detects the NordicTrack Elliptical Spacesaver S700 live telemetry speed packet.
     * It reuses the SE7i type 0x01 frame, but shifted by 2 bytes: the 0x5a marker sits at byte[4]
     * (with byte[3]==0x00) instead of the SE7i's byte[4]==0x46. Byte[2] carries the stride cadence.
     */
    static bool isS700SpeedPacket(const QByteArray &packet);

    /**
     * @brief Parses the speed (km/h) from a NordicTrack Elliptical Spacesaver S700 telemetry packet,
     * as identified by isS700SpeedPacket(). Bytes 12-13 little endian, divided by 100.
     */
    static double s700SpeedFromPacket(const QByteArray &packet);

    /**
     * @brief Parses the cadence (RPM) from a NordicTrack Elliptical Spacesaver S700 telemetry packet,
     * as identified by isS700SpeedPacket(). Byte[2] contains the stride rate in RPM.
     */
    static uint8_t s700CadenceFromPacket(const QByteArray &packet);

    /**
     * @brief Detects the SE7i-style (shared with the S700) type 0x00 resistance/inclination packet.
     */
    static bool isSe7iResistanceInclinationPacket(const QByteArray &packet);

    /**
     * @brief Parses the inclination (%) from a SE7i/S700 type 0x00 packet, as identified by
     * isSe7iResistanceInclinationPacket(). Bytes 10-11 little endian, divided by 100.
     */
    static double se7iInclinationFromPacket(const QByteArray &packet);

    /**
     * @brief Parses the resistance level from a SE7i/S700 type 0x00 packet, as identified by
     * isSe7iResistanceInclinationPacket(). Bytes 12-13 little endian: resistance = (value + 1) / 454.
     */
    static double se7iResistanceFromPacket(const QByteArray &packet);

    /**
     * @brief Parses the machine-reported wattage from a SE7i/S700 type 0x00 packet, as identified
     * by isSe7iResistanceInclinationPacket(). Bytes 14-15 little endian, unit is watts.
     */
    static uint16_t se7iWattsFromPacket(const QByteArray &packet);

  private:
    double GetDistanceFromPacket(QByteArray packet);
    QTime GetElapsedFromPacket(QByteArray packet);
    double GetResistanceFromPacket(QByteArray packet);
    double GetInclinationFromPacket(QByteArray packet);
    void btinit();
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void forceResistance(resistance_t requestResistance);
    void startDiscover();
    void sendPoll();
    void forceIncline(double incline);
    void forceSpeed(double speed);

    QTimer *refresh;
    uint8_t counterPoll = 0;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;

    QLowEnergyService *gattCommunicationChannelService = nullptr;
    QLowEnergyCharacteristic gattWriteCharacteristic;
    QLowEnergyCharacteristic gattNotify1Characteristic;

    resistance_t max_resistance = 20;
    double max_inclination = 0;
    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QDateTime lastSpeedChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    uint16_t m_watts = 0;

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;
    bool nordictrack_elliptical_c7_5 = false;
    bool nordictrack_se7i = false;
    bool nordictrack_elliptical_s700 = false;

    // Opt-in generic FitPro session; never shares the legacy polling state.
    bool genericFitPro = false;
    bool genericStarted = false;
    FitProElliptical::Session genericSession;
    FitProProtocol::ReplyAssembler genericAssembler;
    FitProProtocol::Chunks genericWrites;
    FitProProtocol::Bytes genericReply;
    std::size_t genericWriteIndex = 0;
    QElapsedTimer genericDeadline;
    QElapsedTimer genericMetricClock;
    void genericReset();
    void genericTick();
    void genericSendNextChunk();
    void genericFail(const QString &reason);
    void genericApplyMetrics();

    // SE7i frame-based initialization state management
    int se7i_init_state = 0;
    bool se7i_waiting_for_response = false;
    void se7i_send_next_frame();

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);
    void changeInclinationRequested(double grade, double percentage);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
};

#endif // NORDITRACKELLIPTICAL_H
