"""Windows 页签九阶段采样端口和离线回放。仅处理已交接的原进程，不提供可见启动入口。"""
from time import perf_counter_ns

from audit_cli_tab_sampler import match_focus
from audit_cli_uia_fields import FILE, LOADING, NET, ROOT, TAB, inside, nodes, overlaps, rect
from audit_h2_batch import FIELDS, typed
from cli_tab_sampler import STAGES, MODES
from h2_candidate import parse, require, sha
from read_route import tick


LIMIT = 5_000_000  # Windows 性能计数器 10 MHz；Qt 交接开始至结束样本复核必须严格小于 500 ms。
B_HASH = '3677539b31be80cde5f84c7a027909f4b73fcc32494b72c71686949e4ffd9ff2'
NET_KEYS = ('netlistOpen', 'netlistClear', 'netlistSource', 'netlistStatus')
ACTIONS = ('file.open', 'file.save_as', 'file.close')


def box(xywh):
    require(len(xywh)==4 and all(type(x) is int for x in xywh) and min(xywh[2:])>0, 'Qt 矩形无效')
    x,y,w,h = xywh
    return [x,y,x+w,y+h]


def same_node(qt, uia):
    require(qt['visible'] is True and uia['30022'] is False and type(qt['enabled']) is bool
            and uia['30010'] is qt['enabled'] and qt['name']==uia['30005'] and box(qt['rect'])==rect(uia),
            'Qt 和 UIA 名称、启用状态或矩形不一致')


