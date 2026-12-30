#ifndef IO_UNDER_QT
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <WatchConnectivity/WatchConnectivity.h>
#import <CoreBluetooth/CoreBluetooth.h>
#import <HealthKit/HealthKit.h>
#import <WebKit/WKWebsiteDataStore.h>
#import <AVFoundation/AVFoundation.h>
#import <objc/runtime.h>
#import <ConnectIQ/ConnectIQ.h>
#import "qdomyoszwift-Swift2.h"
#import "swiftDebug.h"
#import "swiftDebugBridge.h"
#include "ios/lockscreen.h"
#include "devices/bluetoothdevice.h"
#include <QDebug>
#include <QSettings>
#include "qzsettings.h"
#include "ios/AdbClient.h"
#include "ios/ios_eliteariafan.h"
#include "ios/ios_echelonconnectsport.h"
#include "ios/ios_zwiftclickremote.h"
#include "ios/ios_liveactivity.h"

@class virtualbike_ios_swift;
@class virtualbike_zwift;
@class virtualrower_zwift;
@class virtualtreadmill_zwift;
@class healthkit;
@class WorkoutTracking;

static healthkit* h = 0;
static virtualbike_ios_swift* _virtualbike = nil;
static virtualbike_zwift* _virtualbike_zwift = nil;
static virtualrower_zwift* _virtualrower = nil;
static virtualtreadmill_zwift* _virtualtreadmill_zwift = nil;
static WorkoutTracking* workoutTracking = nil;

static GarminConnect* Garmin = 0;

static AdbClient *_adb = 0;

static NSString *LockscreenStringFromCString(const char *message)
{
    if (!message)
    {
        return nil;
    }
    NSString *string = [[NSString alloc] initWithCString:message encoding:NSUTF8StringEncoding];
    if (!string)
    {
        string = [NSString stringWithFormat:@"(invalid UTF8) %s", message];
    }
    return string;
}

static HKWorkoutActivityType HistoricalHealthKitActivityType(unsigned short sport)
{
    switch (sport) {
    case 1: // FIT_SPORT_RUNNING
        return HKWorkoutActivityTypeRunning;
    case 11: // FIT_SPORT_WALKING
        return HKWorkoutActivityTypeWalking;
    case 2: // FIT_SPORT_CYCLING
        return HKWorkoutActivityTypeCycling;
    case 15: // FIT_SPORT_ROWING
        return HKWorkoutActivityTypeRowing;
    case 4: // FIT_SPORT_FITNESS_EQUIPMENT
        return HKWorkoutActivityTypeElliptical;
    default:
        return HKWorkoutActivityTypeOther;
    }
}

static HKQuantityType *HistoricalHealthKitDistanceType(unsigned short sport)
{
    switch (sport) {
    case 1:
    case 11:
        return [HKObjectType quantityTypeForIdentifier:HKQuantityTypeIdentifierDistanceWalkingRunning];
    case 2:
    case 4:
        return [HKObjectType quantityTypeForIdentifier:HKQuantityTypeIdentifierDistanceCycling];
    case 15:
        if (@available(iOS 18.0, *)) {
            return [HKObjectType quantityTypeForIdentifier:HKQuantityTypeIdentifierDistanceRowing];
        }
        return nil;
    default:
        return nil;
    }
}

static ios_eliteariafan* ios_eliteAriaFan = nil;
static ios_echelonconnectsport* ios_echelonConnectSport = nil;

static zwift_protobuf_layer* zwiftProtobufLayer = nil;

static NSString* profile_selected;

bool lockscreen::appleWatchAppInstalled() {
    static int lastState = -1; // -1 = not initialized, 0 = not supported/not paired, 1 = paired but no app, 2 = paired with app
    
    if ([WCSession isSupported]) {
        // Get the default session
        WCSession *session = [WCSession defaultSession];
        
        // Activate the session
        [session activateSession];
        
        // Check if a watch is paired and the app is installed
        if (session.isPaired && session.isWatchAppInstalled) {
            // An Apple Watch is paired and has the companion app installed
            if (lastState != 2) {
                qDebug() << "Apple Watch is paired and app is installed";
                lastState = 2;
            }
            return true;
        } else if (session.isPaired) {
            // An Apple Watch is paired but doesn't have the companion app
            if (lastState != 1) {
                qDebug() << "Apple Watch is paired but app is not installed";
                lastState = 1;
            }
            return false;
        } else {
            // No Apple Watch is paired
            if (lastState != 0) {
                qDebug() << "No Apple Watch is paired";
                lastState = 0;
            }
            return false;
        }
    } else {
        // This device doesn't support Watch connectivity
        if (lastState != 0) {
            qDebug() << "Watch connectivity is not supported on this device";
            lastState = 0;
        }
        return false;
    }
    return false;
}

void lockscreen::setTimerDisabled() {
    [UIApplication sharedApplication].idleTimerDisabled = YES;

    // Qt's UIScene lifecycle can activate a window without calling the
    // UIApplicationDelegate activation callback. Reassert the awake setting
    // for both application and scene activation, including after unlock.
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
        void (^restoreIdleTimer)(NSNotification *) = ^(NSNotification *notification) {
            UIApplication *application = [UIApplication sharedApplication];
            const bool wasDisabled = application.idleTimerDisabled;
            application.idleTimerDisabled = YES;
            qDebug() << "QZ iOS idle timer on activation:"
                     << QString::fromUtf8(notification.name.UTF8String)
                     << "wasDisabled:" << wasDisabled
                     << "nowDisabled:" << static_cast<bool>(application.idleTimerDisabled);
        };
        // These observers intentionally live until the process exits.
        [center addObserverForName:UIApplicationDidBecomeActiveNotification
                           object:nil
                            queue:[NSOperationQueue mainQueue]
                       usingBlock:restoreIdleTimer];
        if (@available(iOS 13.0, *)) {
            [center addObserverForName:UISceneDidActivateNotification
                               object:nil
                                queue:[NSOperationQueue mainQueue]
                           usingBlock:restoreIdleTimer];
        }
    });
}

