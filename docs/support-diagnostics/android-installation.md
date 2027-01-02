# Android installation and embedded consoles

## QZ crashes, restarts, or behaves unexpectedly after manually installing an APK

### Provide first

- The exact fitness machine make and model.
- Whether QZ is running on the machine's built-in Android console/tablet or on a separate Android device.
- The Android version, if known. For an embedded console, also report its CPU architecture (for example, 32-bit ARM) and whether Google Play Services/Play Store are present.
- The exact APK filename or download link that was installed, and whether it came from Google Play, a QZ GitHub release/nightly, or another source.
- Describe what happens from launch through the failure, including whether the problem starts after a permission request or restart.

### If still unclear

- Confirm that any previous QZ installation was removed before installing the intended build, including clearing its app data/cache when appropriate.
- Provide a screenshot or photo of the error shown by Android.
- If the app still exits or crashes, collect an Android bug report/crash report in addition to any QZ debug log that can be produced before the failure. Include the exact fatal signal/exception, native library and stack trace from logcat if available; note whether the crash follows Bluetooth permission dialogs or activity recreation.

### Why it matters

- QZ has machine-specific Android builds in addition to the general Android build. Knowing the machine and the exact APK immediately distinguishes an installation/build mismatch from a runtime device problem.
- Built-in fitness-machine consoles can differ substantially from normal phones/tablets even when both run Android, so identifying where QZ is installed is important before changing QZ settings.
- The exact failure point helps distinguish an Android permission/restart problem from Bluetooth discovery or machine-protocol problems.
- A QZ debug log may end before an application crash is explained; an Android bug/crash report can provide the platform-level reason for the exit.

## Android refuses to install a QZ test APK

### Provide first

- Device model and Android version.
- Installed QZ version and the source of both the installed version and the attempted test APK.
- Exact installer error text or screenshot, and available **internal storage**, the extracted file's exact filename, extension and size (not just the ZIP size). Include the GitHub Actions run and artifact name if applicable. Record whether Android identifies it as an update and whether the failure occurs during extraction or installation.

### If still unclear

- If the extracted file is an Android App Bundle (.aab) rather than an .apk, verify the matching installable APK artifact from the same run/revision before troubleshooting the device. An AAB is not directly installable as a normal APK; do not recommend uninstalling QZ to resolve this mismatch.
- If the error says insufficient memory/storage on an embedded console, check whether a smaller device-specific APK exists for the **same required driver and fix revision** before deleting apps or data. See the [console build variants](../faq/nordictrack-ifit.md). Compare the actual APK sizes and confirm that the replacement contains the requested fix.
- If ADB is already available, collect the Android package manager's full install error code with the same APK. For an invalid-package or update conflict, support can compare the installed and candidate APK package IDs, Android versionCodes and signing-certificate fingerprints; the generic installer message alone does not establish a signature mismatch. For `INSTALL_FAILED_VERSION_DOWNGRADE`, compare numeric versionCodes rather than the displayed version name. Prefer a compatible test APK with an acceptable versionCode if one exists for the required revision; use the backup procedure below before a necessary clean installation.
- Before any necessary clean installation, export QZ settings to a .qzs file and verify that it is readable outside app storage. Back up workout history and separate profiles, and retain the working installer if available. Do not remove iFIT or other console software to resolve a QZ package conflict. See the [Android FAQ](../faq/android.md) for installation guidance.

- For `adb install` failures mentioning `/data/local/tmp` and **No space left on device**, collect the free space on the actual `/data` filesystem separately from shared/SD storage (for example `adb shell df`), the APK size, Android API level, ABI and console hardware revision. Also establish whether QZ is intended to run on the console at all or on an external host. Verify the candidate build's supported API/ABI before investigating smaller artifacts; moving the staging file does not establish that the package can install or run.

### Why it matters

- Package installation errors occur before QZ starts and cannot be explained by QZ runtime logs.
- Build source and installer error help distinguish signing, compatibility, and storage problems. A confirmed console case installed a smaller dedicated APK after a larger generic APK failed for insufficient memory. In a separate case, an invalid-package update was traced to differing signing certificates; neither symptom alone proves the same cause on another device. A separate verified test APK failed because its versionCode was lower than the installed Play Store build; that error was distinct from a signing mismatch.
- An older console report had far less free internal `/data` space than the APK size despite substantial free shared storage. This establishes a staging-storage failure, not compatibility with that Android release or the feasibility of a stripped-down APK.

## QZ runs on an embedded Android treadmill console but receives no telemetry

### Provide first

- Exact treadmill and console model, Android version, QZ build, and whether QZ is installed directly on the console.
- State whether the console itself displays changing speed or incline while QZ remains at zero; distinguish physical treadmill buttons from QZ buttons.
- Confirm whether the manufacturer's dashboard or an overlay remains running when QZ starts, and whether QZ is expected to use **USB-HID (FitPro)**, **gRPC via iFIT**, serial/UART, or Bluetooth. For NordicTrack/ProForm, provide the exact APK variant rather than assuming every on-console QZ build has the same requirements.

