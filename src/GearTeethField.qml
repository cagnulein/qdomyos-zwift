import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.3
import "GearTableRules.js" as GearTableRules

// Wahoo Options, modern look: the teeth of the chainrings or of the cassette, each as a chip. A tap opens a card with the
// usual sets and a grid of teeth: nothing to type. Nothing is saved here: the page takes the list of chosen()
ColumnLayout {
    id: field

    property string caption: ""
    property bool cassette: false
    // The smallest first; empty when nothing is chosen or the numbers of the table are not teeth
    property var teeth: []
    // The other field waits for this one: an empty one is outlined
    property bool needed: false
    readonly property int most: cassette ? GearTableRules.MOST_COGS : GearTableRules.MOST_RINGS
    //: %1 - the largest number of cogs
    readonly property string hint: (cassette ? qsTr("Choose a cassette or its cogs, up to %1")
    //: %1 - the largest number of chainrings
                                             : qsTr("Choose the chainrings, up to %1")).arg(most)
    signal chosen(var list)

    function open() {
        picker.picked = teeth
        picker.open()
    }

    spacing: 4

    Label {
        text: field.caption
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: window.ui.textMain
        font.pixelSize: window.ui.fontLabelLarge
        // said with the field
        Accessible.ignored: true
    }
    UiFrame {
        Layout.fillWidth: true
        implicitHeight: Math.max(48, chips.height + 16)
        radius: 12
        fill: area.pressed ? window.ui.surfaceHigh : window.ui.surfaceHighest
        stroke: window.ui.danger // style-check: ok the empty field the other one waits for
        strokeWidth: field.needed && field.teeth.length === 0 ? 1 : 0

        Accessible.role: Accessible.Button
        Accessible.name: field.caption + ": " + (field.teeth.length > 0 ? field.teeth.join(", ") : field.hint)
        Accessible.focusable: true
        Accessible.onPressAction: field.open()

        Flow {
            id: chips
            anchors.left: parent.left
            anchors.right: arrow.left
            anchors.leftMargin: 10
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            Repeater {
                model: field.teeth
                Rectangle {
                    width: Math.max(32, number.implicitWidth + 14)
                    height: Math.max(28, number.implicitHeight + 8)
                    radius: 8
                    color: window.ui.surface
                    Text {
                        id: number
                        anchors.centerIn: parent
                        text: modelData
                        color: window.ui.textMain
                        font.pixelSize: window.ui.fontLabelLarge
                        Accessible.ignored: true
                    }
                }
            }
            Label {
                visible: field.teeth.length === 0
                width: parent.width
                text: field.hint
                wrapMode: Text.WordWrap
                color: window.ui.textMuted
                font.pixelSize: window.ui.fontLabelLarge
                Accessible.ignored: true
            }
        }
        UiIcon {
            id: arrow
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 24
            height: 24
            name: "expand_more"
            color: window.ui.textMuted
        }
        MouseArea {
            id: area
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: field.open()
            Accessible.ignored: true
        }
    }

    UiPopup {
        id: picker
        property var picked: []
        readonly property var sets: field.cassette ? GearTableRules.CASSETTES : GearTableRules.CHAINRINGS
        readonly property bool full: picked.length >= field.most

        parent: Overlay.overlay
        modernRadius: 28
        modal: true
        focus: true
        padding: 20
        // the overlay also covers the system bars (edge to edge): the card stays clear of them
        readonly property real roomTop: 12 + window.getTopPadding()
        readonly property real roomBottom: 12 + window.getBottomPadding()
        readonly property real roomLeft: window.getLeftPadding()
        readonly property real roomRight: window.getRightPadding()
        width: Math.min(440, parent.width - roomLeft - roomRight - 24)
        height: Math.min(title.height + body.contentHeight + buttons.height + 2 * 12 + topPadding + bottomPadding,
                         parent.height - roomTop - roomBottom)
        x: Math.round(roomLeft + (parent.width - roomLeft - roomRight - width) / 2)
        y: Math.round(roomTop + (parent.height - roomTop - roomBottom - height) / 2)
        // iOS: VoiceOver sees only the open card, not the page under it, as the list of UiComboBox
        onAboutToShow: if (Qt.platform.os === "ios") rootItem.setAccessibilityModalPopup(picker, true)
        onClosed: if (Qt.platform.os === "ios") rootItem.setAccessibilityModalPopup(picker, false)
        onOpened: {
            body.contentY = 0
            // VoiceOver took the element at the place of the pressed field, in the middle of the grid
            if (Qt.platform.os === "ios")
                rootItem.accessibilityFocus(title)
        }

        contentItem: Item {
            Label {
                id: title
                width: parent.width
                text: field.caption + "  " + picker.picked.length + " / " + field.most
                wrapMode: Text.WordWrap
                color: window.ui.textMain
                font.pixelSize: window.ui.fontTitle
                font.weight: Font.Medium
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Flickable {
                id: body
                anchors.top: title.bottom
                anchors.topMargin: 12
                anchors.bottom: buttons.top
                anchors.bottomMargin: 12
                width: parent.width
                contentHeight: list.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: list
                    width: parent.width
                    spacing: 8
                    Label {
                        width: parent.width
                        text: field.hint
                        wrapMode: Text.WordWrap
                        color: window.ui.textMuted
                        font.pixelSize: window.fontHint
                        Accessible.focusable: true
                    }
                    UiChips {
                        width: parent.width
                        base: window.ui.surfaceHigh
                        inWindow: true
                        caption: field.caption
                        values: picker.sets.map(function (set) { return GearTableRules.setName(set, field.cassette) })
                        // a cassette of one's own can have the ends of a usual one: the whole set is compared
                        current: picker.sets.some(function (set) { return set.join() === picker.picked.join() })
                                 ? GearTableRules.setName(picker.picked, field.cassette) : ""
                        onChosen: picker.picked = picker.sets[values.indexOf(value)]
                    }
                    Grid {
                        id: grid
                        width: parent.width
                        // each row starts with a round number: 10, 15, 20
                        columns: 5
                        Repeater {
                            model: GearTableRules.choices(field.cassette, field.teeth)
                            Item {
                                id: cell
                                readonly property int value: modelData
                                readonly property bool empty: modelData === 0
                                readonly property bool on: picker.picked.indexOf(modelData) >= 0
                                width: grid.width / grid.columns
                                height: Math.max(48, cellText.implicitHeight + 16)
                                enabled: !empty && (on || !picker.full)
                                // not "visible": a Grid would close the empty place
                                opacity: empty ? 0 : enabled ? 1 : 0.5
                                function toggle() {
                                    picker.picked = GearTableRules.toggled(picker.picked, modelData, field.most)
                                }
                                Accessible.role: Accessible.CheckBox
                                Accessible.name: modelData
                                Accessible.checkable: true
                                Accessible.checked: on
                                Accessible.focusable: !empty
                                Accessible.ignored: empty
                                Accessible.onPressAction: if (enabled) toggle()
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 2
                                    radius: 12
                                    color: cell.on ? window.ui.accent : cellArea.pressed ? window.ui.outline : window.ui.surfaceHighest
                                }
                                Text {
                                    id: cellText
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: cell.on ? window.ui.accentInk : window.ui.textMain
                                    font.pixelSize: window.ui.fontBody
                                    font.weight: cell.on ? Font.Medium : Font.Normal
                                    Accessible.ignored: true
                                }
                                MouseArea {
                                    id: cellArea
                                    anchors.fill: parent
                                    onClicked: cell.toggle()
                                    Accessible.ignored: true
                                }
                            }
                        }
                    }
                }
            }
            // At the right, OK the last; one above another when a large text leaves no room
            Flow {
                id: buttons
                anchors.bottom: parent.bottom
                width: parent.width
                spacing: 8
                layoutDirection: Qt.RightToLeft
                UiButton {
                    text: qsTranslate("settings", "OK")
                    applyOnSelect: false
                    highlighted: true
                    enabled: picker.picked.length > 0
                    onClicked: {
                        picker.close()
                        field.chosen(picker.picked)
                    }
                }
                UiButton {
                    text: qsTranslate("settings", "Clear")
                    cardSurface: true
                    enabled: picker.picked.length > 0
                    onClicked: picker.picked = []
                }
            }
        }
    }
}