void lockscreen::request()
{
    h = [[healthkit alloc] init];
    [h request];
    zwiftProtobufLayer = [[zwift_protobuf_layer alloc] init];
    if (@available(iOS 13, *)) {
        Garmin = [[GarminConnect alloc] init];
    }
    // just to be sure, I built the library for iOS17 only but theorically we can use any iOS version
    if (@available(iOS 17, *)) {
        workoutTracking = [[WorkoutTracking alloc] init];
        QSettings settings;
        [workoutTracking setExperimentalLiveWorkoutEnabled:settings.value(
            QZSettings::ios_native_workout_session, QZSettings::default_ios_native_workout_session).toBool()];
        [WorkoutTracking requestAuth];
        _adb = [[AdbClient alloc] initWithVerbose:YES];
    }
}

void lockscreen::startWorkout(unsigned short deviceType) {
    if(workoutTracking != nil && !appleWatchAppInstalled())
        [workoutTracking startWorkOutWithDeviceType:deviceType];
}

void lockscreen::stopWorkout() {
    if(workoutTracking != nil && !appleWatchAppInstalled())
        [workoutTracking stopWorkOut];
}

void lockscreen::recordHealthSegment() {
    if (@available(iOS 17, *)) {
        [workoutTracking recordHealthSegment];
    }
}

void lockscreen::recordHealthDistanceLap(double meters) {
    if (@available(iOS 17, *)) {
        [workoutTracking recordHealthDistanceLap:meters];
    }
}

void lockscreen::recordHealthLapReset() {
    if (@available(iOS 17, *)) {
        [workoutTracking recordHealthLapReset];
    }
}

bool lockscreen::canWriteHistoricalWorkoutToHealthKit(unsigned short sport) {
    if (![HKHealthStore isHealthDataAvailable]) {
        return false;
    }

    HKHealthStore *healthStore = [[HKHealthStore alloc] init];
    HKWorkoutType *workoutType = [HKObjectType workoutType];
    HKQuantityType *energyType = [HKObjectType quantityTypeForIdentifier:HKQuantityTypeIdentifierActiveEnergyBurned];
    HKQuantityType *distanceType = HistoricalHealthKitDistanceType(sport);

    if ([healthStore authorizationStatusForType:workoutType] != HKAuthorizationStatusSharingAuthorized ||
        !energyType || [healthStore authorizationStatusForType:energyType] != HKAuthorizationStatusSharingAuthorized) {
        return false;
    }

    return !distanceType || [healthStore authorizationStatusForType:distanceType] == HKAuthorizationStatusSharingAuthorized;
}

bool lockscreen::saveHistoricalWorkoutToHealthKit(unsigned short sport, double startTimestamp, double endTimestamp,
                                                   double distanceMeters, double calories) {
    if (endTimestamp <= startTimestamp || !canWriteHistoricalWorkoutToHealthKit(sport)) {
        return false;
    }

    HKHealthStore *healthStore = [[HKHealthStore alloc] init];
    HKWorkoutConfiguration *configuration = [[HKWorkoutConfiguration alloc] init];
    configuration.activityType = HistoricalHealthKitActivityType(sport);
    configuration.locationType = HKWorkoutSessionLocationTypeIndoor;

    HKWorkoutBuilder *builder = [[HKWorkoutBuilder alloc] initWithHealthStore:healthStore
                                                                configuration:configuration
                                                                       device:[HKDevice localDevice]];
    NSDate *startDate = [NSDate dateWithTimeIntervalSince1970:startTimestamp];
    NSDate *endDate = [NSDate dateWithTimeIntervalSince1970:endTimestamp];

    [builder beginCollectionWithStartDate:startDate completion:^(BOOL success, NSError *error) {
        if (!success) {
            qDebug() << "Historical Apple Health workout begin failed:" << error.localizedDescription.UTF8String;
            return;
        }

        NSMutableArray<HKSample *> *samples = [NSMutableArray array];
        HKQuantityType *energyType = [HKObjectType quantityTypeForIdentifier:HKQuantityTypeIdentifierActiveEnergyBurned];
        if (calories > 0 && energyType) {
            HKQuantity *energy = [HKQuantity quantityWithUnit:[HKUnit kilocalorieUnit] doubleValue:calories];
            [samples addObject:[HKQuantitySample quantitySampleWithType:energyType
                                                               quantity:energy
                                                              startDate:startDate
                                                                endDate:endDate]];
        }

        HKQuantityType *distanceType = HistoricalHealthKitDistanceType(sport);
        if (distanceMeters > 0 && distanceType) {
            HKQuantity *distance = [HKQuantity quantityWithUnit:[HKUnit meterUnit] doubleValue:distanceMeters];
            [samples addObject:[HKQuantitySample quantitySampleWithType:distanceType
                                                               quantity:distance
                                                              startDate:startDate
                                                                endDate:endDate]];
        }

        void (^finishWorkout)(void) = ^{
            [builder endCollectionWithEndDate:endDate completion:^(BOOL endSuccess, NSError *endError) {
                if (!endSuccess) {
                    qDebug() << "Historical Apple Health workout end failed:" << endError.localizedDescription.UTF8String;
                    return;
                }
                [builder finishWorkoutWithCompletion:^(HKWorkout *workout, NSError *finishError) {
                    if (finishError) {
                        qDebug() << "Historical Apple Health workout save failed:" << finishError.localizedDescription.UTF8String;
                    } else {
                        qDebug() << "Historical workout saved to Apple Health";
                    }
                }];
            }];
        };

        if (samples.count == 0) {
            finishWorkout();
        } else {
            [builder addSamples:samples completion:^(BOOL addSuccess, NSError *addError) {
                if (!addSuccess) {
                    qDebug() << "Historical Apple Health workout samples failed:" << addError.localizedDescription.UTF8String;
                    return;
                }
                finishWorkout();
            }];
        }
    }];

    return true;
}

