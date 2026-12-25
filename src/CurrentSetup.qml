import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.0

// What QZ uses now: the trainer, the sensors, the virtual device and the connections. Read only; a tap on a row
// opens its setting. The rows come from CurrentSetup::rows() (currentsetup.cpp).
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

    StackView.onActivating: {
        // left visible by the settings page a row opened
        toolButtonLoadSettings.visible = false
        toolButtonSaveSettings.visible = false
        rootItem.setCurrentSetupShown(true)
    }
    StackView.onDeactivating: rootItem.setCurrentSetupShown(false)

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
                                readonly property string details: currentSetupPage.joined([row.name, row.state], " · ")
                                readonly property bool dotShown: !!row.state && row.level !== "wait"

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
                                    color: window.ui.alpha(window.ui.accent, 0.18)
                                    UiIcon {
                                        anchors.centerIn: parent
                                        width: 22
                                        height: 22
                                        name: rowItem.row.icon || ""
                                        color: window.ui.accent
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
                                        color: currentSetupPage.textColor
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
                                    Accessible.name: currentSetupPage.joined([rowItem.row.role, rowItem.row.name, rowItem.row.state], ", ")
                                    Accessible.onPressAction: rowItem.open()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
