"""H2 可见端专用持有者。没有签发功能，不从环境或参数选择映像。两个批准摘要均为空时立即拒绝。"""
from collections import Counter
from contextlib import ExitStack, redirect_stdout
import ctypes as ct
import os
from pathlib import Path
import sys
import time

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
from h2_owner import Holder, proof
from h2_operator_chain import check_holder, enter
from h2_ownership import claim, create, load, parent_identity, positive, receive_parent, remaining, same, settlement, validate_clock
from h2_live_gate import ONCE, locations, no_conflict, pins, read_authority
from h2_candidate import QT, identity, parse, pinned, read, require, sha
from h2_channel import FRAMES
from h2_coordinator import Context, Coordinator, cycle
from h2_dual import ACTIONS, HZ, READS
from h2_entry_build import LIVE
from h2_entry_check import BASE as ENTRY, OUT, PIN, PYTHON, compact
from h2_late_build import INPUT, NAMES, save
from h2_late_offline import EVIDENCE, PIN as INPUT_PIN, check_inputs
from h2_observe import Stream
from h2_runtime import EXE, IMAGE
from h2_warm import DEST, RUNTIME_PIN, check_binding, check_package, confirm_caps, qualification, verify
from guest_probe import count_processes
from guest_runtime import digest, inventory, simple_env
from p1_plan import lifecycle
from p1_port import pending, witness_member
from p2_continuation import regular
from p2_plan import idle
from pve_build import check_machine
from pve_probe import fresh_profile, lock_file, query
from pve_witness import event_counts, inspect
from read_main import input_stamp, load_checks
from read_route import handshake, stage, tick

MODE='--external-h2'
TARGET=[str(EXE),MODE]


def command(name):
    locations(name)
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--holder',name]


def bind_files(stack,name,request):
    _,_,plan,grant=locations(name)
    lock_file(stack,regular(plan),request['plan'])
    lock_file(stack,regular(grant),request['grant'])
    lock_file(stack,regular(ONCE),sha(compact(request)))


def prepare_inputs(stack,slot,entry):
    manifest=parse(pinned(EVIDENCE/'manifest.json',INPUT_PIN))
    for name in NAMES:
        data=read(INPUT/name)
        require(identity(data)==manifest['cohort']['inputs'][name],'合成输入变化')
        save(slot/name,data)
        lock_file(stack,slot/name,sha(data))
    check_inputs(slot,manifest)
    for name in (LIVE,'move/keys-read.exe','modal/keys-read.exe','modal/discard-reader.ps1'):
        lock_file(stack,regular(OUT/name),entry['artifacts'][name][1])
    for name in ('bin/Qt6Core.dll','bin/Qt6Gui.dll','bin/Qt6Widgets.dll','bin/Qt6Concurrent.dll',
                 'plugins/platforms/qwindows.dll'):
        path=QT/name
        lock_file(stack,path.resolve(strict=True),entry['inputs']['protected'][str(path)][1])
    return manifest


def runtime_env(env,request,child,entry):
    require(not any(k.upper().startswith('EX030_') for k in env) and child['image']==str(EXE) and
            child['original_handle'] is True and request['image']==IMAGE,'混入旧环境或非原目标')
    check_binding(request.get('binding'))
    _,root,_,_=locations(request['name'])
    return dict(env,EX030_ROOT=str(root),EX030_READ='1',EX030_H2='unified',EX030_TARGET_PID=str(child['pid']),
                EX030_TARGET_BIRTH=str(child['birth']),EX030_H2_START=str(request['start']),
                EX030_H2_ENTRY=sha(entry),EX030_H2_PLAN=request['plan'])


def stage_runtime(root,request,data,stack):
    check_binding(request.get('binding'))
    check_package(data)
    dist,node,launcher=stage(root,data,stack,DEST)
    # 通用 stage 已占用服务端、侧车、版本号等；本批另有启动脚本中的依赖摘要变化。
    lock_file(stack,regular(dist/'orcad.js'),data['slot']['orcad.js'])
    return dist,node,launcher


