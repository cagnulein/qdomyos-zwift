import QtQuick 2.7
import QtQuick.Layouts 1.3

// The last row of a settings page: brings up the settings MachineFilter.qml left out, and puts them away again.
// The button has the width of the column at once, not from its layout: the height of a wrapped label follows the width,
// and one that changed while the column was laid out made Qt lay it out again (QTBUG-86371, fixed in 5.15.7)
Item {
    id: row
    property var filter
    visible: filter.current !== "all"
    implicitHeight: button.implicitHeight
    Layout.fillWidth: true
    Layout.topMargin: 8

    UiButton {
        id: button
        width: row.parent ? row.parent.width : 0
        wrapsText: true
        wrapsScaled: true
        text: row.filter.othersShown ? qsTr("Hide settings for other machines") : qsTr("Show settings for other machines")
        onClicked: row.filter.othersShown = !row.filter.othersShown
    }
}
