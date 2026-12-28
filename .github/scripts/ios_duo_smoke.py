#!/usr/bin/env python3
"""iPhone Duo launch/rotation smoke test; keep one app process across all poses per look."""
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import signal
import subprocess
import sys
import time
from ios_simulator_video import SimulatorVideos, instrument_display_inventory

VIDEO_ONLY = os.environ.get("QZ_DUO_VIDEO_ONLY") == "1"
OUT = Path("ios-test/duo-video" if VIDEO_ONLY else "ios-test/duo").resolve()
OUT.mkdir(parents=True, exist_ok=True)
ORIENTATIONS = ("portrait", "landscape", "portrait-upside-down", "landscape-flipped")
CASES = []
ERRORS = []
UDID = None
DUO = None
APP = None
BID = None
EXE = None
DIAGNOSTICS = Path.home() / "Library/Logs/DiagnosticReports"


def run(*args, timeout=90):
    args = [str(arg) for arg in args]
    print("+", " ".join(args), flush=True)
    # Kill the controller's host-side process group before a retry, so stale
    # xcrun/devicectl children cannot contend for the same simulator.
    with subprocess.Popen(args, text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, start_new_session=True) as process:
        try:
            stdout, stderr = process.communicate(timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            stdout, stderr = process.communicate()
            raise RuntimeError(f"timeout {timeout}s: {' '.join(args)}\n{stdout}\n{stderr}") from exc
        if stderr:
            print(stderr, file=sys.stderr, end="", flush=True)
        if process.returncode:
            raise RuntimeError(f"exit {process.returncode}: {' '.join(args)}\n{stdout}\n{stderr}")
        return stdout.strip()


def sim(*args, timeout=90):
    return run("xcrun", "simctl", *args, timeout=timeout)


def duo(*args):
    # Retry only transient controller operations; the actual posture,
    # orientation, process and screenshot checks are unchanged.
    attempts = 3 if args[0] in ("state", "rotate", "elements", "close", "open") else 1
    for attempt in range(attempts):
        try:
            result = run(sys.executable, DUO, "-d", UDID, *args, timeout=180)
            if args[0] == "state":
                state = json.loads(result)
                if (state.get("udid") != UDID
                        or not isinstance(state.get("hingeAngle"), (float, int))
                        or state.get("activeScreen") not in ("cover", "inner")):
                    raise RuntimeError(f"incomplete controller state: {state}")
            return result
        except (RuntimeError, subprocess.TimeoutExpired) as exc:
            if attempt + 1 == attempts:
                raise
            print(f"retry {args[0]}: {exc}", flush=True)
            time.sleep(3)


def instrument_controller():
    """Instrument the pinned upstream script; keep all real display/hinge reads."""
    original = DUO.read_text()
    instrumented = original
    replacements = (
        ('    result = subprocess.run(args, capture_output=capture, text=True)',
         '    print("duoctl subprocess:", " ".join(args), file=sys.stderr, flush=True)\n'
         '    try:\n'
         '        result = subprocess.run(args, capture_output=capture, text=True, timeout=45)\n'
         '    except subprocess.TimeoutExpired as exc:\n'
         '        print(f"duoctl subprocess timeout: {args!r}", file=sys.stderr, flush=True)\n'
         '        raise DuoError(f"subprocess timed out after 45s: {args!r}") from exc'),
        ('        if active_display(udid).get("currentOrientation") == target:\n'
         '            return',
         '        observed = active_display(udid).get("currentOrientation")\n'
         '        print(f"duoctl rotate: device={device_orientation} requested={target} observed={observed}", file=sys.stderr, flush=True)\n'
         '        if observed == target:\n'
         '            return'),
    )
    # Poll the actual display after each injected orientation, rather than
    # assuming UIKit has completed the transition after a fixed 600 ms.
    replacements += (
        ('        observed = active_display(udid).get("currentOrientation")\n',
         '        time.sleep(1.5)\n'
         '        observed = active_display(udid).get("currentOrientation")\n'),
    )
    # The cover rejects pud after a landscape injection in the observed run.
    # Approach the requested rotation from upright, not from landscape-right.
    # Keep the actual display readback as the sole success criterion.
    replacements += (
        ('    for device_orientation in DEVICE_ORIENTATIONS:\n',
         '    candidates = DEVICE_ORIENTATIONS\n'
         '    if target == "rot180" and active_display(udid).get("primary"):\n'
         '        candidates = ["portrait", "pud", "landscape-left", "landscape-right", "pud"]\n'
         '    for device_orientation in candidates:\n'),
    )
    # The harness creates and boots the exact Duo UUID itself. Validate it
    # once using the upstream lookup, then avoid global simulator enumeration
    # on every AX/display/hinge operation. Actual state reads remain mandatory.
    replacements += (
        ('    duos = booted_duos()\n    if requested:', 
         '    verified = os.environ.get("QZ_VERIFIED_DUO_UDID")\n'
         '    if verified and requested == verified:\n'
         '        return verified\n'
         '    duos = booted_duos()\n    if requested:'),
    )
    for before, after in replacements:
        if instrumented.count(before) != 1:
            raise RuntimeError("pinned duoctl source changed; cannot instrument safely")
        instrumented = instrumented.replace(before, after)
    if "import os\n" not in instrumented:
        instrumented = instrumented.replace("import json\n", "import json\nimport os\n", 1)
    compile(instrumented, str(DUO), "exec")
    DUO.write_text(instrumented)
    (OUT / "duoctl-instrumented.py").write_text(instrumented)


def check_running(pid):
    run("ps", "-p", pid)


def ensure_foreground(look_dir, name, pid):
    # A running PID is insufficient: SpringBoard can display QZ's switcher
    # snapshot, and a notification prompt can arrive after initial launch.
    for attempt in range(4):
        check_running(pid)
        try:
            elements = json.loads(duo("elements"))
        except RuntimeError as exc:
            if "screens changed" not in str(exc) or attempt == 3:
                raise
            # Reacquire the actual active display and app after a fold.
            # Do not relaunch during a changing accessibility hierarchy.
            # Wait for the display to settle, then read the live tree again.
            time.sleep(5)
            continue
        (look_dir / f"{name}-ax-{attempt}.json").write_text(json.dumps(elements, indent=2) + "\n")
        labels = {e.get("label") for e in elements}
        if "Allow" in labels and any("notification" in str(label).lower() for label in labels):
            try:
                run("axe", "tap", "--udid", UDID, "--label", "Allow")
            except RuntimeError as exc:
                if "input was refused" not in str(exc):
                    raise
                # The AX snapshot may have become stale as the alert vanished.
                # Re-read it; never count a refused tap as foreground success.
                print(f"notification tap refused; reacquiring AX: {exc}", flush=True)
            time.sleep(2)
            continue
        cards = [e for e in elements if str(e.get("identifier") or "").startswith("card:" + BID + ":")]
        if cards:
            duo("tap", "--id", cards[0]["identifier"])
            time.sleep(2)
            continue
        apps = {e.get("label") for e in elements if e.get("type") == "Application"}
        if EXE in apps and "QZ Fitness" in labels and {"Pause", "Stop"} <= labels:
            return
        time.sleep(3)
    raise RuntimeError(f"{name}: QZ foreground / unobstructed controls not verified")


def check_state(state, pose, orientation):
    expected_screen, angle = ("cover", 0) if pose == "closed" else ("inner", 180)
    if (state.get("activeScreen") != expected_screen
            or not isinstance(state.get("hingeAngle"), (float, int))
            or abs(state["hingeAngle"] - angle) > 3
            or state.get("orientation") != orientation):
        raise RuntimeError(f"requested {pose}/{orientation}, got {state}")
    size = state.get("sizePoints", [])
    if len(size) != 2 or min(size) <= 0:
        raise RuntimeError(f"invalid display size: {state}")


def collect(look_dir, data, since):
    try:
        if data and data.exists():
            logs = look_dir / "debug"
            logs.mkdir(exist_ok=True)
            for i, log in enumerate(data.rglob("debug-*.log")):
                shutil.copy2(log, logs / f"{i}-{log.name}")
            with (look_dir / "qml-warnings.txt").open("w") as warnings:
                for log in sorted(logs.glob("*.log")):
                    for line in log.read_text(errors="replace").splitlines():
                        if "qrc:/" in line:
                            warnings.write(line + "\n")
        if EXE and DIAGNOSTICS.exists():
            for report in DIAGNOSTICS.glob(f"{EXE}*"):
                if report.is_file() and report.stat().st_mtime >= since:
                    shutil.copy2(report, look_dir / report.name)
                    if report.suffix in (".ips", ".crash"):
                        ERRORS.append(f"{look_dir.name}: crash report {report.name}")
    except Exception as exc:
        ERRORS.append(f"{look_dir.name}: evidence collection: {exc}")


def checkpoint():
    report = {"expected": 16, "passed": sum(c["result"] == "passed" for c in CASES),
              "cases": CASES, "errors": ERRORS}
    temporary = OUT / "results.tmp"
    temporary.write_text(json.dumps(report, indent=2) + "\n")
    temporary.replace(OUT / "results.json")


def record_video_sweep(look, look_dir, pid):
    """Separate evidence run: never use recordVideo concurrently with AXe or screenshot.

    A single recorder per simulator is a measured CoreSimulator restriction (errno 16).
    The strict screenshot/AXe matrix runs independently in its original job.
    """
    for pose, panel, transition in (("closed", "cover", "open"), ("open", "inner", "close")):
        state = json.loads(duo("state"))
        check_state(state, pose, state.get("orientation"))
        ensure_foreground(look_dir, pose + "-video-before", pid)
        recorder = SimulatorVideos(UDID, look_dir / "video" / pose)
        recorder.start(panel)
        try:
            for orientation in ORIENTATIONS:
                name = pose + "-" + orientation
                record = {"look": look, "pose": pose, "orientation": orientation}
                try:
                    check_running(pid)
                    duo("rotate", orientation)
                    time.sleep(3)
                    observed = json.loads(duo("state"))
                    (look_dir / f"{name}.json").write_text(json.dumps(observed, indent=2) + "\n")
                    check_state(observed, pose, orientation)
                    check_running(pid)
                    record["result"] = "passed"
                except Exception as exc:
                    record.update(result="failed", error=str(exc))
                    ERRORS.append(f"{look}/{name}: {exc}")
                    try:
                        (look_dir / f"{name}-failed-state.json").write_text(duo("state") + "\n")
                    except Exception as state_error:
                        ERRORS.append(f"{look}/{name}: state: {state_error}")
                CASES.append(record)
                checkpoint()
            # Record the outgoing physical panel during the actual transition.
            duo(transition)
            time.sleep(3)
            observed = json.loads(duo("state"))
            next_pose = "open" if transition == "open" else "closed"
            check_state(observed, next_pose, observed.get("orientation"))
            (look_dir / f"{pose}-transition-state.json").write_text(json.dumps(observed, indent=2) + "\n")
            check_running(pid)
        finally:
            ERRORS.extend(f"{look}/{pose}: {error}" for error in recorder.stop())
        ensure_foreground(look_dir, pose + "-video-after", pid)

    # After the closing transition, also record the receiving cover returning upright.
    check_state(json.loads(duo("state")), "closed", json.loads(duo("state"))["orientation"])
    recorder = SimulatorVideos(UDID, look_dir / "video" / "return-closed")
    recorder.start("cover")
    try:
        duo("rotate", "portrait")
        time.sleep(3)
        check_state(json.loads(duo("state")), "closed", "portrait")
        check_running(pid)
    finally:
        ERRORS.extend(f"{look}/return-closed: {error}" for error in recorder.stop())
    ensure_foreground(look_dir, "return-closed-video-after", pid)
    check_state(json.loads(duo("state")), "closed", "portrait")
    duo("screenshot", look_dir / "return-closed.png")
    run(OUT / "check-screenshot", look_dir / "return-closed.png")


def test_look(look, modern):
    look_dir = OUT / look
    look_dir.mkdir(exist_ok=True)
    os.environ['QZ_DUO_DISPLAY_INVENTORY'] = str(look_dir / 'display-inventory.json')
    global UDID
    data = None
    since = time.time()
    try:
        # Each look gets a clean data container, with the same first-launch setup
        # as ios_simulator_start_test.sh. No real bike or user account is needed.
        UDID = sim("create", f"QZ-CI-Duo-{look}", "iPhone Duo",
                   "com.apple.CoreSimulator.SimRuntime.iOS-27-1")
        sim("boot", UDID)
        sim("bootstatus", UDID, "-b", timeout=300)
        os.environ.pop("QZ_VERIFIED_DUO_UDID", None)
        # Verify the exact booted device separately from the display service.
        # The first display query can hang while CoreDevice registers a new
        # simulator; enable the UUID shortcut only after independent identity.
        # bootstatus above verifies the exact UUID is booted. Read its own
        # CoreSimulator metadata instead of enumerating all booted devices,
        # which can deadlock after the preceding look is deleted.
        metadata_path = Path.home() / "Library/Developer/CoreSimulator/Devices" / UDID / "device.plist"
        with metadata_path.open("rb") as file:
            metadata = plistlib.load(file)
        (look_dir / "device-identity.json").write_text(json.dumps(metadata, default=str, indent=2))
        if (str(metadata.get("UDID", "")).upper() != UDID.upper()
                or metadata.get("deviceType") != "com.apple.CoreSimulator.SimDeviceType.iPhone-Duo"
                or metadata.get("runtime") != "com.apple.CoreSimulator.SimRuntime.iOS-27-1"):
            raise RuntimeError(f"booted Duo identity not verified: {metadata}")
        os.environ["QZ_VERIFIED_DUO_UDID"] = UDID
        # The state command still validates real hinge and active display.
        json.loads(duo("state"))
        sim("install", UDID, APP, timeout=300)
        # CoreSimulator can report installation success before the data
        # container service responds. Retry the actual lookup, not the test.
        for attempt in range(3):
            try:
                data = Path(sim("get_app_container", UDID, BID, "data", timeout=120))
                if not data.is_dir():
                    raise RuntimeError(f"missing app data container: {data}")
                break
            except (RuntimeError, subprocess.TimeoutExpired) as exc:
                if attempt == 2:
                    raise
                print(f"retry get_app_container: {exc}", flush=True)
                time.sleep(5)
        prefs = data / "Library/Preferences/com.robertoviola-cloud.qDomyos-Zwift.plist"
        prefs.parent.mkdir(parents=True, exist_ok=True)
        with prefs.open("wb") as file:
            plistlib.dump({"bluetooth_lastdevice_name": "TestBike",
                           "applewatch_fakedevice": True, "log_debug": True,
                           "ui_modern_new_install_checked": True,
                           "ui_modern": modern}, file)
        # Avoid issuing a redundant hinge command to a freshly booted cover.
        if json.loads(duo("state")).get("activeScreen") != "cover":
            duo("close")
        duo("rotate", "portrait")
        os.environ["SIMCTL_CHILD_QZ_DUO_SMOKE"] = "1"
        launched = sim("launch", f"--stdout={look_dir / 'stdout.txt'}",
                       f"--stderr={look_dir / 'stderr.txt'}", UDID, BID)
        match = re.search(r":\s*(\d+)\s*$", launched)
        if not match:
            raise RuntimeError(f"cannot identify QZ PID: {launched}")
        pid = match.group(1)
        time.sleep(60)  # allow first launch and the system notification prompt
        duo("screenshot", look_dir / "first-launch.png")
        ensure_foreground(look_dir, "launch", pid)
        if VIDEO_ONLY:
            record_video_sweep(look, look_dir, pid)
            return
        # Keep QZ running during the fold transition and all rotations. Run
        # the closing transition too, after testing the eight combinations.
        for pose in ("closed", "open"):
            for orientation in ORIENTATIONS:
                name = f"{pose}-{orientation}"
                record = {"look": look, "pose": pose, "orientation": orientation}
                try:
                    if json.loads(duo("state")).get("activeScreen") != ("cover" if pose == "closed" else "inner"):
                        duo("close" if pose == "closed" else "open")
                    # Read back the completed hinge transition before asking AXe
                    # to enumerate a potentially changing display hierarchy.
                    state = json.loads(duo("state"))
                    check_state(state, pose, state.get("orientation"))
                    ensure_foreground(look_dir, name + "-before-rotate", pid)
                    try:
                        duo("rotate", orientation)
                    except (RuntimeError, subprocess.TimeoutExpired):
                        # Preserve the rotation failure even when evidence capture fails.
                        try:
                            (look_dir / f"{name}-failed-state.json").write_text(duo("state") + "\n")
                        except Exception as evidence_error:
                            print(f"rotation failure state: {evidence_error}", flush=True)
                        try:
                            duo("screenshot", look_dir / f"{name}-failed.png")
                        except Exception as evidence_error:
                            print(f"rotation failure screenshot: {evidence_error}", flush=True)
                        raise
                    time.sleep(3)
                    ensure_foreground(look_dir, name + "-before-capture", pid)
                    state = json.loads(duo("state"))
                    (look_dir / f"{name}.json").write_text(json.dumps(state, indent=2) + "\n")
                    check_state(state, pose, orientation)
                    screenshot = look_dir / f"{name}.png"
                    duo("screenshot", screenshot)
                    # Reject empty/blank screenshots; screenshots remain visual
                    # evidence, not an automated assertion of all safe-area geometry.
                    run(OUT / "check-screenshot", screenshot)
                    ensure_foreground(look_dir, name + "-after-capture", pid)
                    check_state(json.loads(duo("state")), pose, orientation)
                    record["result"] = "passed"
                except Exception as exc:
                    record.update(result="failed", error=str(exc))
                    ERRORS.append(f"{look}/{name}: {exc}")
                CASES.append(record)
                checkpoint()
        duo("close")
        duo("rotate", "portrait")
        time.sleep(3)
        check_state(json.loads(duo("state")), "closed", "portrait")
        ensure_foreground(look_dir, "return-closed-before", pid)
        check_state(json.loads(duo("state")), "closed", "portrait")
        duo("screenshot", look_dir / "return-closed.png")
        run(OUT / "check-screenshot", look_dir / "return-closed.png")
        ensure_foreground(look_dir, "return-closed-after", pid)
        check_state(json.loads(duo("state")), "closed", "portrait")
    except Exception as exc:
        ERRORS.append(f"{look}: {exc}")
    finally:
        try:
            sim("terminate", UDID, BID)
        except Exception as exc:
            print(f"terminate: {exc}")
        collect(look_dir, data, since)
        try:
            sim("uninstall", UDID, BID, timeout=300)
        except Exception as exc:
            ERRORS.append(f"{look}: uninstall: {exc}")
        if UDID:
            for command in ("shutdown", "delete"):
                try:
                    sim(command, UDID, timeout=120)
                except Exception as exc:
                    ERRORS.append(f"{look}: simulator {command}: {exc}")
            UDID = None
        os.environ.pop("QZ_VERIFIED_DUO_UDID", None)
        os.environ.pop("QZ_DUO_DISPLAY_INVENTORY", None)


def main():
    global APP, BID, EXE, UDID, DUO
    dd, duo_path = map(Path, sys.argv[1:3])
    DUO = duo_path.resolve()
    instrument_controller()
    instrument_display_inventory(DUO)
    checkpoint()
    apps = sorted(app for app in (dd / "Build/Products").glob("*iphonesimulator/*.app")
                  if "watch" not in app.name.lower())
    if len(apps) != 1:
        raise RuntimeError(f"expected exactly one simulator app, got {apps}")
    APP = apps[0].resolve()
    plist = APP / "Info.plist"
    with plist.open("rb") as file:
        info = plistlib.load(file)
    BID, EXE = info["CFBundleIdentifier"], info["CFBundleExecutable"]
    # Record the actual built plist, not just the repository source.
    (OUT / "app-orientations.json").write_text(json.dumps(
        {k: v for k, v in info.items() if k.startswith("UISupportedInterfaceOrientations")}, indent=2) + "\n")
    if not info.get("CFBundleVersion") or "$" in str(info["CFBundleVersion"]):
        info["CFBundleVersion"] = "1"
        with plist.open("wb") as file:
            plistlib.dump(info, file)
    run("codesign", "--force", "--deep", "--sign", "-", APP, timeout=180)
    # Native macOS image decoder, no Python imaging package or UI permission.
    checker = OUT / "check-screenshot.swift"
    checker.write_text("""
import AppKit
import Foundation
guard CommandLine.arguments.count == 2,
      let data = try? Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[1])),
      let image = NSBitmapImageRep(data: data),
      image.pixelsWide > 0, image.pixelsHigh > 0 else { exit(1) }
var minimum = 1.0, maximum = 0.0
for y in stride(from: 0, to: image.pixelsHigh, by: max(1, image.pixelsHigh / 64)) {
    for x in stride(from: 0, to: image.pixelsWide, by: max(1, image.pixelsWide / 64)) {
        if let c = image.colorAt(x: x, y: y)?.usingColorSpace(.deviceRGB) {
            let luminance = Double(c.redComponent * 0.2126 + c.greenComponent * 0.7152 + c.blueComponent * 0.0722)
            minimum = min(minimum, luminance)
            maximum = max(maximum, luminance)
        }
    }
}
guard maximum > 0.08 && maximum - minimum > 0.03 else {
    print("Blank or nearly uniform screenshot"); exit(2)
}
print("\\(image.pixelsWide)x\\(image.pixelsHigh), luminance \\(minimum)...\\(maximum)")
""")
    run("xcrun", "swiftc", checker, "-o", OUT / "check-screenshot", timeout=180)
    # Explicit, fresh Duo on the known 27.1 runtime. Never silently substitute
    # an ordinary iPhone if the runtime is missing.
    # duoctl's labelled taps require AXe. Fail explicitly if unavailable.
    if not shutil.which("axe"):
        run("brew", "install", "cameroncooke/axe/axe", timeout=600)
    if not shutil.which("axe"):
        raise RuntimeError("AXe unavailable for notification prompt handling")
    for look, modern in (("classic", False), ("modern", True)):
        test_look(look, modern)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        ERRORS.append(str(exc))
    finally:
        if UDID:
            for command in ("shutdown", "delete"):
                try:
                    sim(command, UDID)
                except Exception as exc:
                    print(f"simulator cleanup {command}: {exc}")
        passed = sum(case["result"] == "passed" for case in CASES)
        report = {"expected": 16, "passed": passed, "cases": CASES, "errors": ERRORS}
        (OUT / "results.json").write_text(json.dumps(report, indent=2) + "\n")
        mode = "video-only physical sweep (not layout validation)" if VIDEO_ONLY else "smoke test"
        summary = f"### iPhone Duo {mode}: {passed}/16 passed\n\n"
        summary += "| Look | Pose | Orientation | Result |\n|---|---|---|---|\n"
        for case in CASES:
            summary += "| {look} | {pose} | {orientation} | {result} |\n".format(**case)
        summary += "\nScreenshots are evidence for manual layout review; this is not a full UI geometry test.\n"
        if ERRORS:
            summary += "\nFailures or incomplete checks:\n" + "\n".join(f"- {e}" for e in ERRORS) + "\n"
        print(summary)
        if os.environ.get("GITHUB_STEP_SUMMARY"):
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as file:
                file.write(summary)
        sys.exit(0 if passed == 16 and not ERRORS else 1)
