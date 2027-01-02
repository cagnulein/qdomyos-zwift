# Virtual device settings diagnostics

## Training application cannot discover QZ

### Provide first

- Confirm that live machine metrics update in QZ.
- Identify the device running QZ and the device running the training application.
- Share a screenshot of QZ Experimental Settings showing whether **Virtual Device** and **Virtual Device Bluetooth** are enabled, along with any other enabled virtual modes.
- State which pairing role the receiving app is scanning (**Power Source / FTMS trainer**, Speed Sensor, or another role), and whether it sees the **physical sensor** but not QZ's virtual trainer.
- Check whether the expected QZ virtual trainer advertisement (which may use a trainer name rather than the phone name) appears in a Bluetooth scan from the receiving device.

### If still unclear

- If the virtual Bluetooth device was disabled, enable it, fully restart QZ, and repeat the receiving app's **Power Source / trainer** scan. Record whether the virtual trainer appears while QZ still receives physical sensor data.
- If advertising still fails, compare the scan before and after disabling unused virtual modes, one option at a time.
- If no QZ advertisement appears, provide a short debug log from a session with the machine connected.
- On Android, check the existing FAQ about device name length and Bluetooth advertising.

### Why it matters

- A working physical machine or cadence-sensor connection does not establish that **Virtual Device Bluetooth** is enabled or that the correct virtual profile is being advertised. In a confirmed two-device setup, enabling the virtual device restored discovery in MyWhoosh.
- The receiving app seeing the physical sensor under Speed Sensor is not evidence that it can discover QZ's virtual trainer under Power Source.
- The selected virtual modes determine which protocol the receiving application can discover.
- A receiving-device scan separates Bluetooth advertising issues from the training application's device filters.
- A BH Artic Dual owner confirmed the PC app Incyclist discovered and connected to QZ's virtual Bluetooth bike under the Android phone's name even though Windows' own Bluetooth device list did not show it. Verify the receiving application's sensor/trainer scan before diagnosing advertising failure solely from the operating-system pairing UI. Delayed discovery remained possible; sustained physical or virtual connection reliability was not established.
- A NordicTrack C960i owner confirmed that changing the Android host name restored MyWhoosh treadmill incline control. This supports checking the [Android Bluetooth name guidance in the legacy FAQ](../qz_faq_public.md) for virtual advertising/control compatibility; it does not establish a universal naming requirement for physical sensors. Local QZ Stop remained ineffective on that treadmill, and a dedicated Stop-command candidate was unverified. Keep the physical stop controls available and treat that as a separate driver symptom.
- A YESOUL/Quest 2 VZfit report confirmed live bike and strap HR metrics in foreground QZ on iOS, but the receiving app found no virtual bike. MQTT, OSC and DIRCON are separate options, not evidence that BLE advertising is enabled; verify the switches and inspect actual advertised services on a second device. Switching VZfit temporarily to standing mode and back to device selection was proposed to clear its previous connection. Discovery and HR forwarding remained unverified for this setup.

## Physical bike disconnects only while QZ advertises a virtual Bluetooth device

### Provide first

- Bike model, QZ device/Android version, QZ version, and whether the physical connection and metrics recover automatically.
- Whether Virtual Bluetooth is enabled and whether the receiving training app is running during the disconnect.
- Time from initial bike connection to disconnection, and whether the problem repeats at a similar interval.

### If still unclear

- Capture two short comparable QZ debug logs: Virtual Bluetooth enabled and disabled, with the same physical bike and no other settings changed.
- Record the approximate disconnect timestamp and whether power/cadence/resistance resume afterward.
- If Android battery optimization is suspected, report the current battery restriction setting; change it separately from the virtual-device comparison.

### Why it matters

- A repeatable disconnection only while virtual advertising is enabled distinguishes an interaction with the Bluetooth stack from a failed bike authentication or a general sensor problem.
- In a confirmed comparison on an older Android tablet, physical-bike connectivity remained stable with virtual advertising disabled, while direct bike authentication worked in both configurations.

## Rower metrics work in QZ but Zwift reports no signal

### Provide first

- Rower and console model, QZ version, and the devices running QZ and Zwift.
- Confirm whether QZ displays live rowing metrics before Zwift starts.
- Screenshot the virtual-device options, especially **Virtual Rower** under Experimental Settings, and the device or pairing role visible in Zwift.

### If still unclear

