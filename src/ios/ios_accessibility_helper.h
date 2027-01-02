#ifndef IOS_ACCESSIBILITY_HELPER_H
#define IOS_ACCESSIBILITY_HELPER_H

class QObject;
class QWindow;

class ios_accessibility_helper {
  public:
    static void prepareEmbeddedWebViewForVoiceOver();

    // When modal=true: marks the topmost Qt overlay as accessibilityViewIsModal so
    // VoiceOver cannot escape to elements behind the drawer.
    // When modal=false: restores normal accessibility traversal.
    static void setDrawerAccessibilityModal(bool modal);

    // A modal Popup of Qt Quick Controls 2 (the list of UiComboBox) that VoiceOver sees alone
    // while it is visible: Qt 5.15 shows VoiceOver the page under a modal Popup too
    // (QTBUG-140200). modal=false drops it only if it is the one set, so a list that closes does
    // not drop another that opened meanwhile. Read by the QUIView swap in ios_app_delegate.mm
    static void setAccessibilityModalPopup(QObject *popup, bool modal);
    static QObject *accessibilityModalPopup();

    // The elements of the window are the same in another order: Qt makes its list of them anew, and
    // VoiceOver goes on in the new order from the element it is on
    static void accessibilityOrderChanged(QWindow *window);

    // Returns true when VoiceOver is currently active.
    static bool isVoiceOverRunning();

    // --- Native modal Workout Editor -------------------------------------------
    //
    // Qt 5.15's iOS accessibility bridge cannot expose an embedded WKWebView's web
    // content tree to VoiceOver as a navigable container (it treats it as a single
    // opaque element). The robust fix is to present the workout editor in a native
    // full-screen WKWebView inside a UIViewController presented modally by UIKit,
    // OUTSIDE Qt's view hierarchy. There VoiceOver navigates the HTML natively.
    //
    // The web page communicates with the app over the QZWS websocket on localhost,
    // so a native WKWebView loading the same URL behaves identically.

    typedef void (*WorkoutEditorClosedCallback)();

    // Register a callback invoked (on the main thread) when the user dismisses the
    // native editor via its Close button.
    static void setWorkoutEditorClosedCallback(WorkoutEditorClosedCallback cb);

    // Present a native full-screen modal WKWebView loading the given URL.
    static void presentNativeWorkoutEditor(const char *url);

    // Dismiss the native editor if currently presented (safe no-op otherwise).
    // Used when the workout is started via "Save & Start" from the web form.
    static void dismissNativeWorkoutEditor();
};

#endif // IOS_ACCESSIBILITY_HELPER_H
