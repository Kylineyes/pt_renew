"""按父级一次性计划运行独立选线或按键校准，不接受任意目标、坐标或按键。"""
import argparse
from contextlib import ExitStack
import ctypes as ct
import os
from pathlib import Path
import subprocess as sp
import time

from guest_probe import bind_job,count_processes
from guest_runtime import digest,inventory,need,simple_env
from p1_plan import save,lifecycle
from p1_port import pending,witness_member
from p2_check import confirm_selection_caps,confirm_caps
from p2_values import STATES,STEPS
from p2_plan import BASE,BUILDS,check_machine,fresh,idle,load,load_checks,qualify,target
from p2_port import Step
from pve_probe import Observer,check_ports,fresh_profile,job_pids,lock_file,query
from pve_witness import JobEvents,inspect
from read_main import input_stamp
from read_route import handshake,stage,tick


def phases(mode):
    if mode=='transition':
        from p2_transition import ROUTE
        return ROUTE
    if mode=='finish':
        from p2_finish import ROUTE
        return ROUTE
    if mode=='continuation':
        from p2_continuation import ROUTE
        return ROUTE
    if mode=='discard':
        return [('discard-original','business',2),('discard-exit','exit',4)]
    if mode=='chain':
        from chain_build import ROUTE
        return ROUTE
    if mode=='commit':
        return [('commit','values',2)]
    if mode=='values':
        return STEPS
    return [('select','initial',2)] if mode=='select' else [('m','main',2),('t','menu',4),('tab','x',6)]


def frame_count(mode):
    return {'finish':7,'continuation':9,'transition':12}.get(mode,1+2*len(phases(mode)))


def caps(audit,mode,cli,native,runtime):
    if mode in ('select','commit','discard'):
        confirm_selection_caps(audit,cli,native,runtime)
    elif mode in ('values','chain','continuation','finish','transition'):
        confirm_caps(audit,cli,native,runtime,mode)
    else:
        from p2_keys import confirm_key_caps
        confirm_key_caps(audit,cli,native,runtime)


