# Integrations and authentication

## Where do I connect QZ to Strava if I cannot find the option in Settings?

Open QZ's **left sidebar** and **scroll down to the Strava banner** near the bottom of the menu. Tap it to start connecting your Strava account. The banner may be below the visible portion of the menu; it is not necessary to look for a separate Settings toggle.

This location is verified in QZ's sidebar implementation and was confirmed in support when scrolling down revealed the missing option.

## QZ Companion's floating window stopped working on my TV. What should I check first?

Check that the TV running **QZ Companion** and the device running the main **QZ app** are on the same local network. Temporarily disable any active **VPN**, then retry the floating window. Also check the floating-window icon at the top left of the main QZ app.

In a confirmed NVIDIA Shield setup, a VPN left enabled prevented both floating-window layouts from working; removing that interference resolved the problem. Check this before changing window layouts or reinstalling the apps. For a similar network check affecting ROUVY rather than QZ Companion, see the VPN guidance below.

## Can I use QZ to get treadmill data into Garmin without Zwift or another training app?

Yes. There are two different approaches depending on whether you want the Garmin watch to receive the treadmill metrics live or you only want the completed activity in Garmin Connect.

### Option 1: send speed and distance live to a Garmin watch over ANT+

On Android, QZ can connect to a supported treadmill over Bluetooth/FTMS and retransmit treadmill speed and distance using the **ANT+ SDM/footpod profile**.

Your Garmin watch can then pair with QZ as a footpod or speed/distance sensor and record the treadmill activity directly. Zwift, Kinomap, and similar training apps are not required for this setup.

The Android device running QZ must be able to **transmit ANT+**. If the phone or tablet does not have usable native ANT+ support, a compatible USB ANT+ dongle with the appropriate USB/OTG adapter can be used. Make sure the dongle supports transmission, not only reception.

On Android devices that rely on an external USB ANT+ stick, the ANT stack may also require the **ANT Radio Service** and **ANT USB Service** components. If Android does not recognize the stick for ANT+ use, install those two ANT service components, reconnect the stick through USB/OTG, and restart QZ. In a confirmed support case, an Android phone could then use QZ to broadcast trainer/power/speed data that became visible on a Garmin device.

### Option 2: upload the completed QZ workout to Garmin Connect

If you do not need the Garmin watch to receive the treadmill data live, QZ can record the workout itself and upload the generated **FIT activity** to Garmin Connect.

In this setup the watch does not need to be paired to QZ as an ANT+ sensor. Configure the **Garmin Connect** integration in QZ, verify the login, and record the session; QZ can then upload the completed **FIT activity** to Garmin Connect.

**For Garmin Training Effect-related FIT data**, enable the optional **Garmin device / Training Effect** setting in QZ's Garmin options before recording. This setting is **disabled by default**. The FIT exporter then writes Garmin device identity and training-effect-related fields instead of its ordinary device identity. A user confirmed that ordinary Garmin Connect login and activity upload worked; the optional setting's effect on their Training Effect display was **not separately confirmed**. Garmin Connect determines which metrics it accepts and displays, so a VO2max estimate or Training Effect score is **not guaranteed** merely by uploading a workout.

