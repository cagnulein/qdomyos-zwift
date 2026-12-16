#!/usr/bin/env python3
"""Download public SmartRow issue logs to a temporary directory, retaining only BLE record hex."""
import argparse
import io
import pathlib
import re
import struct
import urllib.request
import zipfile

SOURCES = {
    "340-legacy.hex": ["https://github.com/cagnulein/qdomyos-zwift/files/6643559/debug-Wed_Jun_9_23_21_28_2021.log"],
    "1485-legacy.hex": ["https://github.com/cagnulein/qdomyos-zwift/files/11581091/hci_snoop20230526204923.cfa.zip"],
    "4742-v310.hex": [
        "https://github.com/user-attachments/files/29102317/debug-Thu_Jun_18_11_56_36_2026.log",
        "https://github.com/user-attachments/files/29101573/debug-Thu_Jun_18_11_24_07_2026.log",
        "https://github.com/user-attachments/files/29101631/debug-Thu_Jun_18_11_32_46_2026.log",
    ],
}
HEX = re.compile(rb'(?<!<)<<\s*["\']?([0-9a-f]{2}(?:[ \t]+[0-9a-f]{2}){16})(?![ \t]+[0-9a-f]{2}\b)', re.I)

def frames(data):
    for line in data.splitlines():
        # Restrict to SmartRow driver logs. Ignore decoded copies of the raw packet.
        if b"smartrowrower" not in line.lower():
            continue
        match = HEX.search(line)
        if not match:
            continue
        raw = bytes.fromhex(match.group(1).decode("ascii"))
        if raw[0] in b"abcdefxyz" and raw[-1] == 13:
            yield raw


def hci_frames(data):
    # Issue #1485's QZ log contains no RX records; the public HCI capture
    # contains the legacy SmartRow V201+ notifications instead.
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        info = archive.getinfo("hci_snoop20230526204923.cfa")
        if info.file_size > 32 * 1024 * 1024:
            raise ValueError("HCI capture exceeds size limit")
        capture = archive.read(info)
    if capture[:16] != b"btsnoop\x00" + struct.pack(">II", 1, 1002):
        raise ValueError("expected btsnoop HCI UART capture")
    pos = 16
    while pos < len(capture):
        if len(capture) - pos < 24:
            raise ValueError("truncated btsnoop record header")
        original, included, flags, _, _ = struct.unpack_from(">IIIIQ", capture, pos)
        pos += 24
        if included > original or included > len(capture) - pos:
            raise ValueError("truncated btsnoop record")
        pkt = capture[pos:pos + included]
        pos += included
        # Incoming HCI ACL, first/complete L2CAP fragment, ATT notification.
        if flags != 1 or len(pkt) != 29 or pkt[0] != 2:
            continue
        handle, acl_len, l2_len, cid = struct.unpack_from("<HHHH", pkt, 1)
        if (handle & 0x0fff) != 2 or ((handle >> 12) & 3) == 1:
            continue
        if acl_len != 24 or l2_len != 20 or cid != 4:
            continue
        if pkt[9] != 0x1b or pkt[10:12] != b"\x0d\x00":
            continue
        raw = pkt[12:]
        if raw[0] in b"abcdefxyz" and raw[-1] == 13:
            yield raw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for name, urls in SOURCES.items():
        records = []
        for url in urls:
            try:
                request = urllib.request.Request(url, headers={"User-Agent": "QZ-SmartRow-regression"})
                with urllib.request.urlopen(request, timeout=30) as response:
                    data = response.read(32 * 1024 * 1024 + 1)
                if len(data) > 32 * 1024 * 1024:
                    raise ValueError("attachment exceeds size limit")
                records.extend(list(hci_frames(data) if url.endswith(".cfa.zip") else frames(data)))
            except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
                print(f"{name}: attachment unavailable ({type(error).__name__})")
        if not records:
            raise SystemExit(f"{name}: no SmartRow input records recovered; replay cannot pass")
        (args.output / name).write_text("".join(raw.hex() + "\n" for raw in records), encoding="ascii")
        print(f"{name}: {len(records)} raw records recovered")

if __name__ == "__main__":
    main()
