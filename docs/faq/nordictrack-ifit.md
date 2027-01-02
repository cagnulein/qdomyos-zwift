# NordicTrack / ProForm iFIT consoles

## Can I run QZ directly on a NordicTrack or ProForm console without QZ Companion?

Yes. On supported Android-based NordicTrack and ProForm consoles, QZ can be installed directly on the machine. QZ Companion is not required.

There are two different QZ builds for this. Choose the build according to the iFIT interface installed on the console and whether iFIT will remain running.

| Method | When to use it | iFIT state | How QZ talks to the machine |
|---|---|---|---|
| **gRPC** | Newer consoles with the new iFIT **3D interface** | **iFIT must be installed, signed in, and running** | QZ talks to iFIT over gRPC, and iFIT talks to the machine |
| **FitPro USB** | Old or new iFIT versions, or when direct hardware access is preferred | **iFIT must be completely stopped/disabled** | QZ talks directly to the machine hardware over USB-HID |

Do not use the two methods at the same time.

### Which APK should I install?

Download the appropriate APK from the latest QZ nightly release:

<https://github.com/cagnulein/qdomyos-zwift/releases/latest>

#### gRPC builds

These builds work **only with the newer iFIT 3D interface** and require iFIT to remain active.

- Treadmill: `android-debug-nordictrack-treadmill.apk`
- Bike: `android-debug-nordictrack-bike.apk`
- Rower: `android-debug-nordictrack-rower.apk`

