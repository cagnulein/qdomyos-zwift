import QtQuick 2.12

// The chart of a tile, over its card: the value, AVG and MAX to the left of the curve, and the curve of the last minutes
// of its metric (homeform::metricHistory), the newest value at the right edge. The area under the curve is in the
// colours of the zones for a metric with zones, the target of the workout is a dashed line. The icon, the name and the
// - and + buttons are those of the tile (Home.qml). Drawn by Canvas, not a WebView: lighter, and never over the menus
// and popups
Item {
    id: chart

    property QtObject tile: null
    property real zoom: 1
    // The edit mode has a round button in the top right corner of the card
    property bool badges: false
    // The width the button of the edit mode takes in the bottom left corner of the card, 0 without it: AVG, MAX and the
    // curve start after it
    property real infoRoom: 0
    // A card of the tiles to add: the value is a sample there, in the secondary colour as on the other cards,
    // and there are no - and + buttons
    property bool sample: false

    // The tile takes two cells across, two cells down (the modern look). Tall: AVG and MAX are under the curve, as in a
    // tile without a chart, and the curve has the whole width. Narrow: tall, one cell wide (TileColumns)
    property bool wide: false
    property bool tall: false
    readonly property bool narrow: tall && !wide
    readonly property real units: height / zoom
    // The circles of the - and + buttons and their centre, for the buttons of the tile (Home.qml). Tall: in the lower
    // corners
    readonly property real circle: tall ? 48 : wide && !full ? 40 : 32
    readonly property real circleY: tall ? units - 36 : wide && !full ? 54 : 59
    // the top of AVG and MAX and of the buttons, or the end of the curve without both
    readonly property real statsTop: narrow ? columns.topUnits : tall && buttons ? units - 66
                                     : averages.maximum === undefined ? units - Math.max(10, columns.badgesUp)
                                     : units - 20 - stats.height / zoom

    readonly property bool modern: window.ui.modern
    readonly property string metric: tile ? tile.chartMetric : ""
    readonly property bool full: tile ? tile.chartFull : false
    readonly property int seconds: tile ? tile.chartMinutes * 60 : 0
    readonly property bool buttons: tile ? tile.writable && !sample : false
    // Hidden AVG and MAX (the modern look only) leave the zone of the heart rate
    readonly property bool averagesShown: !modern || !tile || tile.averagesShown
    readonly property var averages: !tile ? ({}) : averagesShown ? tile.averages : ({ zone: tile.averages.zone })
    readonly property string zone: averages.zone || ""

    // The colour of a zone as the tiles show it: on the light cards of the modern look the zone inks
    function ink(zoneColor) { return modern ? window.ui.zoneInk(zoneColor) : zoneColor }

    // Widths are measured at one size and scaled: the layout needs them before any Text has its size
    readonly property int measuredSize: 100
    FontMetrics {
        id: normalFont
        font.pixelSize: chart.measuredSize
    }
    FontMetrics {
        id: boldFont
        font.pixelSize: chart.measuredSize
        font.bold: true
    }
    function widthOf(text, size, bold) { return (bold ? boldFont : normalFont).advanceWidth(text) * size / measuredSize }
    // The size a text of `size` needs to be no wider than `room`, not below 8
    function fitted(text, size, bold, room) { return Math.max(8, Math.min(size, size * room / Math.max(1, widthOf(text, size, bold)))) }

    // The full chart has the value in the right corner; not on a narrow tile in the edit mode, where the place of the
    // round button (40, at any size of the tile) leaves less than 40 for the name: 38 before it, 60 + 8 for the value
    readonly property bool cornerShown: full && !(badges && width - 40 < (38 + 40 + 60 + 8) * zoom)
    // The size of the value and the room it takes in its corner: at least that of MAX, or the name would change its size
    // with every digit of the value. In units of a tile of 100 %, as all of the layout
    readonly property real cornerSize: wide && tall ? 40 : modern ? 27 : 28
    readonly property real cornerLimit: wide && tall ? 90 : 60
    readonly property real cornerWidth: Math.min(cornerLimit, Math.max(widthOf(tile ? tile.value : "", cornerSize, true),
                                                                       widthOf((tile ? tile.averages.maximum : "") || "", cornerSize, true)))
    // What the name of the tile leaves free on its right for the value and 8 before it (the classic name ends 4 from the
    // edge of the card, the value 10)
    readonly property real nameRoom: cornerShown ? (cornerWidth + (modern ? 8 : 14)) * zoom : 0

    // Under the value, left of the curve: the texts {text, x, y (of the baseline), size, bold} and the left edge of the
    // curve after the widest of them. No AVG and MAX (the resistance of an elliptical): the curve takes the whole width
    readonly property var column: {
        var texts = [], a = averages
        var under = full && buttons     // under the - button
        var edge = infoRoom / zoom
        var left = Math.max(edge, under ? 50 : 10)
        function put(text, x, y, size, bold, room) {
            size = fitted(text, size, bold, room)
            texts.push({ text: text, x: x, y: y, size: size, bold: bold })
            left = Math.max(left, x + widthOf(text, size, bold) + 8)
        }
        // the zone alone has a place here only in the full chart
        if (tall || (a.maximum === undefined && !(zone && full && !buttons)))
            return { texts: texts, left: tall ? 12 : left }
        var start = Math.max(edge, under ? 8 : 12)
        if (full && !buttons) {
            // a label and its number under it, the zone of the heart rate above them
            var top = modern ? 38 : 8, first = top + (zone ? 19 : 10), step = zone ? 24.5 : 32
            if (zone)
                put(zone, start, top + 9, 13, true, 50)
            if (a.maximum === undefined)
                return { texts: texts, left: left }
            put(a.averageLabel, start, first, zone ? 9 : 10, false, 50)
            put(a.average, start, first + (zone ? 12.5 : 16), zone ? 13 : 15, true, 50)
            put(a.maximumLabel, start, first + step, zone ? 9 : 10, false, 50)
            put(a.maximum, start, first + step + (zone ? 12.5 : 16), zone ? 13 : 15, true, 50)
        } else {
            var lines = [a.averageLabel + " " + a.average, a.maximumLabel + " " + a.maximum]
            var room = under ? 56 : wide ? 110 : 84, base = under ? 10 : wide ? 13 : 11
            var size = Math.min(fitted(lines[0], base, false, room), fitted(lines[1], base, false, room))
            var y = under ? (modern ? 91 : 57) : (modern ? 93 : 57)
            put(lines[0], start, y, size, false, room)
            put(lines[1], start, y + (under ? 13 : modern ? 16 : 14), size, false, room)
        }
        return { texts: texts, left: left }
    }

    Text {
        id: valueText
        readonly property bool corner: chart.full
        visible: !corner || chart.cornerShown
        // room for the - and + buttons, or for the zone on both sides of the value
        readonly property real sides: chart.buttons && !chart.tall ? 2 * (chart.circle + 22) : chart.zone && !(chart.tall && !chart.wide) ? 92 : 20
        // [y, height, size] over the curve
        readonly property var over: chart.tall ? (chart.wide ? [30, 78, 72] : chart.buttons ? [28, 52, 46] : [30, 66, 60])
                                               : chart.wide ? [27, 50, 45] : [chart.modern ? 31 : 2, 42, 38]
        x: corner ? parent.width - width - (chart.modern && chart.badges ? 40 : 10 * chart.zoom) : (parent.width - width) / 2
        y: (corner ? (chart.modern ? 6 : 82) : over[0]) * chart.zoom
        width: corner ? chart.cornerLimit * chart.zoom : Math.max(40, parent.width - sides * chart.zoom)
        height: (corner ? (chart.wide && chart.tall ? 44 : chart.modern ? 28 : 38) : over[1]) * chart.zoom
        text: chart.tile ? chart.tile.value : ""
        color: !chart.tile ? "transparent" : chart.sample ? window.ui.textMuted
                           : chart.modern && chart.tile.valueFontColor === "white" ? window.ui.textMain : chart.ink(chart.tile.valueFontColor)
        horizontalAlignment: corner ? Text.AlignRight : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: (corner ? chart.cornerSize : over[2]) * chart.zoom
        fontSizeMode: Text.Fit
        minimumPixelSize: 8
        font.bold: true
        // A tile with - and +: the value is read here, as the value of such a tile without a chart (Home.qml, whose
        // texts these are); the other tiles are read by the tile item
        Accessible.role: Accessible.StaticText
        Accessible.name: chart.tile ? chart.tile.name + ": " + chart.tile.value : ""
        Accessible.description: chart.tile ? qsTranslate("Home", "Adjustable. Current value: ") + chart.tile.value : ""
        Accessible.focusable: chart.buttons && chart.enabled && !window.modalOpen
        Accessible.ignored: !chart.buttons || !chart.enabled || window.modalOpen
    }

    // The zone of the heart rate beside the value; in the full chart it is in the column
    Text {
        visible: chart.zone !== "" && !chart.full && !(chart.tall && !chart.wide)
        x: valueText.x + (valueText.width + valueText.contentWidth) / 2 + 6 * chart.zoom
        anchors.baseline: valueText.baseline
        text: chart.zone
        color: chart.modern ? window.ui.textMuted : "white"
        font.pixelSize: (chart.tall ? 22 : 13) * chart.zoom
        Accessible.ignored: true
    }

    TileColumns {
        id: columns
        visible: chart.narrow
        anchors.fill: parent
        averages: chart.narrow ? chart.averages : ({})
        zoom: chart.zoom
        buttons: chart.buttons
        badges: chart.badges
    }
    // 2x2: AVG and MAX along the bottom, between - and + or the two buttons of the edit mode, which hide them
    TileAverages {
        id: stats
        visible: chart.tall && chart.wide
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: (chart.buttons ? units - chart.circleY - height / chart.zoom / 2 : 12) * chart.zoom
        // 12 clear of each button
        width: parent.width - (chart.buttons ? 2 * (chart.circle + 24) * chart.zoom : chart.badges ? 2 * 40 : 20 * chart.zoom)
        averages: chart.tall && chart.wide ? chart.averages : ({})
        // over the curve it is beside the value
        zoneShown: chart.full
        zoom: chart.zoom
    }

    Repeater {
        model: 5
        Text {
            readonly property var entry: chart.column.texts[index]
            visible: entry !== undefined
            x: entry ? entry.x * chart.zoom : 0
            y: entry ? entry.y * chart.zoom - baselineOffset : 0
            text: entry ? entry.text : ""
            color: !chart.modern ? "white" : entry && entry.bold && !chart.sample ? window.ui.textMain : window.ui.textMuted
            font.pixelSize: Math.max(1, Math.floor((entry ? entry.size : 10) * chart.zoom))
            font.bold: entry ? entry.bold : false
            Accessible.ignored: true
        }
    }

    Canvas {
        id: canvas
        x: chart.column.left * chart.zoom
        y: chart.tall ? (chart.full ? (chart.wide ? 56 : chart.zone ? 62 : 40) : valueText.over[0] + valueText.over[1] + 6) * chart.zoom
                      : (chart.full ? (chart.modern ? 38 : 8) : (chart.modern ? 78 : 47)) * chart.zoom
        width: Math.max(0, parent.width - x - (chart.tall ? 12 : chart.full && chart.buttons ? 50 : 10) * chart.zoom)
        // tall and full: the time axis is under it
        height: chart.tall ? Math.max(0, (chart.statsTop - (chart.full ? (chart.narrow ? 12 : 16) : chart.narrow ? 0 : 2)) * chart.zoom - y)
                           : (chart.full ? (chart.modern ? 64 : 62) : (chart.modern ? 36 : 27)) * chart.zoom
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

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

        // The zone of each recorded second: the means of a long chart are in the zones between those of short intervals
        function zonesOf(list, zones) {
            var out = []
            for (var i = 0; i < list.length; i++) {
                var z = 0
                while (z + 1 < zones.length && list[i] >= zones[z + 1].from)
                    z++
                out.push(z)
            }
            return out
        }

        // No functions inside onPaint: they give it a block context after its call context, and for the two the JIT of
        // Qt 5.15.0 leaves garbage on the JS stack of an arm64 phone. The garbage collector takes it for an object: a
        // crash after some minutes (QTBUG-111935, fixed in Qt 5.15.14 and 6.5.1)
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
            // no room yet, or only a sliver: the dashes below would have no length, or be thousands
            if (width <= 4 * stroke)
                return
            // the places of the seconds and of their values on the canvas
            var h = height, step = (width - stroke) / (chart.seconds - 1), scale = (h - stroke) / (top - bottom)
            var xs = [], ys = [], targetYs = []
            for (i = 0; i < count; i++) {
                xs.push(width - stroke / 2 - (count - 1 - i) * step)
                ys.push(h - stroke / 2 - (Math.max(bottom, values[i]) - bottom) * scale)
            }
            for (i = 0; i < targets.length; i++)
                targetYs.push(targets[i] === null ? null : h - stroke / 2 - (targets[i] - bottom) * scale)

            // one colour for the whole curve, one of its own for the target: both cross the fill of every zone
            var line = chart.modern && zones.length === 0 ? accent : main
            var targetLine = chart.modern && zones.length === 0 ? main : accent

            // the area under the curve, a new one where the zone changes
            var fills = zones.length > 0 ? steadyZones(zonesOf(history, zones), zones.length).slice(before) : []
            ctx.globalAlpha = zones.length > 0 ? 0.6 : 0.18
            for (var start = 0; start < count; start = i) {
                ctx.beginPath()
                ctx.moveTo(xs[start], h)
                ctx.lineTo(xs[start], ys[start])
                for (i = start + 1; i < count; i++) {
                    ctx.lineTo(xs[i], ys[i])
                    if (fills[i] !== fills[start])
                        break
                }
                ctx.lineTo(xs[Math.min(i, count - 1)], h)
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
            ctx.moveTo(xs[0], ys[0])
            for (i = 0; i < count; i++)
                ctx.lineTo(xs[i], ys[i])
            ctx.stroke()

            // the target, where there is one: dashes as long as 2 seconds at least, measured along the line with its
            // steps. A piece for every second left dots across a steep curve. From the newest value: while the
            // target is steady, the dashes stand still and the curve moves on
            ctx.lineCap = "butt"
            ctx.beginPath()
            var dash = Math.max(2, Math.round(chart.seconds / 50)) * step
            var left = dash, on = true, drawing = false
            for (i = targets.length - 1; i > 0; i--) {
                var there = targets[i] !== null && targets[i - 1] !== null
                var x = xs[i], y = targetYs[i]
                var dx = -step, dy = there ? targetYs[i - 1] - y : 0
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

    // The time axis of the full chart. The classic tile has its icon and name there. Between the - and + buttons there may
    // be no room for both ends: then only the left one
    Repeater {
        id: timeAxis
        readonly property var ends: [qsTr("−%1 min").arg(chart.seconds / 60), qsTr("now")]
        readonly property bool both: (chart.widthOf(ends[0], 10, false) + chart.widthOf(ends[1], 10, false) + 8) * chart.zoom <= canvas.width
        model: chart.full && chart.modern && !chart.badges ? (both ? ends : [ends[0]]) : []
        Text {
            x: index === 0 ? canvas.x : canvas.x + canvas.width - width
            y: chart.tall ? canvas.y + canvas.height + (chart.narrow ? 1 : 2) * chart.zoom : 104 * chart.zoom
            text: modelData
            color: window.ui.textMuted
            font.pixelSize: 10 * chart.zoom
            Accessible.ignored: true
        }
    }
}
