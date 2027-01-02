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
#include "ios/ios_accessibility_helper.h"
#include "qzsettings.h"
#include <QSettings>
#include <QAccessible>
#include <QColor>
#include <QCoreApplication>
#include <QFont>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVector>
#include <QWindow>
// A private header of QtGui: by its path under include/QtGui, which the project has, not under a path of its own
#include <5.15.2/QtGui/qpa/qwindowsysteminterface.h>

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

// The window of the scene becomes the key one as soon as it is shown or its scene is active. Qt does it when it
// activates its window (QIOSWindow::requestActivateWindow, qioswindow.mm:290-304 of v5.15.2), but at the start there is
// no scene yet (qios-uiscene.patch), and the scene has no key window until the first touch (QTBUG-152760, open, Qt 6.12
// too). VoiceOver may never give a touch, and the file dialogs of Qt (qiosfiledialog.mm:119-121) and the support email are
// shown from the key window: with none, nothing opens. Another key window, of the system or of a sheet, is left as it is
static void qzMakeSceneWindowKey(UIWindowScene *scene) {
    UIWindow *shown = nil;
    for (UIWindow *window in scene.windows) {
        if (window.isKeyWindow)
            return;
        if (!shown && !window.hidden && [window isKindOfClass:NSClassFromString(@"QUIWindow")])
            shown = window;
    }
    if (!shown)
        return;
    [shown makeKeyWindow];
    qDebug() << "QZ iOS: the window of the scene is made key:" << bool(shown.isKeyWindow);
}

@implementation QIOSApplicationDelegate (QZApplicationDelegate)

- (BOOL)application:(UIApplication *)application
    didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    qDebug() << "QZ iOS launch";

    NSNotificationCenter *notifications = [NSNotificationCenter defaultCenter];
    [notifications addObserverForName:UIWindowDidBecomeVisibleNotification object:nil queue:nil
                           usingBlock:^(NSNotification *note) {
                               qzMakeSceneWindowKey(((UIWindow *)note.object).windowScene);
                           }];
    [notifications addObserverForName:UISceneDidActivateNotification object:nil queue:nil
                           usingBlock:^(NSNotification *note) {
                               if ([note.object isKindOfClass:[UIWindowScene class]])
                                   qzMakeSceneWindowKey((UIWindowScene *)note.object);
                           }];

    UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
    [center requestAuthorizationWithOptions:UNAuthorizationOptionBadge
      completionHandler:^(BOOL granted, NSError *error){
          if(granted == YES) {
              [[UIApplication sharedApplication] setMinimumBackgroundFetchInterval:UIApplicationBackgroundFetchIntervalMinimum];
          };
      }];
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

// VoiceOver's three-finger scroll. In Qt 5.15.2 -[accessibilityScroll:] runs the scroll action of the focused
// element only, and answers YES even when the element has none (quiaccessibilityelement.mm:199-226): the list under
// a focused row never moves. Qt 6 still does the same (6.8, dev); the reporter of QTBUG-141793 (6.9.3, 6.10.0)
// scrolls with Accessible.onScroll...Action handlers on every row. Here the gesture goes close to UIKit's scroll
// views: an element with its own Accessible.onScroll...Action keeps it; otherwise the nearest Flickable above the element
// (ListView, GridView, the content of a ScrollView) turns one page, and VoiceOver moves to the first element of the
// new page in its own order; when there is nothing more to show that way the answer is NO, and VoiceOver plays its
// border sound.
// The element class of Qt's iOS plugin (quiaccessibilityelement.h):
@interface QMacAccessibilityElement : UIAccessibilityElement
@property(readonly) QAccessible::Id axid;
@end

// The action Qt runs for the direction (quiaccessibilityelement.mm:199-226)
static QString qzQtScrollAction(UIAccessibilityScrollDirection direction) {
    switch (direction) {
    case UIAccessibilityScrollDirectionRight:
        return QAccessibleActionInterface::scrollRightAction();
    case UIAccessibilityScrollDirectionLeft:
        return QAccessibleActionInterface::scrollLeftAction();
    case UIAccessibilityScrollDirectionUp:
        return QAccessibleActionInterface::scrollUpAction();
    case UIAccessibilityScrollDirectionDown:
        return QAccessibleActionInterface::scrollDownAction();
    case UIAccessibilityScrollDirectionNext:
        return QAccessibleActionInterface::nextPageAction();
    case UIAccessibilityScrollDirectionPrevious:
        return QAccessibleActionInterface::previousPageAction();
    }
    return QString();
}

static qreal qzCoveredTop(QQuickItem *flickable, QQuickItem *content);

// One page of the Flickable along one axis; false when the content does not move that way (it fits in the view, or
// the view is already at that end). The vertical directions of UIKit follow the scroll bar: Down shows the page
// below. Left shows the page on the right, as a finger moving left would. A vertical page is the part of the view
// not under a header drawn over its top, so no strip of the content stays hidden behind the header on both pages.
static bool qzTurnPage(QQuickItem *flickable, bool vertical, bool forward) {
    const char *position = vertical ? "contentY" : "contentX";
    const qreal view = vertical ? flickable->height() : flickable->width();
    const qreal origin = flickable->property(vertical ? "originY" : "originX").toReal();
    const qreal size = flickable->property(vertical ? "contentHeight" : "contentWidth").toReal();
    const qreal startMargin = flickable->property(vertical ? "topMargin" : "leftMargin").toReal();
    const qreal endMargin = flickable->property(vertical ? "bottomMargin" : "rightMargin").toReal();
    QQuickItem *content = flickable->property("contentItem").value<QQuickItem *>();
    const qreal first = origin - startMargin;
    const qreal last = qMax(first, origin + size + endMargin - view);
    const qreal now = flickable->property(position).toReal();
    // up: the strip under the header now goes to the bottom of the previous page
    const qreal covered = vertical && !forward ? qzCoveredTop(flickable, content) : 0;
    const qreal next = forward ? qMin(now + view, last) : qMax(now - view + covered, first);
    if (view <= 0 || qAbs(next - now) < 1)
        return false;
    QMetaObject::invokeMethod(flickable, "cancelFlick");
    flickable->setProperty(position, next);
    if (vertical && forward) {
        // down: the header of the new page is known only on it (UiStickyHeader follows contentY at once, and its
        // height with it); the content right below the old page must not stay under it. Measured again once after
        // the step back, as the header there can be taller
        for (int i = 0; i < 2; ++i) {
            const qreal at = flickable->property(position).toReal();
            const qreal back = qMin(at, now + view - qzCoveredTop(flickable, content));
            if (back >= at || back <= now + 1)
                break;
            flickable->setProperty(position, back);
        }
    }
    qDebug() << "QZ VoiceOver scroll:" << flickable << position << now << "->"
             << flickable->property(position).toReal();
    return true;
}

// The nearest Flickable from item up that turns a page in the direction, or nullptr; *vertical - the axis it turned
// along. One that is not interactive is passed by, unless the page scrolls it itself and says so with
// scrolledByPage: true (the grid of the home page while its tiles are moved), as in qzScrollIntoView below and on
// Android (scrollsForScreenReader() in main.cpp)
static QQuickItem *qzTurnPageAbove(QQuickItem *item, UIAccessibilityScrollDirection direction, bool *vertical) {
    const bool forward = direction == UIAccessibilityScrollDirectionDown ||
                         direction == UIAccessibilityScrollDirectionLeft ||
                         direction == UIAccessibilityScrollDirectionNext;
    const bool canVertical = direction != UIAccessibilityScrollDirectionLeft &&
                             direction != UIAccessibilityScrollDirectionRight;
    const bool canHorizontal = direction != UIAccessibilityScrollDirectionUp &&
                               direction != UIAccessibilityScrollDirectionDown;
    // the innermost Flickable first, both of its axes (vertical first for Next and Previous) before the ones above:
    // Next on a horizontal list inside a page turns the list, as a finger on it would
    for (QQuickItem *p = item; p; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable") ||
            !(p->property("interactive").toBool() || p->property("scrolledByPage").toBool()))
            continue;
        // flickableDirection: HorizontalFlick 1, VerticalFlick 2; the automatic values follow the content size,
        // which qzTurnPage checks itself
        const int allowed = p->property("flickableDirection").toInt();
        if (canVertical && allowed != 1 && qzTurnPage(p, true, forward)) {
            *vertical = true;
            return p;
        }
        if (canHorizontal && allowed != 2 && qzTurnPage(p, false, forward)) {
            *vertical = false;
            return p;
        }
    }
    return nullptr;
}

