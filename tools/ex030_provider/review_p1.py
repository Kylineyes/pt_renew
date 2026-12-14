"""父级独立重核完整四阶段原帧、实际审批及计时，不访问桌面或授权。"""
import argparse
import json
import re

from guest_runtime import digest,need
from p1_live import bind_policy
from p1_plan import BASE,BUILD,STAGES,lifecycle,preflight
from pve_build import ROOT
from pve_probe import fresh_profile
from pve_witness import check_events
from read_main import load_checks
from read_route import trace


def review(run,plan_hash):
    """只复核已完成的现场。父级另持的计划摘要、原帧与作业对账缺一不可。"""
    preflight()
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
    need(plan['build']==proof['build']==report['build']==BUILD and plan['run']==run and
         plan['owner']!=report['session'] and report['scope']=='p1-read-only' and report['passed'] is True
         and report['remaining']==0 and report['fresh_profile'] and not report['dispatch_allowed'] and
         audit.read(BASE/(BUILD+'.once'))==dict(run=run,session=report['session'],plan_hash=plan_hash),
         '现场未通过、身份冲突或非原消费记录')
    need(proof['identities']==report['identities'] and ready['pid']==report['server']==head['runtime']['pid']
         and proof['command_chain'] and proof['acl'] and proof['pipe_owner'] and proof['cli_cache']==report['cli_cache'],
         '原路由、身份或缓存不符')
    expected = bind_policy(plan,plan_hash,ready,digest(slot/'routing.raw'),plan['artifacts'])
    need(digest(approval)==report['approval_sha256'] and expected==audit.read(approval),'槽外动态约束变化')
    closed = lifecycle(root,report['identities'],5)
    need(report['server_exit']==report['provider_wait']==report['sidecar_wait']==report['target_wait']==0
         and report['runtime_wait']==0 and not report.get('target_forced') and not report.get('forced')
         and audit.read(root/'trace/provider-start.json')==proof['provider_start']
         and (root/'trace/provider-ready.raw').read_bytes()==(slot/'provider-ready.raw').read_bytes(),
         '原始进程等待或就绪不符')
    need(not (root/'trace/runtime-tail.stderr').read_bytes() and
         fresh_profile((root/'trace/runtime-start.stderr').read_bytes()),'原诊断不符')
    pids = {report['launcher']['pid'],*(item['pid'] for item in report['identities'].values())}
    check_events(report['job_events'],report['job_children'],pids,report['job_owner'])
    samples = {head['target']['pid']}
    for n,stage in enumerate(STAGES,2):
        item = audit.read(slot/(stage+'.json'))
        t = item['t']
        samples.update((item['cli']['pid'],item['reader']['pid']))
        guard = dict(phase=stage,frame=n,provider=head['provider']['pid'],sidecar=proof['identities']['sidecar']['pid'],
                     target=str(head['target']['pid']),hwnd=item['before']['hwnd'])
        need(guard==audit.read(root/'trace'/(stage+'.guard'))==audit.read(root/'trace'/(stage+'.sent')),
             '阶段发布参数与侧车见证不同')
        cli = audit.read(slot/(stage+'.cli.raw'))
        qpc,req,resp = trace(root,n,report,cli,'computer.getAppState',t['cli_publish'][1],t['cli_first'][2])
        need(audit.read(slot/(stage+'.runtime.raw'))['qpc']==qpc and closed['closed']>t['simulated'][2]
             and (slot/(stage+'.provider.raw')).read_bytes()==resp
             and (slot/(stage+'.provider-request.raw')).read_bytes()==req,'桥原帧、时间或等待不符')
    need(len(samples)==9 and samples<={p for code,p,_ in report['job_events'] if code==6 and p!=report['job_owner']},
         '四阶段进程事件不全')
    result = audit.audit_slot(slot,approval)
    need(result==audit.read(slot/'audit.json'),'复核与原结算不符')
    return result


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash',required=True)
    args = parser.parse_args()
    print(json.dumps(review(args.run,args.plan_hash),ensure_ascii=False,indent=2))
