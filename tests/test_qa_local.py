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

    def test_alpha_is_bound_to_source_and_program(self):
        project = self.root / 'CMakeLists.txt'
        project.write_text('project(PtRenew VERSION 0.172.0 LANGUAGES CXX)\n')
        version = qa.alpha_version(self.root)
        self.assertEqual(version, '0.172.0-alpha')
        config = self.root / 'release-config.txt'
        actual = self.root / 'version.log'
        options = 'configuration=Release\nqt_version=6.12.0\ntrack_creation=ON\n'
        config.write_text(options + f'version={version}\n')
        actual.write_text(f'pt-renew {version}\n')
        qa.release_config(self.root, version)
        for other in ('0.165.0-alpha', '0.172.0-dev', '0.172.0-alpha-extra'):
            actual.write_text(f'pt-renew {other}\n')
            with self.assertRaisesRegex(ValueError, '实际版本'):
                qa.release_config(self.root, version)
        actual.write_text(f'pt-renew {version}\n')
        for invalid in ('version=0.165.0-alpha', 'version=0.172.0-dev', f'version={version}\nversion={version}'):
            config.write_text(options + invalid)
            with self.assertRaisesRegex(ValueError, '版本或能力'):
                qa.release_config(self.root, version)
        project.write_text(project.read_text() * 2)
        with self.assertRaisesRegex(ValueError, '唯一'):
            qa.alpha_version(self.root)

    def test_release_configuration_rejects_duplicates_in_either_order(self):
        version = qa.alpha_version(qa.ROOT)
        (self.root / 'version.log').write_text(f'pt-renew {version}\n')
        config = self.root / 'release-config.txt'
        valid = (f'version={version}\nconfiguration=Release\nqt_version=6.12.0\nqt_dir=C:/a=b/Qt6\n'
                 'track_creation=ON\ntrack_editing_scope=simple-ft-12mil-top-bottom-v1\ncompiler=MSVC\n'
                 'compiler_version=19.44\ntoolset=14.44\nwindows_sdk=10.0.26100.0\n')
        config.write_text(valid)
        qa.release_config(self.root, version)
        for extra in ('track_creation=OFF', 'configuration=Debug', 'qt_version=6.11.0', 'compiler=Clang',
                      'configuration=Release', 'track_creation=ON', ' track_creation=OFF', 'track_creation =OFF',
                      'TRACK_CREATION=OFF', 'version', 'version=0.165.0-alpha'):
            for text in (valid + extra + '\n', extra + '\n' + valid):
                config.write_text(text)
                with self.subTest(extra=extra, first=text.startswith(extra)), self.assertRaisesRegex(ValueError, '版本或能力'):
                    qa.release_config(self.root, version)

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
            'studio-workflow': ['legacyParameterDispatch()', 'landKeyGrammar()', 'widthKeyGrammar()', 'currentLandGrammar()', 'silkPlaceGrammar()'],
            'library': ['addAndRemoveBoardComponents()'],
            'writing': ['mixedCopyHistory()', 'mixedCopyComponents()', 'mixedCopyLimits()',
                        'mixedBlockHistory()', 'mixedBlockRestrictions()', 'mixedBlockConcave()',
                        *(f'mixed{kind}Clearance({row})' for kind in ('Block', 'Copy') for row in
                        ('cross-source', 'cross-target', 'other-layer-9', 'other-layer-10', 'via', 'pad', 'arc', 'copper', 'keepout',
                         'edge-9', 'edge-10', 'silk-edge', 'silk-inside', 'netdef')),
                        'restoreBorderCandidates()', *(f'restoreTrackClearance({row})' for row in
                        ('silk-9', 'silk-10', 'silk-edge', 'signal-pair', 'prefix-9', 'prefix-10', 'record-9', 'record-10', 'record-pad')),
                        'mixedRestoreBytes()', 'mixedRestoreIdentity()', 'mixedRestoreGuards()',
                        'trackAndRecordTransitions()', 'isolatedWidthPatch()'],
            'mainwindow-reentry': ['identifyNetworkFlow()', *(f'identifyNetworkInvalidation({row})' for row in
                                   ('selection', 'revision', 'reload', 'source', 'external', 'clear', 'no-source', 'failed-net', 'response-selection')),
                                   'mixedCopyFlow()', 'mixedBlockFlow()', 'restoreBorderBatchMenu()', 'mixedRestoreMenu()',
                                   *(f'movePointerFlow({row})' for row in ('pad', 'via', 'text', 'arc', 'fill', 'track')),
                                   'movePointerComponent(checked)', 'movePointerComponent(mixed)',
                                   'silkPointerFlow(arc)', 'silkPointerFlow(fill)', 'silkPointerFlow(text)',
                                   'landPointerFlow(pad)', 'landPointerFlow(via)',
                                   'silkPlaceProperties(fill)', 'silkPlaceProperties(arc)',
                                   'currentLandProperties(pad)', 'currentLandProperties(via)',
                                   'widthKeyProperties()', 'landKeyProperties(pad)', 'landKeyProperties(via)',
                                   *('pendingReadRejectsArtworkDialog(' + row + ')' for row in
                                     ('repeat-replace', 'repeat-failed', 'jump-replace', 'jump-failed')),
                                   *('ownedSaveLosesAuthority(' + row + ')' for row in
                                     ('replace', 'cancel', 'superseded', 'failed', 'pending')),
                                   *(f'studioProjectIsolation(v{n}a)' for n in range(15, 21))],
            'copper': [f'identifySelectedCopper({row})' for row in
                       ('track', 'pad', 'via', 'unowned', 'no-source', 'conflict', 'other-conflict', 'tangent', 'missing', 'ambiguous', 'ambiguous-name', 'duplicate-pin', 'conflict-pin', 'other-missing',
                        'metadata', 'seven-field', 'unsupported', 'non-copper', 'limited', 'not-ready')],
            'netlist': ['protectedLoopThroughConfirmation(' + row + ')' for row in ('cancel', 'layer', 'apply')],
            'shell': [*(f'mixedBlockRetry({row})' for row in ('click', 'short', 'flat', 'outside', 'blank', 'simple-ft')),
                      'mixedBlockVisibility()', 'mixedCopyRepeat()', *(f'mixed{kind}Invalidation({row})' for kind in ('Block', 'Copy') for row in
                      ('focus', 'layer', 'selection', 'network', 'reload', 'dialog-save', 'dialog-reselect', 'escape', 'publish-undo',
                       'command-focus', 'dialog-focus', 'network-failed', 'command-layer')),
                      'mixedCopyInvalidation(dialog-count)', 'mixedCopyInvalidation(dialog-step)',
                      'mixedRestoreTrackBatch()', 'mixedRestoreKeys()', 'movePointerSnap()', 'movePointerMixedTrack()',
                      *(f'movePointerInvalidation({edge})' for edge in
                      ('focus', 'layer', 'selection', 'dialog-reselect', 'dialog-reload', 'reload', 'failed-read',
                       'dialog-save', 'save', 'measure', 'publish-click', 'publish-undo', 'modal')),
                      'silkPointerKey()', 'silkPointerLimits()', 'landPointerInput()', 'landPointerLimits()',
                      *(f'{kind}PointerInvalidation({edge})' for kind in ('land', 'silk') for edge in
                      ('layer', 'focus', 'measure', 'modal', 'read', 'failed-read', 'dialog-save', 'dialog-layer',
                       'publish-layer', 'publish-focus', 'publish-save', 'publish-undo', 'publish-click')),
                      'silkDefaults(arc)', 'silkDefaults(text)', 'silkPlacementBounds()',
                      'silkPlacementGuards(fill)', 'silkPlacementGuards(arc)', 'silkPlacementGuards(default)',
                      'nestedFieldGuards(fill-bare)', 'nestedFieldGuards(fill-axis)', 'nestedFieldGuards(arc-field)',
                      'nestedFieldGuards(arc-tail)', 'nestedFieldGuards(default-arc)', 'nestedFieldGuards(default-text)',
                      'currentLandBindings()', 'currentLandShapes()', 'currentLandGuards(pad)', 'currentLandGuards(via)',
                      'nestedFieldGuards(current-bare)', 'nestedFieldGuards(current-axis)', 'nestedFieldGuards(current-via)',
                      'nestedFieldGuards(current-drill)', 'nestedFieldGuards(current-tail)',
                      'nestedFieldAllowed()', 'nestedFieldGuards(track-alias)', 'nestedFieldGuards(track-depth)',
                      'nestedFieldGuards(split-T)', 'nestedFieldGuards(split-P)', 'nestedFieldGuards(split-V)',
                      'nestedFieldGuards(pad-height)', 'nestedFieldGuards(via-drill)',
                      'nestedFieldGuards(text-body)', 'nestedFieldGuards(place-body)',
                      'widthKeyRecording()', 'widthKeyConflicts()', 'widthKeyGuards()', 'widthKeyProtections()',
                      'widthKeyClearance(track)', 'widthKeyClearance(pad)', 'widthKeyClearance(border)',
                      'landKeyGuards(pad)', 'landKeyGuards(via)', 'landKeyConflicts()', 'landKeyRecording()',
                      'landKeyCheckpoint(pad)', 'landKeyCheckpoint(via)',
                      'repeatMixedArtworkFromMenu()', 'jumpStringMenuAndExactKey()', 'repeatLandSequence()',
                      'jumpPinMenuAndExactKey()', 'jumpNetworkSourceRoundTrip()', 'restoreDeletedTracksInBatches()',
                      'currentTrackAcrossBoards()'],
        }.items():
            methods = ['initTestCase()', *qa.CHECKS[suite], 'cleanupTestCase()']
            rows = [f'PASS   : Suite::{case}' for case in methods]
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

    def test_land_shots_do_not_accept_missing_or_repeated_windows(self):
        self.assertEqual(len(qa.LAND_SHOTS), 12)
        for name in qa.LAND_SHOTS:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, qa.LAND_SHOTS)
        target = self.root / 'pad-round-linked.png'
        target.write_bytes((self.root / 'via-ring-rejected.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, qa.LAND_SHOTS)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, qa.LAND_SHOTS)

    def test_pointer_shots_bind_both_previews_and_rejections(self):
        expected = {'pad-preview.png', 'via-preview.png', 'pad-rejected.png', 'via-rejected.png'}
        self.assertEqual(qa.NATIVE_GROUPS['pointer'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'pad-rejected.png'
        target.write_bytes((self.root / 'pad-preview.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_identify_requires_connected_conflict_unowned_and_preserves_baseline(self):
        expected = {'connected.png', 'conflict.png', 'unowned.png'}
        self.assertEqual(qa.NATIVE_GROUPS['identify'], expected)
        self.assertEqual(sum(len(names) for group,names in qa.NATIVE_GROUPS.items() if group not in ('route_preview','route_rules','manual_route','manual_sequence','track_continue')),55)
        required = [row for values in qa.CHECKS.values() for row in values if not row.startswith(('routePreview','routeRules','manualRoute','trackContinue'))]
        self.assertEqual(len(required), 318)
        for case in ('identifyNetworkFlow()', 'identifyNetworkInvalidation(response-selection)',
                     'identifyNetworkInvalidation(source)', 'identifySelectedCopper(other-conflict)',
                     'identifySelectedCopper(non-copper)', 'identifySelectedCopper(limited)'):
            self.assertIn(case, required)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        (self.root / 'conflict.png').write_bytes((self.root / 'connected.png').read_bytes())
        with self.assertRaises(ValueError):
            qa.check_shots(self.root, expected)

    def test_route_preview_extends_native_and_qa_gates_without_replacing_prior_cases(self):
        expected={'grid-preview.png','grid-rejected.png','grid-completed.png','non-grid-completed.png'}
        self.assertEqual(qa.NATIVE_GROUPS['route_preview'],expected)
        for case in ('routePreviewFlow(grid)','routePreviewFlow(non-grid)','routePreviewGeometry(target-angle)',
                     'routePreviewInvalidation(command-reentry)','routePreviewInvalidation(completed-source)'):
            self.assertIn(case,qa.CHECKS['copper']+qa.CHECKS['mainwindow-reentry'])
        self.assertEqual(sum(len(names) for group,names in qa.NATIVE_GROUPS.items() if group not in ('route_rules','manual_route','manual_sequence','track_continue')),59)
        for suite in ('copper','mainwindow-reentry'):
            methods=['initTestCase()',*qa.CHECKS[suite],'cleanupTestCase()']
            lines=[f'PASS   : Suite::{case}' for case in methods]
            raw='\n'.join([*lines,f'Totals: {len(lines)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite,raw),len(lines))
            for case in (case for case in methods if case.startswith('routePreview')):
                with self.subTest(case=case),self.assertRaisesRegex(ValueError,'关键用例'):
                    qa.qt_result(suite,raw.replace(case.encode(),b'unrelated()'))
        self.assertEqual(sum(len([case for case in cases if not case.startswith(('routeRules','manualRoute','trackContinue'))]) for cases in qa.CHECKS.values()),358)
        self.assertEqual(qa.gui.boards('keys','0.177.0-dev'),qa.gui.boards('keys','0.178.0-dev'))
        for name in expected: (self.root/name).write_bytes(b'\x89PNG\r\n\x1a\n'+name.encode())
        qa.check_shots(self.root,expected)
        (self.root/'grid-completed.png').write_bytes((self.root/'grid-preview.png').read_bytes())
        with self.assertRaisesRegex(ValueError,'重复'):qa.check_shots(self.root,expected)
        (self.root/'grid-completed.png').unlink()
        with self.assertRaisesRegex(ValueError,'缺失'):qa.check_shots(self.root,expected)

    def test_route_rules_adds_distinct_images_required_rows_and_preserves_boards(self):
        expected={'legal-result.png','middle-result.png','unowned-result.png','back-corrected-result.png'}
        self.assertEqual(qa.NATIVE_GROUPS['route_rules'],expected)
        self.assertEqual(sum(len(names) for group,names in qa.NATIVE_GROUPS.items() if group not in ('manual_route','manual_sequence','track_continue')),63)
        self.assertEqual(sum(len([c for c in cases if not c.startswith(('manualRoute','trackContinue'))]) for cases in qa.CHECKS.values()),401)
        self.assertEqual(qa.gui.boards('keys','0.178.0-dev'),qa.gui.boards('keys','0.179.0-dev'))
        for suite in ('copper','mainwindow-reentry'):
            cases=qa.CHECKS[suite]
            methods=['initTestCase()',*cases,'cleanupTestCase()']
            lines=[f'PASS   : Suite::{case}' for case in methods]
            raw='\n'.join([*lines,f'Totals: {len(lines)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite,raw),len(lines))
            for case in (case for case in cases if case.startswith('routeRules')):
                with self.subTest(case=case),self.assertRaisesRegex(ValueError,'关键用例'):
                    qa.qt_result(suite,raw.replace(case.encode(),b'unrelated()'))
        for name in expected: (self.root/name).write_bytes(b'\x89PNG\r\n\x1a\n'+name.encode())
        qa.check_shots(self.root,expected)
        target=self.root/'middle-result.png';target.write_bytes((self.root/'legal-result.png').read_bytes())
        with self.assertRaisesRegex(ValueError,'重复'):qa.check_shots(self.root,expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError,'缺失'):qa.check_shots(self.root,expected)

    def test_manual_route_preserves_401_checks_90_shots_and_27_boards(self):
        expected={'menu-confirm.png','third-rejected.png','enter-result.png','enter-reopened.png'}
        self.assertEqual(qa.NATIVE_GROUPS['manual_route'],expected)
        self.assertEqual(sum(len(names) for group,names in qa.NATIVE_GROUPS.items() if group not in ('manual_sequence','track_continue')),67)
        self.assertEqual(sum(sum(not case.startswith(('manualRouteSequence','trackContinue')) for case in cases) for cases in qa.CHECKS.values()),451)
        old=qa.gui.boards('keys','0.179.0-dev');new=qa.gui.boards('keys','0.180.0-dev')
        self.assertEqual({k:new[k] for k in old},old)
        self.assertEqual(len(old)+len(qa.gui.boards('move')),27)
        self.assertEqual(len([k for k in new if not k.startswith('sequence-')])+len(qa.gui.boards('move')),32)
        for suite in ('copper','mainwindow-reentry'):
            methods=['initTestCase()',*qa.CHECKS[suite],'cleanupTestCase()']
            lines=[f'PASS   : Suite::{case}' for case in methods]
            raw='\n'.join([*lines,f'Totals: {len(lines)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite,raw),len(lines))
            for case in (c for c in methods if c.startswith('manualRoute')):
                with self.subTest(case=case),self.assertRaisesRegex(ValueError,'关键用例'):
                    qa.qt_result(suite,raw.replace(case.encode(),b'unrelated()'))
        for name in expected:(self.root/name).write_bytes(b'\x89PNG\r\n\x1a\n'+name.encode())
        qa.check_shots(self.root,expected)
        target=self.root/'enter-result.png';target.write_bytes((self.root/'third-rejected.png').read_bytes())
        with self.assertRaisesRegex(ValueError,'重复'):qa.check_shots(self.root,expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError,'缺失'):qa.check_shots(self.root,expected)

    def test_manual_sequence_retains_451_checks_94_images_and_32_boards(self):
        expected={'enter-menu-two.png','menu-enter-bottom-reopened.png'}
        self.assertEqual(qa.NATIVE_GROUPS['manual_sequence'],expected)
        self.assertEqual(sum(sum(not c.startswith('trackContinue') for c in cases) for cases in qa.CHECKS.values()),456)
        self.assertEqual(sum(len(names) for group,names in qa.NATIVE_GROUPS.items() if group!='track_continue')+sum(map(len,qa.gui.SHOTS.values())),96)
        for suite in ('copper','mainwindow-reentry'):
            methods=['initTestCase()',*qa.CHECKS[suite],'cleanupTestCase()']
            lines=[f'PASS   : Suite::{case}' for case in methods]
            raw='\n'.join([*lines,f'Totals: {len(lines)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite,raw),len(lines))
            for case in (c for c in methods if c.startswith('manualRouteSequence')):
                with self.subTest(case=case),self.assertRaisesRegex(ValueError,'关键用例'):
                    qa.qt_result(suite,raw.replace(case.encode(),b'unrelated()'))
        for name in expected:(self.root/name).write_bytes(b'\x89PNG\r\n\x1a\n'+name.encode())
        qa.check_shots(self.root,expected)
        target=self.root/'enter-menu-two.png';target.write_bytes((self.root/'menu-enter-bottom-reopened.png').read_bytes())
        with self.assertRaisesRegex(ValueError,'重复'):qa.check_shots(self.root,expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError,'缺失'):qa.check_shots(self.root,expected)

    def test_track_continue_adds_required_cases_images_and_preserves_180(self):
        expected={'forward-ready.png','reverse-turn-ready.png','back-source-rejected.png'}
        self.assertEqual(qa.NATIVE_GROUPS['track_continue'],expected)
        self.assertEqual(sum(map(len,qa.CHECKS.values())),493)
        self.assertEqual(sum(map(len,qa.NATIVE_GROUPS.values()))+sum(map(len,qa.gui.SHOTS.values())),99)
        old=qa.gui.boards('keys','0.180.0-dev');new=qa.gui.boards('keys','0.181.0-dev')
        self.assertEqual({k:new[k] for k in old},old)
        self.assertEqual(len(new)+len(qa.gui.boards('move')),47)
        for suite,count in (('copper',23),('mainwindow-reentry',14)):
            cases=[c for c in qa.CHECKS[suite] if c.startswith('trackContinue')]
            self.assertEqual(len(cases),count)
            methods=['initTestCase()',*qa.CHECKS[suite],'cleanupTestCase()']
            lines=[f'PASS   : Suite::{case}' for case in methods]
            raw='\n'.join([*lines,f'Totals: {len(lines)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite,raw),len(lines))
            for case in cases:
                with self.subTest(case=case),self.assertRaisesRegex(ValueError,'关键用例'):
                    qa.qt_result(suite,raw.replace(case.encode(),b'unrelated()'))
        for name in expected:(self.root/name).write_bytes(b'\x89PNG\r\n\x1a\n'+name.encode())
        qa.check_shots(self.root,expected)
        target=self.root/'forward-ready.png';target.write_bytes((self.root/'reverse-turn-ready.png').read_bytes())
        with self.assertRaisesRegex(ValueError,'重复'):qa.check_shots(self.root,expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError,'缺失'):qa.check_shots(self.root,expected)

    def test_pad_pair_requires_each_case_and_three_distinct_images(self):
        expected = {'following.png', 'rejected.png', 'selected.png'}
        self.assertEqual(qa.NATIVE_GROUPS['pad_pair'], expected)
        for suite in ('copper', 'mainwindow-reentry'):
            cases = [case for case in qa.CHECKS[suite] if case.startswith('padPair')]
            self.assertEqual(len(cases), 24 if suite == 'copper' else 17)
            methods = ['initTestCase()', *qa.CHECKS[suite], 'cleanupTestCase()']
            rows = [f'PASS   : Suite::{case}' for case in methods]
            raw = '\n'.join([*rows, f'Totals: {len(rows)} passed, 0 failed, 0 skipped, 0 blacklisted, 1ms']).encode()
            self.assertEqual(qa.qt_result(suite, raw), len(rows))
            for case in cases:
                with self.subTest(case=case), self.assertRaisesRegex(ValueError, '关键用例'):
                    qa.qt_result(suite, raw.replace(case.encode(), b'unrelated()'))
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        (self.root / 'selected.png').write_bytes((self.root / 'following.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        (self.root / 'selected.png').unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_mixed_copy_requires_distinct_array_preview_rejection_and_result(self):
        expected = {'preview.png', 'rejected.png', 'result.png'}
        self.assertEqual(qa.NATIVE_GROUPS['mixed_copy'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'result.png'
        target.write_bytes((self.root / 'preview.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_mixed_block_requires_selection_preview_and_rejection(self):
        expected = {'selected.png', 'preview.png', 'rejected.png'}
        self.assertEqual(qa.NATIVE_GROUPS['mixed_block'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'rejected.png'
        target.write_bytes((self.root / 'preview.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_restore_requires_list_and_conflict(self):
        expected = {'list.png', 'conflict.png', 'track-batch.png'}
        self.assertEqual(qa.NATIVE_GROUPS['restore'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'track-batch.png'
        target.write_bytes((self.root / 'list.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_move_requires_old_and_new_shapes_and_rejection(self):
        expected = {'pad-rejected.png', 'text-preview.png', 'track-preview.png', 'checked-turn.png'}
        self.assertEqual(qa.NATIVE_GROUPS['move_pointer'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'checked-turn.png'
        target.write_bytes((self.root / 'text-preview.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_silk_pointer_requires_each_shape_and_a_rejection(self):
        expected = {'arc-preview.png', 'fill-preview.png', 'text-preview.png', 'fill-rejected.png'}
        self.assertEqual(qa.NATIVE_GROUPS['silk_pointer'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'text-preview.png'
        target.write_bytes((self.root / 'arc-preview.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_silk_shots_are_required_and_distinct(self):
        expected = {'fill-suggestion.png', 'arc-suggestion.png', 'fill-rejected.png', 'arc-rejected.png'}
        self.assertEqual(qa.NATIVE_GROUPS['silk'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'arc-rejected.png'
        target.write_bytes((self.root / 'arc-suggestion.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_current_land_shots_are_required_and_distinct(self):
        expected = {'pad-suggestion.png', 'via-ring.png', 'pad-placement.png', 'via-placement.png'}
        self.assertEqual(qa.NATIVE_GROUPS['current'], expected)
        for name in expected:
            (self.root / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        qa.check_shots(self.root, expected)
        target = self.root / 'via-ring.png'
        target.write_bytes((self.root / 'via-placement.png').read_bytes())
        with self.assertRaisesRegex(ValueError, '重复'):
            qa.check_shots(self.root, expected)
        target.unlink()
        with self.assertRaisesRegex(ValueError, '缺失'):
            qa.check_shots(self.root, expected)

    def test_native_shot_groups_are_bound_to_test_environment_and_results(self):
        self.assertEqual(qa.NATIVE_GROUPS['width'], {'ft-focus.png', 'ft-suggestion.png', 'ft-rejected.png', 'ft-reopened.png'})
        self.assertEqual(qa.NATIVE_GROUPS['land'], qa.LAND_SHOTS)
        self.assertEqual(qa.NATIVE_GROUPS['studio'], qa.STUDIO_SHOTS)
        self.assertFalse(qa.NATIVE_GROUPS.keys() & qa.gui.SHOTS.keys())
        env = {'QT_QPA_PLATFORM': 'offscreen'}
        with patch.object(qa, 'execute') as run:
            qa.collect_tests(self.root, self.root, env, 'ctest')
        self.assertEqual(env, {'QT_QPA_PLATFORM': 'offscreen'})
        for group, names in qa.NATIVE_GROUPS.items():
            path = self.root / group
            self.assertEqual(run.call_args.args[2][f'PT_QA_{group.upper()}_SHOTS'], str(path))
            for name in names:
                (path / name).write_bytes(b'\x89PNG\r\n\x1a\n' + name.encode())
        focus = self.root / 'width/ft-focus.png'
        focus.write_bytes((self.root / 'width/ft-suggestion.png').read_bytes())
        with self.assertRaisesRegex(ValueError, 'width 截图重复'):
            qa.test_results(self.root)
        focus.unlink()
        with self.assertRaisesRegex(ValueError, 'width 截图缺失'):
            qa.test_results(self.root)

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