// How much of the top of the view an item drawn over the content hides: a child of the Flickable itself, not of its
// contentItem, starting at the top and shorter than half the view (the section header copy of UiStickyHeader; a
// ScrollBar runs the whole height and is not counted), with the parts of it shown below its edge (the rows fade out
// under the copy while the section goes on below it)
static qreal qzCoveredTop(QQuickItem *flickable, QQuickItem *content) {
    const qreal half = flickable->height() / 2;
    qreal covered = 0;
    const QList<QQuickItem *> children = flickable->childItems();
    for (QQuickItem *child : children) {
        if (child == content || !child->isVisible() || child->opacity() <= 0)
            continue;
        if (child->y() > 1 || child->height() >= half)
            continue;
        qreal bottom = child->y() + child->height();
        const QList<QQuickItem *> parts = child->childItems();
        for (QQuickItem *part : parts)
            if (part->isVisible() && part->opacity() > 0 && part->height() < half)
                bottom = qMax(bottom, child->y() + part->y() + part->height());
        covered = qMax(covered, bottom);
    }
    // under half of the view, so a page turned past it still moves on
    return qMax(qreal(0), qMin(covered, half - 1));
}

// "Page k of N" of the Flickable along the axis it was turned, for the PageScrolled notification - what UIKit's
// scroll views make VoiceOver say after the gesture. A page is the whole view, as in UIKit, not a turn of qzTurnPage: a
// turn is shorter under a section header, which shows only inside an open section, and N would change from turn to
// turn. Content past a whole number of pages by less than 1 px is no page of its own, as qzTurnPage does not turn for
// it (homeform::voiceOverPage, tested in tst/ToolTests/voiceoverpagetests.cpp)
static NSString *qzPageStatus(QQuickItem *flickable, bool vertical) {
    const qreal view = vertical ? flickable->height() : flickable->width();
    const qreal origin = flickable->property(vertical ? "originY" : "originX").toReal();
    const qreal size = flickable->property(vertical ? "contentHeight" : "contentWidth").toReal();
    const qreal first = origin - flickable->property(vertical ? "topMargin" : "leftMargin").toReal();
    const qreal last = origin + size + flickable->property(vertical ? "bottomMargin" : "rightMargin").toReal() - view;
    const qreal now = flickable->property(vertical ? "contentY" : "contentX").toReal();
    const QPair<int, int> page = homeform::voiceOverPage(first, last, view, now);
    if (page.second == 0)
        return nil;
    return homeform::voiceOverPageText(page.first, page.second).toNSString();
}

// The elements of the view as Qt has them, without the native field in the place of the edited one (standAmongElements)
static BOOL qzListOfQt = NO;

// The first element of the turned page: of the elements of the content of the Flickable whose top is on the page and
// not under an item drawn over it, the top row (tops above the middle of the topmost one), and in it the first in
// VoiceOver's order, so a row's label comes before its button. The order of the view's own list (made in the order
// of the tree, only for items with a name, description or value - quiview_accessibility.mm:47-55) is not the order
// on the screen: a list turned up makes its new delegates bottom-up (qquicklistview.cpp:733-745), hence the row
// first. The object of that list, not another one with the same id: VoiceOver finds its place among the elements by
// the object (indexOfAccessibilityElement: uses indexOfObject:).
static id qzFirstOnPage(id container, QQuickItem *flickable, QQuickItem *content) {
    const qreal top = qzCoveredTop(flickable, content);
    NSMutableArray *onPage = [NSMutableArray array];
    QVector<QRectF> rects;
    // with the element of an edited field, which can be the first one of the page
    qzListOfQt = YES;
    NSArray *elements = [container accessibilityElements];
    qzListOfQt = NO;
    for (id element in elements) {
        if (![element isKindOfClass:[QMacAccessibilityElement class]])
            continue;
        QAccessibleInterface *iface = QAccessible::accessibleInterface([(QMacAccessibilityElement *)element axid]);
        QQuickItem *item = iface && iface->isValid() ? qobject_cast<QQuickItem *>(iface->object()) : nullptr;
        if (!item || !item->isVisible())
            continue;
        QQuickItem *up = item->parentItem();
        while (up && up != content)
            up = up->parentItem();
        if (!up)
            continue;
        const QRectF r = item->mapRectToItem(flickable, QRectF(0, 0, item->width(), item->height()));
        if (r.top() >= top - 1 && r.top() < flickable->height() && r.left() >= -1 && r.left() < flickable->width()) {
            [onPage addObject:element];
            rects.append(r);
        }
    }
    if (rects.isEmpty())
        return nil;
    QRectF topmost = rects.first();
    for (const QRectF &r : rects)
        if (r.top() < topmost.top())
            topmost = r;
    for (int i = 0; i < rects.size(); ++i)
        if (rects.at(i).top() < topmost.center().y())
            return onPage[i];
    return nil;
}

// The native field over this element of Qt while it is edited and in sight, the element itself otherwise (below)
static id qzNativeFieldOver(id element);

@implementation QMacAccessibilityElement (QZThreeFingerScroll)

+ (void)load {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method originalMethod = class_getInstanceMethod(self, @selector(accessibilityScroll:));
        Method swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityScroll:));
        method_exchangeImplementations(originalMethod, swizzledMethod);
    });
}

- (BOOL)qz_accessibilityScroll:(UIAccessibilityScrollDirection)direction {
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    if (!iface || !iface->isValid())
        return NO;
    QAccessibleActionInterface *action = iface->actionInterface();
    if (action && action->actionNames().contains(qzQtScrollAction(direction)))
        return [self qz_accessibilityScroll:direction]; // Qt's own: the element's Accessible.onScroll...Action
    // Read before the turn and not touched after it: a view that makes delegates while it moves makes Qt empty the
    // list of elements (ObjectCreated/ObjectShow -> clearAccessibleCache, qiosplatformaccessibility.mm:76-87,
    // quiview_accessibility.mm:83-86), and that list was all that held this element
    id container = self.accessibilityContainer;
    bool vertical = true;
    QQuickItem *flickable = qzTurnPageAbove(qobject_cast<QQuickItem *>(iface->object()), direction, &vertical);
    if (!flickable)
        return NO;
    // on the next turn of the main queue: after the delegates of the new page and the screen changes Qt posts for
    // them, so that VoiceOver lands on the new page and not where the last screen change put it
    QPointer<QQuickItem> turned(flickable);
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!turned || !container)
            return;
        QQuickItem *content = turned->property("contentItem").value<QQuickItem *>();
        id first = content ? qzFirstOnPage(container, turned, content) : nil;
        if (!first) {
            qDebug() << "QZ VoiceOver scroll: no element on the page";
        } else {
            qDebug() << "QZ VoiceOver scroll: first on the page"
                     << QString::fromNSString([first accessibilityLabel] ?: @"");
            UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, qzNativeFieldOver(first));
        }
        // the page it shows now, as a scroll view of UIKit has VoiceOver say after the gesture ("Page 2 of 4");
        // without it VoiceOver said no page at all. Counted after the move, the header of the new page included
        NSString *status = qzPageStatus(turned, vertical);
        qDebug() << "QZ VoiceOver scroll: page status" << QString::fromNSString(status ?: @"");
        if (status)
            UIAccessibilityPostNotification(UIAccessibilityPageScrolledNotification, status);
    });
    return YES;
}

@end

// VoiceOver moved its cursor to an element (a swipe, the rotor, the next item of a braille display). A scroll view of
// UIKit scrolls such an element into view, a Flickable stayed where it was: Qt 5.15.2 has no
// accessibilityElementDidBecomeFocused (quiaccessibilityelement.mm), nor has Qt dev (QTBUG-119724). The cursor went
// on below the screen, the page did not follow it, and in a long settings section the tester's swipes read the
// first rows and then went back to the top. As on Android (scrollItemIntoView() in main.cpp, TalkBack), each
// Flickable whose content holds the element is scrolled just enough to show it - here below a header drawn over the
// top of the view (qzCoveredTop), not under it. An element the view already shows stays where it is, so the first
// element of a page the three-finger scroll above moved VoiceOver to does not move the page back. One that is not
// interactive is left alone, unless the page scrolls it itself and says so with scrolledByPage: true (the grid of
// the home page while its tiles are moved), as on Android.
static void qzScrollIntoView(QQuickItem *item) {
    for (QQuickItem *flickable = item->parentItem(); flickable; flickable = flickable->parentItem()) {
        if (!flickable->inherits("QQuickFlickable") ||
            !(flickable->property("interactive").toBool() || flickable->property("scrolledByPage").toBool()))
            continue;
        QQuickItem *content = flickable->property("contentItem").value<QQuickItem *>();
        QQuickItem *up = item->parentItem();
        while (up && up != content)
            up = up->parentItem();
        if (!up) // drawn over the view, not scrolled with the content (the header copy of UiStickyHeader)
            continue;
        const int allowed = flickable->property("flickableDirection").toInt(); // HorizontalFlick 1, VerticalFlick 2
        for (const bool vertical : {true, false}) {
            if (allowed == (vertical ? 1 : 2))
                continue;
            const char *position = vertical ? "contentY" : "contentX";
            const qreal view = vertical ? flickable->height() : flickable->width();
            const qreal origin = flickable->property(vertical ? "originY" : "originX").toReal();
            const qreal size = flickable->property(vertical ? "contentHeight" : "contentWidth").toReal();
            const qreal first = origin - flickable->property(vertical ? "topMargin" : "leftMargin").toReal();
            const qreal last = qMax(first, origin + size +
                                               flickable->property(vertical ? "bottomMargin" : "rightMargin").toReal() - view);
            // measured again once after a move: the header over the new place can be taller
            for (int i = 0; i < 2; ++i) {
                const QRectF r = item->mapRectToItem(flickable, QRectF(0, 0, item->width(), item->height()));
                const qreal start = vertical ? qzCoveredTop(flickable, content) : 0;
                const qreal low = vertical ? r.top() : r.left();
                const qreal high = vertical ? r.bottom() : r.right();
                // as Android's ScrollView: an element that already covers the whole view stays, one longer than the
                // view is shown from its start
                qreal delta = 0;
                if (low < start - 1 && high <= view)
                    delta = low - start;
                else if (low > start + 1 && high > view + 1)
                    delta = qMin(high - view, low - start);
                const qreal now = flickable->property(position).toReal();
                const qreal target = qBound(first, now + delta, last);
                if (qAbs(target - now) < 1)
                    break;
                QMetaObject::invokeMethod(flickable, "cancelFlick");
                flickable->setProperty(position, target);
                qDebug() << "QZ VoiceOver focus: into view" << flickable << position << now << "->" << target;
            }
        }
    }
}

