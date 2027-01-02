# Workout recording and history

## Live metrics are visible but a workout is missing or incomplete afterward

### Provide first

- QZ version, operating system, and machine model.
- Whether QZ elapsed time and distance advanced during the activity. If speed and elapsed time are plausible but QZ distance is zero, compare the treadmill's own distance and report **Direct Distance from Treadmill**, if present for the selected driver.
- Whether the QZ Play and Stop buttons were used, or only the machine's physical controls.
- Whether the session is missing from QZ history, the external service, or both.
- Whether QZ remained in the foreground with the screen awake. If the live distance at Stop is correct but the uploaded activity is truncated, report the final live distance/time, the local history distance/time and the receiving activity distance/time for the same workout. Note approximate times when QZ was backgrounded or the screen was locked.

### If still unclear

- Run a short session, starting and stopping the workout inside QZ. If a supported treadmill driver can integrate speed instead of using the console distance field, compare a short session with only Direct Distance from Treadmill disabled and QZ restarted. Check QZ's local distance before investigating Apple Health, Garmin or Strava.
- Check QZ history before testing external uploads. If the summary shows a local browser/localhost error, identify whether the error is in the image/summary rendering or the FIT generation. Check the original FIT attachment and whether it opens before requesting a new workout. In a reviewed Android case the user initially reported a FIT-production error but confirmed that the FIT was attached and only image generation had failed. If the local and receiving summaries differ, inspect the original QZ FIT (including backup if present), its record timestamps, elapsed time and final cumulative distance; compare the receiving-service export if available.
- If the recording appears to stop during app switching on iOS, compare a short foreground session with a separately labeled session containing a deliberate app switch, using the same build and settings. Report the installed build and iOS Background Keep Alive state if available; use the [iOS FAQ](../faq/ios.md) for supported background-mode setup. Do not assume the background feature fixes recording merely because it supports a continuing virtual connection.
- Provide a QZ debug log with the approximate start and stop times.
- If the activity reached Strava or local history but the workout-report email is missing, record the workout date/time and which artifacts are missing (report, FIT, charts or debug log). Check the recipient mailbox and spam folder for the matching workout subject; where available, support can compare the delivery status for that report before asking for configuration changes. Distinguish a missing send from a delivered message not found by the user. An open-tracking event alone does not establish that the recipient personally read the message.
- For consecutive workouts, establish whether the user intentionally stopped and restarted the machine or whether the app created a second session unexpectedly. Check the FIT and on-screen summary for **each** session before requesting a repeat. If only the second email is missing, request the debug log spanning the second Stop, and record whether Charts was opened during that session. A log ending at the first Stop cannot diagnose the later email; opening Charts is a reproduction detail, not a proven cause.
- For a frozen live Odometer tile, compare the final local QZ history and external activity distance for that exact session, then ask whether elapsed time and live speed continued when the tile froze. Preserve the existing distance-source and upload settings when both saved distances are correct; capture a timed debug log and screenshot of the stuck tile before changing them.
- For a GPX activity whose saved route begins with a stray straight segment despite valid subsequent points, compare the selected route with the first exported FIT position records and the previous activity's final position, separately from route preview and live elevation/distance. A candidate workout-position reset was supplied in [PR #6440](https://github.com/cagnulein/qdomyos-zwift/pull/6440); a later Tour 600 test-build report described correct FIT route lines on two activities, but the exact revision and original FIT positions were not independently verified. For a missing treadmill incline trace, check standard FIT record Grade separately from cumulative ascent/altitude and live incline. [PR #6447](https://github.com/cagnulein/qdomyos-zwift/pull/6447) has been merged to preserve fractional Grade in treadmill FIT records. An owner confirmed decimal inclines in the test APK's exported FIT, and a subsequent support review of the submitted FIT reported populated standard Grade fields throughout the activity, including fractional values. This supports the export change; receiving-service chart rendering remains separate. Verify the installed build contains the change, then compare the original record-level Grade values with the corresponding live incline, including zero and fractional transitions, before diagnosing a receiving service's summary.
- If a physical treadmill Stop ends motion but QZ continues counting time or fails to save, distinguish physical Pause, Resume, Stop and QZ Stop in existing traces. Compare driver status messages, recorded active time and whether local history contains a finalized session before investigating upload. A Domyos Run 500 owner confirmed that the Android test build's opt-in physical Stop handling opened the workout summary on direct Stop, Pause/Resume/Stop and Stop while paused. [PR #6469](https://github.com/cagnulein/qdomyos-zwift/pull/6469) is merged; the short hardware tests did not include Strava upload or a long workout. Verify saved local history separately from external upload and confirm the installed setting/build. Zero speed alone must not be treated as an explicit Stop.

