#!/usr/bin/env python3
"""VoiceOver smoke test on the native arm64 simulator, with real VoiceOver driven by vofocus.

python3 .github/scripts/ios_voiceover_smoke.py <derived data dir> <vofocus checkout>

One iPhone simulator and one vofocus runner for both looks. Each look gets a fresh install of
the app with the same first-launch preferences as ios_duo_smoke.py, so the look is set before
QZ starts. The checks read what VoiceOver says (the utterances vofocus records), not the
accessibility tree alone. Evidence goes to ios-test/voiceover/, the result to results.json,
junit.xml, the job summary and the exit code.
"""
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET

OUT = Path("ios-test/voiceover").resolve()
OUT.mkdir(parents=True, exist_ok=True)
RUNTIME = "com.apple.CoreSimulator.SimRuntime.iOS-27-2"
DEVICE_TYPE = "com.apple.CoreSimulator.SimDeviceType.iPhone-17"
SIM_NAME = "QZ-CI-VoiceOver"
PORT = 8740
CASES = []
ERRORS = []
UDID = None
APP = None
BID = None
TOKEN = None
RUNNER = None

# General Options of the new look: the Save buttons are disabled until their field is edited
# (settings.qml, enabled: valid && dirty), VoiceOver says "dimmed" with qtbase-qz-a11y-not-enabled.patch
MODERN_DIMMED = (
    "OK dimmed Button",
    "Save Player Weight dimmed Button",
    "Save Player Height dimmed Button",
    "Save Player Age dimmed Button",
    "Save FTP value dimmed Button",
    "Save Critical Power Run value dimmed Button",
    "Save Nickname dimmed Button",
    "Save Email dimmed Button",
)
# The value of a number field is said once with its name and once as the value of the text field
MODERN_FIELDS = ("Player Weight: 75 75 Text field", "Player Height: 175 175 Text field")
# Fields focused directly: the walk of vofocus drops a stop whose phrase starts with the phrase of
# the stop before it (Runner.swift, isSameElement), here the field after its "Player Age:" label.
# Name and value of each, said as "Player Age: 35 35 Text field" like the weight above
FOCUS_FIELDS = (("Player Age: 35", "35"), ("FTP value: 200", "200"), ("Critical Power Run value: 200", "200"))
CASE_NAMES = ("look set before launch", "home page walk", "open General Options", "General Options walk",
              "number fields said with their value", "Gender list: shown value selected")


def run(*args, timeout=90):
    args = [str(arg) for arg in args]
    print("+", " ".join(args), flush=True)
    result = subprocess.run(args, text=True, capture_output=True, timeout=timeout)
    if result.stderr:
        print(result.stderr, file=sys.stderr, end="", flush=True)
    if result.returncode:
        raise RuntimeError(f"exit {result.returncode}: {' '.join(args)}\n{result.stdout}\n{result.stderr}")
    return result.stdout.strip()


def sim(*args, timeout=90):
    return run("xcrun", "simctl", *args, timeout=timeout)


def vo(name, method, path, body=None, timeout=120, directory=None):
    """One vofocus request; the answer is saved as <name>.json and returned as a dict."""
    data = json.dumps(body).encode() if body is not None else None
    request = urllib.request.Request(f"http://localhost:{PORT}{path}", data=data, method=method)
    request.add_header("Authorization", f"Bearer {TOKEN}")
    if data is not None:
        request.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            text = response.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as exc:  # vofocus answers its errors as JSON with a 4xx code
        text = exc.read().decode("utf-8", "replace")
    except (urllib.error.URLError, OSError) as exc:
        text = json.dumps({"error": {"code": "request", "message": str(exc)}})
    (directory or OUT).joinpath(f"{name}.json").write_text(text + "\n")
    print(f"vo {name}: {text[:300]}", flush=True)
    try:
        answer = json.loads(text)
    except ValueError:
        answer = {"error": {"code": "notJson", "message": text[:200]}}
    return answer if isinstance(answer, dict) else {"answer": answer}


def failed(answer):
    return "error" in answer


def screenshot(path):
    try:
        sim("io", UDID, "screenshot", path, timeout=60)
    except Exception as exc:
        print(f"screenshot {path}: {exc}", flush=True)


