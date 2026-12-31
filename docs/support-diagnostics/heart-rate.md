# Heart rate source diagnostics

## Heart rate is missing, wrong, or coming from the wrong source

### Provide first

- Identify the intended heart-rate source: chest/arm belt, watch/companion app, or the fitness machine's built-in HR.
- State where that HR source is connected during the test: directly to QZ, to the treadmill/bike, or to another app/device.
- Report the exact **Heart Rate Belt Name** configured in QZ, or confirm that it is empty.
- Report whether **Disable HRM from the machinery** is enabled.
- If the HR sensor can connect to the fitness machine itself, say whether it is currently connected there.

### If still unclear

- Temporarily test with only one HR path active at a time. For example, if the belt is connected to the treadmill and the treadmill forwards HR to QZ, leave **Heart Rate Belt Name** empty so QZ does not also try to connect directly to the belt.
- If QZ is expected to connect directly to the sensor, confirm that the sensor is advertising and is not already occupied by another device or app.
- Provide screenshots of the relevant QZ Heart Rate Options.
- Enable QZ Debug Log, reproduce a short session while wearing/using the intended HR source, then provide the generated log and say what HR value/source you expected QZ to use.
- If machine grip HR is visible in decoded telemetry but a user reports zero HR, establish whether the zero is in the QZ Heart Rate tile or only in the receiving app. Inspect the complete log across grip acquisition and release, and compare the other metrics rather than interpreting an unrelated relay message as a telemetry freeze. A decoded HR value alone does not establish which source won selection or what was transmitted.
- On an embedded Android console, a warning about the host Bluetooth name being too long concerns QZ's virtual advertising, not the strap's name. If the strap is visible in Android Settings but not in QZ, close the competing workout app, wake one sensor and refresh QZ's Heart Rate Options device list. If still absent, compare BLE scan visibility and HR service advertising separately from the host-name warning; do not rename the strap to satisfy that warning.

### Why it matters

- A heart-rate sensor may reach QZ through more than one path. Knowing whether QZ should read it directly or receive it through the fitness machine prevents troubleshooting the wrong connection.
- A configured **Heart Rate Belt Name** tells QZ to look for that external sensor; this can be inappropriate when the sensor is already connected to the machine and the machine is forwarding HR.
- **Disable HRM from the machinery** determines whether HR reported by the fitness machine is allowed to be used. This is especially important when an external HR source is expected to override built-in or machine-forwarded HR.
- Testing one HR path at a time distinguishes sensor-discovery problems from source-selection conflicts before a full debug log is needed.

## Wear OS watch shows heart rate, but QZ on the phone stays at zero

### Provide first

- Phone model, Android version, watch model, Wear OS version, and QZ versions on both devices.
- Confirm the phone and watch are paired and connected, and whether the QZ watch app displays a changing heart-rate value during a started session.
- State whether the phone QZ app receives any heart-rate value while the watch session is running, and whether other machine metrics continue updating. If the watch never starts measuring, report whether the QZ watch app was already running (including in the background) and whether **Wear OS Watch Heart Rate Sleeps Between Workouts** is enabled. Distinguish opening QZ on the phone from explicitly starting a workout.

### If still unclear

- Restart both devices and repeat a short test, noting whether the watch session starts and remains active. With sleep-between-workouts enabled, compare phone app launch, workout Start, and Stop while the QZ watch app is already running. If HR does not start, open the watch app manually and repeat with the same phone settings; record whether the phone sends wake/sleep requests and whether the watch responds.
- Provide a short QZ debug log from the phone, the approximate test time, and screenshots showing the watch reading and phone's missing value.
- State whether the behavior began after an Android, Wear OS, or QZ update; test a newer build only if support requests it.

### Why it matters

- A live reading on the watch proves local measurement, not delivery to the phone.
- Distinguishing watch-session startup, watch-to-phone connectivity, and phone-side reception helps isolate the failed stage without confusing it with the bike connection.
- Exact OS and QZ versions are important when the watch and phone communication path changes between platform releases. In a reviewed Wear OS test, automatic heart-rate monitoring did not start when the watch app was no longer running, whereas an active watch app supplied HR during workouts. A phone-side wake request alone does not establish that the watch app was launched or that measurement started.

## Apple Watch shows heart rate but the iPhone app does not

### Provide first

- iPhone and watch models, operating system versions, and QZ build numbers.
- Confirm that heart rate changes on the watch while the iPhone QZ display remains at zero.
- Confirm that other machine metrics update in QZ before starting the watch session.
- Screenshot the selected heart-rate source in QZ.

### If still unclear

- Run a short test with QZ open on iPhone before starting the watch app.
- Note the time of the test and whether any heart-rate value reaches the phone.
- Share a fresh QZ debug log and screenshots showing both readings.

