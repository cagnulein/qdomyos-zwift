.pragma library
// What the virtual device settings come to together, for the notes on the settings page

// Whether other apps find a bike while QZ runs the fake rower (fakerower.cpp, virtualbike.cpp).
// settings: the page's Settings object; os: Qt.platform.os
function fakeRowerShownAsBike(settings, os) {
    if (settings.virtual_device_rower)
        return false
    // iOS: lockscreen::virtualbike_ios() starts instead of virtualbike, whether or not the virtual device,
    // its Bluetooth, Wahoo direct connect or the heart only mode are on
    if (os === "ios" && settings.ios_peloton_workaround && settings.bike_cadence_sensor && !settings.virtual_device_echelon)
        return true
    if (!settings.virtual_device_enabled)
        return false
    if (settings.dircon_yes)
        return true
    if (!settings.virtual_device_bluetooth)
        return false
    // the heart only mode leaves the bike out, but not the Echelon and the iFit one, nor the Tacx one on a phone
    // (native on iOS, startAdvertisingTacxNeo2T() on Android), nor the native one for Garmin on iOS
    return !settings.virtual_device_onlyheart || settings.virtual_device_echelon || settings.virtual_device_ifit ||
           (settings.virtual_device_tacx && (os === "ios" || os === "android")) ||
           (settings.garmin_bluetooth_compatibility && os === "ios")
}

// The mode that keeps the power of "Bike Power Sensor" from other apps, "" if there is none (virtualbike.cpp, the
// only reader). Not here: Virtual Echelon, the classic bridge of an Echelon bike uses the power sensor with it on;
// Virtual Tacx, it always sends the power
function bikePowerSensorOverriddenBy(settings) {
    if (settings.virtual_device_onlyheart)
        return "virtual_device_onlyheart"
    if (settings.virtual_device_ifit)
        return "virtual_device_ifit"
    return ""
}
