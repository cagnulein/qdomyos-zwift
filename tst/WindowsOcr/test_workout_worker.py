import contextlib
import ctypes
import importlib.util
import io
import sys
import types
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'src' / 'windows'))


class WorkoutWorkerTest(unittest.TestCase):
    def load_worker(self):
        fake_ctypes = types.SimpleNamespace(user32=types.SimpleNamespace(SetProcessDPIAware=lambda: None))
        window = types.SimpleNamespace(FindWindow=lambda *args: 1, GetClientRect=lambda hwnd: (0, 0, 100, 100), ClientToScreen=lambda hwnd, p: p)
        class Screenshot:
            size = (3000, 2000)
            def resize(self, size): return self
            def crop(self, region): return self
        imagegrab = types.SimpleNamespace(grab=lambda rect: Screenshot())
        class FakeOCR:
            created = 0
            def __init__(self, **kwargs): FakeOCR.created += 1
            def ocr(self, image, **kwargs): return [None, [[None, ('9.9 kph', .99)]]]
        mods = {'cv2': types.ModuleType('cv2'), 'numpy': types.SimpleNamespace(array=lambda x: x), 'win32gui': window,
                'paddleocr': types.SimpleNamespace(PaddleOCR=FakeOCR), 'PIL': types.SimpleNamespace(Image=None, ImageGrab=imagegrab)}
        spec = importlib.util.spec_from_file_location('zwift_workout_test', ROOT / 'src/windows/zwift-workout.py')
        module = importlib.util.module_from_spec(spec)
        with patch.dict(sys.modules, mods), patch.object(ctypes, 'windll', fake_ctypes, create=True):
            spec.loader.exec_module(module)
        return module, FakeOCR

    def test_worker_reuses_model_and_produces_multiple_targets(self):
        worker, ocr_class = self.load_worker()
        out = io.StringIO()
        with patch.object(sys, 'argv', ['zwift-workout.py', '--loop']), patch.object(worker.time, 'sleep', side_effect=[None, StopIteration]), contextlib.redirect_stdout(out):
            with self.assertRaises(StopIteration): worker.main()
        self.assertEqual(ocr_class.created, 1)
        self.assertEqual(out.getvalue().splitlines(), ['QZ_OCR:9.9;None', 'QZ_OCR:9.9;None'])

    def test_worker_recovers_after_ocr_error(self):
        worker, ocr_class = self.load_worker()
        replies = iter([RuntimeError('no reading'), [None, [[None, ('8.2 kph', .99)]]]])
        def read(*args, **kwargs):
            value = next(replies)
            if isinstance(value, Exception): raise value
            return value
        ocr_class.ocr = read
        out, err = io.StringIO(), io.StringIO()
        with patch.object(sys, 'argv', ['zwift-workout.py', '--loop']), patch.object(worker.time, 'sleep', side_effect=[None, None, StopIteration]), contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            with self.assertRaises(StopIteration): worker.main()
        self.assertEqual(ocr_class.created, 1)
        self.assertEqual(out.getvalue().splitlines(), ['QZ_OCR_ERROR', 'QZ_OCR:8.2;None'])
        self.assertIn('no reading', err.getvalue())

    def test_ambiguous_values_do_not_produce_targets(self):
        worker, ocr_class = self.load_worker()
        for text in ('9.9 kph incline 3', 'incline 3 9.9 kph', 'interval 5 9.9 kph', 'interval 5 incline 3'):
            with self.subTest(text=text):
                ocr_class.ocr = lambda self, *args, **kwargs: [[[None, (text, .99)]]]
                self.assertEqual(worker.read_workout(ocr_class()), 'None;None')

    def test_single_targets_must_be_adjacent_to_the_label(self):
        worker, ocr_class = self.load_worker()
        examples = {
            '9.9 kph': '9.9;None',
            'incline 3%': 'None;3.0',
            'lap 5 speed kph': 'None;None',
            '9.9 kph incline 3': 'None;None',
            'target 3 incline': 'None;None',
            'nan kph': 'None;None',
            '1e2 kph': 'None;None',
            '1_0 kph': 'None;None',
            'incline 1e2': 'None;None',
            '-1 kph': 'None;None',
        }
        for text, expected in examples.items():
            with self.subTest(text=text):
                ocr_class.ocr = lambda self, *args, **kwargs: [[[None, (text, .99)]]]
                self.assertEqual(worker.read_workout(ocr_class()), expected)

    def test_worker_missing_window_does_not_initialize_model(self):
        worker, ocr_class = self.load_worker()
        worker.win32gui.FindWindow = lambda *args: 0
        with patch.object(sys, 'argv', ['zwift-workout.py']), contextlib.redirect_stdout(io.StringIO()) as out:
            worker.main()
        self.assertEqual(out.getvalue().strip(), 'None;None')
        self.assertEqual(ocr_class.created, 0)


if __name__ == '__main__': unittest.main()
