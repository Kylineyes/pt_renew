"""同一无驱动核心、公共入口和两种互斥链接结果。只构建和复核，不运行目标。"""
import argparse
import os
from pathlib import Path
import re
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import h2_external_core as core
from h2_candidate import ROOT, QT, compiler_log, identity, parse, pe64, pinned, read, require, sha
from h2_late_build import save
from chain_build import ROUTE
from build import replace_once
from p2_reader import compile_reader, reader_source
from finish_build import guarded_shell_reader
from transition_build import transition_host_source
from discard_sample import holder_image

CORE = '71c14a8387389f970e05f0c46a7ee0ff3caf60692544bc66ea030eb1b780543e'
BASE = core.BASE.parent/'h2-entry'
BUILD = ROOT/'build/ex030-h2-entry'
SOURCES = ['H2Entry', 'H2EntryWindows', 'H2EntryCheck']
LIVE, CHECK = 'ex030-host.exe', 'entry-check.exe'
PS = HERE/'build-h2-entry.ps1'


def locations(version):
    require(re.fullmatch(r'v[1-9][0-9]?', version), '入口版本不符')
    paths = BUILD/version, BASE/version
    for p in paths:
        require(p.resolve()==p, '入口目录重定向')
    return paths


def inputs(out):
    trusted = parse(pinned(core.BASE/'core.json', CORE))
    require(core.inspect()==trusted, '无驱动核心及保护输入漂移')
    compiler = core.verify(core.BUILD,core.PIN)['cohort']['compiler']
    argv = compiler['argv']
    flags = argv[:argv.index('/showIncludes')+1]
    link = argv[argv.index('/link')+1:]
    obj = core.OUT/'host.obj'
    require(identity(read(obj))==trusted['object'], '核心对象已变化')
    files = [HERE/(name+'.cpp') for name in SOURCES]
    windows = ['/NOLOGO','/OUT:'+LIVE,'H2Entry.obj','H2EntryWindows.obj',str(obj),*link]
    check = ['/NOLOGO','/OUT:'+CHECK,'H2Entry.obj','H2EntryCheck.obj',*link[:3],str(QT/'lib/Qt6Core.lib'),'kernel32.lib']
    args = dict(compiler,link=str(Path(compiler['cl']).with_name('link.exe')),cwd=out.as_posix(),
                argv=flags+['/c',*[p.as_posix() for p in files]],links=[windows,check])
    paths = [*files,PS,holder_image(),QT/'plugins/platforms/qwindows.dll',
             *(QT/'bin'/('Qt6'+name+'.dll') for name in ('Core','Widgets','Gui','Concurrent'))]
    return dict(core=CORE,command=args,protected={str(p):identity(read(p)) for p in paths})


def readers(image):
    # 七步用直接 MTA，放弃框与收尾使用校准过的系统宿主；均只允许 batch。
    digest = sha(read(image))
    move = reader_source(image,digest,keys=True).decode()
    stages = ','.join('"'+phase+'"' for _,phase,_ in ROUTE)
    yield 'move', replace_once(move,'{"main","menu","x"}','{'+stages+'}').encode()
    yield 'modal', guarded_shell_reader(image,digest,mode='transition')


def manifest(out, ev):
    current = inputs(out)
    require(parse(read(ev/'inputs.json'))==current and parse(read(out/'commands.json'))==current['command'], '构建输入变化')
    log = read(ev/'build.log')
    cmd, headers = compiler_log(log)
    require(cmd==current['command'] and read(ev/'build.exit')==b'0' and ROOT/'src/ui/MainWindow.h' in headers,
            '实际命令、头文件或退出不符')
    expected = {'commands.json',LIVE,CHECK,*(name+'.obj' for name in SOURCES)}
    for kind, source in readers(out/LIVE):
        folder = out/kind
        require(read(folder/'KeyReader.cs')==source, '独立读取器源码变化')
        expected.update([kind+'/KeyReader.cs',kind+'/keys-read.exe'])
        if kind=='modal':
            require(read(folder/'discard-reader.ps1')==transition_host_source(folder), '系统读取器宿主变化')
            expected.add(kind+'/discard-reader.ps1')
    require({p.relative_to(out).as_posix() for p in out.rglob('*')}==expected|{'move','modal'}, '入口制品集合不符')
    for name in expected:
        p=out/name
        require(p.resolve()==p and p.stat().st_nlink==1,'入口制品链接或重定向')
    images = {name:read(out/name) for name in (LIVE,CHECK)}
    require(b'Qt6Widgets.dll' in images[LIVE] and b'Qt6Widgets.dll' not in images[CHECK] and
            b'Qt6Gui.dll' not in images[CHECK] and b'runExternalH2Core' in read(out/'H2EntryWindows.obj'),
            '无窗端与正式核心未隔离')
    return dict(scope='h2-entry-build-v1',dispatch_allowed=False,inputs=current,log=identity(log),
                headers={str(p):identity(read(p)) for p in sorted(headers)},pe={k:pe64(v) for k,v in images.items()},
                artifacts={name:identity(read(out/name)) for name in sorted(expected)})


def build(version):
    out,ev = locations(version)
    before = inputs(out)
    require(not out.exists() and not ev.exists(),'本批已存在')
    out.mkdir(parents=True)
    ev.mkdir(parents=True)
    save(ev/'inputs.json',before)
    save(out/'commands.json',before['command'])
    tmp=out/'tmp'
    tmp.mkdir()
    remove = {'CL','_CL_','LINK','_LINK_','INCLUDE','LIB','LIBPATH','VSCMD_VER','VCINSTALLDIR','VSINSTALLDIR',
              'VCTOOLSVERSION','VCTOOLSINSTALLDIR','WINDOWSSDKDIR','WINDOWSSDKVERSION','UNIVERSALCRTSDKDIR','UCRTVERSION'}
    env = {k:v for k,v in os.environ.items() if k.upper() not in remove}
    env.update(TMP=str(tmp),TEMP=str(tmp))
    with (ev/'build.log').open('xb') as log:
        result = sp.run([r'C:\Program Files\PowerShell\7\pwsh.exe','-NoLogo','-NoProfile','-NonInteractive','-File',PS],
                        env=env,cwd=out,stdin=sp.DEVNULL,stdout=log,stderr=sp.STDOUT,timeout=120,creationflags=sp.CREATE_NO_WINDOW)
    save(ev/'build.exit',result.returncode)
    result.check_returncode()
    for kind,source in readers(out/LIVE):
        folder=out/kind
        folder.mkdir()
        compile_reader(folder,env,keys_source=source)
        if kind=='modal':
            save(folder/'discard-reader.ps1',transition_host_source(folder))
    tmp.rmdir()
    data=manifest(out,ev)
    save(ev/'manifest.json',data)
    print('仅链接：',data['artifacts'][LIVE],'包含文件：',len(data['headers']),'清单：',sha(read(ev/'manifest.json')))


def verify(version,pin):
    out,ev=locations(version)
    trusted=parse(pinned(ev/'manifest.json',pin))
    require(manifest(out,ev)==trusted,'入口清单不符')
    return trusted


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('version')
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--build',action='store_true')
    group.add_argument('--verify')
    a=parser.parse_args()
    if a.build:
        build(a.version)
    else:
        print('未授权启动：',verify(a.version,a.verify)['artifacts'][LIVE])
