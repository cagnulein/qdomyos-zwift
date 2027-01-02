import QtQuick 2.12

// The part of the goal of the workout as a ring with the percent in it: on the Goal tile and in its options
Canvas {
    id: ring

    property real radius: 32
    property real part: 0
    property color done: window.ui.accent
    property color rest: window.ui.surfaceHighest
    property color ink: window.ui.textMain
    readonly property real line: radius * 0.23

    width: 2 * radius
    height: width
    Accessible.ignored: true

    onPartChanged: requestPaint()
    onDoneChanged: requestPaint()
    onRestChanged: requestPaint()
    onWidthChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    // No functions inside it: a crash of Qt 5.15.0 on arm64 phones (QTBUG-111935, see ChartTile)
    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        var middle = width / 2, r = middle - line / 2
        if (r <= 0)
            return
        ctx.lineWidth = line
        ctx.strokeStyle = rest
        ctx.beginPath()
        ctx.arc(middle, middle, r, 0, 2 * Math.PI)
        ctx.stroke()
        if (part > 0) {
            ctx.lineCap = "round"
            ctx.strokeStyle = done
            ctx.beginPath()
            ctx.arc(middle, middle, r, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * Math.min(1, part))
            ctx.stroke()
        }
    }

    Text {
        anchors.centerIn: parent
        width: 2 * (ring.radius - ring.line) - 4
        text: Math.floor(ring.part * 100 + 1e-6) + "%"
        color: ring.ink
        font.pixelSize: Math.max(1, ring.radius * 0.54)
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 6
        verticalAlignment: Text.AlignVCenter
        font.bold: true
        horizontalAlignment: Text.AlignHCenter
        Accessible.ignored: true
    }
}
