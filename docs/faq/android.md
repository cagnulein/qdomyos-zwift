# Android

## Zwift loses its connection to QZ after about a minute or a few minutes when QZ is in the background. What should I do?

On Android, check both the QZ foreground notification setting and Android's battery restrictions:

1. In QZ, enable **Settings > Experimental Settings > Android Notification**.
2. In Android settings, open the app settings for QZ and set its battery usage to **Unrestricted** or **No restrictions**.
3. Restart QZ before starting your session, then open Zwift.

The exact Android menu names vary by device and manufacturer. On some devices, the unrestricted battery option is hidden inside additional battery optimization or background usage settings, so make sure QZ is really excluded from battery restrictions.

The QZ Android Notification setting helps keep QZ active while Zwift is in the foreground, but Android's own battery management can still suspend or stop QZ in the background. In a confirmed support case, QZ repeatedly disconnected after roughly 2 to 5 minutes until the user found the additional Android battery setting and changed QZ to unrestricted battery usage. See [issue #5034](https://github.com/cagnulein/qdomyos-zwift/issues/5034).

This workaround is Android-specific. **iOS uses a different background mechanism:** supported QZ iOS builds can run QZ with Zwift or MyWhoosh on the **same iPhone or iPad** when **Experimental Settings > iOS Background Keep Alive** is enabled. See the [iOS FAQ](ios.md).

## Debug logging is enabled, but QZ has stopped creating new log files. What should I try?

If older debug logs are still present but QZ no longer creates new ones, delete the **entire QZ log folder**, not only the files inside it. Then start QZ again so the app can recreate the folder and generate fresh logs.

This recovery step was confirmed to restore debug-log creation in an Android support case where the debug-log setting was already enabled but no new files were being written.

## QZ does not appear in Google Health Connect. How do I enable workout export?

QZ can write completed workouts to **Google Health Connect** on Android 8 / API 26 or newer. Health Connect must be available on the device and QZ must be granted its requested write permissions.

1. Make sure Health Connect is installed or available on the Android device.
2. Update QZ to a current build that includes the Health Connect integration. If the stable Play Store build on your device does not contain it yet, use the current beta build.
3. Fully close and reopen QZ. When Health Connect is available, QZ checks for missing permissions at startup and opens the Health Connect permission request automatically.
4. Grant the requested Health Connect write permissions.
5. Start a workout in QZ, record some activity, and then **stop the workout in QZ**. The Health Connect workout is written when the completed session is saved, not merely when live metrics begin updating.

In a confirmed support case, an older Play Store build did not appear in Health Connect; after updating to the beta that contained the integration, QZ immediately requested the Health Connect permissions and became available for workout export.


## QZ cannot find my Bluetooth fitness device on Android. Which permissions should I check?

If the device is powered on, is not connected to another app, and still does not appear in QZ on Android, check the permissions appropriate to your Android version:

- **Android 12 and later:** enable Bluetooth and allow QZ's **Nearby devices** permission. The current Android manifest declares Bluetooth scanning with `neverForLocation` and limits location permissions to Android 11 and older.
- **Android 11 and older:** enable Bluetooth, Location services and the required Location permission for Bluetooth LE scanning. If precise location is offered and required by the installed build, allow it and refresh the device list. In a confirmed support case, granting precise location permission restored discovery.

**Contacts and photos permissions are not required for Bluetooth equipment discovery.** If the bike still does not appear, use an independent scanner such as nRF Connect with the bike awake and other fitness apps closed. Make sure the scanner has its own required Bluetooth permissions.

## How can I resize QZ's floating window on Android to show more metrics?

If QZ's floating window is too short and you have to scroll to see the metrics, change the window dimensions rather than pinching its contents:

1. Open **QZ Settings > General UI Options**.
2. Increase **Floating Window Height** from the default **210** to, for example, **400** or **450**. Adjust **Floating Window Width** if necessary.
3. Save the settings, then close and reopen the floating window.

Pinching changes the displayed content size, not the floating window dimensions. The width and height settings are implemented in QZ's Android floating-window code. This is verified setup guidance; a customer confirmation is not yet available.

## A QZ Android test build will not extract or says it conflicts with the installed package. What should I do?

