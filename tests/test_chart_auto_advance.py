#!/usr/bin/env python3
"""Tests of the automatic switching of the full screen charts (chartjs/chartfullscreen.js).

tests/chart_auto_advance_harness.js runs the real script in Node with a stub of the page and a
clock of its own, so a minute of switching takes no time.

- The switching is off when a chart opens full screen; the counter "i / N" starts and stops it.
- The period is chart_auto_advance_seconds, 1 to 60 seconds, 5 while it was never saved.
- A finger on the screen holds the chart; a swipe switches at once and starts the period again.
- Leaving the full screen stops it, a single chart has no button, and nothing moves in the background.
- A title that does not fit between the buttons goes in the row below them.
- A turn of the screen sizes the chart again, leaving gives its options back.

Run: python3 -m unittest tests/test_chart_auto_advance.py
"""

import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HARNESS = ROOT / "tests/chart_auto_advance_harness.js"


def filled(options):
    """The options without the empty objects: a path made for the big look leaves them, Chart.js ignores them."""
    if not isinstance(options, dict):
        return options
    kept = {key: filled(value) for key, value in options.items()}
    return {key: value for key, value in kept.items() if value != {}}


@unittest.skipUnless(shutil.which("node"), "Node.js is not installed")
class ChartAutoAdvance(unittest.TestCase):
    def run_steps(self, *steps, charts=3, saved=5, growing=(), title=None, options=None,
                  counter_width=None, late=False):
        """The states after the steps, and the keys asked from the settings."""
        data = {"charts": charts, "saved": saved, "growing": list(growing), "title": title, "late": late,
                "options": options, "counterWidth": counter_width, "steps": list(steps)}
        out = subprocess.run(["node", str(HARNESS)], input=json.dumps(data), capture_output=True, text=True,
                             encoding="utf-8", timeout=30)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(out.stderr, "")
        result = json.loads(out.stdout)
        self.asked = result["asked"]
        return result["states"]

    def charts(self, *steps, **page):
        return [state["chart"] for state in self.run_steps(*steps, **page)]

    def test_off_until_the_counter_is_tapped(self):
        state = self.run_steps("open", ["wait", 7000])[-1]
        self.assertEqual((state["chart"], state["icon"], state["place"]), (0, "play", "1 / 3"))
        self.assertEqual(state["label"], "Switch charts automatically, 1 / 3")
        self.assertEqual(self.asked, [])

    def test_switches_after_the_period_and_goes_round(self):
        states = self.run_steps("open", "counter", ["wait", 4999], ["wait", 1], ["wait", 5000], ["wait", 5000])
        self.assertEqual([s["chart"] for s in states], [0, 0, 0, 1, 2, 0])
        self.assertEqual(states[1]["icon"], "pause")
        self.assertEqual(states[1]["label"], "Stop switching charts automatically, 1 / 3")
        self.assertEqual(self.asked, [["chart_auto_advance_seconds"]])

    def test_the_period_comes_from_the_settings(self):
        for saved, seconds in ((1, 1), (12, 12), (60, 60), ("12", 12), (None, 5), (0, 5), (-3, 5), (600, 60)):
            with self.subTest(saved=saved):
                self.assertEqual(self.charts("open", "counter", ["wait", seconds * 1000 - 1], ["wait", 1],
                                             saved=saved), [0, 0, 0, 1])

    def test_the_counter_stops_it(self):
        states = self.run_steps("open", "counter", ["wait", 5000], "counter", ["wait", 7000])
        self.assertEqual((states[-1]["chart"], states[-1]["icon"]), (1, "play"))

    def test_a_finger_holds_the_chart(self):
        for lifted in ("up", "cancel"):
            with self.subTest(lifted=lifted):
                self.assertEqual(self.charts("open", "counter", ["wait", 3000], "down", ["wait", 7000], lifted,
                                             ["wait", 4999], ["wait", 1]), [0, 0, 0, 0, 0, 0, 0, 1])

    def test_a_swipe_switches_at_once_and_starts_the_period_again(self):
        self.assertEqual(self.charts("open", "counter", ["wait", 4000], "left", ["wait", 4999], ["wait", 1]),
                         [0, 0, 0, 1, 1, 2])
        self.assertEqual(self.charts("open", "counter", "right", ["wait", 5000]), [0, 0, 2, 0])

    def test_leaving_the_full_screen_stops_it(self):
        states = self.run_steps("open", "counter", "exit", ["wait", 7000], "open", ["wait", 7000])
        self.assertEqual([s["chart"] for s in states], [0, 0, -1, -1, 0, 0])
        self.assertFalse(states[3]["button"])
        self.assertEqual(states[-1]["icon"], "play")

    def test_a_single_chart_has_no_button(self):
        self.assertFalse(self.run_steps("open", charts=1)[-1]["button"])
        states = self.run_steps("open", "counter", ["hide", 1], ["wait", 7000], charts=2)
        self.assertEqual([s["button"] for s in states], [True, True, False, False])
        self.assertEqual((states[-1]["chart"], states[-1]["icon"]), (0, "play"))

    def test_waits_for_a_chart_that_still_grows(self):
        self.assertEqual(self.charts("open", "counter", ["wait", 5900], "grown", ["wait", 100], growing=[1]),
                         [0, 0, 0, 0, 1])

    def test_a_late_answer_does_not_start_it_again(self):
        # 5 seconds until the answer comes, then its period from that moment
        self.assertEqual(self.charts("open", "counter", ["wait", 5000], "answer", ["wait", 1999], ["wait", 1],
                                     saved=2, late=True), [0, 0, 1, 1, 1, 2])
        for stop in ("counter", "exit"):
            with self.subTest(stop=stop):
                states = self.run_steps("open", "counter", stop, "answer", ["wait", 7000], saved=2, late=True)
                self.assertEqual(states[-1]["chart"], 0 if stop == "counter" else -1)
                self.assertEqual(states[-1]["icon"], "play")

    def test_stands_still_in_the_background(self):
        self.assertEqual(self.charts("open", "counter", "background", ["wait", 7000], "foreground", ["wait", 4999],
                                     ["wait", 1]), [0, 0, 0, 0, 0, 0, 1])

    def test_the_focus_of_the_exit_button_goes_along(self):
        states = self.run_steps("open", "counter", "focus", ["wait", 5000], ["wait", 5000])
        self.assertEqual([s["focus"] for s in states], [-1, -1, 0, 1, 2])
        self.assertEqual(self.run_steps("open", "counter", ["wait", 5000])[-1]["focus"], -1)

    def test_a_skipped_live_refresh_is_drawn_at_the_switch(self):
        states = self.run_steps("open", "counter", ["wait", 5000])
        self.assertEqual([s["pendingDrawn"] for s in states], [1, 1, 2])

    def test_a_title_too_wide_for_the_buttons_goes_below_them(self):
        # 8 px a character in the harness, 411 - 2 * 104 = 203 px between the buttons
        self.assertEqual(self.title("Power"), ("Power", 14))
        self.assertEqual(self.title("Cadence vs Target Cadence of"), (["Cadence vs", "Target Cadence of"], 14))
        self.assertEqual(self.title("Resistance and Target-Resistance-of-Peloton"),
                         ("Resistance and Target-Resistance-of-Peloton", 48))

    def title(self, text, **page):
        title = self.run_steps("open", title=text, **page)[-1]["title"]
        return title["text"], title["top"]

    def test_the_title_keeps_clear_of_a_wide_counter(self):
        # a large font size of the phone: 411 - 2 * (126 + 8 + 4) = 135 px, the longer line needs 136
        self.assertEqual(self.title("Cadence vs Target Cadence of", counter_width=125)[1], 14)
        self.assertEqual(self.title("Cadence vs Target Cadence of", counter_width=126)[1], 48)

    def test_the_zone_names_keep_clear_of_a_title_below_the_buttons(self):
        zones = {"scales": {"y": {"ticks": {"align": "end", "padding": -10}}}}
        wide = "Resistance and Target-Resistance-of-Peloton"
        self.assertEqual(self.run_steps("open", title=wide)[-1]["title"]["bottom"], 12)
        # one label of 17 px above the plot area: 1.2 * 17 rounded up, and 2
        self.assertEqual(self.run_steps("open", title=wide, options=zones)[-1]["title"]["bottom"], 23)

    def test_a_turn_sizes_it_again_and_leaving_gives_the_options_back(self):
        options = {"maintainAspectRatio": True, "scales": {"x": {"ticks": {"maxRotation": 45, "font": {"size": 11}}},
                                                           "y": {"ticks": {"align": "end", "padding": -10}}}}
        text = "Resistance and Target-Resistance-of-Peloton"
        before = dict(options, plugins={"title": {"display": True, "text": text}})
        states = self.run_steps("open", "turn", "turn", "exit", "open", "exit", title=text, options=options)
        self.assertEqual([s["title"] and s["title"]["top"] for s in states], [48, 14, 48, None, 48, None])
        self.assertEqual(states[2]["options"], states[0]["options"])
        self.assertEqual(states[4]["options"], states[0]["options"])
        self.assertFalse(states[0]["options"]["maintainAspectRatio"])
        for closed in (states[3], states[5]):
            self.assertEqual(filled(closed["options"]), before)


if __name__ == "__main__":
    unittest.main()
