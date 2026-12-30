"""独立 Windows／离屏 Qt 进程内验证。仅接受新批；不提供正式 CLI、H2 或异步门闩放行。"""
import os
from pathlib import Path
import re
import sys
import time
import uuid

SELF = Path(__file__).resolve()
ROOT = SELF.parents[1]
sys.path[:0] = [str(SELF.parent), str(SELF.parent/'ex030_provider')]
from cli_tab_holder import active, check_machine, sources
from guest_runtime import digest
from h2_candidate import parse, read, require, sha
from h2_late_offline import environment
from h2_ownership import claim, compact, create, HZ, load, tick, validate_clock, verify_wait
from priority_uia import BINDING_CASES, NET_LOSS, PROJECTIONS, STATE_CASES, CANVAS_CASES, PASSIVE_CASES, HELP_CASES
from priority_net_selection import TARGETS, INVALID, LAYOUT, LONG_NET, audit_selection

BASE = ROOT/'.local-analysis/priority-one'
QT = Path.home()/'scoop/apps/qt6-msvc/6.12.0'
INPUT = Path.home()/'orca/workspaces/pt_renew/review-tools-20261210/.local-analysis/isolated-acceptance'
PINS = {'A.PCB':'7bb829861f68a08f7e3c63a86257e01ef491edbf9586dcaa8e092f3c3f9ad12e',
        'B.PCB':'92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd',
        'A.NET':'9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87',
        'MIXED.PCB':'a8752c9ae844904d05dd2fdcd909365b59d76daba2686a2bf287e8314f315840',
        'OWN.LIB':'44dba6001867150936b95b071109ff847d459914cabd8f27eb589088bb897818'}
OFFLINE = ('extreme','placement','tabs','early','late','edges')
# 离屏后端拖动后不恢复活动窗。仅显式诊断该拒绝，不加入默认离屏回归。
NOTICES = ('notice-wide','notice-narrow')
OFFLINE_DIAGNOSTICS = ('stacked','lib-choose','switch-preview','switch-params') + NOTICES
UIA_CASES = ('uia-main','uia-dirty','uia-tab','native-uia-net') + tuple(
    case for case in BINDING_CASES if case not in NET_LOSS) + NET_LOSS + PROJECTIONS
WORKER_CASES = ('net-control','net-delete','copper-control','copper-delete')
WORKER_PINS = {'ONE.PCB':'70ef48d9fac7fd03f5e11a417e07f6aa052b6e007397ae0c7cdb67db3a0d4dfc',
               'A.NET':'0da80a2084c51afccae3a1d7ef37077bf8b784556057afa215057e2a16f93049',
               'B.NET':'40d88df3f67044fbd76a8a7b320c77bd82269e8664a6d4e709836a0ab0151aa5'}
STATE_PINS = {**PINS, 'INVALID.NET':sha(INVALID)}
SELECTION_PINS = {**WORKER_PINS, 'B.PCB':PINS['B.PCB'], 'INVALID.NET':sha(INVALID)}
LAYOUT_PINS = {**SELECTION_PINS,LONG_NET:WORKER_PINS['A.NET']}
SELECTION_CASES = tuple(TARGETS) + LAYOUT
SESSION_CASES = ('session-clean','session-dirty')
VISIBLE = ('extreme','placement','tabs','session-cancel','session-allow','edges','native-cancel','native-replace','stacked',
           'lib-choose','native-lib','native-lib-open','switch-preview','switch-params') + WORKER_CASES + UIA_CASES + SELECTION_CASES + NOTICES


def input_file(name):
    group = 'ex029-reason-live' if name in ('MIXED.PCB','OWN.LIB') else 'ex030-cli-live'
    return INPUT/group/'inputs'/name


def worker_sources(version, write=False):
    from priority_async import derived
    require(re.fullmatch(r'v[1-9][0-9]{0,3}',version), '版本号无效')
    build=ROOT/'build/priority-one'/version
    require(build.resolve()==build, '工作线程派生路径变化')
    paths=[]
    for name,body in derived():
        target=build/name
        if write:
            with target.open('xb') as stream:
                stream.write(body)
        require(target.resolve()==target and read(target)==body, '工作线程派生结果不符')
        paths.append(target)
    return paths


