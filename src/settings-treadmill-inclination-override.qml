import QtQuick 2.7
import QtQml 2.15
import QtQuick.Layouts 1.3
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0

ScrollView {
    // Modern look: the rows Body Large, as on the settings page
    font: window.ui.modern ? window.ui.rowFont : window.font
    // Buttons and lists of this page take Label Large (window.ui.onTypeScalePage)
    readonly property bool typeScalePage: true
    contentWidth: -1
    // Modern look: the page margin of Material 3, 16
    leftPadding: window.ui.modern ? Math.max(16, window.contentSideMargin) : window.contentSideMargin
    rightPadding: window.ui.modern ? Math.max(16, window.contentSideMargin) : window.contentSideMargin
    focus: true
    anchors.fill: parent
    //anchors.bottom: footerSettings.top
    //anchors.bottomMargin: footerSettings.height + 10
    id: settingsInclinationPane

    // The Settings object of settings.qml, given by the page that opens this one: one object
    // for all the settings pages, so a page no longer writes back an old copy of what another
    // page changed
    property var settings


    ColumnLayout {
        id: column1
        spacing: 0
        // Modern look: no bottom anchor - the height comes from the column itself, and the
        // ScrollView takes its content height from it (anchored to fill, the column looped on it)
        anchors.fill: window.ui.modern ? undefined : parent
        anchors.left: window.ui.modern ? parent.left : undefined
        anchors.right: window.ui.modern ? parent.right : undefined
        anchors.top: window.ui.modern ? parent.top : undefined
        // Modern look: a thin frame around every setting, as in the settings sections; the
        // column moves in by the width of the frame padding, the page clips at its edge
        anchors.leftMargin: window.ui.modern ? 16 : 0 // framePadH of UiSettingFrames
        anchors.rightMargin: window.ui.modern ? 16 : 0 // framePadH of UiSettingFrames

        UiSettingFrames {
            content: column1
            exclude: [ttsLabel]
            Layout.preferredHeight: 0
        }

        Label {
            Layout.preferredWidth: parent.width
            id: ttsLabel
            //: Section title: table that replaces each incline value the treadmill receives with a user-defined value. Avoid the technical word "override".
            text: qsTr("Treadmill Inclination Overrides")
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            verticalAlignment: Text.AlignVCenter
            // Modern look: a page title like the TTS page instead of the red caption
            color: window.ui.ink(Material.color(Material.Red))
            // the classic look keeps the size it inherits
            Binding on font.pixelSize { when: window.ui.modern; value: window.ui.fontHeadline; restoreMode: Binding.RestoreBindingOrValue }
            font.weight: window.ui.modern ? Font.DemiBold : Font.Normal
            topPadding: window.ui.modern ? 12 : 0
            bottomPadding: window.ui.modern ? 8 : 0
        }

        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Inclination Override Gain:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverrideGainTextField
                Accessible.name: qsTr("Inclination Override Gain:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_ovveride_gain
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_ovveride_gain = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverrideGainTextField.valid && treadmillOverrideGainTextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_ovveride_gain = treadmillOverrideGainTextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }

        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Inclination Override Offset:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverrideOffsetTextField
                Accessible.name: qsTr("Inclination Override Offset:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_ovveride_offset
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_ovveride_offset = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverrideOffsetTextField.valid && treadmillOverrideOffsetTextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_ovveride_offset = treadmillOverrideOffsetTextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }

        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride0TextField
                Accessible.name: qsTr("Override 0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_0
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_0 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride0TextField.valid && treadmillOverride0TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_0 = treadmillOverride0TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("0.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand0
                Accessible.name: qsTr("Device Command %1%:").arg("0.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_0
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_0 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand0.valid && deviceCommand0.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_0 = deviceCommand0.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 0.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride05TextField
                Accessible.name: qsTr("Override 0.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_05
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_05 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride05TextField.valid && treadmillOverride05TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_05 = treadmillOverride05TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("0.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand05
                Accessible.name: qsTr("Device Command %1%:").arg("0.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_05
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_05 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand05.valid && deviceCommand05.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_05 = deviceCommand05.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 1.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride10TextField
                Accessible.name: qsTr("Override 1.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_10
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_10 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride10TextField.valid && treadmillOverride10TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_10 = treadmillOverride10TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("1.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand10
                Accessible.name: qsTr("Device Command %1%:").arg("1.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_10
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_10 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand10.valid && deviceCommand10.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_10 = deviceCommand10.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 1.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride15TextField
                Accessible.name: qsTr("Override 1.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_15
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_15 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride15TextField.valid && treadmillOverride15TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_15 = treadmillOverride15TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("1.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand15
                Accessible.name: qsTr("Device Command %1%:").arg("1.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_15
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_15 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand15.valid && deviceCommand15.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_15 = deviceCommand15.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 2.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride20TextField
                Accessible.name: qsTr("Override 2.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_20
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_20 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride20TextField.valid && treadmillOverride20TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_20 = treadmillOverride20TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("2.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand20
                Accessible.name: qsTr("Device Command %1%:").arg("2.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_20
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_20 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand20.valid && deviceCommand20.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_20 = deviceCommand20.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 2.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride25TextField
                Accessible.name: qsTr("Override 2.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_25
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_25 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride25TextField.valid && treadmillOverride25TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_25 = treadmillOverride25TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("2.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand25
                Accessible.name: qsTr("Device Command %1%:").arg("2.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_25
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_25 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand25.valid && deviceCommand25.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_25 = deviceCommand25.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 3.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride30TextField
                Accessible.name: qsTr("Override 3.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_30
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_30 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride30TextField.valid && treadmillOverride30TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_30 = treadmillOverride30TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("3.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand30
                Accessible.name: qsTr("Device Command %1%:").arg("3.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_30
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_30 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand30.valid && deviceCommand30.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_30 = deviceCommand30.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 3.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride35TextField
                Accessible.name: qsTr("Override 3.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_35
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_35 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride35TextField.valid && treadmillOverride35TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_35 = treadmillOverride35TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("3.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand35
                Accessible.name: qsTr("Device Command %1%:").arg("3.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_35
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_35 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand35.valid && deviceCommand35.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_35 = deviceCommand35.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 4.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride40TextField
                Accessible.name: qsTr("Override 4.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_40
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_40 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride40TextField.valid && treadmillOverride40TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_40 = treadmillOverride40TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("4.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand40
                Accessible.name: qsTr("Device Command %1%:").arg("4.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_40
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_40 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand40.valid && deviceCommand40.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_40 = deviceCommand40.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 4.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride45TextField
                Accessible.name: qsTr("Override 4.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_45
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_45 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride45TextField.valid && treadmillOverride45TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_45 = treadmillOverride45TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("4.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand45
                Accessible.name: qsTr("Device Command %1%:").arg("4.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_45
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_45 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand45.valid && deviceCommand45.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_45 = deviceCommand45.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 5.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride50TextField
                Accessible.name: qsTr("Override 5.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_50
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_50 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride50TextField.valid && treadmillOverride50TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_50 = treadmillOverride50TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("5.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand50
                Accessible.name: qsTr("Device Command %1%:").arg("5.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_50
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_50 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand50.valid && deviceCommand50.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_50 = deviceCommand50.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 5.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride55TextField
                Accessible.name: qsTr("Override 5.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_55
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_55 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride55TextField.valid && treadmillOverride55TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_55 = treadmillOverride55TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("5.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand55
                Accessible.name: qsTr("Device Command %1%:").arg("5.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_55
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_55 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand55.valid && deviceCommand55.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_55 = deviceCommand55.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 6.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride60TextField
                Accessible.name: qsTr("Override 6.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_60
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_60 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride60TextField.valid && treadmillOverride60TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_60 = treadmillOverride60TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("6.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand60
                Accessible.name: qsTr("Device Command %1%:").arg("6.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_60
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_60 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand60.valid && deviceCommand60.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_60 = deviceCommand60.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 6.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride65TextField
                Accessible.name: qsTr("Override 6.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_65
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_65 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride65TextField.valid && treadmillOverride65TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_65 = treadmillOverride65TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("6.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand65
                Accessible.name: qsTr("Device Command %1%:").arg("6.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_65
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_65 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand65.valid && deviceCommand65.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_65 = deviceCommand65.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 7.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride70TextField
                Accessible.name: qsTr("Override 7.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_70
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_70 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride70TextField.valid && treadmillOverride70TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_70 = treadmillOverride70TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("7.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand70
                Accessible.name: qsTr("Device Command %1%:").arg("7.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_70
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_70 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand70.valid && deviceCommand70.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_70 = deviceCommand70.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 7.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride75TextField
                Accessible.name: qsTr("Override 7.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_75
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_75 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride75TextField.valid && treadmillOverride75TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_75 = treadmillOverride75TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("7.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand75
                Accessible.name: qsTr("Device Command %1%:").arg("7.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_75
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_75 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand75.valid && deviceCommand75.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_75 = deviceCommand75.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 8.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride80TextField
                Accessible.name: qsTr("Override 8.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_80
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_80 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride80TextField.valid && treadmillOverride80TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_80 = treadmillOverride80TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("8.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand80
                Accessible.name: qsTr("Device Command %1%:").arg("8.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_80
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_80 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand80.valid && deviceCommand80.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_80 = deviceCommand80.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 8.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride85TextField
                Accessible.name: qsTr("Override 8.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_85
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_85 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride85TextField.valid && treadmillOverride85TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_85 = treadmillOverride85TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("8.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand85
                Accessible.name: qsTr("Device Command %1%:").arg("8.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_85
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_85 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand85.valid && deviceCommand85.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_85 = deviceCommand85.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 9.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride90TextField
                Accessible.name: qsTr("Override 9.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_90
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_90 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride90TextField.valid && treadmillOverride90TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_90 = treadmillOverride90TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("9.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand90
                Accessible.name: qsTr("Device Command %1%:").arg("9.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_90
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_90 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand90.valid && deviceCommand90.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_90 = deviceCommand90.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 9.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride95TextField
                Accessible.name: qsTr("Override 9.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_95
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_95 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride95TextField.valid && treadmillOverride95TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_95 = treadmillOverride95TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("9.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand95
                Accessible.name: qsTr("Device Command %1%:").arg("9.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_95
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_95 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand95.valid && deviceCommand95.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_95 = deviceCommand95.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 10.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride100TextField
                Accessible.name: qsTr("Override 10.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_100
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_100 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride100TextField.valid && treadmillOverride100TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_100 = treadmillOverride100TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("10.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand100
                Accessible.name: qsTr("Device Command %1%:").arg("10.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_100
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_100 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand100.valid && deviceCommand100.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_100 = deviceCommand100.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 10.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride105TextField
                Accessible.name: qsTr("Override 10.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_105
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_105 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride105TextField.valid && treadmillOverride105TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_105 = treadmillOverride105TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("10.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand105
                Accessible.name: qsTr("Device Command %1%:").arg("10.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_105
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_105 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand105.valid && deviceCommand105.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_105 = deviceCommand105.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 11.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride110TextField
                Accessible.name: qsTr("Override 11.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_110
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_110 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride110TextField.valid && treadmillOverride110TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_110 = treadmillOverride110TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("11.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand110
                Accessible.name: qsTr("Device Command %1%:").arg("11.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_110
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_110 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand110.valid && deviceCommand110.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_110 = deviceCommand110.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 11.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride115TextField
                Accessible.name: qsTr("Override 11.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_115
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_115 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride115TextField.valid && treadmillOverride115TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_115 = treadmillOverride115TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("11.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand115
                Accessible.name: qsTr("Device Command %1%:").arg("11.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_115
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_115 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand115.valid && deviceCommand115.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_115 = deviceCommand115.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 12.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride120TextField
                Accessible.name: qsTr("Override 12.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_120
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_120 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride120TextField.valid && treadmillOverride120TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_120 = treadmillOverride120TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("12.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand120
                Accessible.name: qsTr("Device Command %1%:").arg("12.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_120
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_120 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand120.valid && deviceCommand120.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_120 = deviceCommand120.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 12.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride125TextField
                Accessible.name: qsTr("Override 12.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_125
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_125 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride125TextField.valid && treadmillOverride125TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_125 = treadmillOverride125TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("12.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand125
                Accessible.name: qsTr("Device Command %1%:").arg("12.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_125
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_125 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand125.valid && deviceCommand125.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_125 = deviceCommand125.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 13.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride130TextField
                Accessible.name: qsTr("Override 13.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_130
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_130 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride130TextField.valid && treadmillOverride130TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_130 = treadmillOverride130TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("13.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand130
                Accessible.name: qsTr("Device Command %1%:").arg("13.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_130
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_130 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand130.valid && deviceCommand130.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_130 = deviceCommand130.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 13.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride135TextField
                Accessible.name: qsTr("Override 13.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_135
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_135 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride135TextField.valid && treadmillOverride135TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_135 = treadmillOverride135TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("13.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand135
                Accessible.name: qsTr("Device Command %1%:").arg("13.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_135
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_135 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand135.valid && deviceCommand135.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_135 = deviceCommand135.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 14.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride140TextField
                Accessible.name: qsTr("Override 14.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_140
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_140 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride140TextField.valid && treadmillOverride140TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_140 = treadmillOverride140TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("14.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand140
                Accessible.name: qsTr("Device Command %1%:").arg("14.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_140
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_140 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand140.valid && deviceCommand140.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_140 = deviceCommand140.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 14.5%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride145TextField
                Accessible.name: qsTr("Override 14.5%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_145
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_145 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride145TextField.valid && treadmillOverride145TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_145 = treadmillOverride145TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("14.5")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand145
                Accessible.name: qsTr("Device Command %1%:").arg("14.5") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_145
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_145 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand145.valid && deviceCommand145.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_145 = deviceCommand145.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                //: Row label in the incline replacement table: the value entered next to it is sent to the treadmill instead of this incline.
                text: qsTr("Override 15.0%:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: treadmillOverride150TextField
                Accessible.name: qsTr("Override 15.0%:") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_150
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: settings.treadmill_inclination_override_150 = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
            }
            UiButton {
                text: qsTr("OK")
                enabled: treadmillOverride150TextField.valid && treadmillOverride150TextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: {settings.treadmill_inclination_override_150 = treadmillOverride150TextField.value; toast.show(qsTr("Setting saved!")); }
            }
        }
        RowLayout {
            spacing: 10
            Label {
                text: qsTr("Device Command %1%:").arg("15.0")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: deviceCommand150
                Accessible.name: qsTr("Device Command %1%:").arg("15.0") + " " + text
                signed: true
                savedText: settings.treadmill_inclination_override_device_command_150
                horizontalAlignment: Text.AlignRight
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: settings.treadmill_inclination_override_device_command_150 = value
            }
            UiButton {
                text: qsTr("OK")
                enabled: deviceCommand150.valid && deviceCommand150.dirty
                onClicked: { settings.treadmill_inclination_override_device_command_150 = deviceCommand150.value; toast.show(qsTr("Setting saved!")); }
            }
        }
    }
}

