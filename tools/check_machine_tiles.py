#!/usr/bin/env python3
"""Check the tiles of src/MachineTypes.js against homeform::fillTiles().

The page of the tiles shows the ones for one kind of machine (MachineFilter.qml). The home page lays out the tiles in a
branch of its own for every kind of device, so a tile is for a kind when the branch of that kind reads its switch.
MachineTypes.js has to list every tile that some of the four kinds lack, with the kinds that have it, and nothing else.
A switch that no branch reads by its key (it belongs to another tile) is shown for every kind and is not listed.

Usage: python3 tools/check_machine_tiles.py   (from the repository root)
"""
import sys

KINDS = {"BIKE": "bike", "TREADMILL": "treadmill", "ROWING": "rower", "ELLIPTICAL": "elliptical"}
ORDER = ["bike", "treadmill", "rower", "elliptical"]
BRANCH = "bluetoothManager->device()->deviceType() == "
KEY = "QZSettings::tile_"


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read().splitlines()


def branch_keys(lines):
    """{switch of a tile: kinds} by the branches of fillTiles(), and the kinds found"""
    keys, kinds = {}, []
    inside, kind = False, None
    for line in lines:
        if line.startswith("bool homeform::fillTiles("):
            inside = True
        elif inside and line.startswith("}"):
            break
        if not inside:
            continue
        if "if (" in line and BRANCH in line:
            kind = KINDS.get(line.split(BRANCH, 1)[1].split(")")[0].strip())
            if kind:
                kinds.append(kind)
        for part in line.split(KEY)[1:]:
            key = "tile_" + part.split(",")[0].split(")")[0]
            if kind and key.endswith("_enabled"):
                keys.setdefault(key, set()).add(kind)
    return keys, kinds


def listed_keys(lines):
    keys = {}
    inside = False
    for line in lines:
        if line.startswith("var tiles = {"):
            inside = True
        elif inside and line.startswith("}"):
            break
        elif inside and ":" in line:
            key, kinds = line.split(":", 1)
            keys[key.strip()] = kinds.strip().rstrip(",").strip('"').split(" ")
    return keys


def main():
    keys, kinds = branch_keys(read("src/homeform.cpp"))
    if sorted(kinds) != sorted(ORDER):
        print("src/homeform.cpp: the branches of fillTiles() are not the four kinds: %s" % kinds)
        return 1
    listed = listed_keys(read("src/MachineTypes.js"))
    errors = []
    for key in sorted(set(keys) | set(listed)):
        want = [k for k in ORDER if k in keys.get(key, set())]
        have = listed.get(key)
        if key not in keys:
            errors.append("%s: no branch of fillTiles() has this tile" % key)
        elif len(want) == len(ORDER):
            if have is not None:
                errors.append("%s: every kind has this tile, leave it out of the list" % key)
        elif have is None:
            errors.append('%s: add it to the list: "%s"' % (key, " ".join(want)))
        elif sorted(have) != sorted(want):
            errors.append('%s: "%s", fillTiles() has it for "%s"' % (key, " ".join(have), " ".join(want)))
    for e in errors:
        print("src/MachineTypes.js: " + e)
    print("%d tiles, %d listed, %d errors" % (len(keys), len(listed), len(errors)))
    return 1 if errors or not keys else 0


if __name__ == "__main__":
    sys.exit(main())
