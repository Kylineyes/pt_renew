"""仅限本机的 H2 无窗故障试验。三层只创建本脚本；不调用正式入口、读图或投递。"""
import argparse
from contextlib import ExitStack
import ctypes as ct
import errno
import traceback
from ctypes import wintypes as w
import os
from pathlib import Path
import re
import subprocess as sp
import sys
import time
from uuid import uuid4

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
from guest_probe import count_processes
from h2_candidate import read, require, sha
from h2_dual import HZ
from h2_entry_check import API, PYTHON, compact
from h2_live_gate import BASE, sources
from h2_owner import CONSOLE, Holder, hold_console, proof
from h2_ownership import (claim, create, load, positive, receive_parent, remaining, same, validate_clock,
                          verify_wait)
from p1_port import witness_member
from p2_continuation import regular
from pve_build import check_machine
from pve_probe import job_pids, lock_file
from pve_witness import event_counts
from read_route import tick
from review_h2 import failure

ROOT=BASE/'transition/h2-faults'
# 目标原等待、持有者和外层退出码、持有者在 create 中看到的异常。
CASES={'eof':(41,51,'ConnectionAbortedError'),'broken':(42,52,'OSError'),
       'timeout':(None,53,'TimeoutExpired'),'late':(0,54,'Reject'),'stderr':(0,55,None)}
EARLY={'truncated':56,'lost':57}
LIMIT={'target':3,'holder':12,'outer':15}
# 只读回放逐槽绑定原请求全部字节，包含当时脚本、来源、故障与起点；首个未确认断管不在内。
HISTORY={
    'fault-44ef25d7276e42f792199c75942a5395':'4bf125611c8a264cb398a5afded5affc95a52e10f29bad9b6e1fff86067e670d',
    'fault-686b9f9396354609bf940937c21154dc':'81eba5682e63704d7faf48a5f40311869c02ccd8b69dcbd3b8b9ef499a7fa3cb',
    'fault-6c9a530f3019458cb54eed807214a727':'96bcfa6d8cf3b3bdcf40516e11c847568cb99f68766a901ccb316fe253146c2c',
    'fault-833afc626a7b450fa0f168ad0f7d285c':'c524990cd5b2d1cf2fb6312cd29ef9297eeb55dbb7dc50cd92616261b0c3ba66',
    'fault-8f3068780d11418caef783dda01624e0':'9e39267b3234adb610d84e82336cf32d47e11073610fa00c549faacc3614eaae',
    'fault-a825bc51f7b147c58502716a78037ebf':'e80a63cb836766446c6cb9cb68ca630e7428cb0cb7b98ce752cdce2e2b3f5c7c',
    'fault-b111124bb6994e92a9c06c0e71d56432':'b62305711914b17e5c9d43cc5abce23c9acee54c46f8aa41801de78f3a20463f',
    'fault-f5870db0748b4655b2a4df5936a17d2d':'0363dd08bb476b407aff0a8e90063c096e20e482dbcb3bfb55f55a9b0ddc72e6',
}
DIAGNOSTIC='测试目标错误流，不得按成功结算。\n'.encode()


def folder(name):
    require(re.fullmatch('fault-[a-f0-9]{32}',name),'非故障试验槽')
    path=ROOT/name
    require(path.resolve()==path and not path.is_symlink() and not path.is_junction(),'试验槽重定向')
    return path


def command(name,role):
    folder(name)
    require(role in LIMIT,'不支持的故障试验角色')
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--project-pve',role,'--run',name]


def request(name,case,start):
    folder(name)
    require((case in CASES or case in EARLY) and positive(start),'未知故障试验或非原起点')
    return dict(scope='fault-only',name=name,case=case,start=start,limits=LIMIT,dispatch_allowed=False,
                script=sha(read(regular(SELF)).replace(b'\r\n',b'\n')),sources=sources())


def until(qpc):
    while (delay:=qpc-tick())>0:
        time.sleep(delay/HZ)


