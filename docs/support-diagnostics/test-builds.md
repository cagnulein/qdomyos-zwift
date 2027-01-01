# Test and beta build verification

## A fix or test behaves differently from the build support expects

### Provide first

- The exact QZ version and build number that is **actually installed and running**.
- Where that build came from: App Store/Play Store, TestFlight, nightly release, or a specific GitHub Actions/test artifact.
- If support requested a particular build, confirm its exact build number before reproducing the issue.
- When a debug log is being reviewed, confirm that the log was captured **after** installing the requested build.
- A screenshot of the installed QZ build/version screen when there is any doubt.

- For Android, compare the **exact artifact variant** as well as the version: a normal phone/Bluetooth APK and a direct USB FitPro console APK can expose different options even when the update installs successfully.

### If still unclear

- Restart QZ after installing the requested build and reproduce the issue once more.
- Provide a fresh debug log from that reproduction. Do not reuse a log captured with an older build.
- For TestFlight, open the QZ app page and check the available builds/previous builds to verify that the requested one is the version currently installed.
- For a nightly or GitHub Actions build, provide the release/artifact link or identifier used for installation.

- If a ProForm/NordicTrack Bluetooth bike's experimental profile disappears after an APK update, verify that the artifact is the normal Bluetooth-capable build, not a FitPro USB console build. Check the persisted **TDF Companion IP** in the bike options before the replacement build and again after installation; a console build can introduce a `localhost` value that is inappropriate for the intended Bluetooth-only setup. Restore the intended setting, keeping unrelated device settings intact.

### Why it matters

