import QtQuick 2.12

// The value and the chart of a chart tile, over the card of the tile: the last minutes of its metric
// (homeform::metricHistory), the newest value at the right edge. The area under the curve is in the colours of
// the zones for a metric with zones, the target of the workout is a dashed line. The icon and the name are those of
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

        readonly property color accent: chart.modern ? window.ui.accent : "aqua"
        readonly property color main: chart.modern ? window.ui.textMain : "white"
        onAccentChanged: requestPaint()
        onMainChanged: requestPaint()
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

        // The zone of each second for the fill. It changes only when another zone has more than 1.5 times as many of
        // the seconds around: a power at the limit of two zones made a row of thin stripes. 7 seconds each way at
        // most, a wider look gave intervals of 20 and 10 seconds one colour
        function steadyZones(list, zoneCount) {
            var reach = Math.min(7, Math.round(chart.seconds / 25))
            var out = [], seen = [], from = 0, to = 0, zone = -1, z
            for (z = 0; z < zoneCount; z++)
                seen.push(0)
            for (var i = 0; i < list.length; i++) {
                while (to < list.length && to <= i + reach)
                    seen[list[to++]]++
                while (from < i - reach)
                    seen[list[from++]]--
                var most = 0
                for (z = 1; z < zoneCount; z++) {
                    if (seen[z] > seen[most])
                        most = z
                }
                if (zone < 0 || seen[most] > 1.5 * seen[zone])
                    zone = most
                out.push(zone)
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
            // 2 minutes more than the chart shows: the zone at its left edge comes from there. Without them the colours
            // changed while the curve moved on
            var history = rootItem.metricHistory(chart.metric, chart.seconds + 120)
            var before = Math.max(0, history.length - chart.seconds)
            var means = smoothed(history)
            var values = means.slice(before)
            var count = values.length
            if (count < 1)
                return
            var targets = targetLines()
            var zones = rootItem.chartZones(chart.metric)

            // The bottom from the recorded values, not the means: those of zeros are not exactly 0. A heart rate of 0
            // is a sensor without a value: the axis from 0 pressed the curve against the top
            var low = Infinity, high = -Infinity, i
            for (i = 0; i < count; i++) {
                if (chart.metric !== "heart" || history[before + i] > 0) {
                    low = Math.min(low, history[before + i])
                    high = Math.max(high, history[before + i])
                }
                // the top from the means too: at the left edge they have seconds before the chart in them
                high = Math.max(high, values[i])
                if (i < targets.length && targets[i] !== null) {
                    low = Math.min(low, targets[i])
                    high = Math.max(high, targets[i])
                }
            }
            // no heart rate in the whole chart: the means may still have one from before it
            if (low === Infinity)
                low = 0
            var space = Math.max((high - low) * 0.1, (smallestRange() - (high - low)) / 2)
            // nothing but the inclination goes below zero
            var bottom = low < 0 ? low - space : Math.max(0, low - space)
            var top = Math.max(high + space, bottom + smallestRange())

            var stroke = 2 * chart.zoom
            var w = width, h = height
            // no room yet: the dashes below would have no length
            if (w <= stroke)
                return
            function px(index) { return w - stroke / 2 - (count - 1 - index) * (w - stroke) / (chart.seconds - 1) }
            function py(value) { return h - stroke / 2 - (Math.max(bottom, value) - bottom) * (h - stroke) / (top - bottom) }
            function zoneOf(value) {
                var z = 0
                while (z + 1 < zones.length && value >= zones[z + 1].from)
                    z++
                return z
            }
            // of the recorded seconds: the means of a long chart are in the zones between those of short intervals
            function zonesOf(list) {
                var out = []
                for (var k = 0; k < list.length; k++)
                    out.push(zoneOf(list[k]))
                return out
            }

            // one colour for the whole curve, one of its own for the target: both cross the fill of every zone
            var line = chart.modern && zones.length === 0 ? accent : main
            var targetLine = chart.modern && zones.length === 0 ? main : accent

            // the area under the curve, a new one where the zone changes
            var fills = zones.length > 0 ? steadyZones(zonesOf(history), zones.length).slice(before) : []
            ctx.globalAlpha = zones.length > 0 ? 0.6 : 0.18
            for (var start = 0; start < count; start = i) {
                ctx.beginPath()
                ctx.moveTo(px(start), h)
                ctx.lineTo(px(start), py(values[start]))
                for (i = start + 1; i < count; i++) {
                    ctx.lineTo(px(i), py(values[i]))
                    if (fills[i] !== fills[start])
                        break
                }
                ctx.lineTo(px(Math.min(i, count - 1)), h)
                ctx.closePath()
                ctx.fillStyle = zones.length === 0 ? line : chart.modern && zones[fills[start]].color === "white"
                                                     ? window.ui.textMuted : zones[fills[start]].color
                ctx.fill()
            }
            ctx.globalAlpha = 1

            ctx.strokeStyle = line
            ctx.lineWidth = stroke
            ctx.lineJoin = "round"
            ctx.lineCap = "round"
            ctx.beginPath()
            ctx.moveTo(px(0), py(values[0]))
            for (i = 0; i < count; i++)
                ctx.lineTo(px(i), py(values[i]))
            ctx.stroke()

            // the target, where there is one: dashes as long as 2 seconds at least, measured along the line with its
            // steps. A piece for every second left dots across a steep curve. From the newest value: while the
            // target is steady, the dashes stand still and the curve moves on
            ctx.lineCap = "butt"
            ctx.beginPath()
            var dash = Math.max(2, Math.round(chart.seconds / 50)) * (w - stroke) / (chart.seconds - 1)
            var left = dash, on = true, drawing = false
            for (i = targets.length - 1; i > 0; i--) {
                var there = targets[i] !== null && targets[i - 1] !== null
                var x = px(i), y = py(targets[i])
                var dx = px(i - 1) - x, dy = there ? py(targets[i - 1]) - y : 0
                var length = Math.sqrt(dx * dx + dy * dy), rest = length
                if (!there)
                    drawing = false
                while (rest > 0) {
                    if (on && there && !drawing) {
                        ctx.moveTo(x + dx * (1 - rest / length), y + dy * (1 - rest / length))
                        drawing = true
                    }
                    var part = Math.min(left, rest)
                    rest -= part
                    left -= part
                    if (on && there)
                        ctx.lineTo(x + dx * (1 - rest / length), y + dy * (1 - rest / length))
                    if (left <= 0) {
                        left = dash
                        on = !on
                        drawing = false
                    }
                }
            }
            // over a line of the colour of the card (the default one of the classic look): seen on the curve and on
            // the fill of every zone
            ctx.strokeStyle = chart.modern ? window.ui.surface : "#303030"
            ctx.lineWidth = 3.5 * chart.zoom
            ctx.stroke()
            ctx.strokeStyle = targetLine
            ctx.lineWidth = 1.5 * chart.zoom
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
