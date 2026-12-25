# Peloton Classic embedded reader

This change is stacked on PR #3639 (`peloton_v1_grupetto`). It is for the original
Peloton Bike touchscreen. It does not add Bike+ or Tread control.

## Automatic operation

QZ first discovers a compatible installed AfferFree equipment provider, then its
legacy USB-only endpoint, then the shared equipment provider. An installed owner
retains priority when offline or permission-blocked: QZ does not start a competing
hardware reader. A matching provider must be exported, enabled and accessible.

Without an external owner, QZ tries the stock `IV1Interface` callback service.
A successful Binder connection is not proof of working sensors. After five seconds
without fresh, complete telemetry, QZ unbinds that service before opening its own
private reader. The embedded reader uses AfferFree's SensorData protocol on verified
RB1VO/RB1VQ models, including numbered tablet variants. It sends only the four fixed
read queries (or just the cadence query for combined frames). It never writes
calibration or resistance targets. No additional application is required.

The embedded reader keeps a passive stock binding, permits its initial probe,
and can request a service stop once after two failed rounds. Android may refuse
that request and other clients can keep the port busy. Retries have bounded backoff.
QZ does not force-stop applications, request root, or request ADB privileges.

Package/provider changes are rediscovered during a session. The old subscription
and binding are released before selecting a different owner. Disconnected and old
callbacks cannot restore readings after a switch. Missing fields are not treated as
zero. Coherent samples expire at 500 ms (USB/shared native), 1000 ms (SensorData),
or 1500 ms (stock Classic callbacks). Zero watts/cadence is a valid sample.

## Shared service and upstream updates

QZ's own metrics and external clients use one reference-counted engine. The exported
AfferFree equipment endpoint shares that same session and keeps it alive until the
last client leaves, including after QZ releases its own connection. It yields to an
installed external owner. See [the provider and discovery contract](afferfree-qz-provider.md).
Existing clients need the opt-in discovery helper to find the QZ endpoint.

[Upstream synchronization](afferfree-upstream-updates.md) records exact sources and
local patches, checks for updates, preserves MIT terms and proposes reviewed updates.

## PR APK versus nightly

The Classic base branch sets `pelotonSensorBranch = true` in `bluetooth.cpp`.
This applies to both pull-request and nightly builds. The nightly does not set a
Peloton preference for this feature. No new setting or manual toggle is needed.
The ordinary `android-build` PR job builds this branch, including the embedded
reader, and publishes `peloton-classic-android-trial` containing `android-debug.apk`.
The schedule-only job that checks out PR #3639 is not the candidate build.

## Tester instructions

1. Save a QZ settings backup somewhere outside QZ's own storage, such as Downloads
   or cloud storage. Uninstall QZ, install the candidate `android-debug.apk` on the
   Peloton touchscreen, then restore the backup. Android may ask to allow installation
   from the browser/file manager. Keep the candidate's commit/build information.
2. No additional app, cable, sensor pairing, or Peloton integration toggle is needed
   for the Classic internal reader. Unlock the tablet and open QZ. Accept QZ's normal
   Android permissions if requested.
3. Enable **Experimental → Debug Log**, restart QZ and begin pedalling. Allow up to
   30 seconds for automatic connection and recovery. Use the same QZ workout setup
   as before; no sensor-reader selection is required.
4. Ride for 5–10 minutes, change cadence and manually turn the resistance knob.
   Check power, cadence and resistance. Stop pedalling for at least 10 seconds, then
   resume. Power/cadence should return to zero at rest and resume without restarting.
5. Close and reopen QZ once, then repeat a short test. Send the debug log, the build
   hash/date and the tablet Android/Peloton version. Include a short screen recording
   or screenshots if the tiles stay empty or freeze, and the approximate event time.

The candidate is experimental. A passing fixture test is not a successful hardware
verification. The requested tester's private email and support thread are kept out
of this public document.

## Validation and licensing

`tools/peloton-classic-tests` compiles the production Java sources and generates
the actual AIDL interfaces. Robolectric tests exercise asynchronous SensorData
replies, complete rounds, checksum errors, missing/reordered replies, cancellation,
provider priority and permissions, stale samples, reconnects and binding handoffs.
The real QZ Android PR build checks that the original MIT license is in its APK.

The exact AfferFree source revision is recorded in `tools/afferfree/upstream.json`.
See `licenses/AfferFree-NOTICE.md` for the subset and modifications, and the complete
upstream license in `licenses/AfferFree-MIT.txt`, also bundled byte-for-byte at
`assets/licenses/AfferFree.txt`. The upstream copyright and warranty disclaimer are
preserved. No vendor APK or extracted vendor code is included.

Native before/after visual validation and a physical Classic ride remain pending
until matching baseline/candidate APKs and a tablet are available. Do not merge on
fixture results alone.
