"""离线统计 H2 独立校准器的整窗快照耗时。只核采样记录，不验证业务或授权输入。"""
from __future__ import annotations

import argparse
import json
from pathlib import Path, PureWindowsPath

if __package__:
    from .audit_h2_tree import check_tree_coverage
else:
    from audit_h2_tree import check_tree_coverage


LIMIT_NS = 500_000_000


def require(ok, message):
    if not ok:
        raise ValueError(message)


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, '重复字段：' + key)
        result[key] = value
    return result


def read(path):
    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def intervals(wait, pair):
    """各段均相对第一次发请求计时，输出和进程等待可重叠，不相加。

    >>> w = dict(begin=1, cli_start=2, created=3, first=4, eof=7, eeof=6, waited=5, end=8)
    >>> p = dict(begin=1, orca=8, finish=500000001, elapsed=500000000, within=True)
    >>> intervals(w, p)
    (2, 3, 7, 500000000)
    >>> intervals(dict(w, first=9), p)
    Traceback (most recent call last):
    ...
    ValueError: 取样顺序或统一起点不符
    >>> intervals(w, dict(p, finish=500000002, elapsed=500000001))
    Traceback (most recent call last):
    ...
    ValueError: 耗时或时限标志不符
    """
    start, finish = pair['begin'], pair['finish']
    fields = ('begin', 'cli_start', 'created', 'first', 'eof', 'end')
    stamps = [wait[k] for k in fields]
    require(all(type(x) is int and x > 0 for x in [*stamps, wait['eeof'], wait['waited'],
                start, finish, pair['orca'], pair['elapsed']]), '采样时间不是正整数')
    require(stamps == sorted(stamps) and start == wait['begin'] and pair['orca'] == wait['end'] <= finish
            and all(wait['created'] <= wait[k] <= wait['end'] for k in ('eeof', 'waited')),
            '取样顺序或统一起点不符')
    elapsed = finish - start
    require(elapsed == pair['elapsed'] and pair['within'] is (elapsed <= LIMIT_NS), '耗时或时限标志不符')
    return wait['created'] - start, wait['first'] - start, wait['end'] - start, elapsed


def summarize(slot):
    identity = read(slot / 'target.json')['identity']
    pid = identity['pid']
    exit_info = read(slot / 'exit.json')
    require(type(pid) is int and pid > 0 and identity['original_handle'] is True
            and exit_info['pid'] == pid and type(exit_info['wait']) is int and exit_info['wait'] == 0,
            '目标身份或原等待无效')
    paths = list(slot.glob('*.pair.json'))
    require(paths and {p.name.removesuffix('.pair.json') for p in paths} ==
            {p.name.removesuffix('-tree.wait') for p in slot.glob('*-tree.wait')} ==
            {p.name.removesuffix('-tree.raw') for p in slot.glob('*-tree.raw')}, '配对记录与整窗回执集合不符')
    seen, rows = set(), []
    for path in paths:
        tag = path.name.removesuffix('.pair.json')
        pair = read(path)
        wait = read(slot / f'{tag}-tree.wait')
        raw = read(slot / f'{tag}-tree.raw')
        times = intervals(wait, pair)
        before, after = pair['before'], pair['after']
        hwnd = before['hwnd']
        require(type(hwnd) is int and hwnd > 0 and all(
            type(g['qt']['pid']) is int and g['qt']['pid'] == pid
            and type(g['hwnd']) is int and g['hwnd'] == hwnd for g in (before, after))
            and before['qt'] == after['qt'], '测量期间目标或阶段改变')
        argv = wait['argv']
        require(PureWindowsPath(argv[0]).name.lower() == 'orca.exe' and argv[1:] == [
            'computer', 'get-app-state', '--environment', 'local', '--app', f'pid:{pid}',
            '--window-id', str(hwnd), '--no-screenshot', '--json'], '不是指定窗口的完整只读请求')
        require(type(wait['wait']) is int and wait['wait'] == 0 and wait['timeout'] is False
                and not (slot / f'{tag}-tree.stderr').stat().st_size, '整窗命令失败或超时')
        result = raw['result']
        snap = result['snapshot']
        require(raw['ok'] is True and raw.get('error') is None and result.get('error') is None
                and 'action' not in result and result['screenshot'] is None
                and result['screenshotStatus'] == {'state': 'skipped', 'reason': 'no_screenshot_flag'}
                and 'treeDiff' not in snap and snap['coordinateSpace'] == 'window'
                and snap['app']['pid'] == pid and type(snap['window']['id']) is int and snap['window']['id'] == hwnd,
                '回执不是本次无图整窗快照')
        for key in (raw['id'], snap['id']):
            require(isinstance(key, str) and key.strip() and key not in seen, '空白或重复代次')
            seen.add(key)
        rows.append((pair['begin'], tag, check_tree_coverage(snap), times))
    rows.sort()
    last = exit_info['start']
    for begin, _, _, times in rows:
        require(last < begin and begin + times[-1] < exit_info['at'], '阶段重叠或超出目标存活期')
        last = begin + times[-1]
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('slot', type=Path, help='含 target.json、阶段配对与原始回执的校准目录')
    args = parser.parse_args()
    try:
        rows = summarize(args.slot)
    except (OSError, KeyError, IndexError, TypeError, ValueError) as exc:
        parser.error(f'无法核验校准数据：{exc}')
    print('阶段\t节点\t创建\t首字节\t命令完成\t核完（累计毫秒）\t超时位置')
    for _, tag, count, times in rows:
        reason = next((label for stamp, label in zip(times, ('创建', '首字节', '命令完成', '复核'))
                       if stamp > LIMIT_NS), '未超时')
        print(tag, count, *(f'{t / 1e6:.2f}' for t in times), reason, sep='\t')


if __name__ == '__main__':
    main()
