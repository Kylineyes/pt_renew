"""单次自有 Qt 窗口的冷 UIA 只读对照。非旧客户端、非交互授权或竞争放行。"""
from pathlib import Path
import time

from h2_candidate import parse, read, require
from h2_ownership import API, HZ, claim, compact, create, load, tick, verify_wait


def audit_reader(slot,exe,req):
    plan=load(slot/'observation.json')
    start=plan['start']
    end=start+5*HZ
    target=load(slot/'target-created.json')
    identity=target['child']
    argv=[str(exe.with_name('observe.exe')),req['nonce']]
    launch,receipt=verify_wait(slot,'observer',argv,plan,end,0)
    rows=[parse(line) for line in read(slot/'events.jsonl').splitlines()]
    ready,=[r for r in rows if r.get('phase')=='ready']
    require(plan==dict(start=start,ready=ready,target=identity,request=req) and launch['owner']==target['owner']
            and target['created']<=ready['tick']<=start<req['start']+3*HZ, '主窗声明、请求或父级变化')
    data=load(slot/'uia.json')
    require(data['reader']==launch['child']['pid'] and data['pid']==identity['pid'] and data['thread']==ready['thread']
            and data['birth']==str(identity['birth']) and Path(data['image'])==exe and data['nonce']==req['nonce']
            and data['deadline']==end and launch['created']<=data['started']<data['finished']<receipt['end']<end,
            '读端、被观察进程、时钟或原等待不符')
    require(data['initialized'] in (0,1) and data['uninitialized'] is True and data['restored'] is True,
            'COM 或 DPI 收尾不符')
    main,front=int(ready['main']),int(ready['front'])
    expected=[main] if req['mode']=='uia-main' else [main,front]
    require(len(set(expected))==len(expected) and data['native']['front']==front
            and [w['hwnd'] for w in data['native']['windows']]==expected,'前景与主窗、模态归属不符')
    rounds=data['rounds']
    require(len(rounds)==2 and data['same'] is True and rounds[0]==rounds[1]
            and [r['hwnd'] for r in rounds[0]['windows']]==expected,'双轮 UIA 窗口字段变化')
    return data


def observe(slot,exe,req,env,proc,launch,active):
    def guard():
        active(req['stamp'])
        require(proc.poll() is None and API.inspect(proc)==launch['child'],'主窗不属于原创建进程')
    while not (slot/'ready').exists():
        require(proc.poll() is None and tick()<req['start']+3*HZ, '目标未按时声明窗口')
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
    code=create(slot,'observer',args,plan,env,deadline,packet)
    require(code==0,'冷读端退出码异常：'+str(code))
    audit_reader(slot,exe,req)
    guard()
    require(tick()<deadline,'冷读端超过原五秒')
    with (slot/'observed.tmp').open('xb') as stream:
        stream.write(req['nonce'].encode('ascii'))
    (slot/'observed.tmp').rename(slot/'observed')
