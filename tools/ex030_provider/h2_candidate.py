"""EX-030 同批候选字节复核；只读，不导入历史脚本，不启动、占槽或放行动作。"""

import argparse
import ast
import hashlib
import json
import os
import re
import stat
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WAVE = ROOT / '.local-analysis/acceptance-wave'
EVIDENCE = WAVE / 'ex030-orca/pve/p2/transition/candidate'
OUTPUT = ROOT / 'build/ex030-h2-transition'
QT = Path.home() / 'scoop/apps/qt6-msvc/current'
ORIGINAL = Path.home() / ('orca/workspaces/pt_renew/review-tools-20261210/'
                          '.local-analysis/isolated-acceptance/ex030-reentry-host')
CUTOFF = '3d2a4af114709a85f519a789c003a66cdf076a95'
SCOPES = ('src', 'tests', 'CMakeLists.txt')
LIBRARIES = ('pt_ui.lib', 'pt_geometry.lib', 'pt_core.lib')
HISTORY = {
    'ex030-h2-current': (
        'a7a9d331646c08b47a1930b462a03d9dca3094d4', 'ex030-startup',
        '30ac8f8878ee19217f27ae8d59da5deca3e08149b1ce85d87588a54bc7721d21',
        'b07ba9dd4743a263ff5975c9be92c79a59232c23c4f95a27b719538151359a84',
        21, '718e4cf2d909a2c4eb9bc5647986beb1f828cedd80b88e0d48f477054087f26a',
    ),
    'ex030-target': (
        '8c7b0ce3d167a6e9197c63e16da8cbf2b7f33ac3', 'ex030-target',
        '8a844fadd8d175c26b96d61ba63e47ad9a322cc9e7a076688e031a017b184c19',
        '72ff0da9db9f526903d69f4f986f7eb928905c6f816aa7a4c9ba275aefb9ef5d',
        22, 'a7e723d52f54d33596874a00429887c2b5bff12d74eb3d5392c001538a7f14ca',
    ),
}
OLD_VISIBLE = '251b09655960538240cb057e639aa545afcf34ca3d5c11e8458550fd2faba6ba'
VISIBLE_PINS = {
    'h2_launcher.py': 'f2f4763f822f7b2a823ea52b155be71ae3ac600544ac6776d78bc827993a5346',
    'h2_guarded_launcher.py': '8afecda32cca2b383c323b8a368a0eb8c5cd5e6150c12b104520fec67e825fe4',
    'h2_session.py': '271bec5d782267edf8325e87e2d654893579798898109c2f8ac6d7c6d1bbfd45',
}
TARGET_LOG = 'acc0a75b8e932ecb48a4d2051db3a299d30a6a5066eef15a162dbdf732e0758c'
VISIBLE_MANIFEST = '96497cbeedf9e92a7fcd6ea30bb27ee7f4646ca5949228316d5aea90536b382c'
VISIBLE_DRIVER = '426c9edcf34943d377b08ab9fca87e67b1599669d19e0bc0dcf9e4d4ea71c250'
EXPECTED_SLOT = {'continuation-consumed.json', 'created.json', 'events.jsonl', 'exit.json',
                 'expected-continuation.json', 'holder-created.json', 'holder-exit.json',
                 'holder-self.json', 'holder.log', 'plan.json', 'target.log'}
REMAINING = ['未核准与新映像同批的可见启动器及适配器；没有新离线槽或结果',
             '业务放弃后控制窗自然取得前景、同一身份双读和单次投递边界尚需独立实测',
             '可见 H2 尚需重新确认空闲、专用新槽和有效授权；前 5 分钟准备，末 7 分钟收尾，单次总预算 25 分钟']


class Reject(ValueError):
    """清单、身份或内容不符。"""


