"""预热批准备期无窗对照：只接受两个历史 Pi 资格，子进程固定为本脚本。无批准或现场入口。"""
import argparse
from contextlib import ExitStack
from pathlib import Path
import sys
import time

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import h2_live_gate as gate
import h2_readiness as ready
import h2_warm as warm
from continuation_review import proof
from h2_candidate import Reject, parse, pinned, read, require, sha
from h2_dual import HZ
from h2_entry_check import PYTHON, compact
from h2_ownership import (claim, create, load, parent_identity, positive, receive_parent, remaining, same,
                          validate_clock, verify_wait)
from p2_continuation import regular
from pve_build import check_machine
from pve_probe import lock_file
from read_route import tick
from async_product_client.review import wall_ns

BASE=warm.EVIDENCE.parent/'h2-warm-qualification'
SOURCE='790fd1963b7af0d6c7b9be50589c1f17c386cbe2d4e09f1bb445c395db9965ff'
COHORT='e15febe097c46a95d9aecde2f4405de9b4029b183d2b9faa67e68938ac59b301'
SAMPLE='0c6df89c5504b7e9ecb19b8c5662c77c26e6a7daa7e4bc52503628321c56625b'
CASES={'current':0,'previous':19}
# 固定日志前缀，不要求旧会话尾部永远不再追加；不复制日志和图片载荷。
HISTORY={
    'current':('01a27ac0-a52c-769d-ab44-2d433cbf6dc2',46641,
               '7f279b494b509639119248eb9de5eae5d184bf11fa35b240a6eddea3edd52d63','40a889c3','c257722b',COHORT),
    'previous':('01a279db-6836-774f-8daa-890500ca5365',40917,
                'e1877b0a6bc930adc8baad9fbc0bbdd25a1d4a7a04b0a9424e26fb4145935e5c','a543fdde','2c18e0c0',
                'b063877db3b42ce46cc5508ac6c5038a182e0c83ba9444669a78397047020bd7')}
LIMIT=30*HZ


def slot_for(case):
    require(case in CASES,'非本批离线对照')
    slot=BASE/('prepare-'+case)
    require(slot.resolve()==slot and not slot.is_junction() and not slot.is_symlink(),'准备期证据路径变化')
    return slot


def command(case):
    slot_for(case)
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--project-pve','--receiver',case]


def history(case):
    session,length,digest,call_id,result_id,cohort=HISTORY[case]
    journal,=gate.JOURNALS.glob('*/*_'+session+'.jsonl')
    with regular(journal).open('rb') as f:
        raw=f.read(length)
    require(len(raw)==length and sha(raw)==digest,'历史资格日志前缀变化')
    gate.operator(raw,session)
    lines=raw.splitlines(keepends=True)
    rows=[parse(line) for line in lines]
    i,=[n for n,row in enumerate(rows) if row['id']==call_id]
    # 旧会话另有早期版本的命令；只按本次原调用和紧邻回执核准对应前缀。
    call,result,report=ready.tool_result(rows[i:i+2],ready.COMMAND+'qualify')
    prefix=b''.join(lines[:i+1])
    ref=dict(cohort=cohort,prefix=dict(length=len(prefix),sha256=sha(prefix)))
    require(result['id']==result_id and same(report,dict(scope='h2-operator-only',operator=session,
            journal=str(journal),readiness=ref,dispatch_allowed=False)),'不是指定批次的原资格回执')
    begin,end=wall_ns(call['timestamp']),wall_ns(result['timestamp'])
    ready.qualification_receipt(dict(report,confirmation=dict(start_wall_ns=end)))
    summary=dict(begin=begin,end=end,call=call_id,result=result_id,log=digest,length=length)
    if case=='current':
        sample=regular(BASE/'sample.png')
        pinned(sample,SAMPLE)
        evidence=proof(dict(session=session,path=sample.as_posix(),sha256=SAMPLE,wall=end),journal,raw)
        response=rows[-1]['message']
        require(evidence['result_id']=='c4a4ad66' and rows[i+2]['parentId']==result_id and
                rows[i+3]['parentId']==rows[i+2]['id'] and rows[i+3]['id']==evidence['result_id'] and
                rows[-1]['parentId']==evidence['result_id'] and response['role']=='assistant' and
                any('橙色圆形、蓝色正方形、绿色正方形、红色圆形' in part.get('text','')
                    for part in response['content'] if part['type']=='text'),'资格、直接读图或图形判断不符')
        summary.update(sample=SAMPLE,image_result=evidence['result_id'],image_begin=evidence['start_wall_ns'],
                       image_end=evidence['end_wall_ns'],answered=wall_ns(rows[-1]['timestamp']))
    return report,summary


def request(case,start,wall):
    report,summary=history(case)
    require(positive(start) and positive(wall) and summary['end']<=wall,'非原准备起点')
    return dict(scope='warm-prepare-only',case=case,start=start,wall=wall,deadline=start+LIMIT,
                script=sha(read(regular(SELF)).replace(b'\r\n',b'\n')),report=report,summary=summary,
                sources=SOURCE,binding=warm.binding(),dispatch_allowed=False)


