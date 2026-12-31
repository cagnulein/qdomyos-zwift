# Crashes and unexpected exits

## QZ freezes, closes, or crashes during use

### Provide first

- Confirm explicitly **which app crashes**: QZ or the training app used with it.
- The device and operating system running QZ.
- The fitness machine/trainer model and any additional sensors connected to QZ, such as a heart-rate monitor.
- The exact trigger: for example, immediately after launch, when the machine connects, when pedaling starts, when a workout starts, or when a control command is received.
- Whether the crash also happens when QZ is used without the third-party training app.

### If still unclear

- Provide the relevant QZ settings or profile screenshots, especially virtual-device and integration settings.
- Disable unrelated integrations/connections and reproduce the smallest configuration that still crashes.
- Enable QZ Debug Log and reproduce the crash if possible. If the app exits before the normal log-email flow can complete, provide any available platform crash report together with the last actions performed.
- On Android, if QZ stays responsive but several BLE connections disappear or virtual transmissions stop, note whether the system Bluetooth service restarted and whether physical sensors and virtual advertising recovered separately. Record the OS/build, battery restrictions, failure time and recovery action. If available, capture a full Android bug report immediately after a naturally occurring failure, before restarting QZ, and share it privately after reviewing sensitive information.

### Why it matters

- In a multi-app setup, identifying the application that actually exits is the first branching point; otherwise diagnostics can target the wrong software.
- The exact trigger narrows the problem to discovery, device parsing, metric updates, virtual-device advertising, or control handling.
- Reproducing without the third-party app separates a QZ/device problem from an interaction between QZ and another application.
- Reducing the setup before collecting deeper logs makes the resulting evidence substantially easier to interpret.
- In a reviewed Android report, repeated controller disconnects and a gap in the receiving FIT coincided with a reported crash, but QZ continued processing near the end of the log. A later report on another host suspected a system Bluetooth service failure. Neither report by itself established a QZ process crash or the underlying cause; recovery of the incoming and outgoing links must be checked independently. A subsequent controlled Android recovery test did produce two actual crashes when Bluetooth was re-enabled. The system bug report identified a queued Qt BLE-server notification accessing an already closed GATT server, while the QZ log showed recovery had begun. For a recovery-specific failure, preserve both logs and note the adapter transition, old-server shutdown, notification callbacks and new-server creation. A follow-up test of the library correction no longer crashed when Bluetooth was re-enabled, but the receiving app needed to forget and re-pair QZ before data resumed. Record process survival, sensor recovery, virtual advertising and receiving-app subscriptions separately; one successful recovery is not proof of seamless reconnection or preserved totals. Test recovery only with equipment stopped and no active control session, never by disabling Bluetooth during a moving treadmill workout.

## QZ closes during a workout, but the debug log shows only a normal shutdown

### Provide first

- Android device/model and OS version, QZ build, and whether the app closed by itself or after a Back/Close action.
- Workout type (including imported workout format), approximate elapsed time at the exit, and whether it repeats near the same duration.
- The exact heart-rate and power sources selected in QZ, especially when one accessory is configured for multiple roles.

### If still unclear

- Send the QZ debug log covering the actual reported failure, not only shorter sessions from the same day; identify the approximate start and exit times.
- If the QZ log ends with normal shutdown events but no exception, collect an Android bug report immediately after the next unexpected exit.
- Retest with one source-selection change at a time and record whether the failure still occurs.

### Why it matters

- A QZ log ending in a normal shutdown sequence does not establish whether the user closed the app or Android terminated it.
- Short logs that stop before the reported failure cannot identify a later crash.
- A platform bug report may capture a system-side process exit that QZ's own logger cannot record.
- An Android Tunturi E60/ROUVY report described QZ exiting a few seconds after route start only when external virtual shifting was enabled. The reviewed log lacked a successful bike connection and external control commands, contained a long timestamp gap, then resumed in the same session. Android Notification and wakelock were enabled in the startup settings; verify that the notification is actually shown and that Android battery restrictions are disabled (see the [Android FAQ](../faq/android.md)). Record actual process termination versus stalled updates, and collect the log from the failed session before the next restart plus any system crash report. The gap, controller, battery settings and virtual-shifting comparison are diagnostic clues, not an established crash mechanism.
- A later Tunturi E60 report did include the failure sequence: local gear changes worked, ROUVY connected, and QZ exited shortly after starting a route with virtual shifting. Support's review reported correct bike metrics, a Direct Connect session and the log ending immediately after a grade command. [PR #4084](https://github.com/cagnulein/qdomyos-zwift/pull/4084) was previously merged to guard malformed slope frames over BLE and Direct Connect. Verify the installed build provenance (the generic 2.22.0 version string is insufficient), then compare the same route on a build containing that fix. The last logged command is a useful trigger to investigate, not proof of the native crash mechanism. A follow-up owner reply reported normal operation after the latest-build update was requested. This is a useful recovery observation but does not independently establish the installed commit, repeated route/gear coverage or the native crash mechanism. Preserve the build-matched system report if the failure returns.

