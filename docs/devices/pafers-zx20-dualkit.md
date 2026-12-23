# BH ZX20 Dual / PAFERS DualKit Smart (experimental)

Enable Pafers Treadmill and the ZX20 Dual / DualKit profile, then restart QZ. Speed and incline are read from `55 1d` telemetry. Remote speed and incline control uses legacy PAFERS commands and is experimental and unverified on this device. The QZ home Start button can request an experimental start sequence; keep the safety key within reach. This implementation has not yet been validated on the physical treadmill.

## Evidence from FitConsole

The stationary capture with the safety key removed had ten application queries followed by `55 08 01 00` and `55 0a 01 02`. Another stationary capture with the key inserted showed the same initial queries, but the latter Stop packet occurred much later, after a `55 0b` notification. The status-byte meaning and whether the notification caused the write remain unconfirmed.

In a subsequent capture, the app Start was followed by these writes in order: `55 29 04 00 00 00 00`, `55 0a 01 02`, `55 01 06 20 00 b0 00 b0 00`, `55 15 01 00`, `55 0f 02 01 00`, `55 11 01 00`, `55 08 01 01`, and later `55 0a 01 01`. There were intervening notifications and delays; this code does not reproduce their exact timing or establish the meaning of every response. Repeated `55 0d 0a ff ff ff ff ff ff ff ff ff ff` polling followed.

The treadmill was controlled from its physical console. Reports transitioned through 1.00, 1.10 and 1.20 km/h and incline 1, which match the driver's interpretation of bytes 9, 10 and 11. The capture does not show speed or incline commands issued from the app. A `55 09 01 00` notification was followed by `55 0a 01 00`, and safety-key removal later preceded `55 0a 01 02`; neither establishes a remotely controlled Stop sequence. ATT write completion and `55 c0` responses do not prove motor execution.

## Earlier build-1831 regression

The supplied build-1831 log recorded three Start writes following `Start_inner`, including one following workout autostart. The origin of the other two calls was not established; the log text alone does not prove a user tap. The capture did not show a PAFERS Start notification before those writes. This motivated guarding the physical Start separately from the generic session Start path.

Only 13-byte `55 1d 0a` notifications are interpreted as ZX20 telemetry; capability replies such as `55 b6 0a` can have the same length and must not overwrite readings. The ZX20 profile preserves a reported 1.00 km/h while legacy profiles retain their existing conversion.

## Start gating and limitations

The home screen's Start button arms this model only after initialization and a recent (at most three seconds old) zero-speed telemetry notification in the current connection. The normal `requestStart` then advances the recorded writes one per update, finishing with one Start packet and periodic polling. A Stop, pause, disconnect, stale telemetry, or nonzero speed during preparation cancels the pending sequence. Requests from workout autostart, Peloton and other paths cannot arm the driver. This protection is local to this device profile; it does not change automatic behavior for other devices.

Speed and incline requests use independent legacy PAFERS commands after a manual Start, while recent telemetry reports a moving belt. The known legacy encoding accepts whole-number targets only; fractional and out-of-range values are discarded rather than rounded. The commands have not been verified on this hardware. Start preparation includes writes that may change device mode, speed or incline; even the zero-speed notification is not proof of key state or safety. The exact prerequisites, effect of each command, acknowledgement semantics and timing are not known. This is an experimental candidate, not confirmation of interoperability or safety on hardware. Do not distribute or test a build without reviewing these limitations.

## Regression and validation

Run `python3 tst/ToolTests/test_pafers_init.py`. The recording transport exercises connection setup, replayed telemetry, the home button path and unarmed automatic Start, cancellation at every start phase, disconnection, unexpected movement, separate speed and incline commands, rejected fractional requests and other device profiles. This mock is not native Qt, Bluetooth or treadmill hardware validation. Native builds and real-device validation are still required.
