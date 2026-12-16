"""离线解释已核验的开发版冷读投影。只列出字段冲突，不生成窗口操作或放行凭据。"""
import json


MAIN = 'QApplication.mainWindow'
DOCK = MAIN + '.netlistDock.QWidget.'
DIALOG = 'QApplication.discardChangesDialog'
BUTTON = DIALOG + '.qt_msgbox_buttonbox.QPushButton'
QT_CLASS = 'Qt6120QWindowIcon'


def check(condition, reason):
    if not condition:
        raise ValueError(reason)


def exact(row, **fields):
    for key, value in fields.items():
        check(key in row and type(row[key]) is type(value) and row[key] == value, f'字段不符：{key}')


def inside(rect, bounds):
    for box in (rect, bounds):
        check(isinstance(box, list) and len(box) == 4 and all(type(x) is int for x in box), '物理矩形未知')
    check(bounds[0] <= rect[0] < rect[2] <= bounds[2] and bounds[1] <= rect[1] < rect[3] <= bounds[3],
          '物理矩形越界或为空')


def runtime(parts):
    check(isinstance(parts, list) and 0 < len(parts) <= 64 and all(type(x) is int for x in parts),
          'RuntimeId 缺失或类型不符')
    return tuple(parts)


def visible(row, label, conflicts):
    value = row['offscreen']
    if value is None:
        conflicts.add(label + '可见性未知')
    else:
        check(value is False, label + '不在屏幕内')


def window(native, tree, hwnd, owner, title, identifier, cls, shell, active, conflicts):
    exact(native, hwnd=hwnd, owner=owner, name=title, dpi=96, enabled=active,
          **{'class': '#32770' if shell else QT_CLASS})
    exact(tree, hwnd=hwnd)
    nodes = tree['nodes']
    check(type(tree['count']) is int and 0 < len(nodes) <= tree['count'] <= (256 if shell else 2048)
          and type(tree['depth']) is int and 0 < tree['depth'] <= (8 if shell else 16), '树大小或深度不符')
    check(len({runtime(n['runtime']) for n in nodes}) == len(nodes), '同一窗口投影有重复 RuntimeId')
    root = nodes[0]
    exact(root, hwnd=hwnd, name=title, depth=0, id=identifier, type=50032, modal=bool(owner), **{'class': cls})
    check(runtime(root['runtime']) == (42, hwnd), '窗口 RuntimeId 不符')
    check(all(type(n['depth']) is int and 0 < n['depth'] <= tree['depth'] for n in nodes[1:]), '子节点深度异常')
    inside(root['rect'], native['rect'])
    visible(root, '窗口根', conflicts)
    # Legacy 不可用位是独立对照，不能拿它替代 IsEnabled。
    check(type(root['state']) is int and root['state'] >= 0 and bool(root['state'] & 1) != active,
          '窗口 Legacy 不可用位与原生窗口不符')
    check(type(root['enabled']) is bool, '根启用状态未知')
    if root['enabled'] != active:
        check(not active, '前景窗口未启用')
        conflicts.add('主窗启用状态冲突')


def control(tree, identifier, cls, name, kind, conflicts, *, enabled=True, shared=False):
    candidates = [n for n in tree['nodes'][1:] if n['id'] == identifier and (not shared or n['name'] == name)]
    check(len(candidates) == 1, f'控件缺失或重复：{name}')
    node = candidates[0]
    exact(node, type=kind, name=name, enabled=enabled, **{'class': cls})
    inside(node['rect'], tree['nodes'][0]['rect'])
    visible(node, name, conflicts)
    state = node['state']
    check(type(node['focus']) is bool, '控件焦点未知')
    if state is None:
        conflicts.add(name + '状态未知')
    else:
        check(type(state) is int and 0 <= state <= 0xffffffff and bool(state & 1) != enabled
              and bool(state & 4) == node['focus'] and not state & 0x18000, '控件 Legacy 状态冲突')
    if cls in ('Edit', 'Button'):
        check(type(node['hwnd']) is int and node['hwnd'] > 0 and runtime(node['runtime']) == (42, node['hwnd']),
              '原生子控件身份不符')
    else:
        exact(node, hwnd=0)
        check(runtime(node['runtime'])[:3] == (42, tree['hwnd'], 4), 'Qt 子控件不属于当前窗口')
    return node


