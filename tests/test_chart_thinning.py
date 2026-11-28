#!/usr/bin/env python3
"""Regression tests for the thinning of the chart lines on the Charts page (thinLines in
src/inner_templates/chartjs/dochart.js).

A long workout keeps the lowest and the highest point of each slice of the time axis. While the
workout runs, the page is open and redrawn every second with one point more. The slices must
stand still: a new point may change only the end of the line, not the peaks along the whole
line (before, the slices were length / slices points long, and every new point moved them all).

The page is run by tests/chart_smoothing_harness.js: a screen of 1080 x 2400, so 1200 slices,
and the lines are thinned from 2401 points on.

Run: python3 -m unittest tests/test_chart_thinning.py
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_chart_smoothing import lines, run_page, session  # noqa: E402

SLICES = 1200  # Math.max(innerWidth, innerHeight) / 2 of the harness
# 2 h 45 min with a pause: slices of 2 points up to 4800 points, of 4 up to 9600, of 8 after
POINTS = session(9900, 2, 3000, 90, 7)
# the end of the line a new point may change: the last slice (at most 8 points long here)
TAIL = 16


def drawn(count):
    """(canvas, index) -> the points of the line on the page drawn with the first `count` points
    of the session (the setting Off)."""
    return {key: line["data"] for key, line in lines(run_page(POINTS[:count], None)[0]).items()}


def head(data, count):
    """The points of a drawn line before the last TAIL points of the session."""
    end = POINTS[count - TAIL]
    limit = end["elapsed_h"] * 3600 + end["elapsed_m"] * 60 + end["elapsed_s"]
    return [p for p in data if isinstance(p, dict) and p.get("x", limit) < limit]


class ChartThinningTest(unittest.TestCase):
    def test_new_point_changes_only_the_end(self):
        """The page redrawn with one point more (as every second of a running workout): every
        line is the same up to its end."""
        for count in (2401, 4000, 7301, 9601):
            before, after = drawn(count), drawn(count + 1)
            self.assertEqual(set(before), set(after))
            for key in before:
                if not isinstance(before[key], list) or not before[key] or not isinstance(before[key][0], dict):
                    continue  # the power distribution: bars, not a line
                with self.subTest(points=count, line=key):
                    self.assertEqual(head(after[key], count), head(before[key], count))

    def test_twice_longer_slices_only_drop_points(self):
        """At 9601 points the slices get twice as long: the line keeps only points it had."""
        before, after = drawn(9600), drawn(9601)
        for key in (("canvasHeart", 0), ("canvas", 0), ("canvasCadence", 0)):
            with self.subTest(line=key):
                kept = head(after[key], 9601)
                self.assertTrue(kept)
                self.assertTrue(all(p in before[key] for p in kept), key)
                self.assertLess(len(kept), len(head(before[key], 9601)))

    def test_peaks_stay(self):
        """The highest and the lowest heart rate of the session are on the thinned line. The
        heart chart has one line without gaps, so it keeps one or two points a slice, and there
        are SLICES to 2 * SLICES slices: never fewer than asked."""
        for count in (2401, 4800, 4801, 7300, 9600, 9601, 9900):
            heart = drawn(count)[("canvasHeart", 0)]
            values = [p["heart"] for p in POINTS[:count]]
            with self.subTest(points=count):
                self.assertLess(len(heart), count)
                self.assertGreaterEqual(len(heart), SLICES)
                self.assertLessEqual(len(heart), 4 * SLICES)
                self.assertEqual(max(p["y"] for p in heart), max(values))
                self.assertEqual(min(p["y"] for p in heart), min(values))

    def test_short_session_is_not_thinned(self):
        heart = drawn(2400)[("canvasHeart", 0)]
        self.assertEqual([p["y"] for p in heart], [p["heart"] for p in POINTS[:2400]])


if __name__ == "__main__":
    unittest.main()