long lockscreen::heartRate()
{
    return [h heartRate];
}

long lockscreen::stepCadence()
{
    return [h stepCadence];
}

void lockscreen::setKcal(double kcal)
{
    [h setKcalWithKcal:kcal];
}

void lockscreen::setTotalKcal(double totalKcal)
{
    [h setTotalKcalWithTotalKcal:totalKcal];
}

void lockscreen::setDistance(double distance)
{
    [h setDistanceWithDistance:distance];
}

void lockscreen::setSteps(double steps)
{
    [h setStepsWithSteps:steps];
}

void lockscreen::setPower(double power)
{
    [h setPowerWithPower:power];
}

void lockscreen::setElevationGain(double elevationGain)
{
    [h setElevationGainWithElevationGain:elevationGain];
}

void lockscreen::setCadence(double cadence)
{
    [h setCadenceWithCadence:cadence];
}
void lockscreen::setSpeed(double speed)
{
    [h setSpeedWithSpeed:speed];
}
void lockscreen::setHeartRate(unsigned char heartRate)
{
    if(h != nil) {
        [h setHeartRateWithHeartRate:heartRate];
    }
}


void lockscreen::virtualbike_ios()
{
    _virtualbike = [[virtualbike_ios_swift alloc] init];
}

void lockscreen::virtualbike_setHeartRate(unsigned char heartRate)
{
    if(_virtualbike != nil)
        [_virtualbike updateHeartRateWithHeartRate:heartRate];
    if(_virtualbike_zwift != nil)
        [_virtualbike_zwift updateHeartRateWithHeartRate:heartRate];
}

void lockscreen::virtualbike_setCadence(unsigned short crankRevolutions, unsigned short lastCrankEventTime)
{
    if(_virtualbike != nil)
        [_virtualbike updateCadenceWithCrankRevolutions:crankRevolutions LastCrankEventTime:lastCrankEventTime];
}

void lockscreen::workoutTrackingUpdate(double speed, unsigned short cadence, unsigned short watt,
                                       unsigned short currentCalories, unsigned long long currentSteps,
                                       unsigned char deviceType, double currentDistance, double totalKcal,
                                       double elevationGain, bool useMiles, unsigned char heartRate, int liveActivityHeartRate,
                                       const char *compactLeadingMetric, int compactLeadingValue, const char *compactTrailingMetric,
                                       int compactTrailingValue, double interruptedDistance,
                                       double interruptedCalories) {
    const double healthCadence = (deviceType == BIKE) ? cadence : cadence * 2.0;
    qDebug() << "Apple Health workout elevation gain:" << elevationGain;
    // a replay is a copy of a recorded workout: the first power would start a second one in Apple Health
    if(workoutTracking != nil && !appleWatchAppInstalled() && !WorkoutReplay::instance()->usedInSession())
        [workoutTracking addMetricsWithPower:watt cadence:healthCadence speed:speed * 100 kcal:currentCalories steps:currentSteps deviceType:deviceType distance:currentDistance totalKcal:totalKcal elevationGain:elevationGain heartRate:heartRate];

    // Start Live Activity on first update, then keep updating
    if (!ios_liveactivity::isLiveActivityRunning()) {
        ios_liveactivity::startLiveActivity("QZ", useMiles, compactLeadingMetric, compactTrailingMetric);
    }
    ios_liveactivity::updateLiveActivity(speed, cadence, watt, liveActivityHeartRate,
                                         currentDistance + interruptedDistance, currentCalories + interruptedCalories, useMiles,
                                         compactLeadingMetric, compactLeadingValue, compactTrailingMetric,
                                         compactTrailingValue);
}

void lockscreen::virtualbike_zwift_ios(bool disable_hr, bool garmin_bluetooth_compatibility, bool zwift_play_emulator, bool watt_bike_emulator, bool tacx, bool steering)
{
    _virtualbike_zwift = [[virtualbike_zwift alloc] initWithDisable_hr:disable_hr garmin_bluetooth_compatibility:garmin_bluetooth_compatibility zwift_play_emulator:zwift_play_emulator watt_bike_emulator:watt_bike_emulator tacx:tacx steering:steering];
}

void lockscreen::virtualbike_setSteeringAngle(float angle)
{
    if (_virtualbike_zwift != nil)
        [_virtualbike_zwift updateSteeringAngle:angle];
}


void lockscreen::virtualrower_ios()
{
    _virtualrower = [[virtualrower_zwift alloc] init];
}

void lockscreen::virtualrower_ios_pm5(bool pm5Mode)
{
    _virtualrower = [[virtualrower_zwift alloc] initWithPm5Mode:pm5Mode];
}

double lockscreen::virtualbike_getCurrentSlope()
{
    if(_virtualbike_zwift != nil)
    {
        return [_virtualbike_zwift readCurrentSlope];
    }
    return 0;
}

