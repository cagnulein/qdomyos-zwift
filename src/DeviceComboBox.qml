import QtQuick 2.15

// List of the Bluetooth devices found (equipment, heart rate belt, sensors). Opening it starts a
// search, so a device just switched on no longer needs "Refresh Devices List" and a second opening.
// rootItem.bluetoothDevices is sorted by signal, so while the list is open the devices found are
// added at the end and the rows stay where they are: a row must not move away from under the finger.
// The list is made again, sorted, at the next opening.
// recognizedFirst (the lists of the fitness machine): the machines QZ recognizes from their Bluetooth name come
// first, each with what it is recognized as under its name, then the other devices under a header.
ValueComboBox {
    id: control

    textRole: "name"
    valueRole: "name"
    model: ListModel {
        id: rows
    }

    // rootItem appears after the window is built
    readonly property var found: typeof rootItem !== "undefined" && rootItem ? rootItem.bluetoothDevices : []

    // The lists of the fitness machine (setup, Manual Device, gym mode); not the heart rate and sensor lists
    property bool recognizedFirst: false
    noteRole: recognizedFirst ? "note" : ""
    sectionRole: recognizedFirst ? "section" : ""
    readonly property var recognizedAs: ({
        "bike": qsTr("recognized as a bike"),
        "treadmill": qsTr("recognized as a treadmill"),
        "elliptical": qsTr("recognized as an elliptical"),
        "rower": qsTr("recognized as a rower"),
        "stairclimber": qsTr("recognized as a stair climber"),
        "jumprope": qsTr("recognized as a jump rope")
    })
    readonly property string otherDevicesHeader: qsTr("All other Bluetooth devices found")

    // A row of the list: its note, what a device found over Bluetooth ("Name (80%)") is recognized as
    function rowOf(entry) {
        var kind = recognizedFirst && entry.endsWith("%)") && typeof rootItem !== "undefined" && rootItem
            ? rootItem.recognizedMachine(deviceName(entry)) : ""
        return { "name": entry, "note": kind !== "" ? recognizedAs[kind] : "", "section": "" }
    }

    // "Name (80%)" -> "Name": the signal of a device changes between two lists. Only the signal is
    // cut: "Name (DirCon)" is another entry than the same name found over Bluetooth
    function deviceName(row) {
        var bracket = row.lastIndexOf(" (")
        return bracket < 0 || !row.endsWith("%)") ? row : row.substring(0, bracket)
    }

    // rows.clear() sets currentIndex to -1: the row of the value is set again, so the list shows it
    // chosen and Enter without a highlighted row takes it, as with the model of the plain ComboBox
    // Rows of rootItem.bluetoothDevices this list does not show (the Gym mode window: "Disabled", "Wifi")
    property var hidden: []

    function fill() {
        rows.clear()
        var shown = []
        for (var i = 0; i < found.length; ++i) {
            if (hidden.indexOf(found[i]) < 0)
                shown.push(rowOf(found[i]))
        }
        // recognizedFirst: "Disabled", "Wifi" and the DirCon machines as before, then the machines recognized, then
        // the other devices under the header (only with a machine recognized), each in the order of the signal
        if (recognizedFirst) {
            var top = [], machines = [], others = []
            for (var k = 0; k < shown.length; ++k) {
                if (!shown[k].name.endsWith("%)"))
                    top.push(shown[k])
                else if (shown[k].note !== "")
                    machines.push(shown[k])
                else
                    others.push(shown[k])
            }
            for (var m = 0; machines.length > 0 && m < others.length; ++m)
                others[m].section = otherDevicesHeader
            shown = top.concat(machines, others)
        }
        var current = -1
        for (var j = 0; j < shown.length; ++j) {
            if (current < 0 && value !== "" && deviceName(shown[j].name) === deviceName(value))
                current = rows.count
            rows.append(shown[j])
        }
        currentIndex = current
        measureItems()
        // UiComboBox may take its selectedItem before this (two handlers of aboutToShow): set again
        selectedItem = current
    }

    // the row of the value (fill), not by the shown text: the rows have the signal after the name
    function shownIndex() {
        return currentIndex
    }

    function addNewDevices() {
        var shown = {}
        for (var i = 0; i < rows.count; ++i)
            shown[deviceName(rows.get(i).name)] = true
        var added = false
        // under the header, if the list has one
        var section = rows.count > 0 ? rows.get(rows.count - 1).section : ""
        for (var j = 0; j < found.length; ++j) {
            if (shown[deviceName(found[j])] !== true && hidden.indexOf(found[j]) < 0) {
                var row = rowOf(found[j])
                row.section = section
                rows.append(row)
                added = true
            }
        }
        if (added)
            measureItems()
    }

    onFoundChanged: {
        if (popup.visible)
            addNewDevices()
    }

    Connections {
        target: control.popup
        function onAboutToShow() {
            control.fill()
            if (typeof rootItem !== "undefined" && rootItem)
                rootItem.searchForDeviceList()
        }
    }
}
