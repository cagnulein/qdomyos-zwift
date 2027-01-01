import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Controls.Material 2.12
import QtQuick.Layouts 1.12

// The goal of the workout: a distance or a time. From the menu and from a tap on the Goal tile, in both looks
UiPopup {
    id: goalPopup
    objectName: "workoutGoalPopup"

    // homeform::workoutGoalOptions() when it opened
    property var options: ({})
    property string type: "distance"
    readonly property bool timed: type === "time"
    readonly property string unit: timed ? qsTr("min") : options.unit || ""
    readonly property var presets: (timed ? options.times : options.distances) || []
    // of - and +
    readonly property real stepSize: timed ? 5 : options.distanceStep || 1
    // the numbers typed, one for each type
    property string distanceText: ""
    property string minutesText: ""

    readonly property real amount: Number(amountField.text.trim().replace(",", "."))
    // as homeform::setWorkoutGoal(), which takes the same limits
    readonly property bool valid: amountField.text.trim() !== "" && isFinite(amount)
                                  && (timed ? amount >= 1 && amount <= 1439 && Math.floor(amount) === amount
                                            : amount >= 0.1 && amount <= 1000)

    function openGoal() {
        options = rootItem.workoutGoalOptions()
        distanceText = String(options.distance)
        minutesText = String(options.minutes)
        type = options.type
        amountField.text = timed ? minutesText : distanceText
        open()
    }
    function chooseType(name) {
        if (type === name)
            return
        if (timed)
            minutesText = amountField.text
        else
            distanceText = amountField.text
        type = name
        amountField.text = timed ? minutesText : distanceText
    }
    // to the next multiple of the step: 5 km on a bike, 500 m on a rower, 1 km on the others, 5 minutes
    function step(way) {
        var size = stepSize
        var from = isFinite(amount) ? amount : 0
        var next = way > 0 ? Math.floor(from / size + 1e-6) * size + size : Math.ceil(from / size - 1e-6) * size - size
        amountField.text = String(Math.min(next, timed ? 1439 : 1000))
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
                    width: parent.width + 8
                    base: goalPopup.modern ? window.ui.surfaceHigh : goalPopup.Material.dialogColor
                    caption: qsTr("Goal:")
                    values: [qsTr("Distance"), qsTr("Time")]
                    current: values[goalPopup.timed ? 1 : 0]
                    onChosen: (value) => goalPopup.chooseType(values.indexOf(value) === 1 ? "time" : "distance")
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
                        inputMethodHints: goalPopup.timed ? Qt.ImhDigitsOnly : Qt.ImhFormattedNumbersOnly
                        selectByMouse: true
                        invalid: text.trim() !== "" && !goalPopup.valid
                        Accessible.name: (goalPopup.timed ? qsTr("Time") : qsTr("Distance")) + ", " + text + " " + goalPopup.unit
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
                    width: parent.width + 8
                    base: goalPopup.modern ? window.ui.surfaceHigh : goalPopup.Material.dialogColor
                    caption: goalPopup.timed ? qsTr("Time") : qsTr("Distance")
                    values: goalPopup.presets
                    current: goalPopup.valid ? goalPopup.amount : -1
                    onChosen: (value) => amountField.text = String(value)
                }
                Label {
                    width: parent.width
                    text: qsTr("The Goal tile shows how much is left. The goal does not stop the workout.")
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
