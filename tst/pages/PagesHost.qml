import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Controls.Material 2.12

// The part of main.qml and homeform the settings pages use, for tst_settingspages.qml: the pages come from the resources
// of the app, as they are. "app" is the C++ side (main.cpp of this test)
Item {
    id: window
    width: 640
    height: 960

    // The names main.qml gives the pages
    property font font: Qt.font({ pixelSize: 14 })
    property font headerFont: Qt.font({ pixelSize: 16 })
    property real textScale: 1
    property bool systemTextScaleAvailable: false
    property bool iosMultiWindowMode: false
    property int contentSideMargin: 0
    property int fontHint: 12
    property int hintGap: 0
    property int labelWrap: Text.WordWrap
    property int appFontPx: 14
    property int plainFontPx: 0
    property int scaledFontPx: 0
    property int rowScaledPx: 14
    property bool settings_restart_to_apply: false
    property Item activeFocusItem: null
    signal tileSettingChanged(string key, var value)
    signal popupOverNativeViewsShown()
    signal popupOverNativeViewsHidden()
    function fontPx(base) { return base }
    function getTopPadding() { return 0 }
    function getBottomPadding() { return 0 }
    function floatingRestyle() { }
    function setTextScaleOption(key, value) { }

    // As in main.qml: Qt.labs.settings would write the defaults over the values stored after a missing key
    function retakeSettingsSnapshot(copy) {
        for (var key in copy) {
            var type = typeof copy[key]
            if (type !== "boolean" && type !== "number" && type !== "string")
                continue
            if (key === "objectName" || key === "category" || key === "fileName" || copy.value(key) !== undefined)
                continue
            copy[key + "Changed"]()
            return
        }
    }

    property QtObject ui: QtObject {
        property bool modern: true
        property bool dark: true
        property string themeMode: "dark"
        property string themeName: "graphite"
        property string accentName: "violet"
        property color bg: "#111318"
        property color surface: "#1B1E24"
        property color surfaceHigh: "#23272E"
        property color surfaceHighest: "#2D323A"
        property color outline: "#3B414B"
        property color textMain: "#E4E6EB"
        property color textMuted: "#A2A8B3"
        property color inverseSurface: "#E4E6EB"
        property color inverseText: "#1A1C20"
        property color accent: "#B69DF8"
        property color accentInk: "#12101A"
        property color danger: "#FF8A80"
        property color ok: "#7EDC8A"
        property color warning: "#FFB36B"
        property color scrim: "#99000000"
        property int fontHeadline: 22
        property int fontTitle: 20
        property int fontBody: 16
        property int fontLabel: 15
        property int fontLabelLarge: 14
        property int fontCaption: 13
        property int fontBodySmall: 12
        property int fontBase: 14
        property font rowFont: Qt.font({ pixelSize: fontBody })
        function fontPx(base) { return base }
        function fontOf(f, px, weight) { return Qt.font({ pixelSize: px, weight: weight === undefined ? f.weight : weight }) }
        function labelPx(px) { return px }
        function onTypeScalePage(item) { return true }
        function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
        function ink(classic) { return modern ? textMain : classic }
        function plainTitle(text) { return String(text) }
        function option(key) { return key === "ui_modern" ? modern : key === "ui_theme" ? themeName
                                    : key === "ui_accent" ? accentName : themeMode }
        function setOption(key, value) { if (key === "ui_modern") modern = value }
        function refreshSystemTheme() { }
    }

    Material.theme: Material.Dark
    Material.accent: Material.Pink

    // The part of homeform the pages read
    QtObject {
        id: rootItem
        property var bluetoothDevices: []
        property var metrics: ["Speed", "Cadence"]
        property var tile_order: { var list = []; for (var i = 0; i < 100; i++) list.push(String(i)); return list }
        property var translatedLanguages: ["en"]
        property int pelotonLogin: -1
        property int pzpLogin: -1
        property int zwiftLogin: -1
        property bool garminMfaRequested: false
        property bool folderRestoreDone: false
        property int folderRestoreTotal: 0
        property bool qzFolderGrantSaved: false
        property bool qzFolderRestorable: false
        function lastMachine() { return app.lastMachine() }
        function setAppLanguage(language) { }
        function recognizedMachine(name) { return "" }
        function tileChartStyle(charts, metric) { return "off" }
        function tileChartsWith(charts, metric, style) { return charts }
        function announceForAccessibility(text) { }
        function folderPageOpened() { }
    }

    QtObject {
        id: toast
        property var shown: []
        function show(text) { shown = shown.concat([text]) }
    }

    StackView {
        id: stackView
        anchors.fill: parent
        initialItem: Item { }
    }

    readonly property alias stack: stackView
    readonly property alias toasts: toast

    // As the drawer and the hint of an iConsole console do
    function openSettings() { return stackView.push("settings.qml") }
    // As the row of a page on the settings page does (NewPageElement.qml)
    function openPage(row) { return stackView.push(row.accordionContent, { settings: row.pageSettings }) }

    // navigateBack() of main.qml: the reminder to save the profile is asked for before the page is gone
    property bool reminded: false
    function navigateBack() {
        var page = stackView.currentItem
        if (typeof page.handleBack === "function" && page.handleBack())
            return
        if (typeof page.profileSaveReminderNeeded === "function" && page.profileSaveReminderNeeded())
            reminded = true
        stackView.pop()
    }
}
