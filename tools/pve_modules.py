"""PVE 第三阶段：按固定文件清单封存、核验和离线复原 pnpm 依赖。无删除或现场入口。"""
import argparse
from collections import Counter, defaultdict
from contextlib import ExitStack
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from pve_offline import ARCHIVE, SOURCE, WORK, check_root, digest, plain, publish, require, verify
from pve_source_check import BASE, MANIFEST, verify_inputs
from guest_runtime import TOOLS

REPO = SOURCE / 'src'
MODULES = REPO / 'node_modules'
KIT = WORK / 'modules.zip'
PIN = '772551f52fb92c00ce30cac5dda19cb966cafd6f3b830029f4bbaf0c275f3008'
# 原工作树内另有八个入口指向顶层 pnpm 目录，不能只保留 CLI 解析器与策略编译依赖。
WORKSPACE = {'node-addon-api@8.9.2', '@types+node@18.19.130', 'proper-lockfile@4.1.2',
             'tsx@4.23.15', 'typescript@7.0.2', 'vitest@5.1.0_patch_hash=957_abbeeeafb0271a550680ad4a01db3058'}
ENTRIES = {'acorn', 'eslint-scope', 'esrecurse', 'estraverse', 'esbuild', '@esbuild/win32-x64',
           'semver', 'smol-toml', 'zod'}
LOCAL = {'src/packages/process-host', 'native/windows-notifications', 'native/windows-registry',
         'native/windows-security'}


def encode(index):
    return json.dumps(index, sort_keys=True, separators=(',', ':')).encode('ascii')


def checked(raw):
    require(hashlib.sha256(raw).hexdigest() == PIN, '依赖文件、目录或链接与迁移前清单不符')
    return json.loads(raw)


def inventory(root):
    check_root(root)
    files, folders, links = {}, [], {}
    physical, counts = {}, Counter()

    def visit(folder):
        for f in folder.iterdir():
            s = f.lstat()
            name = f.relative_to(root).as_posix()
            attrs = getattr(s, 'st_file_attributes', 0)
            if stat.S_ISLNK(s.st_mode) or attrs & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                require(stat.S_ISLNK(s.st_mode) and (os.name != 'nt' or attrs & stat.FILE_ATTRIBUTE_DIRECTORY),
                        f'不是目录符号链接：{name}')
                links[name] = os.readlink(f)
            elif stat.S_ISDIR(s.st_mode):
                folders.append(name)
                visit(f)
            else:
                require(stat.S_ISREG(s.st_mode), f'不是普通文件：{name}')
                key = s.st_dev, s.st_ino
                counts[key] += 1
                if key not in physical:
                    physical[key] = s.st_nlink, digest(f)
                files[name] = [s.st_size, physical[key][1]]

    visit(root)
    require(all(physical[k][0] == n for k, n in counts.items()), '依赖存在目录外硬链接')
    return [files, sorted(folders), links]


def target(name, text, folders):
    require(not os.path.isabs(text) and ':' not in text, f'不是相对链接：{name}')
    path = Path(os.path.normpath(Path('node_modules') / Path(name).parent / text)).as_posix()
    if path in LOCAL:
        return None
    require(path.startswith('node_modules/.pnpm/') and path.removeprefix('node_modules/') in folders,
            f'链接越界或缺失：{name}')
    return path.split('/')[2]


def slim(index):
    files, dirs, links = index
    folders = set(dirs)
    targets = {name: target(name, text, folders) for name, text in links.items()}
    edges = defaultdict(set)
    for name, dest in targets.items():
        if name.startswith('.pnpm/') and dest:
            edges[name.split('/')[1]].add(dest)
    keep = WORKSPACE | {targets[name] for name in ENTRIES}
    while more := set().union(*(edges[v] for v in keep)) - keep:
        keep.update(more)
    require(all('.pnpm/' + v in folders for v in keep), '缺少工作区依赖')

    def retained(name):
        return name.startswith('.pnpm/') and name.split('/')[1] in keep

    kept_links = {k: v for k, v in links.items() if retained(k) or
                  (not k.startswith('.pnpm/') and (targets[k] is None or targets[k] in keep))}
    kept_dirs = {d for d in dirs if retained(d)} | {'.pnpm'}
    for key in kept_links:
        kept_dirs.update(p.as_posix() for p in Path(key).parents if p != Path('.'))
    return [{k: v for k, v in files.items() if retained(k)}, sorted(kept_dirs), kept_links]


def room(folder, size):
    require(shutil.disk_usage(folder).free > 2**31 + size, '保留 2 GiB 后空间不足')


def sources(stack, index):
    # 内容相同的文件只存一次。上阶段运行包及固定 Bun 原料不再复制进新包。
    verify_inputs(BASE, MANIFEST)
    plain(ARCHIVE)
    prior = stack.enter_context(zipfile.ZipFile(ARCHIVE))
    verify(prior)
    bun = stack.enter_context(zipfile.ZipFile(BASE / 'bun.zip'))
    _, member, _, bun_sha = TOOLS['bun']
    retained = {h: k for k, (_, h) in slim(index)[0].items()}
    objects = {h: k for k, (_, h) in index[0].items()}
    external = {h: (prior, h) for h in objects.keys() & set(prior.namelist())}
    external[bun_sha] = (bun, member)
    stored = {h: k for h, k in objects.items() if h not in retained and h not in external}
    return retained, external, stored