### Why it matters

- A live watch reading does not confirm delivery to the phone.
- Working machine metrics distinguish watch communication from machine discovery.
- Exact installed builds help determine whether a newer test version needs verification.

## A selected Bluetooth heart-rate strap does not supply live readings

### Provide first

- Strap model, phone operating system, and the exact **Heart Rate Belt Name** selected in QZ.
- Confirm that the strap is being worn and its electrodes are moist or otherwise activated before QZ starts.
- State whether the strap appears only in the settings list or whether QZ displays a changing heart-rate value during exercise.

### If still unclear

- Scan with nRF Connect while the strap is worn and awake; share a screenshot with the advertised device name.
- Check whether the strap broadcasts consistently and whether another app can read live heart rate. Note recent battery replacement if relevant.
- If advertising is confirmed but QZ still receives no readings, collect a QZ debug log from a fresh connection attempt.

### Why it matters

- A previously discovered name in QZ's selection list does not prove that the sensor is currently advertising.
- Checking current advertising before collecting logs distinguishes a sleeping or intermittent strap from a QZ pairing or source-selection problem.

## Apple Watch heart rate reaches QZ on iPhone but not a second QZ on iPad

### Provide first

- Identify the Apple Watch's paired iPhone, the iPad running QZ with the fitness machine, and the QZ/iOS/watchOS versions on each device.
- Confirm where heart rate last appears: on the Watch, in QZ on the paired iPhone, and in QZ's Heart tile on the iPad. Test **before** opening Zwift, MyWhoosh, or another receiving app.
- State whether both iOS devices use the same local Wi-Fi rather than cellular data or an isolated guest network, and whether **Local Network** permission is enabled for QZ on **both** devices.

### If still unclear

- With the fitness machine connected only to the iPad, keep both QZ instances open and repeat a short Watch HR test. Report which of the three displays changes and when.
- Screenshot QZ's Heart Rate Options on the iPad, especially any machine-provided HR or alternate belt source, and the iOS Local Network permission screen on each device.
- Only if the watch-to-phone stage works and the LAN permissions are correct, collect time-aligned QZ debug logs from the iPhone and iPad for the same short test.

### Why it matters

