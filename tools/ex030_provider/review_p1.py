"""父级独立重核完整四阶段原帧、实际审批及计时，不访问桌面或授权。"""
import argparse
import json
import re

from guest_runtime import digest,need
from p1_live import bind_policy,check_witness
from p1_plan import BASE,BUILD,GUARD_BUILD,STAGES,lifecycle,preflight
from pve_build import ROOT
from pve_probe import fresh_profile
from pve_witness import event_counts
from read_main import load_checks
from read_route import trace


def review(run,plan_hash,*,diagnose=False):
    """只复核已完成的现场。父级另持的计划摘要、原帧与作业对账缺一不可。"""
    preflight(legacy=diagnose)
    build = GUARD_BUILD if diagnose else BUILD
    need(re.fullmatch('ex030-[0-9a-f]{32}',run),'无效槽名')
    root,slot = ROOT/run,BASE/run
    audit = load_checks()[0]
    file = BASE/(run+'.plan.json')
    approval = BASE/(run+'.approval.json')
    need(digest(file)==plan_hash,'非原计划')
    plan = audit.read(file)
    need(plan['isolated_root']==str(root) and plan['evidence_dir']==str(slot) and plan['stages']==list(STAGES)
         and plan['permission']=='observe-only' and plan['session']==2,'计划不属于本机指定四阶段')
    report = audit.read(slot/'route.json')
    proof = audit.read(slot/'routing.raw')
    head = audit.read(slot/'header.json')
    ready = proof['ready']
    need(report['passed'] is (not diagnose),'诊断仅用于已拒绝的槽，完整复核仅用于已通过的槽')
    need(plan['build']==proof['build']==report['build']==build and plan['run']==run and
         plan['owner']!=report['session'] and report['scope']=='p1-read-only'
         and report['remaining']==0 and report['fresh_profile'] and not report['dispatch_allowed'] and
         audit.read(BASE/(build+'.once'))==dict(run=run,session=report['session'],plan_hash=plan_hash),
         '现场未通过、身份冲突或非原消费记录')
    need(proof['identities']==report['identities'] and ready['pid']==report['server']==head['runtime']['pid']
         and proof['command_chain'] and proof['acl'] and proof['pipe_owner'] and proof['cli_cache']==report['cli_cache'],
         '原路由、身份或缓存不符')
    expected = bind_policy(plan,plan_hash,ready,digest(slot/'routing.raw'),plan['artifacts'])
    need(digest(approval)==report['approval_sha256'] and expected==audit.read(approval),'槽外动态约束变化')
    closed = lifecycle(root,report['identities'],5,legacy=diagnose)
    need(report['server_exit']==report['provider_wait']==report['sidecar_wait']==report['target_wait']==0
         and report['runtime_wait']==0 and not report.get('target_forced') and not report.get('forced')
         and audit.read(root/'trace/provider-start.json')==proof['provider_start']
         and (root/'trace/provider-ready.raw').read_bytes()==(slot/'provider-ready.raw').read_bytes(),
         '原始进程等待或就绪不符')
    need(not (root/'trace/runtime-tail.stderr').read_bytes() and
         fresh_profile((root/'trace/runtime-start.stderr').read_bytes()),'原诊断不符')
    stages = []
    if diagnose:
        need(not (slot/'exit.json').exists() and digest(slot/'A.PCB')==audit.BOARD_SHA,
             '不是缺少退出结算的指定板图')
        counts = event_counts(report['job_events'],report['job_children'],report['job_owner'])
        repeated = {pid:n for pid,n in counts.items() if n>1}
        need(repeated,'没有进程号重复记录')
        session = audit.Run(expected,head,audit.marks(audit.file_bytes(slot/'qt.jsonl')))

    for n,stage in enumerate(STAGES,2):
        item = audit.read(slot/(stage+'.json'))
        t = item['t']
        if diagnose:
            blobs = {k:audit.file_bytes(slot/(stage+'.'+k)) for k in audit.RAW}
            count = session.check(n-2,item,blobs)
            session.finish(n-2,item,count)
        stages.append(item)
        guard = dict(phase=stage,frame=n,provider=head['provider']['pid'],sidecar=proof['identities']['sidecar']['pid'],
                     target=str(head['target']['pid']),hwnd=item['before']['hwnd'])
        need(guard==audit.read(root/'trace'/(stage+'.guard'))==audit.read(root/'trace'/(stage+'.sent')),
             '阶段发布参数与侧车见证不同')
        cli = audit.read(slot/(stage+'.cli.raw'))
        qpc,req,resp = trace(root,n,report,cli,'computer.getAppState',t['cli_publish'][1],t['cli_first'][2])
        need(audit.read(slot/(stage+'.runtime.raw'))['qpc']==qpc and closed['closed']>t['simulated'][2]
             and (slot/(stage+'.provider.raw')).read_bytes()==resp
             and (slot/(stage+'.provider-request.raw')).read_bytes()==req,'桥原帧、时间或等待不符')
    if diagnose:
        samples = {head['target']['pid']}|{item[k]['pid'] for item in stages for k in ('cli','reader')}
        need(len(samples)==9 and samples<=counts.keys(),'四阶段进程事件不全')
        return dict(scope='仅复核已拒绝现场的阶段，不补录退出',passed=False,dispatch_allowed=False,
                    cycles=report['job_children'],repeated=repeated,stages=session.calls)
    check_witness(report,head,proof,audit.read(slot/'exit.json'),closed,stages)
    result = audit.audit_slot(slot,approval)
    need(result==audit.read(slot/'audit.json'),'复核与原结算不符')
    return result


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash',required=True)
    parser.add_argument('--diagnose',action='store_true',help='仅复核缺退出记录且编号重复的失败现场，仍退出 2')
    args = parser.parse_args()
    print(json.dumps(review(args.run,args.plan_hash,diagnose=args.diagnose),ensure_ascii=False,indent=2))
    if args.diagnose:
        raise SystemExit(2)
