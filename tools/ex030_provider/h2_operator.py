"""H2 唯一操作者接口。只消费另行核准的计划，不自动读图、判断、续行或点击。"""
import argparse
import base64
import json
from pathlib import Path
import sys
import time

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
from h2_candidate import parse, pinned, read, require, sha
from h2_channel import IMAGES
from h2_coordinator import Context, check_binding
from h2_warm import RUNTIME_PIN, check_binding as check_runtime, review
from h2_dual import HZ
from h2_entry_check import BASE as ENTRY, PIN
from h2_live_gate import (ONCE, confirmation, locations, no_conflict, operator_session, pins, read_authority,
                          sources, validate)
from h2_operator_chain import begin, check_holder, folder, read_start, verify_outer, wait_end, watch
from h2_ownership import claim, load, positive, remaining, same, validate_clock
from h2_reviews import EXPECTED, check_delivery, declaration, offer_for, request_for, submit_opinion
from p2_continuation import regular
from p2_plan import idle
from pve_build import check_machine
from read_main import load_checks
from read_route import tick

FRAMES=tuple(IMAGES)


def resume(name):
    # 续办原槽只核首次移交发生在原准备期，不延长准备期，也不能拿这个结果启动新进程。
    pins()
    session,journal=operator_session()
    work=folder(name)
    _,_,plan,grant=locations(name)
    request=load(work/'request.json')
    first=read_start(request,'watch')
    verified,g=validate(name,read(regular(plan)),read(regular(grant)),session,journal,sources(),first['start'])
    require(same(request,verified),'非本次原操作者请求')
    confirmation(g,preparing=False)
    return request,g


def live_context(request,g):
    name=request['name']
    slot,root,plan,_=locations(name)
    holder=load(slot/'holder-created.json')
    check_holder(request,holder)
    record=load(slot/'routing.json')
    check_runtime(request.get('binding'))
    check_runtime(record.get('binding'))
    target=load(slot/'target-created.json')
    entry=read(regular(slot/'entry-consumed.json'))
    require(same(load(ONCE),request) and record['grant']==request['grant'] and record['plan_hash']==request['plan']
            and record['role']=='holder' and record['dispatch_allowed'] is False,'非本次持有者')
    require(record['input_stamp']==g['stamp'] and same(record['target'],dict(target['child'],sha256=request['image']))
            and all(same(holder['child'][k],v) for k,v in target['owner'].items()) and
            read(regular(slot/'provider-used.sha256'))==sha(entry).encode(),'目标、输入标记或入口消费不符')
    ctx=Context(load_checks()[0],slot,root,request['plan'],g['operator'],Path(g['journal']),request['start'],
                record['target'],record['thread'],record['ready']['runtimeId'],parse(pinned(ENTRY/'manifest.json',PIN)))
    permit=dict(g,entry=sha(entry),holder=dict(target['owner'],inherited=target['inherited']))
    check_binding(ctx,read(regular(plan)),entry,permit,record['handshake_qpc']['provider_received'])
    return ctx


def open_frame(slot,work,n,*,answer=False):
    require(n in FRAMES,'不是原图帧')
    require(not any((work/name).exists() for name in ('declined.json','end.json','outer-exit.json')) and
            not any((slot/name).exists() for name in ('target-exit.json','owner.json','holder-exit.json','settled.json')),
            '本次现场已停止或正在结算')
    for frame,label in IMAGES.items():
        previous=frame<n
        require((work/(label+'.offered')).exists()==(previous or (answer and frame==n)) and
                (work/(label+'.attempt')).exists()==previous and (slot/(label+'.ack.json')).exists()==previous and
                not (slot/(label+'.ack-pending')).exists() and
                (frame<=n or not (slot/(label+'.request.ready')).exists()),'读图顺序、意见消费或请求状态不符')