class Owner:
    def __init__(self,permit,sha,ctx):
        self.snapshots,self.previous,self.field_ids = set(),None,None
        self.audit,self.prepare,self.active,self.native,self.api = ctx
        self.mode,self.permit = permit['mode'],permit
        self.exit_timeout = {'chain':95,'continuation':250,'finish':135,'transition':250}.get(self.mode,55)
        self.slot,self.root = Path(permit['slot']),Path(permit['root'])
        self.exe,self.reader,self.arg = target(self.mode)
        clock = ct.c_int64()
        need(ct.windll.kernel32.QueryPerformanceFrequency(ct.byref(clock)) and clock.value>0,'时钟不可核')
        self.hz = clock.value
        self.record = dict(mode=self.mode,build=permit['build'],plan_hash=sha,run=permit['run'],qpc_hz=self.hz,
                           session=os.environ['PI_SESSION_ID'],passed=False,dispatch_allowed=False)
        self.log = self.slot/('selection.jsonl' if self.mode=='select' else 'qt.jsonl')

    def fresh_snapshot(self,snap):
        ident = snap['snapshotId']
        need(self.audit.text(ident) and ident not in self.snapshots,'窗口快照代次重复')
        self.snapshots.add(ident)

    def confirm(self,root,ready,stdout):
        save(self.slot/'hello.raw',stdout)
        caps(self.audit,self.mode,self.audit.decode(stdout),self.audit.read(root/'trace/response-1.raw'),ready['runtimeId'])

    def latest(self):
        with self.log.open('rb') as stream:
            stream.seek(max(0,os.fstat(stream.fileno()).st_size-16384))
            lines = stream.read().split(b'\n')
            need(len(lines)>=2,'探针尚无完整记录')
            return self.audit.decode(lines[-2])

    def await_state(self,phase,*,transfer=None):
        if self.mode=='finish' and phase=='business':
            phase = 'control'
        limit = 6 if self.mode in ('discard','continuation','finish','transition') and phase=='exit' else 2
        if self.mode=='transition' and phase=='await-continuation':
            limit = 8  # 初始两窗背景和首框就绪各有独立的 3500 ms 上限。
        end = time.monotonic()+limit
        while time.monotonic()<end:
            need(self.proc.poll() is None and not self.observer.failure,'探针或作业提前退出')
            row = self.latest()
            if transfer is not None:
                from p2_transition import observe_focus
                need(self.mode=='transition' and phase=='control','非业务放弃后的观察')
                observe_focus(self,row,transfer)
            if self.mode=='select':
                if row['selected'] is (phase=='selected'):
                    return
            elif self.mode in ('commit','chain','discard','continuation','finish','transition'):
                need(row['valid'],'提交探针已拒绝')
                if phase=='await-continuation' and row['event']==phase and row['phase']=='business':
                    return
                if row['phase']==phase and row['ready']:
                    return
            elif row['phase']==phase and row['ready'] and row['keyCount']==STATES[phase][3]:
                return
            time.sleep(.02)
        raise ValueError('超时，未见指定 Qt 状态：'+phase)

    def children_pid(self,name):
        return self.record['identities'][name]['pid']

    def observe(self,server,children,ready,cli_env,stdout):
        self.server,self.children,self.ready,self.cli_env = server,children,ready,cli_env
        record = self.record
        handshake(self.root,record,ready,stdout,self.begin)
        self.runtime = self.api.inspect(server)
        raw = pending(server.stderr)
        save(self.root/'trace/runtime-start.stderr',raw)
        need(fresh_profile(raw) and record['caps'] and record['private_acl'] and record['command_chain']
             and not (self.root/'trace/provider.stderr').read_bytes(),'握手或运行时启动异常')
        record.update(ready=ready,runtime=self.runtime,startup_stderr=self.audit.digest(raw),
                      handles={key:children[key].value for key in ('provider','sidecar')})
        for name,handle in record['handles'].items():
            need(ct.windll.kernel32.GetProcessId(ct.c_void_p(handle))==self.children_pid(name),'桥句柄不符')
        need(self.runtime['pid']==self.children_pid('runtime')==ready['pid'] and
             self.runtime['birth']==record['identities']['runtime']['birth'],'非本次运行时')
        save(self.slot/'routing.json',record)
        record['routing_sha256'] = digest(self.slot/'routing.json')
        for action,phase,frame in phases(self.mode):
            if self.mode in ('continuation','finish','transition'):
                from p2_continuation import observe
                observe(self,frame)
            self.await_state(phase)
            Step(self,action,phase,frame).run()
        record['post_input'] = self.stamp

    def execute(self,data):
        record,root,slot = self.record,self.root,self.slot
        job = bind_job()
        observer = self.observer = Observer(job)
        with ExitStack() as stack:
            observer.events = JobEvents(stack,job)
            dist,node,launcher = stage(root,data,stack,BUILDS[self.mode][0])
            lock_file(stack,self.exe,data['probe'])
            lock_file(stack,self.reader,data['reader'])
            if self.mode in ('discard','continuation','finish','transition'):
                lock_file(stack,self.reader.with_name('discard-reader.ps1'),data['reader_host'])
            qt = self.prepare(slot,'windows')
            need(digest(slot/'A.PCB')==self.audit.BOARD_SHA,'校准板不符')
            lock_file(stack,slot/'A.PCB',self.audit.BOARD_SHA)
            env = dict(simple_env(root),EX030_ROOT=str(root),EX030_READ='1')
            self.reader_env = dict(env)
            target_env = simple_env(slot)
            target_env.update(QT_QPA_PLATFORM='windows',QT_PLUGIN_PATH=qt['QT_PLUGIN_PATH'],
                              PATH=qt['PATH'].split(os.pathsep)[0]+os.pathsep+target_env['PATH'])
            observer.events.drain()
            observer.worker.start()
            try:
                try:
                    inspect(root,env)
                    self.active(2)
                    need(not observer.failure and count_processes(job)==1,'启动前作业异常')
                    check_ports(job_pids(job))
                    record['input_stamp'] = input_stamp()
                    need(record['input_stamp']==self.stamp,'准备时输入改变')
                    record['target_start_ns'] = time.perf_counter_ns()
                    with (slot/'target.log').open('xb') as out,sp.Popen([self.exe,self.arg],cwd=slot,env=target_env,
                           stdin=sp.DEVNULL,stdout=out,stderr=out,creationflags=sp.CREATE_NO_WINDOW) as proc:
                        try:
                            self.proc = proc
                            self.ident = self.api.inspect(proc)
                            record['target'] = dict(self.ident,sha256=digest(self.exe))
                            need(record['target']['sha256']==data['probe'],'已占用的探针摘要变化')
                            need(Path(self.ident['image'])==self.exe,'探针映像变化')
                            witness_member(record,job,'target',self.ident)
                            env.update(EX030_TARGET_PID=str(proc.pid),EX030_TARGET_BIRTH=str(self.ident['birth']))
                            if self.mode in ('discard','continuation','finish','transition'):
                                env['EX030_DISCARD'] = 'two-dialogs' if self.mode=='discard' else self.mode
                            elif self.mode=='chain':
                                env['EX030_CHAIN'] = 'move-seven'
                            elif self.mode=='commit':
                                env['EX030_COMMIT'] = 'move-once'
                            elif self.mode=='select':
                                env['EX030_SELECT'] = 'select-ft-once'
                            else:
                                env['EX030_KEYS'] = 'values' if self.mode=='values' else 'm-t-tab'
                            self.begin = tick()
                            query(root,job,env,launcher,record,node=node,slot=dist,companions=(proc,),on_ready=self.observe,p2=self)
                        finally:
                            try:
                                record['target_wait'] = proc.wait(self.exit_timeout)
                            except sp.TimeoutExpired:
                                record['target_forced'] = True
                                proc.kill()
                                record['target_wait'] = proc.wait(5)
                                raise
                            finally:
                                record['target_wait_ns'] = time.perf_counter_ns()
                finally:
                    try:
                        record['end_input'] = input_stamp()
                    finally:
                        try:
                            observer.finish()
                        finally:
                            if not observer.worker.is_alive():
                                observer.events.collect(record)
                need(record['end_input']==record['post_input'] and inventory(dist)==data['slot'] and
                     digest(slot/'A.PCB')==self.audit.BOARD_SHA,'收尾输入或制品变化')
                lifecycle(root,record['identities'],frame_count(self.mode))
                if self.mode in ('discard','continuation','finish','transition'):
                    if self.mode=='transition':
                        from p2_transition import check_log
                    elif self.mode=='finish':
                        from p2_finish import check_log
                    else:
                        from p2_discard import check_log
                    check_log(self.audit,self.audit.marks(self.log.read_bytes()),slot,root/'trace')
                elif self.mode=='chain':
                    from p2_chain import check_chain
                    check_chain(self.audit,self.audit.marks(self.log.read_bytes()),slot,root/'trace')
                elif self.mode=='commit':
                    from p2_commit import check_events
                    check_events(self.audit,self.audit.marks(self.log.read_bytes()),self.audit.read(slot/'values.json'),root/'trace')
                record['passed'] = True
            except Exception as error:
                record['error'] = str(error)[:240]
                raise
            finally:
                record.update(samples=observer.samples,remaining=count_processes(job)-1)
                if record['remaining']:
                    record['passed'] = False
                save(slot/'route.json',record)
                print('现场收尾：',record['passed'],'剩余子进程：',record['remaining'],flush=True)
        from review_p2 import review
        result = review(self.mode,self.permit['run'],record['plan_hash'],creator=True)
        save(slot/'audit.json',result)
        print(result,flush=True)


