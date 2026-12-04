#!/usr/bin/env python3
"""Render the production Workout History page with deterministic preview data.
The C++ fixture uses the same estimator as QZ. Only the app websocket is mocked.
This is a Chromium mobile-viewport test, not an Android application test.
"""
import json
import sys
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "src/inner_templates"
OUT = Path(sys.argv[2])
OUT.mkdir(parents=True, exist_ok=True)
samples = json.loads(Path(sys.argv[1]).read_text())

class Handler(SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/i18n/i18n.js":
            self.path = "/i18n.js"
        if self.path == "/previewchart/qzlogo.png":
            self.path = "/chartjs/qzlogo.png"
        return super().do_GET()

settings = {
    "ftp": 200, "miles_unit": False, "age": 40,
    "heart_rate_zone1": 70, "heart_rate_zone2": 80,
    "heart_rate_zone3": 90, "heart_rate_zone4": 100,
    "heart_max_override_enable": False, "heart_max_override_value": 195,
}

def rows(kind):
    output = []
    for i, sample in enumerate(samples):
        row = dict(sample, elapsed_s=i % 60, elapsed_m=i // 60, elapsed_h=0,
                   watts=110, heart=130, watts_avg=110, watts_max=110,
                   heart_avg=130, heart_max=130, speed_avg=7.2, speed_max=7.2,
                   cadence_avg=0, cadence_max=0, calories=i / 10,
                   workoutName="Synthetic history - " + kind,
                   workoutStartDate="2026-12-03", instructorName="")
        if kind in ("cycling", "rowing"):
            row.pop("inclination")
            row.update(cadence=80, resistance=10, cadence_avg=80, cadence_max=80)
            if kind == "rowing":
                row["strokescount"] = 20
        else:
            row["stridelength"] = 75
            if kind == "missing":
                row.pop("inclination")
            elif kind == "short":
                row["inclination"] = 1.4 + (i % 7) * 0.2
                row["total_ascent"] = 0
            else:
                row["total_ascent"] = 57
        output.append(row)
    return output

def check(browser, url, kind, imperial=False, modern=False, light=False):
    name = kind + ("-imperial" if imperial else "") + ("-light" if light else "-modern" if modern else "")
    page = browser.new_page(viewport={"width": 412, "height": 915}, device_scale_factor=2,
                            is_mobile=True, has_touch=True)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("console", lambda message: errors.append(message.text) if message.type == "error" else None)
    data = rows(kind)
    cfg = dict(settings, miles_unit=imperial)

    def ws_handler(ws):
        def receive(raw):
            request = json.loads(raw)
            msg = request["msg"]
            if msg == "getsettings":
                keys = request["content"]["keys"]
                content = {key: cfg.get(key, None) for key in keys}
            elif msg == "getpreviewsessionarray":
                content = data
            elif msg == "webtranslations":
                content = {}
            else:
                raise AssertionError("Unexpected websocket request: " + msg)
            ws.send(json.dumps({"msg": "R_" + msg, "content": content}))
        ws.on_message(receive)

    page.route_web_socket("**/previewchart-ws", ws_handler)
    try:
        page.goto(url + ("#modern=1&dark=0" if light else "#modern=1&dark=1" if modern else ""))
        page.wait_for_function("!document.documentElement.classList.contains('qz-loading') && !!Chart.getChart('canvasSpeedInclination')", timeout=25000)
        chart = page.evaluate("""() => {
            const c = Chart.getChart('canvasSpeedInclination');
            return {speedAxis:c.getDatasetMeta(0).yAxisID,
                    gradeAxis:c.getDatasetMeta(1).yAxisID,
                    gradeVisible:c.scales.grade && c.scales.grade.options.display,
                    values:c.data.datasets[1].data.map(p => p.y),
                    speed:c.data.datasets[0].data.map(p => p.y),
                    min:c.scales.grade && c.scales.grade.min,
                    max:c.scales.grade && c.scales.grade.max,
                    ticks:c.scales.grade && c.scales.grade.ticks.map(t => t.label)};
        }""")
        assert chart["speedAxis"] == "y", chart
        summary = page.locator(".summary_elevation")
        if kind in ("running", "short", "missing"):
            expected = "—" if kind == "missing" else "0 m" if kind == "short" else "187 ft" if imperial else "57 m"
            assert summary.is_visible() and summary.inner_text() == expected
            assert not page.locator(".summary_resistance_avg").is_visible()
            assert summary.evaluate("(el) => el.closest(\"td\").cellIndex === document.querySelector(\".summary_distance\").cellIndex && el.closest(\"tr\").rowIndex === document.querySelector(\".summary_distance\").closest(\"tr\").rowIndex + 2")
            assert page.locator("table[background] tr").count() == 8
            assert summary.evaluate("""el => {
                const expected = getComputedStyle(document.querySelector('.summary_watts_avg'));
                const actual = getComputedStyle(el);
                return actual.color === expected.color && actual.fontSize === expected.fontSize &&
                       actual.fontWeight === expected.fontWeight;
            }"""), "Elevation must use the same readable theme style as other summary values"
            if kind == "missing":
                assert not chart["gradeVisible"] and all(x is None for x in chart["values"]), chart
            else:
                assert chart["gradeAxis"] == "grade" and chart["gradeVisible"], chart
                assert chart["values"] == [x.get("inclination") for x in data]
                import re
                assert chart["ticks"] and all(re.fullmatch(r"-?\d+\.\d%", x) for x in chart["ticks"]), chart
                if kind == "running":
                    assert chart["min"] <= -5 and chart["max"] >= 10, chart
        else:
            assert not summary.is_visible()
            assert page.locator("table[background] tr").count() == 8
            if kind in ("cycling", "rowing"):
                assert page.locator(".summary_resistance_avg").is_visible()
                assert page.locator(".summary_resistance_avg").inner_text() == "10 lvl"
                assert page.locator(".summary_resistance_avg").evaluate("""el => getComputedStyle(el).color === getComputedStyle(document.querySelector('.summary_watts_avg')).color""")
            assert not chart["gradeVisible"], chart
            assert all(x is None for x in chart["values"])
        expected_speed = 7.2 * (0.621371 if imperial else 1)
        assert abs(chart["speed"][30] - expected_speed) < 0.00001
        assert not errors, errors
        page.locator("table[background]").screenshot(path=str(OUT / (name + "-summary.png")))
        page.locator('[data-history-chart="speedInclination"]').screenshot(path=str(OUT / (name + "-chart.png")))
        print(name + ": passed")
    finally:
        page.screenshot(path=str(OUT / (name + "-page.png")), full_page=True)
        page.close()

server = ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=WEB))
threading.Thread(target=server.serve_forever, daemon=True).start()
try:
    with sync_playwright() as p:
        browser = p.chromium.launch()
        url = f"http://127.0.0.1:{server.server_port}/previewchart/chart.htm"
        for kind, imperial, modern, light in [("running", False, False, False), ("running", True, False, False),
                                        ("running", False, True, False), ("running", False, True, True),
                                        ("short", False, True, True), ("missing", False, True, True),
                                        ("cycling", False, False, False), ("cycling", False, True, True),
                                        ("rowing", False, True, True)]:
            check(browser, url, kind, imperial, modern, light)
        browser.close()
finally:
    server.shutdown()