### Why it matters

- Live telemetry is not proof that a workout was recorded and finalized.
- Distinguishing local history from external upload failures isolates the affected step. A reviewed treadmill report described a correct final live distance but only a fraction of that distance/time in the uploaded activity. App switching was suspected, but the original recording and controlled comparison were still required to establish the cause.
- A reviewed case reported a successful Strava upload but a missing report; the delivery service recorded delivery of the matching workout message, which was subsequently forwarded. The missing report was therefore not evidence of failed recording or upload.
- In a reviewed treadmill report, both intentionally split sessions had separate readable FIT files and on-screen summaries; only the second email was missing. The owner also confirmed that unintended recording after shutdown was no longer occurring. These were separate symptoms; the second session's stop-time log was still missing.
- A NordicTrack T Series 8 report confirmed a stuck live Odometer during two activities, but the local workout history and Garmin Connect showed the correct saved distance. This narrows the symptom to live distance presentation or its source rather than a demonstrated loss of recorded distance; the cause remained unverified.
- A subsequent T Series 8 report described distance freezing near 3 km during a longer physical workout; support's review also identified speed ceasing to update and a candidate correction was supplied. Unlike an isolated stuck Odometer with correct saved distance, simultaneous speed/distance loss warrants inspecting the physical telemetry and distance-source timeline and comparing saved totals. Whether the newer build restores both values is still unverified.
- If live QZ metrics and Garmin Companion HR work but Garmin Connect uploads fail, distinguish the settings page's authentication acknowledgment, an explicit Test Garmin login result, whether an MFA challenge was actually issued, and the final upload result. In a NOHrD follow-up, the owner reported a successful settings acknowledgment but the explicit test reported that host authentication was required, with no received MFA challenge and no uploaded activities. Check local recorded FIT and the exact error stage before repeating login or changing Bluetooth settings; never request credentials or MFA codes in a diagnostic report. The authentication failure and upload resolution remain unverified.
- If a workout appears in Apple Health but its calorie value is absent, distinguish permission to write **Workouts** from permission to write **Active Energy**. Check both QZ write permissions and the same activity's source/details before collecting new logs or assuming the calorie calculation failed. If the entire workout is missing, use the recording checks above instead. The permission comparison in the Horizon report remained pending.
- A Garmin Fenix rowing report described working live QZ metrics on the watch, but two activities in Garmin Connect and approximately doubled training load. Before adjusting HR or training-load calculations, compare the two activity sources, timestamps and duration: an independent watch-recorded session and a QZ upload can overlap. Determine which one should be retained, and verify one subsequent ordinary session produces the intended single activity while keeping the desired live metrics. The duplicate origin and single-recording outcome were not yet established; do not infer a training-load formula defect from duplicated records alone.

## Running cadence looks correct in QZ but is doubled in Garmin Connect

### Provide first

- QZ version and platform, treadmill model, and the cadence source (watch, footpod, chest strap, or treadmill).
- One comparison from the **same completed running workout**: cadence shown in QZ while running versus cadence shown in Garmin Connect, with the values and units (steps/min or strides/min).
- If Garmin Connect's cadence **graph** looks correct but its **average/maximum summary** is doubled, include both views and the exact QZ build; these are different FIT fields.
- Confirm how the activity reached Garmin Connect: **QZ Garmin Connect upload**, an intermediary such as Strava, or a separate watch recording. Include a screenshot of the Garmin activity showing its recording device/source.
- Report the value of **Half Cadence on Strava** under QZ's power-sensor options, even when the destination is Garmin Connect. State whether a *new* workout was recorded after changing it.

