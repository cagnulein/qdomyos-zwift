"""Stop a synthetic ride offline. Compare the old Strava question with the destination picker."""
import json
import time
from android_ui_test import PKG, adb, shell, wait_for


def cases(fixtures):
    for look in ("classic", "modern"):
        for action in ("skip", "garmin", "quit", "two"):
            yield look + "_" + action, (look, action)


def prepare(ui, case):
    # Disposable emulator only (checked by android_ui_test). No real accounts or network.
    shell("cmd", "connectivity", "airplane-mode", "enable")
    shell("svc", "wifi", "disable")
    shell("svc", "data", "disable")
    assert shell("settings", "get", "global", "airplane_mode_on") == "1"
    ui.configure(f"""[General]
ui_modern={str(case[0] == 'modern').lower()}
ui_modern_new_install_checked=true
skipLocationServicesDialog=true
applewatch_fakedevice=true
bluetooth_lastdevice_name=Fake
android_documents_folder=true
log_debug=true
confirm_stop_workout=false
rpe_feel_popup_enabled=false
pause_on_start=false
strava_upload_mode=Request
fit_file_saved_on_quit={str(case[1] == "quit").lower()}
strava_accesstoken=offline-test
garmin_upload_enabled=true
garmin_download_workouts_on_start=false
garmin_email=emulator@example.invalid
garmin_password=offline-test
intervalsicu_upload_enabled=true
intervalsicu_accesstoken=offline-test
intervalsicu_athlete_id=i0
""")


def uploads():
    log = adb("logcat", "-d").decode(errors="replace")
    return [log.count(marker) for marker in
            ("File size to upload:", "Garmin upload file prepare", "Intervals.icu upload prepare:")]


def local_fits():
    return shell('for f in /sdcard/Documents/QZ/fit/*.fit; do if [ -s "$f" ]; then echo "$f"; fi; done')


def web_command(message):
    # What the web page and a remote do: no touch, so the open question stays open.
    import websocket
    # QZ listens on a new port at each start and saves it.
    conf = shell(f"run-as {PKG} cat 'files/.config/Roberto Viola/qDomyos-Zwift.conf'").splitlines()
    key = "template_inner_QZWS_port="
    server = next(line[len(key):].strip() for line in conf if line.startswith(key))
    port = adb("forward", "tcp:0", "tcp:" + server).decode().strip()
    try:
        ws = websocket.create_connection("ws://127.0.0.1:" + port + "/floating-ws", timeout=15,
                                         suppress_origin=True)
        ws.send(json.dumps({"msg": message}))
        time.sleep(1)
        ws.close()
    finally:
        adb("forward", "--remove", "tcp:" + port, check=False)


def two_workouts(ui, look, dismiss, question, visible, tap):
    """The second workout is saved while the question about the first one is open."""
    def log():
        return adb("logcat", "-d").decode(errors="replace")

    def questions():
        return log().count("Workout upload: requesting destinations")

    def names():
        return [path.split("/")[-1] for path in local_fits().splitlines()]

    first = names()
    assert len(first) == 1, first
    ui.shot("question")
    # "Sat Dec 26 12_33_10 2026.fit"
    minute = first[0].split("_")[1]
    web_command("start")
    time.sleep(8)
    # The question shows the time without seconds: the two workouts must differ in it.
    wait_for(lambda: shell("date", "+%M") != minute, "next minute")
    web_command("stop")
    wait_for(lambda: len(names()) == 2, "second local FIT", 30)
    second = [name for name in names() if name not in first]
    # Health Connect can open over QZ after this Stop too
    assert wait_for(question, "question still open", 30) == dismiss
    if dismiss == "Skip":
        assert uploads() == [0, 0, 0], uploads()
    else:
        wait_for(lambda: uploads() == [0, 2, 2], "automatic uploads of the baseline", 30)
    ui.shot("second-saved")
    if dismiss == "Skip":
        tap("Strava")
        tap("Intervals.icu")
        tap("Upload")
    elif look == "modern":
        # As in run(): the WebView of an older baseline covers the question. Back answers No.
        shell("input", "keyevent", "KEYCODE_BACK")
    else:
        tap(dismiss)
    if ui.variant == "after":
        wait_for(lambda: questions() == 2 and visible(dismiss), "question about the second workout", 45)
    else:
        time.sleep(8)
    # The same checkpoint on both sides, as compare_ui_videos.py requires.
    ui.shot("first-answered")
    if ui.variant == "after":
        tap(dismiss)
    wait_for(lambda: not visible(dismiss), "questions closed", 15)
    time.sleep(3)
    garmin = [line for line in log().splitlines() if "Garmin upload file prepare" in line]
    sent = ["first" if first[0] in line else "second" if second[0] in line else line for line in garmin]
    (ui.out / (ui.variant + "-uploads.json")).write_text(json.dumps(
        {"after_answer": uploads(), "fits": first + second, "garmin": sent, "questions": questions()}, indent=2))
    if ui.variant == "after":
        assert sent == ["first"], garmin
        assert questions() == 2