def require(ok, reason):
    if not ok:
        raise Reject(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def identity(data):
    return [len(data), sha(data)]


def read(path):
    """读取普通文件；检查最终文件类型及读前后身份。"""
    before = path.lstat()
    require(stat.S_ISREG(before.st_mode) and not (
        getattr(before, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT),
        f'非普通文件：{path}')
    data = path.read_bytes()
    after = path.lstat()
    fields = ('st_dev', 'st_ino', 'st_mode', 'st_size', 'st_mtime_ns', 'st_ctime_ns')
    require(len(data) == before.st_size and all(getattr(before, k) == getattr(after, k)
                                                 for k in fields), f'读取期间变化：{path}')
    return data


def pinned(path, expected):
    data = read(path)
    require(sha(data) == expected, f'摘要不符：{path}')
    return data


def pairs(items):
    result = {}
    for key, value in items:
        require(key not in result, f'JSON 重复键：{key}')
        result[key] = value
    return result


def parse(data):
    return json.loads(data, object_pairs_hook=pairs)


def git(*args):
    env = dict(os.environ, GIT_NO_LAZY_FETCH='1', GIT_TERMINAL_PROMPT='0')
    return subprocess.check_output(['git', '--no-optional-locks', '-c', 'core.fsmonitor=false', *args],
                                   cwd=ROOT, env=env)


def blob_sha(data):
    return hashlib.sha1(f'blob {len(data)}\0'.encode() + data).hexdigest()


def scope(rev):
    head = git('rev-parse', 'HEAD').decode().strip()
    require(not git('diff', '--no-ext-diff', '--no-textconv', '--name-only', rev, '--', *SCOPES),
            '当前 src/tests/根 CMake 偏离指定检出')
    require(not git('ls-files', '--others', '--exclude-standard', '-z', '--', *SCOPES),
            '源码或测试出现未登记文件')
    result = {}
    for row in git('ls-tree', '-rz', rev, '--', *SCOPES).split(b'\0')[:-1]:
        meta, name = row.split(b'\t', 1)
        mode, kind, digest = meta.decode().split()
        rel = name.decode('utf8')
        require(kind == 'blob' and mode in ('100644', '100755'), f'不支持的 Git 条目：{rel}')
        path = ROOT / rel
        require(path.resolve() == path, f'源码路径存在替换：{rel}')
        data = read(path)
        eol_text = path.suffix in ('.cpp', '.h', '.in', '.js', '.py', '.txt', '.cmake')
        require(blob_sha(data) == digest or (eol_text and b'\n' not in data.replace(b'\r\n', b'')
                and blob_sha(data.replace(b'\r\n', b'\n')) == digest), f'工作树字节偏离 Git：{rel}')
        result[rel] = identity(data)
    require('CMakeLists.txt' in result and all(any(n.startswith(s + '/') for n in result)
                                              for s in ('src', 'tests')), 'Git 范围不完整')
    require({p.relative_to(ROOT).as_posix() for p in (ROOT / 'src').rglob('*') if not p.is_dir()}
            == {n for n in result if n.startswith('src/')}, 'src 存在额外输入')
    return {'head': head, 'reference': rev, 'files': result}


def constants(data, names):
    """只读抽取顶层常量；不执行 Python 启动器里的任何代码。"""
    found = {}
    for node in ast.parse(data).body:
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) and target.id in names:
                    require(target.id not in found, f'常量重复：{target.id}')
                    found[target.id] = ast.literal_eval(node.value)
    require(set(found) == set(names), '缺少启动器／适配器绑定常量')
    return found


def slot_binding(base, host, frozen_hash, launcher_hash, reviewed):
    slot = base / 'offscreen/live/modal-followup/offscreen-only'
    require({p.name for p in slot.iterdir()} == EXPECTED_SLOT, f'旧槽文件集合不符：{base.name}')
    raw = {p.name: read(p) for p in slot.iterdir()}
    records = {name: parse(data) for name, data in raw.items() if name.endswith('.json')}
    plan = records['plan.json']
    require(plan['mode'] == 'offline' and plan['dispatch'] == 'offscreen-only' and plan['frozen'] == {
        'manifest': frozen_hash, 'exe_sha256': host[2], 'launcher_sha256': launcher_hash}, '离线计划绑定不符')
    holder, created = (records[k] for k in ('holder-created.json', 'created.json'))
    own = records['holder-self.json']
    require(holder['argv'] == [holder['exe'], '-I', '-S', '-B', str(base / 'offline.py'), 'holder'] and
            holder['exe_sha256'] == sha(read(Path(holder['exe']))), '原持有者启动器映像不符')
    require(created['exe'] == host[0] and created['exe_sha256'] == host[2] and
            created['argv'] == [host[0], 'H2', str(ORIGINAL / 'inputs'), str(slot)], '原宿主启动参数或映像不符')
    require(holder['token'] == own['token'] and holder['pid'] == own['actual']['pid'] and
            holder['birth_filetime'] == str(own['actual']['birth']) and holder['owner_pid'] == own['ppid'] and
            created['parent'] == own['actual'] and created['owner_pid'] == holder['pid'], '原持有者握手不符')
    for role, start, end in (('holder', holder, records['holder-exit.json']),
                             ('target', created, records['exit.json'])):
        require(start['role'] == role and start['slot'] == str(slot) and start['scene'] == 'offline' and
                start['dispatch'] == 'offscreen-only' and
                all(start[k] == end[k] for k in ('pid', 'owner_pid', 'birth_filetime', 'original_handle',
                                                'original_object', 'parent')) and
                all(type(end[k]) is int and end[k] == 0 for k in ('original_wait', 'returncode')),
                f'原创建／等待绑定不符：{role}')
    require(plan['start_ns'] <= holder['started'] < created['started'] < records['exit.json']['ended'] <
            records['holder-exit.json']['ended'] and created['started'] < plan['start_ns'] + 30_000_000_000,
            '原离线槽时序不符')
    events = raw['events.jsonl'].splitlines()
    summary = reviewed['result']
    require(summary['visible'] is False and summary['order']['platform'] == 'offscreen' and
            len(events) == summary['events'] == 32 and sha(raw['events.jsonl']) == summary['sha256'] and
            summary['chain'] == dict(target=created['pid'], holder=holder['pid'], original_wait=0),
            '历史事件／等待未与旧复核绑定')
    start = parse(events[0])
    token = records['expected-continuation.json']
    require(start['platform'] == 'offscreen' and start['offscreen_driver'] is True and
            start['pid'] == str(created['pid']) and start['birth'] == created['birth_filetime'] and
            raw['expected-continuation.json'] == raw['continuation-consumed.json'] and
            all(token[k] == start[k] for k in ('pid', 'birth', 'scenario')) and token['nonce'],
            '历史离线驱动或续行身份不符')
    result = parse(read(base / 'offscreen/result.json'))
    require(result['chain'] == summary['chain'] and result['result'] == summary['order'] and
            result['log_sha'] == summary['sha256'], '历史结果未绑定同槽事件')
    return {name: identity(data) for name, data in raw.items()}


def history(name, checkout):
    rev, product, freeze_sha, review_sha, count, image_sha = HISTORY[name]
    base = WAVE / name
    data = parse(pinned(base / 'frozen.json', freeze_sha))
    reviewed = parse(pinned(base / 'reviewed.json', review_sha))
    require(len(data['inputs']) == 69 and len(reviewed['scripts']) == count and
            parse(read(base / 'before.json')) == data['inputs'], f'冻结清单项数或构建前后不符：{name}')
    host = ROOT / ('build/ex030-h2-target' if name == 'ex030-target' else 'build/ex030-h2-current') / 'ex030-host.exe'
    require(data['host'] == [str(host), *identity(pinned(host, image_sha))], f'历史宿主不符：{name}')
    inputs = ORIGINAL / 'inputs'
    require({p.name for p in inputs.iterdir()} == {'A.PCB', 'B.PCB', 'C.PCB', 'A.NET'}, '四个合成输入集合不符')
    file_map, historic, eol = {}, [], []
    for entries in (data['inputs'], reviewed['scripts']):
        for path, expected in entries.items():
            p = Path(path)
            actual = read(p)
            if identity(actual) != expected:
                if name == 'ex030-h2-current' and p in (ROOT / 'src/ui/MainWindow.cpp',
                                                         ROOT / 'tests/MainWindowReentryTests.cpp'):
                    rel = p.relative_to(ROOT).as_posix()
                    actual_git = git('cat-file', 'blob', rev + ':' + rel)
                    require(expected in (identity(actual_git), identity(actual_git.replace(b'\n', b'\r\n'))),
                            f'历史源无法由旧 Git 对象复原：{rel}')
                    historic.append(rel)
                elif p in (ROOT / 'tools/audit_h2_geometry.py', ROOT / 'tests/test_audit_h2_geometry.py'):
                    obj = git('cat-file', 'blob', '91b6798dc97bacdc0c2cec58eecbe1f221f7d7af:' + p.relative_to(ROOT).as_posix())
                    require(actual == obj.replace(b'\n', b'\r\n') and expected == identity(obj), f'非审计挂接换行差：{p}')
                    eol.append(p.name)
                else:
                    raise Reject(f'冻结文件变化：{p}')
            file_map[path] = identity(actual)
    libpaths = [ROOT / 'build' / product / n for n in LIBRARIES]
    require(all(str(p) in data['inputs'] for p in libpaths) and all(str(p) in data['inputs'] for p in inputs.iterdir()),
            '缺少同目录三库或四个输入绑定')
    launcher = base / 'offline.py'
    launcher_sha = file_map[str(launcher)][1]
    require(constants(read(launcher), {'SHA'})['SHA'] == image_sha and
            constants(read(base / 'bridge/adapter.py'), {'HOST_SHA'})['HOST_SHA'] == image_sha,
            f'离线或桥接映像常量不符：{name}')
    slot = slot_binding(base, data['host'], freeze_sha, launcher_sha, reviewed)
    diff = git('diff', '--no-ext-diff', '--no-textconv', '--name-only', rev, checkout, '--', *SCOPES).decode().splitlines()
    return dict(revision=rev, drift=diff, historical_blobs=sorted(historic), audited_eol=sorted(eol),
                host=data['host'], inputs=len(data['inputs']), scripts=count, bindings=file_map,
                libraries={n.name: file_map[str(n)] for n in libpaths}, old_offline_slot=slot,
                old_offline_slot_reusable=False, offline_launcher_sha256=launcher_sha, approval=False)


def visible_origin():
    raw = pinned(ORIGINAL / 'live/manifest-after.json', VISIBLE_MANIFEST)
    manifest = parse(raw)
    driver = pinned(ORIGINAL / 'live/driver.py', VISIBLE_DRIVER)
    path = ORIGINAL.parents[2] / 'build/ex030-reentry-host/green-build/ex030-host.exe'
    image = pinned(path, OLD_VISIBLE)
    require(constants(driver, {'SHA'})['SHA'] == OLD_VISIBLE and
            manifest['candidate'] == {'bytes': len(image), 'sha256': OLD_VISIBLE}, '旧现场驱动未绑定旧映像')
    source = manifest['host_source']
    require(len(pinned(ORIGINAL / 'host.cpp', source['sha256'])) == source['bytes'] and
            set(manifest['inputs']) == {'A.PCB', 'B.PCB', 'C.PCB', 'A.NET'}, '旧可见源或输入集合不符')
    for name, row in manifest['inputs'].items():
        expected = row['expected']
        require(row['actual'] == expected and row['same'] is True and
                len(pinned(ORIGINAL / 'inputs' / name, expected['sha256'])) == expected['bytes'], '旧可见输入不符')
    return dict(image=[str(path), *identity(image)], manifest_sha256=VISIBLE_MANIFEST, driver_sha256=VISIBLE_DRIVER,
                historical_only=True, matches_candidate=False, authorized_to_launch=False)


def compiler_log(data):
    receipt = re.search(rb'(?ms)^\{\r?\n.*?^\}\r?$', data)
    require(receipt is not None, '缺少编译命令回执')
    args = parse(receipt[0])
    includes = re.findall(r'(?m)^(?:注意: 包含文件:|Note: including file:)\s+([A-Za-z]:[^\r\n]+)',
                          data[receipt.end():].decode('utf8', errors='replace'))
    paths = {Path(n) for n in includes}
    require(len(paths) > 100 and args['cp'] == [65001, 65001] and args['msvc'] == '14.44.35207',
            '编译器版本、双 UTF-8 或头文件集合不符')
    return args, paths


def snapshot():
    checkout = scope(CUTOFF)
    # 交付提交只改工具和文档。除工作树字节外也核对 HEAD 和索引，防止反向暂存伪装成基线。
    head = checkout['head']
    git('merge-base', '--is-ancestor', CUTOFF, head)
    for target in (head, '--cached'):
        require(not git('diff', '--no-ext-diff', '--no-textconv', '--name-only', CUTOFF, target, '--', *SCOPES),
                '已提交或暂存的保护输入偏离构建批次')
    histories = {name: history(name, CUTOFF) for name in HISTORY}
    require(histories['ex030-target']['drift'] == ['tests/test_exploration_docs.py'], '同批库基线不只文档测试漂移')
    visible = {}
    for name, digest in VISIBLE_PINS.items():
        raw = pinned(WAVE / name, digest)
        if name.endswith('launcher.py'):
            values = constants(raw, {'SHA', 'APPROVED_DISPATCH'})
            require(values == {'SHA': OLD_VISIBLE, 'APPROVED_DISPATCH': None}, '旧可见入口绑定不符')
            visible[name] = {**values, 'sha256': digest, 'matches_candidate': False}
    build_args, paths = compiler_log(pinned(WAVE / 'ex030-target/host.log', TARGET_LOG))
    # 把原同源构建读取的头、编译器及显式 Windows SDK 链接库纳入构建前后快照。
    cl = Path(build_args['cl'])
    tools = [cl, *(cl.parent / n for n in ('c1xx.dll', 'c2.dll', 'link.exe', 'mspdbcore.dll'))]
    sdk_version = build_args['sdk'].strip('\\/')
    sdk = Path(os.environ['ProgramFiles(x86)']) / 'Windows Kits/10/Lib' / sdk_version
    sdk_libs = [sdk / 'um/x64' / arg for arg in build_args['argv'] if arg.endswith('.lib') and Path(arg).name == arg]
    extra_paths = paths.union(tools, sdk_libs, {QT / 'lib/cmake/Qt6/Qt6Config.cmake'})
    return dict(checkout=checkout, histories=histories, visible_launchers=visible,
                compiler=build_args, include_paths=sorted(str(p) for p in paths),
                extra_files={str(p): identity(read(p)) for p in sorted(extra_paths)},
                qt_real_path=str(QT.resolve(strict=True)), blockers=REMAINING,
                authorized_to_launch=False)


def pe64(data):
    require(len(data) >= 64 and data[:2] == b'MZ', '非 PE 映像')
    at = struct.unpack_from('<I', data, 60)[0]
    require(64 <= at <= len(data) - 94 and data[at:at+4] == b'PE\0\0', 'PE 头不完整')
    machine, sections, _, _, _, optional_size, flags = struct.unpack_from('<HHIIIHH', data, at + 4)
    require(machine == 0x8664 and sections > 0 and optional_size >= 70 and flags & 2 and not flags & 0x2000 and
            struct.unpack_from('<H', data, at + 24)[0] == 0x20b and
            struct.unpack_from('<H', data, at + 92)[0] == 3 and
            at + 24 + optional_size + sections * 40 <= len(data), '不是 Windows x64 控制台 EXE')
    return {'machine': 'AMD64', 'format': 'PE32+', 'subsystem': '控制台'}


def inspect_build(before, raw_log, image, obj, output):
    args, paths = compiler_log(raw_log)
    lines = raw_log.splitlines()
    require(lines and re.fullmatch(rb'(?:\xbf\xd8\xd6\xc6\xcc\xa8\xbb\xd6\xb8\xb4\xa3\xba|'
                                  + '控制台恢复：'.encode('utf8') + rb')\d+ \d+', lines[-1]),
            '未见编译收尾与控制台恢复回执')
    require(args == {**before['compiler'], 'cwd': str(output).replace('\\', '/')} and
            sorted(str(p) for p in paths) == before['include_paths'], '实际编译命令或头文件与同批基线不符')
    require(obj[:2] == b'\x64\x86' and len(obj) > 20, '不是独立 x64 宿主对象')
    image_id = identity(image)
    require(all(image_id[1] != row['host'][2] for row in before['histories'].values()) and
            image_id[1] != OLD_VISIBLE, '新映像错误复用了旧映像')
    return dict(image=image_id, obj=identity(obj), build_log=identity(raw_log), pe=pe64(image),
                authorized_to_launch=False)


def verify_candidate(before_data, manifest_data, trusted_sha, current, log, image, obj, output):
    """摘要必须由核验方从独立可信回执提供，不能由本地候选自报。"""
    require(re.fullmatch('[0-9a-f]{64}', trusted_sha) and sha(manifest_data) == trusted_sha, '新清单未匹配外部信任摘要')
    manifest = parse(manifest_data)
    require(set(manifest) == {'schema', 'before_sha256', 'output'} and manifest['schema'] == 'ex030-h2-transition-v1' and
            manifest['before_sha256'] == sha(before_data), '新清单未绑定构建前快照')
    before = parse(before_data)
    require(before['checkout']['head'] == before['checkout']['reference'] == CUTOFF,
            '原构建并非指定基线')
    # 保留真实当前 HEAD；只对经 snapshot 独立核过范围的后继提交排除提交号本身。
    expected = dict(before, checkout=dict(before['checkout'], head=current['checkout']['head']))
    require(expected == current, '构建前后或当前保护输入变化')
    inspected = inspect_build(before, log, image, obj, output)
    require(inspected == manifest['output'], '新候选输出摘要不符')
    return inspected


def verify_build(current, trusted_sha):
    require(OUTPUT.resolve(strict=True) == OUTPUT and
            {p.name for p in OUTPUT.iterdir()} == {'ex030-host.exe', 'host.obj'} and
            read(EVIDENCE / 'build.exit').strip() == b'0', '非本次独立构建输出目录或编译未成功')
    return verify_candidate(read(EVIDENCE / 'build-before.json'), read(EVIDENCE / 'build-manifest.json'),
                            trusted_sha, current, read(EVIDENCE / 'build.log'),
                            read(OUTPUT / 'ex030-host.exe'), read(OUTPUT / 'host.obj'), OUTPUT)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', metavar='可信清单SHA256', help='额外核对本次独立编译的新映像；不启动宿主')
    args = parser.parse_args()
    try:
        current = snapshot()
        legacy = visible_origin()
        result = current
        if args.verify:
            result = verify_build(current, args.verify)
            result = dict(result, blockers=current['blockers'], visible_origin=legacy,
                          checked_head=current['checkout']['head'], build_head=CUTOFF)
        print(json.dumps(result, ensure_ascii=False, indent=2, sort_keys=True))
    except (OSError, KeyError, TypeError, ValueError, subprocess.SubprocessError) as exc:
        print(f'拒绝：{exc}', file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
