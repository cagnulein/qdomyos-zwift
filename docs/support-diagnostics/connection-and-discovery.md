# Connection and device discovery

## QZ does not find or connect to the fitness machine

### Provide first

- The exact machine make and model.
- For a **BLE** machine, a screenshot from **nRF Connect** showing its advertised Bluetooth name. For older **Bluetooth Classic** equipment, state the module/model and whether the device appears in Android's Bluetooth device list instead: nRF Connect's BLE scan does not establish Classic discoverability.
- Confirm whether the machine is already powered on or awake and actively advertising over Bluetooth **before QZ is opened**. For intermittent cases, report whether the expected Bluetooth name is visible in nRF Connect immediately before launching QZ.
- The phone/tablet/computer running QZ and its operating system.
- Whether the manufacturer's app or another fitness app is currently open or connected to the machine.
- What QZ shows while searching: the expected device name, another device, or continuous scanning without a stable connection.

### If still unclear

- A screenshot of the relevant QZ device/settings page.
- Close the manufacturer's app and any other app that may be connected to the machine, restart QZ, and report whether discovery changes.
- Reproduce once with a controlled startup order: completely close QZ, power on or wake the machine first, wait until its Bluetooth name is visible in a scan, then open QZ. Report whether the machine's Bluetooth name appears in QZ.
- Enable QZ Debug Log, reproduce the connection attempt, stop the session, and provide the generated log.
- For a legacy BH/Pafers DualKit bike on Android, record the compatibility and wattage selections described in the [BH DualKit FAQ](../faq/device-compatibility.md#my-bh-spada-dual-with-a-dual-kit-bluetooth-module-is-not-found-by-qz-what-should-i-enable). Distinguish elapsed time to device discovery, service discovery/connection and first changing metric. Compare a QZ-only restart with optional virtual advertising disabled if the physical connection is intermittent; do not assume all detected modules use the same Bluetooth transport.
- When a reference-app Bluetooth capture is needed, request only the relevant HCI snoop trace and action timing rather than the complete Android bug report. Explain how to remove unrelated device identifiers and private data; if the user declines, work with the evidence already supplied. A full system report is not required for initial protocol triage.

### Why it matters

- The commercial model name alone is often insufficient to identify the Bluetooth protocol; the advertised device name helps map the hardware to QZ's supported device handlers.
- QZ cannot establish a Bluetooth connection to a machine that is not advertising at discovery time. Confirming advertising immediately before launch separates a machine wake/advertising problem from a QZ protocol, permission, or connection problem.
- Many fitness machines allow only one active Bluetooth client. Knowing which apps are open distinguishes QZ discovery problems from a connection already occupied by another app.
- Platform and OS information helps separate device/protocol problems from platform-specific Bluetooth behavior.
- A debug log is most useful after the basic topology and advertised device identity are known, so it should not be the first request in a simple discovery case.
- A BH Artic Dual owner confirmed working speed, cadence and watts after enabling the two BH SPADA settings, but reported some very slow connections and some connected sessions without metrics. Support's analysis reported quick discovery followed by approximately two and a half minutes of service discovery in one successful session. The virtual-advertising comparison remained pending; finding the device quickly did not establish that the service was ready.
- An Adidas C-1 Android report described a repeated first-run wizard and a device selection that did not persist despite confirmation. A newer Play Store beta restored connection and live cadence, power and resistance, followed by a working MyWhoosh connection. Check the installed build and persisted selection after restart before repeatedly clearing app data. This does not isolate which beta change resolved the symptom or establish that all displayed speed and incline values match the receiving app.
- On a Yesoul G1M setup using two phones and a wired screen-casting connection, the display's activation prompts initially required the manufacturer's app. The owner confirmed casting continued after disconnecting that app while leaving the cable connected. If opening a manufacturer display app disrupts QZ metrics, distinguish display activation, wired screen mirroring and the app's separate direct bike BLE connection. Verify simultaneous live QZ metrics and display operation after releasing the manufacturer's BLE connection; do not assume every cast-capable revision works without activation or membership.
- In an older Fitbike Ride 5 iPlus report, Kinomap connected, the machine appeared in OS Bluetooth settings after pairing, but nRF Connect could not find its BLE advertisement even after nearby watches were disabled and Kinomap closed. Do not force a similarly named FTMS device or a different model's profile. An OS pairing entry is not evidence of BLE fitness services; compare the exact Kinomap connection type and OS device entry, then request a short action-labeled Android reference-app HCI capture if needed. Bluetooth Classic is a plausible explanation, not established until the transport is identified.
- A NOHrD bike appeared as Found without workout tiles. The independent scanner showed the Fitness Machine Service; the owner then confirmed live metrics after selecting the actual device in FTMS Bike and restarting with the scanner closed. This distinguishes discovery from choosing a usable machine handler; verify native power/cadence before pairing another app. A separate Garmin upload failure after local telemetry recovered is not evidence that the bike connection was still broken.

## The machine is not visible in QZ on iPhone or iPad

### Provide first

- The exact machine make and model.
- A screenshot from **nRF Connect on the same iPhone or iPad** showing whether the machine appears in the scan and, if it does, its advertised name.
- Confirm whether the machine is visible to its original manufacturer application or only through the operating system Bluetooth settings.
- State whether an Android device is available for a comparison scan.

### If still unclear

- Repeat the scan with the machine awake and disconnected from other applications.
- If the machine is absent from the iOS nRF Connect scan, compare with nRF Connect on Android before collecting a QZ debug log.
- If Android sees the machine, provide its advertised name and the Android version/device used for the scan.

### Why it matters

- QZ relies on Bluetooth interfaces exposed to applications. A machine that never appears in an iOS BLE scanner may use a legacy Bluetooth path that third-party iOS applications cannot access.
- Comparing the same machine on iOS and Android separates a QZ discovery problem from a platform/protocol limitation before spending time on QZ settings or logs.
- The advertised name from Android can still help identify the protocol and the appropriate QZ device handler.

## Machine connects but QZ metrics remain zero

### Provide first

- Exact machine model, Bluetooth name, and firmware revision if available.
- QZ version and screenshots of relevant machine-specific and generic FTMS settings.
- Screenshot **Advanced Settings > Manual Device** with its exact selected device or connection mode; confirm it matches the actual machine rather than an unrelated Wi-Fi or other protocol option.
- On Android **and iOS**, whether **Garmin Options > ANT Bike Garmin** is enabled, particularly when a supported Bluetooth bike is detected but power and cadence remain zero. Distinguish this setting from a Garmin Connect account linked for completed-workout uploads or a Garmin watch used only as a heart-rate source.
- Identify which QZ metrics update during a short workout. If speed, cadence and watts stay at zero, separately report whether physical resistance responds to QZ's manual controls and whether the workout clock or loaded GPX route advances.

### If still unclear

- Capture a short QZ debug log after restarting QZ.
- Identify which device handler QZ selected for the machine.
- If the physical bike still responds to manual resistance but supplies zero motion metrics, repeat a brief QZ-only test without a GPX route. If the symptom persists, close QZ on all hosts and compare a manufacturer-app free ride, checking speed/cadence/power on the same machine. Record the result before proposing a sensor replacement or another route test.
- Compare only one setting change at a time, restarting between tests. If Manual Device is set to an unrelated connection mode, select the matching machine, restart QZ, and check live metrics before opening another training app.
- If ANT Bike Garmin is enabled, run a short QZ-only pedaling test with that option disabled and QZ restarted, keeping the selected bike and other settings unchanged. Report whether live power and cadence appear. See the [bike troubleshooting FAQ](../faq/bike-troubleshooting.md) for the known configuration check.

- For a previously working Echelon bike, record whether a specific device has been manually forced under **Bike Options > FTMS Bike**. If the intended connection uses the dedicated Echelon handler, compare a QZ-only restart with that conflicting selection cleared (Disabled); record resistance and live metrics separately. Do not clear the selector indiscriminately for genuine FTMS bikes.

### Why it matters

- A successful Bluetooth connection does not guarantee that the correct protocol handler was selected. A reviewed bike case supplied zero motion metrics on two phones even after power-cycling, while manual resistance still worked. A stalled GPX route was therefore not sufficient evidence of a route-parser fault; a follow-up reproduced the missing telemetry in the official app as well. That comparison narrowed the issue toward the machine/shared telemetry path, without identifying a failed component; the rider contacted the manufacturer.
- In a confirmed case, selecting an unrelated Wi-Fi mode under Manual Device prevented bike metrics; choosing the matching bike mode restored the data. Recording the exact selected value is more useful than knowing only that a manual device was configured.
- Conflicting model-specific and generic settings can route a device to an unsuitable parser.
- Confirmed Bluetooth bike cases on both Android and iOS recovered their metrics after disabling ANT Bike Garmin. Collecting that option value helps distinguish an unintended device-selection path from a missing Bluetooth advertisement; linking Garmin Connect alone does not mean that ANT Bike Garmin is needed.
- In an Echelon iOS support case, the user explicitly confirmed that clearing the forced FTMS Bike selection and restarting restored both resistance and metrics. The symptom alone did not establish a hardware or Bluetooth failure.
- In a reviewed Echelon Sport Android case, the manufacturer app showed metrics but QZ still received none after clearing a forced FTMS selection and disabling conflicting sensor options. Updating to a newer QZ store beta restored live data. Preserve the exact build and QZ-only result when the physical machine works in its own app; the report did not isolate which beta change restored telemetry.
- In a Kettler Racer S Android report, the support log review found that communication began but a console identification response never arrived and QZ closed the connection after waiting. Record the last completed initialization step and any timeout, distinguishing a connected console with no telemetry from failed discovery. A candidate retry/continue-initialization change was supplied; live cadence, power and speed after it remain unverified. Identify the actual BLE or legacy Bluetooth Classic handler before generalizing this handshake to another Racer S revision.
- An iOS Echelon Stride 4S report described a brief connection followed by intermittent metrics in a 2.22 beta, while 2.21.6 worked on the same treadmill. The user supplied comparison logs and a candidate correction was prepared. Record the last working and first failing exact builds, host/OS, active profile, advertised name and whether the same host/settings were used; distinguish an initialization regression from a global radio or firmware fault. The correction's hardware result was pending.
- On an older 2016 Sole F80, changing **Inclination (experimental)** selected the legacy Sole communication handler, but the subsequent test reportedly timed out repeatedly before GATT service discovery; the earlier handler had reached proprietary services without decoding usable metrics. Those tests failed at different stages. Before changing the decoder or collecting another moving-belt log, compare a read-only nRF Connect connection with the machine idle, QZ and competing apps closed, and record whether service discovery succeeds. A legacy Sole Fitness app (distinct from Sole+) can provide a reference if available; compatibility of that app with this exact console and recovery in QZ remain unverified.
- The older 2016 Sole F80 owner subsequently confirmed that nRF Connect could connect and discover services, while an older original Sole Fitness Android app found the treadmill but failed to connect. This establishes access via the scanner, not usable QZ telemetry or remote control. Compare the QZ service-discovery and subscription steps with the scanner; a legacy app's compatibility with the current Android OS remains uncertain.
- For a Flow Fitness UB5i or similar iConsole bike that opens treadmill speed/incline tiles instead of bike tiles, check the selected handler before troubleshooting MyWhoosh. Compare **Toorx/iConsole Bike** with **Toorx FTMS Bike**, one enabled at a time with QZ restarted and other apps closed. Confirm bike cadence, power and resistance inside QZ; working Watch HR is separate. The owner subsequently confirmed the bike and MyWhoosh showed live data, but did not identify which of the two profiles worked. Verify the selected profile before prescribing it to another UB5i owner; resistance effort is a separate issue.
- If the live native bike packets contain changing watts and cadence but the dashboard is zero, compare the selected dashboard source with the actual physical handler before investigating the receiving app. The confirmed Apex/Garmin correction is documented in the [bike troubleshooting FAQ](../faq/bike-troubleshooting.md); verify local tiles after changing the source and before any receiver pairing. Garmin heart-rate broadcast is a separate role. Neither power calibration nor a physical driver change is indicated by this source mismatch alone.
- The older 2016 Sole F80 follow-up reported a different connection stage with QZ's virtual Bluetooth device disabled: the console's Bluetooth indicator appeared and one physical speed increase produced speed and distance in QZ, but later decreases and physical Stop did not clear or update the stale speed. Check with the receiving app closed and the virtual device disabled, then distinguish a newly received native sample from a stale displayed value. Use the existing log to check notification/readback freshness through console Stop; do not rely on the virtual speed as evidence that the belt is moving or stopped. This is partial passive telemetry only, not a confirmed decoder or motor-control solution. A reverse startup-order comparison was proposed: with QZ closed and the virtual device still off, use physical controls to start an unoccupied belt at minimum speed before QZ connects, then check whether speed readback follows small changes and physical Stop. The result remains pending; do not rely on stale QZ values for belt safety.
- In an Echelon EX5 iOS case, the support log review found discovery followed by a Bluetooth timeout and no recovered physical session, despite Peloton seeing QZ; the HR strap selector was disabled independently. With the dedicated Echelon profile retained, compare one QZ-only attempt using the alternate iOS Bluetooth transport (the **iOS Bluetooth Device Native** setting off), then reconnect the receiving app only after native watts/cadence are live. That transport comparison remained pending; a missing HR role does not explain the earlier bike connection timeout.
- After an Echelon Connect firmware update, a rider reported lost metrics and then confirmed restored operation after being assigned a newer iOS test build and advised to disable **Virtual Echelon**. Record firmware, exact build and effective virtual setting before attributing the result to one change. The reply did not independently verify which setting changed, actual resistance control or cold-start repeatability; use the [Echelon troubleshooting FAQ](../faq/bike-troubleshooting.md) for the applicable configuration.

## BLE device advertises FTMS but QZ connects without usable metrics

### Provide first

- Exact machine model, **advertised Bluetooth name**, QZ platform/build, and which live metrics remain at zero while the machine is actively used.
- A screenshot of the **nRF Connect scan advertisement** showing the device name and advertised service UUIDs, plus a **separate screenshot after connecting** showing the services actually discovered.
- State whether another app is connected to the machine and whether QZ's FTMS or model-specific option was selected.

### If still unclear

- Disconnect nRF Connect completely, close other fitness apps, power-cycle the machine, and retest QZ alone while pedaling or running. Record whether the metrics change before opening MyWhoosh, Zwift, or another receiving app.
- If the scan advertises Fitness Machine service `0x1826` but the connected GATT service list does not contain `0x1826`, capture the full connected-service list and characteristic UUIDs (including proprietary services such as `FFF0`). Do not infer FTMS telemetry support from the advertisement alone.
- Provide a short QZ debug log covering connection and about ten seconds of active movement. If the discovered services suggest a proprietary protocol, compare the exact Bluetooth name with the current model-specific handler before considering a new parser.
- If both FTMS and cycling speed/cadence handlers appear in the log, identify the device name associated with each connection. Check the actual Cadence Sensor and Heart Rate Belt Name selections separately from Cadence Sensor as a Bike; disabling the latter does not clear an accessory selection. For a test with the physical FTMS bike as the main device, remove only unintended duplicate selections of that same bike. Compare discovery, subscription to Indoor Bike Data (`0x2AD2`), and actual incoming notifications while pedaling. A privacy-filtered log with the handler, characteristic, timestamp and notification retained is sufficient for this initial comparison.

### Why it matters

- BLE **advertising service UUIDs** and the **services discovered after a GATT connection** are different observations. The advertisement can mention FTMS even when the connected session does not expose usable FTMS characteristics.
- The exact Bluetooth name can determine whether QZ chooses a model-specific handler or a generic FTMS path; a similar commercial model name is not sufficient evidence of protocol compatibility.
- Separating a working BLE connection from live telemetry, and testing QZ before a receiving app, avoids investigating virtual pairing when the upstream data is missing.
- In a reviewed Sunny bike case, clearing the cadence accessory selection eliminated the CSC handler but did not restore metrics: the FTMS characteristic was discovered and subscribed to, yet no characteristic-change events were reported. The same bike was still selected as the HR belt; clearing that selection was suggested but not yet validated. This distinguishes duplicate selection from absent telemetry without assuming that two handlers always conflict.
- A Jasport C3 report described working native FTMS pairing in another app but a Found-only QZ state. Support identified the same bike selected as both FTMS Bike and FTMS Rower and an unintended rower handler despite the Indoor Bike Data characteristic being present. Clear the inappropriate rower selection and duplicate cadence/power selections of the bike, retain the intended FTMS Bike selection, restart and verify the actual handler and notifications. The settings correction is a diagnostic comparison, not a confirmed recovery on that model.
- In a ProForm HIIT elliptical report, the manually selected FTMS Elliptical path had no live metrics. Support identified proprietary NordicTrack/ProForm services; clearing only that selection and restarting restored speed/power through the dedicated driver according to the owner and support review. Cadence and resistance control/readback were still wrong. Other model profiles did not solve this (one lost metrics entirely). With the native handler selected, compare small physical console resistance changes and incoming values against the reported QZ resistance, then a small QZ request against actual console response. [PR #6544](https://github.com/cagnulein/qdomyos-zwift/pull/6544) proposes an opt-in generic elliptical path with capability checks; its hardware control is unverified. Do not force a nearby model merely because one field looks similar.
- In the Sunny SF-B1805SMART follow-up, the clean single-FTMS selection produced seven successful subscription confirmations but no live characteristic-change events; the physical monitor also showed zero only while connected. The later log contained Indoor Bike Data notifications after enabling **Hammer Racer** support and restarting, and the owner confirmed speed, power, cadence and resistance appeared in QZ and Zwift. Compare that restriction of extra service subscriptions only for a matching FTMS symptom, not for every bike with zero metrics; the subsequent power/knob discrepancy is a separate [source-data investigation](power-metrics.md#power-differs-from-the-machine-or-training-app).
- An Apex Rides owner reported connected but nonzero speed at rest on an older proprietary-profile build, then zero speed at rest, changing speed/cadence and correct dial resistance during a later TestFlight session. Check resting values and response to pedaling/dial separately before opening a receiving app. This confirms those reported metrics on the tested variant, not automatic control or every Apex console.
- A Toorx SRX-500 console repeatedly rebooted on connection. The reviewed dedicated-profile logs show both proprietary and FTMS services, proprietary subscription/initialization and no incoming data; switching generic FTMS and restricting subscriptions did not by itself resolve the reported reboot. Support asked about disabling virtual Bluetooth, then the owner confirmed a later update worked, but did not isolate which change or exact profile fixed it. If the console loses power or reboots, disconnect and stop testing; use existing logs and seek qualified service if the fault persists without QZ. Do not reproduce a hardware shutdown solely to test virtual advertising or command variants.
- In a Kingsmith WalkingPad G5i iOS report, support identified successful Request Control and Start responses and the owner reported belt motion, but no incoming FTMS Treadmill Data notifications. Distinguish the control-point indication from the measurement subscription and first fresh speed sample. With competing apps closed, compare one unoccupied console-start at minimum speed with only QZ's virtual Bluetooth disabled, keeping the correct physical FTMS selection unchanged and physical Stop available. Do not infer belt state from zero virtual speed, and do not send repeated Start commands. This acquisition comparison remains unverified.

## Bike reports metrics but remote resistance support is uncertain

### Provide first

- Exact bike model, QZ version, and which metrics update in QZ.
- Whether the bike changes resistance using mechanical or electronic controls, and whether its manufacturer app can control resistance remotely.
- Whether manual resistance requests from QZ work before a third-party app is opened.

### If still unclear

- With other bike apps closed, provide an nRF Connect screenshot showing the bike's Bluetooth services and characteristics, including any FTMS control point.
- Provide a QZ debug log covering one manual resistance request and the bike's response.
- If FTMS control acquisition succeeds but resistance writes are rejected, record the configured **Use Resistance instead of Inclination** and **Resistance Compatibility** options when available in that build. For the applicable command-format problem, follow the [Merach S29 Aura FAQ](../faq/bike-troubleshooting.md#my-merach-s29-aura-reports-cadence-and-power-but-qz-cannot-change-resistance-what-should-i-try). Compare acquisition result, individual write responses, returned resistance levels and actual effort in a short QZ-only comparison, keeping pairing and scaling unchanged.

### Why it matters

- Working telemetry does not prove remote resistance control is available.
- Electronic buttons and FTMS service discovery do not by themselves establish which remote commands are accepted.
- In the S29 Aura comparison the support analysis reported accepted requests with changing returned levels after enabling the compatible command format, versus rejected resistance writes despite successful initial control acquisition. Physical changes were confirmed locally. In a subsequent short Zwift ride, the owner reported automatic resistance levels increasing with route grade. This distinguishes acquisition, command encoding and downstream simulation; sustained hilly rides and other apps or models are not established by that brief confirmation.
- A NordicTrack T Series 9 LCD-console iOS test confirmed live bike metrics with the manufacturer app closed, but QZ's local resistance buttons did not change actual effort or the console's level. Physical console changes appeared in QZ, and resistance control worked in a native iFIT workout. With the newer **ProForm/NordicTrack Generic Bike (Experimental)** profile, the owner subsequently confirmed small increases/decreases on the console and physically felt the load change. Compare native readback, local commands and actual load before involving Zwift/MyWhoosh. This confirms manual control on that tested hardware/profile; automatic ERG or terrain control and other LCD revisions were not separately verified.
- A Merach S29 Aura follow-up reported a frozen console and substantial load increase after a single Gear +, requiring a power cycle. Support's log review identified a larger-than-requested resistance target followed by a simulation-grade command and loss of fresh data despite the resistance write being accepted. Inspect gear multiplier, resistance target, simulation-command ordering and data cessation separately from the already-working resistance encoding. A newer candidate applied the gear adjustment once and avoided the unsupported physical simulation request; the owner confirmed Gear +/− changed resistance by one level without hanging the bike. This confirms the tested local shift path, not longer automatic GPX/Zwift grade control or every resistance level. Do not reproduce an excessive load or console freeze.

## Trainer detected but workout metrics remain unavailable

### Provide first

- Trainer model, Bluetooth device name, QZ version, operating system, and whether workout tiles are absent or show zero.
- Screenshot of the QZ dashboard. If it shows the intended trainer name as **found** but remains on **Searching for your device** with no workout tiles, prioritize checking **Settings > Advanced Settings > Manual Device** before collecting logs or changing protocol settings.
- Screenshot of **Manual Device** showing the exact selected value. Confirm that it is Disabled (automatic discovery) or the intended physical trainer's advertised name, not a Zwift Click, another accessory, or a previously selected machine.
- Screenshot of the FTMS Bike selection in Bike Options, if relevant to the intended trainer.
- Confirm whether live power and cadence appear in QZ before opening a receiving training app.

### If still unclear

- For the found-but-no-tiles symptom, correct an unrelated Manual Device selection (select the actual trainer or Disabled), fully restart QZ with the intended trainer awake, and check if the workout tiles appear and update while pedaling. Test QZ alone before opening any receiving app.
- If the Manual Device value is correct and the intended trainer uses the FTMS handler, consider selecting it explicitly under FTMS Bike, restart QZ, and test QZ alone. Do not force FTMS for a trainer using a dedicated non-FTMS handler.
- Compare the behavior before and after connecting any external controllers.
- Provide a debug log beginning before device discovery if the dashboard still has no live values.

### Why it matters

- Bluetooth discovery does not establish that QZ selected a telemetry source. A found-device message can appear even when the Manual Device filter excludes that machine; an empty dashboard with the searching screen still visible is a strong reason to check this setting first, not proof that it is the cause.
- Missing workout tiles indicate a different diagnostic stage from visible tiles showing zero values. Testing the trainer without other apps distinguishes upstream machine selection or metric failures from downstream virtual-device pairing.

## QZ discovers a different nearby fitness machine instead of the intended one

### Provide first

- Exact model and advertised Bluetooth name of the machine you intend to use, plus the other powered-on fitness devices nearby.
- State which machine QZ actually names or attempts to connect to, and whether the failure occurs during startup, discovery, or after a connection.
- Screenshot **Settings > Advanced Settings > Manual Device**, including the selected value, and report the QZ version.

### If still unclear

- For one short test, power off the unrelated fitness machine and select the intended device explicitly under **Manual Device**; restart QZ and confirm which machine supplies changing metrics.
- If discovery remains wrong, provide a QZ debug log from startup showing the device names found and the connection attempts.
- Re-enable other machines only after confirming that QZ reliably connects to the intended one.

### Why it matters

- A crash, empty dashboard, or endless search can originate from QZ selecting a different supported machine, not from the intended machine's protocol.
- The **Manual Device** filter isolates the intended device from other Bluetooth advertisements. In a confirmed case, selecting the intended bike instead of an adjacent elliptical restored operation.
- This is distinct from selecting an FTMS Bike profile or pairing a virtual trainer in a third-party app.

## Life Fitness treadmill is visible over Bluetooth but does not stream workout metrics

### Provide first

- Exact Life Fitness treadmill **and console** model, QZ platform and installed build, and the Bluetooth name advertised by the console.
- State whether the console has completed its workout/profile login, or is still at a Bluetooth/audio/heart-rate pairing screen. If possible, report whether the workout screen shows a logged-in state (for example, **Logout**).
- Report whether QZ displays any live treadmill speed during an active belt session and whether it stops receiving data after a short time.
- Screenshot **Settings > Treadmill Options > Life Fitness Options** showing the guest-login selection (if supported by that build). Do **not** share passwords, authentication tokens, or account details.

### If still unclear

- Verify the exact QZ build first, especially if support provided a TestFlight build; send a new log captured **after** installing that build.
- Capture a short debug log covering console discovery, the profile/login handshake, and the beginning of a workout. Report whether the console itself entered the logged-in workout state.
- If a Life Fitness **bike** with a similar console/name is routed to a treadmill handler, include the actual selected QZ device class and the connected FTMS characteristic list: Indoor Bike Data (`0x2AD2`) versus Treadmill Data (`0x2ACD`), and whether a standard Control Point exists. Preserve the order of guest-login notifications and the first subsequent initialization error, with tokens and identifiers removed. Do not equate a console login response with a working telemetry parser.
- Compare guest and account login only when the specific console and QZ build support those modes; change one mode at a time and restart QZ.
- If a previously plausible ride suddenly shows an enormous distance, calorie or power jump when the console's HR grips are touched, collect a short bike log spanning grips untouched, HR acquired, and HR released. Compare Indoor Bike Data packet lengths and flags, field offsets and decoded metrics on both sides of each transition. Do not adjust distance or power gains to compensate for an apparent packet-layout change.

### Why it matters

- On the supported Life Fitness login-based treadmill path, Bluetooth discovery and audio/HR pairing do not establish an authenticated workout session. Telemetry may be unavailable until the console's profile exchange completes.
- Distinguishing an incomplete login handshake from a failed FTMS data parser prevents troubleshooting the wrong layer. A production-build log also cannot validate a handshake change present only in a test build.
- A reviewed SE3HD bike test reached the guest-profile response but still failed FTMS initialization in the treadmill handler. A subsequent build showed both bike and treadmill handler activity, repeated BLE operation timeouts before guest login, and an empty FTMS service. Preserve the discovery callback order and the first service/characteristic discovery timeout, noting whether login was attempted at all; do not treat absent login responses as failed authentication if initialization never reached that step. A later SE3HD build eliminated the competing treadmill handler and successfully completed guest login, with plausible power, cadence, distance and speed during a sustained ride. Initial connection attempts still timed out at the start-login stage. Record failed versus successful attempt counts, per-stage timeout labels and whether telemetry remains stable after login; do not treat an intermittent initial handshake as a failed data mapping or repeatedly change calibration.
- This is model-specific: see the [Life Fitness protocol scope](../../src/devices/lifefitnesstreadmill/LIFE_FITNESS_95T_PROTOCOL.md); do not assume every Life Fitness console requires the same exchange.
- A subsequent SE3HD report confirmed first-attempt connection but an odometer jump on HR acquisition. The reported parser analysis identified 26-byte and 27-byte packet variants (flags `0x09FA` and `0x0BFA`) containing cadence despite its flag being cleared; the previous correction covered only the former. Re-decoding the latter produced plausible values. The corrected build still needed hardware validation, including return to the no-HR format. This is distinct from login reliability.


## Android Bluetooth scan finds no devices, not even the expected trainer

### Provide first

- Android device model/version and installed QZ build; confirm that the trainer is powered on and advertising its exact Bluetooth name.
- State whether QZ's discovery list is **completely empty** or shows other devices but not the trainer. If possible, check whether a BLE scanner sees the trainer on the same Android device.
- Screenshot **Android Settings > Apps > QZ > Permissions** showing Bluetooth/Nearby Devices and **Location**, including whether **Precise location** is allowed where offered. Report whether the phone/tablet's main Bluetooth and Location switches are on; do not share actual location data.

### If still unclear

- After confirming permissions, fully close QZ and repeat discovery with the trainer awake and other fitness apps disconnected. Report whether the Bluetooth name appears and whether QZ then receives live metrics.
- If scanning is still empty, provide a short QZ debug log from startup through discovery, noting any permission-denied messages (for example, `ACCESS_FINE_LOCATION denied!`) and whether any device advertisements are reported.
- Only after advertisements appear should support investigate competing device handlers, FTMS selection, or protocol initialization. See the [Android permissions FAQ](../faq/android.md).

### Why it matters

- **No devices found at all** is a different symptom from finding the trainer and choosing an unsuitable driver. A driver change cannot fix a scan that never sees advertisements.
- QZ requests Android Bluetooth and location permissions. In a confirmed case, enabling **Precise location** restored discovery of a previously invisible trainer.
- Collecting permission state and scan results first avoids requesting extensive Bluetooth traces for an operating-system permission problem.

## A replacement machine appears in discovery, but QZ never opens its workout tiles

### Provide first

- The old and new machine models and the new machine's exact advertised Bluetooth name.
- Whether QZ lists the new machine during discovery but stays on the initial screen, or opens workout tiles that remain at zero.
- Screenshot **Settings > Advanced Settings > Manual Device**, showing whether the previous machine is still selected.

### If still unclear

- Clear the old **Manual Device** selection or select the new machine explicitly, then fully restart QZ and confirm that its speed, cadence, or power tiles change before launching Zwift or ROUVY.
- If the new machine still does not connect, provide a QZ debug log starting before discovery, plus an nRF Connect screenshot showing its advertised name and services.
- Avoid clearing all application data as a first diagnostic step; preserve other settings while testing the device filter.

### Why it matters

- QZ's manual-device filter compares discovered Bluetooth names against the configured name. A saved selection for an earlier machine can exclude a replacement even when its advertisement is visible.
- In a confirmed treadmill replacement case, clearing stale app configuration restored the connection; checking the old manual-device selection first would have isolated the cause without resetting unrelated settings.
- Distinguishing discovery from active workout telemetry prevents troubleshooting the receiving app before QZ has connected to the machine.


## Android trainer is detected, but power and cadence stay at zero after a previous pairing

### Provide first

- Trainer model, advertised Bluetooth name, Android version, and installed QZ build.
- Confirm that QZ finds the trainer, but its Power and Cadence tiles remain at zero **while pedaling**. Include a screenshot of **Advanced Settings > Manual Device** if it is set.
- State whether the trainer appears as a saved/paired device in **Android system Bluetooth settings**, and whether another phone or fitness app might still be connected.

### If still unclear

- Compare one QZ-only test with other training apps closed and nearby paired devices disconnected. Note whether power and cadence start updating.
- If Android has a saved trainer pairing, note whether the same QZ-only test changes after forgetting that saved pairing and power-cycling the trainer. See the [bike troubleshooting FAQ](../faq/bike-troubleshooting.md) for the established pairing-reset procedure.
- If metrics still remain at zero, collect a short QZ debug log from a fresh connection attempt while pedaling; if possible, compare a second phone without changing the trainer firmware.

### Why it matters

- Finding a Bluetooth advertisement and selecting the correct Manual Device do not prove that the phone established a usable telemetry session.
- A confirmed Android KICKR CORE case recovered live metrics after clearing its old system-level Bluetooth pairing. Recording the saved-pairing state separates that failure from a wrong device handler or a competing app connection.
- A separate KICKR CORE 2 comparison again restored live power, cadence and speed following removal of the Android system pairing, trainer power cycle and direct QZ discovery (see the [bike troubleshooting FAQ](../faq/bike-troubleshooting.md)). Support had identified errors enabling power/bike-data notifications before the reset. The accompanying Click v2 was still not discovered afterward and required separate scan-timing diagnosis; a working trainer link does not establish controller discovery.

## Bluetooth Classic rower is discovered but QZ attempts BLE or ignores it

### Provide first

- Exact rower **and console** model, QZ build, Android version, and the **complete Bluetooth name** visible in Android's system Bluetooth list (including any suffix). Do not substitute a similar model name.
- State whether the rower appears in Android's **Classic Bluetooth paired devices**, in a **BLE scan**, or both. Report whether pairing succeeds in Android settings and whether the manufacturer's app reads live strokes.
- Screenshot the physical-device selections in **Rower Options** (especially **FTMS Rower**) and any enabled **iConsole/BH Spada** compatibility options. State which options were changed and whether QZ was restarted afterward.
- Report the precise QZ stage: never discovered, discovered but ignored, connection attempt followed by failure, or connected with no live rowing metrics.

### If still unclear

- With manufacturer apps closed and the rower awake, capture one **QZ-only debug log from before discovery through the connection attempt**. Include whether the discovery event identifies the device as BLE or Classic (for example, `isLeScanResult: false`) and the selected QZ driver if visible. Remove Bluetooth addresses before sharing logs publicly.
- If QZ attempts an FTMS/BLE connection to a Classic-only device, compare one restart with the **FTMS Rower** selection disabled while leaving the intended Classic-compatible option unchanged. Record whether QZ now ignores the name or connects. Do not toggle multiple compatibility modes simultaneously.
- If the name is discovered but no connection is attempted, provide the **exact advertised/system name** and the discovery portion of the log for a device-name/handler matching review. Only after the physical rower connects, row for 30–60 seconds and report which QZ metrics change; test virtual rowing apps afterward.

### Why it matters

- Android system Bluetooth pairing and BLE GATT connections are different paths. A Classic/SPP device can be discovered successfully but fail when a BLE/FTMS handler is selected; a BLE connection error alone does not establish a faulty radio or an FTMS protocol defect.
- A Classic discovery event with no subsequent connection attempt can instead indicate that the device name does not match the selected Classic handler. The complete Bluetooth name and driver selection distinguish these failure stages.
- The first high-value comparison is **protocol/handler selection**, not third-party pairing or rowing metric parsing. Collecting one controlled discovery log is more informative than repeated full workouts.

## A shared gym machine is visible only in certain console or app states

### Provide first

- Exact commercial machine/console model, advertised Bluetooth name and QZ build/platform. In a gym, report other nearby equipment types and names when they can be identified.
- State whether the manufacturer's app has an active session, whether the console is on its connection/pairing screen, and whether any console indicator shows a successful connection.
- With QZ closed, report whether the intended machine is visible in a BLE scan. If it is visible, include its advertisement and, when permitted, the connected GATT service list; note the console state at the time of each observation.

### If still unclear

- With permission to use the equipment, compare discovery after ending your own manufacturer-app session, closing that app and returning the console to its connection screen. Disconnect the scanner before starting QZ. Do not interrupt other people's sessions or change shared equipment configuration.
- If the nearby devices have similar names or no name, compare their discovered service types (for example, Cycling Power versus Treadmill Data) against the intended machine rather than relying on signal strength alone.
- Collect one QZ-only debug log from discovery through active movement and compare live metrics with the intended console. Test existing QZ controls separately only after telemetry is stable; do not manually write proprietary characteristics as a first check.

### Why it matters

- In a confirmed gym-machine comparison, the bike disappeared during an active manufacturer-app session but became discoverable and supplied live telemetry once its console returned to the connection screen.
- Nearby treadmills exposed a different service set and were not alternative interfaces of that bike. Capturing console state and device identity avoids investigating the wrong protocol or assuming that working telemetry also proves control support.