class LiveHolder(Holder):
    def __init__(self,request,grant,parent,data):
        require(pins()==(request['plan'],request['grant']),'没有本次双重批准')
        check_binding(request.get('binding'))
        check_package(data)
        slot,self.root,_,_=locations(request['name'])
        super().__init__(slot,request,parent,request['start']+1500*HZ)
        self.audit,_,self.active,self.native,self.api=load_checks()
        self.stamp=grant['stamp']
        self.grant=grant
        self.data=data
        self.entry=parse(pinned(ENTRY/'manifest.json',PIN))
        self.record.update(binding=request['binding'],plan_hash=request['plan'],grant=request['grant'],input_stamp=self.stamp,qpc_hz=HZ)

    @property
    def exit_timeout(self):
        return remaining(self.request['start'],self.deadline)

    def check_owner(self):
        super().check_owner()
        require(pins()==(self.request['plan'],self.request['grant']) and same(load(ONCE),self.request),
                '正式独占回执或批准变化')
        self.active(2)

    def prepare_guard(self):
        self.check_owner()
        remaining(self.request['start'],self.grant['prepare_until'])
        require(input_stamp()==self.stamp,'准备期间桌面输入发生变化')

    def children_pid(self,name):
        return self.record['identities'][name]['pid']

    def confirm(self,root,ready,stdout):
        self.prepare_guard()
        require(root==self.root,'握手根目录变化')
        save(self.slot/'hello.raw',stdout)
        confirm_caps(self.audit,self.audit.decode(stdout),load(root/'trace/response-1.raw'),ready['runtimeId'])

    def observe(self,server,children,ready,cli_env,stdout):
        self.prepare_guard()
        self.server,self.children,self.ready,self.cli_env=server,children,ready,cli_env
        record=self.record
        handshake(self.root,record,ready,stdout,self.begin)
        self.runtime=self.api.inspect(server)
        raw=pending(server.stderr)
        save(self.root/'trace/runtime-start.stderr',raw)
        require(fresh_profile(raw) and record['caps'] and record['private_acl'] and record['command_chain'] and
                not read(regular(self.root/'trace/provider.stderr')) and
                self.runtime['pid']==self.children_pid('runtime')==ready['pid'] and
                self.runtime['birth']==record['identities']['runtime']['birth'],'启动诊断或原运行时不符')
        for name in ('provider','sidecar'):
            require(ct.windll.kernel32.GetProcessId(children[name])==self.children_pid(name),'常驻进程已换代')
        rows=Stream(self.slot/'events.jsonl',1024*1024).update()
        require(rows and rows[0]['event']=='start' and positive(rows[0]['thread']),'缺原 GUI 线程')
        context=Context(self.audit,self.slot,self.root,self.request['plan'],self.grant['operator'],Path(self.grant['journal']),
                        self.request['start'],record['target'],rows[0]['thread'],ready['runtimeId'],self.entry)
        record.update(ready=ready,runtime=self.runtime,startup_stderr=sha(raw),thread=context.thread,
                      handles={k:children[k].value for k in ('provider','sidecar')})
        save(self.slot/'routing.json',record)
        record['routing_sha256']=digest(self.slot/'routing.json')
        self.prepare_guard()
        # 读图提示单独落盘，不能与持有者的异常输出混淆。
        with (self.slot/'prompts.log').open('x',encoding='utf-8') as log,redirect_stdout(log):
            record['cycle']=cycle(Coordinator(context,self))
        record['post_input']=self.stamp

    def run(self,stack):
        r=self.request
        require(same(read_authority(r['name']),(r,self.grant)) and
                same(load(ONCE),r) and not self.root.exists(),'批准变化或运行时槽已用')
        self.prepare_guard()
        dist,node,launcher=stage_runtime(self.root,r,self.data,stack)
        manifest=prepare_inputs(stack,self.slot,self.entry)
        env=simple_env(self.root)
        self.reader_env=dict(env,EX030_ROOT=str(self.root),EX030_READ='1')
        target_env=simple_env(self.slot)
        target_env.update(QT_QPA_PLATFORM='windows',QT_PLUGIN_PATH=str(QT/'plugins'),
                          QT_QPA_PLATFORM_PLUGIN_PATH=str(QT/'plugins/platforms'),
                          PATH=str(QT/'bin')+os.pathsep+target_env['PATH'])
        inspect(self.root,env)
        no_conflict()
        require(count_processes(self.observer.job)==1 and idle(self.active)==self.stamp,'准备未排空或桌面不空闲')
        me=self.api.current_identity()
        entry=dict(mode=MODE,nonce=r['name'][6:],slot=self.slot.as_posix(),start=str(r['start']),image=IMAGE,
                   holder=str(me['pid']),holder_birth=str(me['birth']))
        save(self.slot/'entry.json',compact(entry))
        lock_file(stack,self.slot/'entry.json',sha(compact(entry)))
        self.prepare_guard()
        def packet(proc,launch):
            self.prepare_guard()
            self.proc,self.ident=proc,launch['child']
            require(self.ident['image']==str(EXE) and same(launch['owner'],me),'原目标或持有者变化')
            witness_member(self.record,self.observer.job,'target',self.ident)
            self.record['target']=dict(self.ident,sha256=IMAGE)
            raw=compact(dict(entry,pid=str(proc.pid),birth=str(self.ident['birth']),handle=str(launch['inherited'])))
            self.approval=dict(self.grant,entry=sha(raw),holder=dict(me,inherited=launch['inherited']))
            return raw
        def connected(proc,launch,raw):
            consumed=self.slot/'entry-consumed.json'
            until=min(self.grant['prepare_until'],tick()+8*HZ)
            while not (self.slot/'pulse.jsonl').exists():
                self.prepare_guard()
                require(tick()<until and proc.poll() is None,'入口或首次观察超时')
                time.sleep(.01)
            lock_file(stack,regular(consumed),sha(raw))
            bound=runtime_env(env,r,launch['child'],raw)
            self.prepare_guard()
            self.begin=tick()
            query(self.root,self.observer.job,bound,launcher,self.record,node=node,slot=dist,companions=(proc,),
                  on_ready=self.observe,p2=self)
        code=create(self.slot,'target',TARGET,r,target_env,self.deadline,packet,connected)
        self.record['end_input']=input_stamp()
        require(code==0 and self.record['post_input']==self.record['end_input'] and inventory(dist)==self.data['slot'],
                '目标退出、输入或绑定制品变化')
        lifecycle(self.root,self.record['identities'],26)
        check_inputs(self.slot,manifest)
        return code


