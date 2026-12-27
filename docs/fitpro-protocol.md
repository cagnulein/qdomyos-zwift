# FitPro BLE protocol foundation

The transport-independent C++11 implementation now has an opt-in BLE adapter.
Choose **ProForm/NordicTrack Generic (Experimental)** under Treadmill Options
→ Proform/Nordictrack Options → Specific Model, then restart QZ. The default
Other and all existing model profiles retain the previous behavior.

The generic adapter targets the device-04 treadmill family. Discovery,
limits and capture-verified polling must succeed before control. Explicit QZ
Start unlocks and arms; speed/incline writes are limited to workouts started
by QZ, and to the machine and QZ safety ceilings. It starts conservatively at
1–2 km/h (if allowed) and zero incline. Stop/pause use workout-mode writes;
no automatic legacy fallback, movement retries, or workout resume on reconnect.
Use the safety key and stand beside the belt when first testing. A communication
failure requires physical STOP; software cannot guarantee stopping a disconnected
machine. Unknown firmware, physical START takeover, and additional families
are not yet supported.

## Older Power 545i consoles (experimental)

The PETL79817.0 capture confirms limits of 1–18 km/h and 0–10% incline,
but the extended telemetry is 52 bytes rather than the expected 49 bytes.
The adapter probes the four essential fields plus optional pulse before
initialization, falls back to the four essential fields on an unsupported
pulse response, and never changes telemetry layout during motor control.
Pulse uses the common QZ heart-rate routing: a selected BLE heart belt is
not overwritten; Ignore built-in HR uses the normal external sources.

The physical console test on 2026-12-18 confirmed speed/incline from the
setpoint (0/1), running mode 10 and zero setpoint after physical STOP
(mode 3). The field 16 actual belt speed was zero in every valid sample,
including 174 moving samples. A motor command acknowledgement or matching
setpoint therefore does **not** establish physical motion or physical stop.

A narrowly scoped **experimental** write path is enabled for the captured
device/version fingerprint and bounds in the already opt-in generic profile.
Other reduced-layout consoles remain read-only. Only a QZ-owned, explicitly
started session can send speed/incline writes; mode 2 or 10 and a positive
setpoint are required. The driver requires readback of commanded setpoints
before additional motion changes, does not take over a physical-started
session, and does not remotely resume from mode 3. The normal machine and
QZ/user speed and incline limits apply, with no additional model-specific cap. Stop/pause
readback confirms only the console state and zero setpoint, not actual motion.
Motor-command failures are not retried. The 2026-12-18 follow-up captures
confirm the optional pulse layout, an accepted unlock (status 0x02) and a
rejected preparation write to field 108 (status 0x04), before any Start.
Discovery (0x81) advertises field 95 but not 108. For this exact captured
firmware only, use the field-95-only preparation already present in the
legacy ProForm Z1300i and L6.0S driver initializations, followed by a fresh
idle poll. Do not write field 108 on release; revoke QZ's local authorization
and require a new explicit Start/unlock. A validated status-4 rejection of
field 95 before movement disables control for the connection but preserves
telemetry. Timeouts and motor-command failures remain fail-closed.
Actual preparation acceptance, Start, speed/incline writes and physical
stop are **not yet hardware-validated** on this console.
For the first supervised remote-control test, keep the belt unoccupied,
stand beside the treadmill within reach of its physical STOP and emergency
key, and verify physical response to each small change and physical STOP.
Do not use automatic control from other apps until verified.

## Attribution

