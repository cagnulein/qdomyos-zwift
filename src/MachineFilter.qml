import QtQuick 2.7
import "MachineTypes.js" as MachineTypes

// Which settings a page shows: the ones for one kind of machine, or all of them. One object per page
QtObject {
    id: filter

    // The Settings object of the settings page
    property var settings
    // The sections of the settings page that are for one kind of machine
    property var homes: []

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
        // The kind first: the page would be laid out for the one of before once more
        settings.settings_machine = kind === own ? "" : kind + "/" + own
        everything = false
        othersShown = false
    }

    // The section of the machine on the page, while the ones of the other machines are hidden
    function borrows(machines) { return current !== "all" && !othersShown && machines === current }
    // The hidden sections that have settings for the machine of that one (SharedSettings.qml)
    function lendersOf(section) {
        if (!borrows(section.machines))
            return []
        return homes.filter(function (home) { return home.lendsTo.split(" ").indexOf(current) >= 0 })
    }

    // The settings of a column that say they are for the machine on the page, for SharedSettings.qml. The descriptions
    // under a setting go with it
    function marked(column) {
        var list = []
        var above = false
        for (var i = 0; i < column.children.length; i++) {
            var item = column.children[i]
            if (item.machines !== undefined)
                above = item.machines !== "" && fits(item.machines)
            else if (!isDescription(item))
                above = false
            if (above)
                list.push(item)
        }
        return list
    }
    // A text as the settings write a description: in italic, the modern look - in the muted colour
    function isDescription(item) {
        return item.text !== undefined && item.wrapMode !== undefined && item.checked === undefined && item.readOnly === undefined
            && (item.font.italic || Qt.colorEqual(item.color, window.ui.textMuted))
    }

    // machines: kinds separated by a space, empty - for any machine
    function fits(machines) {
        return machines === "" || current === "all" || machines.split(" ").indexOf(current) >= 0
    }
}
