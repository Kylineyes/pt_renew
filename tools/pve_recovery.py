"""离线复核退役副本，按需只补缺失的固定路径。不执行程序、清理文件或重发现场请求。"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import sys
import tarfile
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / 'ex030_provider'))
from guest_runtime import TOOLS, verify_inputs
from pve_build import BASE, MANIFEST
from pve_offline import (ARCHIVE, SKIP, SOURCE, WORK, check_root, digest, plain, publish,
                         require, restore, verify, walk)

REFERENCE = 'select-p2'
COMMON_PIN = '44c15c2a70ff164cbef0015bdfd736e8f793c7772881af97e44e640d334ac8bc'
CACHE_PIN = '1be8052a6fe07132175347682186c74ca99d45fca681fa561db62a836626ba27'


def identity(files):
    return hashlib.sha256(json.dumps(files, sort_keys=True).encode('ascii')).hexdigest()


def duplicates(z, rows, observed):
    # 只处理迁移前完整、且与保留包的同一路径字节相同的运行文件。
    common = {}
    for batch, files in rows.items():
        if batch == REFERENCE or set(observed[batch]) != files.keys():
            continue
        for key, value in files.items():
            if key.startswith(('orcad/', 'runtimes/')) and rows[REFERENCE].get(key) == value:
                common[f'{batch}/{key}'] = [z.getinfo(value).file_size, value]
    require(identity(common) == COMMON_PIN, '历史重复件集合不符')
    return common


def state(root, rows, observed, common):
    check_root(root)
    missing = set()
    for batch, names in observed.items():
        folder = root / batch
        actual = {p.relative_to(folder).as_posix(): p for p in walk(folder)}
        require(actual.keys() - SKIP <= set(names), f'出现非预期文件：{batch}')
        for key in names:
            rel = f'{batch}/{key}'
            if key not in actual:
                require(rel in common, f'缺少必须原位保留的文件：{rel}')
                missing.add(rel)
            else:
                require(digest(actual[key]) == rows[batch][key], f'原位内容不同：{rel}')
    return missing


def build_cache(base, stage):
    """只从固定原料读取普通文件，不将归档成员名直接作为磁盘路径。"""
    check_root(base)
    verify_inputs(base, MANIFEST)
    check_root(stage)
    files = {}

    def put(name, stream):
        dest = stage / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with dest.open('xb') as out:
            shutil.copyfileobj(stream, out)
        files[name] = [plain(dest), digest(dest)]

    for name in ('node', 'bun', 'pnpm'):
        archive, member, _, expected = TOOLS[name]
        target = 'cache/node-v24.22.3-win-x64/node.exe' if name == 'node' else f'bin/{name}.exe'
        if archive.endswith('.zip'):
            with zipfile.ZipFile(base / archive) as z, z.open(member) as src:
                put(target, src)
        else:
            with tarfile.open(base / archive) as t, t.extractfile(member) as src:
                put(target, src)
        require(files[target][1] == expected, f'工具不符：{name}')
    for original, name in [('node.zip', 'cache/node-v24.22.3-win-x64.zip'),
                           ('node-headers.tar.gz', 'cache/node-v24.22.3-headers.tar.gz'),
                           ('node.lib', 'cache/node-v24.22.3-win-x64-node.lib'),
                           ('node.lib', 'gyp/24.22.3/x64/node.lib')]:
        with (base / original).open('rb') as src:
            put(name, src)
    put('gyp/24.22.3/installVersion', io.BytesIO(b'11\n'))
    with tarfile.open(base / 'node-headers.tar.gz', 'r:gz') as t:
        for item in t:
            if item.isdir():
                continue
            key = item.name.removeprefix('node-v24.22.3/')
            require(item.isfile() and key.startswith('include/node/') and key.endswith(('.h', '.gypi'))
                    and not any(s in ('', '.', '..') for s in key.split('/'))
                    and '\\' not in key and ':' not in key, f'异常头文件：{key}')
            with t.extractfile(item) as src:
                put('gyp/24.22.3/' + key, src)
    require(identity(files) == CACHE_PIN, '离线还原的开发缓存集合或字节不符')
    return files


def missing_files(root, files):
    check_root(root)
    missing = []
    for name, (size, value) in files.items():
        parts = name.split('/')
        require(all(k not in ('', '.', '..') and ':' not in k and '\\' not in k for k in parts), '非法相对路径')
        path = root / name
        parent = root
        for part in parts[:-1]:
            parent = parent / part
            if not os.path.lexists(parent):
                break
            plain(parent, True)
        if os.path.lexists(path):
            require(plain(path) == size and digest(path) == value, f'拒绝替换：{path}')
        else:
            missing.append(name)
    return missing


def refill(root, stage, files):
    # 只在所有已有目标均通过校验后开始补齐。中断时允许再执行相同命令，不覆盖已有文件。
    require(not missing_files(stage, files), '隔离副本不完整')
    pending = missing_files(root, files)
    for name in pending:
        dest = root / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        check_root(dest.parent)
        publish(stage / name, dest)
    require(not missing_files(root, files), '补齐后仍有缺项')
    return len(pending)


def exercise(z, rows, observed, common, work):
    # 原有子集才是需要保留的证据范围，不能用完整视图替代部分保留的批次。
    for batch, keys in observed.items():
        with tempfile.TemporaryDirectory(dir=work) as tmp:
            files = {n: rows[batch][n] for n in keys}
            restore(z, files, Path(tmp) / batch)
    print('按原始文件集独立还原通过：', len(rows), '批，', sum(map(len, observed.values())), '个文件，重复件', len(common))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('audit', 'drill', 'refill'))
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--batch', help='只补回一个已精简的历史包')
    group.add_argument('--build-cache', action='store_true', help='只补回开发工具和 Node 编译缓存')
    args = parser.parse_args()
    if (args.action == 'refill') != bool(args.batch or args.build_cache):
        parser.error('仅 refill 需要 --batch 或 --build-cache')
    check_root(WORK)
    if args.action != 'audit':
        require(shutil.disk_usage(WORK).free > 2**31 + 420 * 1024**2, '保留 2 GiB 后还原空间不足')
    if not args.build_cache:
        require(plain(ARCHIVE) < 768 * 1024**2, '归档过大')
        with zipfile.ZipFile(ARCHIVE) as z:
            rows, observed = verify(z)
            common = duplicates(z, rows, observed)
            if args.action == 'drill':
                exercise(z, rows, observed, common, WORK)
            else:
                missing = state(SOURCE, rows, observed, common)
                print('历史包原位核验通过，归档代存', len(missing), '个重复文件')
                if args.batch:
                    name = args.batch
                    require(name in rows and name in {n.split('/')[0] for n in common}, '不支持补回该批次')
                    targets = {key: common[key] for key in missing if key.startswith(name + '/')}
                    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
                        stage = Path(tmp) / 'restore'
                        restore(z, {k: h for k, (_, h) in targets.items()}, stage)
                        print('已补回', name, refill(SOURCE, stage, targets), '项；不签发现场许可')
                    return
    if args.action != 'audit':
        with tempfile.TemporaryDirectory(dir=WORK) as tmp:
            stage = Path(tmp)
            files = build_cache(BASE, stage)
            print('原料还原通过，构建缓存及工具', len(files), '项')
            if args.build_cache:
                print('已补回', refill(SOURCE, stage, files), '项；未启动构建')
    else:
        check_root(BASE)
        verify_inputs(BASE, MANIFEST)
        print('原料核验通过，未启动构建或现场')


if __name__ == '__main__':
    main()
