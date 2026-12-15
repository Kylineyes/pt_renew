"""外部正常收尾：独立控制窗 → 点击 → 主窗退场确认 → 放弃；不允许重入或自动关板。"""
from continuation_review import FINISH_IMAGES
from guest_runtime import digest,need
from p2_discard import (DIRTY,PROMPT,SIGNALS,button,check_board,check_click,check_rows,
                        check_view,native_tree)
from p2_port import stable

# business 是既有双路读取器的第一阶段名，这里绑定 Qt 的 control，绝非主窗或业务放弃框。
ROUTE = [('finish','business',3),('discard-exit','exit',6)]
TITLE = '诊断宿主，非发行EXE'
STATUS = '场景：P2 / 阶段：verified\nA.PCB 已修改，可撤销'
CONTROL = 'QApplication.finishControl'
BUTTON = CONTROL+'.QPushButton'
LABEL = CONTROL+'.QLabel'
PROCEED,FINISH = '同步探测 B','正常收尾'
LAYOUT = [(0,50032,CONTROL),(1,50037,'TitleBar'),(2,50010,'SystemMenuBar'),(3,50011,'Item 1'),
          (2,50000,'Minimize'),(2,50000,'Maximize'),(2,50000,'Close'),
          (1,50020,LABEL),(1,50020,LABEL),(1,50000,BUTTON),(1,50000,BUTTON)]


def finish_sequence(steps):
    need(steps==ROUTE,'外部收尾步骤异常')
    return [(steps[0][0],FINISH_IMAGES[2],2),steps[0],(steps[1][0],FINISH_IMAGES[5],5),steps[1]]


def control_view(audit,view,target,hwnd,phase='business'):
    rows = check_rows(audit,view,target,hwnd,phase)
    need([(r['depth'],r['30003'],r['30011']) for r in rows]==LAYOUT and
         rows[0]['30020']==hwnd and rows[0]['30012']=='QWidget' and rows[0]['30005']==TITLE and
         [r['30005'] for r in rows[-4:]]==[TITLE,STATUS,PROCEED,FINISH] and
         [r['30012'] for r in rows[-4:]]==['QLabel','QLabel','QPushButton','QPushButton'] and
         all(r['30010'] is (i!=9) and r['30022'] is False for i,r in enumerate(rows)),
         '控制窗结构、状态、按钮或禁用项不符')
    stop = audit.row_match(rows,BUTTON,title=FINISH)
    need(stop['30031'] is True and stop['30008'] is True and stop['30000']==view['start']==view['end'] and
         all(r['30008'] is not True for r in rows[7:10]),'独立首尾焦点不在正常收尾按钮')


def control_button(audit,snap):
    rows = snap['elements']
    need(len(rows)==len(LAYOUT) and snap['app']['bundleId']=='discard' and snap['windowTitle']==TITLE and
         rows[0]['automationId']==CONTROL and rows[0]['className']=='QWidget' and
         rows[0]['nativeWindowHandle']==snap['windowId'] and snap['truncation']['truncated'] is False and
         snap['truncation']['maxDepthReached'] is False and sum(r['name']==FINISH for r in rows)==1,
         '收尾控制窗不唯一或截断')
    buttons = [r for r in rows if r['automationId']==BUTTON]
    need(len(buttons)==2 and [r['name'] for r in buttons]==[PROCEED,FINISH] and
         buttons[0]['isDisabled'] is True and buttons[1]['isDisabled'] is False and
         buttons[0]['runtimeId']!=buttons[1]['runtimeId'] and 'Invoke' in buttons[1]['actions'],
         '正常收尾与同步探测按钮不可区分')
    bounds = audit.rect(snap['windowBounds'])
    bottom = 0
    for e in buttons:
        f = audit.rect(e['frame'])
        need(e['className']=='QPushButton' and e['runtimeId'] and 0<=f['x'] and bottom<=f['y'] and
             f['x']+f['width']<=bounds['width'] and f['y']+f['height']<=bounds['height'],
             '收尾按钮矩形重叠、越界或身份不符')
        bottom = f['y']+f['height']
    return buttons[1]


