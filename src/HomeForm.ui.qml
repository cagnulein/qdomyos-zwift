import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.12
import QtGraphicalEffects 1.12
import Qt.labs.settings 1.0
import QtQml 2.15

Page {

    title: qsTr("QZ Fitness")
    id: page

    // VoiceOver accessibility - ignore Page itself, only children are accessible
    Accessible.ignored: true

    property alias start: start
    property alias stop: stop
    property alias lap: lap
    property alias row: row
    // The Start/Stop row; Home.qml makes it the header of the tile grid, so it scrolls with the tiles
    property alias topBar: topBar
    // Set by Home.qml: whether the modern status line has anything the drawer does not show
    property bool modernInfoShown: true
    // Search for the equipment ("Next search in 12 s"), set by Home.qml while no device is connected
    property string searchStatus: ""
    // The search has stopped: the empty state says so instead of "Looking for your equipment"
    property bool searchStopped: false
    // Android: Bluetooth is off or not allowed, the modern status line marks it as a warning
    property bool bluetoothOff: false
    // Home.qml sets the new values from the settings page in it (the background color of the top bar)
    property alias homeFormSettings: settings
    // Modern look, for the grid of tiles in Home.qml: where the first row starts below the top of
    // the Start/Stop row - 16 dp under the letters of the status line, or under the buttons without
    // it. One line of the status counts (a long workout name is elided to one): two lines come
    // only while searching ("<device> found" and the countdown), mostly before the first
    // connection when the grid is empty, and they grow down
    // The top bar can be turned off (top_bar_enabled: topBarHeight 0, no labels): no controls then,
    // the grid and the status line as before
    readonly property bool modernControlsShown: window.ui.modern && topBar.height > 0
    readonly property real modernControlsBottom: modernRow.y + modernRow.height
    readonly property real modernTilesTop: modernInfoShown ? modernInfo.y + statusLine.height + 13
                                                           : modernControlsBottom + 16

    Settings {
	     id: settings
	     Component.onCompleted: window.retakeSettingsSnapshot(settings)
		  property real ui_zoom: 100.0
		  property bool theme_tile_icon_enabled: true
		  property string theme_background_color: "#303030"
		}

    Item {
        width: parent.width
        height: rootItem.topBarHeight
        id: topBar
        visible: !window.lockTiles

        // One line of the modern status line at the text size, for the place of the tiles under it
        Text {
            id: statusLine
            visible: false
            text: "A"
            font.pixelSize: window.ui.fontCaption
        }

        // Modern controls. They forward to the classic buttons below, which Home.qml listens to:
        // Bluetooth, Start/Pause, Stop and Lap, as the classic row. The state of the workout picks them:
        // stopped - one wide Start and Lap, running - Pause, Stop and Lap, paused - Resume and Stop. While the
        // belt of a treadmill moves with the workout stopped, Stop stays: homeform::Stop() then still asks the
        // driver (stopWhenIdle(), YPOO for now). The row is as wide in every state, so Bluetooth stays where it
        // is. Until the first equipment connects there is nothing to control: Bluetooth alone
        Loader {
            id: modernRow
            // Made only in the modern look: the classic look creates none of it
            active: page.modernControlsShown
            visible: page.modernControlsShown
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            // 14 dp under the edge of the toolbar (48 dp, the height of its buttons): from the
            // toolbar icons the space above the pills is about 30 dp, near the 16 dp under them.
            // The row scrolls with the tiles (Home.qml), the toolbar slides over it
            anchors.topMargin: 14
            sourceComponent: Row {
                id: buttons
                spacing: 8

                readonly property bool ready: window.rootReady && rootItem.workoutButtonsReady
                // 0 running, 1 paused, 2 stopped, 3 stopped while the belt still moves. One binding on the values
                // of homeform: from bindings on each other the handler below would see a state in between
                readonly property int workoutState: !window.rootReady ? 2 : rootItem.workoutPaused ? 1
                                                    : rootItem.workoutRunning ? 0 : rootItem.beltMoving ? 3 : 2
                readonly property bool resumable: workoutState === 1
                readonly property bool moving: workoutState === 0 || workoutState === 3
                property int lastState: 2
                // A new set of buttons fades in and ignores a tap that begins in its first 300 ms (the double
                // tap time of Android): the second tap of a double tap would otherwise land on another button
                // under the finger. By the clock, not by the end of the fade alone: Qt 5.15.0 on Android advances
                // an animation 1/60 s per frame, so at 120 frames a second it ends in about half the time
                // (QTBUG-87136, fixed in 5.15.9 and 6.2.4). And not by the clock alone: a tap queued while the
                // thread was busy (Stop writes the FIT file) comes late by it, but the fade stood still meanwhile
                property real shown: 1
                property double quietUntil: 0
                // The press under way counts; a change of the state under the finger (the machine paused by
                // itself) takes it back: its release would act on the new button
                property bool taken: false
                function settled() {
                    var left = quietUntil - Date.now()
                    return !appear.running && (left <= 0 || left > 1000) // above 1000: the clock was set back
                }
                function arrive(quiet) {
                    var now = Date.now(), left = quietUntil - now
                    taken = false
                    quietUntil = now + (left <= 1000 ? Math.max(left, quiet) : quiet)
                    appear.restart()
                }
                // Longer when Stop comes under the right end of Start and Resume: a second tap "it did not take
                // the first" would end the workout. The longest when the belt has come to rest: the wide Start
                // comes where Stop was, seconds after the tap
                onWorkoutStateChanged: {
                    arrive(workoutState === 2 && lastState === 3 ? 1000
                                                                 : (workoutState === 0 || workoutState === 3 ? 600 : 300))
                    lastState = workoutState
                }
                // Longer here: a button comes where Bluetooth was, and a finger may be on its way to it
                onReadyChanged: if (ready) arrive(1000)
                NumberAnimation {
                    id: appear
                    target: buttons
                    property: "shown"
                    from: 0.01 // at 0 a screen reader does not see the buttons
                    to: 1
                    duration: 300
                    easing.type: Easing.OutCubic
                }

                Item {
                    width: 48
                    height: 56
                    Rectangle {
                        anchors.centerIn: parent
                        width: 48
                        height: 48
                        radius: 24
                        // window.equipmentConnected, not rootItem.device: with no equipment that getter flips on
                        // every read to blink the classic Bluetooth icon below - more reads would stop the
                        // blinking there
                        color: window.equipmentConnected ? window.ui.alpha(window.ui.ok, 0.16) : window.ui.surfaceHigh
                        UiIcon {
                            id: modernBtIcon
                            anchors.centerIn: parent
                            width: 24
                            height: 24
                            name: window.equipmentConnected ? "bluetooth_connected" : "bluetooth"
                            color: (window.equipmentConnected || blinkOn) ? window.ui.ok : window.ui.textMuted

                            // Searching for the equipment: the icon blinks green, in step with the classic icon -
                            // it flips on changeOfdevice (once a second), so no timer and no animation run, and one
                            // repaint a second at most. Only while the card is on the screen: a covered home page
                            // does not repaint
                            property bool blinkOn: false
                            Connections {
                                target: rootItem
                                function onChangeOfdevice() {
                                    modernBtIcon.blinkOn = modernBtIcon.visible && !window.equipmentConnected && !modernBtIcon.blinkOn
                                }
                            }
                        }
                        // No device yet: a tap searches right away instead of waiting for the next search
                        // (with a device connected bluetoothSearchNow() does nothing). With a device connected the tap
                        // looks for the chosen heart rate sensor again (reconnectHeartRateBelt() waits for the device),
                        // with none chosen for one to offer
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { rootItem.bluetoothSearchNow(); rootItem.reconnectHeartRateBelt(); }

                            // VoiceOver/TalkBack: a button that searches. The state is in the name: TalkBack (Qt 5.15)
                            // reads no description when the name is set
                            Accessible.role: Accessible.Button
                            // qsTr inside an expression takes the context "HomeForm" (the file name up to
                            // the first dot), lupdate writes "HomeForm.ui": the context is given explicitly
                            Accessible.name: qsTranslate("HomeForm.ui", "Bluetooth connection") + ": "
                                             + (window.equipmentConnected ? qsTranslate("HomeForm.ui", "Device connected")
                                                                          : qsTranslate("HomeForm.ui", "Device not connected"))
                            Accessible.description: window.equipmentConnected ? qsTranslate("HomeForm.ui", "Device connected")
                                                                              : qsTranslate("HomeForm.ui", "Device not connected")
                            Accessible.focusable: !window.modalOpen
                            Accessible.ignored: window.modalOpen
                            Accessible.onPressAction: { rootItem.bluetoothSearchNow(); rootItem.reconnectHeartRateBelt(); }
                        }
                    }
                }

                AbstractButton {
                    id: modernStart
                    visible: buttons.ready
                    // alone it takes the place of two buttons and the gap between them
                    width: buttons.moving ? 120 : (buttons.resumable ? 180 : 248)
                    height: 56
                    opacity: buttons.shown
                    onPressed: buttons.taken = buttons.settled()
                    onClicked: if (buttons.taken) start.clicked()
                    background: Rectangle {
                        radius: height / 2
                        // Steady green while stopped/paused ("Start"), accent while running ("Pause");
                        // the classic blinking startColor is not used here
                        color: rootItem.startIcon.indexOf("pause") >= 0 ? window.ui.accent : window.ui.a["green"]
                        opacity: modernStart.down ? 0.8 : 1
                    }
                    contentItem: Item {
                        Row {
                            anchors.centerIn: parent
                            spacing: 6
                            UiIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 26
                                height: 26
                                name: rootItem.startIcon.indexOf("pause") >= 0 ? "pause" : "play_arrow"
                                color: window.ui.accentInk
                                visible: rootItem.startIcon !== ""
                            }
                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                // At most what the pill has left beside the icon: with the elide on, a
                                // label with a long and a short variant ("Resume" in ru, de, cs ...)
                                // shows the first that fits, like the classic button
                                // (12 for both ends while paused: more of the word at a larger text)
                                width: Math.min(implicitWidth, modernStart.width - (buttons.resumable ? 12 : 24) - 26 - 6)
                                elide: Text.ElideRight
                                text: rootItem.startText
                                color: window.ui.accentInk
                                font.pixelSize: window.ui.fontBody
                                font.weight: Font.DemiBold
                                visible: text !== ""
                                // the button carries the name; this node gave the screen reader both
                                // variants ("Продолжить.Далее" in the emulator dump)
                                Accessible.ignored: true
                            }
                        }
                    }
                    Accessible.role: Accessible.Button
                    // only the long variant of the label (see the Label above)
                    Accessible.name: rootItem.startText.split("\u009C")[0]
                    Accessible.description: qsTr("Start workout")
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                    Accessible.onPressAction: if (buttons.settled()) start.clicked()
                }

                AbstractButton {
                    id: modernStop
                    visible: buttons.ready && (buttons.moving || buttons.resumable)
                    // narrower than Resume, the main button while paused
                    width: buttons.resumable ? 116 : 120
                    height: 56
                    opacity: buttons.shown
                    onPressed: buttons.taken = buttons.settled()
                    onClicked: if (buttons.taken) stop.clicked()
                    background: UiFrame {
                        radius: height / 2
                        fill: modernStop.down ? window.ui.surfaceHighest : window.ui.surfaceHigh
                        stroke: window.ui.alpha(window.ui.danger, 0.45)
                        strokeWidth: 1
                    }
                    contentItem: Item {
                        Row {
                            anchors.centerIn: parent
                            spacing: 6
                            UiIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 24
                                height: 24
                                name: "stop"
                                color: window.ui.danger
                            }
                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                text: rootItem.stopText
                                color: window.ui.textMain
                                font.pixelSize: window.ui.fontBody
                                font.weight: Font.DemiBold
                                // The whole word, or the icon alone when a large text or a long translation
                                // does not fit beside it. 12 for both ends: "Hentikan" (id) fits at 116 dp
                                visible: text !== "" && implicitWidth <= modernStop.width - 12 - 24 - 6
                                Accessible.ignored: true
                            }
                        }
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: rootItem.stopText
                    Accessible.description: qsTr("Stop workout")
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                    Accessible.onPressAction: if (buttons.settled()) stop.clicked()
                }

                // hidden while paused: Resume and Stop take its place
                AbstractButton {
                    id: modernLap
                    visible: buttons.ready && !buttons.resumable
                    width: 48
                    height: 56
                    enabled: rootItem.lap
                    opacity: (rootItem.lap ? 1 : 0.4) * buttons.shown
                    onPressed: buttons.taken = buttons.settled()
                    onClicked: if (buttons.taken) lap.clicked()
                    background: Rectangle {
                        anchors.centerIn: parent
                        width: 48
                        height: 48
                        radius: 24
                        color: modernLap.down ? window.ui.surfaceHighest : window.ui.surfaceHigh
                    }
                    contentItem: Item {
                        UiIcon {
                            anchors.centerIn: parent
                            width: 24
                            height: 24
                            name: "flag"
                            color: window.ui.textMain
                        }
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Lap")
                    Accessible.description: qsTr("Record a new lap")
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                    Accessible.onPressAction: if (modernLap.enabled && buttons.settled()) lap.clicked()
                }
            }
        }

        Row {
            id: row
            visible: !window.ui.modern
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            height: topBar.height - 20
            spacing: 5
            padding: 5

            Rectangle {
                width: 50
                height: row.height
					 color: settings.theme_background_color
                Accessible.ignored: true

                Column {
                    id: column
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: row.height
                    spacing: 0
                    padding: 0
                    Accessible.ignored: true

                    Rectangle {
                        width: 50
                        height: row.height
                        color: settings.theme_background_color
                        Accessible.ignored: true

                        Image {
                            anchors.verticalCenter: parent.verticalCenter
                            id: treadmill_connection
                            width: 48
                            height: row.height - 52
                            source: "icons/icons/bluetooth-icon.png"
                            enabled: rootItem.device
                            smooth: true

// VoiceOver accessibility: the MouseArea below is the button, read once
                            Accessible.ignored: true
                        }
                        ColorOverlay {
                            anchors.fill: treadmill_connection
                            source: treadmill_connection
                            color: treadmill_connection.enabled ? "#00000000" : "#B0D3d3d3"
                        }
                        // No device yet: a tap searches right away instead of waiting for the next search
                        // (with a device connected bluetoothSearchNow() does nothing). With a device connected the tap
                        // looks for the chosen heart rate sensor again (reconnectHeartRateBelt() waits for the device),
                        // with none chosen for one to offer
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { rootItem.bluetoothSearchNow(); rootItem.reconnectHeartRateBelt(); }

                            // VoiceOver/TalkBack: a button that searches. The state is in the name: TalkBack (Qt 5.15)
                            // reads no description when the name is set
                            Accessible.role: Accessible.Button
                            // qsTr inside an expression takes the context "HomeForm" in Qt 5.15 (QTBUG-106705,
                            // fixed in Qt 6.5), lupdate writes "HomeForm.ui": the context is given explicitly.
                            // window.equipmentConnected, not rootItem.device: with no equipment that getter flips on
                            // every read, the label said "connected" every other second, and the blinking of the
                            // icon above needs an odd number of bindings reading it (now one, its enabled)
                            Accessible.name: qsTranslate("HomeForm.ui", "Bluetooth connection") + ": "
                                             + (window.equipmentConnected ? qsTranslate("HomeForm.ui", "Device connected")
                                                                          : qsTranslate("HomeForm.ui", "Device not connected"))
                            Accessible.description: window.equipmentConnected ? qsTranslate("HomeForm.ui", "Device connected")
                                                                              : qsTranslate("HomeForm.ui", "Device not connected")
                            Accessible.focusable: !window.modalOpen
                            Accessible.ignored: window.modalOpen
                            Accessible.onPressAction: { rootItem.bluetoothSearchNow(); rootItem.reconnectHeartRateBelt(); }
                        }
                    }
                    Image {
                        anchors.horizontalCenter: parent.horizontalCenter
                        id: treadmill_signal
                        width: 24
                        height: row.height - 76
                        source: rootItem.signal
                        smooth: true
                        Accessible.ignored: true
                    }
                }
            }

            Rectangle {
                width: 120
                height: row.height
					 color: settings.theme_background_color
                Accessible.ignored: true

                RoundButton {
                    icon.source: rootItem.startIcon
                    icon.height: row.height - 54
                    icon.width: 46
                    text: rootItem.startText
                    // fixed width: keep the size it had before the Text size setting
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.appFontPx; restoreMode: Binding.RestoreBindingOrValue }
                    enabled: true
                    id: start
                    width: 120
                    height: row.height - 4

                    // VoiceOver accessibility — ignored when parent is disabled (drawer open)
                    Accessible.role: Accessible.Button
                    // the label may hold a long and a short variant (U+009C between them, the
                    // button shows the one that fits): the screen reader gets only the long one
                    Accessible.name: rootItem.startText.split("\u009C")[0]
                    Accessible.description: qsTr("Start workout")
                    Accessible.focusable: page.enabled && !window.modalOpen
                    Accessible.ignored: !page.enabled || window.modalOpen
                    Accessible.onPressAction: start.clicked()
                }
                ColorOverlay {
                    anchors.fill: start
                    source: start
                    color: rootItem.startColor
                    enabled: rootItem.startColor === "red" ? true : false
                }
            }

            Rectangle {
                width: 120
                height: row.height
					 color: settings.theme_background_color
                Accessible.ignored: true

                RoundButton {
                    icon.source: rootItem.stopIcon
                    icon.height: row.height - 54
                    icon.width: 46
                    text: rootItem.stopText
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.appFontPx; restoreMode: Binding.RestoreBindingOrValue }
                    enabled: true
                    id: stop
                    width: 120
                    height: row.height - 4

                    // VoiceOver accessibility — ignored when parent is disabled (drawer open)
                    Accessible.role: Accessible.Button
                    Accessible.name: rootItem.stopText
                    Accessible.description: qsTr("Stop workout")
                    Accessible.focusable: page.enabled && !window.modalOpen
                    Accessible.ignored: !page.enabled || window.modalOpen
                    Accessible.onPressAction: stop.clicked()
                }
                ColorOverlay {
                    anchors.fill: stop
                    source: stop
                    color: rootItem.stopColor
                    enabled: rootItem.stopColor === "red" ? true : false
                }
            }

            Rectangle {
                id: item2
                width: 50
                height: row.height
					 color: settings.theme_background_color
                Accessible.ignored: true

                RoundButton {
                    anchors.verticalCenter: parent.verticalCenter
                    id: lap
                    width: 48
                    height: row.height - 52
                    icon.source: "icons/icons/lap.png"
                    icon.width: 48
                    icon.height: 48
                    enabled: rootItem.lap
                    smooth: true

                    // VoiceOver accessibility — ignored when parent is disabled (drawer open)
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Lap")
                    Accessible.description: qsTr("Record a new lap")
                    Accessible.focusable: page.enabled && !window.modalOpen && rootItem.lap
                    Accessible.ignored: !page.enabled || window.modalOpen
                    Accessible.onPressAction: if (lap.enabled) lap.clicked()
                }
                ColorOverlay {
                    anchors.fill: lap
                    source: lap
                    color: lap.enabled ? "#00000000" : "#B0D3d3d3"
                }
            }
        }

        Row {
            id: row1
            width: parent.width
            anchors.bottom: row.bottom
            // a bigger text grows down into the gap above the tiles, not up into the buttons
            anchors.bottomMargin: window.textScale !== 1 ? -10 - Math.round(statusLabel.height * (1 - 1 / window.textScale)) : -10

            Label {
                id: statusLabel
                // A Label of Qt Quick Controls 2 is accessible by itself (its text is its name): like the
                // buttons of the page, the texts below leave the accessibility tree under the open side menu
                Accessible.ignored: window.modalOpen
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                // the search status may have two lines ("<device> found" and the countdown): the line
                // grows upwards, so they are set closer to keep the first one off the buttons
                horizontalAlignment: Text.AlignHCenter
                lineHeight: text.indexOf("\n") >= 0 ? 0.8 : 1
                // the line about Nearby devices is long in some languages: with a big text it wraps, between
                // the signal bars under the Bluetooth icon (42 from the edge of the icons) and the same place on the right
                width: page.bluetoothOff ? Math.min(implicitWidth, row.width - 2 * (42 + 6)) : undefined
                wrapMode: page.bluetoothOff ? Text.WordWrap : Text.NoWrap
                // "Connecting..." is the untranslated start value of homeform::m_info, kept until a device
                // is found by name or a workout is loaded: shown as the search, or as connected, as in the
                // drawer header and the modern status line. window.equipmentConnected, not rootItem.device:
                // see the Bluetooth icon above
                text: page.searchStatus !== "" ? page.searchStatus
                      : rootItem.info !== "Connecting..." ? rootItem.info
                      : window.equipmentConnected ? qsTranslate("HomeForm.ui", "Device connected")
                      : qsTranslate("homeform", "Searching for the device...")
                visible: !window.ui.modern
            }
        }

        // Modern status line: signal bars and the device status on one line
        Loader {
            id: modernInfo
            // Made only in the modern look, as the controls above
            active: page.modernControlsShown
            // Over the empty state only the last device found and the time to the next search
            // ("HRM-Pro found" and "Next search in 12 s" under it): its heading says the rest
            // ("Looking for your equipment"); a stopped search is said by the heading too
            // ("Equipment not found" and what to do), so the line is not shown then. The line has
            // its own place under the buttons, so it comes and goes without moving the page
            readonly property bool countdown: !page.searchStopped && page.searchStatus !== ""
                                              && page.searchStatus !== qsTranslate("homeform", "Searching for the device...")
            // with the top bar off it is not shown either: its place is under the controls.
            // It is the state of the buttons, so it stays with them while the tiles scroll
            visible: page.modernControlsShown && page.modernInfoShown && (!modernEmpty.visible || countdown)
            anchors.horizontalCenter: parent.horizontalCenter
            // 8 dp from the buttons to the letters; a second line grows down (see modernTilesTop)
            anchors.top: modernRow.bottom
            anchors.topMargin: 5
            sourceComponent: Row {
                readonly property int lines: modernStatus.lineCount
                spacing: 8

                // Bluetooth is off: a warning, not an error (the user switched it off), drawn here
                // because the app font has no warning sign
                Rectangle {
                    id: offMark
                    visible: page.bluetoothOff
                    anchors.verticalCenter: parent.verticalCenter
                    // follows the size of the sign: 16 at 100 % text, the "!" stays inside at 170 %
                    width: Math.round(window.ui.fontCaption * 1.25)
                    height: width
                    radius: width / 2
                    color: window.ui.warning
                    Accessible.ignored: true
                    Label {
                        anchors.centerIn: parent
                        text: "!"
                        color: window.ui.warningInk
                        font.pixelSize: window.ui.fontCaption
                        font.bold: true
                        // Qt 5.15 lifts the children of an ignored item into the tree: the sign has to
                        // be ignored itself, the status text next to it says the words
                        Accessible.ignored: true
                    }
                }
                Image {
                    visible: !modernEmpty.visible
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20
                    height: 13
                    fillMode: Image.PreserveAspectFit
                    source: rootItem.signal
                    smooth: true
                    Accessible.ignored: true
                    // The bars are white: on a light page paint them in the text colour
                    layer.enabled: !window.ui.dark
                    layer.effect: ColorOverlay { color: window.ui.textMuted }
                }
                Label {
                    id: modernStatus
                    Accessible.ignored: window.modalOpen
                    anchors.verticalCenter: parent.verticalCenter
                    // "Connecting..." is the untranslated start value of homeform::m_info: before the
                    // first search it means the same as the search status
                    text: page.searchStatus !== "" ? page.searchStatus : (rootItem.info === "Connecting..." ? qsTranslate("homeform", "Searching for the device...") : rootItem.info)
                    // A long workout name stays one line (the tiles start under one line) and
                    // ends with "…" inside the page margins, the signal bars (and the Bluetooth-off
                    // mark) beside it. Qt elides one-line text only, so the two short lines of the
                    // search stay as they are
                    readonly property real room: page.width - 2 * window.contentSideMargin - 28 - (page.bluetoothOff ? offMark.width + 8 : 0)
                    width: Math.min(modernStatusUnwrapped.implicitWidth, room)
                    elide: Text.ElideRight
                    // the line about Nearby devices says what to do: with a big text it wraps
                    wrapMode: page.bluetoothOff ? Text.WordWrap : Text.NoWrap
                    // A wrapped Text of Qt 5 adds up the widths of its lines in implicitWidth: two short
                    // lines would stand apart from the mark. This one has the width of the longest line
                    Text {
                        id: modernStatusUnwrapped
                        visible: false
                        text: parent.text
                        font: parent.font
                        Accessible.ignored: true
                    }
                    horizontalAlignment: Text.AlignHCenter
                    // two lines ("<device> found" and the countdown) grow down, set closer
                    lineHeight: text.indexOf("\n") >= 0 ? 0.8 : 1
                    color: page.bluetoothOff ? window.ui.warning : window.ui.textMuted
                    font.pixelSize: window.ui.fontCaption
                }
            }
        }

        Label {
            id: lblHelp
            Accessible.ignored: window.modalOpen
            width: parent.width
            leftPadding: window.contentSideMargin
            rightPadding: window.contentSideMargin
            anchors.top: row1.bottom
            anchors.topMargin: 30
            text: qsTr("This app should automatically connect to your bike, treadmill, or rower.\n\nIf it doesn't, check that:\n- the Echelon/Domyos app is closed while QZ is running\n- Bluetooth and Bluetooth permissions are enabled\n- your equipment is turned on before starting QZ\n- you have restarted your device\n\nIf your bike or treadmill disconnects every 30 seconds, disable the Virtual Device setting in the left bar.\n\nFor help, contact roberto.viola83@gmail.com.\n\nHave a nice ride!\n\nQZ disclaims liability for incidental or consequential damages and assumes no responsibility for any loss or damage caused by use or misuse of the app.\n\nRoberto Viola")
            wrapMode: Label.WordWrap
            // The look first: the hidden one then never reads rootItem, which is not there yet
            // in the first second (see main.qml rootReady) and would leave both shown
            visible: !window.ui.modern && rootItem.labelHelp
        }

        // Modern look: while nothing is connected, a short "searching" state instead of the
        // wall of text, and a short checklist cut from the same help text (already translated)
        Loader {
            id: modernEmpty
            // Made only in the modern look before the first connection
            active: window.ui.modern && rootItem.labelHelp
            visible: active
            // The scroll area starts 8 dp under the place of the two lines of the search status, as
            // the status starts 8 dp under the buttons: the scrolled checklist is cut under the
            // status, not in the middle of the empty space. Over this state the status changes
            // with every search: two lines ("<device> found" and the countdown, the second 0.8 of
            // a line lower), one line, or none (e.g. searching with nothing found yet).
            // The place of the two lines is kept in all of them, so the page does not move; with
            // one line or none the cut is further below what is shown. 1.8 lines + 5: 5 and the
            // room under the letters of the second line make the 8 dp, as 13 makes 16 in
            // modernTilesTop. With the top bar off - 24 dp under row1. Only the line about Nearby devices, wrapped
            // with a big text, has more than two: it stays, and the page starts lower by the lines over two
            readonly property int statusLines: Math.max(2, modernInfo.item ? modernInfo.item.lines : 0)
            readonly property real edgeTop: page.modernControlsShown ? modernInfo.y + (0.2 + 0.8 * statusLines) * statusLine.height + 5
                                                                     : row1.y + row1.height + 24
            y: edgeTop
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width - 2 * window.contentSideMargin, 560)
            height: page.height - edgeTop
            sourceComponent: Flickable {
                contentHeight: emptyColumn.height + 24
                // The support button "?" shows mostly in this state ("No device connected"): room for
                // it under the checklist, as under the tiles (Home.qml), eased when it goes
                bottomMargin: window.supportHelpShown ? 56 + 16 : 0
                Behavior on bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                // A thin bar while the checklist moves (a large text, landscape), at the screen edge, not
                // over the card: the list is at most 560 wide and centred. Qt places the bar only when its
                // parent is the flickable, so x, y and height are set here (the loader's box)
                ScrollIndicator.vertical: ScrollIndicator {
                    visible: modernEmpty.visible
                    parent: modernEmpty.parent
                    x: mirrored ? 0 : parent.width - width
                    y: modernEmpty.y
                    height: modernEmpty.height
                }

                // qsTr inside an expression looks the text up under the context "HomeForm" (the file
                // name up to the first dot), while lupdate writes "HomeForm.ui": the context is given
                // explicitly
                Column {
                    id: emptyColumn
                    width: parent.width
                    spacing: 12
                    // The stopped search says what to do: tap the Bluetooth icon in the row of the
                    // controls. With the top bar off there is no such icon, the texts stay as before
                    readonly property bool stopped: page.searchStopped && page.modernControlsShown

                    // Bluetooth is off or not allowed: no Bluetooth search runs, these two texts would
                    // be wrong. The status line above (not shown with the top bar off) says why, and
                    // the checklist moves up to it
                    Label {
                        Accessible.ignored: window.modalOpen
                        visible: !page.bluetoothOff
                        width: parent.width
                        // At rest the heading letters are about 24 dp under the place of the two
                        // status lines (8 dp inside a group, 24 between sections): 8 dp from the
                        // status to the edge of the area, this padding and the room above the
                        // capitals make the 24. It scrolls with the heading
                        topPadding: page.modernControlsShown ? 11 : 4
                        text: emptyColumn.stopped ? qsTranslate("HomeForm.ui", "Equipment not found")
                                                 : qsTranslate("HomeForm.ui", "Looking for your equipment…")
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        color: window.ui.textMain
                        font.pixelSize: window.ui.fontTitle
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Accessible.ignored: window.modalOpen
                        visible: !page.bluetoothOff
                        width: parent.width
                        text: emptyColumn.stopped ? qsTranslate("HomeForm.ui", "Turn on your bike, treadmill or rower, then tap the Bluetooth icon at the top to search again.")
                                                 : qsTranslate("HomeForm.ui", "Turn on your bike, treadmill or rower: QZ connects to it automatically.")
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        color: window.ui.textMuted
                        font.pixelSize: window.ui.fontLabel
                    }

                    Item { width: 1; height: 8 }

                    // "Not connecting?": a short checklist, always open, cut from the old help text
                    // (already translated): the numbered checks and the hint about the virtual device,
                    // then the rest (the e-mail, the disclaimer, the author) in small muted text.
                    // Without the lead sentence (the subtitle says it) and the bold "If it doesn't,
                    // please check" (the heading says it)
                    Rectangle {
                        width: parent.width
                        height: helpColumn.height + 32
                        radius: 16
                        color: window.ui.surface

                        // [checks, rest]
                        readonly property var helpParts: {
                            var t = lblHelp.text
                            var b = t.indexOf("<b>")
                            if (b < 0)
                                return [t, ""]
                            t = t.substring(b)
                            var br = t.indexOf("<br>")
                            if (br < 0)
                                return [t, ""]
                            t = t.substring(br + 4)
                            var p1 = t.indexOf("<br><br>")
                            var p2 = p1 < 0 ? -1 : t.indexOf("<br><br>", p1 + 8)
                            if (p2 < 0)
                                return [t, ""]
                            // The disclaimer is broken into short lines by hand for the wide
                            // classic page: here it wraps by itself, so its line breaks become spaces
                            var rest = t.substring(p2 + 8)
                            var i1 = rest.indexOf("<i>")
                            var i2 = i1 < 0 ? -1 : rest.indexOf("</i>", i1 + 3)
                            if (i2 >= 0) {
                                var x = rest.substring(i1 + 3, i2)
                                var breaks = ["<br>", "<br/>", "<br />", "<br/ >"]
                                for (var k = 0; k < breaks.length; k++)
                                    x = x.split(breaks[k]).join(" ")
                                rest = rest.substring(0, i1 + 3) + x + rest.substring(i2)
                            }
                            return [t.substring(0, p2), rest]
                        }

                        Column {
                            id: helpColumn
                            x: 16
                            y: 16
                            width: parent.width - 32
                            spacing: 8

                            Row {
                                spacing: 10
                                UiIcon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 20
                                    height: 20
                                    name: "help"
                                    color: window.ui.textMuted
                                }
                                Label {
                                    Accessible.ignored: window.modalOpen
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: qsTr("Not connecting?")
                                    color: window.ui.textMain
                                    font.pixelSize: window.ui.fontLabel
                                    font.weight: Font.Medium
                                }
                            }

                            Label {
                                Accessible.ignored: window.modalOpen
                                width: parent.width
                                text: helpColumn.parent.helpParts[0]
                                textFormat: Text.StyledText
                                wrapMode: Text.WordWrap
                                color: window.ui.textMuted
                                font.pixelSize: window.ui.fontCaption
                                lineHeight: 1.1
                            }

                            Label {
                                Accessible.ignored: window.modalOpen
                                visible: text !== ""
                                width: parent.width
                                topPadding: 4
                                text: helpColumn.parent.helpParts[1]
                                textFormat: Text.StyledText
                                wrapMode: Text.WordWrap
                                color: window.ui.textMuted
                                opacity: 0.75
                                font.pixelSize: window.ui.fontCaption
                                lineHeight: 1.1
                            }
                        }
                    }
                }
            }
        }
    }
}

/*##^##
Designer {
    D{i:0;autoSize:true;formeditorZoom:0.6600000262260437;height:480;width:640}
}
##^##*/

