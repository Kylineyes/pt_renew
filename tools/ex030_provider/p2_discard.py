"""同名放弃框独立校准：由 Qt 生命周期、Win32 归属和本代双读共同限定按钮。"""
import math
import re

from discard_sample import EXE,SHA
from guest_runtime import digest,need
from p2_check import TITLE
from p2_commit import AFTER,check_pair
from p2_keys import check_response

PROMPT = '放弃工作副本更改？'
ROOT_ID = 'QApplication.discardChangesDialog'
GROUP = ROOT_ID+'.qt_msgbox_buttonbox'
BUTTON = GROUP+'.QPushButton'
WARNING = '工作副本有尚未另存为的更改。\n如需保留，请取消并使用“文件 → 另存为新 PCB”。\n放弃后无法恢复这些更改。'
ICON = ROOT_ID+'.qt_msgboxex_icon_label'
LABEL = ROOT_ID+'.qt_msgbox_label'
LAYOUT = [(0,50032,ROOT_ID),(1,50037,'TitleBar'),(2,50010,'SystemMenuBar'),(3,50011,'Item 1'),
          (2,50000,'Close'),(1,50006,ICON),(1,50020,LABEL),(1,50026,GROUP),(2,50000,BUTTON),(2,50000,BUTTON)]
DIRTY = TITLE.replace('A.PCB','A.PCB * 已修改')
ACTIONS = {3:'discard-original',5:'discard-exit'}
SIGNALS = ('pressed','released','clicked','finished','destroyed')


def check_board(audit,q,*,mode='external-discard'):
    fixed = dict(mode=mode,platform='windows',selfTest=False,valid=True,error='',dirty=True,
                 undo=True,redo=False,revision=3,selected=False,pending=False,tracks=AFTER,sameOriginal=True,sameWorking=True)
    need(all(audit.eq(q[k],v) for k,v in fixed.items()) and audit.integer(q['qpc']) and q['ms']==q['qpc']//10000,
         '不是本批未保存 A、原文档、历史、几何或时钟改变')


def check_guard(audit,phase,state,ident,*,waiting=False):
    q = state['qt']
    check_board(audit,q)
    pre = phase in ('business','exit')
    second = phase in ('exit','closed')
    hidden = phase=='closed'
    main,h = int(q['main']),int(q['other'])
    first = int(q['firstOther'])
    gone = hidden and q['mainGone'] is True
    need(state['main_exists'] is (not gone) and q['mainGone'] is gone and
         int(q['mainCurrent'])==(0 if gone else main) and state['first_exists'] is (phase=='business') and
         (not hidden or state['visible']==[]),'原主窗或首框的原生生命周期与 Qt 不符')
    need(main>0 and first>0 and h>0 and main not in (first,h) and (h!=first)==second and
         int(q['secondOther'])==(h if second else 0) and state['dialog_exists'] is pre and
         state['hwnd']==(h if pre else main) and audit.integer(q['thread']) and
         state['threads']==[q['thread']]*(2 if pre else 0 if gone else 1),'放弃框不是预期代次或线程')
    fixed = dict(phase=phase,event='ready' if pre else 'verified',pid=ident['pid'],ready=True,lifetime=1+int(second),
                 mainVisible=not hidden,modal=pre,gone=not pre,down=False,title=PROMPT,innerCalls=1,outerCalls=1,
                 closeCalls=int(second),innerResult=False,outerResult=None if phase=='business' else False,
                 closeResult=True if hidden else None,choice='' if pre else 'discard',focus='cancel' if pre else 'none' if hidden else 'canvas')
    if waiting:
        need(phase=='business','只允许首框等待续行')
        fixed.update(event='await-continuation',ready=False,innerCalls=0,innerResult=None)
    fixed.update({k:int(not pre) for k in SIGNALS})
    if pre:
        fixed.update(default='cancel',escape='cancel',cancelDefault=True,buttonFocus=False,front='other',local='other')
    elif not hidden:
        fixed.update(front='main',local='main')
    need(all(audit.eq(q[k],v) for k,v in fixed.items()),'默认取消、焦点、点击次数或重读与关闭结果不符')
    windows = [dict(hwnd=main,pid=ident['pid'],title=DIRTY,cls='Qt6120QWindowIcon',visible=not hidden,enabled=not pre,owner=0)]
    if gone:
        windows = []
    if pre:
        windows.append(dict(hwnd=h,pid=ident['pid'],title=PROMPT,cls='Qt6120QWindowIcon',visible=True,enabled=True,owner=main))
    need(audit.eq(state['windows'],windows),'放弃框或主窗原生身份、可见性、归属不符')


