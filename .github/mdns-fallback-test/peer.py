"""Observe actual multicast egress on two isolated links; send a valid mDNS query."""
import socket
import struct
import time
import sys

wifi = "192.0.2.2"
cell = "198.51.100.2"
group = "224.0.0.251"

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as receiver, \
     socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
    receiver.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    receiver.bind(("", 15353))
    for address in (wifi, cell):
        receiver.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                            socket.inet_aton(group) + socket.inet_aton(address))
    sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(cell if len(sys.argv) > 1 and sys.argv[1] == "ethernet-only" else wifi))
    receiver.settimeout(0.15)
    # DNS header, one PTR question for _qzws._tcp.local.
    query = struct.pack("!6H", 0, 0, 1, 0, 0, 0) + b"\x05_qzws\x04_tcp\x05local\x00" + struct.pack("!2H", 12, 1)
    print("READY", flush=True)
    deadline = time.monotonic() + 6.5
    while time.monotonic() < deadline:
        sender.sendto(query, (group, 5353))
        try:
            payload, (address, port) = receiver.recvfrom(1024)
            if payload in (b"qz-first", b"qz-second"):
                print(payload.decode(), address, flush=True)
        except socket.timeout:
            pass
