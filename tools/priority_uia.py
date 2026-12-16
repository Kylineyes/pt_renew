"""单次自有 Qt 窗口的冷 UIA 只读对照。非旧客户端、非交互授权或竞争放行。"""
from pathlib import Path
import time

from h2_candidate import parse, read, require
from h2_ownership import API, HZ, claim, create, load, same, tick, verify_wait


STATE_CASES = ('uia-state-empty','uia-state-loaded','uia-state-retained','uia-state-cleared','uia-state-narrow')
BOARD_CASES = ('uia-canvas-board','uia-canvas-swap','uia-canvas-clear')
CANVAS_CASES = BOARD_CASES + ('uia-canvas-lib','uia-canvas-libclear')
PASSIVE_CASES = tuple(case.replace('uia-canvas-', 'uia-read-') for case in CANVAS_CASES)
HELP_CASES = ('uia-read-help-wide','uia-read-help-narrow','uia-read-help-large')
PROJECTIONS = STATE_CASES + CANVAS_CASES + PASSIVE_CASES + HELP_CASES
NET_LOSS = ('native-loss-empty', 'native-loss-error', 'native-loss-settle', 'native-loss-timeout')
NET_WATCH = ('native-net-watch', 'native-net-refocus', 'native-net-revert', 'native-net-abort', 'native-loss-settle')
INTERRUPTIONS = ('uia-abort', 'native-net-abort')
NET_CASES = ('native-net-bound', 'native-net-focus', 'native-net-path', 'native-net-stale') + NET_WATCH
BINDING_CASES = ('uia-bound', 'uia-cycle', 'uia-stale', 'uia-abort') + NET_CASES


def _reader(slot,exe,req,expected_code):
    plan=load(slot/'observation.json')
    start=plan['start']
    end=start+5*HZ
    target=load(slot/'target-created.json')
    identity=target['child']
    argv=[str(exe.with_name('observe.exe')),req['nonce']]
    launch,receipt=verify_wait(slot,'observer',argv,plan,end,expected_code)
    rows=[parse(line) for line in read(slot/'events.jsonl').splitlines()]
    ready,=[r for r in rows if r.get('phase')=='ready']
    require(same(plan,dict(start=start,ready=ready,target=identity,request=req)) and same(launch['owner'],target['owner'])
            and target['created']<=ready['tick']<=start<req['start']+3*HZ, '主窗声明、请求或父级变化')
    data=load(slot/'uia.json')
    require(data['reader']==launch['child']['pid'] and data['pid']==identity['pid'] and data['thread']==ready['thread']
            and data['birth']==str(identity['birth']) and Path(data['image'])==exe and data['nonce']==req['nonce']
            and data['deadline']==end and launch['created']<=data['started']<data['finished']<receipt['end']<end,
            '读端、被观察进程、时钟或原等待不符')
    require(data['initialized'] in (0,1) and data['uninitialized'] is True and data['restored'] is True,
            'COM 或 DPI 收尾不符')
    main,front=int(ready['main']),int(ready['front'])
    passive=req['mode'] in PASSIVE_CASES + HELP_CASES
    single=('uia-main', *STATE_CASES, *BOARD_CASES, *PASSIVE_CASES[:len(BOARD_CASES)], *HELP_CASES)
    expected=[main] if req['mode'] in single else [main,front]
    if passive:
        require(ready['passive'] is True and data['native']['passive'] is True and data['native']['focus']==0
                and all(r['focus'] is None and r['after'] is None for r in data['rounds']), '被动测量不允许读取前景焦点')
    else:
        require('passive' not in data['native'] and not ready.get('passive'), '前景对照不能使用被动测量')
    require(len(set(expected))==len(expected) and data['native']['front']==(0 if passive else front)
            and [w['hwnd'] for w in data['native']['windows']]==expected,'前景与目标窗口归属不符')
    rounds=data['rounds']
    require('失败行' not in data and all([r['hwnd'] for r in view['windows']]==expected for view in rounds),
            '读取异常或窗口顺序不符')
    if expected_code==6:
        require(req['mode']==slot.name and slot.name in INTERRUPTIONS and data.get('interrupted') is True
                and len(rounds)==1 and 'same' not in data, '中断负对照必须保留单轮')
    else:
        require(len(rounds)==2 and data['same'] is True and same(rounds[0],rounds[1])
                and 'interrupted' not in data,'双轮 UIA 窗口字段变化')
    return data


