"""P2 首次选线的候选身份、未选择整树与同窗后验。仅判定数据，不启动桌面或发许可。"""
from copy import deepcopy
from hashlib import sha256
import math
import re

from guest_runtime import digest,need
from p1_plan import lifecycle
from pve_build import ROOT
from pve_witness import check_events
from read_main import load_checks
from read_route import P2,verify_build
from selection import PROBE,PROBE_SHA

BUILD = 'ed555288ff54efa296efcf4d2f65c4183ce24e5d30ca4a8815310185c2653df7'
HELLO = 'ex030-044c9879a0064cdd892c2960b739fa4f'
ROOT_ID = 'QApplication.mainWindow'
PANEL = ROOT_ID+'.selectionDock.selectionText'
TITLE = 'A.PCB · 工作副本 · 可另存为 · PT Renew'
EMPTY = ('尚未选择图元。\n\n单击画布中的图元查看尺寸和来源。\n'
         '同位置再次单击或 Ctrl+Tab 切换本次点击的重叠候选。\n画布内 Esc 或单击空白处清除选择。\n\n'
         '钻孔内点击归属焊盘/过孔对象；文字按近似包围框选择。\n属性面板只读；可用菜单移动或删除所选自由走线，再另存为新 PCB。')
TRACK = '49b7574f3e73d8916850308688f21fa535a88339da705af134e163d7dbb8622e'


HELLO_SHA = 'f194ceccc5c4de292e9acfae46083db79112300936cac0a85bc37d7720a11368'


def confirm_selection_caps(audit,cli,native,runtime_id):
    confirm_caps(audit,cli,native,runtime_id,'click')


def confirm_caps(audit,cli,native,runtime_id,action):
    """只验专用握手。与无窗原帧相比仅指定动作变化，侧车另标注 treeDiff 能力。"""
    path = ROOT/HELLO/'trace/response-1.raw'
    need(digest(path)==HELLO_SHA,'无窗握手原帧漂移')
    expected = audit.read(path)
    if action in ('continuation','finish','transition'):
        expected['capabilities']['supports']['observation']['screenshot'] = True
        action = 'click'
    need(action in ('click','pressKey','values','chain'),'非校准动作')
    groups = {'chain':('click','pressKey','setValue'),'values':('pressKey','setValue')}
    for key in groups.get(action,(action,)):
        expected['capabilities']['supports']['actions'][key] = True
    need(audit.eq(native,expected),'专用提供方能力不符')
    caps = deepcopy(expected['capabilities'])
    caps['supports']['observation']['treeDiff'] = True
    need(audit.text(runtime_id) and cli['ok'] is True and cli.get('error') is None
         and cli['_meta']['runtimeId']==runtime_id and audit.eq(cli['result'],caps),'校准 CLI 能力或代次不符')


def preflight():
    data = verify_build(BUILD,P2)
    root = ROOT/HELLO
    audit = load_checks()[0]
    record = audit.read(root/'read.json')
    need(record['scope']=='read-build-handshake-only' and record['build']==BUILD and record['passed'] is True
         and record['dispatch_allowed'] is False and record['remaining']==record['job_terminated']==0
         and record['job_active']==1 and record['fresh_profile'] and record['pipe_owner'] and record['command_chain']
         and all(record[k+'_wait']==0 for k in ('runtime','provider','sidecar','cli')),'非合格无窗握手')
    required = {record['launcher']['pid'],*(v['pid'] for v in record['identities'].values())}
    check_events(record['job_events'],record['job_children'],required,record['job_owner'])
    lifecycle(root,record['identities'],1)
    trace = root/'trace'
    need({p.name for p in trace.glob('*.raw')}=={'request-1.raw','response-1.raw','provider-ready.raw'}
         and (trace/'provider-ready.raw').read_bytes().strip()==b'{"ready":true}'
         and audit.read(trace/'rpc-1.json')['method']=='computer.capabilities'
         and not (root/'select.once').exists() and not (root/'select.used').exists(),'资格槽存在其它帧或许可')
    need(digest(trace/'response-1.raw')==HELLO_SHA,'无窗握手原帧漂移')
    reply = audit.read(trace/'response-1.raw')
    need(audit.read(root/'trace/request-1.raw')=={'tool':'handshake','requestId':1} and reply['ok'] is True
         and audit.eq(reply['requestId'],1) and reply['capabilities']['supports']['observation']['screenshot'] is False
         and reply['capabilities']['supports']['actions']['click'] is False
         and all(v is False for v in reply['capabilities']['supports']['actions'].values()),'资格槽出现动作能力')
    return data


