"""可丢弃客体资格探针。只走真实 CLI 能力查询，不查应用、不发输入，不导出运行时元数据。"""
import ctypes as ct
from ctypes import wintypes as w
import json
from pathlib import Path
import os
import re
import shutil
import subprocess as sp
from threading import Thread
from uuid import uuid4

from guest_runtime import TOOLS, digest, inventory, need, simple_env


def bind_job():
    # 先将本次唯一持有者加入匿名作业，所有后代自动纳入。作业句柄只在进程结束时由系统关闭。
    class Limits(ct.Structure):
        _fields_ = [('processTime',ct.c_int64),('jobTime',ct.c_int64),('flags',w.DWORD),
                    ('min',ct.c_size_t),('max',ct.c_size_t),('limit',w.DWORD),('affinity',ct.c_size_t),
                    ('priority',w.DWORD),('scheduling',w.DWORD),('io',ct.c_uint64*6),('sizes',ct.c_size_t*4)]
    need(ct.sizeof(ct.c_void_p)==8 and ct.sizeof(Limits)==144,'需要 64 位 Windows Python')
    api = ct.WinDLL('kernel32',use_last_error=True)
    api.CreateJobObjectW.restype = w.HANDLE
    api.GetCurrentProcess.restype = w.HANDLE
    job = api.CreateJobObjectW(None,None)
    need(job,'无法创建本次作业')
    limits = Limits(flags=0x2000)
    need(api.SetInformationJobObject(w.HANDLE(job),9,ct.byref(limits),ct.sizeof(limits)), '无法限定作业生命周期')
    need(api.AssignProcessToJobObject(w.HANDLE(job),w.HANDLE(api.GetCurrentProcess())), '客体拒绝受控作业')
    return job


def count_processes(job):
    api = ct.WinDLL('kernel32',use_last_error=True)
    class Accounting(ct.Structure):
        _fields_ = [('times',ct.c_int64*4),('faults',w.DWORD),('total',w.DWORD),('active',w.DWORD),('terminated',w.DWORD)]
    info = Accounting()
    need(api.QueryInformationJobObject(w.HANDLE(job),1,ct.byref(info),ct.sizeof(info),None),'无法查询本次作业')
    return info.active


def accept_ready(line, pid):
    msg = json.loads(line)
    need(type(msg) is dict and set(msg)=={'pid','runtimeId','endpoint','source'},'不是固定就绪响应')
    need(type(msg['pid']) is int and msg['pid']==pid and pid>0,'运行时原进程不符')
    for k in ('runtimeId','source'):
        need(isinstance(msg[k],str) and re.fullmatch(r'[a-zA-Z0-9_-]{4,128}',msg[k]),'来源标识格式错误')
    expected = rf'\\.\pipe\orca-{pid}-{msg["runtimeId"][:4]}'
    need(msg['endpoint']==expected,'非独占命名管道')
    return msg


