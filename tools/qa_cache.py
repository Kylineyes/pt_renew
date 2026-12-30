"""固定历史构建缓存的原位核对和可逆 NTFS 压缩。无删除、覆盖或递归压缩入口。"""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import GENERATED, WORK
from history_audit import LOCAL, fingerprint, sha
from pve_offline import ROOT, check_root, plain, require, walk
from storage_report import windows_allocator

PARITY = ('release', 'parity-alpha')
OBJECTS = (*PARITY, 'acceptance-fixed', 'acceptance-reason', 'priority-one/product')
CONFIGS = (*OBJECTS, 'ex030-startup', 'ex030-target', 'ex030-publication', 'ex030-isolated', 'ex030-reentry',
           'router150/alpha', 'router150/dev', 'router150/driver', 'router150/fix/alpha', 'router150/fix/dev')
INDEX = '0a788da7e63d9b3f91a539b213e4c86a0e316cdef8813379591ba32122d868e2'
PROTECTED = '8f3c974f3d1bad4ed57bd802888a0840917e558ff055a66bc1a8d8719932df06'
COHORT = '3df5a7d0f71ee4b2f3713b7110474ba654e4ea5de5f9aa804f0bf82efdbdf0a9'
COMPACT = Path('C:/Windows/System32/compact.exe')
COMPRESSED = 0x800


def protected():
    files = set()
    for name in ('silk165/rotation.json', 'retire-history-164/plan.json', 'pve-migration/retire-plan.json'):
        path = LOCAL / name
        check_root(path.parent)
        require(plain(path) < 16 * 1024**2, '保护清单过大')
        files.update(ROOT / key for key in json.loads(path.read_bytes())['protected'])
    path = LOCAL / f'priority-one/h2/readiness/cohort-{COHORT}.json'
    require(sha(path) == COHORT, '现场冻结清单变化')
    files.update(Path(key) for key in json.loads(path.read_bytes())['files'])
    require(fingerprint(sorted(p.relative_to(ROOT).as_posix() for p in files)) == PROTECTED, '保护路径集合变化')
    return files


def category(slot, relative):
    if slot not in CONFIGS or any(part in ('', '.', '..') for part in relative.split('/')):
        return None
    if relative == 'CMakeFiles/CMakeConfigureLog.yaml':
        return '配置日志'
    if GENERATED.fullmatch(relative):
        return '生成缓存'
    if slot in PARITY and relative in ('pt_core.lib', 'pt_geometry.lib', 'pt_ui.lib'):
        return '静态库'
    if slot in OBJECTS and re.fullmatch(r'CMakeFiles/pt[\w-]+\.dir/(?:[\w.-]+/)*[\w.-]+\.obj', relative):
        return '目标文件'
    return None


def owner(folder, source):
    check_root(folder)
    path = folder / 'CMakeCache.txt'
    plain(path)
    lines = set(path.read_text(encoding='utf8').casefold().splitlines())
    require('cmake_home_directory:internal=' + source.as_posix().casefold() in lines and
            'cmake_cachefile_dir:internal=' + folder.as_posix().casefold() in lines, f'构建根不符：{folder}')


def inspect(path, allocation):
    size = plain(path)
    st = path.lstat()
    require(st.st_file_attributes in (32, 32 | COMPRESSED) and st.st_ino, f'属性或身份异常：{path}')
    return [size, sha(path), st.st_ino, st.st_mtime_ns, bool(st.st_file_attributes & COMPRESSED), allocation(path, st)]


def inventory(allocation):
    blocked = protected()
    old = LOCAL / 'acceptance-wave/old-parent-build-cleanup.json'
    require(sha(old) == '733095ee1c4d0230b2d05f44b3a410b8c11c04aa4eb2a2bc6cbcdd989c61d08c', '早期清单变化')
    prior = {(Path(item['path']), item['sha256']) for item in json.loads(old.read_bytes())['files']}
    rows, groups = {}, {}
    for slot in CONFIGS:
        folder = ROOT / 'build' / slot
        owner(folder, LOCAL / 'router150' if slot == 'router150/driver' else ROOT)
        for path in walk(folder):
            kind = category(slot, path.relative_to(folder).as_posix())
            if not kind or plain(path) < 16 * 1024:
                continue
            require(path not in blocked, f'与保护集相交：{path}')
            row = inspect(path, allocation)
            if (path, row[1]) in prior:
                continue
            key = path.relative_to(ROOT).as_posix()
            rows[key], groups[key] = row, kind
    require(fingerprint({k: v[:2] for k, v in rows.items()}) == INDEX, '固定缓存文件集合或内容变化')
    return rows, groups


