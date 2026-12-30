import QtQuick 2.7

Item {
    id: chartFooter
    anchors.fill: parent
    // The page of the chart is loaded when the chart is shown for the first time, not at every start of QZ with
    // the chart hidden. It asks QZ for the whole workout then. Hidden again, it stays
    property bool shown: false
    onVisibleChanged: if (visible) shown = true
    Component.onCompleted: if (visible) shown = true

    Loader {
        anchors.fill: parent
        active: chartFooter.shown
        source: CHARTJS ? "ChartFooterInnerJS.qml":"ChartFooterInnerNoJS.qml"
    }
}
