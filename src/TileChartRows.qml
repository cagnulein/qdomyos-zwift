import QtQuick 2.12
import QtQuick.Layouts 1.12
import QtQuick.Controls 2.15

// The chart of a tile in its section of the tile settings: the style ("off", "curve", "full") and, with a chart on
// any tile, the minutes shown, which are one setting for all the tiles. The texts and the settings are those of the page
// (settings-tiles.qml): the search of the settings looks for them there
ColumnLayout {
    id: rows

    // the page: chartStyleLabel, chartStyleLabels, chartMinutesLabel, chartMinutes
    property var page: null
    // the title of the section, for a screen reader
    property string tileTitle
    // the stored values
    property string style: "off"
    property int minutes: 5
    // In every section, also in that of a tile without a chart: the search of the settings opens the first one
    property bool minutesShown: false
    signal styleSaved(string value)
    signal minutesSaved(int value)

    Layout.fillWidth: true
    spacing: 0

    // Classic look: a list as wide as its longest value (fitWidestItem), but it leaves the longest word of its
    // label and the OK button their room. Modern look: no limit here, UiComboBox and UiSettingsRow size it
    function listMaxWidth(list, okButton) {
        var row = list.parent
        return window.ui.modern || !row ? Number.POSITIVE_INFINITY
                                        : Math.max(120, row.width - row.wordWidth - okButton.implicitWidth - 2 * row.spacing)
    }

    UiSettingsRow {
        spacing: 10
        Label {
            id: styleLabel
            Layout.columnSpan: parent.stackedRow ? parent.columns : 1
            text: rows.page ? rows.page.chartStyleLabel : ""
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
            horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
        }
        ValueComboBox {
            id: styleList
            Accessible.name: rows.tileTitle + ", " + styleLabel.text + " " + displayText
            model: ["off", "curve", "full"]
            labels: rows.page ? rows.page.chartStyleLabels : ({})
            savedText: rows.style
            fitWidestItem: true
            Layout.maximumWidth: rows.listMaxWidth(styleList, okStyleButton)
            Layout.fillHeight: false
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
        }
        UiButton {
            id: okStyleButton
            text: qsTranslate("settings-tiles", "OK")
            enabled: styleList.dirty
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            onClicked: rows.styleSaved(styleList.value)
        }
    }

    UiSettingsRow {
        visible: rows.minutesShown
        spacing: 10
        Label {
            id: minutesLabel
            Layout.columnSpan: parent.stackedRow ? parent.columns : 1
            text: rows.page ? rows.page.chartMinutesLabel : ""
            wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
            Layout.fillWidth: true
            horizontalAlignment: window.ui.modern ? Text.AlignLeft : Text.AlignRight
        }
        UiComboBox {
            id: minutesList
            Accessible.name: rows.tileTitle + ", " + minutesLabel.text + " " + displayText
            model: rows.page ? rows.page.chartMinutes : []
            savedText: rows.minutes
            Layout.fillHeight: false
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            onActivated: displayText = currentValue
        }
        UiButton {
            id: okMinutesButton
            text: qsTranslate("settings-tiles", "OK")
            enabled: minutesList.dirty
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            onClicked: rows.minutesSaved(parseInt(minutesList.displayText))
        }
    }
}
