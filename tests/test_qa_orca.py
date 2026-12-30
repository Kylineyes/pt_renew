"""工作树归档和离屏输入的隔离及拒绝条件。"""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import json

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import priority_windows as host
import qa_orca as orca
import qa_fixtures as fixtures


class OrcaTests(unittest.TestCase):
    def test_new_offline_batch_without_worktree(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(host, 'BASE', Path(tmp)), \
                patch.object(host, 'input_file', side_effect=AssertionError), patch.object(host, 'run_batch') as run:
            def check(version, batch, pin, cases, folder):
                self.assertIsNone(pin)
                self.assertEqual({k: v[1] for k, v in orca.inventory(folder).items()}, host.PINS)
            run.side_effect = check
            host.run('v8', 'offline-new')
            run.assert_called_once()
            self.assertFalse(list(Path(tmp).iterdir()))

    def test_live_never_uses_synthetic_source(self):
        with patch.object(host, 'run_batch') as run:
            host.run('v8', 'windows-new', 'pin')
            run.assert_called_once_with('v8', 'windows-new', 'pin', host.OFFLINE)
        with patch.object(host, 'validate_clock'), self.assertRaises(ValueError):
            host.run_batch('v8', 'windows-new', 'pin', host.OFFLINE, Path('other'))

    def test_changed_fixture_rejected_and_cleaned(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(ValueError), fixtures.isolated_priority(Path(tmp), dict(host.PINS, **{'A.NET': 'bad'})):
                self.fail('不应返回目录')
            self.assertFalse(list(Path(tmp).iterdir()))

    def test_archive_identity_and_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            archive = base / 'case.zip'
            folder = base / 'out'
            folder.mkdir()
            with zipfile.ZipFile(archive, 'x') as z:
                z.writestr('index.json', json.dumps({'stored': {'../other': [0, '']}}))
                z.writestr('../other', b'')
            for pin in ['bad', orca.sha(archive)]:
                with self.assertRaises(ValueError):
                    orca.unpack(archive, pin, folder)
            self.assertFalse((base / 'other').exists())

    def test_restore_no_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(orca, 'WORK', Path(tmp)):
            dest = Path(tmp) / 'orca-restored'
            dest.mkdir()
            with self.assertRaises(ValueError):
                orca.restore(dest)
            with self.assertRaises(ValueError):
                orca.restore(Path(tmp) / 'other')
