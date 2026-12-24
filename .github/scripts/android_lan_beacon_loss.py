#!/usr/bin/env python3
"""Identify a virtual Wi-Fi outage within one marked LAN probe, never older boot noise."""
import sys
from pathlib import Path


def has_beacon_outage(lines, marker):
    marked = False
    beacon = False
    disconnected = False
    for line in lines:
        if marker in line:
            marked = True
            beacon = disconnected = False
        elif marked:
            if "wlan0: CTRL-EVENT-BEACON-LOSS" in line:
                beacon = True
            elif beacon and "wlan0: CTRL-EVENT-DISCONNECTED" in line:
                disconnected = "reason=4 locally_generated=1" in line
            elif disconnected and "Netd" in line and "Destroyed " in line and " sockets on " in line:
                return True
    return False


if __name__ == "__main__":
    marker, *paths = sys.argv[1:]
    for path in paths:
        if has_beacon_outage(Path(path).read_text().splitlines(), marker):
            print("INFRASTRUCTURE_BEACON_LOSS_CONFIRMED: " + path)
            break
    else:
        sys.exit(1)
