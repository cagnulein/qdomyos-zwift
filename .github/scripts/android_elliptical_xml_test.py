"""EL540 support reproduction using the actual QZ UI and Fake Elliptical.

Exact customer workout (no personal identifiers). First interval advances on
the real scheduler; subsequent intervals use QZ's Time to Next control.
Fake Elliptical consumes requestResistance in its own update() and reports
currentResistance independently of the requested target. This is not a BLE
hardware or iOS VoiceOver test.
"""
import argparse
import json
from pathlib import Path
import re
import time

from android_ui_test import AndroidUI, adb, shell, wait_for, bounds_coordinates

LEVELS = (2, 3, 4, 3, 5, 3, 2)
NAME = "el540-resistance-regression"
XML = '<?xml version="1.0" encoding="UTF-8"?>\n<rows>\n' + "".join(
    f'    <row duration="00:05:00" resistance="{level}" />\n' for level in LEVELS
) + '</rows>\n'


def config(modern):
    catalog = json.loads((Path(__file__).resolve().parents[2] / "src/settings-catalog.json").read_text())
    values = {e["key"]: "false" for e in catalog["settings"]
              if e["key"].startswith("tile_") and e["key"].endswith("_enabled")}
    values.update(skipLocationServicesDialog="true", ui_modern=str(modern).lower(),
                  ui_modern_new_install_checked="true", ui_modern_offer_pending="false",
                  fakedevice_elliptical="true", fakedevice_treadmill="false",
                  applewatch_fakedevice="false", fakedevice_rower="false",
                  bluetooth_lastdevice_name="Fake", virtual_device_enabled="false",
                  continuous_moving="true", android_documents_folder="true",
                  miles_unit="false", ui_zoom="65", gears_current_value="0",
                  tile_resistance_enabled="true", tile_resistance_order="0",
                  tile_target_resistance_enabled="true", tile_target_resistance_order="1",
                  tile_remainingtimetrainprogramrow_enabled="true",
                  tile_remainingtimetrainprogramrow_order="2")
    return "[General]\n" + "".join(f"{key}={value}\n" for key, value in values.items())


def resistance_values(ui):
    # Both UI variants expose the real DataObject values through accessibility.
    result = {}
    for node in ui.tree().iter("node"):
        b = bounds_coordinates(node.get("bounds", ""))
        if len(b) != 4 or b[2] <= b[0] or b[3] <= b[1]:
            continue
        for key in ("text", "content-desc"):
            label = node.get(key, "")
            match = re.fullmatch(r"(Resistance|Target R\.)\s*:\s*(-?\d+)(?:\.0+)?", label.strip())
            if match:
                result[match[1]] = int(match[2])
    return result


def assert_level(ui, level, timeout=30):
    target = {"Resistance": level, "Target R.": level}
    last = {}

    def matching():
        nonlocal last
        last = resistance_values(ui)
        return last == target

    try:
        wait_for(matching, f"requested and reported resistance {level}", timeout)
    except RuntimeError as exc:
        raise RuntimeError(f"Expected {target}, last observed {last}") from exc
    return last


def run_case(apk, out, modern):
    name = "modern" if modern else "default"
    ui = AndroidUI(name, out / name, "720x1280")
    evidence = []
    try:
        ui.install(apk, 320)
        ui.configure(config(modern))
        fixture = ui.out / (NAME + ".xml")
        fixture.write_text(XML)
        shell("mkdir", "-p", "/sdcard/Documents/QZ/training")
        adb("push", fixture, "/sdcard/Documents/QZ/training/" + fixture.name)
        ui.launch()
        wait_for(lambda: {"Resistance", "Target R."} <= resistance_values(ui).keys(),
                 "fake elliptical resistance tiles", 60)
        # Test manual resistance before the program, then let the XML override it.
        initial = resistance_values(ui)["Resistance"]
        ui.tap(lambda t: t == "Increase Resistance", "manual resistance increase")
        wait_for(lambda: resistance_values(ui).get("Resistance", initial) > initial,
                 "manual resistance applied by fake elliptical", 30)
        ui.shot("manual")
        ui.tap(lambda t: t in ("Main menu", "◄"), "main menu")
        ui.tap(lambda t: t == "Open Train Program", "open training program")
        ui.tap(lambda t: t in (NAME, NAME + ".xml"), "exact XML fixture")
        ui.tap(lambda t: t == "Start Workout", "start XML workout")
        for index, level in enumerate(LEVELS):
            if index >= 2:
                ui.tap(lambda t: t == "Increase Time to Next", "advance current row")
            # The first transition must be scheduler-driven, not a manual skip.
            observed = assert_level(ui, level, 345 if index == 1 else 40)
            evidence.append({"row": index + 1, "expected": level, "observed": observed,
                             "transition": "automatic" if index < 2 else "skip"})
            ui.shot(f"row-{index + 1}")
        return evidence
    finally:
        (ui.out / "observations.json").write_text(json.dumps(evidence, indent=2))
        (ui.out / "logcat.txt").write_bytes(adb("logcat", "-d", check=False, timeout=60))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apk", required=True, type=Path)
    parser.add_argument("--out", default=Path("elliptical-xml-evidence"), type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    results = {}
    for modern in (False, True):
        name = "modern" if modern else "default"
        try:
            results[name] = {"rows": run_case(args.apk, args.out, modern), "passed": True}
        except Exception as exc:
            results[name] = {"passed": False, "error": str(exc)}
    (args.out / "results.json").write_text(json.dumps(results, indent=2))
    print(json.dumps(results, indent=2))
    if not all(r["passed"] for r in results.values()):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
