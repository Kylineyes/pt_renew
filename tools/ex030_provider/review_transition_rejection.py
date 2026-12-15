"""只读复核转场拒绝：两图、一续行、一次业务放弃后焦点留在主窗。永不签发或补造后验。"""
from collections import Counter
import json

from discard_outer import command
from guest_runtime import digest,need
from p1_plan import lifecycle
from p2_continuation import review_observation
from p2_discard import SIGNALS,check_board,check_through_destruction
from p2_live import caps
from p2_plan import BASE,ROOT,load_checks
from p2_port import arguments,budget,grant,stable
from p2_transition import MODE,ROUTE,check_guard,transition_binding,transition_frame,transition_sequence
from pve_witness import event_counts
from read_route import trace
from review_p2 import order

RUN = 'ex030-b876a5404e8f478ca45f13ce3da88b4a'
PLAN = '094487312ca405a175fd958b30fb50adf0e572f00617405a227695b359d50846'
BUILD = 'a11379d3e0f5985ac2c10ff5e6d8ef75df470faa25a178b3726ba95cf7810f8c'
REPORT = '3958b6d965aa181912a2e257bffbfd74c11f5740a66a56544bf4570f84ca83ef'
ERROR = '首框销毁后 1500 ms 内控制窗未自然取得前景和正常收尾焦点'


def focus_rejection(audit,records,item,folder):
    need('post' not in item and 'post' not in item['marks'],'不能为未进入的控制窗补后验')
    start = item['before']['qt']
    destroyed = check_through_destruction(audit,records,item,folder,'business',check_guard,MODE)
    order([r['qpc'] for r in records])
    retained = [r for r in records if r['phase']=='retained']
    need(len(retained)>1 and records[-len(retained):]==retained and
         all(r['phase']=='business' for r in records[:-len(retained)]) and
         records[3]['event']=='background' and records[3]['front']==records[3]['local']=='main' and
         records[3]['focus']=='canvas','不是原主窗在前、控制窗在后的单次业务放弃')
    for i,r in enumerate(records):
        need(all(r[k]==start[k] for k in ('pid','thread','control')) and
             (r['main']==start['main'] if i else r['main']=='0') and r['controlVisible'] and
             r['controlCurrent']==start['control'] and r['secondOther']=='0' and
             not any(r[k] for k in ('finishPressed','finishReleased','finishClicked','closeCalls','drained')),
             '窗口或进程变化、额外关窗或误入正常收尾')
        if i==len(records)-1:
            need(r['event']=='failed' and r['valid'] is False and r['error']==ERROR and
                 r['qpc']-destroyed>=15_000_000,'缺精确的自然转焦失败原因或未到观察截止')
        else:
            check_board(audit,r,mode=MODE)
    for r in retained:
        need(r['front']==r['local']=='main' and r['focus']=='canvas' and not r['ready'] and
             r['gone'] and r['choice']=='discard' and r['other']==r['firstOther']==start['other'] and
             r['lifetime']==1 and all(audit.eq(r[k],1) for k in SIGNALS) and
             r['innerResult'] is r['outerResult'] is False and r['innerCalls']==r['outerCalls']==1 and
             r['mainVisible'] and r['mainCurrent']==start['main'] and not r['modal'] and
             all(audit.eq(r[k],start[k]) for k in ('dirty','revision','undo','redo','tracks','sameWorking',
                                                    'sameOriginal','selected','pending')),
             '并非始终回到原画布、原业务框未销毁或历史变化')
    need(all(r['event']=='sample' and 0<=r['qpc']-destroyed<15_000_000 for r in retained[:-1]),
         '转焦采样时序不符')
    # Win32 与 Qt 采样不同步。按实际调用时间切分，不用最近一次 Qt 行时间替代。
    clock = {q['qpc'] for q in records}
    inside = []
    previous = item['marks']['action_complete']
    for row in item['transfer']:
        need(row['ok'] is True and row['thread']==start['thread'] and row['qt'] in clock and
             row['qt']<=row['start'] and previous<=row['start']<=row['end'],'线程证据缺失或时序异常')
        previous = row['end']
        expected = int(start['other'] if row['end']<destroyed else start['main'])
        need(all(row[k]==expected for k in ('front','active','focus','after')),'Win32 未见同一主窗或与 Qt 矛盾')
        if destroyed<=row['start'] and row['end']<destroyed+15_000_000:
            inside.append(row)
    need(len(inside)==73 and len(retained)==39 and len(item['transfer'])==76 and previous>=records[-1]['qpc'],
         '原批观察序列不完整')
    return dict(qt_samples=len(retained)-1,win32_samples=len(inside),
                first_main_ms=(inside[0]['start']-destroyed)/10000,
                last_main_ms=(inside[-1]['start']-destroyed)/10000,
                rejection_ms=(records[-1]['qpc']-destroyed)/10000)


