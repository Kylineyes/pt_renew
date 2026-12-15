"""合成 A 连续校准：分开复核旧后台窗与延后首次显示的控制窗，绝不替目标激活。"""
import ctypes as ct
from ctypes import wintypes as w
from itertools import groupby

from continuation_review import TRANSITION_IMAGES
from guest_runtime import need
from p2_discard import (PROMPT,SIGNALS,button,check_board,check_click,check_view,
                        check_signals as discard_signals)
from p2_finish import (TITLE,bind_button,check_windows,control_button,control_view,
                       check_signals as finish_signals)
from p2_port import following,stable

MODE = 'external-transition'
LATE_MODE = 'external-late'
ROUTE = [('discard-original','business',5),('finish','control',8),('discard-exit','exit',11)]


def check_cohort(probe_sha):
    # H2 只核字节；P2 的启动对象必须另为本次离屏校准的 discard.exe。
    from h2_candidate import EVIDENCE,ROOT,parse,pinned,snapshot,verify_build
    from p2_plan import HERE
    from transition_build import LATE_EXE as EXE,LATE_SHA
    candidate = verify_build(snapshot(),'bbb6004e91f05bf42db2212a13c06e12ed8b54c88cea9a048e7c79583b1c41e0')
    result = parse(pinned(EVIDENCE.parent/'late-probe/offscreen/result.json',
                          '423414594f9daffae2d48fec96fd47db72f6f616c3fd5be197dcdba1a8d4e6e3'))
    need(candidate['authorized_to_launch'] is False and probe_sha!=candidate['image'][1] and
         EXE==ROOT/'build/ex030-p2-late-control/discard.exe' and str(EXE)==result['exe'] and
         result['exe_sha256']==probe_sha==LATE_SHA and result['passed'] is True and
         [r['exit'] for r in result['results']]==[0,10,2,2,2,2],'非本批独立转场探针')
    for name in ('DiscardProbe.cpp','FinishControl.h','CommitFixture.h','build-keys.ps1','verify_transition.py'):
        pinned(HERE/name,result['source_sha256'][name])


def transition_sequence(steps):
    need(steps==ROUTE,'连续收尾动作表不符')
    first,control,exit_step = steps
    return [(first[0],TRANSITION_IMAGES[2],2),(first[0],'authorize',3),(first[0],TRANSITION_IMAGES[4],4),first,
            (control[0],TRANSITION_IMAGES[7],7),control,(exit_step[0],TRANSITION_IMAGES[10],10),exit_step]


def check_guard(audit,stage,state,ident,*,waiting=False):
    q = state['qt']
    late = q['mode']==LATE_MODE
    check_board(audit,q,mode=LATE_MODE if late else MODE)
    absent = late and stage=='business'
    if late:
        need(audit.eq(q['controlShows'],int(not absent)),'控制窗提前或重复显示')
    business,control,closed = stage=='business',stage=='control',stage=='closed'
    second = stage in ('exit','closed')
    modal = business or stage=='exit'
    main,panel,first,last,h = (int(q[k]) for k in ('main','control','firstOther','secondOther','other'))
    need((business or control or second) and (not waiting or business) and audit.integer(q['thread']) and
         min(main,first)>0 and main!=first and (panel==0 if absent else panel>0 and len({main,panel,first,last})==4)
         and (last>0 if second else last==0) and
         h==(first if business else last) and state['hwnd']==(h if modal else panel if control else main) and
         state['dialog_exists'] is modal and state['first_exists'] is business,
         '主控窗、首框或退场框身份错误，或未见首框销毁')
    fixed = dict(pid=ident['pid'],phase=stage,state='verified' if control else stage,
                 event='await-continuation' if waiting else 'verified' if closed else 'ready',ready=not waiting,
                 reason='',drained=second,finishPressed=int(second),finishReleased=int(second),finishClicked=int(second),
                 innerCalls=int(not waiting),outerCalls=1,innerResult=None if waiting else False,
                 outerResult=None if business else False,closeCalls=int(second),closeResult=True if closed else None,
                 lifetime=1 if business else 0 if control else 2,choice='discard' if closed else '',modal=modal,
                 mainVisible=not closed,controlVisible=not (absent or closed),down=False,gone=closed,
                 focus='cancel' if modal else 'finish' if control else 'none')
    fixed.update({k:int(closed) for k in SIGNALS})
    if modal:
        fixed.update(title=PROMPT,front='other',local='other',default='cancel',escape='cancel',cancelDefault=True,
                     buttonFocus=False)
    elif control:
        fixed.update(front='control',local='control',buttonFocus=False,cancelDefault=False,title='')
    need(all(audit.eq(q[k],v) for k,v in fixed.items()),'连续收尾时序、焦点、重读或关闭结果不符')
    check_windows(audit,state,ident,modal,closed,absent=absent)


