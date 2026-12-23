import QtQuick 2.7
import QtQml 2.15
import QtQuick.Dialogs 1.0
import QtQuick.Layouts 1.3
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0

ScrollView {
    // Modern look: the rows Body Large, the role of a settings row (window.ui.rowFont)
    font: window.ui.modern ? window.ui.rowFont : window.font
    // Buttons and lists of this page take Label Large (window.ui.onTypeScalePage)
    readonly property bool typeScalePage: true
    contentWidth: -1
    // The page height from the column itself, as on the settings page: after a turn of the screen
    // ScrollView stopped following the height of its only child on a phone
    // Modern look: a little air after the last tile, as on the settings page
    contentHeight: tilesColumn.implicitHeight + (window.ui.modern ? 12 : 0)
    // Modern look: the page margin of Material 3, 16
    leftPadding: window.ui.modern ? Math.max(16, window.contentSideMargin) : window.contentSideMargin
    rightPadding: window.ui.modern ? Math.max(16, window.contentSideMargin) : window.contentSideMargin
    focus: true
    anchors.fill: parent
    //anchors.bottom: footerSettings.top
    //anchors.bottomMargin: footerSettings.height + 10
    id: settingsTilesPane

    readonly property real speedPresetMilesConversion: 0.621371

    function formatPresetSpeedValue(speedKmh) {
        var visibleValue = settings.miles_unit ? speedKmh * speedPresetMilesConversion : speedKmh
        return Number(visibleValue).toFixed(1).replace(/\.0$/, "")
    }

    function parsePresetSpeedValue(speedText) {
        var parsedValue = parseFloat(speedText)
        if (isNaN(parsedValue))
            return 0
        return settings.miles_unit ? parsedValue / speedPresetMilesConversion : parsedValue
    }

    // The Settings object of settings.qml, given by the page that opens this one: one object
    // for all the settings pages, so a page no longer writes back an old copy of what another
    // page changed
    property var settings

    // The stored names of the metrics and styles of the chart tiles and their labels (ValueComboBox)
    readonly property var chartMetricLabels: ({
        "watt": qsTr("Watt"), "heart": qsTr("Heart"), "cadence": qsTr("Cadence"), "speed": qsTr("Speed"),
        "inclination": qsTr("Inclination"), "resistance": qsTr("Resistance"), "peloton_resistance": qsTr("Peloton Resistance")
    })
    readonly property var chartStyleLabels: ({ "curve": qsTr("Value and curve"), "full": qsTr("Full tile chart") })
    // Classic look: a list of a chart tile is as wide as its longest value (fitWidestItem), but leaves
    // the longest word of its label and the OK button their room. Modern look: no limit here, UiComboBox
    // and UiSettingsRow size it
    function chartListMaxWidth(list, okButton) {
        var row = list.parent
        return window.ui.modern || !row ? Number.POSITIVE_INFINITY
                                        : Math.max(120, row.width - row.wordWidth - okButton.implicitWidth - 2 * row.spacing)
    }


    ColumnLayout {
        id: tilesColumn
        spacing: 0
        // Not tied to the bottom: the height of the column is the content height of the page, so
        // fill made an anchor loop; on a turn of the screen Qt gave up on it and the height stayed
        // as it was - a section opened after it could not be scrolled to its end
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right

        // Modern look: a page title like the TTS and shortcut pages (classic had none). Made only
        // while the look is on: the classic page carries no hidden parts of it
        Loader {
            active: window.ui.modern
            visible: active
            Layout.fillWidth: true
            sourceComponent: Label {
                text: qsTr("Tiles Options")
                wrapMode: Text.WordWrap
                color: window.ui.textMain
                font.pixelSize: window.ui.fontHeadline
                font.weight: Font.DemiBold
                topPadding: 12
                bottomPadding: 8
            }
        }

        NewPageElement {
            id: labelShortcutsSettings
            title: qsTr("Keyboard Shortcuts ⌨️")
            indicatRectColor: Material.color(Material.Grey)
            textColor: Material.color(Material.Grey)
            color: Material.backgroundColor
            accordionContent: "settings-shortcuts.qml"
            pageSettings: settingsTilesPane.settings
            // Modern look: as far from the first tile as the tiles from each other - 4 here and
            // the top margin 4 of the card
            Layout.bottomMargin: window.ui.modern ? 4 : 0
        }

        AccordionCheckElement {
            id: speedEnabledAccordion
            title: qsTr("Speed")
            linkedBoolSetting: "tile_speed_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Speed in kilometers per hour. (To set your speed units to miles, go to Settings > General Options > Use Miles unit in UI).")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelSpeedOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: speedOrderTextField
                    Accessible.name: speedEnabledAccordion.title + ", " + labelSpeedOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_speed_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = speedOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okSpeedOrderButton
                    text: qsTr("OK")
                    enabled: speedOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_speed_order = speedOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: inclinationEnabledAccordion
            title: qsTr("Inclination")
            linkedBoolSetting: "tile_inclination_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelinclinationOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: inclinationOrderTextField
                    Accessible.name: inclinationEnabledAccordion.title + ", " + labelinclinationOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_inclination_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = inclinationOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okinclinationOrderButton
                    text: qsTr("OK")
                    enabled: inclinationOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_inclination_order = inclinationOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: cadenceEnabledAccordion
            title: qsTr("Cadence")
            linkedBoolSetting: "tile_cadence_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Bike pedal cadence in rotations per minute (RPM) or Treadmill cadence if a shoe-mounted cadence sensor or Apple Watch QZ app is used.")
            accordionContent:  ColumnLayout {
                UiSwitchDelegate {
                    // on iOS the title of a switch kept the size of the style while the text around it grew: with a size other than 100 % it takes the one of the window font
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
                    id: cadenceColorEnabled
                    text: qsTr("Enable Cadence color")
                    // Screen reader: Qt 5.15 gives a SwitchDelegate no press or toggle action, so TalkBack's
                    // swipe passed over it; the press action makes it a stop and turns it as a tap does
                    // (as Qt 6.11.2 does itself, QTBUG-144350)
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.onPressAction: {
                        checked = !checked
                        clicked()
                    }
                    spacing: 0
                    bottomPadding: 0
                    topPadding: 0
                    rightPadding: 0
                    leftPadding: 0
                    clip: false
                    checked: settings.tile_cadence_color_enabled
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    onClicked: settings.tile_cadence_color_enabled = checked
                }

                Label {
                    text: qsTr("Bike pedal cadence changes color to indicate how your cadence compares to the cadence called out in Peloton classes. The tile displays the following colors: white if there is no target cadence in the program, red if your cadence is lower than the target, green if your cadence matches the target, and orange if your cadence is higher than the target.")
                    font.bold: !window.ui.modern
                    font.italic: !window.ui.modern
                    font.pixelSize: window.fontHint
                    bottomPadding: window.hintGap
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignVCenter
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                }

                RowLayout {
                    spacing: 10
                    Label {
                        id: labelcadenceOrder
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: cadenceOrderTextField
                        Accessible.name: cadenceEnabledAccordion.title + ", " + labelcadenceOrder.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_cadence_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = cadenceOrderTextField.currentValue
                         }
                    }
                    UiButton {
                        id: okcadenceOrderButton
                        text: qsTr("OK")
                        enabled: cadenceOrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_cadence_order = cadenceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: elevationEnabledAccordion
            title: qsTr("Elevation Gain")
            linkedBoolSetting: "tile_elevation_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelelevationOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: elevationOrderTextField
                    Accessible.name: elevationEnabledAccordion.title + ", " + labelelevationOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_elevation_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = elevationOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okelevationOrderButton
                    text: qsTr("OK")
                    enabled: elevationOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_elevation_order = elevationOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }            

        AccordionCheckElement {
            id: negativeInclinationEnabledAccordion
            title: qsTr("Negative Elevation Gain (Descent)")
            linkedBoolSetting: "tile_negative_inclination_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays the total negative elevation gain (descent) in meters or feet accumulated during the workout.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: negativeInclinationOrderTextField
                    Accessible.name: negativeInclinationEnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_negative_inclination_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = negativeInclinationOrderTextField.currentValue
                     }
                }
                UiButton {
                    text: qsTr("OK")
                    enabled: negativeInclinationOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_negative_inclination_order = negativeInclinationOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: caloriesEnabledAccordion
            title: qsTr("Calories")
            linkedBoolSetting: "tile_calories_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Estimated calories burned during session, calculated on weight, age, and watts.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelcaloriesOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: caloriesOrderTextField
                    Accessible.name: caloriesEnabledAccordion.title + ", " + labelcaloriesOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_calories_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = caloriesOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okcaloriesOrderButton
                    text: qsTr("OK")
                    enabled: caloriesOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_calories_order = caloriesOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: odometerEnabledAccordion
            title: qsTr("Odometer")
            linkedBoolSetting: "tile_odometer_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Estimated distance traveled during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelodometerOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: odometerOrderTextField
                    Accessible.name: odometerEnabledAccordion.title + ", " + labelodometerOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_odometer_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = odometerOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okodometerOrderButton
                    text: qsTr("OK")
                    enabled: odometerOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_odometer_order = odometerOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: paceEnabledAccordion
            title: qsTr("Pace")
            linkedBoolSetting: "tile_pace_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Current pace per mile or kilometer (Treadmill, Elliptical and Rower)")
            accordionContent: ColumnLayout {
                UiSwitchDelegate {
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
                    id: paceColorEnabled
                    text: qsTr("Enable Pace color")
                    // TalkBack: a stop of its own and a turn, as the switch above
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.onPressAction: {
                        checked = !checked
                        clicked()
                    }
                    spacing: 0
                    bottomPadding: 0
                    topPadding: 0
                    rightPadding: 0
                    leftPadding: 0
                    clip: false
                    checked: settings.tile_pace_color_enabled
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    onClicked: settings.tile_pace_color_enabled = checked
                }

                RowLayout {
                    spacing: 10
                    Label {
                        id: labelpaceOrder
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: paceOrderTextField
                        Accessible.name: paceEnabledAccordion.title + ", " + labelpaceOrder.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_pace_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = paceOrderTextField.currentValue
                         }
                    }
                    UiButton {
                        id: okpaceOrderButton
                        text: qsTr("OK")
                        enabled: paceOrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_pace_order = paceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: avgPaceEnabledAccordion
            title: qsTr("Average Pace")
            linkedBoolSetting: "tile_avg_pace_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelavgpaceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: avgpaceOrderTextField
                    Accessible.name: avgPaceEnabledAccordion.title + ", " + labelavgpaceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_avg_pace_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = avgpaceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okavgpaceOrderButton
                    text: qsTr("OK")
                    enabled: avgpaceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_avg_pace_order = avgpaceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: gradeAdjustedPaceEnabledAccordion
            title: qsTr("Grade Adjusted Pace")
            linkedBoolSetting: "tile_grade_adjusted_pace_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Flat-equivalent pace computed from treadmill incline using the Minetti cost model.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelgradeAdjustedPaceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: gradeAdjustedPaceOrderTextField
                    Accessible.name: gradeAdjustedPaceEnabledAccordion.title + ", " + labelgradeAdjustedPaceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_grade_adjusted_pace_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = gradeAdjustedPaceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okgradeAdjustedPaceOrderButton
                    text: "OK"
                    enabled: gradeAdjustedPaceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_grade_adjusted_pace_order = gradeAdjustedPaceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: resistanceEnabledAccordion
            title: qsTr("Resistance")
            linkedBoolSetting: "tile_resistance_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays your bike’s resistance. The +/- buttons can be used to change resistance, if your bike is compatible.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelresistanceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: resistanceOrderTextField
                    Accessible.name: resistanceEnabledAccordion.title + ", " + labelresistanceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_resistance_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = resistanceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okresistanceOrderButton
                    text: qsTr("OK")
                    enabled: resistanceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_resistance_order = resistanceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: wattEnabledAccordion
            title: qsTr("Watt")
            linkedBoolSetting: "tile_watt_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays the watts generated by your current effort. Watt is also referred to as output (for example, in Peloton). If your equipment does not communicate watts, QZ will calculate watts using resistance and cadence.")
            accordionContent:  ColumnLayout {
                UiSwitchDelegate {
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
                    id: wattColorEnabled
                    text: qsTr("Enable Watt color")
                    // TalkBack: a stop of its own and a turn, as the switch above
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.onPressAction: {
                        checked = !checked
                        clicked()
                    }
                    spacing: 0
                    bottomPadding: 0
                    topPadding: 0
                    rightPadding: 0
                    leftPadding: 0
                    clip: false
                    checked: settings.tile_watt_color_enabled
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    onClicked: settings.tile_watt_color_enabled = checked
                }

                RowLayout {
                    spacing: 10
                    Label {
                        id: labelwattOrder
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: wattOrderTextField
                        Accessible.name: wattEnabledAccordion.title + ", " + labelwattOrder.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_watt_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = wattOrderTextField.currentValue
                         }
                    }
                    UiButton {
                        id: okwattOrderButton
                        text: qsTr("OK")
                        enabled: wattOrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_watt_order = wattOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: weightLossEnabledAccordion
            title: qsTr("Weight loss")
            linkedBoolSetting: "tile_weight_loss_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Estimation of weight loss during the session.")
            accordionContent:  RowLayout {
                spacing: 10
                Label {
                    id: labelweightLossOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: weightLossOrderTextField
                    Accessible.name: weightLossEnabledAccordion.title + ", " + labelweightLossOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_weight_loss_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = weightLossOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okweightLossOrderButton
                    text: qsTr("OK")
                    enabled: weightLossOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_weight_loss_order = weightLossOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }


        AccordionCheckElement {
            id: avgwattEnabledAccordion
            title: qsTr("AVG Watt")
            linkedBoolSetting: "tile_avgwatt_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Average watts produced for the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelavgwattOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: avgwattOrderTextField
                    Accessible.name: avgwattEnabledAccordion.title + ", " + labelavgwattOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_avgwatt_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = avgwattOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okavgwattOrderButton
                    text: qsTr("OK")
                    enabled: avgwattOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_avgwatt_order = avgwattOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }


        AccordionCheckElement {
		      id: avgwattLapEnabledAccordion
				title: qsTr("AVG Watt Lap")
				linkedBoolSetting: "tile_avg_watt_lap_enabled"
				settings: settingsTilesPane.settings
				card: true
				accordionContent: RowLayout {
				    spacing: 10
					 Label {
					     id: labelavgwattLapOrder
						  text: qsTr("order index:")
						  wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
						  Layout.fillWidth: true
						  horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
						}
					 UiComboBox {
					     id: avgwattLapOrderTextField
					     Accessible.name: avgwattLapEnabledAccordion.title + ", " + labelavgwattLapOrder.text + " " + displayText
						  model: rootItem.tile_order
						  savedText: settings.tile_avg_watt_lap_order
						  Layout.fillHeight: false
						  Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
						  onActivated: {
						      displayText = avgwattLapOrderTextField.currentValue
								}
							}
					 UiButton {
					     id: okavgwattLapOrderButton
						  text: qsTr("OK")
						  enabled: avgwattLapOrderTextField.dirty
						  Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
						  onClicked: {settings.tile_avg_watt_lap_order = avgwattLapOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
						}
					}
				}

        AccordionCheckElement {
            id: ftpEnabledAccordion
            title: "FTP %"
            linkedBoolSetting: "tile_ftp_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Percentage of current FTP and current FTP zone.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelftpOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: ftpOrderTextField
                    Accessible.name: ftpEnabledAccordion.title + ", " + labelftpOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_ftp_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = ftpOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okftpOrderButton
                    text: qsTr("OK")
                    enabled: ftpOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_ftp_order = ftpOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: heartEnabledAccordion
            title: qsTr("Heart")
            linkedBoolSetting: "tile_heart_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                UiSwitchDelegate {
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
                    id: heartShowAsPercentSwitch
                    text: qsTr("Show as %FC Max")
                    // TalkBack: a stop of its own and a turn, as the switch above
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.onPressAction: {
                        checked = !checked
                        clicked()
                    }
                    spacing: 0
                    bottomPadding: 0
                    topPadding: 0
                    rightPadding: 0
                    leftPadding: 0
                    clip: false
                    checked: settings.tile_heart_show_as_percent
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    onClicked: settings.tile_heart_show_as_percent = checked
                }

                Label {
                    text: qsTr("When enabled, displays heart rate as percentage of maximum heart rate (%FC Max) instead of BPM. AVG and MAX values will also show percentages.")
                    font.bold: !window.ui.modern
                    font.italic: !window.ui.modern
                    font.pixelSize: window.fontHint
                    bottomPadding: window.hintGap
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignVCenter
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                }

                RowLayout {
                    spacing: 10
                    Label {
                        id: labelheartrateOrder
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: heartrateOrderTextField
                        Accessible.name: heartEnabledAccordion.title + ", " + labelheartrateOrder.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_heart_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = heartrateOrderTextField.currentValue
                         }
                    }
                    UiButton {
                        id: okheartrateOrderButton
                        text: qsTr("OK")
                        enabled: heartrateOrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_heart_order = heartrateOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: fanEnabledAccordion
            title: qsTr("Fan")
            linkedBoolSetting: "tile_fan_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Built-in treadmill fan speed (Treadmill only)")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelfanOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: fanOrderTextField
                    Accessible.name: fanEnabledAccordion.title + ", " + labelfanOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_fan_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = fanOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okfanOrderButton
                    text: qsTr("OK")
                    enabled: fanOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_fan_order = fanOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: joulsEnabledAccordion
            title: qsTr("Jouls")
            linkedBoolSetting: "tile_jouls_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Cumulative power produced during the session in kilojoules.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeljoulsOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: joulsOrderTextField
                    Accessible.name: joulsEnabledAccordion.title + ", " + labeljoulsOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_jouls_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = joulsOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okjoulsOrderButton
                    text: qsTr("OK")
                    enabled: joulsOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_jouls_order = joulsOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: elapsedEnabledAccordion
            title: qsTr("Elapsed")
            linkedBoolSetting: "tile_elapsed_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Total time from start of the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelelapsedOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: elapsedOrderTextField
                    Accessible.name: elapsedEnabledAccordion.title + ", " + labelelapsedOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_elapsed_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = elapsedOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okelapsedOrderButton
                    text: qsTr("OK")
                    enabled: elapsedOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_elapsed_order = elapsedOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: movingTimeEnabledAccordion
            title: qsTr("Moving Time")
            linkedBoolSetting: "tile_moving_time_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Total time moving during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelmovingTimeOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: movingTimeOrderTextField
                    Accessible.name: movingTimeEnabledAccordion.title + ", " + labelmovingTimeOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_moving_time_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = movingTimeOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okmovingTimeOrderButton
                    text: qsTr("OK")
                    enabled: movingTimeOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_moving_time_order = movingTimeOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: pelotonOffsetEnabledAccordion
            title: qsTr("Peloton Offset")
            linkedBoolSetting: "tile_peloton_offset_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Allows you to sync resistance and cadence target changes with the Peloton coach’s callouts. If the targets are changing in QZ after the coach’s callouts, use the ‘+’ button to add seconds (essentially speeding QZ up). Use the ‘-’ button to slow QZ down. Use this tile in conjunction with the Remaining Time/Row tile (see below).")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelpelotonOffsetOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: pelotonOffsetOrderTextField
                    Accessible.name: pelotonOffsetEnabledAccordion.title + ", " + labelpelotonOffsetOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_peloton_offset_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = pelotonOffsetOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okpelotonOffsetOrderButton
                    text: qsTr("OK")
                    enabled: pelotonOffsetOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_peloton_offset_order = pelotonOffsetOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: pelotonRemainingEnabledAccordion
            title: qsTr("Peloton Remaining")
            linkedBoolSetting: "tile_peloton_remaining_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays time remaining in Peloton class.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelPelotonRemainingOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: pelotonRemainingOrderTextField
                    Accessible.name: pelotonRemainingEnabledAccordion.title + ", " + labelPelotonRemainingOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_peloton_remaining_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = pelotonRemainingOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okPelotonRemainingOrderButton
                    text: qsTr("OK")
                    enabled: pelotonRemainingOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_peloton_remaining_order = pelotonRemainingOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        /*
        AccordionCheckElement {
            id: pelotonDifficultyEnabledAccordion
            title: qsTr("Peloton Difficulty")
            linkedBoolSetting: "tile_peloton_difficulty_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelpelotonDifficultyOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: pelotonDifficultyOrderTextField
                    model: rootItem.tile_order
                    savedText: settings.tile_peloton_difficulty_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = pelotonDifficultyOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okpelotonDifficultyOrderButton
                    text: qsTr("OK")
                    enabled: pelotonDifficultyOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_peloton_difficulty_order = pelotonDifficultyOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }*/

        AccordionCheckElement {
            id: lapElapsedEnabledAccordion
            title: qsTr("Lap Elapsed")
            linkedBoolSetting: "tile_lapelapsed_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labellapElapsedOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: lapElapsedOrderTextField
                    Accessible.name: lapElapsedEnabledAccordion.title + ", " + labellapElapsedOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_lapelapsed_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = lapElapsedOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oklapElapsedOrderButton
                    text: qsTr("OK")
                    enabled: lapElapsedOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_lapelapsed_order = lapElapsedOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: pelotonResistanceEnabledAccordion
            title: qsTr("Peloton Resistance")
            linkedBoolSetting: "tile_peloton_resistance_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Resistance of your bike converted to the Peloton bike scale of 1 to 100.")
            accordionContent: ColumnLayout {
                UiSwitchDelegate {
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
                    id: pelotonResistanceColorEnabled
                    text: qsTr("Enable Peloton Resistance color")
                    // TalkBack: a stop of its own and a turn, as the switch above
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.onPressAction: {
                        checked = !checked
                        clicked()
                    }
                    spacing: 0
                    bottomPadding: 0
                    topPadding: 0
                    rightPadding: 0
                    leftPadding: 0
                    clip: false
                    checked: settings.tile_peloton_resistance_color_enabled
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    onClicked: settings.tile_peloton_resistance_color_enabled = checked
                }
                RowLayout {
                    spacing: 10
                    Label {
                        id: labelpeloton_resistanceOrder
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: peloton_resistanceOrderTextField
                        Accessible.name: pelotonResistanceEnabledAccordion.title + ", " + labelpeloton_resistanceOrder.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_peloton_resistance_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = peloton_resistanceOrderTextField.currentValue
                         }
                    }
                    UiButton {
                        id: okpeloton_resistanceOrderButton
                        text: qsTr("OK")
                        enabled: peloton_resistanceOrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_peloton_resistance_order = peloton_resistanceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: targetResistanceEnabledAccordion
            title: qsTr("Target Resistance")
            linkedBoolSetting: "tile_target_resistance_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays target resistance in your bike’s resistance scale. For example, during a Peloton class or Zwift session, you want the resistance displayed in this tile to match the Resistance Tile. During a Peloton class (bike only), +/- shifts the class's resistance target up or down for the rest of the ride.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltarget_resistanceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_resistanceOrderTextField
                    Accessible.name: targetResistanceEnabledAccordion.title + ", " + labeltarget_resistanceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_resistance_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_resistanceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_resistanceOrderButton
                    text: qsTr("OK")
                    enabled: target_resistanceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_resistance_order = target_resistanceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }


        AccordionCheckElement {
            id: targetPelotonResistanceEnabledAccordion
            title: qsTr("Target Peloton Resistance")
            linkedBoolSetting: "tile_target_peloton_resistance_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays target resistance converted to the Peloton bike scale of 1 to 100. For example, during a Peloton class, you want the resistance displayed in this tile to match the Peloton Resistance Tile.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltarget_peloton_resistanceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_peloton_resistanceOrderTextField
                    Accessible.name: targetPelotonResistanceEnabledAccordion.title + ", " + labeltarget_peloton_resistanceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_peloton_resistance_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_peloton_resistanceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_peloton_resistanceOrderButton
                    text: qsTr("OK")
                    enabled: target_peloton_resistanceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_peloton_resistance_order = target_peloton_resistanceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetCadenceEnabledAccordion
            title: qsTr("Target Cadence")
            linkedBoolSetting: "tile_target_cadence_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays target cadence.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltarget_cadenceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_cadenceOrderTextField
                    Accessible.name: targetCadenceEnabledAccordion.title + ", " + labeltarget_cadenceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_cadence_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_cadenceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_cadenceOrderButton
                    text: qsTr("OK")
                    enabled: target_cadenceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_cadence_order = target_cadenceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetPowerEnabledAccordion
            title: qsTr("Target Power")
            linkedBoolSetting: "tile_target_power_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays target output (watts) when this information is provided by third-party apps.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltarget_powerOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_powerOrderTextField
                    Accessible.name: targetPowerEnabledAccordion.title + ", " + labeltarget_powerOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_power_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_powerOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_powerOrderButton
                    text: qsTr("OK")
                    enabled: target_powerOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_power_order = target_powerOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }


        AccordionCheckElement {
            id: targetZoneEnabledAccordion
            title: qsTr("Target Power Zone")
            linkedBoolSetting: "tile_target_zone_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays the target power zone when this information is provided by third-party apps.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltarget_zoneOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_zoneOrderTextField
                    Accessible.name: targetZoneEnabledAccordion.title + ", " + labeltarget_zoneOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_zone_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_zoneOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_zoneOrderButton
                    text: qsTr("OK")
                    enabled: target_zoneOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_zone_order = target_zoneOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetSpeedEnabledAccordion
            title: qsTr("Target Speed")
            linkedBoolSetting: "tile_target_speed_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltargetspeedOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_speedOrderTextField
                    Accessible.name: targetSpeedEnabledAccordion.title + ", " + labeltargetspeedOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_speed_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_speedOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_speedOrderButton
                    text: qsTr("OK")
                    enabled: target_speedOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_speed_order = target_speedOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetPaceEnabledAccordion
            title: qsTr("Target Pace")
            linkedBoolSetting: "tile_target_pace_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltargetpaceOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_paceOrderTextField
                    Accessible.name: targetPaceEnabledAccordion.title + ", " + labeltargetpaceOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_pace_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_paceOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_paceOrderButton
                    text: qsTr("OK")
                    enabled: target_paceOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_pace_order = target_paceOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetInclineEnabledAccordion
            title: qsTr("Target Incline")
            linkedBoolSetting: "tile_target_incline_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltarget_inclineOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: target_inclineOrderTextField
                    Accessible.name: targetInclineEnabledAccordion.title + ", " + labeltarget_inclineOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_target_incline_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = target_inclineOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktarget_inclineOrderButton
                    text: qsTr("OK")
                    enabled: target_inclineOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_target_incline_order = target_inclineOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }
        AccordionCheckElement {
            id: wattKgEnabledAccordion
            title: qsTr("Watt/Kg")
            linkedBoolSetting: "tile_watt_kg_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Calculates your output (watts) divided by your weight. This is the primary metric used by Zwift and similar apps to calculate your virtual speed. NOTE: This is a much better metric to use than Output/Watts when comparing your effort to other users. This is why Peloton’s leaderboard, which uses only Output, is flawed.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelwatt_kgOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: watt_kgOrderTextField
                    Accessible.name: wattKgEnabledAccordion.title + ", " + labelwatt_kgOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_watt_kg_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = watt_kgOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okwatt_kgOrderButton
                    text: qsTr("OK")
                    enabled: watt_kgOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_watt_kg_order = watt_kgOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: gearsEnabledAccordion
            title: qsTr("Gears")
            linkedBoolSetting: "tile_gears_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Allows you to change resistance while in Auto-Follow Mode.This tile allows you override the target resistance sent by third-party apps. For example, you would use the Gears Tile to increase resistance and generate more watts for sprinting in Zwift.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelgearsOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: gearsOrderTextField
                    Accessible.name: gearsEnabledAccordion.title + ", " + labelgearsOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_gears_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = gearsOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okgearsOrderButton
                    text: qsTr("OK")
                    enabled: gearsOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_gears_order = gearsOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            title: qsTr("Gears Big Buttons")
            linkedBoolSetting: "tile_biggears_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("It shows 2 big gear buttons on the UI")
            accordionContent: ColumnLayout {
                RowLayout {
                    spacing: 10
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: biggearsOrderTextField
                        Accessible.name: qsTr("Gears Big Buttons") + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_biggears_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = biggearsOrderTextField.currentValue
                         }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: biggearsOrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_biggears_order = biggearsOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSwitchDelegate {
                    Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.rowScaledPx; restoreMode: Binding.RestoreBindingOrValue }
                    text: qsTr("Swap Buttons")
                    // TalkBack: a stop of its own and a turn, as the switch above
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.onPressAction: {
                        checked = !checked
                        clicked()
                    }
                    spacing: 0
                    bottomPadding: 0
                    topPadding: 0
                    rightPadding: 0
                    leftPadding: 0
                    clip: false
                    checked: settings.tile_biggears_swap
                    Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                    Layout.fillWidth: true
                    onClicked: settings.tile_biggears_swap = checked
                }
            }
        }

        AccordionCheckElement {
            id: remainingTimeTrainingProgramRowEnabledAccordion
            //: Tile title: time left in the current step (row) of the workout program, not rowing and not a lap.
            title: qsTr("Remaining Time/Row")
            linkedBoolSetting: "tile_remainingtimetrainprogramrow_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays the time remaining until the next cadence and/or resistance interval.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelremainingTimeTrainingProgramRowOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: remainingTimeTrainingProgramRowOrderTextField
                    Accessible.name: remainingTimeTrainingProgramRowEnabledAccordion.title + ", " + labelremainingTimeTrainingProgramRowOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_remainingtimetrainprogramrow_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = remainingTimeTrainingProgramRowOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okremainingTimeTrainingProgramRowOrderButton
                    text: qsTr("OK")
                    enabled: remainingTimeTrainingProgramRowOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_remainingtimetrainprogramrow_order = remainingTimeTrainingProgramRowOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: nextRowsTrainingProgramRowEnabledAccordion
            //: Tile title: the next steps (rows) of the loaded workout program, not a table row and not rowing.
            title: qsTr("Next Rows")
            linkedBoolSetting: "tile_nextrowstrainprogram_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays the next Peloton interval with duration and FTP Zone (in Power Zone classes) or Peloton Resistance (non–Power Zone classes).")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelnextRowsTrainingProgramOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: nextRowsTrainingProgramOrderTextField
                    Accessible.name: nextRowsTrainingProgramRowEnabledAccordion.title + ", " + labelnextRowsTrainingProgramOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_nextrowstrainprogram_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = nextRowsTrainingProgramOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oknextRowsTrainingProgramOrderButton
                    text: qsTr("OK")
                    enabled: nextRowsTrainingProgramOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_nextrowstrainprogram_order = nextRowsTrainingProgramOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: metsEnabledAccordion
            title: qsTr("METS")
            linkedBoolSetting: "tile_mets_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays metabolic equivalents (METs), a measurement of energy expenditure and amount of oxygen used by the body compared to the body at rest. (e.g., 4 METS requires the body to use 4 times as much oxygen than when at rest, which means it requires more energy and burns more calories).")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelmetsOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: metsOrderTextField
                    Accessible.name: metsEnabledAccordion.title + ", " + labelmetsOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_mets_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = metsOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okmetsOrderButton
                    text: qsTr("OK")
                    enabled: metsOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_mets_order = metsOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetMetsEnabledAccordion
            title: qsTr("Target METS")
            linkedBoolSetting: "tile_targetmets_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeltargetmetsOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: targetmetsOrderTextField
                    Accessible.name: targetMetsEnabledAccordion.title + ", " + labeltargetmetsOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_targetmets_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = targetmetsOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oktargetmetsOrderButton
                    text: qsTr("OK")
                    enabled: targetmetsOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_targetmets_order = targetmetsOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: datetimeEnabledAccordion
            title: qsTr("Time")
            linkedBoolSetting: "tile_datetime_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays the current time.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labeldatetimeOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: datetimeOrderTextField
                    Accessible.name: datetimeEnabledAccordion.title + ", " + labeldatetimeOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_datetime_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = datetimeOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okdatetimeOrderButton
                    text: qsTr("OK")
                    enabled: datetimeOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_datetime_order = datetimeOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetStrokesCountAccordion
            title: qsTr("Strokes Count")
            linkedBoolSetting: "tile_strokes_count_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(Rower only) Displays the number of strokes rowed.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelstrokes_countOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: strokes_countOrderTextField
                    Accessible.name: targetStrokesCountAccordion.title + ", " + labelstrokes_countOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_strokes_count_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = strokes_countOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okstrokes_countOrderButton
                    text: qsTr("OK")
                    enabled: strokes_countOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_strokes_count_order = strokes_countOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetStrokesLengthAccordion
            title: qsTr("Stroke Length")
            linkedBoolSetting: "tile_strokes_length_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(Rower only) Displays the stroke length.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelstrokes_lengthOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: strokes_lengthOrderTextField
                    Accessible.name: targetStrokesLengthAccordion.title + ", " + labelstrokes_lengthOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_strokes_length_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = strokes_lengthOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okstrokes_lengthOrderButton
                    text: qsTr("OK")
                    enabled: strokes_lengthOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_strokes_length_order = strokes_lengthOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetSteeringAngleEnabledAccordion
            title: qsTr("Steering Angle")
            linkedBoolSetting: "tile_steering_angle_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(Elite Rizer only) Displays steering angle.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelsteeringAngleOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: steeringAngleOrderTextField
                    Accessible.name: targetSteeringAngleEnabledAccordion.title + ", " + labelsteeringAngleOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_steering_angle_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = steeringAngleOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: oksteeringAngleOrderButton
                    text: qsTr("OK")
                    enabled: steeringAngleOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_steering_angle_order = steeringAngleOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: targetPIDHrAccordion
            title: qsTr("PID HR Zone")
            linkedBoolSetting: "tile_pid_hr_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Use this tile to display the target heart rate zone in which you’ve chosen to work out in Settings > Training Program Options.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelPIDHROrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: pidHROrderTextField
                    Accessible.name: targetPIDHrAccordion.title + ", " + labelPIDHROrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_pid_hr_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = pidHROrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okpidHROrderButton
                    text: qsTr("OK")
                    enabled: pidHROrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_pid_hr_order = pidHROrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: extInclineAccordion
            title: qsTr("External Incline")
            linkedBoolSetting: "tile_ext_incline_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(Elite Rizer only) Allows control of the incline of external inclination equipment.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelExtInclineOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: extInclineOrderTextField
                    Accessible.name: extInclineAccordion.title + ", " + labelExtInclineOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_ext_incline_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = extInclineOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okextInclineOrderButton
                    text: qsTr("OK")
                    enabled: extInclineOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_ext_incline_order = extInclineOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: strideLength
            title: qsTr("Stride Length")
            linkedBoolSetting: "tile_instantaneous_stride_length_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(requires a compatible footpod with accelerometer; treadmill only) Displays stride while walking or running.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelStrideLengthOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: strideLengthOrderTextField
                    Accessible.name: strideLength.title + ", " + labelStrideLengthOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_instantaneous_stride_length_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = strideLengthOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okStrideLengthOrderButton
                    text: qsTr("OK")
                    enabled: strideLengthOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_instantaneous_stride_length_order = strideLengthOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: groundContact
            title: qsTr("Ground Contact")
            linkedBoolSetting: "tile_ground_contact_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(requires a compatible footpod with accelerometer; treadmill only) Displays time foot is on contact with ground while walking or running.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelGroundContactOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: groundContactOrderTextField
                    Accessible.name: groundContact.title + ", " + labelGroundContactOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_ground_contact_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = groundContactOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okGroundContactOrderButton
                    text: qsTr("OK")
                    enabled: groundContactOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_ground_contact_order = groundContactOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: verticalOscillation
            title: qsTr("Vertical Oscillation")
            linkedBoolSetting: "tile_vertical_oscillation_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("(requires a compatible footpod with accelerometer; treadmill only) Displays the up and down movement while walking or running.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelVerticalOscillationOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: verticalOscillationOrderTextField
                    Accessible.name: verticalOscillation.title + ", " + labelVerticalOscillationOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_vertical_oscillation_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = verticalOscillationOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okVerticalOscillationOrderButton
                    text: qsTr("OK")
                    enabled: verticalOscillationOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_vertical_oscillation_order = verticalOscillationOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: paceLast500mEnabledAccordion
            title: qsTr("Pace Last 500m")
            linkedBoolSetting: "tile_pace_last500m_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelPacelast500mOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: pacelast500mOrderTextField
                    Accessible.name: paceLast500mEnabledAccordion.title + ", " + labelPacelast500mOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_pace_last500m_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = pacelast500mOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okPacelast500mOrderButton
                    text: qsTr("OK")
                    enabled: pacelast500mOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_pace_last500m_order = pacelast500mOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: stepCountEnabledAccordion
            title: qsTr("Step Count")
            linkedBoolSetting: "tile_step_count_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelStepCountOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: stepCountOrderTextField
                    Accessible.name: stepCountEnabledAccordion.title + ", " + labelStepCountOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_step_count_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = stepCountOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okStepCountOrderButton
                    text: qsTr("OK")
                    enabled: stepCountOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_step_count_order = stepCountOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: ergModeEnabledAccordion
            title: qsTr("Erg Mode")
            linkedBoolSetting: "tile_erg_mode_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelErgModeOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: ergModeOrderTextField
                    Accessible.name: ergModeEnabledAccordion.title + ", " + labelErgModeOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_erg_mode_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = ergModeOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okErgModeOrderButton
                    text: qsTr("OK")
                    enabled: ergModeOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_erg_mode_order = ergModeOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            title: qsTr("Running Stress Score")
            linkedBoolSetting: "tile_rss_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: rssOrderTextField
                    Accessible.name: qsTr("Running Stress Score") + ", " + qsTr("order index:") + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_rss_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = rssOrderTextField.currentValue
                     }
                }
                UiButton {
                    text: qsTr("OK")
                    enabled: rssOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_rss_order = rssOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }        

        AccordionCheckElement {
            id: presetResistance1EnabledAccordion
            title: qsTr("Preset Resistance 1")
            linkedBoolSetting: "tile_preset_resistance_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetResistance1Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetResistance1TextField
                        Accessible.name: presetResistance1EnabledAccordion.title + ", " + labelPresetResistance1Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_resistance_1_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetResistance1TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetResistance1OrderButton
                        text: qsTr("OK")
                        enabled: presetResistance1TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_1_order = presetResistance1TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance1Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance1ValueTextField
                        Accessible.name: presetResistance1EnabledAccordion.title + ", " + labelPresetResistance1Value.text + " " + text
                        savedText: settings.tile_preset_resistance_1_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance1ValueButton
                        text: qsTr("OK")
                        enabled: presetResistance1ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_1_value = presetResistance1ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance1Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance1LabelTextField
                        Accessible.name: presetResistance1EnabledAccordion.title + ", " + labelPresetResistance1Label.text + " " + text
                        savedText: settings.tile_preset_resistance_1_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance1LabelButton
                        text: qsTr("OK")
                        enabled: presetResistance1LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_1_label = presetResistance1LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetResistance1Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetResistance1
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetResistance1ColorTextField.text = colorPresetResistance1.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetResistance1ColorTextField
						      Accessible.name: presetResistance1EnabledAccordion.title + ", " + labelPresetResistance1Color.text + " " + text
								savedText: settings.tile_preset_resistance_1_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetResistance1.visible = true
								}
						  }
						  UiButton {
						      id: okPresetResistance1ColorButton
								text: qsTr("OK")
								enabled: presetResistance1ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_resistance_1_color = presetResistance1ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetResistance2EnabledAccordion
            title: qsTr("Preset Resistance 2")
            linkedBoolSetting: "tile_preset_resistance_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetResistance2Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetResistance2TextField
                        Accessible.name: presetResistance2EnabledAccordion.title + ", " + labelPresetResistance2Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_resistance_2_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetResistance2TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetResistance2OrderButton
                        text: qsTr("OK")
                        enabled: presetResistance2TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_2_order = presetResistance2TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance2Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance2ValueTextField
                        Accessible.name: presetResistance2EnabledAccordion.title + ", " + labelPresetResistance2Value.text + " " + text
                        savedText: settings.tile_preset_resistance_2_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance2ValueButton
                        text: qsTr("OK")
                        enabled: presetResistance2ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_2_value = presetResistance2ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance2Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance2LabelTextField
                        Accessible.name: presetResistance2EnabledAccordion.title + ", " + labelPresetResistance2Label.text + " " + text
                        savedText: settings.tile_preset_resistance_2_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance2LabelButton
                        text: qsTr("OK")
                        enabled: presetResistance2LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_2_label = presetResistance2LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetResistance2Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetResistance2
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetResistance2ColorTextField.text = colorPresetResistance2.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetResistance2ColorTextField
						      Accessible.name: presetResistance2EnabledAccordion.title + ", " + labelPresetResistance2Color.text + " " + text
								savedText: settings.tile_preset_resistance_2_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetResistance2.visible = true
								}
						  }
						  UiButton {
						      id: okPresetResistance2ColorButton
								text: qsTr("OK")
								enabled: presetResistance2ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_resistance_2_color = presetResistance2ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetResistance3EnabledAccordion
            title: qsTr("Preset Resistance 3")
            linkedBoolSetting: "tile_preset_resistance_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetResistance3Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetResistance3TextField
                        Accessible.name: presetResistance3EnabledAccordion.title + ", " + labelPresetResistance3Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_resistance_3_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetResistance3TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetResistance3OrderButton
                        text: qsTr("OK")
                        enabled: presetResistance3TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_3_order = presetResistance3TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance3Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance3ValueTextField
                        Accessible.name: presetResistance3EnabledAccordion.title + ", " + labelPresetResistance3Value.text + " " + text
                        savedText: settings.tile_preset_resistance_3_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance3ValueButton
                        text: qsTr("OK")
                        enabled: presetResistance3ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_3_value = presetResistance3ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance3Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance3LabelTextField
                        Accessible.name: presetResistance3EnabledAccordion.title + ", " + labelPresetResistance3Label.text + " " + text
                        savedText: settings.tile_preset_resistance_3_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance3LabelButton
                        text: qsTr("OK")
                        enabled: presetResistance3LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_3_label = presetResistance3LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetResistance3Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetResistance3
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetResistance3ColorTextField.text = colorPresetResistance3.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetResistance3ColorTextField
						      Accessible.name: presetResistance3EnabledAccordion.title + ", " + labelPresetResistance3Color.text + " " + text
								savedText: settings.tile_preset_resistance_3_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetResistance3.visible = true
								}
						  }
						  UiButton {
						      id: okPresetResistance3ColorButton
								text: qsTr("OK")
								enabled: presetResistance3ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_resistance_3_color = presetResistance3ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetResistance4EnabledAccordion
            title: qsTr("Preset Resistance 4")
            linkedBoolSetting: "tile_preset_resistance_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetResistance4Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetResistance4TextField
                        Accessible.name: presetResistance4EnabledAccordion.title + ", " + labelPresetResistance4Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_resistance_4_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetResistance4TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetResistance4OrderButton
                        text: qsTr("OK")
                        enabled: presetResistance4TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_4_order = presetResistance4TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance4Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance4ValueTextField
                        Accessible.name: presetResistance4EnabledAccordion.title + ", " + labelPresetResistance4Value.text + " " + text
                        savedText: settings.tile_preset_resistance_4_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance4ValueButton
                        text: qsTr("OK")
                        enabled: presetResistance4ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_4_value = presetResistance4ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance4Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance4LabelTextField
                        Accessible.name: presetResistance4EnabledAccordion.title + ", " + labelPresetResistance4Label.text + " " + text
                        savedText: settings.tile_preset_resistance_4_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance4LabelButton
                        text: qsTr("OK")
                        enabled: presetResistance4LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_4_label = presetResistance4LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetResistance4Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetResistance4
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetResistance4ColorTextField.text = colorPresetResistance4.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetResistance4ColorTextField
						      Accessible.name: presetResistance4EnabledAccordion.title + ", " + labelPresetResistance4Color.text + " " + text
								savedText: settings.tile_preset_resistance_4_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetResistance4.visible = true
								}
						  }
						  UiButton {
						      id: okPresetResistance4ColorButton
								text: qsTr("OK")
								enabled: presetResistance4ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_resistance_4_color = presetResistance4ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetResistance5EnabledAccordion
            title: qsTr("Preset Resistance 5")
            linkedBoolSetting: "tile_preset_resistance_5_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetResistance5Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetResistance5TextField
                        Accessible.name: presetResistance5EnabledAccordion.title + ", " + labelPresetResistance5Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_resistance_5_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetResistance5TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetResistance5OrderButton
                        text: qsTr("OK")
                        enabled: presetResistance5TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_5_order = presetResistance5TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance5Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance5ValueTextField
                        Accessible.name: presetResistance5EnabledAccordion.title + ", " + labelPresetResistance5Value.text + " " + text
                        savedText: settings.tile_preset_resistance_5_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance5ValueButton
                        text: qsTr("OK")
                        enabled: presetResistance5ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_5_value = presetResistance5ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetResistance5Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetResistance5LabelTextField
                        Accessible.name: presetResistance5EnabledAccordion.title + ", " + labelPresetResistance5Label.text + " " + text
                        savedText: settings.tile_preset_resistance_5_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetResistance5LabelButton
                        text: qsTr("OK")
                        enabled: presetResistance5LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_resistance_5_label = presetResistance5LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetResistance5Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetResistance5
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetResistance5ColorTextField.text = colorPresetResistance5.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetResistance5ColorTextField
						      Accessible.name: presetResistance5EnabledAccordion.title + ", " + labelPresetResistance5Color.text + " " + text
								savedText: settings.tile_preset_resistance_5_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetResistance5.visible = true
								}
						  }
						  UiButton {
						      id: okPresetResistance5ColorButton
								text: qsTr("OK")
								enabled: presetResistance5ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_resistance_5_color = presetResistance5ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed1EnabledAccordion
            title: qsTr("Preset Speed 1")
            linkedBoolSetting: "tile_preset_speed_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed1Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed1TextField
                        Accessible.name: presetSpeed1EnabledAccordion.title + ", " + labelPresetSpeed1Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_1_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed1TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed1OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed1TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_1_order = presetSpeed1TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed1Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed1ValueTextField
                        Accessible.name: presetSpeed1EnabledAccordion.title + ", " + labelPresetSpeed1Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_1_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed1ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed1ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_1_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed1ValueTextField.displayText);
                            presetSpeed1ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_1_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed1Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed1LabelTextField
                        Accessible.name: presetSpeed1EnabledAccordion.title + ", " + labelPresetSpeed1Label.text + " " + text
                        savedText: settings.tile_preset_speed_1_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed1LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed1LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_1_label = presetSpeed1LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed1Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed1
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed1ColorTextField.text = colorPresetSpeed1.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed1ColorTextField
						      Accessible.name: presetSpeed1EnabledAccordion.title + ", " + labelPresetSpeed1Color.text + " " + text
								savedText: settings.tile_preset_speed_1_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed1.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed1ColorButton
								text: qsTr("OK")
								enabled: presetSpeed1ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_1_color = presetSpeed1ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed2EnabledAccordion
            title: qsTr("Preset Speed 2")
            linkedBoolSetting: "tile_preset_speed_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed2Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed2TextField
                        Accessible.name: presetSpeed2EnabledAccordion.title + ", " + labelPresetSpeed2Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_2_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed2TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed2OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed2TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_2_order = presetSpeed2TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed2Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed2ValueTextField
                        Accessible.name: presetSpeed2EnabledAccordion.title + ", " + labelPresetSpeed2Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_2_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed2ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed2ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_2_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed2ValueTextField.displayText);
                            presetSpeed2ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_2_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed2Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed2LabelTextField
                        Accessible.name: presetSpeed2EnabledAccordion.title + ", " + labelPresetSpeed2Label.text + " " + text
                        savedText: settings.tile_preset_speed_2_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed2LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed2LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_2_label = presetSpeed2LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed2Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed2
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed2ColorTextField.text = colorPresetSpeed2.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed2ColorTextField
						      Accessible.name: presetSpeed2EnabledAccordion.title + ", " + labelPresetSpeed2Color.text + " " + text
								savedText: settings.tile_preset_speed_2_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed2.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed2ColorButton
								text: qsTr("OK")
								enabled: presetSpeed2ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_2_color = presetSpeed2ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed3EnabledAccordion
            title: qsTr("Preset Speed 3")
            linkedBoolSetting: "tile_preset_speed_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed3Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed3TextField
                        Accessible.name: presetSpeed3EnabledAccordion.title + ", " + labelPresetSpeed3Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_3_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed3TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed3OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed3TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_3_order = presetSpeed3TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed3Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed3ValueTextField
                        Accessible.name: presetSpeed3EnabledAccordion.title + ", " + labelPresetSpeed3Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_3_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed3ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed3ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_3_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed3ValueTextField.displayText);
                            presetSpeed3ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_3_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed3Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed3LabelTextField
                        Accessible.name: presetSpeed3EnabledAccordion.title + ", " + labelPresetSpeed3Label.text + " " + text
                        savedText: settings.tile_preset_speed_3_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed3LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed3LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_3_label = presetSpeed3LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed3Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed3
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed3ColorTextField.text = colorPresetSpeed3.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed3ColorTextField
						      Accessible.name: presetSpeed3EnabledAccordion.title + ", " + labelPresetSpeed3Color.text + " " + text
								savedText: settings.tile_preset_speed_3_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed3.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed3ColorButton
								text: qsTr("OK")
								enabled: presetSpeed3ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_3_color = presetSpeed3ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed4EnabledAccordion
            title: qsTr("Preset Speed 4")
            linkedBoolSetting: "tile_preset_speed_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed4Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed4TextField
                        Accessible.name: presetSpeed4EnabledAccordion.title + ", " + labelPresetSpeed4Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_4_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed4TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed4OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed4TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_4_order = presetSpeed4TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed4Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed4ValueTextField
                        Accessible.name: presetSpeed4EnabledAccordion.title + ", " + labelPresetSpeed4Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_4_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed4ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed4ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_4_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed4ValueTextField.displayText);
                            presetSpeed4ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_4_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed4Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed4LabelTextField
                        Accessible.name: presetSpeed4EnabledAccordion.title + ", " + labelPresetSpeed4Label.text + " " + text
                        savedText: settings.tile_preset_speed_4_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed4LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed4LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_4_label = presetSpeed4LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed4Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed4
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed4ColorTextField.text = colorPresetSpeed4.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed4ColorTextField
						      Accessible.name: presetSpeed4EnabledAccordion.title + ", " + labelPresetSpeed4Color.text + " " + text
								savedText: settings.tile_preset_speed_4_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed4.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed4ColorButton
								text: qsTr("OK")
								enabled: presetSpeed4ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_4_color = presetSpeed4ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed5EnabledAccordion
            title: qsTr("Preset Speed 5")
            linkedBoolSetting: "tile_preset_speed_5_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed5Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed5TextField
                        Accessible.name: presetSpeed5EnabledAccordion.title + ", " + labelPresetSpeed5Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_5_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed5TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed5OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed5TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_5_order = presetSpeed5TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed5Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed5ValueTextField
                        Accessible.name: presetSpeed5EnabledAccordion.title + ", " + labelPresetSpeed5Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_5_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed5ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed5ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_5_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed5ValueTextField.displayText);
                            presetSpeed5ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_5_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed5Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed5LabelTextField
                        Accessible.name: presetSpeed5EnabledAccordion.title + ", " + labelPresetSpeed5Label.text + " " + text
                        savedText: settings.tile_preset_speed_5_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed5LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed5LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_5_label = presetSpeed5LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed5Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed5
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed5ColorTextField.text = colorPresetSpeed5.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed5ColorTextField
						      Accessible.name: presetSpeed5EnabledAccordion.title + ", " + labelPresetSpeed5Color.text + " " + text
								savedText: settings.tile_preset_speed_5_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed5.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed5ColorButton
								text: qsTr("OK")
								enabled: presetSpeed5ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_5_color = presetSpeed5ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed6EnabledAccordion
            title: qsTr("Preset Speed 6")
            linkedBoolSetting: "tile_preset_speed_6_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed6Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed6TextField
                        Accessible.name: presetSpeed6EnabledAccordion.title + ", " + labelPresetSpeed6Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_6_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed6TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed6OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed6TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_6_order = presetSpeed6TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed6Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed6ValueTextField
                        Accessible.name: presetSpeed6EnabledAccordion.title + ", " + labelPresetSpeed6Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_6_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed6ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed6ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_6_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed6ValueTextField.displayText);
                            presetSpeed6ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_6_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed6Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed6LabelTextField
                        Accessible.name: presetSpeed6EnabledAccordion.title + ", " + labelPresetSpeed6Label.text + " " + text
                        savedText: settings.tile_preset_speed_6_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed6LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed6LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_6_label = presetSpeed6LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed6Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed6
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed6ColorTextField.text = colorPresetSpeed6.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed6ColorTextField
						      Accessible.name: presetSpeed6EnabledAccordion.title + ", " + labelPresetSpeed6Color.text + " " + text
								savedText: settings.tile_preset_speed_6_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed6.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed6ColorButton
								text: qsTr("OK")
								enabled: presetSpeed6ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_6_color = presetSpeed6ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed7EnabledAccordion
            title: qsTr("Preset Speed 7")
            linkedBoolSetting: "tile_preset_speed_7_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed7Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed7TextField
                        Accessible.name: presetSpeed7EnabledAccordion.title + ", " + labelPresetSpeed7Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_7_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed7TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed7OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed7TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_7_order = presetSpeed7TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed7Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed7ValueTextField
                        Accessible.name: presetSpeed7EnabledAccordion.title + ", " + labelPresetSpeed7Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_7_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed7ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed7ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_7_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed7ValueTextField.displayText);
                            presetSpeed7ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_7_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed7Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed7LabelTextField
                        Accessible.name: presetSpeed7EnabledAccordion.title + ", " + labelPresetSpeed7Label.text + " " + text
                        savedText: settings.tile_preset_speed_7_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed7LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed7LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_7_label = presetSpeed7LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed7Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed7
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed7ColorTextField.text = colorPresetSpeed7.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed7ColorTextField
						      Accessible.name: presetSpeed7EnabledAccordion.title + ", " + labelPresetSpeed7Color.text + " " + text
								savedText: settings.tile_preset_speed_7_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed7.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed7ColorButton
								text: qsTr("OK")
								enabled: presetSpeed7ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_7_color = presetSpeed7ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed8EnabledAccordion
            title: qsTr("Preset Speed 8")
            linkedBoolSetting: "tile_preset_speed_8_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed8Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed8TextField
                        Accessible.name: presetSpeed8EnabledAccordion.title + ", " + labelPresetSpeed8Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_8_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed8TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed8OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed8TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_8_order = presetSpeed8TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed8Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed8ValueTextField
                        Accessible.name: presetSpeed8EnabledAccordion.title + ", " + labelPresetSpeed8Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_8_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed8ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed8ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_8_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed8ValueTextField.displayText);
                            presetSpeed8ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_8_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed8Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed8LabelTextField
                        Accessible.name: presetSpeed8EnabledAccordion.title + ", " + labelPresetSpeed8Label.text + " " + text
                        savedText: settings.tile_preset_speed_8_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed8LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed8LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_8_label = presetSpeed8LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed8Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed8
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed8ColorTextField.text = colorPresetSpeed8.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed8ColorTextField
						      Accessible.name: presetSpeed8EnabledAccordion.title + ", " + labelPresetSpeed8Color.text + " " + text
								savedText: settings.tile_preset_speed_8_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed8.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed8ColorButton
								text: qsTr("OK")
								enabled: presetSpeed8ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_8_color = presetSpeed8ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed9EnabledAccordion
            title: qsTr("Preset Speed 9")
            linkedBoolSetting: "tile_preset_speed_9_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed9Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed9TextField
                        Accessible.name: presetSpeed9EnabledAccordion.title + ", " + labelPresetSpeed9Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_9_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed9TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed9OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed9TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_9_order = presetSpeed9TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed9Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed9ValueTextField
                        Accessible.name: presetSpeed9EnabledAccordion.title + ", " + labelPresetSpeed9Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_9_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed9ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed9ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_9_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed9ValueTextField.displayText);
                            presetSpeed9ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_9_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed9Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed9LabelTextField
                        Accessible.name: presetSpeed9EnabledAccordion.title + ", " + labelPresetSpeed9Label.text + " " + text
                        savedText: settings.tile_preset_speed_9_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed9LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed9LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_9_label = presetSpeed9LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed9Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed9
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed9ColorTextField.text = colorPresetSpeed9.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed9ColorTextField
						      Accessible.name: presetSpeed9EnabledAccordion.title + ", " + labelPresetSpeed9Color.text + " " + text
								savedText: settings.tile_preset_speed_9_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed9.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed9ColorButton
								text: qsTr("OK")
								enabled: presetSpeed9ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_9_color = presetSpeed9ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetSpeed10EnabledAccordion
            title: qsTr("Preset Speed 10")
            linkedBoolSetting: "tile_preset_speed_10_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetSpeed10Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetSpeed10TextField
                        Accessible.name: presetSpeed10EnabledAccordion.title + ", " + labelPresetSpeed10Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_speed_10_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetSpeed10TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetSpeed10OrderButton
                        text: qsTr("OK")
                        enabled: presetSpeed10TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_10_order = presetSpeed10TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed10Value
                        text: qsTr("value:") + " (" + (settings.miles_unit ? qsTr("mph") : qsTr("km/h")) + ")"
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed10ValueTextField
                        Accessible.name: presetSpeed10EnabledAccordion.title + ", " + labelPresetSpeed10Value.text + ", " + text
                        savedText: settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_10_value)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed10ValueButton
                        text: qsTr("OK")
                        enabled: presetSpeed10ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {
                            settings.tile_preset_speed_10_value = settingsTilesPane.parsePresetSpeedValue(presetSpeed10ValueTextField.displayText);
                            presetSpeed10ValueTextField.text = settingsTilesPane.formatPresetSpeedValue(settings.tile_preset_speed_10_value);
                            toast.show(qsTr("Setting saved!"));
                        }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetSpeed10Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetSpeed10LabelTextField
                        Accessible.name: presetSpeed10EnabledAccordion.title + ", " + labelPresetSpeed10Label.text + " " + text
                        savedText: settings.tile_preset_speed_10_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetSpeed10LabelButton
                        text: qsTr("OK")
                        enabled: presetSpeed10LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_speed_10_label = presetSpeed10LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetSpeed10Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetSpeed10
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetSpeed10ColorTextField.text = colorPresetSpeed10.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetSpeed10ColorTextField
						      Accessible.name: presetSpeed10EnabledAccordion.title + ", " + labelPresetSpeed10Color.text + " " + text
								savedText: settings.tile_preset_speed_10_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetSpeed10.visible = true
								}
						  }
						  UiButton {
						      id: okPresetSpeed10ColorButton
								text: qsTr("OK")
								enabled: presetSpeed10ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_speed_10_color = presetSpeed10ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetInclination1EnabledAccordion
            title: qsTr("Preset Inclination 1")
            linkedBoolSetting: "tile_preset_inclination_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetInclination1Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetInclination1TextField
                        Accessible.name: presetInclination1EnabledAccordion.title + ", " + labelPresetInclination1Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_inclination_1_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetInclination1TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetInclination1OrderButton
                        text: qsTr("OK")
                        enabled: presetInclination1TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_1_order = presetInclination1TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination1Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination1ValueTextField
                        Accessible.name: presetInclination1EnabledAccordion.title + ", " + labelPresetInclination1Value.text + " " + text
                        savedText: settings.tile_preset_inclination_1_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination1ValueButton
                        text: qsTr("OK")
                        enabled: presetInclination1ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_1_value = presetInclination1ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination1Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination1LabelTextField
                        Accessible.name: presetInclination1EnabledAccordion.title + ", " + labelPresetInclination1Label.text + " " + text
                        savedText: settings.tile_preset_inclination_1_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination1LabelButton
                        text: qsTr("OK")
                        enabled: presetInclination1LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_1_label = presetInclination1LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetInclination1Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetInclination1
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetInclination1ColorTextField.text = colorPresetInclination1.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetInclination1ColorTextField
						      Accessible.name: presetInclination1EnabledAccordion.title + ", " + labelPresetInclination1Color.text + " " + text
								savedText: settings.tile_preset_inclination_1_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetInclination1.visible = true
								}
						  }
						  UiButton {
						      id: okPresetInclination1ColorButton
								text: qsTr("OK")
								enabled: presetInclination1ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_inclination_1_color = presetInclination1ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetInclination2EnabledAccordion
            title: qsTr("Preset Inclination 2")
            linkedBoolSetting: "tile_preset_inclination_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetInclination2Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetInclination2TextField
                        Accessible.name: presetInclination2EnabledAccordion.title + ", " + labelPresetInclination2Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_inclination_2_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetInclination2TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetInclination2OrderButton
                        text: qsTr("OK")
                        enabled: presetInclination2TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_2_order = presetInclination2TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination2Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination2ValueTextField
                        Accessible.name: presetInclination2EnabledAccordion.title + ", " + labelPresetInclination2Value.text + " " + text
                        savedText: settings.tile_preset_inclination_2_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination2ValueButton
                        text: qsTr("OK")
                        enabled: presetInclination2ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_2_value = presetInclination2ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination2Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination2LabelTextField
                        Accessible.name: presetInclination2EnabledAccordion.title + ", " + labelPresetInclination2Label.text + " " + text
                        savedText: settings.tile_preset_inclination_2_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination2LabelButton
                        text: qsTr("OK")
                        enabled: presetInclination2LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_2_label = presetInclination2LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
				RowLayout {
				    Label {
					     id: labelPresetInclination2Color
						  text: qsTr("color:")
						  wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
						  Layout.fillWidth: true
						  horizontalAlignment: Text.AlignRight
						  }
						ColorDialog {
						  id: colorPresetInclination2
						  title: qsTr("Please choose a color")
						  onAccepted: {
						      presetInclination2ColorTextField.text = colorPresetInclination2.color
							  }
						  onRejected: {

                    }
						}
					 SettingsTextField {
					     id: presetInclination2ColorTextField
					     Accessible.name: presetInclination2EnabledAccordion.title + ", " + labelPresetInclination2Color.text + " " + text
						  savedText: settings.tile_preset_inclination_2_color
						  Layout.fillHeight: false
						  Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
						  onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
						  onPressed: {
                              if(OS_VERSION !== "Android") colorPresetInclination2.visible = true
						  }
						}
					 UiButton {
					     id: okPresetInclination2ColorButton
						  text: qsTr("OK")
						  enabled: presetInclination2ColorTextField.dirty
						  Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
						  onClicked: {settings.tile_preset_inclination_2_color = presetInclination2ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						}
					}
        }
        AccordionCheckElement {
            id: presetInclination3EnabledAccordion
            title: qsTr("Preset Inclination 3")
            linkedBoolSetting: "tile_preset_inclination_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetInclination3Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetInclination3TextField
                        Accessible.name: presetInclination3EnabledAccordion.title + ", " + labelPresetInclination3Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_inclination_3_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetInclination3TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetInclination3OrderButton
                        text: qsTr("OK")
                        enabled: presetInclination3TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_3_order = presetInclination3TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination3Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination3ValueTextField
                        Accessible.name: presetInclination3EnabledAccordion.title + ", " + labelPresetInclination3Value.text + " " + text
                        savedText: settings.tile_preset_inclination_3_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination3ValueButton
                        text: qsTr("OK")
                        enabled: presetInclination3ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_3_value = presetInclination3ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination3Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination3LabelTextField
                        Accessible.name: presetInclination3EnabledAccordion.title + ", " + labelPresetInclination3Label.text + " " + text
                        savedText: settings.tile_preset_inclination_3_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination3LabelButton
                        text: qsTr("OK")
                        enabled: presetInclination3LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_3_label = presetInclination3LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetInclination3Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetInclination3
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetInclination3ColorTextField.text = colorPresetInclination3.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetInclination3ColorTextField
						      Accessible.name: presetInclination3EnabledAccordion.title + ", " + labelPresetInclination3Color.text + " " + text
								savedText: settings.tile_preset_inclination_3_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetInclination3.visible = true
								}
						  }
						  UiButton {
						      id: okPresetInclination3ColorButton
								text: qsTr("OK")
								enabled: presetInclination3ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_inclination_3_color = presetInclination3ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetInclination4EnabledAccordion
            title: qsTr("Preset Inclination 4")
            linkedBoolSetting: "tile_preset_inclination_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetInclination4Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetInclination4TextField
                        Accessible.name: presetInclination4EnabledAccordion.title + ", " + labelPresetInclination4Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_inclination_4_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetInclination4TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetInclination4OrderButton
                        text: qsTr("OK")
                        enabled: presetInclination4TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_4_order = presetInclination4TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination4Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination4ValueTextField
                        Accessible.name: presetInclination4EnabledAccordion.title + ", " + labelPresetInclination4Value.text + " " + text
                        savedText: settings.tile_preset_inclination_4_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination4ValueButton
                        text: qsTr("OK")
                        enabled: presetInclination4ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_4_value = presetInclination4ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination4Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination4LabelTextField
                        Accessible.name: presetInclination4EnabledAccordion.title + ", " + labelPresetInclination4Label.text + " " + text
                        savedText: settings.tile_preset_inclination_4_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination4LabelButton
                        text: qsTr("OK")
                        enabled: presetInclination4LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_4_label = presetInclination4LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
						}
					 RowLayout {
					     Label {
						      id: labelPresetInclination4Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetInclination4
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetInclination4ColorTextField.text = colorPresetInclination4.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetInclination4ColorTextField
						      Accessible.name: presetInclination4EnabledAccordion.title + ", " + labelPresetInclination4Color.text + " " + text
								savedText: settings.tile_preset_inclination_4_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetInclination4.visible = true
								}
						  }
						  UiButton {
						      id: okPresetInclination4ColorButton
								text: qsTr("OK")
								enabled: presetInclination4ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_inclination_4_color = presetInclination4ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }
        AccordionCheckElement {
            id: presetInclination5EnabledAccordion
            title: qsTr("Preset Inclination 5")
            linkedBoolSetting: "tile_preset_inclination_5_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        id: labelPresetInclination5Order
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetInclination5TextField
                        Accessible.name: presetInclination5EnabledAccordion.title + ", " + labelPresetInclination5Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_inclination_5_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetInclination5TextField.currentValue
                        }
                    }
                    UiButton {
                        id: okPresetInclination5OrderButton
                        text: qsTr("OK")
                        enabled: presetInclination5TextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_5_order = presetInclination5TextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination5Value
                        text: qsTr("value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination5ValueTextField
                        Accessible.name: presetInclination5EnabledAccordion.title + ", " + labelPresetInclination5Value.text + " " + text
                        savedText: settings.tile_preset_inclination_5_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination5ValueButton
                        text: qsTr("OK")
                        enabled: presetInclination5ValueTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_5_value = presetInclination5ValueTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetInclination5Label
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetInclination5LabelTextField
                        Accessible.name: presetInclination5EnabledAccordion.title + ", " + labelPresetInclination5Label.text + " " + text
                        savedText: settings.tile_preset_inclination_5_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                    }
                    UiButton {
                        id: okPresetInclination5LabelButton
                        text: qsTr("OK")
                        enabled: presetInclination5LabelTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_inclination_5_label = presetInclination5LabelTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
					 RowLayout {
					     Label {
						      id: labelPresetInclination5Color
								text: qsTr("color:")
								wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
								Layout.fillWidth: true
								horizontalAlignment: Text.AlignRight
								}
						  ColorDialog {
						      id: colorPresetInclination5
								title: qsTr("Please choose a color")
								onAccepted: {
								    presetInclination5ColorTextField.text = colorPresetInclination5.color
									}
								onRejected: {

                        }
						  }
						  SettingsTextField {
						      id: presetInclination5ColorTextField
						      Accessible.name: presetInclination5EnabledAccordion.title + ", " + labelPresetInclination5Color.text + " " + text
								savedText: settings.tile_preset_inclination_5_color
								Layout.fillHeight: false
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
								onPressed: {
                                    if(OS_VERSION !== "Android") colorPresetInclination5.visible = true
								}
						  }
						  UiButton {
						      id: okPresetInclination5ColorButton
								text: qsTr("OK")
								enabled: presetInclination5ColorTextField.dirty
								Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
								onClicked: {settings.tile_preset_inclination_5_color = presetInclination5ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
						  }
					 }
            }
        }       
        AccordionCheckElement {
            id: presetPowerZone1EnabledAccordion
            title: qsTr("Preset Power Zone 1")
            linkedBoolSetting: "tile_preset_powerzone_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone1OrderTextField
                        Accessible.name: presetPowerZone1EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_1_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone1OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone1OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_1_order = presetPowerZone1OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone1Value
                        Accessible.name: presetPowerZone1EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_1_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone1Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_1_value = parseFloat(presetPowerZone1Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone1Label
                        Accessible.name: presetPowerZone1EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_1_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone1Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_1_label = presetPowerZone1Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone1Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone1
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone1ColorTextField.text = colorPresetPowerzone1.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone1ColorTextField
                        Accessible.name: presetPowerZone1EnabledAccordion.title + ", " + labelPresetPowerzone1Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_1_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone1.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone1ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone1ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_1_color = presetPowerzone1ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }                
            }
        }

        AccordionCheckElement {
            id: presetPowerZone2EnabledAccordion
            title: qsTr("Preset Power Zone 2")
            linkedBoolSetting: "tile_preset_powerzone_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone2OrderTextField
                        Accessible.name: presetPowerZone2EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_2_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone2OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone2OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_2_order = presetPowerZone2OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone2Value
                        Accessible.name: presetPowerZone2EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_2_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone2Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_2_value = parseFloat(presetPowerZone2Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone2Label
                        Accessible.name: presetPowerZone2EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_2_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone2Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_2_label = presetPowerZone2Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone2Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone2
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone2ColorTextField.text = colorPresetPowerzone2.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone2ColorTextField
                        Accessible.name: presetPowerZone2EnabledAccordion.title + ", " + labelPresetPowerzone2Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_2_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone2.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone2ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone2ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_2_color = presetPowerzone2ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }                
            }
        }

        AccordionCheckElement {
            id: presetPowerZone3EnabledAccordion
            title: qsTr("Preset Power Zone 3")
            linkedBoolSetting: "tile_preset_powerzone_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone3OrderTextField
                        Accessible.name: presetPowerZone3EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_3_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone3OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone3OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_3_order = presetPowerZone3OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone3Value
                        Accessible.name: presetPowerZone3EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_3_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone3Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_3_value = parseFloat(presetPowerZone3Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone3Label
                        Accessible.name: presetPowerZone3EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_3_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone3Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_3_label = presetPowerZone3Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone3Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone3
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone3ColorTextField.text = colorPresetPowerzone3.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone3ColorTextField
                        Accessible.name: presetPowerZone3EnabledAccordion.title + ", " + labelPresetPowerzone3Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_3_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone3.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone3ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone3ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_3_color = presetPowerzone3ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }                
            }
        }

        AccordionCheckElement {
            id: presetPowerZone4EnabledAccordion
            title: qsTr("Preset Power Zone 4")
            linkedBoolSetting: "tile_preset_powerzone_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone4OrderTextField
                        Accessible.name: presetPowerZone4EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_4_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone4OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone4OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_4_order = presetPowerZone4OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone4Value
                        Accessible.name: presetPowerZone4EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_4_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone4Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_4_value = parseFloat(presetPowerZone4Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone4Label
                        Accessible.name: presetPowerZone4EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_4_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone4Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_4_label = presetPowerZone4Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone4Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone4
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone4ColorTextField.text = colorPresetPowerzone4.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone4ColorTextField
                        Accessible.name: presetPowerZone4EnabledAccordion.title + ", " + labelPresetPowerzone4Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_4_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone4.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone4ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone4ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_4_color = presetPowerzone4ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: presetPowerZone5EnabledAccordion
            title: qsTr("Preset Power Zone 5")
            linkedBoolSetting: "tile_preset_powerzone_5_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone5OrderTextField
                        Accessible.name: presetPowerZone5EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_5_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone5OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone5OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_5_order = presetPowerZone5OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone5Value
                        Accessible.name: presetPowerZone5EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_5_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone5Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_5_value = parseFloat(presetPowerZone5Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone5Label
                        Accessible.name: presetPowerZone5EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_5_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone5Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_5_label = presetPowerZone5Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone5Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone5
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone5ColorTextField.text = colorPresetPowerzone5.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone5ColorTextField
                        Accessible.name: presetPowerZone5EnabledAccordion.title + ", " + labelPresetPowerzone5Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_5_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone5.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone5ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone5ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_5_color = presetPowerzone5ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: presetPowerZone6EnabledAccordion
            title: qsTr("Preset Power Zone 6")
            linkedBoolSetting: "tile_preset_powerzone_6_enabled"
            settings: settingsTilesPane.settings
            card: true
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone6OrderTextField
                        Accessible.name: presetPowerZone6EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_6_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone6OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone6OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_6_order = presetPowerZone6OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone6Value
                        Accessible.name: presetPowerZone6EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_6_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone6Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_6_value = parseFloat(presetPowerZone6Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone6Label
                        Accessible.name: presetPowerZone6EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_6_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone6Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_6_label = presetPowerZone6Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone6Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone6
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone6ColorTextField.text = colorPresetPowerzone6.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone6ColorTextField
                        Accessible.name: presetPowerZone6EnabledAccordion.title + ", " + labelPresetPowerzone6Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_6_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone6.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone6ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone6ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_6_color = presetPowerzone6ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: presetPowerZone7EnabledAccordion
            title: qsTr("Preset Power Zone 7")
            linkedBoolSetting: "tile_preset_powerzone_7_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Power zone presets allow quick access to specific training zones with customizable labels and values.")
            accordionContent: ColumnLayout {
                spacing: 10
                RowLayout {
                    Label {
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: presetPowerZone7OrderTextField
                        Accessible.name: presetPowerZone7EnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_preset_powerzone_7_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: {
                            displayText = presetPowerZone7OrderTextField.currentValue
                        }
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone7OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_7_order = presetPowerZone7OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("zone value:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone7Value
                        Accessible.name: presetPowerZone7EnabledAccordion.title + ", " + qsTr("zone value:") + " " + text
                        savedText: settings.tile_preset_powerzone_7_value
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        validator: DoubleValidator {bottom: 1; top: 7;}
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone7Value.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_7_value = parseFloat(presetPowerZone7Value.text); toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        text: qsTr("label:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    SettingsTextField {
                        id: presetPowerZone7Label
                        Accessible.name: presetPowerZone7EnabledAccordion.title + ", " + qsTr("label:") + " " + text
                        savedText: settings.tile_preset_powerzone_7_label
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        text: qsTr("OK")
                        enabled: presetPowerZone7Label.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_7_label = presetPowerZone7Label.text; toast.show(qsTr("Setting saved!")); }
                    }
                }
                RowLayout {
                    Label {
                        id: labelPresetPowerzone7Color
                        text: qsTr("color:")
                        wrapMode: window.ui.modern ? Text.WordWrap : Text.NoWrap
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                    }
                    ColorDialog {
                        id: colorPresetPowerzone7
                        title: qsTr("Please choose a color")
                        onAccepted: {
                            presetPowerzone7ColorTextField.text = colorPresetPowerzone7.color
                        }
                        onRejected: {}
                    }
                    SettingsTextField {
                        id: presetPowerzone7ColorTextField
                        Accessible.name: presetPowerZone7EnabledAccordion.title + ", " + labelPresetPowerzone7Color.text + " " + text
                        savedText: settings.tile_preset_powerzone_7_color
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        onPressed: {
                            if(OS_VERSION !== "Android") colorPresetPowerzone7.visible = true
                        }
                    }
                    UiButton {
                        id: okPresetPowerzone7ColorButton
                        text: qsTr("OK")
                        enabled: presetPowerzone7ColorTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: {settings.tile_preset_powerzone_7_color = presetPowerzone7ColorTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: hrTimeInZone1EnabledAccordion
            title: qsTr("Heart Rate Time in Zone 1+")
            linkedBoolSetting: "tile_hr_time_in_zone_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heart rate Zone 1 or higher during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHrTimeInZone1Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: hrTimeInZone1OrderTextField
                    Accessible.name: hrTimeInZone1EnabledAccordion.title + ", " + labelHrTimeInZone1Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_hr_time_in_zone_1_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = hrTimeInZone1OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHrTimeInZone1OrderButton
                    text: qsTr("OK")
                    enabled: hrTimeInZone1OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_hr_time_in_zone_1_order = hrTimeInZone1OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: hrTimeInZone2EnabledAccordion
            title: qsTr("Heart Rate Time in Zone 2+")
            linkedBoolSetting: "tile_hr_time_in_zone_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heart rate Zone 2 or higher during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHrTimeInZone2Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: hrTimeInZone2OrderTextField
                    Accessible.name: hrTimeInZone2EnabledAccordion.title + ", " + labelHrTimeInZone2Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_hr_time_in_zone_2_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = hrTimeInZone2OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHrTimeInZone2OrderButton
                    text: qsTr("OK")
                    enabled: hrTimeInZone2OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_hr_time_in_zone_2_order = hrTimeInZone2OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: hrTimeInZone3EnabledAccordion
            title: qsTr("Heart Rate Time in Zone 3+")
            linkedBoolSetting: "tile_hr_time_in_zone_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heart rate Zone 3 or higher during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHrTimeInZone3Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: hrTimeInZone3OrderTextField
                    Accessible.name: hrTimeInZone3EnabledAccordion.title + ", " + labelHrTimeInZone3Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_hr_time_in_zone_3_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = hrTimeInZone3OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHrTimeInZone3OrderButton
                    text: qsTr("OK")
                    enabled: hrTimeInZone3OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_hr_time_in_zone_3_order = hrTimeInZone3OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: hrTimeInZone4EnabledAccordion
            title: qsTr("Heart Rate Time in Zone 4+")
            linkedBoolSetting: "tile_hr_time_in_zone_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heart rate Zone 4 or higher during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHrTimeInZone4Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: hrTimeInZone4OrderTextField
                    Accessible.name: hrTimeInZone4EnabledAccordion.title + ", " + labelHrTimeInZone4Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_hr_time_in_zone_4_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = hrTimeInZone4OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHrTimeInZone4OrderButton
                    text: qsTr("OK")
                    enabled: hrTimeInZone4OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_hr_time_in_zone_4_order = hrTimeInZone4OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: hrTimeInZone5EnabledAccordion
            title: qsTr("Heart Rate Time in Zone 5+")
            linkedBoolSetting: "tile_hr_time_in_zone_5_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heart rate Zone 5 or higher during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHrTimeInZone5Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: hrTimeInZone5OrderTextField
                    Accessible.name: hrTimeInZone5EnabledAccordion.title + ", " + labelHrTimeInZone5Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_hr_time_in_zone_5_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = hrTimeInZone5OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHrTimeInZone5OrderButton
                    text: qsTr("OK")
                    enabled: hrTimeInZone5OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_hr_time_in_zone_5_order = hrTimeInZone5OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        // Modern look: a card with a switch like the tiles around it (the checkbox and the note
        // below lay on the page with no frame, the title cut short). Made only while the look is on;
        // the margins of a card are set here, a Loader does not pass on those of its item
        Loader {
            active: window.ui.modern
            visible: active
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.bottomMargin: 4
            sourceComponent: AccordionCheckElement {
                title: qsTr("Show individual zone times (instead of cumulative)")
                linkedBoolSetting: "tile_hr_time_in_zone_individual_mode"
                settings: settingsTilesPane.settings
                card: true
                description: qsTr("When enabled, each zone shows only the time spent in that specific zone. When disabled (default), each zone shows cumulative time spent in that zone or higher.")
            }
        }

        RowLayout {
            visible: !window.ui.modern
            spacing: 10
            Layout.fillWidth: true

            // IndicatorOnlySwitch, not a plain SwitchDelegate as the tile titles around it: this title
            // is longer, and a plain SwitchDelegate keeps a title on one line (cut short on an iPhone),
            // IndicatorOnlySwitch wraps it
            IndicatorOnlySwitch {
                id: hrTimeInZoneIndividualModeDelegate
                text: qsTr("Show individual zone times (instead of cumulative)")
                // Screen reader: the press action of the tile titles around it (AccordionCheckElement)
                Accessible.name: text
                Accessible.checkable: true
                Accessible.checked: checked
                Accessible.onPressAction: {
                    checked = !checked
                    clicked()
                }
                spacing: 0
                bottomPadding: 0
                topPadding: 0
                rightPadding: 0
                leftPadding: 0
                clip: false
                Layout.fillWidth: true
                checked: settings.tile_hr_time_in_zone_individual_mode
                onClicked: {
                    settings.tile_hr_time_in_zone_individual_mode = checked
                    toast.show(qsTr("Setting saved!"))
                }
            }
        }

        Label {
            visible: !window.ui.modern
            text: qsTr("When enabled, each zone shows only the time spent in that specific zone. When disabled (default), each zone shows cumulative time spent in that zone or higher.")
            font.bold: true
            font.italic: true
            font.pixelSize: window.fontHint
            bottomPadding: window.hintGap
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            verticalAlignment: Text.AlignVCenter
            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
            Layout.fillWidth: true
            color: Material.color(Material.Orange)
        }

        AccordionCheckElement {
            id: coreTemperatureAccordion
            title: qsTr("Core Temperature")
            linkedBoolSetting: "tile_coretemperature_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Shows Core, Body Temperature and Heat Strain Index from a Core Temperature sensor.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelcoretemperatureOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: coretemperatureOrderTextField
                    Accessible.name: coreTemperatureAccordion.title + ", " + labelcoretemperatureOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_coretemperature_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = coretemperatureOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okcoretemperatureOrderButton
                    text: qsTr("OK")
                    enabled: coretemperatureOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_coretemperature_order = coretemperatureOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: heatTimeInZone1EnabledAccordion
            title: qsTr("Heat Time in Zone 1")
            linkedBoolSetting: "tile_heat_time_in_zone_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heat Zone 1 during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHeatTimeInZone1Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: heatTimeInZone1OrderTextField
                    Accessible.name: heatTimeInZone1EnabledAccordion.title + ", " + labelHeatTimeInZone1Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_heat_time_in_zone_1_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = heatTimeInZone1OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHeatTimeInZone1OrderButton
                    text: qsTr("OK")
                    enabled: heatTimeInZone1OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_heat_time_in_zone_1_order = heatTimeInZone1OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: heatTimeInZone2EnabledAccordion
            title: qsTr("Heat Time in Zone 2")
            linkedBoolSetting: "tile_heat_time_in_zone_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heat Zone 2 during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHeatTimeInZone2Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: heatTimeInZone2OrderTextField
                    Accessible.name: heatTimeInZone2EnabledAccordion.title + ", " + labelHeatTimeInZone2Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_heat_time_in_zone_2_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = heatTimeInZone2OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHeatTimeInZone2OrderButton
                    text: qsTr("OK")
                    enabled: heatTimeInZone2OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_heat_time_in_zone_2_order = heatTimeInZone2OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: heatTimeInZone3EnabledAccordion
            title: qsTr("Heat Time in Zone 3")
            linkedBoolSetting: "tile_heat_time_in_zone_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heat Zone 3 during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHeatTimeInZone3Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: heatTimeInZone3OrderTextField
                    Accessible.name: heatTimeInZone3EnabledAccordion.title + ", " + labelHeatTimeInZone3Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_heat_time_in_zone_3_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = heatTimeInZone3OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHeatTimeInZone3OrderButton
                    text: qsTr("OK")
                    enabled: heatTimeInZone3OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_heat_time_in_zone_3_order = heatTimeInZone3OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: heatTimeInZone4EnabledAccordion
            title: qsTr("Heat Time in Zone 4")
            linkedBoolSetting: "tile_heat_time_in_zone_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Displays total time spent in heat Zone 4 during the session.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelHeatTimeInZone4Order
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: heatTimeInZone4OrderTextField
                    Accessible.name: heatTimeInZone4EnabledAccordion.title + ", " + labelHeatTimeInZone4Order.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_heat_time_in_zone_4_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = heatTimeInZone4OrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okHeatTimeInZone4OrderButton
                    text: qsTr("OK")
                    enabled: heatTimeInZone4OrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_heat_time_in_zone_4_order = heatTimeInZone4OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: autoVirtualShiftingCruiseEnabledAccordion
            title: qsTr("Auto Virtual Shifting Cruise")
            linkedBoolSetting: "tile_auto_virtual_shifting_cruise_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Button tile to switch automatic virtual shifting to Cruise profile.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: autoVirtualShiftingCruiseOrderTextField
                    Accessible.name: autoVirtualShiftingCruiseEnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_auto_virtual_shifting_cruise_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = autoVirtualShiftingCruiseOrderTextField.currentValue
                     }
                }
                UiButton {
                    text: qsTr("OK")
                    enabled: autoVirtualShiftingCruiseOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_auto_virtual_shifting_cruise_order = autoVirtualShiftingCruiseOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: autoVirtualShiftingClimbEnabledAccordion
            title: qsTr("Auto Virtual Shifting Climb")
            linkedBoolSetting: "tile_auto_virtual_shifting_climb_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Button tile to switch automatic virtual shifting to Climb profile.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: autoVirtualShiftingClimbOrderTextField
                    Accessible.name: autoVirtualShiftingClimbEnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_auto_virtual_shifting_climb_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = autoVirtualShiftingClimbOrderTextField.currentValue
                     }
                }
                UiButton {
                    text: qsTr("OK")
                    enabled: autoVirtualShiftingClimbOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_auto_virtual_shifting_climb_order = autoVirtualShiftingClimbOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: autoVirtualShiftingSprintEnabledAccordion
            title: qsTr("Auto Virtual Shifting Sprint")
            linkedBoolSetting: "tile_auto_virtual_shifting_sprint_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Button tile to switch automatic virtual shifting to Sprint profile.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: autoVirtualShiftingSprintOrderTextField
                    Accessible.name: autoVirtualShiftingSprintEnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_auto_virtual_shifting_sprint_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = autoVirtualShiftingSprintOrderTextField.currentValue
                     }
                }
                UiButton {
                    text: qsTr("OK")
                    enabled: autoVirtualShiftingSprintOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_auto_virtual_shifting_sprint_order = autoVirtualShiftingSprintOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: powerAvgEnabledAccordion
            title: qsTr("Power Averaging")
            linkedBoolSetting: "tile_power_avg_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Button tile to cycle through power averaging modes: Off, 3s avg (harmonic), 5s avg (harmonic). Tap to cycle between modes. Only for bikes.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: powerAvgOrderTextField
                    Accessible.name: powerAvgEnabledAccordion.title + ", " + qsTr("order index:") + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_power_avg_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = powerAvgOrderTextField.currentValue
                     }
                }
                UiButton {
                    text: qsTr("OK")
                    enabled: powerAvgOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_power_avg_order = powerAvgOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: hrvEnabledAccordion
            title: qsTr("HRV (Heart Rate Variability)")
            linkedBoolSetting: "tile_hrv_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("Shows Heart Rate Variability (HRV) from a compatible heart rate belt. Displays RMSSD value in milliseconds.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelhrvOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: hrvOrderTextField
                    Accessible.name: hrvEnabledAccordion.title + ", " + labelhrvOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_hrv_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = hrvOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okhrvOrderButton
                    text: qsTr("OK")
                    enabled: hrvOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_hrv_order = hrvOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: blackScreenEnabledAccordion
            title: qsTr("Black screen")
            linkedBoolSetting: "tile_black_screen_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("A button tile that covers QZ with a black layer during a workout, for OLED screens. Press and hold anywhere for 1.5 seconds to remove it; it also goes away on Stop and at the end of a training program.")
            accordionContent: RowLayout {
                spacing: 10
                Label {
                    id: labelblackScreenOrder
                    text: qsTr("order index:")
                    wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                    Layout.fillWidth: true
                    horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                }
                UiComboBox {
                    id: blackScreenOrderTextField
                    Accessible.name: blackScreenEnabledAccordion.title + ", " + labelblackScreenOrder.text + " " + displayText
                    model: rootItem.tile_order
                    savedText: settings.tile_black_screen_order
                    Layout.fillHeight: false
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onActivated: {
                        displayText = blackScreenOrderTextField.currentValue
                     }
                }
                UiButton {
                    id: okblackScreenOrderButton
                    text: qsTr("OK")
                    enabled: blackScreenOrderTextField.dirty
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    onClicked: {settings.tile_black_screen_order = blackScreenOrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                }
            }
        }

        AccordionCheckElement {
            id: chart1EnabledAccordion
            title: qsTr("Chart 1")
            linkedBoolSetting: "tile_chart_1_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("A chart of the last minutes of one metric. Watt and Heart are drawn in the colors of their zones, the target of the workout as a dashed line.")
            accordionContent: ColumnLayout {
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart1Order
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart1OrderTextField
                        Accessible.name: chart1EnabledAccordion.title + ", " + labelchart1Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_chart_1_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart1OrderButton
                        text: qsTr("OK")
                        enabled: chart1OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_1_order = chart1OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart1Metric
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Metric:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart1MetricTextField
                        Accessible.name: chart1EnabledAccordion.title + ", " + labelchart1Metric.text + " " + displayText
                        model: ["watt", "heart", "cadence", "speed", "inclination", "resistance", "peloton_resistance"]
                        labels: settingsTilesPane.chartMetricLabels
                        savedText: settings.tile_chart_1_metric
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart1MetricButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart1MetricButton
                        text: qsTr("OK")
                        enabled: chart1MetricTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_1_metric = chart1MetricTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart1Style
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Chart style:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart1StyleTextField
                        Accessible.name: chart1EnabledAccordion.title + ", " + labelchart1Style.text + " " + displayText
                        model: ["curve", "full"]
                        labels: settingsTilesPane.chartStyleLabels
                        savedText: settings.tile_chart_1_style
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart1StyleButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart1StyleButton
                        text: qsTr("OK")
                        enabled: chart1StyleTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_1_style = chart1StyleTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart1Minutes
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Minutes shown (all chart tiles):")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart1MinutesTextField
                        Accessible.name: chart1EnabledAccordion.title + ", " + labelchart1Minutes.text + " " + displayText
                        model: ["3", "5", "10", "20"]
                        savedText: settings.tile_chart_minutes
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart1MinutesButton
                        text: qsTr("OK")
                        enabled: chart1MinutesTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_minutes = chart1MinutesTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: chart2EnabledAccordion
            title: qsTr("Chart 2")
            linkedBoolSetting: "tile_chart_2_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("A chart of the last minutes of one metric. Watt and Heart are drawn in the colors of their zones, the target of the workout as a dashed line.")
            accordionContent: ColumnLayout {
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart2Order
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart2OrderTextField
                        Accessible.name: chart2EnabledAccordion.title + ", " + labelchart2Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_chart_2_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart2OrderButton
                        text: qsTr("OK")
                        enabled: chart2OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_2_order = chart2OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart2Metric
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Metric:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart2MetricTextField
                        Accessible.name: chart2EnabledAccordion.title + ", " + labelchart2Metric.text + " " + displayText
                        model: ["watt", "heart", "cadence", "speed", "inclination", "resistance", "peloton_resistance"]
                        labels: settingsTilesPane.chartMetricLabels
                        savedText: settings.tile_chart_2_metric
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart2MetricButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart2MetricButton
                        text: qsTr("OK")
                        enabled: chart2MetricTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_2_metric = chart2MetricTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart2Style
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Chart style:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart2StyleTextField
                        Accessible.name: chart2EnabledAccordion.title + ", " + labelchart2Style.text + " " + displayText
                        model: ["curve", "full"]
                        labels: settingsTilesPane.chartStyleLabels
                        savedText: settings.tile_chart_2_style
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart2StyleButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart2StyleButton
                        text: qsTr("OK")
                        enabled: chart2StyleTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_2_style = chart2StyleTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart2Minutes
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Minutes shown (all chart tiles):")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart2MinutesTextField
                        Accessible.name: chart2EnabledAccordion.title + ", " + labelchart2Minutes.text + " " + displayText
                        model: ["3", "5", "10", "20"]
                        savedText: settings.tile_chart_minutes
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart2MinutesButton
                        text: qsTr("OK")
                        enabled: chart2MinutesTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_minutes = chart2MinutesTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: chart3EnabledAccordion
            title: qsTr("Chart 3")
            linkedBoolSetting: "tile_chart_3_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("A chart of the last minutes of one metric. Watt and Heart are drawn in the colors of their zones, the target of the workout as a dashed line.")
            accordionContent: ColumnLayout {
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart3Order
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart3OrderTextField
                        Accessible.name: chart3EnabledAccordion.title + ", " + labelchart3Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_chart_3_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart3OrderButton
                        text: qsTr("OK")
                        enabled: chart3OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_3_order = chart3OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart3Metric
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Metric:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart3MetricTextField
                        Accessible.name: chart3EnabledAccordion.title + ", " + labelchart3Metric.text + " " + displayText
                        model: ["watt", "heart", "cadence", "speed", "inclination", "resistance", "peloton_resistance"]
                        labels: settingsTilesPane.chartMetricLabels
                        savedText: settings.tile_chart_3_metric
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart3MetricButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart3MetricButton
                        text: qsTr("OK")
                        enabled: chart3MetricTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_3_metric = chart3MetricTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart3Style
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Chart style:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart3StyleTextField
                        Accessible.name: chart3EnabledAccordion.title + ", " + labelchart3Style.text + " " + displayText
                        model: ["curve", "full"]
                        labels: settingsTilesPane.chartStyleLabels
                        savedText: settings.tile_chart_3_style
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart3StyleButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart3StyleButton
                        text: qsTr("OK")
                        enabled: chart3StyleTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_3_style = chart3StyleTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart3Minutes
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Minutes shown (all chart tiles):")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart3MinutesTextField
                        Accessible.name: chart3EnabledAccordion.title + ", " + labelchart3Minutes.text + " " + displayText
                        model: ["3", "5", "10", "20"]
                        savedText: settings.tile_chart_minutes
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart3MinutesButton
                        text: qsTr("OK")
                        enabled: chart3MinutesTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_minutes = chart3MinutesTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }

        AccordionCheckElement {
            id: chart4EnabledAccordion
            title: qsTr("Chart 4")
            linkedBoolSetting: "tile_chart_4_enabled"
            settings: settingsTilesPane.settings
            card: true
            description: qsTr("A chart of the last minutes of one metric. Watt and Heart are drawn in the colors of their zones, the target of the workout as a dashed line.")
            accordionContent: ColumnLayout {
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart4Order
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("order index:")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart4OrderTextField
                        Accessible.name: chart4EnabledAccordion.title + ", " + labelchart4Order.text + " " + displayText
                        model: rootItem.tile_order
                        savedText: settings.tile_chart_4_order
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart4OrderButton
                        text: qsTr("OK")
                        enabled: chart4OrderTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_4_order = chart4OrderTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart4Metric
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Metric:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart4MetricTextField
                        Accessible.name: chart4EnabledAccordion.title + ", " + labelchart4Metric.text + " " + displayText
                        model: ["watt", "heart", "cadence", "speed", "inclination", "resistance", "peloton_resistance"]
                        labels: settingsTilesPane.chartMetricLabels
                        savedText: settings.tile_chart_4_metric
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart4MetricButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart4MetricButton
                        text: qsTr("OK")
                        enabled: chart4MetricTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_4_metric = chart4MetricTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart4Style
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Chart style:")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    ValueComboBox {
                        id: chart4StyleTextField
                        Accessible.name: chart4EnabledAccordion.title + ", " + labelchart4Style.text + " " + displayText
                        model: ["curve", "full"]
                        labels: settingsTilesPane.chartStyleLabels
                        savedText: settings.tile_chart_4_style
                        fitWidestItem: true
                        Layout.maximumWidth: settingsTilesPane.chartListMaxWidth(this, okchart4StyleButton)
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                    }
                    UiButton {
                        id: okchart4StyleButton
                        text: qsTr("OK")
                        enabled: chart4StyleTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_4_style = chart4StyleTextField.value; toast.show(qsTr("Setting saved!")); }
                    }
                }
                UiSettingsRow {
                    spacing: 10
                    Label {
                        id: labelchart4Minutes
                        Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                        text: qsTr("Minutes shown (all chart tiles):")
                        wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                        Layout.fillWidth: true
                        horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
                    }
                    UiComboBox {
                        id: chart4MinutesTextField
                        Accessible.name: chart4EnabledAccordion.title + ", " + labelchart4Minutes.text + " " + displayText
                        model: ["3", "5", "10", "20"]
                        savedText: settings.tile_chart_minutes
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onActivated: displayText = currentValue
                    }
                    UiButton {
                        id: okchart4MinutesButton
                        text: qsTr("OK")
                        enabled: chart4MinutesTextField.dirty
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: { settings.tile_chart_minutes = chart4MinutesTextField.displayText; toast.show(qsTr("Setting saved!")); }
                    }
                }
            }
        }
    }
}
