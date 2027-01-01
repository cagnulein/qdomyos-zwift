#ifndef PROFORMWIFIBIKE_H
#define PROFORMWIFIBIKE_H

#include <QAbstractOAuth2>
#include <QObject>

#include <QNetworkAccessManager>

#include <QDesktopServices>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QOAuth2AuthorizationCodeFlow>
#include <QOAuthHttpServerReplyHandler>
#include <QSettings>
#include <QTimer>
#include <QUrlQuery>
#include <QtCore/qbytearray.h>
#include <QtWebSockets/QWebSocket>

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
#include <QString>

#include "devices/bike.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class proformwifibike : public bike {
    Q_OBJECT
  public:
    proformwifibike(bool noWriteResistance, bool noHeartService, int8_t bikeResistanceOffset,
                    double bikeResistanceGain);
    resistance_t pelotonToBikeResistance(int pelotonResistance) override;
    resistance_t resistanceFromPowerRequest(uint16_t power) override;
    resistance_t maxResistance() override { return max_resistance; }
    bool inclinationAvailableByHardware() override;
    bool inclinationAvailableBySoftware() override { return true; }
    bool connected() override;
    double maxGears() override { return usesConsoleGears() && !gearLadder.isEmpty() ? gearLadder.size() : defaultMaxGears(); }
    double minGears() override { return usesConsoleGears() && !gearLadder.isEmpty() ? 1.0 : -9999.0; }

    // front/rear are 1-based, like the console reports them
    struct ConsoleGear {
        int front;
        int rear;
    };
    static QList<int> parseGearing(const QString &gearing);
    static QList<ConsoleGear> buildGearLadder(const QList<int> &frontTeeth, const QList<int> &rearTeeth,
                                              int maxEntries = 24);
    static int closestLadderIndex(const QList<ConsoleGear> &ladder, const QList<int> &frontTeeth,
                                  const QList<int> &rearTeeth, int front, int rear);

  private:
    friend class ProformWifiResistanceTestAccess;
    QWebSocket websocket;
    resistance_t max_resistance = 100;
    resistance_t min_resistance = -20;
    double max_incline_supported = 20;
    void connectToDevice();
    // Opens the websocket again 1 s later, if it is still unconnected then. With no network the
    // connection fails inside websocket.open() and Qt emits disconnected() from there, so reopening
    // right in that handler nested the calls until the stack overflowed.
    void connectToDeviceLater();
    // a connectToDeviceLater() retry is already scheduled
    bool reconnectPending = false;
    uint16_t wattsFromResistance(resistance_t resistance);
    double GetDistanceFromPacket(QByteArray packet);
    QTime GetElapsedFromPacket(QByteArray packet);
    void btinit();
    void writeCharacteristic(uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    void sendPoll();
    uint16_t watts() override;
    void forceResistance(double requestResistance);
    void innerWriteResistance();
    void setTargetWatts(double watts);
    void setWorkoutType(QString type);

    QTimer *refresh;
    uint8_t counterPoll = 0;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;

    uint8_t sec1Update = 0;
    QString lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    metric target_watts;

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;

    bool tdf2 = false;

    bool consoleUsesGears = false;
    bool consoleSupportsGears = false;
    double resistanceGrade = -100;
    bool directTestEnabled = false;
    QString directTestModel;
    int directMaxLevel = 100;
    bool directTestSelected() const;
    bool resistanceInsteadOfInclination() const;
    bool usesConsoleGears() const;
    QList<int> frontTeeth;
    QList<int> rearTeeth;
    QList<ConsoleGear> gearLadder;
    int consoleFrontGear = 0;
    int consoleRearGear = 0;
    int lastSyncedLadderIndex = 0;
    int targetGearIndex = 0;
    int gearWriteTries = 0;
    QDateTime gearWriteTime;
    void rebuildGearLadder();
    void syncGearsToConsole();

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  private slots:

    void characteristicChanged(const QString &message);
    void binaryMessageReceived(const QByteArray &message);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void update();
};

#endif // PROFORMWIFIBIKE_H