def check_exit(audit,report,slot,root):
    outer,wait = [audit.read(BASE/(RUN+suffix)) for suffix in ('.outer.json','.wait.json')]
    need(outer['argv']==command(RUN,PLAN,'transition') and outer['plan']==PLAN and
         outer['session']==report['session'] and outer['parent']['pid']==report['outer_pid'] and
         outer['input_stamp']==report['input_stamp']==report['end_input'] and
         digest(BASE/(RUN+'.outer.json'))==wait['start_hash'] and
         all(wait['holder'][k]==v for k,v in report['holder'].items()) and
         report['holder']['pid']==report['job_owner'] and report['holder']['original_handle'] and
         report['target']['original_handle'] and report['target_wait']==10 and wait['holder_wait']==1 and
         (BASE/(RUN+'.operator.exit')).read_bytes()==b'1' and report['job_active']==1 and
         report['remaining']==report['job_terminated']==0 and
         all(not report.get(k) for k in ('forced','target_forced','cli_forced')) and
         all(report[k]==0 for k in ('runtime_wait','server_exit','sidecar_wait','provider_wait','cli_wait')),
         '非本次自然拒绝或原进程等待不符')
    order([outer['start_ns'],report['target_start_ns'],report['runtime_start_ns'],report['runtime_wait_ns'],
           report['children_wait_ns'],report['target_wait_ns'],wait['holder_wait_ns']])
    counts = event_counts(report['job_events'],report['job_children'],report['job_owner'])
    roles = [p[0] for p in report['members'].values()]+[v['pid'] for v in report['identities'].values()]
    roles.append(report['launcher']['pid'])
    need(all(counts.get(pid,0)>=n for pid,n in Counter(roles).items()),'作业通知未覆盖原进程')
    lifecycle(root,report['identities'],6)
    need({f.name for f in (root/'trace').glob('*.raw')}=={'provider-ready.raw'}|
         {f'{k}-{i}.raw' for k in ('request','response') for i in range(1,7)} and
         {p.name for p in root.glob('*.used')}=={'discard-original.used'} and not list(root.glob('*.once')) and
         not list(slot.glob('control*')) and not list(slot.glob('exit*')) and not (slot/'audit.json').exists(),
         '发现后续请求、重复发出或成功结算')
    return sum(counts.values())


