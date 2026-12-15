"""原操作者逐图审核；这里只提交读图意见，不发布续行、不调用桌面。"""
import argparse
import json
import os
from pathlib import Path
import re
import time
from types import SimpleNamespace

from guest_runtime import digest,need
from p1_plan import save
from p2_plan import BASE,load_checks
from read_route import tick

IMAGES = {2:'before-image',4:'after-image',7:'exit-image'}
FINISH_IMAGES = {2:'control-image',5:'exit-image'}
TRANSITION_IMAGES = {2:'before-image',4:'after-image',7:'control-image',10:'exit-image'}
IMAGE_MODES = {'finish':FINISH_IMAGES,'continuation':IMAGES,'transition':TRANSITION_IMAGES}
CONTROL_JUDGMENT = '已读原图：诊断宿主非发行版，A 已修改可撤销，同步探测 B 禁用，正常收尾可见可用'
JUDGMENT = '已读原图：放弃工作副本更改，未另存警告、放弃更改和取消均可见，默认取消'


def judgment_for(phase):
    need(phase in (*IMAGES.values(),*FINISH_IMAGES.values()),'非本批图像阶段')
    return CONTROL_JUDGMENT if phase=='control-image' else JUDGMENT


def proof(request,journal,raw):
    from async_product_client.review import PiReadVerifier
    rows = [json.loads(line) for line in raw.decode('utf-8-sig').splitlines() if line.strip()]
    ctx = SimpleNamespace(session_id=request['session'],provider='cyxbmw',model='gpt-6.2-sol',thinking='high')
    model = level = None
    calls = []
    for row in rows:
        if row['type']=='model_change':
            model = row['provider'],row['modelId']
        if row['type']=='thinking_level_change':
            level = row['thinkingLevel']
        msg = row.get('message',{})
        if msg.get('role')!='assistant':
            continue
        for part in msg.get('content',[]):
            if (part.get('type')=='toolCall' and part.get('name')=='read' and
                part['arguments'].get('path')==request['path']):
                need(model==(ctx.provider,ctx.model) and level==ctx.thinking,'读图会话模型或推理级别变化')
                calls.append(part['id'])
    need(len(calls)==1,'要求唯一的本图直接 read 调用')
    results = [r for r in rows if r.get('message',{}).get('role')=='toolResult'
               and r['message'].get('toolCallId')==calls[0]]
    need(len(results)==1 and any(v.get('mimeType')=='image/png' for v in results[0]['message']['content']),
         '没有唯一的原 PNG 读取回执')
    snap = SimpleNamespace(path=request['path'],sha256=request['sha256'],end_wall_ns=request['wall'])
    ref = SimpleNamespace(context=ctx,snapshot=snap,created_wall_ns=request['wall'])
    return PiReadVerifier(journal,journal_loader=lambda:raw).verify(ref,calls[0],results[0]['id'])


def journal_path():
    journal = Path(os.environ['PI_SESSION_FILE'])
    need(journal.is_absolute() and journal.resolve(strict=True)==journal and journal.is_file(),'非本次 Pi 原会话')
    return journal


def check_ack(audit,request,ack,journal,now):
    need(ack['judgment']==judgment_for(request['phase']) and ack['request']==request and audit.eq(ack['request'],request)
         and audit.integer(ack['length']) and ack['length']<=64*1024*1024
         and request['qpc']<ack['qpc']<=now<request['deadline'],'非本图意见、日志过大或已超期')
    with journal.open('rb') as stream:
        raw = stream.read(ack['length'])
    need(len(raw)==ack['length'] and raw.endswith(b'\n'),'原会话前缀不完整')
    evidence = proof(request,journal,raw)
    need(audit.eq(ack['evidence'],evidence) and evidence['end_wall_ns']<=ack['wall'] and
         abs(ack['wall']-request['wall']-(ack['qpc']-request['qpc'])*100)<=1_000_000_000,
         '实际读图载荷、原会话或时间不符')


