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
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVector>
#include <QWindow>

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
    for (id element in [container accessibilityElements]) {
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
            UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, first);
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

@implementation QMacAccessibilityElement (QZFocusIntoView)

- (void)accessibilityElementDidBecomeFocused {
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    QQuickItem *item = iface && iface->isValid() ? qobject_cast<QQuickItem *>(iface->object()) : nullptr;
    // Each element VoiceOver moves to, in the debug log: on an iPhone a double tap on a combo box sent
    // VoiceOver to the Back button at the top instead of into the list (the combo box log in UiComboBox.qml)
    qDebug() << "QZ VoiceOver focus:" << item << (iface && iface->isValid() ? iface->text(QAccessible::Name) : QString());
    if (item && item->isVisible())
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
        (iface->role() != QAccessible::EditableText && iface->role() != QAccessible::SpinBox))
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

// The VoiceOver double tap in the debug log, with the actions Qt offers and its answer: NO makes VoiceOver touch the
// middle of the element instead. Only logs, Qt's own accessibilityActivate does the rest (the same swap of
// implementations as accessibilityScroll: above)
@implementation QMacAccessibilityElement (QZActivateLog)

+ (void)load {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method originalMethod = class_getInstanceMethod(self, @selector(accessibilityActivate));
        Method swizzledMethod = class_getInstanceMethod(self, @selector(qz_accessibilityActivate));
        if (originalMethod && swizzledMethod)
            method_exchangeImplementations(originalMethod, swizzledMethod);
    });
}

- (BOOL)qz_accessibilityActivate {
    QAccessibleInterface *iface = QAccessible::accessibleInterface(self.axid);
    const bool valid = iface && iface->isValid();
    QAccessibleActionInterface *action = valid ? iface->actionInterface() : nullptr;
    qDebug() << "QZ VoiceOver activate:" << (valid ? iface->text(QAccessible::Name) : QString())
             << "actions" << (action ? action->actionNames() : QStringList());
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

// VoiceOver's escape (a two-finger scrub) closes the modal Popup: the box under the list, which
// closed it with a double tap, is out of VoiceOver's reach while the list is open. The scrub goes to
// the focused element first; Qt 5.15 has no escape of its own (quiaccessibilityelement.mm). Qt 6.12 sends
// Key_Escape to the focus window for it (qtbase 604c6ee584, QTBUG-139363); here only the open list closes
@implementation QMacAccessibilityElement (QZModalPopupEscape)

- (BOOL)accessibilityPerformEscape {
    QObject *popup = ios_accessibility_helper::accessibilityModalPopup();
    if (!popup || !popup->property("visible").toBool())
        return NO;
    qDebug() << "QZ VoiceOver modal popup: escape closes" << popup;
    return QMetaObject::invokeMethod(popup, "close") ? YES : NO;
}

@end
#endif
