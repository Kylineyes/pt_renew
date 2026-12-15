"""H2 专用持有者和无窗资格槽。命令行只运行无窗端或只读复核，不签发正式计划。"""
import argparse
import ctypes as ct
from ctypes import wintypes as w
import os
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
import re
import sys
from threading import Barrier
from uuid import uuid4

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
from guest_probe import bind_job, count_processes
from h2_candidate import parse, pinned, read, require, sha
from h2_dual import HZ
from h2_entry_check import (API, BASE as ENTRY, CHECK, MODE, OUT, PIN, PYTHON, VERSION, checker_args,
                            compact, environment, message, ticket, verify)
from h2_late_build import save
from h2_ownership import (claim, create, load, parent_identity, receive_parent, remaining, same, settlement,
                          validate_clock, verify_wait)
from h2_runtime import BASE
from p1_port import witness_member
from p2_continuation import regular
from pve_build import check_machine
from pve_probe import Observer, job_pids, lock_file
from pve_witness import JobEvents
from read_route import tick

EVIDENCE=BASE/'transition/h2-owner'
CASES={'race':0,'birth':8}
ROLES=('left','right')
LOST=17


def provenance():
    # 归一换行以兼容 Git Windows 工作树；不对执行文件、输入或现场原件归一化。
    return {p.name:sha(read(regular(p)).replace(b'\r\n',b'\n')) for p in (SELF,SELF.with_name('h2_ownership.py'))}


def check_path(name):
    require(re.fullmatch('check-[a-f0-9]{32}',name),'仅接受独立无窗槽')
    path=EVIDENCE/name
    require(path.resolve()==path and not path.is_symlink() and not path.is_junction(),'无窗槽重定向')
    return path


def args(name,role):
    check_path(name)
    require(role in ROLES,'非核验角色')
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--project-pve','--child',name,role]


def request_for(name,case,start):
    check_path(name)
    require(case in CASES and type(start) is int and start>0,'未知核验用途或起点')
    manifest=parse(pinned(ENTRY/'manifest.json',PIN))
    return dict(name=name,case=case,start=start,pin=PIN,image=manifest['artifacts'][CHECK][1],
                scope='h2-owner-no-window',scripts=provenance(),dispatch_allowed=False)


def proof(parent):
    return dict(role=parent['role'],run=parent['slot'],request=parent['request'],parent=sha(compact(parent)))


CONSOLE=Path(os.environ['SystemRoot'])/'System32/conhost.exe'


def hold_console(stack,job,target,record):
    # 只在无窗目标阻塞于入口管道时核对本作业内附带的控制台，不把额外 PID 当作目标。
    members=job_pids(job)
    require(target in members and len(members)<=2,'无窗作业缺目标或成员过多')
    if members=={target}:
        return None
    pid,=members-{target}
    kernel=ct.WinDLL('kernel32',use_last_error=True)
    kernel.OpenProcess.restype=w.HANDLE
    handle=w.HANDLE(kernel.OpenProcess(0x101000,False,pid))
    require(handle.value,'无法见证附属控制台')
    stack.callback(kernel.CloseHandle,handle)
    path=ct.create_unicode_buffer(32768)
    size=w.DWORD(len(path))
    inside=w.BOOL()
    times=[ct.c_uint64() for _ in range(4)]
    require(kernel.IsProcessInJob(handle,w.HANDLE(job),ct.byref(inside)) and inside.value and
            kernel.GetProcessId(handle)==pid and kernel.QueryFullProcessImageNameW(handle,0,path,ct.byref(size)) and
            Path(path.value)==CONSOLE and kernel.GetProcessTimes(handle,*(ct.byref(t) for t in times)) and
            kernel.WaitForSingleObject(handle,0)==258 and members==job_pids(job),'附属进程非原作业系统控制台')
    record['console']=dict(pid=pid,birth=times[0].value,image=path.value,handle=handle.value)
    return handle