- A debug log from a different build cannot validate a fix or behavior change that exists only in the requested build.
- TestFlight can expose multiple current or previous builds, so having access to a test build does not prove that it is the version currently installed.
- Confirming the running build before collecting another log prevents repeated tests against stale code and makes comparisons between reproductions meaningful.
- A confirmed ProForm 225 CSX report regained estimated power after installing the correct Bluetooth test variant and restoring the intended configuration. The user accepted the displayed values but the estimate differed from the console, especially at higher resistance; this does not establish accuracy or validate automatic resistance control.
- An iOS evaluation of a new cycling Pace tile appeared to remove previously tested steering tiles. Support traced these features to separate test branches, not an intentional removal. Both feature PRs ([#6396](https://github.com/cagnulein/qdomyos-zwift/pull/6396) and [#6098](https://github.com/cagnulein/qdomyos-zwift/pull/6098)) have since merged. When two test features appear mutually exclusive, compare the running build's source revision against both branches and their merge dates before changing configuration. A combined TestFlight build was supplied; simultaneous operation of both features on hardware was still unconfirmed.
- A Horizon test exposed the same speed-unit error when a newer general master TestFlight build replaced a model-specific test build; the protocol setting itself was absent. A BH ZX20 report likewise used a general master build without the expected unmerged control patch. Compare the candidate branch/build and actual available setting before calling a higher build number a regression; use the last known working assigned build for comparisons where supported. Do not reproduce unsafe motion merely to check a version.
- A TestFlight follow-up reported installing the expected Bluetooth-recovery build before a ride, yet the session's startup metadata identified the previous build. TestFlight later offered the expected update again. Check the actual installed build and the startup version in the new session log before classifying a failure as a regression of the candidate; no fresh hardware retest on the intended build had yet confirmed the recovery. Do not reinstall or change unrelated settings just to correct a version mismatch.

## The downloaded Android APK matches, but QZ still behaves like an older build

### Provide first

- Exact test artifact link or ID and the SHA-256 of the downloaded APK, if support supplied a reference checksum.
- Installed QZ version/build and a fresh log captured after installing the APK.
- State whether the machine is an embedded Android console, and whether installation was performed through ADB or the normal package installer.

### If still unclear

- With ADB access and support guidance, use `adb shell pm path org.cagnulen.qdomyoszwift` to locate the installed package APK.
- Pull the installed `base.apk` to a computer and calculate its SHA-256; compare with the intended artifact, accounting for split APK packaging where applicable.
- If the installed file is verified, collect a new log from a single controlled action and identify the expected versus actual command behavior. Avoid repeatedly reinstalling the same verified APK.

### Why it matters

- Verifying the downloaded artifact alone does not establish which package Android is running.
- An installed-package checksum can separate a stale installation from a runtime command-path problem, preventing unnecessary repeated builds or downloads.
- A FitShow Pause/Resume follow-up appeared to reproduce a fault after a corrected APK was assigned. The installed side-menu Build line revealed the older revision despite the identical 2.22.0 version label. Checking that line before requesting another treadmill test isolated the stale installation; the owner then confirmed correct operation after the intended APK update. Verify build ID or installed checksum rather than relying on download success or repeated reproduction.
- When TalkBack does not expose a build label, check the installed version in Android's App info independently of the Play Store listing, which may display an offered update instead. In one comparison the installed store beta suffix remained after an attempted test installation; a clean install after an independently verified backup removed that suffix. This confirmed replacement of the store build, not the precise artifact checksum or the accessibility fix itself. Verify the intended build before testing the screen-reader behavior; follow the existing [Android installation FAQ](../faq/android.md) for backup and restoration.

## An embedded Peloton bike starts QZ but cannot initialize or read the bike

### Provide first

- Confirm whether the hardware is the original Peloton Bike or Bike+, and whether QZ is installed **on the bike's console** rather than on a separate tablet or phone.
- Provide the exact installed APK filename, release date or artifact link, and running QZ build number. Confirm whether the APK matches the hardware variant.
- State whether the failure occurs at launch/initialization or only after starting a workout, and whether any metrics appear.
- If the report is that Peloton login succeeds but live power/cadence never appear, ask where QZ is running and whether those metrics change in **QZ on the console while pedaling**. Record successful account login separately from successful bike-data acquisition.
- If the intended receiver is a Garmin watch, ask for the exact watch model and whether the goal is **live sensor data during an activity** or **a completed-workout upload**. Record the phone platform and where each app runs before requesting pairing screenshots.

### If still unclear

- Compare the installed build with the current machine-specific nightly artifact for that hardware variant. For the original Bike, the workflow publishes `android-debug-peloton-bike.apk`; Bike+ uses a separate build. Do not substitute the generic Android APK.
- After installing the correct current build, reproduce the initial startup once and provide a **fresh** QZ log only if the failure persists.
- Record whether the console runs OpenPelo and which startup step remains incomplete.
- If QZ launches but every live tile remains at zero, compare the console's native Just Ride mode with QZ and record whether the console refuses the live-data request in the QZ log. Ask for the exact console software version and whether the failure began after an update; do not repeatedly reinstall a known-matching APK or infer a hardware failure when native readings work.
- For a provider build that initially reads the bike and then loses all live metrics, check whether QZ itself remains responsive, whether data returns without restarting, and whether an additional sensor-reading app was running. Record the selected provider and timestamps of the last valid sample, provider disconnect/stale-data event and any recovery in the same log. Compare QZ alone with other sensor-reading apps closed; QZ detecting a provider is not proof it remains healthy or that a fallback was selected.
- For a setup where SmartSpin2k itself supplies bike telemetry and controls resistance, establish whether a separate embedded Peloton reader is actually required. If it is not, compare the ordinary Android build with SmartSpin2k selected as the physical FTMS bike (see the [device-compatibility FAQ](../faq/device-compatibility.md#qz-discovers-my-smartspin2k-on-a-schwinn-ic4-but-does-not-connect-how-can-i-select-it)). Record which source provides each metric and the original build/profile before changing builds. Preserve settings with a backup and account for APK signing differences; do not switch a setup that actually needs the embedded reader. The alternative path was proposed for the HR-recording symptom but had not yet been retested.
- If an external provider remains selected after its app is force-stopped, compare with that provider running and live readings visible; if Android offers a reversible Disable option, compare QZ-only startup with it temporarily disabled, then restore it. Do not uninstall a working provider or infer that force-stop prevents a service from being rebound. Capture the failing zero-telemetry startup before switching applications. Compare resistance at the same physical knob position on the native bike display, the provider app and QZ before altering power/speed gains.

### Why it matters

- Peloton class/account integration and the console's live bike-data path are different layers. Establishing live metrics in QZ first prevents a downstream watch-pairing investigation from hiding an upstream acquisition problem; it does not establish that a particular watch accepts those metrics.
- The CI workflow produces separate Peloton Bike and Bike+ APKs. A correctly installed but older or wrong-variant APK can appear to be a bike initialization problem.
- In a confirmed startup case, switching from an older original-Bike APK to the current original-Bike nightly resolved the issue immediately, without further configuration changes.
- For a previously working original Bike that loses live power and resistance after a console software update, record the last working console/QZ versions and first failing versions. A candidate embedded alternative sensor provider was supplied for that scenario, including sensor sharing with compatible apps; successful acquisition, manual knob readback and coexistence on actual hardware were initially unverified. Verify QZ-only power, cadence and resistance readback during pedaling and normal manual knob changes, then check zero/rest and resume before testing the receiving app or additional providers; do not assume the update caused the failure merely from its timing.
- Follow-up identified the original Bike variant in the native-Just-Ride/zero-metrics report. A separate original-Bike owner reported an untrusted-caller error in a failing build and confirmed that an earlier experimental provider build from [PR #6403](https://github.com/cagnulein/qdomyos-zwift/pull/6403) restored bike data and SmartSpin2k automatic resistance during short tests. That is hardware evidence for the tested revision, not the current draft HEAD, release readiness, coexistence or long rides. The specific console-update timing in the other reports remained uncertain.
- The same short test reported that SmartSpin2k failed to connect without the HR strap but worked with it. A follow-up comparison confirmed the same association, including no knob movement without the strap and successful automatic resistance with it. Compare otherwise identical startup logs with the strap absent/present; support prepared a candidate connection change to avoid waiting for the strap in PR #6403. A later owner test confirmed that SmartSpin2k connected and moved the knob without the strap, and that automatic resistance and live HR worked with the strap. This is hardware validation of the tested connection change, not of all provider revisions. The same test explicitly reported an empty fully expanded live HR chart and an empty saved chart with zero average/max HR despite a changing live tile. A chart hidden by panel size is therefore not a sufficient explanation. Check recorded HR independently of the tile; see [heart-rate source diagnostics](heart-rate.md#heart-rate-intermittently-drops-to-zero-during-an-otherwise-working-workout).
- Another original-Bike owner reported restored operation after installing the experimental build, whereas a separate owner reported all metrics disappearing while pedaling after about 30 seconds in two tests of a later provider revision, despite a responsive app. Support had previously observed loss and return of readings in that case. Short successful acquisition tests therefore do not establish sustained acquisition or automatic provider fallback. Use build-specific logs and compare exclusive access first; neither competing-provider ownership nor a fallback defect was established for the repeated dropout.
- For the repeated dropout, support identified an external sensor-service connection in the log but could not identify which application supplied it. If another sensor-reading app is installed, force-stop it through normal Android app controls, restart QZ and compare sustained QZ-only telemetry. This is a provider-isolation test, not confirmation of a competing app or fallback bug. A distinct Bike+ report with the current Bike+ APK still needed startup logs; original-Bike provider results should not be generalized to Bike+.
- A follow-up embedded Peloton report confirmed that QZ telemetry recovered on one attempt after opening the external reader and leaving it running. Support identified the external reader in both reviewed logs, including a session after its app had been force-stopped; the short later capture did not contain the full zero-metrics period. The rider also confirmed that the provider and QZ showed the same resistance while both differed from the native Peloton display. This localizes the observed resistance discrepancy upstream of QZ's provider readback, not a demonstrated QZ conversion issue. Provider disabling/fallback, the reason for the intermittent startup and the cause of the upstream scale discrepancy remain unverified.
- A separate Bike+ test of an experimental local telemetry-service build still produced no QZ readings even when the external reader was running and showed data. Do not select that service under FTMS Equipment: this path consumes local provider telemetry, not a Bluetooth FTMS connection. Confirm the Bike+ APK, provider version, actual local service connection and a fresh startup log; the classic-bike workaround is not evidence that Bike+ provider acquisition is fixed.
- In a Bike+ follow-up, support reported both local AfferFree endpoints were reachable but the provider explicitly reported that its USB permission was missing and no telemetry was available. A visible Grupetto DIRCON advertisement does not establish local USB sensor acquisition. Check the provider's own permission state and live cadence/watts independently before changing QZ's virtual profiles. If the permission dialog does not appear, use normal Android permission/provider controls and compare a single intended provider; the alternative provider test still failed according to the owner. An anomalously high cadence in another app was reported separately, with the originating application/provider and actual cadence still to be established. Do not treat either provider discovery or a successful socket connection as sensor data.

## A trial/test build works briefly, but longer workouts may be interrupted

### Provide first

- Exact installed QZ version/build and APK or artifact identifier, plus whether this is a trial build or another distribution.
- Report the exact license-status banner at startup (confirmed, not found, or no message noticed), and whether the app has actually reached the trial time limit or only completed a shorter test.
- State whether support has enabled test access and whether the authorized email is saved under **Settings > General Options > Email** in lowercase. Do not post the email address publicly.

### If still unclear

- After support confirms access is enabled, save the authorized email and fully restart QZ. Report the new startup banner and whether the issue persists. Share the configured email privately only if support needs to compare it with the authorized account.
- If the banner confirms access but the app still exits, report the exact elapsed time and any trial-expiry message, and distinguish this from an ordinary crash or device disconnection. Do not reinstall or buy another license merely to check the status.
- If access is enabled but the license remains missing after entering the authorized email via autofill, manually re-enter the exact lowercase email privately in the QZ setting, save it and confirm that it persists after restart. A test-build user reported the license began working after manual entry; it does not prove autofill caused the earlier failure. Do not share screenshots containing credentials.

### Why it matters

- A successful short hardware test does not establish that trial access is active. In a reviewed case, a short test appeared unrestricted but the next startup showed a missing-license banner; the user subsequently confirmed successful activation.
- Checking the installed build and explicit license status prevents a trial expiry from being mistaken for a hardware or Bluetooth regression. See the [settings FAQ](../faq/settings.md) for email-based unlock guidance.
