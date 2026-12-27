import QtQuick 2.12
// Binding.restoreMode below: the classic look keeps the inherited font and colour
import QtQml 2.15
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.12

// An iConsole console (TOORX, I-CONSOLE+, ICONSOLE+) that QZ connected as a treadmill says in its answer to the first
// command that it is a bike or an elliptical (homeform::consoleTypeHint, trxappgateusbtreadmill::consoleTypeHint), or
// a Matrix console connected as an FTMS treadmill sends only bike data (horizontreadmill::sendsOnlyBikeData).
// QZ changes nothing by itself: the working setting differs from console to console, so the bar asks and opens the
// settings at the switch to try first. The look is the one of the heart rate sensor bar (HeartRateSuggestion.qml):
// the choice in its own row from the left, "Not now" and "Don't ask again" in the next one on the right.
UiFrame {
    id: bar

    // the heart rate sensor bar, when both show: this one stands above it
    property Item above: null

    readonly property var hint: window.rootReady ? rootItem.consoleTypeHint : ({})
    // trxappgateusbtreadmill::ConsoleTypeHint: 1 a bike or an elliptical (meter 01), 2 a bike (meter C8);
    // 3 a Matrix console with only Indoor Bike Data (horizontreadmill::BikeDataConsoleTypeHint)
    // 4 nothing connected and an FTMS machine nearby QZ doesn't know, 5 connected but no data comes, 6 the type
    // chosen on 4 or 5 works (homeform::FtmsHint)
    readonly property int kind: hint && hint.hint ? hint.hint : 0
    readonly property bool asksType: kind === 4 || kind === 5
    // Help on 4 and 5: the support email of the "?" button, which is hidden meanwhile (main.qml)
    signal helpClicked()
    readonly property string deviceName: hint && hint.name ? hint.name : ""
    // Toorx FTMS Bike doesn't connect I-CONSOLE+ consoles
    readonly property bool ftms: hint && hint.ftms === true

    // not under the questions a driver asks about the same machine (main.qml), and not over the chart options while
    // the tiles are edited (ChartTilePanel, at the bottom of the home page too)
    readonly property bool atHome: !window.rootReady ||
                                   (stackView.depth === 1 && !window.lockTiles && !popupFitshowBikeQuestion.visible &&
                                    !popupFitshowRowerQuestion.visible && !popupRestartAppDetected.visible)
    onAtHomeChanged: if (window.rootReady) rootItem.ftmsHintHomeShown(atHome)

    // 4 comes while the wizard of the first start is open: its buttons are at the bottom too
    visible: kind > 0 && (kind < 4 || atHome)
    z: 1000
    anchors.left: parent.left
    anchors.right: parent.right
    anchors.bottom: parent.bottom
    anchors.leftMargin: window.getLeftPadding() + (window.ui.modern ? 16 : 10)
    anchors.rightMargin: window.getRightPadding() + (window.ui.modern ? 16 : 10)
    anchors.bottomMargin: window.getBottomPadding() + (window.ui.modern ? 16 : 10) +
                          (above && above.visible ? above.height + 8 : 0)
    height: content.implicitHeight + content.anchors.topMargin + content.anchors.bottomMargin
    radius: window.ui.modern ? 14 : 8
    fill: window.ui.modern ? window.ui.textMain : Material.background
    stroke: window.ui.modern ? window.ui.outline : Material.accent
    strokeWidth: window.ui.modern ? 0 : 1

    function chooseType(key) {
        rootItem.ftmsHintChoose()
        window.openSetting(key)
    }

    function openSetting(key) {
        rootItem.consoleTypeHintDismiss(false)
        window.openSetting(key)
    }

    // the bar takes the taps, not the tiles under it
    MouseArea {
        anchors.fill: parent
        Accessible.ignored: true
    }

    Column {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        anchors.leftMargin: window.ui.modern ? 20 : 12
        anchors.rightMargin: window.ui.modern ? 20 : 12
        anchors.topMargin: window.ui.modern ? 14 : 12
        anchors.bottomMargin: window.ui.modern ? 14 : 12
        spacing: 8

        Label {
            // the bar stays under the side menu and a question: like the page, it leaves the accessibility tree then
            Accessible.ignored: window.modalOpen
            width: parent.width
            text: bar.kind === 4
                  ? qsTr("QZ found %1 but doesn't know it. What is it?").arg(bar.deviceName)
                  : bar.kind === 5
                  ? qsTr("%1 is connected but sends no data. If you are already exercising, what is it?").arg(bar.deviceName)
                  : bar.kind === 6
                  ? qsTr("%1 works with QZ now. Send the debug log, so that QZ connects it by itself for everyone?").arg(bar.deviceName)
                  : bar.kind === 1
                  ? qsTr("%1 says it is a bike or an elliptical, not a treadmill. Which one is it?").arg(bar.deviceName)
                  : bar.kind === 3
                    ? qsTr("%1 sends bike data, not treadmill data. If it is a bike, choose it in FTMS Bike.").arg(bar.deviceName)
                    : qsTr("%1 says it is a bike, not a treadmill.").arg(bar.deviceName)
            color: window.ui.modern ? window.ui.bg : window.ui.ink(Material.foreground)
            font.weight: window.ui.modern ? Font.Normal : Font.Bold
            Binding on font.pixelSize { when: window.ui.modern; value: window.ui.fontLabel; restoreMode: Binding.RestoreBindingOrValue }
            wrapMode: Text.WordWrap
        }

        // what to try next if the first switch gives no data
        Label {
            Accessible.ignored: window.modalOpen
            width: parent.width
            visible: text.length > 0
            text: bar.asksType ? qsTr("Your choice opens the setting to turn on. QZ changes nothing by itself.")
                               : bar.kind === 6 ? qsTr("You see the email before it is sent.")
                               : bar.kind === 1 ? (bar.ftms ? qsTr("No data with Bike? Then try Toorx FTMS Bike.") : "")
                                 : bar.kind === 3 ? ""
                                 : (bar.ftms ? qsTr("Try JLL IC400 Bike, then Toorx FTMS Bike.")
                                             : qsTr("Try JLL IC400 Bike."))
            color: window.ui.modern ? window.ui.bg : window.ui.ink(Material.foreground)
            Binding on font.pixelSize { when: window.ui.modern; value: window.ui.fontLabel; restoreMode: Binding.RestoreBindingOrValue }
            wrapMode: Text.WordWrap
        }

        // the choice: each opens the settings at the switch to try first
        Flow {
            width: parent.width
            spacing: 8

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.kind === 1 || bar.asksType
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Bike")
                onClicked: bar.asksType ? bar.chooseType("ftms_bike") : bar.openSetting("toorx_bike")
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.asksType
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Treadmill")
                onClicked: bar.chooseType("ftms_treadmill")
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.asksType
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Rower")
                onClicked: bar.chooseType("ftms_rower")
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.kind === 1 || bar.asksType
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Elliptical")
                onClicked: bar.asksType ? bar.chooseType("ftms_elliptical") : bar.openSetting("iconsole_elliptical")
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.kind === 6
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Send log")
                onClicked: {
                    if (rootItem.composeMachineWorksEmail())
                        rootItem.consoleTypeHintDismiss(true)
                }
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.kind === 2
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Open settings")
                onClicked: bar.openSetting("jll_IC400_bike")
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.kind === 3
                highlighted: window.ui.modern
                inverse: true
                text: qsTr("Open settings")
                onClicked: bar.openSetting("ftms_bike")
            }
        }

        Flow {
            width: parent.width
            spacing: 8
            layoutDirection: Qt.RightToLeft

            UiButton {
                Accessible.ignored: window.modalOpen
                inverse: true
                text: qsTr("Not now")
                onClicked: rootItem.consoleTypeHintDismiss(false)
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                inverse: true
                text: qsTr("Don't ask again")
                onClicked: rootItem.consoleTypeHintDismiss(true)
            }

            UiButton {
                Accessible.ignored: window.modalOpen
                visible: bar.asksType
                inverse: true
                outlined: true
                text: qsTr("Help")
                onClicked: bar.helpClicked()
            }
        }
    }
}
