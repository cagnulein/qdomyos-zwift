// iPhone Duo geometry repair, adapted from #5129. Keep Qt's existing
// UIScene lifecycle and the current QML safe-area implementation.
#import <UIKit/UIKit.h>
#import <TargetConditionals.h>
#import <objc/runtime.h>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QWindow>
#include <QtMath>

#if __has_include(<UIKit/UIHingeInteraction.h>)
#import <UIKit/UIHingeInteraction.h>
#define QZ_HAS_DUO_HINGE 1
#endif

namespace {
char qzDuoHingeKey;
char qzDuoInteractionKey;
char qzDuoPendingKey;

bool qzIsDuo(UIView *root)
{
    if (!root.window || UI_USER_INTERFACE_IDIOM() != UIUserInterfaceIdiomPhone)
        return false;
    if ([objc_getAssociatedObject(root, &qzDuoHingeKey) boolValue])
        return true;
#if TARGET_OS_SIMULATOR
    // The pinned simulator may not deliver a hinge update on first layout.
    // These are the observed Duo cover/inner display dimensions in points.
    for (NSValue *value in @[[NSValue valueWithCGSize:root.window.bounds.size],
                             [NSValue valueWithCGSize:root.window.windowScene.coordinateSpace.bounds.size]]) {
        const CGSize size = value.CGSizeValue;
        const int a = qRound(qMin(size.width, size.height));
        const int b = qRound(qMax(size.width, size.height));
        if ((a == 466 && b == 678) || (a == 669 && b == 951))
            return true;
    }
#endif
    return false;
}

void qzRepairDuoGeometry(UIView *root)
{
    if (!qGuiApp || !qzIsDuo(root))
        return;

    // Only the main application window, not dialogs, keyboard, secondary
    // scenes or ordinary iPhones. Modern owns the full screen; classic
    // continues to use Qt's maximized/safe-area geometry.
    for (QWindow *window : qGuiApp->topLevelWindows()) {
        if (!window || !window->handle() || !window->isVisible() ||
            window->objectName() != QStringLiteral("stack"))
            continue;
        const bool full = window->windowStates().testFlag(Qt::WindowFullScreen);
        if (!full && !window->windowStates().testFlag(Qt::WindowMaximized))
            continue;

        UIView *view = reinterpret_cast<UIView *>(window->winId());
        if (!view || view.window != root.window || !view.superview ||
            ![view isDescendantOfView:root])
            continue;

        const CGRect bounds = full ? root.bounds : root.safeAreaLayoutGuide.layoutFrame;
        if (CGRectIsEmpty(bounds))
            continue;
        const CGRect frame = [root convertRect:bounds toView:view.superview];
        const QRect desired(qRound(frame.origin.x), qRound(frame.origin.y),
                            qRound(frame.size.width), qRound(frame.size.height));
        const QRect previous = window->geometry();
        if (previous != desired)
            window->setGeometry(desired);
        // Qt 5.15 can clamp the requested size against the old screen
        // geometry. QUIView::layoutSubviews reports the actual new frame
        // to Qt; let it issue the resize/expose events normally.
        if (!CGRectEqualToRect(view.frame, frame)) {
            view.frame = frame;
            [view setNeedsLayout];
        }
        if (previous != desired) {
            NSLog(@"QZ Duo geometry: scene=%@ root=%@ safe=%@ full=%d Qt=%d,%d %dx%d -> %d,%d %dx%d",
                  NSStringFromCGRect(root.window.windowScene.coordinateSpace.bounds),
                  NSStringFromCGRect(root.bounds),
                  NSStringFromCGRect(root.safeAreaLayoutGuide.layoutFrame), full,
                  previous.x(), previous.y(), previous.width(), previous.height(),
                  desired.x(), desired.y(), desired.width(), desired.height());
        }
    }
}

void qzScheduleDuoGeometry(UIView *root)
{
    if (!root || !qzIsDuo(root) || objc_getAssociatedObject(root, &qzDuoPendingKey))
        return;
    objc_setAssociatedObject(root, &qzDuoPendingKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    // Defer until UIKit has committed the scene/layout transaction. Never
    // force a synchronous expose event from inside viewDidLayoutSubviews.
    dispatch_async(dispatch_get_main_queue(), ^{
        objc_setAssociatedObject(root, &qzDuoPendingKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        qzRepairDuoGeometry(root);
    });
}

void qzAttachDuoHinge(UIView *root)
{
#if QZ_HAS_DUO_HINGE
    if (@available(iOS 27.1, *)) {
        if (!root.window || UI_USER_INTERFACE_IDIOM() != UIUserInterfaceIdiomPhone ||
            objc_getAssociatedObject(root, &qzDuoInteractionKey))
            return;
        UIHingeInteraction *interaction = [[UIHingeInteraction alloc]
            initWithUpdateHandler:^(UIHingeInteraction *sender, UIHingeInteractionUpdate *update) {
                UIView *view = sender.view;
                if (!view)
                    return;
                UIHinge *hinge = update.hinge;
                objc_setAssociatedObject(view, &qzDuoHingeKey, @(hinge != nil), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                if (hinge) {
                    NSLog(@"QZ Duo hinge: status=%ld angle=%0.4f", (long)hinge.status, hinge.angle);
                    qzScheduleDuoGeometry(view);
                }
            }];
        objc_setAssociatedObject(root, &qzDuoInteractionKey, interaction, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [root addInteraction:interaction];
#if !__has_feature(objc_arc)
        [interaction release];
#endif
    }
#else
    Q_UNUSED(root)
#endif
}

void qzInstallDuoLayout()
{
    if (@available(iOS 27.1, *)) {
        Class controller = NSClassFromString(@"QIOSViewController");
        SEL selector = @selector(viewDidLayoutSubviews);
        Method method = controller ? class_getInstanceMethod(controller, selector) : nullptr;
        if (!method)
            return;
        IMP original = method_getImplementation(method);
        IMP replacement = imp_implementationWithBlock(^(UIViewController *self) {
            ((void (*)(id, SEL))original)(self, selector);
            UIView *root = self.view;
            qzAttachDuoHinge(root);
            qzScheduleDuoGeometry(root);
        });
        // Do not exchange an inherited method on UIViewController globally.
        if (!class_addMethod(controller, selector, replacement, method_getTypeEncoding(method)))
            class_replaceMethod(controller, selector, replacement, method_getTypeEncoding(method));
    }
}
}
Q_COREAPP_STARTUP_FUNCTION(qzInstallDuoLayout)

#ifndef IO_UNDER_QT
#import <ConnectIQ/ConnectIQ.h>
#import "UIKit/UIKit.h"
#import "UserNotifications/UserNotifications.h"
#import <objc/runtime.h>
#include <QDebug>
#include <QMetaObject>
#include "homeform.h"
#include "lockscreen.h"
#include "authutils.h"
#include "ios/ios_background_keepalive.h"
#include "qzsettings.h"
#include <QSettings>

// Qt defines QIOSApplicationDelegate internally as a UIResponder-backed
// UIApplicationDelegate.  Keep the local declaration aligned with that shape
// so category methods can legally forward unhandled events to super.
@interface QIOSApplicationDelegate : UIResponder <UIApplicationDelegate, IQAppMessageDelegate, IQUIOverrideDelegate, IQDeviceEventDelegate>
@end

@interface QIOSApplicationDelegate (QZApplicationDelegate) <IQAppMessageDelegate, IQUIOverrideDelegate, IQDeviceEventDelegate>
@end

@interface UIApplication (QZKeyboardShortcuts)
- (void)qz_sendEvent:(UIEvent *)event;
@end

@implementation UIApplication (QZKeyboardShortcuts)

+ (void)load {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method originalMethod = class_getInstanceMethod(self, @selector(sendEvent:));
        Method swizzledMethod = class_getInstanceMethod(self, @selector(qz_sendEvent:));
        method_exchangeImplementations(originalMethod, swizzledMethod);
    });
}

- (void)qz_sendEvent:(UIEvent *)event {
    bool didHandleShortcut = false;

    if (@available(iOS 13.4, *)) {
        if ([event isKindOfClass:[UIPressesEvent class]]) {
            UIPressesEvent *pressesEvent = (UIPressesEvent *)event;
            for (UIPress *press in pressesEvent.allPresses) {
                if (press.phase != UIPressPhaseBegan) {
                    continue;
                }

                UIKey *key = press.key;
                if (key == nil || key.charactersIgnoringModifiers.length == 0) {
                    continue;
                }

                const QString sequence =
                    QString::fromUtf8(key.charactersIgnoringModifiers.UTF8String).trimmed().toUpper();
                if (homeform::singleton() && homeform::singleton()->handleKeyboardShortcut(sequence)) {
                    didHandleShortcut = true;
                }
            }
        }
    }

    if (!didHandleShortcut) {
        [self qz_sendEvent:event];
    }
}

@end

@implementation QIOSApplicationDelegate (QZApplicationDelegate)

- (BOOL)application:(UIApplication *)application
    didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    qDebug() << "QZ iOS launch";

#if TARGET_OS_SIMULATOR
    // Layout smoke tests do not exercise notifications. Leave all real
    // devices and other simulator launches on the normal permission path.
    if (!qEnvironmentVariableIsSet("QZ_DUO_SMOKE"))
#endif
    {
        UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
        [center requestAuthorizationWithOptions:UNAuthorizationOptionBadge
          completionHandler:^(BOOL granted, NSError *error){
              if(granted == YES) {
                  [[UIApplication sharedApplication] setMinimumBackgroundFetchInterval:UIApplicationBackgroundFetchIntervalMinimum];
              };
          }];
    }
		if (@available(iOS 13.0, *)) {
	    [self setupDynamicQuickActions];
		}

    return YES;
}

- (void)applicationWillEnterForeground:(UIApplication *)application {
    Q_UNUSED(application)
    qDebug() << "QZ iOS lifecycle: applicationWillEnterForeground";
}

- (void)applicationDidBecomeActive:(UIApplication *)application {
    Q_UNUSED(application)
    qDebug() << "QZ iOS lifecycle: applicationDidBecomeActive";

    // Start while fully in the foreground, before a first-time Zwift pairing.
    // Previously Keep Alive started only on Start_inner(), after a workout began.
    // This allows the Wi-Fi/DIRCON mDNS responder to keep processing queries if
    // the user backgrounds QZ before Zwift has discovered its virtual trainer.
    QSettings settings;
    if (settings.value(QZSettings::ios_background_keepalive, QZSettings::default_ios_background_keepalive).toBool()) {
        iosBackgroundKeepAlive::start();
        qDebug() << "QZ iOS lifecycle: background keepalive for discovery"
                 << iosBackgroundKeepAlive::isRunning();
    }
}

- (void)applicationWillResignActive:(UIApplication *)application {
    Q_UNUSED(application)
    qDebug() << "QZ iOS lifecycle: applicationWillResignActive";

    // The setting can be turned on while QZ is already open. Arm the audio
    // session before iOS suspends the app, even if Start was not pressed yet.
    // This does not override iOS restrictions on BLE background advertising.
    QSettings settings;
    if (settings.value(QZSettings::ios_background_keepalive, QZSettings::default_ios_background_keepalive).toBool()) {
        iosBackgroundKeepAlive::start();
    }
}

- (void)applicationDidEnterBackground:(UIApplication *)application {
    // With the background keep alive running the app stays in the "background"
    // state instead of being suspended, so every QTimer (homeform::update, the
    // per device refresh timers) and the BLE connections keep working.
    qDebug() << "QZ iOS lifecycle: applicationDidEnterBackground, remaining background time"
             << application.backgroundTimeRemaining;
}

- (void)pressesBegan:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event {
    bool didHandleShortcut = false;

    if (@available(iOS 13.4, *)) {
        for (UIPress *press in presses) {
            UIKey *key = press.key;
            if (key == nil || key.charactersIgnoringModifiers.length == 0) {
                continue;
            }

            const QString sequence =
                QString::fromUtf8(key.charactersIgnoringModifiers.UTF8String).trimmed().toUpper();
            if (homeform::singleton() && homeform::singleton()->handleKeyboardShortcut(sequence)) {
                didHandleShortcut = true;
            }
        }
    }

    if (!didHandleShortcut) {
        [super pressesBegan:presses withEvent:event];
    }
}

- (void)setupDynamicQuickActions {
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    NSString *documentsDirectory = [paths firstObject];
    NSString *profilesDirectory = [documentsDirectory stringByAppendingPathComponent:@"profiles"];
    
    NSError *error = nil;
    NSArray *files = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:profilesDirectory error:&error];
    if (error) {
        qWarning() << "Error reading files:" << QString::fromUtf8(error.localizedDescription.UTF8String);
        return;
    }
    