def accept_image(history,ack,*,finish=False,transition=False):
    """逐图核完原会话后再比较取证。两个同名框可以逐像素相同，不能共用一次读取。"""
    need(not (finish and transition),'取证模式冲突')
    images = TRANSITION_IMAGES if transition else FINISH_IMAGES if finish else IMAGES
    index = len(history)
    request,evidence = ack['request'],ack['evidence']
    need(index<len(images) and request['frame']==tuple(images)[index] and
         request['phase']==images[request['frame']],'原图顺序不符或重复')
    for old in history:
        prior = old['request']
        need(all(request[k]==prior[k] for k in ('session','journal','run','plan','pid','birth','expected')) and
             (request['hwnd']==prior['hwnd'])==(not finish and index==1),'取证会话、声明或原框身份改变')
        need(all(request[k]!=prior[k] for k in ('rpc','snapshot','path')) and
             all(evidence[k]!=old['evidence'][k] for k in ('call_id','result_id')) and
             ack['length']>old['length'] and request['qpc']>old['qpc'],'重复图像请求、读图回执或会话倒序')
    history.append(ack)


def review(run,phase,judgment):
    need(re.fullmatch('ex030-[a-f0-9]{32}',run) and judgment==judgment_for(phase),
         '非本次读图意见')
    audit = load_checks()[0]
    slot = BASE/run
    journal = journal_path()
    request = audit.read(slot/(phase+'.request.json'))
    plan = audit.read(BASE/(run+'.plan.json'))
    if plan['mode']=='transition':
        need(plan.get('layout')=='late-control' and (slot/(phase+'.request.ready')).is_file(),
             '未完成延后显示批的限时原图发布')
    need(slot.resolve()==slot and request['phase']==phase and request['run']==run and
         request['path']==(slot/(phase+'.png')).as_posix() and request['session']==os.environ['PI_SESSION_ID'] and
         request['journal']==str(journal) and digest(Path(request['path']))==request['sha256'],'非原操作者或图像已变')
    need(journal.stat().st_size<=64*1024*1024,'请使用本次独立操作者的精简原会话')
    raw = journal.read_bytes()
    evidence = proof(request,journal,raw)
    ack = dict(request=request,evidence=evidence,judgment=judgment,length=len(raw),qpc=tick(),wall=time.time_ns())
    check_ack(audit,request,ack,journal,tick())
    pending = slot/(phase+'.ack-pending')
    save(pending,ack)
    pending.rename(slot/(phase+'.ack.json'))  # Windows 同卷无覆盖发布
    print('原图读取意见已提交：',phase,evidence['result_id'])


def next_request(run,phase):
    # 等已在运行的创建者发布下一个请求；不触发采集，也不代替操作者读图或确认。
    next_phase = {'before-image':'after-image','after-image':'exit-image','control-image':'exit-image'}.get(phase)
    slot = BASE/run
    if not next_phase:
        return
    plan = load_checks()[0].read(BASE/(run+'.plan.json'))
    transition = plan['mode']=='transition'
    if phase=='after-image' and transition:
        next_phase = 'control-image'
    path = slot/(next_phase+('.request.ready' if transition else '.request.json'))
    end = time.monotonic()+12
    while not path.exists():
        if (slot/'route.json').exists() or time.monotonic()>=end:
            print('未见下一请求，检查原槽结算；不得重新提交意见。')
            return
        time.sleep(.05)
    print('下一请求（请直接读取原图）：',(slot/(next_phase+'.png')).as_posix())


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run')
    parser.add_argument('phase',choices=sorted(set(IMAGES.values())|set(FINISH_IMAGES.values())))
    parser.add_argument('judgment')
    parser.add_argument('--wait-next',action='store_true',help='提交本图意见后只等下一张原图请求')
    args = parser.parse_args()
    review(args.run,args.phase,args.judgment)
    if args.wait_next:
        next_request(args.run,args.phase)
