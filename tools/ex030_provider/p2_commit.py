"""仅核移动框候选与同窗回执的结构。没有投递或签发入口，不能代替新鲜双读或业务后验。"""
from guest_runtime import need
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
    """后续提交专槽的离线契约。原框新树只说明回执对象，不表示已提交。"""
    button = move_button(audit,snap,qt)
    need(audit.integer(n) and audit.eq(req,dict(requestId=n,tool='click',app='pid:'+str(qt['pid']),
         windowId=snap['windowId'],element=button,windowBounds=None,noScreenshot=True,restoreWindow=False,
         click_count=1,mouse_button='left')),'不是原框移动按钮的一次语义点击')
    meta = dict(path='accessibility',actionName='primaryAction',delivery='foreground',fallbackReason=None)
    check_response(audit,snap,res,cli,runtime,n,meta,meta)
    refreshed = res['snapshot']
    need(audit.eq(move_button(audit,refreshed,qt),button) and
         audit.eq(snap['windowBounds'],refreshed['windowBounds']) and
         audit.eq(snap['elements'],refreshed['elements']) and snap['treeLines']==refreshed['treeLines'],
         '原框或字段在动作回执期间变化')