def verify_kit(stack, path):
    require(plain(path) < 2**31, '依赖归档超长')
    z = stack.enter_context(zipfile.ZipFile(path))
    require(z.getinfo('index.json').file_size <= 12 * 1024**2, '依赖清单过大')
    index = checked(z.read('index.json'))
    retained, external, stored = sources(stack, index)
    require(len(z.namelist()) == len(stored) + 1 and set(z.namelist()) == set(stored) | {'index.json'},
            '归档成员有增删或重复')
    packed = {h: (z, h) for h in stored}
    packed.update(external)
    lengths = {h: size for size, h in index[0].values()}
    for h, (archive, key) in packed.items():
        require(archive.getinfo(key).file_size == lengths[h], f'文件大小不符：{key}')
        with archive.open(key) as stream:
            require(hashlib.file_digest(stream, 'sha256').hexdigest() == h, f'文件摘要不符：{key}')
    return index, retained, packed


def pack():
    require(not os.path.lexists(KIT), '已有归档，拒绝覆盖')
    index = checked(encode(inventory(MODULES)))
    with ExitStack() as stack:
        _, _, stored = sources(stack, index)
    room(WORK, 2**31)
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        archive = Path(tmp) / 'modules.zip'
        with zipfile.ZipFile(archive, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=5) as z:
            z.writestr('index.json', encode(index))
            for h, key in sorted(stored.items()):
                z.write(MODULES / key, h)
        with ExitStack() as stack:
            verify_kit(stack, archive)
        publish(archive, KIT)
    print('依赖归档读回通过，新增内容数、字节、摘要：', len(stored), plain(KIT), digest(KIT))


def materialize(root, index, retained, packed):
    # 临时目录先写完普通文件，最后创建链接。绝不通过链接还原内容。
    check_root(root.parent)
    require(not os.path.lexists(root), '还原目标必须是新目录')
    files, dirs, links = index
    folders = set(dirs)
    for key, value in links.items():
        if target(key, value, folders) is None:
            check_root(Path(os.path.normpath(root / Path(key).parent / value)))
    root.mkdir()
    for name in dirs:
        (root / name).mkdir()
    for name, (_, h) in files.items():
        if h in retained:
            stream = (MODULES / retained[h]).open('rb')
        else:
            z, key = packed[h]
            stream = z.open(key)
        with stream, (root / name).open('xb') as dest:
            shutil.copyfileobj(stream, dest)
    for name, text in links.items():
        (root / name).symlink_to(text, target_is_directory=True)
    require(inventory(root) == index, '还原依赖文件、目录或相对链接不一致')


def delta(full, current):
    files, dirs, links = full
    present, parents, symlinks = current
    require(present.items() <= files.items() and symlinks.items() <= links.items()
            and set(parents) <= set(dirs), '拒绝替换已有文件、链接或目录')
    missing = (files.keys() - present.keys()) | (set(dirs) - set(parents)) | (links.keys() - symlinks.keys())
    return sorted(n for n in missing if Path(n).parent.as_posix() not in missing)


def refill(root, staged, full):
    require(inventory(staged) == full, '拒绝使用未验证的暂存目录')
    pending = delta(full, inventory(root))
    for key in pending:
        check_root((root / key).parent)
        publish(staged / key, root / key)
    require(inventory(root) == full, '补回后依赖树不一致')
    return len(pending)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('pack', 'audit', 'drill', 'refill'))
    args = parser.parse_args()
    require(os.name == 'nt', '仅适用于已核验的 Windows 本地工作区')
    check_root(WORK)
    if args.action == 'pack':
        pack()
        return
    with ExitStack() as stack:
        index, retained, packed = verify_kit(stack, KIT)
        reduced = slim(index)
        current = inventory(MODULES)
        delta(index, current)
        delta(current, reduced)
        if current not in (index, reduced):
            require(args.action == 'refill', '依赖处于部分补回状态，不能作为通过依据')
        for name in LOCAL:
            check_root(REPO / name)
        state = '原树' if current == index else '精简树' if current == reduced else '补回中'
        print('依赖树核验通过：', state, '文件、目录、链接：', list(map(len, current)),
              '精简目标：', list(map(len, reduced)))
        if args.action == 'drill' or (args.action == 'refill' and current != index):
            room(WORK, 3 * 1024**3)
            with tempfile.TemporaryDirectory(dir=WORK) as tmp:
                trial = Path(tmp)
                for name in LOCAL:
                    (trial / name).mkdir(parents=True)
                staged = trial / 'node_modules'
                materialize(staged, index, retained, packed)
                print('完整依赖隔离还原通过：', list(map(len, index)), '未启动第三方程序')
                if args.action == 'refill':
                    print('补回的顶层缺项：', refill(MODULES, staged, index))


if __name__ == '__main__':
    main()
