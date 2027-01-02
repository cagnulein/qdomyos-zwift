# USB and serial device diagnostics

## A USB-connected ergometer shows no metrics in QZ on Android

### Provide first

- Exact ergometer model and how it connects: a USB cable through an Android OTG adapter, an internal serial port, or Bluetooth. State the phone/tablet model and Android version.
- Whether Android detects the USB peripheral and asks to grant QZ access. Report the USB connection mode shown by Android (for example, charging only versus a data-capable connection), with a screenshot if possible.
- The current QZ build and the selected device-specific USB/serial settings. For a Kettler USB bike, include the **Baudrate** under **Settings > Bike Options > Kettler USB Bike Options**.
- State whether speed, cadence, or watts change in QZ while using the machine **before** opening Zwift or another training app.

### If still unclear

- Confirm the cable and OTG adapter support data transfer, and report whether the Android USB permission prompt appears. Check the Android USB connection/default-USB configuration where available; do not assume that a physically connected cable provides a data path.
- For Kettler USB, record the baud rate used in each test. QZ defaults to 9600; another confirmed setup required 57600. Test only plausible device-specific rates, restarting QZ between tests, and record which rate produces changing metrics.
- Provide a QZ debug log from a fresh USB connection attempt, including startup and a short period of pedaling. If the OS never enumerates the USB device, report that separately rather than sending only a downstream Zwift pairing log.
- Once metrics work in QZ, test the virtual trainer connection in the receiving app as a separate step.

### Why it matters

- USB enumeration/permission, serial framing/baud rate, QZ metric decoding, and virtual Bluetooth advertising are separate failure points. A charging-only USB connection cannot be fixed by changing a Zwift pairing role.
- The Kettler USB driver uses Android USB serial access and a configurable baud rate. Identifying the actual transport and setting is more useful than a Bluetooth scan for a wired machine.
- A confirmed USB ergometer case recovered only after establishing a data-capable Android USB connection and selecting the correct serial baud rate. See the [device-compatibility FAQ](../faq/device-compatibility.md#my-older-kettler-usb-ergometer-shows-no-data-through-qz-on-android-what-should-i-check) for the resolved setup, not as a substitute for these intake checks.

## Windows QZ closes during startup or cannot open the ergometer serial port

### Provide first

- Windows version, exact QZ build, ergometer model, configured serial port and baud rate. State whether QZ opens with the USB cable disconnected and whether Windows Bluetooth is enabled.
- In Device Manager, note which Ports (COM & LPT) entry disappears and reappears when the stationary machine's USB cable is disconnected and reconnected; use that port, not a guessed COM number.

### If still unclear

- If QZ cannot start even with USB disconnected, retain its startup log and compare the Bluetooth adapter state first. If it starts with Bluetooth enabled, leave Bluetooth enabled for subsequent serial tests.
- With QZ and other applications that might own the serial port closed, check whether a normal-user serial diagnostic can open and immediately close the confirmed port at its configured baud rate without sending any commands to the machine. Record the exact error or success. Then compare QZ's startup, port-open result, and first response in a matching debug log. Do not change port and baud rate simultaneously.

### Why it matters

- A reviewed Kettler Racer 9 investigation restored QZ startup by enabling Windows Bluetooth. The USB-to-UART entry was confirmed by disconnect/reconnect, and a separate serial-open test succeeded although QZ had reported failure. That isolates the QZ serial-open path for investigation; it is not proof that the device protocol responds. A more instrumented test build was prepared but not yet confirmed.

## Daum Premium TCP settings are saved, but QZ never attempts a connection on iOS

### Provide first

- Exact Daum model, host platform and installed QZ build. Confirm whether the intended path is the Daum network/TCP interface or a physical serial port. Record the endpoint format and whether it persists after reopening QZ; share actual network addresses only privately if needed.
- Confirm that the ergometer is reachable on the same permitted local network and that QZ has local-network permission on iOS. Check whether the QZ startup log attempts to create the Daum driver and open a TCP connection at all, rather than looking only for a BLE advertisement.

### If still unclear

- Compare startup with the intended TCP configuration on a build that supports it. Record driver creation, connection attempt, response and live metrics separately. If a connection succeeds, compare a brief disconnect/reconnect and a small comfortable target change before adding a receiving app.
- A saved endpoint with no driver initialization warrants checking the platform/build gate first; a TCP attempt without a response warrants checking network reachability and the configured endpoint. Do not substitute serial settings on iOS or assume a saved endpoint proves a successful socket connection.

### Why it matters

- Support's code review identified iOS platform gating that excluded Daum driver creation even when a TCP endpoint could be saved. [PR #6508](https://github.com/cagnulein/qdomyos-zwift/pull/6508) proposes enabling only the iOS TCP path while retaining the serial limitation. In an A/B/A comparison on a Daum Premium 8i with identical settings/network, the dedicated TestFlight build discovered the ergometer and showed watts, cadence and time matching the console; a newer main-branch build stayed searching; reinstalling the candidate immediately restored readings. Support confirmed the newer build did not yet contain the TCP correction at the time of the test. Verify branch/commit inclusion rather than assuming a higher build number contains a candidate fix. This confirms connection and telemetry on the tested build, not serial support, remote control or ROUVY pairing.
