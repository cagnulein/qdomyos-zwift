# Treadmill control diagnostics

## QZ reads treadmill metrics, but some commands do not work

### Provide first

- The full treadmill model number, advertised Bluetooth name, QZ platform/version, and selected Specific Model option. If the model has had multiple hardware revisions, also report its manufacture date or console firmware version when available.
- Which actions work from the treadmill's physical controls, from QZ, and from the third-party training app? Check start, stop, speed, and incline separately.
- One concrete expected-versus-observed example for a failing command, including any delay.
- Confirm that QZ manual control was tested before troubleshooting commands from a training app.

### If still unclear

- Record a short QZ debug log with one clearly identified control action at a time and note the approximate time.
- For an FTMS treadmill, distinguish a **successful Bluetooth write** to the Fitness Machine Control Point (`0x2AD9`) from an actual **Control Point response indication** and a physical speed/incline change. If the write is acknowledged but the treadmill does nothing, preserve the raw command and any indication/response in the log.
- If QZ control fails but another app controls the treadmill, record **which action** that app actually performs (start, speed, or incline), not just whether it connects. When requested by support, an isolated nRF Connect control-point test can help identify missing responses; use a stationary, unoccupied treadmill with its safety stop available. Do not assume a write acknowledgment means the command was accepted.
- For a proprietary treadmill model whose control commands remain unknown, support may request a separate Bluetooth capture from the manufacturer's app. Keep QZ closed during that capture and perform distinct start, stop, speed, and incline actions.
- On iOS, a Bluetooth logging profile and a sysdiagnose may be required for the manufacturer-app capture. Collect this only when requested; diagnostic archives can contain sensitive device data.
- For a model-specific initialization delay, measure time from connection to completed initialization and first safe Start request. If controls fail only immediately after connection, compare one test after initialization completes, keeping the same profile/build. Check the physical console controls while QZ is connected as well as QZ's own controls.
- On a Horizon Paragon X that stops when local QZ speed or incline is requested, inspect **Force Using FTMS** before changing command encoding. With the dedicated Horizon Paragon X profile selected, compare a restart with Force Using FTMS disabled; preserve the physical stop controls and do not continue if motion is unpredictable. A reported follow-up confirmed the configuration correction worked, but did not separately enumerate which commands passed. Record each command and physical response individually.
- For a ProForm/NordicTrack Bluetooth treadmill with correct speed/incline readback but ignored local commands, verify the exact active Specific Model rather than trying nearby model numbers repeatedly. If the installed build includes the **ProForm/NordicTrack Generic (Experimental)** profile, compare it with the previously selected legacy profile, changing only that selection and restarting QZ. Check stationary connection and safety controls first; use existing logs if motion was unexpected. A 905 CST report isolated live telemetry from ineffective commands on neighboring CST profiles. The follow-up confirmed control with the Generic Experimental profile when the workout was started from QZ rather than the physical console. For a profile that acquires control on QZ Start, check initialization and the actual Start source before concluding the driver cannot control the machine. Perform only a safe, unoccupied test with physical Stop available. A separate PROSHOX3/PETL13716.2 report already had the generic profile and correct readback but had started from the physical console; QZ-owned Start and remote control remained unverified on that model.

### Why it matters

