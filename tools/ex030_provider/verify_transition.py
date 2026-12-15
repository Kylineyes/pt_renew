"""校验 P2 自然转场：只启动 Qt offscreen，允许如实验证未自然转场的失败。"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import traceback

sys.dont_write_bytecode = True
import verify_continuation as legacy
import verify_finish as finish

EXE = legacy.ROOT / 'build/ex030-p2-transition/discard.exe'
EVIDENCE = legacy.P2 / 'transition/probe'
LEGACY = ('legacy-discard', 'legacy-sample', 'legacy-continuation', 'legacy-finish')
BLOCKED = {'reject-wrong-entry': ('--external-transition', {}),
           'reject-legacy-hook': ('--self-test-transition', {'EX030_DISCARD_SELFTEST_CASE': 'no-button-focus'}),
           'reject-finish-hook': ('--self-test-transition', {'EX030_FINISH_SELFTEST_CASE': 'early-finish'})}
CASES = ('natural', 'wrong-scenario', *BLOCKED, *LEGACY)
SIGNALS = ('pressed', 'released', 'clicked', 'finished', 'destroyed')
PHASES = ('business', 'retained', 'control', 'exit', 'closed', 'end')
need = legacy.need


def verify(case, result, rows, late=False):
    def events(event, phase=None):
        return [r for r in rows if r['event'] == event and (phase is None or r['phase'] == phase)]

    def one(event, phase=None):
        found = events(event, phase)
        need(len(found) == 1, f'{phase}/{event} 次数不为 1，实见 {len(found)}')
        return found[0]

    def ordered(*sequence):
        indices = [rows.index(r) for r in sequence]
        need(indices == sorted(set(indices)), '缺事件或事件次序不符')

    def focus(r):
        return {key: r[key] for key in ('front', 'local', 'focus')}

    def default_cancel(r):
        return (r['valid'] and r['modal'] and r['cancelDefault'] and r['front'] == r['local'] == 'other' and
                r['focus'] == r['default'] == r['escape'] == 'cancel')

    def discarded(phase, lifetime):
        p, r, f, c, d = (one(event, phase) for event in ('pressed', 'released', 'finished', 'clicked', 'destroyed'))
        ready = events('ready', phase)
        need(ready and all(a['ready'] and default_cancel(a) for a in ready), f'{phase} 缺原框默认取消就绪')
        ordered(one('shown', phase), ready[0], p, r, f, c, d)
        need([tuple(a[key] for key in SIGNALS) for a in (p, r, f, c, d)] ==
             [(1, 0, 0, 0, 0), (1, 1, 0, 0, 0), (1, 1, 0, 1, 0), (1, 1, 1, 1, 0), (1, 1, 1, 1, 1)] and
             p['down'] and not r['down'] and f['choice'] == 'discard' and d['gone'] and
             all(a['lifetime'] == lifetime and not a['buttonFocus'] and a['other'] == d['other'] for a in (p, r, f, c, d)),
             f'{phase} 信号计数、原框身份或放弃结果不符')
        return ready[0], d

    if case in BLOCKED:
        need(result['exit'] == 2 and not rows, '错误入口未在初始化 Qt 前拒绝')
        return
    expected_mode = 'external-late' if late else 'external-transition'
    need(rows and all(r['mode'] == expected_mode and r['platform'] == 'offscreen' and r['selfTest'] and
                      r['pid'] == result['pid'] and r.keys() == rows[0].keys() and r['phase'] in PHASES and
                      r['ms'] == r['qpc'] // 10000 and r['qpc'] > 0 and
                      r['revision'] == 3 and r['tracks'] == legacy.TRACKS and r['sameOriginal'] and r['sameWorking'] and
                      r['dirty'] and r['undo'] and not any(r[k] for k in ('selected', 'redo', 'pending')) for r in rows),
         '离屏身份、板图或 Qt 行字段不符')
    if late:
        main_show, prepared, background, outer = (one(e, 'business') for e in
            ('main-shown', 'prepared', 'main-only', 'outer-read-start'))
        main, control, thread = (background[k] for k in ('main', 'control', 'thread'))
        ordered(main_show, prepared, background, outer, one('shown', 'business'))
        need(main_show is rows[0] and int(main) > 0 and all(r['main'] == main and r['thread'] == thread for r in rows)
             and all(focus(r) == dict(front='main',local='main',focus='canvas') for r in (background,outer))
             and all(r['control'] == r['controlCurrent'] == '0' and not r['controlShows'] and not r['controlVisible']
                     for r in rows if r['phase'] == 'business'), '首次显示前控制窗、主窗或线程不符')
        need(all(a['qpc'] <= b['qpc'] and PHASES.index(a['phase']) <= PHASES.index(b['phase'])
                 for a,b in zip(rows,rows[1:])), '阶段或时钟倒退')
    else:
        first_show, main_show, prepared, background, outer = (one(e, 'business') for e in
            ('control-shown', 'main-shown', 'prepared', 'background', 'outer-read-start'))
        main, control, thread = (background[k] for k in ('main', 'control', 'thread'))
        need(main != control and all(int(h) > 0 for h in (main, control)) and
             first_show['main'] == '0' and not first_show['mainVisible'] and
             all(r['main'] == main for r in rows[1:]) and all((r['control'], r['thread']) == (control, thread) and
             r['mainCurrent'] in {'0', main} and r['controlCurrent'] in {'0', control} for r in rows) and
             all(r['controlVisible'] and not r['controlGone'] for r in rows
                 if r['phase'] in ('business', 'retained', 'control')), '两窗初次显示、保持、句柄或线程不符')
        need(all(a['qpc'] <= b['qpc'] and PHASES.index(a['phase']) <= PHASES.index(b['phase'])
                 for a, b in zip(rows, rows[1:])), 'QPC 或阶段倒退')
        ordered(first_show, main_show, prepared, background, outer, one('shown', 'business'))
        need(first_show is rows[0] and main_show['mainVisible'] and
             all(a['valid'] and a['mainVisible'] and not a['modal'] and a['other'] == '0' and
                 focus(a) == dict(front='main', local='main', focus='canvas') for a in (background, outer)) and
             not background['outerCalls'] and outer['outerCalls'] == 1, '未从自然前景主窗及后台控制窗启动唯一同步重读')
    result['background'] = focus(background)
    waiting = events('await-continuation', 'business')
    first = one('shown', 'business')['other']
    need(waiting and int(first) > 0 and first not in {main, control} and
         all(default_cancel(a) and not a['ready'] and a['other'] == first for a in waiting), '续行不是原框默认取消态')
    for a in waiting:
        legacy.verify_wait(a)
    need(all(r['firstOther'] == first for r in rows[rows.index(one('shown', 'business')):]), '业务原框句柄丢失或换代')

    if case == 'wrong-scenario':
        fail = one('failed', 'business')
        need(result['exit'] == 10 and '令牌字节不符' in fail['error'] and not fail['valid'] and not fail['ready'] and
             all(r['phase'] == 'business' and r['secondOther'] == '0' and not r['innerCalls'] and not r['closeCalls'] and
                 not r['ready'] and not any(r[k] for k in ('pressed', 'released', 'clicked', 'finishPressed')) for r in rows) and
             not events('continuation-consumed'), '错场景不能消费、放弃或收尾')
        return

    consumed, inner_start, inner = (one(e, 'business') for e in
                                    ('continuation-consumed', 'inner-read-start', 'inner-read-result'))
    outer_result = one('outer-read-result', 'business')
    business_ready, business_done = discarded('business', 1)
    ordered(waiting[0], waiting[-1], consumed, inner_start, inner, business_ready, business_done, outer_result)
    need(default_cancel(consumed) and default_cancel(inner) and inner['innerResult'] is False and inner['innerCalls'] == 1 and
         consumed['ms'] - one('shown', 'business')['ms'] < 120_000 and inner['other'] == first and
         outer_result['outerResult'] is False and outer_result['gone'] and outer_result['other'] == first, '同框一次续行或重读保留不符')
    retained = [r for r in rows if r['phase'] == 'retained']
    need(retained and all(r['gone'] and r['lifetime'] == 1 and r['other'] == first and r['secondOther'] == '0' and
                          r['innerCalls'] == r['outerCalls'] == 1 and r['innerResult'] is False and r['outerResult'] is False and
                          r['choice'] == 'discard' and not r['modal'] and not r['closeCalls'] and
                          not r['finishPressed'] and [r[k] for k in SIGNALS] == [1] * 5 for r in retained),
         '转场观察未保持业务原框计数与工作副本')
    result['retained_observations'] = [dict(ms=r['ms'] - business_done['ms'], event=r['event'], **focus(r)) for r in retained]
    if late:
        checked, shown = one('business-verified'), one('control-shown')
        control = shown['control']
        ordered(outer_result, checked, shown, one('verified','retained'))
        need(result['exit'] == 0 and retained[:2] == [checked,shown] and int(control) > 0 and
             control not in {main,first} and checked['control'] == checked['controlCurrent'] == '0' and
             not checked['controlVisible'] and not checked['controlShows'] and all(
                 a['control'] == control and a['controlShows'] == 1 and
                 (a['phase'] not in ('retained','control') or (a['controlVisible'] and a['controlCurrent'] == control))
                 for a in rows[rows.index(shown):]), '业务后验或唯一首次显示顺序不符')
    if result['exit'] == 10:
        failed = one('failed', 'retained')
        observed = events('sample', 'retained')
        elapsed = failed['ms'] - business_done['ms']
        need(observed and failed is rows[-1] and not failed['ready'] and not failed['valid'] and
             '1500 ms 内控制窗未自然取得前景' in failed['error'] and 1500 <= elapsed <= 1700 and
             all(r['ms'] - business_done['ms'] < 1500 and
                 focus(r) != dict(front='control', local='control', focus='finish') for r in observed) and
             not events('verified', 'retained') and not events('stop') and not events('close-start') and not events('end') and
             all(r['secondOther'] == '0' and not r['finishPressed'] and not r['closeCalls'] for r in rows),
             '未自然取得控制窗时没有在 1500 ms 界限停住，或仍试图操作/补发')
        result['observation'] = '未自然转到控制窗；拒绝后续动作'
        return

    need(result['exit'] == 0 and all(r['valid'] for r in rows), '自然转场的退出码或记录无效')
    verified = one('verified', 'retained')
    control_ready = events('ready', 'control')
    need(verified['ms'] - business_done['ms'] < 1500 and control_ready and
         focus(verified) == dict(front='control', local='control', focus='finish'), '未在期限内自然移交控制窗')
    control_rows = [r for r in rows if r['phase'] == 'control']
    need(all(r['other'] == r['secondOther'] == '0' and not r['lifetime'] and not r['gone'] and not r['modal'] and
             not any(r[k] for k in SIGNALS) and r['state'] == 'verified' and
             focus(r) == dict(front='control', local='control', focus='finish') for r in control_rows),
         '控制窗阶段未清空当前框字段、丢失自然焦点或提前建第二框')
    p, r, c, stop = (one(e, 'control') for e in ('finish-pressed', 'finish-released', 'finish-clicked', 'stop'))
    need([(a['finishPressed'], a['finishReleased'], a['finishClicked']) for a in (p, r, c)] ==
         [(1, 0, 0), (1, 1, 0), (1, 1, 1)] and stop['reason'] == 'user-stop' and not stop['closeCalls'],
         '正常收尾未按唯一外部按钮次序授权')
    start, close, close_control, control_result = (one(e, 'exit') for e in
        ('close-start', 'close-result', 'control-close-start', 'control-close-result'))
    exit_ready, exit_done = discarded('exit', 2)
    observed = events('verified', 'closed')
    end = one('end', 'end')
    need(observed, '缺少关闭观察')
    ordered(outer_result, verified, control_ready[0], p, r, c, stop, start, exit_ready, exit_done,
            close, close_control, control_result, observed[0], end)
    second = exit_done['other']
    need(second not in {'0', main, control, first} and start['closeCalls'] == 1 and start['drained'] and
         all(a['secondOther'] == a['other'] == second and a['lifetime'] == 2
             for a in rows[rows.index(exit_ready):]) and
         close['closeResult'] is True and not close['mainVisible'] and close['controlVisible'] and
         not control_result['controlVisible'] and all(a['gone'] and a['ready'] and not a['mainVisible'] and
             not a['controlVisible'] for a in observed + [end]) and
         end is rows[-1] and end['ms'] - observed[0]['ms'] >= 4100 and end['closeCalls'] == 1,
         '退场原框、关闭顺序、排空或观察无效')
    result['observation'] = '离屏 Qt 自然转到控制窗；不代表 Windows 实机'


def run(case, root, board, env, late=False):
    if case in LEGACY:
        if case == 'legacy-finish':
            slot = root / case
            slot.mkdir()
            return dict(finish.execute('normal', slot, board, env), case=case)
        return finish.execute(case, root, board, env)
    slot = root / case
    slot.mkdir()
    legacy.exclusive(slot / 'A.PCB', board)
    mode, extra = BLOCKED.get(case, ('--self-test-transition', {}))
    if late:
        mode = mode.replace('-transition','-late') if case != 'reject-old-entry' else '--self-test-transition'
    argv = [str(EXE), mode]
    result = dict(case=case, argv=argv, passed=False, publications=[], sample=str(slot / 'qt.jsonl'))
    try:
        with (slot / 'stdout.log').open('xb') as out, (slot / 'stderr.log').open('xb') as err:
            process = subprocess.Popen(argv, cwd=slot, env=env | extra, stdin=subprocess.DEVNULL,
                                       stdout=out, stderr=err, creationflags=subprocess.CREATE_NO_WINDOW)
            result['pid'] = process.pid
            try:
                if case not in BLOCKED:
                    result['birth'] = legacy.filetime(process)
                    legacy.verify_wait(legacy.wait_event(process, slot, 'await-continuation'))
                    token = (slot / legacy.EXPECTED).read_bytes()
                    fields = json.loads(token)
                    need(set(fields) == {'nonce', 'pid', 'birth', 'scenario'} and type(fields['pid']) is int and
                         fields['pid'] == process.pid and fields['birth'] == result['birth'] and
                         fields['scenario'] == ('p2-late' if late else 'p2-transition') and re.fullmatch('[a-f0-9]{32}', fields['nonce']),
                         '四键协议或 Win32 进程身份不符')
                    result['expected'] = fields
                    time.sleep(0.13)
                    before = legacy.read_rows(slot)
                    need(sum(r['event'] == 'await-continuation' for r in before) >= 3 and
                         not any(r['innerCalls'] or r['ready'] for r in before), '未消费已运行或未持续等待')
                    issued = legacy.compact(fields | {'scenario': 'p2-transition' if late else 'p2-continuation'}) if case == 'wrong-scenario' else token
                    result['publications'].append(legacy.publish(slot, case, issued))
                result['exit'] = process.wait(20)
            finally:
                if process.poll() is None:
                    result['terminated_after_test_failure'] = True
                    process.kill()
                    process.wait(5)
                result['exit'] = process.returncode
        rows = legacy.read_rows(slot, final=True)
        result['rows'] = len(rows)
        result['errors'] = sorted({r['error'] for r in rows if r['error']})
        result['milestones'] = list(dict.fromkeys((r['phase'], r['event']) for r in rows))
        need((slot / 'A.PCB').read_bytes() == board, '合成 A 副本发生改写')
        artifacts = {name: (slot / name).read_bytes() for name in (legacy.EXPECTED, legacy.CONTINUE, legacy.CONSUMED)
                     if (slot / name).exists()}
        result['artifact_sha256'] = {name: sha256(data).hexdigest() for name, data in artifacts.items()}
        wanted = {} if case in BLOCKED else {legacy.EXPECTED: token,
            (legacy.CONTINUE if case == 'wrong-scenario' else legacy.CONSUMED): issued}
        need(artifacts == wanted, '续行文件缺失、被替换或不符合原样一次性移交')
        verify(case, result, rows, late)
        result['passed'] = True
    except Exception:
        result['failure'] = traceback.format_exc()
    legacy.exclusive(slot / 'result.json', (json.dumps(result, ensure_ascii=False, indent=2) + '\n').encode())
    print(f'{case}：{"通过" if result["passed"] else "失败"}（{result.get("exit")}）', flush=True)
    return result


def main():
    global EXE, EVIDENCE
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', required=True, help='独立证据槽名；现有槽不覆盖')
    parser.add_argument('--case', action='append', choices=CASES, help='限制用例；默认执行全部')
    parser.add_argument('--late', action='store_true', help='独立延后显示映像，必须完成自然收尾')
    args = parser.parse_args()
    cases = CASES
    if args.late:
        need(not args.case, '延后显示必须全组验证')
        EXE = legacy.ROOT / 'build/ex030-p2-late-control/discard.exe'
        EVIDENCE = legacy.P2 / 'transition/late-probe'
        BLOCKED['reject-old-entry'] = ('--self-test-transition', {})
        cases = ('natural','wrong-scenario',*BLOCKED)
    need(sys.platform == 'win32' and re.fullmatch(r'[a-z0-9-]{1,30}', args.run), '规避非 Windows 或不合法证据槽')
    board = (legacy.P2 / 'chain-probe/full/A.PCB').read_bytes()
    need(len(board) == 207 and sha256(board).hexdigest() == legacy.BOARD_SHA, '既有合成 A 摘要不符')
    plugin = legacy.QT / 'plugins/platforms/qoffscreen.dll'
    need(EXE.is_file() and plugin.is_file(), '缺少独立转场探针或离屏 Qt 插件')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('QT_', 'EX030_'))}
    env.update(QT_QPA_PLATFORM='offscreen', QT_PLUGIN_PATH=str(legacy.QT / 'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(plugin.parent), PATH=str(legacy.QT / 'bin') + os.pathsep + env['PATH'])
    root = EVIDENCE / args.run
    root.mkdir(parents=True)
    report = dict(exe=str(EXE), exe_sha256=sha256(EXE.read_bytes()).hexdigest(), fixture_sha256=legacy.BOARD_SHA,
                  plugin_sha256=sha256(plugin.read_bytes()).hexdigest(),
                  source_sha256={name: sha256((Path(__file__).parent / name).read_bytes()).hexdigest() for name in
                                 ('DiscardProbe.cpp', 'FinishControl.h', 'CommitFixture.h', 'build-keys.ps1', 'verify_transition.py')},
                  session={k: os.getenv(k) for k in ('PI_SESSION_ID', 'PI_PROVIDER', 'PI_MODEL', 'PI_REASONING_LEVEL', 'PI_SESSION_FILE')})
    legacy.EXE = finish.EXE = EXE
    with ThreadPoolExecutor(max_workers=5) as pool:
        futures = [pool.submit(run, case, root, board, env, args.late) for case in dict.fromkeys(args.case or cases)]
        report['results'] = [f.result() for f in futures]
    seen = [r['expected']['nonce'] for r in report['results'] if 'expected' in r]
    report['passed'] = all(r['passed'] for r in report['results']) and len(seen) == len(set(seen))
    legacy.exclusive(root / 'result.json', (json.dumps(report, ensure_ascii=False, indent=2) + '\n').encode())
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
