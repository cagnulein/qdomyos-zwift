import QtQuick 2.7
import QtQuick.Layouts 1.3
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0
import Qt.labs.settings 1.0
import QtWebView 1.1
import QtQuick.Window 2.2

ColumnLayout {
    signal popupclose()
    id: column1
    spacing: 10
    anchors.fill: parent

    // Modern look: the page takes the app theme colours (qz-theme-bridge.js) from the URL
    // fragment of the first load and through runJavaScript when the theme changes later
    readonly property var pageTheme: window.ui.webTheme
    property bool pageLoaded: false
    // Modern look: the native web view stays off the screen until the page has drawn once.
    // It is white before its first paint and lies over everything QML draws (on Android a native
    // view over the Qt surface), so it flashed white on the dark theme. Moved aside, not hidden:
    // hiding takes the view out of the window (QAndroidPlatformForeignWindow::setVisible destroys
    // its surface), the page was laid out for a wrong width and opened zoomed in
    property bool pageShown: !window.ui.modern
    // Off the screen too while a QML popup is open over it (main.qml, popupsOverNativeViews)
    readonly property real offScreen: pageShown && window.nativeViewOffset === 0 ? 0 : Screen.width + Screen.height
    // A chart spread over the page (chartfullscreen.js): the page tells it to QZ in a message. The
    // app header folds away then (main.qml, headerToolbar.folded) and the page takes its room too
    property bool chartFullscreen: false
    // The summary after Stop on a PC (Home.qml). The page sends the workout email once its charts are
    // saved, 10 s after it opened at the latest, 30 s on a PC (sendMailFallback): Qt WebEngine needs up to
    // 12 s for them there. The page a PC had before sent it within a second, so a PC does not wait when
    // the page is left (closed, or another page opened over it), QZ is closed or a new workout is about to
    // clear the data: the email goes with the pictures there are
    property bool mailOnLeave: false
    function finishMail() {
        if (!sendMailFallback.running)
            return
        sendMailFallback.stop()
        if (mailOnLeave)
            rootItem.sendMail()
    }
    StackView.onDeactivating: if (mailOnLeave) finishMail()
    Connections {
        target: rootItem
        // Without the flag too: the timer would send the email of the new workout, at its beginning
        function onNewWorkoutStarting() { column1.finishMail() }
        // QZ is closed while the email waits for the charts
        function onQuitting() { column1.finishMail() }
    }

    // Not from the page title: the iOS web view of Qt 5.15 sends titleChanged only when a load ends
    // (fixed in Qt 6.5.2, QTBUG-114495). The message does not say which page sent it: only the page
    // shown takes it
    Connections {
        target: rootItem
        function onChartFullscreenChanged(fullscreen) {
            if (column1.StackView.status === StackView.Active)
                column1.chartFullscreen = fullscreen
        }
    }

    // The back key (main.qml navigateBack; the toolbar with its arrow is folded away) closes the
    // spread chart first instead of the page. Cleared at once: a second back before the page
    // answers leaves the page as usual
    function handleBack() {
        if (!chartFullscreen)
            return false
        chartFullscreen = false
        webView.runJavaScript("window.qzChartFullscreen && window.qzChartFullscreen.exit()")
        return true
    }

    // The theme the page has, as JSON: that of the fragment of the first load, then of each script sent
    property string sentTheme: ""
    function applyTheme() {
        sentTheme = JSON.stringify(pageTheme)
        webView.runJavaScript(window.ui.webThemeScript())
    }

    // null (the modern look switched off) takes the theme off the page
    onPageThemeChanged: {
        if (pageLoaded)
            applyTheme()
    }

    Settings {
        id: settings
    }
    WebView {
        id: webView
        anchors.fill: parent
        anchors.leftMargin: -column1.offScreen
        anchors.rightMargin: column1.offScreen
        // Classic look: down to the Close button, not over it. On Android and iOS the web view is
        // a native view drawn over everything QML draws: it hid the button, and on iOS VoiceOver
        // still read it and sent its double tap to the button, which did nothing.
        // Above the toasts too, in both looks, for the same reason
        anchors.bottomMargin: Math.max(closeButton.visible ? closeButton.height : 0, toast.room)
        visible: true
        onLoadingChanged: {
            if (loadRequest.errorString) {
                console.error(loadRequest.errorString);
                console.error("port " + settings.value("template_inner_QZWS_port"));
            }
            if (loadRequest.status === WebView.LoadSucceededStatus) {
                column1.pageLoaded = true
                // A theme change during the load reached the page neither in the fragment nor in a
                // script: apply the current one
                if (JSON.stringify(column1.pageTheme) !== column1.sentTheme)
                    column1.applyTheme()
            }
            // Shown when the load ends, failed too: the page has its background by then (the
            // theme is set in its head), the charts follow on it once the session data comes
            if (loadRequest.status !== WebView.LoadStartedStatus)
                column1.pageShown = true
        }
    }

    // On the item that holds the page, not on the ColumnLayout: a layout warns about anchors on
    // each child item it manages. Off with the page: a page pushed over this one hides it
    BusyIndicator {
        parent: column1.parent
        anchors.centerIn: parent
        running: !column1.pageShown && !webNotice.missing && column1.visible
        visible: running
    }

    // On the item that holds the page, as the busy indicator
    WebViewNotice {
        id: webNotice
        parent: column1.parent
        page: column1
        view: webView
        // the classic look has the Close button below
        showBack: window.ui.modern
    }

    // a new app language: the page asks for its texts again (no reload, it may be saving the charts)
    Connections {
        target: rootItem
        function onAppLanguageChanged() {
            webView.runJavaScript("window.qzRequestTranslations && window.qzRequestTranslations()")
        }
    }

    Timer {
        id: chartJscheckStartFromWeb
        interval: 200; running: true; repeat: true
        onTriggered: {if(rootItem.startRequested) {rootItem.startRequested = false; rootItem.stopRequested = false; stackView.pop(); }}
    }

    Timer {
        id: sendMailFallback
        interval: column1.mailOnLeave ? 30000 : 10000; running: true; repeat: false
        onTriggered: rootItem.sendMail()
    }

    // Modern look: no Close button at the bottom (the back arrow of the toolbar does it), the
    // page runs down to the edge like the other pages
    // UiButton: in the classic look the same Material button, and a screen reader's press clicks it
    UiButton {
        id: closeButton
        visible: !window.ui.modern
        height: 50
        width: parent.width
        text: qsTr("Close")
        Layout.alignment: Qt.AlignCenter | Qt.AlignVCenter
        // nothing listens to popupclose(): back the same way as the back key - a chart spread over
        // the page folds first (handleBack), as the button is no longer under the web view
        onClicked: {
            window.navigateBack(true);
        }
        anchors {
            bottom: parent.bottom
        }
    }
	 Component.onCompleted: {
	     headerToolbar.visible = true;
	     // Set once, not bound: the fragment is for the first load, a later theme goes
	     // through runJavaScript
	     sentTheme = JSON.stringify(pageTheme)
	     webView.url = "http://localhost:" + settings.value("template_inner_QZWS_port") + "/chartjs/chart.htm" +
	                   window.ui.webThemeFragment()
	     webNotice.check()
	 }
}
