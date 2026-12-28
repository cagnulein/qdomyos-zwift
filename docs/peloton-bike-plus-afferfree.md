# Bike+ telemetry through AfferFree

The Android Bike+ branch first looks for standalone AfferFree and then Grupetto's
AfferFree equipment provider. When neither is accessible, QZ uses stock Affernet
while it returns readings. If stock cannot connect or its reads fail persistently,
QZ releases that connection and switches to the embedded Titan USB reader.
The controller must be a dedicated Titan USB device. Android may ask for USB access.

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
