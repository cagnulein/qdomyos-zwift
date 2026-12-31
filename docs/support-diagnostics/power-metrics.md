# Power and training metrics

## Power differs from the machine or training app

### Provide first

- Machine model and QZ version.
- One simultaneous power reading from the machine and QZ.
- The current Watt Gain and Watt Offset values.
- The configured FTP if the issue concerns power zones.
- Which power source is selected in the training app.

### If still unclear

- Record a short QZ debug log while pedaling steadily.
- Note the approximate time and expected versus observed watts. If the console shows nonzero watts but QZ remains at zero while cadence, speed and actual resistance update, compare the native power field in the received packets with the simultaneous console display. Check whether a working manufacturer-app capture also reports zero in the transmitted power field before altering gains or implementing a power formula.
- On a manually resisted bike where QZ and the receiving app show the same watts but the avatar is slow, check QZ alone before adjusting virtual speed or gains. At a comfortable, steady cadence, compare physical knob position/effort, reported resistance (if available) and watts across small resistance changes. Distinguish the bike's native power reporting from a QZ estimate; if the power source is an external sensor, identify it explicitly. A matching watt display confirms delivery to the receiving app, not that the source watts are plausible. If effort increases but native watts do not, investigate the source or estimation path before blaming virtual pairing.
- When the rider suspects inflated watts but has no trusted reference, keep Watt Gain at 1 and Watt Offset at 0 until comparing independent measured power at several steady cadence/resistance points. Outdoor versus virtual flat-road speed at similar perceived effort may suggest a discrepancy, but wind, drafting, positioning and the simulator's physics prevent it from calibrating watts. If power or speed disappears during the baseline, diagnose source telemetry before attempting calibration.

### Why it matters

