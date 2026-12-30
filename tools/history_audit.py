"""只读核对本机历史构建与回执；不运行候选程序，不重判截图。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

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


PACKAGES = ('alpha12-final', 'rc12', 'alpha13', 'alpha13-final', 'alpha14h')
ASSETS = '65447a9ab49db4f127a951d97357970f76b66ad717f6339bcaed660e5d56032c'
DEPLOYED = 'f43643b66ce5c083d1130d4b2dcdbbec84816c2aef7df78b13b2a850872a4af8'


def reserved(part):
    if hasattr(os.path, 'isreserved'):
        return os.path.isreserved(part)
    return Path(part).is_reserved()


def deployment(z, expected, target=None):
    # 路径来自已核对的部署清单，不采用 ZIP 提供的解包路径。
    require(len(z.namelist()) == len(expected) and set(z.namelist()) == expected.keys()
            and len({name.casefold() for name in expected}) == len(expected), '部署成员集合不符')
    for name, (size, value) in expected.items():
        require(z.getinfo(name).file_size == size, f'部署成员长度不符：{name}')
        with z.open(name) as stream:
            if target is None:
                actual = hashlib.file_digest(stream, 'sha256').hexdigest()
            else:
                require('\\' not in name and ':' not in name and all(
                    part not in ('', '.', '..') and not part.endswith((' ', '.')) and not reserved(part)
                    for part in name.split('/')), f'部署相对路径不符：{name}')
                check_root(target)
                path = target / name
                folder = target
                for part in name.split('/')[:-1]:
                    folder /= part
                    folder.mkdir(exist_ok=True)
                    plain(folder, True)
                with path.open('xb') as out:
                    shutil.copyfileobj(stream, out)
                actual = sha(path)
        require(actual == value, f'部署成员摘要不符：{name}')


def deliveries(drill=False):
    base = LOCAL / 'priority-one'
    work = LOCAL / 'storage'
    rows, assets = {}, {}
    for slot in PACKAGES:
        directory = base / slot / 'artifacts'
        check_root(directory)
        for path in walk(directory):
            name = path.relative_to(base).as_posix()
            rows[name] = [plain(path), digest(path)]
            if path.parent == directory:
                assets[name] = rows[name]
    require(fingerprint(assets) == ASSETS and fingerprint(rows) == DEPLOYED,
            '外层交付附件或原部署集合与固定版本不符')
    for slot in PACKAGES:
        prefix = slot + '/artifacts/'
        directory = base / prefix
        result = json.loads((directory / 'package-result.json').read_bytes())
        root = 'pt-renew-v' + result['version'] + '-windows-x64'
        archive = directory / (root + '.zip')
        files = {k.removeprefix(prefix): v for k, v in rows.items() if k.startswith(prefix + root + '/')}
        require(len(files) == result['package_files'] == 122 and Path(result['package']) == directory / root
                and Path(result['zip']) == archive and result['zip_sha256'] == sha(archive)
                and result['build_receipt_sha256'] == files[root + '/release-build.json'][1]
                and result['executable_sha256'] == files[root + '/pt-renew.exe'][1], f'构建回执不符：{slot}')
        sums = {archive.name: result['zip_sha256']}
        for module in ('qtbase', 'qtsvg'):
            name = f'{module}-everywhere-src-6.12.0.tar.xz'
            sums[name] = assets[prefix + name][1]
            require(result['qt_source_sha256'][module] == sums[name], f'Qt 源码附件不符：{name}')
        require((directory / 'SHA256SUMS.txt').read_text(encoding='utf8').splitlines() ==
                [f'{value}  {name}' for name, value in sums.items()], f'交付校验清单不符：{slot}')
        with zipfile.ZipFile(archive) as z:
            if drill:
                check_root(work)
                require(shutil.disk_usage(work).free > 2**31 + 128 * 1024**2, '隔离恢复空间不足')
                with tempfile.TemporaryDirectory(dir=work) as temp:
                    deployment(z, files, Path(temp))
            else:
                deployment(z, files)
        print(slot, '隔离恢复' if drill else '只读核对', len(files), '项及两份源码附件通过')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scope', choices=['repro', 'deliveries', 'drill'])
    args = parser.parse_args()
    if args.scope == 'repro':
        repro()
    else:
        deliveries(args.scope == 'drill')
