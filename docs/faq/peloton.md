# Peloton consoles

## QZ does not reach the metrics screen on an original Peloton Bike. What should I check?

On the original Peloton Bike (Bike V1), use the QZ build specifically prepared for that console, rather than the generic Android build or the Bike+ variant. The current [nightly release](https://github.com/cagnulein/qdomyos-zwift/releases) contains the separate **android-debug-peloton-bike.apk** package.

Install this APK directly on the Peloton touchscreen (using ADB sideloading if needed). Signing into the Peloton account in QZ on a separate phone does not, by itself, stream live power, cadence or resistance from the original Bike to the phone. The console build reads the bike's local data. Verify the live metrics on the console first, before attempting to forward them to a Garmin watch or another device.

If QZ stays on its opening screen with an older installation, update to the current Peloton Bike V1 release, restart the console, and launch QZ after the console has finished booting. The console integration reads its local bike service; it does not require selecting a Bluetooth fitness device, so **Fitness Device = Disabled** is expected.

In a confirmed support case, updating the original Bike from an outdated QZ console build restored normal startup on the first attempt. For installation conflicts, follow the [Android test-build installation FAQ](android.md) and back up local settings before removing an existing installation.

## Can my original Peloton Bike send live cycling power directly to a Garmin watch without a phone?

Yes, in a confirmed setup with the original Peloton Bike and a Garmin fēnix 8. First install the dedicated QZ console build and verify that QZ displays the bike's metrics.

1. In QZ on the Peloton touchscreen, enable **Enable Virtual Device** and **Virtual Device Bluetooth** in Experimental Settings, and **Garmin Bluetooth Sensor** under Garmin Options if available.
2. Enable **Bike Power Sensor** in Experimental Settings as well. In the confirmed Android-console setup the watch could not discover the power sensor until this option was enabled.
3. Restart QZ and begin pedalling. On the watch, open **Sensors & Accessories > Add New > Power** (or Search All), pair the QZ power sensor, and start an indoor cycling activity.

The initial rider confirmed live power on the watch with no phone involved, but cadence was missing in that build. In a follow-up test with the original Peloton Bike and the December 16 nightly console APK, the rider confirmed that both cadence and power were recorded on the watch throughout a one-hour workout. If using an older console APK with missing cadence, update to a build containing the correction and verify both metrics. In newer console builds, open the left sidebar and check the build number and date to confirm the installed APK. This Android-console configuration differs from the [iPhone Garmin sensor setup](integrations.md#can-a-garmin-watch-record-qz-cycling-power-and-cadence-live-from-an-iphone-over-bluetooth).