def modal_focus(tree, conflicts, *, tab=False):
    # Qt 读端还报告一个标题栏关闭按钮，不能混作正文按钮，也不能静默忽略额外按钮。
    nodes = tree['nodes'][1:]
    system = [n for n in nodes if n['id'] is None]
    check(len(nodes) == 3 and len(system) == 1, '放弃框按钮集合不符')
    exact(system[0], name='关闭', type=50000, state=0, focus=False, **{'class': None})
    discard, cancel = [control(tree, BUTTON, 'QPushButton', name, 50000, conflicts, shared=True)
                       for name in ('放弃更改', '取消')]
    states = [b['state'] for b in (discard, cancel)]
    if None in states:
        conflicts.add('默认位未知')
    elif [bool(s & 0x100) for s in states] != [False, True]:
        conflicts.add('未证实唯一默认取消')
    check(discard['focus'] is tab and cancel['focus'] is not tab, '两个正文按钮的焦点与场景不符')
    if tab:
        conflicts.add('焦点已移至放弃更改')
    return discard if tab else cancel


def field_conflicts(mode, data, ready):
    """调用方先核原件、许可归属、进程、时间和原等待。空集合也不代表允许输入。"""
    check(len(data['rounds']) == 2, '缺少完整双轮投影')
    first, second = data['rounds']
    # JSON 严格区分 false、0 和 null；两轮投影不允许发生类型漂移。
    check(data['same'] is True and json.dumps(first, sort_keys=True) == json.dumps(second, sort_keys=True),
          '双轮投影不一致')
    return _projection(mode, data, ready, first)


def interrupted_net(data, ready):
    """只核失败原件中的单轮身份，不返回双轮冲突集或任何可用结论。"""
    check(data.get('interrupted') is True and len(data['rounds']) == 1 and 'same' not in data, '不是中断单轮')
    exact(ready, pid=data['pid'], thread=data['thread'])
    _projection('native-uia-net', data, ready, data['rounds'][0])


def _projection(mode, data, ready, first):
    dirty = mode in ('uia-dirty', 'uia-tab')
    shell = mode == 'native-uia-net'
    check(dirty or shell or mode == 'uia-main', '未知的冷读场景')
    focus = runtime(first['focus'])
    check(focus == runtime(first['after']), '焦点发生变化')
    native = data['native']
    windows, trees = native['windows'], first['windows']
    main, front = int(ready['main']), int(ready['front'])
    check(main > 0 and front > 0 and (main != front) == (dirty or shell)
          and len(windows) == len(trees) == (2 if dirty or shell else 1), '前景或窗口数量不符')
    exact(native, front=front, focus=ready['edit'] if shell else front)
    title = 'B.PCB' + (' * 已修改' if dirty else '') + ' · 工作副本 · 可另存为 · PT Renew'
    exact(ready, title=title)
    conflicts = set()
    window(windows[0], trees[0], main, 0, title, MAIN, 'pt::MainWindow', False, main == front, conflicts)
    target = control(trees[0], MAIN + '.boardCanvas', 'pt::BoardCanvas', '板图工作区', 50026, conflicts)
    control(trees[0], DOCK + 'netlistOpen', 'QPushButton', '打开 NET…', 50000, conflicts)
    control(trees[0], DOCK + 'copperAnalyze', 'QPushButton', '受限铜层几何分析（非 DRC）', 50000,
            conflicts, enabled=False)
    if dirty:
        window(windows[1], trees[1], front, main, '放弃工作副本更改？', DIALOG, 'QMessageBox', False, True, conflicts)
        target = modal_focus(trees[1], conflicts, tab=mode == 'uia-tab')
    elif shell:
        title = '只读载入 Protel 网表'
        exact(ready, dialogTitle=title, cancel='取消')
        window(windows[1], trees[1], front, main, title, None, '#32770', True, True, conflicts)
        check(len(trees[1]['nodes']) == 4, '原生文件框投影集合不符')
        target = control(trees[1], '1148', 'Edit', '文件名(N):', 50004, conflicts)
        exact(target, value='', readOnly=False, hwnd=native['focus'])
        control(trees[1], '1', 'Button', '打开(O)', 50000, conflicts)
        control(trees[1], '2', 'Button', '取消', 50000, conflicts)
    check(target['focus'] is True and runtime(target['runtime']) == focus, '焦点未指向本场景唯一目标')
    return frozenset(conflicts)