def check_click(row, target, hwnd, source):
    require(row['clickTarget']==target and row['hwnd']==hwnd and row['hash']==source
            and row['hit'] is row['focus'] is True and type(row['x']) is type(row['y']) is int,
            '点选目标、来源、命中或焦点不符')
    require(same(row['events'],[dict(press=press,release=not press,left=True,guard=True,x=row['x'],y=row['y'])
                               for press in (True,False)]), '画布未在同一点收到完整的左键按下和释放')


def check_canvas_focus(mode, rows, data, frame):
    # 只核主动分组。独立读端须在实际前景树中找到焦点，不能以后台副本的自报状态代替。
    from priority_uia_fields import exact, runtime
    require(mode in CANVAS_CASES and len(data['rounds'])==2 and same(*data['rounds'])
            and 'passive' not in data['native'],
            '必须是双轮主动画布对照')
    main,front = str(data['native']['windows'][0]['hwnd']),frame['hwnd']
    exact(data['native'],front=int(front),focus=int(front))
    clicks = [('boardCanvas',main,'canvas' if mode=='uia-canvas-board' else 'before')]
    if mode=='uia-canvas-swap':
        clicks.append(('boardCanvas',main,'canvas'))
    elif mode not in BOARD_CASES:
        clicks.append(('libraryPreview',front,'loaded' if mode=='uia-canvas-libclear' else 'canvas'))
    trace = [r for r in rows if 'foregroundCheck' in r or 'clickTarget' in r]
    require(len(trace)==2+3*len(clicks) and all(r['pid']==data['pid'] for r in trace)
            and all(a['tick']<b['tick'] for a,b in zip(trace,trace[1:])) and trace[-1]['tick']<frame['tick'],
            '前景见证不完整、跨进程或错序')

    def guard(row, stage, hwnd):
        exact(row,foregroundCheck=stage,hwnd=hwnd,thread=data['thread'],exposed=True,owned=True,
              unchanged=True,hasFront=True,frontMatches=True,nativeActive=True,nativeFocus=True,
              qtActive=True,qtWait=True)
    guard(trace[0],'activation',main)
    guard(trace[1],'settled',main)
    previous_shot = trace[1]['tick']
    for i,(target,hwnd,phase) in enumerate(clicks):
        before,row,after = trace[2+3*i:5+3*i]
        guard(before,'beforeClick',hwnd)
        guard(after,'afterClick',hwnd)
        exact(after,qtFocus=target)
        shot, = [r for r in rows if r.get('phase')==phase]
        area = shot['projection'][target]
        require(previous_shot<before['tick'] and after['tick']<shot['tick']<=frame['tick']
                and shot['pid']==data['pid'] and shot['hwnd']==hwnd and area['focus'] is area['hit'] is True
                and 0<=row['x']<area['rect'][2]-area['rect'][0] and 0<=row['y']<area['rect'][3]-area['rect'][1],
                '点选与后验画布不符')
        check_click(row,target,hwnd,area['hash'])
        previous_shot = shot['tick']
    focus = 'librarySearch' if mode=='uia-canvas-libclear' else clicks[-1][0]
    exact(frame,focus=focus)
    view = data['rounds'][0]
    tree = view['windows'][-1]
    exact(tree,hwnd=int(front))
    node, = [n for n in tree['nodes'] if n['runtime']==view['focus']]
    identity = runtime(view['focus'])
    require(runtime(view['after'])==identity and identity[:3]==(42,int(front),4)
            and isinstance(node['id'],str) and node['id'].split('.')[-1]==focus,
            '外部焦点漂移或指向不同控件')
    exact(node,focus=True,enabled=True,offscreen=False)
    if focus=='librarySearch':
        exact(node,type=50004)
    else:
        area = frame['projection'][focus]
        require(identity==(42,int(front),4,area['id']-2**32), '外部焦点非同一画布')
        exact(node,rect=area['rect'],description=area['description'],type=50026)


