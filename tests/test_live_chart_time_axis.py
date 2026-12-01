"""The time axis of the live charts (chartlive.htm, treadmillchartlive.htm): globals.js gives the
ticks (a round step of time, at most 6) and the labels (m:ss in the first hour, hh:mm later,
hh:mm:ss when the step is under a minute), the three page scripts use them for the x axis.

Before, Chart.js took a decimal step (100 s) and the labels were hh:mm: a 5 min workout showed
00:01 00:03 00:05. Run: python -m unittest tests/test_live_chart_time_axis.py (needs Node.js)."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHARTJS = ROOT / "src/inner_templates/chartjs"
PAGE_SCRIPTS = ("dochartlive.js", "dochartliveheart.js", "dotreadmillchartlive.js")

# globals.js in Node, as the page has it; each scale is {min, max} the way Chart.js has it in
# afterBuildTicks, the answer is [[value, label], ...] after afterBuildTicks and the callback
RUNNER = r"""
const fs = require('fs');
const vm = require('vm');
const input = JSON.parse(fs.readFileSync(0, 'utf8'));
const fonts = [];
const context = { location: { host: '', pathname: '/chartjs/chartlive.htm' },
    Chart: { helpers: { toFont: function (f) { return { string: f.size + 'px test' }; } } } };
vm.createContext(context);
vm.runInContext(fs.readFileSync(input.globals, 'utf8'), context);
const out = input.scales.map(function (s) {
    const scale = { min: s.min, max: s.max, ticks: 'untouched' };
    if (s.width) {
        // a canvas where each character is 6 px wide at the font of the ticks
        scale.width = s.width;
        scale.options = { ticks: { font: { size: 12 } } };
        scale.ctx = { font: '', save: function () {}, restore: function () {},
            measureText: function (text) { fonts.push(this.font); return { width: 6 * text.length }; } };
    }
    context.timeAxisTicks(scale);
    if (scale.ticks === 'untouched')
        return 'untouched';
    return scale.ticks.map(function (t) { return [t.value, context.timeAxisLabel(t.value, scale)]; });
});
if (fonts.some(function (f) { return f !== '12px test'; }))
    throw new Error('labels measured not at the font of the ticks: ' + fonts.join(', '));
