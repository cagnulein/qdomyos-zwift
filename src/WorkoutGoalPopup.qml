import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Controls.Material 2.12
import QtQuick.Layouts 1.12

// The goal of the workout: a distance, a time, calories or elevation gain. From the menu and from a tap on the Goal tile,
// in both looks
UiPopup {
    id: goalPopup
    objectName: "workoutGoalPopup"

    // homeform::workoutGoalOptions() when it opened
    property var options: ({})
    property string type: "distance"
    // those of this machine, and the chosen one
    readonly property var goals: options.goals || []
    readonly property var goal: goals.filter(one => one.type === type)[0] || ({})
    readonly property string unit: type === "time" ? qsTr("min") : goal.unit || ""
    // of - and +
    readonly property real stepSize: goal.step || 1
    readonly property var names: ({ distance: qsTr("Distance"), time: qsTr("Time"), calories: qsTr("Calories"),
                                    elevation: qsTr("Elevation") })
    // the numbers typed, one for each type
    property var texts: ({})

    readonly property real amount: Number(amountField.text.trim().replace(",", "."))
    // homeform::setWorkoutGoal() takes the same limits
    readonly property bool valid: amountField.text.trim() !== "" && isFinite(amount) && amount >= goal.minimum
                                  && amount <= goal.maximum && (!goal.whole || Math.floor(amount) === amount)

    function openGoal() {
        options = rootItem.workoutGoalOptions()
        texts = {}
        goals.forEach(one => texts[one.type] = String(one.amount))
        type = options.type
        amountField.text = texts[type]
        open()
    }
    function chooseType(name) {
        if (type === name)
            return
        texts[type] = amountField.text
        type = name
        amountField.text = texts[type]
    }
    // to the next multiple of the step
    function step(way) {
        var size = stepSize
        var from = isFinite(amount) ? amount : 0
        var next = way > 0 ? Math.floor(from / size + 1e-6) * size + size : Math.ceil(from / size - 1e-6) * size - size
        amountField.text = String(Math.min(next, goal.maximum))
        // A screen reader stays on the button and does not say the new number by itself
        rootItem.announceForAccessibility(amountField.text + " " + unit)
    }

    parent: Overlay.overlay
    modernRadius: 28
    readonly property real roomTop: 12 + window.getTopPadding()
    readonly property real roomBottom: 12 + window.getBottomPadding()
    readonly property real roomLeft: window.getLeftPadding()
    readonly property real roomRight: window.getRightPadding()
    x: Math.round(roomLeft + (parent.width - roomLeft - roomRight - width) / 2)
    y: Math.round(roomTop + (parent.height - roomTop - roomBottom - height) / 2)
    width: Math.min(420, parent.width - roomLeft - roomRight - 32)
    height: Math.min(column.implicitHeight + 12 + buttons.implicitHeight + topPadding + bottomPadding,
                     parent.height - roomTop - roomBottom)
    padding: 24
    modal: true
    focus: true
    // iOS: VoiceOver took the element at the place of the pressed tile
    onOpened: if (Qt.platform.os === "ios") rootItem.accessibilityFocus(title)

    contentItem: Item {
        Flickable {
            anchors { left: parent.left; right: parent.right; top: parent.top; bottom: buttons.top; bottomMargin: 12 }
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.AutoFlickIfNeeded
            ScrollIndicator.vertical: ScrollIndicator {}

            Column {
                id: column
                width: parent.width
                spacing: 12

                Label {
                    id: title
                    width: parent.width
                    text: qsTr("Workout Goal")
                    font.pixelSize: goalPopup.modern ? window.ui.fontTitle : window.fontPx(18)
                    font.weight: Font.DemiBold
                    color: window.ui.ink(Material.foreground)
                    wrapMode: Text.WordWrap
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                UiChips {
                    inWindow: true
                    width: parent.width + 8
                    base: goalPopup.modern ? window.ui.surfaceHigh : goalPopup.Material.dialogColor
                    caption: qsTr("Goal:")
                    closeRows: true
                    values: goalPopup.goals.map(one => goalPopup.names[one.type])
                    current: goalPopup.names[goalPopup.type]
                    onChosen: (value) => goalPopup.chooseType(goalPopup.goals[values.indexOf(value)].type)
                }
                RowLayout {
                    width: parent.width
                    spacing: 8
                    UiButton {
                        text: "\u2212"
                        cardSurface: true
                        font.pixelSize: window.ui.fontTitle
                        enabled: goalPopup.amount > goalPopup.stepSize
                        onClicked: goalPopup.step(-1)
                        Accessible.name: qsTr("Decrease")
                    }
                    UiTextField {
                        id: amountField
                        objectName: "workoutGoalField"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                        font.pixelSize: window.ui.fontTitle
                        font.weight: Font.DemiBold
                        inputMethodHints: goalPopup.goal.whole ? Qt.ImhDigitsOnly : Qt.ImhFormattedNumbersOnly
                        selectByMouse: true
                        invalid: text.trim() !== "" && !goalPopup.valid
                        // the number last: VoiceOver reads the value of a field too and leaves it out of the name then
                        Accessible.name: goalPopup.names[goalPopup.type] + ", " + goalPopup.unit + ": " + text
                    }
                    Label {
                        text: goalPopup.unit
                        font.pixelSize: window.ui.fontBody
                        color: window.ui.ink(Material.foreground)
                        Accessible.ignored: true
                    }
                    UiButton {
                        text: "+"
                        cardSurface: true
                        font.pixelSize: window.ui.fontTitle
                        enabled: goalPopup.valid || amountField.text.trim() === ""
                        onClicked: goalPopup.step(1)
                        Accessible.name: qsTr("Increase")
                    }
                }
                UiChips {
                    inWindow: true
                    width: parent.width + 8
                    base: goalPopup.modern ? window.ui.surfaceHigh : goalPopup.Material.dialogColor
                    closeRows: true
                    caption: goalPopup.names[goalPopup.type]
                    values: goalPopup.goal.presets || []
                    current: goalPopup.valid ? goalPopup.amount : -1
                    onChosen: (value) => amountField.text = String(value)
                }
                // the goal counts from the start of the workout, not from now
                Label {
                    width: parent.width
                    visible: !!goalPopup.goal.done
                    text: qsTr("Done so far: %1").arg(goalPopup.goal.done || "")
                    font.pixelSize: goalPopup.modern ? window.ui.fontLabelLarge : window.fontPx(14)
                    color: window.ui.ink(Material.foreground)
                    wrapMode: Text.WordWrap
                }
                Label {
                    width: parent.width
                    text: (goalPopup.goal.needsIncline === true ? qsTr("Elevation is counted only while there is an incline.") + " " : "")
                          + qsTr("The Goal tile shows how much is left. The goal does not stop the workout.")
                    font.pixelSize: goalPopup.modern ? window.ui.fontCaption : window.fontPx(13)
                    color: goalPopup.modern ? window.ui.textMuted : Material.foreground
                    wrapMode: Text.WordWrap
                }
            }
        }
        // Always on the screen, only the rest is scrolled. From the right, in rows when a large text needs them
        Flow {
            id: buttons
            anchors.bottom: parent.bottom
            width: parent.width
            spacing: 8
            layoutDirection: Qt.RightToLeft
            UiButton {
                objectName: "workoutGoalSave"
                text: qsTr("Save")
                highlighted: true
                enabled: goalPopup.valid
                onClicked: {
                    rootItem.setWorkoutGoal(goalPopup.type, goalPopup.amount)
                    goalPopup.close()
                }
            }
            UiButton {
                text: qsTr("Cancel")
                cardSurface: true
                onClicked: goalPopup.close()
            }
            UiButton {
                objectName: "workoutGoalNone"
                text: qsTr("No goal")
                cardSurface: true
                visible: goalPopup.options.on === true
                onClicked: {
                    rootItem.clearWorkoutGoal()
                    goalPopup.close()
                }
            }
        }
    }
}
