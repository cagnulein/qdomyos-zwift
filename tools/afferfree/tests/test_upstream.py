import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('upstream', Path(__file__).resolve().parents[2] / 'afferfree_upstream.py')
UP = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(UP)


class UpstreamTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'qz'
        self.upstream = Path(self.temp.name) / 'upstream'
        self.upstream.mkdir()
        self.git('init', '-q')
        self.git('config', 'user.name', 'Fixture')
        self.git('config', 'user.email', 'fixture@example.invalid')
        (self.upstream / 'Reading.java').write_text('class Reading {\n    int watts = 1;\n}\n')
        self.license = (UP.ROOT / UP.LICENSES[0]).read_bytes()
        (self.upstream / 'LICENSE').write_bytes(self.license)
        self.commit()
        commit = UP.revision(self.upstream)
        for path in [UP.LOCK, *map(Path, UP.LICENSES), Path('tools/afferfree/patches/Reading.patch')]:
            (self.root / path).parent.mkdir(parents=True, exist_ok=True)
        self.target = self.root / 'Reading.java'
        self.target.write_bytes(UP.header(commit) + b'class Reading {\n    int watts = 1, clients = 0;\n}\n')
        for path in UP.LICENSES:
            (self.root / path).write_bytes(self.license)
        lock = {'commit': commit, 'files': [{'path': 'Reading.java', 'upstream_path': 'Reading.java',
                'patch': 'tools/afferfree/patches/Reading.patch'}]}
        (self.root / UP.LOCK).write_text(json.dumps(lock))
        UP.record(self.root, self.upstream)

    def git(self, *args):
        subprocess.run(['git', '-C', str(self.upstream), *args], check=True, capture_output=True)

    def commit(self):
        self.git('add', '.')
        self.git('commit', '-qm', 'Fixture update')

    def test_roundtrip_reproduces_locked_source_and_license_byte_for_byte(self):
        before = self.target.read_bytes()
        UP.update(self.root, self.upstream)
        self.assertEqual(before, self.target.read_bytes())
        UP.verify(self.root)
        self.assertEqual(self.license, (self.root / UP.LICENSES[1]).read_bytes())

    def test_new_upstream_revision_retains_local_adaptations_and_updates_provenance(self):
        (self.upstream / 'Reading.java').write_text('class Reading {\n    int watts = 1;\n}\n// Additional upstream comment\n')
        self.commit()
        lock = UP.update(self.root, self.upstream)
        self.assertEqual(UP.revision(self.upstream), lock['commit'])
        self.assertIn(b'clients = 0', self.target.read_bytes())
        self.assertIn(b'Additional upstream comment', self.target.read_bytes())
        self.assertTrue(self.target.read_bytes().startswith(UP.header(lock['commit'])))
        UP.verify(self.root)

    def test_conflicting_upstream_requires_review_and_does_not_replace_any_file(self):
        before = self.target.read_bytes()
        old_lock = (self.root / UP.LOCK).read_bytes()
        (self.upstream / 'Reading.java').write_text('class DifferentProtocol {}\n')
        self.commit()
        with self.assertRaises(ValueError):
            UP.update(self.root, self.upstream)
        self.assertEqual(before, self.target.read_bytes())
        self.assertEqual(old_lock, (self.root / UP.LOCK).read_bytes())

    def test_license_terms_change_is_blocked_before_replacing_sources(self):
        before = self.target.read_bytes()
        (self.upstream / 'LICENSE').write_bytes(self.license.replace(b'MIT License', b'Different License'))
        self.commit()
        with self.assertRaises(ValueError):
            UP.update(self.root, self.upstream)
        self.assertEqual(before, self.target.read_bytes())
        self.assertEqual(self.license, (self.root / UP.LICENSES[0]).read_bytes())

    def test_unrecorded_source_or_patch_edits_cannot_be_overwritten(self):
        self.target.write_bytes(self.target.read_bytes() + b'// unrecorded\n')
        with self.assertRaises(ValueError):
            UP.update(self.root, self.upstream)

    def test_copyright_update_retains_complete_new_upstream_license_in_both_locations(self):
        changed = self.license.replace(b'2026 Anthony Doud', b'2027 Anthony Doud')
        (self.upstream / 'LICENSE').write_bytes(changed)
        self.commit()
        UP.update(self.root, self.upstream)
        for path in UP.LICENSES:
            self.assertEqual(changed, (self.root / path).read_bytes())
        UP.verify(self.root)

    def test_unrecorded_patch_is_rejected(self):
        patch = self.root / 'tools/afferfree/patches/Reading.patch'
        patch.write_bytes(patch.read_bytes() + b'altered patch\n')
        with self.assertRaises(ValueError):
            UP.update(self.root, self.upstream)


if __name__ == '__main__':
    unittest.main()