def compare(qt, uia):
    """只处理已校准的 100% 缩放。隐藏页和折叠菜单不能给出肯定证据。"""
    match_focus(qt,uia)
    require(type(qt['scale']) in (float,int) and qt['scale']==1 and set(uia['labels'])==FIELDS
            and 0<len(uia['rows'])<=1024, '未知比例或属性集')
    tree = nodes(uia)
    fields = qt['tree']['fields']
    phase = qt['phase']
    root = tree[0][0]
    index = STAGES.index(phase)
    open_by = 'boardCanvas' if qt['mode']=='letter-b' else 'QMenuBar'
    receivers = ('boardCanvas','menu.F','QMainWindowTabBar','',open_by,'menu.F','',open_by,'menu.F')
    require(qt['mode'] in MODES and qt['receiver']==receivers[index] and qt['query']==''
            and all(type(qt[k]) is int for k in ('revision','commands','boards','nets','shows'))
            and qt['nets']==int(qt['mode']=='net' and index>=4) and qt['shows']==1+int(index>=4)+int(index>=7),
            '输入接收者、搜索框、菜单或网表事件不符')

    def one(path,role,parent,name=None):
        hits = [(r,p) for r,p in tree if r['30011']==ROOT+path and r['30003']==role
                and (name is None or name==r['30005'])]
        require(len(hits)==1 and hits[0][1] is parent, '节点层级或唯一性错误：'+path)
        return hits[0][0]

    same_node(fields['mainWindow'],root)
    status = one('.QStatusBar',50017,root)
    same_node(fields['status'],status)
    info_dock = one('.fileInfoDock',50033,root)
    info_panel = one('.fileInfoDock.QWidget',50026,info_dock)
    info = one('.fileInfoDock.QWidget.fileInfoText',50004,info_panel)
    same_node(fields['fileInfoText'],info)
    text = info['30045']
    require(info['30043'] is True and text==fields['fileInfoText']['text'] and inside(info,root)
            and inside(status,root), '文件信息不一致')
    loaded = phase in ('post-b','settled')
    loading = phase=='loading'
    require(qt['revision']==(1 if loading else 3 if loaded else 2) and qt['commands']==int(not loading)
            and qt['boards']==int(loaded) and (status['30005']==LOADING)==loading, '业务次序或状态提示错误')
    if loaded:
        require(text.startswith('当前工作副本：未修改或与最近另存为一致\n工作修订：3\n当前图元：2；走线：2\n')
                and text.count('工作修订：')==text.count('\n文件：')==1
                and '/B.PCB\n格式：PCB FILE 4\n原输入大小：62 字节\n原输入 SHA-256：\n'+B_HASH+'\n' in text,
                'B 修订、路径或摘要不符')
    else:
        require(text.startswith('尚未打开文件。\n') and '工作修订：' not in text, '缺空板提示')

    entry = one('.QMenuBar.QAction',50011,one('.QMenuBar',50010,root),'文件(F)')
    require(type(entry['30070']) is int and entry['30070']==int(qt['popup']), '展开状态不符')
    popup = None
    if qt['popup']:
        popup = one(FILE,50009,entry)
        require(box(qt['popupRect'])==rect(popup) and popup['30022'] is False, '弹窗几何不一致')
        for name, enabled in zip(ACTIONS,(not loading,loaded,loading or loaded),strict=True):
            item = one(FILE+'.'+name,50011,popup)
            same_node(fields[name],item)
            require(item['30010'] is enabled and inside(item,popup), '菜单动作不符')
    else:
        require('popupRect' not in qt and not any(r['30011'].startswith(ROOT+FILE) for r,_ in tree),
                '折叠文件菜单仍有弹窗或子项')

    tabs = [(r,p) for r,p in tree if r['30011']==ROOT+'.QMainWindowTabBar' and r['30003']==50019 and r['30005']==TAB]
    require(len(tabs)==1, '缺少唯一网表页签')
    tab,group = tabs[0]
    require(group and group['30003']==50018 and group['depth']==1 and inside(tab,group) and inside(group,root)
            and tab['30022'] is False and group['30022'] is False, '页签组不在主窗')
    siblings = [r for r,p in tree if p is group and r['30003']==50019]
    selected = [r['30005'] for r in siblings if r['30079'] is True]
    active = phase not in ('loading','empty')
    require([r['30005'] for r in siblings]==['图层显隐','元件检索与定位（只读）',TAB]
            and all(r['30036'] is True and type(r['30079']) is bool for r in siblings)
            and selected==qt['selected']==[qt['current']]==[TAB if active else '图层显隐'], '页签选中状态不符')
    if not active:
        return {'net':'未知','overlap':[]}
    dock = one('.netlistDock',50033,root,TAB)
    panel = one('.netlistDock.QWidget',50026,dock)
    require(inside(dock,root) and inside(panel,dock) and box(qt['dock'])==rect(dock)
            and dock['30022'] is False and panel['30022'] is False, '停靠区不符')
    net = {}
    covered = []
    for name,role in zip(NET_KEYS,(50000,50000,50003,50020),strict=True):
        item = net[name] = one(NET+name,role,panel)
        same_node(fields[name],item)
        require(inside(item,panel), '网表控件越界')
        if popup and overlaps(item,popup):
            covered.append(name)
    external = qt['mode']=='net' and phase in ('pre-b','dismissed','dismissed-settled')
    source = net['netlistSource']
    label = net['netlistStatus']['30005']
    require(source['30043'] is True and source['30045']==fields['netlistSource']['value']
            and qt['net'] is external and net['netlistClear']['30010'] is external
            and net['netlistOpen']['30010'] is True, '网表来源或按钮状态错误')
    if external:
        require(source['30045']=='外部 NET（不与板内自动合并）' and '/A.NET\n' in label, '外部 NET 反例丢失')
    else:
        require(source['30045']=='尚无网络来源' and label.startswith('尚无网表。'), '网表不为空')
    # 菜单重叠时只报告风险，不拼接前后帧补证，也不声称已看到无网表。
    return {'net':'未知' if covered else '外部' if external else '空', 'overlap':covered}


