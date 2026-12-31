"""Build the standalone QZ help regression harness with Qt 5."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


def test_support_knowledge():
    with tempfile.TemporaryDirectory() as work:
        qrc = ET.parse(ROOT / "src/qml.qrc")
        resources = ET.Element("RCC")
        files = ET.SubElement(resources, "qresource", prefix="/")
        for entry in qrc.iter("file"):
            if entry.get("alias", "").startswith("support/"):
                entry.text = str(ROOT / "src" / entry.text)
                files.append(entry)
        ET.ElementTree(resources).write(Path(work) / "support.qrc")
        subprocess.run([os.environ.get("RCC", "rcc"), "-binary", "support.qrc", "-o", "support.rcc"],
                       cwd=work, check=True)
        flags = os.environ.get("QZ_QT_CORE_FLAGS") or subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "Qt5Core"], text=True)
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++14", "-fPIC",
                        str(ROOT / "tests/support_knowledge.cpp"), "-o", "support", *shlex.split(flags)],
                       cwd=work, check=True)
        subprocess.run(["./support", "support.rcc"], cwd=work, check=True)


if __name__ == "__main__":
    test_support_knowledge()
