import QtQuick 2.14
import QtTest 1.14
import "../../src/VirtualDeviceRules.js" as VirtualDeviceRules

// VirtualDeviceRules.js: the notes in the settings follow what QZ really shows to other apps.
// Run: qmltestrunner -input tst/qml   (QT_QPA_PLATFORM=offscreen)
TestCase {
    id: testCase
    name: "VirtualDeviceRules"

    // the defaults of settings.qml
    Component {
        id: settingsObject
        QtObject {
            property bool virtual_device_enabled: true
            property bool virtual_device_bluetooth: true
            property bool virtual_device_onlyheart: false
            property bool virtual_device_echelon: false
            property bool virtual_device_ifit: false
            property bool virtual_device_rower: false
            property bool virtual_device_tacx: false
            property bool garmin_bluetooth_compatibility: false
            property bool dircon_yes: true
            property bool ios_peloton_workaround: true
            property bool bike_cadence_sensor: false
        }
    }

    Component {
        id: note
        QtObject {
            property var settings
            property bool shown: VirtualDeviceRules.fakeRowerShownAsBike(settings, "ios")
        }
    }

    function test_shown_data() {
        var off = { virtual_device_enabled: false, virtual_device_bluetooth: false, dircon_yes: false }
        var bluetoothHeart = { dircon_yes: false, virtual_device_onlyheart: true }
        function plus(base, more) {
            var all = {}
            for (var a in base) all[a] = base[a]
            for (var b in more) all[b] = more[b]
            return all
        }
        return [
            { tag: "defaults", set: {}, ios: true, other: true },
            { tag: "virtual rower", set: { virtual_device_rower: true }, ios: false, other: false },
            { tag: "virtual device off", set: { virtual_device_enabled: false }, ios: false, other: false },
            { tag: "direct connect only", set: { virtual_device_bluetooth: false }, ios: true, other: true },
            { tag: "Bluetooth only", set: { dircon_yes: false }, ios: true, other: true },
            { tag: "no transport", set: { virtual_device_bluetooth: false, dircon_yes: false }, ios: false, other: false },
            { tag: "heart only, Bluetooth", set: bluetoothHeart, ios: false, other: false },
            { tag: "heart only, direct connect", set: { virtual_device_onlyheart: true }, ios: true, other: true },
            { tag: "heart only, Echelon", set: plus(bluetoothHeart, { virtual_device_echelon: true }), ios: true, other: true },
            { tag: "heart only, iFit", set: plus(bluetoothHeart, { virtual_device_ifit: true }), ios: true, other: true },
            { tag: "heart only, Garmin", set: plus(bluetoothHeart, { garmin_bluetooth_compatibility: true }), ios: true, other: false },
            { tag: "heart only, Tacx", set: plus(bluetoothHeart, { virtual_device_tacx: true }), ios: true, android: true, other: false },
            // lockscreen::virtualbike_ios()
            { tag: "cadence bridge, everything off", set: plus(off, { bike_cadence_sensor: true }), ios: true, other: false },
            { tag: "cadence bridge, heart only", set: plus(bluetoothHeart, { bike_cadence_sensor: true }), ios: true, other: false },
            { tag: "cadence bridge, virtual rower", set: plus(off, { bike_cadence_sensor: true, virtual_device_rower: true }), ios: false, other: false },
            { tag: "cadence bridge, Echelon", set: plus(off, { bike_cadence_sensor: true, virtual_device_echelon: true }), ios: false, other: false },
            { tag: "cadence, workaround off", set: plus(off, { bike_cadence_sensor: true, ios_peloton_workaround: false }), ios: false, other: false }
        ]
    }

    function test_shown(data) {
        var settings = createTemporaryObject(settingsObject, testCase, data.set)
        verify(settings)
        compare(VirtualDeviceRules.fakeRowerShownAsBike(settings, "ios"), data.ios, "ios")
        compare(VirtualDeviceRules.fakeRowerShownAsBike(settings, "android"),
                data.android === undefined ? data.other : data.android, "android")
        compare(VirtualDeviceRules.fakeRowerShownAsBike(settings, "windows"), data.other, "windows")
    }

    // the note comes and goes with the switches, without opening the page again
    function test_follows_the_settings() {
        var settings = createTemporaryObject(settingsObject, testCase)
        var n = createTemporaryObject(note, testCase, { settings: settings })
        compare(n.shown, true)
        settings.virtual_device_enabled = false
        compare(n.shown, false)
        settings.bike_cadence_sensor = true
        compare(n.shown, true)
        settings.virtual_device_rower = true
        compare(n.shown, false)
    }

    // "Bike Power Sensor": grey, with the reason, only while the virtual bike does not read it at all
    function test_powerSensor_data() {
        return [
            { tag: "defaults", set: {}, by: "" },
            { tag: "heart only", set: { virtual_device_onlyheart: true }, by: "virtual_device_onlyheart" },
            { tag: "iFit", set: { virtual_device_ifit: true }, by: "virtual_device_ifit" },
            { tag: "heart only and iFit", set: { virtual_device_onlyheart: true, virtual_device_ifit: true }, by: "virtual_device_onlyheart" },
            { tag: "Echelon", set: { virtual_device_echelon: true }, by: "" },
            { tag: "Echelon and heart only", set: { virtual_device_echelon: true, virtual_device_onlyheart: true }, by: "virtual_device_onlyheart" },
            { tag: "Tacx", set: { virtual_device_tacx: true }, by: "" },
            { tag: "Garmin", set: { garmin_bluetooth_compatibility: true }, by: "" },
            { tag: "cadence", set: { bike_cadence_sensor: true }, by: "" }
        ]
    }

    function test_powerSensor(data) {
        var settings = createTemporaryObject(settingsObject, testCase, data.set)
        verify(settings)
        compare(VirtualDeviceRules.bikePowerSensorOverriddenBy(settings), data.by)
    }
}
