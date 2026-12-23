# BH ZX20 Dual / PAFERS DualKit Smart

Enable **Pafers Treadmill**, then **BH ZX20 Dual / DualKit Smart (connection only)** in Pafers Options and restart QZ. Selecting the model enables Pafers Treadmill and disables BH IBoxster Plus and Pafers Rower. This profile receives telemetry; QZ session Start/Stop, speed and incline requests do not control the machine. A subsequent physical test reported that the console Start button did not start the belt while either QZ or FitConsole was connected. Physical console control while connected is therefore unverified. The generic Pafers and IBoxster profiles retain their original behavior.

## Capture comparison

The complete supplied stationary FitConsole PacketLogger capture is 2,152 bytes: 69 records over 29.191 seconds. It contains 14 outgoing ATT writes (2 CCCD, 12 application), 14 ATT write responses and 41 notifications. The safety key was removed and Start was not pressed. This is the entire supplied filtered capture, not a full sysdiagnose or a moving-belt protocol trace.

| Phase | FitConsole writes in order | Previous QZ build 1831 | New ZX20 profile |
| --- | --- | --- | --- |
| CCCD subscription | `00 00`, then `01 00` | enabled directly | reset, await response, enable, await response |
| Queries | `55 XX 01 ff` with XX = bb, 0c, 25, 1f, b5, b6, b7, b8, 28, 0b | same query sequence | same query sequence |
| Final connection writes | `55 08 01 00`, `55 0a 01 02` | same | same |
| Remaining capture window | no outgoing writes; unsolicited `55 1d 0a …` notifications | recurring `55 0d 0a ff …` polling | no polling |
| Session Start / workout requests | not present in the capture | could send `55 0a 01 01`, speed/incline and Stop | consumed without hardware writes |

Responses include `55 c0 02 25 e1`, `55 c0 02 08 c1` and `55 c0 02 0a c1`. Their status semantics and hardware command success are not established by this capture. An ATT write response/characteristicWritten confirms transport completion, not that the treadmill accepted or executed a command. No arbitrary delay or motion-control encoding is inferred from this stationary trace.

Only `55 1d 0a` 13-byte notifications are interpreted as telemetry on this profile. Capability responses such as `55 b6 0a` can also be 13 bytes and must not overwrite speed/incline. A raw speed of 1.00 is preserved on ZX20; the legacy 1-to-0 workaround remains on the older profiles. A speed reading does not establish safety-key state.

## Follow-up capture with the safety key inserted

A second filtered FitConsole capture covers a stationary belt and an unsuccessful physical-console Start attempt. The treadmill reportedly starts from the console when both apps are closed, but did not start while FitConsole was connected. This does not identify which packet or condition prevents console Start.

The first 11 application writes match the earlier sequence through `55 08 01 00`. The final `55 0a 01 02` occurs about 80.5 seconds after console mode, not immediately after it; a `55 0b 01 00` notification appears about 2 ms before that write. The capture alone does not establish a causal relationship. Earlier in this capture, `55 0b 01 01` follows the corresponding query, whereas the earlier key-removed capture contained `55 0b 01 00`; the meaning of this byte is not confirmed.

All 96 periodic `55 1d` reports in this capture contain zero speed and incline. There are no observed application Start or speed/incline writes and no moving-belt telemetry. This capture does not validate physical controls, runtime command encodings, response status semantics or telemetry at nonzero values. Do not infer the delayed Stop's trigger or assume that matching the bytes alone reproduces FitConsole's behavior.

## Origin of the three Start writes

The complete supplied build-1831 log has 5,471 lines / 1,543,396 bytes. Its 367 application writes consist of 10 queries, one `55 08 01 00`, two `55 0a 01 02` (one initialization, one runtime), three `55 0a 01 01`, and 351 polling packets.

| Write time (CET) | Logged software path |
| --- | --- |
| 15:41:43.513 | `Start_inner` at .274, then `bluetoothdevice::start()` queues requestStart, then `paferstreadmill::update()` writes Start |
| 15:42:53.509 | XML workout loaded; `trainprogram_autostart_requested` at .262, `Start_inner` at .283, then the same driver dispatch |
| 15:43:10.516 | `Start_inner` at .403, then the same queued dispatch |

`Start pressed` is a generic log label inside Start_inner, not evidence of a physical user tap. The first and third caller cannot be identified from this log. The second matches the paused-device branch of trainprogram_autostart_requested, which invokes Start(). There are no PAFERS Start notifications before these writes; logged telemetry arrives later. Notification echo is therefore not the demonstrated cause of these three events. The profile also prevents notification echo as a separate regression case.

The runtime profile gate discards pending Start, Stop, Pause, speed and inclination requests before any control dispatch or poll. It prevents these software requests from becoming physical writes on this profile. This does not claim to fix a global UI activation issue, prove the cause of previous belt motion, or validate operation with the safety key inserted.

## Regression and validation

Run `python3 tst/ToolTests/test_pafers_init.py`. CI runs it in the initial validation job. It compiles the production driver methods and bluetoothdevice::start() with a recording transport/minimal Qt surface, checks both CCCD writes, every application write, all 41 captured notifications, 185 seconds of idle ticks and three session Start requests, all pending control types, button notifications, duplicate descriptor completion, reconnect and legacy profiles. The sanitized fixture contains no device addresses, absolute timestamps or personal data.

The production runtime without the profile gate fails the Start regression even with polling independently disabled. The earlier initialization-only regression did not cover this behavior.

Native Android/iOS compilation and before/after interaction recordings remain pending. The local environment lacks Qt libraries, an Android/iOS simulator and connected hardware; transport tests do not substitute for native or hardware validation. Keep PR draft until required evidence is reviewed. No additional customer test or build distribution is part of this change.
