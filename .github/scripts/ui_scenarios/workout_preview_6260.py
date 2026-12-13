"""Real Android reproduction of #6260, with synthetic XML and no workout start."""
import hashlib
import json
import time
from android_ui_test import adb, shell, wait_for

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
    ui.tap(lambda t: t in ("◄", "Main menu"), "main menu")
    menu = lambda t: t == "Open Train Program"
    if not ui.node_point(menu):
        # The modern drawer can scroll independently of the dashboard.
        shell("input", "swipe", 180, 950, 180, 350, 450)
    ui.tap(menu, "Open Train Program")
    workout = lambda t: t in (NAME, NAME + ".xml")
    wait_for(lambda: ui.node_point(workout), "synthetic workout in native list", 25)
    ui.shot("workout-list")
    ui.tap(workout, "open preview")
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
