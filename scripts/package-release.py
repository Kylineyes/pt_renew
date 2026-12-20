"""冻结Windows alpha部署包、许可与校验值；不启动产品或改变旧部署。"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import struct
import subprocess
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
VERSION = '0.14.0-alpha'
QT_VERSION = '6.12.0'
# 只声明产品门限制的规范简单板，不代表通用 PCB 新增或原软件往返兼容。
TRACK_CREATION_SCOPE = 'simple-pcb-file-4-only'
TRACK_EDITING_SCOPE = 'simple-ft-12mil-top-bottom-v1'
PACKAGE_CAPABILITIES = dict(readonly=False, editing=True, saving=True, clean_windows_verified=False,
                            overwrite_saving=False, original_autotrax_roundtrip_verified=False,
                            track_width_editing=False, network_routing=False)
RECEIPT = 'release-build.json'
RELEASE_TARGET = 'pt-renew'
QT_SOURCE_HASHES = {
    'qtbase': 'a951bd163c7b80fc6b8c88d7668fb56abf91c152373e13c10666763238131307',
    'qtsvg': 'e4ab39534ec97987b1b9b60ef7f4d3253d5912a69f8c713a01753174a4029331',
}


def sha256(path):
    with Path(path).open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


# 运行库安装器的引导程序不一定为 x64，不按产品 DLL 检查其机器类型。
IMPORTS = 'release-imports.json'
REQUIRED_DEPLOYMENT = {
    'pt-renew.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'platforms/qwindows.dll',
    'qt.conf', 'vc_redist.x64.exe', 'README.md', 'release-info.json', RECEIPT, IMPORTS, 'FILES.sha256',
}
# 本版允许依赖的外部组件；列入清单不代表目标 Windows 已提供这些模块。
WINDOWS_DLLS = {name + '.dll' for name in (
    'advapi32 authz bcrypt comdlg32 crypt32 d3d11 d3d12 d3d9 dnsapi dwmapi dwrite dxgi gdi32 '
    'icuuc imm32 iphlpapi kernel32 mpr mscms ncrypt netapi32 ntdll ole32 oleaut32 secur32 '
    'setupapi shell32 shlwapi uiautomationcore user32 userenv uxtheme version winhttp winmm ws2_32 wtsapi32'
).split()}
RUNTIME_DLLS = {'msvcp140.dll', 'msvcp140_1.dll', 'msvcp140_2.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'}


def parse_dependents(output):
    lines = [line.strip() for line in output.splitlines() if line.strip()]
    version = re.fullmatch(r'Microsoft \(R\) COFF/PE Dumper Version ([0-9.]+)', lines[0] if lines else '')
    header = 'Image has the following dependencies:'
    delay = 'Image has the following delay load dependencies:'
    if not version or lines.count(header) != 1 or lines.count('Summary') != 1:
        raise ValueError('无法识别 dumpbin /dependents 输出或输出不完整')
    start, end = lines.index(header), lines.index('Summary')
    if delay in lines and not start < lines.index(delay) < end:
        raise ValueError('dumpbin 延迟导入段位置异常')
    direct, delayed = [], []
    section = direct
    for line in lines[start + 1:end]:
        if line == delay and section is direct:
            section = delayed
        elif re.fullmatch(r'[A-Za-z0-9_+.\-]+\.dll', line, re.IGNORECASE | re.ASCII):
            section.append(line.lower())
        else:
            raise ValueError('无法识别 dumpbin 依赖行：' + line)
    if not direct or (section is delayed and not delayed):
        raise ValueError('dumpbin 依赖段为空')
    return version[1], sorted(set(direct)), sorted(set(delayed))


def read_imports(path):
    tools = os.environ.get('VCToolsInstallDir')
    if not tools or not Path(tools).is_absolute():
        raise ValueError('请先启用 MSVC x64 开发环境')
    dumpbin = Path(tools) / 'bin/Hostx64/x64/dumpbin.exe'
    output = subprocess.check_output([str(dumpbin), '/dependents', str(path)], stderr=subprocess.STDOUT)
    return parse_dependents(output.decode('ascii', errors='replace'))


def image_hashes(files):
    return {name: digest for name, digest in files.items()
            if name == 'pt-renew.exe' or name.lower().endswith('.dll')}


def external_dependencies(images, files):
    expected = image_hashes(files)
    if {name: item['sha256'] for name, item in images.items()} != expected:
        raise ValueError('导入记录与部署映像集合或摘要不一致')
    # 包内导入只认应用根目录；不借用插件子目录、开发机 PATH 或 Qt SDK 补缺。
    root = {name.lower() for name in expected if '/' not in name}
    windows, runtime = set(), set()
    for name, item in images.items():
        for dependency in item['direct'] + item['delayed']:
            if dependency in root:
                continue
            if dependency in RUNTIME_DLLS:
                runtime.add(dependency)
            elif dependency in WINDOWS_DLLS or dependency.startswith('api-ms-win-'):
                windows.add(dependency)
            else:
                raise ValueError(f'{name} 导入的 {dependency} 不在包根目录，且不是已核定的外部依赖')
    return dict(windows=sorted(windows), vc_runtime=sorted(runtime))


def import_report(stage, files):
    images = {}
    version = None
    for name, digest in image_hashes(files).items():
        current, direct, delayed = read_imports(stage / name)
        if version is not None and current != version:
            raise ValueError('扫描期间 dumpbin 版本发生变化')
        version = current
        if sha256(stage / name) != digest:
            raise ValueError('扫描期间部署映像发生变化：' + name)
        images[name] = dict(sha256=digest, direct=direct, delayed=delayed)
    return dict(dumpbin_version=version, images=images, external=external_dependencies(images, files))


def check_x64_image(source, size, name):
    dos = source.read(64)
    if len(dos) != 64 or dos[:2] != b'MZ':
        raise ValueError('DOS 头无效：' + name)
    offset = struct.unpack_from('<I', dos, 60)[0]
    if offset < 64 or offset + 26 > size:
        raise ValueError('PE 头越界：' + name)
    source.seek(offset)
    signature, machine, optional_size, flags, magic = struct.unpack('<4sH14xHHH', source.read(26))
    if (signature != b'PE\0\0' or machine != 0x8664 or magic != 0x20b
            or optional_size < 112 or offset + 24 + optional_size > size
            or not flags & 0x0002 or bool(flags & 0x2000) != name.lower().endswith('.dll')):
        raise ValueError('不是预期的 x64 PE32+ 映像：' + name)


def has_release_track_policy(data):
    return (isinstance(data, dict) and data.get('track_creation') is True
            and data.get('track_creation_scope') == TRACK_CREATION_SCOPE
            and data.get('track_editing_scope') == TRACK_EDITING_SCOPE)


def check_guide(guide):
    if not guide.startswith(f'# PT Renew v{VERSION}：') or '<!-- 发行包说明结束 -->' in guide:
        raise ValueError('README.md 发行版本不符或包含内部验收记录')


def verify_zip(archive, root, expected):
    names = {name.casefold() for name in expected}
    if len(names) != len(expected):
        raise ValueError('部署路径忽略大小写后重复')
    missing = REQUIRED_DEPLOYMENT - expected.keys()
    if missing:
        raise ValueError('部署缺少必要文件：' + '、'.join(sorted(missing)))
    paths = {root + '/' + name: name for name in expected}
    with zipfile.ZipFile(archive) as zipped:
        members = zipped.infolist()
        if len(members) != len(paths) or set(zipped.namelist()) != paths.keys():
            raise ValueError('ZIP 成员缺失、重复或与暂存清单不一致')
        for member in members:
            name = paths[member.filename]
            if name in REQUIRED_DEPLOYMENT and not member.file_size:
                raise ValueError('部署必要文件为空：' + name)
            with zipped.open(member) as source:
                if name == 'pt-renew.exe' or name.lower().endswith('.dll'):
                    check_x64_image(source, member.file_size, name)
                    source.seek(0)
                if hashlib.file_digest(source, 'sha256').hexdigest() != expected[name]:
                    raise ValueError('ZIP 成员摘要不符：' + name)
        check_guide(zipped.read(root + '/README.md').decode('utf-8'))
        imports = json.loads(zipped.read(root + '/' + IMPORTS))
        if imports['external'] != external_dependencies(imports['images'], expected):
            raise ValueError('ZIP 内导入记录的外部依赖分类不一致')
        info = json.loads(zipped.read(root + '/release-info.json'))
        receipt = json.loads(zipped.read(root + '/' + RECEIPT))
        shared = ('build_commit', 'build_tree', 'version', 'architecture', 'qt_version', 'executable_sha256')
        if (not has_release_track_policy(info) or not has_release_track_policy(receipt)
                or receipt.get('version') != VERSION or receipt.get('configuration') != 'Release'
                or receipt.get('architecture') != 'windows-x64' or receipt.get('qt_version') != QT_VERSION
                or any(info.get(key) is not value for key, value in PACKAGE_CAPABILITIES.items())
                or info.get('build_receipt_sha256') != expected[RECEIPT]
                or receipt.get('executable_sha256') != expected['pt-renew.exe']
                or receipt.get('qt_core_sha256') != expected['Qt6Core.dll']
                or any(not receipt.get(key) or receipt[key] != info.get(key) for key in shared)):
            raise ValueError('ZIP 中发行元数据、构建回执与部署文件不一致')


def write_verified_zip(stage, archive, executable_sha256):
    files = {p.relative_to(stage).as_posix(): sha256(p) for p in sorted(stage.rglob('*')) if p.is_file()}
    if files.get('pt-renew.exe') != executable_sha256:
        raise ValueError('部署 EXE 与输入构建摘要不一致')
    report = json.dumps(import_report(stage, files), ensure_ascii=False, indent=2).encode('utf-8')
    with (stage / IMPORTS).open('xb') as output:
        output.write(report)
    files[IMPORTS] = hashlib.sha256(report).hexdigest()
    manifest = ''.join(f'{digest}  {name}\n' for name, digest in files.items()).encode('utf-8')
    with (stage / 'FILES.sha256').open('xb') as output:
        output.write(manifest)
    files['FILES.sha256'] = hashlib.sha256(manifest).hexdigest()
    pending = archive.with_suffix('.zip.unverified')
    with zipfile.ZipFile(pending, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zipped:
        for name in files:
            zipped.write(stage / name, stage.name + '/' + name)
    verify_zip(pending, stage.name, files)
    if archive.exists():
        raise FileExistsError('不能覆盖既有 ZIP：' + str(archive))
    pending.rename(archive)
    return len(files)


def copy_licenses(archive, target):
    count = 0
    with tarfile.open(archive, 'r:xz') as source:
        for member in source:
            name = PurePosixPath(member.name)
            if not member.isfile() or '..' in name.parts or name.is_absolute():
                continue
            relative = PurePosixPath(*name.parts[1:])
            if not relative.parts:
                continue
            if not ('LICENSES' in relative.parts or re.match(r'^(LICENSE|COPYING|COPYRIGHT|NOTICE)([.\-_].*)?$', relative.name, re.I)):
                continue
            destination = target.joinpath(*relative.parts)
            destination.parent.mkdir(parents=True, exist_ok=True)
            with source.extractfile(member) as data, destination.open('xb') as output:
                shutil.copyfileobj(data, output)
            count += 1
    if not count:
        raise ValueError('对应Qt源码未提供许可文件')
    return count


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True, encoding='utf-8').strip()


def clean_head():
    if git('status', '--porcelain', '--untracked-files=normal'):
        raise ValueError('发行构建和打包要求干净的源码工作树')
    return git('rev-parse', 'HEAD')


def build_facts(build, qt, commit):
    if not re.fullmatch('[0-9a-f]{40}', commit):
        raise ValueError('必须指定完整构建提交号')
    tree = git('rev-parse', '--verify', commit + '^{tree}')
    config = (build / 'generated/release-config.txt').read_text(encoding='utf-8')
    facts = {}
    for line in config.splitlines():
        key, separator, value = line.partition('=')
        if not key or not separator or key in facts:
            raise ValueError('发行构建配置缺少有效键值或有重复键')
        facts[key] = value
    if (facts.get('version') != VERSION or facts.get('configuration') != 'Release' or facts.get('compiler') != 'MSVC'
            or facts.get('qt_version') != QT_VERSION or not facts.get('qt_dir')
            or Path(facts.pop('qt_dir')).resolve() != qt / 'lib/cmake/Qt6'):
        raise ValueError('构建版本、配置、编译器或 Qt 与发行要求不一致')
    header = (build / 'generated/application/Version.h').read_text(encoding='utf-8')
    defines = re.findall(r'^[ \t]*#[ \t]*define[ \t]+PT_RENEW_TRACK_CREATION\b(.*)$', header, re.MULTILINE)
    if facts.get('track_creation') != 'ON' or [value.strip() for value in defines] != ['1']:
        raise ValueError('0.14 发行必须启用简单板的受限新增走线（配置 ON，生成宏为 1）')
    if facts.get('track_editing_scope') != TRACK_EDITING_SCOPE:
        raise ValueError('构建配置中的受限走线编辑范围不符：track_editing_scope')
    if f'inline constexpr char ApplicationVersion[] = "{VERSION}";' not in header.splitlines():
        raise ValueError('构建版本头与发布版本不一致')
    facts['track_creation'] = True
    facts['track_creation_scope'] = TRACK_CREATION_SCOPE
    facts['windows_sdk'] = facts['windows_sdk'].rstrip('\\/')
    for key in ('compiler_version', 'toolset', 'windows_sdk'):
        if not re.fullmatch(r'\d+(?:\.\d+){2,3}', facts[key]):
            raise ValueError('缺少有效的工具链版本：' + key)
    executable = build / (RELEASE_TARGET + '.exe')
    size = executable.stat().st_size
    with executable.open('rb') as source:
        check_x64_image(source, size, executable.name)
    return dict(facts, schema=1, build_commit=commit, build_tree=tree, target=RELEASE_TARGET,
                architecture='windows-x64', executable=executable.name, executable_bytes=size,
                executable_sha256=sha256(executable), qt_core_sha256=sha256(qt / 'bin/Qt6Core.dll'))


def build_release(build, qt):
    build, qt = build.resolve(), qt.resolve()
    commit = clean_head()
    build.mkdir(parents=True, exist_ok=False)
    subprocess.run(['cmake', '-S', str(ROOT), '-B', str(build), '-G', 'Ninja',
                    '-DPT_RENEW_RELEASE_BUILD=ON', '-DBUILD_TESTING=OFF', '-DCMAKE_BUILD_TYPE=Release',
                    f'-DQt6_DIR={qt / "lib/cmake/Qt6"}'], check=True)
    subprocess.run(['cmake', '--build', str(build), '--target', RELEASE_TARGET, '--parallel', '4'], check=True)
    facts = build_facts(build, qt, commit)
    if clean_head() != commit:
        raise ValueError('构建期间源码提交发生变化，不生成回执')
    pending = build / (RECEIPT + '.tmp')
    with pending.open('x', encoding='utf-8', newline='\n') as out:
        json.dump(facts, out, indent=2)
    pending.rename(build / RECEIPT)
    return dict(facts, receipt_sha256=sha256(build / RECEIPT))


def verify_build(build, qt, expected_commit, receipt_sha256):
    raw = (build / RECEIPT).read_bytes()
    if hashlib.sha256(raw).hexdigest() != receipt_sha256:
        raise ValueError('构建回执与指定候选摘要不一致')
    facts = build_facts(build, qt, expected_commit)
    receipt = json.loads(raw)
    if not has_release_track_policy(receipt) or receipt != facts:
        raise ValueError('构建回执与预期提交、工具链、受限新增范围或 EXE 不一致')
    return facts


def package(build, output, qt, sources, expected_commit, receipt_sha256):
    build, output, qt, sources = map(lambda p: Path(p).resolve(), (build, output, qt, sources))
    if output.exists():
        raise ValueError('发布输出必须是全新目录，不能覆盖既有候选')
    packaging_commit = clean_head()
    facts = verify_build(build, qt, expected_commit, receipt_sha256)
    notes = (ROOT / f'docs/releases/v{VERSION}.md').read_text(encoding='utf-8')
    guide, _ = notes.split('<!-- 发行包说明结束 -->')
    check_guide(guide)
    for module, expected in QT_SOURCE_HASHES.items():
        archive = sources / f'{module}-everywhere-src-{QT_VERSION}.tar.xz'
        if sha256(archive) != expected:
            raise ValueError('Qt对应源码与官方SHA-256不符：' + module)
    output.mkdir(parents=True)
    stage = output / f'pt-renew-v{VERSION}-windows-x64'
    stage.mkdir()
    executable = stage / facts['executable']
    input_digest = facts['executable_sha256']
    shutil.copyfile(build / executable.name, executable)
    if sha256(executable) != input_digest:
        raise ValueError('复制 EXE 后摘要不一致')
    # 保持官方Qt DLL原字节；本包qt.conf将插件等路径限定到部署目录。
    command = [str(qt / 'bin/windeployqt.exe'), '--release', '--compiler-runtime', '--no-translations',
               '--no-patchqt', '--no-opengl-sw', '--no-system-d3d-compiler', '--no-system-dxc-compiler', str(executable)]
    with (output / 'windeployqt.log').open('xb') as log:
        subprocess.run(command, check=True, stdout=log, stderr=subprocess.STDOUT)
    (stage / 'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=.\n', encoding='utf-8')
    shutil.copyfile(ROOT / 'LICENSE', stage / 'LICENSE.txt')
    (stage / 'README.md').write_text(guide.rstrip() + '\n', encoding='utf-8')
    (stage / 'examples').mkdir()
    shutil.copyfile(ROOT / 'examples/preview.pcb', stage / 'examples/preview.pcb')
    licenses = stage / 'licenses'
    counts = {}
    for module in QT_SOURCE_HASHES:
        counts[module] = copy_licenses(sources / f'{module}-everywhere-src-{QT_VERSION}.tar.xz', licenses / module)
        shutil.copyfile(qt / f'sbom/{module}-{QT_VERSION}.spdx.json', licenses / f'{module}-{QT_VERSION}.spdx.json')
        for suffix in ('summary', 'opt'):
            configuration = qt / f'config_{module}.{suffix}'
            if configuration.is_file():
                shutil.copyfile(configuration, licenses / module / ('config.' + suffix))
    notices = f'''# 第三方许可与对应源码

PT Renew {VERSION} 使用MIT许可证，见LICENSE.txt。此Windows包动态链接Qt {QT_VERSION}。

## Qt与第三方代码

Qt Core、Gui、Widgets、Concurrent及部署插件来自Qt {QT_VERSION}官方MSVC x64开源预编译包，SVG插件依赖Qt SVG。
本包按GNU LGPL第3版所允许的动态链接方式使用相应Qt库；许可证原文、版权与Qt第三方许可保存在licenses/qtbase与licenses/qtsvg，官方SPDX组件清单一并附上。Qt商业许可不是本项目采用的许可。
用户可以替换兼容的Qt动态链接库。为修改、调试这些库而进行的必要逆向不受本项目额外限制。

请随程序包一同取得以下完整、未修改的对应源码归档，其SHA-256已与Qt官方校验文件比对：
'''
    for module, expected in QT_SOURCE_HASHES.items():
        name = f'{module}-everywhere-src-{QT_VERSION}.tar.xz'
        notices += f'\n- {name}：`{expected}`\n  官方来源：https://download.qt.io/official_releases/qt/6.12/{QT_VERSION}/submodules/{name}\n'
    notices += f'''
Qt重建可使用对应源码内README/CMake构建说明及config.summary；需要MSVC x64、CMake和Ninja，使用共享库构建，再替换本包相应DLL。本包保留官方Qt DLL字节，qt.conf仅指定部署目录，不包含Qt源码补丁。
PT Renew 对应构建提交：https://github.com/Kylineyes/pt_renew/tree/{facts['build_commit']} 。按 README 及 docs/qt-development.md 使用 Qt 6.12 与 MSVC 重建，CMake 默认动态链接 Qt。

## Microsoft运行库

windeployqt收集的vc_redist.x64.exe是Microsoft Visual C++运行库安装器，遵循Microsoft自身许可，运行安装器可查看适用条款。若启动提示缺少VCRUNTIME140或MSVCP140，请先运行该安装器；本包不会自动提升权限或安装运行库。Windows系统组件不属于本项目MIT许可。

## 分发范围

本包不包含原Protel/AUTOTRAX程序、安装盘、原库、用户板图或字体。examples/preview.pcb是本项目合成图形示例。
'''
    (stage / 'THIRD_PARTY_NOTICES.md').write_text(notices, encoding='utf-8')
    shutil.copyfile(build / RECEIPT, stage / RECEIPT)
    if sha256(stage / RECEIPT) != receipt_sha256:
        raise ValueError('复制后构建回执摘要不一致')
    if (stage / 'Qt6Core.dll').is_file() and sha256(stage / 'Qt6Core.dll') != facts['qt_core_sha256']:
        raise ValueError('实际部署的 Qt6Core.dll 与构建回执不符')
    metadata = dict(version=VERSION, architecture='windows-x64', packaging_commit=packaging_commit,
                    source_commit=packaging_commit, build_commit=facts['build_commit'], build_tree=facts['build_tree'],
                    build_receipt_sha256=receipt_sha256, qt_version=QT_VERSION,
                    **PACKAGE_CAPABILITIES,
                    track_creation=facts['track_creation'], track_creation_scope=facts['track_creation_scope'],
                    track_editing_scope=facts['track_editing_scope'],
                    qt_source_sha256=QT_SOURCE_HASHES, executable_sha256=input_digest, license_files=counts)
    (stage / 'release-info.json').write_text(json.dumps(metadata, ensure_ascii=False, indent=2), encoding='utf-8')
    archive = output / (stage.name + '.zip')
    package_files = write_verified_zip(stage, archive, input_digest)
    # Qt对应源码单独作为发行附件，不把SDK或源归档提交进仓库。
    assets = [archive]
    for module in QT_SOURCE_HASHES:
        source = sources / f'{module}-everywhere-src-{QT_VERSION}.tar.xz'
        destination = output / source.name
        shutil.copyfile(source, destination)
        assets.append(destination)
    (output / 'SHA256SUMS.txt').write_text(''.join(f'{sha256(path)}  {path.name}\n' for path in assets), encoding='utf-8')
    result = dict(metadata, package=str(stage), zip=str(archive), zip_sha256=sha256(archive), package_files=package_files,
                  assets=[str(path) for path in assets] + [str(output / 'SHA256SUMS.txt')])
    (output / 'package-result.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='生成独立Windows预发布包，不启动程序或发布到远端')
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--qt', required=True, type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--build-only', action='store_true', help='独立构建并生成回执，必须使用全新构建目录')
    mode.add_argument('--verify-only', action='store_true', help='只核验指定候选，不生成发行包')
    parser.add_argument('--expected-commit', help='预先选定的完整构建提交号')
    parser.add_argument('--receipt-sha256', help='选定候选时独立记录的回执摘要')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--qt-sources', type=Path)
    args = parser.parse_args()
    if (args.build_only or args.verify_only) and (args.output or args.qt_sources):
        parser.error('独立构建或核验时不接受打包输出和 Qt 源码参数')
    if args.build_only:
        if args.expected_commit or args.receipt_sha256:
            parser.error('构建时不能传入既有候选')
        result = build_release(args.build, args.qt)
    else:
        if not args.expected_commit or not args.receipt_sha256:
            parser.error('必须指定 --expected-commit 和 --receipt-sha256')
        if args.verify_only:
            result = verify_build(args.build.resolve(), args.qt.resolve(), args.expected_commit, args.receipt_sha256)
        else:
            if not args.output or not args.qt_sources:
                parser.error('打包必须指定 --output 和 --qt-sources')
            result = package(args.build, args.output, args.qt, args.qt_sources, args.expected_commit, args.receipt_sha256)
    print(json.dumps(result, ensure_ascii=False, indent=2))