def tree_text(name, directory):
    return json.dumps(vo(name, "GET", "/tree", timeout=60, directory=directory))


def wait_home(name, directory, seconds=600):
    """The home page with the fake bike is on the screen when Lap is in the tree."""
    deadline = time.time() + seconds
    while time.time() < deadline:
        if '"Lap"' in tree_text(name, directory):
            return True
        time.sleep(15)
    return False


# The system notifications alert. QZ_DUO_SMOKE keeps the three notification requests of a launch
# (ios_app_delegate.mm, AppDelegate.swift, WorkoutTracking.requestAuth) off in the simulator. With VoiceOver
# on, XCUITest cannot dismiss the alert itself, and answering it in a SpringBoard session sends QZ to the
# background, so the alert must not come at all
ALERT = "Would Like to Send You Notifications"


def crash_reports():
    """Names of the QZ crash reports on the host (simulator apps write them there)."""
    reports = Path.home() / "Library/Logs/DiagnosticReports"
    if not reports.is_dir():
        return set()
    return {r.name for r in reports.iterdir() if r.is_file() and "qdomyos" in r.name.lower()}


def walk(name, body, directory, start=None):
    """/vo/walk; VoiceOver can refuse moves for a while after a launch ("Failed to send moveForward
    command", 409 voiceOverError). start: the label to focus again before a retry of a walk from
    the current element, as the refused walk may have moved the focus."""
    for attempt in range(4):
        if attempt and start:
            vo(f"{name}-refocus-{attempt}", "POST", "/vo/focus",
               {"element": {"label": start, "timeout": 10}}, directory=directory)
        answer = vo(f"{name}-try{attempt}" if attempt else name, "POST", "/vo/walk", body, timeout=600,
                    directory=directory)
        error = answer.get("error") if isinstance(answer.get("error"), dict) else {}
        if not failed(answer) or not (error.get("code") == "voiceOverError"
                                      or "Failed to send" in str(error.get("message", ""))):
            break
        if attempt < 3:
            time.sleep(20)
    stops = [s if isinstance(s, str) else json.dumps(s) for s in answer.get("stops", [])]
    directory.joinpath(f"{name}.txt").write_text("".join(f"{i}\t{s}\n" for i, s in enumerate(stops)))
    return answer, stops


def activate(name, labels, directory):
    """Activate the first of the labels that resolves; the label, or None."""
    for label in labels:
        answer = vo(name, "POST", "/vo/activate", {"element": {"label": label, "timeout": 30}},
                    timeout=90, directory=directory)
        if not failed(answer):
            time.sleep(6)
            return label
    return None


def case(look, name, check):
    """Run one check: it returns a detail string, or raises with the reason it failed."""
    record = {"look": look, "case": name}
    try:
        record.update(result="passed", detail=check())
    except Exception as exc:
        record.update(result="failed", detail=str(exc))
        ERRORS.append(f"{look}/{name}: {exc}")
    CASES.append(record)
    checkpoint()
    return record["result"] == "passed"


def checkpoint():
    report = {"passed": sum(c["result"] == "passed" for c in CASES), "cases": CASES, "errors": ERRORS}
    temporary = OUT / "results.tmp"
    temporary.write_text(json.dumps(report, indent=2) + "\n")
    temporary.replace(OUT / "results.json")