def check_previous(audit,previous,before):
    need((previous is None)==(before['qt']['phase']=='business'),'未由首框进入后续转场或退回首框')
    if previous is not None:
        stable(audit,previous,before)


def check_change(audit,action,before,post):
    a,b = before['qt'],post['qt']
    phase = next(stage for key,stage,_ in ROUTE if key==action)
    if a['mode']==LATE_MODE and phase=='business':
        need(a['control']=='0' and int(b['control'])>0 and b['control'] not in (a['firstOther'],a['main']),
             '控制窗未在业务放弃后首次绑定')
    else:
        need(a['control']==b['control'],'跨控制窗')
    need((a['phase'],b['phase'])==(phase,following('transition',action)) and before['stamp']==post['stamp'] and
         a['qpc']<b['qpc'] and all(audit.eq(a[k],b[k]) for k in
         ('pid','thread','mode','main','firstOther','tracks','revision')) and
         (action=='finish' or a['secondOther']==b['secondOther']), '连续收尾跳步、跨窗、跨线程或输入变化')


def bind_view(audit,before,target,view,n):
    if before['qt']['mode']==LATE_MODE:
        from transition_build import LATE_EXE as EXE,LATE_SHA as SHA
    else:
        from transition_build import EXE,SHA
    stage = {2:'business',3:'business',4:'business',5:'business',7:'control',8:'control',10:'exit',11:'exit'}[n]
    audit.identity(target,str(EXE),SHA)
    check_guard(audit,stage,before,target,waiting=n in (2,3))
    if stage=='control':
        control_view(audit,view,target,before['hwnd'],stage)
        return TITLE,control_button
    check_view(audit,view,target,before['hwnd'],stage)
    return PROMPT,button


def transition_image(audit,root,target,before,view,req,reply,cli,n):
    from p2_continuation import check_image
    need(n in TRANSITION_IMAGES,'不是本批原图帧')
    title,pick = bind_view(audit,before,target,view,n)
    return check_image(audit,root,target,before['hwnd'],view,req,reply,cli,n,title,pick)


def transition_binding(audit,before,target,board,view,req,reply,raw,n):
    need(n in (3,5,8,11),'不能用取图帧发出动作')
    title,pick = bind_view(audit,before,target,view,n)
    return bind_button(audit,before,target,board,view,req,reply,raw,n,title,pick)


def transition_frame(audit,snap,req,res,cli,runtime,n,folder,issued):
    label = {6:'discard-original',9:'finish',12:'discard-exit'}[n]
    pick = control_button if label=='finish' else button
    check_click(audit,snap,req,res,cli,runtime,n,folder,issued,pick(audit,snap),label)