    NSMutableArray *quickActions = [NSMutableArray array];

    for (NSString *fileName in files) {
        if (quickActions.count >= 4) {
            break;
        }
        NSString *fileNameWithoutExtension = [fileName stringByDeletingPathExtension];
        UIApplicationShortcutIcon *icon = [UIApplicationShortcutIcon iconWithType:UIApplicationShortcutIconTypeCompose];
        UIApplicationShortcutItem *shortcutItem = [[UIApplicationShortcutItem alloc] initWithType:[@"org.cagnulein.qdomyoszwift." stringByAppendingString:fileNameWithoutExtension]
                                                                                localizedTitle:fileNameWithoutExtension
                                                                                localizedSubtitle:nil
                                                                                            icon:icon
                                                                                        userInfo:nil];
        [quickActions addObject:shortcutItem];
    }

    [UIApplication sharedApplication].shortcutItems = quickActions;
}

- (BOOL)application:(UIApplication *)application willFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
	if (@available(iOS 13.0, *)) {
    UIApplicationShortcutItem *shortcutItem = [launchOptions objectForKey:UIApplicationLaunchOptionsShortcutItemKey];
    if ([shortcutItem.type hasPrefix:@"org.cagnulein.qdomyoszwift."]) {
        qDebug() << "performActionForShortcutItem";
        NSString *fileName = [shortcutItem.type stringByReplacingOccurrencesOfString:@"org.cagnulein.qdomyoszwift." withString:@""];
        NSString *fileNameWithExtension = [fileName stringByAppendingString:@".qzs"];
        //self.selectedShortcutItem = fileNameWithExtension;
        lockscreen::set_action_profile([fileNameWithExtension UTF8String]);
        qDebug() << "performActionForShortcutItem" << QString::fromUtf8(lockscreen::get_action_profile());
    }
	}

    return YES;
}