### If still unclear

- Record one short new treadmill workout with a stable cadence. Send its **original QZ-generated FIT file**, the QZ debug log from the same session, and the Garmin Connect cadence graph/source screenshot.
- Compare the cadence stored in the FIT records with QZ's live value and Garmin Connect's displayed value **before** changing additional cadence settings. Do not rely on an already-uploaded activity to test a setting change.

### Why it matters

- QZ's FIT exporter applies the **Half Cadence on Strava** option to the cadence field in the exported FIT records, regardless of the upload destination.
- FIT record samples and FIT session summary cadence are stored separately. Current QZ code applies the conversion to both; a graph/summary mismatch on an older build needs the original FIT file and version before assuming a sensor problem.
- Garmin's presentation of running cadence may differ from the underlying FIT cadence units. Comparing the original FIT and the actual upload route distinguishes export conversion from downstream interpretation or a second recording.
- A FitPro treadmill owner reported correct live Watch stride rate and console steps/min, but exactly doubled cadence in Strava. A new FIT export with Half Cadence on Strava enabled was requested; the setting affects other FIT consumers too and does not change the live cadence tile or existing activities. The conversion retest remained pending; do not halve the actual Watch input to compensate for a downstream display convention.

## Strava does not show treadmill elevation on the activity page

### Provide first

- QZ version, treadmill model, and whether QZ showed changing incline and accumulated elevation gain during the workout.
- A screenshot of the individual Strava activity and its activity type/virtual/indoor classification; state whether elevation appears in Strava's weekly totals or another activity viewer.
- State whether the workout was uploaded directly from QZ, via Garmin Connect, or through another service. If available, compare the **same workout** in Garmin Connect.

### If still unclear

- Provide the original QZ FIT file and one screenshot of the QZ workout summary. Compare the FIT session's **total ascent** with what the receiving service displays.
- Check the activity classification against the existing [treadmill/Strava FAQ](../faq/treadmill-troubleshooting.md) before requesting another workout or changing route settings.

### Why it matters

- QZ writes total ascent into the FIT session. A missing elevation field on an individual Strava page does not necessarily mean the workout file lacks elevation.
- Comparing the source FIT, an independent viewer, and the activity classification distinguishes a recording defect from an external display or classification choice.

## Garmin Connect imports a QZ workout with Training Effect but no VO2max update

### Provide first

- QZ version and platform, activity type (indoor cycling, treadmill, etc.), and whether the workout was uploaded by **QZ to Garmin Connect** or recorded directly on a Garmin watch through ANT+.
- Screenshot the relevant QZ Garmin/FIT export settings, especially **Training Effect**, the selected **Garmin device/product**, and whether its device ID/serial is the default or customized. Mask any personal device identifiers in screenshots.
- Screenshot the resulting Garmin Connect activity showing which Training Effect or VO2max fields appear, and specify whether the concern is a missing activity metric or no change to the account's fitness estimate.
- State whether heart rate and power were present in the workout and give its approximate duration and intensity.

### If still unclear

- Provide the original QZ-generated FIT file for that workout and a screenshot of the Garmin Connect activity details. Check the file's device identity and session metrics before changing multiple settings.
- If support asks for a comparison, record a short new workout with the requested Garmin device selection and note the exact settings and result. Do not assume an existing activity will be recalculated after settings change.
- Request a QZ debug log only if the upload itself fails or there is evidence that expected data was not exported; a missing VO2max estimate alone is not a Bluetooth diagnostic.

### Why it matters

- QZ's FIT exporter writes manufacturer, product and serial/device identity according to its Garmin Training Effect and device-selection settings; an unexpected selection can affect how the activity is presented.
- Uploading a FIT activity to Garmin Connect and broadcasting live data to a Garmin watch are different paths. A successful upload or Training Effect value does **not** by itself prove Garmin will update VO2max for that workout.
- The [Garmin integration FAQ](../faq/integrations.md) describes the two paths; this intake distinguishes file metadata, missing sensor data and Garmin-side eligibility before recommending a configuration change.


## Strava treadmill interval pace graph is erratic despite correct recorded speeds

