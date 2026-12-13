"""只核对固定 H2 小板的移动几何和修订链；不启动程序，不判定现场验收。"""
from __future__ import annotations

import argparse
import json
from pathlib import Path


BOARD_SHA = '92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd'
# 每行依次为两端坐标、线宽、层号、原第七字段及元件索引。负一表示独立走线。
SOURCE = (
    (100, 100, 400, 500, 10, 1, None, -1),
    (600, 100, 900, 100, 12, 6, 42, -1),
    (0, 0, 100, 0, 10, 1, None, 0),
)
MOVED = (SOURCE[0], (620, 115, 920, 115, 12, 6, 42, -1), SOURCE[2])
ORDER = ('start', 'before-move', 'dirty-from-move', 'after-move', 'request',
         'discard-active', 'nested-inspect-start', 'nested-geometry', 'nested-inspect-return',
         'outer-choice-observed', 'post-drain', 'business-result', 'stop', 'pre-close',
         'final-geometry', 'final')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_tracks(actual, expected, label):
    require(type(actual) is list and len(actual) == len(expected), label + '走线数量不符')
    for number, (row, reference) in enumerate(zip(actual, expected), 1):
        # Python 中 False == 0、1.0 == 1，不能直接用列表相等判定日志类型。
        require(type(row) is list and len(row) == len(reference) and all(
            type(a) is type(b) and a == b for a, b in zip(row, reference)),
            f'{label}第 {number} 条走线不符')


def check_state(state, *, moved):
    require(type(state) is dict, '缺少编辑状态')
    require(state.get('revision') == ('3' if moved else '2') and state.get('dirty') is moved
            and state.get('undo') is moved and state.get('redo') is False
            and state.get('saved_summary') is False, '修订、修改标志、历史或保存信息不符')
    require(state.get('source_sha') == BOARD_SHA, '不是本次合成板的原始字节摘要')
    require(type(state.get('tracks')) is int and state['tracks'] == 3, '模型走线数不符')
    for key in ('path', 'original', 'document'):
        value = state.get(key)
        require(type(value) is str and value.strip() and value != '0', f'无效的编辑身份：{key}')


def audit_geometry(events, *, complete=True):
    """默认要求读到最终几何。进行中的完整行前缀仅作拒绝检查，不代表结果。"""
    rows = {}
    for index, event in enumerate(events):
        require(type(event) is dict and type(event.get('event')) is str, '日志行不是事件对象')
        require(index or event['event'] == 'start', '首行不是场景起点')
        key = event['event']
        if key not in ORDER:
            continue
        require(len(rows) < len(ORDER) and key == ORDER[len(rows)], '几何证据重复、缺失或逆序：' + key)
        rows[key] = event
    require('start' in rows and rows['start'].get('scenario') == 'H2', '不是 H2 场景')
    require(not complete or len(rows) == len(ORDER), '缺少完整的 H2 几何链')
    if 'before-move' not in rows:
        return
    before = rows['before-move'].get('state')
    check_state(before, moved=False)
    require(before['path'].replace('\\', '/').split('/')[-1] == 'A.PCB', '不是指定输入 A.PCB')
    for key in ('before-move', 'after-move', 'nested-geometry', 'final-geometry'):
        if key not in rows:
            continue
        item = rows[key].get('geometry') if key == 'before-move' else rows[key]
        require(type(item) is dict and item.get('canvas_matches') is True, key + ' 画布和文档不一致')
        check_tracks(item.get('source'), SOURCE, key + ' 原始')
        check_tracks(item.get('working'), SOURCE if key == 'before-move' else MOVED, key + ' 工作')
    if 'dirty-from-move' not in rows:
        return
    dirty = rows['dirty-from-move']
    check_state(dirty, moved=True)
    require(before['document'] != dirty['document'], '编辑未发布新工作文档')
    require(all(before[k] == dirty[k] for k in ('path', 'source_sha', 'original')), '移动时来源改变')
    for key in ('discard-active', 'nested-inspect-return', 'post-drain', 'business-result', 'final'):
        if key not in rows:
            continue
        state = rows[key].get('state')
        check_state(state, moved=True)
        require(all(dirty[k] == state[k] for k in ('path', 'source_sha', 'original', 'document')),
                key + ' 的工作副本或来源发生变化')


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, '日志中含重复字段：' + key)
        result[key] = value
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('events', type=Path, help='宿主输出的完整 events.jsonl')
    args = parser.parse_args()
    try:
        with args.events.open('rb') as stream:
            data = stream.read(1024 * 1024 + 1)
        require(len(data) <= 1024 * 1024 and data.endswith(b'\n'), '日志过大或尾行未写完')
        audit_geometry(json.loads(line, object_pairs_hook=unique_object) for line in data.splitlines())
    except (OSError, ValueError, RecursionError) as error:
        parser.error(str(error))
    print('H2 几何与修订链符合预期；未判断现场操作、窗口归属、回调或退出结果。')


if __name__ == '__main__':
    main()
