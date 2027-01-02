#!/usr/bin/env python3
"""Tests of the power zones and of the time marks on the charts of a program (chartjs/qzmetriccharts.js).

tests/metric_charts_harness.js runs the real script in Node with a stub of the page and gives back what it
passes to Chart.js.

- Alone on its chart the power has the fill of its zones and a thin edge on top of each step, not on its sides,
  drawn in one path for each zone, however often the power changes.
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
    def run_charts(self, *series, colors=None, axes=(), together=None):
        payload = {"totalSeconds": len(series[0]["points"]), "series": list(series)}
        data = {"payload": payload, "colors": colors, "axes": list(axes), "together": together}
        out = subprocess.run(["node", str(HARNESS)], input=json.dumps(data), capture_output=True, text=True,
                             encoding="utf-8", timeout=30)
        self.assertEqual(out.returncode, 0, out.stderr)
        return json.loads(out.stdout)

    def drawn(self, values, **kwargs):
        return self.run_charts(power(values), **kwargs)["charts"][0]["drawn"]

    def fills(self, values, **kwargs):
        """{colour: [(first second, last second), ...]}"""
        return {f["style"]: [(part[0][0], part[-1][0]) for part in f["lines"]] for f in self.drawn(values, **kwargs)["fills"]}

    def edges(self, values, **kwargs):
        """The lines of the edges, from the left"""
        return sorted(line for stroke in self.drawn(values, **kwargs)["strokes"] for line in stroke["lines"])

    def test_steps_have_the_fill_of_their_zone(self):
        self.assertEqual(self.fills([130, 130, 160, 160, 250, 250]), {GREEN: [(0, 2)], GOLD: [(2, 4)], RED: [(4, 5)]})

    def test_the_fill_goes_down_to_the_bottom(self):
        self.assertEqual(self.drawn([130, 130])["fills"][0]["lines"], [[[0, 0], [0, 130], [1, 130], [1, 0]]])

    def test_the_limit_is_in_the_upper_zone(self):
        self.assertEqual(self.fills([151, 151, 152, 152]), {GREEN: [(0, 2)], GOLD: [(2, 3)]})

    def test_the_lowest_zone_is_grey(self):
        self.assertEqual(self.fills([100, 100]), {"rgba(102,102,102,0.6)": [(0, 1)]})
        self.assertEqual(self.fills([100, 100], colors={"muted": "#a2a8b3"}), {"rgba(162,168,179,0.6)": [(0, 1)]})

    def test_a_part_without_a_target_stays_empty(self):
        values = [130, 130, -1, -1, 130, 130]
        self.assertEqual(self.fills(values), {GREEN: [(0, 1), (4, 5)]})
        self.assertEqual(self.edges(values), [[[0, 130], [1, 130]], [[4, 130], [5, 130]]])

    def test_the_edge_is_on_top_and_not_on_the_sides(self):
        self.assertEqual(self.edges([146, 146, 250, 250, 146, 146]),
                         [[[0, 146], [1, 146]], [[2, 250], [3, 250]], [[4, 146], [5, 146]]])

    def test_a_ramp_keeps_its_edge(self):
        edges = self.edges([100 + i / 5 for i in range(500)])
        self.assertEqual(len(edges), 3)
        for left, right in zip(edges, edges[1:]):
            self.assertEqual(left[-1], right[0])

    def test_the_edge_is_seen_on_the_card(self):
        for card, muted in (("#ffffff", "#666666"), ("#1b1e24", "#a2a8b3")):
            ground = [int(card[i:i + 2], 16) for i in (1, 3, 5)]
            for watts in (100, 130, 160, 250):
                edge = self.drawn([watts] * 2, colors={"surface": card, "muted": muted})["strokes"][0]["style"]
                rgb = [int(v) for v in edge[len("rgb("):-1].split(",")]
                self.assertGreaterEqual(contrast(rgb, ground), 3, (card, watts, edge))

    def test_a_change_every_second_is_still_one_path_for_a_zone(self):
        drawn = self.drawn([130 if i % 2 else 250 for i in range(3600)])
        self.assertLessEqual(drawn["calls"], 3 * len(ZONES))

    def test_the_line_is_left_to_the_zones(self):
        dataset = self.run_charts(power([130, 130]))["charts"][0]["datasets"][0]
        self.assertEqual((dataset["width"], dataset["fill"]), (0, False))

    def test_the_line_stays_without_zones(self):
        for zones in (None, []):
            chart = self.run_charts(power([130, 130, 250], zones))["charts"][0]
            self.assertEqual(chart["datasets"], [{"label": "Power", "line": BLUE, "width": 2, "fill": True}])
            self.assertEqual(chart["drawn"]["calls"], 0)

    def cadence(self):
        return {"key": "cadence", "label": "Cadence", "color": "#f59e0b", "points": points([90, 90, 80])}

    def test_other_metrics_stay(self):
        charts = self.run_charts(power([130, 130, 250]), self.cadence())["charts"]
        self.assertEqual([c["datasets"][0]["label"] for c in charts], ["Power", "Cadence"])
        self.assertEqual((charts[1]["datasets"][0]["width"], charts[1]["drawn"]["calls"]), (2, 0))

    def test_a_shared_chart_has_lines(self):
        charts = self.run_charts(power([130, 130, 250]), self.cadence(), together=["power", "cadence"])["charts"]
        self.assertEqual([[(d["label"], d["width"]) for d in c["datasets"]] for c in charts], [[("Power", 2), ("Cadence", 2)]])
        self.assertEqual(charts[0]["drawn"]["calls"], 0)

    def test_an_open_ended_step_is_dashed(self):
        series = power([130] * 5)
        series["points"][3]["openEnded"] = series["points"][4]["openEnded"] = True
        strokes = self.run_charts(series)["charts"][0]["drawn"]["strokes"]
        self.assertEqual([(s["dash"], s["lines"][0][0][0], s["lines"][0][-1][0]) for s in strokes], [([], 0, 2), ([6, 5], 2, 4)])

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
