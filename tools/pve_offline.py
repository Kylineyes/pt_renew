"""离线核对 EX-030 历史包，按内容存一份，恢复到新目录；绝不启动或改写现场。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'build/pve30'
WORK = ROOT / '.local-analysis/pve-migration'
ARCHIVE = WORK / 'packages.zip'
BATCHES = '''live-chain live-commit live-commit-focus live-commit-pair live-continuation
live-discard live-discard-host live-discard-path live-discard-root live-discard-sha
live-discard-wait live-finish live-keys live-keys-modal live-select live-select-initial
live-transition live-transition-late live-transition-read live-transition-warm live-values
read-build read-catalog read-chrome read-compile read-p1 read-p1-guard read-p1-witness
read-profile read-projection read-store select-p2'''.split()
# 同时绑定清单原字节与迁移前实际保留的路径；不能把复原视图冒充旧目录。
PIN = 'e0413d2f9f3cd3d12ce78cc97c60c32fa0150f4a5d3a92d3a81ce53bf1a9d2d8'
SKIP = {'ReadClock.exp', 'ReadClock.lib', 'ReadClock.obj'}
LIMIT = 100 * 1024**2


def require(ok, message):
    if not ok:
        raise ValueError(message)


def plain(path, directory=False):
    s = path.lstat()
    require(not (getattr(s, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT), f'拒绝重解析点：{path}')
    require(stat.S_ISDIR(s.st_mode) if directory else stat.S_ISREG(s.st_mode) and s.st_nlink == 1,
            f'路径类型不符或多硬链接：{path}')
    return s.st_size


def check_root(path):
    for p in (*reversed(path.parents), path):
        plain(p, True)


def walk(root):
    plain(root, True)
    for p in root.iterdir():
        if stat.S_ISDIR(p.lstat().st_mode):
            yield from walk(p)
        else:
            plain(p)
            yield p


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def layout(name, raw):
    data = json.loads(raw)
    slot = data['slot']
    require(len(slot) == 301, f'{name} 的 orcad 清单不完整')
    rows = {'orcad/' + key: value for key, value in slot.items()}
    rows['manifest.json'] = hashlib.sha256(raw).hexdigest()
    rows[f"runtimes/node-{data['node']}/node.exe"] = data['node']
    rows['inputs.json'] = data['inputs']
    rows['read-clock.node'] = data['clock']
    rows['runtime.ps1'] = data['script']
    # 两个 live-select 引用 select-p2 的读取端，并不在包内再安装一份。
    if 'reader' in data and name not in ('live-select', 'live-select-initial'):
        rows['select-read.exe' if name == 'select-p2' else 'keys-read.exe'] = data['reader']
        rows['SelectionReader.cs' if name == 'select-p2' else 'KeyReader.cs'] = data['reader_source']
    if 'reader_host' in data:
        rows['discard-reader.ps1'] = data['reader_host']
    require(len(set(x.casefold() for x in rows)) == len(rows), '文件名大小写冲突')
    for key, value in rows.items():
        require(re.fullmatch('[0-9a-f]{64}', value) and all(
            re.fullmatch(r'[A-Za-z0-9@._+-]+', part) and not part.endswith('.')
            for part in key.split('/')), f'非法成员：{key}')
    return rows


def catalog(manifests, observed):
    pins = {name: hashlib.sha256(raw).hexdigest() for name, raw in manifests.items()}
    actual = hashlib.sha256(json.dumps([pins, observed], sort_keys=True).encode('ascii')).hexdigest()
    require(actual == PIN, '历史清单或实有文件集合与固定批次不符')
    return {name: layout(name, raw) for name, raw in manifests.items()}


def scan(source):
    check_root(source)
    manifests, observed = {}, {}
    for name in BATCHES:
        folder = source / name
        names = sorted(p.relative_to(folder).as_posix() for p in walk(folder))
        observed[name] = [n for n in names if n not in SKIP]
        manifest = folder / 'manifest.json'
        require(plain(manifest) < 65536, '清单超长')
        manifests[name] = manifest.read_bytes()
    rows = catalog(manifests, observed)
    objects = {}
    for name, keys in observed.items():
        for key in keys:
            src = source / name / key
            expected = rows[name][key]
            require(plain(src) <= LIMIT and digest(src) == expected, f'原文件不符：{src}')
            objects.setdefault(expected, src)
    require({h for files in rows.values() for h in files.values()} == objects.keys(), '缺少可复原的内容')
    return rows, observed, objects


def publish(staged, dest):
    # 在同一卷发布，Windows 的 rename 拒绝覆盖；也拒绝已有空目录及断链。
    if os.path.lexists(dest):
        raise FileExistsError(dest)
    staged.rename(dest)


def pack(archive, rows, observed, objects):
    check_root(archive.parent)
    if os.path.lexists(archive):
        raise FileExistsError(archive)
    needed = sum(plain(p) for p in objects.values()) + 8 * 1024**2
    require(shutil.disk_usage(archive.parent).free > 2**31 + needed, '保留 2 GiB 后空间不足')
    with tempfile.TemporaryDirectory(dir=archive.parent) as temp:
        staged = Path(temp) / 'packages.zip'
        with zipfile.ZipFile(staged, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=4) as z:
            index = {name: files['manifest.json'] for name, files in rows.items()}
            z.writestr('index.json', json.dumps([index, observed], sort_keys=True))
            for value, path in sorted(objects.items()):
                plain(path)
                z.write(path, value)
        with zipfile.ZipFile(staged) as z:
            require(verify(z) == (rows, observed), '归档读回不符')
        publish(staged, archive)


def verify(z):
    entries = z.infolist()
    require(len(entries) <= 600 and len(entries) == len(set(z.namelist())), '重复成员或数量越界')
    require(z.getinfo('index.json').file_size < 1024**2, '索引过大')
    index = z.read('index.json')
    require(hashlib.sha256(index).hexdigest() == PIN, '索引与已知批次不符')
    pins, observed = json.loads(index)
    manifests = {}
    for name, value in pins.items():
        require(z.getinfo(value).file_size < 65536, '清单过大')
        manifests[name] = z.read(value)
    rows = catalog(manifests, observed)
    expected = {h for batch in rows.values() for h in batch.values()}
    require(set(z.namelist()) == expected | {'index.json'}, '内容集合不符')
    require(sum(i.file_size for i in entries) < 768 * 1024**2, '归档解压总量越界')
    for value in expected:
        require(z.getinfo(value).file_size <= LIMIT, '归档单项过大')
        with z.open(value) as f:
            require(hashlib.file_digest(f, 'sha256').hexdigest() == value, f'内容摘要不符：{value}')
    return rows, observed


def restore(z, files, dest):
    check_root(dest.parent)
    size = sum(z.getinfo(value).file_size for value in files.values())
    require(shutil.disk_usage(dest.parent).free > 2**31 + size + 8 * 1024**2, '隔离还原空间不足')
    if os.path.lexists(dest):
        raise FileExistsError(dest)
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        staged = Path(temp) / 'package'
        staged.mkdir()
        for key, value in files.items():
            path = staged / key
            path.parent.mkdir(parents=True, exist_ok=True)
            check_root(path.parent)
            with z.open(value) as src, path.open('xb') as out:
                shutil.copyfileobj(src, out)
        actual = {p.relative_to(staged).as_posix(): digest(p) for p in walk(staged)}
        require(actual == files, f'还原核验不符：{dest}')
        publish(staged, dest)


def summary(rows, observed):
    return dict(历史批次=len(rows), 原有文件=sum(map(len, observed.values())),
                原有完整包=sum(len(observed[k]) == len(v) for k, v in rows.items()),
                清单文件=sum(map(len, rows.values())), 独特内容=len({h for files in rows.values() for h in files.values()}),
                现场许可=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=('audit','pack','verify','restore','drill'))
    parser.add_argument('--batch', choices=BATCHES, help='要还原的原始批次')
    parser.add_argument('--complete', action='store_true', help='按清单补齐临时视图，默认仅还原原有文件')
    args = parser.parse_args()
    if (args.operation == 'restore') != bool(args.batch) or args.complete and not args.batch:
        parser.error('仅 restore 需要 --batch，并可选 --complete')
    if args.operation in ('audit','pack','drill'):
        rows, observed, objects = scan(SOURCE)
        print(summary(rows, observed))
        if args.operation == 'audit':
            return
    check_root(WORK.parent)
    WORK.mkdir(exist_ok=True)
    check_root(WORK)
    if args.operation == 'drill':
        # 演练每次至多保留一个包的隔离副本，不改写原槽或长期归档。
        with tempfile.TemporaryDirectory(dir=WORK) as temp:
            archive = Path(temp) / 'trial.zip'
            pack(archive, rows, observed, objects)
            with zipfile.ZipFile(archive) as z:
                restored, original = verify(z)
                require((restored, original) == (rows, observed), '还原索引差异')
                for name, files in restored.items():
                    with tempfile.TemporaryDirectory(dir=temp) as scratch:
                        restore(z, files, Path(scratch) / name)
                print('隔离还原全部清单通过，临时压缩包字节', plain(archive))
        return
    if args.operation == 'pack':
        pack(ARCHIVE, rows, observed, objects)
    require(plain(ARCHIVE) < 768 * 1024**2, '归档过大')
    with zipfile.ZipFile(ARCHIVE) as z:
        rows, observed = verify(z)
        print('归档核验通过', summary(rows, observed))
        if args.batch:
            name = args.batch
            files = rows[name] if args.complete else {k: rows[name][k] for k in observed[name]}
            dest = WORK / (('view-' if args.complete else 'original-') + name)
            restore(z, files, dest)
            print('隔离还原完成，不是原始现场或可签发候选：', dest, len(files))


if __name__ == '__main__':
    main()