### If still unclear

- Run a short controlled test with QZ in the foreground and the manufacturer application stopped **only if using a direct-access build that requires it**, where safe and supported; note if the manufacturer overlay reappears after pressing Start. For a **gRPC** build, iFIT instead needs to be running; do not stop it as part of this test.
- Share the relevant QZ machine-specific setting and a debug log covering startup plus a single speed or incline change.
- If ADB access is available, report whether the manufacturer app/service restarts or continues to hold the USB or serial interface. If Android settings become inaccessible or iFIT relaunches immediately after Force Stop, report that behavior before requesting further intervention. Do not disable safety controls or permanently remove system packages.

### Why it matters

- A proprietary console may show live values through its own application while QZ cannot read the shared USB-HID or serial interface. FitPro and gRPC builds have **opposite iFIT-state requirements**, so confirming the build and whether iFIT reclaims control is essential.
- Physical controls, QZ commands, and telemetry are separate paths; testing them independently avoids mistaking a port-ownership conflict for an external training-app problem.
- A startup log and the manufacturer's app state distinguish serial access contention from missing decoding or control support.
- A NordicTrack S22i Gen 5 (console part 392570, Android 7.1.2) owner confirmed installing and launching the direct FitPro bike build, but all live readings stayed at zero despite working physical resistance/incline buttons and the main iFIT workout services being stopped. This is not the previously confirmed older Android 5.1.1 configuration. Check the console-specific TDF Companion IP setting (`localhost` for the intended local-console path), the selected APK and complete USB permission/initialization log before stopping additional services. A follow-up confirmed live speed, cadence, power, resistance and incline and a working local WebSocket consumer on this console. Which setting or other change restored telemetry was not established; physical remote control was not tested. A trial interruption is a separate issue.
- On an older NordicTrack S22i (NTEX02117, Android 5.1.1), readings initially appeared and then all dropped to zero while QZ stayed open. The owner reported that disabling Garmin Options restored cycling data. If telemetry initially works, compare the same local acquisition path with unused Garmin integration options disabled before diagnosing USB contention. Record which options differ and whether the drop recurs; the individual trigger and underlying mechanism were not established.
- In a classic iFIT ProForm Trainer 12.0 Android 7 console experiment, an external scanner connected to an on-console test peripheral exposing synthetic FTMS treadmill data. This verifies the console-to-phone BLE peripheral path only; the scanner did not prove that the embedded treadmill's actual motion data was acquired. Likewise, USB device enumeration alone does not establish a supported FitPro protocol. Before enabling a virtual treadmill or a read-only receiving app, establish actual live speed/incline acquisition on the appropriate direct-access build with iFIT closed; use the [iFIT FAQ](../faq/nordictrack-ifit.md) to choose between classic direct USB and newer iFIT gRPC. Actual machine telemetry and physical control were unverified.

## No QZ debug file appears on an embedded Android console

### Provide first

- Confirm Debug Log was enabled in QZ Experimental Settings and that a short reproduction was completed.
- State whether any QZ log appeared in the accessible app files or Documents directory, and identify the console model and Android version.

### If still unclear

- If ADB access is available, support may request a short timestamped Android logcat capture covering one safe test action, alongside the status of manufacturer apps using the serial interface.
- Do not disable manufacturer safety controls or services solely to gather logs.

### Why it matters

- Android system logs may expose serial-port access or process conflicts when QZ's own logging is unavailable.

## QZ on a console shows live metrics, but a second QZ instance cannot connect

### Provide first

- Identify the console hardware, exact console APK variant and build, and the platform/build of the second QZ instance. Describe which instance connects to the physical machine and which is expected to connect to a published virtual device.
- Confirm that cadence/power (bike) or speed/incline (treadmill) are already live on the console before attempting the second connection.
- For NordicTrack/ProForm bike installations, report **TDF Companion IP** separately on the console and the receiving phone/computer; distinguish a local `localhost` value used by the FitPro console from a saved legacy Companion IP on the receiver. Screenshot the receiver's **Manual Device** selection and the actual virtual-device name it discovers.
- Ask what the second device is intended to do (display metrics, control the workout, or relay watch HR). A full direct-console QZ installation can run local workouts without the obsolete treadmill Companion. Verify local telemetry and safe separate local actuator tests before troubleshooting a phone that may be needed only for HR.

### If still unclear

- If the receiver is intended to connect to the console's QZ virtual device rather than legacy Companion, compare a receiver-only restart with the old Companion IP cleared and the intended advertised virtual device selected. Leave the working console settings unchanged; do not clear a Companion IP that is required by an intentionally different setup.
- Record whether the receiver obtains live metrics before opening any other training app. If it still fails, collect a receiver debug log from startup through discovery and pairing, and a corresponding console log if its publishing stage is uncertain.

### Why it matters