### Provide first

- Exact treadmill model, QZ platform/build, and a screenshot of the affected Strava activity showing the pace graph and interval times.
- During one short slow/fast interval test, compare the treadmill console speed with QZ's **Speed** tile at both speeds. State whether the discrepancy is visible in QZ or only after export.
- Screenshot **Treadmill Options > Treadmill Direct Distance** and identify the cadence source (treadmill, footpod, watch, or QZ speed-based estimate). Report **Cadence Gain**, **Cadence Offset**, **Step Gain**, and the running half-cadence export option if cadence is also abnormal.

### If still unclear

- Send the **original QZ-generated FIT file** for the affected workout and a short QZ debug log spanning one slow-to-fast-to-slow interval, with approximate times. Do not substitute a Strava screenshot or an exported summary for the original FIT.
- Compare successive FIT **speed** and **distance** records independently. Note whether speed follows each interval while distance remains constant and then advances in coarse steps (for example, 100 m).
- If the treadmill reports coarse distance increments and **Treadmill Direct Distance** is enabled, compare a **new** short interval recording with that option disabled, keeping the other settings unchanged. Compare the new FIT distance progression and Strava graph; do not assume an old upload is recalculated.
- If cadence is zero or implausibly doubled, compare FIT cadence samples with the QZ live cadence and the cadence source/settings separately from the pace investigation.

### Why it matters

- Correct live speed and correct FIT speed samples do not guarantee a smooth downstream pace graph: coarse machine-reported distance increments can distort pace calculations independently of speed.
- A support capture showed valid interval speed changes but distance advancing in large discrete steps with **Treadmill Direct Distance** enabled. The resulting Strava pace issue remained pending a new recording; this is a diagnostic distinction, not a confirmed universal fix.
- Cadence gain/step settings and the exported cadence convention are a **separate** path from FIT speed/distance. Requesting the original FIT distinguishes QZ recording from downstream display interpretation before changing unrelated settings.

## Step Count continues after Stop and an apparent new workout

### Provide first

- QZ platform/build, treadmill model, and the step/cadence source (treadmill, external running sensor, or estimated cadence).
- State the **exact controls** used to end and restart the activity: QZ **Stop** and **Start**, or the treadmill's physical controls. Include whether QZ's elapsed-time counter restarted and whether the **Step Count** tile reset.
- Give the Step Count immediately before stopping and immediately after the attempted new start. Confirm whether speed/cadence continued to update.

### If still unclear

- Repeat one short, controlled session using **Stop and then Start directly in QZ**. Record the time of both presses and the Step Count before and after; do not change sensor settings during the comparison.
- If the count still carries over, send a QZ debug log spanning both actions and a screenshot of the relevant tiles. Specify whether the log contains a QZ Start event after Stop.
- Compare with a separate attempt using only the treadmill's physical controls if that was the original sequence. Do not request sensor protocol captures unless the step readings themselves are wrong.

### Why it matters

- Stopping or restarting the treadmill motor does not necessarily start a **new QZ workout session**. A log showing Stop without a subsequent QZ Start cannot establish that session counters failed to reset after a new workout.
- Distinguishing session state from the incoming cadence/step stream prevents unnecessary sensor or FIT-export troubleshooting. This comparison is diagnostic intake, not a confirmed fix for every Step Count issue.

## Treadmill step count stays at zero while other metrics work

### Provide first

- Exact treadmill and console model, advertised Bluetooth name, QZ platform/build, and operating-system version. Include firmware and manufacturer-app versions if readily available.
- During one short walk, report which QZ live metrics update and whether the **Step Count** tile is absent, stays at zero, or changes. Compare the step total from the treadmill's manufacturer app for that same session; if the concern is Apple Health, say separately whether QZ shows steps and whether Apple Health records them.
- State how the session was started and stopped (QZ controls, treadmill controls, or both), its approximate duration, and when each step total was checked.
- If live Step Count is correct, report the final value immediately before Stop, whether QZ's workout summary/history includes it, and whether the matching Garmin Connect or Apple Health activity shows it. Distinguish activity-level steps from the platform's daily step total.
- If exported steps are missing or doubled, compare **total steps and cadence separately** for the same workout. Give the QZ final step total, the receiving activity's step total, and its cadence graph/summary values with units; correct cadence does not establish a correct total step count.
- Record whether the receiving activity is classified as **Walking, Running, or Virtual Run**, how it was imported, and the values of **Strava Virtual Activity Tag**, **Force Running Activity**, and **Half Cadence on Strava** used when the new workout was recorded. Do not change all three again merely because one exported metric remains wrong.
- Provide screenshots of the relevant QZ dashboard tiles and the manufacturer app's workout summary/details for that same session. Mask names, account identifiers, and unrelated health information.

