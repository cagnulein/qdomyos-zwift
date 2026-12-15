#!/usr/bin/env python3
"""Download public SmartRow issue logs to a temporary directory, retaining only BLE record hex."""
import argparse
import pathlib
import re
import urllib.request

SOURCES = {
    "340-legacy.hex": ["https://github.com/cagnulein/qdomyos-zwift/files/6643559/debug-Wed_Jun_9_23_21_28_2021.log"],
    "1485-legacy.hex": ["https://github.com/cagnulein/qdomyos-zwift/files/11581102/debug-Fr__Mai_26_22_11_14_2023.log"],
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
                records.extend(frames(data))
            except (OSError, ValueError) as error:
                print(f"{name}: attachment unavailable ({type(error).__name__})")
        if not records:
            raise SystemExit(f"{name}: no SmartRow input records recovered; replay cannot pass")
        (args.output / name).write_text("".join(raw.hex() + "\n" for raw in records), encoding="ascii")
        print(f"{name}: {len(records)} raw records recovered")

if __name__ == "__main__":
    main()
