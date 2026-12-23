import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'src' / 'windows'))
from zwift_ocr_text import parse_workout_targets


class RealWorkoutFormatsTest(unittest.TestCase):
    def test_observed_speed_instructions(self):
        for text, expected in [('Warm Up 5.8 kph for 6 min', '5.8;None'),
                               ('Warm Up 6.0 kph for 6 min', '6.0;None'),
                               ('run at 7.8 kph for 3 min', '7.8;None'),
                               ('run at 6.0 kph for 2 min', '6.0;None')]:
            with self.subTest(text=text):
                self.assertEqual(parse_workout_targets(text), expected)

    def test_ambiguous_or_damaged_instructions_do_not_command(self):
        for text in ['Warm Up 6.0. kph for 6 min', 'run at 7.8 kph for 3 min incline 2',
                     'run at 7.8 kph for 3 min 10 kph', 'run at kph for 3 min',
                     'interval 5 run at 7.8 kph for 3 min', 'run at -7.8 kph for 3 min',
                     'run at 1e2 kph for 3 min', 'run at 7.8 kph for 3',
                     'run at 7.8 kph for 3 min extra', '']:
            with self.subTest(text=text):
                self.assertEqual(parse_workout_targets(text), 'None;None')


if __name__ == '__main__':
    unittest.main()