def bind_view(audit,before,target,view,phase):
    from finish_build import EXE,SHA
    audit.identity(target,str(EXE),SHA)
    check_guard(audit,phase,before,target)
    if phase=='business':
        control_view(audit,view,target,before['hwnd'])
        return TITLE,control_button
    check_view(audit,view,target,before['hwnd'],'exit')
    return PROMPT,button


def finish_image(audit,root,target,before,view,req,reply,cli,n):
    from p2_continuation import check_image
    phase = {2:'business',5:'exit'}[n]
    title,pick = bind_view(audit,before,target,view,phase)
    return check_image(audit,root,target,before['hwnd'],view,req,reply,cli,n,title,pick)


def finish_binding(audit,before,target,board,view,req,reply,raw,n):
    phase = {3:'business',6:'exit'}[n]
    title,pick = bind_view(audit,before,target,view,phase)
    return bind_button(audit,before,target,board,view,req,reply,raw,n,title,pick)


def bind_button(audit,before,target,board,view,req,reply,raw,n,title,pick):
    audit.native_request(req,target,before['hwnd'])
    need(req['requestId']==n and req['restoreWindow'] is False and digest(board)==audit.BOARD_SHA,
         '非本次收尾整树或输入改变')
    snap,total = audit.result_tree(raw,view)
    native = native_tree(audit,reply,req,snap,view,title=title)
    need(snap['app']['bundleId']=='discard' and snap['id']==native['snapshotId'] and total==len(view['rows']),
         '收尾读取代次、进程或完整性变化')
    e = pick(audit,native)
    return (e['index'],int(before['qt']['main'])),dict(element=e)


def finish_frame(audit,snap,req,res,cli,runtime,n,folder,issued):
    action,pick = {4:('finish',control_button),7:('discard-exit',button)}[n]
    check_click(audit,snap,req,res,cli,runtime,n,folder,issued,pick(audit,snap),action)


def check_guard(audit,stage,state,ident):
    q = state['qt']
    check_board(audit,q,mode='external-finish')
    main,control,other = (int(q[k]) for k in ('main','control','other'))
    first,modal,closed = stage=='business',stage=='exit',stage=='closed'
    need(audit.integer(q['thread']) and main>0 and control>0 and len({main,control,other})==3 and
         (other==0 if first else other>0) and int(q['firstOther'])==0 and int(q['secondOther'])==other and
         state['dialog_exists'] is modal and state['hwnd']=={'business':control,'exit':other,'closed':main}[stage],
         '主窗、控制窗或唯一退场框身份异常')
    fixed = dict(pid=ident['pid'],phase='control' if first else stage,state='verified' if first else stage,
                 event='verified' if closed else 'ready',ready=True,reason='',drained=not first,
                 finishPressed=int(not first),finishReleased=int(not first),finishClicked=int(not first),
                 innerCalls=0,outerCalls=0,innerResult=None,outerResult=None,closeCalls=int(not first),
                 closeResult=True if closed else None,lifetime=int(not first),choice='discard' if closed else '',
                 modal=modal,mainVisible=not closed,controlVisible=not closed,down=False,gone=closed,
                 focus='finish' if first else 'cancel' if modal else 'none')
    fixed.update({k:int(closed) for k in SIGNALS})
    if first:
        fixed.update(front='control',local='control',buttonFocus=False,cancelDefault=False)
    if modal:
        fixed.update(title=PROMPT,front='other',local='other',default='cancel',escape='cancel',cancelDefault=True,
                     buttonFocus=False)
    need(all(audit.eq(q[k],v) for k,v in fixed.items()),'正常收尾状态、焦点、次数或退场结果不符')
    check_windows(audit,state,ident,modal,closed)


