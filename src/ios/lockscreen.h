#ifndef LOCKSCREEN_H
#define LOCKSCREEN_H

#include <QByteArray>

class lockscreen {
  public:
    void setTimerDisabled();
    void request();
    long heartRate();
    long stepCadence();
    void setKcal(double kcal);
    void setTotalKcal(double totalKcal);
    void setDistance(double distance);
    void setSteps(double steps);
    void setSpeed(double speed);
    void setPower(double power);
    void setCadence(double cadence);
    void setElevationGain(double elevationGain);
    void setHeartRate(unsigned char heartRate);
    void startWorkout(unsigned short deviceType);
    void stopWorkout();
    void recordHealthSegment();
    void recordHealthDistanceLap(double meters);
    void recordHealthLapReset();
    bool canWriteHistoricalWorkoutToHealthKit(unsigned short sport);
    bool saveHistoricalWorkoutToHealthKit(unsigned short sport, double startTimestamp, double endTimestamp,
                                          double distanceMeters, double calories);
    // Everything here is of this run of QZ, as Apple Health records it. The Live Activity shows the whole workout:
    // interruptedDistance (metres) and interruptedCalories are those of the interrupted workout it continues
    void workoutTrackingUpdate(double speed, unsigned short cadence, unsigned short watt, unsigned short currentCalories,
                               unsigned long long currentSteps, unsigned char deviceType, double currentDistance,
                               double totalKcal, double elevationGain, bool useMiles, unsigned char heartRate,
                               int liveActivityHeartRate, const char *compactLeadingMetric, int compactLeadingValue,
                               const char *compactTrailingMetric, int compactTrailingValue,
                               double interruptedDistance, double interruptedCalories);
    bool appleWatchAppInstalled();

    // virtualbike
    void virtualbike_ios();
    void virtualbike_setHeartRate(unsigned char heartRate);
    void virtualbike_setCadence(unsigned short crankRevolutions, unsigned short lastCrankEventTime);

    void virtualbike_zwift_ios(bool disable_hr, bool garmin_bluetooth_compatibility, bool zwift_play_emulator, bool watt_bike_emulator, bool tacx, bool steering = false);
    void virtualbike_setSteeringAngle(float angle);

    double virtualbike_getCurrentSlope();
    double virtualbike_getCurrentCRR();
    double virtualbike_getCurrentCW();
    double virtualbike_getPowerRequested();
    bool virtualbike_updateFTMS(unsigned short normalizeSpeed, unsigned char currentResistance, unsigned short currentCadence, unsigned short currentWatt, unsigned short CrankRevolutions, unsigned short LastCrankEventTime, signed short Gears, unsigned short currentCalories, unsigned int Distance, unsigned char deviceType);
    int virtualbike_getLastFTMSMessage(unsigned char *message);
    int virtualbike_getLatestFTMSMessage(unsigned char *message);

    // virtualrower
    void virtualrower_ios();
    void virtualrower_ios_pm5(bool pm5Mode);
    void virtualrower_setHeartRate(unsigned char heartRate);
    void virtualrower_setPM5Mode(bool enabled);
    bool virtualrower_updateFTMS(unsigned short normalizeSpeed, unsigned char currentResistance,
                                 unsigned short currentCadence, unsigned short currentWatt,
                                 unsigned short CrankRevolutions, unsigned short LastCrankEventTime,
                                 unsigned short StrokesCount, unsigned int Distance, unsigned short KCal,
                                 unsigned short Pace, unsigned char deviceType);
    int virtualrower_getLastFTMSMessage(unsigned char *message);

