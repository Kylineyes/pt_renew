"""项目 PVE 客体的只读资格查询。仅允许新槽，不能用于真实窗口采样。"""
import argparse
from contextlib import ExitStack
import ctypes as ct
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
from threading import Event, Thread
from time import monotonic, perf_counter_ns
from uuid import uuid4

from guest_probe import accept_ready, bind_job, check_pipe, configure, confirm_caps, count_processes
from guest_runtime import COMMIT, TOOLS, digest, inventory, need, simple_env
from pve_build import BASE, ROOT, check_machine, check_source, environment
from pve_witness import SHELL, JobEvents, attest, identify, inspect

DIST = ROOT/'dist'
SLOT = DIST/'orcad'
NODE = DIST/'runtimes'/('node-'+TOOLS['node'][3])/'node.exe'
PROVIDER = BASE/'overlay/bin/runtime.ps1'
CRITICAL = ['bin/orca.exe','out/cli/index.js','orcad-server.js','computer-sidecar.js','windows-security.node',
            'windows-process-tree.node','.runtime-node','.server-target','.version','out/package.json']


def material():
    data = inventory(SLOT)
    need(set(CRITICAL)<=data.keys() and 'bin/orca-launcher.cfg' not in data,'制品入口不全或带有配置')
    need((SLOT/'.server-target').read_text().strip()=='win32-x64','制品平台不符')
    need((SLOT/'.runtime-node').read_text().strip()==digest(NODE)==TOOLS['node'][3],'Node 引用不符')
    package = json.loads((SLOT/'out/package.json').read_bytes())
    need(package['version']=='1.4.284' and package['commit']==COMMIT,'来源版本不符')
    return {'slot':data,'provider':digest(PROVIDER),'node':digest(NODE)}


def seal():
    check_source(ROOT/'src',environment(ROOT))
    data = material()
    path = DIST/('build-'+(SLOT/'.version').read_text().strip()+'.json')
    with path.open('x',encoding='utf-8') as f:
        json.dump(data,f,sort_keys=True,indent=2)
    print(path.name,len(data['slot']),digest(path))


