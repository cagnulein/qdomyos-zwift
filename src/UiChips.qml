import QtQuick 2.12

// Modern look: the few values of an option as chips (Material 3: 32 high, corner 8, 48 of touch), all of them in
// sight and the current one filled. They go on in the next row when the width ends.
// Each item is the chip with the touch area around it: 8 to the next chip of the row belong to it, and 8 above and below,
// with closeRows 4 (the rows are 8 apart, as the chips); the touch area then reaches 4 over the next row or the edge
Flow {
    id: chips

    property var values: []
    property var current
    // What the chips lie on (UiFrame needs an opaque fill)
    property color base: window.ui.surface
    // A screen reader says it before the text of a chip: "Minutes shown: 5"
    property string caption: ""
    // In a window of its own: read while it is open, not left out as the chips of the page under it
    property bool inWindow: false
    readonly property bool covered: window.modalOpen && !inWindow
    property bool closeRows: false
    topPadding: closeRows ? 4 : 0
    bottomPadding: topPadding
    signal chosen(var value)

    Repeater {
        model: chips.values
        Item {
            id: chip
            readonly property bool selected: modelData === chips.current
            width: Math.min(Math.max(48, chipText.implicitWidth + 24) + 8, chips.width)
            height: chips.closeRows ? frame.height + 8 : Math.max(48, frame.height + 8)

            UiFrame {
                id: frame
                width: parent.width - 8
                height: Math.max(32, chipText.implicitHeight + 12)
                anchors.verticalCenter: parent.verticalCenter
                radius: 8
                base: chips.base
                fill: chip.selected ? window.ui.alpha(window.ui.accent, 0.24) : chips.base
                // ui.outline is about 1.4 : 1 on a card, too faint for the edge of a control
                stroke: chip.selected ? window.ui.accent : Qt.tint(chips.base, window.ui.alpha(window.ui.textMuted, 0.75))
                strokeWidth: 1
                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    color: window.ui.textMain
                    opacity: 0.10
                    visible: chipArea.pressed
                }
                Text {
                    id: chipText
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: modelData
                    color: window.ui.textMain
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    Accessible.ignored: true
                }
            }
            MouseArea {
                id: chipArea
                anchors.fill: parent
                anchors.topMargin: chips.closeRows ? -4 : 0
                anchors.bottomMargin: anchors.topMargin
                onClicked: chips.chosen(modelData)
                Accessible.ignored: true
            }
            Accessible.role: Accessible.RadioButton
            Accessible.name: (chips.caption !== "" ? chips.caption + " " : "") + chipText.text
            Accessible.checkable: true
            Accessible.checked: selected
            Accessible.focusable: !chips.covered
            Accessible.ignored: chips.covered
            Accessible.onPressAction: chips.chosen(modelData)
        }
    }
}