If the downloaded artifact ZIP reports **Unexpected end of archive** or fails to extract completely, download it again from the original GitHub Actions artifact link and extract the new download before installing the APK.

When switching from an installed QZ app to a GitHub test APK, follow this standard procedure:

1. Save a QZ settings backup and copy it somewhere outside the app's data folder. Also export or separately copy any profiles and workout files you need to keep. See [settings backup and restore](settings.md).
2. Verify that the backup copies are accessible before uninstalling.
3. Uninstall the existing QZ app, install the extracted test APK, and restore the saved settings in QZ.
4. Restart QZ, check that the required settings were restored, and reconnect the equipment.

The Play Store app and a test APK may be signed differently, so Android may reject an in-place installation with a package conflict. Uninstalling can delete local QZ data; a settings backup alone does not include every workout or profile. Compatible APKs signed with the same certificate can support in-place updates, but use the backup/reinstall/restore procedure when switching to a GitHub test build.

A Play Store update notification does not establish that the store build includes a fix from a separate test APK. Confirm that the fix is included before returning to the store version, and make a fresh backup before switching again.

**Check the installed version, not just the available update:** If the QZ menu shows only a base version such as `2.22.0`, check Android **Settings > Apps > QZ Fitness > App info** for its full installed version. A Play Store page offering an update can show a different, newer version than the one actually installed. A tester found that the installed app still reported `2.22.0-internal.25` (the Play beta) despite intending to test a GitHub APK; after a clean backup/reinstall from the extracted APK, App info reported `2.22.0`. The app version alone still does not uniquely identify every GitHub build, so also retain the original artifact/run reference when testing a specific fix.

## My Echelon console running QZ disconnects from the bike about 30 seconds after connecting. Could the virtual Bluetooth device be involved?

If QZ runs **directly on an older Android-based Echelon console** and already connects to/unlocks the bike, check whether its **Virtual Device Bluetooth** feature is enabled unnecessarily.

1. First confirm that QZ itself receives the bike's live cadence/resistance and that the physical bike connection works.
2. If you are using QZ **locally on the console** and **do not need another app/device to connect to QZ's Bluetooth advertisement**, disable **Virtual Device Bluetooth** in QZ's virtual-device settings.
3. Restart QZ and test whether the physical bike connection remains stable for several minutes.

In a confirmed Android 9 Echelon-console A/B test, the physical Bluetooth link disconnected after roughly **31.6–31.8 seconds** in two runs with virtual Bluetooth advertising enabled. With it disabled, the connection remained stable for **at least 68 seconds**, until QZ was deliberately closed. Android battery-optimization changes alone had not solved that specific issue.

**Important:** Disabling virtual Bluetooth also removes that Bluetooth bridge for downstream apps/devices. Do **not** use this workaround if Zwift, MyWhoosh, or another app needs QZ's advertised Bluetooth trainer; investigate the connection issue or use an appropriately configured alternative bridge instead. This is a targeted workaround on the tested older console, not a universal cure for Bluetooth disconnects.

## Some QZ settings switches do not respond when Android uses a right-to-left language. What can I try?

If QZ settings switches (for example, switches in the Garmin settings) appear mirrored or do not respond to taps while Android is using a right-to-left (RTL) language, temporarily switch the **Android device language to English**, then reopen QZ and try the switches again. Tap the switch itself rather than the surrounding settings row.

A user confirmed that the switches became usable after changing the Android system language from an RTL language to English. This is a **temporary workaround**, not a confirmed fix for QZ's RTL layout; switch back to your preferred language after configuring QZ and check whether the setting remains effective. If the issue recurs, report the QZ version, Android version, language and affected switch so the RTL behavior can be corrected.

## Workout History stays blank after switching between a nightly APK and the Play Store app. What can I try?

If **Workout History** no longer loads after uninstalling a nightly/test build and installing the Google Play version, first **back up the QZ folder and any workouts or settings you want to retain** to another location. Then close QZ, remove the old **QZ folder** from the phone's file storage, and reopen QZ to let it recreate its local data. Deleting this folder may permanently remove locally stored workout files, settings, or history, so do not do it without a backup.

