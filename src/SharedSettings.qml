import QtQuick 2.7
import QtQuick.Layouts 1.3

// The last item of a section. After the section's own settings it adds the ones of other sections that work with its
// machine too, while those sections are hidden: "Gears Gain" of Bike Options in Rower Options.
// No setting is written twice. It stays in its own section of settings.qml and says there which machines it is for
// (property string machines: "bike rower"; a section inside a section has its machines property for that). While it is
// needed here, the contents of the hidden sections are made out of sight, and the marked settings are moved from them.
// Only hidden sections are asked, so a setting is never on the page twice.
// The settings of a brand go to the section of that brand (brand: "Domyos" of both), where its own SharedSettings takes
// them; without such a section the one of the hidden section is moved here
Item {
    id: place

    // The section this item is in
    property var section: null
    // In a section of one machine: it is the one on the page. In a section of a brand: the hidden ones of the brand
    readonly property bool borrows: section !== null && section.borrows
    readonly property var ofBrand: section !== null ? section.lenders : []

    visible: false

    // The contents of the hidden sections, out of sight. Each in a Loader, as in its own section: a Loader takes its
    // content away with the bindings already off, not one of them runs once more with no parent
    Component {
        id: contentHolder
        Loader { }
    }
    property var made: []
    // What was moved from them, with the column to put it back to: { item, from }
    property var moved: []
    property bool ready: false

    Component.onCompleted: {
        ready = true
        take()
    }
    // With the section open: only the settings of the others come and go, its own ones stay as they are
    onBorrowsChanged: refresh()
    onOfBrandChanged: refresh()
    function refresh() {
        // Not in the contents made out of sight: the section of this item is the one on the page there too
        if (!ready || parent !== section.contentItem)
            return
        giveBack()
        take()
    }

    function take() {
        var column = parent
        var rows = []
        var sections = []
        if (section.machineFilter) {
            section.machineFilter.lendersOf(section).forEach(function (home) {
                var holder = contentHolder.createObject(place, { sourceComponent: home.accordionContent })
                made.push(holder)
                section.machineFilter.marked(holder.item).forEach(function (item) {
                    if (item.lenders === undefined) {
                        rows.push(item)
                    } else {
                        item.sharedBy = section.machineFilter
                        item.lentFrom = home
                        sections.push(item)
                    }
                })
            })
        } else {
            section.lenders.forEach(function (lent) {
                // Itself out of sight, opened as by a tap: its lists of models wait for its signal. Opened anew: the
                // settings moved from it the last time lost their place when this section was closed
                lent.isOpen = false
                lent.isOpen = true
                rows = rows.concat(lent.sharedBy.marked(lent.contentItem))
            })
        }
        sections.forEach(function (lent) {
            var own = null
            for (var i = 0; i < column.children.length && !own; i++)
                if (column.children[i].lenders !== undefined && column.children[i].brand === lent.brand)
                    own = column.children[i]
            if (own) {
                own.lenders = own.lenders.concat([lent])
                return
            }
            // "Echelon Bike Options" is not a name for a section of a rower
            lent.standsFor = lent.title
            lent.title = qsTr("%1 Options").arg(lent.brand)
            rows.push(lent)
        })
        rows.forEach(function (item) {
            moved.push({ item: item, from: item.parent })
            item.parent = column
        })
    }

    function giveBack() {
        // The sections of a brand first: what they took is in the contents that go below
        if (section.machineFilter)
            for (var i = 0; i < parent.children.length; i++)
                if (parent.children[i].lenders !== undefined && parent.children[i].lenders.length)
                    parent.children[i].lenders = []
        moved.forEach(function (row) { if (row.item && row.from) row.item.parent = row.from })
        moved = []
        made.forEach(function (holder) {
            holder.active = false
            holder.destroy()
        })
        made = []
    }

    // The section closes: what is out of sight was made in the context of the page, and its bindings would outlive this
    Component.onDestruction: made.forEach(function (holder) { holder.active = false })
}
