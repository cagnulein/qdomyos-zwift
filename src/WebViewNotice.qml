import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Controls.Material 2.12

// Shown in the middle of a page whose web view has nothing to show, instead of an endless busy
// indicator (or an empty page in the classic look), with a way back.
Column {
    id: notice

    // The WebView of the page
    property Item view: null
    // The item the notice belongs to, when it is not inside it (a ColumnLayout page): a page
    // pushed over that one hides the notice too
    property Item page: null
    // Qt has no web view plugin, set by check()
    property bool missing: false
    // Off for a part of a page (the workout preview) and for a page with its own Close button
    property bool showBack: true
    property bool showTitle: true

    // To be called right after the url of the web view is set. Without a plugin that loads (none, or a
    // plugin without the WebEngine it needs) Qt puts a dummy view in place, which ignores the url
    // and sends no signal at all (QNullWebView, qwebviewfactory.cpp v5.15.2:58-98). Its user agent is
    // always empty, while WebEngine has one as soon as the url is set (qwebenginewebview.cpp
    // v5.15.2:236-275, the same in v6.8.2). So no timeout is needed, and a slow load is never taken for
    // a missing plugin. WebEngine is the only plugin on Windows and Linux up to Qt 6.8 (6.10 adds
    // WebView2, whose user agent is empty until it has started). Not asked elsewhere: the other
    // systems have the plugin of their own web view, and on iOS the user agent is empty with a
    // working view too
    function check() {
        missing = (Qt.platform.os === "windows" || Qt.platform.os === "linux") && view.httpUserAgent === ""
    }

    // Any sign of life of the web view takes the notice off
    Connections {
        target: notice.view
        function onLoadingChanged() { notice.missing = false }
    }

    visible: missing && (page === null || page.visible)

    anchors.centerIn: parent
    // 16 from the sides; not wider than the message dialogs (UiInfoPopup), for short lines on a wide screen
    width: parent ? Math.min(parent.width - 32, 440) : 0
    spacing: 12

    Label {
        width: parent.width
        visible: notice.showTitle
        text: qsTr("This page cannot be opened")
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: window.ui.fontTitle
        font.weight: Font.DemiBold
        color: window.ui.modern ? window.ui.textMain : Material.foreground
        Accessible.ignored: window.modalOpen
    }

    Label {
        width: parent.width
        text: qsTr("This build of QZ has no web view to show the page.")
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        font.pixelSize: window.ui.fontBody
        color: window.ui.modern ? window.ui.textMuted : Material.foreground
        Accessible.ignored: window.modalOpen
    }

    UiButton {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: notice.showBack
        // the Back of the wizard, already translated
        text: qsTranslate("Wizard", "Back")
        onClicked: window.navigateBack(true)
        Accessible.ignored: window.modalOpen
    }
}
