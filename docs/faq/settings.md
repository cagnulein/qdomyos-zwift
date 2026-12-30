# General settings and migration

## How do I delete a workout from QZ Workout History?

Open **Workout History**, swipe the workout row **from right to left**, and confirm deletion. Export or copy any workout you want to keep first: deletion also removes its local FIT file.

## How can I transfer QZ settings to a new phone?

On the old phone, open **QZ Settings** and use **Save Settings** (the down-arrow in the classic interface or floppy-disk icon in the newer interface). Copy the resulting `.qzs` file to the new phone before uninstalling QZ. Open **QZ Settings** there and use the **up-arrow** button to load the copied file, then restart QZ.

**Android backup before reinstalling:** QZ automatically saves the timestamped `settings_*.qzs` file in its settings subdirectory. On recent Android versions, open the file manager and navigate through **Internal storage > Documents > QZ > settings**. On older builds or with a different storage configuration, also check the QZ folder at the root of internal storage or search for `.qzs`. On Samsung devices, use the actual internal-storage directory tree rather than only the file manager's categorized Documents view. Copy the saved configuration and any history/profile files you need to a separate folder such as Download/QZ, verify the copies, and only then uninstall the app. A Samsung user on Android 17 confirmed locating and copying the backup using this path; the subsequent import was not yet confirmed.

This transfers configuration, not the entire workout history or all separate profile files. Check the restored options and sign in to external services again if needed. The save/load flow is verified in current QZ code; the support user had not yet confirmed completing the transfer.

## Can I change QZ's interface language without changing my phone language?

Yes. Open **QZ Settings > General Options > App Language**, select German, Italian, or another available language, press **OK**, and restart QZ. Choose **Auto (System)** to follow your device's language.

This selector and restart requirement are verified in QZ's current settings UI. **Android:** if the installed Play Store version does not yet contain the Italian translation, join the [QZ Google Play beta](https://play.google.com/apps/testing/org.cagnulen.qdomyoszwift), then update QZ from the Play Store and reopen it. In a confirmed support case, the updated beta displayed Italian successfully. Availability of a particular translation may change as beta releases reach the stable channel.


## Can I use my QZ purchase on a replacement phone, or transfer it between iPhone and Android?

A QZ purchase can be used again on a replacement phone **within the same app store**, using the same Apple account for iPhone/iPad or the same Google Play account for Android. Install QZ from the store associated with the original purchase.

**Apple App Store and Google Play are separate marketplaces.** A purchase made on iPhone does **not** transfer to an Android phone (or vice versa), even if you use the same email address for both accounts; purchasing on the new platform is required.