- Receiving speed and incline telemetry does not prove that QZ has the correct command sequence for that exact treadmill revision.
- A physical start or stop button is not equivalent to a remote command from QZ or the manufacturer's app.
- Separating individual actions and comparing QZ logs with native-app captures helps identify missing model-specific commands without confusing the data path with the control path.
- A working manufacturer-app incline command alongside an ignored standard FTMS control-point write points to a possible protocol or initialization difference. Device revision and the actual response indications are needed before changing a model-specific workaround or guessing proprietary command bytes.
- A ProForm Power 545i (PETL79817.0, `I_TL`) owner confirmed QZ Start/Stop, physical speed and incline changes, live readings and automatic Kinomap incline on Android using the experimental build from [PR #6334](https://github.com/cagnulein/qdomyos-zwift/pull/6334). Failed tests had Start before initialization completed or no QZ Start at all; the successful comparison had initialization complete before a QZ-owned Start, followed by confirmed console readback for Kinomap incline requests (0–3%). Waiting about 30 seconds after connection is a diagnostic step for this setup, not a universal delay. Confirm the exact build, profile and initialization-to-Start interval before changing the protocol.
- If the QZ dashboard appears active at zero speed on this model, record the **Pause on Start (Treadmill)** value. A subsequent hardware test confirmed that enabling it opened QZ paused and allowed the owner to start normally without first stopping the app's workout. Distinguish QZ's workout state from the console's physical state. A Kinomap Stop (`08 01`) received a success reply while the console still reported a 1 km/h setpoint until local QZ Stop; do not infer physical Stop support from the virtual acknowledgment. Automatic speed control and iOS are unverified. See the [Power 545i FAQ](../faq/treadmill-troubleshooting.md#my-proform-power-545i-shows-data-but-qz-or-kinomap-cannot-control-it-after-connecting-what-should-i-check).
- The Power 545i initialization/control correction is now merged; identify the installed build rather than assuming a store release contains it. A subsequent Android test of the separate remote Stop forwarding correction confirmed that Kinomap Stop physically stopped the Power 545i without local intervention, and automatic incline still worked. A first attempt interrupted by a license-verification disconnection was inconclusive; the successful second attempt establishes Stop for that test build and setup, not automatic speed control, iOS or every treadmill. Identify the installed revision rather than assuming a store release contains both corrections.
- The 905 CST owner also corrected the earlier report of inaccurate incline readback; actual Zwift incline appeared approximately doubled in a brief ride. Compare requested versus physical grade before applying the proposed Zwift Inclination Gain of 0.5. That adjustment and uniform scaling across grades were not yet verified.
- In an FS-family treadmill report, fractional QZ incline requests failed to increase it and sometimes lowered it to an integer, while console adjustments reported whole-percent increments. The [whole-percent step FAQ](../faq/treadmill-troubleshooting.md#my-treadmill-only-changes-incline-in-1-increments-why-do-05-commands-not-work-as-expected) records the confirmed setting correction. This asymmetry can be evidence of quantization rather than a broken Up button or missing command path; check the actual requests and readback before adjusting gain/offset. Pause/Resume is a separate issue.
- A separate ProForm Power 995i owner reported successful QZ Start and bidirectional manual speed and incline changes with **ProForm/NordicTrack Generic (Experimental)** on Android; support's review reported matching speed/incline readback and zero speed after Stop. This extends evidence beyond the Power 545i, but does not confirm all console revisions, receiving-app control, automatic speed or iOS. Identify the exact installed build and active profile before applying the comparison to a different machine.
- A Kettler Alpha Run 600 iOS report described a working FTMS treadmill handler followed immediately by a second, elliptical handler selecting the same advertisement while the Kettler workaround was enabled. Treadmill metrics then disappeared. For an apparent zero-metrics regression after initially successful service discovery, inspect both handler-selection events and the dashboard category, not just the first connection. Compare the exact active profile and workaround setting; the later build comparison below confirms recovery of the competing-handler symptom. Do not assume that a working initial incline/Stop path survives a second handler.
- The Alpha Run 600 owner subsequently confirmed that the newer build with the corrected KETTLER TREADMILL name exclusion and Force Using FTMS selected used only the treadmill handler and restored live metrics. Support's review of the corrected session log reported explicit FTMS Set Target Speed rejection (Op Code Not Supported), but successful Set Target Inclination responses and physical incline changes. Although the initial report described a missing inclination field, the corrected capture reportedly contained that field with a constant zero even after incline moved. A candidate build displays the last accepted target marked with `~` for the affected profile; that is an estimate, not measured inclination, and hardware validation was pending. Do not equate an accepted incline target with a measured position or infer speed control from incline success.
- A separate Alpha Run 800 report initially selected a nearby Life Fitness driver rather than the intended Kettler, then selected the actual Kettler but still lacked control on the older build. The owner reported both manual speed and incline working after updating. Confirm the active handler, actual advertised name and build before generalizing either result to another Alpha Run revision; automatic control and other functions were not tested in that follow-up.
- For a NordicTrack T6.5S v81 generic-profile capture, remote control initialization was reportedly absent after a rapid QZ active/paused/active transition while the console was idle, despite readback and plausible limits. Do not assume the longer console cooldown or the generic profile is fixed: review startup ownership and initialization in existing logs first. In a support-directed comparison, start QZ paused with the belt stationary and verify the QZ-owned Start sequence only if safe, unoccupied and with physical Stop available; do not repeat unexpected motion or a failed physical Stop. The owner subsequently confirmed remote control with the generic-profile candidate. The planned longer workout to check the console's approximately ten-minute cooldown remained pending; individual Stop/Pause actions were not separately confirmed. In contrast, the Power 995i owner subsequently reported Zwift controlling the treadmill using the generic profile; this is additional model-specific confirmation, not evidence for v81 or every control action.

## Zwift automatic incline stops while local treadmill control still works

### Provide first

- Treadmill model, QZ platform/version, and whether manual incline changes from QZ still reach the treadmill.
- Whether incline is expected through QZ's Zwift account integration or a paired virtual controllable device.
- Whether it never worked or stopped after working, and whether Zwift website sign-in works. Do not share credentials or tokens.
- One comparison of Zwift route grade, QZ incline, and treadmill incline.

### If still unclear

- Capture a short QZ debug log spanning session start and one route-grade change; remove sensitive authentication information before sharing.
- If authentication fails, isolate account access before examining treadmill commands.
- If incoming grade is visible, report Zwift Inclination Gain and Offset and compare two grades.

### Why it matters

- Missing incoming grade updates and rejected treadmill commands are different failure points.
- Successful manual incline control narrows the fault to grade acquisition or translation.
- A Sole F85 ENT report described initially working automatic incline through Zwift's API method, followed by a stuck QZ incline tile after a physical console speed change; QZ remained in the foreground with Auto Resistance enabled. A repeat with logging enabled worked throughout, but another session froze after a few minutes. The subsequent test-build comparison reportedly received changing Zwift API grades and produced uphill/downhill physical incline changes beyond the previous failure point. Zwift's Climb Control pairing is not required for this API path; distinguish API grade acquisition from BLE virtual controllable pairing. Retain the successful configuration and, if it recurs, compare avatar movement, received grades, QZ speed/incline and physical incline around the console speed action. Longer-session reliability and the cause of the earlier freeze remain unverified.
- A Zwift Climb Portal iPhone/iPad case reported loss of grade response when an OCR flag was enabled; the [Climb Portal FAQ](../faq/zwift.md#what-does-the-zwift-treadmill-climb-portal-option-do) documents the confirmed toggle comparison and supported OCR paths. For this symptom capture the active grade source (API, OCR or virtual control), mode flags and raw/displayed grade versus physical incline. Restore working grade acquisition before changing gain. If the required gain differs between portal and ordinary routes, compare time-matched incoming grades for both with other settings unchanged; the cause of the reported scaling difference was not established.
- In a LifeSmart TM6500 iOS case, automatic grade followed the route initially and then froze after a few minutes while treadmill speed continued to update. Support's review reported successful Zwift player-data requests followed by repeated authentication errors at the same time as the freeze. Capture startup through the first failed request and continued native telemetry; redact authentication payloads and identifiers. A restart comparison can establish whether grade acquisition temporarily recovers, without changing gain or the treadmill profile. A subsequent test of the newer build completed one full run with elevation adjustment working throughout, as reported by the owner. Further runs were pending; the authentication failure mechanism, the contribution of DIRCON and long-term reliability remain unverified.

## Treadmill speed or distance appears in the wrong units in QZ

### Provide first

- Exact treadmill model, QZ version, and the unit displayed on the treadmill console versus QZ.
- One fixed-speed example with the numeric value and unit from the console, QZ speed tile, and, if relevant, the receiving fitness app.
- Screenshots of both the device-specific unit interpretation setting (where present) and the QZ user-interface unit preference.

### If still unclear

- Change only the device-specific incoming-unit setting, fully restart QZ, and repeat the same fixed-speed test; retain the preferred display unit.
- Compare both speed and accumulated distance in a short controlled session before investigating Apple Health or other exports.
- Provide a debug log if the reported device value or conversion remains inconsistent.
- On the proprietary Horizon path, compare incoming physical speed, the local Speed +/− requested target, the driver-encoded target and subsequent console readback at the same unit setting. A correct display after changing the protocol-unit option does not establish that outgoing commands use that unit. Use existing traces first; if a corrected build is supplied, test only with automatic control disabled, an unoccupied belt at low speed and the physical Stop/safety key accessible. Verify Stop before any automatic-control test.

### Why it matters

- Incoming device units and preferred display units are separate decisions. A value interpreted as mph when the treadmill sends km/h can appear numerically correct but be labeled incorrectly and can also affect distance exports.
- Comparing the same physical speed before and after a single setting change isolates interpretation from downstream recording.
- A Horizon 7.4AT comparison showed QZ speed approximately 1.609 times the console km/h value in the proprietary path, but correct speed in Force Using FTMS mode. Support's code/log review also identified separate FTMS symptoms: a request for flat incline could be skipped when incline telemetry was absent, and automatic incline requests could issue Start/Resume after Stop. For the units correction, see the [Horizon FAQ](../faq/treadmill-troubleshooting.md#my-horizon-74at-is-set-to-kmh-but-qz-shows-a-value-about-1609-times-higher-how-can-i-keep-peloton-automatic-speed-control-working). Do not use global speed gain to compensate for a protocol-specific unit error without checking the selected path. [PR #5051](https://github.com/cagnulein/qdomyos-zwift/pull/5051) is a candidate for these distinct issues, not confirmation of the hardware fix.
- In a Horizon 7.4AT proprietary-protocol beta follow-up, support reported correct incoming km/h and correctly calculated local target, but the driver still applied a miles conversion to the outgoing speed target. For example, a 3.5 km/h target became 2.2 at the console. The proposed correction in PR #5051 is bidirectional interpretation of the protocol unit option, preserving FTMS and other model behavior. Correct incline feedback was reported on that path; outgoing speed correction and the separate FTMS behavior still require hardware verification. Do not compensate with Speed Gain.
- A later Horizon 7.4AT proprietary-path test with Force Using FTMS off and the protocol miles option off confirmed correct displayed speed, local target changes and console readback in both directions. The owner also confirmed Zwift grade control; support reported matching distinct physical incline targets/readback and no further incline commands after Stop. This validates that tested configuration, not the separate FTMS path. Rapid consecutive tile taps could still repeat a target before its readback arrived; compare requested targets versus acknowledged values rather than changing the configured step. If incline calibration is nonzero, compare effective displayed grade with raw console target/readback in the same units. Support identified a potential skipped target when a raw target equaled the calibrated current display despite actual physical mismatch; the offset change and correction remained unverified.
- If particular decimal speed targets are reproducibly one display increment low while neighboring targets are correct, compare the requested QZ value, the encoded target in the physical command, the returned numeric telemetry and the console display, in that order. In a reviewed ProForm capture, an intended 10.2 km/h was encoded and returned as 10.19 km/h, while the console displayed 10.1 km/h; other decimal targets worked and the same discrepancy occurred with manual adjustments. This was consistent with truncation before integer scaling rather than a miles/kilometers conversion or a workout-parser error. A rounding candidate was prepared for both manual and programmed commands; corrected physical readback remained unverified. Use an existing capture or one safe unoccupied comparison, not a full workout.

## Treadmill incline is much steeper than the grade requested by Zwift

### Provide first

- Treadmill model, QZ build, and a low, safe numerical example: Zwift route grade, QZ incline tile, and physical console incline at the same moment.
- Screenshots of **both** Zwift Options > Zwift Inclination Gain/Offset and Treadmill Inclination Overrides > Inclination Override Gain/Offset.
- Whether manual incline changes from QZ agree with the physical treadmill console.

### If still unclear

- Test only a gentle grade at a comfortable speed, with nobody relying on automatic incline for safety. Restore override gain/offset to neutral values before isolating Zwift-specific scaling.
- Change one gain or offset at a time and record the three readings again; do not attempt to calibrate using a steep hill.
- Supply a short debug log covering one small grade transition, including the time and requested versus observed values.

### Why it matters

- The Zwift incline gain and the treadmill override gain are distinct controls. A screenshot showing one set cannot establish how the other is configured.
- Comparing route, QZ, and console values identifies whether amplification occurs in the incoming grade interpretation or in the treadmill command path.

## Treadmill speed is readable, but the selected driver cannot control it

### Provide first

- Exact treadmill model/revision, QZ platform/build, and **advertised Bluetooth name** (not just the marketing model name).
- Confirm whether QZ's speed tile follows changes made with the **physical console**, and whether QZ's own Speed +/- buttons can change the belt speed. Test QZ before opening Zwift, Runna, or another training app.
- Share screenshots of **Treadmill Options > FTMS Treadmill**, any selected model-specific treadmill profile, and an **nRF Connect** service list for the treadmill. In particular, note whether the standard Fitness Machine service **0x1826** is advertised.

### If still unclear

- If the service list confirms FTMS and the current model-specific driver only reads data, support can compare a short test using **FTMS Treadmill** set to the *exact advertised device name*. Save and **fully restart QZ** before comparing. Do not assume every FTMS-advertising treadmill accepts remote FTMS control.
- Conversely, if forcing FTMS makes a model-specific treadmill stop or behave differently, record that selection and compare a support-recommended model profile in a separate restart/test. Change **one profile at a time**.
- For each test, start the belt from the console at a **safe low speed**, note the console and QZ speed, try only one small QZ speed change, and record whether the belt responds or unexpectedly stops. If inconclusive, provide a fresh debug log with the profile used and the approximate action times.

### Why it matters

- The same treadmill can expose standard FTMS telemetry while QZ's automatic name-based detection chooses a manufacturer-specific driver with different control support. Bluetooth discovery and readable speed do not establish that the chosen driver implements speed commands.
- A confirmed test on an FTMS-advertising treadmill restored QZ speed control by selecting its exact name under **FTMS Treadmill** instead of the automatically chosen manufacturer driver. A separate model-specific treadmill case required clearing the forced FTMS selection and choosing a matching profile. These outcomes show why the **advertised services and active QZ profile must be collected together**, not why FTMS should be forced universally.
- Comparing one safe command across explicitly recorded profiles separates **driver selection** from a missing control-point response or an underlying treadmill fault. For protocol-level failures, continue with the [general treadmill control intake](#qz-reads-treadmill-metrics-but-some-commands-do-not-work).
- A 2019 Sole F80 with working speed, incline and distance readback did not physically change either actuator using the legacy Sole path or the explicitly selected FTMS profile. Support identified Bluetooth write callbacks in both paths and no confirming FTMS control-point response in the latter. The original Sole Fitness app could select a preset/duration and sync to the console but did not offer direct speed/incline buttons. Distinguish uploading a program before Start from changing a target during motion. The existence of program-profile commands in the reference app does not establish that the specific console accepts customized profiles or live changes. Do not modify firmware or assume a successful transport write implies a working motor command; use the [reference-app intake](third-party-apps.md#another-app-controls-the-machine-correctly-but-qz-cannot-reproduce-the-same-behavior).

## FTMS treadmill advertises incline control but rejects remote commands

### Provide first

- Exact treadmill and console model, firmware version if available, and the Bluetooth name shown in nRF Connect.
- Confirm whether speed and incline values **read correctly** in QZ or the receiving app, separately from whether either app can **change** the treadmill's incline.
- State whether any manufacturer-supported app can actually change incline remotely, or only read it. Include the exact app name and the action tested.
- If already captured, share the nRF Connect **Fitness Machine Service (0x1826)** characteristics, especially **Fitness Machine Control Point (0x2AD9)**, **Supported Inclination Range (0x2AD5)**, and the complete response to a **Request Control** attempt. Do not infer control support from the presence of these characteristics alone.

### If still unclear

- If the manufacturer app genuinely controls incline, capture its app version and a short, isolated comparison of one small incline adjustment with QZ closed; only then consider a manufacturer-app Bluetooth trace with support guidance.
- If an FTMS Request Control response was captured, report the exact response bytes and decoded status. For example, **0x80 0x00 0x05** indicates a Request Control response with **Control Not Permitted**; distinguish this from a transport/write failure or a missing response.
- Capture a short QZ debug log with one safe, low-incline control attempt only when the command response or active driver remains unclear. Keep the safety key available; do not repeatedly force incline changes after an explicit rejection.

### Why it matters

- Advertising the FTMS control point and an inclination range does **not** guarantee that firmware grants external control. Successful telemetry can coexist with rejected commands.
- An explicit **Control Not Permitted** response narrows the issue to device-side permission or initialization rather than a missing incline range or an unrelated receiving-app pairing problem.
- A demonstrated manufacturer-app control path is stronger evidence for investigating a proprietary initialization sequence than a manufacturer's general claim of app connectivity. Without such evidence, do not assume a hidden unlock exists.
- An i.Boxster Plus G6427iFD/02 log review reported successful FTMS Request Control, explicit rejection of Start and Set Target Speed, and zero speed throughout the session. Auto-pause followed the lack of motion; it was not evidence that auto-pause blocked the commands. A separate proprietary service was discovered, but no working command exchange was captured. Do not apply a different BH console revision's control profile on that basis. Obtain manufacturer confirmation of supported remote control for the exact revision before further motor-control tests; verify workout retrieval independently.
- A cardiostrong TX80 capture reviewed by support reportedly showed Request Control and Start/Resume reissued before each adjustment, with the speed command arriving before the preceding response. Speed/incline transport writes completed but corresponding control-point indications were absent and physical readback did not change. Collect actual FTMS Feature and Supported Speed/Inclination Range values, not just characteristic presence; compare sequencing and status indications with a known-working reference app if available. The next hardware comparisons separated a missing indication from explicit rejection: the first serialized candidate timed out waiting for the Request Control result and suspended targets before any speed command was transmitted. A later candidate waited for indication subscription and reset/discarded pending requests on reconnect; the subsequent log review reported successful Request Control followed by explicit Control Not Permitted on Set Target Speed, with unchanged physical speed. The scanner read advertised target speed and incline support, speed range 0.5–20 km/h in 0.1 km/h steps, and incline range 0–12% in 1% steps. Earlier half-percent incline targets were outside those increments; the later rejected speed targets were in range. Distinguish the three outcomes: transport write acknowledgment alone, an ungranted or timed-out control procedure (no target sent), and a matching target rejection after a control grant. Stop additional motor-control tests after rejection; ask the manufacturer whether console-started workouts permit remote speed changes or require another documented mode or sequence. The restriction's cause and a working remote-control path remain unverified. Missing indications alone are not firmware rejection, and the earlier writes occurred despite a trial-license message.

## FTMS command succeeds but only speed or incline responds physically

### Provide first

- Exact treadmill model, **advertised Bluetooth name**, QZ version, and whether other nearby FTMS machines are powered on.
- Confirm that speed, incline, and distance **read correctly in QZ** before testing controls. Report **start, speed, and incline separately**: for each, did QZ issue a command, did the treadmill beep or acknowledge it, and did the belt or deck actually move?
- Screenshot the selected **FTMS Treadmill** value and **Advanced Settings > Manual Device**. Record whether the intended treadmill or a different nearby fitness device connects at startup.
- Provide one safe, low-speed test of speed and one small incline adjustment from QZ alone, noting which works in the **same connection**, before involving Runna, Zwift, or Kinomap.

### If still unclear

- With other fitness devices powered off, compare **separate QZ restarts** using the explicitly selected FTMS treadmill profile and the supported model-specific profile (if available). Record which profile handles speed versus incline; do not assume they provide identical control capabilities.
- If nRF Connect data is already available, include the advertised **Fitness Machine Service (0x1826)**, **Control Point (0x2AD9)** and supported speed/incline ranges. A control-point success indication such as **80 02 01** or **80 03 01** should be recorded alongside the **actual physical response**, not treated as proof of movement.
- If the difference persists, provide **two short, separately labeled QZ debug logs** with the active profile, connection target, and approximate time of each safe command. Request a manufacturer-app Bluetooth trace only if these comparisons cannot identify the command path.
- If live telemetry and incline work through iConsole but the belt stops unexpectedly, establish whether the machine actually stopped, whether the console displayed Stop or an error, and whether QZ issued Stop or still received replies afterward. Compare a separate QZ-only FTMS connection with the matching Manual Device and FTMS selectors, if supported. Keep the belt unoccupied, preserve physical Stop and safety-key operation, and discontinue tests if stopping is unpredictable.

### Why it matters

- Some treadmills advertise standard FTMS alongside a manufacturer-specific control path. Reading metrics and receiving a successful FTMS response do not establish that **both** physical actuators can be controlled through the same selected protocol.
- Recording speed and incline independently, along with the selected profile, distinguishes **driver/protocol selection** from command rejection, an unexpected physical response, and a third-party app pairing issue.
- Nearby fitness machines can be discovered instead of the intended treadmill; the actual connected Bluetooth name must be confirmed before interpreting control results. See [connection and discovery](connection-and-discovery.md) for device selection intake.
- In a JTX Sprint-9 Pro report, choosing the matching iConsole advertisement in Manual Device restored live tiles and physically working incline. The belt then stopped without user intervention; according to the support log analysis, the treadmill continued replying and QZ had not sent Stop. The current iConsole path does not implement speed control. A command/keep-alive issue is a hypothesis; speed control via the separate FTMS path and stable operation remained unverified.
- A follow-up JTX Sprint-9 Pro test selecting the FTMS profile produced a QZ connection and tiles but zero telemetry during physical belt movement. The owner then confirmed that Zwift on iPhone, connected directly to the treadmill, displayed correct live speed. This establishes that at least one app could read speed, not that FTMS speed commands or automatic incline work. Compare the connected services, subscriptions and incoming speed notifications on the reference path against QZ before changing control scaling.
- A subsequent iOS TestFlight service-discovery experiment restored FTMS operation in the JTX Sprint-9 Pro report, according to the owner's test; neither incline nor speed control from QZ worked through that FTMS path. The earlier proprietary iConsole incline result therefore remains a separate control-path test, not a feature of the restored FTMS connection. A subsequent owner test confirmed that iConsole+ interval mode could physically adjust both speed and incline. An action-labeled reference-app capture to be shared privately was requested to compare the proprietary command path; its capture and QZ control result remained pending. The spontaneous stop on the proprietary path is still unresolved.
- In a Heubozen Lynx Kast (RUN BT family) report, a short initial log included telemetry but not the speed-button actions. A further beta test with the actions captured confirmed physically working incline but unchanged belt speed; support reported that speed commands were being sent. Before changing speed gain or concluding that firmware blocks speed control, identify the manufacturer-recommended app and test direct control with QZ closed, using the same safe, unoccupied-belt procedure. The native-app result and root cause remain unverified.

## Physical treadmill Pause/Resume works, but the first Start does not begin QZ recording

### Provide first

- Exact treadmill and console model, advertised Bluetooth name, QZ platform and installed build. Say whether **Pause on Start (Treadmill)** is enabled, and whether QZ begins recording immediately on app launch.
- Describe the physical controls available (one combined Start/Pause button versus separate Start, Pause, and Stop), preferably with a console photo. Explain whether Stop ends the workout or merely pauses the belt.
- With QZ open and initially paused, report the **QZ timer/state and treadmill speed** at each step of one short sequence: first physical Start, physical Pause, physical Resume, then physical Stop. State whether the first Start fails while Resume works, and whether the belt moves even though QZ remains paused.

### If still unclear

- Enable QZ Debug Log and repeat the same sequence at a safe walking speed. Note approximate timestamps and **which physical button** was pressed at each step; stop QZ to finalize the log. Request the `debug-*.log` file, not the exported `.fit` workout.
- Compare the FTMS Fitness Machine Status (`0x2ADA`) notifications with speed telemetry and QZ's session state. In particular, distinguish an initial belt-speed transition without an explicit Start/Resume event from a later FTMS Start/Resume (`0x04`), Pause (`0x02 0x02`), or Stop (`0x02 0x01`). Do not infer a Start event solely from a speed change.
- If the failure is intermittent, repeat after a full QZ restart with the same **Pause on Start** value, and record whether QZ is foregrounded or backgrounded. If a test build is involved, provide its exact build number and a fresh log.
- Check whether physical Stop **saves the workout and displays the completion screen** separately. A saved workout with no completion screen is a different failure from a missing Stop notification.

### Why it matters

- The first physical Start can produce different notifications from a subsequent Resume, even when the same console button is used. A verified treadmill case showed successful Pause/Resume while the initial Start was absent from the status stream; the button sequence and matching log identified that distinction.
- QZ's current Run BT treadmill handler interprets FTMS status notifications and has a limited initial-speed fallback. Evidence of the first speed transition and the exact QZ state is needed before treating missing recording as a Bluetooth connection or generic session-reset issue.
- **Pause on Start** affects the initial QZ recording state; it must be recorded before interpreting whether automatic Start failed. See also [workout session versus step-count reset](workout-recording.md#step-count-continues-after-stop-and-an-apparent-new-workout).
- In a Horizon 7.4AT follow-up with the external app closed, physical Start after both initial connection and QZ Stop did not start QZ recording; a subsequent QZ Start was necessary and elapsed time appeared to restart from zero. Capture the physical Start status/telemetry and the session transition separately from automatic incline requests. In particular, do not treat a later automatic grade request as permission to restart a stopped belt; manual Start, physical Start recognition and automatic target handling need separate validation. The owner reported this sequence before testing the candidate PR #5051.

## QZ pauses or ends a session, but the treadmill belt keeps moving

### Provide first

- Exact treadmill model/revision, advertised Bluetooth name, QZ build/platform and selected driver if known.
- Report whether QZ Start works and whether the **physical** Stop/safety key works. Do not rely on QZ to stop the treadmill.
- Identify which actions fail separately: QZ Stop, QZ Pause, Resume after Pause, and automatic completion of a short structured workout. For each, distinguish QZ's timer/session state, the treadmill's own display, audible feedback and actual belt motion.

- For automatic program completion specifically, record the value of the **stop the treadmill at the end of the program** option in Training Program Options separately from the final row's speed target. See the [training-program FAQ](../faq/training-programs.md#why-does-my-treadmill-not-stop-automatically-when-a-qz-interval-program-finishes).
- If the belt stops on physical Pause/Stop but then starts moving by itself, treat this as a separate safety-critical symptom. Use the physical Stop/safety key, close QZ and the receiving app and leave automatic control disabled until resolved. Prefer the existing failing log; do not ask for a deliberate occupied-belt reproduction.

### If still unclear

- Only if the physical stop and safety key are available, perform short controlled tests with **nobody on the belt**, at the lowest available speed, staying beside the physical stop. Stop physically immediately if the belt does not respond as expected; do not continue testing if it is unsafe.
- Record separate observations for Start → Stop, Start → Pause, Resume → Stop, and the end of a short workout. Note whether session totals (distance, calories, elapsed time) are preserved across Pause/Resume as intended.
- When support requests protocol evidence, supply a complete QZ debug log and a separate capture of the working manufacturer app covering connection, start, pause/resume and stop, with approximate action times. See [reference-app capture intake](third-party-apps.md#another-app-controls-the-machine-correctly-but-qz-cannot-reproduce-the-same-behavior). Do not test guessed control bytes; send captures privately.
- When local QZ Stop works but an external app's Stop or Pause → Finish does not, distinguish the receiving app's action from the virtual acknowledgment, QZ session state and physical Stop. Inspect whether a physical driver Stop/Pause request was forwarded at all. A candidate forwarding fix should be tested separately for direct Stop and Pause → Finish, preserving the existing initialization and using an unoccupied belt with physical Stop available.

### Why it matters

- QZ session state, device feedback, motor response and accumulated workout data are distinct. A successful command write or periodic status request is not proof of a physical stop.
- A reviewed FitShow case was diagnosed by comparing complete native-app and QZ traces rather than isolated command bytes; all four scenarios were subsequently confirmed with a test build. Recording the actual belt response and preserved totals was essential to checking the fix.
- A follow-up XML workout test explicitly confirmed physical stopping after enabling the program-end stop option. This is distinct from merely setting a zero-speed row, and does not establish that manual Pause/Stop works on every machine.
- In a Vitalwalk Apollo 11 Max (TM11GY) report, FTMS Pause was acknowledged and the QZ timer paused, but nonzero speed persisted for about 17 seconds and the owner confirmed the belt really kept moving. The original remote paused the belt, and QZ Start restarted it. A follow-up test of the model-specific alternative confirmed that the belt decelerated to zero after Pause while QZ used the alternate Stop request, and Start restarted the belt. The same test revealed that a structured workout resumed at the machine's initial speed rather than the active row's target. The candidate speed-replay correction still required hardware validation; also verify preserved session totals independently.
- In a Recoil/Runna case, the owner subsequently confirmed that the Stop feature worked with the Android test build. The shared virtual Stop/Pause forwarding correction is merged ([PR #6421](https://github.com/cagnulein/qdomyos-zwift/pull/6421)); the installed test build and current master/nightly are separate validation targets. The report did not explicitly distinguish direct Finish from Pause → Finish, and the follow-up nightly test of the latter remained pending. Do not equate an accepted virtual command with a completed physical stop or generalize the result to all treadmill drivers.
- In a Domyos RUN 500 iOS/Zwift report, the treadmill physically paused and reported zero speed, then restarted after a new automatic grade request. Support's trace review identified a new Zwift grade dispatched after Pause, followed by a Start/Resume preamble before the incline command; this happened twice. [PR #6531](https://github.com/cagnulein/qdomyos-zwift/pull/6531) proposes guarding automatic grade dispatch while paused or at zero speed and clearing a queued pre-pause target. A later beta user confirmed the belt now stopped when the physical Stop button was pressed; this does not establish correct behavior for every Stop/Pause/Resume sequence. Distinguish automatic requests from a deliberate new manual action; do not try grade-gain changes or repeat the unexpected restart before the safety issue is resolved. Any subsequent authorized validation must use a clear unoccupied belt, accessible physical Stop and a controlled explicit Resume.
- In the RUN 500 follow-up, support reported normal automatic incline before physical Pause and no automatic incline writes during Pause. On explicit physical Resume, QZ received a Start/Resume status and nonzero speed, but its workout state remained paused while new Zwift grade requests continued arriving. This isolates a session-state synchronization problem from missing incoming grade or a deliberately disabled incline setting. The next revision of PR #6531 must preserve Stop protection while accepting only a legitimate physical Resume; restored automatic incline after Resume has not been hardware-confirmed. Do not remove the pause guard or downgrade to reproduce unexpected movement.
- A NordicTrack T6.5S (NTL17915.24) technical report described working Start, speed and incline in the v81 profile but continued physical motion after QZ Stop, with the transport accepting a zero-speed write and fresh telemetry remaining nonzero until physical Stop. The v81 Miles profile was also reported affected. Do not treat a zero virtual speed or a successful write as a physical stop. The dedicated Stop/Pause workout-mode path in the generic experimental profile is a candidate, not confirmed for this revision. A separate T6.5S v81 owner initially reported readback without speed control using the generic profile and later confirmed that a newer candidate could control the treadmill; that report did not separately verify physical Stop or longer-session cooldown. Do not generalize this result to another console revision. Use existing evidence, physical Stop/safety key and disable automatic control; only a safe unoccupied low-speed validation of a candidate build should test Stop, Pause and explicit Start separately.
- For Kinomap session-end behavior, distinguish an external Stop request and its virtual acknowledgment from local QZ Stop, Pause and the physical belt state. A subsequent change was proposed to forward external Stop only with **Stop Treadmill at the End** enabled, allowing users who finish a video to continue their local workout when disabled. The earlier confirmed Power 545i result predates this conditional behavior; verify the installed revision, setting and end-of-session versus manual Stop separately. The candidate must not affect local/manual or physical Stop. Until verified, never rely on an external session-end command to stop the belt; use the physical Stop/safety key.

## Speed updates only when a treadmill console button is pressed, then returns to zero

### Provide first

- Exact machine and console model, QZ build/platform and active driver; report whether virtual device options are enabled.
- Compare the physical belt movement, console speed, QZ speed and recording timer immediately after a small console speed change, after holding the same speed, and after physical Stop.
- If the console display blanks or changes when QZ connects, state whether that happens at connection or only at workout Start, whether physical controls remain functional, and whether closing QZ restores the display. Compare with the official app alone if it is already available, without connecting both apps simultaneously. Stop using the machine if its physical safety controls do not respond normally.

### If still unclear

- Capture a short QZ-only log with the treadmill unoccupied, using normal console controls at the lowest safe speed, with physical Stop and safety key accessible. Record the times of two small speed changes, the steady period and Stop; stop physically if behavior is unexpected.
- Compare event-triggered speed notifications with subsequent periodic status notifications and the session state. Determine whether the later zero is received from the machine or introduced in QZ before altering speed gains.
- For a model-specific parsing correction, repeat the same test and confirm that steady nonzero speed is retained during belt movement and that a real Stop still produces zero.
- For a Pafers adapter with a possible minimum-speed ambiguity, check existing captures of genuinely stopped and low-speed moving states for a separate state indicator. Never use a zero in QZ alone as proof that the belt is stationary; do not start a programmed workout until the display ambiguity and availability of physical controls are resolved.

### Why it matters

- Correct speed immediately after a console adjustment does not establish correct handling of later status packets. A frozen display, a zero-speed overwrite and a real belt stop are different observations.
- A reviewed Echelon Stride 40 Sport log showed valid speed updates at console changes followed by zero in regular status messages; the rider also reported a console-display change. A follow-up hardware test confirmed that the corrected build retained speed during movement and reported zero at physical Stop. The entire console display also blanked when the official Echelon app connected, while the physical buttons remained functional. For that model and setup, the display behavior was not specific to QZ; do not assume the same behavior is normal on other consoles.
- On a BH ZX20 Dual with a Pafers DualKit Smart, the owner confirmed that FitConsole showed 1.0 km/h while the belt was actually moving and physical controls remained usable in that app. The current QZ Pafers driver maps decoded 1.0 km/h to zero, so that value alone cannot distinguish the states if the adapter reports it for both. Follow-up FitConsole tests confirmed that its own Start enables the physical console controls; speed and incline are adjusted on the console, not remotely from FitConsole. A stationary connection-only QZ test did not enable the console Start button, and remote speed/incline control in QZ remained unverified. See [the startup investigation below](#the-treadmill-moves-when-qz-connects-before-start-is-pressed). The ability of the driver to send commands is not hardware confirmation.

## Incline increases with distance on a manually inclined treadmill

### Provide first

- Exact model and profile, QZ build, whether the deck has a motorized incline or only a manual adjustment, and whether the physical deck moves when the QZ incline value changes.
- Compare the QZ incline and distance at the beginning and end of a short steady walk with the same physical deck position; report whether speed remains plausible.

### If still unclear

- Provide a short debug log from startup through steady motion. Compare the model's actual reported fields with the decoded incline and distance; do not recalibrate a gain to compensate for a counter mistaken for incline.
- For a supported manual-incline test build, record the entered incline before and after a short session and the unchanged physical deck position. Verify recorded elevation separately. Adjust the physical deck only while the treadmill is safely stopped, following its manual.

### Why it matters

- A reviewed ProForm 105 CST case identified a distance-like value decoded as incline. The owner confirmed the deck is manually adjusted and a TestFlight build held the manually entered incline while still displaying speed. That confirms the tested recording input, not motorized control or automatic measurement of the actual deck angle.

## The treadmill moves when QZ connects before Start is pressed

### Provide first

- If the belt or incline moves unexpectedly, stop the machine using its physical safety controls, remove the safety key where supported, and discontinue moving-belt tests. Do not run a programmed workout until the startup behavior has been investigated and safe operation verified.
- Report the exact treadmill and adapter model, QZ build and all enabled model-specific/FTMS options. State whether QZ offered to resume a prior workout and whether that was accepted, whether the Start tile was flashing, and whether the physical movement began before any Start action.
- Supply any existing complete debug log of the incident, with approximate observation times. Distinguish an app session-start event from an actual motor start, and a displayed zero speed from a physically stationary belt.
- If QZ opens paused normally but the belt starts when a GPX file is selected, record that route-loading trigger separately from connection-time movement. Capture whether Pause on Start is enabled, whether the app was paused/stopped or already running before selecting the route, and whether Start was explicitly pressed. Use existing evidence rather than repeating an unexpected moving-belt incident.

### If still unclear

- With the safety key removed and the treadmill unable to run according to its normal manufacturer safety procedure, compare connection-only logs with one supported profile change at a time. Do not press Start or resume a workout. If the machine cannot be secured in this state, do not perform the comparison. Record all active handlers, initialization, subscriptions, outgoing requests and normal app shutdown.
- Where support needs a reference, request a separate stationary connection-only trace from the manufacturer's app with QZ closed and the same safety precautions. Preserve the order of relevant initialization traffic and share privately. Do not guess or replay individual control packets; a comparison can expose differences without proving which request causes movement.
- Distinguish a UI/session Start event from an explicitly requested motor Start, a BLE write completion, an incoming response and actual motion. Check whether periodic notifications were received even if the initialization log labels an entry as a timeout. Compare the selected profile and complete startup sequence; a proprietary reference app may grant console control only after its own explicit Start. Do not infer remote speed/incline support from displayed telemetry or physical console adjustments.

### Why it matters

- In a BH ZX20 Dual/Pafers report, the owner observed belt movement before pressing Start and stopped it with the safety key. A subsequent stationary capture showed two handlers with the adapter selected under FTMS Treadmill; clearing the conflicting selectors isolated the dedicated Pafers handler. This did not establish safe startup. Changing the BH IBoxster Plus profile altered multiple initialization requests, and an existing incident log included an app-start event but no synchronized observation identifying the actual belt-start moment.
- Following a stationary FitConsole trace, an experimental iOS Pafers initialization build connected with the safety key removed, Pafers Treadmill enabled and BH IBoxster Plus disabled. A subsequent build with the dedicated ZX20 connection-only profile also received periodic zero-speed/incline telemetry; the support comparison found matching stationary reference-app initialization writes and replies. Timeout text did not establish that replies were absent. An automatic UI pause-state event was not the usual motor Start request in that reviewed capture. These observations establish stationary connectivity, not safe startup.
- A follow-up reported that the physical Start button worked with both apps closed, but not after connecting either the QZ connection-only profile or FitConsole without starting a session. FitConsole's own explicit Start subsequently enabled physical speed and incline adjustment with the belt unoccupied; the owner confirmed that FitConsole has no remote speed/incline controls on this model. The trace therefore supports investigation of startup and telemetry, not a proven remote actuator command sequence. The guarded explicit-Start and independent-control changes in [PR #6422](https://github.com/cagnulein/qdomyos-zwift/pull/6422) are experimental. A subsequent iOS TestFlight build 1836 test with nobody on the belt reported no unintended start on connection or safety-key insertion, working QZ Start and Stop, a manual whole-km/h speed increase, and QZ incline control while running (not while stopped). These are positive device observations for that tested build, not general safety validation or proof that arbitrary speeds, fractional inclines or reconnection are safe. Keep the prior incident and the minimum-speed ambiguity open. See [structured workout diagnostics](training-programs.md#a-structured-treadmill-workout-changes-speed-and-incline-but-a-target-is-skipped-or-delayed) for the later mixed automatic-control results.
- A Domyos T900C Android owner confirmed that Pause on Start prevented motion at app launch but opening GPX started the belt before an explicit Start. A candidate change separates route loading while paused/stopped from playback while already running; the intended behavior is to load without starting until an explicit Start. Physical validation of the correction is pending. Review the existing incident and stationary session-state transitions first; do not ask the owner to repeat the unintended start with the belt enabled.

## QZ Pause preserves local totals, but treadmill resumes at minimum speed or resets its console

### Provide first

- Exact treadmill model, driver and QZ build. Identify which controls actually exist on the console (some have physical Start but no Pause button), and whether the sequence uses QZ or console Pause and QZ or console Resume.
- Record speed before Pause, zero-speed state, speed after Resume, local QZ elapsed time/distance and the console's own elapsed time/distance. Distinguish the console clearing its display from loss of the QZ recording.
- Report whether the manufacturer app has the same behavior in the same sequence and whether Direct Distance is enabled when QZ distance is wrong. Physical Stop and safety key must be available; do not rely on remote Stop if motor response is uncertain.

### If still unclear

- Use existing captures first. Compare QZ Pause followed by QZ Resume versus QZ Pause followed by physical Start; test only relevant controls, on an unoccupied belt at a low safe speed, and stop physically if motion is unexpected.
- Inspect the last fresh pre-pause speed, status notifications, new positive belt telemetry after Resume, any outgoing Start or speed request, and the actual restored speed, in order. A recovery test must distinguish replaying a previous target from sending another motor Start or applying speed calibration again. Check cancellation on Stop, disconnect or a newer user/workout target before treating a recovery candidate as complete.
- On a FitShow FS device, first establish whether the console advertises and enters a genuine Pause state (including status notifications), or whether QZ falls back to Stop. Compare console incline as well as elapsed time before Pause, during Pause and after each Resume path. Keep a working Pause implementation unchanged while isolating the speed-restoration state; preserving session totals does not require automatically starting a stopped belt.
- For intermittent restoration after a speed or incline adjustment, include the last moving-speed notification **after the Pause tap**, the confirmed Pause, the explicit Resume source and subsequent running-state telemetry. A packet in flight while Pause is being processed is not a newer user target. First confirm the installed Build identifier (see [test-build verification](test-builds.md)) before retesting or altering a candidate.

### Why it matters

- In an FS-family treadmill report, both QZ and FitShow preserved their app totals but the console reset its elapsed time when resuming from the app. The owner clarified that the treadmill had no separate physical Pause button. In FitShow, app Pause followed by physical Start preserved both totals and restored the pre-pause speed; support's QZ log review identified app Pause followed by physical Resume at the machine's minimum speed instead.
- Follow-up Orion Sprint C4 (FS-family) tests of [PR #6394](https://github.com/cagnulein/qdomyos-zwift/pull/6394) separated these outcomes. An intermediate build preserved physical incline during speed changes and restored speed on either Resume path, but the console reset on Pause and incline returned to zero on Resume. The subsequent FitShow v1.1 Pause/Resume build preserved elapsed time and incline on both the console and QZ, using either QZ Resume or physical Start, according to the owner. It still resumed at the machine's minimum speed. Genuine Pause and independent speed/incline control were confirmed on that revision. A later build restored speed on QZ Resume but not reliably on physical Start. Support found that one more running-speed notification could arrive just after the Pause tap and discard the saved speed. The apparent failure of the next correction was traced to an older installed build with the same version label. After installing the corrected APK, the owner confirmed speed, incline and elapsed time stayed in sync on both Resume paths. [PR #6541](https://github.com/cagnulein/qdomyos-zwift/pull/6541) extracts the FS-specific change from #6394 and is merged; the extracted revision itself was not tested on the treadmill. Do not infer TM11GY/Horizon or route-workout validation from the FS hardware result.