def packet(qt, raw, identity, seq):
    require(type(seq) is int and 1<=seq<=len(STAGES) and qt['phase']==STAGES[seq-1]
            and type(identity['pid']) is int and identity['pid']>0 and type(identity['birth']) is int and identity['birth']>0
            and type(qt['seq']) is int and qt['seq']==seq and qt['platform']=='windows'
            and qt['mode'] in MODES and identity['args']==[qt['mode']] and qt['tree']['pid']==identity['pid']
            and qt['birth']==str(identity['birth']) and type(qt['thread']) is int and qt['thread']>0
            and qt['main']==str(int(qt['main'])) and int(qt['main'])>0, '非原目标、阶段或窗口')
    return f"{qt['phase']}:{identity['pid']}:{identity['birth']}:{qt['main']}:{qt['thread']}:{sha(raw)}\n".encode('ascii')


def decision(raw, response, reader):
    qt, uia = parse(raw),parse(response)
    require(reader['args']==[qt['phase'],'batch'] and type(uia['reader']) is int and uia['reader']>0
            and reader['pid']==uia['reader'] and reader['pid']!=uia['pid'] and uia['query'] is True
            and uia['qt']==sha(raw) and type(reader['wait']) is int and reader['wait']==0
            and reader['eof'] is True and reader['forced'] is False and reader['extra']==0
            and reader['wait_handle']==reader['handle'] and reader['wait_object']==reader['object']
            and 'close_error' not in reader, '缺原始读端等待、EOF 或原行绑定')
    observation = compare(qt,uia)
    require(not observation['overlap'], '网表项与菜单相交，保留样本但不续行')
    return f"uia:{qt['seq']}:{sha(raw)}:{sha(response)}\n".encode('ascii')


def check_end(raw,response,final,clock):
    qt, uia, end = map(parse,(raw,response,final))
    require(end.get('ack')==sha(raw) and end['uia']==sha(response) and type(end['seq']) is int and end['seq']==qt['seq']
            and end['focus']==qt['focus'] and typed(end['after'])==typed(qt['tree']), '双摘要回执或结束投影不符')
    times = [int(qt['qpc']),clock['sent'],uia['begin'],uia['finish'],clock['joined'],clock['approved'],
             int(end['qpc']),clock['verified']]
    require(all(type(t) is int and t>0 for t in times) and times==sorted(times) and times[-1]-times[0]<LIMIT
            and type(end['ms']) is int and 0<=end['ms']<500, '交接计时越界')


def receive(child,expires):
    # Child.receive 使用纳秒绝对时钟；保留原始 QPC 起点，不能每一段重新获得 500 ms。
    remaining = expires-tick()
    require(remaining>0,'采样截止')
    return child.receive(perf_counter_ns()+remaining*100)


def exchange(target, readers, folder):
    """消费已就绪的专用 Child 实例。没有进程创建、现场放行、替补或重发入口。"""
    require(tuple(readers)==STAGES and len({c.log['pid'] for c in readers.values()})==len(STAGES), '缺原九读端')
    original = None
    for seq,stage in enumerate(STAGES,1):
        raw = target.receive(perf_counter_ns()+4_000_000_000)
        qt = parse(raw)
        expires = int(qt['qpc'])+LIMIT
        current = (qt['main'],qt['thread'],qt['tree']['root'])
        require(original in (None,current),'主窗或线程变化')
        original = current
        child = readers[stage]
        message = packet(qt,raw,target.log,seq)
        clock = child.log['clock'] = dict(sent=tick())
        require(int(qt['qpc'])<=clock['sent']<expires and child.log['args']==[stage,'batch'], '阶段或起点错误')
        child.send(message)
        response = receive(child,expires)
        child.finish()
        clock['joined'] = tick()
        require(clock['joined']<expires and (folder/(stage+'.err')).stat().st_size==0, '读端迟退或错误流非空')
        ack = decision(raw,response,child.log)
        clock['approved'] = tick()
        require(clock['sent']<=parse(response)['begin']<=parse(response)['finish']<=clock['joined']
                and clock['approved']<expires, '读端时序不符')
        target.send(ack)
        final = receive(target,expires)
        clock['verified'] = tick()
        check_end(raw,response,final,clock)
        clock['verified'] = tick()
        require(clock['verified']<expires, '结束复核迟到')
