import QtQuick 2.12

// Modern look, a tile one cell wide and two high: AVG and MAX (DataObject::averages) in two columns with their labels
// above them, over the - and + buttons in the lower corners; without the buttons larger, at the bottom, under a line.
// It has the size of the card. All in units of a tile of 100 %, the lower ends of the texts from the bottom of the card
Item {
    id: panel

    property var averages: ({})
    property real zoom: 1
    // the tile has - and +
    property bool buttons: false
    // the buttons of the edit mode are in the lower corners
    property bool badges: false

    readonly property bool shown: averages !== undefined && averages.maximum !== undefined
    readonly property real units: height / zoom
    readonly property real labelSize: buttons ? 13 : 14
    readonly property real numberSize: buttons ? 26 : 32
    // 12 of the margin, 48 of the button, 12 between it and the digits. Without the buttons the digits go up for the
    // buttons of the edit mode, which do not get smaller than 75 %: 34 high and 4 of air
    readonly property real badgesUp: badges ? (34 * Math.min(1, Math.max(zoom, 0.75)) + 4) / zoom : 0
    readonly property real numberUp: buttons ? 72 : Math.max(25, badgesUp)
    readonly property real labelBase: units - numberUp - numberSize
    // where the value or the chart above ends
    readonly property real topUnits: !shown ? units - (buttons ? 72 : Math.max(14, badgesUp)) : buttons ? labelBase - 22 : labelBase - 34
    // the middle of a column from the edge of the card, and the room a number has on both sides of it
    readonly property real middle: width / zoom * 50 / 188
    readonly property real room: 2 * Math.min(middle - 8, width / zoom / 2 - middle - 3)

    Rectangle {
        visible: panel.shown && !panel.buttons
        x: 14 * panel.zoom
        y: (panel.labelBase - 24) * panel.zoom
        width: parent.width - 2 * x
        height: Math.max(1, 1.5 * panel.zoom)
        color: window.ui.surfaceHighest
        Accessible.ignored: true
    }
    Repeater {
        model: panel.shown ? 2 : 0
        Item {
            id: column
            readonly property bool highest: index === 1
            x: (highest ? panel.width - panel.middle * panel.zoom : panel.middle * panel.zoom) - width / 2
            width: panel.room * panel.zoom
            height: panel.height
            Text {
                width: parent.width
                y: panel.labelBase * panel.zoom - baselineOffset
                text: column.highest ? panel.averages.maximumLabel : panel.averages.averageLabel
                color: window.ui.textMuted
                font.pixelSize: panel.labelSize * panel.zoom
                font.weight: Font.Medium
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 6
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                Accessible.ignored: true
            }
            Text {
                width: parent.width
                y: (panel.labelBase + panel.numberSize) * panel.zoom - baselineOffset
                text: column.highest ? panel.averages.maximum : panel.averages.average
                color: window.ui.textMain
                font.pixelSize: panel.numberSize * panel.zoom
                font.bold: true
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 6
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                Accessible.ignored: true
            }
        }
    }
}
