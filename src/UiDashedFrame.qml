import QtQuick 2.12

// Modern look: a dashed outline, for a settings section or a tile of another machine (MachineFilter.qml)
Canvas {
    id: outline
    property real radius: 16
    property color stroke: window.ui.textMuted
    onRadiusChanged: requestPaint()
    onStrokeChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    // No functions inside it: a crash of Qt 5.15.0 on arm64 phones (QTBUG-111935, see ChartTile)
    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        ctx.strokeStyle = stroke
        ctx.lineWidth = 1
        ctx.setLineDash([4, 3])
        ctx.beginPath()
        ctx.roundedRect(0.5, 0.5, width - 1, height - 1, radius, radius)
        ctx.stroke()
    }
}