class Holder:
    """从原父管道取得一次交接。无窗端和可见端共用消费、作业、原进程和退出收集。"""
    def __init__(self,slot,request,parent,deadline):
        self.slot,self.request,self.parent=slot,request,parent
        self.deadline=deadline
        self.api=API
        self.hz=HZ
        self.record=dict(role=parent['role'],dispatch_allowed=False)
        self.used=False

    def check_owner(self):
        parent_identity(self.parent['inherited'],self.parent['owner'])
        remaining(self.request['start'],self.deadline)
        require(not self.observer.failure and self.observer.worker.is_alive() and
                same(load(self.slot/'holder.once'),proof(self.parent)),'持有者失去消费凭据或作业观察失败')

    def execute(self):
        require(not self.used,'同一持有者不能再次申请')
        self.used=True
        remaining(self.request['start'],self.deadline)
        self.record['attempt']=tick()
        try:
            claim(self.slot/'holder.once',proof(self.parent))
        except FileExistsError:
            return LOST
        job=bind_job()
        observer=self.observer=Observer(job)
        record=self.record
        record['claimed']=tick()
        with ExitStack() as stack:
            lock_file(stack,self.slot/'holder.once',sha(compact(proof(self.parent))))
            observer.events=JobEvents(stack,job)
            observer.worker.start()
            try:
                try:
                    self.check_owner()
                    code=self.run(stack)
                    self.check_owner()
                finally:
                    observer.finish()
                require(count_processes(job)==1,'作业子进程未全部退场')
            except BaseException as exc:
                record['error']=type(exc).__name__
                raise
            finally:
                if not observer.worker.is_alive():
                    observer.events.collect(record)
                record.update(samples=observer.samples,remaining=count_processes(job)-1,collected=tick())
                save(self.slot/'owner.json',record)
        remaining(self.request['start'],self.deadline)
        return code

    def run(self,stack):
        # 核验端绝不接受外部给定的映像、平台、运行时或窗口参数。
        r=self.request
        require(same(r,request_for(self.slot.name,r['case'],r['start'])) and self.slot==check_path(r['name']),
                '无窗请求或映像变化')
        lock_file(stack,OUT/CHECK,r['image'])
        plan=ticket(self.slot,'positive',API.current_identity(),r['start'],r['image'])
        save(self.slot/'entry.json',compact(plan))
        console=None
        def packet(proc,launch):
            nonlocal console
            self.check_owner()
            # 隐藏控制台晚于 CreateProcess 返回；握手前给启动固定 100 ms，仍在原预算内。
            require(ct.windll.kernel32.WaitForSingleObject(w.HANDLE(int(proc._handle)),100)==258,'无窗目标提前退出')
            console=hold_console(stack,self.observer.job,proc.pid,self.record)
            witness_member(self.record,self.observer.job,'target',launch['child'])
            return message(plan,r['case'],launch['child'],launch['inherited'])
        code=create(self.slot,'target',checker_args(),r,environment(self.slot),self.deadline,packet)
        if console:
            kernel=ct.windll.kernel32
            status=w.DWORD()
            require(kernel.WaitForSingleObject(console,1000)==0 and kernel.GetExitCodeProcess(console,ct.byref(status))
                    and status.value==0,'附属控制台未正常退出')
            self.record['console']['wait']=status.value
        return code


def child(name,role):
    slot=check_path(name)
    r=load(slot/'request.json')
    require(same(r,request_for(name,r['case'],r['start'])),'无窗请求不符')
    parent=receive_parent(slot,role,args(name,role),r)
    return Holder(slot,r,parent,r['start']+40*HZ).execute()


def review(name):
    slot=check_path(name)
    r=load(slot/'request.json')
    require(same(r,request_for(name,r['case'],r['start'])),'非本批核验')
    deadline=r['start']+40*HZ
    winner=load(slot/'holder.once')['role']
    expected=CASES[r['case']]
    record,result=settlement(slot,r,winner,args(name,winner),checker_args(),deadline,expected,MODE)
    parent=load(slot/(winner+'-created.json'))
    members={result['pids'][-1]}
    if 'console' in record:
        c=record['console']
        require(Path(c['image'])==CONSOLE and c['birth']>0 and c['handle']>0 and same(c['wait'],0) and
                c['pid'] not in members,'控制台见证异常')
        members.add(c['pid'])
    seen={pid for event,pid,_ in record['job_events'] if event==6 and pid!=record['job_owner']}
    require(same(load(slot/'holder.once'),proof(parent)) and record['job_children']==len(members) and seen==members and
            set(record['members'])=={'target'},'非唯一消费或创建了额外子进程')
    roles=ROLES if r['case']=='race' else ('left',)
    require(winner in roles,'错误的持有者')
    files={'request.json','holder.once','owner.json','entry.json'}
    for role in (*roles,'target'):
        files.update(role+suffix for suffix in ('.log','-created.json','-exit.json'))
    if r['case']=='race':
        files.add('entry-consumed.json')
        other,=set(roles)-{winner}
        loser,end=verify_wait(slot,other,args(name,other),r,deadline,LOST)
        require(same(loser['owner'],parent['owner']) and loser['child']['pid']!=parent['child']['pid'] and
                max(parent['created'],loser['created'])<=record['attempt']<=min(record['claimed'],end['end']),'竞争进程非同一原父或未同时就绪')
        result['other_wait']=end['original_wait']
    require({f.name for f in slot.iterdir()}==files,'证据集合异常或反例错误消费入口')
    return dict(result,case=r['case'],winner=winner)


def qualify(case):
    verify(VERSION,PIN)
    slot=check_path('check-'+uuid4().hex)
    slot.mkdir(parents=True)
    print('无窗持有者：',slot.name,case,flush=True)
    r=request_for(slot.name,case,tick())
    save(slot/'request.json',r)
    roles=ROLES if case=='race' else ('left',)
    gate=Barrier(len(roles),timeout=10)
    def release(proc,launch):
        # 两个原 Popen 都就绪后才交接；胜负由独占文件的实际创建决定。
        gate.wait()
        return compact(launch)
    def launch(role):
        return create(slot,role,args(slot.name,role),r,None,r['start']+40*HZ,release)
    with ThreadPoolExecutor(len(roles)) as pool:
        codes=list(pool.map(launch,roles))
    require(sorted(codes)==([0,LOST] if case=='race' else [8]),'竞争或拒绝原退出码不符')
    return review(slot.name)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true',required=True)
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--child',nargs=2)
    group.add_argument('--qualify',choices=CASES)
    group.add_argument('--review')
    a=parser.parse_args()
    validate_clock()
    if a.child:
        sys.exit(child(*a.child))
    check_machine(a.project_pve)
    print(review(a.review) if a.review else qualify(a.qualify))