The app purchase and your saved QZ configuration are separate. To move your settings between phones, use the [QZ settings export/import instructions](#how-can-i-transfer-qz-settings-to-a-new-phone).

## I subscribed to support QZ, but the app still stops after the trial period. What should I check?

If you are using QZ's **supporter/Patreon email-based unlock** on a compatible installation, open **Settings > General Options > Email** and enter the **same email address as the active subscription, entirely in lowercase**. Save the settings, fully close QZ, and reopen it so the license status can refresh.

In a confirmed case, the email had an uppercase first letter; changing it to lowercase stopped QZ from closing after ten minutes. If the email already looks correct, try manually typing it instead of selecting an autofill suggestion, then save and restart QZ. Another Android test-build user reported that the previously missing license was recognized after re-entering the address manually; the exact reason for the earlier failure was not established. This is a **supporter-email unlock** troubleshooting step, not a way to transfer an Apple App Store purchase to Google Play or vice versa. If it still times out, check that the subscription is active and contact QZ support with the email configured in QZ.

A previous Google Play purchase does not automatically unlock separately distributed console APKs. For the standalone Peloton installation, a Patreon subscription or a one-time standalone license is available; contact QZ support for the one-time license and manual activation. Once the license is active, use the same lowercase email in **General Options > Email**, save and fully restart QZ with an internet connection. This licensing email is separate from authentication for workout-upload services.

## QZ connects to a nearby trainer instead of the fitness machine I selected. How can I force the main device?

If QZ detects multiple supported Bluetooth fitness machines in the same room, selecting a specific **FTMS Treadmill** or **FTMS Bike** protocol alone may not prevent another supported machine from becoming QZ's main device.

1. Open **QZ Settings > Advanced Settings > Manual Device**.
2. Select the **exact Bluetooth name** of the machine you want as the main device.
3. Fully close and restart QZ with both devices powered on.
4. Confirm that the main QZ device is the intended machine and that its Start/Stop or other supported controls work.

QZ may still **discover** other Bluetooth devices in its debug log; discovery alone does not mean they were connected as the main fitness machine. If the target is unavailable, QZ may keep looking for the selected name. Remove or change the Manual Device filter when switching to a different main machine.

**Confirmed result:** A treadmill was previously displaced by a nearby Tacx Neo 2T bike trainer despite an explicit **FTMS Treadmill** selection. After setting **Manual Device** to the treadmill's exact advertised name, QZ still discovered the Tacx but selected the treadmill as its main device and successfully started and stopped the belt. The trainer no longer needed to be powered off.

## How do I finish a QZ workout rather than pause it?

Press **Stop** in QZ to finish the current workout. QZ marks the session stopped and saves its FIT file; if the effort/feel popup is enabled, complete or skip that popup to finalize the save. You can check the saved activity in Workout History.

The **Start/Pause** button instead pauses or resumes an ongoing session. Pressing Start after a completed Stop begins a new session and resets its statistics; it does not continue the already finished workout.

Uploading the saved activity depends on the configured services. For Strava, you can choose Always, Request or Disabled as described in the [Strava upload FAQ](integrations.md#can-i-choose-whether-qz-uploads-each-workout-to-strava-or-let-zwift-upload-the-ride-instead).

These session and save behaviors are verified in the current QZ code. Stopping QZ's recording is not a guarantee that every connected treadmill will physically stop; use its own stop control if needed.

## Can I change QZ's text size independently of my phone's text size?

Yes, on builds with the new text-scaling controls. Open **Settings > General UI Options**. On a device that supports system text scaling, **Use System Text Size** is enabled by default and follows the operating system text size up to 150%.

To choose a separate size for QZ, turn **Use System Text Size** off, then set **Text size** to a value between 80% and 170% and confirm the change. Start at 100% if labels or switches do not fit comfortably on the screen. If the setting is missing, check whether your installed build includes the newer UI text-scaling controls.

The options and supported range are verified in the current settings UI. This is a general configuration feature, not a confirmed workaround for every layout or accessibility issue.

To change the size of the **metric tiles themselves**, use **Settings > General UI Options > Tile size** (formerly **UI Zoom**). The default is 100; use a larger value, such as 120, for larger tiles or a smaller value to fit more tiles. Enter the number without a percent sign and confirm the change. This is separate from changing the text size. A rower user confirmed that increasing the tile size made the metrics larger.

## Can I reset modified QZ settings without reinstalling the app?

Yes, in builds with the **Changed** filter in QZ Settings. First save a backup of your current settings using the [settings transfer procedure](#how-can-i-transfer-qz-settings-to-a-new-phone). Open **Settings**, clear the search field and select **Changed** to list modified settings. Tap **Reset all**, review the confirmation showing the number of affected settings, and confirm **Reset**. Restart QZ if prompted and reconfigure the equipment and integrations you need.

The reset applies to the modified settings shown by the current filter, not every setting in every profile. If a search term is still present, only matching listed settings are reset. You can instead create a fresh default profile if you want to keep your existing setup intact. This behavior is verified in QZ's current Settings UI; it is not a factory reset of the fitness machine or an instruction to delete workout history.

## Where can I see which trainer is connected in the Modern interface?

Open the menu using the button in the **top-left corner** of the Modern dashboard. The connected trainer information appears at the top of the left sidebar, rather than in the location used by the Classic interface.

A support user who could not find the trainer information in the Modern interface confirmed finding it in the sidebar.

## Can QZ black out its screen during a workout, for example on an OLED display?

Yes, with the **Black screen** tile. Open **Settings > Tiles Options**, turn on **Black screen** and, if you like, change its order index (by default it is the last tile of the home page). During a workout, tap the tile: QZ covers its window with a black layer, stays in the foreground, keeps the screen on and keeps recording the workout. A tap or a drop of sweat on the layer does nothing.

The layer goes away:

- when you press and hold anywhere for about **1.5 seconds**;
- with **Back** on Android or **Esc** on a keyboard;
- when the workout is stopped by Stop, for example from the console, the web page or the keyboard Stop shortcut;
- at the end of a training program, also when **Stop at the end** is off (the workout goes on);
- when a training program step waits for **Lap** and shows its prompt.

With TalkBack or VoiceOver the layer is a button named **Black screen**; double-tap it to remove it.

On Android the status bar and the navigation bar are hidden while the layer is shown (not in split screen); a swipe from the edge of the screen shows them for a moment. With gesture navigation **Back** takes a second swipe, while they are shown. The first time, Android may show its own note about the full screen: tap **Got it**. No extra permission is needed. On iOS the status bar stays. On an LCD screen the backlight stays on: the layer only makes the picture black. QZ's Android floating window is a separate window and is not covered. This behavior is verified in the current QZ code and was tested on Android phones and the iOS simulator (hiding the bars: on an Android 11 phone and the Android emulator); a support confirmation is not yet available.

## Can QZ show my pace (minutes per kilometer or mile) on a bike?

Yes, with the **Pace (Bike)** tile. Open **Settings > Tiles Options**, turn on **Pace (Bike)** at the end of the list and, if you like, change its order index (by default it comes after the other tiles). On the home page the tile is named **Pace (m/km)** (or **Pace (m/mi)**). On a bike it shows the current pace from the bike speed, and the average (AVG) and fastest (MAX) pace on its second line; with miles it is per mile. While the bike stands still it shows a dash.

The tile has its own setting, off by default: the **Pace** tile of the other machines (treadmills, ellipticals, rowers and others) keeps its own switch and place on their home page. This behavior was tested on Android with a simulated bike, and an iOS tester explicitly confirmed the tile worked in TestFlight **2.22 (1822)**. The tile change from [PR #6396](https://github.com/cagnulein/qdomyos-zwift/pull/6396) has been merged into master; use a build containing that change. The confirmation covers the pace tile, not unrelated steering or navigation controls.

## What is the difference between Elapsed and Moving Time in QZ?

QZ's workout clock normally counts time while the workout is not paused and QZ's internal speed is greater than zero. **Settings > General Options > Continuous Moving** allows Elapsed to continue advancing at zero speed while the session remains unpaused, which is useful for bootcamp or off-equipment intervals. Turn it off when you want Elapsed to follow movement instead.

To see movement time separately, enable the **Moving Time** tile in **Settings > Tiles Options**. In the current QZ metric update logic, Moving Time advances only while the workout is unpaused and the internally reported or calculated speed is positive, regardless of Continuous Moving.

The clock uses QZ's speed, not simply pedal cadence or what another app's timer shows. For example, a bike using **Speed calculates on Power** can have a nonzero simulated speed while coasting. A pause stops both timers. These are QZ dashboard metric rules, not a guarantee that a machine's own timer or another platform's workout duration will match QZ.

A Yesoul G1M Plus owner whose Elapsed timer advanced even before pedalling confirmed the expected movement-based behavior after turning both **Continuous Moving** and **Speed calculates on Power** off. Check the actual switch positions (do not rely on the switch color alone), fully close and reopen QZ, and verify that Elapsed stays at zero while QZ reports zero speed. The test did not establish exact second-for-second agreement with the separate bike timer.


## What are the 0QZ-backup and 1QZ-backup FIT files in the QZ folder?

These are periodic partial FIT copies of the workout data that QZ keeps for recovery. QZ schedules a copy approximately once a minute while a fitness device is connected, alternating between files named `0QZ-backup-*.fit` and `1QZ-backup-*.fit`. They can remain in the QZ folder after a workout and are excluded from normal workout-history import to avoid duplicate activities.

A backup FIT is useful if a session was interrupted before the final activity was saved. Keep it until you have checked that the final activity is present in Workout History and exported any data you want to retain; old partial copies are not needed for a successfully saved workout. Do not delete the backups during an active workout or while trying to recover one. These are not QZ settings backups or Bluetooth debug logs.
