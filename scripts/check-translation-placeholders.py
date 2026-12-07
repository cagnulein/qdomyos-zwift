#!/usr/bin/env python3
"""Reject placeholder regressions in new or edited Qt TS translations."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

TOKEN = re.compile(r"%(?:L?[1-9][0-9]?|L?n)")


def text(element):
    return "".join(element.itertext()) if element is not None else ""


def messages(root):
    for context in root.findall("context"):
        for message in context.findall("message"):
            translation = message.find("translation")
            if translation is None:
                continue
            if translation.get("type") in ("vanished", "obsolete"):
                continue
            source = text(message.find("source"))
            key = (context.findtext("name"), source, message.findtext("comment"),
                   message.get("id"), message.get("numerus"))
            forms = translation.findall("numerusform")
            values = tuple(text(form) for form in forms) if forms else (text(translation),)
            yield key, (translation.get("type"), values)


def regressions(current, baseline):
    previous = dict(messages(baseline)) if baseline is not None else {}
    for key, value in messages(current):
        if previous.get(key) == value:
            continue
        status, forms = value
        expected = Counter(TOKEN.findall(key[1]))
        for form in forms:
            if not form and status == "unfinished":
                continue
            actual = Counter(TOKEN.findall(form))
            if actual != expected:
                yield key, expected, actual


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", default="HEAD")
    args = parser.parse_args()
    subprocess.run(["git", "rev-parse", "--verify", args.base + "^{commit}"],
                   check=True, stdout=subprocess.DEVNULL)
    count = 0
    for path in sorted(Path("src/translations").glob("qdomyos-zwift_*.ts")):
        old = subprocess.run(["git", "show", f"{args.base}:{path.as_posix()}"],
                             capture_output=True)
        baseline = ET.fromstring(old.stdout) if old.returncode == 0 else None
        for key, expected, actual in regressions(ET.parse(path).getroot(), baseline):
            print(f"{path}: {key[0]}: {key[1]!r}: expected {dict(expected)}, got {dict(actual)}")
            count += 1
    print(f"Translation placeholder regressions: {count}")
    return bool(count)


if __name__ == "__main__":
    sys.exit(main())
