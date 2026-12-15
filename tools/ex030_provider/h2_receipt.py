"""H2 连续帧与十个动作回执。只核数据，不执行动作，不以回执证明业务已生效。"""
from h2_candidate import require
from h2_channel import FRAMES
from h2_dual import ACTIONS, BUNDLE, READS
from p2_keys import check_response
from p2_check import PANEL, TRACK
from p2_values import fields
from hashlib import sha256


class Ledger:
    """核对同一条原始通道。失败后封闭，不提供重置或重试。"""
    def __init__(self, audit, target, runtime_id, runtime_pid, provider, sidecar):
        self.audit=audit
        self.pid=target['pid']
        self.runtime=runtime_id
        self.server=runtime_pid
        self.members=dict(providerPid=provider,sidecarPid=sidecar)
        self.common=dict(target=str(self.pid),birth=str(target['birth']),provider=provider,sidecar=sidecar)
        ids={self.pid,runtime_pid,provider,sidecar}
        require(len(ids)==4 and all(type(x) is int and x>0 for x in ids) and audit.text(runtime_id) and
                type(target['birth']) is int and target['birth']>0,'进程身份不独立')
        self.next=1
        self.windows={}
        self.snapshots=set()
        self.calls=set()
        self.last=0

    def accept(self,n,request,guard,rpc,sent,received,cli,*,snapshot=None,extra=None):
        expected,self.next=self.next,None
        require(type(n) is int and n==expected and 1<=n<=26,'通道已封闭、重复握手或跳帧')
        frame=FRAMES[n-1]
        eq=self.audit.eq
        call=cli['id']
        times=rpc['runtime_received'],sent['provider_sent'],received['provider_received']
        require(all(type(v) is int for v in times) and self.last<times[0]<=times[1]<=times[2] and
                self.audit.text(call) and call not in self.calls and cli['_meta']['runtimeId']==self.runtime
                and cli['ok'] is True and not cli.get('error') and eq(rpc,dict(runtime_received=times[0],
                runtimePid=self.server,cliId=call,method=frame.method)) and
                eq(sent,dict(self.members,provider_sent=times[1])) and eq(received,dict(self.members,provider_received=times[2])),
                '调用标识、运行时、侧车或收发时钟不符')
        if n==1:
            require(eq(request,dict(tool='handshake',requestId=1)) and guard=={} and snapshot is None and extra is None,
                    '不是唯一无参握手')
        else:
            hwnd=request['windowId']
            if frame.role not in self.windows:
                require(self.audit.integer(hwnd) and hwnd not in self.windows.values(),'窗口缺失或复用')
                self.windows[frame.role]=hwnd
            require(hwnd==self.windows[frame.role] and self.audit.text(snapshot) and snapshot not in self.snapshots and
                    cli['result']['snapshot']['id']==snapshot,'窗口换代、缺少或复用快照')
            self.snapshots.add(snapshot)
            expected=dict(requestId=n,tool=frame.tool,windowId=hwnd,app='pid:'+str(self.pid),
                          noScreenshot=not frame.image,restoreWindow=False)
            if n in READS:
                require(extra is None,'双读混入动作参数')
                extra={}
            else:
                keys={'x','y'} if n==3 else {'key'} if frame.tool=='press_key' else {'element','value'} if frame.tool=='set_value' else {'element'}
                require(type(extra) is dict and set(extra)==keys,'动作参数不符')
                expected.update(windowBounds=None,**extra)
                if frame.tool=='click':
                    expected.update(mouse_button='left',click_count=1)
                if 'key' in keys:
                    require(extra['key']==frame.argument,'错误按键')
                if 'value' in keys:
                    require(extra['value']==frame.argument,'错误移动量')
                if 'element' in keys:
                    require(extra['element']['automationId']==frame.path and extra['element']['isDisabled'] is False
                            and (frame.tool!='click' or extra['element']['name']==frame.argument),'元素不属于本阶段')
            require(eq(request,expected) and eq(guard,dict(self.common,frame=n,phase=frame.label,hwnd=hwnd,
                    main=self.windows['main'],control=self.windows.get('panel',0),**extra)),'原请求与本帧守卫不符')
        self.calls.add(call)
        self.last=times[-1]
        self.next=n+1

    def finish(self,handles):
        end,self.next=self.next,None
        require(end==27 and len(self.snapshots)==25 and len(self.calls)==26 and
                {k:str(v) for k,v in self.windows.items()}==handles,'连续通道不完整或不是本宿主的窗口')