def check_link(previous,before):
    b = before['qt']
    if previous is None:
        need(b['phase']=='business','首个框必须是业务框')
        return
    a = previous['qt']
    need(a['phase']=='retained' and b['phase']=='exit' and previous['stamp']==before['stamp'] and
         all(a[k]==b[k] for k in ('pid','thread','main','firstOther','tracks','revision')) and
         a['gone'] is True and a['other']!=b['other'] and a['qpc']<b['qpc'],'缺独立首框后验或退场框沿用旧身份')


def button(audit,snap):
    rows = snap['elements']
    need(snap['windowTitle']==PROMPT and rows[0]['automationId']==ROOT_ID and rows[0]['className']=='QMessageBox' and
         snap['windowId']==rows[0]['nativeWindowHandle'] and snap['app']['bundleId']=='discard' and
         snap['truncation']['truncated'] is False and snap['truncation']['maxDepthReached'] is False,'不是完整放弃框')
    groups = [e for e in rows if e['automationId']==GROUP]
    buttons = [e for e in rows if e['automationId']==BUTTON]
    need(len(groups)==1 and len(buttons)==2 and {e['name'] for e in buttons}=={'放弃更改','取消'} and
         sum(e['name']=='放弃更改' for e in rows)==1,'放弃或取消按钮不唯一')
    group = groups[0]
    need(group['className']=='QDialogButtonBox' and not group['isDisabled'] and
         [e['index'] for e in buttons]==[group['index']+1,group['index']+2],'按钮组或子节点不符')
    box,bounds = audit.rect(group['frame']),audit.rect(snap['windowBounds'])
    for e in buttons:
        f = audit.rect(e['frame'])
        need(e['className']=='QPushButton' and e['controlType']=='ControlType.Button' and
             e['isDisabled'] is False and 'Invoke' in e['actions'] and e['runtimeId'] and
             all(0<=box[p]<=f[p] and f[p]+f[size]<=box[p]+box[size]<=bounds[size]
                 for p,size in [('x','width'),('y','height')]),'确认按钮不可用或位置异常')
    left,right = sorted((e['frame'] for e in buttons),key=lambda f:f['x'])
    need(left['x']+left['width']<=right['x'] and buttons[0]['runtimeId']!=buttons[1]['runtimeId'],'放弃框按钮重叠或身份重复')
    return next(e for e in buttons if e['name']=='放弃更改')


def check_rows(audit,view,ident,h,phase):
    need(view['stage']==phase and view['mode']=='batch' and view['pid']==ident['pid'] and view['hwnd']==h and
         view['birth']==ident['birth'] and set(view['labels'])==audit.FIELDS and all(audit.text(v) for v in view['labels'].values()) and
         all(type(view[k]) in (float,int) and math.isfinite(view[k]) for k in ('built','walked')) and
         0<=view['built']<=view['walked'],'读取器身份、阶段或字段错误')
    rows = view['rows']
    ids = set()
    depth = 0
    for i,r in enumerate(rows):
        rid = r['30000']
        need(set(r)==audit.FIELDS|{'depth'} and r['30002']==ident['pid'] and audit.integer(r['depth'],0) and
             r['depth']<=depth+1 and (r['depth']==0)==(i==0) and rid not in ids and re.fullmatch(r'-?[0-9]+(?::-?[0-9]+)+',rid),
             '放弃树字段、进程、层次或运行身份异常')
        ids.add(rid)
        depth = r['depth']
    return rows


