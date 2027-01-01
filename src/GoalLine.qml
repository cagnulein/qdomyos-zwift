import QtQuick 2.12

// A line of text of the Goal tile, its size in units of a tile of 100 %: smaller when it is wider than its room
Text {
    property real zoom: 1
    property real size: 14

    color: window.ui.textMuted
    font.pixelSize: Math.max(1, size * zoom)
    height: size * 1.4 * zoom
    fontSizeMode: Text.HorizontalFit
    minimumPixelSize: 8
    verticalAlignment: Text.AlignVCenter
    elide: Text.ElideRight
    Accessible.ignored: true
}
