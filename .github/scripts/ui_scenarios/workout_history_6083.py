"""Historical #6083 reproduction; use the documented exact APK pair, not arbitrary future revisions."""
import hashlib
import json
from pathlib import Path
import time
from android_ui_test import adb, bounds_coordinates, shell, wait_for

def cases(fixtures):
    for name in ("treadmill", "bike"):
        fixture = fixtures / f"history_{name}.fit"
        if not fixture.is_file():
            raise FileNotFoundError(fixture)
        yield name, fixture

def prepare(ui, fixture):
    shell("mkdir", "-p", "/sdcard/Download")
    shell("rm", "-f", "/sdcard/Download/history_treadmill.fit", "/sdcard/Download/history_bike.fit")
    adb("push", fixture, "/sdcard/Download/"+fixture.name)
    assert shell("sha256sum", "/sdcard/Download/"+fixture.name).split()[0] == hashlib.sha256(fixture.read_bytes()).hexdigest()
    ui.configure("[General]\nskipLocationServicesDialog=true\nui_modern=false\n"
                 "ui_modern_new_install_checked=true\nandroid_documents_folder=true\n"
                 "applewatch_fakedevice=true\nbluetooth_lastdevice_name=Fake\n"
                 "template_inner_QZWS_port=6666\nmiles_unit=false\n")

def history_page_ready(ui):
    # Inspect one accessibility snapshot so the drawer and page checks
    # refer to the same UI state, not two successive frames.
    labels = set()
    for node in ui.tree().iter("node"):
        bounds = bounds_coordinates(node.get("bounds", ""))
        if len(bounds) == 4 and bounds[2] > bounds[0] and bounds[3] > bounds[1]:
            labels.update((node.get("text", ""), node.get("content-desc", "")))
    return "Import workouts" in labels and "Workouts History" not in labels

def open_history(ui, filename, bike):
    # The classic toolbar button is named with the left triangle. Close an initial
    # wizard (if any) before trying the real menu; never invoke a private preview API.
    for _ in range(3):
        ui.tap(lambda t: t in ("◄", "Main menu"), "main menu")
        try:
            ui.tap(lambda t: t == "Workouts History", "Workouts History menu", 12)
            break
        except RuntimeError:
            pass
    else:
        raise RuntimeError("Could not open Workouts History")
    wait_for(lambda: history_page_ready(ui), "history page with the drawer closed", 20)
    ui.shot("history")
    ui.tap(lambda t: t == "Import workouts", "import workouts")
    ui.tap(lambda t: t.startswith("Import FIT File"), "import FIT file")
    # DocumentsUI grants access to the selected source. Do not rely on adb-owned
    # files appearing in QZ's scoped-storage directory on Android 14+.
    try:
        ui.tap(lambda t: t in (filename, Path(filename).stem), "FIT in picker", 10)
    except RuntimeError:
        ui.tap(lambda t: t == "Show roots" or t == "Open navigation drawer", "file picker locations")
        ui.tap(lambda t: t == "Downloads", "Downloads")
        ui.tap(lambda t: t in (filename, Path(filename).stem), "FIT in Downloads")
    wait_for(lambda: ui.node_point(lambda t: t.startswith("2 minutes " + ("Ride" if bike else "Run"))), "imported FIT workout", 90)
    ui.shot("imported-history")
    ui.tap(lambda t: t.startswith("2 minutes " + ("Ride" if bike else "Run")), "imported FIT workout")

