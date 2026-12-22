"""Helpers for PaddleOCR results, which may contain empty detections."""


def detected_words(result):
    words = []
    for line in result or []:
        for word in line or []:
            if word and len(word) > 1 and word[1] and word[1][0]:
                words.append(word[1][0])
    return words


def parse_workout_targets(text):
    """Return targets only for an unambiguous single label and value.

    Mixed targets and text containing other words are intentionally rejected
    pending fixtures captured from real Zwift workout screens.
    """
    import math
    tokens = text.lower().split()
    if len(tokens) != 2:
        return 'None;None'
    try:
        if tokens[1] == 'kph':
            value = float(tokens[0])
            if math.isfinite(value) and value >= 0:
                return str(value) + ';None'
        if tokens[0] == 'incline':
            value = float(tokens[1][:-1] if tokens[1].endswith('%') else tokens[1])
            if math.isfinite(value):
                return 'None;' + str(value)
    except ValueError:
        pass
    return 'None;None'
