# Rowing

## My rower connects to Kinomap as "FTMS", but QZ doesn't connect to it or shows no data. What should I do?

Many rowers use the standard Bluetooth protocol for fitness machines, FTMS. QZ connects them by their Bluetooth name, so a model it doesn't know yet has to be chosen once by hand:

1. Close Kinomap and any other app that uses the rower, and wake up the console with a few strokes. If the console has a Bluetooth button, press it.
2. In QZ, open **Settings > Rower Options > FTMS Rower**, tap **Refresh Devices List**, select your rower and tap **OK**.
3. Fully close and reopen QZ, then start rowing.

Leave **FTMS Rower** on **Disabled** if QZ already shows your data: some rowers use another protocol, and this option would stop them from working.

On a new installation QZ may also ask on the home page what an unknown machine is and open the right setting for you.

## How do I connect a Topiom V2 (FS-442900) FitShow rower to QZ?

1. In QZ, open **Settings > Rower Options** and enable **FitShow Rower**.
2. Fully close and reopen QZ. Wake up the rower and let QZ connect to it over Bluetooth.
3. Start rowing and check the stroke rate, stroke count, distance, and power on the QZ dashboard.

The option is off by default. Enable it for compatible FitShow rowers with an `FS-` Bluetooth name, such as the Topiom V2. Leave it off when using an `FS-` bike, treadmill, or elliptical so QZ can use the appropriate device profile. Adjust the Topiom's resistance on the rower itself.

## Can I use QZ as a virtual rower when my rowing machine cannot broadcast usable data?

Yes. QZ can act as a virtual FTMS rower and provide generated rowing data to a training app such as Kinomap even when the original rowing machine cannot expose usable fitness data.

For a basic setup:

1. Enable QZ's virtual rower functionality.
2. In the training app, pair QZ as an **FTMS rower**.
3. For Kinomap, keep the **PM5** compatibility option disabled unless you are specifically using a Concept2/PM5 setup.
4. Start with the speed and watt offsets set to **0**.
5. Use the **Target Watt** tile on the QZ dashboard to change the generated effort. Changing the target watts changes the simulated rowing metrics sent by QZ.

If Bluetooth discovery is unreliable with both apps on the same device, running QZ and the training app on separate devices can simplify the connection.

This setup was explicitly confirmed working in a support case where the original rower could not provide usable data to the training app.

## MyWhoosh does not see or use QZ's virtual rower correctly. What should I try?

Enable **Virtual Rower** in QZ and confirm that the physical rower's live metrics update in QZ before pairing the virtual rower in MyWhoosh. There are two virtual-rower protocol modes:

- **Virtual Rower as PM5** enabled: QZ emulates Concept2 PM5. A Domyos rower owner confirmed that enabling both options and connecting MyWhoosh from a second Android tablet worked.
- **Virtual Rower as PM5** disabled: QZ exposes the standard FTMS rowing protocol. A **PF R500** owner using iOS TestFlight build **1839** explicitly confirmed that MyWhoosh received usable rowing data after disabling PM5 emulation while leaving Virtual Rower enabled; with PM5 enabled, MyWhoosh saw the device but received no rowing data.

If the first mode is unsuccessful, try the other one, fully restart QZ, and re-pair the virtual rower in MyWhoosh. Run MyWhoosh on a separate device if discovery is unreliable on the same device. The right protocol can depend on the receiving app, platform and build; PM5 emulation is not universally required by MyWhoosh. Standard FTMS may also be preferable with apps such as EXR or Kinomap. This does not establish compatibility with watches or other apps that specifically require a physical Concept2 PM5.

## EXR connects to QZ as a PM5 but does not receive usable rowing data or disconnects. What should I try?

If you are bridging a non-Concept2 rower through QZ to EXR, use QZ's standard virtual FTMS rower rather than PM5 emulation:

1. Enable the **Virtual Rower** in QZ.
2. Disable the **PM5** virtual-rower compatibility option.
3. Restart the virtual connection if necessary, then pair EXR with the QZ rower again.

