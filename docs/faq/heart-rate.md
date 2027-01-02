# Heart rate

## How do I connect a Bluetooth heart rate belt to QZ?

Wear the belt to wake it up before opening QZ. Disconnect it from other apps or devices if they are using the connection. In QZ, open **Settings > Heart Rate Options > Heart Rate Belt Name**, select your belt and check the heart rate tile. If the machine already forwards your heart rate to QZ, leave the belt name empty instead.

## My heart rate from a Garmin HRM-Pro drops to zero during a workout. What setting should I check?

Open **QZ Settings > Heart Rate Options > Heart Rate Belt Name** and select the detected **HRM-Pro** as the heart-rate source. Then repeat the workout and check whether the heart-rate tile stays live.

In a confirmed support case, selecting the HRM-Pro in this setting stopped recurring zero-value heart-rate dropouts that had appeared around treadmill speed changes. This records the successful setting change; it does not establish that the speed commands caused the dropouts.

## My bike or treadmill connects to QZ as a heart-rate monitor, and QZ stops receiving its data. What should I try?

Some bikes and treadmills automatically connect to any nearby Bluetooth heart-rate service. If QZ is also advertising its separate virtual heart-rate service, the machine may connect to QZ as if it were a heart-rate monitor, which can interfere with its normal data connection to QZ.

As a diagnostic step, open **QZ Settings > Heart Rate Options** and turn **off** **Heart Rate service outside FTMS**, then fully close and restart QZ. This suppresses QZ's separate virtual heart-rate service. The virtual FTMS connection remains available; on the iOS virtual treadmill, heart rate is still included in FTMS Treadmill Data.

If another app gets heart rate by pairing to QZ's separate virtual HR sensor, that sensor will no longer be available while this setting is off. If the bike or treadmill still does not send data, restore your previous setting and send a QZ debug log.

**If the machine's metrics freeze only when Virtual Bluetooth Device is enabled:** Keep the virtual trainer enabled for the next diagnostic test rather than permanently disabling it (otherwise a Bluetooth training app cannot discover QZ). With the training app closed, change **Heart Rate service outside FTMS** to suppress the separate HR service, restart QZ completely, and test whether live power/cadence or speed updates when you start and stop moving. If the switch already appears to be in the desired position, record its current state, toggle it, restart, and collect a new debug log to verify the effective configuration.

Also check **Heart Rate Belt Name**. If it is set to the physical fitness machine itself rather than an independent heart-rate sensor, try setting it to **Disabled** as a separate test and restart QZ. QZ's selected-belt discovery path can otherwise attempt an additional BLE connection to the machine. Change one HR setting at a time where possible; only reconnect the training app after confirming that QZ's own metrics remain live.

For diagnosis on the Qt BLE virtual-bike path, `bike_heartrate_service` is passed as `noHeartService` in `main.cpp`: raw `true` suppresses the standalone BLE HR service, while raw `false` permits it in normal virtual-bike mode. This is the internal polarity, not necessarily the UI switch polarity. A log showing an incoming subscription to Heart Rate Measurement (`0x2A37`, service `0x180D`) before the training app subscribes to FTMS Indoor Bike Data (`0x2AD2`) is a useful clue, but it does not by itself identify the connecting device or establish causation. The extra belt-selection test is diagnostic guidance based on the connection code, not a confirmed fix for every machine.

**Confirmed diagnostic result:** In one Domyos Run 500 case, the treadmill automatically selected an available Bluetooth heart-rate service; turning off QZ's separate HR service was part of the configuration in which treadmill data resumed. Another HR-related setting was also changed during that test, so this is a useful troubleshooting step, not proof that it is always the only cause.

## My external or companion heart rate is available, but QZ keeps using the heart rate from the fitness machine. What should I do?

If the bike, treadmill, rower, or other fitness machine reports its own heart-rate value, QZ can prefer that built-in value over an external source. This can make a heart-rate source connected through QZ Companion or another supported external HR source appear not to update QZ correctly.