// TextEdit and TextArea; TextInput and TextField are QQuickTextInput
static BOOL qzSeveralLines(QQuickItem *item) {
    return item->inherits("QQuickTextEdit");
}

// The popup (its item in the overlay of the window) that the item is in
static QQuickItem *qzPopupOf(QQuickItem *item) {
    for (QQuickItem *up = item; up && up->parentItem(); up = up->parentItem())
        if (up->parentItem()->inherits("QQuickOverlay"))
            return up;
    return nullptr;
}

// The side menu or a modal popup is open (modalOpen of main.qml), and the item is not in a popup itself. The field of
// several lines is in one, the support dialog, and a question of QZ can open over that dialog: a popup becomes the last
// child of the overlay when it opens (qquickpopup.cpp:434 and 484 of v5.15.2)
static BOOL qzUnderPopup(QQuickItem *item) {
    if (!item || !item->window() || !item->window()->property("modalOpen").toBool())
        return NO;
    QQuickItem *own = qzPopupOf(item);
    if (!own)
        return YES;
    if (!qzSeveralLines(item))
        return NO;
    const QList<QQuickItem *> popups = own->parentItem()->childItems();
    for (int i = popups.indexOf(own) + 1; i < popups.size(); ++i) {
        const QObject *popup = popups.at(i)->parent();
        if (!popup || !popups.at(i)->isVisible() || !popup->property("modal").toBool())
            continue;
        // a notice does not count, as in popupOverNativeViewsShown() of main.qml
        const QVariant moves = popup->property("movesNativeViews");
        if (!moves.isValid() || moves.toBool())
            return YES;
    }
    return NO;
}

// The element of Qt that VoiceOver came to last, 0 when it is sent on to the native field over it
static QAccessible::Id qzFocusedId = 0;
// How many times it came to another element since an editing began or ended
static int qzFocusMoves = 0;

@implementation QMacAccessibilityElement (QZFocusIntoView)

- (void)accessibilityElementDidBecomeFocused {
    if (qzFocusedId != self.axid)
        ++qzFocusMoves;
    qzFocusedId = self.axid;
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    QQuickItem *item = iface && iface->isValid() ? qobject_cast<QQuickItem *>(iface->object()) : nullptr;
    // Each element VoiceOver moves to, in the debug log: on an iPhone a double tap on a combo box sent
    // VoiceOver to the Back button at the top instead of into the list (the combo box log in UiComboBox.qml)
    qDebug() << "QZ VoiceOver focus:" << item << (iface && iface->isValid() ? iface->text(QAccessible::Name) : QString());
    // not the page under an open popup: VoiceOver can touch an element there for a moment when the popup ends the editing
    // of a native field, and the scroll took that field out of sight, so VoiceOver could not come back to it
    if (item && item->isVisible() && !qzUnderPopup(item))
        qzScrollIntoView(item);
}

@end

// The text fields have their value in the name ("Nickname: Bob"): TalkBack gets no value of a text field from Qt 5.15
// and reads the name alone (tools/check_accessibility.py). VoiceOver reads the label and then the value, which Qt's
// iOS plugin gives it from the text of the field, so it said the value twice: "Nickname: Bob Bob Text field". Here the
// label of a text field loses the value at its end. Only after a colon or a comma and a space, as the pages write it
// (the colon can be full-width in the Chinese and Japanese labels): a field named "Slot 3" with the value 3 keeps its
// name.
// A field with + and - (SpinBox) has the value in its name as well, and Qt gives VoiceOver the bare number of the
// control, not the text it shows: the weight of the wizard counts in tenths, "Body weight: 75.0" with the value 750.
// Its value here is displayText, that value as the field shows it, which VoiceOver also says after a swipe up or
// down on the field; a number being typed is not in it until the field takes it
static QString qzSpinBoxText(QAccessibleInterface *iface) {
    QObject *spinBox = iface->role() == QAccessible::SpinBox ? iface->object() : nullptr;
    return spinBox ? spinBox->property("displayText").toString() : QString();
}

@implementation QMacAccessibilityElement (QZValueOnce)

+ (void)load {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method originalMethod = class_getInstanceMethod(self, @selector(accessibilityLabel));
        Method swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityLabel));
        if (originalMethod && swizzledMethod)
            method_exchangeImplementations(originalMethod, swizzledMethod);
        originalMethod = class_getInstanceMethod(self, @selector(accessibilityValue));
        swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityValue));
        if (originalMethod && swizzledMethod)
            method_exchangeImplementations(originalMethod, swizzledMethod);
    });
}

- (NSString *)qz_accessibilityValue {
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    const QString shown = iface && iface->isValid() ? qzSpinBoxText(iface) : QString();
    return shown.isEmpty() ? [self qz_accessibilityValue] : shown.toNSString(); // Qt's own, after the swap
}

- (NSString *)qz_accessibilityLabel {
    NSString *label = [self qz_accessibilityLabel]; // Qt's own, after the swap
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    if (!iface || !iface->isValid() ||
        (iface->role() != QAccessible::EditableText && iface->role() != QAccessible::SpinBox &&
         iface->role() != QAccessible::Slider))
        return label;
    NSMutableArray<NSString *> *values = [NSMutableArray arrayWithObject:[self accessibilityValue] ?: @""];
    // the name of a SpinBox can have the bare number where the field shows it with a group separator ("1,000")
    if (iface->role() == QAccessible::SpinBox && iface->valueInterface())
        [values addObject:iface->valueInterface()->currentValue().toString().toNSString()];
    for (NSString *value in values) {
        if (value.length == 0)
            continue;
        for (NSString *separator in @[ @": ", @"\uFF1A ", @", " ]) {
            NSString *tail = [separator stringByAppendingString:value];
            if (label.length > tail.length && [label hasSuffix:tail])
                return [label substringToIndex:label.length - tail.length];
        }
    }
    return label;
}

@end

// Text editing with VoiceOver. Qt draws a TextInput itself, and the keyboard types into an object that is no view
// (QIOSTextInputResponder, qiostextresponder.mm of v5.15.2), so VoiceOver gave no echo of the typed characters, and
// the rotor went through the name of the field instead of its text. While VoiceOver runs, its double tap on a text
// field puts a UITextField of UIKit over the QML one for the time of the editing. The QML field stays the owner of
// the value: each change is given to it as input of an input method, so its validator, maximumLength and
// onTextEdited work as with the keyboard of Qt, and what it kept is read back. Without VoiceOver nothing here runs.
// A field of several lines (TextArea) gets a UITextView: Return is a new line there and does not end the editing, and
// the text of the QML field is simply set.
@interface QZNativeTextEditor : NSObject <UITextFieldDelegate, UITextViewDelegate>
+ (BOOL)openForItem:(QQuickItem *)item element:(QMacAccessibilityElement *)element;
+ (BOOL)endBeforeOtherElement; // whether a field was edited
@end

// What UITextField and UITextView both have, but not in a type of their own
@protocol QZNativeTextInput <UITextInput>
- (NSString *)text;
- (void)setText:(NSString *)text;
- (UIColor *)textColor;
- (void)setTextColor:(UIColor *)color;
- (void)setFont:(UIFont *)font;
- (NSTextAlignment)textAlignment;
- (void)setTextAlignment:(NSTextAlignment)alignment;
@end

// The two-finger scrub ends the editing, as it closes the modal Popup below
@interface QZNativeTextField : UITextField <QZNativeTextInput>
@end

@implementation QZNativeTextField
- (BOOL)accessibilityPerformEscape {
    return [self resignFirstResponder];
}
@end

// Holds the native field and cuts off what the page has scrolled out of sight. It is in the view of Qt, but a touch that
// the field does not take goes past that view: Qt would give it to the QML field under this one
@interface QZNativeClip : UIView
@end