def check_windows(audit,state,ident,modal,closed,*,absent=False):
    q = state['qt']
    main,control,other = (int(q[k]) for k in ('main','control','other'))
    rows = []
    def window(h,title,owner,enabled,visible):
        return dict(hwnd=h,pid=ident['pid'],title=title,cls='Qt6120QWindowIcon',owner=owner,
                    enabled=enabled,visible=visible)
    for role,h,title in [('main',main,DIRTY),('control',control,TITLE)]:
        if absent and role=='control':
            need(not h and q['controlCurrent']=='0' and q['controlGone'] is False and
                 state['control_exists'] is False,'不应存在控制窗或旧身份')
            continue
        gone = q[role+'Gone']
        need(type(gone) is bool and (closed or not gone) and state[role+'_exists'] is (not gone) and
             int(q[role+'Current'])==(0 if gone else h),'主窗或控制窗被替换或提前关闭')
        if not gone:
            rows.append(window(h,title,0,not modal,not closed))
    if modal:
        rows.append(window(other,PROMPT,main,True,True))
    need(audit.eq(state['windows'],rows) and state['threads']==[q['thread']]*len(rows) and
         state['visible']==sorted(r['hwnd'] for r in rows if r['visible']),
         '原生控制窗、主窗和退场框的唯一性、归属、显隐或启用状态错误')


def check_previous(audit,previous,before):
    need((previous is None)==(before['qt']['phase']=='control'),'收尾阶段跳步或多次进入控制窗')
    if previous is not None:
        stable(audit,previous,before)


def check_transition(audit,action,before,post):
    a,b = before['qt'],post['qt']
    phases = {'finish':('control','exit'),'discard-exit':('exit','closed')}
    need((a['phase'],b['phase'])==phases[action] and a['qpc']<b['qpc'] and before['stamp']==post['stamp'] and
         all(audit.eq(a[k],b[k]) for k in ('pid','thread','main','control','revision','tracks')),
         '关窗阶段、输入、线程或主控窗身份变化')
    need((action=='finish' and int(a['other'])==0 and int(b['other'])>0) or
         (action=='discard-exit' and int(a['other'])>0 and a['other']==b['other']),
         '提前出现确认框、未见新框或退场框改变')


def check_step(audit,records,item,folder):
    action = item['action']
    first = action=='finish'
    phase,stage,next_stage = ('control','business','exit') if first else ('exit','exit','closed')
    need((action,stage,item['frame'])==ROUTE[0 if first else 1] and item['phase']==stage,'非预定收尾动作')
    before,post = item['before'],item['post']
    ident = dict(pid=before['qt']['pid'])
    check_transition(audit,action,before,post)
    check_guard(audit,next_stage,post,ident)
    check_signals(audit,records,item,folder,phase,stage,check_guard,'external-finish')


