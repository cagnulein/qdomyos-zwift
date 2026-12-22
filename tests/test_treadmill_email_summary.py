"""Exercise the chart summary and the email chart selection policy."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

from tests.test_chart_smoothing import session, request_for, harness, DOCHART

ROOT = pathlib.Path(__file__).resolve().parents[1]


class TreadmillSummaryTest(unittest.TestCase):
    def render(self, distances, grades, device=1, miles=False):
        rows = session(len(distances), device, -1, 0, 7)
        for row, distance, grade in zip(rows, distances, grades):
            row['distance'] = distance
            row['inclination'] = grade
        request = request_for(None, DOCHART, rows)
        request['settings']['miles_unit'] = miles
        return harness(request)['renders'][0]['texts']

    def test_flat_and_first_nonzero_sample(self):
        summary = self.render([0.001, 0.002, 0.003], [0, 0, 0])
        self.assertEqual(summary['.summary_run_pace'], '11:07 min/km')
        self.assertEqual(summary['.summary_run_gap'], '11:07 min/km')
        self.assertEqual(summary['.summary_run_incline'], '0.0 %')

    def test_uphill_gap_and_imperial(self):
        summary = self.render([0, .001, .002], [10, 10, 10])
        self.assertEqual(summary['.summary_run_pace'], '16:40 min/km')
        self.assertEqual(summary['.summary_run_gap'], '10:03 min/km')
        self.assertEqual(summary['.summary_run_incline'], '10.0 %')
        miles = self.render([0, .001, .002], [10, 10, 10], miles=True)
        self.assertEqual(miles['.summary_run_gap'], '16:11 min/mi')

    def test_incomplete_grade_reset_and_no_distance(self):
        for distance, grade in [([0, .001, .002], [0, None, 0]),
                                ([0, .002, .001], [0, 0, 0]),
                                ([0, 0, 0], [0, 0, 0])]:
            with self.subTest(distance=distance, grade=grade):
                self.assertEqual(self.render(distance, grade)['.summary_run_gap'], '—')

    def test_bike_does_not_compute_treadmill_summary(self):
        self.assertNotIn('.summary_run_gap', self.render([0, .001, .002], [0, 0, 0], device=2))

    def test_email_selection_cpp(self):
        # Compile and call the actual filename predicate with a small QString stand-in.
        source = (ROOT / 'src/homeform.cpp').read_text()
        predicate = source.split('static bool excludeTreadmillEmailChart(', 1)[1].split('\n}\n', 1)[0]
        cpp = '''#include <string>\n#include <cassert>\nstruct QString { std::string s; bool endsWith(const char *p) const { std::string x(p); return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0; } };\n#define QStringLiteral(x) x\nstatic bool excludeTreadmillEmailChart(''' + predicate + '''\n}\nint main() {\n'''
        for filename, treadmill, excluded in [
            ('date_resistance.png', True, True), ('date_pelotonresistance.png', True, True),
            ('date_resistance.png', False, False), ('date_pelotonresistance.png', False, False),
            ('date_power_badge.png', True, False), ('date_speed.png', True, False),
            ('date_resistance.jpg', True, False), ('date.jpg', True, False)]:
            cpp += 'assert(excludeTreadmillEmailChart({"%s"}, %s) == %s);\n' % (
                filename, str(treadmill).lower(), str(excluded).lower())
        cpp += '}\n'
        if not shutil.which('c++'):
            self.skipTest('C++ compiler unavailable')
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp)
            (path / 'test.cpp').write_text(cpp)
            subprocess.run(['c++', '-std=c++11', str(path / 'test.cpp'), '-o', str(path / 'test')], check=True)
            subprocess.run([str(path / 'test')], check=True)


if __name__ == '__main__':
    unittest.main()