In **Heart Rate Options**, enable **Disable HRM from the machinery**. This tells QZ to ignore the heart-rate value supplied by the fitness machine so that the configured external heart-rate source can be used instead.

This setting is especially useful when the machine reports a stale, zero, or otherwise unwanted heart-rate value while the external source is working correctly.

In a confirmed support case, heart rate from QZ Companion was working but was not being reflected correctly in QZ while using a bike. Enabling **Disable HRM from the machinery** resolved the issue.

## My Garmin watch stops broadcasting heart rate when QZ connects. What should I check?

If heart-rate broadcasting works before QZ connects but stops when QZ establishes its connection, inspect the watch's saved sensor connections. In **Garmin Sensors & Accessories**, look for a previously paired QZ/virtual fitness sensor and remove that old pairing if it is no longer needed. Then restart heart-rate broadcasting and reconnect QZ.

A confirmed support case recovered continuous heart-rate broadcasting after an obsolete QZ sensor pairing was removed from the Garmin watch. This is a troubleshooting step for an existing unwanted sensor pairing, not a requirement to delete every Garmin sensor or to disable heart-rate broadcasting.

## Garmin Companion connects, but QZ still shows zero heart rate. What should I check?

When using QZ Garmin Companion on a Garmin watch with QZ on an iPhone, enable **Garmin Companion** in QZ and set **Heart Rate Belt Name** to **Disabled**. If the connected fitness machine reports zero or stale heart rate, enable **Heart Rate Options > Disable HRM from the machinery** so QZ uses the companion heart rate instead.

Start Garmin Companion on the watch, reconnect QZ and confirm the QZ Heart Rate tile updates before recording. This combination was confirmed working with a supported elliptical and Garmin watch: the watch's heart rate appeared in QZ and in the resulting Garmin Connect activity.

Garmin Companion supplies watch data such as heart rate to QZ; it does not mirror the fitness machine's workout metrics onto the watch screen. For heart rate alone, the watch's Bluetooth HR Broadcast feature is another option **on watches that support Bluetooth HR broadcasting**; do not enable both input paths at the same time.

**Garmin vívoactive 4 on Android:** This model's heart-rate broadcast is ANT+, so do not expect it to appear as a Bluetooth belt under **Heart Rate Belt Name**. Instead, use the **QZ Garmin Companion** watch app, enable **Garmin Companion** in QZ on Android, and leave **Heart Rate Belt Name** disabled. A user confirmed that simply **opening the companion app on the watch**, without pressing its Start button, made heart rate appear in QZ after updating to the QZ Android beta. The beta update may have contributed; the exact reason the previous configuration failed was not isolated.

## Can QZ on an iPhone receive heart rate from a Garmin watch without pairing QZ to the watch as a bike sensor?

**Yes.** Use the Garmin watch as a **Bluetooth heart-rate broadcaster**, rather than trying to pair QZ's virtual bike as a sensor on the watch.

1. On the Garmin watch, start **Broadcast Heart Rate** (often under **Settings > Health & Wellness > Wrist Heart Rate**; menus vary by model).
2. In **QZ Settings > Heart Rate Options > Heart Rate Belt Name**, select the watch's advertised Bluetooth name.
3. If QZ instead keeps using the machine's built-in heart-rate value, enable **Disable HRM from the machinery**.
4. Check that QZ's Heart Rate tile updates before starting the workout. You do not need to start a second workout recording on the watch just to broadcast heart rate.

This is **watch → QZ** heart-rate input, not live transmission of bike data from an iPhone to Garmin over ANT+ (which iOS does not support). For the completed workout, use QZ's **Garmin Connect integration** separately. A rider with a Garmin Enduro 3 and QZ on iPhone explicitly confirmed that heart rate appeared in QZ after following the broadcast setup.

