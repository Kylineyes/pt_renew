"""只读核对本机历史构建与回执；不运行候选程序，不重判截图。"""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import encode
from pve_offline import ROOT, check_root, digest, plain, require, walk

LOCAL = ROOT / '.local-analysis'
RECEIPTS = {'router150': '210618e187086f6f8f4f51d823eb33eae18658492d996a17f3972bc82679c141'}
TREE = 'acaca1a1ad6243aad62a27675a9d01a05996e9c84ac23b569fddddab0277c700'
INTERMEDIATES = 'b5d75953da02a2a82e61eda1b39303691f714405e8b6f475dbf1f406b544a4e6'


def fingerprint(rows):
    return hashlib.sha256(encode(rows)).hexdigest()


def sha(path):
    check_root(path.parent)
    plain(path)
    return digest(path)


def junit(raw):
    root = ET.fromstring(raw)
    cases = root.findall('testcase')
    require(len(cases) == 30 and len({case.get('name') for case in cases}) == 30
            and all(case.get('name') and case.get('status') == 'run' for case in cases)
            and not any(root.findall('.//' + tag) for tag in ('failure', 'error', 'skipped')),
            'CTest 不是 30 项全部运行通过')


def receipts(slot):
    build = ROOT / 'build' / slot
    evidence = LOCAL / slot
    inputs = {}
    for mode in ('gui', 'alpha', 'dev'):
        path = evidence / (mode + '-a') / 'receipt.json'
        check_root(path.parent)
        require(plain(path) <= 1024**2, '回执过大')
        inputs[mode] = path.read_bytes()
    require(fingerprint({k: hashlib.sha256(v).hexdigest() for k, v in inputs.items()}) == RECEIPTS[slot],
            '三份回执与固定原件不符')
    for mode, raw in inputs.items():
        row = json.loads(raw)
        code = 81 if (slot, mode) == ('router150', 'gui') else 0
        require(row['code'] == code and row['before'] == row['after'], f'退出码或运行前后身份不符：{mode}')
        output = evidence / (mode + '-a')
        binaries = build / ('alpha' if mode == 'gui' else mode)
        for name, expected in row['after'].items():
            parent = build / 'driver/generic' if name == 'rcverify.dll' else binaries
            require(sha(parent / name) == expected, f'候选或驱动不符：{name}')
        for name, expected in row['outputs'].items():
            require(sha(output / name) == expected, f'回执输出不符：{name}')
        for name, expected in row.get('suiteLogs', {}).items():
            require(sha(binaries / name) == expected, f'专项日志不符：{name}')
        if mode != 'gui':
            junit((output / 'ctest.xml').read_bytes())
        print(slot, mode, '历史退出码', code, '已核对输出', len(row['outputs']))


def intermediate(path):
    parts = path.parts
    if len(parts) < 2 or parts[0] not in ('alpha', 'dev'):
        return False
    if len(parts) == 2:
        return parts[1] in ('pt_core.lib', 'pt_geometry.lib', 'pt_ui.lib')
    return parts[1] == 'CMakeFiles' and parts[2].endswith('.dir') and path.suffix == '.obj'


def repro():
    build = ROOT / 'build/router150'
    check_root(build)
    tree, objects = {}, {}
    for path in walk(build):
        key = path.relative_to(ROOT).as_posix()
        tree[key] = [plain(path), digest(path)]
        if intermediate(path.relative_to(build)):
            objects[key] = tree[key]
    require(fingerprint(tree) == TREE and fingerprint(objects) == INTERMEDIATES,
            '0.150 复现目录或首轮中间件集合发生变化')
    receipts('router150')
    require(sha(LOCAL / 'router150/candidate-fix1.zip') ==
            '856009869bc50b7664fb8729f53f088fa00fd612b20c9b2113658a929831e701', '修复首轮归档变化')
    print('构建目录', len(tree), '项；首轮中间件', len(objects), '项。保留 GUI 失败，不是重验通过。')
    return objects


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scope', choices=['repro'])
    parser.parse_args()
    repro()