The unlock computation is adapted from [OpenFit UnlockCalculator.kt](https://github.com/BaconWappedBitcoin/openfit/blob/main/android/protocol/src/main/kotlin/com/ofit/protocol/UnlockCalculator.kt)
(BaconWappedBitcoin/openfit, GPL-3.0-or-later). Its [unit test](https://github.com/BaconWappedBitcoin/openfit/blob/main/android/protocol/src/test/kotlin/com/ofit/protocol/UnlockCalculatorTest.kt)
provides the T6.5 capture. See also [OpenFit protocol notes](https://github.com/BaconWappedBitcoin/openfit/blob/main/android/docs/protocol-notes.md).
The frame, checksum and notification padding rules are cross-checked against
QZ's existing ProForm treadmill driver and captures.

## Evidence

| Capture | Result |
| --- | --- |
| OpenFit NordicTrack T6.5, 2026-11-23 | Computed payload and all unlock BLE chunks match existing QZ T6.5S profiles |
| QZ T Series 8, 2026-11-12 | Computed payload and all chunks match the QZ capture; console replied to VerifySecurity with status 0x02 |
| QZ capture, 2026-10-30 | Candidate differs from legacy device-07 payload; no successful unlock established |
| QZ capture, 2026-10-08 | Candidate differs from legacy device-07 payload; no successful unlock established |

Only relevant protocol bytes are included, not full logs, serial-number
queries, Bluetooth addresses, or customer details. The latter two captures
are negative comparisons, not evidence that the new candidate works or that
the existing driver is wrong. The upstream model-specific correction remains
unverified independently. The tests are in the regular qdomyos-zwift-tests
target; no new workflow is needed.

## Next steps before wider rollout

1. Replay more complete discovery exchanges from known working legacy models;
   compare candidates against transmitted payloads AND accepted responses.
2. Investigate equipment-family differences (including 0x07), checksum variants
   and the upstream model-specific correction. Do not assume every console
   uses the same handshake or command family.
3. Validate the opt-in session on real treadmills: arming, start, stop,
   pause, readback, manual operation, and disconnect/reconnect. The adapter
   rejects unexpected status or telemetry lengths. Do not enable by default.
4. Add wider field-capability negotiation and hardware coverage before expanding
   to other equipment families.

## ProForm/NordicTrack generic BLE elliptical (experimental)

Under **Elliptical Options → Proform/Nordictrack Elliptical Options**, enable
**ProForm/NordicTrack Generic Elliptical (Experimental)** and restart QZ.
Leave FTMS Elliptical disabled and turn off the legacy individual elliptical
profiles. Close iFIT so it does not occupy the Bluetooth connection. The
new switch defaults to off and affects the existing `I_EL` driver only.

The adapter uses the same validated FitPro BLE framing and checksum as the
treadmill generic codec, but family 0x06. It negotiates the advertised
fields, reads the maximum resistance (field 42) and polls the supported
telemetry fields rather than interpreting isolated notification offsets.
It reads native resistance (2), watts (3), cadence (5) and speed (16).

Replay of the ProForm Trainer HL HIIT PFEL07523-INT.2 capture (2026-12-27):
the old static 0x90 unlock was rejected with status 4 and its resistance
writes with status 8, even while the read-only polling remained valid.
Field 42 reports 22 levels; the manual sequence 1 → 3 → 6 → 9 → 6 → 3
returned 0, 1362, 2724, 4086, 2724, 1362 in field 2. Field 2 is a
normalized value, not the level number. Zero is presented as level 1
for this observed initial state.

Only the captured device/firmware capability fingerprint is allowed to
try resistance writes initially. Other supported elliptical variants are
read-only until they have equivalent evidence. The first explicit
resistance request while pedaling asks for dynamic unlock; only a valid
success reply permits the resistance write. The candidate wire encoding
uses the existing SE7i/S700 formula. A complete success ACK and a
matching fresh telemetry readback are required before the next change;
no automatic retransmission, inclines, start, stop, or legacy fallback.
Control rejection or a persistent readback mismatch disables writes for
the connection; the user can continue manually and send a debug log.
A transport timeout stops the experimental session and requires reconnect.

First test with Auto Resistance enabled, iFIT closed, and no other
controlling app or automated workout. Pedal slowly; use the machine's
physical buttons to set level 1 and then 3, 6, 3. Check displayed
cadence, speed, watts and resistance in QZ. Then use only QZ's resistance
+/- buttons for small changes (e.g. 3 → 4 → 3) and check the physical
console and effort after each change. If a change is not applied or
unexpected behavior occurs, stop testing automatic control. Send the
complete debug log from before connection through the test, with the
actual console levels. Successful hardware unlock and resistance
control are **not yet validated**. If the experiment fails, an Android
Bluetooth HCI snoop of the same session using iFIT can identify its
actual initialization and control commands.
