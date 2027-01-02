# Bike and trainer troubleshooting


## My iConsole-compatible bike connects to QZ but cadence and power stay at zero. What should I try?

If QZ discovers an iConsole-compatible bike (for example, a Stream UB VIII advertising as `i-Console+...`) but only the workout timer advances, open **QZ Settings > iConsole settings** and enable **iConsole bike**. Restart/reconnect QZ and pedal to check whether cadence, watts, and resistance now update. The iConsole setting is in its own settings section, not necessarily under the general Bike Options list.

In a confirmed Stream UB VIII support case, enabling **iConsole bike** restored cadence and other metrics. If the heart-rate tile remains at zero, try setting QZ's **Heart Rate Belt Name** selection to **Disabled** when you want to use heart rate provided through the bike. The same rider confirmed that this restored both the handlebar heart-rate readings and readings from a compatible chest belt connected through the bike; resistance control also worked. If you instead want QZ to connect directly to a separate Bluetooth chest strap, select that strap explicitly.

A **FlowFitness UB5i** owner whose iPhone showed treadmill tiles and zero bike metrics for an `iConsole+` device reported working MyWhoosh power and cadence after trying the bicycle profiles. Search QZ settings for **Toorx/iConsole Bike**, enable it with **Toorx FTMS Bike** off, and restart. If live bike metrics are still absent, try **Toorx FTMS Bike** instead (disable the first option before restarting). Current QZ discovery distinguishes these two protocol paths. The owner did not identify which of the two profiles succeeded, so do not treat either as a guaranteed UB5i profile. Physical resistance control was not verified.

## QZ detects my bike, but the bike metrics stay at zero. What should I try?

If QZ recognizes the bike but cadence, power, speed, or other bike data are not updating while other sources such as heart rate still work:

1. Open **QZ Settings > Garmin options**.
2. Disable **ANT Bike Garmin**.
3. Fully close and restart QZ.
4. Reconnect the bike and start pedaling.

This can restore the normal bike data stream when the Garmin ANT bike option interferes with the connection. In current builds the option is named **Ant+ Bike Over Garmin Watch**. A Wahoo KICKR v4 owner confirmed that turning it off and restarting QZ restored the previously missing dashboard metrics, even though the trainer's power, cadence and speed had already appeared in the debug log. Do not enable this alternative bike source merely to upload completed workouts to Garmin Connect. An Apex Rides owner with a Garmin Forerunner 165 also confirmed that disabling **Ant+ Bike Over Garmin Watch** and restarting restored the missing metrics. The watch can instead be configured separately as a [Bluetooth heart-rate broadcaster](heart-rate.md); its heart-rate input does not require replacing the bike's metric source.

If QZ is connected but **the bike itself is transmitting zeros for all metrics**, stop the session and restart the physical bike according to its normal power/reset procedure before reconnecting QZ. In a confirmed **Zipro Rave** case, resetting the bike restored live metrics after QZ had connected but received only zeros. This was separate from a resistance-control code change being tested; restarting the bike is not a fix for every resistance-control problem.

### Why can incline still show zero?

Bike resistance and incline are different values. A Yesoul bike may report resistance without reporting a real incline value. QZ's incline tile can instead be populated by an external source such as Zwift or a GPX route. A resistance-to-incline conversion requires a specific mapping and should not be assumed from the resistance percentage alone.

## Zwift auto-resistance is working, but flat resistance or gradient changes feel wrong. Which settings should I adjust?

Use **Zwift Resistance Offset** to set the baseline and **Zwift Resistance Gain** to change how strongly resistance reacts to Zwift gradients. Do not use **Min. Resistance** as the flat-road baseline.

For example, if a bike feels right around resistance 50 on flat ground:

1. Set **Zwift Resistance Offset** to the desired flat-road baseline, such as 50.
2. Leave **Min. Resistance** at 0 unless you intentionally want to prevent QZ from ever requesting resistance below a specific value.
3. If climbs change resistance too little, increase **Zwift Resistance Gain**. If they change it too aggressively, reduce the gain.
4. Leave **Zwift Workout/Erg Mode** disabled for normal free rides; enable it when using a Zwift workout that requires ERG behavior.
5. Restart QZ after changing the configuration and test again.

QZ applies a gain and offset to the grade received from the client application, so the offset changes the baseline while the gain scales the response to gradient changes. In a confirmed support case, separating the minimum-resistance limit from the Zwift offset restored the target resistance, and increasing Zwift Resistance Gain then produced the desired stronger response to climbs.

Despite its name, **Zwift Resistance Gain** can also affect MyWhoosh simulation-mode gradient commands. A BH H8705L rider confirmed that reducing the gain from 1 to 0.5 halved the displayed QZ gradient relative to MyWhoosh and moderated resistance changes. Keep the existing offset if the flat-road baseline is already comfortable, restart QZ after changing the gain, and test at a comfortable effort. This is a confirmed short test, not a change to the ERG calibration table or a guarantee of identical behavior with every trainer.

## QZ cannot connect reliably to my bike even though the bike is supported. What else should I check?

Check whether another nearby phone, tablet, watch, training app, or companion app is already connecting to the bike over Bluetooth.

Many fitness devices accept only one active Bluetooth connection for a given service. A device you are not actively using may reconnect automatically in the background and prevent QZ from taking the connection.

To test this:

1. Fully close other fitness apps that know the bike.
2. Temporarily disable Bluetooth on nearby phones or tablets that have previously paired with or used the bike.
3. Power-cycle the bike if necessary.
4. Start QZ first and let it connect before opening the training app that will connect to QZ.

In a confirmed support case, an unnoticed second device was connecting to the bike; removing that competing connection restored QZ connectivity.

