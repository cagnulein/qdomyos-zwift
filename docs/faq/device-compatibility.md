# Device compatibility


## Can a HOUSEFIT SPIRO 80 iRun connect to QZ and Zwift on Apple TV?

Yes. A rider confirmed that a HOUSEFIT SPIRO 80 iRun worked with QZ and a Zwift setup. Run **QZ on a phone** to connect to the bike, and run **Zwift on Apple TV** as the training app. Pair Zwift to the virtual fitness device advertised by QZ rather than trying to pair Zwift directly to the bike.

When checking whether the bike is discoverable, disconnect any existing iConsole connection first so the bike is free for QZ or a Bluetooth scanning app. The confirmed case establishes that the setup worked; it does not establish support for every HOUSEFIT model or firmware revision.

## Is the BH Fitness Nexor Dual / i-Nexor compatible with QZ?

Yes. QZ has current support for BH Fitness bikes that use the iConcept/BH DUALKIT Bluetooth protocol, including the Nexor-specific handling used by devices advertising with a `BH-` name.

A confirmed support case with a BH Fitness Nexor Dual connected successfully to QZ and allowed resistance control from QZ.

If the bike connects and responds correctly inside QZ but a downstream training app cannot see QZ, treat that as a separate virtual-device/advertising issue rather than a bike-compatibility problem.

## Is the BKOOL Smart Bike v1 compatible with QZ?

Yes. QZ includes a dedicated BKOOL bike implementation, and a confirmed support case with a BKOOL Smart Bike v1 connected successfully and could then be used with MyWhoosh through QZ.

This confirms the basic bike-to-QZ and QZ-to-training-app path. It does not imply that MyWhoosh virtual gear difficulty will feel identical to the bike's previous native integration; gear-range or resistance-feel tuning should be treated separately if needed.

If QZ crashes immediately after discovering the BKOOL Smart Bike v1 on iOS, update to a recent build containing the BKOOL Bluetooth service-readiness fix. A user on older TestFlight build 1582 confirmed the bike worked again after updating to a corrected TestFlight build. The current driver checks that the custom service is ready before writing commands; support for the bike was not removed. If the crash persists, provide the QZ build number and crash report.

## My older Kettler bike is missing from nRF Connect or uses Bluetooth 2.0. How can QZ discover it?

Some older Kettler bikes, including **RACER S** models that connect through **MyHomeFIT**, communicate over **Bluetooth Classic (Bluetooth 2.0 / SPP)** rather than Bluetooth Low Energy (BLE). **nRF Connect for Mobile scans BLE devices**, so a Bluetooth Classic-only bike may not appear there. Not appearing in nRF Connect is a clue, **not proof**, that the bike uses Bluetooth Classic.

On **Android**, try the following:

1. Close **MyHomeFIT** and any other app or phone that might already be connected to the bike.
2. Open **QZ Settings > Bike Options > iConsole Bike Options** and enable **BH SPADA Compatibility**. This allows QZ to search for Bluetooth Classic devices as well as BLE devices on Android.
3. Fully close and restart QZ. Ensure the Kettler console is powered on and ready to pair.
4. Check whether QZ discovers the bike and whether **power (watts)** and **cadence** update while pedaling.

If QZ detects the Kettler but all metrics stay at zero, discovery alone is not enough: the bike may need a matching protocol driver. For older **RACER S** bikes using MyHomeFIT's Bluetooth Classic protocol, use a QZ build that includes the [Kettler Classic driver](https://github.com/cagnulein/qdomyos-zwift/pull/5147), and repeat the test with **BH SPADA Compatibility** enabled. If it still fails, share the exact Bluetooth device name, model/year, and a QZ debug log.

**Note:** The Bluetooth Classic workaround is different from support for newer Kettler models that use BLE. Do not assume every Kettler bike uses the same protocol.

**iPhone/iPad limitation:** QZ on iOS cannot use the Android Bluetooth Classic/SPP discovery path for a legacy RACER S, and the QZ Kettler USB-serial route is not an iOS workaround. If the bike does not advertise a usable BLE service and only offers Bluetooth Classic or legacy USB, use an **Android device** for the QZ-to-bike connection, then run Kinomap or another training app on a separate iPad and pair it with QZ's virtual device. This is a platform/setup limitation, not evidence that the bike is broken.

## Does the Bluetooth Low Energy Kettler Racer S work with QZ?

Distinguish a BLE Racer S from an older Bluetooth Classic/SPP Racer S. The Classic and USB instructions above do not establish BLE compatibility.

A Kettler Racer S BLE owner confirmed that incorrect cadence on the iPhone App Store build was corrected by iOS TestFlight build **1763**. The same owner subsequently confirmed that the **Target Watt** tile (enable it under **Tiles Options**) changes the power target displayed by the Racer S console when QZ is connected on its own with Zwift closed. Target Watt is a power-target control, not the ordinary Resistance tile. This confirms standalone target selection on iOS; it does not establish Zwift terrain/ERG control or physical resistance response for every target.

