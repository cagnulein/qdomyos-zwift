import QtQuick 2.7
import QtQuick.Layouts 1.3

// The settings of the machine on the page that stand in the sections of other machines, while those are hidden.
// Nothing is written twice: a setting stays in its own section of settings.qml and says there which machines it is for
// (property string machines: "bike rower"; a section inside a section: machines). When this section opens, the
// contents of the hidden sections are made for it out of sight, and the marked settings are moved in here.
// A section and this one are never open with the same setting: only the hidden ones are asked
AccordionElement {
    id: shared

    // The sections for one kind of machine, in the order of the page
    property var homes: []

    title: qsTr("Shared Machine Options")
    iconName: "devices_other"
    // None of the other sections has a setting for a treadmill
    machines: "bike rower elliptical"
    shown: machineFilter.current !== "all" && !otherMachine && !machineFilter.othersShown

    // Another chip with the section open: made again for that machine
    readonly property string machine: machineFilter.current
    onMachineChanged: {
        if (isOpen) {
            isOpen = false
            isOpen = true
        }
    }

    accordionContent: ColumnLayout {
        id: column
        spacing: 0

        Item { id: outOfSight; visible: false }

        // The contents of the hidden sections, with the settings moved out of them
        property var made: []

        Component.onCompleted: {
            var rows = []
            var sections = []
            for (var i = 0; i < shared.homes.length; i++) {
                if (shared.machineFilter.fits(shared.homes[i].machines))
                    continue
                var content = shared.homes[i].accordionContent.createObject(outOfSight)
                made.push(content)
                shared.machineFilter.marked(content).forEach(function (row) {
                    (row.sharedBy === undefined ? rows : sections).push(row)
                })
            }
            // The sections inside (the ones of a brand) after the settings of every brand
            for (var s = 0; s < sections.length; s++)
                sections[s].sharedBy = shared.machineFilter
            rows.concat(sections).forEach(function (row) { row.parent = column })
        }
        // Left to go with the column, their bindings would run once more with no parent, a TypeError for each
        Component.onDestruction: made.forEach(function (content) { content.destroy() })
    }
}
