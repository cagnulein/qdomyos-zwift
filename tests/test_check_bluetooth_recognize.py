import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).parents[1] / "tools"))
import check_bluetooth_recognize as c

GUARDED = """void bluetooth::deviceDiscovered(const QBluetoothDeviceInfo &device) {
    if (searchDevices || recognizeOnly) {
        for (const QBluetoothDeviceInfo &b : recognizeOnly ? recognizing : qAsConst(devices)) {
            bool isDrumFit = upperDeviceName.endsWith(QStringLiteral("DRUMFIT"));
            if (isDrumFit) {
                isDrumFit = false;
            }
            if (b.name().startsWith(QStringLiteral("M3")) && !m3iBike && filter) {

                if (m3ibike::isCorrectUnit(b)) {
                    if (recognized<m3ibike>())
                        break;
                    m3iBike = new m3ibike(noWriteResistance, noHeartService);
                }
            } else if (fake_bike && !fakeBike) {
                if (recognizeOnly)
                    break;
                fakeBike = new fakebike(noWriteResistance, noHeartService, false);
            } else if (b.name().startsWith(QStringLiteral("I_EL")) && !nordictrackElliptical && filter) { // "{"
                if (recognized<nordictrackelliptical>())
                    break;
                // a comment: new comment(
                nordictrackElliptical = new nordictrackelliptical(noWriteResistance, noHeartService);
            }
#ifndef Q_OS_IOS
            else if (bh_spada_2 && !kettlerCoachRower && filter) {
                if (recognized<kettlercoachrower>())
                    break;
                kettlerCoachRower = new kettlercoachrower();
            }
#endif
            else {
                firstChainMatched = false;
            }
        }
    }
}
"""


def problems(text):
    return [message for line, message in c.check(text)]


class CheckBluetoothRecognizeTest(unittest.TestCase):
    def test_guarded_chain(self):
        self.assertEqual([], c.check(GUARDED))

    def test_branch_without_guard(self):
        text = GUARDED.replace("""                if (recognized<nordictrackelliptical>())
                    break;
""", "")
        found = c.check(text)
        self.assertEqual(1, len(found))
        self.assertEqual(GUARDED.split("\n").index(
            '            } else if (b.name().startsWith(QStringLiteral("I_EL")) && !nordictrackElliptical && filter) { // "{"') + 1,
            found[0][0])
        self.assertIn("if (recognized<nordictrackelliptical>()) break;", found[0][1])

    def test_guard_after_a_side_effect(self):
        text = GUARDED.replace("""                if (recognized<kettlercoachrower>())
                    break;
                kettlerCoachRower""", """                this->stopDiscovery();
                if (recognized<kettlercoachrower>())
                    break;
                kettlerCoachRower""")
        self.assertEqual(1, len(problems(text)))

    def test_guard_of_another_class(self):
        text = GUARDED.replace("recognized<kettlercoachrower>", "recognized<kettlerc12bike>")
        found = problems(text)
        self.assertEqual(1, len(found))
        self.assertIn("recognized<kettlerc12bike>() names a class it does not create", found[0])

    def test_guard_outside_the_leading_if(self):
        text = GUARDED.replace("""                if (m3ibike::isCorrectUnit(b)) {
                    if (recognized<m3ibike>())
                        break;
                    m3iBike""", """                if (m3ibike::isCorrectUnit(b)) {
                    m3iBike""")
        self.assertEqual(1, len(problems(text)))

    def test_created_after_the_leading_if(self):
        text = GUARDED.replace("""                    m3iBike = new m3ibike(noWriteResistance, noHeartService);
                }
""", """                    m3iBike = new m3ibike(noWriteResistance, noHeartService);
                }
                m3iBike2 = new m3ibike(noWriteResistance, noHeartService);
""")
        self.assertEqual(1, len(problems(text)))

    def test_no_loop(self):
        found = problems("void bluetooth::deviceDiscovered(const QBluetoothDeviceInfo &device) {\n}\n")
        self.assertEqual(1, len(found))
        self.assertIn("not found", found[0])

    def test_strip_code_keeps_positions(self):
        text = 'a("{", \'}\'); // }\n/* {\n} */ b;\n#if X {\nc("unclosed\nd;\n'
        stripped = c.strip_code(text)
        self.assertEqual(len(text), len(stripped))
        self.assertEqual(text.count("\n"), stripped.count("\n"))
        self.assertNotIn("{", stripped)
        self.assertNotIn("}", stripped)
        self.assertIn("d;", stripped)

    def test_main(self):
        with tempfile.TemporaryDirectory() as root:
            source = Path(root) / c.SOURCE
            source.parent.mkdir(parents=True)
            source.write_text(GUARDED.replace("if (recognizeOnly)", "if (other)"), encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = c.main([root, "--github"])
            self.assertEqual(1, code)
            self.assertIn("::error file=src/devices/bluetooth.cpp,line=", out.getvalue())

            source.write_text(GUARDED, encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(0, c.main([root]))

    def test_repository(self):
        # the device chain of this repository
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(0, c.main([]))


if __name__ == "__main__":
    unittest.main()