def inspect(ui, fixture, bike):
    before = ui.variant == "before"
    with ui.webview("previewchart/chart.htm") as ws:
        wait_for(lambda: ui.evaluate(ws, "!!(window.Chart && Chart.getChart('canvasSpeedInclination') && !document.documentElement.classList.contains('qz-loading'))"), "rendered real history chart")
        data = ui.evaluate(ws, """(() => {
            const c=Chart.getChart('canvasSpeedInclination');
            const s=document.querySelector('.summary_elevation');
            return {url:location.href, title:document.querySelector('.workoutName').textContent,
                ascent:s ? s.textContent : null,
                ascentVisible:!!(s && s.getClientRects().length && getComputedStyle(s).visibility !== 'hidden'),
                ascentBelowDistance:!!(s && s.closest('td').cellIndex === document.querySelector('.summary_distance').cellIndex && s.closest('tr').rowIndex === document.querySelector('.summary_distance').closest('tr').rowIndex + 2),
                rows:document.querySelector('table[background]').rows.length,
                summary:Object.fromEntries(Array.from(document.querySelectorAll('table[background] [class*="summary_"]')).filter(e=>e.classList.length===1 && !e.className.includes('label') && !e.className.includes('elevation')).map(e=>[e.className,e.textContent.trim()])),
                resistanceVisible:!!(document.querySelector('.summary_resistance_avg').getClientRects().length && getComputedStyle(document.querySelector('.summary_resistance_avg')).visibility !== 'hidden'),
                gradeVisible:!!(c.scales.grade && c.scales.grade.options.display),
                bikeSeries:Object.fromEntries(['canvas','canvasHeart','canvasCadence','canvasResistance','canvasPowerCurve'].map(id=>[id,Chart.getChart(id)?.data.datasets.map(d=>d.data) || null])),
                gradeAxis:c.getDatasetMeta(1).yAxisID,
                speedAxis:c.getDatasetMeta(0).yAxisID,
                grade:c.data.datasets[1].data.map(p=>p.y),
                speed:c.data.datasets[0].data.map(p=>p.y)};
        })()""")
        (ui.out / f"{ui.variant}-chart.json").write_text(json.dumps(data, indent=2))
        assert data["speedAxis"] == "y", data
        assert len(data["grade"]) == 180, data
        assert data["rows"] == 8, data
        if bike:
            assert not data["ascentVisible"] and not data["gradeVisible"] and data["gradeAxis"] == "y", data
            assert all(x is None for x in data["grade"]), data
            assert data["resistanceVisible"] and data["summary"]["summary_resistance_avg"] == "15 lvl", data
            assert abs(data["speed"][90] - 28.8) < 0.02, data
            for chart, expected in [("canvas", 170), ("canvasHeart", 140), ("canvasCadence", 85), ("canvasResistance", 15)]:
                values = data["bikeSeries"][chart][0]
                assert len(values) == 180 and abs(values[90]["y"] - expected) < 0.02, (chart, values)
            assert data["bikeSeries"]["canvasPowerCurve"], data
        elif before:
            assert data["ascent"] is None and data["gradeAxis"] == "y", data
        else:
            assert data["ascent"].strip() == "12 m" and data["gradeAxis"] == "grade", data
            assert data["ascentVisible"] and data["ascentBelowDistance"] and not data["resistanceVisible"], data
            for index, expected in [(20, 0), (55, 5), (110, 10), (150, -5), (155, -4.5)]:
                assert abs(data["grade"][index] - expected) <= 1.01, (index, data["grade"][index])
            assert all(data["grade"][i] is None for i in range(85, 95)), data
        ui.evaluate(ws, "window.scrollTo(0,0)")
        time.sleep(3)
        ui.shot("summary")
        # Scroll the actual Android WebView, not a second browser rendering.
        ui.evaluate(ws, "document.querySelector('[data-history-chart=\"speedInclination\"]').scrollIntoView({behavior:'smooth',block:'center'})")
        time.sleep(4)
        ui.shot("speed-incline")
        time.sleep(3)
        if bike:
            for section in ("power", "resistance", "cadence"):
                ui.evaluate(ws, "document.querySelector('[data-history-chart=" + section + "]'" + ").scrollIntoView({behavior:'smooth',block:'center'})")
                time.sleep(4)
                ui.shot(section)
    expected_hash = hashlib.sha256(fixture.read_bytes()).hexdigest()
    for path in ("/sdcard/Documents/QZ/fit/", "/sdcard/Download/"):
        assert shell("sha256sum", path + fixture.name).split()[0] == expected_hash
    print(ui.variant + " verified; FIT SHA256 unchanged: " + expected_hash)


def run(ui, fixture):
    bike = fixture.name == "history_bike.fit"
    open_history(ui, fixture.name, bike)
    inspect(ui, fixture, bike)

def compare(root):
    root = root / "bike"
    before, after = [json.loads((root / (v+"-chart.json")).read_text()) for v in ("before","after")]
    for key in ("summary","bikeSeries","speed","grade","rows","resistanceVisible","gradeAxis","gradeVisible","ascentVisible"):
        assert before[key] == after[key], f"Cycling regression: {key}"
