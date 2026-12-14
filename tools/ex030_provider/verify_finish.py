"""只执行独立收尾探针的 Qt 离屏自测；不启动 Windows 平台插件或现场通道。"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess
import sys

sys.dont_write_bytecode = True
import verify_continuation as legacy

ROOT = Path(__file__).resolve().parents[2]
P2 = ROOT / '.local-analysis/acceptance-wave/ex030-orca/pve/p2'
EXE = ROOT / 'build/ex030-p2-finish/discard.exe'
QT = Path.home() / 'scoop/apps/qt6-msvc/6.12.0'
ERRORS = {
    'early-finish': '正常收尾按钮的阶段', 'duplicate-finish': '正常收尾按钮的阶段',
    'control-focus-loss': '失去焦点', 'extra-input': '非许可输入事件',
    'early-control-close': '计划外的控制窗关闭', 'early-main-close': '计划外的主窗关闭',
    'early-control-hide': ('收尾窗口提前隐藏', '原收尾窗口失去活动状态'), 'early-box-close': '计划外的对话框关闭',
    'wrong-button': '错误的控制窗按钮',
    'cancel-exit': '不允许外部按下取消按钮', 'control-timeout': '等待外部正常收尾超时',
    'exit-timeout': '等待退场框外部放弃超时',
}
BLOCKED = {'reject-external-finish': '--external-finish', 'reject-invalid-self-test': '--self-test-finish'}
LEGACY = ('legacy-discard', 'legacy-sample', 'legacy-continuation')
CASES = ('normal', *ERRORS, *BLOCKED, *LEGACY)
need = legacy.need


def verify(case, result, rows):
    code = 0 if case == 'normal' else 2 if case in BLOCKED else 10
    need(result['exit'] == code, f'退出码预期 {code}、实见 {result["exit"]}；{result["errors"]}')
    if case in BLOCKED:
        need(not rows, '拒绝错误入口前不应初始化 Qt 或写记录')
        return

    def events(event, phase=None):
        return [r for r in rows if r['event'] == event and (phase is None or r['phase'] == phase)]

    def one(event, phase=None):
        matches = events(event, phase)
        need(len(matches) == 1, f'{event} 次数不为 1')
        return matches[0]

    need(rows and all(r['mode'] == 'external-finish' and r['selfTest'] and r['platform'] == 'offscreen' and
                      r['pid'] == result['pid'] and r.keys() == rows[0].keys() and r['phase'] in
                      {'control', 'exit', 'closed', 'end'} and r['ms'] == r['qpc'] // 10000 and r['qpc'] > 0 and
                      r['revision'] == 3 and r['tracks'] == legacy.TRACKS and r['sameOriginal'] and r['sameWorking'] and
                      r['dirty'] and r['undo'] and not any(r[k] for k in ('selected', 'redo', 'pending')) and
                      not r['innerCalls'] and not r['outerCalls'] and r['innerResult'] is None and r['outerResult'] is None
                      for r in rows), '离屏身份、板图或无业务读取状态不符')
    main, control, thread = (rows[0][k] for k in ('main', 'control', 'thread'))
    panels = {r['other'] for r in rows} - {'0'}
    need(main != control and all(int(h) > 0 for h in (main, control)) and len(panels) <= 1 and
         not {main, control} & panels and all((r['main'], r['control'], r['thread']) == (main, control, thread) and
         r['mainCurrent'] in {'0', main} and r['controlCurrent'] in {'0', control} and r['firstOther'] == '0' and
         (r['other'] == '0' if r['phase'] == 'control' else True) for r in rows) and
         all(a['qpc'] <= b['qpc'] for a, b in zip(rows, rows[1:])), '窗口换代、出现首框、线程变化或时钟回退')
    start = one('prepared', 'control')
    control_ready = events('ready', 'control')
    exit_ready = events('ready', 'exit')
    need(all(r['ready'] and r['valid'] and r['state'] == 'verified' and r['focus'] == 'finish' and
             r['front'] == r['local'] == 'control' and r['mainVisible'] and r['controlVisible'] and
             not r['modal'] and not (r['finishPressed'] or r['finishReleased'] or r['finishClicked']) for r in control_ready),
         '控制窗就绪时未保持自然焦点、前景或空闲状态')
    need(all(r['ready'] and r['valid'] and r['drained'] and r['mainVisible'] and r['controlVisible'] and r['modal'] and
             r['focus'] == r['default'] == r['escape'] == 'cancel' and r['cancelDefault'] and r['front'] == r['local'] == 'other' and
             r['finishPressed'] == r['finishReleased'] == r['finishClicked'] == 1 for r in exit_ready), '退场框未默认取消')

    if case != 'normal':
        fail = one('failed')
        reasons = ERRORS[case] if isinstance(ERRORS[case], tuple) else (ERRORS[case],)
        need(not fail['ready'] and not fail['valid'] and any(reason in fail['error'] for reason in reasons) and
             not events('end') and not events('control-close-start') and not events('clicked'),
             f'反例未拒绝、不安全放弃或重试：{fail["error"]}')
        if case in {'early-box-close', 'cancel-exit', 'exit-timeout'}:
            need(len(events('close-start')) == 1 and bool(exit_ready) and fail['phase'] == 'exit', '反例未在唯一退场框拒绝')
        else:
            need(not events('close-start') and not panels and fail['phase'] == 'control', '控制窗反例提前关闭主窗')
        if case == 'duplicate-finish':
            need(len(events('stop')) == 1 and len(events('finish-pressed')) == 2, '未观测到重复按下后拒绝')
        if case == 'early-finish':
            need(not control_ready and not events('stop'), '提前点击不应就绪或授权')
        if case == 'early-control-hide':
            need(not fail['controlVisible'] and not events('stop'), '控制窗没有提前隐藏或仍被授权')
        if case.endswith('timeout'):
            opened = start if case == 'control-timeout' else one('close-start')
            spent = fail['ms'] - opened['ms']
            need(54_900 <= spent <= 56_500 and not events('pressed') and len(control_ready if case == 'control-timeout' else exit_ready) > 100,
                 f'没有持续验证到真实 55 秒，实见 {spent}ms，或发生自动点击')
            result['wait_ms'] = spent
        return

    need(control_ready and exit_ready and panels, '缺少控制窗与退场框就绪记录')
    p, r, c = [one(e, 'control') for e in ('finish-pressed', 'finish-released', 'finish-clicked')]
    need([(a['finishPressed'], a['finishReleased'], a['finishClicked']) for a in (p, r, c)] == [(1, 0, 0), (1, 1, 0), (1, 1, 1)] and
         all(a['state'] == 'verified' and a['focus'] == 'finish' and a['front'] == a['local'] == 'control' for a in (p, r, c)),
         '正常收尾信号的顺序、计数或焦点不符')
    user_stop, close_start = one('stop', 'control'), one('close-start', 'exit')
    close_result, control_close = one('close-result', 'exit'), one('control-close-result', 'exit')
    pressed, released, finished, clicked, destroyed = [one(e, 'exit') for e in ('pressed', 'released', 'finished', 'clicked', 'destroyed')]
    observed = events('verified', 'closed')
    end = one('end', 'end')
    expected = [start, control_ready[0], p, r, c, user_stop, close_start, one('shown', 'exit'), exit_ready[0],
                pressed, released, finished, clicked, destroyed, close_result, one('control-close-start', 'exit'),
                control_close, observed[0], end]
    need([rows.index(a) for a in expected] == sorted({rows.index(a) for a in expected}) and
         user_stop['state'] == 'verified' and user_stop['reason'] == 'user-stop' and not user_stop['ready'] and user_stop['closeCalls'] == 0 and
         close_start['closeCalls'] == 1 and close_start['drained'] and not close_start['pending'] and
         finished['choice'] == 'discard' and destroyed['gone'] and destroyed['destroyed'] == 1 and
         close_result['closeResult'] and not close_result['mainVisible'] and close_result['controlVisible'] and
         not control_close['controlVisible'] and control_close['controlGone'] and
         all(not a['mainVisible'] and not a['controlVisible'] and a['gone'] and a['ready'] for a in observed + [end]) and
         end['ms'] - observed[0]['ms'] >= 4100 and end is rows[-1] and end['closeCalls'] == end['lifetime'] == 1 and
         all(a['valid'] for a in rows), '正常收尾顺序、排空、释放或隐藏观察不符')


def execute(case, root, board, env):
    if case in LEGACY:
        legacy.EXE = EXE
        name = {'legacy-discard': 'legacy', 'legacy-sample': 'legacy-sample', 'legacy-continuation': 'normal'}[case]
        legacy_root = root / case
        legacy_root.mkdir()
        report = legacy.run(name, legacy_root, board, env)
        return dict(report, case=case, sample=str(legacy_root / name / 'qt.jsonl'))
    slot = root / case
    slot.mkdir()
    legacy.exclusive(slot / 'A.PCB', board)
    child_env = env.copy()
    if case != 'normal' and case != 'reject-external-finish':
        child_env['EX030_FINISH_SELFTEST_CASE'] = case
    argv = [str(EXE), BLOCKED.get(case, '--self-test-finish')]
    result = dict(case=case, argv=argv, passed=False, sample=str(slot / 'qt.jsonl'))
    try:
        with (slot / 'stdout.log').open('xb') as out, (slot / 'stderr.log').open('xb') as err:
            process = subprocess.Popen(argv, cwd=slot, env=child_env, stdin=subprocess.DEVNULL, stdout=out, stderr=err,
                                       creationflags=subprocess.CREATE_NO_WINDOW)
            result['pid'] = process.pid
            try:
                result['exit'] = process.wait(65 if case.endswith('timeout') else 20)
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait(5)
        rows = legacy.read_rows(slot, final=True)
        result['rows'] = len(rows)
        result['errors'] = sorted({row['error'] for row in rows if row['error']})
        result['milestones'] = list(dict.fromkeys((row['phase'], row['event']) for row in rows))
        need((slot / 'A.PCB').read_bytes() == board and not any(slot.glob('*continu*.json')), '改写合成 A 或生成了续行材料')
        verify(case, result, rows)
        result['passed'] = True
    except Exception as exc:
        result['failure'] = str(exc)
    legacy.exclusive(slot / 'result.json', (json.dumps(result, ensure_ascii=False, indent=2) + '\n').encode())
    print(f'{case}：{"通过" if result["passed"] else "失败"}（{result.get("exit")}）', flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', required=True, help='独立证据槽名；现有槽不覆盖')
    parser.add_argument('--case', action='append', choices=CASES, help='限制用例；默认执行全部')
    args = parser.parse_args()
    need(sys.platform == 'win32' and re.fullmatch(r'[a-z0-9-]{1,30}', args.run), '规避非 Windows 或不合法证据槽')
    board = (P2 / 'chain-probe/full/A.PCB').read_bytes()
    need(len(board) == 207 and sha256(board).hexdigest() == legacy.BOARD_SHA, '既有合成 A 摘要不符')
    plugin = QT / 'plugins/platforms/qoffscreen.dll'
    need(EXE.is_file() and plugin.is_file(), '缺少独立收尾探针或离屏 Qt 插件')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('QT_', 'EX030_'))}
    env.update(QT_QPA_PLATFORM='offscreen', QT_PLUGIN_PATH=str(QT / 'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(plugin.parent), PATH=str(QT / 'bin') + os.pathsep + env['PATH'])
    root = P2 / 'finish-probe' / args.run
    root.mkdir(parents=True)
    report = dict(exe=str(EXE), exe_sha256=sha256(EXE.read_bytes()).hexdigest(), fixture_sha256=legacy.BOARD_SHA,
                  plugin_sha256=sha256(plugin.read_bytes()).hexdigest(),
                  source_sha256={name: sha256((Path(__file__).parent / name).read_bytes()).hexdigest() for name in
                                 ('DiscardProbe.cpp', 'FinishControl.h', 'build-keys.ps1', 'verify_finish.py')},
                  session={k: os.getenv(k) for k in ('PI_SESSION_ID', 'PI_PROVIDER', 'PI_MODEL', 'PI_REASONING_LEVEL')})
    with ThreadPoolExecutor(max_workers=5) as pool:
        futures = [pool.submit(execute, case, root, board, env) for case in dict.fromkeys(args.case or CASES)]
        report['results'] = [f.result() for f in futures]
    report['passed'] = all(r['passed'] for r in report['results'])
    legacy.exclusive(root / 'result.json', (json.dumps(report, ensure_ascii=False, indent=2) + '\n').encode())
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