def receipt(audit, n, before, result, req, reply, cli, runtime, qt):
    """result 只能来自同一动作紧邻的 compare 结果，不能从图片或前一个动作中取索引。"""
    require(type(n) is int and n in ACTIONS and set(result)=={'xy','extra'},'缺少动作前独立读取')
    step=FRAMES[n-1]
    pid=before['app']['pid']
    expected=dict(requestId=n,app='pid:'+str(pid),windowId=before['windowId'],tool=step.tool,windowBounds=None,
                  noScreenshot=True,restoreWindow=False,**result['extra'])
    if step.tool=='click':
        expected.update(click_count=1,mouse_button='left')
    require(audit.eq(req,expected),'动作不是本次独立读取的目标')
    tree=cli['result']['snapshot']
    native=reply['snapshot']
    app=dict(name=BUNDLE,bundleId=BUNDLE,pid=pid)
    require(audit.eq(tree['app'],app) and audit.eq(native['app'],dict(app,bundleIdentifier=BUNDLE)) and
            native['truncation']['truncated'] is False and native['truncation']['maxDepthReached'] is False and
            native['coordinateSpace']==tree['coordinateSpace']=='window' and
            audit.eq(before['windowBounds'],native['windowBounds']),'动作回执的进程、整树或窗口位置改变')
    if n==3:
        action=dict(path='synthetic',actionName=None,fallbackReason='actionUnsupported',delivery='foreground')
        normalized=dict(action,verification=dict(state='unverified',reason='synthetic_input'))
    elif step.tool=='press_key':
        action=normalized=dict(path='synthetic',actionName='pressKey',fallbackReason=None,delivery='foreground',
                               verification=dict(state='unverified',reason='synthetic_input'))
    elif step.tool=='set_value':
        action=dict(path='accessibility',actionName='setValue',fallbackReason=None,delivery='foreground')
        normalized=dict(action,verification=dict(state='verified',property='value'))
    else:
        action=dict(path='accessibility',actionName='primaryAction',fallbackReason=None,delivery='foreground')
        normalized=dict(action,verification=dict(state='unverified',reason='accessibility_action_unasserted'))
    check_response(audit,before,reply,cli,runtime,n,action,normalized)
    items=native['elements']
    if n==3:
        panels=[e['value'] for e in items if e['automationId']==PANEL]
        require(len(items)==108 and len(panels)==1 and sha256(panels[0].encode()).hexdigest()==TRACK,'选线面板不是目标 FT')
    elif n in (5,7):
        path='QApplication.mainWindow.QMenuBar.QAction.menu.M' if n==5 else 'QApplication.moveTrackDialog'
        matches=[e for e in items if e['automationId']==path]
        require(len(items)==(113 if n==5 else 121) and len(matches)==1 and matches[0]['isDisabled'] is False and
                matches[0]['className']==('QMenu' if n==5 else 'QDialog') and
                matches[0]['nativeWindowHandle']==int(qt['other']) and int(qt['other'])!=before['windowId'],
                'M/T 原主窗回执中没有本次弹出窗口')
    elif n in (9,11,13):
        old=fields(before,dict(qt,x='20' if n!=9 else '0',y='0'))
        new=fields(native,qt)
        require(all(old[k]['runtimeId']==new[k]['runtimeId'] for k in old),'字段写入或 Tab 导致字段换代')
    else:
        require(audit.eq(native,dict(before,snapshotId=native['snapshotId'])),'点击回执不是原框的新完整树')
