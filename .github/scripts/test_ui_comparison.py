from pathlib import Path
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from unittest.mock import Mock, patch

sys.path.insert(0,str(Path(__file__).resolve().parent))
import android_ui_test as ui
import fetch_ui_apks as fetch
import compare_ui_videos as videos
from ui_scenarios import workout_history_6083 as history
from ui_scenarios import treadmill_speed_presets as presets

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
    def test_history_page_ready_requires_import_button_and_closed_drawer(self):
        instance = Mock()
        button = '<node content-desc="Import workouts" bounds="[10,10][100,50]"/>'
        drawer = '<node text="Workouts History" bounds="[0,0][100,200]"/>'
        hidden_drawer = '<node text="Workouts History" bounds="[0,0][0,0]"/>'
        for nodes, expected in (("",False),(drawer,False),(button+drawer,False),
                                (button,True),(button+hidden_drawer,True)):
            with self.subTest(nodes=nodes):
                instance.tree.reset_mock()
                instance.tree.return_value = ET.fromstring("<hierarchy>"+nodes+"</hierarchy>")
                self.assertEqual(history.history_page_ready(instance),expected)
                instance.tree.assert_called_once_with()

    def test_history_screenshot_waits_for_page(self):
        instance = Mock()
        with patch.object(history,"wait_for",side_effect=RuntimeError("history page not ready")) as wait:
            with self.assertRaises(RuntimeError):
                history.open_history(instance,"history_bike.fit",True)
            self.assertEqual(wait.call_args.args[1:],("history page with the drawer closed",20))
            instance.shot.assert_not_called()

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
        before = [{"name":"history","frame":47},{"name":"summary","frame":119}]
        after = [{"name":"history","frame":95},{"name":"summary","frame":143}]
        segments = videos.plan_segments(before,after,192,216)
        self.assertEqual([s["label"] for s in segments],["history","summary","end"])
        self.assertEqual(segments[0]["padding"],[60,12])
        self.assertEqual(segments[1]["padding"],[12,36])
        self.assertEqual(segments[2]["padding"],[0,0])
        self.assertEqual(sum(s["frames"] for s in segments),264)

    def test_content_matching_uses_actual_frames_not_host_duration(self):
        frames = [bytes([20]*4)]*5 + [bytes([80]*4)]*5
        points = [{"name":"history","seconds":8},{"name":"summary","seconds":15},
                  {"name":"final","seconds":18}]
        shots = [bytes([21]*4),bytes([80]*4),bytes([80]*4)]
        matches = videos.match_checkpoints(points,frames,shots)
        self.assertEqual([p["frame"] for p in matches],[4,9,9])
        self.assertEqual(matches[0]["pixel_error"],1)
        plan = videos.plan_segments(matches,matches,10,10)
        self.assertEqual(plan[-1]["starts"],[9,9])
        self.assertEqual(plan[-1]["ends"],[10,10])
        self.assertEqual(plan[-1]["frames"],1+videos.FPS//2)

    def test_alternate_match_reports_distinct_moment_without_changing_selection(self):
        same = bytes([20]*4)
        almost = bytes([20,20,20,21])
        different = bytes([80]*4)
        frames = [same]*5 + [different]*3 + [almost]*5
        points = [{"name":"history","seconds":2/videos.FPS}]
        match = videos.match_checkpoints(points,frames,[same])[0]
        self.assertEqual(match["frame"],2)
        self.assertEqual(match["matching_span"],{"first_frame":0,"last_frame":4})
        self.assertEqual(match["alternate_match"],{
            "frame":8,"video_seconds":8/videos.FPS,"pixel_error":0.25,
            "error_delta":0.25,"within_match_tolerance":True})

    def test_alternate_match_distinguishes_unambiguous_or_static_recordings(self):
        same = bytes([20]*4)
        frames = [same]*4 + [bytes([80]*4)]*3
        points = [{"name":"summary","seconds":2/videos.FPS}]
        match = videos.match_checkpoints(points,frames,[same])[0]
        self.assertEqual(match["frame"],2)
        self.assertEqual(match["alternate_match"]["frame"],4)
        self.assertFalse(match["alternate_match"]["within_match_tolerance"])
        static = videos.match_checkpoints(points,[same]*5,[same])[0]
        self.assertIsNone(static["alternate_match"])

    def test_alternate_match_respects_checkpoint_order(self):
        same = bytes([20]*4)
        different = bytes([80]*4)
        frames = [same]*3 + [different]*3 + [same]*4
        points = [{"name":"first","seconds":4/videos.FPS},
                  {"name":"second","seconds":8/videos.FPS}]
        matches = videos.match_checkpoints(points,frames,[different,same])
        self.assertEqual([p["frame"] for p in matches],[4,8])
        self.assertEqual(matches[1]["matching_span"]["first_frame"],6)
        self.assertEqual(matches[1]["alternate_match"]["frame"],5)
        self.assertFalse(matches[1]["alternate_match"]["within_match_tolerance"])

    def test_repeated_dialog_matches_before_intervening_dashboard(self):
        modal = bytes([20] * 4)
        earlier_modal = bytes([22] * 4)
        dashboard = bytes([80] * 4)
        rpe = bytes([150] * 4)
        frames = [earlier_modal] * 4 + [dashboard] * 3 + [modal] * 3 + [rpe] * 2
        points = [{"name": "cancel-dialog", "seconds": 2/videos.FPS},
                  {"name": "dashboard", "seconds": 5/videos.FPS},
                  {"name": "confirm-dialog", "seconds": 8/videos.FPS},
                  {"name": "rpe-dialog", "seconds": 10/videos.FPS}]
        # The second modal is the better pixel match, but choosing it for
        # Cancel would strand the dashboard checkpoint in the past.
        matches = videos.match_checkpoints(points, frames, [modal, dashboard, modal, rpe])
        self.assertEqual([p["frame"] for p in matches], [2, 5, 8, 10])
        self.assertEqual(matches[0]["pixel_error"], 2)
        self.assertTrue(all(p["pixel_error"] <= videos.MAX_MATCH_ERROR for p in matches))
        # Never accept a missing intervening dashboard, even if the two
        # dialogs themselves are visually identical.
        with self.assertRaises(ValueError):
            videos.match_checkpoints(points, [modal] * 10 + [rpe] * 2,
                                     [modal, dashboard, modal, rpe])

    def test_content_matching_rejects_missing_or_out_of_order_states(self):
        frames = [bytes([20]*4)]*3 + [bytes([80]*4)]*3
        points = [{"name":"a","seconds":1},{"name":"b","seconds":2}]
        for shots in ([bytes([80]*4),bytes([20]*4)], [bytes([20]*4),bytes([200]*4)]):
            with self.assertRaises(ValueError):
                videos.match_checkpoints(points,frames,shots)

    def test_invalid_checkpoints_fail_closed(self):
        valid = [{"name":"summary","seconds":2}]
        for invalid in ([], [{"name":"summary","seconds":float("nan")}],
                        [{"name":"summary","seconds":2},{"name":"summary","seconds":3}],
                        [{"name":"a","seconds":3},{"name":"b","seconds":2}]):
            with self.assertRaises(ValueError):
                videos.validate_checkpoints(invalid)
        with self.assertRaises(ValueError):
            videos.plan_segments([{"name":"summary","frame":5}],[{"name":"other","frame":5}],10,10)
        with self.assertRaises(ValueError):
            videos.plan_segments([{"name":"summary","frame":10}],[{"name":"summary","frame":5}],10,10)

    def test_checkpoint_recorded_by_screenshot(self):
        with tempfile.TemporaryDirectory() as tmp:
            instance = ui.AndroidUI("before",Path(tmp),"720x1280")
            instance.record_started = 10
            with patch.object(ui,"adb",return_value=b"\x89PNG\r\n\x1a\n"), patch.object(ui.time,"monotonic",side_effect=[12,14]):
                instance.shot("summary")
                self.assertEqual(instance.checkpoints,[{"name":"summary","seconds":3}])
                with self.assertRaises(ValueError):
                    instance.shot("summary")


    def test_speed_preset_scenario_covers_both_uis(self):
        names = [name for name, _ in presets.cases(None)]
        self.assertEqual(names, ["classic-dashboard", "classic-settings", "classic-shortcuts",
                                 "modern-dashboard", "modern-settings", "modern-shortcuts"])
        for modern in (False, True):
            before = presets.config(modern, 5)
            after = presets.config(modern, 10)
            self.assertIn("ui_modern="+str(modern).lower(), before)
            for n in range(1, 6):
                for suffix in ("enabled", "order", "label", "value", "color"):
                    prefix = f"tile_preset_speed_{n}_{suffix}="
                    old = next(line for line in before.splitlines() if line.startswith(prefix))
                    self.assertIn(old, after.splitlines())
            self.assertNotIn("tile_preset_speed_10_", before)
            self.assertNotIn("shortcut_preset_speed_10=", before)
            self.assertIn("tile_preset_speed_10_enabled=true", after)
            self.assertIn("shortcut_preset_speed_10=J", after)

    def test_preset_speed_reads_actual_tile_not_target_or_prefix(self):
        instance = Mock()
        instance.size = "720x1280"
        for text, expected in (("Speed (km/h): 6.0", True),
                               ("Speed (km/h): 6.01", False),
                               ("T.Speed (km/h): 6.0", False),
                               ("Speed (km/h): 1.5", False)):
            instance.tree.return_value = ET.fromstring(
                f'<hierarchy><node content-desc="{text}" bounds="[0,0][100,100]"/></hierarchy>')
            self.assertEqual(presets.displayed_speed(instance, 6.0), expected)
        instance.tree.return_value = ET.fromstring(
            '<hierarchy><node text="Speed (km/h): 6.0" bounds="[0,0][0,0]"/></hierarchy>')
        self.assertFalse(presets.displayed_speed(instance, 6.0))

    def test_legacy_and_extended_preset_values_are_distinct(self):
        self.assertEqual(presets.count(Mock(variant="before")), 5)
        self.assertEqual(presets.count(Mock(variant="after")), 10)
        self.assertEqual(len({presets.speed(n) for n in range(1, 11)}), 10)
        self.assertNotEqual(presets.speed(1), presets.speed(10))
        self.assertEqual(presets.label(10), "Preset-10")

if __name__=="__main__":
    unittest.main()