def check_view(audit,view,ident,h,phase):
    rows = check_rows(audit,view,ident,h,phase)
    need([(r['depth'],r['30003'],r['30011']) for r in rows]==LAYOUT and rows[0]['30020']==h and
         rows[0]['30012']=='QMessageBox' and rows[0]['30005']==PROMPT and rows[0]['30045']==WARNING and
         rows[5]['30004']=='图像' and rows[5]['30012']==rows[6]['30012']=='QLabel' and rows[6]['30005']==WARNING and
         all(r['30010'] is True and r['30022'] is False for r in rows),'确认框层次、警告、根或图标不符')
    cancel = audit.row_match(rows,BUTTON,title='取消')
    need(view['start']==view['end']==cancel['30000'] and cancel['30008'] is True,'首尾焦点不是取消')
    for name in ('取消','放弃更改'):
        b = audit.row_match(rows,BUTTON,title=name)
        need(b['30010'] is True and b['30022'] is False and b['30003']==50000 and b['depth']==2,'按钮不可用')


def native_tree(audit,reply,req,snap,view,*,image=False,title=PROMPT):
    # 冻结的 P1 校验器没有 Image，不能为通过而删掉图标或改写原树。
    # 仅在这个已核对布局的 QMessageBox 内增加精确角色，逐条比对全部十个节点。
    native = reply['snapshot']
    need(reply['ok'] is True and reply.get('error') is None and 'action' not in reply and
         audit.eq(reply['requestId'],req['requestId']) and native['app']['pid']==view['pid'] and
         native['windowId']==view['hwnd'] and native['windowTitle']==snap['window']['title']==title and
         native['coordinateSpace']=='window' and native['focusedElementId'] is None and 'treeDiff' not in native and
         (image or all(native[k] is None for k in ('screenshotBase64','screenshotFormat','screenshotWidth',
                                         'screenshotHeight','screenshotScale','screenshotError'))) and
         native['treeLines']==snap['treeText'].splitlines()[3:] and audit.eq(native['truncation'],snap['truncation']),
         '原生放弃回执有误、含截图、异窗或整树不一致')
    bounds = audit.rect(native['windowBounds'])
    need(all(abs(snap['window'][k]-v)<=1 for k,v in bounds.items()),'放弃框矩形不一致')
    roles = {**audit.CONTROL_TYPES,50006:'Image'}
    for i,(r,e) in enumerate(zip(view['rows'],native['elements'],strict=True)):
        actions = [name for key,name in [('30031','Invoke'),('30043','SetValue')] if r[key] is True]
        if r['30070'] is not None:
            actions.append(('Expand','Collapse')[r['30070']])
        fields = dict(index=i,runtimeId=list(map(int,r['30000'].split(':'))),controlType='ControlType.'+roles[r['30003']],
                      localizedControlType=r['30004'],automationId=r['30011'],name=r['30005'] or '',className=r['30012'] or '',
                      value=r['30045'] or '',isSelected=False,isDisabled=not r['30010'],nativeWindowHandle=r['30020'] or 0)
        need(all(audit.eq(e[k],v) for k,v in fields.items()) and not r['30079'] and r['30047'] is None and
             sorted(e['actions'])==sorted(actions),'放弃框节点属性或动作不符：'+str(i))
        l,t,right,bottom = r['30001']
        rect = audit.rect(e['frame'])
        expected = dict(x=l-bounds['x'],y=t-bounds['y'],width=right-l,height=bottom-t)
        need(all(abs(rect[k]-v)<=1 for k,v in expected.items()),'放弃框节点矩形不符：'+str(i))
    return native


