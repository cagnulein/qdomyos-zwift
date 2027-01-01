import QtQuick 2.7
import QtQuick.Layouts 1.3

// The last item of a section: after its own settings come the settings of other sections go that work with its machine too, while those sections
// are hidden: "Gears Gain" of Bike Options in Rower Options.
// No setting is written twice. It stays in its own section of settings.qml and says there which machines it is for
// (property string machines: "bike rower"; a section inside a section: machines). When the section with this item
// opens, the contents of the hidden sections are made for it out of sight, and the marked settings are moved here.
// Only hidden sections are asked, so a setting is never on the page twice.
// The settings of a brand go to the section of that brand (brand: "Domyos" of both), where its own SharedSettings takes
// them; without such a section the one of the hidden section is moved here
Item {
    id: place

    // The section this item is in
    property var section: null

    visible: false

    // The contents of the hidden sections, with the settings moved out of them
    property var made: []

    Component.onCompleted: {
        var lenders = section.machineFilter ? section.machineFilter.lendersOf(section) : section.lenders
        if (!lenders.length)
            return
        var filter = section.machineFilter || lenders[0].sharedBy
        var column = parent
        var rows = []
        var sections = []
        for (var i = 0; i < lenders.length; i++) {
            var content = null
            if (section.machineFilter) {
                content = lenders[i].accordionContent.createObject(place)
                made.push(content)
            } else {
                // A section of a brand, itself out of sight: opened as by a tap, its lists of models wait for its signal.
                // Opened anew: the settings of the last time went with the section they were moved to
                lenders[i].isOpen = false
                lenders[i].isOpen = true
                content = lenders[i].contentItem
            }
            filter.marked(content).forEach(function (item) {
                (item.lenders === undefined ? rows : sections).push(item)
            })
        }
        sections.forEach(function (lent) {
            lent.sharedBy = filter
            for (var k = 0; k < column.children.length; k++) {
                var own = column.children[k]
                if (own.lenders !== undefined && own.brand !== "" && own.brand === lent.brand) {
                    own.lenders = own.lenders.concat([lent])
                    return
                }
            }
            // "Echelon Bike Options" is not a name for a section of a rower
            lent.standsFor = lent.title
            lent.title = qsTr("%1 Options").arg(lent.brand)
            rows.push(lent)
        })
        rows.forEach(function (item) { item.parent = column })
    }
    // Left to go with the column, their bindings would run once more with no parent, a TypeError for each
    Component.onDestruction: made.forEach(function (content) { content.destroy() })
}