@implementation QZNativeClip
- (UIResponder *)nextResponder {
    return self.superview.superview ?: [super nextResponder];
}
@end

@interface QZNativeTextView : UITextView <QZNativeTextInput>
@end

@implementation QZNativeTextView
- (BOOL)accessibilityPerformEscape {
    return [self resignFirstResponder];
}
@end

// QQuickTextInput::EchoMode
static const int qzPassword = 2;
static const int qzPasswordEchoOnEdit = 3;

// The part of rect, in the scene, that the lists and pages the item is in show: not past their edges and not under a
// header drawn over their top (qzCoveredTop)
static QRectF qzShownRect(QQuickItem *item, QRectF rect) {
    for (QQuickItem *flickable = item->parentItem(); flickable; flickable = flickable->parentItem()) {
        if (!flickable->inherits("QQuickFlickable"))
            continue;
        QQuickItem *content = flickable->property("contentItem").value<QQuickItem *>();
        if (!content || !content->isAncestorOf(item))
            continue;
        const qreal top = qzCoveredTop(flickable, content);
        rect &= flickable->mapRectToScene(QRectF(0, top, flickable->width(), flickable->height() - top));
    }
    return rect;
}

@implementation QZNativeTextEditor {
    UIView<QZNativeTextInput> *_field; // the one used now, or the last time, of these two
    QZNativeTextField *_lineField;
    QZNativeTextView *_textView;
    CGRect _keyboard; // on the screen
    QZNativeClip *_clip;
    UILabel *_hint; // the placeholder of the QML field, which is behind the native one
    CADisplayLink *_link;
    QPointer<QQuickItem> _item;
    QPointer<QQuickItem> _interrupted; // the item whose editing a popup has ended, until VoiceOver is back on it
    BOOL _popupOpen;                   // the popup is still open
    CFTimeInterval _popupSince;        // when it was opened or closed, 0 when VoiceOver has been sent there
    QPointer<QQuickWindow> _window; // outlives a field whose page is closed
    QAccessible::Id _axid;
    BOOL _echoOnEdit; // the field has TextInput.PasswordEchoOnEdit, Password while it is edited here
    BOOL _returned;   // ended by the Return key: the item gets the key too (onAccepted)
    BOOL _away;       // VoiceOver is in the page, which has had the field out of sight, not on the field or a key
    int _endings;     // counts them: what is done a second after one is not for the next one
    int _openings;    // counts them: the check a second after one is not for the next one
    BOOL _reached;    // VoiceOver has been on the field, a key or another element not of Qt since the opening
    BOOL _quiet;      // ended because another element is activated: VoiceOver stays there
    QPointer<QQuickItem> _page; // has room added under its content for this field
    qreal _pageMargin;          // its bottomMargin without that room
}

// One editor and its two fields for the life of the app: the file is built without ARC
+ (QZNativeTextEditor *)shared {
    static QZNativeTextEditor *editor = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        editor = [[QZNativeTextEditor alloc] init];
    });
    return editor;
}

- (instancetype)init {
    if ((self = [super init])) {
        _lineField = [[QZNativeTextField alloc] initWithFrame:CGRectZero];
        _lineField.delegate = self;
        _lineField.borderStyle = UITextBorderStyleNone;
        [_lineField addTarget:self action:@selector(textChanged) forControlEvents:UIControlEventEditingChanged];
        _textView = [[QZNativeTextView alloc] initWithFrame:CGRectZero];
        _textView.delegate = self;
        _textView.textContainer.lineFragmentPadding = 0;
        _textView.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        // no grey end of a sentence, which iOS offers inside the text: it is not typed
        if (@available(iOS 17.0, *))
            _textView.inlinePredictionType = UITextInlinePredictionTypeNo;
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(keyboardMoves:)
                                                     name:UIKeyboardWillChangeFrameNotification
                                                   object:nil];
        _field = _lineField;
        _clip = [[QZNativeClip alloc] initWithFrame:CGRectZero];
        _clip.clipsToBounds = YES;
        [_clip addSubview:_field];
        // not the placeholder of UITextField: VoiceOver would read it a second time, besides the accessibilityHint
        _hint = [[UILabel alloc] initWithFrame:CGRectZero];
        _hint.isAccessibilityElement = NO;
        [_clip addSubview:_hint];
        [self keepFirstResponder];
        [self standAmongElements];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(voiceOverMoved:)
                                                     name:UIAccessibilityElementFocusedNotification
                                                   object:nil];
    }
    return self;
}

// VoiceOver sometimes gives the touch of its swipe to the app first and cancels it 0.3 s later. Qt activates its window
// at the first touch (-[QUIView touchesBegan:withEvent:], quiview.mm:495-501 of v5.15.2), which took the keyboard from
// the native field: the editing ended at a swipe between the characters. It does not do that for a view that cannot
// become the first responder (QIOSWindow::shouldAutoActivateWindow)
- (void)keepFirstResponder {
    const SEL selector = @selector(canBecomeFirstResponder);
    Method method = class_getInstanceMethod(NSClassFromString(@"QUIView"), selector);
    if (!method)
        return;
    BOOL (*own)(id, SEL) = reinterpret_cast<BOOL (*)(id, SEL)>(method_getImplementation(method));
    method_setImplementation(method, imp_implementationWithBlock(^BOOL(UIView *view) {
        return !(UIAccessibilityIsVoiceOverRunning() && [self->_field isFirstResponder]) && own(view, selector);
    }));
}

// VoiceOver takes the elements of the view of Qt from its list only: those of Qt and the web views in it
// (qzAccessibilityElements of qtbase-qz-a11y-native-subviews.patch, which every method of the container asks). While a
// field is edited, the clip with the native one is there in the place of its element of Qt. Next to the view of Qt it came
// after all the elements of the page: a swipe to the right went from the field to the keyboard, not to the next element.
// Its element of Qt is the last one meanwhile: when the Return key closes the keyboard, VoiceOver goes from the key to that
// element. Without it in the list it went to the first one of the page. Not while VoiceOver is away in the page: once on
// the element of Qt, it did not follow the notification to the native field (takeFrame) with that element in the list.
// A field that the page has scrolled out of sight has its element of Qt in its place again, which scrolls back to it
- (void)standAmongElements {
    const SEL selector = NSSelectorFromString(@"qzAccessibilityElements");
    Method method = class_getInstanceMethod(NSClassFromString(@"QUIView"), selector);
    if (!method)
        return;
    NSArray *(*own)(id, SEL) = reinterpret_cast<NSArray *(*)(id, SEL)>(method_getImplementation(method));
    method_setImplementation(method, imp_implementationWithBlock(^NSArray *(UIView *view) {
        NSArray *elements = own(view, selector);
        if (qzListOfQt || !self->_item || !self->_clip.superview || CGRectIsEmpty(self->_clip.frame) ||
            view != [self qtView])
            return elements;
        NSMutableArray *all = [NSMutableArray arrayWithArray:elements];
        for (NSUInteger i = 0; i < all.count; ++i) {
            if ([all[i] isKindOfClass:[QMacAccessibilityElement class]] &&
                [(QMacAccessibilityElement *)all[i] axid] == self->_axid) {
                if (!self->_away)
                    [all addObject:all[i]];
                all[i] = self->_clip;
                return all;
            }
        }
        [all addObject:self->_clip];
        return all;
    }));
}

// A field with + and - is one element for VoiceOver, the SpinBox; its number is the TextInput in it
static QQuickItem *qzSpinBoxOf(QQuickItem *input) {
    QQuickItem *control = input ? input->parentItem() : nullptr;
    return control && control->inherits("QQuickSpinBox") ? control : nullptr;
}

+ (BOOL)openForItem:(QQuickItem *)item element:(QMacAccessibilityElement *)element {
    // the input of a SpinBox that is not editable can be not read-only (the gear table), but its number is never taken
    if (item && item->inherits("QQuickSpinBox"))
        item = item->property("editable").toBool() ? item->property("contentItem").value<QQuickItem *>() : nullptr;
    if (!UIAccessibilityIsVoiceOverRunning() || !item || !item->window() ||
        !(item->inherits("QQuickTextInput") || qzSeveralLines(item)) || !item->isEnabled() ||
        item->property("readOnly").toBool() || qzUnderPopup(item))
        return NO;
    return [[self shared] openForItem:item element:element];
}

+ (BOOL)endBeforeOtherElement {
    QZNativeTextEditor *editor = [self shared];
    if (![editor->_field isFirstResponder])
        return NO;
    editor->_quiet = YES;
    [editor->_field resignFirstResponder];
    editor->_quiet = NO;
    // the window of Qt lost its focus to the native field (-[QUIView resignFirstResponder], quiview.mm:314-328 of
    // v5.15.2): it has it again before the other element is activated
    if (![editor->_field isFirstResponder])
        [[editor qtView] becomeFirstResponder];
    return YES;
}