def observe_focus(owner,row,transfer):
    # 只问原 Qt 线程，不枚举别的应用。前景切换时的空值保留为 0，不查询其标题或尝试激活。
    from h2_native import ThreadWindows
    from read_main import input_stamp
    from read_route import tick
    user = owner.native.load()
    query = user.GetGUIThreadInfo
    query.argtypes = [w.DWORD,ct.POINTER(ThreadWindows)]
    query.restype = w.BOOL
    info = ThreadWindows(cbSize=ct.sizeof(ThreadWindows))
    need(row['pid']==owner.proc.pid and owner.audit.integer(row['thread']) and input_stamp()==owner.stamp,
         '转场期间进程或输入改变')
    start = tick()
    front = user.GetForegroundWindow() or 0
    ok = query(row['thread'],ct.byref(info))
    end_front = user.GetForegroundWindow() or 0
    transfer.append(dict(qt=row['qpc'],start=start,end=tick(),thread=row['thread'],front=front,
                         active=info.active or 0,focus=info.focus or 0,after=end_front,ok=bool(ok)))
    need(ok and input_stamp()==owner.stamp,'转场时原线程状态不可读或输入改变')


def check_transfer(item,records):
    samples = item['transfer']
    q = item['post']['qt']
    control = int(q['control'])
    by_time = {r['qpc']:r for r in records}
    last = item['issued']
    for r in samples:
        need(r['ok'] is True and r['thread']==q['thread'] and r['qt'] in by_time and
             last<=r['start']<=r['end']<=item['marks']['post'] and r['qt']<=r['start'],
             '转场观察与本次点击、线程或事件不符')
        last = r['end']
    need(samples and by_time[samples[-1]['qt']]['phase']=='control' and samples[-1]['qt']<=q['qpc'] and
         all(samples[-1][k]==control for k in ('front','active','focus','after')),
         '进入控制窗时原线程活动窗口、焦点与系统前景不一致')
    if q['mode']==LATE_MODE:
        destroyed, = (r['qpc'] for r in records if r['phase']=='business' and r['event']=='destroyed')
        need(0<=samples[-1]['end']-destroyed<15_000_000,'独立焦点确认超出 1500 ms')


def check_handover(audit,records,post):
    # 旧框退栈和自然转焦是两件事；仅 Qt 的 verified 或仅看到一张控制窗截图均不够。
    late = post['qt']['mode']==LATE_MODE
    start = 'main-only' if late else 'background'
    background, = [q for q in records if q['event']==start]
    outer, = [q for q in records if q['event']=='outer-read-start']
    destroyed, = [q for q in records if q['phase']=='business' and q['event']=='destroyed']
    retained = [q for q in records if q['phase']=='retained']
    for count,q in enumerate((background,outer)):
        need(q['front']==q['local']=='main' and q['focus']=='canvas' and q['mainVisible'] and q['controlVisible'] is (not late)
             and not q['modal'] and q['outerCalls']==count and not q['innerCalls'] and not q['lifetime'],
             '业务前主窗焦点或控制窗布局不符')
    prefix = ['business-verified','control-shown'] if late else []
    if late:
        result, = [q for q in records if q['event']=='outer-read-result']
        need(len(retained)>=3 and destroyed['qpc']<=result['qpc']<=retained[0]['qpc']<retained[1]['qpc']
             <=retained[-1]['qpc'] and not result['controlVisible'] and result['gone'] and
             result['outerResult'] is False and result['firstOther']==destroyed['other'],
             '缺少首框销毁、业务核验和控制窗首次显示的顺序证据')
    need(retained and [q['event'] for q in retained]==prefix+['sample']*(len(retained)-len(prefix)-1)+['verified'],
         '缺首框销毁后独立观察或重复进入控制窗')
    for q in retained:
        need(q['gone'] and q['other']==q['firstOther']==destroyed['other'] and q['lifetime']==1 and
             q['choice']=='discard' and all(audit.eq(q[k],1) for k in SIGNALS) and
             q['outerResult'] is q['innerResult'] is False and q['innerCalls']==q['outerCalls']==1 and
             q['mainVisible'] and q['controlVisible'] is (not late or q is not retained[0]) and not q['modal'] and not q['closeCalls'] and
             not any(q[k] for k in ('finishPressed','finishReleased','finishClicked','drained')),
             '业务放弃未保留原工作副本或提前关窗')
    ready = retained[-1]
    need(ready['front']==ready['local']=='control' and ready['focus']=='finish' and
         destroyed['qpc']<=ready['qpc']<=post['qt']['qpc'] and ready['qpc']-destroyed['qpc']<15_000_000,
         '原控制窗未在首框销毁后 1500 ms 内自然获得前景和正常收尾焦点')


