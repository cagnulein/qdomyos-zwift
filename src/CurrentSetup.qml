import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.0
import Qt.labs.platform 1.1 as P

// What QZ uses now: the trainer, the sensors, the virtual device and the connections. A tap on a row opens its
// setting. In grey the devices QZ was connected to before, with a button to remove them from the page.
// The rows come from CurrentSetup::rows() (currentsetup.cpp).
Flickable {
    id: currentSetupPage

    // main.qml: this page is already on top
    readonly property bool isCurrentSetup: true
    readonly property bool modern: window.ui.modern
    readonly property int sideMargin: modern ? Math.max(16, window.contentSideMargin) : 10
    readonly property color textColor: modern ? window.ui.textMain : Material.foreground
    readonly property color mutedColor: modern ? window.ui.textMuted : "#B8B8B8"

    function rowsOf(section) {
        return rootItem.currentSetup.filter(function(row) { return row.section === section })
    }

    function joined(parts, separator) {
        return parts.filter(function(part) { return !!part }).join(separator)
    }

    contentWidth: width
    contentHeight: content.height + 24
    flickableDirection: Flickable.AutoFlickIfNeeded
    ScrollIndicator.vertical: ScrollIndicator {}
    // Android: a node of its own, so TalkBack scrolls the page to the rows below the screen, as the tiles of Home.qml
    Accessible.role: Accessible.Pane
    Accessible.ignored: Qt.platform.os !== "android"

    StackView.onActivating: {
        // left visible by the settings page a row opened
        toolButtonLoadSettings.visible = false
        toolButtonSaveSettings.visible = false
        rootItem.setCurrentSetupShown(true)
    }
    StackView.onDeactivating: rootItem.setCurrentSetupShown(false)

    UiMessageDialog {
        id: removeDialog
        property string deviceId: ""
        property string deviceName: ""
        title: qsTr("Remove from the list")
        text: qsTr("Remove '%1' from the list? It comes back when it connects again.").arg(deviceName)
        buttons: P.MessageDialog.Yes | P.MessageDialog.Cancel
        yesText: qsTr("Remove")
        destructive: true
        onAccepted: rootItem.removePreviousDevice(deviceId)
    }

    Column {
        id: content
        x: currentSetupPage.sideMargin
        width: currentSetupPage.width - 2 * currentSetupPage.sideMargin

        Label {
            width: parent.width
            text: qsTr("Current setup")
            horizontalAlignment: currentSetupPage.modern ? Text.AlignLeft : Text.AlignHCenter
            color: currentSetupPage.textColor
            font.pixelSize: currentSetupPage.modern ? window.ui.fontHeadline : window.ui.fontBase
            font.weight: currentSetupPage.modern ? Font.DemiBold : Font.Bold
            topPadding: currentSetupPage.modern ? 12 : 0
            wrapMode: Text.WordWrap
            Accessible.role: Accessible.Heading
            Accessible.name: text
            // Under the question of removeDialog (modalOpen of main.qml) each element leaves the tree, as in Home.qml
            Accessible.ignored: window.modalOpen
        }

        Repeater {
            model: [
                { key: "trainer", title: qsTr("Trainer") },
                { key: "sensors", title: qsTr("Sensors") },
                { key: "virtual", title: qsTr("Virtual device") },
                { key: "connections", title: qsTr("Connections") }
            ]
            delegate: Column {
                id: sectionItem
                readonly property var rows: currentSetupPage.rowsOf(modelData.key)
                width: content.width

                Label {
                    width: parent.width
                    text: modelData.title
                    color: currentSetupPage.modern ? window.ui.accent : currentSetupPage.textColor
                    font.pixelSize: currentSetupPage.modern ? window.ui.fontLabel : window.ui.fontBase
                    font.weight: currentSetupPage.modern ? Font.DemiBold : Font.Bold
                    topPadding: 16
                    bottomPadding: 8
                    leftPadding: currentSetupPage.modern ? 0 : 6
                    wrapMode: Text.WordWrap
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                    Accessible.ignored: window.modalOpen
                }

                Rectangle {
                    id: card
                    width: parent.width
                    height: rowColumn.height
                    radius: currentSetupPage.modern ? 16 : 0
                    color: currentSetupPage.modern ? window.ui.surface : "transparent"

                    Column {
                        id: rowColumn
                        width: parent.width

                        Repeater {
                            // A number, not the rows: a changed state then updates the row in place, and the
                            // screen reader keeps its focus on it
                            model: sectionItem.rows.length
                            delegate: Item {
                                id: rowItem
                                readonly property var row: sectionItem.rows[index] || ({})
                                readonly property bool clickable: !!row.key
                                readonly property string details: currentSetupPage.joined([row.name, row.mark, row.state], " · ")
                                readonly property bool previous: row.level === "old"
                                readonly property bool dotShown: !!row.state && row.level !== "wait" && !previous

                                function open() {
                                    if (clickable)
                                        window.openSetting(row.key)
                                }

                                width: rowColumn.width
                                // Material 3 list item: one line at least 56, two lines 72; a bigger text grows the
                                // row, 8 above and below
                                height: Math.max(currentSetupPage.modern ? (details ? 72 : 56) : (details ? 56 : 48),
                                                 texts.height + 16)

                                Rectangle {
                                    anchors.fill: parent
                                    radius: card.radius
                                    visible: rowArea.pressed && rowItem.clickable
                                    color: window.ui.alpha(currentSetupPage.textColor, 0.10)
                                }

                                Rectangle {
                                    visible: currentSetupPage.modern
                                    x: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 40
                                    height: 40
                                    radius: 20
                                    color: rowItem.previous ? window.ui.alpha(currentSetupPage.mutedColor, 0.12)
                                                            : window.ui.alpha(window.ui.accent, 0.18)
                                    UiIcon {
                                        anchors.centerIn: parent
                                        width: 22
                                        height: 22
                                        name: rowItem.row.icon || ""
                                        color: rowItem.previous ? currentSetupPage.mutedColor : window.ui.accent
                                    }
                                }

                                Column {
                                    id: texts
                                    x: currentSetupPage.modern ? 72 : 6
                                    width: parent.width - x - 56
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 2

                                    Label {
                                        width: parent.width
                                        text: rowItem.row.role || ""
                                        textFormat: Text.PlainText
                                        color: rowItem.previous ? currentSetupPage.mutedColor : currentSetupPage.textColor
                                        font.pixelSize: currentSetupPage.modern ? window.ui.fontBody : window.ui.fontBase
                                        font.weight: currentSetupPage.modern ? Font.Medium : Font.Normal
                                        wrapMode: Text.Wrap
                                        Accessible.ignored: true
                                    }

                                    Item {
                                        visible: rowItem.details !== ""
                                        width: parent.width
                                        height: detailsText.height

                                        // Green: connected, orange: not connected, an empty circle: not known
                                        Rectangle {
                                            id: dot
                                            visible: rowItem.dotShown
                                            width: Math.round(detailsText.font.pixelSize * 0.6)
                                            height: width
                                            radius: width / 2
                                            // in the middle of the first line
                                            y: Math.round((detailsText.contentHeight / Math.max(1, detailsText.lineCount) - height) / 2)
                                            color: rowItem.row.level === "ok" ? window.ui.ok
                                                 : rowItem.row.level === "bad" ? window.ui.warning : "transparent"
                                            border.width: rowItem.row.level === "unknown" ? 1.5 : 0
                                            border.color: currentSetupPage.mutedColor
                                        }

                                        Label {
                                            id: detailsText
                                            x: rowItem.dotShown ? dot.width + 6 : 0
                                            width: parent.width - x
                                            text: rowItem.details
                                            textFormat: Text.PlainText
                                            color: rowItem.row.level === "bad" ? window.ui.warning : currentSetupPage.mutedColor
                                            font.pixelSize: currentSetupPage.modern ? window.ui.fontCaption : window.ui.fontPx(11)
                                            wrapMode: Text.Wrap
                                            Accessible.ignored: true
                                        }
                                    }
                                }

                                UiIcon {
                                    visible: rowItem.clickable
                                    anchors.right: parent.right
                                    anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 24
                                    height: 24
                                    name: "chevron_right"
                                    color: currentSetupPage.mutedColor
                                }

                                MouseArea {
                                    id: rowArea
                                    anchors.fill: parent
                                    onClicked: rowItem.open()
                                    Accessible.role: rowItem.clickable ? Accessible.Button : Accessible.StaticText
                                    Accessible.name: currentSetupPage.joined([rowItem.row.role, rowItem.row.name, rowItem.row.mark, rowItem.row.state], ", ")
                                    Accessible.focusable: !window.modalOpen
                                    Accessible.ignored: window.modalOpen
                                    Accessible.onPressAction: rowItem.open()
                                }

                                // Above rowArea; its icon stands where the arrow of the other rows is
                                MouseArea {
                                    id: removeArea
                                    function ask() {
                                        removeDialog.deviceId = rowItem.row.id
                                        removeDialog.deviceName = currentSetupPage.joined([rowItem.row.name, rowItem.row.mark], " · ")
                                        removeDialog.open()
                                    }
                                    visible: rowItem.previous
                                    anchors.right: parent.right
                                    anchors.rightMargin: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 48
                                    height: 48
                                    onClicked: ask()
                                    Accessible.role: Accessible.Button
                                    //: %1: the name of a device
                                    Accessible.name: qsTr("Remove %1 from the list").arg(currentSetupPage.joined([rowItem.row.name, rowItem.row.mark], ", "))
                                    Accessible.focusable: !window.modalOpen
                                    Accessible.ignored: window.modalOpen
                                    Accessible.onPressAction: ask()

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 24
                                        visible: removeArea.pressed
                                        color: window.ui.alpha(currentSetupPage.textColor, 0.10)
                                    }
                                    UiIcon {
                                        anchors.centerIn: parent
                                        width: 24
                                        height: 24
                                        name: "delete"
                                        color: currentSetupPage.mutedColor
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
