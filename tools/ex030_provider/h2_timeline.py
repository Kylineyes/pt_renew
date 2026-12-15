"""独立复核 H2 外部移动、异步回收和退场时序；不产生现场许可或代替实读。"""
from pathlib import Path
import re

from h2_candidate import QT, require, sha
from h2_dual import ACTIONS, HZ, STATUS
from h2_late_offline import check_token
from audit_h2_geometry import audit_geometry

# exit-active 的日志先于 phase 切换，随后三项使用真实外部阶段，不能照搬离屏期望。
GROUPS = [
    ('begin','start qt-module qt-module qt-module qt-module before-move'),
    ('move','move-command move-shown move-x move-y move-pressed move-released move-accepted move-clicked '
            'move-destroyed dirty-from-move after-move'),
    ('discard','request watcher-created discard-active'),
    ('wait','await-continuation continuation-consumed'),
    ('nested','nested-inspect-start nested-geometry nested-inspect-return'),
    ('confirm-result','outer-choice-observed business-destroyed watcher-finished-observed watcher-destroyed '
                      'post-drain business-result'),
    ('verified','control-shown control-ready'),('ready','finish-pressed finish-released stop'),
    ('exit','pre-close exit-active'), ('exit-active','exit-choice exit-destroyed main-closed control-closed'),
    ('closed','final-geometry final')]
ORDER = [(event, phase) for phase, names in GROUPS for event in names.split()]
NAMES = [name for name,_ in ORDER]


def number(value):
    require(type(value) is str and re.fullmatch('[1-9][0-9]{0,18}',value),'非正十进制字符串')
    return int(value)


def check_events(events, *, target, slot, start, thread, declaration, issued, publication, transfer):
    """仅复核完整链。时间一律使用同台 QPC，publication 是原子改名前后的两个值。"""
    require([(r['event'],r['phase']) for r in events]==ORDER,'宿主事件或阶段缺失、重复或乱序')
    audit_geometry(events)
    check_token(declaration,target)
    r={row['event']:row for row in events}
    times=[number(e['qpc']) for e in events]
    t={k:number(v['qpc']) for k,v in r.items()}
    ns=[int(e['ns']) for e in events]
    require(type(start) is int and 0<start<=times[0]<start+300*HZ and times==sorted(times) and ns==sorted(ns)
            and ns[0]>=0 and all(type(e['thread']) is int and e['thread']==thread>0 for e in events)
            and t['business-result']<start+1080*HZ and times[-1]<start+1500*HZ,'起点、线程或阶段截止不符')
    initial=r['start']
    require(initial['pid']==str(target['pid']) and initial['birth']==str(target['birth']) and
            initial['platform']=='windows' and initial['case']=='external' and initial['offscreen_driver'] is False,
            '非本次外部宿主')
    modules={Path(e['path']).resolve(strict=True) for e in events[1:5]}
    require(modules=={(QT/p).resolve(strict=True) for p in ('bin/Qt6Core.dll','bin/Qt6Gui.dll','bin/Qt6Widgets.dll',
            'plugins/platforms/qwindows.dll')},'不属于同批 Windows 模块')
    handles=dict(main=r['before-move']['main'],move=r['move-shown']['hwnd'],business=r['discard-active']['hwnd'],
                 panel=r['control-shown']['control'],exit=r['exit-active']['hwnd'])
    require(len({number(h) for h in handles.values()})==5,'不同阶段共享 HWND')
    for i,e in enumerate(events):
        def reached(name):
            return i>=NAMES.index(name)
        first=reached('discard-active')
        second=reached('exit-active')
        life=int(first)+int(second)
        destroyed=int(reached('business-destroyed'))+int(reached('exit-destroyed'))
        visible=reached('control-shown') and not reached('control-closed')
        main=reached('before-move') and not reached('main-closed')
        box='exit' if second else 'business'
        require(e['main']==(handles['main'] if main else '0') and e['control']==(handles['panel'] if visible else '0')
                and e['control_visible'] is visible and e['control_shows']==int(reached('control-shown'))
                and e['box']==(handles[box] if life>destroyed else '0') and e['lifetime']==life and e['destroyed']==destroyed,
                '窗口出现、换代或销毁顺序不符：'+e['event'])
        if reached('move-shown') and not reached('dirty-from-move'):
            require(e['hwnd']==handles['move'],'移动框中途换代')
    require(r['move-command']['command']=='move.track' and r['move-x']['value']=='20' and r['move-y']['value']=='15',
            '移动命令或字段不符')
    require(Path(r['before-move']['state']['path'])==slot/'A.PCB' and Path(r['request']['path'])==slot/'B.PCB'
            and r['request']['request']=='B-discard' and r['request']['with_net'] is False
            and Path(r['nested-inspect-start']['path'])==slot/'C.PCB','A/B/C 不能仅凭相同摘要区分')
    require(r['continuation-consumed']['sha256']==sha(declaration) and r['nested-inspect-return']['returned'] is False
            and r['nested-inspect-return']['same_modal'] is True and r['outer-choice-observed']['destructive'] is True
            and r['exit-choice']['destructive'] is True and r['business-result']['ok'] is True and
            r['business-result']['reason']=='discard-verified','续行、C 同框拒绝或两次放弃不符')
    require(r['watcher-created']['watcher']==r['watcher-finished-observed']['watcher']==r['watcher-destroyed']['watcher']
            not in ('','0') and r['discard-active']['object']!=r['exit-active']['object'],'观察者或模态对象变化')
    for name in ['before-move','dirty-from-move','discard-active','nested-inspect-return','post-drain',
                 'business-result','stop','pre-close','exit-active','final']:
        state=r[name] if name=='dirty-from-move' else r[name]['state']
        require(all(type(state[k]) is int for k in ('board_signals','net_signals','watchers')) and
                state['board_signals']==state['net_signals']==0 and state['has_net'] is False and
                state['watchers']==int(name in ('discard-active','nested-inspect-return')),'错误载入信号或 B 没有排空')
        if name in ('stop','pre-close','exit-active','final'):
            require(state==r['business-result']['state'],'收尾期间工作副本变化')
    require(r['control-shown']['status']==STATUS and r['control-shown']['proceed_enabled'] is False and
            r['control-ready']['focus']=='正常收尾' and r['stop']['reason']=='user-stop' and r['stop']['code']==0
            and r['pre-close']['attempt']==1 and r['final']['code']==0,'控制窗状态或正常退出不符')
    require(set(issued)==set(ACTIONS) and all(type(v) is int for v in issued.values()) and
            all(issued[a]<issued[b] for a,b in zip(ACTIONS,ACTIONS[1:])),'动作缺失、重复或倒序')
    for n,lo,hi in [(3,'before-move','move-command'),(7,'before-move','move-command'),(9,'move-shown','move-x'),
                    (11,'move-x','move-y'),(13,'move-x','move-y'),(15,'move-y','move-pressed'),
                    (20,'nested-inspect-return','outer-choice-observed'),(23,'control-ready','finish-pressed'),
                    (26,'exit-active','exit-choice')]:
        require(t[lo]<=issued[n]<=t[hi],f'第 {n} 帧不在对应生命周期内')
    before,after=publication
    require(t['await-continuation']<=before<=after<t['await-continuation']+120*HZ and
            before<=t['continuation-consumed']<=issued[20] and after<=issued[20],'续行不在原框有效期')
    end=t['business-destroyed']+15_000_000
    panel=int(handles['panel'])
    require(transfer['thread']==thread and transfer['ok'] is True and
            all(transfer[k]==panel for k in ('front','active','focus','after')) and
            t['control-ready']<=transfer['start']<=transfer['end']<end and transfer['end']<=issued[23] and
            int(r['control-ready']['ns'])-int(r['business-destroyed']['ns'])<1_500_000_000,'自然转焦缺独立原线程复核或超时')
    require(t['final']-t['control-closed']>=41_000_000 and
            int(r['final']['ns'])-int(r['control-closed']['ns'])>=4_100_000_000,'关闭观察不足 4100 ms')
    return handles


