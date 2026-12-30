"""独立回归只依赖代码输入，验证失败不得变成成功回执。"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qa_local as qa


class LocalTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()

    def test_source_only_tree(self):
        dest = self.root / 'source'
        files = qa.sources(qa.ROOT)
        qa.snapshot(dest, files)
        self.assertEqual({p.name for p in dest.iterdir()}, {'CMakeLists.txt', 'src', 'scripts', 'tools', 'tests'})
        self.assertEqual(qa.sources(dest), files)
        self.assertFalse(any(p.suffix in ('.dll', '.exe', '.zip', '.pcb') for p in dest.rglob('*')))
        for name in qa.runner():
            target = dest / name
            target.write_bytes((qa.ROOT / name).read_bytes())
        profile = self.root / 'profile'
        profile.mkdir()
        env = {key: os.environ[key] for key in ('SystemRoot', 'WINDIR', 'SystemDrive', 'COMSPEC') if key in os.environ}
        env.update(USERPROFILE=str(profile), HOME=str(profile), TEMP=str(profile), TMP=str(profile), PATH='')
        run = subprocess.run([sys.executable, '-X', 'utf8', '-I', '-B', '-c',
                              "import sys;sys.path.insert(0,'tools');import qa_local as q;"
                              "print(q.gui.fingerprint(q.sources(q.ROOT)),q.gui.fingerprint(q.runner()))"],
                             cwd=dest, env=env, capture_output=True, text=True, check=True)
        self.assertEqual(run.stdout.split(), [qa.gui.fingerprint(files), qa.gui.fingerprint(qa.runner())])
        self.assertFalse((dest / 'build').exists())
        self.assertFalse((dest / '.local-analysis').exists())

    def test_snapshot_never_overwrites_or_escapes(self):
        with self.assertRaises(FileExistsError):
            qa.snapshot(self.root, {})
        for index, path in enumerate(('../sentinel', 'x/../../sentinel', 'C:/other', 'a:b')):
            with self.assertRaises(ValueError):
                qa.snapshot(self.root / str(index), {path: 'wrong'})
        self.assertFalse((self.root / 'sentinel').exists())

    def test_environment_does_not_inherit_external_tools(self):
        with patch.dict(os.environ, SystemRoot='C:/Windows', PT_TEST_SCREENSHOT_DIR='legacy',
                        QT_PLUGIN_PATH='old', PYTHONPATH='injected', PATH='node;other', QT_QPA_PLATFORM='windows'):
            env = qa.runtime(self.root, self.root)
        self.assertEqual(env['QT_QPA_PLATFORM'], 'offscreen')
        self.assertEqual(env['TEMP'], str(self.root))
        self.assertNotIn('node;', env['PATH'])
        self.assertFalse({'PT_TEST_SCREENSHOT_DIR', 'PYTHONPATH', 'QT_PLUGIN_PATH'} & env.keys())

    def test_required_data_rows(self):
        rows = [f'PASS   : EditingTests::{case}' for case in qa.CHECKS['editing']]
        lines = [*rows, 'Totals: 3 passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']
        raw = '\n'.join(lines).encode()
        self.assertEqual(qa.qt_result('editing', raw), 3)
        for invalid in (raw.replace(rows[0].encode(), rows[1].encode()), raw.replace(b'0 skipped', b'1 skipped'),
                        raw.replace(b'3 passed', b'2 passed'), raw + b'\n' + raw, raw.replace(b'PASS', b'FAIL')):
            with self.assertRaises(ValueError):
                qa.qt_result('editing', invalid)

    def test_native_flows_are_required_even_if_total_stays_green(self):
        for suite, cases in {
            'mainwindow-reentry': [*('pendingReadRejectsArtworkDialog(' + row + ')' for row in
                                     ('repeat-replace', 'repeat-failed', 'jump-replace', 'jump-failed')),
                                   *('ownedSaveLosesAuthority(' + row + ')' for row in
                                     ('replace', 'cancel', 'superseded', 'failed', 'pending')),
                                   *(f'studioProjectIsolation(v{n}a)' for n in range(15, 21))],
            'netlist': ['protectedLoopThroughConfirmation(' + row + ')' for row in ('cancel', 'layer', 'apply')],
            'shell': ['repeatMixedArtworkFromMenu()', 'jumpStringMenuAndExactKey()', 'repeatLandSequence()',
                      'jumpPinMenuAndExactKey()', 'jumpNetworkSourceRoundTrip()', 'restoreDeletedTracksInBatches()',
                      'currentTrackAcrossBoards()'],
        }.items():
            rows = [f'PASS   : Suite::{case}' for case in qa.CHECKS[suite]]
            raw = '\n'.join([*rows, f'Totals: {len(rows)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite, raw), len(rows))
            for case in cases:
                with self.subTest(case=case), self.assertRaisesRegex(ValueError, '关键用例'):
                    qa.qt_result(suite, raw.replace(case.encode(), b'unrelated()'))

    def test_studio_requires_four_distinct_images(self):
        names = ['v20a-' + n + '.png' for n in ('preview', 'violation', 'clean', 'reopened')]
        for name in names:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.studio_shots(self.root)
        target = self.root / names[-1]
        target.write_bytes((self.root / names[0]).read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.studio_shots(self.root)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.studio_shots(self.root)

    def test_failure_keeps_exact_program(self):
        exe = self.root / 'pt-editing-tests.exe'
        exe.write_bytes(b'test fixture only')
        out = self.root / 'result'
        out.mkdir()
        with patch.object(qa, 'execute', side_effect=RuntimeError('failed')), self.assertRaises(RuntimeError):
            qa.run_tests(self.root, out, {}, 'ctest')
        with zipfile.ZipFile(out / 'failed-tests.zip') as archive:
            self.assertEqual(archive.read(exe.name), exe.read_bytes())

    def test_archive_rejects_changed_binary(self):
        candidate = self.root / 'test.exe'
        candidate.write_bytes(b'a')
        files = {'test.exe': candidate}
        expected = qa.inventory(files)
        candidate.write_bytes(b'b')
        with self.assertRaisesRegex(ValueError, '摘要不符'):
            qa.package(self.root, files, expected)

    def test_new_slot_only(self):
        with patch.object(qa, 'WORK', self.root):
            for key in ('../old', 'aux', 'a\\b', 'slot:stream'):
                with self.assertRaises(ValueError):
                    qa.location(key)
            with self.assertRaisesRegex(ValueError, '回执与外部摘要不符'):
                folder = qa.location('new')
                folder.mkdir()
                (folder / 'receipt.json').write_bytes(b'{}')
                qa.audit('new', 'wrong')