def write_junit():
    """The same cases as results.json in JUnit form: one test suite per look, a case that did not
    run is skipped. Errors outside a case (setup, crash report, a second launch) fail an extra
    "run" case, so a run that broke before any check is not reported as empty and green."""
    root = ET.Element("testsuites", name="ios-voiceover")
    for look in dict.fromkeys(c["look"] for c in CASES):
        cases = [c for c in CASES if c["look"] == look]
        suite = ET.SubElement(root, "testsuite", name=look, tests=str(len(cases)),
                              failures=str(sum(c["result"] == "failed" for c in cases)),
                              skipped=str(sum(c["result"] == "not run" for c in cases)))
        for c in cases:
            test = ET.SubElement(suite, "testcase", classname=f"ios-voiceover.{look}", name=c["case"])
            if c["result"] == "failed":
                ET.SubElement(test, "failure", message=c["detail"][:300]).text = c["detail"]
            elif c["result"] != "passed":
                ET.SubElement(test, "skipped", message=c["detail"][:300])
            else:
                ET.SubElement(test, "system-out").text = c["detail"]
    case_errors = {f"{c['look']}/{c['case']}: {c['detail']}" for c in CASES if c["result"] == "failed"}
    other = [e for e in ERRORS if e not in case_errors]
    if other or not CASES:
        suite = ET.SubElement(root, "testsuite", name="run", tests="1", failures="1")
        test = ET.SubElement(suite, "testcase", classname="ios-voiceover", name="run")
        message = "\n".join(other) or "no case ran"
        ET.SubElement(test, "failure", message=message[:300]).text = message
    ET.ElementTree(root).write(OUT / "junit.xml", encoding="utf-8", xml_declaration=True)


def install(look, modern, directory):
    try:
        sim("uninstall", UDID, BID, timeout=300)
    except RuntimeError:
        pass  # not installed yet
    sim("install", UDID, APP, timeout=300)
    data = None
    for attempt in range(3):
        try:
            data = Path(sim("get_app_container", UDID, BID, "data", timeout=120))
            if data.is_dir():
                break
        except (RuntimeError, subprocess.TimeoutExpired) as exc:
            print(f"retry get_app_container: {exc}", flush=True)
        time.sleep(5)
    if not data or not data.is_dir():
        raise RuntimeError(f"{look}: no app data container")
    prefs = data / "Library/Preferences/com.robertoviola-cloud.qDomyos-Zwift.plist"
    prefs.parent.mkdir(parents=True, exist_ok=True)
    with prefs.open("wb") as file:
        plistlib.dump({"bluetooth_lastdevice_name": "TestBike",
                       "applewatch_fakedevice": True, "log_debug": True,
                       "ui_modern_new_install_checked": True,
                       "ui_modern": modern}, file)
    return data


