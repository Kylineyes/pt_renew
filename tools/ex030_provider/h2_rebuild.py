"""新版 H2 仅构建及离线审计。没有现场入口，不更新旧冻结、批准或全局次数。"""
import os
from pathlib import Path
import re
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import h2_candidate as base
import h2_entry_build as entry
from h2_candidate import ROOT, QT, identity, parse, pinned, read, require, sha
from h2_late_build import INPUT, NAMES, save

REV = '6100ef8ce42110247d00b9b7f946748401050240'
BUILD = HERE/'build-h2-libraries.ps1'
PCB = '92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd'
NET = '9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87'


def locations(name):
    require(re.fullmatch('renew[1-9][0-9]?',name), '只接受独立重建槽')
    out = entry.BUILD/name
    ev = ROOT/'.local-analysis/priority-one/h2'/name
    require(out.resolve()==out and ev.resolve()==ev, '目录重定向')
    return out,ev


def recipe(out):
    # 原日志只提供固定选项；必须在编译和链接两端都排除原候选目录。
    original,_ = base.compiler_log(pinned(base.WAVE/'ex030-target/host.log',base.TARGET_LOG))
    old = str(ROOT/'build/ex030-target')
    argv = [a.replace(old,str(out/'product')) for a in original['argv']]
    flags = argv[:argv.index('/showIncludes')+1]
    link = argv[argv.index('/link')+1:]
    require(link[3:6]==[str(out/'product'/lib) for lib in base.LIBRARIES] and
            '/I'+str(out/'product/generated') in flags and not any('ex030-target' in a for a in argv), '旧材料残留')
    files = [out/'host.cpp',*(HERE/(name+'.cpp') for name in entry.SOURCES)]
    live = ['/NOLOGO','/OUT:'+entry.LIVE,'H2Entry.obj','H2EntryWindows.obj','host.obj',*link]
    check = ['/NOLOGO','/OUT:'+entry.CHECK,'H2Entry.obj','H2EntryCheck.obj',*link[:3],str(QT/'lib/Qt6Core.lib'),'kernel32.lib']
    return dict(original,link=str(Path(original['cl']).with_name('link.exe')),cwd=out.as_posix(),
                argv=flags+['/c',*[p.as_posix() for p in files]],links=[live,check])


def snapshot(out):
    scope = base.scope(REV)
    base.git('merge-base','--is-ancestor',REV,scope['head'])
    for target in (scope['head'],'--cached'):
        require(not base.git('diff','--name-only',REV,target,'--',*base.SCOPES), '索引或检出偏离')
    pinned(entry.PS,'f2b68da787e7f42119ed578acaf1034d9363780d41b1f69f30acb3eb63779ed0')
    cmd = recipe(out)
    paths = [Path(__file__),BUILD,entry.PS,ROOT/'scripts/Enter-QtEnv.ps1',Path(cmd['cl']),Path(cmd['link']),
             HERE/'CommitFixture.h',HERE/'FinishControl.h',HERE/'H2MoveWitness.h',QT/'plugins/platforms/qwindows.dll',
             *(QT/'bin'/('Qt6'+n+'.dll') for n in ('Core','Gui','Widgets','Concurrent')),
             *(HERE/(n+'.cpp') for n in entry.SOURCES),*(Path(p) for p in cmd['links'][0] if p.endswith('.lib') and str(QT) in p)]
    return dict(reference=REV,files=scope['files'],recipe=cmd,qt=str(QT.resolve(strict=True)),
                protected={str(p):identity(read(p)) for p in paths},core=identity(entry.core.external_source()),
                inputs={n:identity(pinned(INPUT/n,NET if n=='A.NET' else PCB)) for n in NAMES})


