# Daum Premium 8i TCP/IP (experimental)

The Classic USB/RS232 implementation is unchanged. The existing Daum port setting selects the Premium ASCII protocol only when it starts with `tcp://`.

## Android test setup

1. Connect the Premium 8i and Android phone to the same local network.
2. On the cockpit, open Einstellungen > Gerätedaten > Netzwerk and note the IP address. Under Fernsteuerung, enable remote control, leave local controls unlocked, select automatic remote control and the standard protocol. Do not change service-menu settings.
3. In QZ, open Settings > Bike Options > Daum Bike Options > Serial Port and enter `tcp://192.168.1.20` (replace the example IP with the bike's IP). The default TCP port is 51955; an explicit port is also accepted.
4. Save, restart QZ and start pedalling in a normal training session. Check cadence, speed, watts, heart rate and distance before connecting a training app. If these do not work, send the QZ debug log.
5. Only after telemetry is validated, test small target-power changes while pedalling, with the cockpit controls accessible. Stop if the response is unexpected. Disconnect and reconnect, and confirm no pending transport command is replayed.

## Protocol notes

- Premium uses ASCII SOH/ETB frames with a two-digit decimal checksum and ACK/NAK, not Classic binary frames.
- Validate Y00 (bike) and V00 before polling X70. If extended telemetry fails, use X00/S21/S23 for the remainder of that connection.
- S20 enables load control on the first requested power write; S23 carries the target watts. The initial implementation limits writes to 25–600 W.
- Reconnect on failed transactions. Telemetry validity, socket lifetime and power requests are isolated from the Classic driver.
- This is an experimental implementation: not yet tested on real hardware. No EPP upload, automatic LAN discovery, dedicated Premium UI field or remote start/stop in this first version. Firmware behavior and the remote-control timeout (F00) still need validation before production use.

## References

- Daum SP-KOMM-PM1 protocol: https://manualzz.com/doc/1228127/daum-electronic-bike--lyps--run-family-user-manual
- Existing implementations: https://github.com/incyclist/devices and https://github.com/sta-hems/daumUSB2BLE
- Cockpit setup: https://ergo.ub-online.de/index.php/en/konfiguration/verbindung-ergometer-app/konfiguration-daum-8-8i

## Regression checklist

- Classic USB setting `usb`, COM aliases and serial paths must continue to instantiate DaumUSB.
- Verify V00 frame is hex 01 56 30 30 37 39 17; split ACK/frame, coalesced frames, invalid checksum, NAK, disconnect and timeout.
- Verify X70 field units (m/s to km/h, meters to km in bike), legacy fallback and unavailable gear handling.
- Verify reconnect, no unsolicited power changes, power bounds and no Classic driver regressions.
