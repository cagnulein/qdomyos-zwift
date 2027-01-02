import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.3

// Header of a settings section in the modern look: a rounded card for a top-level section,
// a filled card inside an open one, a chevron that turns when the section opens
Rectangle {
    id: header
    property string title: ""
    property bool isOpen: false
    property bool nested: false
    // 1 - a top-level section, 2 and deeper - a subsection (a filled card)
    property int depth: nested ? 2 : 1
    // "expand_more" turns over when the section opens; "chevron_right" opens a page
    property string chevron: "expand_more"
    // Name of a leading icon (a key of UiIcons.codes); empty - no icon, the title starts at 16
    property string iconName: ""
    // A section of another machine (MachineFilter.qml): a dashed outline while it is closed
    property bool dashed: false
    signal clicked()

    Layout.fillWidth: true
    // On the margin of its page: the block of the section is as wide as
    // the cards of the page (was 8 in from them)
    Layout.leftMargin: 0
    Layout.rightMargin: 0
    Layout.topMargin: nested ? 2 : 6
    implicitHeight: Math.max(nested ? 48 : 56, headerTitle.implicitHeight + 24)
    radius: nested ? 12 : 16
    color: headerArea.pressed ? window.ui.surfaceHighest
         : isOpen ? window.ui.surfaceHigh
         : depth >= 2 ? window.ui.surfaceHigh
         : window.ui.surface

    Accessible.role: Accessible.Button
    // A header that opens in place says its state in the name: on Android Qt reads the description
    // only when the name is empty (QTBUG-128494, fixed in Qt 6.10 by joining them with ", ")
    Accessible.name: chevron === "expand_more" ? title + ", " + (isOpen ? qsTr("Expanded") : qsTr("Collapsed")) : title
    Accessible.onPressAction: header.clicked()

    Loader {
        active: header.dashed && !header.isOpen
        anchors.fill: parent
        sourceComponent: UiDashedFrame { radius: header.radius }
    }

    Rectangle {
        visible: header.isOpen && !header.nested
        // On the outline of the section block (1 px outside the header): no gap between them
        x: -1
        width: 4
        height: parent.height - 24
        anchors.verticalCenter: parent.verticalCenter
        radius: 2
        color: window.ui.accent
    }

    // Leading icon, so a section is found by eye in the long list: Material 3 list item - 24 icon
    // 16 in from the edge and 16 to the text; muted as the icons of the drawer, accent when open.
    // In the middle of a title of one or two lines; with three and more (large text, a long translation)
    // at the middle of its first line, as the content of a three-line list item stands at the top
    UiIcon {
        id: headerIcon
        visible: header.iconName !== ""
        anchors.left: parent.left
        anchors.leftMargin: 16
        y: headerTitle.lineCount >= 3
           ? Math.round(headerTitle.y + (headerTitle.contentHeight / headerTitle.lineCount - height) / 2)
           : Math.round((parent.height - height) / 2)
        width: 24
        height: 24
        name: header.iconName
        color: header.isOpen ? window.ui.accent : window.ui.textMuted
    }

    Label {
        id: headerTitle
        anchors.left: headerIcon.visible ? headerIcon.right : parent.left
        // 16 in from the edge, as the text of a setting from the edge of its frame (was 18 at the
        // top level); 16 from the icon when there is one
        anchors.leftMargin: 16
        anchors.right: headerChevron.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: window.ui.plainTitle(header.title)
        wrapMode: Text.WordWrap
        font.pixelSize: header.nested ? window.ui.fontLabelLarge : window.ui.fontBody // nested: Title Small 14
        font.weight: Font.Medium
        color: header.isOpen ? window.ui.accent : window.ui.textMain
    }

    UiIcon {
        id: headerChevron
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        name: header.chevron
        color: window.ui.textMuted
        rotation: header.chevron === "expand_more" && header.isOpen ? 180 : 0
        Behavior on rotation { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
    }

    MouseArea {
        id: headerArea
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: header.clicked()
    }
}
