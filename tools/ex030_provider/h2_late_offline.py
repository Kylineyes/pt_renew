"""EX-030：独立离屏持有者与 H2 续行适配。没有可见平台、桌面操作或跨批入口。"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess as sp
import sys
import time
from uuid import uuid4

SELF = Path(__file__).resolve()
sys.path[:0] = [str(SELF.parent),str(SELF.parents[1])]
from async_product_client.process import OriginalHandleApi
from audit_h2_geometry import audit_geometry
from h2_late_build import INPUT, NAMES, QT, identity, locations, parse, read, require, save, sha, verify

BUILD = 'v3'
PIN = 'a0d8c49cc4a936719db65cac66c38aa06b71a6994c342c6a204e97ae96266f8a'
OUTPUT, EVIDENCE = locations(BUILD)
EXE = OUTPUT/'ex030-host.exe'
PYTHON = Path(sys.executable).resolve(strict=True)
API = OriginalHandleApi()
CASES = {'normal':(0,None), 'wrong-token':(10,'续行字节、身份或改名不符'),
         'cancel-exit':(10,'未选择放弃，停止且不重试'), 'early-show':(10,'控制窗提前或重复显示'),
         'preset':(10,'预置续行文件'), 'reject-visible':(2,None)}
EXPECTED, PERMIT, CONSUMED = 'expected-continuation.json','continue.json','continuation-consumed.json'


def slot_for(name):
    require(re.fullmatch('offline-[0-9a-f]{32}',name), '非离屏槽')
    slot = EVIDENCE/name
    require(slot.resolve()==slot and not slot.is_junction() and not slot.is_symlink(), '离屏槽重定向')
    return slot


def rows(slot):
    raw = read(slot/'events.jsonl')
    require(raw.endswith(b'\n') and len(raw)<1024*1024, '事件尾行或大小不符')
    return [parse(line) for line in raw.splitlines()]


def check_inputs(slot, manifest):
    for name in NAMES:
        p = slot/name
        require(p.stat().st_nlink==1 and p.resolve()==p and identity(read(p))==manifest['cohort']['inputs'][name], '输入变化或共享文件')


def environment(slot):
    env = {k:v for k,v in os.environ.items() if k.upper() in ('SYSTEMROOT','WINDIR','SYSTEMDRIVE','COMSPEC','USERPROFILE',
           'HOMEDRIVE','HOMEPATH','LOCALAPPDATA','APPDATA','PROGRAMFILES','PROGRAMFILES(X86)','PROGRAMDATA','PATHEXT')}
    env.update(TMP=str(slot),TEMP=str(slot),QT_QPA_PLATFORM='offscreen',QT_PLUGIN_PATH=str(QT/'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(QT/'plugins/platforms'),PATH=os.pathsep.join(
                   [str(QT/'bin'),str(Path(os.environ['SystemRoot'])/'System32'),os.environ['SystemRoot']]))
    return env


def check_token(data, child):
    fields = parse(data)
    require(set(fields)=={'scenario','nonce','pid','birth'} and fields['scenario']=='H2' and
            fields['pid']==str(child['pid']) and fields['birth']==str(child['birth']) and
            re.fullmatch('[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}',fields['nonce']), '非本次 H2 声明')


def publish(slot, case, proc, child):
    # 离屏父级只发布本次宿主声明，不构造现场原图意见。负例只改变场景。
    end = time.monotonic()+8
    while time.monotonic()<end and proc.poll() is None:
        if (slot/EXPECTED).is_file() and (slot/'events.jsonl').read_bytes().endswith(b'\n'):
            current = rows(slot)
            if current[-1]['event']=='await-continuation':
                break
        time.sleep(.01)
    else:
        raise ValueError('等待离屏同框续行失败')
    audit_geometry(current,complete=False)
    require(current[-2]['event']=='discard-active' and current[-2]['box']==current[-1]['box']!='0' and
            all(r['control']=='0' and not r['control_visible'] for r in current), '非原框或已提前显示控制窗')
    raw = read(slot/EXPECTED)
    check_token(raw, child)
    issued = raw.replace(b'"H2"',b'"p2-late"') if case=='wrong-token' else raw
    staging = slot/'continuation-pending'
    save(staging,issued)
    require(API.inspect(proc)==child and read(staging)==issued and read(slot/EXPECTED)==raw and
            not (slot/CONSUMED).exists() and rows(slot)==current and time.monotonic()<end,'发布前进程或声明改变')
    started = time.perf_counter_ns()
    staging.rename(slot/PERMIT)  # 同目录、Windows 无覆盖，仅此一次。
    save(slot/'publication.json',dict(before=started,after=time.perf_counter_ns(),sha256=sha(issued)))


def owned(slot, role, argv, case):
    holder = role=='holder'
    owner = API.current_identity()
    with (slot/(role+'.log')).open('xb') as log:
        start = time.perf_counter_ns()
        proc = sp.Popen(argv, cwd=slot, env=None if holder else environment(slot), creationflags=sp.CREATE_NO_WINDOW,
                        stdin=sp.PIPE if holder else sp.DEVNULL, stdout=log, stderr=sp.STDOUT)
        try:
            child = API.inspect(proc)
            require(Path(child['image']).resolve()==Path(argv[0]),'创建的映像不符')
            receipt = dict(owner=owner,child=child,start=start,argv=argv,object=id(proc))
            save(slot/(role+'-created.json'),receipt)
            if holder:
                proc.stdin.write(json.dumps(receipt).encode()+b'\n')
                proc.stdin.close()
            elif case in ('normal','wrong-token','cancel-exit'):
                publish(slot,case,proc,child)
        finally:
            try:
                if proc.stdin and not proc.stdin.closed:
                    proc.stdin.close()
                code = proc.wait(timeout=40 if holder else 20)
            except sp.TimeoutExpired:
                save(slot/(role+'-timeout.json'),dict(pid=proc.pid,original_wait=None))
                if not holder:
                    proc.kill()  # 仅终止本创建者持有的离屏自测，超时永远失败。
                    proc.wait(5)
                raise
            save(slot/(role+'-exit.json'),dict(owner=owner,pid=proc.pid,handle=int(proc._handle),object=id(proc),
                                              original_wait=code,end=time.perf_counter_ns()))
    return code


def target_args(case):
    # 错入口负例仍强制 offscreen 环境，宿主须在创建 Qt 前拒绝。
    mode = case if case in ('early-show','cancel-exit') else 'normal'
    return [str(EXE),'--approved-visible-diagnostic' if case=='reject-visible' else '--offline-h2',mode]


def holder(name):
    slot = slot_for(name)
    receipt = parse(sys.stdin.buffer.readline(8192))
    plan = parse(read(slot/'plan.json'))
    me = API.current_identity()
    require(slot==Path.cwd() and receipt==parse(read(slot/'holder-created.json')) and
            receipt['owner']['pid']==os.getppid() and all(receipt['child'][k]==v for k,v in me.items()) and
            plan['pin']==PIN and plan['name']==name and plan['case'] in CASES and plan['visible_allowed'] is False,
            '非原创建者、计划或独立持有者')
    manifest = verify(BUILD,PIN)
    check_inputs(slot,manifest)
    require(0<time.perf_counter_ns()-plan['start']<30_000_000_000 and identity(read(EXE))==manifest['image'],
            '离屏计划过期或目标映像变化')
    case = plan['case']
    if case=='preset':
        save(slot/PERMIT,b'{}')
    code = owned(slot,'target',target_args(case),case)
    return 0 if code==CASES[case][0] else 1


def review_events(events, child, raw):
    audit_geometry(events)
    names = [e['event'] for e in events]
    expected = ['start']+['qt-module']*4+['before-move','dirty-from-move','after-move','request','watcher-created',
        'discard-active','await-continuation','continuation-consumed','nested-inspect-start','nested-geometry',
        'nested-inspect-return','outer-choice-observed','business-destroyed','watcher-finished-observed','watcher-destroyed',
        'post-drain','business-result','control-shown','control-ready','finish-pressed','finish-released','stop','pre-close','exit-active','exit-choice',
        'exit-destroyed','main-closed','control-closed','final-geometry','final']
    require(names==expected and all(int(a['ns'])<=int(b['ns']) for a,b in zip(events,events[1:])), '事件缺失、重排或重复')
    phases = [('begin',6),('move',2),('discard',3),('wait',2),('nested',3),('confirm-result',6),
              ('verified',2),('ready',3),('exit',6),('closed',2)]
    require([e['phase'] for e in events]==[phase for phase,count in phases for _ in range(count)],'H2 阶段不符')
    r = {e['event']:e for e in events}
    start = r['start']
    require(start['platform']=='offscreen' and start['offscreen_driver'] is True and start['case']=='normal' and
            start['pid']==str(child['pid']) and start['birth']==str(child['birth']), '宿主身份或平台不符')
    modules = {Path(e['path']).resolve(strict=True) for e in events[1:5]}
    require(modules=={(QT/p).resolve(strict=True) for p in ('bin/Qt6Core.dll','bin/Qt6Gui.dll','bin/Qt6Widgets.dll',
            'plugins/platforms/qoffscreen.dll')}, '平台模块不符')
    for event in ('before-move','dirty-from-move','discard-active','nested-inspect-return','post-drain',
                  'business-result','stop','pre-close','final'):
        state = r[event] if event=='dirty-from-move' else r[event]['state']
        require(all(type(state[k]) is int for k in ('board_signals','net_signals','watchers')) and
                state['board_signals']==state['net_signals']==0 and state['has_net'] is False and
                state['watchers']==int(event in ('discard-active','nested-inspect-return')), '出现非计划信号、网表或异步任务')
        if event in ('stop','pre-close','exit-active','final'):
            require(state==r['business-result']['state'],'收尾期间工作文档或历史改变')
    board = Path(r['before-move']['state']['path'])
    require(Path(r['request']['path'])==board.with_name('B.PCB') and r['request']['request']=='B-discard' and
            r['request']['with_net'] is False and Path(r['nested-inspect-start']['path'])==board.with_name('C.PCB'), 'B/C 请求不符')
    require(r['watcher-created']['watcher']==r['watcher-finished-observed']['watcher']==r['watcher-destroyed']['watcher']!='0'
            and r['post-drain']['state']['watchers']==0 and r['business-result']['ok'] is True, '异步任务未唯一排空')
    check_token(raw,child)
    require(r['continuation-consumed']['sha256']==sha(raw) and r['nested-inspect-return']['returned'] is False and
            r['nested-inspect-return']['same_modal'] is True and r['outer-choice-observed']['destructive'] is True,
            '续行或嵌套拒绝不符')
    first, second = r['discard-active']['box'], r['exit-active']['box']
    main, panel = r['before-move']['main'],r['control-shown']['control']
    require(len({main,first,second,panel,'0'})==5 and all(e['box']==first and e['lifetime']==1 for e in
            events[names.index('discard-active'):names.index('outer-choice-observed')+1]) and
            r['exit-choice']['box']==second and r['exit-choice']['destructive'] is True, '两框身份或生命周期不符')
    require(r['control-shown']['status']=='场景：H2 / 阶段：verified\nA.PCB 已修改，可撤销' and
            r['control-shown']['proceed_enabled'] is False and r['main-closed']['main']=='0' and
            all(e['main']==main for e in events[names.index('before-move'):names.index('main-closed')]) and
            r['discard-active']['object']!=r['exit-active']['object'], '主窗、两框对象或 H2 状态文案错误')
    reveal = names.index('control-shown')
    require(all(e['control']=='0' and e['control_shows']==0 and not e['control_visible'] for e in events[:reveal]) and
            all(e['control']==panel and e['control_visible'] for e in events[reveal:names.index('control-closed')]) and
            all(e['control_shows']==1 for e in events[reveal:]) and r['control-ready']['focus']=='正常收尾' and
            r['stop']['reason']=='user-stop' and r['pre-close']['attempt']==1 and r['final']['code']==0 and
            r['final']['destroyed']==2 and not r['final']['control_visible'], '控制窗提前、替换、未就绪或关窗异常')
    def delta(a,b):
        return (int(r[b]['ns'])-int(r[a]['ns']))/1e6
    ready = delta('business-destroyed','control-ready')
    hidden = delta('control-closed','final')
    require(0<=ready<1500 and hidden>=4100,'转场或关闭观察期限不符')
    return dict(move_to_request_ms=delta('dirty-from-move','request'),show_ms=delta('business-destroyed','control-shown'),
                ready_ms=ready,hidden_ms=hidden,events=len(events))


def review(name, manifest):
    slot = slot_for(name)
    get = lambda f:parse(read(slot/(f+'.json')))
    plan = get('plan')
    case = plan['case']
    require(plan['pin']==PIN and plan['name']==name and plan['visible_allowed'] is False and case in CASES,'计划不符')
    check_inputs(slot,manifest)
    target_code, reason = CASES[case]
    h,t = get('holder-created'),get('target-created')
    he,te = get('holder-exit'),get('target-exit')
    require(h['child']['birth']<=t['child']['birth'] and h['child']['pid']!=t['child']['pid'] and
            h['argv']==holder_args(name) and t['argv']==target_args(case) and
            all(h['child'][k]==v for k,v in t['owner'].items()) and
            plan['start']<=h['start']<t['start']<te['end']<he['end'] and t['start']-plan['start']<30_000_000_000,
            '持有者、目标或时序不符')
    for launch,end,code in ((h,he,0),(t,te,target_code)):
        c = launch['child']
        require(c['original_handle'] is True and c['handle']==end['handle']>0 and c['pid']==end['pid'] and
                Path(c['image']).resolve()==Path(launch['argv'][0]) and launch['object']==end['object'] and
                launch['owner']==end['owner'] and end['original_wait']==code,'原对象等待不符')
    require(t['child']['birth']>0 and t['owner']['original_handle'] is True and h['owner']['original_handle'] is True,
            '缺原进程创建身份')
    result = dict(case=case,slot=name,waits=[target_code,0],visible_allowed=False)
    require(not list(slot.glob('*-timeout.json')) and not read(slot/'holder.log'), '存在超时或持有者异常')
    if case=='reject-visible':
        require(not (slot/'events.jsonl').exists(),'错误入口已执行')
        return result
    events = rows(slot)
    if reason:
        require(events[-1]['event']=='failed' and events[-1]['reason']==reason and not any(e['event']=='final' for e in events),
                '非预期拒绝')
        if case=='cancel-exit':
            require(events[-2]['event']=='exit-choice' and events[-2]['destructive'] is False and
                    sum(e['event']=='pre-close' for e in events)==1 and read(slot/CONSUMED)==read(slot/EXPECTED),
                    '未观察到取消或重试关闭')
        else:
            require(not (slot/CONSUMED).exists() and not any(e['event'] in ('nested-inspect-start','stop') for e in events),
                    '错误消费或收尾')
            if case=='wrong-token':
                check_token(read(slot/EXPECTED),t['child'])
                require(read(slot/PERMIT)==read(slot/EXPECTED).replace(b'"H2"',b'"p2-late"'), '反例非旧场景')
        return dict(result,reason=reason)
    raw = read(slot/EXPECTED)
    publication = get('publication')
    require(t['start']<=publication['before']<=publication['after']<te['end'] and
            read(slot/CONSUMED)==raw and publication['sha256']==sha(raw) and not (slot/PERMIT).exists() and
            Path(next(e for e in events if e['event']=='before-move')['state']['path'])==slot/'A.PCB', '原槽或续行回执变化')
    return dict(result,**review_events(events,t['child'],raw))


def holder_args(name):
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--holder',name]


def run(case,manifest):
    name = 'offline-'+uuid4().hex
    slot = slot_for(name)
    slot.mkdir()
    print('离屏槽：',name,case,flush=True)
    for f in NAMES:
        save(slot/f,read(INPUT/f))
    check_inputs(slot,manifest)
    save(slot/'plan.json',dict(case=case,name=name,pin=PIN,start=time.perf_counter_ns(),visible_allowed=False))
    require(owned(slot,'holder',holder_args(name),case)==0,'离屏持有者未按预期完成')
    result = review(name,manifest)
    save(slot/'result.json',result)
    print(result,flush=True)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--holder')
    group.add_argument('--review')
    group.add_argument('--case',choices=(*CASES,'all'))
    args = parser.parse_args()
    if args.holder:
        sys.exit(holder(args.holder))
    checked = verify(BUILD,PIN)
    if args.review:
        print(review(args.review,checked))
    else:
        for label in CASES if args.case=='all' else [args.case]:
            run(label,checked)
        require(checked==verify(BUILD,PIN),'离屏回归期间构建变化')