def offline():
    require(gate.APPROVED_PLAN_SHA is gate.APPROVED_GRANT_SHA is None and not gate.ONCE.exists() and
            gate.sources()==SOURCE,'非本批空批准、未消费的离线环境')


def check_report(r,stack=None):
    # 只传资格核验所需的墙钟上界，不生成任何用户确认、签发回执或现场计划。
    ref=dict(r['report'],confirmation=dict(start_wall_ns=r['wall']))
    ready.check_readiness(ref,r['sources'],stack=stack)


def receiver(case):
    slot=slot_for(case)
    r=load(slot/'request.json')
    require(same(r,request(case,r['start'],r['wall'])),'交接来源不是本次原请求')
    link=receive_parent(slot,'reader',command(case),r)
    remaining(r['start'],r['deadline'])
    offline()
    accepted=tick()
    with ExitStack() as stack:
        try:
            check_report(r,stack)
        except Reject as exc:
            require(case=='previous' and str(exc)=='脚本、清单或制品批次变化','不是预期的跨批拒绝')
            reason=str(exc)
        else:
            require(case=='current','旧资格被接受')
            reason=None
        checked=tick()
        if reason is None:
            held=warm.hold_package(stack)
            require(held['dispatch_allowed'] is False and same(held['binding'],r['binding']),'共享读取批次变化')
        parent_identity(link['inherited'],link['owner'])
        remaining(r['start'],r['deadline'])
        claim(slot/'observed.json',dict(accepted=accepted,checked=checked,done=tick(),reason=reason,
              request=sha(compact(r)),package_checked=reason is None,dispatch_allowed=False))
    return CASES[case]


def exercise(case):
    offline()
    slot=slot_for(case)
    slot.mkdir()
    with ExitStack() as stack:
        lock_file(stack,SELF,sha(read(regular(SELF))))
        r=request(case,tick(),time.time_ns())
        claim(slot/'request.json',r)
        lock_file(stack,slot/'request.json',sha(compact(r)))
        # 对照两臂均由原创建者占用新批文件，交接资格不同，接收端独立验证。
        ready.check_cohort(COHORT,SOURCE,stack=stack)
        held=warm.hold_package(stack)
        require(same(held['binding'],r['binding']) and held['dispatch_allowed'] is False,'准备材料不符')
        claim(slot/'held.json',dict(qpc=tick(),qualified=held))
        code=create(slot,'reader',command(case),r,None,r['deadline'],lambda proc,launch:compact(launch))
        require(code==CASES[case],'原等待未命中预期结果')
        offline()
        remaining(r['start'],r['deadline'])
        claim(slot/'released-after.json',dict(qpc=tick(),request=sha(compact(r))))
    return review(case)


def review(case):
    slot=slot_for(case)
    files={'request.json','held.json','reader-created.json','reader.log','reader-exit.json','observed.json','released-after.json'}
    require({p.name for p in slot.iterdir()}==files,'无窗交接原件集合不完整')
    r=load(slot/'request.json')
    require(same(r,request(case,r['start'],r['wall'])),'原准备请求变化')
    first,last=verify_wait(slot,'reader',command(case),r,r['deadline'],CASES[case])
    held,seen,release=[load(slot/name) for name in ('held.json','observed.json','released-after.json')]
    digest=sha(compact(r))
    reason=None if case=='current' else '脚本、清单或制品批次变化'
    require(same(held['qualified'],dict(files=301,children=17,remaining=0,binding=r['binding'],dispatch_allowed=False))
            and same(seen,dict(accepted=seen['accepted'],checked=seen['checked'],done=seen['done'],reason=reason,
                request=digest,package_checked=case=='current',dispatch_allowed=False))
            and same(release,dict(qpc=release['qpc'],request=digest)),'原件或拒绝原因变化')
    points=[r['start'],held['qpc'],first['start'],first['created'],seen['accepted'],seen['checked'],seen['done'],
            last['end'],release['qpc'],r['deadline']]
    require(all(positive(v) for v in points) and points==sorted(set(points)),'交接错序或达到试验截止')
    stamp=sha(compact({name:sha(read(regular(slot/name))) for name in files}))
    return dict(case=case,owner=first['owner']['pid'],child=first['child']['pid'],original_wait=last['original_wait'],
                held_ms=(held['qpc']-r['start'])/10000,wait_ms=(last['end']-r['start'])/10000,
                reason=reason,evidence=stamp,dispatch_allowed=False)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('--project-pve',required=True,action='store_true')
    group=parser.add_mutually_exclusive_group(required=True)
    for key in ('exercise','review','receiver'):
        group.add_argument('--'+key,choices=CASES)
    args=parser.parse_args()
    validate_clock()
    if args.receiver:
        sys.exit(receiver(args.receiver))
    if args.exercise:
        check_machine(True)
        print(exercise(args.exercise))
    else:
        print(review(args.review))
