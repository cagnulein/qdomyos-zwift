#ifndef BLUETOOTH_H
#define BLUETOOTH_H

#include <QBluetoothDeviceDiscoveryAgent>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>

#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtBluetooth/qlowenergyservicedata.h>

#include <QtCore/qbytearray.h>
#include <QtCore/qloggingcategory.h>

#include "currentsetup.h"
#include "devices/discoveryoptions.h"
#include "qzsettings.h"

#include "devices/activiotreadmill/activiotreadmill.h"
#include "devices/speraxtreadmill/speraxtreadmill.h"
#include "devices/antbike/antbike.h"
#include "devices/android_antbike/android_antbike.h"
#include "devices/apexbike/apexbike.h"
#include "devices/volavabike/volavabike.h"
#include "devices/bhfitnesselliptical/bhfitnesselliptical.h"
#include "devices/bkoolbike/bkoolbike.h"
#include "devices/bluetoothdevice.h"
#include "devices/freebeatboombike/freebeatboombike.h"
#include "devices/bowflext216treadmill/bowflext216treadmill.h"
#include "devices/bowflextreadmill/bowflextreadmill.h"
#include "devices/chronobike/chronobike.h"
#include "devices/coresensor/coresensor.h"
#ifndef Q_OS_IOS
#include "devices/computrainerbike/computrainerbike.h"
#include "devices/kettlerusbbike/kettlerusbbike.h"
#include "devices/volavausbbike/volavausbbike.h"
#include "devices/daumbike/daumbike.h"
#include "devices/freebeatbike/freebeatbike.h"
#include "devices/csaferower/csaferower.h"
#include "devices/csafeelliptical/csafeelliptical.h"
#endif
#include "devices/concept2skierg/concept2skierg.h"
#include "devices/crossrope/crossrope.h"
#include "devices/cscbike/cscbike.h"
#include "devices/cycleopsphantombike/cycleopsphantombike.h"
#include "devices/deeruntreadmill/deerruntreadmill.h"
#include "devices/domyosbike/domyosbike.h"
#include "devices/domyoselliptical/domyoselliptical.h"
#include "devices/domyosrower/domyosrower.h"
#include "devices/domyostreadmill/domyostreadmill.h"

#include "devices/echelonconnectsport/echelonconnectsport.h"
#include "devices/echelonrower/echelonrower.h"
#include "devices/echelonstairclimber/echelonstairclimber.h"
#include "devices/eliteariafan/eliteariafan.h"
#include "devices/eliterizer/eliterizer.h"
#include "devices/elitesquarecontroller/elitesquarecontroller.h"
#include "devices/elitesterzosmart/elitesterzosmart.h"
#include "devices/eslinkertreadmill/eslinkertreadmill.h"
#include "devices/fakebike/fakebike.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "devices/fakerower/fakerower.h"
#include "devices/faketreadmill/faketreadmill.h"
#include "devices/fitmetria_fanfit/fitmetria_fanfit.h"
#include "devices/fitplusbike/fitplusbike.h"
#include "devices/fitplusrower/fitplusrower.h"
#include "devices/fitshowrower/fitshowrower.h"