def image(ctx,n):
    # 只复核已落盘的原始 RPC、PNG 和声明，不发任何查询。读图动作仍须由操作者直接 read。
    slot=ctx.slot
    trace=ctx.root/'trace'
    label=IMAGES[n]
    item=load(slot/(label+'.request.json'))
    marker=read(regular(slot/(label+'.request.ready')))
    token=declaration(slot,ctx.target,read(regular(slot/EXPECTED)),consumed=n>=18)
    raw=load(trace/f'response-{n}.raw')
    sent=load(trace/(label+'.sent'))
    rpc=load(trace/f'rpc-{n}.json')
    hwnd=sent['hwnd']
    require(raw['ok'] is True and raw['requestId']==n and sent['frame']==n and sent['phase']==label and
            sent['target']==str(ctx.target['pid']) and sent['birth']==str(ctx.target['birth']) and
            raw['snapshot']['windowId']==hwnd and rpc['cliId']==item['rpc'] and
            raw['snapshot']['snapshotId']==item['snapshot'],'原图来自其他帧、进程或窗口')
    png=read(regular(slot/(label+'.png')))
    now=tick()
    published=int(marker)
    limit=ctx.deadline(n)
    if n==16:
        with regular(slot/'events.jsonl').open('rb') as stream:
            # 首图期间宿主应静止于原框；未完整发布或重复声明不能用来延长时限。
            lines=stream.read(1024*1024+1)
        require(len(lines)<=1024*1024 and lines.endswith(b'\n'),'原框日志不完整')
        last=parse(lines.splitlines()[-1])
        require(last['event']=='await-continuation' and last['box']==str(hwnd),'原框已换代或不在等待续行')
        limit=min(limit,int(last['qpc'])+120*HZ)
    cli=dict(id=rpc['cliId'],result=dict(snapshot=dict(id=raw['snapshot']['snapshotId'])))
    require(marker==str(published).encode() and positive(item['wall']) and
            ctx.start<=item['qpc']<=published<=now<item['deadline'] and
            same(item,request_for(ctx,n,hwnd,cli,token,png,item['qpc'],item['wall'],limit)),
            '原图、操作者、请求或期限变化')
    require(base64.b64decode(raw['snapshot']['screenshotBase64'],validate=True)==png and
            png.startswith(b'\x89PNG\r\n\x1a\n') and png.endswith(b'\0\0\0\0IEND\xaeB`\x82'),
            '请求原图与本次原生载荷不符')
    return item


def wait_image(request,g,n):
    slot,_,_,_=locations(request['name'])
    work=folder(request['name'])
    label=IMAGES[n]
    until=request['start']+(1080 if n<21 else 1500)*HZ
    # 就绪文件本身写完后还须通过持有者的限时检查。提示行是该检查通过后的独立信号。
    prompt=slot/'prompts.log'
    want=['请直接 read 原图并据实判断： '+(slot/(IMAGES[k]+'.png')).as_posix() for k in FRAMES if k<=n]
    while True:
        open_frame(slot,work,n)
        deadline=until if (slot/'routing.json').exists() else min(until,g['prepare_until'])
        remaining(request['start'],deadline)
        if (slot/(label+'.request.ready')).exists() and prompt.exists():
            data=read(regular(prompt))
            if data.endswith(b'\n') and data.decode('utf-8').splitlines()==want:
                break
        require(not (slot/(label+'.json')).exists(),'本帧已结束，不能补读')
        time.sleep(.05)
    ctx=live_context(request,g)
    item=image(ctx,n)
    open_frame(slot,work,n)
    offer=offer_for(item,tick(),time.time_ns())
    require(offer['qpc']<item['deadline'],'已无本次实读时间')
    claim(work/(label+'.offered'),offer)
    return dict(frame=n,read_original=item['path'],remaining_ms=int(remaining(ctx.start,item['deadline'])*1000))


def answer(request,g,n,judgment):
    ctx=live_context(request,g)
    work=folder(request['name'])
    label=IMAGES[n]
    open_frame(ctx.slot,work,n,answer=True)
    item=image(ctx,n)
    offered=load(work/(label+'.offered'))
    now=tick()
    require(same(offered,offer_for(item,offered['qpc'],offered['wall'])) and item['qpc']<=offered['qpc']<=now<item['deadline'],
            '不是刚才交给原操作者的图像')
    # 在实读证明和意见核验前独占；错意见、缺 read、迟到或异常均不重交。
    claim(work/(label+'.attempt'),offer_for(item,now,time.time_ns()))
    try:
        return submit_opinion(ctx,n,judgment,expected=item)
    except BaseException:
        claim(work/'declined.json',dict(frame=n,qpc=tick()))
        raise


