"""核对 0.139–0.165 本机历史回执、失败候选及构建轮换归档。不执行程序。"""
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import SLOTS
from history_audit import LOCAL, fingerprint, junit, sha
from pve_offline import ROOT, check_root, plain, require

RECEIPTS = '2e06dbaf48782eda6a483b66822095c8acc197e05f92a47b96814930c82d5cac'
LATEST = LOCAL / 'silk165'
COPPER = {
    'router144/copper-failed-a.zip': '273d6d328c29c5184492a3468cc947c71e060bea92c6df7df6403e7e4ff72c4c',
    'router148/alpha-copper-failed-a.zip': '5ff5cd3fbfff767ce71164fb3d0d685b2d391ea224fbbc418e3eb0e00e448c7a',
    'router148/dev-copper-failed-a.zip': '8a888ad97dc1c985d50086b14b2d874fe49337294da021e141e6d730b56f27ce',
}


def pinned(path, expected):
    require(sha(path) == expected, f'材料身份不符：{path}')


def members(path, expected):
    pinned(path, expected)
    with zipfile.ZipFile(path) as z:
        require(len(z.namelist()) == len(set(z.namelist())), f'归档成员重复：{path}')
        rows = {}
        for item in z.infolist():
            with z.open(item) as f:
                rows[item.filename] = [item.file_size, hashlib.file_digest(f, 'sha256').hexdigest()]
        if 'manifest.json' in rows:
            rows.pop('manifest.json')
            require(rows == json.loads(z.read('manifest.json')), f'内部清单不符：{path}')
    return rows


def archives():
    plan = LATEST / 'rotation.json'
    pinned(plan, '5118c8d8e67c4019649b6b018ebfcefddd19f7d803e45e318e01137bd9384165')
    rotation = json.loads(plan.read_bytes())
    candidates = {}
    for name, value in rotation['protected'].items():
        path = ROOT / name
        if path.name.startswith('candidate-') and path.suffix == '.zip':
            candidates[path] = members(path, value)
        else:
            pinned(path, value)
    for name, value in COPPER.items():
        candidates[LOCAL / name] = members(LOCAL / name, value)
    tests = members(ROOT / rotation['archive'], '50510b29886fb778163765ac7336e68156bc783e6be0ec64efc2182e3245d7c8')
    require(tests.keys() == {n for n, mode in rotation['mode'].items() if mode == 'archive'}, '历史程序集合不符')
    for name, mode in rotation['mode'].items():
        if mode not in ('reuse', 'archive'):
            continue
        if mode == 'reuse':
            tests[name] = candidates[ROOT / rotation['reuse']][name.removeprefix('build/silk164/')]
        info = rotation['files'][name]
        require(tests[name] == [info[0], info[-1]], f'历史回执程序不符：{name}')
    index = LATEST / 'intermediate.json'
    pinned(index, '839d419c2078a5bbee0eb0d9c4c75bc16b7ff8a72ccb227148770196d22ca9c8')
    latest = members(LATEST / 'intermediate.zip', 'ad12f03162d2b80db46cfcc0ec1a56241f70acf26c53e947d1a647e725df0c50')
    require(latest == json.loads(index.read_bytes()), '最新构建中间件与索引不符')
    print('原位保护', len(rotation['protected']), '历史候选包', len(candidates),
          '轮换程序', len(tests), '最新中间件', len(latest))
    return tests, candidates


def source(slot, batch, name, value, tests, candidates):
    mode, attempt = batch.split('-')
    base = ROOT / 'build' / slot
    config = 'alpha' if mode == 'gui' else mode
    key = config + '/' + name
    if name == 'rcverify.dll':
        correction = 'corrected' if (slot, batch) == ('router145', 'gui-b') else ''
        path = base / 'driver' / correction / 'generic' / name
    else:
        sub = 'fix' if slot == 'router150' and attempt.startswith('fix') else ''
        path = base / sub / key
    check_root(path.parent)
    if os.path.lexists(path) and sha(path) == value:
        return '原位'
    if tests.get(path.relative_to(ROOT).as_posix(), (0, None))[1] == value:
        return '轮换'
    archive = LOCAL / slot / f'candidate-{attempt}.zip'
    if attempt == 'a' and name == 'pt-copper-tests.exe' and slot in ('router144', 'router148'):
        prefix = config + '-' if slot == 'router148' else ''
        archive = LOCAL / slot / (prefix + 'copper-failed-a.zip')
    require(candidates.get(archive, {}).get(key, (0, None))[1] == value,
            f'原位和对应归档都没有匹配项：{slot}/{batch}/{name}')
    return '候选'


def check_ctest(raw, code, slot):
    if code == 0:
        junit(raw)
        return
    cases = ET.fromstring(raw).findall('testcase')
    failed = [case.get('name') for case in cases if case.find('failure') is not None]
    expected = 'pt-copper-tests' if slot in ('router144', 'router148') else 'pt-shell-tests'
    require(code == 8 and len(cases) == 30 and failed == [expected]
            and sum(case.get('status') == 'run' for case in cases) == 29,
            f'首轮 CTest 失败记录不符：{slot}')


def audit():
    inputs = {}
    for slot in (*SLOTS, 'router150', 'silk165'):
        folder = LOCAL / slot
        check_root(folder)
        for batch in folder.iterdir():
            if re.fullmatch(r'(?:alpha|dev|gui)-(?:[abc]|fix[12])', batch.name):
                check_root(batch)
                path = batch / 'receipt.json'
                require(plain(path) <= 1024**2, f'回执过大：{path}')
                inputs[path.relative_to(LOCAL).as_posix()] = path.read_bytes()
    require(fingerprint({k: hashlib.sha256(v).hexdigest() for k, v in inputs.items()}) == RECEIPTS,
            '回执路径或原始内容变化')
    tests, candidates = archives()
    codes, matches = Counter(), Counter()
    outputs = 0
    for relative, raw in inputs.items():
        slot, batch, _ = relative.split('/')
        row = json.loads(raw)
        codes[row['code']] += 1
        require(row['before'] == row['after'], f'运行前后身份不符：{relative}')
        for name, value in (row['after'] | row.get('suiteLogs', {})).items():
            matches[source(slot, batch, name, value, tests, candidates)] += 1
        directory = (LOCAL / relative).parent
        for name, value in row['outputs'].items():
            pinned(directory / name, value)
            outputs += 1
        if not batch.startswith('gui-'):
            check_ctest((directory / 'ctest.xml').read_bytes(), row['code'], slot)
    print('回执', len(inputs), '输出文件', outputs, '输入与日志来源', dict(matches))
    print('原退出码及数量', dict(codes), '仅核验历史记录，非重新验收')


if __name__ == '__main__':
    audit()