#include "devices/fitshowtreadmill/fitshowtreadmill.h"
#include "devices/flywheelbike/flywheelbike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/ftmsrower/ftmsrower.h"
#include "devices/focustreadmill/focustreadmill.h"
#include "devices/heartratebelt/heartratebelt.h"
#include "devices/horizongr7bike/horizongr7bike.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "devices/ypootreadmill/ypootreadmill.h"
#include "devices/iconceptbike/iconceptbike.h"
#include "devices/iconceptelliptical/iconceptelliptical.h"
#include "devices/inspirebike/inspirebike.h"
#include "devices/keepbike/keepbike.h"
#include "devices/kineticinroadbike/kineticinroadbike.h"
#include "devices/kingsmithr1protreadmill/kingsmithr1protreadmill.h"
#include "devices/kingsmithr2treadmill/kingsmithr2treadmill.h"
#include "devices/lifefitnesstreadmill/lifefitnesstreadmill.h"
#include "devices/lifespanbike/lifespanbike.h"
#include "devices/lifespantreadmill/lifespantreadmill.h"
#include "devices/m3ibike/m3ibike.h"
#include "devices/mcfbike/mcfbike.h"
#include "devices/mepanelbike/mepanelbike.h"
#include "devices/moxy5sensor/moxy5sensor.h"
#include "devices/nautilusbike/nautilusbike.h"
#include "devices/nautiluselliptical/nautiluselliptical.h"
#include "devices/nautilustreadmill/nautilustreadmill.h"
#include "devices/nordictrackelliptical/nordictrackelliptical.h"
#include "devices/nordictrackifitadbbike/nordictrackifitadbbike.h"
#include "devices/nordictrackifitadbelliptical/nordictrackifitadbelliptical.h"
#include "devices/nordictrackifitadbrower/nordictrackifitadbrower.h"
#include "devices/nordictrackifitadbtreadmill/nordictrackifitadbtreadmill.h"
#include "devices/npecablebike/npecablebike.h"
#include "devices/octaneelliptical/octaneelliptical.h"
#include "devices/octanetreadmill/octanetreadmill.h"
#include "devices/pafersbike/pafersbike.h"
#include "devices/pafersrower/pafersrower.h"
#include "devices/paferstreadmill/paferstreadmill.h"
#include "devices/pelotonbike/pelotonbike.h"
#include "devices/pitpatbike/pitpatbike.h"
#include "devices/proformbike/proformbike.h"
#include "devices/proformelliptical/proformelliptical.h"
#include "devices/proformellipticaltrainer/proformellipticaltrainer.h"
#include "devices/proformrower/proformrower.h"
#include "devices/proformtreadmill/proformtreadmill.h"
#include "devices/proformtelnetbike/proformtelnetbike.h"
#include "devices/proformwifibike/proformwifibike.h"
#include "devices/proformwifitreadmill/proformwifitreadmill.h"
#include "devices/schwinn170bike/schwinn170bike.h"
#include "devices/schwinnic4bike/schwinnic4bike.h"
#include "signalhandler.h"
#include "devices/skandikawiribike/skandikawiribike.h"
#include "devices/smartrowrower/smartrowrower.h"
#include "devices/sunnyfitstepper/sunnyfitstepper.h"
#include "devices/smartspin2k/smartspin2k.h"
#include "devices/snodebike/snodebike.h"
#include "devices/strydrunpowersensor/strydrunpowersensor.h"

#include "devices/shuaa5treadmill/shuaa5treadmill.h"
#include "devices/solebike/solebike.h"
#include "devices/soleelliptical/soleelliptical.h"
#include "devices/solef80treadmill/solef80treadmill.h"

#include "devices/spirittreadmill/spirittreadmill.h"
#include "devices/sportsplusbike/sportsplusbike.h"
#include "devices/sportsplusrower/sportsplusrower.h"
#include "devices/sportstechbike/sportstechbike.h"
#include "devices/sportstechelliptical/sportstechelliptical.h"
#include "devices/sportstechrower/sportstechrower.h"
#include "devices/sramAXSController/sramAXSController.h"
#include "devices/shimanoDi2Controller/shimanoDi2Controller.h"
#include "devices/stagesbike/stagesbike.h"
#include "devices/kettlerracersbike/kettlerracersbike.h"
#include "devices/kettlerc12bike/kettlerc12bike.h"

#include "devices/renphobike/renphobike.h"
#include "devices/tacxneo2/tacxneo2.h"
#include "devices/technogymmyruntreadmill/technogymmyruntreadmill.h"
#include "devices/technogymmyruntreadmillrfcomm/technogymmyruntreadmillrfcomm.h"

#include "devices/echelonstride/echelonstride.h"

#include "templateinfosenderbuilder.h"
#include "technogymbike/technogymbike.h"
#include "devices/toorxtreadmill/toorxtreadmill.h"
#include "devices/kettlerclassicbike/kettlerclassicbike.h"
#include "devices/kettlerrun7treadmill/kettlerrun7treadmill.h"
#include "devices/kettlercoachrower/kettlercoachrower.h"
#include "devices/iconsolebike/iconsolebike.h"
#include "devices/treadmill.h"
#include "devices/truetreadmill/truetreadmill.h"
#ifndef Q_OS_IOS
#include "devices/trixterxdreambike/trixterxdreambike.h"
#endif
#include "devices/trxappgateusbbike/trxappgateusbbike.h"
#include "devices/trxappgateusbelliptical/trxappgateusbelliptical.h"
#include "devices/trxappgateusbrower/trxappgateusbrower.h"
#include "devices/trxappgateusbtreadmill/trxappgateusbtreadmill.h"
#include "devices/waterrowerusb/waterrowerusb.h"
#include "devices/ultrasportbike/ultrasportbike.h"
#include "devices/wahookickrheadwind/wahookickrheadwind.h"
#include "devices/wahookickrsnapbike/wahookickrsnapbike.h"
#include "devices/dircon/wahoodirconbike.h"
#include "devices/dircon/wahoodircontreadmill.h"
#include "devices/dircon/dircondiscovery.h"
#include "devices/wahookickruntreadmill/wahookickruntreadmill.h"
#include "devices/xcxbike/xcxbike.h"
#include "devices/yesoulbike/yesoulbike.h"
#include "devices/ypooelliptical/ypooelliptical.h"
#include "devices/ziprotreadmill/ziprotreadmill.h"

