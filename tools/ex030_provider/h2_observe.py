"""H2 现场协调器的只读输入：按真实事件前缀取样，不能从窗口标题推断业务已完成。"""
import ctypes as ct
from ctypes import wintypes as w
from pathlib import Path
from hashlib import sha256

from h2_candidate import QT, parse, require, sha
from h2_channel import FRAMES
from h2_dual import HZ, STATUS, check_pulse, phase
from h2_sample import check_windows
from h2_timeline import NAMES, ORDER, check_input_prefix, number
from h2_late_offline import check_token
from audit_h2_geometry import audit_geometry
from p2_continuation import regular
from read_main import input_stamp
from read_route import tick

LAST = {2:'before-move',4:'before-move',6:'before-move',8:'move-shown',10:'move-x',12:'move-x',14:'move-y',
        16:'await-continuation',17:'await-continuation',18:'nested-inspect-return',19:'nested-inspect-return',
        21:'control-ready',22:'control-ready',24:'exit-active',25:'exit-active'}
COUNTS = {2:1,4:4,6:6,8:8,10:8,12:10,14:10}


class Stream:
    """只读宿主已落盘的完整行。保留未完成的尾行，下次从原位置续读。"""
    def __init__(self,path,limit):
        self.path=path
        self.limit=limit
        self.cursor=0
        self.identity=None
        self.hash=sha256()
        self.tail=b''
        self.rows=[]
        self.closed=False

    def update(self,*,final=False):
        require(not self.closed,'日志已封闭')
        self.closed=True
        path=regular(self.path)
        stat=path.stat()
        ident=stat.st_dev,stat.st_ino
        require(self.identity in (None,ident) and self.cursor<=stat.st_size<=self.limit,'日志换代、截短或过大')
        self.identity=ident
        with path.open('rb') as stream:
            stream.seek(self.cursor)
            chunk=stream.read(stat.st_size-self.cursor)
        require(len(chunk)==stat.st_size-self.cursor,'日志未读完整')
        self.cursor=stat.st_size
        self.hash.update(chunk)
        # 最终复读防止同一文件原地改写历史行；短业务日志每次守卫都核完整前缀。
        if final or self.limit<=1024*1024:
            with path.open('rb') as stream:
                require(sha256(stream.read(self.cursor)).digest()==self.hash.digest() and
                        (not final or not stream.read(1)),'已观察的日志内容被改写或结算后继续追加')
        *lines,self.tail=(self.tail+chunk).split(b'\n')
        require(len(self.tail)<65536 and not (final and self.tail),'日志尾行异常')
        for line in lines:
            row=parse(line)
            require(type(row) is dict and (not self.rows or number(row['qpc'])>=number(self.rows[-1]['qpc'])),
                    '日志行或时钟无效')
            self.rows.append(row)
        self.closed=final
        return self.rows


def prefix(events,n,slot,target,thread,start,now,issued,token=None,publication=None):
    phase(n)
    last=NAMES.index(LAST[n])
    require([(e['event'],e['phase']) for e in events]==ORDER[:last+1],'宿主没有停在本步唯一业务阶段')
    audit_geometry(events,complete=False)
    first=events[0]
    require(first['pid']==str(target['pid']) and first['birth']==str(target['birth']) and
            first['platform']=='windows' and first['case']=='external' and first['offscreen_driver'] is False,
            '不是本次外部宿主')
    modules={Path(e['path']).resolve(strict=True) for e in events[1:5]}
    require(modules=={(QT/p).resolve(strict=True) for p in ('bin/Qt6Core.dll','bin/Qt6Gui.dll',
            'bin/Qt6Widgets.dll','plugins/platforms/qwindows.dll')},'宿主 Qt 或平台模块不是核定批次')
    qpc=[number(e['qpc']) for e in events]
    require(start<=qpc[0]<start+300*HZ and qpc==sorted(qpc) and qpc[-1]<=now<start+(1080 if n<21 else 1500)*HZ
            and all(e['thread']==thread for e in events),'事件线程、时钟或截止不符')
    r={e['event']:e for e in events}
    t={k:number(v['qpc']) for k,v in r.items()}
    main=r['before-move']['main']
    require(number(main) and all(e['main']==main for e in events[5:]) and
            Path(r['before-move']['state']['path'])==slot/'A.PCB','主窗换代或不是本槽 A')
    handles=dict(main=main)
    for key,event in [('move','move-shown'),('business','discard-active'),('panel','control-shown'),('exit','exit-active')]:
        if event in r:
            handles[key]=r[event]['control' if key=='panel' else 'hwnd']
    require(len({number(v) for v in handles.values()})==len(handles),'前缀复用旧窗口')
    for i,e in enumerate(events):
        visible=i>=NAMES.index('control-shown')
        box='0'
        if NAMES.index('discard-active')<=i<NAMES.index('business-destroyed'):
            box=handles['business']
        elif i>=NAMES.index('exit-active'):
            box=handles['exit']
        require(e['box']==box and e['control']==(handles['panel'] if visible else '0') and
                e['control_visible'] is visible and e['control_shows']==int(visible),'模态框或控制窗提前、换代或消失')
        if NAMES.index('move-shown')<=i<NAMES.index('move-destroyed')+1:
            require(e['hwnd']==handles['move'],'不是原移动框')
    for frame,event in [(7,'move-command'),(9,'move-x'),(13,'move-y'),(15,'move-pressed'),
                        (20,'outer-choice-observed'),(23,'finish-pressed')]:
        if event in t:
            require(frame in issued and start<=issued[frame]<=t[event],'产品信号早于相应动作')
    if n>=8:
        require(r['move-command']['command']=='move.track','非移动命令')
    if n>=10:
        require(r['move-x']['value']=='20','横向位移错误')
    if n>=14:
        require(r['move-y']['value']=='15','纵向位移错误')
    if n>=16:
        check_token(token,target)
        require(Path(r['request']['path'])==slot/'B.PCB' and r['request']['request']=='B-discard'
                and r['request']['with_net'] is False and r['watcher-created']['watcher'] not in ('0',''),
                '提交后没有唯一自动请求 B')
        if n<18:
            require(publication is None and now<t['await-continuation']+120*HZ,'事先续行或原框过期')
        else:
            require(publication and t['await-continuation']<=publication[0]<=publication[1]<=now and
                    publication[0]<=t['continuation-consumed']<t['await-continuation']+120*HZ and
                    r['continuation-consumed']['sha256']==sha(token) and Path(r['nested-inspect-start']['path'])==slot/'C.PCB'
                    and r['nested-inspect-return']['returned'] is False and r['nested-inspect-return']['same_modal'] is True,
                    '声明未原样消费或 C 没有在原框内拒绝')
    if n>=21:
        require(r['outer-choice-observed']['destructive'] is True and r['business-result']['ok'] is True and
                r['business-result']['reason']=='discard-verified' and t['business-result']<start+1080*HZ and
                r['watcher-created']['watcher']==r['watcher-finished-observed']['watcher']==r['watcher-destroyed']['watcher']
                and r['control-shown']['status']==STATUS and r['control-shown']['proceed_enabled'] is False and
                r['control-ready']['focus']=='正常收尾' and t['control-ready']-t['business-destroyed']<15_000_000,
                '异步回收、自然转焦或业务后验不足')
    if n>=24:
        require(r['stop']['reason']=='user-stop' and r['stop']['code']==0 and r['pre-close']['attempt']==1
                and r['exit-active']['object']!=r['discard-active']['object'],'收尾非唯一或退场复用原对象')
    for event in ('before-move','dirty-from-move','discard-active','nested-inspect-return','post-drain',
                  'business-result','stop','pre-close','exit-active'):
        if event in r:
            state=r[event] if event=='dirty-from-move' else r[event]['state']
            require(state['board_signals']==state['net_signals']==0 and state['has_net'] is False and
                    state['watchers']==int(event in ('discard-active','nested-inspect-return')),'错误的文档或载入信号')
            if event in ('stop','pre-close','exit-active'):
                require(state==r['business-result']['state'],'退场期间 A 或历史变化')
    return handles,t


