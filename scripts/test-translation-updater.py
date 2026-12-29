#!/usr/bin/env python3
"""Exercise the actual translation updater on a minimal cross-context fixture."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET


UPDATER = Path(__file__).resolve().with_name("update-translations.sh")
CATALOG = """<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="it_IT">
<context>
    <name>Existing</name>
    <message>
        <source>Classic</source>
        <translation>Classico</translation>
    </message>
</context>
<context>
    <name>Other</name>
    <message>
        <source>Classic</source>
        <translation type="unfinished"></translation>
    </message>
</context>
</TS>
"""


def read_messages(catalog):
    return {
        (context.findtext("name"), message.findtext("source")):
        (message.find("translation").get("type"), message.findtext("translation"))
        for context in ET.parse(catalog).getroot().findall("context")
        for message in context.findall("message")
    }


def main():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "scripts").mkdir()
        (root / "src").mkdir()
        updater = root / "scripts" / UPDATER.name
        shutil.copyfile(UPDATER, updater)
        (root / "src" / "qdomyos-zwift.pri").write_text(
            "SOURCES += fixture.cpp\nTRANSLATIONS += fixture_it.ts\n",
            encoding="utf-8",
        )
        (root / "src" / "fixture.cpp").write_text(
            '#include <QtCore/QCoreApplication>\n'
            'const char *a = QT_TRANSLATE_NOOP("Existing", "Classic");\n'
            'const char *b = QT_TRANSLATE_NOOP("Other", "Classic");\n'
            'const char *c = QT_TRANSLATE_NOOP("Other", "Build %1 UTC");\n',
            encoding="utf-8",
        )
        catalog = root / "src" / "fixture_it.ts"
        catalog.write_text(CATALOG, encoding="utf-8")
        version = subprocess.run(
            ["lupdate", "-version"], capture_output=True, text=True, check=True
        )
        old_args = ["-locations", "none", "-disable-heuristic", "similartext"]
        if "version 5." in version.stdout + version.stderr:
            old_args += ["-disable-heuristic", "number"]

        subprocess.run(["lupdate", "src/qdomyos-zwift.pri", *old_args],
                       cwd=root, check=True)
        old = read_messages(catalog)
        assert old[("Other", "Classic")] == ("unfinished", "Classico"), old
        print("Baseline: same-text heuristic copied Classico into Other", flush=True)

        catalog.write_text(CATALOG, encoding="utf-8")
        subprocess.run(["bash", str(updater)], cwd=root, check=True)
        new = read_messages(catalog)
        assert new[("Existing", "Classic")] == (None, "Classico"), new
        assert new[("Other", "Classic")] == ("unfinished", ""), new
        assert new[("Other", "Build %1 UTC")] == ("unfinished", ""), new
        print("Candidate: existing translation preserved; no cross-context guess; "
              "new source extracted normally", flush=True)


if __name__ == "__main__":
    main()
