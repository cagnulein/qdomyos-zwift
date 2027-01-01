import QtQuick 2.14
import QtTest 1.14
import "../../src/GearTableRules.js" as GearTableRules

// GearTableRules.js: the gear table made of chainrings and a cassette on the Wahoo Options page.
// Run: qmltestrunner -input tst/qml   (QT_QPA_PLATFORM=offscreen)
TestCase {
    id: testCase
    name: "GearTableRules"

    function rows(pairs) {
        return pairs.map(function (pair, i) { return { gear: i + 1, crankset: pair[0], cog: pair[1], active: true } })
    }
    function ring(teeth, cogs) {
        return cogs.map(function (cog) { return [teeth, cog] })
    }
    // the presets of gears.qml and the table of a new installation
    readonly property var standard: rows(ring(38, [44, 38, 32, 28, 24, 21, 19, 17, 15, 13, 11, 10]))
    readonly property var alpine: rows(ring(30, [36, 32, 28, 24, 21, 19, 17, 15]).concat(ring(43, [19, 17, 15, 13, 12, 11, 10])))
    readonly property var timeTrial: rows(ring(36, [28, 24, 21, 19, 18, 17, 16, 15, 14])
                                          .concat(ring(52, [19, 18, 17, 16, 15, 14, 13, 12, 11, 10])))
    readonly property var explorer: rows(ring(40, [46, 38, 32, 28, 24, 21, 19, 17, 15, 13, 12, 11, 10]))
    readonly property var rollingHills: rows(ring(33, [33, 28, 24, 21, 19, 17, 15]).concat(ring(46, [19, 17, 15, 14, 13, 12, 11, 10])))
    readonly property var realityBender: rows([[75, 100], [87, 100], [99, 100], [549, 100]])

    function test_numbers_data() {
        return [
            { tag: "comma", text: "43, 30", list: [30, 43] },
            { tag: "dash", text: "10-11-13", list: [10, 11, 13] },
            { tag: "slash", text: "50/34", list: [34, 50] },
            { tag: "twice", text: "11 11 12", list: [11, 12] },
            { tag: "zero", text: "0", list: [0] },
            { tag: "empty", text: "", list: [] },
            { tag: "no digits", text: "-, ", list: [] },
            { tag: "long", text: "123456789012345678901234567890", list: [99999] }
        ]
    }
    function test_numbers(data) {
        compare(GearTableRules.numbers(data.text), data.list)
    }

    function test_toggled() {
        compare(GearTableRules.toggled([30, 43], 36, 3), [30, 36, 43])
        compare(GearTableRules.toggled([30, 36, 43], 36, 3), [30, 43])
        compare(GearTableRules.toggled([30, 36, 43], 50, 3), [30, 36, 43])
        compare(GearTableRules.toggled([], 11, 14), [11])
    }

    function test_choices() {
        var cogs = GearTableRules.choices(true, [])
        // rows of five from the round numbers, empty places before the first
        compare(cogs.slice(0, 7), [0, 0, 0, 0, 9, 10, 11])
        compare(cogs[cogs.length - 1], 52)
        compare(GearTableRules.choices(false, []).slice(0, 2), [20, 21])
        // a number of the saved table is there to be taken away, in its own column
        var wide = GearTableRules.choices(true, [8, 11, 60])
        compare(wide.slice(0, 5), [0, 0, 0, 8, 9])
        compare(wide[wide.length - 1], 60)
        compare(wide[10], 15)
    }

    // Every usual set can be chosen, and gives a table that is recognized again
    function test_sets() {
        GearTableRules.CASSETTES.forEach(function (cassette) {
            verify(GearTableRules.cogsValid(cassette))
            compare(cassette.length, 12)
            verify(GearTableRules.described(GearTableRules.build([34, 50], cassette, []), []))
        })
        GearTableRules.CHAINRINGS.forEach(function (rings) {
            verify(GearTableRules.ringsValid(rings))
            verify(GearTableRules.described(GearTableRules.build(rings, GearTableRules.CASSETTES[0], []), []))
        })
        compare(GearTableRules.setName([11, 12, 34], true), "11-34")
        compare(GearTableRules.setName([34, 50], false), "50/34")
        compare(GearTableRules.setName([], false), "")
    }

    function test_limits() {
        verify(GearTableRules.ringsValid([30, 43]))
        verify(GearTableRules.ringsValid([22, 32, 42]))
        verify(!GearTableRules.ringsValid([]))
        verify(!GearTableRules.ringsValid([10, 20, 30, 40]))
        verify(!GearTableRules.ringsValid([0, 40]))
        verify(!GearTableRules.ringsValid([81]))
        verify(GearTableRules.cogsValid([10, 60]))
        verify(!GearTableRules.cogsValid([10, 61]))
        verify(!GearTableRules.cogsValid([4, 11]))
    }

    function test_presetsByTheRule_data() {
        return [{ tag: "standard", table: standard }, { tag: "alpine", table: alpine },
                { tag: "time trial", table: timeTrial }, { tag: "explorer", table: explorer }]
    }
    function test_presetsByTheRule(data) {
        var built = GearTableRules.build(GearTableRules.teeth(data.table, "crankset"), GearTableRules.teeth(data.table, "cog"), [])
        compare(JSON.stringify(built), JSON.stringify(data.table))
        verify(GearTableRules.described(data.table, []))
    }

    // the rule gives another table for these teeth, the preset wins
    function test_presetFirst() {
        verify(!GearTableRules.described(rollingHills, []))
        verify(GearTableRules.described(rollingHills, [alpine, rollingHills]))
        var built = GearTableRules.build(GearTableRules.teeth(rollingHills, "crankset"),
                                         GearTableRules.teeth(rollingHills, "cog"), [alpine, rollingHills])
        verify(GearTableRules.same(built, rollingHills))
        // a copy: the page edits its rows in place
        built[0].cog = 1
        compare(rollingHills[0].cog, 33)
    }

    function test_alwaysHarder_data() {
        return [
            { tag: "compact", rings: [34, 50], cogs: [11, 12, 13, 14, 15, 17, 19, 21, 24, 28], first: [34, 28], last: [50, 11] },
            { tag: "triple", rings: [30, 39, 53], cogs: [11, 13, 15, 17, 19, 21, 24, 28], first: [30, 28], last: [53, 11] },
            { tag: "one of each", rings: [42], cogs: [14], first: [42, 14], last: [42, 14] },
            { tag: "one cog", rings: [34, 50], cogs: [14], first: [34, 14], last: [50, 14] },
            { tag: "two cogs", rings: [34, 50], cogs: [11, 28], first: [34, 28], last: [50, 11] },
            { tag: "near rings", rings: [49, 50], cogs: [11, 12, 13], first: [49, 13], last: [50, 11] },
            { tag: "far rings", rings: [20, 60], cogs: [10, 11, 12, 13], first: [20, 13], last: [60, 10] }
        ]
    }
    function test_alwaysHarder(data) {
        var built = GearTableRules.build(data.rings, data.cogs, [])
        compare([built[0].crankset, built[0].cog], data.first)
        compare([built[built.length - 1].crankset, built[built.length - 1].cog], data.last)
        for (var i = 0; i < built.length; i++) {
            compare(built[i].gear, i + 1)
            if (i > 0)
                verify(built[i].crankset / built[i].cog > built[i - 1].crankset / built[i - 1].cog)
        }
    }

    function test_madeGearByGear() {
        var edited = GearTableRules.copy(alpine)
        // one cog is another one: still a cassette
        edited[3].cog = 25
        verify(GearTableRules.described(edited, [alpine]))
        // one gear with a chainring of its own
        edited[3].crankset = 31
        verify(!GearTableRules.described(edited, [alpine]))
        // the rows taken out of the table stay in the setting as not active
        var cut = GearTableRules.copy(alpine)
        cut[14].active = false
        compare(GearTableRules.active(cut).length, 14)
        verify(!GearTableRules.described(cut, [alpine]))
        // ratios, not teeth
        verify(!GearTableRules.described(realityBender, [realityBender]))
        verify(!GearTableRules.described([], [alpine]))
    }
}