def lock_file(stack,path,expected):
    api = ct.WinDLL('kernel32',use_last_error=True)
    api.CreateFileW.restype = w.HANDLE
    api.CreateFileW.argtypes = [w.LPCWSTR,w.DWORD,w.DWORD,ct.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
    h = api.CreateFileW(str(path),0x80000000,1,None,3,0,None)
    need(h!=w.HANDLE(-1).value,'不能占用文件：'+path.name)
    stack.callback(api.CloseHandle,w.HANDLE(h))
    need(digest(path)==expected,'占用时文件内容变化')


def job_pids(job):
    # 只保留本作业的进程号，不收集系统中其它进程的身份或连接。仅限 x64。
    buf = (ct.c_uint64*65)()
    ok = ct.windll.kernel32.QueryInformationJobObject(w.HANDLE(job),3,ct.byref(buf),ct.sizeof(buf),None)
    count = buf[0]>>32
    need(ok and 1<=count<=64 and count==buf[0]&0xffffffff,'作业成员清单不全')
    return set(buf[1:count+1])-{os.getpid()}


def hold_children(stack,job,server,*,node=NODE,companions=()):
    """CLI 返回后保留常驻子进程原句柄。退出后不按 PID 补查。"""
    api = ct.WinDLL('kernel32',use_last_error=True)
    api.OpenProcess.restype = w.HANDLE
    expected = {'sidecar':node, 'provider':SHELL}
    found = {}
    members = job_pids(job)
    need(server in members,'运行时不属于本次作业')
    for companion in companions:
        need(companion.pid in members and companion.poll() is None,'已登记的校准进程不在本作业')
    for pid in members-{server}-{p.pid for p in companions}:
        handle = w.HANDLE(api.OpenProcess(0x101000,False,pid))  # 同步与有限查询
        need(handle.value,'无法持有作业进程')
        stack.callback(api.CloseHandle,handle)
        path = ct.create_unicode_buffer(32768)
        length = w.DWORD(len(path))
        belongs = w.BOOL()
        need(api.IsProcessInJob(handle,w.HANDLE(job),ct.byref(belongs)) and belongs.value and
             api.QueryFullProcessImageNameW(handle,0,path,ct.byref(length)) and
             api.WaitForSingleObject(handle,0)==258,'作业进程身份已变化')
        # Windows 可能为隐藏的控制台进程附带系统控制台宿主；同样保留句柄并检查退出。
        if Path(path.value)==Path(os.environ['SystemRoot'])/'System32/conhost.exe':
            found['console'+str(len(found))] = handle
            continue
        for label,exe in expected.items():
            if Path(path.value)==exe:
                need(label not in found,'常驻实例重复：'+label)
                found[label] = handle
                break
        else:
            raise ValueError('能力查询完成后有未识别的常驻进程：'+Path(path.value).name)
    need(expected.keys()<=found.keys() and members==job_pids(job),'常驻进程不全或变化')
    return found


def wait_children(children,record):
    api = ct.windll.kernel32
    for label,handle in children.items():
        code = w.DWORD()
        need(api.WaitForSingleObject(handle,0)==0 and api.GetExitCodeProcess(handle,ct.byref(code)),
             '子进程尚未退出：'+label)
        record[label+'_wait'] = code.value
        need(code.value==0,'子进程退出异常：'+label)


def check_ports(pids):
    api = ct.windll.iphlpapi
    for af,width,func,kind in [(2,6,api.GetExtendedTcpTable,3),(23,14,api.GetExtendedTcpTable,3),
                               (2,3,api.GetExtendedUdpTable,1),(23,7,api.GetExtendedUdpTable,1)]:
        buf = (w.DWORD*32768)()
        size = w.DWORD(ct.sizeof(buf))
        result = func(ct.byref(buf),ct.byref(size),False,af,kind,0)
        need(not result and (1+width*buf[0])*4<=size.value,'端口快照不完整')
        need(not any(buf[i*width] in pids for i in range(1,buf[0]+1)),'候选作业出现网络监听或 UDP 端点')


class Observer:
    """抽样不能证明两次检查之间没有短暂监听，结果不能用于正式放行。"""
    def __init__(self,job):
        self.events = None
        self.job = job
        self.stop = Event()
        self.failure = None
        self.samples = 0
        self.seen = set()
        self.worker = Thread(target=self.observe,daemon=True)

    def observe(self):
        try:
            while not self.stop.is_set():
                self.events.drain()
                now = job_pids(self.job)
                check_ports(now)
                self.samples += 1
                self.seen |= now
                self.stop.wait(.02)
        except Exception as error:
            self.failure = error

    def finish(self):
        self.stop.set()
        self.worker.join(2)
        need(not self.worker.is_alive() and self.samples,'无完整作业抽样')
        if self.failure:
            raise self.failure


def verify_stage(env,root):
    need(not any(k.startswith(('NODE_','ELECTRON_','ORCAD_','PS')) for k in env),'存在非本槽启动参数')
    for k in ('HOME','APPDATA','USERPROFILE','LOCALAPPDATA','ORCA_USER_DATA','ORCA_USER_DATA_PATH','TEMP','TMP'):
        need(os.path.commonpath([root,env[k]])==str(root),'存在外部工作路径')
    need(env.get('EX030_PROBE_ONLY')=='1' and not any(k.startswith('EX030_TARGET') for k in env),'资格范围不符')


def fresh_profile(diagnostic):
    # 上游 serve-stdout-boundary 的时间戳与 orcad-profile-state-telemetry 的唯一新建声明。
    stamp = rb'\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z '
    event = (b'[orcad-telemetry] {"event":"profile_state_authority_selected","backend":"sqlite",'
             b'"classification":"neither","authority_mode":"sqlite-established","runtime":"orcad","migrated":false}\n')
    return re.fullmatch(stamp+re.escape(event),diagnostic) is not None


def diagnostic_summary(diagnostic):
    # 仅保留已知来源、行长、固定事件名及归一摘要。不能因识别了某一行而放行额外输出。
    import hashlib
    rows = []
    for line in diagnostic.splitlines(keepends=True):
        body = re.sub(rb'^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z ',b'',line)
        source = next((s for s in ('computer-use','orcad-telemetry','telemetry-cohort','runtime','orcad')
                       if body.startswith(('['+s+'] ').encode())), 'unknown')
        event = re.match(rb'^\[orcad-telemetry\] \{"event":"([a-z_]{1,64})"',body)
        rows.append(dict(source=source,bytes=len(line),event=event[1].decode() if event else None,
                         profile=fresh_profile(line),digest=hashlib.sha256(body).hexdigest()))
    return rows


def cli_cache(root,env):
    # 仅 CLI 的两次原始启动使用同槽 Node 编译缓存，不向服务、侧车或提供方传递。
    need(not any(k.upper().startswith('NODE_') for k in env),'不接受继承的 Node 选项')
    folder = root/'cache/cli-compile'
    need(folder.resolve()==folder and not folder.exists(),'编译缓存非新建或重定向')
    folder.mkdir(mode=0o700)
    return dict(env,NODE_COMPILE_CACHE=str(folder))


def capabilities(launcher,root,env,job,record):
    argv = [launcher,'computer','capabilities','--environment','local','--json']
    with sp.Popen(argv,cwd=root,env=env,stdout=sp.PIPE,stderr=sp.PIPE,stdin=sp.DEVNULL,
                  creationflags=sp.CREATE_NO_WINDOW) as child:
        try:
            record['launcher'] = identify(w.HANDLE(int(child._handle)),launcher,job)
            stdout,stderr = child.communicate(timeout=35)
            return sp.CompletedProcess(argv,child.returncode,stdout,stderr)
        finally:
            if child.poll() is None:
                child.kill()
                child.wait(5)
                record['cli_forced'] = True


def query(root,job,env,launcher,record,*,node=NODE,slot=SLOT,companions=(),on_ready=None,p2=None):
    record['runtime_start_ns'] = perf_counter_ns()
    with ExitStack() as handles, sp.Popen([node,slot/'orcad-server.js'],cwd=root,env=env,stdin=sp.PIPE,stdout=sp.PIPE,
                  stderr=sp.PIPE,creationflags=sp.CREATE_NO_WINDOW) as server:
        try:
            lines = []
            reader = Thread(target=lambda:lines.append(server.stdout.readline(4097)),daemon=True)
            reader.start()
            reader.join(35)
            need(not reader.is_alive() and lines and lines[0].endswith(b'\n'),'就绪超时或不完整')
            ready = accept_ready(lines[0],server.pid)
            check_pipe(ready,server)
            initial = identify(w.HANDLE(int(server._handle)),node,job)
            record.update(server=server.pid,pipe_owner=True)
            check_ports(job_pids(job))
            cli_env = dict(env,EX030_RUNTIME_PID=str(server.pid),EX030_PIPE=ready['endpoint'],
                           ORCA_RUNTIME_SOURCE_ID=ready['source'],ORCA_RUNTIME_SOURCE_INCARNATION=ready['runtimeId'],
                           ORCA_RUNTIME_SOURCE_PROFILE_PATH=str(root/'profile'))
            if env.get('EX030_READ')=='1':
                cli_env = cli_cache(root,cli_env)
            reply = capabilities(launcher,root,cli_env,job,record)
            record.update(cli_wait=reply.returncode,cli_stderr_bytes=len(reply.stderr))
            check_pipe(ready,server)
            try:
                if p2 is None:
                    confirm_caps(reply.stdout,ready['runtimeId'])
                else:
                    need(len(companions)==1 and on_ready and not env.get('EX030_PROBE_ONLY'),'非独立动作校准')
                    p2.confirm(root,ready,reply.stdout)
                record['caps'] = True
                # 启动器已退出，给临时控制台宿主一次固定收尾时间；不重发请求，不重取失败身份。
                # 仅用于资格查询，不得从 P1 计时中扣减。
                need(ct.windll.kernel32.WaitForSingleObject(w.HANDLE(int(server._handle)),150)==258,
                     '启动器退场期间运行时已退出')
                children = hold_children(handles,job,server.pid,node=node,companions=companions)
                identities = attest(root,env,job,server,children,node,slot)
                need(identities['runtime']==initial,'运行时身份变化')
                record.update(identities=identities,private_acl=True,command_chain=True)
                check_pipe(ready,server)
                check_ports(job_pids(job))
                need(reply.returncode==0 and not reply.stderr,'CLI 未正常返回')
                if 'NODE_COMPILE_CACHE' in cli_env:
                    folder = Path(cli_env['NODE_COMPILE_CACHE'])
                    files = inventory(folder)
                    need(files and len(files)<=32,'能力查询未生成预期的编译缓存')
                    for relative,sha in files.items():
                        lock_file(handles,folder/relative,sha)
                    record['cli_cache'] = files
                observation_error = None
                if on_ready is not None:
                    # 观察未通过仍核退出，禁止以清理成功覆盖原拒绝。
                    try:
                        on_ready(server,children,ready,cli_env,reply.stdout)
                        check_pipe(ready,server)
                        check_ports(job_pids(job))
                    except Exception as error:
                        observation_error = error
                        record['observation_error'] = type(error).__name__
            finally:
                server.stdin.write(b'stop\n')
                server.stdin.close()
                record['runtime_wait'] = server.wait(15)
                record['runtime_wait_ns'] = perf_counter_ns()
            # 七步探针的失败自退上界为 90 秒。此处只保全原等待，不延长取样或发出期限。
            wait_limit = 95 if p2 is not None and p2.mode=='chain' else 55
            if p2 is not None and p2.mode in ('continuation','finish'):
                wait_limit = 250 if p2.mode=='continuation' else 135  # 仅等探针主动取消，不延长投递时限。
            companion_codes = [process.wait(timeout=wait_limit) for process in companions]
            wait_children(children,record)
            record['children_wait_ns'] = perf_counter_ns()
            need(count_processes(job)==1,'仍有本槽后代')
            diagnostic = server.stderr.read()
            if 'startup_stderr' in record:
                startup = (root/'trace/runtime-start.stderr').read_bytes()
                need(fresh_profile(startup) and digest(root/'trace/runtime-start.stderr')==record['startup_stderr'],
                     '运行时启动诊断变化')
                with (root/'trace/runtime-tail.stderr').open('xb') as out:
                    out.write(diagnostic)
                diagnostic = startup + diagnostic
            record['fresh_profile'] = fresh_profile(diagnostic)
            record['diagnostic_bytes'] = len(diagnostic)
            if not record['fresh_profile']:
                record['diagnostic_summary'] = diagnostic_summary(diagnostic)
            for reason in ('仍有在途请求','侧车退出异常','侧车退出超时','创建者提前断开','侧车断开或仍有在途请求','未分类'):
                if ('隔离运行时未正常完成：'+reason).encode() in diagnostic:
                    record['reason'] = reason
            if 'cli_cache' in record:
                need(inventory(folder)==record['cli_cache'],'CLI 编译缓存变化')
            need(not server.stdout.read(1) and record['fresh_profile'] and not record['runtime_wait'],
                 '运行时有额外输出或退出异常')
            if observation_error is not None:
                raise observation_error
            need(not any(companion_codes),'校准器未正常退场')
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(5)
                record['forced'] = True
            record['server_exit'] = server.returncode


def probe(approved):
    data = material()
    manifest = DIST/('build-'+(SLOT/'.version').read_text().strip()+'.json')
    need(digest(manifest)==approved and json.loads(manifest.read_bytes())==data,'无本批构建核准')
    job = bind_job()
    root = ROOT/('ex030-'+uuid4().hex)
    root.mkdir(mode=0o700)
    print('资格槽：',root,flush=True)
    binary = root/'bin'
    binary.mkdir()
    env = dict(simple_env(root),EX030_ROOT=str(root),EX030_PROBE_ONLY='1')
    verify_stage(env,root)
    launcher = binary/'orca.exe'
    shutil.copyfile(SLOT/'bin/orca.exe',launcher)
    configure(root,NODE,SLOT/'out/cli/index.js')
    provider = binary/'runtime.ps1'
    shutil.copyfile(PROVIDER,provider)
    record = dict(scope='capabilities-only',build=approved,dispatch_allowed=False,passed=False,
                  continuous_network_evidence=False,p1_allowed=False)
    observer = Observer(job)
    start = monotonic()
    try:
        with ExitStack() as stack:
            for name in CRITICAL:
                lock_file(stack,SLOT/name,data['slot'][name])
            lock_file(stack,launcher,data['slot']['bin/orca.exe'])
            lock_file(stack,NODE,data['node'])
            lock_file(stack,provider,data['provider'])
            cfg = binary/'orca-launcher.cfg'
            lock_file(stack,cfg,digest(cfg))
            observer.events = JobEvents(stack,job)
            check_ports(job_pids(job))
            observer.worker.start()
            try:
                inspect(root,env)
                need(count_processes(job)==1,'目录核验残留进程')
                if observer.failure:
                    raise observer.failure
                query(root,job,env,launcher,record)
            finally:
                observer.finish()
            observer.events.finish(record)
            members = {pid for code,pid,_ in observer.events.events if code==6}-{os.getpid()}
            record['not_sampled'] = sorted(members-observer.seen)
            need(observer.seen<=members,'抽样发现作业事件以外的进程')
            need(material()==data and record['server'] in observer.seen,'制品变更或未观察到运行时')
            record['passed'] = True
    finally:
        record.update(samples=observer.samples,observed_processes=len(observer.seen),remaining=count_processes(job)-1,
                      elapsed=round(monotonic()-start,3))
        with (root/'probe.json').open('x',encoding='utf-8') as f:
            json.dump(record,f,indent=2)
        print({key:value for key,value in record.items() if key!='job_events'})


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('step',choices=['seal','probe'])
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--build-hash')
    args = parser.parse_args()
    check_machine(args.project_pve)
    if args.step=='seal':
        seal()
    else:
        probe(args.build_hash)