With PM5 mode enabled, QZ advertises Concept2-specific PM5 services and a PM5-style device identity. With PM5 mode disabled, the virtual rower exposes the standard FTMS rower service instead.

In a confirmed support case, EXR initially connected to QZ as `PM5 430000000` but did not receive usable distance/speed/pace data and the virtual connection dropped. Disabling PM5 while leaving the virtual rower enabled made EXR discover the rower as QZ and all rowing data worked correctly.

Use PM5 mode only when you specifically need Concept2/PM5 compatibility.

## How can I show my rowing pace per 500 m in QZ?

Open **QZ Settings > Tiles** and enable **Pace Last 500m**.

The tile shows rowing pace as the time needed to cover 500 metres, the standard pace format commonly used for rowing.

## Can I use an external Bluetooth cadence sensor, such as a Magene S3, with a virtual rower?

QZ supports selecting an external Bluetooth cadence sensor as a cadence source in supported rowing setups. The **Cadence Sensor Name** option can override cadence reported by the rower; QZ can then advertise a **Virtual Rower** to a compatible training app.

1. Put the cadence sensor in its cadence broadcasting mode and confirm it is visible over Bluetooth.
2. Select the sensor in QZ's **Cadence Sensor Name** setting.
3. Enable **Virtual Rower** and pair the training app with QZ's virtual rowing device.
4. Verify that cadence/stroke-rate values update while the sensor moves.

A cycling cadence sensor measures rotations, not actual rowing strokes. Its placement and movement therefore determine whether the resulting stroke-rate values are meaningful. This is a supported input/virtual-device configuration, not a guarantee of accurate rowing power, pace, or stroke detection from the sensor alone.

## Can a BH Fitness AQUO Dual / Pafers rower automatically change resistance during a QZ workout?

Yes, in QZ builds that support **Resistance** in the **Rower Workout Editor**, compatible Pafers rowers can follow programmed resistance levels.

1. In **QZ Settings > Rower**, remove the Pafers device from **FTMS Rower** or set that selector to **Disabled**.
2. Enable **Pafers Rower** under **Pafers Options**, restart QZ, and confirm that live rowing metrics and manual resistance changes work.
3. Open **Workout Editor** and select **Rower**.
4. Enable **Resistance** for the intervals that should change the machine level; for example, enter levels **3**, **5**, then **3** in consecutive intervals.
5. Save and start the workout and verify the rower's physical resistance changes at the interval boundaries.

**Resistance** and **Power (W)** are different targets. Entering only a watt target is not a substitute for setting explicit resistance levels. A BH Fitness AQUO Dual R309U support user confirmed that the rower automatically changed resistance during timed intervals, including on an Android 8.1 tablet. See also `docs/workout-editor.md`.

## My Concept2 PM5 shows power in QZ, but Zwift shows zero watts. Should Virtual Rower be enabled?

**No, not when using QZ as a virtual bike for Zwift.** QZ can read a Concept2 PM5 rower while advertising a virtual bike to Zwift. The **Virtual Rower** option changes the advertised profile to a rowing device, which is useful for some rowing apps but should be **off for this Zwift workflow**.

1. Connect the PM5 to QZ and confirm that watts and stroke rate change on the QZ dashboard while rowing.
2. In **QZ Settings > Experimental Settings**, disable **Virtual Rower**. Keep the normal **Virtual Device / Virtual Bluetooth Device** enabled.
3. Fully restart QZ, let it reconnect to the PM5, and start rowing briefly.
4. On a separate device running Zwift, pair the virtual trainer advertised by QZ (often named **Wahoo KICKR 0000**) as **Power Source**. Do not pair Zwift directly to the physical PM5 when QZ is the bridge.
5. Check live wattage in Zwift, not just the connected icon.

