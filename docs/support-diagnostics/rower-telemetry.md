# Rower telemetry diagnostics

## Rower is discovered, but QZ shows zero or implausible rowing metrics

### Provide first

- Exact rower and console models, the advertised Bluetooth name, QZ build, and phone/tablet operating system.
- Screenshot of the relevant **Rower Options** (for example, **iConsole Rower** versus **iConsole Bike**) and QZ's connection status.
- Two short observations **in QZ before opening EXR, Kinomap, or another app**: what the stroke count, stroke rate/cadence, distance, speed/pace, and watts show **before the first stroke**, then while rowing steadily for 20–30 seconds. Compare with the rower's own display if available.
- State whether a manufacturer's app can read the same rower, and whether it was fully closed before QZ connected.

### If still unclear

- With the rower awake and disconnected from other apps, share a **BLE scanner screenshot** (nRF Connect or an equivalent) showing its advertised name and services. This helps identify which iConsole-compatible protocol variant is present.
- Enable QZ Debug Log and record **one QZ-only session** from discovery through idle, the first strokes, and a brief stop. Include the approximate times and a screenshot of the changing or implausible values.
- If QZ's rowing values are now plausible but the receiving app still shows zero or refuses to start, separately report the app, the advertised **virtual rower** name, and whether QZ's **Virtual Rower** and **PM5** compatibility modes are enabled. See the [rowing FAQ](../faq/rowing.md) for app-specific virtual-profile expectations.

### Why it matters

