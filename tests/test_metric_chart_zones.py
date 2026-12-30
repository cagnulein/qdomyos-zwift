#!/usr/bin/env python3
"""Tests of the power zones and of the time marks on the charts of a program (chartjs/qzmetriccharts.js).

tests/metric_charts_harness.js runs the real script in Node with a stub of the page and gives back what it
passes to Chart.js.

- Alone on its chart the power has the fill of its zones and a thin edge on top of each step, not on its sides.
- A ramp changes a little every second: it keeps its edge.
- The edge is at least 3:1 on the card, light or dark.
- Without zones, on a shared chart and for the other metrics the line stays as it was.
- The marks of the time axis are at round minutes and have room.

Run: python3 -m unittest tests/test_metric_chart_zones.py
"""

import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/metric_charts_harness.js"
ZONES = [{"from": 0, "color": "white"}, {"from": 112, "color": "limegreen"}, {"from": 152, "color": "gold"},
         {"from": 242, "color": "orangered"}]
GREEN, GOLD, RED = "rgba(50,205,50,0.6)", "rgba(255,215,0,0.6)", "rgba(255,69,0,0.6)"
BLUE = "#3b82f6"


def points(values):
    return [{"x": x, "y": y} for x, y in enumerate(values)]


def power(values, zones=ZONES):
    series = {"key": "power", "label": "Power", "unit": "W", "color": BLUE, "points": points(values)}
    if zones is not None:
        series["zones"] = zones
    return series


def contrast(rgb, card):
    def luminance(colour):
        parts = [v / 255 for v in colour]
        parts = [v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4 for v in parts]
        return 0.2126 * parts[0] + 0.7152 * parts[1] + 0.0722 * parts[2]
    a, b = sorted((luminance(rgb), luminance(card)), reverse=True)
    return (a + 0.05) / (b + 0.05)


@unittest.skipUnless(shutil.which("node"), "Node.js is not installed")
class MetricChartZones(unittest.TestCase):
    def run_charts(self, *series, colors=None, axes=()):
        payload = {"totalSeconds": len(series[0]["points"]), "series": list(series)}
        out = subprocess.run(["node", str(HARNESS)], input=json.dumps({"payload": payload, "colors": colors, "axes": list(axes)}),
                             capture_output=True, text=True, encoding="utf-8", timeout=30)
        self.assertEqual(out.returncode, 0, out.stderr)
        return json.loads(out.stdout)

    def styles(self, *series, **kwargs):
        return self.run_charts(*series, **kwargs)["charts"][0]["datasets"][0]["styles"]

    def test_steps_have_the_fill_of_their_zone(self):
        fills = [s["fill"] for s in self.styles(power([130, 130, 160, 160, 250, 250]))]
        self.assertEqual(fills, [GREEN, GREEN, GOLD, GOLD, RED])

    def test_the_limit_is_in_the_upper_zone(self):
        self.assertEqual([s["fill"] for s in self.styles(power([151, 151, 152, 152]))], [GREEN, GREEN, GOLD])

    def test_the_edge_is_on_top_and_not_on_the_sides(self):
        edges = [s["edge"] == "transparent" for s in self.styles(power([146, 146, 250, 250, 146, 146]))]
        self.assertEqual(edges, [False, True, False, True, False])

    def test_a_ramp_keeps_its_edge(self):
        styles = self.styles(power([100 + i / 5 for i in range(500)]))
        self.assertNotIn("transparent", [s["edge"] for s in styles])
        self.assertEqual(len({s["fill"] for s in styles}), 3)

    def test_the_edge_is_seen_on_the_card(self):
        for card in ("#fff", "#1b1e24"):
            short = card if len(card) == 7 else "#" + "".join(c * 2 for c in card[1:])
            ground = [int(short[i:i + 2], 16) for i in (1, 3, 5)]
            for watts in (100, 130, 160, 250):
                edge = self.styles(power([watts] * 2), colors={"surface": card, "muted": "#a2a8b3" if card != "#fff" else "#666"})[0]["edge"]
                rgb = [int(v) for v in edge[len("rgb("):-1].split(",")]
                self.assertGreaterEqual(contrast(rgb, ground), 3, (card, watts, edge))

    def test_the_line_stays_without_zones(self):
        for zones in (None, []):
            dataset = self.run_charts(power([130, 130, 250], zones))["charts"][0]["datasets"][0]
            self.assertEqual((dataset["line"], dataset["width"]), (BLUE, 2))
            self.assertEqual([s["fill"] for s in dataset["styles"]], [None, None])

    def test_other_metrics_stay(self):
        cadence = {"key": "cadence", "label": "Cadence", "color": "#f59e0b", "points": points([90, 90, 80])}
        charts = self.run_charts(power([130, 130, 250]), cadence)["charts"]
        self.assertEqual([c["datasets"][0]["label"] for c in charts], ["Power", "Cadence"])
        self.assertEqual(charts[1]["datasets"][0]["styles"][0]["fill"], None)

    def test_an_open_ended_step_stays_dashed(self):
        series = power([130, 130, 130])
        series["points"][1]["openEnded"] = True
        self.assertEqual([s["dash"] for s in self.styles(series)], [[6, 5], [6, 5]])

    def test_the_marks_are_at_round_minutes(self):
        axes = [{"min": 0, "max": 3059, "width": 290}, {"min": 0, "max": 7199, "width": 290},
                {"min": 0, "max": 1799, "width": 290}, {"min": 0, "max": 40, "width": 290}]
        marks = self.run_charts(power([130, 130]), axes=axes)["marks"]
        self.assertEqual(marks[0], [0, 600, 1200, 1800, 2400, 3000])
        self.assertEqual(marks[1], [0, 1800, 3600, 5400])
        self.assertEqual(marks[2], [0, 300, 600, 900, 1200, 1500])
        self.assertEqual(marks[3], [0, 10, 20, 30, 40])

    def test_an_empty_axis_keeps_its_own_marks(self):
        axes = [{"min": 0, "max": 0, "width": 290}, {"min": 0, "max": 600, "width": 0}]
        self.assertEqual(self.run_charts(power([130, 130]), axes=axes)["marks"], [None, None])


if __name__ == "__main__":
    unittest.main()