def check_signals(audit,records,item,folder,phase,stage,guard,mode):
    action = item['action']
    first = action=='finish'
    before,post = item['before'],item['post']
    ident = dict(pid=before['qt']['pid'])
    part = [r for r in records if r['phase']==phase]
    for key in ('before','after','final'):
        guard(audit,stage,item[key],ident)
        need(item[key]['qt'] in part,'缺原窗 Qt 守卫')
    need(post['qt'] in records,'收尾后验非本批原事件')
    active = [r for r in part if r['event'] not in ('ready','sample')]
    names = [r['event'] for r in active]
    prefix = ['prepared'] if mode=='external-finish' else []
    expected = (prefix+['finish-pressed','finish-released','finish-clicked','stop'] if first else
                ['close-start','shown']+(['button-focus'] if 'button-focus' in names else [])+
                ['pressed','released','finished','clicked','destroyed','close-result','control-close-start','control-close-result'])
    need(names==expected,'正常收尾、退场框或关闭事件重复、遗漏或错序')
    events = dict(zip(names,active))
    for r in part:
        check_board(audit,r,mode=mode)
        need(all(r[k]==before['qt'][k] for k in ('main','control','pid','thread')) and
             (r['event']=='close-start' or r['other']==before['qt']['other']),'收尾期间主控窗或退场框改变')
        if r['event']=='ready':
            guard(audit,stage,dict(before,qt=r),ident)
    issued = item['issued']
    returned,observed = map(int,(folder/(action+'.observe')).read_text('ascii').split(','))
    pressed,released = [events[('finish-' if first else '')+k]['qpc'] for k in ('pressed','released')]
    need(item['action_qpc']['provider_sent']<=issued<=returned<=observed<=item['action_qpc']['provider_received'] and
         item['final']['qt']['qpc']<=issued<=pressed<=observed<released<=active[-1]['qpc']<=post['qt']['qpc']
         <=item['marks']['post'],'未证明释放前原窗新树、按钮按下或关闭后验')
    if first:
        for key,counts in [('finish-pressed',(1,0,0)),('finish-released',(1,1,0)),('finish-clicked',(1,1,1)),('stop',(1,1,1))]:
            r = events[key]
            need(r['state']=='verified' and r['focus']=='finish' and r['front']==r['local']=='control' and
                 r['closeCalls']==0 and r['drained'] is False and not r['modal'] and
                 (r['finishPressed'],r['finishReleased'],r['finishClicked'])==counts,'收尾信号、自然焦点或关闭时机不符')
        starts = [r for r in records if r['event']=='close-start']
        shown = [r for r in records if r['event']=='shown' and r['phase']=='exit']
        need(events['stop']['reason']=='user-stop' and len(starts)==len(shown)==1 and
             starts[0]['phase']=='exit' and starts[0]['drained'] is True and starts[0]['closeCalls']==1 and
             events['stop']['qpc']<=starts[0]['qpc']<shown[0]['qpc']<=post['qt']['qpc'] and
             shown[0]['other']==post['qt']['other'] and shown[0]['focus']==shown[0]['default']==shown[0]['escape']=='cancel',
             '未由唯一用户收尾排空后关窗，或未见新退场框')
    else:
        if 'button-focus' in events:
            shift = events['button-focus']
            need(issued<=shift['qpc']<=pressed and shift['focus']==events['pressed']['focus']=='discard',
                 '放弃按钮转焦异常')
        else:
            need(events['pressed']['focus']=='cancel','缺少取消到放弃的转焦记录')
        need(events['pressed']['down'] and not events['released']['down'] and events['finished']['choice']=='discard'
             and events['destroyed']['gone'] and events['close-result']['closeResult'] is True
             and not events['close-result']['mainVisible'] and events['control-close-start']['controlVisible'] and
             not events['control-close-result']['controlVisible'],'不是放弃后主窗先关、控制窗随后关闭')


def check_log(audit,records,slot,folder):
    need(not any((slot/name).exists() for name in ('expected-continuation.json','continue.json','continuation-consumed.json')),
         '独立正常收尾不应出现续行协议文件')
    start,end = (audit.read(slot/(phase+'.json')) for phase in ('business','exit'))
    check_previous(audit,start['post'],end['before'])
    phases = []
    previous = 0
    hidden_since = None
    for q in records:
        check_board(audit,q,mode='external-finish')
        need(previous<=q['qpc'] and q['innerCalls']==q['outerCalls']==0 and
             all(q[k]==records[0][k] for k in ('pid','thread','main','control')),'收尾跨进程、时钟倒退或有额外重读')
        previous = q['qpc']
        if not phases or phases[-1]!=q['phase']:
            phases.append(q['phase'])
        if q['phase']=='closed':
            if hidden_since is None:
                hidden_since = q['ms']
            check_guard(audit,'closed',dict(end['post'],qt=q),dict(pid=q['pid']))
    last = records[-1]
    need(hidden_since is not None and last['ms']-hidden_since>=4100 and
         sum(q['phase']=='end' for q in records)==1,'两窗关闭后未观察满 4100 ms 或退出事件重复')
    need(phases==['control','exit','closed','end'] and last['event']=='end' and last['ready'] is True and
         last['qpc']>end['marks']['post'] and last['closeResult'] is True and last['gone'] and
         not last['mainVisible'] and not last['controlVisible'] and last['choice']=='discard' and
         last['closeCalls']==last['finishClicked']==last['lifetime']==1,'未见完整外部收尾和自然退出')
    check_step(audit,records,start,folder)
    check_step(audit,records,end,folder)
