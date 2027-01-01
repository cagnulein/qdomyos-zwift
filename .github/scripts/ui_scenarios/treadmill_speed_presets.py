"""PR #5668: compare five legacy treadmill speed presets with ten on the candidate.

Run using the existing ui-comparison workflow, with a pre-feature baseline APK.
All commands run on a disposable emulator with a fake treadmill.
"""
import json
import re
import time
from pathlib import Path

from android_ui_test import PKG, bounds_coordinates, shell, wait_for


def cases(_fixtures):
    for modern in (False, True):
        for kind in ("dashboard", "settings", "shortcuts"):
            yield ("modern" if modern else "classic") + "-" + kind, (modern, kind)


def count(ui):
    return 5 if ui.variant == "before" else 10


def label(n):
    return f"Preset-{n:02d}"


def speed(n):
    return 1.0 + n / 2.0


def key(n):
    return chr(ord("A") + n - 1)


def config(modern, maximum):
    catalog = json.loads((Path(__file__).resolve().parents[3] / "src/settings-catalog.json").read_text())
    values = {e["key"]: "false" for e in catalog["settings"]
              if e["key"].startswith("tile_") and e["key"].endswith("_enabled")
              and not re.match(r"tile_preset_speed_(?:[6-9]|10)_", e["key"])}
    values.update(skipLocationServicesDialog="true", ui_modern=str(modern).lower(),
                  ui_modern_new_install_checked="true", ui_modern_offer_pending="false",
                  fakedevice_treadmill="true", applewatch_fakedevice="false",
                  bluetooth_lastdevice_name="Fake", virtual_device_enabled="false",
                  miles_unit="false", tile_speed_enabled="true", tile_speed_order="0",
                  ui_zoom="65", treadmill_speed_max="10", treadmill_speed_min="0",
                  speed_gain="1", speed_offset="0", shortcuts_enabled="true")
    for n in range(1, maximum + 1):
        values.update({f"tile_preset_speed_{n}_enabled": "true",
                       f"tile_preset_speed_{n}_order": str(n),
                       f"tile_preset_speed_{n}_label": label(n),
                       f"tile_preset_speed_{n}_value": str(speed(n)),
                       f"tile_preset_speed_{n}_color": "grey",
                       f"shortcut_preset_speed_{n}": key(n)})
    return "[General]\n" + "".join(f"{k}={v}\n" for k, v in values.items())


def prepare(ui, case):
    modern, kind = case
    # The settings case starts from the same five-preset legacy configuration
    # on both versions. The extra tiles must remain disabled until enabled in UI.
    ui.configure(config(modern, 5 if kind == "settings" else count(ui)))


def visible_nodes(ui):
    width, height = map(int, ui.size.split("x"))
    for node in ui.tree().iter("node"):
        b = bounds_coordinates(node.get("bounds", ""))
        if len(b) == 4 and 0 <= (b[0]+b[2])//2 < width and 0 <= (b[1]+b[3])//2 < height and b[2] > b[0] and b[3] > b[1]:
            yield node, b


def labels(ui):
    return {node.get(k, "") for node, _ in visible_nodes(ui) for k in ("text", "content-desc")}


def displayed_speed(ui, expected):
    pattern = r"^Speed\s*\(km/h\)\s*:\s*" + re.escape(f"{expected:.1f}") + r"(?:\s|$)"
    return any(re.search(pattern, v) for v in labels(ui))


def assert_speed(ui, expected):
    wait_for(lambda: displayed_speed(ui, expected), f"actual treadmill speed {expected:.1f}", 20)


def assert_presets(ui, maximum):
    expected = {label(n) for n in range(1, maximum + 1)}
    wait_for(lambda: expected <= labels(ui), f"all {maximum} preset buttons")
    found = labels(ui)
    assert not ({label(n) for n in range(maximum+1, 11)} & found), found
    if maximum == 5:
        assert not ({f"{n} km/h" for n in range(13, 18)} & found), found


def start(ui):
    ui.tap(lambda t: t == "Start", "start fake treadmill")
    time.sleep(2)


def restart(ui):
    shell("am", "force-stop", PKG)
    ui.launch()


