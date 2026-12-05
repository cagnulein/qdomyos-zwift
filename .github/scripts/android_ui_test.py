#!/usr/bin/env python3
"""Native Android visual comparison harness. Only use on disposable emulators."""
import argparse
from contextlib import contextmanager
import importlib
import json
from pathlib import Path
import math
import subprocess
import time
import urllib.request
import xml.etree.ElementTree as ET

PKG = "org.cagnulen.qdomyoszwift"
LOWER = "abcdefghijklmnopqrstuvwxyz"
DIGITS = "0123456789"
SAFE_NAME = LOWER + LOWER.upper() + DIGITS + "_-"

def valid_name(value):
    return isinstance(value, str) and 0 < len(value) <= 64 and all(c in SAFE_NAME for c in value)

def valid_scenario(value):
    return valid_name(value) and value[0] in LOWER and all(c in LOWER + DIGITS + "_" for c in value)

def bounds_coordinates(value):
    if not value.startswith("[") or not value.endswith("]") or value.count("][") != 1:
        return []
    parts = value[1:-1].replace("][", ",").split(",")
    if len(parts) != 4 or not all(p.isascii() and p.lstrip("-").isdigit() and p.count("-") <= 1 for p in parts):
        return []
    return [int(p) for p in parts]

def checked_font_scale(value):
    scale = float(value)
    if not math.isfinite(scale) or not 0.5 <= scale <= 3.0:
        raise ValueError("Font scale must be between 0.5 and 3.0")
    return scale

def adb(*args, check=True, timeout=30):
    p = subprocess.run(["adb", *map(str, args)], capture_output=True, timeout=timeout)
    if check and p.returncode:
        raise RuntimeError(f"adb {args}: {p.stderr.decode(errors='replace')}")
    return p.stdout

def shell(*args, **kwargs):
    return adb("shell", *args, **kwargs).decode(errors="replace").strip()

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

def require_emulator():
    devices = [line.split()[0] for line in adb("devices").decode().splitlines()[1:] if line.endswith("\tdevice")]
    if len(devices) != 1 or not devices[0].startswith("emulator-") or shell("getprop", "ro.kernel.qemu") != "1":
        raise RuntimeError("Requires exactly one disposable Android emulator; refusing to reset a physical device")

