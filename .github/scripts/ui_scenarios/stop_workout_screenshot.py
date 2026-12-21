"""Real native regression: capture the actual QZ workout-email dashboard JPEG."""
import csv
import json
import subprocess
import time
from android_ui_test import adb, shell, wait_for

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

def screen():
    data = adb("exec-out", "screencap", "-p")
    assert data.startswith(b"\x89PNG"), "No native screen available"
    return data

def ocr_words(png, box, psm=11):
    # The Android API 36 Qt SurfaceView can expose no accessibility nodes
    # even with the dashboard fully rendered. Read actual native pixels in
    # restricted regions instead, and retain the same functional assertions.
    x, y, w, h = box
    cropped = subprocess.check_output([
        "ffmpeg", "-v", "error", "-f", "image2pipe", "-i", "pipe:0",
        "-vf", f"crop={w}:{h}:{x}:{y},scale=iw*3:ih*3",
        "-frames:v", "1", "-f", "image2pipe", "-vcodec", "png", "-"
    ], input=png, timeout=15)
    result = subprocess.run(
        ["tesseract", "stdin", "stdout", "--psm", str(psm), "tsv"],
        input=cropped, capture_output=True, check=True, timeout=15)
    words = []
    for row in csv.DictReader(result.stdout.decode().splitlines(), delimiter="\t"):
        if row.get("level") != "5" or not row.get("text"):
            continue
        label = row["text"].strip().strip(".,;:!?|()").casefold()
        cx = x + (int(row["left"]) + int(row["width"])/2)/3
        cy = y + (int(row["top"]) + int(row["height"])/2)/3
        words.append((label, round(cx), round(cy)))
    return words

def region(ui, x, y, w, h):
    width, height = map(int, ui.size.split("x"))
    return tuple(round(v) for v in (x*width, y*height, w*width, h*height))

def dashboard_ready(ui):
    # The toolbar is also rendered on the Bluetooth discovery screen.
    # Require both treadmill tiles before interacting with its controls.
    words = ocr_words(screen(), region(ui, 0.02, 0.24, 0.96, 0.33), 11)
    labels = {word for word, _, _ in words}
    return {"speed", "inclination"} <= labels

def toolbar_point(ui, modern, label):
    # These regions are grounded in the actual native 720x1280 captures.
    # OCR must see the exact requested button label before any touch.
    stop = label == "Stop"
    if modern:
        box = region(ui, 0.66 if stop else 0.28, 0.145, 0.20, 0.08)
    else:
        box = region(ui, 0.69 if stop else 0.34, 0.18, 0.18 if stop else 0.19, 0.06 if stop else 0.065)
    for word, x, y in ocr_words(screen(), box, 7):
        if word == label.casefold():
            return x, y
    return None

def click_toolbar(ui, modern, label):
    point = wait_for(lambda: toolbar_point(ui, modern, label), "native toolbar " + label, 45)
    shell("input", "tap", *point)

def dialog_words(ui):
    # Restrict to the modal area so the toolbar Stop is never a candidate.
    box = region(ui, 0.04, 0.25, 0.92, 0.55)
    return ocr_words(screen(), box, 11)

def dialog_title(ui):
    labels = [word for word, _, _ in dialog_words(ui)]
    return any(labels[i:i+2] == ["stop", "workout"] for i in range(len(labels)-1))

def dialog_action(ui, labels):
    # The title itself starts with "Stop". Exclude that word by taking
    # only labels below the title, then choose the lowest matching action.
    words = dialog_words(ui)
    title_ys = [y for i, (word, _, y) in enumerate(words[:-1])
                if word == "stop" and words[i+1][0] == "workout"]
    if not title_ys:
        return None
    choices = [(x, y) for word, x, y in words
               if word in {s.casefold() for s in labels} and y > max(title_ys) + 10]
    return max(choices, key=lambda p: p[1]) if choices else None

def click_dialog(ui, labels):
    point = wait_for(lambda: dialog_action(ui, labels), "visible dialog action " + str(labels), 30)
    shell("input", "tap", *point)

def run(ui, case):
    modern, confirm = case
    # A fake treadmill can auto-start on connection despite pause_on_start.
    # Explicitly exercise Pause/Start if already running rather than waiting
    # for a Start button that is visibly absent on both reference builds.
    wait_for(lambda: dashboard_ready(ui), "connected fake treadmill dashboard", 75)
    state = wait_for(lambda: ("Pause" if toolbar_point(ui, modern, "Pause")
                              else "Start" if toolbar_point(ui, modern, "Start") else None),
                     "native fake treadmill toolbar ready", 60)
    if state == "Pause":
        click_toolbar(ui, modern, "Pause")
        wait_for(lambda: toolbar_point(ui, modern, "Start"), "paused fake treadmill", 30)
    click_toolbar(ui, modern, "Start")
    wait_for(lambda: toolbar_point(ui, modern, "Pause"), "workout running", 30)
    time.sleep(3)
    ui.shot("running")
    initial = dashboard_jpegs()
    assert not initial, initial
    stop_count = log().count("Stop pressed - paused")
    if confirm:
        click_toolbar(ui, modern, "Stop")
        wait_for(lambda: dialog_title(ui), "visible confirmation title", 30)
        ui.shot("cancel-dialog")
        click_dialog(ui, ("Cancel", "No"))
        wait_for(lambda: not dialog_title(ui) and toolbar_point(ui, modern, "Pause"),
                 "confirmation dismissed and workout still running", 30)
        assert dashboard_jpegs() == initial, "Cancel captured a workout image"
        assert log().count("Stop pressed - paused") == stop_count, "Cancel stopped workout"
        ui.shot("dashboard")
        click_toolbar(ui, modern, "Stop")
        wait_for(lambda: dialog_title(ui), "visible confirmation title", 30)
        ui.shot("confirm-dialog")
        assert dashboard_jpegs() == initial, "unconfirmed stop captured a workout image"
        assert log().count("Stop pressed - paused") == stop_count, "unconfirmed stop dispatched"
        click_dialog(ui, ("Stop", "Yes"))
    else:
        ui.shot("dashboard")
        click_toolbar(ui, modern, "Stop")
    # Require the production Stop signal before waiting for a JPEG or summary.
    wait_for(lambda: log().count("Stop pressed - paused") == stop_count + 1,
             "immediate production Stop signal", 5)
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
            modal_folder = folder if case != "modern-no-confirm" else root / "modern-confirm"
            modal = central_pixels(modal_folder / f"{variant}-confirm-dialog.png")
            data["dialog_distance"] = distance(image, modal)
            report[f"{case}/{variant}"] = data
    (root / "workout-jpeg-comparison.json").write_text(json.dumps(report, indent=2))
    before = report["modern-confirm/before"]
    after = report["modern-confirm/after"]
    assert before["dialog_distance"] < before["dashboard_distance"], (
        "Baseline did not reproduce a dialog in the actual JPEG", before)
    assert after["dashboard_distance"] < after["dialog_distance"], (
        "Candidate JPEG still resembles the confirmation more than the dashboard", after)
    for case in ("classic-confirm", "modern-no-confirm"):
        for variant in ("before", "after"):
            data = report[f"{case}/{variant}"]
            assert data["dashboard_distance"] < data["dialog_distance"], (
                "Unexpected overlay or non-dashboard JPEG", case, variant, data)
