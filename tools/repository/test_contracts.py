"""Regression coverage for source mirror and release-version checks."""
from pathlib import Path
import tempfile
import unittest

from check_contracts import snapshot_errors, version_errors


class ContractsTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.contract = {
            'schema': 1, 'snapshot_root': 'apps', 'production_root': 'firmware-v7',
            'mirrors': {'map': ['same.c']},
            'portable_snapshot_examples': {'map': {'different.c': 'Portable wrapper.'}},
        }
        self.write('apps/map/same.c', b'bytes\n')
        self.write('firmware-v7/same.c', b'bytes\n')
        self.write('apps/map/different.c', b'portable')
        self.write('firmware-v7/different.c', b'product')

    def write(self, rel, data):
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def test_mirrors_are_exact_but_declared_wrappers_may_differ(self):
        self.assertEqual(snapshot_errors(self.root, self.contract), [])
        self.write('apps/map/same.c', b'bytes\r\n')
        self.assertIn('Byte-for-byte mirror differs', snapshot_errors(self.root, self.contract)[0])

    def test_missing_or_conflicting_mirror(self):
        (self.root / 'apps/map/same.c').unlink()
        self.assertIn('Missing mirror file', snapshot_errors(self.root, self.contract)[0])
        self.contract['mirrors']['map'] = ['different.c']
        self.assertIn('Conflicting mirror', snapshot_errors(self.root, self.contract)[0])

    def test_escaped_path_is_rejected(self):
        self.contract['mirrors']['map'] = ['../bad.c']
        with self.assertRaises(ValueError):
            snapshot_errors(self.root, self.contract)

    def test_historic_tag_mismatch_is_valid_but_explicit(self):
        ref = {'tag': 'v1.3.0-rc.1', 'firmware_version': '7.9.23-timetiles-fix',
               'tag_source_matches_firmware': False}
        self.assertEqual(version_errors({'version': '7.9.23-timetiles-fix', 'reference_release': ref}), [])
        self.assertTrue(version_errors({'version': '7.9.23', 'reference_release': {'tag': 'wrong'}}))
        self.assertTrue(version_errors({'version': '7.9.23-' + 'x' * 30, 'reference_release': None}))
        self.assertEqual(version_errors({'version': '7.9.23', 'reference_release': None}), [])


if __name__ == '__main__':
    unittest.main()
