"""四阶段真实只读端口。仅依赖本次进程、原始流和新快照，不提供输入方法。"""
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
from ctypes import wintypes as w
import json
import msvcrt
import subprocess as sp
import time

from guest_probe import check_pipe
from guest_runtime import need
from p1_plan import STAGES, save
from read_main import READER, input_stamp, preload, rows
from read_route import trace


def witness_member(record,job,label,identity):
    # 使用刚核实的存活原句柄；作业通知本身没有出生时间。
    inside = w.BOOL()
    handle = w.HANDLE(identity['handle'])
    need(identity['original_handle'] is True and ct.windll.kernel32.IsProcessInJob(handle,w.HANDLE(job),ct.byref(inside))
         and inside.value,'原进程不属于本槽作业：'+label)
    members = record.setdefault('members',{})
    need(label not in members,'重复进程角色：'+label)
    members[label] = [identity[k] for k in ('pid','birth','handle')]


def pending(stream):
    # 仅在服务还存活时取出此刻管道中的原字节，退出时另核尾部。
    count = w.DWORD()
    handle = w.HANDLE(msvcrt.get_osfhandle(stream.fileno()))
    need(ct.windll.kernel32.PeekNamedPipe(handle,None,0,None,ct.byref(count),None),'运行时错误管道不可读')
    return stream.read(count.value) if count.value else b''


def correlation(run,ready,pids,cli,req,native,qpc,digest):
    # 仅关联真实原帧；RPC 和提供方的关联、来源、时序已由 trace 先核对。
    return dict(run=run,runtimeId=ready['runtimeId'],runtimePid=ready['pid'],endpoint=ready['endpoint'],
                backend='windows-uia',attempts=1,cliId=cli['id'],cliSnapshotId=cli['result']['snapshot']['id'],
                nativeRequestId=json.loads(req)['requestId'],nativeSnapshotId=json.loads(native)['snapshot']['snapshotId'],
                requestSha256=digest(req),responseSha256=digest(native),qpc=qpc,**pids)


def drain(process,label,mark,remaining,blobs,info):
    # 时限内只等剩余预算。超期后的读取仅为排空与保全，不允许重算或继续下一阶段。
    def read(stream,key):
        with stream:
            first = stream.read(1)
            try:
                if first and key=='stdout':
                    mark(label+'_first')
            finally:
                blobs[label+('.raw' if key=='stdout' else '.stderr')] = first+stream.read()
            mark(label+'_'+key+'_eof')
    with ThreadPoolExecutor(2) as pool:
        output = [pool.submit(read,getattr(process,k),k) for k in ('stdout','stderr')]
        try:
            info.update(wait=process.wait(remaining()/1e9),timeout=False)
            mark(label+'_waited')
            for task in output:
                task.result(remaining()/1e9)
            mark(label+'_complete')
        except BaseException:
            info['timeout'] = True
            try:
                info['wait'] = process.wait(5)
            except sp.TimeoutExpired:
                process.kill()
                info.update(wait=process.wait(5),forced=True)
            raise


