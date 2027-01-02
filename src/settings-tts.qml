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
    id: settingsTTLPane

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
            text: qsTr("TTS (Text to Speech) Settings")
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            verticalAlignment: Text.AlignVCenter
            // Modern look: a page title instead of the red caption
            color: window.ui.ink(Material.color(Material.Red))
            // the classic look keeps the size it inherits
            Binding on font.pixelSize { when: window.ui.modern; value: window.ui.fontHeadline; restoreMode: Binding.RestoreBindingOrValue }
            font.weight: window.ui.modern ? Font.DemiBold : Font.Normal
            topPadding: window.ui.modern ? 12 : 0
            bottomPadding: window.ui.modern ? 8 : 0
        }
        UiSwitchDelegate {
            // on iOS the title of a switch kept the size of the style while the text around it grew: with a size other than 100 % it takes the one of the window font
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsEnableDelegate
            text: qsTr("TTS Enabled")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_enabled
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_enabled = checked
        }
        RowLayout {
            spacing: 10
            Label {
                id: labelTTSSummarySec
                text: qsTr("Summary Each Seconds:")
                wrapMode: window.labelWrap
                Layout.fillWidth: true
            }
            SettingsNumberField {
                id: ttsSummarySecTextField
                savedText: settings.tts_summary_sec
                decimals: 0
                minimum: 1
                horizontalAlignment: Text.AlignRight
                Layout.fillHeight: false
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onAccepted: if (valid) settings.tts_summary_sec = value
                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("Announcement interval in seconds") + ": " + text
                Accessible.description: qsTr("How often workout metrics are read aloud. Default: 120 seconds")
            }
            UiButton {
                id: okTTSSummarySec
                text: qsTr("OK")
                enabled: ttsSummarySecTextField.valid && ttsSummarySecTextField.dirty
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                onClicked: { settings.tts_summary_sec = ttsSummarySecTextField.value; toast.show(qsTr("Setting saved!")); }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Save announcement interval")
            }
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsDescriptionEnableDelegate
            text: qsTr("TTS Description Enabled")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_description_enabled
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_description_enabled = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualSpeedDelegate
            text: qsTr("Actual Speed")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_speed
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_speed = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAverageSpeedDelegate
            text: qsTr("Average Speed")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_speed
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_speed = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxSpeedDelegate
            text: qsTr("Max Speed")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_speed
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_speed = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualInclinationDelegate
            text: qsTr("Actual Inclination")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_inclination
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_inclination = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualCadenceDelegate
            text: qsTr("Actual Cadence")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_cadence
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_cadence = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAverageCadenceDelegate
            text: qsTr("Average Cadence")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_cadence
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_cadence = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxCadenceDelegate
            text: qsTr("Max Cadence")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_cadence
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_cadence = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualElevationDelegate
            text: qsTr("Actual Elevation")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_elevation
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_elevation = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualCaloriesDelegate
            text: qsTr("Actual Calories")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_calories
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_calories = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualOdometerDelegate
            text: qsTr("Actual Odometer")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_odometer
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_odometer = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualpaceDelegate
            text: qsTr("Actual Pace")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_pace
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_pace = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAvgpaceDelegate
            text: qsTr("Average Pace")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_pace
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_pace = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxpaceDelegate
            text: qsTr("Max Pace")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_pace
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_pace = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualresDelegate
            text: qsTr("Actual Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAvgResistanceDelegate
            text: qsTr("Average Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxResistanceDelegate
            text: qsTr("Max Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualWattDelegate
            text: qsTr("Actual Watt")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_watt
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_watt = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAvgWattDelegate
            text: qsTr("Average Watt")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_watt
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_watt = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxWattDelegate
            text: qsTr("Max Watt")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_watt
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_watt = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualFTPDelegate
            text: qsTr("Actual FTP")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_ftp
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_ftp = checked
        }/*
        UiSwitchDelegate {
            id: ttsAvgFTPDelegate
            text: qsTr("Average FTP")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_ftp
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_ftp = checked
        }
        UiSwitchDelegate {
            id: ttsMaxFTPDelegate
            text: qsTr("Max FTP")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_ftp
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_ftp = checked
        }*/
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualHeartDelegate
            text: qsTr("Actual Heart")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_heart
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_heart = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAvgHeartDelegate
            text: qsTr("Average Heart")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_heart
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_heart = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxHeartDelegate
            text: qsTr("Max Heart")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_heart
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_heart = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualJoulsDelegate
            text: qsTr("Actual Joules")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_jouls
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_jouls = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualElapsedDelegate
            text: qsTr("Actual Elapsed")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_elapsed
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_elapsed = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualPelotonResistanceDelegate
            text: qsTr("Actual Peloton Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_peloton_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_peloton_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAvgPelotonResistanceDelegate
            text: qsTr("Average Peloton Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_peloton_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_peloton_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxPelotonResistanceDelegate
            text: qsTr("Max Peloton Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_peloton_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_peloton_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetPelotonResistanceDelegate
            text: qsTr("Actual Target Peloton Resistance")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_peloton_resistance
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_peloton_resistance = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetCadenceDelegate
            text: qsTr("Actual Target Cadence")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_cadence
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_cadence = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetPowerDelegate
            text: qsTr("Actual Target Power")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_power
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_power = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetZoneDelegate
            text: qsTr("Actual Target Zone")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_zone
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_zone = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetSpeedDelegate
            text: qsTr("Actual Target Speed")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_speed
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_speed = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetPaceDelegate
            text: qsTr("Actual Target Pace")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_pace
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_pace = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualTargetInclineDelegate
            text: qsTr("Actual Target Incline")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_target_incline
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_target_incline = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsActualWattKGDelegate
            text: qsTr("Actual Watt/KG")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_act_watt_kg
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_act_watt_kg = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsAvgWattKGDelegate
            text: qsTr("Average Watt/KG")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_avg_watt_kg
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_avg_watt_kg = checked
        }
        UiSwitchDelegate {
            Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
            id: ttsMaxWattKGDelegate
            text: qsTr("Max Watt/KG")
            spacing: 0
            bottomPadding: 0
            topPadding: 0
            rightPadding: 0
            leftPadding: 0
            clip: false
            checked: settings.tts_max_watt_kg
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            onClicked: settings.tts_max_watt_kg = checked
        }
    }  
}