def run(mode,name,sha):
    need(os.environ.get('PI_MODEL')=='gpt-6.2-sol' and os.environ.get('PI_REASONING_LEVEL')=='high'
         and os.environ.get('PI_SESSION_ID'),'不是指定的 Pi 操作者')
    data = qualify(mode)
    permit = load(mode,name,sha)
    fresh(permit)
    session = os.environ['PI_SESSION_ID']
    need(session!=permit['owner'] and 0<time.perf_counter_ns()-permit['issued']<300_000_000_000,'自批或计划超时')
    owner = Owner(permit,sha,load_checks())
    try:
        owner.stamp = idle(owner.active)
    except Exception as error:
        save(BASE/(name+'.refused.json'),dict(reason=str(error),session=session,plan_hash=sha))
        raise
    if mode in ('continuation','finish','transition'):
        from continuation_review import journal_path
        owner.record['journal'] = str(journal_path())
    if mode in ('discard','continuation','finish','transition'):
        from discard_outer import command
        outer = owner.audit.read(BASE/(name+'.outer.json'))
        need(outer['parent']['pid']==os.getppid() and outer['plan']==sha and outer['session']==session and
             outer['argv']==command(name,sha,mode) and outer['input_stamp']==owner.stamp,'缺本次独立外层持有者')
        owner.record.update(outer_pid=os.getppid(),holder=owner.api.current_identity())
    save(BASE/(permit['build']+'.once'),dict(run=name,session=session,plan_hash=sha))
    owner.execute(data)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--mode',choices=BUILDS,required=True)
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash',required=True)
    args = parser.parse_args()
    check_machine(args.project_pve)
    run(args.mode,args.run,args.plan_hash)