def worker_input(name):
    return BASE/'async/v1/net-delete'/name


def cohort(version, *, source=input_file):
    require(re.fullmatch(r'v[1-9][0-9]{0,3}',version), '版本号无效')
    exe = ROOT/'build/priority-one'/version/'priority.exe'
    slot = BASE/version
    require(exe.resolve()==exe and slot.resolve()==slot, '候选或证据路径重定向')
    files = load(slot/'files.json')
    if len(files)==16:
        extras=[SELF.parent/'priority_net_selection.py',ROOT/'src/io/LegacyNetlistReader.cpp',ROOT/'src/ui/NetlistBrowser.cpp']
        require([Path(p['Path']) for p in files[13:]]==extras, '选入诊断材料不符')
        require(all(digest(worker_input(k))==v for k,v in WORKER_PINS.items()), '选入诊断输入不符')
    if len(files)==17:
        headers=['QtGui/6.12.0/QtGui/private/qguiapplication_p.h','QtGui/6.12.0/QtGui/private/qsessionmanager_p.h',
                 'QtGui/6.12.0/QtGui/qpa/qplatformsessionmanager.h','QtCore/6.12.0/QtCore/private/qobject_p.h']
        require([Path(p['Path']) for p in files[13:]]==[QT/'include'/h for h in headers], '会话探针头文件不符')
    if len(files)==21:
        extras=[SELF.parent/'priority_async.py', SELF.parent/'PriorityGate.h', ROOT/'src/io/LegacyNetlistReader.cpp',
                ROOT/'src/geometry/CopperConnectivity.cpp', ROOT/'src/ui/NetlistBrowser.cpp', *worker_sources(version)]
        require([Path(p['Path']) for p in files[13:]]==extras, '工作线程材料不符')
        require(all(digest(worker_input(k))==v for k,v in WORKER_PINS.items()), '工作线程原始输入不符')
    if len(files)==19:
        extras=[SELF.parent/'PriorityUia.cpp', SELF.parent/'priority_uia.py', QT/'bin/Qt6Core.dll',
                SELF.parent/'priority_uia_fields.py', SELF.parent/'priority_binding.py', SELF.parent/'priority_net_failure.py']
        require([Path(p['Path']) for p in files[13:]]==extras, '只读端来源变化')
        reader=exe.with_name('observe.exe')
        require(reader.resolve()==reader and digest(reader)==read(slot/'observer.txt').decode().strip().lower(), '读端映像变化')
    require(len(files) in (13,16,17,19,21) and all(digest(Path(p['Path']))==p['Hash'].lower() for p in files), '构建来源变化')
    require(digest(exe)==read(slot/'image.txt').decode().strip().lower(), '探针摘要变化')
    require(all(digest(source(k))==v for k,v in PINS.items()), '只读输入变化')
    deps = {str(p):digest(p) for p in [SELF, *sources(), SELF.parent/'ex030_provider/h2_late_offline.py']}
    if len(files)==19:
        deps[str(reader)]=digest(reader)
        for path in (SELF.parent/'priority_candidate.py', SELF.parent/'priority_net_selection.py'):
            deps[str(path)]=digest(path)
    inputs=LAYOUT_PINS if len(files)==16 else WORKER_PINS if len(files)==21 else PINS
    if len(files)==19:
        inputs=STATE_PINS
    return exe, sha(compact(dict(files=files, exe=digest(exe), inputs=inputs, deps=deps)))


