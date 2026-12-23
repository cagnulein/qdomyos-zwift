# Real Android process regression tests

`run.sh` builds a **test-only** provider APK from the production Java/AIDL sources,
two client APKs with different Android UIDs/processes, a vendor SensorData
Messenger fixture and an initially disabled standalone provider fixture. None of
these fixture components, bypasses, permissions or test entry points are packaged
in the QZ trial APK.

The instrumentation process sets its own `Build.MODEL` to an original Classic
model using reflection before the production worker starts. SensorData replies
are simulated. The actual private worker, Messenger requests, public AIDL service,
lease lifetime and client Binder callbacks execute on Android, not Robolectric.
PID and UID assertions enforce process isolation.

The four scenarios cover QZ-first/client-first startup, QZ closing while another
consumer remains, last-consumer release, a missed ADC with a late reply, a
checksum-valid out-of-range frame, two consecutive failed polls, real zeros,
a 2.3-second transport gap, and standalone introduction/removal.

The standalone fixture is a test central owner, not a claim that coordinated
embedded-owner arbitration has been implemented in another app. The existing
one-way priority is exercised. Native UI before/after validation and a 15-minute
ride on a physical Classic remain pending independently of these tests.

Run with JDK 17, Gradle 8.13, Android SDK 35/build tools and an API-28+ emulator:

```sh
tools/peloton-classic-tests/android/run.sh
```

The Peloton Classic reader workflow runs this on an API-28 x86_64 emulator and
uploads the complete instrumentation result and logcat. It requires all four
tests to execute and pass; the JVM-only reader job is not a substitute.

The vendor control Binder lives in a separate `ControlService`. Keeping a second
intent bound to `SensorService` itself would keep that service alive: Android can
reuse its cached Binder, so counting `onBind` calls would not measure reader
reconnections. Statistics remain in the vendor process, while the actual sensor
service may be destroyed/recreated. Enabling the standalone component also tests
an explicit PackageManager override of its disabled manifest default. The script
rejects Android `ServiceConnectionLeaked` diagnostics in addition to requiring all
four assertions to pass.

The standalone fixture also has a separate always-enabled control service. It
changes only its own equipment component via PackageManager; instrumentation
asserts both the fixture's and QZ's effective enabled state and resolution before
attempting handoff. This replaces a UiAutomation shell `pm` invocation that
returned no output and did not update the component on the API-28 runner. The
control never opens SensorData and is excluded from production APK sources.


`run-qt-quit.sh` is a separate acceptance suite against `QZ_TRIAL_APK`, the real
production APK. It installs only the two client apps and client-A instrumentation;
no provider, sensor, or standalone fixture replaces QZ. The actual Qt Quit menu
must kill the original host PID, both clients must observe Binder death, survive
in their own processes, and resubscribe to its replacement. A fake device is
configured for the emulator dashboard only; no hardware readings are asserted.
This does not replace a real Classic ride or full native visual validation.

The central fixture uses a distinct vendor binding intent. Android groups matching
intents, so onUnbind cannot count an individual leaving reader within the same
group. Vendor counters keep session identities per group and remove only that
group at release. The original maxSessions == 1 assertion still detects any
actual overlapping reader requests; a new binding never clears another group.

The Qt Quit scenario handles the existing first-run QZ notice through its actual
OK control once, only while the real dashboard is visible behind it. It records
that screen and accessibility tree as startup-notice evidence. No preference
bypasses the notice; production notices, license assets and defaults are unchanged.
Selectors match both Android text and Qt content descriptions for menu/Quit.

On the fixed 1080x1920/320-dpi emulator, if Qt omits the visible classic toolbar
from its accessibility tree, the test taps the observed menu-button centre at
(90,96). It records a screenshot and asserts that the actual Qt drawer opens
before finding and clicking Quit. No application hook or synthetic quit is used.