- Check whether Zwift sees QZ's virtual trainer advertisement rather than the physical rower or only the phone name.
- If the intended Zwift pairing mode uses QZ's virtual bike, disable **Virtual Rower**, restart QZ, and retry the same pairing sequence.
- If the device is still not usable, provide a short QZ debug log from the failed pairing and the exact Zwift message.

### Why it matters

- The selected virtual profile determines what Zwift can pair with, even when QZ receives correct data from the rower.
- In a confirmed rower setup, disabling Virtual Rower and restarting QZ resolved Zwift's no-signal pairing problem.

## Echelon bike needs the manufacturer app to start, or loses resistance control after reconnecting

### Provide first

- Exact Echelon bike/console model, advertised Bluetooth name, QZ platform and **installed build**.
- Whether QZ itself shows changing cadence/resistance and can change the bike's **physical resistance** before Peloton, Zwift, or another app is opened.
- Screenshot of **Experimental Settings > Virtual Echelon**, plus the devices running QZ, the Echelon app, and the receiving training app.
- Describe the **startup and reconnect order**, including whether the bike was power-cycled and whether opening the Echelon app on another device was necessary to unlock resistance.

### If still unclear

- Check whether the installed QZ build supports direct initialization for that bike; do not assume all Echelon models behave alike.
- With no training app connected, compare one short QZ-only restart with the existing **Virtual Echelon** setting and, where direct initialization is supported, another with it disabled. Record whether QZ gets live metrics **and** physical resistance control after each restart.
- If neither sequence works, request a QZ debug log spanning bike discovery, initialization, and one **small, safe** resistance change; note the time of any manufacturer-app connection.

### Why it matters

- The manufacturer-app unlock path and QZ's direct bike connection are different workflows. A successful unlock once does not prove resistance will initialize after the next power cycle.
- In a confirmed case, a newer QZ build with **Virtual Echelon** disabled restored standalone bike operation without first opening the manufacturer's app. The setting and build are therefore important evidence, not universal instructions.
- Testing physical resistance in QZ before the receiving app separates bike initialization from downstream virtual-device pairing. See the [Echelon troubleshooting FAQ](../faq/bike-troubleshooting.md) for the applicable setup paths.
- An Echelon EX-5 iOS report initially described a connection beep but no bike metrics even though HR was visible. Support identified a locked bike and supplied TestFlight build 1839 with direct initialization changes, asking that Virtual Echelon be disabled. The owner confirmed that the combination worked. The reply did not separately verify physical resistance, each ROUVY metric or a cold power-cycle reconnect; repeat those checkpoints before extending the result to other firmware or downstream pairing problems.

## Bluetooth virtual trainer works, but Wahoo DIRCON / Wi-Fi pairing fails

### Provide first

- The physical trainer model, QZ platform/build, the receiving app and device, and whether both devices are on the **same local network**.
- Confirm that QZ already receives live power/cadence and that pairing its **Bluetooth** virtual trainer works, if tested.
- Screenshot **Experimental Settings > Wahoo DIRCON** and identify whether that option is enabled. Record the current **Virtual Device** settings as well.
- Screenshot the receiving app's Wi-Fi/network trainer list, including the advertised name and the exact stage of failure (not listed, listed but rejected, connected with no metrics, or disconnected later).

### If still unclear

- If Wahoo DIRCON was disabled, enable it, fully restart QZ, and repeat only the network discovery/pairing test. Note whether the receiving app now sees or accepts the trainer.
- Confirm the network path separately from Bluetooth pairing; check whether the receiving app has a remembered/old trainer entry before interpreting a rejected connection.
- Collect a QZ debug log spanning virtual-device startup and the network pairing attempt, with the approximate failure time and the receiving app's message. Avoid changing trainer resistance or gear settings during this comparison.
- For a treadmill, distinguish the receiving app's running mode from its cycling mode. Check the actual advertised treadmill instance and port separately from the bike instance, with Local Network permission enabled where applicable. Compare the receiver's LAN-only scan against Bluetooth discovery (disable Bluetooth only on a separate receiving host). If a separate computer resolves and reaches the treadmill port, check whether the running app itself opens a DIRCON client connection before investigating missing FTMS characteristics. In a reviewed MyWhoosh comparison, cycling LAN discovery worked and the treadmill service was reachable, but running LAN discovery did not open a client connection. Bluetooth speed worked; automatic incline still required a separate command-path investigation. This does not establish a general lack of DIRCON support.
- If DIRCON worked before a physical BLE interruption, record whether the receiving app retains its network pairing, whether each physical source (trainer, external power meter, HR strap) recovers in QZ, and whether live power returns in QZ versus the receiver. Compare a receiver-only reconnect against a full QZ restart. In the debug log, distinguish rebuilding the physical Bluetooth connections from destruction/recreation of the DIRCON server or loss of its existing client. Test deliberate radio recovery only with safe stationary equipment; do not interrupt a moving treadmill.

