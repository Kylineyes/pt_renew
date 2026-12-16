"""仅核对开发版自有窗口的只读状态；所有路径都只收尾，不生成放行凭据。"""
import time
import uuid

from h2_candidate import parse, read, require, sha
from h2_ownership import HZ, claim, compact, load, same, tick
from priority_uia import BINDING_CASES, NET_CASES, audit_interruption, audit_reader
from priority_uia_fields import exact, witness_conflicts


# 从第一轮模态前样本起算，不从刷新、读端退出或事后回放重新起算。
MAX_AGE = HZ // 2


def classify(data, qt, samples, at, *, interrupted=False):
    """仅返回对照结论；结果和用例预期分开，不能依赖模式名判定过期或焦点往返。"""
    frame, ready, refreshed = (qt[k] for k in ('dialog', 'ready', 'refresh'))
    exact(refreshed, pid=data['pid'], front=ready['front'], main=ready['main'], thread=data['thread'], revision=3)
    require(type(at) is int and data['finished'] < refreshed['tick'] <= at < data['deadline'], '刷新或判定迟到')
    require(type(refreshed['generation']) is int and refreshed['generation'] >= 0, '焦点代次未知')
    require(same(refreshed['buttons'], frame['buttons']), '刷新时按钮已改变')
    for i, row in enumerate(samples):
        exact(row, generation=0, sample=i, front=ready['front'], pid=data['pid'], thread=data['thread'])
        require(same(row['buttons'], frame['buttons']), '取样时按钮已改变')
    if interrupted:
        require(data.get('interrupted') is True and len(data['rounds']) == 1 and len(samples) == 2
                and len(data['timings']) == 2, '缺少中断时的单轮原件')
        step = data['timings'][1]
        require(int(ready['front']) == step['hwnd'] and data['started'] < samples[0]['tick'] < step['begin']
                < step['cached'] < step['walked'] < samples[1]['tick'] < data['finished'], '中断样本顺序不符')
        return '读端中断', []
    conflicts = witness_conflicts('uia-dirty', data, qt, samples, refresh=True)
    if refreshed['generation'] != 0:
        result = '焦点代次变化'
    elif at - samples[0]['tick'] >= MAX_AGE:
        result = '样本过期'
    else:
        result = '仅只读关联'
    return result, sorted(conflicts)


def net_snapshot(data, qt, at, path):
    """Shell 取自实际 HWND；不借用 Qt 焦点代次，不根据场景名称推断结果。"""
    ready, fresh = qt['ready'], qt['refresh']
    issues = witness_conflicts('native-uia-net', data, qt, [])
    native = data['native']
    main, dialog = native['windows']
    steps = data['timings']
    require([step['hwnd'] for step in steps] == [main['hwnd'], dialog['hwnd']]*2, '文件框双轮顺序异常')
    times = [qt['initial']['tick'], ready['tick'], data['started']]
    times += [step[k] for step in steps for k in ('begin', 'cached', 'walked')]
    times += [data['finished'], fresh['tick'], at, data['deadline']]
    require(all(type(t) is int for t in times) and times == sorted(set(times)), '刷新或判定时间不符')
    controls = {n['id']: n for n in data['rounds'][0]['windows'][1]['nodes'][1:]}
    edit, button, cancel = [controls[key]['hwnd'] for key in ('1148', '1', '2')]
    require(len({edit, button, cancel, main['hwnd'], dialog['hwnd']}) == 5, 'Shell 句柄重复')
    initial = dict(main=ready['main'], front=ready['front'], thread=data['thread'], edit=edit, open=button,
                   cancelId=cancel, focus=edit, value='', rect=native['visibility']['rect'],
                   window=dialog['rect'], revision=2)
    require(same(qt['initial']['state'], initial), '原生文件框初值与外部投影不一致')
    current = fresh['state']
    require(same(current, dict(initial, focus=current['focus'], value=current['value']))
            and type(current['focus']) is int and current['focus'] in (edit, cancel)
            and current['value'] in ('', path), '控件归属、几何或路径不符')
    # 按首轮文件框建缓存之前的时间计算；不能从最后一轮或刷新重新起算。
    start = steps[1]['begin']
    if current['focus'] != edit:
        result = '文件名焦点变化'
    elif current['value']:
        result = '文件名路径变化'
    elif at - start >= MAX_AGE:
        result = '样本过期'
    else:
        result = '仅只读关联'
    return start, result, sorted(issues)


