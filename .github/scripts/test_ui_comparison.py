import importlib.util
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

if __name__=="__main__":
    unittest.main()
