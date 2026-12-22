import QtQuick 2.12

// The value and the chart of a chart tile, over the card of the tile: the last minutes of its metric
// (homeform::metricHistory), the newest value at the right edge. In the colours of the zones for a
// metric with zones, the target of the workout as a dashed line. The icon and the name are those of
// the tile (Home.qml). Drawn by Canvas, not a WebView: lighter, and never over the menus and popups
Item {
    id: chart

    property QtObject tile: null
    property real zoom: 1
    // The edit mode has a round button in the top right corner of the card
    property bool badges: false
    // A card of the tiles to add: the value is a sample there, in the secondary colour as on the other cards
    property bool sample: false

    readonly property bool modern: window.ui.modern
    readonly property string metric: tile ? tile.chartMetric : ""
    readonly property bool full: tile ? tile.chartFull : false
    readonly property int seconds: tile ? tile.chartMinutes * 60 : 0

    // The colour of a zone as the tiles show it: on the light cards of the modern look the zone inks
    function ink(zoneColor) { return modern ? window.ui.zoneInk(zoneColor) : zoneColor }

    Text {
        id: valueText
        readonly property bool corner: chart.full
        x: corner ? parent.width - width - (chart.modern && chart.badges ? 40 : 10 * chart.zoom) : (parent.width - width) / 2
        y: (corner ? (chart.modern ? 6 : 82) : (chart.modern ? 31 : 2)) * chart.zoom
        width: corner ? 60 * chart.zoom : Math.max(40, parent.width - 20 * chart.zoom)
        height: (corner ? (chart.modern ? 28 : 38) : 42) * chart.zoom
        text: chart.tile ? chart.tile.value : ""
        color: !chart.tile ? "transparent" : chart.sample ? window.ui.textMuted
                           : chart.modern && chart.tile.valueFontColor === "white" ? window.ui.textMain : chart.ink(chart.tile.valueFontColor)
        horizontalAlignment: corner ? Text.AlignRight : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: (corner ? 27 : 38) * chart.zoom
        fontSizeMode: Text.Fit
        minimumPixelSize: 8
        font.bold: true
        Accessible.ignored: true
    }

    Canvas {
        id: canvas
        x: 10 * chart.zoom
        y: (chart.full ? (chart.modern ? 38 : 8) : (chart.modern ? 75 : 46)) * chart.zoom
        width: parent.width - 20 * chart.zoom
        height: (chart.full ? (chart.modern ? 64 : 62) : (chart.modern ? 39 : 28)) * chart.zoom

        readonly property color line: chart.modern ? window.ui.accent : "white"
        readonly property color targetLine: chart.modern ? window.ui.textMain : "white"
        onLineChanged: requestPaint()
        onTargetLineChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()

        // The smallest range of the axis: a steady effort is a flat line, not its noise over the whole height
        function smallestRange() {
            switch (chart.metric) {
            case "watt": return 60
            case "heart":
            case "cadence": return 20
            case "speed":
            case "inclination": return 4
            }
            return 10
        }

        // The mean of the seconds around each value, 5 of them in 5 minutes: the power of single seconds jumps, and
        // with more than one second on a pixel its curve was a thick band
        function smoothed(list) {
            var reach = Math.floor(chart.seconds / 120)
            var out = [], sum = 0, from = 0, to = 0
            for (var i = 0; i < list.length; i++) {
                while (to < list.length && to <= i + reach)
                    sum += list[to++]
                while (from < i - reach)
                    sum -= list[from++]
                out.push(sum / (to - from))
            }
            return out
        }

        // The targets of the workout, null where there is none. An inclination of 0 or below is a target too, but
        // on a machine that never gets one it is 0 all the time
        function targetLines() {
            var list = rootItem.metricHistory("target_" + chart.metric, chart.seconds)
            var incline = chart.metric === "inclination", any = !incline, out = [], i
            for (i = 0; i < list.length && !any; i++)
                any = list[i] !== 0 && list[i] >= -50
            for (i = 0; i < list.length; i++)
                out.push(any && (incline ? list[i] >= -50 : list[i] > 0) ? list[i] : null)
            return out
        }

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            if (chart.metric === "" || chart.seconds < 2)
                return
            var recorded = rootItem.metricHistory(chart.metric, chart.seconds)
            var values = smoothed(recorded)
            var count = values.length
            if (count < 1)
                return
            var targets = targetLines()
            var zones = rootItem.chartZones(chart.metric)

            // The range from the recorded values, not the means: those of zeros are not exactly 0. A heart rate of 0
            // is a sensor without a value: the axis from 0 pressed the curve against the top
            var low = Infinity, high = -Infinity, i
            for (i = 0; i < count; i++) {
                if (chart.metric !== "heart" || recorded[i] > 0) {
                    low = Math.min(low, recorded[i])
                    high = Math.max(high, recorded[i])
                }
                if (i < targets.length && targets[i] !== null) {
                    low = Math.min(low, targets[i])
                    high = Math.max(high, targets[i])
                }
            }
            if (low > high)
                low = high = 0
            var space = Math.max((high - low) * 0.1, (smallestRange() - (high - low)) / 2)
            // nothing but the inclination goes below zero
            var bottom = low < 0 ? low - space : Math.max(0, low - space)
            var top = Math.max(high + space, bottom + smallestRange())

            var stroke = 2 * chart.zoom
            var w = width, h = height
            function px(index) { return w - stroke / 2 - (count - 1 - index) * (w - stroke) / (chart.seconds - 1) }
            function py(value) { return h - stroke / 2 - (Math.max(bottom, value) - bottom) * (h - stroke) / (top - bottom) }
            function zoneOf(value) {
                var z = 0
                while (z + 1 < zones.length && value >= zones[z + 1].from)
                    z++
                return z
            }

            if (chart.full) {
                ctx.globalAlpha = 0.18
                for (i = 0; i < zones.length; i++) {
                    var from = Math.max(bottom, zones[i].from)
                    var to = i + 1 < zones.length ? Math.min(top, zones[i + 1].from) : top
                    if (to <= from)
                        continue
                    var y1 = to >= top ? 0 : py(to), y2 = from <= bottom ? h : py(from)
                    ctx.fillStyle = chart.modern && zones[i].color === "white" ? window.ui.textMuted : zones[i].color
                    ctx.fillRect(0, y1, w, y2 - y1)
                }
                ctx.globalAlpha = 1
            }

            if (zones.length === 0) {
                ctx.globalAlpha = 0.18
                ctx.fillStyle = line
                ctx.beginPath()
                ctx.moveTo(px(0), h)
                for (i = 0; i < count; i++)
                    ctx.lineTo(px(i), py(values[i]))
                ctx.lineTo(px(count - 1), h)
                ctx.closePath()
                ctx.fill()
                ctx.globalAlpha = 1
            }

            // the curve, a new path where the zone changes
            ctx.lineWidth = stroke
            ctx.lineJoin = "round"
            ctx.lineCap = "round"
            var zone = -1
            for (i = 0; i < count; i++) {
                var next = zones.length > 0 ? zoneOf(values[i]) : 0
                if (next !== zone) {
                    if (zone >= 0)
                        ctx.stroke()
                    zone = next
                    ctx.strokeStyle = zones.length > 0 ? chart.ink(zones[zone].color) : line
                    ctx.beginPath()
                    ctx.moveTo(px(Math.max(0, i - 1)), py(values[Math.max(0, i - 1)]))
                }
                ctx.lineTo(px(i), py(values[i]))
            }
            ctx.stroke()

            // the target: dashes of 4 seconds at least, where there is one. No setLineDash(): the
            // Canvas of Qt 5.15 has it, but a dash would start again at every step of the target
            ctx.strokeStyle = targetLine
            ctx.globalAlpha = 0.75
            ctx.lineWidth = Math.max(1, chart.zoom)
            ctx.lineCap = "butt"
            ctx.beginPath()
            var dash = Math.max(2, Math.round(chart.seconds / 50))
            for (i = 0; i + 1 < targets.length; i++) {
                // counted from the newest value: the dashes stand still while the curve moves on
                if (targets[i] !== null && Math.floor((targets.length - 1 - i) / dash) % 2 === 0) {
                    ctx.moveTo(px(i), py(targets[i]))
                    ctx.lineTo(px(i + 1), py(targets[i]))
                }
            }
            ctx.stroke()
        }

        Connections {
            target: rootItem
            function onWorkoutHistoryChanged() { if (canvas.visible) canvas.requestPaint() }
        }
        Connections {
            target: chart.tile
            function onChartChanged() { canvas.requestPaint() }
        }
        Accessible.ignored: true
    }

    // The time axis of the full chart. The classic tile has its icon and name there
    Repeater {
        model: chart.full && chart.modern && !chart.badges ? [qsTr("−%1 min").arg(chart.seconds / 60), qsTr("now")] : []
        Text {
            x: index === 0 ? canvas.x : canvas.x + canvas.width - width
            y: 104 * chart.zoom
            text: modelData
            color: window.ui.textMuted
            font.pixelSize: 10 * chart.zoom
            Accessible.ignored: true
        }
    }
}
