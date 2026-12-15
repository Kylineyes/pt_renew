"""正式 H2 的独立父级只读审核。不能签发批准、补写证据、启动现场或重试。"""
import argparse
import json
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_live_owner import ENTRY, INPUT_PIN, EVIDENCE, NAMES, settle, check_inputs
from h2_live_gate import ONCE, confirmation, locations, pins, sources, validate
from h2_candidate import parse, pinned, require, sha
from h2_channel import FRAMES, IMAGES
from h2_coordinator import Context, check_binding
from h2_dual import ACTIONS, HZ
from h2_entry_check import PIN, compact
from h2_observe import Stream
from h2_ownership import positive, same
from h2_operator import audit_operator
from h2_operator_chain import folder, read_start
from h2_replay import BUTTONS, CATALOG, STREAMS, Replay, blob, channels, obj, order
from h2_reviews import EXPECTED, CONSUMED, declaration
from h2_runtime import ROOT
from h2_warm import (DEST, HELLO, RUNTIME_PIN, RECORD, check_binding as check_runtime,
                     check_package, qualification, verify)
from guest_probe import accept_ready
from guest_runtime import digest, inventory
from p2_continuation import regular
from pve_probe import fresh_profile
from read_main import load_checks
from read_route import NODE_REL


def expected_files():
    slot={*NAMES,'holder.log','holder-created.json','holder-exit.json','holder.once','target.log',
          'target-created.json','target-exit.json','entry.json','entry-consumed.json','provider-used.sha256',
          'events.jsonl','pulse.jsonl',EXPECTED,CONSUMED,'routing.json','hello.raw','prompts.log','owner.json','settled.json'}
    root=set()
    trace={'provider-start.json','provider-terminated.json','provider-exit.json','provider-ready.raw','provider.stderr',
           'runtime-start.stderr','runtime-tail.stderr','first-read.qpc'}
    for n,frame in enumerate(FRAMES,1):
        label=frame.label
        trace.update((f'request-{n}.raw',f'response-{n}.raw',f'rpc-{n}.json',f'sent-{n}.json',f'received-{n}.json'))
        if n==1:
            continue
        trace.update((label+'.guard',label+'.sent'))
        trace.update(f'catalog-{n-1}-{key}.json' for key in CATALOG)
        if n in ACTIONS:
            root.add(label+'.used')
            trace.add(label+'.qpc')
            if n in BUTTONS:
                trace.update((label+'.observe',label+'-pair.json'))
        else:
            slot.add(label+'.json')
            slot.update(label+'.'+k+'.'+suffix for k in channels(n) for suffix in STREAMS)
            if n in IMAGES:
                slot.update(label+s for s in ('.png','.request.json','.request.ready','.ack.json'))
    return slot,root,trace


def file_set(folder,names,directories=()):
    require(folder.resolve(strict=True)==folder and folder.is_dir(),'证据目录重定向')
    paths=list(folder.iterdir())
    for p in paths:
        require(not p.is_symlink() and not p.is_junction() and (not p.is_dir() or p.name in directories),
                '证据含重定向或未知目录：'+p.name)
    require({p.name for p in paths if not p.is_dir()}==names,'证据有缺件、重复投递或额外文件：'+folder.name)
    return {name:digest(regular(folder/name)) for name in sorted(names)}


def seal(slot,root):
    # 只核业务原件；用户配置与临时编译缓存不作为回放来源。运行时整包另外按同批清单核对。
    files,used,trace=expected_files()
    dirs={'cache','config','data','home','local','profile','roaming','tmp'}
    shots=root/'tmp/orca-computer-use'
    images={obj(slot/(label+'.cli.raw'))['id']+'-screenshot.png' for label in IMAGES.values()}
    require(len(images)==4,'原图调用标识重复')
    if (shots/'.last-cleanup').exists():
        images.add('.last-cleanup')
    work=folder(slot.name)
    operator={'request.json','watch-created.json','watch.log','watch.once','watch.ready',
              'outer-created.json','outer.log','outer.once','outer-exit.json','end.json'}
    operator.update(label+ext for label in IMAGES.values() for ext in ('.offered','.attempt'))
    result=[file_set(slot,files,dirs),file_set(root,used,dirs|{'Microsoft','orcad','runtimes','trace','bin'}),
            file_set(root/'trace',trace),file_set(shots,images),file_set(work,operator)]
    return sha(compact(result))


