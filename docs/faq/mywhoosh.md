# MyWhoosh

## Zwift Click / Click V2 is connected to QZ, but it does not change gears in MyWhoosh. What should I check?

For MyWhoosh, the controller should stay connected to **QZ**. QZ can forward the controller button events to MyWhoosh through its **OpenBikeControl / MyWhoosh Link** integration.

Use this setup:

1. In QZ, enable **Zwift Click** so QZ connects to the Click / Click V2 controller.
2. Disable **Get gears from Zwift** when using MyWhoosh. That option is for the Zwift workflow, where Zwift owns the virtual gearing.
3. Enable **MyWhoosh Link / OpenBikeControl** in QZ.
4. Enable the MyWhoosh option that **overrides local gear changes**. With this enabled, Click `+` / `-` events are sent to MyWhoosh instead of only changing QZ's own local virtual gear.
5. Restart QZ after changing the MyWhoosh Link setting.
6. If QZ and MyWhoosh run on different devices, keep both devices on the same local Wi-Fi/LAN so MyWhoosh can discover QZ's OpenBikeControl service.
7. Start QZ first and confirm the Click is connected, then start MyWhoosh.

The trainer/data connection and OpenBikeControl have different jobs. MyWhoosh can still receive power/cadence/resistance from QZ through the normal virtual trainer connection, while OpenBikeControl is used for controller actions such as virtual gear changes and supported steering/button commands.

If the Click changes resistance in QZ but the gear shown inside MyWhoosh does not change, this usually means the Click is still operating QZ's **local virtual gear** instead of sending the gear command to MyWhoosh. Re-check **MyWhoosh Link / OpenBikeControl** and the **override local gear changes** option.

If MyWhoosh does not discover the OpenBikeControl service at all, verify local-network permissions, that both devices are on the same network, and then restart both QZ and MyWhoosh before collecting a QZ debug log.

**Confirmed Zwift Hub + Click V2 Android test-build setup:** If MyWhoosh receives power/cadence but the Controllable role is missing, verify that **Enable Virtual Device** and **Virtual Device Bluetooth** are on. Disable **Bike Power Sensor** and **Cycling/Running Sensor (Peloton compatibility)** so QZ exposes the virtual trainer rather than only sensor data. Use the OpenBikeControl settings above, with Click connected to QZ. An owner confirmed shifting and resistance response during free rides, including hills, with this setup and the right-hand Click V2 controller. When the Click also failed in ROUVY, restarting the tablet restored the controller there before another successful MyWhoosh test.

With local gear changes overridden, MyWhoosh owns the gear number: QZ's local Gears tile may remain at zero. MyWhoosh sends simulation commands combining the route grade and its own gearing, so a gear shift does not imply a fixed one-percentage-point incline change. Long-session connection reliability and heart-rate forwarding were not established by this test.

