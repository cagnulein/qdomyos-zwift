"""Real native regression: capture the actual QZ workout-email dashboard JPEG."""
import csv
import json
import subprocess
import time
from android_ui_test import PKG, adb, shell, wait_for

QZ_DIR = "/sdcard/Documents/QZ"

def cases(fixtures):
    yield "modern-confirm", (True, True)
    yield "classic-confirm", (False, True)
    yield "modern-no-confirm", (True, False)
    yield "classic-no-confirm", (False, False)

def prepare(ui, case):
    modern, confirm = case[:2]
    rpe = len(case) == 3
    ui.configure("[General]\n"
                 "fakedevice_treadmill=true\nbluetooth_lastdevice_name=Fake\n"
                 "skipLocationServicesDialog=true\nui_modern_new_install_checked=true\n"
                 f"ui_modern={str(modern).lower()}\n"
                 f"confirm_stop_workout={str(confirm).lower()}\n"
                 "app_language=en\npause_on_start=true\ncontinuous_moving=true\n"
                 "top_bar_enabled=true\n"
                 f"rpe_feel_popup_enabled={str(rpe).lower()}\n"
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
    boxes = []
    if modern:
        # The start button is wider while stopped and while paused; older builds kept one place.
        if label == "Start":
            boxes.append(region(ui, 0.478, 0.145, 0.14, 0.08))
        elif label == "Resume":
            boxes.append(region(ui, 0.354, 0.145, 0.20, 0.08))
        boxes.append(region(ui, 0.66 if stop else 0.28, 0.145, 0.20, 0.08))
    elif label == "Resume":
        # The word is wider than Pause and Start and begins further left.
        boxes.append(region(ui, 0.325, 0.1875, 0.15, 0.047))
    else:
        boxes.append(region(ui, 0.69 if stop else 0.34, 0.1875, 0.12 if stop else 0.13, 0.047))
    png = screen()
    for box in boxes:
        for word, x, y in ocr_words(png, box, 7):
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

def complete_jpeg(remote, path):
    # The filename becomes visible while Qt is still writing it. A partial
    # pull is not a production screenshot. Require the actual JPEG EOI and
    # a successful strict decode, never substitute a screenshot of the UI.
    adb("pull", remote, path)
    raw = path.read_bytes()
    if not raw.startswith(b"\xff\xd8") or not raw.endswith(b"\xff\xd9"):
        return False
    subprocess.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(path),
                    "-frames:v", "1", "-f", "null", "-"],
                   capture_output=True, check=True, timeout=20)
    return True


def jpeg_ocr(path):
    text = subprocess.check_output(["tesseract", str(path), "stdout", "--psm", "11"],
                                   stderr=subprocess.DEVNULL, timeout=20).decode().casefold()
    return " ".join(text.split())


def assert_jpeg_content(text, modern, confirm, variant):
    if modern and confirm and variant == "before":
        assert "stop workout" in text, "Baseline JPEG lacks the visible Stop Workout title"
    else:
        expected = ("speed", "inclination", "elapsed", "calories", "odometer")
        assert all(label in text for label in expected), (
            "JPEG missing real dashboard tile labels", text)
        assert "stop workout" not in text, ("Confirmation visible in JPEG", text)


def summary_foreground():
    # The disposable emulator has no Health Connect account/permission.
    # Saving a FIT may open its permission activity. Dismiss only these
    # known permission activities (never Back from the QZ summary).
    focus = next((line for line in shell("dumpsys", "window").splitlines()
                  if "mCurrentFocus" in line), "")
    if PKG in focus and "CustomQtActivity" in focus:
        return True
    if ("healthconnect.controller" in focus
            or (PKG in focus and "HealthConnectPermissionActivity" in focus)):
        shell("input", "keyevent", "KEYCODE_BACK")
    return False


def rpe_title(words):
    labels = " ".join(word for word, _, _ in words)
    return "how was this workout" in labels and "perceived exertion" in labels


def rpe_words(ui):
    # Both looks draw the RPE card inside QQuickWindow. OCR the central
    # area, including both action buttons, and never tap by guessed coordinates.
    return ocr_words(screen(), region(ui, 0.02, 0.15, 0.96, 0.70), 11)


