import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.12
import QtGraphicalEffects 1.12
import QtQuick.Window 2.12
import Qt.labs.settings 1.0
import Qt.labs.platform 1.1
import QtMultimedia 5.15
import AndroidStatusBar 1.0
import "TileLayout.js" as TileLayout

HomeForm {
    id: homePage
    objectName: "home"
    // Modern look: rootItem comes from C++ only after main.qml is loaded (main.cpp). Until
    // then every binding on it fails and leaves its default, visible, so the first frames
    // drew the classic help text and the unstyled buttons over the searching state. The
    // content waits for it, the background is drawn at once
    contentItem.visible: !window.ui.modern || typeof rootItem !== "undefined"
    // Modern look: the line under Start/Stop only while it names a loaded workout or the search.
    // "<device> found" (homeform.cpp) is in the drawer header already; the signal bars go with
    // the line
    modernInfoShown: {
        // The search for the equipment ("Next search in 12 s") is not in the drawer
        if (searchStatus !== "")
            return true
        if (typeof rootItem === "undefined" || !rootItem || !rootItem.info)
            return false
        // "Connecting..." is the start value of homeform::m_info, kept by equipment that does not
        // write its own status (the fake devices): connected, the drawer header says "Device
        // connected", and the line would read "Searching for the device..." beside the green card
        if (rootItem.info === "Connecting..." && window.equipmentConnected)
            return false
        // info is "<device> found" (translated) once the device is found, or the name of a loaded
        // workout: homeform says which, the translated text cannot be matched
        return !rootItem.infoDeviceFound
    }
    background: Rectangle {
        anchors.fill: parent
        width: parent.fill
        height: parent.fill
        color: window.ui.modern ? window.ui.bg : settings.theme_background_color

        // VoiceOver accessibility - ignore decorative background
        Accessible.role: Accessible.Pane
        Accessible.ignored: true
    }
    // The Start/Stop row is the header of the grid (gridView below), so it scrolls with
    // the tiles as one page. It spans the page, not just the grid, so its buttons stay centred
    topBar.x: -gridView.x
    topBar.width: gridBox.width
    // Below the room for the toolbar, which hangs over the top of the grid
    topBar.y: gridView.barRoom

    signal start_clicked;
    signal stop_clicked;
    signal lap_clicked;
    signal peloton_start_workout;
    signal peloton_abort_workout;
    signal plus_clicked(string name)
    signal minus_clicked(string name)
    signal largeButton_clicked(string name)

    function editRequiredSpeedGoal(index) {
        speedGoalPopup.goalIndex = index
        var factor = rootItem.requiredSpeedUsesMiles() ? 0.621371 : 1
        averageField.text = ((index === 2 ? rootItem.requiredSpeedTargetAverageKmh2() : index === 3 ? rootItem.requiredSpeedTargetAverageKmh3() : rootItem.requiredSpeedTargetAverageKmh()) * factor).toFixed(1)
        durationField.text = (index === 2 ? rootItem.requiredSpeedTargetDurationMinutes2() : index === 3 ? rootItem.requiredSpeedTargetDurationMinutes3() : rootItem.requiredSpeedTargetDurationMinutes()).toString()
        speedGoalPopup.open()
    }
    UiPopup {
        id: speedGoalPopup
        property int goalIndex: 1
        objectName: "requiredSpeedGoalPopup"
        parent: Overlay.overlay
        modernRadius: 28
        readonly property real roomTop: 12 + window.getTopPadding()
        readonly property real roomBottom: 12 + window.getBottomPadding()
        readonly property real roomLeft: window.getLeftPadding()
        readonly property real roomRight: window.getRightPadding()
        x: Math.round(roomLeft + (parent.width - roomLeft - roomRight - width) / 2)
        y: Math.round(roomTop + (parent.height - roomTop - roomBottom - height) / 2)
        width: Math.min(420, parent.width - roomLeft - roomRight - 32)
        height: Math.min(goalColumn.implicitHeight + topPadding + bottomPadding, parent.height - roomTop - roomBottom)
        padding: 20
        modal: true
        focus: true
        contentItem: Flickable {
            contentHeight: goalColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: goalColumn
                width: parent.width
                spacing: 10
                Label {
                    width: parent.width
                    text: qsTr("Required Speed Goal")
                    font.pixelSize: speedGoalPopup.modern ? window.ui.fontTitle : window.fontPx(18)
                    font.weight: Font.DemiBold
                    color: window.ui.ink(Material.foreground)
                    wrapMode: Text.WordWrap
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Label {
                    width: parent.width
                    text: qsTr("Target average (%1/h)").arg(rootItem.requiredSpeedUsesMiles() ? "mi" : "km")
                    color: window.ui.ink(Material.foreground)
                    wrapMode: Text.WordWrap
                }
                UiTextField {
                    id: averageField
                    objectName: "requiredSpeedAverageField"
                    width: parent.width
                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                    Accessible.name: qsTr("Target average speed") + ": " + text
                }
                Label {
                    width: parent.width
                    text: qsTr("Total duration (minutes)")
                    color: window.ui.ink(Material.foreground)
                    wrapMode: Text.WordWrap
                }
                UiTextField {
                    id: durationField
                    objectName: "requiredSpeedDurationField"
                    width: parent.width
                    inputMethodHints: Qt.ImhDigitsOnly
                    Accessible.name: qsTr("Total duration in minutes") + ": " + text
                }
                Label {
                    width: parent.width
                    text: qsTr("Advisory only. Does not change treadmill speed.")
                    color: speedGoalPopup.modern ? window.ui.textMuted : Material.foreground
                    wrapMode: Text.WordWrap
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8
                    UiButton {
                        text: qsTr("Cancel")
                        cardSurface: true
                        onClicked: speedGoalPopup.close()
                    }
                    UiButton {
                        text: qsTr("Save")
                        objectName: "requiredSpeedSave"
                        highlighted: true
                        enabled: {
                            var avg = Number(averageField.text.replace(",", "."))
                            var factor = rootItem.requiredSpeedUsesMiles() ? 0.621371 : 1
                            var mins = Number(durationField.text)
                            return isFinite(avg) && avg > 0 && avg / factor <= 1000 &&
                                   isFinite(mins) && mins >= 1 && mins <= 1439 && Math.floor(mins) === mins
                        }
                        onClicked: {
                            var factor = rootItem.requiredSpeedUsesMiles() ? 0.621371 : 1
                            var avg = Number(averageField.text.replace(",", ".")) / factor
                            var duration = Number(durationField.text)
                            if (speedGoalPopup.goalIndex === 2) rootItem.configureRequiredSpeedTarget2(avg, duration)
                            else if (speedGoalPopup.goalIndex === 3) rootItem.configureRequiredSpeedTarget3(avg, duration)
                            else rootItem.configureRequiredSpeedTarget(avg, duration)
                            speedGoalPopup.close()
                        }
                    }
                }
            }
        }
    }


    // Tile buttons. With Auto Resistance off the Resistance and Target R. tiles and the resistance presets
    // would do nothing on a bike or a rower, the speed and inclination tiles on a treadmill: the rider is asked
    // until Apply, then not again until Auto Resistance is toggled (homeform::resistanceTilePressed)
    function tileButtonPressed(kind, name) {
        // Modern look, edit mode: the buttons of the tiles are dimmed and do nothing. A finger never
        // reaches them (loc takes the presses), but a screen reader calls Accessible.onPressAction,
        // which does not look at enabled
        if (editMode)
            return
        var result = rootItem.resistanceTilePressed(kind, name)
        if (result === 2) {
            autoResistanceOffDialog.kind = kind
            autoResistanceOffDialog.name = name
            // the modern look asks with its own question card, the classic look with the popup below
            autoResistanceOffDialog.answered = false
            if (window.ui.modern)
                autoResistanceOffCard.open()
            else
                autoResistanceOffDialog.open()
        } else if (result === 0) {
            if (kind === "plus")
                plus_clicked(name)
            else if (kind === "minus")
                minus_clicked(name)
            else
                largeButton_clicked(name)
        }
    }

    Settings {
        id: settings
        Component.onCompleted: window.retakeSettingsSnapshot(settings)
        property real ui_zoom: 100.0
        property bool theme_tile_icon_enabled: true
        property string theme_tile_background_color: "#303030"
        property string theme_background_color: "#303030"
        property bool theme_tile_shadow_enabled: true
        property string theme_tile_shadow_color: "#9C27B0"
        property int theme_tile_secondline_textsize: 12
        property bool skipLocationServicesDialog: false
        property bool trainprogram_sound_on_segment: false
    }

    // The settings page writes through its own Settings copy, and a copy reads the stored values
    // only when it is created, so the tile size and the tile colors waited for a restart (#466).
    // The settings page sends each new value here (settings.qml), and it is set in both copies.
    // Assigning one key makes Qt.labs.settings write the whole copy back, so every key of these
    // copies that the settings page can change is sent, and none of them is left stale.
    Connections {
        target: window
        function onTileSettingChanged(key, value) {
            if (settings[key] !== undefined && settings[key] !== value) {
                // skipLocationServicesDialog is written back too. homeform.cpp resets it when the
                // GPS is on (Android), after this copy has read it: apply the same rule here
                if (Qt.platform.os === "android" && typeof rootItem !== "undefined" && rootItem.locationServices())
                    settings.skipLocationServicesDialog = false
                settings[key] = value
            }
            if (homeFormSettings[key] !== undefined && homeFormSettings[key] !== value)
                homeFormSettings[key] = value
        }
    }

    SoundEffect {
        id: trainingProgramSegmentSound
        source: "qrc:/sounds/training-program-segment.wav"
        volume: 0.9
    }

    Connections {
        target: rootItem
        onTrainingProgramIntervalSoundRequested: trainingProgramSegmentSound.play()
    }

    Connections {
        target: rootItem
        function onSensorConnectedSoundRequested() { trainingProgramSegmentSound.play() }
    }

    UiMessageDialog {
        id: messagePelotonAskStart
        text: qsTr("Peloton Workout in progress")
        informativeText: qsTr("Do you want to follow the resistance? ") + rootItem.pelotonProvider
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: {rootItem.pelotonAskStart = false; peloton_start_workout();}
        onNoClicked: {rootItem.pelotonAskStart = false; peloton_abort_workout();}
        visible: rootItem.pelotonAskStart
    }

    UiNotice {
        id: popupLap
        text: qsTr("New lap started!")
    }

    UiMessageDialog {
        id: stopConfirmationDialog
        text: qsTr("Stop Workout")
        informativeText: qsTr("Do you really want to stop the current workout?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        yesText: qsTr("Stop")
        noText: qsTr("Cancel")
        destructive: true
        // Only a modern Stop needs a synchronous dismissal. Exclude
        // both the card and its dimmer from the window grab, without postponing
        // the normal Stop flow: saving the workout can open Health Connect on
        // Android before an asynchronous post-stop capture would run.
        property bool closeForCapture: false
        dim: modern && !closeForCapture
        function closeAndStop() {
            // The native dialog of the classic look can still deliver a tap made meanwhile
            answered = true;
            if (modern) {
                var previousExit = exit;
                closeForCapture = true;
                try {
                    exit = null;
                    close();
                    stop_workout();
                } finally {
                    exit = previousExit;
                    closeForCapture = false;
                }
            } else {
                close();
                stop_workout();
            }
        }
        onYesClicked: inner_stop()
        onNoClicked: close()
    }

    // The same question in the modern look: its standard question card, the answers go to the popup below
    UiMessageDialog {
        id: autoResistanceOffCard
        title: qsTr("Auto Resistance is off")
        text: autoResistanceOffDialog.explanation
        buttons: (MessageDialog.Yes | MessageDialog.No | MessageDialog.Cancel)
        yesText: qsTr("Apply")
        noText: qsTr("Enable Auto Resistance")
        cancelText: qsTr("Cancel")
        onYesClicked: autoResistanceOffDialog.answer("apply")
        onNoClicked: autoResistanceOffDialog.answer("enable")
        onCancelClicked: autoResistanceOffDialog.answer("cancel")
    }

    // Asked on the first Resistance / Target R. / resistance preset press with Auto Resistance off (on a
    // treadmill: speed, inclination and their presets).
    // The platform MessageDialog only has standard button texts, so this is a Popup that looks like it.
    Popup {
        id: autoResistanceOffDialog
        property string kind: ""
        property string name: ""
        // a bike and a rower are asked about the resistance tiles only, a treadmill about speed and inclination
        readonly property string explanation: name.indexOf("resistance") !== -1
            ? qsTr("QZ is not changing the resistance now. Apply: levels from the Resistance, Target R. and preset tiles take effect while Auto Resistance stays off. Commands from apps (for example Zwift) are still ignored.")
            : qsTr("QZ is not changing the speed and the inclination now. Apply: the speed and inclination tiles, presets included, take effect while Auto Resistance stays off. Commands from apps (for example Zwift) are still ignored.")
        parent: Overlay.overlay
        // the overlay also covers the system bars (edge to edge): keep the dialog clear of them
        readonly property real roomLeft: window.getLeftPadding()
        readonly property real roomRight: window.getRightPadding()
        readonly property real roomTop: 12 + window.getTopPadding()
        readonly property real roomBottom: 12 + window.getBottomPadding()
        x: Math.round(roomLeft + (parent.width - roomLeft - roomRight - width) / 2)
        y: Math.round(roomTop + (parent.height - roomTop - roomBottom - height) / 2)
        width: Math.min(Math.round((parent.width - roomLeft - roomRight) * 0.87), 560)
        modal: true
        focus: true
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        // the chart under the tiles is a native view over it (main.qml, popupsOverNativeViews)
        onAboutToHide: window.popupOverNativeViewsHidden(this)
        Component.onDestruction: window.popupOverNativeViewsHidden(this)
        // opened only in the classic look (the modern look asks with autoResistanceOffCard)
        background: Rectangle {
            visible: !window.ui.modern
            color: "#f5f5f5"
        }

        // the buttons stay tappable during the closing animation: one answer per opening
        property bool answered: false
        onAboutToShow: {
            answered = false
            window.popupOverNativeViewsShown(this)
        }

        function answer(action) {
            if (answered)
                return
            answered = true
            close()
            console.log("auto resistance off question: " + action + " " + kind + " " + name)
            if (action === "apply") {
                rootItem.applyResistanceTileWithAutoResistanceOff(kind, name)
            } else if (action === "enable") {
                rootItem.autoResistance = true
                tileButtonPressed(kind, name)
            }
        }

        // a big text size or a low landscape screen: the content scrolls instead of leaving the screen
        height: Math.min(implicitHeight, parent.height - roomTop - roomBottom)
        contentItem: Flickable {
            visible: !window.ui.modern
            implicitHeight: autoResistanceOffColumn.implicitHeight
            contentHeight: autoResistanceOffColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}

            Column {
                id: autoResistanceOffColumn
                width: autoResistanceOffDialog.availableWidth
                Label {
                    width: parent.width
                    leftPadding: 6
                    rightPadding: 6
                    topPadding: 8
                    text: qsTr("Auto Resistance is off")
                    color: "black"
                    font.pixelSize: window.fontPx(18)
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Label {
                    width: parent.width
                    leftPadding: 6
                    rightPadding: 6
                    topPadding: 10
                    bottomPadding: 10
                    text: autoResistanceOffDialog.explanation
                    color: "black"
                    font.pixelSize: window.fontPx(18)
                    wrapMode: Text.Wrap
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
                Repeater {
                    model: [
                        { "action": "apply", "label": qsTr("Apply") },
                        { "action": "enable", "label": qsTr("Enable Auto Resistance") },
                        { "action": "cancel", "label": qsTr("Cancel") }
                    ]
                    delegate: Button {
                        id: answerButton
                        width: parent.width
                        height: window.fontPx(48)
                        // Material keeps a band above and below the background: no gap to the separator
                        topInset: 0
                        bottomInset: 0
                        flat: true
                        text: modelData.label
                        background: Rectangle {
                            color: answerButton.down ? "#dcdcdc" : "#f1f1f1"
                            Rectangle {
                                width: parent.width
                                height: 1
                                color: "#dcdcdc"
                            }
                        }
                        contentItem: Text {
                            text: answerButton.text
                            color: "black"
                            font.pixelSize: window.fontPx(18)
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        onClicked: autoResistanceOffDialog.answer(modelData.action)
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                        Accessible.onPressAction: autoResistanceOffDialog.answer(modelData.action)
                    }
                }
            }
        }
    }

    // Optional post-workout popup (settings.rpe_feel_popup_enabled) asking for perceived exertion
    // and how the user felt. Saving the FIT file (rootItem.finalizeFitSave) is suspended until this
    // popup is answered, so the values can be embedded in the FIT file before it's written/uploaded.
    UiPopup {
        id: rpeFeelPopup
        parent: Overlay.overlay

        x: Math.round((parent.width - width) / 2)
        y: Math.round((parent.height - height) / 2)
        // Modern: a card that fits a phone in portrait (420 is wider than most of them) and as
        // tall as its content; classic: the fixed size as before, and with a bigger text as wide
        // as the screen allows, as tall as the content (Skip/Save fell out)
        width: modern ? Math.min(parent.width - 48, 440)
            : window.textScale !== 1 ? Math.min(420, parent.width - 32) : 420
        height: modern ? rpeColumn.implicitHeight + 2 * 16 + topPadding + bottomPadding
            : window.textScale !== 1
            ? Math.min(parent.height - 40, Math.max(340, rpeColumn.implicitHeight + 32 + topPadding + bottomPadding))
            : 340
        modal: true
        focus: true
        palette.text: "white"
        closePolicy: Popup.NoAutoClose

        // Unlike the classic Stop confirmation, this is a QML popup in
        // both looks. Remove its card and scrim synchronously before the
        // existing FIT/save-screenshot sequence (no deferred window grab).
        property bool closeForCapture: false
        dim: !closeForCapture
        function completeWorkout(rpe, feel) {
            var previousExit = exit;
            closeForCapture = true;
            try {
                exit = null;
                close();
                rootItem.finalizeFitSave(rpe, feel);
                finish_stop();
            } finally {
                exit = previousExit;
                closeForCapture = false;
                window.workoutRatingPending = false;
            }
        }

        property int selectedRpe: 5
        property int selectedFeel: 50
        readonly property var rpeLabels: [
            qsTr("Rest"), qsTr("Very Light"), qsTr("Light"), qsTr("Moderate"),
            qsTr("Somewhat Hard"), qsTr("Hard"), qsTr("Harder"), qsTr("Very Hard"),
            qsTr("Very Very Hard"), qsTr("Extremely Hard"), qsTr("Maximum Effort")
        ]

        Column {
            id: rpeColumn
            anchors.fill: parent
            anchors.margins: 16
            spacing: 14

            Label {
                text: qsTr("How was this workout?")
                // Modern: the title of UiMessageDialog
                font.weight: rpeFeelPopup.modern ? Font.DemiBold : Font.Bold
                font.pixelSize: rpeFeelPopup.modern ? window.ui.fontTitle : window.fontPx(18)
                color: window.ui.ink(Material.foreground)
                width: parent.width
                wrapMode: Text.WordWrap
            }

            Label {
                text: qsTr("Perceived Exertion (RPE): ") + rpeFeelPopup.selectedRpe + " - " + rpeFeelPopup.rpeLabels[rpeFeelPopup.selectedRpe]
                width: parent.width
                wrapMode: Text.WordWrap
                color: window.ui.ink(Material.foreground)
            }

            Slider {
                id: rpeSlider
                // as the label above: the value and its word ("5 - Hard")
                Accessible.name: qsTr("Perceived Exertion (RPE): ") + Math.round(value) + " - " + rpeFeelPopup.rpeLabels[Math.round(value)]
                width: parent.width
                from: 0
                to: 10
                stepSize: 1
                value: rpeFeelPopup.selectedRpe
                onValueChanged: rpeFeelPopup.selectedRpe = value
            }

            Label {
                text: qsTr("How did you feel?")
                width: parent.width
                wrapMode: Text.WordWrap
                color: window.ui.ink(Material.foreground)
            }

            UiComboBox {
                id: feelCombo
                Accessible.name: qsTr("How did you feel?") + " " + displayText
                width: parent.width
                model: [qsTr("Very Bad"), qsTr("Bad"), qsTr("OK"), qsTr("Good"), qsTr("Very Good")]
                currentIndex: 2
                // Modern: the popup is surfaceHigh, the list one tone below it
                menuColor: window.ui.surface
                onCurrentIndexChanged: rpeFeelPopup.selectedFeel = currentIndex * 25
            }

            Row {
                spacing: 12
                anchors.horizontalCenter: parent.horizontalCenter

                UiButton {
                    text: qsTr("Skip")
                    cardSurface: true
                    onClicked: rpeFeelPopup.completeWorkout(-1, -1)
                }

                UiButton {
                    text: qsTr("Save")
                    highlighted: true
                    onClicked: rpeFeelPopup.completeWorkout(rpeFeelPopup.selectedRpe, rpeFeelPopup.selectedFeel)
                }
            }
        }
    }

    Timer {
        id: popupLapAutoClose
        interval: 2000; running: false; repeat: false
        onTriggered: popupLap.close();
    }

    Timer {
        id: searchStatusTimer
        // Always running: rootItem.device blinks while no device is connected (it drives the icon),
        // and bluetoothSearchStatus() is empty once a device is connected
        interval: 1000; repeat: true; triggeredOnStart: true; running: true
        onTriggered: {
            searchStatus = rootItem.bluetoothSearchStatus()
            searchStopped = rootItem.bluetoothSearchStopped()
            bluetoothOff = rootItem.bluetoothSearchOff()
            window.bluetoothSearchPolled()
        }
    }

    Timer {
        id: checkStartStopFromWeb
        interval: 200; running: true; repeat: true
        onTriggered: {if(rootItem.stopRequested) {rootItem.stopRequested = false; inner_stop(); }}
    }

    property bool locationServiceRequsted: false
    // Bluetooth and Location as Android reports them now, not only at app start: switched on from
    // the quick settings, the questions about them go away.
    // Home.qml is created before homeform sets rootItem: until then assume "on", so the question
    // doesn't flash at start; setting rootItem re-evaluates the binding with the real value
    property bool locationServicesOn: typeof rootItem === "undefined" || rootItem.locationServices()
    // "No" answered: not asked again until the next start
    property bool locationServicesDeclined: false

    Timer {
        interval: 2000; repeat: true
        // only while the question is open or after its Yes: devices without GPS never report Location on
        running: !locationServicesOn && (locationServicesDialog.visible || locationServiceRequsted)
        onTriggered: locationServicesOn = rootItem.refreshLocationServices()
    }

    UiMessageDialog {
        id: locationServicesDialog
        text: qsTr("Permissions Required")
        informativeText: qsTr("QZ needs Bluetooth enabled to discover fitness equipment. On Android 11 and earlier, Android also requires Location permission and Location Services for Bluetooth discovery. QZ does not use your location data. On Android 12 and later, Nearby devices permission allows Bluetooth discovery without Location.\n\nWould you like to enable the required services?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: {
            locationServiceRequsted = true
            rootItem.enableLocationServices()
        }
        onNoClicked: {
            // the reminder first: locationQuestions below stays true from this question to the reminder
            remindLocationServicesDialog.visible = true
            locationServicesDeclined = true
        }
        visible: !locationServicesOn && !locationServiceRequsted && !locationServicesDeclined && !settings.skipLocationServicesDialog
    }

    UiMessageDialog {
        id: remindLocationServicesDialog
        text: qsTr("Reminder Preference")
        informativeText: qsTr("Would you like to be reminded about enabling Bluetooth or Location Services next time?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: settings.skipLocationServicesDialog = false
        onNoClicked: settings.skipLocationServicesDialog = true
        visible: false
    }

    // Only a start without the Nearby devices permission (Android 12+) needs a restart: main.cpp asks for
    // it at the start, and no search runs until then, even once it is allowed. Otherwise the
    // search starts by itself once Bluetooth and Location are on (refreshLocationServices()), and the
    // question would only flash until the check above sees them on
    readonly property bool restartQuestion: locationServiceRequsted && !locationServicesDeclined
                                            && rootItem.bluetoothRestartNeeded()

    UiMessageDialog {
        text: qsTr("Restart the app")
        informativeText: qsTr("To apply the changes, you need to restart the app.\nWould you like to do that now?")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        // closed without an answer it would hold back the questions after it for the whole run
        backAnswersNo: true
        onYesClicked: Qt.callLater(Qt.quit)
        onNoClicked: {
            this.visible = false;
            // no search in this run: the questions after it (locationQuestions) go on
            locationServicesDeclined = true
        }
        visible: restartQuestion
    }

    // A Bluetooth/Location question is open or still to come: the permission question (while Location
    // stays off), "Restart the app" after its Yes, the reminder after its No. By the state the
    // questions follow, not by their visible: one answer hides one and shows the next, and a
    // binding on both could see neither for a moment
    readonly property bool locationQuestions: (!locationServicesOn && !locationServiceRequsted
                                               && !locationServicesDeclined && !settings.skipLocationServicesDialog)
                                              || restartQuestion || remindLocationServicesDialog.visible

    // Users who used QZ before the modern look became the look of a new install are asked once
    // (homeform::startModernForNewInstall()); the classic side menu offers it again (main.qml).
    // After the Bluetooth and Location questions, not over them
    UiMessageDialog {
        id: modernOfferDialog
        // Yes switches the look once this popup has closed: switched while it closes, the popup
        // takes the size and the card of the modern look for the rest of its exit
        property bool switchWhenClosed: false
        text: qsTr("Try the new interface?")
        informativeText: qsTr("QZ has a new look for the main screen, the side menu, the settings and the wizard. You can switch back anytime in Settings > General UI Options.")
        buttons: (MessageDialog.Yes | MessageDialog.No)
        onYesClicked: {
            switchWhenClosed = true
            rootItem.answerModernOffer()
        }
        onNoClicked: rootItem.answerModernOffer()
        // opened again during the exit (the menu entry), closed never came: a No then must not switch
        onAboutToShow: switchWhenClosed = false
        onClosed: {
            if (switchWhenClosed) {
                switchWhenClosed = false
                window.ui.setOption("ui_modern", true)
            }
        }
        visible: typeof rootItem !== "undefined" && rootItem.modernOfferRequested && !window.ui.modern
                 && !locationQuestions
    }

    // The last workout was cut off (a crash, Android closed QZ): continue it? Asked after the questions above.
    // No "delete" here: a workout is deleted from the workout history
    readonly property bool unfinishedWorkoutQuestion: typeof rootItem !== "undefined"
                                                      && rootItem.unfinishedWorkoutRequested
                                                      && !rootItem.modernOfferRequested && !modernOfferDialog.visible
                                                      && !locationQuestions

    // Modern look. Back answers nothing: asked again at the next start
    UiMessageDialog {
        text: qsTr("Unfinished workout")
        informativeText: typeof rootItem !== "undefined"
                         ? rootItem.unfinishedWorkoutText + "\n" + unfinishedWorkoutHint.text : ""
        buttons: (MessageDialog.Yes | MessageDialog.No)
        yesText: qsTr("Continue")
        noText: qsTr("Save to history")
        onYesClicked: rootItem.answerUnfinishedWorkout(true)
        onNoClicked: rootItem.answerUnfinishedWorkout(false)
        onClosed: if (!answered && unfinishedWorkoutQuestion) rootItem.dismissUnfinishedWorkout()
        visible: window.ui.modern && unfinishedWorkoutQuestion
    }

    // Classic look: the native dialog can't name its buttons
    Popup {
        id: unfinishedWorkoutPopup
        parent: Overlay.overlay
        modal: true
        focus: true
        closePolicy: Popup.NoAutoClose
        width: Math.min(window.width - 40, 460)
        x: Math.round((parent.width - width) / 2)
        y: Math.round((parent.height - height) / 2)
        padding: 16
        visible: !window.ui.modern && unfinishedWorkoutQuestion
        onAboutToShow: window.popupOverNativeViewsShown(this)
        onAboutToHide: window.popupOverNativeViewsHidden(this)
        Component.onDestruction: window.popupOverNativeViewsHidden(this)

        background: Rectangle {
            radius: 8
            color: Material.background
            border.color: Material.accent
            border.width: 1
        }

        contentItem: Column {
            spacing: 12

            Label {
                width: parent.width
                text: qsTr("Unfinished workout")
                font.bold: true
                font.pixelSize: window.fontPx(20)
                wrapMode: Text.WordWrap
            }

            Label {
                width: parent.width
                text: typeof rootItem !== "undefined" ? rootItem.unfinishedWorkoutText : ""
                wrapMode: Text.WordWrap
            }

            Label {
                id: unfinishedWorkoutHint
                width: parent.width
                text: qsTr("Continue it?")
                wrapMode: Text.WordWrap
            }

            // Flow, not Row: the two buttons may not fit one row once translated
            Flow {
                width: parent.width
                spacing: 12
                layoutDirection: Qt.RightToLeft

                Button {
                    text: qsTr("Continue")
                    // VoiceOver: a button of Qt 5 has no press of its own (UiButton.qml), and nothing else closes this
                    Accessible.onPressAction: clicked()
                    onClicked: rootItem.answerUnfinishedWorkout(true)
                }

                Button {
                    text: qsTr("Save to history")
                    Accessible.onPressAction: clicked()
                    onClicked: rootItem.answerUnfinishedWorkout(false)
                }
            }
        }
    }

    Timer {
        interval: 200; running: true; repeat: false
        onTriggered: {
            if(rootItem.firstRun()) {
                stackView.push("Wizard.qml")
            } else {
                rootItem.requestModernOffer()
                rootItem.requestUnfinishedWorkout()
            }
        }
    }

    // A new workout has started since Stop, while the RPE question was still open: the data of the
    // stopped one is gone, and its summary would show, and email, the new one
    property bool startedSinceStop: false
    Connections {
        target: typeof rootItem !== "undefined" ? rootItem : null
        function onNewWorkoutStarting() { startedSinceStop = true }
    }

    // Every Stop with a summary comes here: the button, its confirmation, the console of the treadmill
    // (homeform::StopFromDevice()), the web page and the shortcuts (checkStartStopFromWeb).
    // The confirmation still open is answered by that Stop: left open, it was in the screenshot, and its
    // late answer finished the same workout again (with the RPE popup on: a second FIT file, the uploads repeated)
    function inner_stop() {
        // this Stop ends the workout started since the last one
        startedSinceStop = false;
        // not in the screenshot of the workout
        chartPanelTile = null
        if (rpeFeelPopup.visible)
            stop_clicked(); // the answer to the card finishes the workout, keep what is chosen on it
        else if (stopConfirmationDialog.visible)
            stopConfirmationDialog.closeAndStop();
        else
            stop_workout();
    }

    function stop_workout() {
        // Set before Stop, which asks about the clipboard workout. A question already open (the program has
        // ended by itself) stays: hiding it would answer No
        window.workoutRatingPending = window.ui.modern && rootItem.rpeFeelPopupEnabled()
                && !rootItem.clipboardWorkoutDeletePromptRequested;
        stop_clicked();
        if (rootItem.rpeFeelPopupEnabled()) {
            rpeFeelPopup.selectedRpe = 5;
            rpeFeelPopup.selectedFeel = 50;
            // A change of language rebuilds the list and moves it to the first item
            feelCombo.currentIndex = 2;
            rpeFeelPopup.open();
        } else {
            finish_stop();
        }
    }

    function finish_stop() {
        if (startedSinceStop)
            return;
        rootItem.save_screenshot();
        if(CHARTJS)
            stackView.push("ChartJsTest.qml", { mailOnLeave: OS_VERSION === "Other" })
        else
            stackView.push("ChartsEndWorkout.qml")
    }

    start.onClicked: { start_clicked(); }
    stop.onClicked: {
        if (rootItem.confirmStopEnabled()) {
            stopConfirmationDialog.open();
        } else {
            inner_stop();
        }
    }
    lap.onClicked: { lap_clicked(); popupLap.open(); popupLapAutoClose.running = true; }

    Component.onCompleted: {
        console.log("home.qml completed");
    }

    // Modern look: some tile icons are plain black and some plain white, so either kind gets
    // lost on one of the themes: those are painted in the text colour (the tiles and the tiles
    // to add). Coloured icons (heart, watt, kcal, resistance) stay as they are
    readonly property var monoIcons: ["cadence", "clock", "elevationgain", "fan", "gears", "goal", "inclination",
                                      "joul", "jumprope", "link", "numbers", "odometer", "oscillation",
                                      "pace", "rowing", "ruler", "scale", "speed", "steering", "steps",
                                      "thermometer", "timer"]
    function monoTileIcon(source) {
        // the file name of the icon without the folder and ".png"
        var s = String(source)
        var name = s.substring(s.lastIndexOf("/") + 1)
        return name.endsWith(".png") && monoIcons.indexOf(name.substring(0, name.length - 4)) >= 0
    }

    // Modern look: a preset button (preset_speed_3 -> "speed"). It has no name, only the label of
    // its button ("4%"), so its card says the type above the label, as the other cards say their
    // name - on the home page and in the tiles to add of the edit mode, which show the tile as it
    // will look once added
    function tilePresetType(identificator, largeButton) {
        var id = identificator || ""
        return largeButton && id.indexOf("preset_") === 0 ? id.substring(7, id.lastIndexOf("_")) : ""
    }
    // the names of these tiles on the tile settings page (and Power of the home page for the
    // power zones, whose label already says "Zone 3"): translated there, no new strings
    function tilePresetName(type) {
        return type === "speed" ? qsTranslate("settings-tiles", "Speed")
             : type === "inclination" ? qsTranslate("settings-tiles", "Inclination")
             : type === "resistance" ? qsTranslate("settings-tiles", "Resistance")
             : type === "powerzone" ? qsTranslate("homeform", "Power") : ""
    }
    function tilePresetIcon(type) {
        return type === "powerzone" ? "icons/icons/watt.png" : type !== "" ? "icons/icons/" + type + ".png" : ""
    }
    // The default grey of a preset reads as a disabled control in Material 3: a tonal fill (the
    // accent over the card colour) with the accent as ink. So does the default white of power zone 1:
    // on the light themes it was the card of a value tile, one more value and not a button; white is
    // "no zone" on the value tiles too (no zone bar). A colour the user chose stays, its ink is the
    // one readable on it. Presets only: on Power Avg grey is one of its three states (grey, green, blue)
    function tilePresetTonal(type, colour) {
        return type !== "" && (colour === "grey" || (type === "powerzone" && colour === "white"))
    }
    function tilePresetFill(tonal, colour) {
        // a colour, not the name of one (buttonInkOn reads its channels): the tint by nothing is the colour itself
        return tonal ? Qt.tint(window.ui.surface, window.ui.alpha(window.ui.accent, 0.16))
                     : Qt.tint(colour || "transparent", "transparent")
    }
    function tilePresetInk(tonal, fill) { return tonal ? window.ui.accent : buttonInkOn(fill) }
    // White unless it is below 3:1 on the fill (the label is large and bold: 3:1 is enough),
    // then dark: the white label of "white", "gold" or "limegreen" was not readable
    function buttonInkOn(c) {
        function lin(v) { return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
        var l = 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b)
        return 1.05 / (l + 0.05) >= 3 ? "white" : "#1A1C20"
    }

    // Modern look, edit mode of the home page: the lock of the toolbar turns into Done,
    // the tile size row is above the tiles, each tile has a remove button and a drag handle, and
    // the tiles that are off come below them, in a section of their own, to add at the end with a tap
    readonly property bool editMode: window.ui.modern && window.lockTiles
    property var hiddenTileList: []
    function refreshHiddenTiles() {
        hiddenTileList = editMode && typeof rootItem !== "undefined" && rootItem ? rootItem.hiddenTiles() : []
    }
    onEditModeChanged: {
        if (editMode && typeof rootItem !== "undefined" && rootItem) rootItem.releaseSteeringButtons()
        refreshHiddenTiles()
        tileInfoBadge = null
        chartPanelTile = null
        // a place kept for a sort that has not come (the tile was not found) is not for a later one
        keptContentY = NaN
        keptFocus = null
        if (editMode)
            loadTileLabels()
    }
    // The label of each tile in the tile settings (tile_*_enabled -> its translated label) and the
    // description of its section there, from the settings catalog as the settings search reads it
    // (its English text, translated by the context of the tile settings page). The add and remove
    // buttons name the button tiles by the label (tileEditName); the panel of the tile options and the "i"
    // of the tiles to add show both (tileInfo)
    property var tileLabels: ({})
    property bool tileLabelsAsked: false
    function loadTileLabels() {
        if (tileLabelsAsked)
            return
        tileLabelsAsked = true
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function() {
            if (xhr.readyState !== XMLHttpRequest.DONE)
                return
            var map = {}
            try {
                var list = JSON.parse(xhr.responseText).settings || []
                var byKey = {}
                for (var j = 0; j < list.length; j++)
                    byKey[list[j].key] = list[j]
                for (var i = 0; i < list.length; i++) {
                    var s = list[i]
                    if (s.key.indexOf("tile_") !== 0 || s.key.slice(-8) !== "_enabled" || !s.name)
                        continue
                    // the description of the tile section on the settings page: the catalog keeps it on the
                    // setting inside the section, the order of the tile (tile_speed_order), when there is one
                    var order = byKey[s.key.slice(0, -8) + "_order"]
                    var text = s.description || (order ? order.description : "") || ""
                    map[s.key] = { label: qsTranslate("settings-tiles", s.name),
                                   description: text !== "" ? qsTranslate("settings-tiles", text) : "" }
                }
            } catch (e) {
                console.log("tile labels: unable to read the settings catalog: " + e)
            }
            tileLabels = map
        }
        xhr.open("GET", "qrc:/settings-catalog.json")
        xhr.send()
    }
    // The label of the tile in the settings and its description, or null when the name on the tile
    // already says it: the same words before the brackets, and the label has no brackets or the same
    // words in them ("Speed (km/h)" and "Speed": no badge; "HRV (ms)" and "HRV (Heart Rate Variability)": a badge)
    function tileInfo(tile) {
        if (!tile || typeof rootItem === "undefined" || !rootItem)
            return null
        var entry = tileLabels[rootItem.tileEnabledKey(tile)]
        if (!entry)
            return null
        // [the words before the first "(" or full-width "（" (the Japanese labels), the words inside it]
        var parts = function(s) {
            var cut = s.indexOf("(")
            var wide = s.indexOf("（")
            if (wide >= 0 && (cut < 0 || wide < cut))
                cut = wide
            if (cut < 0)
                return [s.trim().toLowerCase(), ""]
            var rest = s.slice(cut + 1)
            var end = rest.indexOf(")")
            var wideEnd = rest.indexOf("）")
            if (wideEnd >= 0 && (end < 0 || wideEnd < end))
                end = wideEnd
            return [s.slice(0, cut).trim().toLowerCase(), (end >= 0 ? rest.slice(0, end) : rest).trim().toLowerCase()]
        }
        // only where the name on the tile differs from the label: a description alone gives no badge
        var label = parts(entry.label)
        var name = parts(tile.name || "")
        if (label[0] === name[0] && (label[1] === "" || label[1] === name[1]))
            return null
        return entry
    }
    // The name of a tile for the add and remove buttons of the edit mode. The button tiles (ERG, the
    // presets) have no name, only the text on the button, often a bare number ("4%", "Zone 3"):
    // their label in the tile settings, then that text when it says something else
    function tileEditName(tile) {
        if (!tile)
            return ""
        if (tile.name)
            return tile.name
        var button = tile.largeButtonLabel || ""
        var entry = typeof rootItem !== "undefined" && rootItem ? tileLabels[rootItem.tileEnabledKey(tile)] : null
        if (!entry)
            return button
        if (button === "" || button.toLowerCase() === entry.label.toLowerCase())
            return entry.label
        return entry.label + ", " + button
    }
    // The open tooltip: the badge it hangs on (null - closed). Any press on the page closes it, and a
    // tap on the badge it came from does not open it again (tileInfoWasFor, set by the press)
    property Item tileInfoBadge: null
    property var tileInfoEntry: null
    property var tileInfoTile: null
    property var tileInfoWasFor: null
    // the press came down on the tooltip itself: it only closes it - no tile under it is added or
    // removed on the release (loc takes the presses over the tooltip too)
    property bool tileInfoPressedOn: false
    function showTileInfo(badge, tile, entry) {
        if (!entry || tileInfoWasFor === tile)
            return
        // before the tooltip opens: the grid gets its height back, which closes a tooltip
        chartPanelTile = null
        tileInfoTile = tile
        tileInfoEntry = entry
        tileInfoBadge = badge
    }
    // The action of a screen reader comes past loc (no press closes the tooltip): the same badge
    // closes it, as a second tap does. Not through showTileInfo: tileInfoWasFor is of the presses
    function tileInfoAccessAction(badge, tile, entry) {
        if (tileInfoBadge === badge) {
            tileInfoBadge = null
        } else if (entry) {
            chartPanelTile = null
            tileInfoTile = tile
            tileInfoEntry = entry
            tileInfoBadge = badge
        }
    }
    // The level of the Resistance tile in words, empty when the limit of the machine is not known: "of 32", or the target
    // in its place while the workout asks for another level. Both for a screen reader, "of 32, target 19"
    function levelText(level, spoken) {
        if (level === undefined || level.limit === undefined)
            return ""
        var limit = qsTr("of %1").arg(level.limit)
        if (level.target === undefined)
            return limit
        //: The resistance level the workout asks for, under the level of now: target 19
        var target = qsTr("target %1").arg(level.target)
        return spoken ? limit + ", " + target : target
    }
    // AVG and MAX of the tile are hidden (ChartTilePanel), in the modern look only
    function tileAveragesOff(tile) {
        return window.ui.modern && !tile.averagesShown && tile.averages.maximum !== undefined
    }
    // Its second line then has the zone of the heart rate only. The same with half a row, for a screen reader and in the tiles to add
    function tileLineText(tile) {
        return tileAveragesOff(tile) || window.ui.modern && tileRowsOf(tile) < 1 ? tile.averages.zone || "" : tile.secondLine
    }
    // For a screen reader: before it the level, which the Resistance tile draws
    function tileSecondLine(tile) {
        var level = window.ui.modern && tile.chartMetric === "" ? levelText(tile.level, true) : ""
        return [level, tileLineText(tile)].filter(Boolean).join(". ")
    }
    // Half a row has no room for the - and + buttons, the text of a button tile and "Return to app" of T.Zone. Speed and some
    // targets have the buttons with some machines only, and before one is connected: a half one is shown in one cell then
    function tileCanBeHalf(tile) {
        return !tile.writable && !tile.largeButton && tile.identificator !== "target_zone"
    }
    // The rows the tile takes on the page
    function tileRowsOf(tile) {
        return tile.cellRows === 0.5 && tileCanBeHalf(tile) ? 0.5 : Math.max(1, tile.cellRows)
    }
    // Half tiles have no name: those with the same icon as another one get a short one under it
    function halfTilesWithIcon(icon) {
        var n = 0
        for (var i = 0; i < gridView.shownList.length; i++) {
            if (gridView.shownList[i].icon === icon && tileRowsOf(gridView.shownList[i]) < 1)
                n++
        }
        return n
    }
    // The sizes of the tiles in the order of the list, also while all of them take one cell
    function tileSizeList() {
        var sizes = gridView.tileSizes.slice()
        while (sizes.length < tileRepeater.count)
            sizes.push([1, 1])
        return sizes
    }
    // Where the tile of that index goes with another size. One that grows in the last column stays where it is: it takes
    // the place of its left neighbour
    function resizedIndex(sizes, index, columns, rows) {
        var to = TileLayout.growIndex(sizes, gridView.tileColumns, index, [columns, rows])
        // the two tiles of a pair (steering, gears) have one key: they grow together and keep their order
        return rootItem.tileEnabledKey(appModel[to]) === rootItem.tileEnabledKey(appModel[index]) ? index : to
    }
    function resizeTile(tile, from, to, columns, rows) {
        gridView.sliding = true
        gridView.resizedTile = tile
        rootItem.setTileCells(tile, columns, rows)
        if (to !== from)
            gridView.movePlace(from, to)
        gridView.sliding = false
        gridView.resizedTile = null
    }
    // Shows the tile that got its size and stores its place. waiting: the list of the move just before is still to come
    function tileResized(tile, index, to, waiting) {
        showChartPanelTile()
        if (to !== index || waiting) {
            keptContentY = chartPanelScroll.running ? chartPanelScroll.to : gridView.contentY
            gridView.moveSent = true
        }
        if (to !== index)
            rootItem.moveTile(tile.name, to, index)
    }
    // Another size for the tile of the panel, at once
    function chooseTileSize(tile, columns, rows) {
        // a finger pulls its edge
        if (loc.resizing || !tile || (tile.cellColumns === columns && tileRowsOf(tile) === rows))
            return
        // the numbers below are of the list in use; the list of the move just before is still to come
        var waiting = gridView.moveSent
        if (waiting)
            gridView.forgetMove()
        var index = chartPanelIndex()
        if (index < 0)
            return
        var to = resizedIndex(tileSizeList(), index, columns, rows)
        resizeTile(tile, index, to, columns, rows)
        tileResized(tile, index, to, waiting)
    }
    // The tile whose options are open at the bottom of the page (ChartTilePanel), null - closed. The tile
    // itself, not its place: a new appModel has the same objects in it
    property QtObject chartPanelTile: null
    // What it covers of the tiles: it lies over the video of the footer
    readonly property real chartPanelRoom: chartPanelTile && chartPanel.item
        ? Math.max(0, chartPanel.item.height - (footerItem.visible ? footerItem.height : 0)) : 0
    onChartPanelTileChanged: {
        if (loc.resizing && chartPanelTile !== loc.sizedTile)
            loc.putBack()
        if (chartPanelTile)
            showChartPanelTile()
        else
            chartPanelScroll.stop()
    }
    NumberAnimation {
        id: chartPanelScroll
        target: gridView
        property: "contentY"
        duration: 150
        easing.type: Easing.OutQuad
    }
    function openChartPanel(tile) {
        chartPanelTile = tile
        if (chartPanel.item)
            rootItem.accessibilityFocus(chartPanel.item.heading)
    }
    // Close and Android Back: a screen reader goes back to the button that opened the panel. The page may have been
    // scrolled away from its tile meanwhile: the tile comes back first, as VoiceOver does not stand on a button off the
    // page, and the button of a tile far from it is hidden. Only for a screen reader, others stay where they scrolled to
    function closeChartPanel() {
        var tile = chartPanelTile
        chartPanelTile = null
        if (rootItem.isVoiceOverRunning() || rootItem.touchExplorationActive()) {
            var y = contentYToShow(tile, true)
            if (!isNaN(y) && Math.abs(y - gridView.contentY) >= 1) {
                gridView.cancelFlick()
                gridView.contentY = y
            }
        }
        var badge = findChartButton(gridView.contentItem, tile)
        if (badge)
            rootItem.accessibilityFocus(badge)
    }
    function findChartButton(item, tile) {
        for (var i = 0; i < item.children.length; i++) {
            var c = item.children[i]
            if (c.chartButtonOf === tile && c.visible)
                return c
            var r = findChartButton(c, tile)
            if (r)
                return r
        }
        return null
    }
    // its label in the tile settings, without the unit the name on the tile may have
    function chartPanelTitle(tile) {
        if (!tile)
            return ""
        var entry = tileLabels[rootItem.tileEnabledKey(tile)]
        return entry ? entry.label : tile.name
    }
    function chartPanelIndex() {
        for (var i = 0; appModel && i < appModel.length; i++) {
            if (appModel[i] === chartPanelTile)
                return i
        }
        return -1
    }
    // The place of the page nearest to this one that shows the whole tile, 8 above it; NaN: the tile is not on the page.
    // A tile higher than the page shows its top or, with lowerEnd, its lower end, where the button of its options is
    function contentYToShow(tile, lowerEnd) {
        var place = tile ? gridView.placeOf(tile) : -1
        if (place < 0)
            return NaN
        var cell = gridView.cellOf(place)
        var top = cell.row * gridView.cellHeight
        var end = top + gridView.cardHeight(cell.h) + 8 - gridView.height
        if (lowerEnd && end > top)
            return gridView.clampContentY(end)
        return gridView.clampContentY(Math.min(Math.max(gridView.contentY, end), top - 8))
    }
    // Scrolls the grid just enough to show the whole tile of the panel
    function showChartPanelTile() {
        var y = contentYToShow(chartPanelTile, false)
        if (isNaN(y))
            return
        chartPanelScroll.stop()
        // not from under the finger that pulls the edge of the tile
        if (loc.resizing || Math.abs(y - gridView.contentY) < 1)
            return
        chartPanelScroll.to = y
        chartPanelScroll.start()
    }
    // Android Back, from navigateBack() in main.qml: the panel closes first, the edit mode stays
    function handleBack() {
        if (!chartPanelTile)
            return false
        closeChartPanel()
        return true
    }
    StackView.onDeactivating: chartPanelTile = null
    // sortTiles() sets a new appModel and the page goes back to its top; after a tile added, removed or moved in
    // the edit mode it keeps its place, this one
    property real keptContentY: NaN
    // The add or remove button that was pressed is gone with the old model, and TalkBack went back
    // to the top of the page: the focus goes to the button now in its place - the next tile to add,
    // the next tile to remove - or to the last of its list (focusAfterSort)
    property var keptFocus: null
    function setTileEnabled(tile, enabled, index) {
        keptContentY = gridView.contentY
        keptFocus = { adds: enabled, index: index }
        rootItem.setTileEnabled(tile, enabled)
    }
    // the add or remove button (editAdds, editIndex) in item, or null
    function findEditButton(item, adds, index) {
        for (var i = 0; i < item.children.length; i++) {
            var c = item.children[i]
            if (c.editControl === true && c.visible && c.editAdds === adds && c.editIndex === index)
                return c
            var r = findEditButton(c, adds, index)
            if (r)
                return r
        }
        return null
    }
    function focusAfterSort() {
        var f = keptFocus
        keptFocus = null
        if (!f || !editMode)
            return
        var tiles = appModel && appModel.length !== undefined ? appModel.length : 0
        var adds = f.adds
        var count = adds ? hiddenTileList.length : tiles
        var index = Math.min(f.index, count - 1)
        if (count === 0) {
            // the last tile to add was added: the remove button of that tile, the last one; the last tile
            // of the page was removed: the add button of that tile, the first one
            adds = !adds
            count = adds ? hiddenTileList.length : tiles
            index = adds ? 0 : count - 1
        }
        if (count === 0)
            return
        var b = findEditButton(gridView.contentItem, adds, index)
        // VoiceOver stays where it is, as before accessibilityFocus() had a part for iOS
        if (b && Qt.platform.os === "android")
            rootItem.accessibilityFocus(b)
    }
    Connections {
        target: typeof rootItem !== "undefined" ? rootItem : null
        ignoreUnknownSignals: true
        function onTilesSorted() {
            refreshHiddenTiles()
            tileInfoBadge = null
            var y = keptContentY
            keptContentY = NaN
            // the page may still be on its way to the tile of an arrow key (goToTile)
            listSnap.stop()
            // the new tiles and the new height of the footer are in the bounds already (both set before this)
            gridView.contentY = isNaN(y) ? -gridView.topMargin : gridView.clampContentY(y)
            focusAfterSort()
            // the tile of the panel was removed, or it has another place
            if (chartPanelTile && chartPanelIndex() < 0)
                chartPanelTile = null
            showChartPanelTile()
        }
    }
    // The tile size of the settings (ui_zoom), in steps of 5 %: through the same path as the
    // settings page, so both Settings copies of the home page take it (Connections above)
    function setTileSize(v) {
        window.tileSettingChanged("ui_zoom", Math.max(50, Math.min(200, Math.round(v / 5) * 5)))
    }
    // The control of the edit mode under the point (x, y of loc): presses there are taken by loc
    // (it moves and scrolls the tiles), so a tap that did not move is handed to the control.
    // A control has editControl: true and editAction()
    function editControlAt(item, x, y) {
        for (var i = item.children.length - 1; i >= 0; i--) {
            var c = item.children[i]
            if (!c.visible)
                continue
            if (c.editControl === true) {
                var p = loc.mapToItem(c, x, y)
                if (p.x >= 0 && p.y >= 0 && p.x < c.width && p.y < c.height)
                    return c
            }
            var r = editControlAt(c, x, y)
            if (r)
                return r
        }
        return null
    }

    // The tile size row: in the header of the grid while editing, at the page side margins
    Item {
        id: editSizeCard
        visible: editMode
        x: window.contentSideMargin - gridView.x
        y: 8
        width: gridBox.width - 2 * window.contentSideMargin
        height: Math.max(72, editSizeTexts.height + 16)
        Rectangle {
            anchors.fill: parent
            radius: 16
            color: window.ui.surface
            Accessible.ignored: true
        }
        Column {
            id: editSizeTexts
            anchors.left: parent.left
            anchors.leftMargin: 16
            // the minus button is left of the value: 4 + 48 + 8
            anchors.right: editSizeValue.left
            anchors.rightMargin: 4 + 48 + 8
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                text: qsTr("Tile size")
                color: window.ui.textMain
                font.pixelSize: window.ui.fontBody
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: qsTr("Tiles per row: %1").arg(gridView.tileColumns)
                color: window.ui.textMuted
                font.pixelSize: window.ui.fontCaption
                elide: Text.ElideRight
            }
        }
        Repeater {
            model: 2
            Item {
                id: editSizeButton
                readonly property bool plus: index === 1
                property bool editControl: true
                // dimmed at the end of the range: nothing then (a size set outside 50..200 in the
                // settings would jump to the other side)
                function editAction() {
                    if (plus ? settings.ui_zoom >= 200 : settings.ui_zoom <= 50)
                        return
                    setTileSize(settings.ui_zoom + (plus ? 5 : -5))
                }
                // 48 of touch around a circle of 40
                width: 48
                height: 48
                x: plus ? editSizeCard.width - 4 - width : editSizeValue.x - 4 - width
                anchors.verticalCenter: parent.verticalCenter
                opacity: (plus ? settings.ui_zoom < 200 : settings.ui_zoom > 50) ? 1 : 0.38
                Rectangle {
                    anchors.centerIn: parent
                    width: 40
                    height: 40
                    radius: 20
                    color: Qt.tint(window.ui.surface, window.ui.alpha(window.ui.accent, 0.16))
                    UiIcon {
                        anchors.centerIn: parent
                        width: 24
                        height: 24
                        name: editSizeButton.plus ? "add" : "remove"
                        color: window.ui.accent
                    }
                }
                Accessible.role: Accessible.Button
                Accessible.name: plus ? qsTr("Larger tiles") : qsTr("Smaller tiles")
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: window.modalOpen
                Accessible.onPressAction: editAction()
            }
        }
        Text {
            id: editSizeValue
            // as wide as the widest value, so the buttons stay where they are
            width: editSizeValueMetrics.advanceWidth
            x: editSizeCard.width - 4 - 48 - 4 - width
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignHCenter
            text: Math.round(settings.ui_zoom) + " %"
            color: window.ui.textMain
            font.pixelSize: window.ui.fontLabelLarge
            font.weight: Font.Medium
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Tile size") + ": " + text
            Accessible.ignored: window.modalOpen
            TextMetrics {
                id: editSizeValueMetrics
                font: editSizeValue.font
                text: "200 %"
            }
        }
    }

    // The tiles that are off: in the footer of the grid while editing
    Item {
        id: editAddSection
        visible: editMode && hiddenTileList.length > 0
        width: gridView.width
        readonly property int rows: Math.ceil(hiddenTileList.length / gridView.tileColumns)
        height: editAddTiles.y + rows * gridView.cellHeight + 16
        // The section lies on its own surface, the whole width of the page with the corners of a
        // Material 3 bottom sheet (28): "here they stand" and "take them from here" are told apart
        // by the surface. It goes on below the section to the bottom
        // of the page (gridBox clips it), so a short list does not end in mid screen
        Rectangle {
            id: editAddBand
            x: -gridView.x
            y: editAddDivider.y - 4
            width: gridBox.width
            height: editAddSection.height - y + gridBox.height
            radius: 28
            color: window.ui.surfaceHigh
            Rectangle {
                y: 28
                width: parent.width
                height: parent.height - 28
                color: parent.color
            }
            Accessible.ignored: true
        }
        // The top line of the section: the title and the hint are placed from it
        Item {
            id: editAddDivider
            x: window.contentSideMargin - gridView.x
            y: 12
            width: gridBox.width - 2 * window.contentSideMargin
            height: 1
        }
        Text {
            id: editAddTitle
            x: editAddDivider.x + 4
            y: editAddDivider.y + 1 + 16
            width: editAddDivider.width - 8
            text: qsTr("Available tiles")
            color: window.ui.accent
            font.pixelSize: window.ui.fontLabelLarge
            font.weight: Font.Medium
            Accessible.role: Accessible.Heading
            Accessible.name: text
            Accessible.ignored: window.modalOpen
        }
        Text {
            id: editAddHint
            x: editAddTitle.x
            anchors.top: editAddTitle.bottom
            anchors.topMargin: 2
            width: editAddTitle.width
            text: qsTr("Tap a tile to add it at the end")
            color: window.ui.textMuted
            font.pixelSize: window.ui.fontCaption
            wrapMode: Text.WordWrap
        }
        Item {
            id: editAddTiles
            y: editAddHint.y + editAddHint.height + 12
            width: parent.width
            height: editAddSection.rows * gridView.cellHeight
            Repeater {
                model: hiddenTileList
                // The add button and the "i" side by side, not one in the other: with the "i" inside,
                // the iOS simulator gave every "Add tile" as a group (AXGroup), not a button
                Item {
                    x: (index % gridView.tileColumns) * gridView.cellWidth
                    y: Math.floor(index / gridView.tileColumns) * gridView.cellHeight
                    width: gridView.cellWidth - gridView.tileGap
                    height: 125 * hiddenTile.zoom
                    Item {
                        id: hiddenTile
                        readonly property real zoom: settings.ui_zoom / 100
                        readonly property var tile: modelData
                        property bool editControl: true
                        readonly property bool editAdds: true
                        readonly property int editIndex: index
                        function editAction() { setTileEnabled(tile, true, index) }
                        anchors.fill: parent
                        // A preset: the header, fill and ink of its button on the home page (it has no
                        // icon and name of its own, so its card said only "Zone 1" or "3%")
                        readonly property string presetType: tile ? tilePresetType(tile.identificator, tile.largeButton) : ""
                        readonly property bool tonal: tile ? tilePresetTonal(presetType, tile.largeButtonColor) : false
                        // Black screen too: a dark grey button with only a label on the home page; as a
                        // white card with a grey label it did not look like the tile it adds
                        readonly property bool asButton: presetType !== "" || (tile !== null && tile !== undefined
                                                                               && tile.identificator === "black_screen")
                        readonly property color cardFill: tile && asButton ? tilePresetFill(tonal, tile.largeButtonColor)
                                                                           : window.ui.surfaceHigh
                        readonly property color cardInk: asButton ? tilePresetInk(tonal, cardFill) : window.ui.textMuted

                        // The tile as it will look once added: its icon, name and the value of this ride.
                        // An outlined card of Material 3 (the surface of the section, a 1 dp
                        // outline, no shadow) next to the white cards of the tiles above, and not dimmed:
                        // dimming says "disabled" in Material 3, and these cards take a tap. The value is
                        // in the secondary colour – a sample, not the data of the ride. A preset is its
                        // button of the home page: the fill, the ink and the header (cardFill, cardInk)
                        Item {
                            anchors.fill: parent
                            UiFrame {
                                id: hiddenCard
                                width: parent.width - 2 * hiddenTile.zoom
                                height: 123 * hiddenTile.zoom
                                radius: 16 * hiddenTile.zoom
                                fill: hiddenTile.cardFill
                                // a preset (and Black screen) as its button: filled, no outline
                                stroke: hiddenTile.asButton ? "transparent" : window.ui.outline
                                strokeWidth: 1
                                Accessible.ignored: true
                            }
                            Image {
                                id: hiddenIcon
                                x: 12 * hiddenTile.zoom
                                y: 10 * hiddenTile.zoom
                                width: 20 * hiddenTile.zoom
                                height: 20 * hiddenTile.zoom
                                source: hiddenTile.presetType !== "" ? tilePresetIcon(hiddenTile.presetType)
                                                                    : hiddenTile.tile ? hiddenTile.tile.icon : ""
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                visible: settings.theme_tile_icon_enabled
                                Accessible.ignored: true
                                readonly property bool mono: monoTileIcon(source)
                                layer.enabled: mono
                                layer.effect: ColorOverlay { color: hiddenTile.cardInk }
                            }
                            Text {
                                anchors.left: hiddenIcon.visible ? hiddenIcon.right : hiddenCard.left
                                anchors.leftMargin: (hiddenIcon.visible ? 6 : 12) * hiddenTile.zoom
                                anchors.right: hiddenCard.right
                                anchors.rightMargin: 8 + 28 + 4 + (hiddenChart.item ? hiddenChart.item.nameRoom : 0)
                                anchors.verticalCenter: hiddenIcon.verticalCenter
                                text: hiddenTile.presetType !== "" ? tilePresetName(hiddenTile.presetType)
                                                                   : hiddenTile.tile ? hiddenTile.tile.name : ""
                                color: hiddenTile.cardInk
                                font.pixelSize: 13 * hiddenTile.zoom
                                font.weight: Font.Medium
                                fontSizeMode: hiddenTile.tile && hiddenTile.tile.chartFull ? Text.HorizontalFit : Text.FixedSize
                                minimumPixelSize: 10 * hiddenTile.zoom
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                Accessible.ignored: true
                            }
                            Loader {
                                id: hiddenChart
                                active: hiddenTile.tile ? hiddenTile.tile.chartMetric !== "" : false
                                width: hiddenCard.width
                                height: hiddenCard.height
                                sourceComponent: hiddenTile.tile && hiddenTile.tile.chartMetric === "goal" ? hiddenGoal : hiddenCurve
                            }
                            Component {
                                id: hiddenCurve
                                ChartTile {
                                    tile: hiddenTile.tile
                                    zoom: hiddenTile.zoom
                                    badges: true
                                    sample: true
                                    infoRoom: hiddenInfo.info !== null ? 38 * hiddenInfo.s : 0
                                }
                            }
                            Component {
                                id: hiddenGoal
                                GoalTile {
                                    zoom: hiddenTile.zoom
                                    badges: true
                                    sample: true
                                }
                            }
                            Text {
                                id: hiddenValue
                                anchors.horizontalCenter: hiddenCard.horizontalCenter
                                y: 34 * hiddenTile.zoom
                                width: Math.max(40, hiddenCard.width - 20 * hiddenTile.zoom)
                                height: 50 * hiddenTile.zoom
                                visible: !hiddenChart.active
                                text: !hiddenTile.tile ? "" : hiddenTile.tile.largeButton ? hiddenTile.tile.largeButtonLabel : hiddenTile.tile.value
                                color: hiddenTile.cardInk
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                font.pointSize: (hiddenTile.tile && hiddenTile.tile.valueFontSize > 0 ? hiddenTile.tile.valueFontSize : 36) * hiddenTile.zoom
                                fontSizeMode: Text.Fit
                                minimumPointSize: 10
                                font.bold: true
                                Accessible.ignored: true
                            }
                            Text {
                                anchors.top: hiddenValue.bottom
                                anchors.horizontalCenter: hiddenCard.horizontalCenter
                                width: hiddenCard.width - 16 * hiddenTile.zoom
                                height: 26 * hiddenTile.zoom
                                visible: !hiddenChart.active
                                text: hiddenTile.tile && !hiddenTile.tile.largeButton ? tileLineText(hiddenTile.tile) : ""
                                color: window.ui.textMuted
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                font.pointSize: settings.theme_tile_secondline_textsize * hiddenTile.zoom
                                fontSizeMode: Text.Fit
                                minimumPointSize: 7
                                Accessible.ignored: true
                            }
                        }
                        // "+" where the remove button of the tiles above is, of its size: one place for both
                        Rectangle {
                            readonly property real s: Math.min(1, Math.max(hiddenTile.zoom, 0.75))
                            x: hiddenCard.width - 22 * s - width / 2
                            y: 22 * s - height / 2
                            width: 28 * s
                            height: width
                            radius: width / 2
                            color: window.ui.ok
                            UiIcon {
                                anchors.centerIn: parent
                                width: 18 * parent.s
                                height: width
                                name: "add"
                                // the mark of a filled ok/danger badge (there is no okInk)
                                color: window.ui.dangerInk
                            }
                            Accessible.ignored: true
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Add tile: %1").arg(tileEditName(hiddenTile.tile))
                        Accessible.focusable: !window.modalOpen
                        Accessible.ignored: window.modalOpen
                        Accessible.onPressAction: editAction()
                    }
                    // The "i" with the label of the tile in the settings, not dimmed, where the tiles
                    // above have it (bottom left corner, the mirror of their drag handle), of its size
                    Item {
                        id: hiddenInfo
                        readonly property real s: Math.min(1, Math.max(hiddenTile.zoom, 0.75))
                        readonly property var info: editMode ? tileInfo(hiddenTile.tile) : null
                        property bool editControl: true
                        function editAction() { showTileInfo(hiddenInfo, hiddenTile.tile, info) }
                        visible: info !== null
                        // the touch area in the corner of the card; the centre of the circle 20 from the bottom
                        // left corner (smaller with the tile, s)
                        readonly property real cx: 20 * s
                        readonly property real cy: height - 20 * s
                        x: 0
                        y: hiddenCard.height - height
                        width: 40
                        height: 40
                        Rectangle {
                            x: hiddenInfo.cx - width / 2
                            y: hiddenInfo.cy - height / 2
                            width: 28 * hiddenInfo.s
                            height: width
                            radius: width / 2
                            // on the tonal fill of a preset: a stronger tone, as on the home page
                            color: hiddenTile.tonal ? Qt.tint(window.ui.surface, window.ui.alpha(window.ui.accent, 0.32))
                                                    : Qt.tint(window.ui.surfaceHigh, window.ui.alpha(window.ui.accent, 0.16))
                            // "i" of a dot and a bar: the icon font has the info sign only in a circle
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 7 * hiddenInfo.s
                                width: 3.5 * hiddenInfo.s
                                height: width
                                radius: width / 2
                                color: window.ui.accent
                            }
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 12.5 * hiddenInfo.s
                                width: 3 * hiddenInfo.s
                                height: 9 * hiddenInfo.s
                                radius: hiddenInfo.s
                                color: window.ui.accent
                            }
                        }
                        Accessible.role: Accessible.Button
                        // the description in the name: TalkBack reads Accessible.description only with no name
                        Accessible.name: !info ? "" : info.description !== "" ? info.label + ". " + info.description : info.label
                        Accessible.focusable: !window.modalOpen
                        Accessible.ignored: !visible || window.modalOpen
                        Accessible.onPressAction: tileInfoAccessAction(hiddenInfo, hiddenTile.tile, info)
                    }
                }
            }
        }
    }

    // Edit mode: the tooltip of the "i" of a tile - its label in the tile settings and the
    // description there. Material 3 rich tooltip: corner 12, 16 at the sides, 12 above and below, up
    // to 312 wide, the shadow of a menu; above the badge, below it when there is no room
    UiMenuBackground {
        id: tileInfoTip
        parent: gridBox
        z: 10
        radius: 12
        // The layer (the shadow) stays on while the tooltip is hidden. A press on the tooltip closes
        // it inside the delivery of that press, and in Qt 5 the shadow items are targets of the touch
        // too (they accept touch by default): "layer.enabled: visible" of UiMenuBackground deleted them
        // there and the next step of the delivery called into a deleted item - QZ crashed. QTBUG-91272,
        // fixed in Qt 6.5.6/6.6.3/6.7 (qtdeclarative 10536ea750). Anything here that hides on a press
        // keeps its items alive until the delivery is over
        layer.enabled: window.ui.modern
        visible: tileInfoBadge !== null && tileInfoEntry !== null
        // Its place is taken from the badge once (mapToItem is no binding): the page scrolled without a
        // press (to the tile a screen reader moves to - scrolledByPage, scrollItemIntoView() of main.cpp;
        // the status line of a workout coming or going - onTopMarginChanged), resized (rotation) or its
        // tiles resized (the size buttons pressed by a screen reader: at 100 % and above the badge keeps
        // its size) closes it
        Connections {
            target: gridView
            function onContentYChanged() { tileInfoBadge = null }
            function onWidthChanged() { tileInfoBadge = null }
            function onHeightChanged() { tileInfoBadge = null }
            function onCellWidthChanged() { tileInfoBadge = null }
            function onCellHeightChanged() { tileInfoBadge = null }
        }
        // the centre of the circle of the badge (cx, cy of the badge; the circle is 28 by its size, s)
        readonly property point badgeAt: tileInfoBadge ? tileInfoBadge.mapToItem(gridBox, tileInfoBadge.cx, tileInfoBadge.cy)
                                                       : Qt.point(0, 0)
        readonly property real circleRadius: tileInfoBadge ? 14 * tileInfoBadge.s : 0
        width: Math.min(312, gridBox.width - 32,
                        Math.max(tileInfoTitle.implicitWidth, tileInfoText.visible ? tileInfoText.implicitWidth : 0) + 32)
        height: tileInfoColumn.height + 24
        x: Math.max(16, Math.min(gridBox.width - 16 - width, badgeAt.x - width / 2))
        // 4 above the circle, or 4 below it when there is no room. A long description with a large
        // text may fit neither above nor below: then kept inside the page, over the badge
        y: Math.max(0, Math.min(gridBox.height - height,
                                badgeAt.y - circleRadius - 4 - height >= 0 ? badgeAt.y - circleRadius - 4 - height
                                                                            : badgeAt.y + circleRadius + 4))
        Column {
            id: tileInfoColumn
            x: 16
            y: 12
            width: parent.width - 32
            spacing: 4
            Text {
                id: tileInfoTitle
                width: parent.width
                text: tileInfoEntry ? tileInfoEntry.label : ""
                color: window.ui.textMain
                font.pixelSize: window.ui.fontLabelLarge
                font.weight: Font.Medium
                wrapMode: Text.Wrap
                // a Text of Qt 5 without these is not in the accessibility tree (the tooltip on the
                // screen, its texts nowhere in the tree)
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                Accessible.ignored: window.modalOpen
            }
            Text {
                id: tileInfoText
                width: parent.width
                visible: text !== ""
                text: tileInfoEntry ? tileInfoEntry.description : ""
                color: window.ui.textMuted
                font.pixelSize: window.ui.fontLabelLarge
                wrapMode: Text.Wrap
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                Accessible.ignored: window.modalOpen
            }
        }
    }

    // The scrolled area: the page, cut off at its edges. It is as wide as the page, so the shadows
    // of the outer columns stay. It reaches up under the toolbar, which hangs over the page
    // (main.qml), so the tiles can take its place once it has slid away. Not while the tiles are
    // being moved: the toolbar stays then, and moving them needs the grid where the page is
    Item {
        id: gridBox
        anchors.fill: parent
        anchors.topMargin: window.lockTiles ? 0 : -headerToolbar.contentHeight
        // The panel of the tile options takes the bottom of the page; the grid ends there, and its tiles are drawn on
        // for 28 more, behind the round corners of the panel (gridView does not clip)
        anchors.bottomMargin: Math.max(0, chartPanelRoom - 28)
        clip: true
        // The page background reaches up with it: behind the tiles there the window colour would
        // show, not the theme one
        Rectangle {
            width: parent.width
            height: gridView.barRoom
            color: window.ui.modern ? window.ui.bg : settings.theme_background_color
        }
    }

    // The tiles of the page: a Flickable that places them itself, not a GridView, which has one size for all its
    // cells. A row of the tiles is at its number * cellHeight, the header lies above the first one, in topMargin,
    // the footer below the last one
    Flickable {
        parent: gridBox
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.min(28, chartPanelRoom)
        // The tiles stretch to fill the row: the space left over by a whole number of columns
        // is shared between the columns, up to a quarter of the tile width, and what remains
        // centres the grid. Measured on the page, so the Android insets are excluded.
        // The grid is exactly as wide as its columns and centred by the anchor above, not
        // by leftMargin: Qt 5.15 does not recount the columns when leftMargin changes, so
        // after a resize a row could come out one column short
        readonly property real tileBaseWidth: 175 * settings.ui_zoom / 100
        // Every tile is narrower than its cell by tileGap and sits at the cell's left edge, so the
        // last column ends with the gap: the grid is shifted by half the gap, so the outer margins
        // are equal. The modern look also adds the page side margin of its other screens (the
        // "Not connecting?" card, the header): the outer tile edges line up with the card
        readonly property real tileGap: 5 * settings.ui_zoom / 100
        readonly property real tileSideMargin: window.ui.modern ? window.contentSideMargin : 0
        readonly property real tileRowWidth: parent.width - (window.ui.modern ? 2 * tileSideMargin - tileGap : 0)
        // Columns counted on the whole page, as before the margins: on a 360 dp phone the margins
        // would leave one column instead of two. The tiles get narrower there instead (165 dp)
        readonly property int tileColumns: Math.max(1, Math.floor(parent.width / tileBaseWidth))
        readonly property real cellWidth: Math.floor(Math.min(tileRowWidth / tileColumns, tileBaseWidth * 1.25))
        width: tileColumns * cellWidth
        anchors.horizontalCenterOffset: tileGap / 2
        readonly property real cellHeight: 130 * settings.ui_zoom / 100
        contentHeight: tileRows * cellHeight + tilesFooter.height
        // The tiles of the Repeater, in its order. An array of its own: appModel in a var is no copy, it shows the next
        // list as soon as that is set
        property var shownList: []
        // The tiles that take more than one cell or half of one (tile_sizes, the modern look only). tileSizes: [columns, rows] of each
        // place of the list, cells: where it goes (TileLayout.place). Both empty while all the tiles take one cell:
        // then a place is in the cell of its number
        readonly property var tileSizes: {
            var list = shownList, n = window.ui.modern ? list.length : 0
            var out = [], sized = false
            for (var i = 0; i < n; i++) {
                var size = [Math.max(1, list[i].cellColumns), tileRowsOf(list[i])]
                sized = sized || size[0] > 1 || size[1] !== 1
                out[places.length === n ? places[i] : i] = size
            }
            return sized ? out : []
        }
        readonly property var cells: TileLayout.place(tileSizes, tileColumns)
        readonly property int tileRows: cells.length ? TileLayout.rows(cells) : Math.ceil(tileRepeater.count / tileColumns)
        // where a tile stands: after a move its number in the Repeater is not that in appModel. -1: not on the page
        function placeOf(tile) {
            for (var i = 0; i < tileRepeater.count; i++) {
                var item = tileRepeater.itemAt(i)
                if (item && item.tileObject === tile)
                    return item.place
            }
            return -1
        }
        function cellOf(place) {
            return cells[place] || { col: place % tileColumns, row: Math.floor(place / tileColumns), w: 1, h: 1 }
        }
        // the card of a tile so many cells high
        function cardHeight(rows) { return (rows - 1) * cellHeight + 123 * settings.ui_zoom / 100 }
        // A screen reader goes from the top left to the bottom right
        property bool readByCells: false
        onCellsChanged: { if (cells.length || readByCells) Qt.callLater(orderForReaders) }
        flickableDirection: Flickable.VerticalFlick
        focus: true
        // The arrows of a keyboard or a remote go from tile to tile and scroll the page to it, as in a GridView: the
        // header with the first row, the footer with the last one. Past the ends the key is left to others
        Keys.enabled: interactive
        Keys.onUpPressed: (event)=> { event.accepted = goToTile(placeBeside(0, -1)) }
        Keys.onDownPressed: (event)=> { event.accepted = goToTile(placeBeside(0, 1)) }
        Keys.onLeftPressed: (event)=> { event.accepted = goToTile(placeBeside(-1, 0)) }
        Keys.onRightPressed: (event)=> { event.accepted = goToTile(placeBeside(1, 0)) }
        property int keyTile: 0
        // The tile a key goes to from keyTile, -1: none
        function placeBeside(dx, dy) {
            if (!cells.length)
                return keyTile + dx + dy * tileColumns
            if (dx !== 0) {
                var order = TileLayout.readingOrder(cells), to = order.indexOf(keyTile) + dx
                return to >= 0 && to < order.length ? order[to] : -1
            }
            var c = cellOf(keyTile)
            // past the holes, by half rows for the half tiles
            for (var row = dy < 0 ? c.row - 0.5 : c.row + c.h; row >= 0 && row < tileRows; row += dy / 2) {
                for (var col = c.col; col < c.col + c.w; col++) {
                    var place = TileLayout.tileAt(cells, col, row)
                    if (place >= 0)
                        return place
                }
            }
            return -1
        }
        function goToTile(place) {
            if (place < 0 || place >= tileRepeater.count)
                return false
            keyTile = place
            var cell = cellOf(place)
            var top = cell.row === 0 ? -topMargin : cell.row * cellHeight
            var bottom = Math.ceil(cell.row + cell.h) === tileRows ? contentHeight + bottomMargin : (cell.row + cell.h) * cellHeight
            listSnap.to = clampContentY(Math.min(top, Math.max(listSnap.running ? listSnap.to : contentY, bottom - height)))
            listSnap.restart()
            return true
        }
        // The tiles on the page have their insides at once, those 320 above and below it (as the cacheBuffer of a
        // GridView) one by one between the frames: all together a new list would take twice the time. Not with
        // Loader.asynchronous: one destroyed before it is ready may crash (QTBUG-86255, fixed in Qt 5.15.16 and 6.1)
        Timer {
            id: tileFiller
            interval: 1
            repeat: true
            onTriggered: {
                for (var i = 0; i < tileRepeater.count; i++) {
                    var tile = tileRepeater.itemAt(i)
                    if (tile && tile.near && !tile.filled) {
                        tile.filled = true
                        return
                    }
                }
                stop()
            }
        }
        readonly property int firstRow: Math.floor(contentY / cellHeight)
        readonly property int lastRow: Math.floor((contentY + height) / cellHeight)
        readonly property int rowsAround: Math.ceil(320 / cellHeight)
        // The room of the header. While the tiles are being moved the gap above the first row scrolls away with the
        // tiles instead of staying as an empty band. Modern look: the tile size row takes its place (editRoom)
        topMargin: window.lockTiles && !window.ui.modern ? 30 : rowsRoom
        // Modern look: while the support button "?" is in the corner the list goes on under the
        // last row by the button and its 16 dp margin (main.qml), so at the end it covers no tile
        bottomMargin: window.ui.modern && window.supportHelpShown ? 56 + 16 : 0
        // Eased: when the button goes with the list at its end, the tiles glide down by the room
        // instead of jumping (Flickable fixes contentY at once on a smaller margin)
        Behavior on bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
        // The room for the toolbar above the Start/Stop row, so at the top it covers nothing, then
        // the row and the gap under it, part of the content; none while the tiles are being moved
        // (the row is hidden then and the grid starts below the toolbar).
        // Modern look: the status line is part of the row, the first row starts under it
        // (HomeForm modernTilesTop); with the top bar off a smaller gap when the status line is
        // not shown
        readonly property real barRoom: window.lockTiles ? 0 : headerToolbar.contentHeight
        // Modern look, edit mode: the tile size row with 8 above and below it
        readonly property real editRoom: editSizeCard.height + 16
        readonly property real rowsRoom: window.lockTiles ? (window.ui.modern ? editRoom : 0)
                                         : barRoom + (modernControlsShown ? modernTilesTop
                                                      : rootItem.topBarHeight + (window.ui.modern && !modernInfoShown ? 12 : 30))
        // Before the tiles, so under them, as in the page before: the help text below the row (shown while
        // searching) reaches down over the tiles
        Item {
            y: -height
            width: gridView.width
            height: gridView.rowsRoom
            Component.onCompleted: {
                topBar.parent = this
                editSizeCard.parent = this
            }
        }
        // The bounds of contentY: the header lies above the first row
        function clampContentY(y) {
            return Math.max(-topMargin, Math.min(contentHeight + bottomMargin - height, y))
        }
        // At the top when the tiles get locked or unlocked: stay at the top, with the row or the gap.
        // Modern look: the status line comes and goes with a loaded workout, and the room above
        // the first row with it. Only a list at the top goes to the new top; a scrolled one keeps
        // its tiles where they are (the first row at the edge of the shown area has contentY <= 0
        // as well)
        property real lastTopMargin: 0
        onTopMarginChanged: {
            if (contentY <= (window.ui.modern ? 1 - lastTopMargin : 0))
                contentY = -topMargin
            lastTopMargin = topMargin
        }
        // Modern look before connection: the grid is still empty and the "searching" state
        // (HomeForm modernEmpty) is in its header: the grid does not scroll then, the state does
        interactive: !window.lockTiles && !(window.ui.modern && rootItem.labelHelp)
        // While the tiles are being moved (both looks) loc scrolls the grid, which is not interactive;
        // the grid is still scrolled to the item a screen reader moves to, as an interactive one
        // (main.cpp for TalkBack, ios_app_delegate.mm for VoiceOver)
        readonly property bool scrolledByPage: window.lockTiles
        id: gridView
        objectName: "gridview"

        // Modern look: a thin bar while the tiles move, at the screen edge (the grid is as wide as
        // its columns and centred: on it the bar would lie over the last column). Qt places the bar
        // only when its parent is the grid, so x, y and height are set here. Classic look: no bar,
        // as before
        ScrollIndicator.vertical: ScrollIndicator {
            visible: window.ui.modern
            parent: gridBox
            x: mirrored ? 0 : gridBox.width - width
            y: gridView.y
            height: gridView.height
        }

        // The app toolbar slides away while the tiles scroll down and comes back as soon as they
        // scroll up, 1:1 with them (Material "scroll|enterAlways"): it hangs over the grid
        // (main.qml), so the tiles never move under the finger. Past the top or the end the view only
        // springs back, which does not move the toolbar, and at the top it is always shown
        readonly property real scrolledNow: contentY + topMargin
        readonly property real scrollRange: Math.max(topMargin + contentHeight + bottomMargin - height, 0)
        property real lastBarScroll: 0
        onScrolledNowChanged: {
            var s = Math.min(Math.max(scrolledNow, 0), scrollRange)
            var d = s - lastBarScroll
            lastBarScroll = s
            if (window.lockTiles || barSnap.running)
                return
            // Only the user's scrolling (a drag or its flick) moves it: the grid also moves on a
            // rotation or a resize, with no snap to follow, and left it half shown
            if (moving)
                headerToolbar.barShift = Math.max(0, Math.min(headerToolbar.contentHeight, headerToolbar.barShift + d, s))
            else
                headerToolbar.barShift = Math.min(headerToolbar.barShift, s)
        }
        // Snap: once the finger is off, a half-shown toolbar goes on to the nearer end (Material
        // "snap"). Within its room above the Start/Stop row the list goes with it, so the toolbar
        // never comes to rest over the row: to the top, or to the row under the status bar
        NumberAnimation { id: barSnap; target: headerToolbar; property: "barShift"; duration: 150; easing.type: Easing.OutQuad }
        NumberAnimation { id: listSnap; target: gridView; property: "contentY"; duration: 150; easing.type: Easing.OutQuad }
        onMovementStarted: {
            barSnap.stop()
            listSnap.stop()
        }
        onMovementEnded: {
            if (window.lockTiles)
                return
            var b = headerToolbar.barShift, h = headerToolbar.contentHeight
            // the end of the list: with the room under the last row (bottomMargin) while the
            // support button is shown, or the toolbar snap pulled that row back under the button
            var maxS = scrollRange
            var s = Math.min(Math.max(scrolledNow, 0), maxS)
            if (s > 0 && s < h) {
                // The toolbar follows the list back to the top by itself (barShift <= s). A list
                // longer than the page by less than the toolbar ends first: then the toolbar goes
                // only as far as the list, so the last row stays in view
                var end = Math.min(h, maxS)
                var hide = b >= end / 2
                listSnap.to = (hide ? end : 0) - topMargin
                listSnap.start()
                if (hide) {
                    barSnap.to = end
                    barSnap.start()
                }
            } else if (b > 0 && b < h) {
                barSnap.to = b < h / 2 ? 0 : h
                barSnap.start()
            }
        }
        // The panel opened or grew, the page turned: its tile stays in sight, once all of them are set.
        // Another size of the tiles closes it: the page would scroll the size buttons away from the finger
        onHeightChanged: Qt.callLater(showChartPanelTile)
        onTileColumnsChanged: {
            if (loc.resizing)
                loc.putBack()
            // The width of a turned page comes before its height: for that moment the new, fewer rows end above the
            // bottom of the page and Flickable scrolls it up. The place is set again once both are there, the top of
            // the page as the top: the header may have got higher
            var y = contentY, top = y < 1 - topMargin
            listSnap.stop()
            Qt.callLater(function() {
                gridView.contentY = top ? -gridView.topMargin : gridView.clampContentY(y)
                showChartPanelTile()
            })
        }
        onCellHeightChanged: chartPanelTile = null
        // Moving the tiles shows the toolbar (main.qml); after it the toolbar starts shown again
        Connections {
            target: window
            function onLockTilesChanged() {
                listSnap.stop()
                headerToolbar.barShift = 0
                // a disabled MouseArea still gets the release of its press (Qt 5.15)
                loc.putBack()
                gridView.forgetMove()
            }
        }
        Screen.orientationUpdateMask:  Qt.LandscapeOrientation | Qt.PortraitOrientation | Qt.InvertedLandscapeOrientation | Qt.InvertedPortraitOrientation
        Screen.onPrimaryOrientationChanged:{
            // Nothing to recompute: cellWidth and the grid width follow the page width
        }

        // Android: a node of its own, so TalkBack can scroll the grid (main.cpp, pageFlickable()) and a
        // swipe past the last tile on the screen goes on to the next row, the tiles to add in the edit
        // mode included; without it the rows below the screen were reached by touch only
        // (QTBUG-103499). Other platforms keep the grid out of the tree: VoiceOver scrolls the nearest
        // Flickable itself (ios_app_delegate.mm)
        Accessible.role: Accessible.Pane
        Accessible.ignored: Qt.platform.os !== "android"
        // How much of the top of the grid the toolbar covers (main.cpp, coveredTop(); a touch there goes
        // to the toolbar, underCoveredTop()): it hangs over the grid except in the edit mode (0 there),
        // and slides away with the scroll (barHidden)
        readonly property real coveredTop: window.lockTiles ? 0 : headerToolbar.contentHeight - headerToolbar.barHidden

        // The place of each tile of the Repeater while and after one is moved: the tiles are not made again for it.
        // Empty - each one at its number
        property var places: []
        // moveTile() was called: the next list has the same tiles in this order
        property bool moveSent: false
        // The tiles slide only to a place that a move gives them, not on a turn or another tile size
        property bool sliding: false
        // the tile that gets another size: it does not slide sideways, a wide one would come from past the edge
        property QtObject resizedTile: null
        function setPlaces(p) {
            sliding = true
            places = p
            sliding = false
        }
        function movePlace(from, to) {
            var p = []
            for (var i = 0; i < tileRepeater.count; i++) {
                var at = places.length ? places[i] : i
                if (at === from)
                    at = to
                else if (at > from && at <= to)
                    at--
                else if (at < from && at >= to)
                    at++
                p.push(at)
            }
            setPlaces(p)
        }
        // The list of a move that has not come is not for a later one: neither its tiles nor the place of the page. The
        // tiles go back to the places of the list in use: the numbers of appModel are of it
        function forgetMove() {
            if (moveSent)
                placesFromList()
            moveSent = false
            keptContentY = NaN
        }
        // The places of the list; false when it has other tiles than the page
        function placesFromList() {
            var p = []
            for (var i = 0; i < tileRepeater.count; i++) {
                var tile = tileRepeater.itemAt(i), k = 0
                while (k < appModel.length && appModel[k] !== tile.tileObject)
                    k++
                if (k === appModel.length)
                    return false
                p.push(k)
            }
            if (p.length !== appModel.length)
                return false
            setPlaces(p)
            orderForReaders()
            return true
        }
        // A screen reader goes by the order of the children, and an item given a parent becomes its last child
        function orderForReaders() {
            // while a tile is held its neighbours change at every step
            if (loc.currentId !== -1)
                return
            var shown = [], n = tileRepeater.count
            for (var i = 0; i < n; i++)
                shown[places.length ? places[i] : i] = tileRepeater.itemAt(i)
            var order = cells.length === n ? TileLayout.readingOrder(cells) : []
            readByCells = order.length > 0
            var items = []
            for (var k = 0; k <= n; k++) {
                var item = k === n ? tilesFooter : shown[order.length ? order[k] : k]
                if (item)
                    items.push(item)
            }
            var tellReader = Qt.platform.os === "ios" && !inThisOrder(items)
            for (k = 0; k < items.length; k++) {
                items[k].parent = gridBox
                items[k].parent = gridView.contentItem
            }
            if (tellReader)
                rootItem.accessibilityOrderChanged(gridView.contentItem)
        }
        function inThisOrder(items) {
            var children = gridView.contentItem.children, next = 0
            for (var i = 0; i < children.length && next < items.length; i++) {
                if (children[i] === items[next])
                    next++
            }
            return next === items.length
        }

        // Edit mode: the tile of the panel gets another size also by its edges, the side one and the lower one. Each has a
        // handle, loc takes the finger on it. A tile of one cell in the last column has the side one on the left: on the
        // right there is no room to grow. A screen reader has the size buttons of the panel instead
        Item {
            id: tileEdges
            readonly property real zoom: settings.ui_zoom / 100
            readonly property int place: {
                var i = gridView.shownList.indexOf(chartPanelTile)
                return i >= 0 && gridView.places.length ? gridView.places[i] : i
            }
            readonly property var cell: gridView.cellOf(Math.max(0, place))
            // as modernCard
            readonly property real oneWidth: gridView.cellWidth - gridView.tileGap - 2 * zoom
            x: cell.col * gridView.cellWidth
            y: cell.row * gridView.cellHeight
            Behavior on y { enabled: gridView.sliding; NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
            z: 2
            width: (cell.w - 1) * gridView.cellWidth + oneWidth
            height: gridView.cardHeight(cell.h)
            readonly property bool canBeHalf: chartPanelTile !== null && cell.w === 1 && tileCanBeHalf(chartPanelTile)
            // on a smaller tile they would lie on the buttons in its corners
            visible: editMode && place >= 0 && zoom >= 0.8
            readonly property bool handleLeft: loc.resizing ? loc.edgeLeft : cell.w === 1 && cell.col > 0 && cell.col + 1 === gridView.tileColumns
            // The handle at a point of loc: "x" - the side edge, "y" - the lower one, "" - none. 40 across the edge, 48 along
            function edgeAt(mx, my) {
                if (!visible)
                    return ""
                var p = loc.mapToItem(tileEdges, mx, my)
                if (sideHandle.visible && Math.abs(p.x - (handleLeft ? 0 : width)) <= 20 && Math.abs(p.y - height / 2) <= 24)
                    return "x"
                return Math.abs(p.y - height) <= 20 && Math.abs(p.x - width / 2) <= 24 ? "y" : ""
            }
            // The side handle of a wide tile is at the edge of the screen, and a pull inwards would be the Back gesture of
            // Android. Its place on the page, by the numbers it depends on: mapToItem() is no binding
            readonly property bool atScreenEdge: visible && cell.w > 1 && cell.col + cell.w === gridView.tileColumns
            readonly property string screenPlace: atScreenEdge ? [x, y, width, height, gridView.x, gridView.contentY, gridBox.y,
                                                                  homePage.width, homePage.height, window.getLeftPadding(), window.getTopPadding()].join(" ") : ""
            onScreenPlaceChanged: Qt.callLater(keepFromBackGesture)
            function keepFromBackGesture() {
                var px = Screen.devicePixelRatio, p = mapToItem(null, width, height / 2)
                AndroidStatusBar.setBackGestureExclusion((p.x - 40) * px, (p.y - 24) * px,
                                                         atScreenEdge ? 80 * px : 0, atScreenEdge ? 48 * px : 0)
            }
            // It goes with the finger, the tile under it takes one cell or two, or half a row
            Rectangle {
                id: edgeShade
                readonly property bool byWidth: loc.resizing && loc.edge === "x"
                x: byWidth && loc.edgeLeft ? loc.edgeStart + loc.edgeLength - loc.edgeNow - tileEdges.x : 0
                width: byWidth ? loc.edgeNow : tileEdges.width
                height: loc.resizing && loc.edge === "y" ? loc.edgeNow : tileEdges.height
                radius: 16 * tileEdges.zoom
                color: window.ui.alpha(window.ui.accent, loc.resizing ? 0.16 : 0)
                Accessible.ignored: true
            }
            Rectangle {
                id: sideHandle
                // a half tile has its buttons there, and is never wide
                visible: gridView.tileColumns > 1 && tileEdges.cell.h >= 1
                x: edgeShade.x + (tileEdges.handleLeft ? 0 : edgeShade.width) - width / 2
                y: (edgeShade.height - height) / 2
                width: 12
                height: 36
                radius: 6
                color: window.ui.surface
                Accessible.ignored: true
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: 4
                    color: window.ui.accent
                    Accessible.ignored: true
                }
            }
            Rectangle {
                x: edgeShade.x + (edgeShade.width - width) / 2
                y: edgeShade.height - height / 2
                width: 36
                height: 12
                radius: 6
                color: window.ui.surface
                Accessible.ignored: true
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: 4
                    color: window.ui.accent
                    Accessible.ignored: true
                }
            }
        }

        Repeater {
        id: tileRepeater
        // Not bound to the model: the list that comes after a move leaves the tiles as they are
        readonly property var tileList: appModel
        onTileListChanged: {
            loc.letGo()
            var moved = gridView.moveSent
            gridView.moveSent = false
            gridView.keyTile = 0
            if (moved && gridView.placesFromList())
                return
            gridView.places = []
            // before the tiles are made: each one is at its place at once
            var shown = []
            for (var i = 0; tileList && i < tileList.length; i++)
                shown.push(tileList[i])
            gridView.shownList = shown
            model = tileList
        }
        delegate: Item {
            id: id1
            readonly property QtObject tileObject: modelData
            readonly property int place: gridView.places.length ? gridView.places[index] : index
            // where it is and how many cells it takes: { col, row, w, h }
            readonly property var cell: gridView.cellOf(place)
            readonly property int row: Math.floor(cell.row)
            readonly property int lastOwnRow: Math.ceil(cell.row + cell.h) - 1
            readonly property bool inSight: lastOwnRow >= gridView.firstRow && row <= gridView.lastRow
            readonly property bool near: lastOwnRow >= gridView.firstRow - gridView.rowsAround
                                         && row <= gridView.lastRow + gridView.rowsAround
            // a row more on each side: its shadow, a tile that slides off the page
            readonly property bool drawn: lastOwnRow >= gridView.firstRow - 1 && row <= gridView.lastRow + 1
            // The insides once made stay, and rest away from the page (the Loader below)
            property bool filled: false
            onInSightChanged: { if (inSight) filled = true }
            onNearChanged: { if (near && !filled) tileFiller.start() }
            x: cell.col * gridView.cellWidth
            y: cell.row * gridView.cellHeight
            Behavior on x { enabled: gridView.sliding && gridView.resizedTile !== tileObject; NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
            Behavior on y { enabled: gridView.sliding; NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
            // the tile of the panel: its neighbours leave from under it when it grows
            z: chartPanelTile !== null && chartPanelTile === tileObject ? 1 : 0
            // at once: what is inside is laid out for the new size from the first frame
            width: cell.w * gridView.cellWidth - gridView.tileGap
            height: (cell.h - 1) * gridView.cellHeight + 125 * settings.ui_zoom / 100

            visible: visibleItem
            Component.onCompleted: console.log("completed " + objectName)
            readonly property bool steeringButton: identificator === "steerleft" || identificator === "steerright" || identificator === "navleft" || identificator === "navright"
            property bool steeringHeld: false
            // Let go already, by a key or by a screen reader's tap: steeringTapTimer releases the button
            property bool steeringLetGo: false
            function setSteeringHeld(held) {
                if (!steeringButton)
                    return
                steeringLetGo = false
                if (steeringHeld === held)
                    return
                if (held && (editMode || !visible))
                    return
                steeringHeld = held
                if (held)
                    steeringTapTimer.restart()
                else
                    steeringTapTimer.stop()
                if (typeof rootItem !== "undefined" && rootItem)
                    rootItem.steeringButtonPressed(identificator, held)
            }
            function accessibleSteeringTap() {
                if (editMode || steeringHeld)
                    return
                setSteeringHeld(true)
                steeringLetGo = true
            }
            // TalkBack presses a button with the space key, down and up at once (main.cpp,
            // pressWithSpace()): a key let go before steeringTapTimer ends leaves the release to it, so
            // the button is held as long as by accessibleSteeringTap(). A finger's release does not
            // wait. Keys.onReleased of the button comes before its onReleased
            function releaseSteering() {
                if (!steeringLetGo || !steeringTapTimer.running)
                    setSteeringHeld(false)
            }
            Timer {
                id: steeringTapTimer
                interval: 250
                repeat: false
                onTriggered: { if (id1.steeringLetGo) id1.setSteeringHeld(false) }
            }
            onVisibleChanged: { if (!visible) setSteeringHeld(false) }
            Component.onDestruction: setSteeringHeld(false)
            Connections {
                target: Qt.application
                function onStateChanged() {
                    if (Qt.application.state !== Qt.ApplicationActive)
                        id1.setSteeringHeld(false)
                }
            }


            // Non-writable static tiles: this item is the single accessible element (leaf).
            // Writable tiles: parent is a container (children expose value + +/- buttons).
            // Large button tiles: the RoundButton child handles accessibility.
            // While the side menu or a modal card is open the tiles leave the accessibility tree, each
            // by its own window.modalOpen check: Accessible.ignored on the StackView hides only the StackView
            // (Qt 5 still exposes its children), and disabling the StackView is not an option
            // since it kept pages pushed from the menu invisible. The search on the heart rate tile
            // is its own button (heartTap): a press action here would make every tile clickable for
            // Android, also the ones that do nothing on a tap.
            readonly property bool averagesOff: tileAveragesOff(modelData)
            // AVG and MAX hidden on the tile are not read either
            readonly property string shownLine: tileSecondLine(modelData)
            Accessible.role: Accessible.StaticText
            Accessible.name: name + ": " + value
            Accessible.description: shownLine !== "" ? shownLine : qsTr("Current value: ") + value
            // the tile of a speed goal is read by its button (requiredSpeedTap), the goal too (workoutGoalTap)
            Accessible.focusable: !largeButton && !writable && !requiredSpeedTap.enabled && !workoutGoalTap.enabled && id1.enabled && !window.modalOpen
            Accessible.ignored: largeButton || writable || requiredSpeedTap.enabled || workoutGoalTap.enabled || !id1.enabled || window.modalOpen


            SequentialAnimation on rotation {
                // the edge of a large tile moves as far as that of a small one
                NumberAnimation { to:  2 / Math.max(cell.w, cell.h); duration: 60 }
                NumberAnimation { to: -2 / Math.max(cell.w, cell.h); duration: 120 }
                NumberAnimation { to:  0; duration: 60 }
                running: loc.currentId !== -1 && id1.state !== "active" && window.lockTiles && id1.drawn
                loops: Animation.Infinite; alwaysRunToEnd: true
            }

            states: State {
                name: "active"; when: loc.currentId === gridId && window.lockTiles
                PropertyChanges { target: id1; opacity: 0.3 }
            }

            transitions: Transition { NumberAnimation { property: "opacity"; duration: 200} }

            // Only the tile of the current look is created: hidden, the other one still kept
            // its elements and bindings, and its texts took every new value. Switching the
            // look with the page open replaces the tile
            Loader {
                anchors.fill: parent
                active: id1.filled
                // Flickable draws all it has, also off the page. Away from it the insides are hidden, and the chart does
                // not paint; near it they are only not drawn: a screen reader goes on to their buttons. The tile
                // itself is always there for it
                visible: id1.near
                opacity: id1.drawn ? 1 : 0
                sourceComponent: window.ui.modern ? modernTileComponent : classicTileComponent
            }

            // The chart of a tile: the value, AVG, MAX and the curve on the card of either look, which keeps the icon,
            // the name and the - and + buttons
            Component {
                id: chartTileComponent
                ChartTile {
                    tile: modelData
                    zoom: settings.ui_zoom / 100
                    badges: window.ui.modern && editMode
                    // the button of the options (modernInfo): its centre 20 from the edge, half of 28, 4 of air
                    infoRoom: badges ? 38 * Math.min(1, Math.max(zoom, 0.75)) : 0
                    wide: id1.cell.w > 1
                    tall: id1.cell.h > 1
                }
            }

            // The Goal tile: the bar or the ring. The modern look only, the classic one shows the texts of the tile
            Component {
                id: goalTileComponent
                GoalTile {
                    zoom: settings.ui_zoom / 100
                    badges: editMode
                    wide: id1.cell.w > 1
                    tall: id1.cell.h > 1
                }
            }
            readonly property bool hasClassicChart: chartMetric !== "" && chartMetric !== "goal"

            // The heart rate tile: a tap does what a tap on the Bluetooth icon does – with no machine yet it searches
            // for it (bluetoothSearchNow(), nothing with one connected), and it looks for the heart rate sensor
            // (homeform::reconnectHeartRateBelt()): the chosen one again or, with none chosen, one nearby to offer.
            // Not while the tiles are being moved (loc takes the presses then). Here and not in a tile component:
            // the same in both looks, over the card of either (rect, modernCard: this size).
            // For TalkBack and VoiceOver a button after the tile, named by the tile only: its value changes on its own,
            // and on the other tiles there is no such node
            MouseArea {
                id: heartTap
                width: id1.width - 2 * settings.ui_zoom / 100
                height: id1.height - 2 * settings.ui_zoom / 100
                enabled: identificator === "heart" && !window.lockTiles
                onClicked: { rootItem.bluetoothSearchNow(); rootItem.reconnectHeartRateBelt(); }
                Accessible.role: Accessible.Button
                Accessible.name: name
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: !enabled || window.modalOpen
                Accessible.onPressAction: { if (enabled) { rootItem.bluetoothSearchNow(); rootItem.reconnectHeartRateBelt(); } }
            }

            // The cadence and step count tiles, with a cadence or power sensor (a footpod) chosen: a tap looks for it
            // again, as on the heart rate tile. With none chosen they stay as they are, not buttons
            MouseArea {
                id: sensorTap
                objectName: "sensorTap"
                width: id1.width - 2 * settings.ui_zoom / 100
                height: id1.height - 2 * settings.ui_zoom / 100
                enabled: (identificator === "cadence" || identificator === "step_count") && !window.lockTiles &&
                         rootItem.cadenceOrPowerSensorChosen()
                function search() { rootItem.bluetoothSearchNow(); rootItem.searchChosenSensors(); }
                onClicked: search()
                Accessible.role: Accessible.Button
                // named by the tile only, as heartTap: the tile before it reads the value
                Accessible.name: name
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: !enabled || window.modalOpen
                Accessible.onPressAction: { if (enabled) search() }
            }

            MouseArea {
                id: requiredSpeedTap
                objectName: "requiredSpeedTap"
                width: id1.width - 2 * settings.ui_zoom / 100
                height: id1.height - 2 * settings.ui_zoom / 100
                property int goalIndex: identificator === "required_speed_2" ? 2 : identificator === "required_speed_3" ? 3 : 1
                enabled: (identificator === "required_speed" || identificator === "required_speed_2" || identificator === "required_speed_3") && !window.lockTiles
                onClicked: editRequiredSpeedGoal(goalIndex)
                Accessible.role: Accessible.Button
                Accessible.name: name + ": " + value + (id1.shownLine !== "" ? ". " + id1.shownLine : "") + ". " + qsTr("Edit speed goal")
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: !enabled || window.modalOpen
                Accessible.onPressAction: { if (enabled) editRequiredSpeedGoal(goalIndex) }
            }

            // The Goal tile: a tap opens the goal
            MouseArea {
                id: workoutGoalTap
                objectName: "workoutGoalTap"
                width: id1.width - 2 * settings.ui_zoom / 100
                height: id1.height - 2 * settings.ui_zoom / 100
                enabled: identificator === "workout_goal" && !window.lockTiles
                onClicked: window.openWorkoutGoal()
                Accessible.role: Accessible.Button
                Accessible.name: name + ", " + value + " " + secondLine + ". " + qsTr("Edit goal")
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: !enabled || window.modalOpen
                Accessible.onPressAction: { if (enabled) window.openWorkoutGoal() }
            }

            // Modern tile: a card with the label and a small icon on top, the value in the
            // middle, the zone colour as a bar on the left edge and as the value colour
            Component {
                id: modernTileComponent
            Item {
                id: modernTile
                anchors.fill: parent
                readonly property real zoom: settings.ui_zoom / 100
                // Edit mode: the remove circle and the drag handle get smaller with a tile below 100 %, to
                // 75 % at most - at a fixed size they covered each other and the value at 50-55 %
                readonly property real badgeScale: Math.min(1, Math.max(zoom, 0.75))
                // (with a chart the zones are under the curve)
                readonly property bool zoned: !largeButton && valueFontColor !== "white" && !modernTile.charted
                // Half a row: the icon and the value in one line, no name, AVG, MAX or chart. The value is in the middle of the
                // card, over those of the other tiles; a long one moves aside as much as it needs, up to the edge. In the edit mode
                // the button of the options is in the place of the icon and there is no drag handle: a long press moves any tile
                readonly property bool half: id1.cell.h < 1
                readonly property bool halfNamed: half && (!settings.theme_tile_icon_enabled || halfTilesWithIcon(icon) > 1)
                readonly property real halfLeft: editMode ? 42 * badgeScale : (halfNamed ? 53 : 36) * zoom
                readonly property real halfRight: editMode ? halfLeft
                                                  : Math.max(10 * zoom, Math.min(halfLeft, modernCard.width - halfLeft - 4
                                                                    - halfValue.advanceWidth * Math.min(1, valueHeight * zoom / halfValue.height)))
                TextMetrics {
                    id: halfValue
                    font: modernValue.font
                    text: modernTile.half ? value : ""
                }
                // the chart is kept for the larger sizes
                readonly property bool charted: chartMetric !== "" && !half
                // The tile in more than one cell: the value first, it is read from a distance. All in units of a tile of
                // 100 %: the card is 123 high in one cell, 253 in two
                readonly property bool wide: id1.cell.w > 1
                readonly property bool tall: id1.cell.h > 1
                readonly property bool narrow: tall && !wide
                // - and + in the lower corners, AVG and MAX over them on a 1x2 tile, between them on a 2x2 one: the value has
                // the whole width. The button of the options and the drag handle take the corners in the edit mode, - and +
                // are not shown then
                readonly property bool buttonsBelow: tall && writable && !largeButton
                // what is between them, 12 clear of each
                readonly property real betweenWidth: buttonsBelow ? modernCard.width - 2 * (circle + 24) * zoom : -1
                readonly property real units: modernCard.height / zoom
                // The tile Gears: the teeth of the gear in use as a drawing instead of "38/21" (GearsDrive). Beside: the
                // cassette on the left of a 2x1 tile, the value with - and + on the right, from besideX. It depends on the
                // table, not on the gear: at a gear out of the table the buttons stay under the finger
                readonly property bool toothed: !charted && drive !== undefined && drive.rings !== undefined
                readonly property bool geared: !charted && drive !== undefined && drive.ring !== undefined
                // The tile Resistance: the level against the limit of the machine (ResistanceLevel), where the limit is known.
                // Steps and the arc on the left of a 2x1 tile; on a 2x2 one all across it, with the value in the arc or over the low
                // steps. The bar under the value, always on a tile one cell across
                readonly property bool leveled: !charted && !half && level !== undefined && level.limit !== undefined
                readonly property bool levelLarge: leveled && wide && tall && drawing !== "bar"
                readonly property bool levelDial: levelLarge && drawing === "arc"
                readonly property bool levelBeside: leveled && wide && !tall && drawing !== "bar"
                readonly property bool levelBar: leveled && !levelBeside && !levelLarge
                readonly property string levelLine: levelText(level, false)
                readonly property bool gearsBeside: toothed && wide && !tall && drawing !== "chain"
                readonly property bool beside: gearsBeside || levelBeside
                readonly property real besideX: beside ? 0.45 * modernCard.width : 0
                // AVG and MAX as numbers of their own; the others have a line of text
                readonly property bool blocks: tall && !largeButton && !id1.averagesOff && averages !== undefined && averages.maximum !== undefined
                // Hidden AVG and MAX, no chart: the value takes their place and the zone goes to the corner (modernZone). Also
                // before a machine gives the first ones, so that the value does not jump. In the edit mode the circles stop
                // shrinking at 75 %: a smaller 1x1 tile keeps its line and its value
                readonly property bool cornerZone: !modernTile.charted && (id1.averagesOff || !modelData.averagesShown && secondLine === "")
                                                   && (wide || tall || !editMode || zoom >= 0.75)
                readonly property string line: cornerZone || narrow && id1.averagesOff ? "" : tileLineText(modelData)
                // the larger value; a 1x2 tile has the room anyway (narrowEnd), - and + stay where they are
                readonly property bool bare: cornerZone && !narrow && !writable && !leveled
                // on a 1x2 tile the value is in the middle between its name and AVG with MAX, wherever these go in the edit mode
                readonly property real narrowEnd: !blocks ? (buttonsBelow ? units - 72 - (line !== "" ? 30 : 0) : units - 60)
                                                          : buttonsBelow ? units - 120 : units - 91
                // half a row: the value is as high as in one cell with AVG and MAX
                readonly property real halfHeight: 50
                readonly property real valueY: half ? (units - halfHeight) / 2 : levelLarge ? (levelDial ? 66 : 28) : narrow ? 42 : wide && !tall ? (bare ? 30 : 24) : tall ? 36 : 34
                readonly property real valueHeight: half ? halfHeight : levelLarge ? 82 : (narrow ? narrowEnd - 42 : bare ? units - valueY - 10 : buttonsBelow ? units - 102 : tall ? units - 96 : wide ? 70 : 50)
                                                    - (!modernRelease.visible ? 0 : buttonsBelow ? 36 : wide && !tall ? 8 : 0)
                                                    // two cells high: the bar, "of 32" (or the target) or both under the value
                                                    - (!leveled || !tall ? 0 : levelBar && wide ? 54 : 30)
                readonly property real valueScale: half ? 1 : wide && tall ? (bare ? 3 : 2.25) : tall ? 2 : wide ? (bare ? 1.75 : 1.28) : bare ? 1.5 : 1
                // one cell high: the bar or "of 32" (or the target) is over the line with AVG and MAX, which goes down for it
                readonly property bool lowLine: leveled && !tall && (levelBar || line !== "")
                readonly property real secondY: lowLine ? 102 : narrow && buttonsBelow ? units - 102 : buttonsBelow ? units - 59 : tall ? units - 56 : wide ? 93 : 84
                readonly property real secondHeight: lowLine ? 16 : narrow && buttonsBelow ? 30 : tall ? 46 : wide ? 24 : 26
                readonly property real secondScale: tall ? 1.5 : wide && !lowLine ? 1.33 : 1
                // the circles of - and +, and their centre
                readonly property real circle: modernTile.charted ? (modernChart.item ? modernChart.item.circle : 32)
                                                                  : tall ? 48 : wide ? 44 : 32
                readonly property real circleY: buttonsBelow ? units - 36
                    : modernTile.charted && modernChart.item ? modernChart.item.circleY : wide && !tall ? 59 : valueY + valueHeight / 2
                // A preset button: its type, name and icon, its fill and ink (tilePresetType() and the
                // functions after it, shared with the cards of the tiles to add)
                readonly property string presetType: tilePresetType(identificator, largeButton)
                readonly property string presetName: tilePresetName(presetType)
                readonly property string presetIcon: tilePresetIcon(presetType)
                readonly property bool tonalButton: tilePresetTonal(presetType, largeButtonColor)
                readonly property color buttonFill: tilePresetFill(tonalButton, largeButtonColor)
                readonly property color buttonInk: tilePresetInk(tonalButton, buttonFill)

                // UiFrame, not Rectangle.border: a thin border breaks up on Android
                UiFrame {
                    id: modernCard
                    width: modernTile.width - 2 * modernTile.zoom
                    height: modernTile.height - 2 * modernTile.zoom
                    radius: 16 * modernTile.zoom
                    fill: window.ui.surface
                    // the tile whose options are open
                    readonly property bool chosen: chartPanelTile !== null && modelData === chartPanelTile
                    stroke: chosen ? window.ui.accent : window.ui.alpha(window.ui.textMain, 0.06)
                    strokeWidth: chosen ? 2 : 1
                    visible: !largeButton
                    Accessible.ignored: true
                }

                Rectangle {
                    visible: modernTile.zoned && !(modernTile.half && editMode)
                    // edit mode: it ends 4 over the button of the options (its circle takes 34 from the edge)
                    readonly property real cut: editMode && !modernTile.half ? Math.max(0, 34 * modernTile.badgeScale + 4 - 18 * modernTile.zoom) : 0
                    x: 5 * modernTile.zoom
                    width: 4 * modernTile.zoom
                    height: modernCard.height - (modernTile.half ? 28 : 36) * modernTile.zoom - cut
                    anchors.verticalCenter: modernCard.verticalCenter
                    anchors.verticalCenterOffset: -cut / 2
                    radius: width / 2
                    color: valueFontColor
                    Accessible.ignored: true
                }

                Image {
                    id: modernIcon
                    // half a row: in the middle, or over the name
                    readonly property bool alone: modernTile.half && !modernTile.halfNamed
                    x: 12 * modernTile.zoom
                    y: alone ? (modernCard.height - height) / 2 : 10 * modernTile.zoom
                    width: 20 * modernTile.zoom
                    height: width
                    source: icon
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    visible: settings.theme_tile_icon_enabled && !largeButton && !(modernTile.half && editMode)
                    Accessible.ignored: true
                    readonly property bool mono: monoTileIcon(source)
                    layer.enabled: mono
                    layer.effect: ColorOverlay { color: window.ui.textMuted }
                }

                Text {
                    id: modernName
                    anchors.left: modernIcon.visible ? modernIcon.right : modernCard.left
                    anchors.leftMargin: (modernIcon.visible ? 6 : 12) * modernTile.zoom
                    anchors.right: modernCard.right
                    // edit mode: ends before the remove button (8 + 28 + 4)
                    // the full chart: before the value in the corner (ChartTile)
                    anchors.rightMargin: (editMode ? 8 + 28 + 4 : 10 * modernTile.zoom)
                                         + (modernChart.item ? modernChart.item.nameRoom : 0)
                                         + (modernZone.visible && !modernZone.below ? modernZone.width + 4 * modernTile.zoom : 0)
                    anchors.verticalCenter: modernIcon.verticalCenter
                    text: name
                    color: window.ui.textMuted
                    font.pixelSize: 13 * modernTile.zoom
                    font.weight: Font.Medium
                    // the full chart and the zone in the corner leave less room: a long name shrinks before it is cut
                    fontSizeMode: chartFull || modernTile.cornerZone && !editMode ? Text.HorizontalFit : Text.FixedSize
                    minimumPixelSize: 10 * modernTile.zoom
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    visible: !largeButton && !modernTile.half
                    Accessible.ignored: true
                }

                // The name of a half tile, without its unit. The number of a zone is at its end: a long name is cut in the middle
                Text {
                    visible: modernTile.halfNamed && !editMode
                    x: 12 * modernTile.zoom
                    y: modernIcon.visible ? 32 * modernTile.zoom : 0
                    width: 38 * modernTile.zoom
                    height: modernIcon.visible ? 16 * modernTile.zoom : modernCard.height
                    text: name.split("(")[0].split("（")[0].trim()
                    color: window.ui.textMuted
                    font.pixelSize: 11 * modernTile.zoom
                    font.weight: Font.Medium
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 8 * modernTile.zoom
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideMiddle
                    Accessible.ignored: true
                }

                Text {
                    id: modernValue
                    anchors.horizontalCenter: modernCard.horizontalCenter
                    anchors.horizontalCenterOffset: modernTile.half ? (modernTile.halfLeft - modernTile.halfRight) / 2
                                                    : modernTile.levelLarge && !modernTile.levelDial ? 16 * modernTile.zoom + (width - modernCard.width) / 2
                                                    : modernTile.besideX / 2
                    y: modernTile.valueY * modernTile.zoom
                    // 1x1 in the edit mode: between the button of the options and the drag handle, a long value gets smaller there
                    width: modernTile.half ? modernCard.width - modernTile.halfLeft - modernTile.halfRight
                           : modernTile.levelLarge ? 126 * modernTile.zoom
                           : modernTile.beside ? modernCard.width - modernTile.besideX - 2 * (modernTile.circle + 14) * modernTile.zoom
                           : modernTile.bare && editMode && !modernTile.wide ? modernCard.width - 2 * 38 * modernTile.badgeScale
                           : Math.max(40, modernCard.width - (writable && !modernTile.buttonsBelow ? 2 * (modernTile.circle + 18)
                                                             : (modernTile.narrow || modernTile.bare) && modernTile.zoned ? 40 : 20) * modernTile.zoom)
                    height: modernTile.valueHeight * modernTile.zoom
                    text: value
                    color: modernTile.zoned ? window.ui.zoneInk(valueFontColor) : window.ui.textMain
                    horizontalAlignment: modernTile.levelLarge && !modernTile.levelDial ? Text.AlignLeft : Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pointSize: valueFontSize * modernTile.valueScale * modernTile.zoom
                    fontSizeMode: Text.Fit
                    minimumPointSize: 10
                    // between the buttons of a small half tile there may be no room even for that
                    elide: modernTile.half ? Text.ElideRight : Text.ElideNone
                    font.bold: true
                    visible: !largeButton && !modernTile.charted
                    // Writable tiles: the value is read here, as myValue of the classic tile (the tile
                    // item itself is ignored for them); the other tiles are read by the tile item.
                    // The Resistance tile draws the level against its limit: "Resistance: 8 of 32, target 19"
                    Accessible.role: Accessible.StaticText
                    Accessible.name: [name + ": " + value, levelText(level, true)].filter(Boolean).join(" ")
                    Accessible.description: qsTr("Adjustable. Current value: ") + value
                    Accessible.focusable: writable && id1.enabled && !window.modalOpen
                    Accessible.ignored: !writable || !id1.enabled || window.modalOpen
                }

                Loader {
                    active: modernTile.blocks && modernTile.narrow && !modernTile.charted
                    width: modernCard.width
                    height: modernCard.height
                    sourceComponent: TileColumns {
                        averages: modelData.averages
                        zoom: modernTile.zoom
                        buttons: modernTile.buttonsBelow
                        badges: editMode
                    }
                }

                // 1x2, or hidden AVG and MAX without a chart: the zone in the top right corner; under the value of the full chart
                // there. In the edit mode before the remove button when the name leaves it room. The full chart of a 2x2 tile
                // without AVG and MAX: under the name
                Rectangle {
                    id: modernZone
                    readonly property bool underName: modernTile.tall && modernTile.wide && below && id1.averagesOff
                    readonly property string zone: (modernTile.narrow || underName || modernTile.cornerZone) && !largeButton && averages !== undefined && averages.zone ? averages.zone : ""
                    readonly property bool below: modernTile.charted && chartFull
                    readonly property real end: editMode && !below ? 40 : 12 * modernTile.zoom
                    visible: !modernTile.half && zone !== "" && (!editMode || below
                             || modernName.x + modernName.implicitWidth + 6 * modernTile.zoom <= modernCard.width - end - width)
                    x: underName ? 12 * modernTile.zoom : modernCard.width - end - width
                    y: (underName ? 34 : below ? 37 : 10) * modernTile.zoom
                    width: modernZoneText.implicitWidth + 16 * modernTile.zoom
                    height: 20 * modernTile.zoom
                    radius: height / 2
                    // the colour of the zone as a tint: the text stays readable on each of them
                    color: valueFontColor === "white" ? window.ui.surfaceHighest
                                                      : Qt.tint(window.ui.surface, window.ui.alpha(Qt.tint(valueFontColor, "transparent"), 0.3))
                    Accessible.ignored: true
                    Text {
                        id: modernZoneText
                        anchors.centerIn: parent
                        text: modernZone.zone
                        color: window.ui.textMain
                        font.pixelSize: 13 * modernTile.zoom
                        font.weight: Font.DemiBold
                        Accessible.ignored: true
                    }
                }

                Loader {
                    active: modernTile.blocks && modernTile.wide && !modernTile.charted
                    // under "Return to app", except where that is over the - and + buttons
                    visible: !modernRelease.visible || modernTile.buttonsBelow
                    anchors.horizontalCenter: modernCard.horizontalCenter
                    anchors.bottom: modernCard.bottom
                    anchors.bottomMargin: modernTile.buttonsBelow ? 36 * modernTile.zoom - height / 2 : 12 * modernTile.zoom
                    width: modernTile.buttonsBelow ? modernTile.betweenWidth
                                                   : modernCard.width - (editMode ? 2 * 40 * modernTile.badgeScale : 20 * modernTile.zoom)
                    sourceComponent: TileAverages {
                        averages: modelData.averages
                        zoom: modernTile.zoom
                    }
                }

                Loader {
                    active: modernTile.gearsBeside || modernTile.geared
                    x: modernTile.beside ? 16 * modernTile.zoom : (modernCard.width - width) / 2
                    y: (modernTile.beside ? 33 : modernTile.secondY) * modernTile.zoom
                    // as the second line, which it replaces: in the edit mode between the button of the options and the handle
                    width: modernTile.beside ? modernTile.besideX - 20 * modernTile.zoom
                           : modernTile.buttonsBelow && modernTile.wide ? modernTile.betweenWidth
                           : modernCard.width - (editMode ? 2 * 38 * modernTile.badgeScale : 16 * modernTile.zoom)
                    height: (modernTile.beside ? 84 : modernTile.secondHeight) * modernTile.zoom
                    sourceComponent: GearsDrive {
                        drive: modelData.drive
                        drawing: modernTile.beside ? "cassette" : "chain"
                        zoom: modernTile.zoom
                        scaleUp: modernTile.secondScale
                        chainWidth: modernTile.wide ? 120 : 70
                        covered: editMode
                        numberFont: Qt.font({ pointSize: settings.theme_tile_secondline_textsize * modernTile.secondScale * modernTile.zoom })
                    }
                }

                // The tile Resistance: the steps or the arc beside the value or around it, the bar under it
                Loader {
                    active: modernTile.leveled
                    x: modernTile.levelBeside ? 16 * modernTile.zoom : (modernCard.width - width) / 2
                    y: (modernTile.levelLarge ? (modernTile.levelDial ? 30 : 62) : modernTile.levelBeside ? 36
                                               : modernTile.tall ? modernTile.valueY + modernTile.valueHeight + 4 : 85) * modernTile.zoom
                    // in the edit mode between the button of the options and the handle, as the second line
                    width: modernTile.levelLarge ? modernCard.width - 32 * modernTile.zoom
                           : modernTile.levelBeside ? modernTile.besideX - 24 * modernTile.zoom
                           : modernCard.width - (editMode && !modernTile.tall ? 2 * 38 * modernTile.badgeScale
                                                 : (modernTile.wide ? 2 * 62 : 24) * modernTile.zoom)
                    // 2x2: down to the circles of - and +, and AVG with MAX
                    height: (modernTile.levelLarge ? modernTile.units - (modernTile.levelDial ? 103 : 140)
                             : modernTile.levelBeside ? (editMode ? 48 : 78) : 17) * modernTile.zoom
                    sourceComponent: ResistanceLevel {
                        level: modelData.level
                        drawing: modernTile.levelBar ? "bar" : modelData.drawing
                        zoom: modernTile.zoom
                        // the value is there instead of the share
                        numbers: !modernTile.levelDial
                    }
                }

                // "of 32" or "target 19" between the value and the line with AVG and MAX, or in the place of that line. Over the
                // steps of a 2x2 tile after the value, on its line, and only as far as they are low
                Text {
                    readonly property bool alone: !modernTile.tall && !modernTile.lowLine
                    readonly property bool after: modernTile.levelLarge && !modernTile.levelDial
                    visible: modernTile.levelBeside || modernTile.levelLarge || modernTile.levelBar && modernTile.wide && modernTile.tall
                    x: after ? 24 * modernTile.zoom + modernValue.contentWidth : (modernCard.width + modernTile.besideX - width) / 2
                    y: after ? modernValue.y + modernValue.baselineOffset - baselineOffset
                             : (modernTile.levelDial ? 143
                                : modernTile.tall ? modernTile.valueY + modernTile.valueHeight + 26 : alone ? modernTile.secondY : 86) * modernTile.zoom
                    width: after ? 0.6 * (modernCard.width - 32 * modernTile.zoom) - 8 * modernTile.zoom - modernValue.contentWidth
                           : modernTile.levelDial ? 130 * modernTile.zoom
                           : modernCard.width - modernTile.besideX - (editMode && !modernTile.tall ? 2 * 38 * modernTile.badgeScale : 16 * modernTile.zoom)
                    height: (modernTile.tall ? 26 : alone ? modernTile.secondHeight : 17) * modernTile.zoom
                    text: modernTile.levelLine
                    color: window.ui.textMuted
                    horizontalAlignment: after ? Text.AlignLeft : Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pointSize: settings.theme_tile_secondline_textsize * (modernTile.tall ? 1.33 : 1.1) * modernTile.zoom
                    fontSizeMode: Text.Fit
                    minimumPointSize: 7
                    elide: Text.ElideRight
                    Accessible.ignored: true
                }

                Text {
                    y: modernTile.secondY * modernTile.zoom
                    anchors.horizontalCenter: modernCard.horizontalCenter
                    anchors.horizontalCenterOffset: modernTile.tall ? 0 : modernTile.besideX / 2
                    // edit mode: between the button of the options and the drag handle
                    width: modernTile.beside && !modernTile.tall ? modernCard.width - modernTile.besideX - 2 * (editMode ? 38 * modernTile.badgeScale : 8 * modernTile.zoom)
                           : modernTile.buttonsBelow && modernTile.wide ? modernTile.betweenWidth
                           : modernCard.width - (editMode ? 2 * 38 * modernTile.badgeScale : 16 * modernTile.zoom)
                    height: modernTile.secondHeight * modernTile.zoom
                    // the gears of the table; none out of it: a trainer can have more, and "18 of 12" is wrong
                    //: "4" is the gear in use, in large digits over this line: of 15
                    text: modernTile.gearsBeside ? (modernTile.geared ? (drive.count !== undefined ? qsTr("of %1").arg(drive.count) + " · " : "") + "×" + (drive.ring / drive.cog).toFixed(2) : "")
                          // a wide bar has room for its limit, or the target
                          : modernTile.levelBar && modernTile.wide && !modernTile.tall ? [modernTile.levelLine, modernTile.line].filter(Boolean).join(" · ")
                          : modernTile.line
                    color: window.ui.textMuted
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pointSize: settings.theme_tile_secondline_textsize * modernTile.secondScale * modernTile.zoom
                    fontSizeMode: Text.Fit
                    minimumPointSize: 7
                    // small tiles: at its smallest size it is still wider than the room between the two
                    elide: editMode ? Text.ElideRight : Text.ElideNone
                    // T.Zone: "Return to app" takes the place of its "min-max W %" line
                    visible: !largeButton && !modernRelease.visible && !modernTile.charted && !modernTile.blocks && !modernTile.half
                             // Gears: the chain is there, and at a gear out of the table the line would be "0/0"
                             && (!modernTile.toothed || modernTile.gearsBeside)
                    Accessible.ignored: true
                }

                Loader {
                    id: modernChart
                    width: modernCard.width
                    height: modernCard.height
                    active: modernTile.charted
                    sourceComponent: chartMetric === "goal" ? goalTileComponent : chartTileComponent
                }

                // "Return to app" in the second line of T.Power(W) (empty) and T.Zone, as on the classic tile
                RoundButton {
                    id: modernRelease
                    objectName: "target_power_release"
                    text: qsTr("Return to app")
                    onClicked: rootItem.releaseTargetPower()
                    visible: (identificator === "target_power" || identificator === "target_zone") &&
                             rootItem.targetPowerReleaseVisible && !largeButton
                    y: (modernTile.buttonsBelow ? modernTile.valueY + modernTile.valueHeight + 2
                                                : Math.min(modernTile.secondY, modernTile.units - 39)) * modernTile.zoom
                    anchors.horizontalCenter: modernCard.horizontalCenter
                    // over the touch areas of -/+ below (64 x 80 around their circles, down to
                    // the middle of this button): a tap on its edge returns control, not a step
                    z: 1
                    // 32, not 48: the line between the value and the bottom of the card is 39
                    height: 32 * modernTile.zoom
                    // edit mode: between the button of the options and the drag handle, as the second line
                    width: Math.min(implicitWidth, modernCard.width - (editMode && !modernTile.buttonsBelow
                                                                       ? 2 * 38 * modernTile.badgeScale : 16 * modernTile.zoom))
                    topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    font.pointSize: settings.theme_tile_secondline_textsize * modernTile.zoom
                    background: Rectangle {
                        radius: height / 2
                        color: modernRelease.down ? window.ui.alpha(window.ui.accent, 0.35) : window.ui.surfaceHighest
                    }
                    contentItem: Text {
                        text: modernRelease.text
                        font: modernRelease.font
                        color: window.ui.textMain
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }

                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    Accessible.description: qsTr("Give load control back to the app")
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                    // edit mode: as the value buttons, nothing (see tileButtonPressed)
                    Accessible.onPressAction: { if (!editMode) rootItem.releaseTargetPower() }
                }

                RoundButton {
                    id: modernMinus
                    objectName: minusName
                    autoRepeat: true
                    visible: writable && !largeButton && !(editMode && modernTile.tall)
                    // edit mode: loc takes the presses, the value buttons do nothing
                    // then: dimmed as a disabled control of Material 3
                    opacity: editMode ? 0.38 : 1
                    enabled: !editMode
                    // A touch area of 64 x 80, easier to hit while riding, around the circle as it
                    // always looked: 32 (a 44 button less the 6 insets of Material), 12 from the
                    // edge, on the value's centre
                    x: (6 - 8) * modernTile.zoom + (modernTile.tall ? 0 : modernTile.besideX)
                    // tall: down to the end of the card, not over the tile below
                    y: (modernTile.circleY + (modernTile.tall ? 0 : 3)) * modernTile.zoom - height / 2
                    width: (modernTile.circle + 32) * modernTile.zoom
                    height: (modernTile.circle + (modernTile.tall ? 24 : 48)) * modernTile.zoom
                    topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    onClicked: tileButtonPressed("minus", objectName)
                    background: Item {
                        Rectangle {
                            x: 14 * modernTile.zoom
                            y: parent.height / 2 - (modernTile.circle / 2 + (modernTile.tall ? 0 : 3)) * modernTile.zoom
                            width: modernTile.circle * modernTile.zoom
                            height: modernTile.circle * modernTile.zoom
                            radius: width / 2
                            color: modernMinus.down ? window.ui.alpha(window.ui.accent, 0.35) : window.ui.surfaceHighest
                            UiIcon {
                                anchors.centerIn: parent
                                width: modernTile.circle * 22 / 32 * modernTile.zoom
                                height: width
                                name: "remove"
                                color: window.ui.textMain
                            }
                        }
                    }
                    contentItem: Item {}

                    Accessible.role: Accessible.Button
                    Accessible.name: value.length > 0 ? qsTr("Decrease ") + name + qsTr(", current value ") + value : qsTr("Decrease ") + name
                    Accessible.description: value.length > 0 ? qsTr("Decrease the value of ") + name + qsTr(". Current value ") + value : qsTr("Decrease the value of ") + name
                    Accessible.focusable: id1.enabled && !window.modalOpen
                    Accessible.ignored: !id1.enabled || window.modalOpen
                    Accessible.onPressAction: { tileButtonPressed("minus", objectName) }
                }

                RoundButton {
                    id: modernPlus
                    objectName: plusName
                    autoRepeat: true
                    visible: writable && !largeButton && !(editMode && modernTile.tall)
                    opacity: editMode ? 0.38 : 1
                    enabled: !editMode
                    // A touch area of 64 x 80, easier to hit while riding, around the circle as it
                    // always looked: 32 (a 44 button less the 6 insets of Material), 12 from the
                    // edge, on the value's centre
                    x: modernCard.width - width + (8 - 6) * modernTile.zoom
                    // tall: down to the end of the card, not over the tile below
                    y: (modernTile.circleY + (modernTile.tall ? 0 : 3)) * modernTile.zoom - height / 2
                    width: (modernTile.circle + 32) * modernTile.zoom
                    height: (modernTile.circle + (modernTile.tall ? 24 : 48)) * modernTile.zoom
                    topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    onClicked: tileButtonPressed("plus", objectName)
                    background: Item {
                        Rectangle {
                            x: 18 * modernTile.zoom
                            y: parent.height / 2 - (modernTile.circle / 2 + (modernTile.tall ? 0 : 3)) * modernTile.zoom
                            width: modernTile.circle * modernTile.zoom
                            height: modernTile.circle * modernTile.zoom
                            radius: width / 2
                            color: modernPlus.down ? window.ui.alpha(window.ui.accent, 0.35) : window.ui.surfaceHighest
                            UiIcon {
                                anchors.centerIn: parent
                                width: modernTile.circle * 22 / 32 * modernTile.zoom
                                height: width
                                name: "add"
                                color: window.ui.textMain
                            }
                        }
                    }
                    contentItem: Item {}

                    Accessible.role: Accessible.Button
                    Accessible.name: value.length > 0 ? qsTr("Increase ") + name + qsTr(", current value ") + value : qsTr("Increase ") + name
                    Accessible.description: value.length > 0 ? qsTr("Increase the value of ") + name + qsTr(". Current value ") + value : qsTr("Increase the value of ") + name
                    Accessible.focusable: id1.enabled && !window.modalOpen
                    Accessible.ignored: !id1.enabled || window.modalOpen
                    Accessible.onPressAction: { tileButtonPressed("plus", objectName) }
                }

                RoundButton {
                    id: modernLargeButton
                    objectName: identificator
                    autoRepeat: !id1.steeringButton
                    visible: largeButton
                    // edit mode: does nothing (tileButtonPressed); a screen reader says so
                    enabled: !editMode
                    width: modernTile.width - 2 * modernTile.zoom
                    height: modernTile.height - 2 * modernTile.zoom
                    // the size of the card: Material draws the background 6 inside on every side;
                    // no padding either - the content below is placed in the coordinates of the card
                    topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    padding: 0
                    onClicked: { if (!id1.steeringButton) tileButtonPressed("large", objectName) }
                    onPressed: { if (id1.steeringButton) id1.setSteeringHeld(true) }
                    Keys.onReleased: (event) => { if (event.key === Qt.Key_Space) id1.steeringLetGo = true }
                    onReleased: { if (id1.steeringButton) id1.releaseSteering() }
                    onCanceled: { if (id1.steeringButton) id1.setSteeringHeld(false) }
                    onEnabledChanged: { if (!enabled && id1.steeringButton) id1.setSteeringHeld(false) }
                    onVisibleChanged: { if (!visible && id1.steeringButton) id1.setSteeringHeld(false) }
                    background: Rectangle {
                        radius: 16 * modernTile.zoom
                        color: modernTile.buttonFill
                        // pressed: the state layer of Material 3, the ink at 10 % over the fill
                        Rectangle {
                            anchors.fill: parent
                            radius: parent.radius
                            color: modernTile.buttonInk
                            opacity: modernLargeButton.down ? 0.10 : 0
                        }
                    }
                    contentItem: Item {
                        // the header of a card: icon and type, as the name of the other tiles
                        Image {
                            id: modernPresetIcon
                            x: 12 * modernTile.zoom
                            y: 10 * modernTile.zoom
                            width: 20 * modernTile.zoom
                            height: 20 * modernTile.zoom
                            source: modernTile.presetIcon
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            visible: modernTile.presetName !== "" && settings.theme_tile_icon_enabled
                            Accessible.ignored: true
                            // a one-colour icon in the ink of the button, a coloured one (watt, resistance)
                            // as it is, as on a card - filled, the watt would be a blank triangle; on the
                            // type, not on visible (QTBUG-91272: a layer dropped while a press is delivered
                            // crashes Qt 5)
                            layer.enabled: modernTile.presetName !== "" && monoTileIcon(source)
                            layer.effect: ColorOverlay { color: modernTile.buttonInk }
                        }
                        Text {
                            id: modernPresetName
                            x: (modernPresetIcon.visible ? 38 : 12) * modernTile.zoom
                            // edit mode: ends before the remove button, as the name of a card
                            width: parent.width - x - (editMode ? 8 + 28 + 4 : 10 * modernTile.zoom)
                            anchors.verticalCenter: modernPresetIcon.verticalCenter
                            text: modernTile.presetName
                            visible: text !== ""
                            color: modernTile.buttonInk
                            font.pixelSize: 13 * modernTile.zoom
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            // the type is in the description of the button
                            Accessible.ignored: true
                        }
                        // the label of a preset: as the value of a card (modernValue) - the same band, 34
                        // from the top and 50 high, the same font, so it stands on the line of the values
                        // next to it; in one line, smaller on a narrow tile ("12 km/h" broke in two with
                        // WordWrap and Fit)
                        Text {
                            visible: modernTile.presetName !== ""
                            x: 10 * modernTile.zoom
                            y: modernTile.valueY * modernTile.zoom
                            width: parent.width - 2 * x
                            height: (modernTile.tall ? modernTile.units - 72 : modernTile.valueHeight) * modernTile.zoom
                            text: largeButtonLabel
                            color: modernTile.buttonInk
                            font.pointSize: valueFontSize * modernTile.valueScale * modernTile.zoom
                            fontSizeMode: Text.Fit
                            minimumPointSize: 10
                            font.bold: true
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            // the name of the button is its label (Accessible.name)
                            Accessible.ignored: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        // the label of the other large buttons, as before: 20 in the middle, 12 from the
                        // edges (the padding of Material they had)
                        Text {
                            visible: modernTile.presetName === ""
                            x: 12 * modernTile.zoom
                            y: 12 * modernTile.zoom
                            width: parent.width - 2 * x
                            height: parent.height - 2 * y
                            text: largeButtonLabel
                            color: modernTile.buttonInk
                            font.pixelSize: 20 * modernTile.secondScale * modernTile.zoom
                            font.bold: true
                            wrapMode: Text.WordWrap
                            Accessible.ignored: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Accessible.role: Accessible.Button
                    Accessible.name: id1.steeringButton ? name : largeButtonLabel
                    Accessible.description: (name || modernTile.presetName) + ": " + largeButtonLabel
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                    Accessible.onPressAction: { if (id1.steeringButton) id1.accessibleSteeringTap(); else tileButtonPressed("large", objectName) }
                }

                // Edit mode: the drag handle in the bottom right corner, over the second
                // line if it is long (the handle matters more), on a disc of the card colour
                Rectangle {
                    visible: editMode && !modernTile.half
                    x: modernCard.width - 20 * modernTile.badgeScale - width / 2
                    y: modernCard.height - 20 * modernTile.badgeScale - height / 2
                    width: 32 * modernTile.badgeScale
                    height: width
                    radius: width / 2
                    color: largeButton ? "transparent" : window.ui.surface
                    UiIcon {
                        anchors.centerIn: parent
                        width: 24 * modernTile.badgeScale
                        height: width
                        name: "drag_indicator"
                        // the ink of the label of the large button (largeButtonLabel)
                        color: largeButton ? modernTile.buttonInk : window.ui.textMuted
                    }
                    Accessible.ignored: true
                }

                // Edit mode: the button of the tile options (ChartTilePanel) in the bottom left corner, the
                // mirror of the drag handle. 40 of touch around a circle of 28 (smaller with the tile,
                // badgeScale), the tonal colour of the size buttons
                Item {
                    id: modernInfo
                    readonly property real s: modernTile.badgeScale
                    // a button tile too (a preset: its button says only "Zone 1" or "3%"): declared after its
                    // large button, so above it, and that button is off in the edit mode (enabled: !editMode)
                    readonly property QtObject chartButtonOf: editMode ? modelData : null
                    property bool editControl: true
                    function editAction() { openChartPanel(modelData) }
                    visible: editMode
                    // the touch area in the corner of the card, not past its edges (smaller tiles: the remove
                    // button of the tile on the left reaches into the gap); the centre of the circle 20 from
                    // the bottom left corner, as the handle on the right
                    readonly property real cx: 20 * s
                    readonly property real cy: modernTile.half ? height / 2 : height - 20 * s
                    x: 0
                    y: modernTile.half ? 0 : modernCard.height - height
                    width: 40
                    // on a half tile no higher than it: another one is right under it
                    height: modernTile.half ? modernCard.height : 40
                    Rectangle {
                        x: modernInfo.cx - width / 2
                        y: modernInfo.cy - height / 2
                        width: 28 * modernInfo.s
                        height: width
                        radius: width / 2
                        // on a preset with the tonal fill of the same colour: a stronger tone, or only
                        // the icon would be seen
                        color: Qt.tint(window.ui.surface, window.ui.alpha(window.ui.accent,
                                                                          modernTile.tonalButton ? 0.32 : 0.16))
                        Loader {
                            active: editMode
                            anchors.centerIn: parent
                            width: 18 * modernInfo.s
                            height: width
                            sourceComponent: UiIcon {
                                name: "tune"
                                color: window.ui.accent
                            }
                        }
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: editMode ? qsTr("Tile options: %1").arg(tileEditName(modelData)) : ""
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: !visible || window.modalOpen
                    Accessible.onPressAction: editAction()
                }

                // Edit mode: remove the tile from the page (it goes to the tiles to add).
                // 48 of touch around a circle of 28, 8 from the top right corner of the card
                Item {
                    id: modernRemove
                    property bool editControl: true
                    readonly property bool editAdds: false
                    readonly property int editIndex: id1.place
                    function editAction() { setTileEnabled(modelData, false, id1.place) }
                    visible: editMode
                    // the centre of the circle 22 from the top right corner (smaller with the tile, badgeScale)
                    readonly property real cy: modernTile.half ? modernCard.height / 2 : 22 * modernTile.badgeScale
                    x: modernCard.width - 22 * modernTile.badgeScale - width / 2
                    // on a small tile not over the gap: the same button of a half tile may be right above
                    y: modernTile.half ? 0 : Math.max(-7 * modernTile.zoom, cy - 24)
                    width: 48
                    height: modernTile.half ? modernCard.height : cy + 24 - y
                    Rectangle {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: modernRemove.cy - modernRemove.y - modernRemove.height / 2
                        width: 28 * modernTile.badgeScale
                        height: width
                        radius: width / 2
                        // a delete action: the tile leaves the page
                        color: window.ui.danger
                        UiIcon {
                            anchors.centerIn: parent
                            width: 18 * modernTile.badgeScale
                            height: width
                            name: "remove"
                            // the mark of the delete badge
                            color: window.ui.dangerInk
                        }
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Remove tile: %1").arg(tileEditName(modelData))
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: !visible || window.modalOpen
                    Accessible.onPressAction: editAction()
                }
            }
            }

            // Classic tile
            Component {
                id: classicTileComponent
            Item {
                anchors.fill: parent

            Rectangle {
                width: id1.width - 2 * settings.ui_zoom / 100
                height: 123 * settings.ui_zoom / 100
                radius: 3
                border.width: 1
                border.color: (settings.theme_tile_shadow_enabled ? settings.theme_tile_shadow_color : settings.theme_tile_background_color)
                color: settings.theme_tile_background_color
                id: rect

                // Ignore for VoiceOver - decorative background only
                Accessible.ignored: true
            }

            DropShadow {
                visible: settings.theme_tile_shadow_enabled
                anchors.fill: rect
                cached: true
                horizontalOffset: 3
                verticalOffset: 3
                radius: 8.0
                samples: 16
                color: settings.theme_tile_shadow_color
                source: rect
            }

            Timer {
                id: toggleIconTimer
                interval: 500; running: id1.near; repeat: true
                onTriggered: { if(identificator === "inclination" && rootItem.autoInclinationEnabled()) myIcon.visible = !myIcon.visible; else myIcon.visible = settings.theme_tile_icon_enabled && !largeButton; }
            }

            Image {
                id: myIcon
                x: 5
                anchors {
                         // parent, not id1: the classic tile sits in a wrapper filling id1
                         bottom: parent.bottom
                }
                width: 48 * settings.ui_zoom / 100
                height: 48 * settings.ui_zoom / 100
                source: icon
                visible: settings.theme_tile_icon_enabled && !largeButton

                // Ignore for VoiceOver - decorative only
                Accessible.ignored: true
            }
            Text {
                objectName: "value"
                id: myValue
                color: valueFontColor
                y: 0
                anchors {
                    horizontalCenter: parent.horizontalCenter
                }
                text: value
                horizontalAlignment: Text.AlignHCenter
                width: Math.max(50, parent.width - (writable ? 100 * settings.ui_zoom / 100 : 12 * settings.ui_zoom / 100))
                height: 58 * settings.ui_zoom / 100
                font.pointSize: valueFontSize * settings.ui_zoom / 100
                fontSizeMode: Text.Fit
                minimumPointSize: 10
                font.bold: true
                visible: !largeButton && !id1.hasClassicChart

                // Writable tiles: VoiceOver reads "Metric: CurrentValue, Adjustable"
                // so the user hears the value before using +/- buttons.
                // Non-writable tiles: parent Item is the leaf element instead.
                Accessible.role: Accessible.StaticText
                Accessible.name: name + ": " + value
                Accessible.description: qsTr("Adjustable. Current value: ") + value
                Accessible.focusable: writable && id1.enabled && !window.modalOpen
                Accessible.ignored: !writable || !id1.enabled || window.modalOpen
            }
            Text {
                objectName: "secondLine"
                id: secondLineText
                color: "white"
                y: myValue.bottom
                anchors {
                    top: myValue.bottom
                    horizontalCenter: parent.horizontalCenter
                }
                text: secondLine
                horizontalAlignment: Text.AlignHCenter
                width: Math.max(50, parent.width - 12 * settings.ui_zoom / 100)
                height: 24 * settings.ui_zoom / 100
                font.pointSize: settings.theme_tile_secondline_textsize * settings.ui_zoom / 100
                fontSizeMode: Text.Fit
                minimumPointSize: 7
                font.bold: false
                // T.Zone: "Return to app" takes the place of its "min-max W %" line
                visible: !largeButton && !targetPowerRelease.visible && !id1.hasClassicChart

                // Ignore for VoiceOver - parent Item handles accessibility
                Accessible.ignored: true
            }
            Loader {
                id: classicChart
                width: rect.width
                height: rect.height
                active: id1.hasClassicChart
                sourceComponent: chartTileComponent
            }
            // shown in the second line of T.Power(W) (empty) and T.Zone while the tile overrides the app's resistance
            RoundButton {
                id: targetPowerRelease
                objectName: "target_power_release"
                text: qsTr("Return to app")
                onClicked: rootItem.releaseTargetPower()
                visible: (identificator === "target_power" || identificator === "target_zone") &&
                         rootItem.targetPowerReleaseVisible && !largeButton
                anchors.verticalCenter: secondLineText.verticalCenter
                anchors.horizontalCenter: parent.horizontalCenter
                height: 42 * settings.ui_zoom / 100
                width: Math.min(implicitWidth, parent.width - 12 * settings.ui_zoom / 100)
                radius: height / 2
                font.pointSize: settings.theme_tile_secondline_textsize * settings.ui_zoom / 100

                // VoiceOver accessibility
                Accessible.role: Accessible.Button
                Accessible.name: text
                Accessible.description: qsTr("Give load control back to the app")
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: window.modalOpen
                Accessible.onPressAction: { rootItem.releaseTargetPower() }
            }
            Text {
                id: myText
                anchors {
                    top: myIcon.top
                    // the full chart: the value is in the right corner, the name keeps to the left of it (ChartTile)
                    horizontalCenter: settings.theme_tile_icon_enabled || chartFull ? undefined : parent.horizontalCenter
                    left: settings.theme_tile_icon_enabled || chartFull ? parent.left : undefined
                }
                font.bold: true
                font.pointSize: labelFontSize
                fontSizeMode: Text.Fit
                minimumPointSize: 8
                color: "white"
                text: name
                horizontalAlignment: settings.theme_tile_icon_enabled || chartFull ? Text.AlignLeft : Text.AlignHCenter
                anchors.leftMargin: (settings.theme_tile_icon_enabled ? 55 : chartFull ? 10 : 0) * settings.ui_zoom / 100
                width: Math.max(chartFull ? 20 : 40, parent.width - (settings.theme_tile_icon_enabled ? 61 : chartFull ? 16 : 12) * settings.ui_zoom / 100
                                    - (classicChart.item ? classicChart.item.nameRoom : 0))
                // the full chart: a name too long at the smallest size is cut, not drawn over the value
                elide: chartFull ? Text.ElideRight : Text.ElideNone
                height: 40 * settings.ui_zoom / 100
                anchors.topMargin: 20 * settings.ui_zoom / 100
                visible: !largeButton

                // Ignore for VoiceOver - parent Item handles accessibility
                Accessible.ignored: true
            }
            RoundButton {
                objectName: minusName
                autoRepeat: true
                // the minus sign, not a hyphen: as wide as the "+" and on the same line
                text: "−"
                // the sign is a share of the button, so it grows with Tile size
                font.pixelSize: Math.round(height * 0.45)
                onClicked: tileButtonPressed("minus", objectName)
                visible: writable && !largeButton
                anchors.top: myValue.top
                anchors.left: parent.left
                anchors.leftMargin: 2
                width: 48 * settings.ui_zoom / 100
                height: 48 * settings.ui_zoom / 100

                // VoiceOver accessibility
                Accessible.role: Accessible.Button
                Accessible.name: value.length > 0 ? qsTr("Decrease ") + name + qsTr(", current value ") + value : qsTr("Decrease ") + name
                Accessible.description: value.length > 0 ? qsTr("Decrease the value of ") + name + qsTr(". Current value ") + value : qsTr("Decrease the value of ") + name
                Accessible.focusable: id1.enabled && !window.modalOpen
                Accessible.ignored: !id1.enabled || window.modalOpen
                Accessible.onPressAction: { tileButtonPressed("minus", objectName) }
            }
            RoundButton {
                autoRepeat: true
                objectName: plusName
                text: "+"
                font.pixelSize: Math.round(height * 0.45)
                onClicked: tileButtonPressed("plus", objectName)
                visible: writable && !largeButton
                anchors.top: myValue.top
                anchors.right: parent.right
                anchors.rightMargin: 2
                width: 48 * settings.ui_zoom / 100
                height: 48 * settings.ui_zoom / 100

                // VoiceOver accessibility
                Accessible.role: Accessible.Button
                Accessible.name: value.length > 0 ? qsTr("Increase ") + name + qsTr(", current value ") + value : qsTr("Increase ") + name
                Accessible.description: value.length > 0 ? qsTr("Increase the value of ") + name + qsTr(". Current value ") + value : qsTr("Increase the value of ") + name
                Accessible.focusable: id1.enabled && !window.modalOpen
                Accessible.ignored: !id1.enabled || window.modalOpen
                Accessible.onPressAction: { tileButtonPressed("plus", objectName) }
            }
            RoundButton {
                autoRepeat: !id1.steeringButton
                objectName: identificator
                text: largeButtonLabel
                onClicked: { if (!id1.steeringButton) tileButtonPressed("large", objectName) }
                onPressed: { if (id1.steeringButton) id1.setSteeringHeld(true) }
                Keys.onReleased: (event) => { if (event.key === Qt.Key_Space) id1.steeringLetGo = true }
                onReleased: { if (id1.steeringButton) id1.releaseSteering() }
                onCanceled: { if (id1.steeringButton) id1.setSteeringHeld(false) }
                onVisibleChanged: { if (!visible && id1.steeringButton) id1.setSteeringHeld(false) }
                visible: largeButton
                anchors.fill: rect
                      background: Rectangle {
                          color: largeButtonColor
                            radius: 20
                            }
                font.pointSize: 20 * settings.ui_zoom / 100

                // VoiceOver accessibility
                Accessible.role: Accessible.Button
                Accessible.name: id1.steeringButton ? name : largeButtonLabel
                Accessible.description: name + ": " + largeButtonLabel
                Accessible.focusable: id1.enabled && !window.modalOpen
                Accessible.ignored: !id1.enabled || window.modalOpen
                Accessible.onPressAction: { if (id1.steeringButton) id1.accessibleSteeringTap(); else tileButtonPressed("large", objectName) }
            }
            }
            }
        }
        }

        // Modern look, edit mode: the tiles that are off, below the tiles
        Item {
            id: tilesFooter
            y: gridView.contentHeight - height
            width: gridView.width
            height: editAddSection.visible ? editAddSection.height : 0
            Component.onCompleted: editAddSection.parent = this
        }
    }

    footer: Item {
        id: footerItem
        width: parent.width
        height: footerHeight
        property real footerHeight: (rootItem.chartFooterVisible ? parent.height / 4 : parent.height / 2)
        property real minHeight: parent.height / 4
        property real maxHeight: parent.height * 3 / 4
        anchors.bottom: parent.bottom
        // Modern look: the shadow of the strip falls above the footer, so the chart and the
        // video clip themselves instead
        clip: !window.ui.modern
        // The chart makes room for the panel of the tile options: a WebView is a native view, drawn over it. The video
        // stays under the panel: hidden and shown again, it would start anew
        readonly property bool chartShown: rootItem.chartFooterVisible && !chartPanelTile
        visible: chartShown || rootItem.videoVisible

        // Modern look: the strip is the top of a bottom sheet holding the chart (T-441) –
        // surfaceHigh with rounded top corners and a soft shadow above, a pill in the middle;
        // the whole strip is the touch area. Classic: the purple bar with three lines, as in master
        Rectangle {
            id: dragHandle
            width: window.ui.modern ? parent.width : parent.width / 5
            height: window.ui.modern ? 16 : 10
            color: window.ui.modern ? "transparent" : "#9C27B0"
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            visible: rootItem.chartFooterVisible || rootItem.videoVisible

            // Rounded at the top only: the lower corners reach under the chart, which covers them
            Rectangle {
                visible: window.ui.modern
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: parent.height + radius
                radius: 16
                color: window.ui.surfaceHigh
                layer.enabled: visible
                layer.effect: DropShadow {
                    transparentBorder: true
                    horizontalOffset: 0
                    verticalOffset: -1
                    radius: 6
                    samples: 13
                    color: Qt.rgba(0, 0, 0, window.ui.dark ? 0.45 : 0.10)
                }
            }

            Rectangle {
                visible: window.ui.modern
                width: 48
                height: 5
                radius: height / 2
                anchors.centerIn: parent
                color: Qt.rgba(window.ui.textMuted.r, window.ui.textMuted.g, window.ui.textMuted.b, 0.55)
            }

            Canvas {
                visible: !window.ui.modern
                anchors.fill: parent
                onPaint: {
                    var ctx = getContext("2d");
                    ctx.strokeStyle = "#FFFFFF";
                    ctx.lineWidth = 2;

                    for (var i = 0; i < 3; i++) {
                        ctx.beginPath();
                        ctx.moveTo(0, (i + 1) * parent.height / 4);
                        ctx.lineTo(parent.width, (i + 1) * parent.height / 4);
                        ctx.stroke();
                    }
                }
            }

            MouseArea {
                id: dragArea
                anchors.fill: parent
                cursorShape: Qt.SizeVerCursor

                property real startY: 0
                property real startHeight: 0

                onPressed: {
                    startY = mouseY
                    startHeight = footerItem.height
                }

                onMouseYChanged: {
                    if (pressed) {
                        var newHeight = Math.max(footerItem.minHeight, Math.min(footerItem.maxHeight, startHeight + startY - mouseY))
                        footerItem.footerHeight = newHeight
                    }
                }
            }
        }

        Rectangle {
            id: chartFooterRectangle
            visible: footerItem.chartShown
            clip: window.ui.modern
            anchors.top: dragHandle.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            ChartFooter {
                anchors.fill: parent
                visible: rootItem.chartFooterVisible
            }
        }

        Rectangle {
            objectName: "footerrectangle"
            visible: rootItem.videoVisible
            clip: window.ui.modern
            anchors.top: dragHandle.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom

            onVisibleChanged: {
                if(visible === true) {
                    console.log("mediaPlayer onCompleted: " + rootItem.videoPath)
                    console.log("videoRate: " + rootItem.videoRate)
                    videoPlaybackHalf.source = rootItem.videoPath
                    videoPlaybackHalf.seek(rootItem.videoPosition)
                    videoPlaybackHalf.play()
                    videoPlaybackHalf.muted = rootItem.currentCoordinateValid
                } else {
                    videoPlaybackHalf.stop()
                }
            }

            MediaPlayer {
                id: videoPlaybackHalf
                objectName: "videoplaybackhalf"
                autoPlay: false
                playbackRate: rootItem.videoRate

                onError: {
                    if (videoPlaybackHalf.NoError !== error) {
                        console.log("[qmlvideo] VideoItem.onError error " + error + " errorString " + errorString)
                    }
                }
            }

            VideoOutput {
                id: videoPlayer
                anchors.fill: parent
                source: videoPlaybackHalf
            }
        }
    }

    Item {
        id: ghostTile
        visible: (loc.currentId !== -1 || landing.running) && window.lockTiles
        x: loc.mouseX - width / 2 + landX
        y: loc.mouseY - height / 2 + landY
        // The finger is lifted: from there to the place of the tile, fading out
        property real landX: 0
        property real landY: 0
        function land(place) {
            var cell = gridView.cellOf(place)
            var to = gridView.contentItem.mapToItem(loc,
                cell.col * gridView.cellWidth + (cell.w * gridView.cellWidth - gridView.tileGap) / 2,
                cell.row * gridView.cellHeight + gridView.cardHeight(cell.h) / 2)
            landingX.to = to.x - loc.mouseX
            landingY.to = to.y - loc.mouseY
            landing.restart()
        }
        ParallelAnimation {
            id: landing
            NumberAnimation { id: landingX; target: ghostTile; property: "landX"; duration: 200; easing.type: Easing.OutCubic }
            NumberAnimation { id: landingY; target: ghostTile; property: "landY"; duration: 200; easing.type: Easing.OutCubic }
            NumberAnimation { target: ghostTile; property: "opacity"; to: 0; duration: 200 }
            onStopped: {
                ghostTile.landX = 0
                ghostTile.landY = 0
                ghostTile.opacity = 1
            }
        }
        width: 85 * settings.ui_zoom / 100
        height: 63 * settings.ui_zoom / 100
        z: 200

        // UiFrame: in the modern look a thin border breaks up on Android
        UiFrame {
            anchors.fill: parent
            radius: window.ui.modern ? 12 : 3
            fill: window.ui.modern ? window.ui.surfaceHighest : settings.theme_tile_background_color
            opacity: 0.9
            strokeWidth: 2
            stroke: window.ui.modern ? window.ui.accent : settings.theme_tile_shadow_color

            Text {
                anchors.centerIn: parent
                color: window.ui.ink("white")
                text: loc.tileName
                font.pointSize: 10 * settings.ui_zoom / 100
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                width: parent.width - 8
                wrapMode: Text.WordWrap
            }
        }
    }

    Timer {
        id: autoScrollTimer
        interval: 50
        repeat: true
        running: false
        property real scrollSpeed: 15
        onTriggered: {
            if (loc.currentId === -1) { running = false; return; }
            var edgeZone = 80
            if (loc.mouseY > gridView.height - edgeZone) {
                var factor = (loc.mouseY - (gridView.height - edgeZone)) / edgeZone
                gridView.contentY = gridView.clampContentY(gridView.contentY + scrollSpeed * (1 + factor * 2))
            } else if (loc.mouseY < edgeZone) {
                var factor2 = (edgeZone - loc.mouseY) / edgeZone
                gridView.contentY = gridView.clampContentY(gridView.contentY - scrollSpeed * (1 + factor2 * 2))
            } else {
                running = false
            }
            loc.carry()
        }
    }

    MouseArea {
        property int currentId: -1
        // where the held tile stands now: the others have made room for it
        property int newIndex
        property int startIndex: -1
        property string tileName: ""
        property real lastScrollY: 0
        property bool isSwiping: false

        // With tiles of more than one cell a drop is where the held tile gets under the finger (heldSizes: the sizes in
        // the order of the list, as it was taken)
        property var heldSizes: []
        property string dropCell: ""
        property int dropPlace: -1
        // forDrop: a drop after the last tile moves it to the end (moveTile() takes an index past
        // the end); a press there takes no tile
        function indexAtMouse(mx, my, forDrop) {
            var cols = gridView.tileColumns
            // Modern look, edit mode: the header is the tile size row, not a tile
            if (editMode && my + gridView.contentY < 0) return -1
            // The gap above the first row counts as the first row
            var adjustedY = Math.max(0, my + gridView.contentY)
            var col = Math.floor((mx - gridView.x) / gridView.cellWidth)
            if (col < 0 || col >= cols) return -1
            var row = Math.floor(adjustedY / gridView.cellHeight)
            if (gridView.cells.length) {
                // the halves of a cell: a half tile may be in each
                row = Math.floor(2 * adjustedY / gridView.cellHeight) / 2
                if (!forDrop)
                    return TileLayout.tileAt(gridView.cells, col, row)
                // asked at every step of the finger, another answer only over another cell
                var cell = [startIndex, cols, col, row].join(" ")
                if (cell !== dropCell) {
                    dropCell = cell
                    dropPlace = TileLayout.dropIndex(heldSizes, cols, startIndex, col, row)
                }
                return dropPlace
            }
            var idx = row * cols + col
            // appModel is a list of tiles (a JS array in QML): it has length, not count. With
            // count the check never held, and a press below the last tile (the tiles to add of
            // the edit mode) read past the end
            var n = appModel.length !== undefined ? appModel.length : appModel.count
            if (idx < 0) return -1
            if (idx >= n) return forDrop ? n : -1
            return idx
        }
        // The held tile goes to the place under the finger; past the end, the last one; where a drop moves nothing
        // (beside the tiles, on the tile size row), back to its own
        function carry() {
            var idx = holdStill ? -1 : indexAtMouse(mouseX, mouseY, true)
            idx = idx === -1 ? startIndex : Math.min(idx, tileRepeater.count - 1)
            if (idx !== newIndex) {
                gridView.movePlace(newIndex, idx)
                newIndex = idx
            }
        }
        // The edge of the tile of the panel under the finger (tileEdges.edgeAt), "" - none; resizing: it is pulled
        property string edge: ""
        property bool resizing: false
        property bool edgeLeft: false
        // the left end of the card and its width, or its height, as the pull began; edgeNow: that length by the finger
        property real edgeStart: 0
        property real edgeLength: 0
        property real edgeNow: 0
        // the tile, its cells, its index in the list and the sizes of the list, as the pull began; where it stands now
        property QtObject sizedTile: null
        property var sizedCells: [1, 1]
        property bool sizedCanBeHalf: false
        property var sizedList: []
        property int sizedIndex: -1
        property int sizedPlace: -1
        // the list of the move just before the pull is still to come
        property bool sizedWaiting: false
        // The finger on the handle has moved. True: it pulls the edge, or may still do so
        function pullEdge() {
            var side = edge === "x"
            var along = side ? mouseX - pressX : mouseY - pressY
            if (!resizing) {
                if (Math.abs(along) <= 8) {
                    // past the handle the other way: no pull and no tap. Up or down it scrolls the page
                    if (Math.abs(side ? mouseY - pressY : mouseX - pressX) > 10) {
                        edge = ""
                        isSwiping = true
                    }
                    return edge !== ""
                }
                sizedWaiting = gridView.moveSent
                if (sizedWaiting)
                    gridView.forgetMove()
                sizedIndex = chartPanelIndex()
                if (sizedIndex < 0) {
                    edge = ""
                    return false
                }
                sizedTile = chartPanelTile
                sizedCells = [sizedTile.cellColumns, sizedTile.cellRows]
                sizedCanBeHalf = tileEdges.canBeHalf
                sizedList = tileSizeList()
                sizedPlace = sizedIndex
                edgeLeft = tileEdges.handleLeft
                edgeStart = tileEdges.x
                edgeLength = side ? tileEdges.width : tileEdges.height
                edgeNow = edgeLength
                resizing = true
            }
            var d = side && edgeLeft ? -along : along
            var one = side ? tileEdges.oneWidth : gridView.cardHeight(1)
            var cell = side ? gridView.cellWidth : gridView.cellHeight
            // a machine that connects in the middle of a pull may give the tile its buttons
            var half = !side && sizedCanBeHalf && tileCanBeHalf(sizedTile)
            edgeNow = Math.max(0.9 * (half ? gridView.cardHeight(0.5) : one), Math.min(one + 1.05 * cell, edgeLength + d))
            // the other size past the middle, not to and fro under a finger that stands still there
            var part = (edgeNow - one) / cell
            var had = side ? sizedTile.cellColumns : tileRowsOf(sizedTile)
            var cells = part > (had > 1 ? 0.45 : 0.55) ? 2 : half && part < (had < 1 ? -0.2 : -0.3) ? 0.5 : 1
            if (cells !== had) {
                // on a page of one column a tile may still have two: half a row goes with one only
                var columns = side ? cells : cells < 1 ? 1 : sizedCells[0], rows = side ? tileRowsOf(sizedTile) : cells
                var to = resizedIndex(sizedList, sizedIndex, columns, rows)
                resizeTile(sizedTile, sizedPlace, to, columns, rows)
                sizedPlace = to
            }
            return true
        }
        function leaveEdge() {
            edge = ""
            resizing = false
            sizedTile = null
        }
        // The finger is off: the size stays
        function dropEdge() {
            var tile = sizedTile
            leaveEdge()
            tileResized(tile, sizedIndex, sizedPlace, sizedWaiting)
        }
        // The pull did not end with the finger lifted: the size and the place from before it
        function putEdgeBack() {
            var tile = sizedTile
            leaveEdge()
            if (tile.cellColumns !== sizedCells[0] || tile.cellRows !== sizedCells[1])
                resizeTile(tile, sizedPlace, sizedIndex, sizedCells[0], sizedCells[1])
            if (sizedWaiting) {
                keptContentY = gridView.contentY
                gridView.moveSent = true
            }
            isSwiping = true
            fingerVelocity = 0
            lastScrollY = mouseY
        }
        // The held tile goes back to where it was taken
        function putBack() {
            if (currentId !== -1 && newIndex !== startIndex)
                gridView.movePlace(newIndex, startIndex)
            letGo()
        }
        // The edit mode was left or another list of tiles came while one was held: nothing to drop, and lifting the
        // finger is no tap either
        function letGo() {
            if (resizing)
                putEdgeBack()
            edge = ""
            if (currentId === -1)
                return
            autoScrollTimer.running = false
            currentId = -1
            startIndex = -1
            isSwiping = true
            fingerVelocity = 0
            lastScrollY = mouseY
        }

        id: loc
        enabled: window.lockTiles
        anchors.fill: parent

        onPressed: {
            // Modern look, edit mode: a finger on a flicking page stops it, as a Flickable does, and
            // that tap only stops it: no control under the finger is pressed on release
            stoppedFlick = editMode && gridView.flicking
            if (editMode) {
                gridView.cancelFlick()
                chartPanelScroll.stop()
            }
            landing.stop()
            // the list of the last move has not come (it does in 0.1 s, but not with the machine gone): the tiles stand
            // as in the list in use, which the numbers below are of
            if (gridView.moveSent)
                gridView.placesFromList()
            // a press anywhere closes the tooltip of a tile
            var onTip = tileInfoTip.visible ? loc.mapToItem(tileInfoTip, mouseX, mouseY) : null
            tileInfoPressedOn = onTip !== null && onTip.x >= 0 && onTip.y >= 0
                                && onTip.x < tileInfoTip.width && onTip.y < tileInfoTip.height
            tileInfoWasFor = tileInfoBadge ? tileInfoTile : null
            tileInfoBadge = null
            lastScrollY = mouseY
            pressX = mouseX
            pressY = mouseY
            edge = tileInfoPressedOn || stoppedFlick ? "" : tileEdges.edgeAt(mouseX, mouseY)
            isSwiping = false
            fingerVelocity = 0
            lastMoveTime = Date.now()
        }
        // Modern look, edit mode: the speed of the finger in px/s (down > 0), for the flick
        // on release - the grid is not interactive while the tiles are unlocked, loc scrolls it
        property real fingerVelocity: 0
        property real lastMoveTime: 0
        // where the finger came down: a slow scroll moves less than 5 px between two events
        property real pressX: 0
        property real pressY: 0
        // where the long press took the tile: the edge scroll starts from there
        property real holdX: 0
        property real holdY: 0
        // The long press closed the panel of the tile options and the finger has not moved since: with the whole page
        // back the tiles may have moved under it, and lifting it is not a drop on another tile
        property bool holdStill: false
        // the press stopped a flick of the page (edit mode)
        property bool stoppedFlick: false

        onPressAndHold: {
            // a hold on the tooltip of a tile takes no tile under it, one on a handle only waits to pull it
            if (isSwiping || tileInfoPressedOn || edge !== "") return
            var idx = indexAtMouse(mouseX, mouseY)
            holdX = mouseX
            holdY = mouseY
            holdStill = idx !== -1 && chartPanelTile !== null
            if (idx !== -1) {
                // the whole page for the tile to go to
                chartPanelTile = null
                // held for longer than the list of the last move takes: it will not come
                if (gridView.moveSent)
                    gridView.forgetMove()
                startIndex = idx
                newIndex = idx
                heldSizes = gridView.tileSizes
                dropCell = ""
                currentId = appModel[idx].gridId
                tileName = appModel[idx].name
            } else {
                currentId = -1
                tileName = ""
            }
        }

        onReleased: {
            autoScrollTimer.running = false
            if (resizing) {
                dropEdge()
                tileInfoWasFor = null
                return
            }
            edge = ""
            // Modern look, edit mode: a tap that neither moved a tile nor scrolled goes
            // to the control under it (remove, add, tile size)
            if (currentId === -1 && !isSwiping && !stoppedFlick && editMode) {
                var c = tileInfoPressedOn ? null : editControlAt(gridView.contentItem, mouseX, mouseY)
                if (c) {
                    c.editAction()
                } else if (!tileInfoPressedOn && tileInfoWasFor === null) {
                    // the options of the tile under the finger; an empty place closes them (a tap that closed a
                    // tooltip does only that)
                    var tapped = indexAtMouse(mouseX, mouseY)
                    if (tapped !== -1)
                        openChartPanel(appModel[tapped])
                    else
                        chartPanelTile = null
                }
            }
            if (currentId !== -1) {
                carry()
                var idx = indexAtMouse(mouseX, mouseY, true)
                if (idx !== -1 && idx !== startIndex && !holdStill) {
                    // moveTile() saves the order and sets a new appModel: the page keeps its place, as after + and -
                    keptContentY = gridView.contentY
                    gridView.moveSent = true
                    // its name now: a changed one would move nothing
                    rootItem.moveTile(appModel[startIndex].name, idx, startIndex)
                }
                ghostTile.land(newIndex)
            } else if (editMode && isSwiping && Date.now() - lastMoveTime < 100
                       && Math.abs(fingerVelocity) > 300) {
                // the page goes on by the speed of the finger (Flickable.flick works on a grid that
                // is not interactive: qquickflickable.cpp v5.15.0:1843, the same in 6.8.2)
                gridView.flick(0, fingerVelocity)
            }
            currentId = -1
            startIndex = -1
            isSwiping = false
            tileInfoWasFor = null
            tileInfoPressedOn = false
        }

        // The press taken away (a popup, the app sent to the background): no release comes, so the
        // edge scroll would run on and the next tap would still carry the held tile. It goes back to its place
        onCanceled: {
            autoScrollTimer.running = false
            putBack()
            tileName = ""
            isSwiping = false
            stoppedFlick = false
            tileInfoWasFor = null
            tileInfoPressedOn = false
        }

        onPositionChanged: {
            if (edge !== "" && pullEdge())
                return
            if (currentId === -1) {
                // No drag in progress: scroll the grid like a normal flick
                var dy = mouseY - lastScrollY
                if (Math.abs(dy) > 5 || (editMode && Math.abs(mouseY - pressY) > 10)) isSwiping = true
                gridView.contentY = gridView.clampContentY(gridView.contentY - dy)
                var now = Date.now()
                var dt = now - lastMoveTime
                if (dt > 0) {
                    // smoothed: one late event must not make or kill a flick
                    var v = dy * 1000 / dt
                    fingerVelocity = dt > 100 ? v : 0.6 * v + 0.4 * fingerVelocity
                }
                lastMoveTime = now
                lastScrollY = mouseY
                return
            }
            if (Math.abs(mouseX - holdX) > 10 || Math.abs(mouseY - holdY) > 10)
                holdStill = false
            var edgeZone = 80
            var nearBottom = mouseY > gridView.height - edgeZone
            var nearTop = mouseY < edgeZone
            // Modern look, edit mode: a tile held by the edge scrolls the page only once the
            // finger goes on to that edge. A tile of the top row taken by a long press lies in the zone
            // already, and the timer took the page up to its top while the finger stood still
            if (editMode) {
                nearBottom = nearBottom && mouseY > holdY + 16
                nearTop = nearTop && mouseY < holdY - 16
            }
            if (nearBottom || nearTop)
                autoScrollTimer.running = true
            else
                autoScrollTimer.running = false

            carry()
        }
    }

    // Edit mode: the options of a tile. On the page itself and above its footer (z 1): over the video there,
    // and over loc, which takes the presses of the whole page
    Loader {
        id: chartPanel
        parent: homePage
        z: 2
        active: editMode
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        // For VoiceOver too the panel lies over the page, not under it
        onLoaded: rootItem.accessibilityStackBefore(chartPanel, homePage.contentItem)
        sourceComponent: ChartTilePanel {
            tile: chartPanelTile
            title: chartPanelTitle(tile)
            readonly property var info: tileInfo(tile)
            description: info ? info.description : ""
            twoColumns: chartPanel.parent.width > chartPanel.parent.height
            twoCells: gridView.tileColumns > 1
            // 60 % of the page at most, and the tile with 8 above and below it stays in sight - down to a height
            // that still shows some of the options. A tile two cells high does not fit above it on a low page: only its
            // upper part, with the value
            maxHeight: tileRows > 1 ? 0.6 * chartPanel.parent.height
                                    : Math.min(0.6 * chartPanel.parent.height,
                                               Math.max(160, chartPanel.parent.height - gridView.cardHeight(1) - 16))
            hasChart: tile !== null && rootItem.tileChartMetric(tile) !== ""
            isGoal: tile !== null && tile.chartMetric === "goal"
            canBeHalf: tile !== null && tileCanBeHalf(tile)
            onSizeChosen: (columns, rows) => chooseTileSize(tile, columns, rows)
            onCloseRequested: closeChartPanel()
        }
    }
}