def verify_members(record,processes):
    require(set(processes)=={FRAMES[n-1].label for n in READS} and
            set(record['identities'])=={'runtime','sidecar','provider'},'不是完整十五阶段或三常驻进程')
    expected={'target':record['target']}
    for n in READS:
        label=FRAMES[n-1].label
        members=processes[label]
        keys={'cli','reader'}|({'action'} if n+1 in ACTIONS else set())
        require(set(members)==keys,'缺原读取器、CLI 或动作进程')
        for key,p in members.items():
            require(p['original_handle'] is True and same(p['wait'],0) and p.get('timeout') is False and not p.get('forced')
                    and all(positive(p[k]) for k in ('pid','birth','handle')),
                    '阶段子进程退出异常')
            expected[label+'.'+key]=p
    require(same(record['members'],{k:[v[f] for f in ('pid','birth','handle')] for k,v in expected.items()}),
            '作业成员和原创建证据不符')
    fixed=[*record['identities'].values(),record['launcher']]
    require(all(p['session']==2 and p['medium'] is p['same_user'] is True and
                positive(p['pid']) and positive(p['birth']) for p in fixed),'常驻进程或发起器用户与会话不符')
    roles=[*expected.values(),*fixed]
    counts=event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(len({(v['pid'],v['birth']) for v in roles})==len(roles) and
            all(counts.get(pid,0)>=num for pid,num in Counter(v['pid'] for v in roles).items()),'作业事件未覆盖原进程')


def verify_clock(record,request,created,waited,provider):
    # perf_counter_ns 与 QPC 同源；原纳秒值参与比较，不向下取整以绕过截止。
    start=request['start']
    hello=record['handshake_qpc']
    issued=record['cycle']['issued']
    actions=[issued[str(n)] for n in ACTIONS]
    early=[created,provider['started'],provider['created'],hello['runtime_received'],
           hello['provider_sent'],hello['provider_received']]
    late=[provider['exited'],provider['closed'],waited,record['collected']]
    require(all(positive(v) for v in [*early,*actions,*late,record['runtime_start_ns'],record['runtime_wait_ns'],
                record['children_wait_ns']]) and start<=created and created*100<=record['runtime_start_ns'] and
            record['runtime_start_ns']<=100*min(provider['started'],hello['runtime_received']) and
            provider['started']<=provider['created']<=hello['provider_sent'] and
            hello['runtime_received']<=hello['provider_sent']<=hello['provider_received']<start+300*HZ and
            hello['provider_received']<actions[0] and actions==sorted(set(actions)) and
            issued['20']<start+1080*HZ and actions[-1]+41_000_000<=provider['exited']<=provider['closed'] and
            provider['closed']*100<=record['runtime_wait_ns']<=record['children_wait_ns']<=waited*100 and
            waited<=record['collected']<start+1500*HZ,'原握手、十次发出、观察或两层结算时间冲突')