class Port:
    def __init__(self,ctx,capture,clock,session,root,slot,record,target,server,children,ready,observer,cli_env,reader_env):
        self.audit,_,self.active,self.win,self.api = ctx
        self.capture,self.clock,self.session = capture,clock,session
        self.root,self.slot,self.record = root,slot,record
        self.target,self.server,self.children = target,server,children
        self.route,self.observer = ready,observer
        self.cli_env,self.reader_env = cli_env,reader_env
        witness_member(record,observer.job,'target',record['target'])
        self.helper = None
        self.next = 0
        self.blobs,self.waits = {},{}

    def ready(self,stage):
        need(self.next<len(STAGES) and STAGES[self.next]==stage and self.helper is None,'阶段已使用或次序错误')
        self.next += 1
        self.blobs,self.waits = {},{}
        self.sent = False
        self.phase = stage
        end = time.monotonic()+21
        while True:
            state = dict(phase=stage,at=time.perf_counter_ns(),target_exit=self.target.poll(),
                         observer_failed=self.observer.failure is not None,input_changed=input_stamp()!=self.record['input_stamp'],
                         expired=time.monotonic()>=end)
            self.record['ready_check'] = state
            need(not state['expired'],'等待校准阶段超时')
            need(state['target_exit'] is None,'校准器提前退出')
            need(not state['observer_failed'],'作业观察器拒绝')
            need(not state['input_changed'],'校准阶段前输入标记改变')
            log = rows(self.slot)
            if log and log[-1]['phase']==stage:
                break
            time.sleep(.04)
        self.active(2)
        argv = [str(READER),stage,'batch']
        self.helper = sp.Popen(argv,cwd=self.slot,env=self.reader_env,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,
                               creationflags=sp.CREATE_NO_WINDOW,bufsize=0)
        raw = self.blobs['reader.preload'] = preload(self.helper,stage)
        stamp = self.clock()
        self.reader = dict(self.api.inspect(self.helper),sha256=self.audit.READER)
        witness_member(self.record,self.observer.job,stage+'.reader',self.reader)
        self.waits['reader'] = dict(self.reader,argv=argv)
        return self.capture.Readiness(self.reader,stamp,raw)

    def guard(self,stage):
        self.active(2)
        need(not self.observer.failure and input_stamp()==self.record['input_stamp'] and
             self.api.inspect(self.target)==self.record['target'],'输入、目标或观察器改变')
        check_pipe(self.route,self.server)
        need(all(ct.windll.kernel32.WaitForSingleObject(h,0)==258 for h in self.children.values()),'桥成员退出')
        runtime = dict(self.api.inspect(self.server),sha256=self.session.runtime['sha256'])
        provider = self.children['provider']
        need(provider.value==self.session.provider['handle'] and
             ct.windll.kernel32.GetProcessId(provider)==self.session.provider['pid'],'提供方非原句柄')
        log = rows(self.slot)
        row = log[-1]
        main,other = int(row['main']),int(row['other'])
        hwnd = other if stage in ('x','values') else main
        need(row['phase']==stage and row['pid']==self.target.pid and self.win.foreground()==hwnd
             and self.win.focus(hwnd)==hwnd,'非本阶段自然前景或焦点改变')
        user = self.win.load()
        windows,threads = [],[]
        for h in [main]+([other] if other else []):
            pid = w.DWORD()
            thread = user.GetWindowThreadProcessId(h,ct.byref(pid))
            need(pid.value==self.target.pid and thread==row['thread'] and user.GetAncestor(h,2)==h,
                 '非本次目标窗口或 GUI 线程')
            windows.append(self.win.window(h))
            threads.append(thread)
        need(self.win.foreground()==hwnd and self.win.focus(hwnd)==hwnd and input_stamp()==self.record['input_stamp'],
             '守卫期间焦点或输入改变')
        return dict(target=self.session.target,runtime=runtime,provider=self.session.provider,endpoint=self.route['endpoint'],
                    input=self.record['input_stamp'],hwnd=hwnd,active=hwnd,native=hwnd,front=True,qtFront=row['front'],
                    ms=row['ms'],windows=windows,threads=threads,
                    qt={k:v for k,v in row.items() if k not in ('ms','front')}),log

    def pair(self,plan,mark,remaining):
        need(not self.sent and plan.stage==self.phase and self.helper.pid==plan.reader_pid and
             tuple(self.helper.args)==plan.reader_argv,'重复调用或读取器未绑定')
        self.sent = True
        reader = self.waits['reader']
        reader['line'] = plan.reader_line.decode('ascii')
        need(self.api.inspect(self.helper)=={k:v for k,v in self.reader.items() if k!='sha256'},'助手进程改变')
        folder = self.root/'trace'
        guard = dict(phase=plan.stage,frame=self.next+1,provider=self.session.provider['pid'],
                     sidecar=self.record['identities']['sidecar']['pid'],target=str(self.target.pid),
                     hwnd=int(plan.reader_line.decode().split(':')[-1]))
        save(folder/(plan.stage+'.guard'),guard)
        origin = self.clock()
        mark('cli_publish')
        with sp.Popen(plan.argv,cwd=self.root,env=self.cli_env,stdin=sp.DEVNULL,stdout=sp.PIPE,stderr=sp.PIPE,
                      creationflags=sp.CREATE_NO_WINDOW,bufsize=0) as client:
            cli = self.waits['cli'] = dict(self.api.inspect(client),sha256=self.session.files['cli']['sha256'],
                                           argv=list(client.args))
            witness_member(self.record,self.observer.job,plan.stage+'.cli',cli)
            mark('cli_created')
            with ThreadPoolExecutor(2) as pool:
                first = pool.submit(drain,client,'cli',mark,remaining,self.blobs,cli)
                mark('reader_publish')
                need(self.helper.stdin.write(plan.reader_line)==len(plan.reader_line),'读取器发布不完整')
                self.helper.stdin.close()
                second = pool.submit(drain,self.helper,'reader',mark,remaining,self.blobs,reader)
                first.result(remaining()/1e9)
                second.result(remaining()/1e9)
        self.blobs['runtime.stderr'] = pending(self.server.stderr)
        need(self.audit.read(folder/(plan.stage+'.sent'))==guard,'侧车未确认同一阶段的唯一读窗')
        self.blobs['provider.stderr'] = (folder/'provider.stderr').read_bytes()
        raw = self.audit.decode(self.blobs['cli.raw'])
        qpc,req,resp = trace(self.root,self.next+1,self.record,raw,'computer.getAppState',origin[1],self.clock()[2])
        self.blobs.update({'provider-request.raw':req,'provider.raw':resp})
        for key,method in [('worktrees','worktree.list'),('folderWorkspaces','folderWorkspace.list')]:
            item = self.audit.read(folder/f'catalog-{self.next}-{key}.json')
            need(item['runtimePid']==self.server.pid and item['method']==method and item['empty'] is True
                 and origin[1]<=item['received']<=qpc['runtime_received'],'非本阶段原空目录查询')
        pids = dict(providerPid=self.session.provider['pid'],cliPid=cli['pid'],readerPid=reader['pid'])
        joined = correlation(self.slot.name,self.route,pids,raw,req,resp,qpc,self.audit.digest)
        self.blobs['runtime.raw'] = json.dumps(joined).encode()
        stamps = {k:self.clock.imported(v,origin) for k,v in qpc.items()}
        return self.capture.Reply(cli,reader,self.blobs,stamps)

    def retain(self,stage,record,blobs,error):
        # 超时也保存原流与等待结果；失败不填充缺少的回执或时刻。
        if self.helper is not None:
            with self.helper as helper:
                if not helper.stdin.closed:
                    helper.stdin.close()
                if not helper.stdout.closed:
                    helper.stdin = None
                    try:
                        out,err = helper.communicate(timeout=5)
                    except sp.TimeoutExpired:
                        helper.kill()
                        out,err = helper.communicate(timeout=5)
                    self.blobs.update({'reader.raw':out,'reader.stderr':err})
            self.helper = None
        if error is not None:
            # 未按期交给计时核心的原始 CLI、读取器和桥记录仍需可追溯。
            folder = self.root/'trace'
            for name,key in [('provider-request.raw',f'request-{self.next+1}.raw'),
                             ('provider.raw',f'response-{self.next+1}.raw'),('provider.stderr','provider.stderr')]:
                if name not in self.blobs and (folder/key).exists():
                    self.blobs[name] = (folder/key).read_bytes()
        for key,data in (blobs|self.blobs).items():
            save(self.slot/(stage+'.'+key),data)
        if error is not None:
            record.update(failure=type(error).__name__,partial=self.waits)
        save(self.slot/(stage+'.json'),record)