def quit_workout(ui):
    # Exercise the actual Qt shutdown path, not am force-stop (which bypasses it).
    assert not local_fits(), "unexpected FIT before quit"
    shell("input", "keyevent", "KEYCODE_BACK", "KEYCODE_BACK")
    def log():
        return adb("logcat", "-d").decode(errors="replace")
    wait_for(lambda: "fit_file_saved_on_quit true" in log(), "save FIT on quit", 30)
    fits = wait_for(local_fits, "non-empty local FIT on quit", 30)
    if ui.variant == "after":
        wait_for(lambda: "Workout upload: Request skipped during shutdown" in log(),
                 "noninteractive Request dispatch", 30)
    wait_for(lambda: not any(PKG in line for line in shell("dumpsys", "window").splitlines()
                             if "mCurrentFocus" in line), "QZ window closed", 45)
    time.sleep(2)
    counts = uploads()
    prompt = "Workout upload: requesting destinations" in log()
    if ui.variant == "after":
        assert counts == [0, 0, 0], counts
        assert not prompt, "upload picker requested during shutdown"
    (ui.out / (ui.variant + "-uploads.json")).write_text(json.dumps(
        {"after_answer": counts, "fits": fits, "prompt_requested": prompt}, indent=2))


def run(ui, case):
    def matches(label):
        return lambda text: text.casefold() == label.casefold()

    def visible(label):
        return ui.node_point(matches(label)) is not None

    def tap(label):
        ui.tap(matches(label), label)

    if visible("Start"):
        tap("Start")
    wait_for(lambda: visible("Pause"), "ride running")
    time.sleep(5)
    ui.shot("ride")
    adb("logcat", "-G", "16M", check=False)
    adb("logcat", "-c")
    if case[1] == "quit":
        quit_workout(ui)
        return
    tap("Stop")
    # On a fresh API 36 emulator Health Connect can open over QZ after Stop.
    # Dismiss only its system activity, never the upload question underneath.
    def question():
        focus = next((line for line in shell("dumpsys", "window").splitlines()
                      if "mCurrentFocus" in line), "")
        if "healthconnect.controller" in focus:
            shell("input", "keyevent", "KEYCODE_BACK")
            return False
        return next((label for label in ("Skip", "No") if visible(label)), None)

    dismiss = wait_for(question, "upload question", 30)
    # By the question itself: "before" can also be an earlier build with the picker.
    candidate = dismiss == "Skip"
    assert candidate or ui.variant == "before"
    if case[1] == "two":
        two_workouts(ui, case[0], dismiss, question, visible, tap)
        return
    def checked():
        return {node.get("content-desc") for node in ui.tree().iter("node")
                if node.get("checked") == "true" and node.get("content-desc") in
                ("Strava", "Garmin Connect", "Intervals.icu")}

    if candidate:
        assert checked() == {"Strava", "Garmin Connect", "Intervals.icu"}
        assert visible("Upload")
    else:
        assert visible("Yes") and not visible("Skip")
    ui.shot("question")
    before = uploads()
    assert before == ([0, 0, 0] if candidate else [0, 1, 1]), before
    if candidate and case[1] == "garmin":
        tap("Strava")
        tap("Intervals.icu")
        assert checked() == {"Garmin Connect"}
    if case[1] == "garmin":
        ui.shot("selection")
    if candidate and case[1] == "garmin":
        tap("Upload")
    elif not candidate and case[0] == "modern":
        # The baseline WebView covers the old QML question. Back answers No.
        shell("input", "keyevent", "KEYCODE_BACK")
    else:
        tap(dismiss)
    wait_for(lambda: not visible(dismiss), "question closed", 15)
    if candidate:
        wait_for(lambda: any(n.get("class") == "android.webkit.WebView"
                             for n in ui.tree().iter("node")), "workout summary", 20)
    time.sleep(3)
    after = uploads()
    expected = [0, 1, 0] if candidate and case[1] == "garmin" else before
    assert after == expected, after
    fits = local_fits()
    assert fits, "missing local FIT"
    (ui.out / (ui.variant + "-uploads.json")).write_text(json.dumps(
        {"before_answer": before, "after_answer": after, "fits": fits}, indent=2))


def compare(out):
    for name, case in cases(None):
        data = json.loads((out / name / "after-uploads.json").read_text())
        assert data["after_answer"] == [0, int(case[1] in ("garmin", "two")), 0]
        if case[1] == "quit":
            assert data["fits"] and not data["prompt_requested"], data
