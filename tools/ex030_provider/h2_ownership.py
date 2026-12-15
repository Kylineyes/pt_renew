"""H2 原创建链。两层均以原管道和父句柄交接，以原 Popen 等待；不按 PID 接管。"""
import _winapi as win
import ctypes as ct
from ctypes import wintypes as w
import msvcrt
import os
from pathlib import Path
import subprocess as sp
import sys

from h2_candidate import parse, read, require, sha
from h2_dual import HZ
from h2_entry_check import API, PYTHON, compact
from h2_late_build import save
from p2_continuation import regular
from pve_witness import event_counts, token_identity
from read_route import tick


def positive(value):
    return type(value) is int and value>0


def same(a,b):
    return compact(a)==compact(b)


def load(path):
    return parse(read(regular(path)))


def validate_clock():
    frequency=ct.c_int64()
    require(ct.windll.kernel32.QueryPerformanceFrequency(ct.byref(frequency)) and frequency.value==HZ,
            '本槽要求同台 10 MHz QPC')


def remaining(start,end):
    now=tick()
    require(positive(start) and positive(end) and start<=now<end,'不在原父级预算内')
    return (end-now)/HZ


def claim(path,proof):
    """禁止先检查再覆盖。创建后无论发送、验证还是等待失败均不释放。"""
    with path.open('xb') as stream:
        raw=compact(proof)
        require(stream.write(raw)==len(raw),'消费回执未完整写入')
        stream.flush()
        os.fsync(stream.fileno())
    require(read(regular(path))==raw,'消费回执发生变化')


def parent_identity(handle,parent):
    api=API.load()
    times=[w.FILETIME() for _ in range(4)]
    path=ct.create_unicode_buffer(32768)
    size=w.DWORD(len(path))
    require(positive(handle) and parent['pid']==os.getppid()==api.GetProcessId(handle) and
            api.GetProcessTimes(handle,*(ct.byref(t) for t in times)) and
            parent['birth']==(times[0].dwHighDateTime<<32 | times[0].dwLowDateTime) and
            api.QueryFullProcessImageNameW(handle,0,path,ct.byref(size)) and Path(path.value)==PYTHON and
            api.WaitForSingleObject(handle,0)==258,'原父级已退出或继承句柄、出生时间、映像不符')


def receive_parent(slot,role,argv,request):
    raw=sys.stdin.buffer.read(8193)
    require(0<len(raw)<=8192,'缺父进程交接或超长')
    launch=load(slot/(role+'-created.json'))
    server=w.ULONG()
    pipe=w.HANDLE(msvcrt.get_osfhandle(sys.stdin.fileno()))
    kernel=ct.windll.kernel32
    me=API.current_identity()
    require(slot==Path.cwd() and kernel.GetFileType(pipe)==3 and
            kernel.GetNamedPipeServerProcessId(pipe,ct.byref(server)) and server.value==os.getppid() and
            raw==compact(launch) and launch['argv']==argv and launch['role']==role and launch['slot']==slot.name and
            launch['request']==sha(compact(request)) and all(same(launch['child'][k],v) for k,v in me.items()) and
            Path(launch['child']['image'])==PYTHON and launch['owner']['birth']<=me['birth'],'非原父进程管道或交接变化')
    parent_identity(launch['inherited'],launch['owner'])
    require(token_identity(w.HANDLE(launch['inherited']))==token_identity(w.HANDLE(-1)),'原父级用户或会话不同')
    return launch