### Windows / Zwift: distinguish Bluetooth selection from Bonjour discovery

- **Provide first:** screenshot Zwift's full pairing list (including **All**) and note whether it lists only the phone's Bluetooth name or also **Wahoo KICKR 0000**. Record the phone/PC OS, QZ and Zwift versions, whether **Wahoo DIRCON** is enabled, QZ's live power/cadence, and the shared LAN/VPN setup. The phone's Bluetooth device name is **not** evidence that Zwift discovered QZ's Wi-Fi DIRCON service.
- **Check mDNS independently of Zwift:** keep QZ open in the foreground with the physical trainer connected. In Windows Command Prompt run `dns-sd -B _wahoo-fitness-tnp._tcp local.` and leave it running about 30 seconds. If the command is missing, install Apple's Bonjour Print Services for Windows. Ask for the output even when **no service** appears.
- **If the service appears:** note its exact instance name, stop the browser with Ctrl+C, then run `dns-sd -L "Wahoo KICKR 0000" _wahoo-fitness-tnp._tcp local.` (substitute the actual instance name). Record the advertised hostname and TCP port. A successful mDNS lookup shows **discovery**, not necessarily a usable TCP connection or correct Zwift pairing; proceed to the network-port test below when indicated.
- **Controlled comparison when mDNS works but Zwift still shows only Bluetooth:** fully close Zwift, temporarily disable **Bluetooth on the Windows PC** (not on the QZ phone, which may need Bluetooth to receive trainer data), restart Zwift and allow up to a couple of minutes for Wi-Fi discovery. Record whether Wahoo KICKR 0000 appears and whether power/controllable pairing works. Re-enable Windows Bluetooth, restart Zwift, and repeat the test. Keep the phone's Bluetooth link to the physical trainer intact.
- **Interpretation:** if `dns-sd` finds nothing, investigate multicast/mDNS advertisement, network isolation and security filters first. If `dns-sd` finds the service but Zwift does not list it, focus on Zwift's discovery state/transport choice before changing QZ's trainer parser or gear settings. In one **confirmed** Windows case the mDNS checks plus a temporary Bluetooth-off Zwift restart restored Wi-Fi pairing; the exact causal step was not established. **Do not claim that running `dns-sd` clears the mDNS cache.**

### If discovery succeeds but the network connection still fails

- **Provide first:** record whether the receiving app lists QZ's Wi-Fi trainer but returns to search, hangs at connecting, or connects without metrics. Identify the QZ phone/tablet, receiving computer, OS versions, and whether they use the same Wi-Fi LAN. On iOS, confirm QZ's Local Network permission; note whether the phone has cellular data or a VPN active.
- **Controlled comparison:** keep the physical trainer connected to QZ, QZ foregrounded, and the same receiving-app pairing role. Restart the receiving app and compare one attempt with the phone's cellular data and any VPN temporarily disabled (Wi-Fi and Bluetooth stay on). Restore the normal network settings afterward. Report both results; do not assume this will fix every case.
- **If still unclear:** on a Windows receiver, verify the phone's **current Wi-Fi IPv4 address**, then ask for a screenshot of `Test-NetConnection <phone-Wi-Fi-IP> -Port 36866` in PowerShell, provided QZ is using the default DIRCON server port. Record `TcpTestSucceeded` and any non-default configured port. Do not reuse an IP address copied from an older log.
- Check firewall/security-software status and, if a short reversible test is appropriate, compare with the network filter temporarily disabled. If the trainer is discovered but TCP cannot connect, investigate local-network reachability before changing power, cadence, or gear settings. If TCP succeeds but pairing fails, collect a QZ debug log of one failed attempt with its approximate time.
- **Why it matters:** mDNS discovery, TCP reachability, and successful trainer pairing are different stages. Multiple active interfaces can make a discovered service point at an unsuitable address; current QZ code attempts to prefer the peer's subnet and active Wi-Fi/Ethernet interfaces. A confirmed iPhone-to-Windows ROUVY case connected after disabling cellular data, while a separate MyWhoosh case did not, so the A/B result is evidence rather than a universal workaround. See the [network-trainer FAQ](../faq/integrations.md) for confirmed solutions.

### Why it matters

