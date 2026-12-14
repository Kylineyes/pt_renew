"""消费槽外单次计划，运行固定四阶段只读校准。无按键、激活、截图或动作入口。"""
import argparse
import ctypes as ct
import os
from pathlib import Path
import time

from guest_probe import check_pipe
from guest_runtime import digest, need
from p1_plan import BASE, BUILD, P1, STAGES, WAVE, lifecycle, load_plan, preflight, save
from p1_port import Port, pending
from pve_build import check_machine
from pve_probe import fresh_profile
from pve_witness import SHELL
from read_main import execute, input_stamp, load_checks, rows


def bind_policy(permit,plan_hash,ready,proof,files):
    # 预授权只允许以第七版的管道公式补齐运行后才能取得的端点和代次；不接受槽内自选制品。
    need(ready['endpoint']==rf"\\.\pipe\orca-{ready['pid']}-{ready['runtimeId'][:4]}",'管道未绑定')
    need(files==permit['artifacts'],'路由制品不属于父级计划')
    return dict(schema='ex030-p1/v1',scope='isolated-calibrator-only',run=permit['run'],
                evidence_kind='approved-isolated-live',approval_ref=plan_hash,not_before_ns=permit['issued'],
                evidence_dir=permit['evidence_dir'],isolated_root=permit['isolated_root'],
                endpoint=ready['endpoint'],runtime_id=ready['runtimeId'],routing_proof_sha256=proof,
                runtime_argv=[permit['node'],str(Path(permit['isolated_root'])/'orcad/orcad-server.js')],
                provider_argv=[str(SHELL),'-NoLogo','-NoProfile','-NonInteractive','-File',permit['provider'],'-Serve'],
                artifacts=files)


class Owner:
    source = P1

    def __init__(self,permit,plan_hash,capture):
        self.permit,self.plan_hash,self.capture = permit,plan_hash,capture
        self.clock = capture.Clock()
        self.origin = self.clock()
        self.pids = set()
        self.approval = BASE/(permit['run']+'.approval.json')

    def measure(self,ctx,root,slot,record,target,cli_env,identity,reader_env,server,children,ready,observer):
        audit,_,active,_,api = ctx
        self.audit,self.root,self.slot = audit,root,slot
        trace = root/'trace'
        need(slot.name==root.name==self.permit['run'] and tuple(audit.STAGES)==STAGES,'阶段或槽不符')
        check_pipe(ready,server)
        active(2)
        need(all(record[k] for k in ('pipe_owner','command_chain','private_acl','caps')) and
             record['server']==server.pid==ready['pid'] and cli_env['EX030_PIPE']==ready['endpoint'],
             '未核实实际运行时')
        raw = pending(server.stderr)
        save(trace/'runtime-start.stderr',raw)
        need(fresh_profile(raw),'启动诊断不唯一')
        record['startup_stderr'] = audit.digest(raw)
        born = audit.read(trace/'provider-start.json')
        ids = record['identities']
        host = ids['provider']
        need(born['providerPid']==host['pid'] and born['sidecarPid']==ids['sidecar']['pid'] and
             born['started']<=born['created']<=record['handshake_qpc']['provider_sent'] and
             not (trace/'provider.stderr').read_bytes(),'提供方创建或握手原流错误')
        runtime = dict(api.inspect(server),sha256=ids['runtime']['image'])
        # 提供方由侧车创建。记录其 ChildProcess 的独立创建/关闭见证，并在全程持有同一作业见证句柄。
        provider = dict(pid=host['pid'],birth=host['birth'],handle=children['provider'].value,
                        original_handle=True,image=str(SHELL),sha256=host['image'],holder='sidecar-child-and-job-witness')
        files = {k:dict(path=str(p),sha256=sha) for k,p,sha in (
            ('runtime',runtime['image'],runtime['sha256']),('provider_host',SHELL,host['image']),
            ('cli',root/'bin/orca.exe',record['launcher']['image']),
            ('provider_script',root/'bin/runtime.ps1',digest(root/'bin/runtime.ps1')))}
        save(slot/'routing.raw',dict(build=BUILD,ready=ready,provider_start=born,owner=os.getpid(),identities=ids,
                                     handshake=record['handshake_qpc'],cli=record['launcher'],cli_cache=record['cli_cache'],
                                     pipe_owner=record['pipe_owner'],command_chain=record['command_chain'],acl=record['private_acl']))
        policy = bind_policy(self.permit,self.plan_hash,ready,digest(slot/'routing.raw'),files)
        audit.validate_policy(policy)
        save(self.approval,policy)
        record['approval_sha256'] = digest(self.approval)
        started = dict(target=record['target_start_ns'],runtime=record['runtime_start_ns'],
                       provider=self.clock.imported(born['started'],self.origin)[0])
        need(started['target']<started['runtime']<started['provider']<time.perf_counter_ns(),'创建顺序不符')
        head = dict(policy,channel=audit.FULL,platform='windows',backend='windows-uia',qpc_hz=self.clock.hz,
                    target=dict(identity,sha256=audit.BATCH),runtime=runtime,provider=provider,start_ns=started,
                    input_stamp=record['input_stamp'],provider_script=files['provider_script'],
                    target_argv=list(map(str,target.args)),board_sha256=digest(slot/'A.PCB'),
                    board_bytes=(slot/'A.PCB').stat().st_size)
        save(slot/'header.json',head)
        save(slot/'provider-ready.raw',(trace/'provider-ready.raw').read_bytes())
        session = self.session = audit.Run(policy,head,rows(slot))
        port = Port(ctx,self.capture,self.clock,session,root,slot,record,target,server,children,ready,observer,
                    cli_env,reader_env)
        self.pids = port.pids
        for n in range(len(STAGES)):
            result = self.capture.sample(session,n,port,self.clock,port.retain)
            print('阶段核验：',result,flush=True)
        need(len(self.pids)==8,'两路进程数量不符')

    def finish(self,record):
        closed = lifecycle(self.root,record['identities'],5)
        session = self.session
        closed_ns = self.clock.imported(closed['closed'],self.origin)[0]
        need(session.prior<closed_ns<=record['children_wait_ns'],'提供方退出不在原等待区间内')
        need(record['fresh_profile'] and digest(self.approval)==record['approval_sha256'],'运行时或槽外绑定变化')
        final = rows(self.slot)[-1]
        need(final['phase']=='end' and final['revision']=='2' and final['commands']==1 and final['loaded']==1
             and final['selected'] is True
             and not any(final[k] for k in ('move','dirty','undo','pending','close')),'校准器未自然取消或修订异常')
        end = dict(input_stamp=input_stamp(),input_sent=False,screenshot_requested=False,restored_old_index=False)
        end['provider'] = dict(identity=session.provider,wait=closed['code'],timeout=False,at=closed_ns,
                               witness_wait=record['provider_wait'],witness_at=record['children_wait_ns'])
        for name,stamp in [('target','target_wait_ns'),('runtime','runtime_wait_ns')]:
            end[name] = dict(identity=getattr(session,name),wait=record[name+'_wait'],timeout=False,at=record[stamp])
        save(self.slot/'exit.json',end)
        result = session.close(end)
        need(result==self.audit.audit_slot(self.slot,self.approval),'独立磁盘复核不一致')
        save(self.slot/'audit.json',result)