def development(allocation):
    import pve_modules as modules
    import qa_fixtures as fixtures

    blocked = protected()
    rows, groups = {}, {}

    def add(path, group):
        check_root(path.parent)
        require(path not in blocked, f'与保护集相交：{path}')
        key = path.relative_to(ROOT).as_posix()
        groups[key] = group
        rows[key] = inspect(path, allocation)

    tree = modules.inventory(modules.MODULES)
    require(fingerprint(tree) == '090298c0a016b5461ef8155e9d3b93eac94b1a098deeb8e329cdc65caa803768',
            '必须是已验收的精简依赖树')
    for name, (size, _) in tree[0].items():
        path = modules.MODULES / name
        if size >= 32768 and path.lstat().st_nlink == 1:
            add(path, '第三方依赖')
    require(fingerprint({k: v[:2] for k, v in rows.items()}) ==
            '2777070e846a534c0a7e6099c3fa061420d37c5ab5fa22f3ec340caf6597ac27', '依赖候选变化')
    build = modules.REPO / '.build/windows-security/x64/gyp/build/Release'
    check_root(build)
    for path in walk(build):
        if path.suffix in ('.obj', '.iobj', '.pdb') and plain(path) > 65536:
            add(path, '第三方中间件')
    require(fingerprint({k: v[:2] for k, v in rows.items() if groups[k] == '第三方中间件'}) ==
            'd9f6640b14d3e588af54fe268feececd36749dd89b50fd62ab4f2cb5fba44c95', '中间件候选变化')
    for name, expected in fixtures.original().items():
        path = fixtures.ORIGINAL / name
        add(path, '合成样板')
        require(rows[path.relative_to(ROOT).as_posix()][:2] == expected, '合成样板已变化')
    return rows, groups


def idle():
    require(not subprocess.check_output(['git', '-C', ROOT, 'ls-files', '--', 'build', '.local-analysis/priority-one']),
            '存在受控构建或本地测试文件')
    script = r'''$ErrorActionPreference='Stop'; $busy=Get-CimInstance Win32_Process | Where-Object {
        $_.ProcessId -notin @($PID,OWNER) -and ($_.Name -match '^(pt-.*|ninja|cl|link|cmake|msbuild|ctest|moc|compact|lib|esbuild|orcad|pnpm|bun)\.exe$' -or
        $_.ExecutablePath -like '*\pt_renew\build\*' -or $_.CommandLine -match 'build[/\\](release|parity-alpha|acceptance-|priority-one|ex030-|router150|pve30)|\.local-analysis[/\\]priority-one|qa_(cache|fixtures)\.py|pve_\w+\.py|ex030_provider[/\\]')
    }; if ($busy) { $busy | Select-Object Name,ProcessId; exit 1 }'''
    subprocess.run(['pwsh', '-NoProfile', '-NonInteractive', '-Command', script.replace('OWNER', str(os.getpid()))],
                   timeout=60, check=True)


def compact(paths, compress):
    require(all(p.is_absolute() and not set('*?') & set(str(p)) for p in paths), '拒绝不明确的目标')
    subprocess.run([COMPACT, '/C' if compress else '/U', '/Q', *paths], check=True, timeout=90,
                   stdout=subprocess.DEVNULL)


def verify_change(before, after, compress):
    require(before[:4] == after[:4] and after[4] == compress, '内容、文件身份、修改时间或压缩状态不符')


def drill(rows, groups, allocation):
    check_root(WORK)
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        for kind in sorted(set(groups.values())):
            key = max((k for k in rows if groups[k] == kind), key=lambda k: rows[k][0])
            dest = Path(temp) / Path(key).name
            with (ROOT / key).open('rb') as src, dest.open('xb') as out:
                shutil.copyfileobj(src, out)
            first = inspect(dest, allocation)
            require(first[:2] == rows[key][:2] and not first[4], '独立副本不符')
            for flag in (True, False):
                compact([dest], flag)
                verify_change(first, inspect(dest, allocation), flag)
            print(kind, '独立副本压缩和解压通过')


def apply(rows, state, compress, allocation, scan=inventory):
    require(state == fingerprint(rows), '预览状态已变化，拒绝操作')
    pending = sorted(k for k, v in rows.items() if v[4] != compress)
    if not pending:
        return
    idle()
    # 不给 compact 传目录、通配符或 /S。中断后先重新 audit，只处理尚未达到目标状态的项。
    for i in range(0, len(pending), 24):
        batch = pending[i:i+24]
        for key in batch:
            require(inspect(ROOT / key, allocation) == rows[key], f'操作前文件变化：{key}')
        compact([ROOT / k for k in batch], compress)
        for key in batch:
            verify_change(rows[key], inspect(ROOT / key, allocation), compress)
    after, groups = scan(allocation)
    for key in rows:
        verify_change(rows[key], after[key], compress)
    print('操作文件', len(pending), '分配字节净减', sum(rows[k][-1] - after[k][-1] for k in rows))
    report(after, groups)


def report(rows, groups):
    print('类别', dict(Counter(groups.values())), '共', len(rows), '已压缩', sum(v[4] for v in rows.values()))
    print('分配字节', sum(v[-1] for v in rows.values()), '逻辑字节', sum(v[0] for v in rows.values()))
    print('身份与修改时间', fingerprint({k: v[2:4] for k, v in rows.items()}))
    print('状态摘要', fingerprint(rows))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('audit', 'drill', 'compress', 'expand'))
    parser.add_argument('--development', action='store_true', help='只处理固定第三方开发缓存及可再生的大板输入')
    parser.add_argument('--state', help='原位操作必须提供刚核验的完整状态摘要')
    args = parser.parse_args()
    require(os.name == 'nt', '只支持项目 Windows 环境')
    require(bool(args.state) == (args.action in ('compress', 'expand')), '仅原位操作需要 --state')
    allocation = windows_allocator()
    scan = development if args.development else inventory
    rows, groups = scan(allocation)
    report(rows, groups)
    if args.action != 'audit':
        require(shutil.disk_usage(ROOT).free > 2**31 + sum(v[0] for v in rows.values()), '独立操作空间不足')
        if args.action == 'drill':
            drill(rows, groups, allocation)
        else:
            apply(rows, args.state, args.action == 'compress', allocation, scan)


if __name__ == '__main__':
    main()