In a confirmed Android support case, clearing the old QZ folder restored the Workout History screen after a switch from a nightly build to the Play Store release. This is a workaround for that particular stale-data situation, not a general recommendation to delete QZ data for every history problem.

## How do I exit QZ on Android so it stops reconnecting to a shared treadmill?

Save your workout and return to QZ's main dashboard, then press **Android Back twice within two seconds**. With gesture navigation, use the Back gesture by swiping inward from a screen edge twice. The first Back action displays **Press back again to exit**; the second exits QZ.

A user explicitly confirmed that this procedure prevented QZ from waking up and reconnecting to the treadmill. Swiping Home or removing QZ from Recents is not necessarily equivalent to exiting its background service.

If you do not need QZ to remain active in the background, you can also turn off **Android Notification** under Experimental Settings. In current builds, the switch immediately stops the QZ foreground service rather than simply hiding its notification. Keep it enabled if you need reliable background or screen-locked operation: disabling it can allow Android to interrupt QZ's connection. Stopping an individual workout does not automatically disable this service.

## Which Android APK should I use on a phone connected to Bluetooth fitness equipment?

Use the standard Android app. If testing a nightly release, choose **`android-debug.apk`**, rather than a console-specific package.

Do not choose **`android-debug-fitpro-elliptical.apk`** merely because your equipment is an elliptical: FitPro packages are for direct USB-HID access when QZ runs on a supported NordicTrack/ProForm console. The NordicTrack gRPC packages are also console-specific. See the [console build-selection guide](nordictrack-ifit.md) for those setups.

If you accidentally installed **`android-debug-fitpro-bike.apk`** on a phone or tablet for a direct Bluetooth ProForm/NordicTrack bike connection, switch back to the standard Android build. After switching, check **Settings > Bike Options > Proform/Norditrack Options > TDF Companion IP**. If it contains `localhost` left over from the console build and you intend to use Bluetooth (not the iFIT Companion or direct-console method), clear the field completely, press **OK**, and restart QZ. Console builds set this IP to `localhost` deliberately; the standard Bluetooth configuration leaves it empty. Back up your settings and workouts before any uninstall.

A ProForm 225 CSX user confirmed working power readings after moving from an incorrect FitPro USB package to the correct Bluetooth test build with the above setup. The power correction was experimental, and resistance control was not verified. Choosing the correct APK does not, by itself, confirm compatibility or resistance control for a particular Bluetooth model.

For a Bluetooth **NordicTrack RW850 rower** connected to an Android phone, likewise use the standard `android-debug.apk` rather than `android-debug-nordictrack-rower.apk`, which is intended for the iFIT console. Under **Settings > Rower Options > Proform/Nordictrack Rower Options**, keep **ProForm Rower IP** empty if connecting by Bluetooth; a nonempty address (such as `localhost`) selects the local/network iFIT rower path instead. Save the change and restart QZ. An RW850 owner confirmed that the rower connected after switching to the standard nightly APK and following these instructions. The same owner subsequently confirmed that the Android QZ connection worked with MyWhoosh on a PC. Individual rowing metrics and automatic equipment control were not separately verified.

## Can I install QZ on an Echelon Android console that cannot use Google Play?

For compatible, accessible Echelon Android consoles, use the standard **android-debug.apk** from the [QZ nightly releases](https://github.com/cagnulein/qdomyos-zwift/releases), rather than a NordicTrack/ProForm FitPro package. Install it using the console's available APK installation method (for example, ADB if already enabled).

Back up your QZ settings and local workouts before replacing an existing installation. Follow the [APK installation guidance above](#a-qz-android-test-build-will-not-extract-or-says-it-conflicts-with-the-installed-package) if the signatures conflict. After installation, restart QZ or power-cycle the bike normally and verify live metrics before connecting a training app.

An Echelon EX-4S+ owner with an unlocked Android 9 console without Google Play Services confirmed the standard nightly worked after power-cycling the bike. An EX-5S owner who could not update through the store also confirmed successful installation and operation using the standard nightly APK. These reports do not establish that every firmware revision permits sideloading.

A sideloaded GitHub APK can require a separate license activation even if QZ was purchased through Google Play. Contact QZ support for the applicable licensing options if the sideloaded build shows a license warning; do not assume the store purchase automatically activates the separate build.