def original_focus(native,thread):
    from h2_native import ThreadWindows
    user=native.load()
    query=user.GetGUIThreadInfo
    query.argtypes=[w.DWORD,ct.POINTER(ThreadWindows)]
    query.restype=w.BOOL
    info=ThreadWindows(cbSize=ct.sizeof(ThreadWindows))
    start=tick()
    front=user.GetForegroundWindow() or 0
    ok=query(thread,ct.byref(info))
    after=user.GetForegroundWindow() or 0
    return dict(start=start,end=tick(),ok=bool(ok),thread=thread,front=front,after=after,
                active=info.active or 0,focus=info.focus or 0)


def observe(audit,n,native,target,thread,stamp,row,handles):
    """仅在外层完成进程、输入桌面和授权守卫后调用。不激活、不向窗口发送消息。"""
    phase(n)
    hwnd=number(handles[FRAMES[n-1].role])
    require(input_stamp()==stamp,'原输入标记改变')
    sample=original_focus(native,thread)
    require(sample['ok'] and all(sample[k]==hwnd for k in ('front','active','focus','after')),'非原线程自然前景')
    check_pulse(n,row,target,thread,hwnd,sample['end'])
    user=native.load()
    user.GetDpiForWindow.argtypes=[w.HWND]
    user.GetDpiForWindow.restype=w.UINT
    ids=[number(handles['main'])]
    if n==6:
        ids.append(number(row['popup']))
    if n>=21:
        ids.append(number(handles['panel']))
    if hwnd not in ids:
        ids.append(hwnd)
    windows,threads,dpi=[],[],[]
    for h in ids:
        pid=w.DWORD()
        tid=user.GetWindowThreadProcessId(h,ct.byref(pid))
        require(tid==thread and pid.value==target['pid'],'窗口归属、进程或线程变化')
        windows.append(native.window(h))
        threads.append(tid)
        dpi.append(user.GetDpiForWindow(h))
    visible=sorted(native.enumerate(target['pid']))
    require(input_stamp()==stamp and native.foreground()==hwnd and native.focus(hwnd)==hwnd,'核对中输入或焦点发生变化')
    state=dict(windows=windows,threads=threads,dpi=dpi,visible=visible,stamp=stamp,hwnd=hwnd,qt=row,
               observed=tick(),front=sample['front'],active=sample['active'],focus=sample['focus'],after_front=sample['after'])
    check_windows(audit,n,state,target,thread)
    return state


def check_prefix_input(rows,n,*,target,thread,handles,issued,xy,latest,now):
    require(rows and rows[-1]==latest and latest['kind']=='sample','最后的完整 Qt 记录不是已核样本')
    count=check_input_prefix(rows,target,thread,handles,issued,xy,until=now+1)
    require(count==COUNTS.get(n,11) and latest['control']==handles.get('panel','0') and
            number(latest['qpc'])<=now,'选线、按键或提交事件与本帧不符')