- The Watch sends HR to its paired iPhone; the second QZ instance depends on local-network communication, not direct Watch-to-iPad Bluetooth pairing.
- In a confirmed multi-device case, enabling missing Local Network access for one QZ instance restored the HR relay. This should be checked before investigating trainer Bluetooth or a receiving training app.
- A machine-provided HR value on the iPad can hide a correctly received external source. See the [Apple Watch/iPad FAQ](../faq/heart-rate.md) for setup guidance; this intake isolates the failing stage.
- In an embedded Android console case, the armband was visible in Android Settings but not in QZ, while the alternative [Apple Watch/iPhone relay](../faq/heart-rate.md#can-qz-on-an-ipad-use-heart-rate-from-an-apple-watch-paired-to-an-iphone) successfully forwarded HR to the console. Direct console discovery remained unresolved. An extra activity appeared in Apple Fitness but not QZ's iPhone Workout History; distinguish the Watch's own recording from the console workout before troubleshooting uploads. Check the installed iPhone and Watch builds and the Watch's End Workout confirmation; the [Apple Watch FAQ](../faq/ios.md#can-i-use-qz-on-apple-watch-for-live-heart-rate-without-saving-a-duplicate-workout-to-apple-health) explains the Don't Save option. Its availability or success on this particular setup had not yet been confirmed.
- In a FitPro console comparison, the iPhone log showed its local network listener enter a failed state, whereas restarting the iPhone QZ app restored the relay. The console could still fail its separate USB handshake while HR worked. Compare listener lifecycle on the iPhone, Watch samples and reception on the console at the same time; a new iOS recovery build was supplied, but automatic relay recovery without restarting the iPhone remains unverified. Do not prescribe repeatedly force-stopping the treadmill software for a phone-side listener failure.

## QZ receives heart rate, but Zwift shows no heart-rate value

### Provide first

- QZ platform/build, the device running Zwift, and the heart-rate source connected to QZ (strap, watch, or fitness machine).
- Confirm whether QZ's **Heart** tile changes during exercise; state whether the machine console also displays that value.
- Screenshot **Zwift's Heart Rate pairing field** and identify the device selected there, separately from the Power/Speed/Controllable pairing roles.
- State whether Zwift can see a separate QZ virtual HR sensor (which may appear as **Wahoo HRM**) or only QZ's virtual trainer/treadmill.

### If still unclear

- Keep the physical HR source connected to QZ and repeat a short test, pairing the QZ virtual HR sensor in Zwift's **Heart Rate** field separately from the trainer. Report which of QZ, the machine console, and Zwift shows a changing value.
- If the virtual HR sensor does not appear, provide QZ virtual-device/HR settings, the device topology, and the exact pairing screen before requesting a log.
- Request a QZ debug log only if QZ's incoming HR is missing/intermittent or virtual advertising remains unclear; include the approximate time and expected HR source.

### Why it matters

- Receiving HR in QZ, forwarding it to the machine console, and pairing HR in Zwift are separate stages. A working QZ Heart tile does not establish the Zwift HR pairing.
- In a confirmed treadmill setup, selecting QZ's separate virtual HR sensor in Zwift restored HR in all three places without changing the chest strap.
- The [heart-rate FAQ](../faq/heart-rate.md) documents the pairing solution; this intake identifies the failed stage before recommending it.

## Garmin watch shows heart rate, but QZ cannot find it as a Bluetooth belt

### Provide first

- Garmin watch model, phone model and OS, QZ version/build, and whether the watch's **QZ Garmin Companion** app is installed.
- Identify which path is intended: the watch's **heart-rate broadcast** feature or the **QZ Garmin Companion** watch app. Do not assume that every Garmin watch advertises Bluetooth heart rate.
- Report whether heart rate changes on the watch, whether the watch appears in **Heart Rate Belt Name**, and whether QZ's Heart Rate tile updates.
- Provide the current **Garmin Companion** enablement, **Heart Rate Belt Name** selection, and **Disable HRM from the machinery** value. Check one input path at a time.

### If still unclear

- If using direct Bluetooth broadcasting, verify that the specific watch model supports **Bluetooth** HR broadcast (not only ANT+) and check for its advertised name with a Bluetooth scanner before requesting QZ logs.
- If using QZ Garmin Companion, confirm the companion app is open on the watch, QZ's companion option is enabled, and **Heart Rate Belt Name** is disabled; note whether opening the watch app alone changes the phone's HR tile. Report whether Garmin Connect on the phone recognizes the watch.
- If HR still stays at zero, send screenshots of the relevant QZ settings and a short QZ debug log covering watch-app startup and a live HR reading. Include the build source if a beta was recently installed.
- If the same Garmin Companion watch sends HR to one phone but not another, confirm the watch is currently connected in Garmin Connect on the intended phone, not merely listed. Temporarily disconnect the competing phone's Bluetooth without deleting saved pairings, then compare the affected QZ profile's Companion and HR-source settings. Capture the phone log while opening the watch app only if the problem persists; a working strap-to-watch path does not prove delivery to both phones.
- On Android, if Garmin Companion is connected and the log shows incoming Garmin messages for the registered watch but no QZ application-message callback, record the SDK version, phone/OS and actual callback count. For support-provided diagnostic builds, compare the native watch object registration and the legacy device-ID compatibility path with the same watch and profile. Preserve a previously working phone as a comparison if available; do not infer a delivery fix from SDK version alone.

### Why it matters

- **ANT+ broadcasting is not Bluetooth advertising.** A Garmin watch can show HR locally while remaining absent from QZ's Bluetooth belt list. A confirmed vívoactive 4 case used the companion path rather than direct Bluetooth HR broadcasting.
- The watch app, QZ's selected input path, and machine-provided HR can conflict independently. One confirmed test began showing HR when the companion was opened, but a concurrent QZ beta update means the precise cause was not isolated.
- See the [heart-rate FAQ](../faq/heart-rate.md) for setup guidance; this entry is about selecting the evidence needed to identify the correct input path.
- A reviewed Forerunner 935/Android test received Garmin messages but delivered no callbacks to QZ. The diagnostic log showed successful callbacks after using the native watch object rather than the older device-ID conversion; the user confirmed live HR again in a subsequent cleaned-up test build. Compatibility of the retained legacy path on the other phone was not retested in that report.
- In a subsequent Forerunner 955 Android cadence-input report, support described a recognized watch and installed Companion but no application-message callbacks throughout the session, with cadence remaining zero. Apply the same delivery-versus-decoding distinction to cadence supplied by the Companion. [PR #6350](https://github.com/cagnulein/qdomyos-zwift/pull/6350) is merged, but the shared 2.22.0 version label does not determine whether its correction was in the installed APK. Verify the exact revision and repeat with a confirmed containing build; recovery for this watch was still pending.

## The HR sensor is discovered, but there is no active fitness machine

### Provide first

- Ask whether the intended activity is on a supported indoor machine or an outdoor/standalone session with only a heart-rate strap or watch. Identify the equipment, if any.
- Report whether QZ shows a workout dashboard and whether any machine metrics update, or whether QZ only lists the HR sensor in its settings.
- Identify the HR source and selected **Heart Rate Belt Name**. If available, compare whether the same sensor supplies live HR in QZ when an indoor machine is connected.

### If still unclear

- For a session without a physical trainer, report whether **Fake Bike** is enabled. If support requests a comparison, close other fitness apps, enable that mode, restart QZ and check whether the dashboard starts and the Heart tile updates; restore the original setting before returning to the physical trainer. Do not interpret simulated bike metrics as actual outdoor measurements.
- If a dashboard is active but HR is still missing, follow the selected-strap discovery checks above before collecting a debug log.

### Why it matters

- A discovered HR accessory is not itself proof that QZ has created a workout device. In a reviewed case the same strap worked with an indoor bike but not when used alone outdoors. Clarifying the intended activity would have avoided repeated sensor discovery tests.
- QZ has a simulated bike mode for use without a physical machine. The outdoor comparison was suggested but not confirmed; it distinguishes missing session initialization from an HR data problem.

## Heart rate intermittently drops to zero during an otherwise working workout

### Provide first

- Report the intended HR source and the actual **Heart Rate Belt Name** and **Disable HRM from the machinery** settings, including whether the machine also displays HR.
- Identify where the zeros appear (QZ, machine console, or receiving app), their approximate frequency and duration, and whether speed, cadence or power keep updating.
- State whether the drops coincide with a particular action, such as treadmill speed changes, or occur during steady exercise too.

### If still unclear

- With the same equipment and workout conditions, compare a short session with the intended external belt explicitly selected against the previous configuration. Record whether the zeros recur; change only the source selection.
- If the issue persists, provide a short debug log or workout chart with approximate dropout and control-action timestamps. For a watch broadcasting HR, note whether its own activity or broadcast mode changes near the last notification. Compare a few minutes of manually enabled HR broadcasting before beginning the machine workout, then during the workout. Distinguish loss of HR notifications without a disconnect event from an explicit BLE link loss.
- If iPhone HR freezes only while locked, distinguish stale nonzero readings from zero readings and compare QZ's HR tile/log, receiving-app HR, and other live machine metrics. For supported AirPods and iOS builds, verify **Native iOS Workout Session (Experimental)** is actually enabled (off by default), separately from iOS Background Keep Alive. Follow the [iOS FAQ](../faq/ios.md) for permissions and activation. Compare short foreground and locked-screen intervals without a second HR relay app, then restore audio playback if relevant; record whether changing HR continues in the receiver.
- When a live HR tile changes but both live and saved charts are empty, inspect the original same-session FIT record HR samples, session average/max and the chart data separately. Expand the chart once to rule out a hidden trace. If RR intervals remain present while HR samples drop to zero, compare aligned HR/RR records and the selected source's incoming notifications against machine HR updates; continued RR is evidence of interval data, not proof that the HR field is continuously valid. Record Calculate Calories from Heart Rate and compare the calorie accumulator at HR-positive and HR-zero transitions before attributing calorie jumps to the belt.

### Why it matters

- In a confirmed intermittent-dropout case, explicitly selecting the external belt stopped the zeros. That observation does not establish that speed commands caused the dropouts.
- In a reviewed rower session, the watch initially supplied HR notifications and then stopped sending them without an explicit disconnect, while rower telemetry continued. A follow-up short test in which the user kept the watch in its HR broadcast mode and let its display turn off automatically recorded valid HR throughout. Previously the user had returned to the watch face manually. This is a useful controlled comparison, not proof of long-session reliability or a general display-related defect. A watch display or a remembered connection alone does not establish continued BLE delivery.
- Continuous non-HR telemetry helps separate an HR-source issue from a loss of the primary machine connection. See the [heart-rate FAQ](../faq/heart-rate.md) for the confirmed setting guidance.
- A reviewed AirPods cycling test held the same HR samples during two screen locks while bike data continued. The experimental native session was not active. After enabling it and restarting, the user confirmed changing HR reached MyWhoosh in a longer ride, including with Spotify playing and the screen locked. This confirms the tested configuration, not every HR source or sport.
- A reviewed treadmill report described frequent zero HR samples while RR intervals continued, accompanied by alternating cumulative calorie values. Support's code review identified a switch between HR-based and fallback calorie calculation when HR reaches zero. A competing machine HR source remains a hypothesis; checking the direct belt selection and Disable HRM from the machinery is appropriate only if QZ is intended to read the belt directly. The original FIT and a matching debug log were requested; no source-conflict fix was verified. The embedded Peloton/SmartSpin2k comparison also reported live HR with zero saved summaries even after expanding the chart; a recording/source-path investigation is more useful than repeatedly resizing the chart.