// VoiceOver has come to an element that is not of Qt: the native field or a key of the keyboard
- (void)voiceOverMoved:(NSNotification *)notification {
    id element = notification.userInfo[UIAccessibilityFocusedElementKey];
    if (!element || [element isKindOfClass:[QMacAccessibilityElement class]])
        return;
    if (!_item) // a web view, after the editing
        ++qzFocusMoves;
    qzFocusedId = 0;
    _away = NO;
    _reached = YES;
}

- (id)fieldOver:(id)element {
    if (!_item || ![element isKindOfClass:[QMacAccessibilityElement class]] ||
        [(QMacAccessibilityElement *)element axid] != _axid)
        return element;
    [self takeFrame]; // the page has just moved
    if (!_item || CGRectIsEmpty(_clip.frame))
        return element;
    if (qzFocusedId) // VoiceOver is not on the field now
        _away = YES;
    qzFocusedId = 0;
    return _field;
}

- (UIView *)qtView {
    return _window ? (__bridge UIView *)reinterpret_cast<void *>(_window->winId()) : nil;
}

- (BOOL)openForItem:(QQuickItem *)item element:(QMacAccessibilityElement *)element {
    if (_item == item) {
        _away = YES; // VoiceOver is on the element of Qt
        qzFocusedId = 0;
        UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, _field);
        return YES;
    }
    QPointer<QQuickItem> target(item);
    const QAccessible::Id axid = element.axid;
    NSString *label = [element accessibilityLabel];
    NSString *hint = [element accessibilityHint];
    [QZNativeTextEditor endBeforeOtherElement];
    if (!target) // the handler of the field edited before has closed the page
        return NO;
    [self stopLink]; // of a popup that has ended an editing before
    _interrupted = nullptr;
    _item = item;
    _window = item->window();
    _axid = axid;
    qzFocusedId = 0;
    _returned = NO;
    _away = NO;
    _reached = NO;
    UIView *qtView = [self qtView];
    // without that method (a Qt without the patch) VoiceOver would not find the native field: then as Qt does it
    if (!qtView.superview || ![qtView respondsToSelector:NSSelectorFromString(@"qzAccessibilityElements")]) {
        _item = nullptr;
        return NO;
    }
    UIView<QZNativeTextInput> *field = _lineField;
    if (qzSeveralLines(item))
        field = _textView;
    if (field != _field) {
        [_field removeFromSuperview];
        _field = field;
        [_clip insertSubview:_field belowSubview:_hint];
    }
    [self scrollAboveKeyboard];

    // A text field with the focus of Qt would take the keyboard back at the first change of its text
    // (QIOSInputContext::update, qiosinputcontext.mm:661-697 of v5.15.2)
    if (QQuickItem *focused = _window->activeFocusItem())
        if (focused->inherits("QQuickTextInput") || qzSeveralLines(focused))
            focused->setFocus(false);
    if (!_item) { // the handlers of the page ran above
        [self leavePage];
        return NO;
    }
    [self takeLook];
    [self takeKeyboard];
    // PasswordEchoOnEdit shows the typed text from the first change on, and the element of Qt, still in
    // the list of VoiceOver (standAmongElements), has it as its value
    _echoOnEdit = item->property("echoMode").toInt() == qzPasswordEchoOnEdit;
    if (_echoOnEdit)
        item->setProperty("echoMode", qzPassword);
    // Qt has no name for a password field, its name is the hint (passwordName in UiTextField.qml)
    _field.accessibilityLabel = label.length ? label : hint;
    _field.accessibilityHint = label.length ? hint : nil;
    _field.text = item->property("text").toString().toNSString();
    // the number of the inclination steps has no role, and its label still ends with the value (QZValueOnce)
    NSString *tail = [@": " stringByAppendingString:_field.text];
    if (_field.text.length && [_field.accessibilityLabel hasSuffix:tail])
        _field.accessibilityLabel =
            [_field.accessibilityLabel substringToIndex:_field.accessibilityLabel.length - tail.length];
    [self takeFrame];
    if (_field == _textView) { // on from the end of the text, as in a UITextField
        _textView.selectedRange = NSMakeRange(_textView.text.length, 0);
        [_textView scrollRangeToVisible:_textView.selectedRange];
    }
    [self takeHint];
    [qtView addSubview:_clip]; // above the web views; its place for VoiceOver: standAmongElements
    // The keyboard comes only for the key window. The window of Qt is that one from the start (qzMakeSceneWindowKey);
    // here for another window that was key and is gone
    [qtView.window makeKeyWindow];
    if (![_field becomeFirstResponder]) {
        qDebug() << "QZ VoiceOver native field: no keyboard for" << item;
        if (_echoOnEdit)
            item->setProperty("echoMode", qzPasswordEchoOnEdit);
        [_clip removeFromSuperview];
        _item = nullptr;
        [self giveKeyboardTop:-1];
        [self leavePage];
        return NO;
    }
    // the page can still move under the field: a turn of the phone, a scroll
    _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(takeFrame)];
    [_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    qzFocusMoves = 0;
    UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, _field);
    // Rarely, VoiceOver goes to another element of the page instead, and the page scrolls to it and takes the field out
    // of sight or under the keyboard. Then it is sent once more, but not if it has been on the field since the opening
    // or has moved more than once: that is the user
    const int opening = ++_openings;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        if (!self->_item || opening != self->_openings || self->_reached || qzFocusMoves != 1 || !qzFocusedId ||
            qzFocusedId == self->_axid || [self fieldInSight] || qzUnderPopup(self->_item))
            return;
        qDebug() << "QZ VoiceOver native field: not on it after the opening";
        [self scrollAboveKeyboard];
        [self takeFrame];
        if (!self->_item || CGRectIsEmpty(self->_clip.frame))
            return;
        self->_away = YES;
        qzFocusedId = 0;
        UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, self->_field);
    });
    qDebug() << "QZ VoiceOver native field: open for" << item << "secure" << (_field.secureTextEntry ? 1 : 0);
    return YES;
}

// Not scrolled out of the page, and at least a half of what is left of it is above the keyboard
- (BOOL)fieldInSight {
    if (CGRectIsEmpty(_clip.frame))
        return NO;
    const CGRect keyboard = [self dockedKeyboard];
    return CGRectIsEmpty(keyboard) || CGRectGetMidY(_clip.frame) < CGRectGetMinY(keyboard);
}

// Into the upper half of the page, above the keyboard, as scrollOnScreen() of UiTextField.qml does it, but for every
// text field and with room under the content for the last ones. Nothing moves when the field is there already
- (void)scrollAboveKeyboard {
    [self leavePage]; // of the field edited before
    QQuickItem *page = nullptr;
    for (QQuickItem *up = _item->parentItem(); up; up = up->parentItem()) {
        if (!up->inherits("QQuickFlickable") || !up->property("interactive").toBool() ||
            up->property("flickableDirection").toInt() == 1) // HorizontalFlick
            continue;
        QQuickItem *content = up->property("contentItem").value<QQuickItem *>();
        if (!content || !content->isAncestorOf(_item))
            continue;
        page = up;
        if (up->property("contentHeight").toReal() > up->height() + 1)
            break; // a list that shows all of its rows does not scroll, the page around it does
    }
    if (!page)
        return;
    const qreal top = _item->mapToItem(page, QPointF(0, 0)).y();
    const qreal height = page->height();
    if (top >= 0 && top + _item->height() <= height / 2)
        return;
    const qreal origin = page->property("originY").toReal();
    const qreal to = qMax(origin, page->property("contentY").toReal() + top - height / 4);
    const qreal margin = page->property("bottomMargin").toReal();
    const qreal needed = to + height - origin - page->property("contentHeight").toReal();
    QMetaObject::invokeMethod(page, "cancelFlick");
    if (needed > margin) {
        _page = page;
        _pageMargin = margin;
        page->setProperty("bottomMargin", needed);
    }
    page->setProperty("contentY", to);
}

// Without that room the page goes back to the end of its content by itself (QQuickFlickable::setBottomMargin)
- (void)leavePage {
    if (_page)
        _page->setProperty("bottomMargin", _pageMargin);
    _page = nullptr;
}

static UIColor *qzColor(const QColor &color) {
    return [UIColor colorWithRed:color.redF() green:color.greenF() blue:color.blueF() alpha:color.alphaF()];
}

// The colours of the modern look, nullptr in the classic one. A number between + and - does not know the look itself
- (QObject *)modernUi {
    QObject *ui = _window->property("ui").value<QObject *>();
    const QVariant own = _item->property("modern");
    return ui && (own.isValid() ? own : ui->property("modern")).toBool() ? ui : nullptr;
}

// The ring of a field with the focus in the modern look (UiTextField.qml). A value that is not valid has a red one in both
// looks: the native field covers the red line of the classic one
- (void)takeRing {
    const BOOL invalid = _item->property("invalid").toBool();
    _field.layer.borderWidth = invalid || [self modernUi] ? 2 : 0;
    if (QObject *ui = _window->property("ui").value<QObject *>())
        _field.layer.borderColor = qzColor(ui->property(invalid ? "danger" : "accent").value<QColor>()).CGColor;
}

