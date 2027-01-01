import QtQuick 2.12

// The gear in use on the tile Gears of the modern look (wheelCircumference::gearsDrive). "chain": the cog and the
// chainring in proportion, the chain between them, their teeth on both sides. "cassette": the chainrings and the cassette
// from behind, the ones in use coloured, their teeth under them
Item {
    id: gearsDrive

    // {rings, cogs, count, ring, cog}; the last two are not there for a gear out of the table
    property var drive: ({})
    property string drawing: "chain"
    property real zoom: 1
    // "chain": the size against the line of a tile of one cell
    property real scaleUp: 1
    // "chain": the width of the drawing without its numbers, less where there is no room for it
    property real chainWidth: 70
    property font numberFont: Qt.font({ pixelSize: window.ui.fontCaption })
    // "cassette": the teeth under the bars; covered: their place stays, something else is over it
    property bool numbers: true
    property bool covered: false
    property color surface: window.ui.surface

    readonly property bool cassette: drawing !== "chain"
    readonly property int ring: drive && drive.ring ? drive.ring : 0
    readonly property int cog: drive && drive.cog ? drive.cog : 0
    readonly property var rings: drive && drive.rings ? drive.rings : []
    readonly property var cogs: drive && drive.cogs ? drive.cogs : []
    // The largest one gives the scale, so a change of the gear does not change the others
    readonly property int most: {
        var teeth = Math.max(1, ring, cog)
        for (var i = 0; i < rings.length; i++)
            teeth = Math.max(teeth, rings[i])
        for (var j = 0; j < cogs.length; j++)
            teeth = Math.max(teeth, cogs[j])
        return teeth
    }
    Accessible.ignored: true

    Canvas {
        id: chain
        visible: !gearsDrive.cassette
        anchors.centerIn: parent
        height: parent.height
        width: Math.max(0, Math.min(gearsDrive.chainWidth * gearsDrive.zoom,
                                    parent.width - 2 * 26 * gearsDrive.scaleUp * gearsDrive.zoom))
        readonly property color ink: window.ui.textMuted
        readonly property real stroke: 1.8 * gearsDrive.scaleUp * gearsDrive.zoom
        readonly property real unit: (height / 2 - stroke) / gearsDrive.most
        readonly property real cogRadius: gearsDrive.cog * unit
        readonly property real ringRadius: gearsDrive.ring * unit
        onInkChanged: requestPaint()
        onStrokeChanged: requestPaint()
        onCogRadiusChanged: requestPaint()
        onRingRadiusChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        // No functions inside it: a crash of Qt 5.15.0 on arm64 phones (QTBUG-111935, see ChartTile)
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var y = height / 2
            var cogX = stroke + cogRadius
            var ringX = width - stroke - ringRadius
            // the two outer tangents of the circles
            var sine = (ringRadius - cogRadius) / Math.max(1, ringX - cogX)
            if (cogRadius <= 0 || ringRadius <= 0 || ringX <= cogX || Math.abs(sine) >= 1)
                return
            var cosine = Math.sqrt(1 - sine * sine)
            ctx.strokeStyle = ink
            ctx.lineWidth = stroke
            ctx.beginPath()
            ctx.arc(cogX, y, cogRadius, 0, 2 * Math.PI)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(ringX, y, ringRadius, 0, 2 * Math.PI)
            ctx.stroke()
            ctx.lineWidth = stroke * 0.8
            ctx.beginPath()
            ctx.moveTo(cogX - cogRadius * sine, y - cogRadius * cosine)
            ctx.lineTo(ringX - ringRadius * sine, y - ringRadius * cosine)
            ctx.moveTo(cogX - cogRadius * sine, y + cogRadius * cosine)
            ctx.lineTo(ringX - ringRadius * sine, y + ringRadius * cosine)
            ctx.stroke()
        }
        Accessible.ignored: true
    }
    Repeater {
        model: gearsDrive.cassette ? 0 : 2
        Text {
            readonly property real gap: 6 * gearsDrive.scaleUp * gearsDrive.zoom
            x: index === 0 ? 0 : chain.x + chain.width + gap
            width: Math.max(0, chain.x - gap)
            height: gearsDrive.height
            text: index === 0 ? gearsDrive.cog : gearsDrive.ring
            color: window.ui.textMuted
            horizontalAlignment: index === 0 ? Text.AlignRight : Text.AlignLeft
            verticalAlignment: Text.AlignVCenter
            font: gearsDrive.numberFont
            fontSizeMode: Text.Fit
            minimumPointSize: 7
            minimumPixelSize: 9
            Accessible.ignored: true
        }
    }

    Item {
        id: bars
        visible: gearsDrive.cassette
        anchors.fill: parent
        readonly property real zoom: gearsDrive.zoom
        readonly property real numberHeight: gearsDrive.numbers ? 22 * zoom : 0
        readonly property real unit: (height - numberHeight) / gearsDrive.most
        readonly property real ringStep: Math.min(12 * zoom, width * 0.3 / Math.max(1, gearsDrive.rings.length))
        // room for the number of the only chainring too, next to the one of the first cog
        readonly property real cogsX: Math.max(ringStep * gearsDrive.rings.length, 20 * zoom) + 14 * zoom
        readonly property real cogStep: Math.min(12 * zoom, (width - cogsX) / Math.max(1, gearsDrive.cogs.length))
        Repeater {
            model: gearsDrive.cassette ? gearsDrive.rings.length + gearsDrive.cogs.length : 0
            Item {
                id: bar
                readonly property bool front: index < gearsDrive.rings.length
                readonly property int teeth: (front ? gearsDrive.rings[index]
                                                    : gearsDrive.cogs[index - gearsDrive.rings.length]) || 0
                readonly property bool used: teeth === (front ? gearsDrive.ring : gearsDrive.cog)
                readonly property real step: front ? bars.ringStep : bars.cogStep
                x: front ? index * step : bars.cogsX + (index - gearsDrive.rings.length) * step
                width: step
                height: bars.height - bars.numberHeight
                Rectangle {
                    width: parent.width * 0.7
                    height: bar.teeth * bars.unit
                    anchors.verticalCenter: parent.verticalCenter
                    radius: Math.min(width / 2, 2 * bars.zoom)
                    color: bar.used ? window.ui.accent
                                    : Qt.tint(gearsDrive.surface, window.ui.alpha(window.ui.textMuted, 0.4))
                    Accessible.ignored: true
                }
                Text {
                    visible: gearsDrive.numbers && !gearsDrive.covered && bar.used
                    // in the middle of its bar, but not out of the drawing
                    x: Math.max(-bar.x, Math.min(bar.width * 0.35 - width / 2, bars.width - bar.x - width))
                    anchors.top: parent.bottom
                    height: bars.numberHeight
                    text: bar.teeth
                    color: window.ui.accent
                    font.pixelSize: 16 * bars.zoom
                    font.bold: true
                    verticalAlignment: Text.AlignBottom
                    Accessible.ignored: true
                }
            }
        }
    }
}
