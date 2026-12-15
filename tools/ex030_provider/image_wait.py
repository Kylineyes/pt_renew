"""为同一 Pi 操作者留出实际读图时间。仅启动一次独立外层，绝不代读、投递或批准。"""
import argparse
import os
import re
import subprocess as sp
import time

from continuation_review import journal_path
from discard_sample import holder_image
from guest_runtime import need
from p2_plan import BASE,HERE,check_machine,fresh,load,save


def launch(name,sha,mode,*,worker):
    permit = load(mode,name,sha)
    fresh(permit)
    session = os.environ['PI_SESSION_ID']
    need(os.environ['PI_PROVIDER']=='cyxbmw' and os.environ['PI_MODEL']=='gpt-6.2-sol' and
         os.environ['PI_REASONING_LEVEL']=='high' and session!=permit['owner'] and journal_path().is_file() and
         0<time.perf_counter_ns()-permit['issued']<300_000_000_000,'非独立指定读图会话或计划到期')
    print('原读图会话：',session,flush=True)
    flags = ['--project-pve','--mode',mode,'--run',name,'--plan-hash',sha]
    exe = str(holder_image())
    if worker:
        save(BASE/(name+'.operator.once'),dict(plan=sha,session=session))
        result = sp.run([exe,'-B','-u',str(HERE/'discard_outer.py'),*flags],stdin=sp.DEVNULL,
                        creationflags=sp.CREATE_NO_WINDOW)
        save(BASE/(name+'.operator.exit'),str(result.returncode).encode())
        return result.returncode
    with (BASE/(name+'.operator.log')).open('xb') as out:
        proc = sp.Popen([exe,'-B','-u',str(HERE/'image_wait.py'),'worker',*flags],stdin=sp.DEVNULL,
                        stdout=out,stderr=out,env=dict(os.environ,PYTHONUTF8='1'),creationflags=sp.CREATE_NO_WINDOW)
    print('外层等待者：',proc.pid,flush=True)
    slot = BASE/name
    first = permit['actions'][0]
    suffix = '.request.ready' if mode=='transition' else '.request.json'
    until = time.monotonic()+40
    while time.monotonic()<until:
        if (slot/(first+suffix)).exists():
            print('首图请求已就绪，请直接 read：',(slot/(first+'.png')).as_posix())
            return 0
        if proc.poll() is not None or (slot/(first+'.json')).exists() or (slot/'route.json').exists():
            break
        time.sleep(.05)
    print('未见首图请求，禁止再次启动；仅用 end 等待原结算。')
    return 1


def end(name):
    log = BASE/(name+'.operator.log')
    need(log.is_file() and log.resolve()==log,'缺原启动日志')
    code = BASE/(name+'.operator.exit')
    until = time.monotonic()+310
    while not code.exists() and time.monotonic()<until:
        time.sleep(.1)
    print(log.read_text('utf-8',errors='replace')[-3000:])
    need(code.is_file() and code.resolve()==code,'缺原外层退出记录')
    value = int(code.read_bytes())
    print('外层命令退出码：',value)
    return value


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=('start','worker','end'))
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--mode',choices=('continuation','finish','transition'))
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash')
    args = parser.parse_args()
    need(re.fullmatch('ex030-[0-9a-f]{32}',args.run),'非法槽名')
    if args.action=='end':
        raise SystemExit(end(args.run))
    need(args.mode and re.fullmatch('[0-9a-f]{64}',args.plan_hash or ''),'缺少模式或计划摘要')
    check_machine(args.project_pve)
    raise SystemExit(launch(args.run,args.plan_hash,args.mode,worker=args.action=='worker'))
