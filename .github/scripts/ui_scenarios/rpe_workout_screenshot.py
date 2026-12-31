"""Native RPE screenshot regression, with the original Stop confirmation enabled."""
import json
from .stop_workout_screenshot import (
    assert_rpe_jpeg, central_pixels, distance, jpeg_ocr, prepare, run,
)


def rpe_cases(confirm):
    for modern in (True, False):
        look = "modern" if modern else "classic"
        for action in ("save", "skip"):
            yield f"{look}-rpe-{action}", (modern, confirm, action)


def cases(fixtures):
    yield from rpe_cases(True)


def compare(root):
    report = {}
    for case, _ in rpe_cases(True):
        folder = root / case
        for variant in ("before", "after"):
            saved = folder / f"{variant}-workout-email.jpg"
            image = central_pixels(saved)
            home = central_pixels(folder / f"{variant}-dashboard.png")
            modal = central_pixels(folder / f"{variant}-rpe-dialog.png")
            report[f"{case}/{variant}"] = {
                "dashboard_distance": distance(image, home),
                "rpe_distance": distance(image, modal),
                "jpeg_ocr": jpeg_ocr(saved),
            }
    (root / "rpe-jpeg-comparison.json").write_text(json.dumps(report, indent=2))
    for key, data in report.items():
        variant = key.rsplit("/", 1)[1]
        assert_rpe_jpeg(data["jpeg_ocr"], variant)
        if variant == "before":
            assert data["rpe_distance"] < data["dashboard_distance"], (
                "Baseline JPEG does not resemble the actual RPE dialog", key, data)
        else:
            assert data["dashboard_distance"] < data["rpe_distance"], (
                "Candidate JPEG still resembles the RPE dialog", key, data)