- The legacy Companion IP can select a different connection path before discovery of the intended virtual device. In a confirmed console-to-Mac case, clearing the receiver's old IP and selecting the virtual device restored cadence and power without changing the console.
- A working direct-console hardware link does not establish that its virtual-device client works; resolving those stages independently avoids changing a healthy USB connection. See the [NordicTrack/ProForm console FAQ](../faq/nordictrack-ifit.md) for the separate console setup requirements.
- A reviewed NordicTrack 1250 console test obtained live speed/incline with the gRPC build after the direct USB build failed. The phone still showed zero; Apple Watch-to-phone-to-console HR delivery and automatic workout control were not yet confirmed. On that console, Home returned to Android's desktop and Recents listed QZ but not iFIT. Preserve the working gRPC configuration and running iFIT; the absence of an iFIT task in Recents is not proof that the service stopped, and a launcher replacement is not an appropriate diagnostic prerequisite.

## An embedded console opens USB-HID but the FitPro session never starts

### Provide first

- Fitness machine type, exact machine/console revision, Android and iFIT versions, intended QZ transport and exact FitPro APK variant/build. Report whether the iFIT screen is visible or its service restarts after Force Stop.
- Identify the first failing stage in the QZ startup log: USB enumeration or permission, transport open, initial FitPro query/subscription, or later metric decoding. Note the exact first error and which live QZ metrics remain zero.
- If Apple Watch heart rate is also relayed to the console, collect matching phone and console logs, noting the actual Watch session start and failed machine startup separately. Record whether the console's speed is genuinely zero and whether watch measurements arrive at the console before changing sensor settings.

### If still unclear

- With the equipment stationary, fully close QZ and perform a normal physical power cycle of the machine (not just an Android reboot). For a direct USB build that requires exclusive access, force-stop iFIT where supported, check whether it restarts, then open QZ and capture the entire connection and session initialization. Do not permanently disable system services or safety features.
- If ADB is already available, collect `adb shell dumpsys usb` and a short `adb logcat` covering the failure. Share these privately, redacting identifiers. Compare the first failed USB operation after opening the transport; do not troubleshoot the downstream virtual Bluetooth device until physical telemetry works.
- If considering a gRPC alternative, verify that the machine type and console support it and that iFIT remains running for that transport. A candidate alternative is not proof of compatibility.

### Why it matters

- In a reviewed elliptical report, the USB-HID transport opened but the initial FitPro V2 session failed with a USB write returning -1, before any metrics could be acquired. An opened transport does not establish a working protocol session; the cause of the write failure and any gRPC alternative remained unverified.
- A FreeMotion CoachBike direct FitPro report similarly identified a startup USB write failure despite USB permission and discovery. After a normal power cycle and force-stop of the two relevant iFIT workout apps, QZ still showed Connecting with zero power/cadence. No visible iFIT relaunch was observed; background process or interface ownership remained unverified. Successful virtual LAN pairing in the same setup did not imply successful USB acquisition. Use the existing startup capture and process/interface evidence rather than repeatedly stopping or removing system services.
- In a FreeMotion CoachBike follow-up, support reported that the same direct USB handshake failed again before valid telemetry while native iFIT readings worked. The [CoachBike gRPC FAQ](../faq/nordictrack-ifit.md#freemotion-coachbike-grpc-option-for-the-newer-ifit-interface) records the alternative-transport outcome. After a repeat initialization failure and verification of the newer iFIT interface, compare native manual-workout readings with QZ over the appropriate alternative transport before connecting MyWhoosh. Correct power readings and manual resistance were reported, but automatic ERG remained choppy and the exact installed APK was not confirmed. Distinguish the successful alternative path from an actual USB repair, and evaluate ERG separately rather than returning to repeated USB force-stop tests.
- A FitPro treadmill startup review reported a successful HID open followed by no initial DeviceInfo response and immediate transport closure, even though the dashboard looked connected. No USB-permission failure was reported. Repeatedly rebooting or force-stopping iFIT sometimes worked for the owner but did not establish the cause. If USB debugging is enabled and ADB is not required, a stationary comparison with only that setting changed is a diagnostic test, not a confirmed cure. Preserve the failed startup log before restarting; retry/reinitialization changes require hardware validation.
- On the same experimental FitPro cadence build, support reported repeated Watch cadence and HR values arriving at the Android console despite zero cadence on its tile. The new cadence path gated display on nonzero treadmill speed, which never arrived in the failed USB session. Restore physical telemetry first; then compare Watch and console cadence during normal safe movement, checking strides/min versus steps/min (approximately twice the Watch value in this build). In this case missing cadence on the tile was not proof of a broken network relay. A subsequent moving-console test confirmed both live HR and cadence, with the console reporting approximately twice the Watch stride rate.
- Comparison of twelve FitPro console logs confirmed eleven missing DeviceInfo responses and one successful handshake with live telemetry. Turning off USB debugging and clearing USB defaults had not reliably resolved the startup. A test build with bounded retries of the initial read-only handshake and improved connection-state reporting was prepared; the owner then reported four successful startups and accurate live Watch cadence/HR on a workout. This confirms those starts and cadence on the tested build, not sustained recovery on all consoles or the underlying cause of the refused handshake. Keep motor Start/Stop separate from initialization retries; if failure recurs, save the first failed startup before rebooting.