class AndroidUI:
    def __init__(self, variant, out, size):
        self.variant, self.out, self.size = variant, out, size
        out.mkdir(parents=True, exist_ok=True)
        self.record_started = None
        self.checkpoints = []

    def shot(self, name):
        if not valid_name(name):
            raise ValueError("Invalid screenshot/checkpoint name")
        if self.record_started is not None and any(p["name"] == name for p in self.checkpoints):
            raise ValueError(f"Duplicate recording checkpoint: {name}")
        captured = time.monotonic()
        data = adb("exec-out", "screencap", "-p")
        if not data.startswith(b"\x89PNG\r\n\x1a\n"):
            raise RuntimeError("Invalid native screenshot")
        (self.out / f"{self.variant}-{name}.png").write_bytes(data)
        if self.record_started is not None:
            self.checkpoints.append({"name": name, "seconds": (captured + time.monotonic()) / 2 - self.record_started})

    def tree(self):
        shell("uiautomator", "dump", "/sdcard/qz-ui.xml", timeout=15)
        xml = shell("cat", "/sdcard/qz-ui.xml")
        (self.out / f"{self.variant}-last-ui.xml").write_text(xml)
        return ET.fromstring(xml)

    def node_point(self, match):
        for node in self.tree().iter("node"):
            if not any(match(node.get(k, "")) for k in ("text", "content-desc")):
                continue
            c = bounds_coordinates(node.get("bounds", ""))
            if len(c) == 4 and c[2] > c[0] and c[3] > c[1]:
                return (c[0]+c[2])//2, (c[1]+c[3])//2
        return None

    def tap(self, match, label, timeout=30):
        x,y = wait_for(lambda: self.node_point(match), label, timeout)
        shell("input", "tap", x, y)
        time.sleep(1)

    def install(self, apk, density, font_scale=1.0):
        require_emulator()
        adb("uninstall", PKG, check=False)
        adb("install", "--no-streaming", apk, timeout=120)
        for perm in ("ACCESS_FINE_LOCATION", "ACCESS_COARSE_LOCATION", "BLUETOOTH_ADVERTISE",
                     "BLUETOOTH_CONNECT", "BLUETOOTH_SCAN", "READ_EXTERNAL_STORAGE",
                     "WRITE_EXTERNAL_STORAGE", "POST_NOTIFICATIONS"):
            shell("pm", "grant", PKG, "android.permission."+perm, check=False)
        for op in ("MANAGE_EXTERNAL_STORAGE", "SYSTEM_ALERT_WINDOW", "WRITE_SETTINGS"):
            shell("appops", "set", PKG, op, "allow", check=False)
        shell("cmd", "location", "set-location-enabled", "true", check=False)
        shell("settings", "put", "global", "hide_error_dialogs", 1)
        shell("settings", "put", "system", "accelerometer_rotation", 0)
        shell("settings", "put", "system", "user_rotation", 0)
        shell("wm", "size", self.size)
        shell("wm", "density", density)
        self.set_font_scale(font_scale)
        shell("rm", "-rf", "/sdcard/Documents/QZ")
        adb("logcat", "-c", check=False)

    def set_font_scale(self, value):
        scale = checked_font_scale(value)
        shell("settings", "put", "system", "font_scale", scale)
        actual = float(shell("settings", "get", "system", "font_scale"))
        if abs(actual - scale) > 0.001:
            raise RuntimeError(f"Android font scale {actual}, expected {scale}")
        (self.out / f"{self.variant}-device.json").write_text(json.dumps({
            "font_scale": actual, "api": shell("getprop", "ro.build.version.sdk"),
            "size": shell("wm", "size"), "density": shell("wm", "density")
        }, indent=2))

    def configure(self, config_text):
        config = self.out / f"{self.variant}.conf"
        config.write_text(config_text)
        adb("push", config, "/data/local/tmp/qz-ui.conf")
        shell(f"run-as {PKG} mkdir -p 'files/.config/Roberto Viola'")
        shell(f"run-as {PKG} cp /data/local/tmp/qz-ui.conf 'files/.config/Roberto Viola/qDomyos-Zwift.conf'")
        shell("rm", "-f", "/data/local/tmp/qz-ui.conf")

    def launch(self):
        shell("am", "start", "-W", "-n", PKG+"/"+PKG+".CustomQtActivity", timeout=90)
        wait_for(lambda: shell("pidof", PKG, check=False), "app process")
        time.sleep(15)
        for _ in range(5):
            if any(PKG in line for line in shell("dumpsys", "window").splitlines() if "mCurrentFocus" in line):
                return
            shell("input", "keyevent", "KEYCODE_BACK")
            time.sleep(3)
        raise RuntimeError("QZ never gained focus")

    @contextmanager
    def record(self):
        remote = "/sdcard/qz-ui-comparison.mp4"
        shell("rm", "-f", remote)
        self.checkpoints = []
        self.record_started = time.monotonic()
        proc = subprocess.Popen(["adb", "shell", "screenrecord", "--size", self.size,
                                 "--time-limit", "180", remote], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        try:
            time.sleep(2)
            if proc.poll() is not None:
                raise RuntimeError("screenrecord failed to start")
            yield
        finally:
            self.record_started = None
            (self.out / f"{self.variant}-checkpoints.json").write_text(json.dumps(self.checkpoints, indent=2))
            expired = proc.poll() is not None
            shell("pkill", "-INT", "screenrecord", check=False)
            try:
                proc.wait(timeout=15)
            except subprocess.TimeoutExpired:
                proc.terminate()
                proc.wait(timeout=5)
            path = self.out / f"{self.variant}.mp4"
            adb("pull", remote, path, timeout=45)
            shell("rm", "-f", remote, check=False)
            if expired or not path.is_file() or path.stat().st_size == 0:
                raise RuntimeError("Recording expired or is missing; shorten the scenario")

    @contextmanager
    def webview(self, url_fragment):
        import websocket
        pid = shell("pidof", PKG).split()[0]
        port = adb("forward", "tcp:0", "localabstract:webview_devtools_remote_"+pid).decode().strip()
        try:
            def target():
                with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=3) as response:
                    targets = json.load(response)
                return next((t["webSocketDebuggerUrl"] for t in targets if url_fragment in t.get("url","")), None)
            ws = websocket.create_connection(wait_for(target, "native WebView target", 45), timeout=15, suppress_origin=True)
            try:
                yield ws
            finally:
                ws.close()
        finally:
            adb("forward", "--remove", "tcp:"+port, check=False)

    @staticmethod
    def evaluate(ws, expression):
        ws.send(json.dumps({"id":1, "method":"Runtime.evaluate", "params":{
            "expression":expression, "returnByValue":True, "awaitPromise":True}}))
        while True:
            reply = json.loads(ws.recv())
            if reply.get("id") == 1:
                if "exceptionDetails" in reply.get("result", {}) or "error" in reply:
                    raise RuntimeError(str(reply))
                return reply["result"]["result"].get("value")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scenario", required=True)
    parser.add_argument("--before", required=True, type=Path)
    parser.add_argument("--after", required=True, type=Path)
    parser.add_argument("--fixtures", type=Path, default=Path("fit-fixtures"))
    parser.add_argument("--out", type=Path, default=Path("ui-evidence"))
    parser.add_argument("--size", default="720x1280")
    parser.add_argument("--density", type=int, default=320)
    parser.add_argument("--font-scale", type=checked_font_scale, default=1.0)
    args = parser.parse_args()
    if not valid_scenario(args.scenario):
        parser.error("Invalid scenario module name")
    require_emulator()
    scenario = importlib.import_module("ui_scenarios."+args.scenario)
    failures = []
    cases = list(scenario.cases(args.fixtures))
    if not cases:
        raise RuntimeError("Scenario did not define any cases")
    names = [name for name, _ in cases]
    if len(set(names)) != len(names) or not all(valid_name(n) for n in names):
        raise RuntimeError("Invalid or duplicate case name")
    for name, case in cases:
        for variant, apk in (("before", args.before), ("after", args.after)):
            ui = AndroidUI(variant, args.out / name, args.size)
            try:
                ui.install(apk, args.density, args.font_scale)
                scenario.prepare(ui, case)
                ui.launch()
                with ui.record():
                    scenario.run(ui, case)
                    ui.shot("final")
                    time.sleep(2)
            except Exception as exc:
                failures.append(f"{name}/{variant}: {exc}")
                try:
                    ui.shot("failure")
                except Exception:
                    pass
            finally:
                (ui.out / f"{variant}-logcat.txt").write_bytes(adb("logcat","-d",check=False,timeout=60))
    if not failures:
        try:
            scenario.compare(args.out)
        except Exception as exc:
            failures.append(f"comparison: {exc}")
    (args.out / "results.json").write_text(json.dumps({"scenario":args.scenario,"cases":names,"font_scale":args.font_scale,"failures":failures},indent=2))
    if failures:
        raise RuntimeError("\n".join(failures))

if __name__ == "__main__":
    main()
