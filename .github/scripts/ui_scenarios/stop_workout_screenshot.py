"""Real native regression: capture the actual QZ workout-email dashboard JPEG."""
import json
from pathlib import Path
import subprocess
import time
from android_ui_test import adb, bounds_coordinates, shell, wait_for

QZ_DIR = "/sdcard/Documents/QZ"

def cases(fixtures):
    yield "modern-confirm", (True, True)
    yield "classic-confirm", (False, True)
    yield "modern-no-confirm", (True, False)

def prepare(ui, case):
    modern, confirm = case
    ui.configure("[General]\n"
                 "fakedevice_treadmill=true\nbluetooth_lastdevice_name=Fake\n"
                 "skipLocationServicesDialog=true\nui_modern_new_install_checked=true\n"
                 f"ui_modern={str(modern).lower()}\n"
                 f"confirm_stop_workout={str(confirm).lower()}\n"
                 "app_language=en\npause_on_start=true\ncontinuous_moving=true\n"
                 "top_bar_enabled=true\nrpe_feel_popup_enabled=false\n"
                 "android_documents_folder=true\nlog_debug=true\n"
                 "user_email=\ntemplate_inner_QZWS_port=6666\n")

def dashboard_jpegs():
    # QZ uses QDateTime::toString(): Tue Oct 14 10_23_45 2026.jpg.
    # Exclude chart-specific files and UUID _mail copies, not just by mtime.
    names = shell("ls", "-1", QZ_DIR, check=False).splitlines()
    result = set()
    for name in names:
        parts = name.removesuffix(".jpg").split()
        if (name.endswith(".jpg") and len(parts) == 5
                and len(parts[-1]) == 4 and parts[-1].isdigit()
                and len(parts[-2].split("_")) == 3):
            result.add(name)
    return result

def log():
    return adb("logcat", "-d", check=False, timeout=30).decode(errors="replace")

def dialog_action(ui, labels):
    # The dashboard Stop button can also be present in older accessibility
    # trees; select the centered dialog action, never the toolbar button.
    height = int(ui.size.split("x")[1])
    for node in ui.tree().iter("node"):
        if not any(node.get(key, "") in labels for key in ("text", "content-desc")):
            continue
        coords = bounds_coordinates(node.get("bounds", ""))
        if len(coords) != 4 or coords[2] <= coords[0] or coords[3] <= coords[1]:
            continue
        x, y = (coords[0]+coords[2])//2, (coords[1]+coords[3])//2
        if height * 0.25 < y < height * 0.80:
            return x, y
    return None

def click_dialog(ui, labels):
    x, y = wait_for(lambda: dialog_action(ui, labels), "dialog action " + str(labels), 20)
    shell("input", "tap", x, y)
    time.sleep(1)

def run(ui, case):
    modern, confirm = case
    ui.tap(lambda t: t == "Start", "start fake treadmill", 30)
    wait_for(lambda: ui.node_point(lambda t: t == "Pause"), "workout running", 20)
    time.sleep(3)
    ui.shot("running")
    initial = dashboard_jpegs()
    assert not initial, initial
    stop_count = log().count("Stop pressed - paused")
    if confirm:
        ui.tap(lambda t: t == "Stop", "stop toolbar")
        wait_for(lambda: ui.node_point(lambda t: t == "Stop Workout"), "confirmation title", 20)
        ui.shot("cancel-dialog")
        click_dialog(ui, ("Cancel", "No", "NO"))
        wait_for(lambda: not ui.node_point(lambda t: t == "Stop Workout"), "confirmation dismissed", 20)
        assert ui.node_point(lambda t: t == "Pause"), "Cancel must keep workout running"
        assert dashboard_jpegs() == initial, "Cancel captured a workout image"
        assert log().count("Stop pressed - paused") == stop_count, "Cancel stopped workout"
        ui.shot("dashboard")
        ui.tap(lambda t: t == "Stop", "stop toolbar")
        wait_for(lambda: ui.node_point(lambda t: t == "Stop Workout"), "confirmation title", 20)
        ui.shot("confirm-dialog")
        assert dashboard_jpegs() == initial, "unconfirmed stop captured a workout image"
        click_dialog(ui, ("Stop", "Yes", "YES"))
    else:
        ui.shot("dashboard")
        ui.tap(lambda t: t == "Stop", "stop toolbar")
    files = wait_for(lambda: dashboard_jpegs() - initial, "actual saved dashboard JPEG", 30)
    assert len(files) == 1, files
    path = ui.out / f"{ui.variant}-workout-email.jpg"
    adb("pull", QZ_DIR + "/" + next(iter(files)), path)
    assert path.read_bytes().startswith(b"\xff\xd8"), "QZ did not write a JPEG"
    wait_for(lambda: "chartjs/chart.htm" in log(), "real workout summary opened", 30)
    assert log().count("Stop pressed - paused") == stop_count + 1, "expected exactly one Stop"
    assert dashboard_jpegs() - initial == files, "duplicate dashboard captures"
    ui.shot("summary")

def central_pixels(path):
    # Match the saved QQuickWindow JPEG directly against actual native
    # reference screenshots; the center avoids the system bars and timer.
    # Downsampling makes this robust to JPEG encoding and small metric changes.
    result = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(path),
        "-vf", "crop=iw*0.68:ih*0.36,scale=64:64,format=rgb24",
        "-frames:v", "1", "-f", "rawvideo", "-"
    ], timeout=20)
    assert len(result) == 64 * 64 * 3, path
    return result

def distance(a, b):
    return sum(abs(x-y) for x, y in zip(a, b)) / len(a)

def compare(root):
    # On modern master the modal is part of the window being grabbed.
    # The patch must remove it from the real exported JPEG, not just from
    # the screen a second later. Classic native dialogs are not part of
    # QQuickWindow's grab, but must still stop and save once.
    report = {}
    for case in ("modern-confirm", "classic-confirm", "modern-no-confirm"):
        folder = root / case
        for variant in ("before", "after"):
            image = central_pixels(folder / f"{variant}-workout-email.jpg")
            home = central_pixels(folder / f"{variant}-dashboard.png")
            data = {"dashboard_distance": distance(image, home)}
            if case in ("modern-confirm", "classic-confirm"):
                modal = central_pixels(folder / f"{variant}-confirm-dialog.png")
                data["dialog_distance"] = distance(image, modal)
            report[f"{case}/{variant}"] = data
    (root / "workout-jpeg-comparison.json").write_text(json.dumps(report, indent=2))
    before = report["modern-confirm/before"]
    after = report["modern-confirm/after"]
    assert before["dialog_distance"] < before["dashboard_distance"], (
        "Baseline did not reproduce a dialog in the actual JPEG", before)
    assert after["dashboard_distance"] < after["dialog_distance"], (
        "Candidate JPEG still resembles the confirmation more than the dashboard", after)