def discard_binding(audit,before,target,board,view,req,reply,raw,n,*,continuation=False):
    q = before['qt']
    phase = ({3:'business',5:'business',8:'exit'} if continuation else {2:'business',4:'exit'})[n]
    check_guard(audit,phase,before,target,waiting=continuation and n==3)
    if continuation:
        from continuation_build import EXE as exe,SHA as sha
    else:
        exe,sha = EXE,SHA
    audit.identity(target,str(exe),sha)
    audit.native_request(req,target,before['hwnd'])
    need(req['requestId']==n and req['restoreWindow'] is False and digest(board)==audit.BOARD_SHA,'读数请求或输入变化')
    check_view(audit,view,target,before['hwnd'],phase)
    snap,total = audit.result_tree(raw,view)
    native = native_tree(audit,reply,req,snap,view)
    need(snap['app']['bundleId']=='discard' and snap['id']==native['snapshotId'] and total==len(view['rows']),'快照代次不符')
    e = button(audit,native)
    return (e['index'],int(q['main'])),dict(element=e)


def check_frame(audit,snap,req,res,cli,runtime,n,folder,issued,*,continuation=False):
    label = ({6:'discard-original',9:'discard-exit'} if continuation else ACTIONS)[n]
    check_click(audit,snap,req,res,cli,runtime,n,folder,issued,button(audit,snap),label)


def check_click(audit,snap,req,res,cli,runtime,n,folder,issued,e,label):
    need(audit.eq(req,dict(requestId=n,tool='click',app='pid:'+str(snap['app']['pid']),windowId=snap['windowId'],
         element=e,windowBounds=None,noScreenshot=True,restoreWindow=False,click_count=1,mouse_button='left')),
         '不是本代原窗唯一目标按钮')
    meta = dict(path='accessibility',actionName='primaryAction',delivery='foreground',fallbackReason=None)
    normalized = dict(meta,verification=dict(state='unverified',reason='accessibility_action_unasserted'))
    check_response(audit,snap,res,cli,runtime,n,meta,normalized)
    need(audit.eq(res['snapshot'],dict(snap,snapshotId=res['snapshot']['snapshotId'])),'回执不是原窗的新完整树')
    check_pair(audit,folder,snap,req,res,issued,label=label)


def check_step(audit,records,item,folder):
    before,post = item['before'],item['post']
    a,b = before['qt'],post['qt']
    second = item['action']=='discard-exit'
    phase = 'exit' if second else 'business'
    stage = 'closed' if second else 'retained'
    ident = dict(pid=a['pid'])
    check_guard(audit,phase,before,ident)
    check_guard(audit,stage,post,ident)
    need(before['stamp']==post['stamp'] and all(a[k]==b[k] for k in ('main','other','pid','thread','lifetime')),
         '放弃期间输入标记、主窗或确认框代次改变')
    check_signals(audit,records,item,folder,phase,check_guard,'external-discard')


def check_signals(audit,records,item,folder,phase,guard,mode):
    destroyed = check_through_destruction(audit,records,item,folder,phase,guard,mode)
    post = item['post']['qt']
    need(post in records and destroyed<=post['qpc']<=item['marks']['post'],'缺原框销毁后的独立核验')


