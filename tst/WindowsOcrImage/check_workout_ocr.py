"""OCR the anonymized workout crops from Taras on the Windows OCR runner."""
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image
from paddleocr import PaddleOCR

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "src" / "windows"))
from zwift_ocr_text import detected_words, parse_workout_targets


class WorkoutImageOcrTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ocr = PaddleOCR(lang="en", use_gpu=False, show_log=False,
                            det_db_unclip_ratio=2.0, det_db_box_thresh=0.40,
                            drop_score=0.40, rec_algorithm="CRNN",
                            cls_model_dir="paddleocr/ch_ppocr_mobile_v2.0_cls_infer",
                            det_model_dir="paddleocr/en_PP-OCRv3_det_infer",
                            rec_model_dir="paddleocr/en_PP-OCRv3_rec_infer")

    def test_workout_crops_from_zwift(self):
        for name, expected in (("warmup.png", "5.8;None"), ("run.png", "7.8;None")):
            with self.subTest(image=name):
                image = np.array(Image.open(Path(__file__).parent / "fixtures" / name).convert("RGB"))
                words = detected_words(self.ocr.ocr(image, cls=False, det=True, rec=True))
                actual = parse_workout_targets(" ".join(words))
                self.assertEqual(actual, expected, msg="OCR words: " + repr(words))


if __name__ == "__main__":
    unittest.main()
