# iFit-Workout - Auto-incline and auto-speed control of treadmill via ADB and OCR for Zwift workouts
# Author: Al Udell
# Revised: January 26, 2024

# zwift-workout.py - take Zwift screenshot, crop speed/incline instruction, OCR speed/incline

# imports
import cv2
import numpy as np
import re
import win32gui
from datetime import datetime
from paddleocr import PaddleOCR
from zwift_ocr_text import detected_words
from PIL import Image, ImageGrab

# Enable DPI aware on Windows
from ctypes import windll
user32 = windll.user32
user32.SetProcessDPIAware()

import sys
import time
import traceback


def read_workout(ocr):
    # Take Zwift screenshot - windowed mode only
    hwnd = win32gui.FindWindow(None, 'Zwift')
    if not hwnd:
        print("Zwift is not running")
        return "None;None"
    x, y, x1, y1 = win32gui.GetClientRect(hwnd)
    x, y = win32gui.ClientToScreen(hwnd, (x, y))
    x1, y1 = win32gui.ClientToScreen(hwnd, (x1, y1))
    screenshot = ImageGrab.grab((x, y, x1, y1))

    # Scale image to 3000 x 2000
    screenshot = screenshot.resize((3000, 2000))

    # Crop image to workout instruction area
    screenwidth, screenheight = screenshot.size

    # Values for Zwift workout instructions
    col1 = int(screenwidth/3000 * 1010)
    row1 = int(screenheight/2000 * 260)
    col2 = int(screenwidth/3000 * 1285)
    row2 = int(screenheight/2000 * 480)

    cropped = screenshot.crop((col1, row1, col2, row2))

    # Convert image to np array
    cropped_np = np.array(cropped)

    # OCR image
    result = ocr.ocr(cropped_np, cls=False, det=True, rec=True)

    # Extract OCR text
    ocr_text = ' '.join(detected_words(result))

    # Mixed targets cannot safely be assigned from number order alone.
    # Hold both values until label-aware parsing is validated against real screens.
    if 'incline' in ocr_text.lower() and 'kph' in ocr_text.lower():
        return 'None;None'

    # Multiple numbers without a proven association are unsafe.
    if len(re.findall(r'-?\d+(?:\.\d+)?', ocr_text)) > 1:
        return 'None;None'

    # Find the incline number
    if "incline" in ocr_text.lower() and re.findall(r'-?\d+(?:\.\d+)?', ocr_text):
        pattern = r'-?\d+(?:\.\d+)?'
        numbers = re.findall(pattern, ocr_text)
        incline = str(float(numbers[0]))
        speedindex = 1
    else:
        incline = 'None'
        speedindex = 0

    # Find the speed number
    if "kph" in ocr_text.lower() and len(re.findall(r'-?\d+(?:\.\d+)?', ocr_text)) > speedindex:
        pattern = r'-?\d+(?:\.\d+)?'
        numbers = re.findall(pattern, ocr_text)
        speed = str(float(numbers[speedindex]))
    else:
        speed = 'None'

    return speed + ";" + incline



def main():
    loop = "--loop" in sys.argv
    ocr = None
    while True:
        try:
            if win32gui.FindWindow(None, 'Zwift'):
                if ocr is None:
                    ocr = PaddleOCR(lang='en', use_gpu=False, show_log=False, det_db_unclip_ratio=2.0, det_db_box_thresh=0.40, drop_score=0.40, rec_algorithm='CRNN', cls_model_dir='paddleocr/ch_ppocr_mobile_v2.0_cls_infer', det_model_dir='paddleocr/en_PP-OCRv3_det_infer', rec_model_dir='paddleocr/en_PP-OCRv3_rec_infer')
                value = read_workout(ocr)
            else:
                value = "None;None"
            print(("QZ_OCR:" if loop else "") + value, flush=True)
        except Exception:
            traceback.print_exc(file=sys.stderr)
            if not loop:
                raise
            print("QZ_OCR_ERROR", flush=True)
            time.sleep(5)
        if not loop:
            return
        time.sleep(0.5)


if __name__ == "__main__":
    main()