## My bike loses resistance control or virtual shifting after a minute, but power and cadence still work. What should I check?

A bike may initially work in QZ and a training app (such as MyWhoosh or Zwift), then stop responding to gradient/resistance or virtual-gear changes after a short time **even while watts and cadence continue updating**. This is not necessarily a complete Bluetooth disconnection. One possible cause is a competing or unwanted Bluetooth heart-rate connection.

To isolate this kind of problem:

1. **Test QZ without the training app.** Connect QZ to the physical bike, leave MyWhoosh/Zwift/other training apps closed or disconnected, and check that QZ can still change the bike's resistance after several minutes. If QZ alone is stable, focus next on how the training app pairs with QZ; if it fails even alone, investigate the direct bike-to-QZ connection instead.
2. In **QZ Settings > Heart Rate Options**, enable **Disable HRM from the machinery** while testing. This prevents QZ from using heart-rate readings supplied by the bike.
3. Keep **Heart rate service outside FTMS** disabled in QZ for the test, if that option is available.
4. In the training app's device-pairing screen, **disconnect or unpair the heart-rate sensor** associated with QZ/the bike. Keep QZ paired as the **power/cadence and controllable trainer** so that resistance control continues to use QZ. If you need heart rate, use an independent HR source supported by your setup instead of adding back the suspected conflicting pairing during the test.
5. Reconnect, ride beyond the time when control usually fails, and verify **both** that live metrics still update and that virtual shifting/gradient resistance still work.

**Confirmed short test:** In one two-Android-device setup with a Domyos Training Bike 900 and MyWhoosh, resistance control and virtual shifting stopped after roughly one minute while power and cadence still arrived. QZ controlling the bike alone remained stable. With the HR-related settings and MyWhoosh heart-rate pairing changed as above, the rider reported normal control after approximately ten minutes. A full-length workout had **not yet been confirmed**, and several settings were changed together, so this does **not** prove a single root cause or guarantee that the workaround applies to every bike.

If control still drops, note whether the **QZ-to-bike** connection or only the **training-app-to-QZ control path** is affected, check for other devices/apps connecting to the bike, and collect a QZ debug log covering the failure.

## QZ keeps searching for the wrong device, or for my old treadmill after I replace it. What should I check?

**Manual Device** in **QZ Settings > Advanced Settings** restricts Bluetooth discovery to the selected machine. This is useful when multiple fitness devices are nearby, but a saved selection for an old treadmill or bike can prevent QZ from connecting to its replacement.

1. Open **QZ Settings > Advanced Settings > Manual Device**.
2. To allow automatic discovery, change it to **Disabled**. Alternatively, select the **new** machine's advertised Bluetooth name if you want to force that device.
3. Fully close and restart QZ. Turn on the intended machine and confirm QZ connects to it.

A rider replacing a treadmill confirmed that clearing QZ's Android app data restored connection; the previous treadmill was subsequently identified as the saved **Manual Device**. Check and clear that filter **before** resetting app data, since a data reset may remove local settings and profiles. In another confirmed case, selecting the intended trainer under **Manual Device** restored discovery among multiple nearby machines.

**Wahoo KICKR CORE with a separate crank cadence sensor:** If QZ stays on the connection screen after disabling **Cadence Sensor as a Bike**, or QZ's virtual gear number changes without the expected resistance response, check whether Manual Device is still set to the cadence sensor. Select the physical KICKR CORE under **Manual Device**, keep the crank sensor selected only as an accessory under **Cadence Sensor**, and leave **Cadence Sensor as a Bike** off. Restart QZ with both devices awake. A KICKR CORE v1 rider using QZ on iPhone, Zwift Play and ROUVY on Apple TV confirmed that correcting this mistaken selection restored the trainer connection and that resistance increased correctly with virtual gears. This is a main-device selection issue, not a reason to change the virtual gear ratios or disable an intended cadence-only bike setup.

## MyWhoosh connects to QZ for my Echelon bike, but power stays at 0 W. What should I check?

If the Echelon bike itself is already working normally in QZ and MyWhoosh can see/connect to the QZ device but the workout data remains at zero, check whether **Virtual Echelon** is still enabled from a previous setup or unlock attempt.

1. Open **QZ Settings > Experimental settings**.
2. Disable **Virtual Echelon**.
3. Fully close and restart QZ.
4. Reconnect the Echelon bike, then pair QZ again in MyWhoosh.

**Virtual Echelon** is intended for the Echelon initialization/unlock workflow. It is not normally needed once the bike can connect and operate directly through QZ. In a confirmed support case, disabling this setting and restarting QZ immediately restored data transmission to MyWhoosh.

If the bike itself is locked and QZ explicitly asks you to enable Virtual Echelon for initialization, follow the on-screen unlock instructions first; this troubleshooting step applies when the bike is already operating normally in QZ but the downstream training app receives no metrics.

## My Echelon bike is locked and QZ cannot start it directly. Can I unlock it with a second device?

Yes. For Echelon bikes that require the manufacturer's initialization before they will expose normal workout data, a practical workaround is to use a second phone or tablet only to unlock the bike, then let QZ take over.

1. Keep QZ ready on the primary device, but do not let another training app connect directly to the bike.
2. On a second phone or tablet, use an Echelon-compatible unlock app to connect to and initialize the bike.
3. Once the bike is unlocked, disconnect or close the unlock app so it releases Bluetooth.
4. Start or reconnect QZ on the primary device and verify that cadence, resistance, and power are updating.
5. Connect Zwift, MyWhoosh, ROUVY, or another training app to QZ's virtual device rather than directly to the physical bike.