double lockscreen::virtualbike_getCurrentCRR()
{
    if(_virtualbike_zwift != nil)
    {
        return [_virtualbike_zwift readCurrentCRR];
    }
    return 0;
}

double lockscreen::virtualbike_getCurrentCW()
{
    if(_virtualbike_zwift != nil)
    {
        return [_virtualbike_zwift readCurrentCW];
    }
    return 0;
}

double lockscreen::virtualbike_getPowerRequested()
{
    if(_virtualbike_zwift != nil)
    {
        return [_virtualbike_zwift readPowerRequested];
    }
    return 0;
}

bool lockscreen::virtualbike_updateFTMS(UInt16 normalizeSpeed, UInt8 currentResistance, UInt16 currentCadence, UInt16 currentWatt, UInt16 CrankRevolutions, UInt16 LastCrankEventTime, signed short Gears, UInt16 currentCalories, UInt32 Distance, UInt8 deviceType)
{
    if(_virtualbike_zwift != nil)
        return [_virtualbike_zwift updateFTMSWithNormalizeSpeed:normalizeSpeed currentCadence:currentCadence currentResistance:currentResistance currentWatt:currentWatt CrankRevolutions:CrankRevolutions LastCrankEventTime:LastCrankEventTime Gears:Gears];
    return 0;
}

bool lockscreen::virtualrower_updateFTMS(UInt16 normalizeSpeed, UInt8 currentResistance, UInt16 currentCadence, UInt16 currentWatt, UInt16 CrankRevolutions, UInt16 LastCrankEventTime, UInt16 StrokesCount, UInt32 Distance, UInt16 KCal, UInt16 Pace, UInt8 deviceType)
{
    if(_virtualrower != nil)
        return [_virtualrower updateFTMSWithNormalizeSpeed:normalizeSpeed currentCadence:currentCadence currentResistance:currentResistance currentWatt:currentWatt CrankRevolutions:CrankRevolutions LastCrankEventTime:LastCrankEventTime StrokesCount:StrokesCount Distance:Distance KCal:KCal Pace:Pace];
    return 0;
}

void lockscreen::virtualrower_setHeartRate(unsigned char heartRate)
{
    if(_virtualrower != nil)
        [_virtualrower updateHeartRateWithHeartRate:heartRate];
}

void lockscreen::virtualrower_setPM5Mode(bool enabled)
{
    if(_virtualrower != nil)
        [_virtualrower setPM5ModeWithEnabled:enabled];
}


// virtual treadmill
void lockscreen::virtualtreadmill_zwift_ios(bool garmin_bluetooth_compatibility, bool bike_cadence_sensor, bool disable_hr)
{
    _virtualtreadmill_zwift = [[virtualtreadmill_zwift alloc] initWithGarmin_bluetooth_compatibility:garmin_bluetooth_compatibility bike_cadence_sensor:bike_cadence_sensor disable_hr:disable_hr];
}

void lockscreen::virtualtreadmill_setHeartRate(unsigned char heartRate)
{
    if(_virtualtreadmill_zwift != nil)
        [_virtualtreadmill_zwift updateHeartRateWithHeartRate:heartRate];
}

double lockscreen::virtualtreadmill_getCurrentSlope()
{
    if(_virtualtreadmill_zwift != nil)
    {
        return [_virtualtreadmill_zwift readCurrentSlope];
    }
    return 0;
}

uint64_t lockscreen::virtualtreadmill_lastChangeCurrentSlope()
{
    if(_virtualtreadmill_zwift != nil)
    {
        return [_virtualtreadmill_zwift lastChangeCurrentSlope];
    }
    return 0;
}

double lockscreen::virtualtreadmill_getPowerRequested()
{
    if(_virtualtreadmill_zwift != nil)
    {
        return [_virtualtreadmill_zwift readPowerRequested];
    }
    return 0;
}

double lockscreen::virtualtreadmill_getRequestedSpeed()
{
    if(_virtualtreadmill_zwift != nil)
    {
        return [_virtualtreadmill_zwift readRequestedSpeed];
    }
    return 0;
}

uint64_t lockscreen::virtualtreadmill_lastChangeRequestedSpeed()
{
    if(_virtualtreadmill_zwift != nil)
    {
        return [_virtualtreadmill_zwift lastChangeRequestedSpeed];
    }
    return 0;
}

void lockscreen::virtualtreadmill_enableControlPointForwarding(const QByteArray &speedRange,
                                                             const QByteArray &inclineRange) {
    [_virtualtreadmill_zwift
        enableControlPointForwardingWithSpeedRange:[NSData dataWithBytes:speedRange.constData() length:speedRange.size()]
        inclineRange:[NSData dataWithBytes:inclineRange.constData() length:inclineRange.size()]];
}

QByteArray lockscreen::virtualtreadmill_takeControlPointWrite() {
    NSData *data = [_virtualtreadmill_zwift takeControlPointWrite];
    return data ? QByteArray(static_cast<const char *>(data.bytes), static_cast<int>(data.length)) : QByteArray();
}

void lockscreen::virtualtreadmill_clearControlPointWrites() {
    [_virtualtreadmill_zwift clearControlPointWrites];
}

bool lockscreen::virtualtreadmill_updateFTMS(UInt16 normalizeSpeed, UInt8 currentResistance, UInt16 currentCadence, UInt16 currentWatt, UInt16 currentInclination, UInt64 currentDistance, double elevationGain, unsigned short currentCalories, qint32 currentSteps,  unsigned short elapsedSeconds, UInt8 deviceType)
{
    if(_virtualtreadmill_zwift != nil)
        return [_virtualtreadmill_zwift updateFTMSWithNormalizeSpeed:normalizeSpeed currentCadence:currentCadence currentResistance:currentResistance currentWatt:currentWatt currentInclination:currentInclination currentDistance:currentDistance elapsedTimeSeconds:elapsedSeconds];
    return 0;
}