- (void)takeLook {
    const QFont font = _item->property("font").value<QFont>();
    _field.font = [UIFont systemFontOfSize:font.pixelSize() > 0 ? font.pixelSize() : 16];
    const QColor text = _item->property("color").value<QColor>();
    _field.textColor = qzColor(text);
    _field.tintColor = _field.textColor;
    // the field of QML is behind this one and must not show through
    QObject *ui = [self modernUi];
    _field.backgroundColor = ui                      ? qzColor(ui->property("surfaceHighest").value<QColor>())
                             : text.lightnessF() > 0.5 ? [UIColor colorWithWhite:0.17 alpha:1]
                                                       : [UIColor whiteColor];
    _field.layer.cornerRadius = ui ? 12 : 0;
    _field.layer.masksToBounds = YES;
    [self takeRing];
    const int alignment = _item->property("effectiveHorizontalAlignment").toInt();
    _field.textAlignment = alignment == Qt::AlignRight     ? NSTextAlignmentRight
                           : alignment == Qt::AlignHCenter ? NSTextAlignmentCenter
                                                           : NSTextAlignmentNatural;
    // a password field of UiTextField.qml has a placeholder that it does not draw
    const QVariant drawn = _item->property("shownPlaceholder");
    _hint.text = (drawn.isValid() ? drawn : _item->property("placeholderText")).toString().toNSString();
    _hint.font = [UIFont systemFontOfSize:font.pixelSize() > 0 ? font.pixelSize() : 16];
    _hint.textColor = qzColor(_item->property("placeholderTextColor").value<QColor>());
    _hint.textAlignment = _field.textAlignment;
    _hint.numberOfLines = _field == _textView ? 0 : 1;
    if (_field == _textView) {
        _textView.textContainerInset =
            UIEdgeInsetsMake(_item->property("topPadding").toReal(), _item->property("leftPadding").toReal(),
                             _item->property("bottomPadding").toReal(), _item->property("rightPadding").toReal());
        return;
    }
    UIView *left = [[UIView alloc] initWithFrame:CGRectMake(0, 0, _item->property("leftPadding").toReal(), 1)];
    _lineField.leftView = left;
    _lineField.leftViewMode = UITextFieldViewModeAlways;
    UIView *right = [[UIView alloc] initWithFrame:CGRectMake(0, 0, _item->property("rightPadding").toReal(), 1)];
    _lineField.rightView = right;
    _lineField.rightViewMode = UITextFieldViewModeAlways;
#if !__has_feature(objc_arc)
    [left release];
    [right release];
#endif
}

// The keyboard for the input method hints of the field, as Qt takes it from them, but always one with a Return key
- (void)takeKeyboard {
    QInputMethodQueryEvent query(Qt::ImHints);
    QCoreApplication::sendEvent(_item, &query);
    const Qt::InputMethodHints hints(query.value(Qt::ImHints).toInt());
    // TextInput.Normal is 0; every other echo mode is a password. Set before the text, which is never logged
    const bool password = _item->property("echoMode").toInt() != 0;
    _field.secureTextEntry = password;
    // An address, a name of a device or of a serial port must stay as typed: with the autocorrection iOS changed the end
    // of an email address at the Return key. Several lines are sentences: there it is as with the keyboard of Qt
    // (qiostextresponder.mm:212-216 of v5.15.2)
    const bool sentences = _field == _textView && !(hints & Qt::ImhNoPredictiveText);
    _field.autocorrectionType = sentences ? UITextAutocorrectionTypeDefault : UITextAutocorrectionTypeNo;
    _field.spellCheckingType = sentences ? UITextSpellCheckingTypeDefault : UITextSpellCheckingTypeNo;
    _field.smartDashesType = sentences ? UITextSmartDashesTypeDefault : UITextSmartDashesTypeNo;
    _field.smartQuotesType = sentences ? UITextSmartQuotesTypeDefault : UITextSmartQuotesTypeNo;
    _field.autocapitalizationType = password || (hints & Qt::ImhNoAutoUppercase) ? UITextAutocapitalizationTypeNone
                                                                                 : UITextAutocapitalizationTypeSentences;
    if (hints & Qt::ImhEmailCharactersOnly)
        _field.keyboardType = UIKeyboardTypeEmailAddress;
    else if (hints & Qt::ImhUrlCharactersOnly)
        _field.keyboardType = UIKeyboardTypeURL;
    else if (hints & (Qt::ImhDigitsOnly | Qt::ImhFormattedNumbersOnly | Qt::ImhPreferNumbers))
        _field.keyboardType = UIKeyboardTypeNumbersAndPunctuation;
    else
        _field.keyboardType = UIKeyboardTypeDefault;
    _field.returnKeyType = _field == _textView ? UIReturnKeyDefault : UIReturnKeyDone;
}

- (void)keyboardMoves:(NSNotification *)notification {
    _keyboard = [notification.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue];
}

- (void)stopLink {
    [_link invalidate];
    _link = nil;
}

// The keyboard in the view of Qt; empty when it is hidden, or floats or is split on an iPad: then it covers no edge
- (CGRect)dockedKeyboard {
    UIView *qtView = [self qtView];
    if (!qtView.window)
        return CGRectZero;
    const CGRect keyboard = [qtView convertRect:_keyboard fromCoordinateSpace:qtView.window.screen.coordinateSpace];
    const CGRect bounds = qtView.bounds;
    if (CGRectGetMinY(keyboard) >= CGRectGetMaxY(bounds) || CGRectGetMaxY(keyboard) < CGRectGetMaxY(bounds) - 1 ||
        CGRectGetWidth(keyboard) < CGRectGetWidth(bounds) - 1)
        return CGRectZero;
    return keyboard;
}

// The support dialog ends above the keyboard, with its buttons. For this keyboard Qt gives QML no rectangle: the window
// of Qt has no focus now (qiosinputcontext.mm:429 of v5.15.2, the same in 6.8). -1: nothing to end above
- (void)giveKeyboardTop:(qreal)top {
    if (_window && _window->property("nativeKeyboardTop").toReal() != top)
        _window->setProperty("nativeKeyboardTop", top);
}

- (void)takeFrame {
    UIView *qtView = [self qtView];
    // a popup that opens by itself (a question of QZ) is drawn by Qt, under the native field: the editing ends
    if (!qtView || !_item || !_item->isVisible() || !_item->isEnabled() || qzUnderPopup(_item)) {
        if ([_field isFirstResponder])
            [_field resignFirstResponder];
        else if (_link) // it lost the keyboard without the end of the editing
            [self editingEnded];
        return;
    }
    const CGRect keyboard = _field == _textView ? [self dockedKeyboard] : CGRectZero;
    if (_field == _textView)
        [self giveKeyboardTop:CGRectIsEmpty(keyboard) ? -1 : CGRectGetMinY(keyboard)];
    // without the insets of the control: the reason of a wrong value stays in sight under the field
    const QRectF r = _item->mapRectToScene(
        QRectF(0, 0, _item->width(), _item->height())
            .adjusted(_item->property("leftInset").toReal(), _item->property("topInset").toReal(),
                      -_item->property("rightInset").toReal(), -_item->property("bottomInset").toReal()));
    const QRectF shown = qzShownRect(_item, r);
    CGRect clip = shown.isEmpty() ? CGRectZero : shown.toCGRect();
    // a page that does not get shorter for the keyboard: only the part of the field above it
    if (!CGRectIsEmpty(keyboard)) {
        const CGFloat top = CGRectGetMinY(keyboard);
        if (CGRectGetMaxY(clip) > top)
            clip.size.height = MAX(0, top - CGRectGetMinY(clip));
    }
    const BOOL wasOut = CGRectIsEmpty(_clip.frame);
    if (!CGRectEqualToRect(clip, _clip.frame))
        _clip.frame = clip;
    // VoiceOver is back on the field after the page had scrolled it out of sight, but on its element of Qt, which left that
    // place in the list when the field was in sight again (standAmongElements): with VoiceOver, or before it, on the element
    // next to the field. Only then: at the end of the page VoiceOver comes to that element too, and the next swipe goes to
    // the keyboard. qzFocusedId is 0 on the field and on the keys
    if (CGRectIsEmpty(clip)) {
        if (qzFocusedId)
            _away = YES;
    } else if (qzFocusedId == _axid && (_away || wasOut)) {
        _away = YES;
        qzFocusedId = 0;
        UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, _field);
    }
    // inside the clip only the origin is another one: the scene of QML and the view of Qt have the same scale
    CGRect frame = r.translated(-shown.topLeft()).toCGRect();
    // a UITextView keeps the caret in its own frame: that is only the part in sight, not one cut off by the clip
    if (_field == _textView && !CGRectIsEmpty(clip))
        frame = CGRectMake(0, 0, clip.size.width, clip.size.height);
    if (CGRectEqualToRect(frame, _field.frame))
        return;
    _field.frame = frame;
    [self takeHint];
    if (_field == _textView)
        [_textView scrollRangeToVisible:_textView.selectedRange];
}

