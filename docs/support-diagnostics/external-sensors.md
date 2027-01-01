# External speed and cadence sensors

## QZ discovers accessory sensors, but no workout tiles appear or the sensor data is not used

### Provide first

- Describe the physical setup: bike/trainer type and whether each accessory sensor is mounted for **speed** or **cadence**.
- Give the advertised Bluetooth name of each sensor and state which one is expected to start the QZ bike session.
- Provide a screenshot of **Settings > Accessories > Cadence Sensor** (or the relevant accessory sensor setting), including the selected device.
- State whether **Cadence Sensor as a Bike** is enabled when the cadence sensor is intended to act as the primary bike input.
- If **Advanced Settings > Manual Device** is configured, state which device is selected there as well.
- Confirm whether the sensors work when connected directly to another app, and whether QZ reports them as discovered even though the workout UI does not start.

### If still unclear

- Temporarily configure only the sensor that should act as the primary bike input, restart QZ, and report whether the workout tiles appear.
- Provide screenshots of the relevant sensor and manual-device settings so the selected Bluetooth names can be compared.
- Enable QZ Debug Log, restart QZ, reproduce the discovery/startup problem, stop the session, and provide the generated log.
- For a power-sensor-only bike, verify the actual advertised device is selected and saved in Power Sensor Name, not just that Power Sensor as a Bike is enabled. If a separate cadence accessory is required, keep the power source as the primary bike and select the cadence accessory without Cadence Sensor as a Bike. Compare power, cadence and speed before opening another app; record whether each source is actually connected and whether speed-based-on-power is enabled. See the [power-sensor setup FAQ](../faq/integrations.md).
- For a MYX sensor on a build with dedicated MYX recognition, identify the actual startup handler before enabling generic sensor-as-bike roles. If the log shows the same sensor selected in a generic role, compare a restart with only the unintended speed/cadence/power accessory selections and their as-a-bike flags cleared, keeping other settings intact. The support comparison proposed dedicated automatic recognition with Bike Power Sensor off and power-based speed on; verify cadence and watts separately before opening a receiving app. This is a model-specific comparison, not a rule for a cadence-only bike.

### Why it matters

- Discovering a Bluetooth sensor is not the same as selecting it as the device that QZ should use to instantiate the bike session.
- Multi-purpose speed/cadence sensors can advertise similarly while being mounted in different modes, so the physical role of each sensor must be known before interpreting the settings.
- A stale or different **Manual Device** selection can conflict with the accessory selection and is easy to miss when only the normal sensor page is checked.
- Verifying that the sensor works directly in another app separates a basic sensor/Bluetooth problem from a QZ device-selection or startup problem.
- A reviewed BKOOL Air test showed live watts but zero speed/distance and no cadence notifications; a selected separate cadence sensor was absent from the log. A source-selection and wake-up comparison was requested, not yet confirmed. A MYX bike report similarly showed missing tiles after removing the cadence source; the actual saved power-sensor selection remained to be verified. Enabling a role flag does not establish that its source is connected.
- A follow-up BKOOL Air test confirmed live watts, cadence, calculated speed and accumulating distance with the trainer selected as the primary power source and the separate cadence accessory retained. This confirms measurement and recording, not physical resistance control. In a separate power-source selection test, watts returned after selecting the actual Power Sensor device, but speed remained zero; verify speed source separately before assuming all metrics are recovered.
- A FortiusANT-bridged Tacx Bushido with external Favero power pedals reported changing speed/distance but zero instantaneous watt/cadence tiles, despite nonzero activity averages and a detected accessory name. Identify the source of the nonzero historical samples before diagnosing virtual transmission. Preserve the working bridge and compare QZ-only pedaling with the external Power Sensor disabled and Use cadence from the power sensor off, then with the intended accessory selected (not used as a replacement bike). In a direct Zwift/MyWhoosh comparison, identify whether power/cadence comes from the bridge or pedals. The source-isolation and downstream retest were pending.
- A FortiusANT/Bushido follow-up confirmed that MyWhoosh received power and cadence directly from the bridge without the external pedals. With QZ configured only for ANT+, support reported speed but zero power/cadence. Compare the bridge's broadcast source roles and QZ's actual selected ANT+ profile, not the pedals. A recent Android beta comparison using the Technogym Group Cycle setting was proposed to test metric reception, with the external power pedals removed from QZ and any nearby ANT+ power sources identified; the later source-selection comparison below confirmed acquisition, while QZ's resistance-control capability through the bridge remained unverified.
- In the FortiusANT/Bushido follow-up, the bridge's screenshots distinguish the combined FE-C source from separately broadcast ANT+ bicycle power and speed/cadence sources. The owner confirmed QZ received speed, watts and cadence after enabling Technogym Group Cycle and selecting the bridge's separate bicycle power sensor identifier (rather than the FE-C identifier), even on the existing Android store build. Support noted cadence stayed nonzero after disconnect while speed/watts went to zero; the owner confirmed disconnect without closing QZ. Retain the working source selection and distinguish stale cadence on disconnect from live cadence. This confirms telemetry acquisition, not ANT+ FE-C resistance control or a validated stale-cadence fix.