int lockscreen::virtualbike_getLastFTMSMessage(unsigned char* message) {
    if(message) {
        if(_virtualbike_zwift != nil) {
            NSData* data = [_virtualbike_zwift getLastFTMSMessage];
            [data getBytes:message length:data.length];
            return (int)data.length;
        }
        return 0;
    }
    return 0;
}

int lockscreen::virtualbike_getLatestFTMSMessage(unsigned char* message) {
    if(message) {
        if(_virtualbike_zwift != nil) {
            NSData* data = [_virtualbike_zwift getLatestFTMSMessage];
            [data getBytes:message length:data.length];
            return (int)data.length;
        }
        return 0;
    }
    return 0;
}

int lockscreen::virtualrower_getLastFTMSMessage(unsigned char* message) {
    if(message) {
        if(_virtualrower != nil) {
            NSData* data = [_virtualrower getLastFTMSMessage];
            [data getBytes:message length:data.length];
            return (int)data.length;
        }
        return 0;
    }
    return 0;
}

void lockscreen::garminconnect_init() {
    [[ConnectIQ sharedInstance] initializeWithUrlScheme:@"org.cagnulein.connectiqcomms-ciq"
                                 uiOverrideDelegate:nil];
    
    [[ConnectIQ sharedInstance] showConnectIQDeviceSelection];
}

bool lockscreen::urlParser(const char *url) {
    NSString *sURL = [NSString stringWithCString:url encoding:NSASCIIStringEncoding];
    NSURL *URL = [NSURL URLWithString:[sURL stringByAddingPercentEscapesUsingEncoding:NSUTF8StringEncoding]];
    [Garmin urlParser: URL];
}

int lockscreen::getHR() {
    return [Garmin getHR];
}

int lockscreen::getFootCad() {
    return [Garmin getFootCad];
}

int lockscreen::getPower() {
    return [Garmin getPower];
}

double lockscreen::getSpeed() {
    return [Garmin getSpeed];
}

// getVolume

double lockscreen::getVolume()
{
    [[AVAudioSession sharedInstance] setActive:true error:0];
    return [[AVAudioSession sharedInstance] outputVolume];
}

void lockscreen::debug(const char* debugstring) {
    SwiftDebugLogCString(debugstring);
}

void lockscreen::nslog(const char* log) {
    if (!log)
    {
        return;
    }
    NSString *string = [[NSString alloc] initWithUTF8String:log];
    if (!string)
    {
        string = [NSString stringWithFormat:@"(invalid UTF8) %s", log];
    }
    SwiftDebugLogNSString(string);
    NSLog(@"%@", string);
}

void lockscreen::set_action_profile(const char* profile) {
    profile_selected = [[NSString alloc] initWithUTF8String:profile];
}

const char* lockscreen::get_action_profile() {
    return [profile_selected UTF8String];
}

void lockscreen::adb_connect(const char*  IP) {
    if(_adb == 0) {
        SwiftDebugLogNSString(@"ADB connect skipped: client not initialized");
        return;
    }

    NSString *ipString = nil;
    if (IP)
    {
        ipString = [NSString stringWithCString:IP encoding:NSASCIIStringEncoding];
    }

    if (!ipString)
    {
        NSString *loggedAddress = LockscreenStringFromCString(IP);
        if (loggedAddress)
        {
            SwiftDebugLogNSString([NSString stringWithFormat:@"ADB connect aborted: invalid address %@", loggedAddress]);
        }
        else
        {
            SwiftDebugLogNSString(@"ADB connect aborted: address is null");
        }
        return;
    }

    SwiftDebugLogNSString([NSString stringWithFormat:@"ADB connect request: %@", ipString]);

    [_adb connect:ipString didResponse:^(BOOL succ, NSString *result) {
        NSString *response = result ?: @"(no response)";
        SwiftDebugLogNSString([NSString stringWithFormat:@"ADB connect %@: %@", succ ? @"success" : @"failure", response]);

    }];
}
    
void lockscreen::adb_sendcommand(const char* command) {
    if(_adb == 0) {
        SwiftDebugLogNSString(@"ADB sendcommand skipped: client not initialized");
        return;
    }

    NSString *commandString = nil;
    if (command)
    {
        commandString = [NSString stringWithCString:command encoding:NSASCIIStringEncoding];
    }

    if (!commandString)
    {
        NSString *loggedCommand = LockscreenStringFromCString(command);
        if (loggedCommand)
        {
            SwiftDebugLogNSString([NSString stringWithFormat:@"ADB sendcommand aborted: invalid command %@", loggedCommand]);
        }
        else
        {
            SwiftDebugLogNSString(@"ADB sendcommand aborted: command is null");
        }
        return;
    }

    SwiftDebugLogNSString([NSString stringWithFormat:@"ADB sendcommand request: %@", commandString]);

    [_adb shell:commandString didResponse:^(BOOL succ, NSString *result) {
        NSString *response = result ?: @"(no response)";
        SwiftDebugLogNSString([NSString stringWithFormat:@"ADB sendcommand %@: %@", succ ? @"success" : @"failure", response]);

    }];
}

void lockscreen::eliteAriaFan() {
    ios_eliteAriaFan = [[ios_eliteariafan alloc] init];
}

