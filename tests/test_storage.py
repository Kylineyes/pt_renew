"""历史构建归档的完整性与隔离边界。"""
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import build_archive as archive
import history_audit as history


class HistoryTests(unittest.TestCase):
    def test_repro_exclusions(self):
        for key in ['alpha/pt_core.lib', 'dev/CMakeFiles/pt_ui.dir/src/a.obj']:
            self.assertTrue(history.intermediate(Path(key)))
        for key in ['fix/dev/pt_core.lib', 'alpha/pt-renew.exe', 'driver/generic/rcverify.dll',
                    'dev/CMakeFiles/ShowIncludes/main.obj', 'alpha/other.lib', 'dev/receipt.json']:
            self.assertFalse(history.intermediate(Path(key)))

    def test_reject_missing_duplicate_and_skipped(self):
        cases = ''.join(f'<testcase name="t{i}" status="run"/>' for i in range(30))
        doc = f'<testsuite>{cases}</testsuite>'
        history.junit(doc)
        for text in [doc.replace('t29', 't28'), doc.replace('run', 'notrun', 1),
                     doc.replace('/>', '><skipped/></testcase>', 1), '<testsuite/>']:
            with self.assertRaises(ValueError):
                history.junit(text)


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.paths = [self.root / name for name in ('first', 'second')]
        for path in self.paths:
            path.write_bytes(b'log')
        self.sha = hashlib.sha256(b'log').hexdigest()
        self.index = archive.encode({p.name: [3, self.sha] for p in self.paths})
        self.file = self.root / 'test.zip'
        self.enterContext(patch.object(archive, 'ROOT', self.root))
        self.enterContext(patch.object(archive, 'paths', return_value=self.paths))
        self.enterContext(patch.dict(archive.PINS, logs=hashlib.sha256(self.index).hexdigest()))

    def test_content_shared_only_in_pack(self):
        archive.pack('logs', self.file)
        dest = self.root / 'out'
        with zipfile.ZipFile(self.file) as z:
            rows = archive.verify('logs', z)
            self.assertEqual(len(z.namelist()), 2)
            files = {p: v for p, (_, v) in rows.items()}
            archive.restore(z, files, dest)
            self.assertFalse((dest / 'first').samefile(dest / 'second'))
            with self.assertRaises(FileExistsError):
                archive.restore(z, files, dest)
        with self.assertRaises(FileExistsError):
            archive.pack('logs', self.file)

    def test_deployment_rejects_changed_tree(self):
        with zipfile.ZipFile(self.file, 'x') as z:
            z.writestr('pkg/test', b'log')
        with zipfile.ZipFile(self.file) as z:
            for bad in [{}, {'pkg/test': [2, self.sha]}, {'pkg/test': [3, '0' * 64]}]:
                with self.assertRaises(ValueError):
                    history.deployment(z, bad)
            files = {'pkg/test': [3, self.sha]}
            history.deployment(z, files, self.root)
            with self.assertRaises(FileExistsError):
                history.deployment(z, files, self.root)

    def test_deployment_no_escape(self):
        for name in ('../other', 'D:/bad', 'pkg/../other', 'pkg/file:stream', '/bad'):
            with zipfile.ZipFile(self.file, 'w') as z:
                z.writestr(name, b'log')
            with zipfile.ZipFile(self.file) as z, self.assertRaises(ValueError):
                history.deployment(z, {name: [3, self.sha]}, self.root)

    def test_tampered_index_or_object(self):
        for index, body, extra in [(self.index.replace(b'first', b'../escape'), b'log', False),
                                   (self.index, b'bad', False), (self.index, b'log', True)]:
            with zipfile.ZipFile(self.file, 'w') as z:
                z.writestr('index.json', index)
                z.writestr(self.sha, body)
                if extra:
                    z.writestr('extra', b'')
            with zipfile.ZipFile(self.file) as z, self.assertRaises(ValueError):
                archive.verify('logs', z)

    def test_changed_input_never_published(self):
        self.paths[0].write_bytes(b'new')
        with self.assertRaises(ValueError):
            archive.pack('logs', self.file)
        self.assertFalse(self.file.exists())

    def test_only_generated_metadata(self):
        for name in ['.ninja_deps', 'CMakeFiles/pt_ui_autogen.dir/AutogenInfo.json',
                     'pt_ui_autogen/ABC123/moc_MainWindow.cpp.d', 'pt-shell-tests_autogen/include/ShellTests.moc']:
            self.assertTrue(archive.GENERATED.fullmatch(name))
        for name in ['build.ninja', 'CMakeCache.txt', 'Testing/Temporary/LastTest.log',
                     'pt_ui_autogen/manual.cpp', 'pt_ui_autogen/include/../../main.moc',
                     'CMakeFiles/pt_ui.dir/main.cpp.obj', 'pt-shell-tests.exe']:
            self.assertFalse(archive.GENERATED.fullmatch(name))

    def test_excluded_versions(self):
        self.assertEqual(len(archive.SLOTS), 25)
        self.assertFalse({'router150', 'silk165'} & set(archive.SLOTS))
