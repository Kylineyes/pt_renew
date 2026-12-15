"""H2 同批双读校验：只比较数据，既不签发许可，也不投递动作。"""
from hashlib import sha256
from pathlib import Path

from h2_candidate import require
from h2_channel import FRAMES, IMAGES
from h2_entry_build import LIVE
from h2_entry_check import OUT
from p2_check import EMPTY, PANEL, ROOT_ID, TITLE, TRACK, point
from p2_commit import move_button
from p2_continuation import original_png
from p2_discard import PROMPT, check_rows, check_view, native_tree
from p2_finish import BUTTON, FINISH, LAYOUT, PROCEED, TITLE as CONTROL_TITLE
from p2_values import binding, fields
from guest_runtime import digest

BUNDLE = Path(LIVE).stem
STATUS = '场景：H2 / 阶段：verified\nA.PCB 已修改，可撤销'
READS = tuple(n for n,f in enumerate(FRAMES,1) if f.tool=='get_app_state')
ACTIONS = tuple(n for n in range(2,27) if n not in READS)
HZ = 10_000_000


def phase(n):
    require(type(n) is int and n in READS,'不是全局双读帧')
    return FRAMES[n-1].label if n<16 else 'business' if n<21 else 'control' if n<24 else 'exit'


def budget(n, marks, slot_start, issued=None, *, modal_start=None):
    """两条管道都必须 EOF 且原等待成功；回执的事后观察不计为投递时刻。"""
    phase(n)
    def ordered(*keys):
        times=[marks[k] for k in keys]
        require(all(type(t) is int and t>0 for t in times) and times==sorted(times),'双读时钟缺失或倒退')
    for channel in ('cli','reader'):
        for stream in ('stdout','stderr'):
            ordered(channel+'_ready','start','guard',channel+'_publish',channel+'_'+stream+'_eof',
                    channel+'_complete','joined','checked')
        ordered(channel+'_publish',channel+'_first',channel+'_stdout_eof')
        ordered(channel+'_publish',channel+'_waited',channel+'_complete')
    ordered('guard','cli_publish','reader_publish','joined')
    if n in IMAGES or n==17:
        require(issued is None,'读图或续行帧不能发动作')
        start,end=('request','image_published') if n in IMAGES else ('publish','published')
        ordered('checked',start,end)
        finish=marks[end]
    else:
        ordered('action_ready','start','checked','armed','action_publish')
        require(type(issued) is int and issued>=marks['action_publish'],'缺本次真实发出时刻')
        finish=issued
    require(type(slot_start) is int and 0<slot_start<=marks['start'] and
            finish<min(marks['start']+HZ//2,slot_start+(1080 if n<21 else 1500)*HZ),
            '触及 500 ms 或业务/收尾硬截止')
    if n in (16,17):
        require(type(modal_start) is int and slot_start<=modal_start<=marks['start'] and finish<modal_start+120*HZ,
                '原框等待起点无效或续行已过期')
    return finish


def check_pulse(n, row, target, thread, hwnd, at):
    stage=phase(n)
    role=FRAMES[n-1].role
    moving=role=='move'
    prompt=role in ('business','exit')
    early=n<16
    selected=early and n!=2
    focus=('canvas' if n<8 else 'x' if n<12 else 'y') if early else 'other'
    require(row['kind']=='sample' and row['pid']==target['pid'] and row['thread']==thread and
            0<int(row['begin'])<=int(row['qpc'])<=at<int(row['begin'])+HZ//5 and
            row['front']==row['local']==str(hwnd) and row['enabled'] is True and row['dpi']==1,
            'Qt 样本过期、进程/线程不符或焦点变化')
    require(int(row['main'])>0 and (int(row['control'])>0 if n>=21 else row['control']=='0') and
            row['modal']==(str(hwnd) if moving or prompt else '0') and
            (int(row['popup'])>0 if n==6 else row['popup']=='0') and
            (role not in ('main','panel') or str(hwnd)==row['main' if role=='main' else 'control']),
            '主窗、菜单、模态或控制窗身份不符')
    # setDocument 首次载入发一次空选，实际选中与移动提交清空再各发一次。
    expected=dict(keys=2*sum(n>i for i in (5,7,11)),mouse=0 if n==2 else 2,
                  changes=1 if n==2 else 2 if early else 3,selected=selected,empty=not selected,
                  revision=2 if early else 3,dirty=not early,undo=not early,redo=False,matches=True,
                  pending=int(role=='business'),menu=n==6,focus=focus,defaultCancel=prompt,
                  dialog='moveTrackDialog' if moving else 'discardChangesDialog' if prompt else '',
                  button='取消' if prompt else FINISH if role=='panel' else '',
                  x=('0' if n==8 else '20') if moving else '',y=('15' if n==14 else '0') if moving else '')
    require(all(type(row[k]) is type(v) and row[k]==v for k,v in expected.items()),'Qt 字段、输入计数或编辑历史不符')
    if n in (2,4):
        require(row['unique'] is True and (sha256(row['selection'].encode()).hexdigest()==TRACK if selected
                else row['selection']==EMPTY),'画布目标不是自由 FT 或非唯一命中')
    if early:
        require(row['move'] is selected and (not selected or row['overlap']==1),'移动命令或选线状态不符')
    return dict(row,phase=stage,other=row['popup'] if n==6 else row['modal'],ready=True,valid=True,error='')


def check_control(audit, view):
    rows=view['rows']
    require([(r['depth'],r['30003'],r['30011']) for r in rows]==LAYOUT and rows[0]['30020']==view['hwnd']
            and rows[0]['30012']=='QWidget' and rows[0]['30005']==CONTROL_TITLE
            and [r['30005'] for r in rows[-4:]]==[CONTROL_TITLE,STATUS,PROCEED,FINISH]
            and [r['30012'] for r in rows[-4:]]==['QLabel','QLabel','QPushButton','QPushButton']
            and all(r['30010'] is (i!=9) and r['30022'] is False for i,r in enumerate(rows)),
            '不是 H2 已修改且可撤销的独立控制窗')
    stop=audit.row_match(rows,BUTTON,title=FINISH)
    require(stop['30031'] is True and stop['30008'] is True and stop['30000']==view['start']==view['end']
            and all(r['30008'] is not True for r in rows[7:10]),'收尾焦点不在原按钮')


def button(audit, native, control):
    name=FINISH if control else '放弃更改'
    key='QApplication.finishControl.QPushButton' if control else 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'
    rows=native['elements']
    buttons=[r for r in rows if r['automationId']==key]
    require(len(buttons)==2 and sum(r['name']==name for r in rows)==1 and
            {r['name'] for r in buttons}=={name,PROCEED if control else '取消'} and
            buttons[0]['runtimeId']!=buttons[1]['runtimeId'],'按钮身份重复或缺失')
    result=next(r for r in buttons if r['name']==name)
    container=native['windowBounds']
    rects=[]
    for r in buttons:
        f=audit.rect(r['frame'])
        require(r['className']=='QPushButton' and r['isDisabled'] is (control and r['name']==PROCEED) and
                r['runtimeId'] and 'Invoke' in r['actions'] and all(0<=f[k] and f[k]+f[s]<=container[s]
                for k,s in (('x','width'),('y','height'))),'按钮矩形或可用性不符')
        rects.append(f)
    axis,size=('y','height') if control else ('x','width')
    a,b=sorted(rects,key=lambda r:r[axis])
    require(a[axis]+a[size]<=b[axis],'按钮重叠')
    return result


def main_view(audit, view, board, qt, native):
    rows=view['rows']
    canvas=audit.row_match(rows,ROOT_ID+'.boardCanvas')
    x,y,w,h=(qt[k] for k in ('left','top','width','height'))
    require(canvas['30001']==[x,y,x+w,y+h] and canvas['30008'] is True and canvas['30010'] is True
            and canvas['30022'] is False and canvas['30012']=='pt::BoardCanvas' and canvas['30003']==50026
            and canvas['30005']=='板图工作区' and canvas['30000']==view['start']==view['end']
            and audit.row_match(rows,PANEL)['30045']==qt['selection'],'Qt 画布位置、焦点或选择与双读不符')
    info=audit.row_match(rows,ROOT_ID+'.fileInfoDock.QWidget.fileInfoText')['30045']
    require([audit.winpath(s[3:]) for s in info.splitlines() if s.startswith('文件：')]==[board]
            and all(v in info for v in (audit.BOARD_SHA,'工作修订：2','当前图元：5；走线：3','原输入大小：207 字节')),
            '不是本槽修订 2 的 A')
    frame=native['windowBounds']
    dx,dy=point(w,h)
    require((qt['px'],qt['py'])==(x+dx,y+dy) and 0<=x-frame['x']<=frame['width']-w
            and 0<=y-frame['y']<=frame['height']-h,'真实目标点或画布边界变化')
    return qt['px']-frame['x'],qt['py']-frame['y']


def compare(audit, build, root, board, target, runtime, n, guard, view, req, reply, cli):
    """调用方须另核原进程、管道、前后守卫和投递时刻。无图帧才可返回本次动作参数。"""
    stage=phase(n)
    hwnd=guard['hwnd']
    qt=guard['qt']
    pid=target['pid']
    audit.identity(target,str(OUT/LIVE),build['artifacts'][LIVE][1])
    require(board.name=='A.PCB' and digest(board)==audit.BOARD_SHA and runtime and cli['_meta']['runtimeId']==runtime
            and audit.eq(req,dict(requestId=n,tool='get_app_state',windowId=hwnd,app=f'pid:{pid}',
                                  noScreenshot=n not in IMAGES,restoreWindow=False)), '非本槽目标、读取帧或输入')
    rows=check_rows(audit,view,target,hwnd,stage)
    native=reply['snapshot']
    result=cli['result']
    snap=result['snapshot']
    app=dict(pid=pid,name=BUNDLE,bundleId=BUNDLE)
    title=TITLE if n<=6 else '移动所选自由走线' if n<16 else CONTROL_TITLE if stage=='control' else PROMPT
    require(audit.eq(snap['app'],app) and audit.eq(native['app'],dict(app,bundleIdentifier=BUNDLE))
            and snap['treeText'].splitlines()[:3]==[f'App={BUNDLE} (pid {pid})',f'Window: "{title}", App: {BUNDLE}.','']
            and snap['window']['id']==hwnd and snap['window']['title']==native['windowTitle']==title
            and audit.text(snap['id']) and snap['id']==native['snapshotId'] and native['truncation']['truncated'] is False
            and native['truncation']['maxDepthReached'] is False,'H2 进程、快照或完整性不符')
    if n in IMAGES:
        from audit_h2_batch import visible_text
        require(cli['ok'] is True and cli.get('error') is None and result.get('error') is None and 'action' not in result
                and snap['coordinateSpace']=='window' and snap['focusedElementId'] is None and 'treeDiff' not in snap
                and 'root' not in snap and audit.check_tree_coverage(snap)==len(rows) and
                snap['treeText'].splitlines()[3:]==['\t'*r['depth']+f'{i} '+visible_text(r) for i,r in enumerate(rows)],
                '原图不是整树独立回执')
    else:
        audit.result_tree(cli,view)
    if n>=16:
        control=stage=='control'
        if control:
            check_control(audit,view)
        else:
            check_view(audit,view,target,hwnd,stage)
        native_tree(audit,reply,req,snap,view,image=n in IMAGES,title=title)
        item=button(audit,native,control)
        if n in IMAGES:
            return dict(png=original_png(audit,root,cli,native,hwnd))
        if n==17:
            return dict(declaration_required=True)
        return dict(xy=(item['index'],int(qt['main'])),extra=dict(element=item))
    audit.qualify_native(reply,req,snap,view)
    if n==2:
        menu=ROOT_ID+'.QMenuBar.QAction'
        require(len(rows)==106 and rows[0]['30011']==ROOT_ID and rows[0]['30005']==TITLE and rows[0]['30020']==hwnd
                and rows[0]['30010'] is True and rows[0]['30022'] is False and
                audit.eq(audit.row_match(rows,menu,title='移动(M)')['30070'],0) and
                not any((r['30011'] or '').startswith((menu+'.menu.M',PANEL+'.qt_scrollarea_vcontainer')) for r in rows),
                '非折叠、未选中的初始主窗')
    else:
        layout='x' if n in (10,12) else stage
        audit.focused(layout,dict(view,stage=layout),dict(guard,target=target),expected_board=board)
    if n in (2,4):
        xy=main_view(audit,view,board,qt,native)
        if n==2:
            return dict(xy=xy,extra=dict(x=xy[0],y=xy[1]))
    if n==6:
        path=ROOT_ID+'.QMenuBar.QAction.menu.M'
        a,b=(audit.row_match(rows,k)['30001'] for k in (path,path+'.move.track'))
        require(a[0]<=b[0]<b[2]<=a[2] and a[1]<=b[1]<b[3]<=a[3],'移动项不在菜单内')
    if n>=8:
        fields(native,qt)
    if n==14:
        item=move_button(audit,native,qt)
        return dict(xy=(item['index'],int(qt['main'])),extra=dict(element=item))
    xy,extra,_=binding(FRAMES[n].label.removesuffix('-key'),native,qt)
    return dict(xy=xy,extra=extra)