def review_rejection():
    audit = load_checks()[0]
    read = audit.read
    slot,root = BASE/RUN,ROOT/RUN
    folder = root/'trace'
    plan = read(BASE/(RUN+'.plan.json'))
    report = read(slot/'route.json')
    need(digest(BASE/(RUN+'.plan.json'))==PLAN and digest(slot/'route.json')==REPORT and
         report['plan_hash']==PLAN and report['mode']==plan['mode']=='transition' and
         report['build']==plan['build']==BUILD and report['run']==plan['run']==RUN and
         report['passed'] is report['dispatch_allowed'] is False and report['qpc_hz']==10_000_000 and
         report['error']=='提交探针已拒绝' and report['session']!=plan['owner'] and
         read(BASE/(BUILD+'.once'))==dict(run=RUN,session=report['session'],plan_hash=PLAN) and
         read(BASE/(RUN+'.operator.once'))==dict(plan=PLAN,session=report['session']) and
         digest(slot/'A.PCB')==plan['board']==audit.BOARD_SHA,'非已消费的原拒绝批')
    need(digest(slot/'qt.jsonl')=='f6ffedee314504e10a60db32af22df9368c7fc614d6fae7c886626b961551589' and
         digest(slot/'business.json')=='b5a5d574622522ae6eae1d8fedc64a93a83fac94ddcfb8a3cbc11ca3b0c0c0f8',
         '原 Qt 记录或 Win32 焦点证据变化')
    children = check_exit(audit,report,slot,root)
    target = report['target']
    runtime = report['ready']['runtimeId']
    caps(audit,'transition',read(slot/'hello.raw'),read(folder/'response-1.raw'),runtime)
    records = audit.marks((slot/'qt.jsonl').read_bytes())
    snapshots,history,results = set(),[],[]
    previous = None
    for action,phase,n in transition_sequence(ROUTE)[:4]:
        item = read(slot/(phase+'.json'))
        m,before = item['marks'],item['before']
        need((item['phase'],item['frame'],item['action'])==(phase,n,action) and
             before['stamp']==report['input_stamp'],'阶段、动作或输入错配')
        for key in ('before','after','final'):
            state = item[key]
            check_guard(audit,'business',state,target,waiting=n in (2,3))
            need(state['qt'] in records,'缺原守卫')
        stable(audit,before,item['after'],item['final'])
        if previous is not None:
            stable(audit,previous,before)
        for key,info in item['processes'].items():
            audit.positive_wait(info,(slot/(phase+'.'+key+'.stderr')).read_bytes())
            need(report['members'][phase+'.'+key]==[info[k] for k in ('pid','birth','handle')], '原进程身份变化')
        def response(key,frame,method):
            raw = read(slot/(phase+'.'+key+'.raw'))
            times,req,res = trace(root,frame,report,raw,method,m[key+'_publish'],m[key+'_first'])
            need(times==item[key+'_qpc'] and raw['_meta']['runtimeId']==runtime,'本批时钟或代次不符')
            return audit.decode(req),audit.decode(res),raw
        req,res,cli = response('cli',n,'computer.getAppState')
        view = read(slot/(phase+'.reader.raw'))
        if n==2:
            points = list(map(int,(folder/'first-read.qpc').read_text('ascii').split(',')))
            need(len(points)==7,'首图分段不全')
            order([item['cli_qpc']['provider_sent'],*points,item['cli_qpc']['provider_received']])
        if n<5:
            previous,result = review_observation(audit,root,slot,report,item,view,req,res,cli,records,snapshots,history)
            results.append(result)
            continue
        xy,_ = transition_binding(audit,before,target,slot/'A.PCB',view,req,res,cli,n)
        snap = res['snapshot']
        click,receipt,out = response('action',6,'computer.click')
        issued = item['issued']
        budget(m['start'],issued,report['qpc_hz'])
        order([m['start'],m['guard'],m['joined'],m['checked'],m['armed'],m['action_publish'],issued,
               m['action_first'],m['action_complete']])
        proof = grant(action,snap['snapshotId'],target,before['hwnd'],xy,before['threads'][0],m['start'],before['stamp'])
        need((root/(action+'.used')).read_bytes()==proof and int((folder/(action+'.qpc')).read_bytes())==issued and
             (slot/'business.action.args').read_bytes()==arguments(action,target['pid'],before['hwnd'],xy) and
             len(snapshots|{snap['snapshotId'],receipt['snapshot']['snapshotId']})==5,'许可、请求或快照复用')
        transition_frame(audit,snap,click,receipt,out,runtime,6,folder,issued)
        results.append(dict(action=action,checked_ms=(m['checked']-m['start'])/10000,issued_ms=(issued-m['start'])/10000))
    return dict(run=RUN,passed=False,dispatch_allowed=False,stages=results,children=children,
                focus=focus_rejection(audit,records,item,folder))


if __name__=='__main__':
    print(json.dumps(review_rejection(),ensure_ascii=False,indent=2))
