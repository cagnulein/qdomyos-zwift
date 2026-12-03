from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parent))
import android_ui_test as ui
import fetch_ui_apks as fetch
import compare_ui_videos as videos
from ui_scenarios import workout_history_6083 as history

class HarnessTests(unittest.TestCase):
    def test_checkout_sha_is_first_checkout_not_pr_head(self):
        actual = "a"*40
        log = "[command]git log -1 --format='%H'\n2026-01-01T00:00:00Z '"+actual+"'\n[command]git log -1 --format='%H'\n'"+("b"*40)+"'"
        self.assertEqual(fetch.checkout_sha(log),actual)
        with self.assertRaises(RuntimeError):
            fetch.checkout_sha("no checkout provenance")
    def test_checkout_sha_accepts_ansi_colored_output(self):
        actual = "a"*40
        log = "[command]git log -1 --format='%H'\n2026-01-01T00:00:00Z \x1b[32m'"+actual+"'\x1b[0m\n"
        self.assertEqual(fetch.checkout_sha(log),actual)

    def test_validate_rejects_bad_inputs(self):
        fetch.validate("123","a"*40,"b"*40)
        with self.assertRaises(ValueError):
            fetch.validate("123; echo bad","a"*40,"b"*40)
    def test_refuse_physical_device(self):
        with patch.object(ui,"adb",return_value=b"List of devices attached\nphone123\tdevice\n"):
            with self.assertRaises(RuntimeError):
                ui.require_emulator()
    def test_allow_one_emulator(self):
        with patch.object(ui,"adb",return_value=b"List of devices attached\nemulator-5554\tdevice\n"), patch.object(ui,"shell",return_value="1"):
            ui.require_emulator()
    def test_fixture_missing_fails(self):
        with tempfile.TemporaryDirectory() as path:
            with self.assertRaises(FileNotFoundError):
                list(history.cases(Path(path)))
    def test_duration_rejects_empty_or_expired(self):
        for value in ("0","186"):
            with patch.object(videos.subprocess,"check_output",return_value=value):
                with self.assertRaises(ValueError):
                    videos.duration(Path("test.mp4"))

    def test_strict_ascii_validation(self):
        for run in ("１２３", "", "1-2"):
            with self.assertRaises(ValueError):
                fetch.validate(run, "a"*40, "b"*40)
        self.assertFalse(fetch.is_sha("a"*39+"G"))
        for name in ("../escape", "a.b", "é", "a/b", ""):
            self.assertFalse(ui.valid_name(name))
            self.assertFalse(ui.valid_scenario(name))
        self.assertTrue(ui.valid_name("classic-170"))
        self.assertTrue(ui.valid_scenario("workout_history_6083"))
        self.assertFalse(ui.valid_scenario("9history"))

    def test_bounds_and_font_scale(self):
        self.assertEqual(ui.bounds_coordinates("[-1,20][300,400]"),[-1,20,300,400])
        for invalid in ("", "[0,2][3]", "[0,2][--3,4]", "[a,2][3,4]"):
            self.assertEqual(ui.bounds_coordinates(invalid), [])
        self.assertEqual(ui.checked_font_scale("1.7"),1.7)
        for invalid in ("nan","inf","0","4"):
            with self.assertRaises(ValueError):
                ui.checked_font_scale(invalid)

    def test_font_scale_applied_and_verified(self):
        with tempfile.TemporaryDirectory() as tmp:
            instance = ui.AndroidUI("before",Path(tmp),"720x1280")
            with patch.object(ui,"shell",side_effect=["","1.7","36","720x1280","320"]) as shell:
                instance.set_font_scale(1.7)
                shell.assert_any_call("settings","put","system","font_scale",1.7)
                self.assertIn('"font_scale": 1.7',(Path(tmp)/"before-device.json").read_text())

    def test_checkpoint_plan_pads_each_segment(self):
        before = [{"name":"history","seconds":2},{"name":"summary","seconds":5}]
        after = [{"name":"history","seconds":4},{"name":"summary","seconds":6}]
        segments = videos.plan_segments(before,after,8,9)
        self.assertEqual([s["label"] for s in segments],["history","summary","end"])
        self.assertEqual(segments[0]["padding"],[48,0])
        self.assertEqual(segments[1]["padding"],[0,24])
        self.assertEqual(segments[2]["padding"],[0,0])
        self.assertEqual(sum(s["frames"] for s in segments),240)

    def test_invalid_checkpoints_fail_closed(self):
        valid = [{"name":"summary","seconds":2}]
        for invalid in ([], [{"name":"other","seconds":2}],
                        [{"name":"summary","seconds":9}],
                        [{"name":"summary","seconds":float("nan")}],
                        [{"name":"summary","seconds":2},{"name":"summary","seconds":3}]):
            with self.assertRaises(ValueError):
                videos.plan_segments(valid,invalid,8,8)

    def test_checkpoint_recorded_by_screenshot(self):
        with tempfile.TemporaryDirectory() as tmp:
            instance = ui.AndroidUI("before",Path(tmp),"720x1280")
            instance.record_started = 10
            with patch.object(ui,"adb",return_value=b"\x89PNG\r\n\x1a\n"), patch.object(ui.time,"monotonic",side_effect=[12,14]):
                instance.shot("summary")
                self.assertEqual(instance.checkpoints,[{"name":"summary","seconds":3}])
                with self.assertRaises(ValueError):
                    instance.shot("summary")

if __name__=="__main__":
    unittest.main()