There is currently no released NordicTrack gRPC elliptical build in the standard nightly list. An experimental read-only elliptical APK is being tested separately in [PR #6391](https://github.com/cagnulein/qdomyos-zwift/pull/6391).

**AirGlide 16i:** An owner of a NordicTrack AirGlide 16i with an Android 13 GlassOS console confirmed that the experimental `android-debug-nordictrack-elliptical.apk` (from the `nordictrack-elliptical-android-trial` CI artifact) received live workout data from iFIT after the FitPro USB elliptical build had failed to provide telemetry. Use the gRPC method with iFIT active rather than stopping it for FitPro USB. This test build is read-only and does not send physical resistance or incline commands. The PR is still unmerged, and sustained transmission to a separate training app has not been validated.

#### FitPro USB builds

These builds access the exercise machine hardware directly over USB-HID and do not depend on the iFIT software interface. They can therefore be used with both older and newer iFIT versions.

**iFIT must not be running while using a FitPro USB build.** If necessary, force-stop or disable iFIT before starting QZ so that iFIT does not keep control of the hardware.

- Treadmill: `android-debug-fitpro-treadmill.apk`
- Bike: `android-debug-fitpro-bike.apk`
- Elliptical: `android-debug-fitpro-elliptical.apk`
- Rower: `android-debug-fitpro-rower.apk`

## How do I install QZ directly on the console?

The procedure is similar to installing QZ Companion: you first need access to the Android system on the NordicTrack / ProForm console, then install the appropriate QZ APK.

### Method 1: install from the console browser

This is usually the simplest method.

1. Enter **Privileged Mode** / the Android desktop on the console.
   - On many iFIT consoles this is done from the main iFIT screen by tapping an unused area 10 times, waiting about 7 seconds, and tapping the same area another 10 times.
   - If the console asks for a privileged-mode response code, follow the procedure supported by that console/iFIT version.
2. Open the Android **Browser** on the console.
3. Go to the QZ releases page:
   <https://github.com/cagnulein/qdomyos-zwift/releases/latest>
4. Under **Assets**, download the APK that matches your machine and the communication method described above.
5. Open the downloaded APK.
6. If Android blocks the installation, open the requested Settings page and enable **Allow from this source** for the browser/file manager, then start the APK installation again.
7. Launch QZ from the Android app list.

For screenshots and examples of entering the Android environment and installing an APK on an iFIT console, the older QZ Companion installation guide is also a useful reference:

<https://github.com/cagnulein/QZCompanionNordictrackTreadmill>

A factory reset is not normally required just to install the direct QZ APK.

### Method 2: install over ADB from another computer

If USB/Wi-Fi debugging is available on the console, the APK can also be installed with ADB.

1. Enter the Android settings on the console.
2. Enable **Developer options** and **USB debugging** / ADB access.
3. Note the console IP address.
4. From a computer with ADB installed, connect to the console, for example:

```text
adb connect CONSOLE_IP:5555
```

5. Install the APK you downloaded from the latest QZ release:

```text
adb install -r android-debug-nordictrack-treadmill.apk
```

Replace the APK filename with the gRPC or FitPro build appropriate for your machine.

### Method 3: transfer the official APK over a private local network

If an older console's browser cannot download from GitHub and neither ADB nor USB storage offers a usable installation path, download the correct official APK on your computer first. A NordicTrack S22i (NTEX02117.2, Android 5.1.1) owner successfully installed the FitPro bike APK this way from a Windows PC.

1. Put the official APK in a dedicated folder containing only the APK, for example `C:\QZTransfer\APK`. Connect the PC and console to the same trusted private network.
2. If Python 3 is already available, open Command Prompt. If it is not installed, the official Python for Windows embeddable ZIP is an alternative: extract the entire ZIP into a separate folder and run its `python.exe` from that folder (or use its full path). Follow any computer administrator restrictions; do not change security policies to make this work.
3. Use `ipconfig` to find the PC's active local IPv4 address. For example, with address `192.168.1.100`, run:

   ```text
   python -m http.server 8000 --bind 192.168.1.100 --directory C:\QZTransfer\APK
   ```

   If using the extracted ZIP, replace `python` with the path to its extracted `python.exe`. Substitute your own local IP and APK folder.
4. In the console browser, open `http://192.168.1.100:8000/android-debug-fitpro-bike.apk`, again substituting your actual PC address and the filename appropriate for your equipment. Open the downloaded APK from Android Downloads and install it.
5. Press **Ctrl+C** in the PC's Command Prompt to stop the temporary server as soon as the download finishes. It is not needed for workouts.

Serve only the dedicated APK folder on a trusted local network. Do not expose the server to the Internet, forward ports, or change firewall rules on a public or managed network. The confirmed S22i setup displayed live watts and cadence after installation; the procedure does not establish hardware support for other consoles.

## What do I do after installation?

### If you installed a gRPC build

1. Keep **iFIT installed and enabled**.
2. Sign in to iFIT.
3. Start iFIT and leave it running. The gRPC build depends on the active iFIT application to communicate with the machine.
4. Start QZ on the console and configure QZ for the app or virtual device you want to use.
5. iFIT can remain in the foreground while QZ runs in the background.

If your console does not have the newer iFIT 3D interface, the gRPC build will not work. Use the FitPro USB build instead.

**NordicTrack S10i:** An S10i owner explicitly confirmed that the gRPC bike build worked when installed on their console, including physical elevation control while following a GPX route. This is a confirmed result for that console and build path, not a guarantee for every S10i console generation, FitPro USB, or ERG/resistance control.

### NordicTrack X24 Gen 7: QZ receives metrics but cannot change resistance

On the tested GlassOS/gRPC setup, leaving iFIT open was not sufficient: resistance commands were rejected while the native workout was idle. Start a **Manual / Quick Start workout directly in iFIT**, then open QZ and keep that native workout active. With Zwift disconnected and ERG disabled, pedal gently and test a small resistance increase and decrease from QZ before connecting another training app.

The X24 owner confirmed that physical resistance responded in both directions without changing settings or installing another APK. The reported log contained 25 accepted commands and no `STATE_INVALID` errors. This verifies manual resistance control with an active native workout, not final ERG accuracy or support for every GlassOS firmware. This procedure is for gRPC, not FitPro USB.

### FreeMotion CoachBike: gRPC option for the newer iFIT interface

A FreeMotion CoachBike owner with an Android 9 GlassOS console had no live bike telemetry using FitPro USB. Support recommended switching to the gRPC bike build (`android-debug-nordictrack-bike.apk`, from the December 24, 2026 nightly), because the console had the newer iFIT workout interface. Keep iFIT installed, signed in and running, start a manual workout in iFIT, and check live metrics in QZ before pairing the training app.

After this guidance, the owner confirmed completing a MyWhoosh workout with QZ on the bike console and MyWhoosh on an iPhone, with good power readings and manual resistance adjustment while following power targets. No second QZ instance is required on the phone for that arrangement. Use both devices on the same local network and pair QZ's virtual trainer in MyWhoosh.

The confirmation did not independently identify the installed APK or its build number. The verified outcome after the gRPC guidance is successful telemetry and manually adjusted resistance during the MyWhoosh workout; smooth automatic ERG control was not confirmed. This is not a blanket compatibility claim for all CoachBike firmware or the FitPro USB route.

### If you installed a FitPro USB build

1. Make sure **iFIT is completely stopped**. Force-stop or disable it if necessary.
2. Start the FitPro version of QZ.
3. QZ will access the machine hardware directly over USB-HID, without iFIT or QZ Companion in the middle.

If iFIT is running at the same time, it may keep control of the USB hardware and prevent QZ from communicating correctly.

### Older NordicTrack Commercial S22i (NTEX02117)

An owner of the older S22i console running Android 5.1.1 confirmed that QZ 2.22.0 installed directly on the console using **android-debug-fitpro-bike.apk**, with both resistance and physical incline control working. Use the FitPro USB procedure above, stopping iFIT completely before using QZ and closing QZ before returning to iFIT. This is a confirmed model/build combination, not a guarantee of compatibility with every S22i revision. The same owner later confirmed importing a personal GPX route and following it using the 2D map. The 3D map did not work on that older console; use the 2D view as a fallback. Automatic simultaneous resistance and incline changes from GPX routes were not confirmed on this model.

If live cycling metrics briefly appear and then drop to zero, and Garmin integration is not needed for this setup, try temporarily disabling the enabled options under **Garmin Options**. Another owner of the same NTEX02117 console, using QZ 2.22.0 FitPro USB, explicitly confirmed that live cycling data started working after turning off the Garmin options. The individual Garmin switch responsible was not isolated; this is a confirmed workaround, not a diagnosis of the cause or a requirement for every S22i.

### NordicTrack Commercial S22i Gen 5 (NTEVEX18718.5)

A Gen 5 S22i owner running Android 7.1.2 confirmed that the December 23, 2026 nightly **android-debug-fitpro-bike.apk**, installed directly on the console using its browser, received live speed, cadence, power, resistance and incline. The native workout player was stopped for the FitPro setup. The owner also confirmed connecting a computer to QZ's WebSocket API; see the [WebSocket API guide](../40_web_socket_api.md).

This confirms telemetry and WebSocket connectivity on that console, not automatic resistance or incline control. Use the FitPro USB installation guidance above; the exact setting change that resolved the initial zero readings was not isolated.

### MyWhoosh with a console-installed FitPro bike build

An S22i owner explicitly confirmed that the GitHub **android-debug-fitpro-bike.apk** installed on the console worked with MyWhoosh; the exact S22i revision and individual control modes were not reported. Another older S22i installation confirmed live watts and cadence and virtual-trainer discovery. Use the FitPro procedure above, leave QZ running on the console with the native iFIT app stopped, and pair QZ from MyWhoosh on a separate device. Look for **Wahoo KICKR 0000** as power source and controllable trainer rather than a device literally called QZ; **Wahoo HRM** is the heart-rate service. There is no need to run another QZ instance on the device running MyWhoosh. Test any desired automatic resistance mode separately.

## How can I hide the iFIT overlay when using QZ as the main console dashboard (gRPC)?

On newer iFIT consoles, try the built-in iFIT display controls rather than stopping the iFIT application:

1. If you want Privileged Mode to persist across restarts, try creating the two nested folders `/sdcard/.wolfDev/keepme` in the console's internal Android storage. Enable hidden-file visibility in your file manager if necessary. Both components are directories, and `keepme` can remain empty. See [the Privileged Mode discussion](https://github.com/cagnulein/qdomyos-zwift/issues/5716#issuecomment-6827300876). In addition to the Commercial 1750 report, a NordicTrack Commercial 1250 owner confirmed that Privileged Mode remained accessible after three consecutive restarts using this procedure. Whether iFIT honors this directory still depends on the console and firmware; keep iFIT running when using the gRPC build.
2. If QZ offers to launch automatically at startup, enable that option.
3. In iFIT, open **Workout Settings** at the bottom of the screen and turn off the unwanted workout overlay components.
4. Use the **double-arrow resize button** at the bottom of the iFIT screen to adjust the remaining overlay, then bring QZ to the foreground.

**Keep iFIT installed, signed in and running in the background.** The gRPC build needs iFIT to communicate with the machine. Do not force-stop or disable iFIT just to hide its overlay; that is only appropriate for the separate FitPro USB method.

This display procedure was suggested for a ProForm Carbon Pro with Android 13 and iFIT 2026.08.25 in [issue #6068](https://github.com/cagnulein/qdomyos-zwift/issues/6068#issuecomment-7359370267). Speed and incline reading/control and belt start were confirmed on that setup, but successful overlay removal and automatic startup have not yet been confirmed there. Menus may vary by iFIT version. Verify live metrics and safe operation after changing the display; keep the physical stop controls and safety key accessible.

## Do I still need QZ Companion or a second device?

QZ Companion is not required with either of these direct-console methods. QZ itself runs on the NordicTrack / ProForm Android console and communicates with the exercise machine using either gRPC through iFIT or direct FitPro USB-HID access.

If QZ Companion was previously installed, **removing it is recommended but not strictly required**. The direct-console QZ builds do not use it anymore, so keeping it installed provides no benefit. Uninstalling it also keeps the setup simpler and avoids accidentally starting an obsolete bridge that is no longer needed.

You may still use another device for Zwift, Rouvy, or another training application, depending on your setup.

**Intervals.icu on older consoles:** An owner of a 2018 NordicTrack 2950 with an Android 5.1.1 console confirmed that Intervals.icu workouts ran as expected with the FitPro treadmill build installed directly on the console. No second QZ instance is required for this local workout use. The exact APK build and individual control modes were not reported; this does not establish Bluetooth accessory support or third-party login/upload compatibility on the older console.

## Can QZ FitPro USB control speed and incline on a NordicTrack T9 without running iFIT?

**Yes, manual speed and incline control on a NordicTrack T9 has been explicitly confirmed** using QZ FitPro USB running directly on the treadmill's Android console.

1. Use the **FitPro USB treadmill** build (`android-debug-fitpro-treadmill.apk`) on the console. Keep **iFIT fully stopped** so it does not compete for the USB-HID hardware; an active iFIT subscription is not needed for this direct-hardware method.
2. Start QZ on the treadmill console, confirm that treadmill telemetry updates, and test a **small manual speed and incline adjustment** while remaining able to stop the treadmill safely.
3. To create an interval session on the same console, open **QZ → Workout Editor**, choose **Treadmill**, and enter the desired speed and incline steps. QZ's editor supports treadmill intervals and **Save & Start**; see the [Workout Editor guide](../workout-editor.md).

The **confirmed T9 test covers manual speed and incline commands**, not yet a complete automatically controlled interval workout. Verify short, gentle intervals on the specific console before relying on programmed transitions.

A separate iPhone running QZ is **not required** for this local-console workflow. Remote creation/start of FitPro workouts **from another QZ instance over Wi-Fi** is a different workflow and should not be assumed to work without a separately tested client connection. The gRPC build is likewise a different mode: it needs a newer iFIT 3D interface and iFIT running, whereas FitPro USB does not.

## How do I use QZ with a ProForm Smart Power 10.0C bike with an older iFIT console?

For the **ProForm Smart Power 10.0C (PFEX69420C.1)**, a confirmed setup runs QZ **directly on the bike's Android console**, rather than connecting QZ on a phone using only the bike's IP address.

1. Enter the console's **Privileged Mode** and open its Android browser (see the console installation instructions above).
2. Download and install the **FitPro USB bike** build, `android-debug-fitpro-bike.apk`, from the [QZ nightly releases](https://github.com/cagnulein/qdomyos-zwift/releases). Do not use the standard phone APK or the gRPC build for this older iFIT interface.
3. **Completely stop iFIT** before starting QZ so it does not retain control of the bike's USB hardware.
4. In QZ on the console, set **TDF Companion IP** under **NordicTrack bike options** to `localhost`, and **Max Resistance** under **Bike Options** to **22** (the bike's resistance-level count). Enable **Virtual Bluetooth Device**.
5. Pedal and verify cadence, power, and resistance in QZ. For Zwift on a **separate** device, pair the QZ virtual trainer (often **Wahoo KICKR 0000**) as the power source and controllable trainer.

A rider explicitly confirmed that the direct-console setup worked. **Automatic terrain-driven resistance from Zwift was not yet confirmed in that case** and should be tested separately; seeing a target resistance in QZ does not prove that the bike applied it. This setup does not run Zwift on the bike's iFIT display.

## Does the ProForm Studio Bike Pro 22 work with QZ running directly on its iFIT console?

**Yes, on the tested ProForm Studio Bike Pro 22 (PFEX92220-INT.0, classic iFIT console running Android 8.1)**, the **FitPro USB bike** build worked directly on the console.

1. Use the **FitPro USB bike** APK, `android-debug-fitpro-bike.apk`, from QZ's nightly builds; do not assume the **gRPC NordicTrack bike** build will work with this older iFIT interface.
2. **Fully stop iFIT** before opening QZ so the two applications do not compete for direct hardware access.
3. Pedal and verify that QZ receives **cadence, power and speed**, then try a small resistance adjustment.
4. If another app should receive the data, configure QZ's virtual device and pair the training app to QZ rather than directly to the console.

**Confirmed test:** cadence, power, speed and resistance control worked during a ten-minute ride with the FitPro USB bike build. The gRPC bike build had failed to control resistance on this console. This is evidence for the specified model and build, not a guarantee for every Studio Bike Pro 22 console revision. See the direct-console installation and FitPro/gRPC differences above.

## QZ on my Android phone cannot reliably discover QZ FitPro USB on a NordicTrack treadmill over DIRCON. What should I check?

For a setup with QZ FitPro USB on the treadmill console and a second QZ instance on an Android phone, check the phone's discovery configuration separately from the console's hardware connection.

1. Confirm that QZ FitPro USB on the console receives live treadmill metrics, and that the phone and console are on the same local network.
2. If you intend to connect using DIRCON rather than the older NordicTrack IP-based connection, clear any old NordicTrack 2950 IP setting (`nordictrack_2950_ip`) on the phone and restart QZ.
3. If DIRCON discovery is intermittent or takes several minutes, temporarily turn off Android's system-wide **Battery Saver** (power-saving mode) on the phone, then restart QZ and retry discovery. Also check the app's battery restrictions; see the [Android FAQ](android.md).
4. Verify that the phone connects to the console's virtual treadmill (in the confirmed setup, **Wahoo TREAD 0000**) and receives live metrics before testing small speed or incline changes. Keep the physical emergency stop accessible.

**Confirmed support case:** On a NordicTrack X9i with QZ FitPro USB on the console and a Xiaomi Android phone, clearing the old IP setting restored the phone-to-console connection and speed/incline control. Discovery was still intermittent even though an Android service-browser app could see the advertised services. After disabling Battery Saver, QZ discovered the console within the first discovery window in two consecutive tests. This confirms the discovery workaround, not remote Start/Pause/Stop support, which was being tested separately.

## My older NordicTrack treadmill sends live metrics but QZ Companion cannot control it. Can I use an external Android device over USB as a last resort?

On a **NordicTrack T14.0 with an Android 5.1 console**, a user reported that QZ Companion could receive treadmill metrics but could not reliably send control gestures to iFIT. The user eventually reported success with an external Android device connected directly to the treadmill's control board through the internal mini-USB connection normally used by the original Android console.

**Try the non-invasive approach first:** install the FitPro USB treadmill build directly on the original console and completely stop iFIT, as described above. This is a suggested alternative for the T14.0, not a confirmed result on that model.

If that is not possible, the reported external-device setup used:

- An Android phone or tablet connected by USB to the treadmill controller instead of the original Android console.
- `android-debug-fitpro-treadmill.apk` from the [QZ nightly releases](https://github.com/cagnulein/qdomyos-zwift/releases). The user specifically reported that the NordicTrack (gRPC) and standard paid builds did not work for this connection.

**Important — last resort only:** accessing internal wiring is not a normal QZ installation procedure. Have a qualified technician verify the connection, USB host compatibility and electrical suitability for your exact console revision; disconnect mains power before any hardware work. Do not bypass or modify safety circuits. Before using the treadmill, confirm that its physical stop controls and emergency safety key still work, then verify telemetry and only small speed/incline adjustments from a safe position without anyone on the belt. Do not use this setup if any safety function is unavailable. Opening the console may affect the warranty.

The external USB setup was reported working on this specific T14.0; the report does not establish compatibility with other models or revisions, specify the required USB adapter, or separately confirm every control and safety function. No hardware modification should be attempted solely on the assumption that all NordicTrack consoles use the same USB connection.

## Can a NordicTrack S15i with an older Android console send metrics to MyWhoosh and receive automatic resistance commands?

Yes, in a confirmed setup with the FitPro bike build running directly on an S15i Android 7 console and MyWhoosh on a separate Android tablet.

Use the **FitPro USB bike** installation described above, with iFIT fully stopped. Confirm that QZ displays live power, cadence and speed before connecting MyWhoosh. Pair QZ's virtual trainer in MyWhoosh as both **Power Source** and **Controllable Trainer**, not merely as a cadence or speed sensor, and enable **Auto Resistance** in QZ.

The rider confirmed that MyWhoosh could change the physical bike resistance after following the setup guidance. Manual incline control from QZ also worked, but manual resistance changes from the QZ tile did not. The exact setting responsible for restoring MyWhoosh control was not isolated. HOLOFIT and Octonic on a Meta Quest 3 received speed and cadence in this setup, but automatic control from those apps was not confirmed. Receiving metrics does not establish that an app sends trainer-control commands.

## My older Wi-Fi ProForm Pro 7500 treadmill connects but QZ only shows incline. Which IP setting should I use?

For the tested ProForm Pro 7500 (PFTL14214.1, 2015), use the treadmill's Wi-Fi driver rather than the Tour de France bike driver.

1. Keep the treadmill console and the device running QZ on the same local network and identify the console's IP address.
2. Clear the **TDF4 IP** field under Bike Options > Proform Options, and save the empty field.
3. Enter the console's IP address in **Settings > Treadmill Options > Proform/Nordictrack Options > Proform IP**, press OK, and completely restart QZ.
4. Check live treadmill speed and incline while the belt runs at a safe low speed. Do not rely on the connected indicator alone.

The owner confirmed that both incline and speed became available after moving the IP address to the treadmill-specific setting. QZ's current discovery code selects the dedicated ProForm Wi-Fi treadmill driver when that field is populated. This confirms telemetry, not remote Start/Stop or speed control on every console revision.

## Can a local dashboard read QZ's live metrics from a NordicTrack or ProForm console over WebSocket?

Yes. The [QZ WebSocket API guide](../40_web_socket_api.md#usage) documents the workout event, which publishes the live training metrics approximately once per second. An Android console owner has confirmed connecting a computer to QZ's API. The WebSocket feed is independent of whether the machine's particular driver supports motor control.

**Network safety:** QZ's current built-in WebSocket/HTTP server listens on all network interfaces, and the API also accepts control commands. A client reading only telemetry does not make the server read-only. The current implementation does not provide a supported localhost-only, read-only or authenticated mode. Use only a trusted, isolated local network, restrict access to the console at the network level if possible, and never port-forward or expose the server to the Internet or untrusted clients. This is especially important on treadmills where control commands may change belt speed or incline. Always keep the physical safety controls available.

## Can QZ control the NordicTrack S27i directly on its console?

An S27i owner with an Android 9 console confirmed that QZ ran directly on the bike's touchscreen and that both physical resistance and incline control worked. The exact APK type and version were not identified, so follow the [console build selection above](#can-i-run-qz-directly-on-a-nordictrack-or-proform-console-without-qz-companion) based on the iFIT interface and verify the controls before riding.

For local route workouts, QZ's **Open GPX** feature can load a route with elevation data from the console itself; see the [GPX training program guidance](training-programs.md#a-gpx-route-makes-my-bikes-resistance-too-high-on-climbs-can-i-make-it-easier). This is an alternative to running a separate 3D cycling app. The S27i report confirms the console's controls, not automatic GPX gradient control or a MyWhoosh session on the console.