def inventory(out,ev):
    before = snapshot(out)
    require(before==parse(read(ev/'before.json')) and read(out/'host.cpp')==entry.core.external_source(), '构建材料偏移')
    args,headers = base.compiler_log(read(ev/'entry.log'))
    require(args==before['recipe']==parse(read(out/'commands.json')) and
            {ROOT/'src/ui/MainWindow.h',HERE/'H2MoveWitness.h',HERE/'FinishControl.h',HERE/'CommitFixture.h'}<=headers,
            '编译选项或头文件不符')
    require(all(read(ev/(name+'.exit'))==b'0' for name in ['libraries','entry']), '构建进程异常')
    files = ['commands.json','host.cpp','host.obj',entry.LIVE,entry.CHECK,*(s+'.obj' for s in entry.SOURCES),
             *('product/'+s for s in base.LIBRARIES),*('inputs/'+s for s in NAMES)]
    for kind,source in entry.readers(out/entry.LIVE):
        require(read(out/kind/'KeyReader.cs')==source, '读端绑定错误')
        files.extend([kind+'/KeyReader.cs',kind+'/keys-read.exe'])
    require(read(out/'modal/discard-reader.ps1')==entry.transition_host_source(out/'modal'), '读端宿主不符')
    files.append('modal/discard-reader.ps1')
    require(all((out/n).resolve()==out/n and (out/n).stat().st_nlink==1 for n in files), '制品重定向或链接')
    require(all(identity(read(out/'inputs'/n))==before['inputs'][n] for n in NAMES), '输入副本变化')
    require(b'Qt6Widgets.dll' in read(out/entry.LIVE) and b'Qt6Widgets.dll' not in read(out/entry.CHECK)
            and b'Qt6Gui.dll' not in read(out/entry.CHECK), '两入口未隔离')
    return dict(schema='h2-rebuild-only-v1',dispatch_allowed=False,inputs=before,
                logs={n:identity(read(ev/n)) for n in ['libraries.log','entry.log']},
                headers={str(p):identity(read(p)) for p in sorted(headers)},
                pe={n:base.pe64(read(out/n)) for n in (entry.LIVE,entry.CHECK)},
                artifacts={n:identity(read(out/n)) for n in files})


def build(name):
    out,ev = locations(name)
    before = snapshot(out)
    require(not out.exists() and not ev.exists(), '拒绝复用槽')
    ev.mkdir(parents=True); out.mkdir(parents=True)
    save(ev/'before.json',before)
    (out/'inputs').mkdir()
    for n in NAMES:
        save(out/'inputs'/n,pinned(INPUT/n,before['inputs'][n][1]))
    save(out/'host.cpp',entry.core.external_source())
    save(out/'commands.json',before['recipe'])
    tmp = out/'tmp'; tmp.mkdir()
    remove = {'CL','_CL_','LINK','_LINK_','INCLUDE','LIB','LIBPATH','VSCMD_VER','VCINSTALLDIR','VSINSTALLDIR',
              'VCTOOLSVERSION','VCTOOLSINSTALLDIR','WINDOWSSDKDIR','WINDOWSSDKVERSION','UNIVERSALCRTSDKDIR','UCRTVERSION'}
    env = {k:v for k,v in os.environ.items() if k.upper() not in remove}
    env.update(TMP=str(tmp),TEMP=str(tmp))
    for stage,script in [('libraries',BUILD),('entry',entry.PS)]:
        with (ev/(stage+'.log')).open('xb') as log:
            proc=sp.run([r'C:\Program Files\PowerShell\7\pwsh.exe','-NoProfile','-NonInteractive','-File',script],
                        env=env,cwd=out,stdin=sp.DEVNULL,stdout=log,stderr=sp.STDOUT,timeout=180,creationflags=sp.CREATE_NO_WINDOW)
        save(ev/(stage+'.exit'),proc.returncode)
        proc.check_returncode()
    for kind,source in entry.readers(out/entry.LIVE):
        folder=out/kind;folder.mkdir()
        entry.compile_reader(folder,env,keys_source=source)
    save(out/'modal/discard-reader.ps1',entry.transition_host_source(out/'modal'))
    data=inventory(out,ev)
    save(ev/'manifest.json',data)
    print('仅构建，未放行',sha(read(ev/'manifest.json')))


def verify(name,pin):
    out,ev=locations(name)
    data=parse(pinned(ev/'manifest.json',pin))
    require(inventory(out,ev)==data, '制品或来源已变化')
    print('仅复核',len(data['headers']),data['artifacts'][entry.LIVE],data['dispatch_allowed'])


if __name__=='__main__':
    action,name,*rest=sys.argv[1:]
    if action=='build' and not rest:
        build(name)
    elif action=='verify' and len(rest)==1:
        verify(name,rest[0])
    else:
        raise SystemExit('只接受新槽构建或只读复核')
