"""重建大板与网表合成输入。仅写新建的临时目录或明确指定的全新输出槽。"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import WORK
from history_audit import LOCAL, fingerprint, sha
from pve_offline import check_root, plain, publish, require, walk

ORIGINAL = LOCAL / 'priority-one'
PIN = 'af7a7ee99e7e999d5937badf386c57fd10de736a2b2abd606c88c856477f3e98'


def tracks(count, columns, blank=0):
    data = bytearray(b'PCB FILE 4\r\n' + b'\n' * blank)
    for i in range(count):
        x, y = i % columns * 100, i // columns * 100
        data.extend(f'FT\r\n{x} {y} {x+50} {y} 12 {1 if i % 2 == 0 else 6} 1\r\n'.encode())
    return bytes(data) + b'ENDPCB\r\n'


def nets(count, size):
    data = bytearray()
    for i in range(count):
        data.extend(f'(\nN{i:05d}\n'.encode())
        for j in range(size):
            data.extend(f'U1-{i * size + j + 1}\n'.encode())
        data.extend(b')\n')
    return bytes(data)


def pads(count, labels=False):
    data = bytearray(b'PCB FILE 4\nCOMP\nU1\nDIP\nValue\n0 0 10 0 1 7\n0 0 10 0 1 7\n0 0 2 2 2\n')
    for i in range(count):
        data.extend(f'CP\n{i % 500 * 100} {i // 500 * 100} 60 60 1 20 1 13\n{i+1}\n'.encode())
    data.extend(b'ENDCOMP\nFT\n0 -100 100 -100 12 1 1\n')
    if labels:
        data.extend(b'FS\n24800 19800 150 0 10 7\nV54 TEST\nFS\n24000 20000 120 17 10 7\nPCB\n')
    return bytes(data) + b'ENDPCB\n'


def samples():
    yield 'v48/inputs/blank.PCB', tracks(1, 500, 1024**2)
    yield 'v48/inputs/grid.PCB', tracks(5000, 100)
    yield 'v48/inputs/max.PCB', tracks(199999, 500)
    for count, size in ((1, 200000), (500, 10), (20000, 10)):
        yield f'v49/n{count}.NET', nets(count, size)
    for count in (5000, 199996):
        yield f'v50/p{count}.PCB', pads(count)
    yield 'v54/labels.PCB', pads(199994, labels=True)


def generate(folder=None):
    rows = {}
    for name, data in samples():
        rows[name] = [len(data), hashlib.sha256(data).hexdigest()]
        if folder is not None:
            target = folder / name
            target.parent.mkdir(parents=True, exist_ok=True)
            check_root(target.parent)
            with target.open('xb') as stream:
                stream.write(data)
    require(fingerprint(rows) == PIN, '合成板图或网表与原始固定基线不同')
    return rows


def original():
    rows = generate()
    for name, (size, digest) in rows.items():
        path = ORIGINAL / name
        require(sha(path) == digest and plain(path) == size, f'本地输入变化：{name}')
    return rows


def materialize(dest=None):
    for folder in (WORK.parent, WORK):
        check_root(folder.parent)
        folder.mkdir(exist_ok=True)
        check_root(folder)
    require(shutil.disk_usage(WORK).free > 2**31 + 64 * 1024**2, '保留 2 GiB 后空间不足')
    if dest is not None:
        require(dest.parent == WORK and not os.path.lexists(dest), '拒绝覆盖已有槽或写出专用目录')
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        tree = Path(temp) / 'inputs'
        tree.mkdir()
        rows = generate(tree)
        require({p.relative_to(tree).as_posix(): [plain(p), sha(p)] for p in walk(tree)} == rows,
                '独立生成结果不完整')
        if dest is not None:
            publish(tree, dest)
        return rows


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('audit', 'drill', 'create'))
    args = parser.parse_args()
    if args.action == 'audit':
        files = original()
    else:
        files = materialize(WORK / 'synthetic-boards' if args.action == 'create' else None)
    print('合成板图与网表', len(files), '项', sum(v[0] for v in files.values()), '字节，索引', fingerprint(files))
