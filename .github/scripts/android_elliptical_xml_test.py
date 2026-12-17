"""EL540 support reproduction using the actual QZ UI and Fake Elliptical.

Exact customer workout (no personal identifiers). First interval advances on
the real scheduler; subsequent intervals use QZ's Time to Next control.
Fake Elliptical consumes requestResistance in its own update() and reports
currentResistance independently of the requested target. This is not a BLE
hardware or iOS VoiceOver test.
"""
import argparse
import hashlib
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
                  continuous_moving="true", android_documents_folder="true", log_debug="true",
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


TRAINING_DIR = "/sdcard/Documents/QZ/training"
DEBUG_GLOB = "/sdcard/Documents/QZ/debug-*.log"


def qz_log():
    return shell("cat " + DEBUG_GLOB, check=False, timeout=60)


def place_fixture(ui):
    # QZ initializes/restores its training folder at startup. Seed the XML
    # only after the actual dashboard has loaded, then verify its bytes.
    fixture = ui.out / (NAME + ".xml")
    fixture.write_text(XML)
    remote = TRAINING_DIR + "/" + fixture.name
    shell("mkdir", "-p", TRAINING_DIR)
    adb("push", fixture, remote)
    expected = hashlib.sha256(fixture.read_bytes()).hexdigest()
    assert shell("sha256sum", remote).split()[0] == expected, remote
    matches = shell("find", TRAINING_DIR, "-type", "f", "-iname", "*" + NAME + "*").splitlines()
    assert matches == [remote], matches


def open_fixture(ui, modern):
    ui.tap(lambda t: t in ("Main menu", "◄"), "main menu")
    ui.tap(lambda t: t == "Open Train Program", "open training program")
    ui.tap(lambda t: t == "Search (recursive)...", "recursive workout search")
    shell("input", "text", NAME)
    # Do not send Back if the keyboard is already hidden: Back would leave
    # the training page. Search is triggered by displayTextChanged.
    time.sleep(2)
    ime = shell("dumpsys", "input_method")
    if re.search(r"(?:mInputShown|mIsInputViewShown)=true", ime):
        shell("input", "keyevent", "KEYCODE_BACK")
    # Prove QZ (not just adb) sees the single exact fixture before clicking.
    def search_completed():
        log = qz_log()
        start = log.rfind("with pattern: \"" + NAME + "\"")
        if start < 0:
            return False
        return bool(re.search(r"FileSearcher: Search completed, found 1 files\\b", log[start:]))
    wait_for(search_completed, "QZ recursive search finds one exact fixture", 30)
    ui.shot("filtered-list")

    def result_point():
        nodes = list(ui.tree().iter("node"))
        for n in nodes:
            labels = (n.get("text", ""), n.get("content-desc", ""))
            b = bounds_coordinates(n.get("bounds", ""))
            if len(b) == 4 and b[2] > b[0] and b[3] > b[1] and any(
                label == NAME or label == NAME + ".xml" or label.startswith(NAME + ", ")
                for label in labels
            ):
                return ((b[0]+b[2])//2, (b[1]+b[3])//2)
        if modern:
            return None
        # The first CI artifact shows Classic's ItemDelegate has an empty
        # accessible name, even though its actual row is clickable. A
        # coordinate fallback is safe only after the unique QZ search above.
        # Require exactly one full-width, unlabeled, clickable result row
        # between the search field and the footer; never tap an arbitrary row.
        fields = [bounds_coordinates(n.get("bounds", "")) for n in nodes
                  if n.get("class") == "android.widget.EditText"]
        footers = [bounds_coordinates(n.get("bounds", "")) for n in nodes
                   if "Other folders" in (n.get("text"), n.get("content-desc"))]
        if len(fields) != 1 or len(footers) != 1 or len(fields[0]) != 4 or len(footers[0]) != 4:
            return None
        width = int(ui.size.split("x")[0])
        candidates = []
        for n in nodes:
            b = bounds_coordinates(n.get("bounds", ""))
            if (len(b) == 4 and n.get("clickable") == "true"
                    and not n.get("text") and not n.get("content-desc")
                    and b[2]-b[0] >= width*.8
                    and fields[0][3] <= b[1] < b[3] <= footers[0][1]):
                candidates.append(((b[0]+b[2])//2, (b[1]+b[3])//2))
        return candidates[0] if len(candidates) == 1 else None

    point = wait_for(result_point, "unique filtered XML result", 30)
    shell("input", "tap", *point)
    ui.tap(lambda t: t == "Start Workout", "start XML workout")
    wait_for(lambda: any("trainprogram_open_clicked" in line and NAME + ".xml" in line
                         for line in qz_log().splitlines()),
             "QZ loads the exact XML fixture", 30)


def run_case(apk, out, modern):
    name = "modern" if modern else "default"
    ui = AndroidUI(name, out / name, "720x1280")
    evidence = []
    try:
        ui.install(apk, 320)
        ui.configure(config(modern))
        ui.launch()
        wait_for(lambda: {"Resistance", "Target R."} <= resistance_values(ui).keys(),
                 "fake elliptical resistance tiles", 60)
        place_fixture(ui)
        # Test manual resistance before the program, then let the XML override it.
        initial = resistance_values(ui)["Resistance"]
        ui.tap(lambda t: t == "Increase Resistance", "manual resistance increase")
        wait_for(lambda: resistance_values(ui).get("Resistance", initial) > initial,
                 "manual resistance applied by fake elliptical", 30)
        # Ensure the first XML level cannot pass just because it was
        # already selected manually before loading the workout.
        if resistance_values(ui).get("Resistance") == LEVELS[0]:
            ui.tap(lambda t: t == "Increase Resistance", "set distinct manual resistance")
            wait_for(lambda: resistance_values(ui).get("Resistance", LEVELS[0]) > LEVELS[0],
                     "manual resistance differs from first XML level", 30)
        ui.shot("manual")
        open_fixture(ui, modern)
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
        (ui.out / "qz-debug.log").write_text(qz_log())
        try:
            ui.shot("final-state")
        except Exception as exc:
            print("Could not capture final screenshot:", exc)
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