**Confirmed result:** A PM5 user could see watts in QZ while Zwift showed zero power. Disabling **Virtual Rower** and restarting QZ restored the Zwift connection and power data. For MyWhoosh, EXR, or Kinomap rowing, use the app-specific Virtual Rower/PM5 guidance above instead.

## Can QZ automatically adjust rowing resistance to keep me in a heart-rate zone without loading a workout?

Yes, if the rower supports resistance control through QZ. First verify that the Resistance tile actually changes the physical resistance of the rower and that QZ receives live heart rate.

1. Enable **PID HR Zone** under **QZ Settings > Tiles** to show the **PID Heart** tile.
2. Check the configured heart-rate zones in **Heart Rate Options**.
3. Select a comfortable target zone with the PID Heart tile's + / - buttons (or **PID on Heart Zone** in **Training Program Options**).
4. Enable automatic resistance and start rowing. No separate workout file is required. Allow time for heart rate to respond, and reduce resistance or disable the PID if necessary.

The current QZ code (`homeform.cpp`) evaluates heart-rate zone control during an active, unpaused session with valid heart rate and non-zero speed, and requests resistance changes on a rowing device when the current zone differs from the target zone. This is code-verified guidance; a support user confirmed manual resistance control on an Echelon rower, but had not yet confirmed the automatic heart-rate-controlled session.

## Why can changing Speed Gain alter my rowing pace without changing QZ's distance?

For FTMS rowers that supply total distance, QZ normally uses the rower's reported distance independently of the calibrated speed. **Speed Gain** can therefore change displayed speed and pace without rescaling the odometer. If total distance is not supplied, QZ calculates distance from speed over time; some device-specific implementations also use calculated distance. A speed calibration is not a universal distance-calibration control.