### If still unclear

- Enable QZ Debug Log before connecting, reproduce one short walk, stop the QZ session to finalize the log, and provide the complete `debug-*.log` file. Include the approximate time at which steps should have changed; a FIT workout export is not a substitute for this connection log.
- If the log contains a decrypted step-count field, report its timestamp and the simultaneous QZ tile value. This confirms that step data reached the decoded device payload, but does not by itself establish that QZ mapped it into the live tile, workout record, or Apple Health.
- If the QZ Step Count is correct but Apple Health is not, provide the QZ workout's step total and a screenshot of the matching Apple Health activity/step view and QZ Health permissions. If QZ never shows steps and the log does not identify the source, provide nRF Connect screenshots of the advertised device name and connected services; do not collect BLE captures before confirming the basic identity and QZ-only result.

- If live steps are correct but a completed-workout summary or external export omits them, request the original QZ FIT file (including the backup FIT if available) from the **same session**, with the corresponding summary screenshots and export destination. Check the session and lap total-cycles/total-strides fields before requesting another Bluetooth capture; a FIT file is appropriate for this export question, not a substitute for a connection log. If available, compare the FIT downloaded from the receiving service with the original.
- For a build that includes walking/running stride conversion with **Half Cadence on Strava**, compare the exported stride count with the exact native QZ count and Apple Health count. If the total is odd, note that complete strides represent pairs of steps; check the separate exact-count field when present. Record the installed build rather than assuming this conversion is available in every release.

### Why it matters

- Speed, distance, and cadence can work while a separate step-count field is absent or not mapped into the QZ workout session. A working Bluetooth connection alone does not establish that step counts are available in QZ's live tiles or exports.
- Comparing the same session across the treadmill app, QZ, and Apple Health separates device telemetry from QZ display/session recording and downstream HealthKit export.
- In a reviewed WalkingPad report, a test build subsequently restored the live count, but the completed workout summary and Garmin Connect display still needed investigation. This separates the live telemetry fix from session recording and downstream export.
- QZ's FIT exporter (`src/qfit.cpp`) writes a positive final treadmill step count to the session's total-strides field. A decoded device value or live tile does not prove that the final FIT field was populated or that a receiving service will use it for its daily step total.
- FIT cadence conversion and total-strides are separate export paths. A reviewed follow-up reported correct cadence but doubled activity steps. A subsequent test build containing the walking/running stride conversion was reported to correct the activity step count. Verify the specific build and export fields before proposing another cadence adjustment or assuming a sensor fault; the receiving platform's daily step counter remains a separate question.
- In a reviewed Apple Health walk, disabling Direct Distance from Treadmill restored plausible QZ and Health distances relative to the console, and Health listed a separate QZ step record. That confirms recording of steps, not their measurement source. QZ's summary label said Run; the actual Apple Fitness activity type and the matching debug log were still needed to establish whether the watch saved an Indoor Walk or Indoor Run.

## A physical rower workout is saved or uploaded as cycling

### Provide first

- Exact rower model, Bluetooth name, QZ platform/build and whether QZ identifies the connected machine as a bike or rower.
- Report which QZ tiles update during rowing (stroke rate, stroke count, distance, watts) and whether the activity is classified as cycling in QZ's history, Garmin Connect or another receiving service.
- Screenshot the selected physical-device profile and the **Virtual Rower** option. State whether a separate training app receives data through QZ.

### If still unclear

