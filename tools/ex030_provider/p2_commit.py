"""移动提交专槽：前置双读、原框回执、按钮信号和窗口销毁均须独立成立。"""
from commit_build import EXE,SHA
from guest_runtime import digest,need
from p2_check import TITLE
from p2_keys import check_response
from p2_values import fields

DIALOG = 'QApplication.moveTrackDialog'
BOX = DIALOG+'.QDialogButtonBox'
BUTTON = BOX+'.QPushButton'


def move_button(audit,snap,qt):
    need(qt['phase']=='values' and qt['focus']=='y' and (qt['x'],qt['y'])==('20','15') and
         qt['ready'] is True and qt['move'] is True and qt['valid'] is True and not qt['error'] and
         snap['app']['pid']==qt['pid'] and audit.text(snap['snapshotId']) and
         snap['coordinateSpace']=='window' and snap['truncation']['maxDepthReached'] is False,
         '不是 Y 焦点的已填移动框')
    fields(snap,qt)
    rows,lines = snap['elements'],snap['treeLines']
    root = rows[0]
    need(root['automationId']==DIALOG and root['controlType']=='ControlType.Window' and
         root['name']==snap['windowTitle'] and root['className']=='QDialog' and
         root['nativeWindowHandle']==snap['windowId'] and root['isDisabled'] is False,'原框根身份不符')
    ids = set()
    for i,row in enumerate(rows):
        rid = row['runtimeId']
        need(audit.eq(row['index'],i) and type(rid) is list and len(rid)>=2 and
             all(type(n) is int for n in rid) and tuple(rid) not in ids,'索引或运行标识不符')
        ids.add(tuple(rid))
    boxes = [r for r in rows if r['automationId']==BOX]
    buttons = [r for r in rows if r['automationId']==BUTTON]
    need(len(boxes)==1 and len(buttons)==2 and {r['name'] for r in buttons}=={'移动','取消'} and
         sum(r['name']=='移动' for r in rows)==1,'按钮组、移动或取消不唯一')
    group = boxes[0]
    idx = group['index']
    need(group['className']=='QDialogButtonBox' and group['controlType']=='ControlType.Group' and
         group['isDisabled'] is False and lines[idx].startswith(f'	{idx} 组 ') and
         [b['index'] for b in buttons]==[idx+1,idx+2],'按钮不在唯一的直接按钮组中')
    box = audit.rect(group['frame'])
    bounds = audit.rect(snap['windowBounds'])
    need(0<=box['x'] and 0<=box['y'] and box['x']+box['width']<=bounds['width'] and
         box['y']+box['height']<=bounds['height'],'按钮组超出原框')
    for b in buttons:
        f = audit.rect(b['frame'])
        need(b['isDisabled'] is False and b['className']=='QPushButton' and b['nativeWindowHandle']==0 and
             b['controlType']=='ControlType.Button' and 'Invoke' in b['actions'] and
             lines[b['index']]==f"		{b['index']} 按钮 {b['name']}, Secondary Actions: SetValue" and
             all(box[pos]<=f[pos] and f[pos]+f[size]<=box[pos]+box[size]
                 for pos,size in [('x','width'),('y','height')]),'按钮禁用、缺动作、层级或位置改变')
    left,right = sorted((b['frame'] for b in buttons),key=lambda f:f['x'])
    need(left['x']+left['width']<=right['x'],'移动和取消按钮重叠')
    return next(b for b in buttons if b['name']=='移动')


def check_commit_frame(audit,snap,qt,req,res,cli,runtime,n):
    """原框新树只说明回执对象，不表示已提交。"""
    button = move_button(audit,snap,qt)
    need(audit.integer(n) and audit.eq(req,dict(requestId=n,tool='click',app='pid:'+str(qt['pid']),
         windowId=snap['windowId'],element=button,windowBounds=None,noScreenshot=True,restoreWindow=False,
         click_count=1,mouse_button='left')),'不是原框移动按钮的一次语义点击')
    meta = dict(path='accessibility',actionName='primaryAction',delivery='foreground',fallbackReason=None)
    # 上游 normalizeComputerActionResult 为未声明业务断言的无障碍动作补此固定标记。
    # 原生帧不得伪造成功证明；按键、值写入、窗口回落或其它原因均不接受。
    normalized = dict(meta,verification=dict(state='unverified',reason='accessibility_action_unasserted'))
    check_response(audit,snap,res,cli,runtime,n,meta,normalized)
    refreshed = res['snapshot']
    need(audit.eq(move_button(audit,refreshed,qt),button) and
         audit.eq(refreshed,dict(snap,snapshotId=refreshed['snapshotId'])),
         '原框或字段在动作回执期间变化')


# 起终点、宽、层、附加值（缺失记 -1）、源行、所属、偏移、载入身份。
BEFORE = [[100,100,400,500,10,1,-1,2,-1,-1,2],[600,100,900,100,12,6,42,4,-1,-1,4],
          [0,0,100,0,10,1,-1,13,0,-1,13]]
AFTER = [BEFORE[0],[620,115,920,115,*BEFORE[1][4:]],BEFORE[2]]