def approve(base, batch, pin, materials, worker_build=False, cold=False, selection=False):
    check_machine(True)
    require(os.environ.get('PI_PROVIDER')=='cyxbmw' and os.environ.get('PI_MODEL')=='gpt-6.2-sol'
            and os.environ.get('PI_REASONING_LEVEL')=='high', '操作者模型不符')
    raw = read(base/'permit.json')
    permit = parse(raw)
    now = time.time_ns()
    require(sha(raw)==pin and permit['task']=='priority-one' and permit['batch']==batch
            and permit['operator']==os.environ['PI_SESSION_ID']!=permit['coordinator']
            and permit['issued']<=now<permit['until']<=permit['issued']+120_000_000_000
            and permit['materials']==materials and permit['cases'] and isinstance(permit['cases'],list)
            and all((case in WORKER_CASES)==worker_build and (case in UIA_CASES)==cold
                    and (case in SELECTION_CASES)==selection for case in permit['cases'])
            and permit['cases']==[case for case in VISIBLE if case in permit['cases']], '操作者、许可或期限不符')
    if any(case in PROJECTIONS for case in permit['cases']):
        from priority_candidate import verify
        require(any(set(permit['cases'])<=set(group) for group in (STATE_CASES,CANVAS_CASES,PASSIVE_CASES,HELP_CASES)),
                '当前状态对照不得混批')
        exe=ROOT/'build/priority-one'/base.parent.name/'priority.exe'
        verify(base.parent/'comparison.json',permit['comparison'],exe,materials)
        require(time.time_ns()<permit['until'], '比对后许可已过期')
    stamp = active()
    claim(base/'consumed.json', dict(pin=pin,stamp=stamp,at=now))
    return stamp, permit['cases']


def selection_pins(mode):
    if mode in LAYOUT and mode.endswith('-long'):
        return LAYOUT_PINS
    return SELECTION_PINS


def audit_notice(rows, mode, live):
    narrow=mode=='notice-narrow'
    stages=[r for r in rows if 'phase' in r or 'field' in r]
    require(mode in NOTICES and [r.get('phase',r.get('field')) for r in stages]==[
        'board','fileInfoText','netlistDetails','board-digests','board-hit',
        'library','library-hit','libraryDetails','library-digest','returned'], '画布或摘要阶段不符')
    keys=[r for r in rows if 'key' in r]
    require([r['focus'] for r in keys]==([] if live else ['fileInfoText','netlistDetails','libraryDetails'])
            and all(r['key']==67 and r['modifiers']==0x04000000 and r['active'] is True and r['popup'] is False
                    for r in keys), '离屏复制目标或现场按键不符')
    for i,name in [(1,'B.PCB'),(2,'A.NET'),(7,'OWN.LIB')]:
        r=stages[i]
        require(r['hash']==PINS[name] and r['copied']==('' if live else PINS[name]) and r['visible']==65
                and 0<=r['scroll']<=r['bottom'] and r['height']>0, '摘要未完整选中或复制方式不符')
    require(stages[0]['window']==([1100,760] if narrow else [1440,850])
            and stages[0]['hwnd']!=stages[5]['hwnd'], '主窗或库窗口不符')
    for indices,source,expected in [
            ((0,3,4,9),'B.PCB','当前工作副本 · 5 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出'),
            ((5,6,8),'OWN.LIB','LIB 只读预览 · 1 个图元 · 未放置到板图，不支持编辑或保存')]:
        first=stages[indices[0]]
        x,y,w,h=first['area']
        px,py=first['point']
        iw,ih=first['ink']
        # 同样的主窗尺寸，离屏和 Windows 样式的停靠区与分隔条宽度不同。
        narrow_width=(402 if live else 424) if source=='B.PCB' else 360
        require(all(type(v) is int for v in (x,y,w,h,px,py,iw,ih,first['single']))
                and 0<=x<=px<x+w<=first['window'][0] and 0<=y<=py<y+h<=first['window'][1]
                and 0<iw<=w-32 and 0<ih<=44 and (w==narrow_width if narrow else w>=700), '提示越界或窗口宽度不符')
        text=first['notice']
        require(text.replace('\n',' · ')==expected and text.count('\n')==int(first['single']>w-32), '说明缺字或分行错误')
        for i in indices:
            r=stages[i]
            require(r['revision']==2 and r['hash']==PINS[source] and r['track'] is (i in (4,6,8,9))
                    and all(r[k]==first[k] for k in ('hwnd','notice','window','area','point','ink','single')),
                    '画布、来源或点选变化')


