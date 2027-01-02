# Third-party app integration

## QZ works, but Zwift, MyWhoosh, ROUVY, Kinomap, or another app does not behave as expected

### Provide first

- Confirm whether the expected live metrics already work correctly **inside QZ** before testing the third-party app. Specify which metrics work and which do not: speed, cadence, power, resistance, incline, heart rate, or gears.
- Name the third-party app and the devices on which QZ and that app are running.
- Describe exactly how the third-party app is paired to QZ, including the selected Power/Speed/Cadence/Controllable or equivalent sources.
- State whether the original fitness machine is also paired directly to the third-party app.
- For control problems, report whether manual changes made from QZ itself reach the machine correctly.

### If still unclear

- Provide screenshots of the third-party app's pairing/device screen and the relevant QZ settings.
- Reproduce the problem with only the required apps and Bluetooth connections active, then report whether the behavior changes.
- Enable QZ Debug Log, reproduce one short example of the failure, stop the session, and provide the generated log together with the exact action and expected result.

### Why it matters

- If a metric is already wrong or missing in QZ, troubleshooting the third-party pairing first adds another layer and hides the original problem.
- The device topology determines whether QZ is actually in the data/control path.
- A machine connected both directly and through QZ can create competing control paths or make it unclear which device is producing the observed behavior.
- Testing manual control in QZ separates machine-control problems from commands originating in the third-party application.

## A video-class app integration request does not specify what should connect

### Provide first

- Name the class app and class type, the machine, QZ build/platform, and the device playing the video. Distinguish playback on the QZ phone from playback on a TV, streaming box, or second device.
- Ask which outcome is wanted: **record metrics in QZ while watching**, **show live metrics inside the class app**, or **automatically follow the class's resistance instructions**. These are separate requests, not interchangeable meanings of "sync."
- For live metrics or automatic control, ask whether the class app actually offers a fitness-device pairing screen and which sensor/control roles it lists. If there is no such screen, record that before asking for Bluetooth diagnostics.

### If still unclear

- Request a cropped screenshot of the class app's equipment-pairing screen only if one exists. Verify support for that app, platform, and requested data/control direction before treating it as a failed existing integration.
- For QZ-only recording or manual effort changes alongside video, first verify live metrics and QZ's own controls with the class app closed. Compare on-screen gear controls with physical controller buttons separately; note both tile changes and physical effort, not just a changing gear number.
- Request a short debug log only for the specific QZ connection or control action that fails in that baseline. A missing class-app integration is not itself evidence of a Bluetooth failure.

### Why it matters

