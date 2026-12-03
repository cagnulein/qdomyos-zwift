#!/usr/bin/env python3
"""Compare the actual Android app on the exact same historical FIT."""
from contextlib import closing
import hashlib
import json
import re
import subprocess
import sys
import time
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path
import websocket

PKG = "org.cagnulen.qdomyoszwift"
variant, apk, fixture = sys.argv[1:]
before = variant == "before"
filename = Path(fixture).name
bike = filename == "history_bike.fit"
DEVICE_FIT = "/sdcard/Documents/QZ/fit/" + filename
DOWNLOAD_FIT = "/sdcard/Download/" + filename
OUT = Path("android-history-evidence") / ("bike" if bike else "treadmill")
OUT.mkdir(parents=True, exist_ok=True)
expected_hash = hashlib.sha256(Path(fixture).read_bytes()).hexdigest()

def adb(*args, check=True, timeout=30):
    p = subprocess.run(["adb", *args], capture_output=True, timeout=timeout)
    if check and p.returncode:
        raise RuntimeError(f"adb {args}: {p.stderr.decode(errors='replace')} {p.stdout.decode(errors='replace')}")
    return p.stdout

def shell(*args, check=True, timeout=30):
    return adb("shell", *args, check=check, timeout=timeout).decode(errors="replace").strip()

def shot(name):
    (OUT / f"{variant}-{name}.png").write_bytes(adb("exec-out", "screencap", "-p"))

def wait_for(fn, label, timeout=60):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        try:
            result = fn()
            if result:
                return result
        except Exception as exc:
            last = exc
        time.sleep(2)
    raise RuntimeError(f"Timed out: {label}; last error: {last}")

def tree():
    shell("uiautomator", "dump", "/sdcard/history-ui.xml", timeout=15)
    xml = shell("cat", "/sdcard/history-ui.xml")
    (OUT / f"{variant}-last-ui.xml").write_text(xml)
    return ET.fromstring(xml)