- QZ's DIRCON manager is conditional on the **Wahoo DIRCON** setting; a working Bluetooth virtual trainer does not prove that the Wi-Fi trainer service is active.
- In a reviewed support log, the network trainer appeared in the receiving app but pairing failed while DIRCON was disabled, making the option value a high-value first check.
- Device discovery, pairing acceptance, and metric streaming are separate stages. See the [integration FAQ](../faq/integrations.md) for supported DIRCON use cases.
- In a reviewed Android test after Bluetooth recovery, trainer and HR appeared to reconnect, external-power recovery was uncertain, and MyWhoosh showed no power until QZ was restarted; it did not need re-pairing afterward. The reported analysis identified recreation of the DIRCON server during BLE recovery. A candidate change preserves that server across the rebuild; uninterrupted client recovery and recovery of all sensors still require hardware validation. A stable advertised address alone is not proof of continuous metric streaming.
- For a same-iPad ROUVY report, support found live physical-bike telemetry and virtual ELITE AVANTI startup but no receiving-app connection; the capture stopped around QZ background suspension. Test with QZ open and visible on one device and ROUVY on another on the same LAN before changing the physical driver or resetting settings. Record whether advertising continues during the scan, whether ROUVY discovers the trainer, and whether a client actually connects. A separate-device retest was not confirmed; the virtual trainer starting alone does not establish reachability.

## Physical treadmill disconnects shortly after enabling QZ's virtual treadmill on iOS

### Provide first

- Exact treadmill and console model, advertised Bluetooth name, iPhone/iPad model and iOS version, and the **installed QZ build number** (not just the store version).
- Confirm whether QZ reads **speed and incline continuously with Virtual Device disabled**, then whether the physical connection drops when **Virtual Device** is enabled. Record the elapsed time and whether QZ's session timer or Start state also changes.
- Identify **all Bluetooth participants**: QZ phone/tablet, treadmill, receiving app (such as Runna), heart-rate strap/watch, remote control, and any manufacturer app. State which device connects to which, and the exact order in which they are started.
- State whether the treadmill itself automatically connects to nearby Bluetooth heart-rate sensors or remotes, even when QZ has not selected them. Report whether the failure changes when those accessories are already connected before QZ starts.

### If still unclear

- Run two short, comparable tests with the **same startup order** and receiving app closed: Virtual Device off, then on; fully restart QZ between tests. Record whether physical speed/incline continues updating for at least two minutes. Do not change Garmin Companion or other options during this comparison.
- If the failure occurs only with virtual advertising, capture screenshots of the relevant Experimental virtual-device settings and heart-rate/virtual Bluetooth options. Compare one additional setting at a time **only when supported by the installed build**, keeping the FTMS virtual profile requirements of the receiving app in mind.
- Supply QZ debug logs for both tests, including the approximate disconnection time and whether the physical BLE connection or virtual advertisement failed first. If the problem depends on an HR strap or remote, report the accessory connection order for each test.
- After the physical link is stable, test the receiving app separately and report whether it discovers the virtual treadmill as a **controllable treadmill**; stable physical telemetry alone does not establish that the virtual FTMS service remains available.

### Why it matters

