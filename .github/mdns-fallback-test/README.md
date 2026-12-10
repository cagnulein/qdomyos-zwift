# Android mDNS multihomed fault-injection regression (#5830)

This is a **Linux Qt 5 model of the Android-specific native socket path**, not an Android device test. The actual qmdnsengine server sources from pinned Git revisions are compiled with their Android conditionals enabled under a test-only macro; only the Java Wi-Fi address lookup and Qt's interface enumeration are substituted. The real Linux kernel, Qt sockets, multicast memberships, two veth links and independent UDP peer are used. No production source or release build is modified.

The two network namespaces represent QZ and its independent peer. Both a Wi-Fi-like and a cellular-like link are reachable; the server's default multicast route deliberately uses the latter. The faulty Qt enumeration hides the Wi-Fi-like interface but the Java address stub still returns its IPv4. Actual source addresses are checked, not just return values or logs.

- Normal enumeration: both links transmit and the Wi-Fi peer's query is received.
- Hidden Wi-Fi: historical master must fail Wi-Fi TX and RX while sending on cellular; exact #5830 must transmit and receive on Wi-Fi as well.
- Injected IP_MULTICAST_IF selection error: no first Wi-Fi datagram; normal cellular send survives and a subsequent native send succeeds.
- Injected option restoration error: socket must be marked blocked, automatically recover before the next send, and deliver a subsequent Wi-Fi datagram.

The historic negative and positive revisions are pinned so future merges cannot silently turn the negative control into a positive one. The current checkout is also tested once the fallback is present. If the underlying infrastructure or negative control fails, the workflow fails; it is not silently treated as a successful reproduction.

## Remaining work

The existing two-Android-emulator LAN suite remains essential for QZWS/DirCon DNS-SD and real application TCP traffic. This harness does not execute Android JNI, Bionic, Android routing policy, actual cellular hardware, Ethernet-only vendor consoles, overlapping-subnet A-record logic, or a changing Wi-Fi address. It deliberately models the missing Qt interface and a successful wrong-interface send; it does not prove that the Samsung failure is reproduced verbatim. Validate #5830 on the Galaxy A15 with Wi-Fi and mobile data simultaneously enabled; add Android multi-network preflight and A-record coverage separately.

## Android exploratory dual-network job

The separate `android-mdns-multinet-test` job is initially gated to this PR branch, leaving the known-good baseline unchanged. The server emulator requests a cellular Network without binding QZ to it; native Android ConnectivityManager must report distinct Wi-Fi and cellular interfaces with IPv4 addresses. An independent native DNS-SD/TCP control runs while the request is held, followed by QZ startup and QZWS/DirCon checks. The network monitor must not observe loss of either transport. An unavailable cellular interface or failed preflight is an explicit infrastructure failure, not a pass. This does not force the original Qt enumeration defect, and NSD may cache answers; the Linux negative/positive control addresses the deterministic socket path separately.