#include "zwift_play/zwiftPlayDevice.h"
#include "zwift_play/zwiftclickremote.h"
#include "devices/cycplusbc2controller/cycplusbc2controller.h"
#include "devices/thinkridercontroller/thinkridercontroller.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class bluetooth : public QObject, public SignalHandler {

    Q_OBJECT
  public:
    bluetooth(const discoveryoptions &options);
    explicit bluetooth(bool logs, const QString &deviceName = QLatin1String(""), bool noWriteResistance = false,
                       bool noHeartService = false, uint32_t pollDeviceTime = 200, bool noConsole = false,
                       bool testResistance = false, int8_t bikeResistanceOffset = 4, double bikeResistanceGain = 1.0,
                       bool startDiscovery = true);
    ~bluetooth();
    bluetoothdevice *device();
    bluetoothdevice *externalInclination() { return eliteRizer; }
    bluetoothdevice *heartRateDevice() { return heartRateBelt; }
    // The sensors, fans and controllers QZ connects next to the trainer, for the Current setup page. The pointers
    // are for the call only: any of them may be deleted later
    QList<QPair<CurrentSetup::SensorKind, bluetoothdevice *>> accessories() const;
    // the Bluetooth address; Apple platforms give none, the device UUID instead
    static QString deviceAddress(const QBluetoothDeviceInfo &b);
    QList<QBluetoothDeviceInfo> devices;
    QList<DirconDeviceInfo> dirconDevices() const;
    bool onlyDiscover = false;
    volatile bool homeformLoaded = false;
    // Notifies the Bluetooth manager when UI slots have been installed.
    // On a desktop it goes through the devices found before that.
    // Defers bonded Coach S direct SPP, and makes the fake device without waiting for the search, unless a sensor,
    // a controller or a DirCon machine on in the settings is still searched for.
    void onHomeformReady();
    // QZ is closing: the searches stop, and what one finds or has already found connects no machine any more
    void endDiscovery();

    // The search is over and the sensors and controllers on in the settings were not all found: connects the fitness
    // machine among the devices found without them
    void stopWaitingForAccessories();

    // Search for the equipment, for the status line on the home page
    bool isSearching() const;
    qint64 nextSearchMs() const { return nextRescanMs; }
    bool searchStopped() const { return rescanStopped; }
    // Android: Bluetooth is off; the search starts by itself as soon as it is switched on (a search
    // started by a tap before the poll noticed it is on means it is on already)
    bool bluetoothOff() const { return bluetoothOffPoll.isActive() && !isSearching(); }
    // Android 12 and newer: Nearby devices was not allowed when QZ started. There is no Bluetooth search
    // in this run then, also if it is allowed meanwhile
    bool startedWithoutPermission() const { return noPermissionAtStart; }
    // Gym mode: the trainer picked in the window, empty until then
    QString gymModeDevice() const { return gymModeSessionDevice; }
    // Gym mode: the window waits for the trainer to be picked; while it is open the pause between two
    // automatic searches stays short and the search does not give up after 10 minutes. Closed: the
    // pauses and the 10 minutes count from now (the window restarted the search every 10 s before),
    // otherwise a window open for 10 minutes would leave a search that gives up at once
    void setGymModeWindowOpen(bool open) {
        gymModeWindowOpen = open;
        if (!open) {
            rescanCount = 0;
            rescanStartedMs = 0;
        }
    }
    /**
     * @brief searchNow Starts a search right away and resets the pause between the automatic ones.
     * Android 7.0 and later ignore the 6th scan start in 30 s: then the search is scheduled for when it is allowed.
     * @return 0 if the search started or there is nothing to do (a device is connected, discovery is off or
     * already running), otherwise the seconds until the scheduled search.
     */
    int searchNow();
    /**
     * @brief searchForDeviceList Searches for the devices of an opened list of devices. With a device connected the
     * search only fills the list and connects nothing, and it is skipped near the Android limit; without one it is
     * searchNow(). Does nothing if a search is running or discovery is off.
     */
    void searchForDeviceList();

    /**
     * @brief recognizedMachine The kind of fitness machine (BIKE, TREADMILL, ELLIPTICAL, ...) the DeviceRegistry
     * recognizes for a device found with this Bluetooth name, or UNKNOWN: the lists of devices show these machines
     * first, labelled. Nothing is connected.
     */
    BLUETOOTH_TYPE recognizedMachine(const QString &name) const;

    // True when the advertised services include one of a fitness machine (FTMS, Cycling Power, Cycling Speed and
    // Cadence, the Concept2 PM5 or Echelon service), as QZ's own virtual devices and most machines advertise next
    // to Heart Rate: such a device is not offered as a heart rate sensor (heartRateSensorScan()).
    static bool advertisesFitnessMachine(const QList<QBluetoothUuid> &services);
    // FTMS (0x1826) only, among the services Qt gives or in the list of ftmsAdvertisers(). Doesn't work on Windows, as
    // deviceHasService()
    static bool advertisesFtms(const QBluetoothDeviceInfo &device, const QStringList &ftmsAddresses);
    // Android: the addresses of the devices with FTMS anywhere in the advertisement, from the same search
    // (qt-patches/android/5.15.0/0010). Qt gives only the first service of a list there, and many machines have
    // another one, as FFF0, before it. For the questions about a machine only (homeform::FtmsHint): the drivers are
    // still picked by what Qt gives. Empty on the other systems
    static QStringList ftmsAdvertisers();
    // Whether a machine is chosen in one of FTMS Bike, FTMS Treadmill, FTMS Rower and FTMS Elliptical
    static bool ftmsMachineChosen();
    // Whether one of these settings holds this very device
    static bool ftmsMachineChosen(const QString &name);
    // Among the devices found, the FTMS machine to ask about (homeform::UnknownFtmsHint): not known by its name
    // (DeviceRegistry), not a virtual device of another QZ or a SmartSpin2k, and the strongest signal. With a
    // Manual Device (the wizard saves the machine chosen there) only that one. Empty: none.
    // strongestRssi: from keepStrongestRssi(); a device not in it goes by its own rssi(). Not measured - left out
    static QString unknownFtmsMachine(const QList<QBluetoothDeviceInfo> &found, const QString &manualDevice,
                                      const QStringList &ftmsAddresses = QStringList(),
                                      const QHash<QString, qint16> &strongestRssi = QHash<QString, qint16>());
    // Keeps the strongest signal of the device, by deviceAddress(). The measurements of one search are often 20 dB
    // apart, so the first one alone may leave out a machine right next to the user
    static void keepStrongestRssi(QHash<QString, qint16> &strongestRssi, const QBluetoothDeviceInfo &device);
    // Whether a heart rate sensor found nearby goes on the bar (homeform::heartRateSensorFound()): none chosen
    // (sensorChosen false), no heart rate, not hidden with Not now, and found by the search a tap on the heart rate
    // tile or the Bluetooth icon started (onTap) or by the background one with it on (backgroundSearch:
    // heart_rate_belt_suggest, off by default)
    static bool heartRateSensorOffered(bool onTap, bool backgroundSearch, bool sensorChosen, bool heartRateComes,
                                       bool dismissed) {
        return !sensorChosen && !heartRateComes && !dismissed && (onTap || backgroundSearch);
    }
    // Whether the device found is the sensor chosen in the settings (its name starts with the chosen one, as QZ always
    // compared them). usedAsMachine: the speed sensor used as the bike, not taken as a cadence sensor too
    static bool isChosenSensor(const QString &chosen, const QString &found, const QString &usedAsMachine = QString());
    // The cadence and the power sensor (a footpod too) chosen beside the machine; empty: none, or used as the machine
    static QString chosenCadenceSensor();
    static QString chosenPowerSensor();
    static bool usesPowerSensor(BLUETOOTH_TYPE machine);
    // Whether a tap on the cadence or step count tile has a sensor to look for beside this machine
    bool searchesChosenSensors();

  private:
    bool useDiscovery = false;
