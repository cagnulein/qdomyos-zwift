#ifndef IO_UNDER_QT
#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <dispatch/dispatch.h>

#include <QDebug>

#include "ios/ios_background_keepalive.h"
#include "ios/ios_floating_metrics.h"

namespace {

// 1 second of 8 kHz mono 16 bit silence, wrapped in a minimal WAV container.
NSData *QZSilentWavData() {
    const uint32_t sampleRate = 8000;
    const uint16_t channels = 1;
    const uint16_t bitsPerSample = 16;
    const uint32_t byteRate = sampleRate * channels * (bitsPerSample / 8);
    const uint16_t blockAlign = channels * (bitsPerSample / 8);
    const uint32_t dataSize = byteRate; // one second
    const uint32_t riffSize = 36 + dataSize;
    const uint32_t fmtSize = 16;
    const uint16_t audioFormat = 1; // PCM

    NSMutableData *wav = [NSMutableData dataWithCapacity:44 + dataSize];
    [wav appendBytes:"RIFF" length:4];
    [wav appendBytes:&riffSize length:4];
    [wav appendBytes:"WAVE" length:4];
    [wav appendBytes:"fmt " length:4];
    [wav appendBytes:&fmtSize length:4];
    [wav appendBytes:&audioFormat length:2];
    [wav appendBytes:&channels length:2];
    [wav appendBytes:&sampleRate length:4];
    [wav appendBytes:&byteRate length:4];
    [wav appendBytes:&blockAlign length:2];
    [wav appendBytes:&bitsPerSample length:2];
    [wav appendBytes:"data" length:4];
    [wav appendBytes:&dataSize length:4];
    [wav increaseLengthBy:dataSize]; // zero filled == silence

    return wav;
}

} // namespace

@interface QZBackgroundKeepAlive : NSObject <AVAudioPlayerDelegate>
@property(nonatomic, strong) AVAudioPlayer *player;
@property(nonatomic, strong) dispatch_source_t watchdog;
@property(nonatomic, assign) NSTimeInterval lastWatchdogTick;
@property(nonatomic, assign) NSTimeInterval lastWatchdogLog;
@property(nonatomic, assign) NSTimeInterval lastRecoveryAttempt;
@property(nonatomic, assign) BOOL interrupted;
@property(nonatomic, assign) BOOL running;
+ (instancetype)shared;
- (void)start;
- (void)stop;
- (void)stopWatchdog;
- (void)checkPlayback;
@end

@implementation QZBackgroundKeepAlive

+ (instancetype)shared {
    static QZBackgroundKeepAlive *instance = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        instance = [[QZBackgroundKeepAlive alloc] init];
    });
    return instance;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleInterruption:)
                                                     name:AVAudioSessionInterruptionNotification
                                                   object:nil];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleMediaServicesReset:)
                                                     name:AVAudioSessionMediaServicesWereResetNotification
                                                   object:nil];
    }
    return self;
}

- (BOOL)activateSession {
    NSError *error = nil;
    AVAudioSession *session = [AVAudioSession sharedInstance];

    // MixWithOthers: we must never stop the music/podcast the user is listening
    // to while training.  Playback is the only category that keeps running when
    // the screen is locked.
    if (![session setCategory:AVAudioSessionCategoryPlayback
                  withOptions:AVAudioSessionCategoryOptionMixWithOthers
                        error:&error]) {
        qDebug() << "QZ iOS keepalive: setCategory failed"
                 << QString::fromUtf8(error.localizedDescription.UTF8String);
        return NO;
    }

    if (![session setActive:YES error:&error]) {
        qDebug() << "QZ iOS keepalive: setActive failed"
                 << QString::fromUtf8(error.localizedDescription.UTF8String);
        return NO;
    }

    return YES;
}

- (void)start {
    if (self.running) {
        return;
    }

    qDebug() << "QZ iOS keepalive: start requested, application state"
             << (int)UIApplication.sharedApplication.applicationState;
    if (![self activateSession]) {
        return;
    }

    NSError *error = nil;
    self.player = [[AVAudioPlayer alloc] initWithData:QZSilentWavData() error:&error];
    if (self.player == nil) {
        qDebug() << "QZ iOS keepalive: player creation failed"
                 << QString::fromUtf8(error.localizedDescription.UTF8String);
        return;
    }

    self.player.delegate = self;
    self.player.numberOfLoops = -1; // forever
    self.player.volume = 1.0;       // the samples are silence anyway
    [self.player prepareToPlay];

    if (![self.player play]) {
        qDebug() << "QZ iOS keepalive: play failed";
        self.player = nil;
        return;
    }

    self.running = YES;

    // iOS can stop the playback behind our back (interruptions, route changes,
    // media services restart).  If that happens while we are in background the
    // app gets suspended a few seconds later, so keep an eye on it.
    self.interrupted = NO;
    self.lastWatchdogTick = NSProcessInfo.processInfo.systemUptime;
    self.lastWatchdogLog = self.lastWatchdogTick;
    self.lastRecoveryAttempt = -1.0;
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    if (timer) {
        self.watchdog = timer;
        const uint64_t interval = 500 * NSEC_PER_MSEC;
        dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, interval),
                                  interval, 50 * NSEC_PER_MSEC);
        __weak QZBackgroundKeepAlive *weakSelf = self;
        dispatch_source_set_event_handler(timer, ^{
            [weakSelf checkPlayback];
        });
        dispatch_resume(timer);
    } else {
        qWarning() << "QZ iOS keepalive: dispatch watchdog creation failed";
    }

    qDebug() << "QZ iOS keepalive: started, watchdog 500 ms, playing"
             << self.player.isPlaying << "position" << self.player.currentTime;
}