## iOS floating metrics (Picture in Picture) freezes or QZ exits when switching apps

### Provide first

- iPhone/iPad model, iOS/iPadOS version, exact QZ build, training app and whether both apps run on the same device. Report whether QZ's background option is enabled.
- Distinguish stale floating-window values from stale values in QZ itself, loss of training-app control/telemetry, and an actual QZ process exit. State which happens first.
- Record the exact steps and approximate time: starting the floating window, switching to the training app, changing a gear, returning to QZ, locking the screen, or other relevant action.

### If still unclear

- Compare two short otherwise identical tests: switch between QZ and the receiving app with the floating window closed, then repeat with it open. Check whether QZ metrics, floating metrics and receiving-app telemetry each continue updating. Do not change the background setting or pairing configuration during this comparison.
- If that comparison does not isolate the failure, compare **iOS Background Keep Alive** off and on with the floating-window state, sensor connections, build and pairing unchanged. Restart QZ after changing Keep Alive. If needed, repeat the comparison with the other floating-window state; record both settings, duration, result and approximate failure time for each run. Keep tests short and stop if the equipment behaves unexpectedly.
- Record which individual accessories are attached in each test, especially controllers and HR sensors. If a crash also occurs without an accessory, that accessory is not a necessary trigger for that observed crash; do not change another accessory and Keep Alive simultaneously.
- If QZ exits, check iOS/iPadOS **Settings > Privacy & Security > Analytics & Improvements > Analytics Data** for a QZ/qdomyos-zwift crash report or a JetsamEvent around the reported time. Provide the relevant `.ips` report, the installed build number and the QZ debug log if available. Share these privately with support rather than posting unredacted system diagnostics publicly.

### Why it matters

