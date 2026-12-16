"""自有 NET 文件框丢失回执负对照。只接受失败记录，不出具 UIA 结果或操作许可。"""
import subprocess

from h2_candidate import parse, read, require, sha
from h2_ownership import HZ, claim, compact, create, load, same, tick, verify_wait
from priority_binding import evidence, settle
from priority_uia import NET_LOSS, audit_reader
from priority_uia_fields import exact


REASONS = {'native-loss-empty': '读端返回零但缺少结果', 'native-loss-error': '读端非零退出',
           'native-loss-settle': '刷新后未通知收尾', 'native-loss-timeout': '读端原等待超时'}


def reap(slot, proc, launch, deadline):
    # 只持有本次创建的 Popen；到期的原始等待已由创建器落盘，不重写、不延长。
    require(proc.pid == launch['child']['pid'] and id(proc) == launch['object']
            and int(proc._handle) == launch['child']['handle'], '回收对象已改变')
    forced = False
    try:
        code = proc.wait(timeout=max(0, (deadline + HZ - tick())/HZ))
    except subprocess.TimeoutExpired:
        forced = True
        proc.terminate()
        code = proc.wait(timeout=1)
    claim(slot/'reap.json', dict(pid=proc.pid, handle=int(proc._handle), object=id(proc), forced=forced,
                                 end=tick(), code=code, original=sha(read(slot/'observer-exit.json'))))
    require(not forced and code == 8, '读端未按计划自行退出')


def fail_observation(slot, exe, req, args, plan, env, deadline, packet, guard, target):
    mode = req['mode']
    require(slot.name == mode and mode in NET_LOSS, '不是指定负对照')
    held = []

    def keep(observer, launch):
        held.append((observer, launch))
        return packet(observer, launch)

    record = None
    try:
        code = create(slot, 'observer', args, plan, env, deadline, keep)
    except subprocess.TimeoutExpired:
        require(len(held) == 1, '未取得原读端对象')
        proc, launch = held[0]
        reap(slot, proc, launch, deadline)
        require(mode == 'native-loss-timeout', '非计划读端超时')
    else:
        guard()
        require(mode != 'native-loss-timeout' and code == (7 if mode == 'native-loss-error' else 0), '故障对照退出不符')
        if mode == 'native-loss-settle':
            record = settle(slot, exe, req, deadline, guard, target)
        elif mode == 'native-loss-empty':
            try:
                audit_reader(slot, exe, req)
            except FileNotFoundError as exc:
                require(exc.filename == str(slot/'uia.json'), '缺失的不是读端结果')
            else:
                raise ValueError('缺结果对照意外通过')
    claim(slot/'failure.json', dict(reason=REASONS[mode], nonce=req['nonce'], at=tick(), dispatch=False,
                                    original=sha(read(slot/'observer-exit.json')),
                                    checked=record['at'] if record else None,
                                    refresh=sha(compact(record)) if record is not None else None))


def check_timeout(launch, receipt, reaped, deadline, created_hash, receipt_hash):
    identity = dict(pid=launch['child']['pid'], handle=launch['child']['handle'], object=launch['object'])
    require(all(type(x) is int and x>0 for x in (*identity.values(), receipt['end'], reaped['end']))
            and same(receipt, dict(identity, late=True, original_wait=None, end=receipt['end'], created=created_hash))
            and same(reaped, dict(identity, forced=False, code=8, end=reaped['end'], original=receipt_hash))
            and deadline <= receipt['end'] < reaped['end'] <= deadline+HZ, '超时或回收记录不符')