def check_input(rows, target, thread, handles, issued, xy):
    """按实际入站事件核对画布与三对键；不把 QWidget 冒泡算作额外入站。"""
    count=check_input_prefix(rows,target,thread,handles,issued,xy)
    require(count==11,'未观察到完整选线、按键与清除选择')


def check_input_prefix(rows,target,thread,handles,issued,xy,*,until=None):
    # 只允许在已知的前缀末端暂缺下一动作。不得拿未来时间替补已发生动作的发出时刻。
    order=['selection','mouse','selection','mouse']+['key']*6+['selection']
    def bound(n):
        if n in issued:
            return issued[n]
        require(type(until) is int and until>0,'缺下一动作的发出时刻')
        return until
    last=0
    counts=dict(mouse=0,keys=0,changes=0)
    i=0
    for seq,row in enumerate(rows,1):
        qpc=number(row['qpc'])
        require(row['seq']==seq and row['thread']==thread and row['pid']==target['pid'] and qpc>=last and
                row['main']==handles['main'],'输入证据断序、异窗或异线程')
        last=qpc
        kind=row['kind']
        if kind!='sample':
            require(i<len(order) and kind==order[i],'意外输入或重复事件')
            i+=1
            if kind=='mouse':
                down=i==2
                require(row['down'] is down and row['button']==1 and row['buttons']==int(down) and row['modifiers']==0
                        and row['source']==0 and row['spontaneous'] is True and row['exact'] is True and
                        (row['px'],row['py'])==xy and 3 in issued and issued[3]<=qpc<bound(5),'画布点击来源、坐标或顺序不符')
                counts['mouse']+=1
            elif kind=='selection':
                selected=i==3
                if i==1:
                    require(qpc<bound(3) and row['modal']==row['popup']=='0','初次清空选择晚于选线或处于模态')
                else:
                    require(issued[3]<=qpc<bound(5) if selected else 15 in issued and issued[15]<=qpc<bound(20),
                            '选择变化与提交不符')
                require(row['selected'] is selected and row['empty'] is not selected,'实际选择与预期不符')
                counts['changes']+=1
            else:
                k=counts['keys']
                n,vk,key=((5,77,77),(7,84,84),(11,9,0x01000001))[k//2]
                routes=[('main',),('main','menu'),('main','menu'),('main','menu','dialog'),('dialog',),('dialog',)]
                require(row['vk']==vk and row['key']==key and row['route'] in routes[k] and row['down'] is (k%2==0)
                        and row['repeat'] is False and row['modifiers']==0 and row['spontaneous'] is True and
                        n in issued and issued[n]<=qpc<bound(n+2),'按键、路由或先后顺序不符')
                counts['keys']+=1
        require(all(type(row[k]) is int and row[k]==v for k,v in counts.items()),'输入计数变化')
    return i
