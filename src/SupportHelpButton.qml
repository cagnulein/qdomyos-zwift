import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.12
import QtGraphicalEffects 1.12

// Only appears on the Home page if a device is missing or no activity metrics
// have arrived. Never blocks or changes the training state.
Item {
    id: support
    width: 56
    height: 56

    property bool activeOnHome: false
    property int missingSeconds: 0
    property int idleSeconds: 0
    property bool showHint: false
    property string reason: ""
    // The button is on the screen: the modern home grid keeps room for it under the last row
    readonly property bool shown: activeOnHome && showHint && !covered
    // The console type bar with its own Help is over the button
    property bool covered: false
    // Modern look: the button, the window and its controls in the theme colours; the classic
    // look stays the Material one of the upstream
    readonly property bool modern: window.ui.modern

    function openReport() {
        supportDialog.open()
    }

    onActiveOnHomeChanged: {
        if (!activeOnHome) {
            missingSeconds = 0
            idleSeconds = 0
            showHint = false
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: support.activeOnHome
        onTriggered: {
            if (!rootItem.supportDeviceConnected()) {
                support.missingSeconds++
                support.idleSeconds = 0
                support.showHint = support.missingSeconds >= 5
                support.reason = qsTr("No device connected")
            } else if (rootItem.supportMetricsActive()) {
                support.missingSeconds = 0
                support.idleSeconds = 0
                support.showHint = false
                support.reason = ""
            } else {
                support.missingSeconds = 0
                support.idleSeconds++
                support.showHint = support.idleSeconds >= 10
                support.reason = qsTr("Speed and power at zero")
            }
        }
    }

    RoundButton {
        id: helpButton
        anchors.fill: parent
        visible: !support.modern && support.shown
        text: "?"
        font.pixelSize: 24
        font.bold: true
        onClicked: supportDialog.open()
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Contact QZ support")
        Accessible.description: qsTr("Ask a question or prepare a support email with diagnostics")
    }

    // Modern look: the small floating action button of Material 3 - 40 dp, corners 12, an accent
    // tinted container with the icon in the accent and a shadow, as it floats over the tiles -
    // in the 56 dp the finger can hit
    AbstractButton {
        id: modernHelpButton
        anchors.fill: parent
        visible: support.modern && support.shown
        onClicked: supportDialog.open()
        background: Rectangle {
            anchors.centerIn: parent
            width: 40
            height: 40
            radius: 12
            color: Qt.tint(window.ui.surface, window.ui.alpha(window.ui.accent,
                                                             modernHelpButton.down ? 0.28 : 0.16))
            layer.enabled: modernHelpButton.visible
            layer.effect: DropShadow {
                transparentBorder: true
                horizontalOffset: 0
                verticalOffset: 2
                radius: 8
                samples: 17
                color: Qt.rgba(0, 0, 0, window.ui.dark ? 0.5 : 0.25)
            }
        }
        contentItem: Item {
            UiIcon {
                anchors.centerIn: parent
                width: 24
                height: 24
                name: "help"
                color: window.ui.accent
            }
        }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Contact QZ support")
        Accessible.description: qsTr("Ask a question or prepare a support email with diagnostics")
        Accessible.focusable: true
        Accessible.onPressAction: supportDialog.open()
    }

    Dialog {
        id: supportDialog
        parent: Overlay.overlay
        title: qsTr("Contact QZ support")
        modal: true
        focus: true
        // Do not dismiss the report accidentally by tapping beside it.
        closePolicy: Popup.CloseOnEscape
        // Opened from the home page: the chart under the tiles (a WebView) would be drawn over it
        property bool aiAvailable: Qt.platform.os !== "android"
        property bool checkingAI: false
        onAboutToShow: {
            window.popupOverNativeViewsShown(supportDialog)
            if (Qt.platform.os === "android") {
                aiAvailable = false
                if (!checkingAI && window.rootReady) {
                    checkingAI = true
                    rootItem.checkSupportAIAvailability()
                }
            }
        }
        Connections {
            target: window.rootReady ? rootItem : null
            function onSupportAIAvailability(available) {
                if (Qt.platform.os === "android") {
                    supportDialog.checkingAI = false
                    supportDialog.aiAvailable = available
                }
            }
        }
        onAboutToHide: window.popupOverNativeViewsHidden(supportDialog)
        Component.onDestruction: window.popupOverNativeViewsHidden(supportDialog)
        padding: 0
        margins: 0

        readonly property bool mobile: Qt.platform.os === "ios" || Qt.platform.os === "android"
        // Modern look on a computer, where the window does not fill the screen: a card as
        // UiMessageDialog - corners 28, 24 on every side, as tall as its content
        readonly property bool card: support.modern && !mobile
        // The Material Dialog sets topPadding by itself (20 in Qt 5.15, 16 in Qt 6.8), and
        // "padding: 0" does not change it
        topPadding: card ? 0 : 20
        // Modern look: the page darkens, as under the other windows; Material lays a light veil over
        // it in the dark theme. Classic: the overlay of the Material Dialog as is
        Overlay.modal: Rectangle {
            color: support.modern ? window.ui.scrim : supportDialog.Material.backgroundDimColor
            Behavior on opacity { NumberAnimation { duration: 150 } }
        }
        // Qt reports the software keyboard in window coordinates. On Android
        // adjustResize may already have reduced the overlay: clamp to its height.
        readonly property real visibleBottom: {
            var available = parent ? parent.height : 0
            if (!mobile || !Qt.inputMethod.visible)
                return available
            var keyboard = Qt.inputMethod.keyboardRectangle
            if (keyboard.height <= 0)
                return available
            var top = keyboard.y > 0 ? keyboard.y : available - keyboard.height
            return Math.max(0, Math.min(available, top))
        }

        x: mobile ? 0 : Math.round((parent.width - width) / 2)
        y: mobile ? 0 : Math.round((parent.height - height) / 2)
        width: mobile ? parent.width : Math.min(parent.width - (card ? 48 : 24), 480)
        // Full screen before typing; the fixed footer moves above the keyboard
        // while the body becomes scrollable on compact phones and in landscape.
        height: mobile ? visibleBottom
              : card ? Math.min(parent.height - 48, Math.ceil(implicitHeight)) : Math.min(parent.height - 24, 560)

        background: UiFrame {
            radius: supportDialog.card ? 28 : 0
            fill: supportDialog.card ? window.ui.surfaceHigh
                : support.modern ? window.ui.bg
                                 : (Material.theme === Material.Dark ? "#303030" : "#fafafa")
            stroke: window.ui.outline
            strokeWidth: supportDialog.card && !window.ui.dark ? 1 : 0
        }

        header: Item {
            id: dialogHeader
            // Card: 24 above the title and 12 below it
            implicitHeight: supportDialog.card ? 24 + dialogTitle.implicitHeight + 12 : 62 + window.getTopPadding()
            readonly property real centerOffset: supportDialog.card ? (24 - 12) / 2 : window.getTopPadding() / 2
            // Modern look: no lines, the page colour runs from the title to the buttons
            Rectangle {
                visible: !support.modern
                height: 1
                anchors.bottom: parent.bottom
                width: parent.width
                color: Material.theme === Material.Dark ? "#555555" : "#dddddd"
            }
            Label {
                id: dialogTitle
                text: qsTr("QZ Support")
                // Card: a long translation at a large text size wraps instead of running under the
                // buttons on the right
                width: supportDialog.card
                       ? Math.min(implicitWidth, parent.width - 24 - closeDialogButton.width - 12
                                                 - (doneTypingButton.visible ? doneTypingButton.width : 0))
                       : implicitWidth
                wrapMode: supportDialog.card ? Text.Wrap : Text.NoWrap
                font.pixelSize: supportDialog.card ? window.ui.fontTitle
                              : support.modern ? window.ui.fontHeadline : 20
                font.weight: support.modern ? Font.DemiBold : Font.Bold
                color: support.modern ? window.ui.textMain : Material.foreground
                anchors.left: parent.left
                anchors.leftMargin: (supportDialog.card ? 24 : 16) + window.getLeftPadding()
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: dialogHeader.centerOffset
            }
            // Even when an input method cannot report its keyboard rectangle,
            // this stays above the keyboard and lets the rider dismiss it.
            ToolButton {
                id: doneTypingButton
                text: qsTr("Done")
                // Card: a computer, whose own keyboard has nothing to hide
                visible: Qt.inputMethod.visible || !supportDialog.card && issueDescription.activeFocus
                anchors.right: closeDialogButton.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: dialogHeader.centerOffset
                Accessible.name: qsTr("Hide keyboard")
                onClicked: {
                    forceActiveFocus()
                    Qt.inputMethod.hide()
                }
            }
            ToolButton {
                id: closeDialogButton
                // Modern look: the close icon of the icon font, as the other icons there; the system
                // font of an older Android may have no U+2715 (the Android emulator of CI draws a box)
                text: support.modern ? "" : "\u2715"
                UiIcon {
                    visible: support.modern
                    anchors.centerIn: parent
                    width: 24
                    height: 24
                    name: "close"
                    color: window.ui.textMain
                }
                anchors.right: parent.right
                // Card: the icon, 24 in the button of 48, ends 24 from the edge
                anchors.rightMargin: (supportDialog.card ? 12 : 8) + window.getRightPadding()
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: dialogHeader.centerOffset
                Accessible.name: qsTr("Close support request")
                onClicked: {
                    Qt.inputMethod.hide()
                    supportDialog.close()
                }
            }
        }

        contentItem: Flickable {
            id: reportScroll
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: reportForm.implicitHeight + (supportDialog.card ? 0 : 32)
            // The height of the card
            implicitHeight: contentHeight
            flickableDirection: Flickable.VerticalFlick
            interactive: contentHeight > height
            // Modern look: a thin bar while the form moves, at the right edge of the dialog in its
            // margin, left of a navigation bar in landscape (the form keeps clear of it). Qt places
            // the bar only when its parent is the flickable, so x, y and height are set here.
            // Classic look: no bar, as before
            ScrollIndicator.vertical: ScrollIndicator {
                visible: support.modern
                parent: reportScroll.parent
                x: mirrored ? reportScroll.x + window.getLeftPadding()
                            : reportScroll.x + reportScroll.width - window.getRightPadding() - width
                y: reportScroll.y
                height: reportScroll.height
            }

            Column {
                id: reportForm
                readonly property int side: supportDialog.card ? 24 : 16
                x: side + window.getLeftPadding()
                y: supportDialog.card ? 0 : 16
                width: Math.max(0, reportScroll.width - 2 * side - window.getLeftPadding() - window.getRightPadding())
                spacing: supportDialog.card ? 8 : 14

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    // Card: the body text of UiMessageDialog, 16 above the field
                    font: supportDialog.card ? window.ui.fontOf(supportDialog.font, window.ui.fontBody) : supportDialog.font
                    lineHeight: supportDialog.card ? 1.15 : 1
                    bottomPadding: supportDialog.card ? 8 : 0
                    color: supportDialog.card ? window.ui.textMuted
                         : support.modern ? window.ui.textMain : Material.foreground
                    text: supportDialog.aiAvailable
                        ? qsTr("Ask the QZ guides using your current setup on this device, or choose Open email to contact support with your question and device information.")
                        : qsTr("Tell us what is not working. QZ will add your device and app information.")
                }

                TextArea {
                    id: issueDescription
                    width: parent.width
                    height: 150
                    placeholderText: supportDialog.aiAvailable ? qsTr("Ask a question or describe the problem...")
                                                              : qsTr("Describe the problem...")
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    Accessible.name: qsTr("Describe the problem")

                    // Classic: the paddings, colours and underline of the Qt 5.15 Material
                    // TextArea as is (qtquickcontrols2 5.15, material/TextArea.qml). Modern: a
                    // filled field with rounded corners like UiTextField, the accent ring shows
                    // the focus. leftPadding/rightPadding unset are the padding of the control
                    topPadding: support.modern ? 12 : 8
                    bottomPadding: support.modern ? 12 : 16
                    leftPadding: support.modern ? 14 : padding
                    rightPadding: support.modern ? 14 : padding
                    color: support.modern ? window.ui.textMain
                                          : (enabled ? Material.foreground : Material.hintTextColor)
                    placeholderTextColor: support.modern ? window.ui.textMuted : Material.hintTextColor
                    background: Item {
                        implicitWidth: 120
                        Rectangle {
                            visible: !support.modern
                            y: parent.height - height - issueDescription.bottomPadding / 2
                            width: parent.width
                            height: issueDescription.activeFocus ? 2 : 1
                            color: issueDescription.activeFocus ? issueDescription.Material.accentColor
                                                                : issueDescription.Material.hintTextColor
                        }
                        UiFrame {
                            visible: support.modern
                            anchors.fill: parent
                            radius: 12
                            fill: window.ui.surfaceHighest
                            stroke: window.ui.accent
                            strokeWidth: issueDescription.activeFocus ? 2 : 0
                        }
                    }
                }

                UiButton {
                    id: askButton
                    visible: supportDialog.aiAvailable
                    width: parent.width
                    cardSurface: supportDialog.card
                    property bool busy: false
                    property bool refreshing: false
                    property string asked: ""
                    property string answer: ""
                    property string source: ""
                    property string path: ""
                    property string title: ""
                    property string passage: ""
                    property string notice: ""
                    readonly property bool current: supportDialog.aiAvailable && asked.length > 0 && asked === issueDescription.text.trim()
                    enabled: !busy && !refreshing && issueDescription.text.trim().length > 0
                    text: busy ? qsTr("Looking up guides...") : qsTr("Ask a question")
                    onClicked: {
                        Qt.inputMethod.hide()
                        busy = true
                        notice = ""
                        asked = issueDescription.text.trim()
                        rootItem.askSupport(asked)
                    }
                    Connections {
                        target: window.rootReady ? rootItem : null
                        function onSupportAnswer(question, answer, title, source, path, passage) {
                            if (!askButton.busy || askButton.asked !== question)
                                return
                            askButton.busy = false
                            askButton.answer = answer
                            askButton.source = source
                            askButton.title = title
                            askButton.path = path
                            askButton.passage = passage
                        }
                        function onSupportGuideUpdated(success) {
                            if (!askButton.refreshing)
                                return
                            askButton.refreshing = false
                            askButton.notice = success ? qsTr("Guide updated. Ask again for the latest answer.")
                                                       : qsTr("Update unavailable. Your saved guide is still available.")
                        }
                    }
                }
                Label {
                    width: parent.width
                    visible: askButton.current && !askButton.busy
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: support.modern ? window.ui.textMain : Material.foreground
                    text: !askButton.source ? qsTr("I couldn't find a reliable answer. Choose Open email to send your question to Roberto Viola for review.")
                          : (askButton.answer ? qsTr("On-device AI suggestion:") + "\n" + askButton.answer + "\n\n"
                                              : qsTr("From the QZ guide:") + "\n")
                            + askButton.title + "\n" + askButton.passage
                }
                UiButton {
                    visible: askButton.current && !askButton.busy && askButton.source.length > 0
                    width: parent.width
                    cardSurface: supportDialog.card
                    text: qsTr("View source on GitHub")
                    onClicked: Qt.openUrlExternally(askButton.source)
                }
                UiButton {
                    visible: askButton.current && !askButton.busy && askButton.source.length > 0
                    width: parent.width
                    cardSurface: supportDialog.card
                    enabled: !askButton.refreshing
                    text: askButton.refreshing ? qsTr("Updating...") : qsTr("Update guide from GitHub")
                    onClicked: {
                        askButton.refreshing = true
                        rootItem.refreshSupportGuide(askButton.path, askButton.title)
                    }
                }
                Label {
                    visible: askButton.current && askButton.notice.length > 0
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: askButton.notice
                }

                CheckBox {
                    id: includeDebugLog
                    visible: !support.modern
                    width: parent.width
                    text: qsTr("Attach debug log if available")
                    // the debug log QZ writes by itself for a new user is there to be sent
                    checked: window.rootReady && rootItem.firstSetupLogActive()
                    Accessible.name: text
                }

                // Modern look: the switch of the settings pages instead of the square box; the
                // title wraps on as many lines as it takes
                IndicatorOnlySwitch {
                    id: includeDebugLogSwitch
                    visible: support.modern
                    width: parent.width
                    leftPadding: 0
                    rightPadding: 0
                    text: qsTr("Attach debug log if available")
                    checked: window.rootReady && rootItem.firstSetupLogActive()
                    Accessible.name: text
                    // Qt 5.15: the double tap of the screen reader sends no clicked() to a SwitchDelegate
                    Accessible.onPressAction: toggle()
                    // The whole row toggles, as the check box of the classic look did with its text;
                    // IndicatorOnlySwitch alone takes only a tap on the switch (settings pages)
                    MouseArea {
                        anchors.fill: parent
                        onClicked: includeDebugLogSwitch.toggle()
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    font.pixelSize: support.modern ? window.ui.fontCaption : 12
                    opacity: support.modern ? 1 : 0.8
                    color: support.modern ? window.ui.textMuted : Material.foreground
                    text: qsTr("You can review or edit the email before sending it. Nothing is sent automatically.")
                }
            }
        }

        // This is deliberately a real Dialog footer, not another child of the
        // Flickable: Cancel and Open email must remain visible while typing.
        footer: Item {
            // Modern look: taller with the buttons at a large text size, so they stay below the line
            // of the form. Card: 24 above and below the visible part of the buttons (inset 6)
            implicitHeight: (supportDialog.card ? footerButtons.height + 36
                             : support.modern ? Math.max(64, footerButtons.height + 16) : 64)
                            + (Qt.inputMethod.visible ? 0 : window.getBottomPadding())
            Rectangle {
                visible: !support.modern
                width: parent.width
                height: 1
                anchors.top: parent.top
                color: Material.theme === Material.Dark ? "#555555" : "#dddddd"
            }
            Item {
                id: footerButtons
                width: stacked ? fullWidth : cancelButton.width + spacing + sendButton.width
                height: stacked ? sendButton.height + spacing + cancelButton.height
                                : Math.max(cancelButton.height, sendButton.height)
                anchors.right: parent.right
                anchors.rightMargin: reportForm.side + window.getRightPadding()
                anchors.bottom: parent.bottom
                anchors.bottomMargin: (supportDialog.card ? 18 : 8) + (Qt.inputMethod.visible ? 0 : window.getBottomPadding())
                readonly property int spacing: 8
                readonly property real fullWidth: parent.width - 2 * reportForm.side - window.getLeftPadding()
                                                  - window.getRightPadding()
                // Card: labels that do not fit side by side (a long translation at a large text size)
                // go one under the other, Open email on top, as in UiMessageDialog
                readonly property bool stacked: supportDialog.card
                    && cancelButton.implicitWidth + spacing + sendButton.implicitWidth > fullWidth
                // Modern look on a phone: the two buttons share the width, easy to reach with the thumb;
                // classic and the card: as wide as their labels, at the right
                function buttonWidth(button) {
                    return supportDialog.card ? Math.min(button.implicitWidth, fullWidth)
                         : support.modern ? (fullWidth - spacing) / 2 : button.implicitWidth
                }
                UiButton {
                    id: cancelButton
                    x: footerButtons.stacked ? footerButtons.width - width : 0
                    y: footerButtons.stacked ? sendButton.height + footerButtons.spacing : 0
                    width: footerButtons.buttonWidth(this)
                    cardSurface: supportDialog.card
                    text: qsTr("Cancel")
                    onClicked: {
                        Qt.inputMethod.hide()
                        supportDialog.close()
                    }
                }
                UiButton {
                    id: sendButton
                    x: footerButtons.width - width
                    width: footerButtons.buttonWidth(this)
                    // Modern look: the action of the window, in the accent
                    highlighted: support.modern
                    text: qsTr("Open email")
                    onClicked: {
                        // Close the software keyboard before opening the native
                        // iOS mail composer / Android share chooser.
                        Qt.inputMethod.hide()
                        var attachLog = support.modern ? includeDebugLogSwitch.checked : includeDebugLog.checked
                        if (rootItem.composeSupportEmail(issueDescription.text, support.reason,
                                                         attachLog)) {
                            supportDialog.close()
                        }
                    }
                }
            }
        }
    }
}
