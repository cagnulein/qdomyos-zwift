"""Small, platform-independent tests for deterministic simulator SDK packaging."""
import os
from pathlib import Path
import tarfile
import tempfile
import unittest

from ios_simulator_sdk import archive, sha256


class ArchiveTests(unittest.TestCase):
    def test_determinism_symlinks_modes_and_content(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            prefix = root / "sdk"
            prefix.mkdir()
            binary = prefix / "qmake"
            binary.write_bytes(b"fixture")
            binary.chmod(0o755)
            (prefix / "qmake-link").symlink_to("qmake")
            a, b, c = (root / f"{n}.tar.gz" for n in ("a", "b", "c"))
            archive(a, prefix)
            os.utime(binary, (123456789, 123456789))
            archive(b, prefix)
            self.assertEqual(sha256(a), sha256(b))
            with tarfile.open(a, "r:gz") as tar:
                member = tar.getmember("ios-simulator-arm64/qmake")
                self.assertEqual(member.mode, 0o755)
                link = tar.getmember("ios-simulator-arm64/qmake-link")
                self.assertTrue(link.issym())
                self.assertEqual(link.linkname, "qmake")
                self.assertEqual(tar.extractfile(member).read(), b"fixture")
            binary.write_bytes(b"changed")
            archive(c, prefix)
            self.assertNotEqual(sha256(a), sha256(c))


if __name__ == "__main__":
    unittest.main()