def check_state(audit,phase,state,ident,post,*,chain=False):
    qt = state['qt']
    main,dialog = int(qt['main']),int(qt['other'])
    need(phase==('moved' if post else 'values') and main>0 and dialog>0 and main!=dialog and
         state['hwnd']==(main if post else dialog) and state['dialog_exists'] is (not post) and
         audit.integer(qt['thread']) and state['threads']==[qt['thread']]*(1 if post else 2),'原框或线程变化')
    expected = dict(mode='external-chain' if chain else 'external-commit',platform='windows',pid=ident['pid'],ready=True,valid=True,error='',
                    phase=phase,event='verified' if post else 'ready',focus='canvas' if post else 'y',
                    revision=3 if post else 2,dirty=post,undo=post,redo=False,selected=not post,pending=False,
                    move=not post,gone=post,down=False,commands=1,x='' if post else '20',y='' if post else '15',
                    tracks=AFTER if post else BEFORE)
    need(all(audit.eq(qt[k],v) for k,v in expected.items()),'提交守卫的业务状态不符')
    windows = [dict(hwnd=main,owner=0,cls='Qt6120QWindowIcon',pid=ident['pid'],enabled=post,visible=True,
                    title=TITLE.replace('A.PCB','A.PCB * 已修改') if post else TITLE)]
    if not post:
        windows.append(dict(hwnd=dialog,owner=main,cls='Qt6120QWindowIcon',pid=ident['pid'],enabled=True,
                            visible=True,title='移动所选自由走线'))
    need(audit.eq(state['windows'],windows),'提交前后主窗、所有权或移动框不符')


def commit_binding(audit,before,ident,board,view,req,reply,raw,*,chain=False):
    check_state(audit,'values',before,ident,False,chain=chain)
    if chain:
        import chain_build
        audit.identity(ident,str(chain_build.EXE),chain_build.SHA)
    else:
        audit.identity(ident,str(EXE),SHA)
    audit.native_request(req,ident,before['hwnd'])
    need(req['requestId']==(14 if chain else 2) and req['restoreWindow'] is False and digest(board)==audit.BOARD_SHA,'读数代次或输入变化')
    count = audit.focused('values',view,dict(before,target=ident),expected_board=board)
    snap,total = audit.result_tree(raw,view)
    native = audit.qualify_native(reply,req,snap,view)
    need(count==total==13 and snap['app']['bundleId']==native['app']['bundleId']==('keys' if chain else 'submit') and
         snap['id']==native['snapshotId'],'提交读数映像或代次不符')
    button = move_button(audit,native,before['qt'])
    return (button['index'],int(before['qt']['main'])),dict(element=button)


def check_pair(audit,folder,snap,req,res,issued,*,label='commit'):
    returned,observed = map(int,(folder/(label+'.observe')).read_text('ascii').split(','))
    expected = dict(pid=snap['app']['pid'],window=snap['windowId'],before=snap['snapshotId'],
                    after=res['snapshot']['snapshotId'],index=req['element']['index'],request=req['requestId'],
                    issued=issued,returned=returned,observed=observed)
    need(audit.eq(audit.read(folder/(label+'-pair.json')),expected),'提供方保存的原框代次对不符')


def check_events(audit,records,item,folder,*,chain=False):
    """所有时间取同一台机器的 QPC；不拿 CLI 等待结束时间代替提供方取得原树的时刻。"""
    first,last = item['before'],item['post']
    qt = first['qt']
    focus = records[-8] if len(records)>=9 and records[-8]['event']=='button-focus' else None
    waiting = records[:-8] if focus else records[:-7]
    need(first['stamp']==last['stamp'] and last['dialog_exists'] is False and
         waiting and all(r['event']=='ready' for r in waiting) and
         [r['event'] for r in records[-7:]]==['pressed','released','accepted','clicked','destroyed','verified','end'],
         '外部输入、事件重复、缺失或乱序')
    need(audit.eq(last['qt'],records[-2]) and records[-1]['gone'] is True and
         all(item[k]['qt'] in waiting for k in ('before','after','final')),'缺同次 Qt 守卫或终局')
    prior = 0
    for r in records:
        need(audit.integer(r['qpc']) and r['qpc']>=prior and r['ms']==r['qpc']//10000 and r['valid'] is True and
             r['error']=='' and r['pending'] is False and r['commands']==1 and
             all(audit.eq(r[k],qt[k]) for k in ('mode','platform','pid','thread','main','other')) and
             r['mode']==('external-chain' if chain else 'external-commit') and r['platform']=='windows','事件身份、来源或时间变化')
        prior = r['qpc']
        committed = r['event'] not in ('ready','button-focus','pressed','released')
        need(r['dirty'] is committed and r['undo'] is committed and r['redo'] is False and
             r['revision']==(3 if committed else 2) and r['selected'] is (not committed) and
             r['move'] is (not committed) and r['down'] is (r['event']=='pressed'),'按钮或文档状态变化次序不符')
        if r['event']=='ready':
            check_state(audit,'values',dict(first,qt=r),dict(pid=qt['pid']),False,chain=chain)
        if r['event'] in ('button-focus','pressed','released','accepted','clicked'):
            need((r['x'],r['y'])==('20','15'),'动作期间位移变化')
    need(audit.eq(records[-1]['tracks'],AFTER) and records[-1]['phase']=='end' and records[-1]['ready'] is True,
         '退出时位移不符')
    issued = item['issued']
    returned,observed = map(int,(folder/'commit.observe').read_text('ascii').split(','))
    pressed,released,accepted,clicked,destroyed,verified,end = [r['qpc'] for r in records[-7:]]
    if focus:
        need(issued<=focus['qpc']<=pressed and focus['focus']=='button' and focus['ready'] is False and
             records[-7]['focus']=='button','转焦早于提交或未命中原移动按钮')
    else:
        need(records[-7]['focus']=='y','未记录的提交转焦')
    need(item['action_qpc']['provider_sent']<=issued<=returned<=observed<=item['action_qpc']['provider_received'] and
         issued<=pressed<=observed<released<=accepted<=clicked<=destroyed<verified<=item['marks']['post']<=end,
         '未证明发出后按下、释放前取得原框新树及销毁后的独立后验')