A Garmin Forerunner 265 owner using QZ with a LifeSmart treadmill also confirmed successful heart-rate reception after switching from Garmin Companion to direct Bluetooth broadcasting. For this alternative, turn **Garmin Options > Enable Companion App** off, start broadcasting on the watch, enable **Disable HRM from the machinery**, refresh the device list in Heart Rate Options, select the watch under **Heart Belt Name**, and press OK. Fully restart QZ while the watch is still broadcasting. This is separate from completed-activity uploads to Garmin Connect; no change to the upload settings is required.

**Garmin Fenix 8 on Android:** If heart rate initially works but disappears after you return to the watch face or start another watch activity, restart the watch's heart-rate broadcast and leave the broadcast mode active. Let the watch turn its screen off by itself instead of navigating back to the watch face or manually changing activity/mode. Keep the existing QZ heart-rate sensor selection and **Disable HRM from the machinery** setting if they already work. A Fenix 8 / Joroto MR290 user confirmed continuous heart-rate reception in QZ and its FIT recording after following this sequence (135 seconds tested). The test does not establish that all Garmin models behave this way.

## Can QZ on an iPad use heart rate from an Apple Watch paired to an iPhone?

**Yes.** Run QZ on both the watch's paired **iPhone** and the **iPad**. The watch sends heart rate to QZ on the iPhone, and the iPad can receive that data from the other QZ instance over the local network while the iPad connects to the fitness machine.

1. Put the iPhone and iPad on the **same Wi-Fi network**. In iOS/iPadOS Settings, allow **Local Network** access for QZ on **both devices**. Avoid guest Wi-Fi that isolates devices.
2. On the iPhone, set **QZ > Heart Rate Options > Heart Rate Belt Name** to **Disabled** when the Apple Watch is the source. Keep QZ open for the initial test.
3. Open the **QZ app on Apple Watch**, grant the needed Health permissions and start a workout. Confirm that live heart rate first appears on the watch and then in QZ's Heart tile on the iPhone.
4. Open QZ on the iPad and connect it to the physical bike/trainer. Keep the iPhone's QZ running and check whether the iPad's **Heart** tile receives the same heart rate. The two QZ instances should discover each other over the LAN; do not try to pair the watch directly to the iPad as a Bluetooth belt.
5. If the machine's own heart-rate value takes precedence on the iPad, enable **Disable HRM from the machinery** there. Keep the iPhone from connecting to the same physical trainer as the iPad.