- Record one short QZ-only rowing session. Provide its original FIT file and the matching local and receiving-service summaries. Compare the FIT session and lap sport/subsport fields before changing virtual pairing settings.
- If the original FIT already identifies cycling and QZ uses a bike handler, collect a startup debug log showing the selected handler, connected services and a short rowing period. A scanner service list can help distinguish a shared bike/rower protocol from correct physical-device classification.
- When testing a model-specific correction, verify the installed build, the indoor-rowing activity type and the plausibility of live stroke rate/distance separately.

### Why it matters

- QZ's FIT exporter selects sport based on the physical device type. Its Virtual Rower setting changes the profile exposed to receiving apps; enabling it does not itself reclassify the recorded physical activity.
- In a reviewed rower case, QZ used a bike handler and recorded cycling even with Virtual Rower enabled. The handler and export type therefore need to be checked before investigating Garmin or changing the virtual profile. A corrective test build was supplied, but hardware confirmation was still pending.

## Heart-rate zone timers carry over into a second workout

### Provide first

- QZ build/platform, fitness machine, heart-rate source and how each workout is started (QZ Start, physical controls or a detected class).
- Describe the exact Stop-to-Start sequence for two consecutive sessions without restarting QZ. Record elapsed time, the individual HR-zone timers and other session counters immediately before Stop and after the second Start.
- State whether the heart-rate source was disconnected and reconnected between sessions, and whether the incorrect totals appear in the live tiles, workout summary or both.

### If still unclear

- Capture one debug log spanning both sessions, with the time of each Stop/Start and the detected class prompts if applicable. Compare the second session's elapsed time and summed zone durations against the first and second workout summaries.
- If a test build changes reset behavior, repeat the same two short sessions without altering heart-rate settings. Compare a QZ-only Start/Stop sequence separately if the failure depends on class detection.

### Why it matters

- Live heart-rate measurement and cumulative time in each zone are independent. Resetting elapsed time or other counters does not establish that zone accumulators reset.
- A reviewed back-to-back cycling class report showed HR-zone durations continuing from the preceding activity while other tiles reset. The build in which it was noticed does not establish when the defect was introduced. A subsequent test of the correction confirmed that the HR-zone tiles reset as intended; the exact introduction date of the defect remains unestablished.

## The upload confirmation disappears behind the workout summary

### Provide first

- QZ build/platform, classic or modern UI, and the configured upload mode (for Strava, Request versus Always or Disabled).
- Describe the sequence from Stop through the upload prompt and summary. State whether the dialog disappears, navigation becomes blocked, or an activity is actually uploaded. Report whether the original FIT appears in local history.

### If still unclear

- With the same settings, use one short disposable test workout and a screen recording showing the Stop action and screen transitions. Avoid approving an unintended upload; check local history and the receiving service independently.
- If a test build changes dialog ordering, repeat the same sequence and verify that the prompt is visible and both choices work before the summary is presented.

### Why it matters

- A hidden modal dialog can block navigation even when the workout has already been saved. That is different from failed recording or authentication.
- A reviewed Android modern-UI report described the Strava Request dialog becoming invisible when the summary opened. A development correction changed the presentation order; the reported device still needed confirmation. See the [upload-mode FAQ](../faq/integrations.md) for normal settings.

## A new workout starts after the treadmill has been switched off

### Provide first

- Treadmill model, QZ platform/build and whether automatic start/pause is enabled. Identify which controls ended the preceding activity, and when the machine was powered off.
- State whether the belt was actually stationary, whether QZ still showed old speed/incline/power, and whether elapsed time reset or a new activity appeared in local history.

### If still unclear

- Preserve a debug log covering the end of the first activity, disconnect, any automatic Start and the next recorded activity. Compare the connection state, last valid telemetry and session state when the new recording starts.
- With the treadmill stopped, repeat the normal end-of-workout and power-off sequence. For a test build, also verify normal Start/Pause/Resume while connected using safe low-speed, unoccupied operation with physical Stop and safety key accessible. Do not induce a disconnect while the belt is moving.

### Why it matters

- Retained metrics and a new activity timer do not prove the machine is connected or moving. In a reviewed Vision T600 case an extra workout was recorded after power-off; a connection-state guard for automatic start was prepared and still needed hardware validation. Distinguish the false recording from ordinary short pauses during a connected workout.