void lockscreen::eliteAriaFan_fanSpeedRequest(unsigned char speed) {
    if(ios_eliteAriaFan) {
        [ios_eliteAriaFan fanSpeedRequest:speed];
    }
}

void lockscreen::echelonConnectSport(const char*  Name, void* deviceClass) {
    NSString *deviceName = [NSString stringWithCString:Name encoding:NSASCIIStringEncoding];
    ios_echelonConnectSport = [[ios_echelonconnectsport alloc] init:deviceName qtDevice:deviceClass];
}

void lockscreen::echelonConnectSport_WriteCharacteristic(unsigned char* qdata, unsigned char length) {
    if(ios_echelonConnectSport) {
        [ios_echelonConnectSport writeCharacteristc:qdata length:length ];
    }
}

void lockscreen::zwift_api_decodemessage_player(const char* data, int len) {
    NSData *d = [NSData dataWithBytes:data length:len];
    [zwiftProtobufLayer getPlayerStateWithValue:d];
}

float lockscreen::zwift_api_getaltitude() {
    return [zwiftProtobufLayer getAltitude];
}

int lockscreen::zwift_api_getdistance() {
    return [zwiftProtobufLayer getDistance];
}

float lockscreen::zwift_api_getlatitude() {
    return [zwiftProtobufLayer getLatitude];
}

float lockscreen::zwift_api_getlongitude() {
    return [zwiftProtobufLayer getLongitude];
}

QByteArray lockscreen::zwift_hub_inclinationCommand(double inclination) {
    NSError *error = nil;
    NSData *command = [ZwiftHubBike inclinationCommandWithInclination:inclination error:&error];

    if (error) {
        qDebug() << "error zwift_hub_inclinationCommand: " << error;
        return QByteArray();
    } else {
        const char* bytes = static_cast<const char*>([command bytes]);
        NSUInteger length = [command length];
        return QByteArray(bytes, length);
    }
}

QByteArray lockscreen::zwift_hub_setGearsCommand(unsigned int gears) {
    NSError *error = nil;
    NSData *command = [ZwiftHubBike setGearCommandWithGears:gears error:&error];

    if (error) {
        qDebug() << "error zwift_hub_setGearsCommand: " << error;
        return QByteArray();
    } else {
        const char* bytes = static_cast<const char*>([command bytes]);
        NSUInteger length = [command length];
        return QByteArray(bytes, length);
    }
}

// Function to get power value from buffer data
uint32_t lockscreen::zwift_hub_getPowerFromBuffer(const QByteArray& buffer) {
    NSData *data = [NSData dataWithBytes:buffer.constData() length:buffer.length()];
    
    uint32_t power = [ZwiftHubBike getPowerFromBufferWithBuffer:data];
    return power;
}

// Function to get cadence value from buffer data
uint32_t lockscreen::zwift_hub_getCadenceFromBuffer(const QByteArray& buffer) {
    NSData *data = [NSData dataWithBytes:buffer.constData() length:buffer.length()];
    
    uint32_t cadence = [ZwiftHubBike getCadenceFromBufferWithBuffer:data];
    return cadence;
}

static NSMutableDictionary<NSValue*, ios_zwiftclickremote*>* ios_zwiftClickRemotes = nil;

void lockscreen::zwiftClickRemote(const char* Name, const char* UUID, void* deviceClass) {
    NSString *deviceName = [NSString stringWithCString:Name encoding:NSASCIIStringEncoding];
    NSString *deviceUUID = [NSString stringWithCString:UUID encoding:NSASCIIStringEncoding];
    
    // Initialize the dictionary if needed
    if (ios_zwiftClickRemotes == nil) {
        ios_zwiftClickRemotes = [[NSMutableDictionary alloc] init];
    }
    
    // Create a key using the pointer value
    NSValue *key = [NSValue valueWithPointer:deviceClass];
    
    // Create a new instance for this device, passing both name and UUID
    ios_zwiftclickremote *remote = [[ios_zwiftclickremote alloc] initWithNameAndUUID:deviceName uuid:deviceUUID qtDevice:deviceClass];
    
    // Store in dictionary using the device pointer as key
    [ios_zwiftClickRemotes setObject:remote forKey:key];
}


void lockscreen::zwiftClickRemote_WriteCharacteristic(unsigned char* qdata, unsigned char length, void* deviceClass) {
    if (ios_zwiftClickRemotes == nil) return;

    // Get the specific remote for this device
    NSValue *key = [NSValue valueWithPointer:deviceClass];
    ios_zwiftclickremote *remote = [ios_zwiftClickRemotes objectForKey:key];

    if(remote) {
        [remote writeCharacteristic:qdata length:length];
    }
}

void lockscreen::zwiftClickRemote_ForceReconnect(void* deviceClass) {
    if (!ios_zwiftClickRemotes)
        return;
    NSValue *key = [NSValue valueWithPointer:deviceClass];
    ios_zwiftclickremote *remote = [ios_zwiftClickRemotes objectForKey:key];
    if (remote)
        [remote forceReconnect];
}

bool lockscreen::isInMultiWindowMode() {
    // Check if we're on iPad and in multi-window mode (Stage Manager, Split View, Slide Over)
    if (UIDevice.currentDevice.userInterfaceIdiom != UIUserInterfaceIdiomPad) {
        return false;
    }

    if (@available(iOS 13.0, *)) {
        // Get the foreground active scene
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if (scene.activationState == UISceneActivationStateForegroundActive &&
                [scene isKindOfClass:[UIWindowScene class]]) {
                UIWindowScene *windowScene = (UIWindowScene *)scene;

                // Get the window bounds and screen bounds
                CGRect windowBounds = windowScene.coordinateSpace.bounds;
                CGRect screenBounds = windowScene.screen.bounds;

                // If window is smaller than screen in either dimension, we're in multi-window mode
                // Add a small tolerance for floating point comparison
                if (windowBounds.size.width < screenBounds.size.width - 1 ||
                    windowBounds.size.height < screenBounds.size.height - 1) {
                    return true;
                }
            }
        }
    }

    return false;
}