def audit_failure(slot, exe, req):
    """调用方先核目标原等待、输入、截图和事件身份；这里另核失败及自主取消的先后关系。"""
    mode = req['mode']
    require(mode in NET_LOSS and slot.name == mode and req['live'] is True and same(req, load(slot/'request.json')),
            '负对照请求不符')
    rows = [parse(r) for r in read(slot/'events.jsonl').splitlines()]
    phases = [r for r in rows if 'phase' in r]
    names = ['before-file', 'initial', 'ready']
    missing = 'settle' if mode == 'native-loss-settle' else 'refresh'
    if missing == 'settle':
        names.append('refresh')
    require([r['phase'] for r in phases] == names + ['autocancel', 'cancelled']
            and not any('key' in r or 'intermediate' in r for r in rows), '自主取消阶段不符')
    before, initial, ready = phases[:3]
    cancel, after = phases[-2:]
    started, = [r for r in rows if 'watchStarted' in r]
    closed, = [r for r in rows if 'watchClosed' in r]
    exact(started, watchStarted=True, edit=ready['edit'], generation=0)
    exact(closed, watchClosed=True, changes=[])
    exact(cancel, accept=False, missing=missing)
    exact(after, loaded=0, revision=2, dirty=False, file=before['file'])
    exact(initial['state'], edit=ready['edit'], focus=ready['edit'], value='', revision=2,
          main=ready['main'], front=ready['front'], thread=ready['thread'])
    require(same(initial['state'], cancel['state']) and before['tick'] < cancel['begin'] <= started['tick']
            < initial['tick'] < ready['tick'] < closed['tick'] < cancel['tick'] < after['tick']
            and 35*HZ//10 <= cancel['tick']-cancel['begin'] < 5*HZ, '取消时状态已改变或时限不符')
    forbidden = {'observed', 'observed.tmp', 'settle', 'settle.tmp', 'settle.done', 'binding.json'}
    if missing == 'refresh':
        forbidden.update(('refresh', 'refresh.done', 'refreshed', 'refreshed.done', 'uia.json'))
    else:
        forbidden.add('fault.json')
    if mode != 'native-loss-timeout':
        forbidden.add('reap.json')
    require(not forbidden.intersection(p.name for p in slot.iterdir()), '存在不应产生的交接或结果')
    require(read(slot/'ready') == req['nonce'].encode('ascii'), '目标声明不符')
    target = load(slot/'target-created.json')
    plan = load(slot/'observation.json')
    deadline = plan['start'] + 5*HZ
    argv = [str(exe.with_name('observe.exe')), req['nonce']]
    launch, receipt = load(slot/'observer-created.json'), load(slot/'observer-exit.json')
    original = sha(read(slot/'observer-exit.json'))
    failure = load(slot/'failure.json')
    require(ready['pid'] == target['child']['pid']
            and same(plan, dict(start=plan['start'], target=target['child'], ready=ready, request=req))
            and same(launch['owner'], target['owner']) and launch['request'] == sha(compact(plan))
            and ready['tick'] <= plan['start'] < req['start']+3*HZ and plan['start'] <= launch['start']
            <= launch['created'] < closed['tick'] and after['tick'] < deadline
            and load(slot/'target-exit.json')['end'] < req['start']+9*HZ, '进程归属或自主收尾截止不符')
    if mode == 'native-loss-timeout':
        child = launch['child']
        exact(launch, role='observer', slot=mode, argv=argv)
        require(child['original_handle'] is True and child['image'] == argv[0] and child['pid'] != ready['pid']
                and child['birth'] >= launch['owner']['birth'] and read(slot/'observer.log') == b'', '超时读端身份不符')
        reaped = load(slot/'reap.json')
        check_timeout(launch, receipt, reaped, deadline, sha(read(slot/'observer-created.json')), original)
        require(reaped['end'] <= failure['at'] < req['start']+9*HZ, '回收先后不符')
    else:
        verify_wait(slot, 'observer', argv, plan, deadline, 7 if mode == 'native-loss-error' else 0)
        require(receipt['end'] < failure['at'] < closed['tick'], '父端失败未先于自主取消')
    refresh = checked = None
    if missing == 'settle':
        require(read(slot/'refresh.done') == read(slot/'refreshed.done') == b'', '刷新通知不完整')
        checked = failure['checked']
        record = evidence(slot, exe, req, checked, read(slot/'refresh'))
        require(record['result'] == '仅只读关联' and record['at'] < failure['at'], '刷新未通过只读核验')
        refresh = sha(compact(record))
    else:
        fault = load(slot/'fault.json')
        exact(fault, mode=mode, reader=launch['child']['pid'], pid=ready['pid'], nonce=req['nonce'], deadline=deadline)
        require(launch['created'] < fault['finished'] < min(closed['tick'], receipt['end']), '故障标记时序不符')
    require(same(failure, dict(reason=REASONS[mode], at=failure['at'], nonce=req['nonce'],
                               dispatch=False, original=original, checked=checked, refresh=refresh)), '父端未保留原失败')
    return failure['reason']