## Bike console distance differs from QZ distance even during the same ride

### Provide first

- Exact bike/model, QZ build, active driver and whether speed is machine-reported, computed from cadence or calculated from power. Record Speed Gain, Speed Offset and the speed-calculation mode.
- Establish which distance is the reference: physical console, QZ live odometer/local history, or a receiving app's virtual route. Compare the **change** in both odometers over the same timed interval rather than final totals of possibly different sessions.

### If still unclear

- Collect two short, comparable steady-cadence intervals with the same configuration. Record the console and QZ speed, cadence, start/end odometer, elapsed time and gain. Check that the calculated distance is consistent with the relevant speed integration before changing gain.
- If support confirms that the driver's recorded distance is integrated from scaled speed, compare the ratios between the reference and QZ distance across repeated intervals. A proportional correction is meaningful only if the ratios are reproducible and offset, speed mode and timing are accounted for. If the machine supplies a separate distance field, compare that raw field with the console separately before proposing direct-distance use.
- If it is elapsed time rather than distance that differs, measure the QZ **Elapsed**, **Moving Time** and live **Speed** tiles against the physical display across pedaling, a short coast and a stop. See the [timer behavior FAQ](../faq/settings.md#what-is-the-difference-between-elapsed-and-moving-time-in-qz). Record Continuous Moving, pause state and the active speed-source settings; keep them unchanged until the first difference is identified, then compare the same short sequence with Continuous Moving off if it was enabled. A nonzero calculated or stale speed after pedaling stops can keep QZ's elapsed timer running even when Continuous Moving is off.

### Why it matters

- In an Echelon EX-7s report, QZ integrated its calculated speed rather than using the distance field received from the bike. The owner found substantially different implied speed gains across two sessions. No single calibration was established, and the raw distance field's agreement with the console remained unverified. Zwift's own simulated distance is a separate quantity; changing QZ gain to force agreement without a controlled comparison can conceal the real difference.
- In a connected Adidas C-1/MyWhoosh report, the rider noticed QZ speed exceeded the external virtual speed disproportionately on steeper grades. Machine-reported speed and simulated speed based on watts/terrain are not the same; compare simultaneous watts and grade requests before proposing a correction factor. Power-based speed in QZ can be a separate comparison, not a promise of matching the receiving app's physics. A lower displayed QZ grade should be investigated independently of the speed difference, including simulation gain and actual load; no single speed correction was established.
- A Yesoul G1M owner reported that the display timer stopped with pedaling while QZ's elapsed timer continued until Pause or Stop. Check the actual QZ speed at the same instant, then compare elapsed versus moving time before attempting distance calibration. In a subsequent G1M Plus report, support found Continuous Moving and Speed calculates on Power still enabled at startup despite a reported change, with zero incoming speed, cadence and power. The owner had mistaken a red enabled switch for disabled and reported that timing worked after correcting the settings. Verify persisted toggle values after restart rather than relying on a color or verbal description; compare only the same stop/start interval and identify which timer runs ahead. A small residual difference remained unexplained, and the manufacturer's timing rule need not be identical to QZ's. Because both settings were prescribed, the comparison did not isolate the effect of each.
- A FitShow treadmill owner reported QZ distance following raw machine distance while the external apps used speed corrected by gain/offset. Compare the raw distance deltas, elapsed active time and integral of corrected speed before changing the direct-distance option repeatedly; external simulated distance can still differ. A candidate calculation using corrected speed when gain/offset are non-default was prepared, but the odometer and FIT comparison remained pending.
- A ThinkRider XXPRO Windows case reported almost exactly doubled QZ distance. Support attributed the duplicate accumulation to overlapping Cycling Power and Indoor Bike Data notification streams describing the same ride and proposed integrating once across them. Compare notification timestamps and per-source distance increments against the same physical session; do not halve Speed Gain to mask duplicate integration. The candidate's reported regression checks passed, but physical distance retesting remained pending.

## Apple Health or Fitness shows a completed treadmill workout but no interval splits

### Provide first

- QZ and Watch build, iOS/watchOS versions, and whether the workout was recorded by QZ on the phone or QZ on the Watch. State whether it was a free run, structured QZ program or independent Watch workout.
- Record the actual AutoLap on Distance value and Auto Lap on Segment setting, plus manual laps or program-row boundaries produced in QZ. Report where splits are missing: local workout, FIT, HealthKit segments or Fitness display.

### If still unclear

- Before another run, verify that QZ is configured to create the requested lap boundaries. A distance-lap value of zero does not create kilometre laps during a free run. For structured rows, distinguish program-generated boundaries from distance-triggered laps (see the [program lap FAQ](../faq/training-programs.md#can-qz-automatically-create-a-lap-for-each-interval-of-a-structured-workout)).
- Compare an existing QZ recording's boundaries with the corresponding Apple Health workout and the Fitness presentation. For a build testing HealthKit segment export, verify segment count/order and saved duration/distance, including Watch reconnection when relevant; do not infer Fitness display support from a successful total-distance sync.

### Why it matters

- A TestFlight report of missing Apple Fitness kilometre splits was reviewed with AutoLap on Distance set to zero. The segment-export candidate ([PR #6366](https://github.com/cagnulein/qdomyos-zwift/pull/6366)) exports existing boundaries rather than independently generating kilometre splits. The follow-up enabled 1 km AutoLap; the debug log contained eight distance-lap events. The owner initially saw neither splits nor segments, then found both distance-length and shorter program-phase events further down in Apple Health's workout details while Apple Fitness still had no Segments section. This verifies Health saving, not Fitness rendering. Support identified that both event types were exported as segments; distinguishing distance lap events from program-phase segments in PR #6366 is a candidate, not a guarantee of how Fitness presents third-party workouts. Inspect the complete Health workout and the corresponding Fitness view before requesting a repeat workout. A program running past its last row was a separate end-of-program configuration issue, not a Watch split symptom.

## Automatic program laps omit the end of the warm-up

### Provide first

- Exact QZ build, program source and the actual imported workout (sanitized), especially the warm-up ramp's duration/distance and the first interval. Record Auto Lap on Segment and AutoLap on Distance values.
- Compare expected boundaries against local QZ lap events and the original FIT lap records before looking at an upload service. Note whether only the warm-up boundary is missing or subsequent laps are wrong too.

### If still unclear

- Use the existing recording and workout definition first. Check whether a final ramp step ends the warm-up without emitting a lap, whether the next row emits it, and whether intermediate ramp steps incorrectly produce extra laps. A short simulated workout can isolate the boundary logic without another physical treadmill test.

### Why it matters

- One Intervals.icu treadmill report described a distance-based ramp warm-up whose first lap included the following short interval; subsequent laps were correct. The support review identified a likely end-of-ramp boundary issue and proposed a regression case; no matching debug log was available for that workout and the correction remained unverified. This is a local lap-generation symptom, distinct from Apple Fitness hiding existing saved events.
- A combined FitPro candidate passed reported lap-boundary regression tests and was tested with six separate distance intervals; the owner confirmed all those laps appeared but there was no ramp warm-up in that workout. The missing warm-up boundary is therefore still awaiting the exact ramp-to-interval hardware comparison; a displayed first-lap index of zero is a separate labeling observation. In the same report, the owner confirmed corrected average pace/speed tiles and successful cadence/elevation export after changing the respective settings; the Watch relay remained intermittent.

## Average speed or pace tiles disagree with recorded distance and time

### Provide first

- Same completed workout's distance, active workout time, average speed/pace tiles and local FIT/history totals. Record km/mi units, moving versus elapsed time, pauses and whether speed was constant or changed in intervals.
- Compare the final aggregate with distance / active time (speed) and active time / distance (pace), not the arithmetic mean of sampled speeds or pace values.

### Why it matters

- In a FitPro treadmill case, live average tiles were inaccurate while Strava totals were reported correct. Support prepared a revision that derives both aggregates from workout distance and active time instead of averaging speed-change samples. The owner confirmed correct average tiles after installing the candidate. Verify pauses and zero-distance behavior separately; that successful local comparison does not imply a change was required in exported FIT data.