The unlock step may need to be repeated after the bike is power-cycled. In a confirmed support case with an Echelon EX-7s, this two-device sequence reliably unlocked the bike and QZ then operated normally.

If QZ already connects to and initializes your bike directly, this workaround is unnecessary.

## Can a newer QZ build unlock an Echelon EX-3 or EX-7S without opening the Echelon app on a second device?

Yes, on a QZ build that includes **direct Echelon unlock**. If you previously needed the official Echelon app on a second phone or tablet to start an EX-3 or EX-7S session, update QZ to a build with direct unlock support and try this sequence:

1. Open **QZ Settings > Experimental Settings** and **disable Virtual Echelon**.
2. Save the setting, fully close QZ, and restart it.
3. Connect QZ to the Echelon bike and check that cadence and resistance update and that the bike responds to resistance changes.
4. Start Peloton (or your other training app) on the separate device and use the QZ connection as usual.

**Confirmed on multiple models:** An EX-7S owner reported that this setup worked after updating QZ without reopening the Echelon app. Separately, an **EX-3** owner affected by the firmware lock installed the **iOS TestFlight beta**, kept **Virtual Echelon disabled**, and confirmed that Zwift riding worked again without the second-device unlock. An EX-3 owner affected by a firmware update also confirmed that joining the Google Play beta and updating QZ worked on Android; the exact build and individual control modes were not reported. An Android beta user with an Echelon Connect Sport also confirmed that disabling Virtual Echelon restored the previously missing cadence and speed after a firmware update. Close the official Echelon app on other devices so it does not hold the Bluetooth connection. An owner who identified the bike as an Echelon 5 whose bike beeped on connection but did not supply workout metrics also reported success after installing iOS TestFlight **2.22 (1839)** and disabling **Virtual Echelon**. This confirms the direct-unlock workaround on that beta; ROUVY pairing and resistance-control modes were not separately confirmed. QZ's Echelon bike driver contains a direct unlock handshake. This does not guarantee the same behavior on older QZ builds or every Echelon model/firmware. If direct unlock is unavailable or fails, use the two-device unlock procedure above rather than assuming the bike is unsupported.

**Echelon EX-4S+:** An owner of the 15.6-inch Android 9 console (controller hardware 11.00, firmware 51.16.03) explicitly confirmed live cadence, resistance and power on the December 28, 2026 standard Android nightly without first starting an Echelon session. Use the direct-unlock procedure above, keep **FTMS Bike** disabled for normal Echelon discovery, and close the stock app. This confirms live telemetry from direct initialization on that firmware, not a separate test of physical resistance changes, cold-start repeatability, or automatic control through another app.

## How do I connect a ProForm TDF 5.0 to QZ and MyWhoosh?

For the **ProForm Tour de France TDF 5.0** Wi-Fi connection, enter the bike's current local IP address in **QZ's TDF4 IP** field (not TDF1 IP), and leave **ADB disabled**. Start QZ and confirm that the bike's live power/cadence metrics update before configuring the training app.

To use MyWhoosh, run **QZ on one device** and **MyWhoosh on another**. In QZ enable **Virtual Device** and **Virtual Device Bluetooth**, restart QZ, and connect the physical TDF 5.0 first. In MyWhoosh pair **QZ's advertised virtual trainer** as the power source, rather than the physical bike. If the trainer is not visible, keep QZ in the foreground during discovery and check Bluetooth permissions. A rider confirmed receiving bike metrics in QZ and subsequently connecting MyWhoosh using a separate device; this does not establish automatic resistance control on that particular bike.

If QZ's displayed speed differs from the bike console, the **Speed Based on Power** option under Bike Options changes QZ's speed calculation. The displayed virtual speed in MyWhoosh may still differ because the training app computes its own speed from power.

## My ProForm TDF bike used to connect over Wi-Fi, but QZ suddenly stays on Connecting. What should I check?

QZ's Wi-Fi connection to a ProForm TDF bike uses the bike's configured IP address. If the router assigns the bike a different address through DHCP, QZ can keep trying the old address and no longer connect even though nothing changed in QZ.

1. Check the bike's current IP address on the bike or in your router's connected-device list.
2. Compare it with the **TDF IP** value configured in QZ and update QZ if the address has changed.
3. Restart QZ and reconnect.
4. To prevent the problem from recurring, reserve a fixed DHCP address for the bike in your router, or otherwise configure the router so the bike always receives the same IP.

In a confirmed support case, the bike's IP address had changed; updating the address restored the QZ connection immediately.


## My bike does not have native ERG mode. How can I improve QZ's ERG emulation?

For supported bikes where QZ has to emulate ERG by selecting resistance levels, QZ learns the relationship between **cadence, power, and resistance** and uses that data to choose a resistance for the requested target power.

If ERG is working but the resistance changes are too coarse or QZ jumps between unexpected levels, spend some time building a better power curve:

1. Use a normal free ride with QZ running.
2. Change resistance manually from the bike's own controls/display.
3. Pedal through the resistance levels you normally use for ERG workouts.
4. Stay on each resistance level for roughly 30 seconds at a cadence similar to the cadence you normally use in ERG mode.
5. Repeat across a useful range of resistance levels and power outputs.

You do not need Zwift open during this learning phase; QZ is the component collecting the cadence/power/resistance relationship. You also do not need to run Zwift's trainer calibration for this QZ-emulated ERG setup. If Zwift's calibration screen waits for the device, it can be ignored for this workflow.

The more representative data QZ has around your normal cadence and power range, the better it can estimate which resistance level should produce a requested wattage. On bikes with discrete resistance levels, some jumps can still be unavoidable because an exact target power may fall between two available levels.

