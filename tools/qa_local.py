"""从当前源文件独立构建并离屏回归；不读历史程序、现场材料或代理会话。"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import qa_gui as gui
from history_audit import deployment, junit, sha
from pve_offline import ROOT, check_root, plain, require, walk

BUILD = ROOT / 'build/qa-local'
WORK = ROOT / '.local-analysis/qa-local'
PYTHON = {'overlay': 17, 'legacy-text': 14, 'drill-compare': 14, 'package-release': 26}
QT = '''studio studio-workflow pcb-check pcb-layout track-placement free-track-codec track-insertion-plan
track-placement-controller track-preflight-workflow track-created-writing track-placement-ui
track-created-workflow mainwindow-created-save mainwindow-reentry product-track-creation track-creation
writing editing shell pcb selection navigation endpoint-snap library netlist copper'''.split()
STUDIO_SHOTS = {'v20a-' + name + '.png' for name in ('preview', 'violation', 'clean', 'reopened')}
LAND_SHOTS = {kind + '-' + name + '.png' for kind in ('pad', 'via')
              for name in ('first-focus', 'second-focus', 'first-apply', 'second-apply', 'reopened')}
LAND_SHOTS.update({'pad-round-linked.png', 'via-ring-rejected.png'})
WIDTH_SHOTS = {'ft-' + stage + '.png' for stage in ('focus', 'suggestion', 'rejected', 'reopened')}
CURRENT_SHOTS = {'pad-suggestion.png', 'via-ring.png', 'pad-placement.png', 'via-placement.png'}
SILK_SHOTS = {kind + '-' + stage + '.png' for kind in ('fill', 'arc') for stage in ('rejected', 'suggestion')}
POINTER_SHOTS = {kind + '-' + stage + '.png' for kind in ('pad', 'via') for stage in ('preview', 'rejected')}
SILK_POINTER_SHOTS = {'arc-preview.png', 'fill-preview.png', 'text-preview.png', 'fill-rejected.png'}
MOVE_POINTER_SHOTS = {'pad-rejected.png', 'text-preview.png', 'track-preview.png', 'checked-turn.png'}
MOVE_EDGES = ('focus', 'layer', 'selection', 'dialog-reselect', 'dialog-reload', 'reload', 'failed-read',
              'dialog-save', 'save', 'measure', 'publish-click', 'publish-undo', 'modal')
POINTER_EDGES = ('layer', 'focus', 'measure', 'modal', 'read', 'failed-read', 'dialog-save', 'dialog-layer',
                 'publish-layer', 'publish-focus', 'publish-save', 'publish-undo', 'publish-click')
# 原生截图按专项分目录，采集与回执复核共用清单；不改变历史场景的输出集合。
NATIVE_GROUPS = {'studio': STUDIO_SHOTS, 'land': LAND_SHOTS, 'width': WIDTH_SHOTS, 'current': CURRENT_SHOTS,
                 'silk': SILK_SHOTS, 'pointer': POINTER_SHOTS, 'silk_pointer': SILK_POINTER_SHOTS,
                 'move_pointer': MOVE_POINTER_SHOTS, 'restore': {'list.png', 'conflict.png', 'track-batch.png'},
                 'mixed_block': {'selected.png', 'preview.png', 'rejected.png'},
                 'mixed_copy': {'preview.png', 'rejected.png', 'result.png'},
                 'pad_pair': {'following.png', 'rejected.png', 'selected.png'},
                 'route_preview': {'grid-preview.png', 'grid-rejected.png', 'grid-completed.png', 'non-grid-completed.png'},
                 'track_continue': {'forward-ready.png', 'reverse-turn-ready.png', 'back-source-rejected.png'},
                 'manual_sequence': {'enter-menu-two.png', 'menu-enter-bottom-reopened.png'},
                 'manual_route': {'menu-confirm.png', 'third-rejected.png', 'enter-result.png', 'enter-reopened.png'},
                 'route_rules': {'legal-result.png', 'middle-result.png', 'unowned-result.png', 'back-corrected-result.png'},
                 'identify': {'connected.png', 'conflict.png', 'unowned.png'}}
CHECKS = {
    'studio-workflow': ['legacyParameterDispatch()', 'landKeyGrammar()', 'widthKeyGrammar()', 'currentLandGrammar()', 'silkPlaceGrammar()'],
    'editing': ['identicalBoardRequestsAfterMove(放弃并换板)', 'identicalBoardRequestsAfterMove(默认取消)',
                'identicalBoardRequestsAfterMove(框内第三次读取使放弃失效)'],
    'mainwindow-reentry': [*(f'trackContinueFlow({row})' for row in
                           ('forward', 'reverse-turn', 'bottom', 'default-cancel', 'middle', 'branch', 'back-source', 'layer', 'source', 'rules', 'revision', 'board', 'reenter', 'text')),
                           *(f'manualRouteSequenceFlow({row})' for row in ('enter-menu', 'menu-enter-bottom')),
                           *(f'manualRouteFlow({row})' for row in
                           ('enter', 'menu', 'default-cancel', 'third', 'last', 'layer', 'source', 'switch-net', 'rules', 'reenter', 'revision', 'board', 'command-reentry', 'text', 'consume-layer', 'consume-reenter')),
                           *(f'routeRulesFlow({row})' for row in ('legal', 'middle', 'third', 'hidden-via', 'unowned', 'keepout', 'back-corrected')),
                           'padPairFlow()', *(f'padPairInvalidation({row})' for row in
                           ('escape', 'focus', 'deactivate', 'hide', 'layer', 'source', 'source-failure', 'clear-source', 'board', 'board-failure',
                            'revision', 'rules', 'reenter', 'async-source', 'response-reentry', 'destroy-active')),
                           'routePreviewFlow(grid)', 'routePreviewFlow(non-grid)',
                           *(f'routePreviewInvalidation({row})' for row in
                             ('escape', 'focus', 'deactivate', 'hide', 'layer', 'source', 'source-failure', 'clear-source', 'board', 'board-failure',
                              'revision', 'rules', 'reenter', 'response-reentry', 'command-reentry', 'command-recursive', 'destroy-active', 'completed-source')),
                           'identifyNetworkFlow()', *(f'identifyNetworkInvalidation({row})' for row in
                           ('selection', 'revision', 'reload', 'source', 'external', 'clear', 'no-source', 'failed-net', 'response-selection')),
                           'mixedCopyFlow()', 'mixedBlockFlow()', 'restoreBorderBatchMenu()', 'mixedRestoreMenu()',
                           *(f'movePointerFlow({row})' for row in ('pad', 'via', 'text', 'arc', 'fill', 'track')),
                           'movePointerComponent(checked)', 'movePointerComponent(mixed)',
                           'silkPointerFlow(arc)', 'silkPointerFlow(fill)', 'silkPointerFlow(text)',
                           'landPointerFlow(pad)', 'landPointerFlow(via)',
                           'silkPlaceProperties(fill)', 'silkPlaceProperties(arc)',
                           'currentLandProperties(pad)', 'currentLandProperties(via)',
                           'widthKeyProperties()', 'landKeyProperties(pad)', 'landKeyProperties(via)',
                           'staleDiscardPreservesCheckpoint(successor)',
                           'staleSaveCannotWriteReplacement(asynchronous)',
                           'pendingReadRejectsArtworkDialog(repeat-replace)', 'pendingReadRejectsArtworkDialog(repeat-failed)',
                           'pendingReadRejectsArtworkDialog(jump-replace)', 'pendingReadRejectsArtworkDialog(jump-failed)',
                           'ownedSaveLosesAuthority(replace)', 'ownedSaveLosesAuthority(cancel)',
                           'ownedSaveLosesAuthority(superseded)', 'ownedSaveLosesAuthority(failed)',
                           'ownedSaveLosesAuthority(pending)',
                           *(f'studioProjectIsolation(v{n}a)' for n in range(15, 21))],
    'netlist': ['protectedLoopThroughConfirmation(cancel)', 'protectedLoopThroughConfirmation(layer)',
                'protectedLoopThroughConfirmation(apply)'],
    'copper': [*(f'trackContinue({row})' for row in
               ('forward', 'reverse', 'turn', 'reverse-turn', 'bottom', 'middle', 'branch', 'cross', 'overlap', 'unowned', 'outside', 'incompatible',
                'same-group', 'third', 'back-source', 'end-overlap', 'other-segment', 'forged-line', 'forged-pin', 'stale', 'switch-net', 'rules', 'history')),
               *(f'manualRouteSequence({row})' for row in ('top', 'bottom', 'same-net')),
               *(f'manualRouteCommit({row})' for row in
               ('legal', 'bottom', 'third-bypass', 'third-touch', 'last-conflict', 'unowned', 'hidden-unknown',
                'fractional', 'angle', 'self-cross', 'zero', 'unfinished', 'forged-complete', 'forged-start', 'forged-net', 'forged-layer',
                'forged-board', 'forged-network', 'changed-net-bytes', 'width', 'rules', 'edge', 'keepout', 'size-exact', 'size-one-short',
                'capacity-exact', 'capacity-one-short', 'stale-revision', 'switch-net', 'double-apply', 'redo-branch', 'checkpoint', 'other-net-preserved', 'forged-preview')),
               *(f'routeRules({row})' for row in
               ('legal', 'bottom', 'through-endpoints', 'track-less', 'track-equal', 'track-greater',
                'pad-less', 'pad-equal', 'pad-greater', 'via-less', 'via-equal', 'via-greater', 'middle', 'end-cap', 'corner',
                'third', 'same-group-nonendpoint', 'hidden-via', 'opposite-layer', 'unowned', 'tangent', 'keepout', 'keepout-tangent',
                'edge-less', 'edge-equal', 'edge-greater', 'budget', 'elements', 'time', 'coverage', 'endpoint-proof', 'identity', 'width', 'no-segment', 'confirmed-and-hover', 'back-corrected')),
               *(f'routePreviewGeometry({row})' for row in
               ('straight', 'corners', 'diagonal', 'non-grid', 'non-grid-start', 'zero', 'reverse', 'self-cross', 'old-touch',
                'old-overlap', 'angle', 'outside', 'nan', 'no-pair', 'one-pad', 'bottom', 'back-completed', 'limit', 'target-angle', 'target-pass')),
               *(f'padPairSelection({row})' for row in
               ('pair', 'bottom', 'through', 'same-group', 'other-net', 'overlap', 'hidden-pad', 'hidden-access', 'incompatible', 'non-access', 'hole',
                'missing', 'duplicate', 'conflict', 'uncertain', 'unsupported', 'embedded', 'no-source', 'mutated-source', 'no-frame', 'oversize',
                'metadata', 'reenter', 'inspection-not-authority')),
               *(f'identifySelectedCopper({row})' for row in
               ('track', 'pad', 'via', 'unowned', 'no-source', 'conflict', 'other-conflict', 'tangent', 'missing', 'ambiguous', 'ambiguous-name', 'duplicate-pin', 'conflict-pin', 'other-missing',
                'metadata', 'seven-field', 'unsupported', 'non-copper', 'limited', 'not-ready')),
               'selectIndependentLoop()', 'keepLoopPathAtJunction()', 'compareFourLoopPaths()'],
    'library': ['addAndRemoveBoardComponents()'],
    'writing': ['mixedCopyHistory()', 'mixedCopyComponents()', 'mixedCopyLimits()',
                'mixedBlockHistory()', 'mixedBlockRestrictions()', 'mixedBlockConcave()',
                *(f'{case}({row})' for case in ('mixedBlockClearance', 'mixedCopyClearance') for row in
                ('cross-source', 'cross-target', 'other-layer-9', 'other-layer-10', 'via', 'pad', 'arc', 'copper', 'keepout',
                 'edge-9', 'edge-10', 'silk-edge', 'silk-inside', 'netdef')),
                'restoreBorderCandidates()', *(f'restoreTrackClearance({row})' for row in
                ('silk-9', 'silk-10', 'silk-edge', 'signal-pair', 'prefix-9', 'prefix-10', 'record-9', 'record-10', 'record-pad')),
                'mixedRestoreBytes()', 'mixedRestoreIdentity()', 'mixedRestoreGuards()', 'trackAndRecordTransitions()',
                'reviewIndependentBoardLoops()', 'keepManyLoopSegments()', 'repeatArtworkHistory()', 'isolatedWidthPatch()'],
    'shell': [*(f'mixedBlockRetry({row})' for row in ('click', 'short', 'flat', 'outside', 'blank', 'simple-ft')),
              'mixedBlockVisibility()', 'mixedCopyRepeat()', *(f'{case}({row})' for case in
              ('mixedBlockInvalidation', 'mixedCopyInvalidation') for row in
              ('focus', 'layer', 'selection', 'network', 'reload', 'dialog-save', 'dialog-reselect', 'escape', 'publish-undo',
               'command-focus', 'dialog-focus', 'network-failed', 'command-layer')),
              'mixedCopyInvalidation(dialog-count)', 'mixedCopyInvalidation(dialog-step)',
              'mixedRestoreTrackBatch()', 'mixedRestoreKeys()', 'movePointerSnap()', 'movePointerMixedTrack()',
              *(f'movePointerInvalidation({row})' for row in MOVE_EDGES),
              'silkPointerKey()', 'silkPointerLimits()', *(f'silkPointerInvalidation({row})' for row in POINTER_EDGES),
              'landPointerInput()', 'landPointerLimits()', *(f'landPointerInvalidation({row})' for row in POINTER_EDGES),
              'silkDefaults(arc)', 'silkDefaults(text)', 'silkPlacementBounds()',
              'silkPlacementGuards(fill)', 'silkPlacementGuards(arc)', 'silkPlacementGuards(default)',
              'currentLandBindings()', 'currentLandShapes()', 'currentLandGuards(pad)', 'currentLandGuards(via)',
              'nestedFieldAllowed()', *(f'nestedFieldGuards({row})' for row in
              ('track-alias', 'track-depth', 'split-T', 'split-P', 'split-V', 'pad-height', 'via-drill', 'text-body', 'place-body',
               'fill-bare', 'fill-axis', 'arc-field', 'arc-tail', 'default-arc', 'default-text',
               'current-bare', 'current-axis', 'current-via', 'current-drill', 'current-tail')),
              'widthKeyRecording()', 'widthKeyConflicts()', 'widthKeyGuards()', 'widthKeyProtections()',
              'widthKeyClearance(track)', 'widthKeyClearance(pad)', 'widthKeyClearance(border)',
              'landKeyGuards(pad)', 'landKeyGuards(via)', 'landKeyConflicts()', 'landKeyRecording()',
              'landKeyCheckpoint(pad)', 'landKeyCheckpoint(via)',
              'jumpKeyTargets()', 'restoreTrackKey()', 'currentTrackKey()', 'keySilkFields()', 'keySilkGuards()',
              'repeatMixedArtworkFromMenu()', 'jumpStringMenuAndExactKey()', 'repeatLandSequence()',
              'jumpPinMenuAndExactKey()', 'jumpNetworkSourceRoundTrip()', 'restoreDeletedTracksInBatches()',
              'currentTrackAcrossBoards()'],
}
BINARIES = ('pt-renew.exe', 'pt-pcb-check.exe', 'generic/ptqa.dll')


def sources(root):
    check_root(root / 'src')
    check_root(root / 'tests')
    paths = [root / 'CMakeLists.txt', root / 'scripts/package-release.py', root / 'tests/FileDialogTestEnvironment.h',
             root / 'tests/NativeFlow.h', root / 'tests/PadPairFixture.h']
    paths.extend(p for p in walk(root / 'src') if p.suffix in ('.h', '.in', '.cpp'))
    paths.extend((root / 'tests').glob('*Tests.cpp'))
    paths.extend(root / 'tests/gui_harness' / name for name in ('CMakeLists.txt', 'Driver.cpp', 'keys.json'))
    paths.extend(root / 'tests' / f'test_{name}.py' for name in (
        'legacy_overlays', 'legacy_text', 'compare_drill', 'package_release'))
    paths.extend(root / 'tools' / name for name in (
        'InspectLibrary.cpp', 'InspectNetlist.cpp', 'InspectCopper.cpp', 'InspectPcb.cpp', 'StudioNetConvert.cpp',
        'StudioKeyCheck.cpp', 'StudioV3Convert.cpp', 'StudioPadsConvert.cpp', 'inspect_legacy_overlays.py',
        'inspect_legacy_text.py', 'compare_drill.py'))
    return {p.relative_to(root).as_posix(): sha(p) for p in sorted(paths)}


def runner():
    return {name: sha(ROOT / name) for name in (
        'tools/qa_local.py', 'tools/qa_gui.py', 'tools/history_audit.py', 'tools/build_archive.py',
        'tools/pve_offline.py', 'scripts/Test-LocalQA.ps1', 'scripts/Enter-QtEnv.ps1')}


def snapshot(dest, manifest):
    check_root(dest.parent)
    dest.mkdir()
    for name, value in manifest.items():
        require(not Path(name).anchor and ':' not in name and '\\' not in name
                and all(part not in ('', '.', '..') for part in name.split('/')), '输入必须是工程相对路径')
        require(sha(ROOT / name) == value, f'快照来源变化：{name}')
        target = dest / name
        target.parent.mkdir(parents=True, exist_ok=True)
        check_root(target.parent)
        with (ROOT / name).open('rb') as source, target.open('xb') as stream:
            shutil.copyfileobj(source, stream)
    check_snapshot(dest, manifest)


def check_snapshot(dest, manifest):
    check_root(dest)
    require({p.relative_to(dest).as_posix(): sha(p) for p in walk(dest)} == manifest, '隔离构建输入发生变化')


def runtime(qt, temp):
    system = Path(os.environ['SystemRoot'])
    env = {key: os.environ[key] for key in ('SystemRoot', 'WINDIR', 'SystemDrive', 'COMSPEC') if key in os.environ}
    env.update(PATH=os.pathsep.join(map(str, (qt / 'bin', system / 'System32'))),
               TEMP=str(temp), TMP=str(temp), QT_QPA_PLATFORM='offscreen', QT_FORCE_STDERR_LOGGING='1',
               QT_QPA_PLATFORM_PLUGIN_PATH=str(qt / 'plugins/platforms'), PYTHONDONTWRITEBYTECODE='1',
               PYTHONNOUSERSITE='1', PYTHONUTF8='1')
    return env


def execute(cmd, cwd, env, log, timeout):
    print('执行', Path(cmd[0]).name, log.name, flush=True)
    with log.open('xb') as stream:
        result = subprocess.run(cmd, cwd=cwd, env=env, timeout=timeout, stdout=stream, stderr=subprocess.STDOUT)
    if result.returncode:
        print(log.read_bytes()[-2500:].decode('utf8', errors='replace'))
        raise RuntimeError(f'{log.name} 退出 {result.returncode}')


def alpha_version(root):
    # 期望值来自本批源码，不从待验程序、缓存或事件反推。
    projects = re.findall(r'(?m)^project\(PtRenew VERSION (\d+\.\d+\.\d+) LANGUAGES CXX\)$',
                          (root / 'CMakeLists.txt').read_text(encoding='utf8'), re.ASCII)
    require(len(projects) == 1, '无法确定唯一的工程版本')
    return projects[0] + '-alpha'


def compile_project(src, build, driver, qt, temp, out):
    env = dict(os.environ, TEMP=str(temp), TMP=str(temp), CMAKE_PREFIX_PATH=str(qt))
    for key in ('CMAKE_TOOLCHAIN_FILE', 'CMAKE_PROJECT_INCLUDE', 'CMAKE_GENERATOR', 'CMAKE_BUILD_TYPE',
                'CMAKE_CXX_COMPILER_LAUNCHER', 'CMAKE_C_COMPILER_LAUNCHER', 'CMAKE_INSTALL_PREFIX'):
        env.pop(key, None)
    common = ['cmake', '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', f'-DCMAKE_PREFIX_PATH={qt}',
              '-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF', '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF']
    execute([*common, '-S', src, '-B', build, '-DPT_RENEW_RELEASE_BUILD=ON', '-DBUILD_TESTING=ON',
             f'-DPython3_EXECUTABLE={sys.executable}'], src, env, out / 'configure.log', 180)
    execute([*common, '-S', src / 'tests/gui_harness', '-B', driver, '-DPT_QA_VERSION=' + alpha_version(src)],
            src, env, out / 'plugin-configure.log', 180)
    execute(['cmake', '--build', driver, '--parallel', '2'], src, env, out / 'plugin-build.log', 300)
    targets = [f'pt-{name}-tests' for name in QT]
    execute(['cmake', '--build', build, '--parallel', '4', '--target', 'pt-renew', *targets],
            src, env, out / 'build.log', 1200)
    shutil.copyfile(build / 'generated/release-config.txt', out / 'release-config.txt')


def qt_result(name, raw):
    # QtTest 日志可能混合本机代码页的诊断与 UTF-8 测试名。
    totals = re.findall(rb'(?m)^Totals: (\d+) passed, (\d+) failed, (\d+) skipped, (\d+) blacklisted,', raw)
    passed = [line for line in raw.splitlines() if line.startswith(b'PASS   : ')]
    require(len(totals) == 1 and tuple(map(int, totals[0])) == (len(passed), 0, 0, 0)
            and len(passed) > 2 and not re.search(rb'(?m)^(?:FAIL!|SKIP |XFAIL|XPASS)', raw),
            f'QtTest 结果缺失、失败或跳过：{name}')
    for check in CHECKS.get(name, []):
        require(sum(line.endswith(b'::' + check.encode('utf8')) for line in passed) == 1,
                f'关键用例未唯一通过：{check}')
    return len(passed)


def check_shots(folder, expected):
    check_root(folder)
    require({p.relative_to(folder).as_posix() for p in walk(folder)} == expected, f'{folder.name} 截图缺失或多余')
    for name in expected:
        with (folder / name).open('rb') as f:
            require(f.read(8) == b'\x89PNG\r\n\x1a\n', f'截图格式不符：{name}')
    require(len({sha(folder / name) for name in expected}) == len(expected), f'{folder.name} 截图重复')


def studio_shots(folder):
    check_shots(folder, STUDIO_SHOTS)


def release_config(out, version):
    config = {}
    for line in (out / 'release-config.txt').read_text(encoding='utf8').splitlines():
        key, sep, value = line.partition('=')
        require(sep and re.fullmatch('[a-z_]+', key) and key not in config, '版本或能力配置键重复或无效')
        config[key] = value
    expected = {'version': version, 'configuration': 'Release', 'qt_version': '6.12.0', 'track_creation': 'ON'}
    require(all(config.get(key) == value for key, value in expected.items()), '版本或能力配置不符')
    require((out / 'version.log').read_bytes().splitlines() == [b'pt-renew ' + version.encode('ascii')],
            '受验主程序实际版本不符')


def results(out):
    release_config(out, alpha_version(ROOT))
    return test_results(out)


def test_results(out):
    for group, names in NATIVE_GROUPS.items():
        check_shots(out / group, names)
    raw = (out / 'ctest.xml').read_bytes()
    junit(raw)
    cases = {case.get('name'): case for case in ET.fromstring(raw).findall('testcase')}
    require(set(cases) == {f'pt-{name}-tests' for name in [*PYTHON, *QT]}, '实际 CTest 集合不符')
    python = 0
    for name, minimum in PYTHON.items():
        output = cases[f'pt-{name}-tests'].findtext('system-out') or ''
        match = re.search(r'Ran (\d+) tests in [^\n]+\n\s*OK\s*\Z', output)
        require(match and int(match[1]) >= minimum, f'Python 测试缺失或跳过：{name}')
        python += int(match[1])
    qt = {name: qt_result(name, (out / f'{name}-test-results.txt').read_bytes()) for name in QT}
    return {'ctest': len(cases), 'python': python, 'qt': qt}


def collect_tests(build, out, env, ctest):
    env = dict(env)
    for group in NATIVE_GROUPS:
        folder = out / group
        folder.mkdir()
        check_root(folder)
        env[f'PT_QA_{group.upper()}_SHOTS'] = str(folder)
    try:
        execute([ctest, '--test-dir', build, '--no-tests=error', '--output-on-failure', '--output-junit',
                 out / 'ctest.xml', '-j', '1'], build, env, out / 'ctest.log', 900)
    except (RuntimeError, subprocess.TimeoutExpired):
        # 测试失败时保留当批精确程序；不能用之后的重编结果替代。
        failed = {p.name: p for p in build.glob('pt-*.exe') if p.name not in BINARIES}
        if failed:
            package(out, failed, inventory(failed), 'failed-tests.zip')
        raise
    finally:
        for path in build.glob('*-test-results.txt'):
            plain(path)
            shutil.copyfile(path, out / path.name)


def run_tests(build, out, env, ctest):
    collect_tests(build, out, env, ctest)
    totals = results(out)
    print('CTest', totals['ctest'], 'QtTest', sum(totals['qt'].values()), 'Python', totals['python'], flush=True)
    return totals


def images(build, driver):
    return {name: (driver if '/' in name else build) / name for name in BINARIES}


def inventory(paths):
    return {name: [plain(path), sha(path)] for name, path in paths.items()}


def package(out, paths, expected, filename='candidate.zip'):
    path = out / filename
    with zipfile.ZipFile(path, 'x', compression=zipfile.ZIP_DEFLATED) as archive:
        for name, image in paths.items():
            archive.write(image, name)
    with zipfile.ZipFile(path) as archive:
        deployment(archive, expected)


def replay(out, paths, driver, env, version):
    for scene in gui.SHOTS:
        dest = out / scene
        dest.mkdir()
        check_root(dest)
        data = gui.boards(scene, version)
        gui.write(dest / 'silk.pcb', data['silk'])
        child = dict(env, QT_PLUGIN_PATH=str(driver), PT_QA_SCENARIO=scene, PT_QA_ROOT=dest.as_posix())
        with (dest / 'stdout.txt').open('xb') as stdout, (dest / 'stderr.txt').open('xb') as stderr:
            proc = subprocess.run([paths['pt-renew.exe'], '-plugin', 'ptqa'], cwd=dest, env=child,
                                  stdout=stdout, stderr=stderr, timeout=60)
        require(proc.returncode == 0, f'{scene} 离屏程序退出 {proc.returncode}')
        files = gui.inspect(dest, scene, version=version)
        for name in data:
            board = dest / (name + '.pcb')
            report = json.loads(subprocess.run([paths['pt-pcb-check.exe'], board], env=env, cwd=dest,
                                               capture_output=True, timeout=20, check=True).stdout)
            require(report['succeeded'] and report['sha256'] == files[board.name]
                    and report['originalSoftwareCompatibilityVerified'] is False, f'检查器结果不符：{board.name}')
        require(gui.inspect(dest, scene, version=version) == files, '板图重读期间输出变化')
        print(scene, '截图', len(gui.SHOTS[scene]), '板图', len(data), flush=True)


def outputs(out):
    check_root(out)
    return {p.relative_to(out).as_posix(): sha(p) for p in walk(out) if p != out / 'receipt.json'}


def location(slot):
    return WORK / gui.batch(slot).name


def run(slot):
    out = location(slot)
    qt = Path(os.environ.get('QTDIR', '')).resolve()
    ctest = shutil.which('ctest')
    require(os.name == 'nt' and ctest and shutil.which('cl') and (qt / 'plugins/platforms/qoffscreen.dll').is_file(),
            '请使用 scripts/Test-LocalQA.ps1 启用 Qt 和 MSVC')
    for parent in (WORK.parent, BUILD.parent):
        gui.prepare(parent, 2**31)
    gui.prepare(WORK, 2**31)
    gui.prepare(BUILD, 2**31)
    out.mkdir()
    check_root(out)
    receipt = {'slot': slot, 'passed': False}
    try:
        receipt['sources'] = sources(ROOT)
        receipt['runner'] = runner()
        with tempfile.TemporaryDirectory(dir=BUILD) as temp:
            scratch = Path(temp)
            src, build, driver, private = (scratch / name for name in ('source', 'product', 'driver', 'private'))
            private.mkdir()
            snapshot(src, receipt['sources'])
            print('独立源码快照', len(receipt['sources']), '项', flush=True)
            compile_project(src, build, driver, qt, private, out)
            paths = images(build, driver)
            receipt['images'] = inventory(paths)
            package(out, paths, receipt['images'])
            env = runtime(qt, private)
            version = alpha_version(src)
            execute([paths['pt-renew.exe'], '--version'], private, env, out / 'version.log', 20)
            release_config(out, version)
            receipt['tests'] = run_tests(build, out, env, ctest)
            replay(out, paths, driver, env, version)
            require(inventory(paths) == receipt['images'], '运行期间候选身份变化')
            check_snapshot(src, receipt['sources'])
            require(sources(ROOT) == receipt['sources'] and runner() == receipt['runner'], '运行期间源文件变化')
        receipt['outputs'] = outputs(out)
        receipt['passed'] = True
    except Exception as error:
        receipt['error'] = str(error)
        raise
    finally:
        print('本批回执 SHA-256', gui.record(out / 'receipt.json', receipt))


def audit(slot, expected):
    out = location(slot)
    path = out / 'receipt.json'
    require(sha(path) == expected, '回执与外部摘要不符')
    row = json.loads(path.read_bytes())
    require(row['passed'] is True and row['slot'] == slot and row['outputs'] == outputs(out), '批次失败或输出变化')
    require(row['sources'] == sources(ROOT) and row['runner'] == runner(), '工程代码与回执不符')
    require(set(row['images']) == set(BINARIES), '候选清单不符')
    with zipfile.ZipFile(out / 'candidate.zip') as archive:
        deployment(archive, row['images'])
    require(results(out) == row['tests'], '测试统计变化')
    for scene in gui.SHOTS:
        gui.inspect(out / scene, scene, version=alpha_version(ROOT))
    print('独立回归证据通过：', slot, 'CTest', row['tests']['ctest'], 'QtTest', sum(row['tests']['qt'].values()),
          'Python', row['tests']['python'], '程序回放截图', sum(map(len, gui.SHOTS.values())),
          '原生专项截图', {group: len(names) for group, names in NATIVE_GROUPS.items()})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    commands.add_parser('run').add_argument('slot', help='全新批次名')
    verify = commands.add_parser('audit')
    verify.add_argument('slot', help='批次名')
    verify.add_argument('--receipt', required=True, help='运行输出的回执 SHA-256')
    args = parser.parse_args()
    if args.action == 'run':
        run(args.slot)
    else:
        audit(args.slot, args.receipt)