void lockscreen::clearWebViewCache() {
    if (@available(iOS 9.0, *)) {
        NSSet *websiteDataTypes = [WKWebsiteDataStore allWebsiteDataTypes];
        NSDate *dateFrom = [NSDate dateWithTimeIntervalSince1970:0];
        [[WKWebsiteDataStore defaultDataStore] removeDataOfTypes:websiteDataTypes
                                                  modifiedSince:dateFrom
                                              completionHandler:^{}];
    }
    [[NSURLCache sharedURLCache] removeAllCachedResponses];
    NSHTTPCookieStorage *cookieStorage = [NSHTTPCookieStorage sharedHTTPCookieStorage];
    for (NSHTTPCookie *cookie in cookieStorage.cookies) {
        [cookieStorage deleteCookie:cookie];
    }
}

double lockscreen::systemFontScale() {
    // Body text is 17 pt at the default Dynamic Type size. The size category is passed in:
    // outside a UIKit call the current trait collection may still hold the old one
    const CGFloat body = 17.0;
    UITraitCollection *traits = [UITraitCollection traitCollectionWithPreferredContentSizeCategory:
                                     UIApplication.sharedApplication.preferredContentSizeCategory];
    const CGFloat scaled = [[UIFontMetrics defaultMetrics] scaledValueForValue:body
                                                compatibleWithTraitCollection:traits];
    return scaled > 0 ? scaled / body : 1.0;
}

bool lockscreen::systemDarkMode() {
    // The screen carries the appearance of the system, not an override of a window
    if (@available(iOS 13.0, *)) {
        return UIScreen.mainScreen.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark;
    }
    return true;
}

// Status bar of the Qt window while setSystemBarsColor() has set its style. Qt writes its own
// style (light text, without Qt::MaximizeUsingFullscreenGeometryHint) into the view controller
// whenever the focus window changes, e.g. on the first tap, and hides the bar for a full screen
// window, the state the modern look takes the whole screen with: UIKit reads these instead.
// Qt has no API for the style and leaves it to native code (QTBUG-57062, Won't Do); Qt 6.8
// still sets it and hides the bar the same way (qiosviewcontroller.mm, updateProperties; 6.10:
// updateStatusBarProperties)
static bool qzStatusBarStyleSet = false;
static UIStatusBarStyle qzStatusBarStyle = UIStatusBarStyleLightContent;

// The getters are synthesized in QIOSViewController itself, so only its windows change.
// Inherited from UIViewController instead, a getter would change every view controller: left alone
static IMP qzOwnGetter(UIViewController *controller, SEL selector, Method *method) {
    *method = class_getInstanceMethod([controller class], selector);
    if (!*method || *method == class_getInstanceMethod([UIViewController class], selector)) {
        return nullptr;
    }
    return method_getImplementation(*method);
}

static void qzKeepStatusBar(UIViewController *controller) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        Method method;
        IMP original = qzOwnGetter(controller, @selector(preferredStatusBarStyle), &method);
        if (original) {
            method_setImplementation(method, imp_implementationWithBlock(^UIStatusBarStyle(UIViewController *self_) {
                if (qzStatusBarStyleSet) {
                    return qzStatusBarStyle;
                }
                return ((UIStatusBarStyle(*)(id, SEL))original)(self_, @selector(preferredStatusBarStyle));
            }));
        }
        IMP originalHidden = qzOwnGetter(controller, @selector(prefersStatusBarHidden), &method);
        if (originalHidden) {
            method_setImplementation(method, imp_implementationWithBlock(^BOOL(UIViewController *self_) {
                if (qzStatusBarStyleSet) {
                    return NO;
                }
                return ((BOOL(*)(id, SEL))originalHidden)(self_, @selector(prefersStatusBarHidden));
            }));
        }
    });
}

static NSArray<UIWindow *> *qzAppWindows() {
    NSMutableArray<UIWindow *> *windows = [NSMutableArray array];
    if (@available(iOS 13.0, *)) {
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if ([scene isKindOfClass:[UIWindowScene class]]) {
                [windows addObjectsFromArray:((UIWindowScene *)scene).windows];
            }
        }
    } else {
        [windows addObjectsFromArray:UIApplication.sharedApplication.windows];
    }
    return windows;
}

void lockscreen::setSystemBarsColor(double red, double green, double blue, bool darkPage) {
    UIColor *color = [UIColor colorWithRed:red green:green blue:blue alpha:1.0];
    UIStatusBarStyle style = UIStatusBarStyleLightContent;
    if (!darkPage) {
        if (@available(iOS 13.0, *)) {
            style = UIStatusBarStyleDarkContent;
        } else {
            style = UIStatusBarStyleDefault;
        }
    }

    for (UIWindow *window in qzAppWindows()) {
        UIViewController *controller = window.rootViewController;
        // Only the window of Qt (QIOSViewController); the keyboard and other system windows are left alone
        if (!controller || ![controller isKindOfClass:NSClassFromString(@"QIOSViewController")]) {
            continue;
        }
        window.backgroundColor = color;
        controller.view.backgroundColor = color;
        qzKeepStatusBar(controller);
        qzStatusBarStyle = style;
        qzStatusBarStyleSet = true;
        [controller setNeedsStatusBarAppearanceUpdate];
    }
}

