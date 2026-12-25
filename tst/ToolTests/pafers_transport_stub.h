// Minimal recording transport/Qt surface for executing production driver methods.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <functional>
#include <string>
#include <vector>
#define emit
#define Q_UNUSED(x) (void)x;
using qint64 = long long;
using quint64 = unsigned long long;
struct QString : std::string {
    using std::string::string;
    QString(std::string s):std::string(s){}
    static QString number(double x) { return std::to_string(x); }
    bool startsWith(const QString &s) const { return find(s)==0; }
    QString arg(double) const { return *this; }
};
#define QStringLiteral(x) QString(x)
struct Sink { template<class T> Sink &operator<<(const T&) { return *this; } };
Sink qDebug() { return {}; }
struct QByteArray : std::vector<char> {
    using std::vector<char>::vector;
    int length() const { return size(); }
    QString toHex(char) const { return {}; }
    void append(char c) {push_back(c);}
    static QByteArray fromHex(const char *s) {
        QByteArray out;
        while(*s) {unsigned n; std::sscanf(s,"%2x",&n);out.push_back(char(n));s+=2;}
        return out;
    }
};
struct Metric {
    double n=0;
    double value() const { return n; }
    Metric &operator=(double x) { n=x; return *this; }
    Metric &operator+=(double x) { n+=x; return *this; }
};
struct QDateTime {
    static long long ageMs;
    static QDateTime currentDateTime(){return {};}
    static long long currentMSecsSinceEpoch(){return 100000;}
    long long msecsTo(QDateTime)const{return ageMs;}
};
long long QDateTime::ageMs=500;
namespace QZSettings {
constexpr int pafers_treadmill_bh_iboxster_plus=1, virtual_device_enabled=2, weight=3, heart_rate_belt_name=4;
constexpr bool default_pafers_treadmill_bh_iboxster_plus=false, default_virtual_device_enabled=false;
constexpr double default_weight=75;
const QString default_heart_rate_belt_name="Disabled";
}
bool ibox=false;
struct Setting {
    int key;
    bool toBool() const {return key==1 && ibox;}
    float toFloat() const {return 75;}
    QString toString() const {return "Disabled";}
};
struct QSettings { template<class T> Setting value(int key,T) {return {key};} };
struct QLowEnergyController {
    enum State {UnconnectedState, DiscoveredState};
    using ControllerState=State;
    enum Error {NoError};
    State current=DiscoveredState;
    State state(){return current;}
    Error error(){return NoError;}
    QString errorString(){return {};}
};
struct Valid {bool isValid() const{return true;}};
struct QBluetoothUuid {enum {ClientCharacteristicConfiguration=0x2902}; int value=3; bool operator!=(const QBluetoothUuid &other) const {return value!=other.value;} QString toString() const{return {};}};
struct QLowEnergyDescriptor {
    int identity=1;
    QString name() const {return "CCCD";}
    int uuid() const {return QBluetoothUuid::ClientCharacteristicConfiguration;}
    bool operator!=(const QLowEnergyDescriptor &other) const {return identity!=other.identity;}
};
struct QLowEnergyService {
    std::vector<QByteArray> writes;
    void writeDescriptor(QLowEnergyDescriptor,const QByteArray &v) {writes.push_back(v);}
};
struct QLowEnergyCharacteristic:Valid {
    int identity=1;
    int uuidValue=3;
    QBluetoothUuid uuid() const {QBluetoothUuid u; u.value=uuidValue; return u;}
    QLowEnergyDescriptor descriptor(int) {return {};}
    bool operator!=(const QLowEnergyCharacteristic &other) const {return identity!=other.identity;}
};
struct QTimer {int interval(){return 500;}};
struct QThread {static void msleep(int){}};
struct virtualtreadmill {
    template<class T> virtualtreadmill(T*,bool){}
    void debug(QString){}
    void changeInclination(double,double){}
};
enum VIRTUAL_DEVICE_MODE {PRIMARY};
template<class... T> void connect(T...){}
struct bluetoothdevice {
    int requestStart=-1;
    long long lastStart=0;
    void start();
};
struct paferstreadmill : bluetoothdevice {
    bool bhZx20DualKit=false, initDone=false, initRequest=false;
    quint64 zx20Generation=0;
    bool zx20ManualStartArmed=false, zx20Polling=false;
    uint8_t zx20StartPhase=0;
    bool noHeartService=false, firstCharacteristicChanged=true;
    int firstInit=0, sec1Update=0;
    double requestSpeed=-1, requestInclination=-100;
    int requestStop=-1, requestPause=-1;
    double lastSpeed=0,lastInclination=0;
    long long lastStop=0;
    QDateTime lastTimeCharacteristicChanged;
    Metric Speed, Inclination, Heart, KCal, Distance, elapsed;
    QLowEnergyController control; QLowEnergyController *m_control=&control;
    QLowEnergyService service; QLowEnergyService *gattCommunicationChannelService=&service;
    Valid bluetoothDevice;
    QLowEnergyCharacteristic gattWriteCharacteristic, gattNotify1Characteristic;
    QTimer timer; QTimer *refresh=&timer;
    std::vector<std::vector<uint8_t>> writes;
    std::function<void()> onWrite;
    void *signalSender=nullptr;
    void *sender(){return signalSender ? signalSender : &service;}
    QString tr(const char *s){return s;}
    int warnings=0;
    void zx20ControlWarning(const QString &){++warnings;}
    void writeCharacteristic(uint8_t *p,uint8_t n,const QString&,bool=false,bool=false) {writes.emplace_back(p,p+n); if(onWrite) onWrite();}
    void debug(QString){} void packetReceived(){} void disconnected(){}
    void tapeStarted(){} void speedChanged(double){} void inclinationChanged(double,double){}
    bool hasVirtualDevice(){return false;}
    void setVirtualDevice(virtualtreadmill*,VIRTUAL_DEVICE_MODE){}
    void changeInclinationRequested(double,double){}
    void update_metrics(bool,double){}
    double watts(double){return 0;}
    void update_hr_from_external(){} void cadenceFromAppleWatch(){}
    Metric currentSpeed(){return Speed;} Metric currentInclination(){return Inclination;}
    void subscribeToNotifications();
    void armZx20ManualStart();
    bool zx20TelemetryFresh() const;
    void btinit(bool); void update(); void updateDisplay(uint16_t);
    void forceSpeed(double); void forceIncline(double);
    double GetSpeedFromPacket(const QByteArray&); double GetInclinationFromPacket(const QByteArray&);
    void characteristicChanged(const QLowEnergyCharacteristic&,const QByteArray&);
    void descriptorWritten(const QLowEnergyDescriptor&,const QByteArray&);
    void connectedAndDiscovered(){}
    void connectBackLater(){}
    void controllerStateChanged(QLowEnergyController::State);
};
struct FakeManager { bluetoothdevice *dev; bluetoothdevice *device(){return dev;} };
template<class T> T qobject_cast(bluetoothdevice *p) {return static_cast<T>(p);}
struct homeform {
    bool paused=true, stopped=false;
    FakeManager *bluetoothManager;
    void StartFromButton();
    void Start();
    void Start_inner(bool send) {if(send) bluetoothManager->device()->start(); paused=false;}
};

