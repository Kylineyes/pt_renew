"""仅在已绑定的本槽进程存活时校验身份。持久化相等关系，不保存 SID、命令行或运行时配置。"""
import ctypes as ct
from ctypes import wintypes as w
import hashlib
import json
import os
from time import perf_counter_ns
from pathlib import Path
import subprocess as sp

from guest_runtime import digest, need

SHELL = Path(os.environ['SystemRoot'])/'System32/WindowsPowerShell/v1.0/powershell.exe'
AUDITOR = Path(__file__).with_suffix('.ps1').resolve()


class JobEvents:
    """关联本作业的创建、退出通知，和内核累计计数对账。不等同于套接字事件。"""
    def __init__(self,stack,job):
        api = ct.WinDLL('kernel32',use_last_error=True)
        api.CreateIoCompletionPort.restype = w.HANDLE
        self.api = api
        self.job = w.HANDLE(job)
        self.port = w.HANDLE(api.CreateIoCompletionPort(w.HANDLE(-1),None,0,1))
        need(self.port.value,'无法创建本次作业事件端口')
        stack.callback(api.CloseHandle,self.port)
        self.key = 30
        association = (ct.c_void_p*2)(self.key,self.port.value)
        need(api.SetInformationJobObject(self.job,7,association,ct.sizeof(association)), '无法关联本次作业事件')
        self.events = []
        self.origin = perf_counter_ns()

    def drain(self):
        # 只从专用完成端口取消息，保留收到消息的时刻，不把它当作内核创建时间。
        code = w.DWORD()
        key = ct.c_size_t()
        member = ct.c_void_p()
        while self.api.GetQueuedCompletionStatus(self.port,ct.byref(code),ct.byref(key),ct.byref(member),0):
            need(key.value==self.key and code.value in (6,7,8),'未识别的作业事件')
            need(member.value and len(self.events)<256,'作业事件无效或超限')
            self.events.append((code.value,member.value,perf_counter_ns()-self.origin))
        need(ct.get_last_error()==258,'读取完成端口失败')

    def collect(self,record):
        # JobObjectBasicAccountingInformation: 四个 LARGE_INTEGER 后是四个 DWORD。
        accounting = (ct.c_uint64*6)()
        need(self.api.QueryInformationJobObject(self.job,1,accounting,ct.sizeof(accounting),None),
             '无法取得作业累计计数')
        self.drain()
        record['job_events'] = self.events
        total = accounting[4]>>32
        record.update(job_children=total-1,job_owner=os.getpid(),job_active=accounting[5]&0xffffffff,
                      job_terminated=accounting[5]>>32)

    def finish(self,record):
        self.collect(record)
        need(record['job_active']==1 and not record['job_terminated'],'作业仍有子进程或发生强制退出')
        pids = {record['launcher']['pid'],*(item['pid'] for item in record['identities'].values())}
        check_events(self.events,record['job_children'],pids,record['job_owner'])


def event_counts(events,total,owner):
    """只核通知接收顺序和累计数。不能从 PID 推断进程身份，也不能替代原句柄等待。"""
    need(type(total) is int and total>0 and type(owner) is int and owner>0,'作业累计数或所有者非法')
    active,counts = set(),{}
    previous = -1
    for index,(code,pid,tick) in enumerate(events):
        need(type(tick) is int and tick>=0 and tick>=previous and type(pid) is int and pid>0
             and type(code) is int and code in (6,7),'非法事件、异常退出或时序逆转')
        previous = tick
        if pid==owner:
            need(index==0 and code==6,'作业所有者事件异常')
        elif code==6:
            need(pid not in active,'同一进程号重叠创建')
            active.add(pid)
            counts[pid] = counts.get(pid,0)+1
        else:
            need(pid in active,'缺创建或重复退出')
            active.remove(pid)
    need(not active and sum(counts.values())==total,'进程未退场或累计数不符')
    return counts


def check_events(events,total,pids,owner):
    # 既有单阶段与资格查询保持原来的严格规则，不将 P1 的身份见证外推。
    counts = event_counts(events,total,owner)
    need(len(counts)==total,'进程号复用或重复通知')
    need(len(pids)==4 and pids<=counts.keys(),'作业创建退出事件不全')


