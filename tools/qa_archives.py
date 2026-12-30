"""从已有压缩包核验旧脚本与交付物，按批恢复到新目录；不执行历史代码，不代替原位审计。"""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import WORK
from history_audit import ASSETS, DEPLOYED, LOCAL, PACKAGES, ROOT, deployment, fingerprint, sha
from pve_offline import ARCHIVE, check_root, plain, publish, require, restore, verify, walk
from pve_recovery import REFERENCE, duplicates

SCRIPTS = '0da7f2d106f4af1f2ed4605211f8e641368186f59ed9a07905ebcfe38be8411e'
PLAN = '707ae50e7c68c3f7db02eac9ed7e0c911a1e0d6e59c4a97d5d7922477e7f56f0'
BASE = LOCAL / 'priority-one'
QT = ('qtbase-everywhere-src-6.12.0.tar.xz', 'qtsvg-everywhere-src-6.12.0.tar.xz')


def scripts(z):
    rows, observed = verify(z)
    common = duplicates(z, rows, observed)
    files = {}
    for batch, names in observed.items():
        if batch == REFERENCE:
            continue
        for name in ('orcad/orcad-server.js', 'orcad/out/cli/index.js'):
            if name in names and f'{batch}/{name}' not in common:
                value = rows[batch][name]
                files[f'build/pve30/{batch}/{name}'] = [z.getinfo(value).file_size, value]
    require(fingerprint(files) == SCRIPTS, '脚本版本或原批次不符')
    return files


def script_view(action, batch=None):
    check_root(ARCHIVE.parent)
    require(plain(ARCHIVE) == 240404709, '运行归档长度不符')
    with zipfile.ZipFile(ARCHIVE) as z:
        files = scripts(z)
        groups = {}
        for key, (_, value) in files.items():
            name, rel = key.removeprefix('build/pve30/').split('/', 1)
            groups.setdefault(name, {})[rel] = value
        if action == 'restore':
            require(batch in groups, '没有该批归档脚本')
            restore(z, groups[batch], WORK / ('scripts-' + batch))
        elif action == 'drill':
            check_root(WORK)
            for name, items in groups.items():
                with tempfile.TemporaryDirectory(dir=WORK) as tmp:
                    restore(z, items, Path(tmp) / name)
            print('隔离恢复差异脚本', len(files), '项通过，未执行脚本')
        print('脚本归档', len(groups), '批', len(files), '项', len({v for _, v in files.values()}), '种内容')
        return files


def outer_files(base):
    # 每批固定一份独立发行包。两种 Qt 附件已验证逐字节相同，归档视图只读取末批各一份。
    rows, paths, seen = {}, {}, {}
    for slot in PACKAGES:
        folder = base / slot / 'artifacts'
        check_root(folder)
        archive, = folder.glob('*.zip')
        for name in (archive.name, 'package-result.json', 'SHA256SUMS.txt', 'windeployqt.log', *QT):
            path = (base / 'alpha14h' / 'artifacts' if name in QT else folder) / name
            if path not in seen:
                seen[path] = [plain(path), sha(path)]
            key = f'{slot}/artifacts/{name}'
            rows[key], paths[key] = seen[path], path
    require(fingerprint(rows) == ASSETS, '外层回执、附件或发行包不符')
    return rows, paths


def bundle_index(base):
    outer, paths = outer_files(base)
    rows = outer.copy()
    for key, path in paths.items():
        if path.suffix != '.zip':
            continue
        prefix = key.removesuffix(path.name)
        result = json.loads(paths[prefix + 'package-result.json'].read_bytes())
        with zipfile.ZipFile(path) as z:
            require(len(set(z.namelist())) == len(z.namelist()) == result['package_files'] == 122
                    and result['zip_sha256'] == outer[key][1], '交付成员或批次不符')
            for item in z.infolist():
                require(item.filename.startswith(path.stem + '/'), '部署根目录不符')
                with z.open(item) as stream:
                    rows[prefix + item.filename] = [item.file_size, hashlib.file_digest(stream, 'sha256').hexdigest()]
        for name, field in [('pt-renew.exe', 'executable_sha256'), ('release-build.json', 'build_receipt_sha256')]:
            require(rows[prefix + path.stem + '/' + name][1] == result[field], '构建身份不符')
    require(fingerprint(rows) == DEPLOYED, '交付包还原后与原部署身份不同')
    return rows, paths