def check_step(audit,records,item,folder):
    phase,action = item['phase'],item['action']
    before,post = item['before'],item['post']
    need((action,phase,item['frame']) in ROUTE,'非本批连续收尾步骤')
    check_change(audit,action,before,post)
    ident = dict(pid=before['qt']['pid'])
    for key in ('before','after','final'):
        check_guard(audit,phase,item[key],ident)
    check_guard(audit,following('transition',action),post,ident)
    mode = before['qt']['mode']
    late = mode==LATE_MODE
    panel = (post if phase=='business' else before)['qt']['control']
    shown = not late
    for i,q in enumerate(records):
        check_board(audit,q,mode=mode)
        if late and q['event']=='control-shown':
            need(not shown and q['phase']=='retained' and i and records[i-1]['event']=='business-verified',
                 '控制窗提前、重复或未紧随业务后验显示')
            shown = True
        if late:
            need(audit.eq(q['controlShows'],int(shown)) and (shown or q['controlCurrent']=='0'),
                 '显示计数不符或提前持有句柄')
        main_expected = late or i>0
        need((not i or records[i-1]['qpc']<=q['qpc']) and all(q[k]==before['qt'][k] for k in ('pid','thread'))
             and q['control']==(panel if shown else '0') and
             (q['main']==before['qt']['main'] if main_expected else q['main']=='0' and q['event']=='control-shown'),
             '跨进程、主控窗变更或时钟倒退')
        if q['phase'] in ('business','retained','control'):
            need(q['controlVisible'] is shown and not q['controlGone'] and q['control']==q['controlCurrent'] and
                 (q['mainVisible'] and q['main']==q['mainCurrent'] if main_expected else not q['mainVisible']) and
                 q['secondOther']=='0' and not q['closeCalls'] and not q['drained'],
                 '原主控窗被隐藏或替换、提前关闭或出现第二框')
        if q['phase'] in ('business','retained'):
            need(not any(q[k] for k in ('finishPressed','finishReleased','finishClicked')),'提前触发收尾按钮')
        if q['phase']!='business':
            need(q['firstOther']==before['qt']['firstOther'] and q['outerResult'] is q['innerResult'] is False and
                 q['innerCalls']==q['outerCalls']==1,'业务框被替换或继续重读')
    need(shown,'缺少控制窗首次显示')
    if phase=='business':
        discard_signals(audit,records,item,folder,phase,check_guard,mode)
        check_handover(audit,records,post)
        check_transfer(item,records)
    else:
        finish_signals(audit,records,item,folder,phase,phase,check_guard,mode)


def check_log(audit,records,slot,folder):
    need([phase for phase,_ in groupby(records,key=lambda q:q['phase'])]==[
         'business','retained','control','exit','closed','end'],'连续收尾缺阶段或乱序')
    previous = None
    for _,phase,_ in ROUTE:
        item = audit.read(slot/(phase+'.json'))
        check_previous(audit,previous,item['before'])
        check_step(audit,records,item,folder)
        previous = item['post']
    closed = [q for q in records if q['phase']=='closed']
    for q in closed:
        check_guard(audit,'closed',dict(previous,qt=q),dict(pid=q['pid']))
    last = records[-1]
    need(sum(q['phase']=='end' for q in records)==1 and last['event']=='end' and last['ready'] is True and
         last['qpc']>item['marks']['post'] and last['ms']-closed[0]['ms']>=4100 and last['closeResult'] is True and
         not last['mainVisible'] and not last['controlVisible'] and last['gone'] and last['choice']=='discard' and
         last['other']==previous['qt']['other'] and last['closeCalls']==last['finishClicked']==1 and last['lifetime']==2,
         '未见双框退出、原窗关闭后的完整观察或唯一正常结束')
