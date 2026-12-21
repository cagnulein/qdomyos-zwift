"""Check the version footer in the real classic and modern Android drawers."""
from datetime import datetime
import json

from android_ui_test import bounds_coordinates, shell, wait_for


def cases(fixtures):
    yield "classic", False
    yield "modern", True


def prepare(ui, modern):
    ui.configure(
        "[General]\nskipLocationServicesDialog=true\napp_language=en\n"
        "applewatch_fakedevice=true\nbluetooth_lastdevice_name=Fake\n"
        f"ui_modern={'true' if modern else 'false'}\nui_modern_new_install_checked=true\n"
    )


def footer(ui):
    height = int(ui.size.split("x")[1])
    labels = set()
    for node in ui.tree().iter("node"):
        bounds = bounds_coordinates(node.get("bounds", ""))
        if len(bounds) == 4 and bounds[2] > bounds[0] and bounds[3] - bounds[1] >= 22 and bounds[3] <= height - 60:
            labels.update((node.get("text", ""), node.get("content-desc", "")))
    version = next((label for label in sorted(labels) if label.startswith("version ")), "")
    details = next((label for label in sorted(labels) if label.startswith("Build ") and label.endswith(" UTC")), "")
    return version, details

def run(ui, modern):
    ui.tap(lambda text: text in ("◄", "Main menu"), "main menu")
    wait_for(lambda: ui.node_point(lambda text: text.startswith("Profile: ")), "open drawer")
    width, height = map(int, ui.size.split("x"))
    if modern:
        # Reach the end of the drawer so the footer clears the bottom system inset.
        for _ in range(4):
            shell("input", "swipe", width // 3, height * 8 // 10, width // 3, height // 4, 500)
    for _ in range(8):
        version, details = footer(ui)
        if version and (details or ui.variant == "before"):
            break
        shell("input", "swipe", width // 3, height * 8 // 10, width // 3, height // 4, 500)
    else:
        raise AssertionError(f"Could not find the version footer: {version!r}, {details!r}")

    if ui.variant == "after":
        provenance = json.loads((ui.out.parent / "builds.json").read_text())
        commit, timestamp = details.removeprefix("Build ").removesuffix(" UTC").split(" · ")
        assert commit == provenance["after"]["checkout_sha"][:12], details
        datetime.strptime(timestamp, "%Y-%m-%d %H:%M:%S")
    else:
        assert not details, details

    (ui.out / f"{ui.variant}-version.json").write_text(json.dumps({"version": version, "details": details}))
    ui.shot("version-footer")
    shell("input", "tap", width * 95 // 100, height // 2)
    wait_for(lambda: not footer(ui)[0], "drawer closed")


def compare(root):
    for look in ("classic", "modern"):
        before, after = [
            json.loads((root / look / f"{variant}-version.json").read_text())
            for variant in ("before", "after")
        ]
        assert before["version"] == after["version"], (look, before, after)
