"""离线比对 EX-030 批量 UIA、逐项 UIA 与独立 Orca 样本。不能生成索引、投递或证明同时性。"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

if __package__:
    from .audit_h2_latency import read, require
    from .audit_h2_tree import check_tree_coverage
else:
    from audit_h2_latency import read, require
    from audit_h2_tree import check_tree_coverage


# 本批 .NET UIA 原始属性号，含 21 项模式可用性。缺列与提供方返回空值不同。
FIELDS = {str(n) for n in (30000, 30001, 30002, 30003, 30004, 30005, 30008, 30009, 30010,
                            30011, 30012, 30020, 30022, 30045, 30047, 30070, 30079,
                            *range(30027, 30045), 30108, 30109, 30110)}


def typed(value):
    """不能用 Python 默认相等关系把布尔量当数值。

    >>> typed([True, 1]) == typed([1, True])
    False
    >>> typed({'a': None}) == typed({})
    False
    """
    return json.dumps(value, sort_keys=True, allow_nan=False)


def check_pair(batch, current):
    require(batch['mode'] == 'batch' and current['mode'] == 'current', '对照来源错误')
    for key in ('stage', 'pid', 'birth', 'hwnd', 'start', 'end', 'labels', 'rows'):
        require(typed(batch[key]) == typed(current[key]), '两次读取不一致：' + key)
    rows = batch['rows']
    require(set(batch['labels']) == FIELDS and 0 < len(rows) <= 1024, '属性集或节点数量不符')
    require(all(type(batch[k]) is int and batch[k] > 0 for k in ('pid', 'birth', 'hwnd')),
            '采样进程或窗口身份无效')
    require(rows[0]['30020'] == batch['hwnd'], '窗口根不符')
    ids = set()
    previous_depth = 0
    for i, row in enumerate(rows):
        depth = row['depth']
        require(type(depth) is int and 0 <= depth < 64 and depth <= previous_depth + 1
                and (depth == 0) == (i == 0), '层次不符')
        previous_depth = depth
        runtime = row['30000']
        require(isinstance(runtime, str) and runtime and runtime not in ids, '运行标识为空或重复')
        ids.add(runtime)
        require(row.keys() == FIELDS | {'depth'} and type(row['30002']) is int
                and row['30002'] == batch['pid'], '字段或进程不符')
    require(batch['start'] == batch['end'] and batch['start'] in ids, '焦点改变或在窗口树外')
    return len(rows) * len(FIELDS)


def visible_text(row):
    """仅核本次 Qt 树中的可见文本与模式标签，不推导操作资格。

    >>> visible_text({'30004': '菜单项', '30005': '关闭板图(C)', '30010': True})
    '菜单项 关闭板图(C)'
    >>> visible_text({'30004': '菜单项', '30005': '打开', '30010': False, '30043': True})
    '菜单项 (disabled) 打开, Secondary Actions: SetValue'
    """
    require(type(row['30010']) is bool, '禁用状态未知')
    title = ' '.join((row['30005'] or row.get('30011') or '').split())
    value = ' '.join((row.get('30045') or '').split())
    result = row['30004'] + ('' if row['30010'] else ' (disabled)')
    if title:
        result += ' ' + title
    if value and value != title:
        result += ', Value: ' + value
    # 不用 RangeValue 可用性推断可写性；本批所有此类节点同时具有 Value 模式。
    require(not row.get('30033') or row.get('30043') is True, '未覆盖的范围值控件')
    actions = [name for key, name in [('30043', 'SetValue'), ('30036', 'Select'), ('30041', 'Toggle')]
               if row.get(key) is True]
    state = row.get('30070')
    if state is not None:
        require(type(state) is int and state in (0, 1), '未覆盖的展开状态')
        actions.append(('Expand', 'Collapse')[state])
    return result + (', Secondary Actions: ' + ', '.join(actions) if actions else '')


def check_projection(batch, raw):
    result = raw['result']
    require(raw['ok'] is True and raw.get('error') is None and result.get('error') is None
            and 'action' not in result and result['screenshot'] is None
            and result['screenshotStatus'] == {'state': 'skipped', 'reason': 'no_screenshot_flag'},
            '不是独立的无图整窗回执')
    snap = result['snapshot']
    require('treeDiff' not in snap and snap['coordinateSpace'] == 'window'
            and snap['app']['pid'] == batch['pid'] and type(snap['window']['id']) is int
            and snap['window']['id'] == batch['hwnd'], '不是同一窗口的整窗树')
    rows = batch['rows']
    require(check_tree_coverage(snap) == len(rows), '树行数与 UIA 节点数不符')
    for i, (row, line) in enumerate(zip(rows, snap['treeText'].splitlines()[3:])):
        depth = row['depth']
        require(type(depth) is int and 0 <= depth < 64, '层次无效')
        require(line == '\t' * depth + f'{i} ' + visible_text(row), f'第 {i} 行投影不符')
    return len(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('slot', type=Path, help='本次独立批量读取的 probe 目录')
    args = parser.parse_args()
    try:
        for phase in ('expanded', 'loaded', 'main', 'x'):
            batch = read(args.slot / f'{phase}-batch.raw')
            require(batch['stage'] == phase, '阶段不符')
            count = check_pair(batch, read(args.slot / f'{phase}-current.raw'))
            print(f'{phase}：{count} 个属性槽位一致')
            if phase in ('expanded', 'main'):
                lines = check_projection(batch, read(args.slot / f'{phase}-tree.raw'))
                print(f'{phase}：{lines} 行与独立 Orca 样本一致')
    except (OSError, ValueError, TypeError, KeyError, IndexError) as exc:
        parser.error(f'校准数据不一致：{exc}')


if __name__ == '__main__':
    main()