- (void)application:(UIApplication *)application
performFetchWithCompletionHandler:(void (^)(UIBackgroundFetchResult result))completionHandler
{
}

- (BOOL)application:(UIApplication *)application
 continueUserActivity:(NSUserActivity *)userActivity
   restorationHandler:(void (^)(NSArray * _Nullable))restorationHandler
{
    Q_UNUSED(application)
    Q_UNUSED(restorationHandler)

    qDebug() << "QZ iOS continueUserActivity called: activityType="
             << QString::fromUtf8(userActivity.activityType.UTF8String);

    if ([userActivity.activityType isEqualToString:NSUserActivityTypeBrowsingWeb]) {
        NSURL *url = userActivity.webpageURL;
        qDebug() << "QZ iOS continueUserActivity webpageURL="
                 << (url ? sanitizedOAuthCallbackUrl(QString::fromUtf8(url.absoluteString.UTF8String))
                         : QStringLiteral("(null)"));
        if (url != nil && homeform::singleton()) {
            const QString callbackUrl = QString::fromUtf8(url.absoluteString.UTF8String);
            const QUrl qUrl(callbackUrl);
            if (qUrl.isValid() && qUrl.host() == QStringLiteral("www.qzfitness.com") &&
                qUrl.path().startsWith(QStringLiteral("/peloton/callback"))) {
                qDebug() << "QZ iOS continueUserActivity matched Peloton callback";
                QMetaObject::invokeMethod(homeform::singleton(), "handleOAuthCallbackUrl", Qt::QueuedConnection,
                                          Q_ARG(QString, callbackUrl));
                return YES;
            }
            qDebug() << "QZ iOS continueUserActivity ignored URL";
        }
    }

    qDebug() << "QZ iOS continueUserActivity returning NO";
    return NO;
}
@end
#endif
