# QZ (qdomyos-zwift) - Frequently Asked Questions

## Getting Started / Builds

### 1. Joining the beta program (Android)
**Q: How can I join the QZ beta program / get the latest beta build?**

For Android, join the beta here:
https://play.google.com/apps/testing/org.cagnulen.qdomyoszwift
Then update the app from the Play Store as usual.

### 2. Trying a nightly/test build (APK)
**Q: Can I try a fix or new feature before it's officially released?**

Nightly debug builds are published here (replace the date with a recent one):
https://github.com/cagnulein/qdomyos-zwift/releases/download/nightly-YYYY-MM-DD/android-debug.apk
When switching from an installed QZ app to a GitHub test APK, export your settings and copy the backup outside the app's data folder. Separately save any profiles and workouts you need. Verify the backup, uninstall the existing app, install the APK, restore your settings, and restart QZ. See the [Android test-build installation FAQ](faq/android.md) for details.

---

## Integrations (Garmin, Google Fit, Zwift)

### 3. Garmin integration
**Q: How do I use QZ with my Garmin watch (e.g. to control treadmill speed/incline from a Garmin workout)?**

Set your Garmin credentials in QZ. QZ will then download Garmin workouts
directly and you can also push completed workouts back to Garmin
automatically. You can also create workouts directly inside QZ.

### 18. Apple Health - reading age/weight/heart rate zones automatically
**Q: Can QZ read my age, weight, resting heart rate and HR zones automatically from Apple Health, so I don't have to update them manually?**

Not currently - these values are entered manually under Settings > User and
won't auto-update from Apple Health. If yours are out of date, update them
there. Automatic syncing of this profile data from Apple Health is a
possible future improvement.

---

## Device Compatibility

### 7. Compatibility questions (new bike/treadmill/rower brand)
**Q: Is my [bike/treadmill/rower] compatible with QZ / Zwift via QZ?**

Most FTMS-compatible and many proprietary BLE trainers/treadmills/rowers are
supported. You can try the trial version first. If your device isn't
recognized, send a debug log so support for it can be added or fixed.

### 19. Kinomap-compatible bikes (Kettler, Merach, and others)
**Q: Does QZ work with bikes that connect to Kinomap (e.g. Kettler Racer S, Merach S28)?**

QZ supports many bikes that use the Kinomap BLE protocol, but compatibility
with Kinomap alone does not guarantee that QZ can read every metric or
control resistance. The exact model, Bluetooth protocol and QZ build matter.
For example, the Bluetooth Low Energy Kettler Racer S has different support
requirements from the legacy Bluetooth Classic Racer S.

See [device compatibility](faq/device-compatibility.md#does-the-bluetooth-low-energy-kettler-racer-s-work-with-qz)
for the confirmed Kettler test-build results and platform limits. Try the
appropriate QZ build first; if your bike is not detected or resistance does
not behave correctly, contact support.

### 21. Speed shown in training app differs from bike console
**Q: My bike console shows (e.g.) 25 km/h but the training app (Kinomap, Zwift, etc.) shows only 8 km/h - why?**

These are two different things. The console speed is the actual flywheel/wheel
speed. The training app's speed is a virtual estimate calculated from power
output (watts) — it represents how fast you'd go on a flat road at that effort.
On supported bikes, QZ normally displays the speed supplied by the bike.
To use a power-based speed estimate in QZ instead, enable **Speed calculates on Power**
(also referred to as **Speed Based on Power**) under **Settings > Bike Options**.
This changes QZ's own speed calculation, not the training app's calculation;
the two values may still differ. See the [MyWhoosh speed FAQ](faq/mywhoosh.md#why-does-my-mywhoosh-avatar-ride-much-slower-than-the-speed-shown-in-qz).

### 22. HR-linked speed control on treadmill
**Q: Can QZ automatically adjust treadmill speed based on heart rate (e.g. reduce speed when HR is too high, restore it when HR drops)?**

Yes - QZ has a heart rate linked speed feature in the treadmill settings. You
can configure an HR threshold and speed adjustment so that when your HR goes
above the target, QZ automatically reduces speed, and when it drops back down,
QZ restores the original pace. This achieves the same effect as a simple
HR-controlled interval loop.

Sound alerts triggered by HR zone are not currently supported.

---

## Troubleshooting & Support

### 9. Getting a debug log
**Q: How do I get a debug log to send for troubleshooting?**

Follow this guide:
https://github.com/cagnulein/qdomyos-zwift/wiki/How-do-i-get-the-debug-log-in-case-something-doesn't-work%3F
### 14. Calorie burn estimate looks way too high
**Q: QZ shows an unrealistically high calorie burn (e.g. 30+ kcal/minute) - what's wrong?**

Without a heart-rate monitor connected, QZ estimates calories from your
speed/incline and the weight set in your profile. A very high value usually
means the weight setting is wrong (e.g. entered in the wrong unit, kg vs
lb) or the speed/incline readings themselves are unrealistic. Check
Settings > User for your weight, and check the live speed/incline tiles. If
those look correct and calories are still off, send a debug log.

### 24. BLE advertising error on Android ("Cannot start advertising in ClosingState")
**Q: QZ shows an "AdvertisingError / Cannot start advertising in ClosingState" in the debug log and another device (e.g. a second phone/tablet running a training app) can't find QZ via Bluetooth.**

This is an Android BLE limitation triggered by long Bluetooth device names. Workaround:
1. Go to Android Settings > About phone (or About tablet) > Device name.
2. Rename the device to a **short name of 4 characters or fewer** (e.g. "tab1").
3. Reboot the device.

After the reboot, QZ should advertise correctly and be visible to other apps/devices.

---

### 25. Running QZ and Zwift on the same Mac (Apple Silicon / macOS)
**Q: Can I run QZ and Zwift on the same MacBook (Apple Silicon, macOS Sequoia) to bridge my trainer?**

Yes, QZ has a macOS build that runs on Apple Silicon. If you run into issues with your trainer not being detected or metrics not updating when both QZ and Zwift are on the same Mac, please share a debug log from a session that reproduces the problem so it can be diagnosed:
https://github.com/cagnulein/qdomyos-zwift/wiki/How-do-i-get-the-debug-log-in-case-something-doesn't-work%3F
