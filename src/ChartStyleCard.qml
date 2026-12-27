import QtQuick 2.12

// A look of a tile to choose in ChartTilePanel: a picture of it and its name. The picture is always the same one: the
// chart of the tile is empty until the workout starts
UiFrame {
    id: card

    // as homeform::tileChartStyle: "off", "curve" under the value, "full" - the chart over the whole tile
    property string style: "off"
    readonly property bool full: style === "full"
    property bool selected: false
    property string text: ""
    // A screen reader says it before the text
    property string caption: ""
    property real nameSize: window.ui.fontLabelLarge
    readonly property real nameHeight: nameText.implicitHeight
    signal chosen()

    radius: 12
    base: window.ui.surfaceHigh
    fill: selected ? window.ui.alpha(window.ui.accent, 0.14) : base
    stroke: Qt.tint(base, selected ? window.ui.alpha(window.ui.accent, 0.6) : window.ui.alpha(window.ui.textMuted, 0.75))
    strokeWidth: 1

    Canvas {
        id: picture
        visible: card.style !== "off"
        x: 12
        y: card.full ? 20 : 36
        width: parent.width - 24
        height: card.full ? 40 : 24
        readonly property color line: window.ui.textMain
        readonly property color low: window.ui.textMuted
        onLineChanged: requestPaint()
        onLowChanged: requestPaint()
        // the height of each point and the zones under them, from one point to the next one
        readonly property var points: [0.38, 0.38, 0.44, 0.62, 0.66, 0.66, 0.54, 0.52, 0.53, 0.76, 0.78, 0.79, 0.88,
                                       0.9, 0.9, 0.64, 0.58, 0.57]
        readonly property var zones: [[low, 0, 2], ["limegreen", 2, 3], ["gold", 3, 6], ["limegreen", 6, 8],
                                      ["gold", 8, 9], ["orange", 9, 12], ["orangered", 12, 14], ["gold", 14, 15],
                                      ["limegreen", 15, 17]]
        function px(i) { return i * width / (points.length - 1) }
        function py(i) { return height - points[i] * height }
        function follow(ctx, from, to) {
            for (var i = from; i <= to; i++)
                ctx.lineTo(px(i), py(i))
        }
        // No functions inside it: a crash of Qt 5.15.0 on arm64 phones (QTBUG-111935, see ChartTile)
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.globalAlpha = 0.6
            for (var z = 0; z < zones.length; z++) {
                ctx.beginPath()
                ctx.moveTo(px(zones[z][1]), height)
                follow(ctx, zones[z][1], zones[z][2])
                ctx.lineTo(px(zones[z][2]), height)
                ctx.closePath()
                ctx.fillStyle = zones[z][0]
                ctx.fill()
            }
            ctx.globalAlpha = 1
            ctx.beginPath()
            ctx.moveTo(px(0), py(0))
            follow(ctx, 1, points.length - 1)
            ctx.strokeStyle = line
            ctx.lineWidth = 1.5
            ctx.lineJoin = "round"
            ctx.stroke()
        }
        Accessible.ignored: true
    }
    // Without a chart: the line of AVG and MAX under the value
    Row {
        visible: card.style === "off"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 48
        spacing: 6
        Repeater {
            model: 2
            Rectangle {
                width: 22
                height: 4
                radius: 2
                color: window.ui.alpha(window.ui.textMuted, 0.6)
                Accessible.ignored: true
            }
        }
    }
    // a part of the picture: it does not grow with the text size
    Text {
        x: card.full ? parent.width - 12 - width : (parent.width - width) / 2
        y: card.full ? 10 : card.style === "off" ? 16 : 8
        text: "142"
        color: window.ui.textMain
        font.pixelSize: card.full ? 14 : 22
        font.bold: true
        Accessible.ignored: true
    }
    Text {
        id: nameText
        x: 8
        y: 68
        width: parent.width - 16
        text: card.text
        color: card.selected ? window.ui.accent : window.ui.textMain
        font.pixelSize: card.nameSize
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        Accessible.ignored: true
    }
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: window.ui.textMain
        opacity: 0.10
        visible: cardArea.pressed
    }
    MouseArea {
        id: cardArea
        anchors.fill: parent
        onClicked: card.chosen()
        Accessible.ignored: true
    }
    Accessible.role: Accessible.RadioButton
    Accessible.name: (caption !== "" ? caption + " " : "") + text
    Accessible.checkable: true
    Accessible.checked: selected
    Accessible.focusable: !window.modalOpen
    Accessible.ignored: window.modalOpen
    Accessible.onPressAction: chosen()
}