def test_look(look, modern):
    directory = OUT / look
    directory.mkdir(exist_ok=True)
    data = None
    try:
        before = crash_reports()
    except OSError as exc:
        before = set()
        print(f"{look}: crash reports: {exc}", flush=True)
    try:
        data = install(look, modern, directory)
        # QZ_DUO_SMOKE: no notification permission request in the simulator (see ALERT), so no system
        # alert takes the VoiceOver focus and QZ stays in front
        session = vo("session", "POST", "/session",
                     {"bundleId": BID, "voiceOver": True, "environment": {"QZ_DUO_SMOKE": "1"}},
                     timeout=600, directory=directory)
        if failed(session):
            raise RuntimeError(f"session: {session['error']}")
        home = wait_home("home-tree", directory)
        screenshot(directory / "home.png")
        if not home:
            raise RuntimeError("no home page with the fake bike (no Lap in the tree) in 10 min")
        if not session.get("utterance"):
            # VoiceOver did not announce QZ at the session: it is just starting (the first look in a fresh
            # simulator: moves refused, then a walk of 2 stops). Wait until a move to
            # the next element is said, up to about 3 min; the walk below starts from the first element
            # anyway. A move, not /vo/focus: that is a tap at the centre of the element, and before
            # VoiceOver is up the tap presses it (once the focus on Main menu opened the
            # menu, and the whole look went on inside it). Not GET /vo/current either: it returns the
            # last speech, such as "VoiceOver on"
            for attempt in range(12):
                ready = vo(f"warm-up-{attempt}", "POST", "/vo/next", timeout=60, directory=directory)
                if not failed(ready) and ready.get("utterance"):
                    break
                time.sleep(15)

        def look_on():
            # Both looks have the same home controls; QZ itself writes the settings it started with
            # to its debug log (log_debug, main.cpp), so the look is read back from the app
            lines = [line for log in sorted(data.rglob("debug-*.log"))
                     for line in log.read_text(errors="replace").splitlines() if '"ui_modern"' in line]
            if not lines:
                raise RuntimeError("no ui_modern line in the debug log of QZ")
            expected = "QVariant(bool, true)" if modern else "QVariant(bool, false)"
            if not lines[-1].rstrip().endswith(expected):
                raise RuntimeError(f"expected ui_modern {expected}: {lines[-1].strip()}")
            return lines[-1].strip()
        if not case(look, "look set before launch", look_on):
            return

        def home_walk():
            answer, stops = walk("home-walk", {"from": "start", "direction": "next", "max": 40}, directory)
            first = ""
            if not failed(answer) and answer.get("reachedEnd") and len(stops) < 5:
                # VoiceOver just turned on in a fresh simulator (the first look): the walk said "VoiceOver
                # on" and Main menu and reported the end, with 36 labels in the tree.
                # A fallback to the warm-up above: walk once more after a pause; a real stop after Main
                # menu repeats and fails the case, the first walk is kept in the detail
                first = f"; the first walk ended after {len(stops)} stops: {stops}"
                time.sleep(30)
                answer, stops = walk("home-walk-again", {"from": "start", "direction": "next", "max": 40},
                                     directory)
            if failed(answer):
                raise RuntimeError(f"walk: {answer['error']}")
            said = " | ".join(stops)
            if ALERT in said:
                raise RuntimeError(f"a notifications alert over QZ despite QZ_DUO_SMOKE: {stops[:4]}")
            for phrase in ("Main menu Button", "QZ Fitness", "Lap Button"):
                if phrase not in said:
                    raise RuntimeError(f"'{phrase}' not said on the home page ({len(stops)} stops{first})")
            dimmed = [s for s in stops if "dimmed" in s]
            if dimmed:
                raise RuntimeError(f"dimmed on the home page: {dimmed}")
            return f"{len(stops)} stops{first}"
        case(look, "home page walk", home_walk)

        def open_general():
            for step, labels in (("menu", ("Main menu",)), ("settings", ("Settings",)),
                                 ("general", ("General Options",))):
                if not activate(step, labels, directory):
                    screenshot(directory / f"stuck-{step}.png")
                    tree_text(f"stuck-{step}-tree", directory)
                    raise RuntimeError(f"cannot activate any of {labels}")
            time.sleep(8)
            screenshot(directory / "general.png")
            tree_text("general-tree", directory)
            return "Main menu > Settings > General Options"
        if not case(look, "open General Options", open_general):
            return

        def general_walk():
            focus = vo("focus-general", "POST", "/vo/focus",
                       {"element": {"label": "General Options", "timeout": 10}}, directory=directory)
            if failed(focus):
                raise RuntimeError(f"focus on the section header: {focus['error']}")
            answer, stops = walk("general-walk", {"from": "current", "direction": "next", "max": 80}, directory,
                                 start="General Options")
            screenshot(directory / "general-walk.png")
            if failed(answer):
                raise RuntimeError(f"walk: {answer['error']}")
            dimmed = [s for s in stops if "dimmed Button" in s]
            if modern:
                missing = [p for p in MODERN_DIMMED + MODERN_FIELDS if not any(s.startswith(p) for s in stops)]
                if missing:
                    raise RuntimeError(f"not said: {missing}")
            elif not dimmed:
                raise RuntimeError(f"no disabled button said as dimmed ({len(stops)} stops)")
            return f"{len(stops)} stops, {len(dimmed)} dimmed buttons"
        case(look, "General Options walk", general_walk)

        def fields():
            said = []
            for label, value in FOCUS_FIELDS:
                answer = vo("focus-" + label.split(":")[0].replace(" ", "-").lower(), "POST", "/vo/focus",
                            {"element": {"label": label, "timeout": 10}}, directory=directory)
                utterance = answer.get("utterance", "")
                expected = f"{label} {value} Text field"
                if failed(answer) or not utterance.startswith(expected):
                    raise RuntimeError(f"expected '{expected}': {answer.get('error') or utterance}")
                said.append(utterance)
            return " | ".join(said)
        case(look, "number fields said with their value", fields)

        def gender():
            if not activate("gender", ("Gender: Male",), directory):
                raise RuntimeError("cannot open the Gender list")
            screenshot(directory / "gender.png")
            tree_text("gender-tree", directory)
            female = vo("focus-female", "POST", "/vo/focus",
                        {"element": {"label": "Female", "timeout": 10}}, directory=directory)
            if failed(female):
                raise RuntimeError(f"focus on Female: {female['error']}")
            # the shown value is the item before Female; a tap on Male would hit the box under the list
            answer, stops = walk("gender-back", {"from": "current", "direction": "previous", "max": 2}, directory,
                                 start="Female")
            if failed(answer):
                raise RuntimeError(f"walk: {answer['error']}")
            if any(s.lower() == "selected male" for s in stops):
                return " | ".join(stops)
            # classic look: the open list lies over the hint under the box, and the
            # focus asked for Female went to that hint. The list items are the last elements of the page
            # in both looks (after Experimental Features, gender-tree.json), below the screen: /vo/focus
            # is a tap at the centre of the element, so swipe on from the hint instead (VoiceOver scrolls
            # by itself; 69 labels in the tree)
            hint = female.get("utterance") or "Female"
            vo("focus-hint", "POST", "/vo/focus", {"element": {"label": hint, "timeout": 10}}, directory=directory)
            ahead, after = walk("gender-ahead", {"from": "current", "direction": "next", "max": 80}, directory,
                                start=hint)
            if failed(ahead):
                raise RuntimeError(f"focus on Female said {female.get('utterance')!r}; walk on: {ahead['error']}")
            if not any(s.lower() == "selected male" for s in after):
                raise RuntimeError(f"the shown value is not said as selected: focus on Female said "
                                   f"{female.get('utterance')!r}; back {stops}; on {after}")
            return f"focus on Female said {female.get('utterance')!r}; on: " + " | ".join(after)
        case(look, "Gender list: shown value selected", gender)
    except Exception as exc:
        ERRORS.append(f"{look}: {exc}")
    finally:
        # a case after a failed step is listed as not run, so the summary counts every case
        done = {c["case"] for c in CASES if c["look"] == look}
        for name in CASE_NAMES:
            if name not in done:
                CASES.append({"look": look, "case": name, "result": "not run", "detail": "an earlier step failed"})
        checkpoint()
        try:
            vo("terminate", "POST", "/app/terminate", {"bundleId": BID}, timeout=60, directory=directory)
        except Exception as exc:
            print(f"terminate: {exc}", flush=True)
        # QZ must stay up for the whole look: a relaunch hides what the checks are about (a run once
        # passed after the watchdog had killed the classic look in the background and vofocus started it
        # again). QZ starts a new debug log at every launch (two in that classic look), and a crash
        # report lands on the host; either one fails the look
        if data and data.exists():
            logs = directory / "debug"
            logs.mkdir(exist_ok=True)
            launches = sorted(data.rglob("debug-*.log"))
            for i, log in enumerate(launches):
                shutil.copy2(log, logs / f"{i}-{log.name}")
            if len(launches) > 1:
                ERRORS.append(f"{look}: QZ was launched {len(launches)} times during the look: "
                              f"{', '.join(log.name for log in launches)}")
        try:
            with (directory / "system-log.txt").open("w") as file:
                subprocess.run(["xcrun", "simctl", "spawn", UDID, "log", "show", "--last", "15m", "--style",
                                "compact", "--predicate",
                                'process == "qdomyoszwift" OR eventMessage CONTAINS "qdomyoszwift"'],
                               stdout=file, stderr=subprocess.STDOUT, timeout=300)
        except Exception as exc:
            print(f"{look}: system log: {exc}", flush=True)
        # after the system log, so a report written a minute after the kill is in
        # time; a later one shows up under the next look
        try:
            reports = Path.home() / "Library/Logs/DiagnosticReports"
            crashes = sorted(crash_reports() - before)
            if crashes:
                (directory / "crash").mkdir(exist_ok=True)
                for name in crashes:
                    shutil.copy2(reports / name, directory / "crash" / name)
                ERRORS.append(f"{look}: QZ crashed or was killed during the look: {', '.join(crashes)}")
        except Exception as exc:
            print(f"{look}: crash reports: {exc}", flush=True)