**Android console and external armband:** This relay can also work with QZ running directly on an Android treadmill console. A 2018 NordicTrack 2950 owner (Android 5.1.1, FitPro treadmill build) could not discover an iFIT heart-rate armband directly in QZ. With the console's **Heart Rate Belt Name** set to **Disabled**, the owner started the QZ watch app, opened QZ on the paired iPhone, and confirmed live heart rate in the console's QZ Heart tile. Pairing the armband to Apple Watch also worked: the watch used the external readings, which were forwarded through the iPhone. This confirms an alternative heart-rate relay, not direct BLE armband support on that console. If the watch creates an extra recorded workout, see [watch workout saving](ios.md#can-i-use-qz-on-apple-watch-for-live-heart-rate-without-saving-a-duplicate-workout-to-apple-health).

**Apple Fitness+ exception:** Starting a Fitness+ workout on the Apple Watch can interrupt the active QZ Watch workout and consequently stop live heart-rate forwarding to the iPhone and iPad. This is a workout-session limitation, not necessarily a LAN or Bluetooth fault. For Fitness+ cycling, use the [QZ virtual cycling sensor workflow](integrations.md#can-qz-send-live-cycling-cadence-and-power-to-an-apple-fitness-workout-using-an-apple-watch) instead: run QZ on the separate iPad, pair its virtual sensor with the watch, and let Fitness+ record the workout and heart rate. This does not guarantee that the watch's heart rate appears on the QZ iPad dashboard.

Only after heart rate appears in QZ on the iPad should you connect Zwift/MyWhoosh or another training app to the iPad's QZ virtual trainer. **Confirmed result:** an iPhone/Apple Watch-to-iPad QZ setup began working after Local Network permission was enabled on the QZ instance that lacked it. This confirms the heart-rate relay, not unrelated trainer-discovery or MyWhoosh pairing problems.

## QZ receives my chest-strap heart rate, but Zwift shows no heart rate. How do I forward it?

QZ can expose a **separate virtual heart-rate sensor** in addition to its virtual trainer or treadmill. Seeing heart rate in QZ does not automatically mean Zwift has selected that virtual HR source.

1. Connect the chest strap to QZ and confirm the **Heart** tile updates.
2. Open Zwift's device pairing screen and look in the **Heart Rate** field for the QZ virtual HR sensor (often advertised as **Wahoo HRM**).
3. Select that HR sensor in Zwift **separately** from QZ's virtual trainer/treadmill connection.
4. Verify the heart-rate value updates in Zwift during the activity.

In a confirmed treadmill setup, QZ already displayed the chest-strap heart rate and passed it to the treadmill console, but Zwift showed none. Selecting QZ's **virtual HR sensor** in Zwift made heart rate visible in **all three** places. This is a pairing issue, not evidence of a three-device heart-rate limit.

## My Polar H10 was working in QZ on iPad, but heart rate suddenly disappeared. What can I try?

First check that the chest strap is awake and not connected exclusively to another app. If QZ still cannot find the Polar H10, reset the iPad's Bluetooth connection and pair the strap again, then confirm the **Heart** tile updates in QZ before starting ROUVY or another training app.

A rider confirmed that resetting Bluetooth on the iPad and reconnecting the Polar H10 restored heart rate in QZ. This does not establish a fix for unrelated virtual trainer, gearing, or ROUVY connection problems.

## Can QZ automatically adjust my bike's resistance using Apple Watch heart rate, without another training app?

**Yes, with a bike whose resistance QZ can control.** QZ's heart-rate controller can use live heart rate from the QZ Apple Watch app; a separate chest strap or external training app is not required.

1. Connect the bike to QZ on the iPhone and first verify that the **Resistance + / -** controls physically change its resistance.
2. Start a workout in the **QZ Apple Watch app**, grant the requested Health permissions and confirm that the iPhone's **Heart** tile updates. Leave **Heart Rate Belt Name** set to **Disabled** when using the watch. If the bike's own HR reading takes precedence, enable **Disable HRM from the machinery**.
3. In **Settings > Training Program Options**, set **PID on Heart Zone** to the desired zone. Check your age/maximum heart rate and zone boundaries in QZ before choosing the target.
4. Optionally enable the **PID HR Zone** tile under **Tile Options**. Start the iPhone QZ session and pedal; the controller requires an active, unpaused session, valid heart rate and nonzero speed.

Depending on the bike's capabilities, QZ adjusts a power target, simulated incline or resistance to change effort. This is **code-verified capability guidance**, not a guarantee of control on every bike or an exact medical heart-rate limit. Watch and iPhone Start/Stop remain separate; see the [Apple Watch workflow](ios.md).

## Garmin Companion shows no heart rate on Android 11 with a Forerunner 935. Is there a QZ update?

A Xiaomi Mi 9 (Android 11) and Garmin Forerunner 935 combination was confirmed working with the test build for [PR #6350](https://github.com/cagnulein/qdomyos-zwift/pull/6350), which corrects incoming Garmin Connect IQ message compatibility while retaining the legacy fallback for older combinations. Changing the SDK version alone did not resolve this case.

Use a QZ build containing that fix. Enable **Garmin Companion** in QZ and open QZ Companion on the watch. The owner confirmed heart rate appeared automatically and updated correctly without pressing Start in the companion app. The fix is merged into master; its inclusion in a particular Play Store release and the same result on other phones were not confirmed.