def create(slot,role,argv,request,env,deadline,packet,after=None):
    """只由上层固定角色调用。发送前记录真实创建，异常也关闭写端并保留等待结果。"""
    owner=API.current_identity()
    start=request['start']
    before=tick()
    remaining(start,deadline)
    info=sp.STARTUPINFO()
    current=win.GetCurrentProcess()
    with (slot/(role+'.log')).open('xb') as log:
        handle=win.DuplicateHandle(current,current,current,0x101000,True,0)
        try:
            info.lpAttributeList={'handle_list':[handle]}
            proc=sp.Popen(argv,stdin=sp.PIPE,stdout=log,stderr=sp.STDOUT,cwd=slot,startupinfo=info,
                          close_fds=True,env=env,creationflags=sp.CREATE_NO_WINDOW)
        finally:
            win.CloseHandle(handle)
        try:
            child=API.inspect(proc)
            require(Path(child['image'])==Path(argv[0]) and child['birth']>=owner['birth'] and
                    token_identity(w.HANDLE(child['handle']))==token_identity(w.HANDLE(-1)),'子进程映像、用户或会话不符')
            launch=dict(owner=owner,child=child,slot=slot.name,role=role,argv=argv,start=before,created=tick(),
                        inherited=handle,object=id(proc),request=sha(compact(request)))
            save(slot/(role+'-created.json'),launch)
            raw=packet(proc,launch)
            remaining(start,deadline)
            require(0<len(raw)<=8192 and API.inspect(proc)==child and proc.stdin.write(raw)==len(raw),'原交接发送失败')
            proc.stdin.close()
            if after is not None:
                after(proc,launch,raw)
        finally:
            try:
                proc.stdin.close()
            finally:
                code=None
                try:
                    # 迟到的真实退出也只作失败证据，绝不计为及时完成。
                    code=proc.wait(timeout=max(0,(deadline-tick())/HZ))
                finally:
                    end=tick()
                    save(slot/(role+'-exit.json'),dict(handle=int(proc._handle),object=id(proc),pid=proc.pid,
                         original_wait=code,end=end,late=end>=deadline,created=sha(read(slot/(role+'-created.json')))
                         if (slot/(role+'-created.json')).is_file() else None))
    require(end<deadline,'原等待到达总截止')
    return code


def verify_wait(slot,role,argv,request,deadline,expected):
    path=slot/(role+'-created.json')
    a=load(path)
    b=load(slot/(role+'-exit.json'))
    child=a['child']
    parent=a['owner']
    require(a['request']==sha(compact(request)) and a['slot']==slot.name and a['role']==role and a['argv']==argv and
            Path(child['image'])==Path(argv[0]) and child['original_handle'] is parent['original_handle'] is True and
            all(positive(v) for v in (child['pid'],parent['pid'],child['birth'],parent['birth'],a['inherited'],
                a['object'],child['handle'],a['start'],a['created'],b['end'])) and
            child['birth']>=parent['birth'] and child['pid']!=parent['pid'] and
            request['start']<=a['start']<=a['created']<b['end']<deadline and
            same(b,dict(handle=child['handle'],object=a['object'],pid=child['pid'],original_wait=expected,end=b['end'],
                        late=False,created=sha(read(regular(path))))) and read(regular(slot/(role+'.log')))==b'',
            '原进程、创建记录、等待或截止不符：'+role)
    return a,b


def settlement(slot,request,role,holder_args,target_args,deadline,expected,mode):
    h,he=verify_wait(slot,role,holder_args,request,deadline,expected)
    t,te=verify_wait(slot,'target',target_args,request,deadline,expected)
    record=load(slot/'owner.json')
    owner=t['owner']
    child=t['child']
    require(all(same(h['child'][k],v) for k,v in owner.items()) and len({h['owner']['pid'],owner['pid'],child['pid']})==3
            and record['role']==role and record['job_owner']==owner['pid'] and record['dispatch_allowed'] is False and
            same(record['members']['target'],[child[k] for k in ('pid','birth','handle')]) and
            h['created']<=record['claimed']<=t['start'] and te['end']<=record['collected']<he['end'] and
            same([record[k] for k in ('job_active','job_terminated','remaining')],[1,0,0]) and
            positive(record['samples']) and not any(record.get(k) for k in ('forced','error','cli_forced','observation_error')),
            '两级身份、独占消费、退出先后或作业状态错误')
    counts=event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(child['pid'] in counts,'缺少目标作业通知')
    entry=dict(mode=mode,nonce=slot.name[6:],slot=slot.as_posix(),start=str(request['start']),image=request['image'],
               holder=str(owner['pid']),holder_birth=str(owner['birth']))
    require(read(regular(slot/'entry.json'))==compact(entry),'目标入口声明变化')
    response=dict(entry,pid=str(child['pid']),birth=str(child['birth']),handle=str(t['inherited']))
    if expected==0:
        require(read(regular(slot/'entry-consumed.json'))==compact(response),'入口消费非原交接')
    return record,dict(run=slot.name,pids=[h['owner']['pid'],owner['pid'],child['pid']],
                       waits=[te['original_wait'],he['original_wait']],children=sum(counts.values()),
                       remaining=0,elapsed_ms=(he['end']-request['start'])/10000,dispatch_allowed=False)
