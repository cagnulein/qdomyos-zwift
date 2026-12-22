"""Helpers for PaddleOCR results, which may contain empty detections."""


def detected_words(result):
    words = []
    for line in result or []:
        for word in line or []:
            if word and len(word) > 1 and word[1] and word[1][0]:
                words.append(word[1][0])
    return words
