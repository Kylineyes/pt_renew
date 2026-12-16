"""原生选入诊断：文件名回读、Qt 信号、异步结果和板图归属必须分别成立。"""
from h2_candidate import require
from h2_ownership import HZ, compact


TARGETS = {'native-select-first': 'A.NET', 'native-select-replace': 'B.NET',
           'native-select-invalid': 'INVALID.NET', 'native-select-switch': 'B.NET'}
INVALID = b'(\nBROKEN\nU1-1\n'


def check(row, **fields):
    require(compact({key: row[key] for key in fields}) == compact(fields),
            f"{row['phase']} 的 {','.join(fields)} 不符")


def audit_selection(rows, slot, mode, pins):
    require(mode in TARGETS and slot.name == mode, '选入槽不符')
    first, invalid, switch = (mode == 'native-select-'+s for s in ('first', 'invalid', 'switch'))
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
    name = TARGETS[mode]
    target = (slot/name).as_posix()
    check(entered, path=target, hash=pins[name], dialog=empty['dialog'], edit=empty['edit'], open=empty['open'])
    check(selected, path=target, revision=2)
    for r in frames:
        changed = switch and r['phase'] in ('switched','settled')
        board = 'B.PCB' if changed else 'ONE.PCB'
        waiting = r['phase'] in ('pending','switched')
        check(r, hwnd=str(empty['owner']), board=(slot/board).as_posix(), boardHash=pins[board],
              revision=3 if changed else 2, tracks=3 if changed else 1, dirty=False, undo=False, redo=False,
              commands=int(r is not before), boards=0, watchers=int(waiting), open=not waiting,
              loaded=int(r is end and not switch))
        if changed or (first and r is not end):
            check(r, path='', hash='', pads=[], resolved=0, query='')
            require('来源摘要' not in r['details'], '空网表残留来源')
        else:
            source = name if r is end and not invalid else 'A.NET'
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
