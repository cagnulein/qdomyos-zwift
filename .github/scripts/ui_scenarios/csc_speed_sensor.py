"""PR #5224: native before/after screenshots of the CSC speed sensor settings."""
import json
import time

from android_ui_test import shell
from ui_scenarios.treadmill_speed_presets import open_settings, scroll_to, tap_scroll, labels


def cases(_fixtures):
    yield "classic", False
    yield "modern", True


def prepare(ui, modern):
    # Do not seed the new settings: show the ordinary default on the candidate.
    ui.configure(
        "[General]\nskipLocationServicesDialog=true\napp_language=en\n"
        "fakedevice_bike=true\napplewatch_fakedevice=false\n"
        "bluetooth_lastdevice_name=Fake\nvirtual_device_enabled=false\n"
        f"ui_modern={'true' if modern else 'false'}\n"
        "ui_modern_new_install_checked=true\nui_modern_offer_pending=false\n"
    )


def run(ui, modern):
    open_settings(ui)
    tap_scroll(ui, lambda t: t == "Accessories", "Accessories", )
    candidate = ui.variant == "after"
    # The new accordion is immediately before Power Sensor Options.
    title = "Speed Sensor Options" if candidate else "Power Sensor Options"
    scroll_to(ui, lambda t: t == title, title)
    visible = labels(ui)
    assert title in visible, visible
    if not candidate:
        assert "Speed Sensor Options" not in visible, visible
    ui.shot("accessories")
    if candidate:
        tap_scroll(ui, lambda t: t == title, title)
        scroll_to(ui, lambda t: t == "Speed Sensor as a Bike", "speed sensor switch")
        ui.shot("sensor-options")
        scroll_to(ui, lambda t: t.startswith("Speed Sensor:"), "speed sensor selector")
        ui.shot("sensor-selector")
        scroll_to(ui, lambda t: t.startswith("Select the Bluetooth CSC speed sensor"), "wheel circumference help")
        ui.shot("sensor-help")
    else:
        # Keep the original adjacent section as the honest baseline; the new
        # controls do not exist in this APK. Match checkpoint names only.
        ui.shot("sensor-options")
        time.sleep(1)
        ui.shot("sensor-selector")
        time.sleep(1)
        ui.shot("sensor-help")
    (ui.out / f"{ui.variant}-speed-sensor.json").write_text(
        json.dumps({"new_section": candidate, "title": title}, indent=2)
    )


def compare(root):
    for name, _ in cases(None):
        before, after = [json.loads((root / name / f"{v}-speed-sensor.json").read_text())
                         for v in ("before", "after")]
        assert before == {"new_section": False, "title": "Power Sensor Options"}, before
        assert after == {"new_section": True, "title": "Speed Sensor Options"}, after