def witness_conflicts(mode, data, qt, samples, *, refresh=False):
    """调用方先核原件和读端原等待。在线取样以刷新事件封口，事后仍须核目标原等待。"""
    ready = qt['ready']
    conflicts = field_conflicts(mode, data, ready)
    check(mode != 'uia-main', '见证仅适用于模态场景')
    exact(ready, pid=data['pid'], thread=data['thread'])
    front = int(ready['front'])
    modal = data['rounds'][0]['windows'][1]
    for node in modal['nodes']:
        # 核对即时与缓存两种严格读取。系统补值只留作对照，不用它修补未知字段。
        exact(node, currentState=node['state'], currentOffscreen=node['offscreen'])
        check(node['fallbackOffscreen'] is False, '系统补值对照与本批原件不同')
    if mode == 'native-uia-net':
        check(not samples, '原生文件框混入 Qt 按钮采样')
        edit, = [n for n in modal['nodes'] if n['id'] == '1148']
        native = data['native']['visibility']
        inside(native['rect'], modal['nodes'][0]['rect'])
        exact(native, edit=edit['hwnd'], rect=edit['rect'], visible=True, centerHit=True, minimized=False)
        return conflicts

    frame = qt['dialog']
    tab = mode == 'uia-tab'
    exact(frame, hwnd=ready['front'], pid=ready['pid'], title=modal['nodes'][0]['name'],
          focusIsDefault=not tab, **{'default': '取消'})
    buttons = frame['buttons']
    check(len(buttons) == 2 and len(samples) == 4, '按钮或采样数量不符')
    for name in ('取消', '放弃更改'):
        button, = [b for b in buttons if b['name'] == name]
        external, = [n for n in modal['nodes'] if n['id'] == BUTTON and n['name'] == name]
        effective = (name == '取消') != tab
        exact(button, reject=name == '取消', effective=effective, focus=effective,
              accessibleDefault=effective, accessibleFocus=effective, rect=external['rect'])
        inside(button['rect'], modal['nodes'][0]['rect'])
        exact(external, focus=effective)
        # 仅对本版本的 Qt 按钮验证这一对应关系，不按尾号跨窗查找。
        uid = button['id']
        check(type(uid) is int and 2**31 <= uid < 2**32 and
              runtime(external['runtime']) == (42, front, 4, uid - 2**32), 'Qt 与 UIA 的按钮身份不一致')
    end_phase = 'refresh' if refresh else 'observed'
    check(frame['tick'] < ready['tick'] < data['started'] < data['finished'] < qt[end_phase]['tick'],
          '截图、就绪、读端和返回顺序不符')
    for index, row in enumerate(samples):
        exact(row, sample=index, front=ready['front'], thread=data['thread'], pid=data['pid'])
        check(json.dumps(row['buttons'], sort_keys=True) == json.dumps(buttons, sort_keys=True),
              '采样与客户区截图对应的按钮变化')
    steps = data['timings']
    check(len(steps) == 4, '缺少双轮缓存时间')
    for i in (0, 2):
        panel, dialog = steps[i:i + 2]
        exact(panel, hwnd=int(ready['main']))
        exact(dialog, hwnd=front)
        end = steps[2]['begin'] if i == 0 else data['finished']
        check(data['started'] < panel['begin'] < panel['cached'] < panel['walked'] < samples[i]['tick']
              < dialog['begin'] < dialog['cached'] < dialog['walked'] < samples[i+1]['tick'] < end,
              'Qt 样本未夹住本轮模态缓存与读取')
    return conflicts