For supported FTMS rowers (excluding Concept2 PM5), a build containing [PR #6142](https://github.com/cagnulein/qdomyos-zwift/pull/6142), now merged into master, offers **Settings > Rower Options > Calculate distance from calibrated speed**. It is off by default. Enable it before a workout and restart QZ; the odometer will integrate displayed speed, including Speed Gain and Speed Offset, instead of using the rower's distance counter. The calculated distance is also used for QZ's recorded session/export. A **JOROTO MR380** owner confirmed that distance and calibrated pace matched consistently in the iOS TestFlight build and that the setup worked with MyWhoosh. The report did not separately verify FIT export or absolute distance accuracy. This changes distance calculation, not the physical measurement of stroke force; it cannot recover effort information that the rower does not transmit.

## My ProForm Sport RL connects to QZ but the rowing metrics sometimes stay at zero. What can I try?

Under **Settings > Rower Options**, set **FTMS Rower** to **Disabled**, save the selection and leave **Proform Sport RL** enabled under the NordicTrack/ProForm rower options. Leave the alternative **Proform Rower 750R** profile disabled for this test.

Close iFIT and Kinomap, fully restart QZ with the rower awake, and allow about 12–15 seconds for the proprietary connection to finish initializing. Look for the resistance reading and live rowing metrics rather than relying on the Bluetooth connected indicator. If the metrics remain at zero, fully close and reopen QZ once more.

A Sport RL owner confirmed that this configuration and waiting for initialization restored telemetry on most attempts (about 90% in that setup), with a second launch usually recovering the remaining failures. This is a confirmed workaround for intermittent initialization, not a complete fix or confirmation of automatic resistance control.

## Can I use a ProForm 550R rower with QZ without an iFIT subscription?

QZ includes support for the ProForm 550R's Bluetooth telemetry. The model-specific correction in [PR #4585](https://github.com/cagnulein/qdomyos-zwift/pull/4585) remains in the current ProForm rower driver and filters invalid telemetry frames before interpreting cadence and speed.

If your rower communicates directly with QZ, you can use QZ to record a standalone rowing session without an iFIT subscription. Wake the rower, close the manufacturer app, connect QZ and verify live stroke rate, pace/distance and any available power data before relying on the setup. You can try the Android, Windows or Mac trial before purchasing.

This is verified driver support, not a new successful hardware test of the customer's particular 550R. Automatic resistance control and the availability of individual metrics should be tested separately; do not assume all console revisions support them.

## Can I display stroke rate, total strokes and stroke length while rowing?

Yes. In **Settings > Tiles**, enable **Cadence**, **Strokes Count** and **Stroke Length** as needed. On the rowing dashboard the cadence tile is labelled **Stroke Rate**; it represents strokes per minute. The count tile shows accumulated strokes, while the length tile displays the current stroke-length metric and its average and maximum values.

These tiles and their data sources are implemented in QZ's current rowing dashboard. The availability and accuracy of the readings depend on the connected rower's driver and telemetry. A stroke-length metric is not a force-versus-time curve for an individual stroke, and enabling these tiles does not create such a curve. The particular Joroto rower's stroke-length data had not yet been verified.

## Can I use QZ as a local display for an Echelon ECH-ROW without an Echelon subscription?

Yes, QZ has a dedicated Bluetooth driver for the **ECH-ROW**. It discovers the rower locally and reads stroke rate and resistance, calculating metrics such as distance from the local data. You do not need an Echelon cloud workout or a separate training app to display the metrics in QZ. The driver also implements resistance control; verify that this works with your particular firmware before relying on it.

For a permanently mounted Android tablet, distinguish the paid Google Play app from the sideloaded GitHub trial/supporter APK, which can require online license activation. The local Bluetooth telemetry does not establish that the app can be licensed or restarted indefinitely without internet access: test the chosen installation offline after a restart before relying on it, and contact QZ support if an offline-only setup is essential. Cloud uploads still require connectivity.

## My KingSmith WM10 rower shows cadence but zero watts in QZ or MyWhoosh. What should I try?

The KingSmith WM10 can transmit rowing power over Bluetooth even if watts are not shown on its own console. Older QZ builds could clear the power reading when a subsequent FTMS packet contained other metrics but no power field.

1. Use a newer QZ build containing the corrected FTMS rowing-data handling. Automatic WM10 detection was added in [PR #6193](https://github.com/cagnulein/qdomyos-zwift/pull/6193); if needed, select the advertised WM10 under **FTMS Rower** and restart QZ.
2. Enable **Virtual Rower**, then verify live rowing metrics in QZ before pairing the QZ virtual rower in MyWhoosh. See the [MyWhoosh virtual rower setup above](#mywhoosh-does-not-see-or-use-qzs-virtual-rower-correctly-what-should-i-try).
3. Verify that MyWhoosh displays changing watts rather than relying on estimated power or the console's display.

A WM10 owner using QZ on an Android phone and MyWhoosh on an iPad confirmed that power and other metrics worked after following the update guidance from QZ 2.20.29. The exact updated build number was not reported. This confirms live metric forwarding, not automatic resistance control.

## My Sportstech PROwer OAK connects as a Horizon treadmill or shows no rowing data. What should I try?

Use a QZ build containing the Sportstech FTMS rower discovery fixes ([#5584](https://github.com/cagnulein/qdomyos-zwift/pull/5584) and [#6081](https://github.com/cagnulein/qdomyos-zwift/pull/6081)). The rower advertises a Bluetooth name beginning with `FIT-RW-`. Older builds could match this as a Horizon treadmill instead of an FTMS rower.

Close other apps connected to the rower, restart the updated QZ, and check that the rowing dashboard displays live data. A PROwer OAK owner confirmed rowing data worked with an updated iOS TestFlight build. The exact build number and the accuracy or availability of every rowing metric were not confirmed. For larger metric tiles, see [tile sizing](settings.md#can-i-change-qzs-text-size-independently-of-my-phones-text-size).

## Can QZ read the DKN H2O AR TC174 rower, including distance and stroke metrics?

Use a build containing the opt-in DKN support from [#6128](https://github.com/cagnulein/qdomyos-zwift/pull/6128), now merged into master. This model uses a proprietary connection rather than generic FTMS.

1. In **Settings > Rower Options**, enable **DKN H2O AR (TC174, experimental)** and set **FTMS Rower** and **FTMS Bike** to Disabled. Fully close and restart QZ with the rower awake.
2. If the distance exported to Strava is lower than the distance shown on QZ's dashboard, enable **Direct Distance from Treadmill** under **Treadmill Options**. Despite its name, this setting also makes QZ record the device odometer rather than integrating speed for this rower. Compare a new workout, not an already exported activity.
3. Enable **Cadence**, **Strokes Count** and **Stroke Length** in **Settings > Tiles Options** as desired. If using a Bluetooth heart-rate strap, select it separately under **Heart Rate Options > Heart Rate Belt Name**.

The DKN owner confirmed closer agreement between dashboard and Strava distance after enabling direct distance, working heart rate after selecting the strap, and visible stroke metrics in iOS TestFlight build **2.22 (1823)**. The user also confirmed the exported readings looked correct. The driver reads cadence, pace and distance, estimates watts from pace, estimates total strokes from cadence over time, and derives average metres per stroke from workout distance and stroke count. These estimates are not direct console counters or the physical handle travel; independent console accuracy and pause/reset behavior were not confirmed on hardware. The driver is experimental and read-only; it does not offer remote resistance control. The confirmed iOS test does not establish Android or store-release availability.

## Can I adjust the Peloton rowing pace level during a workout from the QZ dashboard?

The adjustable rowing **Pace Level** tile is implemented in the merged [PR #6438](https://github.com/cagnulein/qdomyos-zwift/pull/6438). It was confirmed in the December 22, 2026 iOS TestFlight preview and subsequently in the Android test APK distributed for that PR. Availability in a particular store release has not been confirmed; use a build containing the change.

In a build containing the feature, enable **Peloton Rowing Pace Level** under **Settings > Tiles**. With a Peloton rowing workout loaded, use the **+ / -** controls on the **Pace Level** tile to change the personal pace level from 1 to 10. QZ recalculates the workout's target pace ranges, including the current interval. The tester confirmed that the T.Zone, T.Pace (set to Average) and pace color updated dynamically. These are workout target adjustments, not changes to the physical rower's resistance or measured pace.

The Android tester confirmed the feature with SmartRow connected to QZ. If SmartRow is not found after restoring a rowing profile, check **Settings > Advanced Settings > Manual Device** and reselect the SmartRow device if necessary. Equivalent treadmill pace controls were not tested. See the [Peloton virtual rower setup](#can-qz-send-smartrow-data-to-the-peloton-app-as-a-virtual-rower) for the separate Bluetooth connection.


## Can QZ send SmartRow data to the Peloton app as a virtual rower?

An Android user confirmed that QZ connected to a physical SmartRow pulley and sent rowing metrics to the Peloton app on a separate Android tablet. Use **Virtual Rower = ON** and **Fake Rower = OFF**. Fake Rower simulates an equipment source inside QZ; it is not needed when using a real SmartRow. Check that QZ receives the real rowing metrics before opening the Peloton app and pairing its rower sensor.

**iOS limitation:** This same SmartRow-to-Peloton setup was not successful with QZ on an iPhone and Peloton on Android, even though Peloton could see QZ as a heart-rate device. In QZ's current Android implementation, the standard FTMS rower advertisement includes service data `01 10 00` for service `0x1826`. The current iOS Core Bluetooth implementation advertises the FTMS service UUID and the local name QZ but does not include that rower service data. This is a plausible explanation for the different discovery behavior; Peloton's exact advertisement filtering has not been independently proven. Renaming or system-pairing the iPhone does not add the missing service data. Use one of the confirmed Android-source arrangements if Peloton does not discover QZ as a rower on iOS. This limitation is specific to the Peloton discovery scenario, not a claim that all iOS virtual rowing integrations fail.

**Android QZ to Peloton on iPad:** A Joroto JR30 owner also confirmed successful pairing after moving QZ from an iPhone to a separate Android device using the December 24, 2026 nightly. On Android, enable **Enable Virtual Device**, **Virtual Device Bluetooth** and **Virtual Rower**, with **Virtual Rower as PM5** and **Fake Rower** off. Restart QZ, connect the physical JR30 to QZ only, and select QZ's virtual rower in a Peloton rowing class on the iPad. The owner confirmed that Peloton displayed stroke rate and average 500 m pace, not output in kJ. Peloton selects which received metrics it displays; discovery does not guarantee every QZ metric appears in Peloton. Record the full session in QZ and export it separately (for example to Strava) if you need additional metrics that are available in QZ. Avoid duplicate activity uploads.


## My ProForm 750R shows repeated abnormally high stroke-rate readings. What should I try?

If the native ProForm rower connection otherwise works, update QZ to the latest Android beta via Google Play (see [Android](android.md)). Keep the existing matching native rower profile and **FTMS Rower** disabled if that is how the machine connects; there is no need to change the stroke-rate tile or Garmin settings merely to compensate for these readings.

A ProForm 750R owner reported repeated spikes near 144 strokes per minute on both native profile tests, then explicitly confirmed that updating to the QZ 2.22.0 beta resolved the stroke-rate issue. The exact beta build was not reported. This confirms the stroke-rate correction, not the separate distance behavior when the console resets its counter after warm-up.

## My SportPlus SP-MR-009-iE appears as an exercise bike. How do I record rowing workouts?

In a build containing [merged PR #6159](https://github.com/cagnulein/qdomyos-zwift/pull/6159), enable **Settings > Rower Options > SportPlus SP-MR-009-iE**, save and fully restart QZ.

This switch defaults to off because both this rower and some exercise bikes advertise as `Cardiofit`. Enable it specifically for the SportPlus SP-MR-009-iE rower. Start a new rowing workout after reconnecting; newly recorded FIT activities use the indoor-rowing activity type.

An iOS TestFlight user confirmed the activity was recorded as Indoor Rowing in Garmin Connect, then confirmed that a longer 30-minute session worked well. The driver uses the console distance counter and estimates speed and power; the confirmation does not establish absolute accuracy for every metric. The change is merged, but a build containing it is required.

## Why is my FIT- rower's pace much slower than expected and distance jumps in 10 m steps?

Some rowers advertising with a `FIT-` Bluetooth name may be routed to a treadmill driver, or report an instantaneous pace inconsistent with their distance counter. In the Android test build from December 29, 2026 associated with [open PR #5745](https://github.com/cagnulein/qdomyos-zwift/pull/5745), selecting the rower under **FTMS Rower** and using the revised distance-based speed calculation improved the pace shown on the tested rower. Follow any restart prompt after selecting the rower. Earlier experimental builds also used a FIT- FTMS Rower switch, where present.

In that test the owner confirmed more realistic pace, but QZ distance still advanced in 10 m steps because the Bluetooth distance counter used that resolution. The console itself showed individual metres in manual mode and switched to an APP screen without live metrics when Bluetooth was enabled. QZ cannot display exact intervening metres if the console does not transmit them.

This is a confirmation of the tested Android build and rower, not every FIT- model, later revisions of the open PR, stable-store availability or independently measured pace accuracy.

## My BH Kingston rower advertises as XCX- but QZ treats it as a bike or shows no data. Is there a tested rower setup?

In a test build containing the discovery and initialization changes in [PR #6665](https://github.com/cagnulein/qdomyos-zwift/pull/6665), select the physical Kingston rower's advertised `XCX-` name under **Settings > Rower Options > FTMS Rower**. Close other apps connected to the rower, restart QZ, and verify live rowing metrics in QZ before pairing a separate training app.

A BH Kingston owner confirmed that the January 1, 2027 Android test build from this branch restored local rowing data in QZ. The change is still experimental and unmerged, and the confirmation does not establish MyWhoosh rowing support or physical resistance control.
