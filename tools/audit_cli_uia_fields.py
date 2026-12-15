"""只读回放 EX-030 Windows 主窗校准。不能查询桌面、生成索引或批准操作。"""
import json

from ex030_provider.h2_candidate import WAVE, identity, parse, pinned, read, require
from audit_h2_batch import FIELDS, check_pair, check_projection, typed


CACHE = WAVE / 'ex030-cache'
MANIFEST = 'e62fcfea6bd4665f99205cbf66be69f04472d18cb07a335e6052a6b78a7ce79d'
STAGES = ('folded', 'expanded', 'loaded', 'main', 'menu')
ROOT = 'QApplication.mainWindow'
FILE = '.QMenuBar.QAction.menu.F'
NET = '.netlistDock.QWidget.'
TAB = '网表与引脚映射（只读）'
LOADING = '正在后台读取板图，当前工作副本仍保留；关闭板图可放弃本次载入。'


def rect(row):
    box = row['30001']
    require(isinstance(box, list) and len(box) == 4 and all(type(x) is int for x in box)
            and box[0] < box[2] and box[1] < box[3], '矩形缺失或退化')
    return box


def inside(row, parent):
    x, y, r, b = rect(row)
    left, top, right, bottom = rect(parent)
    return left <= x and y >= top and r <= right and b <= bottom


def overlaps(row, popup):
    left, top, right, bottom = rect(row)
    x, y, r, b = rect(popup)
    return max(left, x) < min(right, r) and max(top, y) < min(bottom, b)


def nodes(frame):
    """相同 AutomationId 可用于多个页签或菜单入口；实际父节点从树深度还原。"""
    stack, result, seen = [], [], set()
    for i, row in enumerate(frame['rows']):
        depth, rid = row['depth'], row['30000']
        require(type(depth) is int and 0 <= depth <= len(stack) and (depth == 0) == (i == 0), '层级不符')
        require(row.keys() == FIELDS | {'depth'} and type(row['30002']) is int and row['30002'] == frame['pid']
                and isinstance(rid, str) and rid and rid not in seen, '节点字段、进程或运行标识不符')
        seen.add(rid)
        del stack[depth:]
        result.append((row, stack[-1] if stack else None))
        stack.append(row)
    return result