## Cadence intermittently drops to zero while power keeps updating

### Provide first

- Name the bike/trainer and external power meter (including model), plus the QZ version and platform.
- State which device supplies **power** and which supplies **cadence** in QZ, and whether **Use cadence from the power sensor** is enabled.
- Confirm whether cadence drops to zero **inside QZ** as well as in the training app, while power continues updating normally. Give the approximate duration and frequency of the drops.

### If still unclear

- Record a short QZ debug log containing two or three drops during steady pedaling, with approximate timestamps. A brief screen recording of the QZ power and cadence tiles can help align the events.
- If the trainer also reports cadence, run a separate short comparison using the trainer's cadence source instead of the power meter; change only the cadence source between tests.

### Why it matters

- A zero already visible in QZ points to the sensor-to-QZ data path, not the receiving training application's pairing.
- A power meter can continue reporting watts while its crank-revolution/cadence information is absent or not advancing. Recording both metrics distinguishes a cadence-specific dropout from a complete Bluetooth disconnect.
- Comparing independent cadence sources identifies whether the issue follows the external power meter or QZ's broader device connection.

## External power-match correction appears ineffective during ERG workouts

### Provide first

- Trainer and external power-meter models, QZ build, receiving app, and whether the external meter is connected **to QZ**, not solely to the receiving app.
- Screenshot of QZ **Power Sensor Name** and live power values displayed in QZ before starting an ERG interval.
- One ERG target and the observed QZ power values during the interval.
- Screenshot of **Settings > Bike Options > External Power Meter ERG Bias Compensation** and both **Zwift ERG Watt Up/Down Filter** values. The option was introduced by [PR #4969](https://github.com/cagnulein/qdomyos-zwift/pull/4969) and defaults to off (legacy behavior).

### If still unclear

- Confirm the exact build includes #4969, that the trainer supports native ERG, and that both trainer and external power readings are positive. Restart QZ after changing the external sensor selection, if needed. Compare steady ERG intervals with the bias option off and on, keeping targets, cadence and filter values comparable; the bias option can be toggled without restarting QZ.
- With bias compensation on, inspect `external ERG bias compensation` debug messages (`target`, `raw`, `external`, `bias`, `correction`, `final`) and `external ERG bias settling` messages. The correction is the negative of external-minus-raw five-second average power, bounded between minus the Down Filter and plus the Up Filter. The corrected trainer target is bounded at zero. No bias correction is applied during the first three seconds after a target change, or if either averaged power reading is nonpositive. Distinguish expected clamping and settling from missing sensor data or a trainer that does not respond to commands.
- Send the QZ debug log and identify whether any separate trainer Bluetooth disconnects occurred.
- If power still diverges, compare the external meter reading, trainer-reported power, and ERG target at the same timestamps. For stability comparisons, record the correction/filter limits and averaging window; separate steady intervals from target transitions and recovery periods. With existing workout data, compare mean absolute target error, proportion within a stated watt tolerance and fraction of samples at the correction limit using the same sample definition across runs. Ask whether physical resistance hunts or feels stable. A receiving-app FIT from the same session supplements the debug log.

### Why it matters

- An external meter paired only to ROUVY or another receiving app does not establish that QZ can use its data for power matching.
- A reviewed test log showed **Power Sensor Name = Disabled**, meaning the intended correction path was not active; Bluetooth disconnects were a separate issue.
- A later external-power compensation comparison showed similar steady-target error during endurance and higher-power intervals, and the rider reported less hunting during the endurance session. A subsequent Saris/CycleOps Hammer A/B test of 30/15-second efforts found similar full-interval target errors with bias compensation off and on; the rider reported stable, usable behavior in both seated and standing efforts. This supports keeping the option opt-in and does not establish faster response or equivalent results on every trainer.
- If the issue occurs only when the sensor bias exceeds the filter limits, compare the actual correction against the configured clamps rather than treating a limited correction as a failure. The [user-facing FAQ](../faq/integrations.md#how-can-i-improve-erg-power-matching-with-an-external-power-meter) explains the option and its limits.

## Bike tiles work with one external sensor but disappear when a second sensor is configured

### Provide first

- Identify the bike setup and the exact advertised names and physical roles of both external sensors (speed, cadence, or combined speed/cadence).
- Provide screenshots of QZ's accessory sensor selections, **Cadence Sensor as a Bike**, **Power Sensor as a Bike** if present, and any **Manual Device** selection. Report any other option intended to make a sensor the primary bike.
- State separately whether QZ displays workout tiles and live cadence/speed with the cadence sensor alone, the other sensor alone, and both together. Distinguish a missing dashboard from tiles showing zero.
- Confirm that the expected primary sensor is awake and advertising before QZ starts.

### If still unclear

- Run two short, otherwise identical tests: first with **one** selected primary bike source, then with the second sensor added. Restart QZ between tests and record exactly which selections and options changed.
- If the primary sensor is not discovered in one test, check its advertised name with nRF Connect before requesting logs.
- Collect a short QZ debug log from the failing configuration and one from the working configuration, each starting before device discovery.

### Why it matters

- A Bluetooth sensor being visible is different from QZ selecting a primary bike source and creating workout tiles.
- In a confirmed comparison, the cadence-only configuration produced working tiles while the two-sensor setup did not. Comparing the primary-source settings before investigating calculated speed or power isolates a discovery/configuration conflict.
- A sleeping sensor can mimic a configuration problem; checking advertising first avoids interpreting missing data as an unsupported combination.

## Cadence is correct in QZ, but missing or intermittent in a receiving app

### Provide first

- Exact machine model, QZ build/platform, receiving app and version/OS, and which devices run each application. State whether QZ runs on the machine console or on a separate host.
- While pedaling steadily, report the simultaneous cadence in QZ and the receiving app, including whether power and automatic resistance still work. Distinguish an always-zero cadence from brief nonzero values followed by drops.
- Provide the receiving app's pairing roles, particularly the selected cadence source. State whether it is paired to the QZ virtual trainer or directly to the physical machine.

### If still unclear

- Re-pair the intended QZ virtual trainer and repeat a short steady-pedaling-to-stop test without changing cadence gains or physical-device settings.
- For delayed rather than missing readings on an embedded console, compare a timed cadence change at the physical console, QZ's live tiles and the receiving watch. Record native workout state, QZ elapsed time and whether resistance and incline work independently. If foreground and background tests show the same delay, do not attribute it solely to app suspension. If the receiver records values tens of seconds late, compare the original receiver FIT timestamps and QZ debug log from the same session. Match each outgoing Cycling Power Measurement to the latest incoming value, measure sample age at the write and write intervals, then compare actual notification arrival on an independent scanner with the watch disconnected. Align clocks and distinguish write timestamps from delivery timestamps; a FIT-series offset is an estimate, not a measured BLE delivery delay.
- If another compatible receiving app is already available, compare it in a separate session using the same QZ build, virtual profile and host. Record whether cadence works there and returns to zero on stopping. Note any difference in receiving-device platform; do not assume the comparison isolates the app alone.
- Provide a QZ debug log spanning the same steady-to-idle sequence. If support needs protocol-level evidence, compare outgoing cadence/crank revolution counts and event timestamps, not only the incoming cadence tile.
- For a Garmin watch paired to QZ as a Cycling Power sensor, verify the Garmin Bluetooth and Bike Power Sensor options where applicable. If power works but cadence does not, disconnect the watch from that sensor temporarily and use a separate BLE scanner to subscribe to Cycling Power Measurement (`0x2A63`, service `0x1818`). Capture the measurement flags, crank revolution count and event time at two comfortable cadences and at rest; include Cycling Power Feature (`0x2A65`) if available. Disconnect the scanner before restoring the watch pairing.

- For Garmin running activities receiving QZ treadmill speed/distance over **ANT+ SDM/footpod**, distinguish cadence available in QZ from cadence the watch is expected to measure itself. Record watch model/firmware, activity profile, paired footpod and any sensor-source settings. If a candidate speed-only transmission is supplied, compare that mode with the normal footpod mode using the original watch FIT and QZ log from the same short test; record pace and cadence independently.
- For a watch receiving virtual running speed/cadence, check whether QZ itself measures cadence or derives it from treadmill speed. At a comfortable fixed speed, compare QZ and watch cadence as the naturally observed step rate changes; do not infer a receiver fault from cadence that is already constant at the source. Record whether the watch can independently select its own cadence while retaining external speed/distance. A COROS report confirmed speed/distance but described a fixed received cadence; independent wrist-cadence selection was not established.

### Why it matters

- Correct QZ cadence does not establish that the outgoing revolution counters and event timing are valid or that the receiving app interprets them correctly. In a reviewed S15i gRPC test all 3,033 logged outgoing power payloads matched the latest incoming power, with median sample age of 121 ms at the write, while the receiver FIT showed power appearing only after tens of seconds. This rules out a stale-power backlog before those logged writes, not a delay within the Bluetooth stack or receiver. A subsequent independent iPhone scanner test did not show the progressive delay seen on the Garmin. This narrows the comparison to receiver-specific behavior or its interaction with the Bluetooth stack, not a proven Garmin defect. If a diagnostic revision varies only notification spacing, compare matching QZ logs and receiver FITs at both rates, with the same acquisition, payload format and Race Mode state. A slower-notification diagnostic build was prepared; its effect on the watch was still unverified.
- In a reviewed Peloton-console test, Garmin power was restored after enabling its Bluetooth option, but cadence remained missing and a scanner capture appeared to show zero crank data. The next useful evidence was the exact console build and live QZ cadence in a matching debug log, rather than changing more pairing settings. The root cause remained open. A subsequent matching log still showed zero crank counters despite changing cadence, while a replay/integration test of the intended revision generated valid counters. Verify the exact APK filename, artifact/release and revision rather than relying on a shared version name before treating the discrepancy as a runtime defect.
- In a confirmed comparison, QZ showed correct cadence, one receiving app showed intermittent or missing cadence, and another displayed it correctly. This narrows the issue to the downstream interoperability path without proving which implementation is responsible.
- A Garmin running case still recorded zero cadence after a candidate speed-only ANT+ transmission test while treadmill speed/pace continued working. The ability to combine external footpod speed/distance with internal wrist cadence is a receiver capability question; do not assume that omitting transmitted cadence makes the watch fall back to its own sensor.

## A running footpod connects but does not deliver cadence notifications

### Provide first

- Footpod model, QZ build/platform, and the selected QZ cadence source. Report whether the pod is discovered, connected, and supplying live cadence in QZ, and whether an independent watch or app receives cadence.
- State whether the watch or another app may already be connected to the pod, and whether the pod was awake and moving before QZ connected.
- If a scanner capture is already available, include the connected Running Speed and Cadence service (`0x1814`), Measurement characteristic (`0x2A53`) and whether notifications arrive while moving.

### If still unclear

- With the same phone/tablet used for QZ, close QZ and competing apps, temporarily disconnect the watch from the pod, and walk safely on level ground without the treadmill. Connect the awake pod to the BLE scanner, enable Measurement notifications once, and continue walking for about 60 seconds. Record whether nonzero samples arrive.
- Only if no samples arrive, keep walking and toggle that characteristic's notifications off/on once without disconnecting the pod; observe for another minute. Preserve the scanner log with the timing of movement, both subscription attempts and first data. Disconnect the scanner before retesting QZ.
- Repeat an apparent second-subscription dependency to establish reproducibility before suggesting a driver change. Restore the watch connection afterward.

### Why it matters

- Service discovery, notification subscription and receipt of nonzero samples while moving are separate checkpoints. A reviewed footpod capture showed samples after the subscription was toggled, but the tester could not confirm whether movement had begun before the first subscription. The comparison separates wake/movement timing from a possible subscription issue; it does not establish that QZ needs to subscribe twice.
- If an exercise machine gives electric shocks, unexpectedly loses power, or shows another electrical fault, stop using it and have it inspected by qualified service personnel. Do not reproduce an electrical fault to collect Bluetooth or crash evidence; a footpod-only test can be done independently on the ground.

## A footpod supplies cadence, but steps continue accumulating while stationary

### Provide first

- Exact footpod model, QZ build/platform and treadmill model. Report whether the pod is selected under Cadence Sensor or Power Sensor Options, including any sensor-as-treadmill, speed-source and cadence-source selections.
- Compare QZ speed, cadence, Step Count and stride length while walking steadily and after stopping. Note whether the treadmill is also stopped and whether the count continues despite no actual steps.
- State whether a watch is supplying heart rate or steps and whether the completed workout displays a different count in the receiving health service.

### If still unclear

- If the pod is supported by both integrations, compare separate short sessions using only one sensor selection at a time, keeping treadmill and other sources unchanged. Restart QZ between tests and record the actual selected source in each log. Do not select the same sensor twice.
- Record the initial and final step counts, a brief stationary period, and stride-length readings with their units. If cadence is approximately half the manually counted steps/min and stride length is approximately double the expected length at the same speed, record **Doubling Cadence for Run** under Power Sensor Options. For a compatible running sensor, compare one short session with only that option changed and QZ restarted; check live cadence, stride length, and manually counted steps before considering an export conversion. Provide the original FIT or health summary only if the remaining issue concerns export rather than live counting.

### Why it matters

- Cadence-derived estimates and directly received sensor samples can follow different paths. A correct session total does not establish that the instantaneous stride length is correct.
- In a reviewed BTC-1 comparison, steps continued accumulating at rest with the cadence-sensor selection; the power-sensor selection stopped counting correctly at rest and the workout was recorded in Samsung Health. A follow-up confirmed that enabling Doubling Cadence for Run with the power-sensor selection produced stable stride length and a realistic step count matching manual counting, with counting stopping at rest. The log identified the actual sensor selection despite an initial contradictory description. This is a model-specific source and cadence-convention comparison, not a universal recommendation for every footpod.

## Garmin Companion displays cadence but QZ receives none

### Provide first

- Garmin watch model/firmware, Companion version, phone/Android version, QZ build and Garmin Connect version; note whether cadence worked on a previous build.
- Confirm the watch displays a changing cadence in its Companion session while QZ's cadence remains zero. Separate this from a treadmill telemetry cutoff or a virtual sensor sent in the opposite direction.

### If still unclear

- Compare Companion installation/discovery and listener registration with actual incoming Connect IQ messages and the live QZ cadence tile; successful SDK setup does not prove message delivery.
- Check normal Garmin Connect background permissions once. If already unrestricted and not sleeping, preserve them; compare one normal restart of watch and phone with the same build and settings. Capture the startup and movement portion of the session if it still fails.

### Why it matters

- A reviewed Forerunner 955 capture had repeated zero QZ cadence readings and no logged incoming message callback, while the rider reported correct cadence on the watch. Support reported SDK initialization and Companion discovery; the rider confirmed unrestricted Garmin Connect and an up-to-date Companion. The store build had previously worked according to the rider. The evidence narrowed the issue to the inbound delivery path rather than demonstrating a cadence calculation fault. A later combined-build workout restored successful incoming callbacks and nonzero cadence during running and maintained physical treadmill speed/incline telemetry beyond the previous distance cutoff. Both the watch and phone had been restarted and the phone OS had also been updated, so the comparison confirms recovery in that configuration, not which individual change restored message delivery. Continue to assess watch callbacks and native treadmill telemetry independently; retain the exact build and OS when comparing a recurrence.
