import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'src' / 'windows'))
from zwift_ocr_text import detected_words


class OcrTextTest(unittest.TestCase):
    def test_empty_results(self):
        for result in (None, [], [None], [[]], [None, []]):
            with self.subTest(result=result):
                self.assertEqual(detected_words(result), [])

    def test_valid_and_empty_lines(self):
        result = [None, [[[[0, 0]], ('Speed 9.9 kph', .98)]], []]
        self.assertEqual(detected_words(result), ['Speed 9.9 kph'])


if __name__ == '__main__':
    unittest.main()