process.stdout.write(JSON.stringify(out));
"""


def axis(*scales, width=None):
    """[[value, label], ...] per (min, max); with width – an axis that long on a canvas where
    each character is 6 px wide."""
    node = shutil.which("node")
    if node is None:
        raise RuntimeError("Node.js is needed to run globals.js")
    request = {"globals": str(CHARTJS / "globals.js"),
               "scales": [{"min": lo, "max": hi, "width": width} for lo, hi in scales]}
    done = subprocess.run([node, "-e", RUNNER], input=json.dumps(request), capture_output=True,
                          text=True, encoding="utf-8", check=False)
    if done.returncode != 0:
        raise RuntimeError("node failed: " + done.stderr)
    return json.loads(done.stdout)


def labels(ticks):
    return [label for value, label in ticks]


class LiveChartTimeAxis(unittest.TestCase):
    def test_short_program(self):
        # the case of the report: a 5.5 min program, the axis is its length
        ticks = axis((0, 330))[0]
        self.assertEqual([v for v, _ in ticks], [0, 60, 120, 180, 240, 300])
        self.assertEqual(labels(ticks), ["", "1:00", "2:00", "3:00", "4:00", "5:00"])

    def test_first_hour_is_minutes_and_seconds(self):
        self.assertEqual(labels(axis((0, 150))[0]), ["", "0:30", "1:00", "1:30", "2:00", "2:30"])
        self.assertEqual(labels(axis((0, 3599))[0]), ["", "10:00", "20:00", "30:00", "40:00", "50:00"])

    def test_zoom(self):
        # the zoom of dochartlive.js: from 30 s before now to 2 min after it
        self.assertEqual(axis((169, 319))[0],
                         [[180, "3:00"], [210, "3:30"], [240, "4:00"], [270, "4:30"], [300, "5:00"]])

    def test_label_cut_at_the_left_edge_is_left_out(self):
        # the pages draw a label to the left of its tick: 3:00 is 11 s from the left edge of the
        # zoom, 22 px on a 300 px axis, and its 24 px label was cut (":00")
        self.assertEqual(axis((169, 319), width=300)[0],
                         [[180, ""], [210, "3:30"], [240, "4:00"], [270, "4:30"], [300, "5:00"]])
        # 23 s from the edge: 46 px, the label fits
        self.assertEqual(labels(axis((157, 307), width=300)[0])[0], "3:00")
        # after an hour the zoom starts on a tick: 01:09:30 would be drawn left of the axis
        self.assertEqual(labels(axis((4170, 4320), width=300)[0]),
                         ["", "01:10:00", "01:10:30", "01:11:00", "01:11:30", "01:12:00"])

    def test_labels_away_from_the_left_edge_stay(self):
        # the first tick after 0 is a whole step (at least 1/6 of the axis) from the edge
        self.assertEqual(labels(axis((0, 330), width=300)[0]), ["", "1:00", "2:00", "3:00", "4:00", "5:00"])
        self.assertEqual(labels(axis((0, 7200), width=300)[0]),
                         ["", "00:20", "00:40", "01:00", "01:20", "01:40", "02:00"])
        # a very narrow chart: the first label after 0 does not fit either
        self.assertEqual(labels(axis((0, 330), width=100)[0])[:3], ["", "", "2:00"])

    def test_from_an_hour_hours_and_minutes(self):
        self.assertEqual(labels(axis((0, 3600))[0]), ["", "00:10", "00:20", "00:30", "00:40", "00:50", "01:00"])
        self.assertEqual(labels(axis((0, 4000))[0]), ["", "00:15", "00:30", "00:45", "01:00"])
        self.assertEqual(labels(axis((0, 7200))[0]), ["", "00:20", "00:40", "01:00", "01:20", "01:40", "02:00"])

    def test_zoom_after_an_hour_has_seconds(self):
        # 30 s steps after an hour: hh:mm alone would show 01:10 twice
        self.assertEqual(labels(axis((4170, 4320))[0]),
                         ["01:09:30", "01:10:00", "01:10:30", "01:11:00", "01:11:30", "01:12:00"])

    def test_at_most_six_steps(self):
        for hi in (1, 59, 61, 600, 1799, 1801, 5400, 10800, 21600):
            with self.subTest(max=hi):
                ticks = axis((0, hi))[0]
                self.assertLessEqual(len(ticks) - 1, 6)
                values = [v for v, _ in ticks]
                self.assertEqual(values[0], 0)
                self.assertLessEqual(values[-1], hi)

    def test_long_workout_steps_by_an_hour(self):
        self.assertEqual(labels(axis((0, 36000))[0])[1:4], ["01:00", "02:00", "03:00"])

    def test_empty_axis_left_to_chartjs(self):
        # no range yet: the ticks of Chart.js stay
        self.assertEqual(axis((0, 0), (5, 5), (None, 10)), ["untouched", "untouched", "untouched"])

    def test_pages_use_the_time_axis(self):
        for name in PAGE_SCRIPTS:
            with self.subTest(script=name):
                text = (CHARTJS / name).read_text(encoding="utf-8")
                self.assertEqual(text.count("afterBuildTicks: timeAxisTicks"), 1)
                self.assertEqual(text.count("return timeAxisLabel(value, this);"), 1)
                # Chart.js calls the hook from the options of the scale, not from its ticks:
                # in the x block, before its ticks
                x = text.find("x: {")
                hook = text.find("afterBuildTicks: timeAxisTicks")
                ticks = text.find("ticks: {", x)
                self.assertTrue(0 <= x < hook < ticks, "afterBuildTicks is not an option of the x axis")
                # long labels are skipped, not turned (the canvas edge cut them)
                label = text.find("return timeAxisLabel(value, this);")
                self.assertGreater(text.find("maxRotation: 0,", label), label)
                self.assertLess(text.find("maxRotation: 0,", label), text.find("padding: -20,", label))
                # the old hh:mm labels
                self.assertNotIn('Math.floor(value / 3600).toString().padStart(2, "0")', text)

    def test_zoom_leaves_the_ticks_to_the_axis(self):
        # with maxTicksLimit Chart.js keeps that many labels however wide they are: the
        # hh:mm:ss labels of the zoom after an hour ran into each other
        text = (CHARTJS / "dochartlive.js").read_text(encoding="utf-8")
        zoom = text[text.find("function updateZoomRange"):text.find("function refresh()")]
        self.assertTrue(zoom)
        self.assertNotIn("maxTicksLimit =", zoom)
        self.assertNotIn("stepSize =", zoom)

    def test_pages_load_globals_first(self):
        for htm in ("chartlive.htm", "treadmillchartlive.htm"):
            with self.subTest(page=htm):
                text = (CHARTJS / htm).read_text(encoding="utf-8")
                at = text.find('<script src="globals.js"></script>')
                self.assertGreaterEqual(at, 0)
                for name in PAGE_SCRIPTS:
                    tag = '<script src="%s"></script>' % name
                    if tag in text:
                        self.assertLess(at, text.find(tag))


if __name__ == "__main__":
    unittest.main()
