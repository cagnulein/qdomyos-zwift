# Android LAN regression tests

Related: #5830 (Android multicast fallback) and #5806 (advertised IP selection).
This PR adds test infrastructure only; no QZ production networking changes.

The existing Android build supplies the actual trial APK. The new job uses Android Emulator 36.5+ shared virtual Wi-Fi ([Google documentation](https://developer.android.com/studio/run/emulator-networking-interconnect)), with two independent emulators (API 31 and API 36 matrix). One runs QZ with a fake treadmill. The other runs a small instrumentation APK that uses Android's native NSD rather than QZ's implementation.

The job checks:
- DNS-SD discovery and resolution of QZWS and Wahoo TREAD; advertised IPv4 must equal the server Wi-Fi IP.
- TXT records and SRV port usability, WebSocket upgrade and JSON, DirCon DISCOVER_SERVICES / FTMS response.
- Same-device direct IPv4 loopback TCP protocol access using the resolved ports.
- Repeat discovery and connections after Wi-Fi is disabled/re-enabled while QZ stays running.
- Distinct Wi-Fi IPs; logcat, network addresses, ICMP diagnostic and probe results uploaded on failure.

There is no adb port forwarding. A missing service or failed protocol check is a failure, not a skip. The existing single-device emulator tests and DirCon C++ loopback tests remain unchanged.

## Before evaluating #5830

1. Establish a baseline with this test-only branch against master. Investigate infrastructure failures and any existing product failures separately.
2. Run the same tests with #5830 applied to an aligned master; compare results without weakening assertions.
3. Keep the tests as ongoing CI regression coverage.

## Limits

This first version tests IPv4 DNS-SD and actual service connectivity. It does not independently prove IPv6 multicast discovery, multicast loopback discovery, all DirCon telemetry notifications, or that specific native setsockopt failures/recovery branches executed. Wi-Fi reconnect can reuse an IP and Android NSD may cache answers. Ethernet-only, overlapping subnets, cellular/VPN routing, legacy console hardware and deterministic failure injection require additional targeted tests. Android 6/7 physical hardware remains necessary for vendor-specific networking validation. The new job must first be validated in GitHub CI; it has not yet been executed locally.
