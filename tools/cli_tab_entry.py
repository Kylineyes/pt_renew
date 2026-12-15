"""Windows 页签校准候选。只允许构建、核验槽联测和只读复算；没有桌面放行命令。"""
import _winapi as win
from contextlib import ExitStack
import os
from pathlib import Path
import re
import sys
from time import perf_counter_ns
from uuid import uuid4

SELF = Path(__file__).resolve()
sys.path.insert(0, str(SELF.parent))
import cli_tab_visible as build
from cli_tab_joint import Child, JobEvents, QT, bind_job, dump, event_counts, lock_file, owner
from cli_tab_preload import prepare
from cli_tab_sampler import MODES, STAGES, compile_reader
from h2_candidate import ROOT, parse, pinned, read, require, sha
from h2_ownership import compact, same, tick

BASE = build.BASE.with_name('cli-tab-entry')
BUILD = build.BUILD.with_name('ex030-cli-tab-entry')
CASES = {**dict.fromkeys(MODES, 0), 'wrong-parent':5, 'birth':8, 'image':7, 'expired':9,
         'duplicate':4, 'replay':11, 'broken':4, 'bad-confirm':13, 'timeout':9}
CONSUMED = (*MODES, 'broken', 'bad-confirm', 'timeout')


def paths(version):
    require(re.fullmatch(r'v[1-9][0-9]{0,3}', version), '非法批号')
    slot, dest = BASE/version, BUILD/version
    require(slot.resolve(strict=True)==slot and dest.resolve(strict=True)==dest, '批次目录重定向')
    return slot, dest


def cohort(version, create=False):
    slot, dest = paths(version)
    image = dest/'tab-windows.exe'
    expected = {ROOT/'tools'/name for name in ('build-cli-tab-entry.ps1','cli_tab_visible.py',
        'cli_tab_sampler.py','cli_tab_joint.py','cli_tab_preload.py','audit_cli_tab_visible.py',
        'audit_cli_tab_sampler.py','audit_cli_uia_fields.py')}
    expected.update(ROOT/'tools/ex030_provider'/name for name in (
        'CliTabEntry.cpp','CliTabFocusTest.cpp','CliProbeCommon.h','CliTabSampler.h'))
    expected.update(ROOT/'build/ex030-target'/name for name in ('pt_ui.lib','pt_geometry.lib','pt_core.lib'))
    expected.update((image, ROOT/'tests/FileDialogTestEnvironment.h'))
    raw = read(slot/'files.json')
    rows = parse(raw)
    files = {Path(row['Path']):row['Hash'].lower() for row in rows}
    require(len(files)==len(rows) and files.keys()==expected, '入口来源集合变化')
    for path,digest in files.items():
        pinned(path,digest)
    source = build.source(image,files[image])
    if create:
        compile_reader(dest,dict(os.environ,TEMP=str(dest),TMP=str(dest)),keys_source=source)
    require(read(dest/'KeyReader.cs')==source, '读端非本批派生')
    result = dict(target=files[image], reader=sha(read(dest/'keys-read.exe')), source=sha(source),
                  files=sha(raw), dispatch_allowed=False)
    if create:
        dump(slot/'build.json', result)
    require(same(parse(read(slot/'build.json')),result), '候选批次身份不符')
    return result