void lockscreen::safeAreaInsets(double *top, double *bottom, double *left, double *right, double *width,
                                double *height) {
    *top = *bottom = *left = *right = *width = *height = 0;
    for (UIWindow *window in qzAppWindows()) {
        if (![window.rootViewController isKindOfClass:NSClassFromString(@"QIOSViewController")]) {
            continue;
        }
        const UIEdgeInsets insets = window.safeAreaInsets;
        *top = insets.top;
        *bottom = insets.bottom;
        *left = insets.left;
        *right = insets.right;
        *width = window.bounds.size.width;
        *height = window.bounds.size.height;
        return;
    }
}

// The view of a Qt window (QUIView) gets safeAreaInsetsDidChange from UIKit and hands it to
// QWindowSystemInterface::handleSafeAreaMarginsChanged() (quiview.mm), which in Qt 5.15 ends in an
// empty QWindowPrivate::processSafeAreaMarginsChanged() (qwindow_p.h): nothing reaches QML. The
// screen does not report it either: the iOS plugin of the app (qt-patches/ios/5.15.2) keeps the
// available geometry equal to the screen geometry. So the callback runs after Qt's own handler.
// Only QUIView's own method is replaced, the one of UIView is left alone
static void (*qzSafeAreaChanged)() = nullptr;

void lockscreen::setSafeAreaChangedCallback(void (*callback)()) {
    qzSafeAreaChanged = callback;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        Class viewClass = NSClassFromString(@"QUIView");
        SEL selector = @selector(safeAreaInsetsDidChange);
        Method method = viewClass ? class_getInstanceMethod(viewClass, selector) : nullptr;
        if (!method || method == class_getInstanceMethod([UIView class], selector)) {
            return;
        }
        IMP original = method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^(UIView *self_) {
            ((void (*)(id, SEL))original)(self_, selector);
            if (qzSafeAreaChanged) {
                qzSafeAreaChanged();
            }
        }));
    });
}

// The window of Qt (QUIWindow) sees the system switch between light and dark in
// traitCollectionDidChange: (qiosscreen.mm), but in Qt 5.15 that only rebuilds the palette:
// QWindowSystemInterface::handleThemeChange(nullptr) sends no event to the windows, and QML has
// no colour scheme to read (Qt 6.5 adds QStyleHints::colorSchemeChanged on the same call). So the
// callback runs after Qt's own handler, on the same condition. Only QUIWindow's own method is
// replaced, the one of UIWindow (the keyboard and the other windows) is left alone
static void (*qzSystemThemeChanged)() = nullptr;

void lockscreen::setSystemThemeChangedCallback(void (*callback)()) {
    qzSystemThemeChanged = callback;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        Class windowClass = NSClassFromString(@"QUIWindow");
        SEL selector = @selector(traitCollectionDidChange:);
        Method method = windowClass ? class_getInstanceMethod(windowClass, selector) : nullptr;
        if (!method || method == class_getInstanceMethod(class_getSuperclass(windowClass), selector)) {
            return;
        }
        IMP original = method_getImplementation(method);
        method_setImplementation(method, imp_implementationWithBlock(^(UIWindow *self_,
                                                                       UITraitCollection *previous) {
            ((void (*)(id, SEL, UITraitCollection *))original)(self_, selector, previous);
            if (@available(iOS 13.0, *)) {
                if (qzSystemThemeChanged && self_.screen == UIScreen.mainScreen &&
                    previous.userInterfaceStyle != self_.traitCollection.userInterfaceStyle) {
                    qzSystemThemeChanged();
                }
            }
        }));
    });
}

void lockscreen::shareFile(const char* path) {
    NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
    dispatch_async(dispatch_get_main_queue(), ^{
        UIWindow *window = nil;
        if (@available(iOS 13.0, *)) {
            for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
                if (scene.activationState == UISceneActivationStateForegroundActive &&
                    [scene isKindOfClass:[UIWindowScene class]]) {
                    for (UIWindow *w in ((UIWindowScene *)scene).windows) {
                        if (w.isKeyWindow) {
                            window = w;
                            break;
                        }
                    }
                }
            }
        }
        if (!window) {
            window = UIApplication.sharedApplication.windows.firstObject;
        }
        UIViewController *root = window.rootViewController;
        if (!root) {
            NSLog(@"shareFile: no view controller");
            return;
        }
        // over whatever is shown already
        while (root.presentedViewController) {
            root = root.presentedViewController;
        }
        UIActivityViewController *sheet = [[UIActivityViewController alloc] initWithActivityItems:@[url]
                                                                            applicationActivities:nil];
        // on iPad the sheet is a popover: from the middle of the screen, without an arrow
        sheet.popoverPresentationController.sourceView = root.view;
        sheet.popoverPresentationController.sourceRect =
            CGRectMake(CGRectGetMidX(root.view.bounds), CGRectGetMidY(root.view.bounds), 0, 0);
        sheet.popoverPresentationController.permittedArrowDirections = 0;
        [root presentViewController:sheet animated:YES completion:nil];
    });
}

void lockscreen::announceForAccessibility(const char* text) {
    NSString *message = text ? [NSString stringWithUTF8String:text] : nil;
    // called from the Qt GUI thread, which on iOS is the main thread of UIKit
    if (message.length == 0 || !UIAccessibilityIsVoiceOverRunning()) {
        return;
    }
    UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification, message);
}
#endif
