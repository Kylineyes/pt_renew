"""只读比对显式十进制钻孔子集与 pt-pcb-check 的整数 mil 孔位多重集。"""

import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import sys


MAX_BYTES = 16 * 1024 * 1024
MAX_HITS = 200_000
NUMBER = rb'[0-9]{1,8}\.[0-9]{1,9}'
TOOL = re.compile(rb'T(0[1-9]|[1-9][0-9])C(' + NUMBER + rb')')
HIT = re.compile(rb'X(-?' + NUMBER + rb')Y(-?' + NUMBER + rb')')


def to_mil(token, metric, line):
    # 1 mil = 127/5000 mm。输入语法限制了小数位数，不走浮点或容差取整。
    scale = 10 ** len(token.split(b'.')[1])
    numerator, denominator = (5000, 127) if metric else (1000, 1)
    value, remainder = divmod(int(token.replace(b'.', b'')) * numerator, scale * denominator)
    if remainder or abs(value) > 1_000_000:
        raise ValueError(f'第 {line} 行：数值超出整数 mil 对照范围。')
    return value


def drill_summary(data):
    if len(data) > MAX_BYTES:
        raise ValueError('钻孔输入超过 16 MiB。')
    tools, hits = {}, []
    selected = None
    state = 'M48'
    metric = False
    for line, raw in enumerate(io.BytesIO(data), 1):
        if raw.endswith(b'\n'):
            raw = raw[:-2] if raw.endswith(b'\r\n') else raw[:-1]
        if state == 'M48' and raw == b'M48':
            state = 'units'
        elif state == 'units' and raw in (b'INCH', b'METRIC'):
            metric = raw == b'METRIC'
            state = 'tools'
        elif state == 'tools':
            if raw == b'%' and tools:
                state = 'G90'
                continue
            match = TOOL.fullmatch(raw)
            if not match or match[1] in tools:
                raise ValueError(f'第 {line} 行：需要唯一的刀具定义或头部结束符。')
            diameter = to_mil(match[2], metric, line)
            if not diameter:
                raise ValueError(f'第 {line} 行：刀径必须大于零。')
            tools[match[1]] = diameter
        elif state == 'G90' and raw == b'G90':
            state = 'G05'
        elif state == 'G05' and raw == b'G05':
            state = 'hits'
        elif state == 'hits' and raw.startswith(b'T') and raw[1:] in tools:
            selected = tools[raw[1:]]
        elif state == 'hits' and raw == b'M30' and hits:
            state = 'done'
        elif state == 'hits' and selected is not None and (match := HIT.fullmatch(raw)):
            if len(hits) >= MAX_HITS:
                raise ValueError('钻孔记录超过 200000 条。')
            hits.append((to_mil(match[1], metric, line), to_mil(match[2], metric, line), selected))
        else:
            raise ValueError(f'第 {line} 行：不支持的指令、顺序或字段，未作推断。')
    if state != 'done':
        raise ValueError('需要完整头部、至少一次钻孔和末行 M30。')
    hits.sort()
    digest = hashlib.sha256()
    centers = 0
    previous = None
    for x, y, diameter in hits:
        if (x, y) != previous:
            centers += 1
            previous = (x, y)
        digest.update(f'{x} {y} {diameter}\n'.encode('ascii'))
    return {'units': 'METRIC' if metric else 'INCH', 'hits': len(hits), 'distinctCenters': centers,
            'xyDrillMilSha256': digest.hexdigest(), 'sha256': hashlib.sha256(data).hexdigest()}


def compare(checker, board, drill):
    with drill.open('rb') as source:
        actual = drill_summary(source.read(MAX_BYTES + 1))
    result = subprocess.run([str(checker.resolve(strict=True)), '--track-limit', '0', '--', str(board)],
                            capture_output=True, timeout=60, check=True)
    report = json.loads(result.stdout)
    if not isinstance(report, dict) or report.get('succeeded') is not True or not isinstance(report.get('holeSummary'), dict):
        raise ValueError('未取得成功的板图孔位摘要。')
    expected = report['holeSummary']
    if (any(type(expected.get(k)) is not int or not 0 <= expected[k] <= MAX_HITS
            for k in ('padRecords', 'viaRecords', 'distinctCenters'))
            or not all(isinstance(s, str) and re.fullmatch('[0-9a-f]{64}', s)
                       for s in (report.get('sha256'), expected.get('xyDrillMilSha256')))):
        raise ValueError('板图检查器的摘要字段无效。')
    same = (actual['hits'] == expected['padRecords'] + expected['viaRecords']
            and all(actual[k] == expected[k] for k in ('distinctCenters', 'xyDrillMilSha256')))
    return {'boardSha256': report['sha256'], 'holeSummary': expected, 'drillSummary': actual,
            'sameHoleMultiset': same, 'manufacturingVerified': False,
            'notice': '只比较同原点同轴向的坐标和刀径多重集；不验证刀号、层跨度、镀通或生产可用性。'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--checker', required=True, type=Path, help='本机可信的 pt-pcb-check 可执行文件路径')
    parser.add_argument('board', type=Path, help='PCB FILE 4 板图副本')
    parser.add_argument('drill', type=Path, help='显式绝对坐标钻孔文件副本')
    args = parser.parse_args()
    try:
        report = compare(args.checker, args.board, args.drill)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        message = str(exc) if isinstance(exc, ValueError) else '输入读取或板图检查失败，请单独核对路径、检查器及 PCB。'
        report = {'error': message, 'manufacturingVerified': False}
    sys.stdout.buffer.write((json.dumps(report, ensure_ascii=False) + '\n').encode('utf-8'))
    if 'error' in report:
        return 1
    return 0 if report['sameHoleMultiset'] else 2


if __name__ == '__main__':
    sys.exit(main())
