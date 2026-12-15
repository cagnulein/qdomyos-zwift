#!/usr/bin/env python3
"""Exercise all ten preset buttons on the actual Android app, on a fake treadmill only."""
import argparse
import json
from pathlib import Path
import re
import time
from android_ui_test import AndroidUI, PKG, adb, shell, wait_for, require_emulator

def label(n):
    return f"Preset-{n:02d}"

def speed(n):
    return 1.0 + n / 2.0

def config(modern):
    catalog = json.loads(Path("src/settings-catalog.json").read_text())
    values = {e["key"]: "false" for e in catalog["settings"]
              if e["key"].startswith("tile_") and e["key"].endswith("_enabled")}
    values.update(skipLocationServicesDialog="true", ui_modern=str(modern).lower(),
                  ui_modern_new_install_checked="true", ui_modern_offer_pending="false",
                  fakedevice_treadmill="true", applewatch_fakedevice="false",
                  bluetooth_lastdevice_name="Fake", virtual_device_enabled="false",
                  miles_unit="false", tile_speed_enabled="true", tile_speed_order="0",
                  ui_zoom="65", treadmill_speed_max="10", treadmill_speed_min="0",
                  speed_gain="1", speed_offset="0")
    for n in range(1, 11):
        values.update({f"tile_preset_speed_{n}_enabled": "true",
                       f"tile_preset_speed_{n}_order": str(n),
                       f"tile_preset_speed_{n}_label": label(n),
                       f"tile_preset_speed_{n}_value": str(speed(n))})
    return "[General]\n" + "".join(f"{key}={value}\n" for key, value in values.items())

def displayed_speed(ui, expected):
    for node in ui.tree().iter("node"):
        for key in ("text", "content-desc"):
            value = node.get(key, "")
            if re.search(r"^Speed\s*\(km/h\)\s*:\s*" + re.escape(f"{expected:.1f}") + r"(?:\s|$)", value):
                return True
    return False

def run(apk, out, modern):
    name = "modern" if modern else "classic"
    ui = AndroidUI(name, out, "1080x1920")
    results = []
    try:
        ui.install(apk, 240)
        ui.configure(config(modern))
        ui.launch()
        wait_for(lambda: ui.node_point(lambda t: t == label(1)), "preset 1")
        for n in range(1, 11):
            wait_for(lambda n=n: ui.node_point(lambda t: t == label(n)), label(n), 15)
        ui.shot("all-ten")
        point = ui.node_point(lambda t: t == "Start")
        if point:
            shell("input", "tap", *point)
            time.sleep(2)
        for n in range(1, 11):
            ui.tap(lambda t, n=n: t == label(n), label(n))
            wait_for(lambda n=n: displayed_speed(ui, speed(n)), f"actual speed {speed(n):.1f}", 20)
            results.append({"preset": n, "speed": speed(n)})
            if n in (1, 5, 10):
                ui.shot(f"speed-{n:02d}")
        ui.tap(lambda t: t == label(1), "preset 1 after preset 10")
        wait_for(lambda: displayed_speed(ui, speed(1)), "actual speed of preset 1", 20)
        ui.shot("returned-to-01")
    finally:
        (out / f"{name}-results.json").write_text(json.dumps(results, indent=2))
        (out / f"{name}-logcat.txt").write_bytes(adb("logcat", "-d", check=False, timeout=60))
        try:
            ui.shot("last")
        except Exception:
            pass
        shell("am", "force-stop", PKG, check=False)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    require_emulator()
    errors = []
    for modern in (False, True):
        try:
            run(args.apk, args.out, modern)
        except Exception as exc:
            errors.append(f"{'modern' if modern else 'classic'}: {exc}")
    if errors:
        raise RuntimeError("\n".join(errors))

if __name__ == "__main__":
    main()
