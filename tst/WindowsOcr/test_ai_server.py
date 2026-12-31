import contextlib
import ctypes
import io
import runpy
import sys
import types
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'src' / 'windows'))


class AiServerIntegrationTest(unittest.TestCase):
    def run_script(self, predictions):
        window = types.SimpleNamespace(FindWindow=lambda *a: 1, GetClientRect=lambda h: (0, 0, 100, 100), ClientToScreen=lambda h, p: p)
        class Screenshot:
            size = (3000, 2000)
            def resize(self, size): return self
            def crop(self, region): return self
        grab = types.SimpleNamespace(grab=lambda rect: Screenshot())
        cv = types.SimpleNamespace(imwrite=lambda *a: True, IMWRITE_PNG_COMPRESSION=16)
        response = types.SimpleNamespace(json=lambda: {'predictions': predictions})
        modules = {'cv2': cv, 'numpy': types.SimpleNamespace(array=lambda x: x), 'win32gui': window,
                   'requests': types.SimpleNamespace(post=lambda *a, **k: response),
                   'PIL': types.SimpleNamespace(Image=None, ImageGrab=grab)}
        windll = types.SimpleNamespace(user32=types.SimpleNamespace(SetProcessDPIAware=lambda: None))
        output = io.StringIO()
        with patch.dict(sys.modules, modules), patch.object(ctypes, 'windll', windll, create=True), patch('builtins.open', return_value=io.BytesIO(b'image')), contextlib.redirect_stdout(output):
            runpy.run_path(str(ROOT / 'src/windows/zwift-workout-ai-server.py'), run_name='__main__')
        return output.getvalue().strip()

    def test_exact_speed_and_incline(self):
        self.assertEqual(self.run_script([{'label': '9.9 kph'}]), '9.9;None')
        self.assertEqual(self.run_script([{'label': 'incline 3%'}]), 'None;3.0')

    def test_ambiguous_malformed_and_empty_do_not_command(self):
        for predictions in ([{'label': '9.9 kph incline 3'}], [{'label': 'interval 4'}, {'label': '9.9 kph'}], [], [None, {}], None):
            with self.subTest(predictions=predictions):
                self.assertEqual(self.run_script(predictions), 'None;None')


if __name__ == '__main__': unittest.main()