def runtime(root,data,record):
    check_runtime(record.get('binding'))
    check_package(data)
    return runtime_layout(root,data,record)


def runtime_layout(root,data,record):
    ready=record['ready']
    ids=record['identities']
    server=record['runtime']
    pid=server['pid']
    runtime_id=accept_ready(compact(ready),pid)['runtimeId']
    trace=root/'trace'
    require(pid==ready['pid']==record['server']==ids['runtime']['pid'] and server['original_handle'] is True and
            positive(server['handle']) and server['birth']==ids['runtime']['birth'] and Path(server['image'])==root/NODE_REL
            and ids['provider']['image']==parse(pinned(regular(ROOT/HELLO/'read.json'),RECORD))['identities']['provider']['image'] and
            ids['runtime']['image']==ids['sidecar']['image']==data['node'] and
            record['launcher']['image']==data['slot']['bin/orca.exe'],'常驻身份、握手进程或管道变化')
    cfg=f"node={root/NODE_REL}\ncli={root/'orcad/out/cli/index.js'}\nuser-data={root/'profile'}\n".encode()
    require(inventory(root/'orcad')==data['slot'] and digest(root/NODE_REL)==data['node'] and
            inventory(root/'bin')=={'runtime.ps1':data['script'],'read-clock.node':data['clock'],
                'orca.exe':data['slot']['bin/orca.exe'],'orca-launcher.cfg':sha(cfg)},'运行时、启动配置或清单不符')
    diagnostic=blob(trace/'runtime-start.stderr')
    require(fresh_profile(diagnostic) and sha(diagnostic)==record['startup_stderr'] and
            not blob(trace/'runtime-tail.stderr') and not blob(trace/'provider.stderr') and
            blob(trace/'provider-ready.raw') in (b'{"ready":true}\n',b'{"ready":true}\r\n'),'启动记录、就绪或错误流异常')
    return runtime_id


def authority(name):
    pins()
    slot,root,plan,grant=locations(name)
    raw=blob(plan)
    approved=blob(grant)
    g=parse(approved)
    # 审核在原期限之后也可只读进行。批准的有效性须按实际创建时钟复算，绝不改用回放时钟。
    launch=obj(slot/'holder-created.json')
    request,approval=validate(name,raw,approved,g['operator'],Path(g['journal']),sources(),launch['start'])
    confirmation(approval,preparing=False)
    require(same(obj(ONCE),request),'未独占本次现场')
    return slot,root,raw,request,approval


def review(name):
    slot,root,plan,request,approval=authority(name)
    before=seal(slot,root)
    check_runtime(request.get('binding'))
    data=verify(RUNTIME_PIN)
    qualification(data)
    check_inputs(slot,parse(pinned(EVIDENCE/'manifest.json',INPUT_PIN)))
    waits=settle(request)
    outer_wait=audit_operator(request)
    require(same(waits,obj(slot/'settled.json')),'外层原等待结算与复算不符')
    record=obj(slot/'owner.json')
    runtime_id=runtime(root,data,record)
    audit=load_checks()[0]
    ctx=Context(audit,slot,root,request['plan'],approval['operator'],regular(Path(approval['journal'])),request['start'],
                record['target'],record['thread'],runtime_id,parse(pinned(ENTRY/'manifest.json',PIN)))
    target=obj(slot/'target-created.json')
    entry=blob(slot/'entry-consumed.json')
    permit=dict(approval,holder=dict(target['owner'],inherited=target['inherited']),entry=sha(entry))
    check_binding(ctx,plan,entry,permit,record['handshake_qpc']['provider_received'])
    require(same(record['input_stamp'],approval['stamp']),'初始输入标记不属于本次批准')
    token=declaration(slot,ctx.target,blob(slot/EXPECTED),consumed=True)
    events=Stream(slot/'events.jsonl',1024*1024).update(final=True)
    pulses=Stream(slot/'pulse.jsonl',48*1024*1024).update(final=True)
    replay=Replay(ctx,record,events,pulses,token)
    result=replay.run()
    final=int(events[-1]['qpc'])
    provider=obj(root/'trace/provider-terminated.json')
    order(target['created'],int(events[0]['qpc']),int(pulses[0]['qpc']),int(pulses[-1]['qpc']),final)
    order(max(final,replay.end),provider['exited'],obj(slot/'target-exit.json')['end'])
    prompts=['请直接 read 原图并据实判断： '+(slot/(label+'.png')).as_posix() for label in IMAGES.values()]
    require(blob(slot/'prompts.log').decode('utf-8').splitlines()==prompts,'缺原图提示或出现多余操作')
    require(seal(slot,root)==before and authority(name)==(slot,root,plan,request,approval),'回放期间原件或授权变化')
    return dict(result,run=name,waits=waits['waits'],outer_wait=outer_wait,remaining=waits['remaining'],children=waits['children'],
                evidence=before,review_pending=False,passed=True)