#ifdef Q_OS_ANDROID
    // Only the already-bonded Coach S direct SPP path is deferred.
    // Do not delay normal Bluetooth discovery, fake equipment, or DirCon.
    bool coachSDirectPendingHomeform = false;
    // Try the selected, previously bonded Coach S directly once before
    // falling back to the existing Bluetooth discovery/reconnect loop.
    bool coachSDirectAttempted = false;
    bool coachSDirectInProgress = false;
#endif
    QFile *debugCommsLog = nullptr;
    QBluetoothDeviceDiscoveryAgent *discoveryAgent = nullptr;
    QBluetoothDeviceDiscoveryAgent *hrmDiscoveryAgent = nullptr;
    QString hrmDiscoveryName;    // the heart rate sensor hrmDiscoveryAgent looks for
    QString hrmDiscoveryAddress; // and its address, when one sensor of that name is meant (empty: any)
    antbike *antBike = nullptr;
    android_antbike *android_antBike = nullptr;
    apexbike *apexBike = nullptr;
    volavabike *volavaBike = nullptr;
    bkoolbike *bkoolBike = nullptr;
    bhfitnesselliptical *bhFitnessElliptical = nullptr;
    bowflextreadmill *bowflexTreadmill = nullptr;
    bowflext216treadmill *bowflexT216Treadmill = nullptr;
    coresensor* coreSensor = nullptr;
    crossrope *crossRope = nullptr;
    fitshowtreadmill *fitshowTreadmill = nullptr;
    focustreadmill *focusTreadmill = nullptr;
    freebeatboombike *freebeatBoomBike = nullptr;
