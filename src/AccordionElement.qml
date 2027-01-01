import QtQuick 2.7
import QtQuick.Layouts 1.3

ColumnLayout {
    id: rootElement
    property bool isOpen: false
    property string title: ""
    // Modern look: icon before the title of a top-level section (a key of UiIcons.codes)
    property string iconName: ""
    // The kinds of machine it is for, separated by a space (MachineFilter.qml); empty - for any
    property string machines: ""
    property var machineFilter: null
    // Of another machine than the page shows: on the page only with the others brought up
    readonly property bool otherMachine: machineFilter !== null && !machineFilter.fits(machines)
    // Hidden, it holds no content: SharedSettings.qml may show some of its settings in another section meanwhile, and a
    // switch tapped there would be left as it was here
    property bool shown: !otherMachine || machineFilter.othersShown
    visible: shown
    // It shows the settings of the hidden sections that are for its machine too (SharedSettings.qml). Changed with the
    // content there, the content is made again. Without one yet it is being made, and asks by itself
    readonly property bool borrows: machineFilter !== null && machineFilter.borrows(machines)
    onBorrowsChanged: {
        if (contentLoader.item && isOpen && shown) {
            isOpen = false
            isOpen = true
        }
    }
    // A section inside another one: the settings of the same brand in two sections find each other by it
    property string brand: ""
    // The hidden sections of its brand, for SharedSettings.qml inside it
    property var lenders: []
    // Lent to another section: the MachineFilter, only the settings for its machine are shown
    property var sharedBy: null
    // Its title on its own place, when SharedSettings.qml gave it another one
    property string standsFor: ""
    property alias color: accordionHeader.color
    property alias textColor: accordionText.color
    property alias textFont: accordionText.font.family
    property alias textFontSize: accordionText.font.pixelSize
    property alias indicatRectColor: indicatRect.color
    default property alias accordionContent: contentLoader.sourceComponent
    // What is in the open section, null while it is closed
    readonly property alias contentItem: contentLoader.item

    // Signal emitted when content becomes visible
    signal contentBecameVisible()

    // How deep the section is: 1 - a top-level one, 2 - inside it, and so on. The modern look
    // frames an open section as one block, a section inside another one (at any depth) as the second level
    readonly property int depth: {
        var d = 1
        for (var p = parent; p; p = p.parent)
            if (p.isOpen !== undefined && p.title !== undefined && p.accordionContent !== undefined)
                d++
        return d
    }
    // Inside another section: the modern look draws it as a smaller filled card
    readonly property bool nested: depth > 1

    spacing: 0
    Layout.fillWidth: true

    // Modern look: the header of the section, made only while the look is on - the classic look
    // does not carry it hidden in every section of a page. The loader stands in the column for the
    // header: the layout margins and the corners are the ones of the header
    Loader {
        id: sectionHeader
        active: window.ui.modern
        visible: active
        Layout.fillWidth: true
        Layout.leftMargin: item ? item.Layout.leftMargin : 0
        Layout.rightMargin: item ? item.Layout.rightMargin : 0
        Layout.topMargin: item ? item.Layout.topMargin : 0
        readonly property real radius: item ? item.radius : 0
        sourceComponent: UiSectionHeader {
            title: rootElement.title
            isOpen: rootElement.isOpen
            nested: rootElement.nested
            depth: rootElement.depth
            iconName: rootElement.iconName
            chevron: "expand_more"
            dashed: rootElement.otherMachine
            onClicked: rootElement.isOpen = !rootElement.isOpen

            // A short copy of the header at the top of the page while the open section scrolls
            // under it
            UiStickyHeader {
                section: rootElement
                header: sectionHeader
            }
        }
    }

    Rectangle {
        id: accordionHeader
        visible: !window.ui.modern
        color: "red"
        Layout.alignment: Qt.AlignTop
        Layout.fillWidth: true
        height: Math.max(48, accordionText.y + accordionText.height + 13)
        Layout.preferredHeight: height

        Accessible.role: Accessible.Button         
        // The state follows isOpen and is part of the name: on Android Qt reads the description only
        // when the name is empty (QTBUG-128494, fixed in Qt 6.10 by joining them with ", "), so
        // TalkBack never said it. The words are the ones of the modern header, already translated
        Accessible.name: title + ", " + (rootElement.isOpen ? qsTranslate("UiSectionHeader", "Expanded")
                                                            : qsTranslate("UiSectionHeader", "Collapsed"))
        // The press action of a screen reader opens or closes the section like a tap on the header
        Accessible.onPressAction: rootElement.isOpen = !rootElement.isOpen

        Rectangle {
            id: indicatRect
            // Centred on the first line of the title: a fixed y sat below it with a smaller or bigger font
            x: 16; y: accordionText.y + (accordionText.height / Math.max(1, accordionText.lineCount) - height) / 2
            width: 8; height: 8
            radius: 8
            color: "white"
        }

        Text {
            id: accordionText
            x: 34; y: 13
            color: "#FFFFFF"
            font: window.headerFont
            text: rootElement.title
            // A long title wraps before the arrow at any text size, and the header grows
            width: indicatImg.x - x - 8
            wrapMode: Text.Wrap
            // Beside the dot in every language: Arabic and Hebrew would go to the arrow
            horizontalAlignment: Text.AlignLeft
        }

        Image {
            // Centred on the first line of the title, like the dot
            y: accordionText.y + (accordionText.height / Math.max(1, accordionText.lineCount) - height) / 2
            anchors.right: parent.right
            anchors.rightMargin: 20
            width: 30; height: 30
            id: indicatImg
            // Bound to isOpen: a section opened from code (a search result) shows the right arrow
            source: rootElement.isOpen ? "qrc:/icons/arrow-expand-vertical.png" : "qrc:/icons/arrow-collapse-vertical.png"
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: rootElement.isOpen = !rootElement.isOpen
        }
    }

    // Loader with enhanced visibility handling
    Loader {
        id: contentLoader
        active: rootElement.isOpen && rootElement.shown
        visible: false // Start invisible
        Layout.fillWidth: true
        // Modern look: inside the block of the section and inside the frames of its settings
        Layout.leftMargin: settingFrames.insetLeft
        Layout.rightMargin: settingFrames.insetRight
        Layout.topMargin: settingFrames.insetTop
        Layout.bottomMargin: settingFrames.insetBottom
        // Under the header: the block frame starts behind it
        z: -1
        asynchronous: false

        // Modern look: made the first time the look is on, and kept - back in the classic look it
        // gives the settings their own margins again
        Loader {
            id: settingFrames
            property bool used: false
            active: window.ui.modern || used
            onLoaded: used = true
            z: -1
            readonly property int insetLeft: item ? item.insetLeft : 0
            readonly property int insetRight: item ? item.insetRight : 0
            readonly property int insetTop: item ? item.insetTop : 0
            readonly property int insetBottom: item ? item.insetBottom : 0
            readonly property int framePadH: item ? item.framePadH : 0
            sourceComponent: UiSettingFrames {
                holder: contentLoader
                content: contentLoader.item
                header: sectionHeader
                depth: rootElement.depth
            }
        }

        onLoaded: {
            if (item) {
                if (rootElement.sharedBy) {
                    var kept = rootElement.sharedBy.marked(item)
                    for (var i = 0; i < item.children.length; i++)
                        if (kept.indexOf(item.children[i]) < 0)
                            item.children[i].visible = false
                }
                item.Layout.fillWidth = true
                visible = true
                rootElement.contentBecameVisible()
            }
        }

        // Handle visibility changes
        onVisibleChanged: {
            if (visible && status === Loader.Ready) {
                rootElement.contentBecameVisible()
            }
        }
    }

    // Handle accordion closing
    onIsOpenChanged: {
        if (!isOpen) {
            contentLoader.visible = false
        }
    }
}
