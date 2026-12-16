"""原生选入诊断：文件名回读、Qt 信号、异步结果和板图归属必须分别成立。"""
import re

from h2_candidate import require
from h2_ownership import HZ, compact


TARGETS = {'native-select-first': 'A.NET', 'native-select-replace': 'B.NET',
           'native-select-invalid': 'INVALID.NET', 'native-select-switch': 'B.NET'}
LAYOUT = tuple('native-layout-'+size+'-'+length for size in ('wide','narrow') for length in ('short','long'))
LONG_NET = 'A'*96+'.NET'
INVALID = b'(\nBROKEN\nU1-1\n'


def check(row, **fields):
    require(compact({key: row[key] for key in fields}) == compact(fields),
            f"{row['phase']} 的 {','.join(fields)} 不符")


# 仅这份旧版本材料要求切板后继续禁用打开按钮，直到旧读取完成。
V33_MATERIALS = 'b6acfc1478ab1175afbdc06690ff78839627cc00fffb77da1777f3b7612ab166'


def audit_selection(rows, slot, mode, pins, *, materials=None):
    if mode not in LAYOUT:
        return _audit_dialog(rows, slot, mode, pins, materials=materials)

    require(slot.name == mode, '布局槽不符')
    stages = [r for r in rows if 'phase' in r]
    require([r['phase'] for r in stages[7:]] == ['result','recovered','cleared'], '布局恢复次序不符')
    _audit_dialog(rows[:rows.index(stages[6])+1], slot, mode, pins)
    result, recovered, cleared = stages[7:]
    before = stages[0]
    frames = [before, stages[4], stages[6], recovered, cleared]
    require([r for r in rows if 'elapsed' in r] == frames, '布局采图不完整')
    window = [1100,760] if '-narrow-' in mode else [1440,850]
    x,y,width,height = before['area']
    px,py = before['point']
    require(all(type(n) is int for n in (*before['area'], *before['dock'], px, py))
            and 0 <= x < x+width <= window[0] and 0 <= y < y+height <= window[1], '画布越界')
    require(x <= px < x+width and y <= py < y+height and before['dock'][2] > 0, '走线投影不在画布内')
    for i,r in enumerate(frames):
        check(r, hwnd=before['hwnd'], window=window, area=before['area'], dock=before['dock'],
              point=before['point'], hit=i>=3)
        w,h,needed = r['label']
        require(all(type(n) is int for n in (w,h,needed)) and 0 < w <= before['dock'][2] and 0 < needed <= h <= before['dock'][3], '提示尺寸不足')
    for r in (recovered, cleared):
        check(r, board=before['board'], boardHash=before['boardHash'], tracks=1, revision=2,
              dirty=False, undo=False, redo=False, commands=1, boards=0, watchers=0, open=True, loaded=2, query='')
    target = (slot/'B.NET').as_posix()
    check(result, success=True, revision=2, path=target)
    check(recovered, path=target, hash=pins['B.NET'], resolved=2, pads=[0,1])
    check(cleared, path='', hash='', resolved=0, pads=[])
    require(target in recovered['status'] and '载入失败' not in recovered['status']
            and '网络：SOURCE_B' in recovered['details'] and cleared['status'].startswith('尚无网表。')
            and '来源摘要' not in cleared['details'], '恢复或清空后的状态不符')


def _audit_dialog(rows, slot, mode, pins, *, materials=None):
    require((mode in TARGETS or mode in LAYOUT) and slot.name == mode, '选入槽不符')
    first, invalid, switch = (mode == 'native-select-'+s for s in ('first', 'invalid', 'switch'))
    if switch:
        require(isinstance(materials, str) and re.fullmatch('[0-9a-f]{64}', materials), '切板回放缺少材料摘要')
    invalid = invalid or mode in LAYOUT
    expected = ['before-file', 'empty', 'entered', 'selected', 'pending',
                'switched' if switch else 'result', 'settled']
    stages = [r for r in rows if 'phase' in r]
    require([r['phase'] for r in stages] == expected, '缺失、重复或乱序的选入事件')
    before, empty, entered, selected, pending, outcome, end = stages
    frames = [before, pending] + ([outcome] if switch else []) + [end]
    require([r for r in rows if 'elapsed' in r] == frames, '选入采图阶段错误')
    require(all(type(empty[k]) is int and empty[k] > 0 for k in ('owner','dialog','edit','open','begin'))
            and len({empty[k] for k in ('owner','dialog','edit','open')}) == 4
            and before['tick'] <= empty['begin'] <= empty['tick'] <= entered['tick'] < empty['begin']+HZ//2
            and selected['tick']-empty['begin'] < 5*HZ, '控件身份或选入时限不符')
    check(empty, value='')
    name = 'INVALID.NET' if invalid else TARGETS[mode]
    target = (slot/name).as_posix()
    check(entered, path=target, hash=pins[name], dialog=empty['dialog'], edit=empty['edit'], open=empty['open'])
    check(selected, path=target, revision=2)
    for r in frames:
        changed = switch and r['phase'] in ('switched','settled')
        board = 'B.PCB' if changed else 'ONE.PCB'
        pending_watcher = r['phase'] in ('pending','switched')
        busy = r['phase'] == 'pending' or (r['phase'] == 'switched' and materials == V33_MATERIALS)
        check(r, hwnd=str(empty['owner']), board=(slot/board).as_posix(), boardHash=pins[board],
              revision=3 if changed else 2, tracks=3 if changed else 1, dirty=False, undo=False, redo=False,
              commands=int(r is not before), boards=0, watchers=int(pending_watcher), open=not busy,
              loaded=int(r is end and not switch))
        if changed or (first and r is not end):
            check(r, path='', hash='', pads=[], resolved=0, query='')
            require('来源摘要' not in r['details'], '空网表残留来源')
        else:
            source = name if r is end and not invalid else 'A.NET'
            if mode in LAYOUT and mode.endswith('-long'):
                source = LONG_NET
            check(r, path=(slot/source).as_posix(), hash=pins[source], pads=[0,1], resolved=2,
                  query='' if first or (r is end and not invalid) else 'SOURCE_A')
            require('网络：SOURCE_'+source[0]+'\n' in r['details'] and pins[source] in r['details'], '映射来源不符')
    require('正在后台读取网表' in pending['status'] and before['details'] == pending['details'], '候选期间丢失旧状态')
    if switch:
        require(outcome['status'] == end['status'] and outcome['details'] == end['details']
                and end['status'].startswith('尚无网表。'), '切板后旧结果污染新板')
    else:
        check(outcome, success=not invalid, revision=2, path=end['path'])
        require(end['path'] in end['status'] and ('载入失败' in end['status']) == invalid, '最终状态与信号不符')
        if invalid:
            require('网络块缺少 )。' in end['status'] and '已保留' in end['status']
                    and end['details'] == before['details'], '无效候选未保留原映射')
