import QtQuick 2.14
import QtTest 1.14
import "../../src"
import "../../src/MachineTypes.js" as MachineTypes

// MachineFilter.qml: which settings a page shows for a kind of machine.
// Run: qmltestrunner -input tst/qml   (QT_QPA_PLATFORM=offscreen)
TestCase {
    id: testCase
    name: "MachineFilter"

    // rootItem of the app: the machine in use or the last one
    QtObject {
        id: rootItem
        property string machine: ""
        function lastMachine() { return machine }
    }
    Component {
        id: store
        QtObject { property string settings_machine: "" }
    }
    Component { id: filterObject; MachineFilter { } }

    function make(machine, saved) {
        rootItem.machine = machine
        var settings = createTemporaryObject(store, testCase, { settings_machine: saved })
        return createTemporaryObject(filterObject, testCase, { settings: settings })
    }

    function test_current_data() {
        return [
            { tag: "nothing connected yet", machine: "", saved: "", current: "all" },
            { tag: "the last machine", machine: "bike", saved: "", current: "bike" },
            { tag: "a chosen chip wins", machine: "bike", saved: "rower/bike", current: "rower" },
            { tag: "all chosen", machine: "bike", saved: "all/bike", current: "all" },
            { tag: "chosen with another machine", machine: "treadmill", saved: "rower/bike", current: "treadmill" },
            { tag: "back on the machine of the choice", machine: "bike", saved: "treadmill/bike", current: "treadmill" },
            { tag: "chosen before the first machine", machine: "bike", saved: "rower/all", current: "bike" },
            { tag: "chosen without a machine", machine: "", saved: "rower/all", current: "rower" },
            { tag: "an unknown value is no choice", machine: "bike", saved: "boat/bike", current: "bike" },
            { tag: "half a value is no choice", machine: "bike", saved: "rower", current: "bike" },
            { tag: "an unknown machine shows all", machine: "boat", saved: "", current: "all" }
        ]
    }
    function test_current(data) {
        compare(make(data.machine, data.saved).current, data.current)
    }

    function test_fits() {
        var f = make("bike", "")
        verify(f.fits(""))
        verify(f.fits("bike elliptical"))
        verify(!f.fits("treadmill rower"))
        f.choose("all")
        verify(f.fits("treadmill"))
    }

    // Back on the chip of the own machine nothing is kept: the next machine brings its own chip
    function test_own_chip_is_not_a_choice() {
        var f = make("bike", "")
        f.choose("treadmill")
        compare(f.settings.settings_machine, "treadmill/bike")
        compare(f.current, "treadmill")
        f.choose("bike")
        compare(f.settings.settings_machine, "")
        compare(f.current, "bike")
    }

    function test_search_shows_all_and_keeps_the_choice() {
        var f = make("bike", "rower/bike")
        f.everything = true
        compare(f.current, "all")
        compare(f.settings.settings_machine, "rower/bike")
        f.choose("rower")
        compare(f.current, "rower")
    }

    // A setting of a section for other machines, shown to the bikes in their own section: never twice on the page
    function test_lends() {
        var f = make("bike", "")
        verify(f.lends("bike", "treadmill rower"))
        verify(!f.lends("rower", "treadmill"), "for another kind")
        verify(!f.lends("bike", "bike treadmill"), "its own section is on the page")
        f.othersShown = true
        verify(!f.lends("bike", "treadmill rower"), "the other sections are brought up")
        f.othersShown = false
        f.everything = true
        verify(!f.lends("bike", "treadmill rower"), "all is shown")
    }

    function test_another_chip_puts_the_others_away() {
        var f = make("bike", "")
        f.othersShown = true
        f.choose("rower")
        verify(!f.othersShown)
    }

    function test_every_listed_tile_has_known_kinds() {
        var keys = Object.keys(MachineTypes.tiles)
        verify(keys.length > 0)
        for (var i = 0; i < keys.length; i++) {
            var kinds = MachineTypes.tiles[keys[i]].split(" ")
            verify(kinds.length < MachineTypes.kinds.length, keys[i])
            for (var k = 0; k < kinds.length; k++)
                verify(MachineTypes.kinds.indexOf(kinds[k]) >= 0, keys[i])
        }
    }
}