**Garmin Venu 4 missing from the FIT device list:** In **Settings > Garmin Options**, enable **Use Garmin device in the FIT file**, then select **Venu4** (45 mm) or **Venu4S** (the smaller model) under **Garmin device for FIT file**. If the entry is missing in an older build, update QZ. An Android user on 2.20.29 confirmed that the Venu4 entry appeared after joining the [Google Play beta](https://play.google.com/apps/testing/org.cagnulen.qdomyoszwift) and updating from the store. The exact beta build and the resulting Training Effect were not verified. This setting changes the identity written to new FIT files; it is not a live watch-pairing setting.

Choose **ANT+ SDM/footpod** when you want the watch itself to see and record the treadmill speed/distance during the workout. Choose **Garmin Connect FIT upload** when your main goal is simply to have the finished activity and its metrics in Garmin Connect.

## Can I use a basic indoor bike with a Bluetooth cadence sensor in MyWhoosh through QZ?

Yes. QZ can use a compatible Bluetooth cadence sensor as the bike data source and expose a virtual bike/trainer that MyWhoosh can connect to.

1. Open **QZ Settings > Accessories** and select the Bluetooth sensor under **Cadence sensor**, then confirm the selection.
2. Enable the option that uses the **cadence sensor as a bike**.
3. Confirm that cadence is updating in QZ before opening MyWhoosh.
4. Run MyWhoosh on a separate device and pair the virtual QZ trainer, or use the [supported iOS same-device workflow](ios.md#can-i-run-qz-together-with-zwift-or-mywhoosh-on-the-same-iphone-or-ipad) if your installed iOS build supports it.

When MyWhoosh lists the virtual QZ devices, select **Wahoo KICK 0000** as the **Power Source**. If MyWhoosh also shows a separate **Controllable/Trainer** field, select **Wahoo KICK 0000** there as well.

**Wahoo HRM** is only QZ's virtual heart-rate device, so select it only in MyWhoosh's heart-rate field if you also want QZ to forward heart rate.

In a confirmed support case, selecting the external cadence sensor in QZ restored cadence immediately; the `cadence_sensor_as_bike` setting is also part of QZ's current device-discovery configuration.

If QZ receives cadence and calculates speed but MyWhoosh cannot discover its virtual trainer, verify **Enable Virtual Device** and **Virtual Device Bluetooth** are both enabled in QZ's virtual-device settings. Save and restart QZ, then look for QZ under **Power Source** in MyWhoosh rather than **Speed Sensor**. In a confirmed support case, enabling the previously disabled virtual device restored the connection.

### Can I also ride in Zwift with a cadence-only stationary bike?

Yes. With **Cadence Sensor as a Bike** enabled and a compatible sensor supplying cadence, pair QZ's virtual bike as the Power Source in Zwift. Zwift needs speed or power to move the avatar; cadence alone is not sufficient. In the normal QZ cadence-sensor bike mode (without a model-specific or custom power calculation), QZ estimates watts from heart rate while pedaling. Without heart rate it uses an approximate cadence-based value, and it reports zero watts when cadence is zero.

If you have a compatible Bluetooth chest strap, select it in **Settings > Heart Rate Options > Heart Belt Name**, restart QZ and verify live heart rate in QZ itself. Pair QZ's forwarded heart-rate sensor in Zwift if you want to display heart rate there. Under **Power from Heart Rate Options**, the **Session 1 Watt / Session 1 HR** and **Session 2 Watt / Session 2 HR** values define the estimated power-versus-heart-rate relationship; use independently measured reference values if calibrating it. These are estimates, not measured power, and do not provide remote control of a manual resistance knob. This setup is verified in QZ's current cadence-sensor driver and power calculation, not a hardware test of every cadence sensor or bike.

## My CYCPLUS C3 cadence sensor stops reconnecting to QZ when I use Incyclist. What should I do?

If you use a CYCPLUS C3 in cadence mode on an older elliptical or cross-trainer, connect the physical sensor to QZ first and use QZ as the bridge to Incyclist.

1. Fully close Incyclist on the computer and any other app that might connect directly to the C3.
2. Wake the sensor by moving the machine, then start QZ. For a sensor-only setup, select the sensor under **Settings > Accessories > Cadence Sensor Options** and enable **Cadence Sensor as a Bike**.
3. Wait until QZ displays live cadence before starting Incyclist.
4. Open Incyclist and connect it to QZ's virtual bike rather than directly to the C3. If the downstream connection does not complete, restart Incyclist without interrupting the working QZ-to-sensor connection.

In a confirmed support case, fully closing Incyclist before connecting QZ eliminated the C3 reconnection problem and the sensor connection remained stable without removing its battery. Incyclist occasionally still needed a restart to establish its own connection. This is a confirmed startup-order workaround, not proof of a defect in either app.

If Incyclist continues moving after cadence reaches zero, it may be simulating coasting independently. See [the cadence-sensor speed FAQ](bike-troubleshooting.md#why-can-qz-speed-fall-slowly-after-i-stop-pedalling-with-a-cadence-sensor) to distinguish QZ's speed calculation from the downstream app's virtual speed. A rider also confirmed that increasing the power reported by QZ made the simulated speed more suitable for their elliptical; this is a simulation preference, not a measured power calibration.

## Can I use a Bluetooth power meter or trainer power service as the bike source in QZ?

Yes. If the Bluetooth device is fundamentally being detected as an external power sensor rather than as a complete bike, QZ can promote that sensor to the bike data source.

1. Select the device as the **Power Sensor** in QZ.
2. Enable **Power Sensor as a Bike**.
3. If the same physical device is also selected under **Bike Options > FTMS Bike**, set **FTMS Bike** to **Disabled** so QZ does not also initialize it through the FTMS-bike path.
4. Confirm that power and the available sensor metrics are updating on the QZ main screen before opening the downstream training app.
5. Then pair the virtual QZ bike/trainer in the training app instead of pairing the physical power sensor directly there.

The `power_sensor_as_bike` option is part of QZ's current device-discovery configuration and changes how a selected power sensor is treated by QZ. This is useful for setups where the physical device provides usable cycling power data but is not otherwise selected as QZ's primary bike.

If a trainer or smart roller suddenly applies unexpectedly high physical resistance as soon as QZ connects, check this configuration before changing resistance mappings. Do not configure the same device simultaneously as an FTMS Bike and as a Power Sensor used as a bike. Keep it selected as the **Power Sensor**, enable **Power Sensor as a Bike**, disable **FTMS Bike**, and restart QZ. In a confirmed support case with smart rollers, this removed the unexpected resistance applied at connection time.

In another confirmed support case, QZ could see the physical trainer/power source but was not exposing the expected bike data path until **Power Sensor as a Bike** was enabled; after enabling it, the setup began working.

A BKOOL Air rider also confirmed that QZ could record power, cadence, calculated speed and distance with the BKOOL Air selected as the power sensor and a separate cadence sensor supplying cadence. For this sensor-only arrangement, use the power sensor as the bike, keep the separate cadence sensor as an accessory rather than the primary bike, and use speed calculated from power. That test confirms local data collection, not automatic resistance control or a completed MyWhoosh ride.

If the same sensor is also selected as **Cadence Sensor** and QZ shows power but zero cadence/speed, try setting **Settings > Accessories > Cadence Sensor** to **Disabled**, leaving the device selected as **Power Sensor**, **Power Sensor as a Bike** enabled and speed calculated from power enabled. Restart QZ and check its dashboard before opening a training app. A user on iOS test build 1817 confirmed the local metrics returned after this change. This applies when the bike/power source already supplies usable cadence data; keep a genuinely separate cadence sensor selected if needed. The subsequent MyWhoosh connection was not yet verified.

## Can QZ send live cycling cadence and power to an Apple Fitness+ workout using an Apple Watch?

Yes. QZ can expose a standard Bluetooth Cycling Power sensor to the Apple Watch so Fitness+ can receive cycling metrics during its own workout, rather than requiring a separate QZ-recorded Apple Health workout.

A rider using an **Echelon Connect Sport** confirmed this setup with QZ on an iPad and Fitness+ on the iPhone paired with the Apple Watch. After pairing the iPad as a health device on the watch, a 10-minute Fitness+ cycling workout worked and **live cadence (RPM) was displayed directly on the Fitness+ workout screen**.

1. Close the official bike app, connect the bike to QZ on the iPad, and verify that live cadence and power are updating.
2. In QZ's **Experimental Settings**, enable **Enable Virtual Device** and **Virtual Device Bluetooth**.
3. Under **Garmin Options**, enable **Garmin Bluetooth Sensor**. Despite its name, this mode exposes a standard Bluetooth Cycling Power sensor on iOS, including cadence. Leave **Bike Power Sensor** off for this setup.
4. Fully close and restart QZ, reconnect the bike, start pedaling and keep QZ in the foreground.
5. On the Apple Watch, open **Settings > Bluetooth > Health Devices** and pair the device running QZ (the iPad in the confirmed setup).
6. Start the Fitness+ cycling workout on the iPhone. A separate workout in the QZ Apple Watch app is not needed.

**Can I swap the iPhone and iPad?** The reversed arrangement (QZ on the iPhone paired with the watch, Fitness+ on the iPad) has not yet been confirmed. The Apple Watch may not discover its own paired iPhone as an external Bluetooth cycling sensor. You can try the same settings, but if the iPhone does not appear under Health Devices, use the confirmed two-device arrangement or run QZ on another compatible device separate from the watch's paired iPhone.

Live cadence was explicitly confirmed in the 10-minute test. Power in the completed Fitness+ workout summary has not yet been separately confirmed. Resistance remains available on QZ's dashboard; do not assume that Fitness+ displays resistance.

**Do not start a separate QZ workout on the Apple Watch when using Fitness+.** Starting the Fitness+ workout takes over the watch's active workout session and can interrupt the QZ Watch app's live heart-rate forwarding. If you want the bike metrics in Fitness+ itself, let Fitness+ own the watch workout and use QZ on the separate iPad only as the Bluetooth cycling sensor. Heart rate is then recorded by Fitness+ on the watch, but is not necessarily shown on QZ's iPad dashboard.

This simplified arrangement has also been confirmed with a **Matrix ICR50**: QZ reads the bike over FTMS on the iPad, and the rider reported that cadence and calories were captured on the watch and workout data was retained in Apple Fitness without running QZ on the iPhone or Apple Watch. Live heart rate on the QZ iPad dashboard was not achieved in that arrangement.

See also the [Apple Fitness Plus QZ Integration wiki](https://github.com/cagnulein/qdomyos-zwift/wiki/Apple-Fitness-Plus-QZ-Integration).

## Can I use an Apple Watch for treadmill cadence while taking heart rate from a chest strap?

Yes. QZ can receive cadence from the QZ Apple Watch app while the watch supplies heart rate from a Bluetooth chest strap paired directly to the Apple Watch.

For example, with a smart treadmill, Apple Watch, and a Bluetooth heart-rate strap:

1. Pair the heart-rate strap with the **Apple Watch** in the watch Bluetooth settings.
2. Run the QZ app on the iPhone and the QZ companion app on the Apple Watch during the workout.
3. The Apple Watch can provide treadmill cadence to QZ, while the heart-rate value used by the watch comes from the paired external strap.
4. QZ can then record the treadmill metrics together with the cadence and heart-rate data.

You do not need to pair the chest strap separately to QZ for this setup. QZ's current treadmill code includes Apple Watch cadence handling, and its external heart-rate path explicitly supports Apple Watch heart-rate data.

The direct Apple Watch cadence input in the current treadmill code is iOS-only. An Android FitPro treadmill console user reported receiving Apple Watch heart rate but not cadence, even though cadence appeared in the Watch app. Receiving relayed heart rate on Android does not establish support for relayed Apple Watch cadence.

## Can QZ bridge a trainer and heart rate to Zwift on Apple TV over Wi-Fi so Bluetooth remains available for Zwift Click?

Yes. QZ supports the Wahoo DIRCON-compatible Wi-Fi virtual-trainer path. This can be useful on Apple TV when you want Zwift to receive the trainer data and heart rate through QZ over the local network while keeping Apple TV's Bluetooth connection available for a Zwift Click controller.

A typical setup is:

1. Connect the physical trainer and heart-rate sensor to QZ.
2. Enable QZ's **Wahoo DIRCON / Wi-Fi** compatibility option.
3. Make sure the device running QZ and the Apple TV are on the same local network.
4. In Zwift on Apple TV, select the virtual QZ/Wahoo trainer exposed over Wi-Fi for the trainer connection and use the heart-rate data forwarded by QZ.
5. Pair the Zwift Click controller directly to Zwift on the Apple TV over Bluetooth.

This avoids using separate Apple TV Bluetooth connections for both the physical trainer and heart-rate sensor. QZ's current virtual-bike implementation includes DIRCON support, and the project documents DIRCON as a Wi-Fi-only path for sending QZ data to Zwift.

## Can I use Zwift Ride virtual gears with Kinomap through QZ?

Yes. QZ can use the Zwift Ride controllers for shifting while Kinomap connects to QZ as the virtual trainer.

For this setup:

1. Enable **Zwift Play** in **QZ Settings > Accessories**.
2. Wake the Zwift Ride controllers before starting QZ so QZ can discover them.
3. In **Bike Options**, keep **FTMS Bike** set to **Disabled** unless you specifically need to force a particular FTMS bike implementation.
4. Start QZ and verify that the controllers are connected, then pair the QZ virtual trainer in Kinomap.

If the controllers appear connected but gear changes do not work in Kinomap, check **FTMS Bike** first. Selecting a trainer model there can make QZ use the wrong bike path for this setup. In a confirmed support case, changing **FTMS Bike** from a KICKR model back to **Disabled** restored virtual shifting immediately.

If QZ does not detect the Zwift Ride/Play controller after enabling the option, fully restart QZ with the controller awake. The controller option is applied during QZ startup. In a confirmed support case, enabling the Zwift controller option before starting QZ restored virtual shifting in MyWhoosh; selecting **FTMS** when adding the QZ virtual trainer in Kinomap then made the same setup work there as well.

**Van Rysel D500:** If QZ's virtual gear number changes and resistance changes when riding with QZ alone, but no longer changes with Kinomap controlling the trainer, update to a build containing the merged [FTMS simulation gear replay fix (#6355)](https://github.com/cagnulein/qdomyos-zwift/pull/6355). It reapplies the last accepted simulation grade immediately when a local virtual gear changes, rather than waiting for the next grade command from Kinomap. An Android D500 owner explicitly confirmed that virtual gearing worked again in Kinomap with the December 24, 2026 nightly APK. This confirms the resistance response in simulation mode, not ERG or MyWhoosh. The same owner subsequently confirmed that the gears changed one at a time after following the [Buttons debouncing guidance](zwift.md#zwift-ride-or-play-shifts-more-than-one-virtual-gear-per-press-what-can-i-try), with resistance still working. See the [Android test-build installation guidance](android.md).

## How do I connect an ART.IS Cross AS6 (ChangYow SM5081E BLE) to ROUVY through QZ over Wi-Fi?

A rider confirmed this **two-device Android setup** with an **ART.IS Cross AS6** indoor bike (ChangYow SM5081E BLE, firmware 21, advertised as `AS6-0185`), QZ on a Xiaomi 11T Pro phone, and ROUVY on a Lenovo Android tablet. Both Android devices were on the **same home Wi-Fi network**.

**Connection topology:** the physical AS6 bike connects **only to QZ over Bluetooth** on the phone; ROUVY connects to **QZ's virtual trainer over Wi-Fi** on the tablet. Pairing ROUVY directly to the physical bike while QZ is using it can cause the applications to interfere with one another.

### 1. Connect the physical bike in QZ

1. Power on the bike and enable **Bluetooth and Wi-Fi** on the phone.
2. In QZ, select the AS6 (`AS6-0185` in this example) as the physical bike. In this case, the rider used the **Manual Device** selection; if your FTMS bike needs explicit selection, check **Bike Options > FTMS Bike**.
3. Confirm **live power, cadence, and speed** in QZ *before* starting ROUVY.

The tested bike exposes the standard **Fitness Machine Service (0x1826)**, **Indoor Bike Data (0x2AD2, notify)**, **Fitness Machine Control Point (0x2AD9, write/indicate)**, and supported resistance/power ranges (**0x2AD6 / 0x2AD8**).

### 2. Configure the QZ virtual trainer

These are the **settings used in the successful test** (not a claim that every toggle is required for every bike):

| QZ setting | Value |
| --- | --- |
| Enable Virtual Device | **ON** |
| Virtual Device Bluetooth | **OFF** |
| ROUVY Compatibility | **ON** |
| Wahoo Direct Connect / DIRCON | **ON** |
| MyWhoosh Compatibility | **OFF** |
| Virtual Heart Only | **OFF** |
| Manual Device | **AS6-0185** (the bike's actual advertised name) |

**Debug Log** was also enabled during troubleshooting, but it is not required for normal riding.

### 3. Pair ROUVY on the second Android device

1. Enable **Wi-Fi** on the ROUVY tablet and connect it to the **same local network** as the QZ phone. In this successful setup, tablet **Bluetooth was OFF**.
2. Enable **Wi-Fi Connectivity** in ROUVY.
3. Wait for ROUVY to discover QZ's virtual Wi-Fi trainer; the confirmed setup displayed **`ELITE AVANTI 01234 W (Wi-Fi)`**. The advertised name may vary with QZ version/settings.
4. **Crucial:** select **that same Wi-Fi virtual trainer twice in ROUVY: once under Smart Trainer and again under Power**.
5. Start a short ride and verify that power updates and the rider moves.

**Symptom and fix:** if ROUVY opens the ride but the avatar remains stationary and the activity automatically pauses, check the **Power** selection first. In the confirmed test, pairing the virtual trainer only as **Smart Trainer** was insufficient; adding **Power** made the ride start and work normally.

### 4. Reliable startup order

1. Turn on the AS6 bike.
2. Open QZ on the phone and wait for live bike metrics.
3. Open ROUVY on the tablet.
4. Select QZ's Wi-Fi trainer as **both Smart Trainer and Power**.
5. Start the ride.

For **virtual shifting** while ROUVY sends gradients, see [Can I use QZ virtual gears with ROUVY?](#can-i-use-qz-virtual-gears-with-rouvy). This successful report confirms the Wi-Fi bridge and moving rider; it does not separately document a full virtual-gearing or gradient-resistance test.

## ROUVY on Mac cannot discover QZ's ELITE AVANTI Wi-Fi trainer. What should I try?

If QZ on an iPhone connects to the physical trainer but ROUVY on macOS does not list the virtual **ELITE AVANTI** trainer over Wi-Fi/DIRCON, temporarily **turn off Bluetooth on the Mac (not the iPhone)** and refresh ROUVY's device list.

1. Connect the physical trainer to QZ on the iPhone over Bluetooth and confirm live metrics are updating.
2. Enable **Enable Virtual Device**, **ROUVY Compatibility**, and **Wahoo DIRCON** in QZ. Keep QZ in the foreground.
3. Connect the iPhone and Mac to the same local Wi-Fi network. Verify that ROUVY has **Local Network** permission in macOS and that **Wi-Fi Connectivity** is enabled in ROUVY itself.
4. Turn off Bluetooth on the Mac, leaving Wi-Fi enabled. Keep Bluetooth enabled on the iPhone so QZ can communicate with the physical trainer.
5. Refresh the device list in ROUVY and select QZ's **ELITE AVANTI (Wi-Fi)** virtual trainer under both **Smart Trainer** and **Power**. The advertised name may include a numeric suffix (for example, `ELITE AVANTI 01234 W`).
6. Start a test ride and check the response to virtual gear changes and resistance.

This workaround was confirmed with a **Saris H3**, QZ **2.21.6** on iPhone, and ROUVY **4.8.4.253** on a MacBook Air. After Mac Bluetooth was turned off and ROUVY refreshed, the virtual trainer appeared and connected; both a hill climb and a flat ride worked, including virtual shifting and resistance changes through QZ. No trainer-driver change or newer QZ build was required.

The exact reason for the discovery failure is unconfirmed; successful Bonjour discovery or a TCP test on port 36866 does not by itself prove that ROUVY has paired with QZ.

**iPad receiving ROUVY:** A ProForm owner also confirmed successful pairing with QZ on an iPhone using **Rouvy Options > Rouvy Compatibility**, **Enable Virtual Device** and **Wahoo direct connect** enabled, with **Virtual Device Bluetooth** and **MyWhoosh Compatibility** disabled. Keep the existing working physical-bike connection unchanged. Temporarily turn Bluetooth off on the receiving iPad (not the iPhone), leave Wi-Fi enabled, restart ROUVY and pair the ELITE AVANTI Wi-Fi device as both Smart Trainer and Power. There is no separate Virtual Device Elite switch; ELITE AVANTI is the advertised compatibility name. Re-enable iPad Bluetooth after testing; continued operation with it restored was not independently confirmed. If the workaround fails, see [DIRCON/Wi-Fi diagnostic intake](../support-diagnostics/virtual-device-settings.md). You can re-enable Mac Bluetooth after the ride; discovery with Bluetooth restored was not tested in this case.

### QZ receives trainer data, but ROUVY cannot connect after a settings change

Before changing the working physical trainer or controller configuration, search QZ Settings for **Enable Virtual Device** and make sure it is on. **ROUVY Compatibility** alone does not enable the virtual device. For the Bluetooth bridge, also keep **Virtual Device Bluetooth** on; for a Wi-Fi bridge, use the DIRCON setup above instead. Fully restart QZ, confirm live power/cadence, then reopen ROUVY and pair QZ's virtual trainer as Smart Trainer and Power.

A Wahoo KICKR rider with working Zwift controllers confirmed that re-enabling the previously disabled **Enable Virtual Device** restored the ROUVY connection. No trainer-driver or controller change was needed for this connection fix.

## ROUVY sees QZ's Wahoo KICKR virtual trainer but never finishes connecting. What should I check?

If ROUVY on a computer detects **Wahoo KICKR 0000** from QZ but remains on the connecting spinner, check whether a **VPN is enabled on the phone running QZ**. Temporarily disable the VPN and retry the connection, keeping QZ and ROUVY on the same local network. A VPN can interfere with local-network discovery or communication even when the virtual trainer is listed.

This fixed a reported iPhone-to-Mac ROUVY connection: the same setup connected normally on a second iPhone, and disabling the VPN on the original iPhone restored its connection too. You do not need to change your virtual gear settings just to test this network issue.

## Can I use QZ virtual gears with Rouvy?

Yes. QZ can manage virtual gear changes while ROUVY controls the bike or trainer through QZ. ROUVY continues sending terrain/grade changes, while QZ applies the current virtual gear on top of the resistance requested for the route.

You can change QZ virtual gears using several controls, depending on your setup:

- the **Gear - / Gear +** buttons in QZ;
- a **CYCPLUS BC2** handlebar controller;
- **Zwift Click**, **Zwift Play**, or **Zwift Ride** controllers;
- a Bluetooth media/volume remote when **volume buttons change gears** is enabled;
- on a supported RENPHO bike, the physical resistance knob when the RENPHO knob-to-gears option is enabled.

To use a **CYCPLUS BC2** as the gear controller, enable **CYCPLUS BC2** under **QZ Settings > Accessories** so QZ connects to the controller. In a confirmed setup, enabling this option made the BC2 shifts work while QZ continued to bridge the bike to ROUVY.

When **QZ owns the virtual gears**, ROUVY does not display QZ's local gear number natively. Keep QZ's **Gear** tile visible. Alternatively, with a controller supported directly by ROUVY, ROUVY can own the virtual shifting and display its own gear number.

### Can I see my virtual gear in ROUVY with a CYCPLUS BC2?

Yes. On a recent QZ build supporting this integration, use a different controller pairing arrangement:

1. Disable **CYCPLUS BC2** under QZ **Accessories**, enable **Get Gears from Zwift** under **Zwift Options**, and enable **ROUVY Compatibility**.
2. Restart QZ and pair ROUVY with QZ's virtual trainer as usual.
3. Wake the BC2 and pair it directly in ROUVY through the **Cycling remote control** tile. Enable **Virtual Shifting** on ROUVY's **Smart trainer** tile and select the desired gear configuration.
4. Check that ROUVY displays the current gear and that the bike responds to shifts. Do not connect the BC2 to both applications at once.

A Tunturi E60 rider using ROUVY on Android confirmed that this arrangement worked with ROUVY's **1×24** configuration. On recent QZ nightly builds, **ROUVY Options** also contains a gear-profile setting (`rouvy_virtual_gearing_profile`); this setting exists in the current QZ code, but the rider's preferred alternative ratios have not yet been tested. See [ROUVY's virtual shifting instructions](https://support.rouvy.com/hc/en-us/articles/47277356759441-Virtual-Shifting-setup-settings-and-troubleshooting).

### Confirmed RENPHO R-Q002 + ROUVY + CYCPLUS BC2 setup

A real-world setup has been tested successfully with:

- **RENPHO R-Q002 / R-Q002 E** smart bike;
- QZ running on an iPhone;
- ROUVY running on a MacBook Pro;
- **ROUVY Compatibility** enabled in QZ, with ROUVY connected to QZ over the Wi-Fi/DIRCON virtual-trainer path;
- **Bike Resistance Offset = 8** for this rider;
- a **24-gear Custom Gear Table**;
- a **CYCPLUS BC2** on the handlebars for Gear - / Gear +.

In this configuration the route still changes resistance automatically with the terrain, while the BC2 changes the QZ virtual gear. This is especially useful on descents: instead of spinning out when the route reduces the base resistance, the rider can shift into a harder virtual gear and keep useful pedal resistance.

The RENPHO physical knob can also be used first to tune and test the virtual gear range. Once the preferred range is established, the BC2 can take over handlebar shifting without changing the underlying ROUVY terrain-response setup.

`Bike Resistance Offset = 8` and the exact 24-gear table are values from this confirmed setup, not universal defaults. Other riders may prefer a different baseline or gear table.

![ROUVY ride with the QZ Gear tile visible through iPhone Mirroring and a 24-gear guide](images/rouvy-renpho-bc2-gears.webp)

![Longer ROUVY ride showing QZ virtual gearing with the RENPHO R-Q002 setup](images/rouvy-renpho-bc2-ride.webp)

*Screenshots courtesy of Colby Brannon, shared with permission.*

If using a Bluetooth media/volume remote instead, QZ handles volume-up and volume-down key events as gear controls when the corresponding option is enabled. On Android, the system volume overlay may still briefly appear when those keys are pressed; that does not prevent QZ from using the key presses as gear changes.

### Confirmed Tacx Flux 2 + ROUVY + Zwift Click V2 setup

A rider using QZ and ROUVY on separate Android phones reported that ROUVY connected to QZ's **ELITE AVANTI** virtual trainer and that QZ detected the Click V2 after it was first woken using the Zwift app. For QZ-owned shifting, close Zwift after waking the controller so QZ can connect to it. The rider had been advised to update from QZ 2.20.29 to the current Android beta; the exact installed build was not reported. The report confirms the connection and controller setup, not the calibration of the lowest gear or equivalence to outdoor gear ratios.

## Can I keep my ProForm TDF bike's physical gears under manual control while ROUVY changes its incline?

On a supported ProForm TDF bike with independently adjustable physical incline and electronic resistance, try disabling **Zwift Force Resistance** in QZ's **Experimental Settings**. Despite the setting name, this can affect the ROUVY bridge as well.

A rider using a ProForm TDF (PFEX01218C.0) explicitly confirmed that after turning this option off, the bike continued physically tilting to follow ROUVY terrain while the rider could select the bike's own electronic resistance levels without them being immediately overridden. Verify both functions separately on your own model.

If QZ's **Resistance** tile matches the bike's own gear number, you are using the bike's physical resistance levels, not necessarily QZ's virtual gear table. **Gears Gain** adjusts QZ's virtual gear steps; it does not increase the maximum resistance of the bike's own 26-level system. If the highest physical gear is too easy, compare the bike's standalone resistance at the same incline and cadence before changing QZ gearing settings.

## How do I follow Peloton resistance targets when my bike uses a different resistance scale?

Do not try to make the bike's native resistance scale match Peloton numerically. QZ calculates a separate **Peloton Resistance** value for supported bikes so you can follow the resistance target shown by a Peloton workout while the physical bike continues to use its own native levels.

If you only see the bike's normal resistance value:

1. Open **QZ Settings > Tiles**.
2. Find **Peloton Resistance** and make sure the tile is enabled.
3. Return to the main QZ screen and follow the **Peloton Resistance** tile during the workout rather than the normal **Resistance** tile.

For example, a bike whose native resistance stops at level 32 does not need to be remapped so that its normal tile reaches 40 or another Peloton number. The Peloton Resistance tile is the converted value intended for that purpose.

In a confirmed support case, enabling the Peloton Resistance tile immediately exposed the converted Peloton-scale value while the bike's normal resistance remained on its native scale.

### How do regular Peloton classes differ from Power Zone classes on a Tacx NEO trainer?

In a Power Zone ride, QZ derives target watts from the instructor's zones and your configured FTP, and a compatible trainer can use ERG control to follow them. In a regular resistance/cadence class, QZ instead follows the available Peloton resistance/cadence ranges. **T.Power(W)** represents target watts, while **FTP Zone** is calculated from your actual watts relative to FTP; a high displayed FTP zone in a regular class does not mean QZ is commanding that zone.

On the dedicated Tacx NEO driver with **Peloton Configuration** enabled under **Tacx Neo Options**, the Peloton-scale conversion uses **Conversion Gain** and **Conversion Offset** under Peloton Options. A regular class's mapped resistance is applied as simulated grade rather than direct watt targets. Increasing a positive gain reduces the physical grade requested for the same Peloton resistance target (with offset unchanged); a lower gain makes the grade steeper. Physical bike gearing also changes the load felt at that grade. A NEO 2T owner confirmed that selecting an easier physical gear made the regular rides substantially easier; the comparable warm-up tests used the same conversion gain and simulated grade. Gain and physical gearing should be adjusted for a comfortable baseline, not treated as universal calibration values.

Keep the **Peloton Resistance**, **Target Peloton Resistance**, **Watts**, **Cadence**, **FTP Zone** and **T.Power(W)** tiles relevant to your class type visible as needed. This is specific to the documented Tacx conversion path, not a universal rule for all bikes or a confirmation that a particular gain works for everyone.

## Peloton login from QZ stays on a spinning screen on an Echelon console. What should I try?

On some Echelon consoles, the built-in **Lightning** browser may no longer complete the Peloton authentication flow correctly. QZ can appear to remain on the spinning login screen even though the problem is actually the browser on the console.

If this happens:

1. Sideload a modern browser such as **Google Chrome** onto the Echelon console.
2. Set Chrome as the default browser.
3. Retry the Peloton login from QZ.

In a confirmed support case, replacing the built-in Lightning browser with Chrome immediately allowed the Peloton authentication flow to complete normally.

If changing the browser does not help, try opening the Peloton website directly in the console browser. If it also fails there, the issue is likely outside QZ itself.

## QZ says the Peloton login is successful, but it no longer detects my active workout. What should I try?

If QZ still reports a successful Peloton login but stops recognizing an active Peloton workout, changing the Peloton account password can refresh the authentication state even when simply signing out and back in does not help.

1. Change or reset the password for the Peloton account.
2. Update the saved Peloton password in QZ.
3. Restart QZ, confirm that the Peloton login succeeds, and open the workout again.

In a confirmed support case, signing out and back in did not restore workout detection, while changing the Peloton password did and the integration immediately started working again.

## Can QZ send cadence and heart rate to Peloton?

Yes, but use the **native Peloton app on iOS or Android** for this setup. QZ can expose cadence and heart-rate data through its Peloton compatibility path so that the native mobile app can receive them from QZ.

The **Peloton web app in a browser does not accept this live sensor data from QZ**. If you are using Peloton in a web browser, switching QZ settings will not make cadence or heart rate appear there.

For a supported bike or trainer:

1. Connect the physical equipment and, if needed, the heart-rate sensor to QZ.
2. Enable the Peloton compatibility option in QZ.
3. Run the native Peloton app on the device that will receive the virtual sensor data and pair the QZ-exposed cadence/heart-rate devices there.

This distinction is important when troubleshooting a setup that works in QZ but shows no live metrics in Peloton: first confirm whether Peloton is running as the native mobile app or in a web browser.

## Kinomap keeps reconnecting to an old device or does not use QZ correctly. What should I check?

When QZ is acting as the bridge between a physical bike and Kinomap, Kinomap should connect to the **virtual device exposed by QZ**, not directly to the physical bike.

If Kinomap has previously been paired with the bike or with older QZ virtual devices, remove those saved connections in Kinomap and set up the connection again. When Kinomap asks for the equipment type/brand, use the **FTMS** option and select the virtual QZ device.

Also avoid pairing the physical bike to the phone/tablet through the operating system Bluetooth settings. Let QZ establish the connection to the physical bike, then let Kinomap connect to QZ.

A useful two-device setup is:

1. Run QZ on the device that connects to the physical bike.
2. Run Kinomap on a second phone/tablet.
3. Remove stale/saved bike connections from Kinomap if it keeps selecting the wrong device.
4. In Kinomap, add the equipment again using **FTMS** and select QZ's virtual device.

In a confirmed support case, Kinomap had retained old connections and was interfering with the intended QZ bridge. Cleaning up those saved connections and using the FTMS path restored the expected connection and resistance behavior.

For a treadmill, select the treadmill equipment type in Kinomap. If QZ is receiving live speed but Kinomap on the second device cannot discover the virtual FTMS treadmill, ensure **Enable Virtual Device** and **Virtual Device Bluetooth** are enabled. On Android, the [short device-name workaround](../qz_faq_public.md#24-ble-advertising-error-on-android-cannot-start-advertising-in-closingstate) can help discovery even if no advertising error is visible to the user. A Merach T12 owner confirmed that changing the Android device name to four characters restored the Kinomap connection. Automatic incline remained unverified, so treat incline control separately.

## Can I use power-meter pedals instead of my connected bike's reported watts?

Yes, with a supported bike and compatible Bluetooth power meter. Keep the bike connected as QZ's main machine, select the pedals under **Settings > Accessories > Power Sensor**, confirm the selection, and fully restart QZ. Leave **Power Sensor as a Bike** disabled when the bike itself remains the main machine. Use **Watt Gain = 1** and **Watt Offset = 0** unless you intentionally need a correction.

This selects measured pedal power instead of the bike's power estimate; it does not recalibrate the bike's console. This is source-verified setup guidance, not a confirmed customer-specific calibration fix.

## How can I improve ERG power matching with an external power meter?

If your smart trainer or bike supports native ERG and its internal power reading consistently differs from your external power meter, QZ offers **External Power Meter ERG Bias Compensation** under **Settings > Bike Options** in builds containing [PR #4969](https://github.com/cagnulein/qdomyos-zwift/pull/4969).

1. Connect the trainer as the main machine and select the external power meter in **Settings > Accessories > Power Sensor**. Restart QZ after changing the sensor selection and verify that QZ displays the external meter's live power.
2. Enable **External Power Meter ERG Bias Compensation**. It is **off by default**, preserving the previous ERG compensation behavior. Changing this option does not require restarting QZ.
3. Start with the existing **Zwift ERG Watt Up Filter** and **Zwift ERG Watt Down Filter** values (10 W each by default). With bias compensation enabled, these settings limit how far QZ can increase or decrease the target sent to the trainer, respectively.
4. Compare a few steady ERG intervals with the option off and on, using the same power target, cadence and filter values. Increase the limits cautiously only if a persistent difference remains, and check that resistance stays stable.

QZ uses five-second averages of the trainer's raw power and the external meter's power to estimate their difference. After a three-second settling period following a target change, it adjusts the trainer target by the estimated bias, within the configured limits. For example, if the target is 200 W, the trainer reports 200 W and the external meter reports 220 W, a 10 W Down Filter limits the corrected trainer target to 190 W rather than switching compensation off when the difference exceeds the filter. QZ continues to report the external meter's measured power.

This feature is intended to correct a persistent measurement bias, especially in longer, steady ERG intervals. It is not a faster ERG controller, a trainer calibration procedure or a guarantee of exact target power. In a Saris/CycleOps Hammer hardware comparison, short 30/15-second intervals behaved similarly with compensation off and on, and the rider reported stable, usable behavior in both seated and standing efforts. Results may differ on other trainers. If the setting does not help, switch it off to restore the previous behavior immediately.

For troubleshooting, see [external power-match diagnostics](../support-diagnostics/external-sensors.md#external-power-match-correction-appears-ineffective-during-erg-workouts).

## Can a Garmin watch record QZ cycling power and cadence live from an iPhone over Bluetooth?

**Yes, with a compatible Garmin watch and QZ's Garmin Bluetooth Sensor mode.** This was confirmed with a Garmin Forerunner 265, an iPhone 15 Pro (iOS 26.6.1), QZ 2.21.6, and a Domyos Training Bike 900. The watch recorded power and cadence directly in its **Bike Indoor** activity.

1. Connect the bike or trainer to QZ and make sure its live **power and cadence** are updating.
2. Enable QZ's **Virtual Device** and **Virtual Device Bluetooth** options. Under **Settings > Garmin Options**, enable **Garmin Bluetooth Sensor**, then **fully close and restart QZ**. On iOS this is the important setting for this Garmin pairing method; **Bike Power Sensor** is not a substitute.
3. If Garmin pairing hangs or fails while the watch is connected to the same iPhone, **temporarily disable the watch's phone connection** (from its Controls phone icon, or **Settings > Connectivity > Phone > Status > Off**). Leave Bluetooth enabled on the iPhone so QZ can continue using the bike.
4. On the Garmin watch, go to **Sensors & Accessories > Add New > Power** (or **Search All**) and pair **PWR - QZ**. In the confirmed setup the initial pairing failed after roughly two minutes with the watch's phone connection on, but succeeded immediately after turning that phone connection off.
5. If the watch prompts for crank length or calibration, the confirmed setup did not need a calibration reminder or calibration; the rider accepted a crank-length value and continued.
6. Keep **QZ in the foreground** while riding and start **Bike Indoor** on the Garmin watch. After the workout, re-enable the watch's phone connection to sync the watch-recorded activity to **Garmin Connect** and onward to Strava if configured.

This is a **Bluetooth Cycling Power** connection, **not ANT+**: an iPhone cannot broadcast ANT+. QZ's Garmin Bluetooth Sensor mode advertises its cycling power service to the watch and may appear as **PWR - QZ** instead of the ordinary **HR - QZ** virtual heart-rate device. Success depends on Garmin model, firmware and pairing behavior, so the confirmed Forerunner 265 result is not a guarantee for every watch.

**Garmin Forerunner 965: pair the watch with the device running QZ first.** In [issue #5932](https://github.com/cagnulein/qdomyos-zwift/issues/5932#issuecomment-7140587837), a contributor found that the watch could not discover QZ's Cycling Power sensor even though QZ advertised service `0x1818` correctly and nRF Connect could see it. On a separate Android phone running QZ, pairing the watch with that phone over Bluetooth first made **PWR - QZ** discoverable. The watch then requested an additional Bluetooth pairing confirmation when adding the power sensor; accepting it allowed live power to reach the watch. When using QZ on an iPad, follow the same sequence: pair the Garmin with the iPad over Bluetooth first, then search **Sensors & Accessories > Add New > Power** and accept any pairing prompt on the iPad. This is a troubleshooting sequence for devices that do not discover QZ, not a prerequisite for every Garmin model.

**Garmin Connect and phone-link caution:** On the phone already linked to Garmin Connect, the contributor observed Garmin Connect reclaiming the Bluetooth connection and interfering with QZ sensor pairing. A separate phone or tablet running QZ without Garmin Connect can avoid this contention. Disabling the watch's phone link can also unlink it from Garmin Connect and require setting it up again; do not assume this step is reversible without reconfiguration.

**If the watch detects QZ but will not pair**, try the temporary phone-disconnect step above first. A previous Garmin Epix Pro Gen 2 report found QZ but could not complete pairing; the watch-specific workaround was not confirmed for that model. If live sensor pairing still does not work, QZ can instead record the workout and upload the completed **FIT activity** to **Garmin Connect** using its Garmin Connect / Garmin Upload integration. That alternative transfers workout metrics *after* the ride, without recording them natively on the watch.

**Garmin Edge 550:** an Echelon EX5 owner found that the Edge repeatedly reconnected to the phone running QZ, interrupting live power. Moving QZ and the bike connection to a dedicated iPad resolved that problem. Use the Garmin Bluetooth Sensor mode above, pair the Edge with **PWR - QZ**, and start/end the indoor ride on the Edge itself. Disable QZ's Garmin and Strava uploads on the iPad if the Edge handles syncing, to avoid duplicate activities. The owner confirmed continuous use of QZ as a power sensor and the Edge's native activity syncing to Garmin Connect and Strava. This does not independently verify every Garmin training metric.

## Can QZ and ROUVY run on the same Android tablet and connect through QZ's virtual Bluetooth trainer?

**Not with the usual QZ virtual-Bluetooth-to-ROUVY pairing workflow.** In a reported Android tablet setup, both apps could launch, but ROUVY did not discover QZ's virtual trainer on that same tablet. The established working arrangement used **QZ on an Android phone** and **ROUVY on a separate computer**.

For this workflow, connect the physical trainer to QZ on the first device, keep QZ's virtual device and virtual Bluetooth enabled, and select **QZ's virtual trainer** as the power/controllable device in ROUVY on the second device. Do not pair ROUVY directly to the physical trainer if you want QZ to act as the bridge.

**Zwift is different:** QZ can be kept running alongside Zwift on a supported Android device using the **Android Notification** setting under Experimental Settings, subject to Android's background/battery restrictions. That same-device Zwift capability should not be taken as evidence that ROUVY supports the same local virtual-Bluetooth pairing.

## Garmin Connect or Strava shows twice the running cadence displayed in QZ. How can I fix the exported activity?

If QZ displays the correct running cadence during a treadmill workout, but **Garmin Connect and Strava show approximately double that cadence** after upload, open **QZ Settings > Power Sensor options** and enable **Half Cadence on Strava**. Record and export a **new, short test workout** to verify the resulting cadence; changing this setting does not modify previously uploaded activities.

Despite its name, this option also affects cadence written into the exported FIT activity used by Garmin Connect, not just Strava. It does **not** halve the live cadence shown on the QZ dashboard. A treadmill user explicitly confirmed that enabling it fixed doubled cadence in **both Garmin Connect and Strava**, while the live QZ reading had already been correct.

Use this only when the exported cadence is actually doubled; do not enable it to correct an inaccurate live cadence reading or a separately recorded activity from a watch.

## Sole+ connects to QZ but shows no workout data when I select an elliptical. What should I choose?

In **Sole+**, remove the unsuccessful elliptical pairing and pair QZ as a **bike** instead, even when the physical machine connected to QZ is an elliptical. Keep QZ running on one device and Sole+ on another, and check that the live metrics are updating in QZ before pairing.

QZ's existing virtual-device path can expose elliptical metrics using a virtual bike profile rather than a native virtual elliptical profile. Selecting **elliptical** in Sole+ can therefore connect to the wrong profile and show no data. In a confirmed iPhone-to-iPad test, selecting QZ as a bike restored data in Sole+ for **both** a physical exercise bike and an elliptical; selecting it as an elliptical returned no data for either.

This is a **pairing/profile workaround**, not a claim that Sole+ receives every elliptical-specific metric. A native virtual elliptical profile is a separate feature and is not required for this workaround.

## Can QZ download planned workouts from Intervals.icu, or only upload completed activities?

The current QZ source supports both completed-activity uploads and downloading **today's planned workouts**. With Intervals.icu authenticated, an athlete ID configured and the integration enabled, QZ requests today's workout events shortly after startup and downloads their ZWO files into `training/intervals-icu` in QZ's writable app directory. "Today" follows the date on the device running QZ; this is not a download of the entire training calendar.

This describes the current implementation, not a guarantee that an older installed build contains it or that every exported workout is supported. Downloading a file is separate from loading and running a training program; verify the imported targets and your equipment's control support before an automated session.

## How can I avoid duplicate workouts in Intervals.icu when using Garmin Connect?

If QZ uploads a completed workout directly to **Intervals.icu** and also uploads it to **Garmin Connect**, while Garmin Connect is configured to forward activities to Intervals.icu, the same workout can reach Intervals.icu by two different routes and may appear twice.

Choose **one upload route** for each workout:

1. **Via Garmin Connect:** Keep the QZ → Garmin Connect upload and Garmin Connect → Intervals.icu synchronization enabled, but disconnect or disable QZ's direct Intervals.icu upload.
2. **Direct to Intervals.icu:** Keep QZ's direct Intervals.icu upload and disable the Garmin Connect → Intervals.icu activity sync for that workout source.

QZ supports direct Intervals.icu uploads after a workout is stopped, as well as Garmin Connect integration. These are separate destinations; connecting both does not automatically deduplicate activities arriving through an external Garmin-to-Intervals synchronization. Check with a short test activity after changing the connections.

## Garmin detects QZ's virtual treadmill running sensor but pairing times out. What can I try?

On iOS, QZ can advertise a Bluetooth **Running Speed and Cadence (RSC)** sensor for a Garmin watch to record treadmill speed and distance during its own Treadmill activity. This differs from QZ's cycling power sensor.

1. Enable **Virtual Device** and **Virtual Device Bluetooth** in QZ. Under **Garmin Options**, enable **Garmin Bluetooth Sensor**, then fully restart QZ.
2. Connect the physical treadmill and confirm QZ displays live speed.
3. If the watch detects QZ but pairing times out, temporarily disable the Garmin watch's **Phone Connection** under **Connectivity > Phone > Status** (or via Controls). **Keep Bluetooth enabled on the iPhone** so QZ can communicate with the treadmill.
4. Remove any failed QZ sensor pairing on the watch and retry via **Sensors & Accessories > Add New > Search All** (or **Foot Pod**). Start a Treadmill activity and check speed/distance.
5. Re-enable the watch's Phone Connection afterward to restore syncing.

A Garmin fēnix 8 user confirmed that disabling the watch's Bluetooth phone connection resolved the pairing timeout and the setup worked with QZ controlling a Hammer Fly Run 4.0 treadmill. A second rider with a fēnix 7 and Toorx 3500 confirmed the same workaround when pairing from an iPhone (the iPad setup had already worked). Do not disable Bluetooth on the iPhone. Reconnecting the watch to the phone may require re-pairing or a separate test, as described in the Garmin cycling FAQ above.

## ROUVY sees QZ's virtual Wi-Fi trainer but cannot connect from a computer. Could cellular data on the phone interfere?

Yes. If QZ is running on an **iPhone** and ROUVY on a computer detects its virtual **ELITE AVANTI** Wi-Fi/DirCon trainer but fails to connect, temporarily turn **Cellular Data** off on the iPhone. Leave **Wi-Fi and Bluetooth on**, ensure the computer and phone are on the same local network, and keep QZ open in the foreground. Fully close and reopen ROUVY, then retry pairing the QZ-advertised Wi-Fi trainer. Also disable any active VPN during this test. You can restore cellular data afterward.

In a confirmed BKOOL Smart Bike v1 / iPhone / Windows 11 ROUVY setup, switching off iPhone cellular data restored the Wi-Fi trainer connection after other troubleshooting had failed. This only confirms the **connection**: the rider separately reported abnormal cadence and power values that still needed investigation.

In another confirmed Windows 11 setup, enabling **Wahoo DIRCON** in QZ's **Experimental Settings** and temporarily disabling the Windows firewall made ROUVY discover and connect to QZ's **ELITE AVANTI** virtual trainer. A 17 km route and a 10-minute ERG session both worked. Re-enable the firewall after testing and allow QZ/ROUVY on the private network if needed; do not leave the firewall disabled as the permanent setup. If the connection still fails, check the local network, firewall rules, and QZ DIRCON settings rather than assuming cellular data is always the cause.

## Can QZ send only heart rate to ROUVY on Apple TV over Wi-Fi while my trainer and Click connect directly?

**Yes, in a confirmed short Tacx NEO 3M / Zwift Click V2 setup.** QZ on an iPhone relayed a Bluetooth chest strap over Wi-Fi, leaving the trainer and Click paired directly to ROUVY for native virtual shifting.

1. In QZ, enable **Fake Bike** under **Experimental Settings**. Set **FTMS Bike** to **Disabled**, select **Disabled** for the bike in the setup wizard, and clear any physical trainer selected under **Advanced Settings > Manual Device**. Keep the actual chest strap selected under **Heart Rate Options**.
2. Enable **Enable Virtual Device**, **Wahoo Direct Connect (DIRCON)** and **ROUVY Compatibility**. Disable **Virtual Device Bluetooth** and **MyWhoosh Compatibility**, and leave **Virtual Heart Only** off. Fully restart QZ and confirm live heart rate on its dashboard.
3. Keep the iPhone and Apple TV on the same local network and grant QZ **Local Network** permission. Enable **Wi-Fi Connectivity** in ROUVY.
4. In ROUVY, pair the **physical trainer** directly for **Smart Trainer, Power and Cadence**, and the **Click** directly as the remote control. Select QZ's **ELITE AVANTI** Wi-Fi device **only for Heart Rate**.

The rider confirmed power, cadence, heart rate and virtual shifting in a one-minute test; longer-session reliability was not yet confirmed. Fake Bike supplies QZ's virtual-device host here, not real trainer power: do not select it as ROUVY's power source or controllable trainer. This is different from bridging the trainer itself through QZ.

## How do I download today's Garmin Connect workout into QZ, or upload a completed QZ workout without pairing my Garmin watch?

For completed workouts, QZ can upload the activity directly to Garmin Connect; no Garmin watch pairing or Garmin Companion installation is required.

1. In **QZ Settings > Garmin Options**, enable **Enable Garmin Upload**, enter your Garmin Connect credentials and save them.
2. Press **Test Garmin Login** and complete any authentication or verification prompt.

**Two-factor authentication (MFA):** QZ supports Garmin's security-code prompt; you do not need to disable two-factor authentication. If Garmin requests a code, enter the code delivered by Garmin in QZ's prompt, which may appear automatically during startup. If login fails before the code prompt or Garmin requests a password change, first verify your login and complete any required account recovery directly at Garmin Connect in a browser. Enter the current credentials in QZ, save them and restart QZ. An Android user on QZ 2.20.29 confirmed successful authentication after these steps, including receiving and entering the emailed code. The completed-activity upload had not yet been tested. A settings-saved message alone does not establish successful authentication. Do not repeatedly retry if Garmin issues security warnings, and never send your password or security code to support.

An iOS user who received **"failed to extract ticket from login response"** also confirmed that signing in to Garmin Connect in Safari, completing any verification there, and running **Test Garmin Login** with the affected QZ profile active restored login. Enter any security code only in the authentication prompt. This confirms authentication, not a subsequent workout upload.

3. If you only want completed activity uploads, **Garmin Bluetooth Sensor**, **Ant+ Bike Over Garmin Watch** and **Enable Companion App** are not required. These settings serve different live-sensor or companion workflows.
4. Restart QZ, record a short session and press Stop in QZ. Check the completed activity in Garmin Connect.

To run a scheduled Garmin workout in QZ itself, also enable **Fetch Garmin Workouts on Startup** under Garmin Options. Schedule a compatible workout for **today** in the Garmin Connect calendar and restart QZ with Internet access. The current QZ implementation checks shortly after startup that Garmin Upload is enabled, startup fetching is enabled and Garmin authentication has succeeded before requesting today's workout. The date comes from the device running QZ, not the entire Garmin training calendar.

If QZ retrieves and converts the workout successfully, it saves the training program and offers to start it. Check the imported targets and enable automatic resistance if the connected equipment supports the requested control. Successful login alone does not establish that a workout was downloaded or that the machine can execute its targets.

A Garmin Coach Base Run was explicitly confirmed as retrieved by QZ on iOS 2.21.6. The owner opened a separately converted copy of the workout (using SportIA) in QZ and confirmed the expected speed and incline in the preview. This verifies retrieval of that scheduled Garmin Coach session and the converted workout preview, not native conversion of every Garmin Coach workout or physical treadmill control.

This is verified against the current QZ settings and Garmin download/upload implementation. A BKOOL rider subsequently confirmed that scheduled workouts loaded after enabling **Enable Garmin Upload**, even though Garmin authentication and **Fetch Garmin Workouts on Startup** had already succeeded or been enabled. Completed Garmin activities are not imported as training programs. If the startup-fetch option is missing, check whether your installed QZ build contains it before troubleshooting authentication. Enabling Garmin Upload also enables completed-activity uploads. For missing workouts, see the [Garmin planned-workout diagnostic intake](../support-diagnostics/training-programs.md#garmin-connect-login-succeeds-but-a-planned-workout-does-not-appear).

## Can I keep the treadmill's speed but use cadence from a separate running sensor?

Yes, with a compatible sensor handled by QZ's power sensor integration. Under **Settings > Accessories > Power Sensor Options**, select the external sensor. Leave **Power Sensor as a Treadmill** and **Use speed from the power sensor** disabled, and enable **Use cadence from the power sensor**. Restart QZ and check that speed follows the treadmill while cadence follows the external sensor.

The current settings and treadmill parsing code support choosing these sources independently. A subsequent ZwiftPod support test confirmed that cadence reached QZ, although the readings were still lower than expected and reliable reconnection had not been established.

If a compatible running sensor reports approximately half your actual step cadence, check **Accessories > Power Sensor Options > Doubling Cadence for Run**. This option is specifically described in the current settings as correcting sensors that send half-cadence values. Start with Cadence Gain and Step Count Gain at 1; Step Count Gain adjusts accumulated steps rather than serving as a direct correction for the displayed sensor cadence. Compare with a separately measured cadence before applying any further gain. The ZwiftPod owner subsequently confirmed that the readings were correct after applying this configuration. Another confirmed example is the BTC-1 footpod advertising as RUNNING SENSOR V11: select it as a **Power Sensor**, disable the separate Cadence Sensor selection, keep Power Sensor as a Treadmill off, and enable Doubling Cadence for Run. A 30-minute walking test produced realistic cadence, stride length and step totals matching manual counting, with step counting stopping while standing on the side rails. Intermittent sensor startup delays were still reported separately. Do not assume every footpod provides compatible data.

## Can I choose whether QZ uploads each workout to Strava, or let Zwift upload the ride instead?

Yes. After connecting your Strava account, open **Settings > Advanced Settings > Strava Upload**, select the desired mode and press OK:

- **Always** uploads completed QZ activities automatically.
- **Request** asks whether to upload the activity when it is finished. Choose No for a practice session you want to keep locally without uploading.
- **Disabled** prevents automatic Strava uploads from QZ without requiring you to disconnect your Strava account.

These modes affect the upload, not local FIT recording. If you want the virtual route, map and elevation from a Zwift ride, disable QZ's Strava upload and keep the Zwift-to-Strava connection enabled. Finish and save the ride in Zwift. This also avoids two competing activity uploads.

The current QZ code saves the workout and then applies the Strava upload mode. Garmin Connect uses its own Enable Garmin Upload switch; in the reviewed build, that integration does not have the same per-workout request mode. Disabling Garmin Upload also prevents the automatic Garmin workout fetch described above.

**Can Suffix activity insert the name of the loaded training program?** In current QZ code, **Settings > Advanced Settings > Suffix activity** (default `#QZ`) is literal text, not a template. It does not expand a tag into the XML or imported training-program name. You can set fixed text or rename an activity in Strava after upload. The existing Peloton title/instructor handling is separate.

## Can I record treadmill speed and distance live on a COROS PACE 4 using QZ?

Yes. QZ on Android can relay treadmill speed and distance to a COROS PACE 4 as a Bluetooth Running Speed and Cadence (RSC) foot pod. A user confirmed that live speed and recorded distance worked with a Pegasus Viper (FitShow) treadmill and the Play Store beta of QZ on a separate Android tablet.

1. Connect QZ to the treadmill and verify that speed and distance update correctly in QZ.
2. In **QZ Settings > Garmin Options**, enable **Garmin Bluetooth Sensor**, then fully restart QZ. Despite its name, this option also exposes a Bluetooth running sensor that the COROS can discover. Under **Heart Rate Options**, set **Heart Rate service outside FTMS** to **ON** if available, then fully restart QZ. This is the switch position shown in the confirmed working configuration; it is not established that every COROS setup requires it.
3. On the watch, add QZ as a Bluetooth foot pod and select **Pod** (rather than GPS) as the **Pace/Distance** source. Start an indoor run and check that speed and distance are recorded.
4. If the watch discovers QZ but cannot connect on the phone already linked to the COROS app, try running QZ on a separate Android tablet or phone. This worked in the confirmed case; a second device has not been established as a universal requirement.

**Reconnection limitation:** Android can advertise a different private Bluetooth address after QZ is restarted. In the confirmed setup, the saved foot pod would no longer connect after restarting QZ. Remove the obsolete virtual foot pod and add the newly advertised one. QZ cannot force a fixed advertising address through the normal Android app APIs. The PACE 4 does not support ANT+, so ANT+ broadcasting is not an alternative for this model.

The confirmation covers live speed and recorded distance, not external heart-rate forwarding or automatic reconnection. No special diagnostic APK was required for the speed/distance setup.

## QZ Garmin Companion shows cadence but no power from my gym bike. How should I pair the sensors on the watch?

On a compatible Garmin watch, open **Settings > Sensors & Accessories** and verify that both the bike's power and cadence sensors are connected while pedaling. In a gym with identical bikes, make sure the sensors belong to the bike you are using. Then open and start **QZ Companion** on the watch itself. There is no need to start a separate Spin activity or pair the sensors a second time inside Companion.

A Technogym gym-bike user with a Fenix 7S confirmed that both power and cadence appeared on the watch's QZ Companion screen after this sequence. This confirms the watch-side sensor input only. For the separate watch-to-QZ workflow, enable **Garmin Companion** and **Ant+ Bike Over Garmin Watch** in QZ on the phone and restart it. Verify the phone's live metrics before pairing another training app. The phone relay and Zwift connection were not yet confirmed in that case; resistance on a manually controlled gym bike remains manual.

## My ProForm bike no longer changes physical incline in Incyclist. Can switching the virtual connection help?

If QZ connects to the ProForm bike over Wi-Fi and the bike's own incline buttons still work, leave the physical bike-to-QZ connection unchanged.

In Incyclist, check the **Resistance** device. If QZ is selected as the Wi-Fi Wahoo KICKR 0000 but incline no longer follows the route, try selecting QZ's **Bluetooth virtual bike** in that same Resistance field instead. Keep QZ's virtual Bluetooth enabled, and test a short hill to check physical tilt.

A ProForm rider confirmed that switching the Incyclist-to-QZ Resistance connection from Wi-Fi to Bluetooth restored automatic incline/decline. The physical bike remained connected to QZ over Wi-Fi. This confirms a transport workaround; it does not establish which app caused the missing Wi-Fi gradient commands.


## Can a Garmin Epix 2 record indoor cycling data live from QZ on Android?

An owner of a Taurus IC90 Pro / iConsole bike confirmed that QZ **2.22.0** on an Android tablet displayed power, cadence, speed and distance from the bike, and that pairing QZ as a **Power** sensor on a Garmin Epix 2 delivered live power and cadence to the watch. Speed and distance were not received by the watch through that pairing, even when the owner tried adding a speed/distance sensor. The availability of those metrics in QZ does not mean a watch will record all of them through its Bluetooth Cycling Power connection.

If you need speed and distance on the watch itself, QZ's ANT+ cycling sensor path is a separate option on Android devices with compatible ANT+ transmission support. The exact tablet/dongle combination was not tested in this case. Without additional hardware, recording in QZ and [uploading the finished FIT activity to Garmin Connect](#how-do-i-download-todays-garmin-connect-workout-into-qz-or-upload-a-completed-qz-workout-without-pairing-my-garmin-watch) is an alternative to native live recording on the watch. Avoid duplicate uploads if recording in both places.

Before buying a USB ANT+ stick, check that the required Android ANT USB Service, ANT Radio Service and ANT+ Plugins Service are available for your device. The owner of a Samsung Galaxy Tab A9 (SM-X110) reported that Google Play did not offer any of these services and chose to keep the confirmed Bluetooth power/cadence setup. No USB ANT+ stick was tested on that tablet; this is not proof that all Galaxy Tab A9 variants or all Android tablets lack ANT+ support.

## Can QZ forward heart rate to VZfit on a Meta Quest headset?

VZfit's [April 2022 release notes](https://virzoom.com/vzfit-update-april-2022/) explicitly document heart-rate display from FTMS equipment and support for using QZ to add FTMS heart-rate data. To use QZ as the bridge:

1. Connect the bike to QZ on a separate phone or tablet, and close other apps that connect directly to the bike.
2. Select your compatible Bluetooth chest strap under **Settings > Heart Rate Options > Heart Belt Name**. Confirm that both the bike metrics and heart rate update in QZ.
3. Enable **Enable Virtual Device** and **Virtual Device Bluetooth** in QZ's Experimental Features, restart QZ and select its virtual FTMS bike in VZfit instead of the physical bike.

QZ can include heart rate in its virtual FTMS bike data. Before relying on the setup, check that the chest strap exposes the standard Bluetooth Heart Rate service (`0x180D`), for example using nRF Connect, then close that scanner to free the sensor connection. A Decathlon strap owner confirmed the standard service and a scanner connection; the complete YESOUL G1M Plus + iPhone + Meta Quest 2 VZfit pairing was not tested. This is documented capability, not a hardware compatibility guarantee.

## Will uploading indoor cycling activities from QZ make Garmin calculate Training Load or Training Status?

An imported FIT activity can contain power and heart rate and still not qualify for Garmin's training metrics. Garmin's [third-party activity guidance](https://support.garmin.com/en-CA/?faq=7ZzrBvVky79ktNeANR0vP8) lists specific supported platforms and requirements for compatible devices; an arbitrary imported activity is not guaranteed to count.

For new QZ workouts, you can configure the [direct Garmin Connect upload](#how-do-i-download-todays-garmin-connect-workout-into-qz-or-upload-a-completed-qz-workout-without-pairing-my-garmin-watch). In **Settings > Garmin Options**, **Use Garmin device in the FIT file** enables device identification in newly exported activities, and **Garmin device for FIT file** includes a **Tacx** option. The **Garmin device UNIT ID** setting documents leaving the default placeholder for Acute Load, rather than entering your watch's real ID if your aim is Acute Load. These settings are implemented in the current FIT exporter; they change the identifying metadata, not Garmin's rules for computing the metrics. Do not assume that Garmin will recognize the resulting activity for Training Load, Training Status, Training Effect or VO2 max. They do not retroactively convert imported Strava activities.

Alternatively, if your Garmin watch supports the relevant live cycling sensors, pair it directly with the bike or use QZ's supported virtual power sensor, and record an indoor cycling activity on the watch. This lets Garmin process its own recording subject to the watch's requirements. The QZ Garmin Companion app is not required for direct uploads or for ordinary compatible sensor pairing. Avoid duplicate uploads.

## My Garmin Forerunner shows treadmill cadence, but QZ's cadence remains at zero. What should I try on Android?

If QZ recognizes the watch and QZ Companion is installed but the phone receives no cadence, use an Android build containing the merged [Garmin Connect IQ compatibility fix (#6350)](https://github.com/cagnulein/qdomyos-zwift/pull/6350). Check that Garmin Connect is allowed to run in the background (on Samsung, exclude it from sleeping apps and allow unrestricted battery use if necessary). Fully restart **both** the phone and watch, then open QZ and the watch's QZ Companion and verify running cadence.

A Forerunner 955 owner on a Samsung Galaxy A15 confirmed that the phone received running cadence again throughout a 30-minute treadmill workout after restarting both devices with a combined test build containing #6350 and #6313. The phone had also received a system update, and Garmin Connect was already unrestricted. These changes were not tested separately; the result confirms the working combination, not that any one change independently fixes all missing Garmin messages.