def argv(version, case):
    return [str(owner.PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'holder',version,case]


def contract(version, case, nonce, start):
    require(case in CASES and re.fullmatch('[0-9a-f]{32}',nonce) and owner.positive(start), '无窗请求非法')
    return dict(case=case, version=version, nonce=nonce, start=start, script=sha(read(SELF)),
                cohort=cohort(version), query=False)


def plan(folder, req, holder, start):
    case = req['case']
    return dict(mode=case if case in MODES else 'menu', nonce=req['nonce'], slot=folder.as_posix(),
                holder=str(holder['pid']), holder_birth=str(holder['birth']), purpose='verify',
                image='0'*64 if case=='image' else req['cohort']['target'],
                start=str(start-(2*owner.HZ if case=='expired' else 0)))


def message(ticket, case, target):
    raw = compact(dict(ticket,pid=str(target['pid']),birth=str(target['birth']+int(case=='birth')),
                       handle='0' if case=='wrong-parent' else str(target['parent_handle'])))
    return raw+b'\n'+raw if case=='duplicate' else raw


def confirmation(case, raw):
    return b'verify:'+('0'*64 if case=='bad-confirm' else sha(raw)).encode('ascii')


def execute(group, job, folder, dest, env, record, req, holder):
    logs, case = record['children'], req['case']
    prepare(group,job,folder,env,dest/'keys-read.exe',logs)
    record['start'] = tick()
    ticket = plan(folder,req,holder,record['start'])
    owner.claim(folder/'entry.json',ticket)
    if case=='replay':
        owner.claim(folder/'entry-consumed.json',{})
    target = Child(group,job,folder,'target',dest/'tab-windows.exe',[ticket['mode']],env,logs)
    # 只向刚创建的原进程复制只读查询与等待句柄，不按 PID 重新打开进程。
    current = win.GetCurrentProcess()
    log = target.log
    log['parent_handle'] = win.DuplicateHandle(current,current,int(target.proc._handle),0x101000,False,0)
    raw = message(ticket,case,log)
    log.update(packet=sha(raw), sent=tick())
    target.send(raw+b'\n')
    if case not in CONSUMED:
        return
    receipt = target.receive(perf_counter_ns()+3_000_000_000)
    require(receipt==b'consumed:'+sha(raw).encode() and read(folder/'entry-consumed.json')==raw,
            '消费回执与原交接不符')
    log['received'] = tick()
    if case=='timeout':
        target.proc.wait(timeout=4)
    elif case!='broken':
        ack = confirmation(case,raw)
        require(log['received']<record['start']+2*owner.HZ, '确认前已过期')
        target.send(ack+b'\n')
        log.update(confirmed=tick(), confirmation=ack.decode())


def review(folder, req, holder, record):
    case = req['case']
    logs = record['children']
    require(tuple(logs)==(*STAGES,'target') and record['query'] is False and 'error' not in record
            and record['request']==sha(compact(req)) and record['job_owner']==holder['pid']
            and record['owner_birth']==holder['birth'] and record['job_active']==1 and record['job_terminated']==0,
            '持有者、原请求或作业终态不符')
    counts = event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(len(counts)==len(logs) and all(counts.get(c['pid'])==1 for c in logs.values()), '进程事件不全')
    target = logs['target']
    for name, child in logs.items():
        is_target = name=='target'
        expected = CASES[case] if is_target else 24
        require(child['same_user'] is child['medium'] is child['eof'] is True and child['session']==target['session']
                and child['image']==req['cohort']['target' if is_target else 'reader'] and child['forced'] is False
                and child['handle']==child['wait_handle'] and child['object']==child['wait_object']
                and child['started']<=child['created']<child['ended'] and type(child['wait']) is int
                and child['wait']==expected and child['extra']==0 and 'close_error' not in child
                and not read(folder/(name+'.err')), '原等待、映像或错误流异常：'+name)
        if not is_target:
            require(child['args']==[name,'batch'] and child['created']<=child['ready']<=target['started']
                    and target['ended']<=child['ended'] and 'clock' not in child and read(folder/(name+'.out'))==
                    f"{name}-batch:{child['pid']}:query=false\n".encode(), '非原九读端无窗预热')
    start = record['start']
    ticket = plan(folder,req,holder,start)
    raw = message(ticket,case,target)
    require(owner.positive(target['parent_handle']) and target['args']==[ticket['mode']]
            and req['start']<=start<=target['sent']<start+2*owner.HZ and target['packet']==sha(raw)
            and read(folder/'entry.json')==compact(ticket), '入口声明或管道原文变化')
    consumed = folder/'entry-consumed.json'
    output = read(folder/'target.out')
    if case in CONSUMED:
        require(read(consumed)==raw and output==b'consumed:'+sha(raw).encode()+b'\n'
                and target['sent']<=target['received']<start+2*owner.HZ, '缺独占消费或确认迟到')
    else:
        require(not output and 'received' not in target and (read(consumed)==b'{}' if case=='replay'
                else not consumed.exists()), '拒绝后仍有消费或回执')
    if case in MODES or case=='bad-confirm':
        require(target['confirmation']==confirmation(case,raw).decode()
                and target['received']<=target['confirmed']<start+2*owner.HZ, '确认绑定或时间错误')
    else:
        require('confirmed' not in target and 'confirmation' not in target, '拒绝后仍发出确认')
    if case=='timeout':
        require(record['collected']>=start+2*owner.HZ, '未到截止')


def worker(version, case):
    slot, dest = paths(version)
    req = owner.load(slot/(case+'-request.json'))
    launch = owner.receive_parent(slot,case,argv(version,case),req)
    require(same(req,contract(version,case,req['nonce'],req['start'])), '原请求变化')
    folder = slot/('verify-'+req['nonce'])
    folder.mkdir()
    env = dict(os.environ, QT_QPA_PLATFORM='windows', QT_PLUGIN_PATH=str(QT/'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(QT/'plugins/platforms'), QT_FORCE_STDERR_LOGGING='1',
               TEMP=str(folder), TMP=str(folder), PATH=str(QT/'bin')+';'+os.environ['PATH'])
    record = dict(children={}, query=False, request=launch['request'], owner_birth=launch['child']['birth'])
    job = bind_job()
    with ExitStack() as stack:
        events = JobEvents(stack,job)
        lock_file(stack,dest/'tab-windows.exe',req['cohort']['target'])
        lock_file(stack,dest/'keys-read.exe',req['cohort']['reader'])
        try:
            with ExitStack() as group:
                execute(group,job,folder,dest,env,record,req,launch['child'])
        except Exception as exc:
            record['error'] = repr(exc)
            raise
        finally:
            events.collect(record)
            record['collected'] = tick()
            dump(folder/'joint.json',record)
    review(folder,req,launch['child'],record)
    owner.parent_identity(launch['inherited'],launch['owner'])
    return record['children']['target']['wait']


def audit(version, case):
    slot,_ = paths(version)
    req = owner.load(slot/(case+'-request.json'))
    require(same(req,contract(version,case,req['nonce'],req['start'])), '原批次或请求不符')
    launch,end = owner.verify_wait(slot,case,argv(version,case),req,req['start']+30*owner.HZ,CASES[case])
    folder = slot/('verify-'+req['nonce'])
    require(folder.resolve(strict=True)==folder,'核验槽重定向')
    record = owner.load(folder/'joint.json')
    require(launch['created']<=record['start']<record['collected']<=end['end'], '两层等待时序错误')
    review(folder,req,launch['child'],record)
    return record


def main(action, version):
    if action=='build':
        print(cohort(version,True))
        return
    require(action in ('check','audit'), '只支持无窗核验和审核')
    owner.validate_clock()
    slot,_ = paths(version)
    for case,code in CASES.items():
        if action=='check':
            req = contract(version,case,uuid4().hex,tick())
            dump(slot/(case+'-request.json'),req)
            wait = owner.create(slot,case,argv(version,case),req,os.environ.copy(),req['start']+30*owner.HZ,
                                lambda proc,launch:compact(launch))
            require(wait==code,'原持有者异常：'+case)
        result = audit(version,case)
        print(case,result['job_children'],result['children']['target']['wait'],flush=True)


if __name__=='__main__':
    if len(sys.argv)==4 and sys.argv[1]=='holder' and sys.argv[3] in CASES:
        sys.exit(worker(*sys.argv[2:]))
    require(len(sys.argv)==3,'需要操作和批号')
    main(*sys.argv[1:])
