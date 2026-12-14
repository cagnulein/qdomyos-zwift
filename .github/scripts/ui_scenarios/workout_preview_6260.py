"""Real Android reproduction of #6260, with synthetic XML and no workout start."""
import hashlib
import json
import time
from android_ui_test import PKG, adb, shell, wait_for

NAME = "QZPreview6260"

def cases(fixtures):
    yield "mixed-modern-metric", (True, False, True)
    yield "mixed-classic-imperial", (False, True, True)
    yield "timed-modern-regression", (True, False, False)

def prepare(ui, case):
    modern, imperial, mixed = case
    rows = ['<row distance="0.5" speed="6" inclination="1" forcespeed="1"/>']
    for i in range(6):
        rows.append('<row distance="1" speed="10" inclination="1" forcespeed="1"/>')
        if i < 5:
            rows.append('<row duration="00:01:00" speed="5.5" inclination="1" forcespeed="1"/>')
    rows.append('<row distance="0.5" speed="6" inclination="1" forcespeed="1"/>')
    if not mixed:
        rows = ['<row duration="00:01:00" speed="6" inclination="1" forcespeed="1"/>',
                '<row duration="00:02:00" speed="10" inclination="2" forcespeed="1"/>']
    xml = ui.out / (ui.variant + "-" + NAME + ".xml")
    xml.write_text('<?xml version="1.0" encoding="UTF-8"?>\n<rows device="treadmill">\n' +
                   "\n".join(rows) + "\n</rows>\n")
    folder = "/sdcard/Documents/QZ/training"
    shell("mkdir", "-p", folder)
    adb("push", xml, folder + "/" + NAME + ".xml")
    assert shell("sha256sum", folder + "/" + NAME + ".xml").split()[0] == hashlib.sha256(xml.read_bytes()).hexdigest()
    ui.configure("[General]\nskipLocationServicesDialog=true\nui_modern=" + str(modern).lower() +
                 "\nui_modern_new_install_checked=true\nui_theme_mode=0\nandroid_documents_folder=true\n"
                 "fakedevice_treadmill=true\napplewatch_fakedevice=false\n"
                 "template_inner_QZWS_port=6666\nmiles_unit=" + str(imperial).lower() + "\n")

def expected(case, before):
    modern, imperial, mixed = case
    if not mixed:
        speeds = [6] * 60 + [10] * 120
        grades = [1] * 60 + [2] * 120
    elif before:
        speeds, grades = [5.5] * 300, [1] * 300
    else:
        speeds = [6] * 300
        for i in range(6):
            speeds.extend([10] * 360)
            if i < 5:
                speeds.extend([5.5] * 60)
        speeds.extend([6] * 300)
        grades = [1] * len(speeds)
    return [s * (0.621371 if imperial else 1) for s in speeds], grades

