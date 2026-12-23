#!/usr/bin/env python3
"""Screenshot the production preview HTML with baseline/candidate C++ fixture data.
Only the websocket transport is mocked. This is not a native Android capture.
"""
import json
import sys
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from playwright.sync_api import sync_playwright

WEB = Path(__file__).resolve().parents[1] / "src/inner_templates"
OUT = Path(sys.argv[2])
OUT.mkdir(parents=True, exist_ok=True)
fixtures = json.loads(Path(sys.argv[1]).read_text())
LIGHT = "#modern=1&dark=0&bg=%23eef2f3&surface=%23ffffff&text=%23181b1e&muted=%235b606a&accent=%235f40ba&outline=%23d4d7da"


class Handler(SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/i18n/i18n.js":
            self.path = "/i18n.js"
        return super().do_GET()


def check(browser, url, name, data):
    page = browser.new_page(viewport={"width": 412, "height": 780},
                            device_scale_factor=2, is_mobile=True, has_touch=True)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))

    def ws_handler(ws):
        def receive(raw):
            msg = json.loads(raw)["msg"]
            if msg == "webtranslations":
                ws.send(json.dumps({"msg": "R_webtranslations", "content": {}}))
            elif msg == "getworkoutpreview":
                ws.send(json.dumps({"msg": "R_workoutpreview", "content": data}))
        ws.on_message(receive)

    page.route_web_socket("**/workoutpreview-ws", ws_handler)
    try:
        page.goto(url)
        page.wait_for_function("""n => typeof Chart !== 'undefined' &&
            Object.values(Chart.instances).some(c =>
                c.data.datasets.some(d => d.label === 'Speed' && d.data.length === n))""",
            arg=data["points"], timeout=30000)
        page.evaluate("""() => Object.values(Chart.instances).forEach(c => c.update('none'))""")
        charts = page.evaluate("""() => Object.values(Chart.instances).flatMap(c =>
            c.data.datasets.map(d => ({label:d.label, points:d.data, max:c.scales.x.max})))""")
        speed = next(d for d in charts if d["label"] == "Speed")
        incline = next(d for d in charts if d["label"] == "Incline")
        assert speed["points"] == data["speed"], name
        assert incline["points"] == data["inclination"], name
        assert speed["max"] == data["points"] - 1, speed["max"]
        assert not errors, errors
        page.locator("#chart-container").screenshot(path=str(OUT / (name + ".png")))
        print(name + ": passed")
    finally:
        page.close()


server = ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=WEB))
threading.Thread(target=server.serve_forever, daemon=True).start()
try:
    with sync_playwright() as p:
        browser = p.chromium.launch()
        url = f"http://127.0.0.1:{server.server_port}/workoutpreview/preview.html"
        for name, data in fixtures.items():
            check(browser, url + LIGHT, name, data)
        browser.close()
finally:
    server.shutdown()
