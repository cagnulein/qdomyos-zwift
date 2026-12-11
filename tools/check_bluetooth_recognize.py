#!/usr/bin/env python3
"""Check that every branch of the device chain of bluetooth::deviceDiscovered() starts with its guard.

  python3 tools/check_bluetooth_recognize.py [root] [--github]

  root      folder with src/, by default the repository this script is in
  --github  also print GitHub annotations with file and line

The lists of devices show the machines QZ recognizes first: bluetooth::recognizeMachine() runs the
device chain for one device found, and each branch that connects a machine stops at its first
line, before it connects anything:

            } else if (b.name().startsWith(QStringLiteral("I_EL")) && !nordictrackElliptical && filter) {
                if (recognized<nordictrackelliptical>())
                    break;

or, for a machine chosen in the settings whatever its name (fake, serial, ANT+, Wi-Fi):

                if (recognizeOnly)
                    break;

A branch without it would connect its machine when it is only recognized: when the list of devices
opens, also a device other than the one chosen in the settings. This check finds such a branch: a
block straight inside the loop over the devices found that creates an object (new X(...)) must
start with the guard, and recognized<X>() must name a class the branch creates. A branch that creates
only inside one if at its start (if (m3ibike::isCorrectUnit(b)) {) starts that if's block with it.
"""
import sys
from pathlib import Path

SOURCE = "src/devices/bluetooth.cpp"
FUNCTION = "void bluetooth::deviceDiscovered("
LOOP = "for (const QBluetoothDeviceInfo &b :"


def strip_code(text):
    """text with comments, string and character literals and preprocessor lines blanked, lines kept"""
    out = []
    i = 0
    n = len(text)
    line_start = True
    while i < n:
        c = text[i]
        if line_start and c in " \t":
            out.append(c)
            i += 1
            continue
        if line_start and c == "#":
            end = text.find("\n", i)
            end = n if end < 0 else end
            out.append(" " * (end - i))
            i = end
            continue
        line_start = c == "\n"
        if text.startswith("//", i):
            end = text.find("\n", i)
            end = n if end < 0 else end
            out.append(" " * (end - i))
            i = end
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:end]))
            i = end
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            if j < n and text[j] == c:
                out.append(c + " " * (j - i - 1) + c)
                i = j + 1
            else:
                # not closed on its line: blanked up to the end of the line
                out.append(c + " " * (min(j, n) - i - 1))
                i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def is_name_char(c):
    return c.isalnum() or c == "_"


def created_classes(code):
    """Classes of the objects created in code (new X(...)), in order"""
    found = []
    start = 0
    while True:
        i = code.find("new ", start)
        if i < 0:
            return found
        start = i + 4
        if i > 0 and is_name_char(code[i - 1]):
            continue
        j = start
        while j < len(code) and code[j] == " ":
            j += 1
        k = j
        while k < len(code) and (is_name_char(code[k]) or code[k] == ":"):
            k += 1
        rest = code[k:].lstrip(" ")
        if k > j and rest.startswith("("):
            found.append(code[j:k])


def guard_class(lines):
    """(class, line index) of the guard that starts a block's lines: "" for "if (recognizeOnly)", None if
    the block does not start with a guard"""
    body = [(index, line.strip()) for index, line in enumerate(lines) if line.strip()]
    if len(body) < 2 or body[1][1] != "break;":
        return None
    first = body[0][1].replace(" ", "")
    if first == "if(recognizeOnly)":
        return ""
    if first.startswith("if(recognized<") and first.endswith(">())"):
        return first[len("if(recognized<"):-len(">())")]
    return None


def leading_if_block(code):
    """(block, rest) of code that starts with an if and its block: block is the code inside its braces,
    rest the code before and after it; None if code starts with another statement"""
    start = len(code) - len(code.lstrip())
    if not code[start:].startswith("if"):
        return None
    opening = code.find("{", start)
    if opening < 0 or ";" in code[start:opening]:
        return None
    depth = 0
    for i in range(opening, len(code)):
        if code[i] == "{":
            depth += 1
        elif code[i] == "}":
            depth -= 1
            if depth == 0:
                return code[opening + 1:i], code[:opening + 1] + code[i:]
    return None


def block_problem(code):
    """Why the block of a branch does not start with its guard, None if it does or creates nothing"""
    classes = created_classes(code)
    if not classes:
        return None
    lines = code.split("\n")
    # The block starts after its "{": its first line is the rest of the line of the branch
    guard = guard_class(lines[1:])
    if guard is None:
        nested = leading_if_block("\n".join(lines[1:]))
        if nested and not created_classes(nested[1]):
            return block_problem(nested[0])
        return f"does not start with: if (recognized<{classes[0]}>()) break;"
    if guard and guard not in classes:
        return f"recognized<{guard}>() names a class it does not create (it creates: {', '.join(classes)})"
    return None


def chain_blocks(text):
    """(first line, last line, lines) of each block straight inside the loop over the devices found of
    deviceDiscovered(), numbered from 1; None if the loop is not found"""
    code = strip_code(text)
    function = text.find(FUNCTION)
    if function < 0:
        return None
    loop = text.find(LOOP, function)
    if loop < 0:
        return None
    opening = code.find("{", loop)
    if opening < 0:
        return None
    blocks = []
    depth = 0
    start = None
    for i in range(opening, len(code)):
        c = code[i]
        if c == "{":
            depth += 1
            if depth == 2:
                start = i + 1
        elif c == "}":
            if depth == 2:
                first = text.count("\n", 0, start) + 1
                last = text.count("\n", 0, i) + 1
                blocks.append((first, last, code[start:i]))
            depth -= 1
            if depth == 0:
                return blocks
    return None


def check(text):
    """(line, message) of each branch without its guard, or [(0, message)] if the chain is not found"""
    blocks = chain_blocks(text)
    if not blocks:
        return [(0, "the loop over the devices found of bluetooth::deviceDiscovered() was not found")]
    problems = []
    for first, last, code in blocks:
        problem = block_problem(code)
        if problem:
            problems.append((first, f"the branch of lines {first}-{last} {problem}"))
    return problems


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    github = "--github" in argv
    paths = [a for a in argv if a != "--github"]
    root = Path(paths[0]) if paths else Path(__file__).resolve().parents[1]
    path = root / SOURCE
    if not path.exists():
        print(f"{path} not found")
        return 2
    problems = check(path.read_text(encoding="utf-8", errors="replace"))
    for line, message in problems:
        print(f"{SOURCE}:{line}: {message}")
        if github:
            print(f"::error file={SOURCE},line={line}::{message}")
    print(f"branches without their guard: {len(problems)}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
