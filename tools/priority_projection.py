"""只读比较开发版主窗与 Qt 见证。调用者须先核原件、父进程、双轮时限和原等待。
不生成操作目标、凭据或正式客户端回执。
"""
from h2_candidate import require
from h2_ownership import same
from priority_uia import STATE_CASES
from priority_uia_fields import DOCK, MAIN, exact, inside, runtime, window


def match_runtime(tree, widget):
    uid = widget['id']
    require(type(uid) is int and 2**31 <= uid < 2**32, 'Qt 控件身份不符')
    expected = (42, tree['hwnd'], 4, uid-2**32)
    matches = [node for node in tree['nodes'] if runtime(node['runtime']) == expected]
    require(len(matches) == 1, '控件没有唯一的跨进程身份')
    node = matches[0]
    inside(node['rect'], tree['nodes'][0]['rect'])
    exact(node, hwnd=0, rect=widget['rect'], enabled=widget['enabled'], focus=widget['focus'], offscreen=False)
    return node


def compare_state(data, qt, slot, pins):
    mode = slot.name
    require(mode in STATE_CASES and data['same'] is True and len(data['rounds'])==2
            and same(*data['rounds']), '场景不符或双轮发生变化')
    frame = qt['canvas']
    projection = frame['projection']
    fields = projection['fields']
    view = data['rounds'][0]
    tree, = view['windows']
    native, = data['native']['windows']
    hwnd = int(qt['ready']['main'])
    exact(data['native'], front=hwnd, focus=hwnd)
    title = 'B.PCB · 工作副本 · 可另存为 · PT Renew'
    exact(frame, hwnd=str(hwnd), title=title, revision=2, dirty=False, undo=False, redo=False, focus='boardCanvas')
    exact(qt['ready'], front=str(hwnd), title=title, pid=data['pid'], thread=data['thread'])
    gaps = set()
    window(native, tree, hwnd, 0, title, MAIN, 'pt::MainWindow', False, True, gaps)
    require(not gaps, '当前主窗口投影存在冲突')
    require(set(fields)=={'boardCanvas','fileInfoText','netlistStatus','netlistDetails','netlistSearch',
                          'netlistOpen','copperAnalyze','netlistClear'}, '目标字段集合不符')
    nodes = {key:match_runtime(tree,field) for key,field in fields.items()}
    for node in nodes.values():
        require(sum(n['id']==node['id'] for n in tree['nodes'])==1, '完整控件 ID 重复')
    canvas = nodes['boardCanvas']
    exact(canvas, id=MAIN+'.boardCanvas', name='板图工作区', type=50026, focus=True, enabled=True,
          value='', legacyValue='', help='', **{'class':'pt::BoardCanvas'})
    require(runtime(view['focus'])==runtime(view['after'])==runtime(canvas['runtime']), '实际焦点未指向画布')
    narrow = mode=='uia-state-narrow'
    require(canvas['rect'][2]-canvas['rect'][0]==(402 if narrow else 742), '画布宽度不符')
    notice = '当前工作副本 · 5 个图元 · 可另存为新 PCB'+('\n' if narrow else ' · ')+'轮廓近似，不可用于生产输出'
    exact(projection, notice=notice, revision=2, board=pins['B.PCB'])
    for key,identifier in [('fileInfoText',MAIN+'.fileInfoDock.QWidget.fileInfoText'),
                           ('netlistDetails',DOCK+'QSplitter.netlistDetails'), ('netlistSearch',DOCK+'netlistSearch')]:
        readonly = key!='netlistSearch'
        value = fields[key]['text']
        exact(nodes[key], id=identifier, type=50004, readOnly=readonly, value=value, legacyValue=value,
              enabled=True, focus=False, **{'class':'QPlainTextEdit' if readonly else 'QLineEdit'})
    info = nodes['fileInfoText']['value']
    require(info==frame['file'] and '文件：'+(slot/'B.PCB').as_posix()+'\n' in info
            and '原输入 SHA-256：\n'+pins['B.PCB']+'\n' in info, '板图来源不符')
    status = nodes['netlistStatus']
    exact(status, id=DOCK+'netlistStatus', type=50020, enabled=True, focus=False, value=None,
          name=fields['netlistStatus']['text'], **{'class':'QLabel'})
    # 当前投影只能区分没有来源、成功映射、失败后保留。先从字段读出结果，再对照本次信号。
    text = status['name']
    mapped = ('外部 NET：'+(slot/'A.NET').as_posix()+'\n网络匹配 1 / 1；唯一映射 2，缺失 0，歧义 0，冲突节点 0。'
              '\n仅引脚归属映射，不是铜线连通性检查。')
    retained = '当前网表、筛选与映射已保留。\n载入失败：第 3 行：网络块缺少 )。\n'+mapped
    empty = '尚无网表。可打开外部 NET；载入含 NETDEF 的板图后自动查看内嵌网络。'
    require(text in (mapped,retained,empty), '网表状态、来源路径或映射不符')
    failed = text==retained
    active = text!=empty
    details = nodes['netlistDetails']['value']
    if active:
        require(details.startswith('网络：GND\n') and '来源摘要：'+pins['A.NET']+'\n' in details, '详情来源不符')
    else:
        require('来源摘要' not in details and '网络：' not in details, '无网表状态冲突')
    exact(nodes['netlistSearch'], value='GND' if failed else '')
    exact(projection, net=pins['A.NET'] if active else '', resolved=2 if active else 0)
    for key,name in [('netlistOpen','打开 NET…'),('copperAnalyze','受限铜层几何分析（非 DRC）'),('netlistClear','移除外部网表')]:
        exact(nodes[key], id=DOCK+key, type=50000, name=name, enabled=(key=='netlistOpen' or active),
              focus=False, **{'class':'QPushButton'})
    require(failed==(mode in ('uia-state-retained','uia-state-narrow')) and active==(failed or mode=='uia-state-loaded'),
            '外部投影与场景不符')
    history = [] if mode=='uia-state-empty' else [True,False] if failed else [True]
    require(same(frame['results'],history), '实际加载信号序列不同')
    return '保留' if failed else '已映射' if active else '无来源'
