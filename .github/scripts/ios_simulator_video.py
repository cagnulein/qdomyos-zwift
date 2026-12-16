"""Capture actual simulator display streams; video errors never replace matrix errors."""
import json
import os
from pathlib import Path
import signal
import subprocess
import time


def instrument_display_inventory(controller):
    """Reuse the pinned controller's successful CoreDevice query, never re-query for video."""
    controller = Path(controller)
    source = controller.read_text()
    anchor = '    return [d for d in data["result"]["displays"] if d.get("name", "").startswith("LCD")]'
    replacement = '''    inventory = os.environ.get("QZ_DUO_DISPLAY_INVENTORY")
    if inventory:
        target = Path(inventory)
        temp = target.with_name(target.name + ".tmp")
        temp.write_text(json.dumps({"udid": udid, "displays": data["result"]["displays"]}))
        temp.replace(target)
''' + anchor
    if source.count(anchor) != 1 or "QZ_DUO_DISPLAY_INVENTORY" in source:
        raise RuntimeError("pinned duoctl inventory hook mismatch")
    updated = source.replace(anchor, replacement)
    compile(updated, str(controller), "exec")
    controller.write_text(updated)


def ordinary_device_candidates(runtime_list, device_types, runtime_id):
    """Only explicit Face ID iPhones; prefer devices advertised by the exact runtime."""
    runtime = next((r for r in runtime_list["runtimes"]
                    if r["identifier"] == runtime_id and r.get("isAvailable")), None)
    if runtime is None:
        raise RuntimeError(f"required runtime unavailable: {runtime_id}")
    installed = {d["identifier"] for d in device_types["devicetypes"]}
    supported = runtime.get("supportedDeviceTypes")
    if supported:
        supported_ids = {d["identifier"] if isinstance(d, dict) else d for d in supported}
        installed &= supported_ids
    names = ("iPhone-18-Pro", "iPhone-18-Pro-Max", "iPhone-18", "iPhone-17",
             "iPhone-17-Pro", "iPhone-17-Pro-Max", "iPhone-16", "iPhone-16-Pro",
             "iPhone-16-Pro-Max", "iPhone-16-Plus")
    return [f"com.apple.CoreSimulator.SimDeviceType.{name}" for name in names
            if f"com.apple.CoreSimulator.SimDeviceType.{name}" in installed]


class SimulatorVideos:
    def __init__(self, udid, directory, duo=True):
        self.udid = udid
        self.directory = Path(directory)
        self.directory.mkdir(parents=True, exist_ok=True)
        self.duo = duo
        self.processes = []
        self.errors = []
        self.records = []

    def start(self, panel=None):
        try:
            if self.duo:
                # Inventory comes from the same successful controller query used
                # for real hinge/display assertions. No second CoreDevice process.
                source = Path(os.environ["QZ_DUO_DISPLAY_INVENTORY"])
                data = json.loads(source.read_text())
                if data["udid"].upper() != self.udid.upper():
                    raise RuntimeError("video inventory belongs to another device")
                (self.directory / "video-displays.json").write_text(json.dumps(data, indent=2))
                panels = [d for d in data["displays"] if d.get("name", "").startswith("LCD")]
                if len(panels) != 2 or len({d["displayId"] for d in panels}) != 2:
                    raise RuntimeError(f"expected exactly two physical LCDs: {panels}")
                if sum(bool(d.get("primary")) for d in panels) != 1:
                    raise RuntimeError(f"cover/inner identity ambiguous: {panels}")
                if panel not in ("cover", "inner"):
                    raise RuntimeError("Duo recording must select one panel at a time")
                selected = [d for d in panels if ("cover" if d.get("primary") else "inner") == panel]
                if len(selected) != 1 or not selected[0].get("active"):
                    raise RuntimeError(f"requested recording panel is not uniquely active: {panel}")
                displays = [(panel, selected[0]["displayId"])]
            else:
                displays = [("screen", None)]
            for panel, display in displays:
                target = self.directory / f"{panel}.mp4"
                cmd = ["xcrun", "simctl", "io", self.udid, "recordVideo", "--codec=h264"]
                if display is not None:
                    cmd.append(f"--display={display}")
                cmd.append(str(target))
                log = (self.directory / f"{panel}-video.log").open("w")
                try:
                    proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT,
                                            start_new_session=True)
                except Exception:
                    log.close()
                    raise
                record = {"panel": panel, "displayId": display, "command": cmd,
                          "startTime": time.time()}
                self.records.append(record)
                self.processes.append((proc, log, target, record))
        except Exception as exc:
            self.errors.append(f"video start: {exc}")

    def stop(self):
        # Signal all encoders first so one panel's finalization cannot delay the other.
        for proc, log, target, record in self.processes:
            if proc.poll() is None:
                try:
                    os.killpg(proc.pid, signal.SIGINT)
                except ProcessLookupError:
                    pass
            else:
                self.errors.append(f"{record['panel']}: recorder exited before stop")
        for proc, log, target, record in self.processes:
            try:
                try:
                    proc.wait(timeout=30)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait(timeout=10)
                    self.errors.append(f"{record['panel']}: recorder did not finalize")
                record.update(endTime=time.time(), exitCode=proc.returncode,
                              bytes=target.stat().st_size if target.is_file() else 0)
                if proc.returncode not in (0, 130, -signal.SIGINT):
                    self.errors.append(f"{record['panel']}: recordVideo exit {proc.returncode}")
                if record["bytes"] == 0:
                    self.errors.append(f"{record['panel']}: missing video")
            except Exception as exc:
                self.errors.append(f"{record['panel']}: video finalization: {exc}")
            finally:
                log.close()
        (self.directory / "videos.json").write_text(json.dumps(
            {"records": self.records, "errors": self.errors}, indent=2) + "\n")
        return list(self.errors)