If you intend to change **local QZ gears** (rather than MyWhoosh's gear number), disable **Enable OpenBikeControl** and **Override Local Gear Changes** under **Bike Options > OpenBikeControl**, and keep **Get Gears from Zwift** disabled. The current setting description confirms that when Override Local Gear Changes is enabled, gear commands go only to OpenBikeControl clients; thus a paired virtual trainer supplying power/cadence is not enough if no separate OpenBikeControl controller is connected. Re-enable the OpenBikeControl settings above only if you intend MyWhoosh to own the gears. This describes the two configuration modes, not a confirmed fix for every controller pairing issue.

## QZ detects my Domyos knob movements, but MyWhoosh's gear number does not change. What should I check?

If **MyWhoosh Link / OpenBikeControl** is connected, **Change gears using knob** is enabled and **Align Gear** is off, set **Settings > Bike Options > Gears Gain** to **1.0**, then test individual up/down steps.

In this mode, QZ rounds each gear-change amount to a whole-number count of MyWhoosh shift events. A fractional change such as **0.25** rounds to zero, so no event is sent. A rider explicitly confirmed that MyWhoosh's gear number began changing after setting the gain to 1.0. That confirms shift delivery, not the physical resistance response, which should be checked separately.

This applies to forwarding shifts to MyWhoosh, not QZ-local virtual gearing, where fractional gain can be intentional.

## Can I use QZ's own virtual gears with Zwift Ride and KICKR CORE in MyWhoosh, instead of MyWhoosh's MyShift?

Yes. This is a different configuration from the OpenBikeControl setup above: QZ owns the gear number and applies the resistance change to the physical trainer.

1. Connect the physical KICKR CORE to QZ. Enable **Zwift Play** under **Accessories**, and leave **Get Gears from Zwift** disabled.
2. In **Bike Options > Wahoo Options**, select **Reality Bender (24 even spaced)** if you want 24 virtual gears instead of the 13-gear Explorer preset. Set the physical chainring and cog sizes to match the actual drivetrain; see the [Wahoo gearing FAQ](zwift.md).
3. Enable **Buttons debouncing** if one press skips multiple gears. Disable **MyWhoosh Link / OpenBikeControl** for this QZ-local shifting configuration, restart QZ with the handlebars awake, and enable the **Gears** tile.
4. On a second device, pair MyWhoosh to QZ's virtual trainer as power, cadence and controllable trainer, rather than pairing the physical KICKR directly.

A rider confirmed single-step shifting after configuring the controller and later confirmed that physical effort changed while shifting on a nearly flat MyWhoosh route. In this mode, read the current gear in QZ; MyWhoosh's own gear display is not necessarily synchronized.

If the Ride handlebars shift up but not down while both directions work using QZ's on-screen buttons, see [the Zwift controller handshake troubleshooting](zwift.md#zwift-click-v2-disconnects-or-freezes-about-one-minute-after-qz-connects-on-ios-what-should-i-try). This controller-side check applies before troubleshooting MyWhoosh's gear forwarding or the trainer's resistance.

## HAMMER SX8 BT connects to QZ, but MyWhoosh cannot find QZ or the metrics stop. What setup worked?

A rider confirmed a two-device Android setup with a **HAMMER SX8 BT**. QZ connected to the bike through its i-Console Bluetooth service (the tested session advertised `i-Console+0716`; the suffix can vary). Starting the bike from its console and using the following QZ options restored live values in QZ and allowed the MyWhoosh avatar to move:

| QZ setting | Confirmed value |
| --- | --- |
| Heart Rate service outside FTMS | **ON** (switch it from OFF for this case) |
| Enable Virtual Device | **ON** |
| Virtual Device Bluetooth | **ON** |
| Zwift Force Resistance | **ON** |
| Wahoo direct connect | **ON** |
| MyWhoosh Compatibility | **ON** |

Apply the settings, fully restart QZ, and press **Start** on the SX8 BT console. Run QZ and MyWhoosh on separate devices for this tested setup. In MyWhoosh, select QZ's advertised virtual trainer (the Wahoo-compatible trainer), not the physical SX8 BT. Keep both devices on the same local network when using Wahoo direct connect.

**Confirmed result:** with this configuration, the rider reported that QZ values rose and fell with pedaling, returned to zero when pedaling stopped, and MyWhoosh's avatar moved. The initial successful log still had the bike's i-Console entry selected as the heart-rate belt, but the connection later dropped during a longer session.

If the metrics subsequently freeze or the connection drops, try setting **QZ Settings > Heart Rate Options > Heart Rate Belt Name** to **Disabled** when it is set to the bike itself, then restart QZ. With that change and the other settings left unchanged, the same rider reported two MyWhoosh sessions without freezes. This is one observed result, not a guarantee for every bike; disabling the selection also prevents QZ from connecting directly to a separate selected Bluetooth heart-rate belt.

This is one tested setup, not proof that every listed switch is individually required on every bike. **MyWhoosh Compatibility** is MyWhoosh-specific; disable it when switching to Zwift.

## My Elite Rizer connects to QZ but does not follow hills in MyWhoosh. What should I check?

**Check MyWhoosh's own Gradient / trainer difficulty setting before changing QZ's incline mapping.** If that setting is at **0%**, MyWhoosh may not send the route's actual grade changes to QZ, even though the course visibly climbs and descends.

1. Confirm that the **Elite Rizer is connected to QZ** and that QZ is receiving live bike/trainer data.
2. In MyWhoosh's device pairing, choose **QZ's virtual trainer as the controllable trainer**, not just as the power source.
3. Find MyWhoosh's **Gradient** setting. If it is **0%**, raise it to the desired level; **100%** sends the full selected gradient effect.
4. In QZ's **Elite Rizer Options**, set **Elite Rizer Gain** to its normal default of **1.0** while testing. Do not try to compensate for absent MyWhoosh grades by setting the Rizer gain very high.
5. Test a short route with modest uphill and downhill changes. Compare the route's grade, QZ's incline tile, and the Rizer's response.

**Confirmed result:** In one support case, QZ connected to the Rizer and could send incline commands, but the MyWhoosh log contained only nearly flat requests (0%, +0.2%, 0%) during much steeper route sections. The user found MyWhoosh **Gradient = 0%**, changed it to **100%**, and explicitly confirmed that QZ began following the course and the Rizer responded correctly.

QZ's current Elite Rizer driver multiplies the requested incline by **Elite Rizer Gain**, whose default is **1.0**; it cannot reconstruct grades that MyWhoosh never sends. **Downhill range and steering** are separate features and were not validated by this fix.

## Can QZ and MyWhoosh run on the same phone or tablet?

**Yes, on iPhone and iPad with a QZ iOS build that supports its background workflow.** In **QZ Settings > Experimental Settings**, enable **iOS Background Keep Alive** so QZ can continue running while MyWhoosh is in the foreground **on the same iOS device**. See the [iOS same-device setup FAQ](ios.md).

1. Use a QZ iOS build that includes **iOS Background Keep Alive**, then enable it. If needed, update to a suitable TestFlight build.
2. Connect the physical bike/trainer to QZ and check its live metrics. Configure QZ's virtual trainer as usual.
3. Open MyWhoosh on the **same iPhone or iPad** and pair with **QZ's virtual trainer**, not the physical trainer.
4. Test power/cadence, resistance control and virtual shifting while QZ runs in the background.

**Confirmed cycling test:** An iPad user on QZ 2.22 TestFlight build 1795 reported that MyWhoosh Cycling and Zwift Ride virtual shifting worked with both apps on the same iPad. This does not establish same-device support for MyWhoosh Running: in the same report, the running app did not discover the virtual treadmill over LAN. On a separate iPhone, Bluetooth pairing to QZ on the iPad and live treadmill speed transmission worked; automatic route incline remained unverified. Keep these cycling and running workflows separate.

A same-iPhone cycling test with a CAD70 cadence sensor and Apple Watch also worked on an App Store QZ build, and the Modern interface's **Floating Metrics (Picture in Picture)** option helped another rider connect a Toputure TEB4. See the [iOS FAQ](ios.md#can-i-run-qz-together-with-zwift-or-mywhoosh-on-the-same-iphone-or-ipad) for the setup, pairing names and limits.

**Older builds and other platforms:** A previous test on an older iPad build found that MyWhoosh discovered the physical KICKR CORE but not QZ's virtual trainer; a separate iPhone-plus-iPad setup worked. An Android same-phone support case also could not use that same-device bridge. If your installed build does not support the new iOS background workflow, use **QZ on one device and MyWhoosh on another**. Enable the appropriate QZ virtual-device transport and keep the devices on the same local network when using Wi-Fi/DIRCON or OpenBikeControl. Do not assume initial virtual-trainer discovery works identically to an already-established session.

## MyWhoosh ERG mode changes effort when I shift gears through QZ and a Wahoo KICKR. What should I check?

If **QZ is the bridge to your Wahoo KICKR** and changing QZ's virtual gears unexpectedly changes the effort during a MyWhoosh ERG interval, check for a second, direct connection to the physical KICKR in MyWhoosh.

1. Keep the physical **KICKR connected to QZ** as usual.
2. In **MyWhoosh's sensor pairing**, remove the **physical KICKR** if it is also selected separately as a **Power Source**.
3. Pair **QZ's virtual trainer** as the power source and, where MyWhoosh offers the choice, as the controllable trainer. Do not mix QZ control with a separate direct KICKR power connection for this test.
4. Start a short ERG interval, shift QZ's virtual gears and check whether the ERG target/effort remains stable.

**Confirmed workaround:** A rider found that gear changes interfered with ERG mode while the KICKR was also paired directly as a power sensor in MyWhoosh. After removing that separate power-sensor pairing, the rider explicitly confirmed that gear changes no longer affected ERG mode. This does not establish that duplicate pairing is the cause of every ERG issue.

## QZ reads my Domyos bike correctly, but MyWhoosh cannot discover its virtual bike or receives no data. What else can I check?

On an Android setup with QZ already receiving live watts and cadence, keep the physical bike connection unchanged. Verify that **Virtual Device**, **Virtual Device Bluetooth**, and the appropriate **MyWhoosh Compatibility** option are enabled, then restart QZ.

If available in your installed build, check **Settings > Heart Rate Options > Heart Rate service outside FTMS**. In a confirmed OnePlus Nord 2T / Domyos support case, the virtual trainer became visible after a separate Bluetooth scan, but MyWhoosh still showed no data. The rider then enabled this heart-rate-service option and confirmed that MyWhoosh worked apart from heart rate. This sequence does not isolate a universal cause; the option's availability and behavior vary by platform and build. Current QZ help text also notes Android-version restrictions on this setting.

When heart rate is the only missing metric, try pairing the physical heart-rate sensor directly to MyWhoosh rather than relying on the same virtual trainer connection for both power and heart rate. That separate pairing was suggested but not yet confirmed in this case.

## MyWhoosh receives cadence but no power when QZ advertises ELITE AVANTI. Should I use the ROUVY compatibility mode?

If you use both training apps at different times, test each app separately with its corresponding compatibility settings. First close both receiving apps and verify that QZ itself receives live power and cadence from the trainer.

- For MyWhoosh over Bluetooth, disable **Rouvy Compatibility**, enable **MyWhoosh Compatibility**, **Enable Virtual Device** and **Virtual Device Bluetooth**, then restart QZ and pair its virtual trainer as power, cadence and controllable.
- For ROUVY over Wi-Fi, re-enable **Rouvy Compatibility** and **Wahoo direct connect**, restart QZ, and pair ELITE AVANTI (Wi-Fi) as both Smart Trainer and Power. Both devices must be on the same local network. See the [ROUVY connection guidance](integrations.md#rouvy-on-mac-cannot-discover-qzs-elite-avanti-wi-fi-trainer-what-should-i-try).

A first-generation Kinetic Rock and Roll Smart owner using QZ on a Galaxy S9+ and the training apps on an iPhone reported success after these instructions, but did not identify which change was decisive or explicitly confirm both apps independently. The same instructions also addressed a long Bluetooth device name; see the [legacy FAQ](../qz_faq_public.md) for that separate Android advertising issue.

## MyWhoosh repeatedly loses QZ's Bluetooth connection even though QZ still reads my bike. Can swapping devices help?

Yes, if you run QZ and MyWhoosh on separate devices, try swapping their roles before changing a working bike configuration. Keep the existing QZ virtual Bluetooth and MyWhoosh compatibility settings, install QZ on the other phone, and run MyWhoosh on the former QZ phone. Close the unused app on each device, connect the physical bike to QZ first, and pair MyWhoosh to QZ's virtual trainer again. Confirm live watts and cadence and test over several rides.

A Domyos EB 520 B rider initially ran QZ on a Redmi Note 11 (Android 13) and MyWhoosh on a Samsung Galaxy S25. QZ continued reading the bike even when MyWhoosh disconnected. After swapping the phones, the rider reported approximately five rides without Bluetooth connection dropouts, although MyWhoosh or QZ may still encounter unrelated app issues. This is a confirmed workaround for that setup, not proof of a fault in either phone or a permanent fix for all Bluetooth interruptions.

## QZ on my Chromebook does not work with MyWhoosh and my rower. Can I use a phone instead?

Try running QZ on a compatible smartphone instead of the Chromebook. Close QZ on ChromeOS so it does not hold the rower's Bluetooth connection, connect the rower to QZ on the phone, and check its live rowing metrics before pairing MyWhoosh to QZ's virtual rower. See the [MyWhoosh virtual rower setup](rowing.md#mywhoosh-does-not-see-or-use-qzs-virtual-rower-correctly-what-should-i-try) for the Virtual Rower and PM5 options.

A Joroto MR280 Pro owner reported that the Chromebook setup did not work but that moving QZ to a smartphone made the MyWhoosh setup work perfectly. The specific cause on ChromeOS was not isolated; this is an alternative setup rather than a statement that all Chromebooks are incompatible.

## Why does my MyWhoosh avatar ride much slower than the speed shown in QZ?

MyWhoosh calculates virtual speed from the power it receives, the route gradient and its own simulation parameters. The bike's reported speed in QZ can therefore differ from the avatar's speed.

If the avatar is unusually slow, check **Watt Gain** and **Watt Offset** in QZ's advanced settings before changing speed settings. Unless you intentionally calibrated the power against a reference, use **Watt Gain = 1.0** and **Watt Offset = 0**. For example, a gain of 0.1 reduces the reported power to one tenth of its unscaled value (before offset). Keep any required bike-specific power calculation enabled.

A Toputure TEB5 rider confirmed that the setup worked after receiving this correction together with the [separate GPX gearing advice](training-programs.md#a-gpx-route-makes-my-bikes-resistance-too-high-on-climbs-can-i-make-it-easier). See [the Watt Gain explanation](zwift.md#why-did-zwift-become-slower-after-i-lowered-watt-gain-even-though-speed-gain-is-still-1) for the distinction between power calibration and measured speed, and [the Toputure setup](bike-troubleshooting.md#my-toputure-teb5-reports-unrealistically-high-watts-in-qz-or-mywhoosh-is-there-a-dedicated-power-formula) for the model-specific option.

## MyWhoosh Running receives treadmill speed but does not control incline, or the grade is too low. What should I check?

When QZ can already move the physical treadmill incline manually, check the running-device pairing and MyWhoosh's own gradient setting before modifying QZ's incline calibration.

1. In QZ, leave **Enable Virtual Device** and **Virtual Device Bluetooth** on. Under **Treadmill Options**, turn **Treadmill as a Bike** off.
2. If MyWhoosh connects QZ under **Cadence** instead of **Run Speed**, turn off **Garmin Bluetooth Sensor** under **Garmin Options**, restart QZ, and pair QZ in the **Run Speed** field of MyWhoosh Running. This changes the advertised device type; a Garmin running-sensor setup may need that option re-enabled when used separately.
3. Confirm that QZ is recording a session and that speed updates in MyWhoosh.
4. In MyWhoosh, set **Gradient** to **100%** if you want the full route gradient. A reduced gradient setting can reduce the grade sent to QZ even while speed works.
5. Match QZ's **Inclination Step** to the physical treadmill's supported increment. Test a modest climb with the treadmill's stop control accessible.

**Confirmed setup:** A Megagym Infinity Pro owner using QZ on a phone and MyWhoosh on a computer confirmed speed pairing under Run Speed after disabling Garmin Bluetooth Sensor, followed by automatic physical incline after setting MyWhoosh Gradient to 100%. The treadmill accepted whole-percentage incline increments with **Inclination Step = 1** and **Simulate Inclination with Speed** off. See the [whole-percent incline guidance](treadmill-troubleshooting.md). This confirms automatic incline on that setup, not automatic speed control by MyWhoosh or support for every treadmill or same-device setup.

**Discovery on Android:** If MyWhoosh on a second device cannot see QZ at all, rename the Android phone to a short device name (four characters or fewer) and restart QZ; see the [Bluetooth advertising FAQ](../qz_faq_public.md#24-ble-advertising-error-on-android-cannot-start-advertising-in-closingstate). A NordicTrack C960i owner confirmed this restored discovery with QZ on a Samsung phone and MyWhoosh on iOS. This confirms pairing, not automatic speed control. Remote Stop did not stop the belt in that test; use the treadmill's physical STOP.

**Treadmills without an incline motor:** A MY-HI B50 owner using QZ on iPhone and MyWhoosh Running on a separate Android tablet confirmed in iOS TestFlight 2.22 (1856) that the **Target Incline** tile followed the MyWhoosh free-run gradient, including downhill values, after previously staying fixed. The same test build contained extra gradient logging, so the cause of the earlier behavior was not isolated. This confirms incoming virtual grade on that setup, not physical incline or automatic speed control. Keep **Treadmill Options > Simulate Inclination with Speed** off if you want to maintain the selected physical belt speed: that existing option converts inclination requests into physical speed changes; it is not solely a change to the speed sent to the training app.

## Can MyWhoosh slow my avatar uphill without changing the speed of my flat treadmill?

Yes, in builds with **Settings > Treadmill Options > Reduce Virtual Speed Uphill**. Enable this option and leave **Simulate Inclination with Speed** off. Pair QZ to MyWhoosh Running as the virtual running speed source and test with the physical belt at a comfortable constant speed.

QZ consumes incoming route gradients for the virtual speed calculation instead of passing them to the physical incline/speed controller. The goal is to represent equivalent running effort: the virtual speed decreases uphill, but the belt speed and local speed reading do not change in response to the route. Downhill does not add a virtual speed bonus. This option is off by default and is meant for flat treadmills, not for combining with automatic physical gradient control.

An iOS TestFlight **2.22 (1862)** tester with a treadmill without an incline motor confirmed that the physical belt stayed at 8.9 km/h while MyWhoosh's displayed speed decreased to 7.4 km/h at a 4% uphill grade and returned to 8.9 km/h on a downhill section. The setting and virtual-grade handling are present in current master; its availability in any particular stable store build should be checked separately.
