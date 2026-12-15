"""EX-030 延后显示 H2：同批编译和离屏映像复核，不提供可见启动能力。"""
import argparse
import json
import os
from pathlib import Path
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import h2_candidate as base
from h2_candidate import ROOT, WAVE, QT, read, require, identity, parse, sha, pinned

EVIDENCE = base.EVIDENCE.parent / 'h2-late'
BUILD = ROOT / 'build/ex030-h2-late'
SRC = HERE / 'H2LateHost.cpp'
SCRIPT = WAVE / 'ex030-target/build-host.ps1'
SCRIPT_SHA = '32bb16bcdec9a76e134543d5f4957dd26e6364487ac33b01772c24a95b097beb'
PRIOR = 'bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0'
INPUT = base.ORIGINAL / 'inputs'
NAMES = ('A.PCB', 'B.PCB', 'C.PCB', 'A.NET')


def save(path, value):
    with path.open('xb') as out:
        out.write(value if isinstance(value, bytes) else json.dumps(value, ensure_ascii=False, sort_keys=True, indent=2).encode())


def locations(name):
    import re
    require(re.fullmatch('[a-z][a-z0-9-]{0,23}', name), '槽名不符')
    output, evidence = BUILD / name, EVIDENCE / name
    for p in (output, evidence):
        require(p.resolve() == p and not p.is_junction() and not p.is_symlink(), '槽路径重定向')
    return output, evidence


def snapshot():
    prior = base.snapshot()
    base.verify_build(prior, PRIOR)
    target = prior['histories']['ex030-target']
    pinned(SCRIPT, SCRIPT_SHA)
    return dict(inputs={f: target['bindings'][str(INPUT/f)] for f in NAMES}, libraries=target['libraries'],
                sources={p.name:identity(read(p)) for p in (SRC, HERE/'CommitFixture.h', HERE/'FinishControl.h', SCRIPT)},
                compiler=prior['compiler'], prior=PRIOR, qt=prior['qt_real_path'], visible_allowed=False)


def manifest(output, evidence, current):
    raw = read(evidence/'build.log')
    args, paths = base.compiler_log(raw)
    original = current['compiler']
    argv = original['argv'].copy()
    argv[argv.index((WAVE/'ex030-h2-current/host.cpp').as_posix())] = SRC.as_posix()
    require(args == dict(original, argv=argv, cwd=output.as_posix()) and read(evidence/'build.exit').strip()==b'0',
            '实际源、选项、编译器或构建结果不符')
    require({HERE/'CommitFixture.h', HERE/'FinishControl.h', ROOT/'src/ui/MainWindow.h'} <= paths, '缺少关键头文件')
    require({p.name for p in output.iterdir()} == {'ex030-host.exe','host.obj'}, '输出集合变化')
    exe, obj = read(output/'ex030-host.exe'), read(output/'host.obj')
    require(obj[:2]==b'\x64\x86' and len(obj)>20, '宿主对象类型不符')
    return dict(schema='h2-late-offscreen-v1', cohort=current, log=identity(raw), obj=identity(obj),
                headers={str(p):identity(read(p)) for p in sorted(paths)}, image=identity(exe), pe=base.pe64(exe),
                visible_allowed=False)


def build(name):
    output, evidence = locations(name)
    before = snapshot()
    evidence.mkdir(parents=True)
    output.mkdir(parents=True)
    save(evidence/'before.json', before)
    cache = output/'tmp'
    cache.mkdir()
    remove = {'CL','_CL_','LINK','_LINK_','INCLUDE','LIB','LIBPATH','VSCMD_VER','VCINSTALLDIR','VSINSTALLDIR',
              'VCTOOLSVERSION','VCTOOLSINSTALLDIR','WINDOWSSDKDIR','WINDOWSSDKVERSION','UNIVERSALCRTSDKDIR','UCRTVERSION'}
    env = {k:v for k,v in os.environ.items() if k.upper() not in remove}
    env.update(TMP=str(cache), TEMP=str(cache))
    cmd = [r'C:\Program Files\PowerShell\7\pwsh.exe','-NoLogo','-NoProfile','-NonInteractive','-File',
           SCRIPT.as_posix(),'-Source',SRC.as_posix(),'-Output',output.as_posix()]
    with (evidence/'build.log').open('xb') as log:
        result = sp.run(cmd, cwd=output, env=env, stdin=sp.DEVNULL, stdout=log, stderr=sp.STDOUT,
                        creationflags=sp.CREATE_NO_WINDOW, timeout=120)
    save(evidence/'build.exit', result.returncode)
    result.check_returncode()
    cache.rmdir()
    require(before==snapshot(), '构建期间输入变化')
    data = manifest(output, evidence, before)
    save(evidence/'manifest.json', data)
    print('仅离屏：', data['image'], '包含文件：', len(data['headers']), '外部核验摘要：', sha(read(evidence/'manifest.json')))


def verify(name, digest):
    output, evidence = locations(name)
    trusted = parse(pinned(evidence/'manifest.json', digest))
    current = snapshot()
    require(parse(read(evidence/'before.json'))==current and manifest(output,evidence,current)==trusted,
            '离屏构建前后、当前状态或映像不符')
    return trusted


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name')
    parser.add_argument('--verify')
    args = parser.parse_args()
    if args.verify:
        print('仅离屏，未授权可见启动：', verify(args.name,args.verify)['image'])
    else:
        build(args.name)
