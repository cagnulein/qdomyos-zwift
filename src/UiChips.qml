import QtQuick 2.12

// Modern look: the few values of an option as chips (Material 3: 32 high, corner 8, 48 of touch), all of them in
// sight and the current one filled. They go on in the next row when the width ends.
// Each item is the chip with the touch area around it: 8 to the next chip of the row belong to it, and 8 above and below
Flow {
    id: chips

    property var values: []
    // the texts of the values, in the same order
    property var labels: values
    property var current
    // What the chips lie on (UiFrame needs an opaque fill)
    property color base: window.ui.surface
    // A screen reader says it before the text of a chip: "Metric: Heart"
    property string caption: ""
    signal chosen(var value)

    // of all the chips in one row, with the 8 after the last one
    readonly property real rowWidth: {
        var sum = 0
        for (var i = 0; i < repeater.count; i++) {
            var item = repeater.itemAt(i)
            sum += item ? item.naturalWidth : 0
        }
        return sum
    }

    Repeater {
        id: repeater
        model: chips.values
        Item {
            id: chip
            readonly property bool selected: modelData === chips.current
            readonly property real naturalWidth: Math.max(48, chipText.implicitWidth + 24) + 8
            width: Math.min(naturalWidth, chips.width)
            height: Math.max(48, frame.height + 8)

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
                    text: chips.labels[index]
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
                onClicked: chips.chosen(modelData)
                Accessible.ignored: true
            }
            Accessible.role: Accessible.RadioButton
            Accessible.name: (chips.caption !== "" ? chips.caption + " " : "") + chipText.text
            Accessible.checkable: true
            Accessible.checked: selected
            Accessible.focusable: true
            Accessible.onPressAction: chips.chosen(modelData)
        }
    }
}
