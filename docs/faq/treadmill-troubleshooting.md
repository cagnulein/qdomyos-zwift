# Treadmill troubleshooting

## Domyos Run 500: QZ remains paused after starting or resuming on the treadmill console

On a Domyos Run 500, QZ may continue to display live speed and incline while its workout session remains **paused** after Start or Resume is pressed on the treadmill console. Live readings alone do not mean that QZ is recording: elapsed workout data, distance, averages and maxima may not advance during the paused interval.

For reliable recording, **press Play/Start in QZ as well** whenever you start or resume the workout from the treadmill console. Alternatively, start the session from QZ. A user confirmed that enabling **Horizon 7.8 start issue** helped with this setup, but console-driven resume still required manually starting QZ's session. Check that the QZ workout timer is advancing before relying on the recording. This is distinct from the treadmill belt's own Start/Pause controls.

Short Android tests on this setup also confirmed live speed and incline controls and recording with the phone screen locked; longer background sessions were not established by those tests.

## Can QZ automatically finish and save a workout when I press Stop on the treadmill console?

In a build containing [PR #6469](https://github.com/cagnulein/qdomyos-zwift/pull/6469), merged into master, enable **Settings > Treadmill Options > Save workout when treadmill stops** (off by default). This setting uses the console Stop notification from a compatible FTMS treadmill to finish the QZ session and open the workout summary, including when the session was paused. A Pause notification or a zero speed reading alone does not finish the workout. This is separate from automatically stopping the belt at the end of a training program.

A Domyos Run 500 owner confirmed three short Android test-build scenarios: Start/Stop, Start/Pause/Resume/Stop, and Stop while paused. QZ ended the session and showed its summary in all three tests. Strava was not configured, so automatic upload and longer sessions were not verified. Do not assume the setting is already present in the stable release or that every treadmill sends a compatible Stop notification.

## Domyos Run 500 is detected on iPhone, but QZ stays at zero and the controls do not respond. What should I try?

Seeing the treadmill's Bluetooth name (such as `Domyos-TC-1600`) in QZ does not mean that initialization has completed. If the console is awake and competing apps are closed but the dashboard still shows zero, try disabling **Enable Virtual Device** in **Settings > Experimental Features**, then fully close and reopen QZ. Leave the belt stationary and do not load an automatic workout while checking the connection.

A Run 500 owner using QZ 2.21.6 on iOS explicitly confirmed that disabling this setting restored the connection on the first attempt, after manual device selection and restarting the treadmill had not helped. This workaround is suitable for using QZ locally; disabling the virtual device prevents other training apps from pairing with QZ's virtual machine. For a bridge to Zwift, a separate Run 500 owner confirmed that a newer iOS TestFlight beta worked with **Enable Virtual Device** enabled and **Settings > Heart Rate Options > Heart Rate service outside FTMS** switched **ON** (the reported UI position). Fully restart QZ after changing the settings. This confirms local and Zwift connectivity on that beta and is not a universal heart-rate setting recommendation. It does not establish safe automatic treadmill control or pause/stop behavior. If the machine moves unexpectedly, disable automatic control, stop it using the physical controls or safety key, and do not resume automatic use until the issue is resolved.

## QZ is connected to my treadmill, but the session or distance is not updating. What should I check?

First check whether the QZ workout session itself is paused. If the **Play** button at the top of QZ is flashing, press it to resume/start the QZ session.

The QZ Play button controls the QZ workout session; it does not necessarily start the treadmill belt. Depending on the treadmill, you may still need to press Start on the treadmill itself.

If speed is updating but distance is still not behaving correctly, check **QZ Settings > Treadmill options > Treadmill Direct Distance**. Some treadmills do not provide a usable direct distance value. In that case, disable **Treadmill Direct Distance** so QZ calculates distance from speed over time instead.

In a confirmed support case, the session/distance started working after correcting these settings. QZ's current treadmill implementation also calculates distance from speed when `Treadmill Direct Distance` is disabled.

## BH Fitness LX90TFT: distance is too low or the workout timer stays at zero

On a BH Fitness LX90TFT (Bluetooth name starting with `T01_`), a confirmed support case showed that the treadmill's direct distance counter could report roughly one tenth of the distance shown on the console. QZ could also enter automatic pause if the session was started before the belt began moving.

1. Open **QZ Settings > Treadmill Options** and disable **Treadmill Direct Distance**.
2. Fully close and restart QZ.
3. Start the treadmill from its own console before pressing **Play** in QZ.
4. Check that the QZ workout timer advances and compare the recorded distance with the treadmill console.

With these steps, the user confirmed that QZ and the console reported the same distance. QZ calculates distance from speed over time instead of using the treadmill's direct counter.

This workaround addresses workout recording, not remote speed control. On the tested LX90TFT firmware, FTMS Set Target Speed returned an unsupported-operation response; incline control was reported to work. Do not assume that other BH Fitness models or firmware versions have the same capabilities.

## My Horizon treadmill connects to QZ but behaves incorrectly or does not expose all expected data/control. What should I try?

Some Horizon treadmills expose both Horizon's proprietary Bluetooth service and the standard FTMS service. If QZ connects but the treadmill behaves incorrectly, try forcing QZ to use FTMS instead of the proprietary Horizon protocol.

1. Open **QZ Settings > Treadmill Options > Horizon Treadmill options**.
2. Enable **Force Using FTMS**.
3. Restart QZ and reconnect the treadmill.

This setting is especially relevant when the treadmill advertises a usable FTMS service. QZ's Horizon implementation explicitly detects this situation and can prompt the user to enable **Force Using FTMS**. In a confirmed Horizon 7.4AT support case, enabling it resolved most of the connection/control issues.

Note that some treadmill consoles disable their physical controls while an app has an active Bluetooth control connection. That behavior can be firmware-specific and is separate from QZ's protocol selection.

**Horizon T202-04:** QZ has a dedicated command path for this older T202 variant; it does not use all of the same commands as later Horizon models. Support was tested on a physical T202-04 by the contributor and merged in [#6385](https://github.com/cagnulein/qdomyos-zwift/pull/6385). Use a build that includes this change before assuming a communication failure is a settings issue. The same contributor subsequently confirmed that the iOS build sent for testing worked as well. The exact iOS build number and individual control modes were not reported. This establishes support for the tested model, not every T202 revision or a particular App Store release.

**Horizon Paragon X: the treadmill stops when QZ requests a speed change.** If the generic FTMS mode is enabled, try the dedicated Horizon protocol instead: under **Settings > Treadmill Options > Horizon Treadmill Options**, disable **Force Using FTMS**, leave **Paragon X** enabled, and fully restart QZ. An owner confirmed the suggested configuration worked after reporting that speed changes stopped the treadmill. The owner did not report separate results for every speed and incline command or the exact build. Test small changes separately at low speed with the belt unoccupied and the physical STOP and safety key accessible. This is a model-specific alternative to forcing FTMS, not a general recommendation to disable FTMS on all Horizon treadmills.

**Horizon Paragon X: Zwift incline does not move the treadmill.** If QZ is already connected and the treadmill supports physical incline control, check that **Simulate Inclination with Speed** is disabled. A Paragon X rider explicitly confirmed that physical incline started following Zwift's hills after disabling this option. Test at a low speed with the emergency stop accessible. This fixed incline control only; the rider's separate stop and stale-speed reporting issues were still under investigation.

## My Horizon 7.4AT is set to km/h, but QZ shows a value about 1.609 times higher. How can I keep Peloton automatic speed control working?

On some Horizon 7.4AT setups, the proprietary Horizon protocol can report a speed value that QZ interprets as miles per hour even though the treadmill itself is configured for km/h. A typical symptom is that the treadmill shows **0.8** while QZ shows about **1.3 km/h**.

If enabling **Force Using FTMS** fixes the displayed speed but causes Peloton automatic treadmill speed control to stop working, keep the Horizon proprietary protocol and correct the conversion with the speed gain instead:

1. Keep the treadmill itself configured for **km/h**.
2. Set QZ to **km/h**.
3. Open **QZ Settings > Treadmill Options > Horizon Treadmill options** and leave **Force Using FTMS** disabled.
4. Set **Speed Gain** to **0.621371**. If the field does not accept that many digits, **0.6214** is fine.
5. Set **Speed Offset** to **0**.
6. Restart QZ and reconnect the treadmill.

`0.621371` is the inverse of the miles-to-kilometers conversion factor, so it cancels the unwanted `x 1.60934` conversion in this case.

This setup was confirmed on a Horizon 7.4AT to correct the displayed km/h value while preserving Peloton automatic speed control through QZ.

Because **Speed Gain** also participates in QZ's treadmill speed-control path, verify both directions after changing it: manually set a simple treadmill speed and confirm QZ displays the same value, then start a Peloton treadmill workout and confirm an automatically requested speed produces the expected treadmill speed.

**Newer experimental alternative:** QZ 2.22 TestFlight build 1857 from [draft PR #5051](https://github.com/cagnulein/qdomyos-zwift/pull/5051) adds a protocol-specific speed-unit setting. For a console whose proprietary speed values are already in km/h, leave **Force Using FTMS** off and set **Horizon 7.4AT speed is in miles** off. This is separate from the display units. Review any Speed Gain previously used solely to compensate for the incorrect conversion; do not apply the conversion correction twice.

A Horizon 7.4AT owner tested this iOS build with those settings: speed in QZ matched the console, speed commands worked in both directions, and manual incline changes stayed in sync. A subsequent short Zwift run also confirmed correct reported speed and physical automatic incline changes, with no further incline commands after Stop. Peloton automatic speed on this experimental build and FTMS mode were not tested. The older workaround above remains relevant to builds without the new setting; this TestFlight result does not establish stable-store availability.

## My Adidas T-800 High Incline shows an incline 6% higher in QZ, or ignores QZ speed/incline controls. How do I fix it?

The Adidas T-800 High Incline has a **-6% to +40%** incline range. QZ has dedicated handling for this range, so do not compensate for the +6% mismatch with the generic **Treadmill Inclination Offset** setting.

Instead:

1. Open **QZ Settings > Treadmill Options > FTMS Treadmill**.
2. Select the treadmill's exact Bluetooth name, for example `ADIDAS xxxx`.
3. Fully close QZ and restart it.
4. Test the incline again. A treadmill incline of 0% should now also appear as 0% in QZ.

You can also configure **Treadmill minimum incline = -6** and **Treadmill maximum incline = 40**. If you use Zwift automatic incline, set **Zwift Max Incline = 40** as well.

This setup was explicitly confirmed to resolve a +6% incline display mismatch on an Adidas T-800 High Incline. The current QZ implementation recognizes Adidas treadmills and applies dedicated minimum/maximum incline handling for the -6% to +40% range.

**If QZ displays speed and incline but its Speed + / Incline + tiles do not control the treadmill**, the same exact-name **FTMS Treadmill** selection and full QZ restart are worth checking. In a separate confirmed Adidas T-800 support case, selecting the advertised `ADIDAS xxxx` name restored control of both speed and incline. Test only small changes at a safe, low treadmill speed. Receiving FTMS metrics alone does not guarantee that a treadmill accepts control commands.

## Zwift incline through QZ feels about twice as steep as expected. What should I change?

When QZ is using Zwift auto-inclination, the inclination received from Zwift is transformed with QZ's **Zwift Inclination Gain** and **Zwift Inclination Offset** settings. The current calculation is:

`calculated inclination = raw Zwift inclination × gain + offset`

If the treadmill response feels roughly twice as strong as expected, use this as a starting point:

1. Set **Zwift Inclination Gain** to **0.5**.
2. Set **Zwift Inclination Offset** to **0**.
3. Test several climbs and descents and adjust only if your treadmill or personal preference requires it.

The gain changes the scale of every grade change, while the offset shifts the whole range up or down. Do not use the offset to correct a proportional mismatch.

This setup was confirmed in a Wahoo KICKR RUN support case where a gain of 0.5 produced the expected incline behavior. The same 0.5 starting value was also used successfully while validating automatic Zwift incline on another supported treadmill.

## Strava does not show the treadmill elevation gain recorded by QZ. What should I change?

If QZ records the incline/elevation correctly but Strava does not display the elevation gain, enable **Strava Virtual Activity** in QZ.

QZ writes treadmill activities differently depending on this setting:

- with **Strava Virtual Activity = ON**, the FIT activity is marked as a **Virtual Activity**;
- with **Strava Virtual Activity = OFF** and the treadmill tag enabled, the FIT activity is marked as **Treadmill/Indoor**.

Strava can hide the elevation for activities tagged as treadmill/indoor even when the FIT file contains the elevation data. In a confirmed support case, removing the indoor/treadmill classification made the elevation visible in Strava, while keeping the virtual classification still showed it correctly.

First, enable **Strava Virtual Activity Tag** under **QZ Settings > Advanced Settings**.

### What if Strava still hides the elevation gain?

Enable **Strava Synthetic GPS Track** under **QZ Settings > Advanced Settings** as well (available since [PR #5805](https://github.com/cagnulein/qdomyos-zwift/pull/5805)). A user tested this feature and confirmed that Strava displayed the elevation gain from a virtual workout after synthetic GPS was enabled.

The setting works as follows:

- Both **Strava Virtual Activity Tag** and **Strava Synthetic GPS Track** must be enabled.
- It applies to **virtual treadmill, bike, and elliptical workouts** recorded **without real GPS**. It is **off by default**.
- QZ writes a fictional GPS route into the exported FIT file, using the workout's recorded distance to advance along the route. The original recorded altitude, accumulated ascent/descent, distance and duration are retained.
- When the workout has real GPS data, QZ leaves the real GPS track unchanged rather than inserting synthetic coordinates.
- Record a **new activity** after enabling the setting; it does not modify FIT files or Strava activities already uploaded.

**Important:** The route is **not a real location**. It can appear as a map in Strava or any other service importing the FIT file. Enable the feature only if you are comfortable with a fictional GPS trace. Its effect on the displayed elevation has been confirmed in a user test, but other services may process the FIT fields differently.

## My treadmill only changes incline in 1% increments. Why do 0.5% commands not work as expected?

Set **Inclination Step** in QZ's advanced treadmill settings to match the smallest incline increment supported by the treadmill. For a treadmill that only accepts whole-percent changes, set **Inclination Step = 1**.

QZ uses this setting to round requested incline values to a supported step before sending them to the treadmill. For example, with a 1% step, half-percent targets are rounded to whole-percent commands instead of repeatedly requesting an unsupported intermediate value.

This was confirmed in a support case where treadmill incline control was working but 0.5% changes were not: the treadmill itself only adjusted in 1% intervals, so setting the QZ inclination step to 1 matched the hardware behavior. A LifeSmart treadmill owner also confirmed that changing Inclination Step from 0.5 to 1, saving and restarting QZ restored physical incline control. Previously QZ repeatedly requested 0.5% while the treadmill reported 0%. The separate Garmin heart-rate connection was not resolved by this setting. A BGYM DD05 FTMS walking-pad owner also confirmed that setting Inclination Step to 1 restored manual incline control; the machine did not respond correctly to fractional incline requests. A Megagym Infinity Pro owner (Bluetooth name beginning with FS-) likewise confirmed physical incline movement after setting **Inclination Step = 1**, saving and restarting QZ, with **Simulate Inclination with Speed** disabled. The treadmill accepted a fractional request but did not move until the increment matched its physical console. Manual incline control and, in a subsequent test, MyWhoosh automatic incline were both confirmed on that machine. See [MyWhoosh Running pairing and gradient setup](mywhoosh.md).

An Orion Sprint C4 FitShow treadmill owner (Bluetooth name beginning with `FS-`) also confirmed on the Android beta that changing **Settings > Advanced Settings > Inclination Step** from 0.5 to 1 restored both increase and decrease from QZ's incline controls; the owner kept **Inclination Overrides** at 1:1. The setting is just below Minimum Inclination. This confirms manual incline increments on that setup, not pause/resume behavior or whether incline remains unchanged when speed changes.

In a later test on the Orion Sprint C4, the owner confirmed that speed, incline and elapsed time stayed in sync when pausing and resuming from both QZ and the physical buttons, using Android 2.22.0 test build `87057fe2a80b` from [PR #6394](https://github.com/cagnulein/qdomyos-zwift/pull/6394). The FitShow pause/resume correction was subsequently extracted and merged into master in [PR #6541](https://github.com/cagnulein/qdomyos-zwift/pull/6541). The isolated revision was not separately hardware-tested in this confirmation; other FitShow devices, route playback and stable-store availability were not established.

## Can Zwift automatically control both treadmill incline and speed through QZ?

QZ can use the Zwift integration for **automatic inclination**. Configure your Zwift credentials in QZ and enable the Zwift auto-inclination option.

Zwift does not provide QZ with a treadmill target speed in the same way, so Zwift cannot directly drive automatic treadmill speed through this integration.

If you want automatic speed changes for a structured workout, recreate the workout in the **QZ workout editor** and run it from QZ. QZ can then control the treadmill speed according to the workout steps while the Zwift integration supplies the inclination information.

## Can I use a Stryd footpod with a non-smart treadmill and send the data to Zwift through QZ?

Yes. If the treadmill itself has no FTMS or other usable fitness connection, QZ can connect directly to a **Stryd** sensor and use it as the treadmill data source, then expose the resulting treadmill data to Zwift.

A Garmin Virtual Run or Garmin Companion bridge is not required for this setup.

1. Pair the Stryd sensor directly with QZ.
2. Configure the external power/running sensor to be used as the treadmill source in QZ.
3. If the reported running speed needs calibration, use QZ's speed gain adjustment.
4. When the treadmill does not report inclination, enter the treadmill incline manually in QZ.
5. Pair Zwift with QZ as the treadmill source.

QZ's current Stryd implementation supports using the external sensor as a treadmill source, including the `power_sensor_as_treadmill` configuration.

## How can I temporarily hold my treadmill incline instead of following Zwift's automatic incline?

If QZ is following Zwift's automatic incline but you want to hold a manually selected incline (for example, during a cooldown), tap the **magnet / auto-resistance icon** at the top of QZ to pause automatic control. Set the desired incline using the treadmill's own controls and leave QZ connected to continue recording the treadmill's reported speed, incline and elevation gain.

The toggle pauses **automatic speed control as well as incline control**; it is not an incline-only lock. Tap it again to request automatic control when needed, but verify that incoming Zwift grade updates actually resume before relying on it for a subsequent climb.

In a confirmed treadmill support case, pausing automatic control allowed the user to hold a 15% incline while continuing to record the workout. The user also reported that automatic incline did not reliably resume afterward; that separate problem remains under investigation.

## My Echelon Stride shows the correct speed number but the wrong km/h or mph units in QZ. What should I check?

**Separate the units reported by the treadmill from the units QZ displays.** The Echelon Stride may report speed in **km/h** even when you prefer to see miles in the QZ interface. Enabling **Miles unit from the device** in that situation makes QZ interpret the incoming km/h number as mph and apply an unnecessary conversion.

1. Open **QZ Settings > Treadmill Options > Echelon Options**.
2. If the Stride's own console reports **km/h**, set **Miles unit from the device** to **OFF**.
3. If you want QZ's interface to show mph and miles, leave **Settings > General Options > Use Miles unit in UI** enabled. This is a separate display setting.
4. Fully close and restart QZ, reconnect the treadmill and compare its speed with QZ. For example, **4 km/h** on the treadmill should be about **2.5 mph** in QZ when miles are selected for display.

**Confirmed result:** This configuration corrected the km/mile mismatch in an Echelon Stride support case. QZ's Echelon Stride driver uses the incoming-device miles flag to decide whether to multiply received speed by approximately 1.60934; the UI units are handled separately.

This corrects **speed/distance units**, not a separate problem where the manufacturer's app has difficulty unlocking or reconnecting to the Stride.

## QZ treadmill Speed + / Speed - buttons change speed by 0.5 km/h. Can I make them change by 0.1 km/h?

Yes, **if your treadmill driver and hardware support 0.1 km/h increments**. The **Speed Step** setting controls the size of the steps requested when using QZ's speed up/down controls.

1. Open **QZ Settings > Treadmill Options** and locate **Speed Step**.
2. Change it from **0.5** (the normal default when using km/h) to **0.1**, then tap **OK** to save.
3. Return to QZ's dashboard and test Speed + and Speed - at a slow, safe speed, checking the treadmill's actual response.

**Confirmed result:** In a Sportstech F75 Android-serial support test, the QZ speed controls initially changed by 0.5 km/h. Changing **Speed Step** to **0.1** restored the expected 0.1 km/h increments; the user explicitly confirmed the result.

The QZ settings UI exposes `treadmill_step_speed`; the speed-control code uses the **greater of the configured Speed Step and the device driver's minimum speed step**. Therefore, entering 0.1 does **not** override a treadmill that only accepts larger increments. This changes the QZ speed-control step, not the machine's physical speed capability. If using miles in the QZ interface, the setting is presented in the selected display units.

## Can I add customizable treadmill speed buttons such as 5 km/h and 10 km/h to the QZ dashboard?

**Yes.** QZ has built-in **Preset Speed** dashboard tiles, so you do not need to program a workout or modify the treadmill's physical console buttons to create quick speed targets.

1. Open **QZ Settings > Tiles Options**.
2. Find **Preset Speed 1**, **Preset Speed 2**, etc. Enable the presets you want displayed. QZ provides **ten** configurable preset-speed tiles.
3. For each enabled preset, set the target **speed** and a descriptive **label** (for example, `5 km/h` and `10 km/h`), then save the fields using **OK**.
4. Return to the QZ dashboard and use those preset tiles to request the configured speed on a connected, controllable treadmill.

This capability is **verified in QZ code**: `settings-tiles.qml` defines the ten preset-speed values/labels and `homeform.cpp` routes a pressed preset to the treadmill's `changeSpeed()` function. It was discussed in support as an alternative to customizing the treadmill's physical buttons, but it was **not separately validated on that customer's specific device**.

**Safety:** Preset buttons can request a substantial speed change. Start with modest targets and test with the belt clear of people before using them while running. Actual behavior depends on whether the treadmill supports speed commands from QZ and on its acceleration behavior.

## Why does Garmin Connect label my QZ treadmill workout as Walking instead of Running?

QZ's workout export distinguishes **Walking** from **Running** using the treadmill session's average speed. By default, a treadmill activity averaging **6.5 km/h or less** (with a nonzero average) is classified as Walking in the generated FIT activity. This is independent of whether a Garmin watch is in **Virtual Run** mode.

If you want future treadmill activities classified as **Running** regardless of that speed threshold, enable **Force Running Activity** under **QZ Settings > Treadmill Options**, save the setting, and record a new workout. This changes the activity type exported by QZ; it does not retroactively reclassify activities already uploaded to Garmin Connect.

This behavior is verified in QZ's FIT export code (`qfit.cpp`) and the `treadmill_force_running_activity` setting. It is capability/setup guidance, not a customer-confirmed fix for every Garmin Connect display issue.


## My treadmill speed in QZ is consistently a little high or low. Can I correct it for future workouts?

Yes. Under **QZ Settings > Advanced Settings**, **Speed Offset** corrects a fixed difference, while **Speed Gain** corrects a proportional difference. QZ's speed-metric code applies the adjustment to positive readings as:

`adjusted speed = reported speed × Speed Gain + Speed Offset`

- If the treadmill displays **10.0 km/h** but QZ reads **9.5 km/h**, try **Speed Offset = +0.5** with **Speed Gain = 1**.
- If the treadmill displays **10.0 km/h** but QZ reads **9.0 km/h**, try **Speed Gain = 10 / 9 ≈ 1.111** with **Speed Offset = 0**.

First check that the treadmill and QZ use the **same speed units** (km/h or mph). Save the setting, restart QZ and compare readings at a **safe, steady belt speed**. The correction affects **future** QZ readings and recordings; it does not rewrite already-saved workouts. Because these settings can also affect QZ's treadmill control calculations, carefully verify any automatic speed commands after changing them.

This is a code-verified capability that was requested after a **Hammer Fly Run 4.0** owner confirmed QZ connectivity. The owner did not yet report back after applying the speed correction, so it is not presented as a confirmed calibration outcome.

## My treadmill changes speed unexpectedly when a workout changes incline. How can I keep the programmed speed?

If a structured treadmill workout has a fixed speed (such as a QZ XML row with `forcespeed="1"`) but QZ suddenly slows down or accelerates when the incline changes, first check the **PID inclination compensation** setting.

1. Open **QZ Settings > Training Program Options**.
2. Enable **PID Ignore Inclination**.
3. Fully close and restart QZ.
4. Retest with a low, safe speed, checking that the treadmill follows both the programmed speed and the incline steps. Keep the treadmill emergency stop accessible.

This setting prevents the HR PID incline-compensation path from recalculating speed to preserve estimated power when incline changes. It is **separate** from **Treadmill Auto-adjust speed by power** (`treadmill_follow_wattage`), and `speed_power_based` is not the same treadmill control.

**Confirmed result:** In a fixed-speed training program, QZ previously requested 9.0 km/h after the workout requested 4.5 km/h when incline changed, despite the Treadmill Auto-adjust speed by power option already being off. With **PID Ignore Inclination** enabled, the treadmill held **3.0 km/h** through incline steps from **0% to 12% and back**. This is a verified workaround, not a complete code fix: see [issue #5520](https://github.com/cagnulein/qdomyos-zwift/issues/5520) for protecting explicit workout targets from accidental PID overrides.

**Also check power-following mode:** For a workout with explicit speed and incline targets, disable **Settings > Treadmill Options > Treadmill Auto-adjust speed by power** and enable **Training Program Options > PID Ignore Inclination**, then restart QZ. A Body Power FT80 owner reported unexpected speed reductions and incorrect recovery speeds during programmed intervals. After changing the settings, the rider confirmed that both speed and incline followed the program; the new log showed stable interval speeds and correct recovery targets. The support thread does not isolate the effect of every setting. Start with a short, low-speed test and keep the physical emergency stop accessible.

If you intentionally want speed to change to preserve running power during a climb, leave power-following or PID inclination compensation active only when that behavior is desired, and verify it cautiously.


## My Reebok FR30Z shows speed in QZ but QZ cannot change the treadmill speed. Can I force FTMS?

Yes, on a Reebok FR30Z that advertises the standard **Fitness Machine Service (FTMS, UUID 0x1826)**, the generic FTMS treadmill path may provide speed control when QZ's automatically selected Reebok-specific path does not.

1. Check the treadmill's advertised Bluetooth name and services with nRF Connect. In a confirmed setup it appeared as **REEBOK 0340** and exposed **FTMS (0x1826)**.
2. In **QZ Settings > Treadmill Options > FTMS Treadmill**, select the treadmill's **exact advertised Bluetooth name**.
3. Fully close and restart QZ, then reconnect.
4. Start the belt from the console at a safe, low speed. Verify the live speed in QZ and test one small change using QZ's Speed + / - buttons before trying a short interval workout.

**Confirmed result:** A Reebok FR30Z owner reported that both QZ speed buttons and a short programmed-workout test controlled the belt after forcing the FTMS treadmill profile. This does **not** establish that every FR30Z firmware accepts FTMS commands, nor that a full workout or automatic incline was tested. Do not force FTMS on a machine that does not expose that service.

**Another confirmed FR30Z setup:** An Android user on QZ 2.22.0 reported that training started working after selecting their treadmill under **FTMS Treadmill** and enabling **Treadmill Speed Forcing** in **Treadmill Options**. Previously, the console indicated Bluetooth connection but launching the workout did not start the treadmill. Select your own advertised Bluetooth name rather than copying another unit's identifier. The user had also enabled **Force Running Activity**; that affects the exported FIT activity type, not belt control, and is not required to correct a speed-control issue. The successful setup was reported as a whole; the effect of each control setting was not tested in isolation. Test at low speed with nobody on the belt and the physical stop accessible.

## My ProForm 600i connects but stops shortly after starting. Which NordicTrack profile can I try?

If a ProForm 600i is discovered by QZ but the treadmill stops a few seconds after starting, try the available profiles under **QZ Settings > Treadmill Options > ProForm/NordicTrack Options > Specific Model**, restarting QZ after each change.

A ProForm 600i owner reported that the **NordicTrack T6.5S v83** profile appeared to work after other profiles caused short starts or stops. They could then connect QZ to MyWhoosh. This is a **model-specific starting point**, not proof that all ProForm 600i firmware versions use that protocol.

**Limitation:** The same user still reported that **automatic incline from MyWhoosh was not working**. Check live speed and the treadmill's basic start/stop behavior first, then test speed and incline control separately at safe settings. Do not assume MyWhoosh auto-incline is supported by this profile without further verification.

## QZ can read my Toorx FTMS treadmill, but its speed controls do not respond. Which settings should I try?

For a Toorx treadmill using QZ's FTMS/iConsole handling, two settings may be needed together:

1. In **QZ Settings > iConsole Options**, enable **Toorx FTMS Treadmill**.
2. In **QZ Settings > Treadmill Options > FTMS Treadmill**, select the treadmill's advertised Bluetooth name and confirm the selection.
3. Restart QZ, reconnect the treadmill, and test a small **Speed +** change while standing safely clear of the belt.

A rider explicitly confirmed that enabling **both** settings restored QZ's treadmill speed control. In a separate Runna test, the same setup successfully passed speed commands through QZ for about **10 minutes**. This does **not** confirm every Runna workout transition or long-session reliability: an earlier test reported that Runna stopped sending commands after about 30 seconds, and later automatic speed transitions were not yet tested.

## Runna reports that the treadmill is incompatible even though QZ receives its speed and incline commands. What should I try?

Start the QZ workout session **before** starting the Runna workout. Connect QZ to the treadmill, start the treadmill belt at a safe low speed if required by its console, press **Start** in QZ, and verify that QZ's **Elapsed** timer is increasing rather than remaining at `00:00:00`. Only then connect Runna to QZ's virtual treadmill and start the Runna workout.

In a confirmed support test, QZ had previously remained paused with an elapsed time of zero while Runna's speed and incline commands still reached the treadmill. Starting QZ first allowed its timer to advance alongside the treadmill timer, and Runna connected and sent speed/incline commands during the subsequent test. The user reported that this sequence appeared to work. This is a useful workaround to try, **not a guarantee** that every Runna interval transition or treadmill model will work.

For Runna to connect to QZ as a treadmill, QZ's **Virtual Device Bluetooth** must be enabled. If the incompatibility warning persists, capture a QZ debug log including the transition between workout steps.

### Runna ends the workout but my Recoil treadmill keeps moving. Is there a fix?

A Recoil owner confirmed that Stop worked on the Android test APK from [PR #6417](https://github.com/cagnulein/qdomyos-zwift/pull/6417) (build revision `4f94eb8`). The earlier symptom was that the belt continued at its minimum speed after Runna ended the workout. A general FTMS treadmill Stop/Pause forwarding change has subsequently been merged in [PR #6421](https://github.com/cagnulein/qdomyos-zwift/pull/6421). Use a build containing that change; the owner has not yet confirmed the equivalent master-based nightly on the Recoil or reported separate physical results for Pause.

To check the updated behavior, run a short low-speed test with the belt unoccupied, press Pause and then Finish Workout in Runna, and verify that the belt actually stops. Keep the physical STOP button and safety key accessible and stop physically if the belt continues moving. An app acknowledging a Stop command is not an emergency stop or proof of a physical stop.

## My Yesoul T5 Max appears in Zwift but not in QZ. How can I select it?

With Zwift and any other app that might connect to the treadmill **fully closed**, open **QZ Settings > Treadmill Options > FTMS Treadmill** and select the treadmill's advertised Bluetooth name. Scroll the device list if necessary, confirm the selection, then **fully close and restart QZ** while the treadmill is powered on and advertising. Check that live treadmill metrics appear in QZ before opening Zwift again.

A Yesoul T5 Max owner confirmed that the treadmill was detected after applying the FTMS selection during the QZ restart procedure. This confirms discovery/connection for that setup, not automatic speed or incline control on every T5 Max firmware. Do not force the FTMS profile for unrelated treadmills without checking that they expose the FTMS service.

## My treadmill speed buttons do nothing or immediately reduce the belt to its minimum speed. What should I check?

If QZ displays the treadmill's actual speed correctly and incline control works, but Speed + / Speed - requests are ignored or send the belt straight to its minimum speed, check the configured speed limits before changing the Bluetooth profile.

1. In **QZ Settings > Treadmill Options**, check the maximum treadmill speed (`treadmill_speed_max`). It must be a suitable non-zero value within the machine's rated speed range; a low limit is sufficient for an initial test.
2. Check that the minimum speed is appropriate (normally 0), and save the settings. **Speed Step** controls the requested increment, not the maximum speed.
3. Restart QZ and test the speed buttons with other training apps disconnected, at low speed while standing off the belt. Keep the physical Stop button and safety key accessible.

**Confirmed result:** A FitShow treadmill user reported that QZ speed changes were ineffective or reduced the belt to 1 km/h. The debug log showed a maximum speed of 0. Setting a non-zero maximum restored manual speed control. QZ's treadmill code clamps requested speed to this configured maximum. This does not establish that Pause or Stop works; test those separately and always use the physical stop controls if the treadmill does not respond.

## My NordicTrack Commercial LE shows metrics, but QZ cannot change the incline. What can I try?

For the **Commercial LE with a non-touch LCD console**, disable the manually selected **FTMS Treadmill** option and select **Nordictrack Ultra LE** in QZ's NordicTrack treadmill options, then restart QZ and retest. This combination restored control in a confirmed Commercial LE support case. It is not a universal profile recommendation for other NordicTrack treadmills.

**Speed and incline telemetry stops near 3 km:** For the affected Commercial LE profile, use an Android build containing [merged PR #6313](https://github.com/cagnulein/qdomyos-zwift/pull/6313). Earlier code could discard valid telemetry once the console's cumulative field exceeded 3000. A Commercial LE owner confirmed speed and incline continued updating through a 30-minute QZ workout covering more than 5 km in the combined test build for #6313/#6350. This verifies recovery of live treadmill telemetry beyond the previous threshold; it does not verify every console revision or every individual speed command.

## My Capital Sports Infinity Track connects to QZ but shows no metrics or stops unexpectedly. What should I try?

The tested Capital Sports Infinity Track uses a FitShow Bluetooth protocol variant. Forcing the generic FTMS treadmill profile may result in a connection without live metrics; disabling FTMS alone may still leave the treadmill stopping unexpectedly.

1. Open **QZ Settings > Treadmill Options** and set **FTMS Treadmill** to **Disabled**.
2. Enable **AnyRun** in the treadmill options. This selects an alternative FitShow protocol initialization.
3. Fully close QZ. Start the treadmill from its console, then reopen QZ and check that live metrics update.
4. If using MyWhoosh, open it after QZ has connected and pair it with QZ.

**Confirmed result:** In a short support test, this configuration restored live treadmill data in both QZ and MyWhoosh. Longer-session stability, including whether unexpected stops are fully resolved, and remote speed/incline control have not yet been confirmed.

Test at the lowest speed while standing clear of the belt, with the physical stop controls accessible. If metrics remain missing or unexpected stops recur, share a fresh QZ debug log. Do not enable AnyRun indiscriminately for unrelated treadmill models. See [issue #6030](https://github.com/cagnulein/qdomyos-zwift/issues/6030).

## My Wi-Fi Freemotion 790 works in QZ, but Kinomap or BitGym on an iPad receives no speed. What should I check?

If QZ on an iPhone already reads and controls your Freemotion 790 Interactive treadmill over Wi-Fi, keep that working machine connection. The connection from QZ to the training app is a separate virtual Bluetooth connection.

- Enable **Enable Virtual Device**, **Virtual Device Bluetooth**, and **iOS Peloton Workaround** (the latter is an iOS setting, not a requirement to use Peloton).
- Disable **Garmin Bluetooth Sensor**, **Treadmill as a Bike**, and **Virtual Heart Only** for this normal treadmill-bridge setup.
- Fully close and restart QZ. Close other receiving apps, connect QZ to the treadmill, start the QZ session and keep QZ in the foreground.
- On the iPad, open Kinomap and select QZ's virtual FTMS treadmill rather than the physical treadmill. Test BitGym separately and select QZ's running sensor if offered.

A Freemotion 790 owner confirmed that both Kinomap and BitGym received live speed after following this configuration. The rider also reported that Kinomap appeared to control the treadmill's incline. The individual contribution of each setting and long-session incline reliability were not isolated.

If the console and receiving apps show 2.8 mph but QZ shows approximately 4.5, first check **General Options > Use Miles unit in UI**: 2.8 mph is about 4.5 km/h. The rider identified this display-unit mismatch in the confirmed setup. Do not change Speed Gain merely to convert the display from km/h to mph.

## Can I manually enter my running speed for Zwift if the gym treadmill has no Bluetooth or footpod?

Yes. QZ's **Fake Treadmill** mode creates a simulated treadmill without a physical fitness-device connection. It accepts manually selected speed and incline and can advertise a virtual treadmill over Bluetooth.

1. In **Settings > Experimental Settings**, enable **Fake Treadmill** and the normal virtual-device and Bluetooth options. Leave **Treadmill as a Bike** disabled when you want running rather than cycling.
2. Restart QZ, start the QZ session and use its speed and incline tile controls to match the values on the gym treadmill. The values in QZ are simulated; adjust them whenever you change the physical treadmill.
3. Run Zwift on a second device, select running mode, and pair the virtual running speed source advertised by QZ. Check that the avatar moves at the entered speed.

The manual speed and incline behavior and creation of the virtual treadmill are implemented in QZ's current Fake Treadmill driver. The specific customer's setup had not yet been tested, and compatibility with MyWhoosh Running or simultaneous watch pairing was not confirmed. Fake Treadmill cannot physically control a disconnected treadmill or independently measure belt speed. Use the actual treadmill controls and safety stop.

## Can I estimate treadmill calories using a walking/running model instead of estimated watts?

Yes, in builds that include **Treadmill Calories from Walking/Running Model**. Search QZ Settings for this option and enable it, then check your profile's weight, height, age and sex and verify the live speed and incline. The option is disabled by default.

When applicable, QZ estimates energy expenditure using belt speed, incline and those personal parameters, selecting a walking or running model according to a height-dependent transition speed. Turning the option off restores the default power-based calculation. If the console supplies calories or an external sensor supplies measured power, those sources retain priority; heart-rate-based calorie calculation also takes priority when enabled and valid heart rate is available.

This is verified in the current settings and treadmill calorie implementation. It does not guarantee that the result matches the treadmill's own calorie counter or actual energy expenditure. The Horizon 7.0AT-02 support case that prompted this question had not yet confirmed the results of changing this setting.

## How can I see my distance during a treadmill workout?

Enable **Odometer** in **Settings > Tiles Options** and adjust its order to place it prominently on the dashboard. The tile displays the distance accumulated by QZ in the selected distance units, rather than a countdown to the next interval. Its name, visibility and treadmill distance update are implemented in the current QZ dashboard code.

If the tile appears but its value remains zero while the belt is moving, check the session and direct-distance settings described above rather than assuming a hidden tile is the cause.

## My BGYM DD05 returns to the previous speed when a training-program row changes speed and incline. Is there a workaround?

On the tested DD05 with QZ 2.22 (build 1448), the treadmill accepted both speed and incline commands, but returned to its previous speed immediately after receiving the incline command. Manual control worked with **Inclination Step = 1**. This differs from QZ's PID incline compensation: the reported test had heart-rate PID disabled.

Split a combined speed/incline step into two consecutive XML rows: first change only incline, then request the new speed while keeping the same incline. For example, instead of a single 60-second step, the tested workaround used:

```xml
<rows>
    <row duration="00:00:10" inclination="8" forcespeed="0" />
    <row duration="00:00:50" speed="3.5" inclination="8" forcespeed="1" />
</rows>
```

Adapt the values and durations to your workout and equipment. Test at a comfortable low speed with the physical stop control accessible. The first row intentionally leaves speed unchanged for ten seconds. The owner confirmed that the split-row program followed both targets correctly. A device-specific software correction was being tested separately; this workaround does not establish that the correction is available in every release.

## My Echelon Stride 40 Sport console goes blank when QZ connects. Is there a way to restore the display?

In a confirmed Stride 40 Sport setup, the entire physical display went blank when QZ connected, while the physical Start/Stop and other buttons continued to work. The same behavior occurred with the official Echelon app, which displayed the workout metrics on its own screen. Closing QZ restored the physical console display.

If you see the same behavior, use the app dashboard to view the workout metrics while connected. Stop the workout normally before closing QZ if you want to return to the physical console display. This observation is specific to the tested model and does not establish that every blank display is normal. If physical controls stop responding or the treadmill does not operate as expected, stop using it and investigate separately.

## My ProForm 105 CST shows incline increasing while I run, even though its deck has manual incline. What should I do?

For the ProForm 105 CST **PETL38817.0** with manually adjustable incline feet and no console incline controls, use the **ProForm 105 CST** profile rather than forcing the generic FTMS Treadmill profile. Earlier QZ builds could interpret a distance counter as incline, producing an increasing grade while running.

Use a QZ build containing [PR #6369](https://github.com/cagnulein/qdomyos-zwift/pull/6369). Adjust the physical deck according to the treadmill manual first. Then use QZ's **Incline + / -** buttons to enter the actual grade manually. These buttons set the grade used by QZ; they do not measure or physically move the deck. Do not expect automatic incline commands to change that manually entered grade.

An owner of this model confirmed on iOS TestFlight build **1812** that the displayed incline no longer increased with distance, the manually entered 1.5% grade stayed constant, and speed continued to update. The fix is merged into master, but availability in the stable store release was not confirmed. The measured physical grade and downstream elevation export were not validated in that test.

## My ProForm Power 545i shows data, but QZ or Kinomap cannot control it after connecting. What should I check?

For the ProForm Power 545i (PETL79817.0, Bluetooth name `I_TL`), an owner confirmed Android control with the **ProForm/NordicTrack Generic (Experimental)** profile in the test build from [PR #6334](https://github.com/cagnulein/qdomyos-zwift/pull/6334). That change has now been merged into master; use a build containing it. The hardware result is for the Android experimental profile, not a confirmation that an older store build or iOS has the same behavior.

1. Close the other training apps, select the experimental profile under **Treadmill Options > Proform/Nordictrack Options > Specific Model**, and restart QZ.
2. With the treadmill stationary, allow initialization to finish before pressing Start in QZ. In this setup, waiting about 30 seconds after connection was a useful troubleshooting step; this is not a universal startup delay.
3. With the belt unoccupied and the physical STOP and safety key available, verify Start and small speed/incline changes from QZ first. Then connect Kinomap without restarting QZ and verify automatic incline changes. Stop physically if anything behaves unexpectedly.

After a successful QZ Start, the owner confirmed physical speed and incline changes from QZ and automatic Kinomap incline changes; logs confirmed Kinomap requests from 0% to 3%. The console also reported zero speed setpoint following QZ Stop. Automatic speed control and iOS compatibility have not been established for this setup.

If QZ opens as though a workout is already running while the treadmill is stationary, enable **Pause on Start (Treadmill)** (labelled **Pause when App Starts** under **Treadmill Options** in the current settings catalog). Restart QZ. The same owner explicitly confirmed that QZ then opened paused and the treadmill could be started without first stopping the QZ workout. This fixes the initial QZ workout state, independently of remote Stop from Kinomap.

**Kinomap Stop:** After testing Android build `9d2dff5`, which included the Stop forwarding change in [PR #6421](https://github.com/cagnulein/qdomyos-zwift/pull/6421), the same owner explicitly confirmed that pressing Stop in Kinomap physically stopped the belt without intervention in QZ or at the console during the completed test. Automatic incline continued to work. The Stop change has been merged into master; use a build containing it. This confirms remote Stop on the tested Android setup with the experimental profile, not every treadmill, remote Pause, automatic speed, or iOS. Never rely on a remote app or software acknowledgment as an emergency stop; keep the physical STOP and safety key accessible.

See [treadmill control diagnostics](../support-diagnostics/treadmill-controls.md#qz-reads-treadmill-metrics-but-some-commands-do-not-work) if control still fails.

## My ProForm Power 995i reports speed and incline, but the QZ controls do not move the treadmill. What should I try?

A ProForm Power 995i owner using QZ 2.20.29 on Android could read live speed and incline with the dedicated 995i profile, but its manual control commands had no effect. Switching to the **ProForm/NordicTrack Generic (Experimental)** profile in the December 28, 2026 Android nightly restored control. This profile is available in builds containing the merged [PR #6334](https://github.com/cagnulein/qdomyos-zwift/pull/6334).

1. In a build containing the experimental profile, open **Settings > Treadmill Options > ProForm/NordicTrack Options > Specific Model** and select **ProForm/NordicTrack Generic (Experimental)** instead of ProForm 995i.
2. Fully close QZ and any competing iFIT app, restart QZ and wait for the connection to finish.
3. With the belt unoccupied, safety key attached and physical STOP within reach, press **Start in QZ**, then test small manual speed and incline changes. Verify Stop; if anything behaves unexpectedly, use the physical safety controls.

The owner explicitly confirmed physical Start and speed and incline increases/decreases from QZ; the follow-up test also showed speed returning to zero following QZ Stop. The same owner subsequently confirmed that Zwift could communicate with and control the treadmill through QZ. Specific Zwift control modes and complete automatic workouts were not separately verified. These are confirmed Android experimental-profile results for that 995i console, not a guarantee for other console revisions, iOS or stable-store availability.

## My ProForm 905 CST connects to QZ, but its speed and incline controls do not respond. What should I try?

On a ProForm 905 CST (PFTL10916, console firmware v80.44, Bluetooth name `I_TL`), an owner using an Android QZ test APK confirmed that control began working after starting the treadmill from QZ with the **ProForm/NordicTrack Generic (Experimental)** profile enabled.

1. Select the experimental profile under **Settings > Treadmill Options > ProForm/NordicTrack Options > Specific Model**.
2. With the treadmill stopped, fully close and restart QZ and wait for it to connect.
3. With the belt unoccupied, safety key attached and physical STOP within reach, press **Start in QZ** rather than starting from the treadmill console.
4. Test small manual speed and incline changes before connecting a training app. Stop physically if anything behaves unexpectedly.

The owner reported successful control during a brief Zwift route test after starting from QZ; the 505 CST and 705 CST profiles had not been able to start the treadmill from QZ. Incline appeared higher than expected during the short test, so incline calibration, longer automatic workouts and remote Stop are not confirmed. The exact APK build number was not reported. The result is specific to the tested Android experimental profile, not a guarantee for other firmware, iOS or older builds.

## Can QZ run an XML workout on a BH ZX20 Dual (PAFERS)?

**Experimental iOS hardware result:** An owner tested the BH ZX20 Dual with QZ 2.22 TestFlight build **1840**, containing experimental ZX20 driver work from [PR #6422](https://github.com/cagnulein/qdomyos-zwift/pull/6422). The owner explicitly confirmed a complete 1 → 2 → 1 km/h XML workout with automatic stop at the end, and a separate 0 → 1 → 2 → 0% incline sequence.

The tested driver accepts whole-kilometre-per-hour speed targets only. Decimal speed requests (such as 1.3 and 2.7 km/h) were rejected rather than rounded to another speed. The console can report decimal speeds, but setting them via the Bluetooth protocol has not been established. For the tested experimental driver, use whole-number speed targets in the XML. See [automatic Stop at the end of a training program](training-programs.md#why-does-my-treadmill-not-stop-automatically-when-a-qz-interval-program-finishes) and [the separate speed/incline compensation settings](#my-treadmill-changes-speed-unexpectedly-when-a-workout-changes-incline-how-can-i-keep-the-programmed-speed).

These results are for the specific iOS test build and short hardware tests, not a released ZX20 driver, general Bluetooth-reconnect validation, or confirmation of independent fixed speed across all incline transitions. The PR remains unmerged and the control implementation is experimental. Do not rely on an app or a zero speed reading as an emergency stop; keep the physical STOP and safety key accessible and keep the belt unoccupied in any authorized control test.


## Does QZ record decimal treadmill incline in exported FIT activities?

Yes, in builds containing the merged [FIT grade export change (#6447)](https://github.com/cagnulein/qdomyos-zwift/pull/6447). QZ preserves fractional treadmill inclination in the session samples and writes the incline as a percentage to the standard FIT **Record Grade** field, including supported negative grades. The existing altitude and accumulated ascent handling are separate and unchanged.

An Android tester using the PR's test APK inspected the exported FIT file after a treadmill workout and confirmed that decimal incline values were recorded correctly. The change is merged into master; availability in a particular Play Store beta or stable release has not been confirmed. Record a new workout with a build containing the change. QZ records the incline it knows about, so the accuracy of physical incline still depends on the treadmill or its manual incline input. Whether a third-party service displays the per-record grade is up to that service.


## Can QZ read or control an older Sole F80 treadmill?

A Sole F80 manufactured in the first quarter of 2019, with console firmware V1.0, was tested using QZ 2.20.29 on Android. With the dedicated Sole driver, **Inclination (experimental)** enabled and **Fast Inclination (experimental)** disabled under Sole Treadmill Options, the owner confirmed correct live speed, distance and incline. Keep the **FTMS Treadmill** selection disabled to use the dedicated driver in this setup.

The owner also tested the dedicated driver and the forced FTMS profile: neither changed physical speed or incline remotely. The original Sole Fitness app could send a selected workout program and duration to that console, but did not offer direct speed or incline adjustment. Telemetry compatibility does not imply remote control, and these results do not prove that all F80 console revisions are limited or that a firmware update would enable control.

## Why does my Kettler Alpha Run treadmill connect as an elliptical or show zero metrics?

The **KETTLER TREADMILL** Bluetooth name is shared across Alpha Run consoles. Older QZ builds could incorrectly route it to the elliptical driver. The discovery correction is in [merged PR #6088](https://github.com/cagnulein/qdomyos-zwift/pull/6088).

- In QZ, clear any stale **Settings > Advanced Settings > Manual Device** selection by choosing **Disabled**, save and fully close QZ. Put the treadmill in **APP Mode**, close other fitness apps and look for **KETTLER TREADMILL** when reopening QZ.
- **Alpha Run 800:** QZ initially selected a Life Fitness treadmill profile rather than the Kettler. After selecting the correct treadmill and installing a newer iOS test build, the owner confirmed that speed and incline could be changed from QZ and from the console. Other metrics and automatic workouts were not separately tested.
- **Alpha Run 600:** with iOS TestFlight build 1848 and **Force Using FTMS** enabled, an owner confirmed clean treadmill-only discovery and correct live speed, distance, pace and calories. Physical incline accepted manual commands, but the treadmill did not report actual incline in its FTMS data, so the QZ incline tile remained at zero. The same firmware rejected the FTMS target-speed command as unsupported. Do not assume QZ can control the belt speed or report actual incline on this console just because incline commands work.

These are separate hardware results, not a promise of identical control support across the Alpha Run range. Verify the available controls with the belt unoccupied, safety key attached and physical stop within reach.

## My NordicTrack T6.5S (v81 profile) shows live data with the generic profile, but QZ cannot control it. What can I try?

On an Android beta build containing the **ProForm/NordicTrack Generic (Experimental)** profile, a T6.5S owner who previously used the v81 profile initially obtained live speed but could not control the belt after starting on the console. The following QZ-owned startup sequence restored treadmill control in that case:

1. Under **Settings > Treadmill Options > ProForm/NordicTrack Options > Specific Model**, select **ProForm/NordicTrack Generic (Experimental)**.
2. Enable the treadmill-specific **Settings > Treadmill Options > Pause when App Starts**, save and fully restart QZ.
3. With the belt unoccupied, safety key attached and physical stop within reach, wait for QZ to connect while the treadmill is stationary. Press **Start in QZ** once rather than starting the workout on the treadmill console. Test small adjustments and Stop; use the physical safety controls if necessary.

This allows the generic profile to attempt its remote-control initialization as a QZ-started session rather than only following a console-started workout. The owner confirmed QZ control after this sequence, but whether it prevents the separate forced console cooldown was **not** verified. It is not a guarantee for every T6.5S firmware or a reason to bypass a console safety limit.

## Why does my FitShow treadmill's odometer differ from my calibrated pace?

On some FitShow consoles, the total distance may follow the machine's raw speed even when **Speed Gain** or **Speed Offset** changes the speed displayed by QZ and sent to a training app. In the iOS TestFlight 2.22 (1856) build associated with [open PR #6597](https://github.com/cagnulein/qdomyos-zwift/pull/6597), QZ integrates the calibrated speed when either gain or offset differs from its default.

A MY-HI B50 owner confirmed that the odometer behaved as expected in a short comparison after that change. Compare displayed distance with elapsed moving time and calibrated pace; a corrected QZ distance can intentionally differ from the treadmill's raw console distance. This is a confirmed test-build outcome, not verification of absolute distance accuracy, all FitShow consoles, exported workout distance or stable-store availability.