    // virtualtreadmill
    void virtualtreadmill_zwift_ios(bool garmin_bluetooth_compatibility, bool bike_cadence_sensor, bool disable_hr);
    void virtualtreadmill_setHeartRate(unsigned char heartRate);
    double virtualtreadmill_getCurrentSlope();
    uint64_t virtualtreadmill_lastChangeCurrentSlope();
    double virtualtreadmill_getPowerRequested();
    double virtualtreadmill_getRequestedSpeed();
    uint64_t virtualtreadmill_lastChangeRequestedSpeed();
    void virtualtreadmill_enableControlPointForwarding(const QByteArray &speedRange, const QByteArray &inclineRange);
    QByteArray virtualtreadmill_takeControlPointWrite();
    void virtualtreadmill_clearControlPointWrites();
    bool virtualtreadmill_updateFTMS(unsigned short normalizeSpeed, unsigned char currentResistance,
                                     unsigned short currentCadence, unsigned short currentWatt,
                                     unsigned short currentInclination, unsigned long long currentDistance, double elevationGain,
                                     unsigned short currentCalories, qint32 currentSteps, unsigned short elapsedSeconds,
                                     unsigned char deviceType);

    // volume
    double getVolume();

    // garmin
    bool urlParser(const char *url);
    void garminconnect_init();
    int getHR();
    int getFootCad();
    int getPower();
    double getSpeed();
    
    // debug
    static void debug(const char* debugstring);
    static void nslog(const char* log);
    
    //adb
    void adb_connect(const char* IP);
    void adb_sendcommand(const char* command);
    
    // Elite Aria Fan
    void eliteAriaFan();
    void eliteAriaFan_fanSpeedRequest(unsigned char speed);

    // Echelon Connect Sport
    void echelonConnectSport(const char*  Name, void* deviceClass);
    void echelonConnectSport_WriteCharacteristic(unsigned char* qdata, unsigned char length);

    // Wahoo KICKR/SNAP Bike
    void wahooKickrSnapBike(const char* Name, void* deviceClass);
    void writeCharacteristic(unsigned char* qdata, unsigned char length);

    // Zwift Click Remote
    void zwiftClickRemote(const char* Name, const char* UUID, void* deviceClass);
    void zwiftClickRemote_WriteCharacteristic(unsigned char* qdata, unsigned char length, void* deviceClass);
    void zwiftClickRemote_ForceReconnect(void* deviceClass);
    
    // Zwift API
    void zwift_api_decodemessage_player(const char* data, int len);
    float zwift_api_getaltitude();
    int zwift_api_getdistance();
    float zwift_api_getlatitude();
    float zwift_api_getlongitude();
    
    // Zwift Hub Protobuf
    static QByteArray zwift_hub_inclinationCommand(double inclination);
    static QByteArray zwift_hub_setGearsCommand(unsigned int gears);
    static uint32_t zwift_hub_getPowerFromBuffer(const QByteArray& buffer);
    static uint32_t zwift_hub_getCadenceFromBuffer(const QByteArray& buffer);
    
    // quick actions
    static void set_action_profile(const char* profile);
    static const char* get_action_profile();

    // multi-window detection for iPadOS
    static bool isInMultiWindowMode();

    // web view cache
    static void clearWebViewCache();

    // system text size (Dynamic Type): 1.0 at the default size
    static double systemFontScale();

    // dark appearance of the system (iOS 13+); true before iOS 13
    static bool systemDarkMode();

    // colour of the areas under the status bar and the home indicator, outside the Qt window,
    // and the status bar text: light on a dark page, dark on a light one. From then on the status bar
    // stays visible for a full screen window too
    static void setSystemBarsColor(double red, double green, double blue, bool darkPage);

    // safe area in points, as the UIWindow of Qt has it (status bar and cutout, home indicator),
    // whatever the geometry of the Qt window inside it, and the size of that UIWindow (the screen, or
    // the window of the app on an iPad with several apps on the screen)
    static void safeAreaInsets(double *top, double *bottom, double *left, double *right, double *width,
                               double *height);

    // callback on the main thread each time UIKit changes the safe area of the view of a Qt window
    // (status bar shown or hidden, the phone turned, the app window resized on an iPad)
    static void setSafeAreaChangedCallback(void (*callback)());

    // callback on the main thread each time the system switches between light and dark appearance
    // (iOS 13+) while the app runs; systemDarkMode() may answer differently then
    static void setSystemThemeChangedCallback(void (*callback)());

    // the share sheet with a file (a saved workout)
    static void shareFile(const char* path);

    // says a short text (a toast) with VoiceOver, when it is on
    static void announceForAccessibility(const char* text);
};

#endif // LOCKSCREEN_H
