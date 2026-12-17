#!/usr/bin/env python3
"""Compare raw AXe and independent XCTest foreground on the same live QZ.

Diagnostic only; does not replace or relax ios_duo_smoke.py. Uses the exact
previously archived app and the same clean TestBike preference setup.
"""
import json
import os
from pathlib import Path
import plistlib
import re
import subprocess
import sys
import time

import ios_duo_smoke as smoke

OUT = Path("foreground-evidence").resolve()
OUT.mkdir(exist_ok=True)
APP = Path(sys.argv[1]).resolve()
CONTROLLER = Path(sys.argv[2]).resolve()
PROJECT = Path(sys.argv[3]).resolve()
BUILD = OUT / "xctest-build"
RUNTIME = "com.apple.CoreSimulator.SimRuntime.iOS-27-1"


def command(directory, name, args, timeout):
    try:
        output = smoke.run(*args, timeout=timeout)
        (directory / (name + ".log")).write_text(output + "\n")
        return {"ok": True, "output": output}
    except Exception as exc:
        (directory / (name + ".log")).write_text(str(exc) + "\n")
        return {"ok": False, "error": str(exc)}


def main():
    info = plistlib.loads((APP / "Info.plist").read_bytes())
    smoke.DUO = CONTROLLER
    smoke.APP, smoke.BID, smoke.EXE = APP, info["CFBundleIdentifier"], info["CFBundleExecutable"]
    smoke.OUT = OUT
    smoke.instrument_controller()
    smoke.run("codesign", "--force", "--deep", "--sign", "-", APP, timeout=180)
    report = []
    for look, modern in (("classic", False), ("modern", True)):
        directory = OUT / look
        directory.mkdir(exist_ok=True)
        result = {"look": look}
        try:
            smoke.UDID = smoke.sim("create", "QZ-Foreground-" + look, "iPhone Duo", RUNTIME)
            uid = smoke.UDID
            smoke.sim("boot", uid)
            smoke.sim("bootstatus", uid, "-b", timeout=300)
            metadata = plistlib.loads((Path.home() / "Library/Developer/CoreSimulator/Devices" /
                                       uid / "device.plist").read_bytes())
            (directory / "device-identity.json").write_text(json.dumps(metadata, default=str, indent=2))
            if (str(metadata.get("UDID", "")).upper() != uid.upper()
                    or metadata.get("deviceType") != "com.apple.CoreSimulator.SimDeviceType.iPhone-Duo"
                    or metadata.get("runtime") != RUNTIME):
                raise RuntimeError("wrong device/runtime")
            os.environ["QZ_VERIFIED_DUO_UDID"] = uid
            # Build the independent runner before launching QZ. No QZ/Qt build.
            base = ["xcodebuild", "-project", PROJECT, "-scheme", "ForegroundProbe",
                    "-destination", "platform=iOS Simulator,id=" + uid,
                    "-derivedDataPath", BUILD, "-parallel-testing-enabled", "NO"]
            built = command(directory, "xctest-build", [*base, "build-for-testing"], 600)
            if not built["ok"]:
                raise RuntimeError("XCTest build failed")
            smoke.sim("install", uid, APP, timeout=300)
            data = Path(smoke.sim("get_app_container", uid, smoke.BID, "data", timeout=120))
            prefs = data / "Library/Preferences/com.robertoviola-cloud.qDomyos-Zwift.plist"
            prefs.parent.mkdir(parents=True, exist_ok=True)
            prefs.write_bytes(plistlib.dumps({"bluetooth_lastdevice_name": "TestBike",
                "applewatch_fakedevice": True, "log_debug": True,
                "ui_modern_new_install_checked": True, "ui_modern": modern}))
            if json.loads(smoke.duo("state")).get("activeScreen") != "cover":
                smoke.duo("close")
            smoke.duo("rotate", "portrait")
            smoke.check_state(json.loads(smoke.duo("state")), "closed", "portrait")
            os.environ["SIMCTL_CHILD_QZ_DUO_SMOKE"] = "1"
            launched = smoke.sim("launch", uid, smoke.BID)
            match = re.search(r":\s*(\d+)\s*$", launched)
            if not match:
                raise RuntimeError("QZ PID missing")
            pid = match.group(1)
            time.sleep(60)
            smoke.check_running(pid)
            smoke.duo("screenshot", directory / "before.png")
            # No AXe prior to the new XCTest observation. This distinguishes
            # a shared display service failure from an AXe-specific failure.
            os.environ["TEST_RUNNER_QZ_BUNDLE_ID"] = smoke.BID
            try:
                result["xctest"] = command(directory, "xctest", [
                    *base, "-resultBundlePath", directory / "foreground.xcresult",
                    "-only-testing:ForegroundProbe/ForegroundProbe/testExistingForeground",
                    "test-without-building"], 420)
            finally:
                os.environ.pop("TEST_RUNNER_QZ_BUNDLE_ID", None)
            smoke.check_running(pid)
            result["after_screenshot"] = command(directory, "after-screenshot",
                [sys.executable, CONTROLLER, "-d", uid, "screenshot", directory / "after.png"], 180)
            result["axe"] = command(directory, "axe", ["axe", "describe-ui", "--udid", uid], 90)
            result["after_state"] = json.loads(smoke.duo("state"))
            smoke.check_state(result["after_state"], "closed", "portrait")
            smoke.check_running(pid)
        except Exception as exc:
            result["error"] = str(exc)
        finally:
            report.append(result)
            (OUT / "results.json").write_text(json.dumps(report, indent=2) + "\n")
            if smoke.UDID:
                for action in ("shutdown", "delete"):
                    command(directory, action, ["xcrun", "simctl", action, smoke.UDID], 120)
            smoke.UDID = None
            os.environ.pop("QZ_VERIFIED_DUO_UDID", None)
    if len(report) != 2 or any("error" in row or not row.get("xctest", {}).get("ok")
                              or not row.get("after_screenshot", {}).get("ok") for row in report):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