// Inside the paddings: at the top of several lines, in the middle of one
- (void)takeHint {
    // centred, it would be behind the caret (UiTextField.qml)
    _hint.hidden = _field.text.length > 0 || _field.textAlignment == NSTextAlignmentCenter;
    if (_hint.hidden || !_item)
        return;
    const CGRect all = _field.frame;
    const CGFloat left = _item->property("leftPadding").toReal();
    const CGFloat width = MAX(0, all.size.width - left - _item->property("rightPadding").toReal());
    const CGFloat needed = [_hint sizeThatFits:CGSizeMake(width, CGFLOAT_MAX)].height;
    const CGFloat top = _field == _textView ? _item->property("topPadding").toReal()
                                            : MAX(0, (all.size.height - needed) / 2);
    _hint.frame = CGRectMake(all.origin.x + left, all.origin.y + top, width, needed);
}

// The change of a field of one line goes to the one of QML as a commit that replaces the whole text
// (QQuickTextInput::inputMethodEvent): a value its validator refuses is undone there, and onTextEdited may shorten it
- (void)textChanged {
    [self takeHint];
    if (!_item || _field.markedTextRange) // a word still composed (Chinese, Japanese) is not the text yet
        return;
    const QString typed = QString::fromNSString(_field.text ?: @"");
    // Qt sends textEdited for a replacement by the same text too, and SettingsNumberField would then cut the
    // decimals of a value nobody has edited
    if (typed == _item->property("text").toString())
        return;
    UITextRange *selected = _field.selectedTextRange;
    const int caret = selected ? int([_field offsetFromPosition:_field.beginningOfDocument toPosition:selected.end])
                               : typed.length();
    if (_field == _textView) {
        // TextEdit has no validator and no textEdited (Qt 6.9 adds it), so the text is simply set. An input method
        // event places the cursor from the start of its paragraph, not of the text (qquicktextcontrol.cpp:1344 of
        // v5.15.2). A new line in a pasted text can be two characters, it is one in the QML field
        _item->setProperty("text", typed);
        if (_item)
            _item->setProperty("cursorPosition", caret - typed.left(caret).count(QStringLiteral("\r\n")));
    } else {
        QMetaObject::invokeMethod(_item, "deselect");
        QInputMethodEvent event(QString(), {QInputMethodEvent::Attribute(QInputMethodEvent::Selection, caret, 0)});
        event.setCommitString(typed, -_item->property("cursorPosition").toInt(),
                              _item->property("text").toString().length());
        QCoreApplication::sendEvent(_item, &event);
    }
    if (!_item)
        return;
    [self takeRing];
    const QString kept = _item->property("text").toString();
    if (kept == typed)
        return;
    qDebug() << "QZ VoiceOver native field: typed" << typed.length() << "characters, kept" << kept.length();
    _field.text = kept.toNSString();
    [self takeHint];
    UITextPosition *position = [_field positionFromPosition:_field.beginningOfDocument
                                                     offset:_item->property("cursorPosition").toInt()];
    if (position)
        _field.selectedTextRange = [_field textRangeFromPosition:position toPosition:position];
}

- (BOOL)textFieldShouldReturn:(UITextField *)textField {
    [self textChanged];
    // as in QQuickTextInput: Return does nothing while the value is not acceptable. A SpinBox takes it at Return and
    // keeps it in its range itself; the whole-number validator never accepts the weight of the wizard, "75.0"
    if (_item && !_item->property("acceptableInput").toBool() && !qzSpinBoxOf(_item))
        return NO;
    _returned = YES;
    [textField resignFirstResponder];
    return NO;
}

// VoiceOver into the popup that has ended the editing, and back to the field when it is closed. Qt does both itself
// (qtbase-qz-a11y-dialog-focus.patch), but the native field goes away right after the first, and Qt does not know that
// VoiceOver was on it. In the simulator VoiceOver then stayed on the page under the popup and came back to another
// element. Not at once: UIKit and Qt post their own changes while the keyboard goes away and the popup closes.
- (void)followPopup:(QQuickItem *)item {
    _interrupted = item;
    _popupOpen = YES;
    _popupSince = CACurrentMediaTime();
    [self stopLink];
    _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(takePopup)];
    [_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

- (void)takePopup {
    UIView *view = [self qtView];
    if (!view || !_interrupted) {
        [self stopLink];
        return;
    }
    const BOOL open = qzUnderPopup(_interrupted);
    if (open != _popupOpen) {
        _popupOpen = open;
        _popupSince = open ? 0 : CACurrentMediaTime(); // into the next popup Qt sends VoiceOver itself
    }
    if (_popupSince == 0 || CACurrentMediaTime() - _popupSince < 0.4)
        return;
    _popupSince = 0;
    id target = nil;
    QQuickItem *top = nullptr;
    for (id element in [view accessibilityElements]) {
        if (![element isKindOfClass:[QMacAccessibilityElement class]])
            continue;
        const QAccessible::Id axid = [(QMacAccessibilityElement *)element axid];
        if (!open) {
            if (axid == _axid)
                target = element;
            continue;
        }
        // the first element of the last modal popup: a notice can be shown at the same time
        QAccessibleInterface *iface = QAccessible::accessibleInterface(axid);
        QQuickItem *item = iface && iface->isValid() ? qobject_cast<QQuickItem *>(iface->object()) : nullptr;
        QQuickItem *popup = item && item->isVisible() ? qzPopupOf(item) : nullptr;
        if (popup && popup != top && popup->parent() && popup->parent()->property("modal").toBool()) {
            top = popup;
            target = element;
        }
    }
    if (!open) {
        [self stopLink];
        _interrupted = nullptr;
    }
    if (target)
        UIAccessibilityPostNotification(UIAccessibilityScreenChangedNotification, target);
}

- (void)textViewDidChange:(UITextView *)textView {
    [self textChanged];
}

- (void)textFieldDidEndEditing:(UITextField *)textField {
    [self editingEnded];
}

- (void)textViewDidEndEditing:(UITextView *)textView {
    [self editingEnded];
}

// The elements of Qt may be made again meanwhile: the one of the field by its id
- (void)sendTo:(QAccessible::Id)axid {
    for (id element in [[self qtView] accessibilityElements]) {
        if ([element respondsToSelector:@selector(axid)] && [(QMacAccessibilityElement *)element axid] == axid) {
            UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, element);
            break;
        }
    }
}

// At most two places apart in the order of VoiceOver: a swipe or two can go from the one to the other
- (BOOL)element:(QAccessible::Id)one isNear:(QAccessible::Id)other {
    NSInteger first = NSNotFound, second = NSNotFound, index = 0;
    for (id element in [[self qtView] accessibilityElements]) {
        if ([element respondsToSelector:@selector(axid)]) {
            const QAccessible::Id axid = [(QMacAccessibilityElement *)element axid];
            if (axid == one)
                first = index;
            if (axid == other)
                second = index;
        }
        ++index;
    }
    return first != NSNotFound && second != NSNotFound && ABS(first - second) <= 2;
}

- (void)editingEnded {
    [self stopLink];
    qzFocusMoves = 0;
    const int ending = ++_endings;
    const BOOL onKeys = qzFocusedId == 0; // or on the field
    [_field unmarkText]; // a word still composed is taken as it is
    [self textChanged];
    QPointer<QQuickItem> item = _item;
    const QAccessible::Id axid = _axid;
    const BOOL returned = _returned;
    _item = nullptr;
    [self giveKeyboardTop:-1];
    [_clip removeFromSuperview];
    _field.text = @"";
    [_field.undoManager removeAllActions];
    qDebug() << "QZ VoiceOver native field: closed for" << item.data() << "return" << (returned ? 1 : 0);
    if (item) {
        if (_echoOnEdit)
            item->setProperty("echoMode", qzPasswordEchoOnEdit);
        // the input above turned the cursor on, and without the focus nothing turns it off
        item->setProperty("cursorVisible", false);
        // what the field of QML sends when it loses the focus, and on Return
        if (qzSeveralLines(item) || item->property("acceptableInput").toBool())
            QMetaObject::invokeMethod(item, "editingFinished");
        if (returned && item) {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(item, &press);
        }
        // a SpinBox takes the typed number only when it loses the focus or Return is released (qquickspinbox.cpp:955 and
        // 1021 of v5.15.2), and it does not have the focus here
        if (QQuickItem *spinBox = qzSpinBoxOf(item)) {
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(spinBox, &release);
        }
    }
    if (_quiet) { // endBeforeOtherElement does the rest
        [self leavePage];
        return;
    }
    // not inside the change of the first responder that UIKit is in
    dispatch_async(dispatch_get_main_queue(), ^{
        UIView *view = [self qtView];
        if (self->_item || !view)
            return; // another field is edited already
        // The page goes back when the keyboard is gone and VoiceOver is on the field: it does not go to an element that
        // is still under the keyboard, but to the first one of the screen
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            if (self->_item || ending != self->_endings)
                return;
            [self leavePage];
            // The key VoiceOver was on is gone, and in some launches of the app it went to another element, not to the
            // field, when it had come to the key past the field. Once more then, but not after a second move, nor when
            // it is within two places of the field: that can be a swipe of the user
            if (!onKeys || !item || self->_interrupted || qzUnderPopup(item) || qzFocusedId == axid)
                return;
            const BOOL near = [self element:qzFocusedId isNear:axid];
            qDebug() << "QZ VoiceOver native field: not back after" << qzFocusMoves << "moves, near" << (near ? 1 : 0);
            if (qzFocusMoves < 2 && !near)
                [self sendTo:axid];
        });
        if (![view isFirstResponder])
            [view becomeFirstResponder];
        if (!item)
            return;
        if (qzUnderPopup(item)) {
            [self followPopup:item];
            return;
        }
        [self sendTo:axid];
    });
}