def audit_reader(slot,exe,req):
    data=_reader(slot,exe,req,0)
    if req['mode'] in PROJECTIONS:
        rows=[parse(line) for line in read(slot/'events.jsonl').splitlines()]
        frame,=[r for r in rows if r.get('phase')=='canvas']
        samples=[r for r in rows if 'sample' in r]
        windows=[w['hwnd'] for w in data['native']['windows']]
        require(slot.name==req['mode'] and len(samples)==4 and int(frame['hwnd'])==windows[-1]
                and [t['hwnd'] for t in data['timings']]==windows*2, '缺少窗口状态样本')
        for i,row in enumerate(samples):
            require(row['pid']==data['pid'] and row['thread']==data['thread'] and row['front']==frame['hwnd']
                    and same(row['sample'],i) and same(row['generation'],0)
                    and same(row['projection'],frame['projection']) and all(
                        read(slot/f'sample-{i}.{suffix}')==req['nonce'].encode() for suffix in ('ask','ack')),
                    '主窗、焦点代次、同步凭据或状态发生变化')
        previous=data['started']
        for i in range(2):
            begin,end=samples[2*i]['tick'],samples[2*i+1]['tick']
            require(frame['tick']<previous<begin and end<data['finished'], '窗口同步点时序错误')
            for timing in data['timings'][i*len(windows):(i+1)*len(windows)]:
                require(begin<timing['begin']<timing['cached']<timing['walked']<end, '窗口状态取样未夹住冷读')
                begin=timing['walked']
            previous=end
        if req['mode'] in CANVAS_CASES:
            check_canvas_focus(req['mode'],rows,data,frame)
    return data


def audit_interruption(slot,exe,req):
    # 只用于核实指定中断的失败原件，不能作为双轮成功回执。
    return _reader(slot,exe,req,6)


def observe(slot,exe,req,env,proc,launch,active):
    def guard():
        active(req['stamp'])
        require(proc.poll() is None and API.inspect(proc)==launch['child'],'主窗不属于原创建进程')
    while not (slot/'ready').exists():
        code=proc.poll()
        require(code is None, f'窗口声明前目标已退出：{code}')
        require(tick()<req['start']+3*HZ, '目标未按时声明窗口')
        time.sleep(.005)
    start=tick()
    guard()
    require(read(slot/'ready')==req['nonce'].encode(), '本槽声明不符')
    rows=[parse(line) for line in read(slot/'events.jsonl').splitlines()]
    ready,=[r for r in rows if r.get('phase')=='ready']
    child=launch['child']
    require(ready['pid']==proc.pid and rows[0]['run']==req['nonce'] and rows[0]['platform']=='windows'
            and launch['created']<=ready['tick']<=start<req['start']+3*HZ,'观察前目标窗口不符')
    plan=dict(start=start,ready=ready,target=child,request=req)
    claim(slot/'observation.json',plan)
    args=[str(exe.with_name('observe.exe')),req['nonce']]
    deadline=start+5*HZ
    def packet(observer,record):
        guard()
        require(record['owner']==launch['owner'],'不是同一创建者')
        owner=record['owner']
        fields=(req['nonce'],observer.pid,owner['pid'],owner['birth'],record['inherited'],proc.pid,
                child['birth'],ready['thread'],ready['main'],ready['front'],req['stamp'],deadline)
        return ':'.join(map(str,fields)).encode('ascii')
    if req['mode'] in NET_LOSS:
        from priority_net_failure import fail_observation
        fail_observation(slot,exe,req,args,plan,env,deadline,packet,guard,launch)
        return
    code=create(slot,'observer',args,plan,env,deadline,packet)
    if req['mode'] in BINDING_CASES:
        from priority_binding import settle
        require(code==(6 if req['mode'] in INTERRUPTIONS else 0),'绑定读端退出码异常：'+str(code))
        guard()
        settle(slot,exe,req,deadline,guard,launch)
        return
    require(code==0,'冷读端退出码异常：'+str(code))
    audit_reader(slot,exe,req)
    guard()
    require(tick()<deadline,'冷读端超过原五秒')
    with (slot/'observed.tmp').open('xb') as stream:
        stream.write(req['nonce'].encode('ascii'))
    (slot/'observed.tmp').rename(slot/'observed')
