"""归档读取与原件保护必须是两项独立判断。"""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qa_archives as qa


class ArchivesTests(unittest.TestCase):
    def setUp(self):
        self.tmp = self.enterContext(tempfile.TemporaryDirectory())
        self.base = Path(self.tmp)
        self.enterContext(patch.object(qa, 'BASE', self.base))
        self.enterContext(patch.object(qa, 'WORK', self.base))

    def test_program_is_bound_to_its_batch_not_version(self):
        for slot in ('rc12', 'alpha12-final'):
            folder = self.base / slot / 'artifacts'
            folder.mkdir(parents=True)
            with zipfile.ZipFile(folder / 'pt-renew-v1.zip', 'x') as z:
                z.writestr('pt-renew-v1/pt-renew.exe', slot.encode())
        for slot in ('rc12', 'alpha12-final'):
            name = f'.local-analysis/priority-one/{slot}/artifacts/pt-renew-v1/pt-renew.exe'
            with qa.archived_member(name) as f:
                self.assertEqual(f.read(), slot.encode())
        with self.assertRaises(FileNotFoundError), qa.archived_member(name.replace('alpha12-final', 'alpha13')):
            self.fail('不得回退到其他候选')

    def test_non_archive_paths_rejected(self):
        for name in ('../artifacts/pt-renew-v1/pt-renew.exe', 'rc12/artifacts/../pt-renew.exe',
                     'rc12/artifacts/pt-renew-v1/other', 'rc12/artifacts/pt-renew-v1:stream/pt-renew.exe'):
            with self.assertRaises(ValueError), qa.archived_member('.local-analysis/priority-one/' + name):
                self.fail('不能从任意路径读取')

    def test_no_overwrite_or_outside_publish(self):
        target = self.base / 'delivery-rc12'
        target.mkdir()
        for path in (target, self.base / 'other'):
            with self.assertRaises(ValueError):
                qa.extract('rc12', {}, {}, path)
        with self.assertRaises(ValueError):
            qa.extract('../rc12', {}, {})

    def test_script_selection_excludes_retired_duplicate_and_non_observed(self):
        path = self.base / 'test.zip'
        server, cli = 'orcad/orcad-server.js', 'orcad/out/cli/index.js'
        rows = {'read-store': {server: 'a', cli: 'b'}, 'read-p1': {server: 'c'}, qa.REFERENCE: {server: 'd'}}
        observed = {'read-store': [server, cli], 'read-p1': [], qa.REFERENCE: [server]}
        expected = {'build/pve30/read-store/' + server: [3, 'a']}
        with zipfile.ZipFile(path, 'x') as z:
            z.writestr('a', b'abc')
        with zipfile.ZipFile(path) as z, patch.object(qa, 'verify', return_value=(rows, observed)), \
                patch.object(qa, 'duplicates', return_value={'read-store/' + cli: [1, 'b']}), \
                patch.object(qa, 'SCRIPTS', qa.fingerprint(expected)):
            self.assertEqual(qa.scripts(z), expected)
            observed['read-store'].clear()
            with self.assertRaises(ValueError):
                qa.scripts(z)

    def test_failure_does_not_publish(self):
        key = 'rc12/artifacts/pt-renew-v1.zip'
        original = self.base / 'pkg.zip'
        original.write_bytes(b'damaged')
        with self.assertRaises(ValueError):
            qa.extract('rc12', {key: [7, '0' * 64]}, {key: original}, self.base / 'delivery-rc12')
        self.assertEqual(list(self.base.iterdir()), [original])

    def test_shared_qt_sources_are_not_copied_or_required_per_slot(self):
        rows = {}
        for slot in qa.PACKAGES:
            d = self.base / slot / 'artifacts'
            d.mkdir(parents=True)
            for name in ('a.zip', 'package-result.json', 'SHA256SUMS.txt', 'windeployqt.log', *qa.QT):
                path = d / name
                if name not in qa.QT or slot == 'alpha14h':
                    path.write_bytes(b'abc')
                rows[f'{slot}/artifacts/{name}'] = [3, qa.hashlib.sha256(b'abc').hexdigest()]
        with patch.object(qa, 'ASSETS', qa.fingerprint(rows)):
            outer, paths = qa.outer_files(self.base)
            self.assertEqual(outer, rows)
            self.assertEqual(len(set(paths.values())), 22)
            (d / qa.QT[0]).write_bytes(b'bad')
            with self.assertRaises(ValueError):
                qa.outer_files(self.base)
