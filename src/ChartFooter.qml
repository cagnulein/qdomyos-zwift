import QtQuick 2.7

Item {
    id: chartFooter
    anchors.fill: parent
    // The page of the chart is loaded when the chart can be shown for the first time (a program with targets is open),
    // not at every start of QZ. So the first tap on the chart button finds it ready. Loaded once, it stays
    readonly property bool available: window.rootReady && rootItem.chartIconVisible
    property bool needed: false
    onAvailableChanged: if (available) needed = true
    Component.onCompleted: if (available) needed = true

    Loader {
        anchors.fill: parent
        active: chartFooter.needed
        source: CHARTJS ? "ChartFooterInnerJS.qml":"ChartFooterInnerNoJS.qml"
    }
}
