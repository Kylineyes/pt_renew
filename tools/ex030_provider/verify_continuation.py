"""验证独立 A 板续行探针：只启动 Qt offscreen，不接触桌面或生产版入口。"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
from ctypes import wintypes
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import traceback


ROOT = Path(__file__).resolve().parents[2]
P2 = ROOT / '.local-analysis/acceptance-wave/ex030-orca/pve/p2'
EXE = ROOT / 'build/ex030-p2-continuation/discard.exe'
QT = Path.home() / 'scoop/apps/qt6-msvc/6.12.0'
BOARD_SHA = '92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd'
TRACKS = [[100, 100, 400, 500, 10, 1, -1, 2, -1, -1, 2],
          [620, 115, 920, 115, 12, 6, 42, 4, -1, -1, 4],
          [0, 0, 100, 0, 10, 1, -1, 13, 0, -1, 13]]
EXPECTED, CONTINUE, CONSUMED = 'expected-continuation.json', 'continue.json', 'continuation-consumed.json'
PRESET = {'preset-expected': EXPECTED, 'preset-continue': CONTINUE, 'preset-consumed': CONSUMED}
WRONG = {'wrong-nonce': 'nonce', 'wrong-pid': 'pid', 'wrong-birth': 'birth', 'wrong-scenario': 'scenario'}
BLOCKED = {'reject-external-continuation': '--external-continuation',
           'reject-external-discard': '--external-discard', 'reject-sample': '--sample-discard'}
SUCCESS = {'normal', 'legacy', 'legacy-sample'}


def need(ok, message):
    if not ok:
        raise AssertionError(message)


def exclusive(path, data):
    with path.open('xb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())


def publish(slot, label, data):
    # Windows 的 os.rename 不覆盖目标；先封好完整字节再向 Qt 原子发布。
    staging = slot / (label + '.bytes')
    exclusive(staging, data)
    os.rename(staging, slot / CONTINUE)
    return dict(label=label, qpc_ns=time.perf_counter_ns(), sha256=sha256(data).hexdigest())


def compact(fields):
    return json.dumps(fields, ensure_ascii=True, separators=(',', ':'), sort_keys=True).encode('ascii')


def filetime(process):
    get_times = ctypes.WinDLL('kernel32', use_last_error=True).GetProcessTimes
    get_times.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4
    get_times.restype = wintypes.BOOL
    times = [wintypes.FILETIME() for _ in range(4)]
    if not get_times(int(process._handle), *(ctypes.byref(t) for t in times)):
        raise ctypes.WinError(ctypes.get_last_error())
    return str((times[0].dwHighDateTime << 32) | times[0].dwLowDateTime)


def read_rows(slot, final=False):
    log = slot / 'qt.jsonl'
    data = log.read_bytes() if log.is_file() else b''
    lines = data.split(b'\n')
    if final:
        need(lines[-1] == b'', 'Qt 日志缺结束换行')
    return [json.loads(line) for line in lines[:-1]]


def wait_event(process, slot, event):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        for row in read_rows(slot):
            if row['event'] == event:
                return row
        if process.poll() is not None:
            break
        time.sleep(0.01)
    raise AssertionError(f'未收到 Qt 事件 {event}')


def verify_wait(row):
    need(row['phase'] == 'business' and row['valid'] and not row['ready'] and row['modal'] and
         row['lifetime'] == 1 and int(row['other']) > 0 and row['firstOther'] == row['other'] and
         row['focus'] == row['default'] == row['escape'] == 'cancel' and row['cancelDefault'] and
         row['innerCalls'] == row['pressed'] == row['released'] == row['clicked'] == 0 and not row['gone'] and
         not row['down'] and row['innerResult'] is None, '首框等待事件不是原默认取消态')


def verify(case, result, rows):
    def events(event):
        return [r for r in rows if r['event'] == event]

    def one(event):
        matches = events(event)
        need(len(matches) == 1, f'{event} 事件次数不为 1')
        return matches[0]

    code = 2 if case in BLOCKED else 0 if case in SUCCESS else 10
    need(result['exit'] == code, f'退出码预期 {code}、实见 {result["exit"]}；{result["errors"]}')
    if case in BLOCKED:
        need(not rows, '拒绝错误平台时不应初始化应用或写 Qt 日志')
        return
    need(rows and all(r['mode'] == 'external-discard' and r['platform'] == 'offscreen' and r['selfTest'] and
                      r['pid'] == result['pid'] and r['ms'] == r['qpc'] // 10000 and r['qpc'] > 0 and
                      r['sameOriginal'] and r['sameWorking'] and r['revision'] == 3 and r['tracks'] == TRACKS and
                      r['dirty'] and r['undo'] and not any(r[k] for k in ('redo', 'pending', 'selected')) and
                      r.keys() == rows[0].keys() for r in rows), '离屏身份、事件字段或工作副本变化')
    need(len({(r['thread'], r['main']) for r in rows}) == 1 and
         all(a['qpc'] <= b['qpc'] for a, b in zip(rows, rows[1:])), '线程、主窗或 QPC 不一致')
    wait = events('await-continuation')
    if case in PRESET or case.startswith('legacy'):
        need(not wait and not events('continuation-consumed'), '预置或旧入口不应启动续行协议')
    else:
        need(wait and len({r['other'] for r in wait}) == 1, '续行等待缺失或换框')
        for row in wait:
            verify_wait(row)
    used = case in {'normal', 'replay'}
    ran_inner = used or case.startswith('legacy')
    need(len(events('continuation-consumed')) == int(used) and max(r['innerCalls'] for r in rows) == int(ran_inner) and
         len(events('inner-read-start')) == len(events('inner-read-result')) == int(ran_inner) and
         max(r['outerCalls'] for r in rows) == (0 if case in PRESET else 1), '重入或外层调用次数不符')
    if ran_inner:
        inner = one('inner-read-result')
        need(inner['innerResult'] is False, '产品重入没有返回 false')
    if used:
        used_row = one('continuation-consumed')
        verify_wait(used_row)
        need(wait[0]['qpc'] <= wait[-1]['qpc'] < used_row['qpc'] < one('inner-read-start')['qpc'] <= inner['qpc'] and
             used_row['other'] == inner['other'] == wait[0]['other'] and inner['modal'] and inner['focus'] == 'cancel' and
             used_row['ms'] - wait[0]['ms'] < 120000, '等待、消费与同框同步重入次序错误')
    if case not in SUCCESS:
        failed = one('failed')
        need(not failed['valid'] and not failed['ready'] and not events('end') and not events('close-start'), '失败未按原流程取消')
        reasons = {'wrong-bytes': '字节不符', 'hardlink-token': '字节不符', 'stale-replay': '字节不符',
                   'expected-rewrite': '预期续行文件已被替换或改写',
                   'receipt-preset': '续行回执已被预置', 'replay': '重放', 'timeout': '首框续行期限已到',
                   'focus-loss': '取消按钮失去焦点'}
        reason = '预置' if case in PRESET else '字节不符' if case in WRONG else reasons[case]
        need(reason in failed['error'], f'错误原因不符：{failed["error"]}')
        if case == 'replay':
            need(failed['phase'] == 'retained' and one('finished')['choice'] == 'discard' and one('destroyed')['gone'],
                 '重放应在首框已正常放弃、第二框尚未开启时被拒绝')
        elif wait:
            need(one('finished')['choice'] in ('none', 'cancel') and one('destroyed')['gone'], '失败没有正常拒绝并销毁原框')
        if not ran_inner:
            need(not any(r['ready'] or r['pressed'] for r in rows), '拒绝例提前就绪或尝试放弃')
        if case == 'timeout':
            elapsed = failed['ms'] - one('shown')['ms']
            need(119900 <= elapsed <= 121000 and len(wait) >= 100, '未实测满 120 秒的连续等待')
            result['timeout_ms'] = elapsed
        return
    end = one('end')
    need(all(r['valid'] and not r['error'] for r in rows) and end is rows[-1] and end['ready'] and end['gone'] and
         end['innerResult'] is False and end['outerResult'] is False, '成功退出或保留 A 的结果不符')
    business = [r for r in events('ready') if r['phase'] == 'business']
    need(business and business[0]['qpc'] > inner['qpc'] and business[0]['other'] == inner['other'], '重入后未恢复原框就绪')
    if case == 'legacy-sample':
        need(one('sample-cancel')['ms'] - business[0]['ms'] >= 12000 and not end['closeCalls'] and
             one('finished')['choice'] == 'none' and not events('pressed'), '旧取样自动取消有回归')
        return
    exit_ready = [r for r in events('ready') if r['phase'] == 'exit']
    retained = [r for r in events('verified') if r['phase'] == 'retained']
    closed = [r for r in events('verified') if r['phase'] == 'closed']
    need(exit_ready and retained and closed and business[0]['other'] != exit_ready[0]['other'] and
         all(r['ready'] and r['modal'] and r['focus'] == r['default'] == r['escape'] == 'cancel' for r in business + exit_ready) and
         all(r['gone'] and r['focus'] == 'canvas' and r['mainVisible'] for r in retained) and
         all(r['gone'] and not r['mainVisible'] and r['closeResult'] is True for r in closed) and
         one('close-start')['ms'] - retained[0]['ms'] >= 2600 and end['ms'] - closed[0]['ms'] >= 4100 and
         end['closeCalls'] == 1, '双框就绪、自动关闭或退出观察期有回归')
    for phase in ('business', 'exit'):
        for e in ('pressed', 'released', 'clicked', 'finished', 'destroyed'):
            found = [r for r in events(e) if r['phase'] == phase]
            need(len(found) == 1 and (e != 'finished' or found[0]['choice'] == 'discard'), f'{phase}/{e} 不符')


def run(case, root, board, env, stale=None):
    slot = root / case
    slot.mkdir()
    exclusive(slot / 'A.PCB', board)
    env = env.copy()
    mode = BLOCKED.get(case, '--self-test' if case.startswith('legacy') else '--self-test-continuation')
    if case in PRESET:
        exclusive(slot / PRESET[case], b'\x00preset\n')
    if case == 'focus-loss':
        env['EX030_DISCARD_SELFTEST_CASE'] = 'continuation-focus-loss'
    if case == 'legacy-sample':
        env['EX030_DISCARD_SELFTEST_CASE'] = 'sample-auto-cancel'
    result = dict(case=case, argv=[str(EXE), mode], platform=env['QT_QPA_PLATFORM'], publications=[], passed=False)
    expected_bytes = None
    try:
        with (slot / 'stdout.log').open('xb') as out, (slot / 'stderr.log').open('xb') as err:
            process = subprocess.Popen(result['argv'], cwd=slot, env=env, stdin=subprocess.DEVNULL,
                                       stdout=out, stderr=err, creationflags=subprocess.CREATE_NO_WINDOW)
            result['pid'] = process.pid
            try:
                result['birth'] = filetime(process)
                if case not in PRESET and case not in BLOCKED and not case.startswith('legacy'):
                    row = wait_event(process, slot, 'await-continuation')
                    verify_wait(row)
                    expected_bytes = (slot / EXPECTED).read_bytes()
                    fields = json.loads(expected_bytes)
                    need(set(fields) == {'nonce', 'pid', 'birth', 'scenario'} and type(fields['pid']) is int and
                         fields['pid'] == process.pid and fields['birth'] == result['birth'] and
                         fields['scenario'] == 'p2-continuation' and re.fullmatch('[a-f0-9]{32}', fields['nonce']),
                         '四键协议或 Win32 进程身份不符')
                    result['expected'] = fields
                    result['await_first_qpc'] = row['qpc']
                    if case in {'normal', 'replay'}:
                        # 等待至少三次实际采样，证明没有自行运行 inner inspect。
                        time.sleep(0.15)
                        before = read_rows(slot)
                        need(sum(r['event'] == 'await-continuation' for r in before) >= 3 and
                             not any(r['innerCalls'] or r['ready'] for r in before), '未消费已运行或未持续等待')
                        result['publications'].append(publish(slot, 'valid', expected_bytes))
                        if case == 'replay':
                            # 在原业务框正常完成后的保留窗口重放，避开离屏首按钮执行的竞争。
                            retained = wait_event(process, slot, 'outer-read-result')
                            need(retained['valid'] and retained['gone'], '业务原框尚未完成')
                            result['publications'].append(publish(slot, 'replayed', expected_bytes))
                    elif case in WRONG:
                        key = WRONG[case]
                        fields[key] = dict(nonce=('0' if fields['nonce'][0] != '0' else '1') + fields['nonce'][1:],
                                           pid=process.pid + 1, birth=str(int(result['birth']) + 1), scenario='other')[key]
                        result['expected'] = json.loads(expected_bytes)
                        result['publications'].append(publish(slot, case, compact(fields)))
                    elif case == 'wrong-bytes':
                        result['publications'].append(publish(slot, case, expected_bytes + b'\n'))
                    elif case == 'hardlink-token':
                        staged = slot / 'linked-token.bytes'
                        exclusive(staged, expected_bytes)
                        os.link(staged, slot / CONTINUE)
                    elif case == 'stale-replay':
                        need(stale is not None and stale != expected_bytes, '缺少另一轮的真实旧令牌')
                        result['publications'].append(publish(slot, case, stale))
                    elif case == 'expected-rewrite':
                        staged = slot / 'different-expected.bytes'
                        exclusive(staged, expected_bytes + b'\n')
                        os.replace(staged, slot / EXPECTED)
                    elif case == 'receipt-preset':
                        exclusive(slot / CONSUMED, b'\x00receipt\n')
                        result['publications'].append(publish(slot, case, expected_bytes))
                result['exit'] = process.wait(130 if case == 'timeout' else 20)
            finally:
                if process.poll() is None:
                    result['terminated_after_test_failure'] = True
                    process.kill()
                    process.wait(5)
                result['exit'] = process.returncode
        rows = read_rows(slot, final=True)
        result['rows'] = len(rows)
        result['errors'] = sorted({r['error'] for r in rows if r['error']})
        result['events'] = [(r['qpc'], r['phase'], r['event']) for r in rows
                            if r['event'] not in {'await-continuation', 'ready', 'verified', 'sample'}]
        need((slot / 'A.PCB').read_bytes() == board, '合成 A 副本发生改写')
        artifacts = {name: (slot / name).read_bytes() for name in (EXPECTED, CONTINUE, CONSUMED) if (slot / name).exists()}
        result['artifact_sha256'] = {name: sha256(data).hexdigest() for name, data in artifacts.items()}
        if case in {'normal', 'replay'}:
            need(artifacts.get(EXPECTED) == artifacts.get(CONSUMED) == expected_bytes and
                 artifacts.get(CONTINUE) == (expected_bytes if case == 'replay' else None), '消费移交字节或重放结果不符')
        else:
            need(artifacts.get(CONSUMED) == (b'\x00preset\n' if case == 'preset-consumed' else
                                          b'\x00receipt\n' if case == 'receipt-preset' else None), '失败改写或生成了回执')
            if case in WRONG or case in {'wrong-bytes', 'hardlink-token', 'stale-replay'}:
                need(CONTINUE in artifacts, '拒绝错误令牌时不应移动或删除令牌')
            if case in BLOCKED or case.startswith('legacy'):
                need(not artifacts, '旧入口或错平台入口不应写协议文件')
        verify(case, result, rows)
        result['passed'] = True
    except Exception:
        result['failure'] = traceback.format_exc()
    exclusive(slot / 'result.json', (json.dumps(result, ensure_ascii=False, indent=2) + '\n').encode('utf-8'))
    print(f'{case}: {"通过" if result["passed"] else "失败"}（{result.get("exit")}）', flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', default='offscreen', help='续行证据根内的新槽名，不覆盖已有槽')
    args = parser.parse_args()
    need(sys.platform == 'win32' and re.fullmatch(r'[a-z0-9-]{1,30}', args.run), '规避非 Windows 或不合法证据槽')
    board = (P2 / 'chain-probe/full/A.PCB').read_bytes()
    need(len(board) == 207 and sha256(board).hexdigest() == BOARD_SHA, '既有合成 A 摘要不符')
    need(EXE.is_file() and (QT / 'plugins/platforms/qoffscreen.dll').is_file(), '缺少续行探针或离屏 Qt 插件')
    env = {k: v for k, v in os.environ.items() if not k.startswith('QT_') and k != 'EX030_DISCARD_SELFTEST_CASE'}
    env.update(QT_QPA_PLATFORM='offscreen', QT_PLUGIN_PATH=str(QT / 'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(QT / 'plugins/platforms'), PATH=str(QT / 'bin') + os.pathsep + env['PATH'])
    root = P2 / 'continuation-probe' / args.run
    root.mkdir()
    report = dict(argv=sys.argv, exe=str(EXE), exe_sha256=sha256(EXE.read_bytes()).hexdigest(), fixture_sha256=BOARD_SHA,
                  source_sha256={name: sha256((Path(__file__).parent / name).read_bytes()).hexdigest()
                                 for name in ('DiscardProbe.cpp', 'verify_continuation.py', 'build-keys.ps1')},
                  plugin_sha256=sha256((QT / 'plugins/platforms/qoffscreen.dll').read_bytes()).hexdigest(),
                  session={k: os.getenv(k) for k in ('PI_SESSION_ID', 'PI_PROVIDER', 'PI_MODEL', 'PI_REASONING_LEVEL')})
    with ThreadPoolExecutor(max_workers=5) as pool:
        cases = ('timeout', 'normal', *WRONG, 'wrong-bytes', 'hardlink-token', *PRESET, 'expected-rewrite', 'receipt-preset',
                 'focus-loss', 'replay', 'legacy', 'legacy-sample', *BLOCKED)
        futures = {case: pool.submit(run, case, root, board, env) for case in cases}
        normal = futures['normal'].result()
        stale = (root / 'normal' / EXPECTED).read_bytes() if normal['passed'] else None
        futures['stale-replay'] = pool.submit(run, 'stale-replay', root, board, env, stale)
        report['results'] = [f.result() for f in futures.values()]
    nonces = [r['expected']['nonce'] for r in report['results'] if 'expected' in r]
    report['passed'] = all(r['passed'] for r in report['results']) and len(set(nonces)) == len(nonces)
    exclusive(root / 'result.json', (json.dumps(report, ensure_ascii=False, indent=2) + '\n').encode('utf-8'))
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
