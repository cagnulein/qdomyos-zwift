"""Build the standalone QZ live-guide regression harness with Qt 5."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

def test_support_knowledge():
    assert 'alias="support/' not in (ROOT / "src/qml.qrc").read_text()
    with tempfile.TemporaryDirectory() as work:
        flags = os.environ.get("QZ_QT_CORE_FLAGS") or subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "Qt5Core", "Qt5Network"], text=True)
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++14", "-fPIC",
                        str(ROOT / "tests/support_knowledge.cpp"), "-o", "support", *shlex.split(flags)],
                       cwd=work, check=True)
        subprocess.run(["./support", str(ROOT / "docs")], cwd=work, check=True)

if __name__ == "__main__":
    test_support_knowledge()