#ifndef Q_OS_IOS
    computrainerbike *computrainerBike = nullptr;
    kettlerusbbike *kettlerUsbBike = nullptr;
    volavausbbike *volavaUsbBike = nullptr;
    daumbike *daumBike = nullptr;
    freebeatbike *freebeatBike = nullptr;
    csaferower *csafeRower = nullptr;
    csafeelliptical *csafeElliptical = nullptr;
#endif
    concept2skierg *concept2Skierg = nullptr;
    cycleopsphantombike *cycleopsphantomBike = nullptr;
    deerruntreadmill *deerrunTreadmill = nullptr;
    domyostreadmill *domyos = nullptr;
    domyosbike *domyosBike = nullptr;
    domyosrower *domyosRower = nullptr;
    domyoselliptical *domyosElliptical = nullptr;
    toorxtreadmill *toorx = nullptr;
    iconsolebike *iconsole = nullptr;
    iconceptbike *iConceptBike = nullptr;
    kettlerclassicbike *kettlerClassicBike = nullptr;
    kettlerrun7treadmill *kettlerRun7Treadmill = nullptr;
    kettlercoachrower *kettlerCoachRower = nullptr;
    iconceptelliptical *iConceptElliptical = nullptr;
    trxappgateusbtreadmill *trxappgateusb = nullptr;
    spirittreadmill *spiritTreadmill = nullptr;
    activiotreadmill *activioTreadmill = nullptr;
    speraxtreadmill *speraXTreadmill = nullptr;
    nautilusbike *nautilusBike = nullptr;
    nautiluselliptical *nautilusElliptical = nullptr;
    nautilustreadmill *nautilusTreadmill = nullptr;
    trxappgateusbbike *trxappgateusbBike = nullptr;
    trxappgateusbrower *trxappgateusbRower = nullptr;
    trxappgateusbelliptical *trxappgateusbElliptical = nullptr;
    echelonconnectsport *echelonConnectSport = nullptr;
    yesoulbike *yesoulBike = nullptr;
    flywheelbike *flywheelBike = nullptr;
    moxy5sensor *moxy5Sensor = nullptr;
    nordictrackelliptical *nordictrackElliptical = nullptr;
    nordictrackifitadbtreadmill *nordictrackifitadbTreadmill = nullptr;
    nordictrackifitadbbike *nordictrackifitadbBike = nullptr;
    nordictrackifitadbelliptical *nordictrackifitadbElliptical = nullptr;
    nordictrackifitadbrower *nordictrackifitadbRower = nullptr;
    octaneelliptical *octaneElliptical = nullptr;
    octanetreadmill *octaneTreadmill = nullptr;
    pelotonbike *pelotonBike = nullptr;
    proformrower *proformRower = nullptr;
    proformbike *proformBike = nullptr;
    proformtelnetbike *proformTelnetBike = nullptr;
    proformwifibike *proformWifiBike = nullptr;
    proformwifitreadmill *proformWifiTreadmill = nullptr;
    proformelliptical *proformElliptical = nullptr;
    proformellipticaltrainer *proformEllipticalTrainer = nullptr;
    proformtreadmill *proformTreadmill = nullptr;
    horizontreadmill *horizonTreadmill = nullptr;
    ypootreadmill *ypooTreadmill = nullptr;
    technogymmyruntreadmill *technogymmyrunTreadmill = nullptr;
#ifndef Q_OS_IOS
    technogymmyruntreadmillrfcomm *technogymmyrunrfcommTreadmill = nullptr;
