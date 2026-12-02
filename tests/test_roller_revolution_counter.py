"""Compile and exercise the real, Qt-independent CSC roller counter."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "src/devices/strydrunpowersensor"
SOURCE = r"""
#include "rollerrevolutioncounter.h"
#include <cassert>
#include <cmath>

int main() {
    RollerRevolutionCounter c;
    c.update(65534, 65000, false, 1000, true);
    assert(c.revolutions() == 0);
    c.update(0, 488, false, 2000, true); // both counters wrap
    assert(c.revolutions() == 2);
    assert(std::fabs(c.rpm() - 120.0) < 0.01);
    c.update(0, 488, false, 2300, true); // duplicate
    assert(c.revolutions() == 2);
    c.update(1, 1512, false, 3000, false); // pause
    assert(c.revolutions() == 2);
    c.update(2, 2536, false, 4000, true);
    assert(c.revolutions() == 3);
    assert(c.expire(6101) && c.rpm() == 0.0);
    c.update(1, 3560, false, 7000, true); // reset, not a wrap
    assert(c.revolutions() == 3);
    c.reconnect();
    c.update(1000, 0, false, 8000, true); // new baseline, no phantom turns
    assert(c.revolutions() == 3);
    c.update(1002, 1024, false, 9000, true);
    assert(c.revolutions() == 5);
    c.resetSession();
    assert(c.revolutions() == 0);
    c.update(1003, 2048, false, 10000, true);
    assert(c.revolutions() == 1);

    RollerRevolutionCounter w;
    w.update(0xffffffffu, 1000, true, 1000, true);
    w.update(1, 2024, true, 2000, true);
    assert(w.revolutions() == 2);
    w.update(2, 3048, true, 70000, true);
    assert(w.revolutions() == 3 && w.rpm() == 0.0);
    w.update(3, 4072, true, 71000, true);
    assert(w.revolutions() == 4 && std::fabs(w.rpm() - 60.0) < 0.01);
    w.update(400, 5000, false, 72000, true);
    assert(w.revolutions() == 4 && w.rpm() == 0.0);
}
"""

class RollerCounterTest(unittest.TestCase):
    def test_hardware_counter(self):
        compiler = shutil.which("c++") or shutil.which("g++")
        if not compiler:
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            source = path / "test.cpp"
            source.write_text(SOURCE, encoding="utf-8")
            exe = path / "test"
            subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-I",
                            str(HEADER), str(source), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

if __name__ == "__main__":
    unittest.main()
