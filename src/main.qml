import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.12
import QtQuick.Dialogs 1.0
import QtGraphicalEffects 1.12
import Qt.labs.settings 1.0
import QtMultimedia 5.15
import org.cagnulein.qdomyoszwift 1.0
import QtQuick.Window 2.12
import Qt.labs.platform 1.1
import AndroidStatusBar 1.0
// Menu and MenuItem of Qt Quick Controls: Qt.labs.platform above has its own (native) Menu and
// MenuItem, and as the later import it wins for the plain names
import QtQuick.Controls 2.5 as Controls2

ApplicationWindow {
    id: window
    width: 640
    height: 480
    // Qt.WindowFullScreen is 4, Window.Maximized as a visibility. iOS: Qt fits a maximized window
    // into the safe area (QIOSWindow; the iOS plugin of qt-patches/ios/5.15.2 does it whatever the
    // window flags), and the system paints the areas under the status bar and the home indicator.
    // The modern look takes the whole screen as a full screen window, as on Android 12+: the drawer
    // and the dimming of popups reach the edges, the content keeps clear of them by
    // getTopPadding()/getBottomPadding(), and the status bar stays
    // (AndroidStatusBar.setSystemBarsColor). Qt 6.9+ does this itself with
    // Qt::ExpandedClientAreaHint and QWindow::safeAreaMargins(), none of it in Qt 5.15
    visibility: Qt.platform.os === "ios" && uiLookSettings.ui_modern ? Window.FullScreen : Qt.WindowFullScreen
    visible: true
	 objectName: "stack"
    title: Qt.platform.os === "ios" ? "" : qsTr("qDomyos-Zwift")

    // Force update on orientation change
    property int currentOrientation: Screen.orientation
    onCurrentOrientationChanged: {
        if (Qt.platform.os === "android") {
            console.log("Orientation changed to:", currentOrientation)
            // Force property binding updates by accessing the properties
            var temp = AndroidStatusBar.height + AndroidStatusBar.navigationBarHeight + AndroidStatusBar.leftInset + AndroidStatusBar.rightInset
        }
    }

    // iOS, the modern look: the safe area in points and the size of the UIWindow it belongs to, read
    // again when the window changes size (it is put on the whole screen after start-up, and turned
    // with the phone) and when the system reports a new one (the status bar shown again over the
    // full screen window). The paddings take only the part of it inside the window. The classic look
    // keeps its window in the safe area and its paddings as before: none
    property var iosSafeArea: ({ top: 0, bottom: 0, left: 0, right: 0, width: 0, height: 0 })
    // rootItem.iPadMultiWindowMode has no NOTIFY signal: read in a binding, it gives the warning
    // "depends on non-NOTIFYable properties" each time the binding is evaluated again, so it is
    // read here, at the same moments as the safe area, and the paddings read this copy
    property bool iosMultiWindowMode: false
    function refreshIosSafeArea() {
        if (Qt.platform.os !== "ios")
            return
        iosMultiWindowMode = typeof rootItem !== "undefined" && rootItem && rootItem.iPadMultiWindowMode ? true : false
        iosSafeArea = AndroidStatusBar.safeAreaInsets()
    }
    onWidthChanged: refreshIosSafeArea()
    onHeightChanged: refreshIosSafeArea()
    Connections {
        target: AndroidStatusBar
        function onSafeAreaChanged() { window.refreshIosSafeArea() }
    }
    function iosInsetTop() { return ui.modern ? Math.max(0, iosSafeArea.top - window.y) : 0 }
    function iosInsetBottom() {
        var h = iosSafeArea.height > 0 ? iosSafeArea.height : Screen.height
        return ui.modern ? Math.max(0, iosSafeArea.bottom - (h - window.y - window.height)) : 0
    }
    function iosInsetLeft() { return ui.modern ? Math.max(0, iosSafeArea.left - window.x) : 0 }
    function iosInsetRight() {
        var w = iosSafeArea.width > 0 ? iosSafeArea.width : Screen.width
        return ui.modern ? Math.max(0, iosSafeArea.right - (w - window.x - window.width)) : 0
    }

    // Helper functions for cleaner padding calculations
    function getTopPadding() {
        // Add padding for iPadOS multi-window mode (Stage Manager, Split View, Slide Over)
        // to avoid overlap with window control buttons (red/yellow/green)
        // Check both the native detection and window size comparison for reactivity
        if (Qt.platform.os === "ios") {
            var isMultiWindow = window.iosMultiWindowMode ||
                                (window.width < Screen.width - 10);  // Window smaller than screen = multi-window
            if (isMultiWindow) {
                // Space for window control buttons, below the status bar in the modern look,
                // whose window starts at the top of the screen
                return Math.max(15, iosInsetTop());
            }
            return iosInsetTop();
        }
        if (Qt.platform.os !== "android" || AndroidStatusBar.apiLevel < 31) return 0;
        // AndroidStatusBar.height is always the top inset in the current orientation
        // (getSystemWindowInsets() returns orientation-aware values)
        return AndroidStatusBar.height;
    }

    function getBottomPadding() {
        if (Qt.platform.os === "ios") return iosInsetBottom();
        if (Qt.platform.os !== "android" || AndroidStatusBar.apiLevel < 31) return 0;
        // navigationBarHeight is always the bottom inset in the current orientation
        return AndroidStatusBar.navigationBarHeight;
    }

    function getLeftPadding() {
        if (Qt.platform.os === "ios") return iosInsetLeft();
        if (Qt.platform.os !== "android" || AndroidStatusBar.apiLevel < 31) return 0;
        return (Screen.orientation === Qt.LandscapeOrientation || Screen.orientation === Qt.InvertedLandscapeOrientation) ?
               (cutoutMarginSettings.android_landscape_cutout_margin ? AndroidStatusBar.leftInset : AndroidStatusBar.systemBarLeftInset) : 0;
    }

    function getRightPadding() {
        if (Qt.platform.os === "ios") return iosInsetRight();
        if (Qt.platform.os !== "android" || AndroidStatusBar.apiLevel < 31) return 0;
        return (Screen.orientation === Qt.LandscapeOrientation || Screen.orientation === Qt.InvertedLandscapeOrientation) ?
               (cutoutMarginSettings.android_landscape_cutout_margin ? AndroidStatusBar.rightInset : AndroidStatusBar.systemBarRightInset) : 0;
    }

    // Side margin for text, after the Material 3 window margins (16 on compact windows
    // under 600 wide, 24 on wider ones) but tighter: 12 and 16. Keeps text clear of
    // rounded screen corners and of the edges covered by protective glass.
    // A property rather than a function, so .ui.qml forms can bind to it.
    readonly property int contentSideMargin: width < 600 ? 12 : 16

    function isConfiguringShortcuts() {
        // Check if a TextField in the shortcuts settings has active focus
        // This prevents global shortcuts from intercepting key presses when configuring them
        var focusItem = window.activeFocusItem;
        if (!focusItem) return false;

        // Walk up the parent hierarchy to check if we're inside settingsShortcutsPane
        var current = focusItem;
        while (current) {
            if (current.objectName === "settingsShortcutsPane") {
                return true;
            }
            current = current.parent;
        }
        return false;
    }

    function shortcutReady(sequence) {
        return Qt.platform.os !== "ios" && settings.shortcuts_enabled && !isConfiguringShortcuts() && String(sequence).length > 0;
    }
    function stripBluetoothDeviceName(deviceName) {
        return deviceName.replace(/ \(\d+%\)$/, "")
    }

    // A Settings object that loads a store without one of its keys snapshots its properties for
    // the write in the middle of the load (Qt.labs.settings): the properties declared after that
    // key still have their defaults, and 500 ms later the defaults are written over their values.
    // The change signal of that key, emitted once the load is over, takes the snapshot again
    // without changing a value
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

    function maybeOpenGymModePopup() {
        if (typeof rootItem === "undefined" || !rootItem) {
            return
        }
        if (settings.gym_mode && !rootItem.hasConnectedDevice() && !gymModePopupDismissed && !popupGymMode.visible) {
            popupGymMode.open()
        }
    }

    signal gpx_open_clicked(url name)
    signal gpxpreview_open_clicked(url name)
    signal profile_open_clicked(url name)
    signal trainprogram_open_clicked(url name)
    signal fitfile_preview_clicked(url name)
    signal trainprogram_open_other_folder(url name)
    signal gpx_open_other_folder(url name)
    signal trainprogram_preview(url name)
    signal trainprogram_zwo_loaded(string s)
    signal trainprogram_autostart_requested()
    signal fitfile_preview(string s)
    signal gpx_save_clicked()
    signal fit_save_clicked()
    signal refresh_bluetooth_devices_clicked()
    signal strava_connect_clicked()
    signal peloton_connect_clicked()
    signal intervalsicu_connect_clicked()
    signal intervalsicu_download_todays_workout_clicked()
    signal loadSettings(url name)
    signal saveSettings(url name)
    signal deleteSettings(url name)
    signal restoreSettings()
    signal saveProfile(string profilename)
    signal restart()

    // The profile in use, for the drawer and the profiles page: from C++ (homeform.profileName), which
    // raises its change on Save, "+", Load and Enter. The Settings copy below reads the store only once,
    // when it is made, so it kept the old name until a restart. rootItem comes after the window is made
    readonly property string currentProfileName: rootReady ? rootItem.profileName : settings.profile_name
    // The same name for the drawer text: one line, with no spaces at the ends. A line break stored at the
    // end of the name made the label two lines high, and the name sat half a line above the middle of the
    // profile chip. The profiles page still compares with currentProfileName, the name as stored
    readonly property string currentProfileLabel: currentProfileName.split("\r\n").join(" ").split("\r").join(" ").split("\n").join(" ").trim()
    // Sent by the settings page when a key of the home page copy changes (Home.qml)
    signal tileSettingChanged(string key, var value)
    // Sent by the home page each time it reads the state of the Bluetooth search (once a second): the
    // Gym mode window reads it on the same tick, so both show the same countdown
    signal bluetoothSearchPolled()
    signal volumeUp()
    signal volumeDown()
    signal keyMediaPrevious()
    signal keyMediaNext()
    signal floatingOpen()
    // the theme of the floating window changed (ui.floatingTheme): homeform opens an open window again
    signal floatingRestyle()
    signal openFloatingWindowBrowser();
    signal strava_upload_file_prepare();

    property bool lockTiles: false
    // The modal QML popups open now. On Android a WebView is a native view drawn over
    // everything QML draws (QTBUG-58365): a popup opened while a page with one is shown (the
    // Strava question after Stop, under the charts) stayed under it, and its dimming blocked the
    // header. The web views move off the screen meanwhile (nativeViewOffset). Android, where the
    // defect is seen, and macOS, whose WebView is a native view too; on iOS the Strava question was
    // reported to work
    property var popupsOverNativeViews: []
    readonly property real nativeViewOffset: (Qt.platform.os === "android" || Qt.platform.os === "osx") && popupsOverNativeViews.length > 0
                                             ? Screen.width + Screen.height : 0
    // The side menu or a modal popup (popupsOverNativeViews: the cards of the modern look) is open:
    // the toolbar and the home page leave the accessibility tree, so TalkBack and VoiceOver stay
    // in it. Qt 5 has no modality for screen readers (QTBUG-140200: Qt 6.11 and 6.12), and
    // Accessible.ignored on a parent hides only the parent, so each element binds its own.
    // Set from aboutToShow, before the popup item shows (qquickpopup.cpp:438-441 of v5.15.2): on
    // iOS its ObjectShow makes VoiceOver re-read the tree with these already ignored
    readonly property bool modalOpen: drawer.opened || popupsOverNativeViews.length > 0
    // From aboutToShow (before the enter transition) to aboutToHide, and on destruction: a popup
    // destroyed while open would keep the web views away
    function popupOverNativeViewsShown(popup) {
        // movesNativeViews: false - a notice (UiNotice); plain Popups have no such property
        if (popup.modal && popup.movesNativeViews !== false && popupsOverNativeViews.indexOf(popup) === -1)
            popupsOverNativeViews = popupsOverNativeViews.concat([popup])
    }
    function popupOverNativeViewsHidden(popup) {
        if (popupsOverNativeViews.indexOf(popup) !== -1)
            popupsOverNativeViews = popupsOverNativeViews.filter(function(p) { return p !== popup })
    }
    // iOS with VoiceOver: the top of the keyboard while a native field of several lines is edited, -1 without it.
    // Set in ios_app_delegate.mm, Qt.inputMethod.keyboardRectangle is empty for that keyboard
    property real nativeKeyboardTop: -1
    // Modern look: from Stop to the answer to "How was this workout?" (Home.qml), after which the screenshot of
    // the workout is taken. The question about the clipboard workout waits: open under that card, it was in it
    property bool workoutRatingPending: false
    // The support button "?" (SupportHelpButton) is in the bottom right corner of the home page
    readonly property bool supportHelpShown: supportHelpButton.shown
    property bool settings_restart_to_apply: false
    // Modern look: the workout editor page, made on its first opening and kept while the app runs
    // (see "editor")
    property var keptWorkoutEditor: null
    // Save & Start in the kept editor closes it, as in the classic look. One handler for the one
    // editor: a closure connected per opening would pile up
    onTrainprogram_autostart_requested: {
        if (keptWorkoutEditor && stackView.currentItem === keptWorkoutEditor)
            keptWorkoutEditor.closeEditor()
    }
    property bool gymModePopupDismissed: false

    // rootItem comes from homeform, created only after this file is loaded (main.cpp): for about
    // a second the bindings on it fail and keep their defaults - every header button shown in a
    // squashed bar. The header and the page wait for it
    readonly property bool rootReady: typeof rootItem !== "undefined" && rootItem !== null

    Settings {
        id: settings
        Component.onCompleted: retakeSettingsSnapshot(settings)
        property string profile_name: "default"        
        property string theme_status_bar_background_color: "#800080"
        property bool volume_change_gears: false

        property bool gym_mode: false

        property bool shortcuts_enabled: false
        property string shortcut_speed_plus: ""
        property string shortcut_speed_minus: ""
        property string shortcut_inclination_plus: ""
        property string shortcut_inclination_minus: ""
        property string shortcut_resistance_plus: ""
        property string shortcut_resistance_minus: ""
        property string shortcut_peloton_resistance_plus: ""
        property string shortcut_peloton_resistance_minus: ""
        property string shortcut_target_resistance_plus: ""
        property string shortcut_target_resistance_minus: ""
        property string shortcut_target_power_plus: ""
        property string shortcut_target_power_minus: ""
        property string shortcut_target_zone_plus: ""
        property string shortcut_target_zone_minus: ""
        property string shortcut_target_speed_plus: ""
        property string shortcut_target_speed_minus: ""
        property string shortcut_target_incline_plus: ""
        property string shortcut_target_incline_minus: ""
        property string shortcut_fan_plus: ""
        property string shortcut_fan_minus: ""
        property string shortcut_peloton_offset_plus: ""
        property string shortcut_peloton_offset_minus: ""
        property string shortcut_peloton_remaining_plus: ""
        property string shortcut_peloton_remaining_minus: ""
        property string shortcut_remaining_time_plus: ""
        property string shortcut_remaining_time_minus: ""
        property string shortcut_gears_plus: ""
        property string shortcut_gears_minus: ""
        property string shortcut_pid_hr_plus: ""
        property string shortcut_pid_hr_minus: ""
        property string shortcut_ext_incline_plus: ""
        property string shortcut_ext_incline_minus: ""
        property string shortcut_biggears_plus: ""
        property string shortcut_biggears_minus: ""
        property string shortcut_avs_cruise: ""
        property string shortcut_avs_climb: ""
        property string shortcut_avs_sprint: ""
        property string shortcut_power_avg: ""
        property string shortcut_erg_mode: ""
        property string shortcut_preset_resistance_1: ""
        property string shortcut_preset_resistance_2: ""
        property string shortcut_preset_resistance_3: ""
        property string shortcut_preset_resistance_4: ""
        property string shortcut_preset_resistance_5: ""
        property string shortcut_preset_speed_1: ""
        property string shortcut_preset_speed_2: ""
        property string shortcut_preset_speed_3: ""
        property string shortcut_preset_speed_4: ""
        property string shortcut_preset_speed_5: ""
        property string shortcut_preset_inclination_1: ""
        property string shortcut_preset_inclination_2: ""
        property string shortcut_preset_inclination_3: ""
        property string shortcut_preset_inclination_4: ""
        property string shortcut_preset_inclination_5: ""
        property string shortcut_preset_powerzone_1: ""
        property string shortcut_preset_powerzone_2: ""
        property string shortcut_preset_powerzone_3: ""
        property string shortcut_preset_powerzone_4: ""
        property string shortcut_preset_powerzone_5: ""
        property string shortcut_preset_powerzone_6: ""
        property string shortcut_preset_powerzone_7: ""
        property string shortcut_auto_resistance: ""
        property string shortcut_lap: ""
        property string shortcut_start_stop: ""
        property string shortcut_stop: ""
        property string shortcut_preset_speed_6: ""
        property string shortcut_preset_speed_7: ""
        property string shortcut_preset_speed_8: ""
        property string shortcut_preset_speed_9: ""
        property string shortcut_preset_speed_10: ""
    }

    // The keys the window writes itself sit in copies of their own, like the one of profiles.qml.
    // A change of any property makes Qt.labs.settings write every property of its copy, and the
    // copy above holds what was read at start: with these keys in it, a write here put back the
    // old values of the settings changed on the settings page since then (gym mode, shortcuts)
    Settings {
        id: textScaleSettings
        Component.onCompleted: retakeSettingsSnapshot(textScaleSettings)
        // the settings page writes both through setTextScaleOption too, so one is not stale when
        // the other is written (a profile loaded from C++ asks for a restart anyway)
        property int ui_text_scale: 100
        property bool ui_text_scale_system: true
    }
    Settings {
        id: uiLookSettings
        Component.onCompleted: retakeSettingsSnapshot(uiLookSettings)
        // written by ui.setOption(): the settings page (Appearance, Theme, Accent, the switch of
        // the modern look) and Yes in the question about the modern look
        property bool ui_modern: false
        property string ui_theme: "graphite"
        property string ui_accent: "violet"
        property string ui_theme_mode: "auto"
    }

    // Modern look (ui_modern, off by default), switched in Settings > General UI
    // Options. Pages and Ui* components read the palette
    // and the text sizes through window.ui; with ui.modern off every page keeps its classic look,
    // and nothing here asks the system for its theme
    readonly property QtObject ui: QtObject {
        readonly property bool modern: uiLookSettings.ui_modern

        // Appearance: "auto" follows the night mode of the phone (dark on Android before 10 and
        // iOS before 13, which have no dark theme) and the app mode of Windows, "dark" and "light"
        // are fixed. The classic look is always dark.
        readonly property string themeMode: uiLookSettings.ui_theme_mode
        property bool systemDark: true
        readonly property bool dark: !modern || themeMode === "dark" || (themeMode !== "light" && systemDark)

        readonly property var themes: ({
            "graphite": { bg: "#111318", surface: "#1B1E24", surfaceHigh: "#23272E", surfaceHighest: "#2D323A",
                          outline: "#3B414B", textMain: "#E4E6EB", textMuted: "#A2A8B3",
                          inverseSurface: "#E4E6EB", inverseText: "#1A1C20" },
            "oled":     { bg: "#000000", surface: "#101215", surfaceHigh: "#181B1F", surfaceHighest: "#22262B",
                          outline: "#30353C", textMain: "#E6E7EA", textMuted: "#9CA2AC",
                          inverseSurface: "#E6E7EA", inverseText: "#111214" },
            "midnight": { bg: "#0B1220", surface: "#131C2D", surfaceHigh: "#1B2639", surfaceHighest: "#243148",
                          outline: "#35445F", textMain: "#E3E9F4", textMuted: "#99A6BE",
                          inverseSurface: "#E3E9F4", inverseText: "#162033" }
        })
        readonly property var accents: ({
            "violet": "#B69DF8", "blue": "#7AB8FF", "teal": "#4FD8C4",
            "green": "#7EDC8A", "orange": "#FFB36B", "pink": "#F7A1C4"
        })
        readonly property var lightThemes: ({
            "graphite": { bg: "#F4F5F7", surface: "#FFFFFF", surfaceHigh: "#ECEEF1", surfaceHighest: "#E1E4E8",
                          outline: "#C4C8CF", textMain: "#1A1C20", textMuted: "#5B616B",
                          inverseSurface: "#2B2F36", inverseText: "#F1F2F4" },
            "oled":     { bg: "#FFFFFF", surface: "#F3F4F6", surfaceHigh: "#E9EBEE", surfaceHighest: "#DDE0E4",
                          outline: "#C8CCD2", textMain: "#111214", textMuted: "#5A5F68",
                          inverseSurface: "#22262B", inverseText: "#F3F4F6" },
            "midnight": { bg: "#EEF2F9", surface: "#FFFFFF", surfaceHigh: "#E3E9F4", surfaceHighest: "#D6DFEE",
                          outline: "#B8C4D9", textMain: "#162033", textMuted: "#55627A",
                          inverseSurface: "#243148", inverseText: "#EEF2F9" }
        })
        // At least 5:1 as text on every light surface (WCAG AA asks 4.5), and white on them as fill
        readonly property var lightAccents: ({
            "violet": "#6444BE", "blue": "#1B59B3", "teal": "#00675B",
            "green": "#26682A", "orange": "#984200", "pink": "#A32C62"
        })
        readonly property var t: dark ? (themes[uiLookSettings.ui_theme] || themes["graphite"])
                                      : (lightThemes[uiLookSettings.ui_theme] || lightThemes["graphite"])
        readonly property var a: dark ? accents : lightAccents

        // The system is asked only while the modern look is on
        function refreshSystemTheme() {
            if (modern)
                systemDark = AndroidStatusBar.systemDarkMode()
        }
        onModernChanged: refreshSystemTheme()
        Component.onCompleted: refreshSystemTheme()

        readonly property color bg: t.bg
        readonly property color surface: t.surface
        readonly property color surfaceHigh: t.surfaceHigh
        readonly property color surfaceHighest: t.surfaceHighest
        readonly property color outline: t.outline
        readonly property color textMain: t.textMain
        readonly property color textMuted: t.textMuted
        // Inverse surface (Material 3 inverseSurface / inverseOnSurface): a light toast on a
        // dark page and a dark one on a light page
        readonly property color inverseSurface: t.inverseSurface
        readonly property color inverseText: t.inverseText
        readonly property color accent: a[uiLookSettings.ui_accent] || a["violet"]
        // the name of the accent: UiButton.inverse takes the one of the opposite theme
        readonly property string accentName: uiLookSettings.ui_accent
        readonly property color accentInk: dark ? "#12101A" : "#FFFFFF"
        readonly property color danger: dark ? "#FF8A80" : "#C62828"
        readonly property color ok: dark ? "#7EDC8A" : "#2E7D32"
        // Mark drawn on a danger-coloured badge ("!")
        readonly property color dangerInk: dark ? "#000000" : "#FFFFFF"
        // Notes that ask for attention but are not errors: the orange pair of the accents above
        readonly property color warning: dark ? "#FFB36B" : "#984200"
        // Mark drawn on a warning-coloured badge ("!")
        readonly property color warningInk: dark ? "#000000" : "#FFFFFF"
        // Dimming behind a modal popup
        readonly property color scrim: Qt.rgba(0, 0, 0, dark ? 0.6 : 0.4)

        // Type scale: the role sizes at 100 %, times the text size of the app (window.textScale).
        // Pages and Ui* components take a role, not a number, so the text of the modern look grows as one
        function fontPx(base) { return window.fontPx(base) }
        // The font f with another size (and weight): Qt.font() alone keeps nothing but what it is given
        function fontOf(f, px, weight) {
            return Qt.font({ family: f.family, pixelSize: px, weight: weight === undefined ? f.weight : weight,
                             italic: f.italic, capitalization: f.capitalization, letterSpacing: f.letterSpacing,
                             hintingPreference: f.hintingPreference })
        }
        readonly property int fontHeadline: fontPx(22) // page titles
        readonly property int fontTitle: fontPx(20)    // dialog titles, empty states
        readonly property int fontTitleSmall: fontPx(18) // toolbar title
        readonly property int fontBody: fontPx(16)     // dialog text, list titles, fields
        readonly property int fontLabel: fontPx(15)    // drawer entries, group titles
        readonly property int fontCaption: fontPx(13)  // secondary lines, chips, captions
        // Material 3 roles of the settings pages: a row - its label, the
        // value of its field or list - is Body Large (fontBody); buttons, the items of an open list,
        // nested headers and table headers Label Large / Title Small 14; the hint under a setting
        // Body Small 12
        readonly property int fontLabelLarge: fontPx(14)
        readonly property int fontBodySmall: fontPx(12)
        // The font of a settings page (its root sets it, the rows inherit it): the size of Body
        // Large only. A control takes from its parent only what the parent font sets, the rest
        // from the font of its style (Qt 5.15.0 QQuickControlPrivate::inheritFont,
        // qquickcontrol.cpp:555-571; Qt.font sets only the fields given, qquickglobal.cpp:322-419):
        // a button keeps the weight Medium of the Material style
        readonly property font rowFont: Qt.font({ pixelSize: fontBody })
        // The item lies on a settings page of the modern look: a root with typeScalePage (the
        // pages that set rowFont). The parents are read in the binding that calls it, so it
        // follows a move of the item
        function onTypeScalePage(item) {
            for (var p = item ? item.parent : null; p; p = p.parent)
                if (p.typeScalePage === true)
                    return true
            return false
        }
        // A button or a list item takes Label Large where the text around it is Body Large (a
        // settings page, onTypeScalePage); elsewhere it keeps the size it inherits
        function labelPx(px) { return px === fontBody ? fontLabelLarge : px }
        // The app font (12 on the emulator, not the Material 14): labels, fields, buttons, lists
        readonly property int fontBase: fontPx(window.appFontPx)

        readonly property string themeName: uiLookSettings.ui_theme

        function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
        // A title without its emoji ("Maps 🗺️", "Video 🎥"): Qt 5 on Android draws no colour emoji
        // with the app font, they showed as boxes. For the headers of the modern look and the
        // toast and search results of the settings page (its plainTitle() calls this). Drops a
        // pictograph (a surrogate pair in U+1F000-1FBFF, or U+2300-23FF, U+2600-27BF) with the
        // spaces before it and the emoji style mark (U+FE0F) after it
        function plainTitle(text) {
            var s = String(text)
            var out = ""
            var gap = ""
            for (var i = 0; i < s.length; i++) {
                var c = s.charCodeAt(i)
                var n = 0
                if (c >= 0xD83C && c <= 0xD83E && i + 1 < s.length
                        && s.charCodeAt(i + 1) >= 0xDC00 && s.charCodeAt(i + 1) <= 0xDFFF)
                    n = 2
                else if ((c >= 0x2300 && c <= 0x23FF) || (c >= 0x2600 && c <= 0x27BF))
                    n = 1
                if (n > 0) {
                    gap = ""
                    i += n - 1
                    if (i + 1 < s.length && s.charCodeAt(i + 1) === 0xFE0F)
                        i++
                } else if (s[i].trim() === "") {
                    gap += s[i]
                } else {
                    out += gap + s[i]
                    gap = ""
                }
            }
            return (out + gap).trim()
        }
        // Text that the classic look paints in a fixed colour (mostly white) on the page
        // background: the theme text colour in the modern look, the old colour otherwise
        function ink(classic) { return modern ? textMain : classic }
        // The settings page has its own Settings object, which the window's does not hear
        // about until a restart: it writes through here, so the look changes at once
        function setOption(key, value) {
            uiLookSettings[key] = value
        }
        // ...and reads through here ("Changed" and the cards of the settings search): the copy of
        // the window is the one that applies the look
        function option(key) { return uiLookSettings[key] }
        // Zone colours of the tiles are made for a dark page: darker ones on a light page
        function zoneInk(c) { return dark ? c : Qt.darker(c, 1.7) }

        // Theme of the web pages in a WebView (charts, workout history, maps, workout editor and
        // preview): their qz-theme-bridge.js maps these onto CSS variables. Null in the classic
        // look, so the pages keep their own palette. All tokens are opaque: toString() gives "#rrggbb", which CSS
        // reads; a translucent one would come out as "#aarrggbb", which CSS misreads.
        readonly property var webTheme: !modern ? null : ({
            modern: "1",
            dark: dark,
            bg: bg.toString(),
            surface: surface.toString(),
            surfaceHigh: surfaceHigh.toString(),
            surfaceHighest: surfaceHighest.toString(),
            outline: outline.toString(),
            text: textMain.toString(),
            muted: textMuted.toString(),
            accent: accent.toString(),
            accentInk: accentInk.toString(),
            danger: danger.toString()
        })
        // The theme as a URL fragment for the first load of such a page ("" in the classic look)
        function webThemeFragment() {
            if (!webTheme)
                return ""
            var parts = []
            for (var key in webTheme) {
                var value = key === "dark" ? (webTheme.dark ? "1" : "0") : webTheme[key]
                parts.push(key + "=" + encodeURIComponent(value))
            }
            return "#" + parts.join("&")
        }
        // Script that applies the current theme to an open page, for WebView.runJavaScript():
        // qzApplyTheme(null) takes it off when the modern look is switched off
        function webThemeScript() {
            return "window.qzApplyTheme && window.qzApplyTheme(" + JSON.stringify(webTheme) + ")"
        }
        // The theme of the Android floating window (floating.htm, hfloating.htm) as a URL fragment, read by
        // homeform::floatingOpen(); "" in the classic look. Always the dark palette of the chosen theme and
        // accent: the window lies over the video of another app, whatever the theme of QZ.
        function floatingThemeFragment() {
            if (!modern)
                return ""
            var d = themes[uiLookSettings.ui_theme] || themes["graphite"]
            var theme = {
                modern: "1",
                dark: "1",
                bg: d.bg,
                surface: d.surface,
                surfaceHigh: d.surfaceHigh,
                surfaceHighest: d.surfaceHighest,
                outline: d.outline,
                text: d.textMain,
                muted: d.textMuted,
                accent: accents[uiLookSettings.ui_accent] || accents["violet"],
                // the dark values of accentInk and danger above
                accentInk: "#12101A",
                danger: "#FF8A80"
            }
            var parts = []
            for (var key in theme)
                parts.push(key + "=" + encodeURIComponent(theme[key]))
            return "#" + parts.join("&")
        }
        // The same, as a property: a change of theme, accent or look while the floating window is open
        // reopens it with the new one (homeform::floatingRestyle()), as the page reads it only when it opens
        readonly property string floatingTheme: floatingThemeFragment()
        onFloatingThemeChanged: window.floatingRestyle()
    }

    // Classic look: undefined resets them to the style (qtquickcontrols2.conf), as without these lines
    Material.theme: ui.modern ? (ui.dark ? Material.Dark : Material.Light) : undefined
    Material.accent: ui.modern ? ui.accent : undefined
    Material.background: ui.modern ? ui.bg : undefined

    // The phone can switch its night mode while the app runs (by schedule or from the quick
    // settings): Android reports it as a configuration change, iOS as a change of the window traits.
    // Both are read again on the return to the foreground too (onStateChanged below)
    Connections {
        target: AndroidStatusBar
        function onSystemThemeChanged() { window.ui.refreshSystemTheme() }
    }

    // iOS: around a window in the safe area the system paints the areas under the status bar and
    // the home indicator black. The modern look gives them the page colour (seen until its window
    // takes the whole screen) and the status bar text its contrast; the classic look keeps them as
    // they are, unless the modern one was on.
    // Android: the theme Qt 5.15 sets paints the status bar black over the app. The modern look
    // makes it transparent (the page and the drawer sheet reach the top of the screen) with icons in
    // the contrast of the page; the classic look keeps the black bar, as before
    property bool systemBarsColored: false
    function applySystemBars() {
        if ((Qt.platform.os !== "ios" && Qt.platform.os !== "android") || (!ui.modern && !systemBarsColored))
            return
        AndroidStatusBar.setSystemBarsColor(ui.modern ? ui.bg : "black", ui.dark, ui.modern)
        systemBarsColored = ui.modern
    }
    Connections {
        target: window.ui
        function onBgChanged() { window.applySystemBars() }
        function onDarkChanged() { window.applySystemBars() }
        function onModernChanged() { window.applySystemBars() }
    }
    Settings {
        id: pelotonLoginSettings
        Component.onCompleted: retakeSettingsSnapshot(pelotonLoginSettings)
        // written together, by the Peloton authentication question
        property string peloton_username: "username"
        property string peloton_password: "password"
    }
    // The two cutout keys apart: the flag is written while the margin may have been changed on
    // the settings page, which this copy does not know of
    Settings {
        id: cutoutMarginSettings
        property bool android_landscape_cutout_margin: true
    }
    Settings {
        id: cutoutPromptSettings
        property bool android_landscape_cutout_prompt_shown: false
    }

    // Text size of the app (not the tiles, they follow ui_zoom). On Android and iOS it follows the
    // system text size by default, capped so the fixed-height rows still fit; otherwise ui_text_scale.
    // Qt 5.15 applies neither by itself, and Qt.application.font is constant, so the size goes
    // through the window font, which the labels, fields, buttons, lists and menus inherit
    readonly property bool systemTextScaleAvailable: Qt.platform.os === "android" || Qt.platform.os === "ios"
    readonly property real systemTextScaleCap: 1.5
    property real systemTextScale: AndroidStatusBar.systemFontScale()
    readonly property real textScale: systemTextScaleAvailable && textScaleSettings.ui_text_scale_system
        ? Math.max(0.8, Math.min(systemTextScaleCap, systemTextScale))
        : Math.max(0.8, Math.min(1.7, textScaleSettings.ui_text_scale / 100))
    // At 100 % every size stays exactly as before
    function fontPx(base) { return textScale === 1 ? base : Math.round(base * textScale) }
    // On iOS the app font is not the one of the controls: Qt gives it the size of the body text,
    // 17 px at the default system text size and more with a bigger one (Dynamic Type), while the
    // controls keep 14 px. So the controls are scaled from 14 and a plain Text from 17
    readonly property bool iosTextSize: Qt.platform.os === "ios"
    readonly property int iosBodyPx: 17
    readonly property int appFontPx: iosTextSize ? 14 : Qt.application.font.pixelSize > 0 ? Qt.application.font.pixelSize : 14
    // Size of the hints under the settings. Where the app font has no pixel size (desktop)
    // "pixelSize - 2" is ignored and the hints have the size of the text: kept so when scaled
    // Modern look: Body Small; the pages that use it are the settings
    readonly property int fontHint: ui.modern ? ui.fontBodySmall
        : textScale === 1 ? Qt.application.font.pixelSize - 2
        : iosTextSize ? Math.round((iosBodyPx - 2) * textScale)
        : fontPx(Qt.application.font.pixelSize > 0 ? Qt.application.font.pixelSize - 2 : appFontPx)
    // The window font is set only for a size other than 100 % and reset otherwise
    readonly property int scaledFontPx: textScale !== 1 ? fontPx(appFontPx) : 0
    // The size a row of a settings page sets on itself with a size other than 100 % (its Binding
    // on scaledFontPx > 0): the window font in the classic look, Body Large in the modern one -
    // the size its page gives it at 100 %
    readonly property int rowScaledPx: ui.modern ? ui.fontBody : scaledFontPx
    // Size of a plain Text, which takes the app font, not the window font (0 at 100 %). On Android
    // the app font has a pixel size, the one of the controls. On iOS a Text is scaled from the body
    // size (above); on desktop the app font has a point size (in QML "pointSize": there is no
    // "pointSizeF"), so a Text is scaled from that, in pixels
    readonly property int plainFontPx: textScale === 1 ? 0
        : iosTextSize ? Math.round(iosBodyPx * textScale)
        : Qt.application.font.pixelSize > 0 || !(Qt.application.font.pointSize > 0) ? scaledFontPx
        : Math.round(Qt.application.font.pointSize * Screen.logicalPixelDensity * 25.4 / 72 * textScale)
    // Base of a plain Text that is a multiple of the text size (the file names in profiles)
    readonly property int plainBasePx: iosTextSize ? iosBodyPx : appFontPx
    // Font of the section headers of the settings: a plain Text, which does not inherit the window
    // font. At 100 % the app font, the one a Text takes by itself
    readonly property font headerFont: textScale === 1 ? Qt.application.font
        : Qt.font({ family: Qt.application.font.family, pixelSize: plainFontPx })
    // Wrap mode of a label next to a field: with a bigger text it no longer fits in one line
    // and ran under the field and the OK button. The fixed-size popups below wrap their text too,
    // and then take the width of the screen and the height of the text.
    // Modern look: always wraps - the labels of the settings take Body Large (16), and a long one
    // no longer fits beside its field at 100 % either; the classic look as before
    readonly property int labelWrap: textScale === 1 && !ui.modern ? Text.NoWrap : Text.WordWrap
    // Space under the hint of a setting: a wrapped label of the next one fills its row and
    // touched the hint above it, the two read as one block
    readonly property int hintGap: textScale === 1 ? 0 : Math.round(6 * textScale)
    function applyTextScale() {
        if (scaledFontPx > 0)
            font.pixelSize = scaledFontPx
        else
            font = undefined
    }
    onScaledFontPxChanged: applyTextScale()
    Component.onCompleted: applyTextScale()
    // The settings page has its own Settings object, which this one does not hear about until a
    // restart: the text size options are written through here, so the size changes at once
    function setTextScaleOption(key, value) {
        textScaleSettings[key] = value
    }
    // The system text size is changed in the phone settings, while QZ is in the background
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive) {
                window.systemTextScale = AndroidStatusBar.systemFontScale()
                window.ui.refreshSystemTheme()
                // the first time at start-up, when the native window is there
                window.applySystemBars()
                window.refreshIosSafeArea()
            }
        }
    }


    Store {
        id: iapStore
    }

    Loader {
      id: googleMapUI
      source:"GoogleMap.qml";
      active: false
      onLoaded: { console.log("googleMapUI loaded"); stackView.push(googleMapUI.item); }
      // no QtWebView module: see webPageLoads()
      onStatusChanged: { if (status === Loader.Error) stackView.push("WebViewMissing.qml"); }
    }

    // here in order to cache everything for the SwagBagView
    Product {
        id: productUnlockVowels
        type: Product.Unlockable
        store: iapStore
        identifier: "org.cagnulein.qdomyoszwift.swagbag"

        onPurchaseSucceeded: {
            console.log(identifier + " purchase successful");
            applicationData.vowelsUnlocked = true;
            transaction.finalize();
            pageStack.pop();
        }

        onPurchaseFailed: {
            console.log(identifier + " purchase failed");
            console.log("reason: "
                        + transaction.failureReason === Transaction.CanceledByUser ? "Canceled" : transaction.errorString);
            transaction.finalize();
        }

        onPurchaseRestored: {
            console.log(identifier + " purchase restored");
            applicationData.vowelsUnlocked = true;
            console.log("timestamp: " + transaction.timestamp);
            transaction.finalize();
            pageStack.pop();
        }
    }

    property bool lapPromptVisible: false
    property string lapPromptText: ""

    function isLapPromptMessage(message) {
        var lowerMessage = message.toLowerCase()
        return (lowerMessage.indexOf("press") >= 0 && lowerMessage.indexOf("lap") >= 0) ||
               (lowerMessage.indexOf("lap") >= 0 && lowerMessage.indexOf("continue") >= 0 &&
                lowerMessage.indexOf("received") < 0)
    }

    Rectangle {
        id: lapPromptOverlay
        z: Infinity
        visible: window.lapPromptVisible
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, 520)
        height: Math.max(96, lapPromptLabel.implicitHeight + 44)
        // modern look: the accent of the theme with its ink, corner 28 and the shadow of an element over the
        // content instead of the white border
        radius: window.ui.modern ? 28 : 8
        color: window.ui.modern ? window.ui.accent : "#9C27B0"
        border.color: "white"
        border.width: window.ui.modern ? 0 : 3
        opacity: visible ? 1 : 0
        layer.enabled: window.ui.modern && visible
        layer.effect: DropShadow {
            transparentBorder: true
            horizontalOffset: 0
            verticalOffset: 2
            radius: 8
            samples: 17
            color: Qt.rgba(0, 0, 0, window.ui.dark ? 0.5 : 0.25)
        }

        Label {
            id: lapPromptLabel
            anchors.fill: parent
            anchors.margins: 16
            text: window.lapPromptText
            color: window.ui.modern ? window.ui.accentInk : "white"
            font.bold: true
            font.pixelSize: window.ui.modern ? window.ui.fontHeadline : window.fontPx(26)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }

        SequentialAnimation on scale {
            running: lapPromptOverlay.visible
            loops: Animation.Infinite
            NumberAnimation { from: 1.0; to: 1.05; duration: 450; easing.type: Easing.InOutQuad }
            NumberAnimation { from: 1.05; to: 1.0; duration: 450; easing.type: Easing.InOutQuad }
        }
    }

    Timer {
        id: lapPromptAutoClose
        interval: 15000
        repeat: false
        onTriggered: window.lapPromptVisible = false
    }

    // Every message of homeform, in their order: two in a row are two toasts
    function showPendingToasts() {
        var pending = rootItem ? rootItem.takeToasts() : []
        for (var i = 0; i < pending.length; i++) {
            var message = pending[i].text
            if (message === "") {
                toast.clear(pending[i].series)
                continue
            }
            if (window.isLapPromptMessage(message)) {
                window.lapPromptText = message;
                window.lapPromptVisible = true;
                lapPromptAutoClose.restart();
                // the lap prompt is drawn by QML only, like a toast (ToastManager.show())
                rootItem.announceForAccessibility(message);
            } else {
                toast.show(message, 0, pending[i].series, pending[i].untilTapped);
            }
        }
    }

    // callLater: the messages of the start are shown once the window runs, not while homeform is being made
    Connections {
        target: rootItem
        ignoreUnknownSignals: true
        function onToastAdded() { Qt.callLater(window.showPendingToasts) }
    }

    Timer {
       id: gymModeStartupTimer
       interval: 1500
       running: true
       repeat: true
       onTriggered: {
            if (typeof rootItem === "undefined" || !rootItem) {
                return
            }
            maybeOpenGymModePopup()
            if (popupGymMode.visible || rootItem.hasConnectedDevice() || gymModePopupDismissed || !settings.gym_mode) {
                stop()
            }
        }
    }

    /*
    Timer {
        interval: 1000
        repeat: true
        running: true
        property int i: 0
        onTriggered: {
            toast.show("This timer has triggered " + (++i) + " times!");
        }
    }

    Timer {
        interval: 3000
        repeat: true
        running: true
        property int i: 0
        onTriggered: {
            toast.show("This important message has been shown " + (++i) + " times.", 5000);
        }
    }*/

    // A page with a web view can't be loaded in a build without the QtWebView module (Windows MinGW).
    // To be asked before push(): a push() of such a page returns the page already shown
    // (qquickstackview.cpp v5.15.2:619-621) and leaves an empty entry in the stack (qquickstackview_p.cpp:176-187)
    function webPageLoads(page) {
        var component = Qt.createComponent(page)
        if (component.status !== Component.Error)
            return true
        console.log(component.errorString())
        return false
    }

    // Opens a page with a web view, or a notice in its place. Returns null when the page can't be opened
    function openWebPage(stack, page, properties) {
        if (webPageLoads(page))
            return stack.push(page, properties || {})
        stack.push("WebViewMissing.qml")
        return null
    }

    // The same for the sign-in pages. Where the sign-in goes through the browser of the system
    // (homeform::onStravaAuthorizeWithBrowser() and the like) it works without the page, so no notice
    function openSignInPage(stack, page) {
        if (webPageLoads(page))
            return stack.push(page)
        var inBrowser = Qt.platform.os === "windows" || Qt.platform.os === "osx" ||
                String(settings.value("strava_auth_external_webbrowser", false)) === "true"
        if (!inBrowser)
            stack.push("WebViewMissing.qml")
        return null
    }

    // Shared by the toolbar "◄" button and the Android back button.
    // stepInsidePage: pages with their own inner navigation (Wizard, training programs
    // list) first go back one step there, via their handleBack().
    // Returns false when there is nothing to go back to (home page).
    function navigateBack(stepInsidePage) {
        if (stepInsidePage && stackView.currentItem && typeof stackView.currentItem.handleBack === "function" &&
                stackView.currentItem.handleBack()) {
            return true
        }
        if (stackView.depth <= 1) {
            return false
        }

        var remindToSaveProfile = headerToolbar.settingsPageActive &&
                stackView.currentItem &&
                typeof stackView.currentItem.profileSaveReminderNeeded === "function" &&
                stackView.currentItem.profileSaveReminderNeeded()
        var activeProfileName = currentProfileName

        if(window.settings_restart_to_apply === true) {
            window.settings_restart_to_apply = false;
            // Not when the settings are back as they were at the opening of the settings page (a
            // setting switched on and off again). That page may be under the current one (Tiles
            // Options...): those pages change the same settings
            var settingsPage = stackView.find(function(item) {
                return typeof item.settingsChangedSinceOpen === "function"
            })
            if (settingsPage === null || settingsPage.settingsChangedSinceOpen())
                popupRestartApp.visible = true;
        }

        stackView.pop()
        // Back from a page opened out of the settings (Tiles Options...) the settings keep their
        // load and save buttons, and with them the tile lock, map, video and chart stay hidden
        var backOnSettings = stackView.depth > 1 && headerToolbar.settingsPageActive
        toolButtonLoadSettings.visible = backOnSettings;
        toolButtonSaveSettings.visible = backOnSettings;
        rootItem.sortTiles()
        if (remindToSaveProfile) {
            toast.show(qsTr("Remember to save profile \"%1\" if you want to keep these changes in this profile.").arg(activeProfileName))
        }
        return true
    }

    // On Android an unhandled back key closes the window, which quits the app.
    // (Keys.onBackPressed cannot be attached to ApplicationWindow: it is not an Item.)
    // Popups and the drawer close themselves on back before this is reached.
    // Android 16+ with targetSdk 36 no longer sends the back key to the app unless
    // AndroidManifest.xml sets android:enableOnBackInvokedCallback="false".
    onClosing: {
        if (OS_VERSION !== "Android") {
            return
        }
        // The black layer of the Black screen tile is not modal, so Back comes here: it removes
        // the layer only, the page under it stays
        if (blackScreenLayer.opened) {
            close.accepted = false
            blackScreenLayer.close()
            return
        }
        if (navigateBack(true)) {
            close.accepted = false
            return
        }
        // Home page with the tiles unlocked (the edit mode of the modern look): back leaves that
        // mode as the lock button (Done) does, it does not offer to exit. The tile changes are
        // already saved. Not in navigateBack: it is one page back and returns false when there is
        // no page to go back to; the lock is a state of the home page, so it is checked here
        if (window.lockTiles) {
            close.accepted = false
            toolButtonLockTiles.clicked()
            return
        }
        if (backToExitTimer.running) {
            return  // second press within the interval: let the app close
        }
        close.accepted = false
        backToExitTimer.start()
        toast.show(qsTr("Press back again to exit"), backToExitTimer.interval)
    }

    Timer {
        id: backToExitTimer
        repeat: false
        interval: 2000 // ms
    }

    UiNotice {
        id: popup
        text: qsTr("Program has been loaded correctly. Press start to begin!")
    }

    UiNotice {
        id: popupGpxRoute
        property bool started: false
        text: started ? qsTr("Route started") : popup.text
    }

    Connections {
        target: rootItem
        ignoreUnknownSignals: true
        function onGpxRouteOpened(started) {
            popupGpxRoute.started = started
            popupGpxRoute.open()
        }
    }

    UiMessageDialog {
           id: popupPelotonAuth
           text: qsTr("Peloton Authentication Change")
           informativeText: qsTr("Peloton has moved to a new authentication system. Username and password are no longer required.\n\nWould you like to switch to the new authentication method now?")
           buttons: (MessageDialog.Yes | MessageDialog.No)
           onYesClicked: {
               pelotonLoginSettings.peloton_username = "username"
               pelotonLoginSettings.peloton_password = "password"
               window.openSignInPage(stackView, "WebPelotonAuth.qml")
               peloton_connect_clicked()
           }
           onNoClicked: this.visible = false
           visible: false
       }

    Timer {
       id: pelotonAuthCheck
       interval: 1000  // 1 second delay after startup
       running: true
       repeat: false
       onTriggered: {
           if (pelotonLoginSettings.peloton_password !== "password") {
               popupPelotonAuth.visible = true
           }
       }
    }

    UiInfoPopup {
        id: popupClassificaHelper
        onClosed: window.openWebPage(stackView, "Classifica.qml");
        text: qsTr("QZ Classifica is a realtime viewer about the actual\neffort of every QZ users! If you want to join in,\nchoose a nickname in the general settings\nand enable the QZ Classifica setting in the\nexperimental settings section and\nrestart the app.")
    }

    UiPopup {
        id: popupGymMode
        parent: Overlay.overlay
        x: Math.round((parent.width - width) / 2)
        y: Math.round((parent.height - height) / 2)
        width: Math.min(parent.width - 30, 720)
        // with a bigger text the content is taller: Skip fell out. Modern: the height of the content, as a
        // Material 3 dialog - the fonts of the type scale are bigger than the classic ones (Skip and Next
        // fell below the window at 100 % too), and with Bluetooth off a minimum left an empty band
        readonly property real contentFitHeight: gymModeColumn.implicitHeight + 36 + topPadding + bottomPadding
        height: modern ? Math.min(parent.height - 40, contentFitHeight)
            : window.textScale !== 1
            ? Math.min(parent.height - 40, Math.max(260, contentFitHeight))
            : Math.min(parent.height - 40, 260)
        // Modern: the window grows smoothly when the list comes (Bluetooth switched on); not at opening
        Behavior on height {
            enabled: popupGymMode.modern && popupGymMode.opened
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
        modal: true
        focus: true
        closePolicy: Popup.NoAutoClose
        // Bluetooth off before the window comes in, not after (opened is already true in onOpened):
        // the window enters with "Bluetooth is off", not with the search shown for a moment
        onAboutToShow: bluetoothOff = rootItem.bluetoothSearchOff()
        onOpened: {
            pickedDevice = ""
            // opened again after a disconnection: no row of the last pick marked in the list
            gymModeDeviceComboBox.value = ""
            idleSeconds = 0
            // the search of the home page keeps its pauses at most 10 s while the window is open
            rootItem.setGymModeWindowOpen(true)
            if (!rootItem.bluetoothSearchOff())
                rootItem.bluetoothSearchNow()
            pollState()
        }
        onClosed: rootItem.setGymModeWindowOpen(false)

        // The window shows the countdown of the search of the home page (one number on both). With
        // Bluetooth off there is no search, so the window says so instead
        readonly property int refreshSeconds: 10
        property int secondsLeft: 0
        // No search running or due although Bluetooth is on (a scan that failed: Location off, or any
        // error on iOS): as before, the window starts one every refreshSeconds
        property int idleSeconds: 0
        property bool bluetoothOff: false
        // The trainer marked in the list: Next connects to it. The list is sorted by signal and
        // filled again at every opening, so a tap only marks and the name is kept apart
        property string pickedDevice: ""
        // Only the found trainers: "Disabled" and "Wifi" of the settings list mean nothing here
        readonly property var devices: {
            var r = []
            // rootItem appears after the window is built: until then, an empty list
            if (typeof rootItem === "undefined" || !rootItem || !rootItem.bluetoothDevices)
                return r
            var all = rootItem.bluetoothDevices
            for (var i = 0; i < all.length; i++)
                if (all[i] !== "Disabled" && all[i] !== "Wifi")
                    r.push(all[i])
            return r
        }
        function pollState() {
            // switched on: the search starts by itself right now
            bluetoothOff = rootItem.bluetoothSearchOff()
            var next = rootItem.bluetoothNextSearchSeconds()
            // connected while the window is open (a DirCon trainer): no search to wait for
            if (bluetoothOff || next >= 0 || rootItem.hasConnectedDevice()) {
                idleSeconds = 0
                secondsLeft = Math.max(next, 0)
                return
            }
            idleSeconds++
            secondsLeft = refreshSeconds - idleSeconds
            if (idleSeconds < refreshSeconds)
                return
            idleSeconds = 0
            rootItem.bluetoothSearchNow()
        }

        Column {
            id: gymModeColumn
            anchors.fill: parent
            anchors.margins: 18
            spacing: 14

            Label {
                width: parent.width
                text: qsTr("Select Your Gym Device")
                // Modern: the title of UiMessageDialog
                font.pixelSize: popupGymMode.modern ? window.ui.fontTitle : window.fontPx(Qt.application.font.pixelSize + 10)
                font.weight: popupGymMode.modern ? Font.DemiBold : Font.Bold
                color: window.ui.ink(Material.foreground)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8

                // Bluetooth is off: a warning, not an error (the user switched it off), the sign of
                // the home page, drawn because the app font has no warning sign
                Rectangle {
                    id: gymModeOffMark
                    visible: popupGymMode.bluetoothOff
                    anchors.verticalCenter: parent.verticalCenter
                    // follows the size of the sign, so the "!" stays inside with a bigger text
                    width: Math.round(gymModeOffSign.font.pixelSize * 1.4)
                    height: width
                    radius: width / 2
                    color: window.ui.warning
                    Accessible.ignored: true
                    Label {
                        id: gymModeOffSign
                        anchors.centerIn: parent
                        text: "!"
                        color: window.ui.warningInk
                        font.pixelSize: popupGymMode.modern ? window.ui.fontBody : window.fontPx(16)
                        font.bold: true
                        // Qt 5.15 lifts the children of an ignored item into the tree: the sign has
                        // to be ignored itself, the status text next to it says the words
                        Accessible.ignored: true
                    }
                }

                Label {
                    width: Math.min(gymModeStatusUnwrapped.implicitWidth, gymModeColumn.width - (popupGymMode.bluetoothOff ? gymModeOffMark.width + 8 : 0))
                    // Bluetooth is off: the one thing to do here, so larger and bold (modern: Title
                    // Small, under the Title of the window, and Body of the type scale). appFontPx: the
                    // size of the controls this label had before (on iOS the app font is bigger)
                    font.pixelSize: popupGymMode.modern ? (popupGymMode.bluetoothOff ? window.ui.fontTitleSmall : window.ui.fontBody)
                                    : window.fontPx(popupGymMode.bluetoothOff ? window.appFontPx + 6 : window.appFontPx)
                    font.bold: popupGymMode.bluetoothOff
                    // or Nearby devices is not allowed (Android 12 and newer)
                    text: popupGymMode.bluetoothOff ? rootItem.bluetoothSearchStatus()
                          : popupGymMode.devices.length === 0 ? qsTranslate("homeform", "Searching for the device...")
                          : qsTr("QZ found the nearby Bluetooth trainers. Choose the machine you want to use for this session.")
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    color: window.ui.ink(Material.foreground)
                    // the width of the longest line: a wrapped Text of Qt 5 adds up the widths of its
                    // lines in implicitWidth, and two short ones would stand apart from the mark
                    Text {
                        id: gymModeStatusUnwrapped
                        visible: false
                        text: parent.text
                        font: parent.font
                        Accessible.ignored: true
                    }
                }
            }

            // The search goes on while the window is open: the rows of the open list must stay where they
            // are (DeviceComboBox, devices found while it is open go to the end). The shown text
            // follows the marked trainer, not currentIndex: the list is filled again on every opening
            DeviceComboBox {
                id: gymModeDeviceComboBox
                Accessible.name: qsTr("Select Your Gym Device") + ": " + displayText
                // Nothing to choose (Bluetooth off, also after devices were found; nothing found yet): no
                // box, the devices found before stay in rootItem.bluetoothDevices
                visible: !popupGymMode.bluetoothOff && popupGymMode.devices.length > 0
                width: parent.width
                // "Disabled" and "Wifi" of the settings list mean nothing here
                hidden: ["Disabled", "Wifi"]
                recognizedFirst: true
                displayText: popupGymMode.pickedDevice !== "" ? popupGymMode.pickedDevice : qsTr("Select a device")
                // The size of master; a text wider than the box (a long name, a bigger text, de at 170 %
                // was cut to "Wählen Sie ein Ge") is made smaller to fit, down to the size of the
                // window text. The field is a TextField: it has no elide and no fontSizeMode
                readonly property real fullPx: popupGymMode.modern ? window.ui.fontBody : window.fontPx(Qt.application.font.pixelSize + 8)
                readonly property real textRoom: contentItem ? contentItem.width - contentItem.leftPadding - contentItem.rightPadding : 0
                font.pixelSize: textRoom > 0 && gymModeFieldMetrics.advanceWidth > textRoom
                    ? Math.max(window.fontPx(window.appFontPx), Math.floor(fullPx * textRoom / gymModeFieldMetrics.advanceWidth))
                    : fullPx
                // Modern: the popup is surfaceHigh, the list one tone below it (as the RPE list)
                menuColor: window.ui.surface

                TextMetrics {
                    id: gymModeFieldMetrics
                    font.family: gymModeDeviceComboBox.font.family
                    font.weight: gymModeDeviceComboBox.font.weight
                    font.capitalization: gymModeDeviceComboBox.font.capitalization
                    font.pixelSize: gymModeDeviceComboBox.fullPx
                    text: gymModeDeviceComboBox.displayText
                }

                onActivated: {
                    // Enter with no row highlighted: nothing marked
                    if (index < 0)
                        return
                    var picked = currentValue
                    var selectedDevice = stripBluetoothDeviceName(picked)
                    console.log("gym mode: picked '" + picked + "' -> '" + selectedDevice + "'")
                    if (selectedDevice.length === 0)
                        return
                    popupGymMode.pickedDevice = selectedDevice
                }
            }

            Label {
                width: parent.width
                visible: !popupGymMode.bluetoothOff
                // while a search runs: the line above says "Searching for the device..." or the list
                // fills, so no text here; an empty Label keeps its one line, the buttons stay put
                text: popupGymMode.secondsLeft > 0 ? qsTranslate("homeform", "Next search in %1 s").arg(popupGymMode.secondsLeft) : ""
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                color: popupGymMode.modern ? window.ui.textMuted : Material.color(Material.Grey)
            }

            // Skip on the left, Next on the right: Next stays grey until a trainer is marked
            Item {
                width: parent.width
                height: gymModeNextButton.implicitHeight

                UiButton {
                    anchors.left: parent.left
                    text: qsTr("Skip")
                    cardSurface: true
                    onClicked: {
                        gymModePopupDismissed = true
                        popupGymMode.close()
                    }
                }

                UiButton {
                    id: gymModeNextButton
                    anchors.right: parent.right
                    highlighted: true
                    enabled: !popupGymMode.bluetoothOff && popupGymMode.pickedDevice !== ""
                    text: qsTranslate("Wizard", "Next")
                    onClicked: {
                        var device = popupGymMode.pickedDevice
                        popupGymMode.close()
                        rootItem.selectGymModeDevice(device)
                    }
                }
            }
        }
    }

    // The countdown of the window and the state of Bluetooth, on the tick of the home page status line
    // behind it: a timer of its own showed its number up to a second apart ("5 s" over "4 s")
    Connections {
        target: window
        function onBluetoothSearchPolled() {
            if (popupGymMode.visible)
                popupGymMode.pollState()
        }
    }

    UiInfoPopup {
        id: popupWhatsOnZwiftHelper
        // the address is only named: "not affiliated with ... website"
        links: false
         onClosed: {
             var page = window.openWebPage(stackView, "WebEngineTest.qml")
             drawer.close()
             if (!page)
                 return
             page.trainprogram_zwo_loaded.connect(trainprogram_zwo_loaded)
             page.trainprogram_zwo_loaded.connect(function(s) {
                 stackView.pop();
              });
         }
        text: qsTr("Browse the What's on Zwift workout library<br>and choose your workout. It will<br> be automatically loaded on QZ when you will<br>press the load button on the top!<br><br>QZ is not affiliated with Zwift<br>or https://whatsonzwift.com/ website.")
    }

    UiNotice {
        id: popupLoadSettings
        text: qsTr("Settings has been loaded correctly. Restart the app!")
    }

    UiNotice {
        id: popupSaveFile
        // Modern look: only the place of this phone's system, one line that wraps by itself
        text: !window.ui.modern ? qsTr("Saved! Check your private folder (Android)<br>or Files App (iOS)")
              : Qt.platform.os === "ios" ? qsTr("Saved! Look in the Files app.")
              : qsTr("Saved! Look in the app's private folder.")
    }

    UiInfoPopup {
        id: popupStravaConnected
         enabled: rootItem.generalPopupVisible
         onEnabledChanged: { if(rootItem.generalPopupVisible) popupStravaConnected.open() }
         onClosed: { rootItem.generalPopupVisible = false; }
        classicHeight: 120
        classicLabelWidth: 370
        classicLabelHeight: 120
        title: qsTr("Strava")
        text: qsTr("Your Strava account is now connected!<br><br>When you will save a FIT file it will<br>automatically uploaded to Strava!")
    }

    UiInfoPopup {
        id: popupPelotonConnected
         enabled: rootItem.pelotonPopupVisible
         onEnabledChanged: { if(rootItem.pelotonPopupVisible) popupPelotonConnected.open() }
         onClosed: { rootItem.pelotonPopupVisible = false; }
        classicHeight: 120
        classicLabelWidth: 370
        classicLabelHeight: 120
        title: qsTr("Peloton")
        text: qsTr("Your Peloton account is now connected!<br><br>Restart the app to apply this change!")
    }

    Timer {
        id: popupLicenseAutoClose
        interval: 120000; running: rootItem.licensePopupVisible; repeat: false
        onTriggered: popupLicense.close();
    }

    UiInfoPopup {
        id: popupLicense
         enabled: rootItem.licensePopupVisible
         onEnabledChanged: { if(rootItem.licensePopupVisible) popupLicense.open() }
         onClosed: { Qt.openUrlExternally("https://www.patreon.com/bePatron?u=45290147"); Qt.callLater(Qt.quit); }
        classicWidth: 580
        classicHeight: 230
        classicLabelWidth: 570
        classicLabelHeight: 220
        text: qsTr("Trial time expired!<br><br>Please join the QZ Patreon Membership to unlock the full license!<br>https://www.patreon.com/bePatron?u=45290147<br><br>Then add your patreon email in the email field in the general settings.<br>The App will now close.")
    }

    UiMessageDialog {
        id: popupRestartApp
        text: qsTr("Settings changed")
        informativeText: qsTr("In order to apply the changes you need to restart the app.\nDo you want to do it now?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: Qt.callLater(Qt.quit)
        onNoClicked: this.visible = false;
        visible: false
    }

    // In landscape the camera side keeps an empty margin as wide as the cutout. The first time
    // it happens (the cutout inset is wider than the system bar one), ask once whether to let
    // the content go under the cutout instead. The delay lets the rotation settle first.
    readonly property bool landscapeCutoutPromptDue: Qt.platform.os === "android" && AndroidStatusBar.apiLevel >= 31 &&
        (Screen.orientation === Qt.LandscapeOrientation || Screen.orientation === Qt.InvertedLandscapeOrientation) &&
        cutoutMarginSettings.android_landscape_cutout_margin && !cutoutPromptSettings.android_landscape_cutout_prompt_shown &&
        // the cutout safe inset also covers curved (waterfall) edges, which are not a camera
        (AndroidStatusBar.leftInset > Math.max(AndroidStatusBar.systemBarLeftInset, AndroidStatusBar.waterfallLeftInset) ||
         AndroidStatusBar.rightInset > Math.max(AndroidStatusBar.systemBarRightInset, AndroidStatusBar.waterfallRightInset))
    // The settings page keeps both cutout keys in its own copy, read when it opened, and its next
    // write would put back what it read: the question waits until that page is closed
    readonly property bool settingsPageInStack: stackView.depth > 1 &&
        stackView.find(function(item) { return typeof item.showSettingsSearch === "function" }) !== null

    Timer {
        interval: 5000
        running: window.landscapeCutoutPromptDue && !window.settingsPageInStack
        onTriggered: {
            // the margin may have been switched off on the settings page since this copy read it:
            // then take that value and do not ask (read back as a bool, or "false" from the file)
            var margin = cutoutMarginSettings.value("android_landscape_cutout_margin", true)
            if (margin === false || margin === "false") {
                cutoutMarginSettings.android_landscape_cutout_margin = false
                return
            }
            cutoutPromptSettings.android_landscape_cutout_prompt_shown = true
            popupLandscapeCutout.visible = true
        }
    }

    UiMessageDialog {
        id: popupLandscapeCutout
        text: qsTr("Camera Cutout")
        informativeText: qsTr("In landscape, QZ keeps a margin on the camera side so the camera hole does not cover the content.\nDo you want to use the full screen width instead?\n\nYou can change it later in Settings > General UI Options > Keep Content Clear of the Camera Cutout.")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: cutoutMarginSettings.android_landscape_cutout_margin = false
        onNoClicked: this.visible = false
        visible: false
    }

    // virtual gears on a Wahoo trainer change a value stored in the trainer: at the first connection
    // the trainer gets nothing until this is answered (homeform::wahooWheelQuestionPending)
    UiMessageDialog {
        id: popupWahooWheel
        text: qsTr("Wahoo Virtual Gears")
        informativeText: qsTr("To simulate virtual gears, QZ changes the wheel circumference stored in your trainer. This value may stay in the trainer after you close QZ and affect it in other apps.\n\nAllow QZ to change it?\n\nNo: QZ turns on Without Wheel Diameter Protocol (Settings > Bike Options > Wahoo Options), and virtual gears work through the grade. With Yes you can undo it later there: turn on that option and, with the trainer connected, tap Restore Default Setting to the Trainer.")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        // the modern card: the text names these buttons, so they are translated as in main.qml
        yesText: qsTr("Yes")
        noText: qsTr("No")
        onYesClicked: rootItem.wahooWheelAnswer(true)
        onNoClicked: rootItem.wahooWheelAnswer(false)
        // the back key closes it without an answer, and the trainer would wait until the next start
        onClosed: if (!answered) Qt.callLater(popupWahooWheel.open)
        visible: false
    }

    Connections {
        target: rootItem
        ignoreUnknownSignals: true
        function onWahooWheelQuestionRequested() {
            popupWahooWheel.open()
        }
    }

    // The Black screen tile: a black layer over QZ during a workout, so an OLED screen stays dark
    // while QZ stays in the foreground (the screen stays on as before). Its MouseArea covers the
    // whole window and takes every touch; the WebViews (the chart) are moved away meanwhile: they
    // are native views drawn over QML. Removed by a press and hold of 1.5 s (a tap or a drop of
    // sweat does nothing), by Android Back (onClosing) or Esc, by Stop and at the end of a train
    // program (homeform::blackScreenDismissRequested), and when a program asks for Lap (below).
    // A popup QZ opens later is drawn over it; a toast is not a popup and stays under it.
    // Not modal and without CloseOnEscape: either one blocks every Shortcut of this file while the
    // layer is shown (isBlockedByPopup, qquickshortcutcontext.cpp in Qt 5.15 and 6), and a remote
    // that acts as a keyboard must still stop the workout
    readonly property bool blackScreenShown: blackScreenLayer.opened
    // Android: the status and navigation bars are lit over the layer, so they go away with it
    onBlackScreenShownChanged: AndroidStatusBar.setSystemBarsHidden(blackScreenShown)
    // The scene can stop one pixel short of the edge of the window (the emulator at 1440 px: the
    // last column and the first row stayed light), and that edge is cleared with the colour of the
    // window - Material.backgroundColor, the binding of the Material ApplicationWindow (Qt 5.15 and
    // 6.8). Black while the layer is shown, the same binding otherwise
    color: blackScreenShown ? "black" : Material.backgroundColor
    // "Press Lap to continue" (a step of a train program that waits for Lap) is drawn in the
    // window, under the layer: the program would wait unseen, so the layer goes away
    onLapPromptVisibleChanged: {
        if (lapPromptVisible)
            blackScreenLayer.close()
    }
    Popup {
        id: blackScreenLayer
        parent: Overlay.overlay
        x: 0
        y: 0
        width: parent ? parent.width : 0
        height: parent ? parent.height : 0
        modal: false
        dim: false
        padding: 0
        closePolicy: Popup.NoAutoClose
        enter: Transition {}
        exit: Transition {}
        background: Rectangle { color: "black" }
        contentItem: MouseArea {
            pressAndHoldInterval: 1500
            onPressAndHold: blackScreenLayer.close()
            // a screen reader activates it with its own gesture (TalkBack: double tap) and reads it
            // as a button, so no hint about the press and hold
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Black screen")
            Accessible.onPressAction: blackScreenLayer.close()
        }
        // popupOverNativeViewsShown() takes modal popups only: the layer adds itself
        onAboutToShow: {
            if (window.popupsOverNativeViews.indexOf(blackScreenLayer) === -1)
                window.popupsOverNativeViews = window.popupsOverNativeViews.concat([blackScreenLayer])
        }
        onAboutToHide: window.popupOverNativeViewsHidden(this)
        Component.onDestruction: window.popupOverNativeViewsHidden(this)
    }
    // Esc on a desktop or a keyboard; an open modal popup or one with CloseOnEscape (a short notice
    // too) blocks it and closes first
    Shortcut {
        sequence: "Esc"
        enabled: blackScreenLayer.opened
        onActivated: blackScreenLayer.close()
    }

    Connections {
        target: rootItem
        ignoreUnknownSignals: true
        function onBlackScreenRequested() {
            blackScreenLayer.open()
        }
        function onBlackScreenDismissRequested() {
            blackScreenLayer.close()
        }
    }

    // a new workout history database was started (first start, reinstall, database removed):
    // the workouts of a previous install may still be in the QZ folder, hidden from the app
    UiMessageDialog {
        id: popupHistoryRecovery
        text: qsTr("Workout History")
        informativeText: qsTr("Workouts of a previous installation may still be in the QZ folder.\nDo you want to look for them?\n\nIn the next window, allow access to the QZ folder.")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: rootItem.importFitFolder()
        onNoClicked: this.visible = false
        visible: false
    }

    Connections {
        target: rootItem
        ignoreUnknownSignals: true
        function onHistoryRecoveryOfferRequested() {
            popupHistoryRecovery.visible = true
        }
        function onFolderRestoreOfferRequested() {
            popupFolderRestore.visible = true
        }
        function onChangeOfdevice() {
            window.equipmentConnected = rootItem.supportDeviceConnected()
        }
    }

    // Equipment connected, set by onChangeOfdevice above, for both looks: the header, the drawer
    // and the Bluetooth card of the modern look, the Bluetooth label and the status line of the
    // classic home page. Not rootItem.device: with no equipment its getter flips on every read to
    // blink the Bluetooth icon of the home page, and one more binding reading it would stop the blinking
    property bool equipmentConnected: false

    // after a reinstall the training programs, GPX routes, settings files and profiles of the
    // previous install are hidden in the QZ folder: with access to it QZ copies them back as its own
    UiMessageDialog {
        id: popupFolderRestore
        text: qsTr("Restore files")
        informativeText: qsTr("Training programs, GPX routes, settings files and profiles of a previous installation may still be in the QZ folder.\nDo you want to look for them?\n\nIn the next window, allow access to the QZ folder.")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: rootItem.restoreFolderFiles()
        onNoClicked: this.visible = false
        visible: false
    }

    // a device changed a setting on its own (auto-detection): the message says what QZ found and why it must restart
    UiMessageDialog {
        id: popupRestartAppDetected
        text: ""
        informativeText: qsTr("Restart now?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: Qt.callLater(Qt.quit)
        onNoClicked: this.visible = false;
        visible: false
    }

    // an FS- device that looks like a bike (fitshowtreadmill::serviceScanDone): ask before switching the driver
    UiMessageDialog {
        id: popupFitshowBikeQuestion
        text: qsTr("This FitShow device looks like a bike. Is it a bike?")
        informativeText: qsTr("Yes: QZ enables \"Fit Plus Bike\" and closes, open it again to connect to it as a bike.\nNo: QZ keeps it as a treadmill and won't ask again (a bike can still be set by hand: \"Fit Plus Bike\" in Fitplus Bike Options).")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.fitshowBikeAnswer(true); Qt.callLater(Qt.quit); }
        onNoClicked: { rootItem.fitshowBikeAnswer(false); this.visible = false; }
        visible: false
    }

    // an FS- device whose advertisement says it is a rower (fitshowtreadmill::serviceScanDone): ask before switching
    UiMessageDialog {
        id: popupFitshowRowerQuestion
        text: qsTr("This FitShow device looks like a rower. Is it a rower?")
        informativeText: qsTr("Yes: QZ enables \"FitShow Rower\" and closes, open it again to connect to it as a rower.\nNo: QZ keeps it as a treadmill and won't ask again (a rower can still be set by hand: \"FitShow Rower\" in Rower Options).")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.fitshowRowerAnswer(true); Qt.callLater(Qt.quit); }
        onNoClicked: { rootItem.fitshowRowerAnswer(false); this.visible = false; }
        visible: false
    }

    Connections {
        target: rootItem
        ignoreUnknownSignals: true
        function onRestartToApplyRequested(message) {
            // one question at a time: the restart is the same
            if (popupRestartAppDetected.visible) {
                toast.show(message, 0, "", true);
                return;
            }
            popupRestartAppDetected.text = message;
            popupRestartAppDetected.visible = true;
        }
        function onFitshowBikeQuestionRequested() { popupFitshowBikeQuestion.visible = true; }
        function onFitshowRowerQuestionRequested() { popupFitshowRowerQuestion.visible = true; }
    }

    UiMessageDialog {
        text: qsTr("Strava")
        informativeText: qsTr("Do you want to upload the workout to Strava?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: {strava_upload_file_prepare(); rootItem.stravaUploadRequested = false;}
        onNoClicked: {rootItem.stravaUploadRequested = false;}
        backAnswersNo: window.ui.modern
        visible: rootItem.stravaUploadRequested
    }

    UiMessageDialog {
        text: qsTr("Garmin Workout Planned")
        informativeText: qsTr("Workout found:\n") + rootItem.garminWorkoutPromptName +
                         (rootItem.garminWorkoutPromptDate.length > 0 ? qsTr("\nDate: ") + rootItem.garminWorkoutPromptDate : "") +
                         qsTr("\n\nDo you want to start it now?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.garmin_start_downloaded_workout(); }
        onNoClicked: { rootItem.garmin_dismiss_downloaded_workout_prompt(); }
        backAnswersNo: window.ui.modern
        visible: rootItem.garminWorkoutPromptRequested
    }

    UiMessageDialog {
        text: qsTr("Garmin FTP Update")
        informativeText: rootItem.garminFtpPromptMessage
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.garmin_accept_ftp_update(); }
        onNoClicked: { rootItem.garmin_dismiss_ftp_update(); }
        backAnswersNo: window.ui.modern
        visible: rootItem.garminFtpPromptRequested
    }

    UiMessageDialog {
        text: qsTr("Clipboard Workout")
        informativeText: qsTr("Workout found in clipboard:\n%1\n\nDo you want to open the workout preview?").arg(rootItem.clipboardWorkoutPromptName)
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: {
            var workoutUrl = rootItem.clipboard_workout_url()
            rootItem.clipboard_accept_workout_prompt()
            var page = CHARTJS
                    ? stackView.push("TrainingProgramsListJS.qml", { initialWorkoutUrl: workoutUrl })
                    : stackView.push("TrainingProgramsList.qml", { initialWorkoutUrl: workoutUrl })
            page.trainprogram_open_clicked.connect(trainprogram_open_clicked)
            page.trainprogram_open_other_folder.connect(trainprogram_open_other_folder)
            page.trainprogram_preview.connect(trainprogram_preview)
            if (page.trainprogram_autostart_requested) {
                page.trainprogram_autostart_requested.connect(trainprogram_autostart_requested)
            }
            page.trainprogram_open_clicked.connect(function(url) {
                stackView.pop();
            });
        }
        onNoClicked: { rootItem.clipboard_dismiss_workout_prompt(); }
        backAnswersNo: window.ui.modern
        visible: rootItem.clipboardWorkoutPromptRequested
    }

    UiMessageDialog {
        text: qsTr("Clipboard Workout")
        informativeText: qsTr("The clipboard workout has ended.\n\nDo you want to delete the file?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: rootItem.clipboard_delete_finished_workout()
        onNoClicked: rootItem.clipboard_keep_finished_workout()
        backAnswersNo: window.ui.modern
        visible: rootItem.clipboardWorkoutDeletePromptRequested && !window.workoutRatingPending
    }

    UiMessageDialog {
        text: qsTr("Echelon Unlock")
        informativeText: qsTr("The bike has been unlocked and cadence is flowing.\n\nDo you want to switch to the classic Bluetooth bridge for this session?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.echelon_switch_to_classic_bridge(); }
        onNoClicked: { rootItem.echelon_dismiss_bridge_switch_prompt(); }
        backAnswersNo: window.ui.modern
        visible: rootItem.echelonBridgeSwitchPromptRequested
    }

    Popup {
        id: echelonEnablePopup
        parent: Overlay.overlay
        modal: true
        focus: true
        closePolicy: Popup.NoAutoClose
        width: Math.min(window.width - 40, 460)
        height: Math.min(window.height - 60, 420)
        x: Math.round((parent.width - width) / 2)
        y: Math.round((parent.height - height) / 2)
        // Modern look: the card below (echelonEnableDialog)
        visible: rootItem.echelonEnablePromptRequested && !window.ui.modern
        onAboutToShow: window.popupOverNativeViewsShown(this)
        onAboutToHide: window.popupOverNativeViewsHidden(this)
        Component.onDestruction: window.popupOverNativeViewsHidden(this)

        background: Rectangle {
            radius: 8
            color: Material.background
            border.color: Material.accent
            border.width: 1
        }

        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Label {
                id: echelonEnableTitle
                width: parent.width
                text: qsTr("Echelon Locked Bike")
                font.bold: true
                font.pixelSize: window.fontPx(20)
                wrapMode: Text.WordWrap
            }

            ScrollView {
                width: parent.width
                // 52 is a one-line title: a bigger one pushed the buttons out of the popup
                height: window.textScale !== 1
                    ? parent.height - buttonsRow.height - echelonEnableTitle.height - 2 * parent.spacing
                    : parent.height - buttonsRow.height - 52
                clip: true

                TextArea {
                    width: echelonEnablePopup.width - 56
                    readOnly: true
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    text:
                        qsTr("Your bike is locked by Echelon, but QZ can unlock it.\n\n") +
                        qsTr("Enable Virtual Echelon in the experimental settings and restart qz, then open the official Echelon app on a separate device and connect to the bike once.\n\n") +
                        qsTr("After initialization, return to QZ and everything will work normally.\n\n") +
                        qsTr("You have to repeat this for each session, would you like to enable the Virtual Echelon setting now for this?")
                }
            }

            Row {
                id: buttonsRow
                width: parent.width
                spacing: 12
                layoutDirection: Qt.RightToLeft

                Button {
                    text: qsTr("Yes")
                    // VoiceOver: Qt 5.15 does nothing for a double tap on a Button without it
                    Accessible.onPressAction: clicked()
                    onClicked: rootItem.echelon_enable_virtual_bridge()
                }

                Button {
                    text: qsTr("No")
                    Accessible.onPressAction: clicked()
                    onClicked: rootItem.echelon_dismiss_enable_prompt()
                }
            }
        }
    }

    Popup {
        id: androidNotificationPopup
        parent: Overlay.overlay
        modal: true
        focus: true
        closePolicy: Popup.NoAutoClose
        width: Math.min(window.width - 40, 460)
        height: Math.min(window.height - 60, 380)
        x: Math.round((parent.width - width) / 2)
        y: Math.round((parent.height - height) / 2)
        visible: rootItem.androidNotificationPromptRequested && !window.ui.modern
        onAboutToShow: window.popupOverNativeViewsShown(this)
        onAboutToHide: window.popupOverNativeViewsHidden(this)
        Component.onDestruction: window.popupOverNativeViewsHidden(this)

        background: Rectangle {
            radius: 8
            color: Material.background
            border.color: Material.accent
            border.width: 1
        }

        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Label {
                id: androidNotificationTitle
                width: parent.width
                text: qsTr("Connection lost in the background")
                font.bold: true
                font.pixelSize: window.fontPx(20)
                wrapMode: Text.WordWrap
            }

            ScrollView {
                width: parent.width
                // 52 is a one-line title: a bigger one pushed the buttons out of the popup
                height: window.textScale !== 1
                    ? parent.height - androidNotificationButtons.height - androidNotificationTitle.height - 2 * parent.spacing
                    : parent.height - androidNotificationButtons.height - 52
                clip: true

                TextArea {
                    width: androidNotificationPopup.width - 56
                    readOnly: true
                    wrapMode: TextEdit.Wrap
                    text:
                        qsTr("Android cut QZ's network while it was in the background, so the app connected to QZ over Wi-Fi (Zwift, for example) lost it.\n\n") +
                        qsTr("The Android notification keeps QZ running in the background. Enable it now? The workout keeps going, no restart needed.")
                }
            }

            // Flow, not Row: three buttons don't fit one row on a phone once translated
            Flow {
                id: androidNotificationButtons
                width: parent.width
                spacing: 12
                layoutDirection: Qt.RightToLeft

                Button {
                    text: qsTr("Enable")
                    onClicked: rootItem.android_notification_prompt_enable()
                }

                Button {
                    text: qsTr("Not now")
                    onClicked: rootItem.android_notification_prompt_dismiss(false)
                }

                Button {
                    text: qsTr("Don't ask again")
                    onClicked: rootItem.android_notification_prompt_dismiss(true)
                }
            }
        }
    }

    // Modern look of androidNotificationPopup. Yes = enable, No = never ask again, Cancel = not now;
    // back answers nothing, so it counts as "not now" too
    UiMessageDialog {
        id: androidNotificationDialog
        text: qsTr("Connection lost in the background")
        informativeText:
            qsTr("Android cut QZ's network while it was in the background, so the app connected to QZ over Wi-Fi (Zwift, for example) lost it.\n\n") +
            qsTr("The Android notification keeps QZ running in the background. Enable it now? The workout keeps going, no restart needed.")
        buttons: (MessageDialog.Yes | MessageDialog.No | MessageDialog.Cancel)
        yesText: qsTr("Enable")
        noText: qsTr("Don't ask again")
        cancelText: qsTr("Not now")
        onYesClicked: rootItem.android_notification_prompt_enable()
        onNoClicked: rootItem.android_notification_prompt_dismiss(true)
        onCancelClicked: rootItem.android_notification_prompt_dismiss(false)
        onClosed: if (!answered) rootItem.android_notification_prompt_dismiss(false)
        visible: window.ui.modern && rootItem.androidNotificationPromptRequested
    }

    // Modern look of echelonEnablePopup: the card of the other questions, the same texts.
    // Classic look keeps the popup above (here the native dialog would replace it).
    UiMessageDialog {
        id: echelonEnableDialog
        text: qsTr("Echelon Locked Bike")
        informativeText:
            qsTr("Your bike is locked by Echelon, but QZ can unlock it.\n\n") +
            qsTr("Enable Virtual Echelon in the experimental settings and restart qz, then open the official Echelon app on a separate device and connect to the bike once.\n\n") +
            qsTr("After initialization, return to QZ and everything will work normally.\n\n") +
            qsTr("You have to repeat this for each session, would you like to enable the Virtual Echelon setting now for this?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: rootItem.echelon_enable_virtual_bridge()
        onNoClicked: rootItem.echelon_dismiss_enable_prompt()
        backAnswersNo: true
        visible: window.ui.modern && rootItem.echelonEnablePromptRequested
    }

    UiMessageDialog {
        id: stravaLogoutConfirm
        text: qsTr("Strava")
        informativeText: qsTr("You are already connected to Strava. Do you want to log out?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.strava_logout(); }
        onNoClicked: this.visible = false
        visible: false
    }

    UiMessageDialog {
        id: pelotonLogoutConfirm
        text: qsTr("Peloton")
        informativeText: qsTr("You are already connected to Peloton. Do you want to log out?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.peloton_logout(); }
        onNoClicked: this.visible = false
        visible: false
    }

    UiMessageDialog {
        id: intervalsICULogoutConfirm
        text: qsTr("Intervals.icu")
        informativeText: qsTr("You are already connected to Intervals.icu. Do you want to log out?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: { rootItem.intervalsicu_logout(); }
        onNoClicked: this.visible = false
        visible: false
    }

    header: ToolBar {
        contentHeight: toolButton.implicitHeight
        Material.primary: window.ui.modern ? window.ui.bg : settings.theme_status_bar_background_color
        Material.elevation: window.ui.modern ? 0 : 4
        id: headerToolbar
        // Opacity, not visible: some pages set headerToolbar.visible themselves
        opacity: window.rootReady ? 1 : 0
        property bool settingsPageActive: stackView.currentItem && typeof stackView.currentItem.showSettingsSearch === "function"
        // The map, video and chart items: on the home page only, and not in the edit mode of the
        // tiles of the modern look (Done only)
        readonly property bool workoutButtonsShown: stackView.depth === 1 && !(window.ui.modern && window.lockTiles)
        // The "⋮" menu at the right edge holds what were buttons of the bar: the floating window,
        // the chart, the map, the video and the tile lock. The items are on the home page only, in
        // both looks (the classic buttons were on most pages): a page with a WebView (charts, map, workout preview,
        // editor) is a native Android view drawn over the QML scene, and a menu opened under the
        // bar would be hidden behind it (ChartFooterInnerJS hides its WebView for the drawer for
        // the same reason). Elsewhere chart, map, video and the lock toggled what is under the
        // home page, out of sight
        readonly property bool floatingShown: OS_VERSION === "Android" ? stackView.depth === 1
            : OS_VERSION === "iOS" && window.rootReady && stackView.depth === 1 && rootItem.floatingMetricsSupported()
        readonly property bool chartShown: rootItem.chartIconVisible && workoutButtonsShown && !toolButtonSaveSettings.visible
        readonly property bool mapsShown: rootItem.mapsVisible && workoutButtonsShown && !toolButtonSaveSettings.visible
        readonly property bool videoShown: rootItem.videoIconVisible && workoutButtonsShown && !toolButtonSaveSettings.visible
        // Modern look: the tiles are on the home page only, so is their lock; while the equipment
        // is being searched (rootItem.labelHelp) there are no tiles yet. In their edit mode Done
        // (toolButtonLockTiles) is the only button of the bar, the menu goes with the rest
        readonly property bool lockShown: window.ui.modern
            ? stackView.depth === 1 && typeof rootItem !== "undefined" && !rootItem.labelHelp && !window.lockTiles
            : stackView.depth === 1
        readonly property bool moreShown: (floatingShown || chartShown || mapsShown || videoShown || lockShown)
                                          && !(window.ui.modern && window.lockTiles)

        function toggleFloating() {
            if (OS_VERSION === "iOS") {
                console.log("Floating metrics: toolbar activated")
                rootItem.toggleFloatingMetrics();
            }
            else { console.log("floating!"); floatingOpen(); }
        }
        function loadMaps() {
            if(rootItem.mapPositionValid) {
                console.log("coordinate is valid for map");
                if(googleMapUI.status === Loader.Ready)
                    stackView.push(googleMapUI.item);
                else if(googleMapUI.status === Loader.Error)
                    stackView.push("WebViewMissing.qml");
                else
                    googleMapUI.active = true;

            } else {
                console.log("coordinate is NOT valid for map");
                toast.show(qsTr("To see the map, connect your equipment and open a GPX route."))
            }
        }
        function loadVideo() {
            if(rootItem.currentCoordinateValid || rootItem.trainProgramLoadedWithVideo) {
                console.log("coordinate is valid for map");
                //stackView.push("videoPlayback.qml");
                rootItem.videoVisible = !rootItem.videoVisible
            } else {
                console.log("coordinate is NOT valid for map");
            }
        }
        function toggleLockTiles() {
            window.lockTiles = !window.lockTiles
            console.log("lock tiles toggled " + window.lockTiles)
            // Modern look: the edit mode explains itself (the Done button, the size row)
            if (!window.ui.modern) {
                popuplockTiles.open()
                popuplockTilesAutoClose.running = true
            }
        }
        function moreAction(key) {
            if (key === "floating") toggleFloating()
            else if (key === "chart") rootItem.chartFooterVisible = !rootItem.chartFooterVisible
            else if (key === "maps") loadMaps()
            else if (key === "video") loadVideo()
            else if (key === "lock") toggleLockTiles()
        }
        // Chart and Map create a native WebView, Video opens the same footer with a MediaPlayer.
        // Creating the chart held the UI thread for a second or two on the emulator, and the menu
        // stayed on the screen (half faded in the modern look) for that time. These three run
        // when the menu is gone (moreMenuClosed() from onClosed of both menus); the
        // floating window and the lock run at once. A menu already closed runs the action at once
        property string morePending: ""
        function moreChosen(key, menu) {
            if ((key === "chart" || key === "maps" || key === "video") && menu.visible)
                morePending = key
            else
                moreAction(key)
        }
        function moreMenuClosed() {
            var key = morePending
            morePending = ""
            if (key !== "")
                moreAction(key)
        }
        // The items of the menu as it opens, in this order. toggle: the item turns a view on or
        // off; active: that view is on now (drawn in the accent, as the chosen item of a list);
        // icon: the UiIcon of the item in the modern menu (as the old buttons of the bar; Edit
        // tiles - edit_note, for its label, where the lock button had lock / lock_open)
        function moreItems() {
            var list = []
            if (floatingShown)
                list.push({ key: "floating", label: OS_VERSION === "iOS" ? qsTr("Floating Metrics (Picture in Picture)") : qsTr("Floating window"), toggle: OS_VERSION === "Android", active: window.rootReady && rootItem.floatingWindowOpen, icon: "picture_in_picture_alt" })
            if (chartShown)
                list.push({ key: "chart", label: qsTr("Chart"), toggle: true, active: rootItem.chartFooterVisible, icon: "show_chart" })
            if (mapsShown)
                list.push({ key: "maps", label: qsTr("Map"), toggle: false, active: false, icon: "map" })
            if (videoShown)
                list.push({ key: "video", label: qsTr("Video"), toggle: true, active: rootItem.videoVisible, icon: "videocam" })
            if (lockShown)
                list.push({ key: "lock", label: qsTr("Edit tiles"), toggle: true, active: window.lockTiles, icon: "edit_note" })
            return list
        }
        // Modern look: load and save belong to the settings page itself. The pages opened from
        // it (the settings files of the load button among them) kept both, and load could open
        // the list again and again. The profiles page has its own buttons and none of these.
        // The classic look sets them where it always did
        onSettingsPageActiveChanged: {
            if (window.ui.modern) {
                var keep = settingsPageActive
                toolButtonLoadSettings.visible = keep
                toolButtonSaveSettings.visible = keep
            }
        }
        // The toolbar hangs over the pages: in the window layout it is only as tall as the status
        // bar inset, and the page stack below leaves room for the rest of it (stackView
        // anchors.topMargin), so every page sits where it did. The tile grid in Home.qml reaches
        // up under it and slides it away with the scroll (Material "scroll|enterAlways"): barShift
        // is how much of it has gone up under the status bar. The page never changes size, so the
        // tiles do not move under the finger
        property real barShift: 0
        // A chart spread over the page shown (ChartJsTest, PreviewChart: chartFullscreen): the toolbar
        // is gone and the page takes its room as well. Bound to the current page, so a page left with
        // a spread chart (or a message of it coming late) does not fold the toolbar of the next one
        readonly property bool folded: !!(stackView.currentItem && stackView.currentItem.chartFullscreen === true)
        // Moving the tiles keeps it shown: the lock button is on the toolbar. So does any other page
        // (the tile grid can still be gliding or snapping under it when one is opened); back on the
        // home page it is where the scroll left it, not over the Start/Stop row
        readonly property real barHidden: folded ? contentHeight
                                          : window.lockTiles || stackView.depth > 1 ? 0 : Math.max(0, Math.min(barShift, contentHeight))
        // Set, not derived from the style, which counts the height of the background (48) as well
        implicitHeight: getTopPadding()
        // The content keeps its height and slides up with the bar
        topPadding: getTopPadding() - barHidden
        bottomPadding: barHidden - contentHeight
        // The background, as tall as the status bar inset and the bar, slides up with it. Negative
        // insets let it reach past the header: a background.height binding loses to the control's
        // own resizing at an inset of 0
        topInset: -barHidden
        bottomInset: barHidden - contentHeight
        // The buttons fade out as the bar goes and are hidden once it is gone, from TalkBack as
        // well; the background goes then too. Folded for a chart it stays under the status bar,
        // in the colour of the bar. Android, modern look: it stays as well – the status bar is
        // transparent there (applySystemBars), and the tiles would slide under its icons
        contentItem.opacity: 1 - barHidden / contentHeight
        contentItem.visible: barHidden < contentHeight
        background.visible: folded || barHidden < contentHeight
                            || (window.ui.modern && Qt.platform.os === "android")

        // The bar takes the touches on it, as a toolbar the height of its content did: drawn
        // past the height of the header, it would let a tap on the title reach the tiles below
        MouseArea {
            anchors.fill: parent
            z: -1
        }
        // Clear of the side system bar and the cutout held sideways, as the page stack: with
        // button navigation the bar on the right covered the rightmost button
        leftPadding: getLeftPadding()
        rightPadding: getRightPadding()

        function activateMainNavigationButton() {
            if (stackView.depth > 1) {
                // Modern look: the arrow goes back one step inside the page as the back
                // gesture does (settings search results, wizard, workout preview), so
                // those pages need no back button of their own. Classic look: only back to
                // the settings search results, the other pages keep their own back buttons
                navigateBack(window.ui.modern || !!(stackView.currentItem && stackView.currentItem.searchReturn))
            } else {
                drawer.open()
            }
        }

        ToolButton {
            id: toolButton
            icon.source: window.ui.modern ? "" : "icons/icons/icon.png"
            text: window.ui.modern ? "" : (stackView.depth > 1 ? "◄" : "◄")
            UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: stackView.depth > 1 ? "arrow_back" : "menu"; color: window.ui.textMain; visible: window.ui.modern }
            // The header is as tall as this button. On iOS the app font already carries the system
            // text size (53 px at the largest one), so the arrow is scaled from the body size, as
            // the rest of the text, and keeps the same cap
            font.pixelSize: window.iosTextSize ? window.fontPx(Math.round(window.iosBodyPx * 1.6)) : Qt.application.font.pixelSize * 1.6
            Accessible.role: Accessible.Button
            Accessible.name: stackView.depth > 1 ? qsTr("Back") : qsTr("Main menu")
            Accessible.description: stackView.depth > 1 ? qsTr("Return to the previous screen") : qsTr("Open the main navigation menu")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: headerToolbar.activateMainNavigationButton()
            onClicked: headerToolbar.activateMainNavigationButton()
        }

        UiNotice {
            id: popupAutoResistance
            text: rootItem.autoResistance ? qsTr("Auto Resistance enabled") : qsTr("Auto Resistance disabled")
        }

        Timer {
            id: popupAutoResistanceAutoClose
            interval: 2000; running: false; repeat: false
            onTriggered: popupAutoResistance.close();
        }

        UiNotice {
            id: popuplockTiles
            text: window.lockTiles ? qsTr("You can move the tiles!") : qsTr("The tiles are locked now")
        }

        Timer {
            id: popuplockTilesAutoClose
            interval: 2000; running: false; repeat: false
            onTriggered: popuplockTiles.close();
        }

        function activateLoadSettingsButton() {
            stackView.push("SettingsList.qml")
            stackView.currentItem.loadSettings.connect(loadSettings)
            stackView.currentItem.loadSettings.connect(function(url) {
                stackView.pop();
                if (stackView.depth > 1) {
                    stackView.pop()
                }
                // Modern: the restart asked right away (Yes/No) rather than a notice
                // at the bottom that only says to do it
                if (window.ui.modern)
                    popupRestartApp.visible = true;
                else
                    popupLoadSettings.open();
             });
            drawer.close()
        }

        ToolButton {
            id: toolButtonLoadSettings
            icon.source: window.ui.modern ? "" : "icons/icons/tray-arrow-up.png"
            UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: "upload_file"; color: window.ui.textMain; visible: window.ui.modern }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Load settings")
            Accessible.description: qsTr("Open the saved settings list")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: headerToolbar.activateLoadSettingsButton()
            onClicked: headerToolbar.activateLoadSettingsButton()
            anchors.right: toolButtonSaveSettings.left
            anchors.verticalCenter: parent.verticalCenter
            visible: false
        }

        function activateSaveSettingsButton() {
            saveSettings("settings");
            popupSaveFile.open()
        }

        ToolButton {
            id: toolButtonSettingsSearch
            Accessible.name: qsTr("Search settings")
            // A drawn magnifier instead of the emoji: the emoji is blank on devices without a
            // glyph for it. Painted once, again only when the colour changes
            Canvas {
                id: settingsSearchIcon
                property color color: toolButtonSettingsSearch.Material.foreground
                visible: !window.ui.modern
                anchors.centerIn: parent
                // Drawn at the pixel density of the screen and scaled down, so it stays sharp
                width: 24 * Screen.devicePixelRatio
                height: 24 * Screen.devicePixelRatio
                scale: 1 / Screen.devicePixelRatio
                onColorChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    // Material Symbols "search", viewBox 0 -960 960 960
                    ctx.scale(width / 960, height / 960)
                    ctx.translate(0, 960)
                    ctx.path = "M380-320q-109 0-184.5-75.5T120-580q0-109 75.5-184.5T380-840q109 0 184.5 75.5T640-580q0 44-14 83t-38 69l224 224q11 11 11 28t-11 28q-11 11-28 11t-28-11L532-372q-30 24-69 38t-83 14Zm0-80q75 0 127.5-52.5T560-580q0-75-52.5-127.5T380-760q-75 0-127.5 52.5T200-580q0 75 52.5 127.5T380-400Z"
                    ctx.fillStyle = color
                    ctx.fill()
                }
            }
            UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: "search"; color: window.ui.textMain; visible: window.ui.modern }
            Accessible.role: Accessible.Button
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: clicked()
            onClicked: {
                if (headerToolbar.settingsPageActive)
                    stackView.currentItem.showSettingsSearch()
            }
            anchors.right: toolButtonLoadSettings.left
            anchors.verticalCenter: parent.verticalCenter
            // Modern look: the settings keep their search field on the page itself; the button
            // shows once that field has scrolled off the top and brings it back. It fades and
            // grows in, and out the same way, instead of popping up under the finger
            readonly property bool shown: headerToolbar.settingsPageActive &&
                (!window.ui.modern || stackView.currentItem.searchBarScrolledAway === true)
            // Fading out only on the settings: leaving them it goes at once, not over the next page
            visible: shown || (opacity > 0 && headerToolbar.settingsPageActive)
            enabled: shown
            opacity: shown ? 1 : 0
            scale: shown ? 1 : 0.6
            Behavior on opacity { enabled: window.ui.modern; NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            Behavior on scale { enabled: window.ui.modern; NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Search settings")
        }

        ToolButton {
            id: toolButtonSaveSettings
            icon.source: window.ui.modern ? "" : "icons/icons/tray-arrow-down.png"
            UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: "save"; color: window.ui.textMain; visible: window.ui.modern }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Save settings")
            Accessible.description: qsTr("Save the current settings profile")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: headerToolbar.activateSaveSettingsButton()
            onClicked: headerToolbar.activateSaveSettingsButton()
            anchors.right: toolButtonAutoResistance.left/*toolClassifica.left*/
            anchors.verticalCenter: parent.verticalCenter
            visible: false
        }

        /*ToolButton {
            id: toolClassifica
            icon.source: "icons/icons/chart.png"
            onClicked: {  if(settings.classifica_enable) window.openWebPage(stackView, "Classifica.qml"); else popupClassificaHelper.open(); }
            anchors.right: toolButtonAutoResistance.left
        }*/

        // Share the workout file of the page (PreviewChart.qml opened from the workout history)
        ToolButton {
            id: toolButtonShareFit
            readonly property string filePath: stackView.currentItem && stackView.currentItem.fitFilePath ? stackView.currentItem.fitFilePath : ""
            Accessible.name: qsTr("Share FIT file")
            Accessible.role: Accessible.Button
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: rootItem.shareWorkoutFile(filePath)
            // drawn as the search button: no image file, sharp at any density. The icon font of the
            // modern look has no share glyph: the same drawing there, in the colour of its icons
            Canvas {
                property color color: window.ui.modern ? window.ui.textMain : toolButtonShareFit.Material.foreground
                anchors.centerIn: parent
                width: 24 * Screen.devicePixelRatio
                height: 24 * Screen.devicePixelRatio
                scale: 1 / Screen.devicePixelRatio
                onColorChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    // three dots joined by two lines, on a 24 x 24 grid
                    ctx.scale(width / 24, height / 24)
                    ctx.strokeStyle = color
                    ctx.fillStyle = color
                    ctx.lineWidth = 1.6
                    ctx.beginPath()
                    ctx.moveTo(18, 5)
                    ctx.lineTo(6, 12)
                    ctx.lineTo(18, 19)
                    ctx.stroke()
                    var dots = [[18, 5], [6, 12], [18, 19]]
                    for (var i = 0; i < dots.length; i++) {
                        ctx.beginPath()
                        ctx.arc(dots[i][0], dots[i][1], 3, 0, 2 * Math.PI)
                        ctx.fill()
                    }
                }
            }
            onClicked: rootItem.shareWorkoutFile(filePath)
            // left of the chain Done - auto resistance - "⋮" (each 0 wide when hidden)
            anchors.right: toolButtonLockTiles.left
            anchors.verticalCenter: parent.verticalCenter
            visible: filePath !== ""
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Share FIT file")
        }

        ToolButton {
            id: toolButtonLockTiles
            // Modern look, edit mode of the home page: a small filled "Done" button (Material 3, 32
            // high), the only one on the right, so the way out is in sight. The tiles are unlocked
            // from the "⋮" menu ("Edit tiles"), in the classic look locked there again as well
            readonly property bool editDone: window.ui.modern && window.lockTiles
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Done")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: headerToolbar.toggleLockTiles()
            // the ripple circle of the tool button does not fit the pill: the pill shows the press
            Binding { target: toolButtonLockTiles.background; property: "visible"; value: !toolButtonLockTiles.editDone }
            Rectangle {
                id: lockDonePill
                visible: toolButtonLockTiles.editDone
                anchors.verticalCenter: parent.verticalCenter
                // 12 + icon 18 + 8 + text + 16, as the small button of Material 3; it grows with
                // the text size, the bar stays 48
                width: 12 + 18 + 8 + lockDoneText.implicitWidth + 16
                height: Math.max(32, lockDoneText.implicitHeight + 6)
                radius: height / 2
                color: toolButtonLockTiles.down ? Qt.tint(window.ui.accent, window.ui.alpha(window.ui.accentInk, 0.10)) : window.ui.accent
                UiIcon {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    height: 18
                    name: "check"
                    color: window.ui.accentInk
                }
                Text {
                    id: lockDoneText
                    x: 12 + 18 + 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Done")
                    color: window.ui.accentInk
                    font: Qt.font({ family: headerToolbar.font.family, pixelSize: window.ui.fontLabelLarge, weight: Font.Medium,
                                    hintingPreference: headerToolbar.font.hintingPreference })
                    Accessible.ignored: true
                }
            }
            // also Android back in the edit mode (onClosing)
            onClicked: headerToolbar.toggleLockTiles()
            anchors.right: toolButtonAutoResistance.left
            anchors.verticalCenter: parent.verticalCenter
            // As the edit mode began on the home page: on the home page only, not while the
            // equipment is being searched
            visible: editDone && stackView.depth === 1 && typeof rootItem !== "undefined" && !rootItem.labelHelp
            // the pill and 12 to the screen edge; hidden, no gap
            width: visible ? lockDonePill.width + 12 : 0
        }

        function activateAutoResistanceButton() {
            rootItem.autoResistance = !rootItem.autoResistance;
            console.log("auto resistance toggled " + rootItem.autoResistance);
            popupAutoResistance.open();
            popupAutoResistanceAutoClose.running = true;
        }

        ToolButton {
            id: toolButtonAutoResistance
            icon.source: window.ui.modern ? "" : ( rootItem.autoResistance ? "icons/icons/resistance.png" : "icons/icons/pause.png")
            UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: (window.ui.modern && rootItem.autoResistance ? "motion_mode" : "pause_circle"); color: window.ui.textMain; visible: window.ui.modern }
            Accessible.role: Accessible.Button
            Accessible.name: rootItem.autoResistance ? qsTr("Disable auto resistance") : qsTr("Enable auto resistance")
            Accessible.description: qsTr("Toggle automatic resistance control")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: headerToolbar.activateAutoResistanceButton()
            onClicked: headerToolbar.activateAutoResistanceButton()
            anchors.right: toolButtonMore.left
            anchors.verticalCenter: parent.verticalCenter
            // Modern look: a workout control, on the home page only and while the equipment is
            // connected (before that there is no resistance to follow)
            // Not in the edit mode of the home page: Done is the only button there
            visible: window.ui.modern ? stackView.depth === 1 && typeof rootItem !== "undefined" && !rootItem.labelHelp && window.equipmentConnected
                                        && !window.lockTiles
                                      : !headerToolbar.settingsPageActive
            width: visible ? implicitWidth : 0
        }

        // "⋮": the menu of the floating window, chart, map, video and tile lock (headerToolbar.moreItems)
        ToolButton {
            id: toolButtonMore
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("More options")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: clicked()
            // Three dots of 4 every 6, as the Material "more_vert" icon: drawn, the icon font of the
            // modern look has no such glyph and "⋮" is blank on devices without one
            Column {
                anchors.centerIn: parent
                spacing: 2
                Repeater {
                    model: 3
                    Rectangle {
                        width: 4
                        height: 4
                        radius: 2
                        color: window.ui.modern ? window.ui.textMain : toolButtonMore.Material.foreground
                    }
                }
            }
            onClicked: {
                if (window.ui.modern)
                    moreMenuModern.openUnder(toolButtonMore)
                else
                    moreMenuClassic.openUnder(toolButtonMore)
            }
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: headerToolbar.moreShown
            width: visible ? implicitWidth : 0
        }

        // Modern look, map page (GoogleMap.qml): 2D or 3D map without a trip to the settings. Two
        // segments of 48 dp, 32 dp tall, the chosen one filled with the tone of the accent. Its text
        // names it for the screen reader, checked tells which one is on
        Row {
            id: mapsTypeSwitch
            readonly property var mapPage: stackView.currentItem && typeof stackView.currentItem.setMapsType === "function"
                                           ? stackView.currentItem : null
            visible: window.ui.modern && mapPage !== null
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            Repeater {
                model: ["2D", "3D"]
                AbstractButton {
                    id: mapsTypeSegment
                    text: modelData
                    checkable: true
                    checked: mapsTypeSwitch.mapPage !== null && mapsTypeSwitch.mapPage.mapsType === modelData
                    Accessible.ignored: window.modalOpen
                    Accessible.onPressAction: clicked()
                    width: 48
                    height: 48
                    font: Qt.font({ family: headerToolbar.font.family, pixelSize: window.ui.fontPx(14),
                                    weight: checked ? Font.DemiBold : Font.Medium,
                                    hintingPreference: headerToolbar.font.hintingPreference })
                    // A tap on the chosen one keeps it; the other one switches the page, which then
                    // tells the new type back through checked
                    onClicked: {
                        if (mapsTypeSwitch.mapPage)
                            mapsTypeSwitch.mapPage.setMapsType(modelData)
                        checked = Qt.binding(function() {
                            return mapsTypeSwitch.mapPage !== null && mapsTypeSwitch.mapPage.mapsType === modelData
                        })
                    }
                    background: Item {
                        // The pill as one outline: each half is a rounded rectangle twice its width,
                        // clipped to its own half, so only the outer corners are round
                        Item {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            height: 32
                            clip: true
                            Rectangle {
                                x: index === 0 ? 0 : -parent.width
                                width: 2 * parent.width
                                height: parent.height
                                radius: height / 2
                                color: mapsTypeSegment.checked ? Qt.tint(window.ui.surface, window.ui.alpha(window.ui.accent, 0.16))
                                                               : "transparent"
                                border.width: 1
                                border.color: window.ui.outline
                            }
                        }
                        // the line between the two halves
                        Rectangle {
                            visible: index === 1
                            anchors.verticalCenter: parent.verticalCenter
                            width: 1
                            height: 32
                            color: window.ui.outline
                        }
                    }
                    contentItem: Text {
                        text: mapsTypeSegment.text
                        font: mapsTypeSegment.font
                        color: window.ui.textMain
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        // The font of the title, as the Label it was had it. A Label keeps only the fields set in the font
        // given to it and takes the rest from the Label font of the style (qquicklabel.cpp,
        // inheritFont); a Text takes the whole font, and the classic title took the button font of the
        // Material bar - "QZ FITNESS" in capitals. Never shown
        Label {
            id: toolbarTitleFont
            visible: false
            Accessible.ignored: true
            // Modern look only: the classic title keeps the font of the bar, as it inherited it. A
            // plain binding to the bar font: not Binding (its restored value was the size at
            // start-up, the scaled one after a text size), not Qt.font({}) (a default font with a
            // size of its own, not an inherited one). Modern: its own font in mixed case - built
            // from the bar font, the title came out in capitals on iOS
            font: window.ui.modern ? Qt.font({ family: headerToolbar.font.family, pixelSize: window.ui.fontTitleSmall,
                                               weight: Font.DemiBold, capitalization: Font.MixedCase,
                                               hintingPreference: headerToolbar.font.hintingPreference })
                                   : headerToolbar.font
        }

        // Text, not Label: in Qt 5.15 a Label sets the role StaticText over Accessible.role once
        // accessibility is on (qquicklabel.cpp, QTBUG-110114, fixed in Qt 6.5.1), so VoiceOver never said
        // "Heading". The font is the one of a Label (toolbarTitleFont above), so it looks the same as before
        Text {
            id: toolbarTitle
            // Modern look, home page: more buttons on the right than on the left, and the title centred
            // on the screen had room for one letter ("Q..."). It stays centred on the screen if it fits
            // there, else it goes to the middle of the free room between the buttons, in its full
            // size; the name that does not fit there either is cut to "QZ", not to "QZ Fi...".
            // "QZ" goes too when it would not keep the width of a button of free room around it
            readonly property bool homeTitle: window.ui.modern && stackView.depth === 1
            readonly property bool fitsCentred: titleMetrics.advanceWidth <= titleSpan.centred
            readonly property bool fitsFree: titleMetrics.advanceWidth <= titleSpan.to - titleSpan.from
            readonly property bool fitsShort: shortTitleMetrics.advanceWidth + toolButton.width <= titleSpan.to - titleSpan.from
            TextMetrics {
                id: titleMetrics
                font: toolbarTitle.font
                // No page or no title yet at start-up: an empty one, not a warning in the log
                text: stackView.currentItem && stackView.currentItem.title ? stackView.currentItem.title : ""
            }
            TextMetrics {
                id: shortTitleMetrics
                font: toolbarTitle.font
                text: "QZ"
            }
            text: homeTitle && !fitsCentred && !fitsFree ? shortTitleMetrics.text : stackView.currentItem.title
            visible: !homeTitle || fitsCentred || fitsFree || fitsShort
            // The page title is a heading: the VoiceOver rotor "Headings" jumps to it (trait Header on
            // iOS); TalkBack says "heading" too (main.cpp, populateNode())
            Accessible.role: Accessible.Heading
            // A page without a title gives undefined: as "", or the empty title would take the focus
            Accessible.name: stackView.currentItem && stackView.currentItem.title ? stackView.currentItem.title : ""
            Accessible.focusable: !!(stackView.currentItem && stackView.currentItem.title) && !window.modalOpen
            Accessible.ignored: !(stackView.currentItem && stackView.currentItem.title) || window.modalOpen
            font: toolbarTitleFont.font
            color: window.ui.ink(Material.foreground)
            anchors.verticalCenter: parent.verticalCenter
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: homeTitle && !fitsCentred ? (titleSpan.from + titleSpan.to - parent.width) / 2 : 0
            // Modern look and a text size other than 100 %: no wider than the room between the
            // nearest shown buttons, centred; a large text size ran the title into the search button. A
            // longer title takes a smaller font down to 14 px of the text size, and only then an ellipsis. The home
            // page keeps the full size (above); a title that fits is not cut by a pixel of rounding
            // between titleMetrics and implicitWidth
            width: homeTitle ? (fitsCentred || fitsFree ? implicitWidth : Math.min(implicitWidth, titleSpan.to - titleSpan.from))
                 : window.ui.modern || window.textScale !== 1 ? Math.min(implicitWidth, titleSpan.centred) : implicitWidth
            fontSizeMode: homeTitle ? Text.FixedSize : window.ui.modern || window.textScale !== 1 ? Text.HorizontalFit : Text.FixedSize
            minimumPixelSize: window.ui.modern ? window.ui.fontPx(14) : window.appFontPx
            // The line keeps the height of the full size: a smaller font in its middle, not at its top
            verticalAlignment: window.ui.modern || window.textScale !== 1 ? Text.AlignVCenter : Text.AlignTop
            elide: window.ui.modern || window.textScale !== 1 ? Text.ElideRight : Text.ElideNone
            // centred: the width of a title centred on the bar; from, to: the free room between the
            // nearest shown buttons on the left and on the right
            readonly property var titleSpan: {
                var c = parent.width / 2, room = c
                var left = [toolButton]
                var right = [toolButtonSettingsSearch, toolButtonLoadSettings, toolButtonSaveSettings,
                             toolButtonShareFit, toolButtonLockTiles, toolButtonAutoResistance, toolButtonMore,
                             mapsTypeSwitch]
                for (var i = 0; i < left.length; i++)
                    if (left[i].visible && left[i].opacity > 0 && left[i].width > 0)
                        room = Math.min(room, c - (left[i].x + left[i].width))
                // The search of the settings comes and goes with the scroll: its place is kept on the
                // settings page all the time, or the title grew and shrank with it
                for (var j = 0; j < right.length; j++) {
                    var held = right[j] === toolButtonSettingsSearch && headerToolbar.settingsPageActive
                    if ((held || (right[j].visible && right[j].opacity > 0)) && right[j].width > 0)
                        room = Math.min(room, right[j].x - c)
                }
                var from = 0, to = parent.width
                for (var k = 0; k < left.length; k++)
                    if (left[k].visible && left[k].opacity > 0 && left[k].width > 0)
                        from = Math.max(from, left[k].x + left[k].width)
                for (var n = 0; n < right.length; n++) {
                    var kept = right[n] === toolButtonSettingsSearch && headerToolbar.settingsPageActive
                    if ((kept || (right[n].visible && right[n].opacity > 0)) && right[n].width > 0)
                        to = Math.min(to, right[n].x)
                }
                return { centred: Math.max(0, 2 * (room - 4)), from: from + 4, to: Math.max(from + 4, to - 4) }
            }
        }
    }

    // The "⋮" menu of the top bar (toolButtonMore), classic look: the Material menu, as the menus
    // of the workout history. Under the button, its right edge on the button's. An item that
    // turns a view on or off has its text in the accent while the view is on, as the chosen item
    // of a list (UiComboBox). A screen reader hears "checked" from the item's own checkable and
    // checked: Qt 5.15 writes them over Accessible.checkable/checked when the reader starts
    // (QQuickAbstractButton::accessibilityActiveChanged, qquickabstractbutton.cpp v5.15.0:1155-1166;
    // the same in 6.8). The Material check mark is removed (indicator: null), the accent shows it.
    // A click toggles checked; when the action leaves active as it was (Video without a video to
    // show), nothing re-evaluates the binding, so onTriggered sets it again
    Controls2.Menu {
        id: moreMenuClassic
        parent: Overlay.overlay
        // Modal without a dim, as the menus of the workout history: otherwise a screen reader
        // touching an item got the tile under the menu
        modal: true
        dim: false
        onClosed: headerToolbar.moreMenuClosed()
        // Registered as a modal UiPopup (the modern menu) registers itself: on Android the chart
        // footer hides its WebView while the menu is open, or it would be drawn over the menu
        // (landscape) and take the taps meant to close it
        onAboutToShow: window.popupOverNativeViewsShown(this)
        onAboutToHide: window.popupOverNativeViewsHidden(this)
        Component.onDestruction: window.popupOverNativeViewsHidden(this)

        // The Material menu is 200 wide whatever its items (the implicitWidth of its background),
        // and a longer text, as the iOS PiP item or a translation, ended in "…": as wide as the
        // longest item instead, with the 16 of padding on each side of a MenuItem and its icon
        // (24, and the spacing of 16 before the text)
        TextMetrics {
            id: moreMenuClassicMetrics
            font: moreMenuClassic.font
        }

        function openUnder(item) {
            var list = headerToolbar.moreItems()
            var widest = 0
            for (var i = 0; i < list.length; ++i) {
                moreMenuClassicMetrics.text = list[i].label
                widest = Math.max(widest, moreMenuClassicMetrics.advanceWidth)
            }
            width = Math.min(Math.max(Math.ceil(widest) + 32 + 40, 200), parent.width - 16)
            // The menu keeps the row of the last item pressed highlighted at the next opening,
            // which read as one more "on" item
            currentIndex = -1
            var p = item.mapToItem(parent, 0, item.height)
            x = Math.max(8, Math.min(p.x + item.width - width, parent.width - width - 8))
            y = p.y
            open()
        }

        // A MenuItem has no press action for a screen reader in Qt 5 (its role is reset to
        // MenuItem): it is read, but a double tap does nothing without the handler. The name is
        // set as well: the one Qt takes from the text was empty for TalkBack on a phone. A hidden
        // item has no height, or the list keeps an empty row for it. The icons are those of the
        // buttons the bar had; the Material MenuItem tints them with its foreground (the accent
        // of an item that is on)
        Controls2.MenuItem {
            // Android only: iOS can close its Picture in Picture without QZ
            readonly property bool active: window.rootReady && rootItem.floatingWindowOpen
            text: OS_VERSION === "iOS" ? qsTr("Floating Metrics (Picture in Picture)") : qsTr("Floating window")
            icon.source: "icons/icons/mini-display.png"
            checkable: OS_VERSION === "Android"
            checked: active
            indicator: null
            Accessible.name: text
            Accessible.onPressAction: triggered()
            Material.foreground: active ? moreMenuClassic.Material.accent : moreMenuClassic.Material.foreground
            visible: headerToolbar.floatingShown
            height: visible ? implicitHeight : 0
            onTriggered: {
                headerToolbar.moreAction("floating")
                checked = Qt.binding(function() { return active })
            }
        }
        Controls2.MenuItem {
            readonly property bool active: window.rootReady && rootItem.chartFooterVisible
            text: qsTr("Chart")
            icon.source: "icons/icons/chart.png"
            checkable: true
            checked: active
            indicator: null
            Accessible.name: text
            Accessible.onPressAction: triggered()
            Material.foreground: active ? moreMenuClassic.Material.accent : moreMenuClassic.Material.foreground
            visible: headerToolbar.chartShown
            height: visible ? implicitHeight : 0
            onTriggered: {
                headerToolbar.moreChosen("chart", moreMenuClassic)
                checked = Qt.binding(function() { return active })
            }
        }
        Controls2.MenuItem {
            text: qsTr("Map")
            icon.source: "icons/icons/maps-icon-16.png"
            Accessible.name: text
            Accessible.onPressAction: triggered()
            visible: headerToolbar.mapsShown
            height: visible ? implicitHeight : 0
            onTriggered: headerToolbar.moreChosen("maps", moreMenuClassic)
        }
        Controls2.MenuItem {
            readonly property bool active: window.rootReady && rootItem.videoVisible
            text: qsTr("Video")
            icon.source: "icons/icons/video.png"
            checkable: true
            checked: active
            indicator: null
            Accessible.name: text
            Accessible.onPressAction: triggered()
            Material.foreground: active ? moreMenuClassic.Material.accent : moreMenuClassic.Material.foreground
            visible: headerToolbar.videoShown
            height: visible ? implicitHeight : 0
            onTriggered: {
                headerToolbar.moreChosen("video", moreMenuClassic)
                checked = Qt.binding(function() { return active })
            }
        }
        Controls2.MenuItem {
            readonly property bool active: window.lockTiles
            text: qsTr("Edit tiles")
            icon.source: active ? "icons/icons/unlock.png" : "icons/icons/lock.png"
            checkable: true
            checked: active
            indicator: null
            Accessible.name: text
            Accessible.onPressAction: triggered()
            Material.foreground: active ? moreMenuClassic.Material.accent : moreMenuClassic.Material.foreground
            visible: headerToolbar.lockShown
            height: visible ? implicitHeight : 0
            onTriggered: {
                headerToolbar.moreAction("lock")
                checked = Qt.binding(function() { return active })
            }
        }
    }

    // The same menu in the modern look: a Material 3 menu under the button (UiMenuBackground), as
    // the import menu of the workout history: as wide as the longest item, 112 to 280 with the
    // padding of 8; each item has an icon before the text (moreItems()); the item of a
    // view that is on is a block of the accent at 14 % with its text and icon in the accent, as
    // the chosen item of a UiComboBox list
    UiPopup {
        id: moreMenuModern
        parent: Overlay.overlay
        padding: 8
        modal: true
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: headerToolbar.moreMenuClosed()

        // headerToolbar.moreItems(), taken as the menu opens
        property var items: []
        // Measured when the menu opens, not in a binding (as the import menu)
        property real itemWidth: 240
        width: itemWidth + leftPadding + rightPadding
        TextMetrics {
            id: moreMenuMetrics
            font.pixelSize: window.ui.fontBody
        }

        background: UiMenuBackground { }

        function openUnder(item) {
            items = headerToolbar.moreItems()
            var widest = 0
            for (var i = 0; i < items.length; ++i) {
                moreMenuMetrics.text = items[i].label
                widest = Math.max(widest, moreMenuMetrics.advanceWidth)
            }
            // the text from 48 (the icon at 12, 24 wide, 12 before the text) and 8 after it
            itemWidth = Math.min(Math.max(Math.ceil(widest) + 56, 112 - 16), 280 - 16, parent.width - 32)
            var p = item.mapToItem(parent, 0, item.height)
            x = Math.max(8, Math.min(p.x + item.width - width, parent.width - width - 8))
            y = p.y + 4
            open()
        }

        contentItem: Column {
            width: moreMenuModern.itemWidth
            Repeater {
                model: moreMenuModern.items
                delegate: AbstractButton {
                    id: moreModernItem
                    width: moreMenuModern.itemWidth
                    height: Math.max(48, moreModernText.implicitHeight + 16)
                    // "Checked" for a screen reader comes from the button's own checkable and
                    // checked (Qt 5.15 writes them, and the role, over Accessible.*: see the
                    // classic menu above). A click toggles checked, and the next opening keeps
                    // these items when moreItems() gives the same list (the Repeater compares
                    // the values), so onClicked sets the binding again
                    checkable: modelData.toggle
                    checked: modelData.active
                    Accessible.name: modelData.label
                    Accessible.onPressAction: clicked()
                    // On: the accent at 14 %; pressed: the state layer of the text colour (10 %)
                    background: Rectangle {
                        radius: 12
                        color: modelData.active ? window.ui.alpha(window.ui.accent, 0.14)
                             : moreModernItem.down ? window.ui.alpha(window.ui.textMain, 0.10) : "transparent"
                    }
                    // A Material 3 menu item with a leading icon: the icon at 12, the text at 48,
                    // both in the colour of the item
                    contentItem: Text {
                        id: moreModernText
                        leftPadding: 48
                        rightPadding: 8
                        text: modelData.label
                        font.pixelSize: window.ui.fontBody
                        color: modelData.active ? window.ui.accent : window.ui.textMain
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        Accessible.ignored: true
                        UiIcon {
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            width: 24
                            height: 24
                            name: modelData.icon
                            color: moreModernText.color
                        }
                    }
                    onClicked: {
                        checked = Qt.binding(function() { return modelData.active })
                        headerToolbar.moreChosen(modelData.key, moreMenuModern)
                        moreMenuModern.close()
                    }
                }
            }
        }
    }

    // The settings opened at one setting, by its key (settings-catalog.json), as a search result opens it
    // (the settings page already on top: only the jump, not a second page)
    function openSetting(key) {
        if (!(stackView.currentItem && stackView.currentItem.openSetting)) {
            toolButtonLoadSettings.visible = true;
            toolButtonSaveSettings.visible = true;
            stackView.push("settings.qml")
        }
        if (stackView.currentItem && stackView.currentItem.openSetting)
            stackView.currentItem.openSetting(key)
    }

    // The goal of the workout, from the menu and from a tap on its tile. Made on the first use
    Loader {
        id: workoutGoalLoader
        active: false
        source: "WorkoutGoalPopup.qml"
    }
    function openWorkoutGoal() {
        workoutGoalLoader.active = true
        if (workoutGoalLoader.item)
            workoutGoalLoader.item.openGoal()
    }

    // Drawer entries, shared by the classic and the modern drawer
    function drawerAction(key) {
        switch (key) {
        case "profile":
            // Modern look: the settings file buttons belong to the settings page only
            toolButtonLoadSettings.visible = !window.ui.modern;
            toolButtonSaveSettings.visible = !window.ui.modern;
            stackView.push("profiles.qml")
            stackView.currentItem.profile_open_clicked.connect(profile_open_clicked)
            break
        case "settings":
            toolButtonLoadSettings.visible = true;
            toolButtonSaveSettings.visible = true;
            stackView.push("settings.qml")
            break
        case "currentsetup":
            // A closing drawer still takes a second tap: of two pages the lower one, leaving, would then say
            // that none is shown
            if (!(stackView.currentItem && stackView.currentItem.isCurrentSetup))
                stackView.push("CurrentSetup.qml")
            break
        case "history":
            stackView.push("WorkoutsHistory.qml")
            stackView.currentItem.fitfile_preview_clicked.connect(fitfile_preview_clicked)
            break
        case "swagbag":
            stackView.push("SwagBagView.qml")
            break
        case "charts":
            console.log(CHARTJS)
            if(CHARTJS) {
                // A start by a key or a web page stays requested when no page took it: the charts page
                // (chartJscheckStartFromWeb) would close itself at once
                rootItem.startRequested = false
                stackView.push("ChartJsTest.qml")
            } else
                stackView.push("ChartsEndWorkout.qml")
            break
        case "goal":
            openWorkoutGoal()
            break
        case "opengpx":
            stackView.push("GPXList.qml")
            stackView.currentItem.trainprogram_open_clicked.connect(gpx_open_clicked)
            stackView.currentItem.trainprogram_open_other_folder.connect(gpx_open_other_folder)
            stackView.currentItem.trainprogram_preview.connect(gpxpreview_open_clicked)
            stackView.currentItem.trainprogram_open_clicked.connect(function(url) {
                stackView.pop();
             });
            break
        case "trainprogram":
            if(CHARTJS)
                stackView.push("TrainingProgramsListJS.qml")
            else
                stackView.push("TrainingProgramsList.qml")
            stackView.currentItem.trainprogram_open_clicked.connect(trainprogram_open_clicked)
            stackView.currentItem.trainprogram_open_other_folder.connect(trainprogram_open_other_folder)
            stackView.currentItem.trainprogram_preview.connect(trainprogram_preview)
            stackView.currentItem.trainprogram_autostart_requested.connect(trainprogram_autostart_requested)
            stackView.currentItem.trainprogram_open_clicked.connect(function(url) {
                stackView.pop();
             });
            break
        case "editor":
            // Modern look: the editor is made once and kept - StackView does not destroy a page it
            // did not make, and hides it when it leaves the stack, its web view too - so opening it
            // again shows it at once, with the workout as it was left, instead of loading the page anew.
            // Not with VoiceOver on iOS: there the page opens the native editor once, when it is made
            // (WorkoutEditor.qml, nativeMode), so it is made anew at each opening, as in the classic look
            if (window.ui.modern && !(OS_VERSION === "iOS" && rootItem.isVoiceOverRunning())) {
                if (!keptWorkoutEditor) {
                    keptWorkoutEditor = Qt.createComponent("WorkoutEditor.qml").createObject(window.contentItem, { visible: false })
                    if (keptWorkoutEditor) {
                        keptWorkoutEditor.closeRequested.connect(function() {
                            if (stackView.currentItem === keptWorkoutEditor)
                                stackView.pop()
                        })
                    }
                }
                if (keptWorkoutEditor) {
                    // Already in the stack: back to it - pushing it again would only warn
                    // "nothing to push". Page by page, as Back does, so a settings page above
                    // still asks to restart or to save the profile
                    if (stackView.find(function(item) { return item === keptWorkoutEditor }) === null)
                        stackView.push(keptWorkoutEditor)
                    else
                        while (stackView.currentItem !== keptWorkoutEditor && navigateBack(false)) {}
                    break
                }
            }
            var editorPage = openWebPage(stackView, "WorkoutEditor.qml")
            if (editorPage) {
                editorPage.closeRequested.connect(function() {
                    stackView.pop()
                })
            }
            break
        case "savegpx":
            gpx_save_clicked()
            drawer.close()
            popupSaveFile.open()
            return
        case "savefit":
            fit_save_clicked()
            drawer.close()
            popupSaveFile.open()
            return
        case "wizard":
            stackView.push("Wizard.qml")
            break
        case "help":
            Qt.openUrlExternally("https://robertoviola.cloud/qdomyos-zwift-guide/");
            break
        case "community":
            Qt.openUrlExternally("https://www.facebook.com/groups/149984563348738");
            break
        case "credits":
            stackView.push("Credits.qml")
            break
        case "quit":
            console.log("closing...")
            Qt.callLater(Qt.quit)
            return
        case "strava":
            if (rootItem.isStravaLoggedIn()) {
                stravaLogoutConfirm.visible = true
            } else {
                openSignInPage(stackView, "WebStravaAuth.qml")
                strava_connect_clicked()
            }
            break
        case "peloton":
            if (rootItem.isPelotonLoggedIn()) {
                pelotonLogoutConfirm.visible = true
            } else {
                var pelotonPage = openSignInPage(stackView, "WebPelotonAuth.qml")
                if (pelotonPage) {
                    pelotonPage.goBack.connect(function() {
                        stackView.pop();
                    })
                }
                peloton_connect_clicked()
            }
            break
        case "garmin":
            toolButtonLoadSettings.visible = true;
            toolButtonSaveSettings.visible = true;
            stackView.push("settings.qml")
            if (stackView.currentItem) {
                if (stackView.currentItem.openGarminSection) {
                    stackView.currentItem.openGarminSection()
                }
            }
            break
        case "intervals":
            if (rootItem.isIntervalsICULoggedIn()) {
                intervalsICULogoutConfirm.visible = true
            } else {
                openSignInPage(stackView, "WebIntervalsICUAuth.qml")
                intervalsicu_connect_clicked()
            }
            break
        }
        drawer.close()
    }

    Drawer {
        id: drawer
        width: window.ui.modern ? Math.min(window.width * 0.82, 340 + getLeftPadding()) : window.width * 0.66
        height: window.height
        modal: true
        dim: true
        focus: true
        topPadding: getTopPadding()
        bottomPadding: getBottomPadding()
        leftPadding: getLeftPadding()
        rightPadding: window.ui.modern ? 0 : getRightPadding()
        onOpened: {
            console.log("[VoiceOver drawer] opened; stack enabled before blocker=" + stackView.enabled)
            forceActiveFocus()
            drawerScrollView.forceActiveFocus()
            if (OS_VERSION === "iOS") {
                // opened() comes after openedChanged (qquickpopup.cpp:476-477 of v5.15.2), so the
                // Accessible.ignored bindings on window.modalOpen are already up to date here, and the
                // slide-in animation is over. Tell VoiceOver the screen changed (homeform ->
                // ios_accessibility_helper: an accessibility event of Qt, so it re-reads the tree)
                rootItem.setDrawerAccessibilityModal(true)
            }
        }
        onClosed: {
            console.log("[VoiceOver drawer] closed; stack enabled=" + stackView.enabled)
            if (OS_VERSION === "iOS") {
                // Tell VoiceOver the content screen is back so it re-focuses the toolbar.
                rootItem.setDrawerAccessibilityModal(false)
            }
        }

        readonly property string buildDetails: qzBuildUtc.length
            ? (qzBuildCommit.length ? qsTr("Build %1 · %2 UTC").arg(qzBuildCommit).arg(qzBuildUtc)
                                    : qsTr("Build %1 UTC").arg(qzBuildUtc))
            : qzBuildCommit

        // Classic look: the background of the style, untouched. Modern look: it is hidden (with
        // it its shadow) and the sheet below takes its place
        background.visible: !window.ui.modern

        // The menu opens only by the menu button of the home page, not by a swipe from the left
        // edge: on pages pushed on the stack the native web views (map, charts, workout editor)
        // are drawn over the whole QML scene, the drawer included (QTBUG-58365, QTBUG-98574), and
        // with gesture navigation that edge is the system Back. A swipe on the open menu still closes it
        dragMargin: 0

        // Modern: a sheet with rounded outer corners, over the whole drawer (paddings too). It
        // runs past the left edge, so only the right-hand corners show. 16: the corner of the
        // Material 3 navigation drawer (shape Corner Large). On Android the top one shows through
        // the transparent status bar (applySystemBars)
        Rectangle {
            visible: window.ui.modern
            anchors.fill: parent
            anchors.topMargin: -drawer.topPadding
            anchors.bottomMargin: -drawer.bottomPadding
            anchors.leftMargin: -drawer.leftPadding - radius
            anchors.rightMargin: -drawer.rightPadding
            radius: 16
            color: window.ui.surface
        }

        ScrollView {
            id: drawerScrollView
            visible: !window.ui.modern
            contentWidth: -1
            focus: true
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.fill: parent

            Column {
                anchors.fill: parent
                spacing: 3
                enabled: drawer.position > 0.9

                ItemDelegate {
                    text: qsTr("Profile: ") + currentProfileLabel
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Profile: ") + currentProfileName
                    Accessible.onPressAction: drawerAction("profile")
                    onClicked: drawerAction("profile")
                }

                ItemDelegate {
                    text: qsTr("Settings")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Settings")
                    Accessible.onPressAction: drawerAction("settings")
                    onClicked: drawerAction("settings")
                }
                ItemDelegate {
                    text: qsTr("Current setup")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    onClicked: drawerAction("currentsetup")
                    // Qt 5.15: the double tap of the screen reader does not send clicked()
                    Accessible.onPressAction: clicked()
                }

                // The question of the home page again (Home.qml), for those who said no. The only text
                // entry with an icon, so it is noticed: 24 and 12 to the label, as UiDrawerItem
                ItemDelegate {
                    id: modernOfferItem
                    text: qsTr("Try the new interface")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    contentItem: Row {
                        spacing: 12
                        UiIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 24
                            height: 24
                            name: "palette"
                            color: modernOfferLabel.color
                        }
                        Label {
                            id: modernOfferLabel
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 36
                            text: modernOfferItem.text
                            font: modernOfferItem.font
                            elide: Text.ElideRight
                            // The entry carries the name for the screen reader
                            Accessible.ignored: true
                        }
                    }
                    onClicked: {
                        drawer.close()
                        rootItem.requestModernOffer(true)
                    }
                    // Qt 5.15: the double tap of the screen reader does not send clicked()
                    Accessible.onPressAction: clicked()
                }

            ItemDelegate {
                text: qsTr("Workouts History")
                width: parent.width
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Workouts History")
                Accessible.onPressAction: drawerAction("history")
                onClicked: drawerAction("history")
            }
                ItemDelegate {
                    text: qsTr("Swag Bag")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Swag Bag")
                    Accessible.onPressAction: drawerAction("swagbag")
                    onClicked: drawerAction("swagbag")
                }

                ItemDelegate {
                    text: qsTr("Charts")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Charts")
                    Accessible.onPressAction: drawerAction("charts")
                    onClicked: drawerAction("charts")
                }
                ItemDelegate {
                    text: qsTr("Workout Goal")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Workout Goal")
                    onClicked: drawerAction("goal")
                    Accessible.onPressAction: clicked()
                }
                ItemDelegate {
                    id: gpx_open
                    text: qsTr("Open GPX")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Open GPX")
                    Accessible.onPressAction: drawerAction("opengpx")
                    onClicked: drawerAction("opengpx")
                }
                ItemDelegate {
                    id: trainprogram_open
                    text: qsTr("Open Train Program")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Open Train Program")
                    Accessible.onPressAction: drawerAction("trainprogram")
                    onClicked: drawerAction("trainprogram")
                }
                ItemDelegate {
                    text: qsTr("Workout Editor")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Workout Editor")
                    Accessible.onPressAction: drawerAction("editor")
                    onClicked: drawerAction("editor")
                }
                /*
                ItemDelegate {
                    text: qsTr("What's On Zwift™")
                    width: parent.width
                    onClicked: {
                        popupWhatsOnZwiftHelper.open()
                    }
                }*/

                ItemDelegate {
                    id: gpx_save
                    text: qsTr("Save GPX")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Save GPX")
                    Accessible.onPressAction: drawerAction("savegpx")
                    onClicked: drawerAction("savegpx")
                }
                ItemDelegate {
                    id: fit_save
                    text: qsTr("Save FIT")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Save FIT")
                    Accessible.onPressAction: drawerAction("savefit")
                    onClicked: drawerAction("savefit")
                }
                ItemDelegate {
                    id: wizardItem
                    text: qsTr("Wizard")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Wizard")
                    Accessible.onPressAction: drawerAction("wizard")
                    onClicked: drawerAction("wizard")
                }
                ItemDelegate {
                    id: help
                    text: qsTr("Help")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Help")
                    Accessible.onPressAction: drawerAction("help")
                    onClicked: drawerAction("help")
                }
                ItemDelegate {
                    id: community
                    text: qsTr("Community")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Community")
                    Accessible.onPressAction: drawerAction("community")
                    onClicked: drawerAction("community")
                }
                ItemDelegate {
                    text: qsTr("Credits")
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Credits")
                    Accessible.onPressAction: drawerAction("credits")
                    onClicked: drawerAction("credits")
                }
                ItemDelegate {
                    text: qsTr("Quit")
                    width: parent.width
                    visible: OS_VERSION === "Other" ? true : false
                    onClicked: drawerAction("quit")
                }

                ItemDelegate {
                    id: drawerVersion
                    text: "version 2.22.0"
                    width: parent.width
                }

                Label {
                    visible: text.length > 0
                    width: parent.width
                    leftPadding: drawerVersion.leftPadding
                    rightPadding: drawerVersion.rightPadding
                    text: drawer.buildDetails
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: window.ui.fontPx(11)
                }

                ItemDelegate {
                    id: strava_connect
                    Image {
                        anchors.left: parent.left;
                        anchors.verticalCenter: parent.verticalCenter
                        source: "icons/icons/btn_strava_connectwith_orange.png"
                        fillMode: Image.PreserveAspectFit
                        visible: true
                        width: parent.width
                        Accessible.ignored: true
                    }
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: rootItem.isStravaLoggedIn() ? qsTr("Disconnect from Strava") : qsTr("Connect with Strava")
                    Accessible.description: rootItem.isStravaLoggedIn() ? qsTr("Tap to log out of Strava") : qsTr("Tap to connect your Strava account")
                    Accessible.onPressAction: drawerAction("strava")
                    onClicked: drawerAction("strava")
                }

                ItemDelegate {
                    Image {
                        anchors.left: parent.left;
                        anchors.verticalCenter: parent.verticalCenter
                        source: "icons/icons/Button_Connect_Rect_DarkMode.png"
                        fillMode: Image.PreserveAspectFit
                        visible: true
                        width: parent.width
                        Accessible.ignored: true
                    }
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: rootItem.isPelotonLoggedIn() ? qsTr("Disconnect from Peloton") : qsTr("Connect with Peloton")
                    Accessible.description: rootItem.isPelotonLoggedIn() ? qsTr("Tap to log out of Peloton") : qsTr("Tap to connect your Peloton account")
                    Accessible.onPressAction: drawerAction("peloton")
                    onClicked: drawerAction("peloton")
                }

                ItemDelegate {
                    Image {
                        anchors.left: parent.left;
                        anchors.verticalCenter: parent.verticalCenter
                        source: "icons/icons/garmin-connect-badge.png"
                        fillMode: Image.PreserveAspectFit
                        visible: true
                        width: parent.width
                        height: 48
                        Accessible.ignored: true
                    }
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Garmin Connect settings")
                    Accessible.description: qsTr("Open Garmin Connect integration settings")
                    Accessible.onPressAction: drawerAction("garmin")
                    onClicked: drawerAction("garmin")
                }

                ItemDelegate {
                    Image {
                        anchors.left: parent.left;
                        anchors.verticalCenter: parent.verticalCenter
                        source: "icons/icons/intervals-logo-with-name.png"
                        fillMode: Image.PreserveAspectFit
                        visible: true
                        width: parent.width
                        Accessible.ignored: true
                    }
                    width: parent.width
                    Accessible.role: Accessible.Button
                    Accessible.name: rootItem.isIntervalsICULoggedIn() ? qsTr("Disconnect from Intervals.icu") : qsTr("Connect with Intervals.icu")
                    Accessible.description: rootItem.isIntervalsICULoggedIn() ? qsTr("Tap to log out of Intervals.icu") : qsTr("Tap to connect your Intervals.icu account")
                    Accessible.onPressAction: drawerAction("intervals")
                    onClicked: drawerAction("intervals")
                }

                    FileDialog {
                        id: fileDialogGPX
                         title: qsTr("Please choose a file")
                         folder: rootItem.localFileUrl(rootItem.getWritableAppDir() + 'gpx')
                         onAccepted: {
                             console.log("You chose: " + fileDialogGPX.fileUrl)
                              gpx_open_clicked(fileDialogGPX.fileUrl)
                              fileDialogGPX.close()
                            }
                         onRejected: {
                             console.log("Canceled")
                              fileDialogGPX.close()
                            }
                        }
            }
        }

        // Modern drawer: header with the connection state and the profile, grouped entries,
        // the service logins as cards at the bottom
        Flickable {
            id: modernDrawerList
            visible: window.ui.modern
            // Screen reader names of the service cards (images only)
            function serviceName(key) {
                switch (key) {
                case "strava":
                    return rootItem.isStravaLoggedIn() ? qsTr("Disconnect from Strava") : qsTr("Connect with Strava")
                case "peloton":
                    return rootItem.isPelotonLoggedIn() ? qsTr("Disconnect from Peloton") : qsTr("Connect with Peloton")
                case "garmin":
                    return qsTr("Garmin Connect settings")
                case "intervals":
                    return rootItem.isIntervalsICULoggedIn() ? qsTr("Disconnect from Intervals.icu") : qsTr("Connect with Intervals.icu")
                }
                return ""
            }
            anchors.fill: parent
            contentHeight: modernDrawerColumn.height + 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // Only vertical moves scroll: a slightly sideways one went to the drawer and the list
            // did not move
            flickableDirection: Flickable.VerticalFlick
            ScrollIndicator.vertical: ScrollIndicator { }
            // Android: a node of its own, so TalkBack scrolls the menu to the entries below the screen, as the
            // page of CurrentSetup.qml
            Accessible.role: Accessible.Pane
            Accessible.ignored: Qt.platform.os !== "android"

            Column {
                id: modernDrawerColumn
                width: modernDrawerList.width

                Item {
                    width: parent.width
                    // 132 at 100 %: the chip and the header move down as the text grows
                    height: profileChip.y + profileChip.height + 14

                    Image {
                        id: drawerLogo
                        x: 24
                        y: 22
                        width: 44
                        height: 44
                        source: "qrc:/inner_templates/chartjs/qzlogo.png"
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                    Label {
                        id: drawerAppName
                        anchors.left: drawerLogo.right
                        anchors.leftMargin: 14
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        y: drawerLogo.y + 1
                        text: "QZ Fitness"
                        font.pixelSize: window.ui.fontTitle
                        font.weight: Font.DemiBold
                        color: window.ui.textMain
                    }
                    Row {
                        anchors.left: drawerAppName.left
                        anchors.right: drawerAppName.right
                        anchors.top: drawerAppName.bottom
                        anchors.topMargin: 2
                        spacing: 6
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 8
                            height: 8
                            radius: 4
                            color: window.equipmentConnected ? window.ui.ok : window.ui.textMuted
                        }
                        Label {
                            // the dot and its gap; with the bars also their 13 and the gap before them.
                            // Their own condition, not drawerSignal.visible: that one is false while the
                            // drawer is closed, and Row places what is not hidden by itself (explicitVisible)
                            width: parent.width - 14 - (window.equipmentConnected ? 13 + 6 : 0)
                            // "Connecting..." - the untranslated start value of homeform::m_info, kept until the
                            // equipment writes its own status: shown as the search, or as connected next to the green dot
                            text: (typeof rootItem !== "undefined" && rootItem) ? (rootItem.info !== "Connecting..." ? rootItem.info
                                  : window.equipmentConnected ? qsTranslate("HomeForm.ui", "Device connected")
                                  : qsTranslate("homeform", "Searching for the device...")) : ""
                            font.pixelSize: window.ui.fontCaption
                            color: window.ui.textMuted
                            elide: Text.ElideRight
                        }
                        // The signal of the connected equipment at the end of the line, as a trailing icon:
                        // the home page shows it only with its status line, which is hidden while connected.
                        // The bars of the home status line (signal-1..3, the RSSI of the search)
                        Image {
                            id: drawerSignal
                            visible: window.equipmentConnected
                            anchors.verticalCenter: parent.verticalCenter
                            width: 13
                            height: 13
                            fillMode: Image.PreserveAspectFit
                            source: visible ? rootItem.signal : ""
                            smooth: true
                            Accessible.ignored: true
                            // The bars are white: on a light page paint them in the text colour
                            layer.enabled: !window.ui.dark
                            layer.effect: ColorOverlay { color: window.ui.textMuted }
                        }
                    }

                    // Profile chip
                    Rectangle {
                        id: profileChip
                        x: 24
                        // 82 and 36 at 100 %, lower and taller as the text grows: from the sizes, not
                        // from the labels, which are taller in a CJK fallback font
                        y: 82 + Math.round(1.2 * (window.ui.fontTitle - 20 + window.ui.fontCaption - 13))
                        height: Math.max(36, Math.round(window.ui.fontLabel * 1.2) + 16)
                        width: Math.min(parent.width - 48, profileChipRow.implicitWidth + 28)
                        radius: height / 2
                        color: profileChipArea.pressed ? window.ui.alpha(window.ui.accent, 0.28) : window.ui.alpha(window.ui.accent, 0.16)
                        Row {
                            id: profileChipRow
                            anchors.verticalCenter: parent.verticalCenter
                            x: 12
                            spacing: 8
                            UiIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 18
                                height: 18
                                name: "person"
                                color: window.ui.accent
                            }
                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, drawer.width - 110)
                                text: qsTr("Profile: ") + currentProfileLabel
                                font.pixelSize: window.ui.fontLabel
                                font.weight: Font.Medium
                                color: window.ui.textMain
                                elide: Text.ElideRight
                                // The button over it has the name: in a menu that scrolls TalkBack would stop on both
                                Accessible.ignored: Qt.platform.os === "android"
                            }
                        }
                        MouseArea {
                            id: profileChipArea
                            anchors.fill: parent
                            onClicked: drawerAction("profile")
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Profile: ") + currentProfileLabel
                            Accessible.onPressAction: drawerAction("profile")
                        }
                    }
                }

                Component {
                    id: drawerSectionHeader
                    Label {
                        leftPadding: 28
                        topPadding: 14
                        bottomPadding: 6
                        font.pixelSize: window.ui.fontCaption
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.4
                        color: window.ui.accent
                        // a binding, not set once: it follows a change of the app language
                        text: parent ? parent.title : ""
                    }
                }

                Loader { property string title: qsTr("Workout"); sourceComponent: drawerSectionHeader }
                UiDrawerItem { text: qsTr("Workout Goal"); iconName: "target"; onClicked: drawerAction("goal") }
                UiDrawerItem { text: qsTr("Open Train Program"); iconName: "list_alt"; onClicked: drawerAction("trainprogram") }
                UiDrawerItem { text: qsTr("Workout Editor"); iconName: "edit_note"; onClicked: drawerAction("editor") }
                UiDrawerItem { text: qsTr("Open GPX"); iconName: "route"; onClicked: drawerAction("opengpx") }
                UiDrawerItem { text: qsTr("Charts"); iconName: "bar_chart"; onClicked: drawerAction("charts") }
                UiDrawerItem { text: qsTr("Workouts History"); iconName: "history"; onClicked: drawerAction("history") }
                UiDrawerItem { text: qsTr("Save FIT"); iconName: "download"; onClicked: drawerAction("savefit") }
                UiDrawerItem { text: qsTr("Save GPX"); iconName: "download"; onClicked: drawerAction("savegpx") }

                Rectangle { x: 28; width: parent.width - 56; height: 1; color: window.ui.outline; opacity: 0.6 }

                Loader { property string title: qsTr("App"); sourceComponent: drawerSectionHeader }
                UiDrawerItem { text: qsTr("Settings"); iconName: "settings"; onClicked: drawerAction("settings") }
                UiDrawerItem { text: qsTr("Current setup"); iconName: "devices_other"; onClicked: drawerAction("currentsetup") }
                UiDrawerItem { text: qsTr("Wizard"); iconName: "rocket_launch"; onClicked: drawerAction("wizard") }
                UiDrawerItem { text: qsTr("Swag Bag"); iconName: "redeem"; onClicked: drawerAction("swagbag") }
                UiDrawerItem { text: qsTr("Help"); iconName: "help"; external: true; onClicked: drawerAction("help") }
                UiDrawerItem { text: qsTr("Community"); iconName: "groups"; external: true; onClicked: drawerAction("community") }
                UiDrawerItem { text: qsTr("Credits"); iconName: "info"; onClicked: drawerAction("credits") }
                UiDrawerItem { text: qsTr("Quit"); iconName: "power_settings_new"; visible: OS_VERSION === "Other"; onClicked: drawerAction("quit") }

                Rectangle { x: 28; width: parent.width - 56; height: 1; color: window.ui.outline; opacity: 0.6 }

                Loader { property string title: qsTr("Services"); sourceComponent: drawerSectionHeader }

                Grid {
                    x: 16
                    width: parent.width - 32
                    columns: 2
                    spacing: 8
                    Repeater {
                        model: [
                            { key: "strava", image: "icons/icons/btn_strava_connectwith_orange.png" },
                            { key: "peloton", image: "icons/icons/Button_Connect_Rect_DarkMode.png" },
                            { key: "garmin", image: "icons/icons/garmin-connect-badge.png" },
                            // White lettering on a transparent background, unreadable on a light
                            // card (1.2:1): there the dark-lettering variant, as intervals.icu shows
                            // its logo in its own light theme
                            { key: "intervals", image: "icons/icons/intervals-logo-with-name.png",
                              lightImage: "icons/icons/intervals-logo-with-name-light.png" }
                        ]
                        delegate: Rectangle {
                            width: (parent.width - 8) / 2
                            height: 52
                            radius: 14
                            color: serviceArea.pressed ? window.ui.surfaceHighest : window.ui.surfaceHigh
                            Image {
                                anchors.fill: parent
                                anchors.margins: 8
                                source: !window.ui.dark && modelData.lightImage ? modelData.lightImage : modelData.image
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }
                            MouseArea {
                                id: serviceArea
                                anchors.fill: parent
                                onClicked: drawerAction(modelData.key)
                                Accessible.role: Accessible.Button
                                // The login state has no change signal: read again on every
                                // opening of the drawer
                                Accessible.name: window.ui.modern && drawer.opened ? modernDrawerList.serviceName(modelData.key) : ""
                                Accessible.onPressAction: drawerAction(modelData.key)
                            }
                        }
                    }
                }

                Label {
                    width: parent.width
                    leftPadding: 28
                    topPadding: 16
                    text: drawerVersion.text
                    font.pixelSize: window.ui.fontCaption
                    color: window.ui.textMuted
                }

                Label {
                    visible: text.length > 0
                    width: parent.width
                    leftPadding: 28
                    rightPadding: 16
                    topPadding: 3
                    text: drawer.buildDetails
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: window.ui.fontPx(11)
                    color: window.ui.textMuted
                }
            }
        }
    }

    // Wrapper Item to prevent ApplicationWindow from capturing all VoiceOver focus: ignored, except
    // on Android (below)
    Item {
        anchors.fill: parent
        // Below the toolbar, which hangs over the pages (headerToolbar); a spread chart takes
        // its room too
        anchors.topMargin: headerToolbar.folded ? 0 : headerToolbar.contentHeight
        // Android: a TalkBack touch on the toolbar reached the row of a page scrolled up under it.
        // TalkBack finds the item under a finger from the last declared to the first (Qt 5.15,
        // QAccessibleQuickWindow::childAt; see below), so the pages, declared after the toolbar,
        // come first, and an accessible item that does not clip passes the touch on to its
        // children outside its rect (QAccessibleQuickItem::childAt). This item clips, so touches
        // above it go to the toolbar, and it is accessible for that, without a name or actions.
        // It reaches the bottom of the window, so the pages still scroll under the bottom system
        // bar. Not on the home page: its tiles reach up under the toolbar there and slide it away;
        // there the grid names the band the toolbar covers (coveredTop, Home.qml), and a touch in it
        // goes on to the toolbar (main.cpp, underCoveredTop()). On the other pages the toolbar is
        // always fully shown (barHidden). iOS finds the item under a finger by itself (UIKit), so
        // the wrapper stays ignored there; on the desktop
        // too, not checked with a screen reader there
        clip: stackView.depth > 1
        Accessible.role: Accessible.Pane
        Accessible.ignored: Qt.platform.os !== "android"
        opacity: window.rootReady ? 1 : 0

        StackView {
            id: stackView
            initialItem: "Home.qml"
            // The home page has no load and save buttons, whichever way it is reached (a profile
            // saved, a settings file loaded): with them shown the lock, map, video and chart hide
            onDepthChanged: {
                if (depth === 1) {
                    toolButtonLoadSettings.visible = false;
                    toolButtonSaveSettings.visible = false;
                }
            }
            anchors.fill: parent
            // Clear of the bottom system bar in any orientation: held sideways with gesture
            // navigation the bar stays at the bottom (with buttons it moves to the side, and the
            // bottom inset is 0 then)
            anchors.bottomMargin: getBottomPadding()
            anchors.rightMargin: getRightPadding()
            anchors.leftMargin: getLeftPadding()
            Accessible.ignored: window.modalOpen
            focus: true
            Connections {
                target: stackView.currentItem
                ignoreUnknownSignals: true
                function onPeloton_connect_clicked() {
                    if (rootItem.isPelotonLoggedIn()) {
                        pelotonLogoutConfirm.visible = true
                    } else {
                        var pelotonPage = window.openSignInPage(stackView, "WebPelotonAuth.qml")
                        if (pelotonPage) {
                            pelotonPage.goBack.connect(function() {
                                stackView.pop();
                            })
                        }
                        peloton_connect_clicked()
                    }
                }
            }
            Keys.onVolumeUpPressed: (event)=> { console.log("onVolumeUpPressed"); volumeUp(); event.accepted = settings.volume_change_gears; }
            Keys.onVolumeDownPressed: (event)=> { console.log("onVolumeDownPressed"); volumeDown(); event.accepted = settings.volume_change_gears; }
            Keys.onPressed: (event)=> {
                if (event.key === Qt.Key_MediaPrevious) {
                    keyMediaPrevious();
                    event.accepted = true;
                } else if (event.key === Qt.Key_MediaNext) {
                    keyMediaNext();
                    event.accepted = true;
                } else {
                    event.accepted = false;
                }
            }

            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_speed_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("speed") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_speed_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("speed") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_inclination_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("inclination") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_inclination_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("inclination") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_resistance_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("resistance") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_resistance_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("resistance") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_peloton_resistance_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("peloton_resistance") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_peloton_resistance_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("peloton_resistance") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_resistance_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("target_resistance") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_resistance_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("target_resistance") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_power_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("target_power") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_power_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("target_power") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_zone_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("target_zone") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_zone_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("target_zone") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_speed_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("target_speed") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_speed_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("target_speed") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_incline_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("target_inclination") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_target_incline_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("target_inclination") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_fan_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("fan") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_fan_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("fan") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_peloton_offset_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("peloton_offset") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_peloton_offset_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("peloton_offset") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_peloton_remaining_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("peloton_remaining") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_peloton_remaining_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("peloton_remaining") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_remaining_time_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("remainingtimetrainprogramrow") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_remaining_time_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("remainingtimetrainprogramrow") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_gears_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("gears") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_gears_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("gears") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_pid_hr_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("pid_hr") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_pid_hr_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("pid_hr") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_ext_incline_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardPlus("external_inclination") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_ext_incline_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardMinus("external_inclination") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_biggears_plus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("biggearsplus") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_biggears_minus; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("biggearsminus") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_avs_cruise; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("autoVirtualShiftingCruise") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_avs_climb; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("autoVirtualShiftingClimb") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_avs_sprint; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("autoVirtualShiftingSprint") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_power_avg; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("powerAvg") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_erg_mode; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("erg_mode") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_resistance_1; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_resistance_1") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_resistance_2; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_resistance_2") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_resistance_3; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_resistance_3") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_resistance_4; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_resistance_4") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_resistance_5; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_resistance_5") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_1; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_1") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_2; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_2") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_3; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_3") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_4; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_4") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_5; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_5") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_6; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_6") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_7; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_7") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_8; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_8") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_9; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_9") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_speed_10; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_speed_10") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_inclination_1; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_inclination_1") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_inclination_2; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_inclination_2") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_inclination_3; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_inclination_3") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_inclination_4; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_inclination_4") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_inclination_5; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_inclination_5") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_1; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_1") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_2; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_2") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_3; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_3") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_4; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_4") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_5; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_5") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_6; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_6") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_preset_powerzone_7; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLargeButton("preset_powerzone_7") }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_auto_resistance; enabled: shortcutReady(sequence); onActivated: rootItem.setAutoResistance(!rootItem.autoResistance) }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_lap; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardLap() }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_start_stop; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardStartStop() }
            Shortcut { context: Qt.WindowShortcut; sequence: settings.shortcut_stop; enabled: shortcutReady(sequence); onActivated: rootItem.keyboardStop() }
        }

        MouseArea {
            id: drawerInputBlocker
            // Cover only the area to the right of the open drawer so that
            // taps on drawer items still reach the drawer's own event handlers.
            x: drawer.width
            y: 0
            width: parent.width - drawer.width
            height: parent.height
            visible: drawer.opened
            enabled: drawer.opened
            z: 9999
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            preventStealing: true
            propagateComposedEvents: false
            Accessible.ignored: true
            onPressed: {
                mouse.accepted = true
                console.log("[VoiceOver drawer] blocked press behind drawer at " + mouse.x + "," + mouse.y)
            }
            onClicked: {
                mouse.accepted = true
                console.log("[VoiceOver drawer] blocked click behind drawer at " + mouse.x + "," + mouse.y)
            }
        }

        SupportHelpButton {
            id: supportHelpButton
            activeOnHome: window.rootReady && stackView.depth === 1 && !window.lockTiles
            screenReaderHidden: window.modalOpen
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 16 + window.getRightPadding()
            anchors.bottomMargin: 16 + window.getBottomPadding()
            covered: consoleTypeHint.asksType
        }
    }

    // After the pages, not before them: TalkBack finds the item under a finger among the window's
    // items from the last declared to the first, whatever their z (Qt 5.15; Qt 6.10.3 and 6.11
    // take the drawing order, QTBUG-137823, qtdeclarative 292896c799). Declared before the pages, a
    // touch on the bar reached the tile or the support button under it. Anything else with buttons drawn
    // over the pages and not in a Popup goes here too (the lap prompt above has none).
    HeartRateSuggestion { id: heartRateSuggestion }
    ConsoleTypeHint {
        id: consoleTypeHint
        above: heartRateSuggestion
        onHelpClicked: supportHelpButton.openReport()
    }
    ToastManager { id: toast }
}

/*##^##
Designer {
    D{i:0;autoSize:true;height:480;width:640}
}
##^##*/