def evidence(slot, exe, req, at, challenge):
    mode = req['mode']
    require(mode == slot.name and mode in BINDING_CASES and req['live'] is True and same(req, load(slot/'request.json')),
            '绑定请求不属于本槽')
    interrupted = mode == 'uia-abort'
    data = (audit_interruption if interrupted else audit_reader)(slot, exe, req)
    receipt = load(slot/'observer-exit.json')
    nonce = req['nonce'].encode('ascii')
    require(len(challenge) == 64 and challenge.startswith(nonce) and
            read(slot/'refresh') == read(slot/'refreshed') == challenge, '挑战不属于本槽')
    rows = [parse(line) for line in read(slot/'events.jsonl').splitlines()]
    qt = {row['phase']: row for row in rows if 'phase' in row}
    fresh = qt['refresh']
    prefix = rows[:rows.index(fresh)+1]
    shell = mode in NET_CASES
    expected = ['before-file', 'initial', 'ready'] if shell else ['dialog', 'ready']
    expected += (['away'] if mode == 'uia-cycle' else []) + ['refresh']
    require([r['phase'] for r in prefix if 'phase' in r] == expected and rows[0]['run'] == req['nonce']
            and rows[0]['mode'] == mode and rows[0]['platform'] == 'windows' and rows[0]['qt'] == '6.12.0'
            and all(r['pid'] == data['pid'] and '失败行' not in r and '超时' not in r for r in prefix)
            and all(a['tick'] <= b['tick'] for a, b in zip(prefix, prefix[1:])), '绑定时目标事件不符')
    frame = expected[0]
    require(receipt['end'] < fresh['tick'] and fresh['challenge'] == challenge.decode('ascii')
            and sha(read(slot/(frame+'.png'))) == qt[frame]['sha'], '读端尚未退出、挑战或截图不符')
    samples = [r for r in prefix if 'sample' in r]
    require({p.name: read(p) for p in slot.glob('sample-*')} ==
            {f'sample-{i}.{ext}': nonce for i in range(len(samples)) for ext in ('ask', 'ack')}, '取样问答不符')
    if shell:
        require(not samples and not any('key' in r for r in prefix), '原生框混入 Qt 采样或按键')
        start, result, issues = net_snapshot(data, qt, at, str(slot/'A.NET'))
        generation = None
    else:
        result, issues = classify(data, qt, samples, at, interrupted=interrupted)
        start, generation = samples[0]['tick'], fresh['generation']
    return dict(mode=mode, nonce=req['nonce'], pid=data['pid'], birth=data['birth'], reader=data['reader'],
                start=start, at=at, generation=generation, result=result, conflicts=issues,
                challenge=challenge.decode('ascii'), events=sha(compact(prefix)), observation=sha(compact(data)),
                dispatch=False)


def publish(slot, name, payload):
    # 不把重命名后立即可见的路径当成读许可；数据句柄关闭后才单独发出就绪信号。
    with (slot/name).open('xb') as stream:
        require(stream.write(payload) == len(payload), '同步标记写入失败')
    (slot/(name+'.done')).touch(exist_ok=False)


def settle(slot, exe, req, deadline, guard, launch):
    # 父进程持有原目标对象；只在读端返回且原等待已核实后发起一次新挑战。
    mode = req['mode']
    (audit_interruption if mode == 'uia-abort' else audit_reader)(slot, exe, req)
    if mode in ('uia-stale', 'native-net-stale'):
        require(tick()+MAX_AGE < deadline, '过期对照剩余时间不足')
        time.sleep(MAX_AGE/HZ)
    guard()
    require(tick() < deadline, '刷新前超时')
    challenge = (req['nonce'] + uuid.uuid4().hex).encode('ascii')
    publish(slot, 'refresh', challenge)
    while not (slot/'refreshed.done').exists():
        require(tick() < deadline, '目标未及时刷新')
        guard()
        time.sleep(.005)
    guard()
    require(same(load(slot/'target-created.json'), launch), '刷新时目标已改变')
    record = evidence(slot, exe, req, tick(), challenge)
    guard()
    require(tick() < deadline and (record['result'] != '仅只读关联' or tick()-record['start'] < MAX_AGE),
            '核验期间超时或样本已过期')
    require(same(load(slot/'target-created.json'), launch), '判定时目标已改变')
    claim(slot/'binding.json', record)
    # 标记仅让目标自行拒绝或取消；没有按钮、文件或命令参数。
    guard()
    require(tick() < deadline, '收尾标记迟到')
    publish(slot, 'settle', challenge)


def audit_binding(slot, exe, req):
    """在调用方核完目标原等待后，重放判定并核对拒绝退出与工作副本。"""
    record = load(slot/'binding.json')
    require(all(read(slot/(name+'.done')) == b'' for name in ('refresh', 'refreshed', 'settle')),
            '同步完成标记不符')
    require(not (slot/'observed').exists() and same(record, evidence(slot, exe, req, record['at'], read(slot/'settle'))),
            '只读结论或退出标记变化')
    rows = [parse(line) for line in read(slot/'events.jsonl').splitlines()]
    phases = [r for r in rows if 'phase' in r]
    fresh, settled, preserved = phases[-3:]
    expected = {'uia-bound': '仅只读关联', 'uia-cycle': '焦点代次变化', 'uia-stale': '样本过期', 'uia-abort': '读端中断',
                'native-net-bound': '仅只读关联', 'native-net-focus': '文件名焦点变化',
                'native-net-path': '文件名路径变化', 'native-net-stale': '样本过期'}
    require(record['result'] == expected[req['mode']] and fresh['phase'] == 'refresh'
            and record['at'] < settled['tick'] < load(slot/'uia.json')['deadline'], '负对照结果或收尾时间不符')
    if record['result'] == '仅只读关联':
        require(settled['tick'] - record['start'] < MAX_AGE, '关联样本收尾时已过期')
    if req['mode'] in NET_CASES:
        exact(settled, phase='settled', accept=False)
        require(same(settled['state'], fresh['state']) and [p['phase'] for p in phases] ==
                ['before-file', 'initial', 'ready', 'refresh', 'settled', 'cancelled'], '取消前文件框变化')
        exact(preserved, phase='cancelled', loaded=0, dirty=False, revision=2, file=phases[0]['file'])
        require(not any('key' in r for r in rows), '原生框有额外键盘输入')
        return record['result']
    exact(settled, phase='settled', generation=record['generation'], main=fresh['main'], front=fresh['front'])
    exact(preserved, phase='preserved', dirty=True, undo=True, redo=False, revision=3, focus='boardCanvas')
    require('当前图元：4；走线：2' in preserved['file'], '工作副本不符')
    return record['result']