def settle(request):
    name=request['name']
    slot,root,_,_=locations(name)
    deadline=request['start']+1500*HZ
    record,result=settlement(slot,request,'holder',command(name),TARGET,deadline,0,MODE)
    check_binding(request.get('binding'))
    check_binding(record.get('binding'))
    check_binding(load(slot/'routing.json').get('binding'))
    require(record['qpc_hz']==HZ and positive(record['thread']) and
            read(regular(slot/'provider-used.sha256'))==digest(slot/'entry-consumed.json').encode() and
            same(load(ONCE),request) and same(load(slot/'holder.once'),proof(load(slot/'holder-created.json'))) and
            same(record['target'],dict(load(slot/'target-created.json')['child'],sha256=IMAGE)) and
            record['plan_hash']==request['plan'] and record['grant']==request['grant'] and
            record['cycle']['waits_pending'] is True and record['cycle']['dispatch_allowed'] is False and
            set(record['cycle']['issued'])==set(map(str,ACTIONS)) and
            all(same(v,0) for k,v in record.items() if k.startswith('console') and k.endswith('_wait')) and
            record['post_input']==record['end_input'] and all(record[k] is True for k in
            ('caps','fresh_profile','pipe_owner','command_chain','private_acl')) and all(same(record[k],0) for k in
            ('cli_wait','cli_stderr_bytes','runtime_wait','server_exit','sidecar_wait','provider_wait')),
            '外层回执、输入或常驻进程等待不符')
    require(digest(slot/'routing.json')==record['routing_sha256'] and
            all(same(record[k],v) for k,v in load(slot/'routing.json').items() if k!='members'),'运行时路由发生变化')
    provider=lifecycle(root,record['identities'],26)
    verify_clock(record,request,load(slot/'target-created.json')['created'],load(slot/'target-exit.json')['end'],provider)
    verify_members(record,{FRAMES[n-1].label:load(slot/(FRAMES[n-1].label+'.json'))['processes'] for n in READS})
    # 结算只补原等待，不代替后续对原图、原帧、发出时钟及宿主事件的独立审核。
    return dict(result,waits_pending=False,review_pending=True)


def launch(name):
    """只接受已核准等待者的原管道交接，不接受操作者直接在此发起。"""
    pins()
    validate_clock()
    check_machine(True)
    request,grant=read_authority(name)
    link=enter(request,'outer')
    slot,root,_,_=locations(name)
    require(not slot.exists() and not root.exists() and not ONCE.exists(),'机会已消费或旧槽')
    no_conflict()
    require(idle(load_checks()[2])==grant['stamp'],'空闲批准后已有输入')
    remaining(request['start'],grant['prepare_until'])
    parent_identity(link['inherited'],link['owner'])
    check_binding(request.get('binding'))
    claim(ONCE,request)
    with ExitStack() as stack:
        bind_files(stack,name,request)
        slot.mkdir(mode=0o700)
        code=create(slot,'holder',command(name),request,None,request['start']+1500*HZ,lambda proc,h:compact(h))
        require(code==0,'原持有者异常，不重试')
        parent_identity(link['inherited'],link['owner'])
        result=settle(request)
        remaining(request['start'],request['start']+1500*HZ)
        save(slot/'settled.json',result)
        return result


def child(name):
    pins()
    validate_clock()
    slot,root,_,_=locations(name)
    request,grant=read_authority(name)
    parent=receive_parent(slot,'holder',command(name),request)
    check_holder(request,parent)
    require(same(load(ONCE),request) and not root.exists() and
            {p.name for p in slot.iterdir()}=={'holder-created.json','holder.log'},'缺全局消费或槽有预置材料')
    check_machine(True)
    data=verify(RUNTIME_PIN)
    qualification(data)
    with ExitStack() as stack:
        bind_files(stack,name,request)
        return LiveHolder(request,grant,parent,data).execute()


if __name__=='__main__':
    require(len(sys.argv)==3 and sys.argv[1]=='--holder','只接受已批准原父级的持有者交接')
    sys.exit(child(sys.argv[2]))