@end

static id qzNativeFieldOver(id element) {
    return [[QZNativeTextEditor shared] fieldOver:element];
}

// The VoiceOver double tap in the debug log, with the actions Qt offers and its answer: NO makes VoiceOver touch the
// middle of the element instead. A text field is edited in a native one (above); for the other elements this only
// logs, Qt's own accessibilityActivate does the rest (the same swap of
// implementations as accessibilityScroll: above)
@implementation QMacAccessibilityElement (QZActivateLog)

+ (void)load {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method originalMethod = class_getInstanceMethod(self, @selector(accessibilityActivate));
        Method swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityActivate));
        if (originalMethod && swizzledMethod)
            method_exchangeImplementations(originalMethod, swizzledMethod);
        originalMethod = class_getInstanceMethod(self, @selector(accessibilityIncrement));
        swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityIncrement));
        if (originalMethod && swizzledMethod)
            method_exchangeImplementations(originalMethod, swizzledMethod);
        originalMethod = class_getInstanceMethod(self, @selector(accessibilityDecrement));
        swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityDecrement));
        if (originalMethod && swizzledMethod)
            method_exchangeImplementations(originalMethod, swizzledMethod);
    });
}

// A step of a SpinBox while its number is typed is made from the typed number: the end of the editing would put that
// number back over the step
- (void)qz_accessibilityIncrement {
    [QZNativeTextEditor endBeforeOtherElement];
    [self qz_accessibilityIncrement]; // Qt's own, after the swap
}

- (void)qz_accessibilityDecrement {
    [QZNativeTextEditor endBeforeOtherElement];
    [self qz_accessibilityDecrement]; // Qt's own, after the swap
}

- (BOOL)qz_accessibilityActivate {
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    const bool valid = iface && iface->isValid();
    QAccessibleActionInterface *action = valid ? iface->actionInterface() : nullptr;
    qDebug() << "QZ VoiceOver activate:" << (valid ? iface->text(QAccessible::Name) : QString())
             << "actions" << (action ? action->actionNames() : QStringList());
    // by the type of the item, not by its role: the number of the inclination steps has none
    if (valid &&
        [QZNativeTextEditor openForItem:qobject_cast<QQuickItem *>(iface->object()) element:self])
        return YES;
    [QZNativeTextEditor endBeforeOtherElement]; // OK next to the field saves what was typed
    const BOOL done = [self qz_accessibilityActivate]; // Qt's own, after the swap
    qDebug() << "QZ VoiceOver activate done:" << (done ? "YES" : "NO");
    return done;
}

@end

// The item of the modal Popup VoiceOver sees alone (ios_accessibility_helper::setAccessibilityModalPopup),
// while it is shown in this window; nullptr - none
static QQuickItem *qzModalPopupItem(QWindow *window) {
    QObject *popup = ios_accessibility_helper::accessibilityModalPopup();
    if (!popup || !popup->property("visible").toBool())
        return nullptr;
    // The item of a Popup is the parent of its content item (the list of a combo box)
    QQuickItem *content = popup->property("contentItem").value<QQuickItem *>();
    QQuickItem *item = content ? content->parentItem() : nullptr;
    return item && item->window() == window && item->isVisible() ? item : nullptr;
}

// Qt 5.15 shows VoiceOver the page under a modal Popup (QTBUG-140200, open; Qt 6.12 prunes the elements on iOS
// only for a popup in its own window - PopupType.Window/Native, qtbase c83b3f5718 - not for an item popup like this list):
// libqios makes the elements from the whole tree of the window, the items of the open list last
// (-[QUIView initAccessibility] -> createAccessibleContainer: with accessibleRoot(),
// quiview_accessibility.mm:57-81 of v5.15.2). The first item of a combo box list lies where the box
// is, and VoiceOver gave a touch there to the box under the list: a double tap closed the list
// (Gender could not be set back to Male on an iPhone), and in a long list VoiceOver moved to the rows
// of the page behind it. While a modal Popup is set and shown, the elements are made from its item
// only. createAccessibleContainer: is a method of QUIView in libqios: it is added to QUIView and
// swapped only there; UIView keeps Qt's methods as they are
@implementation UIView (QZModalPopupAccessibility)

+ (void)load {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Class quiView = NSClassFromString(@"QUIView");
        SEL original = NSSelectorFromString(@"createAccessibleContainer:");
        SEL swapped = @selector(qz_createAccessibleContainer:);
        Method originalMethod = quiView ? class_getInstanceMethod(quiView, original) : nullptr;
        Method ownMethod = class_getInstanceMethod([UIView class], swapped);
        if (!originalMethod || !ownMethod) {
            qDebug() << "QZ VoiceOver modal popup: no QUIView createAccessibleContainer:, the page stays";
            return;
        }
        if (!class_addMethod(quiView, swapped, method_getImplementation(ownMethod), method_getTypeEncoding(originalMethod)))
            return;
        method_exchangeImplementations(originalMethod, class_getInstanceMethod(quiView, swapped));
    });
}

- (void)qz_createAccessibleContainer:(QAccessibleInterface *)iface {
    // Runs as createAccessibleContainer: of QUIView; [self qz_createAccessibleContainer:] is Qt's own. Only
    // the call with the root of the window (from initAccessibility) is changed, not the calls for its children
    QWindow *window = iface && iface->isValid() ? qobject_cast<QWindow *>(iface->object()) : nullptr;
    if (QQuickItem *item = window ? qzModalPopupItem(window) : nullptr) {
        if (QAccessibleInterface *popupIface = QAccessible::queryAccessibleInterface(item)) {
            [self qz_createAccessibleContainer:popupIface];
            return;
        }
    }
    [self qz_createAccessibleContainer:iface];
}

@end

// VoiceOver's escape (a two-finger scrub) closes the open popup, as the Escape key does: the page around a
// menu or a list, where a tap closes it, is out of VoiceOver's reach while it is open. The scrub goes to
// the focused element first; Qt 5.15 has no escape of its own (quiaccessibilityelement.mm). Qt 6.12 sends
// Key_Escape to the focus window for it (qtbase 604c6ee584, QTBUG-139363). Here only the shortcuts get it:
// a popup takes Escape as one, the topmost one only and by its closePolicy (qquickpopupitem.cpp:182-232 and
// qquickshortcutcontext.cpp:48-70 of v5.15.2), so a NoAutoClose popup stays. When nothing takes it the answer
// is NO, as without this method
@implementation QMacAccessibilityElement (QZModalPopupEscape)

- (BOOL)accessibilityPerformEscape {
    // An open list is all VoiceOver sees (qzModalPopupItem()), whatever has come up over it meanwhile
    QObject *popup = ios_accessibility_helper::accessibilityModalPopup();
    if (popup && popup->property("visible").toBool()) {
        qDebug() << "QZ VoiceOver modal popup: escape closes" << popup;
        return QMetaObject::invokeMethod(popup, "close") ? YES : NO;
    }
    UIView *view = [self.accessibilityContainer isKindOfClass:[UIView class]] ? self.accessibilityContainer : nil;
    const BOOL edited = [QZNativeTextEditor endBeforeOtherElement];
    // The shortcuts are for the focus window only. Qt makes its window that one at the first touch when the app has
    // started without a scene (qios-uiscene.patch), and VoiceOver may never give a touch
    if (!QGuiApplication::focusWindow()) {
        [view.window makeKeyWindow];
        [view becomeFirstResponder];
    }
    QWindow *window = QGuiApplication::focusWindow();
    const bool taken = window && QWindowSystemInterface::handleShortcutEvent(
                                     window, ulong(NSProcessInfo.processInfo.systemUptime * 1000), Qt::Key_Escape,
                                     Qt::NoModifier, 0, 0, 0);
    qDebug() << "QZ VoiceOver escape: taken" << taken << "edited" << (edited ? 1 : 0) << "focus window" << window;
    return taken || edited ? YES : NO;
}

@end
#endif
