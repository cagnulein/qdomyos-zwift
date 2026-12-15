"""Capture actual simulator display streams; video errors never replace matrix errors."""
import json
import os
from pathlib import Path
import signal
import subprocess
import time


class SimulatorVideos:
    def __init__(self, udid, directory, duo=True):
        self.udid = udid
        self.directory = Path(directory)
        self.directory.mkdir(parents=True, exist_ok=True)
        self.duo = duo
        self.processes = []
        self.errors = []
        self.records = []

    def start(self):
        try:
            if self.duo:
                # Match the pinned duoctl display selection, but discover both
                # physical panels (including the inactive panel) independently.
                cmd = ["xcrun", "devicectl", "device", "info", "displays",
                       "-d", self.udid, "--json-output", "-"]
                p = subprocess.run(cmd, capture_output=True, text=True, timeout=30, check=True)
                (self.directory / "video-displays.json").write_text(p.stdout)
                panels = [d for d in json.loads(p.stdout)["result"]["displays"]
                          if d.get("name", "").startswith("LCD")]
                if len(panels) != 2 or len({d["displayId"] for d in panels}) != 2:
                    raise RuntimeError(f"expected exactly two physical LCDs: {panels}")
                if sum(bool(d.get("primary")) for d in panels) != 1:
                    raise RuntimeError(f"cover/inner identity ambiguous: {panels}")
                displays = [("cover" if d.get("primary") else "inner", d["displayId"]) for d in panels]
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
