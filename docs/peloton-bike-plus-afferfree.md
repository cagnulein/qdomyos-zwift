# Bike+ telemetry through AfferFree

QZ discovers standalone AfferFree equipment first, then its compatible USB
endpoint, then Grupetto. It checks the Binder interface, subscribes, and uses
a snapshot if callbacks have not provided a fresh Bike+ reading. Status and
rejections are logged without recording raw hardware identifiers or packets.

A resolved external service keeps priority even when it has no data or QZ
lacks its read permission. Grupetto declines a binding when standalone is
available. If standalone exposes both actions and an accepted connection has
no valid samples after eight seconds, QZ can try the other action on that same
provider after closing the first binding. Binding failures trigger rediscovery.
QZ only attempts stock Affernet or embedded USB when external providers no
longer resolve. If stock fails, QZ releases it before opening the embedded
reader. Android may ask for USB access. A third-party app can still own the
physical port independently, so a physical test is needed to verify coexistence.

The embedded provider shares its session through the
`org.afferfree.client.EQUIPMENT` service action in `org.cagnulen.qdomyoszwift`.
Declare `org.cagnulen.qdomyoszwift.permission.AFFERFREE` and add QZ under
`<queries>` to access it from another app. The service publishes only its own
USB readings, clears expired readings, and rejects control methods. The existing
stock path still handles QZ's resistance commands. Third-party providers are used
for telemetry only.

To test a build on Bike+, collect the QZ startup log. Look for `BikePlusProvider`
or `QzBikePlusService`, pedal to confirm valid updates, then stop and check zero
cadence and watts. Test the stock path, Grupetto 0.0.91, and the USB fallback
separately. For USB fallback, launch with other USB readers closed and accept the
Android prompt. Confirm that two simultaneous clients receive the same sequence
and that disconnecting one leaves the other working.

The imported protocol and client contract use an identified upstream revision
and the complete MIT license, as listed in `licenses/AfferFree-NOTICE.md`.


The Bike+ reader workflow compiles the Android bridge and runs telemetry and
provider policy checks. For PR 6583 it verifies the dedicated APK against the
exact previously delivered artifact, installs both in order on an emulator,
and launches QZ after the upgrade. The emulator cannot supply Titan telemetry.
