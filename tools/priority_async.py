"""只派生独立离屏对照源码并审核时间线；不修改产品、接入旧客户端或签发现场许可。"""
from pathlib import Path
import hashlib
import json
import os
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CASES = ('net-control','net-delete','copper-control','copper-delete')


def require(ok, why):
    if not ok:
        raise ValueError(why)


def derived():
    # 固定替换点须唯一。工作线程等待在真正读文件／分析预算启动前；记录原回调实际进入的分支。
    changes = {
        'io/LegacyNetlistReader.cpp': [
            ('const auto bytes=file.read(maximumBytes+1);',
             'priority::enter("net-entered"); const auto bytes=file.read(maximumBytes+1);')],
        'geometry/CopperConnectivity.cpp': [
            ('CopperAnalysis result;QElapsedTimer timer;timer.start();',
             'priority::enter("copper-entered"); CopperAnalysis result;QElapsedTimer timer;timer.start();')],
        'ui/NetlistBrowser.cpp': [
            ('if (generation == m_generation) {',
             'priority::event(generation == m_generation ? "net-accepted":"net-discarded",m_generation-generation); '
             'if (generation == m_generation) {'),
            ('return LegacyNetlistReader::readFile(path);',
             'auto value=LegacyNetlistReader::readFile(path); priority::event("net-returned",value.succeeded()); return value;'),
            ('if (generation!=m_copperGeneration || board!=m_board || network!=m_active) return;',
             'if (generation!=m_copperGeneration || board!=m_board || network!=m_active) {'
             'priority::event("copper-discarded",4*(generation!=m_copperGeneration)+2*(board!=m_board)+(network!=m_active)); return; } '
             'priority::event("copper-accepted");'),
            ('return analyzeCopper(*board,*network);',
             'auto value=analyzeCopper(*board,*network); priority::event("copper-returned",value.coverageIssueCount); return value;')]}
    for rel, pairs in changes.items():
        body = (ROOT/'src'/rel).read_text(encoding='utf8')
        for old,new in pairs:
            require(body.count(old)==1, '派生锚点缺失或重复：'+rel)
            body = body.replace(old,new)
        yield Path(rel).name, ('#include "PriorityGate.h"\n'+body).encode()


def audit(mode, raw):
    require(mode in CASES and raw.endswith(b'\n'), '模式或事件尾行不符')
    rows = [s.split() for s in raw.decode('ascii').splitlines()]
    kind, change = mode.split('-')
    edit = change=='delete'
    names = ['request',kind+'-entered','gate-ready'] + (['document-published'] if edit else [])
    names.extend(['offline-release',kind+'-returned',kind+('-discarded' if edit else '-accepted'),'checked','closed'])
    require(all(len(r)==4 and r[0].isdigit() and r[1].isdigit() for r in rows)
            and [r[2] for r in rows]==names, '事件缺失、越序、超时或重复')
    gui,worker = int(rows[0][1]),int(rows[1][1])
    require(gui>0 and worker>0 and gui!=worker, '未使用独立工作线程')
    for i,(t,tid,event,value) in enumerate(rows):
        require(int(t)>0 and (not i or int(t)>int(rows[i-1][0])), '非严格递增时钟')
        require(int(tid)==(worker if event in (kind+'-entered','gate-ready',kind+'-returned') else gui), '线程错配')
        expect = {'request':2,'document-published':3,'net-returned':1,'net-discarded':1,
                  'copper-returned':1,'copper-discarded':6,'checked':3 if edit else 2}
        require(int(value)==expect.get(event,0), '修订、工作结果或失效身份不符：'+event)
    return names


def main(action, version):
    require(re.fullmatch(r'v[1-9][0-9]{0,3}',version),'非法版本')
    build=ROOT/'build/priority-one/async'/version
    slot=ROOT/'.local-analysis/priority-one/async'/version
    require(build.resolve()==build and slot.resolve()==slot,'目录重定向')
    for name,content in derived():
        if action=='derive':
            with (build/name).open('xb') as stream:
                stream.write(content)
        require((build/name).read_bytes()==content,'离屏副本变化')
    if action=='derive':
        return
    require(action=='test' and os.environ.get('QT_QPA_PLATFORM')=='offscreen','仅离屏')
    exe=build/'gate.exe'
    image=hashlib.sha256(exe.read_bytes()).hexdigest()
    for mode in CASES:
        folder=slot/mode
        folder.mkdir()
        with (folder/'stdout.log').open('xb') as out, (folder/'stderr.log').open('xb') as err:
            p=subprocess.Popen([exe,mode],stdout=out,stderr=err,stdin=subprocess.DEVNULL,cwd=folder)
            code=p.wait(timeout=12)
        with (folder/'exit.json').open('x') as f:
            json.dump(dict(pid=p.pid,wait=code,image=image),f)
        require(code==0 and hashlib.sha256(exe.read_bytes()).hexdigest()==image,'进程失败或映像变化：'+mode)
        print(mode,audit(mode,(folder/'stdout.log').read_bytes()))


if __name__=='__main__':
    main(*sys.argv[1:])