def node_point(match):
    for node in tree().iter("node"):
        texts = [node.get("text", ""), node.get("content-desc", "")]
        if not any(match(t) for t in texts):
            continue
        coords = list(map(int, re.findall(r"\d+", node.get("bounds", ""))))
        if len(coords) == 4 and coords[2] > coords[0] and coords[3] > coords[1]:
            return ((coords[0] + coords[2]) // 2, (coords[1] + coords[3]) // 2)
    return None

def tap(match, label, timeout=30):
    x, y = wait_for(lambda: node_point(match), label, timeout)
    shell("input", "tap", str(x), str(y))
    time.sleep(1)

def setup():
    adb("uninstall", PKG, check=False)
    adb("install", "--no-streaming", apk, timeout=120)
    for perm in ("ACCESS_FINE_LOCATION", "ACCESS_COARSE_LOCATION", "BLUETOOTH_ADVERTISE",
                 "BLUETOOTH_CONNECT", "BLUETOOTH_SCAN", "READ_EXTERNAL_STORAGE",
                 "WRITE_EXTERNAL_STORAGE", "POST_NOTIFICATIONS"):
        shell("pm", "grant", PKG, "android.permission." + perm, check=False)
    for op in ("MANAGE_EXTERNAL_STORAGE", "SYSTEM_ALERT_WINDOW", "WRITE_SETTINGS"):
        shell("appops", "set", PKG, op, "allow", check=False)
    shell("cmd", "location", "set-location-enabled", "true", check=False)
    shell("settings", "put", "system", "accelerometer_rotation", "0")
    shell("settings", "put", "system", "user_rotation", "0")
    # Same settings and FIT for both installations; only the APK changes.
    shell("rm", "-rf", "/sdcard/Documents/QZ")
    # Android scoped storage can hide files copied directly by adb into QZ's folder.
    # Put the fixture in Downloads and import it through the real Storage Access Framework.
    shell("mkdir", "-p", "/sdcard/Download")
    shell("rm", "-f", "/sdcard/Download/history_treadmill.fit", "/sdcard/Download/history_bike.fit")
    adb("push", fixture, DOWNLOAD_FIT)
    assert shell("sha256sum", DOWNLOAD_FIT).split()[0] == expected_hash
    config = OUT / f"{variant}.conf"
    config.write_text("[General]\nskipLocationServicesDialog=true\nui_modern=false\n"
                      "ui_modern_new_install_checked=true\nandroid_documents_folder=true\n"
                      "applewatch_fakedevice=true\nbluetooth_lastdevice_name=Fake\n"
                      "template_inner_QZWS_port=6666\nmiles_unit=false\n")
    adb("push", str(config), "/data/local/tmp/history-qz.conf")
    shell(f"run-as {PKG} mkdir -p 'files/.config/Roberto Viola'")
    shell(f"run-as {PKG} cp /data/local/tmp/history-qz.conf 'files/.config/Roberto Viola/qDomyos-Zwift.conf'")
    adb("logcat", "-c", check=False)
    shell("am", "start", "-W", "-n", PKG + "/" + PKG + ".CustomQtActivity", timeout=90)
    wait_for(lambda: shell("pidof", PKG, check=False), "app process")
    time.sleep(15)
    for _ in range(5):
        focus = shell("dumpsys", "window")
        if any(PKG in line for line in focus.splitlines() if "mCurrentFocus" in line):
            break
        shell("input", "keyevent", "KEYCODE_BACK")
        time.sleep(3)

def open_history():
    # The classic toolbar button is named with the left triangle. Close an initial
    # wizard (if any) before trying the real menu; never invoke a private preview API.
    for _ in range(3):
        tap(lambda t: t in ("◄", "Main menu"), "main menu")
        try:
            tap(lambda t: t == "Workouts History", "Workouts History menu", 12)
            break
        except RuntimeError:
            pass
    else:
        raise RuntimeError("Could not open Workouts History")
    shot("history")
    tap(lambda t: t == "Import workouts", "import workouts")
    tap(lambda t: t.startswith("Import FIT File"), "import FIT file")
    # DocumentsUI grants access to the selected source. Do not rely on adb-owned
    # files appearing in QZ's scoped-storage directory on Android 14+.
    try:
        tap(lambda t: t in (filename, Path(filename).stem), "FIT in picker", 10)
    except RuntimeError:
        tap(lambda t: t == "Show roots" or t == "Open navigation drawer", "file picker locations")
        tap(lambda t: t == "Downloads", "Downloads")
        tap(lambda t: t in (filename, Path(filename).stem), "FIT in Downloads")
    wait_for(lambda: node_point(lambda t: t.startswith("2 minutes " + ("Ride" if bike else "Run"))), "imported FIT workout", 90)
    shot("imported-history")
    tap(lambda t: t.startswith("2 minutes " + ("Ride" if bike else "Run")), "imported FIT workout")

def cdp_connection():
    pid = shell("pidof", PKG).split()[0]
    adb("forward", "tcp:9222", "localabstract:webview_devtools_remote_" + pid)
    def target():
        with urllib.request.urlopen("http://127.0.0.1:9222/json/list", timeout=3) as response:
            targets = json.load(response)
        return next((t["webSocketDebuggerUrl"] for t in targets if "previewchart/chart.htm" in t.get("url", "")), None)
    url = wait_for(target, "native WebView DevTools target", 45)
    return websocket.create_connection(url, timeout=15, suppress_origin=True)

def evaluate(ws, expression):
    ws.send(json.dumps({"id": 1, "method": "Runtime.evaluate", "params": {
        "expression": expression, "returnByValue": True, "awaitPromise": True}}))
    while True:
        reply = json.loads(ws.recv())
        if reply.get("id") == 1:
            if "exceptionDetails" in reply.get("result", {}) or "error" in reply:
                raise RuntimeError(str(reply))
            return reply["result"]["result"].get("value")

def inspect():
    with closing(cdp_connection()) as ws:
        wait_for(lambda: evaluate(ws, "!!(window.Chart && Chart.getChart('canvasSpeedInclination') && !document.documentElement.classList.contains('qz-loading'))"), "rendered real history chart")
        data = evaluate(ws, """(() => {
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
        (OUT / f"{variant}-chart.json").write_text(json.dumps(data, indent=2))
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
        evaluate(ws, "window.scrollTo(0,0)")
        time.sleep(3)
        shot("summary")
        # Scroll the actual Android WebView, not a second browser rendering.
        evaluate(ws, "document.querySelector('[data-history-chart=\"speedInclination\"]').scrollIntoView({behavior:'smooth',block:'center'})")
        time.sleep(4)
        shot("speed-incline")
        time.sleep(3)
        if bike:
            for section in ("power", "resistance", "cadence"):
                evaluate(ws, "document.querySelector('[data-history-chart=" + section + "]'" + ").scrollIntoView({behavior:'smooth',block:'center'})")
                time.sleep(4)
                shot(section)
    assert shell("sha256sum", DEVICE_FIT).split()[0] == expected_hash
    assert shell("sha256sum", DOWNLOAD_FIT).split()[0] == expected_hash
    print(variant + " verified; FIT SHA256 unchanged: " + expected_hash)

recording = None
try:
    setup()
    recording = subprocess.Popen(["adb", "shell", "screenrecord", "--size", "720x1280",
                                  "--time-limit", "180", "/sdcard/history-comparison.mp4"],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    time.sleep(2)
    open_history()
    inspect()
finally:
    shot("final")
    (OUT / f"{variant}-logcat.txt").write_bytes(adb("logcat", "-d", check=False))
    if recording:
        shell("pkill", "-INT", "screenrecord", check=False)
        try:
            recording.wait(timeout=15)
        except subprocess.TimeoutExpired:
            recording.terminate()
            recording.wait(timeout=5)
        adb("pull", "/sdcard/history-comparison.mp4", str(OUT / f"{variant}.mp4"), check=False, timeout=45)
        shell("rm", "-f", "/sdcard/history-comparison.mp4", check=False)
    adb("forward", "--remove", "tcp:9222", check=False)