def target(slot,r):
    case=r['case']
    deadline=r['start']+LIMIT['target']*HZ
    remaining(r['start'],deadline)
    me=API.current_identity()
    if case=='broken':
        # 只关闭本试验子进程自己的读端，并保持进程存活，让写端实际遇到断管。
        os.close(0)
    claim(slot/'ready.json',dict(me=me,closed=case=='broken',qpc=tick()))
    if case=='broken':
        time.sleep(.7)
        code=42
    else:
        try:
            receive_parent(slot,'target',command(slot.name,'target'),r)
        except ValueError as exc:
            require(case=='eof' and str(exc)=='缺父进程交接或超长','非预期的入口拒绝')
            code=41
        else:
            require(case in ('timeout','late','stderr'),'不应收到完整交接')
            if case=='stderr':
                sys.stderr.buffer.write(DIAGNOSTIC)
                sys.stderr.buffer.flush()
            else:
                # 仅试验进程限时不响应；靠自身定时退出，不接收补发或结束指令。
                until(deadline+(HZ if case=='timeout' else HZ//5))
            code=0
    claim(slot/'return.json',dict(me=me,qpc=tick(),code=code))
    return code


class FaultHolder(Holder):
    def packet(self,proc,link):
        self.proc=proc
        self.link=link
        while not (self.slot/'ready.json').exists():
            self.check_owner()
            remaining(self.request['start'],self.cutoff)
            time.sleep(.01)
        self.console=hold_console(self.handles,self.observer.job,proc.pid,self.record)
        witness_member(self.record,self.observer.job,'target',link['child'])
        # 真实进程在途时审核：没有原等待、没有作业结算，不补零。
        partial=failure(self.slot,self.slot,self.request)
        require(same(API.inspect(proc),link['child']),'在途目标变化')
        claim(self.slot/'pending.json',dict(report=partial,observed=tick()))
        if self.request['case']=='eof':
            raise ConnectionAbortedError('试验：父级放弃发送，写端关闭')
        return compact(link)

    def after(self,proc,link,raw):
        self.sent=True
        if self.request['case']=='late':
            # 只拖延原创建者的回调。子进程也须在截止后才退出，仍由 create 自己执行原等待。
            until(self.cutoff+HZ*3//5)

    def reap(self):
        # 测试专用收尾，独立于目标截止。超时的原回执不可覆盖，仍只用创建时的 Popen。
        first=load(self.slot/'target-exit.json')
        proc,link=self.proc,self.link
        require(id(proc)==link['object'] and int(proc._handle)==link['child']['handle'] and proc.pid==link['child']['pid'],
                '原目标句柄或进程对象变化')
        begin=tick()
        if first['original_wait'] is None:
            require(proc.returncode is None and same(API.inspect(proc),link['child']),'超时后未保持原待退目标')
            proc.wait(timeout=remaining(self.request['start'],self.deadline))
        require(proc.returncode is not None,'未取得原进程结果')
        console=None
        if self.console:
            kernel=ct.windll.kernel32
            status=w.DWORD()
            require(kernel.WaitForSingleObject(self.console,1000)==0 and
                    kernel.GetExitCodeProcess(self.console,ct.byref(status)),'控制台退出未知')
            console=status.value
        job=self.observer.job
        require(count_processes(job)==1 and not job_pids(job),'试验作业仍有其他成员')
        claim(self.slot/'reaped.json',dict(pid=proc.pid,object=id(proc),handle=int(proc._handle),begin=begin,end=tick(),
              code=proc.returncode,console=console,remaining=0,original=sha(compact(first)),dispatch_allowed=False))

    def run(self,stack):
        self.cutoff=self.request['start']+LIMIT['target']*HZ
        self.problem=None
        self.sent=False
        try:
            create(self.slot,'target',command(self.slot.name,'target'),self.request,None,self.cutoff,self.packet,self.after)
        except (OSError,ValueError,sp.TimeoutExpired) as exc:
            self.problem=type(exc).__name__
            if self.request['case']=='broken':
                frame=traceback.extract_tb(exc.__traceback__)[-1]
                claim(self.slot/'pipe.json',dict(error=self.problem,errno=getattr(exc,'errno',None),
                      function=frame.name,statement=frame.line,sent=self.sent))
            if isinstance(exc,sp.TimeoutExpired):
                # 让原持有者先记录失败瞬间的作业状态，而非先清理再报零。
                raise
        self.reap()
        return CASES[self.request['case']][1]

    def test_only(self):
        with ExitStack() as self.handles:
            try:
                code=self.execute()
            except sp.TimeoutExpired:
                require(self.request['case']=='timeout','非预期超时')
                self.reap()
                code=CASES['timeout'][1]
            require(self.problem==CASES[self.request['case']][2],'未命中预定故障')
            claim(self.slot/'outcome.json',dict(problem=self.problem,qpc=tick(),holder=code))
            return code


def launch(slot,r,role):
    return create(slot,role,command(slot.name,role),r,None,r['start']+LIMIT[role]*HZ,lambda proc,link:compact(link))


def model(slot,*,replay=False):
    path=slot/'request.json'
    r=load(path)
    if replay and slot.name in HISTORY:
        require(sha(read(regular(path)))==sha(compact(r))==HISTORY[slot.name],'历史故障原请求漂移')
    else:
        require(same(r,request(slot.name,r['case'],r['start'])),'试验来源漂移')
    return r


def short_transfer(slot,r):
    # 在外层→持有者截去最后一字节。另一反例另占用等待文件名，触发真实的排他创建失败。
    proc=None
    def packet(child,link):
        nonlocal proc
        proc=child
        return compact(link)[:-1]
    def after(child,link,raw):
        if r['case']=='lost':
            (slot/'holder-exit.json').mkdir()
    try:
        return create(slot,'holder',command(slot.name,'holder'),r,None,r['start']+LIMIT['holder']*HZ,packet,after)
    except PermissionError as exc:
        require(r['case']=='lost' and exc.errno==errno.EACCES and Path(exc.filename)==slot/'holder-exit.json'
                and proc is not None and proc.returncode==56,'非指定的等待落盘失败')
        claim(slot/'write-error.json',dict(error=exc.errno,pid=proc.pid,object=id(proc),handle=int(proc._handle),
                                          observed=proc.returncode,qpc=tick()))
        return EARLY['lost']


def review_early(slot,r):
    lost=r['case']=='lost'
    name=slot.name
    outer,oe=verify_wait(slot,'outer',command(name,'outer'),r,r['start']+LIMIT['outer']*HZ,EARLY[r['case']])
    link=load(slot/'holder-created.json')
    denied=load(slot/'denied.json')
    pid=link['child']['pid']
    require(link['request']==sha(compact(r)) and link['argv']==command(name,'holder') and link['role']=='holder' and
            link['slot']==name and all(same(outer['child'][k],v) for k,v in link['owner'].items()) and
            link['child']['original_handle'] is True and Path(link['child']['image'])==PYTHON and
            all(same(link['child'][k],v) for k,v in denied['me'].items()) and denied['reason']=='非原父进程管道或交接变化'
            and outer['created']<=link['start']<=link['created']<=denied['qpc']<oe['end'] and
            not read(regular(slot/'holder.log')),'异常移交的原创建链或拒绝证据不符')
    files={'request.json','denied.json'}|{role+suffix for role in ('holder','outer')
                                       for suffix in ('.log','-created.json','-exit.json')}
    if lost:
        collision=slot/'holder-exit.json'
        require(collision.resolve(strict=True)==collision and collision.is_dir() and not collision.is_junction() and
                not collision.is_symlink() and not any(collision.iterdir()),'等待记录不是试验占位目录')
        error=load(slot/'write-error.json')
        require(same(error,dict(error=errno.EACCES,pid=pid,object=link['object'],handle=link['child']['handle'],
                                observed=56,qpc=error['qpc'])) and denied['qpc']<error['qpc']<oe['end'],'等待落盘失败证据不符')
        files.add('write-error.json')
        try:
            failure(slot,slot,r)
        except ValueError as exc:
            require(str(exc)=='文件重定向或非独占副本','并非等待原件被拒绝')
        else:
            raise ValueError('未拒绝非文件等待证据')
    else:
        _,he=verify_wait(slot,'holder',command(name,'holder'),r,r['start']+LIMIT['holder']*HZ,56)
        result=failure(slot,slot,r)
        require(denied['qpc']<he['end']<oe['end'] and result['remaining_reported'] is None and
                same(result['waits'],dict(target=None,holder=dict(code=56,late=False))),'无目标时不能推断原等待或作业已排空')
    require({p.name for p in slot.iterdir()}==files,'异常移交不应有持有者消费、目标或作业记录')
    digest=sha(compact({p.name:None if lost and p.name=='holder-exit.json' else sha(read(regular(p))) for p in slot.iterdir()}))
    return dict(run=name,case=r['case'],waits=[None,None if lost else 56,oe['original_wait']],remaining_reported=None,
                evidence=digest,passed=False,dispatch_allowed=False,retry_allowed=False)


def review(name):
    slot=folder(name)
    r=model(slot,replay=True)
    if r['case'] in EARLY:
        return review_early(slot,r)
    case,start=r['case'],r['start']
    expected,code,problem=CASES[case]
    cutoff=start+LIMIT['target']*HZ
    def get(label):
        return load(slot/(label+'.json'))
    def parent(role):
        return verify_wait(slot,role,command(name,role),r,start+LIMIT[role]*HZ,code)
    outer,oe=parent('outer')
    holder,he=parent('holder')
    child,end=get('target-created'),get('target-exit')
    target=child['child']
    record,done,outcome=get('owner'),get('reaped'),get('outcome')
    ready,returned,pending=get('ready'),get('return'),get('pending')
    pids=[outer['owner']['pid'],outer['child']['pid'],holder['child']['pid'],target['pid']]
    require(len(set(pids))==4 and same(get_once(slot),proof(holder)) and child['argv']==command(name,'target') and
            child['request']==sha(compact(r)) and child['slot']==name and child['role']=='target' and
            target['original_handle'] is True and Path(target['image'])==PYTHON and positive(child['inherited']) and
            positive(target['birth']) and positive(target['handle']) and positive(child['object']),'目标不是原创建')
    for a,b in ((outer['child'],holder['owner']),(holder['child'],child['owner']),(target,ready['me'])):
        require(same({k:a[k] for k in ('pid','birth','original_handle')},b),'父子身份变化')
    require(outer['created']<=holder['start']<=holder['created']<=record['claimed']<=child['start']<=child['created']
            <=ready['qpc']<=pending['observed']<min(cutoff,returned['qpc']) and same(ready['me'],returned['me']) and
            ready['closed'] is (case=='broken') and outcome['problem']==problem and outcome['holder']==code and
            max(done['end'],record['collected'])<=outcome['qpc']<he['end']<oe['end'],'故障、创建或退出次序不符')
    report=pending['report']
    require(report['run']==name and same(report['waits'],dict(target=None,holder=None)) and
            report['remaining_reported'] is report['forced_reported'] is None and
            report['passed'] is report['retry_allowed'] is report['dispatch_allowed'] is False,'缺等待被当作成功')
    binding=dict(pid=target['pid'],handle=target['handle'],object=child['object'])
    late=case in ('late','timeout')
    require(same(end,dict(binding,original_wait=expected,end=end['end'],late=late,
                        created=sha(read(regular(slot/'target-created.json'))))) and (end['end']>=cutoff)==late and
            pending['observed']<=end['end']<=done['begin']<=done['end'] and
            same(done,dict(binding,code=returned['code'],begin=done['begin'],end=done['end'],remaining=0,
                           original=sha(compact(end)),console=0 if 'console' in record else None,dispatch_allowed=False)) and
            same(done['code'],0 if expected is None else expected) and (returned['qpc']>=cutoff)==late and
            returned['qpc']<=(done['end'] if case=='timeout' else end['end']),'目标原等待、迟退或收尾身份不符')
    members={target['pid']}
    if 'console' in record:
        console=record['console']
        require(Path(console['image'])==CONSOLE and positive(console['birth']) and positive(console['handle']) and
                console['pid'] not in pids,'非附属控制台')
        members.add(console['pid'])
    require(record['job_owner']==pids[2] and record['job_children']==len(members) and record['samples']>0 and
            record['job_terminated']==0 and record['dispatch_allowed'] is False and
            same(record['members'],dict(target=[target[k] for k in ('pid','birth','handle')])),'作业身份或计数异常')
    if case=='timeout':
        require(record['error']=='TimeoutExpired' and record['remaining']==len(members)==record['job_active']-1 and
                end['end']<=record['collected']<=done['begin']<returned['qpc'] and
                {pid for event,pid,_ in record['job_events'] if event==6}==members|{pids[2]} and
                all(event==6 for event,_,_ in record['job_events']),'超时现场与后续清理混淆')
    else:
        require(not record.get('error') and record['remaining']==0 and record['job_active']==1 and
                done['end']<=record['collected'] and set(event_counts(record['job_events'],len(members),pids[2]))==members,
                '作业证据未闭合')
    require(read(regular(slot/'target.log'))==(DIAGNOSTIC if case=='stderr' else b''),'不符合预期的目标输出')
    try:
        verify_wait(slot,'target',command(name,'target'),r,cutoff,0)
    except ValueError:
        pass
    else:
        raise ValueError('故障被判为目标按时成功')
    files={'request.json','owner.json','holder.once','ready.json','return.json','pending.json','outcome.json','reaped.json'}
    if case=='broken':
        require(same(get('pipe'),dict(error='OSError',errno=errno.EINVAL,function='create',
                                      statement='proc.stdin.close()',sent=False)),'未在关闭写端时遇到本批断管错误')
        files.add('pipe.json')
    files.update(role+ext for role in LIMIT for ext in ('.log','-created.json','-exit.json'))
    require({p.name for p in slot.iterdir()}==files,'试验原件多余或缺失')
    digest=sha(compact({p.name:sha(read(regular(p))) for p in slot.iterdir()}))
    return dict(run=name,case=case,pids=pids,waits=[expected,code,code],late=late,problem=problem,
                wait_ms=(end['end']-start)/10000,reaped_ms=(done['end']-start)/10000,children=len(members),
                remaining_reported=record['remaining'],cleanup_remaining=done['remaining'],cleanup_code=done['code'],
                evidence=digest,passed=False,dispatch_allowed=False,retry_allowed=False)


def get_once(slot):
    return load(slot/'holder.once')


def main(action,name):
    validate_clock()
    if action in CASES or action in EARLY:
        check_machine(True)
        slot=folder('fault-'+uuid4().hex)
        slot.mkdir(parents=True)
        print('无窗故障试验：',slot.name,action,flush=True)
        with ExitStack() as stack:
            lock_file(stack,SELF,sha(read(regular(SELF))))
            r=request(slot.name,action,tick())
            claim(slot/'request.json',r)
            expected=EARLY[action] if action in EARLY else CASES[action][1]
            require(launch(slot,r,'outer')==expected,'原外层未返回预定失败码')
            print(review(slot.name))
        return 0
    if action=='review':
        print(review(name))
        return 0
    slot=folder(name)
    r=model(slot)
    if action=='target':
        require(Path.cwd()==slot and same(get_once(slot),proof(load(slot/'holder-created.json'))),'缺原持有者')
        return target(slot,r)
    try:
        parent=receive_parent(slot,action,command(name,action),r)
    except ValueError as exc:
        require(action=='holder' and r['case'] in EARLY and str(exc)=='非原父进程管道或交接变化','非预定的交接拒绝')
        claim(slot/'denied.json',dict(reason=str(exc),me=API.current_identity(),qpc=tick()))
        return EARLY['truncated']
    if action=='outer':
        return short_transfer(slot,r) if r['case'] in EARLY else launch(slot,r,'holder')
    require(r['case'] in CASES,'截短交接不得进入持有者')
    return FaultHolder(slot,r,parent,r['start']+LIMIT['holder']*HZ).test_only()


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('--project-pve',action='store_true',required=True)
    parser.add_argument('action',choices=(*CASES,*EARLY,*LIMIT,'review'))
    parser.add_argument('--run')
    a=parser.parse_args()
    require((a.action in CASES or a.action in EARLY)==(a.run is None),'故障试验禁止重用旧槽')
    sys.exit(main(a.action,a.run))
