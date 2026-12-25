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
    import re
    # Accept only complete, observed workout instructions. A duration is not
    # a speed target; unknown or mixed text remains rejected.
    instruction = re.fullmatch(
        r'(?:warm\s+up|run\s+at)\s+([0-9]+(?:\.[0-9]+)?)\s+kph\s+for\s+[0-9]+\s+min',
        text.strip(), re.IGNORECASE)
    if instruction:
        value = float(instruction.group(1))
        if math.isfinite(value):
            return str(value) + ';None'
        return 'None;None'
    tokens = text.lower().split()
    if len(tokens) != 2:
        return 'None;None'
    def is_decimal(value):
        value = value.lstrip('+-')
        parts = value.split('.')
        return len(parts) <= 2 and all(part and all('0' <= c <= '9' for c in part) for part in parts)

    try:
        if tokens[1] == 'kph' and is_decimal(tokens[0]):
            value = float(tokens[0])
            if math.isfinite(value) and value >= 0:
                return str(value) + ';None'
        incline_token = tokens[1][:-1] if tokens[1].endswith('%') else tokens[1]
        if tokens[0] == 'incline' and is_decimal(incline_token):
            value = float(incline_token)
            if math.isfinite(value):
                return 'None;' + str(value)
    except ValueError:
        pass
    return 'None;None'