def dashboard(ui):
    maximum = count(ui)
    assert_presets(ui, maximum)
    ui.shot("dashboard")
    start(ui)
    actual = []
    for n in range(1, maximum + 1):
        ui.tap(lambda t, n=n: t == label(n), label(n))
        assert_speed(ui, speed(n))
        actual.append(n)
        if n in (1, 5):
            ui.shot(f"speed-{n:02d}")
    # Identically named checkpoint: baseline ends at 5, candidate at 10.
    ui.shot("last-preset")
    # Explicitly distinguish preset 1 from 10, and exercise the real shortcut.
    shell("input", "keyevent", "KEYCODE_A")
    assert_speed(ui, speed(1))
    ui.shot("shortcut-first")
    shell("input", "keyevent", "KEYCODE_" + key(maximum))
    assert_speed(ui, speed(maximum))
    ui.shot("shortcut-last")
    ui.tap(lambda t: t == label(1), "preset 1 after last preset")
    assert_speed(ui, speed(1))
    ui.shot("returned-to-first")
    return {"pressed": actual, "shortcuts": [1, maximum]}


def open_settings(ui):
    ui.tap(lambda t: t in ("◄", "Main menu"), "main menu")
    ui.tap(lambda t: t == "Settings", "Settings")


def scroll_to(ui, match, description, attempts=14):
    width, height = map(int, ui.size.split("x"))
    for _ in range(attempts):
        point = ui.node_point(match)
        if point and 0 <= point[0] < width and height * .08 < point[1] < height * .93:
            return point
        shell("input", "swipe", width//2, int(height*.82), width//2, int(height*.32), 350)
        time.sleep(.5)
    raise RuntimeError(f"Could not scroll to {description}")


def tap_scroll(ui, match, description):
    shell("input", "tap", *scroll_to(ui, match, description))
    time.sleep(1)


def replace_text(text):
    shell("input", "keycombination", "113", "29")  # Ctrl+A, API 36
    shell("input", "text", text.replace(" ", "%s"))


def hide_ime():
    state = shell("dumpsys", "input_method")
    if re.search(r"(?:mInputShown|mIsInputViewShown)=true", state):
        shell("input", "keyevent", "KEYCODE_BACK")
        time.sleep(.5)


def starts_with(prefix):
    # The field labels are lower case ("value:") in an older baseline APK.
    return lambda t: t.lower().startswith(prefix.lower())


def edit_field(ui, prefix, value):
    match = starts_with(prefix)
    tap_scroll(ui, match, prefix)
    replace_text(value)
    hide_ime()
    # Only press the OK button in the same row, never another preset's OK.
    def row_ok():
        nodes = list(visible_nodes(ui))
        field = next((b for node, b in nodes if any(match(node.get(k, "")) for k in ("text", "content-desc"))), None)
        if field is None:
            return None
        y = (field[1]+field[3])//2
        buttons = [b for node, b in nodes if node.get("enabled") == "true"
                   and "OK" in (node.get("text"), node.get("content-desc"))
                   and b[0] >= field[0] and b[1] <= y <= b[3]]
        if not buttons:
            return None
        b = min(buttons, key=lambda b: abs((b[1]+b[3])//2-y))
        return ((b[0]+b[2])//2, (b[1]+b[3])//2)
    shell("input", "tap", *wait_for(row_ok, prefix + " enabled OK", 12))
    time.sleep(1)


def settings_case(ui):
    maximum = count(ui)
    assert_presets(ui, 5)
    ui.shot("legacy-dashboard")
    open_settings(ui)
    # Search opens the actual Tiles Options accordion (not a private test API).
    if not ui.node_point(lambda t: t == "Changed"):
        ui.tap(lambda t: t == "Search settings", "show settings search")
    ui.tap(lambda t: t == "Search settings", "settings search field")
    title = f"Preset Speed {maximum}"
    shell("input", "text", title.replace(" ", "%s"))
    hide_ime()
    ui.tap(lambda t: t == title or t.startswith(title + ":"), title + " search result")
    value_prefix = title + ", Value:"
    # Search should expand the accordion; a disabled new preset may need enabling.
    if not ui.node_point(starts_with(value_prefix)):
        tap_scroll(ui, lambda t: t == title or t.startswith(title + ","), title)
    scroll_to(ui, starts_with(value_prefix), "preset value field")
    ui.shot("preset-settings")
    edit_field(ui, value_prefix, "8.5")
    edit_field(ui, title + ", Label:", "SavedPreset")
    ui.shot("saved-settings")
    # Restart without reinstalling: read the actual saved config and dashboard.
    restart(ui)
    wait_for(lambda: ui.node_point(lambda t: t == "SavedPreset"), "persisted custom label")
    ui.shot("persisted-dashboard")
    start(ui)
    ui.tap(lambda t: t == "SavedPreset", "persisted preset")
    assert_speed(ui, 8.5)
    ui.shot("persisted-speed")
    return {"edited": maximum, "saved_speed": 8.5, "saved_label": "SavedPreset"}


def shortcuts_case(ui):
    maximum = count(ui)
    open_settings(ui)
    tap_scroll(ui, lambda t: t == "Tiles Options", "Tiles Options")
    tap_scroll(ui, lambda t: t.startswith("Keyboard Shortcuts"), "Keyboard Shortcuts")
    scroll_to(ui, lambda t: t == "Preset Speed", "Preset Speed group")
    expected = [key(n) for n in range(1, maximum + 1)]
    def positions():
        found = {}
        for node, b in visible_nodes(ui):
            for name in (node.get("text"), node.get("content-desc")):
                if name in expected:
                    found[name] = b
        return found if set(found) == set(expected) else None
    # The group title may be at the bottom of the viewport. Scroll a little
    # at a time until both rows (or the single baseline row) are visible.
    width, height = map(int, ui.size.split("x"))
    found = None
    for _ in range(6):
        found = positions()
        if found:
            break
        shell("input", "swipe", width//2, int(height*.75), width//2, int(height*.52), 350)
        time.sleep(.5)
    if found is None:
        raise RuntimeError("Not all preset shortcut fields are visible together")
    for row in (expected[:5], expected[5:]):
        if not row:
            continue
        boxes = [found[k] for k in row]
        assert all(a[2] <= b[0] for a, b in zip(boxes, boxes[1:])), boxes
        assert max(b[1] for b in boxes) < min(b[3] for b in boxes), boxes
    if maximum == 10:
        assert max(found[k][3] for k in expected[:5]) <= min(found[k][1] for k in expected[5:]), found
    ui.shot("shortcut-layout")
    ui.tap(lambda t: t == key(maximum), "last shortcut field")
    shell("input", "keyevent", "KEYCODE_Z")
    hide_ime()
    wait_for(lambda: ui.node_point(lambda t: t == "Z"), "edited shortcut")
    ui.shot("shortcut-edited")
    restart(ui)
    assert_presets(ui, maximum)
    start(ui)
    shell("input", "keyevent", "KEYCODE_Z")
    assert_speed(ui, speed(maximum))
    ui.shot("shortcut-persisted")
    return {"shortcut_fields": maximum, "changed_shortcut": maximum}


def run(ui, case):
    _, kind = case
    result = {"dashboard": dashboard, "settings": settings_case, "shortcuts": shortcuts_case}[kind](ui)
    (ui.out / f"{ui.variant}-presets.json").write_text(json.dumps(result, indent=2))


def compare(root):
    for name, (_, kind) in cases(None):
        before, after = [json.loads((root / name / f"{v}-presets.json").read_text())
                         for v in ("before", "after")]
        if kind == "dashboard":
            assert before["pressed"] == list(range(1, 6)), before
            assert after["pressed"] == list(range(1, 11)), after
            assert before["shortcuts"] == [1, 5] and after["shortcuts"] == [1, 10]
        elif kind == "settings":
            assert before == {"edited": 5, "saved_speed": 8.5, "saved_label": "SavedPreset"}, before
            assert after == {**before, "edited": 10}, after
        else:
            assert before == {"shortcut_fields": 5, "changed_shortcut": 5}, before
            assert after == {"shortcut_fields": 10, "changed_shortcut": 10}, after
