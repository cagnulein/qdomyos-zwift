import QtQuick 2.7
import "MachineTypes.js" as MachineTypes

// Which settings a page shows: the ones for one kind of machine, or all of them. One object per page
QtObject {
    id: filter

    // The Settings object of the settings page
    property var settings

    // The chip of the machine QZ was connected to last; without one everything is shown
    readonly property string own: MachineTypes.kinds.indexOf(rootItem.lastMachine()) >= 0 ? rootItem.lastMachine() : "all"
    // The chip the user chose and the own one of that moment: "treadmill/bike"; empty - the own one. With a machine
    // of another kind the choice does not count
    readonly property var choice: settings.settings_machine.split("/")
    readonly property string saved: choice.length === 2 && choice[1] === own
                                    && (choice[0] === "all" || MachineTypes.kinds.indexOf(choice[0]) >= 0) ? choice[0] : ""
    // The search opened a setting of another machine: everything is shown until back, the next search or the next visit,
    // the choice stays saved. Not until another page opens over this one: back from it the section is still there
    property bool everything: false
    // "Show settings for other machines" at the end of the page
    property bool othersShown: false

    readonly property string current: everything ? "all" : saved !== "" ? saved : own

    // Short names: the full ones do not fit the row of chips of a phone in most languages
    readonly property var names: ({ "all": qsTr("All"), "bike": qsTr("Bike"), "treadmill": qsTr("Treadmill"),
                                    "rower": qsTr("Rower"), "elliptical": qsTr("Elliptical") })
    function namesOf(machines) {
        return machines.split(" ").map(function (kind) { return names[kind] }).join(", ")
    }

    function choose(kind) {
        everything = false
        othersShown = false
        settings.settings_machine = kind === own ? "" : kind + "/" + own
    }

    // A setting that stands in the section of other machines, but works with this kind too: shown in the section of
    // this kind while its own one is hidden. home: the machines of its own section
    function lends(kind, home) {
        return current === kind && !fits(home) && !othersShown
    }

    // machines: kinds separated by a space, empty - for any machine
    function fits(machines) {
        return machines === "" || current === "all" || machines.split(" ").indexOf(current) >= 0
    }
}
