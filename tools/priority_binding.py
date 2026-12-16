"""仅核对开发版自有窗口的只读状态；所有路径都只收尾，不生成放行凭据。"""
import time
import uuid

from h2_candidate import parse, read, require, sha
from h2_ownership import HZ, claim, compact, load, same, tick
from priority_uia import BINDING_CASES, audit_interruption, audit_reader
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
    expected = ['dialog', 'ready'] + (['away'] if mode == 'uia-cycle' else []) + ['refresh']
    require([r['phase'] for r in prefix if 'phase' in r] == expected and rows[0]['run'] == req['nonce']
            and rows[0]['mode'] == mode and rows[0]['platform'] == 'windows' and rows[0]['qt'] == '6.12.0'
            and all(r['pid'] == data['pid'] and '失败行' not in r and '超时' not in r for r in prefix)
            and all(a['tick'] <= b['tick'] for a, b in zip(prefix, prefix[1:])), '绑定时目标事件不符')
    require(receipt['end'] < fresh['tick'] and fresh['challenge'] == challenge.decode('ascii')
            and sha(read(slot/'dialog.png')) == qt['dialog']['sha'], '读端尚未退出、挑战或截图不符')
    samples = [r for r in prefix if 'sample' in r]
    require({p.name: read(p) for p in slot.glob('sample-*')} ==
            {f'sample-{i}.{ext}': nonce for i in range(len(samples)) for ext in ('ask', 'ack')}, '取样问答不符')
    result, issues = classify(data, qt, samples, at, interrupted=interrupted)
    return dict(mode=mode, nonce=req['nonce'], pid=data['pid'], birth=data['birth'], reader=data['reader'],
                start=samples[0]['tick'], at=at, generation=fresh['generation'], result=result, conflicts=issues,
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
    if mode == 'uia-stale':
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
    # 标记仅让目标退出观测循环并自行 reject；没有按钮、文件或命令参数。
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
    expected = {'uia-bound': '仅只读关联', 'uia-cycle': '焦点代次变化', 'uia-stale': '样本过期', 'uia-abort': '读端中断'}
    require(record['result'] == expected[req['mode']] and fresh['phase'] == 'refresh'
            and record['at'] < settled['tick'] < load(slot/'uia.json')['deadline'], '负对照结果或收尾时间不符')
    if record['result'] == '仅只读关联':
        require(settled['tick'] - record['start'] < MAX_AGE, '关联样本收尾时已过期')
    exact(settled, phase='settled', generation=record['generation'], main=fresh['main'], front=fresh['front'])
    exact(preserved, phase='preserved', dirty=True, undo=True, redo=False, revision=3, focus='boardCanvas')
    require('当前图元：4；走线：2' in preserved['file'], '工作副本不符')
    return record['result']