- A visible but stale Picture in Picture window, a disconnected trainer, and a terminated app are distinct failure stages.
- A reviewed case supplied iOS crash reports after repeated app switching and allowed support to locate the failing processing queue. The reports did not prove that Picture in Picture or background Bluetooth was the cause.
- Distinguish an actual crash report (exception, termination reason and faulting thread) from a disk-write or other resource report. A resource report with no termination action is not evidence that iOS killed QZ. In a reviewed case, the resource report and an EXC_BAD_ACCESS crash on a Bluetooth processing queue were separate events. Preserve the build-matched symbols for analysis; an unsymbolicated stack does not establish the faulty function or a Bluetooth device-count limit.
- The exact build permits matching crash addresses to the corresponding debug symbols; the comparison with the floating window closed helps isolate whether its presence is required to reproduce the issue.
- Comparing one setting at a time can distinguish a failure associated with Keep Alive from one that requires the floating window or their combination. A successful short run does not prove the issue is fixed or establish the underlying cause.
- In a follow-up comparison with Picture in Picture on and Keep Alive and HR off, the owner reported five rides without a crash using both Click v2 halves alone, but an almost immediate crash when Click v1 was also connected. Subsequent combinations of one v2 half and v1 completed several rides without a reported crash. Record the exact connected halves and controller versions and the number of successful runs; use existing crash evidence rather than deliberately repeating an unsafe failure. This does not prove a specific controller defect, a Bluetooth device-count limit, or that removing one controller is a universal fix.
- A later experimental iOS build was reported to run for approximately three hours with Picture in Picture, Keep Alive, both Click v2 halves, Click v1 and HR connected, with reliable shifts and no crashes. The receiving ROUVY app was open but the rider explicitly had not performed a ROUVY ride. This is a useful extended connected-session observation, not an end-to-end ridden-workout or release validation. Record actual load, app-switching and receiving-app telemetry separately from idle connection duration.
- The same accessory combination subsequently crashed almost immediately during an actual ROUVY ride on build 1829. With Picture in Picture and Keep Alive unchanged, HR and Click v1 connected but both Click v2 halves disconnected, the owner completed the ride without another reported crash. Support review described the earlier build 1749 and build 1829 crash reports as the same EXC_BAD_ACCESS class on the Qt BLE queue. The earlier connected-only success did not predict ridden stability; the reported matching stacks narrow the investigation but do not establish a race, a particular controller fault or a general workaround.
- A subsequent ridden comparison reported three successful rides with Keep Alive, Picture in Picture, HR and both Click v2 halves active, with Click v1 disconnected. Adding the receiving app's ROUVY Companion produced a reported almost immediate QZ crash even without Click v1. After closing that companion and restarting QZ and ROUVY, the rider finished the ride. Record the companion's connection topology separately from physical Bluetooth accessories; this differs from the earlier three-controller comparison. The new crash and resource reports require build-matched review before identifying a common failing stack or cause. Neither Click v1 nor a particular direct Bluetooth accessory count is necessary for every reported exit.
- In a later build-1841 report, the floating window stayed live and all three controllers still changed gears while HR and the receiver disconnected; the rider could reconnect and continue a long ride. There was no matching iOS native crash report for that event. Support identified stale connection state after a system Bluetooth-service reset and prepared recovery changes for trainer and HR connections in [PR #6414](https://github.com/cagnulein/qdomyos-zwift/pull/6414), including pending-operation cleanup and timeout handling. Compare which subsystem remains live, reconnect and notification/subscription status, and whether QZ itself terminated. The underlying Bluetooth interruption and previous native crash remain unproven, and the newer build's hardware recovery was pending.
- A further ridden comparison reported loss of ROUVY connectivity even though QZ stayed running, physical resistance still responded to controller gear changes and no native iOS crash report was supplied. The event also occurred without a connected HR monitor. Do not classify every receiver loss as a crash or conclude that HR must be involved. Preserve the same-session QZ trace and receiver connection timeline; verify virtual subscriptions and recovery without disrupting working physical accessories. PR #6414 remains an experimental recovery path; stable receiver reconnection has not been established for the new revision.
- A subsequent iOS native report confirmed a scene-update watchdog termination (0x8BADF00D), with a Bluetooth reset/reconnection wait in the reported stack, distinct from the earlier invalid-memory-access reports or receiver-only loss. Support identified duplicate controller creation during Polar recovery and stale virtual-session notifications; PR #6414 proposes reusing the existing controller and resetting advertising/subscription state after services register. Report actual native termination reason and receiver/physical-controller behavior separately. Regression tests were reported, but the next TestFlight's hardware recovery and native watchdog prevention were not yet verified.
- A later iOS background/PiP report described repeated accessory disconnects and reconnects, followed by loss of the ROUVY connection even though PiP still displayed some gear/HR changes. The supplied log contains Bluetooth disconnect events, but no native crash report was provided for this session. Distinguish a lost virtual client, accessory reconnect loop, QZ process exit and a still-rendered PiP surface. Record the actual app state and matching native crash report when available; the cause and candidate recovery were not established.

## iPhone becomes hot or drains battery rapidly during a QZ workout

### Provide first

- iPhone model, iOS and exact QZ build; approximate workout duration, battery percentage change, screen on/locked state, connected equipment, receiving apps and whether the phone is charging.
- Report whether heat/battery use occurs only during a workout, while idle after finishing, or both. Note whether QZ's Live Activity remains visible after Stop.
- Record Debug Log, Race Mode, iOS Background Keep Alive and Live Activity state. Include a cropped iOS Battery usage screenshot if available; do not share unrelated app or account details.

### If still unclear

- If the phone is already excessively hot, stop the test and let it cool; do not deliberately reproduce overheating. If conditions permit, use short comparable sessions and change just one option at a time: disable an unnecessary Debug Log, compare Race Mode off unless required for the receiving app, and separately compare Live Activity enabled versus disabled. Restart QZ after settings changes where applicable; restore desired settings after the comparison.
- After Stop, check whether a lingering Live Activity can be dismissed. Compare battery usage during a similar idle period separately from active workout usage; display state, charging status and ambient conditions should be comparable.

### Why it matters

- Diagnostic logging, high-frequency metric updates, an active screen and ongoing background activity are separate potential contributors. A battery usage screenshot alone does not establish a QZ software defect or which option is responsible.
- A WalkingPad X25/iPhone owner reported unusually high heat and rapid discharge. The logging, Race Mode and Live Activity comparisons were proposed, but their effects and the cause were not yet verified.