def check_pipe(msg,child):
    api = ct.WinDLL('kernel32',use_last_error=True)
    api.CreateFileW.restype = w.HANDLE
    api.CreateFileW.argtypes = [w.LPCWSTR,w.DWORD,w.DWORD,ct.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
    handle = api.CreateFileW(msg['endpoint'],0xc0000000,0,None,3,0,None)
    need(handle!=w.HANDLE(-1).value,'无法验证命名管道')
    try:
        pid = w.DWORD()
        need(api.GetNamedPipeServerProcessId(w.HANDLE(handle),ct.byref(pid)) and
             pid.value==child.pid==msg['pid'] and child.poll() is None,'管道非本槽原进程所有')
    finally:
        api.CloseHandle(w.HANDLE(handle))


def confirm_caps(reply,runtime):
    data = json.loads(reply)
    need(data.get('ok') is True and not data.get('error') and data['_meta']['runtimeId']==runtime,
         'CLI 原始回执未绑定本槽')
    caps = data['result']
    need(caps['provider']=='orca-computer-use-windows' and caps['platform']=='win32','提供方不符')
    supports = caps['supports']
    need(supports['observation']['screenshot'] is False and supports['windows']['targetById'] is True
         and {'click','typeText','pressKey','hotkey','setValue'} <= supports['actions'].keys()
         and all(v is False for v in supports['actions'].values()),'意外桌面能力')


def configure(root,node,cli):
    data = 'node='+str(node)+'\ncli='+str(cli)+'\nuser-data='+str(root/'profile')+'\n'
    with (root/'bin/orca-launcher.cfg').open('xb') as out:
        out.write(data.encode('utf-8'))


def network_off():
    # 客体 NIC 必须在构建后由虚拟化环境断开。不是短时监听的事件见证。
    ps = Path(os.environ['SystemRoot'])/'System32/WindowsPowerShell/v1.0/powershell.exe'
    cmd = "$ErrorActionPreference='Stop'; if (@(Get-NetAdapter -IncludeHidden | Where-Object Status -eq 'Up').Count) { exit 2 }"
    sp.run([ps,'-NoProfile','-NonInteractive','-Command',cmd],stdin=sp.DEVNULL,timeout=15,check=True)


def probe(base,work,build_hash):
    network_off()
    job = bind_job()
    root = work/('ex030-'+uuid4().hex)
    root.mkdir()
    binary = root/'bin'
    binary.mkdir()
    slot = work/'src/out/orcad'
    node = slot.parent/'runtimes'/('node-'+TOOLS['node'][3])/'node.exe'
    expected = json.loads((work/'build.json').read_bytes())
    need(inventory(slot)==expected and digest(node)==TOOLS['node'][3],'构建目录发生变化')
    launcher = binary/'orca.exe'
    shutil.copyfile(slot/'bin/orca.exe',launcher)
    need(digest(launcher)==expected['bin/orca.exe'],'客体 CLI 不符')
    configure(root,node,slot/'out/cli/index.js')
    provider = binary/'runtime.ps1'
    shutil.copyfile(base/'overlay/bin/runtime.ps1',provider)
    need(digest(provider)==digest(base/'overlay/bin/runtime.ps1'),'脚本副本发生变化')
    env = simple_env(root)
    env.update(EX030_ROOT=str(root),EX030_PROBE_ONLY='1')
    # 仅允许共享读取，实际运行期间禁止替换脚本。
    api = ct.WinDLL('kernel32',use_last_error=True)
    api.CreateFileW.restype = w.HANDLE
    api.CreateFileW.argtypes = [w.LPCWSTR,w.DWORD,w.DWORD,ct.c_void_p,w.DWORD,w.DWORD,w.HANDLE]
    locked = api.CreateFileW(str(provider),0x80000000,1,None,3,0,None)
    need(locked!=w.HANDLE(-1).value,'脚本占用失败')
    try:
        with sp.Popen([node,slot/'orcad-server.js'],cwd=root,env=env,stdin=sp.PIPE,stdout=sp.PIPE,
                      stderr=sp.PIPE,creationflags=sp.CREATE_NO_WINDOW) as child:
            try:
                lines = []
                reader = Thread(target=lambda: lines.append(child.stdout.readline(4097)),daemon=True)
                reader.start()
                reader.join(35)
                need(not reader.is_alive() and lines and lines[0].endswith(b'\n'),'就绪超时或不完整')
                ready = accept_ready(lines[0],child.pid)
                check_pipe(ready,child)
                cli_env = dict(env,EX030_RUNTIME_PID=str(child.pid),EX030_PIPE=ready['endpoint'],
                               ORCA_RUNTIME_SOURCE_ID=ready['source'],ORCA_RUNTIME_SOURCE_INCARNATION=ready['runtimeId'],
                               ORCA_RUNTIME_SOURCE_PROFILE_PATH=str(root/'profile'))
                reply = sp.run([launcher,'computer','capabilities','--environment','local','--json'],
                               env=cli_env,cwd=root,stdin=sp.DEVNULL,capture_output=True,timeout=35,
                               creationflags=sp.CREATE_NO_WINDOW)
                need(reply.returncode==0 and not reply.stderr,'CLI 未正常返回')
                confirm_caps(reply.stdout,ready['runtimeId'])
                check_pipe(ready,child)
                # 就绪之后仅剩 EOF；不混用已缓冲读取和 communicate 的管道读取器。
                child.stdin.write(b'stop\n')
                child.stdin.close()
                need(child.wait(15)==0,'运行时未正常退出')
                need(count_processes(job)==1,'仍有本槽后代')
                need(not child.stderr.read(1) and not child.stdout.read(1),'出现额外输出')
            finally:
                if child.poll() is None:
                    child.kill()
                    child.wait(5)
    finally:
        api.CloseHandle(w.HANDLE(locked))
    need(digest(provider)==digest(base/'overlay/bin/runtime.ps1') and inventory(slot)==expected,'退出时制品有变')
    report = dict(scope='capabilities-only',ready=ready,build=build_hash,cli_wait=reply.returncode,
                  runtime_wait=child.returncode,provider=digest(provider),dispatch_allowed=False)
    with (root/'probe.json').open('x',encoding='utf-8') as out:
        json.dump(report,out,indent=2)
    print('仅资格查询完成；不是 P1：',root/'probe.json')
