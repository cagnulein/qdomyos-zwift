import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Controls.Material 2.12
import QtQuick.Layouts 1.3
import "MachineTypes.js" as MachineTypes

// The kinds of machine as one row of chips above the settings (MachineFilter.qml). A row too wide for the page scrolls
// sideways: the chips fade out at the edge that hides more of them, with an arrow over it
Item {
    id: strip

    property var filter
    readonly property bool modern: window.ui.modern
    readonly property color base: modern ? window.ui.bg : Material.backgroundColor
    readonly property color ink: modern ? window.ui.textMain : Material.foreground
    readonly property color accent: modern ? window.ui.accent : Material.accent

    readonly property var kinds: ["all"].concat(MachineTypes.kinds)

    Layout.fillWidth: true
    implicitHeight: row.implicitHeight

    function show(chip) {
        arrowMotion.stop()
        // Clear of the arrows, which cover the edges
        var left = chip.x - scroller.sidewaysMargin
        var right = chip.x + chip.width + scroller.sidewaysMargin
        if (left < scroller.contentX)
            scroller.contentX = Math.max(0, left)
        else if (right > scroller.contentX + scroller.width)
            scroller.contentX = Math.max(0, Math.min(left, Math.min(right, scroller.contentWidth) - scroller.width))
    }
    function showCurrent() {
        var current = repeater.itemAt(kinds.indexOf(filter.current))
        if (current && scroller.width > 0)
            show(current)
    }
    // From the start of the row: no further than the chosen chip needs
    function layOut() {
        scroller.contentX = 0
        showCurrent()
    }

    Connections {
        target: strip.filter
        function onCurrentChanged() { strip.showCurrent() }
    }

    Flickable {
        id: scroller
        anchors.fill: parent
        // without the gap after the last chip
        contentWidth: row.width - 8
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // All the chips fit: the finger and the wheel are for the page
        interactive: contentWidth > width
        // Android: brings the chip TalkBack moves to clear of the arrows (scrollItemIntoView() in main.cpp)
        readonly property real sidewaysMargin: 40
        // Laid out for the first time, or the screen was turned: the chosen chip stays in sight
        onWidthChanged: strip.layOut()
        // The check mark moved to another chip, or the texts changed: no jump to the start of the row
        onContentWidthChanged: strip.showCurrent()

        NumberAnimation { id: arrowMotion; target: scroller; property: "contentX"; duration: 200; easing.type: Easing.OutCubic }

        Row {
            id: row
            Repeater {
                id: repeater
                model: strip.kinds
                // The chip with the touch area around it (Material 3: 32 high, 48 of touch), 8 to the next one
                Item {
                    id: chip
                    readonly property bool selected: modelData === strip.filter.current
                    width: Math.max(48, content.width + 24) + 8
                    height: Math.max(48, frame.height + 16)

                    UiFrame {
                        id: frame
                        width: parent.width - 8
                        height: Math.max(32, chipText.implicitHeight + 12)
                        anchors.verticalCenter: parent.verticalCenter
                        radius: 8
                        base: strip.base
                        fill: !chip.selected ? strip.base
                            : strip.modern ? window.ui.alpha(strip.accent, 0.24) : strip.accent
                        stroke: chip.selected ? strip.accent : Qt.tint(strip.base, window.ui.alpha(strip.ink, 0.5))
                        strokeWidth: 1

                        Rectangle {
                            anchors.fill: parent
                            radius: parent.radius
                            color: strip.ink
                            opacity: 0.10
                            visible: chipArea.pressed
                        }
                        Row {
                            id: content
                            anchors.centerIn: parent
                            spacing: 4
                            UiIcon {
                                visible: chip.selected
                                anchors.verticalCenter: parent.verticalCenter
                                width: 18
                                height: 18
                                name: "check"
                                color: chipText.color
                            }
                            Text {
                                id: chipText
                                anchors.verticalCenter: parent.verticalCenter
                                text: strip.filter.names[modelData]
                                font.pixelSize: strip.modern ? window.ui.fontLabelLarge : window.fontPx(14)
                                font.weight: Font.Medium
                                // Classic: dark on the pink accent, as the text on a Material button in it
                                color: strip.modern || !chip.selected ? strip.ink : "#1A1C20"
                                Accessible.ignored: true
                            }
                        }
                    }
                    MouseArea {
                        id: chipArea
                        anchors.fill: parent
                        onClicked: strip.filter.choose(modelData)
                        Accessible.ignored: true
                    }
                    Accessible.role: Accessible.RadioButton
                    //: Screen reader, a chip above the settings: "Settings for: Bike"
                    Accessible.name: qsTr("Settings for: %1").arg(chipText.text)
                    Accessible.checkable: true
                    Accessible.checked: selected
                    Accessible.focusable: true
                    Accessible.onPressAction: strip.filter.choose(modelData)
                }
            }
        }
    }

    // More chips past an edge. Not for a screen reader: it moves from chip to chip
    Repeater {
        model: [-1, 1]
        Item {
            id: edge
            readonly property bool atRight: modelData > 0
            x: atRight ? strip.width - width : 0
            width: 48
            height: strip.height
            visible: atRight ? scroller.contentX + scroller.width < scroller.contentWidth - 1 : scroller.contentX > 1

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: edge.atRight ? window.ui.alpha(strip.base, 0) : strip.base }
                    GradientStop { position: 0.5; color: strip.base }
                    GradientStop { position: 1; color: edge.atRight ? strip.base : window.ui.alpha(strip.base, 0) }
                }
            }
            UiIcon {
                x: edge.atRight ? parent.width - width : 0
                anchors.verticalCenter: parent.verticalCenter
                name: edge.atRight ? "chevron_right" : "chevron_left"
                color: strip.ink
            }
            MouseArea {
                anchors.fill: parent
                Accessible.ignored: true
                onClicked: {
                    arrowMotion.to = Math.max(0, Math.min(scroller.contentX + modelData * scroller.width * 0.6,
                                                          scroller.contentWidth - scroller.width))
                    arrowMotion.restart()
                }
            }
        }
    }
}