def idle_stamp(now_ms,last):
    # GetLastInputInfo 提供 32 位毫秒计数；按同源低位处理回卷，异常的未来时间也拒绝。
    elapsed = (now_ms-last) & 0xffffffff
    need(15_000<=elapsed<0x80000000,'桌面空闲不足 15 秒或时间无效，不消费本次计划')
    return last


def run(run_id,plan_hash):
    need(os.environ.get('PI_MODEL')=='gpt-6.2-sol' and os.environ.get('PI_REASONING_LEVEL')=='high'
         and os.environ.get('PI_SESSION_ID'),'非指定操作者')
    data = preflight()
    permit = load_plan(run_id,plan_hash)
    ctx = load_checks()
    audit,_,active,_,_ = ctx
    import capture
    need(Path(capture.__file__)==WAVE/'ex030-orca/timing/capture.py' and all(audit.preflight().values()),
         '非冻结计时器或校准输入变化')
    owner = Owner(permit,plan_hash,capture)
    try:
        active(2)
        stamp = input_stamp()
        owner.initial = idle_stamp(ct.windll.kernel32.GetTickCount(),stamp)
    except Exception as error:
        save(BASE/(run_id+'.refused.json'),dict(run=run_id,plan=plan_hash,reason=str(error),consumed=False,
                                               session=os.environ['PI_SESSION_ID'],dispatch_allowed=False))
        raise
    save(BASE/(BUILD+'.once'),dict(run=run_id,plan_hash=plan_hash,session=os.environ['PI_SESSION_ID']))
    execute(BUILD,data,ctx,run_id,BASE,p1=owner)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash',required=True)
    args = parser.parse_args()
    check_machine(args.project_pve)
    run(args.run,args.plan_hash)
