"""P0-B 只读通道校准：固定校准器主窗一次双读。不是四阶段 P1，不能发布输入。"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import ctypes as ct
from ctypes import wintypes as w
import json
import msvcrt
import os
from pathlib import Path
import subprocess as sp
import sys
import time
from uuid import uuid4

from guest_probe import bind_job, count_processes
from guest_runtime import digest, inventory, need, simple_env
from pve_build import ROOT, check_machine
from pve_preflight import WAVE
from pve_probe import JobEvents, Observer, check_ports, job_pids, lock_file, query
from pve_witness import inspect
from read_build import BATCH, READ
from read_route import handshake, stage, tick, trace, verify_build

READER = BATCH.with_name('cache-read.exe')
FOLDER = WAVE/'ex030-orca/pve/read'
PIN = '99482acbb6dbfe0147db4d264d32a539b90d0851c88441ba21c0603b99a27157'


def load_checks():
    for key,sha in {
        'h2_session.py':'271bec5d782267edf8325e87e2d654893579798898109c2f8ac6d7c6d1bbfd45',
        'h2_native.py':'51a044c1679fab95ed093c49b3e651af50ebcacd8442fa95028e293446314861',
        'ex030-cache/fixture.py':'2a3ff98cae16723ce22b18d61fb029cbe4b91be9367324771d2b21b9229f995a',
        'ex030-external/baseline.py':'0855aed9cf615d51929110ea261faef504501475ab1020c7794fe8795d4f5edc',
    }.items():
        need(digest(WAVE/key)==sha,'校准依赖变化：'+key)
    sys.path[:0] = list(map(str,[WAVE/'ex030-orca/timing',WAVE/'ex030-cache',WAVE,BATCH.parents[2]/'tools']))
    import audit_p1 as audit
    from fixture import prepare
    from h2_session import require_active
    from h2_native import Native
    from async_product_client.process import OriginalHandleApi
    return audit,prepare,require_active,Native(),OriginalHandleApi()


def input_stamp():
    data = (w.DWORD*2)(8,0)
    need(ct.windll.user32.GetLastInputInfo(ct.byref(data)),'输入标记不可用')
    return data[1]


def rows(slot):
    path = slot/'qt.jsonl'
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_bytes().split(b'\n')[:-1]]


def preload(helper,phase='main'):
    expected = f'{phase}-batch:{helper.pid}:query=false\r\n'.encode()
    count = w.DWORD()
    handle = w.HANDLE(msvcrt.get_osfhandle(helper.stdout.fileno()))
    end = time.monotonic()+4
    while time.monotonic()<end and helper.poll() is None:
        need(ct.windll.kernel32.PeekNamedPipe(handle,None,0,None,ct.byref(count),None),'预热通道中断')
        if count.value>=len(expected):
            value = helper.stdout.read(count.value)
            need(value==expected,'预热状态不符')
            return value
        time.sleep(.01)
    raise ValueError('读取器预热超时')


def drain(child,tag,blobs,marks):
    # 超期只排空原流和收尾，不重发。资格检查不产生模拟许可。
    def read(stream,key):
        with stream:
            first = stream.read(1)
            if first and key.endswith('.raw'):
                marks[tag+'_first'] = tick()
            blobs[key] = first+stream.read()
            marks[key+'_eof'] = tick()
    with ThreadPoolExecutor(2) as pool:
        outputs = [pool.submit(read,child.stdout,tag+'.raw'),pool.submit(read,child.stderr,tag+'.stderr')]
        try:
            code = child.wait(10)
        except sp.TimeoutExpired:
            child.kill()
            child.wait(5)
            raise
        marks[tag+'_waited'] = tick()
        for task in outputs:
            task.result(3)
    return code


def measure(ctx,root,slot,record,target,env,identity,reader_env,server,children,ready,observer):
    audit,_,active,native,api = ctx
    stamp = record['input_stamp']
    end = time.monotonic()+20
    while True:
        need(time.monotonic()<end and target.poll() is None and input_stamp()==stamp,'未到主窗或输入变化')
        log = rows(slot)
        if log and log[-1]['phase']=='main':
            break
        time.sleep(.04)
    blobs = {}
    marks = record['qpc'] = {}
    hz = ct.c_int64()
    need(ct.windll.kernel32.QueryPerformanceFrequency(ct.byref(hz)) and hz.value>0,'时钟频率未知')
    record['qpc_hz'] = hz.value
    def budget():
        need((tick()-marks['start'])*2<hz.value,'主窗达到或超过 500 ms，不继续')
    def guard():
        active(2)
        need(not observer.failure and input_stamp()==stamp and api.inspect(target)==identity,'作业、输入或原进程改变')
        need(server.poll() is None and all(ct.windll.kernel32.WaitForSingleObject(h,0)==258
                                          for h in children.values()),'运行时成员改变')
        log = rows(slot)
        row = log[-1]
        hwnd = int(row['main'])
        user = native.load()
        pid = w.DWORD()
        thread = user.GetWindowThreadProcessId(hwnd,ct.byref(pid))
        need(pid.value==target.pid and row['thread']==thread and native.foreground()==hwnd,'非本次自然前景')
        focus = native.focus(hwnd)
        need(user.GetAncestor(hwnd,2)==hwnd and focus==hwnd,'窗口根或线程焦点不符')
        state = dict(target=identity,input=stamp,hwnd=hwnd,native=focus,active=hwnd,front=True,
                     qtFront=row['front'],ms=row['ms'],windows=[native.window(hwnd)],threads=[thread],
                     qt={k:v for k,v in row.items() if k not in ('front','ms')})
        audit.bound_guard('main',record.get('before',state),state,identity,stamp,log)
        need(input_stamp()==stamp and native.foreground()==hwnd and native.focus(hwnd)==hwnd,'核验期间前景变化')
        return state
    with sp.Popen([READER,'main','batch'],env=reader_env,cwd=slot,stdin=sp.PIPE,stdout=sp.PIPE,
                  stderr=sp.PIPE,creationflags=sp.CREATE_NO_WINDOW,bufsize=0) as helper:
        try:
            blobs['reader.preload'] = preload(helper)
            record['reader'] = api.inspect(helper)
            need(Path(record['reader']['image'])==READER,'读取器不符')
            marks['start'] = tick()
            first = record['before'] = guard()
            marks['guard_before'] = tick()
            hwnd = first['hwnd']
            argv = audit.argv_cli({'cli':{'path':str(root/'bin/orca.exe')}},identity,hwnd)
            line = f"main:{target.pid}:{identity['birth']}:{hwnd}\n".encode()
            with ThreadPoolExecutor(2) as pool:
                budget()
                marks['cli_publish'] = tick()
                with sp.Popen(argv,cwd=root,env=env,stdin=sp.DEVNULL,stdout=sp.PIPE,stderr=sp.PIPE,
                              creationflags=sp.CREATE_NO_WINDOW,bufsize=0) as cli:
                    marks['cli_created'] = tick()
                    record['read_pid'] = cli.pid
                    task = pool.submit(drain,cli,'cli',blobs,marks)
                    budget()
                    marks['reader_publish'] = tick()
                    need(helper.stdin.write(line)==len(line),'未完整发布读取请求')
                    helper.stdin.close()
                    assist = pool.submit(drain,helper,'reader',blobs,marks)
                    record['read_wait'] = task.result(15)
                    record['reader_wait'] = assist.result(15)
            marks['joined'] = tick()
            budget()
            record['after'] = guard()
            need(not record['read_wait'] and not record['reader_wait'] and not blobs['reader.stderr']
                 and not blobs['cli.stderr'],'读取进程或原始错误输出异常')
            raw,view = audit.decode(blobs['cli.raw']),audit.decode(blobs['reader.raw'])
            need(raw['ok'] is True and raw['_meta']['runtimeId']==ready['runtimeId'],'非本槽响应')
            stamps,req,resp = trace(root,2,record,raw,'computer.getAppState',marks['cli_publish'],marks['cli_first'])
            marks.update(stamps)
            for name in ('worktrees','folderWorkspaces'):
                item = json.loads((root/f'trace/catalog-1-{name}.json').read_bytes())
                need(item['runtimePid']==server.pid and item['empty'] is True and
                     marks['cli_publish']<=item['received']<=marks['runtime_received'],'目录查询不属于本槽')
            audit.native_request(audit.decode(req),identity,hwnd)
            n = audit.focused('main',view,first,expected_board=slot/'A.PCB')
            snap,count = audit.result_tree(raw,view)
            audit.qualify_native(audit.decode(resp),audit.decode(req),snap,view)
            need(n==count==108,'双路节点数不符')
            record['final'] = guard()
            marks['checked'] = tick()
            budget()
            record['nodes'] = n
        finally:
            if not helper.stdin.closed:
                helper.stdin.close()
            if helper.poll() is None:
                helper.wait(10)
            for name,data in blobs.items():
                with (slot/name).open('xb') as f:
                    f.write(data)


def run(approved):
    need(approved==PIN and os.environ.get('PI_MODEL')=='gpt-6.2-sol' and os.environ.get('PI_SESSION_ID')
         and os.environ.get('PI_REASONING_LEVEL')=='high',
         '未核定只读构建或现场操作者')
    need(not any((p/'route.json').exists() and json.loads((p/'route.json').read_bytes())['build']==approved
                 for p in FOLDER.glob('ex030-*')), '该构建已有现场结果，不补发')
    data = verify_build(approved)
    ctx = load_checks()
    audit,prepare,active,_,api = ctx
    need(all(audit.preflight().values()),'原始校准输入不符')
    active(2)
    # 按已核准的构建身份独占消费；失败、超时、操作者变化均不得用同一构建补发。
    with (FOLDER/(approved+'.once')).open('x',encoding='utf-8') as out:
        json.dump({'session':os.environ['PI_SESSION_ID'],'mode':'main-only'},out)
    execute(approved,data,ctx,'ex030-'+uuid4().hex,FOLDER)


def finish_observation(observer,record,p1):
    try:
        # 四阶段齐备才记录真实结束标记。不让观察器或作业拒绝阻断原等待留证。
        if p1 and p1.complete:
            p1.retain_exit(record)
    finally:
        try:
            observer.finish()
        finally:
            if p1 and not observer.worker.is_alive():
                observer.events.collect(record)
    if not p1 and count_processes(observer.job)==1 and 'identities' in record:
        observer.events.finish(record)
        starts = {pid for code,pid,_ in observer.events.events if code==6 and pid!=os.getpid()}
        required = {record.get('reader',{}).get('pid'),record.get('read_pid')}
        need({record['target']['pid'],*required}<=starts,'校准器、读取器或 CLI 未纳入作业事件')


def execute(approved,data,ctx,name,folder,*,p1=None):
    audit,prepare,active,_,api = ctx
    job = bind_job()
    root,slot = ROOT/name,folder/name
    observer = Observer(job)
    record = dict(scope='p1-read-only' if p1 else 'main-read-only',session=os.environ['PI_SESSION_ID'],build=approved,
                  dispatch_allowed=False,p1_allowed=False,passed=False)
    with ExitStack() as stack:
        # 夹具校验会创建 Git 子进程。作业累计计数始于绑定，必须在准备前关联端口。
        observer.events = JobEvents(stack,job)
        dist,node,launcher = stage(root,data,stack,p1.source if p1 else READ)
        lock_file(stack,BATCH,audit.BATCH)
        lock_file(stack,READER,audit.READER)
        qt = prepare(slot,'windows')
        print('四阶段校准：' if p1 else '单次主窗：',slot,flush=True)
        env = dict(simple_env(root),EX030_ROOT=str(root),EX030_READ='1')
        target_env = simple_env(slot)
        target_env.update(QT_QPA_PLATFORM='windows',QT_PLUGIN_PATH=qt['QT_PLUGIN_PATH'],
                          PATH=qt['PATH'].split(os.pathsep)[0]+os.pathsep+target_env['PATH'])
        reader_env = dict(env)
        observer.events.drain()
        record['preparation_children'] = sum(code==6 and pid!=os.getpid() for code,pid,_ in observer.events.events)
        try:
            observer.worker.start()
            try:
                inspect(root,env)
                active(2)
                need(not observer.failure and count_processes(job)==1,'校准前作业或观察器异常')
                check_ports(job_pids(job))
                record['input_stamp'] = input_stamp()
                if p1:
                    need(record['input_stamp']==p1.initial,'准备期间输入变化，不启动校准器')
                record['target_start_ns'] = time.perf_counter_ns()
                with (slot/'target.log').open('xb') as log, sp.Popen([BATCH,'--observe-only'],env=target_env,
                        cwd=slot,stdin=sp.DEVNULL,stdout=log,stderr=log,creationflags=sp.CREATE_NO_WINDOW) as target:
                    try:
                        identity = record['target'] = api.inspect(target)
                        need(Path(identity['image'])==BATCH,'校准器映像不符')
                        env.update(EX030_TARGET_PID=str(target.pid),EX030_TARGET_BIRTH=str(identity['birth']))
                        begin = tick()
                        def ready_once(server,children,ready,cli_env,stdout):
                            handshake(root,record,ready,stdout,begin)
                            capture = p1.measure if p1 else measure
                            capture(ctx,root,slot,record,target,cli_env,identity,reader_env,server,children,ready,observer)
                        query(root,job,env,launcher,record,node=node,slot=dist,companions=(target,),on_ready=ready_once)
                    finally:
                        try:
                            record['target_wait'] = target.wait(55)
                            record['target_wait_ns'] = time.perf_counter_ns()
                        except sp.TimeoutExpired:
                            target.kill()
                            record['target_forced'] = True
                            record['target_wait'] = target.wait(5)
                            raise
            finally:
                finish_observation(observer,record,p1)
            need('job_children' in record and input_stamp()==record['input_stamp'] and record['target_wait']==0 and
                 inventory(dist)==data['slot'] and digest(slot/'A.PCB')==audit.BOARD_SHA,'退出时输入、目标或制品变化')
            if p1:
                p1.finish(record)
            need(count_processes(job)==1,'结算时仍有子进程')
            record['passed'] = True
        finally:
            record.update(samples=observer.samples,remaining=count_processes(job)-1)
            if record['remaining']:
                record['passed'] = False
            with (slot/'route.json').open('x',encoding='utf-8') as f:
                json.dump(record,f,indent=2)
            print('只读结果：',record['passed'],'剩余子进程：',record['remaining'])


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--build-hash',required=True)
    parser.add_argument('--main-once',action='store_true')
    args = parser.parse_args()
    check_machine(args.project_pve)
    need(args.main_once,'未指定只读主窗校准')
    run(args.build_hash)
