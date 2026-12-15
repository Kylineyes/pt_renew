"""独立页签持有者。演练只可在显示前中止；现场另需外部确认及绑定当批的原件，不签发许可。"""
import _winapi as win
from contextlib import ExitStack
import ctypes as ct
from ctypes import wintypes as w
import os
from pathlib import Path
import re
import sys
from time import perf_counter_ns, time_ns
from uuid import uuid4

SELF = Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import cli_tab_entry as entry
import audit_cli_tab_run as audit
from audit_cli_tab_visible import LIMIT
from cli_tab_joint import Child, JobEvents, QT, bind_job, dump, event_counts, lock_file
from cli_tab_preload import prepare
from cli_tab_sampler import MODES, STAGES
from guest_runtime import digest, inventory, simple_env
from h2_candidate import ROOT, WAVE, parse, pinned, read, require, sha
import h2_ownership as owner
from h2_ownership import HZ, compact, positive, same, tick
from p1_live import idle_stamp
from pve_build import check_machine
from pve_probe import job_pids
from read_main import input_stamp

BASE = entry.BASE.with_name('cli-tab-holder')
DEST = entry.BUILD/'v1'
TARGET, READER = DEST/'tab-windows.exe', DEST/'keys-read.exe'
BUILD = 'd1aab2e255501b9cff00c5c1b8d31b76d1f6ce84932abd572b269a2edda87cc6'
DRILLS = {'disconnect':4, 'wrong-use':13, 'timeout':9}
WINDOW = 30*HZ
SESSION = r'[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}'


def sources():
    return [SELF, entry.SELF, Path(audit.__file__), WAVE/'h2_session.py', WAVE/'h2_native.py',
            ROOT/'tools/async_product_client/native.py',ROOT/'tools/async_product_client/process.py',
            *(ROOT/'tools/ex030_provider'/f for f in ('h2_ownership.py','pve_witness.py','pve_probe.py',
                'guest_probe.py','guest_runtime.py','read_main.py','p1_live.py','pve_build.py')),
            QT/'plugins/platforms/qwindows.dll',*(QT/'bin'/('Qt6'+n+'.dll') for n in ('Core','Gui','Widgets','Concurrent','Test'))]


def materials():
    pinned(entry.BASE/'v1/build.json',BUILD)
    cohort = entry.cohort('v1')
    require(set(inventory(DEST))=={'tab-windows.exe','keys-read.exe','KeyReader.cs'}, '非独立候选目录')
    return dict(cohort=cohort, build=BUILD, scripts={path.name:digest(path) for path in sources()})


def location(name):
    require(re.fullmatch(r'(?:probe-[1-9][0-9]{0,3}|run-[0-9a-f]{32})',name), '非法批名')
    slot = BASE/name
    require(slot.resolve()==slot, '证据路径重定向')
    return slot


def validate_permit(raw, pin, name, mode, bundle, now, session):
    require(sha(raw)==pin and re.fullmatch('run-[0-9a-f]{32}',name) and mode in MODES, '非本批现场确认')
    data = parse(raw)
    issued, until = data['issued_ns'],data['until_ns']
    require(positive(issued) and positive(until) and issued<=now<until<=issued+120_000_000_000,
            '现场确认未生效、超长或已过期')
    require(re.fullmatch(SESSION,session) and data['coordinator']!=session
            and re.fullmatch(SESSION,data['coordinator']), '非独立协调和操作会话')
    expected = dict(task='EX-030-cli-tab',run=name,mode=mode,materials=sha(compact(bundle)),operator=session,
                    coordinator=data['coordinator'],issued_ns=issued,until_ns=until,idle_confirmed=True)
    require(same(data,expected), '现场确认与当批、模式或操作者不符')
    return data


def authorize(slot, mode, bundle, pin):
    require(os.environ.get('PI_MODEL')=='gpt-6.2-sol' and os.environ.get('PI_REASONING_LEVEL')=='high',
            '非指定现场操作者')
    raw = read(owner.regular(slot/'permit.json'))
    return validate_permit(raw,pin,slot.name,mode,bundle,time_ns(),os.environ.get('PI_SESSION_ID',''))


def active(stamp=None):
    # 仅现场使用。与既有独立校准保持同一 Windows 会话、输入桌面和空闲门槛。
    if str(WAVE) not in sys.path:
        sys.path.insert(0,str(WAVE))
    from h2_session import require_active
    require_active(2)
    current = input_stamp()
    idle_stamp(ct.windll.kernel32.GetTickCount(),current)
    require(stamp is None or stamp==current, '输入发生变化')
    return current


