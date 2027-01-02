import QtQuick 2.12

// The resistance level against the limit of the machine, on the tile Resistance of the modern look
// (homeform::resistanceLevel). "steps": a bar for each level, higher to the right. "arc": a dial with the share in the
// middle. "bar": a straight scale. The target is a mark on all of them
Item {
    id: resistanceLevel

    // {now, limit, target}; the target is not there when none is asked for
    property var level: ({})
    property string drawing: "steps"
    property real zoom: 1
    // "arc": the share in the middle
    property bool numbers: true
    property color surface: window.ui.surface

    readonly property int limit: level && level.limit > 0 ? level.limit : 0
    // a machine may report more than its limit for a moment
    readonly property real share: limit > 0 ? Math.max(0, Math.min(1, level.now / limit)) : 0
    readonly property bool aimed: limit > 0 && level.target !== undefined
    readonly property real aim: aimed ? Math.max(0, Math.min(1, level.target / limit)) : 0
    readonly property color rest: Qt.tint(surface, window.ui.alpha(window.ui.textMuted, 0.4))
    readonly property bool stepped: drawing !== "arc" && drawing !== "bar"
    Accessible.ignored: true

    Item {
        id: steps
        visible: resistanceLevel.stepped
        anchors.fill: parent
        // a step for a level; twenty where there are too many of them (percent, watts)
        readonly property int count: resistanceLevel.limit > 36 ? 20 : resistanceLevel.limit
        // none at 0, at least one over it
        readonly property int filled: resistanceLevel.share > 0 ? Math.max(1, Math.round(resistanceLevel.share * count)) : 0
        readonly property int aimed: Math.max(1, Math.round(resistanceLevel.aim * count))
        readonly property real step: width / Math.max(1, count)
        readonly property real gap: Math.min(3 * resistanceLevel.zoom, step * 0.3)
        // the mark of the target has room over the last step
        readonly property real highest: height - 9 * resistanceLevel.zoom
        Repeater {
            model: resistanceLevel.stepped ? steps.count : 0
            Rectangle {
                x: index * steps.step
                width: steps.step - steps.gap
                height: steps.highest * (0.25 + 0.75 * (index + 1) / steps.count)
                anchors.bottom: parent.bottom
                radius: Math.min(width / 4, 1.5 * resistanceLevel.zoom)
                color: index < steps.filled ? window.ui.accent : resistanceLevel.rest
                Accessible.ignored: true
            }
        }
    }

    Canvas {
        id: arc
        visible: resistanceLevel.drawing === "arc"
        anchors.horizontalCenter: parent.horizontalCenter
        // the dial is open at the bottom: 1.5 of its radius high, and the stroke
        readonly property real stroke: height * 0.12
        readonly property real radius: (height - stroke) / 1.5
        height: Math.min(parent.height, parent.width * 0.78)
        width: 2 * radius + stroke * 2
        anchors.verticalCenter: parent.verticalCenter
        readonly property real share: resistanceLevel.share
        // -1: no target
        readonly property real aim: resistanceLevel.aimed ? resistanceLevel.aim : -1
        readonly property color accent: window.ui.accent
        readonly property color rest: resistanceLevel.rest
        readonly property color ink: window.ui.textMain
        onShareChanged: requestPaint()
        onAimChanged: requestPaint()
        onAccentChanged: requestPaint()
        onRestChanged: requestPaint()
        onInkChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        // No functions inside it: a crash of Qt 5.15.0 on arm64 phones (QTBUG-111935, see ChartTile)
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            if (radius <= 0)
                return
            var x = width / 2
            var y = stroke / 2 + radius
            // 240 degrees, from the lower left over the top
            var from = -7 / 6 * Math.PI
            var span = 4 / 3 * Math.PI
            ctx.lineCap = "round"
            ctx.lineWidth = stroke
            ctx.strokeStyle = rest
            ctx.beginPath()
            ctx.arc(x, y, radius, from, from + span, false)
            ctx.stroke()
            if (share > 0) {
                ctx.strokeStyle = accent
                ctx.beginPath()
                ctx.arc(x, y, radius, from, from + span * share, false)
                ctx.stroke()
            }
            if (aim >= 0) {
                var angle = from + span * aim
                ctx.strokeStyle = ink
                ctx.lineWidth = stroke * 0.3
                ctx.beginPath()
                ctx.moveTo(x + (radius - stroke * 0.8) * Math.cos(angle), y + (radius - stroke * 0.8) * Math.sin(angle))
                ctx.lineTo(x + (radius + stroke * 0.45) * Math.cos(angle), y + (radius + stroke * 0.45) * Math.sin(angle))
                ctx.stroke()
            }
        }
        Accessible.ignored: true
    }
    Text {
        visible: arc.visible && resistanceLevel.numbers
        anchors.horizontalCenter: arc.horizontalCenter
        y: arc.y + arc.stroke / 2 + arc.radius - height / 2
        width: 1.5 * (arc.radius - arc.stroke)
        height: 1.4 * font.pixelSize
        text: Math.round(resistanceLevel.share * 100) + "%"
        color: window.ui.textMain
        font.pixelSize: Math.max(8, 0.42 * arc.radius)
        font.bold: true
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 8
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        Accessible.ignored: true
    }

    Item {
        id: bar
        visible: resistanceLevel.drawing === "bar"
        width: parent.width
        height: 6 * resistanceLevel.zoom
        // under the mark of the target; in the sample of the tile options, higher than the line, in the middle
        y: Math.max(9 * resistanceLevel.zoom, (parent.height - height) / 2)
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: resistanceLevel.rest
            Accessible.ignored: true
        }
        Rectangle {
            visible: resistanceLevel.share > 0
            width: Math.max(height, parent.width * resistanceLevel.share)
            height: parent.height
            radius: height / 2
            color: window.ui.accent
            Accessible.ignored: true
        }
    }

    // The target over its step or its place on the bar, the tip down
    Canvas {
        readonly property color ink: window.ui.textMain
        visible: resistanceLevel.aimed && !arc.visible
        width: 8 * resistanceLevel.zoom
        height: 6 * resistanceLevel.zoom
        x: (bar.visible ? resistanceLevel.aim * bar.width : (steps.aimed - 1) * steps.step + (steps.step - steps.gap) / 2) - width / 2
        y: bar.visible ? bar.y - height - 3 * resistanceLevel.zoom
                       : steps.height - steps.highest * (0.25 + 0.75 * steps.aimed / Math.max(1, steps.count)) - height - 2 * resistanceLevel.zoom
        onInkChanged: requestPaint()
        onWidthChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.fillStyle = ink
            ctx.beginPath()
            ctx.moveTo(0, 0)
            ctx.lineTo(width, 0)
            ctx.lineTo(width / 2, height)
            ctx.closePath()
            ctx.fill()
        }
        Accessible.ignored: true
    }
}
