"""核验历史构建文件，按内容归档，只向全新隔离目录还原。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pve_offline import ROOT, check_root, digest, plain, publish, require, restore, walk

WORK = ROOT / '.local-analysis/storage'
SLOTS = tuple(prefix + str(i) for prefix, first, last in (
    ('router', 139, 154), ('repeat', 155, 157), ('jump', 158, 161),
    ('track', 162, 163), ('silk', 164, 164)) for i in range(first, last + 1) if i != 150)
PINS = {
    'logs': '7e0c3cf9f5c9a5d45f5fdce630fe1bcf01de5bbb11f6a229db115344ca5abe64',
    'generated': '9741045a89aa6c0fb67c44d119493f78ccf7042607815834be4908bde1cdc995',
}
GENERATED = re.compile(
    r'CMakeFiles/pt[-\w]+_autogen\.dir/(?:AutogenInfo\.json|AutogenUsed\.txt|ParseCache\.txt)'
    r'|pt[-\w]+_autogen/(?:deps|mocs_compilation\.cpp|timestamp|include/\w+\.moc(?:\.d)?'
    r'|[A-Z0-9]+/moc_\w+\.cpp(?:\.d)?)|\.ninja_deps')


def paths(group):
    require(group in PINS, '未知的归档组')
    configs = ('alpha', 'dev', 'driver') if group == 'logs' else ('alpha', 'dev')
    for slot in SLOTS:
        for config in configs:
            directory = ROOT / 'build' / slot / config
            check_root(directory)
            cache = directory / 'CMakeCache.txt'
            plain(cache)
            lines = set(cache.read_text(encoding='utf8').casefold().splitlines())
            source = ROOT / '.local-analysis' / slot if config == 'driver' else ROOT
            require('cmake_home_directory:internal=' + source.as_posix().casefold() in lines
                    and 'cmake_cachefile_dir:internal=' + directory.as_posix().casefold() in lines,
                    f'构建目录来源不符：{directory}')
            if group == 'logs':
                yield directory / 'CMakeFiles/CMakeConfigureLog.yaml'
            else:
                for path in walk(directory):
                    if GENERATED.fullmatch(path.relative_to(directory).as_posix()):
                        yield path


def encode(rows):
    return json.dumps(rows, sort_keys=True, separators=(',', ':')).encode('ascii')


def checked(group, raw):
    # 只有固定索引中的相对路径可以用于还原，不能接受包内自报的摘要。
    require(hashlib.sha256(raw).hexdigest() == PINS[group], '历史构建索引不符')
    return json.loads(raw)


def inventory(group):
    rows = {}
    for path in paths(group):
        check_root(path.parent)
        rows[path.relative_to(ROOT).as_posix()] = [plain(path), digest(path)]
    return checked(group, encode(rows))


def verify(group, z):
    require(z.getinfo('index.json').file_size <= 8 * 1024**2, '索引过大')
    rows = checked(group, z.read('index.json'))
    sizes = {value: size for size, value in rows.values()}
    require(len(z.namelist()) == len(sizes) + 1 and set(z.namelist()) == sizes.keys() | {'index.json'},
            '归档内容集合不符')
    for value, size in sizes.items():
        require(z.getinfo(value).file_size == size, f'归档对象长度不符：{value}')
        with z.open(value) as f:
            require(hashlib.file_digest(f, 'sha256').hexdigest() == value, f'归档对象摘要不符：{value}')
    return rows


def pack(group, dest):
    check_root(dest.parent)
    if os.path.lexists(dest):
        raise FileExistsError(dest)
    rows = inventory(group)
    require(shutil.disk_usage(dest.parent).free > 2**31 + sum(n for n, _ in rows.values()) + 32 * 1024**2,
            '保留 2 GiB 后空间不足')
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        staged = Path(temp) / 'build.zip'
        with zipfile.ZipFile(staged, 'x', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            z.writestr('index.json', encode(rows))
            for value, name in {v: k for k, (_, v) in rows.items()}.items():
                path = ROOT / name
                check_root(path.parent)
                plain(path)
                z.write(path, value)
        with zipfile.ZipFile(staged) as z:
            verify(group, z)
        require(inventory(group) == rows, '归档期间原文件变化')
        publish(staged, dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['pack', 'audit', 'drill', 'restore'])
    parser.add_argument('group', choices=PINS)
    parser.add_argument('--slot', choices=SLOTS)
    args = parser.parse_args()
    if bool(args.slot) != (args.action == 'restore'):
        parser.error('仅 restore 要求指定 --slot')
    check_root(WORK)
    path = WORK / (args.group + '.zip')
    if args.action == 'pack':
        pack(args.group, path)
    require(plain(path) < 1024**3, '归档过大')
    with zipfile.ZipFile(path) as z:
        rows = verify(args.group, z)
        print('已核验', len(rows), '项，归档字节', plain(path), 'SHA-256', digest(path))
        if args.action in ('drill', 'restore'):
            for slot in (args.slot,) if args.slot else SLOTS:
                files = {k: v for k, (_, v) in rows.items() if k.startswith(f'build/{slot}/')}
                require(files, f'缺少版本：{slot}')
                if args.slot:
                    restore(z, files, WORK / f'{args.group}-{slot}')
                else:
                    with tempfile.TemporaryDirectory(dir=WORK) as temp:
                        restore(z, files, Path(temp) / 'view')
            print('隔离恢复核验通过：', args.slot or f'{len(SLOTS)} 个版本')


if __name__ == '__main__':
    main()