def validate_request(req, slot, case, bundle):
    live = case in MODES
    require(live or case in DRILLS, '未知页签场景')
    require(live==slot.name.startswith('run-') and re.fullmatch('[0-9a-f]{32}',req['nonce'])
            and req['case']==case and req['slot']==slot.name and positive(req['start'])
            and same(req['materials'],bundle), '请求、槽或构建不符')
    if live:
        require(re.fullmatch(SESSION,req['operator']) and slot.name=='run-'+req['nonce'] and re.fullmatch('[0-9a-f]{64}',req['permit'])
                and type(req['input']) is int and 0<=req['input']<2**32, '现场请求未绑定')
    else:
        require(req['permit'] is req['input'] is req['operator'] is None, '演练不接受许可或桌面标记')


def argv(name,case):
    return [str(owner.PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'holder',name,case]


def ticket(folder,req,holder,start):
    return dict(mode=req['case'] if req['case'] in MODES else 'menu',purpose='desktop',nonce=req['nonce'],
                slot=folder.as_posix(),image=req['materials']['cohort']['target'],start=str(start),
                holder=str(holder['pid']),holder_birth=str(holder['birth']))


class GuardedTarget:
    """目标给出每阶段首行后和续行前都重核原父、活动会话、原进程和前景。"""
    def __init__(self, child, req, launch):
        from h2_native import Native
        self.native = Native()
        self.child,self.req,self.launch = child,req,launch
        self.log,self.finish = child.log,child.finish
        self.log['guards'] = []
        self.current = None

    def guard(self, qt):
        owner.parent_identity(self.launch['inherited'],self.launch['owner'])
        identity = owner.API.inspect(self.child.proc)
        require(all(identity[k]==self.log[k] for k in ('handle','birth','pid')) and Path(identity['image'])==TARGET,
                '非原目标')
        active(self.req['input'])
        hwnd,pid = int(qt['main']),w.DWORD()
        thread = self.native.load().GetWindowThreadProcessId(hwnd,ct.byref(pid))
        require(pid.value==identity['pid'] and thread==qt['thread'] and self.native.foreground()==hwnd
                and self.native.focus(hwnd)==hwnd and input_stamp()==self.req['input'], '焦点、前景或输入变化')
        now = tick()
        require(int(qt['qpc'])<=now<min(int(qt['qpc'])+LIMIT,self.req['start']+20*HZ), '守卫已过期')
        self.log['guards'].append(dict(seq=qt['seq'],hwnd=hwnd,thread=thread,at=now,stamp=self.req['input']))

    def receive(self,deadline):
        raw = self.child.receive(deadline)
        if self.current is None:
            self.current = parse(raw)
            self.guard(self.current)
        else:
            self.current = None
        return raw

    def send(self,raw):
        self.guard(self.current)
        self.child.send(raw)


def operate(group,job,folder,env,req,launch,record):
    logs,case = record['children'],req['case']
    readers = prepare(group,job,folder,env,READER,logs)
    holder = launch['child']
    # collect 在所有原等待后才填 job_owner。采样前先用外层原创建身份，退出时由内核计数复核。
    require(holder['pid']==os.getpid() and record['owner_birth']==holder['birth'], '持有者创建身份不符')
    record['job_owner'] = holder['pid']
    record['start'] = tick()
    plan = ticket(folder,req,holder,record['start'])
    owner.claim(folder/'entry.json',plan)
    child = Child(group,job,folder,'target',TARGET,[plan['mode']],env,logs)
    current = win.GetCurrentProcess()
    log = child.log
    log['parent_handle'] = win.DuplicateHandle(current,current,int(child.proc._handle),0x101000,False,0)
    raw = entry.message(plan,case,log)
    log.update(packet=sha(raw),sent=tick())
    child.send(raw+b'\n')
    receipt = child.receive(perf_counter_ns()+2_000_000_000)
    require(receipt==b'consumed:'+sha(raw).encode() and read(owner.regular(folder/'entry-consumed.json'))==raw,
            '未收到原消费回执')
    log['received'] = tick()
    require(job_pids(job)=={c['pid'] for c in logs.values()} and all(c.proc.poll() is None for c in readers.values()),
            '就绪成员有变化')
    owner.parent_identity(launch['inherited'],launch['owner'])
    if case in DRILLS:
        # 真实 desktop 用途入口，永远不写显示确认，不查窗口，不进入采样。
        if case=='wrong-use':
            ack = entry.confirmation(case,raw)
            child.send(ack+b'\n')
            log.update(confirmation=ack.decode(),confirmed=tick())
        elif case=='timeout':
            child.proc.wait(timeout=4)
        return
    auth = authorize(folder.parent,case,req['materials'],req['permit'])
    active(req['input'])
    target = GuardedTarget(child,req,launch)
    require(log['session']==2 and log['image']==req['materials']['cohort']['target'] and
            all(r.log['session']==log['session'] and r.log['image']==req['materials']['cohort']['reader']
                for r in readers.values()), '显示前映像或会话变化')
    ack = 'show:'+log['packet']
    record['show_ns'] = time_ns()
    require(auth['issued_ns']<=record['show_ns']<auth['until_ns'] and
            tick()<min(record['start']+2*HZ,req['start']+10*HZ), '显示前超出确认期限')
    owner.parent_identity(launch['inherited'],launch['owner'])
    require(input_stamp()==req['input'], '显示前输入变化')
    child.send(ack.encode()+b'\n')
    log.update(confirmation=ack,confirmed=tick())
    audit.collect_samples(target,readers,folder,record,req['materials']['cohort'])
    active(req['input'])
    record['stable'] = tick()


def worker(name,case):
    slot = location(name)
    req = owner.load(slot/(case+'-request.json'))
    launch = owner.receive_parent(slot,case,argv(name,case),req)
    owner.validate_clock()
    bundle = materials()
    validate_request(req,slot,case,bundle)
    if case in MODES:
        require(authorize(slot,case,bundle,req['permit'])['operator']==req['operator'] and
                read(owner.regular(slot/'consumed.json'))==compact(req), '许可占用或操作者不符')
        active(req['input'])
    folder = slot/('desktop-'+req['nonce'])
    folder.mkdir()
    require(folder.resolve()==folder,'目标目录重定向')
    env = simple_env(folder)
    env.update(QT_QPA_PLATFORM='windows',QT_PLUGIN_PATH=str(QT/'plugins'),QT_FORCE_STDERR_LOGGING='1',
               QT_QPA_PLATFORM_PLUGIN_PATH=str(QT/'plugins/platforms'),PATH=str(QT/'bin')+';'+env['PATH'])
    job = bind_job()
    record = dict(children={},query=False,request=launch['request'],owner_birth=launch['child']['birth'])
    with ExitStack() as stack:
        events = JobEvents(stack,job)
        for path in sources():
            lock_file(stack,path,bundle['scripts'][path.name])
        lock_file(stack,TARGET,bundle['cohort']['target'])
        lock_file(stack,READER,bundle['cohort']['reader'])
        try:
            with ExitStack() as group:
                operate(group,job,folder,env,req,launch,record)
        except Exception as exc:
            record['error'] = repr(exc)
            raise
        finally:
            events.collect(record)
            record['collected'] = tick()
            dump(folder/'joint.json',record)
    owner.parent_identity(launch['inherited'],launch['owner'])
    return record['children']['target']['wait']


def stopped(folder,req,holder,record):
    logs,case = record['children'],req['case']
    audit.chronology(record)
    require(record['query'] is False and 'show_ns' not in record and 'stable' not in record
            and record['job_active']==1 and record['job_terminated']==0, '演练进入显示路径或未退场')
    counts = event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(len(counts)==len(logs) and all(counts.get(c['pid'])==1 for c in logs.values()), '成员证据不全')
    target = logs['target']
    for role,child in logs.items():
        expected = DRILLS[case] if role=='target' else 24
        require(child['image']==req['materials']['cohort']['target' if role=='target' else 'reader']
                and child['session']==target['session'] and child['medium'] is child['same_user'] is child['eof'] is True
                and child['forced'] is False and not child['extra'] and 'close_error' not in child
                and child['handle']==child['wait_handle'] and child['object']==child['wait_object']
                and type(child['wait']) is int and child['wait']==expected and not read(folder/(role+'.err')),
                '非预期退出或原等待丢失：'+role)
        if role!='target':
            require(child['args']==[role,'batch'] and child['ended']>=target['ended']
                    and not {'request','clock','approval'}.intersection(child) and read(folder/(role+'.out'))==
                    f"{role}-batch:{child['pid']}:query=false\n".encode(), '演练不应发出任何查询')
    plan = ticket(folder,req,holder,record['start'])
    raw = entry.message(plan,case,target)
    require(target['args']==['menu'] and positive(target['parent_handle']) and target['packet']==sha(raw)
            and read(folder/'entry.json')==compact(plan) and read(folder/'entry-consumed.json')==raw
            and read(folder/'target.out')==b'consumed:'+sha(raw).encode()+b'\n'
            and target['received']<record['start']+2*HZ and 'guards' not in target,'演练用途、时序或消费异常')
    if case=='wrong-use':
        require(target['confirmation']==entry.confirmation(case,raw).decode()
                and target['confirmed']<record['start']+2*HZ, '非原核验确认')
    else:
        require('confirmation' not in target and 'confirmed' not in target, '意外发出确认')
    if case=='timeout':
        require(target['ended']>=100*(record['start']+2*HZ), '未等待至原截止')


def visible(folder,req,record):
    raw = read(owner.regular(folder.parent/'permit.json'))
    require(read(owner.regular(folder.parent/'consumed.json'))==compact(req), '现场消费记录不符')
    validate_permit(raw,req['permit'],req['slot'],req['case'],req['materials'],record['show_ns'],req['operator'])
    children = record['children']
    target = children['target']
    require(target['args']==[req['case']] and target['session']==2 and target['confirmed']<req['start']+10*HZ
            and target['ended']<=100*record['stable']<=100*record['collected'], '现场模式、会话或时序不符')
    times = audit.samples(folder,record,req['materials']['cohort'])
    guards = target['guards']
    rows = read(folder/'target.out').splitlines()[1::2]
    require(len(guards)==2*len(STAGES), '守卫缺失或重复')
    for i,stage in enumerate(STAGES):
        qt = parse(rows[i])
        before,after = guards[2*i:2*i+2]
        clock = children[stage]['clock']
        for guard in (before,after):
            require(same(guard,dict(seq=i+1,hwnd=int(qt['main']),thread=qt['thread'],stamp=req['input'],at=guard['at']))
                    and positive(guard['at']), '守卫和原窗口或输入不一致')
        require(int(qt['qpc'])<=before['at']<=clock['sent']<=clock['approved']<=after['at']
                <=clock['verified']<req['start']+20*HZ, '守卫未覆盖查询和确认')
    return times


def review(slot,case,pin=None):
    req = owner.load(slot/(case+'-request.json'))
    validate_request(req,slot,case,materials())
    require(req['permit']==pin,'缺少外部指定的当批摘要')
    launch,end = owner.verify_wait(slot,case,argv(slot.name,case),req,req['start']+WINDOW,DRILLS.get(case,0))
    folder = slot/('desktop-'+req['nonce'])
    require(folder.resolve(strict=True)==folder,'采样目录变化')
    record = owner.load(folder/'joint.json')
    require(record['job_owner']==launch['child']['pid'] and record['owner_birth']==launch['child']['birth']
            and record['request']==launch['request'] and 'error' not in record
            and launch['created']<=record['start']<record['collected']<=end['end'], '持有者身份或等待顺序不符')
    if case in DRILLS:
        stopped(folder,req,launch['child'],record)
        return dict(case=case,wait=end['original_wait'],query=False)
    return dict(case=case,wait=end['original_wait'],query=True,ms=visible(folder,req,record))


def launch_once(slot,case,pin=None):
    owner.validate_clock()
    bundle = materials()
    live = case in MODES
    require(slot==location(slot.name) and live==slot.name.startswith('run-') and (live or case in DRILLS),
            '禁止混用演练与现场')
    if live:
        check_machine(True)
        require(set(inventory(slot))=={'permit.json'},'已使用或非空现场槽')
        operator = authorize(slot,case,bundle,pin)['operator']
        stamp = active()
    else:
        stamp = operator = None
    req = dict(slot=slot.name,case=case,nonce=slot.name[4:] if live else uuid4().hex,
               materials=bundle,permit=pin,input=stamp,operator=operator,start=tick())
    validate_request(req,slot,case,bundle)
    # 固定占用每个现场槽，不按模式另开机会。即使持有者创建或交接失败也不释放。
    if live:
        owner.claim(slot/'consumed.json',req)
    owner.claim(slot/(case+'-request.json'),req)
    code = owner.create(slot,case,argv(slot.name,case),req,os.environ.copy(),req['start']+WINDOW,
                        lambda proc,created:compact(created))
    require(code==DRILLS.get(case,0),'原持有者等待不符：'+case)
    print(review(slot,case,pin),flush=True)


def main(args):
    if args==['materials']:
        print(sha(compact(materials())))
        return
    if len(args)==2 and args[0] in ('probe','audit'):
        slot = location(args[1])
        require(slot.name.startswith('probe-'),'仅接受无窗演练批号')
        if args[0]=='probe':
            slot.mkdir(parents=True)
        for case in DRILLS:
            if args[0]=='probe':
                launch_once(slot,case)
            else:
                print(review(slot,case))
        return
    if len(args)==3 and args[0]=='holder' and args[2] in (*DRILLS,*MODES):
        return worker(*args[1:])
    require(len(args)==4 and args[0] in ('--project-pve-live','review') and args[2] in MODES
            and re.fullmatch('run-[0-9a-f]{32}',args[1]) and re.fullmatch('[0-9a-f]{64}',args[3]),
            '需明确用途、专槽、模式和外部确认原件摘要')
    slot = location(args[1])
    if args[0]=='review':
        print(review(slot,*args[2:]))
    else:
        launch_once(slot,*args[2:])


if __name__=='__main__':
    sys.exit(main(sys.argv[1:]))