def failure(slot,root,request,*,outer=None):
    """拒绝专用：只记录已见事实，缺等待不当作退出，不以清理成功代替业务成功。"""
    require(not (slot/'settled.json').exists() or (outer is not None and outer['failed']),
            '已结算现场应走完整审核')
    waits={}
    for role in ('target','holder'):
        created=slot/(role+'-created.json')
        exited=slot/(role+'-exit.json')
        waits[role]=None
        if not created.exists():
            require(not exited.exists(),'缺创建记录却出现退出回执')
            continue
        first=obj(created)
        require(first['request']==sha(compact(request)) and first['slot']==slot.name and first['role']==role and
                first['child']['original_handle'] is True,'不是该次创建')
        if exited.exists():
            end=obj(exited)
            require(end['created']==digest(created) and same(end['object'],first['object']) and
                    same([end['pid'],end['handle']],[first['child'][k] for k in ('pid','handle')]) and
                    (end['original_wait'] is None or type(end['original_wait']) is int),'退出不是原进程')
            order(request['start'],first['created'],end['end'])
            late=end['end']>=request['start']+1500*HZ
            require(end['late'] is late,'失败收尾的原截止不符')
            waits[role]=dict(code=end['original_wait'],late=late)
    report=obj(slot/'owner.json') if (slot/'owner.json').exists() else {}
    trace=root/'trace'
    # 文件存在只说明留下了痕迹；没有请求或 QPC 文件也不能推出绝未投递。
    return dict(run=slot.name,passed=False,dispatch_allowed=False,retry_allowed=False,waits=waits,outer=outer,
                remaining_reported=report.get('remaining'),forced_reported=report.get('job_terminated'),
                requests=sorted(p.name for p in trace.glob('request-*.raw')),
                responses=sorted(p.name for p in trace.glob('response-*.raw')),
                used=sorted(p.name for p in root.glob('*.used')),pending=sorted(p.name for p in root.glob('*.once')))


def failed_review(name):
    # 可能在创建持有者甚至消费全局许可之前就已拒绝；此时不能假定存在目标。
    pins()
    slot,root,plan,grant=locations(name)
    work=folder(name)
    request=obj(work/'request.json')
    first=read_start(request,'watch')
    raw=blob(grant)
    g=parse(raw)
    verified,approval=validate(name,blob(plan),raw,g['operator'],Path(g['journal']),sources(),first['start'])
    confirmation(approval,preparing=False)
    require(same(request,verified) and (not ONCE.exists() or same(obj(ONCE),request)),'不是该次等待者原请求')
    outer=dict(code=None,late=None,failed=True)
    if (work/'outer-exit.json').exists():
        a=obj(work/'outer-created.json')
        b=obj(work/'outer-exit.json')
        order(first['created'],a['start'],a['created'],b['end'])
        late=b['end']>=request['start']+1500*HZ
        code=b['original_wait']
        require((type(code) is int or code is None) and b['late'] is late and a['role']=='outer' and
                a['request']==first['request'] and all(same(first['child'][k],v) for k,v in a['owner'].items()) and
                b['created']==digest(work/'outer-created.json') and b['object']==a['object'] and
                b['pid']==a['child']['pid'] and b['handle']==a['child']['handle'],'非外层原等待')
        outer=dict(code=code,late=late,failed=late or code!=0)
    return failure(slot,root,request,outer=outer)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--review')
    group.add_argument('--failure')
    args=parser.parse_args()
    if args.failure:
        result=failed_review(args.failure)
    else:
        result=review(args.review)
    print(json.dumps(result,ensure_ascii=False,indent=2))
    if not result['passed']:
        sys.exit(1)