- A blue Bluetooth connection or a recognized rower name does not establish that the correct packet format is being decoded. The iConsole-compatible device handlers use protocol-specific services and packet layouts.
- Distance advancing while stationary, a frozen stroke counter, or implausible power during gentle strokes points to incoming telemetry interpretation; **correct QZ values but zero values in EXR** points instead to the virtual-device path.
- A confirmed rower comparison progressed from no metrics, to implausible values, to realistic metrics and a working EXR connection after a protocol-specific test build. Capturing the idle-to-rowing transition makes this distinction possible without requesting a long log first.
- A ProForm 750R Android owner reported regular stroke-rate spikes to roughly 144 strokes/min during steady rowing near 25–30 strokes/min, sometimes a stuck high value, visible on the QZ dashboard as well as a Garmin Connect export. The symptom reportedly persisted in both dedicated ProForm profiles with FTMS Rower disabled and in a clean profile. Compare the console stroke rate and manually counted strokes with time-matched incoming samples, QZ live values and FIT cadence before changing Garmin export settings; support subsequently identified an initialization response misinterpreted as a cadence reading by the older driver. Current master has a legacy telemetry-frame check before decoding that reading; verify the exact installed beta/revision rather than inferring that the fix is present from its version label. The owner confirmed that the beta removed the stroke-rate spikes, consistent with the support log review; a separate distance issue persisted. Investigate the five-minute console warm-up reset using time-matched pre-reset and post-reset distance samples (see [live versus saved distance](#live-rowing-distance-differs-from-the-saved-workout-or-stroke-totals-are-missing)) rather than reopening the resolved cadence symptom.
- A Prodigy Vortex FIT-prefixed rower was initially selected by a treadmill handler. Support supplied a build with explicit **FIT- FTMS Rower** routing and the owner confirmed rowing metrics appeared after the update, with the rower console's Bluetooth setting on. Record the actual handler and category; this confirms acquisition, not accurate pace or resistance control. See the pace comparison below before changing gains.
- In an Assault Rower Elite scanner comparison, support identified a proprietary service rather than the standard Fitness Machine Service. Verify actual service identifiers and changing read-only notifications across rest, easy rowing and rest again before assuming a generic FTMS rowing parser is applicable. The presence of Bluetooth or QZ's virtual FTMS output does not establish that QZ can decode the physical rower's proprietary input. No working decoder or EXR bridge was established for that configuration.

## QZ shows rowing data, but the receiving app has no live watts

### Provide first

- Exact rower model and console, the rower's advertised Bluetooth name, QZ version/build and platform, and the receiving app and its version.
- State which devices run QZ and the receiving app, and whether the receiving app connects to QZ's advertised rower or directly to the physical machine.
- In QZ, report **live watts and average watts separately**, plus stroke rate, during a short steady row. Include a screenshot of QZ and the receiving app's pairing screen; note whether power is available there and whether it appears during the activity.
- State whether the same symptom occurs on every QZ platform/build in the setup or only one. Identify the exact build used for each comparison.

### If still unclear

- Compare one short QZ-only row with a separate run in which the receiving app is paired. If possible, run the receiving app on a second device so the QZ data path is explicit.
- Record the **Virtual Rower** and **PM5 compatibility** settings for each run. If testing a setting change, change only one option between otherwise comparable runs.
- Provide a separate complete QZ debug log for each run that shows the missing live value, with approximate start/stop times. Include the QZ dashboard values and receiving-app pairing/telemetry screen from the same run.

### Why it matters

- Average watts and live watts can be derived or exposed through different telemetry paths; seeing one does not prove that the live value is available to a receiving app.
- Comparing QZ's own live metrics with the receiving app's pairing screen and in-activity values helps distinguish missing source telemetry from a virtual-device or app-interoperability problem.
- Platform/build and device topology matter when the same rower behaves differently across a native QZ app and a separate bridge host. Recording the exact PM5 mode per run prevents a setting change from being mistaken for a code or platform difference.
- A Joroto JR30 owner reported that switching the QZ bridge host from iOS to Android restored Peloton iPad pairing, with stroke rate and split pace visible but no desired output metric. Distinguish failed discovery from a receiver that accepts only a subset of rowing fields; verify QZ live and recorded watts/distance and the selected virtual profile before changing acquisition settings. The report establishes those displayed metrics for that setup, not the full set of transmitted fields or a universal limitation across Peloton versions.

## Rower is detected but remains at zero, or Start flashes briefly

### Provide first

- Provide the rower's exact model, advertised BLE name, QZ version/platform, and a screenshot of **Rower Options** showing the physical **FTMS Rower** selection and any **Fake Rower** setting.
- Confirm whether QZ shows live stroke rate, distance, or power when rowing **without** a receiving app. Describe what happens when Start is pressed, including any brief button flash.
- State whether the rower is being used as a real Bluetooth machine or whether a simulated rower was intentionally selected.

### If still unclear

- Disable any unintended fake/simulated rower selection, restart QZ, and compare the QZ-only metrics with the intended physical FTMS rower setting. Record the exact setting values before and after.
- If telemetry is still absent, provide one short debug log from discovery through the first strokes and a BLE scanner screenshot showing the advertised device and services. Continue with the telemetry checks above.

### Why it matters

- A simulated rower profile can mask the intended physical-device selection. In one support log, the enabled fake rower option was identified after a recognized FTMS rower showed no values and Start briefly flashed; the configuration mismatch was confirmed, although a successful retest was not yet established.
- Verifying the physical-versus-simulated device choice before requesting protocol traces avoids investigating a BLE parser that QZ may not be using.
- A NordicTrack RW850 phone installation showed Connected without the rower's connection indicator or live data; support identified a local iFIT service path and a missing Android scan permission. The [Android APK selection FAQ](../faq/android.md) records the confirmed connection after correcting the local iFIT configuration and APK. The comparison also included a scan-permission check; it did not isolate which change restored discovery or confirm individual live metrics/virtual pairing. Verify the actual handler, persisted IP and permissions after any settings restore. A disconnected workout may not send a log automatically; retrieve the saved debug file from Documents/QZ instead.
- A BH Kingston capture reviewed by support reached the rowing data service but waited for descriptor confirmations from a different service. The first rowing-service-only candidate passed replay, but did not restore local data in the later phone/tablet tests. Session XML files established workout times, not the Bluetooth initialization sequence. A subsequent matching debug log identified an earlier selection problem: the advertised name selected a bike handler despite the intended FTMS rower setting, so the rowing correction was never reached. A candidate that corrected handler selection passed replay; the owner then confirmed live metrics in QZ on the phone. Inspect actual device type/handler before subscriptions and parser behavior; do not generalize a service restriction to other devices. MyWhoosh subsequently found the virtual rower and animated strokes without forward motion; local recovery is not proof of correct virtual watts/profile. Verify Virtual Rower, PM5 mode and the receiver's power/stroke roles separately; virtual recovery remained pending.

## Rower power is present but seems too low, or pace and speed disagree

### Provide first

- Exact rower model, QZ build and platform, and whether resistance is manually adjusted or transmitted electronically. Report whether QZ displays measured or estimated watts, and whether an external power source or HR-based estimation is configured (if available for this build and device).
- During a steady comfortable effort, report live watts, stroke rate, **Pace Last 500m**, and speed in QZ, with the units and the corresponding rower-console values if shown. Identify separately instantaneous, average and other summary fields in the receiving app.
- State whether a direct connection to a known working app displays similarly low power, or whether the discrepancy appears only with QZ. Do not connect two apps to the physical rower simultaneously for this comparison.

### If still unclear

- Enable the Pace Last 500m tile if not visible, and provide time-matched screenshots or readings from QZ and the receiving app; identify whether the receiving app uses the QZ virtual PM5 or another profile.
- Send a short QZ debug log of the steady effort. If watts alternate between valid values and zero while stroke rate and distance continue, include the original same-session FIT and the approximate zero intervals. For FTMS, compare successive Rower Data (`0x2AD1`) flags and payloads: distinguish an absent power field from an explicitly transmitted zero, and compare the last valid measurement with the recorded samples. If HR-based power is explicitly being tested on a build that supports it, provide the configured calibration pairs, live HR and displayed estimated watts; keep that separate from the baseline raw-power test.
- If the rower transmits nominal watts but a pace-derived equivalent is requested instead, compare the raw FTMS power, raw pace, pace after Speed Gain/Offset and the resulting estimate at several steady efforts; compare the source and recorded FIT values. Only use an independent power reference where one exists. For a cubic pace-based estimate, speed calibration has a nonlinear effect, and applying Watt Gain/Offset again can double-calibrate the result. Preserve the native-telemetry baseline and record the selected method and build.
- For a FIT-prefixed FTMS rower with plausible total distance but extremely slow pace, compare the native pace field to distance change over the same active time interval. For example, 250 m in 75 s implies 2:30/500 m regardless of an inconsistent transmitted pace value. Record elapsed/moving time, stroke count, native distance units and counter resets; exclude stopped/paused intervals. A gym machine's pace is not a calibrated reference for a different rower.

### Why it matters

- A low watt value reported by both a direct reference app and QZ can originate upstream at the rower, rather than from QZ's virtual-device path. A reviewed case used this comparison to establish similarly low readings.
- Pace in minutes per 500 m and speed in km/h may describe the same quantity (for example, 1:30/500 m is 20 km/h); comparing like-for-like values prevents a unit conversion from being mistaken for a decoding problem. Different summary or instantaneous fields need not agree, and the receiving app's calculation may be unknown.
- In a confirmed JOROTO MR290 comparison, alternating FTMS packets included and omitted power; the older build incorrectly replaced the valid reading with zero on packets without power. A newer build retained power correctly and the original FIT no longer showed those dropouts. Continued stroke rate and distance did not establish that every packet carried power. An absent optional field is not an explicit zero; actual stop and stale-data handling still need separate checks.
- Estimated power is not measured power. Check the installed build and selected input path before treating a calibration as evidence of a telemetry defect.
- A Tectake Titan water-rower report identified low native FTMS watts in both QZ and a direct receiving app. [PR #6478](https://github.com/cagnulein/qdomyos-zwift/pull/6478) proposes an opt-in Concept2-equivalent power estimate from corrected pace, bypassing the additional watt calibration while preserving native watts by default. It is an estimate on a different rowing model, not an independent measurement of mechanical output; a faster stroke rate alone does not validate the expected watts. Hardware verification remains pending.
- In a Merach Q1S investigation, comparison sessions led to the conclusion that heart-rate-based estimation cannot reliably reproduce power changes when manual resistance and effort vary without transmitted resistance data. Keep calibrated values explicitly approximate and do not infer instantaneous mechanical power from HR or add model complexity without independent reference evidence.
- In the FIT-rower follow-up, support reported distance, strokes and power updating but a native pace field inconsistent with time and distance. [PR #5745](https://github.com/cagnulein/qdomyos-zwift/pull/5745) proposes deriving speed/pace from distance for the affected profile; support reported regression/replay tests passing. The later hardware comparison below reported improved pace. Check both moving and stationary values, distance resets and downstream pairing after the update; do not change global rowing power calibration to repair the native pace field.
- The FIT-rower owner subsequently reported much more accurate pace with the distance-derived candidate, but live distance advanced in 10 m steps rather than the console's 1 m resolution in standalone manual mode. Support reported the Bluetooth counter itself was quantized; the console switches to an APP screen when connected. Compare total reported metres and active time against average split (seconds per 500 m = active seconds × 500 / metres), rather than expecting per-metre display updates from a coarser counter. Display interpolation would be an estimate, not additional measured distance. This confirms improved displayed pace for the tested build, not exact instantaneous split, export accuracy or other modes.

## The receiving app shows erratic split pace or keeps rowing after the physical rower stops

### Provide first

- Exact rower model, QZ build/platform, receiving app/version and whether QZ recognizes the physical machine as a rower.
- During a short row, compare the physical console pace with QZ's 500 m pace and the receiving app's split pace. Record which display is wrong and whether the values represent comparable fields.
- Stop rowing and report separately when QZ speed, watts and stroke rate reach zero and when the receiving app's avatar stops. Note whether the app shows stale data or continued stroke updates.
- Report **Virtual Rower** and **Virtual Rower as PM5** settings and the advertised device selected in the receiving app.

### If still unclear

- If QZ's physical telemetry and idle values are correct, compare the two virtual profiles supported by the receiving app: PM5 emulation versus standard FTMS rower (Virtual Rower enabled, PM5 disabled). Restart QZ and re-pair the appropriate advertised device between tests, keeping the physical setup and gain settings unchanged.
- Provide one short QZ debug log per failing profile, including the transition from steady rowing to no strokes and its approximate time. If available, note whether the virtual stroke count continues to advance after the physical stop.
- If disabling PM5 still leaves a PM5-named device visible, fully quit QZ (on iOS, from the app switcher), remove the saved virtual-device pairing on the receiving host if present, reopen QZ with the intended profile and capture a fresh BLE scan of its actual service UUIDs. Include the startup log and any pairing prompts on both hosts. Distinguish a cached name from a currently advertised proprietary service; compare the platform/build and each pairing role.

### Why it matters

- Correct incoming telemetry and a virtual stroke stream that continues at idle are separate paths. Changing the physical rower parser or gain settings before identifying the affected path may obscure the issue.
- QZ has distinct PM5 and FTMS virtual rower implementations. A reviewed iOS scan still exposed proprietary PM5 services despite the reported disabled setting, whereas the Android comparison could pair the rower/cadence roles. This is a reason to verify actual services rather than infer the profile from its saved name; the underlying cause was not confirmed. In a confirmed MyWhoosh comparison, standard FTMS resolved erratic pace and continued avatar motion while QZ's own metrics were already correct. Other app/build combinations may still need PM5, so record the actual profile rather than assuming one mode is universally correct.
- A SmartRow/Peloton rowing comparison confirmed that the intended Manual Device selection was missing after restoring a rowing settings profile; correcting it restored Android acquisition and Virtual Rower with Fake Rower off worked with Peloton on a separate Android tablet. The owner also confirmed the Pace Level tile on Android (the feature has since merged in PR #6438). On iOS with the same receiver, a BLE scan and Peloton could see/connect to the virtual HR device, but the expected rowing-device advertisement was not seen, even across ordinary OS Bluetooth pairing states. Confirm actual advertised services and whether the receiver accepts the rowing profile before attributing missing rowing data to general iOS-to-Android connectivity. The iOS rowing path remained unverified.
- The SmartRow/Peloton case was further clarified by support's comparison of Android and iOS advertisement implementations; see the [SmartRow-to-Peloton FAQ](../faq/rowing.md#can-qz-send-smartrow-data-to-the-peloton-app-as-a-virtual-rower). When Peloton sees only HR on iOS, compare advertised service UUIDs and the presence of rower-identifying FTMS service data, not just phone names or OS pairing. The platform advertising difference is established in the implementation; Peloton's exact discovery filter is not proven. Preserve the confirmed Android setup rather than repeatedly renaming or system-pairing the iPhone.

## Stroke count or distance advances while the rower reports zero cadence or watts

### Provide first

- Exact rower model, advertised name, QZ build/platform and the console's displayed fields. In a short QZ-only test, report stroke count, stroke rate, distance, speed and watts at rest, while rowing steadily, and after stopping.
- If the console alternates watts and stroke rate on one display, identify the label and units for each reading. Compare a comfortable effort at approximately the same stroke rate but different pull strength, noting whether distance and reported watts change independently.
- Report whether the issue is visible in QZ itself or only in an exported file or receiving app. For a distance discrepancy, reset the console before the session, start QZ before the first stroke, and compare the console and live QZ distance at the same stop point before either is reset. Compare those values with the original FIT separately. A DKN rower test reported 1,500 m on the console versus 1,340 m in the results; the affected stage remained unverified.

### If still unclear

- Provide a short startup-to-idle debug log with timestamps of first strokes, steady rowing and stopping. Compare cumulative stroke-count and distance changes against the native cadence, speed, power and status fields before deciding whether any value can be derived.
- If comparing exported workouts, provide original files from the same timed activity and identify which app recorded each one. Check elapsed duration and session stroke counts before comparing averages; if counts appear cumulative across sessions, report the final count of one session and initial count of the next.

### Why it matters

- A reviewed FitShow rower reported an idle status and zero native cadence/power while cumulative strokes increased. Distance and stroke-count deltas can support estimated speed or cadence, but are not evidence of independently measured mechanical power.
- A console field that tracks stroke rate rather than effort cannot establish true watts. If native watts are mostly zero or repeatedly track a fixed offset from strokes/min, compare several time-matched values at different pull strengths. In a reviewed FitShow case the reported watts tracked cadence minus two even when nonzero. A pace-based estimation experiment also produced implausible values; do not infer mechanical power from those fields. Preserve separately validated stroke count, cadence and distance recovery, and check whether an unavailable power field is omitted or recorded as zero in the original FIT before interpreting a receiving app's display. Model-specific changes to omit unreliable power were still being tested. Different recording durations can also produce different averages even when live data agree. Separate source telemetry, estimates, session resets and virtual transmission before changing gains.

## Rower telemetry works, but QZ resistance buttons or workout targets do not move the motor

### Provide first

- Exact rower and console model, QZ build/platform, active rower profile and relevant FTMS selections. Report whether the console displays electronic resistance and whether its physical controls and manufacturer app can actually change the load.
- Report the QZ Auto Resistance (magnet icon) state and compare the requested resistance, QZ's reported value, console value and felt load for a small comfortable increase and decrease.
- State separately whether a QZ-only resistance workout starts, its interval clock advances, and the programmed targets are applied at row boundaries.

### If still unclear

- With the manufacturer app closed, repeat a brief QZ-only manual and short structured resistance test at comfortable levels, using the supported control setting for that build. Stop if the physical response is unexpected. Provide the workout definition and one timed debug log showing requested and reported levels.
- If the manufacturer's app genuinely controls the motor but QZ does not, a short manufacturer-app Bluetooth capture with QZ closed can help compare the command path. Request it only after confirming the physical response and selected profile.

### Why it matters

- A changing target or a working telemetry parser does not prove that the motor moves. The Auto Resistance state can gate control, including manual tile actions on specific drivers.
- A reviewed ProForm Sport RL test confirmed both manual and structured resistance changes in a model-specific build with Auto Resistance enabled. An earlier test had reported no response with the magnet disabled. Confirm the actual state and repeat a short structured test before treating manual and programmed control as separate defects.

## A cadence sensor on a non-smart rower reports strokes but QZ repeatedly drops to zero

### Provide first

- Sensor model and mode, QZ build/platform, physical mounting position and orientation, and whether Virtual Rower is enabled. Identify which app runs on each device.
- With the receiving app closed, compare QZ cadence and estimated power while rowing steadily at a comfortable stroke rate, during somewhat faster strokes, and after stopping. Note whether both readings fall to zero despite uninterrupted rowing.

### If still unclear

- Provide a short QZ debug log with the steady rowing and stop timestamps; include a mounting photo if it helps interpret sensor motion. Compare incoming cadence/revolution events and the time between them against QZ's zeroing timeout. A brief FIT or video identifies the symptom but does not establish the incoming event timing.
- If a supported virtual-rowing-specific timeout correction is being tested, retain the original sensor orientation and settings. Verify steady cadence at normal rowing rates and that metrics still return to zero after actual stopping. Check the receiving app separately after QZ's readings are stable.

### Why it matters

- A cycling cadence sensor on a rowing handle produces motion events at a different rate from bicycle crank rotations. Regular events can arrive more slowly than a cycling inactivity timeout.
- A reviewed Magene S3/EXR test showed regular strokes but periodic zero cadence and estimated power in QZ, stopping the avatar. A mounting rotation did not help; a log-based investigation identified premature timeout resets. A follow-up test of a longer virtual-rowing timeout still required unusually fast handle movement to obtain readings; disabling Cadence Sensor as a Bike also prevented detection in that setup. Compare normal strokes against the rower's own displayed stroke rate, inspect raw event acceptance/filtering as well as timeout behavior, and avoid assuming the longer timeout solved the problem. A fresh log was requested. This does not establish that cadence alone measures mechanical rowing power. See the [rowing FAQ](../faq/rowing.md) for supported configurations.

## Live rowing distance differs from the saved workout, or stroke totals are missing

### Provide first

- Exact rower model, driver and QZ build. Compare live distance, the physical console distance, QZ history and any uploaded distance from the same completed session, using the same units.
- Record the **Direct Distance from Treadmill** setting even for a rower when the driver supports it. Separately report whether stroke rate, total strokes and stroke length are present or absent in QZ and whether the physical console provides those values.
- Distinguish a device-reported stroke count or distance from QZ-derived values. A reported stroke length might refer to distance per stroke rather than physical handle travel.

### If still unclear

- Compare the distance reported by the machine with the speed-integrated recording distance in a timed debug log. If they differ, and the selected driver supports direct distance, compare a short new session with direct distance enabled, checking local history before the uploaded summary. Keep calibration unchanged.
- For a build that estimates missing totals from stroke rate, verify a short steady interval against a manually counted or machine-reported total, then check pauses, disconnection/telemetry gaps and a new workout reset. Check average distance per stroke against the same session's accumulated distance and completed strokes. Do not treat estimated totals as independent sensor measurements.
- If the console resets at the end of a warm-up, record the distance and elapsed time **immediately before and after the reset**, again before the final stop and after it. Compare accumulated deltas from each native counter epoch to speed-integrated FIT distance and identify the intended recorded scope (whole session or main workout). Distinguish the console returning zero at rest from a real session reset; do not discard valid earlier distance or add the same warm-up twice. Keep calibration unchanged.

### Why it matters

- In a DKN rower case, support identified separate machine-reported distance on the live tile and speed-integrated distance in the recording. Enabling Direct Distance from Treadmill made the live and uploaded distances much closer according to the owner, but a small residual difference remained unexplained.
- The same build reported stroke rate but did not populate total strokes or stroke length. A candidate calculation integrates stroke rate over valid active time and derives average metres per stroke, excluding pauses and gaps; it still required physical verification. The setting names and availability are driver/build-specific. See the [rowing FAQ](../faq/rowing.md) for normal distance and pace behavior.
- The [DKN setup FAQ](../faq/rowing.md#can-qz-read-the-dkn-h2o-ar-tc174-rower-including-distance-and-stroke-metrics) records the successful follow-up build with visible estimated stroke totals and satisfactory recorded data. In that test the rower's console blanked when QZ connected, so a simultaneous console comparison was unavailable. Visibility and satisfactory recorded data are hardware confirmation of those observations, not independent validation of exact stroke count, physical handle length, pause exclusions or reset behavior. Use a manually counted short session if the console is unavailable.
- In a ProForm 750R follow-up, the user confirmed correct cadence but a zero live distance and an uploaded total substantially higher than the sum of console warm-up and main workout distances. Support reported native counter resets at warm-up completion and zero distance when rowing stopped, while the saved distance was integrated from speed over the session. The owner wanted the whole session recorded, but the console totals were approximate. Distinguish missing live accumulation from overestimated integrated distance; exact counter comparison and correction were still pending.
- For the now-confirmed MR380 calibrated-distance comparison, see the [rowing FAQ](../faq/rowing.md). If an exported-distance discrepancy remains, collect native distance, calibrated odometer and original FIT totals across the same active time, including pause/resume and native counter resets; the support reply did not separately quantify the FIT export.
- In a Domyos Rower 900 iOS report, the physical console continued counting while live QZ distance froze and caught up in large jumps. The support log review found repeated native distance and stroke values for extended periods before the next increase. Compare successive incoming samples against local tiles and console readings at the same time; a new Bluetooth notification may still contain stale counters. If the incoming counters already repeat, do not compensate by changing distance gain or FIT export. Compare one normal session in the manufacturer app with QZ closed through the previously affected distance; that comparison and the cause of the repeated payloads remain unverified.
