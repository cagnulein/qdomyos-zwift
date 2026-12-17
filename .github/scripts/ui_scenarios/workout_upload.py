"""Stop a synthetic ride offline. Compare the old Strava question with the destination picker."""
import json
import time
from android_ui_test import PKG, adb, shell, wait_for


def cases(fixtures):
    for look in ("classic", "modern"):
        for action in ("skip", "garmin", "quit"):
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
    adb("logcat", "-c")
    if case[1] == "quit":
        quit_workout(ui)
        return
    tap("Stop")
    candidate = ui.variant == "after"
    dismiss = "Skip" if candidate else "No"
    # On a fresh API 36 emulator Health Connect can open over QZ after Stop.
    # Dismiss only its system activity, never the upload question underneath.
    def question():
        focus = next((line for line in shell("dumpsys", "window").splitlines()
                      if "mCurrentFocus" in line), "")
        if "healthconnect.controller" in focus:
            shell("input", "keyevent", "KEYCODE_BACK")
            return False
        return visible(dismiss)

    wait_for(question, "upload question", 30)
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
        assert data["after_answer"] == [0, int(case[1] == "garmin"), 0]
        if case[1] == "quit":
            assert data["fits"] and not data["prompt_requested"], data
