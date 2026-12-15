"""用真实 H2EntryWindows.obj 测量初始载入、选线与提交的 Qt 事件，绝不运行候选。"""
import argparse
from pathlib import Path
import re
import subprocess as sp
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_entry_check import BASE, OUT, VERSION, PIN, verify, environment
from h2_entry_build import PS, QT, compiler_log, identity, read, require, save
from h2_late_build import INPUT
from h2_candidate import parse, sha


def run(name):
    data=verify(VERSION,PIN)
    require(re.fullmatch('pulse[1-9]',name),'非独立观察测试')
    out,ev=OUT.parent/name,BASE/name
    require(out.resolve()==out and ev.resolve()==ev and not out.exists() and not ev.exists(),'位置已占用')
    out.mkdir()
    ev.mkdir()
    source=HERE/'H2EntryPulseTest.cpp'
    argv=data['inputs']['command']
    flags=argv['argv'][:argv['argv'].index('/c')]
    links=argv['links'][0][5:]
    observer=OUT/'H2EntryWindows.obj'
    cmd=dict(argv,cwd=out.as_posix(),argv=flags+['/external:I'+str(QT/'include/QtTest'),'/c',str(source)],
             links=[['/NOLOGO','/OUT:pulse.exe','H2EntryPulseTest.obj',str(observer),str(QT/'lib/Qt6Test.lib'),*links]])
    save(out/'commands.json',cmd)
    with (ev/'build.log').open('xb') as f:
        result=sp.run([r'C:\Program Files\PowerShell\7\pwsh.exe','-NoLogo','-NoProfile','-NonInteractive','-File',PS],
                      cwd=out,stdin=sp.DEVNULL,stdout=f,stderr=sp.STDOUT,env=environment(out),
                      creationflags=sp.CREATE_NO_WINDOW,timeout=90)
    result.check_returncode()
    actual,headers=compiler_log(read(ev/'build.log'))
    require(actual==cmd and identity(read(observer))==data['artifacts'][observer.name],'编译命令或观察对象变化')
    save(ev/'A.PCB',read(INPUT/'A.PCB'))
    exe=out/'pulse.exe'
    save(ev/'binding.json',dict(command=cmd,observer=identity(read(observer)),source=identity(read(source)),
         exe=identity(read(exe)),headers=len(headers),pin=PIN))
    with (ev/'run.log').open('xb') as f:
        result=sp.run([exe],env=environment(ev),cwd=ev,stdin=sp.DEVNULL,stdout=f,stderr=sp.STDOUT,
                      creationflags=sp.CREATE_NO_WINDOW,timeout=12)
    save(ev/'exit.json',result.returncode)
    result.check_returncode()
    require(read(ev/'A.PCB')==read(INPUT/'A.PCB'),'输入变化')
    rows=read(ev/'pulse.jsonl')
    print('独立离屏观察：',len(rows.splitlines()),sha(rows))
    print([(r['kind'],r['changes'],r.get('focus')) for r in map(parse,rows.splitlines()) if r['kind']!='sample'])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('name')
    run(parser.parse_args().name)
