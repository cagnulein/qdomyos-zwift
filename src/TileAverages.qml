import QtQuick 2.12

// Modern look, a tile of 2x2 cells: the zone, AVG and MAX (DataObject::averages) as large numbers with their labels above
// them, in the middle of its width. On a small tile they are one line of text, on a 1x2 one TileColumns.
// Its height is that of the letters, from the top of the labels to the lower end of the digits: they have nothing below
Item {
    id: panel

    property var averages: ({})
    property bool zoneShown: true
    property real zoom: 1
    readonly property real labelSize: 14
    readonly property real numberSize: 34
    readonly property var entries: {
        var a = averages, out = []
        if (a === undefined || a.maximum === undefined)
            return out
        if (a.zone && zoneShown)
            out.push([" ", a.zone])
        out.push([a.averageLabel, a.average], [a.maximumLabel, a.maximum])
        return out
    }

    height: (0.72 * (labelSize + numberSize) + 7) * zoom

    Row {
        id: blocks
        anchors.centerIn: parent
        spacing: 32 * panel.zoom
        // long numbers with a zone, a narrow tile: all of it gets smaller. A pixel for the rounding of the middle
        scale: Math.min(1, (panel.width - 1) / Math.max(1, width))
        Repeater {
            // a number: new values change the texts, they do not make the blocks anew
            model: panel.entries.length
            Item {
                readonly property var entry: panel.entries[index] || ["", ""]
                width: Math.max(labelText.implicitWidth, numberText.implicitWidth)
                height: panel.height
                Text {
                    id: labelText
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 0.72 * panel.labelSize * panel.zoom - baselineOffset
                    text: entry[0]
                    color: window.ui.textMuted
                    font.pixelSize: panel.labelSize * panel.zoom
                    font.weight: Font.Medium
                    Accessible.ignored: true
                }
                Text {
                    id: numberText
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height - baselineOffset
                    text: entry[1]
                    color: window.ui.textMain
                    font.pixelSize: panel.numberSize * panel.zoom
                    font.bold: true
                    Accessible.ignored: true
                }
            }
        }
    }
}