On Android, a **2018 Racer S** owner previously confirmed correct cadence, power and automatic ERG power control in ROUVY with the dedicated BLE support build. The same owner subsequently retested the release-candidate Android build with the rebuilt Bluetooth library and confirmed connection, metrics, gear changes and a short ROUVY ERG workout worked as before. The rebuilt implementation is now merged in [#6258](https://github.com/cagnulein/qdomyos-zwift/pull/6258); use an Android build containing that change. QZ's current discovery supports the `RACER S` name prefix and exact `RacerS` name when the corresponding proprietary BLE service is present. Do not select the legacy Bluetooth Classic or USB path solely because of the model name.

The tested Android and iOS results are platform-specific. They do not establish that the current store releases include the changes, that every Racer S generation uses the same protocol, or that automatic resistance has been verified on iOS.

A separate Racer S owner also reported successful ROUVY operation after updating QZ through the Google Play Android beta program; the initial non-beta installation had not allowed the expected watt adjustment or felt incline response. The exact beta version and individual control modes were not reported. If using the Android store release and encountering these symptoms, try a current beta containing the BLE support rather than assuming that the hardware cannot be controlled.

## Is a Bodytone DS60 advertising as SMB1 compatible with QZ and MyWhoosh?

Yes. QZ recognizes Bluetooth fitness bikes advertising with an **SMB1** name through its FTMS bike support. A confirmed Bodytone DS60/SMB1 setup connected to QZ and supported automatic resistance control from MyWhoosh through QZ.

Connect the bike to QZ first and confirm cadence/power data and resistance control in QZ. Then enable QZ's normal virtual Bluetooth bike and pair **MyWhoosh with QZ**, not directly with the physical bike. If the bike is not detected, check its advertised Bluetooth name and ensure no other app has taken its Bluetooth connection.

## Can I connect a Life Fitness / ICG IC7 bike to QZ and use MyWhoosh instead of Zwift?

Yes. QZ includes a dedicated Flywheel bike driver for supported ICG/Life Fitness bikes. For an IC7, enable the relevant option under **QZ Settings > Bike Options > Flywheel Bike Options** and connect the bike to QZ first. Verify that the bike's live metrics update in QZ, then pair **MyWhoosh with QZ's virtual bike** as the power/cadence source.

Zwift is not required for this connection path. This is verified setup guidance based on QZ's Flywheel bike implementation; it does not imply that every IC7 console firmware or every control feature has been tested.

## Can KayakFirst connect to MyWhoosh through QZ?

Yes. A KayakFirst ergometer was confirmed working with QZ and MyWhoosh. Pair the machine with QZ first, then select the QZ virtual device in MyWhoosh. The [Rowing FAQ](rowing.md) explains the available virtual rower and PM5 compatibility settings.

**Watt Gain** changes the power value reported by QZ, not the physical effort. A gain of 2 doubles the reported watts. QZ may round a distance such as 317 metres to 0.3 km in its summary; this is a display rounding difference, not necessarily a tracking error.

## Does the Sunny Health & Fitness SF-T723030 treadmill work with QZ and Zwift automatic incline?

**Yes.** A support user confirmed that QZ connected to a **Sunny SF-T723030** and adjusted the treadmill's incline during hills in Zwift. The user saw QZ's virtual trainer in Zwift under a **Wahoo KICKR** name; that name is expected and does not mean the physical treadmill is a Wahoo device.

For the confirmed setup:

1. Power on the treadmill and connect it to QZ. Verify that QZ is receiving the treadmill's live metrics before starting Zwift.
2. Under **QZ Settings > Zwift Options**, enter the credentials of the Zwift account used for the workout and configure QZ's Zwift auto-inclination integration.
3. In Zwift, select the virtual trainer advertised by QZ rather than trying to pair the Sunny treadmill directly.
4. Test a few gentle Zwift climbs and compare the treadmill's displayed incline with the requested Zwift grades before relying on stronger hills.

**Incline calibration remains device-specific.** The confirmed SF-T723030 had **15 physical incline levels**, with an indicated range of approximately **1.8% to 15%**, so small or zero-grade Zwift requests may not map exactly to a physical incline. If the response is consistently too strong or offset, adjust **Zwift Inclination Gain** (scale) and **Zwift Inclination Offset** (baseline) only after comparing actual values. The user confirmed automatic incline **works**, but had not yet confirmed an exact grade-to-incline calibration.

## Does QZ have a dedicated setup for the Life Fitness / ICG IC5 bike?

**Yes.** QZ includes a **Life Fitness IC5** option in its bike settings and a dedicated initialization path for the IC5 in the Flywheel bike driver. This is distinct from the IC7/IC8 handling.

1. Under **QZ Settings > Bike Options > Flywheel Bike Options**, enable **Life Fitness IC5** and restart QZ before connecting to the bike.
2. Power on the IC5 console, then scan and check whether QZ receives live bike metrics.
3. If the console is not discovered, scan it with **nRF Connect** and provide the advertised **Bluetooth name and services**, together with the IC5 console model/firmware. Different console versions can expose different Bluetooth behavior.

QZ's current driver sends the IC5-specific initialization packets when this option is enabled. This is **code-verified setup guidance**, not confirmation that every IC5 console variant supports all metrics or resistance commands. In particular, a console that advertises unexpected services needs verification before compatibility can be promised.

**Confirmed IC5 discovery workaround:** In one case the bike initially connected without RPM and then stopped connecting after a forced **FTMS Bike** selection was disabled. The console was advertising as `BIKE 76`. After shortening its advertised Bluetooth name to `BIKE 7` (while using the dedicated IC5/Flywheel setup), the user confirmed QZ worked. If your console supports changing its Bluetooth name, this is worth testing for a similarly named IC5, but it is **not a universal IC5 requirement**. The sequence involved more than one configuration change, so the precise cause was not isolated. Confirm the advertised name with nRF Connect before changing anything.

## Does QZ support the Dynamax Sprint Bike, and why might it be detected as a treadmill?

Yes. QZ supports a Dynamax Sprint Bike advertising a Bluetooth name beginning with **DYNAMAX** through its FTMS bike driver. Because some Dynamax treadmills use a similar name, **select the bike explicitly**:

1. Open **QZ Settings > Bike Options > FTMS Bike** and choose the exact Bluetooth name of the Dynamax bike.
2. Fully restart QZ and pedal to check whether power and cadence update.
3. If the readings remain wrong, capture a debug log and compare the Bluetooth name with the selected FTMS Bike.

QZ's current discovery tests explicitly distinguish a DYNAMAX FTMS bike selected under **FTMS Bike** from a DYNAMAX treadmill using the same name prefix. A support user subsequently reported that the bike appeared to be working. Earlier unusual speed/distance values were not independently confirmed fixed, so check those readings before relying on them.

## Does QZ recognize the Van Rysel D100 trainer and work with Zwift Click?

QZ has specific FTMS support for the Van Rysel D100 when it advertises as **VANRYSEL-HT**. Connect the trainer to QZ first and confirm that the live power reading changes while pedalling.

For **Zwift**, let Zwift pair directly with Click and enable **Get Gears from Zwift** in QZ; disable QZ's own **Zwift Click** and **Zwift Play** accessory connections. Pair QZ's virtual trainer in Zwift as Power Source and Controllable. For use with other training apps, QZ can instead own the Click controller: disable **Get Gears from Zwift** and enable **Zwift Click**. See [Zwift and virtual gearing](zwift.md) for the full pairing sequence and the Click V2 handshake procedure.

This is **code-verified setup guidance**: the current QZ FTMS driver explicitly recognizes `VANRYSEL-HT`.

**Confirmed D100 + Click V2 resistance fix:** If QZ shows Click V2 gear changes but the D100's **physical resistance does not change**, go to **QZ Settings > Bike Options > FTMS Bike** and select the trainer's **exact advertised `VANRYSEL-HT-...` name** instead of leaving that selector at **Disabled**. Fully restart QZ, reconnect the trainer and Click V2, and test QZ's **local shifting without Zwift running** first. One rider explicitly confirmed resistance control worked after this change. This confirms that particular local-shifting setup, not every possible Zwift-controlled pairing mode.

## Can I use a ProForm Carbon TLX treadmill with QZ and a training app?

QZ has dedicated **ProForm Carbon TLX** support, including a separate treadmill profile for firmware **84.314**. Select the profile that matches the treadmill's firmware under **QZ Settings > Treadmill Options > NordicTrack Treadmill Options**; use the **84.314** variant only if the installed firmware matches. Restart QZ and first confirm that the treadmill's live speed/incline values appear. Test any manual incline adjustment cautiously before relying on route-driven incline changes.

For a typical Zwift setup, run QZ on one phone/tablet and the training app on another device, and pair the app to QZ's virtual device. Zwift route-based incline also requires QZ's separate **Zwift auto-inclination** configuration.

A Carbon TLX owner reported that the setup was working after receiving these instructions, and QZ's treadmill driver contains both Carbon TLX profiles. The reply did **not** separately identify the firmware or prove that **automatic incline in both Zwift and Kinomap** worked, so do not assume those individual capabilities without testing.


## My BH Spada Dual with a Dual Kit Bluetooth module is not found by QZ. What should I enable?

On **Android**, open **QZ Settings > Bike Options > Toorx/iConsole Options** and enable **BH SPADA Compatibility**. Make sure the bike is powered on, close any other app connected to its Bluetooth module, then fully restart QZ and check whether the bike appears and its metrics update.

An owner of a **BH Spada Dual with the Dual Kit module** explicitly confirmed that QZ connected after enabling this option. The setting is intended for older Bluetooth Classic-compatible bike discovery; it is not necessary for every BLE/FTMS bike. This is distinct from the [older Kettler Bluetooth Classic guidance](device-compatibility.md#my-older-kettler-bike-is-missing-from-nrf-connect-or-uses-bluetooth-20-how-can-qz-discover-it).

A **BH Artic Dual** owner with a Pafers DualKit also confirmed successful connection and live speed, cadence and watts on Android QZ 2.20.29 after enabling **BH SPADA Compatibility** and **BH SPADA wattage** in Toorx/iConsole Options. Connection took a few minutes, and on other attempts no live data appeared despite the bike indicating connection. The same owner subsequently confirmed that the **Incyclist** application on a Windows PC could discover and connect to QZ's virtual Bluetooth bike when the virtual device was enabled on the Android phone. The advertised name was the phone's name, not a name beginning with QZ; the bike could be selected inside Incyclist even though it was not visible in Windows' general Bluetooth device list. This confirms telemetry in QZ and virtual-device discovery/connection in that setup, not reliable reconnection, all forwarded metrics or automatic resistance control.

## My older Kettler USB ergometer shows no data through QZ on Android. What should I check?

If QZ is running on an Android phone connected to a **Kettler USB ergometer through a USB OTG adapter**, check the USB connection **before** troubleshooting Bluetooth:

1. Use a USB cable and OTG adapter that support **data**, not charging only. If Android reports the connection as **charging only**, check its USB connection/default-USB settings and select a data-capable mode where available. Some phones expose the relevant default only in **Developer Options**.
2. Allow any Android USB-device access prompt shown for QZ.
3. In **QZ Settings > Bike Options > Kettler USB Bike Options**, check the serial **Baudrate**. One older Kettler setup required **57600 baud** rather than QZ's default **9600**; this is a confirmed example, **not** a universal Kettler value.
4. Restart QZ and verify that the bike's power/cadence/speed metrics update in QZ. Only then pair a training app on another device with QZ's virtual Bluetooth bike.

The USB-data mode plus 57600-baud combination restored an older Kettler ergometer setup, and the user confirmed that training apps on a separate tablet could then connect to QZ. QZ's Kettler USB driver uses a configurable baud rate and Android USB serial access. This guidance is for **USB-connected** Kettler machines, not the Bluetooth Classic RACER S models.

## Does QZ work with the Hammer Fly Run 4.0 treadmill?

Yes. A **Hammer Fly Run 4.0** owner explicitly confirmed that the treadmill worked with QZ after the model's Bluetooth details were checked. QZ also supports exporting completed workouts to **Garmin Connect** through its Garmin integration.

This confirms that the treadmill can be used with QZ; it does **not** independently establish that every firmware version supports automatic speed or incline commands. If QZ does not recognize yours, share the advertised Bluetooth name and a screenshot from **nRF Connect**, then test live speed/incline readings in QZ before testing a third-party app.

## QZ discovers my SmartSpin2K on a Schwinn IC4 but does not connect. How can I select it?

In **QZ Settings > Bike Options**, open **FTMS Bike**, select the SmartSpin2K device (often shown as **SS2K**), and confirm with **OK**. Fully close and restart QZ, then let it connect again.

A rider using a Schwinn IC4 with a SmartSpin2K confirmed that selecting **SS2K** under **FTMS Bike** and restarting QZ resolved the connection problem. Discovery of the device name alone did not mean QZ had connected to its FTMS service.


## My BH i.Spada 2 FTMS is detected as an elliptical and Zwift does not change resistance. What should I try?

For a **BH i.Spada 2 FTMS (H9355iZ)** that QZ can control manually but Zwift cannot control, QZ may have selected the elliptical path instead of the FTMS bike path.

1. In **QZ Settings > Bike Options > FTMS Bike**, select the bike's **exact advertised Bluetooth name**.
2. Press **OK/Save**, then fully close and restart QZ.
3. Connect QZ to the bike first. Verify live power and cadence and that the **Resistance** tile can control the bike.
4. In Zwift, select **QZ's virtual bike** as the power source and controllable/resistance device, rather than pairing Zwift directly to the physical bike.
5. Try a short **ERG workout** to check that changing the target power changes physical resistance.

In a confirmed support case, QZ had initially classified this bike as an elliptical. After explicitly selecting it under **FTMS Bike** and restarting QZ, the rider reported that Zwift ERG could increase resistance. This confirms ERG response in that setup; **automatic simulation-mode gradient changes and Kinomap control were not separately verified**. Do not force unrelated bikes into FTMS unless their protocol supports it.

## Is the DT-SMART90-R treadmill compatible with QZ, and can I prepare workouts on a PC?

A **DT-SMART90-R** owner explicitly confirmed that QZ worked after installation. The treadmill had previously been used with FitShow for structured workouts. As with other compatible treadmills, verify the available live metrics and test any automatic speed or incline commands safely on your particular firmware; the confirmation does not separately establish every control mode.

You can also **author QZ XML workouts on a PC** with a text editor, transfer the file to the phone/tablet, and load it using **Open Train Program** in QZ. See the [XML training-program examples and format reference](../../train-programs-examples/README.md) and the [Workout Editor guide](../workout-editor.md). Alternatively, build the intervals directly in QZ's **Workout Editor**. Test the first program at low speed before relying on automatic treadmill control.


## My Hammer Speed Race S advertises as "4864 RACER S" but QZ never connects. Which profile should I use?

Some **Hammer Speed Race S** bikes advertise a numeric-prefix BLE name such as **4864 RACER S**. Do not assume this is the same Bluetooth protocol as an older **Kettler RACER S** without the numeric prefix.

1. Turn the bike on, close Kinomap and any other app that may already be connected, and check the advertised device name and services with nRF Connect.
2. In **QZ Settings > Bike Options > FTMS Bike**, select the bike's exact advertised name (for example, **4864 RACER S**), then press **OK**.
3. Fully close and restart QZ. Check whether the bike now connects and reports workout metrics.

**Confirmed result:** A rider with **4864 RACER S** reported that selecting it under **FTMS Bike** and restarting QZ restored connectivity. QZ's discovery code explicitly distinguishes numeric-prefix **RACER S** devices from the plain Kettler **RACER S** naming path. This confirms connection in that setup, not every possible resistance-control or power-accuracy feature.

## Can QZ read data from a REP Strive Air Bike, including its adjustable fan setting?

A **REP Strive Air Bike** was confirmed to connect to QZ and provide **some workout data**. Its Bluetooth interface exposed the standard **FTMS service (0x1826)** and **Indoor Bike Data (0x2AD2)**, which QZ's generic FTMS bike support can read.

Connect the bike to QZ first and check which live metrics update while pedalling. If QZ discovers the bike but does not use the expected profile, inspect its Bluetooth services and consider explicitly selecting the device under **Bike Options > FTMS Bike** before restarting QZ.

**Confirmed fan-position display:** Enable **Resistance** under **QZ Settings > Tiles Options**, then pedal and change the bike's adjustable fan blades. In a follow-up test, the rider explicitly confirmed that the **Resistance** tile tracked the blade setting. This confirms that the setting can be *read* from this bike in QZ; it does **not** establish that QZ can change the fan position remotely. The bike has eight blade positions, but do not assume every console revision reports them identically.

## Can QZ read a Domyos EB900 bike and bridge it to MyWhoosh with Apple Watch heart rate?

**Yes for the QZ bike-data connection.** A Domyos EB900 rider confirmed that QZ on an **iPhone** detected the bike and the **Apple Watch**, and that the QZ dashboard populated after setup. To bridge to **MyWhoosh on a separate iPad**:

1. Connect the EB900 and Apple Watch to QZ on the iPhone and verify live cadence/power in QZ.
2. Enable **Enable Virtual Device** and **Virtual Device Bluetooth** in QZ's virtual-device settings; save and restart QZ.
3. On the iPad, pair MyWhoosh's **Power Source** (and **Controllable Trainer**, if offered) with QZ's virtual trainer, often advertised as **Wahoo KICKR 0000**, **not** directly with the EB900. Use QZ's separate virtual heart-rate sensor if MyWhoosh offers one.

The rider reported that the QZ dashboard appeared and the bike recognized the phone. **Automatic resistance control from MyWhoosh was not yet tested**, so do not treat the successful telemetry connection as confirmation of that separate capability. See [MyWhoosh and virtual-device setup](integrations.md) for the general pairing pattern.

## Can a Trinfit T5 Pro treadmill connect to QZ and Kinomap?

A **Trinfit T5 Pro** owner confirmed that QZ connected and communicated with the treadmill on iPhone. The same treadmill was also detected by Kinomap, which changed its incline during an activity **when connected directly**.

If QZ does not discover the treadmill, close Kinomap and any other app using its Bluetooth connection, check that the treadmill is advertising, and retry QZ's scan. To use QZ as a bridge, connect the treadmill to QZ first, then pair QZ's **virtual treadmill** in Kinomap on a **second device**.

**Scope of confirmation:** QZ communication and direct Kinomap incline control were reported; automatic incline control *through the QZ-to-Kinomap bridge*, and Garmin export for this model, were not separately confirmed.

## My NordicTrack T 6.5 S appears as a ProForm 525 CT and QZ cannot find it. Which Bluetooth device should I look for?

On a **NordicTrack T 6.5 S / ProForm 525 CT with a basic console**, the Bluetooth device can advertise as **I_TL** rather than using the treadmill's retail model name. Turn on the treadmill and Bluetooth on the phone, close any other app connected to the treadmill, and look for **I_TL** in QZ's device discovery. Check that live treadmill metrics appear in QZ before pairing any other fitness app.

An Android rider whose treadmill appeared as a ProForm 525 CT in iFIT explicitly confirmed that the treadmill connected after being directed to the **I_TL** Bluetooth name. This confirms connectivity for that basic-console variant, not every T 6.5 S revision or automatic incline-control behavior.

## My Skandika Morpheus ergometer connects to QZ but speed and power remain at zero. What should I try?

In **QZ Settings > Bike Options > Skandika Bike Options**, turn **Skandika X-2000 Protocol** **OFF** if it is enabled, then reconnect the ergometer and pedal to check the Speed and Watt tiles. This option is intended for the X-2000 protocol and should not be assumed to suit every Skandika model.

A Skandika Morpheus owner using QZ on an iPhone reported that the ergometer connected but both speed and watts stayed at zero. After being asked to toggle **Skandika X-2000 Protocol**, the owner confirmed that it worked. The Skandika driver supports distinct protocol variants, so this is a model-specific troubleshooting step; keep the setting enabled if your actual bike uses the X-2000 protocol.

## Is the ART.IS Cross AS6 (ChangYow SM5081E BLE) compatible with QZ and ROUVY?

**Yes, for a confirmed AS6 configuration.** An ART.IS Cross AS6 with **ChangYow SM5081E BLE electronics (firmware 21)**, broadcasting as `AS6-0185`, was successfully connected to QZ on an Android phone. QZ showed **live power, cadence, and speed**. ROUVY on a separate Android tablet then worked through **QZ's Wi-Fi virtual trainer** rather than connecting directly to the bike.

The bike advertised the standard **FTMS Fitness Machine Service (0x1826)**, with **Indoor Bike Data (0x2AD2)**, **Fitness Machine Control Point (0x2AD9)**, **Supported Resistance Level Range (0x2AD6)**, and **Supported Power Range (0x2AD8)**. Other firmware variants should be checked individually.

The important ROUVY detail is to pair QZ's virtual **ELITE AVANTI** Wi-Fi trainer under **both Smart Trainer and Power**; otherwise the route can open while the avatar remains stationary. See the [complete AS6 + ROUVY setup, QZ settings, and startup sequence](integrations.md#how-do-i-connect-an-artis-cross-as6-changyow-sm5081e-ble-to-rouvy-through-qz-over-wi-fi).

## My Technogym SKILLBIKE is not visible to QZ or a Bluetooth scanner. How can I connect?

End any active workout session in the Technogym app, close the app and open the bike console's **CONNECTIONS** screen. Close any Bluetooth diagnostic scanner before connecting QZ. Enable the **Technogym Bike** option in QZ, restart it and select the bike if necessary.

In a confirmed gym test, the SKILLBIKE was not discoverable during an active Technogym app session. After the session ended and the console displayed CONNECTIONS, QZ found the bike under a Bluetooth name such as `Bike 819` (the number varies) and received live power, cadence and resistance. The console displayed a green connection checkmark.

Nearby unnamed Fitness devices may be other machines, such as Skill Mill treadmills, rather than another interface of the bike. This test confirms discovery and telemetry, not automatic resistance or ERG control on the tested bike.

## My Oreka O5 (Bike Trainer O7) is visible in Bluetooth scans but QZ keeps searching for equipment. What should I try?

The self-powered Oreka O5 trainer can advertise as **Bike Trainer O7**. Keep pedalling to keep its Bluetooth interface awake.

1. Close ROUVY and other apps connected to the trainer. Temporarily disable Zwift Click in QZ to isolate the trainer.
2. Under **QZ Settings > Advanced Settings**, leave **Manual Device** disabled. Instead, select **Bike Trainer O7** under **Bike Options > FTMS Bike** and press OK.
3. Fully restart QZ while continuing to pedal. Verify that power and cadence update.
4. For QZ-managed virtual shifting, enable Zwift Click in QZ's accessory settings, restart QZ and test whether shifting changes physical resistance before reconnecting ROUVY.

A rider confirmed successful connection and physical resistance changes using Zwift Click on an iPhone after this guidance. The rider also reported an initial successful ROUVY test. The same trainer was discovered but still did not provide metrics in QZ on Windows 10, so this is not a confirmed Windows workaround or a guarantee of ROUVY connection stability.

## Can I connect the original wired Volava bike to QZ via USB?

QZ has an **experimental USB-serial driver** for the original Volava spin bike with a wired FTDI USB-to-serial interface, separate from the Bluetooth Volava driver. Use a QZ build containing [the Volava USB driver](https://github.com/cagnulein/qdomyos-zwift/pull/6125).

1. Close the original Volava Cycling app and any other app using the serial interface. Connect the bike to the Android tablet/phone using its USB cable (and a data-capable USB OTG adapter if necessary), or to a computer.
2. Open **QZ Settings > Bike Options > Volava USB Bike Options > Serial Port**. On Android, enter `USB`; on Windows, enter the actual COM port (e.g. `COM3`); on Linux/macOS, enter the actual serial device path (e.g. `/dev/ttyUSB0` on Linux).
3. Press **OK**, fully close and restart QZ, and grant USB-device access if prompted on Android. The driver uses 19200 baud, 8N1 automatically. Leave Serial Port empty to disable the USB driver.
4. Pedal and check that cadence and resistance update. Resistance is reported on an inverted, smoothed 0–100% scale. If the endpoints are incorrect, adjust **ADC at minimum resistance** (default 1820) and **ADC at maximum resistance** (default 580) using readings from your bike, save, and restart QZ.
5. The serial stream does not report measured watts. QZ estimates power using the original Volava empirical lookup table based on cadence and resistance; a configured external power sensor takes precedence. The estimate still needs validation on real hardware. Speed is cadence-derived, and the USB driver only reads telemetry; it does not remotely change physical resistance.

This setup is code-verified and has passed the relevant Android build and emulator checks, but real-bike compatibility and power accuracy are not yet confirmed. It is not intended for the Volava Bluetooth model or iOS. If the readings are incorrect or QZ cannot connect, provide a QZ debug log.

## Can QZ connect to the Horizon Andes 7 elliptical?

Yes, a Horizon Andes 7 owner confirmed connection using QZ's generic FTMS elliptical driver.

1. Wake the elliptical and disconnect other apps (including nRF Connect if you used it to inspect the Bluetooth services).
2. In **Settings > Elliptical Options > FTMS Elliptical**, refresh the device list if needed, select the elliptical, and press **OK**.
3. Fully restart QZ and check the live metrics while exercising.

The user confirmed that this manual FTMS selection worked. Automatic discovery and physical resistance control were not independently confirmed in that test; the result does not guarantee every Andes 7 firmware supports automatic resistance changes.

## Which profile should I select for a NordicTrack T Series 8 treadmill?

Use the dedicated **NordicTrack T Series 8** profile under **Settings > Treadmill Options > ProForm/NordicTrack Options**, not the similarly named **NordicTrack T8.5s** profile. Support was added in [PR #5132](https://github.com/cagnulein/qdomyos-zwift/pull/5132). If the exact profile is absent from an older store version, update to a QZ build containing it.

Save the selection, fully restart QZ, close other apps connected to the treadmill, and verify speed and incline readings and physical response to QZ controls. Test at low speed with nobody on the belt and with the physical Stop control and safety key accessible.

An iOS beta tester confirmed speed and incline control, including automatic changes during custom workouts, and subsequently confirmed that the physical console buttons worked normally. Starting the treadmill manually before launching the QZ workout was needed in that setup. An Android user also confirmed control using the December 18 nightly and successfully ran a Garmin workout. These are confirmed setups, not a guarantee of all console revisions or every remote Start/Stop behavior.

## Can QZ control the Horizon 5.0Ui exercise bike during its own workouts?

A Horizon 5.0Ui owner on iPhone confirmed that QZ automatically adjusted resistance during custom interval workouts and synchronized workouts with Apple Health. This is a confirmed local QZ capability for that bike. MyWhoosh automatic terrain control on the same iPhone was not tested in that report; see the [same-device MyWhoosh setup](mywhoosh.md#can-qz-and-mywhoosh-run-on-the-same-phone-or-tablet) for the applicable build requirements.

## My Adidas C-1 exercise bike is detected but QZ stays on the connecting screen. What should I try?

QZ has dedicated support for the Adidas C-1 bike (which advertises with an `ADIDAS` name followed by digits), distinct from the Adidas treadmill protocol. If QZ cannot complete the initial connection or the setup wizard does not retain the selected bike in your current Android store build, try the [QZ Google Play beta](https://play.google.com/apps/testing/org.cagnulen.qdomyoszwift) and update QZ through the Play Store. Restart QZ with the bike awake and select the bike if prompted.

An Adidas C-1 owner confirmed that updating to the Android Play Store beta restored the connection and live cadence, power and resistance readings. The owner also confirmed using QZ with MyWhoosh afterward. The exact beta build number was not reported, and this result does not establish that the same change is present in an older stable release or that every resistance/terrain-control mode has been validated.


## Can I connect a Toorx SpeedMAG Pro bike to MyWhoosh through QZ?

A Toorx SpeedMAG Pro owner reported successful use of QZ on Android with MyWhoosh. QZ's current device registry recognizes the `SPEEDMAGPRO` Bluetooth name prefix. Close other apps connected to the bike, let QZ discover it, and verify live data in QZ before pairing the QZ virtual trainer in MyWhoosh.

The user reported that the MyWhoosh setup worked, but did not individually test or report specific automatic resistance or ERG modes; this does not establish compatibility with every training app or firmware.

## Does QZ support the NordicTrack T Series 9 bike with a basic LCD console?

A NordicTrack T Series 9 owner (model NTEX50725CW-INT.0) confirmed using QZ on an iPhone to display bike metrics. QZ's current device registry includes a NordicTrack/ProForm bike discovery path for Bluetooth names beginning with `I_EB`. Close iFIT and let QZ discover the bike automatically. Check that live data updates in QZ before connecting another training app.

A separate T Series 9 owner on Android confirmed that disabling **Virtual iFit** in **Experimental Settings** and restarting QZ resolved a MyWhoosh virtual-device discovery problem after the physical bike already connected successfully.

A separate owner of the exact **NTEX50725** model confirmed live metrics on an iPhone via the `I_EB` discovery path, with iFIT closed. The original build correctly read resistance changes made on the bike's console, but did not change the physical load using QZ's Resistance + / Resistance - buttons.

**Confirmed experimental resistance control:** The same owner tested iOS QZ 2.22 TestFlight build **1873** containing the experimental generic bike profile ([PR #6118](https://github.com/cagnulein/qdomyos-zwift/pull/6118), not yet merged into master). In **Settings > Bike Options > Proform/Norditrack Options > Specific Model**, select **ProForm/NordicTrack Generic Bike (Experimental)**, keep the `I_EB` bike selected, close iFIT and fully restart QZ with the bike awake. Enable **Auto Resistance** and test small Resistance + / Resistance - changes while pedalling gently. The owner confirmed that both the console level and the resistance they felt changed in response to QZ.

This establishes manual physical resistance control on that exact model in the tested beta. Automatic MyWhoosh gradient control, ERG, and other firmware/model variants have not been verified by this test; the feature is not established in the stable store build.

## Can QZ read cycling metrics from a Zipro Flame WM exercise bike?

A Zipro Flame WM (iConsole+) owner confirmed that QZ detected the bike and displayed cycling metrics on Android. The exact QZ build and individual metrics were not specified. This establishes local telemetry on that setup, not remote resistance control or compatibility with every training app. Verify the intended training app separately before relying on the bridge.

## Does QZ support the Trekkrunner TR4400 treadmill that uses Gfit.INTL?

QZ has a proprietary RunnerT/Activio treadmill driver. The Trekkrunner TR4400 advertises as `RunnerT` and uses the proprietary service `e54eaa50-371b-476c-99a3-74d267e3edae`, not standard FTMS. Close Gfit.INTL and other apps using the treadmill, wake the treadmill and let QZ discover it automatically.

An Android trial user confirmed live treadmill data, physical incline control while the belt was running, and the built-in GPX route in QZ's 3D map. Manual speed commands and automatic incline via Kinomap were not separately verified. Kinomap on the same Android tablet did not discover the virtual treadmill in that test; use a separate device for the training app if testing the virtual Bluetooth bridge, rather than assuming same-device pairing will work.

## Can I use QZ with the original Apex Rides bike without the Apex app?

The original Apex Rides bike can connect directly to QZ over its proprietary Bluetooth protocol; it is not an FTMS bike. Its Bluetooth name generally begins with `WLT8266BM`. Close the Apex app, wake the bike and let QZ connect. Resistance remains manually adjusted with the physical dial.

If QZ shows false speed or cadence spikes even with the pedals stopped, use an updated build containing the Apex family handling (see [merged PR #5524](https://github.com/cagnulein/qdomyos-zwift/pull/5524)). An owner confirmed in iOS QZ 2.22 TestFlight build 1848 that speed stayed at zero at rest, speed and cadence followed pedalling, and the displayed resistance followed the dial during a completed standalone session.

QZ estimates power for this bike; this test did not verify absolute power accuracy, automatic physical resistance control, or pairing with a third-party training app. Installing a test build is not the same as the fix being available in the stable store.

## How do I configure a USB CSAFE elliptical connection on Android?

For a compatible serial CSAFE console, use the **Life Fitness 95xi (CSAFE)** profile under **Settings > Elliptical Options** and enter a port name such as `COM1` in its **Serial Port** field. Connect a compatible USB serial adapter through USB OTG and allow Android's USB permission prompt, then restart QZ.

In Android builds containing [merged PR #6071](https://github.com/cagnulein/qdomyos-zwift/pull/6071), QZ's CSAFE serial path uses 9600 baud; a conventional name such as `COM1` selects the first USB serial adapter. This is distinct from a local `/dev/...` serial device or the special `auto` internal-port search.

The connector shape alone is not sufficient to determine the electrical interface or cable wiring. A CSAFE RJ45 port is not a network Ethernet port. Verify the manufacturer's documentation and the correct serial adapter/cable for your exact console before connecting anything. The Android configuration is supported in code; the Life Fitness 95X with an Engage touchscreen has not been hardware-verified by this case.

## QZ detects my NOHrD bike but stays on the connection screen without tiles. What should I select?

For a NOHrD bike exposing the Bluetooth Fitness Machine Service (FTMS), use QZ's generic FTMS bike selection rather than relying on automatic discovery alone.

1. Wake the bike by pedalling and disconnect any other app connected to it (including nRF Connect if used to inspect its services).
2. In **Settings > Bike Options > FTMS Bike**, select the bike's advertised `NOHRD` name and press **OK**.
3. Fully close QZ and reopen it while the bike is awake. Check that the dashboard tiles appear and live cycling metrics update.

An Android user explicitly confirmed that this restored the dashboard and bike metrics, including heart rate from a Garmin fēnix 8 running QZ Companion. This confirms live data on that FTMS bike, not physical resistance control or every NOHrD model. Garmin Connect activity upload is a separate integration from live watch heart rate.

## Can QZ control the resistance and physical incline of a Domyos EL900 elliptical?

Use a QZ build containing [merged PR #6670](https://github.com/cagnulein/qdomyos-zwift/pull/6670).

1. Open **Settings > Elliptical Options > Domyos Elliptical Options**.
2. Keep **Inclination Supported** enabled and enable **EL900: direct levels and control replies (restart QZ)**.
3. Fully close and restart QZ. Reconnect the EL900 and test small changes at a comfortable effort before starting a program.

An EL900 owner explicitly confirmed that a full QZ workout program worked on an iPad using QZ 2.22 TestFlight build **1868** and this configuration. The option uses the EL900's direct whole incline levels (1–15) and waits for matching motor-control replies instead of unrelated status packets.

The setting defaults to off and should be enabled **only for the EL900**; a Bluetooth name beginning with `Domyos-EL` does not identify the model. The successful workout does not establish remote Stop behavior or availability in the older stable store build.