def run(ui, case):
    # Connecting the fake treadmill rebuilds the home page and can close the
    # drawer. Wait for the real device state before navigating.
    if case[0]:
        wait_for(lambda: ui.node_point(lambda t: t == "Bluetooth connection: Device connected"),
                 "fake treadmill connected", 45)
    else:
        time.sleep(25)
    # Write through the application's UID after initialization. On Android 14+
    # shell-owned XML can be invisible to QZ's scoped-storage file API.
    source = ui.out / (ui.variant + "-" + NAME + ".xml")
    remote = "/data/local/tmp/qz-preview-6260.xml"
    target = "/sdcard/Documents/QZ/training/" + NAME + ".xml"
    adb("push", source, remote)
    # Remove the shell-owned test file first, never a user's file (disposable emulator).
    shell("rm", "-f", target)
    shell("run-as", PKG, "mkdir", "-p", "/sdcard/Documents/QZ/training", check=False)
    shell("run-as", PKG, "cp", remote, target, check=False)
    if not shell("test -f " + target + " && echo present", check=False).strip():
        adb("push", source, target)
    shell("rm", "-f", remote)
    assert shell("sha256sum", target).split()[0] == hashlib.sha256(source.read_bytes()).hexdigest()
    menu = lambda t: t == "Open Train Program"
    search = lambda t: "Search (recursive)" in t
    for attempt in range(3):
        if ui.node_point(search):
            break
        if not ui.node_point(menu):
            ui.tap(lambda t: t in ("◄", "Main menu"), "main menu")
        try:
            ui.tap(menu, "Open Train Program", 8)
            wait_for(lambda: ui.node_point(search), "native training program list", 8)
            break
        except RuntimeError:
            if attempt == 2:
                raise
    # Use the actual recursive search: the unfiltered list is scrollable and
    # classic delegates are not always exposed in the accessibility tree.
    ui.tap(search, "recursive search")
    shell("input", "text", NAME)
    time.sleep(2)
    shell("input", "keyevent", "KEYCODE_BACK")
    time.sleep(2)
    workout = lambda t: t in (NAME, NAME + ".xml", NAME + ", " + NAME + ".xml")
    if not ui.node_point(workout):
        # Restore app ownership through the genuine SAF folder flow if the
        # run-as copy was unavailable; don't start a workout from the picker.
        ui.tap(lambda t: t == "Restore files", "restore training file")
        ui.tap(lambda t: t == "Yes", "confirm restore")
        # DocumentsUI may start in Recent or a different location.
        try:
            ui.tap(lambda t: t in ("QZ",), "QZ folder", 6)
        except RuntimeError:
            ui.tap(lambda t: t in ("Show roots", "Open navigation drawer"), "picker roots", 8)
            ui.tap(lambda t: t in ("Internal storage", "sdk_gphone64_x86_64", "Pixel", "Nexus 6"), "internal storage", 8)
            ui.tap(lambda t: t == "Documents", "Documents")
            ui.tap(lambda t: t == "QZ", "QZ")
        ui.tap(lambda t: t.upper() == "USE THIS FOLDER", "use QZ folder")
        ui.tap(lambda t: t.upper() == "ALLOW", "allow QZ folder")
        wait_for(lambda: not ui.node_point(lambda t: t == "Restore files"), "folder restore complete", 25)
        # Re-run the search following restore.
        ui.tap(lambda t: NAME in t or search(t), "search again")
        shell("input", "keyevent", "KEYCODE_MOVE_END")
        for _ in NAME:
            shell("input", "keyevent", "KEYCODE_DEL")
        shell("input", "text", NAME)
        time.sleep(2)
        shell("input", "keyevent", "KEYCODE_BACK")
    if case[0]:
        wait_for(lambda: ui.node_point(workout), "restored synthetic workout in filtered native list", 20)
    else:
        # Classic Qt delegate is visible but absent from UIAutomator. The third
        # run screenshot confirms the unique filtered row at y=288 on both APKs.
        time.sleep(3)
    ui.shot("workout-list")
    if ui.node_point(workout):
        ui.tap(workout, "open preview")
    elif not case[0]:
        shell("input", "tap", 350, 288)
    else:
        raise RuntimeError("Modern workout row missing")
    wait_for(lambda: ui.node_point(lambda t: t == "Start Workout"), "preview controls", 25)
    speeds, grades = expected(case, ui.variant == "before")
    with ui.webview("workoutpreview/preview.html") as ws:
        wait_for(lambda: ui.evaluate(ws, """typeof Chart !== 'undefined' &&
            Object.values(Chart.instances).some(c => c.data.datasets.some(d => d.label === 'Speed' && d.data.length > 0))"""),
            "actual native preview chart", 35)
        data = ui.evaluate(ws, """(() => Object.values(Chart.instances).flatMap(c =>
            c.data.datasets.map(d => ({label:d.label, points:d.data, max:c.scales.x.max}))))()""")
        (ui.out / (ui.variant + "-charts.json")).write_text(json.dumps(data))
        speed = next(d for d in data if d["label"] == "Speed")
        incline = next(d for d in data if d["label"] == "Incline")
        assert len(speed["points"]) == len(speeds), (len(speed["points"]), len(speeds))
        assert len(incline["points"]) == len(grades)
        assert speed["max"] == len(speeds) - 1
        for i, (actual, target) in enumerate(zip(speed["points"], speeds)):
            assert actual["x"] == i and abs(actual["y"] - target) < 0.00001, (i, actual, target)
        for i, (actual, target) in enumerate(zip(incline["points"], grades)):
            assert actual["x"] == i and actual["y"] == target, (i, actual, target)
        time.sleep(4)
        ui.shot("preview")
        time.sleep(3)

def compare(root):
    folder = root / "timed-modern-regression"
    before, after = [json.loads((folder / (v + "-charts.json")).read_text()) for v in ("before", "after")]
    assert before == after, "Timed-only workout chart changed"
