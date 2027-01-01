.pragma library

// The virtual gear table of the Wahoo Options page (gear_configuration) as chainrings and a cassette, and back.
// A row: { gear, crankset, cog, active }. No QML here: tst/qml/tst_geartablerules.qml runs it alone

// More teeth than these are not teeth but a ratio x 100 (the Reality Bender preset), as in wheelCircumference::gearsDrive
var MOST_RING = 80
var MOST_COG = 60
var MOST_RINGS = 3
var MOST_COGS = 14
var FEWEST_TEETH = 5

// The usual sets offered as they are: the road cassettes of 12 cogs (SRAM from 10, Shimano from 11) and the chainrings
var CASSETTES = [
    [10, 11, 12, 13, 14, 15, 16, 17, 19, 21, 24, 28],
    [10, 11, 12, 13, 14, 15, 17, 19, 21, 24, 27, 30],
    [10, 11, 12, 13, 14, 15, 17, 19, 21, 24, 28, 33],
    [10, 11, 12, 13, 15, 17, 19, 21, 24, 28, 32, 36],
    [11, 12, 13, 14, 15, 16, 17, 19, 21, 23, 25, 28],
    [11, 12, 13, 14, 15, 16, 17, 19, 21, 24, 27, 30],
    [11, 12, 13, 14, 15, 17, 19, 21, 24, 27, 30, 34]
]
var CHAINRINGS = [[34, 50], [36, 52], [39, 53], [33, 46], [35, 48], [30, 43], [40]]

// "11-34" for a cassette, "50/34" for chainrings
function setName(list, cassette) {
    if (list.length === 0)
        return ""
    return cassette ? list[0] + "-" + list[list.length - 1] : list.slice().reverse().join("/")
}

// The teeth to choose from in rows of five, 10 to 14, 15 to 19: 0 is an empty place before the first number. From a smaller
// and up to a larger number when the table has one
function choices(cassette, list) {
    var first = Math.min.apply(null, list.concat([cassette ? 9 : 20]))
    var last = Math.max.apply(null, list.concat([cassette ? 52 : 62]))
    var out = []
    for (var i = first - first % 5; i <= last; i++)
        out.push(i < first ? 0 : i)
    return out
}

// The list with this number added or taken away; a full list takes no more
function toggled(list, value, most) {
    if (list.indexOf(value) >= 0)
        return list.filter(function (other) { return other !== value })
    return list.length >= most ? list : list.concat([value]).sort(function (a, b) { return a - b })
}

// The numbers of a text: "30, 43", "10-11-13", "30/43". Each once, the smallest first
function numbers(text) {
    var out = []
    var value = -1
    var typed = String(text) + " "
    for (var i = 0; i < typed.length; i++) {
        var digit = "0123456789".indexOf(typed.charAt(i))
        if (digit >= 0) {
            // no number of teeth is that long: it stays over the limit instead of growing into "Infinity"
            value = Math.min(99999, Math.max(0, value) * 10 + digit)
        } else if (value >= 0) {
            if (out.indexOf(value) < 0)
                out.push(value)
            value = -1
        }
    }
    return out.sort(function (a, b) { return a - b })
}

function within(list, count, most) {
    return list.length >= 1 && list.length <= count && list[0] >= FEWEST_TEETH && list[list.length - 1] <= most
}

function ringsValid(list) {
    return within(list, MOST_RINGS, MOST_RING)
}

function cogsValid(list) {
    return within(list, MOST_COGS, MOST_COG)
}

// The rows in use
function active(rows) {
    return rows.filter(function (row) { return row.active && row.crankset > 0 && row.cog > 0 })
}

// The different chainrings ("crankset") or cogs ("cog") of the rows, the smallest first
function teeth(rows, key) {
    return numbers(active(rows).map(function (row) { return row[key] }).join(" "))
}

function same(rows, others) {
    var a = active(rows)
    var b = active(others)
    return a.length === b.length && a.every(function (row, i) {
        return row.gear === b[i].gear && row.crankset === b[i].crankset && row.cog === b[i].cog
    })
}

function copy(rows) {
    return rows.map(function (row) { return { gear: row.gear, crankset: row.crankset, cog: row.cog, active: row.active } })
}

// The gears of these chainrings and this cassette, from the easiest to the hardest. A chainring but the largest is not used
// with the last third of the cassette, and the next one starts at its first cog that is at least 5 % harder than the gear
// before. This gives the presets Time Trial, Alpine, Explorer and the table of a new installation as they are. A preset of
// the same teeth is taken as it is: Rolling Hills changes the chainring one cog earlier
function build(rings, cogs, presets) {
    for (var p = 0; p < presets.length; p++)
        if (teeth(presets[p], "crankset").join() === rings.join() && teeth(presets[p], "cog").join() === cogs.join())
            return copy(presets[p])
    var rows = []
    for (var r = 0; r < rings.length; r++) {
        var left = r === rings.length - 1 ? 0 : Math.min(cogs.length - 1, Math.round(cogs.length / 3))
        var started = false
        for (var c = cogs.length - 1; c >= left; c--) {
            var last = rows.length > 0 ? rows[rows.length - 1] : null
            if (!started && last && rings[r] / cogs[c] < 1.05 * last.crankset / last.cog)
                continue
            started = true
            rows.push({ gear: rows.length + 1, crankset: rings[r], cog: cogs[c], active: true })
        }
    }
    return rows
}

// The chainrings and the cassette say all about this table: a change of them builds the same kind of table. Otherwise it was
// made gear by gear
function described(rows, presets) {
    var rings = teeth(rows, "crankset")
    var cogs = teeth(rows, "cog")
    return ringsValid(rings) && cogsValid(cogs) && same(rows, build(rings, cogs, presets))
}