@contextmanager
def archived_member(name):
    """为退役工作树的历史引用只读打开对应批次成员，不从其他同版本候选回退。"""
    rel = name.removeprefix('.local-analysis/priority-one/')
    slot, group, root, member = rel.split('/', 3)
    require(rel != name and slot in PACKAGES and group == 'artifacts' and member in ('pt-renew.exe', 'release-build.json'),
            '不是归档的程序或回执')
    path = BASE / slot / group / (root + '.zip')
    require(path.parent == BASE / slot / group and root == path.stem and root.startswith('pt-renew-v')
            and '\\' not in root and ':' not in root, '归档引用越界')
    check_root(path.parent)
    plain(path)
    with zipfile.ZipFile(path) as z:
        key = root + '/' + member
        require(z.namelist().count(key) == 1 and z.getinfo(key).file_size < 2**20, '引用成员不唯一或过大')
        with z.open(key) as stream:
            yield stream


def extract(slot, rows, paths, dest=None):
    require(slot in PACKAGES, '未知交付批次')
    check_root(WORK)
    require(dest is None or (dest == WORK / ('delivery-' + slot) and not os.path.lexists(dest)), '拒绝覆盖或越界发布')
    prefix = f'{slot}/artifacts/'
    files = {k.removeprefix(prefix): v for k, v in rows.items() if k.startswith(prefix)}
    require(shutil.disk_usage(WORK).free > 2**31 + sum(n for n, _ in files.values()) + 16 * 1024**2, '恢复空间不足')
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        folder = Path(tmp) / 'artifacts'
        folder.mkdir()
        for name in files:
            if prefix + name in paths:
                with paths[prefix + name].open('rb') as src, (folder / name).open('xb') as out:
                    shutil.copyfileobj(src, out)
        archive, = folder.glob('*.zip')
        require(sha(archive) == files[archive.name][1], '复制期间发行包变化')
        with zipfile.ZipFile(archive) as z:
            deployment(z, {k: v for k, v in files.items() if k.startswith(archive.stem + '/')}, folder)
        require({p.relative_to(folder).as_posix(): [plain(p), sha(p)] for p in walk(folder)} == files,
                '独立交付恢复不完整')
        if dest is not None:
            publish(folder, dest)


def originals(files):
    from history_audit import deliveries
    plan = LOCAL / 'pve-migration/retire-plan.json'
    require(sha(plan) == PLAN, '原保护清单变化')
    pins = json.loads(plan.read_bytes())['protected']
    require(all(pins.get(k) == v for k, (_, v) in files.items()), '脚本与原保护集不符')
    require(all(sha(ROOT / k) == v for k, v in pins.items()), '保护原件缺失或被替换')
    print('原位保护', len(pins), '项，含消费标记', sum(k.endswith('.once') for k in pins))
    deliveries()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['audit', 'drill', 'restore', 'originals'])
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--batch', help='指定原始脚本批次，只恢复该批差异脚本')
    group.add_argument('--slot', choices=PACKAGES, help='恢复一批完整历史交付材料')
    args = parser.parse_args()
    if (args.action == 'restore') != (args.slot is not None or args.batch is not None):
        parser.error('仅 restore 需要且必须指定批次')
    if not args.slot:
        files = script_view(args.action, args.batch)
        if args.action == 'originals':
            originals(files)
            return
        if args.batch is not None:
            return
    rows, paths = bundle_index(BASE)
    members = [h for k, (_, h) in rows.items() if k not in paths]
    print('交付归档', len(members), '个部署成员', len(set(members)), '种内容，外层', len(paths), '项来自', len(set(paths.values())), '份文件')
    if args.action == 'restore':
        extract(args.slot, rows, paths, WORK / ('delivery-' + args.slot))
    elif args.action == 'drill':
        for slot in PACKAGES:
            extract(slot, rows, paths)
        print('独立交付恢复 640 项通过，未执行程序')


if __name__ == '__main__':
    main()