- A treadmill may act as both a BLE peripheral for QZ telemetry and a BLE central for its own accessories. Knowing its automatic HR/remote pairing behavior helps distinguish competing Bluetooth connections from a generic iOS disconnection.
- In a reproduced comparison, the physical treadmill link was stable without virtual advertising and also stayed connected when its accessory connections were already occupied. This is useful evidence of an advertising/connection interaction, **not proof** that the treadmill connected to QZ's virtual heart-rate service.
- Some compatibility settings alter the **advertised virtual services**, not merely the physical link. A test that stabilizes the physical treadmill but removes virtual FTMS may prevent the receiving app from controlling it; evaluate those outcomes separately.
- Paired A/B logs and a single changed option distinguish a repeatable interaction from unrelated backgrounding, startup timing, or app pairing differences.
- The [RUN 500 iOS FAQ](../faq/treadmill-troubleshooting.md#domyos-run-500-is-detected-on-iphone-but-qz-stays-at-zero-and-the-controls-do-not-respond-what-should-i-try) records a further confirmed Virtual Device-off connection recovery after manual selection failed. This single-option comparison is more informative than repeating a workout-start test while metrics are absent. It does not establish which virtual service caused the failure or that a receiving app will still discover QZ with virtual advertising disabled.
- A further RUN 500 owner confirmed both the Virtual Device-off baseline and successful physical control and Zwift pairing on an iOS test build with Virtual Device enabled and Heart Rate service outside FTMS on. This verifies that combination, not that the HR option alone was responsible. Compare stable incoming metrics and downstream pairing before enabling automatic control. The later unexpected physical Resume on an automatic grade request is a separate safety issue; see [treadmill stop diagnostics](treadmill-controls.md#qz-pauses-or-ends-a-session-but-the-treadmill-belt-keeps-moving).

## Garmin watch sees QZ's virtual running sensor but pairing times out

### Provide first

- Garmin watch model, firmware version if known, QZ iPhone/iPad model and iOS version, and the installed QZ build.
- Confirm that treadmill speed updates **inside QZ** before attempting watch pairing. Identify the treadmill model and whether the watch is recording a **Treadmill** activity rather than using QZ's completed-workout upload.
- Screenshot QZ's **Virtual Device**, **Virtual Device Bluetooth**, and **Garmin Options > Garmin Bluetooth Sensor** selections. State whether QZ was fully restarted after changing them.
- Describe the watch's **Sensors & Accessories** search result: is the QZ running sensor absent, visible but timing out, paired but not supplying speed, or dropping later? Include the exact error or a screenshot.
- State whether the Garmin watch's **Phone Connection** to the same iPhone was enabled during the attempt. Record the result of one comparison with only that watch-phone connection temporarily disabled; keep the iPhone's Bluetooth enabled.

### If still unclear

- Record the exact pairing order: QZ startup, treadmill connection, watch sensor search, and start of the watch's Treadmill activity. Note any previously saved failed QZ sensor entry and whether it was removed before retrying.
- Check whether the watch actually receives running speed/distance during a short treadmill activity, not merely whether sensor pairing reports success. Restore the watch's phone connection after the test.
- If it still fails, provide a short QZ debug log spanning virtual-sensor startup and the pairing attempt, plus the watch's sensor screen. Change no other virtual profiles during the comparison.

### Why it matters

- Live treadmill telemetry, QZ's Bluetooth RSC advertisement, Garmin sensor pairing, and activity recording are separate stages. The first failed stage determines which evidence is useful next.
- A confirmed watch-pairing timeout was resolved by temporarily disconnecting the watch's phone link while leaving the iPhone's Bluetooth on. This comparison helps distinguish competing phone connectivity from a missing virtual RSC advertisement, without assuming the same cause for every Garmin model.
- Garmin's Bluetooth running sensor is different from its cycling power sensor and from uploading a completed FIT activity. See the [Garmin integration FAQ](../faq/integrations.md) for supported setup guidance.
- A Forerunner 970 owner reported that an iOS Fake Treadmill initially paired as a footpod but did not provide speed/distance to the watch; after forgetting it, pairing timed out even with the watch-phone link disconnected. Confirm simulated speed changes in QZ, then independently scan the virtual RSC service, measurement notifications and watch pairing. A FIT file containing only zero samples is not the Bluetooth pairing trace. The real treadmill was not yet tested and no successful recovery was confirmed.
- In the Forerunner 970 follow-up, the owner reported an independent nRF Connect connection to QZ's Fake Treadmill, discovery of Running Speed and Cadence service (`0x1814`), successful subscription to its Measurement characteristic (`0x2A53`) and changing speed/distance data. After disconnecting the scanner, the watch still discovered QZ but could not pair. This distinguishes working service/notification delivery to an independent client from the watch-specific connection failure. It does not establish a watch firmware bug or successful pairing with the actual treadmill. Keep the scanner disconnected during the watch retest.

## A watch cannot discover or use QZ's virtual sensor despite working machine telemetry

### Provide first

- Watch model, QZ host/platform/build, physical machine and sensor models, and the watch's selected sensor type (Cycling Power or Running Speed and Cadence). Distinguish a physical footpod from the virtual sensor advertised by QZ.
- Report whether QZ is visible in the foreground with the screen unlocked during the scan. Identify enabled virtual modes, Garmin Bluetooth Sensor and Bike Power Sensor where applicable; distinguish absence from discovery, pairing, missing measurements and failed reconnection.

### If still unclear

- Keep one QZ host and virtual source active. With the watch disconnected from that source, use an independent BLE scanner without name/service filters to check for the expected advertisement, service and notifications. For running data, check Running Speed and Cadence service (`0x1814`) and measurement (`0x2A53`); for cycling power see [cadence transmission intake](external-sensors.md#cadence-is-correct-in-qz-but-missing-or-intermittent-in-a-receiving-app). Disconnect the scanner before watch pairing.
- Capture matching timestamps and a QZ debug log from startup through the scan. If the host is iOS, distinguish foreground and suspended app states; where diagnostic builds expose them, compare service registration, advertising results, GATT requests and subscriptions.
- If pairing works but individual metrics or reconnection fail, test speed/cadence and heart rate separately with the correct watch activity/sensor role. For cycling, compare live QZ speed/distance with the watch's Indoor Bike recording, and note the power-sensor menu (for example, whether wheel size is offered). If the console itself reports zero, verify the required native workout is active before diagnosing the virtual sensor. If the watch loses the QZ sensor when its normal phone connection resumes, compare with only the watch-phone/companion link disconnected, keeping the host's Bluetooth enabled. Restore the normal link after the activity to sync. Save one log before restarting QZ and another after a reconnection attempt using the existing pairing; note whether subscriptions resume. Do not rely on incorrect heart-rate values for training decisions.

### Why it matters

- A valid measurement decoded by an independent scanner establishes that some virtual data is transmitted, not that the watch selects or interprets it correctly. In a reviewed COROS comparison the scanner decoded running data while the watch still had missing pace and reconnection problems; a separate HR packet correction was proposed.
- In an iOS cycling-power discovery case, an initial scan occurred after QZ was suspended, but a controlled foreground scan still failed. Native advertising/service diagnostics were therefore needed rather than assuming app suspension was the complete explanation. A later iOS test paired the cycling power sensor successfully but reported disconnection when the normal watch-phone link returned. A separate COROS running-sensor comparison confirmed that pairing worked on the same Android phone after disconnecting its normal watch link. If an existing virtual sensor entry fails after restarting QZ, record whether a fresh pairing succeeds; do not assume every reconnect failure has the same address/privacy cause.
- In a reviewed X24 Android case, speed and distance updated in QZ after starting a native iFIT workout, while the Garmin recorded power and cadence but no speed/distance. A power sensor can expose wheel data without the receiving watch using it for indoor distance. Check the transmitted measurement fields and receiver behavior separately; if the user's goal is a completed Garmin activity rather than live watch metrics, compare QZ's local FIT and Garmin Connect upload instead. See the [integration FAQ](../faq/integrations.md).
- A Taurus IC90Pro/Garmin Epix comparison reported a single receiver-side freeze (cadence stuck and watts zero) while QZ stayed live, with other rides working. Request the same-session startup-to-freeze log before changing the physical-bike profile; confirm whether the watch still subscribes or reconnects separately from QZ's metric stream. The proposed USB ANT+ alternative remained untested: the required ANT services were not offered by Google Play for the tablet. Verify service availability and host USB/ANT support before recommending hardware purchases; this observation does not establish why the services were unavailable.
- A non-Concept2 rower/iOS comparison reported live QZ rowing metrics and a second-device scanner able to connect to the virtual PM5, while a COROS watch could not pair. With PM5 disabled the watch identified a heart-rate device instead; a PM5-named scanner entry reportedly remained visible. Confirm the effective saved profile after fully quitting/restarting QZ; distinguish a cached name from the actual connected service list, and disconnect the scanner before trying the watch. This narrows the next check to advertising/profile and receiver compatibility, not physical rower acquisition. The exact services and a working watch pairing remained unverified.
- The same rower/iOS owner subsequently confirmed the standard-rower MyWhoosh path documented in the [rowing FAQ](../faq/rowing.md#mywhoosh-does-not-see-or-use-qzs-virtual-rower-correctly-what-should-i-try), but the COROS watch still could not pair and identified an HR sensor instead. A same-rower Android PM5 comparison was proposed because iOS and Android differ in configurable manufacturer-specific advertisement data. No Android device was available for that test; the exact watch discovery filter is still a hypothesis, not proof of an iOS bug. Preserve the working standard-rower profile for MyWhoosh.
- In an iOS Forerunner 970 cycling-power case, the watch could find QZ but timed out when selecting it both with and without its normal phone connection, while QZ displayed live bike power/cadence. Leave the normal phone connection restored and isolate the virtual **Cycling Power (0x1818)** path with an independent scanner on another device: connect to QZ, subscribe to **Cycling Power Measurement (0x2A63)**, compare pedaling/rest values, and disconnect the scanner before a watch test. This is separate from the running-sensor case. If the scanner receives changing watts, focus on watch pairing/interpretation; if the service or measurements are absent, investigate virtual registration or notifications first. The scanner comparison remained pending.