#endif
    truetreadmill *trueTreadmill = nullptr;
    horizongr7bike *horizonGr7Bike = nullptr;
    schwinnic4bike *schwinnIC4Bike = nullptr;
    technogymbike* technogymBike = nullptr;
    sportstechbike *sportsTechBike = nullptr;
    sportstechelliptical *sportsTechElliptical = nullptr;
    sportstechrower *sportsTechRower = nullptr;
    sportsplusbike *sportsPlusBike = nullptr;
    sportsplusrower *sportsPlusRower = nullptr;
    inspirebike *inspireBike = nullptr;
    snodebike *snodeBike = nullptr;
    eslinkertreadmill *eslinkerTreadmill = nullptr;
    m3ibike *m3iBike = nullptr;
    mepanelbike *mepanelBike = nullptr;
    skandikawiribike *skandikaWiriBike = nullptr;
    cscbike *cscBike = nullptr;
    mcfbike *mcfBike = nullptr;
    npecablebike *npeCableBike = nullptr;
    stagesbike *stagesBike = nullptr;
    kettlerracersbike *kettlerRacerSBike = nullptr;
    kettlerc12bike *kettlerC12Bike = nullptr;
    solebike *soleBike = nullptr;
    soleelliptical *soleElliptical = nullptr;
    solef80treadmill *soleF80 = nullptr;
    schwinn170bike *schwinn170Bike = nullptr;
    chronobike *chronoBike = nullptr;
    fitplusbike *fitPlusBike = nullptr;
    fitplusrower *fitPlusRower = nullptr;
    fitshowrower *fitShowRower = nullptr;
    echelonrower *echelonRower = nullptr;
    ftmsrower *ftmsRower = nullptr;
    smartrowrower *smartrowRower = nullptr;
    waterrowerusb *waterRowerUSB = nullptr;
    sunnyfitstepper *sunnyfitStepper = nullptr;
    echelonstride *echelonStride = nullptr;
    echelonstairclimber *echelonStairclimber = nullptr;
    lifefitnesstreadmill *lifefitnessTreadmill = nullptr;
    lifespanbike *lifespanBike = nullptr;
    lifespantreadmill *lifespanTreadmill = nullptr;
    keepbike *keepBike = nullptr;
    kingsmithr1protreadmill *kingsmithR1ProTreadmill = nullptr;
    kingsmithr2treadmill *kingsmithR2Treadmill = nullptr;
    ftmsbike *ftmsBike = nullptr;
    pafersbike *pafersBike = nullptr;
    pafersrower *pafersRower = nullptr;
    paferstreadmill *pafersTreadmill = nullptr;
    tacxneo2 *tacxneo2Bike = nullptr;
    pitpatbike *pitpatBike = nullptr;
    renphobike *renphoBike = nullptr;
    shuaa5treadmill *shuaA5Treadmill = nullptr;
    heartratebelt *heartRateBelt = nullptr;
    smartspin2k *ftmsAccessory = nullptr;
    cscbike *cadenceSensor = nullptr;
    stagesbike *powerSensor = nullptr;
    strydrunpowersensor *powerSensorRun = nullptr;
    stagesbike *powerBike = nullptr;
    ultrasportbike *ultraSportBike = nullptr;
    wahookickrsnapbike *wahooKickrSnapBike = nullptr;
    wahoodirconbike *wahooDirconBike = nullptr;
    wahoodircontreadmill *wahooDirconTreadmill = nullptr;
    DirconDiscovery *dirconDiscovery = nullptr;
    wahookickruntreadmill *wahooKickRunTreadmill = nullptr;
    xcxbike *xcxBike = nullptr;
    ypooelliptical *ypooElliptical = nullptr;
    ziprotreadmill *ziproTreadmill = nullptr;
    kineticinroadbike *kineticInroadBike = nullptr;
    strydrunpowersensor *powerTreadmill = nullptr;
    eliterizer *eliteRizer = nullptr;
    elitesterzosmart *eliteSterzoSmart = nullptr;
    fakebike *fakeBike = nullptr;
    fakeelliptical *fakeElliptical = nullptr;
    fakerower *fakeRower = nullptr;
    faketreadmill *fakeTreadmill = nullptr;
    QList<fitmetria_fanfit *> fitmetriaFanfit;
    QList<wahookickrheadwind *> wahookickrHeadWind;
    QList<eliteariafan *> eliteAriaFan;
    QList<zwiftclickremote* > zwiftPlayDevice;
    zwiftclickremote* zwiftClickRemote = nullptr;
    cycplusbc2controller* cycplusBC2Controller = nullptr;
    thinkridercontroller* thinkriderController = nullptr;
    sramaxscontroller* sramAXSController = nullptr;
    shimanodi2controller* shimanoDi2Controller = nullptr;
    elitesquarecontroller* eliteSquareController = nullptr;
    QString filterDevice = QLatin1String("");
    QString gymModeSessionDevice = QLatin1String("");
#ifndef Q_OS_IOS
    trixterxdreambike * trixterXDreambike = nullptr;
#endif

    bool testResistance = false;
    bool noWriteResistance = false;
    bool noHeartService = false;
    bool noConsole = false;
    bool logs = true;
    uint32_t pollDeviceTime = 200;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    bool forceHeartBeltOffForTimeout = false;

    /**
     * @brief Start the Bluetooth discovery agent.
     */
    void startDiscovery();
