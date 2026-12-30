"""历史验收与原位压缩边界，只用合成输入。"""
import base64
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qa_cache as cache
import qa_drivers as drivers
import qa_fixtures as fixtures
import qa_parity as parity
import pve_workspace as workspace


class DevelopmentTests(unittest.TestCase):
    def test_fixed_sample_geometry_and_line_endings(self):
        self.assertEqual(fixtures.tracks(2, 1, 1), b'PCB FILE 4\r\n\nFT\r\n0 0 50 0 12 1 1\r\n'
                         b'FT\r\n0 100 50 100 12 6 1\r\nENDPCB\r\n')
        self.assertEqual(fixtures.nets(2, 2), b'(\nN00000\nU1-1\nU1-2\n)\n(\nN00001\nU1-3\nU1-4\n)\n')
        self.assertEqual(fixtures.pads(2).count(b'CP\n'), 2)
        self.assertEqual(fixtures.pads(1, labels=True).count(b'FS\n'), 2)

    def test_rebuild_without_originals_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(
                fixtures, 'WORK', Path(tmp).resolve() / '.local-analysis/storage'):
            dest = fixtures.WORK / 'synthetic-boards'
            rows = fixtures.materialize(dest)
            self.assertEqual((len(rows), sum(v[0] for v in rows.values())), (9, 27189032))
            with self.assertRaises(ValueError):
                fixtures.materialize(dest)
            with self.assertRaises(ValueError):
                fixtures.materialize(dest / 'other')
            with patch.object(fixtures, 'ORIGINAL', dest):
                self.assertEqual(fixtures.original(), rows)
                (dest / 'v49/n1.NET').write_bytes(b'changed')
                with self.assertRaises(ValueError):
                    fixtures.original()

    def test_bad_generation_not_published(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(fixtures, 'WORK', Path(tmp).resolve()):
            with patch.object(fixtures, 'samples', return_value=[('simple.pcb', b'bad')]), self.assertRaises(ValueError):
                fixtures.materialize(fixtures.WORK / 'synthetic-boards')
            self.assertFalse(list(fixtures.WORK.iterdir()))

    def test_sparse_rules_preserve_overlay_and_locks(self):
        rules = workspace.patterns(workspace.EXCLUDE + workspace.EXTRA)
        self.assertEqual(len(set(rules)), 41)
        self.assertEqual(rules[:11], workspace.patterns(workspace.EXCLUDE))
        for name in ('src/cli', 'src/main/orcad', 'src/main/computer', 'src/main/runtime/rpc',
                     'src/packages/process-host', 'mobile/pnpm-lock.yaml', 'pnpm-lock.yaml', 'node_modules'):
            self.assertFalse(any(name.startswith(line[2:]) for line in rules[1:]))

    def test_unexpected_dependency_tree_rejected(self):
        with patch.object(cache, 'protected', return_value=set()), patch.object(workspace.modules, 'inventory',
                          return_value=[{}, [], {}]), self.assertRaises(ValueError):
            cache.development(None)


class CacheTests(unittest.TestCase):
    def test_only_build_intermediates(self):
        for name in ('CMakeFiles/CMakeConfigureLog.yaml', 'pt_ui.lib', 'CMakeFiles/pt_ui.dir/src/ui/View.cpp.obj',
                     'pt_ui_autogen/ABCDE/moc_View.cpp.d', '.ninja_deps'):
            self.assertIsNotNone(cache.category('release', name))
        for name in ('pt-renew.exe', 'pt-shell-tests.exe', 'build.ninja', 'CMakeCache.txt', 'CMakeFiles/Check/a.obj',
                     'other.lib', 'CMakeFiles/pt_ui.dir/../a.obj', 'receipt.json', 'src/main.cpp', 'pt_ui_autogen/a.h'):
            self.assertIsNone(cache.category('release', name))
        for slot in ('ex030-target', 'priority-one/product', 'acceptance-fixed'):
            self.assertIsNone(cache.category(slot, 'pt_ui.lib'))
        for slot in ('pve30/dist', 'silk165/alpha', 'ex030-h2-entry/renew1', '../release'):
            self.assertIsNone(cache.category(slot, 'CMakeFiles/CMakeConfigureLog.yaml'))

    def test_owner_checks_both_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            folder = root / 'release'
            folder.mkdir()
            for src, dest in ((root, root), (folder, folder), (root, folder)):
                (folder / 'CMakeCache.txt').write_text(
                    f'CMAKE_HOME_DIRECTORY:INTERNAL={src.as_posix()}\nCMAKE_CACHEFILE_DIR:INTERNAL={dest.as_posix()}\n',
                    encoding='utf8')
                if (src, dest) == (root, folder):
                    cache.owner(folder, root)
                else:
                    with self.assertRaises(ValueError):
                        cache.owner(folder, root)

    def test_preserve_digest_identity_and_time(self):
        before = [30000, 'sha', 5, 50, False, 32768]
        after = [*before[:4], True, 8192]
        cache.verify_change(before, after, True)
        cache.verify_change(after, before, False)
        for i, value in enumerate([20000, 'other', 6, 51, False]):
            changed = after.copy()
            changed[i] = value
            with self.assertRaises(ValueError):
                cache.verify_change(before, changed, True)

    def test_stale_state_busy_process_and_changed_file_stop_before_compact(self):
        rows = {'build/release/pt_ui.lib': [30000, 'sha', 5, 50, False, 32768]}
        pin = cache.fingerprint(rows)
        with patch.object(cache, 'compact') as run, patch.object(cache, 'idle') as idle:
            with self.assertRaises(ValueError):
                cache.apply(rows, 'wrong', True, None)
            idle.assert_not_called()
            idle.side_effect = RuntimeError('构建中')
            with self.assertRaises(RuntimeError):
                cache.apply(rows, pin, True, None)
            idle.side_effect = None
            with patch.object(cache, 'inspect', return_value=[]), self.assertRaises(ValueError):
                cache.apply(rows, pin, True, None)
            run.assert_not_called()

    def test_completed_items_are_not_rewritten(self):
        rows = {'item': [30000, 'sha', 5, 50, True, 8192]}
        with patch.object(cache, 'compact') as run:
            cache.apply(rows, cache.fingerprint(rows), True, None)
            run.assert_not_called()

    def test_reject_wildcards(self):
        with patch.object(cache.subprocess, 'run') as run:
            for path in (Path('relative'), Path.cwd() / '*.obj'):
                with self.assertRaises(ValueError):
                    cache.compact([path], True)
            run.assert_not_called()


class DriverTests(unittest.TestCase):
    def test_driver_is_the_unique_input_not_the_object_path(self):
        rule = (r'build CMakeFiles\.local-analysis\router145\driver.cpp.obj: CXX_COMPILER__rcverify_Release '
                r'C$:\repo\.local-analysis\router143\driver.cpp || ORDER')
        self.assertEqual(drivers.driver(rule), 'router143')
        for invalid in (rule + '\n' + rule, rule.split(': ')[0], rule.replace('router143', '../other')):
            with self.assertRaises(ValueError):
                drivers.driver(invalid)

    def test_method_owns_baseline_and_must_run_every_row(self):
        src = '    void run() {\n        QCOMPARE(boardDigest(b), "a");\n    }\n'
        other = '    void extra() {\n        QCOMPARE(boardDigest(c), "b");\n    }\n'
        log = b'PASS   : Case::run(cancel)\nPASS   : Case::run(apply)\n'
        tags = ('cancel', 'apply')
        drivers.native(src + other, log, 'run', ['a'], tags)
        for raw, key in ((log, 'b'), (log.replace(b'apply', b'other'), 'a'), (log + log, 'a')):
            with self.assertRaises(ValueError):
                drivers.native(src + other, raw, 'run', [key], tags)


    def test_studio_stage_cannot_borrow_another_digest_or_pass(self):
        source = ('    void studioProjectIsolation_data() {\n'
                  '        QTest::newRow("v15a") << 15 << QByteArray("one");\n'
                  '        const QByteArray clean("two");\n'
                  '        QTest::newRow("v20a") << 20 << clean;\n    }\n'
                  '    void studioProjectIsolation() {\n        boardDigest("input");\n    }\n')
        log = b'PASS   : Case::studioProjectIsolation(v15a)\nPASS   : Case::studioProjectIsolation(v20a)\n'
        inputs = {'sample': 'input'}
        boards = {'v15a': 'one', 'v20a': 'two'}
        drivers.studio_rows(source, log, inputs, boards)
        for old, new in [('one', 'two'), ('20 <<', '19 <<'), ('two', 'one'), ('input', 'unrelated')]:
            with self.assertRaises(ValueError):
                drivers.studio_rows(source.replace(old, new), log, inputs, boards)
        with self.assertRaises(ValueError):
            drivers.studio_rows(source, log.replace(b'v20a', b'v15a'), inputs, boards)


class ParityTests(unittest.TestCase):
    def test_totals_alone_do_not_pass(self):
        names = ['pt-studio-workflow-tests'] + [f'case-{n}' for n in range(2, 31)]
        lines = [f'{i}/30 Test #{i}: {name} .... Passed    0.1 sec\n' for i, name in enumerate(names, 1)]
        raw = (''.join(lines) + '100% tests passed out of 30\n').encode()
        self.assertEqual(len(parity.ctest(raw)), 30)
        for bad in (raw.replace(b'Passed', b'Failed', 1), raw.replace(b'case-30 ', b'case-29 '),
                    raw.replace(b'#30:', b'#29:'), raw.replace(b'pt-studio-workflow-tests', b'other')):
            with self.assertRaises(ValueError):
                parity.ctest(bad)

    def test_catalog_preserves_unsettled_evidence(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            expected = {}
            for name in ('1b-cleanup.json', '1b-gui/events.txt', '1a-gui/failure.txt'):
                path = root / name
                path.parent.mkdir(exist_ok=True)
                path.write_bytes(b'log')
                expected[name] = hashlib.sha256(b'log').hexdigest()
            with patch.object(parity, 'INDEX', parity.fingerprint(expected)):
                self.assertEqual(parity.catalog(root), ({'1b'}, {'1a'}, expected))
                (root / '1a-gui/failure.txt').write_bytes(b'changed')
                with self.assertRaises(ValueError):
                    parity.catalog(root)

    def test_gui_rejects_other_batch_and_nonzero_exit(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp).resolve()
            (folder / 'events.txt').write_bytes(b'0.21.0-alpha\nPASS\n')
            images = {'pt-renew.exe': 'a', 'rcverify.dll': 'b'}
            outputs = dict.fromkeys(['events.txt', 'project.pcb', 'stderr.txt', 'a.png', 'b.png'], 'hash')
            row = dict(before=images, after=images, outputs=outputs, code=0)
            index = {folder.name + '/' + n: v for n, v in outputs.items()}
            path = folder / 'receipt.json'
            path.write_text(json.dumps(row))
            self.assertEqual(parity.gui(folder, index)[1], 5)
            for change in (dict(code=81), dict(after={}), dict(outputs=outputs | {'../other.png': 'hash'})):
                path.write_text(json.dumps(row | change))
                with self.assertRaises(ValueError):
                    parity.gui(folder, index)

    def test_window_binds_command_image_and_conclusion(self):
        base = Path.cwd()
        path = base / '1a-gui/a.png'
        cmd = f'python -I -B "{base.as_posix()}/gate.py" run 1a gui'
        audit = {'tools': ['bash', 'read']}
        calls = [dict(type='toolCall', id='1', name='bash', arguments={'command': cmd}),
                 dict(type='toolCall', id='2', name='read', arguments={'path': str(path)})]
        assistant = dict(role='assistant', provider=parity.MODEL[0], model=parity.MODEL[1])
        messages = [dict(role='user'), dict(assistant, content=calls),
                    dict(role='toolResult', toolName='bash', toolCallId='1', isError=False,
                         content=[dict(type='text', text='OK 1a gui')]),
                    dict(role='toolResult', toolName='read', toolCallId='2', isError=False,
                         content=[dict(type='image', mimeType='image/png', data=base64.b64encode(b'png').decode())]),
                    dict(assistant, stopReason='stop', content=[dict(type='text', text='验收通过')])]
        shots = {path: hashlib.sha256(b'png').hexdigest()}
        def verify():
            return parity.check_window(base, '1a', 'gui', audit, messages, shots)
        self.assertEqual(verify(), 2)
        for item, key, change in [(calls[0]['arguments'], 'command', cmd.replace('1a', '1b')),
                                  (calls[1]['arguments'], 'path', str(base / '1b-gui/a.png')),
                                  (messages[-1]['content'][0], 'text', '失败'), (audit, 'tools', ['bash'])]:
            with patch.dict(item, {key: change}), self.assertRaises(ValueError):
                verify()


if __name__ == '__main__':
    unittest.main()