- (void)stopWatchdog {
    if (self.watchdog) {
        dispatch_source_cancel(self.watchdog);
        self.watchdog = nil;
    }
}

- (void)stop {
    if (!self.running) {
        return;
    }

    self.running = NO;

    [self stopWatchdog];
    self.interrupted = NO;

    [self.player stop];
    self.player = nil;

    NSError *error = nil;
    if (!iosFloatingMetrics::running())
        [[AVAudioSession sharedInstance] setActive:NO
                       withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation
                             error:&error];

    qDebug() << "QZ iOS keepalive: stopped";
}

- (void)checkPlayback {
    if (!self.running) {
        return;
    }

    const NSTimeInterval now = NSProcessInfo.processInfo.systemUptime;
    const NSTimeInterval elapsed = now - self.lastWatchdogTick;
    self.lastWatchdogTick = now;
    if (elapsed > 1.5 || now - self.lastWatchdogLog >= 10.0) {
        self.lastWatchdogLog = now;
        qDebug() << "QZ iOS keepalive: watchdog tick, interval ms" << elapsed * 1000.0
                 << "playing" << self.player.isPlaying << "position" << self.player.currentTime
                 << "interrupted" << self.interrupted
                 << "application state" << (int)UIApplication.sharedApplication.applicationState;
    }

    // Bound repeated recovery attempts. Keep the old 10 s retry cadence
    // during interruptions: iOS does not always deliver an interruption-ended
    // notification, so do not permanently disable watchdog recovery.
    const NSTimeInterval retryInterval = self.interrupted ? 10.0 : 2.0;
    if (self.player.isPlaying ||
        (self.lastRecoveryAttempt >= 0.0 && now - self.lastRecoveryAttempt < retryInterval)) {
        return;
    }
    self.lastRecoveryAttempt = now;
    qDebug() << "QZ iOS keepalive: playback stopped unexpectedly, restarting";
    if ([self activateSession]) {
        const BOOL resumed = [self.player play];
        qDebug() << "QZ iOS keepalive: watchdog recovery result" << resumed;
    }
}

- (void)handleInterruption:(NSNotification *)notification {
    if (!self.running) {
        return;
    }

    NSNumber *type = notification.userInfo[AVAudioSessionInterruptionTypeKey];
    if (type.unsignedIntegerValue == AVAudioSessionInterruptionTypeEnded) {
        self.interrupted = NO;
        self.lastRecoveryAttempt = -1.0;
        qDebug() << "QZ iOS keepalive: interruption ended, resuming";
        if ([self activateSession]) {
            [self.player play];
        }
    } else {
        self.interrupted = YES;
        self.lastRecoveryAttempt = NSProcessInfo.processInfo.systemUptime;
        qDebug() << "QZ iOS keepalive: interruption began";
    }
}

- (void)handleMediaServicesReset:(NSNotification *)notification {
    Q_UNUSED(notification)
    if (!self.running) {
        return;
    }

    qDebug() << "QZ iOS keepalive: media services were reset, rebuilding the player";
    self.running = NO;
    [self stopWatchdog];
    self.interrupted = NO;
    self.player = nil;
    [self start];
}

- (void)audioPlayerDecodeErrorDidOccur:(AVAudioPlayer *)player error:(NSError *)error {
    Q_UNUSED(player)
    qDebug() << "QZ iOS keepalive: decode error"
             << (error ? QString::fromUtf8(error.localizedDescription.UTF8String) : QStringLiteral("(null)"));
}

@end

void iosBackgroundKeepAlive::start() { [[QZBackgroundKeepAlive shared] start]; }

void iosBackgroundKeepAlive::stop() { [[QZBackgroundKeepAlive shared] stop]; }

bool iosBackgroundKeepAlive::isRunning() { return [QZBackgroundKeepAlive shared].running == YES; }

#endif