- QZ can scale received power using gain and offset. A reviewed generic FitPro bike test confirmed speed, cadence, distance and console resistance while the received power field remained zero; the console itself displayed watts. Reading other metrics correctly does not establish that measured power is transmitted. An external power sensor or clearly labeled estimate is a separate path from decoding native power.
- FTP affects power-zone classification separately from watts.
- A Merach S15 test of the experimental custom resistance/watt table confirmed that changing the selected level in QZ changed estimated watts. The physical knob still needs to be matched manually; this is not remote resistance control or a calibrated power measurement. Record the table values and selected level, check Watt Gain and Watt Offset (1 and 0 respectively for an unscaled comparison), compare at a steady cadence, and distinguish perceived effort from independent measured power before treating a table adjustment as calibration.
- A MYX report with recovered cadence still had very low source watts during fast pedaling, according to the support log review; a second cadence sensor would not by itself correct a power-reporting problem. First establish the dedicated device handler and native watt readings, then compare the manufacturer's supported sensor calibration procedure, if available. A similar public report suggested sensor tuning could help, but this owner's tuning result was not verified. Do not publish or blindly apply undocumented sensor writes.
- A follow-up MYX capture reportedly contained valid changing cadence but zero in every reviewed native power message. Speed calculates on Power was enabled, so zero source watts also explained the zero calculated speed and distance. A comparison with only that option disabled can establish cadence-derived estimated speed; it cannot recreate missing measured watts for a receiving app. Verify native power/calibration using supported procedures before changing gain or downstream pairing. A later MYX comparison confirmed the advanced calibration was unsupported and the standard compensation succeeded, including usable watts and MyWhoosh operation. See the [MYX calibration FAQ](../faq/bike-troubleshooting.md#my-myx-bike-transmits-cadence-but-very-low-power-can-i-recalibrate-its-bluetooth-power-sensor-without-the-original-subscription-app) for the sensor-specific validated procedure. Inspect the received indication rather than the outgoing write; do not repeatedly calibrate or change Watt Gain if the sensor reports an accepted compensation. Check separately for nonzero native watts, return to zero at rest and accuracy against an independent reference. The manually adjusted knob is not automatic resistance.
- When cadence and resistance remain live but watts, speed and distance are zero, compare raw versus transformed watts and the power-based speed setting before investigating missing notifications. The [bike troubleshooting FAQ](../faq/bike-troubleshooting.md#qz-shows-cadence-and-resistance-but-watts-speed-and-distance-are-all-zero-could-a-power-calibration-setting-be-responsible) records the confirmed zero-gain correction. This is different from a native zero-power field.
- For a manual-knob FTMS bike whose QZ Resistance tile and watts barely change after adding physical load at steady cadence, inspect whether Indoor Bike Data actually includes the optional resistance field. An absent field can lead to a calculated equivalent resistance derived from cadence and received watts, rather than a measured knob position. In the Sunny follow-up, the analyzed packet flags omit resistance in the full measurement packets while including instantaneous power, and the rider reported nearly unchanged watts at two physical loads. A resistance offset changes the equivalent value, not the upstream native watts. Compare those same comfortable knob levels in the manufacturer app with QZ closed and compare physical monitor data if available; a separate calibrated power meter can provide an independent reference. The native-app comparison remained pending.

## Power is implausibly high and cadence may also be wrong

### Provide first

- Exact bike/trainer model, advertised Bluetooth name, QZ platform and **installed build**.
- During a short, steady effort, give the **simultaneous** QZ cadence, QZ watts, and resistance readings. Compare cadence with the bike console or a known independent cadence sensor, if available.
- State whether the bike itself reports power or QZ estimates it; if unsure, say which power source QZ is configured to use. Include current **Watt Gain**, **Watt Offset**, and any selected cadence/power sensor.
- Describe whether the error is constant, appears only at certain resistance levels, or coincides with abrupt cadence jumps. An external power-meter comparison is useful but not required initially.

### If still unclear

- Record a short QZ debug log beginning **before Bluetooth connection** and covering a brief idle period, steady pedaling at a comfortable cadence, and one small resistance change. Give approximate timestamps and the corresponding console values.
- If the cadence or power spikes, include a screenshot or short recording showing both tiles at the same time; do not rely only on workout-average watts.
- If support provides a parser test build, confirm its installed version and repeat the **same short test** with a new log. Keep the old and new logs distinct.

### Why it matters

- Some bikes derive power from cadence and resistance rather than transmitting independently measured watts. A malformed or misclassified cadence notification can therefore inflate both metrics; adjusting Watt Gain would mask the symptom without identifying the input error.
- In one reviewed case, an abnormally high wattage report led to a debug-log comparison that identified non-cadence frames being treated as cadence. The parser was changed, but the subsequent test build had not yet been confirmed by the rider.
- Comparing instantaneous cadence, resistance, and watts distinguishes **source/packet decoding** from an ordinary power-scale or FTP-setting discrepancy. For external meter versus trainer ERG mismatches, use the [external power-match intake](external-sensors.md#external-power-match-correction-appears-ineffective-during-erg-workouts).

## Power alternates or drifts only when an external app controls ERG mode

### Provide first

- Identify the bike/ergometer, its **USB/serial or Bluetooth connection** to QZ, QZ build, receiving app/version, and which device runs each app.
- Test a short, comfortable steady effort **with QZ alone**, then repeat with the receiving app connected in **free ride** and in a modest **ERG target**. Report which mode first shows the problem; do not change several QZ settings between tests.
- At the same moment, compare **bike console watts**, **QZ's live Power tile**, and **the receiving app's displayed watts**, plus the ERG target. Record a few concrete readings, especially whether power briefly falls to a fixed low value and then recovers.
- Screenshot the receiving app's **Power Source** and **Controllable** selections. Confirm that QZ, rather than the physical machine, is the intended bridge.

### If still unclear

- Capture two short, clearly labeled **QZ debug logs**, one with QZ controlling the machine without external ERG and one with external ERG active. Start logging before connection, include a steady pedaling period and one modest target change, and **stop the QZ session to finalize the log**.
- Record the relevant **ERG filter up/down** and **power averaging** options, and whether any were changed between runs. Compare identical efforts before and after changing just one option; report both displayed power and how resistance actually feels.
- If QZ's live power itself alternates between a very low reading and the plausible console value, preserve the raw incoming readings in the log before treating the receiving app as the source of the error. If QZ is stable but the receiving app differs, inspect the virtual power stream and pairing roles instead.

- For a resistance jump when a workout first loads, capture the first target request, actual watts and cadence immediately before and after the jump, then repeat with a comfortable steady cadence already established before starting the same workout. Keep the existing ERG settings unchanged for that comparison.
- When a calibration-based resistance lookup may depend on physical incline, disconnect the external ERG controller and use the machine's normal manual workout at a comfortable fixed resistance and approximately steady cadence. Compare settled measured watts at zero incline, a small supported nonzero incline, and zero again, without changing gain, calibration or resistance. Confirm actual resistance and cadence at each level, and record both console and QZ power. Do not extrapolate a flat calibration to other inclines without evidence.

### Why it matters

- The bike's reported power, QZ's processed power, the virtual power sent to a training app, and the app's ERG target are distinct signals. A mismatch visible already in QZ points upstream, whereas a mismatch only in the receiving app points downstream.
- In a USB ergometer investigation, QZ-only and MyWhoosh-controlled captures exposed a discrepancy that was initially attributed to outbound power but was subsequently traced to intermittent low power values coming from the machine. This illustrates why synchronized readings and paired A/B logs are more informative than changing ERG filters first.
- Averaging can conceal brief invalid readings without establishing their source; retain the original capture and avoid treating an unconfirmed filter adjustment as a resolved fix.
- In a reviewed MyWhoosh startup log, actual watts were below the requested target at low cadence and QZ increased resistance; when cadence and watts increased above target it reduced resistance. This establishes target-feedback behavior in that capture; the steady-cadence retest remained pending.
- In a reviewed NordicTrack X24 test at zero physical incline, the rider confirmed that ERG reached the requested moderate power, maintained it with occasional small discrete resistance corrections and decreased smoothly when the target fell. The support analysis reported an average close to target after settling. Compare actual power and correction frequency, not just the presence of alternating resistance levels. The faster calibration path was limited to zero incline; whether the same resistance and cadence produce different measured watts at other inclines remained open.
- A MyWhoosh workout-mode report described frequent resistance/power changes during steady cadence, absent during free riding. Support's log analysis found gradually changing watt requests and duplicate outgoing targets sometimes about 50 ms apart. A steady-looking workout graph is not proof that the received target is constant. Count distinct target changes separately from retransmissions and compare a QZ-only fixed Target Watt interval with the receiving app closed. Neither repeated writes nor the external target ramp was established as the cause of the physical oscillations.
- A follow-up to the MyWhoosh oscillation report reproduced fluctuating power in a QZ-only fixed 100 W target test with the external app's host powered off; the support analysis indicated that outgoing power requests stayed constant. A native manual ride without QZ reportedly felt steady, but the console's own fixed-watt mode had not been established. This excludes changing MyWhoosh requests as a necessary condition in that comparison, not a QZ or machine-control defect. Compare native manual mode at fixed resistance/cadence and native target-watt mode if supported: distinguish fluctuating displayed watts with unchanged pedal effort from genuine resistance swings. Do not assign causality to command frequency merely because repeated requests are present.
- In a subsequent test of the fixed-target oscillation case, the owner reported steady QZ-only target power after a factory reset performed on the NordicTrack console, then successfully completed a short MyWhoosh workout with steady warmup and two brief target intervals close to their requested power. This establishes improvement for the tested console/session, not a proven calibration defect, a QZ fix, or long-term stability. The model's maintenance documentation distinguished incline calibration from power calibration; do not perform incline calibration to correct watts. Exhaust the non-destructive comparisons first; a manufacturer-supported factory reset is a last resort that can erase settings and should only be considered with the owner's informed agreement and any necessary backups.
- The same NordicTrack owner subsequently reported recurring power spikes during another MyWhoosh workout, including a nominally steady warmup, after the temporary post-reset improvement. The new matching log was not available to support and the QZ-only fixed-target comparison had not yet been repeated. Do not treat the factory reset as a durable fix or the relapse as proof of hardware failure. Re-check the fixed target with the external app closed, then compare the same external workout and native fixed-watt mode if supported.
- The NordicTrack fixed-target test was later repeated with MyWhoosh closed, before and after a console reset. The owner reported substantial resistance oscillation in both sessions; the reset no longer improved it. A constant requested target with fluctuating resistance is not necessarily a varying external command. Preserve matching target, measured watts, actual resistance and cadence traces; do not repeat resets as a presumed cure or claim a firmware defect without a native fixed-watt comparison.

## ERG target cannot be reached even at the highest resistance

### Provide first

- Exact ergometer model, QZ build, the machine's maximum **physical console resistance level**, and the highest level QZ can actually command. Report the ERG target and the observed steady watts, cadence, and resistance at the same moment.
- Confirm whether the power ceiling is also present when the machine is operated **from its own console with QZ and other controlling apps disconnected**. In the console's manual-resistance mode (not constant-watt mode), use a comfortable high level and report console resistance, cadence, and watts after a brief steady effort; do not force an unsafe maximum.
- State whether the target was tested after an ERG calibration reset, and whether a **QZ-only free ride** with several resistance levels was performed before returning to ERG. Include the selected Power Sensor source and whether automatic target-power control was active during calibration.

### If still unclear

- Provide two separately labeled short QZ debug logs: a **free ride** with a few safe, manually selected resistance levels and steady cadence, followed by a **modest target-power workout** without clearing the calibration in between. Note resistance, cadence, and watts at each step, plus the QZ settings controlling the allowed resistance range.
- If QZ power drops to zero or shows implausible spikes at low resistance, record which level and cadence produce those readings. Keep the raw log rather than relying on the filtered Power tile.
- Compare the console-only physical effort with QZ commanding a similar resistance. A photo of the console showing resistance, cadence, and watts is helpful only if the machine can display those values while not connected to QZ.
- On an incline-capable bike, also record the physical and reported incline immediately before the failing ERG transition. If support is testing a calibration-based adjustment that requires level incline, compare the same modest workout at the supported level condition while preserving cadence, calibration and native workout state. A reviewed experimental build failed to reach its target at +1% incline, where its faster calibration path was not enabled; the requested 0% retest was still pending.

### Why it matters

- A target above the machine's achievable power at the rider's cadence cannot be solved by expanding QZ's resistance limit alone. The independent console test distinguishes a genuine mechanical/physical ceiling from incorrect command scaling or telemetry.
- An empty learned ERG calibration table can prevent reliable target selection. A free-ride calibration test distinguishes missing learned points from an ERG control defect; do not infer that a reset alone fixes target tracking.
- Implausible or zero power at low resistance can mislead calibration and ERG feedback. Separating raw telemetry, resistance commands, and physical console output avoids treating a filtering artifact as proof of an achievable target.
- In a NordicTrack/iFIT bike comparison with ERG off and the native manual workout running, the owner reported higher native watts at a small positive incline than at zero incline, returning to the original watts on returning to flat, at the same resistance and nearly identical cadence. This establishes that inclination can affect the power/resistance relationship on the tested setup; it does not validate a universal table or prove an ERG defect. Compare flat, a small incline and flat again using matching native watts, cadence and resistance before considering calibration. A requested flat-in-ERG policy must preserve ordinary free-ride incline behavior and remains a proposed change, not a verified fix.

## ERG target reaches QZ, but the machine remains at its lowest resistance

### Provide first

- Exact machine and console revision, installed QZ build and APK variant, receiving app and platform. For embedded consoles, record whether iFIT is running and whether QZ uses direct USB-HID (FitPro) or the iFIT gRPC path, as identified in the startup log rather than inferred from the APK description.
- During two modest ERG intervals at a comfortable steady cadence, report target watts, actual watts, QZ Target Resistance, actual reported resistance and physical pedal effort. State whether incline/decline and QZ manual resistance work separately.
- State whether Automatic Virtual Shifting is enabled and whether resistance or ERG settings have changed since the last test.

### If still unclear

- Keep settings unchanged and provide one short debug log containing two target-power steps and their approximate times. Check the actual driver, incoming ERG requests, outgoing resistance commands and reported machine response before adjusting filters or gain. For a gRPC console, record whether the native workout is actually RUNNING rather than merely whether iFIT is open. If a resistance write returns STATE_INVALID while the native session is IDLE, compare a small manual resistance change with QZ alone after starting a supported native manual workout, before collecting further ERG calibration data.
- After manual control is confirmed, if a model-specific power curve is needed, collect a small grid of actual displayed watts at comfortable native resistance levels and stable cadences with ERG and external control disabled. Keep incline fixed and the required native workout active, record the stabilization period and power source, and do not extrapolate unsupported levels as measured values.
- If average power is close to target but resistance feels abrupt, compare settled interval averages, spread of individual power samples, frequency and magnitude of resistance changes, and time to settle after each target transition. Record any dwell-time or tolerance changes and distinguish steady-state results from recovery/target-step behavior.
- If the correct driver has an experimental ERG correction, verify the installed revision first. Compare target tracking at steady cadence, a comfortable cadence change, then the transition back to free riding and normal gradient control. Stop if resistance becomes unexpected.

- When resistance initially rises but then stops below a persistent ERG target, capture the complete target-step, any intervening simulation/gradient requests, QZ's workout/ERG mode state and the next power target. Ask whether the workout actually contains Free Ride blocks, whether the rider paused or switched off ERG, and whether the target and ERG indicator remain visible. Distinguish an explicit mode transition from the receiving app sending a slope while the displayed workout target remains active.
- If a trial controller is slower after a large target step, compare a short gradual target staircase with a short larger step at the same comfortable cadence, then back to the lower target. Check accepted writes, time to approach target, slope-command timing and whether ERG resumes only on the next power request; preserve normal free-ride control and stop if effort is excessive.
- For a Peloton class controlling a Tacx trainer, first distinguish Power Zone (direct watt targets) from a regular class (Peloton-resistance targets converted for the trainer). Keep the last working conversion gain/offset and confirm Auto Resistance, Peloton Configuration and the T.Power tile. Use the Power Zone session's actual target and reported watts at steady cadence, then check a regular class through a target change separately. The imported workout XML describes intended class targets; a startup-only debug log or workout summary cannot show the commands issued during the ride.

### Why it matters

- Incoming target watts, a calculated target resistance, transmitted commands and actual physical resistance are separate checkpoints. Working incline does not prove that the resistance command path works.
- A reviewed console case received valid ERG targets but stayed at resistance level one; the startup log identified gRPC even though the initial report referred to FitPro. A driver-specific experimental correction was identified. A later capture showed explicit native-session IDLE rejections even with Zwift disconnected and ERG disabled; that established an unmet control-state requirement for those writes, not the cause of every earlier regulation problem. A follow-up X24 Gen 7 test confirmed manual resistance changes in both directions after starting a native manual iFIT workout, with the previously rejected commands now accepted. A subsequent calibrated test confirmed accepted resistance writes and close average power tracking across multiple targets, but adjacent resistance levels still oscillated at higher targets and the rider noticed abrupt changes. The ERG-to-free-ride transition was not tested. Average accuracy does not establish smoothness or complete control validation.
- The [console integration FAQ](../faq/nordictrack-ifit.md) distinguishes FitPro and gRPC requirements. Do not stop iFIT on the gRPC path merely to reproduce a direct-USB test.
- In an experimental X24 control test, resistance writes were accepted and the low target was tracked, but a gradient request arrived before the higher target was reached. Continuous ERG corrections stopped and returned only when the next lower power target arrived. The rider confirmed an entirely ERG workout, no manual Zwift ERG switch or pause, and a still-visible higher target. The precise reason the receiving app issued a slope was not established; a faster initial approach using the measured calibration table was only a proposed trial, not a validated solution.
- In a Tacx NEO 2T Power Zone report, the rider initially felt no automatic adjustment and saw no target tile reading. Support's session-log analysis reported measured watts close to several increasing outgoing watt targets, with a prolonged initial plateau and very gradual steps. That supports ERG tracking in the analyzed interval despite little perceived resistance change. Verify the dashboard target display separately. Regular-class resistance conversion (including the reported worsening when gain was increased) remained unverified; do not use conversion gain to compensate for a direct watt-target problem.
- A NordicTrack X24 manual comparison reviewed by support found native watts increased materially at a small nonzero incline with cadence and resistance held approximately constant, then returned to the earlier value on flat ground. An opt-in **Level incline on ERG entry** candidate for the gRPC build requests physical level incline before calibration-based ERG control. This is separate from route grade display. Verify the native session remains active, physical incline reaches the requested level, power settles and manual grade control returns when leaving ERG; the candidate's hardware result was pending.

## ERG calibration learns new points, but resistance selection does not change until restart

### Provide first

- Exact machine/driver and QZ build, whether ERG previously worked with an existing calibration, and whether settings were restored or changed recently.
- Report target and actual watts, cadence, requested/actual resistance, Watt Gain/Offset and configured resistance limits during a comfortable steady interval. State whether native or estimated watts are used.
- If a calibration ride was performed, report whether newly learned points appear in the log and whether ERG was retested in the same QZ session or after a restart.

### If still unclear

- Preserve the existing calibration and settings. Compare a small comfortable target at similar cadence before and after collecting a few valid calibration points, then after restarting QZ. Keep gains and limits unchanged; stop if resistance is unexpected.
- Inspect the calibration update and the table actually consulted by the resistance lookup. Compare the timestamp of each learned point with the next lookup; do not assume persisted calibration and the live lookup use identical state.
- For a build offering **Lock ERG Calibration Table**, back up the tuned table, confirm whether the lock is enabled (default off) and compare the before/after calibration contents with the lookup/update events in one normal ERG session. If the lock is on, resistance lookup should continue with the imported/saved table while automatic samples do not update it. Test unlocking only if new learning is intended; keep explicit calibration resets separate. To investigate fewer resistance adjustments, compare repeated runs of the same modest workout from the same backed-up table, keeping cadence, targets, filters and settings comparable.

### Why it matters

- An incomplete calibration, a stale in-memory table, configured resistance limits and power scaling can all change the calculated target. A restart can mask a live-state defect.
- In a reviewed Pafers investigation, new calibration points were recorded while the ERG lookup used a separate table that was refreshed at restart. A correction was prepared. Follow-up hardware tests reported working manual resistance, ERG workout ramp and MyWhoosh free-ride resistance changes; the user also supplied logs showing calibration points added during manual control. Those observations support the corrected path without establishing behavior on every model.
- An iOS test of the opt-in table lock ([PR #6399](https://github.com/cagnulein/qdomyos-zwift/pull/6399), TestFlight build 1824) was reported successful: the owner completed an ERG workout, observed continued table lookups with no automatic point updates, and compared the full exported table with the original to confirm it was unchanged. Support also reported verifying lookup/update events in the log. The owner observed fewer adjustments than in a previous ride, but the lock does not add a resistance limiter or change ERG control; the comparison does not establish that learning caused the earlier adjustment frequency. Confirm the installed revision rather than assuming the feature is already in a store build.