In a confirmed support case, QZ's ERG emulation was working on a bike without native ERG; the recommended learning procedure was then used to improve the resistance selection for ramp workouts.

### Can I keep a manually refined ERG calibration table unchanged while using automatic resistance control?

Yes, in a build containing the experimental **Lock ERG Calibration Table** option in [PR #6399](https://github.com/cagnulein/qdomyos-zwift/pull/6399). Under **Settings > Bike Options**, enable this option after saving a backup of your calibration table. It is off by default. When enabled, QZ stops automatic collection of calibration points while continuing to use the saved table to calculate resistance for ERG. Turning it off resumes automatic learning.

An Echelon rider using an external power meter confirmed this behavior during a roughly 30-minute Zwift ERG workout on iOS TestFlight **2.22 (1824)**: automatic resistance control continued using the imported table, and the post-workout settings export contained a table identical to the original imported table. This confirms the feature in that beta; the PR is not yet merged into master. The lock does not add smoothing, prevent explicit calibration resets, limit resistance changes or guarantee improved ERG tracking. Keep a backup before unlocking or resetting a tuned table.

## MyWhoosh cannot discover QZ's virtual trainer on an Echelon console. Which virtual-device options should I check?

If QZ is already connected to an unlocked Echelon bike and its own metrics work, but MyWhoosh on another device cannot see QZ as a trainer, check for special-purpose virtual-device options left enabled in **Experimental Settings**.

1. Keep the normal **Virtual Bluetooth Device** enabled.
2. Disable **Virtual iFit**, **Virtual Echelon**, and **Virtual Only Heart Rate** if they were enabled for previous experiments or setup procedures.
3. Fully close and restart QZ, reconnect it to the physical bike, and then rescan for QZ's virtual trainer from MyWhoosh.
4. Pair MyWhoosh with the QZ virtual trainer rather than directly with the Echelon bike.

In a confirmed Echelon EX-4S+ support case, disabling Virtual iFit and Virtual Echelon alone did not restore discovery. After **Virtual Only Heart Rate** was also disabled, MyWhoosh immediately recognized QZ. This does not isolate a single setting as the cause; the working configuration had all three special-purpose modes disabled.

**Exception:** If your bike still requires the **Virtual Echelon** unlock handshake, complete that separate unlock procedure first. These steps apply when the bike is already unlocked and QZ needs to advertise a normal trainer to MyWhoosh.

## QZ connects to my devices, but the dashboard tiles have disappeared. How do I restore them?

If QZ opens to its main screen without the expected speed, cadence, power, or gear tiles, try running QZ's initial **setup wizard** again to restore the dashboard layout. After completing the wizard, return to the main screen and check that the tiles have reappeared before investigating the bike connection or virtual gearing.

A support user explicitly confirmed that rerunning the wizard restored missing tiles while QZ was still detecting the connected Wahoo devices. This is a dashboard-layout issue, not evidence that the trainer itself has lost Bluetooth connectivity.

## My Wahoo KICKR is detected but will not connect or provide metrics. Could an old Bluetooth pairing be involved?

An old system-level Bluetooth pairing can leave stale service information on a phone. In addition to checking for competing fitness apps or nearby phones:

1. Close QZ and other training apps.
2. In the phone's Bluetooth settings, find the trainer's saved pairing, if present, and choose **Forget/Unpair**.
3. Power-cycle the trainer and reopen QZ to let it discover and connect again.
4. If the issue persists, try QZ with the trainer on a second phone to distinguish phone-specific Bluetooth cache behavior from a trainer problem.

**Confirmed Android fix:** A KICKR CORE 2 owner explicitly reported that deleting the saved KICKR pairing in **Android Bluetooth settings** restored QZ's connection and live metrics. Let QZ discover the trainer again instead of manually re-pairing it in Android first. This confirms the pairing reset for that phone, not a universal cause of all KICKR failures. A separate Zwift Ride handlebar-shifting issue remained unresolved and should be diagnosed independently.

## My Thinkrider X5 shows virtual gear changes in Zwift but the trainer does not change resistance. What should I check?

First confirm QZ receives the trainer's metrics and that Zwift pairs **QZ** as the controllable/resistance device, not just as a power source.

In a confirmed Android support case, the successful troubleshooting instructions were to update QZ to a current **Play Store beta** build, set **FTMS Bike** under **QZ Settings > Bike Options** to **Disabled** if a device was manually forced there, restart QZ, and test again. The rider confirmed resistance control worked afterward. Since the two changes were made together, the thread does not isolate which one fixed the problem. Do not disable FTMS indiscriminately on unrelated trainers.

## Why can Schwinn IC4 resistance in QZ differ from the console?

The Schwinn IC4 is supported by QZ. Its QZ driver receives cadence and power over Bluetooth and uses those readings to calculate a resistance estimate. That estimate can vary with pedaling effort even when the physical resistance knob has not moved.

Under **Bike Options**, QZ offers Schwinn resistance conversion variants and a resistance smoothing setting. Compare the QZ and console values at a steady cadence before adjusting the mapping. These settings change the reported resistance representation, not the physical knob calibration.

**Watt Gain** and **Watt Offset** can adjust power reported by QZ but cannot calibrate the bike's own power sensor. The **speed calculated from power** setting can also make QZ speed and distance differ from the console. These behaviors are verified in QZ's Schwinn IC4 driver and metric settings; no customer-specific calibration fix was confirmed.

## My ERG target power keeps falling by about 5 W while I pedal. Could Automatic Virtual Shifting be responsible?

Yes. **Automatic Virtual Shifting** can change QZ's virtual gear when cadence crosses its configured thresholds. In a standalone ERG/power-target setup, repeated downshifts can also reduce the **target power** in small steps. This is different from normal instantaneous power fluctuations while pedalling.

1. In **QZ Settings**, find **Automatic Virtual Shifting** and temporarily disable it. Restart QZ if needed.
2. Enable the **Target Watt / Target Power** dashboard tile under **Tiles Options**. Set a target (for example, 100 W), then compare the displayed target while stopped and while pedalling.
3. If the target previously fell repeatedly during pedalling but now stays at the requested value, review the automatic-shifting cadence thresholds before turning the feature back on.
4. Test third-party ERG or terrain control separately; fixing local automatic shifts does not prove that MyWhoosh or another app is sending power/resistance commands.

**Confirmed results:** One rider's low cadence (about 40–55 RPM) stayed below an automatic downshift threshold of 65 RPM, triggering repeated downshifts and roughly 5 W reductions until the target reached zero. After correcting the unwanted Automatic Virtual Shifting configuration, the rider reported QZ working. In another confirmed Zwift Ride/KICKR CORE 2 case, a cadence of **30–37 RPM** with a **65 RPM / 2-second** downshift threshold repeatedly returned the virtual gear to **1** and made the controller vibrate every two seconds, even at the lowest gear. Disabling Automatic Virtual Shifting restored manual shifting. If you see repeated gear-down vibrations **only while pedalling**, check this setting before changing the gear table or re-pairing the controller. The cadence thresholds and feature enablement are present in QZ's settings code. In a separate SUPERUN S1 + MyWhoosh case, a rider reported a more realistic relationship between cadence and power after disabling Automatic Virtual Shifting, without installing the separate ERG test patch. This confirms the improvement from the setting change, not the accuracy of the bike's ERG calibration at every cadence.

An Android **Domyos EB 520 B** owner troubleshooting unresponsive resistance reported that physical resistance changed smoothly again after disabling **Enable Automatic Virtual Shifting** under **Bike Options > Automatic Virtual Shifting**. The report confirms the setting change and physical response, but not remote terrain control in MyWhoosh: pairing QZ to MyWhoosh on the same Android phone was not successful in the subsequent test. Do not treat this as proof of a firmware lock or a same-phone bridge fix.

## QZ reads my Domyos X12 bike's data, but changing Target Resistance does not move the bike. What can I try?

First confirm QZ receives cadence and power and that the bike has **electronically controlled resistance**. Test the **Resistance** tile's + / − controls while pedalling: if **Target Resistance** changes in QZ but the physical resistance stays unchanged, try **QZ Settings > Bike Options > Domyos Options > Ignore FTMS**. Enable it, fully restart QZ, reconnect, and repeat the manual resistance test.

A Domyos X12 rider explicitly confirmed that enabling **Ignore FTMS** restored physical resistance control. This is a device-specific workaround, **not** a recommendation to disable FTMS on every bike. The same rider also needed to adjust **Zwift Resistance Offset** when a workout immediately requested maximum resistance; see the [resistance baseline guidance](#zwift-auto-resistance-is-working-but-flat-resistance-or-gradient-changes-feel-wrong-which-settings-should-i-adjust) rather than copying someone else's offset value blindly.


## My Keiser M3i stops showing metrics in QZ after previously working. Could the Manual Device selection be wrong?

Check **QZ Settings > Advanced Settings > Manual Device** before reinstalling the app. If it is set to **WiFi** while you are using a Keiser M3i, change the selection to the **M3** bike entry, then return to the dashboard and pedal to check for live data. Keep other apps from connecting directly to the bike during the test.

**Confirmed result:** In an Android Keiser M3i setup, the dashboard fields reappeared immediately after changing the advanced device selection from **WiFi** to **M3**. This establishes that QZ was receiving bike data again; the downstream MyWhoosh connection was not separately confirmed in that reply. QZ also has a dedicated M3i bike implementation. If you later connect MyWhoosh, run it on a separate device and pair it to QZ's virtual trainer rather than directly to the bike.

## My Hammer ErgoMotion bike connects but cadence/RPM stays at zero. What can I try?

If QZ detects a Hammer ErgoMotion bike but RPM does not update, first check **QZ Settings > iConsole settings** and enable the **iConsole bike** option. If this alone does not help, open **QZ Settings > Bike Options > FTMS Bike**, set the manually selected FTMS bike to **Disabled**, and confirm with **OK**. Reconnect the bike and pedal to check whether RPM updates.

In a confirmed Hammer ErgoMotion support case, enabling the iConsole bike option alone did not fix the zero-RPM reading. After the rider disabled the forced **FTMS Bike** selection, they explicitly confirmed that QZ worked. This is a device-specific troubleshooting step: do not disable a correctly configured FTMS connection for other bikes without a reason.

## My Echelon bike with an external cadence sensor shows cadence but no speed or watts in QZ. What should I check?

If an Echelon bike relies on a separate cadence sensor, first make sure QZ is paired with the sensor in **cadence mode**, not its speed mode. Some dual-mode sensors advertise different Bluetooth names when their mode changes. Under **Settings > Accessories > Cadence Sensor**, select the name currently advertised in cadence mode; keep **Cadence Sensor as a Bike** and **Cadence Sensor as a Treadmill** disabled when the Echelon is the main bike. Close the sensor manufacturer's app before reconnecting QZ.

If cadence starts updating but **Speed** and **Watt** remain zero, check **Advanced Settings**: disable **Speed Calculates on Power / Speed Power Based**, set **Watt Gain = 1**, **Watt Offset = 0**, and **Speed Offset = 0**. Disable **Automatic Virtual Shifting** and **Virtual Echelon** if they were enabled for an unrelated setup. Restart QZ and verify positive speed and watts **before** pairing QZ as the power and cadence source in Zwift on a second device.

A rider with an Echelon Connect bike and a dual-mode external cadence sensor confirmed that this configuration restored QZ speed and power and made the Zwift avatar move. The thread involved several settings changes, so it does not isolate one universal cause. These steps are for this external-cadence setup, not a reason to reset calibrated settings on other bikes.

## My BKOOL Smart Bike v1 connects to QZ but its virtual bike does not move in ROUVY. What should I check?

If the **BKOOL Smart Bike v1** is the primary bike connected to QZ, check that you have **not also selected the same bike under Accessories > Power Sensor**. Set that external **Power Sensor** selection to **Disabled**, and clear any manually forced selection of the BKOOL under **Bike Options > FTMS Bike**. Confirm the changes and fully restart QZ. Connect the physical bike to QZ first, verify its live metrics, then connect ROUVY to the virtual QZ trainer on your other device.

A BKOOL Smart Bike v1 rider reported that ROUVY began working after clearing these duplicate/manual sensor selections. Both selections were changed in the confirmed test, so their individual effects were not isolated. Do not remove a legitimate external power meter or a required FTMS selection on an unrelated trainer.

## My Echelon EX3 becomes much too hard during a MyWhoosh ERG workout. What configuration should I check?

Under **Settings > Bike Options > Echelon Bike Options**, disable **Change gears using knob (Experimental)**. Set QZ's **Gears** tile to **0**, restart QZ and verify that it remains at 0. Keep **Auto Resistance enabled**, then test a short ERG interval at an easy target and comfortable cadence without adjusting the knob.

An EX3 rider explicitly confirmed working ERG mode with this configuration. The knob-to-gears option can convert resistance changes reported by the bike into virtual gear changes; disabling it and clearing the current gear removes that additional control input. This is a confirmed configuration workaround, not a universal fix for every ERG problem.

## Why can QZ speed fall slowly after I stop pedalling with a cadence sensor?

When **Speed calculates on Power** is enabled, QZ's cadence-sensor bike driver uses a power-based cycling simulation that carries the previous speed into the next calculation. Virtual coasting can therefore continue after cadence reaches zero. To use cadence-linked speed instead, disable that option in QZ Settings: this driver then calculates speed as cadence multiplied by **Cadence Sensor Speed Ratio**.

Check QZ with the downstream training app closed first. A training app can calculate its own virtual speed, so its avatar continuing to coast is a separate observation from QZ's speed tile. This explains the verified calculation modes; it is not a confirmed fix for Bluetooth reconnection problems.

## What serial-port setting should I use for a classic Daum ergometer connected to Android by USB?

Under **Settings > Bike Options > Daum Bike Options**, set **Serial Port** to `usb`, press **OK**, and restart QZ with the USB-to-RS232 adapter connected. Accept Android's USB access permission if prompted. This is the USB serial setup supported by the current Android implementation; pairing a Bluetooth Classic serial adapter in Android settings does not configure this USB connection. It does not guarantee compatibility with every adapter or Daum model.

## My Toputure TEB5 reports unrealistically high watts in QZ or MyWhoosh. Is there a dedicated power formula?

Yes. On a QZ build containing the Toputure power calculation, open **Settings > Bike Options > Toputure Bikes** and enable **Toputure TEB1**. Despite the setting name, the current FTMS bike driver also uses this switch for recognized Toputure TEB5 models, applying their own cadence/resistance-based formula instead of the standard reported power.

Restart QZ, check the watts at several comfortable cadence and resistance combinations before pairing MyWhoosh, and avoid changing Watt Gain or Watt Offset blindly. If the setting is missing, update to a build that contains it; the Android beta was sufficient in the confirmed case.

A Toputure TEB5 rider confirmed that the beta and dedicated setting produced much more realistic figures. These watts are estimated, not independently measured mechanical power.

## My Schwinn IC3.5 is discovered but QZ shows no live exercise data. Which setting should I check?

Select the bike's advertised Bluetooth name under **Settings > Bike Options > FTMS Bike**, press OK, and completely close and reopen QZ. Keep other training apps disconnected during this test.

An iPhone user with a Schwinn IC3.5 confirmed that explicitly selecting the FTMS Bike resolved the missing data even though the correct bike was already selected in Manual Device. The FTMS Bike setting chooses the protocol/device configuration; Manual Device alone does not necessarily select the correct driver.

## Why does QZ show cadence and speed while pedalling but no watts until I press Start?

If the power reading works normally after starting the QZ session, check **Settings > Advanced Settings > Instant Power on Pause**. Enable it if you want watts to be calculated while the session is paused as well. The setting is off by default, as documented in the current settings UI.

This does not start workout recording or fix missing power packets from a trainer. If watts also remain zero during an active session, troubleshoot the physical device connection separately.

## My Echelon bike connects, but live metrics and resistance control no longer work. What should I check?

If you manually selected the Echelon under **Settings > Bike Options > FTMS Bike**, set that selector to **Disabled**, press **OK**, and fully restart QZ. Let QZ discover the bike automatically, then verify that the metrics update and the **Resistance** tile changes the physical resistance before reconnecting another training app.

An Echelon rider confirmed that clearing this selection restored both resistance control and live metrics. QZ has a dedicated Echelon driver; forcing the generic FTMS selection is not necessary for this proprietary Bluetooth connection. Do not clear a required FTMS selection on an unrelated trainer.

For an Echelon Connect EX-3 using the proprietary Echelon protocol, QZ can display cadence, resistance, estimated watts, speed and distance. Its Echelon driver calculates speed and distance and estimates power from cadence and resistance; these are not necessarily measurements sent directly by the console. Completed activities can be uploaded to Garmin Connect or Strava. If the bike's firmware requires unlocking before telemetry is available, see the [Echelon direct-unlock guidance above](#can-a-newer-qz-build-unlock-an-echelon-ex-3-or-ex-7s-without-opening-the-echelon-app-on-a-second-device).

## QZ changes virtual gear numbers with Zwift Click, but my Wahoo KICKR does not change effort. What should I check?

If both the on-screen gear buttons and Click change the gear number in QZ but physical effort stays the same, try the alternative Wahoo gear-control mode.

1. Close the other training app and connect the KICKR and Click to QZ.
2. Under **Settings > Bike Options > Wahoo Options**, enable **Without Wheel Diameter Protocol**, then fully restart QZ.
3. Pedal steadily with QZ alone, shifting up and down to check whether the physical resistance changes before reconnecting the training app.

A KICKR v5 owner using QZ 2.22.0 and two-piece Zwift Click V2 confirmed that this restored the effort response. In the previous mode, the trainer acknowledged wheel-circumference commands but effort did not change. The alternative uses grade-based control rather than wheel-circumference writes. This is a confirmed workaround for that symptom, not a requirement on all KICKR trainers. See [Wahoo physical gearing configuration](zwift.md).

**KICKR CORE 2 with Zwift Cog and Click:** An iPhone user confirmed that watts increased during a QZ-only ride after enabling the same option and testing several successive gears at a steady cadence. A single gear step may be difficult to feel even when the trainer accepts the command. Test a few gears up and back down at a comfortable cadence before assuming shifting is broken. If you want more separation between local gear steps, use the [custom gear table](zwift.md#can-i-make-the-24-virtual-gears-non-linear-for-zwift-click-in-rouvy) in grade-based mode; increasing its offset spacing does not guarantee proportional increases in watts.

## My Merach S29 Aura reports cadence and power, but QZ cannot change resistance. What should I try?

In **Settings > Advanced Settings**, enable both **Use Resistance instead of Inclination** and **Resistance Compatibility**. Restart QZ, reconnect the bike and test a few small resistance changes directly from QZ before opening a training app.

The current FTMS bike driver uses the two settings together to encode resistance in tenths of a level instead of the legacy single-byte value. A Merach S29 Aura owner confirmed actual resistance changes using a QZ test build with this configuration. The same rider subsequently confirmed automatic resistance changes during a flat Zwift ride followed by a short climb, observing resistance level increases as the gradient crossed whole percentage points. The exact test-build number and behavior on a longer ride were not established; the observed increments are not a universal gradient-to-resistance mapping. Use these options for the applicable resistance-command problem, not as defaults for every trainer. See [issue #6404](https://github.com/cagnulein/qdomyos-zwift/issues/6404).

## Can QZ estimate power from my manually adjusted Merach S15 resistance knob?

The Merach S15 (Bluetooth name prefix `MRK-S15-`) has a manual resistance knob. The bike can report cadence-derived power while failing to report the selected resistance level. On a build including the experimental change in [PR #6437](https://github.com/cagnulein/qdomyos-zwift/pull/6437), QZ can estimate watts using cadence and a manually selected resistance level instead.

1. Enable **Custom CSC Resistance/Watt Table** under **Cadence Sensor Options**.
2. Select the resistance level in QZ (1–16) and manually match the bike's physical knob to that level each time you change it.
3. Leave **Watt Gain** at 1 and **Watt Offset** at 0 if you want the unscaled table estimate.

An owner confirmed on iOS TestFlight **2.22 (1833)** that changing the selected level with Auto Resistance enabled changed the displayed watts and that the table could be adjusted. This is a confirmed test-build feature, not a released feature at the time of writing. The watts are estimates, not measured power; QZ cannot turn the physical knob automatically, and the test does not establish power accuracy.

## Can I use QZ with a Yesoul G1M bike while screen casting to its display?

Yes, in a confirmed setup with two iPhones and a wired connection to the Yesoul display. The Yesoul app and QZ may compete for the bike's Bluetooth connection, so separate the screen-casting connection from the bike's data connection.

1. If the Yesoul display requires activation, follow the prompts in the official Yesoul Fitness app on the first iPhone.
2. Connect the phone you want to mirror to the display using the appropriate Yesoul screen-casting cable. Verify that mirroring works.
3. Leave the cable connected, disconnect the bike from the Yesoul app and close that app. Open QZ on the second iPhone and connect it to the bike.
4. While pedalling, verify that the display continues mirroring and that QZ receives changing metrics.

The owner confirmed that disconnecting the Yesoul app while leaving the cable connected restored simultaneous screen casting and QZ connectivity, with live speed and cadence in QZ. This does not bypass Yesoul's screen activation or membership requirements, establish support for wireless casting, or confirm that every metric matches the Yesoul app.

## QZ shows cadence and resistance, but watts, speed and distance are all zero. Could a power calibration setting be responsible?

Check **Settings > Advanced Settings > Watt Gain**. If it is set to **0**, QZ's power multiplier suppresses the reported watts. When **Speed calculates on Power** is enabled, speed and distance may remain at zero too because the speed calculation has no usable power input.

Unless you have a measured calibration that requires different values, restore **Watt Gain = 1.00** and **Watt Offset = 0**, save and restart QZ. Reconnect the bike and check the metrics while pedalling before pairing a training app.

A **Merach S26S** owner confirmed this restored the missing metrics. This verifies recovery of the readings, not their absolute accuracy. Do not reset a valid power calibration on other equipment merely because its speed differs from the training app's virtual speed.

## Why does the current Watts tile show zero with NPE CABLE and Speed Calculates on Power enabled?

In older builds the NPE CABLE driver could clear valid power while the virtual speed was still zero, before a separate cadence notification arrived. If **Speed calculates on Power** is enabled and current watts stay at zero despite nonzero average or maximum watts, update to a QZ build containing [PR #6137](https://github.com/cagnulein/qdomyos-zwift/pull/6137), which is merged into master.

An NPE CABLE user confirmed the updated build worked after testing this configuration. The fix is specific to the CABLE driver in power-based speed mode; it is not a general zero-watts fix for unrelated Bluetooth power meters.

## My MYX bike transmits cadence but very low power. Can I recalibrate its Bluetooth power sensor without the original subscription app?

For the MYX bike with a compatible Bluetooth Cycling Power sensor advertising with the `BKSNSR` prefix, standard offset compensation may restore usable power when the sensor sends very low watts even during pedalling.

1. Close QZ, MyWhoosh and other apps using the sensor. Wake the sensor, then get off the bike and leave the left crank pointing straight up, without any load or movement.
2. Connect to the sensor using **nRF Connect for Mobile**. In the Cycling Power service, enable indications for the **Cycling Power Control Point** characteristic (`0x2A66`).
3. Write only **`0C`** in hexadecimal using Write with Response (standard offset compensation). Keep the crank still for about 30 seconds. A response beginning with `20 0C 01` or `10 0C 01` indicates success. If the enhanced compensation command `10` has returned `10 10 02`, that indicates the enhanced operation is unsupported, not that standard compensation necessarily fails.
4. After a successful response, disconnect and close nRF Connect (leave Bluetooth enabled), reopen QZ and check power and cadence while pedalling. Only then connect MyWhoosh to QZ's virtual bike.

A MYX owner confirmed that the standard calibration restored variable power in QZ on iOS and that the bike then worked with MyWhoosh. Resistance on that bike remained manually controlled by the knob. This is a sensor-specific confirmed procedure, consistent with the [MYX bridge's calibration implementation](https://github.com/bnevets27/MYX-Power-Cadence-Bridge/blob/main/src/main.cpp); do not write arbitrary commands to other sensors or repeat a successful calibration. Restoring usable readings does not establish accurate absolute power.

## FortiusANT sends speed from my Tacx Bushido to QZ, but watts and cadence are missing. What should I select?

FortiusANT can expose separate ANT+ trainer (FE-C), power (PWR) and speed/cadence channels. On Android QZ 2.20.29, a Bushido owner restored watts and cadence while retaining speed by selecting FortiusANT's separate power channel:

1. Keep FortiusANT running and leave the existing trainer connection in place. Disconnect any unnecessary external power meters from QZ for this test.
2. Open **Settings > Bike Options > Technogym Bike Options**, enable **Group Cycle** and set **ANT+ Bike Device Number (0=Auto)** to the separate **PWR** device number shown by your own FortiusANT installation, not its FE-C device number.
3. Save and restart QZ. If asked to select the trainer, choose the FE-C trainer channel. Pedal and check that speed, watts and cadence update.

Group Cycle selects the ANT+ metric-reading path here; it does not mean the Bushido is a Technogym bike. The owner confirmed all three live readings, but cadence could remain stale after disconnecting. This is a metrics workaround, not verification of QZ's automatic resistance control through FortiusANT.

## My Sunny SF-B1805 SMART bike is detected, but its readings stay at zero. What should I try?

Use the FTMS bike driver, not a standalone cycling sensor as the equipment source.

1. Close SunnyFit and other apps using the bike. Under **Settings > Bike Options > FTMS Bike**, select the bike's actual Bluetooth name (normally beginning with `SF-B1805`).
2. Disable **Cadence Sensor as a Bike** and **Speed Sensor as a Bike** if they were enabled for this setup. Remove stale external sensor selections that are not in use.
3. If an older build connects without updating metrics, enable **Settings > Bike Options > Hammer Racer Bike Options > Enable support** for its restricted FTMS startup behavior. Save and fully restart QZ. Current development code also selects that startup behavior automatically for Bluetooth names beginning with `SF-B1805`.

An iPhone owner confirmed live cadence, speed, power and displayed resistance after enabling Hammer Racer support and restarting, followed by successful data reception in Zwift. That does not establish power accuracy or automatic resistance control.

The tested console sent instantaneous watts through FTMS but did not include a resistance level. QZ therefore calculated an equivalent resistance from the received power and cadence; that fallback resistance does **not** generate the watts sent to Zwift. The owner observed that the reported watts and resistance did not materially change when the physical knob was turned at similar cadence. Changing a resistance offset cannot recover the physical knob position or correct the underlying power measurement. Leave Watt Gain and Offset at their defaults unless you have a reference measurement; an independent compatible power meter is an alternative for measured watts.

## Does the Daum Premium 8i work over TCP/IP on iOS?

iOS TCP/IP support for the Daum Premium ergometer is being tested in [PR #6508](https://github.com/cagnulein/qdomyos-zwift/pull/6508). It is separate from the classic Daum USB serial option on Android. In an iOS test build containing the TCP discovery change, set **Settings > Bike Options > Daum Bike Options > Serial Port** to `tcp://<ergometer-ip>:<port>` using the actual address and port of your ergometer. This change does not add iOS serial support.

An owner of the **Daum Premium 8i** confirmed that QZ 2.22 TestFlight build **1842** detected the ergometer and displayed watts, cadence and workout time matching its console. The same network and settings did not work in main-branch build **1848**, while reinstalling build 1842 restored the connection immediately. If testing this branch, keep the known working build in TestFlight rather than letting an automatic update replace it with a build without the fix.

The PR is still unmerged; the test confirms local telemetry on that specific build, not controlled power changes, ROUVY pairing or stable iOS release support.