def token_identity(handle):
    api = ct.windll.advapi32
    token = w.HANDLE()
    need(api.OpenProcessToken(handle,8,ct.byref(token)), '无法只读查询进程身份')
    try:
        def info(kind):
            size = w.DWORD()
            buf = ct.create_string_buffer(4 if kind in (12,20) else 1024)
            need(api.GetTokenInformation(token,kind,buf,len(buf),ct.byref(size)), '无法核实令牌字段')
            return buf

        def sid(kind):
            buf = info(kind)
            address = ct.c_void_p.from_buffer(buf).value
            need(address and address>=ct.addressof(buf) and address+8<=ct.addressof(buf)+len(buf),'身份字段越界')
            size = api.GetLengthSid(ct.c_void_p(address))
            need(8<=size<=68 and address+size<=ct.addressof(buf)+len(buf),'身份长度不符')
            return ct.string_at(address,size)

        need(w.DWORD.from_buffer(info(20)).value==0,'拒绝提升令牌')
        need(sid(25)==bytes.fromhex('010100000000001000200000'),'要求普通中完整性进程')
        session = w.DWORD.from_buffer(info(12)).value
        need(0<session<0xffffffff,'非交互会话')
        return sid(1),session
    finally:
        ct.windll.kernel32.CloseHandle(token)


def identify(handle,expected,job):
    api = ct.windll.kernel32
    pid = api.GetProcessId(handle)
    path = ct.create_unicode_buffer(32768)
    length = w.DWORD(len(path))
    in_job = w.BOOL()
    times = [ct.c_uint64() for _ in range(4)]
    need(pid>0 and api.IsProcessInJob(handle,w.HANDLE(job),ct.byref(in_job)) and in_job.value,
         '原句柄不属于本槽')
    need(api.QueryFullProcessImageNameW(handle,0,path,ct.byref(length)) and Path(path.value)==expected,
         '进程实际映像不符')
    need(api.GetProcessTimes(handle,*(ct.byref(t) for t in times)) and times[0].value>0,'无法核实出生时间')
    owner,session = token_identity(w.HANDLE(-1))
    need(token_identity(handle)==(owner,session),'进程用户或会话不符')
    need(api.WaitForSingleObject(handle,0)==258,'身份核验期间原进程已退出')
    if expected==SHELL:
        # Windows 组件可与 WinSxS 共享硬链接；此例外仅限固定系统映像，不适用于构建制品。
        need(SHELL.resolve()==SHELL and not SHELL.is_symlink(),'系统映像重定向')
        with SHELL.open('rb') as f:
            image = hashlib.file_digest(f,'sha256').hexdigest()
    else:
        image = digest(expected)
    return dict(pid=pid,birth=times[0].value,session=session,same_user=True,medium=True,image=image)


def split_command(raw):
    api = ct.WinDLL('shell32')
    parse = api.CommandLineToArgvW
    parse.restype = ct.POINTER(w.LPWSTR)
    count = ct.c_int()
    args = parse(raw,ct.byref(count))
    need(args,'无法解析实际命令行')
    try:
        return list(args[:count.value])
    finally:
        ct.windll.kernel32.LocalFree(args)


def inspect(root,env,ids=()):
    cmd = [SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',AUDITOR,'-Root',root]
    if ids:
        for name,value in zip(('-ServerId','-SidecarId','-ProviderId'),ids,strict=True):
            cmd.extend([name,str(value)])
    result = sp.run(cmd,env=env,cwd=root,capture_output=True,stdin=sp.DEVNULL,timeout=18,
                    creationflags=sp.CREATE_NO_WINDOW)
    need(result.returncode==0 and not result.stderr,'Windows ACL 或本槽进程查询失败')
    data = json.loads(result.stdout)
    need(data['checked']==(7 if ids else 6) and len(data['rows'])==len(ids),'私有目录或进程核验不全')
    return data['rows']


def verify_chain(rows,expected,identities,creator):
    need(len(rows)==len(expected)==len(identities)==3,'缺少常驻进程')
    parent = creator
    previous = 0
    for row,(label,argv) in zip(rows,expected.items(),strict=True):
        item = identities[label]
        # CIM 创建时间精度为微秒；跨来源还要求同一 PID、父链和前后存活的原进程句柄。
        need(row['pid']==item['pid'] and row['parent']==parent and previous<=item['birth'] and
             abs(row['birth']-item['birth'])<10,'进程父链或出生时间不符：'+label)
        actual = split_command(row['command'])
        need(actual and Path(actual[0])==argv[0] and actual[1:]==list(map(str,argv[1:])),
             '实际启动参数不符：'+label)
        previous = item['birth']
        parent = row['pid']


def attest(root,env,job,server,children,node,slot):
    handles = {'runtime':w.HANDLE(int(server._handle)), 'sidecar':children['sidecar'], 'provider':children['provider']}
    expected = {'runtime':[node,slot/'orcad-server.js'], 'sidecar':[node,slot/'computer-sidecar.js'],
                'provider':[SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',root/'bin/runtime.ps1','-Serve']}
    def snapshot():
        return {key:identify(handle,expected[key][0],job) for key,handle in handles.items()}
    before = snapshot()
    rows = inspect(root,env,[item['pid'] for item in before.values()])
    need(before==snapshot(),'见证时常驻进程发生变化')
    verify_chain(rows,expected,before,os.getpid())
    return before