def audit(slot, mode, exe, materials, live):
    req = load(slot/'request.json')
    require(req['materials']==materials and req['live'] is live and req['mode']==mode and
            re.fullmatch('[a-f0-9]{32}',req['nonce']), '请求不符')
    board = input_file('A.PCB')
    if 'synthetic' in req:
        require(not live and re.fullmatch(r'qa-inputs-[a-z0-9_]{8}', req['synthetic']), '非离屏合成输入')
        board = BASE / req['synthetic'] / 'A.PCB'
    args = [str(exe), mode, req['nonce'], str(board)]
    launch, end = verify_wait(slot,'target',args,req,req['start']+12*HZ,0)
    rows = [parse(raw) for raw in read(slot/'events.jsonl').splitlines()]
    require(rows[0]['run']==req['nonce'] and rows[0]['mode']==mode and rows[0]['qt']=='6.12.0'
            and rows[0]['platform']==('windows' if live else 'offscreen') and rows[-1]['closed'] is True,
            '探针场景、平台或退出不符')
    require(all(launch['created']<=r['tick']<end['end'] and r['pid']==launch['child']['pid']
                and '失败行' not in r and '超时' not in r for r in rows), '事件身份、时间或结果异常')
    require(all(a['tick']<=b['tick'] for a,b in zip(rows,rows[1:])), '事件倒序')
    shots = [r for r in rows if 'elapsed' in r]
    require(all(0<r['elapsed']<HZ//2 for r in shots),'采样超时')
    actual = {p.stem:digest(p) for p in slot.glob('*.png')}
    require(actual==({r['phase']:r['sha'] for r in shots} if live else {}) and
            (not live or len(actual)==len(shots)), '截图不符')
    pins=WORKER_PINS if mode in WORKER_CASES else PINS
    if mode in STATE_CASES:
        require(live, '外部状态对照仅适用于 Windows')
        pins=STATE_PINS
    if mode in NOTICES:
        audit_notice(rows,mode,live)
    if mode in SELECTION_CASES:
        require(live, '原生选入仅适用 Windows')
        pins=selection_pins(mode)
        audit_selection(rows,slot,mode,pins,materials=materials)
    require(all(digest(slot/k)==v for k,v in pins.items() if k!='A.PCB'), '副本变化')
    return [r['phase'] for r in rows if 'phase' in r]


def run(version,batch,pin=None,offline_cases=OFFLINE):
    if pin is not None:
        return run_batch(version,batch,pin,offline_cases)
    from qa_fixtures import isolated_priority
    with isolated_priority(BASE, PINS) as folder:
        return run_batch(version,batch,None,offline_cases,folder)


def run_batch(version,batch,pin,offline_cases,folder=None):
    validate_clock()
    live=pin is not None
    require(live == (folder is None), '现场和离屏输入不得互换')
    board_source = input_file if live else folder.joinpath
    exe,materials=cohort(version,source=board_source)
    count=len(load(BASE/version/'files.json'))
    session_build,worker_build,cold=count==17,count==21,count==19
    selection=count==16
    require(live or not selection,'原生选入仅适用独立 Windows 诊断')
    require(live or not cold,'冷读端只适用独立 Windows 预检')
    require(live or all((case in WORKER_CASES)==worker_build for case in offline_cases),'工作线程诊断构建不符')
    require((not live and set(offline_cases)<=set(SESSION_CASES)) if session_build else
            not set(offline_cases).intersection(SESSION_CASES), '测试模式与离屏会话构建不符')
    require(re.fullmatch(('windows-' if live else 'offline-')+'[a-z0-9]{1,32}',batch),'批号不符')
    base=BASE/version/batch
    require(base.resolve()==base, '证据槽重定向')
    if not live:
        base.mkdir()
    stamp,cases=approve(base,batch,pin,materials,worker_build,cold,selection) if live else (0,offline_cases)
    pins,source=(WORKER_PINS,worker_input) if worker_build else (PINS,board_source)
    if selection:
        def source(name):
            if name==LONG_NET:
                return worker_input('A.NET')
            return worker_input(name) if name in WORKER_PINS else input_file(name)
    for mode in cases:
        if selection:
            pins=selection_pins(mode)
        elif mode in STATE_CASES:
            pins=STATE_PINS
        slot=base/mode
        slot.mkdir()
        for k,v in pins.items():
            if k!='A.PCB':
                with (slot/k).open('xb') as f:
                    f.write(INVALID if k=='INVALID.NET' else read(source(k)))
                require(digest(slot/k)==v,'副本不符')
        env=environment(slot)
        env.update(QT_PLUGIN_PATH=str(QT/'plugins'), QT_QPA_PLATFORM_PLUGIN_PATH=str(QT/'plugins/platforms'),
                   QT_QPA_PLATFORM='windows' if live else 'offscreen', PATH=str(QT/'bin')+os.pathsep+env['PATH'])
        if live:
            active(stamp)
        nonce=uuid.uuid4().hex
        req=dict(start=tick(),nonce=nonce,mode=mode,materials=materials,live=live,stamp=stamp)
        if not live:
            req['synthetic'] = folder.name
        claim(slot/'request.json',req)
        args=[str(exe),mode,nonce,str(board_source('A.PCB'))]
        def packet(proc,launch):
            if live:
                active(stamp)
            require(tick()-req['start']<2*HZ, '创建超时')
            return (f'{mode}:{os.getpid()}:{proc.pid}:{nonce}:{stamp}:'
                    f'{launch["inherited"]}:{launch["owner"]["birth"]}:{req["start"]}').encode('ascii')
        def bound_native(proc,launch,raw):
            # 不依赖 GUI 事件循环。仅限本父进程保留原始句柄的独立测试子进程。
            import subprocess
            try:
                proc.wait(timeout=max(0,(req['start']+9*HZ-tick())/HZ))
            except subprocess.TimeoutExpired:
                proc.terminate()
                raise
        after=bound_native if mode.startswith('native-') or mode=='lib-choose' else None
        if cold:
            from priority_uia import observe
            def after(proc,launch,raw):
                try:
                    observe(slot,exe,req,env,proc,launch,active)
                finally:
                    if mode.startswith('native-'):
                        bound_native(proc,launch,raw)
        code=create(slot,'target',args,req,env,req['start']+12*HZ,packet,after=after)
        require(code==0, f'{mode} 探针退出 {code}')
        if live:
            active(stamp)
        phases=audit(slot,mode,exe,materials,live)
        if mode in NET_LOSS:
            from priority_net_failure import audit_failure
            print(mode,audit_failure(slot,exe,req),flush=True)
        elif mode in BINDING_CASES:
            from priority_binding import audit_binding
            print(mode,audit_binding(slot,exe,req),flush=True)
        print(mode,phases,flush=True)
        require(cohort(version,source=board_source)==(exe,materials), '探针或材料变化')
    if any(case in PROJECTIONS for case in cases):
        from priority_candidate import verify
        permit=read(base/'permit.json')
        require(sha(permit)==pin,'状态对照许可变化')
        verify(base.parent/'comparison.json',parse(permit)['comparison'],exe,materials)
    if any(case in NET_LOSS for case in cases):
        # 仅负对照矩阵全部核完才返回 10；不能被上层误当作正常观察成功。
        print('无回执对照已核，原观察仍失败',flush=True)
        raise SystemExit(10)


if __name__=='__main__':
    action,version,*args=sys.argv[1:]
    if action=='materials' and not args:
        print(cohort(version)[1])
    elif action=='compare' and not args:
        from priority_candidate import snapshot
        exe,materials=cohort(version)
        base=BASE/version
        require(len(load(base/'files.json'))==19,'需要独立双进程冷读构建')
        path=base/'comparison.json'
        claim(path,snapshot(exe,materials))
        print(digest(path))
    elif action=='derive' and not args:
        worker_sources(version,write=True)
    elif action=='offline' and args:
        selected=args[1:] or OFFLINE
        require(set(selected)<=set(OFFLINE+OFFLINE_DIAGNOSTICS+SESSION_CASES+WORKER_CASES) and len(set(selected))==len(selected),'未知离屏实验')
        run(version,args[0],offline_cases=selected)
    elif action=='windows' and len(args)==2:
        run(version,*args)
    else:
        raise SystemExit('须指定材料核对、离屏新批次或受权 Windows 批次')