#ifdef Q_OS_ANDROID
    bool tryConnectBondedCoachS();
#endif

    /**
     * @brief Stop the Bluetooth discovery agent.
     */
    void stopDiscovery();

    bool handleSignal(int signal) override;
    bool deviceHasService(const QBluetoothDeviceInfo &device, QBluetoothUuid service);
    void stateFileUpdate();
    void stateFileRead();
    bool heartRateBeltAvaiable();
    bool ftmsAccessoryAvaiable();
    bool cscSensorAvaiable();
    bool speedSensorAvaiable();
    bool powerSensorAvaiable();
    bool eliteRizerAvaiable();
    bool eliteSterzoSmartAvaiable();
    bool fitmetriaFanfitAvaiable();
    bool zwiftDeviceAvaiable();
    bool sramDeviceAvaiable();
    bool shimanoDi2DeviceAvaiable();
    bool cycplusBC2DeviceAvaiable();
    bool thinkriderDeviceAvaiable();
    bool tryConnectSelectedDirconDevice();
    void connectDirconDevice(const DirconDeviceInfo &deviceInfo);
    bool fitmetria_fanfit_isconnected(const QBluetoothDeviceInfo &device);
    bool gymModeEnabled() const;
    void handleControllerGearChange(bool increase, bool allowMyWhooshOverride);
    void connectHeartRateBelt(const QBluetoothDeviceInfo &b);
    void stopHeartRateBeltDiscovery();
    void startHeartRateBeltScan(QBluetoothDeviceDiscoveryAgent *agent);
    void heartRateSensorScan();
    void heartRateSensorSearch();
    void startSensorScan(const QString &heartRateBeltName, bool onTap, bool sensorsOnTap);
    void startSensorSearchOnTap();
    // chosen, and not found yet
    bool cadenceSensorMissing();
    bool powerSensorMissing();
    QString missingSensorNames();
    bool isChosenCadenceSensor(const QBluetoothDeviceInfo &b);
    bool isChosenPowerSensor(const QBluetoothDeviceInfo &b);
    void connectCadenceSensor(const QBluetoothDeviceInfo &b);
    void connectPowerSensor(const QBluetoothDeviceInfo &b);
    void announceFirstData(bluetoothdevice *sensor, const QString &text);
    // hrmDiscoveryAgent is the scan of a tap on the cadence or step count tile (searchChosenSensors())
    bool sensorSearchOnTap = false;
    // such a tap during another scan: searches when that one ends
    bool sensorSearchWaiting = false;
    // the heart rate came: heartRateSensorScan() goes on for the other sensors only
    bool heartRateSensorScanDone = false;
    // heartRateSensorScan() runs during the first 5 minutes after the fitness machine connects, with
    // heart_rate_belt_suggest on
    QTimer heartRateSensorScanTimer;
    qint64 heartRateSensorScanStartedMs = 0;
    // weaker sensors are someone else's (another bike in the gym), not the user's own
    static constexpr int heartRateSensorSuggestMinRssi = -80;
    static constexpr int unknownFtmsMinRssi = -80;
    // of each device since the list of the devices found was emptied, for unknownFtmsMachine()
    QHash<QString, qint16> strongestRssi;
    // hrmDiscoveryAgent is the scan a tap on the heart rate tile or the Bluetooth icon started
    // (heartRateSensorSearch()), and how many sensors it offered
    bool hrmDiscoveryOnTap = false;
    int hrmDiscoveryOffered = 0;


    QTimer discoveryTimeout;
    bool discoveryFinishedHandled = false;
    int rescanCount = 0;
    qint64 rescanStartedMs = 0;
    // Android: while Bluetooth is off, asks the adapter every 2 s whether it is on again
    QTimer bluetoothOffPoll;
    bool noPermissionAtStart = false;
    QTimer rescanTimer;
    qint64 nextRescanMs = 0;
    bool rescanStopped = false;
    bool gymModeWindowOpen = false;
    // Android 7.0 and later ignore the scan starts after the 5th one in this window
    static constexpr qint64 scanStartWindowMs = 30000;
    QList<qint64> scanStartsMs;
    void pruneScanStarts(qint64 now);
    // The search of searchForDeviceList() with a device connected: what it finds is not connected
    bool deviceListScan = false;
    bool fakeDeviceOn() const;
    // A DirCon machine is chosen in the settings: it goes before the fake device until discoveryTimeout, 15 s after the
    // start
    bool fakeDeviceWaitsForDircon() const;
    // Makes the fake device on in the settings, if any, as soon as the main page is ready
    void makeFakeDeviceAtStart();
    // The fake device was made by makeFakeDeviceAtStart(), or the chosen DirCon machine was connected before the end of the
    // search: the search goes on for the MOXY6 and CORE sensors
    bool searchBesideDevice = false;
    // These two are connected by name, with no setting. Needs a device(). False: b is neither, or one is there already
    bool connectMoxyOrCoreSensor(const QBluetoothDeviceInfo &b);