def rpe_action_point(ui, modern, action):
    # The full-card sparse OCR reliably finds the title/description but
    # drops text inside the small colored buttons. Use one native frame,
    # preserve the title guard, and recognize each label in a tight crop
    # based on the observed 720x1280 modern/classic RPE screens.
    png = screen()
    if not rpe_title(ocr_words(png, region(ui, 0.02, 0.15, 0.96, 0.70), 11)):
        return None
    boxes = ((0.33, 0.653, 0.12, 0.038), (0.54, 0.653, 0.13, 0.038)) if modern else (
        (0.43, 0.64, 0.105, 0.04), (0.64, 0.64, 0.10, 0.04))
    buttons = {}
    for label, box in zip(("skip", "save"), boxes):
        points = [(x, y) for word, x, y in ocr_words(png, region(ui, *box), 7)
                  if word == label]
        if len(points) != 1:
            return None
        buttons[label] = points[0]
    if abs(buttons["save"][1] - buttons["skip"][1]) < 30:
        return buttons[action]


def workout_fits():
    return {name for name in shell("ls", "-1", QZ_DIR + "/fit", check=False).splitlines()
            if name.endswith(".fit")}


def assert_saved_rpe(ui, initial_fits, action):
    import fitdecode
    files = wait_for(lambda: workout_fits() - initial_fits, "finalized workout FIT", 30)
    assert len(files) == 1, ("expected exactly one final FIT", files)
    path = ui.out / f"{ui.variant}-workout.fit"
    adb("pull", QZ_DIR + "/fit/" + next(iter(files)), path)
    # FIT session global message 18; workout_feel=192, workout_rpe=193.
    # Check the raw values, independent of the decoder's display scaling.
    with fitdecode.FitReader(path, check_crc=fitdecode.CrcCheck.RAISE) as reader:
        sessions = [frame for frame in reader if isinstance(frame, fitdecode.FitDataMessage)
                    and frame.global_mesg_num == 18]
    assert len(sessions) == 1, ("expected one workout session", len(sessions))
    values = tuple(sessions[0].get_value(field, raw_value=True, fallback=None)
                   for field in (193, 192))
    if action == "save":
        assert values == (50, 50), ("Save did not preserve default RPE/feel", values)
    else:
        assert all(value in (None, 255) for value in values), ("Skip stored RPE/feel", values)
    assert workout_fits() - initial_fits == files, "duplicate final FIT"
    (ui.out / f"{ui.variant}-rpe-fit.json").write_text(json.dumps({
        "action": action, "workout_rpe_raw": values[0], "workout_feel_raw": values[1]
    }, indent=2))


def assert_rpe_jpeg(text, variant):
    if variant == "before":
        assert "how was this workout" in text and "perceived exertion" in text, (
            "Baseline did not reproduce RPE card in the actual JPEG", text)
    else:
        assert_jpeg_content(text, False, False, variant)
        assert not any(marker in text for marker in (
            "how was this workout", "perceived exertion", "how did you feel")), (
            "RPE card visible in candidate JPEG", text)