def point(width,height):
    need(type(width) is type(height) is int and width>=360 and height>=280,'画布尺寸无效')
    scale = min((width-80)/911,(height-100)/535)
    return round((width-1)//2+299.5*scale),round((height-1)//2+162.5*scale)


def qt_state(audit,row,pid,hwnd,selected):
    need(audit.integer(row['ms'],0) and audit.eq(row['pid'],pid) and row['hwnd']==str(hwnd) and row['revision']=='2'
         and all(row[k] is True for k in ('active','focus','front','threadFocus','valid'))
         and row['selected'] is selected and all(audit.eq(row[k],int(selected)) for k in ('changes','downs','ups')),
         '探针身份、焦点、选择或画布事件不符')
    if selected:
        need(sha256(row['panel'].encode()).hexdigest()==TRACK,'不是目标自由走线')
    else:
        need(row['panel']==EMPTY,'起点不是未选择状态')
    rect = tuple(row[k] for k in ('x','y','w','h'))
    need(all(type(v) is int for v in rect),'探针矩形无效')
    return rect


def initial(audit,target,hwnd,board,qt,view,request,reply,cli,*,chain=False):
    """只比对数据，返回窗口相对点；现场仍需另核原句柄、路由、时限与前后守卫。"""
    if chain:
        from chain_build import EXE,SHA
        audit.identity(target,str(EXE),SHA)
    else:
        audit.identity(target,str(PROBE),PROBE_SHA)
    pid = target['pid']
    need(audit.integer(hwnd) and digest(board)==audit.BOARD_SHA and board.name=='A.PCB','非指定主窗或校准板')
    x,y,w,h = qt_state(audit,qt,pid,hwnd,False)
    need(view['stage']=='initial' and view['mode']=='batch' and audit.eq(view['pid'],pid)
         and audit.eq(view['birth'],target['birth']) and audit.eq(view['hwnd'],hwnd)
         and set(view['labels'])==audit.FIELDS and all(audit.text(s) for s in view['labels'].values())
         and all(type(view[k]) in (int,float) and math.isfinite(view[k]) for k in ('built','walked'))
         and 0<=view['built']<=view['walked'],'独立初始树来源不符')
    rows = view['rows']
    ids = set()
    depth = 0
    for n,r in enumerate(rows):
        ident = r['30000']
        need(set(r)==audit.FIELDS|{'depth'} and audit.eq(r['30002'],pid) and audit.integer(r['depth'],0)
             and r['depth']<=depth+1 and (r['depth']==0)==(n==0) and ident not in ids
             and re.fullmatch(r'-?[0-9]+(?::-?[0-9]+)+',ident),'初始树字段、层次或标识异常')
        ids.add(ident)
        depth = r['depth']
    audit.native_request(request,target,hwnd)
    need(audit.eq(request['requestId'],2) and request['restoreWindow'] is False,'非初始读取帧')
    snap,count = audit.result_tree(cli,view)
    native = audit.qualify_native(reply,request,snap,view)
    # 未选中时面板短，无竖滚动容器及滚动条；选中后才有这两个节点。
    need(count==106 and not any((r['30011'] or '').startswith(PANEL+'.qt_scrollarea_vcontainer') for r in rows)
         and snap['app']['bundleId']==native['app']['bundleId']==('keys' if chain else 'probe')
         and snap['id']==native['snapshotId'] and audit.text(snap['id']) and native['windowTitle']==TITLE
         and rows[0]['30011']==ROOT_ID and rows[0]['30005']==TITLE and audit.eq(rows[0]['30020'],hwnd)
         and rows[0]['30010'] is True and rows[0]['30022'] is False,'不是同代探针完整主窗')
    canvas = audit.row_match(rows,ROOT_ID+'.boardCanvas')
    need(canvas['30012']=='pt::BoardCanvas' and canvas['30005']=='板图工作区' and canvas['30003']==50026
         and canvas['30008'] is True and canvas['30010'] is True and canvas['30022'] is False
         and canvas['30000']==view['start']==view['end'] and canvas['30001']==[x,y,x+w,y+h]
         and audit.row_match(rows,PANEL)['30045']==EMPTY,'画布焦点、矩形或未选择面板不符')
    info = audit.row_match(rows,ROOT_ID+'.fileInfoDock.QWidget.fileInfoText')['30045']
    paths = [audit.winpath(line[3:]) for line in info.splitlines() if line.startswith('文件：')]
    need(paths==[board] and all(part in info for part in (audit.BOARD_SHA,'工作修订：2','当前图元：5；走线：3',
         '原输入大小：207 字节')),'非本槽板图或修订')
    menu = ROOT_ID+'.QMenuBar.QAction'
    need(audit.eq(audit.row_match(rows,menu,title='移动(M)')['30070'],0)
         and not any((r['30011'] or '').startswith(menu+'.menu.M') for r in rows),'菜单非折叠态')
    bounds = native['windowBounds']
    left,top = x-bounds['x'],y-bounds['y']
    frame = native['elements'][rows.index(canvas)]['frame']
    need(all(type(v) is int for v in bounds.values()) and 0<=left<=bounds['width']-w and 0<=top<=bounds['height']-h
         and audit.eq(frame,dict(x=left,y=top,width=w,height=h)),'窗口与画布物理矩形不一致')
    dx,dy = point(w,h)
    return left+dx,top+dy


def receipt(audit,before,xy,request,reply,cli,runtime_id,qt_before,qt_after,*,chain=False):
    """比较第三帧的原请求、原生新树和 CLI 全树。synthetic_input 本身不是命中证明。"""
    pid,hwnd = before['app']['pid'],before['windowId']
    expected = dict(requestId=3,tool='click',app=f'pid:{pid}',windowId=hwnd,x=xy[0],y=xy[1],
                    click_count=1,mouse_button='left',windowBounds=None,noScreenshot=True,restoreWindow=False)
    action = dict(path='synthetic',actionName=None,fallbackReason='actionUnsupported',delivery='foreground')
    need(audit.eq(request,expected) and audit.eq(reply['requestId'],3) and reply['ok'] is True
         and reply.get('error') is None and audit.eq(reply['action'],action),'选线原帧或动作类型不符')
    need(cli['ok'] is True and cli.get('error') is None and audit.text(runtime_id)
         and cli['_meta']['runtimeId']==runtime_id,'CLI 未返回本代成功回执')
    result = cli['result']
    expected_action = dict(action,targetWindowId=hwnd,targetWindowIndex=None,
                           verification=dict(state='unverified',reason='synthetic_input'))
    need(audit.eq(result['action'],expected_action) and result.get('error') is None and result['screenshot'] is None
         and result['screenshotStatus']==dict(state='skipped',reason='no_screenshot_flag'),'回执目标变化或带图')
    snap,after = result['snapshot'],reply['snapshot']
    need(audit.check_tree_coverage(snap)==len(after['elements'])==108 and 'treeDiff' not in snap
         and 'root' not in snap and snap['coordinateSpace']=='window' and audit.eq(snap['window']['id'],hwnd)
         and audit.eq(snap['app']['pid'],pid) and snap['app']['bundleId']==('keys' if chain else 'probe') and snap['window']['title']==TITLE
         and snap['id']==after['snapshotId'] and snap['treeText'].splitlines()[3:]==after['treeLines']
         and audit.eq(snap['truncation'],after['truncation']),'CLI 与原生选线树不一致')
    postcondition(audit,before,after,qt_before,qt_after)


def postcondition(audit,before,after,qt_before,qt_after):
    """核对同窗新原帧及独立 Qt 后验；不能替代 CLI 送达、原等待和时限核验。"""
    pid,hwnd = before['app']['pid'],before['windowId']
    need(audit.eq(after['app'],before['app']) and audit.eq(after['windowId'],hwnd)
         and before['windowTitle']==after['windowTitle']==TITLE and audit.text(after['snapshotId'])
         and after['snapshotId']!=before['snapshotId'] and after['truncation']['truncated'] is False
         and after['truncation']['maxDepthReached'] is False and audit.eq(before['windowBounds'],after['windowBounds'])
         and after['coordinateSpace']=='window' and after['screenshotBase64'] is None,'缺少同窗新回执')
    need(qt_state(audit,qt_before,pid,hwnd,False)==qt_state(audit,qt_after,pid,hwnd,True)
         and qt_before['ms']<qt_after['ms'] and [item['value'] for item in after['elements']
         if item['automationId']==PANEL]==[qt_after['panel']],'选线后验或同窗面板不符')


if __name__=='__main__':
    print('仅核首次选线构建和无窗握手，未签发许可：',len(preflight()['slot']))