def start_runner(vofocus):
    """The vofocus runner (an XCUITest) on the booted simulator; its bearer token, once /status answers."""
    global RUNNER, TOKEN
    build = OUT / "vofocus-build"
    build.mkdir(exist_ok=True)
    env = dict(os.environ, VOFOCUS_BUILD_DIR=str(build), SIM_NAME=SIM_NAME, VOFOCUS_SIMULATOR=SIM_NAME,
               FRESH_SIM="0", VOFOCUS_BRAND="0")
    log = (OUT / "vofocus-runner.txt").open("w")
    RUNNER = subprocess.Popen(["bash", "scripts/runner.sh"], cwd=vofocus, env=env,
                              stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    deadline = time.time() + 1200  # the runner is built first
    while time.time() < deadline:
        if RUNNER.poll() is not None:
            raise RuntimeError(f"vofocus runner exited with {RUNNER.returncode}, see vofocus-runner.txt")
        tokens = sorted(build.glob(f"runner-{PORT}*.token"))
        if tokens:
            TOKEN = tokens[0].read_text().strip()
            if not failed(vo("status", "GET", "/status", timeout=10)):
                return
        time.sleep(10)
    raise RuntimeError("vofocus runner did not answer in 20 min")


def main():
    global APP, BID, UDID
    dd, vofocus = Path(sys.argv[1]), Path(sys.argv[2]).resolve()
    checkpoint()
    apps = sorted(app for app in (dd / "Build/Products").glob("*iphonesimulator/*.app")
                  if "watch" not in app.name.lower())
    if len(apps) != 1:
        raise RuntimeError(f"expected exactly one simulator app, got {apps}")
    APP = apps[0].resolve()
    plist = APP / "Info.plist"
    with plist.open("rb") as file:
        info = plistlib.load(file)
    BID = info["CFBundleIdentifier"]
    if not info.get("CFBundleVersion") or "$" in str(info["CFBundleVersion"]):
        info["CFBundleVersion"] = "1"
        with plist.open("wb") as file:
            plistlib.dump(info, file)
    run("codesign", "--force", "--deep", "--sign", "-", APP, timeout=180)
    # An explicit iPhone on the known runtime; never substitute another one silently
    UDID = sim("create", SIM_NAME, DEVICE_TYPE, RUNTIME)
    sim("boot", UDID)
    sim("bootstatus", UDID, "-b", timeout=600)
    start_runner(vofocus)
    for look, modern in (("classic", False), ("modern", True)):
        test_look(look, modern)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        ERRORS.append(str(exc))
    finally:
        if TOKEN:
            try:
                vo("shutdown", "POST", "/shutdown", timeout=30)
            except Exception as exc:
                print(f"vofocus shutdown: {exc}", flush=True)
        if RUNNER and RUNNER.poll() is None:
            time.sleep(10)
            RUNNER.terminate()
        for log in (OUT / "vofocus-build").glob("*.log"):
            shutil.copy2(log, OUT / log.name)
        if UDID:
            for command in ("shutdown", "delete"):
                try:
                    sim(command, UDID, timeout=120)
                except Exception as exc:
                    print(f"simulator cleanup {command}: {exc}")
        passed = sum(c["result"] == "passed" for c in CASES)
        report = {"passed": passed, "cases": CASES, "errors": ERRORS}
        (OUT / "results.json").write_text(json.dumps(report, indent=2) + "\n")
        write_junit()
        summary = f"### VoiceOver smoke test: {passed}/{len(CASES)} passed\n\n"
        summary += "| Look | Case | Result | Detail |\n|---|---|---|---|\n"
        for c in CASES:
            detail = c["detail"].replace("|", "/").replace("\n", " ")[:300]
            summary += f"| {c['look']} | {c['case']} | {c['result']} | {detail} |\n"
        if ERRORS:
            summary += "\nFailures or incomplete checks:\n" + "\n".join(f"- {e}" for e in ERRORS) + "\n"
        print(summary)
        if os.environ.get("GITHUB_STEP_SUMMARY"):
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as file:
                file.write(summary)
        sys.exit(0 if CASES and passed == len(CASES) and not ERRORS else 1)