#ifdef Q_OS_IOS
    lockscreen *h = nullptr;
#endif

    /**
     * @brief Store the name and other info in the settings.
     * @param b The bluetooth device info.
     */
    void setLastBluetoothDevice(const QBluetoothDeviceInfo &b);
    void signalBluetoothDeviceConnected(bluetoothdevice *b);
  signals:
    void deviceConnected(QBluetoothDeviceInfo b);
    void deviceFound(QString name);
    void manualDeviceNotFound(QString name);
    // Nothing connected after two searches, and an FTMS machine nearby QZ doesn't know (unknownFtmsMachine())
    void unknownFtmsMachineFound(const QString &name);
    void searchingStop();
    // A heart rate sensor nearby while none is chosen and no heart rate comes (heartRateSensorScan()).
    // address: the Bluetooth address, the device UUID on iOS; onTap: found by the search a tap started
    // (heartRateSensorSearch()), not by the background one
    void heartRateSensorFound(const QString &name, const QString &address, int rssi, bool onTap);
    void ftmsAccessoryConnected(smartspin2k *d);

    void bluetoothDeviceConnected(bluetoothdevice *b);
    void bluetoothDeviceDisconnected();
    void zwiftClickPlus();
    void zwiftClickMinus();
    void zwiftPlayPlus();
    void zwiftPlayMinus();
    void zwiftPlayLeftUp(bool pressed);
    void zwiftPlayLeftDown(bool pressed);
    void zwiftPlayLeftLeft(bool pressed);
    void zwiftPlayLeftRight(bool pressed);
    void zwiftPlayLeftShoulder(bool pressed);
    void zwiftPlayLeftPower(bool pressed);
    void zwiftPlayLeftPaddle(int value);
    void zwiftRideLeftShiftUp(bool pressed);
    void zwiftRideLeftShiftDown(bool pressed);
    void zwiftRideLeftPower(bool pressed);
    void zwiftRideLeftPowerUp(bool pressed);
    void zwiftRideLeftOnOff(bool pressed);
    void zwiftPlayRightY(bool pressed);
    void zwiftPlayRightZ(bool pressed);
    void zwiftPlayRightA(bool pressed);
    void zwiftPlayRightB(bool pressed);
    void zwiftPlayRightShoulder(bool pressed);
    void zwiftPlayRightPower(bool pressed);
    void zwiftPlayRightPaddle(int value);
    void zwiftRideRightZAlt(bool pressed);
    void zwiftRideRightShiftUp(bool pressed);
    void zwiftRideRightShiftDown(bool pressed);
    void zwiftRideRightPower(bool pressed);
    void zwiftRideRightPowerUp(bool pressed);
    void zwiftRideRightOnOff(bool pressed);
  public slots:
    void restart();
    // Connects the heart rate sensor without a restart. name: the one chosen (OK in Heart Rate Options, Connect on the
    // offer bar); empty – a tap on the heart rate tile or the Bluetooth icon: the saved one, or with none chosen a
    // search for one to offer.
    // address: of the sensor shown on the bar, so another one with the same name is not connected; empty – any.
    void reconnectHeartRateBelt(const QString &name = QString(), const QString &address = QString());
    // A tap on the cadence or step count tile: looks for the chosen cadence and power sensors not found yet
    void searchChosenSensors();
    void selectGymModeDevice(const QString &deviceName);
    void debug(const QString &string);
    void heartRate(uint8_t heart);
    void deviceDiscovered(const QBluetoothDeviceInfo &device);
  private slots:
    void onDirconDeviceDiscovered(const QString &displayName);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 12, 0))
    void deviceUpdated(const QBluetoothDeviceInfo &device, QBluetoothDeviceInfo::Fields updateFields);
#endif
    void canceled();
    void finished();
    void speedChanged(double);
    void inclinationChanged(double, double);
    void connectedAndDiscovered();
    void controllerGearDown();
    void controllerGearUp();
    void controllerGearDownWithMyWhoosh();
    void controllerGearUpWithMyWhoosh();
    void gearDown();
    void gearUp();
    void gearFailedDown();
    void gearFailedUp();

  signals:
};

#endif // BLUETOOTH_H