def fields(frame, guard, board):
    stage = frame['stage']
    require(stage in STAGES and frame['mode'] == 'batch' and set(frame['labels']) == FIELDS, '非主窗批量样本')
    require(all(type(frame[k]) is int and frame[k] > 0 for k in ('pid', 'birth', 'hwnd')), '身份缺失')
    before, after = guard['before'], guard['after']
    require(typed(dict(before, ms=0)) == typed(dict(after, ms=0)) and before['ms'] <= after['ms']
            and guard['permission'] is False, '前后守卫不一致')
    qt = before['qt']
    require(before['front'] is True and before['qtFront'] == 'main' and qt['phase'] == stage
            and qt['platform'] == 'windows' and qt['pid'] == frame['pid'] and qt['main'] == str(frame['hwnd'])
            and before['hwnd'] == before['native'] == before['active'] == frame['hwnd'], '非原主窗')
    tree = nodes(frame)

    def one(path, role, name=None, parent=None):
        hits = [(r, p) for r, p in tree if r['30011'] == ROOT + path and r['30003'] == role
                and (name is None or r['30005'] == name)]
        require(len(hits) == 1, '缺少或重复：' + path)
        row, ancestor = hits[0]
        require((parent is None or ancestor is parent) and type(row['30010']) is bool
                and row['30022'] is False, '层级或状态不明：' + path)
        return row

    root = one('', 50032)
    canvas = one('.boardCanvas', 50026, parent=root)
    require(root is tree[0][0] and root['30020'] == frame['hwnd'] and canvas['30008'] is True
            and frame['start'] == frame['end'] == canvas['30000'] and qt['focus'] == 'canvas', '根或焦点不符')
    status = one('.QStatusBar', 50017, parent=root)
    dock = one('.fileInfoDock', 50033, parent=root)
    panel = one('.fileInfoDock.QWidget', 50026, parent=dock)
    info = one('.fileInfoDock.QWidget.fileInfoText', 50004, parent=panel)
    require(inside(info, root) and inside(status, root) and info['30043'] is True
            and info['30040'] is True and info['30005'] == '', '信息面板或状态栏不可核')
    text = info['30045']
    pending = stage in ('folded', 'expanded')
    require(qt['pending'] is pending and qt['revision'] == ('1' if pending else '2')
            and status['30005'] == qt['status'] and isinstance(text, str), '面板与 Qt 状态不符')
    revision = None
    if pending:
        require(text.startswith('尚未打开文件。\n') and '工作修订：' not in text and qt['status'] == LOADING
                and root['30005'] == 'PT Renew · 工作副本编辑 · 另存为新文件', '加载中状态不符')
    else:
        size, digest = board
        expected = f'\n文件：{(CACHE / "probe/A.PCB").as_posix()}\n格式：PCB FILE 4\n原输入大小：{size} 字节\n原输入 SHA-256：\n{digest}\n'
        require(root['30005'] == 'A.PCB · 工作副本 · 可另存为 · PT Renew' and expected in text
                and text.count('\n文件：') == text.count('工作修订：') == 1
                and text.startswith('当前工作副本：未修改或与最近另存为一致\n工作修订：2\n当前图元：5；走线：3\n'), 'A 来源或修订不符')
        revision = 2

    bar = one('.QMenuBar', 50010, parent=root)
    entry = one('.QMenuBar.QAction', 50011, '文件(F)', bar)
    expanded = stage in ('expanded', 'loaded')
    require(type(entry['30070']) is int and entry['30070'] == int(expanded) and qt['fileMenu'] is expanded,
            '文件菜单展开状态不符')
    actions = None
    if expanded:
        popup = one(FILE, 50009, parent=entry)
        handle = popup['30020']
        require(type(handle) is int and handle > 0 and handle != frame['hwnd'] and qt['other'] == str(handle)
                and any(w['hwnd'] == handle and w['pid'] == frame['pid'] and w['visible'] is True
                        for w in before['windows']), '非原菜单弹窗')
        actions = []
        for key, label in [('open', '打开板图工作副本(L)'), ('save_as', '另存为新 PCB（保留原件）(A)'), ('close', '关闭板图(C)')]:
            item = one(FILE + '.file.' + key, 50011, parent=popup)
            require(item['30005'] == label and inside(item, popup), '菜单项或矩形错误')
            actions.append(item['30010'])
        require(typed(actions) == typed([qt['open'], qt['save'], qt['canClose']])
                and actions == [not pending, not pending, True], '菜单动作不符')
    else:
        require(not any(r['30011'].startswith(ROOT + FILE) for r, _ in tree), '折叠树混入文件项')

    tab = one('.QMainWindowTabBar', 50019, TAB)
    parent = next(p for r, p in tree if r is tab)
    require(parent is not None and parent['30003'] == 50018 and parent['depth'] == 1
            and parent['30011'] == ROOT + '.QMainWindowTabBar' and parent['30022'] is False
            and tab['30010'] and inside(tab, parent) and inside(parent, root), '网表页签父级错误')
    siblings = [r for r, p in tree if p is parent and r['30003'] == 50019]
    require([r['30005'] for r in siblings] == ['图层显隐', '元件检索与定位（只读）', TAB], '非原页签组')
    require(all(r['30036'] is True and type(r['30079']) is bool for r in siblings)
            and sum(r['30079'] for r in siblings) == 1, '页签选择不唯一或未知')
    dock = one('.netlistDock', 50033, TAB, root)
    panel = one('.netlistDock.QWidget', 50026, parent=dock)
    source = one(NET + 'netlistSource', 50003, parent=panel)
    label = one(NET + 'netlistStatus', 50020, parent=panel)
    opened = one(NET + 'netlistOpen', 50000, '打开 NET…', panel)
    clear = one(NET + 'netlistClear', 50000, '移除外部网表', panel)
    require(source['30043'] is True and source['30045'] == '尚无网络来源' and opened['30010'] and not clear['30010']
            and label['30005'] == '尚无网表。可打开外部 NET；载入含 NETDEF 的板图后自动查看内嵌网络。', '网表原始值不符')
    controls = [source, label, opened, clear]
    contained = [inside(r, root) and inside(r, panel) for r in controls]
    # Qt 离屏对照有菜单覆盖控件但字段仍可读的反例。只排除本批已见弹窗，不推断其它遮挡。
    popups = [r for r, _ in tree if r['30003'] == 50009]
    windows = [w['hwnd'] for w in before['windows'] if w['visible'] is True and w['pid'] == frame['pid']]
    require(sorted(windows) == sorted([frame['hwnd']] + [r['30020'] for r in popups])
            and len(popups) == int(expanded or stage == 'menu') and all(r['30022'] is False for r in popups),
            '弹窗与窗口清单不符')
    obstructed = sum(any(overlaps(r, p) for p in popups) for r in controls)
    return dict(stage=stage, rows=len(tree), revision=revision, file_actions=actions,
                tab_selected=tab['30079'], net_in_window=sum(contained), net_menu_overlap=obstructed,
                net_page_candidate=(tab['30079'] and inside(dock, root) and inside(panel, dock)
                                    and all(contained) and not obstructed),
                focus_flags=sum(r['30008'] is True for r, _ in tree))


def samples():
    manifest = parse(pinned(CACHE / 'manifest.json', MANIFEST))

    def raw(name):
        data = read(CACHE / 'probe' / name)
        require(identity(data) == manifest['probe\\' + name], '校准原件变化：' + name)
        return data

    board = identity(raw('A.PCB'))
    original = None
    for stage in STAGES:
        frame = parse(raw(stage + '-batch.raw'))
        guard = parse(raw(stage + '-batch.pair.json'))
        wait = parse(raw(stage + '-batch.wait'))
        require(frame['stage'] == stage and type(wait['wait']) is int and wait['wait'] == 0
                and wait['end'] == guard['end'], '阶段或等待不符')
        key = tuple(frame[k] for k in ('pid', 'birth', 'hwnd', 'start'))
        require(original in (None, key), '跨窗或跨进程')
        original = key
        if stage in ('expanded', 'loaded', 'main'):
            check_pair(frame, parse(raw(stage + '-current.raw')))
        if stage in ('expanded', 'main'):
            check_projection(frame, parse(raw(stage + '-tree.raw')))
        yield frame, guard, board


if __name__ == '__main__':
    print(json.dumps([fields(*args) for args in samples()], ensure_ascii=False, indent=2))