- A video player, a receiver of live fitness metrics, and a source of workout control commands have different prerequisites. QZ's local recording and gear controls do not establish that a class app can receive those metrics or send class-synchronized commands.
- QZ supports local gear controls without a receiving training app; see the [local virtual-gearing FAQ](../faq/zwift.md#can-i-use-qzs-on-screen-virtual-gear-buttons-without-zwift-click-or-running-zwift). Establishing the intended outcome avoids unnecessary pairing instructions, subscriptions, or deep captures when the request is simply to watch a class while using QZ independently.

## Resistance or incline behaves unexpectedly only when a third-party app controls the machine

### Provide first

- Confirm that resistance/incline commands issued manually in QZ work as expected.
- If a bike responds to QZ controls but not to external ERG/controllable commands, report whether QZ identifies it as a **bike or elliptical**, and screenshot **Bike Options > FTMS Bike** plus any competing model-specific selection.
- Identify which device is selected as the third-party app's **Controllable/Resistance** device.
- Identify separately which device is selected for power, cadence, speed, and heart rate.
- If virtual shifts unexpectedly change the effort during a **MyWhoosh ERG interval**, screenshot **Power Source** and **Controllable** selections and state whether the physical trainer is also paired directly as a separate power source alongside QZ.
- Give one concrete example with expected and observed values, rather than only describing the behavior as too high, too low, or delayed.

### If still unclear

- Temporarily remove unnecessary direct machine pairings from the third-party app and retest with a single control path. For the MyWhoosh ERG/gear symptom, compare one short steady ERG segment with the physical trainer removed from the extra **Power Source** role, leaving the QZ virtual trainer paired; keep QZ gain and gear settings unchanged.
- If the selected device class appears wrong, verify the advertised name and the actual QZ device handler before changing settings; for a confirmed FTMS bike, compare one restart with the correct FTMS Bike selection and record whether external ERG control changes.
- Provide a QZ debug log covering a short reproduction, including the approximate time and the command that produced the unexpected result. For an apparent lower gradient limit, include a route section crossing that limit if practical; compare the incoming FTMS simulation grade, QZ's calculated resistance, and the actual machine response. Record whether subsequent grade commands arrive at all.
- If resistance initially responds but later stops while watts/cadence continue, compare manual resistance in QZ alone beyond the usual failure time. Inspect the physical FTMS Control Point responses, including any **Control Not Permitted** result, before changing gains. If the known heart-rate isolation comparison applies, record the starting settings and follow the [bike troubleshooting FAQ](../faq/bike-troubleshooting.md#my-bike-loses-resistance-control-or-virtual-shifting-after-a-minute-but-power-and-cadence-still-work-what-should-i-check); do not infer a single HR-related cause from a multi-setting test.

### Why it matters

- Data sources and control sources are independent in many training apps. Correct metrics do not prove that commands are being sent through QZ.
- In a confirmed MyWhoosh comparison, removing the physical trainer as a separate power sensor stopped gear changes from disturbing ERG mode. Recording both pairing roles identifies a conflicting path before investigating resistance scaling.
- A bike misclassified as an elliptical can still respond to some local controls while external ERG control fails. A confirmed FTMS bike case recovered ERG response after selecting the bike profile; see the [device-compatibility FAQ](../faq/device-compatibility.md).
- A single numerical example makes scaling, rounding, lag, and conflicting-control problems much easier to distinguish in a log. In a reviewed Kinomap case, the only received grade was exactly 1% even though the rider reported a route below 1%; no lower request was present to be clamped by QZ. The rider later reported that Kinomap support acknowledged an issue on its side after an update. That confirms the external application's reported diagnosis, not a released fix or the cause of other grade-control symptoms.
- In a separate FTMS bike capture, incoming MyWhoosh gradient commands were present, but the physical bike began responding **Control Not Permitted** after initially accepting resistance commands. Continuing telemetry did not establish continued control authorization. A follow-up QZ-only test reproduced the rejection after several initially accepted manual resistance changes, while console changes continued to be reported in QZ. The heart-rate isolation comparison did not resolve that case; the newer beta remained to be tested. Do not attribute all such rejections to a receiving app or heart-rate pairing.
- A BLE Kettler Racer S iOS owner confirmed that QZ's local Target Watt tile could change the console's target with Zwift closed; connecting Zwift immediately returned the console to its minimum AUTO power target and local target changes no longer worked. Capture the selected handler, the first incoming external control request/mode transition and outgoing target before adjusting power scaling. The local test confirms a functioning power-target path, not external hill control; a shared cause with other Kettler models is not established.

## A debug log does not show the reported control or pairing failure

### Provide first

- Confirm the exact machine model and the device running QZ.
- Confirm which app is expected to send the command and which QZ virtual device is selected in that app.
- State whether QZ is already showing live metrics from the machine before the test begins.
- Describe one short action that will reproduce the problem, for example starting an ERG interval, changing resistance, or attempting to pair a controllable device.

### Controlled reproduction

1. Fully close QZ and the third-party fitness app.
2. Wake the fitness machine or console first.
3. Make sure manufacturer apps and unrelated Bluetooth fitness apps are closed so they cannot take the connection.
4. Start QZ and wait until the machine is connected and live metrics are visible.
5. Start the third-party app and pair only the QZ virtual devices required for the test.
6. Perform one clearly identifiable control action and keep the test short.
7. Stop QZ and provide the complete debug log, together with the action performed and the approximate time it happened.

On Android, a **QZ-backup-*.fit** workout recording is **not** a Bluetooth debug log. Ask for the **debug-*.log** file from the same reproduction, not a FIT export. If the file cannot be found, first ask for the Android version and a screenshot of the file manager at the phone's top-level **Documents/QZ** folder; do not assume that the app-private **Android/data** path is accessible. Check whether **Debug Log** was enabled in Experimental Settings and, if necessary, whether **Android Force Documents/QZ Folder** was selected. The exact location can vary with the Android version and QZ settings.

If a QZ option is suspected of changing the behavior, run separate short tests with the option enabled and disabled rather than changing several settings during one recording.

### Why it matters

- A log that ends before the machine connects or before the third-party app sends a command cannot show the failure being investigated. For an intermittent frozen-power report, a short successful ride is a useful baseline but cannot exclude a fault during longer sessions. Record the usual time to failure, whether it occurs in group or solo rides, and whether both QZ and the receiving app retain a nonzero reading after pedaling stops; use a non-competitive ride for reproduction where possible.
- Starting from a known state makes the connection order visible and reduces ambiguity from stale Bluetooth sessions.
- One controlled action creates a clear point in the log where the expected command can be compared with what QZ actually received and sent.
- Changing one setting at a time makes A/B logs directly comparable and helps distinguish configuration effects from intermittent connection behavior.
- In a RunnerT TR3000 case, service discovery and native speed/incline were established, but the reported local speed/incline button action and outgoing command were absent from the supplied capture. The recorded host Bluetooth name also differed from the reported tablet. A customized name can explain that mismatch, so first confirm the log came from the exact QZ host and session, not that the driver ignores controls. If needed, collect only a matched, safe unoccupied low-speed comparison with a single QZ action and physical Stop available. The remote control result remains unverified.

## Resistance levels differ between the bike and QZ

### Provide first

- Bike model, QZ version, physical console resistance range, and the minimum/maximum **Resistance** reported by QZ.
- One simultaneous example of the **Gears** tile, **Resistance** tile, bike console level, and how the pedals actually feel. Do not assume virtual gears and physical resistance are the same scale.
- Identify the **exact QZ control pressed** (**Resistance** +/− versus **Target Resistance** +/−), whether cadence/power were nonzero during the test, and whether the pedals physically became harder or easier. A changing target alone is not proof of a command to the machine.
- Whether changes originate from the bike, QZ, or the external training app, and whether the bike starts reporting metrics immediately or only after the first Gear+ / resistance command.
- Screenshot relevant FTMS Bike and model-specific resistance settings before changing any options.

### If still unclear

- Close training apps and turn off Auto Resistance. Compare a few **safe, comfortable** physical resistance levels with the values QZ displays; stop rather than forcing high resistance.
- If telemetry stays at zero until a control action, record one QZ-only startup test: pedal briefly without touching the gear buttons, then press Gear+ once. Note when metrics begin and collect a log covering both stages.
- If physical resistance stops increasing while Gears continues upward, capture a separate short log of two or three safe resistance requests. Where FTMS is used, compare the machine's advertised resistance range, the control-point responses, the reported Resistance tile, and actual physical response.
- If QZ's **Resistance** tile changes but the rider feels no change, repeat two safe, distinct Resistance +/− presses **while pedaling**; record the tile, physical effort, and the times of each press. Only then request a log spanning those presses. If available, report whether the manufacturer's app can change physical resistance on the same bike.
- Test automatic control from Zwift/MyWhoosh/ROUVY only after the QZ-only test, recording the app's Controllable pairing role separately.

### Why it matters

- A bike may advertise fewer FTMS resistance levels than its console provides; the Gears number is not proof of the Bluetooth-controlled physical level.
- A successful FTMS command response confirms protocol acceptance, not that the motor moved through the console's entire range.
- In a bike-control investigation, a log showed sent resistance commands and matching notifications while cadence and power remained zero. Identifying the tile pressed and repeating the test while pedaling was necessary to distinguish displayed acknowledgement from a physical resistance change.
- Metrics beginning only after the first control command can distinguish startup/control initialization timing from an incorrect resistance scale.
- Separating local QZ control from third-party commands distinguishes telemetry mapping, initialization, and downstream trainer-control problems.
- A FitLogic CT2601T elliptical owner reported one-step changes at lower levels, delayed feedback, larger jumps at higher levels and physical resistance increasing even when Minus was pressed. The reviewed log contains FTMS resistance target writes through the elliptical handler; a transport write does not establish safe mapping. Keep remote control disabled and use physical controls only. If safe and requested by support, record native console-only increments and decrements with QZ receiving telemetry but no outgoing control, at comfortable levels and with settled readback at each step. Compare both directions and any skipped levels; stop if the behavior is unexpected. The exact mapping and cause of the wrong-direction changes remain unverified; do not infer a fix from a FitShow profile name.

## Virtual gear numbers update but trainer resistance does not follow

### Provide first

- Trainer model, QZ version, and devices running QZ and Zwift.
- Whether QZ receives power/cadence before Zwift starts, and which device Zwift selects as Controllable/Resistance.
- Whether Click/Play is paired to Zwift or QZ; report Get Gears from Zwift and Align Gear settings.
- One shift with the gear numbers shown in both apps and the physical resistance response.

### If still unclear

- For Wahoo trainers, capture the Without Wheel Diameter Protocol setting, virtual gearing configuration, and actual drivetrain tooth counts.
- Provide a short QZ debug log with two deliberate shifts on flat terrain. Stop if resistance becomes excessive. For simulation-grade-based gearing, record the last raw grade received from the training app, the gear before/after each shift, the adjusted grade sent to the machine and its response. Include a shift while the route grade is constant to test whether QZ reapplies the adjusted target without waiting for a new external request.
- For intermittent multi-second shifting latency, record the input source (physical controller versus receiving-app button), approximate press time, QZ gear update, outgoing resistance command time and when the effort actually changes. Compare a fast and a slow reproduction using the same build and pairing; a prompt write in the log is not a measurement of physical response.
- If shifts reliably change effort but even low gears feel excessively heavy, separate gear-step size from baseline effort. In gradient-based Wahoo mode (Without Wheel Diameter Protocol), inspect the raw flat-road grade and the gear-adjusted grade at several low gears; the ordinary chainring/cog table is not the active scaling path in that mode. Record custom gear offsets and gain before proposing changes, and stop if effort is excessive. A reported configuration added progressively larger positive grade even on flat terrain; a revised custom table was proposed but not hardware-verified.
- If gear shifts work but stop at the upper gear-table limit (for example 12) and the rider wants a stationary class without a receiving simulation app, check the selected Wahoo wheel-diameter versus gradient mode and active gear table. Confirm local controller events and actual effort separately from the table limit. Compare Without Wheel Diameter Protocol as a single-setting test with seated, comfortable pedaling; the alternative mode and increased usable effort were not yet verified in the reviewed KICKR CORE class setup.

### Why it matters

- Gear display synchronization alone does not prove a control command reached the trainer.
- Controllable pairing and drivetrain scaling can fail independently. In a reviewed Kinomap case, the gear counter advanced but no revised grade was sent until a subsequent simulation request. Separately, a downhill ride supplied only positive raw grades; the gear-adjusted grade and reported resistance changed when a new request arrived. Compare incoming grade, adjusted command and actual resistance independently; a route label or high simulated speed does not establish that a negative grade reached QZ.
- In a reviewed KICKR CORE retest, the rider reported improved response and the log showed a resistance write within 0.2 seconds of the recorded shift. The earlier reported 5–8-second delay was not captured; neither its cause nor the actual motor response latency was established.
- In a confirmed KICKR comparison, both Click buttons and QZ tiles changed the gear counter and wheel-circumference commands were acknowledged, but the rider felt no change. Switching only **Without Wheel Diameter Protocol** and restarting restored the reported effort response in a QZ-only test. Compare the two supported modes before further controller troubleshooting; this does not establish that the circumference command failed at the transport layer or that gradient-based gearing is preferable for every trainer.
- A further KICKR investigation suggested that accepted gradient commands might still be ineffective while the trainer remained in a different control mode. A candidate mode-switch build restored a reported gear-effort response, but the initial load was still excessively high. The rider later confirmed restoring the trainer's default wheel-circumference setting; a comfortable baseline load was still unconfirmed. Compare QZ gear zero and the next step on flat terrain at comfortable steady cadence, retaining the selected gradient-based mode. QZ gear zero means no extra simulated grade from local gearing, not zero trainer load; a negative local gear can reduce the grade and need not equal the Zwift gear display. Record the actual baseline effort separately from gear-step size before changing gain; the proposed smaller gain had not been tested.
- A Van Rysel D500 comparison isolated working local gear-related resistance from ineffective shifts when Kinomap controlled the trainer. The [D500 Kinomap FAQ](../faq/integrations.md#can-i-use-zwift-ride-virtual-gears-with-kinomap-through-qz) records the successful nightly retest of the merged immediate grade replay correction ([PR #6355](https://github.com/cagnulein/qdomyos-zwift/pull/6355)). Upward shifts reportedly still advanced two gears at once. For the remaining double step, follow the [controller input comparison](#two-controller-buttons-shift-in-the-same-direction) and count presses, gear events and resulting control writes separately. In a subsequent support log review, two successive pressed-button notifications were identified for the double-step symptom; the recommended single-setting comparison was Buttons debouncing (see the [controller FAQ](../faq/zwift.md)). Re-run one press/release at a time with the same receiver and verify one gear event and one adjusted grade update. The debounce retest remained pending; immediate grade replay had already been confirmed. A reported 15-minute interruption on the test build is a separate trial-duration symptom.
- If local shifts still appear ineffective after the [Wahoo configuration comparison](../faq/bike-troubleshooting.md), inspect the command for each direction and the matching trainer acknowledgment before changing the control protocol again. The KICKR CORE 2 log review found accepted commands even when a single step felt ineffective; the FAQ records the subsequent successful multi-step steady-cadence test. Distinguish missing/rejected writes from accepted commands with subtle physical effect; record watts and cadence at each settled comparison point.
- For a KICKR CORE with a separate crank cadence sensor, local gear numbers changed but physical load felt incorrect; disabling **Cadence Sensor as a Bike** then left QZ searching. The owner found that **Manual Device** still selected the cadence sensor instead of the trainer. Selecting the KICKR as the main device restored connection and physical resistance response to shifts. Verify the main device selector after disabling sensor-only bike mode, then check live watts and one comfortable shift in QZ alone before reopening ROUVY. Keep the crank sensor as an accessory rather than treating it as the controllable trainer.

## Two controller buttons shift in the same direction

### Provide first

- Identify the controller model, QZ build/platform, and whether one controller or a left/right pair is connected. State whether the controller is paired to QZ or directly to the training app.
- Press and release each button separately and report its physical label, the QZ Gears value before and after, and whether the trainer's effort changes. Compare with QZ's on-screen gear up/down controls before changing trainer settings.
- Report the assigned action for each affected button in QZ's controller settings, including any swap option. A setting named **Right Shifter Down (RS2)** identifies an input; it does not guarantee that its selected action is **Gear Down**.
- If one press changes two gears or one direction is missing, identify whether QZ or Zwift owns the gear counter, whether **Get Gears from Zwift** is enabled, and whether both apps have direct controller pairings. Compare the QZ and game gear counters for a single press, and record the debouncing and right-controller-only settings.

### If still unclear

- Send a cropped screenshot of the affected button assignments. For a test build with a single-controller option, include that option's value and the exact installed build; do not assume the same button routing exists in every release.
- Capture a short QZ debug log spanning controller connection and one separate press/release of each affected button, with approximate action times. Support should compare detected inputs, saved assignments, and resulting gear changes before investigating trainer resistance commands.
- After an assignment change, restart QZ and repeat the same two-button test without other settings changes. If the problem occurs only after idle, report immediate behavior and behavior after waking the controller separately.

### Why it matters

- Distinct detected buttons can deliberately map to the same action. Current QZ shifter settings expose **Disabled**, **Gear Up**, and **Gear Down** independently; an input's name alone is not evidence of its configured direction.
- In a confirmed support test, both inputs were detected but both assigned to Gear Up. Checking the assignments narrowed the issue before further pairing or trainer-control investigation. This does not establish that every controller model or release uses the same input mapping.
- Correct gear direction in QZ and physical resistance response are separate checkpoints. If the gear number changes correctly but effort does not, continue with the [trainer resistance intake](#virtual-gear-numbers-update-but-trainer-resistance-does-not-follow).

## Gradient-controlled accessory does not follow route grade

### Provide first

- Accessory model, receiving training app, QZ version, and device topology.
- Whether manual incline control from QZ works, and one comparison of route grade, QZ incline tile, and physical movement.
- Which virtual device is selected as Controllable, and any accessory-specific gain setting.
- Report the training app's own gradient intensity or realism setting (including whether it is 0%), separate from QZ's gain.

### If still unclear

- Capture a short QZ log across a clear grade transition, with approximate times and values.
- If the app's gradient setting was zero, repeat the same short route section with a nonzero setting before collecting a second log.
- Compare incoming simulation requests with outgoing accessory commands; vary one setting at a time.
- If the physical machine is already controlled by QZ over Wi-Fi, distinguish that link from the receiving app's Wi-Fi/DIRCON connection to QZ. Compare the same gentle route transition using only the app-to-QZ Bluetooth transport instead, leaving the machine connection unchanged. In a reviewed Incyclist case the Wi-Fi session requested control but supplied no changing grade; incline movement was reported restored after the Bluetooth comparison.
- For MyWhoosh running on a treadmill without a motorized incline, first verify whether incoming grade requests actually change in the failing free run or workout mode, independently of physical incline feedback and the Target Incline tile. Note the pairing roles, gradient setting, exact build and matching log times. If the file ends before the reported hill, locate the correct same-session log rather than interpreting the missing interval as a zero-grade command. Reducing only the virtual speed sent to the game is a different requested feature from changing the physical belt speed to simulate incline; do not enable physical speed compensation to test virtual-only behavior.

### Why it matters

- Absent grade requests and incorrectly scaled commands look similar at the accessory but require different investigation.
- An app-level gradient setting of zero can suppress grade changes before QZ receives them. In a confirmed case, increasing the MyWhoosh gradient setting restored QZ incline updates and Elite Rizer movement.
- A treadmill test with MyWhoosh showed both upstream gradient scaling and hardware quantization: the grade received by QZ was roughly half the displayed route grade, while outgoing commands followed the treadmill's whole-percentage-point steps. After changing MyWhoosh's Gradient setting to 100%, the user confirmed physical incline tracking. Compare displayed route grade, received simulation grade, outgoing rounded target and actual incline separately; rounding alone cannot explain a large upstream scaling difference.
- A fixed-incline treadmill owner reported that the MyWhoosh free-run route grade changed while QZ Target Incline stayed at 1%, including with an experimental iOS build. Support found that the supplied log ended before the reported grade changes. A later matching timed capture reportedly showed received Bluetooth commands but QZ decoded zero gradient throughout the observed hills. The second test's free-run versus workout mode was not yet confirmed, and comparing the raw command field against the decoder was still needed; this is not proof that MyWhoosh intentionally sent zero. Simulate Inclination with Speed was enabled and support requested disabling it for the virtual-only goal. No virtual-speed mapping or grade correction had yet been verified.
- A further matched iOS MyWhoosh capture reportedly continued to decode zero for every Wahoo Run gradient command at marked nonzero route grades, with Simulate Inclination with Speed now off. Check the actual MyWhoosh Gradient setting against the [existing gradient FAQ](../faq/mywhoosh.md) before requesting another build or ride; that setting was not yet confirmed for this case. If already at 100%, compare the raw received grade fields and decoding on the same build and route before changing QZ gain. This remains a zero decoded grade observation, not proof of an intentional sender-side zero.
- The same fixed-incline treadmill owner subsequently confirmed MyWhoosh Gradient was already 100% in a free run, whereas Zwift free run updated Target Incline after enabling Zwift account integration. Support identified changing grade via the Zwift API while Bluetooth grade still decoded to zero in that successful Zwift comparison. Distinguish the API and Bluetooth sources; success in Zwift does not verify its BLE grade decoder or the MyWhoosh path. The latest MyWhoosh file omitted the actual workout, so obtain a matched trace containing the complete grade messages before inferring their values. Added diagnostics and the virtual-only grade handling remained unverified.
- The [MyWhoosh FAQ](../faq/mywhoosh.md) records the newer build's confirmed route-grade tracking on a fixed-incline treadmill, including downhill values; the earlier cause was not isolated. A separate experimental, default-off **Reduce Virtual Speed Uphill** candidate was tested with **Simulate Inclination with Speed** off for virtual-only speed reduction. The owner confirmed that physical belt speed and QZ speed remained constant while MyWhoosh's received speed decreased progressively uphill and returned to the unmodified value downhill, with no downhill speed bonus. Compare actual belt speed, QZ grade and the receiver's reported speed together; this verifies the tested virtual-only mapping, not absolute distance accuracy, every receiver or stable-store availability. Stop if belt behavior is unexpected.

## The training app sees QZ, but a pairing role is unavailable or the connection fails

### Provide first

- Name the receiving app and its version; identify the devices and operating systems running QZ and the receiving app. **Explicitly state whether both apps run on the same device.**
- Confirm which live metrics work inside QZ before opening the receiving app.
- Provide a screenshot of the receiving app's pairing screen, including which role (Power, Speed, Cadence, or Controllable) is greyed out, fails to connect, or is paired to a different device.
- Identify the exact advertised virtual trainer name, and whether the receiving app connects to QZ over Bluetooth or Wi-Fi.

### If still unclear

- On a two-device setup, check that QZ remains open and the receiving device is scanning for QZ's virtual trainer, not the physical machine. Record whether discovery succeeds but pairing fails.
- For a supported network connection, confirm that the devices share the same local network and report the QZ virtual-device/DIRCON settings; compare Bluetooth and network discovery separately.
- Remove stale pairing entries in the receiving app and retry one role at a time, without connecting the physical trainer directly to that app. Record which role becomes selectable.
- If QZ and the receiving app are on the **same phone or tablet**, establish whether that specific app supports QZ's same-device connection method before requesting Bluetooth logs or asking the user to change virtual profiles.
- Request a short QZ debug log only after the topology, transport, and failing pairing role are known.
- For MyWhoosh running, check QZ's elapsed time after QZ Start, the actual paired role (Run Speed versus Cadence), Treadmill as a Bike and Garmin Bluetooth Sensor. If the machine is already delivering speed, compare one virtual-profile change at a time and re-pair the receiving app after restart. A reviewed treadmill case first restored QZ's session timer, then speed after disabling Treadmill as a Bike, and subsequently Run Speed pairing after disabling Garmin Bluetooth Sensor. Physical incline was a separate verified test; see [gradient intake](#gradient-controlled-accessory-does-not-follow-route-grade).

### Why it matters

- Seeing a virtual trainer in a device list does not prove the receiving app can connect to it or expose it for the required sensor/control role.
- Same-device integration is app-specific; instructions intended for a second phone, PC, or tablet can be inapplicable when both apps run on one Android device.
- Separating discovery, pairing, and controllable-role selection avoids treating a transport limitation as a physical-bike or virtual-gearing failure.
- If adding HR causes previously valid watts to disappear, compare the pairing-role screenshots before and after the change. The [iOS FAQ](../faq/ios.md) records the same-device case and correct virtual-device roles; check actual HR inside QZ first, then change only the receiving app's Heart Rate role and verify that Power/Cadence/Controllable remain unchanged. Live HR alongside the restored power source remained unverified.

## Virtual gears affect resistance only after the training app connects

### Provide first

- Trainer model, QZ build, receiving app, and whether the gear tile changes before and after pairing the receiving app.
- Exact startup sequence: controller unlock/pairing, QZ launch, receiving-app pairing, ride start, and the first Gear + / Gear - press.
- Whether the physical resistance changes on a flat route when shifting **only after** the receiving app has fully connected.

### If still unclear

- Repeat one short ride without pressing any gear buttons until the receiving app has connected to QZ and started the activity. Compare with a separate ride where shifting occurs before that connection.
- Record whether the receiving app needed a cached trainer entry removed and paired again, and whether the result survives the next launch.
- Capture a QZ debug log of each sequence with the first shift timestamp, and note whether the virtual gear tile changes while physical resistance stays constant.

### Why it matters

- A confirmed comparison restored physical gear response when shifts were delayed until after Kinomap had connected. This distinguishes controller input failure from a timing/state problem in the virtual-trainer control path.
- Cached trainer pairings and early gear changes can produce similar symptoms but should be tested independently.


## Trainer resistance buttons work, but a separate controller does not update QZ gears

### Provide first

- Identify the **trainer model**, **controller model** (for example, ThinkRider VS200), QZ platform, and **exact installed QZ version/build**. Include a screenshot showing the controller option enabled under **Accessories**.
- Ask whether the controller is currently paired or connected to the manufacturer's utility or another app. For one QZ-only test, disconnect it there, power on the trainer, wake the controller with a button press, and launch QZ **before** opening the receiving training app. Record whether the Gears tile now follows +/− presses.
- Explain the connection topology: is the controller paired **directly with the trainer**, with **QZ**, or with another app? State whether the controller was awake **before QZ started**.
- With QZ showing live trainer power/cadence, press **+** and **−** once each. Report separately whether the trainer's **physical resistance** changes and whether QZ's **Gears** tile changes.

### If still unclear

- Fully close QZ, wake the controller and trainer, then restart QZ. Repeat two deliberate button presses and note their approximate times. Do not change other settings during this test.
- Provide a **QZ debug log from startup through both button presses**, not only a log showing the trainer connected. If the controller is absent from the log, supply an **nRF Connect scan screenshot** showing its advertised name while awake; if visible, include the advertised services (for the VS200 handler, service **0xFEA0**).
- For a connected Zwift Ride/Click pair, report the firmware of each controller, LED state, whether QZ's on-screen gear changes produce vibration, and whether physical button presses generate input notifications. If applicable, compare the [full Zwift handshake procedure](../faq/zwift.md#zwift-click-v2-disconnects-or-freezes-about-one-minute-after-qz-connects-on-ios-what-should-i-try) with a QZ-only test afterward; successful Companion discovery is not equivalent to this procedure.
- If QZ connects to the controller but does not update gears, preserve the log around its notification subscription and button presses; for the VS200, QZ expects notifications on characteristic **0xFEA1**. Avoid collecting unrelated trainer resistance logs until controller input is established.

### Why it matters

- A trainer may react to buttons through its **own controller link** even when QZ never discovers that controller. A trainer connection and working resistance do not prove that QZ receives button events.
- In a confirmed VS200 case, the controller was occupied by the manufacturer's utility and absent from QZ discovery logs; disconnecting it from that utility, waking it before QZ startup, and opening the training app afterward restored gear updates. This is a discovery/topology check, not a trainer-resistance calibration.
- QZ handles VS200 button notifications through a **separate Bluetooth controller path**. Its debug output distinguishes device discovery, connection, service subscription, and actual shift-up/shift-down events. In a support capture, the trainer appeared but neither the controller nor its button events did; confirming the controller's wake/startup state was the next useful check.
- The installed build and the precise point at which the signal disappears distinguish unsupported/older behavior, discovery timing, and notification parsing without guessing at a resistance-scaling problem. A confirmed Zwift Ride pair with solid blue LEDs and working vibration still lacked reliable physical-button input until the full Zwift handshake was completed. This does not establish a general firmware incompatibility.

## Zwift Click buttons appear connected but do not change gears or the local ERG target

### Provide first

- Identify the controller version (**Click v1 or Click v2**), trainer model, QZ device/OS, and the **installed QZ build** (release, beta, or test build).
- State **which app owns the Click connection**: QZ directly, or Zwift with QZ receiving gear changes. Include the values of **Accessories > Zwift Click** and **Zwift Options > Get Gears from Zwift**.
- Before opening QZ, wake the Click and report whether its LEDs blink; after QZ starts, report whether the LEDs become steady or continue blinking. Describe the LED behavior rather than assuming it proves button input.
- Press a button and state **which QZ value changes**, if any: the **Gears** tile, the **Target Power (T.Power)** tile, or neither. Distinguish an unchanged tile from a changing tile with no physical trainer response.
- For standalone ERG control, confirm that the target was set above zero in QZ and that no external training app was controlling the target.

### If still unclear

- For Click v2, identify whether the initial pairing/unlock was performed in the **full Zwift app** or only in Zwift Companion, and whether the problem occurs immediately or after about a minute. Refer to the [Zwift/Click FAQ](../faq/zwift.md) for the known handshake procedure; do not repeat the full procedure in intake requests.
- Repeat a short controlled test with only the intended controller owner connected. Note the LED state and QZ tile values before and after two deliberate presses.
- If button input still does not reach QZ, provide a debug log from startup through those presses, with approximate timestamps. If QZ changes the gear number but trainer resistance does not follow, continue with the existing **Virtual gear numbers update but trainer resistance does not follow** guide above.
- If deliberate on-screen shifts work but physical presses are present in the debug log without local gear changes, check **OpenBikeControl** and **Override Local Gear Changes** (translated labels vary), then whether a client is connected. For an intended QZ-only test, use the local-gear configuration in the [MyWhoosh/Click FAQ](../faq/mywhoosh.md#zwift-click--click-v2-is-connected-to-qz-but-it-does-not-change-gears-in-mywhoosh-what-should-i-check), then compare deliberate up/down presses with the client disconnected. Do not use that configuration for MyWhoosh-owned virtual gearing.
- If only the first press after several idle minutes fails, distinguish controller wake-up from failure of every subsequent shift. Compare consecutive deliberate presses after waking the controller and note the LED and QZ Gears tile. One owner confirmed otherwise working Click v2 shifts with a missed first press after inactivity; idle/wake is plausible, not proof that every dropped press is normal.
- If the trainer connects but the Click is absent from QZ's scan, compare an independent BLE scan with QZ's scan-start, scan-stop and Click-advertisement events. Use the [confirmed early-wake comparison](../faq/zwift.md#qz-finds-my-trainer-but-not-zwift-click-v2-can-the-timing-of-the-bluetooth-scan-matter) before requesting a controller protocol trace. Distinguish an absent advertisement, a scan ending before wake-up, connection and actual button input.

### Why it matters

- The LED transition helps narrow down **discovery/pairing**, but only a changing QZ tile establishes that button input reached the intended control path.
- Click ownership differs between direct QZ control and **Get Gears from Zwift**; mixing them can obscure whether QZ should receive Bluetooth button events or virtual gear updates.
- In a confirmed Android test, standalone Click v2 ERG target changes worked in the beta but not in the previously installed release. Checking the exact running build avoids misdiagnosing a missing feature as a controller connection failure.
- A reviewed standalone test showed notifications from both Click controllers while physical presses were routed to OpenBikeControl with no connected client. On-screen gear buttons still worked. This points to input routing, not missing Bluetooth button notifications; the standalone configuration retest remained pending.
- A KICKR CORE 2 Android owner confirmed local gear changes after this early-wake comparison. Support reported the prior scan had ended shortly after selecting the trainer; the independent scanner saw the controller. This confirms the tested scan-timing workaround, not a fixed scan duration across every build, a driver defect or sustained dual-controller reliability.

## A training app disconnects partway through a previously working session

### Provide first

- Fitness machine model, QZ version and platform, receiving app and version, and which device runs each app.
- At the moment of disconnection, do QZ's live speed/power/cadence tiles also freeze or fall to zero, or do they continue updating while only the receiving app loses the connection? If the receiving app later reports less distance or time than QZ, record whether its values stop advancing during the gap.
- Record the receiving app's **exact error message and time to failure** (for example, an incompatibility warning after about 30 seconds). For treadmill integrations such as Runna, state separately whether **speed** commands and **incline** commands work during the initial connected period.
- Does the connection recover on its own, after re-pairing in the receiving app, or only after fully restarting QZ?
- Was QZ in the foreground with the screen awake, or in the background or with the screen locked?
- Provide the phone/tablet models and OS versions, whether headphones or a watch/HR monitor were connected, and whether screen casting or AirPlay was in use. On Android, also report background/battery restrictions. These are observations, not evidence by themselves of radio interference.

### If still unclear

- If QZ metrics also stop, compare one ride with QZ alone in the foreground and the screen awake, with optional Bluetooth accessories disconnected. Then restore the receiving app and accessories one at a time, recording which change first reproduces the failure.
- Confirm that no manufacturer app or second phone is also connected directly to the physical machine. Record whether the receiving app uses QZ's virtual Bluetooth device or a network connection.
- Capture one QZ debug log that includes a disconnection, and provide the approximate elapsed time of the failure and whether the QZ metrics stopped. Keep the test configuration unchanged.
- If QZ continues to receive live metrics, capture the receiving app's pairing/disconnection screen and retry its virtual-device connection separately before changing machine-specific settings. If discovery does not recover after forgetting the virtual trainer, record whether fully closing and restarting QZ restores advertising. For a two-phone setup, a later controlled comparison can swap the QZ and receiving-app hosts, then substitute one host at a time if available; keep the machine and other settings unchanged and identify the role of each phone in each log. This is an isolation test, not a universal workaround. In a subsequent two-phone bike report, changing host roles was followed by several rides without the previous connection dropouts, although one app crash still occurred. Record each device's role, OS/build and number of successful sessions; the observation does not identify a specific Android Bluetooth defect.
- For a session with missing distance or time in the receiving app, also provide QZ's original FIT recording and the receiving app's workout summary from that **same session**, including units and approximate interruption/recovery times. Compare the QZ recording against the external summary and the QZ debug log's virtual link/subscription events before changing sensor settings. Share files privately. A FIT file supplements, but does not replace, the debug log.
- If the receiving app initially controls speed but later rejects the virtual treadmill, record the QZ build source and version, the FTMS treadmill selection, and whether QZ's **own** speed/incline buttons still control the machine after the warning. Capture one timed debug log spanning the warning.
- For repeated physical BLE link loss on one phone, compare the same machine with QZ on another phone and with a compatible reference app connected directly on the affected phone, with QZ completely closed. If an Android bug report with Bluetooth HCI events is available, compare the link-layer disconnect reason and last successful telemetry/command acknowledgment with the QZ log. Do not repeat already-negative Wi-Fi or scanning-setting tests; keep the treadmill stationary for intentional disconnect tests.
- If the trainer and receiving app recover but an external power meter does not, identify each source separately before and after the interruption. On a stationary bike with no load changes, compare a brief host-Bluetooth off/on cycle with the network-based receiving app left paired, noting actual post-reconnect power, cadence and HR per source. Record whether the power meter resumes only after a full QZ restart. A reviewed case recovered trainer/HR and MyWhoosh Direct Connect but not external power-meter data; a candidate reinitialization fix had not yet been verified on hardware.
- For a bike/trainer setup with a receiving app connected over BLE, isolate a physical-trainer-only interruption while leaving both hosts' Bluetooth radios on, QZ running and the original virtual trainer selected. First verify live metrics, then use a safe stationary trainer interruption if needed and observe the receiver connection and each sensor as the trainer recovers; do not manually forget or re-pair during this test. Test host-radio loss separately: switching off Bluetooth on the QZ host disconnects both the physical and virtual links, so it cannot establish continuity of the original connection.

### Why it matters

- If QZ metrics stop, investigate the physical machine-to-QZ connection; if QZ metrics continue, investigate the QZ-to-training-app link instead.
- Foreground state, competing connections, recovery behavior, and a timestamped log distinguish intermittent Bluetooth loss from downstream virtual-device or app lifecycle problems.
- A QZ-only baseline isolates incoming machine telemetry from the receiving-app connection; testing accessories separately avoids assuming they cause Bluetooth interference.
- In a reported multi-minute session, resistance and incline worked until intermittent disconnects; checking QZ's own tiles established that the physical machine connection, not just the receiving app's pairing, had dropped.
- In a separate treadmill-to-training-app case, the virtual Bluetooth subscriptions were interrupted while QZ continued to receive speed/distance and record a complete FIT workout. Comparing the two recordings isolated the loss to the downstream link; it did not establish why that link disconnected.
- In a Domyos T900D case (#6335), the reported HCI disconnect reason was Link Layer Response Timeout (`0x22`), despite recent successful telemetry and command acknowledgments. The same Pixel reproduced the drops in Kinomap connected directly with QZ closed; a Galaxy A53 running QZ was stable. Turning off Wi-Fi did not help. This narrows the issue to the shared phone/machine link, not a proven fault in either component or a QZ-only defect.
- Follow-up Android radio-recovery tests showed a difference between DIRCON and virtual BLE: one DIRCON test recovered, one virtual BLE host crashed during the interruption, and another virtual BLE test appeared to recover everything except the selected external power meter. A candidate build added handling for queued notifications after Bluetooth-service failure and bounded recovery attempts for the selected meter without substituting a different sensor. The owner reported no crash on one retest and apparent rediscovery of physical sources, but the receiving app could not reconnect. Confirm live readings for each recovered sensor, receiver connection/subscriptions and whether manual re-pairing was needed. A changed advertised name/address and complete recovery were not established.
- The latest follow-up confirmed that the earlier virtual-device retest actually used BLE, not DIRCON: the trainer and selected power meter recovered in QZ, while the rider had manually removed/reselected the QZ device in MyWhoosh at the later subscription. Another test likewise required manual reconnection after physical sources recovered. Rebuilding the virtual peripheral is distinct from restoring its existing connection identity; a candidate now preserves the original application-level virtual endpoint while rebinding the recovered physical trainer. In a subsequent Android Saris trainer-only power interruption with host radios left on, the owner confirmed that QZ recovered the physical trainer and continued transmitting over the existing MyWhoosh BLE connection without manual pairing; the support log analysis reported incoming control requests during the gap. A separate host-radio off/on test still left the virtual device undiscoverable in MyWhoosh despite QZ recovering its physical connections. These are different failure boundaries: the trainer-only recovery is hardware-confirmed for that setup, while automatic recovery after host-radio loss, OS-level address continuity and independent recovery of every accessory remain unverified. Track receiver subscriptions and changing live values without removing the pairing first; record any manual reconnect separately.
- In a Domyos EL900/iOS report, the owner confirmed that local QZ metrics matched the console while Kinomap received intermittent data and Zwift none. Support's log review identified the same elliptical selected under both FTMS Elliptical and FTMS Treadmill, two active physical handlers and two virtual devices. Compare a restart with both unintended forced selectors cleared when the dedicated Domyos handler is available, then verify only one physical acquisition path and re-pair the intended virtual running role in each receiver separately. The stability retest remained pending; duplicate handlers are a diagnostic lead, not a proven cause.
- In a Domyos bike report with QZ running standalone, the physical console itself reset and the rider saw a resistance change. Support reported live telemetry immediately before console writes failed and Android reported a disconnected controller, with no QZ request for the reset resistance level in the reviewed interval. Record whether the console resets, the headset/accessory connection order, virtual-device state and the last valid write/readback before assuming QZ intentionally commanded the change. The **Fix Calories/Km to Console** comparison was suggested based on an earlier model report because it changes console-display encoding; the current case had virtual Bluetooth disabled and the setting off. Neither accessory interference nor the setting correction was proven for this setup.
- A Domyos bike Android comparison with different combinations of earbuds/watch and accessory connection timing produced write-queue timeouts and disconnects in multiple captures. The rider reported better but not consistently successful operation without the earbuds. Compare queued display updates, write completions/timeouts, physical link state and accessory timing in matching logs, rather than assuming radio interference is the sole cause. A candidate coalesces outdated display writes and serializes them against completion; its actual accessory coexistence and hardware recovery were unconfirmed.
- An iOS PiP/ROUVY follow-up on the intended Bluetooth-recovery build reported that local trainer load, gear and HR could still work after ROUVY stopped showing metrics. Support identified an iOS Bluetooth-system reset, subsequent virtual re-advertising and a separate HR strap disconnect, while native trainer power continued. Match the time of permanent receiver failure to each event; re-advertising or a displayed connection does not establish resumed subscriptions or live delivery. Compare QZ local metrics with virtual Bluetooth disabled and, separately, direct receiver connections without QZ using the same accessories; the cause of the reset and automatic receiver recovery are not confirmed.
- A NordicTrack embedded-console report described BitGym stopping after several minutes on multiple equipment types while QZ's own metrics continued updating; on the AirGlide 16i, the experimental local iFIT gRPC path had restored live acquisition. First compare the same receiving tablet with a second compatible app on one machine, with the first app fully closed, keeping QZ settings unchanged. Capture startup through the receiver warning and continued local motion; a receiver's inactivity warning is not evidence that BLE disconnected. If both receivers fail similarly, investigate the common virtual path first; if only one fails, focus on that receiver's subscription/interpretation. The comparison and underlying cause remain pending.

## Virtual gears repeatedly shift down while pedaling despite manual gear changes

### Provide first

- Trainer model, QZ version, connected controller (for example, Zwift Ride/Click), and whether the Gears tile changes when the rider presses a manual shift button.
- Report whether the gear immediately returns toward the easiest gear **only while pedaling** or also while stopped, plus the approximate cadence at which it happens.
- Screenshot **Automatic Virtual Shifting** enablement, the selected shifting profile, and that profile's **gear-down cadence threshold** and **time below threshold**. Do not assume that a controller vibration means the controller itself initiated the downshift.

### If still unclear

- Compare one short test with Automatic Virtual Shifting enabled against another with it disabled, leaving the trainer and controller pairing unchanged. Note the physical resistance and gear tile after one manual upshift in each test.
- Provide a QZ debug log spanning a few seconds of pedaling and one deliberate manual shift. Include cadence, approximate time, gear number, and whether a controller vibration repeats.
- If automatic shifting is intended, report the cadence thresholds and delay for the active profile rather than changing several values simultaneously.

### Why it matters

- QZ implements automatic virtual shifting using cadence thresholds and delays. Cadence persistently below the downshift threshold can cause repeated automatic downshift attempts even when manual controls work.
- In a confirmed case, cadence around **30–37 RPM** was below the configured **65 RPM / 2-second** downshift rule, explaining repeated returns to gear 1 and controller vibration. The diagnostic distinction is automatic shifting versus lost controller input; the [bike troubleshooting FAQ](../faq/bike-troubleshooting.md) covers the corresponding configuration.
- The [bike troubleshooting FAQ](../faq/bike-troubleshooting.md) documents a Domyos EB 520 B report of restored physical resistance after disabling automatic shifting. The subsequent same-phone MyWhoosh pairing was unsuccessful. In intake, distinguish restored local physical control from actual remote terrain control and from a firmware restriction; the initial report alone did not establish the latter.
- A Reebok i-Bike report progressed from an incorrect device type to working live bike metrics and a virtual Wahoo KICKR pairing in Zwift. Support later identified repeated automatic downshifts and Auto Resistance being turned off in the session. Record both settings and the actual installed build; test a single control path with Automatic Virtual Shifting disabled and Auto Resistance active. The owner had not installed the suggested beta or confirmed hill response. Do not require manual Inclination/Resistance tile presses in a free-ride automatic-control test, and do not infer a firmware limit from a displayed gear or resistance of one.

## Runna reports a treadmill incompatibility warning despite speed control working

### Provide first

- Identify the treadmill, QZ version/platform, Runna version, and the device running each app.
- Before starting Runna, confirm that the treadmill's speed and distance update in QZ. Then report **QZ's own elapsed workout timer and paused/running state** while the belt is moving; do not substitute the treadmill console's timer.
- Record the exact Runna warning and **which workout transition** triggers it (initial start, about 30 seconds later, warm-up to interval, or a speed/incline step). State whether speed and incline commands still reach the treadmill while the warning is visible.
- State the startup order: treadmill powered on, QZ connected, QZ workout started, belt moving, Runna paired, Runna workout started.

### If still unclear

- At a safe, low speed, compare one short session where QZ's workout timer is confirmed advancing **before** Runna begins. Check again at the first automatic speed change or warm-up transition; do not alter other options.
- Supply a screenshot showing QZ elapsed time and the Runna warning or workout stage, plus a QZ debug log spanning startup and the failing transition. Include approximate timestamps and whether QZ reports a paused session.
- If QZ elapsed time remains at zero while speed/distance advance, investigate QZ session state before interpreting Runna's warning as a failed treadmill command. If the timer advances but the warning persists, compare incoming Runna control requests and QZ's physical treadmill responses.

### Why it matters

- A moving belt and successful speed commands do not prove that QZ's workout session is running. A paused/zero-time QZ session can coexist with live distance and control traffic.
- In a reproduced Runna investigation, QZ received speed/incline commands while its workout timer stayed at zero; a subsequent test starting QZ's workout first produced advancing elapsed time and working Runna control. Capturing the workout transition and session state narrows the failure without requesting unrelated settings.

## ROUVY or another virtual ride continues moving when the rider stops pedaling

### Provide first

- Exact bike/trainer model, QZ build and platform, and the receiving app/version. State whether both apps run on one device or on separate devices.
- While **not pedaling**, report the simultaneous **Cadence, Power, and Speed** values shown in QZ and whether the receiving app's avatar/video continues moving. Repeat briefly while pedaling normally; report which values change.
- Screenshot the receiving app's paired **Power**, **Cadence**, **Speed**, and **Controllable** sources, and whether any source points directly to the physical bike rather than QZ.
- Clarify whether the issue is motion at zero **cadence**, zero **power**, or both; these are not interchangeable observations.

### If still unclear

- With the receiving app closed, repeat a short QZ-only test alternating stationary and gentle pedaling, noting the times and whether any metrics remain nonzero after stopping.
- Reopen the receiving app with only the intended QZ virtual trainer paired and repeat the same stop/start sequence. Record whether the virtual ride moves despite QZ showing zero power, or whether QZ itself continues reporting nonzero telemetry.
- If the behavior remains unexplained, provide a QZ debug log covering both transitions and the pairing screen; include approximate timestamps. Avoid changing several sensor or simulation settings at once.

### Why it matters

- A video that advances while stationary does not by itself prove a QZ control or Bluetooth failure. The source of the speed/power signal must be identified before choosing a remedy.
- Comparing QZ's live values with the receiving app's pairing roles separates stale or unexpected physical-machine telemetry from an independently selected sensor or receiving-app motion behavior.
- A stop/start comparison is more informative than an average-speed screenshot, especially when QZ and the receiving app run on the same Android device.

## Another app controls the machine correctly, but QZ cannot reproduce the same behavior

### Provide first

- Identify the exact equipment model, advertised Bluetooth name, firmware if known, QZ build and the reference app that works. Distinguish working telemetry from actual physical control.
- Report the operation that works in the reference app but fails in QZ (increase and decrease resistance, incline, or a target-power interval). For cycling, specify whether it was a normal free ride, virtual shifting or a structured ERG workout; do not infer the wire protocol from the mode name.
- With only one app connected at a time, report a short comparable test in each app, including expected and actual physical response in both directions and whether metrics remain live.

### If still unclear

- Send a QZ debug log of the failed operation with the approximate times of the actions.
- Only when support needs protocol-level evidence, provide a short Bluetooth capture of the **working** app, starting before pairing and covering the same actions in both directions. On Android, see the Bluetooth HCI snoop log instructions in the [supported devices guide](../20_supported_devices_and_applications.md). If only iOS is available, report that before attempting a capture so support can request an appropriate Bluetooth diagnostic. Share captures privately and limit the recording to the necessary test.
- Label the app, version, ride mode, action order and approximate timestamps of the capture. Use comfortable resistance or safe small adjustments; stop if the equipment behaves unexpectedly.
- Verify that an Android bug report actually contains Bluetooth HCI packet records for the reference-app session before interpreting its command sequence. The logging option being enabled and Bluetooth status appearing in the report do not guarantee that the packet capture is present. If a second report already exists, check it privately before requesting another test; do not ask the owner to publish the complete archive.

### Why it matters

- A successful connection or an acknowledged command does not establish that physical control works. A reference capture can distinguish an unsupported command format from incorrect scaling or a different control path.
- In a reviewed comparison, a reference app used target-power commands even during a normal free ride and the machine responded in both directions, while the other control path could not reliably decrease resistance. Asking the actual ride mode was necessary to interpret the trace.
- A working-app capture also helped investigate a proprietary device without Android access. Neither example implies that all machines use the same commands or that a new driver is already validated.
- A Technogym MyCycling trainer owner confirmed physical resistance changes in the manufacturer's app but not initially in QZ alone. The support review of the Android report found HCI logging enabled but no actual packet records. Later testing initially exercised Inclination +/- rather than Resistance +/-; confirm the exact tile, exit edit mode and compare the corresponding request stream before interpreting a failed manual-resistance test. With the Resistance controls, the owner reported a possible change in effort but no clear changing number, and on a MyWhoosh ride reported a load that felt much too small for the displayed grade. This is partial subjective evidence, not a calibrated physical response. A candidate grade-conversion change was supplied; the reference sequence, correct scaling and reliable response remain unverified.
- A Domyos EL900 contributor reported physical resistance and incline movement on a locally patched Linux build. The investigation distinguished an overfilled periodic display/status write queue from motor writes interrupted before their replies, plus a level mapping/step mismatch. For this symptom compare the requested level, queue delay, matching motor-specific response and actual console movement; a generic status notification is not a motor acknowledgment. Check actual model/range and use isolated small changes, not repeated queued commands. The separate optional EL900 adaptation with matching motor replies subsequently received a successful full-workout report on iPad TestFlight with the EL900-specific option enabled and was merged into master. That confirms the tested mobile control path, not other Domyos revisions, automatic workout-end physical Stop or third-party receiver stability.

## Steering works in the game, but the same buttons cannot select a route at a junction

### Provide first

- QZ build/platform, receiving app and version, and whether its OpenBikeControl/MyWhoosh Link connection is active.
- Identify the exact physical button or QZ tile used, and distinguish lateral steering during a ride from choosing a direction at a junction. State whether each left/right action works in its intended context.
- If testing separate navigation tiles, report whether they are visible and enabled in the installed build, and whether a press and release produce one selection rather than repeated input.

### If still unclear

- Test steering left/right on an ordinary ride and navigation left/right at a route-selection prompt, using the supported controls separately. Keep the existing working pairing and gearing configuration unchanged.
- Capture a short QZ debug log spanning deliberate press/release events, their approximate times, and the corresponding game response. Check the actual OpenBikeControl TCP client connection state at those times as well as which steering or navigation action was generated. If the log reports no connected clients, verify the controller pairing in the game and retry before diagnosing action encoding. A functioning virtual trainer connection alone does not establish button-event delivery.
- Record the receiving app's controller pairing order, including Bluetooth enablement and the network discovery result. If it supports both a Bluetooth controller path and OpenBikeControl over TCP, verify which path remains active after the trainer metrics are paired; a discovery icon or cached controller entry is not proof of TCP delivery. If available, compare navigation using an independent compatible OpenBikeControl controller with QZ closed, changing no other game settings.
- When comparing an experimental implementation, verify the installed revision and retest the previously working steering behavior as well as junction selection. Do not assume sending both actions together is supported by the receiving app.

### Why it matters

- QZ's OpenBikeControl implementation defines separate navigation and steering actions. Moving the rider laterally is not evidence that the game received a route-selection command.
- A reviewed MyWhoosh test confirmed working steering while junction choices did not respond. Independent navigation tiles were supplied in a test build. A subsequent log showed distinct press/release events but zero connected OpenBikeControl TCP clients; it did not confirm delivery to the game or successful junction selection.

## MyWhoosh and QZ show different gears, or a single shift jumps several gears

### Provide first

- QZ build/platform, MyWhoosh platform, trainer/controller models, exact starting gear shown by each app, and whether physical effort follows each shift.
- Report whether the MyWhoosh Device Connection OpenBikeControl icon is active separately from the virtual trainer pairing, and record QZ's OpenBikeControl, Override Local Gear Changes, Align Gear, Gear Startup Value, Gear Gain/Offset and debouncing settings.
- Compare one deliberate press/release of each controller button with an on-screen QZ gear change. Record the change in each gear counter, and whether a mismatch begins immediately, after reconnecting, or only partway through a ride. A controller LED alone is not evidence that input is absent.

### If still unclear

- With both applications fully closed, restart QZ first and reconnect MyWhoosh's OpenBikeControl explicitly. Verify that the client remains connected during the ride. Compare a short free ride with the two startup gear values matched if possible, keeping gain/offset unchanged for that comparison.
- Capture the QZ debug log from startup through the first shift mismatch. Correlate individual physical press/release notifications, the QZ gear change, outbound OpenBikeControl events, initial gear-alignment bursts and TCP client connect/disconnect events. If more than one client connects from the same host, note whether a new synchronization burst coincides with the jump.
- If physical presses generate repeated input notifications even without a game connection, investigate debouncing separately from duplicate events on the network path. See the [MyWhoosh FAQ](../faq/mywhoosh.md) for normal pairing; do not repeatedly unlock an already working controller.
- When **Override Local Gear Changes** is enabled, verify that MyWhoosh's gear changes are followed by its actual controllable-trainer commands; QZ's local counter can correctly remain constant. If Controllable is unavailable, check the selected QZ virtual profile (including Bike Power Sensor and Cycling/Running Sensor) and whether trainer power still updates in QZ alone after changing that profile. A reviewed comparison restored the Controllable role by disabling Bike Power Sensor, with power and simulation requests appearing on a later ride. The magnitude of physical effort per gear was not established; compare two or three deliberate shifts on a flat route at steady cadence, not a sweep across the entire gear range.
- When MyWhoosh owns gears through OpenBikeControl, verify its two distinct connections: the QZ virtual trainer remains paired for Power/Cadence/Controllable, while the separate OpenBikeControl endpoint is selected under Virtual Steering where supported. Do not replace the virtual trainer with the controller. Note the local gear override flags, host network and which display changes on a deliberate shift; the reported setup correction was not yet retested.

### Why it matters

- In a reviewed setup, Bluetooth trainer data worked and QZ received Click presses but the OpenBikeControl client was absent in some sessions. Explicit controller connection restored game gear display, but initial gear numbers still differed.
- A later capture showed a second TCP connection from the same host concurrent with another gear synchronization burst and a large jump in the receiving app. This is evidence for comparing connection lifecycle and event counts, not proof that every skipped gear has that cause. Matching startup gears alone did not establish a resolved fix.
- In a follow-up Zwift Hub comparison, on-screen MyWhoosh gear changes produced grade/effort changes on flat and rolling routes. Support reported that the simulation requests reached the trainer unchanged and were acknowledged, while the right Click never completed its Bluetooth connection despite an active OpenBikeControl client. ROUVY also initially failed to discover the controllers; rebooting the tablet restored discovery there, then physical shifts worked on a QZ/MyWhoosh ride. This separates controller input from trainer simulation. The reported intermittent HR/controller dropout still requires timed evidence; a radio-capacity or hardware cause was not established.
- A subsequent KICKR CORE / two-piece Click v2 report started with matching gears but the first upward shift moved MyWhoosh temporarily downward and then left a persistent two-gear difference. On-screen downshifts were reported to work in both apps and lower effort, whereas physical minus presses did not. Record whether the full Zwift-app unlock was repeated immediately before the test (see the [Click v2 FAQ](../faq/zwift.md#zwift-click-v2-disconnects-or-freezes-about-one-minute-after-qz-connects-on-ios-what-should-i-try)), then isolate button input from gear alignment. A newer synchronization experiment was supplied; hardware validation remained pending.
- A later two-piece Click/KICKR CORE test confirmed both on-screen and physical up/down shifts worked in standalone QZ, and support reported outgoing OpenBikeControl absolute gear requests after MyWhoosh advertised that capability. The receiving app's displayed gear nevertheless remained unchanged. This isolates an independent receiver synchronization problem from local controller detection; compare actual incoming/outgoing gear events, application versions and physical load with only one owner of the controllers. Advertising support for an absolute gear command is not evidence that the game applies it; the receiving-app implementation and remedy are not confirmed.