def audit_operator(request):
    from h2_readiness import journal_prefix
    slot,_,_,approval=locations(request['name'])
    grant=parse(pinned(regular(approval),request['grant']))
    work=folder(request['name'])
    first,last=verify_outer(request)
    check_holder(request,load(slot/'holder-created.json'))
    require(load(slot/'holder-exit.json')['end']<=last['end'] and not read(regular(work/'watch.log')) and
            not (work/'declined.json').exists(),
            '外层等待早于持有者或操作者已经拒绝')
    previous=first['created']
    length=grant['readiness']['prefix']['length']
    for label in IMAGES.values():
        item=load(slot/(label+'.request.json'))
        ack=load(slot/(label+'.ack.json'))
        offered=check_delivery(work,item,ack)
        marks=load(slot/(label+'.json'))['marks']
        require(previous<=item['qpc']<=marks['image_ready']<=offered and ack['qpc']<last['end'],
                '读图交接、原意见或外层等待错序')
        require(positive(ack['length']) and length<ack['length'],'读图原日志没有从核准前缀继续追加')
        length=ack['length']
        previous=ack['qpc']
    journal_prefix(grant['operator'],Path(grant['journal']),length)
    return last['original_wait']


def preflight():
    """只读本批运行材料；不查询目标窗口、不读取桌面空闲时刻、不产生计划或槽。"""
    from h2_runtime import IMAGE
    from h2_live_owner import INPUT, INPUT_PIN, NAMES, EVIDENCE
    from h2_candidate import identity
    validate_clock()
    check_machine(True)
    require(not ONCE.exists(),'H2 全局机会已消费')
    qualified=review()
    check_runtime(qualified.get('binding'))
    evidence=parse(pinned(EVIDENCE/'manifest.json',INPUT_PIN))
    require(all(identity(read(INPUT/name))==evidence['cohort']['inputs'][name] for name in NAMES),'合成输入变化')
    load_checks()
    no_conflict()
    return dict(scope='h2-operator-preflight-only',sources=sources(),candidate=PIN,runtime=RUNTIME_PIN,target=IMAGE,
                inputs=INPUT_PIN,binding=qualified['binding'],qualification=qualified,dispatch_allowed=False)


def run(action,name,frame=None,judgment=None):
    pins()
    validate_clock()
    if action=='outer':
        from h2_live_owner import launch
        launch(name)
        return
    if action in ('watch','start'):
        request,g=read_authority(name)
        if action=='watch':
            from contextlib import ExitStack
            from h2_readiness import hold_sources
            with ExitStack() as stack:
                hold_sources(stack,request,g)
                sys.exit(watch(request))
        check_machine(True)
        slot,root,_,_=locations(name)
        require(not any(p.exists() for p in (slot,root,ONCE,folder(name))),'正式机会已消费或目录不新')
        no_conflict()
        require(idle(load_checks()[2])==g['stamp'],'空闲条件变化')
        begin(request)
        return wait_image(request,g,FRAMES[0])
    request,g=resume(name)
    if action=='wait':
        return wait_image(request,g,frame)
    if action=='ack':
        result=answer(request,g,frame,judgment)
        print('已提交本次原图实读意见，不可重复：',frame,result,flush=True)
        if frame!=FRAMES[-1]:
            return wait_image(request,g,FRAMES[FRAMES.index(frame)+1])
    require(action in ('ack','end'),'非核准操作')
    wait_end(request)
    return dict(run=name,outer_wait=audit_operator(request),review_pending=True,dispatch_allowed=False)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('action',choices=('preflight','start','wait','ack','end','watch','outer'))
    parser.add_argument('--project-pve',required=True,action='store_true')
    parser.add_argument('--run')
    parser.add_argument('--frame',choices=FRAMES,type=int)
    parser.add_argument('--judgment')
    a=parser.parse_args()
    require((a.frame is not None)==(a.action in ('wait','ack')) and (a.judgment is not None)==(a.action=='ack'),
            '帧号或读图意见不属于该命令')
    require((a.action=='preflight')==(a.run is None),'材料预检与现场槽不能混用')
    result=preflight() if a.action=='preflight' else run(a.action,a.run,a.frame,a.judgment)
    if result is not None:
        print(json.dumps(result,ensure_ascii=False,indent=2),flush=True)