def run(ui, case):
    modern, confirm = case[:2]
    rpe_action = case[2] if len(case) == 3 else None
    # A fake treadmill can auto-start on connection despite pause_on_start.
    # Explicitly exercise Pause/Start if already running rather than waiting
    # for a Start button that is visibly absent on both reference builds.
    wait_for(lambda: dashboard_ready(ui), "connected fake treadmill dashboard", 75)
    state = wait_for(lambda: ("Pause" if toolbar_point(ui, modern, "Pause")
                              else "Start" if toolbar_point(ui, modern, "Start") else None),
                     "native fake treadmill toolbar ready", 60)
    if state == "Pause":
        click_toolbar(ui, modern, "Pause")
        # A paused workout says Resume; older builds said Start.
        state = wait_for(lambda: ("Resume" if toolbar_point(ui, modern, "Resume")
                                  else "Start" if toolbar_point(ui, modern, "Start") else None),
                         "paused fake treadmill", 30)
    click_toolbar(ui, modern, state)
    wait_for(lambda: toolbar_point(ui, modern, "Pause"), "workout running", 30)
    time.sleep(3)
    ui.shot("running")
    initial = dashboard_jpegs()
    assert not initial, initial
    initial_fits = workout_fits() if rpe_action else None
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
    if rpe_action:
        point = wait_for(lambda: rpe_action_point(ui, modern, rpe_action),
                         "visible RPE title and Save/Skip buttons", 35)
        ui.shot("rpe-dialog")
        assert dashboard_jpegs() == initial, "captured JPEG before RPE answer"
        assert workout_fits() == initial_fits, "finalized FIT before RPE answer"
        assert log().count("Stop pressed - paused") == stop_count + 1, "RPE delayed/duplicated Stop"
        assert "chartjs/chart.htm" not in log(), "summary opened before RPE answer"
        shell("input", "tap", *point)
    files = wait_for(lambda: dashboard_jpegs() - initial, "actual saved dashboard JPEG", 30)
    assert len(files) == 1, files
    path = ui.out / f"{ui.variant}-workout-email.jpg"
    wait_for(lambda: complete_jpeg(QZ_DIR + "/" + next(iter(files)), path),
             "complete written QZ JPEG (EOI and strict decode)", 30)
    wait_for(lambda: "chartjs/chart.htm" in log(), "real workout summary requested", 30)
    wait_for(summary_foreground, "QZ summary in foreground after permission activity", 45)
    # Verify a real loaded native WebView, not merely a request in logcat.
    with ui.webview("/chartjs/chart.htm") as ws:
        wait_for(lambda: ui.evaluate(ws, "document.readyState === 'complete' && document.body.children.length > 0"),
                 "loaded workout summary WebView", 30)
    wait_for(summary_foreground, "workout summary remains in QZ foreground", 30)
    assert log().count("Stop pressed - paused") == stop_count + 1, "expected exactly one Stop"
    assert dashboard_jpegs() - initial == files, "duplicate dashboard captures"
    ui.shot("summary")
    # Assert content for every completed variant, even if an unrelated
    # case fails before the harness can run its cross-variant compare().
    ocr = jpeg_ocr(path)
    (ui.out / f"{ui.variant}-jpeg-ocr.txt").write_text(ocr)
    if rpe_action:
        assert_saved_rpe(ui, initial_fits, rpe_action)
        assert_rpe_jpeg(ocr, ui.variant)
    else:
        assert_jpeg_content(ocr, modern, confirm, ui.variant)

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
    for case in ("modern-confirm", "classic-confirm", "modern-no-confirm", "classic-no-confirm"):
        folder = root / case
        for variant in ("before", "after"):
            image = central_pixels(folder / f"{variant}-workout-email.jpg")
            home = central_pixels(folder / f"{variant}-dashboard.png")
            data = {"dashboard_distance": distance(image, home)}
            modal_folder = root / case.replace("-no-confirm", "-confirm")
            modal = central_pixels(modal_folder / f"{variant}-confirm-dialog.png")
            data["dialog_distance"] = distance(image, modal)
            saved = folder / f"{variant}-workout-email.jpg"
            # Pixel-distance ordering alone accepts a flat/blank image if
            # the dashboard and modal have different backgrounds. Check that
            # the original JPEG contains the actual dashboard tile labels.
            ocr = jpeg_ocr(saved)
            data["jpeg_ocr"] = ocr
            report[f"{case}/{variant}"] = data
    (root / "workout-jpeg-comparison.json").write_text(json.dumps(report, indent=2))
    before = report["modern-confirm/before"]
    after = report["modern-confirm/after"]
    assert before["dialog_distance"] < before["dashboard_distance"], (
        "Baseline did not reproduce a dialog in the actual JPEG", before)
    assert after["dashboard_distance"] < after["dialog_distance"], (
        "Candidate JPEG still resembles the confirmation more than the dashboard", after)
    assert_jpeg_content(before["jpeg_ocr"], True, True, "before")
    for case in ("modern-confirm", "classic-confirm", "modern-no-confirm", "classic-no-confirm"):
        for variant in ("before", "after"):
            if case == "modern-confirm" and variant == "before":
                continue
            data = report[f"{case}/{variant}"]
            assert_jpeg_content(data["jpeg_ocr"], case.startswith("modern"), not case.endswith("no-confirm"), variant)
            assert data["dashboard_distance"] < data["dialog_distance"], (
                "Unexpected overlay or non-dashboard JPEG", case, variant, data)