def check_through_destruction(audit,records,item,folder,phase,guard,mode):
    # 只核至原框销毁；未取得后继窗口守卫的拒绝批不得补造 post。
    before = item['before']
    a = before['qt']
    ident = dict(pid=a['pid'])
    second = phase=='exit'
    part = [q for q in records if q['phase']==phase]
    active = [q for q in part if q['event'] not in ('ready','sample')]
    names = [q['event'] for q in active]
    expected = (['close-start','shown'] if second else
                ['prepared','outer-read-start','shown','inner-read-start','inner-read-result'])
    if mode=='external-late':
        expected[:1] = ['main-shown','prepared','main-only']
    elif mode=='external-transition':
        expected[:1] = ['control-shown','main-shown','prepared','background']
    if not second and item['frame']==5:
        offset = expected.index('shown')+1
        waiting = [i for i,k in enumerate(names) if k=='await-continuation']
        need(waiting and waiting==list(range(offset,offset+len(waiting))),'等待续行缺失或不连续')
        expected[offset:offset] = ['await-continuation']*len(waiting)+['continuation-consumed']
        for i in waiting:
            guard(audit,phase,dict(before,qt=active[i]),ident,waiting=True)
        receipt = active[waiting[-1]+1]
        need(receipt['event']=='continuation-consumed' and 0<=receipt['ms']-active[offset-1]['ms']<120000 and
             receipt['innerCalls']==0 and receipt['innerResult'] is None and receipt['modal'] is True
             and receipt['focus']==receipt['default']==receipt['escape']=='cancel' and receipt['cancelDefault'] is True,
             '非原框期限内一次消费或已提前重入')
    if 'button-focus' in names:
        expected.append('button-focus')
    expected += ['pressed','released','finished','clicked','destroyed','close-result' if second else 'outer-read-result']
    need(names==expected,'确认框出现、选择、销毁或结果记录缺失、重复、错序')
    events = {q['event']:q for q in active}
    need(all(item[k]['qt'] in part for k in ('before','after','final')),'缺原始 Qt 前置守卫')
    shown = events['shown']
    for q in part[part.index(shown):]:
        check_board(audit,q,mode=mode)
        need(all(q[k]==a[k] for k in ('pid','thread','main','other','lifetime','title')),'不是原框事件')
        if q['event']=='ready':
            guard(audit,phase,dict(before,qt=q),ident)
    if not second:
        inner = events['inner-read-result']
        need(inner['innerResult'] is False and inner['modal'] and inner['focus']=='cancel' and
             events['outer-read-result']['outerResult'] is False,'重入未拒绝或失去原框')
    else:
        need(events['close-result']['closeResult'] is True and not events['close-result']['mainVisible'],
             '未发生一次正常关窗')
    need(shown['default']==shown['escape']==shown['focus']=='cancel' and shown['cancelDefault'] and
         events['pressed']['down'] and not events['released']['down'] and
         events['finished']['choice']=='discard' and events['destroyed']['destroyed']==1,'放弃框默认或实际选择不符')
    returned,observed = map(int,(folder/(item['action']+'.observe')).read_text('ascii').split(','))
    issued = item['issued']
    pressed,released = (events[k]['qpc'] for k in ('pressed','released'))
    if 'button-focus' in events:
        focus = events['button-focus']
        need(issued<=focus['qpc']<=pressed and focus['focus']==events['pressed']['focus']=='discard',
             '放弃按钮转焦早于发出或目标异常')
    else:
        need(events['pressed']['focus']=='cancel','转焦未记录')
    need(item['action_qpc']['provider_sent']<=issued<=returned<=observed<=item['action_qpc']['provider_received']
         and shown['qpc']<=a['qpc']<=issued<=pressed<=observed<released<=events['finished']['qpc']
         <=events['clicked']['qpc']<=events['destroyed']['qpc'],
         '未证明动作后按下、释放前新树及原框销毁')
    return events['destroyed']['qpc']


def check_log(audit,records,slot,folder):
    business = audit.read(slot/'business.json')
    exit_item = audit.read(slot/'exit.json')
    check_link(business['post'],exit_item['before'])
    phases = []
    previous = 0
    for r in records:
        check_board(audit,r)
        need(r['qpc']>=previous and all(r[k]==records[0][k] for k in ('pid','thread','main')),'时钟、主窗或进程改变')
        previous = r['qpc']
        if not phases or phases[-1]!=r['phase']:
            phases.append(r['phase'])
        if r['phase'] in ('retained','closed'):
            state = (business if r['phase']=='retained' else exit_item)['post']
            check_guard(audit,r['phase'],dict(state,qt=r),dict(pid=r['pid']))
    last = records[-1]
    need(phases==['business','retained','exit','closed','end'] and last['event']=='end' and last['ready'] and
         last['gone'] and not last['mainVisible'] and last['choice']=='discard' and last['lifetime']==2 and
         last['closeResult'] is True and last['qpc']>exit_item['marks']['post'],'缺两次独立放弃后验或自然退出')
    check_step(audit,records,business,folder)
    check_step(audit,records,exit_item,folder)
